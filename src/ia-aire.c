/* SPDX-License-Identifier: GPL-3.0-only */
/* El aire de los jugadores automaticos: que aviones quieren, a donde van y donde hace falta un
 * antiaereo. Lo llama skirmish-ia.c una vez por segundo.
 *
 * Los bombarderos salen juntos contra un edificio que conozcan, o contra los barcos que se
 * acerquen; los cazas, a por lo que vuele cerca de casa, y los cazabombarderos, a por quien la
 * ataque. El combustible y la vuelta los llevan ellos (skirmish.c). Los aviones atomicos no se
 * usan: tambien danan a los suyos. Los numeros son propios (docs/RIVALES.md). */
#include "ia-interno.h"

#include <math.h>
#include <string.h>

/* Bombarderos que salen a la vez. */
#define ESCUADRILLA 3
/* De cada tantos aviones de ataque, uno es cazabombardero. */
#define UNO_DE_CADA 3
/* Hasta donde de su capital salen los cazas y los cazabombarderos, en celdas. */
#define PATRULLA 60.0f
#define EN_CASA 25.0f
/* Cazas por cada enemigo que vuela. */
#define CAZAS_POR_AVION 2
/* Un bombardero gasta como mucho esta parte del combustible en la ida: el resto es para las
 * pasadas. */
#define IDA 0.7f
/* A que distancia de un blanco cuenta lo que derriba aviones, y lo que lo encarece cada uno. */
#define DEFENSAS 10.0f
#define TEME 0.5f
/* Pasadas en las que se espera que descarguen, a un segundo cada una. */
#define PASADAS 4.0f
/* A menos de esto ya hay un antiaereo que cubre el sitio. */
#define CUBRE 9.0f
/* Familias de dbfamily.dat. */
#define FAMILIA_ATOMICOS 42u

enum { NO_ES = 0, CAZA, CAZABOMBARDERO, BOMBARDERO, EMBARCADO };

/* Que clase de avion es, por a lo que puede atacar. Los atomicos, ninguna. */
static int clase_de_avion(const ee_sk_match *m, uint32_t tipo)
{
	const ee_economy_object *o = ee_economy_get(m->economy, tipo);
	unsigned a;

	if (!o || o->air != EE_AIR_PLANE || o->family == FAMILIA_ATOMICOS)
		return NO_ES;
	if (ee_sk_is_naval_plane(m, tipo))
		return EMBARCADO;
	a = ee_sk_targets(m, tipo);
	if (a & EE_SK_A_AVIONES)
		return a & EE_SK_A_TIERRA ? CAZABOMBARDERO : CAZA;
	return a & EE_SK_A_EDIFICIOS ? BOMBARDERO : NO_ES;
}

/* El avion de esa clase que mas pega y aguanta por lo que cuesta, o 0. */
static uint32_t mejor_avion(const ee_sk_match *m, int team, int clase)
{
	uint32_t ids[EE_SK_ROSTER_MAX], mejor = 0;
	size_t n = ee_sk_roster_air(m, ids, EE_SK_ROSTER_MAX), i;
	float mejor_nota = 0.0f;

	for (i = 0; i < n; i++) {
		float coste[7], gasto = 1.0f, nota;
		ee_sk_stats stats;
		int k;

		if (clase_de_avion(m, ids[i]) != clase || !ee_sk_available(m, team, ids[i]) ||
			!ee_sk_trains(m, EE_SK_AIRPORT_ID, ids[i]) || !ee_sk_can_train(m, team, ids[i]) ||
			!ee_sk_hangar_ok(m, team, ids[i]) || ee_sk_team_cost(m, team, ids[i], coste) != 0)
			continue;
		ee_sk_stats_team(m, team, ids[i], 0, &stats);
		for (k = 0; k < 7; k++)
			gasto += coste[k];
		nota = stats.attack * stats.hp / gasto;
		if (nota > mejor_nota) {
			mejor_nota = nota;
			mejor = ids[i];
		}
	}
	return mejor;
}

