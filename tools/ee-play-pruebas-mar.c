/* SPDX-License-Identifier: GPL-3.0-only */
/* Comprobaciones de los puertos, la pesca, los transportes, la guerra en el mar y el
 * comercio, en un mapa de prueba con dos costas y un canal entre ellas. */
#include "ee-play-hud.h"
#include "ee-play-navega.h"
#include "ee/ee.h"
#include "ee/skirmish.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* El canal va de arriba abajo del mapa: a la izquierda, el equipo 0; a la derecha, el 1. */
#define ANCHO 140.0f
#define ALTO 64.0f
#define COSTA_0 36.0f
#define COSTA_1 104.0f

enum {
	PESQUERO = 108, PESQUERO_2 = 109, FRAGATA = 242, TRANSPORTE = 313, TRANSPORTE_2 = 110,
	ACORAZADO = 115, GALERA = 97, GARROTE = 20, LANZA = 24,
	SUBMARINO = 250, SUBMARINO_NUCLEAR = 133, CORSAIR = 85, F14 = 80, CAZA = 72,
	MEJORA_PORTAAVIONES = 13055, MEJORA_F14 = 12025,
	MEJORA_TRANSPORTE = 3081, MEJORA_PESQUERO = 4009
};

/* Falla diciendo donde. */
#define PIDE(condicion) do { \
	if (!(condicion)) { \
		printf("  mar, linea %d: %s\n", __LINE__, #condicion); \
		return -1; \
	} \
} while (0)

static float relieve_canal(const void *datos, float x, float y)
{
	(void)datos;
	(void)y;
	return x > COSTA_0 && x < COSTA_1 ? -0.5f : 0.2f;
}

static int suelo_canal(const void *datos, float x, float y)
{
	return relieve_canal(datos, x, y) < 0.0f ? EE_SK_SUELO_AGUA : EE_SK_SUELO_TIERRA;
}

/* Partida nueva en el canal, con las dos capitales y el rival parado. */
static void empieza(const play_game *g, ee_sk_match *m, unsigned epoca)
{
	int team, r;

	ee_sk_init(m, &g->economy, ANCHO, ALTO, EE_PLAY_RATE_SCALE);
	ee_sk_set_techtree(m, &g->techtree);
	m->relieve = relieve_canal;
	ee_sk_set_ground(m, suelo_canal, NULL);
	m->epoch[0] = m->epoch[1] = epoca;
	ee_sk_start(m);
	m->ia_parada = 1;
	for (team = 0; team < EE_SK_TEAMS; team++)
		for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++)
			m->stock[team][r] = 20000.0f;
}

static void pasa(ee_sk_match *m, float segundos);
static void elige(play_game *g, int cual);
static int pon_puerto(ee_sk_match *m, int team, float y);

/* Los jugadores 1 y 2, aliados contra un tercero: el barco gana la mitad mas y el puerto del
 * otro, la cuarta parte. */
static int prueba_comercio_aliado(const play_game *g, ee_sk_match *m)
{
	static const int bando[3] = { 1, 1, 2 };
	float antes[2], gana[2];
	int capital[2], a, b, barco, r;

	empieza(g, m, 1);
	memcpy(capital, m->capital, sizeof capital);
	PIDE(ee_sk_set_players(m, 3, bando, 0) == 0);
	memcpy(m->capital, capital, sizeof capital);
	m->epoch[2] = 1;
	PIDE(ee_sk_spawn(m, EE_SK_CAPITAL_ID, 2, 110.0f, 32.0f) >= 0);
	m->ia_parada = 1;
	m->source_mask = ~0u;
	a = pon_puerto(m, 0, 6.0f);
	b = pon_puerto(m, 1, 58.0f);
	PIDE(a >= 0 && b >= 0 && ee_sk_trade_allowed(m, 0, 1) && !ee_sk_trade_allowed(m, 0, 2));
	barco = ee_sk_spawn(m, EE_SK_MERCHANT_ID, 0, 60.0f, 8.0f);
	PIDE(barco >= 0);
	m->entities[barco].puerto[0] = a;
	PIDE(ee_sk_order_trade(m, 0, &barco, 1, b, NULL) == 1);
	PIDE(ee_sk_order_trade_resource(m, 0, &barco, 1, EE_RESOURCE_IRON) == 1);
	for (r = 0; r < 2; r++)
		antes[r] = m->stock[r][EE_RESOURCE_IRON];
	pasa(m, 400.0f);
	for (r = 0; r < 2; r++)
		gana[r] = m->stock[r][EE_RESOURCE_IRON] - antes[r];
	PIDE(gana[1] > 0.0f && fabsf(gana[0] - 6.0f * gana[1]) < 0.02f * gana[0]);
	return 0;
}

static void pasa(ee_sk_match *m, float segundos)
{
	int paso, n = (int)(segundos * 10.0f + 0.5f);

	for (paso = 0; paso < n; paso++)
		ee_sk_update(m, 0.1f);
}

/* Un puerto terminado del equipo en su costa, a la altura `y`. */
static int pon_puerto(ee_sk_match *m, int team, float y)
{
	float x = team == 0 ? COSTA_0 + 1.0f : COSTA_1 - 1.0f;
	int i;

	if (ee_sk_find_site(m, EE_SK_DOCK_ID, 0, 6, &x, &y) != 0)
		return -1;
	i = ee_sk_spawn(m, EE_SK_DOCK_ID, team, x, y);
	ee_sk_update(m, 0.1f);
	return i;
}

static int en_el_agua(const ee_sk_entity *e)
{
	return e->x > COSTA_0 && e->x < COSTA_1;
}

static int el_de_tipo(const ee_sk_match *m, uint32_t tipo)
{
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].type_id == tipo)
			return (int)i;
	return -1;
}

static int prueba_puerto(const play_game *g, ee_sk_match *m)
{
	float x = COSTA_0 + 1.0f, y = 20.0f, vida;
	int obrero, puerto, barco, soldado, paso, mar;
	uint32_t ids[EE_SK_ROSTER_MAX];
	size_t n, i;

	empieza(g, m, 1);
	/* ni en tierra ni mar adentro; y donde va el, no cabe una casa */
	PIDE(ee_sk_build_state(m, 0, EE_SK_DOCK_ID, 20.0f, 10.0f, NULL) == EE_SK_OBRA_SIN_ORILLA);
	PIDE(ee_sk_build_state(m, 0, EE_SK_DOCK_ID, 60.0f, 20.0f, NULL) == EE_SK_OBRA_SIN_ORILLA);
	PIDE(ee_sk_find_site(m, EE_SK_DOCK_ID, 0, 6, &x, &y) == 0 && x > COSTA_0);
	PIDE(ee_sk_build_state(m, 0, EE_SK_DOCK_ID, x, y, NULL) == EE_SK_OBRA_OK);
	PIDE(ee_sk_build_state(m, 0, EE_SK_HOUSE_ID, x, y, NULL) == EE_SK_OBRA_SOBRE_AGUA);
	/* lo levanta un ciudadano desde la orilla, y cuenta para avanzar de epoca */
	obrero = el_de_tipo(m, EE_SK_CITIZEN_ID);
	PIDE(obrero >= 0 && m->entities[obrero].team == 0);
	puerto = ee_sk_order_build(m, 0, &obrero, 1, EE_SK_DOCK_ID, x, y);
	PIDE(puerto >= 0);
	pasa(m, 90.0f);
	PIDE(!m->entities[puerto].under_construction && m->edificios_nuevos[0] == 1);
	PIDE(!en_el_agua(&m->entities[obrero]));
	/* entrena los barcos de su epoca, que salen al agua */
	n = ee_sk_roster_sea(m, ids, EE_SK_ROSTER_MAX);
	for (i = 0, mar = 0; i < n; i++) {
		if (!ee_sk_trains(m, EE_SK_DOCK_ID, ids[i]) || !ee_sk_available(m, 0, ids[i]))
			continue;
		PIDE(ee_sk_queue(m, 0, ids[i]) == 0);
		mar++;
	}
	PIDE(mar >= 3 && ee_sk_queue(m, 1, PESQUERO) != 0);
	pasa(m, 400.0f);
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive || !ee_sk_is_ship(m, e))
			continue;
		PIDE(e->team == 0 && en_el_agua(e));
		mar--;
	}
	PIDE(mar == 0);
	/* repara a los barcos de cerca, y a los demas no */
	barco = el_de_tipo(m, FRAGATA);
	PIDE(barco >= 0);
	m->entities[barco].hp = vida = 100.0f;
	pasa(m, 10.0f);
	PIDE(fabsf(m->entities[barco].hp - vida - 10.0f) <= 1.0f);
	m->entities[barco].x = m->entities[barco].goal_x = 70.0f;
	vida = m->entities[barco].hp;
	pasa(m, 10.0f);
	PIDE(m->entities[barco].hp == vida);
	/* desde tierra se le puede atacar */
	soldado = ee_sk_spawn(m, GARROTE, 1, 28.0f, 20.0f);
	PIDE(ee_sk_reaches(m, &m->entities[soldado], puerto));
	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && ee_sk_is_ship(m, &m->entities[i]))
			m->entities[i].alive = 0;
	m->entities[puerto].hp = 10.0f;
	ee_sk_order_attack(m, 1, &soldado, 1, puerto);
	for (paso = 0; paso < 600 && m->entities[puerto].alive; paso++)
		ee_sk_update(m, 0.1f);
	PIDE(!m->entities[puerto].alive);
	return 0;
}

static int prueba_pesca(const play_game *g, ee_sk_match *m)
{
	int puerto, barco, cerca, lejos, tierra;
	float antes, x, y;

	empieza(g, m, 1);
	puerto = pon_puerto(m, 0, 30.0f);
	PIDE(puerto >= 0);
	x = m->entities[puerto].x;
	y = m->entities[puerto].y;
	cerca = ee_sk_add_source(m, EE_FISH_ID, EE_RESOURCE_FOOD, x + 8.0f, y, 60.0f);
	lejos = ee_sk_add_source(m, EE_FISH_ID, EE_RESOURCE_FOOD, x + 28.0f, y, 30.0f);
	PIDE(cerca >= 0 && lejos >= 0);
	/* sin puerto no se pescan: no quitan la racion de comida */
	PIDE(!(m->source_mask & (1u << EE_RESOURCE_FOOD)));
	m->source_mask |= 1u << EE_RESOURCE_FOOD;
	barco = ee_sk_spawn(m, PESQUERO, 0, x + 3.0f, y);
	antes = m->stock[0][EE_RESOURCE_FOOD];
	ee_sk_order_gather(m, 0, &barco, 1, cerca);
	PIDE(m->entities[barco].state == EE_SK_GATHER);
	pasa(m, 80.0f);
	PIDE(m->stock[0][EE_RESOURCE_FOOD] >= antes + 19.0f && en_el_agua(&m->entities[barco]));
	/* agotado el banco va al otro, y al acabarse los dos se para sin perder la carga */
	pasa(m, 400.0f);
	PIDE(m->sources[cerca].remaining <= 0.0f && m->sources[lejos].remaining <= 0.0f);
	PIDE(m->entities[barco].state == EE_SK_IDLE);
	PIDE(fabsf(m->stock[0][EE_RESOURCE_FOOD] - antes - 90.0f) < 0.1f);
	/* un ciudadano no pesca, ni un barco tala */
	tierra = el_de_tipo(m, EE_SK_CITIZEN_ID);
	m->sources[cerca].remaining = 100.0f;
	PIDE(!ee_economy_can_gather(ee_economy_get(m->economy, m->entities[tierra].type_id),
		ee_economy_get(m->economy, EE_FISH_ID), 1));
	PIDE(!ee_economy_can_gather(ee_economy_get(m->economy, PESQUERO),
		ee_economy_get(m->economy, 353), 1));
	/* hundido el puerto, espera con la carga a que haya otro */
	ee_sk_order_gather(m, 0, &barco, 1, cerca);
	pasa(m, 5.0f);
	m->entities[puerto].alive = 0;
	pasa(m, 90.0f);
	PIDE(m->entities[barco].state == EE_SK_GATHER && m->entities[barco].carga > 0.0f);
	antes = m->stock[0][EE_RESOURCE_FOOD];
	PIDE(pon_puerto(m, 0, 30.0f) >= 0);
	pasa(m, 30.0f);
	PIDE(m->stock[0][EE_RESOURCE_FOOD] > antes);
	return 0;
}

/* El punto de reunion de un puerto: en el agua van alli; sobre un banco lo pescan, y en
 * tierra se quedan en el agua. */
static int prueba_reunion_mar(const play_game *g, ee_sk_match *m)
{
	const float donde[3][2] = { { 70.0f, 40.0f }, { 50.0f, 30.0f }, { 20.0f, 40.0f } };
	int puerto, banco, caso;

	empieza(g, m, 1);
	puerto = pon_puerto(m, 0, 30.0f);
	PIDE(puerto >= 0);
	banco = ee_sk_add_source(m, EE_FISH_ID, EE_RESOURCE_FOOD, 50.0f, 30.0f, 500.0f);
	PIDE(banco >= 0);
	for (caso = 0; caso < 3; caso++) {
		const ee_sk_entity *e;
		int barco;

		PIDE(ee_sk_order_rally(m, 0, &puerto, 1, donde[caso][0], donde[caso][1],
			caso == 1 ? banco : -1, 0) == 1);
		PIDE(ee_sk_queue(m, 0, PESQUERO) == 0);
		pasa(m, 60.0f);
		barco = el_de_tipo(m, PESQUERO);
		PIDE(barco >= 0);
		e = &m->entities[barco];
		PIDE(en_el_agua(e));
		if (caso == 0)
			PIDE(hypotf(e->x - 70.0f, e->y - 40.0f) < 3.0f);
		PIDE((e->state == EE_SK_GATHER) == (caso == 1));
		m->entities[barco].alive = 0;
	}
	return 0;
}

/* Pone `n` del tipo en tierra, junto a la costa del equipo, y los deja en `lista`. */
static void pon_tropa(ee_sk_match *m, int team, uint32_t tipo, int n, float y, int *lista)
{
	int i;

	for (i = 0; i < n; i++)
		lista[i] = ee_sk_spawn(m, tipo, team, (team == 0 ? COSTA_0 - 6.0f : COSTA_1 + 6.0f) +
			0.6f * (float)(i % 4), y + 0.6f * (float)(i / 4));
}

/* Alguien del otro equipo le pega hasta que cae. */
static void dana_de_prueba(ee_sk_match *m, int cual)
{
	float x = m->entities[cual].x, y = m->entities[cual].y;
	int quien = ee_sk_spawn(m, EE_SK_TOWER_ID, 1, x + 3.0f, y);
	int caza = ee_sk_spawn(m, EE_SK_AA_ID, 1, x - 3.0f, y);

	pasa(m, 8.0f);
	m->entities[quien].alive = m->entities[caza].alive = 0;
}

