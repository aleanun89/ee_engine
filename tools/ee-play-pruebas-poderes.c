/* SPDX-License-Identifier: GPL-3.0-only */
/* Comprobaciones de los poderes de civilizacion en la interfaz: cada boton, con el raton y con su
 * tecla, y lo que avisan y dibujan. Las reglas las prueba ee-civ. */
#include "ee-play-efectos.h"
#include "ee-play-hud.h"
#include "ee-play-niebla.h"
#include "ee-play-poderes.h"
#include "ee-play-religion.h"
#include "ee-play-translucidos.h"
#include "ee/ee.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Falla diciendo donde. */
#define PIDE(condicion) do { \
	if (!(condicion)) { \
		printf("  poderes, linea %d: %s\n", __LINE__, #condicion); \
		return -1; \
	} \
} while (0)

enum { GARROTE = 20 };

static int todo_tierra(const void *datos, float x, float y)
{
	(void)datos;
	(void)x;
	(void)y;
	return EE_SK_SUELO_TIERRA;
}

static int todo_agua(const void *datos, float x, float y)
{
	(void)datos;
	(void)x;
	(void)y;
	return EE_SK_SUELO_AGUA;
}

/* Partida nueva solo con las capitales y con ese poder el jugador. 0 si los datos lo traen. */
static int empieza(play_game *g, uint32_t numero, int epoca, int agua)
{
	ee_sk_match *m = &g->skirmish;
	ee_civ c;
	size_t i;

	memset(&c, 0, sizeof c);
	snprintf(c.nombre, sizeof c.nombre, "prueba");
	for (i = 0; i < g->civs.n_poderes; i++)
		if (g->civs.poderes[i].numero == numero)
			c.poder[c.n_poderes++] = &g->civs.poderes[i];
	if (!c.n_poderes)
		return -1;
	ee_sk_free(m);
	ee_sk_init(m, &g->economy, (float)g->terrain.width, (float)g->terrain.height, g->rate_scale);
	ee_sk_set_ground(m, agua ? todo_agua : todo_tierra, NULL);
	(void)ee_sk_set_religion(m, g->has_religion ? &g->religion : NULL);
	ee_sk_set_techtree(m, &g->techtree);
	if (ee_sk_set_civs(m, &g->civs) != 0 || ee_sk_set_civ(m, 0, &c) != 0)
		return -1;
	m->epoch[0] = m->epoch[1] = epoca;
	ee_sk_start_team(m, 0);
	ee_sk_start_team(m, 1);
	ee_sk_reset(m);
	m->ia_parada = 1;
	for (i = 0; i < m->n_entities; i++)
		if (!m->entities[i].building)
			m->entities[i].alive = 0;
	for (i = EE_RESOURCE_FOOD; i <= EE_RESOURCE_IRON; i++)
		m->stock[0][i] = 5000.0f;
	g->modo_marcha = g->modo_poblar = g->aviso_error = 0;
	g->modo_construccion = 0;
	g->aviso[0] = '\0';
	efectos_olvida();
	religion_olvida(g);
	poderes_olvida(g);
	return 0;
}

static void elige(ee_sk_match *m, int cual)
{
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		m->entities[i].selected = (int)i == cual;
}

static void pincha(play_game *g, int boton, float x, float y)
{
	int sx, sy;

	proyecta_xy(g, x, y, altura_xy(&g->terrain, x, y), g->width, g->height, &sx, &sy);
	raton_pulsa(g, boton, sx, sy, g->width, g->height, 0);
	raton_suelta(g, boton, sx, sy, g->width, g->height);
}

static void pasa(play_game *g, float segundos)
{
	int k;

	for (k = 0; k < (int)(segundos * 10.0f + 0.5f); k++)
		avanza_escaramuza(g, 0.1f);
}

/* La casilla tiene tecla, dibujo y texto. */
static int prueba_casilla(play_game *g, int casilla)
{
	char titulo[80], lineas[2][160];

	PIDE(orden_de_tecla(g, hud_tecla_en_minuscula(tecla_de_orden(casilla))) == casilla);
	PIDE(miniatura_de(g, religion_boton(g, casilla)) != NULL && religion_titulo(casilla)[0]);
	ayuda_orden(g, casilla, titulo, sizeof titulo, lineas);
	PIDE(titulo[0] && lineas[0][0] && lineas[1][0]);
	return 0;
}

