/* SPDX-License-Identifier: GPL-3.0-only */
/* La religion en la partida: el poder, las conversiones de los sacerdotes, las calamidades de
 * los profetas y las zonas de los templos y las universidades. Las reglas estan en
 * src/conversion.c, src/calamidades.c y src/zonas.c; ver ee/skirmish.h. */
#include "ia-interno.h"
#include "skirmish-guion-interno.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "ee/ee.h"

/* Cada cuantos pasos mira alrededor un sacerdote parado o que avanza atacando. */
#define CADA_BUSCA 5

int ee_sk_set_religion(ee_sk_match *m, const ee_religion_db *db)
{
	religion_libera(m);
	if (!m || !db || !db->n_objetos)
		return -1;
	m->religion = (struct ee_sk_religion *)ee_calloc(1, sizeof *m->religion);
	m->religion->db = db;
	religion_empieza(m);
	return 0;
}

void religion_empieza(ee_sk_match *m)
{
	struct ee_sk_religion *r = m->religion;

	if (!r)
		return;
	ee_calamidades_free(&r->cal);
	ee_calamidades_init(&r->cal, r->db, NULL, EE_SK_CELDA_JUEGO, m->width, m->height,
		(m->giro + 1u) * 0x9e3779b9u);
	r->de_paso = 0;
	r->n_estallan = 0;
	r->n_convertidos = 0;
}

void religion_libera(ee_sk_match *m)
{
	struct ee_sk_religion *r = m ? m->religion : NULL;

	if (!r)
		return;
	ee_calamidades_free(&r->cal);
	ee_zonas_free(&r->zonas);
	ee_zonas_free(&r->vistas);
	free(r->estallan);
	free(r->blancos);
	free(r);
	m->religion = NULL;
}

/* ------------------------------------------------------------ quien es quien */

static const ee_religion_objeto *rasgos_de(const ee_sk_match *m, uint32_t type_id)
{
	return m && m->religion ? ee_religion_get(m->religion->db, type_id) : NULL;
}

int es_religioso(const ee_sk_match *m, uint32_t type_id)
{
	const ee_religion_objeto *o = rasgos_de(m, type_id);

	return o && (o->rasgos & EE_RASGO_RELIGIOSO) != 0;
}

/* La torre de sacerdotes y los cruzados. Solo si alguien lleva su poder de civilizacion, que
 * es cuando tienen regla: en las demas partidas son un edificio y unos soldados mas. */
static int convierte_por_poder(const ee_sk_match *m, uint32_t type_id)
{
	const ee_religion_objeto *o = rasgos_de(m, type_id);

	return o && (o->rasgos & EE_RASGO_CONVIERTE) && ee_sk_power_of(type_id) &&
		ee_sk_rule_of(m, type_id) != NULL;
}

int es_cruzado(const ee_sk_match *m, uint32_t type_id)
{
	return convierte_por_poder(m, type_id) && !(rasgos_de(m, type_id)->rasgos & EE_RASGO_EDIFICIO);
}

int con_poder(const ee_sk_match *m, uint32_t type_id)
{
	const ee_religion_objeto *o = rasgos_de(m, type_id);

	return o && ((o->rasgos & (EE_RASGO_RELIGIOSO | EE_RASGO_ROBOT)) != 0 || o->lanza ||
		convierte_por_poder(m, type_id));
}

unsigned ee_sk_casts(const ee_sk_match *m, uint32_t type_id)
{
	const ee_religion_objeto *o = rasgos_de(m, type_id);

	return o ? o->lanza : 0u;
}

int ee_sk_is_priest(const ee_sk_match *m, uint32_t type_id)
{
	const ee_religion_objeto *o = rasgos_de(m, type_id);

	return o && o->convierte > 0.0f && ((o->rasgos & (EE_RASGO_RELIGIOSO | EE_RASGO_ASIMILA)) ||
		convierte_por_poder(m, type_id));
}

int es_robot(const ee_sk_match *m, uint32_t type_id)
{
	const ee_religion_objeto *o = rasgos_de(m, type_id);

	return o && (o->rasgos & EE_RASGO_ROBOT) != 0;
}

