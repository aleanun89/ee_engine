/* SPDX-License-Identifier: GPL-3.0-only */
/* Escoltar a una unidad y explorar el mapa: dos marchas que no acaban en un punto fijo.
 *
 * El que escolta tiene un sitio alrededor de su protegido y va detras de el; ataca a quien se
 * acerca y no lo persigue lejos. El que explora va a lo mas cercano que no ha visto nadie de
 * los suyos, sin pararse a pelear, y al verlo busca otro sitio. */
#include <math.h>

#include "skirmish-interno.h"

/* Celdas del protegido a su primer anillo de escoltas, y a los de un barco. */
#define ESCOLTA_RADIO 1.6f
#define ESCOLTA_RADIO_MAR 4.0f
/* Cada cuantos pasos se mira si hay que cambiar de sitio. */
#define ESCOLTA_CADA 5u
#define EXPLORA_CADA 10u
/* Celdas que se aparta, para buscar, cada uno de los que exploran a la vez. */
#define EXPLORA_APARTE 24.0f
#define EXPLORA_INTENTOS 8

static const float rumbos[8][2] = {
	{ -1.0f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, -1.0f }, { 0.0f, 1.0f },
	{ -0.7f, -0.7f }, { 0.7f, 0.7f }, { 0.7f, -0.7f }, { -0.7f, 0.7f }
};

/* A quien escolta, o NULL si ya no puede. */
static const ee_sk_entity *protegido(const ee_sk_match *m, const ee_sk_entity *e)
{
	const ee_sk_entity *p;

	if (e->modo != EE_SK_MODO_ESCOLTA || e->escolta < 1 || (size_t)e->escolta > m->n_entities)
		return NULL;
	p = &m->entities[e->escolta - 1];
	return p->alive && !p->building && (p->team == e->team || ee_sk_aliados(m, p->team, e->team)) ?
		p : NULL;
}

int ee_sk_can_escort(const ee_sk_match *m, int team, int quien)
{
	const ee_sk_entity *p;

	if (!m || quien < 0 || (size_t)quien >= m->n_entities)
		return 0;
	p = &m->entities[quien];
	return p->alive && !p->building && (p->team == team || ee_sk_aliados(m, p->team, team));
}

/* 1 si `quien` va, directamente o por otros, detras de `escolta`: darian vueltas sin fin. */
static int va_detras(const ee_sk_match *m, int quien, int escolta)
{
	size_t k;

	for (k = 0; k <= m->n_entities && quien >= 0; k++) {
		if (quien == escolta)
			return 1;
		quien = protegido(m, &m->entities[quien]) ? m->entities[quien].escolta - 1 : -1;
	}
	return 0;
}

static void empieza_marcha(ee_sk_entity *e, int modo, int puesto)
{
	e->pendiente = -1;
	e->state = EE_SK_MOVE;
	e->target = -1;
	e->source = -1;
	e->modo = modo;
	e->ronda_va = 0;
	e->sin_perseguir = 0.0f;
	e->marcha_puesto = puesto;
}

static void se_para(ee_sk_entity *e)
{
	e->modo = EE_SK_MODO_DERECHO;
	e->state = EE_SK_IDLE;
	e->target = -1;
	e->escolta = 0;
	e->ronda_va = 0;
}

static void pon_destino(ee_sk_entity *e, float x, float y)
{
	e->goal_x = e->ronda[0][0] = x;
	e->goal_y = e->ronda[0][1] = y;
}

int ee_sk_order_escort(ee_sk_match *m, int team, const int *sel, size_t n, int quien)
{
	size_t i;
	int van = 0;

	if (!sel || !ee_sk_can_escort(m, team, quien))
		return 0;
	for (i = 0; i < n; i++) {
		ee_sk_entity *e = quien_se_mueve(m, team, sel, i);

		if (!e || va_detras(m, quien, sel[i]))
			continue;
		empieza_marcha(e, EE_SK_MODO_ESCOLTA, van++);
		e->escolta = quien + 1;
		pon_destino(e, e->x, e->y);
	}
	return van;
}

/* Le busca sitio por ver. `falla` si no ha podido llegar al que tenia: prueba por otro lado. */
static int busca_que_explorar(ee_sk_match *m, ee_sk_entity *e, int falla)
{
	int hacia, lejos;
	float x = 0.0f, y = 0.0f;

	e->ronda_va = falla && e->aire != EE_AIR_PLANE ? e->ronda_va + 1 : 0;
	hacia = (e->marcha_puesto + e->ronda_va) % 8;
	lejos = e->marcha_puesto || e->ronda_va;
	if (e->ronda_va > EXPLORA_INTENTOS || por_explorar_desde(m, e,
		limita(e->x + (lejos ? EXPLORA_APARTE * rumbos[hacia][0] : 0.0f), (float)m->width),
		limita(e->y + (lejos ? EXPLORA_APARTE * rumbos[hacia][1] : 0.0f), (float)m->height),
		&x, &y) != EE_SIN_EXPLORAR)
		return 0;
	pon_destino(e, x, y);
	return 1;
}

