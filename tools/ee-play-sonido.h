/* SPDX-License-Identifier: GPL-3.0-only */
/* Sonido de ee-play: mira la partida desde fuera y hace sonar lo que pasa.
 *
 * No cambia nada de la partida ni gasta su azar. Mientras no se abra con sonido_abre o
 * sonido_a_fichero, ninguna funcion hace nada: asi van --check, --captura y las
 * compilaciones sin SDL. Que suena y de donde sale esta en docs/SONIDO.md. */
#ifndef EE_PLAY_SONIDO_H
#define EE_PLAY_SONIDO_H

#include "ee-play.h"

#include "ee/sonidos.h"

#include <stdio.h>

enum { SONIDO_GENERAL = 0, SONIDO_EFECTOS, SONIDO_MUSICA, SONIDO_VOLUMENES };

/* --sin-sonido: sonido_abre no abrira nada. */
void sonido_desactiva(void);
/* Abre el dispositivo de audio; si no lo hay, avisa y se juega en silencio. `datos` es un
 * data.ssa del que sacar los sonidos de los menus antes de la primera partida, o NULL. */
void sonido_abre(const char *datos);
/* --sonido-wav: en vez de sonar, la mezcla va a un .wav al ritmo del reloj de la partida.
 * 0 si se ha podido crear. */
int sonido_a_fichero(const char *ruta);
/* Cierra lo que haya abierto. Se puede llamar mas de una vez. */
void sonido_cierra(void);

/* Antes de que la partida avance: lo que ha hecho el jugador desde la ultima vez. */
void sonido_entrada(play_game *g);
/* Despues de cada paso de la partida: lo que ha pasado en el. */
void sonido_avanza(play_game *g);
/* En cada fotograma de la ventana, tambien en los menus: la musica (ee-play-musica.h).
 * `en_partida` es 0 si no hay ninguna abierta. */
void sonido_fotograma(const play_game *g, int en_partida, float segundos);
/* Una voz de las campanas: corta la que hubiera de esa clase (0 o 1) y se queda con las muestras
 * de `audio`, suene o no. Con NULL, solo corta. */
void sonido_voz(ee_audio *audio, int cual);
/* Prueba de que la musica del menu calla durante la narracion y vuelve despues. 0 si va bien. */
int sonido_prueba_narracion(void);
/* Un boton de la interfaz. */
void sonido_clic(void);

/* Abre un fichero de ajustes de la carpeta portable o, si no lo es, de la del usuario. NULL si
 * no se puede. Solo existe con SDL. */
FILE *ajustes_abre(const char *fichero, const char *modo);
/* Guarda ya los volumenes, si han cambiado; al cerrar se hace siempre. */
void sonido_guarda(void);

/* Opciones: volumen en decimas, de 0 a 10, y silencio. Los volumenes se guardan al cerrar, si
 * se abrio con sonido_abre, y se leen al abrir. */
void sonido_cambia_volumen(int cual, int paso);
void sonido_texto_volumen(int cual, char *texto, size_t n); /* latin-1 */
/* Calla o deja sonar otra vez, y lo dice en pantalla. */
void sonido_silencia(play_game *g);

#endif /* EE_PLAY_SONIDO_H */
