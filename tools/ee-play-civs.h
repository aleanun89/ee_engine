/* SPDX-License-Identifier: GPL-3.0-only */
/* Visor y constructor de civilizaciones de ee-play. Es una pantalla del menu con su propio
 * estado: el menu solo le pasa la entrada y le pide que se dibuje.
 *
 * Lo que se guarda y como se obtiene una civilizacion por su nombre para la partida esta en
 * ee/civ-propias.h (ee_civ_obtener). Lo que se aplica jugando, en src/skirmish-civ.c. */
#ifndef EE_PLAY_CIVS_H
#define EE_PLAY_CIVS_H

#include "ee-play-menu.h"
#include "ee/civ-propias.h"

enum { CIVS_CIVS = 0, CIVS_DETALLE, CIVS_CATEGORIAS, CIVS_MEJORAS, CIVS_LISTAS };

/* Controles. Los primeros son las listas. */
enum {
	CIVS_ID_CIVS = CIVS_CIVS, CIVS_ID_DETALLE, CIVS_ID_CATEGORIAS, CIVS_ID_MEJORAS,
	CIVS_ID_JUEGO, CIVS_ID_VOLVER, CIVS_ID_NUEVA, CIVS_ID_COPIA, CIVS_ID_CAMBIA, CIVS_ID_BORRA,
	CIVS_ID_NOMBRE, CIVS_ID_CANCELA, CIVS_ID_GUARDA,
	CIVS_ID_NO, CIVS_ID_SI, CIVS_ID_NINGUNO
};

enum { CIVS_VISOR = 0, CIVS_EDITOR };
enum { CIVS_SIN_DIALOGO = 0, CIVS_BORRAR, CIVS_DESCARTAR };

#define CIVS_CONTROLES 10

typedef struct {
	hud_zona zona, barra, pulgar;
	int y, fila, filas; /* donde empiezan las filas, su alto y cuantas caben */
	int primera, total;
} civs_lista;

typedef struct {
	int escala;
	hud_zona panel; /* del dialogo, o ancho 0 */
	int titulo_x, titulo_y, titulo_alto;
	hud_zona nota, puntos;
	civs_lista lista[CIVS_LISTAS]; /* con ancho 0 las que no estan */
	menu_control control[CIVS_CONTROLES];
	int n;
} civs_geo;

/* Lo que se puede consultar desde las pruebas. */
typedef struct {
	int pantalla, dialogo, foco;
	int juego, n_juegos;
	int n_propias;
	const char *nombre;    /* de la elegida o de la que se modifica; latin-1 */
	const char *error;
	int propia;            /* 1 si la elegida es del jugador */
	int gastado;           /* de la elegida o de la que se modifica */
	const char *carpeta;   /* "" si no se puede guardar */
	const ee_civ_db *db;
} civs_estado;

/* Lee las civilizaciones de los juegos del menu y las propias, y va al visor. -1 si no hay
 * ninguna que leer. */
int civs_abre(const play_menu *mn);
void civs_cierra(void);
/* Para "Jugadores y bandos", con los nombres de play_game.civ: la siguiente (`paso` 1) o la
 * anterior (-1) de las que hay en el juego elegido, como se ensena una (latin-1) y su poder.
 * La que no esta en ese juego se ensena como si no llevara ninguna. */
void civs_gira(const play_menu *mn, char nombre[EE_CIV_NOMBRE_MAX + 1], int paso);
void civs_titulo(const play_menu *mn, const char *nombre, char *destino, size_t n);
void civs_poder(const play_menu *mn, const char *nombre, char *destino, size_t n);
/* La carpeta de las propias, o "". */
const char *civs_donde(const play_menu *mn);
/* Para las capturas: "civilizaciones", "civilizacion-nueva" o "civilizacion-copia". -1 si no
 * es ninguna de ellas. */
int civs_salta_a(const play_menu *mn, const char *pantalla);

/* Las que devuelven 1 piden volver al menu de inicio. */
int civs_tecla(int tecla, int w, int h);
void civs_raton_mueve(int mx, int my, int w, int h);
void civs_raton_pulsa(int boton, int mx, int my, int w, int h);
int civs_raton_suelta(int boton, int mx, int my, int w, int h);
void civs_rueda(int arriba, int w, int h);

void civs_compone(int w, int h, civs_geo *geo);
/* Sobre el fondo del menu, que ya tiene que estar pintado. */
void civs_pinta(ee_framebuffer *fb);
/* 0 si todos los textos de la pantalla caben en su sitio. */
int civs_textos_caben(int w, int h);
void civs_consulta(civs_estado *e);

/* ee-play-pruebas-civs.c: recorre las pantallas con teclas y clics, guarda, vuelve a abrir,
 * cambia y borra, en la carpeta de `mn->partidas`, que no puede tener ninguna propia. */
int comprueba_civs(const play_menu *mn);

#endif /* EE_PLAY_CIVS_H */
