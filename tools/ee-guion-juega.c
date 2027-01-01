/* SPDX-License-Identifier: GPL-3.0-only */
/* ee-guion juega: una mision de campana jugada con ordenes escritas en un fichero, para comprobar
 * que se puede ganar (o perder) de verdad. Las da el jugador 1 y pasan por ee_orden_aplica, como
 * las del raton: no cambia nada mas. Las ordenes son nuestras; estan en tools/misiones.
 *
 * Una orden por linea; # empieza un comentario. Se hacen en orden y las que esperan, esperan.
 * QUIEN es ciudadanos, soldados, barcos, todos, cTIPO (de dbobjects.dat) u oOBJETO (del guion), y
 * admite :CUANTOS y, salvo los objetos, -cTIPO (menos esos). DONDE es zZONA, oOBJETO, o X,Y de la rejilla.
 *
 *   mision N              la de la lista de la campana (la primera orden)
 *   espera SEGUNDOS
 *   hasta COND...         todas: dN ha disparado, oN hay lo que pide el objeto, !oN, pob=N, cTIPO=N
 *                         terminados, RECURSO=N, epoca=N, tN investigada, tiempo=N
 *   elige QUIEN           lo que ve el guion como elegido; tambien un oOBJETO ajeno a la vista
 *   mueve | avanza QUIEN DONDE
 *   mata QUIEN oOBJETO | cTIPO | jN [SEGUNDOS]    hasta que no quede ninguno a mano, o ese rato
 *   recoge QUIEN RECURSO [DONDE]
 *   reparte RECURSO=PARTES...          los ciudadanos sin nada que hacer; los pesqueros, a pescar
 *   caza CELDAS                        y, si no hay comida tan cerca, al animal que haya
 *   mantiene QUIEN CUANTOS             entrena los que falten de un cTIPO, siempre
 *   entrena cTIPO CUANTOS
 *   construye cTIPO DONDE [QUIEN]      espera a poder pagarlo
 *   investiga N | epoca                espera a poder
 *   mejora cTIPO CUAL                  un punto de EE_MEJORA_*; espera a poder
 *   sube QUIEN DONDEOBJETO | baja QUIEN DONDE
 *   puebla QUIEN cTIPO
 *   convierte QUIEN cTIPO | oOBJETO | jN [COND]   hasta que se cumpla o no quede nadie
 *   calamidad QUIEN CUAL DONDE [COND]             EE_CAL_*, y con COND, las que hagan falta
 *   muralla QUIEN DONDE DONDE | puerta QUIEN DONDE
 *   escribe TEXTO
 *   pierde                el final esperado es la derrota
 */
#define _POSIX_C_SOURCE 200809L
#include "ee-guion.h"
#include "ee/conversion.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PALABRAS 12
#define RECURSOS 7
#define MANTIENE 16
#define PACIENCIA 1500.0f /* segundos en la misma orden: algo no va */

typedef struct {
	int numero;
	int n;
	char *palabra[PALABRAS];
} linea;

typedef struct {
	uint32_t tipo;
	int cuantos;
} encargo;

typedef struct {
	mision *w;
	ee_sk_match *m;
	linea *lineas;
	int n, va;
	float desde;            /* cuando empezo la de ahora */
	float ultima;           /* la ultima vez que se repitio */
	float partes[RECURSOS]; /* de `reparte` */
	float caza;             /* de `caza` */
	encargo mantiene[MANTIENE];
	int n_mantiene;
	int quedan;             /* de `entrena` */
	int motivo;             /* lo que contesto la ultima orden */
	int sitio;              /* EE_SK_OBRA_* de la ultima obra, y donde */
	float sitio_x, sitio_y;
	int traza;
	int sel[EE_SK_MAX_ENTITIES];
	size_t n_sel;
} jugador;

static const char *const nombre_recurso[RECURSOS] = { "", "", "comida", "madera", "piedra", "oro",
	"hierro" };

static void no_se_entiende(const jugador *p, const char *que)
{
	ee_fatal("linea %d: no se entiende '%s'", p->lineas[p->va].numero, que);
}

static int recurso_de(const char *s, size_t n)
{
	int r;

	for (r = EE_RESOURCE_FOOD; r < RECURSOS; r++)
		if (strlen(nombre_recurso[r]) == n && !strncmp(nombre_recurso[r], s, n))
			return r;
	return -1;
}

/* ------------------------------------------------------------- lectura */

static void lee_ordenes(jugador *p, const char *ruta)
{
	FILE *f = fopen(ruta, "rb");
	char texto[400];
	int numero = 0;

	if (!f)
		ee_fatal("no se puede leer '%s'", ruta);
	while (fgets(texto, sizeof texto, f)) {
		linea l;
		char *s = texto, *fin;

		numero++;
		texto[strcspn(texto, "#\r\n")] = '\0';
		memset(&l, 0, sizeof l);
		l.numero = numero;
		while (*s && l.n < PALABRAS) {
			while (*s == ' ' || *s == '\t')
				s++;
			if (!*s)
				break;
			for (fin = s; *fin && *fin != ' ' && *fin != '\t'; fin++)
				;
			/* lo que se escribe va entero */
			if (l.n == 1 && !strcmp(l.palabra[0], "escribe"))
				fin = s + strlen(s);
			if (*fin)
				*fin++ = '\0';
			l.palabra[l.n++] = ee_strdup(s);
			s = fin;
		}
		if (!l.n)
			continue;
		p->lineas = (linea *)ee_realloc(p->lineas, (size_t)(p->n + 1) * sizeof *p->lineas);
		p->lineas[p->n++] = l;
	}
	fclose(f);
}

