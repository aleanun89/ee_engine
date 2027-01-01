/* SPDX-License-Identifier: GPL-3.0-only */
/* Partidas guardadas en ee-play; ver ee-play-partidas.h y docs/GUARDADO.md. */
#define _POSIX_C_SOURCE 200809L
#include "ee-play-partidas.h"
#include "ee-play-campana.h"
#include "ee-play-efectos.h"
#include "ee-play-ejercito.h"
#include "ee-play-niebla.h"
#include "ee-play-hud.h"
#include "ee-play-poderes.h"
#include "ee-play-religion.h"

#include "ee/ee.h"
#include "ee/guardado.h"

#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

#if defined(__has_include) && !defined(EE_NO_SDL)
# if __has_include(<SDL2/SDL.h>)
#  define CON_SDL 1
#  include <SDL2/SDL.h>
# endif
#endif
#ifdef _WIN32
# include <direct.h>
#endif

#define MARCA_PORTABLE ".portable-motor-ee"
#define AUTOMATICAS 3
#define EXTENSION ".eeg"

/* -------------------------------------------------------------- carpeta */

static int crea_una(const char *ruta)
{
#ifdef _WIN32
	return _mkdir(ruta) == 0 || errno == EEXIST ? 0 : -1;
#else
	return mkdir(ruta, 0700) == 0 || errno == EEXIST ? 0 : -1;
#endif
}

/* Crea la carpeta y las de encima que falten, y comprueba que se puede escribir en ella. */
static int prepara_carpeta(const char *ruta)
{
	char paso[EE_GUARDADO_RUTA], prueba[EE_GUARDADO_RUTA + 32];
	size_t i;
	FILE *f;

	if (!ruta[0] || strlen(ruta) >= sizeof paso)
		return -1;
	/* los fallos de las de encima no cuentan: puede ser la unidad, o no dejar mirarla */
	for (i = 0; ruta[i]; i++) {
		if (i && (ruta[i] == '/' || ruta[i] == '\\')) {
			paso[i] = '\0';
			(void)crea_una(paso);
		}
		paso[i] = ruta[i];
	}
	(void)crea_una(ruta);
	snprintf(prueba, sizeof prueba, "%s/.prueba", ruta);
	f = fopen(prueba, "wb");
	if (!f)
		return -1;
	fclose(f);
	(void)remove(prueba);
	return 0;
}

#ifdef CON_SDL
/* `partidas` junto a la carpeta del ejecutable, si es la de una copia portable. */
static int carpeta_portable(char *ruta, size_t n)
{
	char *base = SDL_GetBasePath(), marca[EE_GUARDADO_RUTA + 32];
	size_t largo = base ? strlen(base) : 0;
	struct stat s;
	int rc = -1;

	if (largo && largo < EE_GUARDADO_RUTA) {
		snprintf(marca, sizeof marca, "%s" MARCA_PORTABLE, base);
		if (stat(marca, &s) == 0) {
			while (largo && (base[largo - 1] == '/' || base[largo - 1] == '\\'))
				largo--;
			while (largo && base[largo - 1] != '/' && base[largo - 1] != '\\')
				largo--;
			rc = largo && (size_t)snprintf(ruta, n, "%.*spartidas", (int)largo, base) < n ? 0 : -1;
		}
	}
	SDL_free(base);
	return rc;
}
#endif

static int carpeta_de_usuario(char *ruta, size_t n)
{
#ifdef _WIN32
	const char *base = getenv("APPDATA");

	return base && base[0] && (size_t)snprintf(ruta, n, "%s\\motor-ee\\partidas", base) < n ?
		0 : -1;
#else
	const char *base = getenv("XDG_DATA_HOME");

	/* la norma manda no hacer caso de una ruta relativa */
	if (base && base[0] == '/')
		return (size_t)snprintf(ruta, n, "%s/motor-ee/partidas", base) < n ? 0 : -1;
	base = getenv("HOME");
	return base && base[0] &&
		(size_t)snprintf(ruta, n, "%s/.local/share/motor-ee/partidas", base) < n ? 0 : -1;
#endif
}

void partidas_abre(play_menu *mn, const char *pedida)
{
	char *ruta = mn->partidas;
	size_t n = sizeof mn->partidas;

	if (pedida) {
		if ((size_t)snprintf(ruta, n, "%s", pedida) < n && prepara_carpeta(ruta) == 0)
			return;
		ee_warn("no se puede escribir en '%s': no se podra guardar", pedida);
		ruta[0] = '\0';
		return;
	}
#ifdef CON_SDL
	if (carpeta_portable(ruta, n) == 0 && prepara_carpeta(ruta) == 0)
		return;
#endif
	if (carpeta_de_usuario(ruta, n) == 0 && prepara_carpeta(ruta) == 0)
		return;
	ee_warn("no hay donde guardar las partidas");
	ruta[0] = '\0';
}

