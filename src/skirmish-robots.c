/* SPDX-License-Identifier: GPL-3.0-only */
/* Las habilidades de los robots en la partida: escudo, pulso ionico, salto en el tiempo,
 * teletransporte y resonador, el camuflaje del Poseidon y el estallido de la Furia. La tormenta
 * de antimateria y el nanovirus duran y los lleva src/calamidades.c. Que esta medido y que es
 * propio, en docs/ROBOTS.md. */
#include "skirmish-interno.h"

#include <math.h>
#include <string.h>

#include "ee/ee.h"

/* [d] lo que para un escudo (+180) y lo que hace el resonador (+180 a +188) */
#define ESCUDO_PUNTOS 2000.0f
#define RESONADOR_VECES 7.0f
#define RESONADOR_MIN 1.0f
#define RESONADOR_MAX 700.0f
/* [p] y no mas de esta parte de la vida entera: de un golpe mataba a todos los tanques */
#define RESONADOR_VIDA 0.5f
/* [d] la parte de la vida con la que llega el que se teletransporta (+100) */
#define TELETRANSPORTE_VIDA 0.5f
/* Desde aqui, propio. Segundos que no se puede volver a mandar a otra epoca a quien vuelve */
#define SALTO_DESCANSO 45.0f
/* Celdas a las que se busca sitio al llegar */
#define BUSCA_SITIO 12
/* Cada cuantos pasos se mira quien tiene cerca un Poseidon y cuanto le dura, en segundos */
#define CADA_CAMUFLAJE 5u
/* Del rival: hasta donde mira cada robot, en celdas; cuantos juntos merecen un pulso o el
 * resonador; y con que parte de la vida se escuda a alguien */
#define IA_MIRA 14.0f
#define IA_GRUPO 3
#define IA_HERIDO 0.7f

static float segundos(const ee_sk_match *m, int tipo)
{
	return ee_calamidades_dura(&m->religion->cal, tipo);
}

static int de_los_suyos(const ee_sk_match *m, int team, int otro)
{
	return team == otro || ee_sk_aliados(m, team, otro);
}

static float al_cuadrado(const ee_sk_entity *a, float x, float y)
{
	float dx = a->x - x, dy = a->y - y;

	return dx * dx + dy * dy;
}

/* ------------------------------------------------------------- habilidades */

int robot_estado(const ee_sk_match *m, const ee_sk_entity *e, int tipo, int blanco, float x,
		float y, int estado)
{
	const ee_sk_entity *o = blanco >= 0 ? &m->entities[blanco] : NULL;

	if (tipo < EE_CAL_DE_PROFETA || (estado != EE_LANZA_OK && estado != EE_LANZA_LEJOS &&
		estado != EE_LANZA_SIN_PODER))
		return estado;
	switch (tipo) {
	case EE_CAL_ESCUDO:
		return o && de_los_suyos(m, e->team, o->team) ? estado : EE_LANZA_BLANCO;
	case EE_CAL_SALTO:
		/* ni quien acaba de volver, ni quien lleva a otros dentro, ni un avion en su pista */
		return !o || o->sin_salto > 0.0f || o->dentro > 0 || ee_sk_is_factory_ship(o) || ee_sk_on_deck(m, o) ||
			(o->aire && o->altura <= 0.0f) ? EE_LANZA_BLANCO : estado;
	case EE_CAL_TELETRANSPORTE:
		if (ee_sk_seen(m, e->team, x, y) == EE_SIN_EXPLORAR || (m->caminos &&
			!ee_paths_zone(m->caminos, clase_de(m, e), celda_en(m, x, y))))
			return EE_LANZA_SUELO;
		return estado;
	default:
		return estado;
	}
}

/* Lleva a `e` al sitio libre mas cercano a (x, y), y se queda ahi. */
static void aparece(const ee_sk_match *m, ee_sk_entity *e, float x, float y)
{
	int clase = clase_de(m, e);
	float a, b;

	if (m->caminos && clase >= 0 && !ee_paths_zone(m->caminos, clase, celda_en(m, x, y)) &&
		la_mas_cercana(m, clase, 0, BUSCA_SITIO, x, y, &a, &b)) {
		x = a;
		y = b;
	}
	e->x = e->goal_x = e->ancla_x = x;
	e->y = e->goal_y = e->ancla_y = y;
}