int ee_sk_is_prophet(const ee_sk_match *m, uint32_t type_id)
{
	const ee_religion_objeto *o = rasgos_de(m, type_id);

	return o && (o->rasgos & EE_RASGO_PROFETA) != 0;
}

float ee_sk_power_max(const ee_sk_match *m, uint32_t type_id)
{
	const ee_religion_objeto *o = rasgos_de(m, type_id);

	return con_poder(m, type_id) ? o->poder : 0.0f;
}

/* Como la barra de una conversion: de 0 a 1. */
float ee_sk_preaching(const ee_sk_entity *e)
{
	return e->state == EE_SK_CONVERT ? e->predica_va : e->state == EE_SK_CALAMITY ?
		e->concentra / EE_PROFETA_CONCENTRA : 0.0f;
}

/* Los que amparan lo de ese equipo: el y sus aliados. */
static unsigned bandos_de(const ee_sk_match *m, int team)
{
	return 1u << team | m->alianzas.aliados[team];
}

/* ------------------------------------------------------------------- zonas */

static const ee_area_sagrada *area_de(const ee_sk_match *m, int team, uint32_t type_id)
{
	const ee_religion_objeto *o = rasgos_de(m, type_id);
	ee_religion_mejora mejora;

	if (!o || !o->area)
		return NULL;
	mejora_religiosa(m, team, type_id, &mejora);
	return ee_religion_area(m->religion->db, mejora.area ? mejora.area : o->area);
}

float ee_sk_sacred_radius(const ee_sk_match *m, int team, uint32_t type_id)
{
	const ee_area_sagrada *a = area_de(m, team, type_id);

	return a ? ee_zonas_radio(a->radio, lado_huella(m, type_id)) * EE_SK_CELDA_JUEGO : 0.0f;
}

unsigned ee_sk_protects(const ee_sk_match *m, uint32_t type_id)
{
	const ee_area_sagrada *a = area_de(m, 0, type_id);

	return a ? ee_zonas_protege(NULL, a->tipo) : 0u;
}

/* Las zonas de lo que conoce `team`, o todas si es -1. */
static void pone_zonas(const ee_sk_match *m, int team, ee_zonas *z)
{
	size_t i;

	ee_zonas_vacia(z);
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		const ee_area_sagrada *a;

		if (!e->alive || !e->building || e->under_construction || e->muro ||
			!(a = area_de(m, e->team, e->type_id)) || (team >= 0 && !lo_conoce(m, team, e)))
			continue;
		ee_zonas_pon(z, NULL, a->tipo, e->team, e->x, e->y,
			ee_sk_sacred_radius(m, e->team, e->type_id));
	}
	ee_zonas_prepara(z, m->width, m->height);
}

/* Las de verdad, una vez por paso. */
static const ee_zonas *zonas_del_paso(ee_sk_match *m)
{
	struct ee_sk_religion *r = m->religion;

	if (r->de_paso != m->ticks) {
		pone_zonas(m, -1, &r->zonas);
		r->de_paso = m->ticks;
	}
	return &r->zonas;
}

const ee_zonas *zonas_que_conoce(const ee_sk_match *m, int team)
{
	pone_zonas(m, team, &m->religion->vistas);
	return &m->religion->vistas;
}

/* ------------------------------------------------------------- conversiones */

static int estado_conversion(const ee_sk_match *m, const ee_sk_entity *e, int victima,
		const ee_zonas *z)
{
	const ee_sk_entity *v = &m->entities[victima];
	ee_religion_mejora mejora;
	ee_conversion_caso c;

	mejora_religiosa(m, e->team, e->type_id, &mejora);
	mejora.edificios |= adaptacion_convierte(m, e->team, v->type_id);
	c.sacerdote = rasgos_de(m, e->type_id);
	c.mejora = &mejora;
	c.victima = rasgos_de(m, v->type_id);
	c.victima_id = v->type_id;
	c.enemigos = ee_sk_enemigos(m, e->team, v->team);
	c.en_obras = v->under_construction;
	c.protegido = ee_zonas_conversion(z, v->x, v->y, bandos_de(m, v->team)) >= 0;
	return ee_conversion_puede(&ee_conversion_normal, &c);
}

