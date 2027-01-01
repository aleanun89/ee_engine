/* SPDX-License-Identifier: GPL-3.0-only */
/* La vista del ejercito: los grupos a la vista en la partida y el panel para organizarlos. */
#ifndef EE_PLAY_EJERCITO_H
#define EE_PLAY_EJERCITO_H

#include "ee-play.h"

/* Que se lista a la izquierda del panel: todo, lo que no tiene grupo y los grupos 1 a 9 y 0. */
enum { EJ_TODO, EJ_SUELTO, EJ_GRUPO, EJ_VISTAS = EJ_GRUPO + 10 };
/* Las pestanas. */
enum { EJ_CLASE_TODO, EJ_TIERRA, EJ_MAR, EJ_AIRE, EJ_TRABAJO, EJ_CLASES };
/* Los botones de abajo. */
enum { EJ_ELEGIR, EJ_PARADOS, EJ_HERIDOS, EJ_IR, EJ_REPARTIR, EJ_DISOLVER, EJ_ACCIONES };
/* Las piezas en las que se puede pulsar. */
enum { EJ_NADA, EJ_FONDO, EJ_CERRAR, EJ_FILA, EJ_MAS, EJ_PESTANA, EJ_TARJETA, EJ_PAGINA,
	EJ_ACCION, EJ_ABRE, EJ_FICHA };

/* Que hay en ese punto y, en `cual`, su numero. */
int ejercito_pieza(const play_game *g, int mx, int my, int w, int h, int *cual);
/* El sitio de una pieza. 1 si se ve. */
int ejercito_zona(const play_game *g, int pieza, int cual, int w, int h, hud_zona *z);
/* 1 si el clic era suyo. */
int ejercito_pulsa(play_game *g, int boton, int mx, int my, int w, int h, int aditivo);
/* 1 si la tecla era suya: F4 y, con el panel abierto, Esc, Tab y RePag/AvPag. */
int ejercito_tecla(play_game *g, int tecla);
/* 1 si la rueda era para sus paginas. */
int ejercito_rueda(play_game *g, int arriba);
/* Junta lo que no tiene grupo con los de su clase; devuelve cuantas unidades. */
int ejercito_reparte(play_game *g);
void ejercito_pinta(const play_game *g, ee_framebuffer *fb);
/* Lo que se dice con el raton encima; devuelve cuantas lineas, 0 si nada. */
#define EJ_LINEAS 3
int ejercito_ayuda(int pieza, int cual, const char **titulo, const char *linea[EJ_LINEAS]);
/* Lo olvida todo menos los grupos, que son de cada unidad. */
void ejercito_cierra(play_game *g);

int comprueba_ejercito(play_game *g); /* ee-play-pruebas-ejercito.c */

#endif
