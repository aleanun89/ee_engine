/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: el tipo de cada jugador automatico.
 *
 * Una fila de numeros por tipo, para el plan del rival (ee/plan-ia.h), sus oleadas y su
 * trato con los demas. No es la dificultad: aqui no hay recursos, ni ritmos, ni informacion
 * de mas para nadie, solo en que gasta lo que gana y cuando ataca.
 *
 * El estandar lleva los numeros del rival de siempre. Los demas numeros son propios. */
#ifndef EE_CARACTER_IA_H
#define EE_CARACTER_IA_H

#include <stdint.h>

#include "ee/alianzas.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
	EE_CARACTER_ESTANDAR = 0,
	EE_CARACTER_BELICA,
	EE_CARACTER_PACIFICA,
	EE_CARACTER_DEFENSIVA,
	EE_CARACTER_COMERCIANTE,
	EE_CARACTER_RELIGIOSA,
	EE_CARACTERES,
	EE_CARACTER_AZAR = EE_CARACTERES /* no es un tipo: ee_caracter_elige() */
};

/* De donde salen los soldados, para `tropas`. */
enum {
	EE_TROPA_CUARTEL = 0,
	EE_TROPA_GALERIA,
	EE_TROPA_ESTABLO,
	EE_TROPA_ASEDIO,   /* taller de asedio */
	EE_TROPA_TANQUES,  /* fabricas de tanques y cibernetica, y laboratorio */
	EE_TROPAS
};

/* Lo que decide el plan por su cuenta, sin que el tipo opine. */
#define EE_CARACTER_LO_NORMAL (-1)

typedef struct {
	const char *nombre, *frase; /* en latin-1, para el menu */
	int disponible;

	/* Gente. Lo que se multiplica por la escala del limite de unidades, como hasta ahora:
	 * ciudadanos, defensa y oleada. */
	int ciudadanos_inicio, ciudadanos_epoca, ciudadanos_maximo;
	int ciudadanos_parte;   /* % de la poblacion, como mucho */
	int ciudadanos_minimo;  /* antes de gastar en otra cosa que no sea el cuartel */

	/* Ataques */
	float primera_oleada;   /* segundos de partida antes de los que no sale ninguna */
	float entre_oleadas;    /* pasado este tiempo, los soldados van delante de lo demas */
	int oleada_inicio, oleada_crece, oleada_maxima; /* soldados */
	float sin_motivo_desde; /* segundos de partida; antes, solo ataca si ya le han hecho dano.
	                         * Tiene final para que dos asi no se queden mirandose siempre */

	/* En casa */
	int defensa;            /* soldados que quiere tener siempre */
	int guardia;            /* de los parados en casa, los que no se lleva la oleada */
	int torres;
	int murallas;           /* 1: rodea la capital, y deja puertas */

	/* Economia */
	int casas, cuarteles, asentamientos;
	int comida_holgada;     /* planta granjas si hay sitio para menos de estos a mano */
	int granjas;            /* como mucho */
	int epoca_despues;      /* soldados que quiere tener antes de ahorrar para la epoca */
	int investiga_desde;    /* soldados que quiere tener antes de investigar */
	int investiga_parte;    /* % de cada reserva que se gasta en una mejora, como mucho */
	int puertos;            /* o EE_CARACTER_LO_NORMAL */
	int mercantes;          /* barcos de comercio, o EE_CARACTER_LO_NORMAL */

	int tropas[EE_TROPAS];  /* %, sobre lo que vale cada unidad para el; 100 es sin preferencia */

	/* Los demas */
	ee_alianzas_trato trato;
	float propone_cada;     /* segundos entre propuestas de alianza; 0, nunca */
	int envia_desde;        /* manda a un aliado lo que pase de esto en una reserva; 0, nada */
	int envia_parte;        /* % de lo que pase */

	/* Religion, si la partida la tiene: edificios, y religiosos con la escala de uno */
	int templos, universidades, sacerdotes, profetas;

	/* Aire, cuando llega su epoca */
	int aeropuertos;
	int aviones;            /* bombarderos y cazabombarderos, con la escala de uno */
	int cazas;              /* si sabe que el enemigo vuela */
	int antiaereos;         /* lo mismo; si no, uno de cada tres */

	/* Mar, con puerto y enemigos en el, o si hay que cruzarlo; y medicos */
	int submarinos, portaaviones, medicos;
} ee_caracter;

/* NULL si no existe. */
const ee_caracter *ee_caracter_de(int tipo);
/* El que le toca a un jugador que lo tiene "Al azar": uno de los disponibles, siempre el
 * mismo con la misma semilla. Con cualquier otro valor devuelve el que se le da, o el
 * estandar si no existe o no esta disponible. */
int ee_caracter_elige(int tipo, uint32_t semilla, int jugador);

/* Ciudadanos que quiere tener: lo que ee_plan_ciudadanos(), con los numeros del tipo. */
int ee_caracter_ciudadanos(const ee_caracter *c, unsigned epoca, int tope, int escala);
/* Soldados con los que sale la oleada numero `n`, desde 0. */
int ee_caracter_oleada(const ee_caracter *c, int n, int escala);
/* 1 si ya le toca juntar soldados para atacar antes que otra cosa. */
int ee_caracter_toca(const ee_caracter *c, float hora, int ha_atacado, float sin_atacar,
		int le_han_atacado);
/* Lo que mandaria a un aliado al que le falta de ese recurso, en unidades enteras. */
int ee_caracter_envia(const ee_caracter *c, float reserva, float reserva_del_aliado);

#ifdef __cplusplus
}
#endif

#endif /* EE_CARACTER_IA_H */
