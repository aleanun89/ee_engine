/* SPDX-License-Identifier: GPL-3.0-only */
/* Lectura de nombres y rutas de terreno desde dbterrain.dat. */
#include "ee/terrain.h"

#include "ee/ee.h"
#include "ee/sst.h"
#include "ee/tga.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t lee_u32(const unsigned char *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
		((uint32_t)p[3] << 24);
}

static int texto_valido(const unsigned char *p, size_t n)
{
	size_t i;
	for (i = 0; i < n; i++)
		if (p[i] < 32 || p[i] > 126)
			return 0;
	return 1;
}

int ee_terrain_load(ee_ssa *archive, ee_terrain_db *out)
{
	void *data = NULL;
	size_t size = 0, offset;
	const unsigned char *bytes;
	int index, rc = -1;

	if (!archive || !out)
		return -1;
	memset(out, 0, sizeof *out);
	index = ee_ssa_find(archive, "db/dbterrain.dat");
	if (index < 0 || ee_ssa_read(archive, (uint32_t)index, &data, &size) != 0 || size < 4)
		goto done;
	bytes = (const unsigned char *)data;
	out->n_entries = lee_u32(bytes);
	if (out->n_entries == 0 || out->n_entries > EE_TERRAIN_MAX_IDS)
		goto done;

	for (offset = 4; offset + 108 < size; offset++) {
		uint32_t length = lee_u32(bytes + offset);
		size_t name_offset, fields_offset, name_length, path_length;
		uint32_t id, sequence;
		ee_terrain_entry *entry;

		if (length < 8 || length >= EE_TERRAIN_PATH_MAX ||
			(size_t)length > size - offset - 108 ||
			memcmp(bytes + offset + 4, "textures\\", 9) != 0)
			continue;
		path_length = length;
		name_offset = offset + 4 + path_length;
		fields_offset = name_offset + EE_TERRAIN_NAME_MAX;
		if (fields_offset + 36 > size)
			continue;
		sequence = lee_u32(bytes + fields_offset);
		id = lee_u32(bytes + fields_offset + 4);
		if (sequence >= 1000 || id >= out->n_entries ||
			lee_u32(bytes + fields_offset + 24) > 64 ||
			lee_u32(bytes + fields_offset + 28) > 64)
			continue;
		entry = &out->entries[id];
		if (entry->present)
			continue; /* ID repetido: se conserva la primera entrada */
		name_length = 0;
		while (name_length < EE_TERRAIN_NAME_MAX && bytes[name_offset + name_length])
			name_length++;
		if (!name_length || !texto_valido(bytes + offset + 4, path_length) ||
			!texto_valido(bytes + name_offset, name_length))
			continue;
		if (path_length >= sizeof entry->path)
			continue;
		memcpy(entry->path, bytes + offset + 4, path_length);
		entry->path[path_length] = '\0';
		memcpy(entry->name, bytes + name_offset, name_length);
		entry->name[name_length] = '\0';
		entry->id = id;
		entry->sequence = sequence;
		entry->gray_type_id = lee_u32(bytes + fields_offset + 8);
		entry->family = lee_u32(bytes + fields_offset + 20);
		entry->tiles_x = lee_u32(bytes + fields_offset + 24);
		entry->tiles_y = lee_u32(bytes + fields_offset + 28);
		entry->present = 1;
		out->n_mapped++;
	}
	if (!out->n_mapped)
		goto done;
	rc = 0;

done:
	free(data);
	if (rc != 0)
		memset(out, 0, sizeof *out);
	return rc;
}

const ee_terrain_entry *ee_terrain_get(const ee_terrain_db *db, uint32_t id)
{
	if (!db || id >= db->n_entries || id >= EE_TERRAIN_MAX_IDS || !db->entries[id].present)
		return NULL;
	return &db->entries[id];
}

