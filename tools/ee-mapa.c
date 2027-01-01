/* SPDX-License-Identifier: GPL-3.0-only */
/* Mapas aleatorios: los crea, los resume, los dibuja desde arriba, los guarda en
 * un .scn que abre ee-play y comprueba todas las combinaciones. */
#include "ee/ee.h"
#include "ee/colores.h"
#include "ee/economy.h"
#include "ee/img.h"
#include "ee/mapgen.h"
#include "ee/salidas.h"
#include "ee/scn.h"
#include "ee/skirmish.h"
#include "ee/ssa.h"
#include "ee/terrain.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(void)
{
	int i;

	fprintf(stderr,
		"uso: ee-mapa [--semilla N] [--tamano N] [--bioma N] [--forma N]\n"
		"             [--jugadores N] [--bandos 1122] [--png SALIDA.png] [--scn SALIDA.scn]\n"
		"             [--antiguo | --anterior]\n"
		"     ee-mapa --check [--semillas N] [--completa] [--parte 1..5] [--assets data.ssa]\n"
		"  --antiguo reparte arboles, recursos y peces como antes de la version 18 de red,\n"
		"          para comparar con las partidas guardadas de entonces\n"
		"  --anterior usa el generador de las versiones 18 a 24 de red; tambien con --check\n"
		"  --png dibuja el mapa desde arriba, con los objetos y los inicios\n"
		"  --scn lo guarda para ee-play (solo lo que lee este motor)\n"
		"  --check prueba todas las combinaciones hasta 512 de lado y unas pocas de las\n"
		"          mayores (todas, con --completa: varios minutos y 1,2 GB); con --assets,\n"
		"          tambien que los tipos y los objetos existan en los datos del juego\n");
	for (i = 0; ee_mapgen_nombre_tamano(i); i++)
		fprintf(stderr, "%s %d %s (%d)", i ? "," : "tamanos:", i, ee_mapgen_nombre_tamano(i),
			ee_mapgen_lado(i));
	for (i = 0; ee_mapgen_nombre_bioma(i); i++)
		fprintf(stderr, "%s %d %s", i ? "," : "\nbiomas: ", i, ee_mapgen_nombre_bioma(i));
	for (i = 0; ee_mapgen_nombre_forma(i); i++)
		fprintf(stderr, "%s %d %s", i ? "," : "\nformas: ", i, ee_mapgen_nombre_forma(i));
	fputc('\n', stderr);
	exit(2);
}

static int reparto; /* EE_MAPGEN_ACTUAL... */

static uint32_t numero(const char *texto, uint32_t mayor)
{
	uint32_t v = 0;
	const char *p;

	for (p = texto; *p >= '0' && *p <= '9' && p - texto < 10; p++) {
		if (v > (UINT32_MAX - (uint32_t)(*p - '0')) / 10)
			break;
		v = v * 10 + (uint32_t)(*p - '0');
	}
	if (*p || p == texto || v > mayor)
		ee_fatal("valor no valido: %s (0..%lu)", texto, (unsigned long)mayor);
	return v;
}

/* Un digito por jugador; 0, por libre. */
static void lee_bandos(const char *texto, ee_mapgen_config *c)
{
	int k;

	for (k = 0; texto[k]; k++) {
		if (k == EE_MAPGEN_JUGADORES || texto[k] < '0' || texto[k] > '9')
			ee_fatal("bandos no validos: %s", texto);
		c->bando[k] = texto[k] - '0';
	}
}

static uint32_t suma_de_control(const ee_scn *s)
{
	uint32_t h = 2166136261u;
	size_t k;
	int b;

	for (b = 0; b < s->n_blocks; b++)
		for (k = 0; k < s->block[b].size; k++)
			h = (h ^ ((const unsigned char *)s->block[b].data)[k]) * 16777619u;
	return h;
}

/* ------------------------------------------------------------------- lectura */

#define TIPO_ESPACIO 79u

/* El mapa leido con las funciones del motor, como si viniera de un archivo. Las
 * celdas van por su centro (i, j) en la semirrejilla, con i + j par. */
typedef struct {
	ee_scn_terrain t;
	int mi, mj;             /* 2 * ancho, 2 * alto */
	size_t paso;
	float *z;               /* alturas en los puntos de i + j impar; -1 en el espacio */
	size_t espacio;         /* vertices que dan al espacio... */
	int espacio_mal;        /* ...y si alguno no esta a altura 0 o no es del tipo 79 */
	uint16_t *tipos;        /* ee_terrain_types */
	unsigned char *ocupada; /* celdas con objeto */
	ee_scn_object_placement *objetos;
	size_t n_objetos;
	uint32_t declarados;
} lectura;

static int lee_mapa(const ee_scn *s, lectura *l)
{
	size_t k;
	int i, j;

	memset(l, 0, sizeof *l);
	if (ee_scn_get_terrain(s, &l->t) != 0 || !l->t.types ||
		ee_scn_get_object_placements(s, &l->objetos, &l->n_objetos, &l->declarados) != 0)
		return -1;
	l->mi = 2 * (int)l->t.width;
	l->mj = 2 * (int)l->t.height;
	l->paso = (size_t)l->mi + 1;
	l->z = (float *)ee_calloc(l->paso * ((size_t)l->mj + 1), sizeof *l->z);
	l->ocupada = (unsigned char *)ee_calloc(l->paso * ((size_t)l->mj + 1), 1);
	for (j = 0; j <= l->mj; j++)
		for (i = 1 - (j & 1); i <= l->mi; i += 2)
			l->z[(size_t)j * l->paso + (size_t)i] = ee_scn_sample_height(&l->t, (size_t)i,
				(size_t)j, NULL);
	l->tipos = ee_terrain_types(&l->t);
	/* el espacio va a altura 0: aqui se hunde, para tratarlo como el mar */
	for (j = 0; j <= l->mj; j++)
		for (i = 1 - (j & 1); i <= l->mi; i += 2) {
			size_t o = (size_t)j * l->paso + (size_t)i;

			l->espacio_mal |= (l->tipos[o] >> 15) != ((l->tipos[o] & 0xffu) == TIPO_ESPACIO);
			if (!(l->tipos[o] >> 15))
				continue;
			l->espacio_mal |= l->z[o] != 0.0f;
			l->z[o] = -1.0f;
			l->espacio++;
		}
	for (k = 0; k < l->n_objetos; k++) {
		int suma = (int)(l->objetos[k].x_raw + l->objetos[k].y_raw);
		int resta = (int)l->objetos[k].y_raw - (int)l->objetos[k].x_raw;

		i = suma - (int)l->t.height;
		j = resta + (int)l->t.height;
		if (i >= 0 && j >= 0 && i <= l->mi && j <= l->mj &&
			l->ocupada[(size_t)j * l->paso + (size_t)i] < 255)
			l->ocupada[(size_t)j * l->paso + (size_t)i]++;
	}
	return 0;
}

static void libera_lectura(lectura *l)
{
	free(l->z);
	free(l->tipos);
	free(l->ocupada);
	free(l->objetos);
	memset(l, 0, sizeof *l);
}

