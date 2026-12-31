/* SPDX-License-Identifier: GPL-3.0-only */
/* Comprobaciones de la religion en la interfaz: casillas, teclas, clics, avisos y dibujo. Las
 * reglas las prueba ee-religion. */
#include "ee-play-efectos.h"
#include "ee-play-niebla.h"
#include "ee-play-religion.h"
#include "ee/ee.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { GARROTE = 20 };

/* Falla diciendo donde. */
#define PIDE(condicion) do { \
	if (!(condicion)) { \
		printf("  religion, linea %d: %s\n", __LINE__, #condicion); \
		return -1; \
	} \
} while (0)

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

/* Partida nueva solo con las capitales, en las esquinas, y el rival parado. */
static void empieza(play_game *g, int agua)
{
	ee_sk_match *m = &g->skirmish;
	size_t i;

	ee_sk_free(m);
	ee_sk_init(m, &g->economy, (float)g->terrain.width, (float)g->terrain.height, g->rate_scale);
	ee_sk_set_ground(m, agua ? todo_agua : todo_tierra, NULL);
	(void)ee_sk_set_religion(m, &g->religion);
	ee_sk_set_techtree(m, &g->techtree);
	m->epoch[0] = m->epoch[1] = 5;
	ee_sk_start_team(m, 0);
	ee_sk_start_team(m, 1);
	ee_sk_reset(m);
	m->ia_parada = 1;
	for (i = 0; i < m->n_entities; i++)
		if (!m->entities[i].building)
			m->entities[i].alive = 0;
	g->modo_marcha = g->modo_poblar = g->aviso_error = 0;
	g->modo_construccion = 0;
	g->aviso[0] = '\0';
	efectos_olvida();
	religion_olvida(g);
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

/* Las seis casillas, sus teclas y el terremoto: sin poder, con un templo y donde se puede. */
static int prueba_profeta(play_game *g, float mx, float my)
{
	ee_sk_match *m = &g->skirmish;
	const ee_calamidades *c;
	int casillas[EE_PLAY_ORDENES], profeta, k;
	char motivo[160], titulo[80], lineas[2][160];

	empieza(g, 0);
	profeta = ee_sk_spawn(m, EE_PROFETA_ID, 0, mx - 4.0f, my);
	PIDE(profeta >= 0);
	elige(m, -1);
	PIDE(hud_lista_ordenes(g, casillas) == 0);
	elige(m, profeta);
	PIDE(hud_lista_ordenes(g, casillas) == EE_CAL_DE_PROFETA);
	for (k = 0; k < EE_CAL_DE_PROFETA; k++) {
		PIDE(tecla_de_orden(casillas[k]) && religion_boton(g, casillas[k]) <
			g->economy.n_objects + RELIGION_BOTONES);
		PIDE(orden_de_tecla(g, hud_tecla_en_minuscula(tecla_de_orden(casillas[k]))) ==
			casillas[k]);
		PIDE(miniatura_de(g, religion_boton(g, casillas[k])) != NULL);
		ayuda_orden(g, casillas[k], titulo, sizeof titulo, lineas);
		PIDE(titulo[0] && lineas[0][0] && lineas[1][0]);
		m->entities[profeta].poder = 0.0f;
		PIDE(estado_casilla(g, casillas[k], motivo, sizeof motivo) == EE_PLAY_ORDEN_ESPERA &&
			motivo[0]);
	}
	/* sin poder, la tecla no hace nada y lo dice */
	(void)pulsa_tecla(g, 'z');
	PIDE(!g->modo_marcha && g->aviso_error);
	m->entities[profeta].poder = 100.0f;
	(void)pulsa_tecla(g, 'z');
	PIDE(g->modo_marcha == EE_PLAY_MODO_CALAMIDAD + EE_CAL_TERREMOTO);
	PIDE(orden_elegida(g, casillas[0]) && !orden_elegida(g, casillas[1]));
	/* el derecho y Esc lo dejan */
	pincha(g, EE_PLAY_BOTON_DERECHO, mx, my);
	PIDE(!g->modo_marcha && m->entities[profeta].state == EE_SK_IDLE);
	(void)pulsa_tecla(g, 'z');
	(void)pulsa_tecla(g, EE_PLAY_TECLA_ESC);
	PIDE(!g->modo_marcha);
	/* un huracan en tierra, no */
	(void)pulsa_tecla(g, 'x');
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, mx, my);
	PIDE(g->aviso_error && !g->modo_marcha && m->entities[profeta].state == EE_SK_IDLE);
	/* la peste pide a alguien */
	(void)pulsa_tecla(g, 'c');
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, mx + 3.0f, my + 3.0f);
	PIDE(g->aviso_error && m->entities[profeta].state == EE_SK_IDLE);
	/* y el terremoto si va */
	(void)pulsa_tecla(g, 'z');
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, mx, my);
	PIDE(!g->aviso_error && m->entities[profeta].state == EE_SK_CALAMITY);
	PIDE(texto_religioso(m, &m->entities[profeta], motivo, sizeof motivo));
	pasa(g, 1.0f);
	PIDE(accion_entidad(g, &m->entities[profeta]) == EE_ANIM_MINA);
	pasa(g, 4.0f);
	c = ee_sk_calamities(m);
	PIDE(c && c->n_activas == 1 && c->activa[0].tipo == EE_CAL_TERREMOTO);
	PIDE(fabsf(c->activa[0].x - mx) < 1.0f && fabsf(c->activa[0].y - my) < 1.0f);
	PIDE(g->aviso[0] && !g->aviso_error); /* ha empezado la suya */
	/* con un templo cerca, ahi no */
	PIDE(ee_sk_spawn(m, EE_TEMPLO_ID, 1, mx + 4.0f, my + 4.0f) >= 0);
	m->entities[profeta].poder = 100.0f;
	(void)pulsa_tecla(g, 'z');
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, mx, my);
	PIDE(g->aviso_error && m->entities[profeta].state == EE_SK_IDLE);
	return 0;
}

