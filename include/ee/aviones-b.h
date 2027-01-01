/* SPDX-License-Identifier: GPL-3.0-only */
/* Las versiones B de los aviones de los portaaviones: los mismos, pero con bombas. No estan en
 * los datos del juego: se montan al cargarlos a partir del avion normal, con numeros propios.
 *
 * Llevan EE_AVION_B_BOMBAS y, gastadas, vuelven a su barco a por mas. Cuestan un 10 % mas. */
#ifndef EE_AVIONES_B_H
#define EE_AVIONES_B_H

#include <stdint.h>

#include "ee/economy.h"
#include "ee/techtree.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Sus objetos van detras de los de los datos, que no llegan a tantos. */
#define EE_CORSAIR_B_ID 900u
#define EE_F14_B_ID 901u
#define EE_AVENGER_B_ID 902u

#define EE_AVION_B_BOMBAS 3
#define EE_AVION_B_PRECIO 110 /* % de lo que cuesta el normal */

/* El avion del que sale esa version B; 0 si no es una. */
uint32_t ee_avion_b_normal(uint32_t id);
/* La version B de ese avion; 0 si no tiene. */
uint32_t ee_avion_b_de(uint32_t normal);
/* Su nombre, o NULL si no es una. */
const char *ee_avion_b_nombre(uint32_t id);

/* Las anaden a lo leido de los datos; lo que no este, se queda sin ellas. */
void ee_aviones_b_objetos(ee_economy_db *db);
void ee_aviones_b_tecnologias(ee_techtree_db *db);

#ifdef __cplusplus
}
#endif

#endif /* EE_AVIONES_B_H */
