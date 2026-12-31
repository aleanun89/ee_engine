/* SPDX-License-Identifier: GPL-3.0-only */
/* Los religiosos de los jugadores automaticos: a quien siguen y que calamidad lanza cada
 * profeta. Las reglas estan en src/calamidades.c y las ordenes, en skirmish-religion.c.
 *
 * Una calamidad dana a todos, tambien al que la lanza. Para cada blanco que conoce se echa la
 * cuenta de lo que se perderia ahi, en recursos, con cada una de las seis; se descarta si hay
 * algo suyo, de un aliado o de alguien en paz a su alcance, y se queda con la que mas quita
 * por punto de poder. Los numeros son propios (docs/RIVALES.md). */
#include "ia-interno.h"

#include <math.h>
#include <string.h>

/* Hasta cuando siguen a una oleada, en segundos; cuanto se separan de los soldados; y lo lejos
 * de casa que se quedan a esperar, en celdas. */
#define SIGUEN 120.0f
#define DETRAS 4.0f
#define EN_CASA 20.0f
/* Blancos que mira cada profeta, de edificios y de lo que se mueve. */
#define MIRA 8
/* Lo que tiene que quitar por punto de poder para gastarlo. */
#define COMPENSA 0.2f
/* Cuanto mejor tiene que ser la que aun no puede pagar para esperar a tener poder. */
#define ESPERA 1.5f
/* A esta distancia, una calamidad vale la mitad. */
#define PEREZA 40.0f
/* Lo que vale algo que no se compra, como la capital. */
#define SIN_PRECIO 500.0f
/* Lo que busca un huracan suyo a su alrededor, en celdas. */
#define RONDA 20.0f

/* `alcanza`, a donde llega el dano, y `aparta`, a cuanto tiene que estar lo suyo, en celdas del
 * juego; `quita`, lo que pierde de media cada uno en el centro y sin huir. Salen de las reglas
 * de src/calamidades.c. */
static const struct {
	float alcanza, aparta, quita;
	int a_casas, a_gente; /* sobre que se lanza */
} usos[EE_CAL_DE_PROFETA] = {
	[EE_CAL_TERREMOTO] = { 6.0f, 9.0f, 800.0f, 1, 0 },
	[EE_CAL_HURACAN] = { 5.0f, 9.0f, 1500.0f, 0, 1 },
	[EE_CAL_PESTE] = { 2.0f, 8.0f, 300.0f, 0, 1 },
	[EE_CAL_MALARIA] = { 3.0f, 5.0f, 0.0f, 0, 1 },
	[EE_CAL_VOLCAN] = { 9.0f, 13.0f, 130.0f, 1, 1 },
	[EE_CAL_FUEGO] = { 4.3f, 9.0f, 1000.0f, 1, 1 }
};
/* La malaria deja a cada uno en un cuarto de su vida, pero no mata: vale menos, salvo si hay
 * soldados suyos cerca que lo aprovechen. */
#define MALARIA 0.2f
#define MALARIA_CON_AYUDA 0.5f
/* La peste y el fuego se contagian, pero no a todos. */
#define CONTAGIO 0.4f

/* Lo que ve de una vez para todos sus profetas. */
typedef struct {
	const ee_cal_blanco *b;
	const ee_zonas *z;
} lo_que_hay;

/* Un soldado suyo que este atacando lejos de casa, o -1. */
static int soldado_en_marcha(const ee_sk_match *m, int team)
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

static float precio(const ee_sk_match *m, uint32_t tipo)
{
	float coste[7] = { 0 }, suma = 0.0f;
	int k;

	if (ee_sk_object_cost(m, tipo, coste) == 0)
		for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++)
			suma += coste[k];
	return suma > 0.0f ? suma : SIN_PRECIO;
}

/* Lo que perderian sus enemigos, en recursos, o 0 si no se puede sin danar a quien no debe.
 * `quien` es el profeta, que se aparta, y `blanco`, al que se apunta, o -1. */
