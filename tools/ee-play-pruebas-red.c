/* SPDX-License-Identifier: GPL-3.0-only */
/* Un ee-play que juega solo en red, sin ventana: recorre los menus y la partida con el raton y el
 * teclado de mentira, los mismos que usa una persona. Sirve para probar entre procesos. */
#include "ee-play-red.h"

#include "ee-play-menu.h"
#include "ee-play-niebla.h"
#include "ee/ee.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t azar;

static int al_azar(int n)
{
	azar ^= azar << 13;
	azar ^= azar >> 17;
	azar ^= azar << 5;
	return (int)((azar >> 8) % (uint32_t)n);
}

static void clic(play_menu *mn, int boton, int x, int y, int aditivo)
{
	menu_raton_mueve(mn, x, y, mn->ancho, mn->alto);
	menu_raton_pulsa(mn, boton, x, y, mn->ancho, mn->alto, aditivo);
	menu_raton_suelta(mn, boton, x, y, mn->ancho, mn->alto);
}

/* 0 si estaba y se podia pulsar. */
static int pulsa(play_menu *mn, int id)
{
	menu_geo geo;
	const menu_control *c;

	menu_compone(mn, mn->ancho, mn->alto, &geo);
	c = menu_busca_control(&geo, id);
	if (!c || !c->activo)
		return -1;
	clic(mn, EE_PLAY_BOTON_IZQUIERDO, c->zona.x + c->zona.w * 9 / 10, c->zona.y + c->zona.h / 2, 0);
	return 0;
}

static void escribe(play_menu *mn, const char *texto)
{
	for (; *texto; texto++)
		menu_tecla(mn, (unsigned char)*texto, mn->ancho, mn->alto);
}

static void tecla(play_menu *mn, int cual)
{
	menu_tecla(mn, cual, mn->ancho, mn->alto);
}

/* Una entidad cualquiera, propia o no, y la camara encima. */
static int mira_a_alguien(play_menu *mn, int propia, int *x, int *y)
{
	play_game *g = mn->g;
	const ee_sk_match *m = &g->skirmish;
	int k, cual = -1, n = 0;

	for (k = 0; k < (int)m->n_entities; k++)
		if (m->entities[k].alive && !ee_sk_hidden(m, &m->entities[k]) &&
			(m->entities[k].team == mi_equipo) == propia && !al_azar(++n))
			cual = k;
	if (cual < 0)
		return -1;
	desplaza_camara(g, m->entities[cual].x - g->center_x, m->entities[cual].y - g->center_y);
	proyecta_entidad(g, &m->entities[cual], mn->ancho, mn->alto, x, y);
	return cual;
}

