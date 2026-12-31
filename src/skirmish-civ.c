/* SPDX-License-Identifier: GPL-3.0-only */
/* Las civilizaciones en la partida: lo que suman sus bonificaciones y los poderes que se
 * aplican (docs/CIVILIZACIONES.md). Sin civilizaciones nada de esto cambia la partida.
 *
 * Todas las partes se suman sobre lo que dicen los datos, con lo investigado y los puntos de
 * mejora, y no unas sobre otras (suposicion). */
#include "skirmish-interno.h"
#include "ee/ee.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Valores propios: cada cuantos esclavos hace falta un caido mas para el siguiente, y el
 * desnivel, en la altura del terreno, desde el que se pelea cuesta abajo. */
#define ESCALON_ESCLAVOS 5u
#define DESNIVEL 0.5f
/* Segundos quieta hasta camuflarse (guia oficial, "idle for 10 seconds"). */
#define QUIETA 10.0f

void civ_libera(ee_sk_match *m)
{
	int k;

	if (!m || !m->civs)
		return;
	for (k = 0; k < EE_SK_TEAMS; k++)
		free(m->civs->de[k].objeto);
	free(m->civs);
	m->civs = NULL;
}

int ee_sk_set_civs(ee_sk_match *m, const ee_civ_db *db)
{
	civ_libera(m);
	if (!m || !db || !db->n_categorias)
		return -1;
	m->civs = (struct ee_sk_civs *)ee_calloc(1, sizeof *m->civs);
	m->civs->db = db;
	return 0;
}

int ee_sk_set_civ(ee_sk_match *m, int team, const ee_civ *civ)
{
	ee_sk_civ_de *c;
	size_t i;

	if (!m || !m->civs || !m->economy || team < 0 || team >= EE_SK_TEAMS)
		return -1;
	c = &m->civs->de[team];
	free(c->objeto);
	memset(c, 0, sizeof *c);
	if (!civ) {
		reglas_de_poderes(m);
		return 0;
	}
	poderes_estado_inicial(&c->poderes);
	c->tiene = 1;
	c->civ = *civ;
	ee_civ_suma_jugador(m->civs->db, civ, &c->jugador);
	for (i = 0; i < m->economy->n_objects; i++)
		if (m->economy->objects[i].id >= c->n)
			c->n = (size_t)m->economy->objects[i].id + 1;
	c->objeto = (ee_civ_suma *)ee_calloc(c->n, sizeof *c->objeto);
	for (i = 0; i < c->n; i++)
		ee_civ_suma_objeto(m->civs->db, civ, m->economy, (uint32_t)i, &c->objeto[i]);
	reglas_de_poderes(m);
	return 0;
}

static const ee_sk_civ_de *civ_de(const ee_sk_match *m, int team)
{
	return m && m->civs && team >= 0 && team < EE_SK_TEAMS && m->civs->de[team].tiene ?
		&m->civs->de[team] : NULL;
}

const ee_civ *ee_sk_civ(const ee_sk_match *m, int team)
{
	const ee_sk_civ_de *c = civ_de(m, team);

	return c ? &c->civ : NULL;
}

float ee_sk_civ_part(const ee_sk_match *m, int team, uint32_t type_id, unsigned atributo)
{
	const ee_sk_civ_de *c = civ_de(m, team);

	if (!c || atributo >= EE_CIV_ATRIBUTOS)
		return 0.0f;
	return (type_id < c->n ? c->objeto[type_id].parte[atributo] : 0.0f) +
		c->jugador.parte[atributo];
}

const ee_civ_poder *ee_sk_civ_power(const ee_sk_match *m, int team, uint32_t numero)
{
	const ee_sk_civ_de *c = civ_de(m, team);
	const ee_civ_poder *suyo = c ? ee_civ_su_poder(&c->civ, numero) : NULL;
	size_t i;

	if (!c || suyo)
		return suyo;
	/* los robados con la adaptacion */
	if (c->poderes.robados && numero >= EE_CIV_PODER_FLECHAS && numero <= EE_CIV_PODER_INMEDIATA &&
		(c->poderes.robados & EE_SK_BIT_PODER(numero)))
		for (i = 0; i < m->civs->db->n_poderes; i++)
			if (m->civs->db->poderes[i].numero == numero)
				return &m->civs->db->poderes[i];
	return NULL;
}

