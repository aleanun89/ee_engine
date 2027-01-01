/* SPDX-License-Identifier: GPL-3.0-only */
/* Menus de ee-play. Cada pantalla es una lista de controles que calcula
 * menu_compone: con ella se dibuja, se busca lo que hay bajo el raton y se mueve
 * el foco del teclado. No usa SDL, asi que tambien va en las pruebas sin ventana.
 * Los textos van en latin-1, como los del HUD. */
#define _POSIX_C_SOURCE 200809L
#include "ee-play-ejercito.h"
#include "ee-play-menu.h"
#include "ee-play-gpu.h"
#include "ee-play-niebla.h"
#include "ee-play-sonido.h"
#include "ee-play-escena.h"
#include "ee-play-hud.h"
#include "ee-play-maravillas.h"
#include "ee-play-partidas.h"
#include "ee-play-civs.h"
#include "ee-play-campana.h"
#include "ee-play-misiones.h"
#include "ee-play-diplomacia.h"
#include "ee/economy.h"
#include "ee/ee.h"
#include "ee/ssa.h"

#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

/* El generador de mapas es opcional: sin su cabecera no se ofrecen. */
#if defined(__has_include)
# if __has_include("ee/mapgen.h")
#  include "ee/mapgen.h"
#  define MENU_CON_GENERADOR 1
# endif
#endif

/* ------------------------------------------------------- lo que se elige */

static const int menu_limites[] = { 100, 250, 500, 800, 1500, 3000, 6000, 9000 };
#define MENU_LIMITE_NORMAL 2

static const struct {
	const char *texto;
	float escala; /* la de --rate-scale */
} menu_ritmos[] = {
	{ "Lento (x0.5)", 0.5f * EE_PLAY_RATE_SCALE },
	{ "Normal", EE_PLAY_RATE_SCALE },
	{ "R\xe1pido (x2)", 2.0f * EE_PLAY_RATE_SCALE },
	{ "Muy r\xe1pido (x4)", 4.0f * EE_PLAY_RATE_SCALE }
};
#define MENU_RITMO_NORMAL 1

static const struct {
	const char *texto;
	int por;       /* por cuanto se multiplican las del motor */
	uint32_t fila; /* o las de dbstartingresources.dat, si no es 0 */
} menu_reservas[] = {
	{ "Normales", 1, 0 }, { "Altas (x3)", 3, 0 }, { "Muy altas (x10)", 10, 0 },
	{ "Originales bajas", 1, EE_RESERVAS_NORMAL_BAJA },
	{ "Originales altas", 1, EE_RESERVAS_NORMAL_ALTA },
	{ "Originales torneo", 1, EE_RESERVAS_TORNEO_BAJA },
	{ "Originales combate", 1, EE_RESERVAS_COMBATE }
};

static const char *const menu_rivales[] = { "Activo", "Solo se defiende" };
/* Las de las unidades, por EE_MEJORAS_*. */
static const char *const menu_mejoras[EE_MEJORAS_MODOS] = { "Equilibradas", "Cl\xe1sicas" };

static const struct {
	const char *texto;
	int modo; /* EE_SK_MAPA_* */
} menu_exploraciones[] = {
	{ "Por explorar", EE_SK_MAPA_POR_EXPLORAR },
	{ "Explorado", EE_SK_MAPA_EXPLORADO },
	{ "Todo visible", EE_SK_MAPA_VISIBLE }
};

static const int menu_ventanas[][2] = {
	{ 800, 600 }, { 1100, 760 }, { 1280, 720 }, { 1600, 900 }, { 1920, 1080 }
};

#define CUANTOS(t) ((int)(sizeof (t) / sizeof (t)[0]))

/* Segundos quieto sobre un mapa antes de leerlo: al recorrer la lista con una
 * tecla apretada no se lee cada uno. */
#define MENU_ESPERA_PREVIA 0.12f
/* Lado del mayor mapa aleatorio que se genera solo para ensenarlo: los que pasan
 * tardan demasiado y se generan al empezar. */
#define MENU_LADO_PREVIA 512
/* Bandos entre los que se elige, ademas de ir por libre. */
#define MENU_BANDOS 4
/* Tamano de partida de los mapas aleatorios, si hay tantos. */
#define MENU_TAMANO_NORMAL 2

/* Los limites que admite el nucleo. */
static int cuantos_limites(void)
{
	int n = 0;

	while (n < CUANTOS(menu_limites) && menu_limites[n] <= EE_SK_UNIT_LIMIT_MAX)
		n++;
	return n;
}

int menu_hay_generador(void)
{
#ifdef MENU_CON_GENERADOR
	return 1;
#else
	return 0;
#endif
}

/* Nombre `i` del tamano, bioma o forma; NULL al pasarse. */
static const char *nombre_generador(int id, int i)
{
#ifdef MENU_CON_GENERADOR
	/* el generador da los nombres sin acentos */
	if (id == MENU_ID_FORMA && i == EE_MAPGEN_RIOS)
		return "R\xedos";
	if (id == MENU_ID_FORMA && i == EE_MAPGEN_ARCHIPIELAGO)
		return "Archipi\xe9lago";
	return id == MENU_ID_TAMANO_MAPA ? ee_mapgen_nombre_tamano(i) :
		(id == MENU_ID_BIOMA ? ee_mapgen_nombre_bioma(i) : ee_mapgen_nombre_forma(i));
#else
	(void)id;
	(void)i;
	return NULL;
#endif
}

static int cuantos_generador(int id)
{
	int n = 0;

	while (nombre_generador(id, n))
		n++;
	return n;
}

/* Lado del mapa aleatorio elegido, en celdas. */
static int lado_generador(const menu_eleccion *e)
{
#ifdef MENU_CON_GENERADOR
	return ee_mapgen_lado(e->tamano);
#else
	(void)e;
	return 0;
#endif
}

/* Cuantos jugadores caben en lo elegido, y cuantos van a jugar. */
static int caben_jugadores(const menu_eleccion *e)
{
#ifdef MENU_CON_GENERADOR
	if (e->aleatorio)
		return ee_mapgen_caben(e->tamano, e->forma);
#else
	(void)e;
#endif
	return 2;
}

static int cuantos_jugadores(const menu_eleccion *e)
{
	if (!e->aleatorio)
		return e->del_mapa > 2 ? e->del_mapa : 2;
	return e->aleatorio && e->jugadores > 2 ? e->jugadores : 2;
}

/* Los tipos que aun no se pueden elegir pasan a ser el estandar. */
static void copia_tipos(int destino[EE_SK_TEAMS], const int tipo[EE_SK_TEAMS])
{
	int k;

	for (k = 0; k < EE_SK_TEAMS; k++)
		destino[k] = tipo[k] == EE_CARACTER_AZAR ? tipo[k] : ee_caracter_elige(tipo[k], 0, k);
}

/* 1 si el jugador tiene alguien contra quien jugar. */
static int hay_enemigo(const menu_eleccion *e)
{
	int k, n = cuantos_jugadores(e);

	if (n == 2 || !e->bando[0] || (!e->aleatorio && !e->bandos_a_mano))
		return 1;
	for (k = 1; k < n && e->bando[k] == e->bando[0]; k++)
		;
	return k < n;
}

static int genera_mapa(const menu_eleccion *e, ee_scn *salida)
{
#ifdef MENU_CON_GENERADOR
	ee_mapgen_config config;

	memset(&config, 0, sizeof config);
	config.semilla = e->semilla;
	config.tamano = e->tamano;
	config.bioma = e->bioma;
	config.forma = e->forma;
	config.antiguo = e->antiguo;
	config.jugadores = e->jugadores;
	memcpy(config.bando, e->bando, sizeof config.bando);
	return ee_mapgen_crea(&config, salida);
#else
	(void)e;
	(void)salida;
	return -1;
#endif
}

static int menu_min(int a, int b)
{
	return a < b ? a : b;
}

static int menu_max(int a, int b)
{
	return a > b ? a : b;
}

/* ----------------------------------------------------- juegos y mapas */

/* Los nombres del .ssa y de los ficheros llegan en UTF-8 y el HUD usa latin-1. */
void menu_a_latin1(const char *utf8, char *destino, size_t n)
{
	const unsigned char *s = (const unsigned char *)utf8;
	size_t i = 0;

	while (*s && i + 1 < n) {
		if (*s < 0x80) {
			destino[i++] = (char)*s++;
		} else if ((*s == 0xc2 || *s == 0xc3) && (s[1] & 0xc0) == 0x80) {
			destino[i++] = (char)((*s & 3) << 6 | (s[1] & 0x3f));
			s += 2;
		} else {
			destino[i++] = '?';
			for (s++; (*s & 0xc0) == 0x80;)
				s++;
		}
	}
	destino[i] = '\0';
}

/* "scenarios/een1ve1s_la batalla.scn" -> "La batalla" */
static void nombre_de_mapa(const char *ruta, char *destino, size_t n)
{
	static const char prefijo[] = "een1ve1s_";
	const char *barra = strrchr(ruta, '/');
	size_t largo;

	ruta = barra ? barra + 1 : ruta;
	if (!strncasecmp(ruta, prefijo, sizeof prefijo - 1))
		ruta += sizeof prefijo - 1;
	menu_a_latin1(ruta, destino, n);
	largo = strlen(destino);
	if (largo > 4 && !strcasecmp(destino + largo - 4, ".scn"))
		destino[largo -= 4] = '\0';
	while (largo > 0 && destino[largo - 1] == ' ')
		destino[--largo] = '\0';
	if ((destino[0] >= 'a' && destino[0] <= 'z') || (unsigned char)destino[0] >= 0xe0)
		destino[0] = (char)(destino[0] - 32);
}

static void nombre_de_grupo(const char *archivo, char *destino, size_t n)
{
	static const char *const campanas[][2] = {
		{ "EELearningCampaign.ssa", "Aprendizaje" },
		{ "EETheGreeks.ssa", "Griegos" },
		{ "EETheBritish.ssa", "Ingleses" },
		{ "EETheGermans.ssa", "Alemanes" },
		{ "EETheFuture.ssa", "Futuro" },
		{ "AOCRoman.ssa", "Roma" },
		{ "AOCPacific.ssa", "Pac\xed" "fico" },
		{ "AOCAsian.ssa", "Asia" }
	};
	const char *barra = strrchr(archivo, '/');
	char *punto;
	size_t i;

	archivo = barra ? barra + 1 : archivo;
	for (i = 0; i < sizeof campanas / sizeof campanas[0]; i++)
		if (!strcasecmp(archivo, campanas[i][0])) {
			snprintf(destino, n, "%s", campanas[i][1]);
			return;
		}
	menu_a_latin1(archivo, destino, n);
	punto = strrchr(destino, '.');
	if (punto)
		*punto = '\0';
}

static int acaba_en(const char *texto, const char *final)
{
	size_t a = strlen(texto), b = strlen(final);

	return a >= b && !strcasecmp(texto + a - b, final);
}

static char *une_ruta(const char *carpeta, const char *nombre)
{
	size_t n = strlen(carpeta) + strlen(nombre) + 2;
	char *r = (char *)ee_malloc(n);

	snprintf(r, n, "%s%s%s", carpeta,
		carpeta[0] && carpeta[strlen(carpeta) - 1] == '/' ? "" : "/", nombre);
	return r;
}

static int compara_nombres(const void *a, const void *b)
{
	const char *x = *(char *const *)a, *y = *(char *const *)b;
	int c = strcasecmp(x, y);

	return c ? c : strcmp(x, y);
}

/* Nombres de una carpeta, ordenados: readdir los da en cualquier orden. */
static char **lista_carpeta(const char *carpeta, size_t *n)
{
	DIR *d = opendir(carpeta);
	struct dirent *e;
	char **nombres = NULL;
	size_t capacidad = 0;

	*n = 0;
	if (!d)
		return NULL;
	while ((e = readdir(d)) != NULL) {
		if (e->d_name[0] == '.')
			continue;
		if (*n == capacidad) {
			capacidad = capacidad ? capacidad * 2 : 32;
			nombres = (char **)ee_realloc(nombres, capacidad * sizeof *nombres);
		}
		nombres[(*n)++] = ee_strdup(e->d_name);
	}
	closedir(d);
	if (*n)
		qsort(nombres, *n, sizeof *nombres, compara_nombres);
	return nombres;
}

static void libera_carpeta(char **nombres, size_t n)
{
	while (n > 0)
		free(nombres[--n]);
	free(nombres);
}

/* Ruta de `nombre` en la carpeta, sin distinguir mayusculas, o NULL. */
static char *busca_en(const char *carpeta, const char *nombre)
{
	size_t n, i;
	char **nombres = lista_carpeta(carpeta, &n), *r = NULL;

	for (i = 0; i < n && !r; i++)
		if (!strcasecmp(nombres[i], nombre))
			r = une_ruta(carpeta, nombres[i]);
	libera_carpeta(nombres, n);
	return r;
}

int menu_anade_juego(play_menu *mn, const char *datos)
{
	menu_juego *j;
	ee_economy_db economia;
	ee_ssa archivo;
	ee_techtree_db arbol;
	int con_arbol;
	char error[512];

	if (mn->n_juegos == MENU_JUEGOS)
		return -1;
	memset(&economia, 0, sizeof economia);
	if (carga_economia(datos, &economia, error, sizeof error) != 0) {
		ee_warn("%s", error);
		return -1;
	}
	j = &mn->juegos[mn->n_juegos];
	j->n_epocas = economia.n_epochs;
	if (ee_ssa_open(&archivo, datos) != 0) {
		ee_economy_free(&economia);
		return -1;
	}
	/* en que epocas hay soldados de tierra lo dicen los datos */
	con_arbol = ee_techtree_load(&archivo, &arbol) == 0;
	ee_colores_propios(&j->colores);
	(void)ee_colores_carga(&archivo, &j->colores);
	j->con_tropas = ee_sk_epochs_with_troops(&economia, con_arbol ? &arbol : NULL);
	if (con_arbol)
		ee_techtree_free(&arbol);
	ee_economy_free(&economia);
	/* los datos de la expansion no repiten los modelos del juego base */
	j->base = ee_ssa_find(&archivo, "models/men_citizenone_01.cem") >= 0;
	ee_ssa_close(&archivo);
	j->nombre = j->base ? "Empire Earth" : "The Art of Conquest";
	j->datos = ee_strdup(datos);
	return mn->n_juegos++;
}

static void anade_mapa(play_menu *mn, const char *archivo, const char *ruta, int juego)
{
	menu_mapa *m;

	/* crece de 32 en 32 */
	if (mn->n_mapas % 32 == 0)
		mn->mapas = (menu_mapa *)ee_realloc(mn->mapas,
			((size_t)mn->n_mapas + 32) * sizeof *mn->mapas);
	m = &mn->mapas[mn->n_mapas++];
	memset(m, 0, sizeof *m);
	m->archivo = ee_strdup(archivo);
	m->ruta = ruta ? ee_strdup(ruta) : NULL;
	m->juego = juego;
	nombre_de_mapa(ruta ? ruta : archivo, m->nombre, sizeof m->nombre);
	if (ruta)
		nombre_de_grupo(archivo, m->grupo, sizeof m->grupo);
	else
		snprintf(m->grupo, sizeof m->grupo, "Propio");
}

int menu_anade_mapas(play_menu *mn, const char *archivo, int juego)
{
	ee_ssa ssa;
	uint32_t i;
	int antes = mn->n_mapas;

	if (!acaba_en(archivo, ".ssa")) {
		anade_mapa(mn, archivo, NULL, juego);
		return 1;
	}
	if (ee_ssa_open(&ssa, archivo) != 0)
		return -1;
	for (i = 0; i < ssa.n_entries; i++)
		if (acaba_en(ssa.entries[i].path, ".scn"))
			anade_mapa(mn, archivo, ssa.entries[i].path, juego);
	ee_ssa_close(&ssa);
	return mn->n_mapas - antes;
}

/* La expansion trae una copia de la campana de aprendizaje: no se repite. */
static int campana_repetida(const play_menu *mn, const char *archivo)
{
	const char *barra = strrchr(archivo, '/');
	struct stat nuevo, viejo;
	int i;

	if (stat(archivo, &nuevo) != 0)
		return 0;
	for (i = 0; i < mn->n_mapas; i++) {
		const char *otra = strrchr(mn->mapas[i].archivo, '/');

		if (barra && otra && !strcasecmp(barra, otra) &&
			stat(mn->mapas[i].archivo, &viejo) == 0 && viejo.st_size == nuevo.st_size)
			return 1;
	}
	return 0;
}

/* Mapas de un juego: las campanas y los escenarios sueltos del usuario. */
static void anade_mapas_de(play_menu *mn, int juego)
{
	static const char *const carpetas[2][2] = {
		{ "Campaigns", ".ssa" }, { "Scenarios", ".scn" }
	};
	char *base = ee_strdup(mn->juegos[juego].datos), *barra = strrchr(base, '/');
	int k;

	if (barra)
		*barra = '\0';
	for (k = 0; k < 2; k++) {
		char *carpeta = busca_en(barra ? base : ".", carpetas[k][0]), **nombres;
		size_t n = 0, i;

		nombres = carpeta ? lista_carpeta(carpeta, &n) : NULL;
		for (i = 0; i < n; i++) {
			char *ruta = une_ruta(carpeta, nombres[i]);

			if (acaba_en(ruta, carpetas[k][1]) && !campana_repetida(mn, ruta))
				(void)menu_anade_mapas(mn, ruta, juego);
			free(ruta);
		}
		libera_carpeta(nombres, n);
		free(carpeta);
	}
	free(base);
}

/* data.ssa de `carpeta` o de su Data, o NULL. */
static char *datos_en(const char *carpeta)
{
	char *r = busca_en(carpeta, "data.ssa"), *data;

	if (r)
		return r;
	data = busca_en(carpeta, "Data");
	if (data)
		r = busca_en(data, "data.ssa");
	free(data);
	return r;
}

void menu_prepara(play_menu *mn, play_game *g)
{
	memset(mn, 0, sizeof *mn);
	mn->g = g;
	g->escaramuza = 1;
	g->con_menu = 1;
	mn->plantilla = *g;
	mn->pantalla = MENU_INICIO;
	mn->foco = MENU_ID_ESCARAMUZA;
	red_prepara(&mn->red);
	mn->ancho = g->width;
	mn->alto = g->height;
	mn->raton_x = mn->raton_y = -1;
	mn->eleccion.limite = MENU_LIMITE_NORMAL;
	mn->eleccion.epoca_final = (int)g->epoca_final;
	mn->eleccion.epocas_mapa = 1;
	mn->eleccion.maravillas = g->maravillas;
	mn->eleccion.maravillas_minutos = g->maravillas_minutos;
	mn->eleccion.jugadores = g->jugadores;
	if (g->jugadores > 2)
		mn->eleccion.aleatorio = menu_hay_generador();
	memcpy(mn->eleccion.bando, g->bando, sizeof g->bando);
	memcpy(mn->eleccion.civ, g->civ, sizeof g->civ);
	mn->eleccion.bandos_a_mano = g->bandos_a_mano;
	mn->eleccion.alianzas_libres = g->alianzas_libres;
	mn->eleccion.reglas_extra = g->reglas_extra;
	copia_tipos(mn->eleccion.tipo, g->tipo);
	mn->eleccion.ritmo = MENU_RITMO_NORMAL;
	mn->eleccion.semilla = 1;
	mn->eleccion.dificultad = 1;
	if (cuantos_generador(MENU_ID_TAMANO_MAPA) > MENU_TAMANO_NORMAL)
		mn->eleccion.tamano = MENU_TAMANO_NORMAL;
}

int menu_abre(play_menu *mn, play_game *g, const char *ruta, char *error, size_t n)
{
	char *datos = datos_en(ruta);
	int j;

	menu_prepara(mn, g);
	if (datos) {
		(void)menu_anade_juego(mn, datos);
		free(datos);
	} else {
		size_t cuantos, i;
		char **nombres = lista_carpeta(ruta, &cuantos);

		for (i = 0; i < cuantos; i++) {
			char *carpeta = une_ruta(ruta, nombres[i]);

			datos = datos_en(carpeta);
			if (datos)
				(void)menu_anade_juego(mn, datos);
			free(datos);
			free(carpeta);
		}
		libera_carpeta(nombres, cuantos);
	}
	if (!mn->n_juegos) {
		snprintf(error, n, "no hay ningun data.ssa valido en '%s' ni en su carpeta Data", ruta);
		return -1;
	}
	/* el juego base, primero */
	if (mn->n_juegos == 2 && !mn->juegos[0].base && mn->juegos[1].base) {
		menu_juego otro = mn->juegos[0];

		mn->juegos[0] = mn->juegos[1];
		mn->juegos[1] = otro;
	}
	for (j = 0; j < mn->n_juegos; j++)
		anade_mapas_de(mn, j);
	if (!mn->n_mapas && !menu_hay_generador()) {
		menu_cierra(mn);
		snprintf(error, n, "no hay escenarios en Campaigns ni en Scenarios de '%s'", ruta);
		return -1;
	}
	if (!mn->n_mapas)
		mn->eleccion.aleatorio = 1;
	return 0;
}

static void libera_previa(play_menu *mn)
{
	ee_scn_free(&mn->previa);
	memset(&mn->previa_terreno, 0, sizeof mn->previa_terreno);
	mn->previa_estado = 0;
	free(mn->fondo);
	mn->fondo = NULL;
}

/* Quita la partida y deja `g` como estaba al arrancar. */
void menu_quita_partida(play_menu *mn)
{
	if (mn->g->red)
		red_deja(mn);
	mi_equipo = 0;
	if (mn->hay_partida)
		cierra_partida(mn->g);
	*mn->g = mn->plantilla;
	mn->hay_partida = 0;
	if (!mn->red.r) /* lo hablado en la sala sigue en la partida */
		red_olvida_charla(mn);
	memset(mn->huellas, 0, sizeof mn->huellas);
}

void menu_cierra(play_menu *mn)
{
	int i;

	menu_quita_partida(mn);
	red_deja(mn);
	red_busca(mn, 0);
	partidas_libera(mn);
	civs_cierra();
	misiones_cierra(mn);
	libera_previa(mn);
	for (i = 0; i < mn->n_mapas; i++) {
		free(mn->mapas[i].archivo);
		free(mn->mapas[i].ruta);
	}
	free(mn->mapas);
	for (i = 0; i < mn->n_juegos; i++)
		free(mn->juegos[i].datos);
	memset(mn, 0, sizeof *mn);
}

/* ------------------------------------------------------------- eleccion */

/* Juego con el que se puede abrir un mapa aleatorio del bioma: el primero o, si es de
 * la expansion, el que la trae. -1 si no esta. */
static int juego_de_bioma(const play_menu *mn, int bioma)
{
#ifdef MENU_CON_GENERADOR
	int j;

	if (ee_mapgen_bioma_expansion(bioma)) {
		for (j = 0; j < mn->n_juegos; j++)
			if (!mn->juegos[j].base)
				return j;
		return -1;
	}
#endif
	(void)mn;
	(void)bioma;
	return 0;
}

int menu_juego_elegido(const play_menu *mn)
{
	if (mn->eleccion.aleatorio)
		return menu_max(juego_de_bioma(mn, mn->eleccion.bioma), 0);
	return !mn->n_mapas ? 0 : mn->mapas[mn->eleccion.mapa].juego;
}

static int epocas_elegibles(const play_menu *mn)
{
	unsigned n = mn->juegos[menu_juego_elegido(mn)].n_epocas;

	return n > EE_ECONOMY_EPOCHS - 1 ? EE_ECONOMY_EPOCHS - 1 : (n ? (int)n : 1);
}

/* 1 si cada uno empieza en la epoca que le da el escenario. */
static int epocas_del_mapa(const menu_eleccion *e)
{
	return e->epocas_mapa && !e->aleatorio;
}

/* La primera de las que puede ser la final. */
static int epoca_menor(const menu_eleccion *e)
{
	return epocas_del_mapa(e) ? 0 : e->epoca;
}

/* Como play_game.epoca_partida. */
static int epoca_elegida(const menu_eleccion *e)
{
	return epocas_del_mapa(e) ? EE_ESCENARIO_EPOCA : e->epoca;
}

/* La final no puede ir antes que la inicial, ni pasar de las que hay. */
static void ajusta_epoca_final(play_menu *mn)
{
	menu_eleccion *e = &mn->eleccion;

	if (e->epoca_final)
		e->epoca_final = menu_max(menu_min(e->epoca_final, epocas_elegibles(mn)), epoca_menor(e) + 1);
}

