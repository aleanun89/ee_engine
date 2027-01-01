/* SPDX-License-Identifier: GPL-3.0-only */
/* Pantalla tactil de ee-play; ver ee-play-tactil.h y docs/ANDROID.md. */
#define _POSIX_C_SOURCE 200809L
#include "ee-play-tactil.h"

#ifdef EE_HAVE_SDL
#include "ee-play-civs.h"
#include "ee-play-hud.h"
#include "ee-play-partidas.h"

#include "ee/skirmish.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Medidas en centesimas del alto de la pantalla, que en un movil tumbado son unos 0,65 mm. */
#define UMBRAL 2       /* lo que se mueve un dedo sin que cuente como arrastrar */
#define CERCA_ELIGE 3  /* hasta donde se busca lo propio alrededor de un toque */
#define CERCA_MANDA 1  /* y con tropas elegidas, para no estorbar a las ordenes */
#define LARGA_MS 400   /* pulsacion larga */

/* Que esta haciendo el dedo. */
enum {
	NADA = 0,
	TOCA,      /* en el mundo, sin decidir */
	MAPA,      /* mueve la camara */
	RECUADRO,  /* con el boton izquierdo apretado */
	APRIETA,   /* lo mismo, para lo que ya se arrastraba: minimapa, murallas, barras */
	MINIMAPA,  /* en el, sin decidir */
	PANEL,     /* busca un boton de la interfaz; vale el que haya debajo al soltar */
	OBRA,      /* lleva el edificio que se va a construir */
	BOTON,     /* en uno de los de aqui */
	EN_MENU, EN_LISTA,
	DOS,       /* dos dedos: mapa y zoom */
	MUERTO     /* no hace nada hasta que se levanten todos */
};

enum { B_MENU = 0, B_ORDEN, B_RECUADRO, B_PARADO, B_QUITAR, BOTONES };

typedef struct {
	int abajo;
	SDL_FingerID id;
	float x, y; /* en los pixeles con los que se dibuja */
} dedo;

static struct {
	int activo, fondo;
	int estado, boton;
	int en_juego;     /* donde empezo el gesto: en la partida o en un menu */
	dedo d[2];
	float x0, y0;     /* donde empezo */
	Uint32 desde;
	float lista_y;    /* hasta donde se ha desplazado ya la lista */
	int por_recuadro; /* el siguiente arrastre es un recuadro */
	int sin_orden;    /* el toque es siempre un clic izquierdo */
	float guardada;   /* hora de la partida del ultimo guardado al salir */
} t;

/* ------------------------------------------------------------- medidas */

#ifdef __ANDROID__
/* La salida va a un fichero (motor.txt): linea a linea, para que este todo si se cierra de golpe. */
__attribute__((constructor)) static void prepara_registro(void)
{
	setvbuf(stdout, NULL, _IOLBF, 0);
}
#endif

void tactil_abre(void)
{
#ifdef __ANDROID__
	t.activo = 1;
	SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
	SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
	SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
	/* el bucle sigue en segundo plano: una partida en red no se puede parar */
	SDL_SetHint(SDL_HINT_ANDROID_BLOCK_ON_PAUSE, "0");
	SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
	SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
	/* aqui no hay otro OpenGL que probar antes */
	(void)setenv("EE_GPU_ES", "1", 1);
#endif
}

int tactil_hay(void)
{
	return t.activo;
}

int tactil_tamano(int ventana_w, int ventana_h, int *w, int *h)
{
	float ppp = 160.0f, alto;

	if (!t.activo)
		return 0;
	(void)SDL_GetDisplayDPI(0, &ppp, NULL, NULL);
	/* Hasta 600 de alto la interfaz ocupa siempre la misma parte de la pantalla y a partir de
	 * ahi, menos: en un movil se ve lo mas grande posible y en una tableta, algo menor. */
	alto = ppp > 0.0f ? (float)ventana_h * 160.0f / ppp * 0.75f : 0.0f;
	alto = alto < 600.0f ? 600.0f : alto > 1000.0f ? 1000.0f : alto;
	/* por software, lo menos que admite */
	if (!gpu_dibuja())
		alto = EE_HUD_MIN_ALTO;
	if (alto * (float)ventana_w / (float)ventana_h < EE_HUD_MIN_ANCHO)
		alto = (float)EE_HUD_MIN_ANCHO * (float)ventana_h / (float)ventana_w + 1.0f;
	*h = (int)alto;
	*w = (int)((float)*h * (float)ventana_w / (float)ventana_h + 0.5f);
	return 1;
}