static int prueba_transporte(const play_game *g, ee_sk_match *m)
{
	int tropa[12], barco, otro, i, a_bordo = 0, poblacion, nuevo, obrero;
	const ee_sk_entity *b;
	float vida;

	empieza(g, m, 1);
	barco = ee_sk_spawn(m, TRANSPORTE, 0, 60.0f, 30.0f);
	pon_tropa(m, 0, GARROTE, 12, 30.0f, tropa);
	pasa(m, 0.1f);
	b = &m->entities[barco];
	PIDE(ee_sk_transport_slots(m, b) == 10 && ee_sk_transport_slots(m, &m->entities[tropa[0]]) == 0);
	poblacion = ee_sk_population(m, 0);
	/* viene a por ellos: diez caben y dos se quedan */
	PIDE(ee_sk_order_board(m, 0, tropa, 12, barco) == 10);
	PIDE(ee_sk_order_board(m, 1, tropa, 12, barco) == 0);
	pasa(m, 25.0f);
	for (i = 0; i < 12; i++)
		a_bordo += ee_sk_aboard(&m->entities[tropa[i]]);
	b = &m->entities[barco];
	PIDE(b->dentro == 10 && a_bordo == 10 && en_el_agua(b));
	PIDE(ee_sk_population(m, 0) == poblacion);
	/* dentro no obedecen, ni se les ataca, ni el transporte hundido deja huecos vivos */
	ee_sk_order_move(m, 0, tropa, 12, 10.0f, 10.0f);
	nuevo = ee_sk_spawn(m, GARROTE, 1, COSTA_0 - 1.0f, 33.0f);
	for (i = 0; i < 12; i++)
		if (ee_sk_aboard(&m->entities[tropa[i]])) {
			PIDE(!ee_sk_can_hit(m, &m->entities[nuevo], &m->entities[tropa[i]]));
			PIDE(m->entities[tropa[i]].state == EE_SK_ABOARD);
		}
	m->entities[nuevo].alive = 0;
	/* la mejora del transporte conserva a quien lleva dentro */
	vida = m->entities[barco].max_hp;
	PIDE(pon_puerto(m, 0, 10.0f) >= 0);
	m->epoch[0] = 2;
	PIDE(ee_sk_queue_research(m, 0, MEJORA_TRANSPORTE) == 0);
	PIDE(ee_sk_order_unload(m, 0, &barco, 1, 0, COSTA_1 + 8.0f, 56.0f) == 1);
	pasa(m, 5.0f);
	i = (int)(ee_sk_research_time(m, MEJORA_TRANSPORTE) + 1.0f);
	for (; i > 0 && m->entities[barco].type_id == TRANSPORTE; i--) {
		if (m->entities[barco].dentro == 10)
			m->entities[barco].goal_x = 70.0f; /* que no llegue antes */
		pasa(m, 1.0f);
	}
	PIDE(m->entities[barco].type_id == TRANSPORTE_2 && m->entities[barco].dentro == 10);
	PIDE(m->entities[barco].max_hp > vida && m->entities[barco].state != EE_SK_ATTACK);
	/* cruza y los deja en la otra orilla, andando hasta donde se pidio */
	PIDE(ee_sk_order_unload(m, 0, &barco, 1, 0, COSTA_1 + 8.0f, 56.0f) == 1);
	pasa(m, 40.0f);
	PIDE(m->entities[barco].dentro == 0 && en_el_agua(&m->entities[barco]));
	for (i = 0, a_bordo = 0; i < 12; i++) {
		const ee_sk_entity *e = &m->entities[tropa[i]];

		PIDE(e->alive && !ee_sk_aboard(e));
		a_bordo += e->x > COSTA_1 && fabsf(e->x - COSTA_1 - 8.0f) < 4.0f;
	}
	PIDE(a_bordo == 10);
	/* hundido, los de dentro mueren con el, y sus huecos no confunden a nadie */
	otro = ee_sk_spawn(m, TRANSPORTE_2, 0, COSTA_1 - 2.0f, 54.0f);
	PIDE(ee_sk_order_board(m, 0, tropa, 12, otro) > 0);
	pasa(m, 25.0f);
	PIDE(m->entities[otro].dentro == 10);
	m->entities[otro].hp = 0.5f;
	nuevo = ee_sk_spawn(m, FRAGATA, 1, m->entities[otro].x - 3.0f, m->entities[otro].y);
	ee_sk_order_attack(m, 1, &nuevo, 1, otro);
	pasa(m, 5.0f);
	PIDE(!m->entities[otro].alive);
	for (i = 0, a_bordo = 0; i < 12; i++)
		a_bordo += m->entities[tropa[i]].alive;
	PIDE(a_bordo == 2);
	/* un ciudadano tambien sube, y desde dentro ni construye ni cuenta como parado */
	obrero = el_de_tipo(m, EE_SK_CITIZEN_ID);
	m->entities[nuevo].alive = 0;
	m->entities[obrero].x = COSTA_0 - 1.0f;
	m->entities[obrero].y = 40.0f;
	otro = ee_sk_spawn(m, TRANSPORTE_2, 0, COSTA_0 + 1.0f, 40.0f);
	PIDE(ee_sk_order_board(m, 0, &obrero, 1, otro) == 1);
	pasa(m, 5.0f);
	PIDE(ee_sk_aboard(&m->entities[obrero]) && !ee_sk_is_builder(m, &m->entities[obrero]));
	PIDE(ee_sk_order_unload(m, 0, &otro, 1, 1, 0.0f, 0.0f) == 1);
	pasa(m, 5.0f);
	PIDE(!ee_sk_aboard(&m->entities[obrero]) && ee_sk_is_builder(m, &m->entities[obrero]));
	PIDE(!en_el_agua(&m->entities[obrero]) && m->entities[otro].state == EE_SK_IDLE);
	return 0;
}

static int prueba_guerra(const play_game *g, ee_sk_match *m)
{
	int fragata, rival, transporte, puerto, soldado, galera, casa;
	float vida, tiempo_casa, tiempo_casa_fragata;

	/* en reposo atacan a los barcos que se acercan, y se persiguen por el agua */
	empieza(g, m, 3);
	fragata = ee_sk_spawn(m, FRAGATA, 0, 60.0f, 20.0f);
	rival = ee_sk_spawn(m, FRAGATA, 1, 64.0f, 20.0f);
	transporte = ee_sk_spawn(m, TRANSPORTE_2, 1, 62.0f, 50.0f);
	pasa(m, 5.0f);
	PIDE(m->entities[fragata].hp < m->entities[fragata].max_hp &&
		m->entities[rival].hp < m->entities[rival].max_hp);
	m->entities[rival].alive = 0;
	PIDE(ee_sk_can_hit(m, &m->entities[fragata], &m->entities[transporte]));
	PIDE(!ee_sk_can_hit(m, &m->entities[transporte], &m->entities[fragata]));
	ee_sk_order_attack(m, 0, &fragata, 1, transporte);
	pasa(m, 60.0f);
	PIDE(!m->entities[transporte].alive && en_el_agua(&m->entities[fragata]));
	/* desde el agua, un puerto y lo que haya a tiro de la orilla; y no sale de ella */
	puerto = pon_puerto(m, 1, 20.0f);
	vida = m->entities[puerto].hp;
	ee_sk_order_attack(m, 0, &fragata, 1, puerto);
	pasa(m, 30.0f);
	PIDE(m->entities[puerto].hp < vida && en_el_agua(&m->entities[fragata]));
	PIDE(ee_sk_reaches(m, &m->entities[fragata], puerto));
	casa = ee_sk_spawn(m, EE_SK_HOUSE_ID, 1, COSTA_1 + 16.0f, 50.0f);
	PIDE(!ee_sk_reaches(m, &m->entities[fragata], casa));
	/* los de tierra no llegan a un barco lejos de la orilla */
	soldado = ee_sk_spawn(m, GARROTE, 1, COSTA_1 + 4.0f, 50.0f);
	m->entities[fragata].x = m->entities[fragata].goal_x = 70.0f;
	PIDE(!ee_sk_reaches(m, &m->entities[soldado], fragata));
	/* las galeras son las que tiran edificios */
	casa = puerto;
	m->entities[fragata].x = COSTA_1 - 6.0f;
	m->entities[fragata].y = 22.0f;
	m->entities[casa].hp = vida;
	ee_sk_order_attack(m, 0, &fragata, 1, casa);
	pasa(m, 20.0f);
	tiempo_casa_fragata = vida - m->entities[casa].hp;
	m->entities[fragata].alive = 0;
	m->entities[casa].hp = vida;
	galera = ee_sk_spawn(m, GALERA, 0, COSTA_1 - 6.0f, 20.0f);
	ee_sk_order_attack(m, 0, &galera, 1, casa);
	pasa(m, 20.0f);
	tiempo_casa = vida - m->entities[casa].hp;
	PIDE(tiempo_casa > 1.5f * tiempo_casa_fragata && tiempo_casa_fragata > 0.0f);
	return 0;
}

static int prueba_comercio(const play_game *g, ee_sk_match *m)
{
	int a, b, c, cerca, barco, otros[4], motivo, i;
	float antes[7], minuto, para;
	const ee_sk_entity *e;
	ee_sk_ruta ruta;

	/* las cuentas: siempre compensa el puerto lejano, y por debajo del minimo no hay nada */
	for (minuto = 0.0f, i = (int)EE_COMERCIO_MINIMO; i <= (int)EE_COMERCIO_MAXIMO; i += 10) {
		PIDE(ee_comercio_por_minuto((float)i, EE_RESOURCE_GOLD, 1, 4.2f) > minuto);
		minuto = ee_comercio_por_minuto((float)i, EE_RESOURCE_GOLD, 1, 4.2f);
	}
	PIDE(ee_comercio_viaje(EE_COMERCIO_MINIMO - 1.0f, EE_RESOURCE_GOLD, 1) == 0.0f);
	PIDE(ee_comercio_viaje(60.0f, EE_RESOURCE_NONE, 1) == 0.0f);
	/* con cuatro barcos en la ruta la mercancia es la misma que con tres */
	PIDE(fabsf(4.0f * ee_comercio_viaje(60.0f, EE_RESOURCE_WOOD, 4) -
		3.0f * ee_comercio_viaje(60.0f, EE_RESOURCE_WOOD, 3)) < 0.01f);
	empieza(g, m, 1);
	/* con uno mismo y no con el enemigo, y el puerto lejano propio no se queda nada */
	PIDE(ee_sk_trade_allowed(m, 0, 0) && !ee_sk_trade_allowed(m, 0, 1));
	PIDE(ee_sk_trade_multiplier(m, 0, 0, &para) == 1.0f && para == 0.0f);
	/* sin la racion de la capital, que da de lo que no hay en el mapa */
	m->source_mask = ~0u;
	a = pon_puerto(m, 0, 6.0f);
	cerca = pon_puerto(m, 0, 14.0f);
	b = pon_puerto(m, 0, 58.0f);
	c = pon_puerto(m, 1, 30.0f);
	PIDE(a >= 0 && b >= 0 && c >= 0 && cerca >= 0);
	/* el mercante sale del puerto y lo toma por suyo */
	PIDE(ee_sk_queue(m, 0, EE_SK_MERCHANT_ID) == 0);
	pasa(m, 50.0f);
	barco = el_de_tipo(m, EE_SK_MERCHANT_ID);
	PIDE(barco >= 0 && ee_sk_is_ship(m, &m->entities[barco]) && en_el_agua(&m->entities[barco]));
	PIDE(m->entities[barco].puerto[0] >= 0);
	m->entities[barco].puerto[0] = a;
	m->entities[barco].hp = m->entities[barco].max_hp;
	/* ni con el rival, ni al de al lado */
	PIDE(ee_sk_order_trade(m, 0, &barco, 1, c, &motivo) == 0 && motivo == EE_SK_RUTA_NO_DEJA);
	PIDE(ee_sk_order_trade(m, 0, &barco, 1, cerca, &motivo) == 0 && motivo == EE_SK_RUTA_CERCA);
	PIDE(ee_sk_order_trade(m, 0, &barco, 1, b, &motivo) == 1 && motivo == EE_SK_RUTA_OK);
	PIDE(ee_sk_order_trade_resource(m, 0, &barco, 1, EE_RESOURCE_IRON) == 1);
	PIDE(ee_sk_trade_route(m, &m->entities[barco], &ruta) == 1 && ruta.barcos == 1);
	PIDE(ruta.celdas > 48.0f && ruta.celdas < 62.0f);
	/* da lo que dice el panel, del recurso elegido y de ninguno mas */
	memcpy(antes, m->stock[0], sizeof antes);
	pasa(m, 600.0f);
	minuto = (m->stock[0][EE_RESOURCE_IRON] - antes[EE_RESOURCE_IRON]) / 10.0f;
	PIDE(minuto > 0.85f * ruta.por_minuto && minuto < 1.1f * ruta.por_minuto);
	PIDE(m->stock[0][EE_RESOURCE_GOLD] == antes[EE_RESOURCE_GOLD]);
	/* cambiar de recurso en marcha no toca lo que ya lleva */
	for (i = 0; i < 600 && !(m->entities[barco].carga > 0.0f); i++)
		pasa(m, 0.1f);
	e = &m->entities[barco];
	PIDE(e->carga > 0.0f && e->carga_tipo == EE_RESOURCE_IRON);
	PIDE(ee_sk_order_trade_resource(m, 0, &barco, 1, EE_RESOURCE_FOOD) == 1);
	PIDE(ee_sk_order_trade_resource(m, 0, &barco, 1, EE_RESOURCE_ALL) == 0);
	antes[EE_RESOURCE_IRON] = m->stock[0][EE_RESOURCE_IRON];
	antes[EE_RESOURCE_FOOD] = m->stock[0][EE_RESOURCE_FOOD];
	/* la mejora del transporte, en plena ruta: mas vida, y ni ruta ni carga cambian */
	para = m->entities[barco].max_hp;
	PIDE(ee_sk_merchant_look(m, 0) == EE_MERCHANT_LOOK_OLD_ID);
	m->epoch[0] = 2;
	PIDE(ee_sk_queue_research(m, 0, MEJORA_TRANSPORTE) == 0);
	pasa(m, ee_sk_research_time(m, MEJORA_TRANSPORTE) + 1.0f);
	e = &m->entities[barco];
	PIDE(ee_sk_research_done(m, 0, MEJORA_TRANSPORTE) && e->max_hp > para);
	PIDE(e->type_id == EE_SK_MERCHANT_ID && e->state == EE_SK_TRADE);
	PIDE(e->puerto[0] == a && e->puerto[1] == b && e->comercio_trae == EE_RESOURCE_FOOD);
	pasa(m, 60.0f);
	PIDE(m->stock[0][EE_RESOURCE_IRON] > antes[EE_RESOURCE_IRON]);
	PIDE(m->stock[0][EE_RESOURCE_FOOD] > antes[EE_RESOURCE_FOOD]);
	/* avanzar de epoca, por si solo, no cambia nada */
	para = m->entities[barco].max_hp;
	m->epoch[0] = 8;
	pasa(m, 1.0f);
	PIDE(m->entities[barco].max_hp == para &&
		ee_sk_merchant_look(m, 0) == EE_MERCHANT_LOOK_OLD_ID);
	/* cuatro barcos: se reparten la mercancia de tres */
	for (i = 0; i < 3; i++)
	{
		otros[i] = ee_sk_spawn(m, EE_SK_MERCHANT_ID, 0, 60.0f, 20.0f + 3.0f * (float)i);
		m->entities[otros[i]].puerto[0] = a;
	}
	PIDE(ee_sk_order_trade(m, 0, otros, 3, b, NULL) == 3);
	PIDE(ee_sk_trade_route(m, &m->entities[barco], &ruta) == 1 && ruta.barcos == 4);
	PIDE(fabsf(ruta.viaje - ee_comercio_viaje(ruta.celdas, EE_RESOURCE_FOOD, 4)) < 0.01f);
	/* cae el puerto lejano: siguen con otro que este bastante lejos */
	m->entities[b].hp = 0.0f;
	m->entities[b].alive = 0;
	m->estorbos_cambio = 1;
	i = pon_puerto(m, 0, 40.0f);
	PIDE(i >= 0);
	pasa(m, 20.0f);
	e = &m->entities[barco];
	PIDE(e->state == EE_SK_TRADE && e->puerto[0] == a && e->puerto[1] == i);
	PIDE(m->rutas_cortadas[0] >= 1 && m->ruta_corte[0] == EE_SK_RUTA_OK);
	/* el suyo tampoco es para siempre; sin otro que valga se paran y se avisa */
	m->entities[a].alive = 0;
	pasa(m, 1.0f);
	PIDE(m->entities[barco].state == EE_SK_TRADE && m->entities[barco].puerto[0] == cerca);
	m->entities[cerca].alive = 0;
	pasa(m, 1.0f);
	PIDE(m->entities[barco].state == EE_SK_IDLE && m->ruta_corte[0] == EE_SK_RUTA_SIN_PUERTO);
	pasa(m, 30.0f);
	/* el hueco del puerto se recicla sin que nadie lo tome por suyo */
	PIDE(ee_sk_spawn(m, EE_SK_HOUSE_ID, 0, 20.0f, 50.0f) >= 0);
	PIDE(m->entities[barco].state == EE_SK_IDLE);
	return 0;
}

