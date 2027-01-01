/* SPDX-License-Identifier: GPL-3.0-only */
/* Los jugadores automaticos: una vez por segundo miran lo que tienen, deciden el plan
 * (ee/plan-ia.h) segun su caracter (ee/caracter-ia.h) y dan las ordenes. El mar esta en
 * ia-mar.c; los religiosos y los robots, con sus reglas. */
#include "ia-interno.h"
#include "ee/ee.h"
#include "ee/plan-ia.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Ajustes que no dependen de su tipo (ee/caracter-ia.h). */
#define EE_SK_AI_COLA 2 /* encargos por edificio, para no atarse */
/* Hasta donde busca sitio para una obra, en celdas del marco del juego. */
#define EE_SK_AI_RADIO_OBRA 14

/* Lo que el rival tiene en cuenta para decidir, sacado de una sola pasada. */
#define EE_SK_AI_TIPOS 48

typedef struct {
	uint32_t tipo;
	int cuantos;
} cuenta_tipo;

typedef struct {
	cuenta_tipo hechos[EE_SK_AI_TIPOS];     /* edificios propios terminados */
	cuenta_tipo suyos[EE_SK_AI_TIPOS];      /* todo lo propio, con lo que esta en obras o en cola */
	cuenta_tipo enemigos[EE_SK_AI_TIPOS];
	size_t n_hechos, n_suyos, n_enemigos;
} recuento;

static void anota(cuenta_tipo *lista, size_t *n, uint32_t tipo)
{
	size_t i;

	for (i = 0; i < *n; i++)
		if (lista[i].tipo == tipo) {
			lista[i].cuantos++;
			return;
		}
	if (*n < EE_SK_AI_TIPOS) {
		lista[*n].tipo = tipo;
		lista[(*n)++].cuantos = 1;
	}
}

static int cuantos_hay(const cuenta_tipo *lista, size_t n, uint32_t tipo)
{
	size_t i;

	for (i = 0; i < n; i++)
		if (lista[i].tipo == tipo)
			return lista[i].cuantos;
	return 0;
}

static void hace_recuento(const ee_sk_match *m, int team, recuento *r)
{
	size_t i;

	r->n_hechos = r->n_suyos = r->n_enemigos = 0;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive || e->muro)
			continue;
		if (e->team != team) {
			if (es_rival(m, team, e->team))
				anota(r->enemigos, &r->n_enemigos, e->type_id);
			continue;
		}
		anota(r->suyos, &r->n_suyos, e->type_id);
		if (e->building && !e->under_construction)
			anota(r->hechos, &r->n_hechos, e->type_id);
	}
	for (i = 0; i < m->n_colas; i++) {
		int k;

		for (k = 0; m->colas[i].equipo == team && k < m->colas[i].n; k++)
			anota(r->suyos, &r->n_suyos, m->colas[i].tipo[k]);
	}
}

/* Lo que vale una unidad para el rival: lo que pega y aguanta por lo que cuesta, contra
 * lo que tiene enfrente. 0 si no le hace nada a nadie. */
static float valor_unidad(const ee_sk_match *m, int team, uint32_t id, const recuento *r)
{
	const ee_economy_object *o = ee_economy_get(m->economy, id);
	float cost[7], gasto = 1.0f, contra = 0.0f;
	ee_sk_stats stats;
	size_t i;
	int total = 0;

	ee_sk_stats_team(m, team, id, 0, &stats);
	if (!(stats.attack > 0.0f) || ee_sk_team_cost(m, team, id, cost) != 0)
		return 0.0f;
	for (i = 0; i < 7; i++)
		gasto += cost[i];
	for (i = 0; i < r->n_enemigos; i++) {
		const ee_economy_object *b = ee_economy_get(m->economy, r->enemigos[i].tipo);

		total += r->enemigos[i].cuantos;
		contra += (float)r->enemigos[i].cuantos * ee_sk_attack_factor(m->economy, o, b);
	}
	if (total)
		contra /= (float)total;
	else
		contra = 1.0f;
	return stats.attack * stats.hp * contra / gasto;
}

static const ee_caracter *caracter_de(const ee_sk_match *m, int team)
{
	const ee_caracter *c = ee_caracter_de(m->ia[team].caracter);

	return c ? c : ee_caracter_de(EE_CARACTER_ESTANDAR);
}

/* Lo que le gustan al tipo de rival las unidades de ese edificio: 1 es sin preferencia. */
static float gusto(const ee_sk_match *m, int team, uint32_t unidad)
{
	const ee_caracter *c = caracter_de(m, team);
	int mejor = 0, k;
	static const struct {
		uint32_t edificio;
		int tropa;
	} de_donde[] = {
		{ EE_SK_BARRACKS_ID, EE_TROPA_CUARTEL }, { 54u, EE_TROPA_GALERIA }, { 64u, EE_TROPA_ESTABLO },
		{ 63u, EE_TROPA_ASEDIO }, { 68u, EE_TROPA_TANQUES }, { 69u, EE_TROPA_TANQUES },
		{ 586u, EE_TROPA_TANQUES }
	};

	for (k = 0; k < (int)(sizeof de_donde / sizeof de_donde[0]); k++)
		if (c->tropas[de_donde[k].tropa] > mejor && ee_sk_trains(m, de_donde[k].edificio, unidad))
			mejor = c->tropas[de_donde[k].tropa];
	return mejor > 0 ? (float)mejor / 100.0f : 1.0f;
}

/* 1 si alguno de sus edificios puede ponerse pronto con esa unidad. */
static int hay_turno(const ee_sk_match *m, int team, uint32_t unidad)
{
	int donde = ee_sk_least_busy(m, team, unidad, NULL, 0);
	const ee_sk_cola *c = donde < 0 ? NULL : ee_sk_queue_of(m, donde);

	return donde >= 0 && (!c || c->n < EE_SK_AI_COLA);
}

/* La unidad de tierra que mas conviene de las que da `edificio`, o de las que dan los
 * que ya tiene si es 0, que se pueda pagar sin tocar `reserva` (NULL: cueste lo que
 * cueste). Las que ya tiene cuentan menos, para que el ejercito sea variado. */
static uint32_t mejor_unidad(const ee_sk_match *m, int team, const recuento *r,
		uint32_t edificio, const float *reserva, int con_turno, float *nota)
{
	uint32_t ids[EE_SK_ROSTER_MAX], mejor = 0;
	size_t n = ee_sk_roster(m, ids, EE_SK_ROSTER_MAX), i, k;
	float mejor_nota = 0.0f;

	for (i = 0; i < n; i++) {
		float cost[7], valor;

		const ee_sk_rule *regla = ee_sk_rule_of(m, ids[i]);

		/* los barcos los decide ia-mar.c */
		if (ids[i] == EE_SK_CITIZEN_ID || (regla && (regla->mar || regla->heroe)) ||
			!ee_sk_available(m, team, ids[i]) || ee_sk_team_cost(m, team, ids[i], cost) != 0)
			continue;
		for (k = 0; reserva && k < 7; k++)
			if (cost[k] > 0.0f && m->stock[team][k] < cost[k] + reserva[k])
				break;
		if (reserva && k < 7)
			continue;
		for (k = 0; !edificio && k < r->n_hechos; k++)
			if (ee_sk_trains(m, r->hechos[k].tipo, ids[i]))
				break;
		if (edificio ? !ee_sk_trains(m, edificio, ids[i]) : k == r->n_hechos)
			continue;
		valor = valor_unidad(m, team, ids[i], r) /
			(float)(2 + cuantos_hay(r->suyos, r->n_suyos, ids[i]));
		if (m->ia[team].caracter != EE_CARACTER_ESTANDAR)
			valor *= gusto(m, team, ids[i]);
		if (valor > mejor_nota && (!con_turno || hay_turno(m, team, ids[i]))) {
			mejor_nota = valor;
			mejor = ids[i];
		}
	}
	if (nota)
		*nota = mejor_nota;
	return mejor;
}

