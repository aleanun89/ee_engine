/* SPDX-License-Identifier: GPL-3.0-only */
/* La religion en ee-play: ordenes de los profetas, avisos, zonas sagradas y como se ven y se
 * oyen las calamidades. Las reglas estan en src/skirmish-religion.c. */
#ifndef EE_PLAY_RELIGION_H
#define EE_PLAY_RELIGION_H

#include "ee-play.h"

/* Modos de la siguiente orden, junto a EE_PLAY_MODO_MISIL en play_game.modo_marcha: donde cae
 * la calamidad EE_CAL_* (se suma) y adonde va el huracan o la tormenta que se mueve. */
#define EE_PLAY_MODO_CALAMIDAD 110
#define EE_PLAY_MODO_HURACAN 140
/* Las casillas: una por EE_CAL_* y la de estallar. */
#define RELIGION_ESTALLA EE_CAL_TIPOS
#define RELIGION_BOTONES (EE_CAL_TIPOS + 1)

/* Lo carga de g->assets, con la economia y el arbol ya leidos. Sin el, la partida va sin
 * religion. */
void religion_carga(play_game *g);
void religion_suelta(play_game *g);
/* La partida es otra: lo que ya hubiera pasado no se avisa. */
void religion_olvida(const play_game *g);

/* Casillas EE_PLAY_CASILLA_CALAMIDAD menos EE_CAL_*. */
int religion_casillas(const play_game *g, int casillas[EE_PLAY_ORDENES]);
/* 1 si su dibujo es un boton del juego: las de aqui y las de ee-play-poderes.h. */
int religion_es_casilla(int casilla);
char religion_tecla(int casilla);
int religion_estado_casilla(const play_game *g, int casilla, char *motivo, size_t n);
void religion_ayuda(const play_game *g, int casilla, char *titulo, size_t n_titulo,
		char lineas[2][160]);
void religion_elige(play_game *g, int casilla);
/* El dibujo de su boton: el ID con el que lo guarda miniatura_de. */
uint32_t religion_boton(const play_game *g, int casilla);
/* Fila de db/dbbuttons.dat de cada boton. */
extern const uint32_t religion_fila_boton[RELIGION_BOTONES];
/* Titulo de la tarjeta cuando la primera casilla es esa. */
const char *religion_titulo(int casilla);

/* 1 si `modo` es de los de aqui o el del sabotaje: esperan un clic en el mapa. */
int religion_modo(int modo);
const char *religion_texto_modo(int modo);
/* El clic: `blanco` es la entidad que hay debajo, o -1. */
void religion_apunta(play_game *g, int modo, int blanco, float x, float y);
/* Lo que ha pasado: `estado` es EE_LANZA_* y `tipo`, EE_CAL_*. */
void religion_avisa_lanzada(play_game *g, int estado, int tipo);
/* 1 si hay un huracan o una tormenta propios en (x, y): lo siguiente que se senale es adonde va. */
int religion_coge_huracan(play_game *g, float x, float y);
/* Si de los elegidos solo hay sacerdotes y ninguno puede convertirla, dice por que. */
void religion_avisa_conversion(play_game *g, const int *sel, size_t n, int victima);

/* Lo que hace un religioso y como va de poder; 0 si no lo es. */
int texto_religioso(const ee_sk_match *m, const ee_sk_entity *e, char *buf, size_t n);
int religion_linea_poder(const ee_sk_match *m, const ee_sk_entity *e, char *buf, size_t n);
int religion_linea_males(const ee_sk_match *m, const ee_sk_entity *e, char *buf, size_t n);

/* 1 si ha escrito un aviso: te han convertido a alguien, o te cae una calamidad. */
int religion_vigila(play_game *g);
void religion_pinta_ausentes(const play_game *g, ee_framebuffer *fb);

/* Zonas de los templos y las universidades: con uno seleccionado, al elegir donde va (y ahi, si
 * `hay_sitio`) y, las de los templos, al apuntar una calamidad. */
void religion_pinta_zonas(const play_game *g, ee_framebuffer *fb, int hay_sitio, float x, float y);
/* Donde caeria y los religiosos seleccionados. `encima` es la entidad bajo el raton y (x, y) el
 * terreno, si `hay_suelo`. */
void religion_pinta_apunte(const play_game *g, ee_framebuffer *fb, int encima, int hay_suelo,
		float x, float y);

/* Lo que le han hecho los robots a `e`; 0 si nada. */
int religion_linea_robots(const ee_sk_entity *e, char *buf, size_t n);

/* Las llama ee-play-efectos.c: lo que suelta humo, fuego o luz en este paso, las grietas
 * del suelo y los modelos. */
void religion_efectos(play_game *g, float t, int primera);
/* Llamas y humo en la planta de `e`, que arde. */
void religion_arde(play_game *g, const ee_sk_entity *e, float t, unsigned semilla);
void religion_pinta_suelo(play_game *g, ee_framebuffer *fb);
void religion_pinta_modelos(play_game *g, ee_framebuffer *fb, const play_view *v);
/* Translucidos: van con el humo, despues de los modelos. */
void religion_pinta_huracanes(play_game *g, ee_framebuffer *fb, const play_view *v);

/* ee-play-pruebas-religion.c */
int comprueba_religion(play_game *g);

#endif /* EE_PLAY_RELIGION_H */
