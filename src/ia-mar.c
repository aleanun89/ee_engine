/* SPDX-License-Identifier: GPL-3.0-only */
/* El rival en el mar: donde pone los puertos, que barcos quiere y que hace con ellos. Lo llama
 * ia() de skirmish.c una vez por segundo. Todos los numeros son propios. */
#include "ia-interno.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

/* Cada cuanto vuelve a buscar sitio para un puerto o para desembarcar, en segundos: mirar todo
 * el mapa es caro. */
#define CADA_BUSQUEDA 30.0f
/* Hasta donde de la capital pone un puerto, y a cuanto del primero quiere el del comercio, en
 * celdas. */
#define LEJOS_CAPITAL 90.0f
#define LEJOS_COMERCIO 45.0f
/* Hasta donde de la capital enemiga busca playa, y cuanto se aparta de lo que dispara. */
#define PLAYA_MAXIMO 100
#define PLAYA_MARGEN 3.0f
#define RESPETO_CAPITAL 12.0f
/* Cuanto mas cerca del punto de enfrente tiene que estar otra tierra para buscar en ella antes
 * que en la suya. */
#define SOBRA 16.0f
/* Por debajo de cuanto de comida pesca, y hasta donde del puerto. */
#define COMIDA_HOLGADA 1500.0f
#define PESCA_CERCA 40.0f
#define PESQUEROS 5
#define PUERTOS 3
#define GUERRA 4
/* Un transporte vacio a mas de esto del puerto vuelve a el. */
#define VUELTA 10.0f
/* A cuantos soldados que se han quedado sin enemigo en otra tierra se va a buscar, y cada cuantos
 * segundos se intenta. */
#define VARADOS 3
#define CADA_RECOGIDA 5u
/* Segundos en los que dos salidas son la misma oleada. */
#define MISMA_OLEADA 25.0f

/* En los mapas sin agua, su mar es el espacio, con su muelle y sus naves: se cruza y se
 * desembarca igual, pero no hay ni pesca ni comercio. */
static int ia_medio(const ee_sk_match *m)
{
	return ee_sk_has_space(m) && !ee_paths_has(m->caminos, EE_PASO_AGUA) ? EE_ANDA_ESPACIO :
		EE_ANDA_MAR;
}

uint32_t ia_muelle(const ee_sk_match *m)
{
	return ia_medio(m) == EE_ANDA_ESPACIO ? EE_SK_SPACE_DOCK_ID : EE_SK_DOCK_ID;
}

static int zona_en(const ee_sk_match *m, int clase, float x, float y)
{
	return ee_paths_zone(m->caminos, clase, celda_en(m, x, y));
}

/* 1 si ahi no llega el fuego de ningun edificio enemigo. */
static int fuera_de_tiro(const ee_sk_match *m, int team, float x, float y)
{
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		float dx, dy, radio;
		ee_sk_stats stats;

		if (!e->alive || !es_rival(m, team, e->team) || !e->building || e->muro || e->under_construction ||
			!lo_conoce(m, team, e))
			continue;
		dx = e->x - x;
		dy = e->y - y;
		if (dx * dx + dy * dy > 40.0f * 40.0f)
			continue;
		ee_sk_stats_team(m, e->team, e->type_id, 1, &stats);
		radio = stats.attack > 0.0f ? stats.range + PLAYA_MARGEN : 0.0f;
		if (e->type_id == EE_SK_CAPITAL_ID && radio < RESPETO_CAPITAL)
			radio = RESPETO_CAPITAL;
		if (dx * dx + dy * dy < radio * radio)
			return 0;
	}
	return 1;
}

/* El edificio enemigo a por el que se va, de los que conoce: la capital mas cercana o, si no hay, el edificio mas
 * cercano. -1 si no queda ninguno. */
static int a_por_quien(const ee_sk_match *m, int team)
{
	const ee_sk_entity *capital = &m->entities[m->capital[team]];
	float mejor_d = 0.0f;
	int mejor = -1, es_capital = 0;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		int suya = e->type_id == EE_SK_CAPITAL_ID;
		float dx = e->x - capital->x, dy = e->y - capital->y, d = dx * dx + dy * dy;

		if (!e->alive || !es_rival(m, team, e->team) || !e->building || e->muro || suya < es_capital ||
			(mejor >= 0 && suya == es_capital && d >= mejor_d) ||
			!zona_en(m, EE_ANDA_ASALTO, e->x, e->y) || !lo_conoce(m, team, e))
			continue;
		mejor = (int)i;
		mejor_d = d;
		es_capital = suya;
	}
	return mejor;
}

