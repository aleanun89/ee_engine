/* SPDX-License-Identifier: GPL-3.0-only */
/* Los poderes de civilizacion que tienen sus propias ordenes o duran un rato. Que es dato, que
 * sale de la guia y que es propio, en docs/CIVILIZACIONES.md. */
#include "skirmish-interno.h"

#include <math.h>
#include <string.h>

/* Mercado, valores propios: oro por cien unidades al empezar, entre que limites se mueve, lo
 * que cambia con cada lote, lo que vuelve por segundo hacia el del principio y la parte que se
 * queda el mercado. */
#define PRECIO 100.0f
#define PRECIO_MIN 20.0f
#define PRECIO_MAX 500.0f
#define PRECIO_PASO 4.0f
#define PRECIO_VUELVE 0.1f
#define COMISION 0.1f

void poderes_estado_inicial(ee_sk_poderes_de *p)
{
	int k;

	memset(p, 0, sizeof *p);
	for (k = 0; k < 7; k++)
		p->precio[k] = PRECIO;
}

/* ----------------------------------------------------------------- mercado */

int ee_sk_market(const ee_sk_match *m, int team)
{
	size_t i;

	if (!ee_sk_civ_power(m, team, EE_CIV_PODER_MERCADO))
		return -1;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (e->alive && e->team == team && e->type_id == EE_SK_MERCADO_ID &&
			!e->under_construction)
			return (int)i;
	}
	return -1;
}

static int se_cambia(int recurso)
{
	return recurso == EE_RESOURCE_FOOD || recurso == EE_RESOURCE_WOOD ||
		recurso == EE_RESOURCE_STONE || recurso == EE_RESOURCE_IRON;
}

float ee_sk_market_price(const ee_sk_match *m, int team, int recurso, int vende)
{
	if (!ee_sk_civ_power(m, team, EE_CIV_PODER_MERCADO) || !se_cambia(recurso))
		return 0.0f;
	return floorf(m->civs->de[team].poderes.precio[recurso] *
		(vende ? 1.0f - COMISION : 1.0f + COMISION) + 0.5f);
}

/* Lo que se da en ese cambio. */
static void lo_que_da(const ee_sk_match *m, int team, int recurso, int vende, float cost[7])
{
	memset(cost, 0, 7 * sizeof *cost);
	if (vende)
		cost[recurso] = (float)EE_SK_LOTE;
	else
		cost[EE_RESOURCE_GOLD] = ee_sk_market_price(m, team, recurso, 0);
}

int ee_sk_market_state(const ee_sk_match *m, int team, int recurso, int vende)
{
	float cost[7];

	if (ee_sk_market(m, team) < 0)
		return EE_SK_MERCADO_NO_HAY;
	if (!se_cambia(recurso))
		return EE_SK_MERCADO_RECURSO;
	lo_que_da(m, team, recurso, vende, cost);
	return puede_pagar(m, team, cost) ? EE_SK_MERCADO_OK : EE_SK_MERCADO_FALTA;
}

int ee_sk_market_trade(ee_sk_match *m, int team, int recurso, int vende)
{
	int estado = ee_sk_market_state(m, team, recurso, vende);
	float cost[7], oro, *precio;

	if (estado != EE_SK_MERCADO_OK)
		return estado;
	oro = ee_sk_market_price(m, team, recurso, vende);
	lo_que_da(m, team, recurso, vende, cost);
	paga(m, team, cost);
	if (vende)
		m->stock[team][EE_RESOURCE_GOLD] += oro;
	else
		m->stock[team][recurso] += (float)EE_SK_LOTE;
	precio = &m->civs->de[team].poderes.precio[recurso];
	*precio += vende ? -PRECIO_PASO : PRECIO_PASO;
	*precio = fminf(fmaxf(*precio, PRECIO_MIN), PRECIO_MAX);
	return EE_SK_MERCADO_OK;
}

static void mercado_paso(ee_sk_poderes_de *p, float dt)
{
	float paso = PRECIO_VUELVE * dt;
	int k;

	for (k = 0; k < 7; k++)
		if (p->precio[k] > PRECIO + paso)
			p->precio[k] -= paso;
		else if (p->precio[k] < PRECIO - paso)
			p->precio[k] += paso;
		else
			p->precio[k] = PRECIO;
}

/* --------------------------------------------------- fabricacion inmediata */