/* Investiga la mejora y espera a que este. */
static int investiga_ya(ee_sk_match *m, uint32_t mejora)
{
	int i;

	if (ee_sk_queue_research(m, 0, mejora) != 0)
		return 0;
	for (i = 0; i < 400 && !ee_sk_research_done(m, 0, mejora); i++)
		pasa(m, 1.0f);
	return ee_sk_research_done(m, 0, mejora);
}

/* Las versiones B: cuestan un 10 % mas, sueltan tres bombas, vuelven a por otras tres y siguen
 * con su blanco. Y el blindaje y la vista de los portaaviones. */
static int prueba_aviones_b(const play_game *g, ee_sk_match *m)
{
	int barco, avion, normal, blanco, i, k, sueltas = 0, viajes = 0, antes = EE_AVION_B_BOMBAS;
	float coste[7], caro[7], base, mas, otro, vida;

	empieza(g, m, 10);
	barco = ee_sk_spawn(m, EE_SK_CARRIER_ID, 0, 60.0f, 20.0f);
	PIDE(barco >= 0);
	PIDE(ee_sk_is_naval_plane(m, EE_CORSAIR_B_ID) && ee_sk_can_train(m, 0, EE_CORSAIR_B_ID));
	PIDE(ee_sk_available(m, 0, EE_CORSAIR_B_ID) && !ee_sk_available(m, 0, EE_F14_B_ID));
	PIDE(ee_sk_object_cost(m, CORSAIR, coste) == 0 && ee_sk_object_cost(m, EE_CORSAIR_B_ID, caro) == 0);
	for (k = 0; k < 7; k++)
		PIDE(fabsf(caro[k] - 1.1f * coste[k]) < 0.51f);
	PIDE(ee_sk_plane_class(m, EE_CORSAIR_B_ID) == EE_SK_AIRE_BOMBARDERO &&
		ee_sk_plane_class(m, CORSAIR) == EE_SK_AIRE_CAZA);
	PIDE(ee_sk_queue_at(m, 0, barco, EE_CORSAIR_B_ID) == 0);
	pasa(m, 26.0f);
	avion = el_de_tipo(m, EE_CORSAIR_B_ID);
	PIDE(avion >= 0 && m->entities[avion].base == barco && m->entities[avion].bombas == 3);
	normal = ee_sk_spawn(m, CORSAIR, 0, 60.0f, 20.0f);
	PIDE(normal >= 0);

	/* un blanco que aguanta: tres bombas por viaje y ni una mas */
	blanco = ee_sk_spawn(m, EE_SK_CARRIER_ID, 1, 60.0f, 40.0f);
	PIDE(blanco >= 0);
	m->entities[blanco].hp = m->entities[blanco].max_hp = 1.0e6f;
	ee_sk_order_attack(m, 0, &avion, 1, blanco);
	PIDE(m->entities[avion].target == blanco);
	for (i = 0; i < 1200 && viajes < 2; i++) {
		int quedan;

		vida = m->entities[blanco].hp;
		pasa(m, 0.1f);
		quedan = m->entities[avion].bombas;
		PIDE(m->entities[avion].alive && quedan >= 0 && quedan <= 3);
		if (quedan < antes) {
			PIDE(quedan == antes - 1 && m->entities[blanco].hp < vida);
			sueltas++;
		} else if (quedan > antes) {
			PIDE(quedan == 3 && m->entities[avion].altura < 0.5f); /* en el barco */
			viajes++;
		} else {
			PIDE(m->entities[blanco].hp == vida);
		}
		antes = quedan;
	}
	PIDE(viajes == 2 && sueltas == 6);

	/* la mejora de los normales es tambien la suya */
	m->epoch[0] = 11;
	PIDE(investiga_ya(m, MEJORA_F14));
	PIDE(m->entities[avion].type_id == EE_F14_B_ID && m->entities[normal].type_id == F14);
	PIDE(ee_sk_available(m, 0, EE_F14_B_ID) && !ee_sk_available(m, 0, EE_CORSAIR_B_ID));

	/* el blindaje: un 15 %, y sube con cada punto */
	PIDE(fabsf(ee_sk_plating(m, 0, EE_SK_CARRIER_ID) - 0.15f) < 0.001f &&
		ee_sk_plating(m, 0, SUBMARINO) == 0.0f);
	PIDE(ee_sk_upgrade_state(m, 0, F14, EE_MEJORA_BLINDAJE) == EE_SK_MEJORA_NO_HAY);
	PIDE(ee_sk_upgrade(m, 0, EE_SK_CARRIER_ID, EE_MEJORA_BLINDAJE) == EE_SK_MEJORA_OK);
	pasa(m, EE_MEJORAS_TIEMPO + 1.0f);
	PIDE(fabsf(ee_sk_plating(m, 0, EE_SK_CARRIER_ID) - 0.165f) < 0.001f);
	ee_sk_stat(m, 0, EE_SK_CARRIER_ID, EE_MEJORA_BLINDAJE, &base, &mas, &otro);
	PIDE(fabsf(base - 15.0f) < 0.01f && fabsf(mas - 1.5f) < 0.01f);

	/* y ven mas que en los datos */
	PIDE(ee_sk_sight(m, 0, EE_SK_CARRIER_ID, 0) > 3.9f * ee_sk_sight_data(m, 0, EE_SK_CARRIER_ID, 0));
	PIDE(ee_sk_sight(m, 0, F14, 0) > 1.5f * ee_sk_sight_data(m, 0, F14, 0) &&
		ee_sk_sight(m, 0, SUBMARINO, 0) == ee_sk_sight_data(m, 0, SUBMARINO, 0));
	return 0;
}

/* El astillero, los submarinos y el portaaviones: sus aviones salen, vuelven a el aunque se
 * mueva, y se hunden con el. */
static int prueba_portaaviones(const play_game *g, ee_sk_match *m)
{
	int astillero, aeropuerto, barco, otro, caza, avion[EE_SK_HANGAR], casa, vuelan, i, n;
	float x = COSTA_0, y = 14.0f, parte;

	empieza(g, m, 10);
	/* sin nadie que tire a los aviones: aqui se prueban las bases */
	PIDE(ee_sk_build_state(m, 0, EE_SK_SHIPYARD_ID, 20.0f, 10.0f, NULL) == EE_SK_OBRA_SIN_ORILLA);
	PIDE(ee_sk_find_site(m, EE_SK_SHIPYARD_ID, 0, 6, &x, &y) == 0 && x > COSTA_0);
	PIDE(ee_sk_queue(m, 0, SUBMARINO) != 0);
	astillero = ee_sk_spawn(m, EE_SK_SHIPYARD_ID, 0, x, y);
	PIDE(astillero >= 0 && m->entities[astillero].building);
	aeropuerto = ee_sk_spawn(m, EE_SK_AIRPORT_ID, 0, 16.0f, 50.0f);
	PIDE(aeropuerto >= 0);
	/* los aviones del portaaviones no caben en un aeropuerto */
	PIDE(ee_sk_is_naval_plane(m, CORSAIR) && !ee_sk_is_naval_plane(m, CAZA));
	PIDE(!ee_sk_can_train(m, 0, CORSAIR) && !ee_sk_hangar_ok(m, 0, CORSAIR));
	PIDE(ee_sk_rule_of(m, SUBMARINO_NUCLEAR) == NULL);
	PIDE(ee_sk_queue(m, 0, SUBMARINO) == 0 && ee_sk_queue(m, 0, EE_SK_CARRIER_ID) == 0);
	n = ee_sk_population(m, 0);
	pasa(m, 205.0f);
	PIDE(el_de_tipo(m, SUBMARINO) >= 0 && en_el_agua(&m->entities[el_de_tipo(m, SUBMARINO)]));
	barco = el_de_tipo(m, EE_SK_CARRIER_ID);
	PIDE(barco >= 0 && ee_sk_is_ship(m, &m->entities[barco]) && en_el_agua(&m->entities[barco]));
	PIDE(ee_sk_population(m, 0) == n + 3 && !ee_sk_transport_slots(m, &m->entities[barco]));

	/* lleno: quince, y ni uno mas aunque el aeropuerto este vacio */
	for (i = 0; i < EE_SK_HANGAR; i++) {
		PIDE(ee_sk_queue(m, 0, CORSAIR) == 0);
		pasa(m, 26.0f);
	}
	PIDE(ee_sk_planes_aboard(m, barco, &vuelan) == EE_SK_HANGAR && !vuelan);
	PIDE(ee_sk_queue(m, 0, CORSAIR) != 0 && ee_sk_hangar_ok(m, 0, CAZA));
	for (i = 0, n = 0; i < (int)m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].type_id == CORSAIR) {
			PIDE(ee_sk_on_deck(m, &m->entities[i]) && ee_sk_hidden(m, &m->entities[i]));
			avion[n++] = i;
		}
	/* cada uno, a su base */
	caza = ee_sk_spawn(m, CAZA, 0, 20.0f, 30.0f);
	PIDE(ee_sk_order_land(m, 0, &caza, 1, barco) == 0);
	PIDE(ee_sk_order_land(m, 0, &caza, 1, aeropuerto) == 1);
	PIDE(ee_sk_order_land(m, 0, avion, 1, aeropuerto) == 0);

	/* salen tres a por una casa mientras el barco cruza, y vuelven a donde este */
	casa = ee_sk_spawn(m, EE_SK_HOUSE_ID, 1, 120.0f, 56.0f);
	m->entities[casa].hp = m->entities[casa].max_hp = 1.0e6f;
	ee_sk_order_attack_move(m, 0, avion, 3, 118.0f, 54.0f);
	ee_sk_order_move(m, 0, &barco, 1, 80.0f, 56.0f);
	x = m->entities[barco].x;
	pasa(m, 4.0f);
	PIDE(ee_sk_planes_aboard(m, barco, &vuelan) == EE_SK_HANGAR - 3 && vuelan == 3);
	PIDE(m->entities[barco].x != x);
	PIDE(m->entities[avion[5]].x > m->entities[barco].x - 1.0f &&
		m->entities[avion[5]].x < m->entities[barco].x + 1.0f);
	x = m->entities[barco].x;
	y = m->entities[barco].y;
	for (i = 0; i < 3; i++)
		m->entities[avion[i]].hp *= 0.5f;
	ee_sk_order_land(m, 0, avion, 3, barco);
	for (i = 0; i < 600 && ee_sk_planes_aboard(m, barco, NULL) < EE_SK_HANGAR; i++) {
		if (i == 20) /* cambia de rumbo con ellos volviendo */
			ee_sk_order_move(m, 0, &barco, 1, 60.0f, 10.0f);
		pasa(m, 0.1f);
	}
	PIDE(ee_sk_planes_aboard(m, barco, &vuelan) == EE_SK_HANGAR && !vuelan);
	PIDE(fabsf(m->entities[barco].x - x) + fabsf(m->entities[barco].y - y) > 3.0f);
	PIDE(ee_sk_on_deck(m, &m->entities[avion[0]]) && m->entities[avion[0]].base == barco);
	pasa(m, 25.0f);
	for (i = 0; i < 3; i++) {
		const ee_sk_entity *e = &m->entities[avion[i]];

		PIDE(e->hp == e->max_hp && e->combustible > 0.0f);
	}
	/* y sin mandarlos, al acabarse el combustible */
	ee_sk_order_move(m, 0, avion, 1, 70.0f, 40.0f);
	pasa(m, 5.0f);
	PIDE(m->entities[avion[0]].altura > 0.0f);
	pasa(m, 60.0f);
	PIDE(m->entities[avion[0]].alive && m->entities[avion[0]].base == barco);

	/* las mejoras: el barco con sus aviones dentro, y los aviones en el barco */
	m->epoch[0] = 13;
	PIDE(ee_sk_queue_research(m, 0, MEJORA_F14) == 0);
	PIDE(ee_sk_cancel_research(m, 0, MEJORA_F14, NULL) == 0);
	m->entities[barco].hp *= 0.5f;
	parte = m->entities[barco].hp / m->entities[barco].max_hp;
	ee_sk_order_attack_move(m, 0, avion, 2, 118.0f, 54.0f);
	PIDE(investiga_ya(m, MEJORA_PORTAAVIONES));
	PIDE(m->entities[barco].type_id == EE_SK_CARRIER_2_ID);
	PIDE(fabsf(m->entities[barco].hp / m->entities[barco].max_hp - parte) < 0.01f);
	n = ee_sk_planes_aboard(m, barco, &vuelan);
	PIDE(n + vuelan == EE_SK_HANGAR);
	PIDE(investiga_ya(m, MEJORA_F14));
	for (i = 0; i < EE_SK_HANGAR; i++)
		PIDE(m->entities[avion[i]].type_id == F14 && m->entities[avion[i]].base == barco);

	/* se hunde: los de a bordo, con el; de los tres que vuelan, dos caben en otro y el
	 * tercero se estrella */
	ee_sk_order_land(m, 0, avion, EE_SK_HANGAR, barco);
	pasa(m, 60.0f);
	PIDE(ee_sk_planes_aboard(m, barco, NULL) == EE_SK_HANGAR);
	otro = ee_sk_spawn(m, EE_SK_CARRIER_2_ID, 0, 50.0f, 50.0f);
	for (i = 0; i < EE_SK_HANGAR - 2; i++) {
		n = ee_sk_spawn(m, F14, 0, 50.0f, 50.0f);
		m->entities[n].altura = 0.0f;
	}
	pasa(m, 0.2f);
	PIDE(ee_sk_planes_aboard(m, otro, NULL) == EE_SK_HANGAR - 2);
	ee_sk_order_move(m, 0, avion, 3, 70.0f, 30.0f);
	pasa(m, 5.0f); /* salen de uno en uno */
	PIDE(ee_sk_planes_aboard(m, barco, &vuelan) == EE_SK_HANGAR - 3 && vuelan == 3);
	m->entities[barco].hp = 0.5f;
	n = ee_sk_spawn(m, 399, 1, m->entities[barco].x + 2.0f, m->entities[barco].y);
	ee_sk_order_attack(m, 1, &n, 1, barco);
	for (i = 0; i < 100 && m->entities[barco].alive; i++)
		pasa(m, 0.1f);
	m->entities[n].alive = 0;
	PIDE(!m->entities[barco].alive);
	for (i = 3; i < EE_SK_HANGAR; i++)
		PIDE(!m->entities[avion[i]].alive);
	pasa(m, 90.0f);
	for (i = 0, n = 0; i < 3; i++)
		n += m->entities[avion[i]].alive && m->entities[avion[i]].base == otro;
	PIDE(n == 2 && ee_sk_planes_aboard(m, otro, &vuelan) + vuelan == EE_SK_HANGAR);
	for (i = 0, n = 0; i < 3; i++)
		n += m->entities[avion[i]].alive;
	PIDE(n == 2 && m->entities[aeropuerto].alive && m->entities[caza].alive);
	return 0;
}