static float lo_que_quita(const ee_sk_match *m, int team, int quien, int tipo, int blanco, float x,
		float y, const lo_que_hay *v)
{
	const float alcanza = usos[tipo].alcanza * EE_SK_CELDA_JUEGO;
	const float aparta = usos[tipo].aparta * EE_SK_CELDA_JUEGO;
	const ee_calamidades *c = &m->religion->cal;
	float suma = 0.0f;
	int k, ayuda = 0;
	size_t i;

	/* no dos en el mismo sitio */
	for (k = 0; k < c->n_activas; k++) {
		float dx = c->activa[k].x - x, dy = c->activa[k].y - y;

		if (c->activa[k].tipo == tipo && dx * dx + dy * dy < alcanza * alcanza)
			return 0.0f;
	}
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *o = &m->entities[i];
		const ee_cal_blanco *b = &v->b[i];
		float dx = o->x - x, dy = o->y - y, d = dx * dx + dy * dy, parte;

		if (d > aparta * aparta || !b->presente || (int)i == quien)
			continue;
		if (!es_rival(m, team, o->team)) {
			if ((b->afecta >> tipo & 1u) && (o->team == team || !ee_sk_enemigos(m, team, o->team)))
				return 0.0f;
			continue;
		}
		if (d > alcanza * alcanza || !(b->afecta >> tipo & 1u) ||
			!(o->building ? lo_conoce(m, team, o) : ee_sk_can_see(m, team, o)) ||
			ee_zonas_calamidad(v->z, b->x, b->y, b->bandos) >= 0 ||
			(ee_calamidades_males(c, (int)i) >> tipo & 1u))
			continue;
		if (tipo == EE_CAL_MALARIA) {
			parte = MALARIA;
		} else {
			parte = usos[tipo].quita / (o->max_hp > 1.0f ? o->max_hp : 1.0f);
			if (parte > 1.0f || usos[tipo].quita >= o->hp)
				parte = 1.0f;
			if (tipo == EE_CAL_VOLCAN && parte > 0.4f)
				parte = 0.4f; /* lo que hay de que le de alguna bola */
			if (tipo == EE_CAL_TERREMOTO)
				parte *= 1.0f - 0.75f * d / (alcanza * alcanza);
			if ((tipo == EE_CAL_PESTE || tipo == EE_CAL_FUEGO) && (int)i != blanco)
				parte *= CONTAGIO;
		}
		if (o->muro)
			parte *= 0.25f;
		suma += parte * precio(m, o->type_id);
	}
	if (tipo != EE_CAL_MALARIA || !(suma > 0.0f))
		return suma;
	for (i = 0; i < m->n_entities && !ayuda; i++) {
		const ee_sk_entity *e = &m->entities[i];
		float dx = e->x - x, dy = e->y - y;

		ayuda = e->alive && e->team == team && !e->building && e->state == EE_SK_ATTACK &&
			dx * dx + dy * dy < EN_CASA * EN_CASA;
	}
	return ayuda ? suma * (MALARIA_CON_AYUDA / MALARIA) : suma;
}

/* 1 si hay tierra a la que llegue desde la que alcanzar a algo que esta en el agua. */
static int alcanza_desde_tierra(const ee_sk_match *m, const ee_sk_entity *e, float x, float y)
{
	static const float dir[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 0.7f, 0.7f },
		{ -0.7f, 0.7f }, { 0.7f, -0.7f }, { -0.7f, -0.7f } };
	int clase = clase_de(m, e), zona, k;
	ee_sk_stats stats;

	if (!m->caminos)
		return 1;
	ee_sk_stats_team(m, e->team, e->type_id, 0, &stats);
	zona = ee_paths_zone(m->caminos, clase, celda_en(m, e->x, e->y));
	for (k = 0; k < 8; k++) {
		int celda = celda_en(m, x + 0.8f * stats.range * dir[k][0], y + 0.8f * stats.range * dir[k][1]);

		if (celda >= 0 && zona && ee_paths_zone(m->caminos, clase, celda) == zona)
			return 1;
	}
	return 0;
}

/* Apunta `i` entre los MIRA mas cercanos. */
static void apunta(int *lista, float *lejos, int *n, int i, float d)
{
	int j;

	if (*n == MIRA && d >= lejos[MIRA - 1])
		return;
	if (*n < MIRA)
		++*n;
	for (j = *n - 1; j > 0 && d < lejos[j - 1]; j--) {
		lista[j] = lista[j - 1];
		lejos[j] = lejos[j - 1];
	}
	lista[j] = i;
	lejos[j] = d;
}