/* A todos los enemigos de `team` a `radio` de (x, y) a los que esa habilidad les hace algo. */
static void en_el_area(ee_sk_match *m, int team, int tipo, float x, float y)
{
	float radio = ee_calamidades_radio(&m->religion->cal, tipo);
	const ee_cal_blanco *b = mira_blancos(m);
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		ee_sk_entity *o = &m->entities[i];

		if (!b[i].presente || !o->alive || !(b[i].afecta & (1u << tipo)) ||
			!ee_sk_enemigos(m, team, o->team) || al_cuadrado(o, x, y) > radio * radio)
			continue;
		if (tipo != EE_CAL_RESONADOR) {
			o->pulso = segundos(m, tipo);
		} else {
			ee_sk_stats stats;

			ee_sk_stats_team(m, o->team, o->type_id, 0, &stats);
			dana_sin_moral(m, (int)i, fminf(fmaxf(RESONADOR_VECES * stats.golpe, RESONADOR_MIN),
				fminf(RESONADOR_MAX, RESONADOR_VIDA * o->max_hp)));
		}
	}
}

void robot_aplica(ee_sk_match *m, ee_sk_entity *e, int tipo, int blanco, float x, float y)
{
	ee_sk_entity *o = blanco >= 0 ? &m->entities[blanco] : NULL;

	switch (tipo) {
	case EE_CAL_ESCUDO:
		o->escudo = segundos(m, tipo);
		o->escudo_resto = ESCUDO_PUNTOS;
		break;
	case EE_CAL_SALTO:
		o->ausente = segundos(m, tipo);
		o->sin_salto = o->ausente + SALTO_DESCANSO;
		o->state = EE_SK_IDLE;
		o->modo = EE_SK_MODO_DERECHO;
		o->target = o->source = o->build_site = o->pendiente = -1;
		o->selected = o->moving = 0;
		break;
	case EE_CAL_TELETRANSPORTE:
		aparece(m, e, x, y);
		e->hp *= TELETRANSPORTE_VIDA;
		break;
	case EE_CAL_PULSO:
	case EE_CAL_RESONADOR:
	case EE_CAL_GRITO_7:
	case EE_CAL_GRITO_8:
	case EE_CAL_GRITO_9:
		en_el_area(m, e->team, tipo, x, y);
		break;
	default:
		break;
	}
}

static void gasta(float *queda, float dt)
{
	*queda = *queda > dt ? *queda - dt : 0.0f;
}

void robots_paso(ee_sk_match *m, float dt)
{
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];

		if (!e->alive || e->building)
			continue;
		gasta(&e->escudo, dt);
		if (!(e->escudo > 0.0f))
			e->escudo_resto = 0.0f;
		gasta(&e->pulso, dt);
		gasta(&e->sin_salto, dt);
		if (e->ausente > 0.0f) {
			gasta(&e->ausente, dt);
			if (!(e->ausente > 0.0f)) /* alguien ha podido construir ahi */
				aparece(m, e, e->x, e->y);
		}
	}
}

/* ------------------------------------------------------------------ la Furia */

void apunta_estallido(ee_sk_match *m, const ee_sk_entity *e)
{
	struct ee_sk_religion *r = m->religion;

	if (r->n_estallan == r->caben_estallan) {
		r->caben_estallan = r->caben_estallan * 2 + 16;
		r->estallan = ee_realloc(r->estallan, r->caben_estallan * sizeof *r->estallan);
	}
	r->estallan[r->n_estallan].team = e->team;
	r->estallan[r->n_estallan].x = e->x;
	r->estallan[r->n_estallan++].y = e->y;
}

static void estalla_furia(ee_sk_match *m, int team, float x, float y)
{
	ee_sk_estallido *s = &m->estallidos[m->n_estallidos++ % EE_SK_ESTALLIDOS];
	const ee_economy_object *furia = m->economy ? ee_economy_get(m->economy, EE_SK_FURIA_ID) : NULL;
	float radio = EE_SK_FURIA_RADIO;
	ee_sk_stats stats;
	size_t i;

	s->x = x;
	s->y = y;
	s->radio = radio;
	s->cuando = m->time;
	s->equipo = team;
	ee_sk_stats_team(m, team, EE_SK_FURIA_ID, 0, &stats);
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *o = &m->entities[i];
		float veces = 1.0f, d;

		if (!o->alive || ee_sk_aboard(o) || !ee_sk_enemigos(m, team, o->team) ||
			(o->aire && o->altura > 0.0f) || (o->grupo && o->puerta != EE_PUERTA_CELDAS / 2 + 1))
			continue;
		d = sqrtf(al_cuadrado(o, x, y));
		if (o->building) {
			ee_sk_footprint h;

			ee_sk_footprint_of(m, o, &h);
			d = ee_misil_a_la_huella(x, y, h.x, h.y, h.eje_x, h.eje_y, h.medio_a, h.medio_b);
		}
		if (d > radio)
			continue;
		if (furia && ee_economy_get(m->economy, o->type_id))
			veces = ee_economy_multiplier(m->economy, furia, ee_economy_get(m->economy, o->type_id));
		if (veces > 0.0f)
			dana(m, (int)i, stats.golpe * veces);
	}
}