/* A donde se le mande, el avion vira y va: no se aleja para volver. Y alli da vueltas sin
 * apartarse, siempre hacia el mismo lado. */
static int prueba_rumbo(const play_game *g, ee_sk_match *m)
{
	static const uint32_t tipos[] = { CAZA, 379, 70 };
	static const float hacia[][2] = { { 12.0f, 0.0f }, { -12.0f, 0.0f }, { 0.0f, 9.0f }, { 5.0f, -5.0f } };
	size_t t, k;

	for (t = 0; t < sizeof tipos / sizeof tipos[0]; t++) {
		int avion, i, giros = 0;
		float x = 64.0f, y = 32.0f, antes = 0.0f;
		ee_sk_entity *e;

		empieza(g, m, 12);
		avion = ee_sk_spawn(m, tipos[t], 0, x, y);
		PIDE(avion >= 0);
		e = &m->entities[avion];
		e->altura = e->altura_vuelo;
		for (k = 0; k < sizeof hacia / sizeof hacia[0]; k++) {
			float d0;

			x += hacia[k][0];
			y += hacia[k][1];
			d0 = hypotf(x - e->x, y - e->y);
			ee_sk_order_move(m, 0, &avion, 1, x, y);
			for (i = 0; i < 80; i++) {
				pasa(m, 0.1f);
				PIDE(hypotf(x - e->x, y - e->y) < fmaxf(d0, 9.5f) + 10.0f);
			}
		}
		pasa(m, 10.0f);
		for (i = 0; i < 200; i++) {
			float dx = e->dir_x, dy = e->dir_y, giro;

			pasa(m, 0.1f);
			giro = dx * e->dir_y - dy * e->dir_x;
			giros += giro * antes < 0.0f;
			antes = giro;
			PIDE(hypotf(x - e->x, y - e->y) < 14.0f);
		}
		PIDE(giros == 0);
	}
	return 0;
}

/* La pista es para uno cada vez: salen y bajan con un rato entre uno y otro, y baja antes el que
 * mas lleva esperando. */
static int prueba_pista(const play_game *g, ee_sk_match *m)
{
	enum { CUANTOS = 6 };
	int base, caza[CUANTOS], i, k, ultimo = -100, salen = 0, bajan = 0, esperan = 0;

	empieza(g, m, 10);
	base = ee_sk_spawn(m, EE_SK_AIRPORT_ID, 0, 40.0f, 40.0f);
	for (i = 0; i < CUANTOS; i++)
		caza[i] = ee_sk_spawn(m, CAZA, 0, 41.0f, 40.0f);
	PIDE(base >= 0 && caza[CUANTOS - 1] >= 0);
	pasa(m, 0.5f);
	PIDE(ee_sk_order_launch(m, 0, &base, 1, EE_SK_AIRE_CAZA, 0) == CUANTOS);
	for (i = 0; i < 200; i++) {
		int vuelan;

		pasa(m, 0.1f);
		(void)ee_sk_planes_of(m, base, EE_SK_AIRE_CAZA, &vuelan, NULL);
		if (vuelan == salen)
			continue;
		PIDE(vuelan == salen + 1 && i - ultimo >= 14);
		salen = vuelan;
		ultimo = i;
	}
	PIDE(salen == CUANTOS);
	PIDE(ee_sk_order_land(m, 0, caza, CUANTOS, base) == CUANTOS);
	for (i = 0, ultimo = -100; i < 900 && ee_sk_planes_aboard(m, base, NULL) < CUANTOS; i++) {
		float antes[CUANTOS], turno[CUANTOS];
		int cola = 0;

		for (k = 0; k < CUANTOS; k++) {
			antes[k] = m->entities[caza[k]].pista;
			turno[k] = m->entities[caza[k]].espera_pista;
		}
		pasa(m, 0.1f);
		for (k = 0; k < CUANTOS; k++) {
			const ee_sk_entity *e = &m->entities[caza[k]];
			int j;

			cola += e->altura > 0.0f && e->espera_pista > 0.0f && !(e->pista > 0.0f);
			if (!(e->pista > 0.0f) || antes[k] > 0.0f)
				continue;
			PIDE(i - ultimo >= 14);
			ultimo = i;
			bajan++;
			for (j = 0; j < CUANTOS; j++)
				PIDE(!(turno[j] > turno[k] + 0.001f) || antes[j] > 0.0f || m->entities[caza[j]].altura <= 0.0f);
		}
		esperan = cola > esperan ? cola : esperan;
	}
	PIDE(bajan == CUANTOS && esperan >= 2 && ee_sk_planes_aboard(m, base, NULL) == CUANTOS);
	for (k = 0; k < CUANTOS; k++)
		PIDE(m->entities[caza[k]].alive && !(m->entities[caza[k]].espera_pista > 0.0f));
	/* esperar sin combustible no los derriba, y siguen en la cola */
	PIDE(ee_sk_order_launch(m, 0, &base, 1, EE_SK_AIRE_CAZA, 0) == CUANTOS);
	pasa(m, 14.0f);
	for (k = 0; k < CUANTOS; k++)
		m->entities[caza[k]].combustible = 0.05f;
	pasa(m, 60.0f);
	for (k = 0; k < CUANTOS; k++)
		PIDE(m->entities[caza[k]].alive && m->entities[caza[k]].altura <= 0.0f);
	return 0;
}

/* El punto de reunion es una orden que se repite: van, atacan lo que haya, vuelven y salen otra
 * vez, hasta que se quita. Y el de un caza vale mas que el de su aeropuerto. */
static int prueba_ordenes_del_aire(const play_game *g, ee_sk_match *m)
{
	int base, bombardero, caza, otro, casa, i, salidas = 0, volaba = 0;
	float vida;

	empieza(g, m, 10);
	m->ia_parada = 1;
	base = ee_sk_spawn(m, EE_SK_AIRPORT_ID, 0, 20.0f, 40.0f);
	bombardero = ee_sk_spawn(m, 379, 0, 21.0f, 40.0f);
	caza = ee_sk_spawn(m, CAZA, 0, 21.0f, 40.0f);
	otro = ee_sk_spawn(m, CAZA, 0, 21.0f, 40.0f);
	casa = ee_sk_spawn(m, EE_SK_HOUSE_ID, 1, 70.0f, 40.0f);
	PIDE(base >= 0 && bombardero >= 0 && caza >= 0 && otro >= 0 && casa >= 0);
	m->entities[casa].max_hp = m->entities[casa].hp = vida = 1.0e6f;
	pasa(m, 0.5f);
	/* cerca de la casa, no encima: la ven y van a por ella */
	PIDE(ee_sk_order_air_rally(m, 0, &base, 1, EE_SK_AIRE_BOMBARDERO, 66.0f, 40.0f, 0) == 1);
	for (i = 0; i < 2000 && salidas < 3; i++) {
		int vuela;

		pasa(m, 0.1f);
		vuela = m->entities[bombardero].altura > 0.0f;
		if (vuela && !volaba) {
			salidas++;
			vida = m->entities[casa].hp;
		}
		if (!vuela && volaba)
			PIDE(m->entities[casa].hp < vida); /* cada salida le hace dano */
		volaba = vuela;
	}
	PIDE(salidas == 3);
	/* se cambia en vuelo: va al nuevo; se quita: vuelve y no sale mas */
	PIDE(ee_sk_order_air_rally(m, 0, &base, 1, EE_SK_AIRE_BOMBARDERO, 30.0f, 60.0f, 0) == 1);
	PIDE(m->entities[bombardero].goal_x == 30.0f && m->entities[bombardero].goal_y == 60.0f);
	PIDE(ee_sk_order_air_rally(m, 0, &base, 1, EE_SK_AIRE_BOMBARDERO, 0.0f, 0.0f, 1) == 1);
	PIDE(m->entities[bombardero].state == EE_SK_LAND);
	pasa(m, 60.0f);
	PIDE(m->entities[bombardero].altura <= 0.0f && m->entities[bombardero].state == EE_SK_IDLE);

	/* un caza con el suyo y el otro con el de todos; un bombardero no puede tenerlo */
	PIDE(!ee_sk_order_rally(m, 0, &bombardero, 1, 10.0f, 10.0f, -1, 0));
	PIDE(!ee_sk_order_rally(m, 1, &caza, 1, 10.0f, 10.0f, -1, 0));
	PIDE(ee_sk_order_rally(m, 0, &caza, 1, 24.0f, 14.0f, -1, 0) == 1);
	PIDE(ee_sk_order_air_rally(m, 0, &base, 1, EE_SK_AIRE_CAZA, 34.0f, 64.0f, 0) == 1);
	pasa(m, 5.0f);
	PIDE(m->entities[caza].altura > 0.0f && m->entities[caza].goal_x == 24.0f &&
		m->entities[otro].altura > 0.0f && m->entities[otro].goal_x == 34.0f);
	/* sin el suyo, al de su clase */
	PIDE(ee_sk_order_rally(m, 0, &caza, 1, 0.0f, 0.0f, -1, 1) == 1);
	PIDE(m->entities[caza].goal_x == 34.0f && !m->entities[caza].reunion);
	/* el que sale sin punto de reunion busca enemigos, vuelve y se queda */
	PIDE(ee_sk_order_air_rally(m, 0, &base, 1, EE_SK_AIRE_CAZA, 0.0f, 0.0f, 1) == 1);
	pasa(m, 60.0f);
	PIDE(ee_sk_order_launch(m, 0, &base, 1, EE_SK_AIRE_CAZA, 0) == 2);
	pasa(m, 150.0f);
	PIDE(m->entities[caza].altura <= 0.0f && m->entities[caza].state == EE_SK_IDLE &&
		m->entities[otro].altura <= 0.0f && m->entities[otro].modo == EE_SK_MODO_DERECHO);
	/* aunque se le acabe el combustible atacando algo */
	casa = ee_sk_spawn(m, EE_SK_HOUSE_ID, 1, 30.0f, 46.0f);
	PIDE(casa >= 0);
	m->entities[casa].max_hp = m->entities[casa].hp = vida = 1.0e6f;
	PIDE(ee_sk_order_launch(m, 0, &base, 1, EE_SK_AIRE_BOMBARDERO, 0) == 1);
	pasa(m, 110.0f);
	PIDE(m->entities[casa].hp < vida && m->entities[bombardero].altura <= 0.0f &&
		m->entities[bombardero].state == EE_SK_IDLE && m->entities[bombardero].pendiente < 0);
	return 0;
}

/* Los hangares: nadie ve a los que estan dentro, salen por clases, cada una a su punto de
 * reunion, y vuelven solos. Y los puntos de combustible alargan el vuelo. */
