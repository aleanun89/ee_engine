/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: los sacerdotes convierten enemigos.
 *
 * No conoce la partida. De los datos: el alcance, el poder y su recarga, lo que tarda
 * (`convierte`) y a que familias se puede. El manual dice que cualquiera acaba convencido
 * si se le da tiempo, que los barcos y los aviones no, y que despues de cada conversion hay
 * que descansar: por eso no hay azar. Lo demas son VALORES PROPIOS y estan juntos en
 * `ee_conversion_normal`.
 */
#ifndef EE_CONVERSION_H
#define EE_CONVERSION_H

#include "ee/religion.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
	float coste;     /* poder que gasta cada conversion; intentarlo es gratis */
	/* por cuanto se multiplica el tiempo de los datos */
	float persona;   /* cuenta 1 para la poblacion */
	float pesado;    /* cuenta 2 o mas: caballeria y maquinas */
	float religioso; /* sacerdotes y profetas */
	float edificio;
	float margen;    /* celdas de mas a las que se puede alejar la victima sin cortarlo */
	float olvido;    /* segundos que tarda en perderse todo lo avanzado, si se corta */
	/* 1 si se pueden convertir. Los datos dejan los tres; el manual, los barcos no */
	int heroes, barcos, maravillas;
	int capitolio;   /* quitarselo a alguien es ganarle la partida */
} ee_conversion_reglas;

extern const ee_conversion_reglas ee_conversion_normal;

/* Por que no se puede convertir a alguien. */
enum {
	EE_CONV_SE_PUEDE = 0,
	EE_CONV_NO_CONVIERTE,    /* el que lo intenta no sabe */
	EE_CONV_NO_ENEMIGO,
	EE_CONV_INMUNE,          /* robots, aviones, murallas, barcos, heroes... */
	EE_CONV_FALTA_IMPRENTA,  /* sacerdotes y profetas: tecnologia 7083 */
	EE_CONV_FALTA_MISION,    /* edificios: tecnologia 8085 */
	EE_CONV_EN_OBRAS,
	EE_CONV_PROTEGIDO        /* por una universidad */
};

typedef struct {
	const ee_religion_objeto *sacerdote;
	const ee_religion_mejora *mejora; /* la del sacerdote, o NULL */
	const ee_religion_objeto *victima;
	uint32_t victima_id;
	int enemigos;   /* 1 si estan en guerra */
	int en_obras;
	int protegido;  /* ee_zonas_conversion(...) >= 0 */
} ee_conversion_caso;

/* EE_CONV_*. Lo que no cambia en toda la partida va antes que la zona, para que el aviso
 * diga lo que de verdad lo impide. */
int ee_conversion_puede(const ee_conversion_reglas *r, const ee_conversion_caso *c);
/* Segundos que tarda con esa victima. */
float ee_conversion_tiempo(const ee_conversion_reglas *r, const ee_religion_objeto *sacerdote,
		const ee_religion_objeto *victima, uint32_t poblacion);

/* Lo que lleva hecho un sacerdote. Cada uno va por su cuenta: varios sobre la misma victima
 * no se suman; se la queda el primero que acaba y los demas no gastan nada. */
typedef struct {
	int victima;    /* indice, o -1 */
	float avance;   /* de 0 a 1 */
} ee_conversion;

/* Que tiene que hacer ahora. */
enum {
	EE_PREDICA_ACERCATE = 0, /* esta lejos */
	EE_PREDICA_ESPERA,       /* sin poder: se queda cerca */
	EE_PREDICA_SIGUE,        /* quieto y mirandola */
	EE_PREDICA_SIN_SITIO,    /* convencida, pero no cabe en la poblacion */
	EE_PREDICA_HECHO         /* cambia de dueno ahora; ya se ha descontado el poder */
};

/* `distancia` y `alcance` en la misma medida; `margen` va en la de la tabla por `celda`. */
int ee_conversion_paso(ee_conversion *c, const ee_conversion_reglas *r, int victima,
		float distancia, float alcance, float celda, float segundos, int cabe, float *poder,
		float dt);

#ifdef __cplusplus
}
#endif

#endif /* EE_CONVERSION_H */
