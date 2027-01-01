/* SPDX-License-Identifier: GPL-3.0-only */
/* Pruebas del menu de campanas (--check --menu CARPETA --partidas CARPETA_VACIA): todas las misiones
 * se presentan y caben en pantalla, lo superado se apunta, y una mision se empieza, se guarda, se
 * carga, se gana, se pierde y se pasa a la siguiente. Lo que hace el guion lo prueba ee-guion. */
#include "ee-play-misiones.h"
#include "ee-play-campana.h"
#include "ee-play-partidas.h"
#include "ee-play-sonido.h"

#include "ee/ee.h"
#include "ee/guardado.h"

#include <stdio.h>
#include <string.h>

#define ANCHO 800
#define ALTO 600

#define PIDE(cond) do { \
	if (!(cond)) { \
		ee_warn("campanas: no se cumple (linea %d): %s", __LINE__, #cond); \
		return -1; \
	} \
} while (0)

static int cabe(const play_menu *mn)
{
	static const int tamano[4][2] = { { 640, 480 }, { 800, 600 }, { 1280, 720 }, { 3840, 2160 } };
	int k, i, j;

	for (k = 0; k < 4; k++) {
		int w = tamano[k][0], h = tamano[k][1];
		menu_geo geo;

		menu_compone(mn, w, h, &geo);
		for (i = 0; i < geo.n; i++) {
			const hud_zona *z = &geo.control[i].zona;

			if (z->x < 0 || z->y < 0 || z->x + z->w > w || z->y + z->h > h)
				return 0;
			for (j = 0; j < i; j++) {
				const hud_zona *o = &geo.control[j].zona;

				if (z->x < o->x + o->w && o->x < z->x + z->w && z->y < o->y + o->h && o->y < z->y + z->h)
					return 0;
			}
			if (geo.relato.w && z->y < geo.relato.y + geo.relato.h)
				return 0;
		}
		if (!geo.n || menu_textos_caben(mn, w, h) != 0)
			return 0;
	}
	return 1;
}

static void pulsa(play_menu *mn, int id)
{
	mn->foco = id;
	menu_tecla(mn, EE_PLAY_TECLA_INTRO, ANCHO, ALTO);
}

static int carga(play_menu *mn)
{
	int k;

	for (k = 0; k < 2 && mn->pantalla == MENU_CARGANDO; k++)
		menu_avanza(mn, 0.1f);
	return mn->pantalla == MENU_JUEGO && mn->hay_partida && mn->g->campana && mn->g->skirmish.guion;
}

/* Las teclas de la mision no llegan al menu, ni al reves. */
static int prueba_teclas(play_menu *mn)
{
	play_game *g = mn->g;
	unsigned long antes;

	PIDE(!campana_parada(g) && !menu_escribe(mn));
	menu_tecla(mn, EE_PLAY_TECLA_F1, ANCHO, ALTO);
	PIDE(campana_parada(g) && mn->pantalla == MENU_JUEGO);
	antes = g->skirmish.ticks;
	menu_avanza(mn, 0.1f);
	PIDE(g->skirmish.ticks == antes); /* se espera a que se lean */
	menu_tecla(mn, EE_PLAY_TECLA_ESC, ANCHO, ALTO);
	PIDE(!campana_parada(g) && mn->pantalla == MENU_JUEGO);
	menu_avanza(mn, 0.1f);
	PIDE(g->skirmish.ticks > antes);
	/* la charla: la p y la r se escriben, no paran ni reinician */
	menu_tecla(mn, EE_PLAY_TECLA_INTRO, ANCHO, ALTO);
	PIDE(menu_escribe(mn));
	menu_tecla(mn, 'p', ANCHO, ALTO);
	menu_tecla(mn, 'r', ANCHO, ALTO);
	PIDE(menu_escribe(mn) && mn->pantalla == MENU_JUEGO);
	menu_tecla(mn, EE_PLAY_TECLA_ESC, ANCHO, ALTO);
	PIDE(!menu_escribe(mn));
	{ /* un truco vale tambien aqui */
		const char *s = "Atm";
		float oro = g->skirmish.stock[mi_equipo][EE_RESOURCE_GOLD];

		menu_tecla(mn, EE_PLAY_TECLA_INTRO, ANCHO, ALTO);
		for (; *s; s++)
			menu_tecla(mn, *s, ANCHO, ALTO);
		menu_tecla(mn, EE_PLAY_TECLA_INTRO, ANCHO, ALTO);
		PIDE(!menu_escribe(mn) && g->skirmish.stock[mi_equipo][EE_RESOURCE_GOLD] == oro + 1000.0f);
	}
	/* la diplomacia la lleva el guion */
	menu_tecla(mn, EE_PLAY_TECLA_F6, ANCHO, ALTO);
	PIDE(mn->pantalla == MENU_JUEGO);
	menu_tecla(mn, 'p', ANCHO, ALTO);
	PIDE(mn->pantalla == MENU_PAUSA && cabe(mn));
	pulsa(mn, MENU_ID_OBJETIVOS);
	PIDE(mn->pantalla == MENU_JUEGO && campana_parada(g));
	menu_tecla(mn, EE_PLAY_TECLA_ESC, ANCHO, ALTO);
	return 0;
}

