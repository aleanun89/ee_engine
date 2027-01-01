/* SPDX-License-Identifier: GPL-3.0-only */
/* El astillero de los jugadores automaticos: submarinos y portaaviones; y los medicos, que
 * acompanan a los soldados. Los puertos, el comercio y los desembarcos estan en ia-mar.c.
 *
 * Solo hay astillero si ya tiene un puerto y en ese mar hay con quien pelear, o hay
 * que cruzarlo. Los submarinos nucleares no se usan. Los numeros son propios (docs/RIVALES.md). */
#include "ia-interno.h"

#include <math.h>
#include <string.h>

/* Hasta donde del puerto busca sitio para el astillero, en celdas del marco del juego. */
#define CERCA_DEL_PUERTO 16
/* Cada cuantos segundos lo busca, que es caro si no lo hay. */
#define BUSCA_SITIO 10u
/* A que distancia sale un submarino a por un barco, y los que salen juntos a buscarlos. */
#define CAZA_BARCOS 60.0f
#define MANADA 2
/* A cuanto se queda del puerto enemigo. */
#define ACECHA 9.0f
/* Vuelve a repararse con menos de esta parte de su vida, y a esta distancia ya esta en casa. */
#define HERIDO 0.4f
#define EN_EL_PUERTO 5.0f
/* Aviones embarcados por portaaviones. */
#define A_BORDO 4
/* Los medicos van a esta distancia por detras de los que atacan. */
#define DETRAS 3.0f
#define EN_CASA 20.0f

/* El que se entrena ahora de los que ataca a barcos bajo el agua, o 0. */
static uint32_t submarino_de_ataque(const ee_sk_match *m, int team)
{
	uint32_t ids[EE_SK_ROSTER_MAX], mejor = 0;
	size_t n = ee_sk_roster_sea(m, ids, EE_SK_ROSTER_MAX), i;
	float mejor_nota = 0.0f;

	for (i = 0; i < n; i++) {
		const ee_economy_object *o = ee_economy_get(m->economy, ids[i]);
		ee_sk_stats stats;

		if (!o || o->family != EE_FAMILIA_SUBMARINO || !(ee_sk_targets(m, ids[i]) & EE_SK_A_BARCOS) ||
			(ee_sk_targets(m, ids[i]) & EE_SK_A_EDIFICIOS) || !ee_sk_available(m, team, ids[i]) ||
			!ee_sk_can_train(m, team, ids[i]))
			continue;
		ee_sk_stats_team(m, team, ids[i], 0, &stats);
		if (stats.attack * stats.hp > mejor_nota) {
			mejor_nota = stats.attack * stats.hp;
			mejor = ids[i];
		}
	}
	return mejor;
}

static uint32_t portaaviones_de(const ee_sk_match *m, int team)
{
	static const uint32_t cuales[] = { EE_SK_CARRIER_2_ID, EE_SK_CARRIER_ID };
	size_t k;

	for (k = 0; k < sizeof cuales / sizeof cuales[0]; k++)
		if (ee_sk_available(m, team, cuales[k]) && ee_sk_can_train(m, team, cuales[k]))
			return cuales[k];
	return 0;
}

/* El que se entrena ahora: con `bombas`, su version B. */
static uint32_t avion_embarcado(const ee_sk_match *m, int team, int bombas)
{
	uint32_t ids[EE_SK_ROSTER_MAX];
	size_t n = ee_sk_roster_air(m, ids, EE_SK_ROSTER_MAX), i;

	for (i = 0; i < n; i++)
		if (ee_sk_is_naval_plane(m, ids[i]) && ee_sk_available(m, team, ids[i]) &&
			(ee_avion_b_normal(ids[i]) != 0) == bombas)
			return ids[i];
	return 0;
}

int ia_es_medico(const ee_sk_match *m, uint32_t tipo)
{
	const ee_economy_object *o = ee_economy_get(m->economy, tipo);
	const ee_sk_rule *r = ee_sk_rule_of(m, tipo);

	return o && r && !r->building && tipo != EE_SK_CITIZEN_ID && o->heal_rate > 0.0f &&
		!(o->attack > 0.0f) && !de_apoyo(m, tipo);
}