/* Lo que podria hacer alguien que no sabe jugar pero lo toca todo. */
static void juega_un_poco(play_menu *mn)
{
	static const char teclas[] = "123456789qewyivxzcbgjtnmksflouhd..aa'";
	int x, y, w = mn->ancho, h = mn->alto, k;

	switch (al_azar(12)) {
	case 0: case 1:
		if (mira_a_alguien(mn, 1, &x, &y) >= 0)
			clic(mn, EE_PLAY_BOTON_IZQUIERDO, x, y, al_azar(4) ? 0 : EE_PLAY_RATON_MAYUS);
		break;
	case 2: case 3:
		if (mira_a_alguien(mn, 1, &x, &y) < 0)
			break;
		menu_raton_mueve(mn, x - w / 5, y - h / 5, w, h);
		menu_raton_pulsa(mn, EE_PLAY_BOTON_IZQUIERDO, x - w / 5, y - h / 5, w, h, 0);
		menu_raton_mueve(mn, x + w / 5, y + h / 5, w, h);
		menu_raton_suelta(mn, EE_PLAY_BOTON_IZQUIERDO, x + w / 5, y + h / 5, w, h);
		break;
	case 4: case 5:
		clic(mn, EE_PLAY_BOTON_DERECHO, w / 8 + al_azar(w * 3 / 4), h / 8 + al_azar(h / 2), 0);
		break;
	case 6:
		if (mira_a_alguien(mn, 0, &x, &y) >= 0)
			clic(mn, EE_PLAY_BOTON_DERECHO, x, y, 0);
		break;
	case 7: case 8:
		tecla(mn, teclas[al_azar((int)sizeof teclas - 1)]);
		if (!al_azar(3)) /* si ha elegido un edificio, ahi va */
			clic(mn, EE_PLAY_BOTON_IZQUIERDO, w / 4 + al_azar(w / 2), h / 5 + al_azar(h / 2), 0);
		break;
	case 9:
		clic(mn, al_azar(5) ? EE_PLAY_BOTON_IZQUIERDO : EE_PLAY_BOTON_DERECHO, al_azar(w),
			h * 2 / 3 + al_azar(h / 3), 0);
		break;
	case 10:
		if (al_azar(8))
			break;
		tecla(mn, EE_PLAY_TECLA_INTRO);
		escribe(mn, "Hola, \xbfqu\xe9 tal?");
		tecla(mn, EE_PLAY_TECLA_INTRO);
		break;
	default:
		if (al_azar(6))
			break;
		tecla(mn, 'p');
		if (pulsa(mn, MENU_ID_DIPLOMACIA) == 0)
			for (k = 0; k < 6; k++)
				if (mn->pantalla == MENU_DIPLOMACIA)
					(void)pulsa(mn, MENU_ID_DIP_A + al_azar(3 * EE_SK_TEAMS));
		for (k = 0; k < 3 && mn->pantalla != MENU_JUEGO; k++)
			tecla(mn, EE_PLAY_TECLA_ESC);
		break;
	}
}

static void vuelta(play_menu *mn)
{
	if (mn->red.r)
		ee_red_espera(mn->red.r, 5);
	else
		ee_red_espera(NULL, 20);
	menu_avanza(mn, 0.1f);
}

/* De la pantalla de inicio a la sala. */
static int llega_a_la_sala(play_menu *mn, const red_prueba *p)
{
	const ee_red_partida *lista;
	int intento;

	if (pulsa(mn, MENU_ID_MULTI) != 0 || mn->pantalla != MENU_RED)
		return -1;
	if (p->crea)
		return pulsa(mn, MENU_ID_RED_CREA) != 0 || pulsa(mn, MENU_ID_EMPEZAR) != 0 ||
			mn->pantalla != MENU_SALA ? -1 : 0;
	/* el anfitrion puede no haber empezado todavia */
	for (intento = 0; intento < 400; intento++) {
		if (mn->pantalla == MENU_SALA && red_sala(mn))
			return 0;
		if (mn->pantalla == MENU_RED && intento % 10 == 0) {
			if (!strcmp(p->entra, "lista")) {
				if (!red_partidas(mn, &lista)) {
					intento += 5;
					vuelta(mn);
					continue;
				}
				mn->foco = MENU_ID_RED_LISTA;
				tecla(mn, EE_PLAY_TECLA_ABAJO);
				(void)pulsa(mn, MENU_ID_RED_ENTRA);
			} else {
				mn->foco = MENU_ID_RED_DIRECCION;
				while (mn->red.direccion[0])
					tecla(mn, EE_PLAY_TECLA_BORRA);
				escribe(mn, p->entra);
				tecla(mn, EE_PLAY_TECLA_INTRO);
			}
		}
		vuelta(mn);
	}
	return -1;
}

static int captura(play_menu *mn, const char *png)
{
	ee_framebuffer fb;
	int rc;

	if (!png)
		return 0;
	if (ee_fb_init(&fb, mn->ancho, mn->alto) != 0)
		return -1;
	menu_pinta(mn, &fb);
	rc = escribe_png(&fb, png);
	ee_fb_free(&fb);
	return rc;
}

