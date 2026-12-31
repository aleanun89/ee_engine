/* SPDX-License-Identifier: GPL-3.0-only */
/* Decodificador de MP3; ver ee/mp3.h.
 *
 * Los pasos son los de la norma: cabecera e informacion lateral, factores de escala,
 * Huffman, recuantizacion, estereo, reordenado, antisolape, IMDCT y banco de filtros. */
#include "ee/mp3.h"
#include "mp3-tablas.h"

#include "ee/ee.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265358979323846
#define LINEAS 576
#define SUBBANDAS 32
#define ENTRADA 8192      /* bufer del fichero */
#define TRAMA_MAX 1441    /* 320 kbit/s a 32 kHz, con relleno */
#define RESERVA 511       /* lo mas atras que puede empezar una trama */
#define NODOS 1700        /* de todos los arboles juntos */
#define ARBOLES 17
#define VALOR_MAX 8207    /* 15 + 13 bits de linbits, y el cero */
#define RETRASO 529       /* del banco de filtros del decodificador */

/* Bandas de factor de escala, por frecuencia: 44100, 48000, 32000, 22050, 24000 y 16000. */
static const uint16_t banda_larga[6][23] = {
	{ 0, 4, 8, 12, 16, 20, 24, 30, 36, 44, 52, 62, 74, 90, 110, 134, 162, 196, 238, 288, 342, 418,
		576 },
	{ 0, 4, 8, 12, 16, 20, 24, 30, 36, 42, 50, 60, 72, 88, 106, 128, 156, 190, 230, 276, 330, 384,
		576 },
	{ 0, 4, 8, 12, 16, 20, 24, 30, 36, 44, 54, 66, 82, 102, 126, 156, 194, 240, 296, 364, 448, 550,
		576 },
	{ 0, 6, 12, 18, 24, 30, 36, 44, 54, 66, 80, 96, 116, 140, 168, 200, 238, 284, 336, 396, 464,
		522, 576 },
	{ 0, 6, 12, 18, 24, 30, 36, 44, 54, 66, 80, 96, 114, 136, 162, 194, 232, 278, 332, 394, 464,
		540, 576 },
	{ 0, 6, 12, 18, 24, 30, 36, 44, 54, 66, 80, 96, 116, 140, 168, 200, 238, 284, 336, 396, 464,
		522, 576 }
};
static const uint8_t banda_corta[6][14] = {
	{ 0, 4, 8, 12, 16, 22, 30, 40, 52, 66, 84, 106, 136, 192 },
	{ 0, 4, 8, 12, 16, 22, 28, 38, 50, 64, 80, 100, 126, 192 },
	{ 0, 4, 8, 12, 16, 22, 30, 42, 58, 78, 104, 138, 180, 192 },
	{ 0, 4, 8, 12, 18, 24, 32, 42, 56, 74, 100, 132, 174, 192 },
	{ 0, 4, 8, 12, 18, 26, 36, 48, 62, 80, 104, 136, 180, 192 },
	{ 0, 4, 8, 12, 18, 26, 36, 48, 62, 80, 104, 134, 174, 192 }
};
static const uint16_t frecuencias[6] = { 44100, 48000, 32000, 22050, 24000, 16000 };
static const uint16_t caudales[2][15] = {
	{ 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 },
	{ 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160 }
};
static const uint8_t refuerzo[22] = { /* preflag */
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 3, 3, 3, 2, 0
};

/* Arboles de Huffman: que tabla de la norma es cada uno y su lado. */
static const struct {
	const uint16_t *codigo;
	const uint8_t *largo;
	int lado;
} huffman[ARBOLES] = {
	{ codigo_1, largo_1, 2 }, { codigo_2, largo_2, 3 }, { codigo_3, largo_3, 3 },
	{ codigo_5, largo_5, 4 }, { codigo_6, largo_6, 4 }, { codigo_7, largo_7, 6 },
	{ codigo_8, largo_8, 6 }, { codigo_9, largo_9, 6 }, { codigo_10, largo_10, 8 },
	{ codigo_11, largo_11, 8 }, { codigo_12, largo_12, 8 }, { codigo_13, largo_13, 16 },
	{ codigo_15, largo_15, 16 }, { codigo_16, largo_16, 16 }, { codigo_24, largo_24, 16 },
	{ codigo_32, largo_32, 4 }, { NULL, NULL, 4 } /* 33: cuatro bits, negados */
};
#define ARBOL_CUATRO 15
/* Arbol de cada table_select, o -1, y bits de mas de los valores grandes. */
static const int8_t arbol_de[32] = {
	-1, 0, 1, 2, -1, 3, 4, 5, 6, 7, 8, 9, 10, 11, -1, 12,
	13, 13, 13, 13, 13, 13, 13, 13, 14, 14, 14, 14, 14, 14, 14, 14
};
static const uint8_t linbits[32] = {
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	1, 2, 3, 4, 6, 8, 10, 13, 4, 5, 6, 7, 8, 9, 11, 13
};

typedef struct {
	const uint8_t *p;
	unsigned pos, fin; /* en bits; mas alla de `fin` se leen ceros */
} bits;