/* Cambia lo elegido: la ficha hay que volver a leerla. */
static void cambia_mapa(play_menu *mn)
{
	mn->previa_estado = 0;
	mn->previa_espera = MENU_ESPERA_PREVIA;
	mn->error[0] = '\0';
	mn->eleccion.del_mapa = 0;
	mn->eleccion.jugadores = menu_max(menu_min(mn->eleccion.jugadores,
		caben_jugadores(&mn->eleccion)), 2);
	/* la expansion tiene una epoca mas que el juego base */
	mn->eleccion.epoca = menu_min(mn->eleccion.epoca, epocas_elegibles(mn) - 1);
	ajusta_epoca_final(mn);
}

void menu_elige_mapa(play_menu *mn, int mapa)
{
	mapa = menu_max(menu_min(mapa, mn->n_mapas - 1), 0);
	if (mapa == mn->eleccion.mapa)
		return;
	mn->eleccion.mapa = mapa;
	cambia_mapa(mn);
}

int menu_busca_mapa(play_menu *mn, const char *texto)
{
	size_t n = strlen(texto);
	int i;

	for (i = 0; i < mn->n_mapas; i++) {
		const char *s = mn->mapas[i].nombre;

		while (*s && strncasecmp(s, texto, n))
			s++;
		if (*s) {
			mn->eleccion.aleatorio = 0;
			menu_elige_mapa(mn, i);
			return 0;
		}
	}
	return -1;
}

const char *menu_nombre_elegido(const play_menu *mn)
{
	return mn->eleccion.aleatorio || !mn->n_mapas ? "Mapa aleatorio" :
		mn->mapas[mn->eleccion.mapa].nombre;
}

/* Escenario elegido, leido o generado. */
int menu_abre_elegido(const play_menu *mn, ee_scn *escenario, char *error, size_t n)
{
	const menu_mapa *m;

	memset(escenario, 0, sizeof *escenario);
	if (mn->eleccion.aleatorio) {
		if (genera_mapa(&mn->eleccion, escenario) == 0)
			return 0;
		snprintf(error, n, "no se pudo generar el mapa");
		return -1;
	}
	if (!mn->n_mapas) {
		snprintf(error, n, "no hay ningun mapa");
		return -1;
	}
	m = &mn->mapas[mn->eleccion.mapa];
	return lee_escenario(m->archivo, m->ruta, escenario, error, n);
}

int menu_ruta_mapa(const play_menu *mn, int mapa, char *ruta, size_t n)
{
	const menu_mapa *m = &mn->mapas[mapa];
	char *datos = ee_strdup(mn->juegos[m->juego].datos), *barra = strrchr(datos, '/');
	int rc;

	datos[barra ? barra - datos : 0] = '\0';
	rc = ee_guardado_ruta(datos, m->archivo, ruta, n);
	free(datos);
	return rc;
}

int menu_cabecera_elegida(const play_menu *mn, ee_guardado_cabecera *c)
{
	const menu_eleccion *e = &mn->eleccion;
	const menu_mapa *mapa;
	char *nombre;

	memset(c, 0, sizeof *c);
	c->juego = !mn->juegos[menu_juego_elegido(mn)].base;
	c->jugadores = cuantos_jugadores(e);
	if (e->aleatorio) {
		c->origen = EE_GUARDADO_ALEATORIO;
		c->aleatorio.semilla = e->semilla;
		c->aleatorio.tamano = e->tamano;
		c->aleatorio.bioma = e->bioma;
		c->aleatorio.forma = e->forma;
		c->aleatorio.antiguo = e->antiguo;
		c->aleatorio.jugadores = c->jugadores;
	} else {
		mapa = &mn->mapas[e->mapa];
		if (!mn->n_mapas || menu_ruta_mapa(mn, e->mapa, c->archivo, sizeof c->archivo) != 0 ||
			(size_t)snprintf(c->entrada, sizeof c->entrada, "%s", mapa->ruta ? mapa->ruta : "") >=
				sizeof c->entrada)
			return -1;
		if (!e->bandos_a_mano || c->jugadores <= 2)
			c->bando[0] = EE_ESCENARIO_BANDOS;
	}
	nombre = ee_latin1_to_utf8(menu_nombre_elegido(mn), strlen(menu_nombre_elegido(mn)));
	snprintf(c->mapa, sizeof c->mapa, "%s", nombre);
	free(nombre);
	c->epoca_partida = epoca_elegida(e);
	c->epoca_final = e->epoca_final;
	c->maravillas = e->maravillas;
	c->maravillas_minutos = e->maravillas_minutos;
	c->limite_unidades = menu_limites[e->limite];
	c->rate_scale = menu_ritmos[e->ritmo].escala;
	c->reservas_por = menu_reservas[e->reservas].por;
	c->reservas_fila = menu_reservas[e->reservas].fila;
	c->rival_inactivo = e->rival;
	c->exploracion = menu_exploraciones[e->exploracion].modo;
	return 0;
}

/* 1 si la partida de un escenario se empezo con los bandos puestos a mano. */
static int con_bandos_a_mano(const ee_guardado_cabecera *c)
{
	return c->origen == EE_GUARDADO_ARCHIVO && c->jugadores > 2 &&
		c->bando[0] != EE_ESCENARIO_BANDOS;
}

/* Lo que no este en las tablas del menu se queda como estaba: solo se vera distinto al
 * preparar otra partida. */
int menu_elige_guardada(play_menu *mn, const ee_guardado_cabecera *c)
{
	menu_eleccion nueva = mn->eleccion;
	char ruta[EE_GUARDADO_RUTA];
	int i, juego;

	for (juego = 0; juego < mn->n_juegos && mn->juegos[juego].base == c->juego; juego++)
		;
	if (juego == mn->n_juegos)
		return -1;
	nueva.aleatorio = c->origen == EE_GUARDADO_ALEATORIO;
	if (nueva.aleatorio) {
		if (!menu_hay_generador() || juego_de_bioma(mn, c->aleatorio.bioma) != juego)
			return -1;
		nueva.semilla = c->aleatorio.semilla;
		nueva.tamano = c->aleatorio.tamano;
		nueva.bioma = c->aleatorio.bioma;
		nueva.forma = c->aleatorio.forma;
		nueva.antiguo = c->aleatorio.antiguo;
		nueva.jugadores = c->jugadores > 2 ? c->jugadores : 2;
		memcpy(nueva.bando, c->bando, sizeof nueva.bando);
	} else {
		for (i = 0; i < mn->n_mapas; i++)
			if (mn->mapas[i].juego == juego &&
				!strcasecmp(mn->mapas[i].ruta ? mn->mapas[i].ruta : "", c->entrada) &&
				menu_ruta_mapa(mn, i, ruta, sizeof ruta) == 0 && !strcasecmp(ruta, c->archivo))
				break;
		if (i == mn->n_mapas)
			return -1;
		nueva.mapa = i;
		nueva.bandos_a_mano = con_bandos_a_mano(c);
		if (nueva.bandos_a_mano)
			memcpy(nueva.bando, c->bando, sizeof nueva.bando);
	}
	nueva.con_guion = c->campana;
	if (c->campana) {
		(void)misiones_abre(mn);
		if (nueva.aleatorio || misiones_busca(mn, nueva.mapa, &nueva.campana, &nueva.mision) != 0)
			return -1;
		nueva.dificultad = c->dificultad;
		/* lo demas lo pone el escenario: queda como estaba para la siguiente escaramuza */
		mn->eleccion = nueva;
		cambia_mapa(mn);
		return 0;
	}
	copia_tipos(nueva.tipo, c->tipo);
	nueva.epocas_mapa = c->epoca_partida == EE_ESCENARIO_EPOCA;
	if (!nueva.epocas_mapa)
		nueva.epoca = c->epoca_partida;
	nueva.epoca_final = c->epoca_final;
	nueva.maravillas = c->maravillas;
	nueva.maravillas_minutos = c->maravillas_minutos;
	nueva.rival = c->rival_inactivo;
	for (i = 0; i < cuantos_limites(); i++)
		if (menu_limites[i] == c->limite_unidades)
			nueva.limite = i;
	for (i = 0; i < CUANTOS(menu_ritmos); i++)
		if (menu_ritmos[i].escala == c->rate_scale)
			nueva.ritmo = i;
	for (i = 0; i < CUANTOS(menu_reservas); i++)
		if (menu_reservas[i].por == c->reservas_por && menu_reservas[i].fila == c->reservas_fila)
			nueva.reservas = i;
	for (i = 0; i < CUANTOS(menu_exploraciones); i++)
		if (menu_exploraciones[i].modo == c->exploracion)
			nueva.exploracion = i;
	mn->eleccion = nueva;
	cambia_mapa(mn);
	return 0;
}

void menu_lee_previa(play_menu *mn)
{
	char error[512];
	size_t i, n;

	if (mn->previa_estado)
		return;
	libera_previa(mn);
	if (mn->eleccion.aleatorio && lado_generador(&mn->eleccion) > MENU_LADO_PREVIA) {
		mn->previa_estado = 2;
		return;
	}
	mn->previa_estado = -1;
	if (menu_abre_elegido(mn, &mn->previa, error, sizeof error) != 0 ||
		ee_scn_get_terrain(&mn->previa, &mn->previa_terreno) != 0) {
		snprintf(mn->error, sizeof mn->error, "Este mapa no se puede leer");
		return;
	}
	n = ((size_t)mn->previa_terreno.width + 1) * ((size_t)mn->previa_terreno.height + 1);
	for (i = 0; i < n; i++) {
		float z = ee_scn_vertex_height(&mn->previa_terreno, i);

		if (!i || z < mn->previa_min_z)
			mn->previa_min_z = z;
		if (!i || z > mn->previa_max_z)
			mn->previa_max_z = z;
	}
	mn->previa_estado = 1;
	if (!mn->eleccion.aleatorio && ee_escenario_reparte(&mn->previa, EE_SK_TEAMS, &mn->reparto) == 0)
		mn->eleccion.del_mapa = mn->reparto.n;
}

/* ------------------------------------------------------------- pantallas */

static void va_a(play_menu *mn, int pantalla, int foco)
{
	play_game *g = mn->g;

	if (mn->pantalla == MENU_MISION && pantalla != MENU_MISION)
		misiones_calla(mn);
	mn->pantalla = pantalla;
	mn->foco = foco;
	mn->raton_control = MENU_ID_NINGUNO;
	mn->arrastra_barra = 0;
	if (pantalla != MENU_JUEGO) {
		/* lo que estaba a medias con el raton no sigue al volver */
		g->raton_dentro = 0;
		g->raton_pulsado = 0;
		g->arrastra_minimapa = 0;
		g->traza_muro = 0;
		g->recuadro = EE_PLAY_RECUADRO_NO;
	}
}

static void va_a_inicio(play_menu *mn)
{
	menu_quita_partida(mn);
	if (mn->eleccion.antiguo) {
		/* era de la partida cargada: las nuevas, con el reparto de ahora */
		mn->eleccion.antiguo = 0;
		cambia_mapa(mn);
	}
	va_a(mn, MENU_INICIO, MENU_ID_ESCARAMUZA);
}

static void reinicia_partida(play_menu *mn)
{
	play_game *g = mn->g;

	prepara_escaramuza(g, 1);
	reinicia(g);
	g->modo_construccion = 0;
	g->modo_poblar = 0;
	g->modo_marcha = 0;
	g->modo_investigacion = 0;
	ejercito_cierra(g);
	g->investigacion_pagina = g->investigacion_grupo = 0;
	g->aviso[0] = '\0';
	g->aviso_ms = 0;
	mn->auto_hora = PARTIDAS_CADA;
	g->width = mn->ancho;
	g->height = mn->alto;
	camara_inicial(g);
	va_a(mn, MENU_JUEGO, MENU_ID_NINGUNO);
}

/* La partida que se va a abrir es la mision elegida. */
static void pon_mision(const play_menu *mn, play_game *g)
{
	g->mision = mn->eleccion.mision + 1;
	g->dificultad = mn->eleccion.dificultad;
	g->mision_archivo = mn->mapas[mn->eleccion.mapa].archivo;
}

/* Abre la mision elegida; lo que no dice su escenario va como al arrancar. */
static void empieza_mision(play_menu *mn)
{
	const menu_juego *juego = &mn->juegos[menu_juego_elegido(mn)];
	play_game *g = mn->g;
	ee_scn escenario;
	char error[512] = "";
	int rc;

	menu_quita_partida(mn);
	g->assets_path = juego->datos;
	if (!juego->base && mn->juegos[0].base)
		g->also_path = mn->juegos[0].datos;
	pon_mision(mn, g);
	g->width = mn->ancho;
	g->height = mn->alto;
	rc = menu_abre_elegido(mn, &escenario, error, sizeof error);
	if (rc == 0) {
		rc = carga_partida(g, &escenario, menu_nombre_elegido(mn), error, sizeof error);
		mn->hay_partida = 1;
	}
	if (rc != 0) {
		ee_warn("%s", error);
		menu_quita_partida(mn);
		va_a(mn, MENU_CAMPANAS, MENU_ID_MISIONES);
		snprintf(mn->error, sizeof mn->error, "No se ha podido abrir esta misi\xf3n");
		return;
	}
	mn->auto_hora = PARTIDAS_CADA;
	va_a(mn, MENU_JUEGO, MENU_ID_NINGUNO);
}

int menu_monta_partida(play_menu *mn, ee_scn *escenario, const ee_guardado_cabecera *c,
		char *error, size_t n)
{
	const menu_juego *juego = &mn->juegos[menu_juego_elegido(mn)];
	play_game *g = mn->g;

	menu_quita_partida(mn);
	g->assets_path = juego->datos;
	if (!juego->base && mn->juegos[0].base)
		g->also_path = mn->juegos[0].datos;
	g->epoca_partida = (unsigned)c->epoca_partida;
	g->epoca_final = (unsigned)c->epoca_final;
	g->maravillas = c->maravillas;
	g->maravillas_minutos = c->maravillas_minutos;
	g->limite_unidades = c->limite_unidades;
	g->rate_scale = c->rate_scale;
	g->reservas_por = c->reservas_por;
	g->reservas_fila = c->reservas_fila;
	g->rival_inactivo = c->rival_inactivo;
	g->jugadores = c->jugadores;
	memcpy(g->bando, c->bando, sizeof g->bando);
	g->bandos_a_mano = con_bandos_a_mano(c);
	if (c->bando[0] == EE_ESCENARIO_BANDOS)
		g->bando[0] = 0;
	memcpy(g->tipo, c->tipo, sizeof g->tipo);
	g->giro = c->aleatorio.semilla;
	if (c->campana)
		pon_mision(mn, g);
	niebla_elige(c->exploracion);
	if (mn->red.cargando)
		red_pon_partida(mn, g);
	g->width = mn->ancho;
	g->height = mn->alto;
	mn->hay_partida = 1;
	return carga_partida(g, escenario, menu_nombre_elegido(mn), error, n);
}

/* Carga lo elegido. Si no se puede, vuelve a la configuracion con el motivo. */
static void empieza_partida(play_menu *mn)
{
	const menu_eleccion *e = &mn->eleccion;
	const menu_juego *juego = &mn->juegos[menu_juego_elegido(mn)];
	play_game *g = mn->g;
	ee_scn escenario;
	char error[512] = "";
	int rc;

	if (e->con_guion) {
		empieza_mision(mn);
		return;
	}
	menu_quita_partida(mn);
	if (!e->aleatorio)
		menu_lee_previa(mn); /* dice cuantos juegan */
	g->assets_path = juego->datos;
	if (!juego->base && mn->juegos[0].base)
		g->also_path = mn->juegos[0].datos;
	g->epoca_partida = (unsigned)epoca_elegida(e);
	g->epoca_final = (unsigned)e->epoca_final;
	g->maravillas = e->maravillas;
	g->maravillas_minutos = e->maravillas_minutos;
	g->limite_unidades = menu_limites[e->limite];
	g->rate_scale = menu_ritmos[e->ritmo].escala;
	g->reservas_por = menu_reservas[e->reservas].por;
	g->reservas_fila = menu_reservas[e->reservas].fila;
	g->rival_inactivo = e->rival;
	g->jugadores = cuantos_jugadores(e);
	if (g->jugadores > 2)
		memcpy(g->bando, e->bando, sizeof g->bando);
	else
		memset(g->bando, 0, sizeof g->bando);
	g->bandos_a_mano = !e->aleatorio && e->bandos_a_mano;
	memcpy(g->tipo, e->tipo, sizeof g->tipo);
	memcpy(g->civ, e->civ, sizeof g->civ);
	g->alianzas_libres = e->alianzas_libres;
	g->avisos_vistos = 0;
	g->civs_carpeta = civs_donde(mn);
	g->civ_azar = (uint32_t)time(NULL);
	g->giro = e->aleatorio ? e->semilla : 0;
	g->mejoras_modo = e->mejoras;
	g->reglas_extra = e->reglas_extra;
	niebla_elige(menu_exploraciones[e->exploracion].modo);
	g->width = mn->ancho;
	g->height = mn->alto;
	rc = menu_abre_elegido(mn, &escenario, error, sizeof error);
	if (rc == 0) {
		rc = carga_partida(g, &escenario, menu_nombre_elegido(mn), error, sizeof error);
		mn->hay_partida = 1;
	}
	if (rc != 0) {
		ee_warn("%s", error);
		menu_quita_partida(mn);
		snprintf(mn->error, sizeof mn->error, "No se ha podido abrir este mapa");
		va_a(mn, MENU_PARTIDA, mn->eleccion.aleatorio ? MENU_ID_TAMANO_MAPA : MENU_ID_LISTA);
		return;
	}
	civs_anuncia(g);
	mn->auto_hora = PARTIDAS_CADA;
	va_a(mn, MENU_JUEGO, MENU_ID_NINGUNO);
}

static void vuelve_a_la_red(play_menu *mn, int foco);

/* La de la sala. Si no se puede, se dice a los demas y se sale. */
static void monta_la_de_la_red(play_menu *mn)
{
	char error[512] = "";

	if (red_monta(mn, error, sizeof error) == 0)
		return;
	ee_warn("%s", error);
	snprintf(mn->red.por_que, sizeof mn->red.por_que, "%s", ee_red_motivo_propio(EE_RED_NO_CARGA));
	vuelve_a_la_red(mn, MENU_ID_RED_CREA);
}

/* ---------------------------------------------------- partidas guardadas */

/* La fila elegida de la lista de partidas; NULL en la nueva o si no hay ninguna. */
static const menu_guardada *guardada_elegida(const play_menu *mn)
{
	int i = mn->guardada - mn->guardando;

	return i >= 0 && i < mn->n_guardadas ? &mn->guardadas[i] : NULL;
}

static void elige_guardada(play_menu *mn, int fila)
{
	const menu_guardada *p;

	mn->guardada = menu_max(menu_min(fila, mn->n_guardadas + mn->guardando - 1), 0);
	mn->error[0] = '\0';
	if (!mn->guardando)
		return;
	mn->nombre_propuesto = 1;
	p = guardada_elegida(mn);
	if (p)
		snprintf(mn->nombre, sizeof mn->nombre, "%.40s", p->nombre);
	else
		snprintf(mn->nombre, sizeof mn->nombre, "%.30s, %d min", menu_nombre_elegido(mn),
			(int)(mn->g->skirmish.time / 60.0f));
}

static void abre_guardadas(play_menu *mn, int guardando)
{
	mn->guardadas_desde = mn->pantalla;
	mn->guardando = guardando;
	mn->primera_guardada = 0;
	partidas_lista(mn, guardando);
	elige_guardada(mn, 0);
	va_a(mn, MENU_GUARDADAS, guardando ? MENU_ID_NOMBRE : MENU_ID_PARTIDAS);
}

static void avisa_partida(play_menu *mn, const char *texto, int es_error)
{
	play_game *g = mn->g;

	snprintf(g->aviso, sizeof g->aviso, "%s", texto);
	g->aviso_error = es_error;
	g->aviso_ms = EE_PLAY_AVISO_MS;
}

static void guarda_ya(play_menu *mn)
{
	const menu_guardada *p = guardada_elegida(mn);
	char error[256];

	if (partidas_guarda(mn, p ? p->fichero : NULL, mn->nombre, error, sizeof error) != 0) {
		va_a(mn, MENU_GUARDADAS, MENU_ID_GUARDA_YA);
		snprintf(mn->error, sizeof mn->error, "%.150s", error);
		return;
	}
	avisa_partida(mn, "Partida guardada", 0);
	va_a(mn, MENU_JUEGO, MENU_ID_NINGUNO);
}

/* Pasa por la pantalla de carga, que da tiempo a ver el aviso. */
static void carga_ya(play_menu *mn, const char *fichero, const char *nombre, int desde)
{
	snprintf(mn->carga_fichero, sizeof mn->carga_fichero, "%s", fichero);
	snprintf(mn->carga_nombre, sizeof mn->carga_nombre, "%s", nombre);
	mn->carga_desde = desde;
	mn->carga_espera = 0;
	mn->error[0] = '\0';
	va_a(mn, MENU_CARGANDO, MENU_ID_NINGUNO);
}

static void termina_carga(play_menu *mn)
{
	char error[256] = "", fichero[sizeof mn->carga_fichero], texto[160];

	memcpy(fichero, mn->carga_fichero, sizeof fichero);
	mn->carga_fichero[0] = '\0';
	if (partidas_carga(mn, fichero, 0, error, sizeof error) == 0) {
		va_a(mn, MENU_JUEGO, MENU_ID_NINGUNO);
		return;
	}
	ee_warn("%s", error);
	snprintf(texto, sizeof texto, "No se ha podido cargar: %.120s", error);
	if (mn->carga_desde == MENU_JUEGO && mn->hay_partida) {
		avisa_partida(mn, texto, 1);
		va_a(mn, MENU_JUEGO, MENU_ID_NINGUNO);
		return;
	}
	if (!mn->hay_partida)
		mn->guardadas_desde = MENU_INICIO;
	if (mn->carga_desde == MENU_JUEGO) {
		mn->guardando = 0;
		partidas_lista(mn, 0);
		elige_guardada(mn, 0);
	}
	va_a(mn, MENU_GUARDADAS, MENU_ID_PARTIDAS);
	snprintf(mn->error, sizeof mn->error, "%s", texto);
}

/* F5 y F9: sin menus de por medio. */
static void guarda_rapida(play_menu *mn)
{
	char error[256], texto[160];

	if (!mn->partidas[0]) {
		avisa_partida(mn, "No hay carpeta donde guardar", 1);
	} else if (partidas_guarda(mn, PARTIDAS_RAPIDA, "R\xe1pida", error, sizeof error) != 0) {
		snprintf(texto, sizeof texto, "No se ha podido guardar: %.120s", error);
		avisa_partida(mn, texto, 1);
	} else {
		avisa_partida(mn, "Partida guardada (F9 la carga)", 0);
	}
}

static void carga_rapida(play_menu *mn)
{
	char error[256] = "", texto[160];
	int rc;

	if (!mn->partidas[0]) {
		avisa_partida(mn, "No hay carpeta de partidas", 1);
		return;
	}
	rc = partidas_carga(mn, PARTIDAS_RAPIDA, 1, error, sizeof error);
	if (rc > 0) {
		carga_ya(mn, PARTIDAS_RAPIDA, "R\xe1pida", MENU_JUEGO);
	} else if (rc == 0) {
		va_a(mn, MENU_JUEGO, MENU_ID_NINGUNO); /* suelta el raton */
		avisa_partida(mn, "Partida cargada", 0);
	} else {
		snprintf(texto, sizeof texto, "No se ha podido cargar: %.120s", error);
		avisa_partida(mn, texto, 1);
	}
}

static void pide_confirmar(play_menu *mn, int accion)
{
	mn->confirma_desde = mn->pantalla;
	mn->confirma_accion = accion;
	va_a(mn, MENU_CONFIRMA, MENU_ID_CANCELA);
}

static int gira(int v, int paso, int n)
{
	return n > 0 ? (v + paso + n) % n : 0;
}

/* Minutos que hay que aguantar con las maravillas. */
static int gira_cuenta(int minutos, int paso)
{
	static const int cuentas[] = { 2, 5, 10, 15, 20, 30, 45, 60 };
	int k = 0;

	/* desde la orden de arranque puede venir otra: se parte de la siguiente */
	while (k < CUANTOS(cuentas) - 1 && cuentas[k] < (minutos ? minutos : EE_SK_MARAVILLAS_MINUTOS))
		k++;
	return cuentas[gira(k, paso, CUANTOS(cuentas))];
}