int ee_sk_instant_state(const ee_sk_match *m, int team, int edificio)
{
	const ee_sk_entity *e;

	if (!ee_sk_civ_power(m, team, EE_CIV_PODER_INMEDIATA) || edificio < 0 ||
		(size_t)edificio >= m->n_entities)
		return EE_SK_INMEDIATA_NO;
	e = &m->entities[edificio];
	if (e->team != team || !e->building || !ee_sk_produces(e) || !ee_sk_trains_any(m, e->type_id))
		return EE_SK_INMEDIATA_NO;
	return m->time < EE_SK_INMEDIATA_DESDE ? EE_SK_INMEDIATA_PRONTO : EE_SK_INMEDIATA_OK;
}

int ee_sk_set_instant(ee_sk_match *m, int team, int edificio, int pone)
{
	int estado = ee_sk_instant_state(m, team, edificio);
	size_t i;

	if (estado == EE_SK_INMEDIATA_NO || (pone && estado != EE_SK_INMEDIATA_OK))
		return estado;
	if (pone && !m->entities[edificio].inmediata) {
		for (i = 0; i < m->n_entities; i++)
			if (m->entities[i].team == team)
				m->entities[i].inmediata = 0;
		cierra_cola(m, edificio);
	}
	m->entities[edificio].inmediata = pone != 0;
	return EE_SK_INMEDIATA_OK;
}

/* -------------------------------------------------------------- bundeswehr */

#define TEC_ALISTA 9094u /* trae el precio, las epocas y en que se convierten */

int ee_sk_enlist_state(const ee_sk_match *m, int team, float cost[7])
{
	const ee_tech_node *node = m->techtree ? ee_techtree_get(m->techtree, TEC_ALISTA) : NULL;
	float hay[7];
	int i;

	if (!node || !ee_sk_civ_power(m, team, EE_CIV_PODER_BUNDESWEHR))
		return EE_SK_ALISTA_NO;
	for (i = 0; i < 7; i++)
		hay[i] = (float)node->cost[i];
	if (cost)
		memcpy(cost, hay, sizeof hay);
	if (m->epoch[team] < node->start_epoch || m->epoch[team] > node->end_epoch)
		return EE_SK_ALISTA_EPOCA;
	return puede_pagar(m, team, hay) ? EE_SK_ALISTA_OK : EE_SK_ALISTA_FALTA;
}

/* Deja lo que estuviera haciendo, y lo que llevara. */
static void suelta_todo(ee_sk_entity *e)
{
	e->state = EE_SK_IDLE;
	e->modo = EE_SK_MODO_DERECHO;
	e->target = e->pendiente = e->source = e->build_site = -1;
	e->carga = 0.0f;
	e->de_vuelta = 0;
	e->ruta_meta = 0;
	e->goal_x = e->x;
	e->goal_y = e->y;
}

int ee_sk_order_enlist(ee_sk_match *m, int team, const int *sel, size_t n)
{
	const ee_tech_node *node;
	const ee_tech_effect *efecto = NULL;
	float cost[7];
	uint32_t k;
	size_t i;
	int van = 0;

	if (ee_sk_enlist_state(m, team, cost) != EE_SK_ALISTA_OK)
		return 0;
	node = ee_techtree_get(m->techtree, TEC_ALISTA);
	for (k = 0; k < node->n_effects && !efecto; k++)
		if (node->effects[k].type == EE_EFFECT_CONVERT && node->effects[k].target)
			efecto = &node->effects[k];
	for (i = 0; efecto && i < n && puede_pagar(m, team, cost); i++) {
		ee_sk_entity *e;

		if (sel[i] < 0 || (size_t)sel[i] >= m->n_entities)
			continue;
		e = &m->entities[sel[i]];
		if (!e->alive || e->team != team || ee_sk_aboard(e) || !ee_economy_in_set(m->economy,
			efecto->set, ee_economy_get(m->economy, e->type_id)))
			continue;
		paga(m, team, cost);
		suelta_todo(e);
		cambia_de_tipo(m, sel[i], ee_sk_current(m, team, efecto->target));
		van++;
	}
	return van;
}

/* -------------------------------------------------------------- fanatismo */

#define A_PIE 157u /* conjunto de dbunitset.dat: los que van a pie, tambien los que no pelean */