/* El siguiente edificio de tropas que le conviene: de los que ya puede levantar y no
 * tiene, el que da la mejor unidad de su epoca. 0 si los tiene todos. */
static uint32_t falta_cuartel(const ee_sk_match *m, int team, const recuento *r)
{
	uint32_t mejor = 0;
	float mejor_nota = 0.0f, nota;
	size_t i;

	for (i = 0; i < sizeof cuarteles / sizeof cuarteles[0]; i++) {
		if (cuantos_hay(r->suyos, r->n_suyos, cuarteles[i]) ||
			!ee_sk_available(m, team, cuarteles[i]) ||
			!mejor_unidad(m, team, r, cuarteles[i], NULL, 0, &nota))
			continue;
		if (nota > mejor_nota) {
			mejor_nota = nota;
			mejor = cuarteles[i];
		}
	}
	return mejor;
}

/* 1 si en la epoca siguiente, con los edificios que ya tiene y sin investigar nada mas,
 * podria seguir entrenando a alguien que ataque. */
static int tropas_al_avanzar(ee_sk_match *m, int team, const recuento *r)
{
	int hay;

	m->epoch[team]++;
	hay = mejor_unidad(m, team, r, 0, NULL, 0, NULL) != 0;
	m->epoch[team]--;
	return hay;
}

/* A partir de esta distancia al deposito levanta un asentamiento, en celdas. */
#define EE_SK_AI_LEJOS 6.0f
/* Hasta donde de la capital busca lo que recolecta, en celdas; mas alla, solo lo que no
 * haya mas cerca. */
#define EE_SK_AI_ALCANCE 30.0f
#define EE_SK_AI_DEPOSITOS 32
#define EE_SK_AI_PELIGROS 64
#define EE_SK_AI_RESPETO (1.5f * EE_SK_AGGRO)
/* Segundos en los que tiene que salir a cuenta meter a un ciudadano en un edificio. */
#define EE_SK_AI_PLAZO 1500.0f
/* Hasta cuando espera a que el explorador encuentre un recurso antes de ir a comerciar. */
#define EE_SK_AI_EXPLORA 600.0f

typedef struct {
	int lugar;        /* entidad */
	float trae[7];    /* lo que se descarga alli por segundo, sin la mejora de los de dentro */
} deposito_ia;

/* Lo que el rival mira cada segundo. */
typedef struct {
	recuento r;
	ee_plan_estado plan;
	marina_ia mar;
	muralla_ia muralla;
	aire_ia aire;
	flota_ia flota;
	int falta[7];           /* 1: lo hay en el mapa pero no donde pueda recolectarlo */
	uint32_t obra[EE_PLAN_OBRAS]; /* que edificio es cada clase de obra; 0, ninguno */
	uint32_t soldado;
	uint32_t religioso;     /* el sacerdote, el profeta o el robot de apoyo que quiere, o 0 */
	int sacerdotes, profetas; /* con los de la cola */
	int robots[EE_SK_ROBOTS_APOYO];
	int guia;               /* un ciudadano, para saber a donde se llega; -1 si no quedan */
	int en_casa;            /* soldados sin ordenes */
	int ahora[7];           /* ciudadanos en cada recurso */
	int *gente;             /* y en cada fuente */
	float *viaje;           /* de cada fuente que le sirve a su deposito */
	int *suyo;              /* cual es, de los de `depositos`, mas 1; 0, no le sirve */
	int *utiles;            /* las fuentes que le sirven, sin orden */
	size_t n_utiles, caben_utiles;
	deposito_ia depositos[EE_SK_AI_DEPOSITOS];
	int n_depositos;
	int lejos;              /* una fuente en uso lejos de todos, o -1 */
	int asentando;          /* 1 si ya hay un asentamiento en obras */
} vista_ia;

/* Sus unidades, sus edificios y donde descarga. */
static void mira_lo_suyo(const ee_sk_match *m, int team, vista_ia *v)
{
	size_t i;
	int k;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive || e->team != team)
			continue;
		if (!e->building) {
			if (ee_sk_is_vessel(m, e) || e->aire == EE_AIR_PLANE)
				continue;
			if (ia_es_medico(m, e->type_id))
				continue;
			if (de_apoyo(m, e->type_id)) {
				cuenta_robot(e->type_id, v->robots);
				v->sacerdotes += es_religioso(m, e->type_id) && ee_sk_is_priest(m, e->type_id);
				v->profetas += ee_sk_is_prophet(m, e->type_id);
				continue;
			}
			if (e->type_id != EE_SK_CITIZEN_ID) {
				v->plan.soldados++;
				v->en_casa += e->state == EE_SK_IDLE;
				continue;
			}
			v->plan.ciudadanos++;
			v->guia = (int)i;
			if (e->state == EE_SK_GATHER && e->source >= 0) {
				v->ahora[m->sources[e->source].resource_type]++;
				v->gente[e->source]++;
			}
			continue;
		}
		if (e->under_construction) {
			const ee_economy_object *o = ee_economy_get(m->economy, e->type_id);

			v->plan.en_obras += !e->muro && !ee_sk_wonder_kind(m, e->type_id);
			v->plan.edificios_obras += !e->muro && ee_epoca_cuenta(e->type_id, o ? o->family : 0);
			v->asentando |= e->type_id == EE_SK_SETTLEMENT_ID;
		} else if (v->n_depositos < EE_SK_AI_DEPOSITOS && (es_granero(e->type_id) ||
			e->type_id == EE_SK_SETTLEMENT_ID || e->type_id == EE_SK_TOWN_CENTER_ID ||
			e->type_id == EE_SK_CAPITAL_ID)) {
			v->depositos[v->n_depositos++].lugar = (int)i;
		}
	}
	for (i = 0; i < m->n_colas; i++)
		for (k = 0; m->colas[i].equipo == team && k < m->colas[i].n; k++) {
			const ee_sk_rule *regla = ee_sk_rule_of(m, m->colas[i].tipo[k]);

			if (m->colas[i].tipo[k] == EE_SK_CITIZEN_ID) {
				v->plan.ciudadanos++;
				v->plan.cola_ciudadanos++;
			} else if (de_apoyo(m, m->colas[i].tipo[k])) {
				cuenta_robot(m->colas[i].tipo[k], v->robots);
				v->sacerdotes += es_religioso(m, m->colas[i].tipo[k]) &&
					ee_sk_is_priest(m, m->colas[i].tipo[k]);
				v->profetas += ee_sk_is_prophet(m, m->colas[i].tipo[k]);
			} else if (m->colas[i].tipo[k] == EE_SK_ICBM_ID) {
				continue;
			} else if (!regla || (!regla->mar && !regla->aire && !ia_es_medico(m, m->colas[i].tipo[k]))) {
				v->plan.soldados++;
			}
		}
}

