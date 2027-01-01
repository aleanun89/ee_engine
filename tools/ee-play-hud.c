/* SPDX-License-Identifier: GPL-3.0-only */
/* HUD de ee-play: trazo vectorial, tipografia e iconos propios, geometria de
 * los paneles, minimapa, tarjeta de ordenes, ficha de ayuda e investigacion.
 *
 * Todo se dibuja con enteros (coordenadas en 1/64 de pixel) para que el
 * fotograma sea identico en 32 y 64 bits. Los textos van en latin-1. */
#define _POSIX_C_SOURCE 200809L
#include "ee-play-hud.h"
#include "ee-play-campana.h"
#include "ee-play-ejercito.h"
#include "ee-play-sonido.h"
#include "ee-play-maravillas.h"
#include "ee-play-niebla.h"
#include "ee-play-religion.h"
#include "ee/economy.h"
#include "ee/ee.h"
#include "ee/render.h"
#include "ee/scn.h"
#include "ee/skirmish.h"
#include "ee/techtree.h"

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#if defined(__SSE2__) && !defined(EE_SIN_SSE)
# include <emmintrin.h>
#endif

/* ---------------------------------------------------------------- paleta */

/* color de cada recurso, por indice EE_RESOURCE_* */
static const uint32_t hud_color_recurso[7] = {
	0, 0, 0xe8604fu, 0xb98350u, 0xa9b2bdu, 0xf2c14eu, 0x7f9cc4u
};
static const uint32_t hud_color_recurso_luz[7] = {
	0, 0, 0x7cc265u, 0xe3bd8bu, 0xd9dfe6u, 0xffe6a1u, 0xb9cde8u
};

const char *const hud_recurso[7] = {
	"", "", "comida", "madera", "piedra", "oro", "hierro"
};

/* --------------------------------------------------- primitivas de dibujo */

static int hud_limita(int v, int min, int max)
{
	return v < min ? min : (v > max ? max : v);
}

static int hud_min(int a, int b)
{
	return a < b ? a : b;
}

static int hud_max(int a, int b)
{
	return a > b ? a : b;
}

static int64_t hud_raiz(int64_t v)
{
	int64_t r = 0, bit = (int64_t)1 << 62;

	while (bit > v)
		bit >>= 2;
	while (bit) {
		if (v >= r + bit) {
			v -= r + bit;
			r = (r >> 1) + bit;
		} else {
			r >>= 1;
		}
		bit >>= 2;
	}
	return r;
}

static void hud_mezcla(ee_framebuffer *fb, int x, int y, uint32_t color, int alfa)
{
	unsigned char *p;

	if (alfa <= 0 || x < 0 || y < 0 || x >= fb->width || y >= fb->height)
		return;
	p = fb->color + ((size_t)y * (size_t)fb->width + (size_t)x) * 4;
	p[0] = (unsigned char)((p[0] * (255 - alfa) + (int)((color >> 16) & 255u) * alfa) / 255);
	p[1] = (unsigned char)((p[1] * (255 - alfa) + (int)((color >> 8) & 255u) * alfa) / 255);
	p[2] = (unsigned char)((p[2] * (255 - alfa) + (int)(color & 255u) * alfa) / 255);
	/* sobre algo opaco sigue en 255; en la capa de la GPU, lo que tapa */
	p[3] = (unsigned char)((p[3] * (255 - alfa) + 255 * alfa) / 255);
}

/* hud_mezcla() en los pixeles de x0 a x1 - 1 de una fila. */
static void hud_fila(ee_framebuffer *fb, int x0, int x1, int y, uint32_t color, int alfa)
{
	int x = hud_max(x0, 0);

	x1 = hud_min(x1, fb->width);
	if (alfa <= 0 || y < 0 || y >= fb->height)
		return;
#if defined(__SSE2__) && !defined(EE_SIN_SSE)
	{
		unsigned char *p = fb->color + ((size_t)y * (size_t)fb->width + (size_t)x) * 4;
		const __m128i cero = _mm_setzero_si128(), uno = _mm_set1_epi16(1);
		const __m128i resto = _mm_set1_epi16((short)(255 - alfa));
		const __m128i pone = _mm_mullo_epi16(_mm_set_epi16(255, (short)(color & 255u),
			(short)((color >> 8) & 255u), (short)((color >> 16) & 255u), 255, (short)(color & 255u),
			(short)((color >> 8) & 255u), (short)((color >> 16) & 255u)),
			_mm_set1_epi16((short)alfa));

		for (; x + 4 <= x1; x += 4, p += 16) {
			__m128i v = _mm_loadu_si128((const __m128i *)(const void *)p);
			__m128i a = _mm_add_epi16(_mm_mullo_epi16(_mm_unpacklo_epi8(v, cero), resto), pone);
			__m128i b = _mm_add_epi16(_mm_mullo_epi16(_mm_unpackhi_epi8(v, cero), resto), pone);

			/* n / 255 exacto, de 0 a 65025 */
			a = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(a, uno), _mm_srli_epi16(a, 8)), 8);
			b = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(b, uno), _mm_srli_epi16(b, 8)), 8);
			_mm_storeu_si128((__m128i *)(void *)p, _mm_packus_epi16(a, b));
		}
	}
#endif
	for (; x < x1; x++)
		hud_mezcla(fb, x, y, color, alfa);
}

void hud_rect(ee_framebuffer *fb, int x, int y, int w, int h, uint32_t color, int alfa)
{
	int j, y1 = hud_min(y + h, fb->height);

	for (j = hud_max(y, 0); j < y1; j++)
		hud_fila(fb, x, x + w, j, color, alfa);
}

/* Cobertura (0..255) del pixel (i, j) en un rectangulo w x h de esquinas
 * redondas: solo los cuatro cuadrados de las esquinas miden la distancia. */
static int hud_cobertura(int i, int j, int w, int h, int r)
{
	int64_t dx = 0, dy = 0;
	int d;

	if (i < 0 || j < 0 || i >= w || j >= h)
		return 0;
	if (i < r)
		dx = (r - i) * 64 - 32;
	else if (i >= w - r)
		dx = (i - (w - r)) * 64 + 32;
	if (j < r)
		dy = (r - j) * 64 - 32;
	else if (j >= h - r)
		dy = (j - (h - r)) * 64 + 32;
	if (!dx || !dy)
		return 255;
	d = r * 64 + 32 - (int)hud_raiz(dx * dx + dy * dy);
	return hud_limita(d, 0, 64) * 255 / 64;
}

void hud_redondo(ee_framebuffer *fb, int x, int y, int w, int h, int r,
		uint32_t color, int alfa)
{
	int i, j;

	r = hud_min(r, hud_min(w, h) / 2);
	for (j = 0; j < h; j++) {
		int lado = j < r || j >= h - r ? r : 0; /* lo que no llega entero */

		for (i = 0; i < lado; i++) {
			hud_mezcla(fb, x + i, y + j, color, hud_cobertura(i, j, w, h, r) * alfa / 255);
			hud_mezcla(fb, x + w - 1 - i, y + j, color,
				hud_cobertura(w - 1 - i, j, w, h, r) * alfa / 255);
		}
		hud_fila(fb, x + lado, x + w - lado, y + j, color, alfa);
	}
}

/* Retrato del objeto en un recuadro redondeado. `apagado`: 1 lo oscurece y 2 ademas
 * le quita el color. 0 si no tiene retrato. */
int hud_miniatura(const play_game *g, ee_framebuffer *fb, uint32_t id, int x, int y,
		int w, int h, int r, int apagado)
{
	const ee_image *img = miniatura_de(g, id);
	int i, j, k, u, v;

	if (!img || w <= 0 || h <= 0)
		return 0;
	r = hud_min(r, hud_min(w, h) / 2);
	for (j = 0; j < h; j++)
		for (i = 0; i < w; i++) {
			/* media de los texeles que caen en el pixel, en 1/256 de texel */
			int u0 = i * img->width * 256 / w, u1 = (i + 1) * img->width * 256 / w;
			int v0 = j * img->height * 256 / h, v1 = (j + 1) * img->height * 256 / h;
			int suma[3] = { 0, 0, 0 }, area = 0;

			for (v = v0 / 256; v * 256 < v1; v++)
				for (u = u0 / 256; u * 256 < u1; u++) {
					/* los retratos guardan primero la fila de abajo */
					const unsigned char *p = img->px + ((size_t)(img->height - 1 - v) *
						(size_t)img->width +
						(size_t)u) * 4;
					int peso = (hud_min(u1, u * 256 + 256) - hud_max(u0, u * 256)) *
						(hud_min(v1, v * 256 + 256) - hud_max(v0, v * 256)) / 256;

					for (k = 0; k < 3; k++)
						suma[k] += p[k] * peso;
					area += peso;
				}
			if (area <= 0)
				continue;
			for (k = 0; k < 3; k++)
				suma[k] /= area;
			if (apagado) {
				int gris = (suma[0] + 2 * suma[1] + suma[2]) / 4;

				for (k = 0; k < 3; k++)
					suma[k] = apagado == 2 ? gris * 2 / 5 : suma[k] * 3 / 5;
			}
			hud_mezcla(fb, x + i, y + j, (uint32_t)suma[0] << 16 | (uint32_t)suma[1] << 8 |
				(uint32_t)suma[2], hud_cobertura(i, j, w, h, r));
		}
	if (ee_avion_b_normal(id) && w >= 16) {
		/* llevan el retrato del normal: una B los distingue */
		int lado = hud_max(9, 2 * hud_min(w, h) / 5);

		hud_redondo(fb, x + w - lado, y, lado, lado, 2, HUD_ACENTO, 235);
		hud_texto(fb, x + w - lado + (lado - hud_ancho_texto("B", lado - 2, 1)) / 2, y + 1, lado - 2, 1,
			HUD_FONDO, "B");
	}
	return 1;
}


void hud_contorno(ee_framebuffer *fb, int x, int y, int w, int h, int r, int grosor,
		uint32_t color, int alfa)
{
	int i, j;

	r = hud_min(r, hud_min(w, h) / 2);
	for (j = 0; j < h; j++)
		for (i = 0; i < w; i++) {
			int c;

			if (j >= r && j < h - r && i >= grosor && i < w - grosor) {
				i = w - grosor - 1; /* el interior no tiene borde */
				continue;
			}
			/* ni las filas de las esquinas entre una y otra, salvo arriba y abajo */
			if (j >= grosor && j < h - grosor && i >= hud_max(r, grosor) &&
				i < w - hud_max(r, grosor)) {
				i = w - hud_max(r, grosor) - 1;
				continue;
			}
			c = hud_cobertura(i, j, w, h, r) - hud_cobertura(i - grosor, j - grosor,
				w - 2 * grosor, h - 2 * grosor, hud_max(r - grosor, 0));
			hud_mezcla(fb, x + i, y + j, color, c * alfa / 255);
		}
}

void hud_panel(ee_framebuffer *fb, const hud_zona *z, int r)
{
	hud_redondo(fb, z->x, z->y, z->w, z->h, r, HUD_FONDO, HUD_FONDO_ALFA);
	hud_contorno(fb, z->x, z->y, z->w, z->h, r, 1, HUD_BORDE, 30);
}

/* Barra de avance o de vida: `parte` de `total`. */
void hud_barra(ee_framebuffer *fb, int x, int y, int w, int h, int parte, int total,
		uint32_t color)
{
	int lleno = total > 0 ? (int)((int64_t)w * hud_limita(parte, 0, total) / total) : 0;

	hud_redondo(fb, x, y, w, h, h / 2, HUD_RELLENO, 255);
	if (parte > 0 && lleno < h)
		lleno = hud_min(h, w); /* algo queda: que se vea */
	if (lleno > 0)
		hud_redondo(fb, x, y, lleno, h, h / 2, color, 255);
}

/* Una fraccion de coma flotante, en milesimas. */
static int hud_milesimas(float parte, float total)
{
	if (!(total > 0.0f) || !(parte > 0.0f))
		return 0;
	return parte >= total ? 1000 : (int)(parte / total * 1000.0f);
}

/* ------------------------------------------------------- trazo vectorial */

typedef struct {
	int x0, y0, x1, y1; /* en 1/64 de pixel */
} hud_segmento;

typedef struct {
	hud_segmento seg[320];
	int n;
} hud_trazo;

typedef struct {
	int ox, oy, w, h; /* posicion respecto al origen del dibujo */
	unsigned char *alfa;
} hud_mascara;

static void trazo_recta(hud_trazo *t, int x0, int y0, int x1, int y1)
{
	hud_segmento *s;

	if (t->n >= (int)(sizeof t->seg / sizeof t->seg[0]))
		return;
	s = &t->seg[t->n++];
	s->x0 = x0;
	s->y0 = y0;
	s->x1 = x1;
	s->y1 = y1;
}

/* Curva cuadratica con el punto de control (cx, cy). */
static void trazo_curva(hud_trazo *t, int x0, int y0, int cx, int cy, int x1, int y1)
{
	int k, px = x0, py = y0;

	for (k = 1; k <= 8; k++) {
		int a = (8 - k) * (8 - k), b = 2 * k * (8 - k), c = k * k;
		int x = (a * x0 + b * cx + c * x1) / 64;
		int y = (a * y0 + b * cy + c * y1) / 64;

		trazo_recta(t, px, py, x, y);
		px = x;
		py = y;
	}
}

/* Reserva una mascara que cubre el trazo con `margen` (1/64 de pixel), sin
 * salirse del recorte. NULL en `alfa` si no queda nada que dibujar. */
static void mascara_prepara(hud_mascara *m, const hud_trazo *t, int margen,
		int rx0, int ry0, int rx1, int ry1)
{
	int i, x0 = 1 << 28, y0 = 1 << 28, x1 = -(1 << 28), y1 = -(1 << 28);

	memset(m, 0, sizeof *m);
	for (i = 0; i < t->n; i++) {
		const hud_segmento *s = &t->seg[i];

		x0 = hud_min(x0, hud_min(s->x0, s->x1));
		x1 = hud_max(x1, hud_max(s->x0, s->x1));
		y0 = hud_min(y0, hud_min(s->y0, s->y1));
		y1 = hud_max(y1, hud_max(s->y0, s->y1));
	}
	if (!t->n)
		return;
	/* desplazamiento positivo para que la division redondee hacia abajo */
	x0 = (x0 - margen + (1 << 24)) / 64 - (1 << 18);
	y0 = (y0 - margen + (1 << 24)) / 64 - (1 << 18);
	x1 = (x1 + margen + (1 << 24)) / 64 - (1 << 18) + 1;
	y1 = (y1 + margen + (1 << 24)) / 64 - (1 << 18) + 1;
	x0 = hud_max(x0, rx0);
	y0 = hud_max(y0, ry0);
	x1 = hud_min(x1, rx1);
	y1 = hud_min(y1, ry1);
	if (x0 >= x1 || y0 >= y1)
		return;
	m->ox = x0;
	m->oy = y0;
	m->w = x1 - x0;
	m->h = y1 - y0;
	m->alfa = (unsigned char *)ee_calloc((size_t)m->w * (size_t)m->h, 1);
}

/* Trazo de puntas redondas: cobertura segun la distancia al segmento. */
static void mascara_traza(hud_mascara *m, const hud_trazo *t, int grosor)
{
	int k, i, j;

	for (k = 0; k < t->n; k++) {
		const hud_segmento *s = &t->seg[k];
		int64_t vx = s->x1 - s->x0, vy = s->y1 - s->y0;
		int64_t largo2 = vx * vx + vy * vy;
		int64_t largo = hud_raiz(largo2 * 256); /* longitud por 16 */
		/* un punto suelto se dibuja algo mas grueso, para que se vea */
		int radio = largo2 ? grosor / 2 : grosor * 5 / 8;
		int borde = radio + 32;
		int i0 = hud_max((hud_min(s->x0, s->x1) - borde) / 64 - 1 - m->ox, 0);
		int i1 = hud_min((hud_max(s->x0, s->x1) + borde) / 64 + 1 - m->ox, m->w - 1);
		int j0 = hud_max((hud_min(s->y0, s->y1) - borde) / 64 - 1 - m->oy, 0);
		int j1 = hud_min((hud_max(s->y0, s->y1) + borde) / 64 + 1 - m->oy, m->h - 1);

		for (j = j0; j <= j1; j++)
			for (i = i0; i <= i1; i++) {
				int64_t px = (int64_t)(m->ox + i) * 64 + 32 - s->x0;
				int64_t py = (int64_t)(m->oy + j) * 64 + 32 - s->y0;
				int64_t punto = px * vx + py * vy, d;
				unsigned char *a = &m->alfa[(size_t)j * (size_t)m->w + (size_t)i];
				int c;

				if (punto <= 0 || !largo) {
					d = hud_raiz(px * px + py * py);
				} else if (punto >= largo2) {
					px -= vx;
					py -= vy;
					d = hud_raiz(px * px + py * py);
				} else {
					d = px * vy - py * vx;
					d = (d < 0 ? -d : d) * 16 / largo;
				}
				if (d >= borde)
					continue;
				c = hud_limita(borde - (int)d, 0, 64) * 255 / 64;
				if (c > *a)
					*a = (unsigned char)c;
			}
	}
}

/* Relleno de un poligono cerrado por paridad, con 4x4 muestras por pixel. */
static void mascara_rellena(hud_mascara *m, const hud_trazo *t)
{
	int i, j, k, q;

	for (j = 0; j < m->h; j++)
		for (i = 0; i < m->w; i++) {
			unsigned char *a = &m->alfa[(size_t)j * (size_t)m->w + (size_t)i];
			int dentro = 0;

			for (q = 0; q < 16; q++) {
				int px = (m->ox + i) * 64 + 8 + (q % 4) * 16;
				int py = (m->oy + j) * 64 + 8 + (q / 4) * 16;
				int par = 0;

				for (k = 0; k < t->n; k++) {
					const hud_segmento *s = &t->seg[k];
					int64_t lado;

					if ((s->y0 > py) == (s->y1 > py))
						continue;
					lado = (int64_t)(px - s->x0) * (s->y1 - s->y0) -
						(int64_t)(py - s->y0) * (s->x1 - s->x0);
					if (s->y1 > s->y0 ? lado < 0 : lado > 0)
						par = !par;
				}
				dentro += par;
			}
			dentro = dentro * 255 / 16;
			if (dentro > *a)
				*a = (unsigned char)dentro;
		}
}

static void mascara_pinta(ee_framebuffer *fb, const hud_mascara *m, int x, int y,
		uint32_t color, int alfa)
{
	int i, j;

	for (j = 0; j < m->h; j++)
		for (i = 0; i < m->w; i++) {
			int a = m->alfa[(size_t)j * (size_t)m->w + (size_t)i];

			if (a)
				hud_mezcla(fb, x + m->ox + i, y + m->oy + j, color, a * alfa / 255);
		}
}

/* Curva cerrada y suave por los 16 puntos de un anillo, en 1/16 de pixel. */
void hud_aro(ee_framebuffer *fb, const int *x, const int *y, int grosor, uint32_t color,
		int alfa)
{
	hud_trazo t;
	hud_mascara m;
	int i;

	t.n = 0;
	for (i = 0; i < 16; i++) {
		int a = (i + 15) % 16, b = (i + 1) % 16;

		/* con un punto detras de la camara o lejisimos no hay anillo */
		if (x[i] < -200000 || x[i] > 200000 || y[i] < -200000 || y[i] > 200000)
			return;
		trazo_curva(&t, (x[a] + x[i]) * 2, (y[a] + y[i]) * 2, x[i] * 4, y[i] * 4,
			(x[i] + x[b]) * 2, (y[i] + y[b]) * 2);
	}
	mascara_prepara(&m, &t, grosor, 0, 0, fb->width, fb->height);
	if (!m.alfa)
		return;
	mascara_traza(&m, &t, grosor);
	mascara_pinta(fb, &m, 0, 0, color, alfa);
	free(m.alfa);
}

/* Cache de mascaras de letras e iconos: se rasteriza cada una una vez. */
#define HUD_CACHE 2048u

typedef struct {
	uint32_t clave; /* 0 = libre */
	hud_mascara m;
} hud_cacheada;

static hud_cacheada hud_cache[HUD_CACHE];
static unsigned hud_n_cache;

void hud_libera(void)
{
	unsigned i;

	for (i = 0; i < HUD_CACHE; i++)
		free(hud_cache[i].m.alfa);
	memset(hud_cache, 0, sizeof hud_cache);
	hud_n_cache = 0;
}

static hud_cacheada *hud_busca_cache(uint32_t clave)
{
	unsigned i;

	if (hud_n_cache > HUD_CACHE * 3u / 4u)
		hud_libera(); /* al redimensionar la ventana se acumulan tamanos */
	i = (clave * 2654435761u) >> 21;
	while (hud_cache[i].clave && hud_cache[i].clave != clave)
		i = (i + 1u) % HUD_CACHE;
	return &hud_cache[i];
}

/* ------------------------------------------------------------ tipografia */

/* Letra propia de trazo. Cada letra es una lista de trazos separados por
 * espacios; cada punto son dos caracteres, x (desde '0') e y (desde 'e', la
 * linea base): 'm' = 8 es la altura de la minuscula, 'q' = 12 la de la
 * mayuscula y 'a' = -4 el descendente. '~' hace curva el tramo siguiente, con
 * un punto de control antes del final. */
typedef struct {
	unsigned char letra;
	unsigned char ancho;
	const char *trazos;
} hud_letra;

static const hud_letra hud_letras[] = {
	{ 'A', 8, "0e4q8e 1h7h" },
	{ 'B', 7, "0k0e4e~7e7h~7k4k0k0q3q~6q6n~6k3k" },
	{ 'C', 7, "7o~6q4q~0q0k~0e4e~6e7g" },
	{ 'D', 7, "0e0q3q~7q7k~7e3e0e" },
	{ 'E', 6, "6q0q0e6e 0k5k" },
	{ 'F', 6, "6q0q0e 0k5k" },
	{ 'G', 8, "8o~7q4q~0q0k~0e4e~8e8i8k5k" },
	{ 'H', 7, "0e0q 7e7q 0k7k" },
	{ 'I', 0, "0e0q" },
	{ 'J', 5, "5q5h~5e3e~0e0g" },
	{ 'K', 7, "0e0q 7q0i 3k7e" },
	{ 'L', 6, "0q0e6e" },
	{ 'M', 9, "0e0q4h5h9q9e" },
	{ 'N', 7, "0e0q7e7q" },
	{ 'O', 8, "4q~0q0k~0e4e~8e8k~8q4q" },
	{ 'P', 7, "0e0q4q~7q7n~7j4j0j" },
	{ 'Q', 8, "4q~0q0k~0e4e~8e8k~8q4q 5h8d" },
	{ 'R', 7, "0e0q4q~7q7n~7k4k0k 4k7e" },
	{ 'S', 7, "7o~6q3q~0q0n~0l3k~7j7h~7e4e~1e0g" },
	{ 'T', 8, "0q8q 4q4e" },
	{ 'U', 7, "0q0i~0e3e4e~7e7i7q" },
	{ 'V', 8, "0q4e8q" },
	{ 'W', 10, "0q2e5o8e:q" },
	{ 'X', 7, "0q7e 7q0e" },
	{ 'Y', 8, "0q4k8q 4k4e" },
	{ 'Z', 7, "0q7q0e7e" },
	{ 'a', 6, "6m6e 6i~6m3m~0m0i~0e3e~6e6i" },
	{ 'b', 6, "0q0e 0i~0m3m~6m6i~6e3e~0e0i" },
	{ 'c', 5, "5l~4m3m~0m0i~0e3e~4e5f" },
	{ 'd', 6, "6q6e 6i~6m3m~0m0i~0e3e~6e6i" },
	{ 'e', 6, "0i6i~6m3m~0m0i~0e3e~5e6f" },
	{ 'f', 4, "4q~1q1n1e 0m4m" },
	{ 'g', 6, "6m6c~6a3a~1a0b 6i~6m3m~0m0i~0e3e~6e6i" },
	{ 'h', 6, "0q0e 0j~0m3m~6m6j6e" },
	{ 'i', 0, "0m0e 0p0p" },
	{ 0x01, 0, "0m0e" }, /* i sin punto, para la acentuada */
	{ 'j', 2, "2m2c~2a0a 2p2p" },
	{ 'k', 5, "0q0e 5m0h 2j5e" },
	{ 'l', 2, "0q0g~0e2e" },
	{ 'm', 10, "0m0e 0j~0m2m~5m5j5e 5j~5m8m~:m:j:e" },
	{ 'n', 6, "0m0e 0j~0m3m~6m6j6e" },
	{ 'o', 6, "3m~0m0i~0e3e~6e6i~6m3m" },
	{ 'p', 6, "0m0a 0i~0m3m~6m6i~6e3e~0e0i" },
	{ 'q', 6, "6m6a 6i~6m3m~0m0i~0e3e~6e6i" },
	{ 'r', 4, "0m0e 0j~0m4m" },
	{ 's', 5, "5l~4m2m~0m0k~0i2i~5i5g~5e3e~1e0f" },
	{ 't', 4, "1q1g~1e4e 0m4m" },
	{ 'u', 6, "0m0h~0e3e~6e6h 6m6e" },
	{ 'v', 6, "0m3e6m" },
	{ 'w', 8, "0m2e4l6e8m" },
	{ 'x', 6, "0m6e 6m0e" },
	{ 'y', 6, "0m3e 6m2c~1a0a" },
	{ 'z', 5, "0m5m0e5e" },
	{ '0', 6, "3q~0q0k~0e3e~6e6k~6q3q" },
	{ '1', 6, "1n4q4e" },
	{ '2', 6, "0n~0q3q~6q6n~6l4j0e6e" },
	{ '3', 6, "0o~1q3q~6q6n~6k3k2k 3k~6k6h~6e3e~0e0g" },
	{ '4', 6, "5e5q0h6h" },
	{ '5', 6, "6q1q0k~1m3m~6m6i~6e3e~0e0g" },
	{ '6', 6, "5q~0o0i 0i~0m3m~6m6i~6e3e~0e0i" },
	{ '7', 6, "0q6q2e" },
	{ '8', 6, "3q~0q0n~0k3k~6k6n~6q3q 3k~0k0h~0e3e~6e6h~6k3k" },
	{ '9', 6, "1e~6g6m 6m~6q3q~0q0m~0i3i~6i6m" },
	{ '.', 0, "0e0e" },
	{ ',', 1, "1e0c" },
	{ ':', 0, "0e0e 0l0l" },
	{ ';', 1, "1e0c 1l1l" },
	{ '!', 0, "0q0i 0e0e" },
	{ '?', 5, "0n~0q3q~5q5n~5l3j3i 3e3e" },
	{ '/', 5, "0d5q" },
	{ '-', 4, "0j4j" },
	{ '+', 6, "0j6j 3g3m" },
	{ '%', 9, "0e9q 2q~0q0o~0m2m~4m4o~4q2q 7i~5i5g~5e7e~9e9g~9i7i" },
	{ '(', 3, "3r~0o0j~0f3c" },
	{ ')', 3, "0r~3o3j~3f0c" },
	{ '[', 3, "3r0r0c3c" },
	{ ']', 3, "0r3r3c0c" },
	{ '\'', 0, "0q0n" },
	{ '"', 3, "0q0n 3q3n" },
	{ '&', 7, "7e1n~1q3q~5q5n~5l0j0h~0e3e~6e7i" },
	{ '*', 4, "2q2m 0p4n 4p0n" },
	{ '=', 6, "0h6h 0l6l" },
	{ '>', 5, "0m5i0e" },
	{ '<', 5, "5m0i5e" },
	{ '_', 6, "0c6c" },
	{ 0xb7, 0, "0j0j" },     /* punto medio */
	{ 0xd7, 5, "0h5m 5h0m" } /* por */
};

/* Letra base y signo (1 agudo, 2 virgulilla, 3 dieresis, 4 grave, 5 circunflejo,
 * 6 cedilla)
 * de un caracter latin-1. */
static unsigned char hud_letra_base(unsigned char c, int *signo)
{
	static const char *const base = "AAAAAA?CEEEEIIIIDNOOOOO?OUUUUY?s"
		"aaaaaa?ceeeeiiiidnooooo?ouuuuy?y";
	static const char *const marca = "4152300641534153024152300415310041523006415341530241523004153103";
	unsigned char b;

	*signo = 0;
	if (c < 0xc0 || c == 0xd7)
		return c;
	*signo = marca[c - 0xc0] - '0';
	b = (unsigned char)base[c - 0xc0];
	return b == 'i' ? 0x01 : b;
}

static const hud_letra *hud_busca_letra(unsigned char c)
{
	size_t i;

	for (i = 0; i < sizeof hud_letras / sizeof hud_letras[0]; i++)
		if (hud_letras[i].letra == c)
			return &hud_letras[i];
	return c == '?' ? NULL : hud_busca_letra('?');
}

/* Un texto se dibuja con la altura de la mayuscula en pixeles y en fino o en
 * negrita. El trazo ocupa `hud_entero` pixeles enteros y un fleco suave. */
static int hud_grosor(int alto, int negrita)
{
	/* en cuerpos pequenos la negrita no llega a dos pixeles: taparia los huecos */
	if (negrita)
		return alto < 11 ? 100 : 62 + alto * 6;
	return 52 + alto * 4;
}

static int hud_entero(int alto, int negrita)
{
	return hud_max((hud_grosor(alto, negrita) + 24) / 64, 1);
}

static int hud_ancho_letra(const hud_letra *l, int alto)
{
	return (l->ancho * alto + 5) / 12;
}

/* Altura de la letra a 1/64 de pixel: la linea base, la minuscula y la
 * mayuscula caen en pixeles enteros, y las barras intermedias tambien. */
static int hud_y_letra(int yu, int alto, int t)
{
	int minuscula = (alto * 7 + 5) / 10;
	int base = alto * 64 - t * 32;
	int media = (alto - minuscula) * 64 + t * 32;
	int cima = t * 32, v;

	if (yu <= 0)
		return base - yu * alto * 64 / 12;
	if (yu <= 8)
		v = base + (media - base) * yu / 8;
	else
		v = media + (cima - media) * (yu - 8) / 4;
	if (yu >= 12 || v <= 0)
		return v;
	return t % 2 ? v / 64 * 64 + 32 : (v + 32) / 64 * 64;
}

static void hud_traza_letra(hud_trazo *t, const hud_letra *l, int signo, int alto, int negrita)
{
	int grueso = hud_entero(alto, negrita);
	int ancho = hud_ancho_letra(l, alto) * 64;
	int px = 0, py = 0, abierto = 0, curva = 0, cx = 0, cy = 0;
	int centro = grueso * 32 + ancho / 2;
	const char *s = l->trazos;

	t->n = 0;
	while (*s) {
		int x, y;

		if (*s == ' ') {
			abierto = 0;
			s++;
			continue;
		}
		if (*s == '~') {
			curva = 1;
			s++;
		}
		x = grueso * 32 + (l->ancho ? (s[0] - '0') * ancho / l->ancho : 0);
		y = hud_y_letra(s[1] - 'e', alto, grueso);
		s += 2;
		/* los palos centrados de estas letras tambien van a pixel entero */
		if (strchr("mTtfY14+", l->letra))
			x = grueso % 2 ? x / 64 * 64 + 32 : (x + 32) / 64 * 64;
		if (curva == 1) {
			cx = x;
			cy = y;
			curva = 2;
			continue;
		}
		if (curva == 2)
			trazo_curva(t, px, py, cx, cy, x, y);
		else if (abierto)
			trazo_recta(t, px, py, x, y);
		curva = 0;
		abierto = 1;
		px = x;
		py = y;
	}
	if (signo == 6) {
		int u = hud_max(alto * 64 / 12, 48), y = hud_y_letra(0, alto, grueso);

		trazo_recta(t, centro, y, centro, y + u);
		trazo_curva(t, centro, y + u, centro + u * 2, y + u * 3, centro - u, y + u * 3);
	} else if (signo) {
		int minus = l->letra > 'Z' || l->letra == 0x01;
		int u = hud_max(alto * 64 / 12, 40);
		int y = (minus ? hud_y_letra(8, alto, grueso) : grueso * 32) - 64 - grueso * 32;

		if (signo == 1)
			trazo_recta(t, centro - u / 2, y, centro + u * 3 / 2, y - u * 2);
		else if (signo == 4)
			trazo_recta(t, centro + u / 2, y, centro - u * 3 / 2, y - u * 2);
		else if (signo == 3) {
			trazo_recta(t, centro - u * 2, y - u, centro - u * 2, y - u);
			trazo_recta(t, centro + u * 2, y - u, centro + u * 2, y - u);
		} else if (signo == 5) {
			trazo_recta(t, centro - u * 2, y, centro, y - u * 2);
			trazo_recta(t, centro, y - u * 2, centro + u * 2, y);
		} else {
			trazo_curva(t, centro - u * 5 / 2, y - u / 2, centro - u, y - u * 5 / 2,
				centro, y - u);
			trazo_curva(t, centro, y - u, centro + u, y + u / 2,
				centro + u * 5 / 2, y - u * 3 / 2);
		}
	}
}

/* Dibuja una letra (si hay `fb`) y devuelve cuanto avanza. */
static int hud_pinta_letra(ee_framebuffer *fb, int x, int y, int alto, int negrita,
		unsigned char c, uint32_t color)
{
	int signo = 0;
	const hud_letra *l;

	if (c == ' ')
		return (alto * 45 + 50) / 100;
	if (c == 0xa1 || c == 0xbf) /* apertura de signos: no hace falta en el HUD */
		return 0;
	l = hud_busca_letra(hud_letra_base(c, &signo));
	if (!l)
		return 0;
	if (fb) {
		uint32_t clave = 0x80000000u | ((uint32_t)negrita << 20) |
			((uint32_t)hud_min(alto, 1023) << 8) | c;
		hud_cacheada *e = hud_busca_cache(clave);

		if (!e->clave) {
			hud_trazo t;
			int grosor = hud_grosor(alto, negrita);

			hud_traza_letra(&t, l, signo, alto, negrita);
			mascara_prepara(&e->m, &t, grosor, -4096, -4096, 4096, 4096);
			if (e->m.alfa)
				mascara_traza(&e->m, &t, grosor);
			e->clave = clave;
			hud_n_cache++;
		}
		if (e->m.alfa)
			mascara_pinta(fb, &e->m, x, y, color, 255);
	}
	/* el palo grueso ya separa: en negrita grande hace falta menos aire */
	return hud_ancho_letra(l, alto) + hud_entero(alto, negrita) +
		(alto * (negrita && alto >= 11 ? 14 : 22) + 50) / 100;
}

int hud_ancho_texto(const char *texto, int alto, int negrita)
{
	int w = 0;

	for (; *texto; texto++)
		w += hud_pinta_letra(NULL, 0, 0, alto, negrita, (unsigned char)*texto, 0);
	return w;
}

