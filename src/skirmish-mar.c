/* SPDX-License-Identifier: GPL-3.0-only */
/* Los transportes, de mar, aire y, en las misiones, de tierra, y los mercantes; ver
 * ee/skirmish.h. */
#include "skirmish-interno.h"

#include <math.h>
#include <stddef.h>

/* Hasta donde se busca orilla desde donde esta la gente o desde donde se pide, en celdas del
 * juego. */
#define RADIO_ORILLA 128
/* Segundos entre uno y otro al desembarcar, y los que espera quien no alcanza el barco.
 * Provisionales. */
#define ENTRE_DOS 0.3f
#define PACIENCIA 10.0f
/* Hueco entre las orillas a las que van varios transportes a la vez, en celdas. */
#define HUECO_ORILLA 2.5f
/* A esta distancia de un puerto, el mercante ya esta en el. */
#define EN_EL_PUERTO 1.0f

/* ------------------------------------------------------------- transportes */

int ee_sk_aboard(const ee_sk_entity *e)
{
	return e->a_bordo > 0 || e->ausente > 0.0f; /* el del salto en el tiempo tampoco esta */
}

/* Camiones, coches y torres de asedio. En las escaramuzas no llevan a nadie. */
static int es_carro(const ee_sk_match *m, const ee_sk_entity *e)
{
	return m->guion && !e->building && !e->aire && !ee_sk_is_vessel(m, e);
}

int ee_sk_transport_slots(const ee_sk_match *m, const ee_sk_entity *e)
{
	const ee_economy_object *o = m && m->economy ? ee_economy_get(m->economy, e->type_id) : NULL;

	/* las plazas de un portaaviones son las de sus aviones */
	return o && !ee_sk_is_factory_ship(e) && (ee_sk_is_vessel(m, e) || es_carro(m, e) ||
		e->aire == EE_AIR_HOVER || (ee_sk_is_shelter(e) && !e->under_construction)) ?
		(int)o->slots : 0;
}

int ee_sk_is_shelter(const ee_sk_entity *e)
{
	return e->building && (e->type_id == EE_SK_FORTRESS_ID || e->type_id == EE_SK_TELEPORTER_ID);
}

/* Las plazas que ocupa: las mismas que en la poblacion, asi que un jinete ocupa dos. */
static int plazas_de(const ee_sk_match *m, const ee_sk_entity *e)
{
	return poblacion_de(m, e->type_id);
}

/* Pone al dia las plazas ocupadas y devuelve cuantas unidades van dentro. */
static int cuenta_a_bordo(ee_sk_match *m, int transporte)
{
	ee_sk_entity *t = &m->entities[transporte];
	size_t i;
	int n = 0;

	t->dentro = 0;
	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].a_bordo == transporte + 1) {
			t->dentro += plazas_de(m, &m->entities[i]);
			n++;
		}
	return n;
}

/* El ultimo que entro, que es el primero en salir; o NULL. */
static ee_sk_entity *ultimo_a_bordo(ee_sk_match *m, int transporte)
{
	ee_sk_entity *ultimo = NULL;
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].a_bordo == transporte + 1 &&
			(!ultimo || m->entities[i].ronda_va > ultimo->ronda_va))
			ultimo = &m->entities[i];
	return ultimo;
}

/* 1 si es una unidad de tierra: las unicas que suben. */
static int va_por_tierra(const ee_sk_match *m, const ee_sk_entity *e)
{
	int clase = clase_de(m, e);

	return !e->building && ((clase >= EE_ANDA_TIERRA && clase < EE_ANDA_APRETADO) ||
		clase >= EE_ANDA_NADA);
}

int celda_en(const ee_sk_match *m, float x, float y)
{
	float a, b;

	al_marco(m, x, y, &a, &b);
	return ee_paths_cell(m->caminos, a, b);
}