/* El medico que se entrena ahora, o 0. */
static uint32_t medico_de(const ee_sk_match *m, int team)
{
	uint32_t ids[EE_SK_ROSTER_MAX];
	size_t n = ee_sk_roster(m, ids, EE_SK_ROSTER_MAX), i;

	for (i = 0; i < n; i++)
		if (ia_es_medico(m, ids[i]) && ee_sk_available(m, team, ids[i]) &&
			ee_sk_can_train(m, team, ids[i]))
			return ids[i];
	return 0;
}

static void cuenta(const ee_sk_match *m, flota_ia *v, uint32_t tipo)
{
	const ee_economy_object *o = ee_economy_get(m->economy, tipo);

	v->submarinos += o && o->family == EE_FAMILIA_SUBMARINO;
	v->portaaviones += tipo == EE_SK_CARRIER_ID || tipo == EE_SK_CARRIER_2_ID;
	v->medicos += ia_es_medico(m, tipo);
}

void ia_flota_mira(const ee_sk_match *m, int team, const marina_ia *mar, int guia, int escala,
		int soldados, flota_ia *v)
{
	const ee_caracter *c = ee_caracter_de(m->ia[team].caracter);
	int astilleros = 0, en_obras = 0, quiere, k;
	size_t i;

	memset(v, 0, sizeof *v);
	v->mar = -1;
	if (!c || !m->economy)
		return;
	if (mar->primero >= 0 && m->caminos)
		v->mar = ee_paths_zone(m->caminos, EE_ANDA_MAR, celda_en(m, m->entities[mar->primero].x,
			m->entities[mar->primero].y));
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive)
			continue;
		if (e->team == team) {
			if (e->building) {
				astilleros += e->type_id == EE_SK_SHIPYARD_ID && !e->under_construction;
				en_obras += e->type_id == EE_SK_SHIPYARD_ID && e->under_construction;
			} else {
				cuenta(m, v, e->type_id);
			}
			continue;
		}
		if (v->mar <= 0 || !es_rival(m, team, e->team) || (!e->building && !ee_sk_is_ship(m, e)) ||
			(e->building && e->type_id != EE_SK_DOCK_ID && e->type_id != EE_SK_SHIPYARD_ID) ||
			!(e->building ? lo_conoce(m, team, e) : ee_sk_can_see(m, team, e)) ||
			ee_paths_zone(m->caminos, EE_ANDA_MAR, celda_en(m, e->x, e->y)) != v->mar)
			continue;
		v->barcos += !e->building;
		v->puertos += e->building;
	}
	for (i = 0; i < m->n_colas; i++)
		for (k = 0; m->colas[i].equipo == team && k < m->colas[i].n; k++) {
			cuenta(m, v, m->colas[i].tipo[k]);
			v->en_cola += ee_sk_trains(m, EE_SK_SHIPYARD_ID, m->colas[i].tipo[k]);
		}
	/* entre islas no hacen falta: no embarcan */
	if (!mar->aislado && v->medicos < c->medicos * escala && soldados >= c->defensa)
		v->medico = medico_de(m, team);
	if (v->mar <= 0 || !(c->submarinos || c->portaaviones) ||
		!(v->barcos || v->puertos || mar->cruza))
		return;
	if (!astilleros) {
		const ee_sk_entity *p = &m->entities[mar->primero];

		if (en_obras || guia < 0 || ((unsigned)m->time + (unsigned)team) % BUSCA_SITIO ||
			!ee_sk_available(m, team, EE_SK_SHIPYARD_ID))
			return;
		v->x = p->x;
		v->y = p->y;
		v->astillero = busca_sitio(m, EE_SK_SHIPYARD_ID, 0, CERCA_DEL_PUERTO, &m->entities[guia],
			&v->x, &v->y) == 0 &&
			ee_paths_zone(m->caminos, EE_ANDA_MAR, celda_en(m, v->x, v->y)) == v->mar &&
			ee_sk_seen(m, team, v->x, v->y) != EE_SIN_EXPLORAR;
		return;
	}
	if (v->en_cola)
		return;
	/* sin barcos a la vista, los justos para acechar */
	quiere = v->barcos ? c->submarinos : c->submarinos < MANADA ? c->submarinos : MANADA;
	if (v->submarinos < quiere * escala)
		v->barco = submarino_de_ataque(m, team);
	v->urge = v->submarinos < MANADA;
	if (!v->barco && v->portaaviones < c->portaaviones) {
		v->barco = portaaviones_de(m, team);
		v->urge = 1;
	}
}

