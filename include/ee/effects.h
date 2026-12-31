/* SPDX-License-Identifier: GPL-3.0-only */
/* Aspecto de los objetos segun la epoca: db/dbeffects.dat y db/dbevents.dat.
 *
 * Medido con bytes reales (juego base y The Art of Conquest):
 *
 *   dbeffects.dat   filas fijas sin cabecera, de 68 bytes en el juego base y 88
 *                   en AoC. +4 es el numero de fila, +20 el objeto, +32 el tipo
 *                   de efecto y +36 el grafico. El tipo 6 cambia el grafico del
 *                   objeto.
 *   dbevents.dat    filas variables sin cabecera: nombre (100 bytes), numero de
 *                   secuencia, cuantos efectos y la lista de sus filas. Los
 *                   demas ficheros citan un evento por su posicion.
 *
 * La fila de cada epoca de dbtechtree.dat cita su evento en +116.
 */
#ifndef EE_EFFECTS_H
#define EE_EFFECTS_H

#include <stddef.h>
#include <stdint.h>

#include "ee/ssa.h"
#include "ee/techtree.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
	/* n_epochs filas de n_objects graficos, ya acumulados; 0 = el suyo de
	 * siempre (dbobjects.dat) */
	uint32_t *graphics;
	uint32_t n_objects;
	unsigned n_epochs;
	size_t n_changes; /* cambios de grafico leidos, sin acumular */
} ee_epoch_graphics;

/* Lee los cambios de grafico de cada epoca. 0 si va bien; -1 si faltan los
 * archivos o su disposicion no es la medida, y entonces `out` queda vacio. */
int ee_epoch_graphics_load(ee_ssa *archive, const ee_techtree_db *tree,
		uint32_t n_objects, ee_epoch_graphics *out);
void ee_epoch_graphics_free(ee_epoch_graphics *db);

/* Grafico del objeto en la epoca (0 = Prehistoria), o `base` si no cambia. */
uint32_t ee_epoch_graphics_get(const ee_epoch_graphics *db, uint32_t object_id,
		unsigned epoch, uint32_t base);

#ifdef __cplusplus
}
#endif

#endif /* EE_EFFECTS_H */