/* Celda de esa clase y zona mas cercana a (x, y), con su centro en (cx, cy). 0 si no hay. */
int la_mas_cercana(const ee_sk_match *m, int clase, int zona, int radio, float x, float y,
		float *cx, float *cy)
{
	float a, b;
	int celda;

	al_marco(m, x, y, &a, &b);
	celda = ee_paths_near(m->caminos, clase, zona, radio, a, b);
	if (celda < 0)
		return 0;
	ee_paths_center(m->caminos, celda, &a, &b);
	del_marco(m, a, b, cx, cy);
	return 1;
}

int ee_sk_is_land(const ee_sk_match *m, float x, float y)
{
	return m && (!m->caminos ||
		ee_paths_zone(m->caminos, EE_ANDA_ASALTO, celda_en(m, x, y)) != 0);
}

/* Donde se encuentran `e` y el transporte: donde ya esta, si se alcanza desde tierra, o el agua
 * (el vacio, si es una nave) mas cercana a `e`. 0 si no hay manera. */
static int punto_de_encuentro(const ee_sk_match *m, const ee_sk_entity *e, const ee_sk_entity *t,
		float *x, float *y)
{
	int clase = clase_de(m, e), zona, mar;
	float a, b;

	*x = t->x;
	*y = t->y;
	if (!m->caminos || t->building || es_carro(m, t))
		return 1;
	zona = ee_paths_zone(m->caminos, clase, celda_en(m, e->x, e->y));
	mar = t->aire ? 0 : ee_paths_zone(m->caminos, clase_de(m, t), celda_en(m, t->x, t->y));
	if (t->state == EE_SK_IDLE &&
		la_mas_cercana(m, clase, zona, (int)EE_SK_SUBIR_REACH - 1, t->x, t->y, &a, &b))
		return 1;
	if (t->aire) { /* un helicoptero baja donde esta el pasajero */
		*x = e->x;
		*y = e->y;
		return 1;
	}
	return la_mas_cercana(m, clase_de(m, t), mar, RADIO_ORILLA, e->x, e->y, x, y);
}

int ee_sk_order_board(ee_sk_match *m, int team, const int *sel, size_t n, int transporte)
{
	ee_sk_entity *t;
	int caben, van = 0, plazas;
	float x = 0.0f, y = 0.0f;
	size_t i;

	if (!m || !sel || transporte < 0 || (size_t)transporte >= m->n_entities)
		return 0;
	t = &m->entities[transporte];
	caben = ee_sk_transport_slots(m, t) - t->dentro;
	if (!t->alive || t->team != team || caben <= 0)
		return 0;
	/* los que ya iban de camino tienen su plaza, salvo que se les mande otra vez */
	for (i = 0; i < n; i++) {
		ee_sk_entity *e = quien_se_mueve(m, team, sel, i);

		if (e && e->state == EE_SK_BOARD) {
			e->state = EE_SK_IDLE;
			e->target = -1;
		}
	}
	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].state == EE_SK_BOARD &&
			m->entities[i].target == transporte)
			caben -= plazas_de(m, &m->entities[i]);
	for (i = 0; i < n && caben > 0; i++) {
		ee_sk_entity *e = quien_se_mueve(m, team, sel, i);

		if (!e || !va_por_tierra(m, e) || e->dentro > 0 || sel[i] == transporte ||
			(ee_sk_ills(m, sel[i]) & (1u << EE_CAL_PESTE))) /* a los apestados no los suben */
			continue;
		plazas = plazas_de(m, e);
		if (plazas > caben)
			continue;
		if (!van && !punto_de_encuentro(m, e, t, &x, &y))
			return 0;
		e->state = EE_SK_BOARD;
		e->modo = EE_SK_MODO_DERECHO;
		e->target = transporte;
		e->source = -1;
		e->goal_x = x;
		e->goal_y = y;
		e->reloj = PACIENCIA;
		caben -= plazas;
		van++;
	}
	if (van && (x != t->x || y != t->y))
		ee_sk_order_move(m, team, &transporte, 1, x, y);
	return van;
}