/* Playa a la que se llega por ese mar y desde la que se va andando hasta (ox, oy): la mas
 * cercana a ese punto de las que quedan fuera de tiro o, si no hay ninguna, la mas lejana. 0 si no
 * se puede. */
static int busca_playa(const ee_sk_match *m, int team, int mar, float ox, float oy, float *x,
		float *y)
{
	int tierra = zona_en(m, EE_ANDA_ASALTO, ox, oy), r, i, j, hay = 0, peor = 0;
	float mejor_d = 0.0f, peor_d = 0.0f;

	/* cuadros cada vez mayores alrededor de el, mirando de cuatro en cuatro celdas */
	for (r = 4; r <= PLAYA_MAXIMO && !hay; r += 4)
		for (i = -r; i <= r; i += 4)
			for (j = -r; j <= r; j += i == -r || i == r ? 4 : 2 * r) {
				float px = ox + (float)i, py = oy + (float)j, ax, ay, tx, ty, dx, dy, d;

				if (px < 0.0f || py < 0.0f || px > m->width || py > m->height ||
					!la_mas_cercana(m, ia_medio(m), mar, 3, px, py, &ax, &ay) ||
					!la_mas_cercana(m, EE_ANDA_ASALTO, tierra, EE_SK_BAJAR_REACH - 2, ax, ay,
						&tx, &ty))
					continue;
				dx = tx - ox;
				dy = ty - oy;
				d = dx * dx + dy * dy;
				if (hay && d >= mejor_d)
					continue;
				if (!fuera_de_tiro(m, team, tx, ty)) {
					if (!hay && (!peor || d > peor_d)) {
						peor = 1;
						peor_d = d;
						*x = tx;
						*y = ty;
					}
					continue;
				}
				hay = 1;
				mejor_d = d;
				*x = tx;
				*y = ty;
			}
	return hay || peor;
}

static int conocida(const ee_sk_match *m, int team, const ee_sk_source *s)
{
	return ee_sk_seen(m, team, s->x, s->y) != EE_SIN_EXPLORAR;
}

/* 1 si en ese mar hay pesca cerca de (x, y). */
static int hay_pesca(const ee_sk_match *m, int team, int mar, float x, float y)
{
	fuentes_zona zona = fuentes_en(m, x - PESCA_CERCA, y - PESCA_CERCA, x + PESCA_CERCA,
		y + PESCA_CERCA);
	int n = 0, i;

	while ((i = fuentes_sigue(&zona)) >= 0) {
		const ee_sk_source *s = &m->sources[i];
		float dx = s->x - x, dy = s->y - y;

		n += s->object_id == EE_FISH_ID && s->remaining > 0.0f && conocida(m, team, s) &&
			dx * dx + dy * dy < PESCA_CERCA * PESCA_CERCA &&
			zona_en(m, ia_medio(m), s->x, s->y) == mar;
	}
	return n;
}

/* Sitio para el siguiente puerto: el primero, cerca de la capital y en un mar que sirva para
 * lo que se quiere; los demas, lejos de `primero` para que el comercio rinda. */
