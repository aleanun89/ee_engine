/* SPDX-License-Identifier: GPL-3.0-only */
/* Suelo del mapa: malla del rombo, texturas con transiciones y agua.
 *
 * Todo lo que llega a la imagen se calcula con sumas, productos, divisiones y
 * raices en float (y con enteros en las texturas), para que 32 y 64 bits den los
 * mismos bytes. */
#include "ee/suelo.h"
#include "ee/hilos.h"

#include "ee/ee.h"
#include "ee/terrain.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Como en src/render.c: las mismas cuentas que sin SSE2, varias a la vez. */
#if defined(__SSE2__) && !defined(EE_SIN_SSE)
#define EE_CON_SSE
#include <emmintrin.h>
#endif

/* Lado de un bloque de descarte, en puntos de la semirrejilla (16 celdas). */
#define LADO_BLOQUE 32
/* Puntos por lado que toca un bloque: los suyos y uno mas por cada borde. */
#define LADO_CACHE (LADO_BLOQUE + 2)
/* Tipo de terreno del agua en dbterrain.dat ("Ocean Water"). */
#define TIPO_AGUA 46
/* Celdas del rombo que cubre el dibujo del agua (divide a 16): cuatro veces un
 * fotograma, que mide 64 texeles y va a 32 por celda. */
#define CELDAS_AGUA 8
/* Bytes de un fotograma con todos sus niveles: 256^2 + 128^2 + ... + 1. */
#define BYTES_AGUA 87381
/* Por debajo de estos pixeles por celda se dibuja la vista lejana. */
#define PIXELES_LEJOS 5.0f
/* Por celda del rombo: los bloques por debajo de estos van sin textura... */
#define PIXELES_MEDIO 5.0f
/* ...y las celdas de una sola textura por debajo de estos, sin su centro. */
#define PIXELES_CENTRO 12.0f
/* Capas distintas que pueden coincidir en un triangulo: la de su celda, la de la
 * celda de enfrente y las otras dos de cada esquina. */
#define MAX_MEZCLA 6

/* ------------------------------------------------------------ preparacion */

/* Color de los tipos sin textura en el juego. */
static const unsigned char color_liso[3] = { 105, 132, 82 };

static int es_potencia(int n)
{
	return n > 0 && (n & (n - 1)) == 0;
}

static inline int claridad(unsigned r, unsigned g, unsigned b)
{
	return (int)((r * 77u + g * 150u + b * 29u) >> 8);
}

/* Rellena los datos derivados de una capa a partir de su imagen. */
static void remata_capa(ee_suelo_capa *c, int celdas)
{
	const unsigned char *ultimo;
	int k, w, h;

	c->lado = c->imagen.width;
	c->celdas = celdas;
	c->n_niveles = c->imagen.n_mips + 1;
	if (c->n_niveles > EE_SUELO_MAX_NIVELES)
		c->n_niveles = EE_SUELO_MAX_NIVELES;
	for (k = 0; k < c->n_niveles; k++)
		c->nivel[k] = ee_image_level(&c->imagen, k, &w, &h);
	ultimo = ee_image_level(&c->imagen, c->imagen.n_mips, &w, &h);
	memcpy(c->media, ultimo, 3);
	c->brillo = claridad(c->media[0], c->media[1], c->media[2]);
}

static int misma_ruta(const char *a, const char *b)
{
	for (; *a && *b; a++, b++) {
		int x = *a >= 'A' && *a <= 'Z' ? *a + 32 : *a;
		int y = *b >= 'A' && *b <= 'Z' ? *b + 32 : *b;

		if (x != y)
			return 0;
	}
	return *a == *b;
}

/* Dibujo del agua a partir de un fotograma: lo que su brillo se aparta del medio,
 * repetido y sumado a si mismo cuatro veces mayor y girado, para que no se vea
 * la repeticion. */
static void prepara_dibujo_agua(const ee_image *im, unsigned char *o)
{
	const int n = EE_SUELO_AGUA_LADO, m = EE_SUELO_AGUA_LADO / 4;
	int brillo[(EE_SUELO_AGUA_LADO / 4) * (EE_SUELO_AGUA_LADO / 4)];
	int x, y, lado, w, h, media;
	const unsigned char *ultimo = ee_image_level(im, im->n_mips, &w, &h);

	media = claridad(ultimo[0], ultimo[1], ultimo[2]);
	for (x = 0; x < m * m; x++)
		brillo[x] = claridad(im->px[x * 4], im->px[x * 4 + 1], im->px[x * 4 + 2]) - media;
	for (y = 0; y < n; y++)
		for (x = 0; x < n; x++) {
			int gx = y >> 2, gy = x >> 2, fx = y & 3, fy = x & 3;
			int gx1 = (gx + 1) % m, gy1 = (gy + 1) % m;
			int grande = brillo[gy * m + gx] * (4 - fx) * (4 - fy) +
				brillo[gy * m + gx1] * fx * (4 - fy) +
				brillo[gy1 * m + gx] * (4 - fx) * fy +
				brillo[gy1 * m + gx1] * fx * fy;
			int v = 128 + (brillo[(y % m) * m + x % m] * 80 + grande * 2) / 128;

			o[y * n + x] = (unsigned char)(v < 0 ? 0 : v > 255 ? 255 : v);
		}
	for (lado = n; lado > 1; lado /= 2) {
		const unsigned char *de = o;

		o += lado * lado;
		for (y = 0; y < lado / 2; y++)
			for (x = 0; x < lado / 2; x++) {
				const unsigned char *p = de + 2 * y * lado + 2 * x;

				o[y * (lado / 2) + x] = (unsigned char)((p[0] + p[1] + p[lado] +
					p[lado + 1] + 2) / 4);
			}
	}
}

/* Carga una capa por cada textura distinta que use el mapa y anota en
 * `capa_de` la de cada tipo. */
static int carga_capas(ee_suelo *s, const uint16_t *tipos, size_t n_puntos, ee_ssa *archivo,
		ee_ssa *reserva, unsigned char capa_de[256])
{
	ee_terrain_db *db = (ee_terrain_db *)ee_calloc(1, sizeof *db);
	const ee_terrain_entry *de_capa[256];
	const ee_terrain_entry *mar;
	unsigned char usado[256] = { 0 };
	unsigned id, k;
	size_t p;

	if (ee_terrain_load(archivo, db) != 0) {
		free(db);
		return -1;
	}
	for (p = 0; p < n_puntos; p++)
		usado[tipos[p] & 0xff] = 1;
	s->capas = (ee_suelo_capa *)ee_calloc(256, sizeof *s->capas);
	for (id = 0; id < 256; id++) {
		const ee_terrain_entry *e = ee_terrain_get(db, id);
		ee_suelo_capa *c;

		if (!usado[id])
			continue;
		for (k = 0; k < s->n_capas; k++)
			if (e == de_capa[k] || (e && de_capa[k] &&
				misma_ruta(e->path, de_capa[k]->path)))
				break;
		capa_de[id] = (unsigned char)k;
		if (k < s->n_capas)
			continue;
		de_capa[k] = e;
		c = &s->capas[s->n_capas++];
		memcpy(c->media, color_liso, 3);
		c->brillo = 118;
		c->celdas = 1;
		if (!e || e->tiles_x != e->tiles_y || !es_potencia((int)e->tiles_x) ||
			ee_terrain_load_mosaic(archivo, reserva, e, &c->imagen) != 0)
			continue;
		if (c->imagen.width != c->imagen.height || !es_potencia(c->imagen.width) ||
			c->imagen.width > 2048) {
			ee_image_free(&c->imagen);
			continue;
		}
		remata_capa(c, (int)e->tiles_x);
		s->n_texturas++;
	}
	/* los ficheros del agua no forman un mosaico: son fotogramas */
	mar = ee_terrain_get(db, TIPO_AGUA);
	for (k = 0; mar && k < EE_SUELO_MAX_FOTOGRAMAS && k < mar->tiles_x; k++) {
		ee_image im;

		if (ee_terrain_load_image(archivo, mar, k + 1, &im) != 0 &&
			(!reserva || ee_terrain_load_image(reserva, mar, k + 1, &im) != 0))
			break;
		if (im.width != EE_SUELO_AGUA_LADO / 4 || im.height != EE_SUELO_AGUA_LADO / 4) {
			ee_image_free(&im);
			break;
		}
		if (!s->agua)
			s->agua = (unsigned char *)ee_malloc((size_t)BYTES_AGUA *
				EE_SUELO_MAX_FOTOGRAMAS);
		prepara_dibujo_agua(&im, s->agua + (size_t)BYTES_AGUA * k);
		ee_image_free(&im);
		s->n_agua++;
	}
	free(db);
	return 0;
}

/* Ruido de valor: un valor 0..1 por nudo de una rejilla de lado `lado` puntos,
 * interpolado con una curva suave. */
static float nudo(uint32_t x, uint32_t y, uint32_t semilla)
{
	uint32_t h = x * 374761393u + y * 668265263u + semilla * 2147483647u;

	h = (h ^ (h >> 13)) * 1274126177u;
	h ^= h >> 16;
	return (float)(h & 0xffffu) / 65535.0f;
}

static float ruido(size_t i, size_t j, size_t lado, uint32_t semilla)
{
	uint32_t x = (uint32_t)(i / lado), y = (uint32_t)(j / lado);
	float fx = (float)(i % lado) / (float)lado, fy = (float)(j % lado) / (float)lado;
	float a, b;

	fx = fx * fx * (3.0f - 2.0f * fx);
	fy = fy * fy * (3.0f - 2.0f * fy);
	a = nudo(x, y, semilla) * (1.0f - fx) + nudo(x + 1, y, semilla) * fx;
	b = nudo(x, y + 1, semilla) * (1.0f - fx) + nudo(x + 1, y + 1, semilla) * fx;
	return a * (1.0f - fy) + b * fy;
}

/* Alturas de los vertices en el orden del .scn y, en los centros de celda, la
 * media de sus esquinas: es la superficie bilineal del juego en ese punto. */
