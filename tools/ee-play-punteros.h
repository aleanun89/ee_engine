/* SPDX-License-Identifier: GPL-3.0-only */
/* Los punteros del raton del juego original: textures/... pointer.tga, de 32 x 32 con el azul
 * puro de transparente. Se leen de los datos del usuario; si no estan, queda la flecha del
 * sistema. Cual toca lo dice puntero_que_toca, en ee-play.c, junto a las ordenes del raton. */
#ifndef EE_PLAY_PUNTEROS_H
#define EE_PLAY_PUNTEROS_H

#include "ee-play.h"
#include "ee-play-gpu.h" /* dice si hay SDL */

enum {
	PUNTERO_NORMAL = 0,
	PUNTERO_ATACA,
	PUNTERO_ATACA_SUELO, /* avanzar atacando, o donde cae un misil */
	PUNTERO_PATRULLA,
	PUNTERO_RECOGE,
	PUNTERO_CONSTRUYE,   /* y reparar */
	PUNTERO_ENTRA,       /* embarcar, guarnecer, poblar, escoltar y volver a la base */
	PUNTERO_CONVIERTE,
	PUNTERO_CALAMIDAD,
	PUNTERO_REUNION,
	PUNTERO_NO,          /* no se puede con eso */
	PUNTEROS
};

/* Lo que haria el clic que se espera donde esta el raton. */
int puntero_que_toca(play_game *g, int w, int h);

/* La imagen, ampliada `veces`, y el pixel que senala. 0 si va bien. */
int puntero_imagen(ee_ssa *datos, int cual, int veces, ee_image *img, int *px, int *py);

/* Para las capturas: lo pinta en (x, y). */
void puntero_pinta(play_game *g, ee_framebuffer *fb, int cual, int x, int y);

#ifdef EE_HAVE_SDL
/* Pone el que toca. `rutas` son los data.ssa donde buscar la primera vez. */
void puntero_pon(int cual, int alto_ventana, const char *const *rutas, int n);
void puntero_cierra(void);
#endif

#endif