/* Centesimas del alto en pixeles. */
static float cien(int h, float v)
{
	return (float)h * v / 100.0f;
}

/* Botones propios, a la derecha y entre los dos paneles de ese lado. */
static int zona_boton(const play_game *g, int k, int w, int h, hud_zona *z)
{
	hud_geo geo;
	int desde, hasta, lado, hueco;

	if (g->modo_investigacion || !hud_geometria(g, w, h, &geo))
		return 0;
	desde = geo.epoca.y + geo.epoca.h + geo.margen;
	hasta = geo.minimapa.y - geo.margen;
	hueco = geo.margen * 3 / 4;
	lado = (hasta - desde - (BOTONES - 1) * hueco) / BOTONES;
	if (lado > (int)cien(h, 12.0f))
		lado = (int)cien(h, 12.0f);
	z->w = lado * 5 / 4;
	z->h = lado;
	z->x = w - geo.margen - z->w;
	z->y = desde + k * (lado + hueco);
	return 1;
}

static int boton_en(const play_game *g, int x, int y, int w, int h)
{
	hud_zona z;
	int k;

	for (k = 0; k < BOTONES; k++)
		if (zona_boton(g, k, w, h, &z) && hud_dentro(&z, x, y))
			return k;
	return -1;
}

/* ------------------------------------------------------------- partida */

/* Unidades propias elegidas, sin contar los edificios. */
static int hay_tropas(const ee_sk_match *m)
{
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].selected && !m->entities[i].building &&
			m->entities[i].team == mi_equipo)
			return 1;
	return 0;
}

/* Lo que recibiria un clic ahi: 1 propio, 2 ajeno, 0 nada. */
static int que_hay(play_game *g, int x, int y, int w, int h)
{
	int cual;

	g->raton_x = x;
	g->raton_y = y;
	g->raton_dentro = 1;
	cual = entidad_bajo_raton(g, w, h);
	return cual < 0 ? 0 : g->skirmish.entities[cual].team == mi_equipo ? 1 : 2;
}

/* Un dedo no acierta como un raton: si no hay nada justo debajo, se mira alrededor. */
static int busca_cerca(play_game *g, int *x, int *y, int w, int h, float radio)
{
	int que = que_hay(g, *x, *y, w, h), vuelta, k;

	for (vuelta = 1; !que && vuelta <= 2; vuelta++)
		for (k = 0; !que && k < 8; k++) {
			int px = *x + (int)(cosf((float)k * 0.785398f) * cien(h, radio) * (float)vuelta * 0.5f);
			int py = *y + (int)(sinf((float)k * 0.785398f) * cien(h, radio) * (float)vuelta * 0.5f);

			if (px < 0 || py < 0 || px >= w || py >= h || hud_bloquea_raton(g, px, py, w, h))
				continue;
			que = que_hay(g, px, py, w, h);
			if (que) {
				*x = px;
				*y = py;
			}
		}
	return que;
}

static void clic(play_menu *mn, int boton, int x, int y, int w, int h)
{
	menu_raton_mueve(mn, x, y, w, h);
	menu_raton_pulsa(mn, boton, x, y, w, h, 0);
	menu_raton_suelta(mn, boton, x, y, w, h);
}

/* El toque de siempre es el clic izquierdo. Con tropas elegidas, y si no se ha quitado con el
 * boton, tocar lo que no es propio es mandarlas alli. */
static void toque(play_menu *mn, int x, int y, int w, int h, int larga)
{
	play_game *g = mn->g;
	int tropas = hay_tropas(&g->skirmish), manda = tropas && !t.sin_orden, que;

	/* se espera un clic: el izquierdo lo da y el derecho lo quita */
	if (g->modo_marcha || g->modo_poblar) {
		clic(mn, EE_PLAY_BOTON_IZQUIERDO, x, y, w, h);
		return;
	}
	que = busca_cerca(g, &x, &y, w, h, larga || manda ? CERCA_MANDA : CERCA_ELIGE);
	clic(mn, larga || (manda && que != 1) ? EE_PLAY_BOTON_DERECHO : EE_PLAY_BOTON_IZQUIERDO, x, y, w, h);
}