static void olvida_ordenes(jugador *p)
{
	int i, k;

	for (i = 0; i < p->n; i++)
		for (k = 0; k < p->lineas[i].n; k++)
			free(p->lineas[i].palabra[k]);
	free(p->lineas);
}

/* -------------------------------------------------------------- elegir */

static int mia(const jugador *p, int i)
{
	const ee_sk_entity *e = &p->m->entities[i];

	return e->alive && e->team == 0 && !(e->marcas & (EE_SK_MARCA_FUERA | EE_SK_MARCA_ADORNO |
		EE_SK_MARCA_CONGELADA));
}

static int es_soldado(const jugador *p, const ee_sk_entity *e)
{
	return !e->building && !ee_sk_is_builder(p->m, e) && !ee_sk_is_ship(p->m, e) &&
		(!ee_sk_aboard(e));
}

/* Las unidades de QUIEN, en p->sel. */
static size_t busca(jugador *p, const char *quien)
{
	const char *tope = strchr(quien, ':');
	size_t max = tope ? (size_t)atoi(tope + 1) : EE_SK_MAX_ENTITIES, i;
	const char *menos = strstr(quien, "-c");
	long numero = quien[0] ? strtol(quien + 1, NULL, 10) : 0;
	uint32_t sin = menos ? (uint32_t)atoi(menos + 2) : 0;
	ee_sk_match *m = p->m;

	p->n_sel = 0;
	if (quien[0] == 'o' && numero > 0) {
		static int v[EE_SK_MAX_ENTITIES];
		size_t n;

		if ((uint32_t)numero > p->w->guion.n_objetos)
			no_se_entiende(p, quien);
		n = ee_sk_guion_busca(m, (uint32_t)numero, v, EE_SK_MAX_ENTITIES);
		for (i = 0; i < n && p->n_sel < max; i++)
			if (v[i] >= 0 && mia(p, v[i]))
				p->sel[p->n_sel++] = v[i];
		return p->n_sel;
	}
	/* si se piden unos cuantos ciudadanos, antes los que no van a una obra ni a poblar */
	for (i = 0; i < 2 * m->n_entities && p->n_sel < max; i++) {
		size_t cual = i % m->n_entities;
		const ee_sk_entity *e = &m->entities[cual];
		int vale, ocupado = tope && (e->state == EE_SK_BUILD || e->state == EE_SK_POPULATE);

		if (!mia(p, (int)cual) || ocupado != (i >= m->n_entities))
			continue;
		if (!strncmp(quien, "ciudadanos", 10))
			vale = ee_sk_is_builder(m, e);
		else if (!strncmp(quien, "soldados", 8))
			vale = es_soldado(p, e);
		else if (!strncmp(quien, "barcos", 6))
			vale = ee_sk_is_ship(m, e);
		else if (!strncmp(quien, "todos", 5))
			vale = !e->building;
		else if (quien[0] == 'c' && numero > 0)
			vale = e->type_id == (uint32_t)numero && !e->under_construction;
		else
			no_se_entiende(p, quien), vale = 0;
		if (vale && (!menos || e->type_id != sin))
			p->sel[p->n_sel++] = (int)cual;
	}
	return p->n_sel;
}

/* La primera unidad, de quien sea, que cumple un objeto del guion. -1 si no hay. */
static int una_de(jugador *p, uint32_t objeto)
{
	int v[64], mejor = -1;
	size_t n, i;

	if (!objeto || objeto > p->w->guion.n_objetos)
		no_se_entiende(p, "objeto");
	n = ee_sk_guion_busca(p->m, objeto, v, 64);
	for (i = 0; i < n && i < 64; i++)
		if (v[i] >= 0 && p->m->entities[v[i]].alive && !(p->m->entities[v[i]].marcas & EE_SK_MARCA_FUERA) &&
			mejor < 0)
			mejor = v[i];
	return mejor;
}

/* 0 si ese sitio no existe ahora. */
static int donde(jugador *p, const char *s, float *x, float *y)
{
	long numero = strtol(s + 1, NULL, 10);

	if (s[0] == 'z') {
		if (ee_sk_guion_zona(p->m, (uint32_t)numero, x, y) != 0)
			no_se_entiende(p, s);
		return 1;
	}
	if (s[0] == 'o') {
		int e = una_de(p, (uint32_t)numero);

		if (e < 0)
			return 0;
		*x = p->m->entities[e].x;
		*y = p->m->entities[e].y;
		return 1;
	}
	if (sscanf(s, "%f,%f", x, y) != 2)
		no_se_entiende(p, s);
	return 1;
}