static void prepara_alturas(ee_suelo *s, const ee_scn_terrain *t)
{
	size_t mw = 2 * (size_t)s->ancho, mh = 2 * (size_t)s->alto, d, i, j, k = 0;

	for (d = 1; d <= mw + mh; d += 2) {
		size_t desde = d > mh ? d - mh : 0, hasta = d < mw ? d : mw;

		for (i = desde; i <= hasta && k < t->n_samples; i++, k++) {
			float z = ee_scn_f32(t->records + k * 44, 0);

			/* una altura absurda romperia la proyeccion */
			if (!(z > -10000.0f && z < 10000.0f))
				z = 0.0f;
			s->z[(d - i) * s->paso + i] = z;
		}
	}
	for (j = 0; j <= mh; j++)
		for (i = j & 1; i <= mw; i += 2) {
			size_t p = j * s->paso + i;
			float suma = 0.0f, n = 0.0f;

			if (i > 0) { suma += s->z[p - 1]; n += 1.0f; }
			if (i < mw) { suma += s->z[p + 1]; n += 1.0f; }
			if (j > 0) { suma += s->z[p - s->paso]; n += 1.0f; }
			if (j < mh) { suma += s->z[p + s->paso]; n += 1.0f; }
			s->z[p] = suma / n;
		}
}

/* Luz de cada punto: normal por diferencias centrales de las alturas a una
 * celda de distancia, por una variacion de tono amplia y suave. */
static void prepara_luz(ee_suelo *s)
{
	/* de la misma direccion que la de los modelos, pero mas rasante */
	static const float luz[3] = { 0.35f, -0.52f, 0.78f };
	size_t mw = 2 * (size_t)s->ancho, mh = 2 * (size_t)s->alto, i, j;

	for (j = 0; j <= mh; j++)
		for (i = 0; i <= mw; i++) {
			size_t i0 = i > 1 ? i - 2 : i & 1, i1 = i + 2 <= mw ? i + 2 : mw - ((mw - i) & 1);
			size_t j0 = j > 1 ? j - 2 : j & 1, j1 = j + 2 <= mh ? j + 2 : mh - ((mh - j) & 1);
			const float *z = s->z;
			float dx = 0.0f, dy = 0.0f, l, nd, tono;

			if (i1 > i0)
				dx = (z[j * s->paso + i1] - z[j * s->paso + i0]) * 2.0f / (float)(i1 - i0);
			if (j1 > j0)
				dy = (z[j1 * s->paso + i] - z[j0 * s->paso + i]) * 2.0f / (float)(j1 - j0);
			/* se combina con la pendiente entre puntos contiguos, que
			 * conserva los escalones de una sola celda */
			if (i > 0 && i < mw)
				dx = 0.5f * dx + 0.5f * (z[j * s->paso + i + 1] - z[j * s->paso + i - 1]);
			if (j > 0 && j < mh)
				dy = 0.5f * dy + 0.5f * (z[(j + 1) * s->paso + i] - z[(j - 1) * s->paso + i]);
			l = sqrtf(dx * dx + dy * dy + 1.0f);
			nd = (-dx * luz[0] - dy * luz[1] + luz[2]) / l;
			if (nd < 0.0f)
				nd = 0.0f;
			tono = 0.86f + 0.16f * ruido(i, j, 46, 1) + 0.12f * ruido(i, j, 13, 2);
			s->luz[j * s->paso + i] = (0.42f + 0.72f * nd) * tono;
		}
}

/* Marca las celdas con vecinas de otra capa y las que tocan el agua, y calcula
 * la caja de cada bloque. */
static void prepara_celdas(ee_suelo *s)
{
	long mw = 2 * (long)s->ancho, mh = 2 * (long)s->alto, paso = (long)s->paso, i, j;
	size_t b;

	for (b = 0; b < (size_t)s->bloques_x * s->bloques_y; b++) {
		s->bloques[b].zmin = 1.0e30f;
		s->bloques[b].zmax = -1.0e30f;
	}
	for (j = 0; j <= mh; j++)
		for (i = j & 1; i <= mw; i += 2) {
			static const int vecina[8][2] = { { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 },
				{ 2, 0 }, { -2, 0 }, { 0, 2 }, { 0, -2 } };
			ee_suelo_bloque *bl = &s->bloques[(size_t)(j / LADO_BLOQUE) * s->bloques_x +
				(size_t)(i / LADO_BLOQUE)];
			long p = j * paso + i;
			int k;

			for (k = 0; k < 8; k++) {
				long x = i + vecina[k][0], y = j + vecina[k][1];

				if (x >= 0 && y >= 0 && x <= mw && y <= mh &&
					s->capa[y * paso + x] != s->capa[p])
					s->marca[p] |= EE_SUELO_MEZCLA;
			}
			for (k = 0; k < 4; k++) {
				long x = i + (k == 0) - (k == 1), y = j + (k == 2) - (k == 3);
				float z;

				if (x < 0 || y < 0 || x > mw || y > mh)
					continue;
				z = s->z[y * paso + x];
				if (z < 0.0f)
					s->marca[p] |= EE_SUELO_AGUA;
				if (z < bl->zmin)
					bl->zmin = z;
				if (z > bl->zmax)
					bl->zmax = z;
			}
		}
}

/* Color de cada punto sin texturas (la media de las celdas que lo tocan, por la
 * luz) y, en la rejilla, el de la vista lejana. Cada nivel de esta promedia su
 * entorno para que no parpadee al mover la camara. */
static void prepara_lejos(ee_suelo *s)
{
	long w = (long)s->ancho, h = (long)s->alto, x, y;
	int n, k;

	s->medio = (unsigned char *)ee_malloc(s->paso * (size_t)(2 * h + 1) * 3);
	for (y = 0; y <= 2 * h; y++)
		for (x = 0; x <= 2 * w; x++) {
			static const int cerca[2][5][2] = {
				{ { 0, 0 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } },
				{ { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 0, 0 } } };
			size_t p = (size_t)y * s->paso + (size_t)x;
			int impar = (int)((x + y) & 1), luz = (int)(s->luz[p] * 256.0f);
			int suma[3] = { 0, 0, 0 }, peso = 0;

			/* un centro es sobre todo de su celda; un vertice, de las cuatro */
			for (n = 0; n < (impar ? 4 : 5); n++) {
				long i = x + cerca[impar][n][0], j = y + cerca[impar][n][1];
				int q = !impar && n == 0 ? 4 : 1;
				const unsigned char *c;

				if (i < 0 || j < 0 || i > 2 * w || j > 2 * h)
					continue;
				c = s->capas[s->capa[(size_t)j * s->paso + (size_t)i]].media;
				for (k = 0; k < 3; k++)
					suma[k] += c[k] * q;
				peso += q;
			}
			for (k = 0; k < 3; k++) {
				int v = suma[k] * luz / (peso * 256);

				s->medio[p * 3 + (size_t)k] = (unsigned char)(v > 255 ? 255 : v);
			}
		}
	for (n = 0; n < EE_SUELO_LEJOS; n++)
		s->lejos[n] = (unsigned char *)ee_malloc((size_t)(w + 1) * (size_t)(h + 1) * 3);
	for (y = 0; y <= h; y++)
		for (x = 0; x <= w; x++)
			memcpy(s->lejos[0] + (y * (w + 1) + x) * 3,
				s->medio + ((size_t)(2 * y) * s->paso + (size_t)(2 * x)) * 3, 3);
	for (n = 1; n < EE_SUELO_LEJOS; n++) {
		long r = (long)1 << (n - 1);

		for (y = 0; y <= h; y++)
			for (x = 0; x <= w; x++) {
				int suma[3] = { 0, 0, 0 }, peso = 0;
				long a, b;

				for (b = -1; b <= 1; b++)
					for (a = -1; a <= 1; a++) {
						long xx = x + a * r, yy = y + b * r;
						int q = (2 - (a != 0)) * (2 - (b != 0));
						const unsigned char *c;

						if (xx < 0 || yy < 0 || xx > w || yy > h)
							continue;
						c = s->lejos[n - 1] + (yy * (w + 1) + xx) * 3;
						for (k = 0; k < 3; k++)
							suma[k] += c[k] * q;
						peso += q;
					}
				for (k = 0; k < 3; k++)
					s->lejos[n][(y * (w + 1) + x) * 3 + k] =
						(unsigned char)(suma[k] / peso);
			}
	}
}

int ee_suelo_crea(ee_suelo *s, const ee_scn_terrain *t, ee_ssa *archivo, ee_ssa *reserva)
{
	unsigned char capa_de[256] = { 0 };
	uint16_t *tipos;
	size_t n, p;

	if (!s)
		return -1;
	memset(s, 0, sizeof *s);
	if (!t || !archivo || !t->records || t->n_records < t->n_samples || !t->width ||
		!t->height || t->width > 16384 || t->height > 16384)
		return -1;
	tipos = ee_terrain_types(t);
	if (!tipos)
		return -1;
	s->ancho = t->width;
	s->alto = t->height;
	s->paso = 2 * (size_t)t->width + 1;
	n = s->paso * (2 * (size_t)t->height + 1);
	if (carga_capas(s, tipos, n, archivo, reserva, capa_de) != 0) {
		free(tipos);
		ee_suelo_libera(s);
		return -1;
	}
	s->z = (float *)ee_calloc(n, sizeof *s->z);
	s->luz = (float *)ee_calloc(n, sizeof *s->luz);
	s->capa = (unsigned char *)ee_calloc(n, 1);
	s->marca = (unsigned char *)ee_calloc(n, 1);
	for (p = 0; p < n; p++)
		s->capa[p] = capa_de[tipos[p] & 0xff];
	free(tipos);
	s->bloques_x = 2 * s->ancho / LADO_BLOQUE + 1;
	s->bloques_y = 2 * s->alto / LADO_BLOQUE + 1;
	s->bloques = (ee_suelo_bloque *)ee_calloc((size_t)s->bloques_x * s->bloques_y,
		sizeof *s->bloques);
	prepara_alturas(s, t);
	prepara_luz(s);
	prepara_celdas(s);
	prepara_lejos(s);
	return 0;
}

void ee_suelo_libera(ee_suelo *s)
{
	unsigned k;

	if (!s)
		return;
	for (k = 0; s->capas && k < s->n_capas; k++)
		ee_image_free(&s->capas[k].imagen);
	for (k = 0; k < EE_SUELO_LEJOS; k++)
		free(s->lejos[k]);
	free(s->medio);
	free(s->capas);
	free(s->agua);
	free(s->z);
	free(s->luz);
	free(s->capa);
	free(s->marca);
	free(s->bloques);
	memset(s, 0, sizeof *s);
}

/* ------------------------------------------------------------------- agua */

/* Aspecto del agua segun el fondo, en centesimas de unidad de altura. */
#define PASOS_AGUA 256
typedef struct {
	int alfa;      /* 0..256: cuanto tapa el fondo */
	int color[3];
	int espuma;    /* 0..256 */
} ee_agua_paso;