static void quita(play_menu *mn, int w, int h)
{
	play_game *g = mn->g;
	size_t i;

	t.por_recuadro = 0;
	if (g->modo_marcha || g->modo_poblar || g->modo_construccion || g->modo_investigacion) {
		menu_tecla(mn, EE_PLAY_TECLA_ESC, w, h);
		return;
	}
	for (i = 0; i < g->skirmish.n_entities; i++)
		g->skirmish.entities[i].selected = 0;
	g->recurso_en = g->ajeno_en = -1;
	g->tarjeta_pagina = 0;
}

static void pulsa_boton(play_menu *mn, int k, int w, int h)
{
	switch (k) {
	case B_MENU: menu_tecla(mn, 'p', w, h); break;
	case B_ORDEN: t.sin_orden = !t.sin_orden; break;
	case B_RECUADRO: t.por_recuadro = !t.por_recuadro; break;
	case B_PARADO: menu_tecla(mn, 'd', w, h); break;
	case B_QUITAR: quita(mn, w, h); break;
	default: break;
	}
}

/* Mueve el mapa con el dedo: lo que habia debajo sigue debajo. Exacto en el centro. */
static void arrastra_mapa(play_game *g, float dx, float dy, int h)
{
	/* lo que se ve a lo alto en el punto de mira, en celdas por pixel; el suelo esta inclinado
	 * 45 grados respecto a la camara */
	float celdas = 2.0f * g->distance * tanf(EE_PLAY_FOV * 0.5f * 3.14159265f / 180.0f) / (float)h;

	desplaza_camara(g, -dx * celdas, dy * celdas * 1.41421356f);
}

/* -------------------------------------------------------------- menus */

/* La lista o la barra que hay bajo el dedo. Devuelve el alto de una fila, o 0 si no hay. */
static int lista_en(const play_menu *mn, int x, int y, int w, int h, int *en_barra)
{
	hud_zona barra;
	int k;

	*en_barra = 0;
	if (mn->pantalla == MENU_CIVS) {
		civs_geo geo;

		civs_compone(w, h, &geo);
		for (k = 0; k < CIVS_LISTAS; k++)
			if (geo.lista[k].zona.w && hud_dentro(&geo.lista[k].zona, x, y)) {
				barra = geo.lista[k].barra;
				*en_barra = barra.w && x >= barra.x - (int)cien(h, 1.0f);
				return geo.lista[k].fila;
			}
	} else {
		menu_geo geo;

		menu_compone(mn, w, h, &geo);
		barra = geo.barra;
		barra.x -= (int)cien(h, 1.0f);
		barra.w += (int)cien(h, 2.0f);
		*en_barra = geo.barra.w && hud_dentro(&barra, x, y);
		if (*en_barra || (geo.fila && hud_dentro(&geo.lista, x, y)))
			return geo.fila;
	}
	return 0;
}

/* El teclado sale al tocar un sitio donde se escribe y se quita al tocar cualquier otro. Con el
 * sitio, Android sube la imagen si el teclado lo iba a tapar. */
static void teclado(const play_menu *mn, int x, int y, int w, int h)
{
	const menu_control *control;
	menu_geo menu;
	civs_geo civs;
	int n, k, vw = w, vh = h;

	if (mn->pantalla == MENU_CIVS) {
		civs_compone(w, h, &civs);
		control = civs.control;
		n = civs.n;
	} else {
		menu_compone(mn, w, h, &menu);
		control = menu.control;
		n = menu.n;
	}
	for (k = 0; k < n && !(control[k].tipo == MENU_TEXTO && hud_dentro(&control[k].zona, x, y)); k++)
		;
	if (k < n) {
		const hud_zona *z = &control[k].zona;
		SDL_Rect sitio;

		if (SDL_GetKeyboardFocus())
			SDL_GetWindowSize(SDL_GetKeyboardFocus(), &vw, &vh);
		sitio.x = z->x * vw / w;
		sitio.y = z->y * vh / h;
		sitio.w = z->w * vw / w;
		sitio.h = z->h * vh / h;
		SDL_SetTextInputRect(&sitio);
		SDL_StartTextInput();
	} else if (SDL_IsTextInputActive()) {
		SDL_StopTextInput();
	}
}

