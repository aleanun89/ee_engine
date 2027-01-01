/* SPDX-License-Identifier: GPL-3.0-only */
/* La partida y lo que ve cada equipo: niebla de guerra, recuerdos, submarinos ocultos y
 * misiles. Sin `niebla` en la partida se ve todo, que es como jugaba el motor hasta ahora. */
#include "skirmish-guion-interno.h"

#include "ee/ee.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* A cuantas celdas se descubre a los que camufla un Poseidon: las de los tiradores. */
#define CAMUFLAJE_SE_VE 4.0f
/* Cada cuantos pasos se mira quien esta cerca de los que se ocultan por sigilo. */
#define CADA_CERCA 5u
/* Lo que espera el rival para mandar a otro explorador, en segundos. */
#define OTRO_EXPLORADOR 60.0f
/* Hasta donde del punto opuesto a su capital busca primero al enemigo, en celdas. */
#define CERCA_DE_ENFRENTE 30.0f

/* ------------------------------------------------------------ preguntas */

int ee_sk_fog(const ee_sk_match *m)
{
	return m && m->niebla ? m->niebla->modo : EE_SK_MAPA_SIN_REGLAS;
}

int ee_sk_has_fog(const ee_sk_match *m)
{
	return ee_sk_fog(m) >= EE_SK_MAPA_EXPLORADO;
}

const ee_vision *ee_sk_vision(const ee_sk_match *m)
{
	return m && m->niebla ? &m->niebla->vision : NULL;
}

const ee_recuerdos *ee_sk_memories(const ee_sk_match *m)
{
	return m && m->niebla ? &m->niebla->recuerdos : NULL;
}

/* En el borde mismo del mapa ya no hay celda: cuenta la ultima. */
static float dentro(float v, float maximo)
{
	return v < maximo ? v : maximo - 0.01f;
}

int punto_a_la_vista(const ee_sk_match *m, int team, float x, float y)
{
	return !ee_sk_has_fog(m) || ee_vision_estado(&m->niebla->vision, team, dentro(x, m->width),
		dentro(y, m->height)) == EE_A_LA_VISTA;
}

int ee_sk_seen(const ee_sk_match *m, int team, float x, float y)
{
	if (ee_sk_guion_ve_todo(m, team))
		return EE_A_LA_VISTA;
	return ee_sk_has_fog(m) ? ee_vision_estado(&m->niebla->vision, team, dentro(x, m->width),
		dentro(y, m->height)) : EE_A_LA_VISTA;
}

/* Medio lado de la huella de un edificio en la rejilla, sin contar su giro. */
static float medio_lado(const ee_sk_match *m, uint32_t type_id)
{
	return 0.5f * EE_SK_CELDA_JUEGO * (float)lado_huella(m, type_id);
}

/* Propio: un portaaviones ve cuatro veces mas que en los datos (4 celdas), con sus radares, y los
 * aviones, algo mas de la mitad mas (7 u 8). El del espacio ya ve 9. */
#define VISTA_PORTAAVIONES 4.0f
#define VISTA_PORTAAVIONES_ESPACIAL 2.0f
#define VISTA_AVION 1.6f

static float ve_de_mas(const ee_economy_object *o)
{
	return !o ? 1.0f : o->id == EE_SK_CARRIER_ID || o->id == EE_SK_CARRIER_2_ID ? VISTA_PORTAAVIONES :
		o->id == EE_SK_SPACE_CARRIER_ID ? VISTA_PORTAAVIONES_ESPACIAL :
		o->air == EE_AIR_PLANE ? VISTA_AVION : 1.0f;
}

float ee_sk_sight(const ee_sk_match *m, int team, uint32_t type_id, int building)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, type_id) : NULL;

	return ee_sk_sight_data(m, team, type_id, building) +
		(o ? o->sight * (ve_de_mas(o) - 1.0f) * EE_SK_CELDA_JUEGO : 0.0f);
}

float ee_sk_sight_data(const ee_sk_match *m, int team, uint32_t type_id, int building)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, type_id) : NULL;
	float celdas = o && o->sight > 0.0f ? o->sight : EE_VISION_SIN_DATO;

	/* un edificio mira desde sus paredes, como tira: los hay mas anchos que lo que ven */
	return (celdas + bono_vista(m, team, type_id)) * EE_SK_CELDA_JUEGO +
		(building ? medio_lado(m, type_id) : 0.0f);
}