/* Donde no se recolecta: a tiro de una torre enemiga y alrededor de una capital, que tiene a
 * su gente cerca. */
typedef struct {
	float x, y, radio;
} peligro_ia;

static int mira_los_peligros(const ee_sk_match *m, int team, peligro_ia *lista, int caben)
{
	size_t i;
	int n = 0;

	for (i = 0; i < m->n_entities && n < caben; i++) {
		const ee_sk_entity *e = &m->entities[i];
		ee_sk_stats stats;

		if (!e->alive || !es_rival(m, team, e->team) || !e->building || e->muro || e->under_construction ||
			!lo_conoce(m, team, e))
			continue;
		ee_sk_stats_team(m, e->team, e->type_id, 1, &stats);
		if (!(stats.attack > 0.0f) && e->type_id != EE_SK_CAPITAL_ID)
			continue;
		lista[n].x = e->x;
		lista[n].y = e->y;
		lista[n].radio = stats.attack > 0.0f ? stats.range + 1.5f : 0.0f;
		if (e->type_id == EE_SK_CAPITAL_ID)
			lista[n].radio = fmaxf(lista[n].radio, EE_SK_AI_RESPETO);
		n++;
	}
	return n;
}

static int a_salvo(const peligro_ia *lista, int n, float x, float y)
{
	int k;

	for (k = 0; k < n; k++) {
		float dx = lista[k].x - x, dy = lista[k].y - y;

		if (dx * dx + dy * dy < lista[k].radio * lista[k].radio)
			return 0;
	}
	return 1;
}

/* Lo que no depende de cual de las fuentes de un objeto sea. */
#define EE_SK_AI_OBJETOS 64u
typedef struct {
	uint32_t id;     /* mas 1; 0, sin mirar */
	int puede;       /* 1 si el ciudadano sabe sacarlo */
	float ms;        /* milisegundos por unidad, o 0 */
} objeto_ia;

/* El repaso de las fuentes de un equipo. */
typedef struct {
	const ee_sk_match *m;
	vista_ia *v;
	int team;
	peligro_ia peligros[EE_SK_AI_PELIGROS];
	int n_peligros;
	float carga, velocidad;
	objeto_ia objetos[EE_SK_AI_OBJETOS];
	float ritmo_lejos[7];
	int plazas_lejos[7];
	unsigned recursos;       /* los que se miran en esta vuelta */
} repaso_ia;

/* Que mira primero, en celdas desde la capital y desde cada deposito. */
#define EE_SK_AI_ZONA 48.0f
#define EE_SK_AI_ZONA_DEPOSITO 16.0f
/* Con tantas plazas libres de un recurso no busca mas lejos. */
#define EE_SK_AI_PLAZAS 60

static const objeto_ia *objeto_de(repaso_ia *p, uint32_t id)
{
	objeto_ia *o = &p->objetos[id % EE_SK_AI_OBJETOS];

	if (o->id != id + 1u) {
		float ritmo = ee_sk_gather_rate(p->m, p->team, EE_SK_CITIZEN_ID, id);

		o->id = id + 1u;
		o->puede = ee_economy_can_gather(ee_economy_get(p->m->economy, EE_SK_CITIZEN_ID),
			ee_economy_get(p->m->economy, id), p->m->epoch[p->team]);
		o->ms = ritmo > 0.0f ? 1000.0f / ritmo : 0.0f;
	}
	return o;
}

/* Lo que traeria uno de esa fuente por segundo. */
static float trae_de(repaso_ia *p, int i)
{
	const objeto_ia *o = objeto_de(p, p->m->sources[i].object_id);

	return o->ms > 0.0f ? ee_plan_ritmo(o->ms, p->carga, p->v->viaje[i], p->velocidad, 0.0f) : 0.0f;
}

/* Apunta la fuente si le sirve y no la ha mirado ya. */
static void mira_fuente(repaso_ia *p, int i)
{
	const ee_sk_match *m = p->m;
	const ee_sk_entity *capital = &m->entities[m->capital[p->team]];
	const ee_sk_source *s = &m->sources[i];
	vista_ia *v = p->v;
	float cerca = 1.0e30f, dx = s->x - capital->x, dy = s->y - capital->y, trae;
	int k, suyo = 0, r = (int)s->resource_type, plazas;

	if (r >= 7 || !(p->recursos & (1u << r)) || !(s->remaining > 0.0f) || v->suyo[i] ||
		(s->dueno >= 0 && s->dueno != p->team) || !objeto_de(p, s->object_id)->puede ||
		ee_sk_seen(m, p->team, s->x, s->y) == EE_SIN_EXPLORAR ||
		(v->guia >= 0 && !llega_a_fuente(m, &m->entities[v->guia], s)) ||
		!a_salvo(p->peligros, p->n_peligros, s->x, s->y))
		return;
	for (k = 0; k < v->n_depositos; k++) {
		const ee_sk_entity *d = &m->entities[v->depositos[k].lugar];
		float px = d->x - s->x, py = d->y - s->y, d2 = px * px + py * py;

		if (d2 < cerca && (!es_granero(d->type_id) || r == EE_RESOURCE_FOOD)) {
			cerca = d2;
			suyo = k;
		}
	}
	v->suyo[i] = suyo + 1;
	v->viaje[i] = sqrtf(cerca);
	if (v->n_utiles == v->caben_utiles) {
		v->caben_utiles = v->caben_utiles ? 2 * v->caben_utiles : 1024;
		v->utiles = (int *)ee_realloc(v->utiles, v->caben_utiles * sizeof *v->utiles);
	}
	v->utiles[v->n_utiles++] = i;
	trae = trae_de(p, i);
	plazas = ee_sk_source_slots(m, p->team, i);
	if (dx * dx + dy * dy <= EE_SK_AI_ALCANCE * EE_SK_AI_ALCANCE) {
		v->plan.plazas[r] += plazas;
		v->plan.ritmo[r] = fmaxf(v->plan.ritmo[r], trae);
	} else {
		p->plazas_lejos[r] += plazas;
		p->ritmo_lejos[r] = fmaxf(p->ritmo_lejos[r], trae);
	}
}

static void mira_zona(repaso_ia *p, float x, float y, float radio)
{
	fuentes_zona z = fuentes_en(p->m, x - radio, y - radio, x + radio, y + radio);
	int i;

	while ((i = fuentes_sigue(&z)) >= 0)
		mira_fuente(p, i);
}

/* De donde puede sacar cada recurso y cuanto rinde. Mira alrededor de la capital y de los
 * depositos, y solo de lo que ande escaso sigue buscando por el resto del mapa. */
