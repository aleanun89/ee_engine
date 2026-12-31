/* SPDX-License-Identifier: GPL-3.0-only */
/* Comprobaciones de la niebla de guerra, los edificios recordados, los submarinos ocultos y
 * sus misiles, en un mapa de prueba con dos orillas o todo de tierra. */
#include "ee-play-efectos.h"
#include "ee-play-hud.h"
#include "ee-play-niebla.h"
#include "ee-play-partidas.h"
#include "ee/ee.h"
#include "ee/skirmish.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ANCHO 140.0f
#define ALTO 64.0f
#define COSTA_0 36.0f
#define COSTA_1 104.0f

enum {
	FRAGATA = 242, ACORAZADO = 115, GARROTE = 20, SUBMARINO = 250, NUCLEAR = 133,
	NUCLEAR_2 = 134, TECNICA_NUCLEAR = 12017, TECNICA_VISTA = 3055
};

/* Falla diciendo donde. */
#define PIDE(condicion) do { \
	if (!(condicion)) { \
		printf("  niebla, linea %d: %s\n", __LINE__, #condicion); \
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

static int todo_agua(const void *datos, float x, float y)
{
	(void)datos;
	(void)x;
	(void)y;
	return EE_SK_SUELO_AGUA;
}

/* Partida nueva, con el rival parado; sin `poblada` solo quedan las capitales. */
static void empieza(play_game *g, ee_sk_match *m, int modo, unsigned epoca, int canal,
		int poblada)
{
	size_t i;
	int team, r;

	ee_sk_init(m, &g->economy, ANCHO, ALTO, EE_PLAY_RATE_SCALE);
	(void)ee_sk_set_stealth(m, &g->assets);
	ee_sk_set_techtree(m, &g->techtree);
	if (canal) {
		m->relieve = relieve_canal;
		ee_sk_set_ground(m, suelo_canal, NULL);
	}
	m->epoch[0] = m->epoch[1] = epoca;
	ee_sk_start(m);
	m->ia_parada = 1;
	for (i = 0; !poblada && i < m->n_entities; i++)
		if (!m->entities[i].building)
			m->entities[i].alive = 0;
	for (team = 0; team < EE_SK_TEAMS; team++)
		for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++)
			m->stock[team][r] = 20000.0f;
	ee_sk_set_fog(m, modo);
}

static void pasa(ee_sk_match *m, float segundos)
{
	int paso, n = (int)(segundos * 10.0f + 0.5f);

	for (paso = 0; paso < n; paso++)
		ee_sk_update(m, 0.1f);
}

/* Cambia de sitio a una unidad, sin que camine. */
static void lleva(ee_sk_match *m, int i, float x, float y)
{
	ee_sk_entity *e = &m->entities[i];

	e->x = e->goal_x = x;
	e->y = e->goal_y = y;
	e->state = EE_SK_IDLE;
	e->target = -1;
}

/* 1 si el equipo 0 tiene esa entidad en su vista: es de donde sale todo lo que se dibuja. */
static int en_la_vista(ee_sk_match *m, int i)
{
	int esta;

	ee_sk_view_begin(m, 0);
	esta = m->entities[i].alive;
	ee_sk_view_end(m);
	return esta;
}

/* Lo que no se ve no se dibuja, no se ataca ni se persigue. */
static int prueba_vista(play_game *g, ee_sk_match *m)
{
	int mio, suyo;
	float radio;

	empieza(g, m, EE_SK_MAPA_POR_EXPLORAR, 1, 0, 0);
	mio = ee_sk_spawn(m, GARROTE, 0, 60.0f, 12.0f);
	radio = ee_sk_sight(m, 0, GARROTE, 0);
	suyo = ee_sk_spawn(m, GARROTE, 1, 60.0f + radio + 4.0f, 12.0f);
	PIDE(mio >= 0 && suyo >= 0 && radio > 1.0f);
	pasa(m, 1.0f);
	PIDE(!ee_sk_can_see(m, 0, &m->entities[suyo]) && !en_la_vista(m, suyo));
	PIDE(!ee_sk_can_hit(m, &m->entities[mio], &m->entities[suyo]));
	PIDE(ee_sk_can_see(m, 1, &m->entities[suyo]) && ee_sk_can_see(m, 0, &m->entities[mio]));
	ee_sk_order_attack(m, 0, &mio, 1, suyo);
	PIDE(m->entities[mio].target != suyo);
	/* cerca, si; y al perderlo va a donde estaba, no detras de el */
	lleva(m, mio, 60.0f, 12.0f);
	lleva(m, suyo, 60.0f + radio - 1.0f, 12.0f);
	m->entities[suyo].hp = m->entities[suyo].max_hp = 1.0e6f;
	pasa(m, 0.7f);
	PIDE(ee_sk_can_see(m, 0, &m->entities[suyo]) && en_la_vista(m, suyo));
	ee_sk_order_attack(m, 0, &mio, 1, suyo);
	pasa(m, 0.2f);
	PIDE(m->entities[mio].target == suyo && m->entities[mio].state == EE_SK_ATTACK);
	lleva(m, suyo, 60.0f, 56.0f);
	pasa(m, 8.0f);
	PIDE(m->entities[mio].target != suyo && m->entities[mio].y < 16.0f);
	PIDE(m->entities[mio].x > 60.0f);
	/* sin niebla, como siempre */
	ee_sk_set_fog(m, EE_SK_MAPA_VISIBLE);
	PIDE(ee_sk_can_see(m, 0, &m->entities[suyo]) && en_la_vista(m, suyo));
	PIDE(ee_sk_can_hit(m, &m->entities[mio], &m->entities[suyo]));
	return 0;
}

static int se_ofrece(const ee_sk_match *m, uint32_t tecnologia)
{
	uint32_t ids[256];
	size_t i, n = ee_sk_research_offers(m, ids, 256);

	for (i = 0; i < n && i < 256; i++)
		if (ids[i] == tecnologia)
			return 1;
	return 0;
}

/* Lo que se sabe del terreno en cada modo, y que se construye solo en lo que se conoce. */
static int cuanto_visto(const ee_sk_match *m)
{
	int x, y, n = 0;

	for (y = 2; y < (int)m->height; y += 4)
		for (x = 2; x < (int)m->width; x += 4)
			n += ee_sk_seen(m, 0, (float)x, (float)y) != EE_SIN_EXPLORAR;
	return n;
}

static float separa(const ee_sk_match *m, int a, int b)
{
	return hypotf(m->entities[a].x - m->entities[b].x, m->entities[a].y - m->entities[b].y);
}

/* Los que exploran se reparten, siguen solos y, al acabarse el mapa, se paran. */
static int prueba_explorar(play_game *g, ee_sk_match *m)
{
	int sel[3], k, antes, total, n;

	empieza(g, m, EE_SK_MAPA_EXPLORADO, 3, 0, 0);
	sel[0] = ee_sk_spawn(m, GARROTE, 0, 40.0f, 32.0f);
	/* con el terreno conocido, va a mirar */
	pasa(m, 1.0f);
	PIDE(ee_sk_order_explore(m, 0, sel, 1) == 1);
	pasa(m, 60.0f);
	PIDE(m->entities[sel[0]].modo == EE_SK_MODO_EXPLORA && separa(m, sel[0], m->capital[0]) > 15.0f);
	ee_sk_free(m);
	empieza(g, m, EE_SK_MAPA_SIN_REGLAS, 3, 0, 0);
	sel[0] = ee_sk_spawn(m, GARROTE, 0, 40.0f, 32.0f);
	PIDE(ee_sk_order_explore(m, 0, sel, 1) == 0);
	ee_sk_free(m);
	empieza(g, m, EE_SK_MAPA_POR_EXPLORAR, 3, 0, 0);
	m->entities[m->capital[1]].hp = m->entities[m->capital[1]].max_hp;
	for (k = 0; k < 3; k++)
		sel[k] = ee_sk_spawn(m, GARROTE, 0, 30.0f, 30.0f + (float)k);
	pasa(m, 1.0f);
	antes = cuanto_visto(m);
	total = ((int)m->width + 1) / 4 * (((int)m->height + 1) / 4);
	PIDE(antes < total / 2 && ee_sk_order_explore(m, 1, sel, 3) == 0);
	PIDE(ee_sk_order_explore(m, 0, sel, 3) == 3);
	PIDE(m->entities[sel[0]].goal_x != m->entities[sel[1]].goal_x ||
		m->entities[sel[0]].goal_y != m->entities[sel[1]].goal_y);
	pasa(m, 60.0f);
	PIDE(cuanto_visto(m) > antes + antes / 4);
	/* otra orden lo deja */
	ee_sk_order_move(m, 0, sel, 1, 40.0f, 30.0f);
	PIDE(m->entities[sel[0]].modo == EE_SK_MODO_DERECHO);
	pasa(m, 5.0f);
	PIDE(ee_sk_order_explore(m, 0, sel, 1) == 1);
	for (n = 0; n < 900; n++) {
		for (k = 0; k < 3; k++) /* que no los maten por el camino */
			m->entities[sel[k]].hp = m->entities[sel[k]].max_hp;
		pasa(m, 1.0f);
		for (k = 0; k < 3 && m->entities[sel[k]].state == EE_SK_IDLE; k++)
			;
		if (k == 3)
			break;
	}
	PIDE(n < 900 && cuanto_visto(m) > total * 8 / 10); /* se mira por zonas */
	PIDE(ee_sk_order_explore(m, 0, sel, 3) == 0);
	return 0;
}

/* La escolta va con su protegido, ataca a quien se acerca, no persigue lejos y acaba con el. */
static int prueba_escoltar(play_game *g, ee_sk_match *m)
{
	int jefe, sel[4], k, rival, caza, bombardero, base;

	empieza(g, m, EE_SK_MAPA_VISIBLE, 3, 0, 0);
	jefe = ee_sk_spawn(m, GARROTE, 0, 40.0f, 30.0f);
	for (k = 0; k < 3; k++)
		sel[k] = ee_sk_spawn(m, GARROTE, 0, 34.0f, 26.0f + 3.0f * (float)k);
	sel[3] = jefe;
	PIDE(!ee_sk_can_escort(m, 0, m->capital[0]) && ee_sk_order_escort(m, 0, sel, 4, m->capital[0]) == 0);
	PIDE(ee_sk_order_escort(m, 0, sel, 4, jefe) == 3 && m->entities[jefe].state == EE_SK_IDLE);
	PIDE(ee_sk_order_escort(m, 0, &jefe, 1, sel[0]) == 0); /* nada de ir uno tras otro */
	pasa(m, 10.0f);
	for (k = 0; k < 3; k++)
		PIDE(separa(m, sel[k], jefe) < 3.0f && !m->entities[sel[k]].moving);
	ee_sk_order_move(m, 0, &jefe, 1, 62.0f, 34.0f);
	pasa(m, 45.0f);
	PIDE(separa(m, jefe, sel[0]) < 4.0f && m->entities[jefe].x > 58.0f);
	for (k = 0; k < 3; k++)
		PIDE(separa(m, sel[k], jefe) < 4.0f);
	rival = ee_sk_spawn(m, GARROTE, 1, m->entities[jefe].x + 5.0f, m->entities[jefe].y);
	pasa(m, 25.0f);
	PIDE(!m->entities[rival].alive && m->entities[jefe].alive);
	pasa(m, 8.0f);
	for (k = 0; k < 3; k++)
		PIDE(!m->entities[sel[k]].alive || (separa(m, sel[k], jefe) < 4.0f &&
			m->entities[sel[k]].modo == EE_SK_MODO_ESCOLTA));
	m->entities[jefe].alive = 0;
	pasa(m, 1.0f);
	for (k = 0; k < 3; k++)
		PIDE(!m->entities[sel[k]].alive || (m->entities[sel[k]].state == EE_SK_IDLE &&
			m->entities[sel[k]].modo == EE_SK_MODO_DERECHO));
	/* un caza espera en tierra a su bombardero y sale con el */
	ee_sk_free(m);
	empieza(g, m, EE_SK_MAPA_VISIBLE, 10, 0, 0);
	base = ee_sk_spawn(m, EE_SK_AIRPORT_ID, 0, 30.0f, 32.0f);
	caza = ee_sk_spawn(m, 72, 0, 30.0f, 32.0f);
	bombardero = ee_sk_spawn(m, 379, 0, 30.0f, 32.0f);
	PIDE(base >= 0 && caza >= 0 && bombardero >= 0);
	pasa(m, 1.0f);
	PIDE(ee_sk_order_escort(m, 0, &caza, 1, bombardero) == 1);
	pasa(m, 5.0f);
	PIDE(m->entities[caza].altura <= 0.0f && m->entities[caza].modo == EE_SK_MODO_ESCOLTA);
	ee_sk_order_move(m, 0, &bombardero, 1, 50.0f, 50.0f);
	pasa(m, 20.0f);
	PIDE(m->entities[bombardero].altura > 0.0f && m->entities[caza].altura > 0.0f &&
		separa(m, caza, bombardero) < 14.0f);
	PIDE(ee_sk_order_land(m, 0, &bombardero, 1, -1) == 1);
	pasa(m, 40.0f);
	PIDE(m->entities[bombardero].altura <= 0.0f && m->entities[caza].altura <= 0.0f &&
		m->entities[caza].modo == EE_SK_MODO_ESCOLTA);
	return 0;
}

static int prueba_modos(play_game *g, ee_sk_match *m)
{
	static const int espera[4] = { EE_A_LA_VISTA, EE_A_LA_VISTA, EE_EXPLORADO, EE_SIN_EXPLORAR };
	int modo, mio, estado;

	for (modo = EE_SK_MAPA_SIN_REGLAS; modo <= EE_SK_MAPA_POR_EXPLORAR; modo++) {
		empieza(g, m, modo, 1, 0, 0);
		PIDE(ee_sk_fog(m) == modo && ee_sk_has_fog(m) == (modo >= EE_SK_MAPA_EXPLORADO));
		PIDE(ee_sk_seen(m, 0, 70.0f, 8.0f) == espera[modo]);
		PIDE(ee_sk_seen(m, 0, m->entities[m->capital[0]].x, m->entities[m->capital[0]].y) ==
			EE_A_LA_VISTA);
		estado = ee_sk_build_state(m, 0, EE_SK_BARRACKS_ID, 70.0f, 8.0f, NULL);
		PIDE(estado == (modo == EE_SK_MAPA_POR_EXPLORAR ? EE_SK_OBRA_SIN_EXPLORAR :
			EE_SK_OBRA_OK));
		/* las tecnologias que hacen ver mas lejos solo sirven con niebla */
		PIDE(se_ofrece(m, TECNICA_VISTA) == ee_sk_has_fog(m));
		/* al pasar por alli se ve, y al irse queda explorado */
		mio = ee_sk_spawn(m, GARROTE, 0, 70.0f, 8.0f);
		pasa(m, 1.0f);
		PIDE(ee_sk_seen(m, 0, 70.0f, 8.0f) == EE_A_LA_VISTA);
		lleva(m, mio, 40.0f, 50.0f);
		pasa(m, 1.0f);
		PIDE(ee_sk_seen(m, 0, 70.0f, 8.0f) == (modo >= EE_SK_MAPA_EXPLORADO ? EE_EXPLORADO :
			EE_A_LA_VISTA));
		PIDE(ee_sk_build_state(m, 0, EE_SK_BARRACKS_ID, 70.0f, 8.0f, NULL) == EE_SK_OBRA_OK);
		if (modo < EE_SK_MAPA_POR_EXPLORAR)
			ee_sk_free(m);
	}
	return 0;
}

/* Un edificio visto se queda como se vio, se puede atacar y desaparece al volver. */
static int prueba_recuerdo(play_game *g, ee_sk_match *m)
{
	int mio, casa, cual;
	float x = 70.0f, y = 14.0f, vida;

	empieza(g, m, EE_SK_MAPA_EXPLORADO, 1, 0, 0);
	PIDE(ee_sk_find_site(m, EE_SK_BARRACKS_ID, 0, 6, &x, &y) == 0);
	casa = ee_sk_spawn(m, EE_SK_BARRACKS_ID, 1, x, y);
	mio = ee_sk_spawn(m, GARROTE, 0, 40.0f, 50.0f);
	pasa(m, 1.0f);
	PIDE(casa >= 0 && !ee_sk_remembers(m, 0, &m->entities[casa]) && !en_la_vista(m, casa));
	lleva(m, mio, x - 2.7f, y);
	pasa(m, 0.7f);
	PIDE(ee_sk_can_see(m, 0, &m->entities[casa]));
	lleva(m, mio, 40.0f, 50.0f);
	pasa(m, 1.5f);
	PIDE(!ee_sk_can_see(m, 0, &m->entities[casa]) && ee_sk_remembers(m, 0, &m->entities[casa]));
	PIDE(ee_sk_can_hit(m, &m->entities[mio], &m->entities[casa]));
	/* lo que le pase despues no se sabe, ni su epoca */
	vida = m->entities[casa].max_hp;
	m->entities[casa].hp = 1.0f;
	m->epoch[1] = 4;
	pasa(m, 1.0f);
	ee_sk_view_begin(m, 0);
	cual = ee_sk_view_memory(m, casa);
	PIDE(cual >= 0 && m->entities[casa].alive && m->entities[casa].type_id == EE_SK_BARRACKS_ID);
	PIDE(m->entities[casa].hp > vida * 0.9f && m->epoch[1] == 1 && m->epoch[0] == 1);
	ee_sk_view_end(m);
	PIDE(m->entities[casa].hp <= 1.5f && m->epoch[1] == 4);
	/* se cae sin que nadie lo vea: sigue en la vista y se manda atacarlo igual */
	m->entities[casa].alive = 0;
	m->entities[casa].hp = 0.0f;
	pasa(m, 1.0f);
	PIDE(en_la_vista(m, casa));
	ee_sk_order_attack_memory(m, 0, &mio, 1, cual);
	PIDE(m->entities[mio].state == EE_SK_MOVE);
	pasa(m, 60.0f);
	PIDE(fabsf(m->entities[mio].x - x) < 6.0f && fabsf(m->entities[mio].y - y) < 6.0f);
	PIDE(!en_la_vista(m, casa));
	/* y otro que sigue en pie, desde lejos, se ataca de verdad */
	casa = ee_sk_spawn(m, EE_SK_BARRACKS_ID, 1, x, y);
	pasa(m, 1.0f);
	lleva(m, mio, 40.0f, 50.0f);
	pasa(m, 1.5f);
	ee_sk_view_begin(m, 0);
	cual = ee_sk_view_memory(m, casa);
	ee_sk_view_end(m);
	PIDE(cual >= 0);
	ee_sk_order_attack_memory(m, 0, &mio, 1, cual);
	PIDE(m->entities[mio].target == casa);
	vida = m->entities[casa].hp;
	pasa(m, 60.0f);
	PIDE(m->entities[casa].hp < vida);
	return 0;
}

/* El rival busca al jugador y lo ataca sin verlo desde su casa, por tierra y por mar. */
static int prueba_rival(play_game *g, ee_sk_match *m)
{
	int canal, i, minuto, visto;
	size_t k;

	for (canal = 0; canal < 2; canal++) {
		empieza(g, m, EE_SK_MAPA_POR_EXPLORAR, 4, canal, 1);
		m->ia_parada = 0;
		for (i = 0; i < 12; i++)
			PIDE(ee_sk_add_source(m, 22, EE_RESOURCE_WOOD, 126.0f + (float)(i % 4), 8.0f +
				(float)(i / 4), 5000.0f) >= 0);
		PIDE(!ee_sk_can_see(m, 1, &m->entities[m->capital[0]]) &&
			ee_sk_seen(m, 1, m->entities[m->capital[0]].x, m->entities[m->capital[0]].y) ==
			EE_SIN_EXPLORAR);
		visto = 0;
		for (minuto = 0; minuto < 30 && !visto; minuto++) {
			m->entities[m->capital[0]].hp = m->entities[m->capital[0]].max_hp = 1.0e6f;
			pasa(m, 60.0f);
			for (k = 0; k < m->n_entities; k++)
				visto |= m->entities[k].alive && m->entities[k].team == 1 &&
					m->entities[k].target == m->capital[0] && m->entities[k].state ==
					EE_SK_ATTACK;
			visto |= m->entities[m->capital[0]].hp < 1.0e6f;
		}
		printf("  rival con niebla %s: %d oleadas y ataque en %d min\n",
			canal ? "y canal" : "por tierra", m->ia[1].oleada, minuto);
		PIDE(visto && m->ia[1].oleada >= 1);
		if (!canal)
			ee_sk_free(m);
	}
	return 0;
}

/* Bajo el agua solo lo ve quien lleva sonar, y al atacar se delata. */
static int prueba_submarinos(play_game *g, ee_sk_match *m)
{
	int modo, suyo, barco, fragata;

	PIDE(ee_sk_sonar(m, 0, FRAGATA) == 0.0f); /* sin datos cargados, nadie */
	for (modo = EE_SK_MAPA_SIN_REGLAS; modo <= EE_SK_MAPA_POR_EXPLORAR; modo++) {
		empieza(g, m, modo, 10, 1, 0);
		PIDE(ee_sk_sonar(m, 0, FRAGATA) > 0.0f && ee_sk_sonar(m, 0, ACORAZADO) == 0.0f);
		barco = ee_sk_spawn(m, ACORAZADO, 0, 70.0f, 32.0f);
		suyo = ee_sk_spawn(m, SUBMARINO, 1, 73.0f, 32.0f);
		m->entities[barco].hp = m->entities[barco].max_hp = 1.0e6f;
		m->entities[suyo].hp = m->entities[suyo].max_hp = 1.0e6f;
		m->entities[suyo].state = EE_SK_IDLE;
		ee_sk_update(m, 0.1f);
		if (modo == EE_SK_MAPA_SIN_REGLAS) {
			PIDE(ee_sk_can_see(m, 0, &m->entities[suyo]) && en_la_vista(m, suyo));
			ee_sk_free(m);
			continue;
		}
		/* dispara el, y se le ve un rato */
		PIDE(ee_sk_can_see(m, 1, &m->entities[suyo]));
		pasa(m, 6.0f);
		PIDE(m->entities[barco].hp < 1.0e6f && ee_sk_can_see(m, 0, &m->entities[suyo]));
		/* delante de un soldado en la orilla, que mira pero no oye */
		lleva(m, barco, 90.0f, 8.0f);
		lleva(m, suyo, COSTA_0 + 0.8f, 58.0f);
		PIDE(ee_sk_spawn(m, GARROTE, 0, COSTA_0 - 0.8f, 58.0f) >= 0);
		pasa(m, 7.0f);
		PIDE(ee_sk_seen(m, 0, m->entities[suyo].x, m->entities[suyo].y) == EE_A_LA_VISTA);
		PIDE(!ee_sk_can_see(m, 0, &m->entities[suyo]) && !en_la_vista(m, suyo));
		fragata = ee_sk_spawn(m, FRAGATA, 0, COSTA_0 + 3.5f, 58.0f);
		pasa(m, 0.7f);
		PIDE(ee_sk_can_see(m, 0, &m->entities[suyo]) && en_la_vista(m, suyo));
		PIDE(ee_sk_can_hit(m, &m->entities[fragata], &m->entities[suyo]));
		if (modo < EE_SK_MAPA_POR_EXPLORAR)
			ee_sk_free(m);
	}
	return 0;
}

/* Del astillero al agua, y su misil: alcance, recarga, a quien dana y a quien no. */
static int prueba_nuclear(play_game *g, ee_sk_match *m)
{
	int astillero, barco = -1, casa, mia, buque, otro, i;
	float x = COSTA_0, y = 14.0f, bx = 112.0f, by = 14.0f, vida, falta = 0.0f;
	ee_misil_tipo t;

	empieza(g, m, EE_SK_MAPA_EXPLORADO, 11, 1, 0);
	PIDE(ee_sk_find_site(m, EE_SK_SHIPYARD_ID, 0, 6, &x, &y) == 0);
	astillero = ee_sk_spawn(m, EE_SK_SHIPYARD_ID, 0, x, y);
	PIDE(astillero >= 0 && ee_sk_rule_of(m, NUCLEAR) != NULL);
	if (!ee_sk_can_train(m, 0, NUCLEAR)) {
		PIDE(ee_sk_queue_research(m, 0, TECNICA_NUCLEAR) == 0);
		pasa(m, 400.0f);
	}
	PIDE(ee_sk_queue(m, 0, NUCLEAR) == 0);
	pasa(m, 140.0f);
	for (i = 0; (size_t)i < m->n_entities; i++)
		if (m->entities[i].alive && (m->entities[i].type_id == NUCLEAR ||
			m->entities[i].type_id == NUCLEAR_2))
			barco = i;
	PIDE(barco >= 0 && ee_sk_is_launcher(m, &m->entities[barco], &t));
	PIDE(t.golpe >= 800.0f && t.alcance > 10.0f && t.recarga > 1.0f);
	PIDE(ee_sk_find_site(m, EE_SK_BARRACKS_ID, 0, 6, &bx, &by) == 0);
	casa = ee_sk_spawn(m, EE_SK_BARRACKS_ID, 1, bx, by);
	mia = ee_sk_spawn(m, GARROTE, 0, 20.0f, 60.0f);
	buque = ee_sk_spawn(m, ACORAZADO, 1, 98.0f, 40.0f);
	otro = ee_sk_spawn(m, GARROTE, 1, 98.0f, 60.0f);
	PIDE(casa >= 0 && mia >= 0 && buque >= 0 && otro >= 0);
	m->entities[casa].hp = m->entities[casa].max_hp = 1.0e5f;
	vida = m->entities[mia].hp = m->entities[mia].max_hp = 1.0e5f;
	PIDE(ee_sk_order_missile(m, 0, &barco, 1, bx, by, &falta) == EE_MISIL_LEJOS);
	PIDE(ee_sk_order_missile(m, 0, &mia, 1, bx, by, &falta) == -1);
	/* no tira por su cuenta, aunque lo tenga a tiro */
	lleva(m, barco, bx - 14.0f, by);
	pasa(m, 5.0f);
	PIDE(!m->misiles.n && !m->n_estallidos && m->entities[casa].hp >= 1.0e5f);
	PIDE(ee_sk_order_missile(m, 0, &barco, 1, bx - 1.4f, by, &falta) == EE_MISIL_OK);
	PIDE(m->misiles.n == 1);
	lleva(m, mia, bx - 1.9f, by); /* uno de los suyos, dentro del circulo */
	PIDE(ee_sk_order_missile(m, 0, &barco, 1, bx, by, &falta) == EE_MISIL_RECARGA && falta > 1.0f);
	pasa(m, 14.0f);
	PIDE(!m->misiles.n && m->n_estallidos == 1);
	PIDE(1.0e5f - m->entities[casa].hp >= t.golpe * 0.5f);
	PIDE((m->entities[mia].hp < vida) == EE_MISIL_DANA_PROPIOS);
	pasa(m, 3.0f);
	/* a los barcos no les hace nada */
	m->entities[buque].hp = m->entities[buque].max_hp = 1.0e5f;
	lleva(m, buque, 98.0f, by);
	PIDE(ee_sk_order_missile(m, 0, &barco, 1, 98.0f, by, &falta) == EE_MISIL_OK);
	pasa(m, 14.0f);
	PIDE(m->n_estallidos == 2 && m->entities[buque].hp >= 1.0e5f);
	/* mandado atacar, lanza el solo */
	pasa(m, 3.0f);
	ee_sk_order_attack(m, 0, &barco, 1, casa);
	pasa(m, 14.0f);
	PIDE(m->n_estallidos >= 3);
	return 0;
}

/* ----------------------------------------- lo que se dibuja y lo que se pincha */

/* Suma de la luz de unos cuadros sueltos del mundo, lejos del panel. */
static long luz_en(const play_game *g, const ee_framebuffer *fb, float x, float y)
{
	int sx, sy, i, j;
	long suma = 0;

	proyecta_xy(g, x, y, altura_xy(&g->terrain, x, y), fb->width, fb->height, &sx, &sy);
	for (j = -6; j <= 6; j++)
		for (i = -6; i <= 6; i++)
			if (sx + i >= 0 && sy + j >= 0 && sx + i < fb->width && sy + j < fb->height) {
				const unsigned char *c = fb->color + ((size_t)(sy + j) * (size_t)fb->width +
					(size_t)(sx + i)) * 4;

				suma += c[0] + c[1] + c[2];
			}
	return suma;
}

/* El bombardero atomico arrasa lo que hay en tierra, propio o ajeno, y nada de lo que vuela;
 * el corriente respeta a los suyos. */
static int prueba_atomico(play_game *g, ee_sk_match *m)
{
	const uint32_t bombarderos[2] = { EE_SK_B29_ID, 79 };
	int k;

	for (k = 0; k < 2; k++) {
		int avion, caza, blanco, vecino, mio, i;

		empieza(g, m, EE_SK_MAPA_VISIBLE, 10, 0, 0);
		PIDE(ee_sk_available(m, 0, bombarderos[k]) || k);
		avion = ee_sk_spawn(m, bombarderos[k], 0, 60.0f, 32.0f);
		blanco = ee_sk_spawn(m, GARROTE, 1, 66.0f, 32.0f);
		vecino = ee_sk_spawn(m, GARROTE, 1, 67.0f, 32.0f);
		mio = ee_sk_spawn(m, GARROTE, 0, 66.0f, 33.0f);
		caza = ee_sk_spawn(m, 77, 0, 66.0f, 31.5f);
		PIDE(avion >= 0 && blanco >= 0 && vecino >= 0 && mio >= 0 && caza >= 0);
		for (i = 0; i < 300 && m->entities[blanco].alive; i++) {
			m->entities[vecino].hp = m->entities[mio].hp = 50.0f;
			lleva(m, blanco, 66.0f, 32.0f);
			lleva(m, vecino, 67.0f, 32.0f);
			lleva(m, mio, 66.0f, 33.0f);
			m->entities[caza].x = 66.0f;
			m->entities[caza].y = 31.5f;
			m->entities[caza].altura = m->entities[caza].altura_vuelo;
			m->entities[caza].hp = 100.0f;
			ee_sk_order_attack(m, 0, &avion, 1, blanco);
			ee_sk_update(m, 0.1f);
		}
		PIDE(!m->entities[blanco].alive);
		PIDE(m->entities[vecino].hp < 50.0f);
		PIDE((m->entities[mio].hp < 50.0f) == (k == 0));
		PIDE(m->entities[caza].hp >= 100.0f);
		ee_sk_free(m);
	}
	return 0;
}

/* La partida de prueba, con las medidas del terreno que haya cargado. */
static void empieza_en_el_mapa(play_game *g, ee_sk_match *m, int modo)
{
	size_t i;

	ee_sk_init(m, &g->economy, (float)g->terrain.width, (float)g->terrain.height,
		EE_PLAY_RATE_SCALE);
	(void)ee_sk_set_stealth(m, &g->assets);
	ee_sk_set_techtree(m, &g->techtree);
	m->epoch[0] = m->epoch[1] = 11;
	ee_sk_start(m);
	m->ia_parada = 1;
	for (i = 0; i < m->n_entities; i++)
		if (!m->entities[i].building)
			m->entities[i].alive = 0;
	niebla_elige(modo);
	niebla_prepara(g);
}

/* Todo punto del mapa tiene tipo de terreno, y cerca del centro de una celda es el suyo. */
static int prueba_tipos(const ee_scn_terrain *t)
{
	size_t i;
	int k, ok;

	for (i = 0; t->types && i < t->n_cells; i++) {
		float x = (float)(i % t->width), y = (float)(i / t->width);

		for (k = 0; k < 25; k++) {
			float dx = 0.05f + 0.225f * (float)(k % 5), dy = 0.05f + 0.225f * (float)(k / 5);
			uint16_t tipo = ee_scn_type_at(t, x + dx, y + dy, &ok);

			PIDE(ok);
			PIDE(fabsf(dx - 0.5f) + fabsf(dy - 0.5f) > 0.49f || tipo == ee_scn_cell_type(t, i));
		}
	}
	return 0;
}

/* 1 si el punto o lo que mide luz_en a su alrededor cae en el vacio. */
static int en_el_vacio(const play_game *g, float x, float y)
{
	int i, j;

	for (j = -1; j <= 1; j++)
		for (i = -1; i <= 1; i++)
			if (suelo_del_mapa(&g->terrain, x + (float)i, y + (float)j) == EE_SK_SUELO_ESPACIO)
				return 1;
	return 0;
}

/* En los tres modos: negro, a media luz y normal. Y un enemigo que no se ve no cambia ni un
 * pixel, tampoco en el minimapa. */
static int prueba_dibujo(play_game *g, ee_framebuffer *fb, ee_framebuffer *otro)
{
	ee_sk_match *m = &g->skirmish;
	const ee_sk_entity *mia;
	size_t bytes = (size_t)fb->width * (size_t)fb->height * 4;
	long luz[4];
	float x, y;
	efectos_cuenta cuenta;
	int modo, i, capital;

	if (prueba_tipos(&g->terrain) != 0)
		return -1;
	for (modo = EE_SK_MAPA_SIN_REGLAS; modo <= EE_SK_MAPA_POR_EXPLORAR; modo++) {
		empieza_en_el_mapa(g, m, modo);
		mia = &m->entities[m->capital[0]];
		/* cerca de la esquina mas alejada de casa */
		x = fminf(m->width * 0.1f, 8.0f);
		y = fminf(m->height * 0.1f, 8.0f);
		x = mia->x < m->width * 0.5f ? m->width - x : x;
		y = mia->y < m->height * 0.5f ? m->height - y : y;
		/* en el vacio del espacio no hay nada que iluminar: hacia casa hasta pisar suelo */
		for (i = 0; i < 100 && en_el_vacio(g, x, y); i++) {
			x += 0.01f * (mia->x - x);
			y += 0.01f * (mia->y - y);
		}
		if (ee_sk_has_fog(m) && ee_sk_seen(m, 0, x, y) == EE_A_LA_VISTA) {
			ee_sk_free(m);
			return 0; /* mapa demasiado pequeno para que haya algo sin ver */
		}
		g->center_x = x;
		g->center_y = y;
		capital = m->capital[1];
		m->entities[capital].alive = 0;
		render_escaramuza(g, fb);
		luz[modo] = luz_en(g, fb, x, y);
		if (ee_sk_has_fog(m)) {
			m->entities[capital].alive = 1;
			i = ee_sk_spawn(m, GARROTE, 1, x, y);
			PIDE(i >= 0);
			m->ticks++; /* para que los efectos vuelvan a mirar */
			render_escaramuza(g, otro);
			PIDE(memcmp(fb->color, otro->color, bytes) == 0);
			PIDE(m->entities[i].alive); /* la partida queda como estaba */
			/* ni lo delatan su cuerpo y sus escombros */
			m->entities[i].alive = m->entities[capital].alive = 0;
			m->ticks++;
			render_escaramuza(g, otro);
			efectos_cuentas(g, &cuenta);
			PIDE(!g->use_models || cuenta.caidos > 0);
			PIDE(memcmp(fb->color, otro->color, bytes) == 0);
		}
		if (modo < EE_SK_MAPA_POR_EXPLORAR)
			ee_sk_free(m);
	}
	PIDE(luz[EE_SK_MAPA_VISIBLE] == luz[EE_SK_MAPA_SIN_REGLAS] && luz[EE_SK_MAPA_VISIBLE] > 0);
	PIDE(luz[EE_SK_MAPA_POR_EXPLORAR] == 0);
	PIDE(luz[EE_SK_MAPA_EXPLORADO] > luz[EE_SK_MAPA_VISIBLE] / 4 &&
		luz[EE_SK_MAPA_EXPLORADO] < luz[EE_SK_MAPA_VISIBLE] * 3 / 4);
	/* lo de casa se ve igual que sin niebla */
	ee_sk_free(m);
	for (modo = EE_SK_MAPA_VISIBLE; modo <= EE_SK_MAPA_POR_EXPLORAR; modo++) {
		empieza_en_el_mapa(g, m, modo);
		g->center_x = m->entities[m->capital[0]].x;
		g->center_y = m->entities[m->capital[0]].y;
		render_escaramuza(g, fb);
		luz[modo] = luz_en(g, fb, g->center_x, g->center_y);
		if (modo < EE_SK_MAPA_POR_EXPLORAR)
			ee_sk_free(m);
	}
	PIDE(luz[EE_SK_MAPA_VISIBLE] == luz[EE_SK_MAPA_EXPLORADO] &&
		luz[EE_SK_MAPA_VISIBLE] == luz[EE_SK_MAPA_POR_EXPLORAR]);
	return 0;
}

/* La tecla L y el clic lanzan; el clic derecho no delata a quien no se ve. */
static int prueba_controles(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	/* dentro del terreno cargado, que es donde se puede pinchar */
	float mx = fminf((float)g->terrain.width * 0.5f, 50.0f);
	float my = fminf((float)g->terrain.height * 0.5f, 20.0f);
	int barco, suyo, mio, x, y;
	size_t i;

	empieza(g, m, EE_SK_MAPA_EXPLORADO, 11, 0, 0);
	ee_sk_set_ground(m, todo_agua, NULL);
	barco = ee_sk_spawn(m, NUCLEAR, 0, mx + 6.0f, my);
	mio = ee_sk_spawn(m, FRAGATA, 0, mx + 6.0f, 50.0f);
	suyo = ee_sk_spawn(m, SUBMARINO, 1, mx + 6.0f, my - 6.0f);
	PIDE(barco >= 0 && suyo >= 0 && mio >= 0);
	for (i = 0; i < m->n_entities; i++)
		m->entities[i].selected = (int)i == mio;
	(void)pulsa_tecla(g, 'l');
	PIDE(g->modo_marcha != EE_PLAY_MODO_MISIL); /* la fragata no lanza misiles */
	m->entities[mio].selected = 0;
	m->entities[barco].selected = 1;
	(void)pulsa_tecla(g, 'l');
	PIDE(g->modo_marcha == EE_PLAY_MODO_MISIL);
	g->center_x = mx;
	g->center_y = my;
	proyecta_xy(g, mx, my, altura_xy(&g->terrain, mx, my), g->width, g->height, &x, &y);
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, x, y, g->width, g->height, 0);
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, x, y, g->width, g->height);
	PIDE(m->misiles.n == 1 && !g->aviso_error && !g->modo_marcha);
	PIDE(fabsf(m->misiles.lista[0].x1 - mx) < 4.0f && fabsf(m->misiles.lista[0].y1 - my) < 4.0f);
	/* otra vez: aun recarga, y lo dice */
	(void)pulsa_tecla(g, 'l');
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, x, y, g->width, g->height, 0);
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, x, y, g->width, g->height);
	PIDE(m->misiles.n == 1 && g->aviso_error);
	g->modo_marcha = 0;
	/* clic derecho donde esta el sumergido: es ir hasta alli, no atacarlo */
	m->entities[barco].selected = 0;
	lleva(m, suyo, mx, my);
	lleva(m, mio, mx + 8.0f, my + 8.0f);
	m->entities[mio].selected = 1;
	pasa(m, 0.7f);
	PIDE(!ee_sk_can_see(m, 0, &m->entities[suyo]));
	proyecta_entidad(g, &m->entities[suyo], g->width, g->height, &x, &y);
	raton_pulsa(g, EE_PLAY_BOTON_DERECHO, x, y, g->width, g->height, 0);
	PIDE(m->entities[mio].state == EE_SK_MOVE && m->entities[mio].target != suyo);
	/* el misil que viene se avisa */
	i = m->misiles.n;
	m->entities[suyo].type_id = NUCLEAR;
	PIDE(ee_sk_order_missile(m, 1, &suyo, 1, m->entities[barco].x, m->entities[barco].y, NULL) ==
		EE_MISIL_OK && m->misiles.n == i + 1);
	g->aviso_error = 0;
	PIDE(misil_vigila(g) && g->aviso_error);
	PIDE(!misil_vigila(g)); /* una vez */
	return 0;
}