static void ruta_de(const play_menu *mn, const char *fichero, char *ruta, size_t n)
{
	snprintf(ruta, n, "%s/%s", mn->partidas, fichero);
}

/* ---------------------------------------------------------------- lista */

void partidas_libera(play_menu *mn)
{
	free(mn->guardadas);
	mn->guardadas = NULL;
	mn->n_guardadas = 0;
}

static int por_fecha(const void *a, const void *b)
{
	const menu_guardada *x = (const menu_guardada *)a, *y = (const menu_guardada *)b;

	if (x->vale != y->vale)
		return y->vale - x->vale;
	if (x->fecha != y->fecha)
		return x->fecha < y->fecha ? 1 : -1;
	return strcmp(y->fichero, x->fichero);
}

static void lee_guardada(const play_menu *mn, menu_guardada *p)
{
	ee_guardado_cabecera c;
	char ruta[EE_GUARDADO_RUTA + 96];
	time_t cuando;
	struct tm *dia;

	ruta_de(mn, p->fichero, ruta, sizeof ruta);
	if (ee_guardado_cabecera_de_fichero(ruta, &c, p->motivo, sizeof p->motivo) != 0) {
		menu_a_latin1(p->fichero, p->nombre, sizeof p->nombre);
		if (p->motivo[0] >= 'a' && p->motivo[0] <= 'z')
			p->motivo[0] = (char)(p->motivo[0] - 32);
		return;
	}
	p->vale = 1;
	p->fecha = c.fecha;
	p->epoca = c.epoca;
	p->minutos = (int)(c.hora / 60.0f);
	menu_a_latin1(c.nombre, p->nombre, sizeof p->nombre);
	menu_a_latin1(c.mapa, p->mapa, sizeof p->mapa);
	cuando = (time_t)c.fecha;
	dia = localtime(&cuando);
	if (!dia || !strftime(p->dia, sizeof p->dia, "%d/%m/%Y %H:%M", dia))
		p->dia[0] = '\0';
}

void partidas_lista(play_menu *mn, int propias)
{
	DIR *d;
	struct dirent *e;
	int caben = 0;

	partidas_libera(mn);
	d = mn->partidas[0] ? opendir(mn->partidas) : NULL;
	while (d && (e = readdir(d)) != NULL) {
		size_t n = strlen(e->d_name);
		menu_guardada *p;

		if (e->d_name[0] == '.' || n <= 4 || n >= sizeof p->fichero ||
			strcasecmp(e->d_name + n - 4, EXTENSION) != 0 ||
			(propias && strncmp(e->d_name, "partida-", 8) != 0))
			continue;
		if (mn->n_guardadas == caben) {
			caben = caben ? 2 * caben : 32;
			mn->guardadas = (menu_guardada *)ee_realloc(mn->guardadas,
				(size_t)caben * sizeof *mn->guardadas);
		}
		p = &mn->guardadas[mn->n_guardadas++];
		memset(p, 0, sizeof *p);
		memcpy(p->fichero, e->d_name, n + 1);
		lee_guardada(mn, p);
	}
	if (d)
		closedir(d);
	if (mn->n_guardadas)
		qsort(mn->guardadas, (size_t)mn->n_guardadas, sizeof *mn->guardadas, por_fecha);
}

void partidas_borra(play_menu *mn, const char *fichero)
{
	char ruta[EE_GUARDADO_RUTA + 96];

	ruta_de(mn, fichero, ruta, sizeof ruta);
	if (remove(ruta) != 0)
		ee_warn("no se pudo borrar '%s'", ruta);
}

/* -------------------------------------------------------------- guardar */

/* Las huellas de lo que se esta usando, una vez por partida. */
static void calcula_huellas(play_menu *mn)
{
	play_game *g = mn->g;

	if (mn->huellas[2])
		return;
	mn->huellas[0] = ee_guardado_huella_datos(&g->assets);
	mn->huellas[1] = ee_guardado_huella_datos(g->also_open ? &g->also : NULL);
	mn->huellas[2] = ee_guardado_huella_mapa(&g->scenario);
}

static void a_utf8(const char *latin1, char *destino, size_t n)
{
	char *s = ee_latin1_to_utf8(latin1, strlen(latin1));

	snprintf(destino, n, "%s", s);
	free(s);
}