static void mira_las_fuentes(const ee_sk_match *m, int team, vista_ia *v)
{
	const ee_sk_entity *capital = &m->entities[m->capital[team]];
	const ee_economy_object *ciudadano = ee_economy_get(m->economy, EE_SK_CITIZEN_ID);
	const float todo = (float)(m->width > m->height ? m->width : m->height);
	ee_sk_stats stats;
	float radio;
	repaso_ia p;
	size_t i;
	int k, r;

	memset(&p, 0, sizeof p);
	p.m = m;
	p.v = v;
	p.team = team;
	p.n_peligros = mira_los_peligros(m, team, p.peligros, EE_SK_AI_PELIGROS);
	ee_sk_stats_team(m, team, EE_SK_CITIZEN_ID, 0, &stats);
	p.velocidad = stats.speed;
	p.carga = ciudadano && ciudadano->capacity > 0.0f ? ciudadano->capacity : 15.0f;
	p.recursos = ~0u;
	for (k = 0; k < v->n_depositos; k++) {
		const ee_sk_entity *d = &m->entities[v->depositos[k].lugar];

		mira_zona(&p, d->x, d->y, EE_SK_AI_ZONA_DEPOSITO);
	}
	mira_zona(&p, capital->x, capital->y, EE_SK_AI_ZONA);
	for (radio = EE_SK_AI_ZONA; radio < todo;) {
		p.recursos = 0;
		for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++)
			if (v->plan.plazas[r] + p.plazas_lejos[r] - v->ahora[r] < EE_SK_AI_PLAZAS)
				p.recursos |= 1u << r;
		if (!p.recursos)
			break;
		/* de lo que no es madera hay poco: se mira todo de una vez */
		if (radio <= EE_SK_AI_ZONA)
			for (i = 0; m->fuentes && i < m->fuentes->n_otros; i++)
				mira_fuente(&p, m->fuentes->otros[i]);
		p.recursos &= 1u << EE_RESOURCE_WOOD;
		if (!p.recursos)
			break;
		radio *= 2.0f;
		mira_zona(&p, capital->x, capital->y, radio);
	}
	/* donde ya trabaja alguien, este donde este; cada fuente, una vez */
	p.recursos = ~0u;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		int f = e->source, d;

		if (!e->alive || e->team != team || e->type_id != EE_SK_CITIZEN_ID ||
			e->state != EE_SK_GATHER || f < 0 || v->gente[f] <= 0)
			continue;
		mira_fuente(&p, f);
		if (!v->suyo[f])
			continue;
		if (v->viaje[f] > EE_SK_AI_LEJOS && (v->lejos < 0 || f < v->lejos))
			v->lejos = f;
		/* lo que mejoraria poblar su deposito: lo que esta pegado a el */
		d = v->suyo[f] - 1;
		r = (int)m->sources[f].resource_type;
		if (v->viaje[f] <= (1.0f + EE_SK_BONO_CERCA) * EE_SK_CELDA_JUEGO &&
			(r == EE_RESOURCE_FOOD) == es_granero(m->entities[v->depositos[d].lugar].type_id) &&
			r != EE_RESOURCE_WOOD)
			v->depositos[d].trae[r] += trae_de(&p, f);
	}
	for (r = 0; r < 7; r++)
		if (!v->plan.plazas[r]) {
			v->plan.plazas[r] = p.plazas_lejos[r];
			v->plan.ritmo[r] = p.ritmo_lejos[r];
		}
}

/* 1 si hay con que pagarlo o de donde sacarlo: lo demas no se espera. */
static int a_su_alcance(const ee_sk_match *m, int team, const vista_ia *v, const float *coste)
{
	float hay[7];
	int r;

	ee_sk_stock_for(m, team, coste, hay);
	for (r = 0; r < 7; r++)
		if (coste[r] > hay[r] && !(v->plan.ritmo[r] > 0.0f) &&
			(m->source_mask & (1u << r)))
			return 0;
	return 1;
}

/* 1 si aun puede aparecer andando lo que falta: antes de darlo por perdido se explora. */
static int queda_por_ver(const ee_sk_match *m, int guia)
{
	float x, y;

	return guia >= 0 && m->time < EE_SK_AI_EXPLORA &&
		por_explorar(m, &m->entities[guia], &x, &y) == EE_SIN_EXPLORAR;
}