typedef struct {
	int mpeg2;       /* 1: media frecuencia y un solo granulo */
	int con_crc, caudal, cual, relleno, modo, extension;
	int canales, largo; /* bytes de la trama, con la cabecera */
} cabecera;

typedef struct {
	unsigned bits, grandes, ganancia, compresion;
	int ventanas, tipo, mixto;
	unsigned tabla[3], baja[3], region[2];
	int preflag, escala, tabla4;
	/* factores de escala: 22 bandas largas y 13 x 3 cortas */
	uint8_t larga[22], corta[13][3];
	uint8_t larga_max[22], corta_max[13][3]; /* posicion no valida, en intensidad MPEG-2 */
	int lineas; /* a partir de ahi, todo cero */
} canal;

/* Tramo de lineas con el mismo factor. */
typedef struct {
	uint16_t inicio, largo;
	uint8_t banda;
	int8_t ventana; /* 0 a 2, o -1 si es larga */
} tramo;

struct ee_mp3 {
	ee_mp3_fuente fuente;
	void *datos;
	uint8_t entrada[ENTRADA];
	size_t hay, lee;
	int acabado;    /* la fuente no da mas */
	int empezado;   /* 1: ya ha habido una trama buena, y es `cab` */
	cabecera cab;
	unsigned long tramas, malas;
	/* recorte del principio y del final */
	unsigned salta;
	int con_tope;
	uint64_t quedan;
	/* reserva de bits */
	uint8_t principal[RESERVA + TRAMA_MAX];
	unsigned n_principal;
	canal info[2][2];
	uint8_t comparte[2][4]; /* scfsi */
	float x[2][LINEAS];
	float solape[2][SUBBANDAS][18];
	float v[2][1024];
	unsigned gira;
	/* tablas calculadas al abrir */
	int16_t nodo[NODOS][2]; /* hijo; si es negativo, -1 - valor */
	int raiz[ARBOLES], n_nodos;
	float potencia[VALOR_MAX];
	float cuarto[4];
	float d[512];
	float seno36[4][36], seno12[12];
	float coseno36[36][18], coseno12[12][6];
	float reparto32[31]; /* 1 / (2 cos), de 32, 16, 8, 4 y 2 puntos */
	float cs[8], ca[8];
};

/* --------------------------------------------------------------- tablas */

static void planta(ee_mp3 *d, int raiz, unsigned codigo, int largo, int valor)
{
	int n = raiz, k;

	for (k = largo - 1; k > 0; k--) {
		int16_t *hijo = &d->nodo[n][codigo >> k & 1];

		if (*hijo <= 0) {
			if (d->n_nodos >= NODOS)
				ee_fatal("mp3: tablas de Huffman demasiado grandes");
			*hijo = (int16_t)d->n_nodos++;
		}
		n = *hijo;
	}
	d->nodo[n][codigo & 1] = (int16_t)(-1 - valor);
}

static void prepara_tablas(ee_mp3 *d)
{
	static const double c[8] = { -0.6, -0.535, -0.33, -0.185, -0.095, -0.041, -0.0142, -0.0037 };
	int t, i, k, n;

	for (t = 0; t < ARBOLES; t++) {
		n = huffman[t].lado * huffman[t].lado;
		d->raiz[t] = d->n_nodos++;
		for (i = 0; i < n; i++) {
			/* en los de pares, x e y; en los de cuatro, un bit de cada uno */
			int valor = t < ARBOL_CUATRO ? i / huffman[t].lado * 16 + i % huffman[t].lado : i;

			if (huffman[t].codigo)
				planta(d, d->raiz[t], huffman[t].codigo[i], huffman[t].largo[i], valor);
			else
				planta(d, d->raiz[t], (unsigned)(15 - i), 4, valor);
		}
	}
	for (i = 0; i < VALOR_MAX; i++)
		d->potencia[i] = (float)pow(i, 4.0 / 3.0);
	for (i = 0; i < 4; i++)
		d->cuarto[i] = (float)pow(2.0, 0.25 * i);
	for (i = 0; i <= 256; i++) {
		d->d[i] = (float)ventana_d[i] / 65536.0f;
		if (i > 0)
			d->d[512 - i] = i & 63 ? -d->d[i] : d->d[i];
	}
	for (i = 0; i < 36; i++) {
		double largo = sin(PI / 36 * (i + 0.5));

		d->seno36[0][i] = (float)largo;
		d->seno36[1][i] = (float)(i < 18 ? largo : i < 24 ? 1.0 : i < 30 ?
			sin(PI / 12 * (i - 18 + 0.5)) : 0.0);
		d->seno36[3][i] = (float)(i < 6 ? 0.0 : i < 12 ? sin(PI / 12 * (i - 6 + 0.5)) :
			i < 18 ? 1.0 : largo);
		for (k = 0; k < 18; k++)
			d->coseno36[i][k] = (float)cos(PI / 72 * (2 * i + 19) * (2 * k + 1));
	}
	for (i = 0; i < 12; i++) {
		d->seno12[i] = (float)sin(PI / 12 * (i + 0.5));
		for (k = 0; k < 6; k++)
			d->coseno12[i][k] = (float)cos(PI / 24 * (2 * i + 7) * (2 * k + 1));
	}
	for (n = 32, k = 0; n > 1; n /= 2)
		for (i = 0; i < n / 2; i++)
			d->reparto32[k++] = (float)(0.5 / cos(PI * (2 * i + 1) / (2 * n)));
	for (i = 0; i < 8; i++) {
		d->cs[i] = (float)(1.0 / sqrt(1.0 + c[i] * c[i]));
		d->ca[i] = (float)(c[i] / sqrt(1.0 + c[i] * c[i]));
	}
}

