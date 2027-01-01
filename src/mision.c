/* SPDX-License-Identifier: GPL-3.0-only */
/* Una mision de campana, lista para jugar; ver ee/mision.h y docs/CAMPANAS.md. */
#include "skirmish-guion-interno.h"

#include "ee/ee.h"
#include "ee/mision.h"

#include <stdlib.h>
#include <string.h>

#define JUGADORES (EE_SCN_MAX_PLAYERS + 1) /* el 0 es el mundo */

/* ----------------------------------------------------------------- reparto */

static void cita_jugador(uint32_t seleccion, unsigned citas[JUGADORES])
{
	uint32_t j = seleccion - EE_GJ_JUGADOR_1 + 1u;

	if (seleccion >= EE_GJ_JUGADOR_1 && j < JUGADORES)
		citas[j]++;
}

/* A que jugadores nombra el guion, sin contar los objetos elegidos en el mapa, que son suyos. */
static void cuenta_citas(const ee_guion *g, unsigned citas[JUGADORES])
{
	uint32_t i;

	for (i = 0; i < g->n_condiciones; i++) {
		const ee_guion_condicion *c = &g->condiciones[i];

		if (c->tipo == EE_GC_JUGADOR || c->tipo == EE_GC_TECNOLOGIA || c->tipo == EE_GC_DIPLOMACIA)
			cita_jugador(c->jugador, citas);
		if (c->tipo == EE_GC_DIPLOMACIA)
			cita_jugador(c->jugador2, citas);
	}
	for (i = 0; i < g->n_efectos; i++) {
		const ee_guion_efecto *e = &g->efectos[i];

		if (e->clase == EE_GE_JUGADOR)
			cita_jugador(e->jugador, citas);
		if (e->clase == EE_GE_JUGADOR && e->accion == EE_GP_DIPLOMACIA)
			cita_jugador(e->jugador2, citas);
		if (e->clase == EE_GE_OBJETO && e->accion == EE_GO_DUENO)
			cita_jugador(e->dueno, citas);
	}
	for (i = 0; i < g->n_objetos; i++)
		if (!g->objetos[i].en_mapa && !g->objetos[i].n_refs)
			cita_jugador(g->objetos[i].dueno, citas);
}

static int son_aliados(const ee_scn_bando *const de[JUGADORES], int a, int b)
{
	return a == b || (de[a] && de[b] && de[a]->relacion[b] == EE_SCN_ALIADO);
}

/* Con quien se junta el que no cabe: el que mas se le parezca en alianzas, y no el jugador 1. */
static int se_junta_con(const ee_scn_bando *const de[JUGADORES], const int sitio[JUGADORES], int a)
{
	int k, j, mejor = 1, puntos = -1;

	for (k = 2; k < JUGADORES; k++) {
		int p = 0;

		if (k == a || sitio[k] < 0)
			continue;
		p += 1000 * (son_aliados(de, a, 1) == son_aliados(de, k, 1)) + 100 * son_aliados(de, a, k);
		for (j = 2; j < JUGADORES; j++)
			p += sitio[j] >= 0 && son_aliados(de, a, j) == son_aliados(de, k, j);
		if (p > puntos) {
			puntos = p;
			mejor = k;
		}
	}
	return mejor;
}

