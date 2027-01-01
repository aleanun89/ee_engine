/* SPDX-License-Identifier: GPL-3.0-only */
/* Mejorar las unidades por puntos: cada punto sube una estadistica de toda una familia
 * evolutiva (garrote, maza, espada corta y espada larga son una). La parte que sube cada
 * estadistica sale de dbupgrade.dat; el precio, el tiempo y los topes son propios.
 *
 * De cada familia solo se guardan numeros enteros: los puntos y lo que pesan. El valor se
 * calcula siempre desde el de los datos, asi que no se acumulan errores de redondeo. */
#ifndef EE_MEJORAS_H
#define EE_MEJORAS_H

#include <stddef.h>
#include <stdint.h>

#include "ee/economy.h"
#include "ee/ssa.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Que se mejora, en el orden de ee_economy_object.upgrade: las columnas +100 a +132 de
 * dbupgrade.dat y, para el combustible, la +140. Desde _ARMADURA van las cinco, en el orden de
 * ee_economy_object.armour. Los numeros van en las partidas guardadas y por la red. */
enum {
	EE_MEJORA_ATAQUE = 0,
	EE_MEJORA_VIDA,
	EE_MEJORA_VELOCIDAD,
	EE_MEJORA_ALCANCE,
	EE_MEJORA_ARMADURA,
	EE_MEJORA_COMBUSTIBLE = EE_MEJORA_ARMADURA + EE_ARMOURS, /* el tiempo de vuelo de un avion */
	EE_MEJORA_BLINDAJE, /* el de los portaaviones, que es propio */
	EE_MEJORA_CUANTAS
};

enum {
	EE_MEJORAS_EQUILIBRADAS = 0, /* 20 puntos, precio que crece y un rato de espera */
	EE_MEJORAS_CLASICAS,         /* 10 puntos, precio fijo y al momento */
	EE_MEJORAS_MODOS
};

/* Las cifras. Todas son de este motor, menos la parte que sube cada punto. */
#define EE_MEJORAS_BASE 10          /* puntos que suben lo que dicen los datos */
#define EE_MEJORAS_TOPE 20          /* puntos por familia en Equilibradas; en Clasicas, BASE */
#define EE_MEJORAS_POR_ESTADISTICA 10
#define EE_MEJORAS_PESO 15          /* lo que pesa un punto entero; ver ee_mejoras_peso */
#define EE_MEJORAS_PRECIO 50        /* % del coste de la unidad */
#define EE_MEJORAS_PRECIO_VIDA 100
#define EE_MEJORAS_TIEMPO 15.0f     /* segundos */
#define EE_BLINDAJE_PUNTO 0.10f     /* parte que sube el blindaje cada punto */
#define EE_BLINDAJE_TOPE 0.75f      /* lo mas que para, con todo sumado */
#define EE_MEJORAS_ENCARECE 2       /* % que sube la unidad nueva por punto por encima de BASE */

/* Las mejoras de una familia de un equipo. */
typedef struct {
	uint32_t familia; /* el primer objeto de la cadena */
	int equipo;
	int puntos[EE_MEJORA_CUANTAS];
	int peso[EE_MEJORA_CUANTAS]; /* suma de ee_mejoras_peso de sus puntos */
	int en_marcha; /* la estadistica que se esta mejorando, mas 1; 0 si ninguna */
	float falta;   /* segundos */
	float pagado[7];
} ee_mejora;

/* Solo estan las familias que han pedido alguna, por orden de equipo y de familia. */
typedef struct {
	ee_mejora *lista;
	size_t n, caben;
	int modo; /* EE_MEJORAS_* */
} ee_mejoras;

/* Pone en los objetos la parte que sube cada estadistica. -1 si no estan los datos: entonces
 * no se puede mejorar nada. */
int ee_mejoras_carga(ee_ssa *archivo, ee_economy_db *db);

void ee_mejoras_libera(ee_mejoras *m); /* conserva el modo */
/* La de esa familia, o NULL si no ha pedido ninguna. */
const ee_mejora *ee_mejoras_de(const ee_mejoras *m, int equipo, uint32_t familia);

int ee_mejoras_tope(int modo);
/* Lo que pesa el punto numero `ordinal` de la familia, desde 1: EE_MEJORAS_PESO hasta BASE y
 * cada vez menos despues. */
int ee_mejoras_peso(int ordinal);
int ee_mejoras_puntos(const ee_mejora *f); /* de toda la familia; `f` puede ser NULL */
/* Lo que se suma a la estadistica, como parte de la de los datos. */
float ee_mejoras_parte(const ee_mejora *f, int estadistica, float por_punto);
/* Precio del siguiente punto, a partir del coste sin encarecer de la unidad. */
void ee_mejoras_precio(int modo, const ee_mejora *f, int estadistica, const float coste[7],
		float precio[7]);
/* Lo que cuesta una unidad nueva con las mejoras de su familia. */
void ee_mejoras_encarece(const ee_mejora *f, float coste[7]);

/* Empieza a mejorar, ya pagado `precio`; en Clasicas se acaba en el acto. No mira los topes.
 * Devuelve 1 si ya vale. */
int ee_mejoras_empieza(ee_mejoras *m, int equipo, uint32_t familia, int estadistica,
		const float precio[7]);
/* Deja la que esta en marcha; en `pagado`, lo que hay que devolver. -1 si no hay ninguna. */
int ee_mejoras_cancela(ee_mejoras *m, int equipo, uint32_t familia, float pagado[7]);
/* Pasa el tiempo. Devuelve un bit por cada equipo al que se le ha acabado alguna. */
unsigned ee_mejoras_paso(ee_mejoras *m, float dt);
/* 1 si los numeros de la familia cuadran: para una partida guardada. */
int ee_mejoras_vale(int modo, const ee_mejora *f);

#ifdef __cplusplus
}
#endif

#endif /* EE_MEJORAS_H */