/* ------------------------------------------------------------------ bits */

static unsigned lee_bit(bits *b)
{
	unsigned v = 0;

	if (b->pos < b->fin)
		v = b->p[b->pos >> 3] >> (7 - (b->pos & 7)) & 1u;
	b->pos++;
	return v;
}

static unsigned lee_bits(bits *b, int n)
{
	unsigned v = 0;

	while (n-- > 0)
		v = v << 1 | lee_bit(b);
	return v;
}

/* ------------------------------------------------------ entrada y tramas */

/* 1 si hay `n` bytes seguidos por leer en `entrada`. */
static int asegura(ee_mp3 *d, size_t n)
{
	while (d->hay - d->lee < n && !d->acabado) {
		size_t leidos;

		if (d->lee > 0) {
			memmove(d->entrada, d->entrada + d->lee, d->hay - d->lee);
			d->hay -= d->lee;
			d->lee = 0;
		}
		if (d->hay == ENTRADA)
			return 0;
		leidos = d->fuente(d->datos, d->entrada + d->hay, ENTRADA - d->hay);
		if (!leidos || leidos > ENTRADA - d->hay)
			d->acabado = 1;
		else
			d->hay += leidos;
	}
	return d->hay - d->lee >= n;
}

/* 0 si los cuatro bytes son una cabecera que se sabe leer. */
static int lee_cabecera(const uint8_t *p, cabecera *c)
{
	int version = p[1] >> 3 & 3, caudal = p[2] >> 4, frecuencia = p[2] >> 2 & 3;

	/* version: 3, MPEG-1; 2, MPEG-2. Capa: 1 es la III */
	if (p[0] != 0xff || (p[1] & 0xe0) != 0xe0 || version < 2 || (p[1] >> 1 & 3) != 1 ||
		caudal == 0 || caudal == 15 || frecuencia == 3)
		return -1;
	c->mpeg2 = version == 2;
	c->con_crc = !(p[1] & 1);
	c->cual = frecuencia + (c->mpeg2 ? 3 : 0);
	c->caudal = caudales[c->mpeg2][caudal];
	c->relleno = p[2] >> 1 & 1;
	c->modo = p[3] >> 6;
	c->extension = p[3] >> 4 & 3;
	c->canales = c->modo == 3 ? 1 : 2;
	c->largo = (c->mpeg2 ? 72 : 144) * 1000 * c->caudal / frecuencias[c->cual] + c->relleno;
	return 0;
}

static void salta_id3(ee_mp3 *d)
{
	while (asegura(d, 10) && !memcmp(d->entrada + d->lee, "ID3", 3)) {
		const uint8_t *p = d->entrada + d->lee;
		size_t largo = ((size_t)(p[6] & 127) << 21 | (size_t)(p[7] & 127) << 14 |
			(size_t)(p[8] & 127) << 7 | (size_t)(p[9] & 127)) + (p[5] & 16 ? 20 : 10);

		while (largo > 0 && asegura(d, 1)) {
			size_t n = d->hay - d->lee;

			n = n < largo ? n : largo;
			d->lee += n;
			largo -= n;
		}
	}
}

/* Se coloca en la siguiente trama. Al empezar, y despues de perderse, tiene que haber otra
 * parecida justo detras: en los datos hay cabeceras falsas. */
static int busca_trama(ee_mp3 *d, cabecera *c)
{
	int seguida = d->empezado;

	while (asegura(d, 4)) {
		if (lee_cabecera(d->entrada + d->lee, c) == 0 && asegura(d, (size_t)c->largo)) {
			cabecera otra;
			int igual = d->empezado && c->mpeg2 == d->cab.mpeg2 && c->cual == d->cab.cual;

			if (seguida && igual)
				return 1;
			if (asegura(d, (size_t)c->largo + 4) ?
				lee_cabecera(d->entrada + d->lee + c->largo, &otra) == 0 &&
				otra.mpeg2 == c->mpeg2 && otra.cual == c->cual : igual)
				return 1;
		}
		seguida = 0;
		d->lee++;
	}
	return 0;
}