static int busca_puerto(const ee_sk_match *m, int team, const ee_sk_entity *obrero, int primero,
		const marina_ia *v, float *x, float *y)
{
	static const float pasos[] = { 0.0f, 20.0f, 40.0f, 60.0f };
	static const float hacia[8][2] = {
		{ 1.0f, 0.0f }, { 0.7f, 0.7f }, { 0.0f, 1.0f }, { -0.7f, 0.7f },
		{ -1.0f, 0.0f }, { -0.7f, -0.7f }, { 0.0f, -1.0f }, { 0.7f, -0.7f }
	};
	const ee_sk_entity *capital = &m->entities[m->capital[team]];
	int visto = 0, vale = 0, k, j;
	float mejor = 0.0f;

	for (k = 0; k < 4; k++)
		for (j = 0; j < (k ? 8 : 1); j++) {
			float sx = limita(capital->x + pasos[k] * hacia[j][0], m->width);
			float sy = limita(capital->y + pasos[k] * hacia[j][1], m->height);
			float dx, dy, d, px, py;
			int mar;

			/* sin agua cerca no hay nada que mirar */
			if (!la_mas_cercana(m, ia_medio(m), 0, 16, sx, sy, &px, &py))
				continue;
			sx = px;
			sy = py;
			if (busca_sitio(m, ia_muelle(m), 0, 8, obrero, &sx, &sy) != 0)
				continue;
			dx = sx - capital->x;
			dy = sy - capital->y;
			d = sqrtf(dx * dx + dy * dy);
			if (d > LEJOS_CAPITAL || !fuera_de_tiro(m, team, sx, sy) ||
				ee_sk_seen(m, team, sx, sy) == EE_SIN_EXPLORAR)
				continue;
			mar = zona_en(m, ia_medio(m), sx, sy);
			if (primero >= 0) {
				const ee_sk_entity *p = &m->entities[primero];
				float largo;

				if (zona_en(m, ia_medio(m), p->x, p->y) != mar)
					continue;
				largo = ee_paths_length(m->caminos, ia_medio(m), celda_en(m, p->x, p->y),
					celda_en(m, sx, sy)) * EE_SK_CELDA_JUEGO;
				if (largo < EE_COMERCIO_MINIMO + 2.0f)
					continue;
				d = 0.3f * d + fabsf(largo - LEJOS_COMERCIO);
			} else {
				float a, b;

				if (mar != visto) { /* cada mar, una vez */
					visto = mar;
					vale = !v->aislado || busca_playa(m, team, mar, v->hacia_x,
						v->hacia_y, &a, &b);
				}
				if (!vale && !hay_pesca(m, team, mar, sx, sy))
					continue;
				d += vale ? 0.0f : 1000.0f;
			}
			if (*x >= 0.0f && d >= mejor)
				continue;
			mejor = d;
			*x = sx;
			*y = sy;
		}
	return *x >= 0.0f;
}

/* El barco de guerra que mas pega y aguanta por lo que cuesta, de los que puede pagar. */
static uint32_t barco_de_guerra(const ee_sk_match *m, int team)
{
	uint32_t ids[EE_SK_ROSTER_MAX], mejor = 0;
	size_t n = ee_sk_roster_sea(m, ids, EE_SK_ROSTER_MAX), i;
	float mejor_nota = 0.0f;

	for (i = 0; i < n; i++) {
		float coste[7], gasto = 1.0f, nota;
		ee_sk_stats stats;
		int k;

		if (!ee_sk_available(m, team, ids[i]) || !ee_sk_trains(m, ia_muelle(m), ids[i]) ||
			ee_sk_team_cost(m, team, ids[i], coste) != 0)
			continue;
		ee_sk_stats_team(m, team, ids[i], 0, &stats);
		for (k = 0; k < 7 && m->stock[team][k] >= coste[k]; k++)
			gasto += coste[k];
		if (k < 7)
			continue;
		nota = stats.attack * stats.hp / gasto;
		if (nota > mejor_nota) {
			mejor_nota = nota;
			mejor = ids[i];
		}
	}
	return mejor;
}

/* Sin saber de nadie: 1 si es mas facil que este en otra tierra que en la de su capital, y
 * donde mirar. Se sabe que tierras hay, como lo saben los caminos, pero no quien esta en ellas. */
static int puede_estar_fuera(const ee_sk_match *m, int team, int casa, float *x, float *y)
{
	float ex, ey, cx, cy, fuera, dentro;

	if (!ee_sk_has_fog(m))
		return 0;
	enfrente(m, team, &ex, &ey);
	if (por_explorar_en(m, team, EE_ANDA_ASALTO, casa, 1, ex, ey, x, y) < 0)
		return 0;
	if (por_explorar_en(m, team, EE_ANDA_ASALTO, casa, 0, ex, ey, &cx, &cy) != EE_SIN_EXPLORAR)
		return 1; /* en la suya ya ha mirado */
	fuera = (*x - ex) * (*x - ex) + (*y - ey) * (*y - ey);
	dentro = (cx - ex) * (cx - ex) + (cy - ey) * (cy - ey);
	return fuera + SOBRA * SOBRA < dentro;
}

