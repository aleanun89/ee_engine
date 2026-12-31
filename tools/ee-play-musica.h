/* SPDX-License-Identifier: GPL-3.0-only */
/* Musica de fondo de ee-play: los .mp3 de una carpeta del usuario.
 *
 * El hilo del audio (ee-play-sonido.c) decodifica y deja las muestras en una cola; el
 * mezclador las recoge. Que tema toca lo decide musica_avanza, con su propio azar: no mira ni cambia nada de la
 * partida. Sin carpeta o sin temas, ninguna funcion hace nada. Ver docs/SONIDO.md. */
#ifndef EE_PLAY_MUSICA_H
#define EE_PLAY_MUSICA_H

#include "ee/mezclador.h"

/* Que musica pide el momento. */
enum {
	MUSICA_MENU = 0,
	MUSICA_CALMA,
	MUSICA_COMBATE,
	MUSICA_VICTORIA,
	MUSICA_DERROTA,
	MUSICA_LISTAS
};

/* --musica: de que carpeta salen los temas. */
void musica_carpeta(const char *carpeta);
/* Busca una carpeta `Musica` dentro de la del juego, si no se ha pedido otra. */
void musica_busca(const char *carpeta_juego);

/* Lee la lista y se engancha al mezclador, que tiene que estar parado. */
void musica_abre(ee_mezclador *mezcla, unsigned semilla);
/* Con la salida ya cerrada y sin nadie en musica_rellena. */
void musica_cierra(void);
/* Decodifica un poco mas, siempre desde el mismo hilo; hay que llamarla varias veces por
 * segundo. 1 si aun cabe mas y conviene volver pronto. */
int musica_rellena(void);

/* Pasan `segundos`. En partida, `escena` es MUSICA_CALMA: el combate lo pone musica_pelea. */
void musica_avanza(int escena, float segundos);
/* Hay pelea: 1 es un golpe a la vista. */
void musica_pelea(float cuanta);
/* Empieza otra partida: lo de antes no cuenta. */
void musica_olvida_pelea(void);

/* 1 si hay temas. */
int musica_hay(void);

#endif /* EE_PLAY_MUSICA_H */
