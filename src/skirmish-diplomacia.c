/* SPDX-License-Identifier: GPL-3.0-only */
/* La diplomacia de la partida: proponer, contestar, romper y mandar recursos, y lo que hacen
 * los jugadores automaticos. Las reglas estan en ee/alianzas.h; aqui se conectan con la vista,
 * las puertas y las reservas. Con las alianzas fijas nada de esto cambia la partida. */
#include "skirmish-interno.h"

#include <math.h>
#include <string.h>

/* Lo que pesa cada unidad de combate al comparar ejercitos (propio): su vida y, por cada
 * punto de dano por golpe, otro tanto. */
#define PESO_ATAQUE 10.0f

void ee_sk_set_diplomacy(ee_sk_match *m, int libre)
{
	/* entre dos no hay nada que pactar */
	if (m)
		m->alianzas.fijas = !libre || m->n_jugadores < 3;
}

static void mide_fuerzas(const ee_sk_match *m, int fuerza[EE_ALIANZAS_MAX])
{
	size_t i;

	memset(fuerza, 0, EE_ALIANZAS_MAX * sizeof *fuerza);
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		const ee_economy_object *o;

		if (!e->alive || e->building || e->type_id == EE_SK_CITIZEN_ID)
			continue;
		o = m->economy ? ee_economy_get(m->economy, e->type_id) : NULL;
		if (o && o->attack > 0.0f && fuerza[e->team] < 50000000)
			fuerza[e->team] += (int)fminf(e->hp + PESO_ATAQUE * o->attack, 1.0e6f);
	}
}

int ee_sk_propose(ee_sk_match *m, int de, int para, int relacion, int *respuesta)
{
	const ee_caracter *c;
	int motivo = ee_alianzas_propone(&m->alianzas, de, para, relacion), que;
	int fuerza[EE_ALIANZAS_MAX];

	if (respuesta)
		*respuesta = EE_RESP_SI;
	if (motivo != EE_ALI_OK)
		return motivo;
	if (m->alianzas.propuesta[de][para]) { /* si no, el otro ya lo habia pedido */
		if (!m->ia[para].automatico) {
			if (respuesta)
				*respuesta = -1;
			return EE_ALI_OK;
		}
		c = ee_caracter_de(m->ia[para].caracter);
		if (!c)
			c = ee_caracter_de(EE_CARACTER_ESTANDAR);
		mide_fuerzas(m, fuerza);
		que = ee_alianzas_responde(&m->alianzas, &c->trato, para, de, relacion, fuerza);
		if (respuesta)
			*respuesta = que;
		if (que != EE_RESP_SI) {
			(void)ee_alianzas_rechaza(&m->alianzas, para, de);
			return EE_ALI_OK;
		}
		(void)ee_alianzas_acepta(&m->alianzas, para, de);
	}
	ee_sk_relaciones(m);
	return EE_ALI_OK;
}

int ee_sk_answer(ee_sk_match *m, int quien, int de, int acepta)
{
	int motivo = acepta ? ee_alianzas_acepta(&m->alianzas, quien, de) :
		ee_alianzas_rechaza(&m->alianzas, quien, de);

	if (motivo == EE_ALI_OK && acepta)
		ee_sk_relaciones(m);
	return motivo;
}

int ee_sk_break(ee_sk_match *m, int quien, int con)
{
	int motivo = ee_alianzas_rompe(&m->alianzas, quien, con);

	if (motivo == EE_ALI_OK)
		ee_sk_relaciones(m);
	return motivo;
}

#define COMISION 50 /* deducida: ver EE_ATTRIBUTE_COMISION */

int ee_sk_commission(const ee_sk_match *m, int team)
{
	float quita = 0.0f;
	size_t i;
	uint32_t k;
	int queda;

	for (i = 0; m && m->techtree && i < m->n_research_offers; i++) {
		const ee_tech_node *node = ee_techtree_get(m->techtree, m->research_offers[i]);

		for (k = 0; node && k < node->n_effects; k++)
			if (node->effects[k].type == EE_EFFECT_ATTRIBUTE &&
				node->effects[k].attribute == EE_ATTRIBUTE_COMISION &&
				ee_sk_research_done(m, team, node->tech_id))
				quita += node->effects[k].relative;
	}
	queda = COMISION - (int)(100.0f * quita + 0.5f);
	return queda < 0 ? 0 : queda > COMISION ? COMISION : queda;
}

int ee_sk_send(ee_sk_match *m, int de, int para, int recurso, int cantidad)
{
	int estado;

	if (de < 0 || para < 0 || de >= m->n_jugadores || para >= m->n_jugadores)
		return EE_ALI_JUGADOR;
	if (recurso < EE_RESOURCE_FOOD || recurso > EE_RESOURCE_IRON)
		return EE_ALI_CANTIDAD;
	estado = ee_alianzas_envia(&m->alianzas, de, para, recurso, cantidad, ee_sk_commission(m, de),
		m->stock[de], m->stock[para]);
	if (estado == EE_ALI_OK)
		guion_envia(m, de, para, recurso, (float)cantidad);
	return estado;
}

void ia_diplomacia(ee_sk_match *m, int team, const ee_caracter *c)
{
	ee_sk_ia *ia = &m->ia[team];
	int fuerza[EE_ALIANZAS_MAX], k;

	if (m->alianzas.fijas)
		return;
	mide_fuerzas(m, fuerza);
	k = ee_alianzas_a_quien_rompe(&m->alianzas, &c->trato, team, fuerza);
	if (k >= 0)
		(void)ee_sk_break(m, team, k);
	if (!(c->propone_cada > 0.0f) || m->time < ia->propone_hora)
		return;
	k = ia->propone_hora > 0.0f ? ee_alianzas_a_quien(&m->alianzas, &c->trato, team, fuerza) : -1;
	ia->propone_hora = m->time + c->propone_cada; /* la primera, pasado ese rato */
	/* y no a quien le dejaria sin enemigos, que el mismo diria que no */
	if (k >= 0 && ee_alianzas_responde(&m->alianzas, &c->trato, team, k, EE_REL_ALIADO, fuerza) !=
		EE_RESP_SIN_RIVAL)
		(void)ee_sk_propose(m, team, k, EE_REL_ALIADO, NULL);
}