/* 1 si ese puerto de un aliado sirve para hacer ruta desde `primero`. */
static int puerto_aliado(const ee_sk_match *m, int team, int primero, int i)
{
	const ee_sk_entity *p = &m->entities[primero], *e = &m->entities[i];
	float dx = e->x - p->x, dy = e->y - p->y;

	return e->alive && e->team != team && e->type_id == EE_SK_DOCK_ID && !e->under_construction &&
		ee_sk_trade_allowed(m, team, e->team) &&
		/* por agua nunca hay menos que en linea recta */
		dx * dx + dy * dy > (EE_COMERCIO_MINIMO + 1.0f) * (EE_COMERCIO_MINIMO + 1.0f) &&
		zona_en(m, ia_medio(m), e->x, e->y) == zona_en(m, ia_medio(m), p->x, p->y);
}

/* De los submarinos y los portaaviones se ocupa ia-flota.c. */
static int de_astillero(const ee_sk_match *m, uint32_t tipo)
{
	return !ee_sk_trains(m, ia_muelle(m), tipo) && ee_sk_trains(m, EE_SK_SHIPYARD_ID, tipo);
}

/* 1 si conoce algo que atacar en esa tierra. */
static int sabe_de_alguien(const ee_sk_match *m, int team, int tierra)
{
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (e->alive && es_rival(m, team, e->team) && !e->muro && lo_conoce(m, team, e) &&
			zona_en(m, EE_ANDA_ASALTO, e->x, e->y) == tierra)
			return 1;
	}
	return 0;
}

/* La otra tierra en la que ese soldado no tiene nada que hacer, o 0. */
static int tierra_de_varado(const ee_sk_match *m, int team, const ee_sk_entity *e, int casa)
{
	int tierra;

	if (!e->alive || e->team != team || e->building || e->aire || e->a_bordo ||
		(e->state != EE_SK_IDLE && e->state != EE_SK_MOVE) || ee_sk_is_vessel(m, e) ||
		ee_sk_is_builder(m, e) || ia_es_medico(m, e->type_id))
		return 0;
	tierra = zona_en(m, EE_ANDA_ASALTO, e->x, e->y);
	return tierra != casa ? tierra : 0;
}

/* Cuenta los que se han quedado en otra tierra en la que ya no hay nadie ni nada por ver. De una
 * en una: la primera que tenga bastantes. */
static void cuenta_varados(const ee_sk_match *m, int team, int casa, marina_ia *v)
{
	int vistas[8], n = 0, k;
	size_t i, j;
	float x, y;

	for (i = 0; i < m->n_entities && n < 8; i++) {
		int tierra = tierra_de_varado(m, team, &m->entities[i], casa), cuantos = 0;

		for (k = 0; k < n && vistas[k] != tierra; k++)
			;
		if (!tierra || k < n)
			continue;
		vistas[n++] = tierra;
		for (j = i; j < m->n_entities; j++)
			cuantos += tierra_de_varado(m, team, &m->entities[j], casa) == tierra;
		if (cuantos < VARADOS || sabe_de_alguien(m, team, tierra) || por_explorar_en(m, team,
			EE_ANDA_ASALTO, tierra, 0, m->entities[i].x, m->entities[i].y, &x, &y) ==
			EE_SIN_EXPLORAR)
			continue;
		v->varados = cuantos;
		v->tierra = tierra;
		return;
	}
}

