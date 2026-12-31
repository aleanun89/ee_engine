/* SPDX-License-Identifier: GPL-3.0-only */
/* Como se ven los barcos al navegar: la estela, la espuma del casco, el balanceo y los giros
 * suaves. Es solo dibujo: mira la partida tras cada paso y no cambia nada de ella. Depende
 * solo del tiempo de la partida, asi que 32 y 64 bits dan la misma imagen. */
#ifndef EE_PLAY_NAVEGA_H
#define EE_PLAY_NAVEGA_H

#include "ee-play.h"

/* Lo que se aparta un barco de su sitio y de su rumbo en la partida. */
typedef struct {
	float dir_x, dir_y; /* hacia donde se ve la proa */
	float alabeo;       /* seno de la inclinacion a la derecha */
	float cabeceo;      /* lo que sube por celda hacia la proa */
	float sube;         /* celdas */
} navega_pose;

/* Tras cada paso de la partida, con todas las entidades a la vista. */
void navega_avanza(play_game *g, const ee_sk_match *m);
void navega_olvida(void);
void navega_libera(void);
/* 0 si no es un barco del que se sepa algo; entonces `p` queda sin tocar. */
int navega_como(const play_game *g, const ee_sk_match *m, const ee_sk_entity *e, size_t indice,
		navega_pose *p);
/* Las estelas, sobre el agua y debajo de los modelos. */
void navega_pinta(play_game *g, ee_framebuffer *fb, const play_view *v);
/* Puntos de estela que guarda ese barco, para las pruebas. */
int navega_puntos(size_t indice);

#endif /* EE_PLAY_NAVEGA_H */