int ee_sk_can_fanatic(const ee_sk_match *m, const ee_sk_entity *e)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, e->type_id) : NULL;

	return o && e->alive && !e->building && !ee_sk_aboard(e) && !(e->fanatico > 0.0f) &&
		e->hp > EE_SK_FANATICO_VIDA * e->max_hp && o->attack > 0.0f &&
		!ee_sk_is_builder(m, e) && !es_religioso(m, e->type_id) &&
		ee_economy_in_set(m->economy, A_PIE, o) &&
		ee_sk_civ_power(m, e->team, EE_CIV_PODER_FANATISMO) != NULL;
}

int ee_sk_order_fanatic(ee_sk_match *m, int team, const int *sel, size_t n)
{
	size_t i;
	int van = 0;

	for (i = 0; i < n; i++) {
		ee_sk_entity *e;

		if (sel[i] < 0 || (size_t)sel[i] >= m->n_entities)
			continue;
		e = &m->entities[sel[i]];
		if (e->team != team || !ee_sk_can_fanatic(m, e))
			continue;
		e->hp -= EE_SK_FANATICO_VIDA * e->max_hp;
		e->fanatico = EE_SK_FANATICO_DURA;
		van++;
	}
	return van;
}

/* ------------------------------------------------------ poder de cada unidad */

/* [d] +904 y +908 de dbobjects.dat en los arqueros ardientes, y +220 de dbcalamity.dat */
#define PODER 100.0f
#define PODER_RECARGA 4.0f
#define FLECHA_COSTE 50.0f

/* [d] los tres arqueros que tienen version ardiente, y ella (726, 729 y 733), que solo cambia
 * en el poder y en la flecha: por eso aqui no hay que cambiarlos de tipo */
static int es_arquero(uint32_t type_id)
{
	return type_id == 10 || type_id == 15 || type_id == 17 || type_id == 726 ||
		type_id == 729 || type_id == 733;
}

float ee_sk_civ_power_max(const ee_sk_match *m, int team, uint32_t type_id)
{
	return type_id == EE_SK_SAS_ID || type_id == EE_SK_NINJA_ID || (es_arquero(type_id) &&
		ee_sk_civ_power(m, team, EE_CIV_PODER_FLECHAS)) || (type_id == EE_SK_CAPITAL_ID &&
		ee_sk_civ_power(m, team, EE_CIV_PODER_OCULTACION)) ? PODER : 0.0f;
}

/* ------------------------------------------------------- flechas ardientes */

/* [d] filas 23 y 24 de dbcalamity.dat: lo que arde (+140), cada cuanto quema (+192), lo que
 * quita (+184 y +188), y hasta donde (+100) y con que probabilidad (+104) se contagia */
#define ARDE_SET 83u
#define ARDE_CONTAGIO 4.3f
#define ARDE_CONTAGIA 50u /* de cada mil, en cada golpe */
static const struct {
	float dura, cada;
	unsigned minimo, maximo;
} arde[2] = { { 70.0f, 4.0f, 5, 10 }, { 35.0f, 2.0f, 10, 30 } };

/* Azar que solo depende del momento y de quien: no hay nada que guardar. */
static unsigned azar(const ee_sk_match *m, int indice, unsigned sal, unsigned cuantos)
{
	uint32_t h = (uint32_t)m->ticks * 2654435761u ^ ((uint32_t)indice + 1u) * 2246822519u ^
		sal * 3266489917u;

	h ^= h >> 15;
	h *= 2246822519u;
	h ^= h >> 13;
	h *= 3266489917u;
	h ^= h >> 16;
	return h % cuantos;
}

static int puede_arder(const ee_sk_match *m, const ee_sk_entity *o)
{
	return o->alive && !(o->fuego > 0.0f) && m->economy &&
		ee_economy_in_set(m->economy, ARDE_SET, ee_economy_get(m->economy, o->type_id));
}

static void enciende(ee_sk_entity *o, int team, int ajeno)
{
	o->fuego = arde[ajeno].dura;
	o->fuego_golpe = arde[ajeno].cada;
	o->fuego_de = team + 1;
	o->fuego_ajeno = ajeno;
}

void prende(ee_sk_match *m, ee_sk_entity *e, int objetivo)
{
	ee_sk_entity *o = &m->entities[objetivo];

	if (e->poder < FLECHA_COSTE || !(ee_sk_civ_power_max(m, e->team, e->type_id) > 0.0f) ||
		!es_arquero(e->type_id) || !puede_arder(m, o))
		return;
	e->poder -= FLECHA_COSTE;
	enciende(o, e->team, 0);
}

