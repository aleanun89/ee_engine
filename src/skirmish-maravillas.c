/* SPDX-License-Identifier: GPL-3.0-only */
/* Heroes y maravillas: cuantos hay, que poder da cada una y la victoria por tenerlas en pie. Lo
 * que hace cada maravilla lo dice el manual; los numeros que no salen de los datos son propios
 * (docs/REGLAS-DEL-JUEGO.md). */
#include "skirmish-interno.h"

/* Babilonia: a cuantos mas convierte y a que distancia del primero, en celdas del juego. */
#define TAMBIEN 4
#define TAMBIEN_CERCA 4.0f
/* Lo que como mucho pierde alguien por los Coliseos de los demas. */
#define QUEDA_AL_MENOS 0.5f

/* La vida, el coste y el tiempo de obra salen de los datos. */
static const ee_sk_rule maravillas[] = {
	{ .object_id = 58, .hp = 3500.0f, .building = 1, .label = "Coliseo", .build_time = 900.0f,
	  .maravilla = EE_SK_MARAVILLA_COLISEO },
	{ .object_id = 266, .hp = 3500.0f, .building = 1, .label = "Puertas de Ishtar",
	  .build_time = 900.0f, .maravilla = EE_SK_MARAVILLA_ISHTAR },
	{ .object_id = 59, .hp = 3500.0f, .building = 1, .label = "Faro de Alejandria",
	  .build_time = 900.0f, .maravilla = EE_SK_MARAVILLA_FARO },
	{ .object_id = 275, .hp = 3500.0f, .building = 1, .label = "Torre de Babilonia",
	  .build_time = 900.0f, .maravilla = EE_SK_MARAVILLA_BABILONIA },
	{ .object_id = 658, .hp = 3500.0f, .building = 1, .label = "Biblioteca de Alejandria",
	  .build_time = 900.0f, .maravilla = EE_SK_MARAVILLA_BIBLIOTECA },
	{ .object_id = EE_SK_ZEUS_ID, .hp = 3500.0f, .building = 1, .label = "Templo de Zeus",
	  .build_time = 900.0f, .maravilla = EE_SK_MARAVILLA_ZEUS },
	{ .object_id = 799, .hp = 3500.0f, .building = 1, .label = "Estacion orbital",
	  .build_time = 900.0f, .maravilla = EE_SK_MARAVILLA_ESTACION }
};

const ee_sk_rule *reglas_maravillas(size_t *n)
{
	*n = sizeof maravillas / sizeof maravillas[0];
	return maravillas;
}

int ee_sk_hero_kind(const ee_sk_match *m, uint32_t type_id)
{
	const ee_sk_rule *r = ee_sk_rule_of(m, type_id);

	return r ? r->heroe : 0;
}

int ee_sk_heroes(const ee_sk_match *m, int team, int clase)
{
	size_t i;
	int n = 0, k;

	for (i = 0; m && i < m->n_entities; i++)
		n += m->entities[i].alive && m->entities[i].team == team && !m->entities[i].building &&
			ee_sk_hero_kind(m, m->entities[i].type_id) == clase;
	for (i = 0; m && i < m->n_colas; i++)
		for (k = 0; m->colas[i].equipo == team && k < m->colas[i].n; k++)
			n += ee_sk_hero_kind(m, m->colas[i].tipo[k]) == clase;
	return n;
}

int ee_sk_wonder_kind(const ee_sk_match *m, uint32_t type_id)
{
	const ee_sk_rule *r = ee_sk_rule_of(m, type_id);

	return r ? r->maravilla : 0;
}

int ee_sk_wonder(const ee_sk_match *m, int team, int poder)
{
	return m && team >= 0 && team < EE_SK_TEAMS && (m->maravillas[team] >> poder & 1u);
}

static int en_pie(const ee_sk_match *m, const ee_sk_entity *e)
{
	return e->alive && e->building && !e->under_construction ? ee_sk_wonder_kind(m, e->type_id) : 0;
}

int ee_sk_wonder_count(const ee_sk_match *m, int team, int bando)
{
	size_t i;
	int n = 0;

	for (i = 0; m && i < m->n_entities; i++)
		n += en_pie(m, &m->entities[i]) != 0 && (m->entities[i].team == team ||
			(bando && ee_sk_aliados(m, team, m->entities[i].team)));
	return n;
}