static int vale_victima(const ee_sk_match *m, int victima)
{
	return victima >= 0 && (size_t)victima < m->n_entities && m->entities[victima].alive &&
		!ee_sk_aboard(&m->entities[victima]);
}

int ee_sk_convert_state(const ee_sk_match *m, int quien, int victima)
{
	if (!m || !m->religion || !vale_victima(m, quien) || !vale_victima(m, victima) ||
		!ee_sk_is_priest(m, m->entities[quien].type_id))
		return EE_CONV_NO_CONVIERTE;
	return estado_conversion(m, &m->entities[quien], victima,
		zonas_que_conoce(m, m->entities[quien].team));
}

static void empieza_a_predicar(ee_sk_entity *e, int victima, int propia)
{
	e->state = EE_SK_CONVERT;
	e->target = victima;
	e->source = -1;
	e->pendiente = -1;
	e->propia = propia;
	e->predica_a = 0;
	e->predica_va = 0.0f;
	if (!propia || !e->fuera) {
		e->ancla_x = e->x;
		e->ancla_y = e->y;
	}
	/* quien defiende su puesto vuelve a el al acabar */
	e->fuera = propia && e->actitud == EE_SK_DEFIENDE && e->modo == EE_SK_MODO_DERECHO;
}

/* Los que se mueven y las torres de sacerdotes terminadas, si lo tienen a su alcance. */
static ee_sk_entity *quien_predica(ee_sk_match *m, int team, const int *sel, size_t i, int victima)
{
	ee_sk_entity *e = quien_se_mueve(m, team, sel, i);
	ee_sk_stats stats;

	if (e || sel[i] < 0 || (size_t)sel[i] >= m->n_entities)
		return e;
	e = &m->entities[sel[i]];
	if (!e->alive || e->team != team || !e->building || e->under_construction || ee_sk_disabled(e))
		return NULL;
	ee_sk_stats_team(m, team, e->type_id, 1, &stats);
	return distancia(m, e, victima) <= stats.range ? e : NULL;
}

int ee_sk_order_convert(ee_sk_match *m, int team, const int *sel, size_t n, int victima)
{
	const ee_zonas *z;
	int van = 0;
	size_t i;

	if (!m || !m->religion || !sel || !vale_victima(m, victima) ||
		!lo_conoce(m, team, &m->entities[victima]))
		return 0;
	z = zonas_que_conoce(m, team);
	for (i = 0; i < n; i++) {
		ee_sk_entity *e = quien_predica(m, team, sel, i, victima);

		if (!e || !ee_sk_is_priest(m, e->type_id) ||
			estado_conversion(m, e, victima, z) != EE_CONV_SE_PUEDE)
			continue;
		van++;
		if (e->state == EE_SK_CONVERT && e->target == victima) {
			e->propia = 0; /* ya estaba en ello */
			continue;
		}
		empieza_a_predicar(e, victima, 0);
		e->modo = EE_SK_MODO_DERECHO;
	}
	return van;
}

/* Deja lo que hacia: el que iba avanzando sigue su camino. */
static void deja_de_predicar(ee_sk_entity *e)
{
	int sigue = e->propia && (e->modo == EE_SK_MODO_ATACA || e->modo == EE_SK_MODO_PATRULLA);

	e->target = -1;
	e->propia = 0;
	e->predica_a = 0;
	e->predica_va = 0.0f;
	e->concentra = 0.0f;
	if (sigue) {
		sigue_la_marcha(e);
	} else {
		e->modo = EE_SK_MODO_DERECHO;
		e->state = EE_SK_IDLE;
	}
}

static int cabe_en(const ee_sk_match *m, int team, const ee_sk_entity *v)
{
	return v->building || ee_sk_population(m, team) + poblacion_de(m, v->type_id) <=
		ee_sk_pop_cap(m, team);
}