static void prepara_agua(ee_agua_paso tabla[PASOS_AGUA])
{
	static const float claro[3] = { 78.0f, 148.0f, 158.0f };
	static const float hondo[3] = { 26.0f, 72.0f, 118.0f };
	int k, c;

	for (k = 0; k < PASOS_AGUA; k++) {
		float d = (float)k * 0.01f;
		float a = d / 1.6f, e = 1.0f - d / 0.16f, orilla = d / 0.05f;

		if (a > 1.0f)
			a = 1.0f;
		if (e < 0.0f)
			e = 0.0f;
		if (orilla > 1.0f)
			orilla = 1.0f;
		a = a * (2.0f - a); /* sube deprisa y se estabiliza */
		tabla[k].alfa = (int)((0.34f + 0.56f * a) * orilla * 256.0f);
		tabla[k].espuma = (int)(e * orilla * 150.0f);
		for (c = 0; c < 3; c++)
			tabla[k].color[c] = (int)(claro[c] + (hondo[c] - claro[c]) * a);
	}
}

/* ------------------------------------------------------------- rasterizado */

/* Atributos de un vertice. Todos van multiplicados por 1/w. */
enum { A_U, A_V, A_LUZ, A_FONDO, A_SU, A_SV, A_PESO, N_ATRIB = A_PESO + MAX_MEZCLA }; /* multiplo de 4 */
/* En la vista lejana solo hay color y fondo. */
enum { L_R, L_G, L_B, L_FONDO, L_N };

typedef struct {
	float x, y, z, iw;
	float a[N_ATRIB];
} ee_sv;

/* Posicion en la vista, antes de proyectar. */
typedef struct {
	float v[3];
	float x, y, z, iw;
	int delante; /* por delante del plano cercano */
} ee_punto;

typedef struct {
	ee_mat4 vista, proy;
	float ojo[3];
	float cerca;
	int ancho, alto;    /* de la pantalla */
	ee_bolsa *bolsa;    /* donde deja los triangulos el hilo que los prepara */
	struct ee_monton *monton;
} ee_ojo;

/* Textura ya elegida para un triangulo. */
typedef struct {
	const unsigned char *px;
	unsigned masc;      /* lado - 1 */
	unsigned lado;
	float escala;       /* de celdas a 1/256 de texel */
	unsigned lisa;      /* color, si no hay textura */
	int brillo;
} ee_muestra;

typedef struct {
	int n_capas;
	int con_agua;
	const unsigned char *agua; /* fotograma que toca, o NULL */
	const unsigned char *agua_px; /* su nivel para el triangulo */
	unsigned agua_lado;
	float agua_escala; /* de celdas a 1/256 de texel */
	const ee_agua_paso *tabla;
	ee_muestra capa[MAX_MEZCLA]; /* al final: solo se guardan las que se usan */
} ee_pintura;

/* Triangulo listo para rellenar. Detras van las `n_capas` texturas de la pintura y
 * los tres vertices, con sus `n_at` primeros atributos. */
typedef struct ee_tri {
	struct ee_tri *siguiente;
	int y0, y1;         /* filas que puede tocar, con el final fuera */
	short n_at, lejos;
	ee_pintura *pintura;
	float *vertices;
} ee_tri;

/* Triangulos de un bloque, en el orden en que se dibujan. */
typedef struct ee_monton {
	long bx, by;
	float px_celda;
	ee_tri *primero, *ultimo;
	int y0, y1;
	unsigned long triangulos;
} ee_monton;

static void proyecta_punto(const ee_ojo *o, const float v[3], float *x, float *y, float *z,
		float *iw)
{
	const float *p = o->proy.m;
	float w = 1.0f / -v[2];

	*iw = w;
	*x = (p[0] * v[0] * w * 0.5f + 0.5f) * (float)o->ancho;
	*y = (0.5f - p[5] * v[1] * w * 0.5f) * (float)o->alto;
	*z = (p[10] * v[2] + p[11]) * w * 0.5f + 0.5f;
}

static void transforma(const ee_ojo *o, float x, float y, float z, ee_punto *p)
{
	const float *m = o->vista.m;

	p->v[0] = m[0] * x + m[1] * y + m[2] * z + m[3];
	p->v[1] = m[4] * x + m[5] * y + m[6] * z + m[7];
	p->v[2] = m[8] * x + m[9] * y + m[10] * z + m[11];
	p->delante = p->v[2] <= -o->cerca;
	if (p->delante)
		proyecta_punto(o, p->v, &p->x, &p->y, &p->z, &p->iw);
}

/* Esquinas y pesos del muestreo bilineal en (iu, iv), en 1/256 de texel. */
#define ESQUINAS(m, iu, iv) \
	unsigned fx = (iu) & 255u, fy = (iv) & 255u; \
	unsigned x0 = ((iu) >> 8) & (m)->masc, y0 = ((iv) >> 8) & (m)->masc; \
	unsigned x1 = (x0 + 1) & (m)->masc, y1 = (y0 + 1) & (m)->masc; \
	const unsigned char *f0 = (m)->px + (size_t)y0 * (m)->lado * 4; \
	const unsigned char *f1 = (m)->px + (size_t)y1 * (m)->lado * 4; \
	unsigned w11 = (fx * fy) >> 8, w10 = fx - w11, w01 = fy - w11, w00 = 256u - fx - fy + w11
/* 4096 texeles menos medio: deja las coordenadas en positivo */
#define BASE_MUESTRA 1048448.0f

#ifdef EE_CON_SSE
/* Muestreo bilineal en u y v, las dos primeras de `uv`, en celdas. Devuelve los
 * canales en 16 bits; el cuarto no vale nada. */
static inline __m128i muestrea(const ee_muestra *m, __m128 uv)
{
	const __m128i cero = _mm_setzero_si128();
	__m128i en, arriba, abajo, pesos;

	if (!m->px)
		return _mm_unpacklo_epi8(_mm_cvtsi32_si128((int)m->lisa), cero);
	en = _mm_cvttps_epi32(_mm_add_ps(_mm_mul_ps(uv, _mm_set1_ps(m->escala)),
		_mm_set1_ps(BASE_MUESTRA)));
	{
		ESQUINAS(m, (unsigned)_mm_cvtsi128_si32(en),
			(unsigned)_mm_cvtsi128_si32(_mm_shuffle_epi32(en, 0x55)));

		if (x1 > x0) {
			/* los dos texeles de cada fila van seguidos */
			arriba = _mm_loadl_epi64((const __m128i *)(f0 + x0 * 4));
			abajo = _mm_loadl_epi64((const __m128i *)(f1 + x0 * 4));
		} else {
			int p[4];

			memcpy(&p[0], f0 + x0 * 4, 4);
			memcpy(&p[1], f0 + x1 * 4, 4);
			memcpy(&p[2], f1 + x0 * 4, 4);
			memcpy(&p[3], f1 + x1 * 4, 4);
			arriba = _mm_unpacklo_epi32(_mm_cvtsi32_si128(p[0]), _mm_cvtsi32_si128(p[1]));
			abajo = _mm_unpacklo_epi32(_mm_cvtsi32_si128(p[2]), _mm_cvtsi32_si128(p[3]));
		}
		/* los pesos suman 256 y 255 * 256 cabe en 16 bits */
		pesos = _mm_cvtsi32_si128((int)(w00 | w10 << 16));
		arriba = _mm_mullo_epi16(_mm_unpacklo_epi8(arriba, cero),
			_mm_shuffle_epi32(_mm_unpacklo_epi16(pesos, pesos), 0x50));
		pesos = _mm_cvtsi32_si128((int)(w01 | w11 << 16));
		abajo = _mm_mullo_epi16(_mm_unpacklo_epi8(abajo, cero),
			_mm_shuffle_epi32(_mm_unpacklo_epi16(pesos, pesos), 0x50));
	}
	arriba = _mm_add_epi16(arriba, abajo);
	return _mm_srli_epi16(_mm_add_epi16(arriba, _mm_unpackhi_epi64(arriba, arriba)), 8);
}
#else
/* Muestreo bilineal con enteros en (u, v), en celdas. */
static inline unsigned muestrea(const ee_muestra *m, float u, float v)
{
	unsigned p[4], rb, g;

	if (!m->px)
		return m->lisa;
	{
		ESQUINAS(m, (unsigned)(int)(u * m->escala + BASE_MUESTRA),
			(unsigned)(int)(v * m->escala + BASE_MUESTRA));

		memcpy(&p[0], f0 + x0 * 4, 4);
		memcpy(&p[1], f0 + x1 * 4, 4);
		memcpy(&p[2], f1 + x0 * 4, 4);
		memcpy(&p[3], f1 + x1 * 4, 4);
		rb = (p[0] & 0xff00ffu) * w00 + (p[1] & 0xff00ffu) * w10 + (p[2] & 0xff00ffu) * w01 +
			(p[3] & 0xff00ffu) * w11;
		g = ((p[0] >> 8) & 0xffu) * w00 + ((p[1] >> 8) & 0xffu) * w10 +
			((p[2] >> 8) & 0xffu) * w01 + ((p[3] >> 8) & 0xffu) * w11;
	}
	return ((rb >> 8) & 0xff00ffu) | (g & 0xff00u);
}
#endif

/* Dibujo del agua en un punto: lo que se aparta del brillo medio. */
static inline int ondea(const ee_pintura *q, float su, float sv)
{
	const unsigned char *px = q->agua_px;
	unsigned iu, iv, x0, x1, y0, y1, fx, fy, m = q->agua_lado - 1;

	if (!px)
		return 0;
	iu = (unsigned)(int)(su * q->agua_escala + 1048448.0f);
	iv = (unsigned)(int)(sv * q->agua_escala + 1048448.0f);
	fx = iu & 255u;
	fy = iv & 255u;
	x0 = (iu >> 8) & m;
	y0 = ((iv >> 8) & m) * q->agua_lado;
	x1 = (x0 + 1) & m;
	y1 = (((iv >> 8) + 1) & m) * q->agua_lado;
	return (int)(((px[y0 + x0] * (256u - fx) + px[y0 + x1] * fx) * (256u - fy) +
		(px[y1 + x0] * (256u - fx) + px[y1 + x1] * fx) * fy) >> 16) - 128;
}