/* El tipo siguiente que se pueda elegir; detras del ultimo, "Al azar". */
static int gira_tipo(int tipo, int paso)
{
	do
		tipo = gira(tipo, paso, EE_CARACTER_AZAR + 1);
	while (tipo != EE_CARACTER_AZAR && !ee_caracter_de(tipo)->disponible);
	return tipo;
}

/* La diplomacia para la partida, desde el juego o desde la pausa. */
static void abre_diplomacia(play_menu *mn)
{
	int k, foco = MENU_ID_VOLVER;

	for (k = mn->g->skirmish.n_jugadores - 1; k >= 0; k--)
		if (k != mi_equipo && mn->g->skirmish.alianzas.propuesta[k][mi_equipo])
			foco = MENU_ID_DIP_A + k; /* lo que espera respuesta */
	mn->dip_desde = mn->pantalla;
	mn->dip_nota[0] = '\0';
	va_a(mn, MENU_DIPLOMACIA, foco);
}

/* Las reglas extra, en el orden en que salen: para anadir otra, su bit y una fila. */
static const struct {
	unsigned bit;
	const char *nombre, *explica;
} menu_reglas[] = {
	{ EE_SK_REGLA_ARMAS, "Portaaviones con armas",
		"Cuatro huecos por barco, y cada arma se paga: ca\xf1\xf3n, antia\xe9reo o lanzatorpedos." }
};

/* Pasa al valor siguiente (`paso` 1) o al anterior (-1) de un selector. */
static void cambia_uno(play_menu *mn, int id, int paso)
{
	menu_eleccion *e = &mn->eleccion;
	int i;

	sonido_clic();
	if (id >= MENU_ID_TIPO && id < MENU_ID_TIPO + EE_SK_TEAMS) {
		e->tipo[id - MENU_ID_TIPO] = gira_tipo(e->tipo[id - MENU_ID_TIPO], paso);
		return;
	}
	if (id >= MENU_ID_BANDO && id < MENU_ID_BANDO + EE_SK_TEAMS) {
		e->bando[id - MENU_ID_BANDO] = gira(e->bando[id - MENU_ID_BANDO], paso, MENU_BANDOS + 1);
		if (e->aleatorio)
			cambia_mapa(mn); /* los aliados salen juntos */
		return;
	}
	if (id >= MENU_ID_CIV && id < MENU_ID_CIV + EE_SK_TEAMS) {
		civs_gira(mn, e->civ[id - MENU_ID_CIV], paso);
		return;
	}
	if (id >= MENU_ID_SALA_COLOR && id < MENU_ID_SALA_FIN) {
		int k = (id - MENU_ID_SALA_COLOR) % EE_SK_TEAMS;

		if (id < MENU_ID_SALA_QUIEN)
			red_gira_color(mn, k, paso);
		else if (id < MENU_ID_SALA_CIV)
			red_gira_quien(mn, k, paso);
		else if (id < MENU_ID_SALA_BANDO)
			red_gira_civ(mn, k, paso);
		else
			red_gira_bando(mn, k, paso);
		return;
	}
	if (id >= MENU_ID_REGLA && id < MENU_ID_REGLA + CUANTOS(menu_reglas)) {
		e->reglas_extra ^= menu_reglas[id - MENU_ID_REGLA].bit;
		return;
	}
	switch (id) {
	case MENU_ID_ALIANZAS: e->alianzas_libres = !e->alianzas_libres; break;
	case MENU_ID_BANDOS_MAPA: e->bandos_a_mano = !e->bandos_a_mano; break;
	case MENU_ID_RECURSO: mn->dip_recurso = gira(mn->dip_recurso, paso, 5); break;
	case MENU_ID_CANTIDAD: mn->dip_cantidad = gira(mn->dip_cantidad, paso, DIP_CANTIDADES); break;
	case MENU_ID_CUANTOS:
		e->jugadores = 2 + gira(cuantos_jugadores(e) - 2, paso, caben_jugadores(e) - 1);
		cambia_mapa(mn);
		break;
	case MENU_ID_ORIGEN:
		if (mn->n_mapas) {
			e->aleatorio = !e->aleatorio;
			cambia_mapa(mn);
		}
		break;
	case MENU_ID_TAMANO_MAPA:
		e->tamano = gira(e->tamano, paso, cuantos_generador(id));
		cambia_mapa(mn);
		break;
	case MENU_ID_BIOMA:
		/* los de la expansion solo salen si esta; el primero es del juego base */
		do
			e->bioma = gira(e->bioma, paso, cuantos_generador(id));
		while (juego_de_bioma(mn, e->bioma) < 0);
		cambia_mapa(mn);
		break;
	case MENU_ID_FORMA:
		e->forma = gira(e->forma, paso, cuantos_generador(id));
		cambia_mapa(mn);
		break;
	case MENU_ID_SEMILLA:
		e->semilla = (uint32_t)gira((int)(e->semilla % 1000000u), paso, 1000000);
		cambia_mapa(mn);
		break;
	case MENU_ID_EPOCA:
		/* en un escenario, delante de todas va la de cada uno */
		i = gira(e->aleatorio ? e->epoca : epocas_del_mapa(e) ? 0 : e->epoca + 1, paso,
			epocas_elegibles(mn) + !e->aleatorio);
		if (!e->aleatorio) {
			e->epocas_mapa = !i;
			i = i ? i - 1 : 0;
		}
		e->epoca = i;
		ajusta_epoca_final(mn);
		break;
	case MENU_ID_EPOCA_FINAL:
		/* sin limite y, detras, de la inicial a la ultima */
		i = gira(e->epoca_final ? e->epoca_final - epoca_menor(e) : 0, paso,
			epocas_elegibles(mn) - epoca_menor(e) + 1);
		e->epoca_final = i ? epoca_menor(e) + i : 0;
		break;
	case MENU_ID_MARAVILLAS:
		e->maravillas = gira(e->maravillas, paso, EE_SK_MARAVILLAS_META + 1);
		break;
	case MENU_ID_CUENTA: e->maravillas_minutos = gira_cuenta(e->maravillas_minutos, paso); break;
	case MENU_ID_LIMITE: e->limite = gira(e->limite, paso, cuantos_limites()); break;
	case MENU_ID_RITMO: e->ritmo = gira(e->ritmo, paso, CUANTOS(menu_ritmos)); break;
	case MENU_ID_RESERVAS: e->reservas = gira(e->reservas, paso, CUANTOS(menu_reservas)); break;
	case MENU_ID_RIVAL: e->rival = !e->rival; break;
	case MENU_ID_EXPLORACION:
		e->exploracion = gira(e->exploracion, paso, CUANTOS(menu_exploraciones));
		break;
	case MENU_ID_MEJORAS: e->mejoras = gira(e->mejoras, paso, EE_MEJORAS_MODOS); break;
	case MENU_ID_SOMBRAS:
	case MENU_ID_SUAVIZADO:
		/* valen para esta partida y para las siguientes */
		if (id == MENU_ID_SOMBRAS)
			mn->plantilla.con_sombras = !mn->plantilla.con_sombras;
		else
			mn->plantilla.con_suavizado = !mn->plantilla.con_suavizado;
		mn->g->con_sombras = mn->plantilla.con_sombras;
		mn->g->con_suavizado = mn->plantilla.con_suavizado;
		escena_opciones(mn->g->con_sombras, mn->g->con_suavizado);
		break;
	case MENU_ID_VOLUMEN: sonido_cambia_volumen(SONIDO_GENERAL, paso); break;
	case MENU_ID_EFECTOS: sonido_cambia_volumen(SONIDO_EFECTOS, paso); break;
	case MENU_ID_MUSICA: sonido_cambia_volumen(SONIDO_MUSICA, paso); break;
	case MENU_ID_BORDES: bordes_pide(gira(bordes_modo(), paso, BORDES_MODOS)); break;
	case MENU_ID_FICHAS: fichas_pide(gira(fichas_modo(), paso, FICHAS_MODOS)); break;
	case MENU_ID_DIBUJO:
		dibujo_pide(dibujo_pedido() == DIBUJO_SOFTWARE ? DIBUJO_AUTO : DIBUJO_SOFTWARE);
		break;
	case MENU_ID_PANTALLA: pantalla_pide(gira(pantalla_modo(), paso, PANTALLAS)); break;
	case MENU_ID_VENTANA:
		pantalla_pide(PANTALLA_VENTANA);
		for (i = 0; i < CUANTOS(menu_ventanas); i++)
			if (menu_ventanas[i][0] == mn->ancho && menu_ventanas[i][1] == mn->alto)
				break;
		/* desde un tamano que no esta en la tabla se entra por un extremo */
		if (i == CUANTOS(menu_ventanas))
			i = paso > 0 ? 0 : i - 1;
		else
			i = gira(i, paso, CUANTOS(menu_ventanas));
		mn->pide_ancho = menu_ventanas[i][0];
		mn->pide_alto = menu_ventanas[i][1];
		break;
	default: break;
	}
}

static void cambia_valor(play_menu *mn, int id, int paso)
{
	if (id == MENU_ID_CAMPANA) {
		sonido_clic();
		if (misiones_campanas(mn))
			misiones_elige_campana(mn, gira(mn->eleccion.campana, paso, misiones_campanas(mn)));
		mn->primera_mision = 0;
		return;
	}
	if (id == MENU_ID_DIFICULTAD) {
		sonido_clic();
		mn->eleccion.dificultad = gira(mn->eleccion.dificultad, paso, MISIONES_DIFICULTADES);
		return;
	}
	int jugadores = mn->eleccion.jugadores;

	cambia_uno(mn, id, paso);
	if (mn->pantalla != MENU_SALA ||
		(id != MENU_ID_CUANTOS && id != MENU_ID_ALIANZAS && id != MENU_ID_BANDOS_MAPA))
		return;
	red_manda_opciones(mn);
	if (mn->red.por_que[0]) /* no caben: se queda como estaba */
		mn->eleccion.jugadores = jugadores;
}

/* Sale de la sala, o deja de intentar entrar, y vuelve a la lista de partidas. */
static void vuelve_a_la_red(play_menu *mn, int foco)
{
	char por_que[sizeof mn->red.por_que];

	memcpy(por_que, mn->red.por_que, sizeof por_que);
	red_deja(mn);
	red_busca(mn, 1);
	if (por_que[0])
		memcpy(mn->red.por_que, por_que, sizeof por_que);
	va_a(mn, MENU_RED, foco);
}

/* El de la fila elegida de la lista pasa a ser la direccion. */
static void elige_de_la_red(play_menu *mn, int fila)
{
	const ee_red_partida *lista;
	int n = (int)red_partidas(mn, &lista);

	mn->red.elegida = menu_max(menu_min(fila, n - 1), 0);
	if (!n)
		return;
	if (lista[mn->red.elegida].puerto == EE_RED_PUERTO)
		snprintf(mn->red.direccion, sizeof mn->red.direccion, "%s", lista[mn->red.elegida].ip);
	else
		snprintf(mn->red.direccion, sizeof mn->red.direccion, "%s:%d", lista[mn->red.elegida].ip,
			lista[mn->red.elegida].puerto);
}

/* Los botones de las pantallas de la red. 0 si no es uno de ellos. */
static int activa_red(play_menu *mn, int id)
{
	const ee_red_sala *s = red_sala(mn);
	int yo = mn->red.r ? ee_red_yo(mn->red.r) : -1;

	if (id >= MENU_ID_SALA_QUIEN && id < MENU_ID_SALA_CIV) {
		int k = id - MENU_ID_SALA_QUIEN;

		if (s && s->sitio[k].tipo == EE_RED_PERSONA) {
			mn->expulsa = k;
			if (k != yo && ee_red_anfitrion(mn->red.r))
				pide_confirmar(mn, MENU_ID_SALA_EXPULSA);
		} else {
			red_gira_quien(mn, k, 1);
		}
		return 1;
	}
	switch (id) {
	case MENU_ID_MULTI:
		mn->eleccion.con_guion = 0;
		mn->red.por_que[0] = '\0';
		mn->red.relay_puesto = 0;
		red_busca(mn, 1);
		va_a(mn, MENU_RED, mn->red.nombre[0] ? MENU_ID_RED_CREA : MENU_ID_RED_NOMBRE);
		return 1;
	case MENU_ID_RED_CREA:
	case MENU_ID_RED_INTERNET:
		mn->red.por_internet = id == MENU_ID_RED_INTERNET || mn->red.solo_internet;
		mn->red.prepara = RED_CREA;
		mn->error[0] = '\0';
		va_a(mn, MENU_PARTIDA, mn->eleccion.aleatorio ? MENU_ID_TAMANO_MAPA : MENU_ID_LISTA);
		return 1;
	case MENU_ID_RED_LISTA:
	case MENU_ID_RED_ENTRA:
	case MENU_ID_RED_DIRECCION:
		if (red_pon_relay(mn))
			return 1;
		if (red_entra(mn) == 0) {
			red_busca(mn, 0);
			va_a(mn, MENU_SALA, MENU_ID_SALA_LISTO);
		}
		return 1;
	case MENU_ID_RED_CHAT:
		red_dice(mn);
		return 1;
	case MENU_ID_RED_PARA:
		if (mn->red.r) {
			ee_red_pausa(mn->red.r, ee_red_parada(mn->red.r) < 0);
			va_a(mn, MENU_JUEGO, MENU_ID_NINGUNO);
		}
		return 1;
	case MENU_ID_RED_SOLO:
		va_a(mn, MENU_JUEGO, MENU_ID_NINGUNO);
		return 1;
	case MENU_ID_SALA_LISTO:
		if (s && yo >= 0)
			ee_red_pon_listo(mn->red.r, !s->sitio[yo].listo);
		return 1;
	case MENU_ID_SALA_EMPIEZA:
		(void)red_lanza(mn);
		return 1;
	case MENU_ID_SALA_OPCIONES:
		mn->antes = mn->eleccion;
		mn->red.prepara = RED_CAMBIA;
		mn->error[0] = '\0';
		va_a(mn, MENU_PARTIDA, mn->eleccion.aleatorio ? MENU_ID_TAMANO_MAPA : MENU_ID_LISTA);
		return 1;
	case MENU_ID_LISTA:
	case MENU_ID_EMPEZAR:
		if (!mn->red.prepara)
			return 0;
		if (mn->previa_estado < 0)
			return 1;
		if (mn->red.prepara == RED_CAMBIA) {
			red_manda_opciones(mn);
			if (mn->red.por_que[0]) {
				snprintf(mn->error, sizeof mn->error, "%s", mn->red.por_que);
				return 1;
			}
		} else {
			if (red_crea(mn) != 0) {
				snprintf(mn->error, sizeof mn->error, "%s", mn->red.por_que);
				mn->red.prepara = RED_CREA;
				return 1;
			}
			red_busca(mn, 0);
		}
		mn->red.prepara = RED_NO;
		va_a(mn, MENU_SALA, MENU_ID_SALA_EMPIEZA);
		return 1;
	case MENU_ID_VOLVER:
		if (mn->pantalla == MENU_RED) {
			red_busca(mn, 0);
			va_a(mn, MENU_INICIO, MENU_ID_MULTI);
		} else if (mn->pantalla == MENU_SALA) {
			mn->red.por_que[0] = '\0';
			vuelve_a_la_red(mn, MENU_ID_RED_CREA);
		} else if (mn->pantalla == MENU_PARTIDA && mn->red.prepara == RED_CREA) {
			mn->red.prepara = RED_NO;
			va_a(mn, MENU_RED, MENU_ID_RED_CREA);
		} else if (mn->pantalla == MENU_PARTIDA && mn->red.prepara == RED_CAMBIA) {
			mn->red.prepara = RED_NO;
			mn->eleccion = mn->antes;
			mn->previa_estado = 0;
			va_a(mn, MENU_SALA, MENU_ID_SALA_OPCIONES);
		} else {
			return 0;
		}
		return 1;
	case MENU_ID_ACEPTA:
		if (mn->confirma_accion != MENU_ID_SALA_EXPULSA)
			return 0;
		if (mn->red.r)
			ee_red_expulsa(mn->red.r, mn->expulsa);
		va_a(mn, MENU_SALA, MENU_ID_SALA_EMPIEZA);
		return 1;
	default: return 0;
	}
}

/* Las campanas, con la mision elegida o la primera sin superar. */
static void abre_campanas(play_menu *mn)
{
	int antes = mn->pantalla;

	menu_quita_partida(mn);
	if (!misiones_abre(mn))
		return;
	mn->eleccion.con_guion = 1;
	if (antes == MENU_INICIO)
		misiones_elige_campana(mn, menu_min(mn->eleccion.campana, misiones_campanas(mn) - 1));
	else
		misiones_elige(mn, mn->eleccion.campana, mn->eleccion.mision);
	va_a(mn, MENU_CAMPANAS, MENU_ID_MISIONES);
}

/* Su historia y sus instrucciones, con su voz, antes de empezarla. */
static void abre_mision(play_menu *mn)
{
	menu_quita_partida(mn);
	if (misiones_presenta(mn, 1) != 0) {
		va_a(mn, MENU_CAMPANAS, MENU_ID_MISIONES);
		snprintf(mn->error, sizeof mn->error, "No se puede leer esta misi\xf3n");
		return;
	}
	va_a(mn, MENU_MISION, MENU_ID_EMPEZAR);
}

static void activa(play_menu *mn, int id)
{
	const menu_guardada *p;

	sonido_clic();
	if (activa_red(mn, id))
		return;
	if (id >= MENU_ID_DIP_A && id < MENU_ID_DIP_B + EE_SK_TEAMS) {
		int cual = id >= MENU_ID_DIP_B;

		dip_pulsa(mn->g, id - (cual ? MENU_ID_DIP_B : MENU_ID_DIP_A), cual, mn->dip_nota,
			sizeof mn->dip_nota);
		return;
	}
	if (id >= MENU_ID_DIP_ENVIA && id < MENU_ID_DIP_ENVIA + EE_SK_TEAMS) {
		dip_envia(mn->g, id - MENU_ID_DIP_ENVIA, mn->dip_recurso, mn->dip_cantidad, mn->dip_nota,
			sizeof mn->dip_nota);
		return;
	}
	switch (id) {
	case MENU_ID_CAMPANAS:
		abre_campanas(mn);
		break;
	case MENU_ID_MISIONES:
	case MENU_ID_MISION:
		if (mn->previa_estado >= 0)
			abre_mision(mn);
		break;
	case MENU_ID_SIGUIENTE:
		if (misiones_siguiente(mn) == 0)
			abre_mision(mn);
		else
			abre_campanas(mn);
		break;
	case MENU_ID_ESCUCHA:
		misiones_voz(mn);
		break;
	case MENU_ID_OBJETIVOS:
		va_a(mn, MENU_JUEGO, MENU_ID_NINGUNO);
		campana_abre_objetivos(mn->g);
		break;
	case MENU_ID_ESCARAMUZA:
		mn->eleccion.con_guion = 0;
		va_a(mn, MENU_PARTIDA, mn->eleccion.aleatorio ? MENU_ID_TAMANO_MAPA : MENU_ID_LISTA);
		break;
	case MENU_ID_CIVS:
		if (civs_abre(mn) == 0)
			va_a(mn, MENU_CIVS, MENU_ID_NINGUNO);
		break;
	case MENU_ID_JUGADORES:
		(void)civs_abre(mn); /* las propias pueden haber cambiado */
		if (!mn->eleccion.aleatorio)
			menu_lee_previa(mn);
		va_a(mn, MENU_JUGADORES, mn->eleccion.aleatorio ? MENU_ID_CUANTOS : MENU_ID_TIPO + 1);
		break;
	case MENU_ID_REGLAS: va_a(mn, MENU_REGLAS, MENU_ID_REGLA); break;
	case MENU_ID_OPCIONES:
		mn->opciones_desde = mn->pantalla;
		va_a(mn, MENU_OPCIONES, MENU_ID_DIBUJO);
		break;
	case MENU_ID_SALIR:
		if (mn->pantalla == MENU_PAUSA)
			pide_confirmar(mn, MENU_ID_SALIR);
		else
			mn->salir = 1;
		break;
	case MENU_ID_VOLVER:
		if (mn->pantalla == MENU_CAMPANAS)
			va_a(mn, MENU_INICIO, MENU_ID_CAMPANAS);
		else if (mn->pantalla == MENU_MISION)
			abre_campanas(mn);
		else if (mn->pantalla == MENU_OPCIONES)
			va_a(mn, mn->opciones_desde, MENU_ID_OPCIONES);
		else if (mn->pantalla == MENU_JUGADORES)
			va_a(mn, MENU_PARTIDA, MENU_ID_JUGADORES);
		else if (mn->pantalla == MENU_REGLAS)
			va_a(mn, MENU_PARTIDA, MENU_ID_REGLAS);
		else if (mn->pantalla == MENU_DIPLOMACIA)
			va_a(mn, mn->dip_desde, mn->dip_desde == MENU_PAUSA ? MENU_ID_DIPLOMACIA :
				MENU_ID_NINGUNO);
		else if (mn->pantalla == MENU_GUARDADAS)
			va_a(mn, mn->guardadas_desde, mn->guardando ? MENU_ID_GUARDAR : MENU_ID_CARGAR);
		else
			va_a(mn, MENU_INICIO, MENU_ID_ESCARAMUZA);
		break;
	case MENU_ID_LISTA:
	case MENU_ID_EMPEZAR:
		if (mn->previa_estado < 0 || (mn->pantalla != MENU_MISION && !hay_enemigo(&mn->eleccion)))
			break;
		mn->error[0] = '\0';
		mn->carga_espera = 0;
		va_a(mn, MENU_CARGANDO, MENU_ID_NINGUNO);
		break;
	case MENU_ID_OTRA_SEMILLA:
		/* congruencial de 32 bits: la misma serie en 32 y 64 bits */
		mn->eleccion.semilla = (mn->eleccion.semilla * 1664525u + 1013904223u) % 1000000u;
		cambia_mapa(mn);
		break;
	case MENU_ID_DIPLOMACIA:
		abre_diplomacia(mn);
		break;
	case MENU_ID_CONTINUAR:
		va_a(mn, MENU_JUEGO, MENU_ID_NINGUNO);
		break;
	case MENU_ID_REINICIAR:
		if (mn->pantalla == MENU_FIN)
			reinicia_partida(mn);
		else
			pide_confirmar(mn, MENU_ID_REINICIAR);
		break;
	case MENU_ID_PRINCIPAL:
		if (mn->pantalla == MENU_FIN)
			va_a_inicio(mn);
		else
			pide_confirmar(mn, MENU_ID_PRINCIPAL);
		break;
	case MENU_ID_GUARDAR:
	case MENU_ID_CARGAR:
		abre_guardadas(mn, id == MENU_ID_GUARDAR);
		break;
	case MENU_ID_PARTIDAS:
	case MENU_ID_NOMBRE:
	case MENU_ID_GUARDA_YA:
	case MENU_ID_CARGA_YA:
		p = guardada_elegida(mn);
		if (mn->guardando) {
			if (p)
				pide_confirmar(mn, MENU_ID_GUARDA_YA);
			else
				guarda_ya(mn);
		} else if (p && p->vale) {
			if (mn->hay_partida)
				pide_confirmar(mn, MENU_ID_CARGA_YA);
			else
				carga_ya(mn, p->fichero, p->nombre, MENU_GUARDADAS);
		}
		break;
	case MENU_ID_BORRA:
		if (guardada_elegida(mn))
			pide_confirmar(mn, MENU_ID_BORRA);
		break;
	case MENU_ID_CANCELA:
		va_a(mn, mn->confirma_desde, mn->confirma_accion);
		break;
	case MENU_ID_ACEPTA:
		p = guardada_elegida(mn);
		if (mn->confirma_accion == MENU_ID_REINICIAR) {
			reinicia_partida(mn);
		} else if (mn->confirma_accion == MENU_ID_PRINCIPAL) {
			partidas_automatica(mn);
			va_a_inicio(mn);
		} else if (mn->confirma_accion == MENU_ID_GUARDA_YA) {
			guarda_ya(mn);
		} else if (mn->confirma_accion == MENU_ID_CARGA_YA) {
			carga_ya(mn, p->fichero, p->nombre, MENU_GUARDADAS);
		} else if (mn->confirma_accion == MENU_ID_BORRA) {
			partidas_borra(mn, p->fichero);
			partidas_lista(mn, mn->guardando);
			elige_guardada(mn, mn->guardada);
			va_a(mn, MENU_GUARDADAS, MENU_ID_PARTIDAS);
		} else {
			mn->salir = 1; /* al cerrarse se guarda sola */
		}
		break;
	default:
		cambia_valor(mn, id, 1);
		break;
	}
}