unsigned ee_sk_civ_slaves(const ee_sk_match *m, int team)
{
	const ee_sk_civ_de *c = civ_de(m, team);

	return c ? (unsigned)c->esclavos : 0;
}

/* --------------------------------------------------------- precios y tiempos */

void civ_abarata(const ee_sk_match *m, int team, uint32_t type_id, float cost[7])
{
	float menos = ee_sk_civ_part(m, team, type_id, EE_CIV_MENOS_COSTE);
	int i;

	for (i = 0; menos > 0.0f && i < 7; i++) /* a la unidad mas cercana */
		cost[i] = floorf(cost[i] * (1.0f - menos) + 0.5f);
}

float civ_tarda(const ee_sk_match *m, int team, uint32_t type_id, float segundos)
{
	return segundos * (1.0f - ee_sk_civ_part(m, team, type_id, EE_CIV_MENOS_TIEMPO));
}

void ee_sk_stock_for(const ee_sk_match *m, int team, const float *cost, float hay[7])
{
	float sobra;

	memcpy(hay, m->stock[team], 7 * sizeof *hay);
	if (!ee_sk_civ_power(m, team, EE_CIV_PODER_METALURGIA))
		return;
	/* el oro que sobra vale por hierro, y al reves */
	sobra = m->stock[team][EE_RESOURCE_GOLD] - cost[EE_RESOURCE_GOLD];
	if (sobra > 0.0f && hay[EE_RESOURCE_IRON] < cost[EE_RESOURCE_IRON])
		hay[EE_RESOURCE_IRON] += sobra;
	sobra = m->stock[team][EE_RESOURCE_IRON] - cost[EE_RESOURCE_IRON];
	if (sobra > 0.0f && hay[EE_RESOURCE_GOLD] < cost[EE_RESOURCE_GOLD])
		hay[EE_RESOURCE_GOLD] += sobra;
}

void civ_cambia_metal(ee_sk_match *m, int team)
{
	float *hay = m->stock[team];

	if (!ee_sk_civ_power(m, team, EE_CIV_PODER_METALURGIA))
		return;
	if (hay[EE_RESOURCE_IRON] < 0.0f) {
		hay[EE_RESOURCE_GOLD] += hay[EE_RESOURCE_IRON];
		hay[EE_RESOURCE_IRON] = 0.0f;
	} else if (hay[EE_RESOURCE_GOLD] < 0.0f) {
		hay[EE_RESOURCE_IRON] += hay[EE_RESOURCE_GOLD];
		hay[EE_RESOURCE_GOLD] = 0.0f;
	}
}

int ee_sk_source_slots(const ee_sk_match *m, int team, int source)
{
	uint32_t id = m->sources[source].object_id;
	int plazas = ee_fuente_plazas(id);
	const ee_civ_poder *p = ee_sk_civ_power(m, team, EE_CIV_PODER_MINERIA);

	if (p && (int)p->cuantos > plazas)
		switch (ee_economy_gather_attribute(ee_economy_get(m->economy, id))) {
		case EE_ATTRIBUTE_GATHER_STONE: case EE_ATTRIBUTE_GATHER_GOLD:
		case EE_ATTRIBUTE_GATHER_IRON: case EE_ATTRIBUTE_GATHER_FORAGE:
			return (int)p->cuantos;
		default:
			break;
		}
	return plazas;
}

/* ------------------------------------------------------------------ combate */

float civ_cuesta_abajo(const ee_sk_match *m, const ee_sk_entity *e, const ee_sk_entity *o)
{
	const ee_sk_civ_de *c = civ_de(m, e->team);
	float mas = c ? c->jugador.parte[EE_CIV_COMBATE_MONTANA] : 0.0f;

	if (!(mas > 0.0f) || !m->relieve || e->aire || o->aire ||
		m->relieve(m->relieve_datos, e->x, e->y) <
		m->relieve(m->relieve_datos, o->x, o->y) + DESNIVEL)
		return 1.0f;
	return 1.0f + mas;
}