/* Menor y mayor altura de las esquinas de la celda de centro (i, j). */
static void alturas(const lectura *l, int i, int j, float *baja, float *alta)
{
	static const int di[4] = { -1, 1, 0, 0 }, dj[4] = { 0, 0, -1, 1 };
	int k;

	*baja = 1.0e9f;
	*alta = -1.0e9f;
	for (k = 0; k < 4; k++) {
		int a = i + di[k], b = j + dj[k];
		float z;

		if (a < 0 || b < 0 || a > l->mi || b > l->mj)
			continue;
		z = l->z[(size_t)b * l->paso + (size_t)a];
		if (z < *baja)
			*baja = z;
		if (z > *alta)
			*alta = z;
	}
}

/* ------------------------------------------------------------- vista previa */

static void color_tipo(unsigned tipo, int c[3])
{
	static const unsigned char tabla[][4] = {
		{ 3, 96, 128, 62 }, { 16, 112, 126, 66 }, { 17, 84, 118, 56 }, { 18, 120, 112, 102 },
		{ 19, 206, 180, 124 }, { 20, 186, 208, 222 }, { 21, 66, 104, 48 }, { 22, 132, 106, 76 },
		{ 23, 84, 98, 58 }, { 25, 140, 104, 56 }, { 26, 60, 84, 104 }, { 27, 206, 212, 204 },
		{ 31, 214, 196, 146 }, { 39, 172, 146, 104 }, { 50, 110, 92, 74 }, { 51, 110, 92, 74 },
		{ 52, 188, 152, 100 }, { 56, 126, 136, 76 }, { 57, 226, 208, 160 }, { 64, 76, 122, 50 },
		{ 67, 236, 240, 244 }, { 68, 190, 202, 176 }, { 69, 198, 186, 170 },
		{ 74, 150, 154, 162 }, { 75, 150, 154, 162 }, { 79, 10, 10, 26 }, { 82, 142, 74, 48 },
		{ 83, 176, 116, 76 }, { 84, 112, 76, 56 }, { 87, 160, 92, 48 }, { 88, 124, 58, 42 },
		{ 89, 96, 44, 40 }, { 90, 200, 190, 190 }
	};
	size_t k;

	c[0] = 255;
	c[1] = 0;
	c[2] = 255; /* un tipo que no deberia salir */
	for (k = 0; k < sizeof tabla / sizeof tabla[0]; k++)
		if (tabla[k][0] == tipo) {
			c[0] = tabla[k][1];
			c[1] = tabla[k][2];
			c[2] = tabla[k][3];
		}
}

static int es_arbol(uint32_t id)
{
	return id == 238 || id == 239 || (id >= 282 && id <= 285) || (id >= 337 && id <= 358) ||
		id == 439 || (id >= 691 && id <= 696);
}

static void color_objeto(uint32_t id, int c[3])
{
	uint32_t rgb = 0x9a9a9a;

	if (id == 38)
		rgb = 0x505050;
	else if (id == 50)
		rgb = 0xffd200;
	else if (id == 224)
		rgb = 0xa03018;
	else if (id == 55)
		rgb = 0xe040c0;
	else if (id == 315)
		rgb = 0x80e0ff;
	else if (id == 763 || id == 774 || id == 775)
		rgb = 0x1c1c20;
	else if (es_arbol(id))
		rgb = 0x1e4a1c;
	c[0] = (int)(rgb >> 16);
	c[1] = (int)((rgb >> 8) & 255);
	c[2] = (int)(rgb & 255);
}

static void punto(ee_image *im, int x, int y, const int c[3])
{
	int k;

	if (x < 0 || y < 0 || x >= im->width || y >= im->height)
		return;
	for (k = 0; k < 3; k++)
		im->px[((size_t)y * (size_t)im->width + (size_t)x) * 4 + (size_t)k] =
			(unsigned char)(c[k] < 0 ? 0 : c[k] > 255 ? 255 : c[k]);
	im->px[((size_t)y * (size_t)im->width + (size_t)x) * 4 + 3] = 255;
}

/* Un pixel por punto de la semirrejilla, con `y` hacia arriba como en ee-play. */
static int dibuja(const lectura *l, const ee_mapgen_config *cual, const char *ruta)
{
	float salida[EE_MAPGEN_JUGADORES][2];
	int n_salidas = cual->jugadores ? cual->jugadores : 2;
	ee_colores colores;
	ee_image im;
	size_t k;
	int i, j, rc;

	ee_image_init(&im);
	if (ee_image_alloc(&im, l->mi + 1, l->mj + 1) != 0)
		return -1;
	for (j = 0; j <= l->mj; j++)
		for (i = 0; i <= l->mi; i++) {
			int ci = (i + j) & 1 ? (i ? i - 1 : 1) : i, c[3], n;
			float baja, alta, z, luz;

			color_tipo(l->tipos[(size_t)j * l->paso + (size_t)ci] & 0xffu, c);
			alturas(l, ci, j, &baja, &alta);
			z = 0.5f * (baja + alta);
			/* luz desde la izquierda y arriba */
			luz = 0.0f;
			if (ci > 0 && ci < l->mi && j > 0 && j < l->mj)
				luz = (l->z[(size_t)j * l->paso + (size_t)ci + 1] -
					l->z[(size_t)j * l->paso + (size_t)ci - 1]) * 60.0f -
					(l->z[((size_t)j + 1) * l->paso + (size_t)ci] -
					l->z[((size_t)j - 1) * l->paso + (size_t)ci]) * 60.0f;
			for (n = 0; n < 3 && c[2] != 26; n++) { /* menos en el espacio */
				static const int mar[3] = { 34, 84, 128 };

				c[n] += (int)luz + (int)(z * 5.0f);
				if (z < 0.0f) {
					int peso = z < -2.0f ? 88 : 45 + (int)(-z * 21.0f);

					c[n] = (c[n] * (100 - peso) + mar[n] * peso) / 100;
				}
			}
			if (l->tipos[(size_t)j * l->paso + (size_t)ci] & EE_SCN_CORTA)
				for (n = 0; n < 3; n++)
					c[n] = c[n] * 3 / 5; /* por ahi no se pasa */
			punto(&im, i, l->mj - j, c);
		}
	for (k = 0; k < l->n_objetos; k++) {
		const ee_scn_object_placement *o = &l->objetos[k];
		int c[3], a, b, lado = o->object_id == 38 || o->object_id == 50 ||
			o->object_id == 224 || o->object_id == 55 ? 1 : 0;

		i = (int)(o->x_raw + o->y_raw) - (int)l->t.height;
		j = (int)o->y_raw - (int)o->x_raw + (int)l->t.height;
		color_objeto(o->object_id, c);
		for (a = -lado; a <= lado; a++)
			for (b = -lado; b <= lado; b++)
				punto(&im, i + a, l->mj - j + b, c);
	}
	ee_colores_propios(&colores);
	if (ee_salidas((float)l->t.width, (float)l->t.height, cual->bando, n_salidas, cual->semilla,
		salida) == 0)
		for (k = 0; k < (size_t)n_salidas; k++) {
			uint32_t color = colores.color[k];
			int c[3];

			c[0] = (int)(color >> 16 & 0xffu);
			c[1] = (int)(color >> 8 & 0xffu);
			c[2] = (int)(color & 0xffu);
			for (i = -3; i <= 3; i++)
				for (j = -3; j <= 3; j++)
					punto(&im, 2 * (int)salida[k][0] + i, l->mj - 2 * (int)salida[k][1] + j, c);
		}
	rc = ee_image_write_png(&im, ruta);
	ee_image_free(&im);
	return rc;
}

