/* SPDX-License-Identifier: GPL-3.0-only */
/* Edificios que se vuelven translucidos cuando tapan una unidad, y lo propio y lo de los aliados
 * que esta camuflado o en una zona oculta. */
#ifndef EE_PLAY_TRANSLUCIDOS_H
#define EE_PLAY_TRANSLUCIDOS_H

#include "ee-play.h"

#include "ee/suavizado.h"

/* Caja de un edificio puesto en el mapa: el centro de su base, hacia donde mira y lo que
 * mide a cada lado del centro. */
typedef struct {
	float x, y, z;
	float dir_x, dir_y;
	float medio_x, medio_y, alto;
} caja_edificio;

/* ee-play-modelos.c. 0 si no tiene modelo. */
int caja_entidad(play_game *g, const ee_sk_entity *e, size_t indice, caja_edificio *c);

/* Mira que edificios tapan alguna unidad de las que se ven en `v`. */
void translucidos_mira(play_game *g, const play_view *v);
/* 1 si la entidad `indice` la dibuja translucidos_pinta y no la escena. */
int translucido(size_t indice);
/* Los dibuja sobre la escena ya terminada, sin cambiar su profundidad. Con `suave`, con los
 * bordes suaves. */
void translucidos_pinta(play_game *g, ee_framebuffer *fb, const play_view *v,
		ee_suavizado *suave);
void translucidos_libera(void);

#endif /* EE_PLAY_TRANSLUCIDOS_H */