float ee_sk_sonar(const ee_sk_match *m, int team, uint32_t type_id)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, type_id) : NULL;
	float celdas = o ? ee_sigilo_sonar(&m->sigilo, m->economy, o) : 0.0f;

	return celdas > 0.0f ? (celdas + bono_vista(m, team, type_id)) * EE_SK_CELDA_JUEGO : 0.0f;
}

static int clase_oculta(const ee_sk_match *m, const ee_sk_entity *e)
{
	int clase = m->sigilo.n && m->economy && !e->building ?
		ee_oculto_clase(&m->sigilo, ee_economy_get(m->economy, e->type_id)) : EE_OCULTO_NO;

	return clase == EE_OCULTO_NO && (e->camuflado > 0.0f || civ_oculta(m, e)) ? EE_OCULTO_SIGILO : clase;
}

/* Los que saben de un edificio sin verlo: por su Biblioteca, o la de un aliado, y todos si es una
 * maravilla con el reloj de la victoria en marcha, para que se pueda evitar (regla propia). */
static ee_jugadores lo_saben(const ee_sk_match *m, const ee_sk_entity *o)
{
	ee_jugadores quienes = 0;
	int k, a;

	if (o->building && m->maravillas_falta[o->team] > 0.0f && ee_sk_wonder_kind(m, o->type_id))
		for (k = 0; k < m->n_jugadores; k++)
			quienes |= EE_JUGADOR(k);

	for (a = 0; o->building && a < m->n_jugadores; a++)
		if (ee_sk_wonder(m, a, EE_SK_MARAVILLA_BIBLIOTECA) && ee_sk_enemigos(m, a, o->team))
			for (k = 0; k < m->n_jugadores; k++)
				if (k == a || ee_sk_aliados(m, a, k))
					quienes |= EE_JUGADOR(k);
	return quienes;
}

static ee_jugadores quien_ve(const ee_sk_match *m, const ee_sk_entity *o)
{
	if (o->tapado)
		return ee_vision_companeros(&m->niebla->vision, o->team);
	return lo_saben(m, o) | ee_oculto_quien_ve(&o->oculto, clase_oculta(m, o), &m->niebla->vision, o->team,
		dentro(o->x, m->width), dentro(o->y, m->height), o->building ? medio_lado(m, o->type_id) : 0.0f);
}

int ee_sk_can_see(const ee_sk_match *m, int team, const ee_sk_entity *o)
{
	if (!m || !m->niebla || m->niebla->en_vista || o->team == team)
		return 1;
	if (o->building || o->tapado)
		return (quien_ve(m, o) & EE_JUGADOR(team)) != 0;
	return ee_oculto_ve(&o->oculto, clase_oculta(m, o), &m->niebla->vision, o->team, team,
		dentro(o->x, m->width), dentro(o->y, m->height));
}

/* 1 si el recuerdo es de esa entidad, tal como esta ahora. */
static int es_el_mismo(const ee_recuerdo *r, const ee_sk_entity *o)
{
	float dx = r->foto.x - o->x, dy = r->foto.y - o->y;

	return o->alive && o->building && !r->foto.movil && r->foto.dueno == o->team &&
		dx * dx + dy * dy < 0.25f;
}

int ee_sk_remembers(const ee_sk_match *m, int team, const ee_sk_entity *o)
{
	const ee_recuerdo *r;

	if (!m || !ee_sk_has_fog(m) || m->niebla->en_vista || !o->building || o->team == team)
		return 0;
	/* donde ve que no hay nada, no hay nada que recordar */
	if (o->tapado && (ee_vision_quien_ve(&m->niebla->vision, dentro(o->x, m->width),
		dentro(o->y, m->height), medio_lado(m, o->type_id)) & EE_JUGADOR(team)))
		return 0;
	r = ee_recuerdos_busca(&m->niebla->recuerdos, (size_t)(o - m->entities), team);
	return r && es_el_mismo(r, o);
}

int lo_conoce(const ee_sk_match *m, int team, const ee_sk_entity *o)
{
	return ee_sk_can_see(m, team, o) || ee_sk_remembers(m, team, o);
}

/* ------------------------------------------------------------- recuerdos */