/* Rellena lo que necesita el plan: que puede levantar y entrenar y cuanto cuesta. */
static void prepara_plan(ee_sk_match *m, int team, vista_ia *v)
{
	ee_plan_estado *e = &v->plan;
	static const float nada[7] = { 0 };
	float inalcanzable[7];
	int k, r;

	memcpy(e->reservas, m->stock[team], sizeof e->reservas);
	e->tope = ee_sk_pop_cap(m, team);
	e->cabe = ee_sk_population(m, team) + ee_sk_queue_population(m, team) < e->tope;
	e->escala = m->unit_limit > EE_SK_UNIT_LIMIT ? m->unit_limit / EE_SK_UNIT_LIMIT : 1;
	e->caracter = caracter_de(m, team);
	e->oleada = ee_caracter_oleada(e->caracter, m->ia[team].oleada, e->escala);
	/* antes de su hora, o si es de los que no empiezan, solo se defiende */
	e->espera = m->time < e->caracter->primera_oleada ||
		(m->time < e->caracter->sin_motivo_desde && !m->golpes[team]);
	e->epoca = m->epoch[team];
	for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++)
		v->falta[r] = !(e->ritmo[r] > 0.0f) && (m->source_mask & (1u << r)) &&
			!queda_por_ver(m, v->guia);
	ia_mar_mira(m, team, v->falta, e->oleada, v->guia, &v->mar);
	/* los que ya han cruzado no vuelven: la oleada siguiente se junta sin ellos */
	e->soldados -= v->mar.fuera;
	ia_flota_mira(m, team, &v->mar, v->guia, e->escala, e->soldados, &v->flota);
	/* primero el que cruza y los pesqueros; de los de guerra, uno del puerto y otro del astillero */
	if (v->mar.de_guerra && v->flota.barco && v->flota.urge && v->mar.guerra > v->flota.submarinos)
		v->mar.barco = 0;
	/* los del astillero van detras de los soldados y casi todos, de la epoca; pero entre islas,
	 * hecho el primer desembarco, sin ellos no hay quien defienda a los transportes */
	e->hay_barco = v->mar.barco || (v->flota.urge && v->mar.cruza && m->ia[team].oleada) ? 1 :
		v->flota.urge ? 3 : 2;
	/* con todo ocupado no cabe el transporte que ha de sacar de la isla a los que hay: se deja
	 * de encargar cuando ya no caben el, un ciudadano y un soldado de los que cuentan dos */
	if ((v->mar.cruza || v->mar.varados) && !v->mar.transportes) {
		const ee_economy_object *t = ee_economy_get(m->economy, ee_sk_current(m, team,
			EE_SK_TRANSPORT_ID));

		e->hueco = ee_sk_population(m, team) + ee_sk_queue_population(m, team) + 3 +
			(t ? (int)t->population : 1) > e->tope;
	}
	if (!v->mar.barco)
		v->mar.barco = v->flota.barco;
	if (!v->mar.barco || ee_sk_team_cost(m, team, v->mar.barco, e->coste_barco) != 0)
		e->hay_barco = 0;
	e->hay_medico = v->flota.medico && ee_sk_team_cost(m, team, v->flota.medico, e->coste_medico) == 0 &&
		a_su_alcance(m, team, v, e->coste_medico);
	/* con mercantes, lo que falta acaba llegando: se puede esperar a tenerlo */
	for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++)
		if (v->falta[r] && v->mar.mercantes && v->mar.terminados > 1)
			e->ritmo[r] = 0.001f;
	/* y con un mercado, se compra */
	for (r = EE_RESOURCE_FOOD; m->civs && r <= EE_RESOURCE_IRON; r++)
		if (!(e->ritmo[r] > 0.0f) && (m->source_mask & (1u << r)) && ee_sk_market(m, team) >= 0 &&
			ee_sk_market_price(m, team, r, 0) > 0.0f)
			e->ritmo[r] = 0.001f;
	e->ha_atacado = m->ia[team].ataque_epoca == m->epoch[team] + 1;
	e->sin_atacar = m->time - m->ia[team].ataque_hora;
	(void)ee_sk_object_cost(m, EE_SK_CITIZEN_ID, e->coste_ciudadano);
	civ_abarata(m, team, EE_SK_CITIZEN_ID, e->coste_ciudadano);
	/* el soldado que mas conviene de los que ya puede pagar, mejor si el edificio que lo
	 * entrena esta libre; si no hay ninguno, del que se junta el coste, salvo que pida algo
	 * que no hay en el mapa */
	for (r = 0; r < 7; r++)
		inalcanzable[r] = e->ritmo[r] > 0.0f || !(m->source_mask & (1u << r)) ? -1.0e9f : 0.0f;
	v->soldado = mejor_unidad(m, team, &v->r, 0, nada, 1, NULL);
	if (!v->soldado)
		v->soldado = mejor_unidad(m, team, &v->r, 0, nada, 0, NULL);
	if (!v->soldado)
		v->soldado = mejor_unidad(m, team, &v->r, 0, inalcanzable, 0, NULL);
	e->hay_soldado = v->soldado && ee_sk_team_cost(m, team, v->soldado, e->coste_soldado) == 0;
	if (m->religion) {
		/* un profeta por cada tantos sacerdotes, sin esperar a tenerlos todos */
		v->religioso = v->profetas < e->caracter->profetas && (v->profetas + 1) *
			e->caracter->sacerdotes <= v->sacerdotes * e->caracter->profetas ? EE_PROFETA_ID :
			v->sacerdotes < e->caracter->sacerdotes * e->escala ? EE_SACERDOTE_ID : 0u;
		if (!v->religioso || !ee_sk_available(m, team, v->religioso) ||
			!ee_sk_can_train(m, team, v->religioso))
			v->religioso = ia_robot_que_falta(m, team, v->robots, e->soldados);
		e->hay_religioso = v->religioso && ee_sk_available(m, team, v->religioso) &&
			ee_sk_can_train(m, team, v->religioso) &&
			ee_sk_team_cost(m, team, v->religioso, e->coste_religioso) == 0 &&
			a_su_alcance(m, team, v, e->coste_religioso);
		v->obra[EE_PLAN_TEMPLO] = EE_TEMPLO_ID;
		v->obra[EE_PLAN_UNIVERSIDAD] = EE_UNIVERSIDAD_ID;
	}
	v->obra[EE_PLAN_CUARTEL] = EE_SK_BARRACKS_ID;
	v->obra[EE_PLAN_ASENTAMIENTO] = EE_SK_SETTLEMENT_ID;
	v->obra[EE_PLAN_GRANERO] = EE_SK_GRANARY_ID;
	v->obra[EE_PLAN_GRANJA] = ee_sk_current(m, team, EE_SK_FARM_ID);
	v->obra[EE_PLAN_TROPAS] = falta_cuartel(m, team, &v->r);
	v->obra[EE_PLAN_CASA] = EE_SK_HOUSE_ID;
	v->obra[EE_PLAN_HOSPITAL] = EE_SK_HOSPITAL_ID;
	v->obra[EE_PLAN_TORRE] = ee_sk_current(m, team, EE_SK_TOWER_ID);
	v->obra[EE_PLAN_PUERTO] = v->mar.quiere_puerto ? ia_muelle(m) : 0;
	ia_aire_mira(m, team, e->escala, &v->aire);
	if (v->aire.avion && ee_sk_team_cost(m, team, v->aire.avion, e->coste_avion) == 0 &&
		a_su_alcance(m, team, v, e->coste_avion))
		e->hay_avion = 1 + v->aire.urge;
	v->obra[EE_PLAN_ASTILLERO] = v->flota.astillero ? EE_SK_SHIPYARD_ID : 0;
	v->obra[EE_PLAN_AEROPUERTO] = EE_SK_AIRPORT_ID;
	v->obra[EE_PLAN_ANTIAEREO] = cuantos_hay(v->r.suyos, v->r.n_suyos, ee_sk_current(m, team, EE_SK_AA_ID)) <
		v->aire.antiaereos ? ee_sk_current(m, team, EE_SK_AA_ID) : 0;
	if (e->caracter->murallas) {
		uint32_t tramo = ee_sk_wall_type(m, team, EE_SK_MURALLA);

		ia_muralla_mira(m, team, v->guia, &v->muralla);
		if (v->muralla.que != EE_IA_MURO_NADA &&
			ee_sk_team_cost(m, team, tramo, e->obra[EE_PLAN_MURALLA].coste) == 0) {
			for (r = 0; r < 7; r++)
				e->obra[EE_PLAN_MURALLA].coste[r] *= v->muralla.que == EE_IA_MURO_ABRE ? 0.0f :
					(float)EE_IA_TRAMO;
			e->obra[EE_PLAN_MURALLA].disponible = a_su_alcance(m, team, v,
				e->obra[EE_PLAN_MURALLA].coste);
		}
	}
	for (k = 0; k < EE_PLAN_OBRAS; k++) {
		ee_plan_obra *o = &e->obra[k];
		uint32_t mejorado = edificio_mejorado(v->obra[k]);

		if (!v->obra[k])
			continue;
		o->tiene = cuantos_hay(v->r.suyos, v->r.n_suyos, v->obra[k]) +
			(mejorado ? cuantos_hay(v->r.suyos, v->r.n_suyos, mejorado) : 0);
		o->disponible = ee_sk_available(m, team, v->obra[k]) &&
			ee_sk_team_cost(m, team, v->obra[k], o->coste) == 0 && a_su_alcance(m, team, v, o->coste);
	}
	e->lejos = v->lejos >= 0 && !v->asentando;
	e->hay_epoca = ee_sk_epoch_costs(m, team, e->coste_epoca) == 0 &&
		tropas_al_avanzar(m, team, &v->r) && a_su_alcance(m, team, v, e->coste_epoca);
	e->avanzando = m->avance[team].en_curso;
	e->edificios_faltan = ee_sk_epoch_buildings(m, team) - m->edificios_nuevos[team] -
		e->edificios_obras;
}

/* Un ciudadano libre o, si no lo hay, el recolector sin carga mas cercano a (x, y). */
int ciudadano_para(const ee_sk_match *m, int team, float x, float y)
{
	int mejor = -1;
	float mejor_d = 0.0f;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		float dx = e->x - x, dy = e->y - y, d;

		if (!e->alive || e->team != team || e->type_id != EE_SK_CITIZEN_ID ||
			(e->state != EE_SK_IDLE && (e->state != EE_SK_GATHER || e->de_vuelta)))
			continue;
		d = dx * dx + dy * dy + (e->state == EE_SK_IDLE ? 0.0f : 1.0e6f);
		if (mejor < 0 || d < mejor_d) {
			mejor = (int)i;
			mejor_d = d;
		}
	}
	return mejor;
}