/* Lanza la que mas quite, si alguna compensa. */
static void lanza(ee_sk_match *m, int team, int profeta, int atacan, const lo_que_hay *v)
{
	const ee_sk_entity *e = &m->entities[profeta];
	unsigned sabe = ee_sk_casts(m, e->type_id);
	int casas[MIRA], gente[MIRA], n_casas = 0, n_gente = 0, k, tipo;
	int mejor_tipo = -1, mejor = -1;
	float d_casas[MIRA], d_gente[MIRA], mejor_nota = 0.0f, mejor_de_todas = 0.0f;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *o = &m->entities[i];
		float dx = o->x - e->x, dy = o->y - e->y, d;

		if (!o->alive || o->muro || !v->b[i].presente || !es_rival(m, team, o->team))
			continue;
		d = sqrtf(dx * dx + dy * dy);
		if (o->building ? (!atacan && d > 2.0f * EN_CASA) || !lo_conoce(m, team, o) :
			d > EN_CASA || !ee_sk_can_see(m, team, o))
			continue;
		if (o->building)
			apunta(casas, d_casas, &n_casas, (int)i, d);
		else
			apunta(gente, d_gente, &n_gente, (int)i, d);
	}
	for (k = 0; k < n_casas + n_gente; k++) {
		int cual = k < n_casas ? casas[k] : gente[k - n_casas];
		const ee_sk_entity *o = &m->entities[cual];
		float d = k < n_casas ? d_casas[k] : d_gente[k - n_casas];
		int llega = ee_sk_is_ship(m, o) || o->type_id == EE_SK_DOCK_ID || o->type_id == EE_SK_SHIPYARD_ID ?
			alcanza_desde_tierra(m, e, o->x, o->y) : ee_sk_reaches(m, e, cual);

		for (tipo = 0; tipo < EE_CAL_DE_PROFETA && llega; tipo++) {
			int a_alguien = ee_sk_calamity_aims(m, tipo) == EE_CAL_APUNTA_BLANCO, estado;
			float nota;

			if (!(sabe >> tipo & 1u) || !(o->building ? usos[tipo].a_casas : usos[tipo].a_gente) ||
				!(v->b[cual].afecta >> tipo & 1u))
				continue;
			estado = estado_calamidad(m, e, tipo, a_alguien ? cual : -1, o->x, o->y, v->z, v->b);
			if (estado != EE_LANZA_OK && estado != EE_LANZA_LEJOS && estado != EE_LANZA_SIN_PODER)
				continue;
			nota = lo_que_quita(m, team, profeta, tipo, a_alguien ? cual : -1, o->x, o->y, v) /
				ee_calamidades_coste(&m->religion->cal, tipo);
			if (nota < COMPENSA)
				continue;
			nota *= PEREZA / (PEREZA + d);
			if (nota > mejor_de_todas)
				mejor_de_todas = nota;
			if (estado != EE_LANZA_SIN_PODER && nota > mejor_nota) {
				mejor_nota = nota;
				mejor_tipo = tipo;
				mejor = cual;
			}
		}
	}
	if (mejor < 0 || mejor_de_todas > ESPERA * mejor_nota)
		return;
	(void)ee_sk_order_calamity(m, team, &profeta, 1, mejor_tipo,
		ee_sk_calamity_aims(m, mejor_tipo) == EE_CAL_APUNTA_BLANCO ? mejor : -1,
		m->entities[mejor].x, m->entities[mejor].y);
}

/* Se aparta de un volcan que le este cayendo encima. 1 si se ocupa de eso. */
static int huye(ee_sk_match *m, int team, int quien)
{
	const ee_calamidades *c = &m->religion->cal;
	const float lejos = (usos[EE_CAL_VOLCAN].alcanza + 2.0f) * EE_SK_CELDA_JUEGO;
	const ee_sk_entity *e = &m->entities[quien];
	int k;

	for (k = 0; k < c->n_activas; k++) {
		float dx = e->x - c->activa[k].x, dy = e->y - c->activa[k].y, d = sqrtf(dx * dx + dy * dy);

		if (c->activa[k].tipo != EE_CAL_VOLCAN || d > lejos)
			continue;
		if (d < 0.1f) {
			dx = d = 1.0f;
			dy = 0.0f;
		}
		if (e->state == EE_SK_IDLE)
			ee_sk_order_move(m, team, &quien, 1, c->activa[k].x + dx / d * lejos * 1.2f,
				c->activa[k].y + dy / d * lejos * 1.2f);
		return 1;
	}
	return 0;
}