int red_juega(play_menu *mn, const red_prueba *p)
{
	play_game *g = mn->g;
	uint32_t hasta = (uint32_t)(p->minutos * 300.0f + 0.5f); /* turnos de 0,2 s */
	ee_framebuffer fb;
	int dicho = 0, tocado = 0, vueltas = 0, k, rc = 1, tope = 20 * 60 * 200;

	azar = p->azar * 2654435761u + 1u;
	if (llega_a_la_sala(mn, p) != 0) {
		fprintf(stderr, "red: no se llega a la sala: %s\n", mn->red.por_que);
		return 1;
	}
	while (mn->pantalla == MENU_SALA && vueltas++ < tope) {
		const ee_red_sala *s = red_sala(mn);
		int yo = mn->red.r ? ee_red_yo(mn->red.r) : -1;

		if (!s || yo < 0) {
			vuelta(mn);
			continue;
		}
		if (!dicho++) {
			escribe(mn, "\xa1Hola!");
			tecla(mn, EE_PLAY_TECLA_INTRO);
		}
		if (p->crea) {
			/* con la sala llena, una captura antes de empezar */
			if (ee_red_conectados(mn->red.r) + 1 >= p->personas && ee_red_puede_empezar(mn->red.r, NULL)) {
				if (p->captura_sala && captura(mn, p->captura_sala) != 0)
					return 1;
				(void)pulsa(mn, MENU_ID_SALA_EMPIEZA);
			}
		} else if (s->sitio[yo].comprobado > EE_RED_BIEN) {
			char falta[160];

			red_texto_falta(mn, falta, sizeof falta);
			printf("red: no se puede jugar: %s\n", falta);
			return p->captura_sala && captura(mn, p->captura_sala) != 0 ? 1 : 5;
		} else if (tocado < 3) {
			(void)pulsa(mn, tocado++ ? MENU_ID_SALA_CIV + yo : MENU_ID_SALA_COLOR + yo);
		} else if (!s->sitio[yo].listo && s->sitio[yo].comprobado == EE_RED_BIEN) {
			(void)pulsa(mn, MENU_ID_SALA_LISTO);
		}
		vuelta(mn);
	}
	if (mn->pantalla != MENU_CARGANDO && mn->pantalla != MENU_JUEGO) {
		fprintf(stderr, "red: no ha empezado: %s\n", mn->red.por_que);
		return 1;
	}
	memset(&fb, 0, sizeof fb);
	if (ee_fb_init(&fb, mn->ancho, mn->alto) != 0)
		return 1;
	printf("red: a jugar\n");
	fflush(stdout);
	for (vueltas = 0; vueltas < tope; vueltas++) {
		vuelta(mn);
		g->huella_turno = hasta; /* al cargar se empieza de cero */
		if (mn->pantalla == MENU_CARGANDO)
			continue;
		if (mn->pantalla == MENU_CORTADA || !g->red) {
			printf("red: cortada: %s\n", mn->red.por_que);
			rc = 3;
			if (p->sigue && mn->pantalla == MENU_CORTADA && pulsa(mn, MENU_ID_RED_SOLO) == 0) {
				/* sin los demas: que siga y que no pase nada raro */
				for (k = 0; k < 600; k++) {
					menu_avanza(mn, 0.1f);
					if (mn->pantalla == MENU_JUEGO)
						juega_un_poco(mn);
				}
				printf("red: sigue solo, %.1f s, %s\n", (double)g->skirmish.time,
					g->red ? "mal" : "bien");
			}
			break;
		}
		if (g->huella_red) {
			printf("red: turno %lu, huella %016llx, jugador %d de %d, camara %.1f %.1f\n",
				(unsigned long)hasta, (unsigned long long)g->huella_red, mi_equipo + 1,
				g->skirmish.n_jugadores, (double)g->center_x, (double)g->center_y);
			rc = 0;
			break;
		}
		if (mn->pantalla == MENU_FIN)
			(void)pulsa(mn, MENU_ID_CONTINUAR);
		if (mn->pantalla == MENU_JUEGO && !p->quieto)
			juega_un_poco(mn);
		if (vueltas % 100 == 0)
			menu_pinta(mn, &fb);
	}
	ee_fb_free(&fb);
	if (captura(mn, p->captura) != 0)
		rc = 1;
	/* el anfitrion se queda hasta que los demas se vayan; ellos salen por el menu */
	if (!rc && p->crea) {
		int64_t desde = ee_red_ahora();

		while (g->red && ee_red_conectados(g->red) && ee_red_ahora() - desde < 60000)
			vuelta(mn);
	} else if (!rc) {
		for (k = 0; k < 3 && mn->pantalla != MENU_JUEGO; k++)
			tecla(mn, EE_PLAY_TECLA_ESC);
		tecla(mn, 'p');
		if (pulsa(mn, MENU_ID_PRINCIPAL) != 0 || mn->pantalla != MENU_CONFIRMA ||
			pulsa(mn, MENU_ID_ACEPTA) != 0 || mn->red.r || mi_equipo)
			rc = 4;
	}
	printf("red: fin %d\n", rc);
	return rc;
}

