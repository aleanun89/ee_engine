/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: campanas del juego.
 *
 * Una campana es un .ssa de Data/Campaigns con sus escenarios (scenarios/X.scn), sus imagenes
 * y voces, y la lista que da el orden (campaigns/..._scenariolist.txt). Los nombres de dentro
 * llevan un prefijo que cambia con el idioma del juego ("een1ve1s_"): se busca sin el.
 */
#ifndef EE_CAMPANA_H
#define EE_CAMPANA_H

#include "ee/ssa.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
	char *titulo; /* en UTF-8, como lo da la lista y sin extension */
	char *ruta;   /* entrada .scn dentro del .ssa */
} ee_campana_mision;

typedef struct {
	char *fichero; /* ruta del .ssa */
	char *nombre;  /* nombre del .ssa sin ruta ni extension: EETheGreeks */
	int n_misiones;
	ee_campana_mision *misiones; /* en su orden */
} ee_campana;

/* Lee la lista de misiones de un .ssa ya abierto. Lo que este en la lista y no en el archivo se
 * salta; los escenarios que no esten en la lista van detras. 0 si hay alguna mision. */
int ee_campana_lee(ee_ssa *archivo, const char *fichero, ee_campana *c);
int ee_campana_abre(const char *fichero, ee_campana *c);
void ee_campana_libera(ee_campana *c);

/* Entrada `carpeta/PREFIJO_nombre.ext` de la campana, o -1. `nombre` va en latin-1, como lo
 * cita el guion, con extension o sin ella, y sin distinguir mayusculas. */
int ee_campana_entrada(const ee_ssa *archivo, const char *carpeta, const char *nombre,
		const char *ext);

#ifdef __cplusplus
}
#endif

#endif /* EE_CAMPANA_H */
