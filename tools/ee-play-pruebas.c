/* SPDX-License-Identifier: GPL-3.0-only */
/* Comprobaciones sin ventana de ee-play (--check y --economy-check). */
#define _POSIX_C_SOURCE 200809L
#include "ee-play-efectos.h"
#include "ee-play-hud.h"
#include "ee-play-ejercito.h"
#include "ee-play-gpu.h"
#include "ee-play-menu.h"
#include "ee-play-niebla.h"
#include "ee-play-poderes.h"
#include "ee-play-punteros.h"
#include "ee-play-red.h"
#include "ee-play-religion.h"
#include "ee-play-translucidos.h"
#include "ee-play-trucos.h"
#include "ee/cem.h"
#include "ee/economy.h"
#include "ee/ee.h"
#include "ee/graphics.h"
#include "ee/img.h"
#include "ee/mapgen.h"
#include "ee/render.h"
#include "ee/scn.h"
#include "ee/skirmish.h"
#include "ee/ssa.h"
#include "ee/sst.h"
#include "ee/techtree.h"
#include "ee/terrain.h"
#include "ee/tga.h"
#include "ee/paths.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/types.h>

void camara_general(play_game *g)
{
	float aspecto = (float)g->width / (float)g->height;
	float medio = fmaxf((float)g->terrain.height * 0.5f,
		(float)g->terrain.width / (2.0f * aspecto));

	if (!g->centro_fijo) {
		g->center_x = (float)g->terrain.width * 0.5f;
		g->center_y = (float)g->terrain.height * 0.5f;
	}
	if (!g->distancia_fija)
		g->distance = 1.25f * medio / tanf(EE_PLAY_FOV * EE_PLAY_PI / 360.0f);
}

size_t cuenta_equipo(const ee_sk_match *m, int team, int soldados)
{
	size_t i, n = 0;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive || e->team != team || e->building)
			continue;
		if (soldados < 0 || (soldados == 0 && e->type_id == EE_SK_CITIZEN_ID) ||
			(soldados == 1 && e->type_id != EE_SK_CITIZEN_ID))
			n++;
	}
	return n;
}

/* Comprobacion de las unidades y edificios reales del escenario: todos tienen
 * que caer dentro del mapa, su z tiene que ser la altura del terreno en ese
 * punto y la partida tiene que crearlos en su sitio. */
int comprueba_objetos_escenario(play_game *g)
{
	ee_scn_player_object *objects = NULL;
	size_t n_objects = 0, i, dentro = 0, coinciden = 0, a_flote = 0, creados = 0;
	int rc = -1;

	if (ee_scn_get_player_objects(&g->scenario, &objects, &n_objects) != 0 || !n_objects)
		goto done;
	for (i = 0; i < n_objects; i++) {
		float x, y, h;

		ee_scn_world_to_cell(&g->terrain, objects[i].x, objects[i].y, &x, &y);
		if (x < -0.01f || y < -0.01f || x > (float)g->terrain.width + 0.01f ||
			y > (float)g->terrain.height + 0.01f)
			continue;
		dentro++;
		h = ee_scn_height_at(&g->terrain, x, y);
		/* los barcos van con z = 0 exacto sobre terreno hundido: su altura de
		 * referencia es la superficie, no el fondo */
		if (objects[i].z == 0.0f && h <= -0.05f) {
			a_flote++;
			continue;
		}
		if (h - objects[i].z < 0.05f && objects[i].z - h < 0.05f)
			coinciden++;
	}
	printf("  unidades y edificios del escenario: %lu registros, %lu dentro del mapa, "
		"%lu con la altura del terreno, %lu con z = 0 sobre terreno hundido\n",
		(unsigned long)n_objects, (unsigned long)dentro, (unsigned long)coinciden,
		(unsigned long)a_flote);
	if (dentro != n_objects || (coinciden + a_flote) * 10 < n_objects * 8)
		goto done;

	prepara_escaramuza(g, 1);
	for (i = 0; i < n_objects; i++) {
		float x, y;
		size_t k;

		ee_scn_world_to_cell(&g->terrain, objects[i].x, objects[i].y, &x, &y);
		for (k = 0; k < g->skirmish.n_entities; k++) {
			const ee_sk_entity *e = &g->skirmish.entities[k];

			if (!e->alive || e->type_id != objects[i].object_id)
				continue;
			if (e->x - x < 0.01f && x - e->x < 0.01f &&
				e->y - y < 0.01f && y - e->y < 0.01f) {
				creados++;
				break;
			}
		}
	}
	printf("  partida con el escenario: %lu entidades, %lu objetos del escenario creados\n",
		(unsigned long)g->skirmish.n_entities, (unsigned long)creados);
	if (creados != n_objects)
		goto done;

	/* un equipo que el escenario deja sin capital no pierde por eso: solo
	 * pierde si se queda sin unidades o si pierde la capital que tuvo */
	{
		unsigned long paso;
		int sin_unidades_0, sin_unidades_1;

		for (paso = 0; paso < 20; paso++)
			ee_sk_update(&g->skirmish, 0.1f);
		sin_unidades_0 = cuenta_equipo(&g->skirmish, 0, -1) == 0;
		sin_unidades_1 = cuenta_equipo(&g->skirmish, 1, -1) == 0;
		printf("  partida con el escenario tras 20 pasos: resultado %d, equipo 0: %lu, "
			"equipo 1: %lu, capitales %d %d\n", g->skirmish.result,
			(unsigned long)cuenta_equipo(&g->skirmish, 0, -1),
			(unsigned long)cuenta_equipo(&g->skirmish, 1, -1),
			g->skirmish.tuvo_capital[0], g->skirmish.tuvo_capital[1]);
		if (g->skirmish.result == -1 && !sin_unidades_0 && !g->skirmish.tuvo_capital[0])
			goto done;
		if (g->skirmish.result == 1 && !sin_unidades_1 && !g->skirmish.tuvo_capital[1])
			goto done;
	}
	rc = 0;
done:
	free(objects);
	return rc;
}

/* Cuantas parejas de edificios vivos se pisan. */
static size_t edificios_montados(const ee_sk_match *m)
{
	size_t i, j, n = 0;

	for (i = 0; i < m->n_entities; i++)
		for (j = 0; j < i; j++) {
			ee_sk_footprint a, b;

			if (!m->entities[i].alive || !m->entities[i].building ||
				!m->entities[j].alive || !m->entities[j].building)
				continue;
			ee_sk_footprint_of(m, &m->entities[i], &a);
			ee_sk_footprint_of(m, &m->entities[j], &b);
			n += ee_sk_footprint_overlap(&a, &b) != 0;
		}
	return n;
}

/* Edificios vivos de un tipo (0 = todos) que tiene el equipo. */
static size_t cuenta_edificios(const ee_sk_match *m, int team, uint32_t type_id)
{
	size_t i, n = 0;

	for (i = 0; i < m->n_entities; i++)
		n += m->entities[i].alive && m->entities[i].building && m->entities[i].team == team &&
			(!type_id || m->entities[i].type_id == type_id);
	return n;
}

/* Partida simulada sin jugador: la IA rival debe producir y atacar, y levantar
 * sus edificios sin montar unos en otros. */
int simula_partida(play_game *g, unsigned long pasos)
{
	ee_sk_match *m = &g->skirmish;
	unsigned long paso;
	size_t soldados;

	prepara_escaramuza(g, 0);
	/* al ritmo de recoleccion del juego, y con el hierro a mas de 150 celdas en
	 * algun mapa, el primer soldado puede tardar mas: se le da hasta el triple */
	for (paso = 0; !m->result && (paso < pasos || (paso < 3 * pasos && m->n_sources &&
		m->ia[1].oleada == 0 && cuenta_equipo(m, 1, 1) == 0)); paso++)
		ee_sk_update(m, 0.1f);
	soldados = cuenta_equipo(m, 1, 1);
	printf("  partida simulada: %lu pasos, %lu entidades, equipo 0: %lu (%lu soldados), "
		"equipo 1: %lu (%lu soldados, %lu edificios), epoca rival %u, oleadas %d, "
		"resultado %d, "
		"reservas rivales comida %.0f madera %.0f oro %.0f\n",
		paso, (unsigned long)m->n_entities,
		(unsigned long)cuenta_equipo(m, 0, -1), (unsigned long)cuenta_equipo(m, 0, 1),
		(unsigned long)cuenta_equipo(m, 1, -1), (unsigned long)soldados,
		(unsigned long)cuenta_edificios(m, 1, 0), m->epoch[1] + 1, m->ia[1].oleada, m->result,
		m->stock[1][EE_RESOURCE_FOOD], m->stock[1][EE_RESOURCE_WOOD],
		m->stock[1][EE_RESOURCE_GOLD]);
	/* una oleada que ya ha caido tambien cuenta: sin soldados no la habria */
	if (m->n_sources && soldados == 0 && m->ia[1].oleada == 0)
		return -1;
	return edificios_montados(m) ? -1 : 0;
}

/* Partida para comprobar una sola regla: la provisional, con la IA parada y sin
 * los ciudadanos rivales, que atacan a lo que se acerca y harian depender el
 * resultado del mapa. La capital rival solo se deja si la regla la necesita. */
static int partida_aislada(play_game *g, int con_capital_rival)
{
	ee_sk_match *m = &g->skirmish;
	size_t i;

	prepara_escaramuza(g, 0);
	if (m->capital[0] < 0 || m->capital[1] < 0 ||
		cuenta_equipo(m, 0, -1) != EE_SK_START_CITIZENS ||
		cuenta_equipo(m, 1, -1) != EE_SK_START_CITIZENS)
		return -1;
	m->ia_parada = 1;
	ee_sk_set_ground(m, NULL, NULL); /* ni de donde caigan sus lagos */
	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].team == 1 &&
			(!con_capital_rival || (int)i != m->capital[1]))
			m->entities[i].alive = 0;
	return 0;
}

/* produccion: un ciudadano mas para el equipo 0 */
static int comprueba_produccion(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	unsigned long paso;
	float tiempo;
	unsigned long limite;

	if (ee_sk_queue(m, 0, EE_SK_CITIZEN_ID) != 0)
		return -1;
	/* el limite sale del tiempo real del arbol, con margen */
	tiempo = ee_sk_object_time(m, EE_SK_CITIZEN_ID);
	limite = tiempo > 0.0f ? (unsigned long)(tiempo * 10.0f) + 200ul : 400ul;
	for (paso = 0; paso < limite && ee_sk_queue_count(m, 0) > 0; paso++)
		ee_sk_update(m, 0.1f);
	return cuenta_equipo(m, 0, -1) == EE_SK_START_CITIZENS + 1 ? 0 : -1;
}

/* recoleccion: el ciudadano saca lo que dicen los datos, lo carga y solo cuenta
 * cuando lo descarga en el deposito mas cercano; en una mina caben seis y los
 * demas van a otra. Partida propia, en un mapa vacio. */
static int comprueba_recoleccion_partida(play_game *g)
{
	ee_sk_match partida, *m = &partida;
	const ee_economy_object *ciudadano;
	int c[8], mina, otra, capital, pueblo, i, rc = -1, dentro = 0, fuera = 0;
	float ritmo, lleno, antes;
	unsigned long paso, limite;

	if (!g->skirmish.economy)
		return 0;
	ee_sk_init(m, &g->economy, 100.0f, 100.0f, 1000.0f);
	m->ia_parada = 1;
	ciudadano = ee_economy_get(m->economy, EE_SK_CITIZEN_ID);
	capital = ee_sk_spawn(m, EE_SK_CAPITAL_ID, 0, 50.0f, 50.0f);
	mina = ee_sk_add_source(m, 50, EE_RESOURCE_GOLD, 58.0f, 50.0f, 1000.0f);
	otra = ee_sk_add_source(m, 50, EE_RESOURCE_GOLD, 58.0f, 55.0f, 1000.0f);
	c[0] = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, 58.7f, 50.0f);
	if (!ciudadano || capital < 0 || mina < 0 || otra < 0 || c[0] < 0)
		goto fin;
	ritmo = 1000.0f / ciudadano->gather_gold;
	lleno = ciudadano->capacity;
	if (!(lleno >= 1.0f) || !(ritmo > 0.0f))
		goto fin;
	antes = m->stock[0][EE_RESOURCE_GOLD];
	ee_sk_order_gather(m, 0, c, 1, mina);
	for (paso = 0; paso < 100; paso++)
		ee_sk_update(m, 0.1f);
	/* diez segundos en la mina: lo lleva encima, no en la reserva */
	if (fabsf(m->entities[c[0]].carga - 10.0f * ritmo) > 0.2f * ritmo ||
		m->stock[0][EE_RESOURCE_GOLD] != antes)
		goto fin;
	limite = (unsigned long)(10.0f * lleno / ritmo) + 100ul;
	for (paso = 0; paso < limite && m->stock[0][EE_RESOURCE_GOLD] == antes; paso++)
		ee_sk_update(m, 0.1f);
	if (fabsf(m->stock[0][EE_RESOURCE_GOLD] - antes - lleno) > 0.01f ||
		m->entities[c[0]].state != EE_SK_GATHER || m->entities[c[0]].carga != 0.0f)
		goto fin;
	/* un asentamiento junto a la mina pasa a ser el deposito, terminado o no */
	pueblo = ee_sk_spawn(m, EE_SK_SETTLEMENT_ID, 0, 60.5f, 52.5f);
	if (pueblo < 0 || ee_sk_deposit_near(m, &m->entities[c[0]], EE_RESOURCE_GOLD, 58.0f,
		50.0f) != pueblo)
		goto fin;
	m->entities[pueblo].under_construction = 1;
	if (ee_sk_deposit_near(m, &m->entities[c[0]], EE_RESOURCE_GOLD, 58.0f, 50.0f) != capital)
		goto fin;
	m->entities[pueblo].under_construction = 0;
	/* ocho a la misma mina: seis dentro, dos a la otra, y todos sacan algo */
	for (i = 1; i < 8; i++)
		if ((c[i] = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, 55.0f, 46.0f + (float)i)) < 0)
			goto fin;
	ee_sk_order_gather(m, 0, c, 8, mina);
	for (paso = 0; paso < 100; paso++)
		ee_sk_update(m, 0.1f);
	for (i = 0; i < 8; i++) {
		dentro += m->entities[c[i]].source == mina;
		fuera += m->entities[c[i]].source == otra;
		if (!(m->entities[c[i]].carga > 0.0f))
			goto fin;
	}
	if (dentro != EE_SK_POR_FUENTE || fuera != 2)
		goto fin;
	/* agotada la mina, siguen en la otra; lo que llevaban no se pierde */
	m->sources[mina].remaining = 0.0f;
	antes = m->entities[c[0]].carga;
	ee_sk_update(m, 0.1f);
	for (i = 0, dentro = 0; i < 8; i++)
		dentro += m->entities[c[i]].source == otra;
	if (dentro != EE_SK_POR_FUENTE || m->entities[c[0]].carga < antes)
		goto fin;
	rc = 0;
fin:
	ee_sk_free(m);
	return rc;
}

/* Un rio de x = 40 a 46 con un vado en y = 70 a 76 y, mas alla de x = 80, el espacio.
 * Con `datos`, el vado se cierra. */
static int muro_en(const ee_sk_match *m, float x, float y);

static int suelo_de_prueba(const void *datos, float x, float y)
{
	const int *sin_vado = datos;

	if (x > 80.0f)
		return EE_SK_SUELO_ESPACIO;
	return x > 40.0f && x < 46.0f && (*sin_vado || y < 70.0f || y > 76.0f) ?
		EE_SK_SUELO_AGUA : EE_SK_SUELO_TIERRA;
}

/* 1 si (x, y) cae dentro del edificio, con un margen para el redondeo en su pared. */
static int dentro_del_edificio(const ee_sk_match *m, int edificio, float x, float y)
{
	float dx = x - m->entities[edificio].x, dy = y - m->entities[edificio].y;
	ee_sk_footprint h;

	ee_sk_footprint_of(m, &m->entities[edificio], &h);
	return fabsf(dx * h.eje_x + dy * h.eje_y) < h.medio_a - 0.05f &&
		fabsf(dy * h.eje_x - dx * h.eje_y) < h.medio_b - 0.05f;
}

/* Primer barco de guerra o de transporte de los datos, o 0. */
static uint32_t un_barco(const ee_economy_db *db)
{
	uint32_t id;

	for (id = 1; id < 2000; id++) {
		const ee_economy_object *o = ee_economy_get(db, id);

		if (o && o->family == 9 && o->velocity > 0.0f && o->population)
			return id;
	}
	return 0;
}

/* terreno y edificios: por el agua, el espacio y los edificios no se anda; se rodean, y
 * quien no puede llegar se queda en la orilla. Los barcos no salen del agua, a los que
 * vuelan les da igual y quien se queda encerrado sale. Partida propia, en un mapa vacio. */
/* En el terreno del mapa, los ciudadanos del principio empiezan en tierra y pueden
 * volver a su capital. */
static int empiezan_en_su_tierra(play_game *g)
{
	const ee_sk_match *m = &g->skirmish;
	size_t i;

	prepara_escaramuza(g, 0);
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		int celda = ee_paths_cell(m->caminos, e->x - e->y + m->height + 0.5f,
			e->x + e->y + 0.5f);

		if (!e->building && (!ee_paths_zone(m->caminos, EE_ANDA_TIERRA + e->team, celda) ||
			!ee_sk_reaches(m, e, m->capital[e->team])))
			return 0;
	}
	return 1;
}

/* Un risco de x = 40 a 44 con un paso en y = 70 a 76. Con `datos`, el paso se cierra. */
static int suelo_con_risco(const void *datos, float x, float y)
{
	const int *sin_paso = datos;

	return x > 40.0f && x < 44.0f && (*sin_paso || y < 70.0f || y > 76.0f) ?
		EE_SK_SUELO_RISCO : EE_SK_SUELO_TIERRA;
}

/* Por un risco no se sube: se rodea por el paso, y sin el no se llega. Lo que vuela lo
 * cruza, y encima no se construye. */
static int comprueba_riscos(play_game *g)
{
	ee_sk_match partida, *m = &partida;
	int sin_paso = 0, a, b, avion, rc = -1;
	unsigned long paso;
	ee_sk_footprint h;

	if (!g->skirmish.economy)
		return 0;
	ee_sk_init(m, &g->economy, 100.0f, 100.0f, 1000.0f);
	m->ia_parada = 1;
	ee_sk_set_ground(m, suelo_con_risco, &sin_paso);
	if (ee_sk_spawn(m, EE_SK_CAPITAL_ID, 0, 10.0f, 10.0f) < 0 ||
		ee_sk_spawn(m, EE_SK_CAPITAL_ID, 1, 70.0f, 10.0f) < 0)
		goto fin;
	a = ee_sk_spawn(m, 24, 0, 30.0f, 40.0f);
	avion = ee_sk_spawn(m, 305, 0, 30.0f, 40.0f);
	if (a < 0 || avion < 0)
		goto fin;
	ee_sk_order_move(m, 0, &a, 1, 56.0f, 40.0f);
	ee_sk_order_move(m, 0, &avion, 1, 56.0f, 40.0f);
	for (paso = 0; paso < 1500; paso++) {
		ee_sk_update(m, 0.1f);
		if (m->entities[a].x > 40.5f && m->entities[a].x < 43.5f &&
			(m->entities[a].y < 69.5f || m->entities[a].y > 76.5f))
			goto fin;
	}
	if (fabsf(m->entities[a].x - 56.0f) + fabsf(m->entities[a].y - 40.0f) > 0.1f ||
		fabsf(m->entities[avion].x - 56.0f) > 1.0f)
		goto fin;
	ee_sk_footprint_at(m, EE_SK_HOUSE_ID, 42.0f, 40.0f, 0.0f, 0.0f, &h);
	if (ee_sk_site_state(m, &h, NULL) != EE_SK_OBRA_SOBRE_RISCO)
		goto fin;
	sin_paso = 1;
	ee_sk_set_ground(m, suelo_con_risco, &sin_paso);
	b = ee_sk_spawn(m, 24, 1, 20.0f, 60.0f);
	ee_sk_order_move(m, 0, &a, 1, 30.0f, 40.0f);
	for (paso = 0; paso < 600; paso++)
		ee_sk_update(m, 0.1f);
	if (b < 0 || m->entities[a].x < 43.5f || m->entities[a].state != EE_SK_IDLE ||
		ee_sk_reaches(m, &m->entities[a], b) || !ee_sk_reaches(m, &m->entities[avion], b))
		goto fin;
	rc = 0;
fin:
	ee_sk_free(m);
	return rc;
}

static int comprueba_terrenos(play_game *g)
{
	static const int alrededor[8][2] = {
		{ 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 }, { -1, 0 }, { -1, -1 }, { 0, -1 }, { 1, -1 }
	};
	ee_sk_match partida, *m = &partida;
	int sin_vado = 0, a, b, barco, avion, casa, cerco[8], i, rc = -1;
	unsigned long paso;
	ee_sk_footprint h;
	float x, y;

	if (!g->skirmish.economy || !un_barco(&g->economy))
		return 0;
	if (!empiezan_en_su_tierra(g) || comprueba_riscos(g) != 0)
		return -1;
	ee_sk_init(m, &g->economy, 100.0f, 100.0f, 1000.0f);
	m->ia_parada = 1;
	ee_sk_set_ground(m, suelo_de_prueba, &sin_vado);
	if (ee_sk_spawn(m, EE_SK_CAPITAL_ID, 0, 10.0f, 10.0f) < 0 ||
		ee_sk_spawn(m, EE_SK_CAPITAL_ID, 1, 70.0f, 10.0f) < 0)
		goto fin;
	/* cruza por el vado; el helicoptero va derecho y el barco no toca tierra */
	a = ee_sk_spawn(m, 24, 0, 30.0f, 40.0f);
	avion = ee_sk_spawn(m, 305, 0, 30.0f, 40.0f);
	barco = ee_sk_spawn_object(m, un_barco(&g->economy), 0, 43.0f, 20.0f, 0);
	if (a < 0 || avion < 0 || barco < 0)
		goto fin;
	if (m->entities[avion].aire != EE_AIR_HOVER)
		goto fin;
	ee_sk_order_move(m, 0, &a, 1, 56.0f, 40.0f);
	ee_sk_order_move(m, 0, &avion, 1, 56.0f, 40.0f);
	ee_sk_order_move(m, 0, &barco, 1, 52.0f, 50.0f);
	for (paso = 0; paso < 1500; paso++) {
		ee_sk_update(m, 0.1f);
		/* con el margen de media celda: el terreno se mira en el centro de cada una */
		if ((m->entities[a].x > 40.5f && m->entities[a].x < 45.5f &&
			(m->entities[a].y < 69.5f || m->entities[a].y > 76.5f)) || m->entities[barco].x < 39.5f || m->entities[barco].x > 46.5f ||
			fabsf(m->entities[avion].y - 40.0f) > 1.0f)
			goto fin;
	}
	if (fabsf(m->entities[a].x - 56.0f) + fabsf(m->entities[a].y - 40.0f) > 0.1f ||
		m->entities[a].state != EE_SK_IDLE || fabsf(m->entities[avion].x - 56.0f) > 1.0f ||
		fabsf(m->entities[barco].y - 50.0f) > 6.0f || m->entities[barco].state != EE_SK_IDLE)
		goto fin;
	/* al espacio no se sale, ni se construye en el */
	ee_sk_order_move(m, 0, &a, 1, 90.0f, 40.0f);
	for (paso = 0; paso < 600; paso++)
		ee_sk_update(m, 0.1f);
	if (m->entities[a].x < 78.0f || m->entities[a].x > 80.5f || m->entities[a].state != EE_SK_IDLE)
		goto fin;
	ee_sk_footprint_at(m, EE_SK_HOUSE_ID, 90.0f, 40.0f, 0.0f, 0.0f, &h);
	if (ee_sk_site_state(m, &h, NULL) != EE_SK_OBRA_SOBRE_ESPACIO)
		goto fin;
	/* sin vado se queda en la orilla y no se ataca a quien no se puede alcanzar */
	sin_vado = 1;
	ee_sk_set_ground(m, suelo_de_prueba, &sin_vado);
	ee_sk_order_move(m, 0, &a, 1, 30.0f, 40.0f);
	b = ee_sk_spawn(m, 24, 1, 20.0f, 60.0f);
	for (paso = 0; paso < 800; paso++)
		ee_sk_update(m, 0.1f);
	if (b < 0 || m->entities[a].x < 45.5f || m->entities[a].x > 47.5f ||
		m->entities[a].state != EE_SK_IDLE || ee_sk_reaches(m, &m->entities[a], b) ||
		!ee_sk_reaches(m, &m->entities[avion], b))
		goto fin;
	ee_sk_order_attack(m, 0, &a, 1, b);
	for (paso = 0; paso < 20; paso++)
		ee_sk_update(m, 0.1f);
	if (m->entities[a].state != EE_SK_IDLE)
		goto fin;
	/* un cuartel en medio se rodea */
	x = 60.0f;
	y = 60.0f;
	ee_sk_snap_site(m, 34, &x, &y);
	casa = ee_sk_spawn(m, 34, 0, x, y);
	a = ee_sk_spawn(m, 24, 0, x - 8.0f, y);
	if (casa < 0 || a < 0)
		goto fin;
	ee_sk_order_move(m, 0, &a, 1, x + 8.0f, y);
	for (paso = 0; paso < 200; paso++) {
		ee_sk_update(m, 0.1f);
		if (dentro_del_edificio(m, casa, m->entities[a].x, m->entities[a].y))
			goto fin;
	}
	if (fabsf(m->entities[a].x - x - 8.0f) + fabsf(m->entities[a].y - y) > 0.1f)
		goto fin;
	/* a quien le acaban un edificio encima, sale; y encerrado entre los suyos, tambien */
	m->entities[a].x = x;
	m->entities[a].y = y;
	ee_sk_order_move(m, 0, &a, 1, x, y);
	for (paso = 0; paso < 100; paso++)
		ee_sk_update(m, 0.1f);
	if (dentro_del_edificio(m, casa, m->entities[a].x, m->entities[a].y))
		goto fin;
	ee_sk_footprint_of(m, &m->entities[casa], &h);
	m->entities[casa].alive = 0;
	m->estorbos_cambio = 1;
	for (i = 0; i < 8; i++) {
		float lado = 2.0f * h.medio_a;

		if ((cerco[i] = ee_sk_spawn(m, 34, 0,
			x + lado * (h.eje_x * (float)alrededor[i][0] - h.eje_y * (float)alrededor[i][1]),
			y + lado * (h.eje_y * (float)alrededor[i][0] + h.eje_x * (float)alrededor[i][1]))) < 0)
			goto fin;
	}
	m->entities[a].x = x;
	m->entities[a].y = y;
	ee_sk_order_move(m, 0, &a, 1, 60.0f, 85.0f);
	for (paso = 0; paso < 400; paso++)
		ee_sk_update(m, 0.1f);
	if (fabsf(m->entities[a].x - 60.0f) + fabsf(m->entities[a].y - 85.0f) > 0.1f)
		goto fin;
	/* entre los del rival no: los echa abajo si se le manda atacar lo de fuera */
	for (i = 0; i < 8; i++) {
		m->entities[cerco[i]].team = 1;
		m->entities[cerco[i]].hp = 5.0f;
	}
	m->estorbos_cambio = 1;
	m->entities[a].x = x;
	m->entities[a].y = y;
	ee_sk_order_move(m, 0, &a, 1, 60.0f, 85.0f);
	for (paso = 0; paso < 3; paso++)
		ee_sk_update(m, 0.1f);
	if (!m->caminos || fabsf(m->entities[a].x - x) + fabsf(m->entities[a].y - y) > 8.0f)
		goto fin;
	b = ee_sk_spawn(m, EE_SK_HOUSE_ID, 1, 60.0f, 85.0f);
	if (b < 0)
		goto fin;
	m->entities[b].hp = 5.0f;
	ee_sk_order_attack(m, 0, &a, 1, b);
	for (paso = 0; paso < 600 && m->entities[b].alive; paso++)
		ee_sk_update(m, 0.1f);
	for (i = 0, casa = 0; i < 8; i++)
		casa += !m->entities[cerco[i]].alive;
	if (m->entities[b].alive || casa < 1 || casa > 3)
		goto fin;
	rc = 0;
fin:
	ee_sk_free(m);
	return rc;
}

/* formacion: un grupo queda en un cuadrado y las que caen en el mismo sitio se apartan,
 * sin meterse en el agua ni dejar de llegar. */
static int comprueba_formacion(play_game *g)
{
	enum { SOLDADOS = 12 };
	ee_sk_match partida, *m = &partida;
	int s[SOLDADOS + 2], sin_vado = 1, i, j, rc = -1;
	float x0 = 1.0e9f, x1 = -1.0e9f, y0 = 1.0e9f, y1 = -1.0e9f;
	unsigned long paso;

	ee_sk_init(m, g->skirmish.economy, 100.0f, 100.0f, 1000.0f);
	m->ia_parada = 1;
	ee_sk_set_ground(m, suelo_de_prueba, &sin_vado);
	for (i = 0; i < SOLDADOS; i++)
		if ((s[i] = ee_sk_spawn(m, 24, 0, 20.0f, 20.0f)) < 0)
			goto fin;
	/* lo que no puede moverse no deja huecos */
	s[SOLDADOS] = s[SOLDADOS + 1] = -1;
	for (paso = 0; paso < 200; paso++)
		ee_sk_update(m, 0.1f);
	for (i = 0; i < SOLDADOS; i++)
		for (j = 0; j < i; j++)
			if (hypotf(m->entities[s[i]].x - m->entities[s[j]].x,
				m->entities[s[i]].y - m->entities[s[j]].y) < 0.3f)
				goto fin;
	ee_sk_order_move(m, 0, s, SOLDADOS + 2, 20.0f, 60.0f);
	for (paso = 0; paso < 800; paso++)
		ee_sk_update(m, 0.1f);
	for (i = 0; i < SOLDADOS; i++) {
		const ee_sk_entity *e = &m->entities[s[i]];

		if (e->state != EE_SK_IDLE || fabsf(e->x - e->goal_x) + fabsf(e->y - e->goal_y) > 0.1f)
			goto fin;
		x0 = fminf(x0, e->x);
		x1 = fmaxf(x1, e->x);
		y0 = fminf(y0, e->y);
		y1 = fmaxf(y1, e->y);
	}
	/* cuatro por tres */
	if (fabsf(x1 - x0 - 2.7f) > 0.1f || fabsf(y1 - y0 - 1.8f) > 0.1f ||
		fabsf(0.5f * (x0 + x1) - 20.0f) > 0.1f || fabsf(0.5f * (y0 + y1) - 60.0f) > 0.1f)
		goto fin;
	/* a la otra orilla no se llega: se reparten en esta sin mojarse */
	ee_sk_order_move(m, 0, s, SOLDADOS, 43.0f, 40.0f);
	for (paso = 0; paso < 1000; paso++)
		ee_sk_update(m, 0.1f);
	for (i = 0; i < SOLDADOS; i++) {
		if (m->entities[s[i]].state != EE_SK_IDLE || m->entities[s[i]].x > 40.6f ||
			m->entities[s[i]].x < 34.0f)
			goto fin;
		for (j = 0; j < i; j++)
			if (hypotf(m->entities[s[i]].x - m->entities[s[j]].x,
				m->entities[s[i]].y - m->entities[s[j]].y) < 0.2f)
				goto fin;
	}
	rc = 0;
fin:
	ee_sk_free(m);
	return rc;
}

/* Lo que ha cambiado la reserva propia desde `antes`: lo mas que ha subido un recurso si
 * ha subido alguno y, si no, lo mas que ha bajado, en negativo. */
static float cambio_reserva(const ee_sk_match *m, const float *antes)
{
	float sube = 0.0f, baja = 0.0f;
	int r;

	for (r = 0; r < 7; r++) {
		float d = m->stock[0][r] - antes[r];

		sube = fmaxf(sube, d);
		baja = fminf(baja, d);
	}
	return sube > 0.01f ? sube : baja;
}

/* cancelar y reparar: lo que espera en una cola se devuelve entero y de una obra, la
 * parte sin hacer; una puerta vuelve a ser la muralla que era y nunca se gana nada.
 * Reparar cuesta la mitad del edificio. Partida propia, en un mapa vacio. */
static int comprueba_cancelar(play_game *g)
{
	enum { TRAMOS = 5 };
	ee_sk_match partida, *m = &partida;
	float antes[7], coste[7], x = 50.0f, y = 40.0f, vida;
	int obrero, casa, muro[TRAMOS], puerta, i, vuelta, rc = -1;
	unsigned long paso;

	if (!g->skirmish.economy || !g->skirmish.techtree)
		return 0;
	ee_sk_init(m, &g->economy, 100.0f, 100.0f, 1000.0f);
	ee_sk_set_techtree(m, &g->techtree);
	m->ia_parada = 1;
	m->epoch[0] = 7;
	if ((m->capital[0] = ee_sk_spawn(m, EE_SK_CAPITAL_ID, 0, 30.0f, 50.0f)) < 0 ||
		ee_sk_spawn(m, EE_SK_CAPITAL_ID, 1, 90.0f, 50.0f) < 0 ||
		ee_sk_spawn(m, EE_SK_HOSPITAL_ID, 0, 30.0f, 65.0f) < 0 ||
		(obrero = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, 47.0f, 40.0f)) < 0)
		goto fin;
	ee_sk_reset(m);
	m->source_mask = ~0u; /* sin la racion de la capital */
	for (i = 0; i < 7; i++)
		antes[i] = m->stock[0][i] = 5000.0f;
	/* entrenamiento e investigacion, aunque ya hayan empezado */
	for (i = 0; i < 3; i++)
		if (ee_sk_queue(m, 0, EE_SK_CITIZEN_ID) != 0)
			goto fin;
	if (ee_sk_queue_research(m, 0, 4008) != 0)
		goto fin;
	for (paso = 0; paso < 10; paso++)
		ee_sk_update(m, 0.1f);
	if (ee_sk_queue_count(m, 0) != 3 || cambio_reserva(m, antes) > -1.0f ||
		ee_sk_cancel_training(m, 0, m->capital[0], 24, NULL) == 0)
		goto fin;
	for (i = 0; i < 3; i++)
		if (ee_sk_cancel_training(m, 0, m->capital[0], i ? EE_SK_CITIZEN_ID : 0, NULL) != 0)
			goto fin;
	if (ee_sk_cancel_research(m, 0, 4008, NULL) != 0 || ee_sk_queue_count(m, 0) || m->research_len[0] ||
		ee_sk_cancel_training(m, 0, m->capital[0], 0, NULL) == 0 || ee_sk_cancel_research(m, 0, 0, NULL) == 0 ||
		fabsf(cambio_reserva(m, antes)) > 0.01f)
		goto fin;
	/* una casa a medias */
	ee_sk_snap_site(m, EE_SK_HOUSE_ID, &x, &y);
	casa = ee_sk_order_build(m, 0, &obrero, 1, EE_SK_HOUSE_ID, x, y);
	if (casa < 0 || ee_sk_object_cost(m, EE_SK_HOUSE_ID, coste) != 0)
		goto fin;
	for (paso = 0; paso < 2000 && m->entities[casa].build_left >
		0.6f * m->entities[casa].build_total; paso++)
		ee_sk_update(m, 0.1f);
	if (ee_sk_cancel_work(m, 0, casa, NULL) != 0 || m->entities[casa].alive ||
		ee_sk_cancel_work(m, 0, casa, NULL) == 0)
		goto fin;
	for (i = 0; i < 7; i++)
		if (fabsf(antes[i] - m->stock[0][i] - 0.4f * coste[i]) > 0.05f * coste[i] + 0.01f)
			goto fin;
	ee_sk_update(m, 0.1f);
	ee_sk_update(m, 0.1f);
	if (m->entities[obrero].state != EE_SK_IDLE)
		goto fin;
	/* dos veces: primero la muralla esta en obras y despues, terminada y danada */
	x = 60.0f;
	y = 60.0f;
	ee_sk_snap_site(m, EE_SK_WALL_ID, &x, &y);
	memcpy(antes, m->stock[0], sizeof antes);
	for (vuelta = 0; vuelta < 2; vuelta++) {
		if (!vuelta &&
			ee_sk_order_wall(m, 0, &obrero, 0, x, y, x + 2.0f, y - 2.0f) != TRAMOS)
			goto fin;
		for (i = 0; i < TRAMOS; i++) {
			if ((muro[i] = muro_en(m, x + 0.5f * (float)i, y - 0.5f * (float)i)) < 0)
				goto fin;
			if (vuelta) {
				m->entities[muro[i]].under_construction = 0;
				m->entities[muro[i]].hp = (i == 1 ? 0.5f : 1.0f) * m->entities[muro[i]].max_hp;
			}
		}
		if (vuelta)
			memcpy(antes, m->stock[0], sizeof antes);
		puerta = ee_sk_order_gate(m, 0, &obrero, 0, x + 1.0f, y - 1.0f);
		/* en los datos del juego la puerta es gratis; la muralla no */
		if (puerta < 0 || cambio_reserva(m, antes) > (vuelta ? 0.0f : -1.0f))
			goto fin;
		ee_sk_update(m, 0.1f);
		if (ee_sk_cancel_work(m, 0, muro[0], NULL) != 0)
			goto fin;
		for (i = 0; i < TRAMOS; i++) {
			const ee_sk_entity *e = &m->entities[muro[i]];

			if (!e->alive || e->muro != EE_SK_MURALLA || e->grupo ||
				e->under_construction == vuelta)
				goto fin;
			if (vuelta && fabsf(e->hp / e->max_hp - (i == 1 ? 0.5f : 1.0f)) > 0.01f)
				goto fin;
			if (!vuelta && ee_sk_cancel_work(m, 0, muro[i], NULL) != 0)
				goto fin;
		}
		if (fabsf(cambio_reserva(m, antes)) > 0.01f)
			goto fin;
		if (!vuelta && (muro_en(m, x, y) >= 0 ||
			ee_sk_order_wall(m, 0, &obrero, 0, x, y, x + 2.0f, y - 2.0f) != TRAMOS))
			goto fin;
	}
	/* reparar: lo que falta por la mitad del precio, y sin recursos se para */
	x = 50.0f;
	y = 40.0f;
	ee_sk_snap_site(m, EE_SK_HOUSE_ID, &x, &y);
	casa = ee_sk_spawn(m, EE_SK_HOUSE_ID, 0, x, y);
	if (casa < 0 || ee_sk_order_repair(m, 0, &obrero, 1, casa) != 0)
		goto fin;
	m->entities[casa].hp = 0.2f * m->entities[casa].max_hp;
	memcpy(antes, m->stock[0], sizeof antes);
	if (ee_sk_order_repair(m, 0, &obrero, 1, casa) != 1)
		goto fin;
	for (paso = 0; paso < 4000 && m->entities[obrero].state == EE_SK_REPAIR; paso++)
		ee_sk_update(m, 0.1f);
	if (m->entities[casa].hp != m->entities[casa].max_hp)
		goto fin;
	for (i = 0; i < 7; i++)
		if (fabsf(antes[i] - m->stock[0][i] - 0.8f * EE_SK_REPARAR_COSTE * coste[i]) >
			0.02f * coste[i] + 0.01f)
			goto fin;
	m->entities[casa].hp = vida = 0.2f * m->entities[casa].max_hp;
	memset(m->stock[0], 0, sizeof m->stock[0]);
	(void)ee_sk_order_repair(m, 0, &obrero, 1, casa);
	for (paso = 0; paso < 100; paso++)
		ee_sk_update(m, 0.1f);
	if (m->entities[casa].hp != vida || m->entities[obrero].state != EE_SK_IDLE)
		goto fin;
	rc = 0;
fin:
	ee_sk_free(m);
	return rc;
}

/* Agresivo persigue; quien defiende vuelve a su puesto y quien mantiene no se mueve de el. */
static int comprueba_actitudes(play_game *g)
{
	int actitud;

	if (!g->skirmish.economy)
		return 0;
	for (actitud = 0; actitud < EE_SK_ACTITUDES; actitud++) {
		ee_sk_match partida, *m = &partida;
		int s, liebre, casa, paso, rc = -1;
		float lejos = 0.0f, d;

		ee_sk_init(m, &g->economy, 100.0f, 100.0f, 1000.0f);
		m->ia_parada = 1;
		casa = ee_sk_spawn(m, EE_SK_HOUSE_ID, 1, 95.0f, 95.0f);
		s = ee_sk_spawn(m, 24, 0, 20.0f, 20.0f);
		liebre = ee_sk_spawn(m, 24, 1, 20.0f, 26.0f);
		if (casa < 0 || s < 0 || liebre < 0 || ee_sk_order_stance(m, 1, &s, 1, actitud) ||
			ee_sk_order_stance(m, 0, &casa, 1, actitud) ||
			ee_sk_order_stance(m, 0, &s, 1, EE_SK_ACTITUDES) ||
			ee_sk_order_stance(m, 0, &s, 1, actitud) != 1)
			goto fin;
		m->entities[liebre].hp = m->entities[liebre].max_hp = 1.0e6f;
		m->entities[s].hp = m->entities[s].max_hp = 1.0e6f;
		/* pasa cerca y se va lejos */
		ee_sk_order_move(m, 1, &liebre, 1, 80.0f, 26.0f);
		for (paso = 0; paso < 900; paso++) {
			ee_sk_update(m, 0.1f);
			d = hypotf(m->entities[s].x - 20.0f, m->entities[s].y - 20.0f);
			lejos = fmaxf(lejos, d);
		}
		d = hypotf(m->entities[s].x - 20.0f, m->entities[s].y - 20.0f);
		if (actitud == EE_SK_AGRESIVO ? d < 1.0f : actitud == EE_SK_DEFIENDE ?
			lejos < 1.0f || lejos > 16.0f || d > 0.2f : lejos > 0.01f)
			goto fin;
		/* pero la orden de atacar manda, y al acabar solo el agresivo busca a otro */
		m->entities[liebre].hp = 1.0f;
		ee_sk_order_attack(m, 0, &s, 1, liebre);
		for (paso = 0; paso < 900 && m->entities[liebre].alive; paso++)
			ee_sk_update(m, 0.1f);
		if (m->entities[liebre].alive)
			goto fin;
		for (paso = 0; paso < 20; paso++)
			ee_sk_update(m, 0.1f);
		if ((m->entities[s].state == EE_SK_ATTACK) != (actitud == EE_SK_AGRESIVO))
			goto fin;
		rc = 0;
fin:
		if (rc)
			ee_warn("actitud %d: se aleja %.2f", actitud, (double)lejos);
		ee_sk_free(m);
		if (rc)
			return -1;
	}
	return 0;
}

/* marchas: quien avanza atacando se para con lo que se encuentra y sigue hasta su destino;
 * con una marcha normal, no. El que patrulla va y viene, tambien los aviones, y no se
 * persigue sin fin a quien huye. Los medicos parados van solos a los heridos cercanos. */
static int comprueba_marchas(play_game *g)
{
	enum { MEDICO = 665 };
	ee_sk_match partida, *m = &partida;
	int s, casa, liebre, avion, medico, herido, lejos, i, vueltas = 0, extremo = 0, rc = -1;
	float cerca[2] = { 1.0e9f, 1.0e9f }, x;
	unsigned long paso;
	ee_sk_heal c;

	if (!g->skirmish.economy)
		return 0;
	ee_sk_init(m, &g->economy, 100.0f, 100.0f, 1000.0f);
	m->ia_parada = 1;
	if (ee_sk_spawn(m, EE_SK_AIRPORT_ID, 0, 20.0f, 85.0f) < 0 ||
		ee_sk_spawn(m, EE_SK_HOUSE_ID, 1, 95.0f, 95.0f) < 0 ||
		(s = ee_sk_spawn(m, 24, 0, 10.0f, 20.0f)) < 0)
		goto fin;
	for (i = 0; i < 2; i++) {
		if ((casa = ee_sk_spawn(m, EE_SK_HOUSE_ID, 1, 30.0f, 24.0f)) < 0)
			goto fin;
		m->entities[casa].hp = 5.0f;
		m->entities[s].x = 10.0f;
		m->entities[s].y = 20.0f;
		(i ? ee_sk_order_attack_move : ee_sk_order_move)(m, 0, &s, 1, 55.0f, 20.0f);
		for (paso = 0; paso < 800; paso++)
			ee_sk_update(m, 0.1f);
		if (m->entities[casa].alive == i || m->entities[s].state != EE_SK_IDLE ||
			m->entities[s].modo != EE_SK_MODO_DERECHO ||
			fabsf(m->entities[s].x - 55.0f) + fabsf(m->entities[s].y - 20.0f) > 0.1f)
			goto fin;
		m->entities[casa].alive = 0;
		m->estorbos_cambio = 1;
	}
	/* una liebre que corre igual que el: la deja ir */
	if ((liebre = ee_sk_spawn(m, 24, 1, 50.0f, 24.0f)) < 0)
		goto fin;
	m->entities[liebre].hp = m->entities[liebre].max_hp = 1.0e6f;
	m->entities[s].hp = m->entities[s].max_hp = 1.0e6f;
	ee_sk_order_move(m, 1, &liebre, 1, 50.0f, 90.0f);
	ee_sk_order_attack_move(m, 0, &s, 1, 10.0f, 20.0f);
	for (paso = 0; paso < 1200; paso++)
		ee_sk_update(m, 0.1f);
	if (fabsf(m->entities[s].x - 10.0f) + fabsf(m->entities[s].y - 20.0f) > 0.1f)
		goto fin;
	m->entities[liebre].alive = 0;
	/* de aqui para alla, hasta que se le manda otra cosa */
	ee_sk_order_patrol(m, 0, &s, 1, 30.0f, 20.0f);
	for (paso = 0; paso < 1500; paso++) {
		ee_sk_update(m, 0.1f);
		x = m->entities[s].x;
		if (extremo ? x < 10.2f : x > 29.8f) {
			extremo = !extremo;
			vueltas++;
		}
	}
	if (vueltas < 3 || m->entities[s].state != EE_SK_MOVE)
		goto fin;
	ee_sk_order_move(m, 0, &s, 1, 20.0f, 20.0f);
	for (paso = 0; paso < 400; paso++)
		ee_sk_update(m, 0.1f);
	if (m->entities[s].state != EE_SK_IDLE)
		goto fin;
	/* si no puede ir a ninguna parte no da vueltas sobre si mismo */
	ee_sk_order_patrol(m, 0, &s, 1, m->entities[s].x, m->entities[s].y);
	for (paso = 0; paso < 20; paso++)
		ee_sk_update(m, 0.1f);
	if (m->entities[s].state != EE_SK_IDLE)
		goto fin;
	/* un avion, repostando cuando le toca */
	if (ee_economy_get(m->economy, 72) && ee_economy_get(m->economy, 72)->air == EE_AIR_PLANE) {
		if ((avion = ee_sk_spawn(m, 72, 0, 22.0f, 85.0f)) < 0)
			goto fin;
		ee_sk_update(m, 0.1f);
		ee_sk_order_patrol(m, 0, &avion, 1, 60.0f, 85.0f);
		for (paso = 0; paso < 6000; paso++) {
			ee_sk_update(m, 0.1f);
			if (paso == 4000) /* en la segunda mitad tiene que volver a los dos */
				cerca[0] = cerca[1] = 1.0e9f;
			cerca[0] = fminf(cerca[0], fabsf(m->entities[avion].x - 60.0f));
			cerca[1] = fminf(cerca[1], fabsf(m->entities[avion].x - 22.0f));
		}
		if (!m->entities[avion].alive || cerca[0] > 2.0f || cerca[1] > 3.0f)
			goto fin;
	}
	/* el medico va al herido que ve y no al que esta lejos */
	if (ee_sk_heals(m, 0, MEDICO, &c)) {
		medico = ee_sk_spawn_object(m, MEDICO, 0, 60.0f, 50.0f, 0);
		herido = ee_sk_spawn(m, 24, 0, 60.0f, 58.0f);
		lejos = ee_sk_spawn(m, 24, 0, 60.0f, 35.0f);
		if (medico < 0 || herido < 0 || lejos < 0)
			goto fin;
		m->entities[herido].hp = 0.5f * m->entities[herido].max_hp;
		m->entities[lejos].hp = 0.5f * m->entities[lejos].max_hp;
		for (paso = 0; paso < 1500; paso++)
			ee_sk_update(m, 0.1f);
		if (m->entities[herido].hp < m->entities[herido].max_hp ||
			m->entities[lejos].hp > 0.6f * m->entities[lejos].max_hp ||
			m->entities[medico].state != EE_SK_IDLE)
			goto fin;
	}
	rc = 0;
fin:
	ee_sk_free(m);
	return rc;
}

/* combate: dos soldados enfrentados a corta distancia */
static int comprueba_combate(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	unsigned long paso;
	int a = ee_sk_spawn(m, 20, 0, 10.0f, 10.0f);
	int b = ee_sk_spawn(m, 20, 1, 11.0f, 10.0f);
	float hp_a, hp_b;

	if (a < 0 || b < 0)
		return -1;
	hp_a = m->entities[a].hp;
	hp_b = m->entities[b].hp;
	for (paso = 0; paso < 20; paso++)
		ee_sk_update(m, 0.1f);
	if (!(m->entities[a].hp < hp_a) || !(m->entities[b].hp < hp_b))
		return -1;
	return 0;
}

/* victoria: la capital rival con 1 de vida y un soldado enemigo al lado */
static int comprueba_victoria(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	unsigned long paso;
	int capital = m->capital[1];
	int a = ee_sk_spawn(m, 20, 0, m->entities[capital].x + 1.0f,
		m->entities[capital].y);

	if (a < 0)
		return -1;
	m->entities[capital].hp = 1.0f;
	for (paso = 0; paso < 100 && !m->result; paso++)
		ee_sk_update(m, 0.1f);
	if (m->result != 1)
		return -1;
	return 0;
}

/* giro: una unidad que camina hacia +X acaba mirando hacia +X */
static int comprueba_giro(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	unsigned long paso;
	int unidad;

	unidad = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0,
		m->entities[m->capital[0]].x + 2.0f, m->entities[m->capital[0]].y);
	if (unidad < 0)
		return -1;
	m->entities[unidad].dir_x = 0.0f;
	m->entities[unidad].dir_y = 1.0f;
	ee_sk_order_move(m, 0, &unidad, 1, m->entities[unidad].x + 6.0f,
		m->entities[unidad].y);
	for (paso = 0; paso < 40; paso++)
		ee_sk_update(m, 0.1f);
	if (m->entities[unidad].dir_x < 0.99f || m->entities[unidad].dir_y > 0.05f ||
		m->entities[unidad].dir_y < -0.05f)
		return -1;
	return 0;
}

/* construccion: sin cuartel no se encola un soldado, y una torre levantada por
 * un ciudadano acaba terminada. Se parte de la segunda epoca. */
static int comprueba_construccion(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	unsigned long paso;
	int obrero, sitio;
	float x = m->entities[m->capital[0]].x + 6.0f, y = m->entities[m->capital[0]].y;

	m->epoch[0]++;
	if (ee_sk_pop_cap(m, 0) != m->unit_limit / m->n_jugadores)
		return -1;
	if (ee_sk_queue(m, 0, 20) == 0)
		return -1; /* sin cuartel no se puede encolar un clubman */
	m->stock[0][EE_RESOURCE_WOOD] += 500.0f;
	m->stock[0][EE_RESOURCE_STONE] += 500.0f;
	obrero = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0,
		m->entities[m->capital[0]].x + 3.0f, m->entities[m->capital[0]].y);
	if (obrero < 0)
		return -1;
	if (ee_sk_find_site(m, 47, 0, 40, &x, &y) != 0)
		return -1;
	sitio = ee_sk_order_build(m, 0, &obrero, 1, 47, x, y);
	if (sitio < 0 || !m->entities[sitio].under_construction)
		return -1;
	/* un soldado no levanta edificios */
	{
		int soldado = ee_sk_spawn(m, 20, 0, x + 1.0f, y);

		if (soldado < 0 || ee_sk_order_work(m, 0, &soldado, 1, sitio) != 0)
			return -1;
		m->entities[soldado].alive = 0;
	}
	{
		/* la torre real tarda 150 s: el limite sale del tiempo del arbol */
		float tiempo = ee_sk_object_time(m, 47);
		unsigned long limite = tiempo > 0.0f ?
			(unsigned long)(tiempo * 10.0f) + 400ul : 800ul;

		for (paso = 0; paso < limite && m->entities[sitio].under_construction; paso++)
			ee_sk_update(m, 0.1f);
	}
	if (m->entities[sitio].under_construction ||
		m->entities[sitio].hp < m->entities[sitio].max_hp)
		return -1;
	if (m->entities[obrero].state != EE_SK_IDLE)
		return -1;
	return 0;
}

/* huellas: que se puede poner junto a que. El mapa se vacia y los edificios se
 * colocan a una distancia dada en celdas del marco del juego. */
static int comprueba_huellas(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	ee_sk_footprint a, b;
	size_t i;
	/* centro del mapa, en un vertice de las celdas del juego */
	float cx = 0.5f * m->width, cy = 0.5f * m->height, x, y;
	int capital = m->capital[0], cuartel, estorbo, k;
	/* desplazamiento en el marco del juego (x, y), edificio y lo esperado
	 * junto a una capital de 2 x 2 */
	static const struct {
		float dx, dy;
		uint32_t id;
		int estado;
	} caso[] = {
		{ 0.0f, 0.0f, 37, EE_SK_OBRA_SOBRE_EDIFICIO },  /* casa de 1 x 1 encima */
		{ 0.5f, 1.0f, 37, EE_SK_OBRA_SOBRE_EDIFICIO },  /* la pisa a medias */
		{ 0.5f, 1.5f, 37, EE_SK_OBRA_OK },              /* pegada a un lado */
		{ -1.5f, 0.5f, 37, EE_SK_OBRA_OK },
		{ 1.5f, 1.5f, 37, EE_SK_OBRA_OK },              /* esquina con esquina */
		{ 0.0f, 1.5f, 34, EE_SK_OBRA_SOBRE_EDIFICIO },  /* cuartel de 2 x 2 */
		{ 1.0f, -1.0f, 34, EE_SK_OBRA_SOBRE_EDIFICIO },
		{ 0.0f, 2.0f, 34, EE_SK_OBRA_OK },
		{ -2.0f, 1.0f, 34, EE_SK_OBRA_OK },
		{ 0.5f, -1.5f, 47, EE_SK_OBRA_OK }              /* torre pegada */
	};

	m->relieve = NULL; /* el terreno tiene su prueba: comprueba_pista */
	for (i = 0; i < m->n_sources; i++)
		m->sources[i].remaining = 0.0f;
	for (i = EE_RESOURCE_FOOD; i <= EE_RESOURCE_IRON; i++)
		m->stock[0][i] = 10000.0f;
	ee_sk_snap_site(m, EE_SK_CAPITAL_ID, &cx, &cy);
	m->entities[capital].x = cx;
	m->entities[capital].y = cy;
	for (i = 0; i < sizeof caso / sizeof caso[0]; i++) {
		x = cx + 0.5f * (caso[i].dx + caso[i].dy);
		y = cy + 0.5f * (caso[i].dy - caso[i].dx);
		k = ee_sk_build_state(m, 0, caso[i].id, x, y, &estorbo);
		if (k != caso[i].estado || estorbo != (k == EE_SK_OBRA_OK ? -1 : capital))
			return -1;
	}
	/* da igual de quien sea y que siga en obras; destruido ya no estorba */
	m->entities[capital].team = 1;
	m->entities[capital].under_construction = 1;
	if (ee_sk_build_state(m, 0, 37, cx, cy, NULL) != EE_SK_OBRA_SOBRE_EDIFICIO)
		return -1;
	m->entities[capital].team = 0;
	m->entities[capital].under_construction = 0;
	m->entities[capital].alive = 0;
	if (ee_sk_build_state(m, 0, 37, cx, cy, NULL) != EE_SK_OBRA_OK)
		return -1;
	/* una fuente estorba hasta que se agota */
	k = ee_sk_add_source(m, 50, EE_RESOURCE_GOLD, cx, cy + 0.5f, 100.0f);
	if (k < 0 || ee_sk_build_state(m, 0, 34, cx, cy, &estorbo) != EE_SK_OBRA_SOBRE_RECURSO ||
		estorbo != k)
		return -1;
	m->sources[k].remaining = 0.0f;
	if (ee_sk_build_state(m, 0, 34, cx, cy, NULL) != EE_SK_OBRA_OK)
		return -1;
	/* borde del mapa: la huella de una casa puede tocarlo, pero no salirse */
	if (ee_sk_build_state(m, 0, 37, 0.5f, 4.5f, NULL) != EE_SK_OBRA_OK ||
		ee_sk_build_state(m, 0, 37, 0.25f, 4.5f, NULL) != EE_SK_OBRA_FUERA_DEL_MAPA ||
		ee_sk_build_state(m, 0, 34, 0.5f, 4.5f, NULL) != EE_SK_OBRA_FUERA_DEL_MAPA ||
		ee_sk_build_state(m, 0, 37, m->width - 0.5f, 4.5f, NULL) != EE_SK_OBRA_OK ||
		ee_sk_build_state(m, 0, 37, m->width, 4.5f, NULL) != EE_SK_OBRA_FUERA_DEL_MAPA ||
		ee_sk_build_state(m, 0, 37, 4.5f, m->height, NULL) != EE_SK_OBRA_FUERA_DEL_MAPA)
		return -1;
	/* giro: un cuadrado de lado 1 a 45 grados llega mas lejos, a 0,707 + 0,5 */
	ee_sk_footprint_at(m, 37, cx, cy, 0.0f, 0.0f, &a);
	for (k = 0; k < 2; k++) {
		float d = k ? 1.22f : 1.18f;

		ee_sk_footprint_at(m, 37, cx + 0.5f * d, cy + 0.5f * d, 1.0f, 0.0f, &b);
		if (ee_sk_footprint_overlap(&a, &b) != !k || ee_sk_footprint_overlap(&b, &a) != !k)
			return -1;
		ee_sk_footprint_at(m, 37, cx + 0.5f * d, cy + 0.5f * d, 1.0f, 1.0f, &b);
		if (ee_sk_footprint_overlap(&a, &b))
			return -1;
	}
	/* encajar en las celdas es estable y deja pegados los vecinos */
	x = cx + 0.13f;
	y = cy - 0.21f;
	ee_sk_snap_site(m, 34, &x, &y);
	if (x != cx || y != cy)
		return -1;
	cuartel = ee_sk_spawn(m, 34, 0, cx, cy);
	if (cuartel < 0 || ee_sk_find_site(m, 34, 0, 8, &x, &y) != 0 ||
		fabsf(x - cx) + fabsf(y - cy) > 2.01f || ee_sk_spawn(m, 34, 0, x, y) < 0)
		return -1;
	return edificios_montados(m) ? -1 : 0;
}

/* obras de la IA: con los sitios de alrededor de su capital ocupados, encuentra
 * otro para el cuartel y para la obra siguiente */
static int comprueba_obras_ia(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	float x, y;
	size_t montados;
	int i, j, r;

	x = m->entities[m->capital[1]].x;
	y = m->entities[m->capital[1]].y;
	for (i = -1; i <= 1; i++)
		for (j = -1; j <= 1; j++)
			if ((i || j) && ee_sk_spawn(m, 34, 0, x + (float)(i + j) * 1.5f,
				y + (float)(j - i) * 1.5f) < 0)
				return -1;
	montados = edificios_montados(m);
	for (i = 0; i < 10; i++)
		if (ee_sk_spawn(m, EE_SK_CITIZEN_ID, 1, x, y) < 0)
			return -1;
	for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++)
		m->stock[1][r] = 3000.0f;
	/* sin nadie que ataque ni gane la partida mientras tanto */
	for (i = 0; i < (int)m->n_entities; i++)
		if (m->entities[i].team == 0 && !m->entities[i].building)
			m->entities[i].alive = 0;
	m->ia_parada = 0;
	/* la capital, el cuartel y otra mas */
	for (i = 0; i < 1000 && cuenta_edificios(m, 1, 0) < 3; i++)
		ee_sk_update(m, 0.1f);
	return cuenta_edificios(m, 1, EE_SK_BARRACKS_ID) >= 1 &&
		cuenta_edificios(m, 1, 0) >= 3 && edificios_montados(m) == montados &&
		montados == 0 ? 0 : -1;
}

/* Vida que pierde el ciudadano `victima` en un segundo de golpes de `agresor`. */
static float golpes_recibidos(ee_sk_match *m, int victima, int agresor)
{
	ee_sk_entity *v = &m->entities[victima], *a = &m->entities[agresor];
	float x = v->x, y = v->y;
	int paso;

	v->hp = v->max_hp = 10000.0f;
	a->hp = a->max_hp = 10000.0f;
	a->x = x + 0.5f;
	a->y = y;
	ee_sk_order_attack(m, 1, &agresor, 1, victima);
	for (paso = 0; paso < 100; paso++) {
		v->x = x;
		v->y = y;
		ee_sk_update(m, 0.1f);
	}
	v->x = x;
	v->y = y;
	return v->max_hp - v->hp;
}

/* Lo que pierden `quien` y su vecino en un segundo de disparos de un `tipo`. */
static void disparo_de_prueba(ee_sk_match *m, uint32_t tipo, int quien, int vecino,
		float *directo, float *rebote)
{
	int tirador = ee_sk_spawn_object(m, tipo, 1, m->entities[quien].x,
		m->entities[quien].y - 0.4f, 0), i;

	*directo = *rebote = -1.0f;
	if (tirador < 0)
		return;
	m->entities[tirador].hp = m->entities[quien].hp = m->entities[vecino].hp = 1.0e5f;
	ee_sk_order_attack(m, 1, &tirador, 1, quien);
	for (i = 0; i < 10; i++)
		ee_sk_update(m, 0.1f);
	*directo = 1.0e5f - m->entities[quien].hp;
	*rebote = 1.0e5f - m->entities[vecino].hp;
	m->entities[tirador].alive = 0;
}

/* El dano en zona: entero dentro del radio, la mitad a medio anillo, nada fuera, y a los
 * edificios desde sus paredes. */
static int comprueba_zona(ee_sk_match *m, float x, float y)
{
	const float s = x < 0.5f * m->width ? 1.0f : -1.0f, t = y < 0.5f * m->height ? 1.0f : -1.0f;
	ee_sk_zona zona, otra;
	float d[4], directo, da[4], lado;
	ee_sk_footprint h;
	int blanco, casa, i, k;

	if (!ee_sk_area(m, 0, 101, &zona) || !ee_sk_area(m, 0, EE_SK_B29_ID, &otra) ||
		ee_sk_area(m, 0, 24, &(ee_sk_zona){ 0 }) || zona.borde != zona.entero * EE_SK_ZONA_BORDE ||
		otra.borde != otra.entero || !(otra.entero > zona.entero)) {
		fprintf(stderr, "  dano en zona: los radios no son los suyos\n");
		return -1;
	}
	for (i = 0; (size_t)i < m->n_entities; i++)
		if (m->entities[i].alive && fabsf(m->entities[i].x - x) < 9.0f && fabsf(m->entities[i].y - y) < 9.0f)
			m->entities[i].alive = 0;
	x += 4.0f * s;
	y += 4.0f * t;
	d[0] = 0.9f * zona.entero * EE_SK_CELDA_JUEGO;
	d[1] = 0.5f * (zona.entero + zona.borde) * EE_SK_CELDA_JUEGO;
	d[2] = 1.05f * zona.borde * EE_SK_CELDA_JUEGO;
	for (k = 0; k < 3; k++) {
		int vecino;

		blanco = ee_sk_spawn(m, 10, 0, x, y);
		vecino = ee_sk_spawn(m, 10, 0, x, y + d[k] * t);
		if (blanco < 0 || vecino < 0)
			return -1;
		m->entities[blanco].marcas = m->entities[vecino].marcas = EE_SK_MARCA_QUIETA;
		disparo_de_prueba(m, 101, blanco, vecino, &directo, &da[k]);
		da[k] /= directo > 0.0f ? directo : 1.0f;
		m->entities[blanco].alive = m->entities[vecino].alive = 0;
	}
	/* una casa con el centro fuera del radio y la pared dentro */
	blanco = ee_sk_spawn(m, 10, 0, x, y);
	casa = ee_sk_spawn(m, EE_SK_BARRACKS_ID, 0, x, y);
	if (blanco < 0 || casa < 0)
		return -1;
	m->entities[casa].under_construction = 0;
	ee_sk_footprint_of(m, &m->entities[casa], &h);
	lado = h.medio_a + 0.5f * zona.entero * EE_SK_CELDA_JUEGO;
	m->entities[casa].x = x + lado * h.eje_x * (h.eje_x * s > 0.0f ? 1.0f : -1.0f);
	m->entities[casa].y = y + lado * h.eje_y * (h.eje_x * s > 0.0f ? 1.0f : -1.0f);
	disparo_de_prueba(m, 101, blanco, casa, &directo, &da[3]);
	if (!(fabsf(da[0] - 1.0f) < 0.02f && da[1] > 0.4f && da[1] < 0.6f && da[2] == 0.0f && da[3] > 0.0f &&
		lado > zona.entero * EE_SK_CELDA_JUEGO)) {
		fprintf(stderr, "  dano en zona: dentro %g, en el anillo %g, fuera %g, edificio %g (a %g de %g)\n",
			(double)da[0], (double)da[1], (double)da[2], (double)da[3], (double)lado,
			(double)(zona.entero * EE_SK_CELDA_JUEGO));
		return -1;
	}
	m->entities[blanco].alive = m->entities[casa].alive = 0;
	return 0;
}

/* armaduras y area de efecto: la lanza (golpe punzante) le hace al arquero, que
 * lleva 3 de armadura punzante, tres puntos menos por golpe; la artilleria alcanza
 * tambien al de al lado y la lanza no */
static int comprueba_armaduras(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	const ee_economy_object *lancero, *arquero, *canon;
	float directo, rebote, esperado, x, y;
	int blanco, vecino;

	if (!m->economy)
		return 0;
	lancero = ee_economy_get(m->economy, 24);
	arquero = ee_economy_get(m->economy, 10);
	canon = ee_economy_get(m->economy, 101);
	if (!lancero || !arquero || !canon || lancero->damage_type != 2 ||
		arquero->armour[2] != 3.0f || canon->blast_radius != 1.75f)
		return -1;
	m->relieve = NULL;
	/* lejos de la capital, que tambien dispara */
	x = m->entities[m->capital[0]].x < 0.5f * m->width ? m->width - 5.0f : 5.0f;
	y = m->entities[m->capital[0]].y < 0.5f * m->height ? m->height - 5.0f : 5.0f;
	blanco = ee_sk_spawn(m, 10, 0, x, y);
	vecino = ee_sk_spawn(m, 10, 0, x + 0.8f, y);
	if (blanco < 0 || vecino < 0)
		return -1;
	disparo_de_prueba(m, 24, blanco, vecino, &directo, &rebote);
	esperado = (lancero->attack * ee_economy_multiplier(m->economy, lancero, arquero) - 3.0f) /
		lancero->attack_period;
	if (fabsf(directo - esperado) > 0.05f * esperado || rebote != 0.0f)
		return -1;
	disparo_de_prueba(m, 101, blanco, vecino, &directo, &rebote);
	return directo > 0.0f && rebote > 0.0f ? comprueba_zona(m, x, y) : -1;
}

/* Sin capitolios se sigue con un centro de ciudad, un puerto o un astillero terminados, y sin
 * ninguno se pierde. Tambien vale para el rival, que sigue teniendo desde donde pensar. */
static int comprueba_sin_capitolio(ee_sk_match *m)
{
	static const uint32_t otros[] = { EE_SK_TOWN_CENTER_ID, EE_SK_DOCK_ID, EE_SK_SHIPYARD_ID };
	size_t i, k;
	int uno[3], team;

	for (team = 1; team >= 0; team--) { /* el que pierde de verdad es el 0 */
		for (k = 0; k < 3; k++) {
			/* el centro de ciudad no tiene regla propia: sale de poblar */
			uno[k] = ee_sk_spawn(m, EE_SK_HOUSE_ID, team, 4.0f + 6.0f * (float)k,
				4.0f + 6.0f * (float)team);
			if (uno[k] < 0)
				return -1;
			m->entities[uno[k]].type_id = otros[k];
			m->entities[uno[k]].under_construction = 0;
		}
		for (i = 0; i < m->n_entities; i++)
			if (m->entities[i].team == team && (m->entities[i].type_id == EE_SK_CAPITAL_ID ||
				((m->entities[i].type_id == EE_SK_TOWN_CENTER_ID || m->entities[i].type_id == EE_SK_DOCK_ID ||
				m->entities[i].type_id == EE_SK_SHIPYARD_ID) && (int)i != uno[0] && (int)i != uno[1] &&
				(int)i != uno[2])))
				m->entities[i].alive = 0;
		for (k = 0; k < 3; k++) {
			ee_sk_update(m, 0.1f);
			if (m->result || m->capital[team] != uno[k]) {
				fprintf(stderr, "  sin capitolio: el jugador %d no sigue con el objeto %u\n", team,
					(unsigned)otros[k]);
				return -1;
			}
			if (team == 0 || k < 2)
				m->entities[uno[k]].alive = 0;
		}
	}
	/* una obra no salva */
	m->entities[uno[0]].alive = m->entities[uno[0]].under_construction = 1;
	m->entities[uno[0]].build_left = m->entities[uno[0]].build_total = 100.0f;
	ee_sk_update(m, 0.1f);
	if (m->result != -1) {
		fprintf(stderr, "  sin capitolio: sin nada que lo sustituya no se pierde\n");
		return -1;
	}
	return 0;
}

/* Quien levanta un asentamiento se pone con lo mas cercano, si hay algo cerca. */
static int comprueba_tras_asentamiento(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	int c[2], sitio, fuente = -1, vuelta, i, paso;
	float x, y;
	size_t k;

	if (!m->economy)
		return 0;
	m->relieve = NULL;
	for (k = 0; k < m->n_sources; k++)
		m->sources[k].remaining = 0.0f;
	for (i = 0; i < 7; i++)
		m->stock[0][i] = 5000.0f;
	x = m->entities[m->capital[0]].x;
	y = m->entities[m->capital[0]].y < 0.5f * m->height ? m->height - 8.0f : 8.0f;
	for (vuelta = 0; vuelta < 2; vuelta++) { /* primero sin nada cerca */
		if (vuelta && ((fuente = ee_sk_add_source(m, 50, EE_RESOURCE_GOLD, x + 5.0f, y, 300.0f)) < 0 ||
			ee_sk_add_source(m, 50, EE_RESOURCE_GOLD, x + 8.0f, y, 300.0f) < 0))
			return -1;
		for (i = 0; i < 2; i++)
			c[i] = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, x - 3.0f, y + 0.5f * (float)i);
		sitio = ee_sk_spawn(m, EE_SK_SETTLEMENT_ID, 0, x, y);
		if (c[0] < 0 || c[1] < 0 || sitio < 0)
			return -1;
		m->entities[sitio].under_construction = 1;
		m->entities[sitio].build_left = m->entities[sitio].build_total = 4.0f;
		if (ee_sk_order_work(m, 0, c, 2, sitio) != 2)
			return -1;
		for (paso = 0; paso < 300 && m->entities[sitio].under_construction; paso++)
			ee_sk_update(m, 0.1f);
		ee_sk_update(m, 0.1f);
		for (i = 0; i < 2; i++)
			if (vuelta ? m->entities[c[i]].state != EE_SK_GATHER || m->entities[c[i]].source != fuente :
				m->entities[c[i]].state != EE_SK_IDLE) {
				fprintf(stderr, "  tras el asentamiento, vuelta %d: estado %d, fuente %d\n", vuelta,
					m->entities[c[i]].state, m->entities[c[i]].source);
				return -1;
			}
		m->entities[c[0]].alive = m->entities[c[1]].alive = m->entities[sitio].alive = 0;
	}
	return 0;
}

/* poblar: cinco ciudadanos convierten un asentamiento en centro de ciudad y diez mas,
 * en capitolio; quien entra deja de contar. La bonificacion no baja nunca al mejorar. */
static int comprueba_poblar(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	int sel[16], sitio, soldado, i, antes, paso;
	float x, y, bono = 0.0f;

	if (!m->economy)
		return 0;
	m->relieve = NULL;
	x = m->entities[m->capital[0]].x;
	y = m->entities[m->capital[0]].y < 0.5f * m->height ? m->height - 6.0f : 6.0f;
	sitio = ee_sk_spawn(m, EE_SK_SETTLEMENT_ID, 0, x, y);
	soldado = ee_sk_spawn(m, 24, 0, x + 2.0f, y);
	antes = ee_sk_population(m, 0);
	for (i = 0; i < 16; i++)
		sel[i] = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, x + 2.0f, y);
	if (sitio < 0 || sel[15] < 0 || ee_sk_populate_room(m, sitio) != 5 ||
		ee_sk_order_populate(m, 0, &soldado, 1, sitio) != 0 ||
		ee_sk_order_populate(m, 0, sel, 16, sitio) != 5)
		return -1;
	for (paso = 0; paso < 100; paso++) {
		ee_sk_update(m, 0.1f);
		if (ee_sk_deposit_bonus(m, sitio) < bono)
			return -1;
		bono = ee_sk_deposit_bonus(m, sitio);
	}
	if (m->entities[sitio].type_id != EE_SK_TOWN_CENTER_ID || fabsf(bono - 0.25f) > 0.001f ||
		ee_sk_population(m, 0) != antes + 11 ||
		ee_sk_order_populate(m, 0, sel + 5, 11, sitio) != 10)
		return -1;
	for (paso = 0; paso < 100; paso++) {
		ee_sk_update(m, 0.1f);
		if (ee_sk_deposit_bonus(m, sitio) < bono)
			return -1;
		bono = ee_sk_deposit_bonus(m, sitio);
	}
	if (m->entities[sitio].type_id != EE_SK_CAPITAL_ID || m->entities[sitio].dentro != 15 ||
		ee_sk_population(m, 0) != antes + 1)
		return -1;
	/* con otro capitolio en pie, perder el primero no es perder la partida */
	m->entities[m->capital[0]].alive = 0;
	m->capital[0] = sitio;
	ee_sk_update(m, 0.1f);
	return m->result == 0 ? comprueba_sin_capitolio(m) : -1;
}

/* rival: sale otra oleada aunque la anterior siga peleando. Y el hueco de una entidad
 * muerta no hereda a quien la tenia por objetivo ni por obra. */
static int comprueba_oleadas(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	int i, j, oleada, obrero, sitio, nueva;
	float x = m->entities[m->capital[1]].x, y = m->entities[m->capital[1]].y;

	m->relieve = NULL;
	m->ia_parada = 0;
	m->entities[m->capital[0]].hp = m->entities[m->capital[0]].max_hp = 1.0e6f;
	for (i = 1; i <= 2; i++) {
		for (j = 0; j < 4 + 2 * i; j++)
			if (ee_sk_spawn(m, 24, 1, x + 2.0f, y + 2.0f) < 0)
				return -1;
		oleada = m->ia[1].oleada;
		for (j = 0; j < 25; j++)
			ee_sk_update(m, 0.1f);
		if (m->ia[1].oleada <= oleada)
			return -1;
	}
	obrero = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, 2.0f, 2.0f);
	sitio = ee_sk_spawn(m, EE_SK_HOUSE_ID, 0, 4.0f, 4.0f);
	if (obrero < 0 || sitio < 0)
		return -1;
	m->entities[obrero].state = EE_SK_BUILD;
	m->entities[obrero].build_site = sitio;
	for (i = 0; i < (int)m->n_entities; i++)
		if (i != sitio && !m->entities[i].alive)
			m->entities[i].alive = 1; /* que solo quede ese hueco */
	m->entities[sitio].alive = 0;
	nueva = ee_sk_spawn(m, EE_SK_HOUSE_ID, 1, 4.0f, 4.0f);
	return nueva == sitio && m->entities[obrero].build_site == -1 ? 0 : -1;
}

/* moral: cada casa entera dentro del area de la capital suma un punto, hasta
 * cuatro; aguanta mas quien esta dentro. Las casas no suben la poblacion. */
static int comprueba_moral(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	int capital = m->capital[0], casas[5], i, vecino, lejano, jinete, avion, enemigo;
	float cx = m->entities[capital].x, cy = m->entities[capital].y;
	float radio = ee_sk_morale_radius(m, EE_SK_CAPITAL_ID), sin_moral, con_moral;
	int gente = ee_sk_population(m, 0), tope = ee_sk_pop_cap(m, 0);

	m->relieve = NULL;
	if (!(radio > 7.0f && radio < 7.1f) || ee_sk_morale_radius(m, EE_SK_HOUSE_ID) > 0.0f)
		return -1;
	vecino = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, cx + 3.0f, cy);
	lejano = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, cx + radio + 0.5f, cy);
	jinete = ee_sk_spawn(m, 137, 0, cx, cy + 3.0f);
	avion = ee_sk_spawn(m, 72, 0, cx, cy - 3.0f);
	enemigo = ee_sk_spawn(m, 20, 1, cx + 3.5f, cy);
	if (vecino < 0 || lejano < 0 || jinete < 0 || avion < 0 || enemigo < 0)
		return -1;
	/* el jinete cuenta dos */
	if (ee_sk_population(m, 0) != gente + 5)
		return -1;
	sin_moral = golpes_recibidos(m, vecino, enemigo);
	/* durante los golpes, los demas han acudido a defender */
	m->entities[lejano].x = cx + radio + 0.5f;
	m->entities[lejano].y = cy;
	m->entities[jinete].x = cx;
	m->entities[jinete].y = cy + 3.0f;
	/* la primera casa se sale del area; las otras cuatro caben */
	for (i = 0; i < 5; i++) {
		casas[i] = ee_sk_spawn(m, EE_SK_HOUSE_ID, 0, cx - (i ? 4.0f : radio - 0.2f),
			cy + (i ? 2.0f * (float)(i - 3) + 1.0f : 0.0f));
		if (casas[i] < 0 || ee_sk_town_morale(m, capital) != i ||
			ee_sk_morale(m, vecino) != i || ee_sk_morale(m, jinete) != i ||
			ee_sk_morale(m, lejano) != 0 || ee_sk_morale(m, avion) != 0 ||
			ee_sk_morale(m, enemigo) != 0)
			return -1;
	}
	con_moral = golpes_recibidos(m, vecino, enemigo);
	if (!(con_moral > 0.0f) || fabsf(sin_moral / con_moral - 1.4f) > 0.02f)
		return -1;
	/* una quinta no suma; una obra tampoco, y sin capital no hay nada */
	if (ee_sk_spawn(m, EE_SK_HOUSE_ID, 0, cx, cy - 4.0f) < 0 ||
		ee_sk_town_morale(m, capital) != 4)
		return -1;
	m->entities[casas[1]].under_construction = m->entities[casas[2]].under_construction = 1;
	if (ee_sk_town_morale(m, capital) != 3 || ee_sk_pop_cap(m, 0) != tope)
		return -1;
	m->entities[capital].alive = 0;
	if (ee_sk_morale(m, vecino) != 0)
		return -1;
	/* con la poblacion en el tope no se encola a nadie */
	m->entities[capital].alive = 1;
	m->stock[0][EE_RESOURCE_FOOD] = 1000.0f;
	m->unit_limit = m->n_jugadores * ee_sk_population(m, 0);
	if (ee_sk_queue(m, 0, EE_SK_CITIZEN_ID) == 0)
		return -1;
	m->unit_limit += m->n_jugadores;
	return ee_sk_queue(m, 0, EE_SK_CITIZEN_ID) == 0 &&
		ee_sk_queue(m, 0, EE_SK_CITIZEN_ID) != 0 ? 0 : -1;
}

/* investigacion: con el arbol cargado, el arquero (10) no esta disponible hasta
 * que se investiga su tecnologia en la galeria de tiro (54) */
static int comprueba_investigacion(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	unsigned long paso;
	uint32_t ofertas[EE_HUD_OFERTAS];
	size_t n;
	int galeria;
	float antes;

	if (!m->techtree)
		return 0;
	n = ee_sk_research_offers(m, ofertas, EE_HUD_OFERTAS);
	if (n == 0)
		return -1;
	/* sin edificio que la ofrezca no se puede encolar */
	if (ee_sk_research_state(m, 0, 3060) != EE_SK_TECH_SIN_EDIFICIO)
		return -1;
	galeria = ee_sk_spawn(m, 54, 0, m->entities[m->capital[0]].x + 4.0f,
		m->entities[m->capital[0]].y - 4.0f);
	if (galeria < 0)
		return -1;
	/* la tecnologia del arquero empieza en Cobre (epoca 2) y cuesta 25 de
	 * madera y 25 de oro */
	m->epoch[0] = 2;
	m->stock[0][EE_RESOURCE_WOOD] += 500.0f;
	m->stock[0][EE_RESOURCE_GOLD] += 500.0f;
	if (ee_sk_research_state(m, 0, 3060) != EE_SK_TECH_OK ||
		ee_sk_available(m, 0, 10) != 0)
		return -1;
	antes = m->stock[0][EE_RESOURCE_WOOD];
	if (ee_sk_queue_research(m, 0, 3060) != 0 ||
		ee_sk_research_queue(m, 0, ofertas, 32) != 1 ||
		!(m->stock[0][EE_RESOURCE_WOOD] < antes) ||
		ee_sk_research_state(m, 0, 3060) != EE_SK_TECH_EN_COLA)
		return -1;
	for (paso = 0; paso < 2000 && m->research_len[0] > 0; paso++)
		ee_sk_update(m, 0.1f);
	if (!ee_sk_research_done(m, 0, 3060) || !ee_sk_available(m, 0, 10) ||
		ee_sk_research_state(m, 0, 3060) != EE_SK_TECH_YA_INVESTIGADA ||
		ee_sk_research_done(m, 1, 3060))
		return -1;
	/* la siguiente de la cadena pide esta como requisito: en Cobre todavia
	 * no se ofrece, y en la Alta Edad Media si */
	if (ee_sk_research_state(m, 0, 5080) != EE_SK_TECH_EPOCA)
		return -1;
	m->epoch[0] = 4;
	if (ee_sk_research_state(m, 0, 5080) != EE_SK_TECH_OK)
		return -1;
	return 0;
}

/* investigacion de la recoleccion: se ofrecen todas, quitan su parte del tiempo de su
 * recurso y de ninguno mas, y solo a quien las investiga */
static int comprueba_tecnicas(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	uint32_t ofertas[EE_HUD_OFERTAS], piedra = 0, madera = 0;
	const ee_techtree_db *db = m->techtree;
	size_t n, i, k;
	int quedan = 0, paso, sin, con;
	float antes, antes_madera, lleva_sin, lleva_con;

	if (!db)
		return 0;
	n = ee_sk_research_offers(m, ofertas, EE_HUD_OFERTAS);
	for (i = 0; i < db->n_nodes; i++) {
		const ee_tech_node *t = &db->nodes[i];
		int recolecta = 0;

		for (k = 0; k < t->n_effects; k++)
			recolecta |= t->effects[k].type == EE_EFFECT_ATTRIBUTE &&
				t->effects[k].attribute >= EE_ATTRIBUTE_GATHER_WOOD &&
				t->effects[k].attribute <= EE_ATTRIBUTE_GATHER_FARM;
		if (!recolecta)
			continue;
		quedan++;
		for (k = 0; k < n && ofertas[k] != t->tech_id; k++)
			;
		quedan -= k < n;
	}
	for (i = 0; i < m->n_sources; i++) {
		if (m->sources[i].resource_type == EE_RESOURCE_STONE)
			piedra = m->sources[i].object_id;
		else if (m->sources[i].resource_type == EE_RESOURCE_WOOD)
			madera = m->sources[i].object_id;
	}
	if (quedan || !n)
		return -1;
	if (!piedra || !madera)
		return 0; /* el mapa no trae los dos */
	antes = ee_sk_gather_rate(m, 0, EE_SK_CITIZEN_ID, piedra);
	antes_madera = ee_sk_gather_rate(m, 0, EE_SK_CITIZEN_ID, madera);
	/* mangos (2050): 75 de comida y 50 de madera, en la capital desde Piedra */
	m->epoch[0] = m->epoch[1] = 1;
	m->stock[0][EE_RESOURCE_FOOD] = m->stock[0][EE_RESOURCE_WOOD] = 100.0f;
	if (ee_sk_queue_research(m, 0, 2050) != 0 ||
		fabsf(m->stock[0][EE_RESOURCE_FOOD] - 25.0f) > 0.01f)
		return -1;
	for (paso = 0; paso < 2000 && m->research_len[0] > 0; paso++)
		ee_sk_update(m, 0.1f);
	if (fabsf(ee_sk_gather_rate(m, 0, EE_SK_CITIZEN_ID, piedra) * 0.85f / antes - 1.0f) > 0.001f ||
		ee_sk_gather_rate(m, 1, EE_SK_CITIZEN_ID, piedra) != antes ||
		ee_sk_gather_rate(m, 0, EE_SK_CITIZEN_ID, madera) != antes_madera)
		return -1;
	/* y se nota en lo que cargan dos ciudadanos, uno de cada equipo, en la misma fuente */
	i = (size_t)ee_sk_add_source(m, piedra, EE_RESOURCE_STONE, m->entities[m->capital[0]].x + 6.0f,
		m->entities[m->capital[0]].y, 1000.0f);
	con = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, m->sources[i].x, m->sources[i].y);
	sin = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 1, m->sources[i].x, m->sources[i].y);
	if (con < 0 || sin < 0)
		return -1;
	ee_sk_order_gather(m, 0, &con, 1, (int)i);
	ee_sk_order_gather(m, 1, &sin, 1, (int)i);
	m->entities[con].hp = m->entities[sin].hp = 1.0e6f;
	for (paso = 0; paso < 600 && m->entities[con].carga < 5.0f; paso++) {
		m->entities[con].x = m->entities[sin].x = m->sources[i].x;
		m->entities[con].y = m->entities[sin].y = m->sources[i].y;
		ee_sk_update(m, 0.1f);
	}
	lleva_con = m->entities[con].carga;
	lleva_sin = m->entities[sin].carga;
	return lleva_sin > 0.0f && fabsf(lleva_con / lleva_sin * 0.85f - 1.0f) < 0.02f ? 0 : -1;
}

/* Entidad de muralla o puerta del equipo 0 en (x, y), o -1. */
static int muro_en(const ee_sk_match *m, float x, float y)
{
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].muro && m->entities[i].team == 0 &&
			fabsf(m->entities[i].x - x) < 0.1f && fabsf(m->entities[i].y - y) < 0.1f)
			return (int)i;
	return -1;
}

/* murallas: una linea con un quiebro toma las piezas y los giros que tocan, se
 * cobra por tramo, un obrero la termina entera y admite una puerta, que recibe el
 * dano a la vez y cae entera */
static int comprueba_murallas(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	const ee_sk_entity *c = &m->entities[m->capital[0]];
	/* nueve pasos en linea recta y cuatro en diagonal, hacia el centro del mapa */
	float x0 = c->x + 5.0f, y0 = c->y, x1 = x0 + 4.5f + 4.0f, y1 = y0 - 4.5f, piedra, coste[7];
	ee_sk_wall_cell tramo[EE_SK_WALL_CELLS];
	float celdas[EE_PUERTA_CELDAS][2];
	int obrero = -1, i, k, postes = 0, rectos = 0, diagonales = 0, puerta;
	unsigned long paso;
	size_t n;

	/* se prueba el trazado, no el terreno: en algunos mapas el centro es agua */
	m->relieve = NULL;
	/* sin datos del juego no hay epoca de Cobre ni murallas */
	if (!m->economy || !ee_economy_get(m->economy, EE_SK_WALL_ID))
		return 0;
	ee_sk_snap_site(m, EE_SK_WALL_ID, &x0, &y0);
	ee_sk_snap_site(m, EE_SK_WALL_ID, &x1, &y1);
	for (n = 0; n < m->n_sources; n++)
		m->sources[n].remaining = 0.0f;
	for (n = 0; n < m->n_entities && obrero < 0; n++)
		if (m->entities[n].alive && m->entities[n].team == 0 && !m->entities[n].building)
			obrero = (int)n;
	m->epoch[0] = 0;
	if (obrero < 0 || ee_sk_order_wall(m, 0, &obrero, 1, x0, y0, x1, y1) != 0)
		return -1;
	m->epoch[0] = 2;
	if (ee_sk_object_cost(m, EE_SK_WALL_ID, coste) != 0)
		return -1;
	/* con piedra para tres tramos solo se marcan tres */
	m->stock[0][EE_RESOURCE_STONE] = 3.0f * coste[EE_RESOURCE_STONE];
	n = ee_sk_wall_plan(m, 0, x0, y0, x1, y1, tramo, EE_SK_WALL_CELLS);
	if (n != 14 || tramo[2].estado != EE_SK_OBRA_OK ||
		tramo[3].estado != EE_SK_OBRA_FALTAN_RECURSOS)
		return -1;
	piedra = m->stock[0][EE_RESOURCE_STONE] = 1000.0f;
	if (ee_sk_order_wall(m, 0, &obrero, 1, x0, y0, x1, y1) != 14 ||
		fabsf(piedra - m->stock[0][EE_RESOURCE_STONE] - 14.0f * coste[EE_RESOURCE_STONE]) > 0.1f ||
		m->entities[obrero].state != EE_SK_BUILD)
		return -1;
	/* repetirla no coloca nada: ya hay muralla */
	if (ee_sk_order_wall(m, 0, &obrero, 1, x0, y0, x1, y1) != 0)
		return -1;
	(void)ee_sk_order_work(m, 0, &obrero, 1, muro_en(m, x0, y0));
	for (i = 0; i < 14; i++) {
		const ee_sk_entity *e;

		k = muro_en(m, tramo[i].x, tramo[i].y);
		if (k < 0)
			return -1;
		e = &m->entities[k];
		postes += e->pieza == EE_MURO_CONECTOR;
		rectos += e->pieza == EE_MURO_RECTO;
		diagonales += e->pieza == EE_MURO_DIAGONAL;
		/* cada pieza sigue la direccion de la linea */
		if (e->pieza != EE_MURO_CONECTOR &&
			fabsf(e->dir_x * (tramo[i + 1].y - tramo[i].y) -
			e->dir_y * (tramo[i + 1].x - tramo[i].x)) > 0.001f)
			return -1;
	}
	if (postes != 3 || rectos != 8 || diagonales != 3)
		return -1;
	/* en la esquina no cabe una puerta */
	if (ee_sk_gate_plan(m, 0, tramo[12].x, tramo[12].y, celdas) != EE_SK_OBRA_SIN_MURALLA ||
		ee_sk_gate_plan(m, 0, x0 - 3.0f, y0, celdas) != EE_SK_OBRA_SIN_MURALLA)
		return -1;
	for (paso = 0; paso < 8000 && m->entities[obrero].state == EE_SK_BUILD; paso++)
		ee_sk_update(m, 0.1f);
	for (i = 0; i < 14; i++)
		if (m->entities[muro_en(m, tramo[i].x, tramo[i].y)].under_construction)
			return -1;
	puerta = ee_sk_order_gate(m, 0, &obrero, 1, tramo[4].x, tramo[4].y);
	if (puerta < 0 || puerta != muro_en(m, tramo[4].x, tramo[4].y) ||
		m->entities[puerta].puerta != 3 || !m->entities[puerta].under_construction)
		return -1;
	for (paso = 0; paso < 2000 && m->entities[obrero].state == EE_SK_BUILD; paso++)
		ee_sk_update(m, 0.1f);
	for (i = 2; i <= 6; i++)
		if (m->entities[muro_en(m, tramo[i].x, tramo[i].y)].muro != EE_SK_PUERTA ||
			m->entities[muro_en(m, tramo[i].x, tramo[i].y)].under_construction)
			return -1;
	/* los dos postes de la puerta miran hacia dentro */
	{
		const ee_sk_entity *a = &m->entities[muro_en(m, tramo[2].x, tramo[2].y)];
		const ee_sk_entity *b = &m->entities[muro_en(m, tramo[6].x, tramo[6].y)];

		if (a->dir_x * (b->x - a->x) + a->dir_y * (b->y - a->y) < 1.0f ||
			b->dir_x * (a->x - b->x) + b->dir_y * (a->y - b->y) < 1.0f)
			return -1;
	}
	/* un enemigo tira la puerta entera y la muralla se remata con postes */
	{
		const ee_sk_entity *p = &m->entities[puerta];
		int rival = ee_sk_spawn(m, 23, 1, p->x + 0.5f, p->y + 0.5f);

		if (rival < 0)
			return -1;
		m->entities[obrero].alive = 0;
		m->entities[rival].hp = 1.0e6f;
		/* la vida real de una puerta daria para una hora de espadazos */
		for (i = 2; i <= 6; i++)
			m->entities[muro_en(m, tramo[i].x, tramo[i].y)].hp = 100.0f;
		ee_sk_order_attack(m, 1, &rival, 1, puerta);
		for (paso = 0; paso < 2000 && m->entities[puerta].alive; paso++)
			ee_sk_update(m, 0.1f);
	}
	for (i = 2; i <= 6; i++)
		if (muro_en(m, tramo[i].x, tramo[i].y) >= 0)
			return -1;
	k = muro_en(m, tramo[7].x, tramo[7].y);
	return k >= 0 && m->entities[k].pieza == EE_MURO_CONECTOR ? 0 : -1;
}

/* Manda a `quien` a (x, y) y devuelve los pasos que tarda en pararse. */
static int pasos_hasta(ee_sk_match *m, int quien, float x, float y)
{
	int paso;

	ee_sk_order_move(m, m->entities[quien].team, &quien, 1, x, y);
	for (paso = 0; paso < 3000 && m->entities[quien].state == EE_SK_MOVE; paso++)
		ee_sk_update(m, 0.1f);
	return paso;
}

static int esta_en(const ee_sk_match *m, int quien, float x, float y)
{
	return hypotf(m->entities[quien].x - x, m->entities[quien].y - y) < 0.2f;
}

/* caminos: una muralla se rodea, un recinto cerrado no deja pasar a nadie, su
 * puerta solo a los suyos y quien ataca lo de dentro se abre paso */
static int comprueba_caminos(play_game *g)
{
	ee_sk_match recinto, *m = &recinto;
	ee_sk_stats andar;
	int muros[64], n = 0, i, k, propio, rival, casa, puerta = -1, rc = -1, abierta = 0;
	const int lado = 11;
	/* esquina del recinto en el marco del juego y su centro en la rejilla */
	const float a0 = 90.5f, b0 = 90.5f;
	float cx, cy, fuera_x, fuera_y;

	if (!g->has_economy || !ee_economy_get(&g->economy, EE_SK_WALL_ID))
		return 0;
	ee_sk_init(m, &g->economy, 100.0f, 100.0f, g->skirmish.rate_scale);
	m->ia_parada = 1;
	cx = (a0 + b0 + 10.0f - 101.0f) * 0.5f;
	cy = (b0 - a0 + 100.0f) * 0.5f;
	fuera_x = cx - 12.0f;
	fuera_y = cy;
	for (i = 0; i < lado; i++)
		for (k = 0; k < lado; k++) {
			float a = a0 + (float)i, b = b0 + (float)k;

			if (i > 0 && i < lado - 1 && k > 0 && k < lado - 1)
				continue;
			/* la puerta, en medio del lado k = 0 */
			muros[n] = ee_sk_spawn(m, k == 0 && i >= 3 && i <= 7 ? EE_SK_GATE_ID :
				EE_SK_WALL_ID, 0, (a + b - 101.0f) * 0.5f, (b - a + 100.0f) * 0.5f);
			if (muros[n] < 0)
				goto fin;
			if (k == 0 && i == 5)
				puerta = muros[n];
			n++;
		}
	propio = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, fuera_x, fuera_y);
	rival = ee_sk_spawn(m, 20, 1, fuera_x, fuera_y - 30.0f);
	if (propio < 0 || rival < 0)
		goto fin;
	m->entities[rival].hp = m->entities[rival].max_hp = 1.0e6f;
	m->entities[propio].hp = m->entities[propio].max_hp = 1.0e6f;
	/* el propio entra por la puerta, que se abre y se vuelve a cerrar */
	ee_sk_order_move(m, 0, &propio, 1, cx, cy);
	for (i = 0; i < 3000 && m->entities[propio].state == EE_SK_MOVE; i++) {
		ee_sk_update(m, 0.1f);
		abierta |= m->entities[puerta].abertura >= 1.0f;
	}
	if (!esta_en(m, propio, cx, cy) || !abierta || m->entities[puerta].puerta != 3)
		goto fin;
	for (i = 0; i < 20; i++)
		ee_sk_update(m, 0.1f);
	if (m->entities[puerta].abertura > 0.0f)
		goto fin;
	/* el rival no entra: se para en la muralla */
	(void)pasos_hasta(m, rival, cx, cy);
	if (m->entities[rival].state != EE_SK_IDLE || esta_en(m, rival, cx, cy) ||
		hypotf(m->entities[rival].x - cx, m->entities[rival].y - cy) < 3.0f)
		goto fin;
	/* pero si que rodea el recinto para ir al otro lado, y tarda mas que recto */
	ee_sk_stats_of(m, 20, 0, &andar);
	(void)pasos_hasta(m, rival, cx - 12.0f, cy);
	if (!esta_en(m, rival, cx - 12.0f, cy) ||
		pasos_hasta(m, rival, cx + 12.0f, cy) <= (int)(245.0f / andar.speed) ||
		!esta_en(m, rival, cx + 12.0f, cy))
		goto fin;
	/* con un hueco en la muralla entra por ahi */
	m->entities[muros[0]].alive = 0;
	m->entities[muros[1]].alive = 0;
	ee_sk_walls_refresh(m);
	(void)pasos_hasta(m, rival, cx, cy);
	if (!esta_en(m, rival, cx, cy))
		goto fin;
	(void)pasos_hasta(m, rival, cx + 12.0f, cy);
	m->entities[muros[0]].alive = m->entities[muros[1]].alive = 1;
	ee_sk_walls_refresh(m);
	/* al atacar una casa de dentro tira la muralla que le corta y sigue con ella */
	casa = ee_sk_spawn(m, EE_SK_HOUSE_ID, 0, cx, cy);
	if (casa < 0)
		goto fin;
	m->entities[propio].alive = 0;
	m->entities[casa].hp = 50.0f;
	for (i = 0; i < n; i++)
		m->entities[muros[i]].hp = 50.0f;
	ee_sk_order_attack(m, 1, &rival, 1, casa);
	for (i = 0; i < 3000 && m->entities[casa].alive; i++)
		ee_sk_update(m, 0.1f);
	for (i = k = 0; i < n; i++)
		k += !m->entities[muros[i]].alive;
	rc = !m->entities[casa].alive && k >= 1 && k <= 5 ? 0 : -1;
fin:
	ee_sk_free(m);
	return rc;
}

/* Celda (i, k) del marco del juego en la rejilla de un mapa de 100 x 100. */
static int pon_en_marco(ee_sk_match *m, uint32_t tipo, int team, float a, float b)
{
	float x = (a + b - 101.0f) * 0.5f, y = (b - a + 100.0f) * 0.5f;
	int quien = tipo == EE_SK_WALL_ID || tipo == EE_SK_GATE_ID || tipo == EE_SK_HOUSE_ID ?
		ee_sk_spawn(m, tipo, team, x, y) : ee_sk_spawn_object(m, tipo, team, x, y, 0);

	if (quien >= 0)
		m->entities[quien].hp = m->entities[quien].max_hp = 1.0e6f;
	return quien;
}

/* Vida que pierde `quien` en dos segundos. */
static float pierde(ee_sk_match *m, int quien)
{
	float antes = m->entities[quien].hp;
	int i;

	for (i = 0; i < 20; i++)
		ee_sk_update(m, 0.1f);
	return antes - m->entities[quien].hp;
}

/* Entre cuatro, dos contra dos, tira el 1 contra el 0: le paran las murallas del 0 y las
 * del 2, su aliado, y no las suyas ni las del 3, que va con el. */
static int comprueba_tiros_aliados(play_game *g)
{
	static const int bando[4] = { 1, 2, 1, 2 };
	int dueno, i, rc = 0;

	for (dueno = 0; dueno < 4 && !rc; dueno++) {
		ee_sk_match campo, *m = &campo;
		int casa, arquero, para;

		ee_sk_init(m, &g->economy, 100.0f, 100.0f, g->skirmish.rate_scale);
		if (ee_sk_set_players(m, 4, bando, 0) != 0)
			rc = -1;
		m->ia_parada = 1;
		for (i = 0; i < 21 && !rc; i++)
			if (pon_en_marco(m, EE_SK_WALL_ID, dueno, 90.5f + (float)i, 100.5f) < 0)
				rc = -1;
		casa = pon_en_marco(m, EE_SK_HOUSE_ID, 0, 100.5f, 102.5f);
		arquero = pon_en_marco(m, 29, 1, 100.5f, 99.5f); /* un mosquetero: tira recto */
		if (rc || casa < 0 || arquero < 0) {
			ee_sk_free(m);
			return -1;
		}
		ee_sk_walls_refresh(m);
		para = !(pierde(m, casa) > 0.0f);
		if (para != (dueno % 2 == 0) || (ee_sk_wall_between(m, arquero, casa) >= 0) != para)
			rc = -1;
		ee_sk_free(m);
	}
	return rc;
}

/* Un arquero, que llega a 5, tira por encima de la muralla enemiga hasta 4 y no la toca; en
 * reposo no se mueve por quien queda entre 4 y 5, y con la orden se acerca. La suya no resta. */
static int comprueba_arqueros(play_game *g)
{
	static const struct { int dueno; float d; int orden, llega; } caso[] = {
		{ 0, 3.8f, 0, 1 }, { 0, 4.5f, 0, 0 }, { 0, 4.5f, 1, 1 }, { 1, 4.5f, 0, 1 }, { -1, 4.5f, 0, 1 }
	};
	size_t k;

	for (k = 0; k < sizeof caso / sizeof caso[0]; k++) {
		ee_sk_match campo, *m = &campo;
		int muro[21], blanco, arquero, i, bien = 1;
		float x, y;

		ee_sk_init(m, &g->economy, 100.0f, 100.0f, g->skirmish.rate_scale);
		m->ia_parada = 1;
		for (i = 0; i < 21 && caso[k].dueno >= 0; i++)
			bien &= (muro[i] = pon_en_marco(m, EE_SK_WALL_ID, caso[k].dueno, 90.5f + (float)i,
				100.5f)) >= 0;
		blanco = pon_en_marco(m, EE_SK_CITIZEN_ID, 0, 100.5f, 102.5f);
		arquero = pon_en_marco(m, 15, 1, 100.5f, 102.5f - caso[k].d);
		if (!bien || blanco < 0 || arquero < 0) {
			ee_sk_free(m);
			return -1;
		}
		ee_sk_walls_refresh(m);
		x = m->entities[arquero].x;
		y = m->entities[arquero].y;
		if (caso[k].orden)
			ee_sk_order_attack(m, 1, &arquero, 1, blanco);
		bien = (pierde(m, blanco) > 0.0f) == caso[k].llega &&
			(m->entities[arquero].x != x || m->entities[arquero].y != y) == caso[k].orden;
		for (i = 0; i < 21 && caso[k].dueno >= 0; i++)
			bien &= !(m->entities[muro[i]].hp < 1.0e6f);
		ee_sk_free(m);
		if (!bien) {
			fprintf(stderr, "  tiros: caso %d de los arqueros\n", (int)k);
			return -1;
		}
	}
	return 0;
}

/* Un trabuco contra la casa de un recinto cerrado: desde donde le llega el tiro se lo para la
 * muralla y no hay por donde rodearla, asi que abre brecha y acaba con la casa. */
static int comprueba_asedio_cerrado(play_game *g)
{
	static const float lejos[] = { 3.0f, 14.0f }; /* ya a tiro, y desde fuera de su alcance */
	size_t k;

	for (k = 0; k < sizeof lejos / sizeof lejos[0]; k++) {
		ee_sk_match campo, *m = &campo;
		int muro[40], n = 0, a, b, casa, trabuco, caidos = 0, bien = 1;

		ee_sk_init(m, &g->economy, 100.0f, 100.0f, g->skirmish.rate_scale);
		m->ia_parada = 1;
		for (a = 0; a < 11; a++)
			for (b = 0; b < 11; b++)
				if (a == 0 || a == 10 || b == 0 || b == 10) {
					bien &= (muro[n] = pon_en_marco(m, EE_SK_WALL_ID, 0, 90.5f + (float)a,
						90.5f + (float)b)) >= 0;
					if (muro[n] >= 0)
						m->entities[muro[n]].hp = 50.0f;
					n++;
				}
		casa = pon_en_marco(m, EE_SK_HOUSE_ID, 0, 95.5f, 95.5f);
		trabuco = pon_en_marco(m, 105, 1, 95.5f, 90.5f - lejos[k]);
		if (!bien || casa < 0 || trabuco < 0) {
			ee_sk_free(m);
			return -1;
		}
		m->entities[casa].hp = 50.0f;
		ee_sk_walls_refresh(m);
		ee_sk_order_attack(m, 1, &trabuco, 1, casa);
		for (a = 0; a < 1500 && m->entities[casa].alive; a++)
			ee_sk_update(m, 0.1f);
		for (a = 0; a < n; a++)
			caidos += !m->entities[muro[a]].alive;
		bien = !m->entities[casa].alive && caidos >= 1 && caidos <= 8;
		if (!bien)
			fprintf(stderr, "  tiros: el trabuco %d contra el recinto: casa %s, %d tramos caidos\n",
				(int)k, m->entities[casa].alive ? "en pie" : "caida", caidos);
		ee_sk_free(m);
		if (!bien)
			return -1;
	}
	return 0;
}

/* tiros y puertas: una muralla enemiga se lleva el tiro recto, por encima de ella pasa el
 * de la catapulta y la propia no estorba; con orden de atacar se rodea; una puerta
 * bloqueada no se abre a nadie y para los tiros, y M la bloquea y la desbloquea */
static int comprueba_tiros(play_game *g)
{
	ee_sk_match campo, *m = &campo;
	int muro[21], puerta[5], casa, arquero, catapulta, propio, i, medio = 10, rc = -1;
	const float a0 = 90.5f, b0 = 100.5f;
	float dano_casa, suma = 0.0f, x, y;

	if (!g->has_economy || !ee_economy_get(&g->economy, EE_SK_WALL_ID))
		return 0;
	if (comprueba_tiros_aliados(g) != 0 || comprueba_arqueros(g) != 0 ||
		comprueba_asedio_cerrado(g) != 0)
		return -1;
	ee_sk_init(m, &g->economy, 100.0f, 100.0f, g->skirmish.rate_scale);
	m->ia_parada = 1;
	for (i = 0; i < 21; i++)
		if ((muro[i] = pon_en_marco(m, EE_SK_WALL_ID, 0, a0 + (float)i, b0)) < 0)
			goto fin;
	casa = pon_en_marco(m, EE_SK_HOUSE_ID, 0, a0 + 10.0f, b0 + 2.0f);
	arquero = pon_en_marco(m, 29, 1, a0 + 10.0f, b0 - 1.0f); /* un mosquetero: tira recto */
	if (casa < 0 || arquero < 0)
		goto fin;
	ee_sk_walls_refresh(m);
	/* en reposo tira contra lo que tiene a tiro, y se lo lleva la muralla */
	if (pierde(m, casa) > 0.0f || m->entities[arquero].state != EE_SK_IDLE)
		goto fin;
	for (i = 0; i < 21; i++)
		suma += 1.0e6f - m->entities[muro[i]].hp;
	if (!(suma > 0.0f))
		goto fin;
	/* con orden de atacar la casa da la vuelta y no toca la muralla */
	ee_sk_order_attack(m, 1, &arquero, 1, casa);
	for (i = 0; i < 900 && m->entities[casa].hp >= 1.0e6f; i++)
		ee_sk_update(m, 0.1f);
	for (i = 0; i < 21; i++)
		suma -= 1.0e6f - m->entities[muro[i]].hp;
	if (m->entities[casa].hp >= 1.0e6f || fabsf(suma) > 0.5f)
		goto fin;
	/* desde detras de su muralla el dueno tira sin estorbo */
	propio = pon_en_marco(m, 15, 0, a0 + 10.0f, b0 + 1.0f);
	if (propio < 0)
		goto fin;
	m->entities[arquero].x = m->entities[muro[medio]].x + 0.7f;
	m->entities[arquero].y = m->entities[muro[medio]].y;
	(void)ee_sk_order_move(m, 1, &arquero, 1, m->entities[muro[medio]].x - 1.4f,
		m->entities[muro[medio]].y + 1.4f);
	m->entities[arquero].x = m->entities[muro[medio]].x - 0.7f;
	m->entities[arquero].y = m->entities[muro[medio]].y - 0.7f;
	m->entities[arquero].state = EE_SK_IDLE;
	if (!(pierde(m, arquero) > 0.0f))
		goto fin;
	/* la catapulta tira por encima */
	m->entities[arquero].alive = m->entities[propio].alive = 0;
	catapulta = pon_en_marco(m, 104, 1, a0 + 10.0f, b0 - 3.0f);
	if (catapulta < 0)
		goto fin;
	dano_casa = pierde(m, casa);
	if (!(dano_casa > 0.0f))
		goto fin;
	m->entities[catapulta].alive = 0;
	/* cinco tramos pasan a ser puerta: se abre a los suyos y, bloqueada, no */
	for (i = 0; i < 5; i++) {
		m->entities[muro[medio - 2 + i]].alive = 0;
		if ((puerta[i] = pon_en_marco(m, EE_SK_GATE_ID, 0, a0 + 8.0f + (float)i, b0)) < 0)
			goto fin;
	}
	/* sin los extremos la muralla se rodearia: se mide si cruza por el hueco */
	ee_sk_walls_refresh(m);
	propio = pon_en_marco(m, EE_SK_CITIZEN_ID, 0, a0 + 10.0f, b0 - 2.0f);
	if (propio < 0)
		goto fin;
	x = m->entities[puerta[2]].x + 0.5f;
	y = m->entities[puerta[2]].y + 0.5f;
	if (ee_sk_lock_gate(m, 1, puerta[2], 1) == 0 || ee_sk_lock_gate(m, 0, muro[0], 1) == 0 ||
		ee_sk_lock_gate(m, 0, puerta[2], 1) != 0 || !m->entities[puerta[0]].bloqueada)
		goto fin;
	i = pasos_hasta(m, propio, x, y);
	if (m->entities[puerta[2]].abertura > 0.0f || !esta_en(m, propio, x, y))
		goto fin;
	m->entities[propio].x = m->entities[puerta[2]].x - 1.0f;
	m->entities[propio].y = m->entities[puerta[2]].y - 1.0f;
	if (ee_sk_lock_gate(m, 0, puerta[2], 0) != 0 || pasos_hasta(m, propio, x, y) * 2 > i ||
		!(m->entities[puerta[2]].abertura > 0.0f))
		goto fin;
	/* la tecla, con la puerta seleccionada en la partida de verdad */
	ee_sk_free(m);
	m = &g->skirmish;
	x = m->entities[m->capital[0]].x + 4.0f;
	y = m->entities[m->capital[0]].y;
	for (i = 0; i < (int)m->n_entities; i++)
		m->entities[i].selected = 0;
	for (i = 0; i < 5; i++)
		if ((puerta[i] = ee_sk_spawn(m, EE_SK_GATE_ID, 0, x + 0.5f * (float)i,
			y + 0.5f * (float)i)) < 0)
			return -1;
	ee_sk_walls_refresh(m);
	m->entities[puerta[2]].selected = 1;
	pulsa_tecla(g, 'm');
	if (!m->entities[puerta[2]].bloqueada || g->modo_construccion)
		return -1;
	pulsa_tecla(g, 'm');
	return m->entities[puerta[2]].bloqueada ? -1 : 0;
fin:
	ee_sk_free(m);
	return rc;
}

/* Terreno de prueba: agua por debajo de y = 20, cuesta entre x = 60 y x = 70 y
 * llano lo demas. */
static float relieve_de_prueba(const void *datos, float x, float y)
{
	(void)datos;
	if (y < 20.0f)
		return -1.0f;
	return x < 60.0f ? 1.0f : x < 70.0f ? 1.0f + 0.2f * (x - 60.0f) : 3.0f;
}

/* aeropuerto: la pista cuenta como edificio, busca hacia donde cabe y pide
 * terreno llano y seco */
static int comprueba_pista(play_game *g)
{
	ee_sk_match vacia, *m = &vacia;
	float x = 40.0f, y = 40.0f, dx, dy, px, py;
	int k, i, obrero, estorbo, rc = -1;

	if (!g->has_economy)
		return 0;
	ee_sk_init(m, &g->economy, 100.0f, 100.0f, g->skirmish.rate_scale);
	m->ia_parada = 1;
	m->relieve = relieve_de_prueba;
	m->epoch[0] = 9;
	for (i = EE_RESOURCE_FOOD; i <= EE_RESOURCE_IRON; i++)
		m->stock[0][i] = 10000.0f;
	ee_sk_snap_site(m, EE_SK_AIRPORT_ID, &x, &y);
	ee_sk_site_dir(m, EE_SK_AIRPORT_ID, x, y, &dx, &dy);
	if (ee_sk_build_state(m, 0, EE_SK_AIRPORT_ID, x, y, NULL) != EE_SK_OBRA_OK ||
		dx != EE_SK_FRENTE || dy != EE_SK_FRENTE)
		goto fin;
	/* un arbol en la pista, a cuatro celdas del hangar: gira; con uno en cada
	 * direccion ya no cabe */
	for (i = 0; i < 4; i++) {
		if (ee_sk_build_state(m, 0, EE_SK_AIRPORT_ID, x, y, NULL) != EE_SK_OBRA_OK)
			goto fin;
		ee_sk_site_dir(m, EE_SK_AIRPORT_ID, x, y, &dx, &dy);
		if (ee_sk_add_source(m, 337, EE_RESOURCE_WOOD, x + 4.0f * dx, y + 4.0f * dy,
			100.0f) != i)
			goto fin;
	}
	if (ee_sk_build_state(m, 0, EE_SK_AIRPORT_ID, x, y, &estorbo) !=
		EE_SK_OBRA_SOBRE_RECURSO || estorbo != 0)
		goto fin;
	/* talado el segundo, la obra sale hacia alli y nadie construye en la pista */
	m->sources[1].remaining = 0.0f;
	obrero = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, x - 3.0f, y);
	k = ee_sk_order_build(m, 0, &obrero, 1, EE_SK_AIRPORT_ID, x, y);
	if (k < 0)
		goto fin;
	dx = m->entities[k].dir_x;
	dy = m->entities[k].dir_y;
	px = x + 4.0f * dx;
	py = y + 4.0f * dy;
	ee_sk_snap_site(m, EE_SK_HOUSE_ID, &px, &py);
	if (hypotf(m->sources[1].x - x - 4.0f * dx, m->sources[1].y - y - 4.0f * dy) > 0.01f ||
		ee_sk_build_state(m, 0, EE_SK_HOUSE_ID, px, py, &estorbo) !=
		EE_SK_OBRA_SOBRE_EDIFICIO || estorbo != k)
		goto fin;
	for (i = 0; i < 3000 && m->entities[k].under_construction; i++)
		ee_sk_update(m, 0.1f);
	if (m->entities[k].under_construction)
		goto fin;
	/* agua y cuesta */
	px = 40.0f;
	py = 10.0f;
	ee_sk_snap_site(m, EE_SK_AIRPORT_ID, &px, &py);
	if (ee_sk_build_state(m, 0, EE_SK_AIRPORT_ID, px, py, NULL) != EE_SK_OBRA_SOBRE_AGUA ||
		ee_sk_build_state(m, 0, 34, px, py, NULL) != EE_SK_OBRA_SOBRE_AGUA)
		goto fin;
	px = 65.0f;
	py = 60.0f;
	ee_sk_snap_site(m, EE_SK_AIRPORT_ID, &px, &py);
	if (ee_sk_build_state(m, 0, EE_SK_AIRPORT_ID, px, py, NULL) != EE_SK_OBRA_EN_CUESTA ||
		ee_sk_build_state(m, 0, 34, px, py, NULL) != EE_SK_OBRA_OK)
		goto fin;
	rc = 0;
fin:
	ee_sk_free(m);
	return rc;
}

/* aeronaves: un avion despega, no se para en el aire, cada clase ataca solo a lo
 * suyo, vuelve al aeropuerto sin combustible, reposta y se repara; caben 15 y sin
 * base se estrella. Un helicoptero se queda quieto. En una partida vacia, para
 * que nada del mapa se meta por medio. */
static int comprueba_aereas(play_game *g)
{
	ee_sk_match vacia, *m = &vacia;
	const ee_economy_object *caza = ee_economy_get(&g->economy, 72);
	const ee_economy_object *gotha = ee_economy_get(&g->economy, 379);
	float cx = 60.0f, cy = 60.0f, x, y, minimo = 1.0e9f;
	int aeropuerto, avion, heli, blanco, lancero, antiaereo, paso, i, rc = -1;
	ee_sk_stats vuelo;

	if (!caza || !gotha || !g->economy.multipliers)
		return 0;
	if (caza->air != EE_AIR_PLANE || !(caza->flight_time > 0.0f))
		return -1;
	ee_sk_init(m, &g->economy, 120.0f, 120.0f, g->skirmish.rate_scale);
	m->ia_parada = 1;
	ee_sk_stats_of(m, caza->id, 0, &vuelo);
	aeropuerto = ee_sk_spawn(m, EE_SK_AIRPORT_ID, 0, cx, cy);
	avion = ee_sk_spawn(m, 72, 0, cx + 2.0f, cy);
	heli = ee_sk_spawn(m, 305, 0, cx - 3.0f, cy);
	/* con enemigos por ahi la partida no acaba */
	lancero = ee_sk_spawn(m, 24, 1, 2.0f, 2.0f);
	blanco = ee_sk_spawn(m, 64, 1, cx - 12.0f, cy + 3.0f);
	antiaereo = ee_sk_spawn(m, EE_SK_AA_ID, 1, 118.0f, 2.0f);
	if (aeropuerto < 0 || avion < 0 || heli < 0 || lancero < 0 || blanco < 0 ||
		antiaereo < 0 || m->entities[avion].hp != caza->hit_points ||
		m->entities[heli].aire != EE_AIR_HOVER)
		goto fin;
	/* posado y sin ordenes no se mueve, y el aeropuerto de al lado es el suyo */
	x = m->entities[avion].x;
	ee_sk_update(m, 0.1f);
	if (m->entities[avion].x != x || m->entities[avion].altura > 0.0f ||
		m->entities[avion].base != aeropuerto)
		goto fin;
	x = cx - 9.0f;
	y = cy - 4.0f;
	ee_sk_order_move(m, 0, &avion, 1, x, y);
	for (paso = 0; paso < 200; paso++) {
		float ax = m->entities[avion].x, ay = m->entities[avion].y, d;

		ee_sk_update(m, 0.1f);
		d = hypotf(m->entities[avion].x - x, m->entities[avion].y - y);
		if (d < minimo)
			minimo = d;
		/* nunca se queda parado en el aire */
		if (m->entities[avion].x == ax && m->entities[avion].y == ay)
			goto fin;
	}
	/* llega y da vueltas a su alrededor */
	if (minimo > 5.0f || hypotf(m->entities[avion].x - x, m->entities[avion].y - y) > 5.0f ||
		fabsf(m->entities[avion].altura - caza->altitude) > 0.01f)
		goto fin;
	/* el helicoptero ha subido y sigue en su sitio */
	if (fabsf(m->entities[heli].x - cx + 3.0f) > 0.001f || m->entities[heli].altura < 1.9f)
		goto fin;
	/* quien puede con quien: el caza solo con lo que vuela, el antiaereo tambien y
	 * un lancero, con nada de eso */
	if (ee_sk_can_hit(m, &m->entities[lancero], &m->entities[avion]) ||
		!ee_sk_can_hit(m, &m->entities[antiaereo], &m->entities[avion]) ||
		ee_sk_can_hit(m, &m->entities[antiaereo], &m->entities[lancero]) ||
		ee_sk_can_hit(m, &m->entities[avion], &m->entities[blanco]) ||
		!ee_sk_can_hit(m, &m->entities[avion], &m->entities[heli]))
		goto fin;
	/* se le acaba el combustible: vuelve, no obedece por el camino, y en tierra
	 * reposta y se repara */
	m->entities[avion].hp *= 0.5f;
	for (paso = 0; paso < 400 && m->entities[avion].combustible > 0.0f; paso++)
		ee_sk_update(m, 0.1f);
	ee_sk_order_move(m, 0, &avion, 1, x, y);
	if (m->entities[avion].state != EE_SK_LAND)
		goto fin;
	for (paso = 0; paso < 600 && m->entities[avion].altura > 0.0f; paso++)
		ee_sk_update(m, 0.1f);
	for (paso = 0; paso < 300; paso++)
		ee_sk_update(m, 0.1f);
	if (m->entities[avion].altura > 0.0f || m->entities[avion].state != EE_SK_IDLE ||
		hypotf(m->entities[avion].x - cx, m->entities[avion].y - cy) > 3.5f ||
		m->entities[avion].hp != m->entities[avion].max_hp ||
		m->entities[avion].combustible != vuelo.tiempo_vuelo)
		goto fin;
	/* un bombardero tira un edificio y vuelve; el dano lleva el multiplicador */
	i = ee_sk_spawn(m, 379, 0, cx + 2.0f, cy + 2.0f);
	if (i < 0 || !(ee_economy_multiplier(&g->economy, gotha,
		ee_economy_get(&g->economy, 64)) > 1.5f))
		goto fin;
	ee_sk_update(m, 0.1f);
	ee_sk_order_attack(m, 0, &i, 1, blanco);
	for (paso = 0; paso < 3000 && m->entities[blanco].alive; paso++)
		ee_sk_update(m, 0.1f);
	if (m->entities[blanco].alive)
		goto fin;
	for (paso = 0; paso < 900 && m->entities[i].altura > 0.0f; paso++)
		ee_sk_update(m, 0.1f);
	if (m->entities[i].altura > 0.0f || !m->entities[i].alive)
		goto fin;
	/* caben 15: ya hay dos y se ponen trece mas */
	for (paso = 0; paso < EE_SK_HANGAR - 2; paso++) {
		if (!ee_sk_hangar_ok(m, 0, 72) || ee_sk_spawn(m, 72, 0, cx + 2.0f, cy) < 0)
			goto fin;
		ee_sk_update(m, 0.1f);
	}
	if (ee_sk_hangar_ok(m, 0, 72) || !ee_sk_hangar_ok(m, 0, 20))
		goto fin;
	/* sin aeropuerto, los de dentro caen con el y el que vuela se estrella */
	ee_sk_order_move(m, 0, &avion, 1, x, y);
	for (paso = 0; paso < 50; paso++)
		ee_sk_update(m, 0.1f);
	m->entities[aeropuerto].hp = 1.0f;
	paso = ee_sk_spawn(m, 379, 1, cx + 4.0f, cy);
	if (paso < 0)
		goto fin;
	m->entities[paso].altura = m->entities[paso].altura_vuelo;
	ee_sk_order_attack(m, 1, &paso, 1, aeropuerto);
	for (paso = 0; paso < 200 && m->entities[aeropuerto].alive; paso++)
		ee_sk_update(m, 0.1f);
	if (m->entities[aeropuerto].alive || m->entities[i].alive || !m->entities[avion].alive)
		goto fin;
	for (paso = 0; paso < 400 && m->entities[avion].alive; paso++)
		ee_sk_update(m, 0.1f);
	rc = m->entities[avion].alive ? -1 : 0;
fin:
	ee_sk_free(m);
	return rc;
}

/* Comprobacion sin ventana de las reglas de la escaramuza: cada una en su
 * propia partida, para que el fallo de una no arrastre a las demas. */
/* Empieza la partida aislada de nuevo en otra epoca, sin obstaculos en el mapa y con
 * reservas de sobra. */
static void empieza_en(play_game *g, unsigned epoca)
{
	ee_sk_match *m = &g->skirmish;
	size_t i;
	int r, team;

	m->relieve = NULL;
	for (i = 0; i < m->n_sources; i++)
		m->sources[i].remaining = 0.0f;
	m->epoch[0] = m->epoch[1] = epoca;
	ee_sk_reset(m);
	for (team = 0; team < EE_SK_TEAMS; team++)
		for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++)
			m->stock[team][r] = 20000.0f;
}

static int primer_ciudadano(const ee_sk_match *m, int team)
{
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].team == team &&
			m->entities[i].type_id == EE_SK_CITIZEN_ID)
			return (int)i;
	return -1;
}

/* Levanta un edificio del equipo 0 con las reglas de siempre, salvo que el obrero ya esta al
 * lado y la obra casi hecha. Devuelve cual es, o -1. */
static int levanta(play_game *g, uint32_t edificio)
{
	ee_sk_match *m = &g->skirmish;
	int obrero = primer_ciudadano(m, 0), sitio, paso;
	float x, y;

	if (obrero < 0)
		return -1;
	x = m->entities[m->capital[0]].x;
	y = m->entities[m->capital[0]].y;
	if (ee_sk_find_site(m, edificio, 0, 80, &x, &y) != 0 ||
		(sitio = ee_sk_order_build(m, 0, &obrero, 1, edificio, x, y)) < 0)
		return -1;
	m->entities[obrero].x = m->entities[obrero].goal_x;
	m->entities[obrero].y = m->entities[obrero].goal_y;
	m->entities[sitio].build_left = 0.5f;
	for (paso = 0; paso < 50 && m->entities[sitio].under_construction; paso++)
		ee_sk_update(m, 0.1f);
	return m->entities[sitio].under_construction ? -1 : sitio;
}

/* granjas: encajan en los ocho huecos del granero, no cortan el paso, quien las levanta se
 * queda a trabajarlas, cabe uno, son solo de su equipo y dan la comida a su ritmo; al caer
 * una, su fuente queda para la siguiente. El granero se puebla y sigue siendo deposito.
 * Partida propia, en un mapa vacio. */
static int comprueba_granjas(play_game *g)
{
	enum { GRANJAS = EE_GRANJAS_POR_GRANERO };
	ee_sk_match partida, *m = &partida;
	int granero, granja[GRANJAS], c[GRANJAS + 1], ocho[8], enemigo, andarin, i, j, rc = -1;
	float gx = 60.0f, gy = 50.0f, x, y, antes, ritmo, cerca = 100.0f;
	const ee_economy_object *ciudadano;
	size_t fuentes;
	int paso;

	if (!g->skirmish.economy || !g->skirmish.techtree)
		return 0;
	ee_sk_init(m, &g->economy, 100.0f, 100.0f, 1000.0f);
	ee_sk_set_techtree(m, &g->techtree);
	m->ia_parada = 1;
	if ((m->capital[0] = ee_sk_spawn(m, EE_SK_CAPITAL_ID, 0, 30.0f, 50.0f)) < 0 ||
		(m->capital[1] = ee_sk_spawn(m, EE_SK_CAPITAL_ID, 1, 95.0f, 90.0f)) < 0)
		goto fin;
	ee_sk_snap_site(m, EE_SK_GRANARY_ID, &gx, &gy);
	granero = ee_sk_spawn(m, EE_SK_GRANARY_ID, 0, gx, gy);
	enemigo = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 1, gx + 4.0f, gy);
	for (i = 0; i <= GRANJAS; i++)
		c[i] = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, gx - 3.0f, gy + 0.5f * (float)i);
	m->epoch[0] = m->epoch[1] = 1;
	ee_sk_reset(m);
	m->source_mask = ~0u;
	for (i = 0; i < 7; i++)
		m->stock[0][i] = 5000.0f;
	x = gx;
	y = gy;
	/* hasta Cobre no hay granjas */
	if (granero < 0 || !ee_sk_farm_site(m, 0, &x, &y) ||
		ee_sk_order_build(m, 0, c, 1, EE_SK_FARM_ID, x, y) >= 0)
		goto fin;
	m->epoch[0] = m->epoch[1] = 2;
	/* con el raton siempre encima del granero, cada una va a un hueco distinto */
	for (i = 0; i < GRANJAS; i++) {
		x = gx;
		y = gy;
		if (!ee_sk_farm_site(m, 0, &x, &y) || (granja[i] = ee_sk_order_build(m, 0, &c[i], 1,
			EE_SK_FARM_ID, x, y)) < 0)
			goto fin;
	}
	x = gx;
	y = gy;
	if (ee_sk_farm_site(m, 0, &x, &y) || x != gx)
		goto fin;
	x = 20.0f; /* lejos del granero no encaja en ningun sitio */
	if (ee_sk_farm_site(m, 0, &x, &y))
		goto fin;
	for (paso = 0; paso < 600; paso++)
		ee_sk_update(m, 0.1f);
	for (i = 0; i < GRANJAS; i++) {
		const ee_sk_entity *e = &m->entities[granja[i]];

		if (e->under_construction || e->source < 0 || m->sources[e->source].dueno != 0 ||
			ee_sk_source_workers(m, e->source) != 1 || m->entities[c[i]].state != EE_SK_GATHER)
			goto fin;
		for (j = 0; j < i; j++)
			if (e->source == m->entities[granja[j]].source)
				goto fin;
	}
	/* el noveno no cabe en ninguna, y el rival no entra en las ajenas */
	ee_sk_order_gather(m, 0, &c[GRANJAS], 1, m->entities[granja[0]].source);
	ee_sk_order_gather(m, 1, &enemigo, 1, m->entities[granja[0]].source);
	if (m->entities[c[GRANJAS]].state != EE_SK_IDLE || m->entities[enemigo].state != EE_SK_IDLE)
		goto fin;
	/* las ocho juntas: lo que dicen los datos, menos el paseo hasta el granero */
	ciudadano = ee_economy_get(m->economy, EE_SK_CITIZEN_ID);
	ritmo = ee_economy_gather_rate(ciudadano, ee_economy_get(m->economy, EE_SK_FARM_ID));
	antes = m->stock[0][EE_RESOURCE_FOOD];
	for (paso = 0; paso < 6000; paso++)
		ee_sk_update(m, 0.1f);
	antes = (m->stock[0][EE_RESOURCE_FOOD] - antes) / (600.0f * (float)GRANJAS * ritmo);
	if (antes < 0.85f || antes > 1.01f)
		goto fin;
	/* no cortan el paso: se cruza por encima en linea recta */
	x = m->entities[granja[0]].x;
	y = m->entities[granja[0]].y;
	andarin = ee_sk_spawn(m, 20, 0, x - 4.0f, y - 4.0f); /* a lo largo del lado del granero */
	ee_sk_order_move(m, 0, &andarin, 1, x + 4.0f, y + 4.0f);
	for (paso = 0; paso < 300 && m->entities[andarin].state == EE_SK_MOVE; paso++) {
		ee_sk_update(m, 0.1f);
		cerca = fminf(cerca, hypotf(m->entities[andarin].x - x, m->entities[andarin].y - y));
	}
	if (cerca > 0.4f || fabsf(m->entities[andarin].y - y - 4.0f) > 0.5f)
		goto fin;
	/* cae una: su ciudadano se para, y la siguiente usa la misma fuente */
	fuentes = m->n_sources;
	i = m->entities[granja[0]].source;
	m->entities[granja[0]].hp = 0.0f;
	m->entities[granja[0]].alive = 0;
	m->estorbos_cambio = 1;
	for (paso = 0; paso < 300; paso++)
		ee_sk_update(m, 0.1f);
	if (m->sources[i].remaining > 0.0f || m->entities[c[0]].state != EE_SK_IDLE)
		goto fin;
	x = gx;
	y = gy;
	if (!ee_sk_farm_site(m, 0, &x, &y) ||
		(granja[0] = ee_sk_order_build(m, 0, c, 1, EE_SK_FARM_ID, x, y)) < 0)
		goto fin;
	for (paso = 0; paso < 600; paso++)
		ee_sk_update(m, 0.1f);
	if (m->n_sources != fuentes || m->entities[granja[0]].source != i ||
		m->entities[c[0]].state != EE_SK_GATHER || m->edificios_nuevos[0])
		goto fin;
	/* lleno de gente, el granero cambia, rinde mas y se puede reparar */
	for (i = 0; i < 8; i++)
		ocho[i] = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, gx - 4.0f, gy);
	if (ee_sk_order_populate(m, 0, ocho, 8, granero) != 8)
		goto fin;
	for (paso = 0; paso < 200; paso++)
		ee_sk_update(m, 0.1f);
	if (m->entities[granero].type_id != EE_GRANERO_MEJORADO_ID ||
		fabsf(ee_sk_deposit_bonus(m, granero) - 0.24f) > 0.001f)
		goto fin;
	ritmo = antes;
	antes = m->stock[0][EE_RESOURCE_FOOD];
	for (paso = 0; paso < 6000; paso++)
		ee_sk_update(m, 0.1f);
	antes = (m->stock[0][EE_RESOURCE_FOOD] - antes) / (600.0f * (float)GRANJAS *
		ee_economy_gather_rate(ciudadano, ee_economy_get(m->economy, EE_SK_FARM_ID)));
	if (fabsf(antes / ritmo - 1.24f) > 0.08f) /* llega a cargas de quince */
		goto fin;
	m->entities[granero].hp *= 0.5f;
	rc = ee_sk_order_repair(m, 0, &c[GRANJAS], 1, granero) == 1 ? 0 : -1;
fin:
	ee_sk_free(m);
	return rc;
}

/* Las reservas son las de `antes` menos `parte` veces lo que cuesta la fila de la epoca. */
static int epoca_cobrada(const ee_sk_match *m, const float *antes, unsigned epoca, float parte)
{
	const ee_tech_node *fila = m->techtree ? ee_techtree_epoch_node(m->techtree, epoca) : NULL;
	int r;

	for (r = EE_RESOURCE_FOOD; fila && r <= EE_RESOURCE_IRON; r++)
		if (fabsf(antes[r] - parte * (float)fila->cost[r] - m->stock[0][r]) > 1.0f)
			return 0;
	return 1;
}

/* epoca: pide un centro de ciudad, dos edificios nuevos que no sean casas y el coste, con la
 * rebaja de los dos primeros avances; tarda, se puede cancelar sin perder nada y se anula si
 * cae el edificio. */
static int comprueba_epoca(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	float antes[7];
	unsigned k;
	int casa, otra, centro, rival, paso;
	size_t i;

	empieza_en(g, 0);
	m->source_mask = ~0u; /* sin la racion de la capital */
	centro = m->capital[0];
	if (m->techtree && (fabsf(m->variante.avance[0] - 0.5f) > 0.001f ||
		fabsf(m->variante.avance[1] - 0.8f) > 0.001f))
		return -1;
	/* tres epocas seguidas: cada una pide otros dos edificios */
	for (k = 0; k < 3; k++) {
		float parte = k < 2 ? m->variante.avance[k] : 1.0f;

		if (ee_sk_epoch_state(m, 0) != EE_EPOCA_FALTAN_EDIFICIOS ||
			ee_sk_advance_epoch(m, 0) == 0 || (casa = levanta(g, EE_SK_HOUSE_ID)) < 0 ||
			m->edificios_nuevos[0] != 0 || (otra = levanta(g, EE_SK_BARRACKS_ID)) < 0 ||
			ee_sk_epoch_state(m, 0) != EE_EPOCA_FALTAN_EDIFICIOS ||
			levanta(g, EE_SK_BARRACKS_ID) < 0)
			return -1;
		m->entities[otra].alive = 0; /* ya ha contado */
		memset(antes, 0, sizeof antes);
		memcpy(m->stock[0], antes, sizeof antes);
		if (ee_sk_epoch_state(m, 0) != EE_EPOCA_FALTAN_RECURSOS || ee_sk_advance_epoch(m, 0) == 0)
			return -1;
		for (i = EE_RESOURCE_FOOD; i <= EE_RESOURCE_IRON; i++)
			antes[i] = m->stock[0][i] = 20000.0f;
		/* cancelar devuelve justo lo cobrado, aunque ya lleve un rato */
		if (ee_sk_cancel_epoch(m, 0, NULL) == 0 || ee_sk_advance_epoch(m, 0) != 0 ||
			!epoca_cobrada(m, antes, k + 1, parte) || cambio_reserva(m, antes) > -1.0f ||
			ee_sk_advance_epoch(m, 0) == 0)
			return -1;
		for (paso = 0; paso < 50; paso++)
			ee_sk_update(m, 0.1f);
		if (ee_sk_cancel_epoch(m, 0, NULL) != 0 || fabsf(cambio_reserva(m, antes)) > 0.01f)
			return -1;
		/* si cae el edificio se anula, y no se puede hasta tener otro */
		if (ee_sk_advance_epoch(m, 0) != 0)
			return -1;
		if (!k) {
			otra = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, 5.0f, 5.0f);
			m->entities[centro].type_id = EE_SK_BARRACKS_ID;
			ee_sk_update(m, 0.1f);
			if (m->avance[0].en_curso || fabsf(cambio_reserva(m, antes)) > 0.01f ||
				ee_sk_epoch_state(m, 0) == EE_EPOCA_EN_CURSO)
				return -1;
			for (i = 0; i < 5; i++) /* gente para hacer otro centro */
				(void)ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, 5.0f, 5.0f);
			if (ee_sk_epoch_state(m, 0) != EE_EPOCA_SIN_CENTRO)
				return -1;
			/* sin centro ni nadie que lo haga, bastan los recursos */
			for (i = 0; i < m->n_entities; i++)
				if (m->entities[i].team == 0 && m->entities[i].type_id == EE_SK_CITIZEN_ID)
					m->entities[i].alive = 0;
			m->edificios_nuevos[0] = 0;
			if (ee_sk_epoch_state(m, 0) != EE_EPOCA_OK || ee_sk_advance_epoch(m, 0) != 0 ||
				ee_sk_cancel_epoch(m, 0, NULL) != 0)
				return -1;
			m->edificios_nuevos[0] = 2;
			m->entities[centro].type_id = EE_SK_CAPITAL_ID;
			(void)ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, m->entities[centro].x + 3.0f,
				m->entities[centro].y);
			if (ee_sk_advance_epoch(m, 0) != 0)
				return -1;
		}
		/* tarda lo que dice */
		paso = 0;
		while (m->epoch[0] == k && paso < 10000) {
			ee_sk_update(m, 0.1f);
			paso++;
		}
		if (m->epoch[0] != k + 1 || m->edificios_nuevos[0] != 0 || m->avances[0] != (int)k + 1 ||
			fabsf(0.1f * (float)paso - m->avance[0].total) > 0.3f || m->avance[0].total < 60.0f)
			return -1;
	}
	/* el rival va aparte y con la misma rebaja */
	rival = m->avances[1];
	if (rival || m->epoch[1] || ee_sk_epoch_state(m, 1) != EE_EPOCA_FALTAN_EDIFICIOS)
		return -1;
	/* en todas las epocas se pueden levantar edificios que cuentan */
	for (k = 0; m->economy && k < m->economy->n_epochs; k++) {
		uint32_t ids[EE_SK_ROSTER_MAX];
		size_t n = ee_sk_roster_buildings(m, ids, EE_SK_ROSTER_MAX);
		int cuantos = 0;

		m->epoch[0] = k;
		for (i = 0; i < n; i++) {
			const ee_economy_object *o = ee_economy_get(m->economy, ids[i]);

			cuantos += o && ee_sk_available(m, 0, ids[i]) && ee_epoca_cuenta(ids[i], o->family);
		}
		if (cuantos < 2 || (ee_sk_epoch_state(m, 0) == EE_EPOCA_ULTIMA) !=
			(k + 1 == m->economy->n_epochs)) {
			printf("  epoca %u: %d edificios que cuentan para avanzar\n", k, cuantos);
			return -1;
		}
	}
	return 0;
}

/* 1 si las reservas del equipo 0 han bajado justo lo que cuesta. */
static int cobrado(const ee_sk_match *m, const float *antes, const float *coste)
{
	int r;

	for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++)
		if (fabsf(antes[r] - coste[r] - m->stock[0][r]) > 0.01f)
			return 0;
	return 1;
}

/* Un ciudadano levanta el edificio y el edificio entrena su primera unidad, si da
 * alguna; las dos cosas se cobran a su precio. */
static int obra_y_unidad(play_game *g, uint32_t edificio, uint32_t unidad)
{
	ee_sk_match *m = &g->skirmish;
	int obrero = primer_ciudadano(m, 0), sitio, paso;
	float x, y, coste[7], antes[7];
	size_t i, antes_hay;

	if (obrero < 0)
		return -1;
	x = m->entities[m->capital[0]].x;
	y = m->entities[m->capital[0]].y;
	if (ee_sk_find_site(m, edificio, 0, 80, &x, &y) != 0)
		return -1;
	memcpy(antes, m->stock[0], sizeof antes);
	sitio = ee_sk_order_build(m, 0, &obrero, 1, edificio, x, y);
	if (sitio < 0 || ee_sk_object_cost(m, edificio, coste) != 0 || !cobrado(m, antes, coste) ||
		(unidad && ee_sk_can_train(m, 0, unidad)))
		return -1;
	/* el obrero, al lado y con la obra casi hecha: la duracion ya se comprueba aparte */
	m->entities[obrero].x = m->entities[obrero].goal_x;
	m->entities[obrero].y = m->entities[obrero].goal_y;
	m->entities[sitio].build_left = 0.5f;
	for (paso = 0; paso < 50 && m->entities[sitio].under_construction; paso++)
		ee_sk_update(m, 0.1f);
	if (m->entities[sitio].under_construction ||
		m->entities[sitio].hp < m->entities[sitio].max_hp - 0.5f)
		return -1;
	if (unidad) {
		antes_hay = cuenta_equipo(m, 0, -1);
		memcpy(antes, m->stock[0], sizeof antes);
		if (ee_sk_queue(m, 0, unidad) != 0 || ee_sk_object_cost(m, unidad, coste) != 0 ||
			!cobrado(m, antes, coste))
			return -1;
		m->colas[0].falta = 0.2f;
		for (paso = 0; paso < 10 && ee_sk_queue_count(m, 0); paso++)
			ee_sk_update(m, 0.1f);
		if (cuenta_equipo(m, 0, -1) != antes_hay + 1)
			return -1;
		for (i = 0; i < m->n_entities; i++)
			if (m->entities[i].type_id == unidad && m->entities[i].team == 0)
				m->entities[i].alive = 0;
	}
	m->entities[sitio].alive = 0;
	return 0;
}

/* En todas las epocas se puede levantar un edificio que da soldados de tierra, y todo lo
 * que ofrece cada uno se encola a su precio. Los edificios nuevos se levantan de verdad
 * en su primera epoca. */
static int comprueba_tropas(play_game *g)
{
	static const uint32_t nuevos[] = { 63, 68, 69, 586, EE_SK_HOSPITAL_ID, 60 };
	ee_sk_match *m = &g->skirmish;
	uint32_t ids[EE_SK_ROSTER_MAX], edificios[EE_SK_ROSTER_MAX];
	size_t n, n_edificios, i, k, j, vistos = 0;
	unsigned e, con_tropas;
	float coste[7], antes[7];

	if (!m->techtree || !m->economy)
		return 0;
	con_tropas = ee_sk_epochs_with_troops(m->economy, m->techtree);
	n = ee_sk_roster(m, ids, EE_SK_ROSTER_MAX);
	n_edificios = ee_sk_roster_buildings(m, edificios, EE_SK_ROSTER_MAX);
	for (e = 0; e < m->economy->n_epochs; e++) {
		int soldados = 0;

		empieza_en(g, e);
		for (k = 0; k < n_edificios; k++) {
			uint32_t primera = 0;
			int sitio;

			if (!ee_sk_available(m, 0, edificios[k]))
				continue;
			sitio = ee_sk_spawn(m, edificios[k], 0, 3.0f, 3.0f);
			for (i = 0; i < n; i++) {
				if (ids[i] == EE_SK_CITIZEN_ID || !ee_sk_trains(m, edificios[k], ids[i]) ||
					!ee_sk_available(m, 0, ids[i]))
					continue;
				memcpy(antes, m->stock[0], sizeof antes);
				if (ee_sk_queue(m, 0, ids[i]) != 0 ||
					ee_sk_object_cost(m, ids[i], coste) != 0 || !cobrado(m, antes, coste) ||
					!(ee_sk_object_time(m, ids[i]) > 0.0f)) {
					printf("  epoca %u: %u no da %u\n", e, edificios[k], ids[i]);
					return -1;
				}
				m->n_colas = 0;
				soldados += ee_economy_get(m->economy, ids[i])->attack > 0.0f;
				if (!primera)
					primera = ids[i];
			}
			m->entities[sitio].alive = 0;
			for (j = 0; j < sizeof nuevos / sizeof nuevos[0]; j++) {
				if (edificios[k] != nuevos[j] || (vistos & ((size_t)1 << j)))
					continue;
				vistos |= (size_t)1 << j;
				if (obra_y_unidad(g, nuevos[j], primera) != 0) {
					printf("  epoca %u: fallan la obra o las unidades de %u\n", e, nuevos[j]);
					return -1;
				}
			}
		}
		if (!soldados || !(con_tropas & (1u << e))) {
			printf("  epoca %u: sin soldados de tierra\n", e);
			return -1;
		}
	}
	return vistos == ((size_t)1 << sizeof nuevos / sizeof nuevos[0]) - 1 ? 0 : -1;
}

/* La torre y el antiaereo que se levantan son los de la epoca, y la mejora convierte los
 * que hay sin curarlos. */
static int comprueba_torres(play_game *g)
{
	static const struct {
		unsigned desde;
		uint32_t torre, antiaereo;
	} niveles[] = {
		{ 0, EE_SK_TOWER_ID, 0 }, { 2, 461, 0 }, { 3, 462, 0 }, { 5, 463, 0 }, { 7, 464, 0 },
		{ 9, 465, EE_SK_AA_ID }, { 12, 466, 147 }, { 14, 765, 768 }
	};
	ee_sk_match *m = &g->skirmish;
	ee_sk_stats vieja, nueva;
	unsigned e;
	int k, torre, paso;

	if (!m->techtree || !m->economy)
		return 0;
	for (e = 0; e < m->economy->n_epochs; e++) {
		for (k = (int)(sizeof niveles / sizeof niveles[0]) - 1; niveles[k].desde > e; k--)
			;
		empieza_en(g, e);
		if (ee_sk_current(m, 0, EE_SK_TOWER_ID) != niveles[k].torre ||
			!ee_sk_available(m, 0, niveles[k].torre) ||
			(k > 0 && ee_sk_available(m, 0, niveles[k - 1].torre)) ||
			(niveles[k].antiaereo && (ee_sk_current(m, 0, EE_SK_AA_ID) != niveles[k].antiaereo ||
			!ee_sk_available(m, 0, niveles[k].antiaereo))))
			return -1;
	}
	empieza_en(g, 1);
	torre = ee_sk_spawn(m, EE_SK_TOWER_ID, 0, 3.0f, 3.0f);
	m->entities[torre].hp *= 0.5f;
	m->epoch[0] = 2;
	if (ee_sk_current(m, 0, EE_SK_TOWER_ID) != EE_SK_TOWER_ID ||
		ee_sk_queue_research(m, 0, 3051) != 0)
		return -1;
	for (paso = 0; paso < 3000 && m->research_len[0]; paso++)
		ee_sk_update(m, 0.1f);
	ee_sk_stats_of(m, EE_SK_TOWER_ID, 1, &vieja);
	ee_sk_stats_of(m, 461, 1, &nueva);
	return ee_sk_research_done(m, 0, 3051) && m->entities[torre].type_id == 461 &&
		!ee_sk_available(m, 0, EE_SK_TOWER_ID) && ee_sk_available(m, 0, 461) &&
		nueva.hp > vieja.hp && fabsf(m->entities[torre].max_hp - nueva.hp) < 0.01f &&
		fabsf(m->entities[torre].hp - 0.5f * nueva.hp) < 0.5f ? 0 : -1;
}

/* Lo que gana en diez segundos un mosquetero con poca vida a `lejos` celdas de (x, y). */
static float cura_recibida(ee_sk_match *m, uint32_t tipo, float x, float y, float lejos)
{
	int quien = ee_sk_spawn(m, tipo, 0, x + lejos, y), paso;
	float antes;

	if (quien < 0)
		return -1.0f;
	antes = m->entities[quien].hp = 0.25f * m->entities[quien].max_hp;
	for (paso = 0; paso < 100; paso++)
		ee_sk_update(m, 0.1f);
	antes = m->entities[quien].hp - antes;
	m->entities[quien].alive = 0;
	return antes;
}

/* El hospital del 1 cura a los suyos y a los del 0, su aliado, y no a los del 2. */
static int comprueba_cura_aliados(play_game *g)
{
	static const int bando[3] = { 1, 1, 2 };
	ee_sk_match campo, *m = &campo;
	int quien, hospital, i, k, rc = 0;

	ee_sk_init(m, &g->economy, 60.0f, 60.0f, g->skirmish.rate_scale);
	(void)ee_sk_set_players(m, 3, bando, 0);
	m->ia_parada = 1;
	hospital = ee_sk_spawn(m, EE_SK_HOSPITAL_ID, 1, 30.0f, 30.0f);
	/* de uno en uno: juntos se pelearian */
	for (k = 0; k < 3 && !rc; k++) {
		quien = hospital < 0 ? -1 : ee_sk_spawn_object(m, EE_SK_CITIZEN_ID, k, 30.0f,
			30.0f + 0.9f * ee_sk_heal_radius(m, 1, EE_SK_HOSPITAL_ID, 1), 0);
		if (quien < 0) {
			rc = -1;
			break;
		}
		m->entities[quien].max_hp = 1000.0f;
		m->entities[quien].hp = 500.0f;
		for (i = 0; i < 50; i++)
			ee_sk_update(m, 0.1f);
		if ((m->entities[quien].hp > 505.0f) != (k < 2))
			rc = -1;
		m->entities[quien].alive = 0;
	}
	ee_sk_free(m);
	return rc;
}

/* El hospital cura a los suyos en su zona, el medico al que tiene al lado y las mejoras
 * suben la cura, la vida y el ataque de los suyos y de nadie mas. */
static int comprueba_curacion(play_game *g)
{
	enum { MOSQUETERO = 29, MEDICO = 665, TANQUE = 155 };
	ee_sk_match *m = &g->skirmish;
	float x = 0.5f * m->width, y = 0.5f * m->height, borde, fuera;
	int hospital, medico, ciudadano, paso;
	ee_sk_stats antes, ahora, rival;
	ee_sk_heal c, mejor;

	if (!m->techtree || !m->economy || !ee_sk_heals(m, 0, EE_SK_HOSPITAL_ID, &c))
		return 0;
	if (comprueba_cura_aliados(g) != 0) {
		fprintf(stderr, "  curacion: la de los aliados\n");
		return -1;
	}
	empieza_en(g, 7);
	hospital = ee_sk_spawn(m, EE_SK_HOSPITAL_ID, 0, x, y);
	borde = 0.5f * (float)ee_economy_get(m->economy, EE_SK_HOSPITAL_ID)->footprint *
		EE_SK_CELDA_JUEGO;
	fuera = borde + c.radio * EE_SK_CELDA_JUEGO + 0.3f;
	if (hospital < 0 || fabsf(c.ritmo - 2.0f) > 0.01f || fabsf(c.radio - 2.0f) > 0.01f ||
		fabsf(cura_recibida(m, MOSQUETERO, x, y, borde + 1.0f) - 10.0f * c.ritmo) > c.ritmo ||
		cura_recibida(m, MOSQUETERO, x, y, fuera) > 0.0f)
		return -1;
	/* ni a los del rival ni mientras esta en obras */
	m->entities[hospital].under_construction = 1;
	if (cura_recibida(m, MOSQUETERO, x, y, borde + 1.0f) > 0.0f)
		return -1;
	m->entities[hospital].under_construction = 0;
	m->entities[hospital].team = 1;
	if (cura_recibida(m, MOSQUETERO, x, y, borde + 1.0f) > 0.0f)
		return -1;
	m->entities[hospital].team = 0;
	/* el juramento hipocratico: mas ritmo y mas alcance, solo para quien lo investiga */
	if (ee_sk_queue_research(m, 0, 4008) != 0)
		return -1;
	for (paso = 0; paso < 3000 && m->research_len[0]; paso++)
		ee_sk_update(m, 0.1f);
	if (!ee_sk_heals(m, 0, EE_SK_HOSPITAL_ID, &mejor) || !(mejor.ritmo > c.ritmo) ||
		!(mejor.radio > c.radio) || !ee_sk_heals(m, 1, EE_SK_HOSPITAL_ID, &mejor) ||
		mejor.ritmo > c.ritmo || !(cura_recibida(m, MOSQUETERO, x, y, fuera) > 0.0f))
		return -1;
	/* las hierbas medicinales: vida y ataque de los ciudadanos */
	ciudadano = primer_ciudadano(m, 0);
	ee_sk_stats_team(m, 0, EE_SK_CITIZEN_ID, 0, &antes);
	if (ciudadano < 0 || ee_sk_queue_research(m, 0, 3064) != 0)
		return -1;
	m->entities[ciudadano].x = m->entities[ciudadano].goal_x = 1.0f;
	m->entities[ciudadano].hp = 0.5f * m->entities[ciudadano].max_hp;
	for (paso = 0; paso < 3000 && m->research_len[0]; paso++)
		ee_sk_update(m, 0.1f);
	ee_sk_stats_team(m, 0, EE_SK_CITIZEN_ID, 0, &ahora);
	ee_sk_stats_team(m, 1, EE_SK_CITIZEN_ID, 0, &rival);
	if (fabsf(ahora.hp - 1.7f * antes.hp) > 0.1f ||
		fabsf(ahora.golpe - antes.golpe - 3.0f) > 0.01f || !(ahora.attack > antes.attack) ||
		fabsf(rival.hp - antes.hp) > 0.01f ||
		fabsf(m->entities[ciudadano].max_hp - ahora.hp) > 0.01f ||
		fabsf(m->entities[ciudadano].hp - 0.5f * ahora.hp) > 0.5f)
		return -1;
	/* sin hospital, el medico; a los vehiculos no les hace nada */
	m->entities[hospital].alive = 0;
	m->estorbos_cambio = 1;
	medico = ee_sk_spawn(m, MEDICO, 0, x, y);
	if (medico < 0 || !ee_sk_heals(m, 0, MEDICO, &c) || !ee_sk_available(m, 0, MEDICO) ||
		fabsf(cura_recibida(m, MOSQUETERO, x, y, 0.5f) - 10.0f * c.ritmo) > c.ritmo ||
		cura_recibida(m, TANQUE, x, y, 0.5f) > 0.0f)
		return -1;
	return 0;
}

/* El rival, empezando en epocas antiguas, medias y modernas: levanta ademas del cuartel
 * otro edificio de tropas y saca soldados de esa epoca. Si tiene con que seguir
 * entrenando avanza de epoca; si no, no. */
static int comprueba_rival_moderno(play_game *g)
{
	static const unsigned epocas[] = { 1, 4, 8, 12 };
	ee_sk_match *m = &g->skirmish;
	size_t k, i;
	int paso, r;

	if (!m->techtree || !m->economy)
		return 0;
	for (k = 0; k < sizeof epocas / sizeof epocas[0]; k++) {
		int soldados = 0, otros = 0, mas_soldados = 0;

		if (partida_aislada(g, 1) != 0)
			return -1;
		empieza_en(g, epocas[k]);
		for (i = 0; i < 8; i++)
			(void)ee_sk_spawn(m, EE_SK_CITIZEN_ID, 1, m->entities[m->capital[1]].x,
				m->entities[m->capital[1]].y);
		m->ia_parada = 0;
		for (paso = 0; paso < 6000 && !(mas_soldados >= 4 && otros); paso++) {
			for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++)
				m->stock[1][r] = 700.0f; /* para las obras; no llega para la epoca */
			m->entities[m->capital[0]].hp = m->entities[m->capital[0]].max_hp;
			ee_sk_update(m, 0.1f);
			for (soldados = otros = 0, i = 0; i < m->n_entities; i++) {
				const ee_sk_entity *e = &m->entities[i];

				if (!e->alive || e->team != 1 || e->under_construction)
					continue;
				if (!e->building && e->type_id != EE_SK_CITIZEN_ID)
					soldados += ee_sk_available(m, 1, e->type_id);
				otros += e->type_id == 54 || e->type_id == 64 || e->type_id == 63 ||
					e->type_id == 68 || e->type_id == 69 || e->type_id == 586;
			}
			/* los del primer ataque pueden caer antes de que acabe la obra */
			if (soldados > mas_soldados)
				mas_soldados = soldados;
		}
		if (mas_soldados < 4 || !otros) {
			printf("  el rival en la epoca %u: %d soldados y %d edificios de tropas ademas "
				"del cuartel\n", epocas[k], mas_soldados, otros);
			return -1;
		}
	}
	/* en el Renacimiento, con solo una galeria de tiro: en la Imperial no da nada */
	if (partida_aislada(g, 1) != 0)
		return -1;
	empieza_en(g, 6);
	if (ee_sk_spawn(m, 54, 1, 3.0f, 6.0f) < 0 || ee_sk_spawn(m, 16, 1, 3.0f, 8.0f) < 0)
		return -1;
	for (i = 0; i < 24; i++) /* con poca gente no piensa en la epoca */
		(void)ee_sk_spawn(m, EE_SK_CITIZEN_ID, 1, 6.0f + 0.3f * (float)i, 10.0f);
	m->ia_parada = 0;
	for (i = 0; i < 2; i++) {
		if (i && ee_sk_spawn(m, EE_SK_BARRACKS_ID, 1, 3.0f, 3.0f) < 0)
			return -1;
		m->edificios_nuevos[1] = 2;
		for (paso = 0; paso < 100; paso++) {
			m->stock[1][EE_RESOURCE_WOOD] = 0.0f; /* ni para el cuartel */
			ee_sk_update(m, 0.1f);
		}
		if (m->avance[1].en_curso != (int)i)
			return -1;
	}
	return 0;
}

int comprueba_escaramuza(play_game *g)
{
	static const struct {
		const char *nombre;
		int con_capital_rival;
		int (*comprueba)(play_game *g);
	} reglas[] = {
		{ "produccion", 1, comprueba_produccion },
		{ "colas por edificio", 1, comprueba_colas },
		{ "mejoras de unidades", 1, comprueba_mejoras },
		{ "recoleccion", 1, comprueba_recoleccion_partida },
		{ "epoca", 1, comprueba_epoca },
		{ "granjas y granero", 1, comprueba_granjas },
		{ "combate", 1, comprueba_combate },
		{ "victoria", 1, comprueba_victoria },
		{ "animacion", 0, comprueba_animaciones },
		{ "giro", 0, comprueba_giro },
		{ "construccion", 0, comprueba_construccion },
		{ "huellas", 0, comprueba_huellas },
		{ "murallas", 0, comprueba_murallas },
		{ "caminos", 0, comprueba_caminos },
		{ "tiros contra murallas y puerta bloqueada", 0, comprueba_tiros },
		{ "pista", 1, comprueba_pista },
		{ "aeronaves", 1, comprueba_aereas },
		{ "armaduras y explosiones", 1, comprueba_armaduras },
		{ "poblar edificios", 1, comprueba_poblar },
		{ "recoger tras el asentamiento", 1, comprueba_tras_asentamiento },
		{ "terrenos", 1, comprueba_terrenos },
		{ "formacion", 1, comprueba_formacion },
		{ "cancelar y reparar", 1, comprueba_cancelar },
		{ "marchas", 1, comprueba_marchas },
		{ "actitudes", 1, comprueba_actitudes },
		{ "oleadas y huecos", 1, comprueba_oleadas },
		{ "moral y poblacion", 1, comprueba_moral },
		{ "obras de la IA", 1, comprueba_obras_ia },
		{ "investigacion", 1, comprueba_investigacion },
		{ "tecnicas de recoleccion", 1, comprueba_tecnicas },
		{ "tropas de todas las epocas", 1, comprueba_tropas },
		{ "torres por epoca", 1, comprueba_torres },
		{ "curacion y mejoras", 0, comprueba_curacion },
		{ "rival en otras epocas", 1, comprueba_rival_moderno },
		{ "mar", 1, comprueba_mar },
		{ "espacio", 1, comprueba_espacio },
		{ "heroes y maravillas", 1, comprueba_maravillas },
		{ "niebla", 1, comprueba_niebla },
		{ "religion", 1, comprueba_religion },
		{ "poderes de civilizacion", 1, comprueba_poderes },
		{ "pantalla de otro jugador", 1, comprueba_otro_jugador }
	};
	size_t i;
	int rc = 0;

	for (i = 0; i < sizeof reglas / sizeof reglas[0]; i++)
		if (partida_aislada(g, reglas[i].con_capital_rival) != 0 ||
			reglas[i].comprueba(g) != 0) {
			printf("  regla de escaramuza con fallo: %s\n", reglas[i].nombre);
			rc = -1;
		}
	if (rc == 0)
		printf("  reglas de escaramuza: produccion, colas por edificio, mejoras de unidades, recoleccion, epoca, granjas, combate, "
			"animacion, giro, construccion, huellas, murallas, caminos, terrenos, formacion, cancelar y reparar, marchas, pista, aeronaves, "
			"armaduras, poblar, oleadas, moral, poblacion, obras de la IA, investigacion, "
			"tropas de cada epoca, torres, curacion, rival moderno, mar, espacio, heroes, maravillas, niebla, religion, poderes y victoria ok\n");
	return rc;
}

int comprueba_economia(const ee_economy_db *db)
{
	const ee_economy_object *citizen = ee_economy_get(db, 32);
	const ee_economy_object *engineer = ee_economy_get(db, 27);
	const ee_economy_object *farm = ee_economy_get(db, 42);
	const ee_economy_object *tree = ee_economy_get(db, 353);
	const ee_economy_object *fish = ee_economy_get(db, 315);
	const ee_economy_object *boat_stone = ee_economy_get(db, 108);
	const ee_economy_object *boat_bronze = ee_economy_get(db, 109);
	const ee_economy_object *mine_iron = ee_economy_get(db, 224);
	const ee_economy_object *mine_stone = ee_economy_get(db, 38);
	const ee_economy_object *mine_gold = ee_economy_get(db, 50);
	const ee_economy_object *forage = ee_economy_get(db, 55);

	if (!citizen || !engineer || !farm || !tree || !fish || !boat_stone || !boat_bronze ||
		!mine_iron || !mine_stone || !mine_gold || !forage)
		return -1;
	if (!ee_economy_can_gather(citizen, tree, 0) ||
		!ee_economy_can_gather(citizen, mine_iron, 0) ||
		!ee_economy_can_gather(citizen, mine_gold, 0) ||
		!ee_economy_can_gather(citizen, mine_stone, 0) ||
		!ee_economy_can_gather(citizen, forage, 0) ||
		ee_economy_can_gather(citizen, farm, 1) ||
		!ee_economy_can_gather(citizen, farm, 2) ||
		ee_economy_can_gather(citizen, fish, 1) ||
		ee_economy_can_gather(boat_stone, fish, 0) ||
		!ee_economy_can_gather(boat_stone, fish, 1) ||
		ee_economy_can_gather(boat_bronze, fish, 2) ||
		!ee_economy_can_gather(boat_bronze, fish, 3) ||
		ee_economy_can_gather(engineer, mine_iron, 8) ||
		!ee_economy_can_gather(engineer, mine_iron, 9) ||
		!ee_economy_can_gather(engineer, mine_iron, 11) || /* la ultima cuenta */
		ee_economy_can_gather(engineer, mine_iron, 12) ||
		!ee_economy_can_gather(citizen, mine_stone, 0))
		return -1;
	return 0;
}

void imprime_reglas_economia(const ee_economy_db *db)
{
	static const uint32_t recolectores[] = { 32, 27, 108, 109, 365, 211, 332 };
	unsigned epoch;
	size_t i;

	for (i = 0; i < sizeof recolectores / sizeof recolectores[0]; i++) {
		const ee_economy_object *u = ee_economy_get(db, recolectores[i]);
		if (!u)
			continue;
		printf("%u %-30s tasas brutas iron=%.0f farm=%.0f gold=%.0f stone=%.0f wood=%.0f hunt=%.0f forage=%.0f; edades:",
			u->id, u->name, u->gather_iron, u->gather_farm, u->gather_gold,
			u->gather_stone, u->gather_wood, u->gather_hunt, u->gather_forage);
		for (epoch = 0; epoch < db->n_epochs; epoch++)
			if (ee_economy_available(u, epoch))
				printf(" %s", ee_economy_epoch_name(epoch));
		printf("\n");
	}
}

int comprueba_recoleccion(const ee_economy_db *db, float rate_scale)
{
	play_game game;
	play_unit unit;
	play_resource source;
	const ee_economy_object *object;
	float expected;

	memset(&game, 0, sizeof game);
	memset(&unit, 0, sizeof unit);
	game.has_economy = 1;
	game.economy = *db;
	game.rate_scale = rate_scale;
	game.resources = &source;
	game.n_resources = 1;
	unit.team = 0;
	unit.hp = 100.0f;
	unit.object_id = 32;
	unit.gather_target = 0;
	unit.x = unit.y = 5.0f;
	game.units[0] = unit;

	source.object_id = 353;
	source.resource_type = EE_RESOURCE_WOOD;
	source.x = source.y = 5.0f;
	source.initial = source.remaining = 100.0f;
	game.epoch = 0;
	recolecta(&game, &game.units[0], 1.0f);
	expected = rate_scale / 4400.0f;
	if (game.units[0].gather_target != 0 ||
		fabsf(game.stock[EE_RESOURCE_WOOD] - expected) > 0.001f ||
		fabsf(source.remaining - (100.0f - expected)) > 0.001f)
		return -1;

	object = ee_economy_get(db, 42);
	source.object_id = object->id;
	source.resource_type = EE_RESOURCE_FOOD;
	source.initial = source.remaining = 100.0f;
	game.epoch = 1;
	game.units[0].gather_target = 0;
	recolecta(&game, &game.units[0], 1.0f);
	if (game.units[0].gather_target != -1 || game.stock[EE_RESOURCE_FOOD] != 0.0f)
		return -1;
	game.epoch = 2;
	game.units[0].gather_target = 0;
	recolecta(&game, &game.units[0], 1.0f);
	expected = rate_scale / 4600.0f;
	if (fabsf(game.stock[EE_RESOURCE_FOOD] - expected) > 0.001f)
		return -1;

	object = ee_economy_get(db, 315);
	source.object_id = object->id;
	source.resource_type = EE_RESOURCE_FOOD;
	source.initial = source.remaining = 100.0f;
	game.epoch = 1;
	game.units[0].object_id = 32;
	game.units[0].gather_target = 0;
	recolecta(&game, &game.units[0], 1.0f);
	if (game.units[0].gather_target != -1)
		return -1;
	game.units[0].object_id = 108;
	game.units[0].gather_target = 0;
	recolecta(&game, &game.units[0], 1.0f);
	if (fabsf(game.stock[EE_RESOURCE_FOOD] -
		expected - rate_scale / 3200.0f) > 0.001f)
		return -1;

	object = ee_economy_get(db, 224);
	source.object_id = object->id;
	source.resource_type = EE_RESOURCE_IRON;
	source.initial = source.remaining = 100.0f;
	game.epoch = 8;
	game.units[0].object_id = 27;
	game.units[0].gather_target = 0;
	recolecta(&game, &game.units[0], 1.0f);
	if (game.units[0].gather_target != -1 || game.stock[EE_RESOURCE_IRON] != 0.0f)
		return -1;
	game.epoch = 9;
	game.units[0].gather_target = 0;
	recolecta(&game, &game.units[0], 1.0f);
	expected = rate_scale / 10000.0f;
	if (fabsf(game.stock[EE_RESOURCE_IRON] - expected) > 0.001f)
		return -1;
	return 0;
}

/* Seleccion y ordenes con el mismo codigo que usa la ventana: se comprueban
 * sin SDL proyectando posiciones reales del mapa a pixeles. */
int comprueba_raton_escaramuza(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	int w = g->width, h = g->height;
	int objetivo = -1, enemigo, fuente = -1, sx, sy, fx, fy;
	size_t i;

	prepara_escaramuza(g, 0);
	if (m->n_sources != g->n_resources || m->capital[1] < 0)
		return -1;
	/* con un edificio seleccionado la tarjeta ofrece lo que entrena, y todo tiene
	 * su retrato */
	{
		uint32_t todas[EE_SK_ROSTER_MAX], suyas[EE_SK_ROSTER_MAX];
		size_t n_todas = ee_sk_roster(m, todas, EE_SK_ROSTER_MAX), n_suyas, k;

		if (hud_lista_unidades(g, suyas, EE_SK_ROSTER_MAX) != 0) /* sin edificio, nada */
			return -1;
		m->entities[m->capital[0]].selected = 1;
		n_suyas = hud_lista_unidades(g, suyas, EE_SK_ROSTER_MAX);
		m->entities[m->capital[0]].selected = 0;
		if (n_suyas == 0 || n_suyas >= n_todas || suyas[0] != EE_SK_CITIZEN_ID)
			return -1;
		for (k = 0; k < n_suyas; k++)
			if (!ee_sk_trains(m, EE_SK_CAPITAL_ID, suyas[k]))
				return -1;
		for (k = 0; g->n_miniaturas && k < n_todas; k++)
			if (ee_sk_offers(m, 0, todas[k]) && !miniatura_de(g, todas[k]))
				return -1;
	}
	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].team == 0 && !m->entities[i].building) {
			objetivo = (int)i;
			break;
		}
	if (objetivo < 0)
		return -1;
	proyecta_entidad(g, &m->entities[objetivo], w, h, &sx, &sy);
	if (selecciona_escaramuza(g, sx, sy, w, h, 0) != objetivo ||
		!m->entities[objetivo].selected)
		return -1;
	/* un clic fuera de la pantalla no selecciona a nadie y limpia la seleccion */
	if (selecciona_escaramuza(g, -1000, -1000, w, h, 0) != -1)
		return -1;
	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].selected)
			return -1;

	/* sin enemigos vivos, un clic derecho sobre una fuente ordena recolectar */
	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].team == 1)
			m->entities[i].alive = 0;
	(void)selecciona_escaramuza(g, sx, sy, w, h, 0);
	for (i = 0; i < m->n_sources && fuente < 0; i++) {
		proyecta_xy(g, m->sources[i].x, m->sources[i].y,
			altura_xy(&g->terrain, m->sources[i].x, m->sources[i].y) + 0.04f,
			w, h, &fx, &fy);
		if (fx >= 0 && fy >= 0 && fx < w && fy < h &&
			recurso_cercano(g, fx, fy, w, h) == (int)i)
			fuente = (int)i;
	}
	/* hay mapas de campana sin ninguna fuente: en ellos no hay que recolectar */
	if (m->n_sources) {
		if (fuente < 0)
			return -1;
		ordena_escaramuza(g, fx, fy, w, h);
		if (m->entities[objetivo].state != EE_SK_GATHER ||
			m->entities[objetivo].source != fuente)
			return -1;
	}

	/* con la capital rival viva, un clic derecho encima ordena atacar */
	enemigo = m->capital[1];
	m->entities[enemigo].alive = 1;
	proyecta_entidad(g, &m->entities[enemigo], w, h, &fx, &fy);
	ordena_escaramuza(g, fx, fy, w, h);
	if (m->entities[objetivo].state != EE_SK_ATTACK ||
		m->entities[objetivo].target != enemigo)
		return -1;

	/* sin enemigos ni fuentes visibles, un clic derecho en el terreno mueve */
	m->entities[enemigo].alive = 0;
	for (i = 0; i < g->n_resources; i++)
		g->resources[i].remaining = m->sources[i].remaining = 0.0f;
	ordena_escaramuza(g, w / 2, h / 2, w, h);
	if (m->entities[objetivo].state != EE_SK_MOVE)
		return -1;

	/* la tarjeta de ordenes: con la capital elegida, un clic en la primera casilla
	 * encola un ciudadano, y los clics sobre el HUD no llegan al mundo */
	{
		hud_geo geo;
		hud_zona z;
		int cx, cy, antes = ee_sk_queue_count(m, 0);
		char aviso[96];

		/* las unidades salen con su edificio seleccionado y los edificios, con
		 * ciudadanos: son los que construyen */
		m->entities[objetivo].selected = 0;
		if (accion_casilla(g, 0, aviso, sizeof aviso) == 0 || !strstr(aviso, "edificio"))
			return -1;
		m->entities[m->capital[0]].selected = 1;
		if (accion_casilla(g, EE_PLAY_CASILLA_EDIFICIO, aviso, sizeof aviso) == 0 ||
			!strstr(aviso, "ciudadano"))
			return -1;
		if (!hud_geometria(g, w, h, &geo) || geo.n_unidades < 1 || geo.n_edificios ||
			!hud_zona_casilla(&geo, 0, &z))
			return -1;
		cx = z.x + z.w / 2;
		cy = z.y + z.h / 2;
		if (hud_casilla_orden(g, cx, cy, w, h) != 0)
			return -1;
		if (!hud_bloquea_raton(g, cx, cy, w, h) || hud_bloquea_raton(g, w / 2, h / 2, w, h))
			return -1;
		if (accion_casilla(g, 0, aviso, sizeof aviso) != 0 ||
			ee_sk_queue_count(m, 0) != antes + 1)
			return -1;
		if (!hud_zona_casilla(&geo, EE_PLAY_CASILLA_EPOCA, &z) ||
			hud_casilla_orden(g, z.x + 4, z.y + 4, w, h) != EE_PLAY_CASILLA_EPOCA)
			return -1;
		/* la primera casilla de edificio entra en modo de construccion */
		m->entities[m->capital[0]].selected = 0;
		m->entities[objetivo].selected = 1;
		if (!hud_geometria(g, w, h, &geo) || geo.n_unidades || geo.n_edificios < 1 ||
			!hud_zona_casilla(&geo, EE_PLAY_CASILLA_EDIFICIO, &z) ||
			hud_casilla_orden(g, z.x + 4, z.y + 4, w, h) != EE_PLAY_CASILLA_EDIFICIO)
			return -1;
		if (accion_casilla(g, EE_PLAY_CASILLA_EDIFICIO, aviso, sizeof aviso) != 0 ||
			g->modo_construccion == 0)
			return -1;
		/* colocar la obra crea un sitio en construccion, manda al ciudadano
		 * seleccionado y no cuenta como edificio hasta que se termina */
		{
			int sitio = -1;
			float x = m->entities[objetivo].x + 6.0f, y = m->entities[objetivo].y;

			/* sobre la capital no se puede construir y el aviso lo dice, igual
			 * que al salirse del mapa */
			coloca_obra(g, m->entities[m->capital[0]].x, m->entities[m->capital[0]].y,
				aviso, sizeof aviso);
			if (!g->aviso_error || !strstr(aviso, "Encima de otro edificio: Capital"))
				return -1;
			coloca_obra(g, 0.0f, 0.0f, aviso, sizeof aviso);
			if (!g->aviso_error || !strstr(aviso, "fuera del mapa"))
				return -1;
			if (ee_sk_find_site(m, g->modo_construccion, 0, 40, &x, &y) != 0)
				return -1;
			coloca_obra(g, x, y, aviso, sizeof aviso);
			for (i = 0; i < m->n_entities; i++)
				if (m->entities[i].alive && m->entities[i].team == 0 &&
					m->entities[i].building && m->entities[i].under_construction)
					sitio = (int)i;
			if (sitio < 0 || strncmp(aviso, "Obra en marcha", 15) != 0 ||
				m->entities[objetivo].state != EE_SK_BUILD ||
				m->entities[objetivo].build_site != sitio ||
				ee_sk_pop_cap(m, 0) != m->unit_limit / m->n_jugadores)
				return -1;
			/* encima de una obra no se coloca otra (el punto puede caer en la orilla) */
			m->relieve = NULL;
			if (ee_sk_build_state(m, 0, g->modo_construccion, x + 0.25f, y, NULL) !=
				EE_SK_OBRA_SOBRE_EDIFICIO)
				return -1;
		}
		g->modo_construccion = 0;

		/* el panel de investigacion: abierto, un clic en su primera fila
		 * intenta encolar esa tecnologia y un clic fuera no se lo lleva */
		if (m->techtree) {
			uint32_t tech_id = 0;
			int cerrar = 0;

			g->modo_investigacion = 1;
			g->investigacion_pagina = 0;
			if (!hud_punto_investigacion(g, geo.investigacion.x + 10,
				geo.investigacion.y + geo.cabecera_investigacion + 2,
				w, h, &tech_id, &cerrar) || tech_id == 0 || cerrar)
				return -1;
			if (hud_punto_investigacion(g, -100, -100, w, h, &tech_id, &cerrar) ||
				tech_id != 0)
				return -1;
			/* sin galeria ni cuartel, el aviso dice por que no se puede */
			{
				uint32_t ids[EE_HUD_OFERTAS];
				size_t n = hud_lista_investigacion(g, ids, EE_HUD_OFERTAS), k;

				for (k = 0; k < n; k++)
					if (ee_sk_research_state(m, mi_equipo, ids[k]) != EE_SK_TECH_OK)
						tech_id = ids[k];
			}
			accion_investigacion(g, tech_id, aviso, sizeof aviso);
			if (m->research_len[0] != 0 ||
				strncmp(aviso, "No se puede investigar", 22) != 0)
				return -1;
			g->modo_investigacion = 0;
		}
	}

	prepara_escaramuza(g, 0);
	return 0;
}

static int zona_dentro(const hud_zona *z, int x0, int y0, int x1, int y1)
{
	return z->w > 0 && z->h > 0 && z->x >= x0 && z->y >= y0 && z->x + z->w <= x1 &&
		z->y + z->h <= y1;
}

static int zonas_separadas(const hud_zona *a, const hud_zona *b)
{
	return a->x + a->w <= b->x || b->x + b->w <= a->x || a->y + a->h <= b->y ||
		b->y + b->h <= a->y;
}

/* Rejilla del HUD en un tamano de ventana: los paneles caben y no se pisan,
 * las casillas estan dentro de la tarjeta, no se pisan entre si y cada una
 * responde a su centro, y cada ficha de ayuda cabe sin tapar la tarjeta. */
static int comprueba_rejilla(play_game *g, int w, int h)
{
	hud_geo geo;
	const hud_zona *panel[7];
	hud_zona casilla[40], ficha;
	int id[40], n = 0, i, j;

	if (!hud_geometria(g, w, h, &geo))
		return -1;
	panel[0] = &geo.recursos;
	panel[1] = &geo.epoca;
	panel[2] = &geo.avisos;
	panel[3] = &geo.investigacion;
	panel[4] = &geo.seleccion;
	panel[5] = &geo.tarjeta;
	panel[6] = &geo.minimapa;
	for (i = 0; i < 7; i++) {
		if (!zona_dentro(panel[i], 0, 0, w, h))
			return -1;
		for (j = 0; j < i; j++)
			if (!zonas_separadas(panel[i], panel[j]))
				return -1;
	}
	/* la investigacion tambien tiene que caber con la pagina llena */
	if (geo.investigacion.y + geo.investigacion.h > geo.tarjeta.y || geo.investigacion.h <
		geo.cabecera_investigacion + EE_HUD_INV_FILAS * geo.fila_investigacion)
		return -1;
	if (!zona_dentro(&geo.mapa, geo.minimapa.x, geo.minimapa.y,
		geo.minimapa.x + geo.minimapa.w, geo.minimapa.y + geo.minimapa.h))
		return -1;
	for (i = 0; i < geo.n_unidades; i++)
		id[n++] = i;
	for (i = 0; i < geo.n_elige; i++)
		id[n++] = EE_PLAY_CASILLA_ELIGE - i;
	for (i = 0; i < geo.n_edificios; i++)
		id[n++] = EE_PLAY_CASILLA_EDIFICIO - geo.primer_edificio - i;
	id[n++] = EE_PLAY_CASILLA_EPOCA;
	if (geo.paginas > 1)
		id[n++] = EE_PLAY_CASILLA_PAGINA;
	if (geo.boton_siguiente.w)
		id[n++] = EE_PLAY_CASILLA_SIGUIENTE;
	for (i = 0; i < n; i++) {
		if (!hud_zona_casilla(&geo, id[i], &casilla[i]) ||
			!zona_dentro(&casilla[i], geo.tarjeta.x, geo.tarjeta.y,
				geo.tarjeta.x + geo.tarjeta.w, geo.tarjeta.y + geo.tarjeta.h))
			return -1;
		for (j = 0; j < i; j++)
			if (!zonas_separadas(&casilla[i], &casilla[j]))
				return -1;
		g->raton_x = casilla[i].x + casilla[i].w / 2;
		g->raton_y = casilla[i].y + casilla[i].h / 2;
		if (hud_casilla_orden(g, g->raton_x, g->raton_y, w, h) != id[i])
			return -1;
		g->raton_dentro = 1;
		j = hud_ficha(g, w, h, &ficha);
		g->raton_dentro = 0;
		if (!j || !zona_dentro(&ficha, 0, 0, w, h) || !zonas_separadas(&ficha, &geo.tarjeta))
			return -1;
	}
	return 0;
}

/* Las paginas de la tarjeta: Tab y el boton pasan de una a otra, caben a todos los
 * tamanos, y las teclas de los edificios valen en cualquiera. */
static int comprueba_paginas(play_game *g, int ciudadano)
{
	static const int tamano[4][2] = { { 640, 480 }, { 800, 600 }, { 1366, 768 }, { 1920, 1080 } };
	ee_sk_match *m = &g->skirmish;
	uint32_t ids[EE_SK_ROSTER_MAX];
	hud_geo geo;
	hud_zona z;
	size_t n, k;
	unsigned e;
	int i, p, cuartel;

	if (!m->techtree || !m->economy)
		return 0;
	m->entities[ciudadano].selected = 1;
	n = hud_lista_edificios(g, ids);
	/* solo las maravillas y los ultimos de la expansion van sin tecla; con espacio, los suyos
	 * se quedan las dos ultimas y tampoco la tiene la fortaleza */
	for (k = strlen(hud_tecla_edificio); k < n; k++)
		if (!ee_sk_wonder_kind(m, ids[k]) && ids[k] != EE_SK_TELEPORTER_ID &&
			!(ids[k] == EE_SK_FORTRESS_ID && ee_sk_has_space(m)) &&
			ids[k] != EE_SK_WOOD_TOWER_ID && ids[k] != EE_SK_WOOD_WALL_ID)
			return -1;
	if (n <= EE_PLAY_POR_PAGINA)
		return -1;
	m->epoch[0] = m->economy->n_epochs - 1;
	ee_sk_reset(m);
	for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++)
		m->stock[0][k] = 5000.0f;
	for (i = 0; i < 4; i++) {
		int w = tamano[i][0], h = tamano[i][1];

		g->tarjeta_pagina = 0;
		if (!hud_geometria(g, w, h, &geo) || geo.pagina != 0 || geo.paginas < 2 ||
			geo.n_edificios != EE_PLAY_POR_PAGINA || comprueba_rejilla(g, w, h) != 0)
			return -1;
		for (p = 1; p <= geo.paginas; p++) {
			raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, geo.boton_pagina.x + 3,
				geo.boton_pagina.y + 3, w, h, 0);
			raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, geo.boton_pagina.x + 3,
				geo.boton_pagina.y + 3, w, h);
			if (!m->entities[ciudadano].selected || !hud_geometria(g, w, h, &geo) ||
				geo.pagina != p % geo.paginas || comprueba_rejilla(g, w, h) != 0)
				return -1;
		}
		(void)pulsa_tecla(g, EE_PLAY_TECLA_TAB);
		/* en la segunda pagina, un clic elige el edificio que se ve */
		if (!hud_geometria(g, w, h, &geo) || geo.pagina != 1 ||
			!hud_zona_casilla(&geo, EE_PLAY_CASILLA_EDIFICIO - geo.primer_edificio, &z))
			return -1;
		raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, z.x + 3, z.y + 3, w, h, 0);
		raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, z.x + 3, z.y + 3, w, h);
		(void)hud_lista_edificios(g, ids);
		if (g->modo_construccion != ids[geo.primer_edificio])
			return -1;
		(void)pulsa_tecla(g, EE_PLAY_TECLA_ESC);
	}
	/* cada tecla elige su edificio desde la primera pagina, si se puede levantar */
	for (k = 0; k < n && k < strlen(hud_tecla_edificio); k++) {
		g->tarjeta_pagina = 0;
		(void)pulsa_tecla(g, hud_tecla_en_minuscula(hud_tecla_edificio[k]));
		if (g->modo_construccion != (ee_sk_available(m, 0, ids[k]) ? ids[k] : 0))
			return -1;
		if (g->modo_construccion)
			(void)pulsa_tecla(g, EE_PLAY_TECLA_ESC);
	}
	/* un cuartel solo ensena unidades suyas y de la epoca */
	m->entities[ciudadano].selected = 0;
	cuartel = ee_sk_spawn(m, EE_SK_BARRACKS_ID, 0, 3.0f, 3.0f);
	m->entities[cuartel].selected = 1;
	for (e = 0; e < m->economy->n_epochs; e++) {
		uint32_t unidades[EE_PLAY_POR_PAGINA];

		m->epoch[0] = e;
		ee_sk_reset(m);
		g->tarjeta_pagina = 0;
		n = hud_lista_unidades(g, ids, EE_SK_ROSTER_MAX);
		for (k = 0; k < n; k++)
			if (!ee_sk_trains(m, EE_SK_BARRACKS_ID, ids[k]) || !ee_sk_available(m, 0, ids[k]) ||
				ee_sk_current(m, 0, ids[k]) != ids[k])
				return -1;
		if (!n || hud_unidades_pagina(g, unidades) != (n < EE_PLAY_POR_PAGINA ? n :
			EE_PLAY_POR_PAGINA) || comprueba_rejilla(g, 640, 480) != 0)
			return -1;
	}
	m->entities[cuartel].alive = 0;
	m->entities[cuartel].selected = 0;
	g->tarjeta_pagina = 0;
	return 0;
}

/* Con el raton en un borde la camara va hacia el, y en una esquina en diagonal. */
static int comprueba_bordes(play_game *g)
{
	int w = 1100, h = 760, i, modo = bordes_modo(), rc = -1;
	const struct {
		int x, y, dx, dy;
	} casos[] = {
		{ 0, h / 2, -1, 0 }, { w - 1, h / 2, 1, 0 }, { w / 2, 0, 0, 1 }, { w / 2, h - 1, 0, -1 },
		{ 0, 0, -1, 1 }, { w - 1, 0, 1, 1 }, { 0, h - 1, -1, -1 }, { w - 1, h - 1, 1, -1 },
		{ 0, 30, -1, 1 }, { w - 30, h - 1, 1, -1 }, { w / 2, h / 2, 0, 0 }, { 12, h / 2, 0, 0 }
	};
	float cx = g->center_x, cy = g->center_y, mx = 0.5f * (float)g->terrain.width,
		my = 0.5f * (float)g->terrain.height;

	bordes_pide(BORDES_NORMAL);
	g->recuadro = 0;
	g->arrastra_minimapa = 0;
	for (i = 0; i < (int)(sizeof casos / sizeof casos[0]); i++) {
		g->center_x = mx;
		g->center_y = my;
		g->borde_s = 0.0f;
		raton_mueve(g, casos[i].x, casos[i].y, w, h);
		bordes_camara(g, 0.1f, w, h);
		if (!((g->center_x > mx) - (g->center_x < mx) == casos[i].dx &&
			(g->center_y > my) - (g->center_y < my) == casos[i].dy))
			goto fin;
	}
	/* ni fuera de la ventana, ni con un recuadro a medias, ni apagado */
	raton_mueve(g, 0, 0, w, h);
	g->center_x = mx;
	g->raton_dentro = 0;
	bordes_camara(g, 0.1f, w, h);
	g->raton_dentro = 1;
	g->recuadro = EE_PLAY_RECUADRO_ABIERTO;
	bordes_camara(g, 0.1f, w, h);
	g->recuadro = 0;
	bordes_pide(BORDES_NO);
	bordes_camara(g, 0.1f, w, h);
	if (!(!(g->center_x < mx) && !(g->center_x > mx)))
		goto fin;
	/* recien salido de la ventana sigue, y lejos de ella no */
	bordes_pide(BORDES_NORMAL);
	raton_mueve(g, w / 2, h / 2, w, h);
	g->raton_dentro = 0;
	g->center_x = mx;
	g->center_y = my;
	bordes_fuera(g, 0.1f, w + 9, -9, w, h);
	if (!(g->center_x > mx && g->center_y > my) || g->raton_dentro || g->raton_x != w / 2)
		goto fin;
	g->center_x = mx;
	bordes_fuera(g, 0.1f, w + 300, h / 2, w, h);
	bordes_fuera(g, 0.1f, w / 2, h / 2, w, h);
	if (g->center_x < mx || g->center_x > mx)
		goto fin;
	/* y se para en el limite del mapa */
	bordes_pide(BORDES_RAPIDO);
	raton_mueve(g, 0, 0, w, h);
	for (i = 0; i < 2000; i++)
		bordes_camara(g, 0.1f, w, h);
	if (!(!(g->center_x > 0.0f) && !(g->center_x < 0.0f) &&
		!(g->center_y < (float)g->terrain.height) && !(g->center_y > (float)g->terrain.height)))
		goto fin;
	rc = 0;
fin:
	bordes_pide(modo);
	g->recuadro = 0;
	g->raton_dentro = 0;
	g->borde_s = 0.0f;
	g->center_x = cx;
	g->center_y = cy;
	return rc;
}

/* Lo que hace el raton en la interfaz, con el mismo codigo que la ventana. */
int comprueba_interfaz(play_game *g)
{
	static const int tamano[5][2] = {
		{ 640, 480 }, { 800, 600 }, { 1100, 760 }, { 1920, 1080 }, { 3840, 2160 }
	};
	ee_sk_match *m = &g->skirmish;
	float cx = g->center_x, cy = g->center_y, x, y;
	int w = g->width, h = g->height, i, px, py, objetivo = -1;
	hud_geo geo;
	hud_zona z;

	prepara_escaramuza(g, 0);
	if (comprueba_bordes(g) != 0) {
		ee_warn("la camara no sigue al raton en los bordes");
		return -1;
	}
	g->raton_dentro = 0;
	for (i = 0; i < (int)m->n_entities && objetivo < 0; i++)
		if (m->entities[i].alive && m->entities[i].team == 0 && !m->entities[i].building)
			objetivo = i;
	if (objetivo < 0)
		return -1;
	for (i = 0; i < 5; i++)
		for (px = 0; px < 2; px++) {
			/* sin seleccion y con un ciudadano: elegir edificio y construir */
			m->entities[objetivo].selected = px;
			if (comprueba_rejilla(g, tamano[i][0], tamano[i][1]) != 0) {
				ee_warn("los paneles no caben o se pisan a %d x %d", tamano[i][0],
					tamano[i][1]);
				return -1;
			}
		}
	if (!hud_geometria(g, w, h, &geo))
		return -1;

	/* minimapa: un clic en el centro lleva la camara al centro del mapa y no
	 * toca la seleccion */
	g->center_x = g->center_y = 0.0f;
	px = geo.mapa.x + geo.mapa.w / 2;
	py = geo.mapa.y + geo.mapa.h / 2;
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, px, py, w, h, 0);
	x = (float)g->terrain.width / (float)geo.mapa.w;
	y = (float)g->terrain.height / (float)geo.mapa.h;
	if (!g->arrastra_minimapa || !m->entities[objetivo].selected ||
		fabsf(g->center_x - 0.5f * (float)g->terrain.width) > x ||
		fabsf(g->center_y - 0.5f * (float)g->terrain.height) > y)
		return -1;
	/* al arrastrar la sigue, con el norte arriba, y fuera se queda en el borde */
	raton_mueve(g, geo.mapa.x + geo.mapa.w / 4, geo.mapa.y + geo.mapa.h / 4, w, h);
	if (fabsf(g->center_x - 0.25f * (float)g->terrain.width) > x ||
		fabsf(g->center_y - 0.75f * (float)g->terrain.height) > y)
		return -1;
	raton_mueve(g, w + 500, h + 500, w, h);
	if (g->center_x < (float)g->terrain.width - x || g->center_x > (float)g->terrain.width ||
		g->center_y < 0.0f || g->center_y > y)
		return -1;
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, w / 2, h / 2, w, h);
	x = g->center_x;
	raton_mueve(g, px, py, w, h);
	if (g->arrastra_minimapa || g->center_x < x || g->center_x > x)
		return -1;
	g->center_x = cx;
	g->center_y = cy;

	/* un clic en un panel, con cualquier boton, no llega al mundo */
	m->entities[objetivo].state = EE_SK_IDLE;
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, geo.seleccion.x + 3, geo.seleccion.y + 3, w, h, 0);
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, w / 2, h / 2, w, h);
	raton_pulsa(g, EE_PLAY_BOTON_DERECHO, geo.recursos.x + 3, geo.recursos.y + 3, w, h, 0);
	if (!m->entities[objetivo].selected || m->entities[objetivo].state != EE_SK_IDLE)
		return -1;

	/* ficha: aparece sobre una casilla y no sobre el terreno */
	if (!hud_zona_casilla(&geo, EE_PLAY_CASILLA_EDIFICIO, &z))
		return -1;
	raton_mueve(g, z.x + 5, z.y + 5, w, h);
	if (!hud_ficha(g, w, h, &z))
		return -1;
	raton_mueve(g, w / 2, h / 2, w, h);
	if (hud_ficha(g, w, h, &z))
		return -1;

	/* sobre una unidad del mapa sale con el raton quieto un momento, no al pasar */
	g->center_x = m->entities[objetivo].x;
	g->center_y = m->entities[objetivo].y;
	for (i = 0, px = -1; i < 41 * 41 && px < 0; i++) {
		int bajo;

		raton_mueve(g, w / 2 + (i % 41 - 20) * 4, h / 2 + (i / 41 - 20) * 4, w, h);
		bajo = entidad_bajo_raton(g, w, h);
		if (bajo >= 0 && !m->entities[bajo].building)
			px = i;
	}
	if (px < 0 || hud_ficha(g, w, h, &z)) {
		ee_warn("la ficha de una unidad sale sin esperar, o no se encuentra la unidad");
		return -1;
	}
	g->reloj_ms += 400;
	if (!hud_ficha(g, w, h, &z) || z.x < 0 || z.y < 0 || z.x + z.w > w || z.y + z.h > h) {
		ee_warn("la ficha de una unidad no sale o no cabe");
		return -1;
	}
	g->center_x = cx;
	g->center_y = cy;
	/* a que ataca cada una: partisano, caza y marine */
	{
		static const struct {
			uint32_t tipo;
			unsigned si, no;
		} blancos[] = {
			{ 679, EE_SK_A_TIERRA | EE_SK_A_AVIONES | EE_SK_A_HELICOPTEROS, EE_SK_A_SUBMARINOS },
			{ 72, EE_SK_A_AVIONES, EE_SK_A_TIERRA | EE_SK_A_EDIFICIOS },
			{ 31, EE_SK_A_TIERRA | EE_SK_A_HELICOPTEROS, EE_SK_A_AVIONES }
		};

		for (i = 0; i < 3; i++) {
			unsigned a = ee_sk_targets(m, blancos[i].tipo);

			if (a && ((a & blancos[i].si) != blancos[i].si || (a & blancos[i].no))) {
				ee_warn("la unidad %u no ataca a lo que debe", (unsigned)blancos[i].tipo);
				return -1;
			}
		}
	}

	/* sin comida la casilla dice que falta y pulsarla no encola nada */
	{
		float comida = m->stock[0][EE_RESOURCE_FOOD];
		int cola = ee_sk_queue_count(m, 0);
		char motivo[160];

		/* las cifras son de la tarjeta con un edificio que entrene seleccionado */
		m->entities[objetivo].selected = 0;
		m->entities[m->capital[0]].selected = 1;
		if (estado_casilla(g, 0, motivo, sizeof motivo) != EE_PLAY_ORDEN_LISTA || motivo[0])
			return -1;
		m->stock[0][EE_RESOURCE_FOOD] = 0.0f;
		if (estado_casilla(g, 0, motivo, sizeof motivo) != EE_PLAY_ORDEN_SIN_RECURSOS ||
			!strstr(motivo, "comida"))
			return -1;
		(void)pulsa_tecla(g, '1');
		if (ee_sk_queue_count(m, 0) != cola || !g->aviso_error || g->aviso_ms <= 0 ||
			strcmp(g->aviso, motivo) != 0)
			return -1;
		m->stock[0][EE_RESOURCE_FOOD] = comida;
		(void)pulsa_tecla(g, '1');
		if (ee_sk_queue_count(m, 0) != cola + 1 || g->aviso_error)
			return -1;
		m->entities[m->capital[0]].selected = 0;
		m->entities[objetivo].selected = 1;
	}

	/* el boton de investigacion abre el panel y el aspa lo cierra */
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, geo.boton_investiga.x + 3,
		geo.boton_investiga.y + 3, w, h, 0);
	if (!g->modo_investigacion || !hud_bloquea_raton(g, geo.investigacion.x + 5,
		geo.investigacion.y + 5, w, h))
		return -1;
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, geo.cerrar.x + 3, geo.cerrar.y + 3, w, h, 0);
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, w / 2, h / 2, w, h);
	if (g->modo_investigacion)
		return -1;
	/* Esc cancela la construccion antes de salir */
	(void)pulsa_tecla(g, 'z');
	if (!g->modo_construccion || pulsa_tecla(g, EE_PLAY_TECLA_ESC) || g->modo_construccion ||
		!pulsa_tecla(g, EE_PLAY_TECLA_ESC))
		return -1;

	/* muralla: apretar empieza el trazo, soltar lo coloca y el modo sigue */
	if (m->economy && ee_economy_get(m->economy, EE_SK_WALL_ID)) {
		size_t antes, despues, k;
		int dx = w / 6;

		/* en un mapa estrecho, los dos extremos tienen que caer dentro */
		while (dx > 8 && (desproyecta_terreno(g, w / 2 - dx, h / 2, w, h, &x, &y) != 0 ||
			desproyecta_terreno(g, w / 2 + dx, h / 2, w, h, &x, &y) != 0))
			dx -= 8;
		m->epoch[0] = 2;
		/* se prueba el raton: en algunos mapas el centro de la vista es mar */
		m->relieve = NULL;
		ee_sk_set_ground(m, NULL, NULL);
		m->stock[0][EE_RESOURCE_STONE] = 5000.0f;
		for (k = 0; k < m->n_sources; k++)
			m->sources[k].remaining = 0.0f;
		(void)pulsa_tecla(g, 'n');
		if (g->modo_construccion != EE_SK_WALL_ID)
			return -1;
		for (antes = 0, k = 0; k < m->n_entities; k++)
			antes += m->entities[k].alive && m->entities[k].muro;
		raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, w / 2 - dx, h / 2, w, h, 0);
		raton_mueve(g, w / 2 + dx, h / 2, w, h);
		if (!g->traza_muro)
			return -1;
		raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, w / 2 + dx, h / 2, w, h);
		for (despues = 0, k = 0; k < m->n_entities; k++)
			despues += m->entities[k].alive && m->entities[k].muro;
		if (g->traza_muro || g->modo_construccion != EE_SK_WALL_ID || g->aviso_error ||
			despues < antes + 2)
			return -1;
		raton_pulsa(g, EE_PLAY_BOTON_DERECHO, w / 2, h / 2, w, h, 0);
		if (g->modo_construccion)
			return -1;
	}

	prepara_escaramuza(g, 0);
	if (comprueba_paginas(g, objetivo) != 0) {
		ee_warn("fallan las paginas de la tarjeta de ordenes");
		return -1;
	}
	g->raton_dentro = 0;
	g->aviso_ms = 0;
	g->aviso[0] = '\0';
	prepara_escaramuza(g, 0);
	return 0;
}

/* ------------------------------------------------------------- controles */

/* Unidad propia de pie en el pixel (px, py) de la ventana. */
static int unidad_en_pixel(play_game *g, uint32_t tipo, int px, int py)
{
	float x, y;

	if (desproyecta_terreno(g, px, py, g->width, g->height, &x, &y) != 0)
		return -1;
	return ee_sk_spawn(&g->skirmish, tipo, 0, x, y);
}

/* El puntero anuncia lo que haria el clic derecho. */
static int comprueba_punteros(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	int w = g->width, h = g->height, mx = w / 2, my = h / 2, obrero, enemigo, casa, x, y, k;
	ee_image img;
	size_t i;

#define PUNTERO_ES(cual) do { \
	int sale = puntero_que_toca(g, w, h); \
	if (sale != (cual)) { \
		fprintf(stderr, "  punteros (linea %d): sale el %d y no el %d\n", __LINE__, sale, cual); \
		return -1; \
	} \
} while (0)
	for (k = 0; k < PUNTEROS; k++) { /* estan todos, y con su transparente */
		if ((!g->assets_open || puntero_imagen(&g->assets, k, 2, &img, &x, &y) != 0) &&
			(!g->also_open || puntero_imagen(&g->also, k, 2, &img, &x, &y) != 0)) {
			if (g->assets_open)
				return -1;
			continue;
		}
		if (img.width != 64 || img.px[(63 * 64 + 1) * 4 + 3] != 0 || x >= 64 || y >= 64)
			return -1;
		ee_image_free(&img);
	}
	m->entities[m->capital[0]].alive = m->entities[m->capital[1]].alive = 0;
	for (i = 0; i < m->n_sources; i++)
		m->sources[i].remaining = 0.0f;
	obrero = unidad_en_pixel(g, EE_SK_CITIZEN_ID, mx - 160, my);
	enemigo = unidad_en_pixel(g, 20, mx, my);
	if (obrero < 0 || enemigo < 0)
		return -1;
	m->entities[enemigo].team = 1;
	proyecta_entidad(g, &m->entities[enemigo], w, h, &x, &y);
	raton_mueve(g, x, y, w, h);
	PUNTERO_ES(PUNTERO_NORMAL); /* nadie elegido */
	m->entities[obrero].selected = 1;
	PUNTERO_ES(ee_sk_can_hit(m, &m->entities[obrero], &m->entities[enemigo]) ? PUNTERO_ATACA : PUNTERO_NO);
	g->modo_marcha = EE_SK_MODO_PATRULLA;
	PUNTERO_ES(PUNTERO_PATRULLA);
	g->modo_marcha = 0;
	g->modo_construccion = EE_SK_HOUSE_ID;
	PUNTERO_ES(PUNTERO_CONSTRUYE);
	g->modo_construccion = 0;
	raton_mueve(g, w - 4, h - 4, w, h); /* encima de un panel, o del suelo */
	if (hud_bloquea_raton(g, w - 4, h - 4, w, h))
		PUNTERO_ES(PUNTERO_NORMAL);
	/* una casa: herida se repara, entera no hace nada */
	m->entities[enemigo].alive = 0;
	casa = unidad_en_pixel(g, EE_SK_HOUSE_ID, mx, my);
	if (casa < 0)
		return -1;
	m->entities[casa].under_construction = 0;
	proyecta_entidad(g, &m->entities[casa], w, h, &x, &y);
	raton_mueve(g, x, y, w, h);
	PUNTERO_ES(PUNTERO_NORMAL);
	m->entities[casa].hp *= 0.5f;
	PUNTERO_ES(PUNTERO_CONSTRUYE);
	m->entities[casa].alive = 0;
	/* un recurso, para quien lo recoge y para quien no */
	for (i = 0; i < g->n_resources && i < m->n_sources; i++) {
		m->sources[i].remaining = 100.0f;
		g->center_x = m->sources[i].x;
		g->center_y = m->sources[i].y;
		proyecta_xy(g, m->sources[i].x, m->sources[i].y,
			altura_xy(&g->terrain, m->sources[i].x, m->sources[i].y) + 0.04f, w, h, &x, &y);
		if (ee_economy_can_gather(ee_economy_get(&g->economy, EE_SK_CITIZEN_ID),
			ee_economy_get(&g->economy, m->sources[i].object_id), m->epoch[0]) &&
			!hud_bloquea_raton(g, x, y, w, h) && recurso_cercano(g, x, y, w, h) == (int)i) {
			raton_mueve(g, x, y, w, h);
			if (entidad_bajo_raton(g, w, h) < 0)
				break;
		}
		m->sources[i].remaining = 0.0f;
	}
	if (i < g->n_resources && i < m->n_sources) {
		PUNTERO_ES(PUNTERO_RECOGE);
		m->entities[obrero].type_id = 20;
		PUNTERO_ES(PUNTERO_NORMAL);
	}
#undef PUNTERO_ES
	return 0;
}

/* Recuadro de seleccion y doble clic. */
static int comprueba_seleccion(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	int w = g->width, h = g->height, mx = w / 2, my = h / 2, u[6], x[6], y[6], i, x0, y0, x1, y1;

	m->entities[m->capital[0]].alive = 0; /* en algun mapa cae debajo de los clics */
	/* dos ciudadanos y dos soldados juntos, y uno de cada a la izquierda */
	u[0] = unidad_en_pixel(g, EE_SK_CITIZEN_ID, mx - 40, my);
	u[1] = unidad_en_pixel(g, EE_SK_CITIZEN_ID, mx, my);
	u[2] = unidad_en_pixel(g, 20, mx + 40, my);
	u[3] = unidad_en_pixel(g, 20, mx + 80, my);
	u[4] = unidad_en_pixel(g, 20, mx - 120, my);
	u[5] = unidad_en_pixel(g, EE_SK_CITIZEN_ID, mx - 160, my);
	for (i = 0; i < 6; i++) {

		if (u[i] < 0)
			return -1;
		proyecta_entidad(g, &m->entities[u[i]], w, h, &x[i], &y[i]);
	}
	for (y0 = y1 = y[0], i = 1; i < 6; i++) { /* el suelo puede no ser llano */
		y0 = y[i] < y0 ? y[i] : y0;
		y1 = y[i] > y1 ? y[i] : y1;
	}
	y0 -= 10;
	y1 += 10;
#define ELEGIDAS(a, b, c, d, e, f) (m->entities[u[0]].selected == (a) && \
	m->entities[u[1]].selected == (b) && m->entities[u[2]].selected == (c) && \
	m->entities[u[3]].selected == (d) && m->entities[u[4]].selected == (e) && \
	m->entities[u[5]].selected == (f))
	/* de abajo a la derecha hacia arriba: solo los soldados */
	x0 = x[3] + 25;
	x1 = x[0] - 20;
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, x0, y1, w, h, 0);
	raton_mueve(g, x0 - 3, y1 - 3, w, h);
	if (g->recuadro != EE_PLAY_RECUADRO_APRETADO)
		return -1;
	raton_mueve(g, x1, y0, w, h);
	if (g->recuadro != EE_PLAY_RECUADRO_ABIERTO)
		return -1;
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, x1, y0, w, h);
	if (g->recuadro || !ELEGIDAS(0, 0, 1, 1, 0, 0))
		return -1;
	/* sin soldados dentro entran los ciudadanos; con Mayus, se suman */
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, x[0] - 20, y0, w, h, 1);
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, x[1] + 20, y1, w, h);
	if (!ELEGIDAS(1, 1, 1, 1, 0, 0))
		return -1;
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, x[0] - 20, y0, w, h, 0);
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, x[1] + 20, y1, w, h);
	if (!ELEGIDAS(1, 1, 0, 0, 0, 0))
		return -1;
	/* un clic elige a uno; dos seguidos, a todos los suyos; con calma, a uno */
	for (i = 0; i < 3; i++) {
		g->reloj_ms += 1000;
		raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, x[2], y[2], w, h, 0);
		raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, x[2], y[2], w, h);
		if (!ELEGIDAS(0, 0, 1, 0, 0, 0))
			return -1;
		g->reloj_ms += i == 1 ? 1000 : 200;
		raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, x[2], y[2], w, h, 0);
		raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, x[2], y[2], w, h);
		if (!ELEGIDAS(0, 0, 1, i != 1, i != 1, 0))
			return -1;
	}
#undef ELEGIDAS
	return 0;
}

/* La casilla y la tecla del comportamiento, y un soldado que recibe el clic sobre un recurso. */
static int comprueba_actitud_con_raton(play_game *g)
{
	static const int ventanas[][2] = { { 640, 480 }, { 800, 600 }, { 1280, 720 }, { 1920, 1080 } };
	ee_sk_match *m = &g->skirmish;
	int w = g->width, h = g->height, s, x, y;
	size_t k;
	hud_geo geo;
	hud_zona z;

	m->entities[m->capital[0]].alive = 0;
	s = unidad_en_pixel(g, 20, w / 2 - 80, h / 2);
	if (s < 0 || hud_zona_actitud(g, w, h, &z))
		return -1;
	m->entities[s].selected = 1;
	for (k = 0; k < sizeof ventanas / sizeof ventanas[0]; k++)
		if (!hud_zona_actitud(g, ventanas[k][0], ventanas[k][1], &z) ||
			!hud_geometria(g, ventanas[k][0], ventanas[k][1], &geo) ||
			z.x < geo.seleccion.x + geo.seleccion.w / 3 ||
			z.x + z.w > geo.seleccion.x + geo.seleccion.w || z.y < geo.seleccion.y)
			return -1;
	(void)hud_zona_actitud(g, w, h, &z);
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, z.x + 3, z.y + 3, w, h, 0);
	if (m->entities[s].actitud != EE_SK_DEFIENDE || !hud_ficha(g, w, h, &z))
		return -1;
	(void)pulsa_tecla(g, 'o');
	if (m->entities[s].actitud != EE_SK_MANTIENE)
		return -1;
	(void)hud_zona_actitud(g, w, h, &z);
	raton_pulsa(g, EE_PLAY_BOTON_DERECHO, z.x + 3, z.y + 3, w, h, 0);
	if (m->entities[s].actitud != EE_SK_DEFIENDE || !m->entities[s].selected)
		return -1;
	/* un ciudadano no la tiene */
	m->entities[s].selected = 0;
	k = (size_t)unidad_en_pixel(g, EE_SK_CITIZEN_ID, w / 2 + 60, h / 2);
	m->entities[k].selected = 1;
	if (hud_actitud(g) != -1)
		return -1;
	/* clic derecho en un arbol: el ciudadano recoge y el soldado va */
	if (!g->has_economy || !m->n_sources)
		return 0;
	m->entities[s].selected = 1;
	for (k = 0; k < m->n_sources; k++) {
		if (m->sources[k].resource_type != EE_RESOURCE_WOOD)
			continue;
		g->center_x = m->sources[k].x;
		g->center_y = m->sources[k].y;
		proyecta_xy(g, g->center_x, g->center_y, altura_xy(&g->terrain, g->center_x, g->center_y) +
			0.04f, w, h, &x, &y);
		if (recurso_cercano(g, x, y, w, h) != (int)k)
			continue;
		ordena_escaramuza(g, x, y, w, h);
		return m->entities[s].state == EE_SK_MOVE ? 0 : -1;
	}
	return 0;
}

/* Un clic en una fuente del mapa la ensena en el panel y no da ordenes; se olvida al elegir algo
 * propio, con otro clic en el vacio y al agotarse, y bajo la niebla no dice cuanto queda. */
static int comprueba_fuente_elegida(play_game *g)
{
	static const int ventanas[][2] = { { 640, 480 }, { 800, 600 }, { 1280, 720 }, { 1920, 1080 } };
	ee_sk_match *m = &g->skirmish;
	int w = g->width, h = g->height, fuente = -1, x = 0, y = 0, u;
	size_t i, k;
	hud_zona z;

	for (i = 0; i < g->n_resources && fuente < 0; i++) {
		if (m->sources[i].dueno >= 0 || recurso_agotado(g, (int)i))
			continue;
		g->center_x = m->sources[i].x;
		g->center_y = m->sources[i].y;
		proyecta_xy(g, m->sources[i].x, m->sources[i].y,
			altura_xy(&g->terrain, m->sources[i].x, m->sources[i].y) + 0.04f, w, h, &x, &y);
		if (x < 0 || y < 0 || x >= w || y >= h || hud_bloquea_raton(g, x, y, w, h) ||
			recurso_cercano(g, x, y, w, h) != (int)i)
			continue;
		raton_mueve(g, x, y, w, h);
		if (entidad_bajo_raton(g, w, h) < 0)
			fuente = (int)i;
	}
	if (fuente < 0) /* hay mapas sin fuentes */
		return m->n_sources ? -1 : 0;
#define CLIC(cx, cy) (raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, cx, cy, w, h, 0), \
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, cx, cy, w, h))
	CLIC(x, y);
	if (recurso_elegido(g) != fuente)
		return -1;
	/* la ficha, con el raton quieto, y el panel, que caben */
	g->reloj_ms += 400;
	if (recurso_bajo_raton(g, w, h) != fuente || !hud_ficha(g, w, h, &z))
		return -1;
	for (k = 0; k < sizeof ventanas / sizeof ventanas[0]; k++) {
		ee_framebuffer fb;

		if (ee_fb_init(&fb, ventanas[k][0], ventanas[k][1]) != 0)
			return -1;
		pinta_fotograma(g, &fb);
		ee_fb_free(&fb);
	}
	/* algo propio la quita, y no vuelve */
	u = m->capital[0];
	m->entities[u].selected = 1;
	avanza_escaramuza(g, 0.1f);
	m->entities[u].selected = 0;
	if (recurso_elegido(g) != -1)
		return -1;
	/* agotada, se olvida y ya no recibe el clic */
	CLIC(x, y);
	if (recurso_elegido(g) != fuente)
		return -1;
	m->sources[fuente].remaining = 0.0f;
	if (recurso_elegido(g) != -1 || recurso_cercano(g, x, y, w, h) == fuente)
		return -1;
#undef CLIC
	return 0;
}

/* La barra de recursos dice cuantos hay en cada uno, vayan, trabajen o vuelvan cargados. */
static int comprueba_recogen(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	int fuente = -1, gente, barcos, antes, k, w = g->width, h = g->height, u, recurso;
	size_t i;
	hud_zona z;

	for (i = 0; i < m->n_sources && fuente < 0; i++)
		if (m->sources[i].dueno < 0 && m->sources[i].object_id != EE_FISH_ID &&
			!recurso_agotado(g, (int)i))
			fuente = (int)i;
	u = fuente < 0 ? -1 : ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, m->entities[m->capital[0]].x + 2.0f,
		m->entities[m->capital[0]].y + 2.0f);
	if (u < 0)
		return 0;
	recurso = (int)m->sources[fuente].resource_type;
	hud_recogen(g, recurso, &antes, &barcos);
	m->entities[u].state = EE_SK_GATHER;
	m->entities[u].source = fuente;
	hud_recogen(g, recurso, &gente, &barcos);
	if (gente != antes + 1)
		return -1;
	/* cargado de otra cosa, cuenta en lo que lleva */
	m->entities[u].de_vuelta = 1;
	m->entities[u].carga = 5.0f;
	m->entities[u].carga_tipo = recurso == EE_RESOURCE_GOLD ? EE_RESOURCE_IRON : EE_RESOURCE_GOLD;
	hud_recogen(g, recurso, &gente, &barcos);
	if (gente != antes)
		return -1;
	m->entities[u].alive = 0;
	/* la ficha sale en los seis */
	for (k = 0; k < 6; k++) {
		raton_mueve(g, 20 + 60 * k * h / 600, 20 * h / 600, w, h);
		if (!hud_ficha(g, w, h, &z) || hud_ficha_sin_alt(g, w, h))
			return -1;
		g->reloj_ms += 400;
		if (!hud_ficha_sin_alt(g, w, h))
			return -1;
	}
	raton_mueve(g, w / 2, h / 2, w, h);
	g->reloj_ms += 400;
	return hud_ficha_sin_alt(g, w, h) ? -1 : 0;
}

/* Un clic en algo de otro jugador que se ve ensena de quien es y sus estadisticas, sin elegirlo
 * ni poder mejorarlo; se olvida al caer, al pasar a ser propio o al elegir algo propio. */
static int comprueba_ajeno_elegido(play_game *g)
{
	static const int ventanas[][2] = { { 640, 480 }, { 800, 600 }, { 1280, 720 }, { 1920, 1080 } };
	ee_sk_match *m = &g->skirmish;
	int w = g->width, h = g->height, k, x = 0, y = 0, u, edificio, quien;
	size_t j;

	for (edificio = 0; edificio < 2; edificio++) {
		float cx = m->entities[m->capital[0]].x, cy = m->entities[m->capital[0]].y;

		for (k = 0, u = -1; k < 24 && u < 0; k++) {
			float px = cx + (float)(k % 6 - 3) * 2.0f, py = cy + (float)(k / 6 + 2) * 2.0f;

			if (px < 2.0f || py < 2.0f || px > m->width - 2.0f || py > m->height - 2.0f)
				continue;
			u = ee_sk_spawn(m, edificio ? EE_SK_HOUSE_ID : EE_SK_CITIZEN_ID, 1, px, py);
			if (u < 0)
				continue;
			avanza_escaramuza(g, 0.1f);
			g->center_x = m->entities[u].x;
			g->center_y = m->entities[u].y;
			proyecta_entidad(g, &m->entities[u], w, h, &x, &y);
			raton_mueve(g, x, y, w, h);
			if (!m->entities[u].alive || hud_bloquea_raton(g, x, y, w, h) ||
				entidad_bajo_raton(g, w, h) != u) {
				m->entities[u].alive = 0;
				u = -1;
			}
		}
		if (u < 0)
			continue; /* no hay sitio despejado en este mapa */
#define CLIC(cx, cy) (raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, cx, cy, w, h, 0), \
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, cx, cy, w, h))
		CLIC(x, y);
		if (ajeno_elegido(g) != u || recurso_elegido(g) >= 0 || m->entities[u].selected)
			return -1;
		for (j = 0; j < sizeof ventanas / sizeof ventanas[0]; j++) {
			ee_framebuffer fb;

			if (ee_fb_init(&fb, ventanas[j][0], ventanas[j][1]) != 0)
				return -1;
			pinta_fotograma(g, &fb);
			ee_fb_free(&fb);
		}
		/* sus casillas no son botones */
		for (k = 0; k < w * h; k += 7)
			if (hud_mejora(g, k % w, k / w, w, h, &quien) >= 0)
				return -1;
		m->entities[u].team = 0;
		if (ajeno_elegido(g) != -1)
			return -1;
		m->entities[u].team = 1;
		m->entities[m->capital[0]].selected = 1;
		if (ajeno_elegido(g) != -1)
			return -1;
		m->entities[m->capital[0]].selected = 0;
		if (ajeno_elegido(g) != u)
			return -1;
		m->entities[u].alive = 0;
		avanza_escaramuza(g, 0.1f);
		if (g->ajeno_en != -1)
			return -1;
#undef CLIC
	}
	return 0;
}

/* Grupos de control: Ctrl+cifra guarda y la cifra recupera, salvo con un edificio que
 * entrene seleccionado. */
static int comprueba_grupos(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	int w = g->width, h = g->height, a, b, c, capital = m->capital[0], cola = ee_sk_queue_count(m, 0);
	float x = g->center_x, y = g->center_y;

	a = unidad_en_pixel(g, 20, w / 2 - 60, h / 2);
	b = unidad_en_pixel(g, 20, w / 2 + 60, h / 2);
	c = unidad_en_pixel(g, EE_SK_CITIZEN_ID, w / 2, h / 2 + 40);
	if (a < 0 || b < 0 || c < 0)
		return -1;
	/* sin nada seleccionado no se guarda y un grupo vacio no cambia la seleccion */
	(void)pulsa_tecla(g, EE_PLAY_CON_CTRL + '1');
	if (!g->aviso_error || m->entities[a].grupos)
		return -1;
	m->entities[c].selected = 1;
	(void)pulsa_tecla(g, '1');
	if (!g->aviso_error || !m->entities[c].selected || ee_sk_queue_count(m, 0) != cola)
		return -1;
	m->entities[a].selected = m->entities[b].selected = m->entities[c].selected = 1;
	(void)pulsa_tecla(g, EE_PLAY_CON_CTRL + '1');
	m->entities[a].selected = m->entities[b].selected = 0;
	(void)pulsa_tecla(g, EE_PLAY_CON_CTRL + '0');
	(void)pulsa_tecla(g, '1');
	if (g->aviso_error || !m->entities[a].selected || !m->entities[b].selected ||
		!m->entities[c].selected)
		return -1;
	/* una pulsacion selecciona y lleva la camara */
	g->center_x = g->center_y = 1.0f;
	(void)pulsa_tecla(g, '0');
	if (m->entities[a].selected || !m->entities[c].selected ||
		hypotf(g->center_x - m->entities[c].x, g->center_y - m->entities[c].y) > 0.01f)
		return -1;
	/* espacio: la camara, a lo seleccionado, sea una unidad, varias o un edificio */
	g->center_x = g->center_y = 1.0f;
	(void)pulsa_tecla(g, ' ');
	if (hypotf(g->center_x - m->entities[c].x, g->center_y - m->entities[c].y) > 0.01f)
		return -1;
	m->entities[c].selected = 0;
	m->entities[a].selected = m->entities[b].selected = 1;
	(void)pulsa_tecla(g, ' ');
	if (hypotf(g->center_x - 0.5f * (m->entities[a].x + m->entities[b].x),
		g->center_y - 0.5f * (m->entities[a].y + m->entities[b].y)) > 0.01f)
		return -1;
	m->entities[a].selected = m->entities[b].selected = 0;
	m->entities[capital].selected = 1;
	(void)pulsa_tecla(g, ' ');
	if (hypotf(g->center_x - m->entities[capital].x, g->center_y - m->entities[capital].y) > 0.01f)
		return -1;
	/* con la capital seleccionada, la cifra sin grupo encola y la de un grupo va a el */
	(void)pulsa_tecla(g, '2');
	if (ee_sk_queue_count(m, 0) > cola + 1 || !m->entities[capital].selected)
		return -1;
	cola = ee_sk_queue_count(m, 0);
	(void)pulsa_tecla(g, '1');
	if (ee_sk_queue_count(m, 0) != cola || !m->entities[a].selected || m->entities[capital].selected)
		return -1;
	/* el que muere deja su grupo, y volver a guardarlo lo cambia entero */
	m->entities[a].alive = m->entities[capital].selected = 0;
	(void)pulsa_tecla(g, '1');
	if (m->entities[a].selected || !m->entities[b].selected)
		return -1;
	m->entities[c].selected = 0;
	(void)pulsa_tecla(g, EE_PLAY_CON_CTRL + '1');
	m->entities[c].selected = 1;
	(void)pulsa_tecla(g, '1');
	g->center_x = x;
	g->center_y = y;
	return m->entities[c].selected || !m->entities[b].selected ? -1 : 0;
}

/* La partida avanza lo mismo con fotogramas de 16, 47 o 250 ms. */
static int comprueba_pasos(play_game *g)
{
	static const int cada[3] = { 16, 47, 250 };
	ee_sk_match *m = &g->skirmish;
	int k, ms;

	for (k = 0; k < 3; k++) {
		unsigned long antes_pasos = m->ticks;

		g->resto_ms = 0;
		for (ms = 0; ms < 3000; ms += cada[k])
			avanza_escaramuza(g, 0.001f * (float)cada[k]);
		if (m->ticks - antes_pasos != (unsigned long)(ms / EE_PLAY_PASO_MS))
			return -1;
	}
	g->resto_ms = 0;
	return 0;
}

/* Clic derecho con la capital seleccionada: en el suelo, los ciudadanos nuevos van alli; en
 * la copa de un arbol, lo recogen, y sobre la propia capital se quita. */
static int comprueba_reunion(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	int w = g->width, h = g->height, capital = m->capital[0], nueva, i, sx, sy, vuelta;
	float x, y;

	m->relieve = NULL;
	m->ia_parada = 1;
	if (capital < 0)
		return 0; /* este escenario no trae */
	for (i = 0; i < (int)m->n_entities; i++)
		m->entities[i].selected = i == capital;
	/* un edificio se elige pulsando en cualquier parte de su planta, no solo en el centro */
	g->center_x = m->entities[capital].x;
	g->center_y = m->entities[capital].y;
	for (i = 0; i < 4; i++) {
		ee_sk_footprint f;
		float a = i < 2 ? 0.85f : -0.85f, b = i & 1 ? 0.85f : -0.85f;

		ee_sk_footprint_of(m, &m->entities[capital], &f);
		a *= f.medio_a;
		b *= f.medio_b;
		x = f.x + a * f.eje_x - b * f.eje_y;
		y = f.y + a * f.eje_y + b * f.eje_x;
		proyecta_xy(g, x, y, altura_xy(&g->terrain, x, y), w, h, &sx, &sy);
		m->entities[capital].selected = 0;
		(void)selecciona_escaramuza(g, sx, sy, w, h, 0);
		if (!m->entities[capital].selected)
			return -1;
	}
	x = m->entities[capital].x + 5.0f;
	y = m->entities[capital].y + 1.0f;
	if (ee_sk_order_rally(m, 0, &capital, 1, x, y, -1, 0) != 1 || !m->entities[capital].reunion)
		return -1;
	for (vuelta = 0; vuelta < 2; vuelta++) {
		if (vuelta) {
			int fuente = -1;

			for (i = 0; i < (int)m->n_sources && fuente < 0; i++)
				if (m->sources[i].resource_type == EE_RESOURCE_WOOD &&
					m->sources[i].remaining > 0.0f)
					fuente = i;
			if (fuente < 0)
				break;
			/* el raton mira los recursos del mapa: en lo alto del primer arbol */
			for (i = 0; i < (int)g->n_resources; i++)
				if (g->resources[i].resource_type == EE_RESOURCE_WOOD)
					break;
			if (i < (int)g->n_resources) {
				g->resources[i].remaining = g->resources[i].initial;
				g->center_x = g->resources[i].x;
				g->center_y = g->resources[i].y;
				proyecta_xy(g, g->center_x, g->center_y, altura_xy(&g->terrain, g->center_x,
					g->center_y) + 0.8f, w, h, &sx, &sy);
				if (recurso_cercano(g, sx, sy, w, h) < 0)
					return -1;
			}
			if (ee_sk_order_rally(m, 0, &capital, 1, 0.0f, 0.0f, fuente, 0) != 1)
				return -1;
		}
		m->stock[0][EE_RESOURCE_FOOD] = 10000.0f;
		nueva = -1;
		if (ee_sk_queue(m, 0, EE_SK_CITIZEN_ID) != 0)
			return -1;
		for (i = 0; i < 3000 && ee_sk_queue_count(m, 0) > 0; i++)
			ee_sk_update(m, 0.1f);
		for (i = 0; i < (int)m->n_entities; i++)
			if (m->entities[i].alive && m->entities[i].team == 0 && !m->entities[i].building &&
				(vuelta ? m->entities[i].state == EE_SK_GATHER :
				m->entities[i].state == EE_SK_MOVE &&
				hypotf(m->entities[i].goal_x - x, m->entities[i].goal_y - y) < 1.0f))
				nueva = i;
		if (nueva < 0)
			return -1;
	}
	if (ee_sk_order_rally(m, 0, &capital, 1, x, y, -1, 1) != 1 || m->entities[capital].reunion)
		return -1;
	return 0;
}

/* Clic derecho en el minimapa, siguiente ciudadano parado y aviso de ataque. */
static int comprueba_avisos(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	int w = g->width, h = g->height, a, b, soldado, rival, i, px, py;
	float lejos = 3.0f;
	hud_geo geo;

	/* sin barrera de agua: se prueba la orden, no el camino */
	m->relieve = NULL;
	a = unidad_en_pixel(g, EE_SK_CITIZEN_ID, w / 2 - 60, h / 2);
	b = unidad_en_pixel(g, EE_SK_CITIZEN_ID, w / 2 + 60, h / 2);
	soldado = unidad_en_pixel(g, 20, w / 2, h / 2 + 40);
	if (a < 0 || b < 0 || soldado < 0 || !hud_geometria(g, w, h, &geo))
		return -1;
	/* D los recorre y salta a los que trabajan */
	m->entities[soldado].selected = 1;
	(void)pulsa_tecla(g, 'd');
	i = m->entities[a].selected ? b : a;
	if (m->entities[soldado].selected || m->entities[a].selected == m->entities[b].selected)
		return -1;
	(void)pulsa_tecla(g, 'd');
	if (!m->entities[i].selected || m->entities[a].selected == m->entities[b].selected ||
		hypotf(g->center_x - m->entities[i].x, g->center_y - m->entities[i].y) > 0.01f)
		return -1;
	/* clic derecho en el minimapa: va, y ni la camara ni la seleccion cambian */
	px = geo.mapa.x + geo.mapa.w / 4;
	py = geo.mapa.y + geo.mapa.h / 4;
	raton_pulsa(g, EE_PLAY_BOTON_DERECHO, px, py, w, h, 0);
	raton_suelta(g, EE_PLAY_BOTON_DERECHO, px, py, w, h);
	if (m->entities[i].state != EE_SK_MOVE || !m->entities[i].selected ||
		fabsf(m->entities[i].goal_x - 0.25f * m->width) > 2.0f * m->width / (float)geo.mapa.w ||
		fabsf(m->entities[i].goal_y - 0.75f * m->height) > 2.0f * m->height / (float)geo.mapa.h ||
		hypotf(g->center_x - m->entities[i].x, g->center_y - m->entities[i].y) > 0.01f)
		return -1;
	(void)pulsa_tecla(g, 'd');
	(void)pulsa_tecla(g, 'd');
	if (m->entities[i].selected)
		return -1;
	m->entities[a].state = m->entities[b].state = EE_SK_MOVE;
	(void)pulsa_tecla(g, 'd');
	if (!strstr(g->aviso, "parado") || g->aviso_ms <= 0)
		return -1;

	/* un golpe fuera de la vista avisa, no se repite enseguida, y Espacio va alli */
	m->entities[a].alive = m->entities[b].alive = 0;
	g->aviso_ms = 0;
	g->center_x = m->width - 1.0f;
	g->center_y = m->height - 1.0f;
	m->entities[soldado].x = m->entities[soldado].goal_x = lejos;
	m->entities[soldado].y = m->entities[soldado].goal_y = lejos;
	rival = ee_sk_spawn(m, 20, 1, lejos + 0.5f, lejos);
	if (rival < 0)
		return -1;
	m->entities[soldado].hp = m->entities[soldado].max_hp = 1.0e6f;
	m->entities[rival].hp = m->entities[rival].max_hp = 1.0e6f;
	for (i = 0; i < 100 && !m->golpes[0]; i++)
		avanza_escaramuza(g, 0.1f);
	if (!m->golpes[0] || g->ataque_ms <= 0 || g->aviso_ms <= 0 || !g->aviso_error || strncmp(g->aviso, "Atacan: ", 8))
		return -1;
	g->aviso_ms = 0;
	for (i = 0; i < 50; i++)
		avanza_escaramuza(g, 0.1f);
	if (g->aviso_ms > 0)
		return -1;
	for (i = 0; i < (int)m->n_entities; i++)
		m->entities[i].selected = 0;
	(void)pulsa_tecla(g, ' ');
	if (hypotf(g->center_x - lejos, g->center_y - lejos) > 1.0f)
		return -1;
	/* y a la vista no hace falta avisar */
	for (i = 0; i < 150; i++)
		avanza_escaramuza(g, 0.1f);
	return g->aviso_ms > 0 ? -1 : 0;
}

/* Supr y el clic derecho cancelan y devuelven, y el clic derecho sobre un edificio propio
 * danado manda repararlo. */
static int comprueba_cancelar_con_raton(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	int w = g->width, h = g->height, obrero, casa, px, py;
	float antes[7], x, y;
	uint32_t tech = 0;
	hud_geo geo;
	hud_zona z;
	size_t i;

	m->relieve = NULL;
	for (i = 0; i < 7; i++)
		m->stock[0][i] = 5000.0f;
	for (i = 0; i < m->n_sources; i++)
		m->sources[i].remaining = 0.0f;
	/* la cola: la casilla con el boton derecho y Supr */
	m->entities[m->capital[0]].selected = 1;
	memcpy(antes, m->stock[0], sizeof antes);
	(void)pulsa_tecla(g, '1');
	(void)pulsa_tecla(g, '1');
	if (ee_sk_queue_count(m, 0) != 2 || !hud_geometria(g, w, h, &geo) || !hud_zona_casilla(&geo, 0, &z))
		return -1;
	raton_pulsa(g, EE_PLAY_BOTON_DERECHO, z.x + z.w / 2, z.y + z.h / 2, w, h, 0);
	if (ee_sk_queue_count(m, 0) != 1 || strncmp(g->aviso, "Cancelado: ", 11))
		return -1;
	(void)pulsa_tecla(g, EE_PLAY_TECLA_SUPR);
	if (ee_sk_queue_count(m, 0) || memcmp(antes, m->stock[0], sizeof antes))
		return -1;
	(void)pulsa_tecla(g, EE_PLAY_TECLA_SUPR); /* no queda nada */
	if (!g->aviso_error)
		return -1;
	/* la epoca: E la empieza y no la cancela; el derecho en su casilla y Supr, si */
	(void)pulsa_tecla(g, 'e');
	if (m->avance[0].en_curso || !g->aviso_error || !strstr(g->aviso, "2 edificios"))
		return -1;
	m->edificios_nuevos[0] = 2;
	if (!hud_geometria(g, w, h, &geo) || !hud_zona_casilla(&geo, EE_PLAY_CASILLA_EPOCA, &z))
		return -1;
	for (i = 0; i < 2; i++) {
		(void)pulsa_tecla(g, 'e');
		(void)pulsa_tecla(g, 'e');
		if (!m->avance[0].en_curso || !g->aviso_error)
			return -1;
		if (i)
			(void)pulsa_tecla(g, EE_PLAY_TECLA_SUPR);
		else
			raton_pulsa(g, EE_PLAY_BOTON_DERECHO, z.x + z.w / 2, z.y + z.h / 2, w, h, 0);
		if (m->avance[0].en_curso || g->aviso_error ||
			memcmp(antes, m->stock[0], sizeof antes))
			return -1;
	}
	/* una obra seleccionada */
	obrero = unidad_en_pixel(g, EE_SK_CITIZEN_ID, w / 2 - 90, h / 2);
	if (obrero < 0 || desproyecta_terreno(g, w / 2, h / 2, w, h, &x, &y) != 0)
		return -1;
	m->entities[m->capital[0]].x = m->entities[m->capital[0]].x < 0.5f * m->width ? 5.0f :
		m->width - 5.0f; /* que no caiga en medio */
	m->entities[m->capital[0]].y = 5.0f;
	ee_sk_snap_site(m, EE_SK_HOUSE_ID, &x, &y);
	casa = ee_sk_order_build(m, 0, &obrero, 1, EE_SK_HOUSE_ID, x, y);
	if (casa < 0)
		return -1;
	proyecta_entidad(g, &m->entities[casa], w, h, &px, &py);
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, px, py, w, h, 0);
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, px, py, w, h);
	if (!m->entities[casa].selected)
		return -1;
	(void)pulsa_tecla(g, EE_PLAY_TECLA_SUPR);
	if (m->entities[casa].alive || memcmp(antes, m->stock[0], sizeof antes) || g->aviso_error)
		return -1;
	/* reparar */
	casa = ee_sk_spawn(m, EE_SK_HOUSE_ID, 0, x, y);
	if (casa < 0)
		return -1;
	m->entities[casa].hp *= 0.5f;
	m->entities[obrero].selected = 1;
	raton_pulsa(g, EE_PLAY_BOTON_DERECHO, px, py, w, h, 0);
	if (m->entities[obrero].state != EE_SK_REPAIR || m->entities[obrero].build_site != casa)
		return -1;
	/* una investigacion: se encola con clic en su fila y se quita con el derecho */
	if (!m->techtree)
		return 0;
	m->epoch[0] = 7;
	if (ee_sk_spawn(m, EE_SK_HOSPITAL_ID, 0, 0.5f * m->width, m->height - 6.0f) < 0)
		return -1;
	(void)pulsa_tecla(g, 'i');
	if (!g->modo_investigacion || !hud_geometria(g, w, h, &geo))
		return -1;
	px = geo.investigacion.x + geo.investigacion.w / 2;
	for (py = geo.investigacion.y; !m->research_len[0] &&
		py < geo.investigacion.y + geo.investigacion.h; py++) {
		int cerrar;

		if (hud_punto_investigacion(g, px, py, w, h, &tech, &cerrar) && tech && !cerrar &&
			ee_sk_research_state(m, 0, tech) == EE_SK_TECH_OK)
			raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, px, py, w, h, 0);
	}
	if (m->research_len[0] != 1)
		return -1;
	raton_pulsa(g, EE_PLAY_BOTON_DERECHO, px, py - 1, w, h, 0);
	if (m->research_len[0] || !g->modo_investigacion || memcmp(antes, m->stock[0], sizeof antes))
		return -1;
	/* pestanas, paginas y cola, con el raton */
	{
		int cual, pieza, vistas = 0, x, y, antes_grupo = -1;

		for (y = geo.investigacion.y; y < geo.investigacion.y + geo.investigacion.h; y += 2)
			for (x = geo.investigacion.x; x < geo.investigacion.x + geo.investigacion.w; x += 2) {
				pieza = hud_pieza_investigacion(g, x, y, w, h, &cual);
				if (pieza == INV_NADA)
					return -1;
				if (pieza == INV_GRUPO && cual != antes_grupo) {
					uint32_t ids[EE_HUD_OFERTAS];
					size_t n;

					raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, x, y, w, h, 0);
					n = hud_lista_investigacion(g, ids, EE_HUD_OFERTAS);
					if (g->investigacion_grupo != cual || g->investigacion_pagina || !n)
						return -1;
					antes_grupo = cual;
					vistas |= 1 << cual;
				}
				if (pieza == INV_PAGINA && cual == 1 && !(vistas & 1 << TEC_GRUPOS)) {
					(void)pulsa_tecla(g, EE_PLAY_TECLA_TAB); /* de la ultima a la primera */
					if (g->investigacion_grupo != TEC_TODAS)
						return -1;
					raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, x, y, w, h, 0);
					if (g->investigacion_pagina != 1)
						return -1;
					vistas |= 1 << TEC_GRUPOS;
				}
			}
		if (vistas != (1 << (TEC_GRUPOS + 1)) - 1)
			return -1;
		accion_investigacion(g, tech, g->aviso, sizeof g->aviso);
		if (m->research_len[0] != 1)
			return -1;
		for (y = geo.investigacion.y; m->research_len[0] && y < geo.cerrar.y + 60; y += 4)
			for (x = geo.investigacion.x; m->research_len[0] && x < geo.cerrar.x; x += 4)
				if (hud_pieza_investigacion(g, x, y, w, h, &cual) == INV_COLA)
					raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, x, y, w, h, 0);
		if (m->research_len[0] || memcmp(antes, m->stock[0], sizeof antes))
			return -1;
		g->investigacion_grupo = TEC_TODAS;
	}
	(void)accion_casilla(g, EE_PLAY_CASILLA_INVESTIGA, g->aviso, sizeof g->aviso);
	return 0;
}

/* W y Ctrl con el boton derecho avanzan atacando, Y patrulla, y valen tambien en el
 * minimapa. */
static int comprueba_marchas_con_raton(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	int w = g->width, h = g->height, s, px, py;
	const ee_sk_entity *e;
	hud_geo geo;
	size_t i;

	for (i = 0; i < m->n_sources; i++) /* en algun mapa hay una debajo de los clics */
		m->sources[i].remaining = 0.0f;
	m->entities[m->capital[0]].alive = 0;
	m->entities[m->capital[1]].alive = 0;
	(void)pulsa_tecla(g, 'w'); /* sin nadie seleccionado avisa */
	if (g->modo_marcha || !g->aviso_error)
		return -1;
	s = unidad_en_pixel(g, 20, w / 2 - 80, h / 2);
	if (s < 0 || !hud_geometria(g, w, h, &geo))
		return -1;
	e = &m->entities[s];
	m->entities[s].selected = 1;
	raton_pulsa(g, EE_PLAY_BOTON_DERECHO, w / 2 + 40, h / 2, w, h, EE_PLAY_RATON_CTRL);
	if (e->state != EE_SK_MOVE || e->modo != EE_SK_MODO_ATACA)
		return -1;
	raton_pulsa(g, EE_PLAY_BOTON_DERECHO, w / 2 + 40, h / 2, w, h, 0);
	if (e->state != EE_SK_MOVE || e->modo != EE_SK_MODO_DERECHO)
		return -1;
	(void)pulsa_tecla(g, 'w');
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, w / 2 + 20, h / 2, w, h, 0);
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, w / 2 + 20, h / 2, w, h);
	if (e->modo != EE_SK_MODO_ATACA || !e->selected || g->modo_marcha)
		return -1;
	/* los botones hacen lo mismo que las teclas, a todos los tamanos */
	{
		static const int ventanas[][2] = { { 640, 480 }, { 1280, 720 }, { 1920, 1080 }, { 0, 0 } };
		static const int modos[TROPA_BOTONES] = { EE_SK_MODO_ATACA, EE_SK_MODO_PATRULLA,
			EE_SK_MODO_ESCOLTA, 0 };
		int v, k, otro, an, al;
		hud_zona z;

		for (v = 0; v < 4; v++)
			for (k = 0; k < TROPA_BOTONES; k++) {
				an = ventanas[v][0] ? ventanas[v][0] : w;
				al = ventanas[v][1] ? ventanas[v][1] : h;
				if (!hud_geometria(g, an, al, &geo) || !hud_zona_tropa(&geo, k, &z) || z.y < 0 ||
					!hud_bloquea_raton(g, z.x + 2, z.y + 2, an, al))
					return -1;
				raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, z.x + 2, z.y + 2, an, al, 0);
				raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, z.x + 2, z.y + 2, an, al);
				if (g->modo_marcha != modos[k] || !e->selected)
					return -1;
			}
		/* escoltar: en el suelo no vale; en otra unidad, si */
		(void)pulsa_tecla(g, 's');
		raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, w / 2 + 60, h / 2, w, h, 0);
		raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, w / 2 + 60, h / 2, w, h);
		if (!g->aviso_error || g->modo_marcha || e->modo == EE_SK_MODO_ESCOLTA)
			return -1;
		otro = unidad_en_pixel(g, 20, w / 2 + 60, h / 2);
		e = &m->entities[s];
		(void)pulsa_tecla(g, 's');
		raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, w / 2 + 60, h / 2, w, h, 0);
		raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, w / 2 + 60, h / 2, w, h);
		if (otro < 0 || e->modo != EE_SK_MODO_ESCOLTA || e->escolta != otro + 1 || !e->selected)
			return -1;
		m->entities[otro].alive = 0;
		(void)pulsa_tecla(g, 'w');
		raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, w / 2 + 20, h / 2, w, h, 0);
		raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, w / 2 + 20, h / 2, w, h);
		if (!hud_geometria(g, w, h, &geo))
			return -1;
	}
	/* el derecho y Esc lo dejan sin mandar nada */
	(void)pulsa_tecla(g, 'y');
	raton_pulsa(g, EE_PLAY_BOTON_DERECHO, w / 2 + 20, h / 2, w, h, 0);
	if (g->modo_marcha || e->modo != EE_SK_MODO_ATACA)
		return -1;
	(void)pulsa_tecla(g, 'y');
	if (g->modo_marcha != EE_SK_MODO_PATRULLA || pulsa_tecla(g, EE_PLAY_TECLA_ESC) ||
		g->modo_marcha)
		return -1;
	(void)pulsa_tecla(g, 'y');
	px = geo.mapa.x + geo.mapa.w / 4;
	py = geo.mapa.y + geo.mapa.h / 4;
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, px, py, w, h, 0);
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, px, py, w, h);
	if (e->modo != EE_SK_MODO_PATRULLA || g->arrastra_minimapa ||
		fabsf(e->goal_x - 0.25f * m->width) > 2.0f * m->width / (float)geo.mapa.w)
		return -1;
	raton_pulsa(g, EE_PLAY_BOTON_DERECHO, px, py, w, h, EE_PLAY_RATON_CTRL);
	return e->modo == EE_SK_MODO_ATACA ? 0 : -1;
}

/* Color medio del minimapa de un mapa generado, en tierra y en agua. */
static int color_de_bioma(int bioma, int tierra[3], int agua[3])
{
	ee_mapgen_config config = { 5, 1, 0, EE_MAPGEN_MAR_INTERIOR, 0, { 0 }, 0 };
	hud_zona z = { 0, 0, 64, 64 };
	ee_framebuffer fb;
	ee_scn_terrain t;
	ee_scn mapa;
	int i, j, k, n[2] = { 0, 0 }, rc = -1;

	config.bioma = bioma;
	if (ee_mapgen_crea(&config, &mapa) != 0)
		return -1;
	if (ee_scn_get_terrain(&mapa, &t) == 0 && ee_fb_init(&fb, 64, 64) == 0) {
		hud_terreno(&fb, &z, &t, NULL, 0.0f, 4.0f);
		memset(tierra, 0, 3 * sizeof *tierra);
		memset(agua, 0, 3 * sizeof *agua);
		for (j = 0; j < 64; j++)
			for (i = 0; i < 64; i++) {
				float x = (float)((size_t)i * t.width / 64) + 0.5f;
				float y = (float)((size_t)(63 - j) * t.height / 64) + 0.5f;
				int seco = !(ee_scn_height_at(&t, x, y) < 0.0f);

				for (k = 0; k < 3; k++)
					(seco ? tierra : agua)[k] += fb.color[(j * 64 + i) * 4 + k];
				n[seco]++;
			}
		for (k = 0; k < 3; k++) {
			tierra[k] /= n[1] ? n[1] : 1;
			agua[k] /= n[0] ? n[0] : 1;
		}
		ee_fb_free(&fb);
		rc = n[0] || bioma == EE_MAPGEN_ESPACIO ? 0 : -1;
	}
	ee_scn_free(&mapa);
	return rc;
}

/* La nieve sale clara y sin tono, el desierto, calido, la pradera, verde, el espacio,
 * oscuro, y el agua, azul. */
static int comprueba_colores(play_game *g)
{
	int t[3], a[3];

	(void)g;
	if (color_de_bioma(EE_MAPGEN_TEMPLADO, t, a) != 0 || t[1] <= t[0] || t[1] < t[2] + 15 ||
		a[2] < a[0] + 40)
		return -1;
	if (color_de_bioma(EE_MAPGEN_NIEVE, t, a) != 0 || t[0] < 140 || abs(t[0] - t[1]) > 12 ||
		abs(t[1] - t[2]) > 16 || a[2] < a[0] + 40)
		return -1;
	if (color_de_bioma(EE_MAPGEN_DESIERTO, t, a) != 0 || t[0] < t[1] + 8 || t[1] < t[2] + 8)
		return -1;
	if (color_de_bioma(EE_MAPGEN_ESPACIO, t, a) != 0 || t[1] >= t[0] || t[0] > 110)
		return -1;
	return 0;
}

/* De los 16 puntos de la circunferencia de radio `radio` alrededor de (x, y),
 * en cuantos cambia el fotograma. */
static int puntos_del_aro(play_game *g, const ee_framebuffer *a, const ee_framebuffer *b, float x,
		float y, float radio)
{
	int i, n = 0;

	for (i = 0; i < 16; i++) {
		float px = x + hud_anillo[i][0] * radio, py = y + hud_anillo[i][1] * radio;
		int sx, sy;

		proyecta_xy(g, px, py, altura_xy(&g->terrain, px, py) + 0.03f, a->width, a->height, &sx,
			&sy);
		if (sx < 0 || sy < 0 || sx >= a->width || sy >= a->height)
			continue;
		n += memcmp(a->color + (sy * a->width + sx) * 4, b->color + (sy * a->width + sx) * 4, 4) != 0;
	}
	return n;
}

/* Lo que cambia la altura del suelo alrededor de un punto. */
static float desnivel_en(const play_game *g, float x, float y, float lejos)
{
	float menor = 0.0f, mayor = 0.0f, z;
	int i, j;

	for (j = -2; j <= 2; j++)
		for (i = -2; i <= 2; i++) {
			z = altura_xy(&g->terrain, x + 0.5f * lejos * (float)i, y + 0.5f * lejos * (float)j);
			menor = i == -2 && j == -2 ? z : fminf(menor, z);
			mayor = i == -2 && j == -2 ? z : fmaxf(mayor, z);
		}
	return mayor - menor;
}

/* Una capital se vuelve translucida con una unidad detras, y no con una delante, y entonces se
 * ve la unidad. La camara mira desde y menor. En una cuesta la de detras puede asomar por
 * encima y no estar tapada: si la capital no esta en llano, se lleva a donde lo sea. */
static int comprueba_translucidos(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	int casa = m->capital[0], u, paso, k, rc = 0, w = g->width, h = g->height;
	ee_framebuffer a, b;
	ee_sk_footprint pisa;
	float x, y, lejos, tx, ty, peor, este, casa_x, casa_y;

	if (casa < 0 || !g->use_models || !modelo_entidad(g, &m->entities[casa]))
		return 0;
	x = casa_x = m->entities[casa].x;
	y = casa_y = m->entities[casa].y;
	ee_sk_footprint_of(m, &m->entities[casa], &pisa);
	lejos = fmaxf(pisa.medio_a, pisa.medio_b) + 0.4f;
	peor = desnivel_en(g, x, y, lejos);
	for (ty = 8.0f; ty < m->height - 8.0f && peor > 0.05f; ty += 1.0f)
		for (tx = 8.0f; tx < m->width - 8.0f && peor > 0.05f; tx += 1.0f) {
			este = desnivel_en(g, tx, ty, lejos);
			if (este < peor) {
				peor = este;
				x = tx;
				y = ty;
			}
		}
	m->entities[casa].x = x;
	m->entities[casa].y = y;
	g->center_x = x;
	g->center_y = y;
	g->distance = 10.0f;
	u = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, x, y - lejos);
	if (u < 0 || ee_fb_init(&a, w, h) != 0) {
		rc = -1;
		goto fin;
	}
	if (ee_fb_init(&b, w, h) != 0) {
		ee_fb_free(&a);
		rc = -1;
		goto fin;
	}
	for (paso = 0; paso < 3 && rc == 0; paso++) {
		size_t i, n = 0;

		/* delante, detras, y detras sin nadie */
		m->entities[u].y = paso ? y + lejos : y - lejos;
		m->entities[u].alive = paso < 2;
		for (k = 0; k < 2; k++) {
			m->time += 2.0f;
			render_escaramuza(g, paso == 1 ? &b : &a);
		}
		if (translucido((size_t)casa) != (paso == 1))
			rc = -1;
		if (paso == 2) {
			for (i = 0; i < (size_t)w * (size_t)h * 4; i++)
				n += a.color[i] != b.color[i];
			if (n < 500)
				rc = -1;
		}
	}
	ee_fb_free(&a);
	ee_fb_free(&b);
fin:
	m->entities[casa].x = casa_x;
	m->entities[casa].y = casa_y;
	return rc;
}

/* El area del hospital se ve al seleccionarlo y al elegir donde ponerlo. */
static int comprueba_area_cura(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	ee_framebuffer a, b;
	float x, y, radio;
	int hospital, rc = -1;

	g->distance = EE_PLAY_DISTANCIA_MAX; /* para que quepa entera */
	if (!m->economy || !ee_economy_get(m->economy, EE_SK_HOSPITAL_ID))
		return 0;
	radio = ee_sk_heal_radius(m, 0, EE_SK_HOSPITAL_ID, 1);
	if (!(radio > 1.0f) || ee_sk_heal_radius(m, 0, EE_SK_CITIZEN_ID, 0) > 0.0f ||
		ee_sk_heal_radius(m, 0, EE_SK_BARRACKS_ID, 1) > 0.0f ||
		desproyecta_terreno(g, g->width / 2, g->height / 2, g->width, g->height, &x, &y) != 0)
		return -1;
	if (ee_fb_init(&a, g->width, g->height) != 0)
		return -1;
	if (ee_fb_init(&b, g->width, g->height) != 0) {
		ee_fb_free(&a);
		return -1;
	}
	render_escaramuza(g, &a);
	g->modo_construccion = EE_SK_HOSPITAL_ID;
	g->raton_x = g->width / 2;
	g->raton_y = g->height / 2;
	g->raton_dentro = 1;
	render_escaramuza(g, &b);
	g->modo_construccion = 0;
	g->raton_dentro = 0;
	/* el sitio encaja en la cuadricula, asi que el aro no esta justo en el raton */
	ee_sk_snap_site(m, EE_SK_HOSPITAL_ID, &x, &y);
	if (puntos_del_aro(g, &a, &b, x, y, radio) < 8)
		goto fin;
	hospital = ee_sk_spawn(m, EE_SK_HOSPITAL_ID, 0, x, y);
	if (hospital < 0)
		goto fin;
	render_escaramuza(g, &a);
	m->entities[hospital].selected = 1;
	render_escaramuza(g, &b);
	if (puntos_del_aro(g, &a, &b, x, y, radio) >= 8)
		rc = 0;
fin:
	ee_fb_free(&a);
	ee_fb_free(&b);
	return rc;
}

/* Cada prueba empieza con una partida aislada y la camara cerca, en un sitio donde
 * quepa lo que hay que senalar. */
int comprueba_controles(play_game *g)
{
	static const struct {
		const char *nombre;
		int (*comprueba)(play_game *g);
	} controles[] = {
		{ "recuadro y doble clic", comprueba_seleccion },
		{ "clic en un recurso", comprueba_fuente_elegida },
		{ "punteros del raton", comprueba_punteros },
		{ "cuantos recogen cada recurso", comprueba_recogen },
		{ "clic en algo de otro jugador", comprueba_ajeno_elegido },
		{ "comportamiento", comprueba_actitud_con_raton },
		{ "grupos", comprueba_grupos },
		{ "vista del ejercito", comprueba_ejercito },
		{ "puntos de reunion", comprueba_reunion },
		{ "tarjeta y panel de las colas", comprueba_colas_con_raton },
		{ "casillas de las mejoras", comprueba_mejoras_con_raton },
		{ "pasos iguales", comprueba_pasos },
		{ "minimapa, parados y avisos", comprueba_avisos },
		{ "colores del minimapa", comprueba_colores },
		{ "area del hospital", comprueba_area_cura },
		{ "edificios translucidos", comprueba_translucidos },
		{ "cancelar y reparar", comprueba_cancelar_con_raton },
		{ "marchas", comprueba_marchas_con_raton }
	};
	float cx = g->center_x, cy = g->center_y, distancia = g->distance;
	size_t i;
	int rc = 0;

	for (i = 0; i < sizeof controles / sizeof controles[0]; i++) {
		int mal = partida_aislada(g, 0);
		size_t k;

		/* quedan las capitales: los ciudadanos pueden estar en medio */
		for (k = 0; k < g->skirmish.n_entities; k++)
			if (!g->skirmish.entities[k].building)
				g->skirmish.entities[k].alive = 0;
		g->center_x = 0.5f * (float)g->terrain.width;
		g->center_y = 0.5f * (float)g->terrain.height;
		g->distance = 14.0f;
		g->raton_dentro = 0;
		if (mal || controles[i].comprueba(g) != 0) {
			printf("  control de escaramuza con fallo: %s\n", controles[i].nombre);
			rc = -1;
		}
	}
	g->center_x = cx;
	g->center_y = cy;
	g->distance = distancia;
	g->raton_dentro = 0;
	g->aviso_ms = 0;
	g->aviso[0] = '\0';
	prepara_escaramuza(g, 0);
	if (rc == 0)
		printf("  controles de escaramuza: recuadro, doble clic, grupos, colas, minimapa, "
			"ciudadanos parados, avisos de ataque, colores del terreno, "
			"area del hospital, vista del ejercito, edificios translucidos, cancelar y reparar y marchas ok\n");
	return rc;
}

/* Un fotograma sin ventana: la escena debe dibujarse, el HUD debe dejar texto
 * legible en la barra superior y la vista previa de la obra debe aparecer
 * cuando se esta eligiendo donde colocar un edificio. */
int comprueba_dibujo_escaramuza(play_game *g)
{
	ee_framebuffer fb, fb2;
	size_t i, n, texto = 0, escena = 0, distintos = 0;
	uint32_t ids[EE_SK_ROSTER_MAX];
	int rc = -1;

	if (ee_fb_init(&fb, g->width, g->height) != 0)
		return -1;
	if (ee_fb_init(&fb2, g->width, g->height) != 0) {
		ee_fb_free(&fb);
		return -1;
	}
	ee_render_set_filter(g->use_terrain_textures);
	render_escaramuza(g, &fb);
	for (i = 0; i < (size_t)fb.width * 24; i++) {
		const unsigned char *p = fb.color + i * 4;
		if (p[0] > 200 && p[1] > 200 && p[2] > 200)
			texto++;
	}
	n = (size_t)fb.width * (size_t)fb.height;
	for (i = (size_t)fb.width * 60; i + (size_t)fb.width * 120 < n; i++) {
		const unsigned char *p = fb.color + i * 4;
		if (p[0] != 20 || p[1] != 26 || p[2] != 30)
			escena++;
	}
	/* vista previa: con el modo de construccion y el raton sobre el terreno el
	 * fotograma cambia en la escena (la huella de la obra) */
	if (hud_lista_edificios(g, ids) > 0) {
		g->modo_construccion = ids[0];
		g->raton_x = g->width / 2;
		g->raton_y = g->height / 2;
		g->raton_dentro = 1;
		render_escaramuza(g, &fb2);
		g->modo_construccion = 0;
		g->raton_dentro = 0;
		for (i = (size_t)fb.width * 60; i + (size_t)fb.width * 120 < n; i++)
			if (memcmp(fb.color + i * 4, fb2.color + i * 4, 4) != 0)
				distintos++;
	}
	/* el dibujo es determinista, asi que cualquier diferencia es la vista previa;
	 * en los mapas grandes la camara esta lejos y la huella ocupa pocos pixeles */
	if (texto > 100 && escena > 1000 && distintos > 0)
		rc = 0;
	/* panel de investigacion: abierto, el fotograma cambia en su zona */
	if (g->skirmish.techtree) {
		int x0, y0, cuenta = 0;
		hud_geo geo;
		const hud_zona *z = &geo.investigacion;

		if (!hud_geometria(g, g->width, g->height, &geo))
			goto falla;
		g->modo_investigacion = 1;
		g->investigacion_pagina = 0;
		render_escaramuza(g, &fb2);
		g->modo_investigacion = 0;
		for (y0 = z->y; y0 < z->y + z->h && y0 < fb.height; y0++)
			for (x0 = z->x; x0 < z->x + z->w && x0 < fb.width; x0++) {
				size_t p = ((size_t)y0 * (size_t)fb.width + (size_t)x0) * 4;

				if (memcmp(fb.color + p, fb2.color + p, 4) != 0)
					cuenta++;
			}
		if (cuenta < 500)
			rc = -1;
	}
	goto fin;
falla:
	rc = -1;
fin:
	ee_fb_free(&fb2);
	ee_fb_free(&fb);
	return rc;
}

int comprueba_simulacion(play_game *g)
{
	float x, test_x, test_y;
	int i, j, sx, sy, sx2, sy2;

	reinicia(g);
	proyecta_xy(g, g->center_x, g->center_y,
		altura_xy(&g->terrain, g->center_x, g->center_y),
		g->width, g->height, &sx, &sy);
	if (desproyecta_terreno(g, sx, sy, g->width, g->height, &test_x, &test_y) != 0)
		return -1;
	proyecta_xy(g, test_x, test_y, altura_xy(&g->terrain, test_x, test_y),
		g->width, g->height, &sx2, &sy2);
	if (abs(sx2 - sx) > 1 || abs(sy2 - sy) > 1)
		return -1;
	x = g->units[0].x;
	g->units[0].goal_x = x + 4.0f;
	for (i = EE_PLAY_TEAM; i < EE_PLAY_UNITS; i++)
		g->units[i].hp = 0.0f;
	actualiza(g, 0.1f);
	if (!(g->units[0].x > x))
		return -1;

	reinicia(g);
	proyecta(g, &g->units[0], g->width, g->height, &sx, &sy);
	if (selecciona(g, sx, sy, g->width, g->height, 0) != 0 ||
		!g->units[0].selected)
		return -1;
	for (i = 1; i < EE_PLAY_TEAM; i++)
		if (g->units[i].selected)
			return -1;
	for (i = 0; i < EE_PLAY_TEAM; i++)
		g->units[i].selected = 1;
	ordena_movimiento(g, g->width / 2, g->height / 2, g->width, g->height);
	for (i = 0; i < EE_PLAY_TEAM; i++)
		for (j = i + 1; j < EE_PLAY_TEAM; j++)
			if (fabsf(g->units[i].goal_x - g->units[j].goal_x) < 0.01f &&
				fabsf(g->units[i].goal_y - g->units[j].goal_y) < 0.01f)
				return -1;

	reinicia(g);
	for (i = 1; i < EE_PLAY_UNITS; i++)
		g->units[i].hp = 0.0f;
	g->units[EE_PLAY_TEAM].hp = 100.0f;
	g->units[0].x = g->units[EE_PLAY_TEAM].x;
	g->units[0].y = g->units[EE_PLAY_TEAM].y;
	actualiza(g, 0.1f);
	if (!(g->units[0].hp < 100.0f) || !(g->units[EE_PLAY_TEAM].hp < 100.0f))
		return -1;
	if (g->has_economy && g->n_resources) {
		const ee_economy_object *citizen = ee_economy_get(&g->economy, 32);
		int resource = -1, target;
		float before;
		size_t k;
		int sx, sy;

		reinicia(g);
		for (k = 0; k < g->n_resources; k++) {
			const ee_economy_object *source = ee_economy_get(&g->economy,
				g->resources[k].object_id);
			if (ee_economy_can_gather(citizen, source, g->epoch)) {
				resource = (int)k;
				break;
			}
		}
		if (resource < 0)
			return -1;
		g->units[0].selected = 1;
		g->units[0].x = g->resources[resource].x;
		g->units[0].y = g->resources[resource].y;
		proyecta_xy(g, g->units[0].x, g->units[0].y,
			altura_xy(&g->terrain, g->units[0].x, g->units[0].y) + 0.04f,
			g->width, g->height, &sx, &sy);
		ordena_movimiento(g, sx, sy, g->width, g->height);
		if (g->units[0].gather_target < 0)
			return -1;
		target = g->units[0].gather_target;
		before = g->stock[g->resources[target].resource_type];
		for (j = 0; j < 20 && g->units[0].gather_target >= 0; j++)
			recolecta(g, &g->units[0], 0.1f);
		if (!(g->stock[g->resources[target].resource_type] > before))
			return -1;
	}
	reinicia(g);
	return 0;
}

int comprueba_modelo_ciudadano(play_game *g)
{
	ee_framebuffer fb;
	ee_camera cam;
	play_view v;
	play_unit *u = &g->units[0];
	float z = altura_xy(&g->terrain, u->x, u->y);
	size_t i, n = (size_t)128 * 128;

	if (!modelo_de(g, u->object_id) || ee_fb_init(&fb, 128, 128) != 0)
		return -1;
	ee_fb_clear(&fb, 20, 26, 30);
	cam.target[0] = u->x;
	cam.target[1] = u->y;
	cam.target[2] = z + 0.8f;
	cam.eye[0] = u->x;
	cam.eye[1] = u->y;
	cam.eye[2] = z + 6.0f;
	cam.up[0] = 0.0f;
	cam.up[1] = 1.0f;
	cam.up[2] = 0.0f;
	cam.fov_deg = EE_PLAY_FOV;
	cam.near_plane = 0.1f;
	cam.far_plane = 12.0f;
	vista_de_camara(&cam, &v, 128, 128);
	(void)dibuja_modelo_unidad(g, &fb, &v, u);
	for (i = 0; i < n; i++) {
		const unsigned char *p = fb.color + i * 4;
		if (p[0] != 20 || p[1] != 26 || p[2] != 30)
			break;
	}
	ee_fb_free(&fb);
	return i < n ? 0 : -1;
}

/* Aspecto por epoca: el grafico de cada edificio en unas cuantas epocas (medidos en
 * dbeffects.dat) y que los modelos de todas existen, se cargan y son los que se
 * dibujan. */
int comprueba_aspecto_epocas(play_game *g)
{
	static const struct {
		uint32_t objeto;
		unsigned epoca;
		uint32_t grafico;
	} caso[] = {
		{ 37, 0, 174 }, { 37, 1, 396 }, { 37, 2, 170 }, { 37, 5, 90 }, { 37, 13, 417 },
		{ 34, 1, 39 }, { 34, 2, 35 }, { 34, 4, 36 }, { 34, 12, 38 }, /* cuartel */
		{ 41, 3, 140 }, { 41, 9, 139 },                              /* Capitolio */
		{ 66, 11, 10 }, { 66, 12, 11 },                              /* aeropuerto */
		{ 47, 5, 0 }                                                 /* la torre no cambia */
	};
	ee_sk_entity casa;
	uint32_t ids[EE_SK_ROSTER_MAX];
	size_t i, n;
	unsigned e, antes = g->skirmish.epoch[0];

	if (!g->has_techtree || !g->has_economy || !g->has_graphics || !g->models)
		return 0;
	if (!g->graficos_epoca.graphics)
		return -1;
	for (i = 0; i < sizeof caso / sizeof caso[0]; i++) {
		const ee_economy_object *o = ee_economy_get(&g->economy, caso[i].objeto);

		if (!o || ee_epoch_graphics_get(&g->graficos_epoca, caso[i].objeto, caso[i].epoca,
			o->graphic_id) != (caso[i].grafico ? caso[i].grafico : o->graphic_id))
			return -1;
	}
	n = ee_sk_roster_buildings(&g->skirmish, ids, EE_SK_ROSTER_MAX);
	memset(&casa, 0, sizeof casa);
	casa.building = 1;
	for (i = 0; i < n; i++)
		for (e = 0; e < g->graficos_epoca.n_epochs; e++) {
			const ee_economy_object *o = ee_economy_get(&g->economy, ids[i]);
			uint32_t id = o ? ee_epoch_graphics_get(&g->graficos_epoca, ids[i], e,
				o->graphic_id) : 0;

			if (!o || id == o->graphic_id)
				continue;
			casa.type_id = ids[i];
			g->skirmish.epoch[0] = e;
			if (id >= g->n_models || modelo_entidad(g, &casa) != &g->models[id])
				return -1;
		}
	g->skirmish.epoch[0] = antes;
	printf("aspecto por epoca: %zu cambios de grafico\n", g->graficos_epoca.n_changes);
	return 0;
}

/* Todo modelo que el escenario pide y que esta en los datos cargados se carga
 * sin error. Los que no estan en el archivo (por ejemplo, los del juego base
 * con datos de la expansion solos) se cuentan aparte y no son un fallo. */
int comprueba_modelos_mundo(play_game *g)
{
	size_t i;
	unsigned con_archivo = 0, cargados = 0;

	if (!g->use_models || !g->has_graphics)
		return 0;
	for (i = 0; i < g->n_objects + g->skirmish.n_entities; i++) {
		uint32_t object_id;

		if (i < g->n_objects) {
			object_id = g->objects[i].object_id;
		} else if (g->skirmish.entities) {
			object_id = g->skirmish.entities[i - g->n_objects].type_id;
		} else {
			break;
		}
		const ee_economy_object *object = ee_economy_get(&g->economy, object_id);
		const ee_graphic *grafico = object ?
			ee_graphics_get(&g->graphics, object->graphic_id) : NULL;
		int archivo;

		if (!grafico || !grafico->model[0])
			continue;
		if (busca_entrada(g, grafico->model, &archivo) < 0)
			continue;
		con_archivo++;
		if (modelo_de(g, object_id))
			cargados++;
	}
	if (con_archivo && cargados != con_archivo)
		return -1;
	return 0;
}

/* ------------------------------------------------------------------ menu */

#define PRUEBA_W 800
#define PRUEBA_H 600

/* Clic izquierdo en un control; `parte` es a que tanto por ciento de su ancho. */
static int clic_menu(play_menu *mn, int id, int parte)
{
	menu_geo geo;
	const menu_control *c;
	int x, y;

	menu_compone(mn, PRUEBA_W, PRUEBA_H, &geo);
	c = menu_busca_control(&geo, id);
	if (!c || !c->activo)
		return -1;
	x = c->zona.x + c->zona.w * parte / 100;
	y = c->zona.y + c->zona.h / 2;
	menu_raton_mueve(mn, x, y, PRUEBA_W, PRUEBA_H);
	menu_raton_pulsa(mn, EE_PLAY_BOTON_IZQUIERDO, x, y, PRUEBA_W, PRUEBA_H, 0);
	menu_raton_suelta(mn, EE_PLAY_BOTON_IZQUIERDO, x, y, PRUEBA_W, PRUEBA_H);
	return 0;
}

static void teclas_menu(play_menu *mn, int tecla, int veces)
{
	while (veces-- > 0)
		menu_tecla(mn, tecla, PRUEBA_W, PRUEBA_H);
}

/* Los controles de la pantalla estan dentro de la ventana (y de su cuadro), no se
 * pisan y sus textos caben, a todos los tamanos. */
static int menu_cabe(const play_menu *mn)
{
	static const int tamano[6][2] = {
		{ 640, 480 }, { 800, 600 }, { 1100, 760 }, { 1280, 720 }, { 1920, 1080 }, { 3840, 2160 }
	};
	int k, i, j;

	for (k = 0; k < 6; k++) {
		int w = tamano[k][0], h = tamano[k][1];
		menu_geo geo;

		menu_compone(mn, w, h, &geo);
		for (i = 0; i < geo.n; i++) {
			const hud_zona *z = &geo.control[i].zona;

			if (!zona_dentro(z, 0, 0, w, h) || (geo.panel.w && !zona_dentro(z, geo.panel.x,
				geo.panel.y, geo.panel.x + geo.panel.w, geo.panel.y + geo.panel.h)))
				break;
			for (j = 0; j < i; j++)
				if (!zonas_separadas(z, &geo.control[j].zona))
					break;
			if (j < i || (geo.previa.w && !zonas_separadas(z, &geo.previa)))
				break;
		}
		if (i < geo.n || !geo.n || menu_textos_caben(mn, w, h) != 0) {
			ee_warn("el menu %d no cabe a %d x %d (control %d de %d)", mn->pantalla, w, h, i,
				geo.n);
			return -1;
		}
	}
	return 0;
}

/* Todos los valores de un selector caben, y al dar la vuelta se vuelve al primero. */
static int recorre_selector(play_menu *mn, int id)
{
	menu_geo geo;
	const menu_control *c;
	char primero[48];
	int i;

	menu_compone(mn, PRUEBA_W, PRUEBA_H, &geo);
	c = menu_busca_control(&geo, id);
	if (!c || c->tipo != MENU_SELECTOR)
		return -1;
	snprintf(primero, sizeof primero, "%s", c->valor);
	mn->foco = id;
	for (i = 0; i < 32; i++) {
		teclas_menu(mn, EE_PLAY_TECLA_DERECHA, 1);
		if (menu_cabe(mn) != 0)
			return -1;
		menu_compone(mn, PRUEBA_W, PRUEBA_H, &geo);
		c = menu_busca_control(&geo, id);
		if (!c || !strcmp(c->valor, primero))
			break;
	}
	return c && i > 0 && i < 32 ? 0 : -1;
}

/* Fotograma del menu a 800x600, que hay que liberar. */
static int foto_menu(play_menu *mn, ee_framebuffer *fb)
{
	if (ee_fb_init(fb, PRUEBA_W, PRUEBA_H) != 0)
		return -1;
	menu_pinta(mn, fb);
	return 0;
}

static int fotos_iguales(const ee_framebuffer *a, const ee_framebuffer *b)
{
	return memcmp(a->color, b->color, (size_t)PRUEBA_W * PRUEBA_H * 4) == 0;
}

/* Un paso para que se vea el aviso y otro para cargar. */
static int carga_menu(play_menu *mn)
{
	if (mn->pantalla != MENU_CARGANDO)
		return -1;
	menu_avanza(mn, 0.1f);
	if (mn->pantalla != MENU_CARGANDO)
		return -1;
	menu_avanza(mn, 0.1f);
	return mn->pantalla == MENU_JUEGO && mn->hay_partida ? 0 : -1;
}

/* La camara empieza en lo propio y ni se aleja del mapa ni pasa de sus topes. */
static int comprueba_camara(play_menu *mn)
{
	play_game *g = mn->g;
	const ee_sk_match *m = &g->skirmish;
	int i, propia = 0, capital = m->capital[0];
	size_t k;

	for (k = 0; k < m->n_entities; k++)
		propia |= m->entities[k].alive && m->entities[k].team == 0 &&
			(capital < 0 || (int)k == capital) && m->entities[k].x == g->center_x &&
			m->entities[k].y == g->center_y;
	if (!propia || g->distance != EE_PLAY_DISTANCIA_INICIO)
		return -1;
	for (i = 0; i < 100; i++)
		menu_rueda(mn, 0, PRUEBA_W, PRUEBA_H);
	teclas_menu(mn, '-', 10);
	if (g->distance != EE_PLAY_DISTANCIA_MAX)
		return -1;
	teclas_menu(mn, EE_PLAY_TECLA_DERECHA, 2000);
	teclas_menu(mn, EE_PLAY_TECLA_ARRIBA, 2000);
	if (g->center_x != (float)g->terrain.width || g->center_y != (float)g->terrain.height)
		return -1;
	teclas_menu(mn, EE_PLAY_TECLA_IZQUIERDA, 4000);
	teclas_menu(mn, EE_PLAY_TECLA_ABAJO, 4000);
	if (g->center_x != 0.0f || g->center_y != 0.0f)
		return -1;
	for (i = 0; i < 100; i++)
		menu_rueda(mn, 1, PRUEBA_W, PRUEBA_H);
	teclas_menu(mn, '+', 10);
	if (g->distance != EE_PLAY_DISTANCIA_MIN)
		return -1;
	/* desde una distancia pedida fuera de los topes solo se puede volver */
	g->distance = 100.0f;
	menu_rueda(mn, 0, PRUEBA_W, PRUEBA_H);
	if (g->distance != 100.0f)
		return -1;
	menu_rueda(mn, 1, PRUEBA_W, PRUEBA_H);
	if (!(g->distance < 100.0f))
		return -1;
	camara_inicial(g);
	return 0;
}

#define PIDE(cond) do { \
	if (!(cond)) { \
		ee_warn("menu: no se cumple (linea %d): %s", __LINE__, #cond); \
		goto fin; \
	} \
} while (0)

/* Cuatro jugadores en dos bandos desde el menu, con el mapa aleatorio ya elegido: se
 * reparten, se guardan y vuelven igual. Acaba en la partida. */
static int comprueba_jugadores_menu(play_menu *mn)
{
	play_game *g = mn->g;
	ee_sk_match *m = &g->skirmish;
	char azar[EE_CIV_NOMBRE_MAX + 1];
	int rc = -1, k;

	mn->eleccion.tamano = 2;
	mn->eleccion.forma = EE_MAPGEN_CONTINENTE;
	PIDE(clic_menu(mn, MENU_ID_JUGADORES, 50) == 0 && mn->pantalla == MENU_JUGADORES);
	PIDE(menu_cabe(mn) == 0 && recorre_selector(mn, MENU_ID_CUANTOS) == 0);
	PIDE(mn->eleccion.jugadores == 2 && clic_menu(mn, MENU_ID_CUANTOS, 45) == 0);
	PIDE(mn->eleccion.jugadores == ee_mapgen_caben(2, EE_MAPGEN_CONTINENTE) && menu_cabe(mn) == 0);
	mn->eleccion.jugadores = 4;
	for (k = 1; k < 4; k++) {
		int i;

		for (i = 0; i < EE_CARACTERES + 1; i++) {
			PIDE(clic_menu(mn, MENU_ID_TIPO + k, 90) == 0 && menu_cabe(mn) == 0);
			PIDE(mn->eleccion.tipo[k] == EE_CARACTER_AZAR ||
				ee_caracter_de(mn->eleccion.tipo[k])->disponible);
		}
		mn->eleccion.tipo[k] = EE_CARACTER_ESTANDAR;
	}
	PIDE(clic_menu(mn, MENU_ID_TIPO + 1, 90) == 0 &&
		mn->eleccion.tipo[1] == EE_CARACTER_BELICA);
	/* la civilizacion de cada uno: todas caben; una fija, otra al azar y dos sin ella */
	PIDE(mn->eleccion.civ[0][0] == '\0' && recorre_selector(mn, MENU_ID_CIV) == 0);
	PIDE(mn->eleccion.civ[0][0] == '\0' && recorre_selector(mn, MENU_ID_CIV + 3) == 0);
	for (k = 0; k < 40 && strcmp(mn->eleccion.civ[0], "Ottoman Empire"); k++)
		PIDE(clic_menu(mn, MENU_ID_CIV, 90) == 0);
	PIDE(k < 40 && clic_menu(mn, MENU_ID_CIV + 1, 90) == 0 &&
		!strcmp(mn->eleccion.civ[1], EE_PLAY_CIV_AZAR) && menu_cabe(mn) == 0);
	/* todos juntos no hay partida */
	for (k = 0; k < 4; k++)
		PIDE(clic_menu(mn, MENU_ID_BANDO + k, 90) == 0 && mn->eleccion.bando[k] == 1);
	PIDE(menu_cabe(mn) == 0);
	teclas_menu(mn, EE_PLAY_TECLA_ESC, 1);
	PIDE(mn->pantalla == MENU_PARTIDA && mn->foco == MENU_ID_JUGADORES && menu_cabe(mn) == 0);
	/* las reglas extra: apagadas, se encienden una a una y se vuelve al boton */
	PIDE(!mn->eleccion.reglas_extra && clic_menu(mn, MENU_ID_REGLAS, 50) == 0 &&
		mn->pantalla == MENU_REGLAS && menu_cabe(mn) == 0);
	PIDE(recorre_selector(mn, MENU_ID_REGLA) == 0 && !mn->eleccion.reglas_extra);
	PIDE(clic_menu(mn, MENU_ID_REGLA, 90) == 0 && mn->eleccion.reglas_extra == EE_SK_REGLA_ARMAS);
	PIDE(clic_menu(mn, MENU_ID_VOLVER, 50) == 0 && mn->pantalla == MENU_PARTIDA &&
		mn->foco == MENU_ID_REGLAS && menu_cabe(mn) == 0);
	(void)clic_menu(mn, MENU_ID_EMPEZAR, 50);
	PIDE(mn->pantalla == MENU_PARTIDA);
	PIDE(clic_menu(mn, MENU_ID_JUGADORES, 50) == 0 && clic_menu(mn, MENU_ID_BANDO + 2, 90) == 0 &&
		clic_menu(mn, MENU_ID_BANDO + 3, 90) == 0 && clic_menu(mn, MENU_ID_VOLVER, 50) == 0);
	PIDE(clic_menu(mn, MENU_ID_EMPEZAR, 50) == 0 && carga_menu(mn) == 0);
	PIDE(m->reglas_extra == EE_SK_REGLA_ARMAS);
	mn->eleccion.reglas_extra = 0;
	PIDE(m->n_jugadores == 4 && m->ia[1].caracter == EE_CARACTER_BELICA &&
		m->ia[2].caracter == EE_CARACTER_ESTANDAR && !m->ia[0].automatico && m->ia[3].automatico);
	PIDE(ee_sk_aliados(m, 0, 1) && ee_sk_aliados(m, 2, 3) && ee_sk_enemigos(m, 0, 2) &&
		ee_sk_enemigos(m, 1, 3));
	PIDE(ee_sk_civ(m, 0) && !strcmp(ee_sk_civ(m, 0)->nombre, "Ottoman Empire") && ee_sk_civ(m, 1) &&
		!ee_sk_civ(m, 2) && !ee_sk_civ(m, 3) && strstr(g->aviso, "Civilizaci\xf3n"));
	snprintf(azar, sizeof azar, "%s", ee_sk_civ(m, 1)->nombre);
	for (k = 0; k < 4; k++)
		PIDE(cuenta_equipo(m, k, -1) == EE_SK_START_CITIZENS && m->capital[k] >= 0 &&
			(k == 0 || color_de_equipo(g, k) != color_de_equipo(g, k - 1)));
	/* reiniciar deja a los mismos */
	teclas_menu(mn, 'p', 1);
	PIDE(clic_menu(mn, MENU_ID_REINICIAR, 50) == 0 && clic_menu(mn, MENU_ID_ACEPTA, 50) == 0);
	PIDE(m->n_jugadores == 4 && ee_sk_aliados(m, 0, 1) && ee_sk_enemigos(m, 0, 3));
	PIDE(ee_sk_civ(m, 0) && ee_sk_civ(m, 1) && !strcmp(ee_sk_civ(m, 1)->nombre, azar) &&
		!ee_sk_civ(m, 2));
	menu_avanza(mn, 0.1f);
	teclas_menu(mn, 'p', 1);
	PIDE(clic_menu(mn, MENU_ID_PRINCIPAL, 50) == 0 && clic_menu(mn, MENU_ID_ACEPTA, 50) == 0);
	teclas_menu(mn, EE_PLAY_TECLA_INTRO, 1);
	mn->eleccion.jugadores = 2;
	memset(mn->eleccion.bando, 0, sizeof mn->eleccion.bando);
	memset(mn->eleccion.tipo, 0, sizeof mn->eleccion.tipo);
	memset(mn->eleccion.civ, 0, sizeof mn->eleccion.civ);
	rc = 0;
fin:
	return rc;
}

/* Diplomacia: la opcion del menu, F6, cada boton de la pantalla, los envios y los avisos, y que
 * todo quepa en cada caso. Acaba en el menu de partida, como la anterior. */
static int comprueba_diplomacia(play_menu *mn)
{
	play_game *g = mn->g;
	ee_sk_match *m = &g->skirmish;
	int rc = -1, k;
	float tengo, tiene;

	mn->eleccion.jugadores = 8;
	mn->eleccion.tamano = 4;
	for (k = 1; k < EE_SK_TEAMS; k++)
		mn->eleccion.tipo[k] = EE_CARACTER_PACIFICA;
	PIDE(clic_menu(mn, MENU_ID_JUGADORES, 50) == 0 && !mn->eleccion.alianzas_libres);
	PIDE(recorre_selector(mn, MENU_ID_ALIANZAS) == 0 && clic_menu(mn, MENU_ID_ALIANZAS, 90) == 0 &&
		mn->eleccion.alianzas_libres && menu_cabe(mn) == 0);
	PIDE(clic_menu(mn, MENU_ID_VOLVER, 50) == 0 && clic_menu(mn, MENU_ID_EMPEZAR, 50) == 0 &&
		carga_menu(mn) == 0);
	PIDE(m->n_jugadores > 2 && !m->alianzas.fijas);
	teclas_menu(mn, EE_PLAY_TECLA_F6, 1);
	PIDE(mn->pantalla == MENU_DIPLOMACIA && menu_cabe(mn) == 0 && recorre_selector(mn, MENU_ID_RECURSO) == 0 &&
		recorre_selector(mn, MENU_ID_CANTIDAD) == 0);
	/* alianza y un envio, con el raton */
	PIDE(clic_menu(mn, MENU_ID_DIP_A + 1, 50) == 0 && ee_sk_aliados(m, 0, 1) &&
		strstr(mn->dip_nota, "aliados") && menu_cabe(mn) == 0);
	tengo = m->stock[0][EE_RESOURCE_FOOD];
	tiene = m->stock[1][EE_RESOURCE_FOOD];
	PIDE(tengo >= 100.0f && clic_menu(mn, MENU_ID_DIP_ENVIA + 1, 50) == 0 &&
		m->stock[0][EE_RESOURCE_FOOD] == tengo - 150.0f && strstr(mn->dip_nota, "50 de comisi\xf3n") &&
		m->stock[1][EE_RESOURCE_FOOD] == tiene + 100.0f && menu_cabe(mn) == 0);
	m->stock[0][EE_RESOURCE_FOOD] = 149.0f; /* no llega para la comision */
	(void)clic_menu(mn, MENU_ID_DIP_ENVIA + 2, 50);
	PIDE(m->stock[0][EE_RESOURCE_FOOD] == 149.0f);
	m->stock[0][EE_RESOURCE_FOOD] = 150.0f;
	tiene = m->stock[2][EE_RESOURCE_FOOD];
	PIDE(clic_menu(mn, MENU_ID_DIP_ENVIA + 2, 50) == 0 && m->stock[0][EE_RESOURCE_FOOD] == 0.0f &&
		m->stock[2][EE_RESOURCE_FOOD] == tiene + 100.0f); /* a un enemigo, tambien */
	m->stock[0][EE_RESOURCE_FOOD] = tengo;
	/* la paz, la guerra y la tregua */
	PIDE(clic_menu(mn, MENU_ID_DIP_B + 2, 50) == 0 && !ee_sk_enemigos(m, 0, 2) &&
		!ee_sk_aliados(m, 0, 2) && menu_cabe(mn) == 0);
	PIDE(clic_menu(mn, MENU_ID_DIP_B + 2, 50) == 0 && ee_alianzas_espera(&m->alianzas, 0, 2) > 0.0f &&
		menu_cabe(mn) == 0);
	PIDE(clic_menu(mn, MENU_ID_DIP_B + 1, 50) == 0 && !ee_sk_aliados(m, 0, 1) &&
		m->alianzas.rotas[0] == 1 && menu_cabe(mn) == 0);
	/* uno que dice que no, y no se le puede insistir */
	m->ia[2].caracter = EE_CARACTER_BELICA;
	m->alianzas.rotas[0] = 5;
	PIDE(clic_menu(mn, MENU_ID_DIP_A + 2, 50) == 0 && !ee_sk_aliados(m, 0, 2) &&
		strstr(mn->dip_nota, "dice que no") && menu_cabe(mn) == 0);
	/* Esc sigue jugando, y el aviso lleva a la propuesta que espera */
	teclas_menu(mn, EE_PLAY_TECLA_ESC, 1);
	PIDE(mn->pantalla == MENU_JUEGO);
	g->avisos_vistos = m->alianzas.n_avisos;
	g->aviso_ms = 0;
	PIDE(ee_sk_propose(m, m->n_jugadores - 1, 0, EE_REL_ALIADO, NULL) == EE_ALI_OK);
	menu_avanza(mn, 0.1f);
	PIDE(strstr(g->aviso, "te propone una alianza") && g->aviso_ms > 0);
	teclas_menu(mn, EE_PLAY_TECLA_F6, 1);
	PIDE(mn->pantalla == MENU_DIPLOMACIA && mn->foco == MENU_ID_DIP_A + m->n_jugadores - 1 &&
		menu_cabe(mn) == 0);
	teclas_menu(mn, EE_PLAY_TECLA_INTRO, 1);
	PIDE(ee_sk_aliados(m, 0, m->n_jugadores - 1));
	teclas_menu(mn, EE_PLAY_TECLA_F6, 1);
	PIDE(mn->pantalla == MENU_JUEGO);
	/* tambien desde la pausa, y al reiniciar todo vuelve a empezar */
	teclas_menu(mn, 'p', 1);
	PIDE(menu_cabe(mn) == 0 && clic_menu(mn, MENU_ID_DIPLOMACIA, 50) == 0 &&
		mn->pantalla == MENU_DIPLOMACIA && clic_menu(mn, MENU_ID_VOLVER, 50) == 0 &&
		mn->pantalla == MENU_PAUSA);
	PIDE(clic_menu(mn, MENU_ID_REINICIAR, 50) == 0 && clic_menu(mn, MENU_ID_ACEPTA, 50) == 0);
	PIDE(!m->alianzas.fijas && ee_sk_enemigos(m, 0, m->n_jugadores - 1) && !m->alianzas.rotas[0]);
	menu_avanza(mn, 0.1f);
	teclas_menu(mn, 'p', 1);
	PIDE(clic_menu(mn, MENU_ID_PRINCIPAL, 50) == 0 && clic_menu(mn, MENU_ID_ACEPTA, 50) == 0);
	teclas_menu(mn, EE_PLAY_TECLA_INTRO, 1);
	mn->eleccion.jugadores = 2;
	mn->eleccion.alianzas_libres = 0;
	memset(mn->eleccion.tipo, 0, sizeof mn->eleccion.tipo);
	rc = 0;
fin:
	return rc;
}

/* Pantallas, eleccion con teclado y raton, pausa, reinicio, final y dos partidas
 * seguidas en mapas distintos. `mn` trae al menos un mapa. */
static int comprueba_pantallas(play_menu *mn)
{
	play_game *g = mn->g;
	ee_sk_match *m = &g->skirmish;
	ee_framebuffer una, otra;
	int rc = -1, otro, con_mapas = mn->n_mapas > 1, limite, primero = mn->eleccion.mapa;
	size_t entidades, fuentes;
	float x, madera;

	memset(&una, 0, sizeof una);
	memset(&otra, 0, sizeof otra);
	/* inicio y opciones, con el teclado */
	PIDE(mn->pantalla == MENU_INICIO && menu_cabe(mn) == 0);
	teclas_menu(mn, EE_PLAY_TECLA_ESC, 1);
	PIDE(mn->pantalla == MENU_INICIO && !mn->salir);
	teclas_menu(mn, EE_PLAY_TECLA_ABAJO, 2);
	teclas_menu(mn, EE_PLAY_TECLA_INTRO, 1);
	PIDE(mn->pantalla == MENU_OPCIONES && menu_cabe(mn) == 0);
	otro = g->con_sombras;
	teclas_menu(mn, EE_PLAY_TECLA_ABAJO, 1); /* la primera es con que se dibuja */
	teclas_menu(mn, EE_PLAY_TECLA_DERECHA, 1);
	PIDE(g->con_sombras == !otro);
	teclas_menu(mn, EE_PLAY_TECLA_IZQUIERDA, 1);
	PIDE(g->con_sombras == otro);
	PIDE(clic_menu(mn, MENU_ID_PANTALLA, 90) == 0 && pantalla_modo() == PANTALLA_SIN_BORDES &&
		clic_menu(mn, MENU_ID_PANTALLA, 90) == 0 && pantalla_modo() == PANTALLA_COMPLETA &&
		clic_menu(mn, MENU_ID_PANTALLA, 90) == 0 && pantalla_modo() == PANTALLA_VENTANA);
	/* las descripciones: con Alt, siempre o nunca */
	otro = fichas_modo();
	fichas_pide(FICHAS_CON_ALT);
	g->tecla_ficha = 0;
	PIDE(!fichas_visibles(g));
	g->tecla_ficha = 1;
	PIDE(fichas_visibles(g));
	PIDE(clic_menu(mn, MENU_ID_FICHAS, 90) == 0 && fichas_modo() == FICHAS_SIEMPRE);
	g->tecla_ficha = 0;
	PIDE(fichas_visibles(g));
	PIDE(clic_menu(mn, MENU_ID_FICHAS, 90) == 0 && fichas_modo() == FICHAS_NUNCA);
	g->tecla_ficha = 1;
	PIDE(!fichas_visibles(g));
	g->tecla_ficha = 0;
	fichas_pide(otro);
	/* la camara con el raton en el borde */
	otro = bordes_modo();
	bordes_pide(BORDES_RAPIDO);
	PIDE(clic_menu(mn, MENU_ID_BORDES, 90) == 0 && bordes_modo() == BORDES_NO &&
		clic_menu(mn, MENU_ID_BORDES, 90) == 0 && bordes_modo() == BORDES_LENTO);
	bordes_pide(otro);
	/* con que se dibuja: la tarjeta, que es lo normal, o el procesador */
	otro = dibujo_pedido();
	dibujo_pide(DIBUJO_AUTO);
	PIDE(clic_menu(mn, MENU_ID_DIBUJO, 90) == 0 && dibujo_pedido() == DIBUJO_SOFTWARE);
	PIDE(clic_menu(mn, MENU_ID_DIBUJO, 90) == 0 && dibujo_pedido() == DIBUJO_AUTO);
	PIDE(!gpu_hay() && !gpu_dibuja());
	dibujo_pide(otro);
	PIDE(clic_menu(mn, MENU_ID_VENTANA, 90) == 0 && mn->pide_ancho == 1100 &&
		mn->pide_alto == 760);
	mn->pide_ancho = mn->pide_alto = 0;
	teclas_menu(mn, EE_PLAY_TECLA_ESC, 1);
	PIDE(mn->pantalla == MENU_INICIO && mn->foco == MENU_ID_OPCIONES);

	/* las civilizaciones: entrar con el raton y volver; lo demas, en comprueba_civs */
	PIDE(clic_menu(mn, MENU_ID_CIVS, 50) == 0 && mn->pantalla == MENU_CIVS &&
		menu_textos_caben(mn, PRUEBA_W, PRUEBA_H) == 0);
	teclas_menu(mn, EE_PLAY_TECLA_ESC, 1);
	PIDE(mn->pantalla == MENU_INICIO && mn->foco == MENU_ID_CIVS);
	mn->foco = MENU_ID_OPCIONES;

	/* configuracion con el teclado */
	teclas_menu(mn, EE_PLAY_TECLA_ARRIBA, 2);
	teclas_menu(mn, EE_PLAY_TECLA_INTRO, 1);
	PIDE(mn->pantalla == MENU_PARTIDA && mn->foco == MENU_ID_LISTA && menu_cabe(mn) == 0);
	if (con_mapas) {
		menu_geo geo;

		teclas_menu(mn, EE_PLAY_TECLA_FIN, 1);
		menu_compone(mn, PRUEBA_W, PRUEBA_H, &geo);
		PIDE(mn->eleccion.mapa == mn->n_mapas - 1 &&
			mn->eleccion.mapa < geo.primera + geo.filas);
		teclas_menu(mn, EE_PLAY_TECLA_INICIO, 1);
		PIDE(mn->eleccion.mapa == 0 && mn->primera == 0);
		menu_elige_mapa(mn, primero);
	}
	PIDE(recorre_selector(mn, MENU_ID_EPOCA) == 0);
	PIDE(recorre_selector(mn, MENU_ID_EPOCA_FINAL) == 0);
	PIDE(mn->eleccion.epoca == 0 && mn->eleccion.epoca_final == 0);
	/* en un escenario, delante de la primera va la de cada uno */
	PIDE(mn->eleccion.epocas_mapa && clic_menu(mn, MENU_ID_EPOCA_FINAL, 90) == 0 &&
		mn->eleccion.epoca_final == 1 && clic_menu(mn, MENU_ID_EPOCA_FINAL, 45) == 0 &&
		mn->eleccion.epoca_final == 0);
	PIDE(clic_menu(mn, MENU_ID_EPOCA, 90) == 0 && !mn->eleccion.epocas_mapa &&
		mn->eleccion.epoca == 0);
	PIDE(clic_menu(mn, MENU_ID_EPOCA_FINAL, 90) == 0 && mn->eleccion.epoca_final == 1);
	/* subir la inicial arrastra a la final */
	PIDE(clic_menu(mn, MENU_ID_EPOCA, 90) == 0 && mn->eleccion.epoca_final == 2);
	PIDE(clic_menu(mn, MENU_ID_EPOCA, 45) == 0 && mn->eleccion.epoca == 0);
	mn->eleccion.epoca_final = 0;
	PIDE(recorre_selector(mn, MENU_ID_MARAVILLAS) == 0 && mn->eleccion.maravillas == 0);
	/* la cuenta atras solo se elige si dan la victoria */
	PIDE(clic_menu(mn, MENU_ID_CUENTA, 90) != 0 || !mn->eleccion.maravillas_minutos);
	mn->eleccion.maravillas = 1;
	PIDE(recorre_selector(mn, MENU_ID_CUENTA) == 0);
	mn->eleccion.maravillas = mn->eleccion.maravillas_minutos = 0;
	PIDE(recorre_selector(mn, MENU_ID_LIMITE) == 0);
	PIDE(recorre_selector(mn, MENU_ID_RITMO) == 0);
	PIDE(recorre_selector(mn, MENU_ID_RESERVAS) == 0);
	PIDE(recorre_selector(mn, MENU_ID_RIVAL) == 0);
	PIDE(recorre_selector(mn, MENU_ID_EXPLORACION) == 0);
	PIDE(recorre_selector(mn, MENU_ID_MEJORAS) == 0);
	mn->foco = MENU_ID_LISTA;
	teclas_menu(mn, EE_PLAY_TECLA_DERECHA, 3); /* de la lista a la epoca, y tercera */
	teclas_menu(mn, EE_PLAY_TECLA_ABAJO, 1);
	teclas_menu(mn, EE_PLAY_TECLA_DERECHA, 2); /* la final, la cuarta */
	teclas_menu(mn, EE_PLAY_TECLA_ABAJO, 1);
	teclas_menu(mn, EE_PLAY_TECLA_DERECHA, 3); /* se gana con tres maravillas */
	teclas_menu(mn, EE_PLAY_TECLA_ABAJO, 1);
	teclas_menu(mn, EE_PLAY_TECLA_DERECHA, 1); /* de diez minutos a quince */
	teclas_menu(mn, EE_PLAY_TECLA_ABAJO, 1);
	teclas_menu(mn, EE_PLAY_TECLA_IZQUIERDA, 2); /* de 500 a 100 */
	teclas_menu(mn, EE_PLAY_TECLA_ABAJO, 1);
	teclas_menu(mn, EE_PLAY_TECLA_DERECHA, 1);
	teclas_menu(mn, EE_PLAY_TECLA_ABAJO, 1);
	teclas_menu(mn, EE_PLAY_TECLA_DERECHA, 3); /* las originales bajas */
	teclas_menu(mn, EE_PLAY_TECLA_ABAJO, 1);
	teclas_menu(mn, EE_PLAY_TECLA_DERECHA, 1);
	teclas_menu(mn, EE_PLAY_TECLA_ABAJO, 1);
	PIDE(mn->foco == MENU_ID_EXPLORACION);
	teclas_menu(mn, EE_PLAY_TECLA_ABAJO, 1);
	PIDE(mn->foco == MENU_ID_MEJORAS);
	teclas_menu(mn, EE_PLAY_TECLA_DERECHA, 1);
	teclas_menu(mn, EE_PLAY_TECLA_ABAJO, 1);
	PIDE(mn->foco == MENU_ID_VOLVER);
	teclas_menu(mn, EE_PLAY_TECLA_DERECHA, 1);
	PIDE(mn->foco == MENU_ID_REGLAS);
	teclas_menu(mn, EE_PLAY_TECLA_DERECHA, 1);
	PIDE(mn->foco == MENU_ID_EMPEZAR);
	teclas_menu(mn, EE_PLAY_TECLA_INTRO, 1);
	PIDE(carga_menu(mn) == 0);
	PIDE(m->epoca_tope == 4 && m->maravillas_meta == 3 && m->maravillas_minutos == 15);
	m->epoch[0] = 3;
	PIDE(ee_sk_epoch_state(m, 0) == EE_EPOCA_ULTIMA && ee_sk_advance_epoch(m, 0) != 0);
	m->epoch[0] = 2;
	PIDE(ee_sk_epoch_state(m, 0) != EE_EPOCA_ULTIMA);
	PIDE(m->epoch[0] == 2 && m->epoch[1] == 2 && m->unit_limit == 100 &&
		m->rate_scale == 2.0f * EE_PLAY_RATE_SCALE && m->ia_parada);
	PIDE(ee_sk_fog(m) == EE_SK_MAPA_POR_EXPLORAR); /* sin tocar nada */
	PIDE(m->mejoras.modo == EE_MEJORAS_CLASICAS);
	madera = m->stock[0][EE_RESOURCE_WOOD];
	PIDE(madera == 400.0f && m->stock[1][EE_RESOURCE_WOOD] == 400.0f &&
		m->stock[0][EE_RESOURCE_FOOD] == 500.0f && m->stock[0][EE_RESOURCE_STONE] == 630.0f &&
		m->stock[0][EE_RESOURCE_GOLD] == 0.0f);

	PIDE(comprueba_camara(mn) == 0);

	/* la pausa detiene la simulacion */
	entidades = m->n_entities;
	fuentes = m->n_sources;
	menu_avanza(mn, 0.1f);
	PIDE(m->ticks == 1);
	g->raton_pulsado = g->arrastra_minimapa = 1;
	teclas_menu(mn, EE_PLAY_TECLA_ESC, 1);
	PIDE(mn->pantalla == MENU_PAUSA && menu_cabe(mn) == 0);
	PIDE(!g->raton_pulsado && !g->arrastra_minimapa);
	for (otro = 0; otro < 20; otro++)
		menu_avanza(mn, 0.1f);
	x = g->center_x;
	teclas_menu(mn, EE_PLAY_TECLA_IZQUIERDA, 1);
	teclas_menu(mn, 'a', 1);
	PIDE(m->ticks == 1 && g->center_x == x);
	PIDE(clic_menu(mn, MENU_ID_OPCIONES, 50) == 0 && mn->pantalla == MENU_OPCIONES);
	menu_avanza(mn, 0.1f);
	PIDE(clic_menu(mn, MENU_ID_VOLVER, 50) == 0 && mn->pantalla == MENU_PAUSA && m->ticks == 1);
	PIDE(clic_menu(mn, MENU_ID_CONTINUAR, 50) == 0 && mn->pantalla == MENU_JUEGO);
	menu_avanza(mn, 0.1f);
	PIDE(m->ticks == 2);
	/* Esc cancela antes lo que haya a medias */
	g->modo_investigacion = 1;
	teclas_menu(mn, EE_PLAY_TECLA_ESC, 1);
	PIDE(mn->pantalla == MENU_JUEGO && !g->modo_investigacion);

	/* reiniciar pide confirmacion, y cancelar no toca nada */
	teclas_menu(mn, 'r', 1);
	PIDE(mn->pantalla == MENU_CONFIRMA && menu_cabe(mn) == 0);
	teclas_menu(mn, EE_PLAY_TECLA_INTRO, 1);
	PIDE(mn->pantalla == MENU_JUEGO && m->ticks == 2);
	teclas_menu(mn, 'p', 1);
	PIDE(clic_menu(mn, MENU_ID_REINICIAR, 50) == 0 && mn->pantalla == MENU_CONFIRMA);
	m->stock[0][EE_RESOURCE_WOOD] = 1.0f;
	g->center_x = 1.0f;
	PIDE(clic_menu(mn, MENU_ID_ACEPTA, 50) == 0 && mn->pantalla == MENU_JUEGO);
	PIDE(m->ticks == 0 && m->n_entities == entidades && m->n_sources == fuentes &&
		m->stock[0][EE_RESOURCE_WOOD] == madera && m->epoch[0] == 2 && m->ia_parada &&
		g->center_x == x);
	PIDE(foto_menu(mn, &una) == 0);

	/* abandonar, tambien con confirmacion */
	teclas_menu(mn, 'q', 1);
	PIDE(clic_menu(mn, MENU_ID_SALIR, 50) == 0 && mn->pantalla == MENU_CONFIRMA && !mn->salir);
	teclas_menu(mn, EE_PLAY_TECLA_ESC, 1);
	PIDE(mn->pantalla == MENU_PAUSA);
	PIDE(clic_menu(mn, MENU_ID_PRINCIPAL, 50) == 0 && clic_menu(mn, MENU_ID_ACEPTA, 50) == 0);
	PIDE(mn->pantalla == MENU_INICIO && !mn->hay_partida && !g->n_objects && !m->entities);

	/* otra partida con el raton: otro mapa, si lo hay, y otras reglas */
	PIDE(clic_menu(mn, MENU_ID_ESCARAMUZA, 50) == 0 && mn->pantalla == MENU_PARTIDA);
	otro = con_mapas ? (primero ? 0 : 1) : 0;
	if (con_mapas) {
		menu_geo geo;
		int y;

		menu_rueda(mn, 1, PRUEBA_W, PRUEBA_H);
		mn->primera = 0;
		menu_compone(mn, PRUEBA_W, PRUEBA_H, &geo);
		y = geo.lista.y + geo.fila * otro + geo.fila / 2 + 4;
		menu_raton_pulsa(mn, EE_PLAY_BOTON_IZQUIERDO, geo.lista.x + 40, y, PRUEBA_W, PRUEBA_H, 0);
		menu_raton_suelta(mn, EE_PLAY_BOTON_IZQUIERDO, geo.lista.x + 40, y, PRUEBA_W, PRUEBA_H);
		PIDE(mn->eleccion.mapa == otro);
	}
	PIDE(clic_menu(mn, MENU_ID_EPOCA, 45) == 0 && mn->eleccion.epoca == 1);
	PIDE(clic_menu(mn, MENU_ID_LIMITE, 90) == 0 && clic_menu(mn, MENU_ID_RIVAL, 90) == 0);
	PIDE(clic_menu(mn, MENU_ID_EXPLORACION, 90) == 0);
	limite = 250;
	PIDE(clic_menu(mn, MENU_ID_EMPEZAR, 50) == 0 && carga_menu(mn) == 0);
	PIDE(m->epoch[0] == 1 && m->unit_limit == limite && !m->ia_parada);
	PIDE(ee_sk_fog(m) == EE_SK_MAPA_EXPLORADO);
	for (otro = 0; otro < 30; otro++)
		menu_avanza(mn, 0.1f);
	PIDE(foto_menu(mn, &otra) == 0 && !fotos_iguales(&una, &otra));
	ee_fb_free(&otra);

	/* final de la partida: volver a jugar y menu principal */
	m->result = 1;
	menu_avanza(mn, 0.1f);
	PIDE(mn->pantalla == MENU_FIN && menu_cabe(mn) == 0);
	PIDE(m->historia_n > 0);
	PIDE(m->creadas[1] > 0 && m->historia[1][0] > 0);
	/* con todos los jugadores que caben, tambien */
	otro = m->n_jugadores;
	m->n_jugadores = EE_SK_TEAMS;
	PIDE(menu_cabe(mn) == 0);
	m->n_jugadores = otro;
	PIDE(clic_menu(mn, MENU_ID_REINICIAR, 50) == 0);
	PIDE(mn->pantalla == MENU_JUEGO && !m->result && m->ticks == 0);
	m->result = -1;
	menu_avanza(mn, 0.1f);
	PIDE(mn->pantalla == MENU_FIN && clic_menu(mn, MENU_ID_PRINCIPAL, 50) == 0);
	PIDE(mn->pantalla == MENU_INICIO && !mn->hay_partida);

	/* la primera otra vez: sin rastro de la segunda, el fotograma es el mismo */
	teclas_menu(mn, EE_PLAY_TECLA_INTRO, 1);
	menu_elige_mapa(mn, primero);
	PIDE(clic_menu(mn, MENU_ID_EPOCA, 90) == 0 && clic_menu(mn, MENU_ID_LIMITE, 45) == 0 &&
		clic_menu(mn, MENU_ID_RIVAL, 90) == 0 &&
		clic_menu(mn, MENU_ID_EXPLORACION, 45) == 0);
	mn->foco = MENU_ID_LISTA;
	teclas_menu(mn, EE_PLAY_TECLA_INTRO, 1);
	PIDE(carga_menu(mn) == 0 && foto_menu(mn, &otra) == 0 && fotos_iguales(&una, &otra));

	/* mapa aleatorio, si el motor trae el generador */
	if (menu_hay_generador()) {
		uint32_t semilla;

		teclas_menu(mn, 'p', 1);
		PIDE(clic_menu(mn, MENU_ID_PRINCIPAL, 50) == 0 && clic_menu(mn, MENU_ID_ACEPTA, 50) == 0);
		teclas_menu(mn, EE_PLAY_TECLA_INTRO, 1);
		PIDE(clic_menu(mn, MENU_ID_ORIGEN, 90) == 0 && mn->eleccion.aleatorio);
		PIDE(menu_cabe(mn) == 0 && recorre_selector(mn, MENU_ID_TAMANO_MAPA) == 0 &&
			recorre_selector(mn, MENU_ID_BIOMA) == 0 && recorre_selector(mn, MENU_ID_FORMA) == 0);
		PIDE(comprueba_jugadores_menu(mn) == 0);
		PIDE(comprueba_diplomacia(mn) == 0);
		semilla = mn->eleccion.semilla;
		PIDE(clic_menu(mn, MENU_ID_OTRA_SEMILLA, 50) == 0 && mn->eleccion.semilla != semilla);
		PIDE(clic_menu(mn, MENU_ID_SEMILLA, 45) == 0);
		mn->eleccion.tamano = 0;
		PIDE(clic_menu(mn, MENU_ID_EMPEZAR, 50) == 0 && carga_menu(mn) == 0);
		PIDE(m->n_entities > 0 && m->n_sources > 0);
		/* y sin niebla */
		teclas_menu(mn, 'p', 1);
		PIDE(clic_menu(mn, MENU_ID_PRINCIPAL, 50) == 0 && clic_menu(mn, MENU_ID_ACEPTA, 50) == 0);
		teclas_menu(mn, EE_PLAY_TECLA_INTRO, 1);
		PIDE(clic_menu(mn, MENU_ID_EXPLORACION, 45) == 0);
		PIDE(clic_menu(mn, MENU_ID_EMPEZAR, 50) == 0 && carga_menu(mn) == 0);
		PIDE(ee_sk_fog(m) == EE_SK_MAPA_VISIBLE);
	}
	rc = 0;
fin:
	ee_fb_free(&una);
	ee_fb_free(&otra);
	return rc;
}

int comprueba_menu(const play_game *g, const char *a, const char *b)
{
	/* los dos son grandes para la pila */
	play_game *juego = (play_game *)ee_calloc(1, sizeof *juego);
	play_menu *mn = (play_menu *)ee_calloc(1, sizeof *mn);
	int rc = -1, i;

	juego->rate_scale = EE_PLAY_RATE_SCALE;
	juego->use_models = g->use_models;
	juego->suelo.plano = g->suelo.plano;
	juego->escala_unidad = g->escala_unidad;
	juego->use_terrain_textures = g->use_terrain_textures;
	juego->also_path = g->also_path;
	juego->con_sombras = g->con_sombras;
	juego->con_suavizado = g->con_suavizado;
	juego->seleccion_captura = -1;
	juego->width = PRUEBA_W;
	juego->height = PRUEBA_H;
	menu_prepara(mn, juego);
	if (menu_anade_juego(mn, g->assets_path) == 0 && menu_anade_mapas(mn, a, 0) > 0) {
		for (i = 0; b && i < mn->n_mapas; i++)
			if (!strcasecmp(mn->mapas[i].ruta, b))
				menu_elige_mapa(mn, i);
		rc = comprueba_pantallas(mn);
	}
	menu_cierra(mn);
	free(mn);
	free(juego);
	if (rc == 0)
		printf("  menu: teclado, raton, opciones de partida, pausa, reinicio, final y dos "
			"partidas seguidas ok\n");
	return rc;
}

/* La sala del escenario elegido, sin salir de este equipo. Acaba en el inicio. */
static int sala_cabe(play_menu *mn)
{
	const play_red antes = mn->red;
	int rc;

	mn->red.sin_busca = 1;
	mn->red.puerto = 0; /* el que haya libre */
	snprintf(mn->red.escucha_ip, sizeof mn->red.escucha_ip, "127.0.0.1");
	rc = menu_salta_a(mn, "inicio", 0) == 0 && menu_salta_a(mn, "sala", 0) == 0 &&
		mn->pantalla == MENU_SALA && red_sala(mn) &&
		red_sala(mn)->opciones.partida.jugadores == mn->reparto.n &&
		red_sala(mn)->opciones.partida.epoca_partida == EE_ESCENARIO_EPOCA &&
		menu_cabe(mn) == 0 && clic_menu(mn, MENU_ID_VOLVER, 50) == 0 && !mn->red.r ? 0 : -1;
	mn->red.puerto = antes.puerto;
	mn->red.sin_busca = antes.sin_busca;
	memcpy(mn->red.escucha_ip, antes.escucha_ip, sizeof antes.escucha_ip);
	return menu_salta_a(mn, "inicio", 0) == 0 ? rc : -1;
}

/* En la partida estan todos los que trae el mapa, cada uno con lo suyo, con sus alianzas y
 * con alguien en contra, y nadie ha ganado en los primeros pasos. */
static int jugadores_en_su_sitio(const play_game *g, int *mas_de_dos)
{
	const ee_escenario_reparto *r = &g->reparto;
	const ee_sk_match *m = &g->skirmish;
	size_t suyos[EE_SK_TEAMS] = { 0 }, i;
	ee_scn_player_object *objetos;
	size_t n, dentro = 0;
	int j, k, enemigos = 0;

	if (r->n != m->n_jugadores || !r->con_bandos || !jugadores_del_mapa(g) || m->result)
		return 0;
	*mas_de_dos += r->n > 2;
	/* cada uno en su epoca, que en un escenario se sabe de todos los que traen algo */
	for (j = 0; j < r->n; j++)
		if ((r->jugador[j] && r->epoca[j] < 0) || m->epoch[j] >= g->economy.n_epochs ||
			m->epoch[j] != (unsigned)(r->epoca[j] > 0 ? r->epoca[j] : 0))
			return 0;
	for (j = 0; j < r->n; j++) {
		for (k = 0; k < r->n; k++)
			if (j != k && r->n > 2 &&
				ee_sk_aliados(m, j, k) != (r->relacion[j][k] == EE_REL_ALIADO))
				return 0;
		enemigos += ee_sk_enemigos(m, 0, j);
	}
	if (ee_scn_get_player_objects(&g->scenario, &objetos, &n) != 0)
		return 0;
	for (i = 0; i < n; i++)
		suyos[r->sitio[objetos[i].player]]++;
	free(objetos);
	for (k = 0; k < r->n; k++) {
		if (suyos[k] != r->objetos[k])
			return 0;
		dentro += suyos[k];
	}
	if (!enemigos || dentro != n)
		return 0;
	/* con menos sitios se juntan, sin perder a nadie ni dejar al 1 sin enemigos */
	for (k = 2; k <= EE_ALIANZAS_MAX; k++) {
		ee_escenario_reparto otro;

		if (ee_escenario_reparte(&g->scenario, k, &otro) != 0 || otro.n > k || otro.sitio[1] != 0)
			return 0;
		for (j = 0, dentro = 0, enemigos = 0; j < otro.n; j++) {
			dentro += otro.objetos[j];
			enemigos += otro.relacion[0][j] == EE_REL_ENEMIGO;
		}
		for (i = 1; i <= EE_SCN_MAX_PLAYERS; i++)
			if (otro.sitio[i] >= otro.n)
				return 0;
		if (dentro != n || !enemigos)
			return 0;
	}
	return 1;
}

/* Las pantallas de red, con otra persona en la sala. Todo por 127.0.0.1 y sin buscar a nadie. */
static int comprueba_red(play_menu *mn)
{
	const play_red antes = mn->red;
	ee_red_config c;
	ee_red *otra = NULL;
	ee_red_suceso suceso;
	char error[160];
	int k, rc = -1;

	mn->red.sin_busca = 1;
	mn->red.puerto = 0; /* el que haya libre */
	snprintf(mn->red.escucha_ip, sizeof mn->red.escucha_ip, "127.0.0.1");
	PIDE(menu_salta_a(mn, "inicio", 0) == 0 && clic_menu(mn, MENU_ID_MULTI, 50) == 0);
	PIDE(mn->pantalla == MENU_RED && menu_cabe(mn) == 0);
	{ /* la direccion de un relay se escribe donde la de una partida */
		char antes[sizeof mn->red.relay];

		memcpy(antes, mn->red.relay, sizeof antes);
		snprintf(mn->red.direccion, sizeof mn->red.direccion, "http://mi-casa.example:99999");
		PIDE(clic_menu(mn, MENU_ID_RED_ENTRA, 50) == 0 && mn->red.por_que[0] && !mn->red.relay_nuevo &&
			!strcmp(mn->red.relay, antes));
		snprintf(mn->red.direccion, sizeof mn->red.direccion, "http://mi-casa.example:47812");
		PIDE(clic_menu(mn, MENU_ID_RED_ENTRA, 50) == 0 && !mn->red.por_que[0] && mn->red.relay_nuevo &&
			!mn->red.direccion[0] && !strcmp(mn->red.relay, "http://mi-casa.example:47812"));
		PIDE(mn->pantalla == MENU_RED && !mn->red.r && menu_cabe(mn) == 0);
		memcpy(mn->red.relay, antes, sizeof antes);
		mn->red.relay_nuevo = mn->red.relay_puesto = 0;
	}
	mn->eleccion.aleatorio = 1;
	mn->eleccion.jugadores = 8;
	mn->eleccion.tamano = 4;
	PIDE(clic_menu(mn, MENU_ID_RED_CREA, 50) == 0 && mn->pantalla == MENU_PARTIDA && menu_cabe(mn) == 0);
	PIDE(clic_menu(mn, MENU_ID_EMPEZAR, 50) == 0 && mn->pantalla == MENU_SALA && red_sala(mn));
	PIDE(red_sala(mn)->opciones.partida.jugadores == 8);
	ee_red_normal(&c);
	c.ip = "127.0.0.1";
	c.puerto = ee_red_puerto(mn->red.r);
	c.nombre = "Un nombre de los mas largos";
	otra = ee_red_entra(&c, error, sizeof error);
	PIDE(otra != NULL);
	for (k = 0; k < 400 && !(red_sala(mn)->sitio[1].tipo == EE_RED_PERSONA &&
		red_sala(mn)->sitio[1].listo); k++) {
		menu_avanza(mn, 0.01f);
		ee_red_atiende(otra, ee_red_ahora());
		while (ee_red_sucede(otra, &suceso))
			if (suceso.que == EE_RED_HAY_OPCIONES)
				ee_red_comprobado(otra, ee_red_mira(otra)->revision, EE_RED_BIEN);
		if (k == 100)
			ee_red_pon_listo(otra, 1);
		ee_red_espera(otra, 2);
	}
	PIDE(red_sala(mn)->sitio[1].tipo == EE_RED_PERSONA && red_sala(mn)->sitio[1].listo);
	PIDE(menu_cabe(mn) == 0 && ee_red_puede_empezar(mn->red.r, NULL));
	ee_red_cierra(otra);
	otra = NULL;
	for (k = 0; k < 400 && red_sala(mn)->sitio[1].tipo == EE_RED_PERSONA; k++) {
		menu_avanza(mn, 0.01f);
		ee_red_espera(mn->red.r, 2);
	}
	PIDE(red_sala(mn)->sitio[1].tipo != EE_RED_PERSONA && mn->red.n_mensajes > 0);
	PIDE(clic_menu(mn, MENU_ID_VOLVER, 50) == 0 && mn->pantalla == MENU_RED && !mn->red.r);
	rc = 0;
fin:
	ee_red_cierra(otra);
	mn->red.puerto = antes.puerto;
	mn->red.sin_busca = antes.sin_busca;
	memcpy(mn->red.escucha_ip, antes.escucha_ip, sizeof antes.escucha_ip);
	return menu_salta_a(mn, "inicio", 0) == 0 ? rc : -1;
}

static void dice_menu(play_menu *mn, const char *texto)
{
	teclas_menu(mn, EE_PLAY_TECLA_INTRO, 1);
	for (; *texto; texto++)
		teclas_menu(mn, (unsigned char)*texto, 1);
	teclas_menu(mn, EE_PLAY_TECLA_INTRO, 1);
}

/* La charla y los trucos en una partida a solas ya abierta, que se queda ganada. */
static int comprueba_trucos(play_menu *mn)
{
	play_game *g = mn->g;
	ee_sk_match *m = &g->skirmish;
	float *mio = m->stock[mi_equipo], antes[7], otro[7];
	int k, rc = -1, curada = -1, ajena = -1;
	size_t i;

	PIDE(!g->en_red && !m->guion && mn->pantalla == MENU_JUEGO && m->n_jugadores > 1);
	memcpy(antes, mio, sizeof antes);
	memcpy(otro, m->stock[1], sizeof otro);
	/* Esc lo deja; lo que se escribe no son teclas de la partida */
	teclas_menu(mn, EE_PLAY_TECLA_INTRO, 1);
	PIDE(mn->red.escribe && menu_escribe(mn));
	teclas_menu(mn, 'p', 1);
	PIDE(mn->pantalla == MENU_JUEGO && !strcmp(mn->red.chat, "p"));
	teclas_menu(mn, EE_PLAY_TECLA_ESC, 1);
	PIDE(!mn->red.escribe && mn->pantalla == MENU_JUEGO && mn->red.n_mensajes == 0);
	/* un mensaje cualquiera sale en la pantalla y no cambia nada */
	dice_menu(mn, "hola a todos");
	PIDE(!mn->red.escribe && mn->red.n_mensajes == 1 && strstr(mn->red.mensaje[0].texto, "hola a todos"));
	PIDE(!memcmp(antes, mio, sizeof antes));
	/* los trucos, sin distinguir mayusculas ni espacios; solo para uno */
	dice_menu(mn, " You  said WOOD ");
	PIDE(mio[EE_RESOURCE_WOOD] == antes[EE_RESOURCE_WOOD] + 1000.0f &&
		mio[EE_RESOURCE_FOOD] == antes[EE_RESOURCE_FOOD] && mn->red.n_mensajes == 3);
	/* en red es solo un mensaje, y tampoco vale si se corto la conexion */
	g->en_red = 1;
	{
		char respuesta[400];

		PIDE(!trucos_prueba(g, "atm", respuesta, sizeof respuesta));
		dice_menu(mn, "atm");
		PIDE(!mn->red.escribe && mio[EE_RESOURCE_GOLD] == antes[EE_RESOURCE_GOLD]);
	}
	g->en_red = 0;
	mn->pantalla = MENU_JUEGO;
	dice_menu(mn, "the big dig");
	for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++)
		PIDE(mio[k] == 0.0f);
	dice_menu(mn, "my name is methos");
	for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++)
		PIDE(mio[k] == 100000.0f);
	PIDE(!memcmp(otro, m->stock[1], sizeof otro));
	if (ee_sk_has_fog(m))
		for (k = 0; k < 16; k++)
			PIDE(ee_sk_seen(m, mi_equipo, (float)(m->width * (k % 4 * 2 + 1)) / 8.0f,
				(float)(m->height * (k / 4 * 2 + 1)) / 8.0f) != EE_SIN_EXPLORAR);
	for (i = 0; i < m->n_entities; i++) {
		if (!m->entities[i].alive || m->entities[i].building)
			continue;
		if (m->entities[i].team == mi_equipo && curada < 0)
			curada = (int)i;
		else if (m->entities[i].team != mi_equipo && ajena < 0)
			ajena = (int)i;
	}
	if (curada >= 0)
		m->entities[curada].hp *= 0.5f;
	if (ajena >= 0)
		m->entities[ajena].hp *= 0.5f;
	dice_menu(mn, "coffee train");
	PIDE(curada < 0 || m->entities[curada].hp == m->entities[curada].max_hp);
	PIDE(ajena < 0 || m->entities[ajena].hp < m->entities[ajena].max_hp);
	dice_menu(mn, "display cheats");
	PIDE(mn->red.n_mensajes == RED_MENSAJES);
	dice_menu(mn, "win");
	PIDE(resultado_local(g) > 0);
	rc = 0;
fin:
	g->en_red = 0;
	return rc;
}

int comprueba_lista_menu(play_menu *mn)
{
	int i, malos = 0, con_varios = 0, con_muchos = 0;

	for (i = 0; i < mn->n_mapas; i++) {
		menu_elige_mapa(mn, i);
		menu_lee_previa(mn);
		if (mn->previa_estado < 0) {
			ee_warn("no se puede leer el mapa '%s' de '%s'",
				mn->mapas[i].ruta ? mn->mapas[i].ruta : "", mn->mapas[i].archivo);
			malos++;
		}
	}
	printf("mapas legibles: %d de %d\n", mn->n_mapas - malos, mn->n_mapas);
	if (malos || !mn->n_mapas)
		return -1;
	menu_elige_mapa(mn, 0);
	if (comprueba_pantallas(mn) != 0)
		return -1;
	if (comprueba_red(mn) != 0) {
		ee_warn("fallan las pantallas de la partida en red");
		return -1;
	}
	/* una partida en cada mapa, una detras de otra; antes se ha elegido uno aleatorio */
	mn->eleccion.aleatorio = 0;
	for (i = 0; i < mn->n_mapas; i++) {
		if (menu_salta_a(mn, "inicio", 0) != 0)
			return -1;
		menu_elige_mapa(mn, i);
		mn->eleccion.epocas_mapa = 1;
		mn->eleccion.epoca_final = 0;
		if (menu_salta_a(mn, "juego", 5) != 0 || !mn->hay_partida ||
			mn->g->skirmish.n_entities == 0) {
			ee_warn("no se puede jugar en '%s'", mn->mapas[i].archivo);
			return -1;
		}
		if (!jugadores_en_su_sitio(mn->g, &con_varios)) {
			ee_warn("los jugadores de '%s' no son los del mapa", mn->mapas[i].ruta ?
				mn->mapas[i].ruta : mn->mapas[i].archivo);
			return -1;
		}
		if (i == 0 && comprueba_trucos(mn) != 0) {
			ee_warn("fallan la charla o los trucos");
			return -1;
		}
		/* con mas de ocho las filas van mas juntas: las pantallas tienen que caber */
		if (mn->g->skirmish.n_jugadores > 8) {
			con_muchos++;
			teclas_menu(mn, EE_PLAY_TECLA_F6, 1);
			if (mn->pantalla != MENU_DIPLOMACIA || menu_cabe(mn) != 0 ||
				menu_salta_a(mn, "jugadores", 0) != 0 || menu_cabe(mn) != 0 || sala_cabe(mn) != 0)
				return -1;
		}
	}
	if (con_muchos)
		printf("menu: ok; %d mapas con mas de ocho jugadores\n", con_muchos);
	printf("menu: ok; una partida abierta en cada mapa, %d con mas de dos jugadores\n",
		con_varios);
	return 0;
}
