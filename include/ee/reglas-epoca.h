/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: que pide y cuanto tarda avanzar de epoca.
 *
 * Reglas sueltas, sin partida: reciben la fila del arbol, lo que tiene el equipo y lo que
 * lleva hecho. Lo medido esta en docs/FORMATOS.md; lo que es suposicion se dice aqui.
 *
 * - Se investiga en un edificio de la lista de la fila (centro de ciudad o capitolio),
 *   terminado, y tarda el tiempo de la fila.
 * - Pide `advance_buildings` edificios, dos en todas las epocas, sin contar casas,
 *   murallas, puertas, torres ni graneros. Que tengan que ser nuevos en cada epoca sale
 *   de la partida guiada del manual, que pide otros dos para la siguiente. Suposicion: que
 *   las granjas tampoco cuentan.
 * - Pueden ser dos iguales: cuarteles, templos y asentamientos se levantan en todas las
 *   epocas, asi que ninguna se queda sin edificios que construir.
 * - Los dos primeros avances de cada equipo cuestan menos: ee_variante. */
#ifndef EE_REGLAS_EPOCA_H
#define EE_REGLAS_EPOCA_H

#include <stdint.h>

#include "ee/ssa.h"
#include "ee/techtree.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Filas de dbgamevariant.dat, por su identificador (+100). */
enum {
	EE_VARIANTE_NORMAL = 1,   /* "Standard" */
	EE_VARIANTE_TORNEO = 2,   /* "Tournament" */
	EE_VARIANTE_ESCENARIO = 5 /* "Scenarios" */
};

#define EE_VARIANTE_AVANCES 2

typedef struct {
	/* Parte del coste que se paga en el primer avance y en el segundo. */
	float avance[EE_VARIANTE_AVANCES];
} ee_variante;

/* Filas de dbstartingresources.dat, por su identificador (+100). */
enum {
	EE_RESERVAS_NORMAL_BAJA = 1,
	EE_RESERVAS_NORMAL_ALTA = 2,
	EE_RESERVAS_TORNEO_BAJA = 3,
	EE_RESERVAS_COMBATE = 4, /* "Death Match" */
	EE_RESERVAS_TORNEO_DEFENSA = 7
};

/* Lee una variante o unas reservas iniciales (indices EE_RESOURCE_*). 0 si va bien; -1 si
 * falta el archivo, no cuadra o no tiene esa fila, y entonces `out` queda en lo neutro:
 * los avances a su precio y las reservas a cero. */
int ee_variante_carga(ee_ssa *archive, uint32_t id, ee_variante *out);
int ee_reservas_carga(ee_ssa *archive, uint32_t id, float out[EE_TECHTREE_RESOURCES]);

/* 1 si el edificio es de los que cuentan para avanzar. `familia` es ee_economy_object.family. */
int ee_epoca_cuenta(uint32_t object_id, uint32_t familia);

/* Lo que paga por la fila de la epoca un equipo que ya ha avanzado `avances` veces en esta
 * partida. `v` puede ser NULL. */
void ee_epoca_coste(const ee_tech_node *fila, const ee_variante *v, int avances,
		float coste[EE_TECHTREE_RESOURCES]);

/* Por que no se puede empezar a avanzar. */
enum {
	EE_EPOCA_OK = 0,
	EE_EPOCA_ULTIMA,           /* no hay epoca siguiente */
	EE_EPOCA_EN_CURSO,
	EE_EPOCA_SIN_CENTRO,       /* sin centro de ciudad ni capitolio terminado */
	EE_EPOCA_FALTAN_EDIFICIOS,
	EE_EPOCA_FALTAN_RECURSOS
};

/* `fila` es la de la epoca siguiente, o NULL si no la hay; `nuevos`, los edificios que
 * cuentan y se han terminado desde que se llego a la epoca actual. */
int ee_epoca_estado(const ee_tech_node *fila, int en_curso, int hay_centro, int nuevos,
		const float coste[EE_TECHTREE_RESOURCES], const float reservas[EE_TECHTREE_RESOURCES]);

/* Un avance en marcha. */
typedef struct {
	int en_curso;
	int edificio; /* donde se investiga: el numero que le de quien llama */
	float total, falta; /* segundos */
	float pagado[EE_TECHTREE_RESOURCES];
} ee_avance;

enum {
	EE_AVANCE_NADA = 0,  /* no hay ninguno en marcha */
	EE_AVANCE_SIGUE,
	EE_AVANCE_COMPLETO,  /* en este paso se llega a la epoca */
	EE_AVANCE_ANULADO    /* el edificio ha caido: hay que devolver `pagado` */
};

void ee_avance_empieza(ee_avance *a, int edificio, float segundos,
		const float coste[EE_TECHTREE_RESOURCES]);
/* Un paso de `dt` segundos. `en_pie` dice si el edificio sigue siendo del equipo y vale
 * para avanzar. Con EE_AVANCE_COMPLETO y EE_AVANCE_ANULADO el avance deja de estar en
 * curso y `pagado` conserva lo que costo. Que se devuelva todo al caer el edificio es una
 * suposicion, la misma que ya hace el motor con las tecnologias. */
int ee_avance_paso(ee_avance *a, float dt, int en_pie);
/* Lo anula quien juega: deja de estar en curso y `pagado` es lo que hay que devolver. 0 si
 * no habia ninguno. */
int ee_avance_anula(ee_avance *a);

#ifdef __cplusplus
}
#endif

#endif /* EE_REGLAS_EPOCA_H */
