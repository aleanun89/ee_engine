/* SPDX-License-Identifier: GPL-3.0-only */
/* Aspecto de la escena de ee-play: sombras y bordes suaves. */
#ifndef EE_PLAY_ESCENA_H
#define EE_PLAY_ESCENA_H

#include "ee-play.h"
#include "ee/sombras.h"
#include "ee/suavizado.h"

/* Direccion hacia el sol. Es algo mas lateral que la luz con la que src/suelo.c
 * calcula el relieve: con aquella las sombras caen detras de los edificios y
 * apenas se ven desde la camara. */
#define EE_PLAY_SOL_X 0.58f
#define EE_PLAY_SOL_Y -0.34f
#define EE_PLAY_SOL_Z 0.74f

/* ee-play-escena.c. Las dos cosas estan activadas de partida. */
void escena_opciones(int sombras, int suavizado);
void escena_libera(void);
/* De los que van en un barco solo se ven los primeros aviones de la cubierta. */
int escena_se_dibuja(const ee_sk_match *m, const ee_sk_entity *e);

/* ee-play-modelos.c */

/* Capa en la que se dibujan los modelos en vez de en el bufer que se les pasa;
 * NULL la quita. Su destino tiene que ser ese mismo bufer. */
/* La camara de la partida para una imagen de w x h. */
void prepara_vista(const play_game *g, play_view *v, int w, int h);
void modelos_en_capa(ee_suavizado *capa);
/* La hora de las piezas que giran solas: helices, radares, bancos de peces. */
void modelos_reloj(float t);
/* Triangulos de modelos por fotograma: por software o con la GPU. */
unsigned long tope_triangulos(void);
/* Anaden a `s` la sombra de lo que dibujan dibuja_modelo y dibuja_modelo_entidad.
 * La segunda devuelve 1 si la entidad tiene modelo. */
void sombra_modelo(const play_game *g, ee_sombras *s, const play_model *pm, int fotograma, float x,
		float y, float dir_x, float dir_y, float escala);
int sombra_modelo_entidad(play_game *g, ee_sombras *s, const ee_sk_entity *e, size_t indice);

#endif /* EE_PLAY_ESCENA_H */