void ia_mar_mira(ee_sk_match *m, int team, const int *falta, int oleada, int guia, marina_ia *v)
{
	const ee_sk_entity *capital = &m->entities[m->capital[team]];
	int casa = zona_en(m, EE_ANDA_ASALTO, capital->x, capital->y);
	const ee_caracter *c = ee_caracter_de(m->ia[team].caracter);
	int rutas, barcos;
	int objetivo, faltan = 0, puertos = 0, plazas = 0, quiere = 0, k;
	int vacio = m->caminos && ia_medio(m) == EE_ANDA_ESPACIO;
	uint32_t transporte = ee_sk_current(m, team, vacio ? EE_SK_SPACE_TRANSPORT_ID : EE_SK_TRANSPORT_ID);
	uint32_t pesquero = 108u;
	const ee_economy_object *o;
	size_t i;

	memset(v, 0, sizeof *v);
	v->primero = v->objetivo = -1;
	if (!m->caminos || !m->economy || !m->suelo || !ee_economy_get(m->economy, ia_muelle(m)))
		return;
	o = ee_economy_get(m->economy, transporte);
	plazas = o ? (int)o->slots : 0;
	objetivo = a_por_quien(m, team);
	v->objetivo = objetivo;
	/* entre su capital y la enemiga no se va andando */
	if (objetivo >= 0) {
		v->hacia_x = m->entities[objetivo].x;
		v->hacia_y = m->entities[objetivo].y;
		v->aislado = plazas > 0 && zona_en(m, EE_ANDA_ASALTO, v->hacia_x, v->hacia_y) != casa;
	} else if (plazas > 0) {
		v->busca = v->aislado = puede_estar_fuera(m, team, casa, &v->hacia_x, &v->hacia_y);
	}
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive || e->team != team)
			continue;
		if (e->type_id == ia_muelle(m) && e->building) {
			puertos++;
			if (!e->under_construction) {
				v->terminados++;
				if (v->primero < 0)
					v->primero = (int)i;
			}
		} else if (!ee_sk_is_vessel(m, e)) {
			v->fuera += v->aislado && !e->building && !e->aire &&
				e->type_id != EE_SK_CITIZEN_ID && !ia_es_medico(m, e->type_id) &&
				(e->a_bordo || zona_en(m, EE_ANDA_ASALTO, e->x, e->y) != casa);
		} else if (ee_sk_is_merchant(e)) {
			v->mercantes++;
		} else if (ee_sk_transport_slots(m, e)) {
			v->transportes++;
		} else if (!de_astillero(m, e->type_id)) {
			*(ee_economy_fishes(e->type_id) ? &v->pesqueros : &v->guerra) += 1;
		}
	}
	for (i = 0; i < m->n_colas; i++)
		for (k = 0; m->colas[i].equipo == team && k < m->colas[i].n; k++) {
			uint32_t id = m->colas[i].tipo[k];
			const ee_economy_object *b = ee_economy_get(m->economy, id);
			const ee_sk_rule *regla = ee_sk_rule_of(m, id);

			if (!b || !regla || !regla->mar || de_astillero(m, id))
				continue;
			v->en_cola++;
			*(id == EE_SK_MERCHANT_ID ? &v->mercantes : b->slots ? &v->transportes :
				ee_economy_fishes(id) ? &v->pesqueros : &v->guerra) += 1;
		}
	for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++)
		faltan += falta[k] != 0;
	if (v->primero >= 0)
		v->pesca = hay_pesca(m, team, zona_en(m, ia_medio(m), m->entities[v->primero].x,
			m->entities[v->primero].y), m->entities[v->primero].x, m->entities[v->primero].y);

	if (v->aislado && v->primero >= 0) {
		int mar = zona_en(m, ia_medio(m), m->entities[v->primero].x, m->entities[v->primero].y);

		if (m->time >= m->ia[team].playa_hora || m->ia[team].playa_mar != mar) {
			m->ia[team].playa_hora = m->time + CADA_BUSQUEDA;
			m->ia[team].playa_mar = mar;
			if (!busca_playa(m, team, mar, v->hacia_x, v->hacia_y, &m->ia[team].playa_x,
				&m->ia[team].playa_y))
				m->ia[team].playa_x = -1.0f;
		}
		v->cruza = m->ia[team].playa_x >= 0.0f;
	}
	if (plazas > 0)
		cuenta_varados(m, team, casa, v);
	/* cuantos puertos: uno para cruzar o pescar y otro, u otros dos, para comerciar */
	if (v->aislado || faltan || v->varados)
		quiere = 1;
	if (faltan && v->terminados)
		quiere = faltan > 1 && v->terminados > 1 ? PUERTOS : 2;
	/* el que vive del comercio no espera a que le falte nada; los levanta de uno en uno */
	if (c->puertos > quiere)
		quiere = c->puertos < v->terminados + 1 ? c->puertos : v->terminados + 1;
	if (vacio)
		quiere = v->aislado && ee_sk_available(m, team, EE_SK_SPACE_DOCK_ID);
	if (v->primero >= 0)
		for (i = 0; i < m->n_entities && m->n_jugadores > 2; i++)
			v->aliados += puerto_aliado(m, team, v->primero, (int)i);
	if (guia >= 0 && puertos < quiere && puertos == v->terminados) {
		if (m->ia[team].puerto_para != puertos + 1 || m->time >= m->ia[team].puerto_hora) {
			m->ia[team].puerto_para = puertos + 1;
			m->ia[team].puerto_hora = m->time + CADA_BUSQUEDA;
			m->ia[team].puerto_x = m->ia[team].puerto_y = -1.0f;
			(void)busca_puerto(m, team, &m->entities[guia], v->primero,
				v, &m->ia[team].puerto_x, &m->ia[team].puerto_y);
		}
		v->quiere_puerto = m->ia[team].puerto_x >= 0.0f;
		v->x = m->ia[team].puerto_x;
		v->y = m->ia[team].puerto_y;
	}
	/* dos encargos por puerto */
	if (!v->terminados || v->en_cola >= 2 * v->terminados)
		return;
	rutas = v->terminados - 1 + v->aliados;
	barcos = faltan ? EE_COMERCIO_BARCOS * rutas : 0;
	if (c->mercantes > barcos)
		barcos = c->mercantes < EE_COMERCIO_BARCOS * rutas ? c->mercantes : EE_COMERCIO_BARCOS * rutas;
	/* que barco: algo de pesca, el que cruza, los que traen lo que falta, y de guerra */
	pesquero = ee_sk_current(m, team, pesquero);
	k = 2 * v->pesca < PESQUEROS ? 2 * v->pesca : PESQUEROS;
	if (m->stock[team][EE_RESOURCE_FOOD] > COMIDA_HOLGADA)
		k = 0;
	if (v->pesqueros < k && v->pesqueros < 2)
		v->barco = pesquero;
	else if ((v->cruza && v->transportes * plazas < oleada) || (v->varados && !v->transportes))
		v->barco = transporte;
	else if (v->mercantes < barcos)
		v->barco = EE_SK_MERCHANT_ID;
	else if (v->pesqueros < k)
		v->barco = pesquero;
	else if (v->cruza && v->guerra < GUERRA && v->guerra <= m->ia[team].oleada) {
		v->barco = barco_de_guerra(m, team);
		v->de_guerra = 1;
	}
	if (v->barco && !ee_sk_available(m, team, v->barco))
		v->barco = 0;
}