/* -------------------------------------------------------------------- .scn */

typedef struct {
	unsigned char *d;
	size_t n, cabe;
	unsigned resto;
	int bits;
} bufer;

static void pon_byte(bufer *b, unsigned v)
{
	if (b->n == b->cabe) {
		b->cabe = b->cabe ? 2 * b->cabe : 65536;
		b->d = (unsigned char *)ee_realloc(b->d, b->cabe);
	}
	b->d[b->n++] = (unsigned char)v;
}

static void pon_u32(bufer *b, uint32_t v)
{
	int k;

	for (k = 0; k < 4; k++)
		pon_byte(b, (v >> (8 * k)) & 0xffu);
}

static void pon_cadena(bufer *b, const char *s)
{
	size_t k, n = strlen(s) + 1;

	pon_u32(b, (uint32_t)n);
	for (k = 0; k < n; k++)
		pon_byte(b, (unsigned char)s[k]);
}

/* `n` bits, el menos significativo primero. */
static void pon_bits(bufer *b, unsigned v, int n)
{
	for (; n > 0; n--, v >>= 1) {
		b->resto |= (v & 1u) << b->bits;
		if (++b->bits == 8) {
			pon_byte(b, b->resto);
			b->resto = 0;
			b->bits = 0;
		}
	}
}

/* Codigos canonicos de una tabla de longitudes; en el flujo van invertidos y con
 * el bit mayor primero. */
typedef struct {
	unsigned codigo[64];
	unsigned char largo[64];
} codigos;

static void haz_codigos(codigos *c, const unsigned char (*tramos)[2], int n_tramos)
{
	int n = 0, k, i, largo;
	unsigned codigo = 0;

	for (k = 0; k < n_tramos; k++)
		for (i = 0; i < tramos[k][0]; i++)
			c->largo[n++] = tramos[k][1];
	for (largo = 1; largo <= 8; largo++, codigo <<= 1)
		for (i = 0; i < n; i++)
			if (c->largo[i] == largo)
				c->codigo[i] = codigo++;
}

static void pon_codigo(bufer *b, const codigos *c, unsigned simbolo)
{
	int k;

	for (k = c->largo[simbolo]; k > 0; k--)
		pon_bits(b, ((c->codigo[simbolo] >> (k - 1)) & 1u) ^ 1u, 1);
}

/* Comprime un bloque PK01 (implode de PKWARE) con literales sin codificar y la
 * ultima aparicion de cada tres bytes: basta para que los ceros no ocupen. */
static void pon_bloque(bufer *b, const unsigned char *d, size_t n)
{
	/* {cuantos seguidos, longitud del codigo} de las tablas del formato */
	static const unsigned char de_largos[][2] = {
		{ 1, 2 }, { 3, 3 }, { 3, 4 }, { 4, 5 }, { 3, 6 }, { 2, 7 }
	};
	static const unsigned char de_distancias[][2] = {
		{ 1, 2 }, { 2, 4 }, { 4, 5 }, { 15, 6 }, { 26, 7 }, { 16, 8 }
	};
	static const unsigned short base[16] = {
		3, 2, 4, 5, 6, 7, 8, 9, 10, 12, 16, 24, 40, 72, 136, 264
	};
	static const unsigned char extra[16] = {
		0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8
	};
	codigos largos, distancias;
	size_t *vista = (size_t *)ee_calloc(4096, sizeof *vista); /* posicion + 1 */
	size_t o = 0, k;

	memset(&largos, 0, sizeof largos);
	memset(&distancias, 0, sizeof distancias);
	haz_codigos(&largos, de_largos, 6);
	haz_codigos(&distancias, de_distancias, 6);
	for (k = 0; k < 4; k++)
		pon_byte(b, (unsigned char)"PK01"[k]);
	pon_u32(b, (uint32_t)n);
	pon_u32(b, 0);
	b->resto = 0;
	b->bits = 0;
	pon_bits(b, 0, 8); /* literales sin codificar */
	pon_bits(b, 6, 8); /* ventana de 4096 */
	while (o < n) {
		size_t largo = 0, dist = 0;

		if (o + 3 <= n) {
			unsigned h = (d[o] * 961u + d[o + 1] * 31u + d[o + 2]) & 4095u;

			if (vista[h] && o + 1 - vista[h] <= 4096) {
				dist = o + 1 - vista[h];
				while (largo < 518 && o + largo < n && d[o + largo] == d[o + largo - dist])
					largo++;
			}
			vista[h] = o + 1;
		}
		if (largo >= 3) {
			unsigned s = 15;

			while (base[s] > largo || s == 1)
				s = s == 2 ? 0 : s - 1;
			pon_bits(b, 1, 1);
			pon_codigo(b, &largos, s);
			pon_bits(b, (unsigned)(largo - base[s]), extra[s]);
			pon_codigo(b, &distancias, (unsigned)((dist - 1) >> 6));
			pon_bits(b, (unsigned)(dist - 1) & 63u, 6);
			o += largo;
		} else {
			pon_bits(b, 0, 1);
			pon_bits(b, d[o++], 8);
		}
	}
	/* el largo 519 cierra el flujo */
	pon_bits(b, 1, 1);
	pon_codigo(b, &largos, 15);
	pon_bits(b, 255, 8);
	if (b->bits)
		pon_bits(b, 0, 8 - b->bits);
	free(vista);
}

/* El mapa como archivo .scn: la cabecera y los bloques que lee el motor. */
static void archiva(const ee_scn *s, bufer *b)
{
	uint32_t n;
	int k;

	memset(b, 0, sizeof *b);
	pon_u32(b, 0);
	pon_cadena(b, s->name);
	pon_cadena(b, s->description);
	pon_u32(b, 0);
	pon_u32(b, s->marker);
	pon_cadena(b, s->names);
	for (k = 0; k < s->n_blocks; k++)
		pon_bloque(b, (const unsigned char *)s->block[k].data, s->block[k].size);
	n = (uint32_t)(b->n - 4);
	for (k = 0; k < 4; k++)
		b->d[k] = (unsigned char)(n >> (8 * k));
}