/* Elegir algo de otro llega al guion, y deja de llegar al elegir algo propio. */
static int prueba_eleccion(play_menu *mn)
{
	play_game *g = mn->g;
	ee_sk_match *m = &g->skirmish;
	size_t i, propio;
	int otro;

	for (propio = 0; propio < m->n_entities && (m->entities[propio].team != mi_equipo ||
		!m->entities[propio].alive || ee_sk_hidden(m, &m->entities[propio])); propio++)
		;
	PIDE(propio < m->n_entities);
	otro = ee_sk_spawn(m, EE_SK_CITIZEN_ID, ee_sk_mundo(m), m->entities[propio].x + 1.0f,
		m->entities[propio].y);
	PIDE(otro >= 0);
	for (i = 0; i < m->n_entities; i++)
		m->entities[i].selected = 0;
	menu_avanza(mn, 0.1f);
	PIDE(m->guion->n_elegidas == 0);
	g->ajeno_en = otro;
	g->ajeno_tipo = EE_SK_CITIZEN_ID;
	for (i = 0; i < 10; i++) /* lo que tarda en verse */
		menu_avanza(mn, 0.1f), g->ajeno_en = otro;
	menu_avanza(mn, 0.1f);
	PIDE(m->guion->n_elegidas == 1 && m->guion->elegidas[0] == otro);
	m->entities[propio].selected = 1;
	menu_avanza(mn, 0.1f);
	PIDE(m->guion->n_elegidas == 1 && m->guion->elegidas[0] == (int)propio);
	return 0;
}

