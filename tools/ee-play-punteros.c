/* SPDX-License-Identifier: GPL-3.0-only */
#include "ee-play-punteros.h"

#include "ee/ee.h"
#include "ee/tga.h"

#include <stdlib.h>
#include <string.h>

#define LADO 32

/* El pixel que senala no esta en los datos: es la punta de cada dibujo. */
static const struct {
	const char *ruta;
	int x, y;
} puntero[PUNTEROS] = {
	{ "textures/normal pointer.tga", 1, 1 },
	{ "textures/attack pointer.tga", 1, 1 },
	{ "textures/attack ground pointer.tga", 1, 1 },
	{ "textures/patrol pointer.tga", 1, 1 },
	{ "textures/gather pointer.tga", 2, 3 },
	{ "textures/build pointer.tga", 2, 12 },
	{ "textures/garrison pointer.tga", 2, 1 },
	{ "textures/convert pointer.tga", 1, 2 },
	{ "textures/calamity pointer.tga", 1, 1 },
	{ "textures/rally point pointer.tga", 8, 30 },
	{ "textures/invalid pointer.tga", 15, 15 }
};

int puntero_imagen(ee_ssa *datos, int cual, int veces, ee_image *img, int *px, int *py)
{
	ee_image uno;
	void *bytes = NULL;
	size_t n = 0;
	int i, x, y, rc = -1;

	i = cual >= 0 && cual < PUNTEROS ? ee_ssa_find(datos, puntero[cual].ruta) : -1;
	if (i < 0 || ee_ssa_read(datos, (uint32_t)i, &bytes, &n) != 0)
		return -1;
	ee_image_init(&uno);
	ee_image_init(img);
	if (ee_tga_decode(bytes, n, &uno) == 0 && uno.width == LADO && uno.height == LADO &&
		ee_image_alloc(img, LADO * veces, LADO * veces) == 0) {
		for (y = 0; y < img->height; y++)
			for (x = 0; x < img->width; x++) {
				const unsigned char *de = uno.px + (y / veces * LADO + x / veces) * 4;
				unsigned char *a = img->px + (y * img->width + x) * 4;

				memcpy(a, de, 4);
				if (de[0] < 8 && de[1] < 8 && de[2] > 247)
					memset(a, 0, 4);
			}
		*px = puntero[cual].x * veces;
		*py = puntero[cual].y * veces;
		rc = 0;
	}
	ee_image_free(&uno);
	free(bytes);
	return rc;
}

void puntero_pinta(play_game *g, ee_framebuffer *fb, int cual, int x, int y)
{
	ee_image img;
	int px, py, i, j, k;

	if ((!g->assets_open || puntero_imagen(&g->assets, cual, 1, &img, &px, &py) != 0) &&
		(!g->also_open || puntero_imagen(&g->also, cual, 1, &img, &px, &py) != 0))
		return;
	for (j = 0; j < img.height; j++)
		for (i = 0; i < img.width; i++) {
			const unsigned char *de = img.px + (j * img.width + i) * 4;
			int fx = x - px + i, fy = y - py + j;

			if (fx < 0 || fy < 0 || fx >= fb->width || fy >= fb->height)
				continue;
			for (k = 0; k < 3; k++) {
				unsigned char *a = (unsigned char *)fb->color + (fy * fb->width + fx) * 4 + k;

				*a = (unsigned char)((*a * (255 - de[3]) + de[k] * de[3]) / 255);
			}
		}
	ee_image_free(&img);
}

#ifdef EE_HAVE_SDL
static SDL_Cursor *cursor[PUNTEROS];
static int puesto = -1, tamano; /* 0: sin cargar; -1: no hay */

void puntero_cierra(void)
{
	int k;

	if (tamano > 0)
		SDL_SetCursor(SDL_GetDefaultCursor());
	for (k = 0; k < PUNTEROS; k++) {
		if (cursor[k])
			SDL_FreeCursor(cursor[k]);
		cursor[k] = NULL;
	}
	puesto = -1;
	tamano = 0;
}

static void carga(int veces, const char *const *rutas, int n)
{
	int k, i;

	puntero_cierra();
	tamano = -1;
	for (i = 0; i < n && tamano < 0; i++) {
		ee_ssa datos;

		if (!rutas[i] || ee_ssa_open(&datos, rutas[i]) != 0)
			continue;
		for (k = 0; k < PUNTEROS; k++) {
			ee_image img;
			SDL_Surface *s;
			int px, py;

			if (puntero_imagen(&datos, k, veces, &img, &px, &py) != 0)
				continue;
			s = SDL_CreateRGBSurfaceWithFormatFrom(img.px, img.width, img.height, 32, img.width * 4,
				SDL_PIXELFORMAT_ABGR8888);
			if (s && (cursor[k] = SDL_CreateColorCursor(s, px, py)) != NULL)
				tamano = veces;
			SDL_FreeSurface(s);
			ee_image_free(&img);
		}
		ee_ssa_close(&datos);
	}
}

void puntero_pon(int cual, int alto_ventana, const char *const *rutas, int n)
{
	int veces = alto_ventana >= 1440 ? 2 : 1;

	if (!tamano || (tamano > 0 && tamano != veces))
		carga(veces, rutas, n);
	if (tamano < 0 || cual == puesto)
		return;
	SDL_SetCursor(cursor[cual] ? cursor[cual] : cursor[PUNTERO_NORMAL] ? cursor[PUNTERO_NORMAL] :
		SDL_GetDefaultCursor());
	puesto = cual;
}
#endif
