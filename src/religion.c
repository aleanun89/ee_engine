/* SPDX-License-Identifier: GPL-3.0-only */
/* Datos de la religion; ver ee/religion.h y docs/RELIGION.md. */
#include "ee/religion.h"

#include "ee/ee.h"

#include <stdlib.h>
#include <string.h>

#define FILA_AREA 188u
#define FILA_CALAMIDAD 236u
#define FILA_CONJUNTO 184u
#define FILA_OBJETO_BASE 1948u
#define FILA_OBJETO_AOC 1960u
#define FAMILIA_SACERDOTE 6u
#define FAMILIA_HEROE 8u
#define FAMILIA_POSEIDON 43u
#define POSEIDON_ID 298u
#define CONJUNTO_EDIFICIOS 101u
#define CONJUNTO_MARAVILLAS 132u

/* La fila de dbcalamity.dat de cada EE_CAL_*. */
static const uint32_t fila_de[EE_CAL_TIPOS] = { 3, 4, 7, 8, 9, 10, 13, 14, 15, 16, 17, 18, 19,
	20, 21, 22 };

static float lee_f32(const unsigned char *p)
{
	uint32_t bits = ee_u32(p);
	float valor;

	memcpy(&valor, &bits, sizeof valor);
	return valor;
}

/* Un numero de 0 a `maximo`, o 0 si no lo es. */
static float medida(const unsigned char *p, float maximo)
{
	float valor = lee_f32(p);

	return valor >= 0.0f && valor <= maximo ? valor : 0.0f;
}

static uint32_t sin_nulo(uint32_t valor)
{
	return valor == 0xFFFFFFFFu ? 0u : valor;
}

/* Entrada con recuento de 4 bytes y filas de `fila` bytes, o NULL. */
static unsigned char *lee_tabla(ee_ssa *archivo, const char *ruta, size_t fila, size_t otra,
		uint32_t *n, size_t *lado)
{
	void *datos = NULL;
	size_t tam = 0;
	int indice = ee_ssa_find(archivo, ruta);

	if (indice < 0 || ee_ssa_read(archivo, (size_t)indice, &datos, &tam) != 0)
		return NULL;
	if (tam >= 4) {
		*n = ee_u32((const unsigned char *)datos);
		if (*n > 0 && ((tam - 4) / fila == *n || (otra && (tam - 4) / otra == *n))) {
			*lado = (tam - 4) / fila == *n ? fila : otra;
			return (unsigned char *)datos;
		}
	}
	free(datos);
	return NULL;
}

/* Lo mismo que ee_economy_in_set y, ademas, la lista de los que no (+176). Un conjunto que
 * no nombra a nadie son todos: asi lo usan "All Units" y "Exclude Buildings...". */
static int en_conjunto(const ee_economy_db *eco, uint32_t conjunto, const ee_economy_object *o)
{
	const unsigned char *fila;
	uint32_t menos;
	unsigned k;
	int vacio = 1;

	if (!eco->sets || conjunto >= eco->n_sets)
		return 0;
	fila = eco->sets + 4 + (size_t)conjunto * FILA_CONJUNTO;
	for (k = 0; k < 16; k++)
		if (sin_nulo(ee_u32(fila + 108 + 4 * k)))
			vacio = 0;
	if (sin_nulo(ee_u32(fila + 172)))
		vacio = 0;
	menos = sin_nulo(ee_u32(fila + 176));
	return (vacio || ee_economy_in_set(eco, conjunto, o)) &&
		!(menos && ee_economy_in_set(eco, menos, o));
}

/* Barcos de guerra y de pesca, portaaviones y submarinos. */
static int es_barco(uint32_t familia)
{
	return familia == 7 || familia == 9 || familia == 21 || familia == 47 || familia == 50;
}

/* Un bit por cada una que alguna fila del arbol le deja lanzar. */
static unsigned lanza(const ee_techtree_db *arbol, uint32_t objeto)
{
	unsigned cuales = 0;
	size_t i;
	uint32_t k;
	int tipo;

	for (i = 0; arbol && i < arbol->n_nodes; i++) {
		const ee_tech_node *f = &arbol->nodes[i];

		if (f->tech_type != EE_TECH_TYPE_CALAMITY)
			continue;
		for (tipo = 0; tipo < EE_CAL_TIPOS && f->calamity_id != fila_de[tipo]; tipo++)
			;
		for (k = 0; tipo < EE_CAL_TIPOS && k < f->n_builders; k++)
			if (f->builders[k] == objeto)
				cuales |= 1u << tipo;
	}
	return cuales;
}