/* `y` es la cima de las mayusculas. Devuelve la x donde acaba el texto. */
int hud_texto(ee_framebuffer *fb, int x, int y, int alto, int negrita,
		uint32_t color, const char *texto)
{
	for (; *texto; texto++)
		x += hud_pinta_letra(fb, x, y, alto, negrita, (unsigned char)*texto, color);
	return x;
}

static void hud_texto_derecha(ee_framebuffer *fb, int x, int y, int alto, int negrita,
		uint32_t color, const char *texto)
{
	(void)hud_texto(fb, x - hud_ancho_texto(texto, alto, negrita), y, alto, negrita,
		color, texto);
}

/* Texto que no pasa de `max` pixeles: lo que sobra se cambia por dos puntos. */
int hud_texto_corto(ee_framebuffer *fb, int x, int y, int alto, int negrita,
		uint32_t color, const char *texto, int max)
{
	char buf[256];
	size_t n;

	snprintf(buf, sizeof buf, "%s", texto);
	n = strlen(buf);
	while (n > 0 && hud_ancho_texto(buf, alto, negrita) > max) {
		n--;
		while (n > 0 && buf[n - 1] == ' ')
			n--;
		snprintf(buf + n, sizeof buf - n, "%s", n + 3 < sizeof buf ? ".." : "");
	}
	return hud_texto(fb, x, y, alto, negrita, color, buf);
}

/* ---------------------------------------------------------------- iconos */

/* Iconos propios en una rejilla de 24x24: cada punto son dos letras (x, y)
 * desde 'a', con la y hacia abajo. '#' rellena el trazo como poligono y '~'
 * hace curvas como en la tipografia. La segunda capa va en otro color. */
enum {
	ICONO_PERSONA, ICONO_PICO, ICONO_MAZA, ICONO_LANZA, ICONO_HONDA, ICONO_ARCO,
	ICONO_ESPADA, ICONO_JABALINA, ICONO_ARCO_COMPUESTO, ICONO_ESPADA_LARGA,
	ICONO_CABALLO, ICONO_CAPITAL, ICONO_CASA, ICONO_CUARTEL, ICONO_TORRE,
	ICONO_DIANA, ICONO_ESTABLO, ICONO_EPOCA, ICONO_MATRAZ, ICONO_CANDADO,
	ICONO_RELOJ, ICONO_COMIDA, ICONO_MADERA, ICONO_PIEDRA, ICONO_ORO, ICONO_HIERRO,
	ICONO_CERRAR, ICONO_EDIFICIO, ICONO_MURALLA, ICONO_PUERTA,
	ICONO_AVION, ICONO_BOMBARDERO, ICONO_HELICOPTERO, ICONO_GLOBO, ICONO_AEROPUERTO,
	ICONO_ASENTAMIENTO, ICONO_BARCO, ICONO_PUERTO, ICONO_BAJAR,
	ICONO_CORAZON, ICONO_VELOCIDAD, ICONO_ESCUDO_CHOQUE, ICONO_ESCUDO_FLECHA,
	ICONO_ESCUDO_PUNZANTE, ICONO_ESCUDO_BALA, ICONO_ESCUDO_LASER, ICONO_ESTRELLA, ICONO_TOTAL
};

/* El contorno de las cinco protecciones; dentro va contra que protege. */
#define ESCUDO "#mbvevl~vsmx~dsdlde"

static const char *const hud_iconos[ICONO_TOTAL][2] = {
	{ "#mc~qcqg~qkmk~ikig~icmc #ev~emmm~umuv", NULL },
	{ "eurh if~shtq", NULL },
	{ "#etpftevhtlgv", NULL },
	{ "euri #wbtkng", NULL },
	{ "fe~fpnq fe~retn #qm~tmtp~tsqs~nsnp~nmqm", NULL },
	{ "hd~tdtm~tvhv hdhv dmvm sjvmsp", NULL },
	{ "#ueuilrhnqe fmmt iqeu", NULL },
	{ "csmi #qeokkg ivsn #whuoqk", NULL },
	{ "fd~jdlg~sism~sqls~jvfv fdfv dmwm tjwmtp", NULL },
	{ "#wcwfkrhotc enlu hrdv", NULL },
	{ "#pdngijeogrlpnokvuvumsh", NULL },
	{ "#cjmcwj #cswswvcv glgr mlmr slsr", NULL },
	{ "#bmmcxm #emumuvovopkpkvev", NULL },
	{ "mcueul~usmw~eselee mc mhmr ikqk", NULL },
	{ "#fdidiglgldndngqgqdtdtkrmrvovorkrkvhvhmfk", NULL },
	{ "md~vdvm~vvmv~dvdm~ddmd #mj~pjpm~ppmp~jpjm~jjmj", NULL },
	{ "hu~dndl~dcmc~vcvl~vnru euku nutu", NULL },
	{ "emmfum etmmut", NULL },
	{ "kdkjet~dvgvsv~vvutojod idqd #iqqqsugu", NULL },
	{ "#fltltvfv ilih~idmd~qdqhql", NULL },
	{ "md~vdvm~vvmv~dvdm~ddmd mhmmpo", NULL },
	{ "#mi~efen~fvmu~tvun~ufmi", "mi~mepc" },
	{ "#dirirsds #dj~bjbn~brdr", "#ri~vivn~vsrs~nsnn~niri" },
	{ "#dsflkhrgvlusqugu", "#flkhrgomim" },
	{ "#me~ueum~uumu~euem~eeme", "mi~qiqm~qqmq~iqim~iimi" },
	{ "#dlplrtbt #pltgwort", "#dlhgtgpl" },
	{ "ggss sggs", NULL },
	{ "#dvdhnhnv #plvlvvpv", NULL },
	{ "#bubieieleiiiilpipimitipllilliipimitiwiwubu", NULL },
	{ "#bvbfifiv #pvpfwfwv", "ilpl ippp mjmv" },
	{ "#mbniwnwpnnnspupvmukvkujsknbpbnkh", NULL },
	{ "#mbnhxlxnnmnspvmujvksknbnbllh gkgm rkrm", NULL },
	{ "#gjnjrmrpgpemem jpjs opos fsrs", "bgvg lglj" },
	{ "#mb~tbti~tnoq~jqjq~fnfi~fbmb", "jqks pqos #jspsovkv" },
	{ "#bohohkjkjopowtwvbv", "#nchglgljojojmjtgtg" },
	{ "#bmmdxmumuvovopkpkvevem", "mdmb mbrb" },
	{ "#bqxquvfv #ncndvonoco", "mcmq #kfkodo" },
	{ "me~qeqc~ea #mbocmdkc mdmv hihi hhrh eo~fvmv~tvto cqeogq rqtovq", NULL },
	{ "#bjljjoeo gjgcjh pdpq mnpqsn buwu", NULL },
	{ "#mv~bmbh~bdgd~kdmh~odsd~xdxh~xmmv", NULL },
	{ "dfkmdt mftmmt", NULL },
	{ ESCUDO, "#mg~rgrl~rqmq~hqhl~hgmg" },
	{ ESCUDO, "#mfrlolorkrklhl" },
	{ ESCUDO, "#mfqrir" },
	{ ESCUDO, "#krkj~meojor" },
	{ ESCUDO, "#ofimlmksqknk" },
	{ "#mbojwjqnsumqguincjkj", NULL }
};

static void hud_capa_icono(ee_framebuffer *fb, int x, int y, int tam, int icono, int capa,
		uint32_t color, int alfa)
{
	uint32_t clave = 0x40000000u | ((uint32_t)capa << 20) | ((uint32_t)hud_min(tam, 1023) << 8) |
		(uint32_t)icono;
	hud_cacheada *e;
	const char *s = hud_iconos[icono][capa], *p;
	hud_trazo t;
	int grosor = hud_max(tam * 64 * 8 / 100, 80), pasada;

	if (!s)
		return;
	e = hud_busca_cache(clave);
	if (!e->clave) {
		/* la primera pasada mide el conjunto y la segunda dibuja cada trazo */
		for (pasada = 0; pasada < 2; pasada++) {
			t.n = 0;
			for (p = s; *p;) {
				int relleno = *p == '#';
				int px = 0, py = 0, x0 = 0, y0 = 0, abierto = 0;

				if (pasada)
					t.n = 0;
				if (relleno)
					p++;
				while (*p && *p != ' ') {
					int curva = *p == '~', cx = 0, cy = 0, qx, qy;

					if (curva) {
						cx = (p[1] - 'a') * tam * 64 / 24;
						cy = (p[2] - 'a') * tam * 64 / 24;
						p += 3;
					}
					qx = (p[0] - 'a') * tam * 64 / 24;
					qy = (p[1] - 'a') * tam * 64 / 24;
					p += 2;
					if (curva)
						trazo_curva(&t, px, py, cx, cy, qx, qy);
					else if (abierto)
						trazo_recta(&t, px, py, qx, qy);
					else {
						x0 = qx;
						y0 = qy;
					}
					abierto = 1;
					px = qx;
					py = qy;
				}
				if (relleno)
					trazo_recta(&t, px, py, x0, y0);
				if (*p == ' ')
					p++;
				if (pasada && e->m.alfa) {
					if (relleno)
						mascara_rellena(&e->m, &t);
					else
						mascara_traza(&e->m, &t, grosor);
				}
			}
			if (!pasada)
				mascara_prepara(&e->m, &t, grosor, -4096, -4096, 4096, 4096);
		}
		e->clave = clave;
		hud_n_cache++;
	}
	if (e->m.alfa)
		mascara_pinta(fb, &e->m, x, y, color, alfa);
}

static void hud_icono(ee_framebuffer *fb, int x, int y, int tam, int icono, uint32_t color)
{
	hud_capa_icono(fb, x, y, tam, icono, 0, color, 255);
	hud_capa_icono(fb, x, y, tam, icono, 1, color, 255);
}

static void hud_icono_recurso(ee_framebuffer *fb, int x, int y, int tam, int recurso)
{
	int icono = ICONO_COMIDA + recurso - EE_RESOURCE_FOOD;

	hud_capa_icono(fb, x, y, tam, icono, 0, hud_color_recurso[recurso], 255);
	hud_capa_icono(fb, x, y, tam, icono, 1, hud_color_recurso_luz[recurso], 255);
}

/* Icono de un objeto de la tabla de reglas; los demas, por su clase. */
static int hud_icono_objeto(uint32_t id, int edificio)
{
	switch (id) {
	case EE_SK_DOCK_ID: case EE_SK_SHIPYARD_ID: case EE_SK_SPACE_DOCK_ID: return ICONO_PUERTO;
	case EE_SK_CITIZEN_ID: return ICONO_PICO;
	case 20: return ICONO_MAZA;
	case 24: return ICONO_LANZA;
	case 207: return ICONO_HONDA;
	case 10: return ICONO_ARCO;
	case 22: return ICONO_ESPADA;
	case 296: return ICONO_JABALINA;
	case 15: return ICONO_ARCO_COMPUESTO;
	case 23: return ICONO_ESPADA_LARGA;
	case 137: return ICONO_CABALLO;
	case EE_SK_CAPITAL_ID: return ICONO_CAPITAL;
	case EE_SK_HOUSE_ID: return ICONO_CASA;
	case EE_SK_SETTLEMENT_ID: case EE_SK_TOWN_CENTER_ID: return ICONO_ASENTAMIENTO;
	case EE_SK_BARRACKS_ID: return ICONO_CUARTEL;
	case 47: case 461: case 462: case 463: case 464: case 465: case 466: case 765:
	case EE_SK_WOOD_TOWER_ID: case EE_SK_AA_ID: case 147: case 768: case EE_SK_SPACE_TURRET_ID: return ICONO_TORRE;
	case 54: return ICONO_DIANA;
	case 64: return ICONO_ESTABLO;
	case 511: case 90: return ICONO_GLOBO;
	case 379: case 79: case 9: return ICONO_BOMBARDERO;
	case 72: case 71: case 77: case 8: case 85: case 80: case 680: return ICONO_AVION;
	case 305: case 6: case 290: case 51: case 376: case 3: return ICONO_HELICOPTERO;
	case EE_SK_AIRPORT_ID: return ICONO_AEROPUERTO;
	case EE_SK_WALL_ID: case EE_SK_WOOD_WALL_ID: return ICONO_MURALLA;
	case EE_SK_GATE_ID: return ICONO_PUERTA;
	default: break;
	}
	return edificio ? ICONO_EDIFICIO : ICONO_PERSONA;
}

/* ---------------------------------------------------------------- textos */

void hud_retrato(const play_game *g, ee_framebuffer *fb, uint32_t id, int x, int y, int lado, int r)
{
	if (!hud_miniatura(g, fb, id, x, y, lado, lado, r, 0))
		hud_icono(fb, x + lado / 8, y + lado / 8, lado * 3 / 4, hud_icono_objeto(id, 0), HUD_PROPIO);
}

/* Nombre latin-1 en ASCII, para los sitios que no usan la letra del HUD (el
 * titulo de la ventana). */
void nombre_ascii(const char *origen, char *destino, size_t n)
{
	size_t i, j = 0;

	for (i = 0; origen[i] && j + 1 < n; i++) {
		int signo;
		unsigned char c = hud_letra_base((unsigned char)origen[i], &signo);

		if (c == 0x01)
			c = 'i';
		else if (c == 0xb7)
			c = '-';
		destino[j++] = c >= 0x20 && c < 0x7f ? (char)c : '?';
	}
	destino[j] = '\0';
}

/* El nucleo guarda sus nombres en ASCII: aqui se les pone la tilde. */
const char *hud_etiqueta(const char *nombre)
{
	static const char *const tildes[][2] = {
		{ "Caballeria", "Caballer\xed" "a" },
		{ "Faro de Alejandria", "Faro de Alejandr\xed" "a" },
		{ "Biblioteca de Alejandria", "Biblioteca de Alejandr\xed" "a" },
		{ "Estacion orbital", "Estaci\xf3n orbital" },
		{ "Sargon", "Sarg\xf3n" },
		{ "Anibal", "An\xed" "bal" },
		{ "Julio Cesar", "Julio C\xe9sar" },
		{ "Napoleon", "Napole\xf3n" },
		{ "Molotov cibernetico", "Molotov cibern\xe9tico" },
		{ "Galeria de tiro", "Galer\xed" "a de tiro" },
		{ "Helicoptero", "Helic\xf3ptero" },
		{ "Titanico", "Tit\xe1nico" },
		{ "Sanson", "Sans\xf3n" },
		{ "Barbaro", "B\xe1rbaro" },
		{ "Canon de mano", "Ca\xf1\xf3n de mano" },
		{ "Guardia de elite", "Guardia de \xe9lite" },
		{ "Guardian", "Guardi\xe1n" },
		{ "Caballeria persa", "Caballer\xed" "a persa" },
		{ "Dragon", "Drag\xf3n" },
		{ "Fabrica de tanques", "F\xe1" "brica de tanques" },
		{ "Fabrica cibernetica", "F\xe1" "brica cibern\xe9tica" },
		{ "Granja robotica", "Granja rob\xf3tica" },
		{ "Laboratorio cibernetico", "Laboratorio cibern\xe9tico" },
		{ "Canon de bronce", "Ca\xf1\xf3n de bronce" },
		{ "Canon anticarro", "Ca\xf1\xf3n anticarro" },
		{ "Artilleria", "Artiller\xed" "a" },
		{ "Obus", "Ob\xfas" },
		{ "Medico", "M\xe9" "dico" },
		{ "Paladin", "Palad\xedn" },
		{ "Hercules", "H\xe9rcules" },
		{ "Tanque antiaereo", "Tanque antia\xe9reo" },
		{ "Centurion", "Centuri\xf3n" },
		{ "Escorpion", "Escorpi\xf3n" },
		{ "Hiperion", "Hiperi\xf3n" },
		{ "Hiperion II", "Hiperi\xf3n II" },
		{ "Transporte atomico", "Transporte at\xf3mico" },
		{ "Transporte Gargantua", "Transporte Gargant\xfa" "a" },
		{ "Galeon", "Gale\xf3n" },
		{ "Galeon imperial", "Gale\xf3n imperial" },
		{ "Galeon real", "Gale\xf3n real" },
		{ "Navio de linea", "Nav\xedo de l\xednea" },
		{ "Canonero", "Ca\xf1onero" },
		{ "Atomica I", "At\xf3mica I" },
		{ "Atomica II", "At\xf3mica II" },
		{ "Atomica Moderna", "At\xf3mica Moderna" }
	};
	size_t i;

	for (i = 0; i < sizeof tildes / sizeof tildes[0]; i++)
		if (!strcmp(nombre, tildes[i][0]))
			return tildes[i][1];
	return nombre;
}

const char *hud_nombre_objeto(const ee_sk_match *m, uint32_t id)
{
	const ee_sk_rule *rule = ee_sk_rule_of(m, id);
	const ee_economy_object *o;

	if (rule)
		return hud_etiqueta(rule->label);
	if (id == EE_SK_TOWN_CENTER_ID)
		return "Centro de ciudad";
	if (id == EE_GRANERO_MEJORADO_ID)
		return "Granero poblado";
	o = m->economy ? ee_economy_get(m->economy, id) : NULL;
	return o && o->name[0] ? o->name : "Objeto sin nombre";
}

const char *texto_estado_tech(int estado)
{
	switch (estado) {
	case EE_SK_TECH_OK: return "Disponible";
	case EE_SK_TECH_SIN_ARBOL: return "Sin \xe1rbol";
	case EE_SK_TECH_NO_EXISTE: return "No existe";
	case EE_SK_TECH_NO_INVESTIGABLE: return "No investigable";
	case EE_SK_TECH_SIN_EDIFICIO: return "Falta edificio";
	case EE_SK_TECH_EPOCA: return "Otra \xe9poca";
	case EE_SK_TECH_REQUISITO: return "Falta requisito";
	case EE_SK_TECH_YA_INVESTIGADA: return "Investigada";
	case EE_SK_TECH_EN_COLA: return "En cola";
	case EE_SK_TECH_COLA_LLENA: return "Cola llena";
	case EE_SK_TECH_FALTAN_RECURSOS: return "Faltan recursos";
	default: return "?";
	}
}

/* Que desbloquea la tecnologia: los objetos de la lista de reglas que pasan a
 * estar disponibles. Si solo encadena con otra tecnologia, se dice. */
static void texto_desbloquea(const ee_sk_match *m, uint32_t tech_id, char *buf, size_t n)
{
	const ee_tech_node *filas[32];
	size_t i, total, usado = 0;
	int en_lista = 0, otras = 0;

	if (n == 0)
		return;
	buf[0] = '\0';
	if (!m->techtree)
		return;
	total = ee_techtree_unlocked_by(m->techtree, tech_id, filas, 32);
	for (i = 0; i < total; i++) {
		const ee_sk_rule *rule = filas[i]->object_id ?
			ee_sk_rule_of(m, filas[i]->object_id) : NULL;
		int escrito;

		if (!rule) {
			otras++;
			continue;
		}
		if (usado + 2 >= n)
			break;
		escrito = snprintf(buf + usado, n - usado, "%s%s", usado ? ", " : "",
			hud_etiqueta(rule->label));
		if (escrito > 0)
			usado += (size_t)escrito;
		if (usado >= n)
			usado = n - 1;
		en_lista++;
	}
	if (!en_lista)
		snprintf(buf, n, "requisito de otras tecnolog\xed" "as");
	else if (otras > 0 && usado + 2 < n)
		snprintf(buf + usado, n - usado, " (+%d m\xe1s)", otras);
}

/* "2,5" a partir de 2.5: un decimal, y solo si hace falta. */
static void texto_medida(float v, char *buf, size_t n)
{
	int decimas = (int)(v * 10.0f + 0.5f);

	if (decimas % 10)
		snprintf(buf, n, "%d,%d", decimas / 10, decimas % 10);
	else
		snprintf(buf, n, "%d", decimas / 10);
}

/* "Zona 1,7" o, si el dano baja por fuera, "Zona 1,7 a 2,6"; vacia si no da en zona. */
static void texto_zona(const ee_sk_match *m, int equipo, uint32_t id, char *buf, size_t n)
{
	ee_sk_zona zona;
	char entero[16], borde[16];

	buf[0] = '\0';
	if (!ee_sk_area(m, equipo, id, &zona) || zona.borde < 0.25f)
		return;
	texto_medida(zona.entero, entero, sizeof entero);
	texto_medida(zona.borde, borde, sizeof borde);
	if (zona.borde > zona.entero)
		snprintf(buf, n, "Zona %s a %s", entero, borde);
	else
		snprintf(buf, n, "Zona %s", entero);
}

/* Que cura el objeto, o una cadena vacia. */
static void texto_cura(const ee_sk_match *m, int equipo, uint32_t id, char *buf, size_t n)
{
	ee_sk_heal c;
	char ritmo[16], radio[16];

	buf[0] = '\0';
	if (!ee_sk_heals(m, equipo, id, &c))
		return;
	texto_medida(c.ritmo, ritmo, sizeof ritmo);
	texto_medida(c.radio, radio, sizeof radio);
	snprintf(buf, n, "Cura %s por segundo   Alcance %s", ritmo, radio);
}

static const char *texto_recolecta(uint32_t atributo)
{
	switch (atributo) {
	case EE_ATTRIBUTE_GATHER_WOOD: return "madera";
	case EE_ATTRIBUTE_GATHER_STONE: return "piedra";
	case EE_ATTRIBUTE_GATHER_GOLD: return "oro";
	case EE_ATTRIBUTE_GATHER_IRON: return "hierro";
	case EE_ATTRIBUTE_GATHER_FARM: return "granjas";
	default: return "caza y frutos";
	}
}

/* Que dan las tecnologias que no desbloquean nada: a quien y cuanto. 0 si no es de
 * esas. */
static int texto_efectos(const ee_sk_match *m, uint32_t tech_id, char *buf, size_t n)
{
	const ee_tech_node *node = m->techtree ? ee_techtree_get(m->techtree, tech_id) : NULL;
	size_t usado = 0;
	uint32_t k;

	for (k = 0; node && k < node->n_effects && usado < n; k++) {
		const ee_tech_effect *e = &node->effects[k];
		const ee_economy_healing *area;
		char texto[64], ritmo[16], radio[16];
		const char *quien;
		int escrito;

		quien = ee_sk_effect_on(m, e, EE_SK_CITIZEN_ID) ? "Ciudadanos" :
			ee_sk_effect_on(m, e, EE_SK_HOUSE_ID) ? "Edificios" :
			e->attribute == EE_ATTRIBUTE_COMISION ? "Env\xedos" :
			ee_sk_effect_on(m, e, EE_SK_HOSPITAL_ID) ? "Hospital" :
			ee_sk_effect_on(m, e, EE_SK_DOCK_ID) ? "Puerto" :
			ee_sk_effect_on(m, e, EE_SK_SPACE_DOCK_ID) ? "Muelle espacial" : NULL;
		if (!quien)
			continue;
		switch (e->attribute) {
		case EE_ATTRIBUTE_HIT_POINTS:
			snprintf(texto, sizeof texto, "+%d %% de vida", (int)(100.0f * e->relative + 0.5f));
			break;
		case EE_ATTRIBUTE_COMISION:
			snprintf(texto, sizeof texto, "comisi\xf3n del 50 al %d %%",
				50 - (int)(100.0f * e->relative + 0.5f));
			break;
		case EE_ATTRIBUTE_ATTACK:
			snprintf(texto, sizeof texto, "+%d de ataque", (int)(e->absolute + 0.5f));
			break;
		case EE_ATTRIBUTE_VELOCITY:
			snprintf(texto, sizeof texto, "m\xe1s r\xe1pidos");
			break;
		case EE_ATTRIBUTE_AREA:
			area = ee_economy_healing_get(m->economy, e->area);
			if (!area)
				continue;
			texto_medida(area->rate, ritmo, sizeof ritmo);
			texto_medida(area->radius, radio, sizeof radio);
			snprintf(texto, sizeof texto, "%s %s/s a %s celdas",
				ee_sk_effect_on(m, e, EE_SK_DOCK_ID) ? "repara barcos" :
				ee_sk_effect_on(m, e, EE_SK_SPACE_DOCK_ID) ? "repara naves" : "cura", ritmo, radio);
			break;
		case EE_ATTRIBUTE_GATHER_WOOD:
		case EE_ATTRIBUTE_GATHER_STONE:
		case EE_ATTRIBUTE_GATHER_GOLD:
		case EE_ATTRIBUTE_GATHER_IRON:
		case EE_ATTRIBUTE_GATHER_HUNT:
		case EE_ATTRIBUTE_GATHER_FARM:
			/* la caza y los frutos van siempre juntos: se dicen una vez */
			snprintf(texto, sizeof texto, "-%d %% de tiempo en %s",
				(int)(-100.0f * e->relative + 0.5f), texto_recolecta(e->attribute));
			break;
		default:
			continue;
		}
		escrito = usado ? snprintf(buf + usado, n - usado, ", %s", texto) :
			snprintf(buf, n, "%s: %s", quien, texto);
		if (escrito > 0)
			usado += (size_t)escrito;
	}
	return usado > 0;
}

/* Reserva en texto, redondeada hacia abajo: 49,8 no llega para pagar 50. */
static void texto_reserva(float v, char *buf, size_t n)
{
	int entero = v > 0.0f ? (v < 1.0e9f ? (int)v : 1000000000) : 0;

	if (entero >= 1000000)
		snprintf(buf, n, "%dM", entero / 1000000);
	else if (entero >= 100000)
		snprintf(buf, n, "%dk", entero / 1000);
	else
		snprintf(buf, n, "%d", entero);
}

/* ------------------------------------------------------------- geometria */

/* Las medidas estan dadas para 800x600 y crecen con la ventana. */
int hud_u(const hud_geo *geo, int v)
{
	return (v * geo->escala + 50) / 100;
}

/* Cuerpos de letra: menor, normal y titulo (altura de la mayuscula). */
int hud_menor(const hud_geo *geo)
{
	return hud_max(hud_u(geo, 8), 7);
}

int hud_cuerpo(const hud_geo *geo)
{
	return hud_max(hud_u(geo, 9), 8);
}

int hud_titulo(const hud_geo *geo)
{
	return hud_max(hud_u(geo, 11), 9);
}

/* Edificio propio terminado que esta seleccionado, o NULL. */
static const ee_sk_entity *hud_edificio_elegido(const play_game *g)
{
	const ee_sk_match *m = &g->skirmish;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (e->alive && e->selected && e->team == mi_equipo)
			return ee_sk_produces(e) ? e : NULL;
	}
	return NULL;
}

int hud_edificio(const play_game *g)
{
	const ee_sk_entity *e = hud_edificio_elegido(g);

	return e ? (int)(e - g->skirmish.entities) : -1;
}

int hud_entrena(const play_game *g)
{
	uint32_t ids[EE_SK_ROSTER_MAX];

	return hud_lista_unidades(g, ids, EE_SK_ROSTER_MAX) > 0;
}

/* Los edificios propios seleccionados que pueden entrenar: `sel` es de EE_SK_MAX_ENTITIES. */
static size_t hud_elegidos(const play_game *g, int *sel)
{
	const ee_sk_match *m = &g->skirmish;
	size_t n = 0, i;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].selected && m->entities[i].team == mi_equipo && ee_sk_produces(&m->entities[i]))
			sel[n++] = (int)i;
	return n;
}

int hud_quien_entrena(const play_game *g, uint32_t id)
{
	int sel[EE_SK_MAX_ENTITIES];
	size_t n = hud_elegidos(g, sel);

	return ee_sk_least_busy(&g->skirmish, mi_equipo, id, sel, n);
}

/* Cuantos encargos de esa unidad, o de todas con 0, hay en esa cola. */
static int hud_en_cola(const ee_sk_cola *c, uint32_t id)
{
	int k, n = 0;

	for (k = 0; c && k < c->n; k++)
		n += !id || c->tipo[k] == id;
	return n;
}

int hud_quien_cancela(const play_game *g, uint32_t id)
{
	const ee_sk_match *m = &g->skirmish;
	float mas = 0.0f;
	int mejor = -1;
	size_t i;

	for (i = 0; i < m->n_colas; i++) {
		const ee_sk_cola *c = &m->colas[i];
		float trabajo;

		if (c->equipo != mi_equipo || !m->entities[c->edificio].selected || !hud_en_cola(c, id))
			continue;
		/* a igualdad, el de mayor indice: al reves que al encargar */
		trabajo = ee_sk_queue_work(m, c->edificio);
		if (mejor < 0 || trabajo >= mas) {
			mejor = c->edificio;
			mas = trabajo;
		}
	}
	return mejor;
}

int hud_parados(const play_game *g)
{
	const ee_sk_match *m = &g->skirmish;
	int n = 0;
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		n += m->entities[i].alive && m->entities[i].team == mi_equipo &&
			m->entities[i].state == EE_SK_IDLE && ee_sk_is_builder(m, &m->entities[i]);
	return n;
}

int hud_construye(const play_game *g)
{
	const ee_sk_match *m = &g->skirmish;
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].selected && m->entities[i].team == mi_equipo &&
			ee_sk_is_builder(m, &m->entities[i]))
			return 1;
	return 0;
}

/* Todas las unidades del juego, de tierra, aire y mar: `ids` es de 3 * EE_SK_ROSTER_MAX. */
static size_t hud_todas(const ee_sk_match *m, uint32_t *ids)
{
	size_t n = ee_sk_roster(m, ids, EE_SK_ROSTER_MAX);

	n += ee_sk_roster_air(m, ids + n, EE_SK_ROSTER_MAX);
	return n + ee_sk_roster_sea(m, ids + n, EE_SK_ROSTER_MAX);
}

/* Unidades que ofrece ahora la tarjeta: las del edificio seleccionado. Las de otras epocas y
 * las que una mejora ya ha sustituido no salen; las que solo esperan a una mejora, si. */
size_t hud_lista_unidades(const play_game *g, uint32_t *ids, size_t max)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_sk_entity *edificio = hud_edificio_elegido(g);
	uint32_t todas[3 * EE_SK_ROSTER_MAX];
	size_t total = edificio ? hud_todas(m, todas) : 0, n = 0, i;

	for (i = 0; i < total && n < max; i++)
		if (ee_sk_trains(m, edificio->type_id, todas[i]) && ee_sk_offers(m, mi_equipo, todas[i]))
			ids[n++] = todas[i];
	return n;
}

/* Primero la capital y el centro de ciudad; los demas, por su ID: no cambian de sitio. */
static uint32_t hud_orden_edificio(uint32_t id)
{
	return id == EE_SK_CAPITAL_ID ? 0 : id == EE_SK_TOWN_CENTER_ID ? 1 : id + 2;
}

size_t hud_lista_elige(const play_game *g, uint32_t *ids, size_t max)
{
	const ee_sk_match *m = &g->skirmish;
	uint32_t vistos[128], todas[3 * EE_SK_ROSTER_MAX];
	size_t total = hud_todas(m, todas), n_vistos = 0, n = 0, i, k;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (e->team != mi_equipo || e->muro || !ee_sk_produces(e))
			continue;
		for (k = 0; k < n_vistos && vistos[k] != e->type_id; k++)
			;
		if (k < n_vistos || n_vistos == sizeof vistos / sizeof vistos[0])
			continue;
		vistos[n_vistos++] = e->type_id;
		for (k = 0; k < total && !(ee_sk_trains(m, e->type_id, todas[k]) &&
			ee_sk_offers(m, mi_equipo, todas[k])); k++)
			;
		if (k == total || n == max)
			continue;
		for (k = n++; k > 0 && hud_orden_edificio(ids[k - 1]) > hud_orden_edificio(e->type_id); k--)
			ids[k] = ids[k - 1];
		ids[k] = e->type_id;
	}
	return n;
}

size_t hud_lista_edificios(const play_game *g, uint32_t *ids)
{
	size_t total = ee_sk_roster_buildings(&g->skirmish, ids, EE_SK_ROSTER_MAX), i, n = 0, k = 0;
	uint32_t espacio[EE_SK_ROSTER_MAX], maravilla[EE_SK_MARAVILLAS];
	size_t n_maravillas = 0, n_nuevos = 0;
	uint32_t nuevos[EE_SK_ROSTER_MAX];

	/* cada nivel de torre o de muralla ocupa el sitio del primero; los del poder de otro no
	 * salen, y van detras de los demas. Los del espacio, donde lo hay, los que guardan unidades,
	 * los de madera y las maravillas, al final: asi no cambian las teclas de los otros */
	for (i = 0; i < total; i++) {
		uint32_t poder = ee_sk_power_of(ids[i]);

		if (ee_sk_wonder_kind(&g->skirmish, ids[i])) {
			if (n_maravillas < EE_SK_MARAVILLAS)
				maravilla[n_maravillas++] = ids[i];
			continue;
		}
		if (ee_sk_goes_in_space(ids[i])) {
			if (ee_sk_has_space(&g->skirmish))
				espacio[k++] = ids[i];
			continue;
		}
		if (ids[i] == EE_SK_FORTRESS_ID || ids[i] == EE_SK_TELEPORTER_ID ||
			ids[i] == EE_SK_WOOD_TOWER_ID || ids[i] == EE_SK_WOOD_WALL_ID) {
			nuevos[n_nuevos++] = ids[i];
			continue;
		}
		if (!poder || ee_sk_civ_power(&g->skirmish, mi_equipo, poder))
			ids[n++] = ee_sk_current(&g->skirmish, mi_equipo, ids[i]);
	}
	if (ee_sk_can_found(&g->skirmish, mi_equipo) && total < EE_SK_ROSTER_MAX) {
		/* en una mision, el capitolio que falta va el primero */
		memmove(ids + 1, ids, n * sizeof *ids);
		ids[0] = EE_SK_CAPITAL_ID;
		n++;
	}
	for (i = 0; i < k; i++)
		ids[n++] = espacio[i];
	for (i = 0; i < n_nuevos; i++)
		ids[n++] = nuevos[i];
	for (i = 0; i < n_maravillas; i++)
		ids[n++] = maravilla[i];
	return n;
}

/* Paginas que hacen falta para `n` casillas y la que se ve. */
static int hud_paginas(const play_game *g, size_t n, int *pagina)
{
	int paginas = hud_max((int)((n + EE_PLAY_POR_PAGINA - 1) / EE_PLAY_POR_PAGINA), 1);

	*pagina = hud_limita(g->tarjeta_pagina, 0, paginas - 1);
	return paginas;
}

size_t hud_unidades_pagina(const play_game *g, uint32_t *ids)
{
	uint32_t todas[EE_SK_ROSTER_MAX];
	size_t n = hud_lista_unidades(g, todas, EE_SK_ROSTER_MAX), i, k = 0;
	int pagina;

	(void)hud_paginas(g, n, &pagina);
	for (i = (size_t)pagina * EE_PLAY_POR_PAGINA; i < n && k < EE_PLAY_POR_PAGINA; i++)
		ids[k++] = todas[i];
	return k;
}