/* Lleva sus huracanes a los barcos enemigos que ve, y lejos de los que no lo son. */
static void lleva_huracanes(ee_sk_match *m, int team)
{
	const ee_calamidades *c = &m->religion->cal;
	int k;

	for (k = 0; k < c->n_activas; k++) {
		const ee_calamidad *a = &c->activa[k];
		const float aparta = usos[EE_CAL_HURACAN].aparta * EE_SK_CELDA_JUEGO;
		float cerca = RONDA * RONDA, cerca_suyo = aparta * aparta;
		int presa = -1, suyo = -1;
		size_t i;

		if (a->tipo != EE_CAL_HURACAN || a->equipo != team)
			continue;
		for (i = 0; i < m->n_entities; i++) {
			const ee_sk_entity *o = &m->entities[i];
			float dx = o->x - a->x, dy = o->y - a->y, d = dx * dx + dy * dy;

			if (!o->alive || !ee_sk_is_ship(m, o))
				continue;
			if (es_rival(m, team, o->team)) {
				if (d < cerca && ee_sk_can_see(m, team, o)) {
					cerca = d;
					presa = (int)i;
				}
			} else if (d < cerca_suyo) {
				cerca_suyo = d;
				suyo = (int)i;
			}
		}
		if (suyo >= 0)
			(void)ee_sk_move_calamity(m, team, a->numero, 2.0f * a->x - m->entities[suyo].x,
				2.0f * a->y - m->entities[suyo].y);
		else if (presa >= 0)
			(void)ee_sk_move_calamity(m, team, a->numero, m->entities[presa].x, m->entities[presa].y);
	}
}

void ia_predica(ee_sk_match *m, int team)
{
	const ee_sk_entity *casa = &m->entities[m->capital[team]];
	lo_que_hay v = { NULL, NULL };
	int guia, atacan;
	size_t i;

	if (!m->religion)
		return;
	lleva_huracanes(m, team);
	guia = soldado_en_marcha(m, team);
	atacan = guia >= 0 && m->ia[team].ataque_epoca &&
		m->time - m->ia[team].ataque_hora < SIGUEN;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		int quien = (int)i;
		float dx, dy, d;

		if (!e->alive || e->team != team || !de_apoyo(m, e->type_id) || ee_sk_aboard(e) ||
			(e->state != EE_SK_IDLE && (e->state != EE_SK_MOVE || e->modo != EE_SK_MODO_ATACA)))
			continue;
		if (m->religion->cal.n_activas && huye(m, team, quien))
			continue;
		if (ee_sk_is_prophet(m, e->type_id) && ((unsigned)m->time + (unsigned)i) % 2u == 0 &&
			e->poder >= ee_calamidades_coste(&m->religion->cal, EE_CAL_TERREMOTO)) {
			if (!v.b) {
				v.b = mira_blancos(m);
				v.z = zonas_que_conoce(m, team);
			}
			lanza(m, team, quien, atacan, &v);
			if (e->state == EE_SK_CALAMITY)
				continue;
		}
		if (atacan && (ee_sk_casts(m, e->type_id) >> EE_CAL_DE_PROFETA ||
			(ee_sk_is_priest(m, e->type_id) && e->poder >= ee_conversion_normal.coste))) {
			const ee_sk_entity *g = &m->entities[guia];

			dx = g->x - e->x;
			dy = g->y - e->y;
			d = sqrtf(dx * dx + dy * dy);
			if (d > 2.0f * DETRAS && ee_sk_reaches(m, e, guia))
				ee_sk_order_attack_move(m, team, &quien, 1, g->x - dx / d * DETRAS,
					g->y - dy / d * DETRAS);
			continue;
		}
		/* sin poder, o sin nadie a quien seguir, a casa */
		dx = casa->x - e->x;
		dy = casa->y - e->y;
		d = sqrtf(dx * dx + dy * dy);
		if (d > EN_CASA)
			ee_sk_order_move(m, team, &quien, 1, casa->x - dx / d * 0.5f * EN_CASA,
				casa->y - dy / d * 0.5f * EN_CASA);
	}
}