static int rellena_cabecera(play_menu *mn, const char *nombre, ee_guardado_cabecera *c, char *error,
		size_t n)
{
	const play_game *g = mn->g;
	const menu_juego *juego = &mn->juegos[menu_juego_elegido(mn)];

	memset(c, 0, sizeof *c);
	a_utf8(nombre, c->nombre, sizeof c->nombre);
	a_utf8(menu_nombre_elegido(mn), c->mapa, sizeof c->mapa);
	c->fecha = (int64_t)time(NULL);
	c->juego = !juego->base;
	if (mn->eleccion.aleatorio) {
		c->origen = EE_GUARDADO_ALEATORIO;
		c->aleatorio.semilla = mn->eleccion.semilla;
		c->aleatorio.tamano = mn->eleccion.tamano;
		c->aleatorio.bioma = mn->eleccion.bioma;
		c->aleatorio.forma = mn->eleccion.forma;
		c->aleatorio.antiguo = mn->eleccion.antiguo;
		c->aleatorio.jugadores = g->jugadores;
		memcpy(c->aleatorio.bando, g->bando, sizeof c->aleatorio.bando);
	} else if (menu_ruta_mapa(mn, mn->eleccion.mapa, c->archivo, sizeof c->archivo) != 0 ||
		(size_t)snprintf(c->entrada, sizeof c->entrada, "%s", mn->mapas[mn->eleccion.mapa].ruta ?
			mn->mapas[mn->eleccion.mapa].ruta : "") >= sizeof c->entrada) {
		snprintf(error, n, "el mapa no esta en la carpeta del juego");
		return -1;
	}
	c->epoca_partida = (int)g->epoca_partida;
	c->epoca_final = (int)g->epoca_final;
	c->maravillas = g->maravillas;
	c->maravillas_minutos = g->maravillas_minutos;
	c->limite_unidades = g->campana ? g->skirmish.unit_limit : g->limite_unidades;
	c->campana = g->campana != NULL;
	c->dificultad = g->campana ? g->dificultad : 0;
	c->reservas_por = g->reservas_por;
	c->reservas_fila = g->reservas_fila;
	c->rival_inactivo = g->rival_inactivo;
	c->jugadores = g->skirmish.n_jugadores;
	memcpy(c->bando, g->bando, sizeof c->bando);
	if (c->origen == EE_GUARDADO_ARCHIVO && !g->bandos_a_mano)
		c->bando[0] = EE_ESCENARIO_BANDOS;
	memcpy(c->tipo, g->tipo, sizeof c->tipo);
	c->rate_scale = g->rate_scale;
	calcula_huellas(mn);
	c->datos = mn->huellas[0];
	c->otros_datos = mn->huellas[1];
	c->mapa_huella = mn->huellas[2];
	return 0;
}

/* Un nombre que no este cogido, con la fecha y la hora. */
static int fichero_nuevo(const play_menu *mn, char *fichero, size_t n)
{
	time_t ahora = time(NULL);
	struct tm *dia = localtime(&ahora);
	char cuando[32] = "", ruta[EE_GUARDADO_RUTA + 96];
	struct stat s;
	int k;

	if (!dia || !strftime(cuando, sizeof cuando, "%Y%m%d-%H%M%S", dia))
		return -1;
	for (k = 1; k < 100; k++) {
		if (k == 1)
			snprintf(fichero, n, "partida-%s" EXTENSION, cuando);
		else
			snprintf(fichero, n, "partida-%s-%d" EXTENSION, cuando, k);
		ruta_de(mn, fichero, ruta, sizeof ruta);
		if (stat(ruta, &s) != 0)
			return 0;
	}
	return -1;
}

int partidas_guarda(play_menu *mn, const char *fichero, const char *nombre, char *error, size_t n)
{
	const play_game *g = mn->g;
	ee_guardado_bufer b = { 0 };
	ee_guardado_cabecera c;
	ee_guardado_vista v;
	char ruta[EE_GUARDADO_RUTA + 96], nuevo[64];
	int rc;

	if (!mn->hay_partida || !mn->partidas[0]) {
		snprintf(error, n, "no hay donde guardar la partida");
		return -1;
	}
	if (!fichero) {
		if (fichero_nuevo(mn, nuevo, sizeof nuevo) != 0) {
			snprintf(error, n, "no se pudo dar nombre al fichero");
			return -1;
		}
		fichero = nuevo;
	}
	if (rellena_cabecera(mn, nombre, &c, error, n) != 0)
		return -1;
	v.centro_x = g->center_x;
	v.centro_y = g->center_y;
	v.distancia = g->distance;
	v.resto_ms = g->resto_ms;
	ruta_de(mn, fichero, ruta, sizeof ruta);
	rc = ee_guardado_escribe(&g->skirmish, &c, &v, &b, error, n);
	if (rc == 0)
		rc = ee_guardado_a_fichero(ruta, &b, error, n);
	ee_guardado_libera(&b);
	return rc;
}