static int cuantos_hay(const jugador *p, uint32_t tipo, int con_cola)
{
	const ee_sk_match *m = p->m;
	size_t i;
	int n = 0, k;

	for (i = 0; i < m->n_entities; i++)
		n += mia(p, (int)i) && m->entities[i].type_id == tipo && !m->entities[i].under_construction;
	for (i = 0; con_cola && i < m->n_colas; i++)
		for (k = 0; k < m->colas[i].n; k++)
			n += m->colas[i].equipo == 0 && m->colas[i].tipo[k] == tipo;
	return n;
}

/* ------------------------------------------------------------- ordenar */

static int manda(jugador *p, ee_orden o)
{
	ee_orden_resultado r;
	int hecha;

	if (ee_orden_con_elegidos(o.que)) {
		o.sel = p->sel;
		o.n = p->n_sel;
		if (!o.n)
			return 0;
	}
	if (ee_sk_guion_cine(p->m) > 0.0f) /* como en el juego */
		return 0;
	hecha = ee_orden_aplica(p->m, 0, &o, &r);
	p->motivo = r.valor;
	return hecha;
}

static int manda_a(jugador *p, int que, int a)
{
	ee_orden o = { .que = que, .a = a };

	return manda(p, o);
}

static int manda_ir(jugador *p, int que, float x, float y)
{
	ee_orden o = { .que = que, .x = x, .y = y };

	return manda(p, o);
}

/* La fuente de ese recurso mas cercana a (x, y) en la que cabe alguien, o -1. */
static int fuente_cerca(const jugador *p, int recurso, float x, float y, int en_el_agua, float *lejos)
{
	const ee_sk_match *m = p->m;
	int mejor = -1;
	size_t i;

	for (i = 0; i < m->n_sources; i++) {
		const ee_sk_source *s = &m->sources[i];
		float d = (s->x - x) * (s->x - x) + (s->y - y) * (s->y - y);

		if (s->resource_type != (uint32_t)recurso || s->remaining <= 0.0f ||
			(s->dueno > 0) || ee_sk_seen(m, 0, s->x, s->y) == 0 ||
			ee_sk_source_workers(m, (int)i) >= ee_sk_source_slots(m, 0, (int)i) ||
			ee_sk_is_land(m, s->x, s->y) == en_el_agua)
			continue;
		if (mejor < 0 || d < *lejos) {
			mejor = (int)i;
			*lejos = d;
		}
	}
	return mejor;
}

/* El animal vivo del mundo mas cercano que se haya visto, a `caza` celdas como mucho. -1 si no hay. */
static int animal_cerca(const jugador *p, float x, float y)
{
	const ee_sk_match *m = p->m;
	float lejos = p->caza * p->caza;
	int mejor = -1;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		const ee_economy_object *o = e->alive && e->team == m->guion->mundo && !(e->marcas &
			EE_SK_MARCA_FUERA) ? ee_economy_get(m->economy, e->type_id) : NULL;
		float d = (e->x - x) * (e->x - x) + (e->y - y) * (e->y - y);

		if (!o || o->family != 17u || !(o->resource_amount > 0.0f) || d >= lejos || !ee_sk_can_see(m, 0, e))
			continue;
		mejor = (int)i;
		lejos = d;
	}
	return mejor;
}

/* A los ciudadanos parados, donde mas falta haga segun `reparte`. */
static void reparte(jugador *p)
{
	ee_sk_match *m = p->m;
	float total = 0.0f, lejos;
	int van[RECURSOS] = { 0 }, n = 0, r;
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		if (mia(p, (int)i) && ee_economy_fishes(m->entities[i].type_id) && m->entities[i].state == EE_SK_IDLE &&
			(r = fuente_cerca(p, EE_RESOURCE_FOOD, m->entities[i].x, m->entities[i].y, 1, &lejos)) >= 0) {
			p->sel[0] = (int)i;
			p->n_sel = 1;
			(void)manda_a(p, EE_ORD_RECOLECTA, r);
		}

	for (r = EE_RESOURCE_FOOD; r < RECURSOS; r++)
		total += p->partes[r];
	if (total <= 0.0f)
		return;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (mia(p, (int)i) && ee_sk_is_builder(m, e) && e->state == EE_SK_GATHER && e->source >= 0 &&
			(size_t)e->source < m->n_sources) {
			van[m->sources[e->source].resource_type % RECURSOS]++;
			n++;
		}
	}
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		int mejor = -1, fuente = -1;
		float falta = 0.0f, cerca = 0.0f;

		if (!mia(p, (int)i) || !ee_sk_is_builder(m, e) || e->state != EE_SK_IDLE || ee_sk_aboard(e))
			continue;
		for (r = EE_RESOURCE_FOOD; r < RECURSOS; r++) {
			float d = 0.0f, f = p->partes[r] / total * (float)(n + 1) - (float)van[r];
			int esta;

			if (p->partes[r] <= 0.0f || (mejor >= 0 && f <= falta))
				continue;
			esta = fuente_cerca(p, r, e->x, e->y, 0, &d);
			if (esta >= 0 || (r == EE_RESOURCE_FOOD && animal_cerca(p, e->x, e->y) >= 0)) {
				mejor = r;
				fuente = esta;
				falta = f;
				cerca = d;
			}
		}
		if (mejor < 0)
			continue;
		p->sel[0] = (int)i;
		p->n_sel = 1;
		if (mejor == EE_RESOURCE_FOOD && (fuente < 0 || cerca > p->caza * p->caza)) {
			int presa = animal_cerca(p, e->x, e->y);

			if (presa >= 0)
				(void)manda_a(p, EE_ORD_ATACA, presa);
			else if (fuente >= 0)
				(void)manda_a(p, EE_ORD_RECOLECTA, fuente);
		} else {
			(void)manda_a(p, EE_ORD_RECOLECTA, fuente);
		}
		van[mejor]++;
		n++;
	}
}

