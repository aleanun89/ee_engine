/* SPDX-License-Identifier: GPL-3.0-only */
/* El estallido de una bomba atomica o de un misil nuclear: destello, bola de fuego, onda de
 * polvo, hongo, suelo quemado y temblor de la camara. Solo es dibujo: el dano lo reparte la
 * partida. Todo sale de la hora y de la semilla, igual en 32 y en 64 bits. */
#ifndef EE_PLAY_NUCLEAR_H
#define EE_PLAY_NUCLEAR_H

#include "ee-play.h"

/* Estalla en `t0` con ese radio de dano, en celdas. Lo que cae casi a la vez en el mismo sitio
 * es un solo estallido. */
void nuclear_estalla(play_game *g, float t0, float x, float y, float radio, unsigned semilla);
/* 1 si es de un misil; 0 si es de una Furia, que no levanta hongo. */
int nuclear_es_misil(const ee_sk_estallido *s);
void nuclear_olvida(void);
void nuclear_libera(void);
/* Los que se estan dibujando, contando los que solo dejan el suelo quemado. */
int nuclear_cuantos(const play_game *g);

/* Debajo de los modelos; encima de ellos, y sobre toda la escena. */
void nuclear_pinta_suelo(play_game *g, ee_framebuffer *fb, const play_view *v);
void nuclear_pinta(play_game *g, ee_framebuffer *fb, const play_view *v);
void nuclear_pinta_destello(const play_game *g, ee_framebuffer *fb);
/* Lo que se mueve la camara ahora, en celdas. */
void nuclear_tiembla(const play_game *g, float *dx, float *dy);

/* ee-play-efectos.c; sin la GPU, solo de `fila0` a `fila1`, para repartirla entre hilos */
void efecto_pinta_imagen(ee_framebuffer *fb, const play_view *v, const ee_image *img, int suma,
		const unsigned char *tinte, const float pos[3], float lado, int alfa, unsigned semilla,
		int fila0, int fila1);
/* ee-play-navega.c: cuadrilatero sobre el suelo con un alfa, de 0 a 1, por esquina. */
void navega_cuadro(ee_framebuffer *fb, const play_view *v, const float p[4][3], uint32_t color,
		const float alfa[4]);

#endif /* EE_PLAY_NUCLEAR_H */