static void avisa_fallo(play_game *g, const char *error)
{
	snprintf(g->aviso, sizeof g->aviso, "No se ha podido guardar: %.120s", error);
	g->aviso_error = 1;
	g->aviso_ms = EE_PLAY_AVISO_MS;
}

void partidas_automatica(play_menu *mn)
{
	char fichero[32] = "", este[32], ruta[EE_GUARDADO_RUTA + 96], error[256];
	ee_guardado_cabecera c;
	int64_t vieja = 0;
	int k;

	mn->auto_hora = mn->g->skirmish.time + PARTIDAS_CADA;
	if (!mn->partidas[0] || !mn->hay_partida || mn->g->skirmish.result || mn->g->en_red)
		return;
	for (k = 1; k <= AUTOMATICAS; k++) {
		snprintf(este, sizeof este, "auto-%d" EXTENSION, k);
		ruta_de(mn, este, ruta, sizeof ruta);
		/* la que falta, o la que no se puede leer, antes que ninguna */
		if (ee_guardado_cabecera_de_fichero(ruta, &c, error, sizeof error) != 0)
			c.fecha = INT64_MIN;
		if (fichero[0] && c.fecha >= vieja)
			continue;
		vieja = c.fecha;
		snprintf(fichero, sizeof fichero, "%s", este);
	}
	if (partidas_guarda(mn, fichero, "Autom\xe1tica", error, sizeof error) != 0) {
		ee_warn("guardado automatico: %s", error);
		avisa_fallo(mn->g, error);
	}
}

void partidas_avanza(play_menu *mn)
{
	if (mn->g->skirmish.time >= mn->auto_hora)
		partidas_automatica(mn);
}

/* --------------------------------------------------------------- cargar */

static void entorno_de(play_game *g, const uint64_t huellas[3], const ee_guion *guion,
		ee_guardado_entorno *w)
{
	memset(w, 0, sizeof *w);
	w->guion = guion;
	w->economy = &g->economy;
	w->techtree = g->has_techtree ? &g->techtree : NULL;
	w->sigilo = &g->assets;
	w->religion = g->has_religion ? &g->religion : NULL;
	w->civs = g->has_civs ? &g->civs : NULL;
	w->ancho = (float)g->terrain.width;
	w->alto = (float)g->terrain.height;
	w->relieve = relieve;
	w->suelo = suelo_del_mapa;
	w->relieve_datos = w->suelo_datos = &g->terrain;
	w->datos = huellas[0];
	w->otros_datos = huellas[1];
	w->mapa_huella = huellas[2];
}

static float entre(float v, float menor, float mayor)
{
	return v < menor ? menor : v > mayor ? mayor : v;
}