/* El mas cercano de los que no son de quien lo prendio ni de sus aliados, o -1. */
static int al_que_se_contagia(const ee_sk_match *m, int indice)
{
	const ee_sk_entity *o = &m->entities[indice];
	float menos = ARDE_CONTAGIO * EE_SK_CELDA_JUEGO;
	int mejor = -1;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *v = &m->entities[i];
		float d;

		if ((int)i == indice || !ee_sk_enemigos(m, o->fuego_de - 1, v->team) ||
			!puede_arder(m, v))
			continue;
		d = distancia(m, o, (int)i);
		if (d < menos) {
			menos = d;
			mejor = (int)i;
		}
	}
	return mejor;
}

static void fuego_paso(ee_sk_match *m, int indice, float dt)
{
	ee_sk_entity *o = &m->entities[indice];
	int ajeno = o->fuego_ajeno, vecino;

	o->fuego -= dt;
	o->fuego_golpe -= dt;
	if (!(o->fuego_golpe > 0.0f)) {
		o->fuego_golpe += arde[ajeno].cada;
		vecino = azar(m, indice, 1u, 1000u) < ARDE_CONTAGIA ? al_que_se_contagia(m, indice) : -1;
		if (vecino >= 0)
			enciende(&m->entities[vecino], o->fuego_de - 1, 1);
		dana_sin_moral(m, indice, (float)(arde[ajeno].minimo +
			azar(m, indice, 2u, arde[ajeno].maximo - arde[ajeno].minimo + 1u)));
	}
	if (!(o->fuego > 0.0f) || !o->alive) {
		o->fuego = o->fuego_golpe = 0.0f;
		o->fuego_de = o->fuego_ajeno = 0;
	}
}

/* --------------------------------------------------------------- sabotajes */

/* [d] fila 29 de dbcalamity.dat: el poder que gasta (+220), lo que tarda en estallar (+140,
 * suposicion), a que edificios (+224) y el objeto de la carga (+176), que trae el dano y el
 * radio */
#define CARGA_COSTE 50.0f
#define CARGA_TARDA 1.5f
#define CARGA_SET 101u
#define CARGA_ID 773u

/* [d] fila 28: el poder (+220), hasta donde llega (+120) y lo que dura (+140); a los mismos
 * edificios */
#define LOGICA_COSTE 75.0f
#define LOGICA_ALCANCE 7.0f
#define LOGICA_DURA 150.0f

static float coste_sabotaje(uint32_t type_id)
{
	return type_id == EE_SK_SAS_ID ? CARGA_COSTE : type_id == EE_SK_NINJA_ID ? LOGICA_COSTE : 0.0f;
}

int ee_sk_disabled(const ee_sk_entity *e)
{
	return e->apagado > 0.0f;
}

int ee_sk_sabotage_state(const ee_sk_match *m, const ee_sk_entity *e, int blanco)
{
	float coste = coste_sabotaje(e->type_id);

	if (!(coste > 0.0f) || !e->alive || ee_sk_aboard(e))
		return EE_SK_SABOTEA_NO;
	if (blanco >= 0) {
		const ee_sk_entity *o = (size_t)blanco < m->n_entities ? &m->entities[blanco] : NULL;

		if (!o || !o->alive || !o->building || !ee_sk_enemigos(m, e->team, o->team) || !m->economy ||
			!ee_economy_in_set(m->economy, CARGA_SET, ee_economy_get(m->economy, o->type_id)))
			return EE_SK_SABOTEA_BLANCO;
		if (e->type_id == EE_SK_NINJA_ID && (ee_sk_disabled(o) || o->under_construction || o->muro))
			return EE_SK_SABOTEA_BLANCO;
	}
	return e->poder < coste ? EE_SK_SABOTEA_SIN_PODER : EE_SK_SABOTEA_OK;
}

int ee_sk_order_sabotage(ee_sk_match *m, int team, const int *sel, size_t n, int blanco)
{
	size_t i;
	int van = 0;

	for (i = 0; blanco >= 0 && i < n; i++) {
		ee_sk_entity *e = quien_se_mueve(m, team, sel, i);

		if (!e || ee_sk_sabotage_state(m, e, blanco) != EE_SK_SABOTEA_OK)
			continue;
		e->state = EE_SK_SABOTAGE;
		e->modo = EE_SK_MODO_DERECHO;
		e->target = blanco;
		e->pendiente = e->build_site = -1;
		e->ruta_meta = 0;
		van++;
	}
	return van;
}