/* Los pesqueros parados, al banco con sitio mas cercano. */
static void manda_a_pescar(ee_sk_match *m, int team, int quien)
{
	const ee_sk_entity *e = &m->entities[quien];
	int mar = zona_en(m, ia_medio(m), e->x, e->y), mejor = -1;
	float mejor_d = 0.0f;
	size_t k;

	for (k = 0; m->fuentes && k < m->fuentes->n_peces; k++) {
		int i = m->fuentes->peces[k];
		const ee_sk_source *s = &m->sources[i];
		float dx = s->x - e->x, dy = s->y - e->y, d = dx * dx + dy * dy;

		if (s->object_id != EE_FISH_ID || !(s->remaining > 0.0f) || !conocida(m, team, s) ||
			(mejor >= 0 && d >= mejor_d) ||
			zona_en(m, ia_medio(m), s->x, s->y) != mar ||
			ee_sk_source_workers(m, i) >= ee_sk_source_slots(m, team, i))
			continue;
		mejor = i;
		mejor_d = d;
	}
	if (mejor >= 0)
		ee_sk_order_gather(m, team, &quien, 1, mejor);
}

/* Las rutas salen del primer puerto; cada mercante, a la que menos barcos tenga y, a igualdad,
 * a la de un aliado, que da mas. */
static void manda_a_comerciar(ee_sk_match *m, int team, const marina_ia *v, int quien)
{
	int mejor = -1, menos = 0;
	size_t i, k;

	for (i = 0; i < m->n_entities; i++) {
		int n = 0, ajeno;

		if (!m->entities[i].alive || (int)i == v->primero ||
			m->entities[i].type_id != EE_SK_DOCK_ID || m->entities[i].under_construction)
			continue;
		ajeno = m->entities[i].team != team;
		if (ajeno && !puerto_aliado(m, team, v->primero, (int)i))
			continue;
		for (k = 0; k < m->n_entities; k++)
			n += m->entities[k].alive && m->entities[k].state == EE_SK_TRADE &&
				(!ajeno || m->entities[k].team == team) && m->entities[k].puerto[1] == (int)i;
		n = 2 * n - ajeno;
		if (mejor < 0 || n < menos) {
			mejor = (int)i;
			menos = n;
		}
	}
	if (mejor < 0)
		return;
	m->entities[quien].puerto[0] = v->primero;
	(void)ee_sk_order_trade(m, team, &quien, 1, mejor, NULL);
}

