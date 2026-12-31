/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: niveles reducidos (mipmaps) de una imagen.
 *
 * Todo con enteros: 32 y 64 bits dan los mismos bytes. */
#include "ee/img.h"
#include "ee/ee.h"

#include <stdlib.h>
#include <string.h>

/* 1 si el alfa es de recorte (hojas, vallas): casi todo opaco o transparente,
 * con algo de cada. */
static int es_recorte(const unsigned char *px, size_t n)
{
	size_t i, medios = 0, vacios = 0;

	for (i = 0; i < n; i++) {
		int a = px[i * 4 + 3];

		if (a < 16)
			vacios++;
		else if (a < 240)
			medios++;
	}
	return vacios > 0 && medios * 10 < n;
}

/* Nivel siguiente: media de 2x2 con el color pesado por el alfa, para que el
 * color de los texeles transparentes no manche los bordes. */
static void reduce(const unsigned char *px, int w, int h, unsigned char *out, int nw, int nh)
{
	int x, y, k, j;

	for (y = 0; y < nh; y++)
		for (x = 0; x < nw; x++) {
			int xa = x * w / nw, xb = xa + 1 < w ? xa + 1 : xa;
			int ya = y * h / nh, yb = ya + 1 < h ? ya + 1 : ya;
			const unsigned char *p[4];
			unsigned char *o = out + ((size_t)y * nw + x) * 4;
			unsigned alfa = 0;

			p[0] = px + ((size_t)ya * w + xa) * 4;
			p[1] = px + ((size_t)ya * w + xb) * 4;
			p[2] = px + ((size_t)yb * w + xa) * 4;
			p[3] = px + ((size_t)yb * w + xb) * 4;
			for (j = 0; j < 4; j++)
				alfa += p[j][3];
			for (k = 0; k < 3; k++) {
				unsigned suma = 0;

				for (j = 0; j < 4; j++)
					suma += p[j][k] * (alfa ? p[j][3] : 1u);
				o[k] = (unsigned char)(alfa ? (suma + alfa / 2) / alfa : (suma + 2) / 4);
			}
			o[3] = (unsigned char)((alfa + 2) / 4);
		}
}

/* Reescala el alfa para que la fraccion de texeles que pasa el recorte
 * (alfa >= 128) sea al menos la del original: dentro0 de n0. */
static void conserva_cobertura(unsigned char *px, size_t n, size_t dentro0, size_t n0)
{
	size_t cuantos[256] = { 0 }, i, dentro = 0;
	unsigned umbral;

	for (i = 0; i < n; i++)
		cuantos[px[i * 4 + 3]]++;
	for (umbral = 255; umbral > 16; umbral--) {
		dentro += cuantos[umbral];
		if ((unsigned long long)dentro * n0 >= (unsigned long long)dentro0 * n)
			break;
	}
	for (i = 0; i < n; i++) {
		unsigned a = px[i * 4 + 3] * 128u / umbral;

		px[i * 4 + 3] = (unsigned char)(a > 255 ? 255 : a);
	}
}

int ee_image_build_mips(ee_image *img)
{
	size_t total = 0, n0, dentro0 = 0, i;
	unsigned char *actual, *salida;
	const unsigned char *previo;
	int w, h, recorte, niveles = 0;

	if (!img || !img->px || img->width <= 0 || img->height <= 0)
		return -1;
	free(img->mips);
	img->mips = NULL;
	img->n_mips = 0;
	for (w = img->width, h = img->height; w > 1 || h > 1; niveles++) {
		w = w > 1 ? w / 2 : 1;
		h = h > 1 ? h / 2 : 1;
		total += (size_t)w * h * 4;
	}
	if (niveles == 0)
		return 0;
	n0 = (size_t)img->width * img->height;
	recorte = es_recorte(img->px, n0);
	for (i = 0; i < n0; i++)
		dentro0 += img->px[i * 4 + 3] >= 128;
	img->mips = salida = ee_malloc(total);
	img->n_mips = niveles;
	previo = img->px;
	for (w = img->width, h = img->height; w > 1 || h > 1;) {
		int nw = w > 1 ? w / 2 : 1, nh = h > 1 ? h / 2 : 1;

		reduce(previo, w, h, salida, nw, nh);
		previo = salida;
		salida += (size_t)nw * nh * 4;
		w = nw;
		h = nh;
	}
	if (!recorte)
		return 0;
	/* al final: cada nivel se ha calculado del alfa sin corregir */
	actual = img->mips;
	for (w = img->width, h = img->height; w > 1 || h > 1;) {
		w = w > 1 ? w / 2 : 1;
		h = h > 1 ? h / 2 : 1;
		conserva_cobertura(actual, (size_t)w * h, dentro0, n0);
		actual += (size_t)w * h * 4;
	}
	return 0;
}

const unsigned char *ee_image_level(const ee_image *img, int level, int *width, int *height)
{
	const unsigned char *p = img->px;
	int w = img->width, h = img->height, i;

	if (level > img->n_mips)
		level = img->n_mips;
	for (i = 0; i < level; i++) {
		p = i == 0 ? img->mips : p + (size_t)w * h * 4;
		w = w > 1 ? w / 2 : 1;
		h = h > 1 ? h / 2 : 1;
	}
	*width = w;
	*height = h;
	return p;
}
