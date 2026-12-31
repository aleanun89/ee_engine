/* SPDX-License-Identifier: GPL-3.0-only */
/* Las ordenes que un jugador puede dar en la partida, como datos: se pueden guardar, mandar por
 * la red y aplicar igual en todos los equipos. Cada una es una llamada a ee/skirmish.h.
 *
 * Lo que llega de fuera no es de fiar. ee_orden_lee comprueba longitudes, tipos y limites, y
 * ee_orden_aplica, lo que depende de la partida: lo que no sea de quien da la orden no cuenta.
 *
 * Para anadir una: un nombre al final de la lista, su fila en `tabla` y su caso en
 * ee_orden_aplica (src/ordenes.c). Los numeros van por la red: no se reordenan, y si cambia lo
 * que lleva una hay que subir EE_RED_VERSION (ee/red.h). */
#ifndef EE_ORDENES_H
#define EE_ORDENES_H

#include <stddef.h>
#include <stdint.h>

#include "ee/skirmish.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Entre parentesis, lo que lleva: `sel`, los elegidos; `p` y `q`, los puntos (x, y) y (x2, y2);
 * a, b y c, enteros. */
enum {
	EE_ORD_NINGUNA = 0,
	EE_ORD_MUEVE,           /* sel, p */
	EE_ORD_AVANZA,          /* sel, p: atacando lo que se encuentre */
	EE_ORD_PATRULLA,        /* sel, p */
	EE_ORD_RECOLECTA,       /* sel, a: fuente */
	EE_ORD_REUNION,         /* sel, p, a: fuente o -1; b: 1 la quita */
	EE_ORD_ATACA,           /* sel, a: entidad */
	EE_ORD_ATACA_RECUERDO,  /* sel, a: recuerdo */
	EE_ORD_PUEBLA,          /* sel, a: edificio */
	EE_ORD_POSA,            /* sel, a: aeropuerto o -1 */
	EE_ORD_CONSTRUYE,       /* sel, p, a: objeto */
	EE_ORD_OBRA,            /* sel, a: la obra */
	EE_ORD_REPARA,          /* sel, a: edificio */
	EE_ORD_MURALLA,         /* sel, a = empalizada, p, q */
	EE_ORD_PUERTA,          /* sel, p */
	EE_ORD_BLOQUEA,         /* a: puerta; b: 1 la cierra */
	EE_ORD_ENTRENA,         /* a: edificio; b: objeto */
	EE_ORD_QUITA_ENCARGO,   /* a: edificio; b: puesto en la cola; c: objeto que habia en el */
	EE_ORD_INVESTIGA,       /* a: tecnologia */
	EE_ORD_QUITA_INVESTIGA, /* a: tecnologia */
	EE_ORD_QUITA_OBRA,      /* a: la obra */
	EE_ORD_EPOCA,
	EE_ORD_QUITA_EPOCA,
	EE_ORD_MEJORA,          /* a: objeto; b: EE_MEJORA_* */
	EE_ORD_QUITA_MEJORA,    /* a: objeto */
	EE_ORD_SUBE,            /* sel, a: transporte */
	EE_ORD_BAJA,            /* sel, p, a: 1 donde esten; b: EE_SK_MODO_* con el que van */
	EE_ORD_COMERCIA,        /* sel, a: puerto */
	EE_ORD_TRAE,            /* sel, a: EE_RESOURCE_* */
	EE_ORD_MISIL,           /* sel, p */
	EE_ORD_CALAMIDAD,       /* sel, p, a: EE_CAL_*; b: entidad o -1 */
	EE_ORD_LLEVA_CALAMIDAD, /* p, a: su numero */
	EE_ORD_ESTALLA,         /* sel */
	EE_ORD_PROPONE,         /* a: jugador; b: EE_REL_ALIADO o EE_REL_NEUTRAL */
	EE_ORD_CONTESTA,        /* a: jugador; b: 1 acepta */
	EE_ORD_ROMPE,           /* a: jugador */
	EE_ORD_ENVIA,           /* a: jugador; b: recurso; c: cantidad */
	EE_ORD_CAMBIA,          /* a: recurso; b: 1 lo vende, 0 lo compra: el mercado */
	EE_ORD_FANATISMO,       /* sel */
	EE_ORD_SABOTEA,         /* sel, a: edificio enemigo */
	EE_ORD_INMEDIATA,       /* a: edificio; b: 1 pone la fabricacion inmediata, 0 la quita */
	EE_ORD_ALISTA,          /* sel: ciudadanos que pasan a ser partisanos */
	EE_ORD_TAPA,            /* a: el Capitolio que oculta su zona */
	EE_ORD_CONVIERTE,       /* sel, a: a quien; los cruzados solo lo hacen con esta */
	EE_ORD_DESPEGA,         /* sel: bases; a: EE_SK_AIRE_*; b: cuantos de cada una, 0 todos */
	EE_ORD_REUNION_AIRE,    /* sel: bases; p, a: EE_SK_AIRE_*; b: 1 la quita */
	EE_ORD_ACTITUD,         /* sel, a: EE_SK_AGRESIVO... */
	EE_ORD_ARMA,            /* a: portaaviones; b: hueco; c: EE_SK_ARMA_*, 0 la quita */
	EE_ORD_ESCOLTA,         /* sel, a: a quien */
	EE_ORD_EXPLORA,         /* sel */
	EE_ORDENES
};

