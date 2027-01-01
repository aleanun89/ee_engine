/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: lectura de dbgraphics.dat.
 *
 * Cada registro guarda el nombre del grafico, su modelo y sus texturas. La
 * disposicion se midio con los archivos reales del juego (base y Art of
 * Conquest) y esta descrita en src/graphics.c.
 */
#ifndef EE_GRAPHICS_H
#define EE_GRAPHICS_H

#include <stddef.h>
#include <stdint.h>

#include "ee/ssa.h"

#ifdef __cplusplus
extern "C" {
#endif

/* El campo de nombre del registro mide 100 bytes, asi que el nombre ocupa
 * como mucho 99 mas el terminador. */
#define EE_GRAPHICS_NAME_MAX 99
#define EE_GRAPHICS_PATH_MAX 128
#define EE_GRAPHICS_ID_INVALID UINT32_MAX

typedef struct {
	uint32_t id;
	char name[EE_GRAPHICS_NAME_MAX + 1];
	/* "models/x.cem" con barras normales; vacio si el grafico no tiene modelo. */
	char model[EE_GRAPHICS_PATH_MAX + 1];
	/* "textures/x", con o sin extension, tal como la cita el juego. */
	char texture[EE_GRAPHICS_PATH_MAX + 1];
	/* "textures/sha_x" (sombra); vacio si el registro no trae ninguna. */
	char shadow[EE_GRAPHICS_PATH_MAX + 1];
	/* Las dos primeras texturas de los huecos que siguen, que no son de sombra: la granja
	 * trae ahi sus surcos y su trigo. Vacias si no hay. */
	char extra[2][EE_GRAPHICS_PATH_MAX + 1];
} ee_graphic;

typedef struct {
	ee_graphic *by_id; /* indice por ID; id == EE_GRAPHICS_ID_INVALID si no hay */
	uint32_t n_by_id;
	uint32_t count;    /* recuento declarado en el archivo */
} ee_graphics_db;

/* Carga db/dbgraphics.dat del archivo SSA. 0 si va bien. */
int ee_graphics_load(ee_ssa *archive, ee_graphics_db *out);
void ee_graphics_free(ee_graphics_db *db);

/* Grafico con ese ID, o NULL si el archivo no trae registro. */
const ee_graphic *ee_graphics_get(const ee_graphics_db *db, uint32_t id);

#ifdef __cplusplus
}
#endif

#endif /* EE_GRAPHICS_H */
