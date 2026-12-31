/* SPDX-License-Identifier: GPL-3.0-only */
/* Lo que comparten las piezas de los jugadores automaticos (skirmish-ia.c, ia-mar.c y
 * ia-*.c) y nadie mas usa. Ninguna guarda nada: lo deciden todo con lo que hay en la partida,
 * y por eso guardar y cargar no cambia lo que hacen. Los numeros son propios (docs/RIVALES.md). */
#ifndef EE_IA_INTERNO_H
#define EE_IA_INTERNO_H

#include "skirmish-interno.h"

#define ia_muralla_mira ee_ski_ia_muralla_mira
#define ia_muralla_actua ee_ski_ia_muralla_actua
#define ia_muralla_tapa ee_ski_ia_muralla_tapa
#define ia_repara ee_ski_ia_repara
#define ia_remata ee_ski_ia_remata
#define ia_hay_peligro ee_ski_ia_hay_peligro
#define ia_aire_mira ee_ski_ia_aire_mira
#define ia_aire_actua ee_ski_ia_aire_actua
#define ia_flota_mira ee_ski_ia_flota_mira
#define ia_flota_actua ee_ski_ia_flota_actua
#define ia_es_medico ee_ski_ia_es_medico
#define ia_mercado ee_ski_ia_mercado
#define ia_edificio_de_poder ee_ski_ia_edificio_de_poder
#define ia_misiles ee_ski_ia_misiles
#define zonas_que_conoce ee_ski_zonas_que_conoce
#define estado_calamidad ee_ski_estado_calamidad

/* ia-murallas.c */

/* Celdas que se levantan de una vez, las de una puerta. */
#define EE_IA_TRAMO EE_PUERTA_CELDAS

enum {
	EE_IA_MURO_NADA = 0,
	EE_IA_MURO_TRAMO,   /* un trozo de muralla */
	EE_IA_MURO_PUERTA,  /* cinco celdas que se convierten en puerta */
	EE_IA_MURO_ABRE     /* una puerta mas en la muralla que ya hay */
};

/* El cinturon: un rectangulo de celdas del marco del juego alrededor de la capital. */
typedef struct {
	int hay;              /* 1 si se puede hacer */
	int x0, y0, x1, y1;   /* las celdas de sus esquinas */
	int que;              /* EE_IA_MURO_*: lo siguiente */
	int desde[2], hasta[2]; /* y donde: la primera celda y la ultima */
	int muros, puertas;   /* lo que ya tiene en pie o en obras, en celdas y en puertas */
	int en_obras;         /* celdas sin terminar */
	int huecos;           /* celdas por las que se pasa y en las que no cabe muralla */
	int libres;           /* las que faltan por levantar */
} muralla_ia;

/* `guia` es uno de sus ciudadanos: solo se levanta lo que el puede alcanzar. */
void ia_muralla_mira(const ee_sk_match *m, int team, int guia, muralla_ia *v);
/* Paga y levanta lo siguiente. */
void ia_muralla_actua(ee_sk_match *m, int team, const muralla_ia *v);
/* 1 si un edificio de ese tipo en (x, y) estorbaria el paso de una de sus puertas. */
int ia_muralla_tapa(const ee_sk_match *m, int team, uint32_t type_id, float x, float y);

/* Manda a reparar lo mas danado, con `cuantos` obreros a la vez como mucho. */
void ia_repara(ee_sk_match *m, int team, int cuantos);
/* Manda a alguien a las obras que se han quedado sin obreros. */
void ia_remata(ee_sk_match *m, int team);
/* 1 si se ve a un enemigo que ataca a menos de `radio` celdas. */
int ia_hay_peligro(const ee_sk_match *m, int team, float x, float y, float radio);

/* ia-aire.c */
typedef struct {
	int aeropuertos;      /* terminados */
	int amenaza;          /* 1 si ve algo del enemigo volando o sabe de donde despega */
	int vuelan;           /* cuantos ve */
	int cazas, aviones;   /* los suyos, con los de la cola */
	int embarcados;       /* los de los portaaviones */
	int antiaereos;       /* los que quiere */
	uint32_t avion;       /* el siguiente que quiere, o 0 */
	int urge;             /* 1 si aun no llega a una escuadrilla o le estan atacando */
	float x, y;           /* donde pondria el siguiente antiaereo */
} aire_ia;

void ia_aire_mira(const ee_sk_match *m, int team, int escala, aire_ia *v);
/* Da las ordenes a los aviones listos. `ataca`: 0 si por ahora solo se defiende. */
void ia_aire_actua(ee_sk_match *m, int team, const aire_ia *v, int ataca);

/* ia-flota.c */
typedef struct {
	int mar;              /* la zona de su primer puerto, o -1 */
	int barcos, puertos;  /* enemigos que ve o conoce en ese mar */
	int submarinos, portaaviones, medicos; /* los suyos, con los de la cola */
	int en_cola;          /* encargos del astillero */
	int astillero;        /* 1 si quiere uno, en (x, y) */
	float x, y;
	uint32_t barco;       /* el siguiente que quiere del astillero, o 0 */
	int urge;             /* 1 si no espera a la epoca: los primeros submarinos y el portaaviones */
	uint32_t medico;      /* el medico que quiere, o 0 */
} flota_ia;

void ia_flota_mira(const ee_sk_match *m, int team, const marina_ia *mar, int guia, int escala,
		int soldados, flota_ia *v);
void ia_flota_actua(ee_sk_match *m, int team, const marina_ia *mar, const flota_ia *v, int ataca);
/* 1 si es una unidad que cura y no ataca, de las que no son robots. */
int ia_es_medico(const ee_sk_match *m, uint32_t tipo);

/* ia-poderes.c: solo para quien tiene el poder */

/* Un cambio en el mercado: compra lo que le falta para lo que esta juntando y vende lo que le
 * sobra. */
void ia_mercado(ee_sk_match *m, int team);
/* El mercado o la base de misiles, si no lo tiene y lo puede pagar con lo que le sobra, o 0. */
uint32_t ia_edificio_de_poder(const ee_sk_match *m, int team);
/* Lanza un misil si hay donde, y encarga el siguiente. */
void ia_misiles(ee_sk_match *m, int team, int ataca);

/* skirmish-religion.c; ia_predica(), en skirmish-interno.h, esta en ia-calamidades.c */

/* Las zonas de los templos que conoce ese equipo; valen hasta la siguiente llamada. */
const ee_zonas *zonas_que_conoce(const ee_sk_match *m, int team);
/* EE_LANZA_* de lanzarla ahora, con lo que sabe el equipo de `e`. `b` es mira_blancos(). */
int estado_calamidad(const ee_sk_match *m, const ee_sk_entity *e, int tipo, int blanco, float x,
		float y, const ee_zonas *z, const ee_cal_blanco *b);

#endif /* EE_IA_INTERNO_H */
