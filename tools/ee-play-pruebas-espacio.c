/* SPDX-License-Identifier: GPL-3.0-only */
/* Comprobaciones del espacio de The Art of Conquest: el muelle, las naves, la torreta y el
 * portaaviones, en un mapa de prueba con un vacio entre dos tierras. */
#include "ee-play.h"
#include "ee/ee.h"
#include "ee/skirmish.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ANCHO 140.0f
#define ALTO 64.0f
#define BORDE_0 36.0f
#define BORDE_1 104.0f

enum {
	NAVE_CAPITAL = 730, TRANSPORTE = 756, CORBETA = 757, GARROTE = 20,
	EPOCA_ESPACIAL = 14
};

/* Falla diciendo donde. */
#define PIDE(condicion) do { \
	if (!(condicion)) { \
		printf("  espacio, linea %d: %s\n", __LINE__, #condicion); \
		return -1; \
	} \
} while (0)

static float relieve_llano(const void *datos, float x, float y)
{
	(void)datos;
	(void)x;
	(void)y;
	return 0.0f;
}

static int suelo_vacio(const void *datos, float x, float y)
{
	(void)datos;
	(void)y;
	return x > BORDE_0 && x < BORDE_1 ? EE_SK_SUELO_ESPACIO : EE_SK_SUELO_TIERRA;
}

static void pasa(ee_sk_match *m, float segundos)
{
	int paso, n = (int)(segundos * 10.0f + 0.5f);

	for (paso = 0; paso < n; paso++)
		ee_sk_update(m, 0.1f);
}

static void empieza_en(const play_game *g, ee_sk_match *m, unsigned epoca)
{
	int team, r;

	ee_sk_init(m, &g->economy, ANCHO, ALTO, EE_PLAY_RATE_SCALE);
	ee_sk_set_techtree(m, &g->techtree);
	m->relieve = relieve_llano;
	ee_sk_set_ground(m, suelo_vacio, NULL);
	m->epoch[0] = m->epoch[1] = epoca;
	ee_sk_start(m);
	m->ia_parada = 1;
	for (team = 0; team < 2; team++)
		for (r = 0; r < 7; r++)
			m->stock[team][r] = 20000.0f;
	pasa(m, 0.1f);
}

static void empieza(const play_game *g, ee_sk_match *m)
{
	empieza_en(g, m, EPOCA_ESPACIAL);
}

static int en_el_vacio(const ee_sk_entity *e)
{
	return e->x > BORDE_0 && e->x < BORDE_1;
}

static int el_de_tipo(const ee_sk_match *m, uint32_t tipo)
{
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].type_id == tipo)
			return (int)i;
	return -1;
}

