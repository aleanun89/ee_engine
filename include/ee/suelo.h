/* SPDX-License-Identifier: GPL-3.0-only */
/* Suelo del mapa: malla del rombo, texturas por celda con transiciones, agua y
 * dibujo solo de lo visible.
 *
 * La geometria sale de la semirrejilla del rombo (docs/FORMATOS.md, "Bloque
 * 1"): los puntos (i, j) con i + j impar son los vertices y los de i + j par
 * los centros de las celdas, en la posicion (i / 2, j / 2) de la rejilla. */
#ifndef EE_SUELO_H
#define EE_SUELO_H

#include "ee/render.h"
#include "ee/scn.h"
#include "ee/ssa.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EE_SUELO_MAX_NIVELES 12
#define EE_SUELO_MAX_FOTOGRAMAS 16
#define EE_SUELO_LEJOS 3
#define EE_SUELO_AGUA_LADO 256

/* Una textura del suelo: el mosaico entero de un tipo, cuadrado y de lado
 * potencia de dos. Los tipos que usan la misma ruta comparten la capa. */
typedef struct {
	ee_image imagen;
	const unsigned char *nivel[EE_SUELO_MAX_NIVELES]; /* NULL si no hay textura */
	int n_niveles;
	int lado;                /* texeles del mosaico en el nivel 0 */
	int celdas;              /* celdas del rombo que cubre el mosaico */
	unsigned char media[3];  /* color medio */
	int brillo;              /* brillo medio, 0..255 */
} ee_suelo_capa;

typedef struct {
	float zmin, zmax;
} ee_suelo_bloque;

typedef struct {
	unsigned ancho, alto;  /* celdas de la rejilla */
	size_t paso;           /* 2 * ancho + 1: puntos por fila */
	float *z;              /* altura de cada punto */
	float *luz;            /* luz del relieve por la variacion de tono */
	unsigned char *capa;   /* capa de cada celda (puntos de i + j par) */
	unsigned char *marca;  /* EE_SUELO_MEZCLA y EE_SUELO_AGUA de cada celda */

	ee_suelo_capa *capas;
	unsigned n_capas;
	unsigned n_texturas;   /* capas con textura del juego */

	/* dibujo del agua: brillo de cada fotograma (128 = el medio) sobre
	 * EE_SUELO_AGUA_LADO x EE_SUELO_AGUA_LADO texeles, con sus niveles reducidos
	 * detras */
	unsigned char *agua;
	unsigned n_agua;       /* fotogramas */

	unsigned char *medio;  /* color de cada punto sin textura, ya iluminado */
	/* el mismo color en los puntos de la rejilla para la vista lejana, con un
	 * punto cada 1, 2 y 4 celdas */
	unsigned char *lejos[EE_SUELO_LEJOS];

	ee_suelo_bloque *bloques;
	unsigned bloques_x, bloques_y;
} ee_suelo;

#define EE_SUELO_MEZCLA 1 /* alguna celda vecina tiene otra capa */
#define EE_SUELO_AGUA 2   /* algun vertice esta por debajo del nivel del agua */

typedef struct {
	unsigned bloques, bloques_dibujados;
	unsigned long triangulos;
	int lejano; /* 0 = con texturas; 1, 2 o 4 = vista lejana, celdas por punto */
} ee_suelo_medida;

/* Prepara el suelo de un mapa. `archivo` tiene db/dbterrain.dat y las texturas;
 * las que falten se buscan en `reserva` (puede ser NULL). 0 si va bien. */
int ee_suelo_crea(ee_suelo *s, const ee_scn_terrain *t, ee_ssa *archivo, ee_ssa *reserva);
void ee_suelo_libera(ee_suelo *s);

/* Dibuja el suelo y el agua. `tiempo`, en segundos, mueve el agua. El bufer de
 * profundidad se queda con el fondo, no con la superficie del agua. `medida`
 * puede ser NULL. */
void ee_suelo_pinta(const ee_suelo *s, ee_framebuffer *fb, const ee_camera *cam, float tiempo,
		ee_suelo_medida *medida);

/* ---- mallas para dibujarlo con la GPU (src/gpu.c) */

#define EE_SUELO_CELDAS_BLOQUE 16 /* lado de un bloque de `bloques` */
#define EE_SUELO_CELDAS_LEJOS 64  /* y de los de la vista lejana */
#define EE_SUELO_CAPAS_GRUPO 6
#define EE_SUELO_LUZ_MAXIMA 2.0f

/* `luz` va de 0 a 65535 por EE_SUELO_LUZ_MAXIMA. `peso`, de 0 a 255, es lo que cuenta cada capa
 * de su grupo; en la vista lejana, el color ya iluminado. */
typedef struct {
	float x, y, z;
	unsigned short luz, nada;
	unsigned char peso[8];
} ee_suelo_vertice;

/* Triangulos que mezclan las mismas capas. `n_capas` es 0 en la vista lejana. */
typedef struct {
	unsigned char capa[EE_SUELO_CAPAS_GRUPO];
	int n_capas;
	unsigned primero, cuantos; /* indices */
} ee_suelo_grupo;

typedef struct {
	ee_suelo_vertice *vertices;
	unsigned short *indices;
	ee_suelo_grupo *grupos;
	unsigned n_vertices, n_indices, n_grupos;
} ee_suelo_malla;

/* Malla del bloque (bx, by), con la misma forma y las mismas transiciones que dibuja
 * ee_suelo_pinta de cerca. */
void ee_suelo_malla_cerca(const ee_suelo *s, unsigned bx, unsigned by, ee_suelo_malla *m);
/* La de la vista lejana, por bloques de EE_SUELO_CELDAS_LEJOS y con un punto cada
 * 1 << `nivel` celdas. */
void ee_suelo_malla_lejos(const ee_suelo *s, unsigned bx, unsigned by, int nivel, ee_suelo_malla *m);
void ee_suelo_malla_libera(ee_suelo_malla *m);

#ifdef __cplusplus
}
#endif

#endif /* EE_SUELO_H */