/* -------------------------------------------------------------- dedos */

static int larga(void)
{
	return SDL_GetTicks() - t.desde >= LARGA_MS;
}

static void baja_en_menu(play_menu *mn, int x, int y, int w, int h)
{
	int en_barra;

	t.estado = lista_en(mn, x, y, w, h, &en_barra) ? EN_LISTA : EN_MENU;
	t.lista_y = (float)y;
	menu_raton_mueve(mn, x, y, w, h);
	if (en_barra) {
		menu_raton_pulsa(mn, EE_PLAY_BOTON_IZQUIERDO, x, y, w, h, 0);
		t.estado = APRIETA;
	}
}

static void baja(play_menu *mn, int w, int h)
{
	play_game *g = mn->g;
	int x = (int)t.d[0].x, y = (int)t.d[0].y;
	float cx, cy;

	t.x0 = t.d[0].x;
	t.y0 = t.d[0].y;
	t.desde = SDL_GetTicks();
	t.boton = -1;
	t.en_juego = mn->pantalla == MENU_JUEGO;
	if (mn->pantalla != MENU_JUEGO) {
		baja_en_menu(mn, x, y, w, h);
		return;
	}
	t.boton = boton_en(g, x, y, w, h);
	if (t.boton >= 0) {
		t.estado = BOTON;
		return;
	}
	menu_raton_mueve(mn, x, y, w, h);
	if (hud_bloquea_raton(g, x, y, w, h)) {
		t.estado = !g->modo_investigacion && hud_punto_minimapa(g, x, y, w, h, &cx, &cy) ? MINIMAPA : PANEL;
	} else if (g->modo_construccion) {
		const ee_sk_rule *regla = ee_sk_rule_of(&g->skirmish, g->modo_construccion);

		t.estado = OBRA;
		if (regla && regla->muro == EE_SK_MURALLA) { /* se traza de donde se toca a donde se suelta */
			menu_raton_pulsa(mn, EE_PLAY_BOTON_IZQUIERDO, x, y, w, h, 0);
			t.estado = APRIETA;
		}
	} else {
		t.estado = TOCA;
	}
}

static void baja_otro(play_menu *mn)
{
	/* lo que ya se esta arrastrando no se corta por apoyar otro dedo */
	if (mn->pantalla != MENU_JUEGO || (t.estado != TOCA && t.estado != MAPA && t.estado != OBRA))
		return;
	mn->g->raton_dentro = 0;
	t.estado = DOS;
}

static void mueve(play_menu *mn, int cual, float x, float y, int w, int h)
{
	play_game *g = mn->g;
	float dx = x - t.d[cual].x, dy = y - t.d[cual].y;
	int lejos = fabsf(x - t.x0) > cien(h, UMBRAL) || fabsf(y - t.y0) > cien(h, UMBRAL), era_larga = larga();
	int en_partida = mn->pantalla == MENU_JUEGO;

	if (t.estado == DOS && en_partida) {
		float antes = hypotf(t.d[0].x - t.d[1].x, t.d[0].y - t.d[1].y), ahora;

		t.d[cual].x = x;
		t.d[cual].y = y;
		ahora = hypotf(t.d[0].x - t.d[1].x, t.d[0].y - t.d[1].y);
		arrastra_mapa(g, dx * 0.5f, dy * 0.5f, h);
		if (antes > 1.0f && ahora > 1.0f && antes != ahora)
			zoom_camara(g, antes / ahora);
		return;
	}
	t.d[cual].x = x;
	t.d[cual].y = y;
	if (cual)
		return;
	switch (t.estado) {
	case TOCA:
		if (!lejos)
			break;
		if (t.por_recuadro || era_larga) {
			t.estado = RECUADRO;
			t.por_recuadro = 0;
			menu_raton_pulsa(mn, EE_PLAY_BOTON_IZQUIERDO, (int)t.x0, (int)t.y0, w, h, 0);
			menu_raton_mueve(mn, (int)x, (int)y, w, h);
		} else {
			t.estado = MAPA;
			g->raton_dentro = 0;
			arrastra_mapa(g, x - t.x0, y - t.y0, h);
		}
		break;
	case MAPA:
		arrastra_mapa(g, dx, dy, h);
		break;
	case MINIMAPA:
		if (lejos) {
			menu_raton_pulsa(mn, EE_PLAY_BOTON_IZQUIERDO, (int)t.x0, (int)t.y0, w, h, 0);
			menu_raton_mueve(mn, (int)x, (int)y, w, h);
			t.estado = APRIETA;
		}
		break;
	case EN_LISTA:
		if (lejos || t.lista_y != t.y0) {
			int barra, fila = lista_en(mn, (int)t.x0, (int)t.y0, w, h, &barra);

			/* la rueda pasa tres filas */
			while (fila && fabsf(y - t.lista_y) >= (float)(3 * fila)) {
				int arriba = y > t.lista_y;

				menu_rueda(mn, arriba, w, h);
				t.lista_y += (float)(arriba ? 3 * fila : -3 * fila);
			}
			t.boton = -2; /* ya no es un toque */
		}
		break;
	case RECUADRO: case APRIETA: case PANEL: case OBRA: case EN_MENU:
		menu_raton_mueve(mn, (int)x, (int)y, w, h);
		break;
	default: break;
	}
}

