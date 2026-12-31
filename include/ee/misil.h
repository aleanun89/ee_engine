/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: el misil de los submarinos nucleares (133 y 134).
 *
 * De los datos salen el alcance (24 celdas del juego, sin minimo), el golpe (800 y 1000), el
 * radio (1), los 15 segundos entre lanzamientos, la velocidad del proyectil 231 y contra que
 * sirve: todo lo de tierra y la mitad contra murallas; nada contra barcos, submarinos ni lo
 * que vuela. Segun el manual la cabeza es convencional y va contra objetivos de tierra. No se
 * ha encontrado ningun coste por disparo.
 *
 * El submarino solo ve a 3 celdas: para apuntar a algo hace falta que otro lo vea. El punto
 * queda fijado al lanzar y quien se aparta se salva. Los valores propios (altura del vuelo,
 * aviso) estan en ee/vision-valores.h. */
#ifndef EE_MISIL_H
#define EE_MISIL_H

#include "ee/economy.h"
#include "ee/sigilo.h"
#include "ee/vision.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EE_FAMILIA_ICBM 55u /* solo en la expansion */

/* Lo que lanza un objeto. Distancias en celdas de la rejilla. */
typedef struct {
	uint32_t lanzador, proyectil;
	float alcance_min, alcance;
	float radio;
	float recarga;   /* segundos */
	float velocidad; /* celdas por segundo */
	float golpe;
} ee_misil_tipo;

/* Lee lo que lanza ese objeto. `celda` es lo que mide una celda del juego en la rejilla y
 * `velocidad`, las celdas por segundo de un objeto con velocidad 1 (las dos, las de la
 * partida). Devuelve 0 si es un submarino que lanza misiles y -1 si no. */
int ee_misil_tipo_de(const ee_economy_db *economia, const ee_sigilo_db *sigilo, uint32_t objeto,
		float celda, float velocidad, ee_misil_tipo *t);

/* Por que no se puede lanzar (0 = se puede). */
enum {
	EE_MISIL_OK = 0,
	EE_MISIL_RECARGA,
	EE_MISIL_LEJOS,
	EE_MISIL_CERCA,
	EE_MISIL_FUERA,        /* del mapa */
	EE_MISIL_SIN_EXPLORAR, /* un punto que no se ha visto nunca */
	EE_MISIL_NO_SE_VE      /* un objetivo que ahora no ve nadie de los suyos */
};

/* `falta` es lo que le queda de recarga. `a_objetivo`: 1 si se apunta a una entidad y 0 si se
 * ataca el suelo. */
int ee_misil_puede(const ee_misil_tipo *t, const ee_vision *v, int jugador, float falta,
		float x0, float y0, float x1, float y1, int a_objetivo);

/* Lo que le quita la explosion a un objetivo, sin contar mejoras ni moral; 0 si no le hace
 * nada. */
float ee_misil_dano(const ee_economy_db *economia, const ee_misil_tipo *t,
		const ee_economy_object *objetivo);
/* 1 si `defensa` puede derribar ese proyectil: los de la familia ICBM, los que la tengan en
 * dbfamily.dat. Al del submarino (familia 0) no lo para nada. */
int ee_misil_interceptable(const ee_economy_db *economia, const ee_economy_object *defensa,
		const ee_economy_object *proyectil);

/* Distancia de un punto al borde de una huella girada; 0 dentro. (eje_x, eje_y) es la
 * direccion unitaria del lado a. */
float ee_misil_a_la_huella(float x, float y, float cx, float cy, float eje_x, float eje_y,
		float medio_a, float medio_b);

typedef struct {
	ee_misil_tipo tipo;
	int lanzador; /* entidad; puede haber muerto cuando llega */
	int jugador;
	float x0, y0, x1, y1;
	float total, queda;   /* segundos de vuelo */
	ee_jugadores avisados;
} ee_misil;

typedef struct {
	ee_misil *lista;
	size_t n, caben;
} ee_misiles;

void ee_misiles_libera(ee_misiles *m);
/* `amenazados`: los que tienen algo a EE_MISIL_AVISO del punto; los busca quien llama. */
void ee_misiles_lanza(ee_misiles *m, const ee_misil_tipo *t, int lanzador, int jugador,
		float x0, float y0, float x1, float y1, ee_jugadores amenazados);
/* Los hace avanzar y llama a `estalla` con cada uno que cae, en el orden en que salieron. No
 * se debe lanzar otro desde dentro. */
void ee_misiles_paso(ee_misiles *m, float dt, void (*estalla)(void *datos, const ee_misil *q),
		void *datos);
/* Donde esta y hacia donde apunta: sube, va hacia el punto y baja. `z`, sobre el suelo. */
void ee_misil_donde(const ee_misil *q, float *x, float *y, float *z, float dir[3]);

#ifdef __cplusplus
}
#endif

#endif /* EE_MISIL_H */