static int encarga(jugador *p, uint32_t tipo)
{
	int edificio = ee_sk_least_busy(p->m, 0, tipo, NULL, 0);
	ee_orden o = { .que = EE_ORD_ENTRENA, .a = edificio, .b = (int)tipo };

	return edificio >= 0 && manda(p, o);
}

/* ----------------------------------------------------------- condiciones */

static int se_cumple(jugador *p, const char *s)
{
	const char *igual = strchr(s, '=');
	long numero = s[0] ? strtol(s + (s[0] == '!' ? 2 : 1), NULL, 10) : 0;
	float valor = igual ? strtof(igual + 1, NULL) : 0.0f;
	ee_sk_match *m = p->m;
	int r;

	if (!igual) {
		int v[1];

		if (s[0] == 'd' && (uint32_t)numero < p->w->guion.n_disparadores)
			return m->guion->disparadores[numero].disparado;
		if (s[0] == 't')
			return ee_sk_research_done(m, 0, (uint32_t)numero);
		if (s[0] == 'o' && numero > 0 && (uint32_t)numero <= p->w->guion.n_objetos)
			return ee_sk_guion_busca(m, (uint32_t)numero, v, 1) >=
				(p->w->guion.objetos[numero - 1].minimo ? p->w->guion.objetos[numero - 1].minimo : 1u);
		if (s[0] == '!' && s[1] == 'o' && numero > 0 && (uint32_t)numero <= p->w->guion.n_objetos)
			return ee_sk_guion_busca(m, (uint32_t)numero, v, 1) == 0;
		no_se_entiende(p, s);
	}
	if (!strncmp(s, "pob=", 4))
		return ee_sk_population(m, 0) >= (int)valor;
	if (!strncmp(s, "epoca=", 6))
		return m->epoch[0] + 1 >= (unsigned)valor;
	if (!strncmp(s, "tiempo=", 7))
		return m->time >= valor;
	r = recurso_de(s, (size_t)(igual - s));
	if (r >= 0)
		return m->stock[0][r] >= valor;
	if (s[0] == 'c')
		return cuantos_hay(p, (uint32_t)numero, 0) >= (int)valor;
	no_se_entiende(p, s);
	return 0;
}

/* El enemigo de esos mas cercano a los elegidos. */
static int victima(jugador *p, const char *s, int predica)
{
	ee_sk_match *m = p->m;
	long numero = strtol(s + 1, NULL, 10);
	static int v[EE_SK_MAX_ENTITIES];
	size_t n = 0, i;
	int mejor = -1;
	float lejos = 0.0f, x = 0.0f, y = 0.0f;

	for (i = 0; i < p->n_sel; i++) {
		x += m->entities[p->sel[i]].x / (float)p->n_sel;
		y += m->entities[p->sel[i]].y / (float)p->n_sel;
	}
	if (s[0] == 'o') {
		n = ee_sk_guion_busca(m, (uint32_t)numero, v, EE_SK_MAX_ENTITIES);
	} else {
		for (i = 0; i < m->n_entities; i++)
			if (s[0] == 'j' ? m->entities[i].team == (int)numero - 1 : s[0] == 'c' ?
				m->entities[i].type_id == (uint32_t)numero && m->entities[i].team != 0 : 0)
				v[n++] = (int)i;
	}
	for (i = 0; i < n; i++) {
		const ee_sk_entity *e = v[i] >= 0 ? &m->entities[v[i]] : NULL;
		float d;

		if (!e || !e->alive || e->marcas & (EE_SK_MARCA_FUERA | EE_SK_MARCA_ADORNO) || ee_sk_aboard(e) ||
			(e->muro && s[0] == 'j') || (predica && p->n_sel &&
			ee_sk_convert_state(m, p->sel[0], v[i]) != EE_CONV_SE_PUEDE))
			continue;
		d = (e->x - x) * (e->x - x) + (e->y - y) * (e->y - y);
		if (mejor < 0 || d < lejos) {
			mejor = v[i];
			lejos = d;
		}
	}
	return mejor;
}

/* ---------------------------------------------------------------- orden */