static void mira_objeto(const ee_economy_db *eco, const ee_techtree_db *arbol,
		const unsigned char *fila, const ee_religion_db *db, uint32_t id,
		ee_religion_objeto *out)
{
	const ee_economy_object *o = ee_economy_get(eco, id);
	const ee_economy_object *sacerdote = ee_economy_get(eco, EE_SACERDOTE_ID);
	const ee_economy_object *poseidon = ee_economy_get(eco, POSEIDON_ID);
	uint32_t area = sin_nulo(ee_u32(fila + 752)), poder = ee_u32(fila + 904);
	uint32_t recarga = ee_u32(fila + 908), convierte = ee_u32(fila + 916);
	int tipo;

	if (!o)
		return;
	if (area && ee_religion_area(db, area))
		out->area = area;
	if (poder <= 10000 && recarga <= 10000 && convierte <= 600000) {
		out->poder = (float)poder;
		out->recarga = (float)recarga;
		out->convierte = (float)convierte / 1000.0f;
	}
	if (en_conjunto(eco, CONJUNTO_EDIFICIOS, o))
		out->rasgos |= EE_RASGO_EDIFICIO;
	if (en_conjunto(eco, CONJUNTO_MARAVILLAS, o))
		out->rasgos |= EE_RASGO_MARAVILLA;
	if (sacerdote && ee_economy_multiplier(eco, sacerdote, o) > 0.0f &&
		(o->population > 0 || (out->rasgos & EE_RASGO_EDIFICIO)))
		out->rasgos |= EE_RASGO_CONVERTIBLE;
	if (o->family == FAMILIA_HEROE)
		out->rasgos |= EE_RASGO_HEROE;
	if (es_barco(o->family))
		out->rasgos |= EE_RASGO_BARCO;
	out->lanza = lanza(arbol, id);
	if (out->lanza & ((1u << EE_CAL_DE_PROFETA) - 1u))
		out->rasgos |= EE_RASGO_PROFETA | EE_RASGO_RELIGIOSO;
	if (out->lanza >> EE_CAL_DE_PROFETA & ((1u << (EE_CAL_DE_ROBOT - EE_CAL_DE_PROFETA)) - 1u))
		out->rasgos |= EE_RASGO_ROBOT;
	if (o->family == FAMILIA_POSEIDON && out->convierte > 0.0f)
		out->rasgos |= EE_RASGO_ROBOT | EE_RASGO_ASIMILA;
	if (poseidon && o->population > 0 && ee_economy_multiplier(eco, poseidon, o) > 0.0f)
		out->rasgos |= EE_RASGO_ASIMILABLE;
	if (o->family == FAMILIA_SACERDOTE)
		out->rasgos |= EE_RASGO_RELIGIOSO;
	if (out->convierte > 0.0f && !(out->rasgos & (EE_RASGO_RELIGIOSO | EE_RASGO_ASIMILA))) {
		out->rasgos |= EE_RASGO_CONVIERTE;
		out->alcance = medida(fila + 924, 100.0f);
	}
	for (tipo = 0; tipo < EE_CAL_TIPOS; tipo++) {
		if (tipo == EE_CAL_VOLCAN) {
			/* su fila dice "edificios", como las de relleno; el manual, que tira
			 * bolas de fuego que danan. Regla propia: a todo lo que no vuela. */
			if (o->air == EE_AIR_NONE && o->family != 7 &&
				(o->population > 0 || (out->rasgos & EE_RASGO_EDIFICIO)))
				out->afecta |= 1u << tipo;
		} else if (tipo >= EE_CAL_DE_PROFETA) {
			/* sus conjuntos traen tambien recursos y adornos, que no se mueven */
			if (o->population > 0 && tipo != EE_CAL_TELETRANSPORTE &&
				en_conjunto(eco, db->calamidad[tipo].conjunto, o))
				out->afecta |= 1u << tipo;
		} else if (en_conjunto(eco, db->calamidad[tipo].conjunto, o)) {
			out->afecta |= 1u << tipo;
		}
	}
}

static int carga_areas(ee_ssa *archivo, ee_religion_db *db)
{
	uint32_t n = 0, i;
	size_t lado = 0;
	unsigned char *t = lee_tabla(archivo, "db/dbareaeffect.dat", FILA_AREA, 0, &n, &lado);

	if (!t)
		return -1;
	db->areas = (ee_area_sagrada *)ee_calloc(n, sizeof *db->areas);
	for (i = 0; i < n; i++) {
		const unsigned char *f = t + 4 + (size_t)i * lado;
		uint32_t tipo = ee_u32(f + 108);
		ee_area_sagrada *a = &db->areas[db->n_areas];

		if (tipo != EE_AREA_TEMPLO && tipo != EE_AREA_UNIVERSIDAD)
			continue;
		a->fila = ee_u32(f + 104);
		a->tipo = tipo;
		a->conjunto = ee_u32(f + 120);
		a->radio = medida(f + 156, 100.0f);
		db->n_areas++;
	}
	free(t);
	return db->n_areas > 0 ? 0 : -1;
}