/* Mezcla el agua sobre el color del fondo `c`, con `prof` de fondo. */
static inline void moja(const ee_pintura *q, int c[3], float prof, float su, float sv)
{
	int k = (int)(prof * 100.0f), brillo, i;
	const ee_agua_paso *a;

	if (k > PASOS_AGUA - 1)
		k = PASOS_AGUA - 1;
	a = &q->tabla[k];
	brillo = ondea(q, su, sv);
	for (i = 0; i < 3; i++) {
		int agua = a->color[i] + brillo;
		int esp = a->espuma + ((a->espuma * brillo) >> 5);

		if (agua < 0)
			agua = 0;
		if (esp < 0)
			esp = 0;
		if (esp > 200)
			esp = 200;
		c[i] += ((agua - c[i]) * a->alfa) >> 8;
		c[i] += ((226 - c[i]) * esp) >> 8;
	}
}

static inline void escribe(unsigned char *o, const int c[3])
{
	o[0] = (unsigned char)(c[0] > 255 ? 255 : c[0] < 0 ? 0 : c[0]);
	o[1] = (unsigned char)(c[1] > 255 ? 255 : c[1] < 0 ? 0 : c[1]);
	o[2] = (unsigned char)(c[2] > 255 ? 255 : c[2] < 0 ? 0 : c[2]);
	o[3] = 255;
}

#ifndef EE_CON_SSE
/* Un pixel de la vista cercana. `at` son los atributos por 1/w. */
static inline void pixel_cerca(const ee_pintura *q, const float *at, float iw, int n_capas,
		int con_agua, unsigned char *o)
{
	float w = 1.0f / iw, u = at[A_U] * w, v = at[A_V] * w;
	int luz = (int)(at[A_LUZ] * w * 256.0f), c[3];

	if (n_capas == 1) {
		unsigned t = muestrea(&q->capa[0], u, v);

		c[0] = ((int)(t & 0xffu) * luz) >> 8;
		c[1] = ((int)((t >> 8) & 0xffu) * luz) >> 8;
		c[2] = ((int)((t >> 16) & 0xffu) * luz) >> 8;
	} else {
		float peso[MAX_MEZCLA], mayor = 0.0f, suma = 0.0f, r = 0.0f, g = 0.0f, b = 0.0f;
		unsigned t[MAX_MEZCLA];
		int k;

		/* el peso de cada capa se ajusta con el relieve de su textura: la
		 * frontera se deshilacha en lugar de ser un fundido liso */
		for (k = 0; k < n_capas; k++) {
			float p = at[A_PESO + k] * w;
			int br;

			t[k] = 0;
			peso[k] = 0.0f;
			if (p <= 0.002f)
				continue;
			t[k] = muestrea(&q->capa[k], u, v);
			br = claridad(t[k] & 0xffu, (t[k] >> 8) & 0xffu, (t[k] >> 16) & 0xffu) -
				q->capa[k].brillo;
			if (br > 90)
				br = 90;
			if (br < -90)
				br = -90;
			peso[k] = p * (1.0f + (float)br * 0.007f);
			if (peso[k] > mayor)
				mayor = peso[k];
		}
		mayor *= 0.45f;
		for (k = 0; k < n_capas; k++) {
			float p = peso[k] - mayor;

			if (p <= 0.0f)
				continue;
			r += p * (float)(t[k] & 0xffu);
			g += p * (float)((t[k] >> 8) & 0xffu);
			b += p * (float)((t[k] >> 16) & 0xffu);
			suma += p;
		}
		suma = suma > 0.0f ? (float)luz / (256.0f * suma) : 0.0f;
		c[0] = (int)(r * suma);
		c[1] = (int)(g * suma);
		c[2] = (int)(b * suma);
	}
	if (con_agua) {
		float prof = at[A_FONDO] * w;

		if (prof > 0.0f)
			moja(q, c, prof, at[A_SU] * w, at[A_SV] * w);
	}
	escribe(o, c);
}

static inline void pixel_lejos(const ee_pintura *q, const float *at, float iw, int con_agua,
		unsigned char *o)
{
	float w = 1.0f / iw;
	int c[3];

	c[0] = (int)(at[L_R] * w);
	c[1] = (int)(at[L_G] * w);
	c[2] = (int)(at[L_B] * w);
	if (con_agua) {
		float prof = at[L_FONDO] * w;

		if (prof > 0.0f)
			moja(q, c, prof, 0.0f, 0.0f);
	}
	escribe(o, c);
}

#else
/* Claridad menos la media de su capa, en el primer entero. */
static inline __m128i relieve_de(__m128i t, int brillo)
{
	/* los mismos pesos que `claridad` */
	t = _mm_madd_epi16(t, _mm_set_epi16(0, 0, 0, 0, 0, 29, 150, 77));
	t = _mm_srli_epi32(_mm_add_epi32(t, _mm_shuffle_epi32(t, 0x55)), 8);
	return _mm_sub_epi32(t, _mm_cvtsi32_si128(brillo));
}

/* Peso de cuatro capas ajustado con el relieve de cada una; cero si no llega. */
static inline __m128 ajusta(__m128 p, __m128i br)
{
	/* entre -90 y 90: caben en 16 bits y el signo ocupa los otros 16 */
	br = _mm_max_epi16(_mm_min_epi16(br, _mm_set1_epi32(90)), _mm_set1_epi32(-90));
	return _mm_and_ps(_mm_cmpgt_ps(p, _mm_set1_ps(0.002f)), _mm_mul_ps(p,
		_mm_add_ps(_mm_set1_ps(1.0f), _mm_mul_ps(_mm_cvtepi32_ps(br), _mm_set1_ps(0.007f)))));
}

/* Un pixel con varias capas, en enteros. El peso de cada una se ajusta con el
 * relieve de su textura: la frontera se deshilacha en lugar de ser un fundido liso.
 * `p` son u, v y la luz; `p1` y `p2`, los pesos de cuatro y de dos capas. No hay
 * saltos: una capa sin peso suma cero. */
static inline __m128i mezcla_capas(const ee_pintura *q, __m128 p, __m128 p1, __m128 p2, int n_capas)
{
	const __m128 cero = _mm_setzero_ps();
	const __m128i solo_color = _mm_set_epi16(0, 0, 0, 0, 0, 0xff, 0xff, 0xff);
	const __m128i alfa_uno = _mm_set_epi16(0, 0, 0, 0, 1, 0, 0, 0);
	float luz = (float)(int)(_mm_cvtss_f32(_mm_shuffle_ps(p, p, 0xaa)) * 256.0f), suma;
	float peso[MAX_MEZCLA + 2];
	__m128i t[MAX_MEZCLA], br[MAX_MEZCLA];
	__m128 mayor, total = cero;
	int k;

	for (k = 0; k < n_capas; k++) {
		t[k] = muestrea(&q->capa[k], p);
		br[k] = relieve_de(t[k], q->capa[k].brillo);
	}
	for (; k < 4; k++)
		br[k] = _mm_setzero_si128();
	p1 = ajusta(p1, _mm_unpacklo_epi64(_mm_unpacklo_epi32(br[0], br[1]),
		_mm_unpacklo_epi32(br[2], br[3])));
	mayor = p1;
	if (n_capas > 4) {
		p2 = ajusta(p2, _mm_unpacklo_epi32(br[4], n_capas > 5 ? br[5] : _mm_setzero_si128()));
		mayor = _mm_max_ps(mayor, p2);
	}
	mayor = _mm_max_ps(mayor, _mm_movehl_ps(mayor, mayor));
	mayor = _mm_max_ps(mayor, _mm_shuffle_ps(mayor, mayor, 0x55));
	mayor = _mm_mul_ps(_mm_shuffle_ps(mayor, mayor, 0), _mm_set1_ps(0.45f));
	_mm_storeu_ps(peso, _mm_max_ps(_mm_sub_ps(p1, mayor), cero));
	if (n_capas > 4)
		_mm_storeu_ps(peso + 4, _mm_max_ps(_mm_sub_ps(p2, mayor), cero));
	for (k = 0; k < n_capas; k++) {
		/* el cuarto canal, a uno, suma los pesos */
		__m128i c = _mm_or_si128(_mm_and_si128(t[k], solo_color), alfa_uno);

		total = _mm_add_ps(total, _mm_mul_ps(_mm_set1_ps(peso[k]),
			_mm_cvtepi32_ps(_mm_unpacklo_epi16(c, _mm_setzero_si128()))));
	}
	suma = _mm_cvtss_f32(_mm_shuffle_ps(total, total, 0xff));
	suma = suma > 0.0f ? luz / (256.0f * suma) : 0.0f;
	return _mm_cvttps_epi32(_mm_mul_ps(total, _mm_set1_ps(suma)));
}

/* `cuantos` pixeles seguidos de una fila. `at` son los atributos del primero, por
 * 1/w, y `dat`, lo que cambian de uno a otro. */
static inline void rellena_fila(const ee_pintura *q, float *prof, unsigned char *o, int cuantos,
		float z, float dz, float iw, float diw, const float *at, const float *dat,
		int n_at, int n_capas, int con_agua, int lejos)
{
	const int n = (n_at + 3) / 4;
	__m128 v[N_ATRIB / 4], dv[N_ATRIB / 4];
	int k;

	for (k = 0; k < n; k++) {
		v[k] = _mm_loadu_ps(at + k * 4);
		dv[k] = _mm_loadu_ps(dat + k * 4);
	}
	for (; cuantos > 0; cuantos--, prof++, o += 4) {
		if (z < *prof && iw > 1.0e-9f) {
			__m128 w = _mm_set1_ps(1.0f / iw), p = _mm_mul_ps(v[0], w);
			__m128 p1 = !lejos && n > 1 ? _mm_mul_ps(v[1], w) : p;
			__m128i c; /* rojo, verde y azul en 16 bits */
			int color;

			*prof = z;
			if (lejos) {
				c = _mm_cvttps_epi32(p);
				c = _mm_packs_epi32(c, c);
			} else if (n_capas == 1) {
				int luz = (int)(_mm_cvtss_f32(_mm_shuffle_ps(p, p, 0xaa)) * 256.0f);

				/* (canal * 256 * luz) >> 16; la luz del relieve no llega a 2 */
				c = _mm_mulhi_epu16(_mm_slli_epi16(muestrea(&q->capa[0], p), 8),
					_mm_set1_epi16((short)luz));
			} else {
				__m128 p2 = n > 2 ? _mm_mul_ps(v[2], w) : _mm_setzero_ps();

				c = mezcla_capas(q, p, _mm_shuffle_ps(p1, p2, 0x4e),
					_mm_movehl_ps(_mm_setzero_ps(), p2), n_capas);
				c = _mm_packs_epi32(c, c);
			}
			if (con_agua && _mm_cvtss_f32(_mm_shuffle_ps(p, p, 0xff)) > 0.0f) {
				float fondo = _mm_cvtss_f32(_mm_shuffle_ps(p, p, 0xff));
				short c16[8];
				int c3[3];

				_mm_storeu_si128((__m128i *)c16, c);
				for (k = 0; k < 3; k++)
					c3[k] = c16[k];
				moja(q, c3, fondo, lejos ? 0.0f : _mm_cvtss_f32(p1),
					lejos ? 0.0f : _mm_cvtss_f32(_mm_shuffle_ps(p1, p1, 0x55)));
				escribe(o, c3);
			} else {
				/* en x86 el alfa es el byte alto */
				color = _mm_cvtsi128_si32(_mm_packus_epi16(c, c)) | (int)0xff000000u;
				memcpy(o, &color, 4);
			}
		}
		z += dz;
		iw += diw;
		for (k = 0; k < n; k++)
			v[k] = _mm_add_ps(v[k], dv[k]);
	}
}
#endif