/* Quien va hacia el transporte: sube en cuanto lo tiene a mano. */
void sube_a_bordo(ee_sk_match *m, ee_sk_entity *e, float speed, float dt)
{
	ee_sk_entity *t = e->target >= 0 && (size_t)e->target < m->n_entities ?
		&m->entities[e->target] : NULL;
	float alcance = EE_SK_SUBIR_REACH * EE_SK_CELDA_JUEGO, dx, dy;

	if (!t || !t->alive || t->team != e->team ||
		t->dentro + plazas_de(m, e) > ee_sk_transport_slots(m, t)) {
		acaba_marcha(e);
		return;
	}
	dx = t->x - e->x;
	dy = t->y - e->y;
	if (t->building ? distancia(m, e, e->target) <= EE_SK_DESCARGA :
		dx * dx + dy * dy <= alcance * alcance) {
		const ee_sk_entity *antes = ultimo_a_bordo(m, e->target);

		e->ronda_va = antes ? antes->ronda_va % (EE_SK_MAX_ENTITIES - 1) + 1 : 1;
		e->modo = EE_SK_MODO_DERECHO;
		e->a_bordo = e->target + 1;
		e->state = EE_SK_ABOARD;
		e->target = -1;
		e->selected = 0;
		e->ruta_meta = 0;
		e->cura = 0.0f;
		(void)cuenta_a_bordo(m, e->a_bordo - 1);
		lleva_a_bordo(m, e);
		return;
	}
	if (t->building) {
		if (va_a_edificio(m, e, e->target, speed, dt) == EE_SK_PASO_NO)
			acaba_marcha(e);
		return;
	}
	if (mueve(m, e, e->goal_x, e->goal_y, speed, dt) == EE_SK_PASO_SIGUE)
		return;
	if (t->state != EE_SK_IDLE)
		return; /* aun viene de camino */
	if (e->goal_x != t->x || e->goal_y != t->y) {
		e->goal_x = t->x;
		e->goal_y = t->y;
	}
	e->reloj -= dt;
	if (e->reloj <= 0.0f)
		acaba_marcha(e); /* no hay por donde */
}

/* Los de dentro van con el barco. */
void lleva_a_bordo(ee_sk_match *m, ee_sk_entity *e)
{
	const ee_sk_entity *t = &m->entities[e->a_bordo - 1];

	e->moving = 0;
	if (!t->alive) {
		derriba(e);
		return;
	}
	e->x = e->goal_x = t->x;
	e->y = e->goal_y = t->y;
}

/* El transporte se ha hundido con los que llevaba. */
void hunde_pasajeros(ee_sk_match *m, int transporte)
{
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].a_bordo == transporte + 1) {
			m->perdidas[m->entities[i].team]++;
			derriba(&m->entities[i]);
			civ_cae(m, &m->entities[i]);
		}
	m->entities[transporte].dentro = 0;
}

/* 1 si cabe en la poblacion del equipo, contando a los que se estan entrenando. */
static int cabe_en_la_poblacion(const ee_sk_match *m, const ee_sk_entity *e)
{
	return ee_sk_population(m, e->team) + ee_sk_queue_population(m, e->team) +
		plazas_de(m, e) <= ee_sk_pop_cap(m, e->team);
}

/* Salen de un edificio, del ultimo que entro al primero. Los de una fortaleza no contaban
 * para la poblacion: solo sale quien quepa, y los demas siguen dentro o, si el edificio se
 * pierde, mueren. Devuelve cuantos han salido. */
int evacua(ee_sk_match *m, int edificio, int se_pierde)
{
	ee_sk_entity *s = &m->entities[edificio], *e;
	int n = cuenta_a_bordo(m, edificio), van = 0;

	while ((e = ultimo_a_bordo(m, edificio)) != NULL) {
		if (s->type_id == EE_SK_FORTRESS_ID && !cabe_en_la_poblacion(m, e)) {
			if (!se_pierde)
				break;
			m->perdidas[e->team]++;
			derriba(e);
			civ_cae(m, e);
			e->a_bordo = 0;
			continue;
		}
		e->a_bordo = 0;
		e->ronda_va = 0;
		e->state = EE_SK_IDLE;
		e->x = s->x;
		e->y = s->y;
		sale_junto_a(m, (int)(e - m->entities), edificio, van++, n);
	}
	(void)cuenta_a_bordo(m, edificio);
	return van;
}

