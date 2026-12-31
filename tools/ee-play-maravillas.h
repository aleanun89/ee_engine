/* SPDX-License-Identifier: GPL-3.0-only */
/* Heroes y maravillas en ee-play: que dice la interfaz de cada uno, los avisos de obra y el
 * reloj de la victoria. Las reglas estan en src/skirmish-maravillas.c. */
#ifndef EE_PLAY_MARAVILLAS_H
#define EE_PLAY_MARAVILLAS_H

#include "ee-play.h"

/* Lo que hace la maravilla o el heroe `id`, o una cadena vacia si no es ninguno. */
void maravillas_hace(const ee_sk_match *m, uint32_t id, char *buf, size_t n);
/* Que falta para ganar con ellas, si esta partida se puede ganar asi; si no, cadena vacia. */
void maravillas_meta(const ee_sk_match *m, char *buf, size_t n);
/* La linea `k` del reloj: una por bando con la cuenta atras en marcha. 0 si no hay tantas;
 * `team` es uno de los de ese bando, el jugador de la pantalla si es el suyo. */
int maravillas_reloj(const play_game *g, int k, int *team, char *buf, size_t n);
/* Avisa de las que alguien empieza o acaba, y marca donde. 1 si ha escrito un aviso. */
int maravillas_vigila(play_game *g);
/* Como ha acabado la partida, si ha sido por esto; si no, 0. */
int maravillas_final(const play_game *g, char *buf, size_t n);

#endif /* EE_PLAY_MARAVILLAS_H */
