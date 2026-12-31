/* SPDX-License-Identifier: GPL-3.0-only */
/* Niebla de guerra, misiles y recuerdos en ee-play: lo que se elige y como se dibuja. */
#ifndef EE_PLAY_NIEBLA_H
#define EE_PLAY_NIEBLA_H

#include "ee-play.h"

/* EE_SK_MAPA_* de la siguiente partida. Sin elegir nada es EE_SK_MAPA_SIN_REGLAS. */
void niebla_elige(int modo);
int niebla_elegida(void);
/* Pone la elegida en la partida, con sus entidades ya puestas. */
void niebla_prepara(play_game *g);
void niebla_libera(void);

/* 1 si el jugador ha visto alguna vez ese punto. */
int niebla_explorado(const play_game *g, float x, float y);
/* Oscurece lo dibujado hasta ahora: negro sin explorar y a media luz lo que no se ve. Usa la
 * profundidad de `fb`. */
void niebla_pinta(play_game *g, ee_framebuffer *fb, const play_view *v);
/* El velo de este momento, a la escena de la GPU; niebla_pinta ya no hace nada con ella. */
void niebla_a_la_gpu(play_game *g);
/* Lo mismo sobre el terreno del minimapa, en `z`. */
void niebla_minimapa(const play_game *g, ee_framebuffer *fb, const hud_zona *z);

/* Modo de la orden de lanzar, junto a los EE_SK_MODO_* de play_game.modo_marcha. */
#define EE_PLAY_MODO_MISIL 100
/* 1 si hay seleccionado algun submarino que lance misiles; en `falta`, si no es NULL, lo que
 * le queda al que antes pueda. */
int misil_elegido(const play_game *g, float *falta);
/* Lanza el misil de uno de los seleccionados y deja el aviso en `g`. */
void misil_lanza(play_game *g, float x, float y);
void misil_avisa(play_game *g, int rc, float falta);
/* Misiles en vuelo, donde van a caer y explosiones; con el raton, el alcance. */
void misil_pinta(const play_game *g, ee_framebuffer *fb);
/* 1 si hay un aviso nuevo de que viene uno. */
int misil_vigila(play_game *g);

/* ee-play-pruebas-niebla.c: comprobaciones sin ventana. */
int comprueba_niebla(play_game *g);

#endif /* EE_PLAY_NIEBLA_H */