/* ------------------------------------------------------------- geometria */

static int menu_u(const menu_geo *geo, int v)
{
	return (v * geo->escala + 50) / 100;
}

/* Altura de la mayuscula del texto normal y del pequeno. */
static int menu_cuerpo(const menu_geo *geo)
{
	return menu_max(menu_u(geo, 10), 8);
}

static int menu_menor(const menu_geo *geo)
{
	return menu_max(menu_u(geo, 9), 7);
}

static menu_control *pon(menu_geo *geo, int id, int tipo, const char *texto, int x, int y, int w,
		int h)
{
	menu_control *c = &geo->control[geo->n++];

	c->id = id;
	c->tipo = tipo;
	c->texto = texto;
	c->zona.x = x;
	c->zona.y = y;
	c->zona.w = w;
	c->zona.h = h;
	c->activo = 1;
	return c;
}

/* Rellena el valor de un selector. */
static void pon_valor(const play_menu *mn, menu_control *c)
{
	const menu_eleccion *e = &mn->eleccion;
	const char *t = "";

	if (c->id >= MENU_ID_TIPO && c->id < MENU_ID_TIPO + EE_SK_TEAMS) {
		int tipo = e->tipo[c->id - MENU_ID_TIPO];

		snprintf(c->valor, sizeof c->valor, "%s", c->id == MENU_ID_TIPO ? "T\xfa" :
			tipo == EE_CARACTER_AZAR ? "Al azar" : ee_caracter_de(tipo)->nombre);
		return;
	}
	if (c->id >= MENU_ID_BANDO && c->id < MENU_ID_BANDO + EE_SK_TEAMS) {
		int k = c->id - MENU_ID_BANDO, bando = e->bando[k];

		if (!e->aleatorio && !e->bandos_a_mano)
			snprintf(c->valor, sizeof c->valor, "%s", !k ? "T\xfa" :
				mn->reparto.relacion[0][k] == EE_REL_ALIADO ? "Aliado" : "Enemigo");
		else if (bando)
			snprintf(c->valor, sizeof c->valor, "%d", bando);
		else
			snprintf(c->valor, sizeof c->valor, "Ninguno");
		return;
	}
	if (c->id >= MENU_ID_CIV && c->id < MENU_ID_CIV + EE_SK_TEAMS) {
		civs_titulo(mn, e->civ[c->id - MENU_ID_CIV], c->valor, sizeof c->valor);
		return;
	}
	if (c->id >= MENU_ID_SALA_CIV && c->id < MENU_ID_SALA_BANDO) {
		red_texto_civ(mn, c->id - MENU_ID_SALA_CIV, c->valor, sizeof c->valor);
		return;
	}
	if (c->id >= MENU_ID_SALA_BANDO && c->id < MENU_ID_SALA_FIN) {
		red_texto_bando(mn, c->id - MENU_ID_SALA_BANDO, c->valor, sizeof c->valor);
		return;
	}
	if (c->id >= MENU_ID_REGLA && c->id < MENU_ID_REGLA + CUANTOS(menu_reglas)) {
		snprintf(c->valor, sizeof c->valor, "%s", e->reglas_extra &
			menu_reglas[c->id - MENU_ID_REGLA].bit ? "S\xed" : "No");
		return;
	}
	switch (c->id) {
	case MENU_ID_CUANTOS:
		snprintf(c->valor, sizeof c->valor, "%d", cuantos_jugadores(e));
		return;
	case MENU_ID_ALIANZAS: t = e->alianzas_libres ? "Libres" : "Fijas"; break;
	case MENU_ID_BANDOS_MAPA: t = e->bandos_a_mano ? "A mano" : "Los del mapa"; break;
	case MENU_ID_RECURSO:
		dip_recurso(mn->g, mn->dip_recurso, c->valor, sizeof c->valor);
		return;
	case MENU_ID_CANTIDAD: t = dip_cantidad(mn->dip_cantidad); break;
	case MENU_ID_ORIGEN: t = e->aleatorio ? "Aleatorio" : "Escenario"; break;
	case MENU_ID_TAMANO_MAPA: t = nombre_generador(c->id, e->tamano); break;
	case MENU_ID_BIOMA: t = nombre_generador(c->id, e->bioma); break;
	case MENU_ID_FORMA: t = nombre_generador(c->id, e->forma); break;
	case MENU_ID_SEMILLA:
		snprintf(c->valor, sizeof c->valor, "%lu", (unsigned long)e->semilla);
		return;
	case MENU_ID_EPOCA:
		if (epocas_del_mapa(e)) {
			t = "La de cada uno";
			break;
		}
		snprintf(c->valor, sizeof c->valor, "%d. %s", e->epoca + 1,
			hud_etiqueta(ee_economy_epoch_name((unsigned)e->epoca)));
		return;
	case MENU_ID_EPOCA_FINAL:
		if (e->epoca_final)
			snprintf(c->valor, sizeof c->valor, "%d. %s", e->epoca_final,
				hud_etiqueta(ee_economy_epoch_name((unsigned)e->epoca_final - 1)));
		else
			snprintf(c->valor, sizeof c->valor, "Sin l\xedmite");
		return;
	case MENU_ID_MARAVILLAS:
		if (e->maravillas)
			snprintf(c->valor, sizeof c->valor, "Se gana con %d", e->maravillas);
		else
			snprintf(c->valor, sizeof c->valor, "No dan la victoria");
		return;
	case MENU_ID_CUENTA:
		snprintf(c->valor, sizeof c->valor, "%d minutos", e->maravillas_minutos ?
			e->maravillas_minutos : EE_SK_MARAVILLAS_MINUTOS);
		return;
	case MENU_ID_LIMITE:
		snprintf(c->valor, sizeof c->valor, "%d", menu_limites[e->limite]);
		return;
	case MENU_ID_RITMO: t = menu_ritmos[e->ritmo].texto; break;
	case MENU_ID_RESERVAS: t = menu_reservas[e->reservas].texto; break;
	case MENU_ID_RIVAL: t = menu_rivales[e->rival]; break;
	case MENU_ID_EXPLORACION: t = menu_exploraciones[e->exploracion].texto; break;
	case MENU_ID_MEJORAS: t = menu_mejoras[e->mejoras]; break;
	case MENU_ID_SOMBRAS: t = mn->plantilla.con_sombras ? "S\xed" : "No"; break;
	case MENU_ID_SUAVIZADO: t = mn->plantilla.con_suavizado ? "S\xed" : "No"; break;
	case MENU_ID_VOLUMEN:
		sonido_texto_volumen(SONIDO_GENERAL, c->valor, sizeof c->valor);
		return;
	case MENU_ID_EFECTOS:
		sonido_texto_volumen(SONIDO_EFECTOS, c->valor, sizeof c->valor);
		return;
	case MENU_ID_MUSICA:
		sonido_texto_volumen(SONIDO_MUSICA, c->valor, sizeof c->valor);
		return;
	case MENU_ID_DIBUJO: t = dibujo_texto(); break;
	case MENU_ID_CAMPANA: t = misiones_nombre_campana(mn, e->campana); break;
	case MENU_ID_DIFICULTAD: t = misiones_dificultad(e->dificultad); break;
	case MENU_ID_BORDES: {
		static const char *const texto[BORDES_MODOS] = { "Nada", "Lento", "Normal", "R\xe1pido" };

		t = texto[bordes_modo()];
		break;
	}
	case MENU_ID_FICHAS:
		t = fichas_modo() == FICHAS_CON_ALT ? "Con Alt" :
			fichas_modo() == FICHAS_SIEMPRE ? "Siempre" : "Nunca";
		break;
	case MENU_ID_PANTALLA:
		t = pantalla_modo() == PANTALLA_COMPLETA ? "Completa" :
			pantalla_modo() == PANTALLA_SIN_BORDES ? "Sin bordes" : "Ventana";
		break;
	case MENU_ID_VENTANA:
		snprintf(c->valor, sizeof c->valor, "%d x %d", mn->ancho, mn->alto);
		return;
	default: break;
	}
	snprintf(c->valor, sizeof c->valor, "%s", t ? hud_etiqueta(t) : "");
}

/* Alto de la grafica, de la cabecera de la tabla y de cada jugador en la pantalla del final. */
#define FIN_GRAFICA 130
#define FIN_CABECERA 32
#define FIN_FILA 21

/* Cuadro centrado con sitio para `alto` pixeles bajo el titulo. */
static int hay_campanas(const play_menu *mn)
{
	int i;

	for (i = 0; i < mn->n_mapas && !mn->mapas[i].ruta; i++)
		;
	return i < mn->n_mapas;
}

/* Los que cuentan en el final: en una mision, sin el del mundo, que es el ultimo. */
static int jugadores_del_final(const play_game *g)
{
	return g->skirmish.n_jugadores - (ee_sk_mundo(&g->skirmish) >= 0);
}

static int compone_dialogo(menu_geo *geo, int w, int h, int ancho, int alto)
{
	hud_zona *p = &geo->panel;

	p->w = menu_u(geo, ancho);
	p->h = menu_u(geo, 62) + alto + menu_u(geo, 20);
	p->x = (w - p->w) / 2;
	p->y = (h - p->h) / 2;
	geo->titulo_x = p->x + menu_u(geo, 22);
	geo->titulo_y = p->y + menu_u(geo, 24);
	geo->titulo_alto = menu_u(geo, 17);
	return p->y + menu_u(geo, 62);
}

/* Filas de la lista de la pantalla, la elegida y la primera que se ve. */
static int lista_total(const play_menu *mn)
{
	const ee_red_partida *lista;

	return mn->pantalla == MENU_GUARDADAS ? mn->n_guardadas + mn->guardando :
		mn->pantalla == MENU_CAMPANAS ? misiones_cuantas(mn, mn->eleccion.campana) :
		mn->pantalla == MENU_RED ? (int)red_partidas(mn, &lista) : mn->n_mapas;
}

static int lista_elegida(const play_menu *mn)
{
	return mn->pantalla == MENU_GUARDADAS ? mn->guardada : mn->pantalla == MENU_CAMPANAS ?
		mn->eleccion.mision : mn->pantalla == MENU_RED ? mn->red.elegida :
		mn->eleccion.mapa;
}

static int *lista_primera(play_menu *mn)
{
	return mn->pantalla == MENU_GUARDADAS ? &mn->primera_guardada :
		mn->pantalla == MENU_CAMPANAS ? &mn->primera_mision :
		mn->pantalla == MENU_RED ? &mn->red.primera : &mn->primera;
}

static void lista_elige(play_menu *mn, int fila)
{
	if (mn->pantalla == MENU_GUARDADAS)
		elige_guardada(mn, fila);
	else if (mn->pantalla == MENU_RED)
		elige_de_la_red(mn, fila);
	else if (mn->pantalla == MENU_CAMPANAS)
		misiones_elige(mn, mn->eleccion.campana, fila);
	else
		menu_elige_mapa(mn, fila);
}

/* Una lista con su barra, desde `y` hasta `fondo`. */
static void compone_lista(const play_menu *mn, menu_geo *geo, int id, int x, int y, int w, int fondo)
{
	hud_zona *l = &geo->lista;
	int pad = menu_u(geo, 4), total = lista_total(mn);
	int primera = mn->pantalla == MENU_GUARDADAS ? mn->primera_guardada :
		mn->pantalla == MENU_CAMPANAS ? mn->primera_mision :
		mn->pantalla == MENU_RED ? mn->red.primera : mn->primera;

	geo->fila = menu_u(geo, 24);
	geo->filas = menu_max((fondo - y - 2 * pad) / geo->fila, 1);
	l->x = x;
	l->y = y;
	l->w = w;
	l->h = geo->filas * geo->fila + 2 * pad;
	primera = menu_max(menu_min(primera, total - geo->filas), 0);
	geo->primera = primera;
	if (total > geo->filas) {
		geo->barra.w = menu_max(menu_u(geo, 8), 6);
		geo->barra.x = l->x + l->w - geo->barra.w - pad;
		geo->barra.y = l->y + pad;
		geo->barra.h = l->h - 2 * pad;
		geo->pulgar = geo->barra;
		geo->pulgar.h = menu_max(geo->barra.h * geo->filas / total, menu_u(geo, 20));
		geo->pulgar.y += (geo->barra.h - geo->pulgar.h) * primera / (total - geo->filas);
	}
	(void)pon(geo, id, MENU_LISTA, "Mapa", l->x, l->y, l->w, l->h);
}

static void compone_guardadas(const play_menu *mn, int w, int h, menu_geo *geo)
{
	int margen = menu_u(geo, 24), alto = menu_u(geo, 34);
	int bw = menu_min(w - 2 * margen, menu_u(geo, 960));
	int bh = menu_min(h - 2 * margen, menu_u(geo, 660));
	int bx = (w - bw) / 2, by = (h - bh) / 2, pie = by + bh - menu_u(geo, 62);
	int fondo = pie - menu_u(geo, 34), boton = menu_u(geo, 38);
	const menu_guardada *p = guardada_elegida(mn);
	menu_control *c;

	geo->titulo_x = bx;
	geo->titulo_y = by + menu_u(geo, 4);
	geo->titulo_alto = menu_u(geo, 20);
	geo->nota.x = bx;
	geo->nota.y = fondo + menu_u(geo, 4);
	geo->nota.w = bw;
	geo->nota.h = menu_u(geo, 24);
	if (mn->guardando)
		fondo -= menu_u(geo, 44);
	compone_lista(mn, geo, MENU_ID_PARTIDAS, bx, by + menu_u(geo, 44), bw, fondo);
	if (mn->guardando)
		(void)pon(geo, MENU_ID_NOMBRE, MENU_TEXTO, "Nombre", bx, fondo + menu_u(geo, 8), bw, alto);
	(void)pon(geo, MENU_ID_VOLVER, MENU_BOTON, "Volver", bx, pie, menu_u(geo, 130), boton);
	pon(geo, MENU_ID_BORRA, MENU_BOTON, "Borrar", bx + menu_u(geo, 140), pie, menu_u(geo, 130),
		boton)->activo = p != NULL;
	c = pon(geo, mn->guardando ? MENU_ID_GUARDA_YA : MENU_ID_CARGA_YA, MENU_BOTON,
		mn->guardando ? "Guardar" : "Cargar", bx + bw - menu_u(geo, 200), pie, menu_u(geo, 200),
		boton);
	c->principal = 1;
	c->activo = mn->guardando || (p && p->vale);
}

static const char *const nombre[EE_SK_TEAMS] = { "Jugador 1", "Jugador 2", "Jugador 3",
	"Jugador 4", "Jugador 5", "Jugador 6", "Jugador 7", "Jugador 8", "Jugador 9", "Jugador 10",
	"Jugador 11", "Jugador 12" };

/* Alto de cada fila con `n` jugadores: con mas de ocho se juntan para caber en la ventana
 * mas pequena. */
static int paso_jugadores(int n, int normal, int junto)
{
	return n > 8 ? junto : normal;
}

/* Lo que se puede mandar y una fila por cada uno de los demas: como estamos y que hacer. */
static void compone_diplomacia(const play_menu *mn, int w, int h, menu_geo *geo)
{
	static char nombres[EE_SK_TEAMS][40];
	const play_game *g = mn->g;
	int n = g->skirmish.n_jugadores, paso = menu_u(geo, paso_jugadores(n, 40, 31)), k, i;
	int alto = paso - menu_u(geo, paso_jugadores(n, 6, 4));
	int y = compone_dialogo(geo, w, h, 760, n * paso + menu_u(geo, 92)), x = geo->titulo_x;
	int ancho = geo->panel.w - 2 * menu_u(geo, 22), hueco = menu_u(geo, 8);
	int boton = menu_u(geo, 148), envia = menu_u(geo, 96), mitad = (ancho - hueco) / 2;
	int fila = ancho - menu_u(geo, 28) - 2 * boton - envia - 3 * hueco;

	for (k = 0; k < n; k++) {
		menu_control *c;
		int bx = x + ancho - envia - 2 * (boton + hueco);

		if (k == mi_equipo)
			continue;
		c = pon(geo, MENU_ID_DIP + k, MENU_ROTULO, nombres[k], x + menu_u(geo, 28), y, fila, alto);

		nombre_de_jugador(g, k, nombres[k], sizeof nombres[k]);
		c->activo = 0;
		dip_relacion(g, k, c->valor, sizeof c->valor);
		for (i = 0; i < 2; i++, bx += boton + hueco) {
			int activo;
			const char *texto = dip_boton(g, k, i, &activo);

			pon(geo, (i ? MENU_ID_DIP_B : MENU_ID_DIP_A) + k, MENU_BOTON, texto, bx, y, boton,
				alto)->activo = activo;
		}
		pon(geo, MENU_ID_DIP_ENVIA + k, MENU_BOTON, "Enviar", bx, y, envia, alto)->activo =
			dip_puede_enviar(g, k, mn->dip_recurso, mn->dip_cantidad);
		y += paso;
	}
	(void)pon(geo, MENU_ID_RECURSO, MENU_SELECTOR, "Enviar", x, y, mitad, alto);
	(void)pon(geo, MENU_ID_CANTIDAD, MENU_SELECTOR, "Cantidad", x + ancho - mitad, y, mitad, alto);
	y += paso;
	geo->nota.x = x;
	geo->nota.y = y;
	geo->nota.w = ancho;
	geo->nota.h = menu_u(geo, 40);
	(void)pon(geo, MENU_ID_VOLVER, MENU_BOTON, mn->dip_desde == MENU_PAUSA ? "Volver" :
		"Seguir jugando", x, geo->panel.y + geo->panel.h - menu_u(geo, 20) - menu_u(geo, 38), ancho,
		menu_u(geo, 38));
}

/* Una fila por jugador: el color, el tipo, la civilizacion y el bando. */
static void compone_jugadores(const play_menu *mn, int w, int h, menu_geo *geo)
{
	const menu_eleccion *e = &mn->eleccion;
	int n = cuantos_jugadores(e), paso = menu_u(geo, paso_jugadores(n, 40, 31)), k;
	int alto = paso - menu_u(geo, paso_jugadores(n, 6, 4));
	int y = compone_dialogo(geo, w, h, 760, (n + 1) * paso + menu_u(geo, 92));
	int x = geo->titulo_x, ancho = geo->panel.w - 2 * menu_u(geo, 22), color = menu_u(geo, 28);
	/* con los bandos del mapa solo pone aliado o enemigo, y los nombres son largos */
	int estrecho = !e->aleatorio && !e->bandos_a_mano;
	int bando = n > 2 ? menu_u(geo, estrecho ? 118 : 172) : 0, hueco = n > 2 ? menu_u(geo, 10) : 0;
	int civ = menu_u(geo, estrecho ? 220 : 250), tipo = ancho - color - bando - hueco - civ - menu_u(geo, 10);

	if (!e->aleatorio && n > 2)
		(void)pon(geo, MENU_ID_BANDOS_MAPA, MENU_SELECTOR, "Bandos", x, y, (ancho - hueco) / 2, alto);
	else
		pon(geo, MENU_ID_CUANTOS, MENU_SELECTOR, "Jugadores", x, y,
			n > 2 ? (ancho - hueco) / 2 : ancho, alto)->activo = caben_jugadores(e) > 2;
	if (n > 2) /* entre dos no hay nada que pactar */
		(void)pon(geo, MENU_ID_ALIANZAS, MENU_SELECTOR, "Alianzas", x + ancho - (ancho - hueco) / 2,
			y, (ancho - hueco) / 2, alto);
	y += paso;
	for (k = 0; k < n; k++, y += paso) {
		int del_mapa = !e->aleatorio && k < e->del_mapa && mn->reparto.nombre[k][0];

		pon(geo, MENU_ID_TIPO + k, MENU_SELECTOR, del_mapa ? mn->reparto.nombre[k] : nombre[k], x + color, y,
			tipo, alto)->activo = k > 0;
		(void)pon(geo, MENU_ID_CIV + k, MENU_SELECTOR, "", x + ancho - bando - hueco - civ, y,
			civ, alto);
		if (n > 2)
			pon(geo, MENU_ID_BANDO + k, MENU_SELECTOR, e->aleatorio || e->bandos_a_mano ? "Bando" : "",
				x + ancho - bando, y, bando, alto)->activo = e->aleatorio || e->bandos_a_mano;
	}
	geo->nota.x = x;
	geo->nota.y = y;
	geo->nota.w = ancho;
	geo->nota.h = menu_u(geo, 40);
	(void)pon(geo, MENU_ID_VOLVER, MENU_BOTON, "Volver", x, y + menu_u(geo, 32), ancho,
		menu_u(geo, 38));
}

/* Una fila por regla extra; debajo, lo que hace la elegida. */
static void compone_reglas(int w, int h, menu_geo *geo)
{
	int paso = menu_u(geo, 40), n = CUANTOS(menu_reglas), k;
	int y = compone_dialogo(geo, w, h, 620, n * paso + menu_u(geo, 92));
	int x = geo->titulo_x, ancho = geo->panel.w - 2 * menu_u(geo, 22);

	for (k = 0; k < n; k++, y += paso)
		(void)pon(geo, MENU_ID_REGLA + k, MENU_SELECTOR, menu_reglas[k].nombre, x, y, ancho,
			menu_u(geo, 34));
	geo->nota.x = x;
	geo->nota.y = y;
	geo->nota.w = ancho;
	geo->nota.h = menu_u(geo, 40);
	(void)pon(geo, MENU_ID_VOLVER, MENU_BOTON, "Volver", x, y + menu_u(geo, 44), ancho,
		menu_u(geo, 38));
}