/* Lee una variante sin calcular sus niveles reducidos. */
static int carga_variante(ee_ssa *archive, const ee_terrain_entry *terrain, unsigned variant,
		ee_image *out)
{
	char path[EE_TERRAIN_PATH_MAX], name[EE_TERRAIN_PATH_MAX];
	char candidate[EE_TERRAIN_PATH_MAX + 16];
	const char *dot;
	void *data = NULL;
	size_t size = 0, i, length;
	int index = -1, rc = -1;

	if (!archive || !terrain || !out || variant == 0 || variant > 32)
		return -1;
	snprintf(path, sizeof path, "%s", terrain->path);
	for (i = 0; path[i]; i++)
		if (path[i] == '\\')
			path[i] = '/';
	index = ee_ssa_find_texture(archive, path);
	if (index < 0) {
		if (!strncmp(path, "textures/", 9))
			memmove(path, path + 9, strlen(path + 9) + 1);
		snprintf(name, sizeof name, "%s", path);
		dot = strrchr(name, '.');
		if (dot)
			name[dot - name] = '\0';
		length = strlen(name);
		if (length + 4 >= sizeof candidate)
			return -1;
		snprintf(candidate, sizeof candidate, "%s_%u", name, variant);
		index = ee_ssa_find_texture(archive, candidate);
		if (index < 0)
			index = ee_ssa_find_texture(archive, name);
	}
	if (index < 0 || ee_ssa_read(archive, (uint32_t)index, &data, &size) != 0)
		return -1;
	ee_image_init(out);
	if (!strcmp(ee_ssa_ext(archive->entries[index].path), ".sst")) {
		ee_sst_info info;
		if (ee_sst_parse(data, size, &info) >= 0 && info.n_frames > 0)
			rc = ee_sst_decode(data, size, &info, 0, out);
	} else if (!strcmp(ee_ssa_ext(archive->entries[index].path), ".tga")) {
		rc = ee_tga_decode(data, size, out);
	}
	free(data);
	if (rc != 0)
		ee_image_free(out);
	return rc;
}

int ee_terrain_load_image(ee_ssa *archive, const ee_terrain_entry *terrain,
		unsigned variant, ee_image *out)
{
	if (carga_variante(archive, terrain, variant, out) != 0)
		return -1;
	ee_image_build_mips(out);
	return 0;
}

int ee_terrain_load_mosaic(ee_ssa *archive, ee_ssa *fallback, const ee_terrain_entry *terrain,
		ee_image *out)
{
	unsigned n, k;

	if (!archive || !terrain || !out)
		return -1;
	n = terrain->tiles_x * terrain->tiles_y; /* cada uno es como mucho 64 */
	if (n == 0 || n > 32)
		return -1;
	ee_image_init(out);
	for (k = 0; k < n; k++) {
		ee_image pieza;
		int fila;

		if (carga_variante(archive, terrain, k + 1, &pieza) != 0 &&
			(!fallback || carga_variante(fallback, terrain, k + 1, &pieza) != 0)) {
			ee_image_free(out);
			return -1;
		}
		if (k == 0 && ee_image_alloc(out, pieza.width * (int)terrain->tiles_x,
				pieza.height * (int)terrain->tiles_y) != 0) {
			ee_image_free(&pieza);
			return -1;
		}
		if (pieza.width * (int)terrain->tiles_x != out->width ||
			pieza.height * (int)terrain->tiles_y != out->height) {
			ee_image_free(&pieza);
			ee_image_free(out);
			return -1;
		}
		for (fila = 0; fila < pieza.height; fila++) {
			size_t y = (size_t)(k / terrain->tiles_x) * (size_t)pieza.height + (size_t)fila;
			size_t x = (size_t)(k % terrain->tiles_x) * (size_t)pieza.width;

			memcpy(out->px + (y * (size_t)out->width + x) * 4,
				pieza.px + (size_t)fila * (size_t)pieza.width * 4,
				(size_t)pieza.width * 4);
		}
		ee_image_free(&pieza);
	}
	ee_image_build_mips(out);
	return 0;
}

uint16_t *ee_terrain_types(const ee_scn_terrain *t)
{
	size_t mw, mh, paso, d, i, j, k = 0;
	uint16_t *tabla;

	if (!t || !t->types || !t->width || !t->height || t->n_types < t->n_samples)
		return NULL;
	mw = 2 * (size_t)t->width;
	mh = 2 * (size_t)t->height;
	paso = mw + 1;
	tabla = (uint16_t *)ee_calloc(paso * (mh + 1), sizeof *tabla);
	/* el mismo orden que las alturas: diagonales de i + j impar */
	for (d = 1; d <= mw + mh; d += 2) {
		size_t desde = d > mh ? d - mh : 0, hasta = d < mw ? d : mw;

		for (i = desde; i <= hasta && k < t->n_samples; i++, k++)
			tabla[(d - i) * paso + i] = (uint16_t)(t->types[2 * k] |
				(t->types[2 * k + 1] << 8));
	}
	for (j = 0; j <= mh; j++)
		for (i = j & 1; i <= mw; i += 2) {
			/* las medias celdas del borde izquierdo tienen su vertice fuera del
			 * mapa: toman el tipo de la celda de al lado */
			size_t jj = i ? j : j < mh ? j + 1 : j - 1;

			tabla[j * paso + i] = tabla[jj * paso + (i ? i - 1 : 0)];
		}
	return tabla;
}