typedef struct {
	int que;        /* EE_ORD_* */
	int a, b, c;
	float x, y, x2, y2;
	const int *sel; /* indices de entidades */
	size_t n;
} ee_orden;

/* Lo que ha pasado al aplicarla. */
typedef struct {
	int hecha;          /* 1 si ha servido de algo */
	int valor;          /* lo que devuelve su funcion: cuantos van, un motivo... */
	int motivo;         /* EE_ORD_COMERCIA, EE_SK_RUTA_*; EE_ORD_PROPONE, EE_RESP_* */
	float falta;        /* EE_ORD_MISIL: segundos para el siguiente */
	float devuelto[7];  /* lo que cancela */
} ee_orden_resultado;

/* Lo mas que ocupa una escrita. */
#define EE_ORDEN_BYTES (1u + 3u * 4u + 4u * 4u + 2u + 2u * EE_SK_MAX_ENTITIES)
/* Coordenadas mayores no son de ningun mapa. */
#define EE_ORDEN_LEJOS 100000.0f

/* "mueve", para los mensajes; NULL si no existe. */
const char *ee_orden_nombre(int que);
/* 0 si es de un tipo que existe, con sus numeros en sus limites y sin NaN ni infinitos. No mira
 * la partida. */
int ee_orden_vale(const ee_orden *o);
/* 1 si ese tipo de orden lleva elegidos. */
int ee_orden_con_elegidos(int que);

/* Los bytes de la orden, iguales en cualquier equipo. Devuelve cuantos son, o 0 si no vale o no
 * cabe en `n`. */
size_t ee_orden_escribe(const ee_orden *o, unsigned char *d, size_t n);
/* Lee una de los `n` bytes de `d`; los elegidos quedan en `sel`, donde caben `max`. Devuelve los
 * que ocupa, o 0 si esta cortada o no vale. */
size_t ee_orden_lee(const unsigned char *d, size_t n, ee_orden *o, int *sel, size_t max);

/* La aplica por cuenta del jugador `team`. Lo que ya no se puede hacer, porque la partida ha
 * cambiado desde que se dio, no hace nada. Devuelve r->hecha; `r` puede ser NULL. */
int ee_orden_aplica(ee_sk_match *m, int team, const ee_orden *o, ee_orden_resultado *r);

#ifdef __cplusplus
}
#endif

#endif /* EE_ORDENES_H */