static void compone_partida(const play_menu *mn, int w, int h, menu_geo *geo)
{
	static const struct {
		int id;
		const char *texto;
	} derecha[] = {
		{ MENU_ID_EPOCA, "\xc9poca inicial" },
		{ MENU_ID_EPOCA_FINAL, "\xc9poca final" },
		{ MENU_ID_MARAVILLAS, "Maravillas" },
		{ MENU_ID_CUENTA, "Cuenta atr\xe1s" },
		{ MENU_ID_LIMITE, "M\xe1x. unidades" },
		{ MENU_ID_RITMO, "Recolecci\xf3n" },
		{ MENU_ID_RESERVAS, "Reservas" },
		{ MENU_ID_RIVAL, "Rival" },
		{ MENU_ID_EXPLORACION, "Exploraci\xf3n" },
		{ MENU_ID_MEJORAS, "Mejoras" }
	}, generador[] = {
		{ MENU_ID_TAMANO_MAPA, "Tama\xf1o" },
		{ MENU_ID_BIOMA, "Bioma" },
		{ MENU_ID_FORMA, "Forma" },
		{ MENU_ID_SEMILLA, "Semilla" }
	};
	int margen = menu_u(geo, 24), alto = menu_u(geo, 34), paso = menu_u(geo, 40);
	/* en una ventana grande el bloque no pasa de estas medidas */
	int bw = menu_min(w - 2 * margen, menu_u(geo, 960));
	int bh = menu_min(h - 2 * margen, menu_u(geo, 660));
	int bx = (w - bw) / 2, by = (h - bh) / 2, i, y;
	int col = (bw - margen) / 2, dx = bx + bw - col, arriba = by + menu_u(geo, 44);
	int pie = by + bh - menu_u(geo, 62), fondo = pie - menu_u(geo, 14) - paso;
	static const char *const cuantos[EE_SK_TEAMS - 1] = { "2 jugadores", "3 jugadores",
		"4 jugadores", "5 jugadores", "6 jugadores", "7 jugadores", "8 jugadores",
		"9 jugadores", "10 jugadores", "11 jugadores", "12 jugadores" };
	int jugadores_y = fondo + paso - alto;
	menu_control *c;

	geo->titulo_x = bx;
	geo->titulo_y = by + menu_u(geo, 4);
	geo->titulo_alto = menu_u(geo, 20);

	/* a la izquierda, el mapa */
	y = arriba;
	if (menu_hay_generador()) {
		(void)pon(geo, MENU_ID_ORIGEN, MENU_SELECTOR, "Mapa", bx, y, col, alto);
		y += paso;
	}
	if (mn->eleccion.aleatorio) {
		for (i = 0; i < CUANTOS(generador); i++, y += paso)
			(void)pon(geo, generador[i].id, MENU_SELECTOR, generador[i].texto, bx, y, col,
				alto);
		(void)pon(geo, MENU_ID_OTRA_SEMILLA, MENU_BOTON, "Otra semilla", bx, y, col, alto);
		jugadores_y = y + paso;
	} else {
		compone_lista(mn, geo, MENU_ID_LISTA, bx, y, col, fondo);
	}
	if (!mn->red.prepara) /* en red se eligen en la sala */
		(void)pon(geo, MENU_ID_JUGADORES, MENU_BOTON, cuantos[cuantos_jugadores(&mn->eleccion) - 2],
			bx, jugadores_y, col, alto);

	/* a la derecha, su ficha y las reglas */
	geo->previa.x = dx;
	geo->previa.y = arriba;
	geo->previa.w = col;
	geo->previa.h = menu_u(geo, 96);
	geo->mapa.x = dx + menu_u(geo, 8);
	geo->mapa.y = arriba + menu_u(geo, 8);
	geo->mapa.w = geo->mapa.h = geo->previa.h - 2 * menu_u(geo, 8);
	y = arriba + geo->previa.h + menu_u(geo, 12);
	/* mas juntas que las de la izquierda: son diez y debajo va la nota */
	for (i = 0; i < CUANTOS(derecha); i++, y += menu_u(geo, 31)) {
		c = pon(geo, derecha[i].id, MENU_SELECTOR, derecha[i].texto, dx, y, col, menu_u(geo, 28));
		c->activo = derecha[i].id != MENU_ID_CUENTA || mn->eleccion.maravillas;
	}
	geo->nota.x = dx;
	geo->nota.y = y + menu_u(geo, 4);
	geo->nota.w = col;
	geo->nota.h = pie - geo->nota.y;

	(void)pon(geo, MENU_ID_VOLVER, MENU_BOTON, "Volver", bx, pie, menu_u(geo, 130),
		menu_u(geo, 38));
	(void)pon(geo, MENU_ID_REGLAS, MENU_BOTON, mn->eleccion.reglas_extra ? "Reglas extra: s\xed" :
		"Reglas extra", bx + menu_u(geo, 140), pie, menu_u(geo, 170), menu_u(geo, 38));
	c = pon(geo, MENU_ID_EMPEZAR, MENU_BOTON, mn->red.prepara == RED_CREA ? "Crear la sala" :
		mn->red.prepara ? "Aceptar" : "Empezar", bx + bw - menu_u(geo, 200), pie,
		menu_u(geo, 200), menu_u(geo, 38));
	c->principal = 1;
	c->activo = mn->previa_estado >= 0 && (mn->red.prepara || hay_enemigo(&mn->eleccion));
}

/* Las partidas que se ven en la red, la direccion a mano y el nombre. */
static void compone_red(const play_menu *mn, int w, int h, menu_geo *geo)
{
	int margen = menu_u(geo, 24), alto = menu_u(geo, 34), boton = menu_u(geo, 38);
	int bw = menu_min(w - 2 * margen, menu_u(geo, 760));
	int bh = menu_min(h - 2 * margen, menu_u(geo, 560));
	int bx = (w - bw) / 2, by = (h - bh) / 2, pie = by + bh - menu_u(geo, 62);
	int fila = pie - menu_u(geo, 52), entra = menu_u(geo, 150);

	geo->titulo_x = bx;
	geo->titulo_y = by + menu_u(geo, 4);
	geo->titulo_alto = menu_u(geo, 20);
	(void)pon(geo, MENU_ID_RED_NOMBRE, MENU_TEXTO, "Tu nombre", bx, by + menu_u(geo, 44), bw, alto);
	geo->nota.x = bx;
	geo->nota.y = by + menu_u(geo, 82);
	geo->nota.w = bw;
	geo->nota.h = menu_u(geo, 24);
	compone_lista(mn, geo, MENU_ID_RED_LISTA, bx, by + menu_u(geo, 110), bw, fila - menu_u(geo, 10));
	(void)pon(geo, MENU_ID_RED_DIRECCION, MENU_TEXTO, mn->red.relay[0] ? "Direcci\xf3n o c\xf3" "digo" :
		"Direcci\xf3n o relay", bx, fila,
		bw - entra - menu_u(geo, 10), alto);
	pon(geo, MENU_ID_RED_ENTRA, MENU_BOTON, "Entrar", bx + bw - entra, fila, entra, alto)->activo =
		mn->red.direccion[0] != '\0';
	(void)pon(geo, MENU_ID_VOLVER, MENU_BOTON, "Volver", bx, pie, menu_u(geo, 130), boton);
	pon(geo, MENU_ID_RED_CREA, MENU_BOTON, "Crear una partida", bx + bw - menu_u(geo, 220), pie,
		menu_u(geo, 220), boton)->principal = 1;
	if (mn->red.relay[0])
		(void)pon(geo, MENU_ID_RED_INTERNET, MENU_BOTON, "Crear por internet", bx + bw - menu_u(geo, 450), pie,
			menu_u(geo, 220), boton);
}

/* A que se juega, una fila por sitio, la charla y empezar. */
static void compone_sala(const play_menu *mn, int w, int h, menu_geo *geo)
{
	static char quien[EE_SK_TEAMS][80];
	const ee_red_sala *s = red_sala(mn);
	int n = s ? s->opciones.partida.jugadores : 0, paso = menu_u(geo, paso_jugadores(n, 34, 25));
	int alto = menu_u(geo, 30), fila = paso - menu_u(geo, paso_jugadores(n, 4, 3));
	int boton = menu_u(geo, 38), hueco = menu_u(geo, 8), k;
	int y = compone_dialogo(geo, w, h, 760, menu_u(geo, 34 + 38 + 66 + 40 + 24) + n * paso + boton);
	int x = geo->titulo_x, ancho = geo->panel.w - 2 * menu_u(geo, 22), color = menu_u(geo, 38);
	int bando = n > 2 ? menu_u(geo, 130) : 0, civ = menu_u(geo, 262), tercio = (ancho - 2 * hueco) / 3;
	int suyo = ancho - color - civ - hueco - (bando ? bando + hueco : 0);
	int mando = mn->red.r && ee_red_anfitrion(mn->red.r), yo = mn->red.r ? ee_red_yo(mn->red.r) : -1;
	menu_control *c;

	geo->resumen.x = x;
	geo->resumen.y = y - menu_u(geo, 10);
	geo->resumen.w = ancho;
	geo->resumen.h = menu_u(geo, 38);
	y += menu_u(geo, 34);
	if (s) {
		if (mn->eleccion.aleatorio || n <= 2)
			pon(geo, MENU_ID_CUANTOS, MENU_SELECTOR, "Sitios", x, y, tercio, alto)->activo =
				mando && mn->eleccion.aleatorio && caben_jugadores(&mn->eleccion) > 2;
		else
			pon(geo, MENU_ID_BANDOS_MAPA, MENU_SELECTOR, "Bandos", x, y, tercio, alto)->activo = mando;
		if (n > 2)
			pon(geo, MENU_ID_ALIANZAS, MENU_SELECTOR, "Alianzas", x + tercio + hueco, y, tercio,
				alto)->activo = mando;
	}
	if (mando)
		(void)pon(geo, MENU_ID_SALA_OPCIONES, MENU_BOTON, "Mapa y opciones", x + ancho - tercio, y, tercio,
			alto);
	y += menu_u(geo, 38);
	for (k = 0; k < n; k++, y += paso) {
		const ee_red_sitio *t = &s->sitio[k];
		int es_mio = red_mio(mn, k);

		pon(geo, MENU_ID_SALA_COLOR + k, MENU_COLOR, "", x, y, color - hueco, fila)->activo = es_mio;
		c = pon(geo, MENU_ID_SALA_QUIEN + k, MENU_SITIO, quien[k], x + color, y, suyo, fila);
		red_texto_quien(mn, k, quien[k], sizeof quien[k], c->valor, sizeof c->valor);
		/* el anfitrion elige los rivales y puede echar a alguien; los demas, irse a otro sitio */
		c->activo = k != yo && (mando || t->tipo != EE_RED_PERSONA);
		pon(geo, MENU_ID_SALA_CIV + k, MENU_SELECTOR, "", x + color + suyo + hueco, y, civ,
			fila)->activo = es_mio;
		if (bando)
			pon(geo, MENU_ID_SALA_BANDO + k, MENU_SELECTOR, "", x + ancho - bando, y, bando,
				fila)->activo = es_mio && s->opciones.partida.bando[0] != EE_ESCENARIO_BANDOS;
	}
	geo->charla.x = x;
	geo->charla.y = y + menu_u(geo, 2);
	geo->charla.w = ancho;
	geo->charla.h = menu_u(geo, 62);
	y += menu_u(geo, 66);
	(void)pon(geo, MENU_ID_RED_CHAT, MENU_TEXTO, "Mensaje", x, y, ancho, alto);
	y += menu_u(geo, 36);
	geo->nota.x = x;
	geo->nota.y = y;
	geo->nota.w = ancho;
	geo->nota.h = menu_u(geo, 24);
	y += menu_u(geo, 28);
	(void)pon(geo, MENU_ID_VOLVER, MENU_BOTON, "Salir de la sala", x, y, menu_u(geo, 180), boton);
	c = pon(geo, mando ? MENU_ID_SALA_EMPIEZA : MENU_ID_SALA_LISTO, MENU_BOTON, mando ? "Empezar" :
		s && yo >= 0 && s->sitio[yo].listo ? "No estoy listo" : "Estoy listo",
		x + ancho - menu_u(geo, 200), y, menu_u(geo, 200), boton);
	c->principal = 1;
	c->activo = s && (mando ? ee_red_puede_empezar(mn->red.r, NULL) :
		yo >= 0 && s->sitio[yo].comprobado == EE_RED_BIEN);
}

static const struct {
	int accion;
	const char *titulo, *boton;
} textos_confirma[] = {
	{ MENU_ID_PRINCIPAL, "Abandonar la partida", "Abandonar" },
	{ MENU_ID_REINICIAR, "Reiniciar la partida", "Reiniciar" },
	{ MENU_ID_SALIR, "Salir del programa", "Salir" },
	{ MENU_ID_GUARDA_YA, "Sobrescribir la partida", "Sobrescribir" },
	{ MENU_ID_CARGA_YA, "Cargar otra partida", "Cargar" },
	{ MENU_ID_BORRA, "Borrar la partida", "Borrar" },
	{ MENU_ID_SALA_EXPULSA, "Echar de la sala", "Echar" }
};

/* La campana, sus misiones y la ficha de la elegida. */
static void compone_campanas(const play_menu *mn, int w, int h, menu_geo *geo)
{
	int margen = menu_u(geo, 24), alto = menu_u(geo, 34), paso = menu_u(geo, 40);
	int bw = menu_min(w - 2 * margen, menu_u(geo, 960));
	int bh = menu_min(h - 2 * margen, menu_u(geo, 560));
	int bx = (w - bw) / 2, by = (h - bh) / 2, col = (bw - margen) / 2, dx = bx + bw - col;
	int arriba = by + menu_u(geo, 44), pie = by + bh - menu_u(geo, 62);
	menu_control *c;

	geo->titulo_x = bx;
	geo->titulo_y = by + menu_u(geo, 4);
	geo->titulo_alto = menu_u(geo, 20);
	(void)pon(geo, MENU_ID_CAMPANA, MENU_SELECTOR, "Campa\xf1" "a", bx, arriba, col, alto);
	compone_lista(mn, geo, MENU_ID_MISIONES, bx, arriba + paso, col, pie - menu_u(geo, 14));
	geo->previa.x = dx;
	geo->previa.y = arriba;
	geo->previa.w = col;
	geo->previa.h = menu_u(geo, 150);
	geo->mapa.x = dx + menu_u(geo, 8);
	geo->mapa.y = arriba + menu_u(geo, 8);
	geo->mapa.w = geo->mapa.h = geo->previa.h - 2 * menu_u(geo, 8);
	(void)pon(geo, MENU_ID_DIFICULTAD, MENU_SELECTOR, "Dificultad", dx,
		arriba + geo->previa.h + menu_u(geo, 12), col, alto);
	geo->nota.x = dx;
	geo->nota.y = arriba + geo->previa.h + menu_u(geo, 12) + paso;
	geo->nota.w = col;
	geo->nota.h = menu_u(geo, 44);
	(void)pon(geo, MENU_ID_VOLVER, MENU_BOTON, "Volver", bx, pie, menu_u(geo, 130), menu_u(geo, 38));
	c = pon(geo, MENU_ID_MISION, MENU_BOTON, "Ver la misi\xf3n", bx + bw - menu_u(geo, 200), pie,
		menu_u(geo, 200), menu_u(geo, 38));
	c->principal = 1;
	c->activo = mn->previa_estado >= 0;
}

static void compone_mision(const play_menu *mn, int w, int h, menu_geo *geo)
{
	int margen = menu_u(geo, 24), alto = menu_u(geo, 38);
	int bw = menu_min(w - 2 * margen, menu_u(geo, 760));
	int bh = menu_min(h - 2 * margen, menu_u(geo, 660));
	int bx = (w - bw) / 2, by = (h - bh) / 2, pie = by + bh - menu_u(geo, 62);

	geo->titulo_x = bx;
	geo->titulo_y = by + menu_u(geo, 4);
	geo->titulo_alto = menu_u(geo, 20);
	geo->relato.x = bx;
	geo->relato.y = by + menu_u(geo, 44);
	geo->relato.w = bw;
	geo->relato.h = pie - menu_u(geo, 14) - geo->relato.y;
	(void)pon(geo, MENU_ID_VOLVER, MENU_BOTON, "Volver", bx, pie, menu_u(geo, 120), alto);
	pon(geo, MENU_ID_ESCUCHA, MENU_BOTON, misiones_suena(mn) ? "Callar" : "Escuchar",
		bx + menu_u(geo, 130), pie, menu_u(geo, 120), alto)->activo = misiones_hay_voz(mn);
	(void)pon(geo, MENU_ID_DIFICULTAD, MENU_SELECTOR, "Dificultad", bx + menu_u(geo, 260), pie,
		bw - menu_u(geo, 260 + 170), alto);
	pon(geo, MENU_ID_EMPEZAR, MENU_BOTON, "Empezar", bx + bw - menu_u(geo, 160), pie,
		menu_u(geo, 160), alto)->principal = 1;
}

static int que_confirma(const play_menu *mn)
{
	int i = CUANTOS(textos_confirma) - 1;

	while (i > 0 && textos_confirma[i].accion != mn->confirma_accion)
		i--;
	return i;
}

void menu_compone(const play_menu *mn, int w, int h, menu_geo *geo)
{
	static const struct {
		int id;
		const char *texto;
	} inicio[] = {
		{ MENU_ID_CAMPANAS, "Campa\xf1" "as" },
		{ MENU_ID_ESCARAMUZA, "Escaramuza" },
		{ MENU_ID_MULTI, "Multijugador" },
		{ MENU_ID_CARGAR, "Cargar partida" },
		{ MENU_ID_OPCIONES, "Opciones" },
		{ MENU_ID_CIVS, "Civilizaciones" },
		{ MENU_ID_SALIR, "Salir" }
	}, pausa[] = {
		{ MENU_ID_CONTINUAR, "Continuar" },
		{ MENU_ID_DIPLOMACIA, "Diplomacia" },
		{ MENU_ID_GUARDAR, "Guardar" },
		{ MENU_ID_CARGAR, "Cargar" },
		{ MENU_ID_REINICIAR, "Reiniciar" },
		{ MENU_ID_OPCIONES, "Opciones" },
		{ MENU_ID_PRINCIPAL, "Men\xfa principal" },
		{ MENU_ID_SALIR, "Salir del programa" }
	}, fin[] = {
		{ MENU_ID_REINICIAR, "Volver a jugar" },
		{ MENU_ID_PRINCIPAL, "Men\xfa principal" }
	}, fin_ganada[] = {
		{ MENU_ID_SIGUIENTE, "Siguiente misi\xf3n" },
		{ MENU_ID_REINICIAR, "Volver a jugar" },
		{ MENU_ID_PRINCIPAL, "Men\xfa principal" }
	}, fin_perdida[] = {
		{ MENU_ID_REINICIAR, "Volver a intentarlo" },
		{ MENU_ID_CARGAR, "Cargar partida" },
		{ MENU_ID_PRINCIPAL, "Men\xfa principal" }
	}, pausa_red[] = {
		{ MENU_ID_CONTINUAR, "Continuar" },
		{ MENU_ID_RED_PARA, "Parar la partida" },
		{ MENU_ID_DIPLOMACIA, "Diplomacia" },
		{ MENU_ID_OPCIONES, "Opciones" },
		{ MENU_ID_PRINCIPAL, "Abandonar la partida" },
		{ MENU_ID_SALIR, "Salir del programa" }
	};
	int m = menu_min(w * 100 / 800, h * 100 / 600), i, y, x, ancho;
	int alto, paso;

	memset(geo, 0, sizeof *geo);
	/* como el HUD, pero con mas tope: aqui no hay mapa que tapar */
	geo->escala = m <= 100 ? menu_max(m, 40) : menu_min(100 + (m - 100) / 2, 260);
	alto = menu_u(geo, 38);
	paso = menu_u(geo, 46);
	switch (mn->pantalla) {
	case MENU_INICIO:
		x = menu_u(geo, 56);
		geo->titulo_x = x;
		geo->titulo_y = h / 2 - menu_u(geo, 176);
		geo->titulo_alto = menu_u(geo, 38);
		y = h / 2 - menu_u(geo, 66);
		for (i = 0; i < CUANTOS(inicio); i++, y += paso)
			pon(geo, inicio[i].id, MENU_BOTON, inicio[i].texto, x, y, menu_u(geo, 250),
				alto)->principal = inicio[i].id == MENU_ID_ESCARAMUZA;
		break;
	case MENU_PARTIDA:
		compone_partida(mn, w, h, geo);
		break;
	case MENU_CAMPANAS:
		compone_campanas(mn, w, h, geo);
		break;
	case MENU_MISION:
		compone_mision(mn, w, h, geo);
		break;
	case MENU_REGLAS:
		compone_reglas(w, h, geo);
		break;
	case MENU_JUGADORES:
		compone_jugadores(mn, w, h, geo);
		break;
	case MENU_DIPLOMACIA:
		compone_diplomacia(mn, w, h, geo);
		break;
	case MENU_GUARDADAS:
		compone_guardadas(mn, w, h, geo);
		break;
	case MENU_OPCIONES: {
		/* dos columnas: con una no cabe en la ventana mas pequena */
		static const struct {
			int id;
			const char *texto;
		} filas[] = {
			{ MENU_ID_DIBUJO, "Dibujo" }, { MENU_ID_SOMBRAS, "Sombras" },
			{ MENU_ID_SUAVIZADO, "Bordes suaves" }, { MENU_ID_PANTALLA, "Pantalla" },
			{ MENU_ID_VENTANA, "Tama\xf1o" }, { MENU_ID_VOLUMEN, "Volumen" },
			{ MENU_ID_EFECTOS, "Efectos" }, { MENU_ID_MUSICA, "M\xfasica" },
			{ MENU_ID_FICHAS, "Descripciones" }, { MENU_ID_BORDES, "Rat\xf3n al borde" }
		};
		int columna = (CUANTOS(filas) + 1) / 2;

		y = compone_dialogo(geo, w, h, 770, (columna + 1) * paso + menu_u(geo, 26));
		x = geo->titulo_x;
		ancho = (geo->panel.w - 2 * menu_u(geo, 22) - menu_u(geo, 14)) / 2;
		for (i = 0; i < CUANTOS(filas); i++)
			(void)pon(geo, filas[i].id, MENU_SELECTOR, filas[i].texto,
				x + i / columna * (ancho + menu_u(geo, 14)), y + i % columna * paso, ancho, alto);
		ancho = geo->panel.w - 2 * menu_u(geo, 22);
		y += columna * paso;
		geo->nota.x = x;
		geo->nota.y = y + menu_u(geo, 2);
		geo->nota.w = ancho;
		geo->nota.h = menu_u(geo, 24);
		(void)pon(geo, MENU_ID_VOLVER, MENU_BOTON, "Volver", x, y + menu_u(geo, 30), ancho, alto);
		break;
	}
	case MENU_RED:
		compone_red(mn, w, h, geo);
		break;
	case MENU_SALA:
		compone_sala(mn, w, h, geo);
		break;
	case MENU_CORTADA:
		y = compone_dialogo(geo, w, h, 520, menu_u(geo, 54) + paso + alto);
		geo->nota.x = geo->titulo_x;
		geo->nota.y = y - menu_u(geo, 4);
		geo->nota.w = geo->panel.w - 2 * menu_u(geo, 22);
		geo->nota.h = menu_u(geo, 44);
		y += menu_u(geo, 54);
		pon(geo, MENU_ID_RED_SOLO, MENU_BOTON, "Seguir contra el ordenador", geo->nota.x, y, geo->nota.w,
			alto)->principal = 1;
		(void)pon(geo, MENU_ID_PRINCIPAL, MENU_BOTON, "Men\xfa principal", geo->nota.x, y + paso,
			geo->nota.w, alto);
		break;
	case MENU_PAUSA:
		if (mn->g->en_red) {
			y = compone_dialogo(geo, w, h, 320, CUANTOS(pausa_red) * paso - paso + alto);
			for (i = 0; i < CUANTOS(pausa_red); i++, y += paso) {
				menu_control *c = pon(geo, pausa_red[i].id, MENU_BOTON, pausa_red[i].texto,
					geo->titulo_x, y, geo->panel.w - 2 * menu_u(geo, 22), alto);

				c->principal = i == 0;
				if (c->id == MENU_ID_RED_PARA) {
					c->activo = mn->g->red != NULL;
					if (mn->g->red && ee_red_parada(mn->g->red) >= 0)
						c->texto = "Reanudar la partida";
				}
			}
			break;
		}
		y = compone_dialogo(geo, w, h, 320, CUANTOS(pausa) * paso - paso + alto);
		for (i = 0; i < CUANTOS(pausa); i++, y += paso) {
			menu_control *c = pon(geo, pausa[i].id, MENU_BOTON, pausa[i].texto, geo->titulo_x, y,
				geo->panel.w - 2 * menu_u(geo, 22), alto);

			c->principal = i == 0;
			if (c->id == MENU_ID_DIPLOMACIA && mn->g->campana) { /* la lleva el guion */
				c->id = MENU_ID_OBJETIVOS;
				c->texto = "Objetivos";
			}
		}
		break;
	case MENU_CONFIRMA:
		y = compone_dialogo(geo, w, h, 400, menu_u(geo, 36) + alto);
		x = geo->titulo_x;
		ancho = (geo->panel.w - 2 * menu_u(geo, 22) - menu_u(geo, 10)) / 2;
		geo->nota.x = x;
		geo->nota.y = y - menu_u(geo, 4);
		geo->nota.w = 2 * ancho + menu_u(geo, 10);
		geo->nota.h = menu_u(geo, 24);
		y += menu_u(geo, 36);
		(void)pon(geo, MENU_ID_CANCELA, MENU_BOTON, "Cancelar", x, y, ancho, alto);
		pon(geo, MENU_ID_ACEPTA, MENU_BOTON,
			textos_confirma[que_confirma(mn)].boton,
			x + ancho + menu_u(geo, 10), y, ancho, alto)->principal = 1;
		break;
	case MENU_FIN:
		m = menu_u(geo, 20 + FIN_GRAFICA + 10 + FIN_CABECERA + 10) +
			jugadores_del_final(mn->g) * menu_u(geo, FIN_FILA);
		y = compone_dialogo(geo, w, h, 660, m + alto);
		geo->titulo_alto = menu_u(geo, 26);
		geo->titulo_y = geo->panel.y + menu_u(geo, 20);
		geo->nota.x = geo->titulo_x;
		geo->nota.y = y + menu_u(geo, 4);
		geo->nota.w = geo->panel.w - 2 * menu_u(geo, 22);
		geo->nota.h = m - menu_u(geo, 10);
		y += m;
		if (mn->g->campana) {
			int gana = resultado_local(mn->g) > 0, n = gana ? CUANTOS(fin_ganada) : CUANTOS(fin_perdida);

			ancho = (geo->nota.w - (n - 1) * menu_u(geo, 10)) / n;
			for (i = 0, x = geo->nota.x; i < n; i++, x += ancho + menu_u(geo, 10)) {
				menu_control *c = pon(geo, gana ? fin_ganada[i].id : fin_perdida[i].id, MENU_BOTON,
					gana ? fin_ganada[i].texto : fin_perdida[i].texto, x, y, ancho, alto);

				c->principal = i == 0;
				if (c->id == MENU_ID_SIGUIENTE && !misiones_hay_siguiente(mn))
					c->texto = "Las campa\xf1" "as";
			}
			break;
		}
		ancho = (geo->nota.w - (CUANTOS(fin) - 1) * menu_u(geo, 10)) / CUANTOS(fin);
		for (i = 0, x = geo->nota.x; i < CUANTOS(fin); i++, x += ancho + menu_u(geo, 10)) {
			menu_control *c = pon(geo, fin[i].id, MENU_BOTON, fin[i].texto, x, y, ancho, alto);

			c->principal = i == 0;
			if (!i && mn->g->en_red) { /* no se repite, pero se puede ver como sigue */
				c->id = MENU_ID_CONTINUAR;
				c->texto = "Seguir mirando";
			}
		}
		break;
	default: break;
	}
	for (i = 0; i < geo->n; i++)
		if ((geo->control[i].id == MENU_ID_GUARDAR || geo->control[i].id == MENU_ID_CARGAR) &&
			!mn->partidas[0])
			geo->control[i].activo = 0;
		else if (geo->control[i].id == MENU_ID_DIPLOMACIA && !dip_hay(mn->g))
			geo->control[i].activo = 0;
		else if (geo->control[i].id == MENU_ID_CAMPANAS && !hay_campanas(mn))
			geo->control[i].activo = 0;
	for (i = 0; i < geo->n; i++)
		if (geo->control[i].tipo == MENU_SELECTOR)
			pon_valor(mn, &geo->control[i]);
}