int ee_sk_teleport_state(const ee_sk_match *m, int team, int indice, float x, float y)
{
	const ee_sk_entity *e;

	if (!m || indice < 0 || (size_t)indice >= m->n_entities)
		return EE_SK_TELE_NO;
	e = &m->entities[indice];
	if (!e->alive || e->team != team || e->type_id != EE_SK_TELEPORTER_ID ||
		e->under_construction || ee_sk_disabled(e))
		return EE_SK_TELE_NO;
	if (e->dentro <= 0)
		return EE_SK_TELE_VACIO;
	if (e->poder < EE_SK_TELE_PODER)
		return EE_SK_TELE_SIN_PODER;
	if (!(x >= 0.0f) || !(y >= 0.0f) || x > (float)m->width || y > (float)m->height ||
		!ee_sk_is_land(m, x, y) || ee_sk_seen(m, team, x, y) == EE_SIN_EXPLORAR)
		return EE_SK_TELE_SUELO;
	return EE_SK_TELE_OK;
}

/* Todos los que lleva aparecen alrededor de (x, y), y el poder se gasta. */
static int teletransporta(ee_sk_match *m, int indice, float x, float y)
{
	ee_sk_entity *s = &m->entities[indice], *e;
	int n = cuenta_a_bordo(m, indice), van = 0, zona;

	while ((e = ultimo_a_bordo(m, indice)) != NULL) {
		e->a_bordo = 0;
		e->ronda_va = 0;
		e->state = EE_SK_IDLE;
		formacion(x, y, (size_t)van++, (size_t)n, EE_SK_FORMACION, &e->x, &e->y);
		e->x = limita(e->x, (float)m->width);
		e->y = limita(e->y, (float)m->height);
		if (m->caminos) {
			/* en la misma tierra que se pidio, y si no va por ella, donde pueda */
			zona = ee_paths_zone(m->caminos, clase_de(m, e), celda_en(m, x, y));
			(void)la_mas_cercana(m, clase_de(m, e), zona, RADIO_ORILLA, e->x, e->y, &e->x,
				&e->y);
		}
		e->goal_x = e->x;
		e->goal_y = e->y;
	}
	s->poder = 0.0f;
	(void)cuenta_a_bordo(m, indice);
	return van > 0;
}

/* El poder del teletransportador sube solo. */
void recarga_teletransportador(ee_sk_entity *e, float dt)
{
	e->poder += EE_SK_TELE_RECARGA * dt;
	if (e->poder > EE_SK_TELE_PODER)
		e->poder = EE_SK_TELE_PODER;
}