/* Clic en el boton suelto. 0 si no estaba. */
static int pulsa_suelto(play_game *g, int cual)
{
	char texto[96];
	hud_zona z;

	if (!poderes_suelto(g, cual, g->width, g->height, &z, texto, sizeof texto) || !texto[0] || z.x < 0 ||
		z.y < 0 || z.x + z.w > g->width || z.y + z.h > g->height)
		return 0;
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, z.x + z.w / 2, z.y + z.h / 2, g->width, g->height, 0);
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, z.x + z.w / 2, z.y + z.h / 2, g->width, g->height);
	return 1;
}

static int prueba_mercado(play_game *g, float mx, float my)
{
	static const int recursos[4] = { EE_RESOURCE_FOOD, EE_RESOURCE_WOOD, EE_RESOURCE_STONE,
		EE_RESOURCE_IRON };
	ee_sk_match *m = &g->skirmish;
	int casillas[EE_PLAY_ORDENES], mercado, k;
	char motivo[160];

	PIDE(empieza(g, EE_CIV_PODER_MERCADO, 9, 0) == 0);
	mercado = ee_sk_spawn(m, EE_SK_MERCADO_ID, 0, mx, my);
	PIDE(mercado >= 0);
	elige(m, mercado);
	PIDE(hud_lista_ordenes(g, casillas) == 8);
	for (k = 0; k < 8; k++) {
		float antes = m->stock[0][recursos[k % 4]], oro = m->stock[0][EE_RESOURCE_GOLD];

		if (prueba_casilla(g, casillas[k]) != 0)
			return -1;
		PIDE(estado_casilla(g, casillas[k], motivo, sizeof motivo) == EE_PLAY_ORDEN_LISTA);
		(void)pulsa_tecla(g, hud_tecla_en_minuscula(tecla_de_orden(casillas[k])));
		PIDE(g->aviso[0] && !g->aviso_error);
		PIDE(fabsf(m->stock[0][recursos[k % 4]] - antes) > 99.0f &&
			(m->stock[0][recursos[k % 4]] > antes) == (k < 4) &&
			(m->stock[0][EE_RESOURCE_GOLD] < oro) == (k < 4));
	}
	/* sin oro no se compra y sin comida no se vende */
	m->stock[0][EE_RESOURCE_GOLD] = m->stock[0][EE_RESOURCE_FOOD] = 0.0f;
	for (k = 0; k < 5; k += 4) {
		motivo[0] = '\0';
		PIDE(estado_casilla(g, casillas[k], motivo, sizeof motivo) == EE_PLAY_ORDEN_SIN_RECURSOS &&
			motivo[0]);
		g->aviso_error = 0;
		(void)pulsa_tecla(g, hud_tecla_en_minuscula(tecla_de_orden(casillas[k])));
		PIDE(g->aviso_error);
	}
	PIDE(!(m->stock[0][EE_RESOURCE_FOOD] > 0.0f) && !(m->stock[0][EE_RESOURCE_GOLD] > 0.0f));
	return 0;
}

static int prueba_fanatismo(play_game *g, float mx, float my)
{
	ee_sk_match *m = &g->skirmish;
	int casillas[EE_PLAY_ORDENES], uno;
	char motivo[160];

	PIDE(empieza(g, EE_CIV_PODER_FANATISMO, 5, 0) == 0);
	uno = ee_sk_spawn(m, GARROTE, 0, mx, my);
	elige(m, uno);
	PIDE(hud_lista_ordenes(g, casillas) == 1 && casillas[0] == EE_PLAY_CASILLA_FANATISMO);
	if (prueba_casilla(g, casillas[0]) != 0)
		return -1;
	(void)pulsa_tecla(g, 'f');
	PIDE(m->entities[uno].fanatico > 0.0f && !g->aviso_error);
	/* ya lo es: sigue ahi, apagada, y no le quita mas vida */
	PIDE(hud_lista_ordenes(g, casillas) == 1 &&
		estado_casilla(g, casillas[0], motivo, sizeof motivo) == EE_PLAY_ORDEN_ESPERA);
	(void)pulsa_tecla(g, 'f');
	PIDE(m->entities[uno].hp > 0.7f * m->entities[uno].max_hp && g->aviso_error);
	return 0;
}