/* El edificio suyo que merece un antiaereo y aun no lo tiene: primero la capital. */
static void donde_antiaereo(const ee_sk_match *m, int team, aire_ia *v)
{
	const ee_sk_entity *capital = &m->entities[m->capital[team]];
	uint32_t tipo = ee_sk_current(m, team, EE_SK_AA_ID);
	float mejor = 1.0e30f;
	size_t i, j;

	v->x = capital->x;
	v->y = capital->y;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		float dx = e->x - capital->x, dy = e->y - capital->y, d = dx * dx + dy * dy;

		if (!e->alive || e->team != team || !e->building || e->muro || d >= mejor ||
			(e->type_id != EE_SK_CAPITAL_ID && e->type_id != EE_SK_AIRPORT_ID &&
			e->type_id != EE_SK_TOWN_CENTER_ID && e->type_id != EE_SK_BARRACKS_ID &&
			e->type_id != EE_SK_DOCK_ID && !es_granero(e->type_id)))
			continue;
		for (j = 0; j < m->n_entities; j++) {
			const ee_sk_entity *a = &m->entities[j];
			float ax = a->x - e->x, ay = a->y - e->y;

			if (a->alive && a->team == team && a->building && (a->type_id == tipo ||
				a->type_id == EE_SK_AA_ID) && ax * ax + ay * ay < CUBRE * CUBRE)
				break;
		}
		if (j < m->n_entities)
			continue;
		mejor = d;
		v->x = e->x;
		v->y = e->y;
	}
}

void ia_aire_mira(const ee_sk_match *m, int team, int escala, aire_ia *v)
{
	const ee_caracter *c = ee_caracter_de(m->ia[team].caracter);
	int cazabombarderos = 0, quiere, k;
	size_t i;

	memset(v, 0, sizeof *v);
	if (!c || !m->economy)
		return;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive)
			continue;
		if (e->team != team) {
			if (!es_rival(m, team, e->team))
				continue;
			if (e->aire && e->altura >= 0.5f && ee_sk_can_see(m, team, e))
				v->vuelan++;
			else if ((e->type_id == EE_SK_AIRPORT_ID || ee_sk_is_carrier(e)) && lo_conoce(m, team, e))
				v->amenaza = 1;
			continue;
		}
		if (e->building) {
			v->aeropuertos += e->type_id == EE_SK_AIRPORT_ID && !e->under_construction;
			continue;
		}
		if (!e->aire)
			continue;
		k = clase_de_avion(m, e->type_id);
		v->cazas += k == CAZA;
		v->aviones += k == CAZABOMBARDERO || k == BOMBARDERO;
		v->embarcados += k == EMBARCADO;
		cazabombarderos += k == CAZABOMBARDERO;
	}
	v->amenaza |= v->vuelan > 0;
	/* sin saber nada, uno de cada tres por si acaso */
	v->antiaereos = v->amenaza ? c->antiaereos : c->antiaereos / 3;
	if (v->antiaereos)
		donde_antiaereo(m, team, v);
	if (!v->aeropuertos)
		return;
	for (i = 0; i < m->n_colas; i++)
		for (k = 0; m->colas[i].equipo == team && k < m->colas[i].n; k++) {
			int clase = clase_de_avion(m, m->colas[i].tipo[k]);

			v->cazas += clase == CAZA;
			v->aviones += clase == CAZABOMBARDERO || clase == BOMBARDERO;
			cazabombarderos += clase == CAZABOMBARDERO;
		}
	quiere = v->amenaza ? c->cazas * escala : 0;
	/* primero con que defenderse; luego, de cada tres, dos bombarderos y un cazabombardero */
	if (v->cazas < quiere && (v->vuelan || v->cazas <= v->aviones))
		v->avion = mejor_avion(m, team, CAZA);
	if (!v->avion && v->aviones < c->aviones * escala)
		v->avion = mejor_avion(m, team, (cazabombarderos + 1) * UNO_DE_CADA <= v->aviones + 1 ?
			CAZABOMBARDERO : BOMBARDERO);
	v->urge = v->aviones < ESCUADRILLA || (v->vuelan && v->cazas < quiere);
}