/* Lo que el dibujo necesita de un edificio, en los 32 bits de ee_foto.aspecto. */
static uint32_t aspecto_de(const ee_sk_entity *e)
{
	uint32_t obra = 0;

	if (e->under_construction && e->build_total > 0.0f) {
		float hecho = 15.0f * (1.0f - e->build_left / e->build_total);

		obra = 16u | (uint32_t)(hecho > 0.0f ? hecho : 0.0f);
		/* sin empezar es distinto de recien empezada: solo se marca el sitio */
		if (e->build_left < e->build_total && obra == 16u)
			obra = 17u;
	}
	return obra | (uint32_t)(e->muro & 3) << 5 | (uint32_t)(e->pieza & 15) << 7 |
		(uint32_t)(e->puerta & 7) << 11 | (e->abertura > 0.5f ? 1u << 14 : 0u);
}

static int foto_de(const void *datos, size_t i, ee_foto *f)
{
	const ee_sk_match *m = (const ee_sk_match *)datos;
	const ee_sk_entity *e = &m->entities[i];
	int j;

	/* de lo tapado no se apunta nada, y quien mire alli olvida lo que hubiera */
	if (!e->alive || ee_sk_aboard(e) || e->tapado)
		return 0;
	memset(f, 0, sizeof *f);
	f->tipo = e->type_id;
	f->dueno = e->team;
	f->x = e->x;
	f->y = e->y;
	f->dir_x = e->dir_x;
	f->dir_y = e->dir_y;
	f->vida = e->max_hp > 0.0f ? e->hp / e->max_hp : 1.0f;
	f->movil = !e->building;
	f->la_ven = quien_ve(m, e);
	if (!e->building)
		return 1;
	f->aspecto = aspecto_de(e);
	f->medio = medio_lado(m, e->type_id);
	for (j = 0; j < m->n_jugadores; j++)
		if (f->la_ven & EE_JUGADOR(j))
			m->niebla->epoca_vista[j][e->team] = m->epoch[e->team];
	return 1;
}

/* La entidad que se dibuja en lugar de un edificio que ya no se ve. */
static void recordado(const ee_sk_match *m, const ee_recuerdo *r, ee_sk_entity *e)
{
	uint32_t a = r->foto.aspecto;
	ee_sk_stats stats;

	memset(e, 0, sizeof *e);
	e->type_id = r->foto.tipo;
	e->team = r->foto.dueno;
	e->alive = e->building = 1;
	e->x = e->goal_x = r->foto.x;
	e->y = e->goal_y = r->foto.y;
	e->dir_x = r->foto.dir_x;
	e->dir_y = r->foto.dir_y;
	ee_sk_stats_of(m, e->type_id, 1, &stats);
	e->max_hp = stats.hp;
	e->hp = stats.hp * r->foto.vida;
	e->target = e->source = e->build_site = e->base = e->pendiente = -1;
	e->puerto[0] = e->puerto[1] = -1;
	e->muro = (int)(a >> 5 & 3u);
	e->pieza = (int)(a >> 7 & 15u);
	e->puerta = (int)(a >> 11 & 7u);
	e->abertura = a >> 14 & 1u ? 1.0f : 0.0f;
	if (a & 16u) {
		e->under_construction = 1;
		e->build_total = 16.0f;
		e->build_left = 16.0f - (float)(a & 15u);
	}
}

