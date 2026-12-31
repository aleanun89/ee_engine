/* SPDX-License-Identifier: GPL-3.0-only */
/* Diplomacia con los demas jugadores: lo que ensena y hace su pantalla, y los avisos. La
 * pantalla la compone y la dibuja ee-play-menu.c. */
#ifndef EE_PLAY_DIPLOMACIA_H
#define EE_PLAY_DIPLOMACIA_H

#include "ee-play.h"

#define DIP_CANTIDADES 4 /* 100, 500, 1000 y todo */

/* 1 si hay alguien con quien tratar: mas de dos jugadores. */
int dip_hay(const play_game *g);
/* Como estan el jugador de la pantalla y el `k`. */
void dip_relacion(const play_game *g, int k, char *destino, size_t n);
/* Texto del boton 0 o 1 de su fila; `activo` dice si se puede pulsar. */
const char *dip_boton(const play_game *g, int k, int cual, int *activo);
/* Lo pulsa, y deja en `nota` lo que ha pasado. */
void dip_pulsa(play_game *g, int k, int cual, char *nota, size_t n);

/* Lo que ha pasado con una orden de diplomacia ya hecha. `aliados`: si lo erais antes de romper;
 * -1 si no se sabe. */
void dip_cuenta(const play_game *g, const ee_orden *o, const ee_orden_resultado *r, int aliados,
		char *nota, size_t n);

/* El recurso elegido, 0..4, con lo que hay de el; y la cantidad, 0..DIP_CANTIDADES - 1. */
void dip_recurso(const play_game *g, int recurso, char *destino, size_t n);
const char *dip_cantidad(int cantidad);
int dip_puede_enviar(const play_game *g, int k, int recurso, int cantidad);
void dip_envia(play_game *g, int k, int recurso, int cantidad, char *nota, size_t n);
/* La nota cuando no se ha pulsado nada. */
const char *dip_ayuda(const play_game *g);

/* Ensena el siguiente aviso de la partida, si no hay otro en pantalla. */
void dip_avisa(play_game *g);

#endif