uint32_t hud_tipo_elige(const play_game *g, int k)
{
	uint32_t ids[EE_SK_ROSTER_MAX];
	size_t n = hud_lista_elige(g, ids, EE_SK_ROSTER_MAX);
	int pagina;

	(void)hud_paginas(g, n, &pagina);
	k += pagina * EE_PLAY_POR_PAGINA;
	return k >= 0 && (size_t)k < n ? ids[k] : 0;
}

/* Edificios propios terminados de ese tipo y, en `puesto`, que numero hace `cual`, desde 1. */
static int hud_cuantos_edificios(const ee_sk_match *m, uint32_t id, int cual, int *puesto)
{
	size_t i;
	int n = 0;

	if (puesto)
		*puesto = 0;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (e->type_id != id || e->team != mi_equipo || !ee_sk_produces(e))
			continue;
		n++;
		if (puesto && (int)i == cual)
			*puesto = n;
	}
	return n;
}

size_t hud_lista_investigacion(const play_game *g, uint32_t *ids, size_t max)
{
	return tec_lista(g, g->investigacion_grupo, ids, max, NULL);
}

/* Miniaturas de aviones por fila. */
#define HUD_HANGAR_FILA 8

/* Un icono de la ficha a la derecha de la vida, a `desde` del borde. */
static void hud_zona_boton_panel(const hud_geo *geo, int desde, int ancho, hud_zona *z)
{
	z->w = hud_u(geo, ancho);
	z->h = hud_u(geo, 14);
	z->x = geo->seleccion.x + geo->seleccion.w - hud_u(geo, 10 + desde) - z->w;
	z->y = geo->seleccion.y + hud_u(geo, 36);
}

/* Calcula donde va cada panel. Lo usan el dibujo, el raton y las pruebas, para
 * que lo que se pulsa sea lo que se ve. 0 si la ventana es demasiado pequena
 * para el HUD. */
int hud_geometria(const play_game *g, int w, int h, hud_geo *geo)
{
	uint32_t ids[EE_SK_ROSTER_MAX];
	int m, alto, hueco, construye, elige;
	size_t n;

	memset(geo, 0, sizeof *geo);
	if (w < EE_HUD_MIN_ANCHO || h < EE_HUD_MIN_ALTO)
		return 0;
	/* proporcional por debajo de 800x600 y a la mitad de ritmo por encima: en
	 * una ventana grande se gana sobre todo mapa */
	m = hud_min(w * 100 / 800, h * 100 / 600);
	geo->escala = m <= 100 ? m : hud_min(100 + (m - 100) / 2, 200);
	m = geo->margen = hud_u(geo, 8);

	/* arriba: reservas a la izquierda, epoca y reloj a la derecha */
	geo->recursos.x = m;
	geo->recursos.y = m;
	geo->recursos.w = hud_u(geo, 5 * 60 + 74 + 8);
	geo->recursos.h = hud_u(geo, 30);
	geo->epoca.w = hud_u(geo, 212);
	geo->epoca.h = geo->recursos.h;
	geo->epoca.x = w - m - geo->epoca.w;
	geo->epoca.y = m;
	geo->boton_investiga.x = geo->epoca.x + hud_u(geo, 4);
	geo->boton_investiga.y = geo->epoca.y + hud_u(geo, 4);
	geo->boton_investiga.w = hud_u(geo, 40);
	geo->boton_investiga.h = geo->epoca.h - 2 * hud_u(geo, 4);

	/* abajo: tarjeta de ordenes en dos bloques de dos filas */
	/* con ciudadanos seleccionados, los edificios que levantan; con uno que entrene, sus
	 * unidades, y si no, los edificios que entrenan */
	construye = hud_construye(g);
	n = construye ? hud_lista_edificios(g, ids) : hud_lista_unidades(g, ids, EE_SK_ROSTER_MAX);
	elige = !n;
	if (elige)
		n = hud_lista_elige(g, ids, EE_SK_ROSTER_MAX);
	geo->paginas = hud_paginas(g, n, &geo->pagina);
	n = (size_t)hud_min((int)n - geo->pagina * EE_PLAY_POR_PAGINA, EE_PLAY_POR_PAGINA);
	/* con barcos de carga, lo que se les puede mandar */
	geo->n_ordenes = hud_lista_ordenes(g, geo->orden);
	if (geo->n_ordenes)
		geo->paginas = 1;
	geo->n_unidades = construye || elige || geo->n_ordenes ? 0 : (int)n;
	geo->n_elige = elige && !geo->n_ordenes ? (int)n : 0;
	geo->n_edificios = construye ? (int)n : 0;
	geo->primer_edificio = geo->pagina * EE_PLAY_POR_PAGINA;
	geo->ranura = hud_u(geo, 40);
	geo->paso = geo->ranura + hud_u(geo, 4);
	/* el ancho no cambia con el edificio ni con la pagina: los paneles no bailan */
	geo->columnas_unidades = construye ? 0 : EE_PLAY_POR_PAGINA / 2;
	geo->columnas_edificios = construye ? EE_PLAY_POR_PAGINA / 2 + 1 : 1; /* y la de epoca */
	hueco = geo->paso - geo->ranura;
	alto = hud_u(geo, 24) + geo->paso + geo->ranura + hud_u(geo, 8);
	geo->tarjeta.w = 2 * hud_u(geo, 8) + hud_u(geo, 14) - 2 * hueco +
		(geo->columnas_unidades + geo->columnas_edificios) * geo->paso;
	geo->tarjeta.h = alto;
	geo->tarjeta.y = h - m - alto;

	/* minimapa con la proporcion del mapa */
	geo->minimapa.w = hud_u(geo, 160);
	geo->minimapa.h = geo->minimapa.w;
	if (g->terrain.width > 0 && g->terrain.height > 0) {
		int margen = hud_u(geo, 5), lado = geo->minimapa.w - 2 * margen;
		int64_t tw = g->terrain.width, th = g->terrain.height;

		geo->mapa.w = tw >= th ? lado : hud_max((int)(lado * tw / th), 8);
		geo->mapa.h = th >= tw ? lado : hud_max((int)(lado * th / tw), 8);
		geo->minimapa.h = hud_max(geo->mapa.h + 2 * margen, hud_u(geo, 60));
	}
	geo->minimapa.x = w - m - geo->minimapa.w;
	geo->minimapa.y = h - m - geo->minimapa.h;
	geo->mapa.x = geo->minimapa.x + (geo->minimapa.w - geo->mapa.w) / 2;
	geo->mapa.y = geo->minimapa.y + (geo->minimapa.h - geo->mapa.h) / 2;

	/* seleccion a la izquierda y la tarjeta centrada en lo que queda */
	geo->seleccion.x = m;
	geo->seleccion.y = geo->tarjeta.y;
	geo->seleccion.w = hud_min(w - 4 * m - geo->minimapa.w - geo->tarjeta.w, hud_u(geo, 320));
	geo->seleccion.h = alto;
	hueco = geo->minimapa.x - (geo->seleccion.x + geo->seleccion.w);
	geo->tarjeta.x = geo->seleccion.x + geo->seleccion.w + (hueco - geo->tarjeta.w) / 2;
	geo->ranuras_y = geo->tarjeta.y + hud_u(geo, 24);
	geo->unidades_x = geo->tarjeta.x + hud_u(geo, 8);
	geo->edificios_x = geo->unidades_x + geo->columnas_unidades * geo->paso -
		(geo->paso - geo->ranura) + hud_u(geo, 14);
	if (construye)
		geo->edificios_x = geo->unidades_x;
	/* pasar de pagina: a la derecha del titulo de las casillas */
	if (geo->paginas > 1) {
		int columnas = construye ? geo->columnas_edificios : geo->columnas_unidades;

		geo->boton_pagina.w = hud_ancho_texto("Tab", hud_menor(geo), 1) +
			hud_ancho_texto("9/9", hud_menor(geo), 1) + 3 * hud_u(geo, 6);
		geo->boton_pagina.h = hud_u(geo, 17);
		geo->boton_pagina.x = geo->unidades_x + columnas * geo->paso -
			(geo->paso - geo->ranura) - geo->boton_pagina.w;
		geo->boton_pagina.y = geo->tarjeta.y + hud_u(geo, 4);
	}

	/* y a su izquierda, pasar al siguiente edificio del mismo tipo */
	if (geo->n_unidades) {
		const ee_sk_match *p = &g->skirmish;
		int sel[EE_SK_MAX_ENTITIES], cual = hud_edificio(g);

		if (hud_elegidos(g, sel) == 1 &&
			hud_cuantos_edificios(p, p->entities[cual].type_id, -1, NULL) > 1) {
			hud_zona *z = &geo->boton_siguiente;

			z->w = hud_ancho_texto("99/99 >", hud_menor(geo), 1) + 2 * hud_u(geo, 6);
			z->h = hud_u(geo, 17);
			z->x = (geo->boton_pagina.w ? geo->boton_pagina.x - hud_u(geo, 4) :
				geo->unidades_x + geo->columnas_unidades * geo->paso -
				(geo->paso - geo->ranura)) - z->w;
			z->y = geo->tarjeta.y + hud_u(geo, 4);
		}
	}

	/* arriba de la ficha, en el mismo panel: las ordenes de marcha de las unidades o el punto de
	 * reunion de los edificios que entrenan */
	{
		const ee_sk_match *p = &g->skirmish;
		int unidades = 0, edificios = 0;
		hud_zona franja = geo->seleccion;
		size_t i;

		for (i = 0; i < p->n_entities; i++) {
			const ee_sk_entity *e = &p->entities[i];

			if (!e->selected || !e->alive || e->team != mi_equipo)
				continue;
			unidades += !e->building;
			if (e->building && (ee_sk_trains_any(p, e->type_id) || ee_sk_is_shelter(e))) {
				edificios++;
				geo->con_reunion |= e->reunion || e->aire_reunion;
			}
		}
		geo->ficha = geo->seleccion;
		if (unidades || edificios) {
			franja.h = hud_u(geo, 26);
			franja.y -= franja.h;
			geo->ficha.y = franja.y;
			geo->ficha.h += franja.h;
		}
		if (unidades) {
			geo->tropa = franja;
		} else if (edificios) {
			int margen = hud_u(geo, 5), hueco = hud_u(geo, 3);
			hud_zona *z = &geo->boton_reunion;

			z->x = franja.x + margen;
			z->y = franja.y + margen;
			z->w = (franja.w - 2 * margen - hueco) * 2 / 3;
			z->h = franja.h - margen;
			geo->boton_sin_reunion = *z;
			geo->boton_sin_reunion.x += z->w + hueco;
			geo->boton_sin_reunion.w = franja.w - 2 * margen - hueco - z->w;
		}
	}

	/* los aviones de la base elegida, uno a uno, sobre su ficha */
	{
		const ee_sk_match *p = &g->skirmish;
		int sel[EE_SK_MAX_ENTITIES], ultimo = -1;
		size_t i;

		if (hud_elegidos(g, sel) == 1 && ee_sk_is_air_base(p, sel[0]))
			for (i = 0; i < p->n_entities; i++)
				if (p->entities[i].alive && p->entities[i].aire == EE_AIR_PLANE &&
					p->entities[i].base == sel[0]) {
					ultimo = hud_max(ultimo, p->entities[i].puesto);
					geo->hangar_dentro += !(p->entities[i].altura > 0.0f);
				}
		if (ultimo >= 0) {
			geo->hangar_base = sel[0];
			hud_zona_boton_panel(geo, 0, 62, &geo->boton_hangar);
		}
		if (ultimo >= 0 && (g->paneles & PANEL_HANGAR)) {
			geo->hangar.x = geo->seleccion.x;
			geo->hangar.w = geo->ficha.w;
			geo->hangar.h = hud_u(geo, 9 + 35 * (ultimo / HUD_HANGAR_FILA + 1));
			geo->hangar.y = geo->ficha.y - geo->hangar.h - hud_u(geo, 5);
		}
	}

	/* las armas del portaaviones, encima */
	{
		int sel[EE_SK_MAX_ENTITIES];

		if (g->skirmish.reglas_extra && hud_elegidos(g, sel) == 1 &&
			ee_sk_can_arm(&g->skirmish, sel[0])) {
			geo->armas_barco = sel[0];
			hud_zona_boton_panel(geo, geo->boton_hangar.w ? 65 : 0, 42, &geo->boton_armas);
		}
		if (geo->boton_armas.w && (g->paneles & PANEL_ARMAS)) {
			geo->armas_hueco = g->arma_hueco && g->arma_barco == sel[0] + 1 &&
				!g->skirmish.entities[sel[0]].arma[g->arma_hueco - 1] ? g->arma_hueco - 1 : -1;
			geo->armas.x = geo->seleccion.x;
			geo->armas.w = geo->ficha.w;
			geo->armas.h = hud_u(geo, geo->armas_hueco >= 0 ? 73 : 34);
			geo->armas.y = (geo->hangar.w ? geo->hangar.y : geo->ficha.y) - geo->armas.h -
				hud_u(geo, 5);
		}
	}

	/* avisos: una franja bajo la barra de arriba */
	geo->avisos.w = hud_min(hud_u(geo, 560), w - 2 * m);
	geo->avisos.h = hud_u(geo, 26);
	geo->avisos.x = (w - geo->avisos.w) / 2;
	geo->avisos.y = geo->recursos.y + geo->recursos.h + hud_u(geo, 6);

	/* investigacion: centrada bajo los avisos y sobre los paneles de abajo. Siempre con el
	 * mismo alto, para que nada cambie de sitio al pasar de pagina o de pestana */
	geo->fila_investigacion = hud_u(geo, 30);
	geo->cabecera_investigacion = hud_u(geo, 60);
	geo->investigacion.w = hud_u(geo, 540);
	geo->investigacion.h = geo->cabecera_investigacion +
		EE_HUD_INV_FILAS * geo->fila_investigacion + hud_u(geo, 23);
	geo->investigacion.x = (w - geo->investigacion.w) / 2;
	geo->investigacion.y = geo->avisos.y + geo->avisos.h + hud_u(geo, 6);
	geo->cerrar.w = geo->cerrar.h = hud_u(geo, 22);
	geo->cerrar.x = geo->investigacion.x + geo->investigacion.w - geo->cerrar.w - hud_u(geo, 6);
	geo->cerrar.y = geo->investigacion.y + hud_u(geo, 6);
	return 1;
}

int hud_dentro(const hud_zona *z, int x, int y)
{
	return x >= z->x && y >= z->y && x < z->x + z->w && y < z->y + z->h;
}

/* 1 si es una de las casillas que se ven para elegir edificio. */
static int hud_es_elige(const hud_geo *geo, int casilla)
{
	return casilla <= EE_PLAY_CASILLA_ELIGE && casilla > EE_PLAY_CASILLA_ELIGE - geo->n_elige;
}

/* Sitio de una casilla: indice de unidad, EE_PLAY_CASILLA_EPOCA,
 * EE_PLAY_CASILLA_EDIFICIO menos el indice, EE_PLAY_CASILLA_ELIGE menos el suyo,
 * EE_PLAY_CASILLA_INVESTIGA, _SIGUIENTE o _PAGINA. Los edificios se numeran seguidos en todas las paginas. */
int hud_zona_casilla(const hud_geo *geo, int casilla, hud_zona *z)
{
	int k, x;

	if (casilla == EE_PLAY_CASILLA_INVESTIGA) {
		*z = geo->boton_investiga;
		return z->w > 0;
	}
	if (casilla == EE_PLAY_CASILLA_PAGINA) {
		*z = geo->boton_pagina;
		return z->w > 0;
	}
	if (casilla == EE_PLAY_CASILLA_SIGUIENTE) {
		*z = geo->boton_siguiente;
		return z->w > 0;
	}
	for (k = 0; k < geo->n_ordenes && geo->orden[k] != casilla; k++)
		;
	if (k < geo->n_ordenes || (casilla >= 0 && casilla < geo->n_unidades) ||
		hud_es_elige(geo, casilla)) {
		if (casilla >= 0)
			k = casilla;
		else if (hud_es_elige(geo, casilla))
			k = EE_PLAY_CASILLA_ELIGE - casilla;
		x = geo->unidades_x + (k % geo->columnas_unidades) * geo->paso;
		k /= geo->columnas_unidades;
	} else {
		/* la de epoca, siempre en la ultima columna */
		k = casilla == EE_PLAY_CASILLA_EPOCA ? 2 * geo->columnas_edificios - 1 :
			EE_PLAY_CASILLA_EDIFICIO - casilla - geo->primer_edificio;
		if (casilla != EE_PLAY_CASILLA_EPOCA && (casilla > EE_PLAY_CASILLA_EDIFICIO ||
			k < 0 || k >= geo->n_edificios))
			return 0;
		if (geo->columnas_unidades)
			k = 0;
		x = geo->edificios_x + (k % geo->columnas_edificios) * geo->paso;
		k /= geo->columnas_edificios;
	}
	z->x = x;
	z->y = geo->ranuras_y + k * geo->paso;
	z->w = z->h = geo->ranura;
	return 1;
}

/* Casilla bajo el punto (mx, my), o -1 si no hay ninguna. */
int hud_casilla_orden(const play_game *g, int mx, int my, int w, int h)
{
	hud_geo geo;
	hud_zona z;
	int i;

	if (!hud_geometria(g, w, h, &geo))
		return -1;
	for (i = 0; i < geo.n_unidades; i++)
		if (hud_zona_casilla(&geo, i, &z) && hud_dentro(&z, mx, my))
			return i;
	for (i = 0; i < geo.n_elige; i++)
		if (hud_zona_casilla(&geo, EE_PLAY_CASILLA_ELIGE - i, &z) && hud_dentro(&z, mx, my))
			return EE_PLAY_CASILLA_ELIGE - i;
	for (i = 0; i < geo.n_ordenes; i++)
		if (hud_zona_casilla(&geo, geo.orden[i], &z) && hud_dentro(&z, mx, my))
			return geo.orden[i];
	for (i = geo.primer_edificio; i < geo.primer_edificio + geo.n_edificios; i++)
		if (hud_zona_casilla(&geo, EE_PLAY_CASILLA_EDIFICIO - i, &z) &&
			hud_dentro(&z, mx, my))
			return EE_PLAY_CASILLA_EDIFICIO - i;
	if (hud_zona_casilla(&geo, EE_PLAY_CASILLA_EPOCA, &z) && hud_dentro(&z, mx, my))
		return EE_PLAY_CASILLA_EPOCA;
	if (hud_dentro(&geo.boton_investiga, mx, my))
		return EE_PLAY_CASILLA_INVESTIGA;
	if (hud_dentro(&geo.boton_pagina, mx, my))
		return EE_PLAY_CASILLA_PAGINA;
	if (hud_dentro(&geo.boton_siguiente, mx, my))
		return EE_PLAY_CASILLA_SIGUIENTE;
	return -1;
}

/* 1 si el punto cae sobre un panel: esos clics no llegan al mundo. */
int hud_bloquea_raton(const play_game *g, int mx, int my, int w, int h)
{
	hud_geo geo;
	int cual;

	if (!hud_geometria(g, w, h, &geo))
		return 0;
	if (ejercito_pieza(g, mx, my, w, h, &cual) != EJ_NADA)
		return 1;
	return hud_dentro(&geo.recursos, mx, my) || hud_dentro(&geo.epoca, mx, my) ||
		hud_dentro(&geo.ficha, mx, my) || hud_dentro(&geo.tarjeta, mx, my) ||
		hud_dentro(&geo.minimapa, mx, my) || hud_dentro(&geo.armas, mx, my) ||
		hud_dentro(&geo.hangar, mx, my) ||
		(g->modo_investigacion && hud_dentro(&geo.investigacion, mx, my));
}

/* Punto del mapa, en celdas, que corresponde a un pixel del minimapa. Devuelve
 * 1 si el pixel cae en el; fuera, da el punto del borde mas cercano (sirve
 * para seguir arrastrando). */
int hud_punto_minimapa(const play_game *g, int mx, int my, int w, int h, float *x, float *y)
{
	hud_geo geo;
	int dentro, px, py;

	*x = g->center_x;
	*y = g->center_y;
	if (!hud_geometria(g, w, h, &geo) || geo.mapa.w < 2 || geo.mapa.h < 2)
		return 0;
	dentro = hud_dentro(&geo.mapa, mx, my);
	px = hud_limita(mx - geo.mapa.x, 0, geo.mapa.w - 1);
	py = hud_limita(my - geo.mapa.y, 0, geo.mapa.h - 1);
	*x = ((float)px + 0.5f) * (float)g->terrain.width / (float)geo.mapa.w;
	*y = ((float)(geo.mapa.h - 1 - py) + 0.5f) * (float)g->terrain.height /
		(float)geo.mapa.h;
	return dentro;
}

/* -------------------------------------------------------------- minimapa */

#define HUD_AGUA_ORILLA 0x4a8c9eu
#define HUD_AGUA_HONDA 0x1c456cu
#define HUD_VACIO 0x0d1020u

/* Color del minimapa de un tipo de terreno, segun los nombres de dbterrain.dat.
 * Apagados, para que las unidades y los recursos se distingan encima. */
static uint32_t hud_color_tipo(unsigned id)
{
	switch (id) {
	/* nieve y hielo */
	case 20: return 0xa3b6bau;
	case 27: case 67: return 0xb9c2c4u;
	case 68: return 0x93957fu;
	case 69: return 0x91897bu;
	case 74: case 75: return 0x7e8a8fu;
	/* arena y playa */
	case 15: case 19: return 0xa0906fu;
	case 31: return 0xa8996fu;
	case 39: case 52: return 0x8f7450u;
	case 57: case 66: return 0x8d7a5cu;
	/* roca, barro y suelo hecho por el hombre */
	case 18: case 30: case 65: return 0x7a7a78u;
	case 50: case 51: return 0x8c6c48u;
	case 53: case 54: case 70: case 72: return 0x7d7668u;
	case 32: case 38: case 73: case 77: case 78: return 0x725a50u;
	case 22: case 58: return 0x675a48u;
	case 24: case 34: return 0x36383bu;
	case 33: return 0x6c6d6eu;
	case 71: return 0x6c6844u;
	/* hierba seca, hojas y pantano */
	case 16: case 56: return 0x7a724au;
	case 17: case 64: return 0x667a45u;
	case 21: return 0x5c6a35u;
	case 25: case 42: return 0x6a5538u;
	case 23: case 35: return 0x465c4bu;
	case 26: return 0x8f8672u; /* fondo del agua: solo asoma en la orilla */
	case 46: return HUD_AGUA_ORILLA;
	case 36: return 0xc8c8c8u;
	/* Marte y el espacio */
	case EE_PLAY_TIPO_ESPACIO: return HUD_VACIO;
	case 80: case 81: return 0x9ea0a0u;
	case 82: case 87: return 0x7c4632u;
	case 83: return 0x94754au;
	case 84: case 88: case 89: return 0x633c2eu;
	case 85: case 90: return 0x85604du;
	case 86: case 91: return 0x7e4a38u;
	case 92: return 0x45565cu;
	default: return 0x5a7048u; /* pradera */
	}
}

static uint32_t hud_aclara(uint32_t c, int luz)
{
	int r = hud_limita((int)((c >> 16) & 255u) + luz, 0, 255);
	int g = hud_limita((int)((c >> 8) & 255u) + luz, 0, 255);
	int b = hud_limita((int)(c & 255u) + luz, 0, 255);

	return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

/* Recta de un pixel que solo pinta dentro de `z`. */
static void hud_linea_en(ee_framebuffer *fb, const hud_zona *z, int x0, int y0, int x1, int y1,
		uint32_t color, int alfa)
{
	int pasos = hud_max(hud_max(x1 - x0, x0 - x1), hud_max(y1 - y0, y0 - y1)), i;

	for (i = 0; i <= pasos; i++) {
		int x = pasos ? x0 + (int)((int64_t)(x1 - x0) * i / pasos) : x0;
		int y = pasos ? y0 + (int)((int64_t)(y1 - y0) * i / pasos) : y0;

		if (hud_dentro(z, x, y))
			hud_mezcla(fb, x, y, color, alfa);
	}
}

static void hud_punto_mapa(ee_framebuffer *fb, const hud_zona *z, int x, int y, int lado,
		uint32_t color)
{
	int i, j;

	for (j = 0; j < lado; j++)
		for (i = 0; i < lado; i++)
			if (hud_dentro(z, x - lado / 2 + i, y - lado / 2 + j))
				hud_mezcla(fb, x - lado / 2 + i, y - lado / 2 + j, color, 255);
}

/* `a` hacia `b`, de 0 a 256. */
static uint32_t hud_entre(uint32_t a, uint32_t b, int parte)
{
	uint32_t color = 0;
	int k;

	for (k = 0; k < 24; k += 8) {
		int va = (int)(a >> k & 255u), vb = (int)(b >> k & 255u);

		color |= (uint32_t)(va + (vb - va) * parte / 256) << k;
	}
	return color;
}

/* Terreno del minimapa: el color de su tipo o, si esta cargada, el medio de su textura;
 * mas claro cuanto mas alto, y el agua por su fondo. */
void hud_terreno(ee_framebuffer *fb, const hud_zona *z, const ee_scn_terrain *t,
		const ee_suelo *suelo, float min_z, float max_z)
{
	float desnivel = max_z - (min_z < 0.0f ? 0.0f : min_z);
	int i, j;

	for (j = 0; j < z->h; j++)
		for (i = 0; i < z->w; i++) {
			size_t cx = (size_t)i * t->width / (size_t)z->w;
			size_t cy = (size_t)(z->h - 1 - j) * t->height / (size_t)z->h;
			unsigned tipo = t->types ? ee_scn_type_id(ee_scn_cell_type(t, cy * t->width + cx)) : 0;
			float alto = ee_scn_height_at(t, (float)cx + 0.5f, (float)cy + 0.5f);
			uint32_t color = hud_color_tipo(tipo);

			if (suelo && tipo != EE_PLAY_TIPO_ESPACIO) {
				const ee_suelo_capa *c = &suelo->capas[suelo->capa[(2 * cy + 1) *
					suelo->paso + 2 * cx + 1]];

				if (c->n_niveles) /* a tres cuartos, como la tabla */
					color = (uint32_t)(c->media[0] * 3 / 4) << 16 |
						(uint32_t)(c->media[1] * 3 / 4) << 8 | (uint32_t)(c->media[2] * 3 / 4);
			}
			if (alto < 0.0f)
				color = hud_entre(HUD_AGUA_ORILLA, HUD_AGUA_HONDA,
					hud_limita((int)(alto * -170.0f), 0, 256));
			else if (desnivel > 0.0f && tipo != EE_PLAY_TIPO_ESPACIO)
				color = hud_aclara(color, (int)(alto / desnivel * 40.0f) - 12);
			hud_mezcla(fb, z->x + i, z->y + j, color, 255);
		}
}

#define MUCHAS_FUENTES 60000u
/* Lo que no cambia de un fotograma a otro en el minimapa, ya pintado: terreno y fuentes. */
static struct {
	ee_framebuffer fb; /* sin profundidad */
	int listo;
	const ee_scn_terrain *terreno;
	const ee_suelo *suelo;
	uint32_t clave; /* de las fuentes que se ven */
	int espera;     /* fotogramas desde que se miro */
} fondo_mapa;

void hud_olvida_minimapa(void)
{
	free(fondo_mapa.fb.color);
	memset(&fondo_mapa, 0, sizeof fondo_mapa);
}

/* Las granjas no: se ven como los demas edificios de su equipo. */
static int fuente_en_mapa(const ee_sk_source *s)
{
	return s->remaining > 0.0f && s->resource_type <= EE_RESOURCE_IRON && s->dueno < 0;
}

static void prepara_fondo_mapa(const play_game *g, const hud_zona *z)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_scn_terrain *t = &g->terrain;
	const ee_suelo *suelo = g->suelo.listo ? &g->suelo.mapa : NULL;
	hud_zona todo;
	float ex = (float)z->w / (float)t->width, ey = (float)z->h / (float)t->height;
	uint32_t clave = 2166136261u;
	size_t i;

	/* con muchisimos arboles no se mira en cada fotograma si alguno se ha acabado */
	if (fondo_mapa.listo && m->n_sources > MUCHAS_FUENTES && ++fondo_mapa.espera < 64 &&
		fondo_mapa.fb.width == z->w && fondo_mapa.fb.height == z->h &&
		fondo_mapa.terreno == t && fondo_mapa.suelo == suelo)
		return;
	fondo_mapa.espera = 0;
	for (i = 0; i < m->n_sources; i++)
		if (fuente_en_mapa(&m->sources[i]))
			clave = (clave ^ (uint32_t)i) * 16777619u;
	if (fondo_mapa.listo && fondo_mapa.fb.width == z->w && fondo_mapa.fb.height == z->h &&
		fondo_mapa.terreno == t && fondo_mapa.suelo == suelo && fondo_mapa.clave == clave)
		return;
	fondo_mapa.fb.color = (unsigned char *)ee_realloc(fondo_mapa.fb.color,
		(size_t)z->w * (size_t)z->h * 4);
	fondo_mapa.fb.width = z->w;
	fondo_mapa.fb.height = z->h;
	fondo_mapa.terreno = t;
	fondo_mapa.suelo = suelo;
	fondo_mapa.clave = clave;
	fondo_mapa.listo = 1;
	todo = *z;
	todo.x = todo.y = 0;
	hud_terreno(&fondo_mapa.fb, &todo, t, suelo, g->terrain_min_z, g->terrain_max_z);
	for (i = 0; i < m->n_sources; i++) {
		const ee_sk_source *s = &m->sources[i];

		/* los arboles son la mancha oscura del bosque; lo demas, su color */
		if (fuente_en_mapa(s))
			hud_punto_mapa(&fondo_mapa.fb, &todo, (int)(s->x * ex),
				z->h - 1 - (int)(s->y * ey), s->resource_type == EE_RESOURCE_WOOD ? 1 : 2,
				s->resource_type == EE_RESOURCE_WOOD ? 0x2f4a33u :
					hud_color_recurso[s->resource_type]);
	}
}

/* Una marca que parpadea alrededor de un punto del minimapa. */
static void hud_marca_mapa(ee_framebuffer *fb, const hud_geo *geo, float x, float y, int lado,
		uint32_t color)
{
	const hud_zona *z = &geo->mapa;
	int px = hud_limita(z->x + (int)x - lado / 2, z->x, z->x + z->w - lado);
	int py = hud_limita(z->y + z->h - 1 - (int)y - lado / 2, z->y, z->y + z->h - lado);

	hud_contorno(fb, px - 1, py - 1, lado + 2, lado + 2, 2, 1, HUD_FONDO, 255);
	hud_contorno(fb, px, py, lado, lado, 2, hud_max(hud_u(geo, 2), 2), color, 255);
}

/* Las maravillas, de todos y tambien bajo la niebla: una estrella del color de su dueno, que en
 * obras se enciende y se apaga. */
static void hud_maravillas_mapa(const play_game *g, ee_framebuffer *fb, const hud_geo *geo, float ex,
		float ey)
{
	const ee_sk_match *m = &g->skirmish;
	const hud_zona *z = &geo->mapa;
	int tam = hud_u(geo, 14), borde = hud_max(hud_u(geo, 2), 2);
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		int x, y;

		if (!e->alive || !e->building || !ee_sk_wonder_kind(m, e->type_id))
			continue;
		x = hud_limita(z->x + (int)(e->x * ex) - tam / 2, z->x, z->x + z->w - tam);
		y = hud_limita(z->y + z->h - 1 - (int)(e->y * ey) - tam / 2, z->y, z->y + z->h - tam);
		hud_icono(fb, x - borde, y - borde, tam + 2 * borde, ICONO_ESTRELLA, HUD_FONDO);
		hud_icono(fb, x, y, tam, ICONO_ESTRELLA, e->under_construction && g->reloj_ms / 500 % 2 ?
			HUD_TENUE : e->selected ? HUD_ACENTO : color_de_equipo(g, e->team));
	}
}

/* Terreno por tipo y altura, fuentes, entidades y lo que abarca la camara. */
static void hud_minimapa(const play_game *g, ee_framebuffer *fb, const hud_geo *geo)
{
	const ee_scn_terrain *t = &g->terrain;
	const ee_sk_match *m = &g->skirmish;
	const hud_zona *z = &geo->mapa;
	float ex, ey, bx, by;
	int i, pasada;

	hud_panel(fb, &geo->minimapa, hud_u(geo, 8));
	if (z->w < 2 || z->h < 2 || !t->width || !t->height)
		return;
	ex = (float)z->w / (float)t->width;
	ey = (float)z->h / (float)t->height;
	prepara_fondo_mapa(g, z);
	for (i = 0; i < z->h; i++) {
		int x0 = hud_max(z->x, 0), x1 = hud_min(z->x + z->w, fb->width);

		if (z->y + i >= 0 && z->y + i < fb->height && x0 < x1)
			memcpy(fb->color + ((size_t)(z->y + i) * (size_t)fb->width + (size_t)x0) * 4,
				fondo_mapa.fb.color + ((size_t)i * (size_t)z->w + (size_t)(x0 - z->x)) * 4,
				(size_t)(x1 - x0) * 4);
	}
	niebla_minimapa(g, fb, z);
	/* edificios, unidades y, encima de todo, lo seleccionado */
	for (pasada = 0; pasada < 3; pasada++)
		for (i = 0; i < (int)m->n_entities; i++) {
			const ee_sk_entity *e = &m->entities[i];

			if (!e->alive || ee_sk_hidden(m, e) || e->team == ee_sk_mundo(m) ||
				(e->selected ? 2 : (e->building ? 0 : 1)) != pasada)
				continue;
			hud_punto_mapa(fb, z, z->x + (int)(e->x * ex),
				z->y + z->h - 1 - (int)(e->y * ey), hud_u(geo, e->building ? 3 : 2),
				e->selected ? HUD_ACENTO : color_de_equipo(g, e->team));
		}
	hud_maravillas_mapa(g, fb, geo, ex, ey);
	/* las bengalas del guion de una mision */
	for (i = 0; campana_bengala(g, i, &bx, &by); i++)
		if (g->reloj_ms / 250 % 2 == 0)
			hud_marca_mapa(fb, geo, bx * ex, by * ey, hud_u(geo, 11), HUD_ACENTO);
	/* el ultimo golpe recibido parpadea */
	if (g->ataque_ms > 0 && (g->ataque_ms / 250) % 2 == 0)
		hud_marca_mapa(fb, geo, m->golpe_x[mi_equipo] * ex, m->golpe_y[mi_equipo] * ey,
			hud_u(geo, 9), 0xff5040u);
	/* y la maravilla de la que se acaba de avisar */
	if (g->maravilla_ms > 0 && (g->maravilla_ms / 250) % 2 == 0)
		hud_marca_mapa(fb, geo, g->maravilla_x * ex, g->maravilla_y * ey, hud_u(geo, 20), HUD_ACENTO);
	/* lo que ve la camara: las cuatro esquinas de la ventana sobre el suelo */
	{
		float px, py;
		int sx[4], sy[4], ok = 1;

		for (i = 0; i < 4; i++) {
			if (punto_en_plano(g, i == 1 || i == 2 ? fb->width : 0, i >= 2 ? fb->height : 0,
				fb->width, fb->height, &px, &py) != 0) {
				ok = 0;
				break;
			}
			sx[i] = z->x + (int)hud_limita((int)(px * ex), -20000, 20000);
			sy[i] = z->y + z->h - 1 - (int)hud_limita((int)(py * ey), -20000, 20000);
		}
		for (i = 0; ok && i < 4; i++)
			hud_linea_en(fb, z, sx[i], sy[i], sx[(i + 1) % 4], sy[(i + 1) % 4],
				0xffffffu, 220);
	}
}

