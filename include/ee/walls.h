/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: murallas y puertas.
 *
 * Las murallas van en el marco del juego, una pieza por celda, con ocho giros
 * posibles. Medido en las 63 misiones (docs/FORMATOS.md): una pieza con dos
 * vecinas opuestas va recta en esa direccion; en esquinas, cruces y extremos va
 * el poste conector. Una puerta son cinco celdas en linea, con un poste en cada
 * punta mirando hacia dentro. */
#ifndef EE_WALLS_H
#define EE_WALLS_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EE_MURO_RECTO 0
#define EE_MURO_DIAGONAL 1
#define EE_MURO_CONECTOR 2

/* Celdas de una puerta. */
#define EE_PUERTA_CELDAS 5

/* Dice si hay una pieza (muralla o puerta) en la celda (x, y). */
typedef int (*ee_muro_hay)(void *datos, int x, int y);

/* Las ocho direcciones del marco del juego: 0 = +Y y siguen de 45 en 45 grados
 * hacia +X. Las cuatro primeras y las cuatro ultimas son opuestas dos a dos. */
extern const int ee_muro_dir[8][2];

/* Direcciones (un bit cada una) en las que la celda (x, y) se une a otra. Una
 * vecina en diagonal solo cuenta si no se llega ya a ella por un lado. */
unsigned ee_muro_enlaces(ee_muro_hay hay, void *datos, int x, int y);

/* Pieza que le toca a una celda con esos enlaces y, en *dir, su direccion
 * (0..3; 0 en los conectores). */
int ee_muro_pieza(unsigned enlaces, int *dir);

/* Celdas de una linea de muralla de (x0, y0) a (x1, y1), ambas incluidas: un
 * tramo recto y otro en diagonal, para que solo haya un quiebro. Devuelve
 * cuantas tiene; escribe como mucho `max`. */
size_t ee_muro_linea(int x0, int y0, int x1, int y1, int (*celdas)[2], size_t max);

/* Busca sitio para una puerta en la muralla que pasa por (x, y): cinco celdas
 * seguidas en linea recta que la incluyan, lo mas centradas posible y sin
 * esquinas ni cruces. Devuelve la direccion (0..3) y las celdas en orden, o -1. */
int ee_muro_sitio_puerta(ee_muro_hay hay, void *datos, int x, int y,
		int celdas[EE_PUERTA_CELDAS][2]);

/* Direccion de la rejilla del .scn (vector unidad) que corresponde a una de las
 * ocho direcciones del marco del juego. */
void ee_muro_dir_rejilla(int dir, float *x, float *y);

/* Modelo de una pieza a partir del de la muralla o la puerta recta:
 * "models/bld_wall_04" -> "models/bld_connector_04", "models/bld_wall_diag_04";
 * "models/bld_gates_04" -> "models/bld_gates_diag_04". 0 si va bien, -1 si el
 * modelo no es de muralla ni de puerta o no cabe. */
int ee_muro_modelo(const char *recto, int pieza, char *out, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* EE_WALLS_H */