/* La persona o maquina enemiga mas cercana que puede convertir, o -1. Los edificios, solo si se
 * lo mandan: tardan mucho y quien los convierte no se defiende. */
static int busca_victima(ee_sk_match *m, const ee_sk_entity *e, float range)
{
	float mejor_d = e->actitud == EE_SK_MANTIENE ? range + 0.01f : EE_SK_AGGRO;
	int k, mejor = -1;

	for (k = 0; k < m->n_jugadores; k++) {
		int *lista;
		size_t i, n;

		if (!es_rival(m, e->team, k))
			continue;
		n = los_de_alrededor(m, k, e->x, e->y, EE_SK_AGGRO, &lista);
		for (i = 0; i < n; i++) {
			const ee_sk_entity *o = &m->entities[lista[i]];
			float d;

			if (o->building || !ee_sk_can_see(m, e->team, o))
				continue;
			d = distancia(m, e, lista[i]);
			if (d >= mejor_d || estado_conversion(m, e, lista[i], zonas_del_paso(m)) !=
				EE_CONV_SE_PUEDE || (d > range && !a_la_vista(m, e, lista[i])))
				continue;
			mejor = lista[i];
			mejor_d = d;
		}
	}
	return mejor;
}

/* Para la de Babilonia: a los edificios, no. */
static int tambien_a(const ee_sk_match *m, const ee_sk_entity *e, int victima)
{
	const ee_sk_entity *v = &m->entities[victima];

	return !v->building && ee_sk_can_see(m, e->team, v) && cabe_en(m, e->team, v) &&
		estado_conversion(m, e, victima, zonas_del_paso((ee_sk_match *)m)) == EE_CONV_SE_PUEDE;
}

static void convierte_a(ee_sk_match *m, ee_sk_entity *e, float speed, float range, float dt)
{
	const ee_sk_entity *v;
	float d, dx = e->x - e->ancla_x, dy = e->y - e->ancla_y;
	int cual = e->target;
	ee_conversion c;

	if (!vale_victima(m, cual) || !ee_sk_can_see(m, e->team, &m->entities[cual]) ||
		estado_conversion(m, e, cual, zonas_del_paso(m)) != EE_CONV_SE_PUEDE) {
		deja_de_predicar(e);
		return;
	}
	v = &m->entities[cual];
	d = distancia(m, e, cual);
	/* por su cuenta no persigue lejos ni se queda mirando sin poder */
	if (e->propia && ((d > range && (e->actitud == EE_SK_MANTIENE ||
		dx * dx + dy * dy > EE_SK_CORREA * EE_SK_CORREA)) ||
		e->poder < ee_conversion_normal.coste)) {
		deja_de_predicar(e);
		return;
	}
	c.victima = e->predica_a - 1;
	c.avance = e->predica_va;
	switch (ee_conversion_paso(&c, &ee_conversion_normal, cual, d, range, EE_SK_CELDA_JUEGO,
		ee_conversion_tiempo(&ee_conversion_normal, rasgos_de(m, e->type_id),
		rasgos_de(m, v->type_id), (uint32_t)poblacion_de(m, v->type_id)) *
		(1.0f + ee_sk_civ_part(m, v->team, v->type_id, EE_CIV_RESISTE_CONVERSION)),
		cabe_en(m, e->team, v), &e->poder, dt)) {
	case EE_PREDICA_HECHO:
		cambia_de_dueno(m, cual, e->team);
		maravilla_convierte(m, e, v->x, v->y, tambien_a);
		deja_de_predicar(e);
		return;
	case EE_PREDICA_ACERCATE:
		if (e->building || camina(m, e, v->x, v->y, v->building ? cual : -1, celdas_a_tiro(range), 0,
			speed * dt) == EE_SK_PASO_NO) {
			deja_de_predicar(e);
			return;
		}
		break;
	default:
		if (!e->building)
			gira(e, v->x - e->x, v->y - e->y);
		break;
	}
	e->predica_a = c.victima + 1;
	e->predica_va = c.avance;
}