void sabotea(ee_sk_match *m, ee_sk_entity *e, float speed, float dt)
{
	ee_sk_entity *o = e->target >= 0 && (size_t)e->target < m->n_entities ?
		&m->entities[e->target] : NULL;
	int paso;

	if (!o || ee_sk_sabotage_state(m, e, e->target) != EE_SK_SABOTEA_OK) {
		acaba_marcha(e);
		return;
	}
	if (e->type_id == EE_SK_NINJA_ID && distancia(m, e, e->target) <= LOGICA_ALCANCE * EE_SK_CELDA_JUEGO) {
		gira(e, o->x - e->x, o->y - e->y);
		e->poder -= LOGICA_COSTE;
		o->apagado = LOGICA_DURA;
		delata(m, e, o->team);
		acaba_marcha(e);
		return;
	}
	paso = va_a_edificio(m, e, e->target, speed, dt);
	if (paso == EE_SK_PASO_SIGUE)
		return;
	/* con otra carga ya puesta, espera a que estalle */
	if (paso == EE_SK_PASO_LLEGA && o->bomba > 0.0f)
		return;
	if (paso == EE_SK_PASO_LLEGA && e->type_id == EE_SK_SAS_ID) {
		gira(e, o->x - e->x, o->y - e->y);
		e->poder -= CARGA_COSTE;
		o->bomba = CARGA_TARDA;
		o->bomba_de = e->team + 1;
		delata(m, e, o->team);
	}
	acaba_marcha(e);
}

static void bomba_paso(ee_sk_match *m, int indice, float dt)
{
	ee_sk_entity *o = &m->entities[indice], carga;
	const ee_economy_object *a;

	o->bomba -= dt;
	if (o->bomba > 0.0f)
		return;
	a = ee_economy_get(m->economy, CARGA_ID);
	memset(&carga, 0, sizeof carga);
	carga.type_id = CARGA_ID;
	carga.team = o->bomba_de - 1;
	carga.x = o->x;
	carga.y = o->y;
	o->bomba = 0.0f;
	o->bomba_de = 0;
	if (a) /* de un golpe */
		dispara(m, &carga, indice, a->attack, 1.0f);
}

/* ------------------------------------------------------------- ocultacion */

/* [d] fila 31 de dbcalamity.dat: lo que gasta (+220) y lo que dura (+140); fila 46 de
 * dbareaeffect.dat: hasta donde (+156). El conjunto de las dos es el 81, sin filtro: todo. La tecnologia 1087 le da 3 de poder por segundo. */
#define TAPA_RADIO 10.0f
#define TAPA_RECARGA 3.0f

float ee_sk_cloak_radius(const ee_sk_match *m, uint32_t type_id)
{
	return type_id == EE_SK_CAPITAL_ID ?
		ee_zonas_radio(TAPA_RADIO, lado_huella(m, type_id)) * EE_SK_CELDA_JUEGO : 0.0f;
}

int ee_sk_cloak_state(const ee_sk_match *m, int team, int edificio)
{
	const ee_sk_entity *e;

	if (!ee_sk_civ_power(m, team, EE_CIV_PODER_OCULTACION) || edificio < 0 ||
		(size_t)edificio >= m->n_entities)
		return EE_SK_TAPA_NO;
	e = &m->entities[edificio];
	if (!e->alive || e->team != team || e->type_id != EE_SK_CAPITAL_ID || e->under_construction ||
		ee_sk_disabled(e))
		return EE_SK_TAPA_NO;
	if (e->tapa > 0.0f)
		return EE_SK_TAPA_YA;
	return e->poder < EE_SK_TAPA_COSTE ? EE_SK_TAPA_SIN_PODER : EE_SK_TAPA_OK;
}

int ee_sk_order_cloak(ee_sk_match *m, int team, int edificio)
{
	int estado = ee_sk_cloak_state(m, team, edificio);
	ee_sk_entity *e;
	float dx, dy, r;
	size_t i;

	if (estado != EE_SK_TAPA_OK)
		return estado;
	e = &m->entities[edificio];
	e->poder -= EE_SK_TAPA_COSTE;
	e->tapa = EE_SK_TAPA_DURA;
	r = 2.0f * ee_sk_cloak_radius(m, e->type_id);
	for (i = 0; i < m->n_entities; i++) {
		dx = m->entities[i].x - e->x;
		dy = m->entities[i].y - e->y;
		if (ee_sk_cloak_state(m, team, (int)i) == EE_SK_TAPA_OK && dx * dx + dy * dy <= r * r)
			(void)ee_sk_order_cloak(m, team, (int)i);
	}
	return EE_SK_TAPA_OK;
}