/* 1 si esta en su puesto, lleno y reparado, y sin nada a medias. */
static int listo(const ee_sk_match *m, const ee_sk_entity *e)
{
	ee_sk_stats stats;

	if (e->altura > 0.0f || e->state != EE_SK_IDLE || e->pendiente >= 0 || e->base < 0 ||
		e->hp < e->max_hp)
		return 0;
	ee_sk_stats_team(m, e->team, e->type_id, 0, &stats);
	return e->combustible >= stats.tiempo_vuelo &&
		(!ee_avion_b_normal(e->type_id) || e->bombas >= EE_AVION_B_BOMBAS);
}

static float precio(const ee_sk_match *m, uint32_t tipo)
{
	float coste[7] = { 0 }, suma = 0.0f;
	int k;

	if (ee_sk_object_cost(m, tipo, coste) == 0)
		for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++)
			suma += coste[k];
	return suma > 0.0f ? suma : 500.0f; /* la capital no se compra */
}

/* Lo que derriba aviones cerca de (x, y), de lo que conoce o ve. */
static int defensas(const ee_sk_match *m, int team, float x, float y)
{
	size_t i;
	int n = 0;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		float dx = e->x - x, dy = e->y - y;

		if (!e->alive || e->under_construction || dx * dx + dy * dy > DEFENSAS * DEFENSAS ||
			!es_rival(m, team, e->team) || !(ee_sk_targets(m, e->type_id) & EE_SK_A_AVIONES) ||
			!(e->building ? lo_conoce(m, team, e) : ee_sk_can_see(m, team, e)))
			continue;
		n++;
	}
	return n;
}

/* A que mandar la escuadrilla que sale de (x, y): lo que mas valga de lo que puede echar abajo,
 * descontando lo que haya alrededor para derribarla. */
static int blanco_de_bombas(const ee_sk_match *m, int team, const ee_sk_entity *lider, int cuantos)
{
	const ee_economy_object *a = ee_economy_get(m->economy, lider->type_id);
	const ee_sk_entity *capital = &m->entities[m->capital[team]];
	float mejor_nota = 0.0f, lejos;
	ee_sk_stats stats;
	int mejor = -1;
	size_t i;

	ee_sk_stats_team(m, team, lider->type_id, 0, &stats);
	lejos = stats.speed * stats.tiempo_vuelo * IDA;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *o = &m->entities[i];
		float dx = o->x - lider->x, dy = o->y - lider->y, d = dx * dx + dy * dy, nota;
		int barco = !o->building && ee_sk_is_ship(m, o);

		if (!o->alive || o->muro || (!o->building && !barco) || d > lejos * lejos ||
			!es_rival(m, team, o->team) || !ee_sk_can_hit(m, lider, o) ||
			!(barco ? ee_sk_can_see(m, team, o) : lo_conoce(m, team, o)))
			continue;
		nota = PASADAS * (float)cuantos * stats.attack *
			ee_economy_multiplier(m->economy, a, ee_economy_get(m->economy, o->type_id)) /
			(o->hp > 1.0f ? o->hp : 1.0f);
		nota = (nota < 1.0f ? nota : 1.0f) * precio(m, o->type_id);
		if (ee_sk_targets(m, o->type_id) & EE_SK_A_AVIONES || o->type_id == EE_SK_AIRPORT_ID)
			nota *= 2.0f; /* abre el camino */
		dx = o->x - capital->x;
		dy = o->y - capital->y;
		if (barco && dx * dx + dy * dy < PATRULLA * PATRULLA)
			nota *= 3.0f;
		nota *= 1.0f - 0.5f * sqrtf(d) / lejos;
		if (nota <= mejor_nota) /* contar defensas es lo caro: solo a los que ganarian */
			continue;
		nota /= 1.0f + TEME * (float)defensas(m, team, o->x, o->y);
		if (nota > mejor_nota) {
			mejor_nota = nota;
			mejor = (int)i;
		}
	}
	return mejor;
}