/* ------------------------------------------------------------- calamidades */

/* Lo que ven las calamidades de cada entidad. */
const ee_cal_blanco *mira_blancos(const ee_sk_match *m)
{
	struct ee_sk_religion *r = m->religion;
	size_t i;

	if (r->caben_blancos < m->n_entities) {
		r->caben_blancos = m->n_entities + 256;
		r->blancos = (ee_cal_blanco *)ee_realloc(r->blancos, r->caben_blancos * sizeof *r->blancos);
	}
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		ee_cal_blanco *b = &r->blancos[i];

		b->x = e->x;
		b->y = e->y;
		b->vida = e->hp;
		b->vida_max = e->max_hp;
		b->afecta = rasgos_de(m, e->type_id)->afecta;
		/* la tormenta es para los que vuelan: no llega a los posados */
		if (e->aire && e->altura <= 0.0f)
			b->afecta &= ~(1u << EE_CAL_TORMENTA);
		b->bandos = bandos_de(m, e->team);
		/* una puerta se dana entera con un solo golpe: cuenta la celda de en medio */
		b->presente = e->alive && !ee_sk_aboard(e) &&
			(!e->grupo || e->puerta == EE_PUERTA_CELDAS / 2 + 1);
	}
	return r->blancos;
}

static int suelo_en(const void *datos, float x, float y)
{
	const ee_sk_match *m = (const ee_sk_match *)datos;
	int suelo = m->suelo ? m->suelo(m->suelo_datos, x, y) : EE_SK_SUELO_TIERRA;

	return suelo == EE_SK_SUELO_AGUA ? EE_CAL_AGUA : suelo == EE_SK_SUELO_ESPACIO ? 0 : EE_CAL_TIERRA;
}

int ee_sk_calamity_aims(const ee_sk_match *m, int tipo)
{
	return m && m->religion && tipo >= 0 && tipo < EE_CAL_TIPOS ?
		(int)m->religion->db->calamidad[tipo].apunta : 0;
}

/* La orden que lleva `e`, o llevaria. */
static ee_cal_orden orden_de(const ee_sk_match *m, const ee_sk_entity *e, int tipo, int blanco,
		float x, float y)
{
	ee_sk_stats stats;
	ee_cal_orden o;

	ee_sk_stats_team(m, e->team, e->type_id, 0, &stats);
	o.tipo = tipo;
	o.equipo = e->team;
	o.x = x;
	o.y = y;
	o.blanco = blanco;
	o.poder = e->poder;
	o.de_x = e->x;
	o.de_y = e->y;
	o.alcance = m->religion->db->calamidad[tipo].alcance * EE_SK_CELDA_JUEGO;
	if (tipo < EE_CAL_DE_PROFETA || !(o.alcance > 0.0f))
		o.alcance = stats.range;
	/* a un edificio se le alcanza desde su pared */
	if (blanco >= 0 && m->entities[blanco].building)
		o.alcance += 0.5f * (float)lado_huella(m, m->entities[blanco].type_id) * EE_SK_CELDA_JUEGO;
	o.suelo = suelo_en(m, x, y);
	return o;
}

/* Con lo que sabe `team`: de un templo que no conoce no se avisa. */
int estado_calamidad(const ee_sk_match *m, const ee_sk_entity *e, int tipo, int blanco,
		float x, float y, const ee_zonas *z, const ee_cal_blanco *b)
{
	ee_cal_orden o;

	if (ee_sk_calamity_aims(m, tipo) != EE_CAL_APUNTA_BLANCO)
		blanco = -1;
	else if (!vale_victima(m, blanco) || !lo_conoce(m, e->team, &m->entities[blanco]))
		return EE_LANZA_BLANCO;
	if (tipo < 0 || tipo >= EE_CAL_TIPOS)
		return EE_LANZA_NO_EXISTE;
	o = orden_de(m, e, tipo, blanco, x, y);
	return robot_estado(m, e, tipo, blanco, x, y,
		ee_calamidades_puede(&m->religion->cal, &o, b, m->n_entities, z));
}