/* 1 si el archivo del mapa vuelve a dar los mismos bloques al cargarlo. */
static int ida_y_vuelta(const ee_scn *s)
{
	bufer b;
	ee_scn otro;
	int k, igual;

	archiva(s, &b);
	if (ee_scn_load(b.d, b.n, &otro) != 0) {
		free(b.d);
		return 0;
	}
	igual = otro.n_blocks == s->n_blocks && otro.n_failed == 0 && !strcmp(otro.name, s->name);
	for (k = 0; igual && k < s->n_blocks; k++)
		igual = otro.block[k].size == s->block[k].size &&
			!memcmp(otro.block[k].data, s->block[k].data, s->block[k].size);
	ee_scn_free(&otro);
	free(b.d);
	return igual;
}

/* ------------------------------------------------------------ comprobacion */

static float relieve(const void *datos, float x, float y)
{
	return ee_scn_height_at((const ee_scn_terrain *)datos, x, y);
}

static int recurso_de(uint32_t id)
{
	switch (id) {
	case 38: return EE_RESOURCE_STONE;
	case 50: return EE_RESOURCE_GOLD;
	case 224: return EE_RESOURCE_IRON;
	case 55: case 315: return EE_RESOURCE_FOOD;
	case 763: case 774: case 775: return EE_RESOURCE_WOOD; /* roca de carbono */
	default: break;
	}
	return es_arbol(id) ? EE_RESOURCE_WOOD : EE_RESOURCE_NONE;
}

typedef struct {
	size_t por_recurso[7], peces;
	size_t cerca[EE_MAPGEN_JUGADORES][7]; /* a RADIO_CERCA o menos de cada inicio */
	size_t suyos[EE_MAPGEN_JUGADORES][2]; /* mas cerca de el que de nadie: minas y comida, arboles */
	size_t agua;        /* vertices hundidos */
	float baja, alta;
	int unidas;
} resumen;

/* Celdas de la rejilla alrededor del inicio: llano, y donde se cuentan recursos. */
#define RADIO_LLANO 11
#define RADIO_CERCA 12
/* EE_PLAY_MAX_OBJECTS y el tope de ee_scn_get_object_placements. */
#define MAX_OBJETOS_JUEGO EE_SCN_MAX_OBJETOS
/* Desnivel de una celda por la que se anda. */
#define PASO_ANDANDO 0.62f

/* Anade a `visto` lo que se alcanza andando desde (i, j). Con `todo_seco` basta
 * con que la celda asome del agua; sin el, cortan los riscos y los objetos. */
static void recorre(const lectura *l, int i0, int j0, int todo_seco, unsigned char *visto)
{
	static const int di[8] = { 1, 1, -1, -1, 2, -2, 0, 0 };
	static const int dj[8] = { 1, -1, 1, -1, 0, 0, 2, -2 };
	int32_t *pila = (int32_t *)ee_malloc(l->paso * ((size_t)l->mj + 1) * sizeof *pila);
	size_t n = 0;

	pila[n++] = (int32_t)((size_t)j0 * l->paso + (size_t)i0);
	visto[pila[0]] = 1;
	while (n) {
		int32_t v = pila[--n];
		int k;

		for (k = 0; k < (todo_seco ? 8 : 4); k++) {
			int i = v % (int)l->paso + di[k], j = v / (int)l->paso + dj[k];
			size_t o;
			float baja, alta;

			if (i < 1 || j < 1 || i >= l->mi || j >= l->mj)
				continue;
			o = (size_t)j * l->paso + (size_t)i;
			if (visto[o])
				continue;
			alturas(l, i, j, &baja, &alta);
			if (todo_seco ? alta < 0.0f :
				baja < 0.0f || (l->tipos[o] & EE_SCN_CORTA) || alta - baja > PASO_ANDANDO ||
				l->ocupada[o])
				continue;
			visto[o] = 1;
			pila[n++] = (int32_t)o;
		}
	}
	free(pila);
}

/* Celdas secas y sin risco desde las que no se llega ni a una base ni al agua. */
static size_t cuenta_encerradas(const lectura *l, const int *ci, const int *cj, int n)
{
	static const int di[4] = { 1, 1, -1, -1 }, dj[4] = { 1, -1, 1, -1 };
	size_t celdas = l->paso * ((size_t)l->mj + 1), van = 0, k, mal = 0;
	int32_t *pila = (int32_t *)ee_malloc(celdas * sizeof *pila);
	unsigned char *visto = (unsigned char *)ee_calloc(celdas, 1);
	int i, j, d;

	/* al reves: desde las bases y desde todas las orillas a la vez */
	for (d = 0; d < n; d++) {
		pila[van] = (int32_t)((size_t)cj[d] * l->paso + (size_t)ci[d]);
		visto[pila[van++]] = 1;
	}
	for (j = 1; j < l->mj; j++)
		for (i = 2 - (j & 1); i < l->mi; i += 2) {
			float baja, alta;
			size_t o = (size_t)j * l->paso + (size_t)i;

			alturas(l, i, j, &baja, &alta);
			if (baja < 0.0f && !visto[o]) {
				visto[o] = 1;
				pila[van++] = (int32_t)o;
			}
		}
	while (van) {
		int32_t v = pila[--van];

		for (d = 0; d < 4; d++) {
			size_t o;

			i = v % (int)l->paso + di[d];
			j = v / (int)l->paso + dj[d];
			if (i < 1 || j < 1 || i >= l->mi || j >= l->mj)
				continue;
			o = (size_t)j * l->paso + (size_t)i;
			if (visto[o] || (l->tipos[o] & EE_SCN_CORTA))
				continue;
			visto[o] = 1;
			pila[van++] = (int32_t)o;
		}
	}
	for (j = 1; j < l->mj; j++)
		for (i = 2 - (j & 1); i < l->mi; i += 2) {
			k = (size_t)j * l->paso + (size_t)i;
			mal += !visto[k] && !(l->tipos[k] & EE_SCN_CORTA);
		}
	free(pila);
	free(visto);
	return mal;
}

/* Bits de agua que tocan a un vertice segun las alturas (docs/FORMATOS.md). */
static unsigned bits_de(const lectura *l, int i, int j)
{
	static const int di[4] = { -1, 0, 1, 0 }, dj[4] = { 0, 1, 0, -1 };
	unsigned bits = 1;
	int k;

	if (l->z[(size_t)j * l->paso + (size_t)i] >= 0.0f)
		return 0;
	for (k = 0; k < 4; k++) {
		float baja, alta;

		alturas(l, i + di[k], j + dj[k], &baja, &alta);
		if (alta >= 0.0f)
			bits |= 2u << k;
	}
	/* el espacio lleva el bit 7 en lugar del 0 */
	return l->tipos[(size_t)j * l->paso + (size_t)i] >> 15 ? (bits & ~1u) | 0x80u : bits;
}