/* Las que usan la partida del programa, dejandola como estaba. */
static int con_el_juego(play_game *g)
{
	ee_sk_match *guardada = (ee_sk_match *)ee_malloc(sizeof *guardada);
	ee_framebuffer fb, otro;
	float x = g->center_x, y = g->center_y, distancia = g->distance;
	int rc = -1, modo = niebla_elegida();
	size_t recursos = g->n_resources;

	*guardada = g->skirmish;
	memset(&g->skirmish, 0, sizeof g->skirmish);
	g->n_resources = 0; /* los del mapa no son de estas partidas */
	g->distance = 30.0f; /* desde la del mapa entero no se distingue nada */
	if (prueba_controles(g) != 0)
		printf("  niebla: fallan los controles\n");
	else
		rc = 0;
	ee_sk_free(&g->skirmish);
	memset(&fb, 0, sizeof fb);
	memset(&otro, 0, sizeof otro);
	if (ee_fb_init(&fb, g->width, g->height) != 0 || ee_fb_init(&otro, g->width, g->height) != 0 ||
		prueba_dibujo(g, &fb, &otro) != 0) {
		printf("  niebla: falla el dibujo\n");
		rc = -1;
	}
	ee_sk_free(&g->skirmish);
	ee_fb_free(&fb);
	ee_fb_free(&otro);
	g->skirmish = *guardada;
	free(guardada);
	niebla_elige(modo);
	niebla_libera();
	g->center_x = x;
	g->center_y = y;
	g->distance = distancia;
	g->n_resources = recursos;
	g->modo_marcha = 0;
	g->aviso_ms = g->aviso_error = 0;
	return rc;
}

