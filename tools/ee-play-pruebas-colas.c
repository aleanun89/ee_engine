/* SPDX-License-Identifier: GPL-3.0-only */
/* Comprobaciones de las colas de entrenamiento: cada edificio lleva la suya. */
#include "ee-play-hud.h"
#include "ee/ee.h"
#include "ee/skirmish.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ESTABLO = 64, CORSAIR = 85, CAZA = 72, EPOCA = 4 };

/* Falla diciendo donde. */
#define PIDE(condicion) do { \
	if (!(condicion)) { \
		printf("  colas, linea %d: %s\n", __LINE__, #condicion); \
		return -1; \
	} \
} while (0)

static void llena(ee_sk_match *m)
{
	int team, r;

	for (team = 0; team < EE_SK_TEAMS; team++)
		for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++)
			m->stock[team][r] = 20000.0f;
}

/* Partida nueva en un llano, con las dos capitales y el rival parado. */
static void empieza(const play_game *g, ee_sk_match *m, unsigned epoca)
{
	ee_sk_init(m, &g->economy, 120.0f, 120.0f, EE_PLAY_RATE_SCALE);
	ee_sk_set_techtree(m, &g->techtree);
	m->epoch[0] = m->epoch[1] = epoca;
	ee_sk_start(m);
	m->ia_parada = 1;
	m->source_mask = ~0u; /* sin la racion de la capital */
	llena(m);
}

static void pasa(ee_sk_match *m, float segundos)
{
	int paso, n = (int)(segundos * 10.0f + 0.5f);

	for (paso = 0; paso < n; paso++)
		ee_sk_update(m, 0.1f);
}

/* La primera unidad que ese edificio puede entrenar ahora. */
static uint32_t unidad_de(const ee_sk_match *m, uint32_t edificio)
{
	uint32_t ids[EE_SK_ROSTER_MAX];
	size_t n = ee_sk_roster(m, ids, EE_SK_ROSTER_MAX), i;

	for (i = 0; i < n; i++)
		if (ee_sk_trains(m, edificio, ids[i]) && ee_sk_available(m, 0, ids[i]))
			return ids[i];
	return 0;
}

/* La ultima de ese tipo del equipo 0, o -1; y cuantas hay. */
static int la_ultima(const ee_sk_match *m, uint32_t tipo, int *cuantas)
{
	int i, cual = -1;

	*cuantas = 0;
	for (i = 0; i < (int)m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].team == 0 && m->entities[i].type_id == tipo) {
			cual = i;
			(*cuantas)++;
		}
	return cual;
}

static float cerca_de(const ee_sk_match *m, int a, int b)
{
	return hypotf(m->entities[a].x - m->entities[b].x, m->entities[a].y - m->entities[b].y);
}

/* Con dos establos: el encargo sale del elegido, cada uno va a su punto de reunion, y sin
 * elegir se reparte al que menos trabajo tiene. */
