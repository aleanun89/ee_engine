/* SPDX-License-Identifier: GPL-3.0-only */
/* Enlaces de identificadores de terreno a dbterrain.dat. */
#ifndef EE_TERRAIN_H
#define EE_TERRAIN_H

#include <stdint.h>

#include "ee/img.h"
#include "ee/scn.h"
#include "ee/ssa.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EE_TERRAIN_MAX_IDS 256
#define EE_TERRAIN_PATH_MAX 128
#define EE_TERRAIN_NAME_MAX 100

typedef struct {
	uint32_t id;
	uint32_t sequence;
	uint32_t gray_type_id;
	uint32_t family;
	uint32_t tiles_x;
	uint32_t tiles_y;
	char path[EE_TERRAIN_PATH_MAX];
	char name[EE_TERRAIN_NAME_MAX + 1];
	int present;
} ee_terrain_entry;

typedef struct {
	ee_terrain_entry entries[EE_TERRAIN_MAX_IDS];
	uint32_t n_entries;
	uint32_t n_mapped;
} ee_terrain_db;

/* Lee las entradas de textura de dbterrain.dat sin modificar el archivo SSA.
 * Si dos filas candidatas repiten ID se conserva la primera entrada. */
int ee_terrain_load(ee_ssa *archive, ee_terrain_db *out);
const ee_terrain_entry *ee_terrain_get(const ee_terrain_db *db, uint32_t id);
int ee_terrain_load_image(ee_ssa *archive, const ee_terrain_entry *terrain,
		unsigned variant, ee_image *out);

/* Mosaico entero de un tipo: sus tiles_x * tiles_y ficheros _1, _2... puestos por
 * filas de arriba abajo, con sus niveles reducidos. Los ficheros que falten en
 * `archive` se buscan en `fallback` (puede ser NULL). 0 si estan todos y son
 * iguales de tamano. */
int ee_terrain_load_mosaic(ee_ssa *archive, ee_ssa *fallback, const ee_terrain_entry *terrain,
		ee_image *out);

/* Valores de la segunda capa sobre la semirrejilla del rombo: una tabla de
 * (2 * ancho + 1) * (2 * alto + 1) por filas de j. La capa guarda un valor por
 * vertice, en el mismo orden que las alturas: el byte bajo es el tipo de la celda
 * que tiene ese vertice en su esquina de menor X e Y, y el alto, el estado del
 * agua en el propio vertice. En la tabla, los puntos de i + j impar llevan el
 * valor de su vertice y los de i + j par, el de su celda. La libera el llamante;
 * NULL si el mapa no tiene segunda capa. */
uint16_t *ee_terrain_types(const ee_scn_terrain *t);

#ifdef __cplusplus
}
#endif

#endif /* EE_TERRAIN_H */