static int prueba_muelle(const play_game *g, ee_sk_match *m)
{
	static const uint32_t naves[] = { NAVE_CAPITAL, EE_SK_SPACE_CARRIER_ID, TRANSPORTE, CORBETA };
	float x = BORDE_0 + 1.0f, y = 20.0f, vida;
	int obrero, muelle, i, k;

	empieza(g, m);
	PIDE(ee_sk_has_space(m));
	/* ni en tierra ni lejos de ella, y una casa no cabe donde va el */
	PIDE(ee_sk_build_state(m, 0, EE_SK_SPACE_DOCK_ID, 20.0f, 10.0f, NULL) == EE_SK_OBRA_SIN_BORDE);
	PIDE(ee_sk_build_state(m, 0, EE_SK_SPACE_DOCK_ID, 60.0f, 20.0f, NULL) == EE_SK_OBRA_SIN_BORDE);
	PIDE(ee_sk_build_state(m, 0, EE_SK_SPACE_TURRET_ID, 20.0f, 10.0f, NULL) == EE_SK_OBRA_SIN_BORDE);
	PIDE(ee_sk_find_site(m, EE_SK_SPACE_DOCK_ID, 0, 6, &x, &y) == 0 && x > BORDE_0);
	PIDE(ee_sk_build_state(m, 0, EE_SK_HOUSE_ID, x, y, NULL) == EE_SK_OBRA_SOBRE_ESPACIO);
	PIDE(ee_sk_build_state(m, 0, EE_SK_DOCK_ID, x, y, NULL) == EE_SK_OBRA_SOBRE_ESPACIO);
	/* solo en la ultima epoca */
	m->epoch[0] = EPOCA_ESPACIAL - 1;
	PIDE(ee_sk_build_state(m, 0, EE_SK_SPACE_DOCK_ID, x, y, NULL) == EE_SK_OBRA_NO_DISPONIBLE);
	m->epoch[0] = EPOCA_ESPACIAL;
	/* lo levanta un ciudadano desde el borde */
	obrero = el_de_tipo(m, EE_SK_CITIZEN_ID);
	PIDE(obrero >= 0);
	muelle = ee_sk_order_build(m, 0, &obrero, 1, EE_SK_SPACE_DOCK_ID, x, y);
	PIDE(muelle >= 0);
	pasa(m, 90.0f);
	PIDE(!m->entities[muelle].under_construction && !en_el_vacio(&m->entities[obrero]));
	/* y hace las cuatro naves, que salen al vacio y no lo dejan */
	for (k = 0; k < 4; k++)
		PIDE(ee_sk_queue(m, 0, naves[k]) == 0);
	PIDE(ee_sk_queue(m, 0, EE_SK_SPACE_FIGHTER_ID) != 0); /* esos, el portaaviones */
	pasa(m, 200.0f);
	for (k = 0; k < 4; k++) {
		i = el_de_tipo(m, naves[k]);
		PIDE(i >= 0 && ee_sk_is_spaceship(m, &m->entities[i]) && !ee_sk_is_ship(m, &m->entities[i]));
		PIDE(en_el_vacio(&m->entities[i]));
		ee_sk_order_move(m, 0, &i, 1, 120.0f, 10.0f + 12.0f * (float)k);
	}
	pasa(m, 40.0f);
	for (k = 0; k < 4; k++) {
		i = el_de_tipo(m, naves[k]);
		PIDE(en_el_vacio(&m->entities[i]) && m->entities[i].x > BORDE_1 - 6.0f);
	}
	/* repara las que tiene cerca */
	i = el_de_tipo(m, CORBETA);
	ee_sk_order_move(m, 0, &i, 1, x + 2.0f, y);
	pasa(m, 40.0f);
	vida = m->entities[i].hp = 0.3f * m->entities[i].max_hp;
	pasa(m, 20.0f);
	PIDE(m->entities[i].hp > vida + 1.0f);
	return 0;
}

static int prueba_transporte(const play_game *g, ee_sk_match *m)
{
	int tropa[4], nave, i, quedan = 0, lleno;

	empieza(g, m);
	nave = ee_sk_spawn(m, TRANSPORTE, 0, 60.0f, 30.0f);
	lleno = ee_sk_spawn(m, EE_SK_SPACE_CARRIER_ID, 0, 60.0f, 50.0f);
	for (i = 0; i < 4; i++)
		tropa[i] = ee_sk_spawn(m, GARROTE, 0, 28.0f + (float)i, 30.0f);
	pasa(m, 0.1f);
	PIDE(ee_sk_transport_slots(m, &m->entities[nave]) == 30);
	PIDE(ee_sk_transport_slots(m, &m->entities[lleno]) == 0);
	PIDE(ee_sk_order_board(m, 0, &lleno, 1, nave) == 0);
	PIDE(ee_sk_order_board(m, 0, tropa, 4, nave) == 4);
	pasa(m, 30.0f);
	PIDE(m->entities[nave].dentro == 4 && en_el_vacio(&m->entities[nave]));
	PIDE(ee_sk_order_unload(m, 0, &nave, 1, 0, BORDE_1 + 8.0f, 40.0f) == 1);
	pasa(m, 45.0f);
	for (i = 0; i < 4; i++)
		quedan += m->entities[tropa[i]].alive && !ee_sk_aboard(&m->entities[tropa[i]]) &&
			m->entities[tropa[i]].x > BORDE_1;
	PIDE(quedan == 4 && m->entities[nave].dentro == 0);
	return 0;
}

static int prueba_portaaviones(const play_game *g, ee_sk_match *m)
{
	int nave, caza, blanco;
	float vida;

	empieza(g, m);
	nave = ee_sk_spawn(m, EE_SK_SPACE_CARRIER_ID, 0, 60.0f, 30.0f);
	pasa(m, 0.1f);
	PIDE(ee_sk_is_factory_ship(&m->entities[nave]) && !ee_sk_is_carrier(&m->entities[nave]));
	PIDE(ee_sk_produces(&m->entities[nave]) && !ee_sk_is_air_base(m, nave));
	PIDE(ee_sk_queue(m, 0, EE_SK_SPACE_FIGHTER_ID) == 0);
	pasa(m, 40.0f);
	caza = el_de_tipo(m, EE_SK_SPACE_FIGHTER_ID);
	/* se queda en el aire, junto a la nave y sin gastar combustible */
	PIDE(caza >= 0 && m->entities[caza].aire == EE_AIR_HOVER && !ee_sk_hidden(m, &m->entities[caza]));
	PIDE(fabsf(m->entities[caza].x - m->entities[nave].x) < 6.0f);
	pasa(m, 90.0f);
	PIDE(m->entities[caza].alive && m->entities[caza].altura > 0.0f);
	blanco = ee_sk_spawn(m, CORBETA, 1, 75.0f, 30.0f);
	vida = m->entities[blanco].hp;
	PIDE(ee_sk_can_hit(m, &m->entities[caza], &m->entities[blanco]));
	ee_sk_order_attack(m, 0, &caza, 1, blanco);
	pasa(m, 15.0f);
	PIDE(m->entities[blanco].hp < vida);
	return 0;
}