/* Clic en el huracan propio y luego adonde ha de ir. */
static int prueba_huracan(play_game *g, float mx, float my)
{
	ee_sk_match *m = &g->skirmish;
	const ee_calamidades *c;
	int profeta;
	float x;

	empieza(g, 1);
	profeta = ee_sk_spawn(m, EE_PROFETA_ID, 0, mx - 4.0f, my);
	m->entities[profeta].poder = 100.0f;
	elige(m, profeta);
	(void)pulsa_tecla(g, 'x');
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, mx, my);
	pasa(g, 5.0f);
	c = ee_sk_calamities(m);
	PIDE(c->n_activas == 1 && c->activa[0].tipo == EE_CAL_HURACAN);
	x = c->activa[0].x;
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, mx, my);
	PIDE(g->modo_marcha == EE_PLAY_MODO_HURACAN);
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, mx + 5.0f, my);
	PIDE(!g->modo_marcha && !g->aviso_error && c->activa[0].meta_x > x + 3.0f);
	pasa(g, 5.0f);
	PIDE(c->activa[0].x > x);
	return 0;
}

/* Clic derecho con un sacerdote: convierte, avisa y no deja un muerto. */
static int prueba_sacerdote(play_game *g, float mx, float my)
{
	ee_sk_match *m = &g->skirmish;
	efectos_cuenta antes, despues;
	int sacerdote, victima, otro, casa;
	char texto[160];

	empieza(g, 0);
	sacerdote = ee_sk_spawn(m, EE_SACERDOTE_ID, 0, mx - 2.0f, my);
	casa = ee_sk_spawn(m, EE_SK_HOUSE_ID, 1, mx + 6.0f, my + 3.0f);
	PIDE(sacerdote >= 0 && casa >= 0);
	elige(m, sacerdote);
	PIDE(religion_linea_poder(m, &m->entities[sacerdote], texto, sizeof texto));
	pasa(g, 0.1f);
	/* a un edificio, sin los misioneros, no; y dice por que */
	religion_avisa_conversion(g, &sacerdote, 1, casa);
	PIDE(g->aviso_error);
	g->aviso_error = 0;
	victima = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 1, mx, my);
	efectos_avanza(g);
	efectos_cuentas(g, &antes);
	m->entities[sacerdote].poder = 100.0f;
	pincha(g, EE_PLAY_BOTON_DERECHO, mx, my);
	PIDE(m->entities[sacerdote].state == EE_SK_CONVERT && m->entities[sacerdote].target == victima);
	pasa(g, 8.0f);
	PIDE(m->entities[victima].alive && m->entities[victima].team == 0);
	PIDE(g->aviso[0] && !g->aviso_error);
	efectos_cuentas(g, &despues);
	PIDE(despues.caidos == antes.caidos);
	/* y ahora al reves: me quitan a uno */
	otro = ee_sk_spawn(m, EE_SACERDOTE_ID, 1, mx + 1.5f, my + 1.0f);
	m->entities[otro].poder = 100.0f;
	m->entities[sacerdote].alive = 0;
	PIDE(ee_sk_order_convert(m, 1, &otro, 1, victima) == 1);
	pasa(g, 6.0f);
	PIDE(m->entities[victima].team == 1 && g->aviso_error);
	return 0;
}

