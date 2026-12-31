/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: que ve y que ha explorado cada jugador.
 *
 * Una rejilla sobre el mapa con un bit por jugador en cada celda: explorado y a la vista, y
 * si se pide, lo que alcanza su sonar (ee/sigilo.h). La vision de los aliados no se guarda:
 * se suma al preguntar, con la mascara de cada jugador, y cambiar de alianza no obliga a
 * rehacer nada.
 *
 * Lo que se ve se rehace cada EE_VISION_PERIODO en otra capa, unas cuantas entidades en cada
 * paso, y se cambia de golpe al terminar. No mira el relieve. Una vision NULL es la partida
 * sin niebla: todo esta a la vista. Solo usa sumas, productos y raices: da lo mismo en 32 y
 * en 64 bits. */
#ifndef EE_VISION_H
#define EE_VISION_H

#include <stddef.h>
#include <stdint.h>

#include "ee/vision-valores.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EE_VISION_JUGADORES 16

typedef uint16_t ee_jugadores; /* un bit por jugador */
#define EE_JUGADOR(j) ((ee_jugadores)(1u << (j)))

enum {
	EE_SIN_EXPLORAR = 0,
	EE_EXPLORADO, /* se vio, pero ahora no: niebla */
	EE_A_LA_VISTA
};

/* Lo que mira una entidad. Los radios, en celdas de la rejilla, desde su centro. */
typedef struct {
	float x, y;
	float radio;
	float sonar; /* 0 si no descubre a los sumergidos */
	int jugador;
	/* Ademas, hasta donde ve solo donde `cuenta` dice que si, con lo sumergido; 0 si no */
	float lejos;
	int (*cuenta)(const void *datos, float x, float y);
} ee_vision_ojo;

/* Rellena el ojo de la entidad `i`, que llega a ceros; 0 si no mira (muerta, en obras, dentro de otra...). */
typedef int (*ee_vision_ojo_de)(const void *datos, size_t i, ee_vision_ojo *ojo);
/* 1 si se puede ir a ese punto. */
typedef int (*ee_vision_pasa)(const void *datos, float x, float y);

typedef struct {
	int sin_niebla;      /* 1: todo a la vista; el sonar sigue contando */
	int celda;           /* lado de una celda de vision, en celdas de la rejilla */
	int columnas, filas;
	float ancho, alto;
	ee_jugadores *explorado, *visible, *nuevo;
	ee_jugadores *sonar, *sonar_nuevo; /* NULL si se creo sin sonar */
	ee_jugadores aliados[EE_VISION_JUGADORES]; /* de quien recibe la vista; el incluido */
	size_t cursor;       /* siguiente entidad de esta vuelta */
	float avance;        /* segundos de esta vuelta */
	uint32_t vueltas;    /* las terminadas */
	int columnas_bloque, filas_bloque;
	uint32_t *visto;     /* vuelta en la que cada jugador vio cada bloque; 0, nunca */
} ee_vision;

/* `ancho` y `alto` en celdas de la rejilla. Devuelve -1 si no son validos. */
int ee_vision_crea(ee_vision *v, float ancho, float alto, int con_sonar);
void ee_vision_libera(ee_vision *v);
/* Memoria reservada, en bytes. */
size_t ee_vision_memoria(const ee_vision *v);

/* Jugadores cuya vista recibe `jugador`. El siempre esta. */
void ee_vision_alia(ee_vision *v, int jugador, ee_jugadores aliados);
/* Da el mapa por explorado para esos jugadores; la niebla sigue. */
void ee_vision_revela(ee_vision *v, ee_jugadores quienes);

/* Avanza `dt` segundos. Devuelve 1 si ha terminado una vuelta y lo que se ve ha cambiado. */
int ee_vision_paso(ee_vision *v, ee_vision_ojo_de ojo, const void *datos, size_t n, float dt);
/* Una vuelta entera de una vez: al empezar la partida o al cargarla. */
void ee_vision_completa(ee_vision *v, ee_vision_ojo_de ojo, const void *datos, size_t n);

/* EE_SIN_EXPLORAR, EE_EXPLORADO o EE_A_LA_VISTA para el jugador, con lo de sus aliados. */
int ee_vision_estado(const ee_vision *v, int jugador, float x, float y);
int ee_vision_ve(const ee_vision *v, int jugador, float x, float y);
/* 1 si alcanza ese punto el sonar del jugador o de un aliado. */
int ee_vision_sonar(const ee_vision *v, int jugador, float x, float y);
/* Todos los que ven algo de una huella de medio lado `medio` centrada ahi. */
ee_jugadores ee_vision_quien_ve(const ee_vision *v, float x, float y, float medio);
/* Los que reciben la vista de `jugador`, el incluido. */
ee_jugadores ee_vision_companeros(const ee_vision *v, int jugador);

/* Velo para dibujar, un byte por celda de vision (columnas x filas): 0 sin explorar,
 * EE_VELO_NIEBLA explorado, 255 a la vista. Cada byte se acerca a su valor en `paso` como
 * mucho, para que la niebla no salte. Devuelve cuantos han cambiado. */
#define EE_VELO_NIEBLA 128
size_t ee_vision_velo(const ee_vision *v, int jugador, unsigned char *velo, int paso);

/* A donde mandar a un explorador que esta en (x, y): el centro del bloque sin ver mas
 * cercano y, si los ha visto todos, el que hace mas que no ve. `pasa` puede ser NULL.
 * Devuelve EE_SIN_EXPLORAR o EE_EXPLORADO segun cual sea, o -1 si no hay a donde ir. */
int ee_vision_por_explorar(const ee_vision *v, int jugador, float x, float y,
		ee_vision_pasa pasa, const void *datos, float *ox, float *oy);

#ifdef __cplusplus
}
#endif

#endif /* EE_VISION_H */