/* Reparte lo que traen los mercantes entre lo que falta, empezando por lo que menos hay. El que
 * vive del comercio, si no le falta nada, trae de lo que menos tenga. */
static void elige_mercancia(ee_sk_match *m, int team, const int *falta)
{
	float hay[7];
	size_t i;
	int r, sin_faltas = 1, comercia = ee_caracter_de(m->ia[team].caracter)->mercantes > 0;

	for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++)
		sin_faltas = sin_faltas && !falta[r];

	memcpy(hay, m->stock[team], sizeof hay);
	for (i = 0; i < m->n_entities; i++) {
		int quien = (int)i, menos = -1;

		if (!m->entities[i].alive || m->entities[i].team != team ||
			!ee_sk_is_merchant(&m->entities[i]))
			continue;
		for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++)
			if ((falta[r] || (sin_faltas && comercia)) && (menos < 0 || hay[r] < hay[menos]))
				menos = r;
		if (menos < 0)
			return;
		(void)ee_sk_order_trade_resource(m, team, &quien, 1, (uint32_t)menos);
		hay[menos] += 100.0f;
	}
}

/* Mete a los soldados parados de casa en los transportes vacios. Solo si caben tantos como
 * pide la oleada. */
static void embarca(ee_sk_match *m, int team, int oleada)
{
	const ee_sk_entity *capital = &m->entities[m->capital[team]];
	int casa = zona_en(m, EE_ANDA_ASALTO, capital->x, capital->y);
	int tropa[EE_SK_MAX_ENTITIES], n = 0, caben = 0, hechos = 0;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive || e->team != team || e->building || e->state != EE_SK_IDLE)
			continue;
		if (ee_sk_is_vessel(m, e) && ee_sk_transport_slots(m, e))
			caben += ee_sk_transport_slots(m, e) - e->dentro;
		else if (!e->aire && !ee_sk_is_vessel(m, e) && !ee_sk_is_builder(m, e) &&
			!ia_es_medico(m, e->type_id) &&
			zona_en(m, EE_ANDA_ASALTO, e->x, e->y) == casa)
			tropa[n++] = (int)i;
	}
	if (n < oleada || caben < oleada)
		return;
	for (i = 0; i < m->n_entities && hechos < n; i++)
		if (m->entities[i].alive && m->entities[i].team == team &&
			m->entities[i].state == EE_SK_IDLE && ee_sk_is_vessel(m, &m->entities[i]) &&
			ee_sk_transport_slots(m, &m->entities[i]))
			hechos += ee_sk_order_board(m, team, tropa + hechos, (size_t)(n - hechos), (int)i);
}

/* 1 si queda alguien camino de ese transporte. */
static int espera_a_alguien(const ee_sk_match *m, int transporte)
{
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].state == EE_SK_BOARD &&
			m->entities[i].target == transporte)
			return 1;
	return 0;
}

/* Un transporte cargado zarpa hacia la playa, y con el los barcos de guerra parados. */
static int zarpa(ee_sk_match *m, int team, int transporte)
{
	size_t i;

	if (!ee_sk_order_unload(m, team, &transporte, 1, 0, m->ia[team].playa_x, m->ia[team].playa_y))
		return 0;
	m->entities[transporte].modo = EE_SK_MODO_ATACA;
	for (i = 0; i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];

		if (!e->alive || e->team != team || e->state != EE_SK_IDLE || !ee_sk_is_vessel(m, e) ||
			ee_economy_fishes(e->type_id) || ee_sk_is_merchant(e) || ee_sk_transport_slots(m, e) ||
			ee_sk_is_factory_ship(e))
			continue;
		e->state = EE_SK_ATTACK; /* a por lo mas cercano a lo que lleguen */
		e->target = e->pendiente = -1;
	}
	return 1;
}