/* Pone en `g`, que tiene el mapa abierto, la partida del bufer. */
static int pon_partida(play_menu *mn, const ee_guardado_bufer *b, char *error, size_t n)
{
	play_game *g = mn->g;
	ee_guardado_entorno w;
	ee_guardado_cabecera c;
	ee_guardado_vista v;
	ee_sk_match nueva;
	int k;

	calcula_huellas(mn);
	entorno_de(g, mn->huellas, campana_guion(g), &w);
	if (ee_guardado_lee(b->datos, b->n, &w, &nueva, &c, &v, error, n) != 0)
		return -1;
	ee_sk_free(&g->skirmish);
	g->skirmish = nueva;
	/* con lo que se empezo, para poder reiniciarla */
	g->epoca_partida = (unsigned)c.epoca_partida;
	g->limite_unidades = c.limite_unidades;
	g->reservas_por = c.reservas_por;
	g->reservas_fila = c.reservas_fila;
	g->rival_inactivo = c.rival_inactivo;
	g->rate_scale = c.rate_scale;
	g->alianzas_libres = mn->eleccion.alianzas_libres = !g->skirmish.alianzas.fijas;
	g->avisos_vistos = 0;
	/* aunque la propia haya cambiado o ya no este, se vuelve a empezar con la misma */
	for (k = 0; k < EE_SK_TEAMS; k++) {
		const ee_civ *civ = ee_sk_civ(&g->skirmish, k);

		g->con_civ[k] = civ != NULL;
		g->civ[k][0] = '\0';
		if (civ) {
			g->civ_de[k] = *civ;
			memcpy(g->civ[k], civ->nombre, sizeof g->civ[k]);
		}
		memcpy(mn->eleccion.civ[k], g->civ[k], sizeof g->civ[k]);
	}
	niebla_elige(ee_sk_fog(&g->skirmish));
	niebla_libera(); /* el velo se rehace con lo que se veia */
	hud_olvida_minimapa();
	if (menu_elige_guardada(mn, &c) == 0) {
		memcpy(g->tipo, mn->eleccion.tipo, sizeof g->tipo);
		if (!mn->eleccion.aleatorio) {
			g->bandos_a_mano = mn->eleccion.bandos_a_mano;
			memcpy(g->bando, mn->eleccion.bando, sizeof g->bando);
		}
	}
	g->mejoras_modo = mn->eleccion.mejoras = g->skirmish.mejoras.modo;
	g->reglas_extra = mn->eleccion.reglas_extra = g->skirmish.reglas_extra;
	/* nada de lo que se dibujaba ni de lo que estaba a medias con el raton sirve ya */
	efectos_olvida();
	olvida_posiciones();
	g->modo_construccion = 0;
	g->modo_poblar = g->modo_marcha = g->modo_investigacion = 0;
	ejercito_cierra(g);
	g->investigacion_pagina = g->investigacion_grupo = g->tarjeta_pagina = 0;
	g->traza_muro = g->raton_pulsado = g->arrastra_minimapa = 0;
	g->recuadro = EE_PLAY_RECUADRO_NO;
	g->clic_en = g->recurso_en = g->ajeno_en = g->parado_en = -1;
	g->golpes = g->skirmish.golpes[mi_equipo];
	religion_olvida(g);
	poderes_olvida(g);
	g->rutas_cortadas = g->skirmish.rutas_cortadas[mi_equipo];
	g->ataque_ms = g->alarma_ms = g->maravilla_ms = 0;
	g->aviso[0] = '\0';
	g->aviso_ms = 0;
	g->center_x = entre(v.centro_x, 0.0f, w.ancho);
	g->center_y = entre(v.centro_y, 0.0f, w.alto);
	g->distance = entre(v.distancia, EE_PLAY_DISTANCIA_MIN, EE_PLAY_DISTANCIA_MAX);
	g->resto_ms = v.resto_ms;
	mn->auto_hora = g->skirmish.time + PARTIDAS_CADA;
	g->dificultad = c.dificultad;
	campana_empieza(g);
	return 0;
}

/* Lee la partida entera con su mapa y sus datos, sin tocar la que hay en curso. Deja el
 * escenario en `escenario` y con que juegos se abre. */
static int comprueba_guardada(play_menu *mn, const ee_guardado_bufer *b,
		const ee_guardado_cabecera *c, ee_scn *escenario, char *error, size_t n)
{
	/* solo lo que hace falta para leerla: es grande para la pila */
	play_game *g = (play_game *)ee_calloc(1, sizeof *g);
	const menu_juego *juego;
	uint64_t huellas[3] = { 0, 0, 0 };
	ee_guardado_entorno w;
	ee_guion guion;
	ee_sk_match m;
	int rc = -1, con_guion = 0;

	memset(escenario, 0, sizeof *escenario);
	if (menu_elige_guardada(mn, c) != 0) {
		snprintf(error, n, c->juego ? "falta The Art of Conquest o este mapa" :
			"falta este mapa o su juego");
		goto fin;
	}
	juego = &mn->juegos[menu_juego_elegido(mn)];
	if (menu_abre_elegido(mn, escenario, error, n) != 0)
		goto fin;
	if (ee_scn_get_terrain(escenario, &g->terrain) != 0) {
		snprintf(error, n, "no se puede leer el terreno del mapa");
		goto fin;
	}
	if (c->campana && !(con_guion = ee_guion_de_escenario(escenario, &guion, error, n) == 1))
		goto fin;
	if (carga_economia(juego->datos, &g->economy, error, n) != 0)
		goto fin;
	g->has_economy = 1;
	if (ee_ssa_open(&g->assets, juego->datos) != 0) {
		snprintf(error, n, "no se pueden abrir los datos del juego");
		goto fin;
	}
	g->assets_open = 1;
	g->has_techtree = ee_techtree_load(&g->assets, &g->techtree) == 0;
	religion_carga(g);
	civs_carga(g);
	if (!juego->base && mn->juegos[0].base && ee_ssa_open(&g->also, mn->juegos[0].datos) == 0)
		g->also_open = 1;
	huellas[0] = ee_guardado_huella_datos(&g->assets);
	huellas[1] = ee_guardado_huella_datos(g->also_open ? &g->also : NULL);
	huellas[2] = ee_guardado_huella_mapa(escenario);
	entorno_de(g, huellas, con_guion ? &guion : NULL, &w);
	rc = ee_guardado_lee(b->datos, b->n, &w, &m, NULL, NULL, error, n);
	if (rc == 0)
		ee_sk_free(&m);
fin:
	if (con_guion)
		ee_guion_libera(&guion);
	religion_suelta(g);
	civs_suelta(g);
	if (g->assets_open)
		ee_ssa_close(&g->assets);
	if (g->also_open)
		ee_ssa_close(&g->also);
	if (g->has_techtree)
		ee_techtree_free(&g->techtree);
	if (g->has_economy)
		ee_economy_free(&g->economy);
	free(g);
	if (rc != 0)
		ee_scn_free(escenario);
	return rc;
}