static int prueba_dos_establos(const play_game *g, ee_sk_match *m)
{
	int a, b, u, n, i;
	uint32_t jinete;
	float dura;

	empieza(g, m, EPOCA);
	a = ee_sk_spawn(m, ESTABLO, 0, 20.0f, 100.0f);
	b = ee_sk_spawn(m, ESTABLO, 0, 100.0f, 20.0f);
	jinete = unidad_de(m, ESTABLO);
	PIDE(a >= 0 && b >= 0 && jinete);
	dura = ee_sk_object_time(m, jinete);
	PIDE(ee_sk_queue_at(m, 0, b, jinete) == 0);
	PIDE(ee_sk_queue_at(m, 0, m->capital[0], jinete) != 0 && ee_sk_queue_at(m, 1, b, jinete) != 0);
	PIDE(!ee_sk_queue_of(m, a) && ee_sk_queue_of(m, b)->n == 1);
	pasa(m, dura - 1.0f);
	PIDE(la_ultima(m, jinete, &n) < 0);
	pasa(m, 1.5f);
	u = la_ultima(m, jinete, &n);
	PIDE(n == 1 && cerca_de(m, u, b) < 6.0f && m->entities[u].state == EE_SK_IDLE);
	PIDE(m->n_colas == 0);
	m->entities[u].alive = 0;
	/* el punto de reunion de uno no vale para el otro */
	PIDE(ee_sk_order_rally(m, 0, &a, 1, 40.0f, 90.0f, -1, 0) == 1);
	PIDE(ee_sk_queue_at(m, 0, b, jinete) == 0);
	pasa(m, dura + 0.5f);
	u = la_ultima(m, jinete, &n);
	PIDE(n == 1 && m->entities[u].state == EE_SK_IDLE);
	m->entities[u].alive = 0;
	PIDE(ee_sk_queue_at(m, 0, a, jinete) == 0);
	pasa(m, dura + 0.5f);
	u = la_ultima(m, jinete, &n);
	PIDE(n == 1 && m->entities[u].state == EE_SK_MOVE &&
		hypotf(m->entities[u].goal_x - 40.0f, m->entities[u].goal_y - 90.0f) < 1.0f);
	/* reparto: a, b, a, b; con uno empezado antes, el otro va detras */
	for (i = 0; i < 4; i++)
		PIDE(ee_sk_queue(m, 0, jinete) == 0);
	PIDE(ee_sk_queue_of(m, a)->n == 2 && ee_sk_queue_of(m, b)->n == 2);
	PIDE(ee_sk_cancel_order(m, 0, a, 0, NULL) == 0);
	PIDE(ee_sk_least_busy(m, 0, jinete, NULL, 0) == a);
	PIDE(ee_sk_least_busy(m, 0, jinete, &b, 1) == b);
	/* en 40 se llena el edificio, no el equipo */
	while (ee_sk_queue_at(m, 0, a, jinete) == 0)
		llena(m);
	PIDE(ee_sk_queue_of(m, a)->n == EE_SK_QUEUE && ee_sk_queue_at(m, 0, b, jinete) == 0);
	PIDE(ee_sk_queue_count(m, 0) == EE_SK_QUEUE + 3);
	/* y el limite de poblacion cuenta lo de todas las colas */
	m->unit_limit = m->n_jugadores * (ee_sk_population(m, 0) + ee_sk_queue_population(m, 0));
	PIDE(ee_sk_queue_at(m, 0, b, jinete) != 0);
	m->unit_limit += m->n_jugadores;
	PIDE(ee_sk_queue_at(m, 0, b, jinete) == 0);
	return 0;
}

/* El cuartel no retrasa al establo; cancelar devuelve lo pagado y no toca al otro. */
static int prueba_a_la_vez(const play_game *g, ee_sk_match *m)
{
	int cuartel, establo, n, i;
	uint32_t soldado, jinete;
	float antes[7], despues[7], devuelto[7] = { 0 }, coste[7], falta;

	empieza(g, m, EPOCA);
	establo = ee_sk_spawn(m, ESTABLO, 0, 20.0f, 100.0f);
	cuartel = ee_sk_spawn(m, EE_SK_BARRACKS_ID, 0, 100.0f, 20.0f);
	soldado = unidad_de(m, EE_SK_BARRACKS_ID);
	jinete = unidad_de(m, ESTABLO);
	PIDE(soldado && jinete);
	for (i = 0; i < 10; i++)
		PIDE(ee_sk_queue(m, 0, soldado) == 0);
	PIDE(ee_sk_queue(m, 0, jinete) == 0);
	pasa(m, ee_sk_object_time(m, jinete) + 0.5f);
	(void)la_ultima(m, jinete, &n);
	PIDE(n == 1 && ee_sk_queue_of(m, cuartel) && !ee_sk_queue_of(m, establo));
	/* cancelar el tercero del cuartel: ni el primero ni el establo se enteran */
	PIDE(ee_sk_queue(m, 0, jinete) == 0);
	pasa(m, 1.0f);
	memcpy(antes, m->stock[0], sizeof antes);
	falta = ee_sk_queue_of(m, cuartel)->falta;
	n = ee_sk_queue_of(m, cuartel)->n;
	PIDE(ee_sk_object_cost(m, soldado, coste) == 0);
	PIDE(ee_sk_cancel_order(m, 1, cuartel, 2, NULL) != 0 && ee_sk_cancel_order(m, 0, cuartel, n, NULL) != 0);
	PIDE(ee_sk_cancel_order(m, 0, cuartel, 2, devuelto) == 0 && !memcmp(devuelto, coste, sizeof coste));
	for (i = 0; i < 7; i++)
		PIDE(m->stock[0][i] == antes[i] + coste[i]);
	PIDE(ee_sk_queue_of(m, cuartel)->n == n - 1 && ee_sk_queue_of(m, establo)->n == 1);
	PIDE(ee_sk_queue_of(m, cuartel)->falta >= falta && ee_sk_queue_of(m, cuartel)->falta <= falta);
	/* cancelar el primero empieza el siguiente desde cero */
	PIDE(ee_sk_cancel_order(m, 0, cuartel, 0, NULL) == 0);
	PIDE(fabsf(ee_sk_queue_of(m, cuartel)->falta - ee_sk_object_time(m, soldado)) < 0.001f);

	/* si cae, vuelve lo de toda su cola; el otro sigue */
	n = ee_sk_queue_of(m, cuartel)->n;
	memcpy(antes, m->stock[0], sizeof antes);
	m->entities[cuartel].hp = 1.0f;
	i = ee_sk_spawn(m, 379, 1, 102.0f, 20.0f);
	PIDE(i >= 0);
	ee_sk_order_attack(m, 1, &i, 1, cuartel);
	for (i = 0; i < 300 && m->entities[cuartel].alive; i++)
		ee_sk_update(m, 0.1f);
	PIDE(!m->entities[cuartel].alive && !ee_sk_queue_of(m, cuartel));
	memcpy(despues, m->stock[0], sizeof despues);
	for (i = 0; i < 7; i++)
		PIDE(fabsf(despues[i] - antes[i] - (float)n * coste[i]) < 0.01f);
	/* y si se convierte, vuelve a quien lo pago */
	if (!ee_sk_queue_of(m, establo))
		PIDE(ee_sk_queue_at(m, 0, establo, jinete) == 0);
	PIDE(ee_sk_object_cost(m, jinete, coste) == 0);
	memcpy(antes, m->stock[0], sizeof antes);
	memcpy(despues, m->stock[1], sizeof despues);
	m->entities[establo].team = 1;
	ee_sk_update(m, 0.1f);
	PIDE(m->n_colas == 0);
	for (i = 0; i < 7; i++)
		PIDE(fabsf(m->stock[0][i] - antes[i] - coste[i]) < 0.01f &&
			fabsf(m->stock[1][i] - despues[i]) < 0.01f);
	/* en obras no entrena */
	m->entities[establo].team = 0;
	m->entities[establo].under_construction = 1;
	PIDE(ee_sk_queue_at(m, 0, establo, jinete) != 0);
	return 0;
}