static int prueba_sabotaje(play_game *g, float mx, float my)
{
	ee_sk_match *m = &g->skirmish;
	int casillas[EE_PLAY_ORDENES], sas, ninja, casa, mia;
	char motivo[160];
	float vida;

	PIDE(empieza(g, EE_CIV_PODER_SAS, 9, 0) == 0);
	sas = ee_sk_spawn(m, EE_SK_SAS_ID, 0, mx - 4.0f, my);
	casa = ee_sk_spawn(m, EE_SK_BARRACKS_ID, 1, mx + 1.0f, my);
	PIDE(sas >= 0 && casa >= 0);
	elige(m, sas);
	PIDE(hud_lista_ordenes(g, casillas) == 1);
	if (prueba_casilla(g, casillas[0]) != 0)
		return -1;
	m->entities[sas].poder = 0.0f;
	PIDE(estado_casilla(g, casillas[0], motivo, sizeof motivo) == EE_PLAY_ORDEN_ESPERA);
	(void)pulsa_tecla(g, 's');
	PIDE(!g->modo_marcha && g->aviso_error);
	m->entities[sas].poder = 100.0f;
	(void)pulsa_tecla(g, 's');
	PIDE(g->modo_marcha == EE_PLAY_MODO_SABOTAJE && orden_elegida(g, casillas[0]));
	PIDE(religion_texto_modo(g->modo_marcha)[0]);
	/* al suelo, no */
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, mx - 2.0f, my + 4.0f);
	PIDE(!g->modo_marcha && g->aviso_error && m->entities[sas].state == EE_SK_IDLE);
	(void)pulsa_tecla(g, 's');
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, mx + 1.0f, my);
	PIDE(!g->aviso_error && m->entities[sas].state == EE_SK_SABOTAGE);
	vida = m->entities[casa].hp;
	pasa(g, 12.0f);
	PIDE(m->entities[casa].hp < vida - 50.0f);
	PIDE(!(poderes_calado(m, &m->entities[sas]) > 0.0f));

	/* nadando va hundido, y los demas no */
	PIDE(empieza(g, EE_CIV_PODER_SAS, 9, 1) == 0);
	sas = ee_sk_spawn(m, EE_SK_SAS_ID, 0, mx, my);
	PIDE(poderes_calado(m, &m->entities[sas]) > 0.0f);
	m->entities[sas].type_id = GARROTE;
	PIDE(!(poderes_calado(m, &m->entities[sas]) > 0.0f));

	/* la bomba logica para el edificio, y a quien le toca se le dice una vez */
	PIDE(empieza(g, EE_CIV_PODER_NINJA, 14, 0) == 0);
	ninja = ee_sk_spawn(m, EE_SK_NINJA_ID, 0, mx - 4.0f, my);
	casa = ee_sk_spawn(m, EE_SK_BARRACKS_ID, 1, mx + 1.0f, my);
	mia = ee_sk_spawn(m, EE_SK_BARRACKS_ID, 0, mx - 9.0f, my);
	PIDE(ninja >= 0 && casa >= 0 && mia >= 0);
	elige(m, ninja);
	m->entities[ninja].poder = 100.0f;
	(void)pulsa_tecla(g, 's');
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, mx + 1.0f, my);
	pasa(g, 5.0f);
	PIDE(ee_sk_disabled(&m->entities[casa]));
	g->aviso[0] = '\0';
	m->entities[mia].apagado = 20.0f;
	PIDE(poderes_vigila(g) && g->aviso_error && g->aviso[0]);
	PIDE(!poderes_vigila(g));
	return 0;
}

static size_t cuantos_vivos(const ee_sk_match *m)
{
	size_t i, n = 0;

	for (i = 0; i < m->n_entities; i++)
		n += m->entities[i].alive != 0;
	return n;
}