int partidas_carga(play_menu *mn, const char *fichero, int solo_rapido, char *error, size_t n)
{
	ee_guardado_bufer b = { 0 };
	ee_guardado_cabecera c;
	menu_eleccion antes = mn->eleccion;
	char ruta[EE_GUARDADO_RUTA + 96];
	ee_scn escenario;
	int rc = -1;

	ruta_de(mn, fichero, ruta, sizeof ruta);
	if (!mn->partidas[0] || ee_guardado_de_fichero(ruta, &b, error, n) != 0 ||
		ee_guardado_lee_cabecera(b.datos, b.n, &c, error, n) != 0)
		goto fin;
	if (mn->hay_partida) {
		calcula_huellas(mn);
		if (c.datos == mn->huellas[0] && c.otros_datos == mn->huellas[1] &&
			c.mapa_huella == mn->huellas[2] && !c.campana == !mn->g->campana) {
			rc = pon_partida(mn, &b, error, n);
			goto fin;
		}
	}
	if (solo_rapido) {
		rc = 1;
		goto fin;
	}
	if (comprueba_guardada(mn, &b, &c, &escenario, error, n) != 0) {
		mn->eleccion = antes;
		goto fin;
	}
	/* desde aqui ya no hay vuelta atras */
	if (menu_monta_partida(mn, &escenario, &c, error, n) == 0)
		rc = pon_partida(mn, &b, error, n);
	if (rc != 0)
		menu_quita_partida(mn);
fin:
	ee_guardado_libera(&b);
	return rc;
}

/* --------------------------------------------------------------- pruebas */

#define PIDE(cond) do { \
	if (!(cond)) { \
		ee_warn("partidas: no se cumple (linea %d): %s %s", __LINE__, #cond, error); \
		return -1; \
	} \
} while (0)

static uint64_t huella(const play_menu *mn)
{
	return ee_guardado_huella(&mn->g->skirmish);
}

static void pasos(play_menu *mn, int n)
{
	while (n-- > 0)
		menu_avanza(mn, 0.1f);
}

/* Un escenario con mas de dos jugadores: con las alianzas del mapa y con los bandos a mano,
 * se guarda, se carga desde otro mapa, y al reiniciar sigue siendo la misma partida. */