int maravilla_poblacion(const ee_sk_match *m, int team, int tope)
{
	int base = m && team >= 0 && team < m->n_jugadores ? m->unit_limit / m->n_jugadores : 0;
	int parte = (int)((float)base * EE_SK_COLISEO_PARTE), suyo = tope, k;

	if (!base)
		return tope;
	for (k = 0; k < m->n_jugadores; k++) {
		if (!ee_sk_enemigos(m, team, k) || ee_sk_eliminado(m, k))
			continue;
		if (ee_sk_wonder(m, team, EE_SK_MARAVILLA_COLISEO))
			suyo += parte;
		if (ee_sk_wonder(m, k, EE_SK_MARAVILLA_COLISEO))
			suyo -= parte;
	}
	k = (int)((float)tope * QUEDA_AL_MENOS);
	return suyo > k ? suyo : k;
}

void maravilla_convierte(ee_sk_match *m, const ee_sk_entity *e, float x, float y,
		int (*puede)(const ee_sk_match *m, const ee_sk_entity *e, int victima))
{
	float radio = TAMBIEN_CERCA * EE_SK_CELDA_JUEGO;
	int team = e->team, van;

	if (!ee_sk_wonder(m, team, EE_SK_MARAVILLA_BABILONIA))
		return;
	for (van = 0; van < TAMBIEN; van++) {
		int mejor = -1, k;
		float mejor_d = 0.0f;

		for (k = 0; k < m->n_jugadores; k++) {
			int *lista;
			size_t i, n;

			if (!es_rival(m, team, k))
				continue;
			n = los_de_alrededor(m, k, x, y, radio, &lista);
			for (i = 0; i < n; i++) {
				const ee_sk_entity *o = &m->entities[lista[i]];
				float dx = o->x - x, dy = o->y - y, d = dx * dx + dy * dy;

				if ((mejor < 0 || d < mejor_d) && puede(m, e, lista[i])) {
					mejor = lista[i];
					mejor_d = d;
				}
			}
		}
		if (mejor < 0)
			return;
		cambia_de_dueno(m, mejor, team);
	}
}

int ee_sk_wonder_minutes(const ee_sk_match *m)
{
	return m->maravillas_minutos > 0 ? m->maravillas_minutos : EE_SK_MARAVILLAS_MINUTOS;
}

int maravilla_a_punto(const ee_sk_match *m, int team, const ee_sk_entity *o)
{
	return m->maravillas_meta && m->maravillas_falta[o->team] > 0.0f &&
		es_rival(m, team, o->team) && en_pie(m, o);
}

/* Cuenta atras de cada bando. Los aliados las comparten, y si el bando cambia, vuelve a empezar. */
static void mira_la_victoria(ee_sk_match *m, const int *hay, float dt)
{
	int team, k;

	for (team = 0; team < m->n_jugadores; team++) {
		unsigned bando = 0, caidos = 0;
		int cuantas = 0;

		for (k = 0; k < m->n_jugadores && !ee_sk_eliminado(m, team); k++) {
			if (k != team && (!ee_sk_aliados(m, team, k) || ee_sk_eliminado(m, k)))
				continue;
			bando |= 1u << k;
			cuantas += hay[k];
		}
		if (!bando || cuantas < m->maravillas_meta) {
			m->maravillas_falta[team] = 0.0f;
			m->maravillas_bando[team] = 0;
			continue;
		}
		if (!(m->maravillas_falta[team] > 0.0f) || m->maravillas_bando[team] != bando) {
			m->maravillas_falta[team] = 60.0f * (float)ee_sk_wonder_minutes(m);
			m->maravillas_bando[team] = bando;
			continue;
		}
		m->maravillas_falta[team] -= dt;
		if (m->maravillas_falta[team] > 0.0f)
			continue;
		m->maravillas_falta[team] = 0.0f;
		m->maravillas_gana = team + 1;
		for (k = 0; k < m->n_jugadores; k++)
			if (!(bando >> k & 1u) && m->alianzas.estado[k] == EE_JUG_EN_JUEGO)
				caidos |= 1u << k;
		ee_alianzas_elimina(&m->alianzas, caidos);
		return;
	}
}

void maravillas_paso(ee_sk_match *m, float dt)
{
	unsigned ahora[EE_SK_TEAMS] = { 0 }, antes;
	int hay[EE_SK_TEAMS] = { 0 }, k;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		int poder = e->alive && e->building ? en_pie(m, e) : 0;

		if (poder) {
			ahora[e->team] |= 1u << poder;
			hay[e->team]++;
		}
	}
	for (k = 0; k < m->n_jugadores; k++) {
		antes = m->maravillas[k];
		m->maravillas[k] = ahora[k];
		if ((antes ^ ahora[k]) >> EE_SK_MARAVILLA_ISHTAR & 1u)
			pone_al_dia_la_vida(m, k);
	}
	if (m->maravillas_meta > 0 && !m->result)
		mira_la_victoria(m, hay, dt);
}