static int prueba_torreta(const play_game *g, ee_sk_match *m)
{
	float x = BORDE_0 + 1.0f, y = 30.0f, vida;
	int torreta, nave, capital, soldado;

	empieza(g, m);
	PIDE(ee_sk_find_site(m, EE_SK_SPACE_TURRET_ID, 0, 6, &x, &y) == 0 && x > BORDE_0);
	torreta = ee_sk_spawn(m, EE_SK_SPACE_TURRET_ID, 0, x, y);
	nave = ee_sk_spawn(m, CORBETA, 1, x + 5.0f, y);
	vida = m->entities[nave].hp;
	pasa(m, 10.0f);
	PIDE(m->entities[torreta].alive && (!m->entities[nave].alive || m->entities[nave].hp < vida));
	/* la nave capital alcanza lo que hay junto al borde, y nadie sale a pie a por ella */
	capital = ee_sk_spawn(m, NAVE_CAPITAL, 1, 70.0f, 50.0f);
	soldado = ee_sk_spawn(m, GARROTE, 0, 30.0f, 50.0f);
	ee_sk_order_attack(m, 0, &soldado, 1, capital);
	pasa(m, 15.0f);
	PIDE(!m->entities[soldado].alive || !en_el_vacio(&m->entities[soldado]));
	vida = m->entities[torreta].hp;
	ee_sk_order_attack(m, 1, &capital, 1, torreta);
	pasa(m, 25.0f);
	PIDE(!m->entities[torreta].alive || m->entities[torreta].hp < vida);
	return 0;
}

/* El teletransportador salva el vacio, y gasta todo su poder. */
static int prueba_teletransportador(const play_game *g, ee_sk_match *m)
{
	int tropa[6], sitio, i, n = 0;
	float x = 14.0f, y = 40.0f;

	empieza(g, m);
	PIDE(ee_sk_find_site(m, EE_SK_TELEPORTER_ID, 1, 20, &x, &y) == 0);
	sitio = ee_sk_spawn(m, EE_SK_TELEPORTER_ID, 0, x, y);
	for (i = 0; i < 6; i++)
		tropa[i] = ee_sk_spawn(m, GARROTE, 0, 26.0f + (float)i, 40.0f);
	pasa(m, 0.1f);
	PIDE(ee_sk_transport_slots(m, &m->entities[sitio]) == 15);
	PIDE(ee_sk_teleport_state(m, 0, sitio, BORDE_1 + 10.0f, 30.0f) == EE_SK_TELE_VACIO);
	PIDE(ee_sk_order_board(m, 0, tropa, 6, sitio) == 6);
	pasa(m, 30.0f);
	PIDE(m->entities[sitio].dentro == 6);
	PIDE(ee_sk_teleport_state(m, 0, sitio, BORDE_1 + 10.0f, 30.0f) == EE_SK_TELE_SIN_PODER);
	pasa(m, 25.0f);
	PIDE(ee_sk_teleport_state(m, 0, sitio, 0.5f * ANCHO, 30.0f) == EE_SK_TELE_SUELO);
	PIDE(ee_sk_teleport_state(m, 1, sitio, BORDE_1 + 10.0f, 30.0f) == EE_SK_TELE_NO);
	PIDE(ee_sk_order_unload(m, 0, &sitio, 1, 0, BORDE_1 + 10.0f, 30.0f) == 1);
	for (i = 0; i < 6; i++)
		n += m->entities[tropa[i]].x > BORDE_1 && !ee_sk_aboard(&m->entities[tropa[i]]);
	PIDE(n == 6 && m->entities[sitio].dentro == 0 && !(m->entities[sitio].poder > 0.0f));
	pasa(m, 1.0f);
	return 0;
}