void ee_sk_view_begin(ee_sk_match *m, int team)
{
	struct ee_sk_niebla *q = m ? m->niebla : NULL;
	size_t i, n, caben;
	int k;

	if (!q || q->en_vista)
		return;
	n = m->n_entities;
	caben = n + q->recuerdos.n;
	if (caben > EE_SK_MAX_ENTITIES)
		caben = EE_SK_MAX_ENTITIES;
	if (caben > q->caben) {
		q->caben = caben + caben / 4 + 64;
		q->copia = (ee_sk_entity *)ee_realloc(q->copia, q->caben * sizeof *q->copia);
		q->recuerdo_de = (int *)ee_realloc(q->recuerdo_de, q->caben * sizeof *q->recuerdo_de);
	}
	for (i = 0; i < n; i++) {
		q->recuerdo_de[i] = -1;
		q->copia[i] = m->entities[i];
		if (q->copia[i].alive && !ee_sk_guion_ve_todo(m, team) &&
			!ee_sk_can_see(m, team, &m->entities[i]))
			q->copia[i].alive = 0;
	}
	for (i = 0; ee_sk_has_fog(m) && i < q->recuerdos.n; i++) {
		const ee_recuerdo *r = ee_recuerdos_de(&q->recuerdos, i, team);
		size_t hueco;

		if (!r || r->foto.movil)
			continue;
		hueco = (size_t)r->entidad;
		if (hueco < n && q->copia[hueco].alive) {
			if (es_el_mismo(r, &q->copia[hueco]))
				continue; /* se esta viendo */
			hueco = n; /* otra entidad usa ahora su hueco */
		}
		if (hueco >= n) {
			if (n >= caben)
				continue;
			hueco = n++;
		}
		recordado(m, r, &q->copia[hueco]);
		q->recuerdo_de[hueco] = (int)i;
	}
	q->reales = m->entities;
	q->n_reales = m->n_entities;
	m->entities = q->copia;
	m->n_entities = n;
	for (k = 0; k < m->n_jugadores; k++) {
		q->epocas[k] = m->epoch[k];
		if (k != team && ee_sk_has_fog(m))
			m->epoch[k] = q->epoca_vista[team][k];
	}
	q->en_vista = 1;
}

void ee_sk_view_end(ee_sk_match *m)
{
	struct ee_sk_niebla *q = m ? m->niebla : NULL;

	if (!q || !q->en_vista)
		return;
	m->entities = q->reales;
	m->n_entities = q->n_reales;
	memcpy(m->epoch, q->epocas, sizeof q->epocas);
	q->en_vista = 0;
}

int ee_sk_in_view(const ee_sk_match *m)
{
	return m && m->niebla && m->niebla->en_vista;
}

int ee_sk_view_memory(const ee_sk_match *m, int i)
{
	return m && m->niebla && m->niebla->en_vista && i >= 0 && (size_t)i < m->n_entities ?
		m->niebla->recuerdo_de[i] : -1;
}

void ee_sk_order_attack_memory(ee_sk_match *m, int team, const int *sel, size_t n, int recuerdo)
{
	const ee_recuerdo *r = recuerdo >= 0 && ee_sk_memories(m) ?
		ee_recuerdos_de(ee_sk_memories(m), (size_t)recuerdo, team) : NULL;

	if (!r)
		return;
	if ((size_t)r->entidad < m->n_entities && es_el_mismo(r, &m->entities[r->entidad]))
		ee_sk_order_attack(m, team, sel, n, r->entidad);
	else /* ya no esta, pero no se sabe hasta llegar */
		ee_sk_order_attack_move(m, team, sel, n, r->foto.x, r->foto.y);
}

/* ---------------------------------------------------------------- vision */

int ee_sk_set_stealth(ee_sk_match *m, ee_ssa *datos)
{
	ee_sigilo_libera(&m->sigilo);
	return ee_sigilo_carga(datos, &m->sigilo);
}

static int es_agua(const void *datos, float x, float y)
{
	const ee_sk_match *m = (const ee_sk_match *)datos;

	return m->suelo && m->suelo(m->suelo_datos, x, y) == EE_SK_SUELO_AGUA;
}

/* De donde mira cada uno. Ni las obras ni los que van dentro de otro ven nada. */
static int ojo_de(const void *datos, size_t i, ee_vision_ojo *ojo)
{
	const ee_sk_match *m = (const ee_sk_match *)datos;
	const ee_sk_entity *e = &m->entities[i];

	if (!e->alive || e->under_construction || e->muro || ee_sk_aboard(e) ||
		(e->aire == EE_AIR_PLANE && e->altura <= 0.0f && e->base >= 0))
		return 0;
	ojo->x = e->x;
	ojo->y = e->y;
	ojo->radio = ee_sk_sight(m, e->team, e->type_id, e->building);
	ojo->sonar = ee_sk_sonar(m, e->team, e->type_id);
	ojo->jugador = e->team;
	if (ee_sk_wonder_kind(m, e->type_id) == EE_SK_MARAVILLA_FARO) {
		ojo->lejos = EE_SK_FARO_ALCANCE * EE_SK_CELDA_JUEGO;
		ojo->cuenta = es_agua;
	}
	return 1;
}