/* 1 si ya esta hecha y se pasa a la siguiente. */
static int haz(jugador *p, const linea *l)
{
	ee_sk_match *m = p->m;
	const char *que = l->palabra[0], *a = l->n > 1 ? l->palabra[1] : "", *b = l->n > 2 ? l->palabra[2] : "";
	int primera = p->ultima < 0.0f, i, r;
	float x, y;

	if (!strcmp(que, "espera"))
		return m->time - p->desde >= strtof(a, NULL);
	if (!strcmp(que, "hasta")) {
		for (i = 1; i < l->n; i++)
			if (!se_cumple(p, l->palabra[i]))
				return 0;
		return 1;
	}
	if (!strcmp(que, "elige")) {
		if (!busca(p, a) && a[0] == 'o' && (i = una_de(p, (uint32_t)atoi(a + 1))) >= 0 &&
			ee_sk_can_see(m, 0, &m->entities[i]))
			p->sel[p->n_sel++] = i;
		ee_sk_guion_elegidas(m, p->sel, p->n_sel);
		return p->n_sel > 0;
	}
	if (!strcmp(que, "mueve") || !strcmp(que, "avanza"))
		return donde(p, b, &x, &y) && busca(p, a) && manda_ir(p, que[0] == 'm' ? EE_ORD_MUEVE :
			EE_ORD_AVANZA, x, y);
	if (!strcmp(que, "mata")) {
		if (!primera && m->time - p->ultima < 3.0f)
			return 0;
		(void)busca(p, a);
		i = victima(p, b, 0);
		if (i < 0 || (l->n > 3 && m->time - p->desde >= strtof(l->palabra[3], NULL)))
			return 1;
		p->ultima = m->time;
		/* a los que ya estan en ello, o abriendose paso por una muralla, no se les repite */
		if (ee_sk_can_see(m, 0, &m->entities[i])) {
			size_t k, van = 0;

			for (k = 0; k < p->n_sel; k++) {
				const ee_sk_entity *e = &m->entities[p->sel[k]];

				if (e->state != EE_SK_ATTACK || (e->target != i && e->pendiente != i))
					p->sel[van++] = p->sel[k];
			}
			p->n_sel = van;
			if (van)
				(void)manda_a(p, EE_ORD_ATACA, i);
		} else
			(void)manda_ir(p, EE_ORD_AVANZA, m->entities[i].x, m->entities[i].y);
		return 0;
	}
	if (!strcmp(que, "recoge")) {
		float lejos;

		if (!busca(p, a) || (r = recurso_de(b, strlen(b))) < 0)
			return 0;
		x = m->entities[p->sel[0]].x;
		y = m->entities[p->sel[0]].y;
		if (l->n > 3 && !donde(p, l->palabra[3], &x, &y))
			return 0;
		i = fuente_cerca(p, r, x, y, ee_economy_fishes(m->entities[p->sel[0]].type_id), &lejos);
		return i >= 0 && manda_a(p, EE_ORD_RECOLECTA, i);
	}
	if (!strcmp(que, "reparte")) {
		memset(p->partes, 0, sizeof p->partes);
		for (i = 1; i < l->n; i++) {
			const char *igual = strchr(l->palabra[i], '=');

			r = igual ? recurso_de(l->palabra[i], (size_t)(igual - l->palabra[i])) : -1;
			if (r < 0)
				no_se_entiende(p, l->palabra[i]);
			p->partes[r] = strtof(igual + 1, NULL);
		}
		return 1;
	}
	if (!strcmp(que, "caza")) {
		p->caza = strtof(a, NULL);
		return 1;
	}
	if (!strcmp(que, "mantiene")) {
		uint32_t tipo = (uint32_t)atoi(a + 1);

		for (i = 0; i < p->n_mantiene && p->mantiene[i].tipo != tipo; i++)
			;
		if (i == MANTIENE)
			no_se_entiende(p, a);
		p->n_mantiene += i == p->n_mantiene;
		p->mantiene[i].tipo = tipo;
		p->mantiene[i].cuantos = atoi(b);
		return 1;
	}
	if (!strcmp(que, "entrena")) {
		if (primera)
			p->quedan = atoi(b);
		p->ultima = m->time;
		while (p->quedan > 0 && encarga(p, (uint32_t)atoi(a + 1)))
			p->quedan--;
		return p->quedan <= 0;
	}
	if (!strcmp(que, "construye")) {
		uint32_t tipo = (uint32_t)atoi(a + 1);
		ee_orden o = { .que = EE_ORD_CONSTRUYE, .a = (int)tipo };

		if (!donde(p, b, &x, &y) || !busca(p, l->n > 3 ? l->palabra[3] : "ciudadanos:3"))
			return 0;
		ee_sk_snap_site(m, tipo, &x, &y);
		if (ee_sk_is_farm(tipo))
			(void)ee_sk_farm_site(m, 0, &x, &y);
		else if (ee_sk_build_state(m, 0, tipo, x, y, NULL) != EE_SK_OBRA_OK)
			(void)ee_sk_find_site(m, tipo, 1, 12, &x, &y);
		o.x = x;
		o.y = y;
		i = manda(p, o);
		p->sitio = ee_sk_build_state(m, 0, tipo, x, y, NULL);
		p->sitio_x = x;
		p->sitio_y = y;
		return i;
	}
	if (!strcmp(que, "investiga"))
		return ee_sk_research_done(m, 0, (uint32_t)atoi(a)) || manda_a(p, EE_ORD_INVESTIGA, atoi(a));
	if (!strcmp(que, "mejora")) {
		ee_orden o = { .que = EE_ORD_MEJORA, .a = atoi(a + 1), .b = atoi(b) };

		return manda(p, o);
	}
	if (!strcmp(que, "epoca"))
		return manda_a(p, EE_ORD_EPOCA, 0);
	if (!strcmp(que, "sube") || !strcmp(que, "puebla")) {
		if (b[0] == 'c') {
			i = busca(p, b) ? p->sel[0] : -1;
		} else {
			i = una_de(p, (uint32_t)atoi(b + 1));
		}
		return i >= 0 && busca(p, a) && manda_a(p, que[0] == 's' ? EE_ORD_SUBE : EE_ORD_PUEBLA, i);
	}
	if (!strcmp(que, "convierte")) {
		if (!primera && m->time - p->ultima < 5.0f)
			return 0;
		if (l->n > 3 && se_cumple(p, l->palabra[3]))
			return 1;
		if (!busca(p, a))
			return 0;
		i = victima(p, b, 1);
		if (i < 0 || m->entities[i].team == 0)
			return l->n < 4;
		p->ultima = m->time;
		if (!ee_sk_can_see(m, 0, &m->entities[i]))
			(void)manda_ir(p, EE_ORD_MUEVE, m->entities[i].x, m->entities[i].y);
		else if (m->entities[p->sel[0]].predica_a != i + 1)
			(void)manda_a(p, EE_ORD_CONVIERTE, i);
		return 0;
	}
	if (!strcmp(que, "muralla")) {
		ee_orden o = { .que = EE_ORD_MURALLA };

		return l->n > 3 && donde(p, b, &o.x, &o.y) && donde(p, l->palabra[3], &o.x2, &o.y2) &&
			busca(p, a) && manda(p, o);
	}
	if (!strcmp(que, "puerta"))
		return donde(p, b, &x, &y) && busca(p, a) && manda_ir(p, EE_ORD_PUERTA, x, y);
	if (!strcmp(que, "calamidad")) {
		ee_orden o = { .que = EE_ORD_CALAMIDAD, .a = atoi(b), .b = -1 };

		if (l->n > 4 && se_cumple(p, l->palabra[4]))
			return 1;
		if (!primera && m->time - p->ultima < 15.0f)
			return 0;
		p->ultima = m->time;
		if (l->n > 3 && l->palabra[3][0] == 'o')
			o.b = una_de(p, (uint32_t)atoi(l->palabra[3] + 1));
		return l->n > 3 && donde(p, l->palabra[3], &o.x, &o.y) && busca(p, a) && manda(p, o) &&
			l->n < 5;
	}
	if (!strcmp(que, "baja")) {
		if (!donde(p, b, &x, &y) || !busca(p, a))
			return 0;
		return manda_ir(p, EE_ORD_BAJA, x, y);
	}
	if (!strcmp(que, "escribe")) {
		ee_sk_guion_escribe(m, a);
		return 1;
	}
	no_se_entiende(p, que);
	return 0;
}