/* ------------------------------------------------------- barra de arriba */

/* Milesimas hechas del avance de epoca. */
static int hud_avance_epoca(const ee_sk_match *m)
{
	const ee_avance *a = &m->avance[mi_equipo];

	return a->total > 0.0f ? hud_milesimas(a->total - a->falta, a->total) : 1000;
}

static void hud_barra_superior(const play_game *g, ee_framebuffer *fb, const hud_geo *geo)
{
	const ee_sk_match *m = &g->skirmish;
	const hud_zona *z = &geo->recursos;
	int alto = hud_cuerpo(geo), icono = hud_u(geo, 16), i;
	int ty = z->y + (z->h - alto) / 2, iy = z->y + (z->h - icono) / 2;
	int poblacion = ee_sk_population(m, mi_equipo), tope = ee_sk_pop_cap(m, mi_equipo);
	char linea[64];

	hud_panel(fb, z, hud_u(geo, 8));
	for (i = 0; i < 5; i++) {
		int x = z->x + hud_u(geo, 8 + 60 * i);

		hud_icono_recurso(fb, x, iy, icono, EE_RESOURCE_FOOD + i);
		texto_reserva(m->stock[mi_equipo][EE_RESOURCE_FOOD + i], linea, sizeof linea);
		hud_texto(fb, x + icono + hud_u(geo, 5), ty, alto, 1, HUD_TEXTO, linea);
	}
	{
		int x = z->x + hud_u(geo, 8 + 60 * 5);

		hud_rect(fb, x - hud_u(geo, 5), z->y + hud_u(geo, 7), 1, z->h - 2 * hud_u(geo, 7),
			HUD_BORDE, 36);
		hud_icono(fb, x, iy, icono, ICONO_PERSONA, HUD_SUAVE);
		snprintf(linea, sizeof linea, "%d/%d", poblacion, tope);
		/* sin sitio para nadie mas, la poblacion se marca */
		hud_texto(fb, x + icono + hud_u(geo, 4), ty, alto, 1,
			poblacion >= tope ? HUD_ROJO : HUD_TEXTO, linea);
	}

	z = &geo->epoca;
	hud_panel(fb, z, hud_u(geo, 8));
	snprintf(linea, sizeof linea, "%02d:%02d", (int)(m->time / 60.0f), (int)m->time % 60);
	hud_texto_derecha(fb, z->x + z->w - hud_u(geo, 10), ty, alto, 0, HUD_SUAVE, linea);
	i = geo->boton_investiga.x + geo->boton_investiga.w + hud_u(geo, 8);
	hud_texto_corto(fb, i, ty, alto, 1, HUD_ACENTO,
		hud_etiqueta(ee_economy_epoch_name(m->epoch[mi_equipo])),
		z->x + z->w - hud_u(geo, 16) - hud_ancho_texto(linea, alto, 0) - i);
	if (m->avance[mi_equipo].en_curso)
		hud_barra(fb, i, z->y + z->h - hud_u(geo, 6), z->x + z->w - hud_u(geo, 10) - i,
			hud_max(hud_u(geo, 3), 2), hud_avance_epoca(m), 1000, HUD_ACENTO);
}

/* ---------------------------------------------------- panel de seleccion */

/* Lo que los poderes de civilizacion dejan en una entidad. 1 si hay algo que decir. */
static int texto_poder(const ee_sk_match *m, const ee_sk_entity *e, char *buf, size_t n)
{
	float tope = e->building ? fmaxf(ee_sk_power_max(m, e->type_id),
		ee_sk_civ_power_max(m, e->team, e->type_id)) : 0.0f;

	if (e->state == EE_SK_SABOTAGE)
		snprintf(buf, n, "Va a sabotear un edificio");
	else if (ee_sk_disabled(e))
		snprintf(buf, n, "Parado: %d s", (int)ceilf(e->apagado));
	else if (e->tapa > 0.0f)
		snprintf(buf, n, "Oculta la zona: %d s", (int)ceilf(e->tapa));
	else if (e->fuego > 0.0f)
		snprintf(buf, n, "En llamas");
	else if (e->type_id == EE_SK_BASE_MISILES_ID && !e->under_construction)
		snprintf(buf, n, e->misiles ? "Misiles: %d de %d (L)" : "Misiles: %d de %d",
			e->misiles, EE_SK_ICBM_MAX);
	else if (e->fanatico > 0.0f && e->state != EE_SK_IDLE)
		snprintf(buf, n, "Fan\xe1tico: %d s", (int)ceilf(e->fanatico));
	else if (e->building && e->state == EE_SK_CONVERT && texto_religioso(m, e, buf, n))
		return 1;
	else if (tope > 0.0f && !e->under_construction)
		snprintf(buf, n, "Poder %d de %d", (int)e->poder, (int)tope);
	else
		return 0;
	return 1;
}

static void texto_accion(const ee_sk_match *m, const ee_sk_entity *e, char *buf, size_t n)
{
	if (texto_poder(m, e, buf, n))
		return;
	if (texto_barco(m, e, buf, n) || texto_religioso(m, e, buf, n))
		return;
	if ((e->state == EE_SK_IDLE || e->state == EE_SK_ATTACK) && ee_sk_is_launcher(m, e, NULL)) {
		if (e->recarga > 0.0f)
			snprintf(buf, n, "Siguiente misil: %d s", (int)ceilf(e->recarga));
		else
			snprintf(buf, n, "Misil listo (L)");
		return;
	}
	switch (e->state) {
	case EE_SK_POPULATE:
		snprintf(buf, n, "Va a poblar un edificio");
		return;
	case EE_SK_LAND:
		snprintf(buf, n, e->base >= 0 && ee_sk_is_carrier(&m->entities[e->base]) ?
			"Volviendo al portaaviones" : "Volviendo al aeropuerto");
		return;
	case EE_SK_IDLE:
		snprintf(buf, n, e->cura > 0.0f && e->hp < e->max_hp ? "Cur\xe1ndose" : "Sin \xf3rdenes");
		return;
	case EE_SK_MOVE:
		snprintf(buf, n, e->modo == EE_SK_MODO_CURA ? "Va hacia un herido" :
			e->modo == EE_SK_MODO_PATRULLA ? "Patrullando" :
			e->modo == EE_SK_MODO_EXPLORA ? "Explorando" :
			e->modo == EE_SK_MODO_ESCOLTA ? "De escolta" :
			e->modo == EE_SK_MODO_ATACA ? "Avanza atacando" : "En marcha");
		return;
	case EE_SK_GATHER:
		if (ee_sk_is_ship(m, e)) {
			if (e->de_vuelta)
				snprintf(buf, n, ee_sk_deposit_near(m, e, e->carga_tipo, e->x, e->y) < 0 ?
					"Sin puerto: %d de comida" : "Lleva %d de comida al puerto",
					(int)(e->carga + 0.5f));
			else
				snprintf(buf, n, "Pescando (%d)", (int)e->carga);
			return;
		}
		if (e->de_vuelta && e->carga_tipo <= EE_RESOURCE_IRON)
			snprintf(buf, n, ee_sk_deposit_near(m, e, e->carga_tipo, e->x, e->y) < 0 ?
				"Sin dep\xf3sito: %d de %s" : "Lleva %d de %s al dep\xf3sito",
				(int)(e->carga + 0.5f), hud_recurso[e->carga_tipo]);
		else if (e->source >= 0 && (size_t)e->source < m->n_sources &&
			m->sources[e->source].resource_type <= EE_RESOURCE_IRON)
			snprintf(buf, n, "Recolectando %s (%d)",
				hud_recurso[m->sources[e->source].resource_type], (int)e->carga);
		else
			snprintf(buf, n, "Recolectando");
		return;
	case EE_SK_ATTACK:
		if (e->target >= 0 && (size_t)e->target < m->n_entities)
			snprintf(buf, n, "Atacando: %s",
				hud_nombre_objeto(m, m->entities[e->target].type_id));
		else
			snprintf(buf, n, "Atacando");
		return;
	case EE_SK_REPAIR:
		if (e->build_site >= 0 && (size_t)e->build_site < m->n_entities)
			snprintf(buf, n, "Reparando: %s",
				hud_nombre_objeto(m, m->entities[e->build_site].type_id));
		return;
	case EE_SK_BUILD:
		if (e->build_site >= 0 && (size_t)e->build_site < m->n_entities)
			snprintf(buf, n, "Construyendo: %s",
				hud_nombre_objeto(m, m->entities[e->build_site].type_id));
		else
			snprintf(buf, n, "Construyendo");
		return;
	default:
		snprintf(buf, n, "?");
	}
}

/* Donde empieza la cola en el panel, desde su borde: en una base aerea, bajo su hangar. */
#define HUD_COLA 60
#define HUD_COLA_BASE 72

/* Sitio del encargo `k` de una cola de `n` que empieza en `y`. 0 si no se ve: si no caben
 * todos, en el ultimo hueco va cuantos faltan. */
static int hud_zona_encargo(const hud_geo *geo, int y, int k, int n, hud_zona *z)
{
	int margen = hud_u(geo, 10), lado = hud_u(geo, 20), paso = hud_u(geo, 24);
	int caben = (geo->seleccion.w - 2 * margen - lado) / paso + 1;

	z->x = geo->seleccion.x + margen + k * paso;
	z->y = y + hud_u(geo, 23);
	z->w = z->h = lado;
	return k >= 0 && k < n && k < (n > caben ? caben - 1 : caben);
}

/* El edificio del que se ve la cola en el panel de seleccion: el unico seleccionado, si la
 * tiene; y donde empieza. -1 si no se ve ninguna. */
static int hud_cola_visible(const play_game *g, const hud_geo *geo, int *y)
{
	const ee_sk_match *m = &g->skirmish;
	int cual = -1;
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].team == mi_equipo && m->entities[i].selected) {
			if (cual >= 0)
				return -1;
			cual = (int)i;
		}
	if (cual < 0 || !ee_sk_queue_of(m, cual))
		return -1;
	*y = geo->seleccion.y + hud_u(geo, ee_sk_is_air_base(m, cual) ? HUD_COLA_BASE : HUD_COLA);
	return cual;
}

int hud_encargo(const play_game *g, int mx, int my, int w, int h, int *edificio)
{
	const ee_sk_cola *c;
	hud_geo geo;
	hud_zona z;
	int k, y;

	if (!hud_geometria(g, w, h, &geo) || !hud_dentro(&geo.seleccion, mx, my) ||
		(*edificio = hud_cola_visible(g, &geo, &y)) < 0)
		return -1;
	c = ee_sk_queue_of(&g->skirmish, *edificio);
	for (k = 0; hud_zona_encargo(&geo, y, k, c->n, &z); k++)
		if (hud_dentro(&z, mx, my))
			return k;
	return -1;
}

/* Cola de un edificio: lo que entrena, con su avance, y detras lo que espera. */
static void hud_cola(const play_game *g, ee_framebuffer *fb, const hud_geo *geo,
		const ee_sk_cola *c, int x, int y, int w)
{
	const ee_sk_match *m = &g->skirmish;
	float tiempo = ee_sk_team_time(m, mi_equipo, c->tipo[0]), falta = c->falta;
	int cuerpo = hud_menor(geo), i, fin;
	char linea[64];
	hud_zona z;

	if (falta < 0.0f)
		falta = 0.0f;
	snprintf(linea, sizeof linea, "%d s", (int)(falta + 0.999f));
	hud_texto_derecha(fb, x + w, y, cuerpo, 0, HUD_SUAVE, linea);
	fin = w - hud_ancho_texto(linea, cuerpo, 0) - hud_u(geo, 6);
	i = hud_texto(fb, x, y, cuerpo, 0, HUD_SUAVE, "Producci\xf3n: ");
	hud_texto_corto(fb, i, y, cuerpo, 1, HUD_TEXTO, hud_nombre_objeto(m, c->tipo[0]),
		fin - (i - x));
	hud_barra(fb, x, y + hud_u(geo, 13), w, hud_max(hud_u(geo, 5), 4),
		hud_milesimas(tiempo - falta, tiempo), 1000, HUD_ACENTO);
	for (i = 0; hud_zona_encargo(geo, y, i, c->n, &z); i++) {
		int radio = hud_u(geo, 4), borde = hud_u(geo, 3);

		hud_redondo(fb, z.x, z.y, z.w, z.h, radio, HUD_RELLENO, 255);
		if (!hud_miniatura(g, fb, c->tipo[i], z.x, z.y, z.w, z.h, radio, i > 0))
			hud_icono(fb, z.x + borde, z.y + borde, z.w - 2 * borde,
				hud_icono_objeto(c->tipo[i], 0), i ? HUD_SUAVE : HUD_ACENTO);
		if (g->raton_dentro && hud_dentro(&z, g->raton_x, g->raton_y))
			hud_contorno(fb, z.x, z.y, z.w, z.h, radio, 1, HUD_ACENTO, 255);
	}
	if (i < c->n) {
		snprintf(linea, sizeof linea, "+%d", c->n - i);
		hud_texto(fb, z.x + hud_u(geo, 2), z.y + (z.h - cuerpo) / 2, cuerpo, 1, HUD_SUAVE, linea);
	}
}

/* Lo que entrenan entre todos los edificios propios, o solo los seleccionados: cuantos
 * encargos, en cuantos edificios y cuanto falta para que acabe el ultimo. */
static int hud_resumen_colas(const ee_sk_match *m, int elegidos, int *edificios, float *falta)
{
	int n = 0;
	size_t i;

	*edificios = 0;
	*falta = 0.0f;
	for (i = 0; i < m->n_colas; i++) {
		const ee_sk_cola *c = &m->colas[i];
		float trabajo;

		if (c->equipo != mi_equipo || (elegidos && !m->entities[c->edificio].selected))
			continue;
		n += c->n;
		(*edificios)++;
		trabajo = ee_sk_queue_work(m, c->edificio);
		if (trabajo > *falta)
			*falta = trabajo;
	}
	return n;
}

static uint32_t hud_color_vida(float hp, float max_hp)
{
	int v = hud_milesimas(hp, max_hp);

	return v > 600 ? HUD_VERDE : (v > 300 ? HUD_ACENTO : HUD_ROJO);
}

const char *const hud_nombre_actitud[EE_SK_ACTITUDES + 1] = {
	"Agresivo", "Defiende", "Mantiene", "Varias"
};

int hud_actitud(const play_game *g)
{
	const ee_sk_match *m = &g->skirmish;
	int hay = -1;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->selected || e->team != mi_equipo || !ee_sk_has_stance(m, e))
			continue;
		if (hay >= 0 && hay != e->actitud)
			return EE_SK_ACTITUDES;
		hay = e->actitud;
	}
	return hay;
}

/* Arriba a la derecha del panel, del mismo ancho con todas. */
static int zona_actitud(const play_game *g, const hud_geo *geo, hud_zona *z)
{
	if (hud_actitud(g) < 0)
		return 0;
	z->w = hud_ancho_texto("O", hud_menor(geo), 1) + hud_ancho_texto("Mantiene", hud_menor(geo), 0) +
		3 * hud_u(geo, 6);
	z->h = hud_u(geo, 17);
	z->x = geo->seleccion.x + geo->seleccion.w - hud_u(geo, 10) - z->w;
	z->y = geo->seleccion.y + hud_u(geo, 8);
	return 1;
}

int hud_zona_actitud(const play_game *g, int w, int h, hud_zona *z)
{
	hud_geo geo;

	return hud_geometria(g, w, h, &geo) && zona_actitud(g, &geo, z);
}

static void hud_casilla_actitud(const play_game *g, ee_framebuffer *fb, const hud_geo *geo)
{
	int menor = hud_menor(geo), actitud = hud_actitud(g), x, y;
	hud_zona z;

	if (!zona_actitud(g, geo, &z))
		return;
	hud_redondo(fb, z.x, z.y, z.w, z.h, hud_u(geo, 5), HUD_RELLENO, 230);
	if (g->raton_dentro && hud_dentro(&z, g->raton_x, g->raton_y))
		hud_contorno(fb, z.x, z.y, z.w, z.h, hud_u(geo, 5), 1, HUD_ACENTO, 200);
	y = z.y + (z.h - menor) / 2;
	/* con ciudadanos elegidos, la O es la de un edificio */
	x = hud_texto(fb, z.x + hud_u(geo, 6), y, menor, 1, HUD_SUAVE, hud_construye(g) ? "" : "O") +
		hud_u(geo, 6);
	hud_texto(fb, x, y, menor, 0, actitud == EE_SK_AGRESIVO ? HUD_TEXTO : HUD_ACENTO,
		hud_nombre_actitud[actitud]);
}

static void hud_seleccion_varias(const play_game *g, ee_framebuffer *fb, const hud_geo *geo,
		int total)
{
	const ee_sk_match *m = &g->skirmish;
	const hud_zona *z = &geo->seleccion;
	uint32_t tipo[64];
	int cuenta[64], edificio[64], n = 0, k;
	int margen = hud_u(geo, 10), cuerpo = hud_menor(geo);
	int ancho = (z->w - 2 * margen - hud_u(geo, 4)) / 2, alto = hud_u(geo, 22);
	int trabajan, entrenan = 0;
	unsigned grupos = ~0u;
	float falta;
	size_t i;
	char linea[64];
	hud_zona boton;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive || e->team != mi_equipo || !e->selected)
			continue;
		grupos &= e->grupos;
		entrenan += ee_sk_produces(e) && ee_sk_trains_any(m, e->type_id);
		for (k = 0; k < n && tipo[k] != e->type_id; k++)
			;
		if (k == n) {
			if (n == 64)
				continue;
			tipo[n] = e->type_id;
			edificio[n] = e->building;
			cuenta[n++] = 0;
		}
		cuenta[k]++;
	}
	for (k = 0; k < 10 && !(grupos >> k & 1u); k++)
		;
	if (k < 10)
		snprintf(linea, sizeof linea, "Grupo %d: %d seleccionados", k, total);
	else
		snprintf(linea, sizeof linea, "%d seleccionados", total);
	hud_texto_corto(fb, z->x + margen, z->y + margen, hud_titulo(geo), 1, HUD_TEXTO, linea,
		z->w - 2 * margen - (zona_actitud(g, geo, &boton) ? boton.w + hud_u(geo, 4) : 0));
	hud_casilla_actitud(g, fb, geo);
	for (k = 0; k < n && k < 6; k++) {
		int x = z->x + margen + (k % 2) * (ancho + hud_u(geo, 4));
		int y = z->y + hud_u(geo, 31) + (k / 2) * hud_u(geo, 26);
		int ty = y + (alto - cuerpo) / 2, tx;

		hud_redondo(fb, x, y, ancho, alto, hud_u(geo, 5), HUD_RELLENO, 200);
		if (k == 5 && n > 6) {
			snprintf(linea, sizeof linea, "+%d tipos", n - 5);
			hud_texto(fb, x + hud_u(geo, 6), ty, cuerpo, 0, HUD_SUAVE, linea);
			break;
		}
		if (!hud_miniatura(g, fb, tipo[k], x + hud_u(geo, 2), y + (alto - hud_u(geo, 18)) / 2,
			hud_u(geo, 18), hud_u(geo, 18), hud_u(geo, 3), 0))
			hud_icono(fb, x + hud_u(geo, 4), y + (alto - hud_u(geo, 15)) / 2, hud_u(geo, 15),
			hud_icono_objeto(tipo[k], edificio[k]), HUD_PROPIO);
		snprintf(linea, sizeof linea, "%d", cuenta[k]);
		tx = hud_texto(fb, x + hud_u(geo, 23), ty, cuerpo, 1, HUD_TEXTO, linea) +
			hud_u(geo, 4);
		hud_texto_corto(fb, tx, ty, cuerpo, 0, HUD_SUAVE, hud_nombre_objeto(m, tipo[k]),
			x + ancho - hud_u(geo, 3) - tx);
	}
	k = hud_resumen_colas(m, 1, &trabajan, &falta);
	if (k && n <= 4) {
		int y = z->y + hud_u(geo, 38) + (n + 1) / 2 * hud_u(geo, 26);

		if (n <= 2) { /* con mas tipos solo queda una linea */
			snprintf(linea, sizeof linea, "Entrenando en %d de %d edificios", trabajan,
				entrenan);
			hud_texto_corto(fb, z->x + margen, y, cuerpo, 0, HUD_TEXTO, linea, z->w - 2 * margen);
			y += hud_u(geo, 16);
		}
		snprintf(linea, sizeof linea, "Encargos: %d, el \xfaltimo en %d s", k,
			(int)(falta + 0.999f));
		hud_texto_corto(fb, z->x + margen, y, cuerpo, 0, HUD_SUAVE, linea, z->w - 2 * margen);
	}
}

/* Ataque de la unidad, con el tipo de su golpe, o lo que cura. */
static void texto_armas(const ee_sk_match *m, int equipo, uint32_t id, const ee_sk_stats *stats,
		char *buf, size_t n)
{
	static const char *const golpe[EE_ARMOURS] = {
		"choque", "flecha", "punzante", "bala", "l\xe1ser"
	};
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, id) : NULL;
	int alcance = (int)(stats->alcance_juego * 10.0f + 0.5f);

	if (stats->golpe > 0.0f) {
		char zona[48];

		texto_zona(m, equipo, id, zona, sizeof zona);
		snprintf(buf, n, "Ataque %d%s%s%s   Alcance %d,%d%s%s", (int)stats->golpe,
			o && o->damage_type < EE_ARMOURS ? " (" : "",
			o && o->damage_type < EE_ARMOURS ? golpe[o->damage_type] : "",
			o && o->damage_type < EE_ARMOURS ? ")" : "", alcance / 10, alcance % 10,
			zona[0] ? "   " : "", zona);
	} else
		texto_cura(m, equipo, id, buf, n);
	if (!buf[0])
		snprintf(buf, n, "Sin armas");
}

/* ----------------------------------------------- estadisticas y mejoras */


/* Las casillas de las estadisticas de una unidad, que son tambien los botones de mejorarlas:
 * vida, ataque, alcance, velocidad y, en los aviones, combustible arriba, y las cinco
 * protecciones debajo. */
#define HUD_MEJORA_Y 67     /* la primera fila, desde el borde del panel */
#define HUD_MEJORA_ALTO 20
#define HUD_MEJORA_HUECO 3

static const struct {
	int stat, fila, x, ancho; /* en las medidas de 800x600 */
	int icono;
	uint32_t color;
	const char *nombre;
} hud_estadisticas[EE_MEJORA_CUANTAS] = {
	{ EE_MEJORA_VIDA, 0, 0, 78, ICONO_CORAZON, 0xf0705fu, "Vida" },
	{ EE_MEJORA_ATAQUE, 0, 81, 60, ICONO_ESPADA, 0xeef2f7u, "Ataque" },
	{ EE_MEJORA_ALCANCE, 0, 144, 53, ICONO_DIANA, 0xf5b84bu, "Alcance" },
	{ EE_MEJORA_VELOCIDAD, 0, 200, 50, ICONO_VELOCIDAD, 0x5fcf8eu, "Velocidad" },
	{ EE_MEJORA_ARMADURA, 1, 0, 47, ICONO_ESCUDO_CHOQUE, 0xc9a27au, "Protecci\xf3n: choque" },
	{ EE_MEJORA_ARMADURA + 1, 1, 50, 48, ICONO_ESCUDO_FLECHA, 0x8fc46au, "Protecci\xf3n: flecha" },
	{ EE_MEJORA_ARMADURA + 2, 1, 101, 48, ICONO_ESCUDO_PUNZANTE, 0x6db3e8u,
		"Protecci\xf3n: punzante" },
	{ EE_MEJORA_ARMADURA + 3, 1, 152, 48, ICONO_ESCUDO_BALA, 0xb9c1ccu, "Protecci\xf3n: bala" },
	{ EE_MEJORA_ARMADURA + 4, 1, 203, 47, ICONO_ESCUDO_LASER, 0xd58be8u,
		"Protecci\xf3n: l\xe1ser" },
	{ EE_MEJORA_COMBUSTIBLE, 0, 206, 44, ICONO_RELOJ, 0xf5dc6bu,
		"Combustible: segundos de vuelo" },
	{ EE_MEJORA_BLINDAJE, 0, 206, 44, ICONO_ESCUDO_CHOQUE, 0x9fc3e6u,
		"Blindaje: % de cada golpe que no le hace nada" }
};

/* En un avion, la primera fila deja sitio al combustible, y en un portaaviones, al blindaje:
 * {x, ancho}. */
static const int hud_fila_avion[4][2] = { { 0, 60 }, { 63, 49 }, { 115, 44 }, { 162, 41 } };

/* Medida horizontal dentro de la ficha: las casillas se dibujan sobre 250 de ancho y se estiran
 * hasta llenarla. */
static int hud_estira(const hud_geo *geo, int v)
{
	return v * hud_max(geo->seleccion.w - 2 * hud_u(geo, 10), hud_u(geo, 250)) / 250;
}

/* 0 si esa casilla no la tiene una unidad de ese tipo: el combustible es de los aviones, y el
 * blindaje, de los portaaviones. */
static int hud_zona_mejora(const hud_geo *geo, const ee_sk_match *m, uint32_t tipo, int k,
		hud_zona *z)
{
	int avion = ee_sk_plane_class(m, tipo) >= 0, blindado = ee_sk_plating(m, 0, tipo) > 0.0f;
	int cinco = avion || blindado, stat = hud_estadisticas[k].stat;
	int x = cinco && k < 4 ? hud_fila_avion[k][0] : hud_estadisticas[k].x;

	z->x = geo->seleccion.x + hud_u(geo, 10) + hud_estira(geo, x);
	z->y = geo->seleccion.y + hud_u(geo, HUD_MEJORA_Y + hud_estadisticas[k].fila *
		(HUD_MEJORA_ALTO + HUD_MEJORA_HUECO));
	z->w = hud_estira(geo, cinco && k < 4 ? hud_fila_avion[k][1] : hud_estadisticas[k].ancho);
	z->h = hud_u(geo, HUD_MEJORA_ALTO);
	return stat == EE_MEJORA_COMBUSTIBLE ? avion : stat != EE_MEJORA_BLINDAJE || blindado;
}

/* La unidad propia de la que se ven las casillas: la unica seleccionada; o -1. */
static int hud_quien_mejora(const play_game *g)
{
	const ee_sk_match *m = &g->skirmish;
	int cual = -1;
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].team == mi_equipo && m->entities[i].selected) {
			if (cual >= 0)
				return -1;
			cual = (int)i;
		}
	return cual < 0 || m->entities[cual].building || ee_sk_is_merchant(&m->entities[cual]) ||
		ee_sk_queue_of(m, cual) || !m->economy ? -1 : cual;
}

/* La casilla que hay ahi de lo ajeno elegido (ajeno_elegido), que solo se mira; o -1. */
static int hud_casilla_ajena(const play_game *g, const hud_geo *geo, int mx, int my)
{
	const ee_sk_match *m = &g->skirmish;
	int cual = ajeno_elegido(g), k;
	hud_zona z;

	if (cual < 0 || !m->economy || !hud_dentro(&geo->seleccion, mx, my))
		return -1;
	for (k = 0; k < EE_MEJORA_CUANTAS; k++)
		if (hud_zona_mejora(geo, m, m->entities[cual].type_id, k, &z) &&
			(hud_estadisticas[k].fila || !m->entities[cual].building) && hud_dentro(&z, mx, my))
			return k;
	return -1;
}

/* La casilla de hud_estadisticas que hay ahi, y de que unidad; o -1. */
static int hud_casilla_mejora(const play_game *g, const hud_geo *geo, int mx, int my, int *quien)
{
	hud_zona z;
	int k;

	if (!hud_dentro(&geo->seleccion, mx, my) || (*quien = hud_quien_mejora(g)) < 0)
		return -1;
	for (k = 0; k < EE_MEJORA_CUANTAS; k++) {
		if (hud_zona_mejora(geo, &g->skirmish, g->skirmish.entities[*quien].type_id, k, &z) &&
			hud_dentro(&z, mx, my))
			return k;
	}
	return -1;
}

int hud_mejora(const play_game *g, int mx, int my, int w, int h, int *quien)
{
	hud_geo geo;
	int k = hud_geometria(g, w, h, &geo) ? hud_casilla_mejora(g, &geo, mx, my, quien) : -1;

	return k < 0 ? -1 : hud_estadisticas[k].stat;
}

/* Un valor como se ensena: la velocidad, por veinte, que es como la da el juego; el alcance,
 * con un decimal, y lo demas entero (la vida, sin redondear, como la cuenta de al lado). */
static void texto_estadistica(int stat, float v, char *buf, size_t n)
{
	if (stat == EE_MEJORA_ALCANCE)
		texto_medida(v, buf, n);
	else if (stat == EE_MEJORA_BLINDAJE)
		snprintf(buf, n, "%d%%", (int)(v + 0.5f));
	else
		snprintf(buf, n, "%d", (int)(stat == EE_MEJORA_VELOCIDAD ? 20.0f * v + 0.5f :
			stat == EE_MEJORA_VIDA ? v : v + 0.5f));
}

/* Lo que le suman los puntos, para que con la base de lo que hay: 12 y 14,6 son "12 +3". */
static void texto_suma(int stat, float base, float mas, char *buf, size_t n)
{
	float por = stat == EE_MEJORA_ALCANCE ? 10.0f : stat == EE_MEJORA_VELOCIDAD ? 20.0f : 1.0f;
	float medio = stat == EE_MEJORA_VIDA ? 0.0f : 0.5f;
	int de_mas = (int)((base + mas) * por + medio) - (int)(base * por + medio);

	if (!(mas > 0.0f))
		buf[0] = '\0';
	else if (stat == EE_MEJORA_ALCANCE && de_mas % 10)
		snprintf(buf, n, " +%d,%d", de_mas / 10, de_mas % 10);
	else
		snprintf(buf, n, " +%d", stat == EE_MEJORA_ALCANCE ? de_mas / 10 : de_mas);
}

/* Por que no se puede mejorar ahora, o una cadena vacia. */
static void motivo_mejora(int estado, char *buf, size_t n)
{
	snprintf(buf, n, "%s", estado == EE_SK_MEJORA_NO_HAY ? "Esta unidad no mejora en esto" :
		estado == EE_SK_MEJORA_TOPE ? "Ya tiene todos los puntos que admite" :
		estado == EE_SK_MEJORA_SIN_PUNTOS ? "La familia ya ha gastado todos sus puntos" :
		estado == EE_SK_MEJORA_EN_MARCHA ? "Ya se est\xe1 mejorando otra cosa de esta familia" :
		estado == EE_SK_MEJORA_RECURSOS ? "Faltan recursos" : "");
}

int hud_pulsa_mejora(play_game *g, int cancela, int mx, int my, int w, int h)
{
	ee_sk_match *m = &g->skirmish;
	int quien, stat = hud_mejora(g, mx, my, w, h, &quien), estado;
	const ee_mejora *f;
	ee_orden o = { .que = EE_ORD_MEJORA };
	ee_orden_resultado r;
	const char *nombre;
	uint32_t tipo;

	if (stat < 0)
		return 0;
	tipo = m->entities[quien].type_id;
	nombre = hud_nombre_objeto(m, tipo);
	f = ee_sk_upgrades(m, mi_equipo, tipo);
	g->aviso[0] = '\0';
	g->aviso_error = 0;
	if (cancela) {
		o.que = EE_ORD_QUITA_MEJORA;
		o.a = (int)tipo;
		if (f && f->en_marcha == stat + 1 && manda_orden(g, &o, &r))
			snprintf(g->aviso, sizeof g->aviso, "Mejora cancelada: se devuelve lo pagado");
		return 1;
	}
	o.a = (int)tipo;
	o.b = stat;
	(void)manda_orden(g, &o, &r);
	estado = r.valor;
	if (estado != EE_SK_MEJORA_OK) {
		g->aviso_error = 1;
		motivo_mejora(estado, g->aviso, sizeof g->aviso);
		return 1;
	}
	f = ee_sk_upgrades(m, mi_equipo, tipo);
	snprintf(g->aviso, sizeof g->aviso, g->red || (f && f->en_marcha) ? "Mejorando a %.60s y los de su familia" :
		"Mejorados %.60s y los de su familia", nombre);
	return 1;
}

/* Las de otro jugador, y las de los edificios, que son solo las protecciones, no son botones. */
static void hud_casillas_mejora(const play_game *g, ee_framebuffer *fb, const hud_geo *geo,
		int equipo, uint32_t tipo, int edificio)
{
	const ee_sk_match *m = &g->skirmish;
	int mira = equipo != mi_equipo || edificio;
	const ee_mejora *f = mira ? NULL : ee_sk_upgrades(m, equipo, tipo);
	int k, radio = hud_u(geo, 4);

	for (k = 0; k < EE_MEJORA_CUANTAS; k++) {
		int stat = hud_estadisticas[k].stat, alto = hud_menor(geo), ancho, x;
		int estado = mira ? EE_SK_MEJORA_NO_HAY : ee_sk_upgrade_state(m, equipo, tipo, stat);
		int apagada = estado == EE_SK_MEJORA_NO_HAY, tam, escudo;
		float base, mas, otro;
		char valor[24], suma[24];
		hud_zona z;

		if (!hud_zona_mejora(geo, m, tipo, k, &z) || (edificio && !hud_estadisticas[k].fila))
			continue;
		ee_sk_stat(m, equipo, tipo, stat, &base, &mas, &otro);
		if (mira)
			apagada = !(base > 0.0f);
		hud_redondo(fb, z.x, z.y, z.w, z.h, radio, apagada ? HUD_APAGADO :
			!mira && hud_encima(g, &z) && !g->raton_pulsado ? HUD_RELLENO_ALTO : HUD_RELLENO, 255);
		if (f && f->en_marcha == stat + 1)
			hud_barra(fb, z.x + radio, z.y + z.h - hud_u(geo, 4), z.w - 2 * radio, hud_u(geo, 3),
				hud_milesimas(EE_MEJORAS_TIEMPO - f->falta, EE_MEJORAS_TIEMPO), 1000, HUD_ACENTO);
		if (!mira && !apagada && (hud_encima(g, &z) || estado == EE_SK_MEJORA_OK))
			hud_contorno(fb, z.x, z.y, z.w, z.h, radio, 1, hud_encima(g, &z) ? HUD_ACENTO :
				HUD_PROPIO, hud_encima(g, &z) ? 255 : 110);
		escudo = stat >= EE_MEJORA_ARMADURA && stat < EE_MEJORA_COMBUSTIBLE;
		tam = hud_u(geo, escudo ? 15 : 13);
		x = z.x + hud_u(geo, 3);
		hud_capa_icono(fb, x, z.y + (z.h - tam) / 2, tam, hud_estadisticas[k].icono, 0,
			hud_estadisticas[k].color, apagada ? 90 : 255);
		if (escudo)
			hud_capa_icono(fb, x, z.y + (z.h - tam) / 2, tam, hud_estadisticas[k].icono, 1,
				HUD_FONDO, 255);
		x += tam + hud_u(geo, 3);
		ancho = z.x + z.w - hud_u(geo, 2) - x;
		if (base > 0.0f)
			texto_estadistica(stat, base, valor, sizeof valor);
		else
			snprintf(valor, sizeof valor, "-");
		texto_suma(stat, base, mas, suma, sizeof suma);
		/* con muchas cifras la letra encoge */
		while (alto > 5 && hud_ancho_texto(valor, alto, 0) + hud_ancho_texto(suma, alto, 1) > ancho)
			alto--;
		x = hud_texto(fb, x, z.y + (z.h - alto) / 2, alto, 0, apagada ? HUD_SUAVE : HUD_TEXTO, valor);
		hud_texto(fb, x, z.y + (z.h - alto) / 2, alto, 1, HUD_VERDE, suma);
	}
}

