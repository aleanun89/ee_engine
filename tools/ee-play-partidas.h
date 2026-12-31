/* SPDX-License-Identifier: GPL-3.0-only */
/* Partidas guardadas en ee-play: carpeta, lista, guardar, cargar y guardado automatico.
 * El formato es de ee/guardado.h; las pantallas, de ee-play-menu.c. */
#ifndef EE_PLAY_PARTIDAS_H
#define EE_PLAY_PARTIDAS_H

#include "ee-play-menu.h"

#define PARTIDAS_RAPIDA "rapida.eeg" /* la de F5 y F9 */
/* Segundos de partida entre un guardado automatico y el siguiente. */
#define PARTIDAS_CADA 300.0f

/* Elige la carpeta: `pedida` (--partidas) o, si es NULL, la de la carpeta portable o la del
 * usuario. Sin llamarla, o si no se puede escribir en ninguna, `mn->partidas` queda vacia: no
 * se ofrece guardar ni cargar. */
void partidas_abre(play_menu *mn, const char *pedida);

/* Vuelve a leer la lista, de mas nueva a mas vieja. Con `propias`, solo las que ha guardado el
 * jugador con nombre. */
void partidas_lista(play_menu *mn, int propias);
void partidas_libera(play_menu *mn);

/* Guarda la partida en curso; `fichero` NULL es uno nuevo. `nombre`, en latin-1. */
int partidas_guarda(play_menu *mn, const char *fichero, const char *nombre, char *error, size_t n);
/* En la automatica mas vieja de las tres. No hace nada si la partida ha terminado. */
void partidas_automatica(play_menu *mn);
/* La llama el menu en cada paso de la partida. */
void partidas_avanza(play_menu *mn);
void partidas_borra(play_menu *mn, const char *fichero);

/* Carga esa partida. Si no se puede, la que habia sigue como estaba, salvo que falle al
 * preparar un mapa que ya se habia comprobado: entonces `mn->hay_partida` queda a 0. Con
 * `solo_rapido` no abre otro mapa: devuelve 1 si hace falta. */
int partidas_carga(play_menu *mn, const char *fichero, int solo_rapido, char *error, size_t n);

/* Guarda, sobrescribe, carga y compara (--check --menu CARPETA --partidas CARPETA). */
int comprueba_partidas(play_menu *mn);

/* ee-play.c: lo que piden los caminos y olvidar donde estaba dibujado cada uno. */
float relieve(const void *datos, float x, float y);
int suelo_del_mapa(const void *datos, float x, float y);
void olvida_posiciones(void);

#endif /* EE_PLAY_PARTIDAS_H */