int ee_sk_order_unload(ee_sk_match *m, int team, const int *sel, size_t n, int aqui, float x,
		float y)
{
	size_t i, van = 0, puesto = 0;
	int edificios = 0;

	if (!m || !sel)
		return 0;
	for (i = 0; i < n; i++) {
		const ee_sk_entity *e = sel[i] >= 0 && (size_t)sel[i] < m->n_entities ?
			&m->entities[sel[i]] : NULL;

		if (!e || !e->alive || e->team != team || !ee_sk_is_shelter(e) || e->dentro <= 0)
			continue;
		if (aqui)
			edificios += evacua(m, sel[i], 0) > 0;
		else if (ee_sk_teleport_state(m, team, sel[i], x, y) == EE_SK_TELE_OK)
			edificios += teletransporta(m, sel[i], x, y);
	}
	for (i = 0; i < n; i++) {
		const ee_sk_entity *e = quien_se_mueve(m, team, sel, i);

		van += e && e->dentro > 0 && ee_sk_transport_slots(m, e) > 0;
	}
	for (i = 0; i < n; i++) {
		ee_sk_entity *e = quien_se_mueve(m, team, sel, i);
		float gx = x, gy = y;
		int mar;

		if (!e || e->dentro <= 0 || !ee_sk_transport_slots(m, e))
			continue;
		if (aqui) {
			gx = e->x;
			gy = e->y;
		} else {
			formacion(x, y, puesto++, van, HUECO_ORILLA, &gx, &gy);
			gx = limita(gx, m->width);
			gy = limita(gy, m->height);
		}
		e->goal_x = e->x;
		e->goal_y = e->y;
		if (m->caminos && !(aqui && es_carro(m, e))) {
			/* la tierra que se pide, o la mas cercana, y el agua mas cercana a ella */
			(void)la_mas_cercana(m, EE_ANDA_TIERRA + team, 0, RADIO_ORILLA, gx, gy, &gx, &gy);
			if (e->aire) { /* va por el aire hasta la misma tierra */
				e->goal_x = gx;
				e->goal_y = gy;
			}
			mar = e->aire ? 0 :
				ee_paths_zone(m->caminos, clase_de(m, e), celda_en(m, e->x, e->y));
			if (!e->aire)
				(void)la_mas_cercana(m, clase_de(m, e), mar, RADIO_ORILLA, gx, gy,
					&e->goal_x, &e->goal_y);
		}
		e->state = EE_SK_UNLOAD;
		e->modo = EE_SK_MODO_DERECHO;
		e->target = -1;
		e->ronda[0][0] = gx;
		e->ronda[0][1] = gy;
		e->ronda_va = 0; /* los que han bajado ya */
		e->reloj = 0.0f;
	}
	return (int)van + edificios;
}

/* Un transporte va a la orilla y los deja salir de uno en uno. Con EE_SK_MODO_ATACA, bajan
 * atacando. */
void desembarca(ee_sk_match *m, ee_sk_entity *e, float speed, float dt)
{
	float dx = e->goal_x - e->x, dy = e->goal_y - e->y, x = e->x, y = e->y;
	int quien = (int)(e - m->entities), tierra = EE_ANDA_TIERRA + e->team, zona;
	ee_sk_entity *baja = NULL;
	size_t i;

	if (dx * dx + dy * dy > 0.01f &&
		mueve(m, e, e->goal_x, e->goal_y, speed, dt) == EE_SK_PASO_SIGUE)
		return;
	e->reloj -= dt;
	if (e->dentro > 0 && e->reloj > 0.0f)
		return;
	for (i = 0; e->dentro > 0 && i < m->n_entities && !baja; i++)
		if (m->entities[i].alive && m->entities[i].a_bordo == quien + 1)
			baja = &m->entities[i];
	if (!baja) {
		e->dentro = 0;
		acaba_marcha(e);
		return;
	}
	if (m->caminos) {
		zona = ee_paths_zone(m->caminos, tierra, celda_en(m, e->ronda[0][0], e->ronda[0][1]));
		if (!(zona && la_mas_cercana(m, tierra, zona, EE_SK_BAJAR_REACH, e->x, e->y, &x, &y)) &&
			!la_mas_cercana(m, tierra, 0, EE_SK_BAJAR_REACH, e->x, e->y, &x, &y)) {
			e->modo = EE_SK_MODO_DERECHO;
			acaba_marcha(e); /* aqui no hay donde: siguen a bordo */
			return;
		}
	}
	e->reloj = ENTRE_DOS;
	baja->a_bordo = 0;
	baja->x = x;
	baja->y = y;
	/* se reparten alrededor de donde se pidio, contando a los que quedan */
	formacion(e->ronda[0][0], e->ronda[0][1], (size_t)e->ronda_va,
		(size_t)(e->ronda_va + cuenta_a_bordo(m, quien) + 1), EE_SK_FORMACION, &dx, &dy);
	baja->goal_x = limita(dx, m->width);
	baja->goal_y = limita(dy, m->height);
	baja->state = EE_SK_MOVE;
	baja->modo = e->modo;
	baja->ronda_va = 0;
	baja->ronda[0][0] = baja->goal_x;
	baja->ronda[0][1] = baja->goal_y;
	baja->sin_perseguir = 0.0f;
	e->ronda_va++;
}

