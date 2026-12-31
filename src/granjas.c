/* SPDX-License-Identifier: GPL-3.0-only */
/* Granjas y graneros; ver ee/granjas.h. */
#include "ee/granjas.h"

#include "ee/ee.h"

#include <stdlib.h>
#include <string.h>

#define PLAZAS_FUENTE 6

/* Lado de la granja y del granero, en celdas del marco del juego. */
#define LADO 2

static const int huecos[EE_GRANJAS_POR_GRANERO][2] = {
	{ 1, 0 }, { 0, -1 }, { -1, 0 }, { 0, 1 }, { 1, -1 }, { -1, -1 }, { -1, 1 }, { 1, 1 }
};

int ee_fuente_plazas(uint32_t object_id)
{
	return object_id == EE_GRANJA_ID ? 1 : PLAZAS_FUENTE;
}

void ee_granja_hueco(int k, float *da, float *db)
{
	int vale = k >= 0 && k < EE_GRANJAS_POR_GRANERO;

	*da = vale ? (float)(huecos[k][0] * LADO) : 0.0f;
	*db = vale ? (float)(huecos[k][1] * LADO) : 0.0f;
}

int ee_granja_en_hueco(float da, float db)
{
	int k;

	for (k = 0; k < EE_GRANJAS_POR_GRANERO; k++) {
		float x, y;

		ee_granja_hueco(k, &x, &y);
		x -= da;
		y -= db;
		if (x > -0.1f && x < 0.1f && y > -0.1f && y < 0.1f)
			return k;
	}
	return -1;
}

int ee_granja_libre(unsigned ocupados)
{
	int k;

	for (k = 0; k < EE_GRANJAS_POR_GRANERO; k++)
		if (!(ocupados & (1u << k)))
			return k;
	return -1;
}

uint32_t ee_granero_lleno(uint32_t object_id, int dentro, int caben)
{
	return object_id == EE_GRANERO_ID && caben > 0 && dentro >= caben ?
		EE_GRANERO_MEJORADO_ID : 0u;
}

void ee_granjas_libera(ee_granjas *g)
{
	free(g->lazos);
	memset(g, 0, sizeof *g);
}

int ee_granjas_reutiliza(const ee_granjas *g)
{
	size_t i;

	for (i = 0; i < g->n; i++)
		if (g->lazos[i].granja < 0)
			return g->lazos[i].fuente;
	return -1;
}

void ee_granjas_une(ee_granjas *g, int fuente, int granja)
{
	size_t i;

	for (i = 0; i < g->n && g->lazos[i].fuente != fuente; i++)
		;
	if (i == g->n) {
		if (g->n == g->caben) {
			g->caben = g->caben ? 2 * g->caben : 16;
			g->lazos = (ee_granja_lazo *)ee_realloc(g->lazos, g->caben * sizeof *g->lazos);
		}
		g->lazos[g->n++].fuente = fuente;
	}
	g->lazos[i].granja = granja;
}

static ee_granja_lazo *lazo_de(const ee_granjas *g, int granja)
{
	size_t i;

	for (i = 0; granja >= 0 && i < g->n; i++)
		if (g->lazos[i].granja == granja)
			return &g->lazos[i];
	return NULL;
}

int ee_granjas_quita(ee_granjas *g, int granja)
{
	ee_granja_lazo *l = lazo_de(g, granja);

	if (!l)
		return -1;
	l->granja = -1;
	return l->fuente;
}

int ee_granjas_fuente(const ee_granjas *g, int granja)
{
	const ee_granja_lazo *l = lazo_de(g, granja);

	return l ? l->fuente : -1;
}

int ee_granjas_granja(const ee_granjas *g, int fuente)
{
	size_t i;

	for (i = 0; i < g->n; i++)
		if (g->lazos[i].fuente == fuente)
			return g->lazos[i].granja;
	return -1;
}
