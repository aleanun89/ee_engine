/* SPDX-License-Identifier: GPL-3.0-only */
/* La GPU en ee-play: cuando se usa, su contexto de SDL y el paso de la escena a src/gpu.c. */
#ifndef EE_PLAY_GPU_H
#define EE_PLAY_GPU_H

#include "ee-play.h"

#include <stdio.h>

/* Con que se dibuja la partida. AUTO es la GPU, salvo que no la haya o que el sistema solo
 * tenga OpenGL por software. */
enum { DIBUJO_AUTO = 0, DIBUJO_SOFTWARE, DIBUJO_GPU, DIBUJOS };
void dibujo_pide(int modo);
int dibujo_pedido(void);
/* Para Opciones. */
const char *dibujo_texto(void);
/* Por que no se puede usar la tarjeta, o "" si se usa o no se quiere. */
const char *dibujo_motivo(void);
/* Con que se dibuja y lo que ha pasado en cada intento, para dibujo.txt. */
void gpu_informe(FILE *f);

/* 1 si hay un contexto con el que dibujar; entonces la ventana es de OpenGL. */
int gpu_hay(void);
/* 1 si la siguiente escena de la ventana la dibuja la GPU. */
int gpu_dibuja(void);
/* "Radeon...", o por que no se usa. */
const char *gpu_nombre(void);

/* La escena de `fb` la hace la GPU y en `fb` queda solo lo que va encima, sobre transparente. */
int gpu_en(const ee_framebuffer *fb);
/* 1 mientras se apuntan los modelos y las sombras de una escena de la GPU. */
int gpu_en_escena(void);
void gpu_escena(int si);
/* Translucidos: lo que se apunte desde ahora tapa esa parte. */
void gpu_alfa(float alfa);
float gpu_alfa_actual(void);

/* Un fotograma en `fb`, con una ventana de `ancho` x `alto`. Entre las dos se llama a
 * render_escaramuza o a menu_pinta; `termina` lo deja listo para presentar. */
void gpu_empieza(ee_framebuffer *fb, int ancho, int alto);
void gpu_termina(ee_framebuffer *fb);
/* Tamano de la ventana en la que se dibuja. */
void gpu_ventana(int *ancho, int *alto);
/* Hay que llamarla antes de liberar modelos, texturas o suelo. */
void gpu_olvida(void);

/* Contexto sin ventana a la vista, para --captura. -1 si no se puede. */
int gpu_abre_oculta(int ancho, int alto);
/* Copia lo dibujado en `fb`. */
void gpu_copia(ee_framebuffer *fb);

#if defined(__has_include) && !defined(EE_NO_SDL)
# if __has_include(<SDL2/SDL.h>)
#  ifndef EE_HAVE_SDL
#   define EE_HAVE_SDL 1
#  endif
# endif
#endif
#ifdef EE_HAVE_SDL
# include <SDL2/SDL.h>
/* Crea la ventana, con OpenGL si se quiere y se puede; lo dice gpu_hay. NULL si no hay forma. */
SDL_Window *gpu_ventana_nueva(const char *titulo, int ancho, int alto, Uint32 opciones);
/* Hay que cerrarla antes de destruir la ventana. */
void gpu_cierra(void);
/* Se ha perdido todo lo subido y el contexto actual es otro: vuelve a empezar en el. */
void gpu_recupera(void);
/* Presenta el fotograma de la GPU o, con `color`, uno hecho por software. */
void gpu_presenta(SDL_Window *win, const unsigned char *color, int ancho, int alto);
/* Lo menos que tiene que durar un fotograma para que se note que la pantalla marca el ritmo, y
 * lo que hay que hacerlo durar si no lo marca. */
void gpu_ritmo(SDL_Window *win, Uint32 *minimo, Uint32 *dura);
#endif

#endif /* EE_PLAY_GPU_H */