static uint32_t grande32(const uint8_t *p)
{
	return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static int bytes_laterales(const cabecera *c)
{
	return c->mpeg2 ? c->canales == 1 ? 9 : 17 : c->canales == 1 ? 17 : 32;
}

/* La primera trama puede no llevar sonido sino el indice de caudal variable y lo que el
 * codificador ha anadido por los dos lados. */
static int es_indice(ee_mp3 *d, const cabecera *c, const uint8_t *p)
{
	int pos = 4 + (c->con_crc ? 2 : 0) + bytes_laterales(c), cuadros = c->mpeg2 ? 576 : 1152;
	uint32_t marcas, tramas = 0;
	unsigned delante, detras;

	if (pos + 8 > c->largo || (memcmp(p + pos, "Xing", 4) && memcmp(p + pos, "Info", 4)))
		return 0;
	marcas = grande32(p + pos + 4);
	pos += 8;
	if (marcas & 1) {
		if (pos + 4 <= c->largo)
			tramas = grande32(p + pos);
		pos += 4;
	}
	pos += (marcas & 2 ? 4 : 0) + (marcas & 4 ? 100 : 0) + (marcas & 8 ? 4 : 0);
	/* nombre del codificador (9 bytes), otros 12 y los dos recortes, de 12 bits */
	if (pos + 24 > c->largo || !p[pos])
		return 1;
	delante = (unsigned)p[pos + 21] << 4 | p[pos + 22] >> 4;
	detras = (unsigned)(p[pos + 22] & 15) << 8 | p[pos + 23];
	d->salta = delante + RETRASO;
	if (tramas && detras >= RETRASO && (uint64_t)tramas * (unsigned)cuadros > delante + detras) {
		d->con_tope = 1;
		d->quedan = (uint64_t)tramas * (unsigned)cuadros - delante - detras;
	}
	return 1;
}

/* ---------------------------------------- informacion lateral y factores */

/* 0 si vale. */
static int lee_lateral(ee_mp3 *d, const cabecera *c, bits *b, unsigned *atras)
{
	int granulos = c->mpeg2 ? 1 : 2, g, k, i, mal = 0;

	*atras = lee_bits(b, c->mpeg2 ? 8 : 9);
	(void)lee_bits(b, c->mpeg2 ? c->canales : c->canales == 1 ? 5 : 3);
	for (k = 0; k < c->canales; k++)
		for (i = 0; i < 4; i++)
			d->comparte[k][i] = c->mpeg2 ? 0 : (uint8_t)lee_bit(b);
	for (g = 0; g < granulos; g++)
		for (k = 0; k < c->canales; k++) {
			canal *s = &d->info[g][k];

			s->bits = lee_bits(b, 12);
			s->grandes = lee_bits(b, 9);
			s->ganancia = lee_bits(b, 8);
			s->compresion = lee_bits(b, c->mpeg2 ? 9 : 4);
			s->ventanas = (int)lee_bit(b);
			s->tipo = s->mixto = 0;
			memset(s->baja, 0, sizeof s->baja);
			if (s->ventanas) {
				s->tipo = (int)lee_bits(b, 2);
				s->mixto = (int)lee_bit(b);
				for (i = 0; i < 2; i++)
					s->tabla[i] = lee_bits(b, 5);
				s->tabla[2] = 0;
				for (i = 0; i < 3; i++)
					s->baja[i] = lee_bits(b, 3);
				/* la primera region llega a la tercera banda corta o a la octava larga */
				s->region[0] = s->tipo == 2 && !s->mixto ? 36 : banda_larga[c->cual][8];
				s->region[1] = LINEAS;
				mal |= s->tipo == 0;
			} else {
				unsigned a, r;

				for (i = 0; i < 3; i++)
					s->tabla[i] = lee_bits(b, 5);
				a = lee_bits(b, 4) + 1;
				r = a + lee_bits(b, 3) + 1;
				s->region[0] = banda_larga[c->cual][a < 22 ? a : 22];
				s->region[1] = banda_larga[c->cual][r < 22 ? r : 22];
			}
			s->preflag = c->mpeg2 ? 0 : (int)lee_bit(b);
			s->escala = (int)lee_bit(b);
			s->tabla4 = (int)lee_bit(b);
			mal |= s->grandes > LINEAS / 2;
		}
	return mal ? -1 : 0;
}

static void factores_mpeg1(ee_mp3 *d, bits *b, int g, int k)
{
	static const uint8_t bits1[16] = { 0, 0, 0, 0, 3, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4 };
	static const uint8_t bits2[16] = { 0, 1, 2, 3, 0, 1, 2, 3, 1, 2, 3, 1, 2, 3, 2, 3 };
	static const uint8_t grupo[5] = { 0, 6, 11, 16, 21 };
	canal *s = &d->info[g][k];
	int uno = bits1[s->compresion & 15], dos = bits2[s->compresion & 15], i, j;

	if (s->tipo == 2) {
		memset(s->corta, 0, sizeof s->corta);
		for (i = 0; s->mixto && i < 8; i++)
			s->larga[i] = (uint8_t)lee_bits(b, uno);
		for (i = s->mixto ? 3 : 0; i < 12; i++)
			for (j = 0; j < 3; j++)
				s->corta[i][j] = (uint8_t)lee_bits(b, i < 6 ? uno : dos);
		return;
	}
	for (i = 0; i < 4; i++)
		for (j = grupo[i]; j < grupo[i + 1]; j++)
			s->larga[j] = g == 1 && d->comparte[k][i] ? d->info[0][k].larga[j] :
				(uint8_t)lee_bits(b, i < 2 ? uno : dos);
	s->larga[21] = 0;
}

static void factores_mpeg2(ee_mp3 *d, bits *b, int k, int intensidad)
{
	/* cuantos factores lleva cada una de las cuatro partes: por reparto y por clase de
	 * bloque (largo, corto y mixto) */
	static const uint8_t reparto[6][3][4] = {
		{ { 6, 5, 5, 5 }, { 9, 9, 9, 9 }, { 6, 9, 9, 9 } },
		{ { 6, 5, 7, 3 }, { 9, 9, 12, 6 }, { 6, 9, 12, 6 } },
		{ { 11, 10, 0, 0 }, { 18, 18, 0, 0 }, { 15, 18, 0, 0 } },
		{ { 7, 7, 7, 0 }, { 12, 12, 12, 0 }, { 6, 15, 12, 0 } },
		{ { 6, 6, 6, 3 }, { 12, 9, 9, 6 }, { 6, 12, 9, 6 } },
		{ { 8, 8, 5, 0 }, { 15, 12, 9, 0 }, { 6, 18, 9, 0 } }
	};
	canal *s = &d->info[0][k];
	unsigned c = s->compresion, n[4];
	int cual, i, j, puesto = 0, clase = s->tipo != 2 ? 0 : s->mixto ? 2 : 1;

	if (!intensidad) {
		if (c < 400) {
			cual = 0;
			n[0] = (c >> 4) / 5; n[1] = (c >> 4) % 5; n[2] = c >> 2 & 3; n[3] = c & 3;
		} else if (c < 500) {
			c -= 400;
			cual = 1;
			n[0] = (c >> 2) / 5; n[1] = (c >> 2) % 5; n[2] = c & 3; n[3] = 0;
		} else {
			c -= 500;
			cual = 2;
			n[0] = c / 3; n[1] = c % 3; n[2] = n[3] = 0;
			s->preflag = 1;
		}
	} else {
		c >>= 1;
		if (c < 180) {
			cual = 3;
			n[0] = c / 36; n[1] = c % 36 / 6; n[2] = c % 36 % 6; n[3] = 0;
		} else if (c < 244) {
			c -= 180;
			cual = 4;
			n[0] = c >> 4 & 3; n[1] = c >> 2 & 3; n[2] = c & 3; n[3] = 0;
		} else {
			c -= 244;
			cual = 5;
			n[0] = c / 3; n[1] = c % 3; n[2] = n[3] = 0;
		}
	}
	memset(s->larga, 0, sizeof s->larga);
	memset(s->corta, 0, sizeof s->corta);
	memset(s->larga_max, 255, sizeof s->larga_max);
	memset(s->corta_max, 255, sizeof s->corta_max);
	for (i = 0; i < 4; i++)
		for (j = 0; j < reparto[cual][clase][i]; j++, puesto++) {
			uint8_t v = (uint8_t)lee_bits(b, (int)n[i]);
			uint8_t tope = n[i] ? (uint8_t)((1u << n[i]) - 1) : 255;
			int corto = clase == 0 ? -1 : clase == 1 ? puesto : puesto - 6 + 9;

			if (clase == 0 || (clase == 2 && puesto < 6)) {
				s->larga[puesto] = v;
				s->larga_max[puesto] = tope;
			} else {
				s->corta[corto / 3][corto % 3] = v;
				s->corta_max[corto / 3][corto % 3] = tope;
			}
		}
}

/* --------------------------------------------------------------- Huffman */

static int lee_arbol(const ee_mp3 *d, bits *b, int arbol)
{
	int n = d->raiz[arbol];

	do
		n = d->nodo[n][lee_bit(b)];
	while (n > 0);
	return -1 - n;
}

/* Valores cuantizados, con signo y ya elevados a 4/3. Deja `b` en `fin`. */
static void lee_lineas(ee_mp3 *d, bits *b, canal *s, unsigned fin, float *x)
{
	unsigned grandes = s->grandes * 2, i = 0;
	int k;

	if (fin > b->fin)
		fin = b->fin;
	while (i < grandes && b->pos < fin) {
		unsigned tabla = s->tabla[i < s->region[0] ? 0 : i < s->region[1] ? 1 : 2];
		int arbol = arbol_de[tabla], v[2];

		if (arbol < 0) {
			/* la 0 son ceros; la 4 y la 14 no existen */
			x[i++] = 0.0f;
			x[i++] = 0.0f;
			continue;
		}
		k = lee_arbol(d, b, arbol);
		v[0] = k >> 4;
		v[1] = k & 15;
		for (k = 0; k < 2; k++) {
			float y;

			if (v[k] == 15 && linbits[tabla])
				v[k] += (int)lee_bits(b, linbits[tabla]);
			y = d->potencia[v[k]];
			x[i++] = v[k] && lee_bit(b) ? -y : y;
		}
	}
	while (i + 4 <= LINEAS && b->pos < fin) {
		int v = lee_arbol(d, b, ARBOL_CUATRO + s->tabla4);

		for (k = 0; k < 4; k++)
			x[i + (unsigned)k] = v >> (3 - k) & 1 ? lee_bit(b) ? -1.0f : 1.0f : 0.0f;
		if (b->pos > fin) /* el ultimo se ha pasado: no cuenta */
			break;
		i += 4;
	}
	memset(x + i, 0, (LINEAS - i) * sizeof *x);
	while (i > 0 && x[i - 1] == 0.0f)
		i--;
	s->lineas = (int)i;
	b->pos = fin;
}

/* ------------------------------------------------ recuantizar y estereo */

static int tramos_de(const cabecera *c, const canal *s, tramo t[39])
{
	const uint16_t *l = banda_larga[c->cual];
	const uint8_t *r = banda_corta[c->cual];
	int n = 0, i, w, largas = s->tipo != 2 ? 22 : !s->mixto ? 0 : c->mpeg2 ? 6 : 8;

	for (i = 0; i < largas; i++, n++) {
		t[n].inicio = l[i];
		t[n].largo = (uint16_t)(l[i + 1] - l[i]);
		t[n].banda = (uint8_t)i;
		t[n].ventana = -1;
	}
	for (i = s->mixto ? 3 : 0; s->tipo == 2 && i < 13; i++)
		for (w = 0; w < 3; w++, n++) {
			t[n].largo = (uint16_t)(r[i + 1] - r[i]);
			t[n].inicio = (uint16_t)(3 * r[i] + w * t[n].largo);
			t[n].banda = (uint8_t)i;
			t[n].ventana = (int8_t)w;
		}
	return n;
}

static void recuantiza(const ee_mp3 *d, const canal *s, const tramo *t, int n, float *x)
{
	int i, k;

	for (i = 0; i < n && t[i].inicio < s->lineas; i++) {
		int factor = t[i].ventana < 0 ? s->larga[t[i].banda] + (s->preflag ? refuerzo[t[i].banda] :
			0) : s->corta[t[i].banda][t[i].ventana];
		/* en cuartos de octava, desplazado para que no sea negativo */
		int q = (int)s->ganancia - 210 - (s->escala ? 4 : 2) * factor -
			(t[i].ventana < 0 ? 0 : 8 * (int)s->baja[t[i].ventana]) + 1024;
		float g = (float)ldexp(d->cuarto[q & 3], (q >> 2) - 256);

		for (k = t[i].inicio; k < t[i].inicio + t[i].largo; k++)
			x[k] *= g;
	}
}

static void suma_y_resta(float *a, float *b, int n)
{
	int i;

	for (i = 0; i < n; i++) {
		float m = a[i] * 0.70710678f, s = b[i] * 0.70710678f;

		a[i] = m + s;
		b[i] = m - s;
	}
}

/* Lo que el canal derecho deja a cero por arriba lleva, en sus factores, el reparto entre
 * los dos lados de lo que hay en el izquierdo. */
static void intensidad(ee_mp3 *d, const cabecera *c, const canal *s, const tramo *t, int n)
{
	int lleno[4] = { 0, 0, 0, 0 }, i, k, con_ms = c->extension & 2;

	for (i = n - 1; i >= 0; i--) {
		int w = t[i].ventana + 1, banda = t[i].banda, pos, tope;
		float *a = d->x[0] + t[i].inicio, *b = d->x[1] + t[i].inicio, ga, gb;

		for (k = 0; k < t[i].largo && !lleno[w]; k++)
			lleno[w] = b[k] != 0.0f;
		/* en un bloque mixto, las largas van por debajo de las tres ventanas */
		if (lleno[w] || (!w && (lleno[1] || lleno[2] || lleno[3]))) {
			if (con_ms)
				suma_y_resta(a, b, t[i].largo);
			continue;
		}
		/* la ultima banda no tiene factor: vale el de la anterior */
		if (w ? banda == 12 : banda == 21)
			banda--;
		pos = w ? s->corta[banda][w - 1] : s->larga[banda];
		tope = !c->mpeg2 ? 7 : w ? s->corta_max[banda][w - 1] : s->larga_max[banda];
		if (pos == tope || (!c->mpeg2 && pos > 7)) {
			if (con_ms)
				suma_y_resta(a, b, t[i].largo);
			continue;
		}
		if (!c->mpeg2) {
			float r = pos == 6 ? 0.0f : tanf((float)PI / 12.0f * (float)pos);

			ga = pos == 6 ? 1.0f : r / (1.0f + r);
			gb = pos == 6 ? 0.0f : 1.0f / (1.0f + r);
		} else {
			float r = powf(s->compresion & 1 ? 0.70710678f : 0.84089642f, (float)((pos + 1) / 2));

			ga = pos & 1 ? r : 1.0f;
			gb = pos & 1 ? 1.0f : r;
		}
		for (k = 0; k < t[i].largo; k++) {
			b[k] = a[k] * gb;
			a[k] *= ga;
		}
	}
}

/* ------------------------------------------------- de lineas a muestras */

/* Los bloques cortos vienen ventana a ventana; el filtro los quiere entrelazados. */
static void reordena(const tramo *t, int n, float *x)
{
	float copia[LINEAS];
	int i, k;

	memcpy(copia, x, sizeof copia);
	for (i = 0; i < n; i++)
		for (k = 0; t[i].ventana >= 0 && k < t[i].largo; k++)
			x[t[i].inicio - t[i].ventana * t[i].largo + 3 * k + t[i].ventana] =
				copia[t[i].inicio + k];
}

static void quita_solape(const ee_mp3 *d, float *x, int fronteras)
{
	int s, i;

	for (s = 1; s <= fronteras; s++)
		for (i = 0; i < 8; i++) {
			float a = x[18 * s - 1 - i], b = x[18 * s + i];

			x[18 * s - 1 - i] = a * d->cs[i] - b * d->ca[i];
			x[18 * s + i] = b * d->cs[i] + a * d->ca[i];
		}
}

/* 18 lineas de una subbanda a 36 valores: 18 salen, sumados a lo que quedaba, y los otros
 * esperan al siguiente granulo. */
static void imdct(const ee_mp3 *d, const float *x, int tipo, float *solape, float salida[18])
{
	float y[36];
	int i, k, w;

	if (tipo == 2) {
		memset(y, 0, sizeof y);
		for (w = 0; w < 3; w++)
			for (i = 0; i < 12; i++) {
				float v = 0.0f;

				for (k = 0; k < 6; k++)
					v += x[3 * k + w] * d->coseno12[i][k];
				y[6 + 6 * w + i] += v * d->seno12[i];
			}
	} else {
		/* las dos mitades son simetricas: la primera, impar, y la segunda, par */
		for (i = 0; i < 9; i++) {
			float a = 0.0f, b = 0.0f;

			for (k = 0; k < 18; k++) {
				a += x[k] * d->coseno36[i][k];
				b += x[k] * d->coseno36[18 + i][k];
			}
			y[i] = a * d->seno36[tipo][i];
			y[17 - i] = -a * d->seno36[tipo][17 - i];
			y[18 + i] = b * d->seno36[tipo][18 + i];
			y[35 - i] = b * d->seno36[tipo][35 - i];
		}
	}
	for (i = 0; i < 18; i++) {
		salida[i] = y[i] + solape[i];
		solape[i] = y[18 + i];
	}
}

/* Coseno discreto de `n` puntos (potencia de dos), partiendolo en dos mitades. `c` son los
 * factores de este tamano y, detras, los de los menores. */
static void coseno(float *x, int n, const float *c)
{
	float a[16], b[17];
	int i, m = n / 2;

	if (n == 1)
		return;
	for (i = 0; i < m; i++) {
		a[i] = x[i] + x[n - 1 - i];
		b[i] = (x[i] - x[n - 1 - i]) * c[i];
	}
	coseno(a, m, c + m);
	coseno(b, m, c + m);
	b[m] = 0.0f;
	for (i = 0; i < m; i++) {
		x[2 * i] = a[i];
		x[2 * i + 1] = b[i] + b[i + 1];
	}
}

/* Un valor de cada subbanda a 32 muestras. */
static void sintetiza(const ee_mp3 *d, float *v, unsigned gira, const float *s, int16_t *salida)
{
	float c[32];
	int i, j;

	memcpy(c, s, sizeof c);
	coseno(c, 32, d->reparto32);
	/* los 64 valores que pide la norma salen de los 32 por simetria */
	for (i = 0; i < 16; i++)
		v[gira + (unsigned)i] = c[16 + i];
	v[gira + 16] = 0.0f;
	for (i = 17; i < 48; i++)
		v[gira + (unsigned)i] = -c[48 - i];
	for (i = 48; i < 64; i++)
		v[gira + (unsigned)i] = -c[i - 48];
	for (j = 0; j < 32; j++) {
		float suma = 0.0f;

		for (i = 0; i < 8; i++)
			suma += v[(gira + (unsigned)(i * 128 + j)) & 1023] * d->d[i * 64 + j] +
				v[(gira + (unsigned)(i * 128 + 96 + j)) & 1023] * d->d[i * 64 + 32 + j];
		suma *= 32768.0f;
		/* asi, un valor que no sea un numero sale como silencio */
		salida[2 * j] = suma >= 32767.0f ? 32767 : suma <= -32768.0f ? -32768 :
			suma >= 0.0f ? (int16_t)(suma + 0.5f) : suma < 0.0f ? (int16_t)(suma - 0.5f) : 0;
	}
}

static void filtra(ee_mp3 *d, const canal *s, int k, unsigned gira, int16_t *salida)
{
	float muestra[18][SUBBANDAS], y[18];
	float *x = d->x[k];
	int b, i;

	for (b = 0; b < SUBBANDAS; b++) {
		int tipo = s->mixto && b < 2 ? 0 : s->tipo;

		imdct(d, x + 18 * b, tipo, d->solape[k][b], y);
		for (i = 0; i < 18; i++)
			muestra[i][b] = b & i & 1 ? -y[i] : y[i];
	}
	for (i = 0; i < 18; i++) {
		gira = (gira - 64) & 1023;
		sintetiza(d, d->v[k], gira, muestra[i], salida + 64 * i + k);
	}
}

/* Decodifica un granulo en 576 cuadros. Sin `b`, lo que sale es solo lo que quedaba. */
static void granulo(ee_mp3 *d, const cabecera *c, int g, bits *b, int16_t *salida)
{
	tramo t[39];
	int k, n, i;

	for (k = 0; k < c->canales; k++) {
		canal *s = &d->info[g][k];
		unsigned fin;

		if (!b) {
			memset(s, 0, sizeof *s);
			memset(d->x[k], 0, sizeof d->x[k]);
			continue;
		}
		fin = b->pos + s->bits;
		if (c->mpeg2)
			factores_mpeg2(d, b, k, k == 1 && c->modo == 1 && (c->extension & 1));
		else
			factores_mpeg1(d, b, g, k);
		lee_lineas(d, b, s, fin, d->x[k]);
		n = tramos_de(c, s, t);
		recuantiza(d, s, t, n, d->x[k]);
	}
	if (b && c->modo == 1 && c->canales == 2) {
		canal *s = d->info[g];

		if (c->extension & 1) {
			n = tramos_de(c, &s[1], t);
			intensidad(d, c, &s[1], t, n);
			s[0].lineas = s[1].lineas = LINEAS;
		} else if (c->extension & 2) {
			n = s[0].lineas > s[1].lineas ? s[0].lineas : s[1].lineas;
			suma_y_resta(d->x[0], d->x[1], n);
		}
	}
	for (k = 0; k < c->canales; k++) {
		const canal *s = &d->info[g][k];

		if (s->tipo == 2) {
			n = tramos_de(c, s, t);
			reordena(t, n, d->x[k]);
		}
		quita_solape(d, d->x[k], s->tipo != 2 ? 31 : s->mixto ? 1 : 0);
		filtra(d, s, k, d->gira, salida);
	}
	d->gira = (d->gira - 18 * 64) & 1023;
	for (i = 0; c->canales == 1 && i < LINEAS; i++)
		salida[2 * i + 1] = salida[2 * i];
}

/* ------------------------------------------------------------ una trama */

static int trama(ee_mp3 *d, const cabecera *c, const uint8_t *p, int16_t *salida)
{
	int inicio = 4 + (c->con_crc ? 2 : 0), lateral = bytes_laterales(c), g;
	int granulos = c->mpeg2 ? 1 : 2, bien = 0;
	unsigned atras = 0, guarda;
	bits b;

	/* lo de tramas anteriores a lo que se puede referir esta */
	guarda = d->n_principal < RESERVA ? d->n_principal : RESERVA;
	memmove(d->principal, d->principal + d->n_principal - guarda, guarda);
	d->n_principal = guarda;
	if (inicio + lateral <= c->largo) {
		b.p = p + inicio;
		b.pos = 0;
		b.fin = 8 * (unsigned)lateral;
		bien = lee_lateral(d, c, &b, &atras) == 0 && atras <= guarda;
		memcpy(d->principal + guarda, p + inicio + lateral, (size_t)(c->largo - inicio - lateral));
		d->n_principal += (unsigned)(c->largo - inicio - lateral);
	}
	b.p = d->principal;
	b.pos = 8 * (guarda - (bien ? atras : 0));
	b.fin = 8 * d->n_principal;
	for (g = 0; g < granulos; g++)
		granulo(d, c, g, bien ? &b : NULL, salida + 2 * LINEAS * g);
	d->malas += !bien;
	return granulos * LINEAS;
}

int ee_mp3_lee(ee_mp3 *d, int16_t *salida, uint32_t *frecuencia)
{
	cabecera c;

	for (;;) {
		const uint8_t *p;
		int n;

		if ((d->con_tope && !d->quedan) || !busca_trama(d, &c))
			return 0;
		p = d->entrada + d->lee;
		if (d->empezado && c.canales != d->cab.canales) {
			memset(d->solape, 0, sizeof d->solape);
			memset(d->v, 0, sizeof d->v);
		}
		d->lee += (size_t)c.largo;
		d->cab = c;
		if (!d->empezado) {
			d->empezado = 1;
			if (es_indice(d, &c, p))
				continue;
		}
		n = trama(d, &c, p, salida);
		d->tramas++;
		if (frecuencia)
			*frecuencia = frecuencias[c.cual];
		if (d->salta) {
			int quita = d->salta < (unsigned)n ? (int)d->salta : n;

			d->salta -= (unsigned)quita;
			n -= quita;
			memmove(salida, salida + 2 * quita, (size_t)n * 2 * sizeof *salida);
		}
		if (d->con_tope) {
			n = (uint64_t)n < d->quedan ? n : (int)d->quedan;
			d->quedan -= (uint64_t)n;
		}
		if (n)
			return n;
	}
}

ee_mp3 *ee_mp3_abre(ee_mp3_fuente fuente, void *datos)
{
	ee_mp3 *d = (ee_mp3 *)ee_calloc(1, sizeof *d);

	d->fuente = fuente;
	d->datos = datos;
	prepara_tablas(d);
	salta_id3(d);
	return d;
}

void ee_mp3_cierra(ee_mp3 *d)
{
	free(d);
}

void ee_mp3_cuenta(const ee_mp3 *d, unsigned long *tramas, unsigned long *malas)
{
	*tramas = d->tramas;
	*malas = d->malas;
}
