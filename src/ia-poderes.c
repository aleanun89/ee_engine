/* SPDX-License-Identifier: GPL-3.0-only */
/* Lo que los jugadores automaticos hacen con el mercado y con la base de misiles, si su
 * civilizacion los tiene (o si los han robado). Las reglas estan en skirmish-poderes.c; los
 * numeros son propios (docs/RIVALES.md). Sin el poder no hacen nada. */
#include "ia-interno.h"

#include <math.h>
#include <string.h>

/* Mercado: hasta que precio compra lo que le falta; cuanto tiene que sobrarle de algo, y a
 * cuanto se lo tienen que pagar, para venderlo si necesita el oro o si no. */
#define COMPRA_HASTA 200.0f
#define SOBRA_CON_PRISA 300.0f
#define PAGAN_CON_PRISA 40.0f
#define SOBRA 1500.0f
#define PAGAN 80.0f

/* Misiles: los que tiene preparados o encargados; cada cuantos segundos busca blanco; lo que
 * tiene que quitar cada uno, en recursos; lo que cuenta una capital, que no se compra; y a
 * cuantas celdas de la explosion tiene que estar lo suyo, lo que se mueve y lo que no. */
#define PREPARADOS 2
#define CADA_BLANCO 3u
#define COMPENSA 400.0f
#define CAPITAL 2000.0f
#define APARTA 5.0f
#define APARTA_CASAS 1.0f

void ia_mercado(ee_sk_match *m, int team)
{
	const float *hay = m->stock[team], *reserva = m->ia[team].reserva;
	float oro = hay[EE_RESOURCE_GOLD] - reserva[EE_RESOURCE_GOLD], falta = 0.0f, mejor = 0.0f;
	int r, pide = -1, vende = -1, prisa;

	if (ee_sk_market(m, team) < 0)
		return;
	for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++)
		if (reserva[r] - hay[r] > falta && ee_sk_market_price(m, team, r, 0) > 0.0f &&
			ee_sk_market_price(m, team, r, 0) <= COMPRA_HASTA) {
			falta = reserva[r] - hay[r];
			pide = r;
		}
	if (pide >= 0 && oro >= ee_sk_market_price(m, team, pide, 0)) {
		(void)ee_sk_market_trade(m, team, pide, 0);
		return;
	}
	prisa = pide >= 0 || oro < 0.0f;
	for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++) {
		float sobra = hay[r] - reserva[r], pagan = ee_sk_market_price(m, team, r, 1);

		if (sobra < (float)EE_SK_LOTE + (prisa ? SOBRA_CON_PRISA : SOBRA) ||
			pagan < (prisa ? PAGAN_CON_PRISA : PAGAN) || sobra * pagan <= mejor)
			continue;
		mejor = sobra * pagan;
		vende = r;
	}
	if (vende >= 0)
		(void)ee_sk_market_trade(m, team, vende, 1);
}

/* El mercado o la base que podria levantar con lo que no aparta para otra cosa, o 0. */
uint32_t ia_edificio_de_poder(const ee_sk_match *m, int team)
{
	static const uint32_t cuales[2] = { EE_SK_MERCADO_ID, EE_SK_BASE_MISILES_ID };
	float coste[7];
	size_t i;
	int k, r;

	for (k = 0; k < 2; k++) {
		if (!ee_sk_civ_power(m, team, ee_sk_power_of(cuales[k])) || !ee_sk_available(m, team, cuales[k]) ||
			ee_sk_team_cost(m, team, cuales[k], coste) != 0)
			continue;
		for (i = 0; i < m->n_entities; i++)
			if (m->entities[i].alive && m->entities[i].team == team &&
				m->entities[i].type_id == cuales[k])
				break;
		if (i < m->n_entities)
			continue;
		for (r = 0; r < 7 && (coste[r] <= 0.0f ||
			coste[r] <= m->stock[team][r] - m->ia[team].reserva[r]); r++)
			;
		if (r == 7)
			return cuales[k];
	}
	return 0;
}

static float precio(const ee_sk_match *m, uint32_t tipo)
{
	float coste[7] = { 0 }, suma = 0.0f;
	int k;

	if (tipo == EE_SK_CAPITAL_ID)
		return CAPITAL;
	if (ee_sk_object_cost(m, tipo, coste) == 0)
		for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++)
			suma += coste[k];
	return suma;
}

/* 1 si ve ahora todo lo que alcanzaria la explosion. */
static int lo_ve_entero(const ee_sk_match *m, int team, float x, float y, float radio)
{
	int i, j;

	for (j = -1; j <= 1; j++)
		for (i = -1; i <= 1; i++) {
			float r = i && j ? 0.7f * radio : radio;
			float px = fminf(fmaxf(x + (float)i * r, 0.0f), m->width);
			float py = fminf(fmaxf(y + (float)j * r, 0.0f), m->height);

			if (ee_sk_seen(m, team, px, py) != EE_A_LA_VISTA)
				return 0;
		}
	return 1;
}

/* Lo que perderian sus rivales con un misil en (x, y), de lo que el conoce, o 0 si alcanzaria a
 * alguien a quien no debe o si sabe de una bateria que lo derribaria. */