/* Rellena un triangulo ya proyectado. Cada arista se evalua siempre desde su
 * extremo de menor y, con la misma cuenta para los dos triangulos que la
 * comparten: ni quedan huecos ni se pinta dos veces un pixel. Solo toca las filas
 * de `y0` a `y1`, con el final fuera, y cada una sale igual sea cual sea la banda. */
static inline void rellena(ee_framebuffer *fb, int y0, int y1, const ee_sv *v0,
		const ee_sv *v1, const ee_sv *v2, const ee_pintura *q, int n_at, int n_capas, int con_agua, int lejos)
{
	const ee_sv *a = v0, *b = v1, *c = v2, *t;
	float area, inv, dzx, dzy, dwx, dwy, dax[N_ATRIB], day[N_ATRIB], m_ac, m_ab, m_bc;
	float e1x, e1y, e2x, e2y, at[N_ATRIB];
	int y, y_fin, k;

	if (b->y < a->y || (b->y == a->y && b->x < a->x)) { t = a; a = b; b = t; }
	if (c->y < a->y || (c->y == a->y && c->x < a->x)) { t = a; a = c; c = t; }
	if (c->y < b->y || (c->y == b->y && c->x < b->x)) { t = b; b = c; c = t; }
	if (!(c->y > 0.0f) || !(a->y < (float)fb->height))
		return;
	y = a->y <= 0.5f ? 0 : (int)ceilf(a->y - 0.5f);
	y_fin = c->y >= (float)fb->height ? fb->height : (int)ceilf(c->y - 0.5f);
	if (y < y0)
		y = y0;
	if (y_fin > y1)
		y_fin = y1;
	if (y >= y_fin)
		return;
	e1x = b->x - a->x;
	e1y = b->y - a->y;
	e2x = c->x - a->x;
	e2y = c->y - a->y;
	area = e1x * e2y - e2x * e1y;
	if (fabsf(area) < 1.0e-6f)
		return;
	inv = 1.0f / area;
#define PENDIENTES(campo, dx, dy) do { \
		float p1 = b->campo - a->campo, p2 = c->campo - a->campo; \
		(dx) = (p1 * e2y - p2 * e1y) * inv; \
		(dy) = (p2 * e1x - p1 * e2x) * inv; \
	} while (0)
	PENDIENTES(z, dzx, dzy);
	PENDIENTES(iw, dwx, dwy);
	for (k = 0; k < n_at; k++)
		PENDIENTES(a[k], dax[k], day[k]);
#undef PENDIENTES
	for (; k < N_ATRIB; k++)
		dax[k] = at[k] = 0.0f; /* se suman de cuatro en cuatro */
	m_ac = e2x / e2y;
	m_ab = e1y > 0.0f ? e1x / e1y : 0.0f;
	m_bc = c->y > b->y ? (c->x - b->x) / (c->y - b->y) : 0.0f;

	for (; y < y_fin; y++) {
		float yc = (float)y + 0.5f, dy = yc - a->y, dx, xl, xr, z, iw;
		float *prof;
		unsigned char *o;
		int x, x_fin;

		xl = a->x + dy * m_ac;
		xr = yc < b->y ? a->x + dy * m_ab : b->x + (yc - b->y) * m_bc;
		if (xl > xr) {
			float x_t = xl;

			xl = xr;
			xr = x_t;
		}
		if (!(xr > 0.0f) || !(xl < (float)fb->width))
			continue;
		x = xl <= 0.5f ? 0 : (int)ceilf(xl - 0.5f);
		x_fin = xr >= (float)fb->width ? fb->width : (int)ceilf(xr - 0.5f);
		if (x_fin > fb->width)
			x_fin = fb->width;
		if (x >= x_fin)
			continue;
		dx = (float)x + 0.5f - a->x;
		z = a->z + dx * dzx + dy * dzy;
		iw = a->iw + dx * dwx + dy * dwy;
		for (k = 0; k < n_at; k++)
			at[k] = a->a[k] + dx * dax[k] + dy * day[k];
		prof = fb->depth + (size_t)y * (size_t)fb->width + x;
		o = fb->color + ((size_t)y * (size_t)fb->width + (size_t)x) * 4;
#ifdef EE_CON_SSE
		rellena_fila(q, prof, o, x_fin - x, z, dzx, iw, dwx, at, dax, n_at, n_capas, con_agua,
			lejos);
#else
		for (; x < x_fin; x++, prof++, o += 4) {
			if (z < *prof && iw > 1.0e-9f) {
				*prof = z;
				if (lejos)
					pixel_lejos(q, at, iw, con_agua, o);
				else
					pixel_cerca(q, at, iw, n_capas, con_agua, o);
			}
			z += dzx;
			iw += dwx;
#pragma GCC unroll 12
			for (k = 0; k < n_at; k++)
				at[k] += dax[k];
		}
#endif
	}
}

/* Elige la version del relleno: los casos frecuentes van sin comprobaciones
 * por pixel. */
static void rellena_cerca(ee_framebuffer *fb, int y0, int y1, const ee_sv *a, const ee_sv *b,
		const ee_sv *c, const ee_pintura *q)
{
	if (q->n_capas == 1) {
		if (q->con_agua)
			rellena(fb, y0, y1, a, b, c, q, A_SV + 1, 1, 1, 0);
		else
			rellena(fb, y0, y1, a, b, c, q, A_LUZ + 1, 1, 0, 0);
	} else if (q->n_capas == 2 && !q->con_agua) {
		rellena(fb, y0, y1, a, b, c, q, A_PESO + 2, 2, 0, 0);
	} else if (q->n_capas == 3 && !q->con_agua) {
		rellena(fb, y0, y1, a, b, c, q, A_PESO + 3, 3, 0, 0);
	} else {
		rellena(fb, y0, y1, a, b, c, q, A_PESO + q->n_capas, q->n_capas, q->con_agua, 0);
	}
}

static void rellena_lejos(ee_framebuffer *fb, int y0, int y1, const ee_sv *a, const ee_sv *b,
		const ee_sv *c, const ee_pintura *q)
{
	if (q->con_agua)
		rellena(fb, y0, y1, a, b, c, q, L_FONDO + 1, 0, 1, 1);
	else
		rellena(fb, y0, y1, a, b, c, q, L_FONDO, 0, 0, 1);
}

/* Prepara una textura para un triangulo que ocupa `pixeles` y cubre `celdas2`
 * celdas cuadradas: el nivel cuyos texeles se parecen mas a los pixeles. */
static void elige_muestra(ee_muestra *m, const unsigned char *const *nivel, int n_niveles,
		int lado, int celdas, const unsigned char media[3], int brillo, float celdas2,
		float pixeles)
{
	float por_celda = (float)(lado / celdas);
	float texeles = por_celda * por_celda * celdas2;
	int n = 0;

	m->brillo = brillo;
	m->lisa = media[0] | ((unsigned)media[1] << 8) | ((unsigned)media[2] << 16);
	m->px = NULL;
	if (n_niveles <= 0)
		return;
	while (n + 1 < n_niveles && texeles > 2.0f * pixeles) {
		texeles *= 0.25f;
		n++;
	}
	m->px = nivel[n];
	m->lado = (unsigned)lado >> n;
	m->masc = m->lado - 1;
	m->escala = (float)m->lado * 256.0f / (float)celdas;
}

/* Deja un triangulo ya proyectado en el monton de su bloque. */
static void guarda(const ee_ojo *o, const ee_sv *a, const ee_sv *b, const ee_sv *c, int n_at,
		const ee_pintura *q, int lejos)
{
	const ee_sv *v[3];
	float arriba = a->y, abajo = a->y;
	size_t b_pintura = offsetof(ee_pintura, capa), b_vertice = offsetof(ee_sv, a);
	ee_monton *m = o->monton;
	unsigned char *p;
	ee_tri *t;
	int k, y0, y1;

	v[0] = a;
	v[1] = b;
	v[2] = c;
	for (k = 1; k < 3; k++) {
		arriba = v[k]->y < arriba ? v[k]->y : arriba;
		abajo = v[k]->y > abajo ? v[k]->y : abajo;
	}
	if (!(abajo > 0.0f) || !(arriba < (float)o->alto))
		return;
	/* las mismas cuentas que en `rellena` */
	y0 = arriba <= 0.5f ? 0 : (int)ceilf(arriba - 0.5f);
	y1 = abajo >= (float)o->alto ? o->alto : (int)ceilf(abajo - 0.5f);
	if (y0 >= y1)
		return;
	if (!lejos)
		b_pintura += (size_t)q->n_capas * sizeof q->capa[0];
	b_vertice += (size_t)n_at * sizeof(float);
	p = (unsigned char *)ee_bolsa_pide(o->bolsa, sizeof *t + sizeof *q + 3 * b_vertice);
	t = (ee_tri *)p;
	t->siguiente = NULL;
	t->y0 = y0;
	t->y1 = y1;
	t->n_at = (short)n_at;
	t->lejos = (short)lejos;
	t->pintura = (ee_pintura *)(p + sizeof *t);
	memcpy(t->pintura, q, b_pintura);
	t->vertices = (float *)(p + sizeof *t + sizeof *q);
	for (k = 0; k < 3; k++)
		memcpy((unsigned char *)t->vertices + (size_t)k * b_vertice, v[k], b_vertice);
	if (m->ultimo)
		m->ultimo->siguiente = t;
	else
		m->primero = t;
	m->ultimo = t;
	m->y0 = y0 < m->y0 ? y0 : m->y0;
	m->y1 = y1 > m->y1 ? y1 : m->y1;
}

/* Triangulo entre tres puntos con sus atributos sin dividir. Recorta contra el
 * plano cercano si hace falta. */
