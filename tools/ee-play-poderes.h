/* SPDX-License-Identifier: GPL-3.0-only */
/* Los poderes de civilizacion en ee-play: el mercado, el fanatismo, el sabotaje, la fabricacion
 * inmediata y alistar ciudadanos. Las reglas estan en src/skirmish-poderes.c y se explican en
 * docs/CIVILIZACIONES.md. */
#ifndef EE_PLAY_PODERES_H
#define EE_PLAY_PODERES_H

#include "ee-play.h"

/* La siguiente orden es que edificio se sabotea; junto a los de ee-play-religion.h. */
#define EE_PLAY_MODO_SABOTAJE 150
#define EE_PLAY_MODO_CONVIERTE 151 /* a quien, con los cruzados */

/* Botones: comprar y vender comida, madera, piedra y hierro, sabotear, fanatismo y
 * convertir. */
enum { PODERES_COMPRA = 0, PODERES_VENDE = 4, PODERES_SABOTAJE = 8, PODERES_FANATISMO, PODERES_CONVIERTE,
	PODERES_BOTONES };
/* Fila de db/dbbuttons.dat de cada uno. */
extern const uint32_t poderes_fila_boton[PODERES_BOTONES];

/* Casillas de lo seleccionado, detras de las `n` que ya haya; devuelve cuantas quedan. */
int poderes_casillas(const play_game *g, int casillas[EE_PLAY_ORDENES], int n);
int poderes_es_casilla(int casilla);
char poderes_tecla(int casilla);
int poderes_boton(int casilla); /* PODERES_* */
const char *poderes_titulo(int casilla);
int poderes_elegida(const play_game *g, int casilla);
int poderes_estado(const play_game *g, int casilla, char *motivo, size_t n);
void poderes_ayuda(const play_game *g, int casilla, char *titulo, size_t n_titulo, char lineas[2][160]);
int poderes_accion(play_game *g, int casilla, char *aviso, size_t n_aviso);

/* 1 si entre los de `sel` hay de los que solo convierten si se les manda. */
int poderes_hay_cruzados(const ee_sk_match *m, const int *sel, size_t n);
/* 1 si `modo` es de los de aqui, y lo que pide. */
int poderes_modo(int modo);
const char *poderes_texto_modo(int modo);
/* El clic que dice a quien; `blanco`, la entidad que hay debajo o -1. */
void poderes_apunta(play_game *g, int modo, int blanco);
/* Clic derecho en alguien con torres de sacerdotes elegidas, y ninguna unidad: lo convierten. 0 si
 * no hay torres o no es enemigo. */
int poderes_torres(play_game *g, int blanco);
/* Dice por que las torres de sacerdotes de `sel` no convierten a `blanco`, si no lo hacen. */
void poderes_avisa_torres(play_game *g, const int *sel, size_t n, int blanco);

/* Los botones sueltos que salen sobre la tarjeta, el primero abajo: con un edificio que entrene, la
 * fabricacion inmediata; con ciudadanos, alistarlos; con un Capitolio, ocultar su zona. */
enum { SUELTO_INMEDIATA, SUELTO_ALISTA, SUELTO_TAPA, SUELTOS };
/* Tamano de la letra, o 0 si ese no toca ahora. */
int poderes_suelto(const play_game *g, int cual, int w, int h, hud_zona *z, char *texto, size_t n);
/* 1 si el clic o la tecla (enie o F7) eran para uno. */
int poderes_pulsa(play_game *g, int boton, int mx, int my, int w, int h);
int poderes_pulsa_tecla(play_game *g, int tecla);
void poderes_pinta(const play_game *g, ee_framebuffer *fb);
/* En el suelo, hasta donde ocultan los Capitolios. */
void poderes_pinta_zonas(const play_game *g, ee_framebuffer *fb);

/* 1 si ha escrito un aviso: un edificio parado, o algo robado. */
int poderes_vigila(play_game *g);
/* La partida es otra. */
void poderes_olvida(const play_game *g);
/* Lo que se hunde al nadar, en celdas; 0 si no esta en el agua. */
float poderes_calado(const ee_sk_match *m, const ee_sk_entity *e);

/* ee-play-pruebas-poderes.c */
int comprueba_poderes(play_game *g);

#endif /* EE_PLAY_PODERES_H */