int comprueba_misiones(play_menu *mn)
{
	int n, i, k, total = 0, con_voz = 0, segundos;
	uint64_t una, otra;

	menu_quita_partida(mn);
	(void)menu_salta_a(mn, "inicio", 0);
	n = misiones_abre(mn);
	PIDE(n > 0);
	PIDE(sonido_prueba_narracion() == 0);
	for (i = 0; i < n; i++) {
		PIDE(misiones_superadas(mn, i) == 0); /* la carpeta de la prueba esta vacia */
		for (k = 0; k < misiones_cuantas(mn, i); k++, total++) {
			mn->pantalla = MENU_CAMPANAS;
			misiones_elige(mn, i, k);
			PIDE(misiones_titulo(mn, i, k)[0] && misiones_presenta(mn, 0) == 0 && cabe(mn));
			con_voz += misiones_hay_voz(mn);
			mn->pantalla = MENU_MISION;
			PIDE(cabe(mn));
		}
	}
	/* de la lista a la partida, con el teclado */
	(void)menu_salta_a(mn, "inicio", 0);
	mn->eleccion.campana = 0;
	pulsa(mn, MENU_ID_CAMPANAS);
	PIDE(mn->pantalla == MENU_CAMPANAS && mn->foco == MENU_ID_MISIONES && mn->eleccion.mision == 0);
	menu_tecla(mn, EE_PLAY_TECLA_DERECHA, ANCHO, ALTO);
	PIDE(mn->eleccion.campana == (n > 1));
	menu_tecla(mn, EE_PLAY_TECLA_IZQUIERDA, ANCHO, ALTO);
	menu_tecla(mn, EE_PLAY_TECLA_ABAJO, ANCHO, ALTO);
	PIDE(mn->eleccion.campana == 0 && mn->eleccion.mision == 1);
	menu_tecla(mn, EE_PLAY_TECLA_ARRIBA, ANCHO, ALTO);
	menu_tecla(mn, EE_PLAY_TECLA_INTRO, ANCHO, ALTO);
	PIDE(mn->pantalla == MENU_MISION && mn->foco == MENU_ID_EMPEZAR && mn->eleccion.mision == 0);
	menu_tecla(mn, EE_PLAY_TECLA_INTRO, ANCHO, ALTO);
	PIDE(carga(mn));
	PIDE(prueba_teclas(mn) == 0);
	PIDE(prueba_eleccion(mn) == 0);
	/* guardar y cargar: sigue siendo la misma mision, y va igual */
	for (segundos = 0; segundos < 100; segundos++)
		menu_avanza(mn, 0.1f);
	menu_tecla(mn, EE_PLAY_TECLA_F5, ANCHO, ALTO);
	una = ee_guardado_huella(&mn->g->skirmish);
	for (segundos = 0; segundos < 200; segundos++)
		menu_avanza(mn, 0.1f);
	otra = ee_guardado_huella(&mn->g->skirmish);
	menu_tecla(mn, EE_PLAY_TECLA_F9, ANCHO, ALTO);
	PIDE(ee_guardado_huella(&mn->g->skirmish) == una && mn->g->campana);
	for (segundos = 0; segundos < 200; segundos++)
		menu_avanza(mn, 0.1f);
	PIDE(ee_guardado_huella(&mn->g->skirmish) == otra);
	/* y desde el inicio, tras elegir otra cosa: vuelve a ser esta mision */
	(void)menu_salta_a(mn, "inicio", 0);
	mn->eleccion.con_guion = 0;
	mn->eleccion.dificultad = 2;
	misiones_elige(mn, n - 1, 0);
	pulsa(mn, MENU_ID_CARGAR);
	pulsa(mn, MENU_ID_CARGA_YA);
	PIDE(carga(mn) && ee_guardado_huella(&mn->g->skirmish) == una && mn->eleccion.campana == 0 &&
		mn->eleccion.mision == 0 && mn->eleccion.dificultad == 1);
	/* perder no apunta nada */
	mn->g->skirmish.result = -1;
	menu_avanza(mn, 0.1f);
	PIDE(mn->pantalla == MENU_FIN && mn->foco == MENU_ID_REINICIAR && cabe(mn) &&
		misiones_superada(mn, 0, 0) < 0);
	pulsa(mn, MENU_ID_REINICIAR);
	PIDE(mn->pantalla == MENU_JUEGO && mn->g->campana && mn->g->skirmish.guion &&
		!mn->g->skirmish.result && mn->g->skirmish.ticks == 0);
	/* ganar, si */
	mn->g->skirmish.result = 1;
	menu_avanza(mn, 0.1f);
	PIDE(mn->pantalla == MENU_FIN && mn->foco == MENU_ID_SIGUIENTE && cabe(mn) &&
		misiones_superada(mn, 0, 0) == 1);
	if (misiones_cuantas(mn, 0) > 1) {
		PIDE(misiones_hay_siguiente(mn));
		pulsa(mn, MENU_ID_SIGUIENTE);
		PIDE(mn->pantalla == MENU_MISION && mn->eleccion.mision == 1 && !mn->hay_partida);
	}
	/* se lee del fichero, y queda la mayor dificultad */
	misiones_elige(mn, 0, 0);
	mn->eleccion.dificultad = 2;
	misiones_apunta(mn);
	mn->eleccion.dificultad = 0;
	misiones_apunta(mn);
	misiones_cierra(mn);
	PIDE(misiones_abre(mn) == n && misiones_superadas(mn, 0) == 1 && misiones_superada(mn, 0, 0) == 2);
	misiones_elige_campana(mn, 0);
	PIDE(mn->eleccion.mision == (misiones_cuantas(mn, 0) > 1)); /* la primera sin superar */
	/* los mismos mapas, en escaramuza, van sin guion */
	(void)menu_salta_a(mn, "inicio", 0);
	pulsa(mn, MENU_ID_ESCARAMUZA);
	PIDE(mn->pantalla == MENU_PARTIDA && !mn->eleccion.con_guion);
	pulsa(mn, MENU_ID_LISTA);
	PIDE(!carga(mn) && mn->pantalla == MENU_JUEGO && !mn->g->campana && !mn->g->skirmish.guion);
	(void)menu_salta_a(mn, "inicio", 0);
	partidas_borra(mn, PARTIDAS_RAPIDA);
	printf("campanas: %d con %d misiones (%d con voz); empezar, guardar, cargar, perder, ganar y seguir: ok\n",
		n, total, con_voz);
	return 0;
}