const menu_control *menu_busca_control(const menu_geo *geo, int id)
{
	int i;

	for (i = 0; i < geo->n; i++)
		if (geo->control[i].id == id)
			return &geo->control[i];
	return NULL;
}

static const menu_control *control_en(const menu_geo *geo, int mx, int my)
{
	int i;

	for (i = 0; i < geo->n; i++)
		if (geo->control[i].activo && hud_dentro(&geo->control[i].zona, mx, my))
			return &geo->control[i];
	return NULL;
}

/* Parte de un selector que ocupan las flechas y el valor. */
static void zona_valor(const menu_geo *geo, const menu_control *c, hud_zona *z)
{
	*z = c->zona;
	z->w = c->texto[0] ? c->zona.w * 62 / 100 : c->zona.w; /* sin nombre, todo es valor */
	z->x = c->zona.x + c->zona.w - z->w;
	(void)geo;
}

/* --------------------------------------------------------------- entrada */

static void anota_tamano(play_menu *mn, int w, int h)
{
	mn->ancho = w;
	mn->alto = h;
}

static int n_filas(const play_menu *mn, int w, int h)
{
	menu_geo geo;

	menu_compone(mn, w, h, &geo);
	return geo.filas;
}

/* Cambia de mapa o de partida con el teclado y desplaza la lista para que se vea. */
static void mueve_lista(play_menu *mn, int mapa, int filas)
{
	int *primera = lista_primera(mn);

	lista_elige(mn, mapa);
	mapa = lista_elegida(mn);
	*primera = menu_max(menu_min(*primera, lista_total(mn) - filas), 0);
	if (mapa < *primera)
		*primera = mapa;
	if (mapa >= *primera + filas)
		*primera = mapa - filas + 1;
}

/* Lleva el foco al control siguiente o al anterior, saltando los apagados. */
static void mueve_foco(play_menu *mn, const menu_geo *geo, int paso)
{
	int i, k;

	for (i = 0; i < geo->n && geo->control[i].id != mn->foco; i++)
		;
	if (i == geo->n)
		i = paso > 0 ? geo->n - 1 : 0;
	for (k = 0; k < geo->n; k++) {
		i = gira(i, paso, geo->n);
		if (geo->control[i].activo) {
			mn->foco = geo->control[i].id;
			return;
		}
	}
}

static void vuelve(play_menu *mn)
{
	switch (mn->pantalla) {
	case MENU_PARTIDA: case MENU_OPCIONES: case MENU_GUARDADAS: case MENU_JUGADORES:
	case MENU_REGLAS: case MENU_CAMPANAS: case MENU_MISION:
	case MENU_DIPLOMACIA: case MENU_RED: case MENU_SALA:
		activa(mn, MENU_ID_VOLVER);
		break;
	case MENU_PAUSA: activa(mn, MENU_ID_CONTINUAR); break;
	case MENU_CONFIRMA: activa(mn, MENU_ID_CANCELA); break;
	default: break; /* en el inicio y en el final hay que elegir */
	}
}

static void tecla_de_lista(play_menu *mn, int tecla, int w, int h)
{
	int filas = n_filas(mn, w, h), mapa = lista_elegida(mn);

	switch (tecla) {
	case EE_PLAY_TECLA_ARRIBA: mapa--; break;
	case EE_PLAY_TECLA_ABAJO: mapa++; break;
	case EE_PLAY_TECLA_REPAG: mapa -= filas; break;
	case EE_PLAY_TECLA_AVPAG: mapa += filas; break;
	case EE_PLAY_TECLA_INICIO: mapa = 0; break;
	case EE_PLAY_TECLA_FIN: mapa = lista_total(mn) - 1; break;
	case EE_PLAY_TECLA_IZQUIERDA:
		if (mn->pantalla == MENU_CAMPANAS)
			cambia_valor(mn, MENU_ID_CAMPANA, -1);
		return;
	case EE_PLAY_TECLA_DERECHA:
		if (mn->pantalla == MENU_CAMPANAS) {
			cambia_valor(mn, MENU_ID_CAMPANA, 1);
			return;
		}
		mn->foco = mn->pantalla == MENU_RED ? MENU_ID_RED_DIRECCION :
			mn->pantalla != MENU_GUARDADAS ? MENU_ID_EPOCA :
			mn->guardando ? MENU_ID_NOMBRE : MENU_ID_VOLVER;
		return;
	default: return;
	}
	mueve_lista(mn, mapa, filas);
}

/* Letras, cifras y espacios del nombre. Las teclas llegan sin mayusculas ni acentos. */
static int escribe_nombre(play_menu *mn, int tecla)
{
	size_t n = strlen(mn->nombre);

	if (tecla == EE_PLAY_TECLA_BORRA) {
		if (n)
			mn->nombre[n - 1] = '\0';
	} else if ((tecla >= 32 && tecla < 127) || tecla == 0xf1) {
		if (mn->nombre_propuesto)
			n = 0;
		if (n < 40) {
			mn->nombre[n] = (char)tecla;
			mn->nombre[n + 1] = '\0';
		}
	} else {
		return 0;
	}
	mn->nombre_propuesto = 0;
	mn->foco = MENU_ID_NOMBRE;
	return 1;
}

/* Lo que se escribe en un control, o NULL si no es de texto. */
static char *campo_de(play_menu *mn, int id, size_t *caben)
{
	switch (id) {
	case MENU_ID_RED_NOMBRE: *caben = sizeof mn->red.nombre; return mn->red.nombre;
	case MENU_ID_RED_DIRECCION: *caben = sizeof mn->red.direccion; return mn->red.direccion;
	case MENU_ID_RED_CHAT: *caben = sizeof mn->red.chat; return mn->red.chat;
	default: return NULL;
	}
}

int menu_escribe(const play_menu *mn)
{
	return mn->pantalla == MENU_SALA || (mn->pantalla == MENU_JUEGO && (mn->red.escribe ||
		campana_escribe(mn->g))) ||
		(mn->pantalla == MENU_RED && (mn->foco == MENU_ID_RED_NOMBRE || mn->foco == MENU_ID_RED_DIRECCION));
}

/* Las teclas de la charla durante la partida. 0 si no es suya. */
static int tecla_charla(play_menu *mn, int tecla)
{
	const play_game *g = mn->g;

	/* en una mision el texto es para su guion; si se corto la red, no hay a quien escribir */
	if (!g->red && (g->en_red || g->skirmish.guion))
		return 0;
	if (!mn->red.escribe) {
		if (tecla != EE_PLAY_TECLA_INTRO || (!g->red && resultado_local(g)))
			return 0;
		mn->red.escribe = 1;
		mn->red.chat[0] = '\0';
		return 1;
	}
	if (tecla == EE_PLAY_TECLA_INTRO)
		red_dice(mn);
	if (tecla == EE_PLAY_TECLA_INTRO || tecla == EE_PLAY_TECLA_ESC)
		mn->red.escribe = 0;
	else
		(void)red_escribe(mn->red.chat, sizeof mn->red.chat, tecla);
	return 1;
}

void menu_tecla(play_menu *mn, int tecla, int w, int h)
{
	size_t caben = 0;
	char *campo;
	play_game *g = mn->g;
	const menu_control *c;
	menu_geo geo;

	anota_tamano(mn, w, h);
	if (mn->pantalla == MENU_CARGANDO || !tecla)
		return;
	if (mn->pantalla == MENU_CIVS) {
		if (civs_tecla(tecla, w, h))
			va_a(mn, MENU_INICIO, MENU_ID_CIVS);
		return;
	}
	if (mn->pantalla == MENU_JUEGO) {
		if (tecla_charla(mn, tecla) || campana_tecla(g, tecla))
			return;
		if (tecla == 'p')
			va_a(mn, MENU_PAUSA, MENU_ID_CONTINUAR);
		else if (g->en_red && (tecla == 'r' || tecla == EE_PLAY_TECLA_F5 || tecla == EE_PLAY_TECLA_F9))
			avisa_partida(mn, "Una partida en red no se reinicia, ni se guarda, ni se carga", 1);
		else if (tecla == 'r')
			pide_confirmar(mn, MENU_ID_REINICIAR);
		else if (tecla == EE_PLAY_TECLA_F5)
			guarda_rapida(mn);
		else if (tecla == EE_PLAY_TECLA_F9)
			carga_rapida(mn);
		else if (tecla == EE_PLAY_TECLA_F6 && g->campana)
			avisa_partida(mn, "En una misi\xf3n, las alianzas las lleva su guion", 1);
		else if (tecla == EE_PLAY_TECLA_F6 && dip_hay(g))
			abre_diplomacia(mn);
		else if (tecla == EE_PLAY_TECLA_F6)
			avisa_partida(mn, "Solo hay un rival: no hay con qui\xe9n pactar", 1);
		else if (!tecla_camara(g, tecla) && pulsa_tecla(g, tecla))
			va_a(mn, MENU_PAUSA, MENU_ID_CONTINUAR);
		return;
	}
	if (tecla == EE_PLAY_TECLA_ESC || (tecla == 'p' && mn->pantalla == MENU_PAUSA) ||
		(tecla == EE_PLAY_TECLA_F6 && mn->pantalla == MENU_DIPLOMACIA)) {
		vuelve(mn);
		return;
	}
	if (mn->pantalla == MENU_GUARDADAS && mn->guardando && escribe_nombre(mn, tecla))
		return;
	campo = campo_de(mn, mn->pantalla == MENU_SALA ? MENU_ID_RED_CHAT : mn->foco, &caben);
	if (campo && red_escribe(campo, caben, tecla)) {
		if (mn->pantalla == MENU_SALA)
			mn->foco = MENU_ID_RED_CHAT; /* se escriba donde se escriba */
		return;
	}
	menu_compone(mn, w, h, &geo);
	c = menu_busca_control(&geo, mn->foco);
	if (mn->pantalla == MENU_MISION) { /* arriba y abajo pasan el texto */
		int hoja = geo.relato.h * 4 / 5, linea = menu_cuerpo(&geo) * 4;
		int pasa = tecla == EE_PLAY_TECLA_ARRIBA ? -linea : tecla == EE_PLAY_TECLA_ABAJO ? linea :
			tecla == EE_PLAY_TECLA_REPAG ? -hoja : tecla == EE_PLAY_TECLA_AVPAG ? hoja : 0;

		if (pasa) {
			misiones_pasa(mn, pasa);
			return;
		}
	}
	if (tecla == EE_PLAY_TECLA_TAB) {
		mueve_foco(mn, &geo, 1);
	} else if (tecla == EE_PLAY_TECLA_INTRO) {
		if (c && c->activo)
			activa(mn, c->id);
	} else if (c && c->tipo == MENU_LISTA && !(tecla == EE_PLAY_TECLA_ARRIBA &&
		mn->pantalla == MENU_PARTIDA && mn->eleccion.mapa == 0 && menu_hay_generador())) {
		/* desde el primer mapa se sube al origen, si lo hay */
		tecla_de_lista(mn, tecla, w, h);
	} else if (tecla == EE_PLAY_TECLA_ARRIBA) {
		mueve_foco(mn, &geo, -1);
	} else if (tecla == EE_PLAY_TECLA_ABAJO) {
		mueve_foco(mn, &geo, 1);
	} else if (tecla == EE_PLAY_TECLA_IZQUIERDA || tecla == EE_PLAY_TECLA_DERECHA) {
		int paso = tecla == EE_PLAY_TECLA_DERECHA ? 1 : -1, i;

		if (c && c->activo && (c->tipo == MENU_SELECTOR || c->tipo == MENU_COLOR)) {
			cambia_valor(mn, c->id, paso);
			return;
		}
		/* entre dos botones de la misma fila */
		for (i = 0; c && i < geo.n; i++)
			if (geo.control[i].activo && geo.control[i].zona.y == c->zona.y &&
				(geo.control[i].zona.x - c->zona.x) * paso > 0) {
				mn->foco = geo.control[i].id;
				return;
			}
	}
}

/* Lleva el pulgar de la barra a la altura del raton. */
static void arrastra_lista(play_menu *mn, const menu_geo *geo, int my)
{
	int recorrido = geo->barra.h - geo->pulgar.h;
	int y = menu_max(menu_min(my - geo->barra.y - geo->pulgar.h / 2, recorrido), 0);

	if (recorrido > 0)
		*lista_primera(mn) = (y * (lista_total(mn) - geo->filas) + recorrido / 2) / recorrido;
}

/* Zona de la barra algo mas ancha que su dibujo, para acertar con el raton. */
static int en_barra(const menu_geo *geo, int mx, int my)
{
	hud_zona z = geo->barra;

	z.x -= menu_u(geo, 4);
	z.w += menu_u(geo, 8);
	return geo->barra.w > 0 && hud_dentro(&z, mx, my);
}

/* Fila de la lista bajo el raton, o -1. */
static int fila_en(const play_menu *mn, const menu_geo *geo, int mx, int my)
{
	int fila;

	if (!geo->fila || !hud_dentro(&geo->lista, mx, my) || en_barra(geo, mx, my))
		return -1;
	fila = my - geo->lista.y - menu_u(geo, 4);
	if (fila < 0 || fila >= geo->filas * geo->fila)
		return -1;
	fila = geo->primera + fila / geo->fila;
	return fila < lista_total(mn) ? fila : -1;
}

void menu_raton_mueve(play_menu *mn, int mx, int my, int w, int h)
{
	const menu_control *c;
	menu_geo geo;

	anota_tamano(mn, w, h);
	mn->raton_x = mx;
	mn->raton_y = my;
	if (mn->pantalla == MENU_JUEGO) {
		raton_mueve(mn->g, mx, my, w, h);
		return;
	}
	if (mn->pantalla == MENU_CIVS) {
		civs_raton_mueve(mx, my, w, h);
		return;
	}
	menu_compone(mn, w, h, &geo);
	if (mn->arrastra_barra) {
		arrastra_lista(mn, &geo, my);
		return;
	}
	/* el foco sigue al raton: solo hay un control marcado */
	c = control_en(&geo, mx, my);
	if (c && c->tipo != MENU_LISTA && !mn->raton_control)
		mn->foco = c->id;
}

void menu_raton_pulsa(play_menu *mn, int boton, int mx, int my, int w, int h, int aditivo)
{
	const menu_control *c;
	menu_geo geo;
	int fila;

	if (mn->pantalla == MENU_JUEGO) {
		anota_tamano(mn, w, h);
		raton_pulsa(mn->g, boton, mx, my, w, h, aditivo);
		return;
	}
	if (mn->pantalla == MENU_CIVS) {
		anota_tamano(mn, w, h);
		civs_raton_pulsa(boton, mx, my, w, h);
		return;
	}
	menu_raton_mueve(mn, mx, my, w, h);
	if (boton != EE_PLAY_BOTON_IZQUIERDO)
		return;
	menu_compone(mn, w, h, &geo);
	c = control_en(&geo, mx, my);
	if (!c)
		return;
	mn->foco = c->id;
	if (c->tipo != MENU_LISTA) {
		mn->raton_control = c->id;
		return;
	}
	if (en_barra(&geo, mx, my)) {
		mn->arrastra_barra = 1;
		arrastra_lista(mn, &geo, my);
		return;
	}
	fila = fila_en(mn, &geo, mx, my);
	if (fila >= 0)
		lista_elige(mn, fila);
}

void menu_raton_suelta(play_menu *mn, int boton, int mx, int my, int w, int h)
{
	const menu_control *c;
	menu_geo geo;
	int apretado = mn->raton_control;

	anota_tamano(mn, w, h);
	if (mn->pantalla == MENU_JUEGO) {
		raton_suelta(mn->g, boton, mx, my, w, h);
		return;
	}
	if (mn->pantalla == MENU_CIVS) {
		if (civs_raton_suelta(boton, mx, my, w, h))
			va_a(mn, MENU_INICIO, MENU_ID_CIVS);
		return;
	}
	if (boton != EE_PLAY_BOTON_IZQUIERDO)
		return;
	mn->raton_control = MENU_ID_NINGUNO;
	mn->arrastra_barra = 0;
	menu_compone(mn, w, h, &geo);
	c = control_en(&geo, mx, my);
	/* como en cualquier boton: vale si se suelta donde se apreto */
	if (!c || !apretado || c->id != apretado)
		return;
	if (c->tipo == MENU_SELECTOR) {
		hud_zona z;

		zona_valor(&geo, c, &z);
		cambia_valor(mn, c->id, mx >= z.x && mx < z.x + z.w / 2 ? -1 : 1);
	} else if (c->tipo == MENU_BOTON || c->tipo == MENU_SITIO || c->tipo == MENU_COLOR) {
		activa(mn, c->id);
	}
}

void menu_rueda(play_menu *mn, int arriba, int w, int h)
{
	anota_tamano(mn, w, h);
	if (mn->pantalla == MENU_JUEGO)
		rueda_camara(mn->g, arriba);
	else if (mn->pantalla == MENU_CIVS)
		civs_rueda(arriba, w, h);
	else if (mn->pantalla == MENU_MISION)
		misiones_pasa(mn, arriba ? -60 : 60);
	else if (mn->pantalla == MENU_GUARDADAS || mn->pantalla == MENU_RED ||
		mn->pantalla == MENU_CAMPANAS ||
		(mn->pantalla == MENU_PARTIDA && !mn->eleccion.aleatorio))
		*lista_primera(mn) = menu_max(menu_min(*lista_primera(mn) + (arriba ? -3 : 3),
			lista_total(mn) - n_filas(mn, w, h)), 0);
}

/* Lo que pide la conexion. */
static void sigue_la_red(play_menu *mn, int que)
{
	switch (que) {
	case RED_HAY_QUE_CARGAR:
		mn->carga_fichero[0] = '\0';
		mn->carga_espera = 0;
		mn->red.prepara = RED_NO;
		va_a(mn, MENU_CARGANDO, MENU_ID_NINGUNO);
		break;
	case RED_EMPIEZA:
		red_empieza(mn);
		va_a(mn, MENU_JUEGO, MENU_ID_NINGUNO);
		civs_anuncia(mn->g);
		break;
	case RED_SE_ACABA:
		menu_quita_partida(mn);
		mn->red.prepara = RED_NO;
		vuelve_a_la_red(mn, MENU_ID_RED_CREA);
		break;
	case RED_SE_CORTA:
		red_sigue_solo(mn);
		/* si ya habia acabado para el, no hay nada que seguir */
		if (!resultado_local(mn->g))
			va_a(mn, MENU_CORTADA, MENU_ID_RED_SOLO);
		break;
	default: break;
	}
}

/* Un trozo de partida. En red no la paran los menus de nadie. */
static void avanza_partida(play_menu *mn, float dt)
{
	play_game *g = mn->g;

	avanza_escaramuza(g, dt);
	if (g->dip_nota[0]) {
		snprintf(mn->dip_nota, sizeof mn->dip_nota, "%s", g->dip_nota);
		g->dip_nota[0] = '\0';
	}
	if (resultado_local(g) && !mn->red.fin_visto) {
		int ganada = g->campana && resultado_local(g) > 0;

		mn->red.fin_visto = g->en_red;
		if (ganada)
			misiones_apunta(mn);
		va_a(mn, MENU_FIN, g->en_red ? MENU_ID_CONTINUAR : ganada ? MENU_ID_SIGUIENTE :
			MENU_ID_REINICIAR);
	} else if (!g->en_red) {
		partidas_avanza(mn);
	}
	dip_avisa(g);
}

void menu_avanza(play_menu *mn, float dt)
{
	if (mn->red.r || mn->red.busca)
		sigue_la_red(mn, red_avanza(mn, dt));
	if (mn->g->red && mn->pantalla != MENU_JUEGO)
		avanza_partida(mn, dt);
	switch (mn->pantalla) {
	case MENU_JUEGO:
		avanza_partida(mn, dt);
		break;
	case MENU_CARGANDO:
		/* el primer paso deja que se vea el aviso antes de ponerse a cargar */
		if (mn->carga_espera++ > 0) {
			if (mn->red.cargada)
				break; /* se espera a los demas */
			if (mn->carga_fichero[0])
				termina_carga(mn);
			else if (mn->red.cargando)
				monta_la_de_la_red(mn);
			else
				empieza_partida(mn);
		}
		break;
	case MENU_MISION:
		misiones_avanza(mn, dt);
		break;
	case MENU_INICIO:
	case MENU_PARTIDA:
	case MENU_REGLAS:
	case MENU_CAMPANAS:
	case MENU_JUGADORES:
		mn->previa_espera -= dt;
		if (!mn->previa_estado && mn->previa_espera <= 0.0f)
			menu_lee_previa(mn);
		break;
	default: break;
	}
}

/* ---------------------------------------------------------------- dibujo */

/* Curvas de nivel del mapa elegido sobre un degradado: es el fondo de los menus
 * cuando no hay partida. La altura se toma cada cuatro pixeles y se interpola. */
#define MENU_REJILLA 4
#define MENU_CURVAS 9.0f
/* Desfase para que ninguna curva caiga justo en la altura de un llano. */
#define MENU_CURVA_0 0.37f

static void prepara_fondo(play_menu *mn, int w, int h)
{
	const ee_scn_terrain *t = &mn->previa_terreno;
	float desnivel = mn->previa_max_z - mn->previa_min_z, lado = 0.0f, x0 = 0.0f, y0 = 0.0f;
	int gw = w / MENU_REJILLA + 2, gh = h / MENU_REJILLA + 2, i, j;
	float *z = NULL;

	free(mn->fondo);
	mn->fondo = (unsigned char *)ee_malloc((size_t)w * (size_t)h * 4);
	mn->fondo_w = w;
	mn->fondo_h = h;
	if (mn->previa_estado == 1 && desnivel > 0.0f) {
		/* el mapa cubre la ventana sin deformarse */
		float por_x = (float)t->width / (float)w, por_y = (float)t->height / (float)h;

		lado = por_x < por_y ? por_x : por_y;
		x0 = ((float)t->width - lado * (float)w) * 0.5f;
		y0 = ((float)t->height - lado * (float)h) * 0.5f;
		z = (float *)ee_malloc((size_t)gw * (size_t)gh * sizeof *z);
		for (j = 0; j < gh; j++)
			for (i = 0; i < gw; i++)
				z[(size_t)j * (size_t)gw + (size_t)i] = (ee_scn_height_at(t,
					x0 + lado * (float)(i * MENU_REJILLA),
					y0 + lado * (float)(h - j * MENU_REJILLA)) - mn->previa_min_z) /
					desnivel * MENU_CURVAS + MENU_CURVA_0;
	}
	for (j = 0; j < h; j++)
		for (i = 0; i < w; i++) {
			unsigned char *p = mn->fondo + ((size_t)j * (size_t)w + (size_t)i) * 4;
			int alfa = 0, k;

			if (z) {
				const float *c = z + (size_t)(j / MENU_REJILLA) * (size_t)gw + i / MENU_REJILLA;
				float fx = (float)(i % MENU_REJILLA) / MENU_REJILLA;
				float fy = (float)(j % MENU_REJILLA) / MENU_REJILLA;
				float arriba = c[0] + (c[1] - c[0]) * fx;
				float abajo = c[gw] + (c[gw + 1] - c[gw]) * fx;
				float v = arriba + (abajo - arriba) * fy;
				/* lo que cambia por pixel: la curva mide uno de ancho */
				float dx = fabsf(c[1] - c[0]), dy = fabsf(c[gw] - c[0]);
				float cambio = (dx > dy ? dx : dy) / MENU_REJILLA;
				int nivel = (int)(v + 0.5f);
				float lejos = fabsf(v - (float)nivel);

				if (cambio > 0.0005f && lejos < cambio)
					alfa = (int)((1.0f - lejos / cambio) * (nivel % 3 ? 70.0f : 130.0f));
			}
			for (k = 0; k < 3; k++) {
				static const int cima[3] = { 22, 31, 43 }, pie[3] = { 10, 14, 20 };
				static const int linea[3] = { 96, 134, 170 };
				int base = cima[k] + (pie[k] - cima[k]) * j / h;

				p[k] = (unsigned char)(base + (linea[k] - base) * alfa / 255);
			}
			p[3] = 255;
		}
	free(z);
}