static void tapa_paso(ee_sk_match *m, float dt)
{
	size_t i, j;
	int k, alguno = 0;

	for (k = 0; k < m->n_jugadores; k++)
		alguno |= ee_sk_civ_power(m, k, EE_CIV_PODER_OCULTACION) != NULL;
	if (!alguno)
		return;
	for (i = 0; i < m->n_entities; i++)
		m->entities[i].tapado = 0;
	for (i = 0; i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];
		float r;

		if (!e->alive || !(e->tapa > 0.0f))
			continue;
		e->tapa = ee_sk_disabled(e) ? 0.0f : fmaxf(e->tapa - dt, 0.0f);
		if (!(e->tapa > 0.0f))
			continue;
		r = ee_sk_cloak_radius(m, e->type_id);
		for (j = 0; j < m->n_entities; j++) {
			ee_sk_entity *o = &m->entities[j];
			float dx = o->x - e->x, dy = o->y - e->y;

			if (o->alive && !o->tapado && dx * dx + dy * dy <= r * r &&
				(o->team == e->team || ee_sk_aliados(m, e->team, o->team)))
				o->tapado = 1;
		}
	}
}

/* --------------------------------------------------------- base de misiles */

#define ICBM_RECARGA 30.0f /* segundos entre uno y otro, segun la guia; los datos traen 0 */

int tipo_icbm(const ee_sk_match *m, const ee_sk_entity *e, ee_misil_tipo *t)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, e->type_id) : NULL;
	const ee_economy_object *p = o ? ee_economy_get(m->economy, EE_SK_ICBM_ID) : NULL;

	if (!p || !e->alive || !e->building || e->under_construction || e->misiles <= 0 ||
		ee_sk_disabled(e))
		return 0;
	if (t) {
		memset(t, 0, sizeof *t);
		t->lanzador = e->type_id;
		t->proyectil = EE_SK_ICBM_ID;
		t->alcance = o->attack_range * EE_SK_CELDA_JUEGO;
		t->radio = o->blast_radius * EE_SK_CELDA_JUEGO;
		t->recarga = ICBM_RECARGA;
		t->velocidad = p->velocity * EE_SK_VELOCIDAD;
		t->golpe = o->attack;
	}
	return 1;
}

/* La mas cercana de las que pueden con ese misil ahora, o -1. */
static int bateria_para(const ee_sk_match *m, const ee_misil *q, const ee_economy_object *p, float x,
		float y)
{
	float mejor_d = 0.0f;
	int mejor = -1;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		const ee_economy_object *o = ee_economy_get(m->economy, e->type_id);
		float dx = e->x - x, dy = e->y - y, d = dx * dx + dy * dy, r;

		if (!e->alive || !o || !(o->attack > 0.0f) || e->under_construction || ee_sk_aboard(e) ||
			ee_sk_disabled(e) || e->recarga > 0.0f || !ee_sk_enemigos(m, e->team, q->jugador) ||
			!ee_misil_interceptable(m->economy, o, p))
			continue;
		r = o->attack_range * EE_SK_CELDA_JUEGO;
		if (d > r * r || (mejor >= 0 && d >= mejor_d))
			continue;
		mejor = (int)i;
		mejor_d = d;
	}
	return mejor;
}

void derriba_misiles(ee_sk_match *m)
{
	size_t i, quedan = 0;

	for (i = 0; i < m->misiles.n; i++) {
		const ee_misil *q = &m->misiles.lista[i];
		const ee_economy_object *p = ee_economy_get(m->economy, q->tipo.proyectil);
		float x, y, z, dir[3];
		int quien = -1;

		if (p && p->family == EE_FAMILIA_ICBM) {
			ee_misil_donde(q, &x, &y, &z, dir);
			quien = bateria_para(m, q, p, x, y);
		}
		if (quien >= 0) {
			ee_sk_entity *e = &m->entities[quien];

			e->recarga = ee_economy_get(m->economy, e->type_id)->attack_period;
			gira(e, x - e->x, y - e->y);
			continue;
		}
		m->misiles.lista[quedan++] = m->misiles.lista[i];
	}
	m->misiles.n = quedan;
}

/* ----------------------------------------------------------- paracaidistas */