static int prueba_hangares(const play_game *g, ee_sk_match *m)
{
	int base, casa, caza[4], bombardero, nuclear, nuevo, vuelan, i, puntos, dentro;
	uint32_t tipo;
	float base_s, mas, otro;
	ee_sk_stats antes, luego;

	empieza(g, m, 10);
	PIDE(ee_sk_plane_class(m, CAZA) == EE_SK_AIRE_CAZA && ee_sk_plane_class(m, CORSAIR) ==
		EE_SK_AIRE_CAZA && ee_sk_plane_class(m, 379) == EE_SK_AIRE_BOMBARDERO &&
		ee_sk_plane_class(m, 70) == EE_SK_AIRE_NUCLEAR && ee_sk_plane_class(m, 305) == -1 &&
		ee_sk_plane_class(m, LANZA) == -1);
	base = ee_sk_spawn(m, EE_SK_AIRPORT_ID, 0, 16.0f, 50.0f);
	casa = ee_sk_spawn(m, EE_SK_HOUSE_ID, 0, 10.0f, 20.0f);
	for (i = 0; i < 3; i++)
		caza[i] = ee_sk_spawn(m, CAZA, 0, 17.0f, 50.0f);
	bombardero = ee_sk_spawn(m, 379, 0, 17.0f, 50.0f);
	nuclear = ee_sk_spawn(m, 70, 0, 17.0f, 50.0f);
	PIDE(base >= 0 && casa >= 0 && nuclear >= 0);
	PIDE(ee_sk_is_air_base(m, base) && !ee_sk_is_air_base(m, casa) && !ee_sk_is_air_base(m, -1));
	pasa(m, 0.5f);
	for (i = 0; i < 3; i++)
		PIDE(m->entities[caza[i]].base == base && ee_sk_hidden(m, &m->entities[caza[i]]));
	PIDE(ee_sk_planes_of(m, base, EE_SK_AIRE_CAZA, &vuelan, &tipo) == 3 && !vuelan && tipo == CAZA);
	PIDE(ee_sk_planes_of(m, base, EE_SK_AIRE_BOMBARDERO, NULL, NULL) == 1);
	PIDE(ee_sk_planes_of(m, base, EE_SK_AIRE_NUCLEAR, NULL, NULL) == 1);

	/* cada clase, a su sitio; una casa no es una base ni una ajena, propia */
	PIDE(!ee_sk_order_air_rally(m, 0, &casa, 1, EE_SK_AIRE_CAZA, 30.0f, 30.0f, 0));
	PIDE(!ee_sk_order_air_rally(m, 1, &base, 1, EE_SK_AIRE_CAZA, 30.0f, 30.0f, 0));
	PIDE(!ee_sk_order_launch(m, 1, &base, 1, EE_SK_AIRE_CAZA, 0));
	PIDE(ee_sk_order_launch(m, 0, &base, 1, EE_SK_AIRE_CAZA, 1) == 1);
	pasa(m, 3.0f);
	PIDE(ee_sk_planes_of(m, base, EE_SK_AIRE_CAZA, &vuelan, NULL) == 2 && vuelan == 1);
	PIDE(!ee_sk_hidden(m, &m->entities[caza[0]]) && ee_sk_hidden(m, &m->entities[caza[1]]));
	PIDE(ee_sk_order_launch(m, 0, &base, 1, EE_SK_AIRE_CAZA, 1) == 1);
	/* con punto de reunion salen solos */
	PIDE(ee_sk_order_air_rally(m, 0, &base, 1, EE_SK_AIRE_CAZA, 30.0f, 20.0f, 0) == 1);
	PIDE(ee_sk_order_air_rally(m, 0, &base, 1, EE_SK_AIRE_BOMBARDERO, 40.0f, 60.0f, 0) == 1);
	PIDE(m->entities[base].aire_reunion == 3u);
	pasa(m, 0.1f);
	PIDE(!ee_sk_order_launch(m, 0, &base, 1, EE_SK_AIRE_CAZA, 0)); /* ya tienen la orden */
	PIDE(!ee_sk_order_launch(m, 0, &base, 1, EE_SK_AIRE_BOMBARDERO, 0));
	/* sin punto de reunion, delante de su base */
	PIDE(ee_sk_order_launch(m, 0, &base, 1, EE_SK_AIRE_NUCLEAR, 0) == 1);
	PIDE(fabsf(m->entities[nuclear].goal_x - 16.0f) + fabsf(m->entities[nuclear].goal_y - 50.0f) < 9.0f);
	for (i = 2; i < 3; i++)
		PIDE(fabsf(m->entities[caza[i]].goal_x - 30.0f) < 3.0f &&
			fabsf(m->entities[caza[i]].goal_y - 20.0f) < 3.0f);
	PIDE(m->entities[bombardero].goal_x == 40.0f && m->entities[bombardero].goal_y == 60.0f);
	/* se acaba el combustible, vuelven solos y, repostados, salen otra vez los que tienen
	 * punto de reunion */
	for (i = 0, dentro = 0; i < 1400; i++) {
		pasa(m, 0.1f);
		dentro |= m->entities[caza[0]].altura <= 0.0f ? 1 : dentro ? 2 : 0;
		dentro |= m->entities[bombardero].altura <= 0.0f ? 4 : dentro & 4 ? 8 : 0;
	}
	PIDE(dentro == 15 && m->entities[nuclear].altura <= 0.0f && m->entities[nuclear].state == EE_SK_IDLE);
	PIDE(ee_sk_planes_of(m, base, EE_SK_AIRE_NUCLEAR, &vuelan, NULL) == 1 && !vuelan);
	/* a los que se manda volver se quedan dentro */
	caza[3] = bombardero;
	PIDE(ee_sk_order_land(m, 0, caza, 4, base) == 4);
	pasa(m, 60.0f);
	PIDE(ee_sk_planes_aboard(m, base, &vuelan) == 5 && !vuelan);

	/* el recien entrenado va a donde los suyos; quitado, se queda dentro */
	PIDE(ee_sk_queue(m, 0, CAZA) == 0);
	for (i = 0, nuevo = -1; i < 600 && nuevo < 0; i++) {
		size_t k;

		pasa(m, 0.1f);
		for (k = (size_t)nuclear + 1; k < m->n_entities; k++)
			if (m->entities[k].alive && m->entities[k].type_id == CAZA)
				nuevo = (int)k;
	}
	PIDE(nuevo >= 0 && m->entities[nuevo].base == base && m->entities[nuevo].goal_x == 30.0f);
	PIDE(ee_sk_order_air_rally(m, 0, &base, 1, EE_SK_AIRE_CAZA, 0.0f, 0.0f, 1) == 1);
	PIDE(m->entities[base].aire_reunion == 2u);
	/* el punto del aeropuerto es el de todos */
	PIDE(ee_sk_order_rally(m, 0, &base, 1, 25.0f, 25.0f, -1, 0) == 1);
	PIDE(m->entities[base].aire_reunion == 7u && m->entities[base].aire_x[2] == 25.0f);
	PIDE(ee_sk_order_rally(m, 0, &base, 1, 25.0f, 25.0f, -1, 1) == 1);
	PIDE(!m->entities[base].aire_reunion);

	/* el combustible */
	for (i = 1; i < 7; i++)
		m->stock[0][i] = 1.0e6f;
	PIDE(ee_sk_upgrade_state(m, 0, LANZA, EE_MEJORA_COMBUSTIBLE) == EE_SK_MEJORA_NO_HAY);
	ee_sk_stats_team(m, 0, CAZA, 0, &antes);
	ee_sk_stat(m, 0, CAZA, EE_MEJORA_COMBUSTIBLE, &base_s, &mas, &otro);
	PIDE(base_s == 30.0f && mas == 0.0f && fabsf(otro - 4.5f) < 0.001f);
	for (puntos = 0; puntos < 2; puntos++) {
		PIDE(ee_sk_upgrade(m, 0, CAZA, EE_MEJORA_COMBUSTIBLE) == EE_SK_MEJORA_OK);
		pasa(m, 16.0f);
	}
	ee_sk_stats_team(m, 0, CAZA, 0, &luego);
	PIDE(antes.tiempo_vuelo == 30.0f && fabsf(luego.tiempo_vuelo - 39.0f) < 0.001f);
	pasa(m, 60.0f);
	PIDE(fabsf(m->entities[caza[0]].combustible - 39.0f) < 0.001f);
	ee_sk_stats_team(m, 0, 379, 0, &luego); /* los bombarderos son otra familia */
	PIDE(luego.tiempo_vuelo == 30.0f);
	ee_sk_stats_team(m, 1, 77, 0, &antes); /* cada generacion vuela mas: P-51, F-15 y Nebula */
	ee_sk_stats_team(m, 1, 8, 0, &luego);
	PIDE(antes.tiempo_vuelo == 34.0f && luego.tiempo_vuelo == 38.0f);
	ee_sk_stats_team(m, 1, 330, 0, &luego);
	PIDE(luego.tiempo_vuelo == 46.0f);
	return 0;
}

/* El rival, con el canal por medio y sin hierro en su lado: levanta puertos, pesca, comercia
 * con lo que le falta y desembarca. Con las capitales en la misma tierra, ni un barco. */
static int prueba_rival(const play_game *g, ee_sk_match *m)
{
	int canal, i, puertos, mercantes, pesqueros, cruzaron, minuto;
	float hierro;
	size_t k;

	for (canal = 1; canal >= 0; canal--) {
		empieza(g, m, 1);
		if (!canal) {
			m->relieve = NULL;
			ee_sk_set_ground(m, NULL, NULL);
		}
		m->ia_parada = 0;
		for (i = 0; i < 12; i++) {
			PIDE(ee_sk_add_source(m, 22, EE_RESOURCE_WOOD, 126.0f + (float)(i % 4), 8.0f +
				(float)(i / 4), 5000.0f) >= 0);
		}
		PIDE(ee_sk_add_source(m, EE_FISH_ID, EE_RESOURCE_FOOD, 90.0f, 30.0f, 4000.0f) >= 0);
		PIDE(ee_sk_add_source(m, 24, EE_RESOURCE_IRON, 8.0f, 8.0f, 4000.0f) >= 0);
		for (i = EE_RESOURCE_FOOD; i <= EE_RESOURCE_IRON; i++)
			m->stock[1][i] = i == EE_RESOURCE_IRON ? 0.0f : 3000.0f;
		m->stock[1][EE_RESOURCE_FOOD] = 1400.0f;
		puertos = mercantes = pesqueros = cruzaron = 0;
		hierro = 0.0f;
		for (minuto = 0; minuto < 25; minuto++) {
			m->entities[m->capital[0]].hp = m->entities[m->capital[0]].max_hp = 1.0e6f;
			pasa(m, 60.0f);
			hierro = fmaxf(hierro, m->stock[1][EE_RESOURCE_IRON]);
			for (i = 0, k = 0; k < m->n_entities; k++) {
				const ee_sk_entity *e = &m->entities[k];

				if (!e->alive || e->team != 1)
					continue;
				i += e->type_id == EE_SK_DOCK_ID && !e->under_construction;
				mercantes += e->state == EE_SK_TRADE;
				pesqueros += ee_economy_fishes(e->type_id) && e->state == EE_SK_GATHER;
				cruzaron += !e->building && !ee_sk_is_ship(m, e) && !ee_sk_aboard(e) &&
					e->x < COSTA_0;
			}
			puertos = i > puertos ? i : puertos;
		}
		printf("  rival %s: %d oleadas en 25 min, %d puertos, hierro %.0f\n",
			canal ? "con canal" : "por tierra", m->ia[1].oleada, puertos, hierro);
		PIDE(m->ia[1].oleada >= 2);
		if (canal)
			PIDE(cruzaron && puertos >= 2 && mercantes && pesqueros && hierro > 10.0f);
		else
			PIDE(!puertos);
		if (canal)
			ee_sk_free(m);
	}
	return 0;
}

/* Las mejoras de los barcos se investigan en el puerto y cambian a los que ya hay. */
static int prueba_mejoras(const play_game *g, ee_sk_match *m)
{
	int puerto, barco, banco, n = 0, transportes;
	uint32_t ids[256];
	size_t total, i;
	float carga;

	empieza(g, m, 2);
	total = ee_sk_research_offers(m, ids, 256);
	for (i = 0; i < total; i++) {
		const ee_tech_node *nodo = ee_techtree_get(m->techtree, ids[i]);

		n += nodo && ee_tech_node_can_be_offered(nodo, EE_SK_DOCK_ID);
	}
	PIDE(n >= 25);
	/* sin puerto no hay donde; y en la epoca siguiente nadie cambia solo */
	m->epoch[0] = 3;
	PIDE(ee_sk_research_state(m, 0, MEJORA_PESQUERO) == EE_SK_TECH_SIN_EDIFICIO);
	puerto = pon_puerto(m, 0, 30.0f);
	banco = ee_sk_add_source(m, EE_FISH_ID, EE_RESOURCE_FOOD, m->entities[puerto].x + 6.0f,
		m->entities[puerto].y, 400.0f);
	barco = ee_sk_spawn(m, PESQUERO, 0, m->entities[puerto].x + 3.0f, m->entities[puerto].y);
	ee_sk_order_gather(m, 0, &barco, 1, banco);
	pasa(m, 20.0f);
	PIDE(m->entities[barco].type_id == PESQUERO && m->entities[barco].state == EE_SK_GATHER);
	PIDE(ee_sk_queue_research(m, 0, MEJORA_PESQUERO) == 0);
	for (i = 0; i < 3000 && m->entities[barco].type_id == PESQUERO; i++) {
		carga = m->entities[barco].carga;
		pasa(m, 0.1f);
		if (m->entities[barco].type_id != PESQUERO) {
			PIDE(m->entities[barco].type_id == PESQUERO_2);
			PIDE(m->entities[barco].source == banco && m->entities[barco].state == EE_SK_GATHER);
			PIDE(fabsf(m->entities[barco].carga - carga) < 1.0f || carga > 19.0f);
		}
	}
	PIDE(m->entities[barco].type_id == PESQUERO_2);
	/* lo que hay en la cola tambien sale ya mejorado */
	PIDE(ee_sk_current(m, 0, PESQUERO) == PESQUERO_2 && !ee_sk_available(m, 0, PESQUERO));
	/* quien empieza mas tarde trae hechas las de antes: el mercante, con el barco nuevo */
	ee_sk_free(m);
	empieza(g, m, 9);
	transportes = ee_sk_spawn(m, EE_SK_MERCHANT_ID, 0, 60.0f, 20.0f);
	PIDE(ee_sk_merchant_look(m, 0) == EE_MERCHANT_LOOK_NEW_ID);
	PIDE(m->entities[transportes].max_hp > 200.0f);
	return 0;
}

/* Clic derecho en la entidad `cual`, con la camara en ella. */
static void clic_derecho_en(play_game *g, int cual)
{
	int x, y;

	g->center_x = g->skirmish.entities[cual].x;
	g->center_y = g->skirmish.entities[cual].y;
	proyecta_entidad(g, &g->skirmish.entities[cual], g->width, g->height, &x, &y);
	raton_pulsa(g, EE_PLAY_BOTON_DERECHO, x, y, g->width, g->height, 0);
}

static float vida_de(const ee_sk_match *m, int i)
{
	return m->entities[i].alive ? m->entities[i].hp : 0.0f;
}

/* Las armas de los portaaviones: con la regla apagada no hay; cada una se paga, es de su barco,
 * da a lo suyo y a nada mas, y sigue al mejorar el barco. */
