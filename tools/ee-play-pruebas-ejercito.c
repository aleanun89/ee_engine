/* SPDX-License-Identifier: GPL-3.0-only */
/* Comprobaciones de la vista del ejercito, con el raton y el teclado. */
#include "ee-play-ejercito.h"

#include "ee-play-hud.h"

#include "ee/ee.h"
#include "ee/skirmish.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* Falla diciendo donde. */
enum { LANZA = 20 };

#define PIDE(condicion) do { \
	if (!(condicion)) { \
		printf("  ejercito, linea %d: %s\n", __LINE__, #condicion); \
		return -1; \
	} \
} while (0)

/* Pulsa una pieza en su centro. 1 si se veia y el clic era suyo. */
static int pulsa(play_game *g, int pieza, int cual, int boton, int aditivo)
{
	int w = g->width, h = g->height, otro, x, y;
	hud_zona z;

	if (!ejercito_zona(g, pieza, cual, w, h, &z))
		return 0;
	x = z.x + z.w / 2;
	y = z.y + z.h / 2;
	if (ejercito_pieza(g, x, y, w, h, &otro) != pieza || otro != cual ||
		!hud_bloquea_raton(g, x, y, w, h))
		return 0;
	g->reloj_ms += 2 * EE_PLAY_DOBLE_CLIC_MS;
	raton_pulsa(g, boton, x, y, w, h, aditivo);
	raton_suelta(g, boton, x, y, w, h);
	return 1;
}

static int elegidos(const ee_sk_match *m, uint32_t tipo)
{
	size_t i;
	int n = 0;

	for (i = 0; i < m->n_entities; i++)
		n += m->entities[i].alive && m->entities[i].selected &&
			(!tipo || m->entities[i].type_id == tipo);
	return n;
}

static void suelta_todo(ee_sk_match *m)
{
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		m->entities[i].selected = 0;
}