void civ_cae(ee_sk_match *m, const ee_sk_entity *e)
{
	const ee_civ_poder *seguro;
	float cost[7];
	int k;

	if (!m->civs)
		return;
	seguro = ee_sk_civ_power(m, e->team, EE_CIV_PODER_SEGURO);
	/* una puerta se paga una vez y cae por celdas; lo que esta en obras no estaba pagado */
	if (seguro && !e->under_construction && (!e->grupo || e->puerta == EE_PUERTA_CELDAS / 2 + 1) &&
		ee_sk_object_cost(m, e->type_id, cost) == 0) {
		civ_abarata(m, e->team, e->type_id, cost);
		for (k = 0; k < 7; k++)
			m->stock[e->team][k] += cost[k] * seguro->valor;
	}
	for (k = 0; e->type_id == EE_SK_CITIZEN_ID && k < m->n_jugadores; k++)
		if (ee_sk_civ_power(m, k, EE_CIV_PODER_ESCLAVITUD) && ee_sk_enemigos(m, k, e->team))
			m->civs->de[k].caidos++;
}

/* ------------------------------------------------------------- vista y sigilo */

float civ_vista(const ee_sk_match *m, int team, uint32_t type_id)
{
	const ee_civ_poder *p = m->civs && (type_id == EE_SK_CAPITAL_ID ||
		type_id == EE_SK_TOWN_CENTER_ID) ? ee_sk_civ_power(m, team, EE_CIV_PODER_EXPLORACION) : NULL;

	return p ? p->valor : 0.0f;
}

int civ_oculta(const ee_sk_match *m, const ee_sk_entity *e)
{
	return m->civs && !e->building && es_religioso(m, e->type_id) &&
		ee_sk_is_priest(m, e->type_id) &&
		ee_sk_civ_power(m, e->team, EE_CIV_PODER_EMISARIOS) != NULL;
}

void civ_camufla(ee_sk_match *m, float dt)
{
	const ee_civ_poder *p[EE_SK_TEAMS];
	int k, alguno = 0;
	size_t i;

	for (k = 0; k < EE_SK_TEAMS; k++) {
		p[k] = ee_sk_civ_power(m, k, EE_CIV_PODER_CAMUFLAJE);
		alguno |= p[k] != NULL;
	}
	for (i = 0; alguno && i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];

		if (!p[e->team])
			continue;
		if (!e->alive || e->building || e->moving || e->state != EE_SK_IDLE || e->target >= 0 ||
			!ee_economy_in_set(m->economy, p[e->team]->conjunto, ee_economy_get(m->economy, e->type_id))) {
			e->quieto = 0.0f;
			continue;
		}
		if (e->quieto < QUIETA)
			e->quieto += dt;
		else
			e->camuflado = EE_SK_CAMUFLAJE_DURA;
	}
}

/* -------------------------------------------------------------- cada partida */

void civ_empieza(ee_sk_match *m)
{
	int k;

	for (k = 0; m->civs && k < m->n_jugadores; k++)
		m->civs->de[k].caidos = m->civs->de[k].esclavos = 0;
	poderes_empieza(m);
}

void civ_paso(ee_sk_match *m)
{
	size_t i;
	int k;

	for (k = 0; m->civs && k < m->n_jugadores; k++) {
		ee_sk_civ_de *c = &m->civs->de[k];

		if (ee_sk_civ_power(m, k, EE_CIV_PODER_EXPANSION))
			for (i = 0; i < m->n_entities; i++)
				if (m->entities[i].alive && m->entities[i].team == k &&
					m->entities[i].type_id == EE_SK_SETTLEMENT_ID &&
					!m->entities[i].under_construction)
					mejora_edificio(m, (int)i, EE_SK_TOWN_CENTER_ID);
		while (c->caidos > c->esclavos / ESCALON_ESCLAVOS) {
			c->caidos -= 1u + c->esclavos / ESCALON_ESCLAVOS;
			/* el que no cabe se pierde */
			if (m->capital[k] >= 0 && ee_sk_population(m, k) < ee_sk_pop_cap(m, k) &&
				sale_del_edificio(m, m->capital[k], EE_SK_CITIZEN_ID))
				c->esclavos++;
		}
	}
}