/* Los aviones, a la base en la que se encargan; y el hueco de un edificio caido no deja sus
 * encargos al que se levante en el. */
static int prueba_bases(const play_game *g, ee_sk_match *m)
{
	int a, b, u, n, i, nuevo;
	float antes;

	empieza(g, m, 10);
	a = ee_sk_spawn(m, EE_SK_AIRPORT_ID, 0, 20.0f, 95.0f);
	b = ee_sk_spawn(m, EE_SK_AIRPORT_ID, 0, 95.0f, 20.0f);
	PIDE(a >= 0 && b >= 0);
	for (i = 0; i < EE_SK_HANGAR; i++)
		PIDE(ee_sk_queue_at(m, 0, b, CAZA) == 0);
	PIDE(ee_sk_queue_at(m, 0, b, CAZA) != 0 && ee_sk_hangar_ok(m, 0, CAZA));
	PIDE(ee_sk_least_busy(m, 0, CAZA, NULL, 0) == a);
	PIDE(ee_sk_queue(m, 0, CAZA) == 0 && ee_sk_queue_of(m, a)->n == 1);
	pasa(m, ee_sk_object_time(m, CAZA) + 0.5f);
	(void)la_ultima(m, CAZA, &n);
	PIDE(n == 2 && ee_sk_planes_aboard(m, a, NULL) == 1 && ee_sk_planes_aboard(m, b, NULL) == 1);
	u = ee_sk_spawn(m, EE_SK_CARRIER_ID, 0, 60.0f, 60.0f);
	PIDE(u >= 0 && ee_sk_queue_at(m, 0, u, CORSAIR) == 0 && ee_sk_queue_at(m, 0, a, CORSAIR) != 0);
	pasa(m, ee_sk_object_time(m, CORSAIR) + 0.5f);
	PIDE(ee_sk_planes_aboard(m, u, NULL) == 1);
	antes = m->stock[0][EE_RESOURCE_GOLD];
	for (i = 0; i < (int)m->n_entities; i++)
		m->entities[i].alive = i != b && m->entities[i].alive;
	for (nuevo = -1; nuevo != b; ) {
		nuevo = ee_sk_spawn(m, EE_SK_AIRPORT_ID, 0, 95.0f, 20.0f);
		PIDE(nuevo >= 0 && nuevo <= b);
	}
	PIDE(!ee_sk_queue_of(m, b) && m->stock[0][EE_RESOURCE_GOLD] > antes);
	return 0;
}