int ee_sk_calamity_state(const ee_sk_match *m, int quien, int tipo, int blanco, float x, float y)
{
	if (!m || !m->religion || tipo < 0 || tipo >= EE_CAL_TIPOS || !vale_victima(m, quien) ||
		!(ee_sk_casts(m, m->entities[quien].type_id) >> tipo & 1u))
		return EE_LANZA_NO_EXISTE;
	return estado_calamidad(m, &m->entities[quien], tipo, blanco, x, y,
		zonas_que_conoce(m, m->entities[quien].team), mira_blancos(m));
}

static void manda_lanzar(ee_sk_match *m, ee_sk_entity *e, int tipo, int blanco, float x, float y)
{
	int a_alguien = ee_sk_calamity_aims(m, tipo) == EE_CAL_APUNTA_BLANCO;

	e->state = EE_SK_CALAMITY;
	e->modo = EE_SK_MODO_DERECHO;
	e->calamidad = tipo + 1;
	e->concentra = 0.0f;
	e->target = a_alguien ? blanco : -1;
	e->source = e->pendiente = -1;
	e->goal_x = a_alguien ? m->entities[blanco].x : x;
	e->goal_y = a_alguien ? m->entities[blanco].y : y;
}

int ee_sk_order_calamity(ee_sk_match *m, int team, const int *sel, size_t n, int tipo, int blanco,
		float x, float y)
{
	int mejor = -1, mejor_estado = EE_LANZA_NO_EXISTE, saltan = 0;
	const ee_cal_blanco *b;
	const ee_zonas *z;
	float mejor_nota = 0.0f;
	size_t i;

	if (!m || !m->religion || !sel || tipo < 0 || tipo >= EE_CAL_TIPOS)
		return EE_LANZA_NO_EXISTE;
	z = zonas_que_conoce(m, team);
	b = mira_blancos(m);
	/* va uno solo: el mas cercano de los que tienen poder o, si no, el que mas tiene */
	for (i = 0; i < n; i++) {
		ee_sk_entity *e = quien_se_mueve(m, team, sel, i);
		float dx, dy, nota;
		int estado;

		if (!e || !(ee_sk_casts(m, e->type_id) >> tipo & 1u))
			continue;
		estado = estado_calamidad(m, e, tipo, blanco, x, y, z, b);
		if (estado != EE_LANZA_OK && estado != EE_LANZA_LEJOS && estado != EE_LANZA_SIN_PODER) {
			if (mejor < 0)
				mejor_estado = estado;
			continue;
		}
		if (tipo == EE_CAL_TELETRANSPORTE && estado == EE_LANZA_OK) {
			/* van todos los que puedan */
			float gx, gy;

			formacion(x, y, (size_t)saltan, n, EE_SK_FORMACION, &gx, &gy);
			if (estado_calamidad(m, e, tipo, -1, gx, gy, z, b) != EE_LANZA_OK) {
				gx = x;
				gy = y;
			}
			manda_lanzar(m, e, tipo, -1, gx, gy);
			saltan++;
			continue;
		}
		dx = e->x - (blanco >= 0 ? m->entities[blanco].x : x);
		dy = e->y - (blanco >= 0 ? m->entities[blanco].y : y);
		nota = estado == EE_LANZA_SIN_PODER ? e->poder - 1.0e9f : -(dx * dx + dy * dy);
		if (mejor < 0 || nota > mejor_nota) {
			mejor = sel[i];
			mejor_nota = nota;
			mejor_estado = estado;
		}
	}
	if (saltan)
		return EE_LANZA_OK;
	if (mejor < 0)
		return mejor_estado;
	if (mejor_estado != EE_LANZA_SIN_PODER)
		manda_lanzar(m, &m->entities[mejor], tipo, blanco, x, y);
	return mejor_estado == EE_LANZA_LEJOS ? EE_LANZA_OK : mejor_estado;
}