/* La empalizada con su puerta, y las granjas que pasan a trabajar solas. */
static int prueba_madera_y_granjas(const play_game *g, ee_sk_match *m)
{
	enum { MEJORA_GRANJA = 15036 };
	uint32_t tec;
	int obrero, puerta, granja, granero, i, n = 0;
	float x = 18.0f, y = 40.0f, antes, da;

	/* quien empieza en la ultima epoca ya trae la mejora: aqui se llega a ella */
	empieza_en(g, m, EPOCA_ESPACIAL - 1);
	m->epoch[0] = EPOCA_ESPACIAL;
	obrero = el_de_tipo(m, EE_SK_CITIZEN_ID);
	PIDE(ee_sk_order_wall_of(m, 0, &obrero, 1, 1, 20.0f, 24.0f, 26.0f, 18.0f) > 5);
	for (i = 0; i < (int)m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].muro) {
			PIDE(m->entities[i].type_id == EE_SK_WOOD_WALL_ID);
			m->entities[i].under_construction = 0;
			m->entities[i].hp = m->entities[i].max_hp;
			n++;
		}
	ee_sk_walls_refresh(m);
	puerta = ee_sk_order_gate(m, 0, &obrero, 1, 23.0f, 21.0f);
	PIDE(n > 5 && puerta >= 0 && m->entities[puerta].type_id == EE_SK_WOOD_GATE_ID);
	PIDE(ee_sk_available(m, 0, EE_SK_WOOD_TOWER_ID));
	PIDE(ee_sk_find_site(m, EE_SK_GRANARY_ID, 1, 20, &x, &y) == 0);
	granero = ee_sk_spawn(m, EE_SK_GRANARY_ID, 0, x, y);
	PIDE(granero >= 0 && ee_sk_farm_site(m, 0, &x, &y));
	granja = ee_sk_spawn(m, EE_SK_FARM_ID, 0, x, y);
	m->estorbos_cambio = 1;
	pasa(m, 0.2f);
	PIDE(m->entities[granja].source >= 0);
	PIDE(ee_sk_current(m, 0, EE_SK_FARM_ID) == EE_SK_FARM_ID);
	/* la mejora del granero, con todas las que pide antes */
	for (i = 0; i < 12 && !ee_sk_research_done(m, 0, MEJORA_GRANJA); i++) {
		const ee_tech_node *nodo = ee_techtree_get(&g->techtree, MEJORA_GRANJA);

		while (nodo && nodo->requires_tech && !ee_sk_research_done(m, 0, nodo->requires_tech))
			nodo = ee_techtree_get(&g->techtree, nodo->requires_tech);
		PIDE(nodo != NULL);
		tec = nodo->tech_id;
		PIDE(ee_sk_queue_research(m, 0, tec) == 0);
		pasa(m, ee_sk_research_time(m, tec) + 1.0f);
	}
	PIDE(m->entities[granja].type_id == EE_SK_ROBOT_FARM_ID && m->entities[granja].source < 0);
	PIDE(ee_sk_current(m, 0, EE_SK_FARM_ID) == EE_SK_ROBOT_FARM_ID);
	PIDE(ee_sk_available(m, 0, EE_SK_ROBOT_FARM_ID) && !ee_sk_available(m, 0, EE_SK_FARM_ID));
	antes = (float)m->recogido[0];
	pasa(m, 60.0f);
	da = 60.0f * ee_sk_robot_farm_rate(m, 0);
	PIDE(da > 1.0f && fabsf((float)m->recogido[0] - antes - da) < 0.05f * da + 1.0f);
	return 0;
}

int comprueba_espacio(play_game *g)
{
	static const struct {
		const char *nombre;
		int (*prueba)(const play_game *g, ee_sk_match *m);
	} pruebas[] = {
		{ "muelle", prueba_muelle },
		{ "transporte", prueba_transporte },
		{ "portaaviones", prueba_portaaviones },
		{ "torreta", prueba_torreta },
		{ "teletransportador", prueba_teletransportador },
		{ "madera y granjas", prueba_madera_y_granjas },
	};
	ee_sk_match *m;
	size_t i;
	int rc = 0;

	/* en el juego base no hay espacio */
	if (!g->has_techtree || !g->has_economy || !ee_economy_get(&g->economy, EE_SK_SPACE_DOCK_ID))
		return 0;
	m = (ee_sk_match *)ee_calloc(1, sizeof *m);
	for (i = 0; i < sizeof pruebas / sizeof pruebas[0]; i++) {
		if (pruebas[i].prueba(g, m) != 0) {
			printf("  espacio: falla %s\n", pruebas[i].nombre);
			rc = -1;
		}
		ee_sk_free(m);
	}
	free(m);
	return rc;
}
