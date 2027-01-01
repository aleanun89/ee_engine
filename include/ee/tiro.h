/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: tiros que se paran en una muralla.
 *
 * El manual dice que las murallas paran lo que se dispara contra ellas, que reciben el dano,
 * y que muchas unidades tiran por encima. Quien tira por encima sale de los datos
 * (ee_economy_object.indirect_fire): catapulta, morteros, artilleria, canon de mano... Que
 * todo lo demas que ataca de lejos vaya en linea recta es una suposicion. */
#ifndef EE_TIRO_H
#define EE_TIRO_H

#include "ee/economy.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Dice si en la celda (cx, cy) hay algo que pare el tiro. */
typedef int (*ee_tiro_para)(void *datos, int cx, int cy);

/* Lo que pierde de alcance quien tira por encima de una muralla enemiga, en celdas del marco
 * del juego. Regla propia, como que los arqueros tiren por encima. */
#define EE_TIRO_ENCIMA 1.0f

/* 1 si a lo que dispara `tirador` contra `objetivo` lo puede parar una muralla: ataca de
 * lejos, en linea recta, no con flechas, y sin que ninguno de los dos vuele. */
int ee_tiro_rasante(const ee_economy_object *tirador, const ee_economy_object *objetivo);
/* 1 si pasa por encima: flechas y tiro parabolico, sin que ninguno de los dos vuele. */
int ee_tiro_por_encima(const ee_economy_object *tirador, const ee_economy_object *objetivo);

/* Recorre las celdas de la recta de (a0, b0) a (a1, b1), en el marco del juego, sin mirar
 * la de salida ni la de llegada. Devuelve 1 si alguna para el tiro y deja en (*cx, *cy) la
 * primera. */
int ee_tiro_cortado(float a0, float b0, float a1, float b1, ee_tiro_para para, void *datos,
		int *cx, int *cy);

#ifdef __cplusplus
}
#endif

#endif /* EE_TIRO_H */