static void invoca(ee_sk_match *m, ee_sk_entity *e, float speed, float dt)
{
	int tipo = e->calamidad - 1, blanco = e->target, estado, paso;
	const ee_cal_blanco *b = mira_blancos(m);
	const ee_zonas *z = zonas_del_paso(m);
	ee_cal_orden o;

	estado = estado_calamidad(m, e, tipo, blanco, e->goal_x, e->goal_y, z, b);
	if (blanco >= 0 && vale_victima(m, blanco)) {
		e->goal_x = m->entities[blanco].x;
		e->goal_y = m->entities[blanco].y;
	}
	switch (ee_profeta_paso(&e->concentra, estado,
		tipo < EE_CAL_DE_PROFETA ? EE_PROFETA_CONCENTRA : 0.0f, dt)) {
	case EE_PROFETA_ACERCATE:
		o = orden_de(m, e, tipo, blanco, e->goal_x, e->goal_y);
		paso = camina(m, e, e->goal_x, e->goal_y,
			blanco >= 0 && m->entities[blanco].building ? blanco : -1, celdas_a_tiro(o.alcance), 0,
			speed * dt);
		if (paso != EE_SK_PASO_SIGUE)
			deja_de_predicar(e); /* no hay por donde acercarse */
		return;
	case EE_PROFETA_ESPERA:
		gira(e, e->goal_x - e->x, e->goal_y - e->y);
		return;
	case EE_PROFETA_LANZA:
		o = orden_de(m, e, tipo, blanco, e->goal_x, e->goal_y);
		if (ee_calamidades_lanza(&m->religion->cal, &o, b, m->n_entities, z) == EE_LANZA_OK) {
			e->poder -= ee_calamidades_coste(&m->religion->cal, tipo);
			robot_aplica(m, e, tipo, blanco, e->goal_x, e->goal_y);
		}
		break;
	default:
		break;
	}
	deja_de_predicar(e);
}

int ee_sk_move_calamity(ee_sk_match *m, int team, uint32_t numero, float x, float y)
{
	return m && m->religion ? ee_calamidades_mueve(&m->religion->cal, numero, team, x, y) : -1;
}

const ee_calamidades *ee_sk_calamities(const ee_sk_match *m)
{
	return m && m->religion ? &m->religion->cal : NULL;
}

unsigned ee_sk_ills(const ee_sk_match *m, int indice)
{
	return m && m->religion && indice >= 0 ? ee_calamidades_males(&m->religion->cal, indice) : 0u;
}

const ee_sk_convertido *ee_sk_conversions(const ee_sk_match *m, unsigned *n)
{
	*n = m && m->religion ? m->religion->n_convertidos : 0u;
	return *n ? m->religion->convertidos : NULL;
}

/* ------------------------------------------------------------------ el paso */

int predica(ee_sk_match *m, ee_sk_entity *e, float speed, float range, float dt)
{
	int cual;

	if (!con_poder(m, e->type_id))
		return 0;
	if (e->state == EE_SK_CALAMITY) {
		invoca(m, e, speed, dt);
		return 1;
	}
	e->concentra = 0.0f;
	if (!ee_sk_is_priest(m, e->type_id))
		return 0;
	if (es_cruzado(m, e->type_id)) /* el de los datos es el de su espada */
		range = rasgos_de(m, e->type_id)->alcance * EE_SK_CELDA_JUEGO;
	if (e->state != EE_SK_CONVERT) {
		e->predica_a = e->propia = 0;
		e->predica_va = 0.0f;
		if (es_cruzado(m, e->type_id))
			return 0;
		if ((e->state != EE_SK_IDLE && (e->state != EE_SK_MOVE || (e->modo != EE_SK_MODO_ATACA &&
			e->modo != EE_SK_MODO_PATRULLA))) || e->poder < ee_conversion_normal.coste ||
			(m->ticks + (unsigned long)(e - m->entities)) % CADA_BUSCA)
			return 0;
		cual = busca_victima(m, e, range);
		if (cual < 0)
			return 0;
		if (e->state == EE_SK_IDLE)
			e->modo = EE_SK_MODO_DERECHO;
		empieza_a_predicar(e, cual, 1);
	}
	convierte_a(m, e, speed, range, dt);
	return 1;
}

