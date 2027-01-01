/* SPDX-License-Identifier: GPL-3.0-only */
/* Los trucos que se escriben con Intro. Solo valen jugando a solas: en una partida en red, o que
 * lo fue, lo escrito es siempre un mensaje. */
#ifndef EE_PLAY_TRUCOS_H
#define EE_PLAY_TRUCOS_H

#include "ee-play.h"

/* Si el texto es un truco y la partida los admite, lo aplica a mi_equipo, deja en `respuesta`
 * lo que ha hecho, en latin-1, y devuelve 1; si no, 0. No distingue mayusculas ni espacios de
 * mas. `respuesta` puede tener varias lineas. */
int trucos_prueba(play_game *g, const char *texto, char *respuesta, size_t n);

#endif