int ee_mision_reparte(const ee_scn *s, const ee_guion *g, ee_escenario_reparto *r)
{
	ee_scn_bando *bandos;
	const ee_scn_bando *de[JUGADORES] = { NULL };
	ee_scn_unidad *unidades = NULL;
	unsigned cosas[JUGADORES] = { 0 }, citas[JUGADORES] = { 0 };
	int sitio[JUGADORES], destino[JUGADORES], n_bandos = 0, n = 0, j, k;
	size_t n_unidades = 0, i;

	memset(r, 0, sizeof *r);
	if (!s || !g || ee_scn_get_units(s, &unidades, &n_unidades) != 0)
		return -1;
	for (i = 0; i < n_unidades; i++)
		if (unidades[i].o.player < JUGADORES)
			cosas[unidades[i].o.player]++;
	free(unidades);
	bandos = (ee_scn_bando *)ee_calloc(EE_SCN_MAX_PLAYERS, sizeof *bandos);
	if (ee_scn_get_bandos(s, bandos, EE_SCN_MAX_PLAYERS, &n_bandos) != 0) {
		free(bandos);
		return -1;
	}
	for (k = 0; k < n_bandos; k++)
		if (bandos[k].player >= 1 && bandos[k].player < JUGADORES)
			de[bandos[k].player] = &bandos[k];
	cuenta_citas(g, citas);
	sitio[0] = -1;
	for (k = 1; k < JUGADORES; k++) {
		destino[k] = k;
		sitio[k] = de[k] && (k == 1 || cosas[k] || citas[k]) ? 0 : -1;
		n += sitio[k] == 0;
	}
	/* si no caben, sobra el que menos pinta: citas y luego cosas */
	for (; n > EE_SK_TEAMS - 1; n--) {
		int menor = 0;

		for (k = 2; k < JUGADORES; k++)
			if (sitio[k] >= 0 && (!menor || cosas[k] + 100u * citas[k] <
				cosas[menor] + 100u * citas[menor]))
				menor = k;
		sitio[menor] = -1;
		destino[menor] = se_junta_con(de, sitio, menor);
		cosas[destino[menor]] += cosas[menor];
		r->juntados++;
	}
	for (k = 1; k < JUGADORES; k++)
		if (sitio[k] >= 0) {
			sitio[k] = r->n++;
			r->jugador[sitio[k]] = k;
			r->objetos[sitio[k]] = cosas[k];
			r->epoca[sitio[k]] = de[k]->epoca_plan;
			memcpy(r->nombre[sitio[k]], de[k]->name, sizeof r->nombre[0]);
			memcpy(r->color[sitio[k]], de[k]->color, sizeof r->color[0]);
		}
	r->con_bandos = 1;
	for (k = 1; k < JUGADORES; k++) {
		int en = k, vueltas;

		for (vueltas = 0; sitio[en] < 0 && destino[en] != en && vueltas < JUGADORES; vueltas++)
			en = destino[en];
		r->sitio[k] = sitio[en];
	}
	for (j = 0; j < r->n; j++)
		for (k = 0; k < r->n; k++)
			if (son_aliados(de, r->jugador[j], r->jugador[k]))
				r->relacion[j][k] = EE_REL_ALIADO;
	/* el mundo, el ultimo: enemigo de todos, como en el escenario */
	r->sitio[0] = r->n;
	r->jugador[r->n] = 0;
	r->objetos[r->n] = cosas[0];
	r->epoca[r->n] = -1;
	r->relacion[r->n][r->n] = EE_REL_ALIADO;
	strcpy(r->nombre[r->n], "Mundo");
	r->n++;
	free(bandos);
	return 0;
}

/* ---------------------------------------------------------------- unidades */

int ee_mision_fuentes(const ee_scn *s, const ee_economy_db *economia, ee_scn_object_placement **v,
		size_t *n)
{
	ee_scn_terrain t;
	size_t i, van = 0;

	*v = NULL;
	*n = 0;
	if (!economia || ee_scn_get_terrain(s, &t) != 0 ||
		ee_scn_get_map_objects(s, v, n) != 0)
		return -1;
	for (i = 0; i < *n; i++) {
		const ee_scn_object_placement *p = &(*v)[i];
		const ee_economy_object *o = ee_economy_get(economia, p->object_id);
		float x, y;

		/* de lo que no es de nadie, solo los peces: lo demas son unidades del mundo */
		if (!o || (p->owner_raw == EE_SCN_OWNER_NEUTRAL && o->id != EE_FISH_ID) ||
			o->resource_type < EE_RESOURCE_FOOD || o->resource_type > EE_RESOURCE_IRON ||
			!(o->resource_amount > 0.0f) || !p->subtype_raw)
			continue;
		ee_scn_world_to_cell(&t, (float)p->x_raw + 0.5f, (float)p->y_raw + 0.5f, &x, &y);
		if (x < 0.0f || y < 0.0f || x >= (float)t.width || y >= (float)t.height)
			continue;
		(*v)[van++] = *p;
	}
	*n = van;
	return 0;
}

static int pon_fuentes(ee_sk_match *m, const ee_scn *s, const ee_scn_terrain *t, ee_sg_fuente **series,
		size_t *n_series)
{
	ee_scn_object_placement *v;
	size_t i, n;

	if (ee_mision_fuentes(s, m->economy, &v, &n) != 0)
		return -1;
	*series = (ee_sg_fuente *)ee_malloc((n + 1) * sizeof **series);
	*n_series = 0;
	for (i = 0; i < n; i++) {
		const ee_economy_object *o = ee_economy_get(m->economy, v[i].object_id);
		float x, y;
		int f;

		ee_scn_world_to_cell(t, (float)v[i].x_raw + 0.5f, (float)v[i].y_raw + 0.5f, &x, &y);
		f = ee_sk_add_source(m, o->id, o->resource_type, x, y, (float)v[i].subtype_raw);
		if (f < 0)
			continue;
		(*series)[*n_series].serie = v[i].auxiliary_raw & 0xffffffu;
		(*series)[(*n_series)++].fuente = f;
	}
	free(v);
	return 0;
}