static unsigned long pinta_triangulo(const ee_ojo *o, const ee_punto *const p[3], ee_sv v[3],
		int n_at, ee_pintura *q, int lejos)
{
	int k, i, n = 0;
	ee_sv r[4];

	if (p[0]->delante && p[1]->delante && p[2]->delante) {
		for (k = 0; k < 3; k++) {
			v[k].x = p[k]->x;
			v[k].y = p[k]->y;
			v[k].z = p[k]->z;
			v[k].iw = p[k]->iw;
			for (i = 0; i < n_at; i++)
				v[k].a[i] *= p[k]->iw;
		}
		guarda(o, &v[0], &v[1], &v[2], n_at, q, lejos);
		return 1;
	}
	for (k = 0; k < 3; k++) {
		int s = (k + 1) % 3;
		float da = -o->cerca - p[k]->v[2], db = -o->cerca - p[s]->v[2];

		if (da >= 0.0f) {
			r[n] = v[k];
			proyecta_punto(o, p[k]->v, &r[n].x, &r[n].y, &r[n].z, &r[n].iw);
			n++;
		}
		if ((da >= 0.0f) != (db >= 0.0f)) {
			float f = da / (da - db), corte[3];

			for (i = 0; i < 3; i++)
				corte[i] = p[k]->v[i] + (p[s]->v[i] - p[k]->v[i]) * f;
			corte[2] = -o->cerca;
			for (i = 0; i < n_at; i++)
				r[n].a[i] = v[k].a[i] + (v[s].a[i] - v[k].a[i]) * f;
			proyecta_punto(o, corte, &r[n].x, &r[n].y, &r[n].z, &r[n].iw);
			n++;
		}
	}
	for (k = 0; k < n; k++)
		for (i = 0; i < n_at; i++)
			r[k].a[i] *= r[k].iw;
	for (k = 1; k + 1 < n; k++)
		guarda(o, &r[0], &r[k], &r[k + 1], n_at, q, lejos);
	return n >= 3 ? (unsigned long)(n - 2) : 0;
}

/* ----------------------------------------------------------------- celdas */

/* Esquinas de una celda: +i, +j, -i, -j. En el marco del juego, donde la
 * textura va alineada con la celda, son los vertices de un cuadrado. */