/* Las tres casillas del hangar de un aeropuerto o un portaaviones, una por clase de avion. */
#define HUD_HANGAR_Y 51
#define HUD_HANGAR_ALTO 15

static void hud_zona_hangar(const hud_geo *geo, int clase, hud_zona *z)
{
	z->x = geo->seleccion.x + hud_u(geo, 10) + hud_estira(geo, 84 * clase);
	z->y = geo->seleccion.y + hud_u(geo, HUD_HANGAR_Y);
	z->w = hud_estira(geo, 82);
	z->h = hud_u(geo, HUD_HANGAR_ALTO);
}

/* La clase de avion de la casilla que hay ahi, y la base, que es lo unico elegido; o -1. */
static int hud_casilla_hangar(const play_game *g, const hud_geo *geo, int mx, int my, int *base)
{
	const ee_sk_match *m = &g->skirmish;
	int k, cual = -1;
	hud_zona z;
	size_t i;

	if (!hud_dentro(&geo->seleccion, mx, my))
		return -1;
	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].team == mi_equipo && m->entities[i].selected) {
			if (cual >= 0)
				return -1;
			cual = (int)i;
		}
	if (!ee_sk_is_air_base(m, cual))
		return -1;
	*base = cual;
	for (k = 0; k < EE_SK_AIRE_CLASES; k++) {
		hud_zona_hangar(geo, k, &z);
		if (hud_dentro(&z, mx, my))
			return k;
	}
	return -1;
}

int hud_hangar(const play_game *g, int mx, int my, int w, int h, int *base)
{
	hud_geo geo;

	return hud_geometria(g, w, h, &geo) ? hud_casilla_hangar(g, &geo, mx, my, base) : -1;
}

/* Cuantos hay dentro, cuantos vuelan y, si tienen punto de reunion, su bandera. */
static void hud_casillas_hangar(const play_game *g, ee_framebuffer *fb, const hud_geo *geo, int base)
{
	const ee_sk_match *m = &g->skirmish;
	int k, alto = hud_menor(geo), radio = hud_u(geo, 4), tam = hud_u(geo, 13);

	for (k = 0; k < EE_SK_AIRE_CLASES; k++) {
		int vuelan, n, x, y, elige = g->modo_marcha == EE_PLAY_MODO_AIRE + k;
		char texto[24];
		uint32_t tipo;
		hud_zona z;

		hud_zona_hangar(geo, k, &z);
		n = ee_sk_planes_of(m, base, k, &vuelan, &tipo);
		hud_redondo(fb, z.x, z.y, z.w, z.h, radio, !tipo ? HUD_APAGADO :
			hud_encima(g, &z) && !g->raton_pulsado ? HUD_RELLENO_ALTO : HUD_RELLENO, 255);
		if (elige || hud_encima(g, &z))
			hud_contorno(fb, z.x, z.y, z.w, z.h, radio, 1, HUD_ACENTO, 255);
		x = z.x + hud_u(geo, 4);
		y = z.y + (z.h - alto) / 2;
		hud_icono(fb, x, z.y + (z.h - tam) / 2, tam, k == EE_SK_AIRE_CAZA ? ICONO_AVION :
			ICONO_BOMBARDERO, tipo ? hangar_color[k] : HUD_TENUE);
		x += tam + hud_u(geo, 5);
		snprintf(texto, sizeof texto, "%d", n);
		x = hud_texto(fb, x, y, alto, 1, n ? HUD_TEXTO : HUD_TENUE, texto);
		if (vuelan) {
			snprintf(texto, sizeof texto, " +%d", vuelan);
			hud_texto(fb, x, y, alto, 0, HUD_ACENTO, texto);
		}
		if (m->entities[base].aire_reunion >> k & 1u) {
			x = z.x + z.w - hud_u(geo, 12);
			hud_rect(fb, x, z.y + hud_u(geo, 3), hud_max(hud_u(geo, 1), 1), hud_u(geo, 10),
				HUD_TEXTO, 255);
			hud_rect(fb, x + hud_max(hud_u(geo, 1), 1), z.y + hud_u(geo, 3), hud_u(geo, 7),
				hud_u(geo, 5), hangar_color[k], 255);
		}
	}
}

/* Los iconos que abren y cierran los paneles del hangar y de las armas, con lo que hay en cada uno. */
int paneles_pulsa(play_game *g, int mx, int my, int w, int h)
{
	hud_geo geo;
	unsigned cual;

	if (!hud_geometria(g, w, h, &geo))
		return 0;
	cual = hud_dentro(&geo.boton_hangar, mx, my) ? PANEL_HANGAR :
		hud_dentro(&geo.boton_armas, mx, my) ? PANEL_ARMAS : 0;
	if (!cual)
		return 0;
	sonido_clic();
	g->paneles ^= cual;
	g->arma_hueco = 0;
	return 1;
}

static void hud_boton_panel(const play_game *g, ee_framebuffer *fb, const hud_geo *geo,
		const hud_zona *z, int icono, int hay, int caben, int abierto)
{
	int alto = hud_menor(geo), tam = hud_u(geo, 11), radio = hud_u(geo, 4);
	char texto[24];

	if (!z->w)
		return;
	hud_redondo(fb, z->x, z->y, z->w, z->h, radio, hud_encima(g, z) && !g->raton_pulsado ?
		HUD_RELLENO_ALTO : HUD_RELLENO, 255);
	hud_contorno(fb, z->x, z->y, z->w, z->h, radio, 1, abierto || hud_encima(g, z) ? HUD_ACENTO :
		HUD_PROPIO, abierto || hud_encima(g, z) ? 255 : 110);
	hud_icono(fb, z->x + hud_u(geo, 3), z->y + (z->h - tam) / 2, tam, icono,
		abierto ? HUD_ACENTO : HUD_SUAVE);
	snprintf(texto, sizeof texto, "%d/%d", hay, caben);
	hud_texto_corto(fb, z->x + tam + hud_u(geo, 6), z->y + (z->h - alto) / 2, alto, 0,
		abierto ? HUD_ACENTO : HUD_TEXTO, texto, z->w - tam - hud_u(geo, 7));
}

static void hud_botones_paneles(const play_game *g, ee_framebuffer *fb, const hud_geo *geo)
{
	int k, armas = 0;

	hud_boton_panel(g, fb, geo, &geo->boton_hangar, ICONO_AVION, geo->hangar_dentro, EE_SK_HANGAR,
		geo->hangar.w > 0);
	for (k = 0; geo->boton_armas.w && k < EE_SK_HUECOS; k++)
		armas += g->skirmish.entities[geo->armas_barco].arma[k] != 0;
	hud_boton_panel(g, fb, geo, &geo->boton_armas, ICONO_DIANA, armas, EE_SK_HUECOS,
		geo->armas.w > 0);
}

/* Los aviones de la base, uno a uno: cada uno en su puesto, para que al salir uno no se muevan los
 * demas de sitio. */
int hud_zona_avion(const hud_geo *geo, int puesto, hud_zona *z)
{
	int margen = hud_u(geo, 5), hueco = hud_u(geo, 3), ancho;

	if (!geo->hangar.w || puesto < 0 || puesto >= EE_SK_HANGAR)
		return 0;
	ancho = geo->hangar.w - 2 * margen + hueco;
	z->x = geo->hangar.x + margen + puesto % HUD_HANGAR_FILA * ancho / HUD_HANGAR_FILA;
	z->w = ancho / HUD_HANGAR_FILA - hueco;
	z->y = geo->hangar.y + margen + puesto / HUD_HANGAR_FILA * hud_u(geo, 35);
	z->h = hud_u(geo, 32);
	return z->y + z->h <= geo->hangar.y + geo->hangar.h;
}

static int hud_es_del_hangar(const play_game *g, const hud_geo *geo, size_t i)
{
	const ee_sk_entity *e = &g->skirmish.entities[i];

	return geo->hangar.w && e->alive && e->aire == EE_AIR_PLANE && e->base == geo->hangar_base;
}

static int hud_avion_en(const play_game *g, const hud_geo *geo, int mx, int my)
{
	hud_zona z;
	size_t i;

	if (!geo->hangar.w || !hud_dentro(&geo->hangar, mx, my))
		return -1;
	for (i = 0; i < g->skirmish.n_entities; i++)
		if (hud_es_del_hangar(g, geo, i) && hud_zona_avion(geo, g->skirmish.entities[i].puesto, &z) &&
			hud_dentro(&z, mx, my))
			return (int)i;
	return -1;
}

int hangar_pulsa(play_game *g, int derecho, int mx, int my, int w, int h)
{
	ee_sk_match *m = &g->skirmish;
	const ee_sk_entity *e;
	const char *nombre;
	ee_orden_resultado r;
	hud_geo geo;
	int cual;
	size_t i;

	if (!hud_geometria(g, w, h, &geo) || !hud_dentro(&geo.hangar, mx, my))
		return 0;
	cual = hud_avion_en(g, &geo, mx, my);
	if (cual < 0)
		return 1;
	sonido_clic();
	e = &m->entities[cual];
	nombre = hud_nombre_objeto(m, e->type_id);
	g->aviso_error = 0;
	/* el que vuela no puede salir, y el de paracaidistas necesita saber a donde */
	if (derecho || e->altura > 0.0f || e->type_id == EE_SK_PARACAIDISTAS_ID) {
		for (i = 0; i < m->n_entities; i++)
			m->entities[i].selected = (int)i == cual;
		snprintf(g->aviso, sizeof g->aviso, "%s: clic derecho para decirle a d\xf3nde va", nombre);
	} else if (e->state != EE_SK_IDLE) {
		snprintf(g->aviso, sizeof g->aviso, "%s: ya tiene orden de salir", nombre);
	} else {
		(void)manda_orden(g, &(ee_orden){ .que = EE_ORD_DESPEGA,
			.a = ee_sk_plane_class(m, e->type_id), .b = 1, .sel = &cual, .n = 1 }, &r);
		snprintf(g->aviso, sizeof g->aviso, r.hecha ? "Sale: %s" : "No puede salir: %s", nombre);
		g->aviso_error = !r.hecha;
	}
	muestra_aviso(g);
	return 1;
}

/* Que parte del combustible le queda, en milesimas; 1000 si no gasta. */
static int hud_deposito(const ee_sk_match *m, const ee_sk_entity *e)
{
	ee_sk_stats s;

	ee_sk_stats_team(m, e->team, e->type_id, 0, &s);
	return s.tiempo_vuelo > 0.0f ? hud_milesimas(e->combustible, s.tiempo_vuelo) : 1000;
}

static void hud_panel_hangar(const play_game *g, ee_framebuffer *fb, const hud_geo *geo)
{
	const ee_sk_match *m = &g->skirmish;
	int radio = hud_u(geo, 4), barra = hud_max(hud_u(geo, 3), 2), k;
	hud_zona z;
	size_t i;

	if (!geo->hangar.w)
		return;
	hud_panel(fb, &geo->hangar, hud_u(geo, 8));
	for (k = 0; hud_zona_avion(geo, k, &z); k++)
		hud_redondo(fb, z.x, z.y, z.w, z.h, radio, HUD_APAGADO, 200);
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		int clase, vuela, encima;

		if (!hud_es_del_hangar(g, geo, i) || !hud_zona_avion(geo, e->puesto, &z))
			continue;
		clase = ee_sk_plane_class(m, e->type_id);
		vuela = e->altura > 0.0f;
		encima = hud_encima(g, &z);
		if (!hud_miniatura(g, fb, e->type_id, z.x, z.y, z.w, z.h, radio, vuela))
			hud_icono(fb, z.x + (z.w - hud_u(geo, 20)) / 2, z.y + hud_u(geo, 4), hud_u(geo, 20),
				clase == EE_SK_AIRE_CAZA ? ICONO_AVION : ICONO_BOMBARDERO, vuela || clase < 0 ?
				HUD_TENUE : hangar_color[clase]);
		/* amarillo, el que va a salir en cuanto pueda */
		if (encima || (!vuela && e->state != EE_SK_IDLE))
			hud_contorno(fb, z.x, z.y, z.w, z.h, radio, 1, HUD_ACENTO, 255);
		hud_barra(fb, z.x + hud_u(geo, 2), z.y + z.h - 2 * barra - hud_u(geo, 2),
			z.w - hud_u(geo, 4), barra, hud_milesimas(e->hp, e->max_hp), 1000, HUD_VERDE);
		hud_barra(fb, z.x + hud_u(geo, 2), z.y + z.h - barra - hud_u(geo, 1),
			z.w - hud_u(geo, 4), barra, hud_deposito(m, e), 1000, HUD_ACENTO);
	}
}

/* -------------------------------------------------- las ordenes de marcha de las unidades */

static const struct {
	const char *corto, *nombre, *que;
	char tecla;
	int icono, modo;
} hud_tropa[TROPA_BOTONES] = {
	{ "Avanzar", "Avanzar atacando", "Clic hasta d\xf3nde: pelean con lo que encuentren y siguen", 'W',
		ICONO_ESPADA, EE_SK_MODO_ATACA },
	{ "Patrullar", "Patrullar", "Clic hasta d\xf3nde: van y vienen, y atacan a quien vean", 'Y',
		ICONO_RELOJ, EE_SK_MODO_PATRULLA },
	{ "Escoltar", "Escoltar", "Clic en una unidad tuya o aliada: van con ella y la defienden", 'S',
		ICONO_ESCUDO_CHOQUE, EE_SK_MODO_ESCOLTA },
	{ "Explorar", "Explorar", "Recorren solas lo que falta por ver, sin pararse a pelear", 'F',
		ICONO_GLOBO, EE_SK_MODO_EXPLORA }
};

int hud_zona_tropa(const hud_geo *geo, int cual, hud_zona *z)
{
	int margen = hud_u(geo, 5), hueco = hud_u(geo, 3), ancho;

	if (!geo->tropa.w || cual < 0 || cual >= TROPA_BOTONES)
		return 0;
	ancho = geo->tropa.w - 2 * margen + hueco;
	z->x = geo->tropa.x + margen + cual * ancho / TROPA_BOTONES;
	z->w = (cual + 1) * ancho / TROPA_BOTONES - cual * ancho / TROPA_BOTONES - hueco;
	z->y = geo->tropa.y + margen;
	z->h = geo->tropa.h - margen;
	return 1;
}

static int hud_tropa_en(const hud_geo *geo, int mx, int my)
{
	hud_zona z;
	int k;

	for (k = 0; k < TROPA_BOTONES; k++)
		if (hud_zona_tropa(geo, k, &z) && hud_dentro(&z, mx, my))
			return k;
	return -1;
}

int tropa_pulsa(play_game *g, int mx, int my, int w, int h)
{
	hud_geo geo;
	int cual;

	if (!hud_geometria(g, w, h, &geo) || !hud_dentro(&geo.tropa, mx, my))
		return 0;
	cual = hud_tropa_en(&geo, mx, my);
	if (cual >= 0) {
		sonido_clic();
		tropa_manda(g, cual);
	}
	return 1;
}

/* El modo de marcha en el que van todas las unidades elegidas, o -1. */
static int hud_modo_tropa(const play_game *g)
{
	const ee_sk_match *m = &g->skirmish;
	int modo = -1;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->selected || !e->alive || e->building || e->team != mi_equipo)
			continue;
		if ((e->state != EE_SK_MOVE && e->state != EE_SK_ATTACK) || (modo >= 0 && modo != e->modo))
			return -1;
		modo = e->modo;
	}
	return modo;
}

static void hud_panel_tropa(const play_game *g, ee_framebuffer *fb, const hud_geo *geo)
{
	int k, alto = hud_menor(geo), radio = hud_u(geo, 4), tam = hud_u(geo, 11);
	int modo = g->modo_marcha ? g->modo_marcha : hud_modo_tropa(g);
	hud_zona z;

	if (!geo->tropa.w)
		return;
	/* la misma letra en los cuatro, la mayor con la que no se corta ninguno */
	for (k = 0; hud_zona_tropa(geo, k, &z); k++)
		while (alto > 6 && hud_ancho_texto(hud_tropa[k].corto, alto, 0) > z.w - tam - hud_u(geo, 7))
			alto--;
	for (k = 0; hud_zona_tropa(geo, k, &z); k++) {
		int puesto = modo == hud_tropa[k].modo, x = z.x + hud_u(geo, 3);

		hud_redondo(fb, z.x, z.y, z.w, z.h, radio, hud_encima(g, &z) && !g->raton_pulsado ?
			HUD_RELLENO_ALTO : HUD_RELLENO, 255);
		if (puesto || hud_encima(g, &z))
			hud_contorno(fb, z.x, z.y, z.w, z.h, radio, 1, HUD_ACENTO, 255);
		hud_icono(fb, x, z.y + (z.h - tam) / 2, tam, hud_tropa[k].icono,
			puesto ? HUD_ACENTO : HUD_SUAVE);
		x += tam + hud_u(geo, 3);
		hud_texto_corto(fb, x, z.y + (z.h - alto) / 2, alto, 0, puesto ? HUD_ACENTO : HUD_TEXTO,
			hud_tropa[k].corto, z.x + z.w - x - hud_u(geo, 1));
	}
}

/* ------------------------------------------- el punto de reunion de los edificios */

int reunion_pulsa(play_game *g, int mx, int my, int w, int h)
{
	hud_geo geo;
	int pone;

	if (!hud_geometria(g, w, h, &geo))
		return 0;
	pone = hud_dentro(&geo.boton_reunion, mx, my);
	if (!pone && !hud_dentro(&geo.boton_sin_reunion, mx, my))
		return 0;
	sonido_clic();
	if (pone) { /* otro clic en el boton lo deja */
		g->modo_poblar = 0;
		g->aviso_ms = 0;
		g->modo_marcha = g->modo_marcha == EE_PLAY_MODO_REUNION ? 0 : EE_PLAY_MODO_REUNION;
	} else if (geo.con_reunion) {
		g->modo_marcha = 0;
		reunion_quita(g);
	}
	return 1;
}

static void hud_botones_reunion(const play_game *g, ee_framebuffer *fb, const hud_geo *geo)
{
	int k, alto = hud_menor(geo), radio = hud_u(geo, 4), tam = hud_u(geo, 11);

	for (k = 0; geo->boton_reunion.w && k < 2; k++) {
		const hud_zona *z = k ? &geo->boton_sin_reunion : &geo->boton_reunion;
		int vale = !k || geo->con_reunion, puesto = !k && g->modo_marcha == EE_PLAY_MODO_REUNION;
		int x = z->x + hud_u(geo, 5), y = z->y + (z->h - tam) / 2;

		hud_redondo(fb, z->x, z->y, z->w, z->h, radio, !vale ? HUD_APAGADO : hud_encima(g, z) &&
			!g->raton_pulsado ? HUD_RELLENO_ALTO : HUD_RELLENO, 255);
		if (puesto || (vale && hud_encima(g, z)))
			hud_contorno(fb, z->x, z->y, z->w, z->h, radio, 1, HUD_ACENTO, 255);
		if (k) {
			hud_icono(fb, x, y, tam, ICONO_CERRAR, vale ? HUD_SUAVE : HUD_TENUE);
		} else { /* una bandera: verde, como la del mapa, si ya esta puesta */
			int palo = hud_max(hud_u(geo, 1), 1);

			hud_rect(fb, x + palo, y, palo, tam, HUD_TEXTO, 255);
			hud_rect(fb, x + 2 * palo, y, hud_u(geo, 8), hud_u(geo, 6), geo->con_reunion ?
				HUD_VERDE : HUD_SUAVE, 255);
		}
		x += tam + hud_u(geo, 4);
		hud_texto_corto(fb, x, z->y + (z->h - alto) / 2, alto, 0, puesto ? HUD_ACENTO : vale ?
			HUD_TEXTO : HUD_TENUE, k ? "Quitar" : "Punto de reuni\xf3n", z->x + z->w - x -
			hud_u(geo, 1));
	}
}

/* ------------------------------------------- las armas de los portaaviones (regla extra) */

static const struct {
	const char *nombre, *corto;
	int icono;
	uint32_t color;
} hud_armas[EE_SK_ARMAS] = {
	{ "Hueco libre", "Libre", ICONO_CERRAR, HUD_TENUE },
	{ "Ca\xf1\xf3n", "Ca\xf1\xf3n", ICONO_DIANA, 0xf5b84bu },
	{ "Ca\xf1\xf3n antia\xe9reo", "Antia\xe9reo", ICONO_AVION, 0x8fc46au },
	{ "Lanzatorpedos", "Torpedos", ICONO_BARCO, 0x5fa8f0u }
};

int hud_zona_arma(const hud_geo *geo, int cual, hud_zona *z)
{
	int margen = hud_u(geo, 5), hueco = hud_u(geo, 4), n = EE_SK_HUECOS, ancho;

	if (!geo->armas.w || cual < 0 || cual >= EE_SK_HUECOS + EE_SK_ARMAS - 1 ||
		(cual >= EE_SK_HUECOS && geo->armas_hueco < 0))
		return 0;
	z->h = hud_u(geo, 24);
	z->y = geo->armas.y + geo->armas.h - margen - z->h;
	if (cual >= EE_SK_HUECOS) { /* las que se ofrecen, encima */
		cual -= EE_SK_HUECOS;
		n = EE_SK_ARMAS - 1;
		z->h = hud_u(geo, 35);
		z->y = geo->armas.y + margen;
	}
	ancho = geo->armas.w - 2 * margen + hueco;
	z->x = geo->armas.x + margen + cual * ancho / n;
	z->w = (cual + 1) * ancho / n - cual * ancho / n - hueco;
	return 1;
}

static int hud_arma_en(const hud_geo *geo, int mx, int my)
{
	hud_zona z;
	int k;

	for (k = 0; k < EE_SK_HUECOS + EE_SK_ARMAS - 1; k++)
		if (hud_zona_arma(geo, k, &z) && hud_dentro(&z, mx, my))
			return k;
	return -1;
}

int armas_pulsa(play_game *g, int quita, int mx, int my, int w, int h)
{
	const ee_sk_match *m = &g->skirmish;
	ee_orden o = { .que = EE_ORD_ARMA };
	ee_orden_resultado r;
	hud_geo geo;
	int cual, tenia, montada;

	if (!hud_geometria(g, w, h, &geo) || !hud_dentro(&geo.armas, mx, my))
		return 0;
	g->aviso[0] = '\0';
	g->aviso_error = 0;
	cual = hud_arma_en(&geo, mx, my);
	if (cual < 0)
		return 1;
	sonido_clic();
	o.a = geo.armas_barco;
	if (cual < EE_SK_HUECOS) {
		tenia = m->entities[o.a].arma[cual];
		montada = !(m->entities[o.a].arma_falta[cual] > 0.0f);
		if (!tenia) { /* abre lo que se puede montar, o lo cierra */
			g->arma_hueco = quita || geo.armas_hueco == cual ? 0 : cual + 1;
			g->arma_barco = o.a + 1;
			return 1;
		}
		if (!quita) {
			snprintf(g->aviso, sizeof g->aviso, "%s: clic derecho para quitarlo", hud_armas[tenia].nombre);
			return 1;
		}
		o.b = cual;
		(void)manda_orden(g, &o, &r);
		snprintf(g->aviso, sizeof g->aviso, montada ? "Quitado: %s" :
			"Cancelado: %s. Se devuelve lo pagado", hud_armas[tenia].nombre);
		g->aviso_error = !r.hecha;
		return 1;
	}
	if (quita) {
		g->arma_hueco = 0;
		return 1;
	}
	o.b = geo.armas_hueco;
	o.c = cual - EE_SK_HUECOS + 1;
	(void)manda_orden(g, &o, &r);
	g->aviso_error = !r.hecha;
	if (r.hecha) {
		g->arma_hueco = 0;
		snprintf(g->aviso, sizeof g->aviso, "Montando: %s", hud_armas[o.c].nombre);
	} else {
		snprintf(g->aviso, sizeof g->aviso, r.valor == EE_SK_ARMA_RECURSOS ? "Faltan recursos para: %s" :
			"No se puede montar: %s", hud_armas[o.c].nombre);
	}
	return 1;
}

static int hud_coste(ee_framebuffer *fb, const hud_geo *geo, int x, int y, int alto,
		const float *coste, const float *reserva);

static void hud_panel_armas(const play_game *g, ee_framebuffer *fb, const hud_geo *geo)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_sk_entity *e = &m->entities[geo->armas_barco];
	int k, alto = hud_menor(geo), radio = hud_u(geo, 4), tam = hud_u(geo, 13);
	hud_zona z;

	if (!geo->armas.w)
		return;
	hud_panel(fb, &geo->armas, hud_u(geo, 8));
	for (k = 0; hud_zona_arma(geo, k, &z); k++) {
		int ofrece = k >= EE_SK_HUECOS, arma = ofrece ? k - EE_SK_HUECOS + 1 : e->arma[k];
		const ee_sk_arma *a = ee_sk_weapon(arma);
		int x = z.x + hud_u(geo, 4), y = ofrece ? z.y + hud_u(geo, 3) : z.y + (z.h - tam) / 2;

		hud_redondo(fb, z.x, z.y, z.w, z.h, radio, hud_encima(g, &z) && !g->raton_pulsado ?
			HUD_RELLENO_ALTO : a ? HUD_RELLENO : HUD_APAGADO, 255);
		if (hud_encima(g, &z) || (!ofrece && k == geo->armas_hueco))
			hud_contorno(fb, z.x, z.y, z.w, z.h, radio, 1, HUD_ACENTO, 255);
		if (a) {
			hud_icono(fb, x, y, tam, hud_armas[arma].icono, hud_armas[arma].color);
			x += tam + hud_u(geo, 3);
		}
		hud_texto_corto(fb, x, y + (tam - alto) / 2, alto, 0, a ? HUD_TEXTO : HUD_TENUE,
			hud_armas[arma].corto, z.x + z.w - x - hud_u(geo, 2));
		if (ofrece)
			(void)hud_coste(fb, geo, z.x + hud_u(geo, 5), z.y + hud_u(geo, 21), alto, a->coste,
				m->stock[mi_equipo]);
		else if (a && e->arma_falta[k] > 0.0f)
			hud_barra(fb, z.x + radio, z.y + z.h - hud_u(geo, 4), z.w - 2 * radio, hud_u(geo, 3),
				hud_milesimas(a->tiempo - e->arma_falta[k], a->tiempo), 1000, HUD_ACENTO);
	}
}

/* Los puntos gastados de la familia, sobre el retrato. */
static void hud_puntos_familia(const play_game *g, ee_framebuffer *fb, const hud_geo *geo,
		uint32_t tipo, int x, int y, int lado)
{
	const ee_sk_match *m = &g->skirmish;
	int alto = hud_max(hud_u(geo, 7), 6), caja = alto + hud_u(geo, 5), ancho;
	char linea[16];

	if (!ee_sk_family(m, tipo))
		return;
	snprintf(linea, sizeof linea, "%d/%d", ee_mejoras_puntos(ee_sk_upgrades(m, mi_equipo, tipo)),
		ee_mejoras_tope(m->mejoras.modo));
	ancho = hud_ancho_texto(linea, alto, 1);
	hud_redondo(fb, x + (lado - ancho) / 2 - hud_u(geo, 3), y + lado - caja, ancho + hud_u(geo, 6),
		caja, hud_u(geo, 3), HUD_FONDO, 220);
	hud_texto(fb, x + (lado - ancho) / 2, y + lado - caja + (caja - alto) / 2, alto, 1, HUD_ACENTO,
		linea);
}

/* Una unidad: lo que hace, lo que lleva o cura, y las casillas de sus estadisticas. */
static void hud_unidad(const play_game *g, ee_framebuffer *fb, const hud_geo *geo,
		const ee_sk_entity *sel, int x, int w, int medio)
{
	const ee_sk_match *m = &g->skirmish;
	int menor = hud_menor(geo), arriba = geo->seleccion.y + hud_u(geo, 39);
	int abajo = geo->seleccion.y + hud_u(geo, 54), moral = ee_sk_morale(m,
		(int)(sel - m->entities)), hueco = hud_u(geo, 8), ancho, letra = menor;
	char carga[2][160], accion[160], linea[160] = "", *izquierda = accion;
	ee_sk_stats stats;
	ee_sk_heal cura;
	float poder = ee_sk_civ_power_max(m, sel->team, sel->type_id);

	(void)lineas_barco(m, sel, carga);
	texto_accion(m, sel, accion, sizeof accion);
	ee_sk_stats_team(m, mi_equipo, sel->type_id, 0, &stats);
	if (stats.tiempo_vuelo > 0.0f)
		snprintf(linea, sizeof linea, "Combustible %d %%",
			hud_milesimas(sel->combustible, stats.tiempo_vuelo) / 10);
	else if (poder > 0.0f)
		snprintf(linea, sizeof linea, "Poder %d de %d", (int)sel->poder, (int)poder);
	else if (!religion_linea_males(m, sel, linea, sizeof linea) &&
		!religion_linea_robots(sel, linea, sizeof linea) &&
		!religion_linea_poder(m, sel, linea, sizeof linea) && moral > 0)
		snprintf(linea, sizeof linea, "Moral %d: +%d %%", moral,
			(int)(100.0f * EE_SK_MORAL_AGUANTE * (float)moral + 0.5f));
	if (stats.tiempo_vuelo > 0.0f && ee_avion_b_normal(sel->type_id)) {
		snprintf(linea, sizeof linea, "Bombas %d/%d   Comb. %d %%", sel->bombas, EE_AVION_B_BOMBAS,
			hud_milesimas(sel->combustible, stats.tiempo_vuelo) / 10);
	}
	if (ee_sk_is_factory_ship(sel) && sel->state != EE_SK_IDLE)
		snprintf(linea, sizeof linea, "%s", accion);
	if (carga[0][0]) {
		/* lo que lleva, junto a la vida; si no cabe, cambia de sitio con lo que hace */
		if (hud_ancho_texto(carga[0], menor, 0) <= x + w - medio)
			snprintf(linea, sizeof linea, "%.150s", carga[0]);
		else {
			snprintf(linea, sizeof linea, "%.150s", accion);
			izquierda = carga[0];
			carga[1][0] = '\0';
		}
	} else if (ee_sk_heals(m, mi_equipo, sel->type_id, &cura)) {
		char ritmo[16], radio[16];

		texto_medida(cura.ritmo, ritmo, sizeof ritmo);
		texto_medida(cura.radio, radio, sizeof radio);
		snprintf(carga[1], sizeof carga[1], "Cura %s/s   Alcance %s", ritmo, radio);
	} else if (ee_sk_hero_kind(m, sel->type_id)) {
		maravillas_hace(m, sel->type_id, carga[1], sizeof carga[1]);
	} else {
		texto_zona(m, mi_equipo, sel->type_id, carga[1], sizeof carga[1]);
	}
	ancho = hud_min(hud_ancho_texto(linea, menor, 0), x + w - medio);
	hud_texto_corto(fb, x + w - ancho, arriba, menor, 0, moral > 0 ? HUD_ACENTO : HUD_SUAVE, linea,
		ancho + 1);
	ancho = hud_max(w - hueco - hud_ancho_texto(izquierda, menor, 0), w * 2 / 5);
	while (letra > 6 && hud_ancho_texto(carga[1], letra, 0) > ancho)
		letra--;
	ancho = hud_min(hud_ancho_texto(carga[1], letra, 0), ancho);
	if (ee_sk_is_carrier(sel)) { /* ahi van las casillas de su hangar */
		hud_casillas_mejora(g, fb, geo, mi_equipo, sel->type_id, 0);
		return;
	}
	hud_texto_corto(fb, x + w - ancho, abajo + menor - letra, letra, 0, carga[0][0] ? HUD_TENUE : HUD_VERDE,
		carga[1], ancho + 1);
	hud_texto_corto(fb, x, abajo, menor, 0, sel->state == EE_SK_IDLE ? HUD_TENUE : HUD_TEXTO,
		izquierda, w - (carga[1][0] ? ancho + hueco : 0));
	hud_casillas_mejora(g, fb, geo, mi_equipo, sel->type_id, 0);
}

/* Lo que lleva un mercante. */
static void hud_mercante(const play_game *g, ee_framebuffer *fb, const hud_geo *geo,
		const ee_sk_entity *sel, int x, int w)
{
	const hud_zona *z = &geo->seleccion;
	char carga[2][160], linea[160];

	(void)lineas_barco(&g->skirmish, sel, carga);
	texto_accion(&g->skirmish, sel, linea, sizeof linea);
	hud_texto_corto(fb, x, z->y + hud_u(geo, 62), hud_cuerpo(geo), 0,
		sel->state == EE_SK_IDLE ? HUD_TENUE : HUD_TEXTO, linea, w);
	hud_texto_corto(fb, x, z->y + hud_u(geo, 82), hud_menor(geo), 0, HUD_SUAVE, carga[0], w);
	hud_texto_corto(fb, x, z->y + hud_u(geo, 98), hud_menor(geo), 0, HUD_SUAVE, carga[1], w);
}

/* Nombre de una fuente del mapa: el de la base de datos esta en ingles. */
static const char *nombre_fuente(const ee_sk_match *m, const ee_sk_source *s)
{
	uint32_t saca = m->economy ?
		ee_economy_gather_attribute(ee_economy_get(m->economy, s->object_id)) : 0;

	if (s->object_id == EE_FISH_ID)
		return "Banco de peces";
	switch (s->resource_type) {
	case EE_RESOURCE_FOOD: return saca == EE_ATTRIBUTE_GATHER_HUNT ? "Caza" : "Forraje";
	case EE_RESOURCE_WOOD: return "\xc1rboles";
	case EE_RESOURCE_STONE: return "Mina de piedra";
	case EE_RESOURCE_GOLD: return "Mina de oro";
	case EE_RESOURCE_IRON: return "Mina de hierro";
	default: return "Recurso";
	}
}

