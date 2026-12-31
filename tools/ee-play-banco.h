/* SPDX-License-Identifier: GPL-3.0-only */
/* Banco de rendimiento de ee-play (--banco): ver docs/RENDIMIENTO.md. */
#ifndef EE_PLAY_BANCO_H
#define EE_PLAY_BANCO_H

#include "ee-play.h"

/* Apunta a `parte` lo que ha pasado desde la marca anterior; con NULL solo pone el
 * reloj en marcha. Fuera del banco no hace nada. `parte` debe durar todo el programa. */
void banco_marca(const char *parte);

/* Pone `n` soldados de los equipos 0 y 1 frente a frente en el centro del mapa, con orden
 * de atacar, y lleva alli la camara. */
void banco_pon_unidades(play_game *g, int n);

/* Un paso de la partida, medido. */
void banco_paso(play_game *g, float dt);

/* Dibuja `cuadros` fotogramas en `fb` y escribe los tiempos por la salida normal. */
void banco_mide(play_game *g, ee_framebuffer *fb, int cuadros);

#endif /* EE_PLAY_BANCO_H */