/* Valida un mapa con las lecturas del motor. NULL si esta bien, o que falla. */
static const char *revisa(const ee_scn *s, const ee_mapgen_config *c, resumen *r,
		const ee_terrain_db *terrenos, const ee_economy_db *economia)
{
	const char *fallo = NULL;
	lectura l;
	unsigned char *visto = NULL;
	ee_sk_match partida;
	ee_scn_player jugadores[EE_SCN_MAX_PLAYERS];
	size_t k, seco = 0, mitad[2] = { 0, 0 }, encerradas;
	float salida[EE_MAPGEN_JUGADORES][2];
	int ci[EE_MAPGEN_JUGADORES], cj[EE_MAPGEN_JUGADORES]; /* sitio de cada inicio en la rejilla */
	int n = c->jugadores ? c->jugadores : 2;
	int i, j, e, n_jugadores = 0, isla = ee_mapgen_separa(c->forma);
	int primero = c->antiguo == EE_MAPGEN_PRIMERO;

	memset(r, 0, sizeof *r);
	r->baja = 1.0e9f;
	r->alta = -1.0e9f;
	memset(&partida, 0, sizeof partida);
	if (lee_mapa(s, &l) != 0) {
		libera_lectura(&l);
		return "el motor no lee el mapa";
	}
#define EXIGE(cond, texto) do { if (!(cond)) { fallo = (texto); goto fin; } } while (0)
	EXIGE((int)l.t.width == ee_mapgen_lado(c->tamano) && l.t.width == l.t.height,
		"tamano distinto del pedido");
	EXIGE(ee_scn_get_players(s, jugadores, EE_SCN_MAX_PLAYERS, &n_jugadores) == 0 &&
		n_jugadores == n, "no estan los jugadores pedidos");
	EXIGE(ee_salidas((float)l.t.width, (float)l.t.height, n > 2 ? c->bando : NULL, n, c->semilla,
		salida) == 0, "sin salidas");
	for (e = 0; e < n; e++) {
		ci[e] = n > 2 ? 2 * (int)salida[e][0] : (2 * e + 1) * l.mi / 4;
		cj[e] = n > 2 ? 2 * (int)salida[e][1] : l.mj / 2;
	}

	/* terreno: alturas, tipos y agua */
	for (j = 0; j <= l.mj; j++)
		for (i = 0; i <= l.mi; i++) {
			size_t o = (size_t)j * l.paso + (size_t)i;
			unsigned tipo = l.tipos[o] & 0xffu;
			float baja, alta;

			if ((i + j) & 1) {
				float z = l.z[o];

				if (z < r->baja && !(l.tipos[o] >> 15))
					r->baja = z;
				if (z > r->alta)
					r->alta = z;
				r->agua += z < 0.0f;
				EXIGE(((l.tipos[o] & ~EE_SCN_CORTA) >> 8) == bits_de(&l, i, j), "bits de agua o de orilla");
				if (terrenos)
					EXIGE(ee_terrain_get(terrenos, tipo), "tipo que no esta en dbterrain.dat");
				continue;
			}
			alturas(&l, i, j, &baja, &alta);
			seco += baja >= 0.0f;
			if (i > 0) /* el borde izquierdo toma el tipo de la celda de al lado */
				EXIGE(tipo != 26 || baja < 0.0f, "fondo marino en tierra");
		}
	EXIGE(r->baja > -5.0f && r->alta < 8.2f, "alturas fuera de lo medido en el juego");

	EXIGE(!l.espacio_mal, "espacio sin su tipo, su bit o su altura");
	EXIGE(ee_mapgen_bioma_expansion(c->bioma) ? r->agua == l.espacio &&
		l.espacio * (n > 2 ? 100 : 25) > l.t.n_samples : l.espacio == 0, "espacio de menos o de mas");

	/* objetos: dentro, uno por celda y cada uno en su medio */
	EXIGE(l.n_objetos == l.declarados && l.n_objetos > 0, "objetos que no se leen");
	for (k = 0; k < l.n_objetos; k++) {
		const ee_scn_object_placement *o = &l.objetos[k];
		int recurso = recurso_de(o->object_id);
		float baja, alta, x, y, menor = 0.0f;
		int suyo = 0;

		i = (int)(o->x_raw + o->y_raw) - (int)l.t.height;
		j = (int)o->y_raw - (int)o->x_raw + (int)l.t.height;
		EXIGE(i > 0 && j > 0 && i < l.mi && j < l.mj, "objeto fuera del mapa");
		EXIGE(l.ocupada[(size_t)j * l.paso + (size_t)i] == 1, "dos objetos en una celda");
		alturas(&l, i, j, &baja, &alta);
		/* arboles, minas y comida, siempre donde se pueda llegar a ellos */
		EXIGE(recurso == EE_RESOURCE_NONE || !(l.tipos[(size_t)j * l.paso + (size_t)i] & EE_SCN_CORTA),
			"recurso en un risco");
		EXIGE(ee_mapgen_es_marino(o->object_id) ? alta < 0.0f : baja >= 0.0f,
			"objeto de tierra en el agua o al reves");
		if (economia) {
			const ee_economy_object *d = ee_economy_get(economia, o->object_id);

			EXIGE(d, "objeto que no esta en dbobjects.dat");
			EXIGE((recurso != EE_RESOURCE_NONE ? (int)d->resource_type == recurso :
				d->resource_amount <= 0.0f), "recurso distinto en dbobjects.dat");
		}
		if (o->object_id == 315) {
			r->peces++;
			continue;
		}
		if (recurso == EE_RESOURCE_NONE)
			continue;
		r->por_recurso[recurso]++;
		mitad[2 * i > l.mi]++;
		ee_scn_world_to_cell(&l.t, (float)o->x_raw + 0.5f, (float)o->y_raw + 0.5f, &x, &y);
		for (e = 0; e < n; e++) {
			float dx = x - (float)ci[e] * 0.5f, dy = y - (float)cj[e] * 0.5f;

			if (dx * dx + dy * dy <= (float)(RADIO_CERCA * RADIO_CERCA))
				r->cerca[e][recurso]++;
			if (!e || dx * dx + dy * dy < menor) {
				menor = dx * dx + dy * dy;
				suyo = e;
			}
		}
		r->suyos[suyo][recurso == EE_RESOURCE_WOOD]++;
	}
	/* densidad por celda de tierra, hasta el tope de objetos de los mapas mayores,
	 * que tienen que caber todos en ee-play y en el lector */
	EXIGE(l.n_objetos <= MAX_OBJETOS_JUEGO, "mas objetos de los que admite ee-play");
	EXIGE(r->por_recurso[EE_RESOURCE_WOOD] * (primero ? 50 : 24) > seco ||
		r->por_recurso[EE_RESOURCE_WOOD] > (primero ? 60000 : 1000000), "pocos arboles");
	/* bancos de cuatro o mas; en los lagos y en las bahias estrechas puede no haber sitio */
	EXIGE(primero || !isla || ee_mapgen_bioma_expansion(c->bioma) ||
		r->peces * 700 > l.t.n_samples - seco, "pocos peces");
	for (e = EE_RESOURCE_FOOD; e <= EE_RESOURCE_IRON; e++)
		EXIGE(e == EE_RESOURCE_WOOD || r->por_recurso[e] * 3000 > seco ||
			r->por_recurso[e] > (primero ? 1200 : 6000), "pocos recursos");
	if (n == 2 || c->antiguo) {
		EXIGE(mitad[0] * 3 > mitad[1] && mitad[1] * 3 > mitad[0], "recursos mal repartidos");
	} else {
		/* nadie con menos de la mitad que otro en minas y comida */
		size_t menos = r->suyos[0][0], mas = menos;

		for (e = 1; e < n; e++) {
			menos = r->suyos[e][0] < menos ? r->suyos[e][0] : menos;
			mas = r->suyos[e][0] > mas ? r->suyos[e][0] : mas;
		}
		EXIGE(menos * 2 >= mas, "recursos mal repartidos entre jugadores");
	}

	/* inicios: llanos, secos e iguales */
	for (e = 0; e < n; e++) {
		for (j = cj[e] - 2 * RADIO_LLANO; j <= cj[e] + 2 * RADIO_LLANO; j++)
			for (i = ci[e] - 2 * RADIO_LLANO; i <= ci[e] + 2 * RADIO_LLANO; i++) {
				int di = i - ci[e], dj = j - cj[e];
				float z;

				if (((i + j) & 1) == 0 ||
					di * di + dj * dj > 4 * RADIO_LLANO * RADIO_LLANO)
					continue;
				z = l.z[(size_t)j * l.paso + (size_t)i];
				EXIGE(z > 0.75f && z < 0.8f, "inicio en cuesta o en el agua");
			}
	}
	/* con mas de dos, dos vecinos pueden contar tambien lo del otro */
	EXIGE(n > 2 || !memcmp(r->cerca[0], r->cerca[1], sizeof r->cerca[0]), "inicios desiguales");
	for (e = 0; e < n; e++)
		EXIGE(r->cerca[e][EE_RESOURCE_FOOD] >= 6 &&
			r->cerca[e][EE_RESOURCE_WOOD] >= (n > 2 ? 24 : 28) &&
			r->cerca[e][EE_RESOURCE_STONE] >= 2 && r->cerca[e][EE_RESOURCE_GOLD] >= 2 &&
			r->cerca[e][EE_RESOURCE_IRON] >= 2, "faltan recursos en los inicios");

	/* la capital, con las reglas de la partida */
	ee_sk_init(&partida, NULL, (float)l.t.width, (float)l.t.height, 1000.0f);
	partida.relieve = relieve;
	partida.relieve_datos = &l.t;
	for (k = 0; k < l.n_objetos; k++) {
		int recurso = recurso_de(l.objetos[k].object_id);
		float x, y;

		ee_scn_world_to_cell(&l.t, (float)l.objetos[k].x_raw + 0.5f,
			(float)l.objetos[k].y_raw + 0.5f, &x, &y);
		if (recurso != EE_RESOURCE_NONE)
			(void)ee_sk_add_source(&partida, l.objetos[k].object_id, (uint32_t)recurso, x, y,
				300.0f);
	}
	EXIGE(ee_sk_set_players(&partida, n, c->bando, c->semilla) == 0, "la partida no admite tantos");
	for (e = 0; e < n; e++) {
		const ee_sk_entity *capital;
		float dx, dy;

		ee_sk_start_team(&partida, e);
		capital = &partida.entities[partida.capital[e]];
		dx = capital->x - (float)ci[e] * 0.5f;
		dy = capital->y - (float)cj[e] * 0.5f;
		EXIGE(dx * dx + dy * dy <= (n > 2 ? 4.0f : 1.0f), "la capital no sale en su sitio");
	}

	/* nada de tierra encerrada entre riscos: cada trozo tiene una base o da al agua */
	if (!c->antiguo) {
		encerradas = cuenta_encerradas(&l, ci, cj, n);
		EXIGE(!encerradas, "tierra encerrada entre riscos");
	}

	/* caminos, y que se llegue a los recursos de cada inicio */
	visto = (unsigned char *)ee_calloc(l.paso * ((size_t)l.mj + 1), 1);
	recorre(&l, ci[0], cj[0], isla, visto);
	for (e = 1; e < n; e++) {
		int llega = visto[(size_t)cj[e] * l.paso + (size_t)ci[e]];
		int aliado = n > 2 && c->bando[0] && c->bando[0] == c->bando[e];

		r->unidas |= llega;
		EXIGE(isla ? !llega || aliado : llega, isla ? "islas unidas por tierra" : "bases sin camino");
	}
	if (isla) {
		memset(visto, 0, l.paso * ((size_t)l.mj + 1));
		for (e = 0; e < n; e++)
			recorre(&l, ci[e], cj[e], 0, visto);
	}
	for (k = 0; k < l.n_objetos; k++) {
		int recurso = recurso_de(l.objetos[k].object_id), di, dj, llega = 0;

		i = (int)(l.objetos[k].x_raw + l.objetos[k].y_raw) - (int)l.t.height;
		j = (int)l.objetos[k].y_raw - (int)l.objetos[k].x_raw + (int)l.t.height;
		for (e = 0; e < n; e++) {
			di = i - ci[e];
			dj = j - cj[e];
			if (di * di + dj * dj <= 4 * RADIO_CERCA * RADIO_CERCA)
				break;
		}
		if (recurso == EE_RESOURCE_NONE || recurso == EE_RESOURCE_WOOD || e == n)
			continue;
		for (di = -1; di <= 1; di += 2)
			for (dj = -1; dj <= 1; dj += 2)
				llega |= visto[(size_t)(j + dj) * l.paso + (size_t)(i + di)];
		EXIGE(llega, "recurso del inicio al que no se llega");
	}
#undef EXIGE
fin:
	ee_sk_free(&partida);
	free(visto);
	libera_lectura(&l);
	return fallo;
}