/* Cada calamidad cambia lo que se ve, y no depende de cuantas veces se dibuje. */
static int prueba_dibujo(play_game *g, float mx, float my, ee_framebuffer *a, ee_framebuffer *b)
{
	ee_sk_match *m = &g->skirmish;
	size_t bytes = (size_t)a->width * (size_t)a->height * 4;
	int tipo, profeta, victima;

	for (tipo = 0; tipo < EE_CAL_DE_PROFETA; tipo++) {
		empieza(g, tipo == EE_CAL_HURACAN);
		profeta = ee_sk_spawn(m, EE_PROFETA_ID, 0, mx - 3.5f, my + 1.0f);
		victima = tipo == EE_CAL_FUEGO ? ee_sk_spawn(m, EE_SK_HOUSE_ID, 1, mx, my) :
			tipo == EE_CAL_PESTE || tipo == EE_CAL_MALARIA ?
			ee_sk_spawn(m, GARROTE, 1, mx, my) : -1;
		m->entities[profeta].poder = 100.0f;
		PIDE(ee_sk_order_calamity(m, 0, &profeta, 1, tipo, victima, mx, my) == EE_LANZA_OK);
		pasa(g, 6.0f);
		PIDE(ee_sk_calamities(m)->n_activas == (victima < 0));
		PIDE(victima < 0 || (m->entities[victima].alive && ee_sk_ills(m, victima) == 1u << tipo));
		render_escaramuza(g, a);
		render_escaramuza(g, b);
		PIDE(!memcmp(a->color, b->color, bytes));
		/* la misma escena sin ella */
		efectos_olvida();
		religion_olvida(g);
		(void)ee_sk_set_religion(m, &g->religion);
		m->entities[profeta].state = EE_SK_IDLE;
		render_escaramuza(g, b);
		PIDE(memcmp(a->color, b->color, bytes));
	}
	/* apuntando se ve donde caeria, y el templo elegido ensena su zona */
	empieza(g, 0);
	profeta = ee_sk_spawn(m, EE_PROFETA_ID, 0, mx - 3.5f, my + 1.0f);
	victima = ee_sk_spawn(m, EE_TEMPLO_ID, 0, mx, my);
	render_escaramuza(g, a);
	g->modo_marcha = EE_PLAY_MODO_CALAMIDAD;
	render_escaramuza(g, b);
	PIDE(memcmp(a->color, b->color, bytes));
	g->modo_marcha = 0;
	return 0;
}