void predica_torre(ee_sk_match *m, ee_sk_entity *e, float range, float dt)
{
	int cual;

	if (!ee_sk_is_priest(m, e->type_id))
		return;
	if (e->state != EE_SK_CONVERT) {
		e->predica_a = 0;
		e->predica_va = 0.0f;
		if (e->poder < ee_conversion_normal.coste ||
			(m->ticks + (unsigned long)(e - m->entities)) % CADA_BUSCA)
			return;
		cual = busca_victima(m, e, range);
		if (cual < 0 || distancia(m, e, cual) > range)
			return;
		empieza_a_predicar(e, cual, 1);
	}
	convierte_a(m, e, 0.0f, range, dt);
}

static void golpea(void *datos, int blanco, float dano, int equipo, int tipo)
{
	(void)equipo;
	(void)tipo;
	dana_sin_moral((ee_sk_match *)datos, blanco, dano);
}

void religion_paso(ee_sk_match *m, float dt)
{
	struct ee_sk_religion *r = m->religion;
	size_t i;

	if (!r)
		return;
	robots_paso(m, dt);
	for (i = 0; i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];
		ee_religion_mejora mejora;

		if (!e->alive || (e->building && (e->under_construction || ee_sk_disabled(e))) ||
			e->ausente > 0.0f || !con_poder(m, e->type_id) ||
			ee_sk_eliminado(m, e->team))
			continue;
		mejora_religiosa(m, e->team, e->type_id, &mejora);
		e->poder = ee_religion_recarga(rasgos_de(m, e->type_id), &mejora, e->poder,
			e->type_id == EE_SK_POSEIDON_ID ? dt * EE_SK_POSEIDON_RECARGA : dt);
	}
	if (!r->cal.n_activas && !r->cal.enfermos) {
		r->cal.resto_us = 0;
	} else {
		(void)mira_blancos(m);
		ee_calamidades_paso(&r->cal, r->blancos, m->n_entities, zonas_del_paso(m), dt, golpea, m,
			suelo_en, m);
	}
	robots_estallan(m);
}

int guion_calamidad(ee_sk_match *m, int team, uint32_t fila, int blanco, float x, float y)
{
	const ee_cal_blanco *b;
	ee_cal_orden o;
	int t, estado;

	for (t = 0; m->religion && t < EE_CAL_TIPOS && m->religion->db->calamidad[t].fila != fila; t++)
		;
	if (!m->religion || t == EE_CAL_TIPOS)
		return 0;
	b = mira_blancos(m);
	if (m->religion->db->calamidad[t].apunta == EE_CAL_APUNTA_BLANCO && blanco < 0) {
		/* en un sitio: al mas cercano de los que la sufren */
		float mejor = 0.0f;
		size_t i;

		for (i = 0; i < m->n_entities; i++) {
			float dx = b[i].x - x, dy = b[i].y - y, d = dx * dx + dy * dy;

			if (b[i].presente && b[i].vida > 0.0f && (b[i].afecta & (1u << t)) &&
				(blanco < 0 || d < mejor)) {
				blanco = (int)i;
				mejor = d;
			}
		}
	}
	memset(&o, 0, sizeof o);
	o.tipo = t;
	o.equipo = team;
	o.x = o.de_x = x;
	o.y = o.de_y = y;
	o.blanco = blanco;
	o.poder = 1.0e9f;
	o.alcance = m->width + m->height;
	o.suelo = suelo_en(m, x, y);
	estado = ee_calamidades_lanza(&m->religion->cal, &o, b, m->n_entities, zonas_del_paso(m));
	if (estado == EE_LANZA_OK && t >= EE_CAL_DE_PROFETA && blanco >= 0)
		robot_aplica(m, &m->entities[blanco], t, blanco, x, y);
	return estado == EE_LANZA_OK || estado == EE_LANZA_PROTEGIDO;
}
