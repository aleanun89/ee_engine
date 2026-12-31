/* SPDX-License-Identifier: GPL-3.0-only */
/* Lectura de dbeffects.dat y dbevents.dat; disposicion en ee/effects.h. */
#include "ee/effects.h"
#include "ee/ee.h"

#include <stdlib.h>
#include <string.h>

#define EFECTO_FILA_BASE 68u
#define EFECTO_FILA_AOC 88u
#define EFECTO_ID 4u
#define EFECTO_OBJETO 20u
#define EFECTO_TIPO 32u
#define EFECTO_GRAFICO 36u
#define EFECTO_TIPO_GRAFICO 6u

#define EVENTO_N_EFECTOS 104u
#define EVENTO_CABECERA 108u

static uint32_t lee_u32(const unsigned char *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
		((uint32_t)p[3] << 24);
}

static int lee_entrada(ee_ssa *archive, const char *path, void **data, size_t *size)
{
	int index = ee_ssa_find(archive, path);

	return index < 0 ? -1 : ee_ssa_read(archive, (uint32_t)index, data, size);
}

/* 1 si con ese tamano de fila cada una lleva su propio numero. Las filas vacias
 * llevan un 0. */
static int filas_cuadran(const unsigned char *d, size_t size, size_t fila)
{
	size_t i, n = size / fila, llenas = 0;

	if (size == 0 || size % fila != 0)
		return 0;
	for (i = 0; i < n; i++) {
		uint32_t id = lee_u32(d + i * fila + EFECTO_ID);

		if (id != 0 && id != i)
			return 0;
		llenas += id != 0;
	}
	return llenas > 0;
}

/* Apunta en `destino` los cambios de grafico del evento numero `evento`. */
static int aplica_evento(const unsigned char *ev, size_t n_ev, uint32_t evento,
		const unsigned char *ef, size_t n_ef, size_t fila, uint32_t *destino,
		ee_epoch_graphics *out)
{
	size_t p = 0;
	uint32_t i, k, n;

	for (i = 0; ; i++) {
		if (p > n_ev || n_ev - p < EVENTO_CABECERA)
			return -1;
		n = lee_u32(ev + p + EVENTO_N_EFECTOS);
		if (n > (n_ev - p - EVENTO_CABECERA) / 4u)
			return -1;
		if (i == evento)
			break;
		p += EVENTO_CABECERA + (size_t)n * 4u;
	}
	for (k = 0; k < n; k++) {
		uint32_t efecto = lee_u32(ev + p + EVENTO_CABECERA + (size_t)k * 4u);
		uint32_t objeto, grafico;
		const unsigned char *f;

		if (efecto >= n_ef / fila)
			continue;
		f = ef + (size_t)efecto * fila;
		objeto = lee_u32(f + EFECTO_OBJETO);
		grafico = lee_u32(f + EFECTO_GRAFICO);
		if (lee_u32(f + EFECTO_TIPO) != EFECTO_TIPO_GRAFICO || objeto >= out->n_objects ||
			grafico == 0 || grafico == UINT32_MAX)
			continue;
		destino[objeto] = grafico;
		out->n_changes++;
	}
	return 0;
}

int ee_epoch_graphics_load(ee_ssa *archive, const ee_techtree_db *tree,
		uint32_t n_objects, ee_epoch_graphics *out)
{
	void *efectos = NULL, *eventos = NULL;
	size_t n_efectos = 0, n_eventos = 0, fila = 0;
	unsigned e;
	int rc = -1;

	if (!out)
		return -1;
	memset(out, 0, sizeof *out);
	if (!archive || !tree || !tree->n_epochs || !n_objects)
		return -1;
	if (lee_entrada(archive, "db/dbeffects.dat", &efectos, &n_efectos) != 0 ||
		lee_entrada(archive, "db/dbevents.dat", &eventos, &n_eventos) != 0)
		goto fin;
	if (filas_cuadran(efectos, n_efectos, EFECTO_FILA_BASE))
		fila = EFECTO_FILA_BASE;
	else if (filas_cuadran(efectos, n_efectos, EFECTO_FILA_AOC))
		fila = EFECTO_FILA_AOC;
	else
		goto fin;
	out->n_objects = n_objects;
	out->n_epochs = (unsigned)tree->n_epochs;
	out->graphics = (uint32_t *)ee_calloc((size_t)out->n_epochs * n_objects,
		sizeof *out->graphics);
	for (e = 0; e < out->n_epochs; e++) {
		const ee_tech_node *epoca = ee_techtree_epoch_node(tree, e);
		uint32_t *destino = out->graphics + (size_t)e * n_objects;

		/* lo que no cambia en una epoca sigue como en la anterior */
		if (e > 0)
			memcpy(destino, destino - n_objects, n_objects * sizeof *destino);
		if (epoca && epoca->event_id != UINT32_MAX && aplica_evento(eventos, n_eventos,
			epoca->event_id, efectos, n_efectos, fila, destino, out) != 0)
			goto fin;
	}
	rc = 0;

fin:
	free(efectos);
	free(eventos);
	if (rc != 0)
		ee_epoch_graphics_free(out);
	return rc;
}

void ee_epoch_graphics_free(ee_epoch_graphics *db)
{
	if (!db)
		return;
	free(db->graphics);
	memset(db, 0, sizeof *db);
}

uint32_t ee_epoch_graphics_get(const ee_epoch_graphics *db, uint32_t object_id,
		unsigned epoch, uint32_t base)
{
	uint32_t grafico;

	if (!db || !db->graphics || object_id >= db->n_objects)
		return base;
	if (epoch >= db->n_epochs)
		epoch = db->n_epochs - 1;
	grafico = db->graphics[(size_t)epoch * db->n_objects + object_id];
	return grafico ? grafico : base;
}