static int prueba_escenario(play_menu *mn, int w, int h)
{
	const char *error = "";
	int mapa, a_mano, k;
	uint64_t una;

	mn->eleccion.aleatorio = 0;
	for (mapa = mn->n_mapas - 1; mapa > 0; mapa--) {
		menu_elige_mapa(mn, mapa);
		menu_lee_previa(mn);
		if (mn->eleccion.del_mapa > 4 && !mn->reparto.sin_enemigos)
			break;
	}
	PIDE(mapa > 0);
	for (a_mano = 0; a_mano < 2; a_mano++) {
		unsigned char antes[EE_SK_TEAMS][EE_SK_TEAMS];
		const ee_alianzas *a = &mn->g->skirmish.alianzas;
		int j, distinta = 0;

		PIDE(menu_salta_a(mn, "inicio", 0) == 0);
		mn->eleccion.aleatorio = 0;
		menu_elige_mapa(mn, mapa);
		mn->eleccion.bandos_a_mano = a_mano;
		for (k = 0; k < EE_SK_TEAMS; k++)
			mn->eleccion.bando[k] = 1 + k % 2;
		PIDE(menu_salta_a(mn, "juego", 10) == 0 && mn->pantalla == MENU_JUEGO);
		PIDE(mn->g->skirmish.n_jugadores == mn->reparto.n && mn->reparto.n > 4);
		for (j = 0; j < mn->reparto.n; j++)
			for (k = 0; k < mn->reparto.n; k++) {
				antes[j][k] = a->relacion[j][k];
				if (a_mano)
					PIDE(j == k || (antes[j][k] == EE_REL_ALIADO) == (j % 2 == k % 2));
				else
					PIDE(j == k || antes[j][k] == mn->reparto.relacion[j][k]);
			}
		una = huella(mn);
		menu_tecla(mn, EE_PLAY_TECLA_F5, w, h);
		PIDE(!mn->g->aviso_error);
		pasos(mn, 10);
		PIDE(menu_salta_a(mn, "inicio", 0) == 0);
		mn->eleccion.bandos_a_mano = !a_mano;
		menu_elige_mapa(mn, 0);
		PIDE(menu_salta_a(mn, "juego", 5) == 0);
		menu_tecla(mn, EE_PLAY_TECLA_F9, w, h);
		pasos(mn, 2);
		PIDE(mn->pantalla == MENU_JUEGO && huella(mn) == una && mn->eleccion.mapa == mapa &&
			mn->eleccion.bandos_a_mano == a_mano && jugadores_del_mapa(mn->g));
		/* y otra vez, ya con el mapa abierto y los bandos de la otra manera */
		mn->g->bandos_a_mano = !a_mano;
		menu_tecla(mn, EE_PLAY_TECLA_F9, w, h);
		PIDE(huella(mn) == una && mn->g->bandos_a_mano == a_mano);
		prepara_escaramuza(mn->g, 1);
		for (j = 0; j < mn->g->skirmish.n_jugadores; j++)
			for (k = 0; k < mn->g->skirmish.n_jugadores; k++)
				distinta |= j != k && antes[j][k] != a->relacion[j][k];
		PIDE(!distinta);
	}
	return 0;
}