/* Lo que se conoce al empezar: los alrededores de cada centro. */
static int ojo_inicial(const void *datos, size_t i, ee_vision_ojo *ojo)
{
	const ee_sk_match *m = (const ee_sk_match *)datos;
	const ee_sk_entity *e = &m->entities[i];

	if (!ojo_de(datos, i, ojo))
		return 0;
	if (e->type_id == EE_SK_CAPITAL_ID || e->type_id == EE_SK_TOWN_CENTER_ID ||
		e->type_id == EE_SK_SETTLEMENT_ID)
		ojo->radio = fmaxf(ojo->radio, EE_VISION_INICIO * EE_SK_CELDA_JUEGO);
	return 1;
}

/* En las misiones cada uno ve lo suyo: el editor tiene una casilla para compartir la vista con los
 * aliados, y hay guiones que esperan a que el jugador encuentre una aldea o un camion aliados. */
void comparte_vista(const ee_sk_match *m, ee_vision *v)
{
	int k;

	for (k = 0; k < m->n_jugadores; k++)
		ee_vision_alia(v, k, m->guion ? EE_JUGADOR(k) : (ee_jugadores)m->alianzas.aliados[k]);
}

void niebla_libera(ee_sk_match *m)
{
	struct ee_sk_niebla *q = m->niebla;

	if (!q)
		return;
	ee_sk_view_end(m);
	ee_vision_libera(&q->vision);
	ee_recuerdos_libera(&q->recuerdos);
	free(q->copia);
	free(q->recuerdo_de);
	free(q);
	m->niebla = NULL;
}

void ee_sk_set_fog(ee_sk_match *m, int modo)
{
	struct ee_sk_niebla *q;
	int habia, i, j;

	if (!m)
		return;
	habia = ee_sk_has_fog(m);
	niebla_libera(m);
	if (modo > EE_SK_MAPA_SIN_REGLAS && modo <= EE_SK_MAPA_POR_EXPLORAR) {
		q = (struct ee_sk_niebla *)ee_calloc(1, sizeof *q);
		if (ee_vision_crea(&q->vision, m->width, m->height, 1) != 0) {
			free(q);
		} else {
			m->niebla = q;
			q->modo = modo;
			q->vision.sin_niebla = modo == EE_SK_MAPA_VISIBLE;
			ee_recuerdos_crea(&q->recuerdos);
			for (i = 0; i < m->n_jugadores; i++)
				for (j = 0; j < m->n_jugadores; j++)
					q->epoca_vista[i][j] = m->epoch[j];
			if (modo == EE_SK_MAPA_EXPLORADO)
				ee_vision_revela(&q->vision, 0xffffu);
			comparte_vista(m, &q->vision);
			ee_vision_completa(&q->vision, ojo_inicial, m, m->n_entities);
			ee_vision_completa(&q->vision, ojo_de, m, m->n_entities);
			if (ee_sk_has_fog(m))
				ee_recuerdos_completa(&q->recuerdos, &q->vision, foto_de, m, m->n_entities,
					m->time);
		}
	}
	/* con niebla se ofrecen las tecnologias que hacen ver mas lejos */
	if (habia != ee_sk_has_fog(m) && m->techtree)
		calcula_ofertas(m, m->techtree);
}

void ee_sk_reveal(ee_sk_match *m, int team)
{
	if (m && m->niebla && team >= 0 && team < m->n_jugadores)
		ee_vision_revela(&m->niebla->vision, EE_JUGADOR(team));
}

/* Quien tiene a alguien a la distancia a la que se descubre a este. */
static ee_jugadores los_de_cerca(ee_sk_match *m, const ee_sk_entity *e)
{
	float radio = ee_sigilo_de(&m->sigilo, e->type_id)->sigilo * EE_SK_CELDA_JUEGO;
	ee_jugadores quienes = 0;
	int team, *lista;

	if (!(radio > 0.0f))
		radio = CAMUFLAJE_SE_VE * EE_SK_CELDA_JUEGO;
	for (team = 0; team < m->n_jugadores; team++)
		if (team != e->team && los_de_alrededor(m, team, e->x, e->y, radio, &lista))
			quienes |= EE_JUGADOR(team);
	return quienes;
}

