/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: en que gasta el rival y a que manda a su gente.
 *
 * Decide con un resumen de lo que tiene el equipo; no conoce la partida ni da ordenes. Es
 * una lista de deseos en orden: lo primero que no se puede pagar aparta su coste, y lo que
 * va detras solo gasta lo que sobra. Los recolectores se reparten segun lo que cuesta esa
 * lista, no segun lo que hay en el almacen.
 *
 * Los numeros son propios, menos la parte de ciudadanos (dbcpbehavior.dat, fila 3). */
#ifndef EE_PLAN_IA_H
#define EE_PLAN_IA_H

#include "ee/caracter-ia.h"
#include "ee/techtree.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EE_PLAN_RECURSOS EE_TECHTREE_RESOURCES

/* Clases de obra. Que edificio es cada una lo sabe quien llama. */
enum {
	EE_PLAN_CUARTEL = 0,  /* el primero: sin el no hay soldados */
	EE_PLAN_ASENTAMIENTO, /* deposito junto a lo que se recolecta lejos */
	EE_PLAN_GRANERO,
	EE_PLAN_GRANJA,
	EE_PLAN_TROPAS,       /* otro edificio militar que aun no tiene */
	EE_PLAN_CASA,
	EE_PLAN_HOSPITAL,
	EE_PLAN_TORRE,
	EE_PLAN_PUERTO,       /* disponible solo si le hace falta otro */
	EE_PLAN_TEMPLO,       /* estos dos, si la partida tiene religion */
	EE_PLAN_UNIVERSIDAD,
	EE_PLAN_MURALLA,      /* el siguiente trozo del cinturon, si su tipo lo quiere */
	EE_PLAN_AEROPUERTO,
	EE_PLAN_ANTIAEREO,    /* disponible solo si le hace falta otro */
	EE_PLAN_ASTILLERO,    /* lo mismo que con el puerto */
	EE_PLAN_OBRAS
};

typedef struct {
	int disponible;       /* 1 si se podria levantar ahora, dejando aparte el coste */
	int tiene;            /* terminados y en obras */
	float coste[EE_PLAN_RECURSOS];
} ee_plan_obra;

typedef struct {
	float reservas[EE_PLAN_RECURSOS];
	/* Lo que trae por segundo un recolector, contando el viaje (ee_plan_ritmo), y cuantos
	 * caben en las fuentes a mano. 0 si no hay de donde sacarlo. */
	float ritmo[EE_PLAN_RECURSOS];
	int plazas[EE_PLAN_RECURSOS];
	/* Las unidades, con las que estan en la cola. */
	int ciudadanos, soldados;
	int cola_ciudadanos;
	int tope;             /* limite de poblacion del equipo */
	int cabe;             /* 1 si queda sitio para otra unidad */
	int escala;           /* 1 con el limite de unidades normal */
	const ee_caracter *caracter; /* el tipo de jugador; NULL, el estandar */
	int espera;           /* 1 si aun no le toca atacar, haya pasado lo que haya pasado */
	int oleada;           /* soldados con los que sale el proximo ataque */
	int ha_atacado;       /* 1 si ha salido alguno desde que llego a esta epoca */
	float sin_atacar;     /* segundos desde el ultimo, o desde que empezo la partida */
	float coste_ciudadano[EE_PLAN_RECURSOS];
	float coste_soldado[EE_PLAN_RECURSOS]; /* el que mas conviene ahora */
	int hay_barco;        /* 1 si le conviene uno, 2 si puede esperar a lo demas, 3 si solo a los
	                       * soldados, y lo que cuesta */
	int hueco;            /* 1: la poblacion que queda se guarda para un transporte */
	float coste_barco[EE_PLAN_RECURSOS];
	int hay_religioso;    /* lo mismo con un sacerdote o un profeta */
	float coste_religioso[EE_PLAN_RECURSOS];
	int hay_avion;        /* y con un avion; 2 si corre prisa */
	float coste_avion[EE_PLAN_RECURSOS];
	int hay_medico;       /* y con un medico */
	float coste_medico[EE_PLAN_RECURSOS];
	int hay_soldado;      /* 1 si algun edificio terminado entrena a uno */
	ee_plan_obra obra[EE_PLAN_OBRAS];
	int en_obras;         /* obras sin terminar, sin las murallas */
	int lejos;            /* 1 si se recolecta lejos de un deposito */
	unsigned epoca;
	int hay_epoca;        /* 1 si hay epoca siguiente y en ella podria entrenar a alguien */
	int avanzando;        /* 1 si ya esta en ello */
	int edificios_faltan; /* de los que pide, los que no tiene ni en obras */
	int edificios_obras;  /* de los que pide, los que estan sin terminar */
	float coste_epoca[EE_PLAN_RECURSOS];
} ee_plan_estado;

typedef struct {
	int ciudadano, soldado, barco, religioso, avion, medico; /* 1: encolar uno */
	int obra;               /* EE_PLAN_* que se puede pagar ya, o -1 */
	int avanza;             /* 1: empezar a avanzar de epoca */
	float reserva[EE_PLAN_RECURSOS]; /* apartado: no gastarlo en mejoras */
	int reparto[EE_PLAN_RECURSOS];   /* cuantos ciudadanos deberia haber en cada recurso */
} ee_plan_decision;

void ee_plan_decide(const ee_plan_estado *e, ee_plan_decision *d);

/* Ciudadanos que quiere tener. */
int ee_plan_ciudadanos(const ee_plan_estado *e);

/* Reparte `n` recolectores para juntar `necesidad` cuanto antes: que tarde lo menos posible
 * el recurso que mas tarda. */
void ee_plan_reparte(const float necesidad[EE_PLAN_RECURSOS],
		const float ritmo[EE_PLAN_RECURSOS], const int plazas[EE_PLAN_RECURSOS], int n,
		int reparto[EE_PLAN_RECURSOS]);

/* El cambio que mas acerca `ahora` a `reparto`: de donde sale uno y a donde va. 0 si no
 * merece la pena mover a nadie. */
int ee_plan_mueve(const int ahora[EE_PLAN_RECURSOS], const int reparto[EE_PLAN_RECURSOS],
		int *de, int *a);

/* Lo que trae por segundo quien saca una unidad cada `ms`, carga `carga` y anda `distancia`
 * hasta el deposito a `velocidad`. `bono` es la parte que se suma al descargar. */
float ee_plan_ritmo(float ms, float carga, float distancia, float velocidad, float bono);

/* 1 si meter un ciudadano en un edificio se paga en menos de `plazo` segundos: `trae` es lo
 * que se descarga alli por segundo de lo que mejora, `parte` lo que suma cada uno de dentro
 * y `coste` lo que cuesta reponerlo. */
int ee_plan_compensa_poblar(float trae, float parte, float coste, float plazo);

#ifdef __cplusplus
}
#endif

#endif /* EE_PLAN_IA_H */