/* Las combinaciones que se prueban sin --completa: de los mapas de mas de 512 de
 * lado, cada forma con un bioma en el primero y una sola en los demas, que tardan
 * segundos cada una. */
static int toca_probar(const ee_mapgen_config *c)
{
	int lado = ee_mapgen_lado(c->tamano);

	if (lado <= 512)
		return 1;
	if (c->bioma != (c->forma + ee_mapgen_codigo(c->tamano)) % EE_MAPGEN_BIOMAS)
		return 0;
	return lado <= 1024 || c->forma == (lado <= 2048 ? EE_MAPGEN_ISLAS : EE_MAPGEN_TIERRAS_ALTAS);
}

/* De tres jugadores a los que caben, por libre y en dos bandos, hasta 280 de lado. */
static void comprueba_jugadores(uint32_t semillas, unsigned long *mapas, unsigned long *fallos)
{
	ee_mapgen_config c = { 0, 0, 0, 0, 0, { 0 }, 0 };
	uint32_t h = 2166136261u;
	unsigned long van = 0;

	c.antiguo = reparto;
	for (c.tamano = 0; ee_mapgen_lado(c.tamano) && ee_mapgen_lado(c.tamano) <= 280; c.tamano++)
		for (c.forma = 0; ee_mapgen_nombre_forma(c.forma); c.forma++) {
			int caben = ee_mapgen_caben(c.tamano, c.forma);

			if (reparto && c.forma > EE_MAPGEN_LLANURAS)
				break;
			for (c.jugadores = 3; c.jugadores <= caben; c.jugadores++)
				for (c.semilla = 1; c.semilla <= 2 * semillas; c.semilla++) {
					const char *fallo;
					resumen r;
					ee_scn s;
					int k;

					c.bioma = (int)(c.semilla + (uint32_t)(c.jugadores + c.forma)) % EE_MAPGEN_BIOMAS;
					for (k = 0; k < EE_MAPGEN_JUGADORES; k++)
						c.bando[k] = c.semilla & 1u && k < c.jugadores ? 1 + k % 2 : 0;
					van++;
					if (ee_mapgen_crea(&c, &s) != 0) {
						printf("  %d/%d/%d semilla %lu con %d jugadores: no se pudo crear\n",
							c.tamano, c.bioma, c.forma, (unsigned long)c.semilla, c.jugadores);
						++*fallos;
						continue;
					}
					h = (h ^ suma_de_control(&s)) * 16777619u;
					fallo = revisa(&s, &c, &r, NULL, NULL);
					if (fallo) {
						printf("  %s con %d jugadores%s: %s\n", s.name, c.jugadores,
							c.bando[0] ? " en dos bandos" : "", fallo);
						++*fallos;
					}
					ee_scn_free(&s);
				}
			c.jugadores = caben + 1;
			if (caben < EE_MAPGEN_JUGADORES) {
				ee_scn s;

				if (ee_mapgen_crea(&c, &s) == 0) {
					printf("  se crea un mapa en el que no caben\n");
					++*fallos;
					ee_scn_free(&s);
				}
			}
		}
	printf("de 3 a %d jugadores: suma %08lx, %lu mapas\n", EE_MAPGEN_JUGADORES, (unsigned long)h, van);
	*mapas += van;
}