void robots_estallan(ee_sk_match *m)
{
	struct ee_sk_religion *r = m->religion;
	size_t i;

	/* una puede hacer caer a otra, que se apunta detras */
	for (i = 0; i < r->n_estallan; i++)
		estalla_furia(m, r->estallan[i].team, r->estallan[i].x, r->estallan[i].y);
	r->n_estallan = 0;
}

int ee_sk_order_blow_up(ee_sk_match *m, int team, const int *sel, size_t n)
{
	int van = 0;
	size_t i;

	if (!m || !m->religion || !sel)
		return 0;
	for (i = 0; i < n; i++) {
		ee_sk_entity *e = quien_se_mueve(m, team, sel, i);

		if (!e || e->type_id != EE_SK_FURIA_ID)
			continue;
		m->perdidas[e->team]++;
		derriba(e);
		apunta_estallido(m, e);
		van++;
	}
	robots_estallan(m);
	return van;
}

/* --------------------------------------------------------------- el Poseidon */

void camuflaje_paso(ee_sk_match *m, float dt)
{
	size_t i, j;

	if (!m->religion && !m->civs)
		return;
	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].camuflado > 0.0f)
			gasta(&m->entities[i].camuflado, dt);
	civ_camufla(m, dt);
	if (!m->religion || m->ticks % CADA_CAMUFLAJE)
		return;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		float radio;

		if (!e->alive || e->type_id != EE_SK_POSEIDON_ID || ee_sk_aboard(e))
			continue;
		radio = ee_sk_sight(m, e->team, e->type_id, 0);
		for (j = 0; j < m->n_entities; j++) {
			ee_sk_entity *o = &m->entities[j];

			if (o->alive && !o->building && !o->aire && o->type_id != EE_SK_POSEIDON_ID &&
				de_los_suyos(m, e->team, o->team) && al_cuadrado(o, e->x, e->y) <= radio * radio)
				o->camuflado = EE_SK_CAMUFLAJE_DURA;
		}
	}
}

/* ------------------------------------------------------------------ el rival */

/* Cuantos enemigos de los que ve hay a esa distancia de (x, y). */
static int juntos(const ee_sk_match *m, int team, int tipo, float x, float y)
{
	float radio = ee_calamidades_radio(&m->religion->cal, tipo);
	int cuantos = 0;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *o = &m->entities[i];

		cuantos += o->alive && !o->building && es_rival(m, team, o->team) && !ee_sk_aboard(o) &&
			al_cuadrado(o, x, y) <= radio * radio && ee_sk_can_see(m, team, o);
	}
	return cuantos;
}

static int lanza_si_puede(ee_sk_match *m, int team, int quien, int tipo, int blanco)
{
	const ee_sk_entity *o = &m->entities[blanco];
	float x = o->x, y = o->y;

	if (!(ee_sk_casts(m, m->entities[quien].type_id) >> tipo & 1u) ||
		m->entities[quien].poder < ee_calamidades_coste(&m->religion->cal, tipo))
		return 0;
	return ee_sk_order_calamity(m, team, &quien, 1, tipo, blanco, x, y) == EE_LANZA_OK;
}

