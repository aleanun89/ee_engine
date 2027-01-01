/* SPDX-License-Identifier: GPL-3.0-only */
/* Lo comun de las partes de ee-guion: ee-guion.c (censo y corre), ee-guion-juega.c (partidas con
 * las ordenes escritas) y ee-guion-pruebas.c (condiciones y efectos, uno a uno). */
#ifndef EE_GUION_HERRAMIENTA_H
#define EE_GUION_HERRAMIENTA_H

#include "ee/campana.h"
#include "ee/ee.h"
#include "ee/guardado.h"
#include "ee/guion.h"
#include "ee/mision.h"
#include "ee/ordenes.h"
#include "ee/scn.h"
#include "ee/skirmish-guion.h"
#include "ee/ssa.h"

#define PASO 0.1f /* EE_PLAY_PASO_MS */

/* Los datos del juego. */
typedef struct {
	ee_ssa datos;
	ee_economy_db economia;
	ee_techtree_db arbol;
	ee_religion_db religion;
	int con_religion;
} juego;

/* Una mision abierta. */
typedef struct {
	const juego *j;
	ee_scn escenario;
	ee_scn_terrain terreno;
	ee_guion guion;
	ee_escenario_reparto reparto;
	ee_guardado_cabecera cabecera;
	ee_guardado_entorno entorno;
	ee_sk_match m;
} mision;

void uso(void);
void abre_juego(juego *j, const char *ruta);
void empieza_mision(mision *w, juego *j, ee_ssa *archivo, const char *ruta, int dificultad);
void acaba_mision(mision *w);
/* Guarda la partida y la carga en `otra`. */
void copia_partida(const mision *w, ee_sk_match *otra);
/* Escribe lo que ha dicho el guion desde el suceso `desde`; devuelve hasta donde. */
unsigned cuenta_sucesos(const ee_sk_match *m, unsigned desde);

/* juega DATOS.ssa CAMPANA.ssa FICHERO [opciones] */
int cmd_juega(int argc, char **argv);
/* pruebas DATOS.ssa */
int cmd_pruebas(int argc, char **argv);

#endif /* EE_GUION_HERRAMIENTA_H */
