/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: lectura del contenedor .ssa.
 *
 * Formato verificado con los archivos reales del juego:
 *   cabecera   16 bytes: "rass", version mayor (int32), version menor (int32),
 *              desplazamiento del inicio de datos (int32)
 *   indice     entradas hasta el byte 16 + desplazamiento:
 *              longitud de ruta (int32), ruta, inicio (int32), fin (int32),
 *              tamano (int32)
 *   metadatos  numero de atributos (int32) y, por atributo, longitud de clave
 *              (int32), clave, longitud de valor (int32), valor
 *   datos      bloques contiguos, uno por entrada, en el orden del indice
 *
 * Cada bloque puede ir comprimido con PKWARE DCL; se reconoce por el magic
 * "PK01" en sus cuatro primeros bytes.
 */
#ifndef EE_SSA_H
#define EE_SSA_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
	char *path;    /* ruta en UTF-8, con '/' como separador */
	uint32_t start;
	uint32_t end;
	uint32_t size;
} ee_ssa_entry;

typedef struct {
	char *key;
	char *value;
} ee_ssa_attr;

typedef struct {
	FILE *f;
	char *filename;
	uint32_t version_major;
	uint32_t version_minor;
	uint32_t data_start_offset;
	ee_ssa_entry *entries;
	uint32_t n_entries;
	ee_ssa_attr *attrs;
	uint32_t n_attrs;
	uint64_t file_size;
} ee_ssa;

/* Abre el archivo y lee cabecera, indice y metadatos. 0 si va bien. */
int ee_ssa_open(ee_ssa *a, const char *filename);
void ee_ssa_close(ee_ssa *a);

/* Lee el bloque tal cual esta en el archivo. */
int ee_ssa_read_raw(ee_ssa *a, uint32_t index, void **data, size_t *size);

/* Lee el bloque y lo descomprime si hace falta. */
int ee_ssa_read(ee_ssa *a, uint32_t index, void **data, size_t *size);

/* Indice de la entrada cuya ruta coincide (sin distinguir mayusculas), o -1. */
int ee_ssa_find(const ee_ssa *a, const char *path);

/* Extension en minusculas de una ruta ("" si no tiene), en un buffer estatico. */
const char *ee_ssa_ext(const char *path);

/* Indice de la textura llamada `name` (tal como la citan los modelos .cem):
 * prueba textures/NOMBRE.sst, textures/NOMBRE.tga y, si el nombre ya trae
 * ruta o extension, la ruta tal cual. Sin distinguir mayusculas. -1 si no
 * existe. */
int ee_ssa_find_texture(const ee_ssa *a, const char *name);

#ifdef __cplusplus
}
#endif

#endif /* EE_SSA_H */