int comprueba_partidas(play_menu *mn)
{
	const int w = 800, h = 600;
	char error[256] = "", ruta[EE_GUARDADO_RUTA + 96];
	uint64_t una, seguida;
	int k, cuantas;
	FILE *f;

	PIDE(mn->partidas[0]);
	partidas_lista(mn, 0);
	PIDE(mn->n_guardadas == 0); /* la carpeta de la prueba tiene que estar vacia */
	mn->eleccion.aleatorio = 1;
	mn->eleccion.tamano = 0;
	mn->eleccion.semilla = 5;
	mn->eleccion.ritmo = 2;
	snprintf(mn->eleccion.civ[0], sizeof mn->eleccion.civ[0], "Austria");
	snprintf(mn->eleccion.civ[1], sizeof mn->eleccion.civ[1], "Byzantine Rome");
	PIDE(menu_salta_a(mn, "juego", 60) == 0 && mn->pantalla == MENU_JUEGO);
	/* F5, seguir, F9 y otra vez lo mismo; dos veces, para que la segunda sobrescriba */
	for (k = 0; k < 2; k++) {
		pasos(mn, 25);
		mn->g->center_x = 20.0f + (float)k;
		una = huella(mn);
		menu_tecla(mn, EE_PLAY_TECLA_F5, w, h);
		PIDE(!mn->g->aviso_error);
		pasos(mn, 40);
		seguida = huella(mn);
		PIDE(seguida != una);
		mn->g->center_x = 5.0f;
		menu_tecla(mn, EE_PLAY_TECLA_F9, w, h);
		PIDE(mn->pantalla == MENU_JUEGO && huella(mn) == una &&
			mn->g->center_x == 20.0f + (float)k);
		pasos(mn, 40);
		PIDE(huella(mn) == seguida);
	}
	partidas_lista(mn, 0);
	PIDE(mn->n_guardadas == 1 && mn->guardadas[0].vale);

	/* con nombre desde la pausa y, encima de ella, otra vez con confirmacion */
	for (k = 0; k < 2; k++) {
		menu_tecla(mn, 'p', w, h);
		mn->foco = MENU_ID_GUARDAR;
		menu_tecla(mn, EE_PLAY_TECLA_INTRO, w, h);
		PIDE(mn->pantalla == MENU_GUARDADAS && mn->guardando && menu_textos_caben(mn, 640, 480) == 0);
		if (k) {
			mn->foco = MENU_ID_PARTIDAS;
			menu_tecla(mn, EE_PLAY_TECLA_ABAJO, w, h);
			PIDE(!strcmp(mn->nombre, "\xf1u 1"));
			mn->foco = MENU_ID_GUARDA_YA;
		} else {
			mn->foco = MENU_ID_NOMBRE;
			while (mn->nombre[0])
				menu_tecla(mn, EE_PLAY_TECLA_BORRA, w, h);
			menu_tecla(mn, 0xf1, w, h);
			menu_tecla(mn, 'u', w, h);
			menu_tecla(mn, ' ', w, h);
			menu_tecla(mn, '1', w, h);
		}
		una = huella(mn);
		menu_tecla(mn, EE_PLAY_TECLA_INTRO, w, h);
		if (k) {
			PIDE(mn->pantalla == MENU_CONFIRMA && menu_textos_caben(mn, 640, 480) == 0);
			mn->foco = MENU_ID_ACEPTA;
			menu_tecla(mn, EE_PLAY_TECLA_INTRO, w, h);
		}
		PIDE(mn->pantalla == MENU_JUEGO);
		partidas_lista(mn, 1);
		PIDE(mn->n_guardadas == 1 && !strcmp(mn->guardadas[0].nombre, "\xf1u 1"));
		pasos(mn, 20);
	}

	/* al volver al menu, la automatica; y desde alli se carga la de antes */
	menu_tecla(mn, 'p', w, h);
	mn->foco = MENU_ID_PRINCIPAL;
	menu_tecla(mn, EE_PLAY_TECLA_INTRO, w, h);
	mn->foco = MENU_ID_ACEPTA;
	menu_tecla(mn, EE_PLAY_TECLA_INTRO, w, h);
	PIDE(mn->pantalla == MENU_INICIO && !mn->hay_partida);
	partidas_lista(mn, 0);
	PIDE(mn->n_guardadas == 3);
	mn->eleccion.tamano = 1; /* otro mapa: tiene que volver el suyo */
	mn->eleccion.ritmo = 0;
	memset(mn->eleccion.civ, 0, sizeof mn->eleccion.civ);
	mn->foco = MENU_ID_CARGAR;
	menu_tecla(mn, EE_PLAY_TECLA_INTRO, w, h);
	PIDE(mn->pantalla == MENU_GUARDADAS && !mn->guardando && menu_textos_caben(mn, 640, 480) == 0);
	for (k = 0; k < mn->n_guardadas && strncmp(mn->guardadas[k].fichero, "partida-", 8); k++)
		;
	mn->guardada = k;
	mn->foco = MENU_ID_CARGA_YA;
	menu_tecla(mn, EE_PLAY_TECLA_INTRO, w, h);
	PIDE(mn->pantalla == MENU_CARGANDO);
	pasos(mn, 2);
	PIDE(mn->pantalla == MENU_JUEGO && huella(mn) == una && mn->eleccion.tamano == 0 &&
		mn->eleccion.ritmo == 2);
	PIDE(ee_sk_civ(&mn->g->skirmish, mi_equipo) && !strcmp(mn->eleccion.civ[0], "Austria") &&
		!strcmp(ee_sk_civ(&mn->g->skirmish, 1)->nombre, "Byzantine Rome"));

	/* tres automaticas y no mas */
	for (k = 0; k < 5; k++) {
		mn->auto_hora = 0.0f;
		pasos(mn, 1);
		PIDE(mn->auto_hora > 299.0f);
	}
	partidas_lista(mn, 0);
	cuantas = mn->n_guardadas;
	PIDE(cuantas == 2 + AUTOMATICAS);

	/* una estropeada: se ve, no se carga y la partida sigue igual */
	ruta_de(mn, PARTIDAS_RAPIDA, ruta, sizeof ruta);
	f = fopen(ruta, "r+b");
	PIDE(f && fseek(f, 900, SEEK_SET) == 0 && fputs("rota", f) >= 0 && fclose(f) == 0);
	una = huella(mn);
	menu_tecla(mn, EE_PLAY_TECLA_F9, w, h);
	PIDE(mn->pantalla == MENU_JUEGO && mn->g->aviso_error && huella(mn) == una);
	if (prueba_escenario(mn, w, h) != 0)
		return -1;
	partidas_lista(mn, 0);
	for (k = 0; k < mn->n_guardadas; k++)
		partidas_borra(mn, mn->guardadas[k].fichero);
	partidas_lista(mn, 0);
	PIDE(mn->n_guardadas == 0);
	printf("partidas: guardar, sobrescribir, cargar, automaticas, una estropeada y un escenario: ok\n");
	return 0;
}