/* 1 si es un edificio, un muro o algo que no se mueve. */
static int no_se_mueve(const ee_sk_match *m, uint32_t tipo, uint32_t jugador)
{
	const ee_economy_object *o = ee_economy_get(m->economy, tipo);
	const ee_sk_rule *r = ee_sk_rule_of(m, tipo);

	if (r)
		return r->building;
	return o && !ee_sk_es_marcador(tipo) && (jugador ? o->population == 0 : !(o->velocity > 0.0f));
}

static int pon_unidad(ee_sk_match *m, const ee_scn_terrain *t, const ee_scn_unidad *u, int team)
{
	const ee_scn_player_object *o = &u->o;
	const ee_economy_object *datos = ee_economy_get(m->economy, o->object_id);
	float x, y, dx, dy, cx, cy, norma, z;
	int i;

	if (!datos || team < 0 || (!o->player && o->object_id == EE_FISH_ID))
		return -1;
	x = 0.5f * m->width;
	y = 0.5f * m->height;
	if (!u->fuera) {
		ee_scn_world_to_cell(t, o->x, o->y, &x, &y);
		if (x < 0.0f || y < 0.0f || x > (float)t->width || y > (float)t->height)
			return -1;
	}
	i = ee_sk_spawn_object(m, o->object_id, team, x, y, no_se_mueve(m, o->object_id, o->player));
	if (i < 0)
		return -1;
	if (o->object_id == EE_SK_CAPITAL_ID && m->capital[team] < 0)
		m->capital[team] = i;
	if (datos->air && !u->fuera) {
		/* los aviones posados traen la altura del suelo */
		z = ee_scn_height_at(t, x, y);
		z = o->z - (z < 0.0f ? 0.0f : z);
		m->entities[i].altura = datos->air == EE_AIR_HOVER || z > 0.5f * datos->altitude ?
			datos->altitude : 0.0f;
	}
	if (u->fuera)
		return i;
	/* el frente del modelo es +Y: la segunda columna de la rotacion, pasada a la rejilla */
	dx = o->rot[1];
	dy = o->rot[4];
	cx = (dx + dy) * 0.5f;
	cy = (dy - dx) * 0.5f;
	norma = largo_exacto(cx, cy);
	if (norma > 0.001f) {
		m->entities[i].dir_x = cx / norma;
		m->entities[i].dir_y = cy / norma;
	}
	return i;
}

/* --------------------------------------------------------------- jugadores */

/* 1 si es de los que se manejan solos: tiene plan, con que pagar y quien trabaje o entrene. */
static int juega_solo(const ee_sk_match *m, int team, const ee_scn_inicio *ini, int plan)
{
	size_t i;
	int k;

	for (k = 0; k < 5 && !ini->recursos[k]; k++)
		;
	if (plan < 0 || k == 5)
		return 0;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (e->alive && e->team == team && !(e->marcas & EE_SK_MARCA_FUERA) &&
			(ee_sk_is_builder(m, e) || (e->building && ee_sk_produces(e))))
			return 1;
	}
	return 0;
}

static void empieza_jugador(ee_sk_match *m, int team, const ee_scn_inicio *ini, int plan, int tope)
{
	/* el escenario los trae en este orden */
	static const uint32_t recurso[5] = { EE_RESOURCE_FOOD, EE_RESOURCE_WOOD, EE_RESOURCE_STONE,
		EE_RESOURCE_GOLD, EE_RESOURCE_IRON };
	ee_sk_guion *q = m->guion;
	uint32_t i;
	int k;

	for (k = 0; k < 5; k++)
		m->stock[team][recurso[k]] = (float)ini->recursos[k];
	q->epoca_final[team] = (int32_t)ini->epoca_final;
	q->tope[team] = tope;
	/* ee_sk_reset le ha dado las mejoras de su epoca: aqui las que diga el escenario */
	olvida_tecnologias(m, team);
	for (i = 0; i < ini->n_tecnologias; i++) {
		uint32_t id = ini->tecnologias[i].id;
		const ee_tech_node *n = m->techtree ? ee_techtree_get(m->techtree, id) : NULL;

		if (!n)
			continue;
		if ((ini->tecnologias[i].marcas & EE_SCN_TEC_HECHA) && ee_tech_type_is_research(n->tech_type))
			aplica_tech(m, team, id, 0);
		else if ((ini->tecnologias[i].marcas & EE_SCN_TEC_RETIRADA) && id < q->n_tecnologias)
			q->tecnologias[(size_t)team * q->n_tecnologias + id] = EE_SG_TEC_QUITADA;
	}
	pone_al_dia_la_vida(m, team);
	m->ia[team].automatico = team > 0 && juega_solo(m, team, ini, plan);
}

