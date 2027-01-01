/* SPDX-License-Identifier: GPL-3.0-only */
/* Las campanas en el menu de ee-play: que misiones hay, cuales se han superado y lo que se lee
 * antes de empezar cada una. Las pantallas son de ee-play-menu.c, y la mision, de ee-play-campana.c. */
#ifndef EE_PLAY_MISIONES_H
#define EE_PLAY_MISIONES_H

#include "ee-play-menu.h"

#define MISIONES_DIFICULTADES 3 /* facil, media y dificil */

/* Busca las campanas entre los mapas del menu, una vez, y lee lo superado. Cuantas hay. */
int misiones_abre(play_menu *mn);
void misiones_cierra(play_menu *mn);

int misiones_campanas(const play_menu *mn);
/* Nombre de la campana y cuantas misiones tiene; cuantas se han superado. En latin-1. */
const char *misiones_nombre_campana(const play_menu *mn, int campana);
int misiones_cuantas(const play_menu *mn, int campana);
int misiones_superadas(const play_menu *mn, int campana);
const char *misiones_titulo(const play_menu *mn, int campana, int mision);
/* -1 si no se ha superado; si no, la mayor dificultad con que se hizo. */
int misiones_superada(const play_menu *mn, int campana, int mision);
const char *misiones_dificultad(int dificultad);

/* Dejan elegida una campana, en su primera mision sin superar, o una mision. */
void misiones_elige_campana(play_menu *mn, int campana);
void misiones_elige(play_menu *mn, int campana, int mision);
/* Elige la que se juega en ese mapa de la lista. -1 si no es de ninguna campana. */
int misiones_busca(const play_menu *mn, int mapa, int *campana, int *mision);
/* Pasa a la que sigue a la elegida. -1 si era la ultima. */
int misiones_siguiente(play_menu *mn);
int misiones_hay_siguiente(const play_menu *mn);

/* La mision elegida se ha ganado: lo apunta. */
void misiones_apunta(play_menu *mn);

/* La presentacion de la elegida: lee sus textos y, si `con_voz`, hace sonar la suya. 0 si tiene guion. */
int misiones_presenta(play_menu *mn, int con_voz);
/* La hace sonar otra vez, o la para si suena. */
void misiones_voz(play_menu *mn);
void misiones_calla(play_menu *mn);
int misiones_hay_voz(const play_menu *mn);
int misiones_suena(const play_menu *mn);
void misiones_avanza(play_menu *mn, float dt);

/* Los textos en su zona, y cuanto se han pasado, en pixeles. */
void misiones_pinta(const play_menu *mn, ee_framebuffer *fb, const hud_zona *z, int alto);
void misiones_pasa(play_menu *mn, int pixeles);

/* ee-play-pruebas-campana.c; la carpeta de las partidas tiene que estar vacia */
int comprueba_misiones(play_menu *mn);

#endif /* EE_PLAY_MISIONES_H */
