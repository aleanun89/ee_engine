/* SPDX-License-Identifier: GPL-3.0-only */
/* Reglas extra, que no son del juego original: las armas de los portaaviones. Cada barco tiene
 * EE_SK_HUECOS huecos y en cada uno se monta un arma, que se paga y solo es suya.
 *
 * Cada arma dispara como un barco de los datos: de el salen a que puede dar y cuanto le quita la
 * armadura del otro. El dano, el alcance, el precio y el tiempo son propios. */
#include <string.h>

#include "skirmish-interno.h"

static const ee_sk_arma armas[EE_SK_ARMAS] = {
	[EE_SK_ARMA_CANON] = { .objeto = 119, .coste = { [EE_RESOURCE_GOLD] = 25, [EE_RESOURCE_IRON] = 75 },
		.tiempo = 15.0f, .ataque = 14.0f, .alcance = 5.6f, .cadencia = 4.0f },
	[EE_SK_ARMA_ANTIAEREO] = { .objeto = 163, .coste = { [EE_RESOURCE_GOLD] = 50,
		[EE_RESOURCE_IRON] = 50 }, .tiempo = 15.0f, .ataque = 18.0f, .alcance = 5.6f,
		.cadencia = 2.0f },
	[EE_SK_ARMA_TORPEDOS] = { .objeto = 250, .coste = { [EE_RESOURCE_GOLD] = 50,
		[EE_RESOURCE_IRON] = 75 }, .tiempo = 20.0f, .ataque = 16.0f, .alcance = 4.9f,
		.cadencia = 6.0f }
};

/* Cada cuantos pasos busca blanco un arma que no lo tiene. */
#define BUSCA_CADA 5u

const ee_sk_arma *ee_sk_weapon(int arma)
{
	return arma > EE_SK_ARMA_NADA && arma < EE_SK_ARMAS ? &armas[arma] : NULL;
}

int ee_sk_can_arm(const ee_sk_match *m, int indice)
{
	return m && (m->reglas_extra & EE_SK_REGLA_ARMAS) && indice >= 0 &&
		(size_t)indice < m->n_entities && m->entities[indice].alive &&
		ee_sk_is_carrier(&m->entities[indice]);
}

int ee_sk_weapon_state(const ee_sk_match *m, int team, int indice, int hueco, int arma)
{
	if (!ee_sk_can_arm(m, indice) || m->entities[indice].team != team || hueco < 0 ||
		hueco >= EE_SK_HUECOS || arma < EE_SK_ARMA_NADA || arma >= EE_SK_ARMAS)
		return EE_SK_ARMA_NO;
	if (arma == EE_SK_ARMA_NADA)
		return m->entities[indice].arma[hueco] ? EE_SK_ARMA_OK : EE_SK_ARMA_NO;
	if (m->entities[indice].arma[hueco])
		return EE_SK_ARMA_OCUPADO;
	return puede_pagar(m, team, armas[arma].coste) ? EE_SK_ARMA_OK : EE_SK_ARMA_RECURSOS;
}

int ee_sk_order_weapon(ee_sk_match *m, int team, int indice, int hueco, int arma)
{
	int estado = ee_sk_weapon_state(m, team, indice, hueco, arma), r;
	ee_sk_entity *e;

	if (estado != EE_SK_ARMA_OK)
		return estado;
	e = &m->entities[indice];
	if (arma) {
		paga(m, team, armas[arma].coste);
		e->arma_falta[hueco] = armas[arma].tiempo;
	} else {
		/* a medio montar se devuelve lo pagado; ya montada, no */
		for (r = 0; r < 7 && e->arma_falta[hueco] > 0.0f; r++)
			m->stock[team][r] += armas[e->arma[hueco]].coste[r];
		e->arma_falta[hueco] = 0.0f;
	}
	e->arma[hueco] = arma;
	e->arma_blanco[hueco] = 0;
	return EE_SK_ARMA_OK;
}

/* 1 si el arma, que dispara como `tira`, sigue pudiendo dar a la entidad `quien`. */
static int le_da(const ee_sk_match *m, const ee_sk_entity *tira, int quien, float alcance)
{
	const ee_sk_entity *o;

	if (quien < 0 || (size_t)quien >= m->n_entities)
		return 0;
	o = &m->entities[quien];
	return o->alive && ee_sk_enemigos(m, tira->team, o->team) && ee_sk_can_hit(m, tira, o) &&
		distancia(m, tira, quien) <= alcance;
}

void armas_paso(ee_sk_match *m, float dt)
{
	size_t i;
	int k;

	if (!(m->reglas_extra & EE_SK_REGLA_ARMAS))
		return;
	for (i = 0; i < m->n_entities; i++) {
		if (!ee_sk_can_arm(m, (int)i))
			continue;
		for (k = 0; k < EE_SK_HUECOS && m->entities[i].alive; k++) {
			ee_sk_entity *e = &m->entities[i], tira;
			const ee_sk_arma *a = ee_sk_weapon(e->arma[k]);
			int blanco = e->arma_blanco[k] - 1;
			float d;

			e->arma_blanco[k] = 0;
			if (!a || e->ausente > 0.0f)
				continue;
			if (e->arma_falta[k] > 0.0f) {
				e->arma_falta[k] = e->arma_falta[k] > dt ? e->arma_falta[k] - dt : 0.0f;
				continue;
			}
			tira = *e;
			tira.type_id = a->objeto;
			if (!le_da(m, &tira, blanco, a->alcance))
				blanco = (m->ticks + i) % BUSCA_CADA ? -1 :
					enemigo_mas_cercano(m, &tira, a->alcance, a->alcance, 0, &d);
			if (blanco < 0)
				continue;
			e->arma_blanco[k] = blanco + 1;
			dispara(m, &tira, blanco, a->ataque, dt);
		}
	}
}