/* 300000 -> 300.000 */
static const char *con_puntos(int v, char *buf, size_t n)
{
	if (v >= 1000000)
		snprintf(buf, n, "%d.%03d.%03d", v / 1000000, v / 1000 % 1000, v % 1000);
	else if (v >= 1000)
		snprintf(buf, n, "%d.%03d", v / 1000, v % 1000);
	else
		snprintf(buf, n, "%d", v);
	return buf;
}

/* Lo que le queda, si se ve ahora: lo que gastan los demas bajo la niebla no se sabe. */
static int texto_queda(const ee_sk_match *m, const ee_sk_source *s, char *linea, size_t n)
{
	char queda[24], habia[24];

	if (ee_sk_seen(m, mi_equipo, s->x, s->y) != EE_A_LA_VISTA) {
		snprintf(linea, n, "No se ve desde aqu\xed");
		return 0;
	}
	/* mientras no este agotada nunca se muestra con cero */
	snprintf(linea, n, "Quedan %s de %s", con_puntos(hud_max((int)s->remaining, 1), queda, sizeof queda),
		con_puntos((int)s->initial, habia, sizeof habia));
	return 1;
}

static void hud_panel_fuente(const play_game *g, ee_framebuffer *fb, const hud_geo *geo, int fuente)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_sk_source *s = &m->sources[fuente];
	const hud_zona *z = &geo->seleccion;
	int margen = hud_u(geo, 10), x = z->x + margen, w = z->w - 2 * margen, retrato = hud_u(geo, 38);
	int tx = x + retrato + hud_u(geo, 9), menor = hud_menor(geo), manos = 0, tipo, ve;
	char linea[96];
	size_t i;

	tipo = s->resource_type >= EE_RESOURCE_FOOD && s->resource_type <= EE_RESOURCE_IRON ?
		(int)s->resource_type : EE_RESOURCE_FOOD;
	hud_redondo(fb, x, z->y + margen, retrato, retrato, hud_u(geo, 7), hud_color_recurso[tipo], 60);
	hud_icono_recurso(fb, x + hud_u(geo, 7), z->y + margen + hud_u(geo, 7), retrato - 2 * hud_u(geo, 7),
		tipo);
	hud_texto_corto(fb, tx, z->y + hud_u(geo, 11), hud_titulo(geo), 1, HUD_TEXTO, nombre_fuente(m, s),
		x + w - tx);
	ve = texto_queda(m, s, linea, sizeof linea);
	if (ve)
		hud_barra(fb, tx, z->y + hud_u(geo, 28), x + w - tx, hud_max(hud_u(geo, 6), 4),
			hud_milesimas(s->remaining, s->initial), 1000, hud_color_recurso[tipo]);
	hud_texto_corto(fb, tx, z->y + hud_u(geo, 39), menor, 0, ve ? HUD_TEXTO : HUD_TENUE, linea,
		x + w - tx);
	for (i = 0; i < m->n_entities; i++)
		manos += m->entities[i].alive && m->entities[i].team == mi_equipo &&
			m->entities[i].state == EE_SK_GATHER && m->entities[i].source == fuente;
	snprintf(linea, sizeof linea, "%s: %d de %d", s->object_id == EE_FISH_ID ? "Tus pesqueros" :
		"Tus ciudadanos", manos, ee_sk_source_slots(m, mi_equipo, fuente));
	hud_texto_corto(fb, x, z->y + hud_u(geo, 62), hud_cuerpo(geo), 0, HUD_SUAVE, linea, w);
	hud_texto_corto(fb, x, z->y + hud_u(geo, 82), menor, 0, HUD_TENUE,
		s->object_id == EE_FISH_ID ? "Pesquero y clic derecho aqu\xed" :
		"Ciudadano y clic derecho aqu\xed", w);
}

static const char *hud_que_es(const ee_sk_match *m, uint32_t tipo);

/* Lo que se ve de una unidad o un edificio de otro jugador: de quien es, su vida y sus
 * estadisticas, con sus mejoras. Lo que hace, encarga o lleva dentro no se cuenta. */
static void hud_panel_ajeno(const play_game *g, ee_framebuffer *fb, const hud_geo *geo, int cual)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_sk_entity *e = &m->entities[cual];
	const hud_zona *z = &geo->seleccion;
	int margen = hud_u(geo, 10), x = z->x + margen, w = z->w - 2 * margen, retrato = hud_u(geo, 38);
	int tx = x + retrato + hud_u(geo, 9), menor = hud_menor(geo), r = hud_u(geo, 7), ancho, medio;
	uint32_t color = color_de_equipo(g, e->team);
	const char *que = hud_que_es(m, e->type_id);
	char dueno[64], linea[160];
	ee_sk_stats stats;

	hud_redondo(fb, x, z->y + margen, retrato, retrato, r, color, 60);
	if (!hud_miniatura(g, fb, e->type_id, x, z->y + margen, retrato, retrato, r, 0))
		hud_icono(fb, x + r, z->y + margen + r, retrato - 2 * r,
			hud_icono_objeto(e->type_id, e->building), color);
	hud_contorno(fb, x, z->y + margen, retrato, retrato, r, hud_max(hud_u(geo, 2), 1), color, 255);
	hud_texto_corto(fb, tx, z->y + hud_u(geo, 11), hud_titulo(geo), 1, HUD_TEXTO,
		hud_nombre_objeto(m, e->type_id), x + w - tx);
	hud_barra(fb, tx, z->y + hud_u(geo, 28), x + w - tx, hud_max(hud_u(geo, 6), 4),
		hud_milesimas(e->hp, e->max_hp), 1000, hud_color_vida(e->hp, e->max_hp));
	snprintf(linea, sizeof linea, "%d / %d", hud_max((int)e->hp, 1), (int)e->max_hp);
	medio = hud_texto(fb, tx, z->y + hud_u(geo, 39), menor, 0, HUD_SUAVE, linea) + hud_u(geo, 8);
	ancho = hud_min(hud_ancho_texto(que, menor, 0), x + w - medio);
	if (ancho > 0 && strcmp(que, hud_nombre_objeto(m, e->type_id)))
		hud_texto_corto(fb, x + w - ancho, z->y + hud_u(geo, 39), menor, 0, HUD_TENUE, que, ancho + 1);
	nombre_de_jugador(g, e->team, dueno, sizeof dueno);
	snprintf(linea, sizeof linea, "%s: %s", ee_sk_enemigos(m, mi_equipo, e->team) ? "Enemigo" :
		ee_sk_aliados(m, mi_equipo, e->team) ? "Aliado" : "Neutral", dueno);
	hud_texto_corto(fb, x, z->y + hud_u(geo, 53), menor, 1, color, linea, w);
	if (e->building) {
		ee_sk_stats_team(m, e->team, e->type_id, 1, &stats);
		if (e->under_construction)
			snprintf(linea, sizeof linea, "En obras: %d %%",
				hud_milesimas(e->build_total - e->build_left, e->build_total) / 10);
		else
			texto_armas(m, e->team, e->type_id, &stats, linea, sizeof linea);
		hud_texto_corto(fb, x, z->y + hud_u(geo, 71), menor, 0, HUD_SUAVE, linea, w);
	}
	if (m->economy)
		hud_casillas_mejora(g, fb, geo, e->team, e->type_id, e->building);
}

static void hud_panel_seleccion(const play_game *g, ee_framebuffer *fb, const hud_geo *geo)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_sk_entity *sel = NULL;
	const hud_zona *z = &geo->seleccion;
	int margen = hud_u(geo, 10), x = z->x + margen, w = z->w - 2 * margen;
	int menor = hud_menor(geo), cuerpo = hud_cuerpo(geo), n = 0, tx, retrato, dentro, medio;
	int base, fila = 62; /* la primera linea de un edificio */
	const ee_sk_cola *cola;
	float falta;
	char linea[160];
	hud_zona boton;
	size_t i;

	hud_panel(fb, &geo->ficha, hud_u(geo, 8));
	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].team == mi_equipo && m->entities[i].selected) {
			n++;
			if (!sel)
				sel = &m->entities[i];
		}
	if (n > 1) {
		hud_seleccion_varias(g, fb, geo, n);
		return;
	}
	if (!sel && ajeno_elegido(g) >= 0) {
		hud_panel_ajeno(g, fb, geo, ajeno_elegido(g));
		return;
	}
	if (!sel && recurso_elegido(g) >= 0) {
		hud_panel_fuente(g, fb, geo, recurso_elegido(g));
		return;
	}
	if (!sel) {
		hud_texto(fb, x, z->y + margen, cuerpo, 1, HUD_SUAVE, "Nada seleccionado");
		n = hud_resumen_colas(m, mi_equipo, &dentro, &falta);
		if (n)
			snprintf(linea, sizeof linea, "Entrenando: %d en %d %s", n, dentro,
				dentro == 1 ? "edificio" : "edificios");
		hud_texto_corto(fb, x, z->y + hud_u(geo, 36), menor, 0, n ? HUD_SUAVE : HUD_TENUE,
			n ? linea : "Clic o recuadro: seleccionar", w);
		hud_texto_corto(fb, x, z->y + hud_u(geo, 54), menor, 0, HUD_TENUE,
			"Clic derecho: dar \xf3rdenes", w);
		hud_texto_corto(fb, x, z->y + hud_u(geo, 72), menor, 0, HUD_TENUE,
			fichas_modo() == FICHAS_CON_ALT ?
			"A: todas   Alt: ver descripci\xf3n" : "A: todas   Ctrl+cifra: grupo", w);
		n = hud_parados(g);
		snprintf(linea, sizeof linea, "D: ciudadano parado (%d)", n);
		hud_texto_corto(fb, x, z->y + hud_u(geo, 90), menor, 0, n ? HUD_ACENTO : HUD_TENUE,
			linea, w);
		return;
	}

	cola = ee_sk_queue_of(m, (int)(sel - m->entities));
	retrato = hud_u(geo, 38);
	hud_redondo(fb, x, z->y + margen, retrato, retrato, hud_u(geo, 7), HUD_PROPIO, 60);
	if (!hud_miniatura(g, fb, sel->type_id, x, z->y + margen, retrato, retrato, hud_u(geo, 7), 0))
		hud_icono(fb, x + hud_u(geo, 7), z->y + margen + hud_u(geo, 7), retrato - 2 * hud_u(geo, 7),
		hud_icono_objeto(sel->type_id, sel->building), 0xbcdcffu);
	tx = x + retrato + hud_u(geo, 9);
	hud_texto_corto(fb, tx, z->y + hud_u(geo, 11), hud_titulo(geo), 1, HUD_TEXTO,
		campana_nombre(g, sel->team, sel->type_id), x + w - tx - (zona_actitud(g, geo, &boton) ?
		boton.w + hud_u(geo, 4) : 0));
	hud_casilla_actitud(g, fb, geo);
	hud_barra(fb, tx, z->y + hud_u(geo, 28), x + w - tx, hud_max(hud_u(geo, 6), 4),
		hud_milesimas(sel->hp, sel->max_hp), 1000, hud_color_vida(sel->hp, sel->max_hp));
	/* una entidad viva nunca se muestra con cero puntos */
	snprintf(linea, sizeof linea, "%d / %d", hud_max((int)sel->hp, 1), (int)sel->max_hp);
	medio = hud_texto(fb, tx, z->y + hud_u(geo, 39), menor, 0, HUD_SUAVE, linea) + hud_u(geo, 8);
	if (!sel->building)
		hud_puntos_familia(g, fb, geo, sel->type_id, x, z->y + margen, retrato);
	base = ee_sk_is_air_base(m, (int)(sel - m->entities));
	if (base) {
		hud_casillas_hangar(g, fb, geo, (int)(sel - m->entities));
		fila = HUD_COLA_BASE + 2;
	}

	if (sel->building && sel->under_construction) {
		int hecho = hud_milesimas(sel->build_total - sel->build_left, sel->build_total);

		int manos = 0;
		size_t k;

		for (k = 0; k < m->n_entities; k++)
			manos += m->entities[k].alive && m->entities[k].state == EE_SK_BUILD &&
				m->entities[k].build_site >= 0 && &m->entities[m->entities[k].build_site] == sel;
		if (manos)
			snprintf(linea, sizeof linea, "En obras: %d %%, %d %s", hecho / 10, manos,
				manos == 1 ? "ciudadano" : "ciudadanos");
		else
			snprintf(linea, sizeof linea, "En obras: %d %%, sin ciudadanos", hecho / 10);
		hud_texto(fb, x, z->y + hud_u(geo, 62), cuerpo, 0, HUD_TEXTO, linea);
		hud_barra(fb, x, z->y + hud_u(geo, 78), w, hud_max(hud_u(geo, 5), 4), hecho, 1000,
			HUD_ACENTO);
		snprintf(linea, sizeof linea, "Supr: cancelar (devuelve el %d %%)",
			(1000 - hecho) / 10);
		hud_texto_corto(fb, x, z->y + hud_u(geo, 90), menor, 0, HUD_TENUE, linea, w);
	} else if (sel->type_id == EE_SK_FARM_ID) {
		int trabaja = sel->source >= 0 && ee_sk_source_workers(m, sel->source) > 0;

		hud_texto_corto(fb, x, z->y + hud_u(geo, 62), cuerpo, 0,
			trabaja ? HUD_TEXTO : HUD_ACENTO, trabaja ? "La trabaja un ciudadano" :
			"Nadie la trabaja", w);
		hud_texto_corto(fb, x, z->y + hud_u(geo, 82), menor, 0, HUD_TENUE,
			"Ciudadano y clic derecho aqu\xed", w);
	} else if (sel->type_id == EE_SK_ROBOT_FARM_ID) {
		int decimas = (int)(600.0f * ee_sk_robot_farm_rate(m, sel->team) + 0.5f);

		hud_texto_corto(fb, x, z->y + hud_u(geo, 62), cuerpo, 0, HUD_TEXTO,
			"Trabaja sola, sin ciudadanos", w);
		snprintf(linea, sizeof linea, "%d,%d de comida por minuto", decimas / 10, decimas % 10);
		hud_texto_corto(fb, x, z->y + hud_u(geo, 82), menor, 0, HUD_SUAVE, linea, w);
	} else if (sel->grupo) {
		hud_texto_corto(fb, x, z->y + hud_u(geo, 62), cuerpo, 0,
			sel->bloqueada ? HUD_ROJO : HUD_TEXTO, sel->bloqueada ?
			"Bloqueada: no pasa nadie" : "Se abre a los tuyos", w);
		hud_texto_corto(fb, x, z->y + hud_u(geo, 82), menor, 0, HUD_TENUE,
			sel->bloqueada ? "M: desbloquear" : "M: bloquear", w);
	} else if (sel->building) {
		if ((!cola || ee_sk_disabled(sel)) && texto_poder(m, sel, linea, sizeof linea))
			hud_texto_corto(fb, x, z->y + hud_u(geo, fila), cuerpo, 0,
				ee_sk_disabled(sel) || sel->fuego > 0.0f ? HUD_ROJO : HUD_TEXTO, linea, w);
		else if (cola)
			hud_cola(g, fb, geo, cola, x, z->y + hud_u(geo, base ? HUD_COLA_BASE : HUD_COLA), w);
		else if (sel == hud_edificio_elegido(g) && !hud_entrena(g)) {
			ee_sk_stats stats;

			/* las torres y demas defensas */
			ee_sk_stats_team(m, mi_equipo, sel->type_id, 1, &stats);
			maravillas_hace(m, sel->type_id, linea, sizeof linea);
			hud_texto_corto(fb, x, z->y + hud_u(geo, 62), menor, 0, HUD_VERDE, linea, w);
			if (stats.golpe > 0.0f) {
				texto_armas(m, mi_equipo, sel->type_id, &stats, linea, sizeof linea);
				hud_texto_corto(fb, x, z->y + hud_u(geo, 62), menor, 0, HUD_SUAVE, linea, w);
			}
		} else {
			hud_texto(fb, x, z->y + hud_u(geo, fila), cuerpo, 0, HUD_TENUE, "Cola vac\xed" "a");
		}
		if (base && !cola)
			hud_texto_corto(fb, x, z->y + hud_u(geo, 92), menor, 0, HUD_TENUE,
				"Clic: salen   Derecho: punto de reuni\xf3n", w);
		if (!cola && ee_sk_morale_radius(m, sel->type_id) > 0.0f) {
			snprintf(linea, sizeof linea, "Moral %d de %d (casas cerca)",
				ee_sk_town_morale(m, (int)(sel - m->entities)),
				(int)ee_economy_get(m->economy, sel->type_id)->morale_max);
			hud_texto_corto(fb, x, z->y + hud_u(geo, 78), menor, 0, HUD_SUAVE, linea, w);
		}
		if (!cola) {
			texto_cura(m, mi_equipo, sel->type_id, linea, sizeof linea);
			hud_texto_corto(fb, x, z->y + hud_u(geo, 78), menor, 0, HUD_VERDE, linea, w);
		}
		dentro = sel->dentro + ee_sk_populate_room(m, (int)(sel - m->entities));
		if (ee_sk_is_shelter(sel)) {
			char carga[2][160];

			(void)lineas_barco(m, sel, carga);
			hud_texto_corto(fb, x, z->y + hud_u(geo, 62), cuerpo, 0, HUD_TEXTO, carga[0], w);
			hud_texto_corto(fb, x, z->y + hud_u(geo, 94), menor, 0, HUD_SUAVE, carga[1], w);
		} else if (!cola && dentro > 0) {
			snprintf(linea, sizeof linea, "Dentro %d de %d (H)   Dep\xf3sito +%d %%", sel->dentro,
				dentro, (int)(100.0f * ee_sk_deposit_bonus(m, (int)(sel - m->entities)) + 0.5f));
			hud_texto_corto(fb, x, z->y + hud_u(geo, 94), menor, 0, HUD_SUAVE, linea, w);
		}
	} else if (ee_sk_is_factory_ship(sel) && cola) {
		hud_cola(g, fb, geo, cola, x, z->y + hud_u(geo, HUD_COLA_BASE), w);
	} else if (ee_sk_is_merchant(sel)) {
		hud_mercante(g, fb, geo, sel, x, w);
	} else {
		hud_unidad(g, fb, geo, sel, x, w, medio);
	}
}

/* ---------------------------------------------------- tarjeta de ordenes */

/* Teclas de las casillas de edificio, en el orden de la tarjeta. Valen en cualquier
 * pagina. La coma, el punto, la enie y el apostrofo, porque no quedan letras; en un teclado sin enie vale
 * el punto y coma. Las que pasan de aqui, que son maravillas y, en The Art of Conquest,
 * alguno de los ultimos, van sin tecla. */
const char hud_tecla_edificio[] = "ZXCVBGJTNMSKFLOU,.\xd1'\xc7<[";

int hud_tecla_en_minuscula(int tecla)
{
	tecla &= 0xff; /* la enie y la cedilla, con signo en un char, son negativas */
	return (tecla >= 'A' && tecla <= 'Z') || tecla == 0xd1 || tecla == 0xc7 ?
		tecla + 'a' - 'A' : tecla;
}

static uint32_t hud_objeto_casilla(const play_game *g, int casilla)
{
	uint32_t ids[EE_SK_ROSTER_MAX];
	size_t n;

	if (casilla <= EE_PLAY_CASILLA_EDIFICIO) {
		n = hud_lista_edificios(g, ids);
		casilla = EE_PLAY_CASILLA_EDIFICIO - casilla;
	} else if (casilla <= EE_PLAY_CASILLA_ELIGE) {
		return hud_tipo_elige(g, EE_PLAY_CASILLA_ELIGE - casilla);
	} else {
		n = hud_unidades_pagina(g, ids);
	}
	return casilla >= 0 && (size_t)casilla < n ? ids[casilla] : 0;
}

/* Tecla de la casilla, o una cadena vacia si no tiene. Las cifras solo encolan con un
 * edificio que entrene seleccionado, y si no son de un grupo guardado. */
static void hud_tecla_casilla(const play_game *g, int casilla, char tecla[4])
{
	int k = EE_PLAY_CASILLA_EDIFICIO - casilla;

	tecla[0] = tecla[1] = '\0';
	if (casilla == EE_PLAY_CASILLA_EPOCA)
		tecla[0] = 'E';
	else if (casilla == EE_PLAY_CASILLA_INVESTIGA)
		tecla[0] = 'I';
	else if (casilla == EE_PLAY_CASILLA_PAGINA)
		memcpy(tecla, "Tab", 4);
	else if (tecla_de_orden(casilla))
		tecla[0] = tecla_de_orden(casilla);
	else if (casilla >= 0 && casilla < 10 && hud_entrena(g) &&
			!cuantos_del_grupo(g, (casilla + 1) % 10, NULL, NULL))
		tecla[0] = (char)('0' + (casilla + 1) % 10); /* la decima va con el 0 */
	else if (k >= 0 && k < (int)strlen(hud_tecla_edificio))
		tecla[0] = hud_tecla_edificio[k];
}

int hud_encima(const play_game *g, const hud_zona *z)
{
	return g->raton_dentro && !g->arrastra_minimapa &&
		g->recuadro != EE_PLAY_RECUADRO_ABIERTO && hud_dentro(z, g->raton_x, g->raton_y);
}

static void hud_casilla(const play_game *g, ee_framebuffer *fb, const hud_geo *geo, int casilla)
{
	const ee_sk_match *m = &g->skirmish;
	int orden = tecla_de_orden(casilla) != '\0';
	uint32_t id = religion_es_casilla(casilla) ? religion_boton(g, casilla) :
		casilla == EE_PLAY_CASILLA_EPOCA || orden ? 0 : hud_objeto_casilla(g, casilla);
	int elige = hud_es_elige(geo, casilla);
	int radio = hud_u(geo, 6), menor = hud_max(hud_u(geo, 7), 7), lado = hud_u(geo, 22);
	int estado, encima, pulsada, elegida, con_retrato, i, en_cola = 0;
	uint32_t fondo = HUD_RELLENO, trazo = HUD_TEXTO;
	char motivo[160], tecla[4];
	hud_zona z;

	if (!hud_zona_casilla(geo, casilla, &z))
		return;
	estado = estado_casilla(g, casilla, motivo, sizeof motivo);
	encima = hud_encima(g, &z);
	pulsada = encima && g->raton_pulsado;
	elegida = orden ? orden_elegida(g, casilla) : id && id == g->modo_construccion;
	if (casilla <= EE_PLAY_CASILLA_EDIFICIO || elige)
		trazo = 0xead3a8u;
	else if (casilla == EE_PLAY_CASILLA_EPOCA)
		trazo = HUD_ACENTO;
	if (estado == EE_PLAY_ORDEN_BLOQUEADA) {
		fondo = HUD_APAGADO;
		trazo = 0x566278u;
	} else if (estado != EE_PLAY_ORDEN_LISTA) {
		trazo = 0x8492a6u;
	}
	if (encima && !pulsada)
		fondo = estado == EE_PLAY_ORDEN_BLOQUEADA ? 0x212a38u : HUD_RELLENO_ALTO;
	else if (pulsada)
		fondo = 0x1c2430u;
	hud_redondo(fb, z.x, z.y, z.w, z.h, radio, fondo, 255);
	con_retrato = hud_miniatura(g, fb, id, z.x, z.y, z.w, z.h, radio,
		estado == EE_PLAY_ORDEN_BLOQUEADA ? 2 : estado != EE_PLAY_ORDEN_LISTA);
	if (con_retrato && pulsada)
		hud_redondo(fb, z.x, z.y, z.w, z.h, radio, HUD_FONDO, 90);
	if (elegida)
		hud_redondo(fb, z.x, z.y, z.w, z.h, radio, HUD_ACENTO, 70);
	if (elegida || encima)
		hud_contorno(fb, z.x, z.y, z.w, z.h, radio, elegida || pulsada ? 2 : 1,
			HUD_ACENTO, 255);
	if (orden && casilla != EE_PLAY_CASILLA_BAJA && !religion_es_casilla(casilla))
		hud_icono_recurso(fb, z.x + (z.w - lado) / 2 + hud_u(geo, 2), z.y + (z.h - lado) / 2 +
			hud_u(geo, 2) + (pulsada ? 1 : 0), lado, EE_PLAY_CASILLA_TRAE - casilla);
	else if (!con_retrato)
		hud_icono(fb, z.x + (z.w - lado) / 2 + hud_u(geo, 2), z.y + (z.h - lado) / 2 +
		hud_u(geo, 2) + (pulsada ? 1 : 0), lado, casilla == EE_PLAY_CASILLA_EPOCA ?
		ICONO_EPOCA : orden ? ICONO_BAJAR : hud_icono_objeto(id, elige || casilla <= EE_PLAY_CASILLA_EDIFICIO), trazo);
	hud_tecla_casilla(g, casilla, tecla);
	if (casilla == EE_PLAY_CASILLA_EPOCA && m->avance[mi_equipo].en_curso)
		tecla[0] = '\0'; /* ahi va cuanto lleva */
	/* sobre el retrato, la tecla va en su propio recuadro */
	if (con_retrato && tecla[0])
		hud_redondo(fb, z.x + hud_u(geo, 2), z.y + hud_u(geo, 2), menor + hud_u(geo, 4),
			menor + hud_u(geo, 4), hud_u(geo, 3), HUD_FONDO, 190);
	/* la coma y el punto, al doble y apoyados abajo, para que se vean */
	i = tecla[0] == ',' || tecla[0] == '.';
	hud_texto(fb, z.x + hud_u(geo, 4), z.y + hud_u(geo, 4) - i * (menor + hud_u(geo, 2)),
		menor << i, 1, estado == EE_PLAY_ORDEN_BLOQUEADA ? HUD_TENUE : HUD_SUAVE, tecla);
	if (estado == EE_PLAY_ORDEN_BLOQUEADA)
		hud_icono(fb, z.x + z.w - hud_u(geo, 13), z.y + z.h - hud_u(geo, 13), hud_u(geo, 11),
			ICONO_CANDADO, HUD_SUAVE);
	else if (estado == EE_PLAY_ORDEN_SIN_RECURSOS)
		hud_redondo(fb, z.x + hud_u(geo, 8), z.y + z.h - hud_u(geo, 5), z.w - 2 * hud_u(geo, 8),
			hud_max(hud_u(geo, 2), 2), 1, HUD_ROJO, 255);
	if (casilla == EE_PLAY_CASILLA_EPOCA && m->avance[mi_equipo].en_curso) {
		char linea[16];

		snprintf(linea, sizeof linea, "%d %%", hud_avance_epoca(m) / 10);
		hud_texto_derecha(fb, z.x + z.w - hud_u(geo, 4), z.y + hud_u(geo, 4), menor, 1,
			HUD_ACENTO, linea);
		hud_barra(fb, z.x + hud_u(geo, 5), z.y + z.h - hud_u(geo, 7), z.w - 2 * hud_u(geo, 5),
			hud_max(hud_u(geo, 4), 3), hud_avance_epoca(m), 1000, HUD_ACENTO);
	}
	/* cuantas hay encargadas en los edificios seleccionados, o cuantos edificios hay */
	for (i = 0; casilla >= 0 && i < (int)m->n_colas; i++)
		if (m->colas[i].equipo == mi_equipo && m->entities[m->colas[i].edificio].selected)
			en_cola += hud_en_cola(&m->colas[i], id);
	if (elige)
		en_cola = hud_cuantos_edificios(m, id, -1, NULL);
	if (en_cola) {
		char linea[16];
		int w;

		snprintf(linea, sizeof linea, "%d", en_cola);
		w = hud_ancho_texto(linea, menor, 1) + hud_u(geo, 6);
		hud_redondo(fb, z.x + z.w - w - 1, z.y + 1, w, menor + hud_u(geo, 6), hud_u(geo, 5),
			HUD_ACENTO, 255);
		hud_texto(fb, z.x + z.w - w - 1 + hud_u(geo, 3), z.y + 1 + hud_u(geo, 3), menor, 1,
			HUD_FONDO, linea);
	}
}

static void hud_tarjeta_ordenes(const play_game *g, ee_framebuffer *fb, const hud_geo *geo)
{
	const ee_sk_entity *edificio = hud_edificio_elegido(g);
	int i, hasta, menor = hud_menor(geo), y = geo->tarjeta.y + hud_u(geo, 9);

	hud_panel(fb, &geo->tarjeta, hud_u(geo, 8));
	/* el titulo acaba donde empieza el boton de pagina */
	hasta = (geo->boton_siguiente.w ? geo->boton_siguiente.x : geo->boton_pagina.w ?
		geo->boton_pagina.x : geo->n_edificios ? geo->tarjeta.x + geo->tarjeta.w :
		geo->edificios_x) - geo->unidades_x - hud_u(geo, 6);
	if (geo->n_ordenes) {
		hud_texto_corto(fb, geo->unidades_x + 1, y, menor, 0, HUD_SUAVE,
			religion_es_casilla(geo->orden[0]) ? religion_titulo(geo->orden[0]) :
			geo->orden[0] == EE_PLAY_CASILLA_BAJA ? edificio && ee_sk_is_shelter(edificio) ?
			hud_nombre_objeto(&g->skirmish, edificio->type_id) : "Transporte" : "Qu\xe9 traer", hasta);
		hud_texto(fb, geo->edificios_x + 1, y, menor, 0, HUD_SUAVE, "\xc9poca");
	} else if (!geo->n_edificios) {
		hud_texto_corto(fb, geo->unidades_x + 1, y, menor, 0, HUD_SUAVE, geo->n_unidades ?
			hud_nombre_objeto(&g->skirmish, edificio->type_id) : geo->n_elige ?
			"Elige d\xf3nde entrenar" : "Nada que entrene unidades", hasta);
		hud_texto(fb, geo->edificios_x + 1, y, menor, 0, HUD_SUAVE, "\xc9poca");
	} else {
		hud_texto_corto(fb, geo->edificios_x + 1, y, menor, 0, HUD_SUAVE,
			"Edificios y \xe9poca", hasta);
	}
	if (geo->boton_pagina.w) {
		const hud_zona *b = &geo->boton_pagina;
		int encima = hud_encima(g, b), ty = b->y + (b->h - menor) / 2;
		char linea[24];

		hud_redondo(fb, b->x, b->y, b->w, b->h, hud_u(geo, 5),
			encima && !g->raton_pulsado ? HUD_RELLENO_ALTO : HUD_RELLENO, 255);
		if (encima)
			hud_contorno(fb, b->x, b->y, b->w, b->h, hud_u(geo, 5), 1, HUD_ACENTO, 255);
		hud_texto(fb, b->x + hud_u(geo, 6), ty, menor, 1, HUD_SUAVE, "Tab");
		snprintf(linea, sizeof linea, "%d/%d", geo->pagina + 1, geo->paginas);
		hud_texto_derecha(fb, b->x + b->w - hud_u(geo, 6), ty, menor, 1, HUD_ACENTO, linea);
	}
	if (geo->boton_siguiente.w) {
		const hud_zona *b = &geo->boton_siguiente;
		int encima = hud_encima(g, b), puesto, total;
		char linea[24];

		total = hud_cuantos_edificios(&g->skirmish, edificio->type_id, hud_edificio(g), &puesto);
		hud_redondo(fb, b->x, b->y, b->w, b->h, hud_u(geo, 5),
			encima && !g->raton_pulsado ? HUD_RELLENO_ALTO : HUD_RELLENO, 255);
		if (encima)
			hud_contorno(fb, b->x, b->y, b->w, b->h, hud_u(geo, 5), 1, HUD_ACENTO, 255);
		snprintf(linea, sizeof linea, "%d/%d >", puesto, total);
		hud_texto(fb, b->x + (b->w - hud_ancho_texto(linea, menor, 1)) / 2,
			b->y + (b->h - menor) / 2, menor, 1, HUD_ACENTO, linea);
	}
	for (i = 0; i < geo->n_unidades; i++)
		hud_casilla(g, fb, geo, i);
	for (i = 0; i < geo->n_elige; i++)
		hud_casilla(g, fb, geo, EE_PLAY_CASILLA_ELIGE - i);
	for (i = 0; i < geo->n_ordenes; i++)
		hud_casilla(g, fb, geo, geo->orden[i]);
	for (i = geo->primer_edificio; i < geo->primer_edificio + geo->n_edificios; i++)
		hud_casilla(g, fb, geo, EE_PLAY_CASILLA_EDIFICIO - i);
	hud_casilla(g, fb, geo, EE_PLAY_CASILLA_EPOCA);
}

static void hud_boton_investiga(const play_game *g, ee_framebuffer *fb, const hud_geo *geo)
{
	const hud_zona *z = &geo->boton_investiga;
	int encima = hud_encima(g, z), lado = hud_u(geo, 15), menor = hud_menor(geo);

	hud_redondo(fb, z->x, z->y, z->w, z->h, hud_u(geo, 5),
		encima && !g->raton_pulsado ? HUD_RELLENO_ALTO : HUD_RELLENO, 255);
	if (g->modo_investigacion)
		hud_redondo(fb, z->x, z->y, z->w, z->h, hud_u(geo, 5), HUD_ACENTO, 70);
	if (encima)
		hud_contorno(fb, z->x, z->y, z->w, z->h, hud_u(geo, 5), 1, HUD_ACENTO, 255);
	hud_icono(fb, z->x + hud_u(geo, 6), z->y + (z->h - lado) / 2, lado, ICONO_MATRAZ,
		g->modo_investigacion ? HUD_ACENTO : HUD_TEXTO);
	hud_texto(fb, z->x + hud_u(geo, 28), z->y + (z->h - menor) / 2, menor, 1, HUD_SUAVE, "I");
}

/* -------------------------------------------------------- ficha de ayuda */

/* Coste con iconos; lo que no se puede pagar va en rojo. Sin `fb` solo mide.
 * Devuelve la x donde acaba. */
static int hud_coste(ee_framebuffer *fb, const hud_geo *geo, int x, int y, int alto,
		const float *coste, const float *reserva)
{
	int icono = alto + hud_u(geo, 5), i, hay = 0;
	char linea[32];

	for (i = EE_RESOURCE_FOOD; i <= EE_RESOURCE_IRON; i++) {
		if (!(coste[i] > 0.0f))
			continue;
		if (hay)
			x += hud_u(geo, 9);
		if (fb)
			hud_icono_recurso(fb, x, y - (icono - alto) / 2, icono, i);
		snprintf(linea, sizeof linea, "%.0f", coste[i]);
		x = hud_texto(fb, x + icono + hud_u(geo, 3), y, alto, 1,
			reserva && reserva[i] < coste[i] ? HUD_ROJO : HUD_TEXTO, linea);
		hay = 1;
	}
	if (!hay)
		x = hud_texto(fb, x, y, alto, 1, HUD_VERDE, "Gratis");
	return x;
}

#define HUD_AYUDA_LINEAS 6