static int carga_calamidades(ee_ssa *archivo, ee_religion_db *db)
{
	uint32_t n = 0;
	size_t lado = 0;
	unsigned char *t = lee_tabla(archivo, "db/dbcalamity.dat", FILA_CALAMIDAD, 0, &n, &lado);
	int tipo, k;

	if (!t)
		return -1;
	for (tipo = 0; tipo < EE_CAL_TIPOS; tipo++) {
		ee_calamidad_fila *c = &db->calamidad[tipo];
		const unsigned char *f = t + 4 + (size_t)fila_de[tipo] * lado;

		if (fila_de[tipo] >= n || ee_u32(f + 220) > 10000 || ee_u32(f + 140) > 3600000) {
			free(t);
			return -1;
		}
		c->fila = fila_de[tipo];
		memcpy(c->nombre, f, 100);
		c->alcance = medida(f + 120, 100000.0f);
		c->apunta = ee_u32(f + 136);
		c->duracion_ms = ee_u32(f + 140);
		c->objeto = sin_nulo(ee_u32(f + 176));
		for (k = 0; k < 6; k++)
			c->param[k] = ee_u32(f + 180 + 4 * k);
		for (k = 0; k < 4; k++)
			c->factor[k] = lee_f32(f + 100 + 4 * k);
		c->coste = ee_u32(f + 220);
		c->conjunto = ee_u32(f + 224);
		c->texto = ee_u32(f + 228);
	}
	free(t);
	return 0;
}

int ee_religion_load(ee_ssa *archivo, const ee_economy_db *eco, const ee_techtree_db *arbol,
		ee_religion_db *out)
{
	unsigned char *t;
	uint32_t n = 0, i;
	size_t lado = 0;

	if (!out)
		return -1;
	memset(out, 0, sizeof *out);
	if (!archivo || !eco || carga_areas(archivo, out) != 0 ||
		carga_calamidades(archivo, out) != 0) {
		ee_religion_free(out);
		return -1;
	}
	t = lee_tabla(archivo, "db/dbobjects.dat", FILA_OBJETO_BASE, FILA_OBJETO_AOC, &n, &lado);
	if (!t) {
		ee_religion_free(out);
		return -1;
	}
	out->n_objetos = eco->n_objects;
	out->objetos = (ee_religion_objeto *)ee_calloc(out->n_objetos, sizeof *out->objetos);
	for (i = 0; i < n; i++) {
		const unsigned char *f = t + 4 + (size_t)i * lado;
		uint32_t id = ee_u32(f + 116);

		if (id > 0 && id < out->n_objetos)
			mira_objeto(eco, arbol, f, out, id, &out->objetos[id]);
	}
	free(t);
	return 0;
}

void ee_religion_free(ee_religion_db *db)
{
	if (!db)
		return;
	free(db->objetos);
	free(db->areas);
	memset(db, 0, sizeof *db);
}

const ee_religion_objeto *ee_religion_get(const ee_religion_db *db, uint32_t objeto)
{
	static const ee_religion_objeto ninguno;

	return db && db->objetos && objeto < db->n_objetos ? &db->objetos[objeto] : &ninguno;
}

const ee_area_sagrada *ee_religion_area(const ee_religion_db *db, uint32_t fila)
{
	uint32_t i;

	for (i = 0; db && i < db->n_areas; i++)
		if (db->areas[i].fila == fila)
			return &db->areas[i];
	return NULL;
}

int ee_religion_suma(ee_religion_mejora *m, const ee_tech_effect *e)
{
	if (!m || !e || e->type != EE_EFFECT_ATTRIBUTE)
		return 0;
	switch (e->attribute) {
	case EE_ATRIBUTO_ALCANCE:
		m->alcance += e->absolute;
		return 1;
	case EE_ATRIBUTO_RECARGA:
		m->recarga += e->absolute;
		return 1;
	case EE_ATRIBUTO_CONVIERTE_SACERDOTES:
		m->religiosos = 1;
		return 1;
	case EE_ATRIBUTO_CONVIERTE_EDIFICIOS:
		m->edificios = 1;
		return 1;
	case EE_ATTRIBUTE_AREA:
		m->area = e->area;
		return 1;
	default:
		return 0;
	}
}

void ee_religion_mejoras(const ee_economy_db *eco, const ee_techtree_db *arbol,
		const unsigned char *investigadas, size_t n, uint32_t objeto, ee_religion_mejora *out)
{
	const ee_economy_object *o = ee_economy_get(eco, objeto);
	size_t i;
	uint32_t k;

	memset(out, 0, sizeof *out);
	if (!o || !arbol || !investigadas)
		return;
	/* las filas van por epocas: la ultima zona es la mas grande */
	for (i = 0; i < arbol->n_nodes; i++) {
		const ee_tech_node *f = &arbol->nodes[i];

		if (f->tech_id >= n || !(investigadas[f->tech_id] & 1u))
			continue;
		for (k = 0; k < f->n_effects; k++) {
			const ee_tech_effect *e = &f->effects[k];

			if (e->object ? e->object == objeto : ee_economy_in_set(eco, e->set, o))
				(void)ee_religion_suma(out, e);
		}
	}
}

float ee_religion_recarga(const ee_religion_objeto *o, const ee_religion_mejora *m, float poder,
		float dt)
{
	poder += (o->recarga + (m ? m->recarga : 0.0f)) * dt;
	return poder < o->poder ? poder : o->poder;
}