/* Busca sitio para la obra `id`, que es de la clase `cual` o de ninguna, y manda a alguien. Si no lo hay, lo vuelve a intentar en la
 * siguiente pasada. */
static void ia_construye(ee_sk_match *m, int team, const vista_ia *v, int cual, uint32_t id)
{
	/* el sitio libre mas cercano a la capital, empezando por el lado contrario a la salida
	 * de las unidades (+2, +2), con una celda de paso alrededor; si no hay, pegado a lo que
	 * haya. El granero deja sitio para sus granjas */
	float x = m->entities[m->capital[team]].x - 2.0f, y = m->entities[m->capital[team]].y - 2.0f;
	int margen = cual == EE_PLAN_GRANERO ? 2 : 1, quien, k, hecho = 0;
	float x0, y0;

	if (cual == EE_PLAN_ASENTAMIENTO && v->lejos >= 0) {
		x = m->sources[v->lejos].x;
		y = m->sources[v->lejos].y;
	}
	for (k = 0; cual == EE_PLAN_GRANJA && k < (int)m->n_entities && !hecho; k++)
		if (m->entities[k].alive && m->entities[k].team == team && es_granero(m->entities[k].type_id)) {
			x = m->entities[k].x;
			y = m->entities[k].y;
			hecho = ee_sk_farm_site(m, team, &x, &y);
		}
	if (cual == EE_PLAN_PUERTO) {
		x = v->mar.x;
		y = v->mar.y;
		margen = 0;
	}
	if (cual == EE_PLAN_ASTILLERO) {
		x = v->flota.x;
		y = v->flota.y;
		margen = 0;
	}
	if (cual == EE_PLAN_ANTIAEREO) {
		x = v->aire.x - 2.0f;
		y = v->aire.y - 2.0f;
	}
	quien = ciudadano_para(m, team, x, y);
	if (quien < 0)
		return;
	x0 = x;
	y0 = y;
	for (; margen >= 0 && !hecho; margen--)
		hecho = busca_sitio(m, id, margen, EE_SK_AI_RADIO_OBRA, &m->entities[quien], &x, &y) == 0;
	/* delante de una puerta, no: se vuelve a buscar desde los otros lados */
	for (k = 0; hecho && caracter_de(m, team)->murallas && k < 4 && ia_muralla_tapa(m, team, id, x, y); k++) {
		x = x0 + (k % 2 ? 0.0f : k ? 6.0f : -6.0f);
		y = y0 + (k % 2 ? (k > 1 ? 6.0f : -6.0f) : 0.0f);
		hecho = busca_sitio(m, id, 1, EE_SK_AI_RADIO_OBRA, &m->entities[quien], &x, &y) == 0;
	}
	if (k == 4)
		return;
	if (hecho)
		(void)ee_sk_order_build(m, team, &quien, 1, id, x, y);
}

/* La mejor fuente del recurso para ese ciudadano: cerca de un deposito y de el. */
static int mejor_fuente(const ee_sk_match *m, const vista_ia *v, const ee_sk_entity *e, int recurso)
{
	float mejor_nota = 1.0e30f;
	int mejor = -1;
	size_t k;

	for (k = 0; k < v->n_utiles; k++) {
		int i = v->utiles[k];
		const ee_sk_source *s = &m->sources[i];
		float dx = s->x - e->x, dy = s->y - e->y, nota;

		if ((int)s->resource_type != recurso ||
			v->gente[i] >= ee_sk_source_slots(m, e->team, i))
			continue;
		nota = 0.3f * sqrtf(dx * dx + dy * dy) + 2.0f * v->viaje[i];
		if (nota < mejor_nota || (nota == mejor_nota && i < mejor)) {
			mejor_nota = nota;
			mejor = i;
		}
	}
	return mejor;
}

/* Da trabajo a los ciudadanos parados y, de vez en cuando, cambia a uno de recurso. */
static void ia_reparte(ee_sk_match *m, int team, vista_ia *v, const int *reparto)
{
	int de = -1, a = -1, k;
	int mueve = (unsigned)m->time % 4u == 0 && ee_plan_mueve(v->ahora, reparto, &de, &a);
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		int quien = (int)i, fuente = -1, visto = 0;

		if (!e->alive || e->team != team || e->type_id != EE_SK_CITIZEN_ID)
			continue;
		if (e->state == EE_SK_IDLE) {
			/* al recurso al que mas gente le falta; si no hay de ese, al siguiente */
			for (k = 0; k < 7 && fuente < 0; k++) {
				int r, peor = -1;

				for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++)
					if (!(visto & (1 << r)) && v->plan.ritmo[r] > 0.0f && (peor < 0 ||
						reparto[r] - v->ahora[r] > reparto[peor] - v->ahora[peor]))
						peor = r;
				if (peor < 0)
					break;
				visto |= 1 << peor;
				fuente = mejor_fuente(m, v, e, peor);
			}
		} else if (mueve && e->state == EE_SK_GATHER && !e->de_vuelta && e->source >= 0 &&
			(int)m->sources[e->source].resource_type == de && e->carga < 4.0f) {
			mueve = 0;
			fuente = mejor_fuente(m, v, e, a);
			if (fuente >= 0) {
				v->gente[e->source]--;
				v->ahora[de]--;
			}
		}
		if (fuente < 0)
			continue;
		ee_sk_order_gather(m, team, &quien, 1, fuente);
		v->gente[fuente]++;
		v->ahora[m->sources[fuente].resource_type]++;
	}
}

/* Mete a un ciudadano en el deposito donde antes se pague. */
static void ia_puebla(ee_sk_match *m, int team, const vista_ia *v)
{
	const ee_economy_object *ciudadano = ee_economy_get(m->economy, EE_SK_CITIZEN_ID);
	float mejor = 0.0f, coste = 0.0f;
	int k, r, donde = -1, quien;
	size_t i;

	for (i = 0; i < m->n_entities; i++) /* de uno en uno */
		if (m->entities[i].alive && m->entities[i].team == team &&
			m->entities[i].state == EE_SK_POPULATE)
			return;
	for (r = 0; r < 7; r++)
		coste += v->plan.coste_ciudadano[r];
	for (k = 0; k < v->n_depositos && ciudadano; k++) {
		int lugar = v->depositos[k].lugar;
		const ee_economy_object *o = ee_economy_get(m->economy, m->entities[lugar].type_id);
		float trae = 0.0f;

		for (r = 0; r < 7; r++)
			trae += v->depositos[k].trae[r];
		if (!o || ee_sk_populate_room(m, lugar) <= 0 || trae * o->garrison_bonus <= mejor ||
			!ee_plan_compensa_poblar(trae, o->garrison_bonus, coste, EE_SK_AI_PLAZO))
			continue;
		mejor = trae * o->garrison_bonus;
		donde = lugar;
	}
	if (donde < 0)
		return;
	quien = ciudadano_para(m, team, m->entities[donde].x, m->entities[donde].y);
	if (quien >= 0)
		(void)ee_sk_order_populate(m, team, &quien, 1, donde);
}