static void sube(play_menu *mn, int w, int h)
{
	play_game *g = mn->g;
	int x = (int)t.d[0].x, y = (int)t.d[0].y, estado = t.estado;

	t.estado = NADA;
	switch (estado) {
	case TOCA:
		toque(mn, x, y, w, h, larga());
		break;
	case OBRA:
		if (!hud_bloquea_raton(g, x, y, w, h) && boton_en(g, x, y, w, h) < 0)
			clic(mn, EE_PLAY_BOTON_IZQUIERDO, x, y, w, h);
		break;
	case MINIMAPA:
		clic(mn, larga() ? EE_PLAY_BOTON_DERECHO : EE_PLAY_BOTON_IZQUIERDO, x, y, w, h);
		break;
	case PANEL:
		/* una pulsacion larga solo es para leer la ficha */
		if (!larga() && hud_bloquea_raton(g, x, y, w, h))
			clic(mn, EE_PLAY_BOTON_IZQUIERDO, x, y, w, h);
		break;
	case RECUADRO: case APRIETA:
		menu_raton_suelta(mn, EE_PLAY_BOTON_IZQUIERDO, x, y, w, h);
		break;
	case BOTON:
		if (boton_en(g, x, y, w, h) == t.boton)
			pulsa_boton(mn, t.boton, w, h);
		break;
	case EN_LISTA:
		if (t.boton == -2)
			break;
		/* fallthrough */
	case EN_MENU:
		teclado(mn, x, y, w, h);
		clic(mn, EE_PLAY_BOTON_IZQUIERDO, x, y, w, h);
		break;
	default: break;
	}
	/* sin dedo no hay nada senalado */
	mn->g->raton_dentro = 0;
}

/* La pantalla ha cambiado sola, o hay que dejar lo que se estuviera haciendo. */
static void suelta_todo(play_menu *mn, int w, int h)
{
	if (t.estado == RECUADRO || t.estado == APRIETA) {
		/* una muralla a medias no se levanta */
		mn->g->traza_muro = 0;
		if (mn->g->recuadro)
			mn->g->recuadro = EE_PLAY_RECUADRO_NO;
		menu_raton_suelta(mn, EE_PLAY_BOTON_IZQUIERDO, (int)t.d[0].x, (int)t.d[0].y, w, h);
	}
	mn->g->raton_dentro = 0;
	t.d[0].abajo = t.d[1].abajo = 0;
	t.estado = NADA;
}