static void ia_robot(ee_sk_match *m, int team, int quien)
{
	const ee_sk_entity *e = &m->entities[quien];
	float lejos = IA_MIRA * EE_SK_CELDA_JUEGO, mejor_d = lejos * lejos, fuerza = 0.0f, vida = 0.0f;
	int cerca = -1, fuerte = -1, enfermo = -1, vuela = -1, herido = -1, grito;
	const ee_cal_blanco *b = mira_blancos(m);
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *o = &m->entities[i];
		float d = al_cuadrado(o, e->x, e->y);

		if (!b[i].presente || o->building || d > lejos * lejos)
			continue;
		if (de_los_suyos(m, team, o->team)) {
			if ((int)i != quien && o->hp < IA_HERIDO * o->max_hp && !(o->escudo > 0.0f) &&
				o->max_hp > vida && (b[i].afecta & (1u << EE_CAL_ESCUDO))) {
				herido = (int)i;
				vida = o->max_hp;
			}
			continue;
		}
		if (!es_rival(m, team, o->team) || !ee_sk_can_see(m, team, o))
			continue;
		if (d < mejor_d) {
			cerca = (int)i;
			mejor_d = d;
		}
		if (o->max_hp > fuerza && !(o->sin_salto > 0.0f) && (b[i].afecta & (1u << EE_CAL_SALTO))) {
			fuerte = (int)i;
			fuerza = o->max_hp;
		}
		if ((b[i].afecta & (1u << EE_CAL_VIRUS)) &&
			!(ee_sk_ills(m, (int)i) & (1u << EE_CAL_VIRUS)))
			enfermo = (int)i;
		if (b[i].afecta & (1u << EE_CAL_TORMENTA))
			vuela = (int)i;
	}
	if (cerca < 0)
		return;
	if (herido >= 0 && lanza_si_puede(m, team, quien, EE_CAL_ESCUDO, herido))
		return;
	if (vuela >= 0 && lanza_si_puede(m, team, quien, EE_CAL_TORMENTA, vuela))
		return;
	if (enfermo >= 0 && lanza_si_puede(m, team, quien, EE_CAL_VIRUS, enfermo))
		return;
	if (juntos(m, team, EE_CAL_RESONADOR, m->entities[cerca].x, m->entities[cerca].y) >= IA_GRUPO &&
		lanza_si_puede(m, team, quien, EE_CAL_RESONADOR, cerca))
		return;
	if (juntos(m, team, EE_CAL_PULSO, m->entities[cerca].x, m->entities[cerca].y) >= IA_GRUPO &&
		lanza_si_puede(m, team, quien, EE_CAL_PULSO, cerca))
		return;
	for (grito = EE_CAL_GRITO_7; grito <= EE_CAL_GRITO_9; grito++)
		if (juntos(m, team, grito, m->entities[cerca].x, m->entities[cerca].y) >= IA_GRUPO &&
			lanza_si_puede(m, team, quien, grito, cerca))
			return;
	if (fuerte >= 0)
		(void)lanza_si_puede(m, team, quien, EE_CAL_SALTO, fuerte);
}

void ia_robots(ee_sk_match *m, int team)
{
	size_t i;

	if (!m->religion)
		return;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (e->alive && e->team == team && !e->building && !ee_sk_aboard(e) &&
			e->state != EE_SK_CALAMITY && ee_sk_casts(m, e->type_id) >> EE_CAL_DE_PROFETA)
			ia_robot(m, team, (int)i);
	}
}

int de_apoyo(const ee_sk_match *m, uint32_t type_id)
{
	const ee_economy_object *o = con_poder(m, type_id) ? ee_economy_get(m->economy, type_id) : NULL;

	return es_religioso(m, type_id) || (o && !(o->attack > 0.0f));
}

uint32_t ia_robot_que_falta(const ee_sk_match *m, int team, const int *hay, int soldados)
{
	static const uint32_t cuales[EE_SK_ROBOTS_APOYO] = {
		EE_SK_APOLO_ID, EE_SK_HADES_ID, EE_SK_POSEIDON_ID
	};
	int k, menos = -1;

	for (k = 0; m->religion && k < EE_SK_ROBOTS_APOYO; k++)
		if (hay[k] < 1 + soldados / EE_SK_SOLDADOS_POR_ROBOT && (menos < 0 || hay[k] < hay[menos]) &&
			ee_sk_available(m, team, cuales[k]) && ee_sk_can_train(m, team, cuales[k]))
			menos = k;
	return menos < 0 ? 0u : cuales[menos];
}

void cuenta_robot(uint32_t type_id, int *hay)
{
	hay[0] += type_id == EE_SK_APOLO_ID;
	hay[1] += type_id == EE_SK_HADES_ID;
	hay[2] += type_id == EE_SK_POSEIDON_ID;
}
