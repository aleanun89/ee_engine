/* SPDX-License-Identifier: GPL-3.0-only */
/* Civilizaciones hechas por el jugador: una carpeta suya con un .civ por cada una, en el
 * formato del juego (ee/civ.h). Nunca se escribe en la copia del juego.
 *
 * Para la partida basta con ee_civ_obtener(): da una civilizacion por su nombre, sea del
 * juego o propia. */
#ifndef EE_CIV_PROPIAS_H
#define EE_CIV_PROPIAS_H

#include <stddef.h>

#include "ee/civ.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EE_CIV_RUTA 1024     /* de la carpeta */
#define EE_CIV_FICHERO 96    /* nombre de un fichero suyo, con el .civ */
#define EE_CIV_PROPIAS_MAX 500

typedef struct {
	char fichero[EE_CIV_FICHERO];
	int vale;  /* 0: no se puede leer; civ.nombre es entonces el del fichero */
	ee_civ civ;
} ee_civ_propia;

enum { EE_CIV_FALTA = -1, EE_CIV_DEL_JUEGO = 0, EE_CIV_PROPIA = 1 };

/* La carpeta que va con la de partidas guardadas: `.../partidas` da
 * `.../civilizaciones`, y cualquier otra, una `civilizaciones` dentro. No la crea.
 * -1 si `partidas` esta vacia o no cabe. */
int ee_civ_carpeta(const char *partidas, char *ruta, size_t n);

/* Las de la carpeta, por nombre. `*lista` se suelta con free(). Los punteros a poderes
 * son de `db`. */
void ee_civ_propias_lista(const char *carpeta, const ee_civ_db *db, ee_civ_propia **lista,
		size_t *n);

/* Guarda `civ`. `fichero` trae el que se modifica, o "" si es nueva, y sale con el suyo.
 * No admite nombres vacios, de las del juego o de otra propia, ni pasarse de puntos.
 * -1 si no se ha guardado, con el motivo en `error` (en ASCII); lo que hubiera sigue
 * como estaba. */
int ee_civ_propias_guarda(const char *carpeta, const ee_civ_db *db, const ee_civ *civ,
		char fichero[EE_CIV_FICHERO], char *error, size_t n_error);
int ee_civ_propias_borra(const char *carpeta, const char *fichero);

/* 1 si se puede jugar con ella: se entiende entera y no se pasa de puntos. */
int ee_civ_jugable(const ee_civ_db *db, const ee_civ *civ);

/* Civilizacion por nombre, sin distinguir mayusculas: primero las del juego y despues
 * las propias jugables. `carpeta` puede ser NULL o "". Devuelve EE_CIV_DEL_JUEGO,
 * EE_CIV_PROPIA o EE_CIV_FALTA. `out` es una copia; su poder es de `db`. */
int ee_civ_obtener(const ee_civ_db *db, const char *carpeta, const char *nombre, ee_civ *out);

#ifdef __cplusplus
}
#endif

#endif /* EE_CIV_PROPIAS_H */