static void de_un_dedo(play_menu *mn, const SDL_TouchFingerEvent *f, int tipo, int w, int h)
{
	float x = f->x * (float)w, y = f->y * (float)h;
	int k;

	x = x < 0.0f ? 0.0f : x > (float)(w - 1) ? (float)(w - 1) : x;
	y = y < 0.0f ? 0.0f : y > (float)(h - 1) ? (float)(h - 1) : y;
	if (tipo == SDL_FINGERDOWN) {
		k = !t.d[0].abajo && !t.d[1].abajo ? 0 : t.d[0].abajo && !t.d[1].abajo ? 1 : -1;
		if (k < 0)
			return;
		t.d[k].abajo = 1;
		t.d[k].id = f->fingerId;
		t.d[k].x = x;
		t.d[k].y = y;
		if (k)
			baja_otro(mn);
		else
			baja(mn, w, h);
		return;
	}
	for (k = 0; k < 2 && !(t.d[k].abajo && t.d[k].id == f->fingerId); k++)
		;
	if (k == 2)
		return;
	if (tipo == SDL_FINGERMOTION) {
		mueve(mn, k, x, y, w, h);
		return;
	}
	t.d[k].x = x;
	t.d[k].y = y;
	t.d[k].abajo = 0;
	if (t.estado == DOS) { /* con el que queda se sigue moviendo el mapa */
		if (!k) {
			t.d[0] = t.d[1];
			t.d[1].abajo = 0;
		}
		t.estado = MAPA;
	} else if (!k) {
		sube(mn, w, h);
		if (t.d[1].abajo) { /* el otro ya no cuenta */
			t.d[0] = t.d[1];
			t.d[1].abajo = 0;
			t.estado = MUERTO;
		}
	}
}

/* --------------------------------------------------- ciclo de vida */

/* Android puede cerrar la aplicacion en cuanto deja de verse: se para y se guarda ya. */
static void se_va(play_menu *mn, int w, int h)
{
	play_game *g = mn->g;

	suelta_todo(mn, w, h);
	t.fondo = 1;
	if (!mn->hay_partida || g->en_red)
		return;
	if (mn->pantalla == MENU_JUEGO)
		menu_tecla(mn, 'p', w, h);
	if (g->skirmish.time != t.guardada) {
		partidas_automatica(mn);
		t.guardada = g->skirmish.time;
	}
}

int tactil_fondo(void)
{
	return t.fondo;
}

void tactil_espera(play_menu *mn, float dt)
{
	if (mn->red.r || mn->g->red) {
		menu_avanza(mn, dt);
		SDL_Delay(15);
	} else {
		SDL_Delay(100);
	}
}

int tactil_evento(play_menu *mn, const SDL_Event *e, int w, int h)
{
	if (!t.activo || !mn)
		return 0;
	switch (e->type) {
	case SDL_FINGERDOWN: case SDL_FINGERMOTION: case SDL_FINGERUP:
		/* si ha cambiado la pantalla a medio gesto, el gesto se acaba */
		if (t.estado != NADA && (mn->pantalla == MENU_JUEGO) != t.en_juego)
			suelta_todo(mn, w, h);
		de_un_dedo(mn, &e->tfinger, (int)e->type, w, h);
		return 1;
	case SDL_KEYDOWN:
		if (e->key.keysym.sym != SDLK_AC_BACK)
			return 0;
		if (mn->pantalla == MENU_INICIO)
			SDL_MinimizeWindow(SDL_GetWindowFromID(e->key.windowID)); /* como en cualquier aplicacion */
		else if (!e->key.repeat)
			menu_tecla(mn, EE_PLAY_TECLA_ESC, w, h);
		return 1;
	case SDL_APP_WILLENTERBACKGROUND:
		se_va(mn, w, h);
		return 1;
	case SDL_APP_DIDENTERFOREGROUND:
		t.fondo = 0;
		return 1;
	default:
		return 0;
	}
}

/* -------------------------------------------------------------- dibujo */

int tactil_ficha(void)
{
	return t.estado == PANEL && larga();
}

static void pinta_boton(const play_game *g, ee_framebuffer *fb, int k)
{
	static const char *const nombre[BOTONES] = { "Men\xfa", "Orden", "Recuadro", "Parado", "Quitar" };
	int encendido = (k == B_ORDEN && !t.sin_orden) || (k == B_RECUADRO && t.por_recuadro);
	int apretado = t.estado == BOTON && t.boton == k, alto, x;
	uint32_t color = encendido ? HUD_ACENTO : HUD_TEXTO;
	hud_zona z;

	if (!zona_boton(g, k, fb->width, fb->height, &z))
		return;
	hud_panel(fb, &z, z.h / 5);
	if (apretado)
		hud_redondo(fb, z.x, z.y, z.w, z.h, z.h / 5, HUD_ACENTO, 90);
	if (encendido)
		hud_contorno(fb, z.x, z.y, z.w, z.h, z.h / 5, 2, HUD_ACENTO, 230);
	/* todos con el mismo tamano, el que le cabe al mas largo */
	for (alto = z.h / 4; alto > 6 && hud_ancho_texto(nombre[B_RECUADRO], alto, 1) > z.w - 8; alto--)
		;
	x = z.x + (z.w - hud_ancho_texto(nombre[k], alto, 1)) / 2;
	(void)hud_texto(fb, x, z.y + (z.h - alto) / 2, alto, 1, color, nombre[k]);
}