/* Lo claro que se ve alrededor de (x, y). */
static unsigned long claridad(play_game *g, ee_framebuffer *fb, float x, float y)
{
	int sx, sy, i, j;
	unsigned long suma = 0;

	g->center_x = x;
	g->center_y = y;
	render_escaramuza(g, fb);
	proyecta_xy(g, x, y, altura_xy(&g->terrain, x, y), fb->width, fb->height, &sx, &sy);
	for (j = sy - 40; j < sy + 40; j++)
		for (i = sx - 40; i < sx + 40; i++)
			if (i >= 0 && j >= 0 && i < fb->width && j < fb->height)
				suma += fb->color[((size_t)j * (size_t)fb->width + (size_t)i) * 4 + 1];
	return suma;
}

int comprueba_otro_jugador(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	const float x = g->center_x, y = g->center_y;
	const int modo = niebla_elegida(), antes = mi_equipo;
	float px, py;
	unsigned long suya, ajena;
	ee_framebuffer fb;
	int uno, sx, sy, bien = 0;

	memset(&fb, 0, sizeof fb);
	if (ee_fb_init(&fb, g->width, g->height) != 0)
		return -1;
	uno = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 1, m->entities[m->capital[1]].x + 4.0f,
		m->entities[m->capital[1]].y - 4.0f);
	niebla_elige(EE_SK_MAPA_POR_EXPLORAR);
	mi_equipo = 1;
	niebla_prepara(g);
	ajena = claridad(g, &fb, m->entities[m->capital[0]].x, m->entities[m->capital[0]].y);
	suya = claridad(g, &fb, m->entities[uno].x, m->entities[uno].y);
	/* elige lo suyo y lo mueve */
	px = m->entities[uno].x;
	py = m->entities[uno].y;
	proyecta_xy(g, px, py, altura_xy(&g->terrain, px, py), g->width, g->height, &sx, &sy);
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, sx, sy, g->width, g->height, 0);
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, sx, sy, g->width, g->height);
	raton_pulsa(g, EE_PLAY_BOTON_DERECHO, sx, sy + 60, g->width, g->height, 0);
	raton_suelta(g, EE_PLAY_BOTON_DERECHO, sx, sy + 60, g->width, g->height);
	if (ajena * 4 > suya) /* fuera del mapa, el fondo tiene algo de color */
		printf("  el jugador 2 no ve su base (%lu), o ve la del 1 (%lu)\n", suya, ajena);
	else if (!m->entities[uno].selected || m->entities[uno].state != EE_SK_MOVE)
		printf("  el jugador 2 no manda a su ciudadano\n");
	else if (!hud_construye(g))
		printf("  el jugador 2 no puede construir con su ciudadano\n");
	else
		bien = 1;
	ee_fb_free(&fb);
	mi_equipo = antes;
	niebla_elige(modo);
	niebla_prepara(g);
	g->center_x = x;
	g->center_y = y;
	return bien ? 0 : -1;
}