/* Partes de la comprobacion, para lanzarlas a la vez: hasta 200 de lado, hasta 512, hasta
 * 1280, las de mas de dos jugadores y las que solo hay en 64 bits. 0 es todo. */
static int es_de_la_parte(int parte, int lado)
{
	return !parte || parte == (lado <= 200 ? 1 : lado <= 512 ? 2 : lado < 2048 ? 3 : 5);
}

/* Los mapas de las partidas guardadas de antes no pueden cambiar: se rehacen con la semilla. */
static unsigned long comprueba_los_de_antes(void)
{
	static const uint32_t suma[EE_MAPGEN_LLANURAS + 1][2] = {
		{ 0x720c93a4u, 0x255f3eacu },
		{ 0xb1673022u, 0x1897db91u },
		{ 0x0d62d2e9u, 0x67613b0eu },
		{ 0x255d7cc7u, 0xdf67f9cfu },
		{ 0x3d5c8fadu, 0xc291fe8eu }
	};
	unsigned long fallos = 0;
	int forma, k;

	for (forma = 0; forma <= EE_MAPGEN_LLANURAS; forma++)
		for (k = 0; k < 2; k++) {
			ee_mapgen_config c = { 5, 1, 0, 0, 3, { 0 }, 0 };
			ee_scn s;

			c.bioma = c.forma = forma;
			c.antiguo = k ? EE_MAPGEN_SEGUNDO : EE_MAPGEN_PRIMERO;
			if (ee_mapgen_crea(&c, &s) != 0) {
				fallos++;
				continue;
			}
			if (suma_de_control(&s) != suma[forma][k]) {
				printf("  %s: ya no sale como en las partidas guardadas\n", s.name);
				fallos++;
			}
			ee_scn_free(&s);
		}
	return fallos;
}

static int comprueba_todo(uint32_t semillas, int completa, int parte, const char *datos)
{
	ee_terrain_db *terrenos = NULL;
	ee_economy_db economia;
	ee_mapgen_config c = { 0, 0, 0, 0, 0, { 0 }, 0 };
	unsigned long mapas = 0, fallos = 0, vueltas = 0;
	ee_scn s;
	resumen r;

	memset(&economia, 0, sizeof economia);
	if (datos) {
		ee_ssa archivo;

		terrenos = (ee_terrain_db *)ee_calloc(1, sizeof *terrenos);
		if (ee_ssa_open(&archivo, datos) != 0 || ee_terrain_load(&archivo, terrenos) != 0 ||
			ee_economy_load(&archivo, &economia) != 0)
			ee_fatal("no se pudieron leer las bases de '%s'", datos);
		ee_ssa_close(&archivo);
	}
	c.antiguo = reparto;
	for (c.tamano = 0; ee_mapgen_nombre_tamano(c.tamano); c.tamano++) {
		uint32_t h = 2166136261u;
		size_t objetos = 0;
		/* de los mayores, una semilla: tardan mas que todos los demas */
		uint32_t n = completa || ee_mapgen_lado(c.tamano) <= 200 ? semillas : 1;

		if (!es_de_la_parte(parte, ee_mapgen_lado(c.tamano)))
			continue;

		for (c.forma = 0; ee_mapgen_nombre_forma(c.forma) &&
			(!reparto || c.forma <= EE_MAPGEN_LLANURAS); c.forma++)
			for (c.bioma = 0; ee_mapgen_nombre_bioma(c.bioma); c.bioma++)
				for (c.semilla = 1; c.semilla <= n; c.semilla++) {
					const char *fallo;
					int con_datos, k;

					if (!completa && !toca_probar(&c))
						continue;
					mapas++;
					if (ee_mapgen_crea(&c, &s) != 0) {
						printf("  %d/%d/%d semilla %lu: no se pudo crear\n", c.tamano,
							c.bioma, c.forma, (unsigned long)c.semilla);
						fallos++;
						continue;
					}
					h = (h ^ suma_de_control(&s)) * 16777619u;
					/* con los datos del juego base no se mira lo de la expansion */
					con_datos = terrenos && (!ee_mapgen_bioma_expansion(c.bioma) ||
						ee_terrain_get(terrenos, TIPO_ESPACIO));
					fallo = revisa(&s, &c, &r, con_datos ? terrenos : NULL,
						con_datos ? &economia : NULL);
					if (!fallo && c.semilla == 1 && c.bioma == c.forma) {
						ee_scn otra;

						vueltas++;
						if (!ida_y_vuelta(&s))
							fallo = "el .scn escrito no vuelve igual";
						else if (ee_mapgen_crea(&c, &otra) != 0)
							fallo = "la segunda vez no se crea";
						else {
							if (suma_de_control(&otra) != suma_de_control(&s))
								fallo = "la segunda vez sale distinto";
							ee_scn_free(&otra);
						}
					}
					if (fallo) {
						printf("  %s: %s\n", s.name, fallo);
						fallos++;
					}
					for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++)
						objetos += r.por_recurso[k];
					ee_scn_free(&s);
				}
		printf("%-10s %d x %d: suma %08lx, %lu recursos\n", ee_mapgen_nombre_tamano(c.tamano),
			ee_mapgen_lado(c.tamano), ee_mapgen_lado(c.tamano), (unsigned long)h,
			(unsigned long)objetos);
	}
	if (!parte || parte == 4)
		comprueba_jugadores(semillas, &mapas, &fallos);
	if (!reparto && (!parte || parte == 1))
		fallos += comprueba_los_de_antes();
	/* fuera de rango no se crea nada */
	memset(&c, 0, sizeof c);
	c.bioma = EE_MAPGEN_BIOMAS;
	if (ee_mapgen_crea(&c, &s) == 0) {
		printf("  se acepta un bioma que no existe\n");
		fallos++;
	}
	/* ni en 32 bits los que solo hay en 64; y cada codigo vuelve a su tamano */
	c.bioma = 0;
	for (c.tamano = 0; c.tamano <= EE_MAPGEN_TAMANOS; c.tamano++) {
		if (!ee_mapgen_lado(c.tamano) && ee_mapgen_crea(&c, &s) == 0) {
			printf("  se crea un tamano que no existe\n");
			fallos++;
			ee_scn_free(&s);
		}
		if (c.tamano < EE_MAPGEN_TAMANOS &&
			ee_mapgen_de_codigo(ee_mapgen_codigo(c.tamano)) != c.tamano) {
			printf("  el codigo del tamano %d no vuelve\n", c.tamano);
			fallos++;
		}
	}
	printf("%lu mapas, %lu escritos y vueltos a leer, %lu fallos\n", mapas, vueltas, fallos);
	free(terrenos);
	ee_economy_free(&economia);
	return fallos ? 1 : 0;
}

