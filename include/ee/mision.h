/* SPDX-License-Identifier: GPL-3.0-only */
/* Prepara una mision de campana: de lo que trae el escenario, la partida con la que empieza y su
 * guion en marcha. La usan el juego, la herramienta ee-guion y las partidas guardadas.
 *
 * A diferencia de la escaramuza de ee/escenario.h, juega todo el que tiene algo o al que cita el
 * guion; las alianzas son las del mapa, aunque nadie sea enemigo; y lo que no es de nadie
 * (animales, cofres, marcadores) son unidades del ultimo equipo, el mundo. Quien no quepa se junta
 * con el que mas se le parece (EE_SK_TEAMS sitios, y el mundo ocupa uno).
 */
#ifndef EE_MISION_H
#define EE_MISION_H

#include "ee/escenario.h"
#include "ee/guion.h"
#include "ee/scn.h"
#include "ee/skirmish-guion.h"

#ifdef __cplusplus
extern "C" {
#endif

/* En `r->sitio[0]`, el del mundo. 0 si va bien. */
int ee_mision_reparte(const ee_scn *s, const ee_guion *g, ee_escenario_reparto *r);

/* Pone el escenario en una partida que ya tiene su terreno, su economia y su arbol: jugadores,
 * alianzas, recursos, unidades, epocas, tecnologias y, al final, el guion. Las fuentes quedan en
 * el orden de ee_mision_fuentes. `dificultad` va de 0 a 2. 0 si va bien. */
int ee_mision_pon(ee_sk_match *m, const ee_scn *s, const ee_guion *g, const ee_escenario_reparto *r,
		int dificultad, uint32_t semilla);

/* Las fuentes de recursos del escenario, en el orden en el que entran en la partida, con su
 * numero de serie en `auxiliary_raw` y la cantidad en `subtype_raw`. La memoria es del llamante. */
int ee_mision_fuentes(const ee_scn *s, const ee_economy_db *economia, ee_scn_object_placement **v,
		size_t *n);

#ifdef __cplusplus
}
#endif

#endif /* EE_MISION_H */
