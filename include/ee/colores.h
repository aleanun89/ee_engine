/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: el color de cada jugador.
 *
 * Los 16 primeros colores de db/dbcolortable.dat son los de los jugadores 1 a 16. Aqui el
 * jugador j, de 0 a 15, usa la fila j. */
#ifndef EE_COLORES_H
#define EE_COLORES_H

#include <stdint.h>

#include "ee/ssa.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EE_COLORES_JUGADORES 16

/* 0xRRGGBB, como los de ee-play. */
typedef struct {
	uint32_t color[EE_COLORES_JUGADORES];
} ee_colores;

/* La paleta propia, que no necesita datos. */
void ee_colores_propios(ee_colores *c);
/* La del juego. La fila que falte o no cuadre se queda con el color propio. Devuelve cuantas
 * se han leido: 16 si va bien, 0 si no esta la tabla. */
int ee_colores_carga(ee_ssa *archivo, ee_colores *c);

/* Nombre en latin-1 del color del jugador en la paleta del juego, para el menu. */
const char *ee_colores_nombre(int jugador);

/* Numero del color de la paleta mas parecido a (r, g, b), de 0 a 1: el .scn guarda el
 * color de cada jugador asi. */
int ee_colores_busca(const ee_colores *c, const float rgb[3]);

/* Colores por relacion, para quien prefiera ver de que lado esta cada uno. `relacion` es
 * EE_REL_*; `propio`, 1 si es del jugador local. */
uint32_t ee_colores_relacion(int relacion, int propio);

/* Lo distintos que se ven dos colores: 0 si son el mismo, unos 765 entre blanco y negro.
 * Aproximacion entera, igual en 32 y 64 bits. */
int ee_colores_distancia(uint32_t a, uint32_t b);

#ifdef __cplusplus
}
#endif

#endif /* EE_COLORES_H */