typedef struct {
	char titulo[96], tecla[4];
	int con_coste;
	float coste[7];
	float tiempo;
	char linea[HUD_AYUDA_LINEAS][192];
	uint32_t color[HUD_AYUDA_LINEAS];
	int n;
	unsigned blancos; /* EE_SK_A_*: a que ataca, con sus iconos */
	int en_el_mundo;  /* la ficha va junto al raton */
} hud_ayuda;

static void ayuda_linea(hud_ayuda *a, uint32_t color, const char *texto)
{
	if (a->n >= HUD_AYUDA_LINEAS || !texto[0])
		return;
	snprintf(a->linea[a->n], sizeof a->linea[0], "%s", texto);
	a->color[a->n++] = color;
}

static void ayuda_zona(const ee_sk_match *m, int equipo, uint32_t id, hud_ayuda *a)
{
	ee_sk_zona zona;
	char entero[16], borde[16], texto[128];

	if (!ee_sk_area(m, equipo, id, &zona) || zona.borde < 0.25f)
		return;
	texto_medida(zona.entero, entero, sizeof entero);
	texto_medida(zona.borde, borde, sizeof borde);
	if (zona.borde > zona.entero)
		snprintf(texto, sizeof texto, "Daño en zona: entero hasta %s y menos hasta %s", entero, borde);
	else
		snprintf(texto, sizeof texto, "Daño en zona: entero hasta %s", entero);
	ayuda_linea(a, HUD_ACENTO, texto);
}

/* Los grupos a los que se puede atacar, en el orden en que salen. */
static const struct {
	unsigned grupo;
	int icono;
	uint32_t color;
	const char *nombre;
} hud_blancos[] = {
	{ EE_SK_A_TIERRA, ICONO_PERSONA, 0x8fc46au, "Tierra" },
	{ EE_SK_A_EDIFICIOS, ICONO_EDIFICIO, 0xc9a27au, "Edificios" },
	{ EE_SK_A_BARCOS, ICONO_BARCO, 0x5fa8f0u, "Barcos" },
	{ EE_SK_A_SUBMARINOS, ICONO_BAJAR, 0x4fc3c9u, "Submarinos" },
	{ EE_SK_A_AVIONES, ICONO_AVION, 0xf5b84bu, "Aviones" },
	{ EE_SK_A_HELICOPTEROS, ICONO_HELICOPTERO, 0xf0905fu, "Helic\xf3pteros" }
};
#define HUD_BLANCOS ((int)(sizeof hud_blancos / sizeof hud_blancos[0]))
#define HUD_ALTO_BLANCOS 20

/* Iconos de a que ataca. Sin `fb` solo mide. Devuelve la x donde acaba. */
static int hud_pinta_blancos(ee_framebuffer *fb, const hud_geo *geo, int x, int y, int alto,
		unsigned blancos)
{
	int icono = alto + hud_u(geo, 5), i, hay = 0;

	x = hud_texto(fb, x, y, alto, 0, HUD_SUAVE, "Ataca a");
	for (i = 0; i < HUD_BLANCOS; i++) {
		if (!(blancos & hud_blancos[i].grupo))
			continue;
		x += hud_u(geo, hay ? 9 : 7);
		if (fb)
			hud_icono(fb, x, y - (icono - alto) / 2, icono, hud_blancos[i].icono,
				hud_blancos[i].color);
		x = hud_texto(fb, x + icono + hud_u(geo, 3), y, alto, 1, hud_blancos[i].color,
			hud_blancos[i].nombre);
		hay = 1;
	}
	return x;
}

/* Contra que pega mas y menos, por familias de dbfamily.dat. */
static void texto_ventajas(const ee_sk_match *m, uint32_t tipo, char *buena, char *floja, size_t n)
{
	static const struct {
		uint32_t familia;
		const char *nombre;
	} familias[] = {
		{ 13, "espadas" }, { 40, "lanzas" }, { 29, "arqueros" }, { 10, "jabalinas" },
		{ 12, "fusileros" }, { 38, "ametralladoras" }, { 15, "caballer\xed" "a" },
		{ 14, "arqueros a caballo" }, { 48, "elefantes" }, { 31, "asedio" },
		{ 53, "artiller\xed" "a" }, { 2, "tanques" }, { 4, "anticarros" }, { 32, "antia\xe9reos" },
		{ 27, "robots" }, { 36, "ciudadanos" }, { 3, "edificios" }, { 37, "torres" },
		{ 44, "murallas" }, { 9, "fragatas" }, { 21, "acorazados" }, { 47, "galeras" },
		{ 7, "submarinos" }, { 5, "cazas" }, { 20, "bombarderos" }, { 16, "helic\xf3pteros" }
	};
	enum { CUANTAS = sizeof familias / sizeof familias[0] };
	const ee_economy_object *a = m->economy ? ee_economy_get(m->economy, tipo) : NULL;
	char *donde[2];
	float por[CUANTAS];
	int k, i, cual;

	buena[0] = floja[0] = '\0';
	if (!a || !(a->attack > 0.0f) || !m->economy->multipliers)
		return;
	for (i = 0; i < (int)CUANTAS; i++) {
		ee_economy_object blanco;

		memset(&blanco, 0, sizeof blanco);
		blanco.family = familias[i].familia;
		por[i] = ee_sk_attack_factor(m->economy, a, &blanco);
	}
	donde[0] = buena;
	donde[1] = floja;
	for (cual = 0; cual < 2; cual++)
		for (k = 0; k < 3; k++) {
			int mejor = -1;
			size_t van = strlen(donde[cual]);

			for (i = 0; i < (int)CUANTAS; i++)
				if (cual ? por[i] > 0.0f && por[i] <= 0.5f && (mejor < 0 || por[i] < por[mejor]) :
					por[i] >= 1.4f && (mejor < 0 || por[i] > por[mejor]))
					mejor = i;
			if (mejor < 0)
				break;
			snprintf(donde[cual] + van, n - van, "%s%s", van ? ", " : cual ? "Floja contra " :
				"Buena contra ", familias[mejor].nombre);
			por[mejor] = 1.0f; /* ya dicha */
		}
}

/* Que es, en pocas palabras. */
static const char *hud_que_es(const ee_sk_match *m, uint32_t tipo)
{
	static const char *const familia[] = {
		NULL, NULL, "Tanque", NULL, "Artiller\xed" "a anticarro", "Avi\xf3n de caza", "Sacerdote",
		"Submarino", "H\xe9roe", "Fragata", "Infanter\xed" "a con jabalina", "M\xe1quina",
		"Infanter\xed" "a con fusil", "Infanter\xed" "a de choque", "Arqueros a caballo",
		"Caballer\xed" "a", "Helic\xf3ptero", "Animal", NULL, "Caballer\xed" "a pesada", "Bombardero",
		"Acorazado", NULL, "Infanter\xed" "a", "Avi\xf3n de portaaviones", "Robot", "Robot", "Robot",
		"Robot", "Arquero", "Ariete", "M\xe1quina de asedio", "Antia\xe9reo", "Robot",
		"Tanque pesado", NULL, "Ciudadano", NULL, "Ametralladora", "Artiller\xed" "a de campa\xf1" "a",
		"Infanter\xed" "a con lanza", "Caballer\xed" "a con lanza", "Bombardero at\xf3mico",
		"Robot submarino", NULL, "Infanter\xed" "a", NULL, "Galera", "Elefante de guerra",
		"Elefante con arqueros", "Portaaviones", NULL, "Infanter\xed" "a de \xe9lite",
		"Artiller\xed" "a", "Arqueros a caballo", NULL, "Nave espacial", "Caza espacial",
		"Corbeta espacial"
	};
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, tipo) : NULL;

	return o && o->family < sizeof familia / sizeof familia[0] && familia[o->family] ?
		familia[o->family] : "";
}

/* Lo que comparten la ficha de entrenar una unidad y la de tenerla delante. */
static void ayuda_unidad(const ee_sk_match *m, uint32_t tipo, hud_ayuda *a)
{
	char buena[192], floja[192];

	a->blancos = ee_sk_targets(m, tipo);
	if (!a->blancos)
		ayuda_linea(a, HUD_TENUE, "No ataca");
	texto_ventajas(m, tipo, buena, floja, sizeof buena);
	ayuda_linea(a, HUD_VERDE, buena);
	ayuda_linea(a, HUD_TENUE, floja);
}

/* Ficha de la unidad `i`, que esta en el mapa. */
static void ayuda_entidad(const play_game *g, int i, hud_ayuda *a)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_sk_entity *e = &m->entities[i];
	const char *que = hud_que_es(m, e->type_id);
	char texto[192];
	ee_sk_stats stats;
	int alcance, n;

	a->en_el_mundo = 1;
	snprintf(a->titulo, sizeof a->titulo, "%s", campana_nombre(g, e->team, e->type_id));
	n = snprintf(texto, sizeof texto, "%s%s%s", que, que[0] ? ", " : "", e->team == mi_equipo ? "tuya" :
		ee_sk_enemigos(m, mi_equipo, e->team) ? "enemiga" : ee_sk_aliados(m, mi_equipo, e->team) ? "aliada" :
		"neutral");
	if (e->team != mi_equipo && (jugadores_del_mapa(g) || g->en_red)) {
		char dueno[48];

		nombre_de_jugador(g, e->team, dueno, sizeof dueno);
		snprintf(texto + n, sizeof texto - (size_t)n, ", de %s", dueno);
	} else if (e->team != mi_equipo && m->n_jugadores > 2) {
		snprintf(texto + n, sizeof texto - (size_t)n, ", del jugador %d", e->team + 1);
	}
	texto[0] = (char)(texto[0] >= 'a' && texto[0] <= 'z' ? texto[0] - 'a' + 'A' : texto[0]);
	ayuda_linea(a, e->team == mi_equipo ? HUD_PROPIO : m->n_jugadores > 2 || jugadores_del_mapa(g) || g->en_red ?
		color_de_equipo(g, e->team) : HUD_ROJO, texto);
	ee_sk_stats_team(m, e->team, e->type_id, 0, &stats);
	alcance = (int)(stats.alcance_juego * 10.0f + 0.5f);
	n = snprintf(texto, sizeof texto, "Vida %d de %d", (int)(e->hp + 0.999f), (int)e->max_hp);
	if (stats.golpe > 0.0f)
		snprintf(texto + n, sizeof texto - (size_t)n, "   Ataque %d   Alcance %d,%d",
			(int)stats.golpe, alcance / 10, alcance % 10);
	ayuda_linea(a, HUD_SUAVE, texto);
	ayuda_zona(m, e->team, e->type_id, a);
	texto_cura(m, e->team, e->type_id, texto, sizeof texto);
	ayuda_linea(a, HUD_VERDE, texto);
	ayuda_unidad(m, e->type_id, a);
}

/* Los que estan en ese recurso ahora, tambien si van o vuelven del deposito: ciudadanos en
 * `gente` y pesqueros en `barcos`. */
void hud_recogen(const play_game *g, int recurso, int *gente, int *barcos)
{
	const ee_sk_match *m = &g->skirmish;
	size_t i;

	*gente = *barcos = 0;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		uint32_t cual;

		if (!e->alive || e->team != mi_equipo || e->state != EE_SK_GATHER)
			continue;
		if (e->de_vuelta && e->carga > 0.0f)
			cual = e->carga_tipo;
		else if (e->source >= 0 && (size_t)e->source < m->n_sources)
			cual = m->sources[e->source].resource_type;
		else
			continue;
		if (cual == (uint32_t)recurso)
			++*(ee_sk_is_vessel(m, e) ? barcos : gente);
	}
}

/* Lo que hay que dejar quieto el raton sobre una unidad para que salga su ficha. */
#define HUD_ESPERA_FICHA 350u

/* Ficha de la casilla: nombre, coste, tiempo, datos de la regla y, si no se
 * puede, el motivo. */
static void ayuda_casilla(const play_game *g, int casilla, hud_ayuda *a)
{
	const ee_sk_match *m = &g->skirmish;
	char texto[192];
	int estado;

	hud_tecla_casilla(g, casilla, a->tecla);
	if (casilla == EE_PLAY_CASILLA_INVESTIGA) {
		snprintf(a->titulo, sizeof a->titulo, "Investigaci\xf3n");
		if (m->research_len[mi_equipo] > 0) {
			char nombre[96];

			tec_nombre(m, m->research_queue[mi_equipo][0], nombre, sizeof nombre);
			snprintf(texto, sizeof texto, "En curso: %.80s (%d s)", nombre,
				(int)(ee_sk_research_left(m, mi_equipo) + 0.999f));
			ayuda_linea(a, HUD_SUAVE, texto);
		}
	} else if (tecla_de_orden(casilla)) {
		char lineas[2][160];

		ayuda_orden(g, casilla, a->titulo, sizeof a->titulo, lineas);
		ayuda_linea(a, HUD_SUAVE, lineas[0]);
		ayuda_linea(a, HUD_TENUE, lineas[1]);
	} else if (casilla == EE_PLAY_CASILLA_PAGINA) {
		snprintf(a->titulo, sizeof a->titulo, "%s", hud_entrena(g) ? "M\xe1s unidades" :
			"M\xe1s edificios");
		return;
	} else if (casilla == EE_PLAY_CASILLA_SIGUIENTE) {
		snprintf(a->titulo, sizeof a->titulo, "Siguiente: %s",
			hud_nombre_objeto(m, m->entities[hud_edificio(g)].type_id));
		return;
	} else if (casilla <= EE_PLAY_CASILLA_ELIGE && casilla > EE_PLAY_CASILLA_EDIFICIO) {
		uint32_t id = hud_objeto_casilla(g, casilla);
		int total = hud_cuantos_edificios(m, id, -1, NULL), encargos = 0;
		size_t i;

		for (i = 0; i < m->n_colas; i++)
			if (m->colas[i].equipo == mi_equipo && m->entities[m->colas[i].edificio].type_id == id)
				encargos += m->colas[i].n;
		snprintf(a->titulo, sizeof a->titulo, "%s", hud_nombre_objeto(m, id));
		snprintf(texto, sizeof texto, "Tienes %d   Encargos: %d", total, encargos);
		ayuda_linea(a, HUD_SUAVE, texto);
		ayuda_linea(a, HUD_TENUE, total > 1 ? "Clic: ir a uno; doble clic: al siguiente" :
			"Clic: seleccionarlo");
		return;
	} else if (casilla == EE_PLAY_CASILLA_EPOCA) {
		if (ee_sk_epoch_costs(m, mi_equipo, a->coste) == 0) {
			snprintf(a->titulo, sizeof a->titulo, "Avanzar a %s",
				hud_etiqueta(ee_economy_epoch_name(m->epoch[mi_equipo] + 1)));
			a->con_coste = !m->avance[mi_equipo].en_curso; /* ya esta pagado */
			a->tiempo = ee_sk_epoch_time(m, mi_equipo);
			if (m->avance[mi_equipo].en_curso) {
				ayuda_linea(a, HUD_SUAVE, "Clic derecho: cancelar y recuperar el coste");
			} else {
				snprintf(texto, sizeof texto, "Edificios nuevos: %d de %d",
					hud_min(m->edificios_nuevos[mi_equipo], ee_sk_epoch_buildings(m, mi_equipo)),
					ee_sk_epoch_buildings(m, mi_equipo));
				ayuda_linea(a, HUD_SUAVE, texto);
				ayuda_linea(a, HUD_TENUE, "No cuentan casas, murallas, puertas, torres ni granjas");
			}
		} else {
			snprintf(a->titulo, sizeof a->titulo, "Avanzar de \xe9poca");
		}
	} else {
		uint32_t id = hud_objeto_casilla(g, casilla);
		const ee_sk_rule *rule = ee_sk_rule_of(m, id);

		snprintf(a->titulo, sizeof a->titulo, "%s", hud_nombre_objeto(m, id));
		if ((!rule || rule->building ? ee_sk_team_cost(m, mi_equipo, id, a->coste) :
			ee_sk_queue_cost(m, mi_equipo, hud_quien_entrena(g, id), id, a->coste)) == 0) {
			a->con_coste = 1;
			a->tiempo = ee_sk_team_time(m, mi_equipo, id);
		}
		if (rule) {
			ee_sk_stats stats;
			int alcance, n;

			ee_sk_stats_team(m, mi_equipo, id, rule->building, &stats);
			alcance = (int)(stats.alcance_juego * 10.0f + 0.5f);
			n = snprintf(texto, sizeof texto, "Vida %d", (int)stats.hp);
			if (stats.golpe > 0.0f)
				n += snprintf(texto + n, sizeof texto - (size_t)n,
					"   Ataque %d   Alcance %d,%d", (int)stats.golpe, alcance / 10,
					alcance % 10);
			if (id == EE_SK_FORTRESS_ID)
				snprintf(texto + n, sizeof texto - (size_t)n,
					"   Guarda 40 plazas que no cuentan para la poblaci\xf3n");
			if (id == EE_SK_TELEPORTER_ID)
				snprintf(texto + n, sizeof texto - (size_t)n,
					"   Env\xed" "a hasta 15 plazas a tierra explorada");
			if (id == EE_SK_FARM_ID)
				snprintf(texto + n, sizeof texto - (size_t)n,
					"   Comida para un ciudadano, sin agotarse");
			if (id == EE_SK_GRANARY_ID)
				snprintf(texto + n, sizeof texto - (size_t)n,
					"   Dep\xf3sito de comida, con ocho granjas alrededor");
			if (id == EE_SK_HOUSE_ID)
				snprintf(texto + n, sizeof texto - (size_t)n,
					"   Moral +1 cerca de la capital");
			if (id == EE_SK_SHIPYARD_ID)
				snprintf(texto + n, sizeof texto - (size_t)n,
					"   Submarinos y portaaviones; en el agua, pegado a tierra");
			if (id == EE_SK_DOCK_ID)
				snprintf(texto + n, sizeof texto - (size_t)n,
					"   Barcos y pesca; va en el agua, pegado a tierra");
			if (id == EE_SK_SPACE_DOCK_ID)
				snprintf(texto + n, sizeof texto - (size_t)n,
					"   Hace y repara naves; va en el espacio, pegado a tierra");
			if (id == EE_SK_SPACE_TURRET_ID)
				snprintf(texto + n, sizeof texto - (size_t)n,
					"   Va en el espacio, pegada a tierra");
			ayuda_linea(a, HUD_SUAVE, texto);
			ayuda_zona(m, mi_equipo, id, a);
			texto_cura(m, mi_equipo, id, texto, sizeof texto);
			ayuda_linea(a, HUD_VERDE, texto);
			maravillas_hace(m, id, texto, sizeof texto);
			ayuda_linea(a, HUD_VERDE, texto);
			if (rule->maravilla) {
				maravillas_meta(m, texto, sizeof texto);
				ayuda_linea(a, HUD_ACENTO, texto);
			}
			if (!rule->building)
				ayuda_unidad(m, id, a);
			else
				a->blancos = ee_sk_targets(m, id);
		}
	}
	estado = estado_casilla(g, casilla, texto, sizeof texto);
	if (estado != EE_PLAY_ORDEN_LISTA)
		ayuda_linea(a, casilla == EE_PLAY_CASILLA_EPOCA && m->avance[mi_equipo].en_curso ?
			HUD_ACENTO : HUD_ROJO, texto);
}

/* Ficha de la casilla `k` de las estadisticas. */
static void ayuda_mejora(const ee_sk_match *m, uint32_t tipo, int k, hud_ayuda *a)
{
	static const char *const golpe[EE_ARMOURS] = {
		"choque", "flecha", "punzante", "bala", "l\xe1ser"
	};
	int stat = hud_estadisticas[k].stat, estado = ee_sk_upgrade_state(m, mi_equipo, tipo, stat);
	const ee_economy_object *o = ee_economy_get(m->economy, tipo);
	const ee_mejora *f = ee_sk_upgrades(m, mi_equipo, tipo);
	int puntos = ee_mejoras_puntos(f), tope = ee_mejoras_tope(m->mejoras.modo);
	char texto[192], ahora[24], luego[24];
	float base, mas, otro;

	snprintf(a->titulo, sizeof a->titulo, "%s", hud_estadisticas[k].nombre);
	if (stat == EE_MEJORA_ATAQUE && o && o->attack > 0.0f && o->damage_type < EE_ARMOURS)
		snprintf(a->titulo, sizeof a->titulo, "Ataque (%s)", golpe[o->damage_type]);
	if (stat == EE_MEJORA_ATAQUE)
		ayuda_zona(m, mi_equipo, tipo, a);
	ee_sk_stat(m, mi_equipo, tipo, stat, &base, &mas, &otro);
	texto_estadistica(stat, base + mas, ahora, sizeof ahora);
	if (estado == EE_SK_MEJORA_NO_HAY) {
		if (base > 0.0f)
			ayuda_linea(a, HUD_SUAVE, ahora);
		motivo_mejora(estado, texto, sizeof texto);
		ayuda_linea(a, HUD_TENUE, texto);
		return;
	}
	if (f && f->en_marcha == stat + 1) {
		snprintf(texto, sizeof texto, "Subiendo de %s: faltan %d s", ahora, (int)(f->falta + 0.999f));
		ayuda_linea(a, HUD_ACENTO, texto);
		ayuda_linea(a, HUD_TENUE, "Clic derecho: cancelar y recuperar el coste");
		return;
	}
	if (estado != EE_SK_MEJORA_TOPE && estado != EE_SK_MEJORA_SIN_PUNTOS) {
		a->con_coste = ee_sk_upgrade_cost(m, mi_equipo, tipo, stat, a->coste) == 0;
		a->tiempo = m->mejoras.modo == EE_MEJORAS_CLASICAS ? 0.0f : EE_MEJORAS_TIEMPO;
		texto_estadistica(stat, base + mas + otro, luego, sizeof luego);
		snprintf(texto, sizeof texto, "Pasa de %s a %s en toda la familia", ahora, luego);
	} else {
		snprintf(texto, sizeof texto, "%s", ahora);
	}
	ayuda_linea(a, HUD_TEXTO, texto);
	snprintf(texto, sizeof texto, "Puntos: %d de %d aqu\xed, %d de %d en la familia",
		f ? f->puntos[stat] : 0, EE_MEJORAS_POR_ESTADISTICA, puntos, tope);
	ayuda_linea(a, HUD_SUAVE, texto);
	motivo_mejora(estado, texto, sizeof texto);
	if (!texto[0] && puntos >= EE_MEJORAS_BASE)
		snprintf(texto, sizeof texto, "Las unidades nuevas costar\xe1n un %d %% m\xe1s",
			EE_MEJORAS_ENCARECE * (puntos + 1 - EE_MEJORAS_BASE));
	ayuda_linea(a, estado == EE_SK_MEJORA_OK ? HUD_TENUE : HUD_ROJO, texto);
}

static void ayuda_actitud(const play_game *g, hud_ayuda *a)
{
	static const char *const que[EE_SK_ACTITUDES] = {
		"Agresivo: va a por el enemigo que ve", "Defiende: solo cerca de su puesto, y vuelve a él",
		"Mantiene: no se mueve, ataca lo que tiene a tiro"
	};
	int k, actitud = hud_actitud(g);

	snprintf(a->titulo, sizeof a->titulo, "Comportamiento");
	snprintf(a->tecla, sizeof a->tecla, "%s", hud_construye(g) ? "" : "O");
	for (k = 0; k < EE_SK_ACTITUDES; k++)
		ayuda_linea(a, k == actitud ? HUD_ACENTO : HUD_SUAVE, que[k]);
	ayuda_linea(a, HUD_TENUE, "Clic: la siguiente   Derecho: la anterior");
}

static void ayuda_hangar(const ee_sk_match *m, int base, int clase, hud_ayuda *a)
{
	int vuelan, dentro = ee_sk_planes_of(m, base, clase, &vuelan, NULL), otros;
	int ocupadas = ee_sk_planes_aboard(m, base, &otros) + otros;
	char texto[160];

	snprintf(a->titulo, sizeof a->titulo, "%s", hangar_clase[clase]);
	snprintf(texto, sizeof texto, "En el hangar: %d   En vuelo: %d", dentro, vuelan);
	ayuda_linea(a, HUD_TEXTO, texto);
	snprintf(texto, sizeof texto, "Plazas ocupadas, entre todos: %d de %d", ocupadas, EE_SK_HANGAR);
	ayuda_linea(a, HUD_SUAVE, texto);
	ayuda_linea(a, HUD_TENUE, "Clic: sacarlos   May\xfas + clic: solo uno");
	ayuda_linea(a, HUD_TENUE, m->entities[base].aire_reunion >> clase & 1u ?
		"Clic derecho: cambiar su punto de reuni\xf3n (en la base, quitarlo)" :
		"Clic derecho: ponerles punto de reuni\xf3n");
	ayuda_linea(a, HUD_TENUE, "Con punto: salen, atacan lo que haya, repostan y repiten");
	ayuda_linea(a, HUD_TENUE, "B: elegir todos sus aviones");
}

static void ayuda_arma(const play_game *g, const hud_geo *geo, int cual, hud_ayuda *a)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_sk_entity *e = &m->entities[geo->armas_barco];
	int ofrece = cual >= EE_SK_HUECOS, arma = ofrece ? cual - EE_SK_HUECOS + 1 : e->arma[cual];
	const ee_sk_arma *q = ee_sk_weapon(arma);
	char texto[96];

	snprintf(a->titulo, sizeof a->titulo, "%s", hud_armas[arma].nombre);
	if (!q) {
		ayuda_linea(a, HUD_TENUE, "Clic: elegir qu\xe9 se monta aqu\xed");
		return;
	}
	a->blancos = ee_sk_targets(m, q->objeto);
	if (ofrece) {
		a->con_coste = 1;
		memcpy(a->coste, q->coste, sizeof a->coste);
		a->tiempo = q->tiempo;
	}
	snprintf(texto, sizeof texto, "Ataque %.0f por segundo, alcance %.0f", q->ataque,
		q->alcance / EE_SK_CELDA_JUEGO);
	ayuda_linea(a, HUD_SUAVE, texto);
	ayuda_linea(a, HUD_SUAVE, "Dispara sola, tambi\xe9n en marcha. Solo para este barco");
	if (arma == EE_SK_ARMA_TORPEDOS)
		ayuda_linea(a, HUD_SUAVE, "A un submarino, solo si est\xe1 descubierto");
	if (!ofrece && e->arma_falta[cual] > 0.0f) {
		snprintf(texto, sizeof texto, "Lista en %d s", (int)(e->arma_falta[cual] + 0.999f));
		ayuda_linea(a, HUD_ACENTO, texto);
	}
	ayuda_linea(a, HUD_TENUE, ofrece ? "Clic: montarla" : e->arma_falta[cual] > 0.0f ?
		"Clic derecho: cancelar y recuperar el coste" : "Clic derecho: quitarla, sin devolver nada");
}

/* Que se explica con el raton donde esta. Devuelve 1 y la zona de la que cuelga
 * la ficha, o 0 si no hay nada que explicar. */
static int ayuda_bajo_raton(const play_game *g, const hud_geo *geo, int w, int h, hud_ayuda *a,
		hud_zona *z)
{
	const ee_sk_match *m = &g->skirmish;
	int casilla, k, gente, barcos;

	memset(a, 0, sizeof *a);
	if (!g->raton_dentro || g->arrastra_minimapa || g->recuadro == EE_PLAY_RECUADRO_ABIERTO ||
		(g->modo_investigacion && hud_dentro(&geo->investigacion, g->raton_x, g->raton_y)))
		return 0;
	k = ejercito_pieza(g, g->raton_x, g->raton_y, w, h, &casilla);
	if (k != EJ_NADA) {
		const char *titulo, *linea[EJ_LINEAS];
		int i, n = ejercito_ayuda(k, casilla, &titulo, linea);

		if (!n)
			return 0;
		snprintf(a->titulo, sizeof a->titulo, "%s", titulo);
		for (i = 0; i < n; i++)
			ayuda_linea(a, i ? HUD_TENUE : HUD_SUAVE, linea[i]);
		return ejercito_zona(g, k, casilla, w, h, z);
	}
	k = hud_dentro(&geo->boton_hangar, g->raton_x, g->raton_y);
	if (k || hud_dentro(&geo->boton_armas, g->raton_x, g->raton_y)) {
		snprintf(a->titulo, sizeof a->titulo, "%s", k ? "Hangar" : "Armas del barco");
		ayuda_linea(a, HUD_SUAVE, k ? "Los aviones uno a uno, para sacar el que quieras" :
			"Cuatro huecos para montar armas en este barco");
		ayuda_linea(a, HUD_TENUE, (k ? geo->hangar.w : geo->armas.w) ? "Clic: ocultarlo" :
			"Clic: mostrarlo");
		*z = k ? geo->boton_hangar : geo->boton_armas;
		return 1;
	}
	k = hud_avion_en(g, geo, g->raton_x, g->raton_y);
	if (k >= 0) {
		const ee_sk_entity *e = &m->entities[k];
		char texto[96];

		snprintf(a->titulo, sizeof a->titulo, "%s", hud_nombre_objeto(m, e->type_id));
		a->blancos = ee_sk_targets(m, e->type_id);
		snprintf(texto, sizeof texto, "Vida %d de %d   Combustible %d %%", (int)(e->hp + 0.5f),
			(int)(e->max_hp + 0.5f), hud_deposito(m, e) / 10);
		ayuda_linea(a, HUD_SUAVE, texto);
		ayuda_linea(a, e->altura > 0.0f || e->state != EE_SK_IDLE ? HUD_ACENTO : HUD_SUAVE,
			e->altura > 0.0f ? "En vuelo" : e->state != EE_SK_IDLE ? "Sale en cuanto est\xe9 listo" :
			"En el hangar");
		ayuda_linea(a, HUD_TENUE, e->altura > 0.0f || e->type_id == EE_SK_PARACAIDISTAS_ID ?
			"Clic: elegirlo" : "Clic: sale solo este. Derecho: elegirlo sin que salga");
		return hud_zona_avion(geo, e->puesto, z);
	}
	k = hud_tropa_en(geo, g->raton_x, g->raton_y);
	if (k >= 0) {
		char tecla[32];

		snprintf(a->titulo, sizeof a->titulo, "%s", hud_tropa[k].nombre);
		ayuda_linea(a, HUD_SUAVE, hud_tropa[k].que);
		/* con ciudadanos, esas dos letras son edificios */
		if (k < TROPA_ESCOLTA || !hud_construye(g)) {
			snprintf(tecla, sizeof tecla, "Tecla %c", hud_tropa[k].tecla);
			ayuda_linea(a, HUD_TENUE, tecla);
		}
		return hud_zona_tropa(geo, k, z);
	}
	k = hud_dentro(&geo->boton_reunion, g->raton_x, g->raton_y);
	if (k || hud_dentro(&geo->boton_sin_reunion, g->raton_x, g->raton_y)) {
		snprintf(a->titulo, sizeof a->titulo, "%s", k ? "Punto de reuni\xf3n" :
			"Quitar el punto de reuni\xf3n");
		ayuda_linea(a, HUD_SUAVE, k ? "Clic aqu\xed y luego en el mapa: all\xed ir\xe1n las que salgan" :
			geo->con_reunion ? "Las nuevas se quedar\xe1n junto al edificio" : "No tiene ninguno puesto");
		if (k)
			ayuda_linea(a, HUD_TENUE, "Tambi\xe9n con el clic derecho en el mapa");
		*z = k ? geo->boton_reunion : geo->boton_sin_reunion;
		return 1;
	}
	k = hud_arma_en(geo, g->raton_x, g->raton_y);
	if (k >= 0) {
		ayuda_arma(g, geo, k, a);
		return hud_zona_arma(geo, k, z);
	}
	casilla = hud_casilla_orden(g, g->raton_x, g->raton_y, w, h);
	if (casilla != -1) {
		ayuda_casilla(g, casilla, a);
		return hud_zona_casilla(geo, casilla, z);
	}
	k = hud_encargo(g, g->raton_x, g->raton_y, w, h, &casilla);
	if (k >= 0) {
		const ee_sk_cola *c = ee_sk_queue_of(m, casilla);
		float falta = c->falta > 0.0f ? c->falta : 0.0f;
		int i, y;

		for (i = 1; i <= k; i++)
			falta += ee_sk_team_time(m, mi_equipo, c->tipo[i]);
		(void)hud_cola_visible(g, geo, &y);
		(void)hud_zona_encargo(geo, y, k, c->n, z);
		snprintf(a->titulo, sizeof a->titulo, "%s", hud_nombre_objeto(m, c->tipo[k]));
		snprintf(a->linea[0], sizeof a->linea[0], "Sale en %d s", (int)(falta + 0.999f));
		a->color[a->n++] = HUD_SUAVE;
		ayuda_linea(a, HUD_TENUE, "Clic: cancelar y recuperar el coste");
		return 1;
	}
	k = hud_casilla_mejora(g, geo, g->raton_x, g->raton_y, &casilla);
	if (k >= 0) {
		ayuda_mejora(m, m->entities[casilla].type_id, k, a);
		(void)hud_zona_mejora(geo, m, m->entities[casilla].type_id, k, z);
		return 1;
	}
	k = hud_casilla_ajena(g, geo, g->raton_x, g->raton_y);
	if (k >= 0) {
		const ee_sk_entity *e = &m->entities[ajeno_elegido(g)];
		float base, mas, otro;
		char valor[24], texto[96];

		snprintf(a->titulo, sizeof a->titulo, "%s", hud_estadisticas[k].nombre);
		ee_sk_stat(m, e->team, e->type_id, hud_estadisticas[k].stat, &base, &mas, &otro);
		if (base > 0.0f)
			texto_estadistica(hud_estadisticas[k].stat, base + mas, valor, sizeof valor);
		else
			snprintf(valor, sizeof valor, "No tiene");
		ayuda_linea(a, HUD_TEXTO, valor);
		if (mas > 0.0f) {
			char suma[24];

			texto_suma(hud_estadisticas[k].stat, base, mas, suma, sizeof suma);
			snprintf(texto, sizeof texto, "Con%s de sus mejoras", suma);
			ayuda_linea(a, HUD_VERDE, suma[0] ? texto : "");
		}
		(void)hud_zona_mejora(geo, m, e->type_id, k, z);
		return 1;
	}
	if (zona_actitud(g, geo, z) && hud_dentro(z, g->raton_x, g->raton_y)) {
		ayuda_actitud(g, a);
		return 1;
	}
	k = hud_casilla_hangar(g, geo, g->raton_x, g->raton_y, &casilla);
	if (k >= 0) {
		ayuda_hangar(m, casilla, k, a);
		hud_zona_hangar(geo, k, z);
		return 1;
	}
	if (!hud_dentro(&geo->recursos, g->raton_x, g->raton_y)) {
		int quieto = (g->tecla_ficha || g->reloj_ms - g->raton_ms >= HUD_ESPERA_FICHA) &&
			!g->modo_poblar && !g->raton_pulsado;

		k = quieto ? entidad_bajo_raton(g, w, h) : -1;
		if (k >= 0 && !m->entities[k].building) {
			ayuda_entidad(g, k, a);
		} else if (k < 0 && quieto && (k = recurso_bajo_raton(g, w, h)) >= 0) {
			char queda[96];

			a->en_el_mundo = 1;
			snprintf(a->titulo, sizeof a->titulo, "%s", nombre_fuente(m, &m->sources[k]));
			(void)texto_queda(m, &m->sources[k], queda, sizeof queda);
			ayuda_linea(a, HUD_SUAVE, queda);
		} else {
			return 0;
		}
		z->x = g->raton_x;
		z->y = g->raton_y;
		z->w = z->h = 1;
		return 1;
	}
	k = (g->raton_x - geo->recursos.x - hud_u(geo, 4)) / hud_max(hud_u(geo, 60), 1);
	k = hud_limita(k, 0, 5);
	*z = geo->recursos;
	z->x += hud_u(geo, 4 + 60 * k);
	z->w = hud_u(geo, k == 5 ? 74 : 60);
	if (k == 5) {
		snprintf(a->titulo, sizeof a->titulo, "Poblaci\xf3n");
		snprintf(a->linea[0], sizeof a->linea[0], "%d de %d", ee_sk_population(m, mi_equipo),
			ee_sk_pop_cap(m, mi_equipo));
		a->color[a->n++] = HUD_SUAVE;
	} else {
		snprintf(a->titulo, sizeof a->titulo, "%s", hud_recurso[EE_RESOURCE_FOOD + k]);
		a->titulo[0] = (char)(a->titulo[0] - 'a' + 'A');
		hud_recogen(g, EE_RESOURCE_FOOD + k, &gente, &barcos);
		snprintf(a->linea[0], sizeof a->linea[0], "Ciudadanos: %d", gente);
		a->color[a->n++] = gente ? HUD_TEXTO : HUD_TENUE;
		if (k == 0) {
			snprintf(a->linea[1], sizeof a->linea[1], "Barcos de pesca: %d", barcos);
			a->color[a->n++] = barcos ? HUD_TEXTO : HUD_TENUE;
		}
	}
	return 1;
}

