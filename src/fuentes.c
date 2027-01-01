/* SPDX-License-Identifier: GPL-3.0-only */
/* Los recursos del mapa por zonas. En los mapas grandes hay cientos de miles de arboles: quien
 * busca uno cerca solo mira las casillas de alrededor. No cambia ningun resultado, solo cuanto
 * se tarda; si no esta al dia se recorren todos.
 *
 * Las granjas van en una lista aparte porque su fuente se reutiliza y cambia de sitio. Las que
 * se anaden despues de montarlo quedan a la cola y se miran siempre. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "ee/ee.h"
#include "ee/economy.h"
#include "ee/skirmish.h"
#include "skirmish-interno.h"

/* Celdas de lado de cada casilla. */
#define LADO_CASILLA 16
/* Cuantas se admiten a la cola antes de rehacerlo. */
#define MAX_COLA 2048u

static int casilla(float v, int cuantas)
{
	int c = v > 0.0f ? (int)(v / (float)LADO_CASILLA) : 0;

	return c < cuantas ? c : cuantas - 1;
}

void fuentes_libera(ee_sk_match *m)
{
	if (!m->fuentes)
		return;
	free(m->fuentes->desde);
	free(m->fuentes->ids);
	free(m->fuentes->peces);
	free(m->fuentes->otros);
	free(m->fuentes->sueltas);
	free(m->fuentes);
	m->fuentes = NULL;
}

static int *lista_de(size_t n)
{
	return (int *)ee_malloc((n + 1) * sizeof(int));
}

void fuentes_al_dia(ee_sk_match *m)
{
	ee_sk_fuentes *f = m->fuentes;
	size_t i, n = m->n_sources, casillas, peces = 0, otros = 0, sueltas = 0;
	uint32_t ultimo = 0;
	int k;

	if (f && f->n <= n && n - f->n <= MAX_COLA && f->ancho_mapa == m->width &&
		f->alto_mapa == m->height)
		return;
	fuentes_libera(m);
	f = m->fuentes = (ee_sk_fuentes *)ee_calloc(1, sizeof *f);
	f->n = n;
	f->ancho_mapa = m->width;
	f->alto_mapa = m->height;
	f->ancho = (int)m->width / LADO_CASILLA + 1;
	f->alto = (int)m->height / LADO_CASILLA + 1;
	casillas = (size_t)f->ancho * (size_t)f->alto;
	f->desde = (uint32_t *)ee_calloc(casillas + 2, sizeof *f->desde);
	for (i = 0; i < n; i++) {
		const ee_sk_source *s = &m->sources[i];

		if (!i || s->object_id != ultimo) {
			ee_sk_footprint h;

			ultimo = s->object_id;
			ee_sk_footprint_at(m, ultimo, s->x, s->y, 0.0f, 0.0f, &h);
			f->medio = fmaxf(f->medio, h.medio_a + h.medio_b);
		}
		peces += s->object_id == EE_FISH_ID;
		otros += s->object_id != EE_FISH_ID && s->resource_type != EE_RESOURCE_WOOD;
		if (s->object_id == EE_SK_FARM_ID)
			sueltas++;
		else
			f->desde[(size_t)casilla(s->y, f->alto) * (size_t)f->ancho +
				(size_t)casilla(s->x, f->ancho) + 2]++;
	}
	f->ids = lista_de(n - sueltas);
	f->peces = lista_de(peces);
	f->otros = lista_de(otros);
	f->sueltas = lista_de(sueltas);
	for (i = 2; i < casillas + 2; i++)
		f->desde[i] += f->desde[i - 1];
	/* en orden dentro de cada casilla y de cada lista */
	for (i = 0; i < n; i++) {
		const ee_sk_source *s = &m->sources[i];

		k = (int)i;
		if (s->object_id == EE_FISH_ID)
			f->peces[f->n_peces++] = k;
		else if (s->resource_type != EE_RESOURCE_WOOD)
			f->otros[f->n_otros++] = k;
		if (s->object_id == EE_SK_FARM_ID)
			f->sueltas[f->n_sueltas++] = k;
		else
			f->ids[f->desde[(size_t)casilla(s->y, f->alto) * (size_t)f->ancho +
				(size_t)casilla(s->x, f->ancho) + 1]++] = k;
	}
}

float fuentes_medio(const ee_sk_match *m)
{
	return m->fuentes ? m->fuentes->medio : 0.0f;
}

fuentes_zona fuentes_en(const ee_sk_match *m, float x0, float y0, float x1, float y1)
{
	const ee_sk_fuentes *f = m->fuentes;
	fuentes_zona z;

	memset(&z, 0, sizeof z);
	z.m = m;
	if (!f || f->n > m->n_sources)
		return z; /* todas, desde la primera */
	z.x0 = casilla(x0, f->ancho);
	z.x1 = casilla(x1, f->ancho);
	z.y = casilla(y0, f->alto);
	z.y1 = casilla(y1, f->alto);
	z.con_casillas = 1;
	z.suelta = f->n;
	z.k = f->desde[(size_t)z.y * (size_t)f->ancho + (size_t)z.x0];
	z.fin = f->desde[(size_t)z.y * (size_t)f->ancho + (size_t)z.x1 + 1];
	return z;
}

int fuentes_sigue(fuentes_zona *z)
{
	const ee_sk_fuentes *f = z->m->fuentes;

	while (z->con_casillas) {
		if (z->k < z->fin)
			return f->ids[z->k++];
		if (++z->y > z->y1) {
			z->con_casillas = 0;
			z->con_sueltas = 1;
			z->k = 0;
			break;
		}
		z->k = f->desde[(size_t)z->y * (size_t)f->ancho + (size_t)z->x0];
		z->fin = f->desde[(size_t)z->y * (size_t)f->ancho + (size_t)z->x1 + 1];
	}
	if (z->con_sueltas) {
		if (z->k < f->n_sueltas)
			return f->sueltas[z->k++];
		z->con_sueltas = 0;
	}
	return z->suelta < z->m->n_sources ? (int)z->suelta++ : -1;
}