/* ---------------------------------------------------------------- comercio */

int ee_sk_is_merchant(const ee_sk_entity *e)
{
	return e->type_id == EE_SK_MERCHANT_ID;
}

int ee_sk_trade_allowed(const ee_sk_match *m, int team, int dueno)
{
	return ee_alianzas_comercia(&m->alianzas, team, dueno);
}

float ee_sk_trade_multiplier(const ee_sk_match *m, int team, int dueno, float *para_el_puerto)
{
	*para_el_puerto = ee_alianzas_comercio_socio(&m->alianzas, team, dueno);
	return ee_alianzas_comercio(&m->alianzas, team, dueno);
}

uint32_t ee_sk_merchant_look(const ee_sk_match *m, int team)
{
	uint32_t casco = ee_sk_current(m, team, EE_SK_TRANSPORT_ID);

	/* los dos primeros transportes y el de la Edad del Bronce van a remo o con una vela */
	return casco == EE_SK_TRANSPORT_ID || casco == 110u || casco == 111u ?
		EE_MERCHANT_LOOK_OLD_ID : EE_MERCHANT_LOOK_NEW_ID;
}

/* 1 si el equipo puede comerciar con ese puerto o, con `propio`, si es uno de los suyos. */
static int puerto_vale(const ee_sk_match *m, int team, int i, int propio)
{
	const ee_sk_entity *o = i >= 0 && (size_t)i < m->n_entities ? &m->entities[i] : NULL;

	return o && o->alive && o->building && !o->under_construction &&
		o->type_id == EE_SK_DOCK_ID &&
		(propio ? o->team == team : ee_sk_trade_allowed(m, team, o->team));
}

static int misma_ruta(const ee_sk_entity *e, int a, int b)
{
	return (e->puerto[0] == a && e->puerto[1] == b) || (e->puerto[0] == b && e->puerto[1] == a);
}

/* EE_SK_RUTA_*: si el barco puede ir y venir entre los dos puertos, y a cuantas celdas estan
 * por agua. */
static int mira_ruta(const ee_sk_match *m, const ee_sk_entity *e, int a, int b, float *celdas)
{
	int ca, cb, zona;
	size_t i;

	*celdas = 0.0f;
	if (a < 0 || b < 0 || a == b)
		return EE_SK_RUTA_SIN_PUERTO;
	/* lo que ya ha medido otro no se vuelve a medir */
	for (i = 0; i < m->n_entities && !(*celdas > 0.0f); i++)
		if (m->entities[i].alive && ee_sk_is_merchant(&m->entities[i]) &&
			misma_ruta(&m->entities[i], a, b))
			*celdas = m->entities[i].largo;
	if (m->caminos) {
		ca = celda_en(m, m->entities[a].x, m->entities[a].y);
		cb = celda_en(m, m->entities[b].x, m->entities[b].y);
		zona = ee_paths_zone(m->caminos, EE_ANDA_MAR, ca);
		if (!zona || ee_paths_zone(m->caminos, EE_ANDA_MAR, cb) != zona ||
			ee_paths_zone(m->caminos, EE_ANDA_MAR, celda_en(m, e->x, e->y)) != zona)
			return EE_SK_RUTA_SIN_AGUA;
		if (!(*celdas > 0.0f))
			*celdas = ee_paths_length(m->caminos, EE_ANDA_MAR, ca, cb) * EE_SK_CELDA_JUEGO;
	} else if (!(*celdas > 0.0f)) {
		float dx = m->entities[a].x - m->entities[b].x, dy = m->entities[a].y - m->entities[b].y;

		*celdas = sqrtf(dx * dx + dy * dy);
	}
	return *celdas >= EE_COMERCIO_MINIMO ? EE_SK_RUTA_OK : EE_SK_RUTA_CERCA;
}

/* El puerto mas cercano al barco con el que puede hacer una ruta desde `otro` (-1: cualquiera
 * al que llegue), o -1. Con `propio`, solo los suyos. */