static int prueba_inmediata(play_game *g, float mx, float my, ee_framebuffer *a, ee_framebuffer *b)
{
	ee_sk_match *m = &g->skirmish;
	int cuartel, otro, k;
	size_t bytes = (size_t)g->width * (size_t)g->height * 4, vivos;
	uint32_t ids[EE_SK_ROSTER_MAX];
	float coste[7], caro[7];
	char motivo[160];

	PIDE(empieza(g, EE_CIV_PODER_INMEDIATA, 5, 0) == 0);
	cuartel = ee_sk_spawn(m, EE_SK_BARRACKS_ID, 0, mx, my);
	otro = ee_sk_spawn(m, EE_SK_BARRACKS_ID, 0, mx + 7.0f, my);
	elige(m, cuartel);
	/* antes de los cinco minutos, no */
	PIDE(pulsa_suelto(g, SUELTO_INMEDIATA) && !m->entities[cuartel].inmediata && g->aviso_error);
	m->time = EE_SK_INMEDIATA_DESDE + 1.0f;
	render_escaramuza(g, a);
	PIDE(pulsa_suelto(g, SUELTO_INMEDIATA) && m->entities[cuartel].inmediata && !g->aviso_error);
	render_escaramuza(g, b);
	PIDE(memcmp(a->color, b->color, bytes));
	/* con la tecla se quita y se pone, y solo hay uno */
	(void)pulsa_tecla(g, 0xf1);
	PIDE(!m->entities[cuartel].inmediata);
	(void)pulsa_tecla(g, EE_PLAY_TECLA_F7);
	PIDE(m->entities[cuartel].inmediata);
	elige(m, otro);
	(void)pulsa_tecla(g, 0xf1);
	PIDE(m->entities[otro].inmediata && !m->entities[cuartel].inmediata);
	/* la casilla cuenta el recargo: con lo justo para el precio normal, no llega */
	PIDE(hud_lista_unidades(g, ids, EE_SK_ROSTER_MAX) > 0);
	PIDE(ee_sk_queue_cost(m, 0, -1, ids[0], coste) == 0 &&
		ee_sk_queue_cost(m, 0, otro, ids[0], caro) == 0);
	for (k = 0; k < 7; k++)
		m->stock[0][k] = coste[k];
	PIDE(estado_casilla(g, 0, motivo, sizeof motivo) == EE_PLAY_ORDEN_SIN_RECURSOS);
	for (k = 0; k < 7; k++)
		m->stock[0][k] = caro[k];
	PIDE(estado_casilla(g, 0, motivo, sizeof motivo) == EE_PLAY_ORDEN_LISTA);
	vivos = cuantos_vivos(m);
	(void)pulsa_tecla(g, '1');
	pasa(g, 0.3f);
	PIDE(cuantos_vivos(m) > vivos);
	/* a un ciudadano no le sale */
	k = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, mx, my + 6.0f);
	elige(m, k);
	PIDE(!pulsa_suelto(g, SUELTO_INMEDIATA));
	return 0;
}

static int prueba_alista(play_game *g, float mx, float my)
{
	ee_sk_match *m = &g->skirmish;
	int uno, otro;

	PIDE(empieza(g, EE_CIV_PODER_BUNDESWEHR, 5, 0) == 0);
	uno = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, mx, my);
	elige(m, uno);
	PIDE(pulsa_suelto(g, SUELTO_ALISTA) && g->aviso_error && m->entities[uno].type_id == EE_SK_CITIZEN_ID);
	PIDE(empieza(g, EE_CIV_PODER_BUNDESWEHR, 9, 0) == 0);
	uno = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, mx, my);
	otro = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, mx + 2.0f, my);
	elige(m, uno);
	PIDE(pulsa_suelto(g, SUELTO_ALISTA) && !g->aviso_error);
	PIDE(m->entities[uno].type_id != EE_SK_CITIZEN_ID && m->entities[otro].type_id == EE_SK_CITIZEN_ID);
	elige(m, otro);
	(void)pulsa_tecla(g, EE_PLAY_TECLA_F7);
	PIDE(m->entities[otro].type_id == m->entities[uno].type_id);
	return 0;
}

/* La L con la base: el misil sale, y despues hay que esperar. */
static int prueba_base(play_game *g, float mx, float my)
{
	ee_sk_match *m = &g->skirmish;
	int base;

	PIDE(empieza(g, EE_CIV_PODER_MISILES, 12, 0) == 0);
	base = ee_sk_spawn(m, EE_SK_BASE_MISILES_ID, 0, mx - 5.0f, my);
	PIDE(base >= 0);
	elige(m, base);
	/* los que se le encargan son los que tiene */
	m->entities[base].misiles = 0;
	(void)pulsa_tecla(g, 'l');
	PIDE(g->modo_marcha != EE_PLAY_MODO_MISIL);
	m->entities[base].misiles = 2;
	(void)pulsa_tecla(g, 'l');
	PIDE(g->modo_marcha == EE_PLAY_MODO_MISIL);
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, mx + 3.0f, my);
	PIDE(m->misiles.n == 1 && m->entities[base].misiles == 1 && !g->aviso_error);
	(void)pulsa_tecla(g, 'l');
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, mx + 3.0f, my);
	PIDE(m->misiles.n == 1 && g->aviso_error);
	return 0;
}