static int prueba_armas(const play_game *g, ee_sk_match *m)
{
	enum { SOLDADO, BARCO, HELICOPTERO, HUNDIDO, BLANCOS };
	static const uint32_t tipos[BLANCOS] = { GARROTE, TRANSPORTE_2, 290, SUBMARINO };
	static const int da[EE_SK_ARMAS] = { 0, 1 << SOLDADO | 1 << BARCO, 1 << HELICOPTERO,
		1 << BARCO | 1 << HUNDIDO };
	const ee_sk_arma *canon = ee_sk_weapon(EE_SK_ARMA_CANON);
	int barco, otro, arma, k, r, blanco[BLANCOS];
	float oro, hierro, vida[BLANCOS], x, y;
	ee_sk_entity tira;

	empieza(g, m, 11);
	barco = ee_sk_spawn(m, EE_SK_CARRIER_ID, 0, 60.0f, 20.0f);
	otro = ee_sk_spawn(m, EE_SK_CARRIER_ID, 0, 60.0f, 44.0f);
	PIDE(barco >= 0 && otro >= 0 && !ee_sk_can_arm(m, barco));
	PIDE(ee_sk_order_weapon(m, 0, barco, 0, EE_SK_ARMA_CANON) == EE_SK_ARMA_NO);
	m->reglas_extra = EE_SK_REGLA_ARMAS;
	PIDE(ee_sk_can_arm(m, barco) && !ee_sk_can_arm(m, m->capital[0]));
	oro = m->stock[0][EE_RESOURCE_GOLD];
	hierro = m->stock[0][EE_RESOURCE_IRON];
	PIDE(ee_sk_order_weapon(m, 1, barco, 0, EE_SK_ARMA_CANON) == EE_SK_ARMA_NO);
	PIDE(ee_sk_order_weapon(m, 0, barco, EE_SK_HUECOS, EE_SK_ARMA_CANON) == EE_SK_ARMA_NO);
	PIDE(ee_sk_order_weapon(m, 0, barco, 0, EE_SK_ARMA_NADA) == EE_SK_ARMA_NO);
	PIDE(ee_sk_order_weapon(m, 0, barco, 0, EE_SK_ARMA_CANON) == EE_SK_ARMA_OK);
	PIDE(ee_sk_order_weapon(m, 0, barco, 0, EE_SK_ARMA_TORPEDOS) == EE_SK_ARMA_OCUPADO);
	PIDE(m->stock[0][EE_RESOURCE_GOLD] == oro - canon->coste[EE_RESOURCE_GOLD] &&
		m->stock[0][EE_RESOURCE_IRON] == hierro - canon->coste[EE_RESOURCE_IRON]);
	for (k = 0; k < EE_SK_HUECOS; k++)
		PIDE(!m->entities[otro].arma[k]);
	/* a medio montar se recupera lo pagado; montada, no */
	pasa(m, 5.0f);
	PIDE(m->entities[barco].arma_falta[0] > 0.0f);
	hierro = m->stock[0][EE_RESOURCE_IRON]; /* algo entra solo cada segundo */
	PIDE(ee_sk_order_weapon(m, 0, barco, 0, EE_SK_ARMA_NADA) == EE_SK_ARMA_OK &&
		m->stock[0][EE_RESOURCE_IRON] == hierro + canon->coste[EE_RESOURCE_IRON] && !m->entities[barco].arma[0]);
	for (k = 0; k < EE_SK_HUECOS; k++) /* se puede repetir */
		PIDE(ee_sk_order_weapon(m, 0, barco, k, EE_SK_ARMA_CANON) == EE_SK_ARMA_OK);
	pasa(m, canon->tiempo + 0.5f);
	hierro = m->stock[0][EE_RESOURCE_IRON];
	PIDE(m->entities[barco].arma_falta[3] == 0.0f &&
		ee_sk_order_weapon(m, 0, barco, 3, EE_SK_ARMA_NADA) == EE_SK_ARMA_OK &&
		m->stock[0][EE_RESOURCE_IRON] == hierro);
	m->stock[0][EE_RESOURCE_IRON] = 10.0f;
	PIDE(ee_sk_order_weapon(m, 0, barco, 3, EE_SK_ARMA_CANON) == EE_SK_ARMA_RECURSOS);
	m->stock[0][EE_RESOURCE_IRON] = 20000.0f;
	x = COSTA_0;
	y = 14.0f;
	PIDE(ee_sk_find_site(m, EE_SK_SHIPYARD_ID, 0, 6, &x, &y) == 0 &&
		ee_sk_spawn(m, EE_SK_SHIPYARD_ID, 0, x, y) >= 0);
	m->epoch[0] = 13;
	PIDE(investiga_ya(m, MEJORA_PORTAAVIONES) && m->entities[barco].type_id == EE_SK_CARRIER_2_ID &&
		m->entities[barco].arma[2] == EE_SK_ARMA_CANON && !m->entities[barco].arma[3]);
	/* a que da cada una */
	for (arma = EE_SK_ARMA_CANON; arma < EE_SK_ARMAS; arma++) {
		ee_sk_free(m);
		empieza(g, m, 11);
		m->reglas_extra = EE_SK_REGLA_ARMAS;
		barco = ee_sk_spawn(m, EE_SK_CARRIER_ID, 0, 39.5f, 56.0f);
		blanco[SOLDADO] = ee_sk_spawn(m, tipos[SOLDADO], 1, 35.0f, 56.0f);
		blanco[BARCO] = ee_sk_spawn(m, tipos[BARCO], 1, 42.0f, 58.5f);
		blanco[HELICOPTERO] = ee_sk_spawn(m, tipos[HELICOPTERO], 1, 40.5f, 53.0f);
		blanco[HUNDIDO] = ee_sk_spawn(m, tipos[HUNDIDO], 1, 43.0f, 54.0f);
		PIDE(barco >= 0);
		for (k = 0; k < BLANCOS; k++) {
			PIDE(blanco[k] >= 0);
			vida[k] = vida_de(m, blanco[k]);
		}
		m->entities[barco].arma[1] = arma;
		for (r = 0; r < 8; r++)
			ee_sk_update(m, 0.1f);
		PIDE(m->entities[barco].arma_blanco[1] && !m->entities[barco].arma_blanco[0]);
		pasa(m, 6.0f);
		tira = m->entities[barco];
		tira.type_id = ee_sk_weapon(arma)->objeto;
		for (r = k = 0; k < BLANCOS; k++) {
			PIDE(!m->entities[blanco[k]].alive ||
				ee_sk_can_hit(m, &tira, &m->entities[blanco[k]]) == (da[arma] >> k & 1));
			r |= (vida_de(m, blanco[k]) < vida[k]) << k;
		}
		/* tira al mas cercano: a alguno de los suyos, y a ninguno mas */
		PIDE(r && !(r & ~da[arma]));
	}
	return 0;
}

/* Las miniaturas del hangar: el clic saca a ese avion y a ninguno mas, y el derecho lo elige. */
static int prueba_miniaturas_hangar(play_game *g)
{
	static const int ventanas[][2] = { { 640, 480 }, { 1280, 720 }, { 1920, 1080 } };
	static const uint32_t bases[2] = { EE_SK_AIRPORT_ID, EE_SK_CARRIER_ID };
	ee_sk_match *m = &g->skirmish;
	int v, b, k, j, base, avion[EE_SK_HANGAR];
	hud_geo geo;
	hud_zona z, f;

	for (v = 0; v < 3; v++)
		for (b = 0; b < 2; b++) {
			int an = ventanas[v][0], al = ventanas[v][1];

			ee_sk_reset(m);
			m->epoch[0] = 11;
			base = ee_sk_spawn(m, bases[b], 0, b ? 60.0f : 20.0f, 30.0f);
			PIDE(base >= 0);
			elige(g, base);
			PIDE(hud_geometria(g, an, al, &geo) && !geo.hangar.w);
			for (k = 0; k < EE_SK_HANGAR; k++) {
				avion[k] = ee_sk_spawn(m, b ? CORSAIR : CAZA, 0, m->entities[base].x, 30.0f);
				PIDE(avion[k] >= 0);
			}
			ee_sk_update(m, 0.1f);
			m->reglas_extra = EE_SK_REGLA_ARMAS;
			/* cerrados al empezar; cada icono abre y cierra el suyo sin tocar el otro */
			g->paneles = 0;
			PIDE(hud_geometria(g, an, al, &geo) && geo.boton_hangar.w && !geo.hangar.w &&
				!geo.armas.w && (geo.boton_armas.w > 0) == b);
			PIDE(!b || geo.boton_armas.x + geo.boton_armas.w <= geo.boton_hangar.x);
			for (k = 0; k < 3 + b; k++) { /* abre, cierra y abre el hangar; y las armas */
				z = k == 3 ? geo.boton_armas : geo.boton_hangar;
				raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, z.x + 2, z.y + 2, an, al, 0);
				raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, z.x + 2, z.y + 2, an, al);
				PIDE(m->entities[base].selected && hud_geometria(g, an, al, &geo));
				PIDE((geo.hangar.w > 0) == (k != 1) && (geo.armas.w > 0) == (k == 3));
			}
			PIDE(hud_geometria(g, an, al, &geo) && geo.hangar.w && geo.hangar.y >= 0);
			PIDE(!b || (geo.armas.y + geo.armas.h <= geo.hangar.y && geo.armas.y > geo.recursos.y +
				geo.recursos.h));
			for (k = 0; k < EE_SK_HANGAR; k++) {
				PIDE(m->entities[avion[k]].base == base);
				PIDE(hud_zona_avion(&geo, m->entities[avion[k]].puesto, &z));
				PIDE(hud_bloquea_raton(g, z.x + 2, z.y + 2, an, al));
				g->raton_x = z.x + 2;
				g->raton_y = z.y + 2;
				g->raton_dentro = 1;
				PIDE(hud_ficha(g, an, al, &f) && f.x >= 0 && f.y >= 0 && f.x + f.w <= an &&
					f.y + f.h <= al);
			}
			/* el quinto, y nadie mas */
			PIDE(hud_zona_avion(&geo, m->entities[avion[4]].puesto, &z));
			raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, z.x + 2, z.y + 2, an, al, 0);
			raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, z.x + 2, z.y + 2, an, al);
			PIDE(!g->aviso_error && m->entities[base].selected);
			pasa(m, 3.0f);
			for (j = 0; j < EE_SK_HANGAR; j++)
				PIDE((m->entities[avion[j]].altura > 0.0f) == (j == 4));
			/* el derecho elige a otro, que sigue dentro */
			PIDE(hud_geometria(g, an, al, &geo) &&
				hud_zona_avion(&geo, m->entities[avion[9]].puesto, &z));
			raton_pulsa(g, EE_PLAY_BOTON_DERECHO, z.x + 2, z.y + 2, an, al, 0);
			PIDE(m->entities[avion[9]].selected && !m->entities[base].selected &&
				!(m->entities[avion[9]].altura > 0.0f) && m->entities[avion[9]].state == EE_SK_IDLE);
		}
	g->paneles = 0;
	g->raton_dentro = 0;
	m->reglas_extra = 0;
	return 0;
}

/* La ficha es un solo panel con su franja de ordenes; en los edificios, la franja pone y quita el
 * punto de reunion, en el mapa y en el minimapa. */
static int prueba_ficha_unida(play_game *g)
{
	static const int ventanas[][2] = { { 640, 480 }, { 1280, 720 }, { 1920, 1080 } };
	ee_sk_match *m = &g->skirmish;
	int v, k, cuartel, casa, barco;
	hud_geo geo;
	hud_zona z, f;

	for (v = 0; v < 3; v++) {
		int an = ventanas[v][0], al = ventanas[v][1];

		ee_sk_reset(m);
		m->epoch[0] = 11;
		barco = ee_sk_spawn(m, EE_SK_CARRIER_ID, 0, 60.0f, 30.0f);
		cuartel = ee_sk_spawn(m, EE_SK_BARRACKS_ID, 0, 20.0f, 30.0f);
		casa = ee_sk_spawn(m, EE_SK_HOUSE_ID, 0, 28.0f, 40.0f);
		PIDE(barco >= 0 && cuartel >= 0 && casa >= 0);
		elige(g, barco);
		PIDE(hud_geometria(g, an, al, &geo) && geo.tropa.w && !geo.boton_reunion.w);
		PIDE(geo.ficha.y == geo.tropa.y && geo.tropa.y + geo.tropa.h == geo.seleccion.y &&
			geo.ficha.y + geo.ficha.h == geo.seleccion.y + geo.seleccion.h &&
			geo.ficha.x + geo.ficha.w < geo.tarjeta.x);
		elige(g, casa); /* no entrena: sin franja */
		PIDE(hud_geometria(g, an, al, &geo) && !geo.tropa.w && !geo.boton_reunion.w &&
			geo.ficha.y == geo.seleccion.y);
		elige(g, cuartel);
		PIDE(hud_geometria(g, an, al, &geo) && !geo.tropa.w && !geo.con_reunion);
		for (k = 0; k < 2; k++) {
			z = k ? geo.boton_sin_reunion : geo.boton_reunion;
			PIDE(z.w && z.x >= geo.ficha.x && z.x + z.w <= geo.ficha.x + geo.ficha.w &&
				z.y >= geo.ficha.y && z.y + z.h <= geo.seleccion.y);
			g->raton_x = z.x + 2;
			g->raton_y = z.y + 2;
			g->raton_dentro = 1;
			PIDE(hud_ficha(g, an, al, &f) && f.x >= 0 && f.y >= 0 && f.x + f.w <= an &&
				f.y + f.h <= al);
		}
#define CLIC(px, py) do { \
		raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, px, py, an, al, 0); \
		raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, px, py, an, al); \
	} while (0)
		CLIC(z.x + 2, z.y + 2); /* no hay nada que quitar */
		PIDE(!g->modo_marcha && !m->entities[cuartel].reunion);
		z = geo.boton_reunion;
		CLIC(z.x + 2, z.y + 2);
		PIDE(g->modo_marcha == EE_PLAY_MODO_REUNION);
		CLIC(z.x + 2, z.y + 2); /* otro clic lo deja */
		PIDE(!g->modo_marcha);
		CLIC(z.x + 2, z.y + 2);
		CLIC(an / 2, al / 2); /* en el mapa */
		PIDE(!g->modo_marcha && m->entities[cuartel].reunion && m->entities[cuartel].selected);
		PIDE(hud_geometria(g, an, al, &geo) && geo.con_reunion);
		CLIC(geo.boton_sin_reunion.x + 2, geo.boton_sin_reunion.y + 2);
		PIDE(!m->entities[cuartel].reunion && m->entities[cuartel].selected);
		CLIC(z.x + 2, z.y + 2);
		CLIC(geo.mapa.x + geo.mapa.w / 2, geo.mapa.y + geo.mapa.h / 2); /* en el minimapa */
		PIDE(!g->modo_marcha && m->entities[cuartel].reunion &&
			fabsf(m->entities[cuartel].reunion_x - fminf(0.5f * (float)g->terrain.width,
			(float)m->width)) < 0.03f * (float)g->terrain.width + 1.0f);
