/* SPDX-License-Identifier: GPL-3.0-only */
/* Pantalla tactil de ee-play: traduce los dedos a las funciones de raton y teclado del menu y de
 * la partida, y sigue el ciclo de vida de la aplicacion. Solo se activa en Android; en lo demas
 * no hace nada. Los gestos, en docs/ANDROID.md. */
#ifndef EE_PLAY_TACTIL_H
#define EE_PLAY_TACTIL_H

#include "ee-play-gpu.h"
#include "ee-play-menu.h"

#ifdef EE_HAVE_SDL
/* Antes de SDL_Init. */
void tactil_abre(void);
/* 1 si se juega con los dedos. */
int tactil_hay(void);
/* Tamano con el que se dibuja y se mide la interfaz en una ventana de ese tamano, para que los
 * botones se puedan tocar. 0 si no hay pantalla tactil: lo decide quien llama. */
int tactil_tamano(int ventana_w, int ventana_h, int *w, int *h);
/* 1 si el suceso era suyo y ya esta atendido. */
int tactil_evento(play_menu *mn, const SDL_Event *e, int w, int h);
/* 1 mientras la aplicacion esta en segundo plano: no hay donde dibujar. */
int tactil_fondo(void);
/* Un trozo de tiempo en segundo plano: solo avanza lo que va en red. */
void tactil_espera(play_menu *mn, float dt);
/* 1 si hay que ensenar la ficha de lo que hay debajo del dedo. */
int tactil_ficha(void);
/* Los botones, el aviso de la pulsacion larga y la lupa, encima de todo lo demas. */
void tactil_pinta(const play_menu *mn, ee_framebuffer *fb);
#endif

#endif /* EE_PLAY_TACTIL_H */
