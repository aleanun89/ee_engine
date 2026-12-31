/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: unidades que se ocultan y quien las descubre.
 *
 * Es una capa aparte de la vision: lo oculto no se ve aunque su celda este a la vista. Hay
 * dos clases, segun lo medido en dbobjects.dat (docs/FORMATOS.md):
 *
 * - Sumergidos: los de la familia 7 de dbfamily.dat (submarinos). Los descubre el sonar.
 * - Con sigilo: los demas con +816 distinto de cero (francotiradores, vikingos, mina
 *   naval...). Los descubre cualquiera que se acerque a esas celdas.
 *
 * Que +816 sea una distancia es una SUPOSICION: vale 2, 3 o 4 en estos y 14 en los
 * submarinos, y el manual dice que lo camuflado por el Poseidon se ve de cerca. Ningun campo
 * marca a los detectores: se toma como tal a quien puede atacar a un submarino. */
#ifndef EE_SIGILO_H
#define EE_SIGILO_H

#include "ee/economy.h"
#include "ee/ssa.h"
#include "ee/vision.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EE_FAMILIA_SUBMARINO 7u
/* Y las de las naves espaciales: capitales, transportes y portaaviones, y las corbetas. */
#define EE_FAMILIA_NAVE 56u
#define EE_FAMILIA_CORBETA 58u
#define EE_ID_SUBMARINO 250u /* el primero, para preguntar quien lo puede atacar */

/* Campos de dbobjects.dat que ee_economy no lee. Distancias en celdas del juego. */
typedef struct {
	float sigilo;       /* +816 (u32); 0 si no se oculta */
	float alcance_min;  /* +128 */
	int ataca_suelo;    /* +436, un byte: se le puede mandar atacar un punto (suposicion) */
	int sale_vertical;  /* +528 = 90: el proyectil sale hacia arriba */
} ee_sigilo_objeto;

typedef struct {
	ee_sigilo_objeto *objetos; /* por ID */
	uint32_t n;
} ee_sigilo_db;

int ee_sigilo_carga(ee_ssa *archivo, ee_sigilo_db *db);
void ee_sigilo_libera(ee_sigilo_db *db);
/* Nunca NULL: sin datos, un objeto que no se oculta. */
const ee_sigilo_objeto *ee_sigilo_de(const ee_sigilo_db *db, uint32_t id);

enum {
	EE_OCULTO_NO = 0,
	EE_OCULTO_SUMERGIDO,
	EE_OCULTO_SIGILO
};

int ee_oculto_clase(const ee_sigilo_db *db, const ee_economy_object *objeto);
/* Hasta donde descubre ese objeto a los sumergidos, en celdas del juego; 0 si no puede. No
 * pasa de su vision ni del +816 del submarino. */
float ee_sigilo_sonar(const ee_sigilo_db *db, const ee_economy_db *economia,
		const ee_economy_object *objeto);

/* Estado de una entidad que se oculta. A cero, esta oculta para todos los demas. */
typedef struct {
	float delatado;       /* segundos que le quedan a la vista */
	ee_jugadores a_quien; /* de quienes */
	/* Solo con sigilo: los que tienen a alguien a menos de +816. Lo pone quien llama, que
	 * es quien sabe buscar alrededor (en la partida, la rejilla de ee_sk_indice). */
	ee_jugadores cerca;
} ee_oculto;

/* Ha atacado: queda a la vista EE_DELATADO segundos para el atacado, los suyos y los que
 * tuvieran a la vista el sitio desde el que ataco. `atacado` puede ser -1. */
void ee_oculto_ataca(ee_oculto *o, const ee_vision *v, int atacado, float x, float y);
void ee_oculto_paso(ee_oculto *o, float dt);

/* 1 si el jugador ve a la entidad, contando la vision y la ocultacion. Es la pregunta que
 * hay que hacer antes de dibujarla, ponerla en el minimapa, pincharla o apuntarle. Sus
 * duenos y los aliados de estos la ven siempre. `o` puede ser NULL si no se oculta. Con
 * `v` NULL no hay ni niebla ni ocultacion y se ve todo; para jugar sin niebla pero con
 * submarinos ocultos, ver `sin_niebla` en ee_vision. */
int ee_oculto_ve(const ee_oculto *o, int clase, const ee_vision *v, int dueno, int jugador,
		float x, float y);
/* Los jugadores que la ven, con la misma regla. `medio`: medio lado de su huella. */
ee_jugadores ee_oculto_quien_ve(const ee_oculto *o, int clase, const ee_vision *v, int dueno,
		float x, float y, float medio);

#ifdef __cplusplus
}
#endif

#endif /* EE_SIGILO_H */