/* Lo que tapa el dedo, al doble y por encima de el. */
static void pinta_lupa(ee_framebuffer *fb)
{
	int lado = (int)cien(fb->height, 11.0f), x0 = (int)t.d[0].x - lado / 2, y0 = (int)t.d[0].y - lado / 2;
	int x = x0 - lado / 2, y = (int)t.d[0].y - (int)cien(fb->height, 12.0f) - 2 * lado, i, j;
	unsigned char *copia;

	x0 = x0 < 0 ? 0 : x0 > fb->width - lado ? fb->width - lado : x0;
	y0 = y0 < 0 ? 0 : y0 > fb->height - lado ? fb->height - lado : y0;
	x = x < 2 ? 2 : x > fb->width - 2 * lado - 2 ? fb->width - 2 * lado - 2 : x;
	if (y < 2) /* arriba no cabe: al lado contrario */
		y = (int)t.d[0].y + (int)cien(fb->height, 10.0f);
	if (y + 2 * lado > fb->height || !(copia = (unsigned char *)malloc((size_t)lado * (size_t)lado * 4)))
		return;
	for (j = 0; j < lado; j++)
		memcpy(copia + (size_t)j * (size_t)lado * 4,
			fb->color + ((size_t)(y0 + j) * (size_t)fb->width + (size_t)x0) * 4, (size_t)lado * 4);
	for (j = 0; j < 2 * lado; j++)
		for (i = 0; i < 2 * lado; i++)
			memcpy(fb->color + ((size_t)(y + j) * (size_t)fb->width + (size_t)(x + i)) * 4,
				copia + ((size_t)(j / 2) * (size_t)lado + (size_t)(i / 2)) * 4, 4);
	free(copia);
	hud_contorno(fb, x - 2, y - 2, 2 * lado + 4, 2 * lado + 4, 6, 2, HUD_ACENTO, 230);
}

/* Que hara la pulsacion larga que se esta haciendo. */
static void pinta_larga(const play_game *g, ee_framebuffer *fb)
{
	const char *texto = t.estado == MINIMAPA ? "Suelta para mandar" :
		hay_tropas(&g->skirmish) ? "Suelta: orden. Arrastra: recuadro" : "Arrastra: recuadro";
	int r = (int)cien(fb->height, 6.0f), alto = (int)cien(fb->height, 1.8f);
	int ancho = hud_ancho_texto(texto, alto, 1);
	hud_zona z;

	hud_contorno(fb, (int)t.d[0].x - r, (int)t.d[0].y - r, 2 * r, 2 * r, r, 3, HUD_ACENTO, 230);
	z.w = ancho + 2 * alto;
	z.h = 3 * alto;
	z.x = (int)t.d[0].x - z.w / 2;
	z.x = z.x < 4 ? 4 : z.x > fb->width - z.w - 4 ? fb->width - z.w - 4 : z.x;
	z.y = (int)t.d[0].y - r - z.h - alto;
	if (z.y < 4)
		z.y = (int)t.d[0].y + r + alto;
	hud_panel(fb, &z, alto / 2);
	(void)hud_texto(fb, z.x + alto, z.y + alto, alto, 1, HUD_TEXTO, texto);
}

void tactil_pinta(const play_menu *mn, ee_framebuffer *fb)
{
	int k;

	if (!t.activo || !mn || mn->pantalla != MENU_JUEGO)
		return;
	for (k = 0; k < BOTONES; k++)
		pinta_boton(mn->g, fb, k);
	if (t.estado == PANEL && SDL_GetTicks() - t.desde > 120 && !larga())
		pinta_lupa(fb);
	else if ((t.estado == TOCA || t.estado == MINIMAPA) && larga())
		pinta_larga(mn->g, fb);
}
#endif