static void ayuda_tiempo(const hud_ayuda *a, char *buf, size_t n)
{
	snprintf(buf, n, "%d s", (int)(a->tiempo + 0.5f));
}

/* Zona que ocupa la ficha del raton, dentro de la ventana. 0 si no hay. */
static int hud_zona_ficha(const hud_geo *geo, const hud_ayuda *a, const hud_zona *z, int w, int h,
		hud_zona *f)
{
	int cuerpo = hud_cuerpo(geo), menor = hud_menor(geo), margen = hud_u(geo, 10), i, ancho;
	char linea[32];

	ancho = hud_ancho_texto(a->titulo, cuerpo, 1) + (a->tecla[0] ? hud_u(geo, 28) : 0);
	if (a->con_coste) {
		int c = hud_coste(NULL, geo, 0, 0, menor, a->coste, NULL);

		if (a->tiempo > 0.0f) {
			ayuda_tiempo(a, linea, sizeof linea);
			c += hud_u(geo, 14) + menor + hud_u(geo, 7) + hud_ancho_texto(linea, menor, 0);
		}
		ancho = hud_max(ancho, c);
	}
	for (i = 0; i < a->n; i++)
		ancho = hud_max(ancho, hud_ancho_texto(a->linea[i], menor, 0));
	if (a->blancos)
		ancho = hud_max(ancho, hud_pinta_blancos(NULL, geo, 0, 0, menor, a->blancos));
	f->w = hud_min(ancho + 2 * margen, w - 2 * geo->margen);
	f->h = 2 * margen + cuerpo + (a->con_coste ? hud_u(geo, 19) : 0) + a->n * hud_u(geo, 16) +
		(a->blancos ? hud_u(geo, HUD_ALTO_BLANCOS) : 0);
	f->x = hud_limita(z->x + z->w / 2 - f->w / 2, geo->margen, w - geo->margen - f->w);
	if (a->en_el_mundo) {
		/* encima del raton o, si no cabe, debajo; sin tapar los paneles de abajo */
		f->y = z->y - hud_u(geo, 26) - f->h;
		if (f->y < geo->recursos.y + geo->recursos.h + hud_u(geo, 4))
			f->y = z->y + hud_u(geo, 26);
		f->y = hud_limita(f->y, geo->margen, hud_max(geo->margen, h - geo->margen - f->h));
		return 1;
	}
	/* encima de la tarjeta (o debajo de la barra de arriba), sin taparla */
	if (z->y > h / 2)
		f->y = geo->tarjeta.y - hud_u(geo, 6) - f->h;
	else
		f->y = geo->recursos.y + geo->recursos.h + hud_u(geo, 6);
	return 1;
}

int hud_ficha(const play_game *g, int w, int h, hud_zona *f)
{
	hud_geo geo;
	hud_ayuda a;
	hud_zona z;

	return hud_geometria(g, w, h, &geo) && ayuda_bajo_raton(g, &geo, w, h, &a, &z) &&
		hud_zona_ficha(&geo, &a, &z, w, h, f);
}

/* La ficha de la barra de recursos sale con dejar el raton quieto, sin Alt. */
int hud_ficha_sin_alt(const play_game *g, int w, int h)
{
	hud_geo geo;

	return fichas_modo() != FICHAS_NUNCA && g->reloj_ms - g->raton_ms >= HUD_ESPERA_FICHA &&
		hud_geometria(g, w, h, &geo) && hud_dentro(&geo.recursos, g->raton_x, g->raton_y);
}

static void hud_ficha_ayuda(const play_game *g, ee_framebuffer *fb, const hud_geo *geo)
{
	int cuerpo = hud_cuerpo(geo), menor = hud_menor(geo), margen = hud_u(geo, 10), x, y, i;
	hud_ayuda a;
	hud_zona z, f;
	char linea[32];

	if ((!fichas_visibles(g) && !hud_ficha_sin_alt(g, fb->width, fb->height)) || !ayuda_bajo_raton(g, geo, fb->width, fb->height, &a, &z) ||
		!hud_zona_ficha(geo, &a, &z, fb->width, fb->height, &f))
		return;
	hud_redondo(fb, f.x, f.y, f.w, f.h, hud_u(geo, 8), HUD_FONDO, 244);
	hud_contorno(fb, f.x, f.y, f.w, f.h, hud_u(geo, 8), 1, HUD_ACENTO, 120);
	x = f.x + margen;
	y = f.y + margen;
	hud_texto(fb, x, y, cuerpo, 1, HUD_TEXTO, a.titulo);
	if (a.tecla[0]) {
		int tw = hud_ancho_texto(a.tecla, menor, 1) + hud_u(geo, 8);
		int tx = f.x + f.w - margen - tw;

		hud_redondo(fb, tx, y - hud_u(geo, 3), tw, cuerpo + 2 * hud_u(geo, 3), hud_u(geo, 4),
			HUD_RELLENO_ALTO, 255);
		hud_texto(fb, tx + hud_u(geo, 5), y + (cuerpo - menor) / 2, menor, 1, HUD_TEXTO,
			a.tecla);
	}
	y += cuerpo + hud_u(geo, 9);
	if (a.con_coste) {
		float hay[7];

		ee_sk_stock_for(&g->skirmish, mi_equipo, a.coste, hay);
		x = hud_coste(fb, geo, x, y, menor, a.coste, hay);
		if (a.tiempo > 0.0f) {
			x += hud_u(geo, 14);
			ayuda_tiempo(&a, linea, sizeof linea);
			hud_icono(fb, x, y - hud_u(geo, 2), menor + hud_u(geo, 4), ICONO_RELOJ, HUD_SUAVE);
			hud_texto(fb, x + menor + hud_u(geo, 7), y, menor, 0, HUD_SUAVE, linea);
		}
		y += hud_u(geo, 19);
	}
	if (a.blancos) {
		(void)hud_pinta_blancos(fb, geo, f.x + margen, y, menor, a.blancos);
		y += hud_u(geo, HUD_ALTO_BLANCOS);
	}
	for (i = 0; i < a.n; i++, y += hud_u(geo, 16))
		hud_texto_corto(fb, f.x + margen, y, menor, 0, a.color[i], a.linea[i],
			f.w - 2 * margen + 1);
}

/* --------------------------------------------------------- investigacion */

/* Pagina que se muestra, dentro del rango de la lista de tecnologias. */
static int hud_investigacion_pagina(const play_game *g, size_t n)
{
	int paginas = (int)((n + EE_HUD_INV_FILAS - 1) / EE_HUD_INV_FILAS);

	return hud_limita(g->investigacion_pagina, 0, hud_max(paginas, 1) - 1);
}

/* Tecnologia de la fila `fila` de la pagina que se muestra, o 0. */
uint32_t hud_fila_investigacion(const play_game *g, int fila)
{
	uint32_t ids[EE_HUD_OFERTAS];
	size_t n = hud_lista_investigacion(g, ids, EE_HUD_OFERTAS);
	size_t indice;

	if (fila < 0 || fila >= EE_HUD_INV_FILAS)
		return 0;
	indice = (size_t)hud_investigacion_pagina(g, n) * EE_HUD_INV_FILAS + (size_t)fila;
	return indice < n ? ids[indice] : 0;
}

static void hud_zona_fila(const hud_geo *geo, int fila, hud_zona *z)
{
	z->x = geo->investigacion.x + hud_u(geo, 6);
	z->w = geo->investigacion.w - 2 * hud_u(geo, 6);
	z->y = geo->investigacion.y + geo->cabecera_investigacion + fila * geo->fila_investigacion;
	z->h = geo->fila_investigacion - hud_max(hud_u(geo, 2), 1);
}

/* La pestana `k`, la casilla `k` de la cola (la primera es la que se investiga) y los dos
 * botones de pasar pagina. */
static void hud_zona_grupo(const hud_geo *geo, int k, hud_zona *z)
{
	z->w = (geo->investigacion.w - 2 * hud_u(geo, 6)) / TEC_GRUPOS;
	z->x = geo->investigacion.x + hud_u(geo, 6) + k * z->w;
	z->w -= hud_max(hud_u(geo, 3), 1);
	z->y = geo->investigacion.y + hud_u(geo, 37);
	z->h = hud_u(geo, 20);
}

static void hud_zona_cola(const hud_geo *geo, int k, hud_zona *z)
{
	z->w = z->h = hud_u(geo, 26);
	z->x = geo->cerrar.x - hud_u(geo, 8) - (EE_SK_RESEARCH_QUEUE - k) * (z->w + hud_u(geo, 3));
	z->y = geo->investigacion.y + hud_u(geo, 6);
}

static void hud_zona_pasa(const hud_geo *geo, int adelante, hud_zona *z)
{
	z->w = hud_u(geo, 26);
	z->h = hud_u(geo, 18);
	z->x = geo->investigacion.x + geo->investigacion.w - hud_u(geo, 6) - z->w -
		(adelante ? 0 : z->w + hud_u(geo, 46));
	z->y = geo->investigacion.y + geo->investigacion.h - z->h - hud_u(geo, 4);
}

int hud_investigacion_paginas(const play_game *g)
{
	uint32_t ids[EE_HUD_OFERTAS];
	size_t n = hud_lista_investigacion(g, ids, EE_HUD_OFERTAS);

	return hud_max((int)((n + EE_HUD_INV_FILAS - 1) / EE_HUD_INV_FILAS), 1);
}

int hud_pieza_investigacion(const play_game *g, int mx, int my, int w, int h, int *cual)
{
	hud_geo geo;
	hud_zona z;
	int k;

	*cual = 0;
	if (!g->modo_investigacion || !hud_geometria(g, w, h, &geo) ||
		!hud_dentro(&geo.investigacion, mx, my))
		return INV_NADA;
	if (hud_dentro(&geo.cerrar, mx, my))
		return INV_CERRAR;
	for (k = 0; k < EE_HUD_INV_FILAS; k++) {
		hud_zona_fila(&geo, k, &z);
		*cual = k;
		if (hud_dentro(&z, mx, my))
			return INV_FILA;
	}
	for (k = 0; k < TEC_GRUPOS; k++) {
		hud_zona_grupo(&geo, k, &z);
		*cual = k;
		if (hud_dentro(&z, mx, my))
			return INV_GRUPO;
	}
	for (k = 0; k < EE_SK_RESEARCH_QUEUE; k++) {
		hud_zona_cola(&geo, k, &z);
		*cual = k;
		if (hud_dentro(&z, mx, my))
			return INV_COLA;
	}
	for (k = 0; k < 2; k++) {
		hud_zona_pasa(&geo, k, &z);
		*cual = k ? 1 : -1;
		if (hud_dentro(&z, mx, my))
			return INV_PAGINA;
	}
	return INV_FONDO;
}

/* 1 si el punto cae dentro del panel de investigacion; `tech_id` recibe la
 * tecnologia de la fila pulsada, o 0 si el punto no cae en una fila, y
 * `cerrar`, 1 si cae en el aspa. */
int hud_punto_investigacion(const play_game *g, int mx, int my, int w, int h,
		uint32_t *tech_id, int *cerrar)
{
	int cual, pieza = hud_pieza_investigacion(g, mx, my, w, h, &cual);

	*tech_id = pieza == INV_FILA ? hud_fila_investigacion(g, cual) : 0;
	*cerrar = pieza == INV_CERRAR;
	return pieza != INV_NADA;
}

/* Texto centrado en la zona. */
static void hud_texto_centro(ee_framebuffer *fb, const hud_zona *z, int alto, int negrita,
		uint32_t color, const char *texto)
{
	hud_texto(fb, z->x + (z->w - hud_ancho_texto(texto, alto, negrita)) / 2,
		z->y + (z->h - alto) / 2, alto, negrita, color, texto);
}

/* El retrato de la tecnologia o, si no lo hay, un matraz. */
static void hud_retrato_tecnologia(const play_game *g, ee_framebuffer *fb, const hud_geo *geo,
		uint32_t id, const hud_zona *z, int apagado)
{
	if (!hud_miniatura(g, fb, miniatura_tecnologia(g, id), z->x, z->y, z->w, z->h,
		hud_u(geo, 4), apagado)) {
		hud_redondo(fb, z->x, z->y, z->w, z->h, hud_u(geo, 4), HUD_RELLENO, 255);
		hud_icono(fb, z->x + z->w / 6, z->y + z->h / 6, z->w * 2 / 3, ICONO_MATRAZ, HUD_SUAVE);
	}
}

/* Lo que se investiga, con su barra, y las casillas de la cola. */
static void hud_cola_investigacion(const play_game *g, ee_framebuffer *fb, const hud_geo *geo,
		int x)
{
	const ee_sk_match *m = &g->skirmish;
	uint32_t cola[EE_SK_RESEARCH_QUEUE];
	size_t n = ee_sk_research_queue(m, mi_equipo, cola, EE_SK_RESEARCH_QUEUE);
	int menor = hud_menor(geo), y = geo->investigacion.y + hud_u(geo, 9), k, ancho;
	char linea[32], nombre[96];
	hud_zona z;

	for (k = 0; k < EE_SK_RESEARCH_QUEUE; k++) {
		hud_zona_cola(geo, k, &z);
		if ((size_t)k >= n) {
			hud_redondo(fb, z.x, z.y, z.w, z.h, hud_u(geo, 4), HUD_APAGADO, 220);
			hud_contorno(fb, z.x, z.y, z.w, z.h, hud_u(geo, 4), 1, HUD_BORDE, 24);
			continue;
		}
		hud_retrato_tecnologia(g, fb, geo, cola[k], &z, k > 0);
		hud_contorno(fb, z.x, z.y, z.w, z.h, hud_u(geo, 4), 1,
			hud_encima(g, &z) ? HUD_ROJO : k ? HUD_BORDE : HUD_ACENTO, k ? 60 : 255);
		if (hud_encima(g, &z)) /* un clic la quita */
			hud_icono(fb, z.x + z.w / 4, z.y + z.h / 4, z.w / 2, ICONO_CERRAR, HUD_TEXTO);
	}
	hud_zona_cola(geo, 0, &z);
	ancho = z.x - hud_u(geo, 10) - x;
	if (!n) {
		hud_texto_corto(fb, x, y + hud_u(geo, 5), menor, 0, HUD_TENUE,
			"Nada en curso", ancho);
		return;
	}
	{
		float tiempo = ee_sk_research_time(m, cola[0]), falta = ee_sk_research_left(m, mi_equipo);

		if (falta < 0.0f)
			falta = 0.0f;
		snprintf(linea, sizeof linea, "%d s", (int)(falta + 0.999f));
		hud_texto_derecha(fb, x + ancho, y, menor, 0, HUD_SUAVE, linea);
		tec_nombre(m, cola[0], nombre, sizeof nombre);
		hud_texto_corto(fb, x, y, menor, 1, HUD_TEXTO, nombre,
			ancho - hud_ancho_texto(linea, menor, 0) - hud_u(geo, 8));
		hud_barra(fb, x, y + menor + hud_u(geo, 5), ancho, hud_max(hud_u(geo, 5), 4),
			hud_milesimas(tiempo - falta, tiempo), 1000, HUD_ACENTO);
	}
}

/* Una fila: retrato, nombre, lo que cuesta y lo que da; a la derecha, como esta o que falta. */
static void hud_pinta_tecnologia(const play_game *g, ee_framebuffer *fb, const hud_geo *geo,
		int fila, uint32_t id)
{
	const ee_sk_match *m = &g->skirmish;
	int cuerpo = hud_cuerpo(geo), menor = hud_menor(geo), estado, tx, y, fin, ancho;
	int primera = m->research_len[mi_equipo] > 0 && m->research_queue[mi_equipo][0] == id;
	uint32_t color;
	char linea[256], texto[192], nombre[96];
	float coste[7];
	hud_zona f, r;

	estado = ee_sk_research_state(m, mi_equipo, id);
	color = estado == EE_SK_TECH_OK ? HUD_VERDE : estado == EE_SK_TECH_EN_COLA ? HUD_ACENTO :
		estado == EE_SK_TECH_FALTAN_RECURSOS ? HUD_ROJO : HUD_SUAVE;
	hud_zona_fila(geo, fila, &f);
	hud_redondo(fb, f.x, f.y, f.w, f.h, hud_u(geo, 6), hud_encima(g, &f) ? HUD_RELLENO_ALTO :
		estado == EE_SK_TECH_OK || estado == EE_SK_TECH_EN_COLA ? HUD_RELLENO : HUD_APAGADO, 220);
	if (estado == EE_SK_TECH_EN_COLA)
		hud_contorno(fb, f.x, f.y, f.w, f.h, hud_u(geo, 6), 1, HUD_ACENTO, 150);
	snprintf(linea, sizeof linea, "%d", fila + 1);
	hud_texto(fb, f.x + hud_u(geo, 6), f.y + (f.h - menor) / 2, menor, 1, HUD_TENUE, linea);
	r.w = r.h = f.h - 2 * hud_max(hud_u(geo, 2), 1);
	r.x = f.x + hud_u(geo, 18);
	r.y = f.y + (f.h - r.h) / 2;
	hud_retrato_tecnologia(g, fb, geo, id, &r, estado == EE_SK_TECH_OK ||
		estado == EE_SK_TECH_EN_COLA || estado == EE_SK_TECH_FALTAN_RECURSOS ? 0 : 2);

	/* arriba, el nombre y como esta */
	tx = r.x + r.w + hud_u(geo, 8);
	fin = f.x + f.w - hud_u(geo, 8);
	y = f.y + hud_u(geo, 3);
	if (primera)
		snprintf(texto, sizeof texto, "En curso");
	else
		tec_falta(g, id, estado, texto, sizeof texto);
	ancho = hud_min(hud_ancho_texto(texto, menor, 0), (fin - tx) / 2);
	(void)hud_texto_corto(fb, fin - ancho, y, menor, 0, color, texto, ancho + 1);
	tec_nombre(m, id, nombre, sizeof nombre);
	hud_texto_corto(fb, tx, y, cuerpo, 1, estado == EE_SK_TECH_OK ||
		estado == EE_SK_TECH_EN_COLA || estado == EE_SK_TECH_FALTAN_RECURSOS ? HUD_TEXTO :
		HUD_SUAVE, nombre, fin - ancho - hud_u(geo, 10) - tx);

	/* debajo, el coste, el tiempo y para que sirve */
	y = f.y + f.h - menor - hud_u(geo, 3);
	if (ee_sk_research_cost(m, id, coste) == 0) {
		float hay[7];

		ee_sk_stock_for(m, mi_equipo, coste, hay);
		tx = hud_coste(fb, geo, tx, y, menor, coste, hay) + hud_u(geo, 10);
	}
	snprintf(linea, sizeof linea, "%d s", (int)(ee_sk_research_time(m, id) + 0.5f));
	tx = hud_texto(fb, tx, y, menor, 0, HUD_SUAVE, linea) + hud_u(geo, 12);
	if (!tec_texto_cambio(m, id, linea, sizeof linea) &&
		texto_efectos(m, id, linea, sizeof linea) == 0) {
		texto_desbloquea(m, id, texto, sizeof texto);
		snprintf(linea, sizeof linea, "Desbloquea: %s", texto);
	}
	hud_texto_corto(fb, tx, y, menor, 0, HUD_SUAVE, linea, fin - tx);
}

static void hud_panel_investigacion(const play_game *g, ee_framebuffer *fb, const hud_geo *geo)
{
	const hud_zona *z = &geo->investigacion;
	uint32_t ids[EE_HUD_OFERTAS];
	size_t n;
	int k, pagina, paginas, x = z->x + hud_u(geo, 12), listas[TEC_GRUPOS];
	int menor = hud_menor(geo), y;
	char linea[64];
	hud_zona pasa[2];

	if (!g->modo_investigacion)
		return;
	n = tec_lista(g, g->investigacion_grupo, ids, EE_HUD_OFERTAS, listas);
	paginas = hud_max((int)((n + EE_HUD_INV_FILAS - 1) / EE_HUD_INV_FILAS), 1);
	pagina = hud_investigacion_pagina(g, n);
	hud_redondo(fb, z->x, z->y, z->w, z->h, hud_u(geo, 10), HUD_FONDO, 240);
	hud_contorno(fb, z->x, z->y, z->w, z->h, hud_u(geo, 10), 1, HUD_BORDE, 30);
	k = hud_texto(fb, x, z->y + hud_u(geo, 12), hud_titulo(geo), 1, HUD_TEXTO,
		"Investigaci\xf3n");
	hud_cola_investigacion(g, fb, geo, k + hud_u(geo, 16));
	if (hud_encima(g, &geo->cerrar))
		hud_redondo(fb, geo->cerrar.x, geo->cerrar.y, geo->cerrar.w, geo->cerrar.h,
			hud_u(geo, 5), HUD_RELLENO_ALTO, 255);
	hud_icono(fb, geo->cerrar.x + hud_u(geo, 3), geo->cerrar.y + hud_u(geo, 3),
		geo->cerrar.w - 2 * hud_u(geo, 3), ICONO_CERRAR, HUD_SUAVE);

	/* las pestanas, con cuantas se pueden pedir ya en cada una */
	for (k = 0; k < TEC_GRUPOS; k++) {
		int elegida = k == g->investigacion_grupo;
		hud_zona p;

		hud_zona_grupo(geo, k, &p);
		hud_redondo(fb, p.x, p.y, p.w, p.h, hud_u(geo, 5), elegida ? HUD_ACENTO :
			hud_encima(g, &p) ? HUD_RELLENO_ALTO : HUD_RELLENO, elegida ? 255 : 200);
		if (listas[k])
			snprintf(linea, sizeof linea, "%s  %d", tec_grupo_nombre[k], listas[k]);
		else
			snprintf(linea, sizeof linea, "%s", tec_grupo_nombre[k]);
		hud_texto_centro(fb, &p, menor, 0, elegida ? HUD_FONDO :
			listas[k] ? HUD_TEXTO : HUD_SUAVE, linea);
	}
	if (n == 0)
		hud_texto(fb, x, z->y + geo->cabecera_investigacion + hud_u(geo, 10), menor, 0,
			HUD_SUAVE, "No queda nada por investigar aqu\xed");
	for (k = 0; k < EE_HUD_INV_FILAS && (size_t)(pagina * EE_HUD_INV_FILAS + k) < n; k++)
		hud_pinta_tecnologia(g, fb, geo, k, ids[pagina * EE_HUD_INV_FILAS + k]);

	hud_zona_pasa(geo, 0, &pasa[0]);
	hud_zona_pasa(geo, 1, &pasa[1]);
	y = pasa[0].y + (pasa[0].h - menor) / 2;
	hud_texto_corto(fb, x, y, menor, 0, HUD_TENUE,
		"1-9 o clic: investigar   Derecho: cancelar   Tab: pesta\xf1" "a",
		(paginas > 1 ? pasa[0].x : z->x + z->w) - hud_u(geo, 8) - x);
	if (paginas > 1) {
		hud_zona medio = pasa[0];

		for (k = 0; k < 2; k++) {
			int puede = k ? pagina + 1 < paginas : pagina > 0;

			hud_redondo(fb, pasa[k].x, pasa[k].y, pasa[k].w, pasa[k].h,
				hud_u(geo, 5), puede && hud_encima(g, &pasa[k]) ? HUD_RELLENO_ALTO :
				puede ? HUD_RELLENO : HUD_APAGADO, 255);
			hud_texto_centro(fb, &pasa[k], hud_cuerpo(geo), 1, puede ? HUD_TEXTO :
				HUD_TENUE, k ? ">" : "<");
		}
		medio.x += medio.w;
		medio.w = pasa[1].x - medio.x;
		snprintf(linea, sizeof linea, "%d / %d", pagina + 1, paginas);
		hud_texto_centro(fb, &medio, menor, 1, HUD_SUAVE, linea);
	}
}

/* ---------------------------------------------------------------- avisos */

static const char *hangar_texto_modo(int modo)
{
	static const char *const frase[EE_SK_AIRE_CLASES + 1] = {
		"Reuni\xf3n de los cazas: clic en el mapa (en su base, se quita)",
		"Reuni\xf3n de los bombarderos: clic en el mapa (en su base, se quita)",
		"Reuni\xf3n de los nucleares: clic en el mapa (en su base, se quita)",
		"Reuni\xf3n de estos cazas: clic en el mapa (en una base, se quita)"
	};

	return frase[modo - EE_PLAY_MODO_AIRE];
}

/* Pastilla centrada en la franja de avisos, del ancho de su texto. */
static void hud_aviso(const play_game *g, ee_framebuffer *fb, const hud_geo *geo)
{
	const hud_zona *z = &geo->avisos;
	int cuerpo = hud_cuerpo(geo), margen = hud_u(geo, 12), punto = hud_u(geo, 6), w, x;
	uint32_t color = g->aviso_error ? HUD_ROJO : HUD_VERDE;
	const char *texto = g->aviso;
	char linea[160];
	int no_vale = motivo_sitio(g, fb->width, fb->height, linea, sizeof linea);

	/* mientras se elige sitio, la franja dice por que no vale el que hay bajo
	 * el raton o recuerda que hace cada clic */
	if (no_vale) {
		texto = linea;
		color = HUD_ROJO;
	} else if (texto_muralla(g, fb->width, fb->height, linea, sizeof linea)) {
		texto = linea;
		color = HUD_ACENTO;
	} else if (g->modo_construccion && !(g->aviso_ms > 0 && g->aviso_error)) {
		snprintf(linea, sizeof linea, "%s: clic izquierdo coloca, derecho o Esc cancela",
			hud_nombre_objeto(&g->skirmish, g->modo_construccion));
		texto = linea;
		color = HUD_ACENTO;
	} else if (g->modo_marcha) {
		texto = religion_modo(g->modo_marcha) ? religion_texto_modo(g->modo_marcha) :
			hangar_modo(g->modo_marcha) ? hangar_texto_modo(g->modo_marcha) :
			g->modo_marcha == EE_PLAY_MODO_REUNION ?
			"Punto de reuni\xf3n: clic donde han de ir (derecho o Esc cancela)" :
			g->modo_marcha == EE_PLAY_MODO_MISIL ?
			"Misil: clic donde ha de caer (derecho o Esc cancela)" :
			g->modo_marcha == EE_SK_MODO_ESCOLTA ?
			"Escoltar: clic en una unidad tuya o aliada (derecho o Esc cancela)" :
			g->modo_marcha == EE_SK_MODO_PATRULLA ?
			"Patrullar: clic hasta d\xf3nde (derecho o Esc cancela)" :
			"Avanzar atacando: clic hasta d\xf3nde (derecho o Esc cancela)";
		color = HUD_ACENTO;
	} else if (g->modo_poblar) {
		texto = "Clic en el asentamiento, centro de ciudad o capitolio que van a poblar";
		color = HUD_ACENTO;
	} else if (g->aviso_ms <= 0 || !g->aviso[0]) {
		return;
	}
	w = hud_min(hud_ancho_texto(texto, cuerpo, 0) + 2 * margen + punto + hud_u(geo, 6), z->w);
	x = z->x + (z->w - w) / 2;
	hud_redondo(fb, x, z->y, w, z->h, z->h / 2, HUD_FONDO, 230);
	hud_contorno(fb, x, z->y, w, z->h, z->h / 2, 1, color, 130);
	hud_redondo(fb, x + margen, z->y + (z->h - punto) / 2, punto, punto, punto / 2, color, 255);
	hud_texto_corto(fb, x + margen + punto + hud_u(geo, 6), z->y + (z->h - cuerpo) / 2, cuerpo,
		0, HUD_TEXTO, texto, w - 2 * margen - punto - hud_u(geo, 5));
}

/* A la izquierda, bajo las reservas, lo que falta para que alguien gane por sus maravillas. */
static void hud_reloj_maravillas(const play_game *g, ee_framebuffer *fb, const hud_geo *geo)
{
	int cuerpo = hud_cuerpo(geo), margen = hud_u(geo, 10), punto = hud_u(geo, 8), k, team;
	int alto = geo->avisos.h, y = geo->avisos.y + alto + hud_u(geo, 6);
	char linea[120];

	for (k = 0; maravillas_reloj(g, k, &team, linea, sizeof linea); k++, y += alto + hud_u(geo, 4)) {
		int w = hud_min(hud_ancho_texto(linea, cuerpo, 1) + 2 * margen + punto + hud_u(geo, 6),
			fb->width - 2 * geo->margen);
		int x = geo->recursos.x;

		hud_redondo(fb, x, y, w, alto, alto / 2, HUD_FONDO, 230);
		hud_contorno(fb, x, y, w, alto, alto / 2, 1, ee_sk_enemigos(&g->skirmish, mi_equipo, team) ?
			HUD_ROJO : HUD_VERDE, 200);
		hud_redondo(fb, x + margen, y + (alto - punto) / 2, punto, punto, punto / 2,
			color_de_equipo(g, team), 255);
		hud_texto_corto(fb, x + margen + punto + hud_u(geo, 6), y + (alto - cuerpo) / 2, cuerpo, 1,
			HUD_TEXTO, linea, w - 2 * margen - punto - hud_u(geo, 5));
	}
}

static void hud_resultado(const play_game *g, ee_framebuffer *fb, const hud_geo *geo)
{
	int gana = resultado_local(g) > 0, alto = hud_u(geo, 28), cuerpo = hud_cuerpo(geo);
	const char *texto = gana ? "Victoria" : "Derrota", *nota = "R: jugar otra partida";
	hud_zona z;

	z.w = hud_u(geo, 280);
	z.h = hud_u(geo, 92);
	z.x = (fb->width - z.w) / 2;
	z.y = (fb->height - z.h) / 2;
	hud_redondo(fb, z.x, z.y, z.w, z.h, hud_u(geo, 12), HUD_FONDO, 236);
	hud_contorno(fb, z.x, z.y, z.w, z.h, hud_u(geo, 12), 2, gana ? HUD_VERDE : HUD_ROJO, 200);
	hud_texto(fb, z.x + (z.w - hud_ancho_texto(texto, alto, 1)) / 2, z.y + hud_u(geo, 18),
		alto, 1, gana ? HUD_VERDE : HUD_ROJO, texto);
	hud_texto(fb, z.x + (z.w - hud_ancho_texto(nota, cuerpo, 0)) / 2, z.y + hud_u(geo, 64),
		cuerpo, 0, HUD_SUAVE, nota);
}

/* ----------------------------------------------------- marcas del mundo */

/* Puntos del anillo de seleccion, que se proyecta sobre el relieve. */
const float hud_anillo[16][2] = {
	{ 1.000f, 0.000f }, { 0.924f, 0.383f }, { 0.707f, 0.707f }, { 0.383f, 0.924f },
	{ 0.000f, 1.000f }, { -0.383f, 0.924f }, { -0.707f, 0.707f }, { -0.924f, 0.383f },
	{ -1.000f, 0.000f }, { -0.924f, -0.383f }, { -0.707f, -0.707f }, { -0.383f, -0.924f },
	{ 0.000f, -1.000f }, { 0.383f, -0.924f }, { 0.707f, -0.707f }, { 0.924f, -0.383f }
};

/* Barra pequena sobre una entidad, centrada en `cx`: vida o avance de obra. */
void hud_barra_mundo(ee_framebuffer *fb, int cx, int y, int w, float parte, float total, int obra)
{
	hud_barra_color(fb, cx, y, w, parte, total, obra ? HUD_ACENTO : hud_color_vida(parte, total));
}

void hud_barra_color(ee_framebuffer *fb, int cx, int y, int w, float parte, float total,
		uint32_t color)
{
	int lleno = (w - 2) * hud_milesimas(parte, total) / 1000;

	hud_rect(fb, cx - w / 2, y, w, 4, HUD_FONDO, 200);
	hud_rect(fb, cx - w / 2 + 1, y + 1, parte > 0.0f ? hud_max(lleno, 1) : 0, 2, color, 255);
}

/* Interfaz completa de la escaramuza. */
void hud_escaramuza(const play_game *g, ee_framebuffer *fb)
{
	hud_geo geo;

	if (!hud_geometria(g, fb->width, fb->height, &geo))
		return;
	hud_barra_superior(g, fb, &geo);
	hud_boton_investiga(g, fb, &geo);
	hud_panel_seleccion(g, fb, &geo);
	hud_botones_paneles(g, fb, &geo);
	hud_panel_hangar(g, fb, &geo);
	hud_panel_armas(g, fb, &geo);
	hud_panel_tropa(g, fb, &geo);
	hud_botones_reunion(g, fb, &geo);
	hud_tarjeta_ordenes(g, fb, &geo);
	hud_minimapa(g, fb, &geo);
	if (!resultado_local(g))
		hud_reloj_maravillas(g, fb, &geo);
	hud_panel_investigacion(g, fb, &geo);
	ejercito_pinta(g, fb);
	hud_aviso(g, fb, &geo);
	if (resultado_local(g) && !g->con_menu) /* el menu tiene su pantalla de fin */
		hud_resultado(g, fb, &geo);
	hud_ficha_ayuda(g, fb, &geo);
}