/* Las habilidades de los robots: casillas de cada uno, clics, lo que se ve y la Furia. */
static int prueba_robots(play_game *g, float mx, float my, ee_framebuffer *a, ee_framebuffer *b)
{
	static const struct {
		uint32_t quien;
		int n, primera;
	} suyas[4] = {
		{ EE_SK_APOLO_ID, 2, EE_CAL_ESCUDO }, { EE_SK_HADES_ID, 3, EE_CAL_SALTO },
		{ EE_SK_TEMPESTAD_ID, 2, EE_CAL_RESONADOR }, { EE_SK_FURIA_ID, 1, RELIGION_ESTALLA }
	};
	ee_sk_match *m = &g->skirmish;
	size_t bytes = (size_t)a->width * (size_t)a->height * 4;
	int casillas[EE_PLAY_ORDENES], quien[4], i, j, k, n, otro;
	char motivo[160], titulo[80], lineas[2][160];

	empieza(g, 0);
	m->epoch[0] = m->epoch[1] = 13;
	for (i = 0; i < 4; i++) {
		quien[i] = ee_sk_spawn(m, suyas[i].quien, 0, mx - 4.0f + 1.5f * (float)i, my - 3.0f);
		PIDE(quien[i] >= 0);
		m->entities[quien[i]].poder = 0.0f;
		elige(m, quien[i]);
		n = hud_lista_ordenes(g, casillas);
		PIDE(n == suyas[i].n && casillas[0] == EE_PLAY_CASILLA_CALAMIDAD - suyas[i].primera);
		for (k = 0; k < n; k++) {
			PIDE(orden_de_tecla(g, hud_tecla_en_minuscula(tecla_de_orden(casillas[k]))) == casillas[k]);
			PIDE(miniatura_de(g, religion_boton(g, casillas[k])) != NULL);
			ayuda_orden(g, casillas[k], titulo, sizeof titulo, lineas);
			PIDE(titulo[0] && lineas[0][0] && lineas[1][0]);
			PIDE(estado_casilla(g, casillas[k], motivo, sizeof motivo) == (i == 3 ?
				EE_PLAY_ORDEN_LISTA : EE_PLAY_ORDEN_ESPERA));
		}
	}
	/* con todos elegidos salen todas, cada una con su tecla */
	for (i = 0; i < 4; i++)
		m->entities[quien[i]].selected = 1;
	n = hud_lista_ordenes(g, casillas);
	PIDE(n == 8);
	for (i = 0; i < n; i++)
		for (j = 0; j < i; j++)
			PIDE(tecla_de_orden(casillas[i]) != tecla_de_orden(casillas[j]));
	{
		hud_geo geo;
		hud_zona z;

		hud_geometria(g, g->width, g->height, &geo);
		for (i = 0; i < n; i++)
			PIDE(hud_zona_casilla(&geo, casillas[i], &z) && hud_casilla_orden(g, z.x + 3, z.y + 3,
				g->width, g->height) == casillas[i]);
	}
	/* un escudo al Hades y un pulso a los otros */
	elige(m, quien[0]);
	m->entities[quien[0]].poder = 50.0f;
	(void)pulsa_tecla(g, 'z');
	PIDE(g->modo_marcha == EE_PLAY_MODO_CALAMIDAD + EE_CAL_ESCUDO);
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, m->entities[quien[1]].x, m->entities[quien[1]].y);
	PIDE(!g->modo_marcha && !g->aviso_error);
	pasa(g, 0.3f);
	PIDE(m->entities[quien[1]].escudo > 40.0f);
	PIDE(religion_linea_robots(&m->entities[quien[1]], motivo, sizeof motivo));
	otro = ee_sk_spawn(m, EE_SK_HADES_ID, 1, mx, my + 1.0f);
	m->entities[quien[0]].poder = 100.0f;
	(void)pulsa_tecla(g, 'x');
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, mx, my + 1.0f);
	pasa(g, 0.3f);
	PIDE(m->entities[otro].pulso > 80.0f);
	render_escaramuza(g, a);
	render_escaramuza(g, b);
	PIDE(!memcmp(a->color, b->color, bytes));
	/* el salto: deja de verse y no se le puede elegir */
	elige(m, quien[1]);
	m->entities[quien[1]].poder = 100.0f;
	(void)pulsa_tecla(g, 'c');
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, m->entities[otro].x, m->entities[otro].y);
	pasa(g, 0.3f);
	PIDE(ee_sk_aboard(&m->entities[otro]) && ee_sk_hidden(m, &m->entities[otro]));
	/* el teletransporte */
	(void)pulsa_tecla(g, 'v');
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, mx + 3.0f, my + 2.0f);
	PIDE(!g->aviso_error);
	pasa(g, 0.3f);
	PIDE(fabsf(m->entities[quien[1]].x - mx - 3.0f) < 1.0f && fabsf(m->entities[quien[1]].y - my - 2.0f) <
		1.0f);
	/* la tormenta: se ve y se mueve */
	render_escaramuza(g, b);
	elige(m, quien[2]);
	m->entities[quien[2]].poder = 100.0f;
	(void)pulsa_tecla(g, 'n');
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, mx, my);
	pasa(g, 3.0f);
	PIDE(ee_sk_calamities(m)->n_activas == 1);
	render_escaramuza(g, a);
	PIDE(memcmp(a->color, b->color, bytes));
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, mx, my);
	PIDE(g->modo_marcha == EE_PLAY_MODO_HURACAN);
	pincha(g, EE_PLAY_BOTON_IZQUIERDO, mx + 3.0f, my);
	PIDE(!g->aviso_error && ee_sk_calamities(m)->activa[0].meta_x > mx + 2.0f);
	/* y la Furia */
	elige(m, quien[3]);
	(void)pulsa_tecla(g, 'k');
	PIDE(!m->entities[quien[3]].alive && m->n_estallidos == 1 && !g->modo_marcha);
	return 0;
}

int comprueba_religion(play_game *g)
{
	ee_sk_match *guardada;
	ee_framebuffer a, b;
	float x = g->center_x, y = g->center_y, distancia = g->distance;
	/* en el centro del terreno cargado, que es donde se puede pinchar */
	float mx = 0.5f * (float)g->terrain.width, my = 0.5f * (float)g->terrain.height;
	size_t recursos = g->n_resources;
	int rc = -1;

	if (!g->has_religion) {
		printf("  religion: no estan sus datos\n");
		return -1;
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
		prueba_profeta(g, mx, my) == 0 && prueba_huracan(g, mx, my) == 0 &&
		prueba_sacerdote(g, mx, my) == 0 && prueba_dibujo(g, mx, my, &a, &b) == 0 &&
		prueba_robots(g, mx, my, &a, &b) == 0)
		rc = 0;
	ee_fb_free(&a);
	ee_fb_free(&b);
	ee_sk_free(&g->skirmish);
	g->skirmish = *guardada;
	free(guardada);
	efectos_olvida();
	religion_olvida(g);
	g->center_x = x;
	g->center_y = y;
	g->distance = distancia;
	g->n_resources = recursos;
	g->modo_marcha = 0;
	g->aviso_ms = g->aviso_error = g->resto_ms = 0;
	return rc;
}