/* Lo que le falta a un disparador para disparar. */
static void cuenta_el_disparador(const jugador *p, uint32_t cual)
{
	const ee_guion *g = &p->w->guion;
	const ee_guion_disparador *d;
	uint32_t i;
	int v[1];

	if (cual >= g->n_disparadores)
		return;
	d = &g->disparadores[cual];
	printf("  <%u> %s, %s\n", cual, d->nombre, p->m->guion->disparadores[cual].disparado ? "disparado" :
		p->m->guion->disparadores[cual].encendido ? "encendido" : "apagado");
	for (i = 0; i < d->n_condiciones; i++) {
		uint32_t c = d->condiciones[i].condicion;

		if (!c || c > g->n_condiciones)
			continue;
		printf("    %s%s: %s", d->condiciones[i].negada ? "NO " : "", g->condiciones[c - 1].nombre,
			ee_sk_guion_cumple(p->m, c) ? "si" : "no");
		if (g->condiciones[c - 1].tipo == EE_GC_OBJETO && g->condiciones[c - 1].objeto)
			printf(" (o%u: %d)", g->condiciones[c - 1].objeto,
				(int)ee_sk_guion_busca(p->m, g->condiciones[c - 1].objeto, v, 1));
		printf("\n");
	}
}

/* Lo que tiene el jugador, para saber por que se ha atascado. */
static void cuenta_como_va(const jugador *p)
{
	const ee_sk_match *m = p->m;
	uint32_t vistos[64];
	size_t i, k, n = 0;
	int r;

	printf("  la ultima orden contesto %d\n", p->motivo);
	if (p->sitio != EE_SK_OBRA_OK)
		printf("  no se puede construir en (%.1f, %.1f): %d\n", (double)p->sitio_x, (double)p->sitio_y,
			p->sitio);
	printf("  poblacion %d de %d, epoca %u", ee_sk_population(m, 0), ee_sk_pop_cap(m, 0),
		m->epoch[0] + 1u);
	for (r = EE_RESOURCE_FOOD; r < RECURSOS; r++)
		printf(", %s %.0f", nombre_recurso[r], (double)m->stock[0][r]);
	printf("\n ");
	for (i = 0; i < m->n_entities && n < 64; i++) {
		if (!mia(p, (int)i))
			continue;
		for (k = 0; k < n && vistos[k] != m->entities[i].type_id; k++)
			;
		if (k < n)
			continue;
		vistos[n++] = m->entities[i].type_id;
		printf(" c%u=%d", m->entities[i].type_id, cuantos_hay(p, m->entities[i].type_id, 0));
	}
	printf("\n");
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_cola *cola = mia(p, (int)i) ? ee_sk_queue_of(m, (int)i) : NULL;

		if (cola)
			printf("  c%u entrena %d, ahora c%u, faltan %.0f s%s\n", m->entities[i].type_id, cola->n,
				cola->tipo[0], (double)cola->falta, ee_sk_disabled(&m->entities[i]) ? " (parado)" : "");
	}
}