/* Lo que arde echa humo. */
static int prueba_fuego(play_game *g, float mx, float my, ee_framebuffer *a, ee_framebuffer *b)
{
	ee_sk_match *m = &g->skirmish;
	size_t bytes = (size_t)g->width * (size_t)g->height * 4;
	int casa, k;

	PIDE(empieza(g, EE_CIV_PODER_FLECHAS, 5, 0) == 0);
	casa = ee_sk_spawn(m, EE_SK_HOUSE_ID, 0, mx, my);
	elige(m, -1);
	pasa(g, 0.2f);
	render_escaramuza(g, a);
	m->entities[casa].fuego = 30.0f;
	m->entities[casa].fuego_golpe = 30.0f;
	m->entities[casa].fuego_de = 2;
	for (k = 0; k < 10; k++) {
		pasa(g, 0.1f);
		render_escaramuza(g, b);
	}
	PIDE(memcmp(a->color, b->color, bytes));
	return 0;
}

/* Los que traen un poder: el primer objeto con regla que lo pide. */
static uint32_t objeto_de(const play_game *g, uint32_t poder, int edificio)
{
	uint32_t id;

	for (id = 1; id < g->economy.n_objects; id++)
		if (ee_sk_power_of(id) == poder && ee_sk_rule_of(&g->skirmish, id) &&
			ee_sk_rule_of(&g->skirmish, id)->building == edificio)
			return id;
	return 0;
}

/* Los cruzados atacan con el derecho y convierten con la C; la torre, con el derecho. */
static int prueba_convierte(play_game *g, float mx, float my)
{
	ee_sk_match *m = &g->skirmish;
	int casillas[EE_PLAY_ORDENES], uno, otro, lejos;
	uint32_t id;

	PIDE(empieza(g, EE_CIV_PODER_CRUZADOS, 4, 0) == 0);
	id = objeto_de(g, EE_CIV_PODER_CRUZADOS, 0);
	PIDE(id && ee_sk_is_priest(m, id));
	uno = ee_sk_spawn(m, id, 0, mx - 3.0f, my);
	otro = ee_sk_spawn(m, GARROTE, 1, mx + 1.0f, my);
	elige(m, uno);
	m->entities[uno].poder = 100.0f;
	PIDE(hud_lista_ordenes(g, casillas) == 1 && casillas[0] == EE_PLAY_CASILLA_CONVIERTE);
	if (prueba_casilla(g, casillas[0]) != 0)
		return -1;
	pincha(g, EE_PLAY_BOTON_DERECHO, mx + 1.0f, my);
	PIDE(m->entities[uno].state == EE_SK_ATTACK && !g->aviso_error);
	(void)pulsa_tecla(g, 'c');
	PIDE(g->modo_marcha == EE_PLAY_MODO_CONVIERTE && orden_elegida(g, casillas[0]));
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, mx - 1.0f, my + 5.0f); /* al suelo */
	PIDE(g->aviso_error && !g->modo_marcha);
	(void)pulsa_tecla(g, 'c');
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, mx + 1.0f, my);
	PIDE(!g->aviso_error && m->entities[uno].state == EE_SK_CONVERT && m->entities[uno].target == otro);

	PIDE(empieza(g, EE_CIV_PODER_TORRE, 5, 0) == 0);
	uno = ee_sk_spawn(m, EE_TORRE_SACERDOTES_ID, 0, mx - 3.0f, my);
	PIDE(uno >= 0 && ee_sk_is_priest(m, EE_TORRE_SACERDOTES_ID));
	otro = ee_sk_spawn(m, GARROTE, 1, mx, my);
	lejos = ee_sk_spawn(m, GARROTE, 1, mx + 9.0f, my);
	elige(m, uno);
	m->entities[uno].poder = 100.0f;
	pincha(g, EE_PLAY_BOTON_DERECHO, mx + 9.0f, my);
	PIDE(g->aviso_error && m->entities[uno].target != lejos);
	pincha(g, EE_PLAY_BOTON_DERECHO, mx, my);
	PIDE(m->entities[uno].state == EE_SK_CONVERT && m->entities[uno].target == otro);
	return 0;
}

