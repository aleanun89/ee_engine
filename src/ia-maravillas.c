/* SPDX-License-Identifier: GPL-3.0-only */
/* Heroes y maravillas del jugador automatico. Los numeros son propios (docs/RIVALES.md). */
#include "skirmish-interno.h"

/* Con cuantos soldados merece la pena un heroe */
#define SOLDADOS_PARA_HEROE 8
/* Cuantos ciudadanos manda a una maravilla, que tarda mucho en levantarse */
#define OBREROS 6
/* Cuantas veces su precio quiere tener si solo es por el poder que da */
#define DE_SOBRA 2.0f
/* Hasta donde de la capital busca sitio, en celdas del juego */
#define RADIO 24
/* Cada cuantos segundos mira si le conviene levantar una */
#define CADA 5u

/* 1 si puede pagar `veces` ese coste sin tocar lo que junta para otra cosa. */
static int le_sobra(const ee_sk_match *m, int team, const float *coste, float veces)
{
	int r;

	for (r = 0; r < 7; r++)
		if (coste[r] > 0.0f && m->stock[team][r] - m->ia[team].reserva[r] < coste[r] * veces)
			return 0;
	return 1;
}

static void encarga_heroes(ee_sk_match *m, int team)
{
	const ee_sk_cola *cola = ee_sk_queue_of(m, m->capital[team]);
	uint32_t ids[EE_SK_ROSTER_MAX];
	size_t n = ee_sk_roster(m, ids, EE_SK_ROSTER_MAX), i;
	float coste[7];

	if (cola && cola->n > 1)
		return;
	for (i = 0; i < n; i++) {
		int clase = ee_sk_hero_kind(m, ids[i]);

		if (clase && ee_sk_available(m, team, ids[i]) &&
			ee_sk_heroes(m, team, clase) < EE_SK_HEROES_TOPE &&
			ee_sk_team_cost(m, team, ids[i], coste) == 0 && le_sobra(m, team, coste, 1.0f)) {
			(void)ee_sk_queue(m, team, ids[i]);
			return; /* de uno en uno: la capital tambien hace ciudadanos */
		}
	}
}

/* 1 si en esta partida le sirve de algo. */
static int le_sirve(const ee_sk_match *m, int poder)
{
	switch (poder) {
	case EE_SK_MARAVILLA_BABILONIA:
		return m->religion != NULL;
	case EE_SK_MARAVILLA_BIBLIOTECA:
		return ee_sk_has_fog(m);
	case EE_SK_MARAVILLA_ESTACION:
		return ee_sk_has_space(m);
	case EE_SK_MARAVILLA_FARO:
		return 0; /* no mira el agua para decidir nada */
	default:
		return 1;
	}
}

/* La que levantaria ahora, o 0. Para ganar vale cualquiera; por su poder, una y que le sirva. */
static uint32_t cual_quiere(const ee_sk_match *m, int team)
{
	uint32_t ids[EE_SK_ROSTER_MAX], otra = 0;
	size_t n = ee_sk_roster_buildings(m, ids, EE_SK_ROSTER_MAX), i;
	int para_ganar = m->maravillas_meta > 0 && ee_sk_wonder_count(m, team, 1) < m->maravillas_meta;
	float coste[7];

	if (!para_ganar && m->maravillas[team])
		return 0;
	for (i = 0; i < n; i++) {
		int poder = ee_sk_wonder_kind(m, ids[i]);

		if (!poder || !ee_sk_available(m, team, ids[i]) ||
			ee_sk_team_cost(m, team, ids[i], coste) != 0 ||
			!le_sobra(m, team, coste, para_ganar ? 1.0f : DE_SOBRA))
			continue;
		if (le_sirve(m, poder) && !ee_sk_wonder(m, team, poder))
			return ids[i];
		if (para_ganar && !otra)
			otra = ids[i];
	}
	return otra;
}

static void levanta(ee_sk_match *m, int team, uint32_t id)
{
	const ee_sk_entity *casa = &m->entities[m->capital[team]];
	float x = casa->x - 3.0f, y = casa->y - 3.0f;
	int quienes[OBREROS], n = 0, primero = ciudadano_para(m, team, x, y);
	size_t i;

	if (primero < 0 || busca_sitio(m, id, 1, RADIO, &m->entities[primero], &x, &y) != 0)
		return;
	quienes[n++] = primero;
	for (i = 0; i < m->n_entities && n < OBREROS; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (e->alive && e->team == team && e->type_id == EE_SK_CITIZEN_ID && (int)i != primero &&
			(e->state == EE_SK_IDLE || (e->state == EE_SK_GATHER && !e->de_vuelta)) &&
			ee_sk_reaches(m, e, m->capital[team]))
			quienes[n++] = (int)i;
	}
	(void)ee_sk_order_build(m, team, quienes, (size_t)n, id, x, y);
}

int ia_con_prisa(const ee_sk_match *m, int team)
{
	int k;

	for (k = 0; m->maravillas_meta && k < m->n_jugadores; k++)
		if (m->maravillas_falta[k] > 0.0f && es_rival(m, team, k))
			return 1;
	return 0;
}

void ia_maravillas(ee_sk_match *m, int team, int soldados, int en_obras, int defensa)
{
	uint32_t id;
	size_t i;

	if (!m->tablas || (unsigned)m->time % CADA)
		return;
	if (soldados >= SOLDADOS_PARA_HEROE)
		encarga_heroes(m, team);
	if (en_obras || soldados < defensa || soldados < SOLDADOS_PARA_HEROE)
		return;
	for (i = 0; i < m->n_entities; i++) /* de una en una */
		if (m->entities[i].alive && m->entities[i].team == team && m->entities[i].building &&
			m->entities[i].under_construction && ee_sk_wonder_kind(m, m->entities[i].type_id))
			return;
	id = cual_quiere(m, team);
	if (id)
		levanta(m, team, id);
}