#define MARINE 31u /* la infanteria que lleva, o la mejora que tenga el jugador (suposicion) */
#define SOBRE_LA_ZONA 1.0f /* celdas a las que ya esta encima */

/* Un avion de paracaidistas. Puede cambiar de sitio las entidades: no guardar punteros. */
static void paracaidas(ee_sk_match *m, int indice, float dt)
{
	ee_sk_entity *e = &m->entities[indice];
	int team = e->team, k, nuevo;
	float x = e->x, y = e->y, dx = e->goal_x - x, dy = e->goal_y - y;
	uint32_t tipo = ee_sk_current(m, team, MARINE);

	if (e->altura <= 0.0f) {
		const ee_sk_entity *b = e->base >= 0 ? &m->entities[e->base] : NULL;

		if (b && b->alive && b->reunion && e->state == EE_SK_IDLE) {
			e->state = EE_SK_MOVE;
			e->modo = EE_SK_MODO_DERECHO;
			e->goal_x = b->reunion_x;
			e->goal_y = b->reunion_y;
		}
		return;
	}
	if (e->combustible > dt && (e->state != EE_SK_MOVE ||
		dx * dx + dy * dy > SOBRE_LA_ZONA * SOBRE_LA_ZONA))
		return;
	derriba(e);
	for (k = 0; k < EE_SK_PARACAIDISTAS; k++) {
		float gx, gy;

		formacion(x, y, (size_t)k, EE_SK_PARACAIDISTAS, EE_SK_FORMACION, &gx, &gy);
		nuevo = ee_sk_spawn_object(m, tipo, team, limita(gx, m->width), limita(gy, m->height), 0);
		if (nuevo < 0)
			return;
		e = &m->entities[nuevo];
		if (m->caminos && !ee_paths_zone(m->caminos, clase_de(m, e), celda_en(m, e->x, e->y)))
			(void)la_mas_cercana(m, clase_de(m, e), 0, EE_SK_RADIO_LIBRE, e->x, e->y, &e->x, &e->y);
		e->goal_x = e->x;
		e->goal_y = e->y;
	}
}

/* -------------------------------------------------------------- adaptacion */

#define EE_SK_PODERES 23u /* del 38 al 60 */
#define ADAPTA_EPOCA 2u   /* desde la III, segun la guia */

/* Investiga la fila del arbol que abre lo que da ese poder. */
static void activa_poder(ee_sk_match *m, int team, uint32_t numero, int convertir)
{
	/* los que necesitan su fila del arbol: sin ella no se ofrece lo que dan */
	static const uint32_t con_arbol[] = { EE_CIV_PODER_TORRE, EE_CIV_PODER_MERCADO, EE_CIV_PODER_SAS,
		EE_CIV_PODER_NINJA, EE_CIV_PODER_PARACAIDISTAS, EE_CIV_PODER_MISILES,
		EE_CIV_PODER_CONQUISTADORES };
	size_t i;
	const ee_civ_poder *p;

	for (i = 0; m->techtree && i < sizeof con_arbol / sizeof con_arbol[0]; i++)
		if (con_arbol[i] == numero && (p = ee_sk_civ_power(m, team, numero)) != NULL)
			aplica_poder(m, team, p->tecnologia);
	if (m->techtree && numero == EE_CIV_PODER_CRUZADOS && ee_sk_civ_power(m, team, numero))
		activa_cruzados(m, team, convertir);
}

int adaptacion_convierte(const ee_sk_match *m, int team, uint32_t type_id)
{
	return (type_id == EE_SK_SETTLEMENT_ID || type_id == EE_SK_TOWN_CENTER_ID) &&
		m->epoch[team] >= ADAPTA_EPOCA && ee_sk_civ_power(m, team, EE_CIV_PODER_ADAPTACION) != NULL;
}

unsigned ee_sk_stolen(const ee_sk_match *m, int team, uint32_t *que)
{
	const ee_sk_poderes_de *p = m && m->civs && team >= 0 && team < m->n_jugadores ?
		&m->civs->de[team].poderes : NULL;

	if (que)
		*que = p ? p->robo : 0;
	return p ? (unsigned)p->robos : 0;
}

/* Lo que tiene `otro`, no tiene `team` y puede aprovechar: con `cual` negativo, cuantos hay; si
 * no, el que hace ese numero. */