static void muestra(const ee_scn *s, const ee_mapgen_config *c)
{
	resumen r;
	const char *fallo = revisa(s, c, &r, NULL, NULL);
	size_t vertices = 2 * (size_t)ee_mapgen_lado(c->tamano) *
		((size_t)ee_mapgen_lado(c->tamano) + 1);
	int e;

	printf("%s: %s\n", s->name, s->description);
	printf("  suma %08lx; %lu y %lu bytes de terreno y mundo\n",
		(unsigned long)suma_de_control(s), (unsigned long)s->block[0].size,
		(unsigned long)s->block[1].size);
	printf("  alturas %.3f..%.3f; %lu %% de agua o espacio; bases %s\n", r.baja, r.alta,
		(unsigned long)(r.agua * 100 / vertices), r.unidas ? "unidas por tierra" :
		"separadas");
	printf("  arboles %lu, comida %lu, piedra %lu, oro %lu, hierro %lu, peces %lu\n",
		(unsigned long)r.por_recurso[EE_RESOURCE_WOOD],
		(unsigned long)r.por_recurso[EE_RESOURCE_FOOD],
		(unsigned long)r.por_recurso[EE_RESOURCE_STONE],
		(unsigned long)r.por_recurso[EE_RESOURCE_GOLD],
		(unsigned long)r.por_recurso[EE_RESOURCE_IRON], (unsigned long)r.peces);
	for (e = 0; e < (c->jugadores ? c->jugadores : 2); e++)
		printf("  a %d celdas del inicio %d: arboles %lu, comida %lu, piedra %lu, oro %lu, "
			"hierro %lu\n", RADIO_CERCA, e + 1, (unsigned long)r.cerca[e][EE_RESOURCE_WOOD],
			(unsigned long)r.cerca[e][EE_RESOURCE_FOOD],
			(unsigned long)r.cerca[e][EE_RESOURCE_STONE],
			(unsigned long)r.cerca[e][EE_RESOURCE_GOLD],
			(unsigned long)r.cerca[e][EE_RESOURCE_IRON]);
	for (e = 0; e < (c->jugadores ? c->jugadores : 2); e++)
		printf("  mas cerca del inicio %d que de otro: minas y comida %lu, arboles %lu\n", e + 1,
			(unsigned long)r.suyos[e][0], (unsigned long)r.suyos[e][1]);
	if (fallo)
		ee_fatal("el mapa no cumple: %s", fallo);
}

int main(int argc, char **argv)
{
	ee_mapgen_config c = { 1, 2, EE_MAPGEN_TEMPLADO, EE_MAPGEN_CONTINENTE, 0, { 0 }, 0 };
	const char *png = NULL, *scn = NULL, *datos = NULL;
	uint32_t semillas = 2;
	int check = 0, completa = 0, parte = 0, i;
	ee_scn s;

	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--check")) {
			check = 1;
			continue;
		}
		if (!strcmp(argv[i], "--antiguo")) {
			c.antiguo = reparto = EE_MAPGEN_PRIMERO;
			continue;
		}
		if (!strcmp(argv[i], "--anterior")) {
			c.antiguo = reparto = EE_MAPGEN_SEGUNDO;
			continue;
		}
		if (!strcmp(argv[i], "--completa")) {
			completa = 1;
			continue;
		}
		if (i + 1 >= argc)
			usage();
		if (!strcmp(argv[i], "--semilla"))
			c.semilla = numero(argv[++i], UINT32_MAX);
		else if (!strcmp(argv[i], "--semillas"))
			semillas = numero(argv[++i], 1000000);
		else if (!strcmp(argv[i], "--tamano"))
			c.tamano = (int)numero(argv[++i], EE_MAPGEN_TAMANOS - 1);
		else if (!strcmp(argv[i], "--bioma"))
			c.bioma = (int)numero(argv[++i], EE_MAPGEN_BIOMAS - 1);
		else if (!strcmp(argv[i], "--forma"))
			c.forma = (int)numero(argv[++i], EE_MAPGEN_FORMAS - 1);
		else if (!strcmp(argv[i], "--parte"))
			parte = (int)numero(argv[++i], 5);
		else if (!strcmp(argv[i], "--jugadores"))
			c.jugadores = (int)numero(argv[++i], EE_MAPGEN_JUGADORES);
		else if (!strcmp(argv[i], "--bandos"))
			lee_bandos(argv[++i], &c);
		else if (!strcmp(argv[i], "--png"))
			png = argv[++i];
		else if (!strcmp(argv[i], "--scn"))
			scn = argv[++i];
		else if (!strcmp(argv[i], "--assets"))
			datos = argv[++i];
		else
			usage();
	}
	if (check)
		return comprueba_todo(semillas, completa, parte, datos);
	if (argc == 1)
		usage();
	if (!ee_mapgen_lado(c.tamano))
		ee_fatal("ese tamano solo existe en la version de 64 bits");
	if (ee_mapgen_crea(&c, &s) != 0)
		ee_fatal("no se pudo crear el mapa");
	muestra(&s, &c);
	if (png) {
		lectura l;

		if (lee_mapa(&s, &l) != 0 || dibuja(&l, &c, png) != 0)
			ee_fatal("no se pudo escribir '%s'", png);
		libera_lectura(&l);
	}
	if (scn) {
		bufer b;
		FILE *f = fopen(scn, "wb");

		archiva(&s, &b);
		if (!f || fwrite(b.d, 1, b.n, f) != b.n || fclose(f) != 0)
			ee_fatal("no se pudo escribir '%s'", scn);
		free(b.d);
	}
	ee_scn_free(&s);
	return 0;
}