static int es_de_comision(const ee_sk_match *m, uint32_t tech)
{
	const ee_tech_node *node = ee_techtree_get(m->techtree, tech);

	return node && node->n_effects == 1 && node->effects[0].type == EE_EFFECT_ATTRIBUTE &&
		node->effects[0].attribute == EE_ATTRIBUTE_COMISION;
}

/* Con la cola vacia y quien defienda, la primera tecnologia que ofrezca un edificio propio,
 * que no se lleve mas de la parte que gasta su tipo (la mitad) ni toque lo que se esta juntando. */
static void ia_investiga(ee_sk_match *m, int team)
{
	float veces = 100.0f / (float)caracter_de(m, team)->investiga_parte;
	size_t i;

	for (i = 0; m->techtree && m->research_len[team] == 0 && i < m->n_research_offers; i++) {
		uint32_t tech = m->research_offers[i];
		float coste[7];
		int k;

		if (ee_sk_research_state(m, team, tech) != EE_SK_TECH_OK ||
			ee_sk_research_cost(m, tech, coste) != 0)
			continue;
		if (!caracter_de(m, team)->envia_desde && es_de_comision(m, tech))
			continue; /* no manda nada a nadie */
		for (k = 0; k < 7 && (coste[k] <= 0.0f || (veces * coste[k] <= m->stock[team][k] &&
			coste[k] <= m->stock[team][k] - m->ia[team].reserva[k])); k++)
			;
		if (k == 7)
			(void)ee_sk_queue_research(m, team, tech);
	}
}

/* Con cuantos soldados de una familia le compensa al rival mejorarla, y cuantas veces ha de
 * tener lo que cuesta: hasta EE_MEJORAS_BASE puntos y despues. */
#define EE_SK_AI_FAMILIA 3
#define EE_SK_AI_MEJORA 5u /* cada cuantos segundos se lo piensa */
#define EE_SK_AI_HOLGURA 3.0f
#define EE_SK_AI_HOLGURA_CARA 6.0f

/* Mejora la familia de la que mas soldados tiene, o la de sus aviones si lleva menos de la mitad
 * de puntos que esa, de una en una: el ataque, la vida, la armadura contra lo que mas usa el
 * enemigo, el alcance o, en los aviones, el combustible: lo que tenga menos puntos. Solo con lo
 * que sobra, para no quedarse sin entrenar ni retrasar la obra o la epoca que viene. */
static void ia_mejora(ee_sk_match *m, int team, const recuento *r)
{
	int cuentas[EE_SK_AI_TIPOS] = { 0 }, golpes[EE_ARMOURS] = { 0 }, candidatas[5];
	int mejor = -1, volando = -1, k, stat = -1, menos = 0, armadura = 0;
	const ee_mejora *f;
	float coste[7], veces;
	uint32_t tipo;
	size_t i, j;

	for (i = 0; i < m->mejoras.n; i++)
		if (m->mejoras.lista[i].equipo == team && m->mejoras.lista[i].en_marcha)
			return;
	for (i = 0; i < r->n_suyos; i++) {
		const ee_economy_object *o = ee_economy_get(m->economy, r->suyos[i].tipo);
		uint32_t familia = ee_sk_family(m, r->suyos[i].tipo);

		if (!familia || !o || !(o->attack > 0.0f))
			continue;
		for (j = 0; j < r->n_suyos; j++)
			if (ee_sk_family(m, r->suyos[j].tipo) == familia)
				cuentas[i] += r->suyos[j].cuantos;
		if (cuentas[i] >= EE_SK_AI_FAMILIA && (mejor < 0 || cuentas[i] > cuentas[mejor]))
			mejor = (int)i;
		if (cuentas[i] >= EE_SK_AI_FAMILIA && o->air == EE_AIR_PLANE &&
			(volando < 0 || cuentas[i] > cuentas[volando]))
			volando = (int)i;
	}
	if (volando >= 0 && 2 * ee_mejoras_puntos(ee_sk_upgrades(m, team, r->suyos[volando].tipo)) <
		ee_mejoras_puntos(ee_sk_upgrades(m, team, r->suyos[mejor].tipo)))
		mejor = volando;
	if (mejor < 0)
		return;
	for (i = 0; i < r->n_enemigos; i++) {
		const ee_economy_object *o = ee_economy_get(m->economy, r->enemigos[i].tipo);

		if (o && o->attack > 0.0f && o->damage_type < EE_ARMOURS)
			golpes[o->damage_type] += r->enemigos[i].cuantos;
	}
	for (k = 1; k < (int)EE_ARMOURS; k++)
		if (golpes[k] > golpes[armadura])
			armadura = k;
	tipo = r->suyos[mejor].tipo;
	f = ee_sk_upgrades(m, team, tipo);
	candidatas[0] = EE_MEJORA_ATAQUE;
	candidatas[1] = EE_MEJORA_COMBUSTIBLE; /* solo lo tienen los aviones */
	candidatas[2] = EE_MEJORA_VIDA;
	candidatas[3] = EE_MEJORA_ARMADURA + armadura;
	candidatas[4] = EE_MEJORA_ALCANCE;
	for (k = 0; k < 5; k++) {
		int puntos = f ? f->puntos[candidatas[k]] : 0;

		if (ee_sk_upgrade_state(m, team, tipo, candidatas[k]) == EE_SK_MEJORA_OK &&
			(stat < 0 || puntos < menos)) {
			stat = candidatas[k];
			menos = puntos;
		}
	}
	if (stat < 0 || ee_sk_upgrade_cost(m, team, tipo, stat, coste) != 0)
		return;
	veces = ee_mejoras_puntos(f) < EE_MEJORAS_BASE ? EE_SK_AI_HOLGURA : EE_SK_AI_HOLGURA_CARA;
	for (k = 0; k < 7; k++)
		if (coste[k] > 0.0f && m->stock[team][k] - m->ia[team].reserva[k] < veces * coste[k])
			return;
	(void)ee_sk_upgrade(m, team, tipo, stat);
}

/* Con cuantos sale si a un rival le corre el reloj de sus maravillas. */
#define EE_SK_AI_CON_PRISA 5

/* Los soldados que esperan en casa salen a por lo mas cercano a la capital que alguno de
 * ellos pueda atacar y al que puedan llegar, de lo que conocen: entre islas no hay oleadas.
 * Si no saben de nadie, salen juntos a buscar. `guardia` se quedan. */