static uint32_t avance_que_falta(const ee_sk_match *m, int team, int otro, int cual)
{
	uint32_t n = 0;
	size_t i;

	for (i = 0; i < m->n_research_offers; i++) {
		const ee_tech_node *node = ee_techtree_get(m->techtree, m->research_offers[i]);

		if (!node || !ee_sk_research_done(m, otro, node->tech_id) ||
			!ee_sk_research_open(m, team, node->tech_id) ||
			ee_sk_research_done(m, team, node->tech_id) || node->start_epoch > m->epoch[team] ||
			(node->requires_tech && !ee_sk_research_done(m, team, node->requires_tech)))
			continue;
		if (cual >= 0 && n == (uint32_t)cual)
			return node->tech_id;
		n++;
	}
	return cual < 0 ? n : 0;
}

void adaptacion_roba(ee_sk_match *m, int indice, int antes)
{
	ee_sk_entity *e = &m->entities[indice];
	int team = e->team;
	ee_sk_poderes_de *p = &m->civs->de[team].poderes;
	uint32_t n, numero;

	if (!adaptacion_convierte(m, team, e->type_id) || !m->techtree)
		return;
	if (e->type_id == EE_SK_TOWN_CENTER_ID) {
		cambia_de_tipo(m, indice, EE_SK_SETTLEMENT_ID);
		e->dentro = 0;
	}
	/* primero, los poderes */
	for (n = 0; n < EE_SK_PODERES; n++) {
		numero = EE_CIV_PODER_FLECHAS + n;
		if (!ee_civ_poder_se_aplica(numero) || !ee_sk_civ_power(m, antes, numero) ||
			ee_sk_civ_power(m, team, numero))
			continue;
		p->robados |= EE_SK_BIT_PODER(numero);
		p->robos++;
		p->robo = numero;
		reglas_de_poderes(m);
		activa_poder(m, team, numero, 1);
		m->estorbos_cambio = 1; /* puede que ahora tenga quien nade */
		return;
	}
	n = avance_que_falta(m, team, antes, -1);
	if (!n)
		return;
	numero = avance_que_falta(m, team, antes, (int)azar(m, indice, 3u, n));
	(void)ee_sk_cancel_research(m, team, numero, NULL); /* si lo estaba investigando */
	aplica_tech(m, team, numero, 1);
	p->robos++;
	p->robo = numero;
}

/* -------------------------------------------------------------- cada partida */

void poderes_empieza(ee_sk_match *m)
{
	uint32_t n;
	int k;

	for (k = 0; m->civs && k < m->n_jugadores; k++)
		poderes_estado_inicial(&m->civs->de[k].poderes);
	reglas_de_poderes(m); /* fuera las de lo robado en la partida de antes */
	for (k = 0; m->civs && k < m->n_jugadores; k++)
		for (n = 0; n < EE_SK_PODERES; n++)
			activa_poder(m, k, EE_CIV_PODER_FLECHAS + n, 0);
}

void poderes_paso(ee_sk_match *m, float dt)
{
	size_t i;
	int k;

	if (m->civs)
		tapa_paso(m, dt);
	for (i = 0; m->civs && i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];

		if (e->alive && e->fanatico > 0.0f)
			e->fanatico = fmaxf(e->fanatico - dt, 0.0f);
		if (e->alive && e->fuego > 0.0f)
			fuego_paso(m, (int)i, dt);
		if (e->alive && e->bomba > 0.0f)
			bomba_paso(m, (int)i, dt);
		if (e->alive && e->apagado > 0.0f)
			e->apagado = fmaxf(e->apagado - dt, 0.0f);
		/* mientras tapa no reune poder: si no, podria no destaparse nunca */
		if (e->type_id == EE_SK_CAPITAL_ID && e->poder < PODER &&
			ee_sk_cloak_state(m, e->team, (int)i) % EE_SK_TAPA_SIN_PODER == EE_SK_TAPA_OK)
			e->poder = fminf(e->poder + TAPA_RECARGA * dt, PODER);
		if (e->alive && !e->building) {
			float tope = ee_sk_civ_power_max(m, e->team, e->type_id);

			if (e->poder < tope)
				e->poder = fminf(e->poder + PODER_RECARGA * dt, tope);
			if (e->type_id == EE_SK_PARACAIDISTAS_ID)
				paracaidas(m, (int)i, dt);
		}
	}
	for (k = 0; m->civs && k < m->n_jugadores; k++)
		if (ee_sk_civ_power(m, k, EE_CIV_PODER_MERCADO))
			mercado_paso(&m->civs->de[k].poderes, dt);
}