/* El barco enemigo que ve mas cerca de `quien` y al que puede atacar, o -1. */
static int presa(const ee_sk_match *m, int team, int quien, int mar)
{
	const ee_sk_entity *e = &m->entities[quien];
	float mejor_d = CAZA_BARCOS * CAZA_BARCOS;
	int mejor = -1;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *o = &m->entities[i];
		float dx = o->x - e->x, dy = o->y - e->y, d = dx * dx + dy * dy;

		if (!o->alive || o->building || d >= mejor_d || !ee_sk_is_ship(m, o) ||
			!es_rival(m, team, o->team) || !ee_sk_can_see(m, team, o) || !ee_sk_can_hit(m, e, o) ||
			ee_paths_zone(m->caminos, EE_ANDA_MAR, celda_en(m, o->x, o->y)) != mar)
			continue;
		mejor = (int)i;
		mejor_d = d;
	}
	return mejor;
}

/* El puerto enemigo conocido mas cercano de ese mar, o -1. */
static int puerto_enemigo(const ee_sk_match *m, int team, int quien, int mar)
{
	const ee_sk_entity *e = &m->entities[quien];
	float mejor_d = 0.0f;
	int mejor = -1;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *o = &m->entities[i];
		float dx = o->x - e->x, dy = o->y - e->y, d = dx * dx + dy * dy;

		if (!o->alive || (o->type_id != EE_SK_DOCK_ID && o->type_id != EE_SK_SHIPYARD_ID) ||
			(mejor >= 0 && d >= mejor_d) || !es_rival(m, team, o->team) || !lo_conoce(m, team, o) ||
			ee_paths_zone(m->caminos, EE_ANDA_MAR, celda_en(m, o->x, o->y)) != mar)
			continue;
		mejor = (int)i;
		mejor_d = d;
	}
	return mejor;
}

/* Un soldado suyo que ataca, para que lo sigan, o -1. */
static int soldado_que_ataca(const ee_sk_match *m, int team)
{
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (e->alive && e->team == team && !e->building && !e->aire && !ee_sk_is_vessel(m, e) &&
			e->type_id != EE_SK_CITIZEN_ID && !de_apoyo(m, e->type_id) && !ee_sk_aboard(e) &&
			(e->state == EE_SK_ATTACK || (e->state == EE_SK_MOVE && e->modo == EE_SK_MODO_ATACA)))
			return (int)i;
	}
	return -1;
}

/* Con los que atacan, un poco por detras, o de vuelta a casa. Al herido van solos. */
static void manda_medico(ee_sk_match *m, int team, int quien, int guia)
{
	const ee_sk_entity *e = &m->entities[quien], *a = &m->entities[guia >= 0 ? guia : m->capital[team]];
	float dx = a->x - e->x, dy = a->y - e->y, d = sqrtf(dx * dx + dy * dy);
	float sobra = guia >= 0 ? DETRAS : 0.5f * EN_CASA;

	if (d > (guia >= 0 ? 2.0f * DETRAS : EN_CASA) && (guia < 0 || ee_sk_reaches(m, e, guia)))
		ee_sk_order_move(m, team, &quien, 1, a->x - dx / d * sobra, a->y - dy / d * sobra);
}

/* Con la regla extra, arma sus portaaviones: un hueco cada vez y con lo que le sobra. */
static void arma_portaaviones(ee_sk_match *m, int team, int quien)
{
	static const int cuales[EE_SK_HUECOS] = { EE_SK_ARMA_ANTIAEREO, EE_SK_ARMA_TORPEDOS,
		EE_SK_ARMA_CANON, EE_SK_ARMA_ANTIAEREO };
	int k, r;

	for (k = 0; k < EE_SK_HUECOS && m->entities[quien].arma[k]; k++)
		;
	if (k == EE_SK_HUECOS || !ee_sk_can_arm(m, quien))
		return;
	for (r = 0; r < 7; r++)
		if (ee_sk_weapon(cuales[k])->coste[r] > 0.0f && m->stock[team][r] -
			m->ia[team].reserva[r] < 2.0f * ee_sk_weapon(cuales[k])->coste[r])
			return;
	(void)ee_sk_order_weapon(m, team, quien, k, cuales[k]);
}

