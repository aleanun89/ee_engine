/* SPDX-License-Identifier: GPL-3.0-only */
/* Lo que se mueve en la escena de ee-play sin ser de la partida: que fotograma ensena
 * cada unidad, los proyectiles en vuelo, los fogonazos y explosiones, los caidos, los
 * escombros y los andamios.
 *
 * No cambia nada de la partida: la mira despues de cada paso y deduce los disparos y las
 * bajas. Todo depende solo de su tiempo y del numero de cada entidad: la misma partida da
 * siempre las mismas imagenes, en 32 y en 64 bits. */
#ifndef EE_PLAY_EFECTOS_H
#define EE_PLAY_EFECTOS_H

#include "ee-play.h"
#include "ee/animaciones.h"
#include "ee/sombras.h"

/* Topes: al llenarse, lo nuevo ocupa el sitio de lo mas viejo. */
#define EE_PLAY_PROYECTILES 512
#define EE_PLAY_PARTICULAS 1024
#define EE_PLAY_CAIDOS 256
#define EE_PLAY_ESCOMBROS 256

/* Instante de la partida que se esta dibujando, en segundos. */
float tiempo_vista(const play_game *g);

/* Los llaman prepara_modelos y libera_modelos. */
void efectos_prepara(play_game *g);
void efectos_libera(void);
/* Quita todo lo que hay en el aire y por el suelo: la partida es otra. */
void efectos_olvida(void);
const ee_animaciones *efectos_datos(void);

/* Mira que ha cambiado en la partida desde la ultima vez. La llama pinta_escena; quien da
 * varios pasos seguidos sin dibujar la llama tras cada uno para no perderse las bajas. Si
 * el reloj va hacia atras, empieza de nuevo. */
void efectos_avanza(play_game *g);

/* Modelo y fotograma con los que se ve una entidad; `base` es su modelo de siempre.
 * `retroceso` (o NULL) recibe lo que se echa atras al disparar, en celdas. */
/* Modelo y fotograma de un objeto del mapa: los animales y los peces grandes, vivos. */
play_model *pose_objeto(play_game *g, size_t indice, play_model *base, int *fotograma);
play_model *pose_entidad(play_game *g, const ee_sk_entity *e, size_t indice, play_model *base,
		int *fotograma, float *retroceso);
/* Fila de animacion (EE_ANIM_*) de lo que hace ahora la entidad. */
int accion_entidad(const play_game *g, const ee_sk_entity *e);

/* Dentro de pinta_escena: sombras, modelos (en la capa de bordes suaves) y luces y humo
 * (al final, sobre el bufer). */
void efectos_sombras(play_game *g, ee_sombras *s, const play_view *v);
void efectos_pinta_modelos(play_game *g, ee_framebuffer *fb, const play_view *v);
void efectos_pinta_luces(play_game *g, ee_framebuffer *fb, const play_view *v);

/* Cuantos hay ahora, para las pruebas. */
typedef struct {
	int proyectiles, particulas, caidos, escombros;
	int a_murallas; /* proyectiles que van a dar a una */
	unsigned long disparos; /* golpes de cualquier clase, desde el principio */
	unsigned long lanzados; /* de ellos, los que llevan proyectil */
} efectos_cuenta;
void efectos_cuentas(const play_game *g, efectos_cuenta *c);

/* Para lo que no sale de disparos ni de bajas (ee-play-religion.c). `efecto_cerca` dice si
 * vale la pena crear nada ahi. */
int efecto_cerca(float x, float y);
unsigned efecto_mezcla(unsigned a, unsigned b);
float efecto_azar(unsigned semilla, unsigned cual); /* de 0 a 1 */
/* La imagen de un grafico, que nace en `t0` y dura `vida`; los tamanos, en celdas. */
void efecto_imagen(int grafico, float t0, float vida, const float pos[3], const float vel[3],
		float desde, float hasta, float alfa, unsigned semilla);
/* Lanza el proyectil `objeto` de un punto a otro, con su estela y su explosion. */
void efecto_bola(play_game *g, uint32_t objeto, float t0, float dura, const float de[3],
		const float a[3], unsigned semilla);
/* El efecto `id` de dbgfxeffects.dat en el suelo de (x, y). El tiempo atmosferico, los rayos y otros
 * tipos no se dibujan. */
void efecto_de_datos(play_game *g, int id, float x, float y);
/* 1 si el arma de ese hueco (regla extra) tira entre `antes` y `t`: cuando, y su numero. */
int arma_dispara(const ee_sk_match *m, size_t i, int hueco, float antes, float t, float *cuando,
		unsigned *n);
const ee_image *efecto_textura(play_game *g, int grafico);

/* ee-play-modelos.c */
play_model *modelo_por_grafico(play_game *g, uint32_t id);
play_model *modelo_de_epoca(play_game *g, uint32_t object_id, unsigned epoca);
play_model *modelo_de_fila(play_game *g, uint32_t id, int fila, play_model *base);
/* El modelo `fichero` con la textura de ese grafico, que en los datos no lo cita, oscurecida
 * por `tinte`. */
play_model *modelo_con_fichero(play_game *g, uint32_t id, const char *fichero,
		const unsigned char tinte[3]);
play_model *modelo_quemado(play_game *g, uint32_t id, play_model *base);
uint32_t grafico_entidad(play_game *g, const ee_sk_entity *e);
void dibuja_modelo_libre(play_game *g, ee_framebuffer *fb, const play_view *v,
		const play_model *pm, const float pos[3], const float *apunta, float dir_x, float dir_y,
		float pendiente, float escala, int equipo, int fotograma, int mezcla);

/* ee-play-pruebas-animaciones.c */
int comprueba_animaciones(play_game *g);

#endif /* EE_PLAY_EFECTOS_H */