static int otro_puerto(const ee_sk_match *m, const ee_sk_entity *e, int otro, int propio,
		float *celdas)
{
	float hasta = -1.0f;

	/* de cerca a lejos: medir la ruta es caro y casi siempre vale la primera */
	for (;;) {
		float mejor_d = 0.0f, d, dx, dy;
		int mejor = -1;
		size_t i;

		for (i = 0; i < m->n_entities; i++) {
			if (m->entities[i].type_id != EE_SK_DOCK_ID || (int)i == otro ||
				!puerto_vale(m, e->team, (int)i, propio))
				continue;
			dx = m->entities[i].x - e->x;
			dy = m->entities[i].y - e->y;
			d = dx * dx + dy * dy;
			if (d <= hasta || (mejor >= 0 && d >= mejor_d))
				continue;
			mejor = (int)i;
			mejor_d = d;
		}
		if (mejor < 0)
			return -1;
		if (otro < 0 ? !m->caminos ||
			ee_paths_zone(m->caminos, EE_ANDA_MAR, celda_en(m, m->entities[mejor].x,
				m->entities[mejor].y)) ==
			ee_paths_zone(m->caminos, EE_ANDA_MAR, celda_en(m, e->x, e->y)) :
			mira_ruta(m, e, mejor, otro, celdas) == EE_SK_RUTA_OK)
			return mejor;
		hasta = mejor_d;
	}
}

int ee_sk_order_trade(ee_sk_match *m, int team, const int *sel, size_t n, int puerto, int *motivo)
{
	int van = 0, porque = EE_SK_RUTA_SIN_PUERTO;
	size_t i;

	if (motivo)
		*motivo = porque;
	if (!m || !sel || puerto < 0 || (size_t)puerto >= m->n_entities)
		return 0;
	for (i = 0; i < n; i++) {
		ee_sk_entity *e = quien_se_mueve(m, team, sel, i);
		int suyo, lejos = puerto;
		float celdas = 0.0f;

		if (!e || !ee_sk_is_merchant(e))
			continue;
		if (!puerto_vale(m, team, puerto, 0)) {
			porque = EE_SK_RUTA_NO_DEJA;
			break;
		}
		suyo = puerto_vale(m, team, e->puerto[0], 1) ? e->puerto[0] :
			otro_puerto(m, e, -1, 1, &celdas);
		if (suyo == puerto) /* le han senalado el suyo: con el que tenia, o con otro */
			lejos = e->puerto[1] != suyo && puerto_vale(m, team, e->puerto[1], 0) ?
				e->puerto[1] : otro_puerto(m, e, suyo, 0, &celdas);
		porque = mira_ruta(m, e, suyo, lejos, &celdas);
		if (porque != EE_SK_RUTA_OK)
			continue;
		e->puerto[0] = suyo;
		e->puerto[1] = lejos;
		e->largo = celdas;
		e->comercio_va = e->carga > 0.0f ? 0 : 1;
		e->state = EE_SK_TRADE;
		e->modo = EE_SK_MODO_DERECHO;
		e->target = -1;
		e->source = -1;
		e->reloj = 0.0f;
		van++;
	}
	if (motivo)
		*motivo = van ? EE_SK_RUTA_OK : porque;
	return van;
}

int ee_sk_order_trade_resource(ee_sk_match *m, int team, const int *sel, size_t n,
		uint32_t recurso)
{
	int van = 0;
	size_t i;

	if (!m || !sel || !(ee_comercio_por_oro(recurso) > 0.0f))
		return 0;
	for (i = 0; i < n; i++) {
		ee_sk_entity *e = quien_se_mueve(m, team, sel, i);

		if (!e || !ee_sk_is_merchant(e))
			continue;
		e->comercio_trae = recurso;
		van++;
	}
	return van;
}

/* Barcos del equipo que hacen esa ruta. */
static int barcos_en_ruta(const ee_sk_match *m, int team, int a, int b)
{
	size_t i;
	int n = 0;

	for (i = 0; i < m->n_entities; i++)
		n += m->entities[i].alive && m->entities[i].team == team &&
			m->entities[i].state == EE_SK_TRADE && misma_ruta(&m->entities[i], a, b);
	return n;
}