static const int esquina[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
static const float esq_x[4] = { 0.5f, -0.5f, -0.5f, 0.5f };
static const float esq_y[4] = { 0.5f, 0.5f, -0.5f, -0.5f };

/* Atributos comunes de un punto de la semirrejilla visto desde una celda cuyo
 * centro tiene la textura en (u, v). */
static void atributos(const ee_suelo *s, const ee_ojo *o, long i, long j, float u, float v,
		int con_agua, ee_sv *sv)
{
	size_t p = (size_t)j * s->paso + (size_t)i;

	sv->a[A_U] = u;
	sv->a[A_V] = v;
	sv->a[A_LUZ] = s->luz[p];
	if (con_agua) {
		float z = s->z[p], dx = 0.0f, dy = 0.0f;

		/* el dibujo del agua va en su superficie: el punto en que la mirada
		 * cruza z = 0 camino del fondo */
		if (z < 0.0f && o->ojo[2] > 0.0f) {
			float f = -z / (o->ojo[2] - z);

			dx = (o->ojo[0] - (float)i * 0.5f) * f;
			dy = (o->ojo[1] - (float)j * 0.5f) * f;
		}
		sv->a[A_FONDO] = -z;
		sv->a[A_SU] = u + dx - dy + 16.0f;
		sv->a[A_SV] = v - dx - dy + 16.0f;
	}
}

/* Pesos de las capas en una esquina: a partes iguales entre las celdas que la
 * tocan. Suma las capas nuevas a la lista. */
static void pesa_esquina(const ee_suelo *s, long i, long j, unsigned char lista[MAX_MEZCLA],
		int *n, float peso[MAX_MEZCLA])
{
	long mw = 2 * (long)s->ancho, mh = 2 * (long)s->alto;
	int k, c, cuenta[MAX_MEZCLA] = { 0 }, total = 0;

	for (k = 0; k < 4; k++) {
		long x = i + esquina[k][0], y = j + esquina[k][1];
		unsigned char capa;

		if (x < 0 || y < 0 || x > mw || y > mh)
			continue;
		capa = s->capa[(size_t)y * s->paso + (size_t)x];
		for (c = 0; c < *n && lista[c] != capa; c++)
			;
		if (c == MAX_MEZCLA)
			continue;
		if (c == *n)
			lista[(*n)++] = capa;
		cuenta[c]++;
		total++;
	}
	for (c = 0; c < MAX_MEZCLA; c++)
		peso[c] = total ? (float)cuenta[c] / (float)total : 0.0f;
}

static unsigned long pinta_celda(const ee_suelo *s, const ee_ojo *o, long i, long j,
		const ee_punto *cache, long ci, long cj, ee_pintura *q, float px_celda2)
{
	long mw = 2 * (long)s->ancho, mh = 2 * (long)s->alto;
	size_t p = (size_t)j * s->paso + (size_t)i;
	int marca = s->marca[p], k;
	const ee_punto *centro = &cache[(j - cj) * LADO_CACHE + (i - ci)];
	/* la textura sigue el marco del juego: u crece con X y la fila, hacia -Y */
	float u = (float)((i - j) / 2 & 15) + 0.5f, v = (float)(-(i + j) / 2 & 15) + 0.5f;
	unsigned long n = 0;

	/* una celda pequena y de una sola textura no necesita su centro: bastan dos
	 * triangulos, y las aristas con las vecinas no cambian */
	int entera = px_celda2 < PIXELES_CENTRO * PIXELES_CENTRO && !(marca & EE_SUELO_MEZCLA) &&
		i > 0 && j > 0 && i < mw && j < mh;

	q->con_agua = (marca & EE_SUELO_AGUA) != 0;
	for (k = entera ? 1 : 0; k < (entera ? 3 : 4); k++) {
		int s2 = (k + 1) & 3, c, n_at;
		long ax = i + esquina[k][0], ay = j + esquina[k][1];
		long bx = i + esquina[s2][0], by = j + esquina[s2][1];
		unsigned char lista[MAX_MEZCLA];
		const ee_punto *pt[3];
		float area, celdas2 = entera ? 0.5f : 0.25f;
		ee_sv sv[3];

		if (ax < 0 || ay < 0 || bx < 0 || by < 0 || ax > mw || bx > mw || ay > mh || by > mh)
			continue;
		pt[0] = entera ? centro + 1 : centro;
		pt[1] = &cache[(ay - cj) * LADO_CACHE + (ax - ci)];
		pt[2] = &cache[(by - cj) * LADO_CACHE + (bx - ci)];
		area = px_celda2 * celdas2;
		if (pt[0]->delante && pt[1]->delante && pt[2]->delante) {
			float w = (float)o->ancho, h = (float)o->alto;

			if ((pt[0]->x < 0.0f && pt[1]->x < 0.0f && pt[2]->x < 0.0f) ||
				(pt[0]->y < 0.0f && pt[1]->y < 0.0f && pt[2]->y < 0.0f) ||
				(pt[0]->x > w && pt[1]->x > w && pt[2]->x > w) ||
				(pt[0]->y > h && pt[1]->y > h && pt[2]->y > h))
				continue;
			area = 0.5f * fabsf((pt[1]->x - pt[0]->x) * (pt[2]->y - pt[0]->y) -
				(pt[2]->x - pt[0]->x) * (pt[1]->y - pt[0]->y));
		}
		if (entera)
			atributos(s, o, i + 1, j, u + esq_x[0], v - esq_y[0], q->con_agua, &sv[0]);
		else
			atributos(s, o, i, j, u, v, q->con_agua, &sv[0]);
		atributos(s, o, ax, ay, u + esq_x[k], v - esq_y[k], q->con_agua, &sv[1]);
		atributos(s, o, bx, by, u + esq_x[s2], v - esq_y[s2], q->con_agua, &sv[2]);
		lista[0] = s->capa[p];
		q->n_capas = 1;
		n_at = q->con_agua ? A_SV + 1 : A_LUZ + 1;
		if (marca & EE_SUELO_MEZCLA) {
			pesa_esquina(s, ax, ay, lista, &q->n_capas, &sv[1].a[A_PESO]);
			pesa_esquina(s, bx, by, lista, &q->n_capas, &sv[2].a[A_PESO]);
			for (c = 0; c < MAX_MEZCLA; c++)
				sv[0].a[A_PESO + c] = c == 0 ? 1.0f : 0.0f;
			if (q->n_capas > 1) {
				if (!q->con_agua)
					for (c = 0; c < 3; c++)
						sv[c].a[A_FONDO] = sv[c].a[A_SU] = sv[c].a[A_SV] = 0.0f;
				n_at = A_PESO + q->n_capas;
			}
		}
		for (c = 0; c < q->n_capas; c++) {
			const ee_suelo_capa *cp = &s->capas[lista[c]];

			elige_muestra(&q->capa[c], cp->nivel, cp->n_niveles, cp->lado, cp->celdas,
				cp->media, cp->brillo, celdas2, area);
		}
		if (q->con_agua && q->agua) {
			float por_celda = (float)(EE_SUELO_AGUA_LADO / CELDAS_AGUA);
			float texeles = por_celda * por_celda * celdas2;

			q->agua_px = q->agua;
			q->agua_lado = EE_SUELO_AGUA_LADO;
			while (q->agua_lado > 1 && texeles > 2.0f * area) {
				texeles *= 0.25f;
				q->agua_px += q->agua_lado * q->agua_lado;
				q->agua_lado /= 2;
			}
			q->agua_escala = (float)q->agua_lado * 256.0f / (float)CELDAS_AGUA;
		}
		n += pinta_triangulo(o, pt, sv, n_at, q, 0);
	}
	return n;
}

/* 1 si la caja del bloque queda entera fuera de la camara. `lejania` recibe la
 * menor distancia de sus esquinas en la direccion de la vista. */
static int fuera(const ee_ojo *o, float x0, float y0, float x1, float y1, float z0, float z1,
		float *lejania)
{
	const float *m = o->vista.m, *p = o->proy.m;
	int n[5] = { 0, 0, 0, 0, 0 }, k;

	*lejania = 1.0e30f;
	for (k = 0; k < 8; k++) {
		float x = (k & 1) ? x1 : x0, y = (k & 2) ? y1 : y0, z = (k & 4) ? z1 : z0;
		float vx = p[0] * (m[0] * x + m[1] * y + m[2] * z + m[3]);
		float vy = p[5] * (m[4] * x + m[5] * y + m[6] * z + m[7]);
		float w = -(m[8] * x + m[9] * y + m[10] * z + m[11]);

		n[0] += w < o->cerca;
		n[1] += vx < -w;
		n[2] += vx > w;
		n[3] += vy < -w;
		n[4] += vy > w;
		if (w < *lejania)
			*lejania = w;
	}
	return n[0] == 8 || n[1] == 8 || n[2] == 8 || n[3] == 8 || n[4] == 8;
}

/* Celda sin texturas, para los bloques del fondo: la misma silueta que con ellas,
 * asi que encaja con los bloques vecinos. */
static unsigned long pinta_celda_media(const ee_suelo *s, const ee_ojo *o, long i, long j,
		const ee_punto *centro, ee_pintura *q)
{
	unsigned long n = 0;
	int k, t;

	q->con_agua = (s->marca[(size_t)j * s->paso + (size_t)i] & EE_SUELO_AGUA) != 0;
	for (t = 1; t < 3; t++) {
		const int de[3] = { 0, t, t + 1 };
		const ee_punto *pt[3];
		ee_sv sv[3];

		for (k = 0; k < 3; k++) {
			long di = esquina[de[k]][0], dj = esquina[de[k]][1];
			size_t p = (size_t)(j + dj) * s->paso + (size_t)(i + di);

			pt[k] = centro + dj * LADO_CACHE + di;
			sv[k].a[L_R] = (float)s->medio[p * 3] + 0.5f;
			sv[k].a[L_G] = (float)s->medio[p * 3 + 1] + 0.5f;
			sv[k].a[L_B] = (float)s->medio[p * 3 + 2] + 0.5f;
			sv[k].a[L_FONDO] = -s->z[p];
		}
		n += pinta_triangulo(o, pt, sv, q->con_agua ? L_FONDO + 1 : L_FONDO, q, 1);
	}
	return n;
}

static unsigned long pinta_bloque_cerca(const ee_suelo *s, const ee_ojo *o, long bi, long bj,
		ee_pintura *q, float px_celda2)
{
	long mw = 2 * (long)s->ancho, mh = 2 * (long)s->alto, i, j;
	ee_punto cache[LADO_CACHE * LADO_CACHE];
	unsigned long n = 0;

	for (j = bj - 1; j <= bj + LADO_BLOQUE; j++)
		for (i = bi - 1; i <= bi + LADO_BLOQUE; i++)
			if (i >= 0 && j >= 0 && i <= mw && j <= mh)
				transforma(o, (float)i * 0.5f, (float)j * 0.5f,
					s->z[(size_t)j * s->paso + (size_t)i],
					&cache[(j - bj + 1) * LADO_CACHE + (i - bi + 1)]);
	for (j = bj; j < bj + LADO_BLOQUE && j <= mh; j++)
		for (i = bi + (j & 1); i < bi + LADO_BLOQUE && i <= mw; i += 2)
			n += px_celda2 < PIXELES_MEDIO * PIXELES_MEDIO && i > 0 && j > 0 && i < mw &&
				j < mh ?
				pinta_celda_media(s, o, i, j,
					&cache[(j - bj + 1) * LADO_CACHE + (i - bi + 1)], q) :
				pinta_celda(s, o, i, j, cache, bi - 1, bj - 1, q, px_celda2);
	return n;
}

/* Vista lejana: la rejilla del mapa con un punto cada `salto` celdas y el color
 * medio de las texturas. */
static unsigned long pinta_bloque_lejos(const ee_suelo *s, const ee_ojo *o, long bi, long bj,
		int nivel, ee_pintura *q)
{
	long w = (long)s->ancho, h = (long)s->alto, salto = (long)1 << nivel, x, y;
	long x0 = bi / 2, y0 = bj / 2, x1 = x0 + LADO_BLOQUE / 2, y1 = y0 + LADO_BLOQUE / 2;
	ee_punto cache[(LADO_BLOQUE / 2 + 1) * (LADO_BLOQUE / 2 + 1)];
	unsigned long n = 0;
	const long fila = LADO_BLOQUE / 2 + 1;

	if (x1 > w)
		x1 = w;
	if (y1 > h)
		y1 = h;
	for (y = y0; y < y1 + salto; y += salto)
		for (x = x0; x < x1 + salto; x += salto) {
			long xx = x < x1 ? x : x1, yy = y < y1 ? y : y1;

			transforma(o, (float)xx, (float)yy, s->z[(size_t)(2 * yy) * s->paso + (size_t)(2 * xx)],
				&cache[(yy - y0) * fila + (xx - x0)]);
		}
	for (y = y0; y < y1; y += salto)
		for (x = x0; x < x1; x += salto) {
			long cx[4], cy[4];
			const ee_punto *pt[4];
			float fondo[4];
			int k, t;

			cx[0] = cx[3] = x;
			cx[1] = cx[2] = x + salto < x1 ? x + salto : x1;
			cy[0] = cy[1] = y;
			cy[2] = cy[3] = y + salto < y1 ? y + salto : y1;
			q->con_agua = 0;
			for (k = 0; k < 4; k++) {
				pt[k] = &cache[(cy[k] - y0) * fila + (cx[k] - x0)];
				fondo[k] = -s->z[(size_t)(2 * cy[k]) * s->paso + (size_t)(2 * cx[k])];
				if (fondo[k] > 0.0f)
					q->con_agua = 1;
			}
			for (t = 0; t < 2; t++) {
				const int de[3] = { 0, t + 1, t + 2 };
				const ee_punto *tri[3];
				ee_sv sv[3];

				for (k = 0; k < 3; k++) {
					int e = de[k];
					const unsigned char *c = s->lejos[nivel] +
						(cy[e] * (w + 1) + cx[e]) * 3;

					tri[k] = pt[e];
					sv[k].a[L_R] = (float)c[0] + 0.5f;
					sv[k].a[L_G] = (float)c[1] + 0.5f;
					sv[k].a[L_B] = (float)c[2] + 0.5f;
					sv[k].a[L_FONDO] = fondo[e];
				}
				n += pinta_triangulo(o, tri, sv, q->con_agua ? L_FONDO + 1 : L_FONDO, q, 1);
			}
		}
	return n;
}

/* Lo que comparten los hilos en un dibujo del suelo. */
#define FILAS_BANDA 8
typedef struct {
	const ee_suelo *s;
	ee_framebuffer *fb;
	ee_ojo ojo;
	ee_pintura pintura;
	int nivel; /* de la vista lejana; -1 = con texturas */
	ee_monton *montones;
	int n_montones;
	ee_bolsa bolsa[EE_HILOS_MAX];
} ee_dibujo;

static void prepara_monton(void *datos, int tarea, int hilo)
{
	ee_dibujo *d = (ee_dibujo *)datos;
	ee_monton *m = &d->montones[tarea];
	ee_ojo o = d->ojo;
	ee_pintura q = d->pintura;
	long bi = m->bx * LADO_BLOQUE, bj = m->by * LADO_BLOQUE;

	o.bolsa = &d->bolsa[hilo];
	o.monton = m;
	m->triangulos = d->nivel >= 0 ? pinta_bloque_lejos(d->s, &o, bi, bj, d->nivel, &q) :
		pinta_bloque_cerca(d->s, &o, bi, bj, &q, m->px_celda * m->px_celda * 0.5f);
}

static void rellena_banda(void *datos, int tarea, int hilo)
{
	const ee_dibujo *d = (const ee_dibujo *)datos;
	int y0 = tarea * FILAS_BANDA, y1 = y0 + FILAS_BANDA, i, k;

	(void)hilo;
	y1 = y1 < d->fb->height ? y1 : d->fb->height;
	for (i = 0; i < d->n_montones; i++) {
		const ee_monton *m = &d->montones[i];
		const ee_tri *t;

		if (m->y0 >= y1 || m->y1 <= y0)
			continue;
		for (t = m->primero; t; t = t->siguiente) {
			size_t paso = offsetof(ee_sv, a) / sizeof(float) + (size_t)t->n_at;
			ee_sv v[3];

			if (t->y0 >= y1 || t->y1 <= y0)
				continue;
			for (k = 0; k < 3; k++)
				memcpy(&v[k], t->vertices + (size_t)k * paso, paso * sizeof(float));
			if (t->lejos)
				rellena_lejos(d->fb, y0, y1, &v[0], &v[1], &v[2], t->pintura);
			else
				rellena_cerca(d->fb, y0, y1, &v[0], &v[1], &v[2], t->pintura);
		}
	}
}

void ee_suelo_pinta(const ee_suelo *s, ee_framebuffer *fb, const ee_camera *cam, float tiempo,
		ee_suelo_medida *medida)
{
	/* la memoria se conserva de un fotograma a otro */
	static ee_dibujo d;
	ee_agua_paso tabla[PASOS_AGUA];
	unsigned bx, by;
	unsigned long triangulos = 0;
	float cercania = 1.0e30f, focal, px_celda;
	int k;

	if (medida)
		memset(medida, 0, sizeof *medida);
	if (!s || !s->z || !fb || !fb->color || !fb->depth || !cam)
		return;
	d.s = s;
	d.fb = fb;
	d.nivel = -1;
	ee_view_matrix(cam, &d.ojo.vista);
	ee_proj_matrix(cam, (float)fb->width / (float)fb->height, &d.ojo.proy);
	for (k = 0; k < 3; k++)
		d.ojo.ojo[k] = cam->eye[k];
	d.ojo.cerca = cam->near_plane;
	d.ojo.ancho = fb->width;
	d.ojo.alto = fb->height;
	prepara_agua(tabla);
	memset(&d.pintura, 0, sizeof d.pintura);
	d.pintura.tabla = tabla;
	if (s->n_agua > 0) {
		/* 8 fotogramas por segundo */
		float ciclo = tiempo > 0.0f && tiempo < 1.0e6f ? tiempo * 8.0f : 0.0f;

		d.pintura.agua = s->agua + (size_t)BYTES_AGUA * ((unsigned)ciclo % s->n_agua);
	}

	focal = 0.5f * (float)fb->height * d.ojo.proy.m[5];
	d.montones = (ee_monton *)ee_malloc((size_t)s->bloques_x * s->bloques_y *
		sizeof *d.montones);
	d.n_montones = 0;
	for (by = 0; by < s->bloques_y; by++)
		for (bx = 0; bx < s->bloques_x; bx++) {
			const ee_suelo_bloque *bl = &s->bloques[(size_t)by * s->bloques_x + bx];
			float lejania, lado = (float)(LADO_BLOQUE / 2);
			float x0 = (float)bx * lado, y0 = (float)by * lado;
			ee_monton *m;

			if (bl->zmin > bl->zmax ||
				fuera(&d.ojo, x0 - 0.5f, y0 - 0.5f, x0 + lado, y0 + lado, bl->zmin,
					bl->zmax, &lejania))
				continue;
			m = &d.montones[d.n_montones++];
			memset(m, 0, sizeof *m);
			m->bx = (long)bx;
			m->by = (long)by;
			m->px_celda = focal / (lejania > d.ojo.cerca ? lejania : d.ojo.cerca);
			m->y0 = fb->height;
			if (lejania < cercania)
				cercania = lejania;
		}
	/* pixeles por celda de la rejilla en lo mas cercano que se ve */
	px_celda = focal / (cercania > d.ojo.cerca ? cercania : d.ojo.cerca);
	if (px_celda < PIXELES_LEJOS)
		d.nivel = px_celda < PIXELES_LEJOS * 0.25f ? 2 : px_celda < PIXELES_LEJOS * 0.5f ? 1 : 0;
	for (k = 0; k < EE_HILOS_MAX; k++)
		ee_bolsa_vacia(&d.bolsa[k]);
	ee_hilos_reparte(d.n_montones, prepara_monton, &d);
	ee_hilos_reparte((fb->height + FILAS_BANDA - 1) / FILAS_BANDA, rellena_banda, &d);
	for (k = 0; k < d.n_montones; k++)
		triangulos += d.montones[k].triangulos;
	free(d.montones);
	d.montones = NULL;
	if (medida) {
		medida->bloques = s->bloques_x * s->bloques_y;
		medida->bloques_dibujados = (unsigned)d.n_montones;
		medida->triangulos = triangulos;
		medida->lejano = d.nivel < 0 ? 0 : 1 << d.nivel;
	}
}

/* ------------------------------------------------------ mallas para la GPU */

static void vertice_malla(const ee_suelo *s, long i, long j, ee_suelo_vertice *v)
{
	size_t p = (size_t)j * s->paso + (size_t)i;
	float luz = s->luz[p] / EE_SUELO_LUZ_MAXIMA;

	memset(v, 0, sizeof *v);
	v->x = (float)i * 0.5f;
	v->y = (float)j * 0.5f;
	v->z = s->z[p];
	v->luz = (unsigned short)((luz > 1.0f ? 1.0f : luz) * 65535.0f + 0.5f);
}

/* Grupo con esas capas, que van de menor a mayor. */
static unsigned grupo_malla(ee_suelo_malla *m, const unsigned char *capa, int n, unsigned *caben)
{
	unsigned k;

	for (k = 0; k < m->n_grupos; k++)
		if (m->grupos[k].n_capas == n && !memcmp(m->grupos[k].capa, capa, (size_t)n))
			return k;
	if (m->n_grupos == *caben) {
		*caben = *caben ? *caben * 2 : 8;
		m->grupos = (ee_suelo_grupo *)ee_realloc(m->grupos, *caben * sizeof *m->grupos);
	}
	memset(&m->grupos[k], 0, sizeof m->grupos[k]);
	memcpy(m->grupos[k].capa, capa, (size_t)n);
	m->grupos[k].n_capas = n;
	m->n_grupos++;
	return k;
}

/* Pone los triangulos de `suelto` seguidos por grupos. */
static void ordena_malla(ee_suelo_malla *m, const unsigned short *suelto, const unsigned *de,
		unsigned n_tri)
{
	unsigned k, t, n = 0;

	for (t = 0; t < n_tri; t++)
		m->grupos[de[t]].cuantos += 3;
	for (k = 0; k < m->n_grupos; k++) {
		m->grupos[k].primero = n;
		n += m->grupos[k].cuantos;
		m->grupos[k].cuantos = 0;
	}
	m->indices = (unsigned short *)ee_malloc((n ? n : 1) * sizeof *m->indices);
	m->n_indices = n;
	for (t = 0; t < n_tri; t++) {
		ee_suelo_grupo *g = &m->grupos[de[t]];

		memcpy(m->indices + g->primero + g->cuantos, suelto + 3 * (size_t)t, 3 * sizeof *suelto);
		g->cuantos += 3;
	}
}

#define TRIANGULOS_BLOQUE (LADO_BLOQUE * LADO_BLOQUE / 2 * 4)

void ee_suelo_malla_cerca(const ee_suelo *s, unsigned bx, unsigned by, ee_suelo_malla *m)
{
	long mw = 2 * (long)s->ancho, mh = 2 * (long)s->alto, i, j;
	long bi = (long)bx * LADO_BLOQUE, bj = (long)by * LADO_BLOQUE;
	unsigned short *suelto = (unsigned short *)ee_malloc(3 * TRIANGULOS_BLOQUE * sizeof *suelto);
	unsigned *de = (unsigned *)ee_malloc(TRIANGULOS_BLOQUE * sizeof *de), n_tri = 0, caben = 0;
	unsigned short comun[LADO_CACHE * LADO_CACHE]; /* vertices de las celdas de una sola capa */

	memset(m, 0, sizeof *m);
	memset(comun, 0xff, sizeof comun);
	m->vertices = (ee_suelo_vertice *)ee_malloc((LADO_CACHE * LADO_CACHE + 3 * TRIANGULOS_BLOQUE) *
		sizeof *m->vertices);
	for (j = bj; j < bj + LADO_BLOQUE && j <= mh; j++)
		for (i = bi + (j & 1); i < bi + LADO_BLOQUE && i <= mw; i += 2) {
			size_t p = (size_t)j * s->paso + (size_t)i;
			int k, c, d;

			for (k = 0; k < 4; k++) {
				int s2 = (k + 1) & 3, n = 1, orden[MAX_MEZCLA];
				long px[3], py[3];
				unsigned char lista[MAX_MEZCLA], capa[MAX_MEZCLA];
				float peso[3][MAX_MEZCLA] = { { 0.0f } };

				px[0] = i;
				py[0] = j;
				px[1] = i + esquina[k][0];
				py[1] = j + esquina[k][1];
				px[2] = i + esquina[s2][0];
				py[2] = j + esquina[s2][1];
				if (px[1] < 0 || py[1] < 0 || px[2] < 0 || py[2] < 0 || px[1] > mw || px[2] > mw ||
					py[1] > mh || py[2] > mh)
					continue;
				lista[0] = s->capa[p];
				if (s->marca[p] & EE_SUELO_MEZCLA) {
					pesa_esquina(s, px[1], py[1], lista, &n, peso[1]);
					pesa_esquina(s, px[2], py[2], lista, &n, peso[2]);
				}
				peso[0][0] = 1.0f;
				for (c = 0; c < n; c++) {
					for (d = c; d > 0 && lista[orden[d - 1]] > lista[c]; d--)
						orden[d] = orden[d - 1];
					orden[d] = c;
				}
				for (c = 0; c < n; c++)
					capa[c] = lista[orden[c]];
				de[n_tri] = grupo_malla(m, capa, n, &caben);
				for (d = 0; d < 3; d++) {
					unsigned short *ya = &comun[(py[d] - bj + 1) * LADO_CACHE + (px[d] - bi + 1)];

					if (n > 1 || *ya == 0xffff) {
						ee_suelo_vertice *v = &m->vertices[m->n_vertices];

						vertice_malla(s, px[d], py[d], v);
						for (c = 0; c < n; c++)
							v->peso[c] = (unsigned char)(n > 1 ? peso[d][orden[c]] * 255.0f + 0.5f :
								255.0f);
						if (n == 1)
							*ya = (unsigned short)m->n_vertices;
						suelto[3 * n_tri + (unsigned)d] = (unsigned short)m->n_vertices++;
					} else {
						suelto[3 * n_tri + (unsigned)d] = *ya;
					}
				}
				n_tri++;
			}
		}
	ordena_malla(m, suelto, de, n_tri);
	free(suelto);
	free(de);
}

void ee_suelo_malla_lejos(const ee_suelo *s, unsigned bx, unsigned by, int nivel, ee_suelo_malla *m)
{
	long w = (long)s->ancho, h = (long)s->alto, salto = (long)1 << nivel, x, y;
	long x0 = (long)bx * EE_SUELO_CELDAS_LEJOS, y0 = (long)by * EE_SUELO_CELDAS_LEJOS;
	long x1 = x0 + EE_SUELO_CELDAS_LEJOS, y1 = y0 + EE_SUELO_CELDAS_LEJOS, columnas, filas;
	unsigned n = 0;

	memset(m, 0, sizeof *m);
	x1 = x1 < w ? x1 : w;
	y1 = y1 < h ? y1 : h;
	if (x0 >= x1 || y0 >= y1)
		return;
	columnas = (x1 - x0 + salto - 1) / salto + 1;
	filas = (y1 - y0 + salto - 1) / salto + 1;
	m->vertices = (ee_suelo_vertice *)ee_malloc((size_t)(columnas * filas) * sizeof *m->vertices);
	m->indices = (unsigned short *)ee_malloc((size_t)((columnas - 1) * (filas - 1)) * 6 *
		sizeof *m->indices);
	for (y = 0; y < filas; y++)
		for (x = 0; x < columnas; x++) {
			long cx = x0 + x * salto < x1 ? x0 + x * salto : x1;
			long cy = y0 + y * salto < y1 ? y0 + y * salto : y1;
			ee_suelo_vertice *v = &m->vertices[m->n_vertices++];

			vertice_malla(s, 2 * cx, 2 * cy, v);
			memcpy(v->peso, s->lejos[nivel] + (cy * (w + 1) + cx) * 3, 3);
		}
	for (y = 0; y + 1 < filas; y++)
		for (x = 0; x + 1 < columnas; x++) {
			unsigned short a = (unsigned short)(y * columnas + x), b = (unsigned short)(a + columnas);

			m->indices[n++] = a;
			m->indices[n++] = (unsigned short)(a + 1);
			m->indices[n++] = (unsigned short)(b + 1);
			m->indices[n++] = a;
			m->indices[n++] = (unsigned short)(b + 1);
			m->indices[n++] = b;
		}
	m->n_indices = n;
	m->grupos = (ee_suelo_grupo *)ee_calloc(1, sizeof *m->grupos);
	m->grupos[0].cuantos = n;
	m->n_grupos = 1;
}

void ee_suelo_malla_libera(ee_suelo_malla *m)
{
	free(m->vertices);
	free(m->indices);
	free(m->grupos);
	memset(m, 0, sizeof *m);
}