/* Cuantos de los suyos van ya a por ese. */
static int van_a_por(const ee_sk_match *m, int team, int objetivo)
{
	size_t i;
	int n = 0;

	for (i = 0; i < m->n_entities; i++)
		n += m->entities[i].alive && m->entities[i].team == team && m->entities[i].aire == EE_AIR_PLANE &&
			m->entities[i].state == EE_SK_ATTACK && m->entities[i].target == objetivo;
	return n;
}

/* Manda a uno que esta listo a por lo que ronde la ciudad: lo que vuela, si `vuela`, o los
 * soldados que atacan. */
static void intercepta(ee_sk_match *m, int team, int quien, int vuela)
{
	const ee_sk_entity *capital = &m->entities[m->capital[team]], *e = &m->entities[quien];
	const float radio = vuela ? PATRULLA : EN_CASA;
	float mejor_d = radio * radio;
	int mejor = -1;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *o = &m->entities[i];
		float dx = o->x - capital->x, dy = o->y - capital->y, d = dx * dx + dy * dy;
		const ee_economy_object *a;

		if (!o->alive || o->building || d >= mejor_d || (o->aire && o->altura >= 0.5f) != vuela ||
			!es_rival(m, team, o->team) || !ee_sk_can_see(m, team, o) || !ee_sk_can_hit(m, e, o))
			continue;
		a = ee_economy_get(m->economy, o->type_id);
		if (!vuela && (!a || !(a->attack > 0.0f) || o->type_id == EE_SK_CITIZEN_ID))
			continue;
		if (van_a_por(m, team, (int)i) >= CAZAS_POR_AVION)
			continue;
		mejor = (int)i;
		mejor_d = d;
	}
	if (mejor >= 0)
		ee_sk_order_attack(m, team, &quien, 1, mejor);
}

void ia_aire_actua(ee_sk_match *m, int team, const aire_ia *v, int ataca)
{
	const ee_caracter *c = ee_caracter_de(m->ia[team].caracter);
	int salen[8 * ESCUADRILLA], n = 0, bombarderos = 0, quedan = 0, hacen_falta, objetivo;
	int embarcados = 0, primero = -1;
	int lider = -1;
	size_t i;

	if (!c || (!v->cazas && !v->aviones && !v->embarcados))
		return;
	/* los que tiene quien quiere pocos */
	hacen_falta = c->aviones - c->aviones / UNO_DE_CADA;
	if (hacen_falta > ESCUADRILLA)
		hacen_falta = ESCUADRILLA;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		int clase;

		if (!e->alive || e->team != team || e->building || e->aire != EE_AIR_PLANE)
			continue;
		clase = clase_de_avion(m, e->type_id);
		quedan += clase == BOMBARDERO;
		if (clase == NO_ES || !listo(m, e))
			continue;
		if (clase == BOMBARDERO) {
			bombarderos++;
			if (lider < 0)
				lider = (int)i;
		}
		if (clase == EMBARCADO) {
			embarcados++;
			if (primero < 0)
				primero = (int)i;
		}
		if (clase != BOMBARDERO && v->vuelan)
			intercepta(m, team, (int)i, 1);
		if ((clase == CAZABOMBARDERO || clase == EMBARCADO) && e->state == EE_SK_IDLE)
			intercepta(m, team, (int)i, 0);
		/* los cazabombarderos sin nada que hacer acompanan a los otros */
		if (clase != CAZA && e->state == EE_SK_IDLE && n < 8 * ESCUADRILLA)
			salen[n++] = (int)i;
	}
	/* todos juntos: con uno en el taller se le espera */
	if (lider < 0 || bombarderos < hacen_falta ||
		(bombarderos < quedan && bombarderos < 2 * ESCUADRILLA)) {
		/* los del portaaviones tambien salen por su cuenta */
		lider = embarcados >= ESCUADRILLA ? primero : -1;
		bombarderos = embarcados;
	}
	if (!ataca || lider < 0)
		return;
	objetivo = blanco_de_bombas(m, team, &m->entities[lider], bombarderos);
	if (objetivo >= 0)
		ee_sk_order_attack(m, team, salen, (size_t)n, objetivo);
}