/* Donde esta cada cosa ahora, en la rejilla: para escribir las ordenes. */
static void cuenta_el_mapa(const jugador *p)
{
	const ee_sk_match *m = p->m;
	size_t i, k;
	int equipo, r;

	printf("mapa de %.0f x %.0f; capital en", (double)m->width, (double)m->height);
	for (equipo = 0; equipo < m->n_jugadores; equipo++)
		if (m->capital[equipo] >= 0)
			printf(" j%d=%.0f,%.0f", equipo + 1, (double)m->entities[m->capital[equipo]].x,
				(double)m->entities[m->capital[equipo]].y);
	printf("\nzonas:");
	for (i = 1; i <= p->w->guion.n_zonas; i++) {
		float x, y;

		if (ee_sk_guion_zona(m, (uint32_t)i, &x, &y) == 0)
			printf(" z%u=%.0f,%.0f", (unsigned)i, (double)x, (double)y);
	}
	printf("\n");
	for (r = EE_RESOURCE_FOOD; r < RECURSOS; r++) {
		printf("%s:", nombre_recurso[r]);
		for (i = 0; i < m->n_sources; i++) {
			/* de un bosque basta con el primero */
			for (k = 0; k < i && !(m->sources[k].resource_type == (uint32_t)r &&
				fabsf(m->sources[k].x - m->sources[i].x) + fabsf(m->sources[k].y - m->sources[i].y) <
				6.0f); k++)
				;
			if (k == i && m->sources[i].resource_type == (uint32_t)r)
				printf(" %.0f,%.0f", (double)m->sources[i].x, (double)m->sources[i].y);
		}
		printf("\n");
	}
	for (equipo = 0; equipo < m->n_jugadores; equipo++) {
		printf("j%d:", equipo + 1);
		for (i = 0; i < m->n_entities; i++) {
			const ee_sk_entity *e = &m->entities[i];

			if (!e->alive || e->team != equipo || e->muro || e->marcas & EE_SK_MARCA_ADORNO)
				continue;
			printf(" c%u%s=%.0f,%.0f", e->type_id, e->marcas & EE_SK_MARCA_FUERA ? "(fuera)" :
				e->marcas & EE_SK_MARCA_CONGELADA ? "(quieta)" : "", (double)e->x, (double)e->y);
			if (equipo == 0 && !e->building)
				printf("/%d", (int)e->state); /* EE_SK_* */
		}
		printf("\n");
	}
}

/* La tierra, el agua y los edificios de cada jugador, una letra por celda y una fila de cada dos. */
static void dibuja_el_mapa(const jugador *p)
{
	const ee_sk_match *m = p->m;
	int x, y, ancho = (int)m->width;
	char *fila = (char *)ee_malloc((size_t)ancho + 1);
	size_t i;

	for (y = 0; y < (int)m->height; y += 2) {
		for (x = 0; x < ancho; x++)
			fila[x] = ee_sk_is_land(m, (float)x + 0.5f, (float)y + 0.5f) ? '.' : '~';
		fila[ancho] = '\0';
		for (i = 0; i < m->n_entities; i++) {
			const ee_sk_entity *e = &m->entities[i];
			int cx = (int)e->x, cy = (int)e->y;

			if (e->alive && cy / 2 == y / 2 && cx >= 0 && cx < ancho && !(e->marcas & (EE_SK_MARCA_FUERA |
				EE_SK_MARCA_ADORNO)) && e->team != m->guion->mundo && (e->building || fila[cx] == '.'))
				fila[cx] = (char)(e->building ? '1' + e->team : 'a' + e->team);
		}
		printf("%3d %s\n", y, fila);
	}
	free(fila);
}

static void pasa_a_la_siguiente(jugador *p)
{
	p->va++;
	p->desde = p->m->time;
	p->ultima = -1.0f;
}