int ee_mision_pon(ee_sk_match *m, const ee_scn *s, const ee_guion *g, const ee_escenario_reparto *r,
		int dificultad, uint32_t semilla)
{
	ee_scn_unidad *u = NULL;
	ee_scn_inicio *ini;
	ee_scn_terrain t;
	ee_sg_fuente *series = NULL;
	size_t n = 0, i, j, k, n_series = 0;
	int equipo[JUGADORES], n_ini = 0, p, mundo = r->sitio[0], *indice;
	uint32_t limite = ee_scn_get_limite(s), n_epocas = 14;

	if (!m || !g || !m->economy || mundo < 1 || ee_scn_get_terrain(s, &t) != 0 ||
		ee_scn_get_units(s, &u, &n) != 0)
		return -1;
	ini = (ee_scn_inicio *)ee_calloc(EE_SCN_MAX_PLAYERS, sizeof *ini);
	if (ee_scn_get_inicio(s, ini, EE_SCN_MAX_PLAYERS, &n_ini) != 0 ||
		ee_sk_set_players(m, r->n, NULL, semilla) != 0 ||
		pon_fuentes(m, s, &t, &series, &n_series) != 0) {
		free(ini);
		free(u);
		return -1;
	}
	ee_escenario_alianzas(r, &m->alianzas);
	ee_sk_relaciones(m);
	for (p = 0; p < JUGADORES; p++)
		equipo[p] = r->sitio[p];
	for (p = 0; p < n_ini; p++) {
		int team = equipo[ini[p].player];

		n_epocas = ini[p].n_epocas;
		if (team >= 0 && r->jugador[team] == (int)ini[p].player)
			m->epoch[team] = ini[p].epoca;
	}
	indice = (int *)ee_malloc((n + 1) * sizeof *indice);
	for (i = 0; i < n; i++)
		indice[i] = pon_unidad(m, &t, &u[i], u[i].o.player < JUGADORES ? equipo[u[i].o.player] : -1);
	ee_sk_reset(m);
	/* solo el guion dice quien gana: nadie cae por perder su capital */
	if (ee_sk_guion_pon(m, g, equipo, n_epocas, semilla) != 0) {
		free(indice);
		free(series);
		free(ini);
		free(u);
		return -1;
	}
	m->guion->dificultad = (uint32_t)(dificultad < 0 ? 0 : dificultad > 2 ? 2 : dificultad);
	ee_sk_guion_cita_fuentes(m, series, n_series);
	for (i = 0; i < n; i++)
		if (indice[i] >= 0) {
			ee_sk_guion_cita(m, indice[i], u[i].o.player << 24 | (u[i].o.serial & 0xffffffu));
			pon_marcas(m, indice[i]);
			if (u[i].fuera)
				ee_sk_guion_saca(m, indice[i]);
		}
	/* los de dentro vuelven a su transporte, que es donde estaban */
	for (i = 0; i < n; i++)
		for (k = 0; indice[i] >= 0 && k < u[i].n_dentro; k++)
			for (j = 0; j < n; j++)
				if (indice[j] >= 0 && (u[j].o.player << 24 | (u[j].o.serial & 0xffffffu)) ==
					u[i].dentro[k]) {
					ee_sk_entity *e = &m->entities[indice[j]];

					e->marcas &= ~(unsigned)EE_SK_MARCA_FUERA;
					e->ausente = 0.0f;
					if (!mete_en(m, indice[j], indice[i]))
						ee_sk_guion_saca(m, indice[j]);
					break;
				}
	for (p = 0; p < n_ini; p++) {
		int team = equipo[ini[p].player];

		if (team >= 0 && r->jugador[team] == (int)ini[p].player)
			empieza_jugador(m, team, &ini[p], r->epoca[team],
				(int)(limite ? limite : (uint32_t)m->unit_limit) / (r->n > 2 ? r->n - 1 : 1));
	}
	/* Los edificios con los que se empieza cuentan para avanzar de epoca. En las misiones 2 y 8 de
	 * aprendizaje se avanza con los que hay y uno mas, o con los que da el guion, y no lo explican. */
	for (i = 0; i < n; i++)
		if (indice[i] >= 0 && !(m->entities[indice[i]].marcas & EE_SK_MARCA_FUERA))
			cuenta_para_la_epoca(m, &m->entities[indice[i]]);
	/* el mundo no tiene ni economia ni tope */
	m->ia[mundo].automatico = 0;
	m->guion->tope[mundo] = 0;
	memset(m->stock[mundo], 0, sizeof m->stock[mundo]);
	ee_sk_walls_refresh(m);
	free(indice);
	free(series);
	free(ini);
	free(u);
	return 0;
}