static void centra_texto(ee_framebuffer *fb, const hud_zona *z, int y, int alto, int negrita,
		uint32_t color, const char *texto)
{
	int ancho = hud_ancho_texto(texto, alto, negrita);

	(void)hud_texto_corto(fb, z->x + menu_max((z->w - ancho) / 2, 0), y, alto, negrita, color,
		texto, z->w);
}

static void pinta_control(const play_menu *mn, ee_framebuffer *fb, const menu_geo *geo,
		const menu_control *c)
{
	const hud_zona *z = &c->zona;
	int foco = c->id == mn->foco && c->activo, r = menu_u(geo, 7), alto = menu_cuerpo(geo);
	int y = z->y + (z->h - alto) / 2, margen = menu_u(geo, 14);
	uint32_t texto = c->activo ? HUD_TEXTO : HUD_TENUE;

	if (c->tipo == MENU_LISTA)
		return;
	if (c->principal && c->activo) {
		hud_redondo(fb, z->x, z->y, z->w, z->h, r, HUD_ACENTO, foco ? 255 : 205);
		texto = 0x1a1409u;
	} else {
		hud_redondo(fb, z->x, z->y, z->w, z->h, r, foco ? HUD_RELLENO_ALTO : HUD_RELLENO,
			c->activo ? 235 : 120);
	}
	if (foco)
		hud_contorno(fb, z->x, z->y, z->w, z->h, r, menu_max(menu_u(geo, 2), 1),
			c->principal ? HUD_TEXTO : HUD_ACENTO, 255);
	if (c->tipo == MENU_BOTON) {
		centra_texto(fb, z, y, alto, 1, texto, c->texto);
		return;
	}
	if (c->tipo == MENU_TEXTO) {
		char nombre[EE_RED_CHAT + 1];
		size_t caben;
		const char *campo = campo_de((play_menu *)mn, c->id, &caben);
		int x = z->x + margen + hud_ancho_texto(c->texto, alto, 0) + margen;

		if (!campo)
			campo = mn->nombre;
		snprintf(nombre, sizeof nombre, "%s%s", campo, foco ? "_" : "");
		/* si no cabe, se ve el final, que es lo que se esta escribiendo */
		for (campo = nombre; foco && *campo && hud_ancho_texto(campo, alto, 1) > z->x + z->w - margen - x;)
			campo++;
		(void)hud_texto(fb, z->x + margen, y, alto, 0, HUD_SUAVE, c->texto);
		(void)hud_texto_corto(fb, x, y, alto, 1, texto, campo, z->x + z->w - margen - x);
		return;
	}
	if (c->tipo == MENU_COLOR) {
		const ee_red_sala *s = red_sala(mn);
		int borde = menu_u(geo, 6);

		if (s)
			hud_redondo(fb, z->x + borde, z->y + borde, z->w - 2 * borde, z->h - 2 * borde,
				menu_u(geo, 4), mn->juegos[menu_juego_elegido(mn)].colores.color[
				s->sitio[c->id - MENU_ID_SALA_COLOR].color], 255);
		return;
	}
	if (c->tipo == MENU_SITIO) {
		const ee_red_sala *s = red_sala(mn);
		const ee_red_sitio *t = s ? &s->sitio[c->id - MENU_ID_SALA_QUIEN] : NULL;
		int menor = menu_menor(geo), ancho = hud_ancho_texto(c->valor, menor, 1);
		int persona = t && t->tipo == EE_RED_PERSONA;

		(void)hud_texto_corto(fb, z->x + margen, y, alto, persona, persona ? HUD_TEXTO : HUD_SUAVE,
			c->texto, z->w - 3 * margen - ancho);
		(void)hud_texto(fb, z->x + z->w - margen - ancho, z->y + (z->h - menor) / 2, menor, 1,
			!persona ? HUD_TENUE : t->comprobado > EE_RED_BIEN ? HUD_ROJO :
			t->listo && t->comprobado == EE_RED_BIEN ? HUD_VERDE : HUD_ACENTO, c->valor);
		return;
	}
	if (c->tipo == MENU_ROTULO) {
		int k = c->id - MENU_ID_DIP, lado = menu_u(geo, 18);
		const ee_sk_match *m = &mn->g->skirmish;
		int ancho = hud_ancho_texto(c->valor, alto, 1);

		hud_redondo(fb, z->x - menu_u(geo, 28), z->y + (z->h - lado) / 2, lado, lado,
			menu_u(geo, 4), color_de_equipo(mn->g, k), 255);
		(void)hud_texto_corto(fb, z->x + margen, y, alto, 0, HUD_TEXTO, c->texto,
			z->w - 3 * margen - ancho);
		(void)hud_texto(fb, z->x + z->w - margen - ancho, y, alto, 1,
			m->alianzas.propuesta[k][mi_equipo] ? HUD_ACENTO : ee_sk_eliminado(m, k) ? HUD_TENUE :
			ee_sk_enemigos(m, mi_equipo, k) ? HUD_ROJO : HUD_SUAVE, c->valor);
		return;
	}
	if (c->id >= MENU_ID_TIPO && c->id < MENU_ID_TIPO + EE_SK_TEAMS) {
		int k = c->id - MENU_ID_TIPO, lado = menu_u(geo, 18);
		ee_colores colores = mn->juegos[menu_juego_elegido(mn)].colores;
		int del_mapa = !mn->eleccion.aleatorio && mn->eleccion.del_mapa && mn->reparto.con_bandos;

		if (del_mapa)
			ee_escenario_colores(&mn->reparto, &mn->juegos[menu_juego_elegido(mn)].colores, &colores);
		hud_redondo(fb, z->x - menu_u(geo, 28), z->y + (z->h - lado) / 2, lado, lado,
			menu_u(geo, 4), del_mapa || cuantos_jugadores(&mn->eleccion) > 2 ?
			colores.color[k] : k ? HUD_RIVAL : HUD_PROPIO, 255);
	}
	(void)hud_texto_corto(fb, z->x + margen, y, alto, 0, HUD_SUAVE, c->texto,
		z->w * 38 / 100 - margen);
	{
		hud_zona v;
		int flecha = menu_u(geo, 24);
		uint32_t color = foco ? HUD_ACENTO : HUD_TENUE;

		zona_valor(geo, c, &v);
		(void)hud_texto(fb, v.x + menu_u(geo, 8), y, alto, 1, color, "<");
		(void)hud_texto(fb, v.x + v.w - menu_u(geo, 14) - alto / 3, y, alto, 1, color, ">");
		v.x += flecha;
		v.w -= 2 * flecha;
		centra_texto(fb, &v, y, alto, 1, texto, c->valor);
	}
}

/* Lo que se escribe en una fila: a la izquierda el nombre y a la derecha lo demas. 0 si es una
 * partida que no se puede cargar. */
static int textos_fila(const play_menu *mn, int fila, const char **nombre, char *resto, size_t n)
{
	const menu_guardada *p;

	if (mn->pantalla == MENU_RED) {
		static char titulo[EE_RED_NOMBRE + 12];
		const ee_red_partida *lista;
		char mapa[64];

		resto[0] = titulo[0] = '\0';
		*nombre = titulo;
		if (fila >= (int)red_partidas(mn, &lista))
			return 0;
		snprintf(titulo, sizeof titulo, "%s", lista[fila].titulo);
		menu_a_latin1(lista[fila].mapa, mapa, sizeof mapa);
		snprintf(resto, n, "%.40s   %d de %d   %s", mapa, lista[fila].personas, lista[fila].sitios,
			lista[fila].version != EE_RED_VERSION ? "otra versi\xf3n" : lista[fila].empezada ?
			"empezada" : lista[fila].ip);
		return lista[fila].version == EE_RED_VERSION && !lista[fila].empezada;
	}
	if (mn->pantalla == MENU_CAMPANAS) {
		int superada = misiones_superada(mn, mn->eleccion.campana, fila);

		*nombre = misiones_titulo(mn, mn->eleccion.campana, fila);
		if (superada >= 0)
			snprintf(resto, n, "Superada (%s)", misiones_dificultad(superada));
		else
			resto[0] = '\0';
		return 1;
	}
	if (mn->pantalla != MENU_GUARDADAS) {
		*nombre = mn->mapas[fila].nombre;
		snprintf(resto, n, "%s", mn->mapas[fila].grupo);
		return 1;
	}
	resto[0] = '\0';
	*nombre = "Partida nueva";
	if (fila < mn->guardando)
		return 1;
	p = &mn->guardadas[fila - mn->guardando];
	*nombre = p->nombre;
	if (p->vale)
		snprintf(resto, n, "%.32s   \xc9poca %d   %d min   %s", p->mapa, p->epoca + 1, p->minutos,
			p->dia);
	else
		snprintf(resto, n, "No se puede leer");
	return p->vale;
}

static void pinta_lista(const play_menu *mn, ee_framebuffer *fb, const menu_geo *geo)
{
	const hud_zona *l = &geo->lista;
	int alto = menu_cuerpo(geo), menor = menu_menor(geo), pad = menu_u(geo, 4), i;
	int ancho = l->w - 2 * pad - (geo->barra.w ? geo->barra.w + pad : 0);
	int bajo = fila_en(mn, geo, mn->raton_x, mn->raton_y);

	hud_panel(fb, l, menu_u(geo, 8));
	if ((mn->foco == MENU_ID_LISTA || mn->foco == MENU_ID_MISIONES || mn->foco == MENU_ID_PARTIDAS || mn->foco == MENU_ID_RED_LISTA))
		hud_contorno(fb, l->x, l->y, l->w, l->h, menu_u(geo, 8), 1, HUD_ACENTO, 170);
	for (i = 0; i < geo->filas && geo->primera + i < lista_total(mn); i++) {
		int k = geo->primera + i, y = l->y + pad + i * geo->fila;
		const char *nombre;
		char resto[128];
		int elegido = k == lista_elegida(mn), vale = textos_fila(mn, k, &nombre, resto, sizeof resto);
		int grupo = hud_ancho_texto(resto, menor, 0);

		if (elegido)
			hud_redondo(fb, l->x + pad, y, ancho, geo->fila, menu_u(geo, 5), HUD_ACENTO, 60);
		else if (k == bajo)
			hud_redondo(fb, l->x + pad, y, ancho, geo->fila, menu_u(geo, 5), HUD_RELLENO,
				200);
		(void)hud_texto_corto(fb, l->x + pad + menu_u(geo, 8), y + (geo->fila - alto) / 2, alto,
			0, !vale ? HUD_TENUE : elegido ? HUD_ACENTO : HUD_TEXTO, nombre,
			ancho - grupo - menu_u(geo, 26));
		(void)hud_texto(fb, l->x + pad + ancho - grupo - menu_u(geo, 8),
			y + (geo->fila - menor) / 2, menor, 0, HUD_TENUE, resto);
	}
	if (geo->barra.w) {
		const hud_zona *b = &geo->barra, *p = &geo->pulgar;

		hud_redondo(fb, b->x, b->y, b->w, b->h, b->w / 2, HUD_RELLENO, 160);
		hud_redondo(fb, p->x, p->y, p->w, p->h, p->w / 2,
			mn->arrastra_barra ? HUD_ACENTO : HUD_TENUE, 255);
	}
}

static void pinta_previa(const play_menu *mn, ee_framebuffer *fb, const menu_geo *geo)
{
	const hud_zona *p = &geo->previa;
	const ee_scn_terrain *t = &mn->previa_terreno;
	hud_zona m = geo->mapa;
	int x = m.x + m.w + menu_u(geo, 12), ancho = p->x + p->w - x - menu_u(geo, 8);
	int alto = menu_cuerpo(geo), menor = menu_menor(geo), y = p->y + menu_u(geo, 14);
	char linea[96];

	hud_panel(fb, p, menu_u(geo, 8));
	hud_rect(fb, m.x, m.y, m.w, m.h, HUD_APAGADO, 255);
	if (mn->previa_estado == 1 && t->width && t->height) {
		/* centrado y con la proporcion del mapa */
		if (t->width >= t->height)
			m.h = menu_max((int)((int64_t)m.w * t->height / t->width), 1);
		else
			m.w = menu_max((int)((int64_t)m.h * t->width / t->height), 1);
		m.x += (geo->mapa.w - m.w) / 2;
		m.y += (geo->mapa.h - m.h) / 2;
		hud_terreno(fb, &m, t, NULL, mn->previa_min_z, mn->previa_max_z);
	}
	(void)hud_texto_corto(fb, x, y, alto, 1, HUD_TEXTO, mn->pantalla == MENU_CAMPANAS ?
		misiones_titulo(mn, mn->eleccion.campana, mn->eleccion.mision) : menu_nombre_elegido(mn), ancho);
	y += menu_u(geo, 22);
	if (!mn->eleccion.aleatorio && mn->n_mapas) {
		const menu_mapa *mapa = &mn->mapas[mn->eleccion.mapa];

		(void)hud_texto_corto(fb, x, y, menor, 0, HUD_SUAVE, mn->juegos[mapa->juego].nombre,
			ancho);
		y += menu_u(geo, 18);
	}
	if (mn->previa_estado > 0) {
		unsigned long lado = (unsigned long)lado_generador(&mn->eleccion);

		snprintf(linea, sizeof linea, "%lu x %lu celdas",
			mn->previa_estado == 1 ? (unsigned long)t->width : lado,
			mn->previa_estado == 1 ? (unsigned long)t->height : lado);
		(void)hud_texto_corto(fb, x, y, menor, 0, HUD_SUAVE, linea, ancho);
	}
	if ((!mn->eleccion.aleatorio || mn->previa_estado == 2) && mn->pantalla != MENU_CAMPANAS)
		(void)hud_texto_corto(fb, x, p->y + p->h - menu_u(geo, 14) - menor, menor, 0, HUD_TENUE,
			mn->eleccion.aleatorio ? "Se genera al empezar" : "Sin guiones de campa\xf1" "a",
			ancho);
}

/* A que se juega y donde se entra; y los ultimos mensajes. */
static void pinta_sala(const play_menu *mn, ee_framebuffer *fb, const menu_geo *geo)
{
	const ee_red_sala *s = red_sala(mn);
	const play_red *red = &mn->red;
	int menor = menu_menor(geo), alto = menu_cuerpo(geo), linea = menu_u(geo, 15), k, y;
	char texto[240], mapa[64], maravillas[64] = "", epoca[24];

	if (!s) {
		(void)hud_texto(fb, geo->resumen.x, geo->resumen.y, alto, 1, HUD_TEXTO, "Conectando...");
		return;
	}
	menu_a_latin1(s->opciones.partida.mapa, mapa, sizeof mapa);
	if (s->opciones.partida.maravillas)
		snprintf(maravillas, sizeof maravillas, ". Se gana con %d maravillas durante %d min",
			s->opciones.partida.maravillas, s->opciones.partida.maravillas_minutos ?
			s->opciones.partida.maravillas_minutos : EE_SK_MARAVILLAS_MINUTOS);
	if (s->opciones.partida.epoca_partida == EE_ESCENARIO_EPOCA)
		snprintf(epoca, sizeof epoca, "\xc9pocas del mapa");
	else
		snprintf(epoca, sizeof epoca, "\xc9poca %d", s->opciones.partida.epoca_partida + 1);
	snprintf(texto, sizeof texto, "%s: %s. %s%s. M\xe1x. %d unidades%s%s%s", s->opciones.titulo,
		mapa, epoca,
		s->opciones.partida.epoca_final ? ", con l\xedmite" : "", s->opciones.partida.limite_unidades,
		s->opciones.partida.exploracion == EE_SK_MAPA_POR_EXPLORAR ? ". Por explorar" : "", maravillas,
		s->opciones.reglas_extra ? ". Reglas extra" : "");
	(void)hud_texto_corto(fb, geo->resumen.x, geo->resumen.y, alto, 1, HUD_TEXTO, texto, geo->resumen.w);
	if (ee_red_anfitrion(mn->red.r))
		red_texto_direcciones(mn, texto, sizeof texto);
	else
		snprintf(texto, sizeof texto, "Elige color, civilizaci\xf3n y bando. Un sitio que no sea de nadie "
			"se puede coger con un clic");
	(void)hud_texto_corto(fb, geo->resumen.x, geo->resumen.y + menu_u(geo, 20), menor, 0, HUD_SUAVE,
		texto, geo->resumen.w);
	for (k = menu_max(red->n_mensajes - 4, 0), y = geo->charla.y; k < red->n_mensajes; k++, y += linea)
		(void)hud_texto_corto(fb, geo->charla.x, y, menor, 0, red->mensaje[k].quien < 0 ? HUD_TENUE :
			HUD_TEXTO, red->mensaje[k].texto, geo->charla.w);
}

/* Lo que cuenta la tabla del final de cada jugador, y donde acaba cada columna, en tanto por
 * mil del ancho. */
enum { FIN_EPOCA, FIN_UNIDADES, FIN_PERDIDAS, FIN_EDIFICIOS, FIN_CAIDOS, FIN_TECNOLOGIAS, FIN_RECURSOS,
	FIN_COLUMNAS };
static const struct {
	const char *arriba, *abajo;
	int fin;
} fin_columna[FIN_COLUMNAS] = {
	{ "", "\xc9poca", 370 }, { "Unidades", "creadas", 475 }, { "Unidades", "perdidas", 580 },
	{ "Edificios", "hechos", 680 }, { "Edificios", "perdidos", 772 },
	{ "", "Tecnolog\xed" "as", 902 }, { "Recursos", "recogidos", 1000 }
};

static void valor_del_final(const ee_sk_match *m, int k, int columna, char *d, size_t n)
{
	unsigned long v = 0;

	switch (columna) {
	case FIN_EPOCA:
		snprintf(d, n, "%s", hud_etiqueta(ee_economy_epoch_name(m->epoch[k])));
		return;
	case FIN_UNIDADES: v = m->creadas[k]; break;
	case FIN_PERDIDAS: v = m->perdidas[k]; break;
	case FIN_EDIFICIOS: v = m->construidos[k]; break;
	case FIN_CAIDOS: v = m->derribados[k]; break;
	case FIN_TECNOLOGIAS: v = m->investigadas[k]; break;
	default: v = (unsigned long)(m->recogido[k] + 0.5f); break;
	}
	snprintf(d, n, "%lu", v);
}

/* De (x0, y0) a (x1, y1), columna a columna: la grafica siempre va hacia la derecha. */
static void linea_grafica(ee_framebuffer *fb, int x0, int y0, int x1, int y1, int grosor,
		uint32_t color)
{
	int x, antes = y0;

	for (x = x0; x <= x1; x++) {
		int y = x1 > x0 ? y0 + (y1 - y0) * (x - x0) / (x1 - x0) : y1;
		int arriba = y < antes ? y : antes, abajo = y < antes ? antes : y;

		hud_rect(fb, x, arriba - grosor / 2, 1, abajo - arriba + grosor, color, 255);
		antes = y;
	}
}

/* Las unidades en pie de cada jugador a lo largo de la partida; la del de aqui, encima. */
static void pinta_grafica(const play_menu *mn, ee_framebuffer *fb, const menu_geo *geo,
		const hud_zona *z)
{
	const ee_sk_match *m = &mn->g->skirmish;
	int n = m->historia_n, menor = menu_menor(geo), k, j, vuelta;
	int x = z->x + menu_u(geo, 34), w = z->w - menu_u(geo, 44);
	int y = z->y + menu_u(geo, 24), h = z->h - menu_u(geo, 42);
	uint32_t tope = 4;
	char texto[32];

	hud_redondo(fb, z->x, z->y, z->w, z->h, menu_u(geo, 8), HUD_APAGADO, 230);
	(void)hud_texto(fb, z->x + menu_u(geo, 10), z->y + menu_u(geo, 8), menor, 0, HUD_SUAVE,
		"Unidades en pie");
	for (k = 0; k < jugadores_del_final(mn->g); k++)
		for (j = 0; j < n; j++)
			if (m->historia[k][j] > tope)
				tope = m->historia[k][j];
	tope = (tope + 3u) / 4u * 4u;
	for (j = 0; j <= 2; j++) {
		int linea = y + h * j / 2;

		hud_rect(fb, x, linea, w, 1, HUD_BORDE, 26);
		snprintf(texto, sizeof texto, "%lu", (unsigned long)(tope * (uint32_t)(2 - j) / 2u));
		(void)hud_texto(fb, x - menu_u(geo, 6) - hud_ancho_texto(texto, menor, 0),
			linea - menor / 2, menor, 0, HUD_TENUE, texto);
	}
	(void)hud_texto(fb, x, y + h + menu_u(geo, 6), menor, 0, HUD_TENUE, "00:00");
	snprintf(texto, sizeof texto, "%02d:%02d", (int)(m->time / 60.0f), (int)m->time % 60);
	(void)hud_texto(fb, x + w - hud_ancho_texto(texto, menor, 0), y + h + menu_u(geo, 6), menor, 0,
		HUD_TENUE, texto);
	for (vuelta = 0; vuelta < 2; vuelta++)
		for (k = 0; k < jugadores_del_final(mn->g); k++) {
			uint32_t color = color_de_equipo(mn->g, k);
			int grosor = menu_max(menu_u(geo, k == mi_equipo ? 3 : 2), 1);

			if ((k == mi_equipo) != vuelta)
				continue;
			for (j = 1; j < n; j++)
				linea_grafica(fb, x + w * (j - 1) / (n - 1),
					y + h - (int)((uint32_t)h * m->historia[k][j - 1] / tope), x + w * j / (n - 1),
					y + h - (int)((uint32_t)h * m->historia[k][j] / tope), grosor, color);
		}
}

