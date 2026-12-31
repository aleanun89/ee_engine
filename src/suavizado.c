/* SPDX-License-Identifier: GPL-3.0-only */
/* Supermuestreo de 2x2 por baldosas para los modelos. */
#include "ee/suavizado.h"
#include "ee/ee.h"
#include "ee/hilos.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define LADO_BALDOSA 16
#define PIXELES_MAXIMO (2560 * 1600)

int ee_suavizado_empieza(ee_suavizado *s, ee_framebuffer *destino)
{
	int w = destino->width, h = destino->height;

	if (w <= 0 || h <= 0 || w > PIXELES_MAXIMO / h || !destino->depth)
		return -1;
	if (s->capa.width != w * 2 || s->capa.height != h * 2) {
		ee_suavizado_libera(s);
		/* sin borrarla: cada baldosa se rellena al abrirse */
		s->capa.width = w * 2;
		s->capa.height = h * 2;
		s->capa.color = (unsigned char *)ee_malloc((size_t)w * (size_t)h * 16);
		s->capa.depth = (float *)ee_malloc((size_t)w * (size_t)h * 4 * sizeof(float));
		s->baldosas_x = (w + LADO_BALDOSA - 1) / LADO_BALDOSA;
		s->baldosas_y = (h + LADO_BALDOSA - 1) / LADO_BALDOSA;
		s->abierta = (unsigned char *)ee_malloc((size_t)s->baldosas_x * (size_t)s->baldosas_y);
	}
	s->destino = destino;
	memset(s->abierta, 0, (size_t)s->baldosas_x * (size_t)s->baldosas_y);
	s->cola = ee_render_cola_abre(s->cola, &s->capa);
	return 0;
}

void ee_suavizado_libera(ee_suavizado *s)
{
	ee_render_cola_libera(s->cola);
	ee_fb_free(&s->capa);
	free(s->abierta);
	memset(s, 0, sizeof *s);
}

/* Variacion de la profundidad en un cuarto de pixel: la menor de los dos lados,
 * para no cruzar el borde de una loma. */
static float cuarto(float antes, float aqui, float despues)
{
	float a = aqui - antes, b = despues - aqui;

	return 0.25f * (fabsf(a) < fabsf(b) ? a : b);
}

static void copia_fondo(ee_suavizado *s, int bx, int by)
{
	const ee_framebuffer *d = s->destino;
	int x0 = bx * LADO_BALDOSA, y0 = by * LADO_BALDOSA, x, y;
	int x1 = x0 + LADO_BALDOSA < d->width ? x0 + LADO_BALDOSA : d->width;
	int y1 = y0 + LADO_BALDOSA < d->height ? y0 + LADO_BALDOSA : d->height;
	size_t w = (size_t)d->width;

	for (y = y0; y < y1; y++) {
		const float *z = d->depth + (size_t)y * w;
		const float *arriba = y > 0 ? z - w : z, *abajo = y + 1 < d->height ? z + w : z;
		const unsigned char *c = d->color + (size_t)y * w * 4;
		size_t fila = (size_t)y * 2 * w * 2;

		for (x = x0; x < x1; x++) {
			unsigned char *c0 = s->capa.color + (fila + (size_t)x * 2) * 4;
			float *z0 = s->capa.depth + fila + (size_t)x * 2, *z1 = z0 + w * 2;
			float zx = cuarto(x > 0 ? z[x - 1] : z[x], z[x], x + 1 < d->width ? z[x + 1] : z[x]);
			float zy = cuarto(arriba[x], z[x], abajo[x]);

			memcpy(c0, c + x * 4, 4);
			memcpy(c0 + 4, c + x * 4, 4);
			memcpy(c0 + w * 8, c + x * 4, 4);
			memcpy(c0 + w * 8 + 4, c + x * 4, 4);
			z0[0] = z[x] - zx - zy;
			z0[1] = z[x] + zx - zy;
			z1[0] = z[x] - zx + zy;
			z1[1] = z[x] + zx + zy;
		}
	}
}

void ee_suavizado_abre(ee_suavizado *s, const int rect[4])
{
	int bx, by;

	for (by = rect[1] / LADO_BALDOSA; by < s->baldosas_y && by * LADO_BALDOSA < rect[3]; by++)
		for (bx = rect[0] / LADO_BALDOSA; bx < s->baldosas_x && bx * LADO_BALDOSA < rect[2];
			bx++)
			s->abierta[(size_t)by * (size_t)s->baldosas_x + (size_t)bx] = 1;
}

static void reduce(ee_suavizado *s, int bx, int by)
{
	ee_framebuffer *d = s->destino;
	int x0 = bx * LADO_BALDOSA, y0 = by * LADO_BALDOSA, x, y, k;
	int x1 = x0 + LADO_BALDOSA < d->width ? x0 + LADO_BALDOSA : d->width;
	int y1 = y0 + LADO_BALDOSA < d->height ? y0 + LADO_BALDOSA : d->height;
	size_t w = (size_t)d->width;

	for (y = y0; y < y1; y++) {
		size_t fila = (size_t)y * 2 * w * 2;

		for (x = x0; x < x1; x++) {
			const unsigned char *c0 = s->capa.color + (fila + (size_t)x * 2) * 4;
			const unsigned char *c1 = c0 + w * 8;
			const float *z0 = s->capa.depth + fila + (size_t)x * 2, *z1 = z0 + w * 2;
			unsigned char *o = d->color + ((size_t)y * w + (size_t)x) * 4;
			float a = z0[0] < z0[1] ? z0[0] : z0[1], b = z1[0] < z1[1] ? z1[0] : z1[1];
			uint32_t p[4], par[2];

			/* dos canales de cada vez, en el orden de bytes que sea */
			memcpy(p, c0, 8);
			memcpy(p + 2, c1, 8);
			for (k = 0; k < 2; k++)
				par[k] = ((p[0] >> (8 * k) & 0xff00ffu) + (p[1] >> (8 * k) & 0xff00ffu) +
					(p[2] >> (8 * k) & 0xff00ffu) + (p[3] >> (8 * k) & 0xff00ffu) +
					0x20002u) >> 2 & 0xff00ffu;
			p[0] = par[0] | par[1] << 8;
			memcpy(o, p, 4);
			d->depth[(size_t)y * w + (size_t)x] = a < b ? a : b;
		}
	}
}

static void copia_fila(void *datos, int by, int hilo)
{
	ee_suavizado *s = (ee_suavizado *)datos;
	int bx;

	(void)hilo;
	for (bx = 0; bx < s->baldosas_x; bx++)
		if (s->abierta[(size_t)by * (size_t)s->baldosas_x + (size_t)bx])
			copia_fondo(s, bx, by);
}

static void pinta_fila(void *datos, int by, int hilo)
{
	ee_suavizado *s = (ee_suavizado *)datos;
	int bx;

	(void)hilo;
	ee_render_cola_banda(s->cola, by * LADO_BALDOSA * 2, (by + 1) * LADO_BALDOSA * 2);
	for (bx = 0; bx < s->baldosas_x; bx++)
		if (s->abierta[(size_t)by * (size_t)s->baldosas_x + (size_t)bx])
			reduce(s, bx, by);
}

void ee_suavizado_termina(ee_suavizado *s)
{
	ee_render_cola_cierra(s->cola);
	/* la copia mira las filas vecinas de `destino`: tiene que acabar antes de que
	 * ninguna baldosa escriba en el */
	ee_hilos_reparte(s->baldosas_y, copia_fila, s);
	ee_hilos_reparte(s->baldosas_y, pinta_fila, s);
}