int ee_sk_trade_route(const ee_sk_match *m, const ee_sk_entity *e, ee_sk_ruta *out)
{
	ee_sk_stats stats;
	float parte, puerto;

	out->celdas = out->viaje = out->por_minuto = 0.0f;
	out->barcos = 0;
	if (!m || !ee_sk_is_merchant(e) || e->state != EE_SK_TRADE || e->puerto[1] < 0)
		return 0;
	ee_sk_stats_team(m, e->team, e->type_id, 0, &stats);
	parte = ee_sk_trade_multiplier(m, e->team, m->entities[e->puerto[1]].team, &puerto);
	out->celdas = e->largo;
	out->barcos = barcos_en_ruta(m, e->team, e->puerto[0], e->puerto[1]);
	out->viaje = parte * ee_comercio_viaje(e->largo, e->comercio_trae, out->barcos);
	out->por_minuto = parte * ee_comercio_por_minuto(e->largo, e->comercio_trae, out->barcos,
		stats.speed);
	return 1;
}

/* Le han tirado un puerto, el suyo si `cual` es 0: sigue con otro que valga o, si no lo hay,
 * se para donde esta con lo que lleve. */
static int rehace_ruta(ee_sk_match *m, ee_sk_entity *e, int cual)
{
	float celdas = 0.0f;
	int queda = e->puerto[!cual], nuevo;

	if (!puerto_vale(m, e->team, queda, cual != 0))
		queda = -1;
	nuevo = queda < 0 ? -1 : otro_puerto(m, e, queda, cual == 0, &celdas);
	m->rutas_cortadas[e->team]++;
	if (nuevo < 0) {
		m->ruta_corte[e->team] = EE_SK_RUTA_SIN_PUERTO;
		e->puerto[cual] = -1;
		if (queda < 0)
			e->puerto[!cual] = -1;
		acaba_marcha(e);
		return 0;
	}
	m->ruta_corte[e->team] = EE_SK_RUTA_OK;
	e->puerto[cual] = nuevo;
	e->largo = celdas;
	e->reloj = 0.0f;
	return 1;
}

/* Un paso de la ruta: al puerto lejano a cargar y al suyo a descargar. */
void comercia(ee_sk_match *m, ee_sk_entity *e, float speed, float dt)
{
	int destino, paso;

	if ((!puerto_vale(m, e->team, e->puerto[0], 1) && !rehace_ruta(m, e, 0)) ||
		(!puerto_vale(m, e->team, e->puerto[1], 0) && !rehace_ruta(m, e, 1)))
		return;
	destino = e->puerto[e->comercio_va];
	e->goal_x = m->entities[destino].x;
	e->goal_y = m->entities[destino].y;
	if (e->reloj > 0.0f) {
		e->reloj -= dt;
		if (e->reloj > 0.0f)
			return;
		if (e->comercio_va) {
			e->carga_tipo = e->comercio_trae;
			e->carga = ee_comercio_viaje(e->largo, e->comercio_trae,
				barcos_en_ruta(m, e->team, e->puerto[0], e->puerto[1]));
		} else if (e->carga > 0.0f) {
			int dueno = m->entities[e->puerto[1]].team;
			float puerto, parte = ee_sk_trade_multiplier(m, e->team, dueno, &puerto);

			m->stock[e->team][e->carga_tipo] += parte * e->carga;
			m->stock[dueno][e->carga_tipo] += puerto * e->carga;
			e->carga = 0.0f;
		}
		e->comercio_va = !e->comercio_va;
		return;
	}
	if (distancia(m, e, destino) <= EN_EL_PUERTO) {
		e->reloj = EE_COMERCIO_PARADA;
		return;
	}
	paso = mueve(m, e, e->goal_x, e->goal_y, speed, dt);
	if (paso == EE_SK_PASO_LLEGA)
		e->reloj = EE_COMERCIO_PARADA;
	else if (paso == EE_SK_PASO_NO)
		acaba_marcha(e);
}