static void pinta_fin(const play_menu *mn, ee_framebuffer *fb, const menu_geo *geo)
{
	const ee_sk_match *m = &mn->g->skirmish;
	const hud_zona *p = &geo->panel, *z = &geo->nota;
	int gana = resultado_local(mn->g) > 0, menor = menu_menor(geo), cuerpo = menu_cuerpo(geo);
	int fila = menu_u(geo, FIN_FILA), k, c, y, caidos = 0, rivales = 0, n = jugadores_del_final(mn->g);
	uint32_t color = gana ? HUD_VERDE : HUD_ROJO;
	char texto[160];
	hud_zona grafica;

	for (k = 0; k < n; k++)
		if (ee_sk_enemigos(m, mi_equipo, k)) {
			rivales++;
			caidos += ee_sk_eliminado(m, k) != 0;
		}
	/* banda del color del resultado */
	hud_redondo(fb, p->x + menu_u(geo, 22), p->y + menu_u(geo, 58), p->w - 2 * menu_u(geo, 22),
		menu_max(menu_u(geo, 2), 1), 0, color, 200);
	if (mn->g->campana)
		snprintf(texto, sizeof texto, gana ? "Misi\xf3n superada (%s)" : "No has cumplido la misi\xf3n (%s)",
			misiones_dificultad(mn->g->dificultad));
	else if (maravillas_final(mn->g, texto, sizeof texto))
		;
	else if (gana)
		snprintf(texto, sizeof texto, rivales == 1 ? "Has derrotado a tu rival" :
			"Has derrotado a tus %d rivales", rivales);
	else if (caidos)
		snprintf(texto, sizeof texto, "Tu imperio ha ca\xed" "do, pero te llevaste a %d de %d",
			caidos, rivales);
	else
		snprintf(texto, sizeof texto, "Tu imperio ha ca\xed" "do");
	(void)hud_texto_corto(fb, z->x, z->y, cuerpo, 0, HUD_TEXTO, texto, z->w);
	/* arriba a la derecha, donde y cuanto */
	c = z->x + z->w / 2;
	snprintf(texto, sizeof texto, "%d:%02d:%02d", (int)(m->time / 3600.0f),
		(int)(m->time / 60.0f) % 60, (int)m->time % 60);
	(void)hud_texto(fb, z->x + z->w - hud_ancho_texto(texto, cuerpo, 1), geo->titulo_y, cuerpo, 1,
		HUD_TEXTO, texto);
	k = menu_min(hud_ancho_texto(menu_nombre_elegido(mn), menor, 0), z->x + z->w - c);
	(void)hud_texto_corto(fb, z->x + z->w - k, geo->titulo_y + cuerpo + menu_u(geo, 6), menor, 0,
		HUD_SUAVE, menu_nombre_elegido(mn), k + 1);

	grafica.x = z->x;
	grafica.y = z->y + menu_u(geo, 20);
	grafica.w = z->w;
	grafica.h = menu_u(geo, FIN_GRAFICA);
	pinta_grafica(mn, fb, geo, &grafica);

	y = grafica.y + grafica.h + menu_u(geo, 10);
	for (c = 0; c < FIN_COLUMNAS; c++) {
		int fin = z->x + z->w * fin_columna[c].fin / 1000 - menu_u(geo, 6);

		(void)hud_texto(fb, fin - hud_ancho_texto(fin_columna[c].arriba, menor, 0), y, menor, 0,
			HUD_TENUE, fin_columna[c].arriba);
		(void)hud_texto(fb, fin - hud_ancho_texto(fin_columna[c].abajo, menor, 0),
			y + menor + menu_u(geo, 3), menor, 0, HUD_TENUE, fin_columna[c].abajo);
	}
	y += menu_u(geo, FIN_CABECERA);
	for (k = 0; k < n; k++, y += fila) {
		int mio = k == mi_equipo, cae = ee_sk_eliminado(m, k) != 0, lado = menu_u(geo, 9);
		int ty = y + (fila - menu_u(geo, 2) - menor) / 2, x = z->x + menu_u(geo, 8);

		hud_redondo(fb, z->x, y, z->w, fila - menu_u(geo, 2), menu_u(geo, 5),
			mio ? HUD_RELLENO_ALTO : HUD_RELLENO, mio ? 235 : 130);
		hud_redondo(fb, x, y + (fila - menu_u(geo, 2) - lado) / 2, lado, lado, menu_u(geo, 2),
			color_de_equipo(mn->g, k), 255);
		x += lado + menu_u(geo, 7);
		if (mio && !mn->g->en_red)
			snprintf(texto, sizeof texto, "T\xfa");
		else
			nombre_de_jugador(mn->g, k, texto, sizeof texto);
		(void)hud_texto_corto(fb, x, ty, menor, mio, cae ? HUD_SUAVE : HUD_TEXTO, texto,
			z->x + z->w * 205 / 1000 - x);
		for (c = 0; c < FIN_COLUMNAS; c++) {
			int fin = z->x + z->w * fin_columna[c].fin / 1000 - menu_u(geo, 6), ancho;
			int cabe = fin - z->x - z->w * (c ? fin_columna[c - 1].fin : 210) / 1000;

			valor_del_final(m, k, c, texto, sizeof texto);
			ancho = menu_min(hud_ancho_texto(texto, menor, mio), cabe);
			(void)hud_texto_corto(fb, fin - ancho, ty, menor, mio,
				cae ? HUD_SUAVE : HUD_TEXTO, texto, ancho + 1);
		}
	}
}

static const char *titulo_de(const play_menu *mn)
{
	switch (mn->pantalla) {
	case MENU_INICIO: return "Empire Earth";
	case MENU_PARTIDA:
		return mn->red.prepara == RED_CREA ? "Nueva partida en red" :
			mn->red.prepara == RED_CAMBIA ? "Opciones de la partida" : "Nueva escaramuza";
	case MENU_OPCIONES: return "Opciones";
	case MENU_CAMPANAS: return "Campa\xf1" "as";
	case MENU_MISION: return misiones_titulo(mn, mn->eleccion.campana, mn->eleccion.mision);
	case MENU_REGLAS: return "Reglas extra";
	case MENU_JUGADORES: return "Jugadores y bandos";
	case MENU_PAUSA: /* en red, abrir el menu no la para */
		return mn->g->en_red && mn->g->red && ee_red_parada(mn->g->red) < 0 ? "Partida en red" :
			"Partida en pausa";
	case MENU_DIPLOMACIA: return "Diplomacia";
	case MENU_CONFIRMA:
		return textos_confirma[que_confirma(mn)].titulo;
	case MENU_GUARDADAS: return mn->guardando ? "Guardar la partida" : "Cargar una partida";
	case MENU_FIN: return resultado_local(mn->g) > 0 ? "Victoria" : "Derrota";
	case MENU_RED: return mn->red.relay[0] ? "Multijugador" : "Multijugador en red local";
	case MENU_SALA: return "Sala de la partida";
	case MENU_CORTADA: return "Partida en red cortada";
	default: return "";
	}
}

#define MENU_SIN_ENEMIGO "Est\xe1n todos en tu bando: hace falta un enemigo"

/* Texto fijo de la nota de cada pantalla, o "". */
static const char *nota_de(const play_menu *mn)
{
	switch (mn->pantalla) {
	case MENU_PARTIDA:
		if (mn->error[0] || !mn->n_juegos)
			return mn->error;
		if (!mn->red.prepara && !hay_enemigo(&mn->eleccion))
			return MENU_SIN_ENEMIGO;
		if (epocas_del_mapa(&mn->eleccion))
			return "Cada uno empieza en su \xe9poca del mapa";
		return mn->juegos[menu_juego_elegido(mn)].con_tropas & (1u << mn->eleccion.epoca) ? "" :
			"A\xfan no hay tropas de tierra en esta \xe9poca";
	case MENU_OPCIONES:
		if (dibujo_motivo()[0]) {
			static char motivo[240];

			snprintf(motivo, sizeof motivo, "Sin tarjeta: %s", dibujo_motivo());
			return motivo;
		}
		return "Se recuerdan entre sesiones.";
	case MENU_JUGADORES:
		if (mn->foco >= MENU_ID_CIV && mn->foco < MENU_ID_CIV + EE_SK_TEAMS) {
			static char poder[160];

			civs_poder(mn, mn->eleccion.civ[mn->foco - MENU_ID_CIV], poder, sizeof poder);
			if (poder[0])
				return poder;
		}
		return !hay_enemigo(&mn->eleccion) ? MENU_SIN_ENEMIGO : !mn->eleccion.aleatorio ?
			cuantos_jugadores(&mn->eleccion) == 2 ? "En este mapa juegan dos." :
			mn->eleccion.bandos_a_mano ? "Los del mismo bando empiezan aliados." :
			mn->reparto.sin_enemigos ?
			"En este mapa no tienes enemigos sin los guiones: aqu\xed van todos contra ti." :
			"Cada uno empieza con las alianzas del mapa." : cuantos_jugadores(&mn->eleccion) > 2 ?
			mn->eleccion.alianzas_libres ?
			"Los del mismo bando empiezan aliados. En la partida, F6 abre la diplomacia." :
			"Los del mismo bando son aliados y salen juntos." :
			caben_jugadores(&mn->eleccion) > 2 ? "" : "En este mapa no caben m\xe1s.";
	case MENU_REGLAS:
		return mn->foco >= MENU_ID_REGLA && mn->foco < MENU_ID_REGLA + CUANTOS(menu_reglas) ?
			menu_reglas[mn->foco - MENU_ID_REGLA].explica : "No son del juego original.";
	case MENU_DIPLOMACIA: return mn->dip_nota[0] ? mn->dip_nota : dip_ayuda(mn->g);
	case MENU_RED:
		return mn->red.por_que[0] ? mn->red.por_que : mn->red.relay_puesto ?
			"Relay guardado. Ya puedes crear por internet, o escribir un c\xf3" "digo." : !mn->red.busca ? "" : lista_total(mn) ?
			"Elige una partida y pulsa Entrar." : "Buscando partidas en la red...";
	case MENU_SALA: {
		static char falta[160];

		red_texto_falta(mn, falta, sizeof falta);
		return mn->red.por_que[0] ? mn->red.por_que : falta;
	}
	case MENU_CORTADA: return mn->red.por_que;
	case MENU_CAMPANAS: {
		static char cuantas[96];

		if (mn->error[0])
			return mn->error;
		snprintf(cuantas, sizeof cuantas, "Superadas: %d de %d misiones.",
			misiones_superadas(mn, mn->eleccion.campana), misiones_cuantas(mn, mn->eleccion.campana));
		return cuantas;
	}
	case MENU_CONFIRMA:
		if (mn->confirma_accion == MENU_ID_SALA_EXPULSA)
			return "Puede volver a entrar mientras haya sitio.";
		if (mn->g->red)
			return ee_red_anfitrion(mn->g->red) && ee_red_conectados(mn->g->red) ?
				"Eres el anfitri\xf3n: los dem\xe1s dejar\xe1n de jugar juntos." :
				"Tu civilizaci\xf3n la llevar\xe1 el ordenador.";
		if (mn->confirma_accion == MENU_ID_GUARDA_YA)
			return "La que hay guardada se cambiar\xe1 por esta.";
		if (mn->confirma_accion == MENU_ID_BORRA)
			return "No se puede deshacer.";
		if (mn->partidas[0] && !mn->g->en_red && (mn->confirma_accion == MENU_ID_PRINCIPAL ||
			mn->confirma_accion == MENU_ID_SALIR))
			return "Quedar\xe1 guardada como autom\xe1tica.";
		return "Se perder\xe1 la partida en curso.";
	case MENU_GUARDADAS:
		if (mn->error[0])
			return mn->error;
		if (guardada_elegida(mn) && !guardada_elegida(mn)->vale)
			return guardada_elegida(mn)->motivo;
		return mn->guardando || mn->n_guardadas ? "" : "No hay ninguna partida guardada.";
	default: return "";
	}
}

/* Recordatorio de las teclas, al pie. */
static const char *pie_de(const play_menu *mn)
{
	switch (mn->pantalla) {
	case MENU_PARTIDA:
	case MENU_REGLAS:
	case MENU_JUGADORES:
	case MENU_DIPLOMACIA:
		return "Flechas: elegir   Tab: siguiente   Intro: aceptar   Esc: volver";
	case MENU_GUARDADAS:
		return mn->guardando ? "Escribe el nombre   Intro: guardar   Tab: siguiente   Esc: volver" :
			"Flechas: elegir   Intro: cargar   Tab: siguiente   Esc: volver";
	case MENU_INICIO: return "Flechas: elegir   Intro: aceptar";
	case MENU_CAMPANAS: return "Flechas: misi\xf3n y campa\xf1" "a   Tab: siguiente   Intro: ver   Esc: volver";
	case MENU_MISION: return "Flechas o rueda: pasar el texto   Tab: siguiente   Intro: aceptar   Esc: volver";
	case MENU_RED: return "Tab: siguiente   Intro: aceptar   Esc: volver";
	case MENU_SALA: return "Clic o flechas: elegir   Escribe e Intro: mensaje   Esc: salir";
	default: return "";
	}
}

/* La nota en una linea o, donde hay alto, en dos: lo que va en la primera. */
static size_t nota_primera(const menu_geo *geo, const char *texto, int alto)
{
	char linea[200];
	size_t n = strlen(texto);

	if (geo->nota.h < menu_u(geo, 40) || hud_ancho_texto(texto, alto, 0) <= geo->nota.w)
		return n;
	while (n > 0) {
		while (n > 0 && texto[--n] != ' ')
			;
		snprintf(linea, sizeof linea, "%.*s", (int)n, texto);
		if (hud_ancho_texto(linea, alto, 0) <= geo->nota.w)
			break;
	}
	return n ? n : strlen(texto);
}

int menu_textos_caben(const play_menu *mn, int w, int h)
{
	menu_geo geo;
	int i, alto, menor;

	if (mn->pantalla == MENU_CIVS)
		return civs_textos_caben(w, h);
	menu_compone(mn, w, h, &geo);
	alto = menu_cuerpo(&geo);
	menor = menu_menor(&geo);
	for (i = 0; i < geo.n; i++) {
		const menu_control *c = &geo.control[i];

		if (c->tipo == MENU_SITIO && hud_ancho_texto(c->valor, menor, 1) > c->zona.w / 2)
			return -1;
		/* los nombres del mapa que no caben se cortan, pero no hasta quedar en nada */
		if (c->tipo == MENU_ROTULO && hud_ancho_texto(c->valor, alto, 1) >
			c->zona.w * 2 / 3 - 3 * menu_u(&geo, 14))
			return -1;
		if (c->tipo == MENU_BOTON && hud_ancho_texto(c->texto, alto, 1) >
			c->zona.w - 2 * menu_u(&geo, 8))
			return -1;
		if (c->tipo == MENU_SELECTOR) {
			hud_zona v;

			zona_valor(&geo, c, &v);
			if ((hud_ancho_texto(c->texto, alto, 0) >
				c->zona.w * 38 / 100 - menu_u(&geo, 14) &&
				(c->id < MENU_ID_TIPO || c->id >= MENU_ID_TIPO + EE_SK_TEAMS)) ||
				hud_ancho_texto(c->valor, alto, 1) > v.w - 2 * menu_u(&geo, 24))
				return -1;
		}
	}
	if (hud_ancho_texto(titulo_de(mn), geo.titulo_alto, 1) >
		(geo.panel.w ? geo.panel.w - 2 * menu_u(&geo, 22) : w - geo.titulo_x))
		return -1;
	if (geo.nota.w) {
		const char *nota = nota_de(mn);
		size_t n = nota_primera(&geo, nota, menor);

		if (hud_ancho_texto(nota[n] ? nota + n + 1 : nota, menor, 0) > geo.nota.w)
			return -1;
	}
	return hud_ancho_texto(pie_de(mn), menor, 0) > w - 2 * menu_u(&geo, 24) ? -1 : 0;
}

void menu_pinta(play_menu *mn, ee_framebuffer *fb)
{
	menu_geo geo;
	hud_zona todo;
	int i, menor;
	uint32_t color = HUD_TEXTO;

	anota_tamano(mn, fb->width, fb->height);
	if (mn->hay_partida)
		render_escaramuza(mn->g, fb);
	if (mn->pantalla == MENU_JUEGO) {
		if (mn->g->en_red || !mn->g->skirmish.guion)
			red_pinta(mn, fb);
		return;
	}
	if (mn->hay_partida) {
		/* la lista ocupa la ventana: debajo no se tiene que leer el HUD */
		hud_rect(fb, 0, 0, fb->width, fb->height, 0x080b10u,
			mn->pantalla == MENU_GUARDADAS || mn->pantalla == MENU_DIPLOMACIA ? 236 : 140);
	} else {
		if (!mn->fondo || mn->fondo_w != fb->width || mn->fondo_h != fb->height)
			prepara_fondo(mn, fb->width, fb->height);
		memcpy(fb->color, mn->fondo, (size_t)fb->width * (size_t)fb->height * 4);
	}
	if (mn->pantalla == MENU_CIVS) {
		civs_pinta(fb);
		return;
	}
	menu_compone(mn, fb->width, fb->height, &geo);
	menor = menu_menor(&geo);
	todo.x = todo.y = 0;
	todo.w = fb->width;
	todo.h = fb->height;
	if (mn->pantalla == MENU_CARGANDO) {
		centra_texto(fb, &todo, fb->height / 2 - menu_u(&geo, 26), menu_u(&geo, 18), 1,
			HUD_TEXTO, "Cargando");
		centra_texto(fb, &todo, fb->height / 2 + menu_u(&geo, 8), menu_cuerpo(&geo), 0,
			HUD_SUAVE, mn->red.cargada ? "Esperando a los dem\xe1s" :
			mn->carga_fichero[0] ? mn->carga_nombre : mn->eleccion.con_guion ?
			misiones_titulo(mn, mn->eleccion.campana, mn->eleccion.mision) : menu_nombre_elegido(mn));
		return;
	}
	if (geo.panel.w) {
		hud_redondo(fb, geo.panel.x, geo.panel.y, geo.panel.w, geo.panel.h, menu_u(&geo, 12),
			HUD_FONDO, 240);
		hud_contorno(fb, geo.panel.x, geo.panel.y, geo.panel.w, geo.panel.h, menu_u(&geo, 12),
			1, HUD_BORDE, 40);
	}
	if (mn->pantalla == MENU_FIN)
		color = resultado_local(mn->g) > 0 ? HUD_VERDE : HUD_ROJO;
	(void)hud_texto(fb, geo.titulo_x, geo.titulo_y, geo.titulo_alto, 1, color, titulo_de(mn));
	if (mn->pantalla == MENU_INICIO)
		(void)hud_texto(fb, geo.titulo_x + menu_u(&geo, 2), geo.titulo_y - menu_u(&geo, 26),
			menu_cuerpo(&geo), 1, HUD_ACENTO, "Motor libre");
	if (geo.lista.w)
		pinta_lista(mn, fb, &geo);
	if (geo.previa.w)
		pinta_previa(mn, fb, &geo);
	if (geo.relato.w) {
		hud_zona dentro = geo.relato;
		int borde = menu_u(&geo, 14);

		hud_panel(fb, &geo.relato, menu_u(&geo, 8));
		dentro.x += borde;
		dentro.y += borde;
		dentro.w -= 2 * borde + menu_u(&geo, 8);
		dentro.h -= 2 * borde;
		misiones_pinta(mn, fb, &dentro, menu_cuerpo(&geo));
	}
	for (i = 0; i < geo.n; i++)
		pinta_control(mn, fb, &geo, &geo.control[i]);
	if (mn->pantalla == MENU_SALA)
		pinta_sala(mn, fb, &geo);
	if (mn->pantalla == MENU_FIN)
		pinta_fin(mn, fb, &geo);
	else if (geo.nota.w) {
		const char *nota = nota_de(mn);
		size_t n = nota_primera(&geo, nota, menor);
		uint32_t tinta = mn->pantalla == MENU_RED || mn->pantalla == MENU_SALA ?
			mn->red.por_que[0] ? HUD_ROJO : HUD_ACENTO : mn->pantalla != MENU_PARTIDA &&
			!(mn->pantalla == MENU_GUARDADAS && mn->error[0]) ? HUD_SUAVE :
			mn->error[0] ? HUD_ROJO : HUD_ACENTO;
		char linea[200];

		snprintf(linea, sizeof linea, "%.*s", (int)n, nota);
		(void)hud_texto_corto(fb, geo.nota.x, geo.nota.y + menu_u(&geo, 4), menor, 0, tinta, linea,
			geo.nota.w);
		if (nota[n])
			(void)hud_texto_corto(fb, geo.nota.x, geo.nota.y + menu_u(&geo, 8) + menor, menor, 0,
				tinta, nota + n + 1, geo.nota.w);
	}
	(void)hud_texto(fb, geo.titulo_x, fb->height - menu_u(&geo, 14) - menor, menor, 0, HUD_TENUE,
		pie_de(mn));
}

/* -------------------------------------------------------------- capturas */

int menu_salta_a(play_menu *mn, const char *pantalla, unsigned long pasos)
{
	static const char *const nombres[] = {
		"inicio", "partida", "opciones", "juego", "pausa", "victoria", "derrota",
		"guardar", "cargar", "jugadores", "diplomacia", "red", "sala",
		"reglas", "campanas", "mision"
	};
	int k;
	unsigned long i;

	if (civs_salta_a(mn, pantalla) == 0) {
		va_a(mn, MENU_CIVS, MENU_ID_NINGUNO);
		return 0;
	}
	for (k = 0; k < CUANTOS(nombres) && strcmp(nombres[k], pantalla); k++)
		;
	if (k == CUANTOS(nombres))
		return -1;
	if (k == 0) {
		va_a_inicio(mn);
		return 0;
	}
	if (k == 1 || k == 2) {
		activa(mn, k == 1 ? MENU_ID_ESCARAMUZA : MENU_ID_OPCIONES);
		return 0;
	}
	if (k == 14 || k == 15) {
		activa(mn, MENU_ID_CAMPANAS);
		if (k == 15)
			activa(mn, MENU_ID_MISION);
		return 0;
	}
	if (k == 13) {
		activa(mn, MENU_ID_ESCARAMUZA);
		activa(mn, MENU_ID_REGLAS);
		return 0;
	}
	if (k >= 11) {
		activa(mn, MENU_ID_MULTI);
		if (k == 12) {
			activa(mn, MENU_ID_RED_CREA);
			if (!mn->eleccion.aleatorio)
				menu_lee_previa(mn);
			activa(mn, MENU_ID_EMPEZAR);
			menu_avanza(mn, 0.1f);
		}
		return 0;
	}
	if (k == 9) {
		activa(mn, MENU_ID_ESCARAMUZA);
		activa(mn, MENU_ID_JUGADORES);
		return 0;
	}
	if (k == 8) {
		activa(mn, MENU_ID_CARGAR);
		return 0;
	}
	empieza_partida(mn);
	for (i = 0; i < pasos && mn->pantalla == MENU_JUEGO; i++)
		menu_avanza(mn, 0.1f);
	if (k == 10 && mn->pantalla == MENU_JUEGO)
		abre_diplomacia(mn);
	if ((k == 4 || k == 7) && mn->pantalla == MENU_JUEGO)
		va_a(mn, MENU_PAUSA, MENU_ID_CONTINUAR);
	if (k == 7 && mn->pantalla == MENU_PAUSA)
		activa(mn, MENU_ID_GUARDAR);
	if ((k == 5 || k == 6) && mn->hay_partida) {
		mn->g->skirmish.result = k == 5 ? 1 : -1;
		va_a(mn, MENU_FIN, MENU_ID_REINICIAR);
	}
	return 0;
}

/* Tecla de una letra de --teclas en los menus. */
static int tecla_de_letra(int c)
{
	switch (c) {
	case '^': return EE_PLAY_TECLA_ARRIBA;
	case '_': return EE_PLAY_TECLA_ABAJO;
	case '<': return EE_PLAY_TECLA_IZQUIERDA;
	case '>': return EE_PLAY_TECLA_DERECHA;
	case '!': return EE_PLAY_TECLA_INTRO;
	case '~': return EE_PLAY_TECLA_ESC;
	case '|': return EE_PLAY_TECLA_TAB;
	case '{': return EE_PLAY_TECLA_F5;
	case '}': return EE_PLAY_TECLA_F9;
	case '`': return EE_PLAY_TECLA_F6;
	case '%': return EE_PLAY_TECLA_F4;
	case '&': return EE_PLAY_TECLA_F1;
	default: return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
	}
}

int menu_captura(play_menu *mn, const char *png)
{
	const char *teclas = mn->plantilla.teclas_captura;
	int x = mn->plantilla.raton_x, y = mn->plantilla.raton_y, w = mn->ancho, h = mn->alto, k, rc;
	ee_framebuffer fb;

	ee_render_set_filter(mn->plantilla.use_terrain_textures);
	if (mn->plantilla.raton_dentro)
		menu_raton_mueve(mn, x, y, w, h);
	for (; teclas && *teclas; teclas++) {
		if (*teclas == '.') { /* un segundo */
			for (k = 0; k < 10; k++)
				menu_avanza(mn, 0.1f);
		} else if (*teclas == '@') {
			menu_raton_pulsa(mn, EE_PLAY_BOTON_IZQUIERDO, x, y, w, h, 0);
			menu_raton_suelta(mn, EE_PLAY_BOTON_IZQUIERDO, x, y, w, h);
		} else {
			menu_tecla(mn, tecla_de_letra((unsigned char)*teclas), w, h);
		}
		if (mn->pide_ancho > 0) {
			w = mn->pide_ancho;
			h = mn->pide_alto;
			mn->pide_ancho = 0;
		}
	}
	if (!mn->hay_partida)
		menu_lee_previa(mn);
	if (ee_fb_init(&fb, w, h) != 0)
		return -1;
	menu_pinta(mn, &fb);
	rc = escribe_png(&fb, png);
	ee_fb_free(&fb);
	return rc;
}