/* El rival usa a la vez su cuartel y su establo, y no llena ninguna cola. */
static int prueba_rival(const play_game *g, ee_sk_match *m)
{
	int cuarteles[2], establo, paso, a_la_vez = 0, los_dos = 0, k;
	size_t i;

	empieza(g, m, EPOCA);
	m->ia_parada = 0;
	cuarteles[0] = ee_sk_spawn(m, EE_SK_BARRACKS_ID, 1, 90.0f, 70.0f);
	cuarteles[1] = ee_sk_spawn(m, EE_SK_BARRACKS_ID, 1, 70.0f, 90.0f);
	establo = ee_sk_spawn(m, ESTABLO, 1, 70.0f, 70.0f);
	for (k = 0; k < 10; k++)
		(void)ee_sk_spawn(m, EE_SK_CITIZEN_ID, 1, 80.0f + (float)k, 80.0f);
	m->ia[1].oleada = 3; /* que quiera bastantes */
	for (paso = 0; paso < 1200; paso++) {
		llena(m);
		ee_sk_update(m, 0.1f);
		k = !!ee_sk_queue_of(m, cuarteles[0]) + !!ee_sk_queue_of(m, cuarteles[1]) +
			!!ee_sk_queue_of(m, establo);
		a_la_vez = k > a_la_vez ? k : a_la_vez;
		los_dos |= ee_sk_queue_of(m, establo) &&
			(ee_sk_queue_of(m, cuarteles[0]) || ee_sk_queue_of(m, cuarteles[1]));
		for (i = 0; i < m->n_colas; i++)
			PIDE(m->colas[i].n > 0 && m->colas[i].n <= 2 && m->colas[i].equipo == 1);
	}
	PIDE(a_la_vez >= 2 && los_dos);
	return 0;
}

int comprueba_colas(play_game *g)
{
	static const struct {
		const char *nombre;
		int (*prueba)(const play_game *g, ee_sk_match *m);
	} pruebas[] = {
		{ "dos establos", prueba_dos_establos },
		{ "cuartel y establo", prueba_a_la_vez },
		{ "bases", prueba_bases },
		{ "rival", prueba_rival },
	};
	ee_sk_match *m;
	size_t i;
	int rc = 0;

	if (!g->has_techtree || !g->has_economy)
		return 0;
	m = (ee_sk_match *)ee_calloc(1, sizeof *m);
	for (i = 0; i < sizeof pruebas / sizeof pruebas[0]; i++) {
		if (pruebas[i].prueba(g, m) != 0) {
			printf("  colas: falla %s\n", pruebas[i].nombre);
			rc = -1;
		}
		ee_sk_free(m);
	}
	free(m);
	return rc;
}

static void clic(play_game *g, int boton, const hud_zona *z)
{
	int x = z->x + z->w / 2, y = z->y + z->h / 2;

	raton_pulsa(g, boton, x, y, g->width, g->height, 0);
	raton_suelta(g, boton, x, y, g->width, g->height);
}

static void elige(ee_sk_match *m, int a, int b)
{
	int i;

	for (i = 0; i < (int)m->n_entities; i++)
		m->entities[i].selected = i == a || i == b;
}

/* La tarjeta sin nada seleccionado, el paso de un edificio a otro, las cifras, cancelar en el
 * panel, y varios a la vez. */