static void ia_ataca(ee_sk_match *m, int team, int guardia)
{
	int objetivo_ataque = -1, sale;
	float mejor_d = 1.0e30f;
	int indices[EE_SK_MAX_ENTITIES];
	size_t n = 0, i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (e->alive && e->team == team && !e->building && e->type_id != EE_SK_CITIZEN_ID &&
			e->state == EE_SK_IDLE && !ee_sk_is_vessel(m, e) && !de_apoyo(m, e->type_id) &&
			!ee_sk_aboard(e) && e->aire != EE_AIR_PLANE && !ia_es_medico(m, e->type_id))
			indices[n++] = (int)i;
	}
	n = n > (size_t)guardia ? n - (size_t)guardia : 0; /* los demas se quedan en casa */
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *o = &m->entities[i];
		size_t k = 0;
		float d;

		if (!o->alive || !es_rival(m, team, o->team) || o->muro)
			continue;
		d = distancia(m, &m->entities[m->capital[team]], (int)i);
		if (maravilla_a_punto(m, team, o))
			d *= 0.001f; /* antes que nada: si no cae, se acaba la partida */
		if (d >= mejor_d)
			continue;
		while (k < n && !ee_sk_can_hit(m, &m->entities[indices[k]], o))
			k++;
		if (k < n && ee_sk_reaches(m, &m->entities[indices[k]], (int)i)) {
			mejor_d = d;
			objetivo_ataque = (int)i;
		}
	}
	if (objetivo_ataque < 0) {
		float x, y;

		if (!n || por_buscar(m, &m->entities[indices[0]], &x, &y) < 0)
			return;
		/* cuenta como oleada cuando sale de casa, no en cada vuelta de la busqueda */
		sale = distancia(m, &m->entities[indices[0]], m->capital[team]) < EE_SK_AI_ALCANCE;
		ee_sk_order_attack_move(m, team, indices, n, x, y);
		if (!sale)
			return;
	} else {
		ee_sk_order_attack(m, team, indices, n, objetivo_ataque);
	}
	m->ia[team].atacando = 1;
	m->ia[team].oleada++;
	m->ia[team].ataque_epoca = m->epoch[team] + 1;
	m->ia[team].ataque_hora = m->time;
}

static void ia_encarga(ee_sk_match *m, int team, uint32_t unidad)
{
	if (hay_turno(m, team, unidad))
		(void)ee_sk_queue(m, team, unidad);
}

/* De vez en cuando, los tipos que lo hacen mandan a cada aliado parte de lo que les sobra. */
#define EE_SK_AI_AYUDA 30.0f

static void ia_ayuda(ee_sk_match *m, int team)
{
	const ee_caracter *c = caracter_de(m, team);
	int a, r, comision = ee_sk_commission(m, team);

	if (!c->envia_desde || m->time < m->ia[team].ayuda_hora)
		return;
	m->ia[team].ayuda_hora = m->time + EE_SK_AI_AYUDA;
	for (a = 0; a < m->n_jugadores; a++)
		for (r = EE_RESOURCE_FOOD; a != team && ee_sk_aliados(m, team, a) &&
			r <= EE_RESOURCE_IRON; r++) {
			/* lo que da para gastar, con la comision dentro */
			int cuanto = ee_caracter_envia(c, m->stock[team][r] - m->ia[team].reserva[r],
				m->stock[a][r]) * 100 / (100 + comision);

			if (cuanto > 0)
				(void)ee_sk_send(m, team, a, r, cuanto);
		}
}

/* Cada cuantos segundos mira si hay algo que reparar o una obra sin nadie. */
#define EE_SK_AI_CUIDA 3u

/* Una vez por segundo: mira lo que tiene, decide el plan (ee/plan-ia.h) y da las ordenes. */
void ia_piensa(ee_sk_match *m, int team, float dt)
{
	const ee_caracter *c = caracter_de(m, team);
	ee_plan_decision d;
	vista_ia v;
	uint32_t poder;

	m->ia[team].timer += dt;
	if (m->ia[team].timer < 1.0f)
		return;
	m->ia[team].timer -= 1.0f;
	ia_diplomacia(m, team, c);
	if (!tiene_capital(m, team) || !m->economy)
		return;
	memset(&v, 0, sizeof v);
	v.guia = v.lejos = -1;
	v.gente = (int *)ee_calloc(m->n_sources + 1, sizeof *v.gente);
	v.suyo = (int *)ee_calloc(m->n_sources + 1, sizeof *v.suyo);
	v.viaje = (float *)ee_calloc(m->n_sources + 1, sizeof *v.viaje);
	hace_recuento(m, team, &v.r);
	mira_lo_suyo(m, team, &v);
	mira_las_fuentes(m, team, &v);
	prepara_plan(m, team, &v);
	ee_plan_decide(&v.plan, &d);
	memcpy(m->ia[team].reserva, d.reserva, sizeof d.reserva);
	if (d.avanza)
		(void)ee_sk_advance_epoch(m, team);
	if (d.ciudadano)
		ia_encarga(m, team, EE_SK_CITIZEN_ID);
	if (d.soldado)
		ia_encarga(m, team, v.soldado);
	if (d.barco)
		ia_encarga(m, team, v.mar.barco);
	if (d.medico)
		ia_encarga(m, team, v.flota.medico);
	if (d.avion)
		ia_encarga(m, team, v.aire.avion);
	if (d.religioso)
		ia_encarga(m, team, v.religioso);
	if (d.obra == EE_PLAN_MURALLA)
		ia_muralla_actua(m, team, &v.muralla);
	else if (d.obra >= 0)
		ia_construye(m, team, &v, d.obra, v.obra[d.obra]);
	else if (m->civs && !v.plan.en_obras && v.plan.soldados >= c->defensa &&
		(poder = ia_edificio_de_poder(m, team)) != 0)
		ia_construye(m, team, &v, -1, poder);
	ia_maravillas(m, team, v.plan.soldados, v.plan.en_obras, c->defensa);
	if (m->civs)
		ia_mercado(m, team);
	if ((unsigned)m->time % EE_SK_AI_CUIDA == 0) {
		ia_remata(m, team);
		ia_repara(m, team, c->murallas ? 2 : 1);
	}
	if (v.plan.soldados >= c->investiga_desde)
		ia_investiga(m, team);
	if ((unsigned)m->time % EE_SK_AI_MEJORA == 0)
		ia_mejora(m, team, &v.r);
	ia_reparte(m, team, &v, d.reparto);
	if (v.plan.ciudadanos >= ee_plan_ciudadanos(&v.plan) && (unsigned)m->time % 5u == 0)
		ia_puebla(m, team, &v);
	/* la oleada sale cuando hay bastantes sin orden, aunque de la anterior quede alguno
	 * peleando; cada una es mayor, con un tope */
	m->ia[team].atacando = 0;
	ia_explora(m, team, v.mar.aislado);
	if (!v.plan.espera && v.en_casa - c->guardia >= v.plan.oleada && !v.mar.aislado)
		ia_ataca(m, team, c->guardia);
	else if (!v.mar.aislado && v.en_casa >= EE_SK_AI_CON_PRISA && ia_con_prisa(m, team))
		ia_ataca(m, team, 0); /* no hay tiempo de juntar mas: si no caen, se acaba la partida */
	/* mientras espera no embarca a nadie */
	ia_mar_actua(m, team, &v.mar, v.falta, v.plan.espera ? 0 : v.en_casa - c->guardia,
		v.plan.oleada);
	ia_flota_actua(m, team, &v.mar, &v.flota, !v.plan.espera);
	ia_aire_actua(m, team, &v.aire, !v.plan.espera);
	if (m->civs)
		ia_misiles(m, team, !v.plan.espera);
	ia_ayuda(m, team);
	ia_predica(m, team);
	ia_robots(m, team);
	free(v.gente);
	free(v.suyo);
	free(v.viaje);
	free(v.utiles);
}