void niebla_paso(ee_sk_match *m, float dt)
{
	struct ee_sk_niebla *q = m->niebla;
	size_t i;

	if (!q)
		return;
	(void)ee_vision_paso(&q->vision, ojo_de, m, m->n_entities, dt);
	camuflaje_paso(m, dt);
	for (i = 0; i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];

		if (!e->alive || e->building)
			continue;
		ee_oculto_paso(&e->oculto, dt);
		if ((m->ticks + i) % CADA_CERCA == 0 && clase_oculta(m, e) == EE_OCULTO_SIGILO)
			e->oculto.cerca = los_de_cerca(m, e);
	}
	if (ee_sk_has_fog(m))
		ee_recuerdos_paso(&q->recuerdos, &q->vision, foto_de, m, m->n_entities, m->time, dt);
}

void delata(ee_sk_match *m, ee_sk_entity *e, int atacado)
{
	if (m->niebla && clase_oculta(m, e) != EE_OCULTO_NO)
		ee_oculto_ataca(&e->oculto, &m->niebla->vision, atacado, e->x, e->y);
}

int pierde_de_vista(ee_sk_match *m, ee_sk_entity *e)
{
	float dx = e->goal_x - e->x, dy = e->goal_y - e->y;

	if (!ee_sk_has_fog(m) || dx * dx + dy * dy < 4.0f ||
		ee_sk_seen(m, e->team, e->goal_x, e->goal_y) == EE_A_LA_VISTA)
		return 0;
	e->state = EE_SK_MOVE;
	e->modo = EE_SK_MODO_ATACA;
	e->target = e->pendiente = -1;
	e->ronda_va = 0;
	e->ronda[0][0] = e->goal_x;
	e->ronda[0][1] = e->goal_y;
	e->ronda[1][0] = e->x;
	e->ronda[1][1] = e->y;
	e->sin_perseguir = 0.0f;
	return 1;
}

/* --------------------------------------------------------------- misiles */

int ee_sk_is_launcher(const ee_sk_match *m, const ee_sk_entity *e, ee_misil_tipo *t)
{
	const ee_economy_object *o;
	ee_misil_tipo suyo;

	if (e->type_id == EE_SK_BASE_MISILES_ID)
		return tipo_icbm(m, e, t);
	if (!m->sigilo.n || !m->economy || e->building || e->aire)
		return 0;
	o = ee_economy_get(m->economy, e->type_id);
	if (!o || o->family != EE_FAMILIA_SUBMARINO || ee_misil_tipo_de(m->economy, &m->sigilo,
		e->type_id, EE_SK_CELDA_JUEGO, EE_SK_VELOCIDAD, &suyo) != 0)
		return 0;
	suyo.golpe += bono_ataque(m, e->team, e->type_id);
	suyo.alcance *= 1.0f + parte_mejorada(m, e->team, e->type_id, EE_MEJORA_ALCANCE) +
		ee_sk_civ_part(m, e->team, e->type_id, EE_CIV_ALCANCE);
	if (t)
		*t = suyo;
	return 1;
}

/* Los equipos con algo a `radio` de ese punto. */
static ee_jugadores amenazados(const ee_sk_match *m, float x, float y, float radio)
{
	ee_jugadores quienes = 0;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		float dx = e->x - x, dy = e->y - y, r = radio + (e->building ?
			medio_lado(m, e->type_id) : 0.0f);

		if (e->alive && dx * dx + dy * dy <= r * r)
			quienes |= EE_JUGADOR(e->team);
	}
	return quienes;
}

int lanza_a(ee_sk_match *m, ee_sk_entity *e, float x, float y, int a_objetivo)
{
	ee_misil_tipo t;
	int estado;

	if (!ee_sk_is_launcher(m, e, &t))
		return EE_MISIL_FUERA;
	if (!(x >= 0.0f) || !(y >= 0.0f) || !(x < m->width) || !(y < m->height))
		return EE_MISIL_FUERA;
	estado = ee_misil_puede(&t, ee_sk_vision(m), e->team, e->recarga, e->x, e->y, x, y,
		a_objetivo);
	if (estado != EE_MISIL_OK)
		return estado;
	ee_misiles_lanza(&m->misiles, &t, (int)(e - m->entities), e->team, e->x, e->y, x, y,
		amenazados(m, x, y, t.radio + EE_MISIL_AVISO));
	e->recarga = t.recarga;
	if (e->misiles > 0)
		e->misiles--;
	delata(m, e, -1);
	return EE_MISIL_OK;
}