int comprueba_colas_con_raton(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	int a, b, i, k, edificio, w = g->width, h = g->height, casilla = 0;
	uint32_t tipos[EE_SK_ROSTER_MAX];
	float antes[7];
	hud_geo geo;
	hud_zona z;
	size_t n;

	if (!m->techtree || !m->economy)
		return 0;
	m->relieve = NULL;
	m->epoch[0] = m->epoch[1] = EPOCA;
	ee_sk_reset(m);
	m->source_mask = ~0u;
	llena(m);
	a = ee_sk_spawn(m, ESTABLO, 0, 0.3f * m->width, 0.7f * m->height);
	b = ee_sk_spawn(m, ESTABLO, 0, 0.7f * m->width, 0.7f * m->height);
	(void)ee_sk_spawn(m, EE_SK_HOUSE_ID, 0, 0.5f * m->width, 0.8f * m->height);
	i = ee_sk_spawn(m, EE_SK_BARRACKS_ID, 0, 0.5f * m->width, 0.9f * m->height);
	m->entities[i].under_construction = 1;
	elige(m, -1, -1);
	/* la capital y el establo; ni la casa ni el cuartel en obras. Las cifras, a los grupos */
	n = hud_lista_elige(g, tipos, EE_SK_ROSTER_MAX);
	PIDE(n == 2 && tipos[0] == EE_SK_CAPITAL_ID && tipos[1] == ESTABLO);
	PIDE(hud_geometria(g, w, h, &geo) && geo.n_elige == 2 && !geo.n_unidades);
	(void)pulsa_tecla(g, '1');
	PIDE(m->n_colas == 0 && strstr(g->aviso, "grupo"));
	/* un clic elige uno y lleva la camara; otro enseguida, el siguiente, sin encargar nada */
	g->reloj_ms += 1000;
	PIDE(hud_zona_casilla(&geo, EE_PLAY_CASILLA_ELIGE - 1, &z));
	clic(g, EE_PLAY_BOTON_IZQUIERDO, &z);
	PIDE(m->entities[a].selected && !m->entities[b].selected && hud_entrena(g));
	PIDE(fabsf(g->center_x - m->entities[a].x) < 0.01f && fabsf(g->center_y - m->entities[a].y) < 0.01f);
	g->reloj_ms += 200;
	clic(g, EE_PLAY_BOTON_IZQUIERDO, &z);
	PIDE(m->entities[b].selected && !m->entities[a].selected && m->n_colas == 0);
	PIDE(fabsf(g->center_x - m->entities[b].x) < 0.01f);
	/* y al soltar la seleccion y volver, tambien pasa al siguiente */
	g->reloj_ms += 1000;
	elige(m, -1, -1);
	clic(g, EE_PLAY_BOTON_IZQUIERDO, &z);
	PIDE(m->entities[a].selected);
	g->reloj_ms += 1000;
	/* el boton del titulo, a todos los tamanos */
	PIDE(hud_geometria(g, w, h, &geo) && hud_zona_casilla(&geo, EE_PLAY_CASILLA_SIGUIENTE, &z));
	clic(g, EE_PLAY_BOTON_IZQUIERDO, &z);
	PIDE(m->entities[b].selected && !m->entities[a].selected);
	g->reloj_ms += 1000;
	/* encargos en el elegido, por la casilla de la primera que se pueda */
	while (casilla < 10 && estado_casilla(g, casilla, g->aviso, sizeof g->aviso) != EE_PLAY_ORDEN_LISTA)
		casilla++;
	PIDE(casilla < 9 && hud_geometria(g, w, h, &geo) && hud_zona_casilla(&geo, casilla, &z));
	memcpy(antes, m->stock[0], sizeof antes);
	clic(g, EE_PLAY_BOTON_IZQUIERDO, &z);
	(void)pulsa_tecla(g, '1' + casilla);
	(void)pulsa_tecla(g, '1' + casilla);
	PIDE(ee_sk_queue_of(m, b) && ee_sk_queue_of(m, b)->n == 3 && !ee_sk_queue_of(m, a));
	/* un clic en el segundo encargo del panel lo cancela; Supr y el derecho, el ultimo */
	for (i = geo.seleccion.x, k = -1; i < geo.seleccion.x + geo.seleccion.w && k != 1; i++)
		k = hud_encargo(g, i, geo.seleccion.y + 98 * geo.escala / 100, w, h, &edificio);
	PIDE(k == 1 && edificio == b);
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, i, geo.seleccion.y + 98 * geo.escala / 100, w, h, 0);
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, i, geo.seleccion.y + 98 * geo.escala / 100, w, h);
	PIDE(ee_sk_queue_of(m, b)->n == 2 && !strncmp(g->aviso, "Cancelado: ", 11));
	(void)pulsa_tecla(g, EE_PLAY_TECLA_SUPR);
	PIDE(ee_sk_queue_of(m, b)->n == 1);
	clic(g, EE_PLAY_BOTON_DERECHO, &z);
	PIDE(m->n_colas == 0 && !memcmp(antes, m->stock[0], sizeof antes));
	/* con los dos, se reparte, y Supr quita del que mas tiene; el de otro no se toca */
	elige(m, a, b);
	for (i = 0; i < 3; i++)
		(void)pulsa_tecla(g, '1' + casilla);
	PIDE(ee_sk_queue_of(m, a)->n == 2 && ee_sk_queue_of(m, b)->n == 1);
	PIDE(hud_geometria(g, w, h, &geo) && !geo.boton_siguiente.w);
	(void)pulsa_tecla(g, EE_PLAY_TECLA_SUPR);
	PIDE(ee_sk_queue_of(m, a)->n == 1 && ee_sk_queue_of(m, b)->n == 1);
	elige(m, a, -1);
	(void)pulsa_tecla(g, EE_PLAY_TECLA_SUPR);
	(void)pulsa_tecla(g, EE_PLAY_TECLA_SUPR);
	PIDE(!ee_sk_queue_of(m, a) && ee_sk_queue_of(m, b)->n == 1 && g->aviso_error);
	return 0;
}