/* Ocultar la zona del Capitolio: boton, tecla y lo propio que se ve de otra manera. */
static int prueba_tapa(play_game *g, float mx, float my, ee_framebuffer *a, ee_framebuffer *b)
{
	ee_sk_match *m = &g->skirmish;
	size_t bytes = (size_t)g->width * (size_t)g->height * 4;
	int casa, uno;

	PIDE(empieza(g, EE_CIV_PODER_OCULTACION, 5, 0) == 0);
	casa = ee_sk_spawn(m, EE_SK_CAPITAL_ID, 0, mx, my);
	uno = ee_sk_spawn(m, GARROTE, 0, mx + 4.0f, my - 2.0f);
	PIDE(casa >= 0 && uno >= 0);
	elige(m, casa);
	m->entities[casa].poder = 10.0f;
	PIDE(pulsa_suelto(g, SUELTO_TAPA) && g->aviso_error && !(m->entities[casa].tapa > 0.0f));
	m->entities[casa].poder = 100.0f;
	PIDE(pulsa_suelto(g, SUELTO_TAPA) && !g->aviso_error && m->entities[casa].tapa > 0.0f);
	(void)pulsa_tecla(g, EE_PLAY_TECLA_F7);
	PIDE(g->aviso_error); /* ya lo esta */
	m->entities[casa].tapa = 0.0f;
	m->entities[casa].poder = 100.0f;
	(void)pulsa_tecla(g, EE_PLAY_TECLA_F7);
	PIDE(m->entities[casa].tapa > 0.0f && !g->aviso_error);
	pasa(g, 0.2f);
	PIDE(m->entities[uno].tapado && m->entities[casa].tapado);
	elige(m, -1);
	render_escaramuza(g, a);
	PIDE(translucido((size_t)uno) && translucido((size_t)casa));
	m->entities[uno].tapado = 0;
	render_escaramuza(g, b);
	PIDE(!translucido((size_t)uno) && memcmp(a->color, b->color, bytes));
	return 0;
}

int comprueba_poderes(play_game *g)
{
	ee_sk_match *guardada;
	ee_framebuffer a, b;
	float x = g->center_x, y = g->center_y, distancia = g->distance;
	float mx = 0.5f * (float)g->terrain.width, my = 0.5f * (float)g->terrain.height;
	size_t recursos = g->n_resources;
	int rc = -1;

	if (!g->has_civs || !g->civs.n_poderes) {
		printf("  poderes de civilizacion: no estan sus datos (son de la expansion)\n");
		return 0;
	}
	guardada = (ee_sk_match *)ee_malloc(sizeof *guardada);
	*guardada = g->skirmish;
	memset(&g->skirmish, 0, sizeof g->skirmish);
	g->n_resources = 0;
	g->distance = 20.0f;
	g->center_x = mx;
	g->center_y = my;
	memset(&a, 0, sizeof a);
	memset(&b, 0, sizeof b);
	if (ee_fb_init(&a, g->width, g->height) == 0 && ee_fb_init(&b, g->width, g->height) == 0 &&
		prueba_mercado(g, mx, my) == 0 && prueba_fanatismo(g, mx, my) == 0 &&
		prueba_sabotaje(g, mx, my) == 0 && prueba_inmediata(g, mx, my, &a, &b) == 0 &&
		prueba_alista(g, mx, my) == 0 && prueba_base(g, mx, my) == 0 &&
		prueba_fuego(g, mx, my, &a, &b) == 0 && prueba_convierte(g, mx, my) == 0 &&
		prueba_tapa(g, mx, my, &a, &b) == 0)
		rc = 0;
	ee_fb_free(&a);
	ee_fb_free(&b);
	ee_sk_free(&g->skirmish);
	g->skirmish = *guardada;
	free(guardada);
	g->n_resources = recursos;
	g->distance = distancia;
	g->center_x = x;
	g->center_y = y;
	g->modo_marcha = g->modo_poblar = g->aviso_error = 0;
	g->aviso[0] = '\0';
	efectos_olvida();
	religion_olvida(g);
	poderes_olvida(g);
	return rc;
}