static float lo_que_vale(const ee_sk_match *m, int team, const ee_misil_tipo *t, float x, float y)
{
	const ee_economy_object *misil = ee_economy_get(m->economy, t->proyectil);
	float suma = 0.0f;
	int k, en_paz = 0;
	size_t i;

	for (i = 0; i < m->misiles.n; i++) {
		float dx = m->misiles.lista[i].x1 - x, dy = m->misiles.lista[i].y1 - y;

		if (m->misiles.lista[i].jugador == team && dx * dx + dy * dy < 4.0f * t->radio * t->radio)
			return 0.0f; /* ya va otro */
	}
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *o = &m->entities[i];
		const ee_economy_object *b = ee_economy_get(m->economy, o->type_id);
		float dx = o->x - x, dy = o->y - y, d = sqrtf(dx * dx + dy * dy), medio, dano;

		if (!o->alive || !b)
			continue;
		medio = o->building ? 0.5f * EE_SK_CELDA_JUEGO * (float)lado_huella(m, o->type_id) : 0.0f;
		if (!ee_sk_enemigos(m, team, o->team)) {
			float aparta = t->radio + (o->building ? APARTA_CASAS : APARTA) * EE_SK_CELDA_JUEGO +
				1.42f * medio;

			if (o->team != team && !ee_sk_aliados(m, team, o->team) && !lo_conoce(m, team, o))
				continue; /* de quien esta en paz solo sabe lo que ve: lo_ve_entero */
			if (d <= aparta)
				return 0.0f;
			/* ni si alguno de los suyos va hacia alli */
			dx = o->goal_x - x;
			dy = o->goal_y - y;
			if (o->team == team && !o->building && o->state != EE_SK_IDLE &&
				dx * dx + dy * dy <= aparta * aparta)
				return 0.0f;
			continue;
		}
		if (!es_rival(m, team, o->team) ||
			!(o->building ? lo_conoce(m, team, o) : ee_sk_can_see(m, team, o)))
			continue;
		if (!o->under_construction && !ee_sk_disabled(o) &&
			ee_misil_interceptable(m->economy, b, misil) &&
			d <= b->attack_range * EE_SK_CELDA_JUEGO)
			return 0.0f;
		if (d - medio > t->radio || o->muro)
			continue;
		dano = ee_misil_dano(m->economy, t, b);
		suma += precio(m, o->type_id) * (o->hp > 0.0f && dano < o->hp ? dano / o->hp : 1.0f);
	}
	for (k = 0; k < m->n_jugadores; k++)
		en_paz |= k != team && !ee_sk_enemigos(m, team, k) && !ee_sk_aliados(m, team, k) &&
			!ee_sk_eliminado(m, k);
	return en_paz && suma > 0.0f && !lo_ve_entero(m, team, x, y, t->radio) ? 0.0f : suma;
}

void ia_misiles(ee_sk_match *m, int team, int ataca)
{
	ee_misil_tipo t;
	const ee_sk_cola *cola;
	float mejor = COMPENSA, coste[7];
	int base = -1, listos, blanco = -1, r;
	size_t i;

	if (!ataca || (unsigned)m->time % CADA_BLANCO || !ee_sk_civ_power(m, team, EE_CIV_PODER_MISILES))
		return;
	/* la que mas tenga; de las vacias, la primera */
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (e->alive && e->team == team && e->type_id == EE_SK_BASE_MISILES_ID &&
			!e->under_construction && !ee_sk_disabled(e) &&
			(base < 0 || e->misiles > m->entities[base].misiles))
			base = (int)i;
	}
	if (base < 0)
		return;
	{
		ee_sk_entity llena = m->entities[base]; /* para saber hasta donde llega aunque este vacia */

		llena.misiles = 1;
		if (!tipo_icbm(m, &llena, &t))
			return;
	}
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *o = &m->entities[i];
		float vale;

		if (!o->alive || !o->building || o->muro || !es_rival(m, team, o->team) ||
			!lo_conoce(m, team, o) || ee_misil_puede(&t, ee_sk_vision(m), team, 0.0f,
			m->entities[base].x, m->entities[base].y, o->x, o->y, 0) != EE_MISIL_OK)
			continue;
		vale = lo_que_vale(m, team, &t, o->x, o->y);
		if (vale > mejor) {
			mejor = vale;
			blanco = (int)i;
		}
	}
	if (blanco < 0)
		return;
	if (m->entities[base].misiles > 0 && !(m->entities[base].recarga > 0.0f))
		(void)ee_sk_order_missile(m, team, &base, 1, m->entities[blanco].x, m->entities[blanco].y, NULL);
	cola = ee_sk_queue_of(m, base);
	listos = m->entities[base].misiles + (cola ? cola->n : 0);
	if (listos >= PREPARADOS || ee_sk_team_cost(m, team, EE_SK_ICBM_ID, coste) != 0)
		return;
	for (r = 0; r < 7; r++)
		if (coste[r] > 0.0f && coste[r] > m->stock[team][r] - m->ia[team].reserva[r])
			return;
	(void)ee_sk_queue_at(m, team, base, EE_SK_ICBM_ID);
}
