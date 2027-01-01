/* SPDX-License-Identifier: GPL-3.0-only */
/* Partida de campana en ee-play: lo que ve y oye el jugador de un escenario con guion
 * (docs/CAMPANAS.md). El guion lo ejecuta la partida (ee/skirmish-guion.h); aqui se recogen sus
 * sucesos y se hacen los dialogos con su voz, los mensajes, los objetivos, las cinematicas con su
 * camara y los fundidos. Nada de esto cambia la partida.
 *
 * Todas las funciones valen sin mision (g->campana es NULL): entonces no hacen nada. */
#ifndef EE_PLAY_CAMPANA_H
#define EE_PLAY_CAMPANA_H

#include "ee-play.h"
#include "ee-play-hud.h"

#include "ee/guardado.h"
#include "ee/skirmish-guion.h"

/* Lee el guion del escenario de `g` y abre `archivo`, el .ssa del que sale (o NULL), por sus voces.
 * 0 si se puede jugar con su guion. */
int campana_abre(play_game *g, const char *archivo, char *error, size_t n);
void campana_cierra(play_game *g);

/* Pone el escenario en la partida: jugadores, unidades y guion. 0 si va bien. */
int campana_reparte(play_game *g);
int campana_pon(play_game *g);
/* La partida acaba de empezar o de cargarse: se olvida lo de la anterior. */
void campana_empieza(play_game *g);
/* El guion con el que se lee una partida guardada, o NULL. */
const ee_guion *campana_guion(const play_game *g);

/* 1 mientras se leen los objetivos: la partida espera. */
int campana_parada(const play_game *g);
/* 1 durante una cinematica: el jugador ni manda ni mueve la camara. */
int campana_cine(const play_game *g);
/* A que velocidad va la partida respecto al reloj. */
float campana_ritmo(const play_game *g);
/* Antes de cada paso de la partida, y una vez por fotograma. */
void campana_entrada(play_game *g);
void campana_avanza(play_game *g, float segundos);

/* 1 si la tecla o el clic eran para la mision. */
int campana_tecla(play_game *g, int tecla);
int campana_raton(play_game *g, int boton, int mx, int my, int w, int h);
int campana_rueda(play_game *g, int arriba);
void campana_abre_objetivos(play_game *g);

/* La camara de la cinematica. 0 si vale la de siempre. */
int campana_camara(const play_game *g, ee_camera *cam);
/* El color del cielo, 0xRRGGBB, si se le ve; o 0. */
uint32_t campana_cielo(const play_game *g);
/* Encima de la escena: bandas, dialogos, mensajes, objetivos y fundidos. */
void campana_pinta(play_game *g, ee_framebuffer *fb);
/* Las bengalas del guion para el minimapa. 0 si no hay tantas. */
int campana_bengala(const play_game *g, int cual, float *x, float *y);
/* El nombre que le da el guion a esa clase, o el de siempre. */
const char *campana_nombre(const play_game *g, int team, uint32_t type_id);
/* La escala que le da el guion a una entidad: 1, la suya. */
float campana_escala(const play_game *g, const ee_sk_entity *e);
/* 1 si el objeto `i` del mapa es un animal muerto: con que se dibuja. */
int campana_resto(play_game *g, size_t i, play_model **pm, int *fotograma);
/* 1 mientras se escribe en la charla: las letras son para ella. */
int campana_escribe(const play_game *g);

/* Hace sonar ese fichero, que esta en `archivo` (la campana) o en `datos` (el juego), y dice cuanto
 * dura, se oiga o no. 1 si lo hay. `cual` es CAMPANA_VOZ o CAMPANA_RUIDO: de cada clase suena uno. */
enum { CAMPANA_VOZ, CAMPANA_RUIDO };
int campana_suena(ee_ssa *archivo, ee_ssa *datos, const char *nombre, int cual, float *segundos);

/* Un texto en lineas del ancho de la zona, desde `salta` pixeles: pinta lo que cabe (con `fb` a
 * NULL, nada) y devuelve el alto de todo. */
int campana_parrafo(ee_framebuffer *fb, const hud_zona *z, int alto, uint32_t color, const char *texto,
		int salta);

#endif /* EE_PLAY_CAMPANA_H */