int ee_sk_order_explore(ee_sk_match *m, int team, const int *sel, size_t n)
{
	size_t i;
	int van = 0;

	if (!m || !sel || !ee_sk_has_fog(m))
		return 0;
	for (i = 0; i < n; i++) {
		ee_sk_entity *e = quien_se_mueve(m, team, sel, i);
		int puesto, vuelta;

		if (!e)
			continue;
		puesto = e->marcha_puesto;
		vuelta = e->ronda_va;
		e->marcha_puesto = van;
		if (!busca_que_explorar(m, e, 0)) { /* sigue con lo que hacia */
			e->marcha_puesto = puesto;
			e->ronda_va = vuelta;
			continue;
		}
		empieza_marcha(e, EE_SK_MODO_EXPLORA, van++);
	}
	return van;
}

int escolta_parado(const ee_sk_match *m, const ee_sk_entity *e)
{
	const ee_sk_entity *p = protegido(m, e);

	return p && p->aire == EE_AIR_PLANE && p->altura <= 0.0f;
}

static void escolta(ee_sk_match *m, ee_sk_entity *e, int toca)
{
	const ee_sk_entity *p = protegido(m, e);
	int yo = (int)(e - m->entities), hacia = e->marcha_puesto % 8;
	float radio, x, y;

	if (!p) {
		se_para(e);
		return;
	}
	/* lo que persiga, cerca de su protegido */
	e->ancla_x = p->x;
	e->ancla_y = p->y;
	if (e->aire == EE_AIR_PLANE) {
		if (e->state == EE_SK_ATTACK) {
			if (largo_exacto(e->x - p->x, e->y - p->y) < 2.0f * EE_SK_CORREA)
				return;
			e->state = EE_SK_MOVE;
			e->target = -1;
		}
		pon_destino(e, p->x, p->y);
		if (escolta_parado(m, e)) { /* los dos en tierra, hasta que vuelva a salir */
			if (e->altura <= 0.0f) {
				e->state = EE_SK_IDLE;
			} else if (ee_sk_order_land(m, e->team, &yo, 1, -1)) {
				e->modo = EE_SK_MODO_ESCOLTA;
			}
		}
		return;
	}
	if (!toca)
		return;
	radio = (ee_sk_is_vessel(m, p) || ee_sk_is_vessel(m, e) ? ESCOLTA_RADIO_MAR : ESCOLTA_RADIO) *
		(float)(1 + e->marcha_puesto / 8);
	x = limita(p->x + radio * rumbos[hacia][0], (float)m->width);
	y = limita(p->y + radio * rumbos[hacia][1], (float)m->height);
	if (fabsf(x - e->goal_x) + fabsf(y - e->goal_y) > 0.75f)
		pon_destino(e, x, y);
}

/* 1 si ya se ha visto a donde iba. Con el terreno conocido desde el principio, hay que mirarlo. */
static int ya_explorado(const ee_sk_match *m, const ee_sk_entity *e)
{
	int visto = ee_sk_seen(m, e->team, e->goal_x, e->goal_y);

	return ee_sk_fog(m) == EE_SK_MAPA_EXPLORADO ? visto == EE_A_LA_VISTA : visto != EE_SIN_EXPLORAR;
}

void marcha_sin_fin(ee_sk_match *m, ee_sk_entity *e)
{
	unsigned long turno = m->ticks + (unsigned long)(e - m->entities);

	/* un avion ataca o reposta y luego sigue; a los demas, otra orden se lo quita */
	if (e->state != EE_SK_MOVE && !(e->modo == EE_SK_MODO_ESCOLTA && e->aire == EE_AIR_PLANE &&
		e->state == EE_SK_ATTACK))
		return;
	if (e->modo == EE_SK_MODO_ESCOLTA)
		escolta(m, e, turno % ESCOLTA_CADA == 0);
	else if (e->modo == EE_SK_MODO_EXPLORA && turno % EXPLORA_CADA == 0 &&
		ya_explorado(m, e) &&
		!busca_que_explorar(m, e, 0))
		se_para(e);
}

int llega_sin_fin(ee_sk_match *m, ee_sk_entity *e)
{
	if (e->modo == EE_SK_MODO_ESCOLTA) {
		e->goal_x = e->x; /* aqui espera; si esta lejos de su sitio, lo intentara otra vez */
		e->goal_y = e->y;
		return 1;
	}
	if (e->modo != EE_SK_MODO_EXPLORA)
		return 0;
	/* hasta aqui se puede: da tiempo a que se vea y, si no, por otro lado */
	if ((m->ticks + (unsigned long)(e - m->entities)) % EXPLORA_CADA == 0 &&
		!busca_que_explorar(m, e, 1))
		se_para(e);
	return 1;
}