/* Manda los transportes vacios a por los varados. */
static void recoge(ee_sk_match *m, int team, const marina_ia *v)
{
	const ee_sk_entity *capital = &m->entities[m->capital[team]];
	int casa = zona_en(m, EE_ANDA_ASALTO, capital->x, capital->y);
	int tropa[EE_SK_MAX_ENTITIES], n = 0, hechos = 0;
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		if (tierra_de_varado(m, team, &m->entities[i], casa) == v->tierra)
			tropa[n++] = (int)i;
	for (i = 0; i < m->n_entities && hechos < n; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (e->alive && e->team == team && e->state == EE_SK_IDLE && !e->dentro &&
			ee_sk_is_vessel(m, e) && ee_sk_transport_slots(m, e) &&
			!espera_a_alguien(m, (int)i))
			hechos += ee_sk_order_board(m, team, tropa + hechos, (size_t)(n - hechos), (int)i);
	}
}

/* Al sitio que hace mas que no ve, de los que tiene a mano. */
static void manda_a_buscar(ee_sk_match *m, int team, int quien)
{
	float x, y;

	if (por_buscar(m, &m->entities[quien], &x, &y) >= 0)
		ee_sk_order_attack_move(m, team, &quien, 1, x, y);
}

void ia_mar_actua(ee_sk_match *m, int team, const marina_ia *v, const int *falta, int en_casa,
		int oleada)
{
	int salen = 0, casa;
	size_t i;

	if (!v->terminados && !v->transportes && !v->aislado)
		return;
	casa = zona_en(m, EE_ANDA_ASALTO, m->entities[m->capital[team]].x,
		m->entities[m->capital[team]].y);
	for (i = 0; i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];

		if (!e->alive || e->team != team || e->building || e->aire || e->state != EE_SK_IDLE)
			continue;
		if (!ee_sk_is_vessel(m, e)) {
			/* los que ya estan al otro lado siguen con lo mas cercano; los de casa esperan */
			int tierra = v->aislado && !ee_sk_is_builder(m, e) &&
				!ia_es_medico(m, e->type_id) ?
				zona_en(m, EE_ANDA_ASALTO, e->x, e->y) : 0;

			if (tierra && tierra != casa) {
				/* los que han perdido la pista vuelven a buscar */
				if (ee_sk_has_fog(m) && !sabe_de_alguien(m, team, tierra)) {
					manda_a_buscar(m, team, (int)i);
					continue;
				}
				e->state = EE_SK_ATTACK;
				e->target = e->pendiente = -1;
			}
			continue;
		}
		if (ee_sk_is_merchant(e)) {
			if (v->terminados > 1 || v->aliados)
				manda_a_comerciar(m, team, v, (int)i);
			continue;
		}
		if (ee_sk_transport_slots(m, e)) {
			if (e->dentro > 0) {
				if (v->cruza && !espera_a_alguien(m, (int)i))
					salen += zarpa(m, team, (int)i);
				else if (!v->cruza && v->primero >= 0 && !espera_a_alguien(m, (int)i)) {
					/* los que ha recogido, a casa */
					int quien = (int)i;

					(void)ee_sk_order_unload(m, team, &quien, 1, 0, m->entities[v->primero].x,
						m->entities[v->primero].y);
				}
			} else if (v->primero >= 0 && !espera_a_alguien(m, (int)i)) {
				const ee_sk_entity *p = &m->entities[v->primero];
				float dx = p->x - e->x, dy = p->y - e->y;
				int quien = (int)i;

				if (dx * dx + dy * dy > VUELTA * VUELTA)
					ee_sk_order_move(m, team, &quien, 1, p->x, p->y);
			}
			continue;
		}
		if (ee_economy_fishes(e->type_id))
			manda_a_pescar(m, team, (int)i);
	}
	if (v->varados && v->primero >= 0 && ((unsigned)m->time + (unsigned)team) % CADA_RECOGIDA == 0)
		recoge(m, team, v);
	if (v->mercantes && (unsigned)m->time % 20u == 0)
		elige_mercancia(m, team, falta);
	if (salen) {
		if (m->time - m->ia[team].ataque_hora > MISMA_OLEADA || !m->ia[team].oleada)
			m->ia[team].oleada++;
		m->ia[team].atacando = 1;
		m->ia[team].ataque_epoca = m->epoch[team] + 1;
		m->ia[team].ataque_hora = m->time;
	} else if (v->cruza && en_casa >= oleada) {
		embarca(m, team, oleada);
	}
}