/* Lo que haria el jugador en este paso. -1 si se ha atascado. */
static int juega(jugador *p, unsigned long paso)
{
	int i;

	if (paso % 10 == 5) {
		reparte(p);
		for (i = 0; i < p->n_mantiene; i++)
			if (cuantos_hay(p, p->mantiene[i].tipo, 1) < p->mantiene[i].cuantos)
				(void)encarga(p, p->mantiene[i].tipo);
	}
	if (paso % 5)
		return 0;
	while (p->va < p->n && haz(p, &p->lineas[p->va])) {
		if (p->traza)
			printf("  %6.1f hecha la linea %d: %s %s\n", (double)p->m->time, p->lineas[p->va].numero,
				p->lineas[p->va].palabra[0], p->lineas[p->va].n > 1 ? p->lineas[p->va].palabra[1] : "");
		pasa_a_la_siguiente(p);
	}
	return p->m->time - p->desde > PACIENCIA ? -1 : 0;
}

int cmd_juega(int argc, char **argv)
{
	int segundos = 7200, dificultad = 1, i, cual = 0, espera = 1, atascado = 0, mapa = 0, rc;
	unsigned vistos = 0;
	unsigned long paso;
	uint64_t huella;
	ee_campana campana;
	ee_ssa archivo;
	jugador *p;
	mision *w;
	juego j;

	if (argc < 3)
		uso();
	p = (jugador *)ee_calloc(1, sizeof *p);
	for (i = 3; i < argc; i++) {
		if (!strcmp(argv[i], "--traza"))
			p->traza = 1;
		else if (!strcmp(argv[i], "--mapa"))
			mapa = 1;
		else if (!strcmp(argv[i], "--segundos") && i + 1 < argc)
			segundos = atoi(argv[++i]);
		else if (!strcmp(argv[i], "--dificultad") && i + 1 < argc)
			dificultad = atoi(argv[++i]);
		else
			uso();
	}
	lee_ordenes(p, argv[2]);
	if (p->n && !strcmp(p->lineas[0].palabra[0], "mision") && p->lineas[0].n > 1) {
		cual = atoi(p->lineas[0].palabra[1]);
		p->va++;
	}
	if (p->va < p->n && !strcmp(p->lineas[p->va].palabra[0], "pierde")) {
		espera = -1;
		p->va++;
	}
	abre_juego(&j, argv[0]);
	if (ee_ssa_open(&archivo, argv[1]) != 0 || ee_campana_lee(&archivo, argv[1], &campana) != 0)
		ee_fatal("no se pudo leer la campana '%s'", argv[1]);
	if (cual < 1 || cual > campana.n_misiones)
		ee_fatal("'%s' empieza por: mision N, de 1 a %d", argv[2], campana.n_misiones);
	w = (mision *)ee_malloc(sizeof *w);
	empieza_mision(w, &j, &archivo, campana.misiones[cual - 1].ruta, dificultad);
	p->w = w;
	p->m = &w->m;
	p->ultima = -1.0f;
	w->m.guion->callado = !p->traza;
	for (paso = 0; paso < 10ul * (unsigned)segundos && !w->m.result && !atascado; paso++) {
		atascado = juega(p, paso) != 0;
		ee_sk_update(&w->m, PASO);
		if (p->traza)
			vistos = cuenta_sucesos(&w->m, vistos);
	}
	huella = ee_guardado_huella(&w->m);
	rc = w->m.result == espera ? 0 : 1;
	printf("%s %2d %-40.40s %08x%08x %s a los %.0f s, %u disparos, %d unidades\n", campana.nombre, cual,
		campana.misiones[cual - 1].titulo, (unsigned)(huella >> 32), (unsigned)(huella & 0xffffffffu),
		w->m.result > 0 ? "GANA" : w->m.result < 0 ? "PIERDE" : "sigue", (double)w->m.time,
		w->m.guion->disparos, ee_sk_population(&w->m, 0));
	if (rc && p->va < p->n)
		printf("FALLO: se ha quedado en la linea %d: %s %s\n", p->lineas[p->va].numero,
			p->lineas[p->va].palabra[0], p->lineas[p->va].n > 1 ? p->lineas[p->va].palabra[1] : "");
	else if (rc)
		printf("FALLO: con todas las ordenes hechas, no acaba como se espera\n");
	for (i = 1; rc && p->va < p->n && i < p->lineas[p->va].n; i++)
		if (!strcmp(p->lineas[p->va].palabra[0], "hasta") && p->lineas[p->va].palabra[i][0] == 'd')
			cuenta_el_disparador(p, (uint32_t)atoi(p->lineas[p->va].palabra[i] + 1));
	if (rc || p->traza)
		cuenta_como_va(p);
	if (mapa) {
		cuenta_el_mapa(p);
		dibuja_el_mapa(p);
	}
	acaba_mision(w);
	free(w);
	olvida_ordenes(p);
	free(p);
	ee_campana_libera(&campana);
	ee_ssa_close(&archivo);
	return rc;
}