#undef CLIC
	}
	g->raton_dentro = 0;
	return 0;
}

/* Las armas con el raton, a varios tamanos. */
static int prueba_panel_armas(play_game *g)
{
	static const int ventanas[][2] = { { 640, 480 }, { 800, 600 }, { 1280, 720 }, { 1920, 1080 } };
	ee_sk_match *m = &g->skirmish;
	int barco, i, k;
	hud_geo geo;
	hud_zona z, f;

	ee_sk_reset(m);
	m->epoch[0] = 11;
	barco = ee_sk_spawn(m, EE_SK_CARRIER_ID, 0, 60.0f, 30.0f);
	PIDE(barco >= 0);
	elige(g, barco);
	PIDE(hud_geometria(g, 800, 600, &geo) && !geo.armas.w && !hud_zona_arma(&geo, 0, &z));
	m->reglas_extra = EE_SK_REGLA_ARMAS;
	g->paneles = 0;
	PIDE(hud_geometria(g, 800, 600, &geo) && geo.boton_armas.w && !geo.armas.w);
	g->paneles = PANEL_ARMAS;
	m->stock[0][EE_RESOURCE_GOLD] = m->stock[0][EE_RESOURCE_IRON] = 20000.0f;
	for (i = 0; i < (int)(sizeof ventanas / sizeof ventanas[0]); i++) {
		int an = ventanas[i][0], al = ventanas[i][1];

#define PULSA(cual, boton) do { \
		PIDE(hud_geometria(g, an, al, &geo) && hud_zona_arma(&geo, cual, &z)); \
		raton_pulsa(g, boton, z.x + z.w / 2, z.y + z.h / 2, an, al, 0); \
		raton_suelta(g, boton, z.x + z.w / 2, z.y + z.h / 2, an, al); \
		PIDE(m->entities[barco].selected); \
	} while (0)
		for (k = 0; k < EE_SK_ARMAS - 1; k++) {
			PULSA(k, EE_PLAY_BOTON_IZQUIERDO);
			PULSA(EE_SK_HUECOS + k, EE_PLAY_BOTON_IZQUIERDO);
			PIDE(!g->aviso_error && m->entities[barco].arma[k] == k + 1 && !g->arma_hueco);
		}
		PULSA(3, EE_PLAY_BOTON_IZQUIERDO);
		PIDE(hud_geometria(g, an, al, &geo) && geo.armas_hueco == 3 && geo.armas.y >= 0 &&
			hud_bloquea_raton(g, geo.armas.x + 1, geo.armas.y + 1, an, al));
		for (k = 0; hud_zona_arma(&geo, k, &z); k++) {
			PIDE(z.x >= geo.armas.x && z.y >= geo.armas.y &&
				z.x + z.w <= geo.armas.x + geo.armas.w && z.y + z.h <= geo.armas.y + geo.armas.h);
			g->raton_x = z.x + 2;
			g->raton_y = z.y + 2;
			g->raton_dentro = 1;
			PIDE(hud_ficha(g, an, al, &f) && f.x >= 0 && f.y >= 0 && f.x + f.w <= an &&
				f.y + f.h <= al);
		}
		PIDE(k == EE_SK_HUECOS + EE_SK_ARMAS - 1);
		PULSA(3, EE_PLAY_BOTON_IZQUIERDO); /* se cierra */
		PIDE(!g->arma_hueco);
		for (k = 0; k < EE_SK_ARMAS - 1; k++) {
			PULSA(k, EE_PLAY_BOTON_DERECHO);
			PIDE(!m->entities[barco].arma[k]);
		}
#undef PULSA
	}
	g->raton_dentro = 0;
	m->reglas_extra = 0;
	return 0;
}

static void elige(play_game *g, int cual)
{
	size_t i;

	for (i = 0; i < g->skirmish.n_entities; i++)
		g->skirmish.entities[i].selected = (int)i == cual;
}

/* Las casillas, las teclas y los clics de los barcos, con el canal en lugar de la partida. */
static int prueba_controles(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	int a, b, barco, soldado, casillas[EE_PLAY_ORDENES], i, px, py;
	hud_geo geo;
	hud_zona z;

	a = pon_puerto(m, 0, 6.0f);
	b = pon_puerto(m, 0, 58.0f);
	barco = ee_sk_spawn(m, EE_SK_MERCHANT_ID, 0, COSTA_0 + 5.0f, 8.0f);
	soldado = ee_sk_spawn(m, GARROTE, 0, COSTA_0 - 1.0f, 40.0f);
	PIDE(a >= 0 && b >= 0 && barco >= 0 && soldado >= 0);
	elige(g, soldado);
	PIDE(hud_lista_ordenes(g, casillas) == 0);
	/* las cinco casillas del mercante, dentro de la tarjeta y sin pisarse con la de epoca */
	elige(g, barco);
	PIDE(hud_lista_ordenes(g, casillas) == 5 && hud_geometria(g, g->width, g->height, &geo));
	PIDE(geo.n_ordenes == 5 && geo.n_unidades == 0 && geo.n_edificios == 0);
	for (i = 0; i < 5; i++) {
		PIDE(hud_zona_casilla(&geo, casillas[i], &z) && z.x + z.w <= geo.edificios_x);
		px = z.x + z.w / 2;
		py = z.y + z.h / 2;
		PIDE(hud_dentro(&geo.tarjeta, px, py));
		PIDE(hud_casilla_orden(g, px, py, g->width, g->height) == casillas[i]);
		raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, px, py, g->width, g->height, 0);
		raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, px, py, g->width, g->height);
		PIDE(m->entities[barco].comercio_trae == (uint32_t)(EE_RESOURCE_FOOD + i));
		PIDE(orden_elegida(g, casillas[i]));
	}
	(void)pulsa_tecla(g, 'x');
	PIDE(m->entities[barco].comercio_trae == EE_RESOURCE_WOOD);
	(void)pulsa_tecla(g, 'n');
	PIDE(m->entities[barco].comercio_trae == EE_RESOURCE_IRON && !g->modo_construccion);
	/* clic derecho en otro puerto: ruta */
	clic_derecho_en(g, b);
	PIDE(m->entities[barco].state == EE_SK_TRADE && m->entities[barco].puerto[1] == b);
	PIDE(m->entities[barco].puerto[0] == a && !g->aviso_error && g->aviso_ms > 0);
	/* y en un transporte, subir; B los deja en tierra */
	barco = ee_sk_spawn(m, TRANSPORTE, 0, COSTA_0 + 1.0f, 40.0f);
	elige(g, soldado);
	clic_derecho_en(g, barco);
	PIDE(m->entities[soldado].state == EE_SK_BOARD && !g->aviso_error);
	pasa(m, 5.0f);
	PIDE(ee_sk_aboard(&m->entities[soldado]) && !m->entities[soldado].selected);
	(void)pulsa_tecla(g, 'a');
	PIDE(!m->entities[soldado].selected && m->entities[barco].selected);
	elige(g, barco);
	PIDE(hud_lista_ordenes(g, casillas) == 1 && casillas[0] == EE_PLAY_CASILLA_BAJA);
	(void)pulsa_tecla(g, 'b');
	PIDE(m->entities[barco].state == EE_SK_UNLOAD && !g->aviso_error);
	pasa(m, 3.0f);
	PIDE(!ee_sk_aboard(&m->entities[soldado]) && m->entities[barco].dentro == 0);
	(void)pulsa_tecla(g, 'b'); /* vacio: dice por que no */
	PIDE(g->aviso_error);
	/* el portaaviones encarga con las cifras, y B elige a sus aviones, que con el clic en
	 * su cubierta no se cogen */
	m->epoch[0] = 10;
	barco = ee_sk_spawn(m, EE_SK_CARRIER_ID, 0, 60.0f, 30.0f);
	elige(g, barco);
	PIDE(hud_entrena(g) && hud_lista_ordenes(g, casillas) == 0);
	(void)pulsa_tecla(g, 'b');
	PIDE(g->aviso_error && m->entities[barco].selected);
	(void)pulsa_tecla(g, '1');
	PIDE(ee_sk_queue_count(m, 0) == 1 && ee_sk_queue_of(m, barco)->tipo[0] == CORSAIR);
	pasa(m, 26.0f);
	i = el_de_tipo(m, CORSAIR);
	PIDE(i >= 0 && ee_sk_on_deck(m, &m->entities[i]));
	g->center_x = m->entities[barco].x;
	g->center_y = m->entities[barco].y;
	proyecta_entidad(g, &m->entities[i], g->width, g->height, &px, &py);
	PIDE(selecciona_escaramuza(g, px, py, g->width, g->height, 0) != i);
	elige(g, barco);
	(void)pulsa_tecla(g, 'b');
	PIDE(m->entities[i].selected && !m->entities[barco].selected);
	(void)pulsa_tecla(g, 'y');
	PIDE(g->modo_marcha == EE_SK_MODO_PATRULLA);
	g->modo_marcha = 0;
	return 0;
}

/* El panel del hangar con el raton, a varios tamanos: las tres casillas, sus fichas, sacar los
 * aviones, poner el punto de reunion y la casilla del combustible. */
static int prueba_panel_hangar(play_game *g)
{
	static const int ventanas[][2] = { { 640, 480 }, { 800, 600 }, { 1280, 720 }, { 1920, 1080 } };
	ee_sk_match *m = &g->skirmish;
	int aeropuerto, caza, otro, i, k, x, y, base, vistas, w = g->width, h = g->height, vuelan;
	float sx, sy;
	int px[EE_SK_AIRE_CLASES] = { 0 }, py[EE_SK_AIRE_CLASES] = { 0 };
	hud_geo geo;
	hud_zona f;

	ee_sk_reset(m);
	m->epoch[0] = 10;
	aeropuerto = ee_sk_spawn(m, EE_SK_AIRPORT_ID, 0, 30.0f, 30.0f);
	caza = ee_sk_spawn(m, CAZA, 0, 30.0f, 30.0f);
	otro = ee_sk_spawn(m, CAZA, 0, 30.0f, 30.0f);
	PIDE(aeropuerto >= 0 && caza >= 0 && otro >= 0);
	ee_sk_update(m, 0.1f);
	PIDE(m->entities[caza].base == aeropuerto);
	elige(g, aeropuerto);
	for (i = 0; i < (int)(sizeof ventanas / sizeof ventanas[0]); i++) {
		int an = ventanas[i][0], al = ventanas[i][1];

		PIDE(hud_geometria(g, an, al, &geo));
		for (vistas = 0, y = geo.seleccion.y; y < geo.seleccion.y + geo.seleccion.h; y++)
			for (x = geo.seleccion.x; x < geo.seleccion.x + geo.seleccion.w; x++) {
				k = hud_hangar(g, x, y, an, al, &base);
				if (k < 0 || (vistas >> k & 1))
					continue;
				PIDE(base == aeropuerto && hud_encargo(g, x, y, an, al, &base) < 0);
				vistas |= 1 << k;
				g->raton_x = x + 2;
				g->raton_y = y + 2;
				g->raton_dentro = 1;
				PIDE(hud_ficha(g, an, al, &f) && f.x >= 0 && f.y >= 0 && f.x + f.w <= an &&
					f.y + f.h <= geo.seleccion.y);
			}
		PIDE(vistas == (1 << EE_SK_AIRE_CLASES) - 1);
	}
	PIDE(hud_geometria(g, w, h, &geo));
	for (y = geo.seleccion.y; y < geo.seleccion.y + geo.seleccion.h; y += 3)
		for (x = geo.seleccion.x; x < geo.seleccion.x + geo.seleccion.w; x += 3)
			if ((k = hud_hangar(g, x, y, w, h, &base)) >= 0) {
				px[k] = x;
				py[k] = y;
			}
	/* clic derecho y clic en el mapa: su punto de reunion */
	raton_pulsa(g, EE_PLAY_BOTON_DERECHO, px[0], py[0], w, h, 0);
	PIDE(hangar_modo(g->modo_marcha));
	(void)pulsa_tecla(g, EE_PLAY_TECLA_ESC);
	PIDE(!g->modo_marcha);
	/* el relieve es el del mapa abierto: se busca un sitio al que apuntar lejos de la pista */
	for (i = 0; i < 16; i++) {
		g->center_x = 12.0f + 18.0f * (float)(i % 4);
		g->center_y = 12.0f + 14.0f * (float)(i / 4);
		if (desproyecta_terreno(g, w / 2, h / 2, w, h, &sx, &sy) == 0 &&
			fabsf(sx - 30.0f) + fabsf(sy - 30.0f) > 16.0f)
			break;
	}
	PIDE(i < 16);
	raton_pulsa(g, EE_PLAY_BOTON_DERECHO, px[0], py[0], w, h, 0);
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, w / 2, h / 2, w, h, 0);
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, w / 2, h / 2, w, h);
	PIDE(!g->modo_marcha && !g->aviso_error && m->entities[aeropuerto].aire_reunion == 1u &&
		!m->entities[aeropuerto].reunion && m->entities[aeropuerto].selected);
	/* sin bombarderos no sale nadie; los cazas, primero uno y despues el resto */
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, px[1], py[1], w, h, 0);
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, px[1], py[1], w, h);
	PIDE(g->aviso_error);
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, px[0], py[0], w, h, EE_PLAY_RATON_MAYUS);
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, px[0], py[0], w, h);
	PIDE(!g->aviso_error && (m->entities[caza].state == EE_SK_MOVE) !=
		(m->entities[otro].state == EE_SK_MOVE));
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, px[0], py[0], w, h, 0);
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, px[0], py[0], w, h);
	PIDE(m->entities[caza].state == EE_SK_MOVE && m->entities[otro].state == EE_SK_MOVE);
	PIDE(m->entities[aeropuerto].selected);
	pasa(m, 3.0f);
	PIDE(!ee_sk_planes_of(m, aeropuerto, EE_SK_AIRE_CAZA, &vuelan, NULL) && vuelan == 2);
	/* B los elige; con uno solo se ve la casilla del combustible */
	(void)pulsa_tecla(g, 'b');
	PIDE(m->entities[caza].selected && m->entities[otro].selected && !m->entities[aeropuerto].selected);
	elige(g, caza);
	for (vistas = 0, y = geo.seleccion.y; y < geo.seleccion.y + geo.seleccion.h; y += 2)
		for (x = geo.seleccion.x; x < geo.seleccion.x + geo.seleccion.w; x += 2)
			if ((k = hud_mejora(g, x, y, w, h, &base)) >= 0)
				vistas |= 1 << k;
	PIDE(vistas == (1 << EE_MEJORA_BLINDAJE) - 1); /* todas menos la de los portaaviones */
	/* y B le pone el suyo a un caza */
	(void)pulsa_tecla(g, 'b');
	PIDE(g->modo_marcha == EE_PLAY_MODO_CAZAS && hangar_modo(g->modo_marcha));
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, w / 2, h / 2, w, h, 0);
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, w / 2, h / 2, w, h);
	PIDE(!g->modo_marcha && !g->aviso_error && m->entities[caza].reunion &&
		!m->entities[otro].reunion && m->entities[caza].goal_x == m->entities[caza].reunion_x);
	g->raton_dentro = 0;
	return 0;
}