int ee_sk_order_missile(ee_sk_match *m, int team, const int *sel, size_t n, float x, float y,
		float *falta)
{
	int mejor = -1, motivo = -1;
	float mejor_d = 0.0f, espera = 0.0f;
	size_t i;

	for (i = 0; m && sel && i < n; i++) {
		const ee_sk_entity *e;
		ee_misil_tipo t;
		float dx, dy, d;
		int estado;

		if (sel[i] < 0 || (size_t)sel[i] >= m->n_entities)
			continue;
		e = &m->entities[sel[i]];
		if (!e->alive || e->team != team || !ee_sk_is_launcher(m, e, &t))
			continue;
		dx = e->x - x;
		dy = e->y - y;
		d = dx * dx + dy * dy;
		estado = !(x >= 0.0f) || !(y >= 0.0f) || !(x < m->width) || !(y < m->height) ?
			EE_MISIL_FUERA : ee_misil_puede(&t, ee_sk_vision(m), team, e->recarga, e->x, e->y,
			x, y, 0);
		if (estado != EE_MISIL_OK) {
			/* de los que no pueden, cuenta el que solo tiene que esperar */
			if (motivo < 0 || (estado == EE_MISIL_RECARGA && (motivo != EE_MISIL_RECARGA ||
				e->recarga < espera))) {
				motivo = estado;
				espera = estado == EE_MISIL_RECARGA ? e->recarga : 0.0f;
			}
			continue;
		}
		if (mejor < 0 || d < mejor_d) {
			mejor = sel[i];
			mejor_d = d;
		}
	}
	if (falta)
		*falta = mejor >= 0 ? 0.0f : espera;
	return mejor < 0 ? motivo : lanza_a(m, &m->entities[mejor], x, y, 0);
}

/* Lo que queda dentro de la explosion recibe el golpe entero. */
static void estalla(void *datos, const ee_misil *q)
{
	ee_sk_match *m = (ee_sk_match *)datos;
	ee_sk_estallido *s = &m->estallidos[m->n_estallidos++ % EE_SK_ESTALLIDOS];
	int team, *lista;
	size_t i, j, n;

	s->x = q->x1;
	s->y = q->y1;
	s->radio = q->tipo.radio;
	s->cuando = m->time;
	s->equipo = q->jugador;
	for (team = 0; team < m->n_jugadores; team++) {
		if (!EE_MISIL_DANA_PROPIOS && (ee_vision_companeros(ee_sk_vision(m), q->jugador) &
			EE_JUGADOR(team)))
			continue;
		/* 8: por encima del medio lado de cualquier edificio */
		n = los_de_alrededor(m, team, q->x1, q->y1, q->tipo.radio + 8.0f, &lista);
		for (i = 0; i < n; i++) {
			const ee_sk_entity *o = &m->entities[lista[i]];
			float dx = o->x - q->x1, dy = o->y - q->y1, d = sqrtf(dx * dx + dy * dy), dano;

			if (!o->alive)
				continue;
			if (o->building) {
				ee_sk_footprint h;

				ee_sk_footprint_of(m, o, &h);
				d = ee_misil_a_la_huella(q->x1, q->y1, h.x, h.y, h.eje_x, h.eje_y, h.medio_a,
					h.medio_b);
			}
			if (d > q->tipo.radio)
				continue;
			/* una puerta se dana entera con un solo golpe */
			for (j = 0; o->grupo && j < i; j++)
				if (m->entities[lista[j]].grupo == o->grupo)
					break;
			if (o->grupo && j < i)
				continue;
			dano = ee_misil_dano(m->economy, &q->tipo, ee_economy_get(m->economy, o->type_id));
			if (dano > 0.0f)
				dana(m, lista[i], dano);
		}
	}
}

void misiles_paso(ee_sk_match *m, float dt)
{
	size_t i;

	if (!m->sigilo.n)
		return;
	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].recarga > 0.0f)
			m->entities[i].recarga -= dt;
	if (m->civs && m->misiles.n)
		derriba_misiles(m);
	if (m->misiles.n)
		ee_misiles_paso(&m->misiles, dt, estalla, m);
}

/* ------------------------------------------------------------- explorar */

typedef struct {
	const ee_sk_match *m;
	int clase, zona, otra;
} camino_explorador;