/* Empieza con las unidades de la partida; las que pone, las quita al acabar. */
static int prueba(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	const ee_sk_entity *capital = &m->entities[m->capital[mi_equipo]];
	int soldado[4], rival, k, ciudadanos, w = g->width, h = g->height;
	hud_zona z, dentro;
	size_t i;

	suelta_todo(m);
	for (i = 0; i < m->n_entities; i++)
		m->entities[i].grupos = 0;
	for (k = 0; k < 4; k++) {
		soldado[k] = ee_sk_spawn(m, LANZA, mi_equipo, capital->x + 4.0f + (float)k, capital->y + 4.0f);
		PIDE(soldado[k] >= 0);
	}
	rival = ee_sk_spawn(m, LANZA, 1 - mi_equipo, capital->x + 9.0f, capital->y + 9.0f);
	PIDE(rival >= 0);
	for (k = 0; k < 2; k++)
		PIDE(ee_sk_spawn(m, EE_SK_CITIZEN_ID, mi_equipo, capital->x - 4.0f - (float)k, capital->y) >= 0);
	/* cerrada solo se ve su boton; F4 y Esc */
	PIDE(ejercito_zona(g, EJ_ABRE, 0, w, h, &z) && !ejercito_zona(g, EJ_FONDO, 0, w, h, &z));
	(void)pulsa_tecla(g, EE_PLAY_TECLA_F4);
	PIDE(g->modo_ejercito);
	PIDE(pulsa_tecla(g, EE_PLAY_TECLA_ESC) == 0 && !g->modo_ejercito);
	PIDE(pulsa(g, EJ_ABRE, 0, EE_PLAY_BOTON_IZQUIERDO, 0) && g->modo_ejercito);
	/* todas las piezas caben en el panel, y el en la ventana */
	PIDE(ejercito_zona(g, EJ_FONDO, 0, w, h, &z));
	PIDE(z.x >= 0 && z.y >= 0 && z.x + z.w <= w && z.y + z.h <= h);
	for (k = 0; k < EJ_ACCIONES; k++) {
		PIDE(ejercito_zona(g, EJ_ACCION, k, w, h, &dentro));
		PIDE(dentro.x >= z.x && dentro.x + dentro.w <= z.x + z.w && dentro.y + dentro.h <= z.y + z.h);
	}
	/* repartir: los soldados a un grupo y los ciudadanos a ninguno */
	PIDE(pulsa(g, EJ_ACCION, EJ_REPARTIR, EE_PLAY_BOTON_IZQUIERDO, 0) && !g->aviso_error);
	for (k = 0; k < 4; k++)
		PIDE(m->entities[soldado[k]].grupos == 1u << 1);
	PIDE(!m->entities[rival].grupos);
	for (i = 0, ciudadanos = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].team == mi_equipo &&
			m->entities[i].type_id == EE_SK_CITIZEN_ID) {
			ciudadanos++;
			PIDE(!m->entities[i].grupos);
		}
	/* otra vez no hay a quien; el que llega nuevo va con los suyos, no a otro grupo */
	PIDE(ejercito_reparte(g) == 0 && g->aviso_error);
	m->entities[soldado[3]].grupos = 0;
	PIDE(ejercito_reparte(g) == 1 && m->entities[soldado[3]].grupos == 1u << 1);
	/* la ficha del grupo lo selecciona, sin mover la camara; con doble clic, la lleva */
	PIDE(ejercito_zona(g, EJ_FICHA, 1, w, h, &z) && !ejercito_zona(g, EJ_FICHA, 2, w, h, &dentro));
	g->center_x = g->center_y = 1.0f;
	PIDE(pulsa(g, EJ_FICHA, 1, EE_PLAY_BOTON_IZQUIERDO, 0));
	PIDE(elegidos(m, 0) == 4 && elegidos(m, LANZA) == 4 && g->center_x == 1.0f);
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, z.x + 2, z.y + 2, w, h, 0);
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, z.x + 2, z.y + 2, w, h);
	PIDE(hypotf(g->center_x - capital->x, g->center_y - capital->y) < 12.0f);
	/* pestana de trabajo: solo ciudadanos; con mayusculas se suman */
	if (ciudadanos) {
		PIDE(pulsa(g, EJ_PESTANA, EJ_TRABAJO, EE_PLAY_BOTON_IZQUIERDO, 0));
		PIDE(pulsa(g, EJ_TARJETA, 0, EE_PLAY_BOTON_IZQUIERDO, EE_PLAY_RATON_MAYUS));
		PIDE(elegidos(m, LANZA) == 4 && elegidos(m, EE_SK_CITIZEN_ID) == ciudadanos);
		PIDE(pulsa(g, EJ_TARJETA, 0, EE_PLAY_BOTON_IZQUIERDO, 0) && elegidos(m, 0) == ciudadanos);
	}
	/* en tierra no hay ciudadanos; heridos y parados */
	PIDE(pulsa(g, EJ_PESTANA, EJ_TIERRA, EE_PLAY_BOTON_IZQUIERDO, 0));
	k = elegidos(m, 0);
	PIDE(pulsa(g, EJ_ACCION, EJ_HERIDOS, EE_PLAY_BOTON_IZQUIERDO, 0));
	PIDE(g->aviso_error && elegidos(m, 0) == k); /* no hay: se queda lo elegido */
	m->entities[soldado[1]].hp = 0.3f * m->entities[soldado[1]].max_hp;
	PIDE(pulsa(g, EJ_ACCION, EJ_HERIDOS, EE_PLAY_BOTON_IZQUIERDO, 0));
	PIDE(elegidos(m, 0) == 1 && m->entities[soldado[1]].selected);
	m->entities[soldado[0]].state = EE_SK_MOVE;
	PIDE(pulsa(g, EJ_ACCION, EJ_PARADOS, EE_PLAY_BOTON_IZQUIERDO, 0));
	PIDE(elegidos(m, LANZA) == 3 && !m->entities[soldado[0]].selected);
	m->entities[soldado[0]].state = EE_SK_IDLE;
	/* el + suma lo elegido a un grupo sin sacarlo de los demas */
	PIDE(pulsa(g, EJ_MAS, EJ_GRUPO + 4, EE_PLAY_BOTON_IZQUIERDO, 0));
	PIDE(m->entities[soldado[1]].grupos == (1u << 1 | 1u << 5) && m->entities[soldado[0]].grupos == 1u << 1);
	/* disolver pide elegir antes el grupo, y solo toca ese */
	PIDE(pulsa(g, EJ_FILA, EJ_TODO, EE_PLAY_BOTON_IZQUIERDO, 0));
	PIDE(pulsa(g, EJ_ACCION, EJ_DISOLVER, EE_PLAY_BOTON_IZQUIERDO, 0) && g->aviso_error);
	PIDE(pulsa(g, EJ_FILA, EJ_GRUPO, EE_PLAY_BOTON_IZQUIERDO, 0) && g->ejercito_vista == EJ_GRUPO);
	PIDE(pulsa(g, EJ_ACCION, EJ_DISOLVER, EE_PLAY_BOTON_IZQUIERDO, 0) && !g->aviso_error);
	PIDE(m->entities[soldado[1]].grupos == 1u << 5 && !m->entities[soldado[0]].grupos);
	/* nadie elige lo del rival, y el panel de investigacion y este no se abren a la vez */
	PIDE(!m->entities[rival].selected);
	if (m->techtree) {
		(void)pulsa_tecla(g, 'i');
		PIDE(g->modo_investigacion && !g->modo_ejercito);
		PIDE(!ejercito_zona(g, EJ_ABRE, 0, w, h, &z));
		(void)pulsa_tecla(g, EE_PLAY_TECLA_F4);
		PIDE(!g->modo_investigacion && g->modo_ejercito);
	}
	PIDE(pulsa(g, EJ_FONDO, 0, EE_PLAY_BOTON_DERECHO, 0) || g->modo_ejercito);
	return 0;
}

int comprueba_ejercito(play_game *g)
{
	int r = prueba(g);

	ejercito_cierra(g);
	g->modo_investigacion = 0;
	return r;
}