int comprueba_niebla(play_game *g)
{
	static const struct {
		const char *nombre;
		int (*prueba)(play_game *g, ee_sk_match *m);
	} pruebas[] = {
		{ "vista", prueba_vista },
		{ "modos", prueba_modos },
		{ "explorar", prueba_explorar },
		{ "escoltar", prueba_escoltar },
		{ "recuerdo", prueba_recuerdo },
		{ "rival", prueba_rival },
		{ "submarinos", prueba_submarinos },
		{ "nuclear", prueba_nuclear },
		{ "bombardero atomico", prueba_atomico },
	};
	ee_sk_match *m;
	size_t i;
	int rc = 0;

	if (!g->has_techtree || !g->has_economy || !g->assets_open ||
		!ee_economy_get(&g->economy, NUCLEAR))
		return 0;
	m = (ee_sk_match *)ee_calloc(1, sizeof *m);
	for (i = 0; i < sizeof pruebas / sizeof pruebas[0]; i++) {
		if (pruebas[i].prueba(g, m) != 0) {
			printf("  niebla: falla %s\n", pruebas[i].nombre);
			rc = -1;
		}
		ee_sk_free(m);
		memset(m, 0, sizeof *m);
	}
	free(m);
	return con_el_juego(g) != 0 ? -1 : rc;
}