static int llega_andando(const void *datos, float x, float y)
{
	const camino_explorador *c = (const camino_explorador *)datos;
	int zona = ee_paths_zone(c->m->caminos, c->clase, celda_en(c->m, x, y));

	return c->otra ? zona && zona != c->zona : zona == c->zona;
}

int por_explorar_en(const ee_sk_match *m, int team, int clase, int zona, int otra, float x0,
		float y0, float *x, float *y)
{
	camino_explorador c;

	if (!ee_sk_has_fog(m))
		return -1;
	c.m = m;
	c.clase = clase;
	c.zona = zona;
	c.otra = otra;
	return ee_vision_por_explorar(&m->niebla->vision, team, x0, y0,
		m->caminos && clase >= 0 && zona ? llega_andando : NULL, &c, x, y);
}

static int zona_de(const ee_sk_match *m, const ee_sk_entity *e, int clase)
{
	return m->caminos && clase >= 0 ?
		ee_paths_zone(m->caminos, clase, celda_en(m, e->x, e->y)) : 0;
}

int por_explorar_desde(const ee_sk_match *m, const ee_sk_entity *e, float x0, float y0, float *x,
		float *y)
{
	int clase = clase_de(m, e);

	return por_explorar_en(m, e->team, clase, zona_de(m, e, clase), 0, x0, y0, x, y);
}

int por_explorar(const ee_sk_match *m, const ee_sk_entity *e, float *x, float *y)
{
	return por_explorar_desde(m, e, e->x, e->y, x, y);
}

void enfrente(const ee_sk_match *m, int team, float *x, float *y)
{
	const ee_sk_entity *capital = &m->entities[m->capital[team]];

	*x = m->width - capital->x;
	*y = m->height - capital->y;
}

int por_buscar(const ee_sk_match *m, const ee_sk_entity *e, float *x, float *y)
{
	int clase = clase_de(m, e), que;
	float ex, ey, dx, dy;

	enfrente(m, e->team, &ex, &ey);
	que = por_explorar_en(m, e->team, clase, zona_de(m, e, clase), 0, ex, ey, x, y);
	dx = *x - ex;
	dy = *y - ey;
	if (que == EE_SIN_EXPLORAR && dx * dx + dy * dy < CERCA_DE_ENFRENTE * CERCA_DE_ENFRENTE)
		return que;
	return por_explorar(m, e, x, y);
}

/* 1 si conoce algun edificio enemigo. */
static int conoce_edificios(const ee_sk_match *m, int team)
{
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && es_rival(m, team, m->entities[i].team) && m->entities[i].building &&
			!m->entities[i].muro && lo_conoce(m, team, &m->entities[i]))
			return 1;
	return 0;
}

/* Un soldado recorre el mapa hasta que no queda nada por ver a donde llegue andando y, si aun
 * no conoce ningun edificio enemigo, sigue dando vueltas, salvo si se le busca al otro lado del
 * mar. */
void ia_explora(ee_sk_match *m, int team, int aislado)
{
	ee_sk_ia *q = &m->ia[team];
	ee_sk_entity *e;
	float x, y;
	size_t i;
	int que;

	if (!ee_sk_has_fog(m))
		return;
	if (q->explorador >= 0) {
		e = &m->entities[q->explorador];
		if (!e->alive || e->team != team || e->building || ee_sk_is_builder(m, e)) {
			q->explorador = -1;
			q->explorador_hora = m->time + OTRO_EXPLORADOR;
		}
	}
	for (i = 0; q->explorador < 0 && m->time >= q->explorador_hora && i < m->n_entities; i++) {
		e = &m->entities[i];
		if (e->alive && e->team == team && !e->building && !e->aire && e->state == EE_SK_IDLE &&
			!ee_sk_is_builder(m, e) && !ee_sk_is_vessel(m, e))
			q->explorador = (int)i;
	}
	if (q->explorador < 0 || m->entities[q->explorador].state != EE_SK_IDLE)
		return;
	que = por_explorar(m, &m->entities[q->explorador], &x, &y);
	if (que == EE_SIN_EXPLORAR || (que == EE_EXPLORADO && !aislado &&
		!conoce_edificios(m, team))) {
		ee_sk_order_move(m, team, &q->explorador, 1, x, y);
		return;
	}
	q->explorador = -1; /* ya no hace falta: vuelve a ser un soldado mas */
	q->explorador_hora = m->time + 2.0f * OTRO_EXPLORADOR;
}