/* La anterior, dejando la partida como estaba. */
static int controles_del_mar(play_game *g)
{
	ee_sk_match *guardada = (ee_sk_match *)ee_malloc(sizeof *guardada);
	float x = g->center_x, y = g->center_y;
	int rc;

	*guardada = g->skirmish;
	empieza(g, &g->skirmish, 1);
	rc = prueba_controles(g);
	if (rc == 0)
		rc = prueba_panel_hangar(g);
	if (rc == 0)
		rc = prueba_panel_armas(g);
	if (rc == 0)
		rc = prueba_miniaturas_hangar(g);
	if (!rc)
		rc = prueba_ficha_unida(g);
	ee_sk_free(&g->skirmish);
	g->skirmish = *guardada;
	free(guardada);
	g->center_x = x;
	g->center_y = y;
	g->aviso_ms = g->aviso_error = 0;
	g->rutas_cortadas = 0;
	return rc;
}

/* Lo mas cerca que estan dos de esos barcos vivos. */
static float los_mas_juntos(const ee_sk_match *m, const int *barcos, int n)
{
	float menor = 1.0e9f;
	int i, j;

	for (i = 0; i < n; i++)
		for (j = 0; j < i; j++)
			menor = fminf(menor, hypotf(m->entities[barcos[i]].x - m->entities[barcos[j]].x,
				m->entities[barcos[i]].y - m->entities[barcos[j]].y));
	return menor;
}

/* Los barcos no se quedan unos encima de otros: ni los mandados de uno en uno al mismo punto,
 * ni los de otro jugador, ni los que pescan juntos; y los largos se apartan mas. */
static int prueba_apartarse(const play_game *g, ee_sk_match *m)
{
	enum { BARCOS = 8, GALERA_LARGA = 198 };
	int b[BARCOS], i, banco;

	empieza(g, m, 3);
	for (i = 0; i < BARCOS; i++) {
		b[i] = ee_sk_spawn(m, TRANSPORTE_2, 0, 60.0f, 30.0f);
		ee_sk_order_move(m, 0, &b[i], 1, 60.0f, 50.0f);
	}
	pasa(m, 60.0f);
	PIDE(los_mas_juntos(m, b, BARCOS) > 1.1f);
	for (i = 0; i < BARCOS; i++) {
		PIDE(m->entities[b[i]].state == EE_SK_IDLE && en_el_agua(&m->entities[b[i]]));
		PIDE(hypotf(m->entities[b[i]].x - 60.0f, m->entities[b[i]].y - 50.0f) < 6.0f);
		m->entities[b[i]].alive = 0;
	}
	if (ee_economy_get(m->economy, GALERA_LARGA)) {
		for (i = 0; i < BARCOS; i++)
			b[i] = ee_sk_spawn(m, GALERA_LARGA, 0, 60.0f, 30.0f);
		pasa(m, 40.0f);
		PIDE(los_mas_juntos(m, b, BARCOS) > 2.2f);
		/* en formacion tampoco se tocan */
		ee_sk_order_move(m, 0, b, BARCOS, 60.0f, 60.0f);
		pasa(m, 60.0f);
		PIDE(los_mas_juntos(m, b, BARCOS) > 2.2f);
		for (i = 0; i < BARCOS; i++)
			m->entities[b[i]].alive = 0;
	}
	/* de dos jugadores: los transportes no se pelean */
	for (i = 0; i < BARCOS; i++)
		b[i] = ee_sk_spawn(m, TRANSPORTE_2, i & 1, 60.0f, 30.0f);
	pasa(m, 40.0f);
	PIDE(los_mas_juntos(m, b, BARCOS) > 1.1f);
	for (i = 0; i < BARCOS; i++)
		m->entities[b[i]].alive = 0;
	/* seis pesqueros en el mismo banco, y uno que se va y vuelve */
	banco = ee_sk_add_source(m, EE_FISH_ID, EE_RESOURCE_FOOD, 60.0f, 30.0f, 9000.0f);
	for (i = 0; i < 6; i++)
		b[i] = ee_sk_spawn(m, PESQUERO, 0, 60.0f, 30.0f);
	ee_sk_order_gather(m, 0, b, 6, banco);
	pasa(m, 5.0f);
	PIDE(los_mas_juntos(m, b, 6) > 1.1f);
	ee_sk_order_move(m, 0, &b[2], 1, 60.0f, 40.0f);
	pasa(m, 5.0f);
	ee_sk_order_gather(m, 0, &b[2], 1, banco);
	pasa(m, 8.0f);
	PIDE(los_mas_juntos(m, b, 6) > 1.1f);
	for (i = 0; i < 6; i++)
		PIDE(m->entities[b[i]].state == EE_SK_GATHER && m->entities[b[i]].carga > 0.0f);
	return 0;
}

/* Como se ven al navegar: la proa gira poco a poco, el balanceo es corto, la estela crece en
 * marcha y nada de eso cambia la partida. */
static int prueba_navegacion(play_game *g, ee_sk_match *m)
{
	navega_pose p, antes;
	int barco, soldado, i;
	float menor = 1.0f;

	empieza(g, m, 3);
	navega_olvida();
	barco = ee_sk_spawn(m, TRANSPORTE_2, 0, 50.0f, 30.0f);
	soldado = ee_sk_spawn(m, GARROTE, 0, 20.0f, 30.0f);
	m->entities[barco].dir_x = 1.0f;
	m->entities[barco].dir_y = 0.0f;
	navega_avanza(g, m);
	PIDE(!navega_como(g, m, &m->entities[soldado], (size_t)soldado, &p));
	PIDE(navega_como(g, m, &m->entities[barco], (size_t)barco, &antes));
	PIDE(navega_puntos((size_t)barco) == 0);
	/* ida, y a mitad media vuelta */
	ee_sk_order_move(m, 0, &barco, 1, 85.0f, 30.0f);
	for (i = 0; i < 400; i++) {
		ee_sk_entity copia;

		if (i == 30) {
			PIDE(navega_puntos((size_t)barco) > 5);
			ee_sk_order_move(m, 0, &barco, 1, 50.0f, 40.0f);
		}
		ee_sk_update(m, 0.1f);
		copia = m->entities[barco];
		navega_avanza(g, m);
		PIDE(!memcmp(&copia, &m->entities[barco], sizeof copia));
		PIDE(navega_como(g, m, &m->entities[barco], (size_t)barco, &p));
		PIDE(fabsf(p.dir_x * p.dir_x + p.dir_y * p.dir_y - 1.0f) < 1.0e-3f);
		PIDE(fabsf(p.alabeo) < 0.25f && fabsf(p.cabeceo) < 0.12f && fabsf(p.sube) < 0.03f);
		menor = p.dir_x * antes.dir_x + p.dir_y * antes.dir_y < menor ?
			p.dir_x * antes.dir_x + p.dir_y * antes.dir_y : menor;
		antes = p;
	}
	PIDE(menor > 0.95f); /* nunca mas de 18 grados en un paso */
	PIDE(m->entities[barco].state == EE_SK_IDLE);
	PIDE(p.dir_x * m->entities[barco].dir_x + p.dir_y * m->entities[barco].dir_y > 0.99f);
	/* al hundirse queda la estela un momento y luego nada */
	m->entities[barco].alive = 0;
	navega_avanza(g, m);
	PIDE(!navega_como(g, m, &m->entities[barco], (size_t)barco, &p));
	pasa(m, 6.0f);
	navega_avanza(g, m);
	PIDE(navega_puntos((size_t)barco) == 0);
	return 0;
}

static int dentro_de(const ee_sk_match *m, int cual)
{
	size_t i;
	int n = 0;

	for (i = 0; i < m->n_entities; i++)
		n += m->entities[i].alive && m->entities[i].a_bordo == cual + 1;
	return n;
}

/* Un helicoptero de transporte cruza sin barco; un jinete ocupa dos plazas. */
static int prueba_helicoptero(const play_game *g, ee_sk_match *m)
{
	enum { CHINOOK = 376, JINETE = 137 };
	int tropa[12], jinetes[3], heli, i, n = 0;

	empieza(g, m, 11);
	PIDE(ee_sk_trains(m, EE_SK_AIRPORT_ID, CHINOOK) && ee_sk_available(m, 0, CHINOOK));
	heli = ee_sk_spawn(m, CHINOOK, 0, 10.0f, 10.0f);
	pon_tropa(m, 0, GARROTE, 12, 40.0f, tropa);
	pon_tropa(m, 0, JINETE, 3, 46.0f, jinetes);
	pasa(m, 0.1f);
	PIDE(m->entities[heli].aire == EE_AIR_HOVER && ee_sk_transport_slots(m, &m->entities[heli]) == 10);
	PIDE(ee_sk_order_board(m, 0, jinetes, 3, heli) == 3);
	pasa(m, 30.0f);
	PIDE(m->entities[heli].dentro == 6 && dentro_de(m, heli) == 3);
	PIDE(ee_sk_order_board(m, 0, tropa, 12, heli) == 4);
	pasa(m, 20.0f);
	PIDE(m->entities[heli].dentro == 10 && dentro_de(m, heli) == 7);
	PIDE(ee_sk_order_unload(m, 0, &heli, 1, 0, COSTA_1 + 10.0f, 30.0f) == 1);
	pasa(m, 60.0f);
	PIDE(m->entities[heli].dentro == 0 && m->entities[heli].x > COSTA_1);
	for (i = 0; i < 12; i++)
		n += m->entities[tropa[i]].x > COSTA_1;
	PIDE(n == 4 && m->entities[jinetes[0]].x > COSTA_1);
	/* no se posa en mitad del agua: siguen a bordo */
	PIDE(ee_sk_order_board(m, 0, jinetes, 3, heli) == 3);
	pasa(m, 20.0f);
	PIDE(dentro_de(m, heli) == 3);
	/* derribado, caen con el */
	m->entities[heli].hp = 0.5f;
	dana_de_prueba(m, heli);
	PIDE(!m->entities[heli].alive && !m->entities[jinetes[0]].alive);
	return 0;
}

/* La fortaleza guarda gente que no cuenta para la poblacion. */
static int prueba_fortaleza(const play_game *g, ee_sk_match *m)
{
	int tropa[12], sitio, antes, i, n;
	float x = 14.0f, y = 40.0f;

	empieza(g, m, 2);
	PIDE(ee_sk_find_site(m, EE_SK_FORTRESS_ID, 1, 20, &x, &y) == 0);
	sitio = ee_sk_spawn(m, EE_SK_FORTRESS_ID, 0, x, y);
	pon_tropa(m, 0, GARROTE, 12, 40.0f, tropa);
	pasa(m, 0.1f);
	antes = ee_sk_population(m, 0);
	PIDE(ee_sk_transport_slots(m, &m->entities[sitio]) == 40);
	PIDE(ee_sk_order_board(m, 0, tropa, 12, sitio) == 12);
	pasa(m, 40.0f);
	PIDE(m->entities[sitio].dentro == 12 && ee_sk_population(m, 0) == antes - 12);
	/* solo salen los que caben, y el ultimo en entrar, el primero */
	for (i = 0, n = 0; i < 12; i++)
		if (m->entities[tropa[i]].ronda_va > m->entities[tropa[n]].ronda_va)
			n = i;
	m->unit_limit = (antes - 12 + 1) * m->n_jugadores;
	PIDE(ee_sk_order_unload(m, 0, &sitio, 1, 1, 0.0f, 0.0f) == 1);
	PIDE(m->entities[sitio].dentro == 11 && !ee_sk_aboard(&m->entities[tropa[n]]));
	PIDE(ee_sk_order_unload(m, 0, &sitio, 1, 1, 0.0f, 0.0f) == 0);
	PIDE(ee_sk_order_unload(m, 1, &sitio, 1, 1, 0.0f, 0.0f) == 0);
	/* destruida: escapan los que caben y los demas mueren */
	m->unit_limit = (antes - 12 + 4) * m->n_jugadores;
	m->entities[sitio].hp = 0.5f;
	dana_de_prueba(m, sitio);
	PIDE(!m->entities[sitio].alive);
	for (i = 0, n = 0; i < 12; i++)
		n += m->entities[tropa[i]].alive;
	PIDE(n == 4 && ee_sk_population(m, 0) == antes - 8);
	return 0;
}

int comprueba_mar(play_game *g)
{
	static const struct {
		const char *nombre;
		int (*prueba)(const play_game *g, ee_sk_match *m);
	} pruebas[] = {
		{ "puerto", prueba_puerto },
		{ "pesca", prueba_pesca },
		{ "reunion", prueba_reunion_mar },
		{ "transportes", prueba_transporte },
		{ "helicoptero de transporte", prueba_helicoptero },
		{ "fortaleza", prueba_fortaleza },
		{ "guerra", prueba_guerra },
		{ "comercio", prueba_comercio },
		{ "comercio con un aliado", prueba_comercio_aliado },
		{ "mejoras", prueba_mejoras },
		{ "rival", prueba_rival },
		{ "portaaviones", prueba_portaaviones },
		{ "aviones B y blindaje", prueba_aviones_b },
		{ "hangares", prueba_hangares }, { "pista", prueba_pista },
		{ "ordenes del aire", prueba_ordenes_del_aire },
		{ "rumbo de los aviones", prueba_rumbo },
		{ "apartarse", prueba_apartarse },
		{ "armas del portaaviones", prueba_armas },
	};
	ee_sk_match *m;
	size_t i;
	int rc = 0;

	if (!g->has_techtree || !g->has_economy || !ee_economy_get(&g->economy, EE_SK_DOCK_ID))
		return 0;
	m = (ee_sk_match *)ee_calloc(1, sizeof *m);
	for (i = 0; i < sizeof pruebas / sizeof pruebas[0]; i++) {
		if (pruebas[i].prueba(g, m) != 0) {
			printf("  mar: falla %s\n", pruebas[i].nombre);
			rc = -1;
		}
		ee_sk_free(m);
	}
	if (prueba_navegacion(g, m) != 0) {
		printf("  mar: falla navegacion\n");
		rc = -1;
	}
	navega_olvida();
	ee_sk_free(m);
	if (controles_del_mar(g) != 0) {
		printf("  mar: falla controles\n");
		rc = -1;
	}
	free(m);
	return rc;
}