/* Y mejora su blindaje con lo que le sobra de verdad. */
static void blinda_portaaviones(ee_sk_match *m, int team, uint32_t tipo)
{
	float coste[7];
	int r;

	if (ee_sk_upgrade_state(m, team, tipo, EE_MEJORA_BLINDAJE) != EE_SK_MEJORA_OK ||
		ee_sk_upgrade_cost(m, team, tipo, EE_MEJORA_BLINDAJE, coste) != 0)
		return;
	for (r = 0; r < 7; r++)
		if (coste[r] > 0.0f && m->stock[team][r] - m->ia[team].reserva[r] < 4.0f * coste[r])
			return;
	(void)ee_sk_upgrade(m, team, tipo, EE_MEJORA_BLINDAJE);
}

void ia_flota_actua(ee_sk_match *m, int team, const marina_ia *mar, const flota_ia *v, int ataca)
{
	int listos[8], n = 0, guia = -1, k;
	/* mitad y mitad */
	uint32_t aviones[2] = { v->portaaviones ? avion_embarcado(m, team, 0) : 0,
		v->portaaviones ? avion_embarcado(m, team, 1) : 0 };
	size_t i;

	if (!v->submarinos && !v->portaaviones && !v->medicos)
		return;
	if (v->medicos)
		guia = soldado_que_ataca(m, team);
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		const ee_economy_object *o;
		int quien = (int)i, vuelan = 0, cual;
		float dx, dy;

		if (!e->alive || e->team != team || e->building || ee_sk_aboard(e))
			continue;
		if (ee_sk_is_carrier(e)) {
			const ee_sk_cola *cola = ee_sk_queue_of(m, quien);

			int lleva = ee_sk_planes_aboard(m, quien, &vuelan) + vuelan;
			uint32_t avion = aviones[lleva % 2 && aviones[1] ? 1 : 0];
			float coste[7];

			arma_portaaviones(m, team, quien);
			blinda_portaaviones(m, team, e->type_id);
			if (!avion || cola || lleva >= A_BORDO ||
				ee_sk_team_cost(m, team, avion, coste) != 0)
				continue;
			for (k = 0; k < 7 && (coste[k] <= 0.0f || m->stock[team][k] - m->ia[team].reserva[k] >=
				coste[k]); k++)
				;
			if (k == 7)
				(void)ee_sk_queue_at(m, team, quien, avion);
			continue;
		}
		if (v->medicos && e->state == EE_SK_IDLE && ia_es_medico(m, e->type_id)) {
			manda_medico(m, team, quien, guia);
			continue;
		}
		o = ee_economy_get(m->economy, e->type_id);
		if (!o || o->family != EE_FAMILIA_SUBMARINO || v->mar <= 0)
			continue;
		dx = m->entities[mar->primero].x - e->x;
		dy = m->entities[mar->primero].y - e->y;
		if (e->hp < HERIDO * e->max_hp) {
			if (dx * dx + dy * dy > EN_EL_PUERTO * EN_EL_PUERTO && e->state != EE_SK_MOVE)
				ee_sk_order_move(m, team, &quien, 1, m->entities[mar->primero].x,
					m->entities[mar->primero].y);
			continue;
		}
		if (e->state != EE_SK_IDLE)
			continue;
		cual = v->barcos ? presa(m, team, quien, v->mar) : -1;
		if (cual >= 0)
			ee_sk_order_attack(m, team, &quien, 1, cual);
		else if (n < 8)
			listos[n++] = quien;
	}
	/* sin nada a la vista, a acechar donde salen los suyos */
	if (!ataca || n < MANADA || !v->puertos)
		return;
	k = puerto_enemigo(m, team, listos[0], v->mar);
	if (k >= 0) {
		const ee_sk_entity *p = &m->entities[k], *e = &m->entities[listos[0]];
		float dx = p->x - e->x, dy = p->y - e->y, d = sqrtf(dx * dx + dy * dy);

		if (d > 1.5f * ACECHA)
			ee_sk_order_attack_move(m, team, listos, (size_t)n, p->x - dx / d * ACECHA,
				p->y - dy / d * ACECHA);
	}
}
