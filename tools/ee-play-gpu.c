/* SPDX-License-Identifier: GPL-3.0-only */
/* La GPU en ee-play. Sin SDL (32 bits) no hay contexto y todo va por software. */
#define _POSIX_C_SOURCE 200809L
#include "ee-play-gpu.h"

#include "ee/ee.h"
#include "ee/gpu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pedido = DIBUJO_AUTO, g_hay, g_en_escena;
static int g_probada; /* se ha abierto una ventana intentando tener OpenGL */
static int g_sin_probar; /* o sin intentarlo */
static int g_por_olvidar;
static const ee_framebuffer *g_fb; /* el del fotograma en marcha */
static int g_ancho, g_alto;
static float g_alfa = 1.0f;
static char g_nombre[200] = "Sin probar";
/* Lo que ha pasado en cada intento de abrir la ventana con OpenGL. */
static char g_intentos[8][280];
static int g_n_intentos;

void dibujo_pide(int modo)
{
	g_pedido = modo;
}

int dibujo_pedido(void)
{
	return g_pedido;
}

const char *dibujo_texto(void)
{
	if (g_pedido == DIBUJO_SOFTWARE)
		return "Procesador";
	if (g_sin_probar)
		return "Tarjeta al reiniciar";
	return g_probada && !g_hay ? "Tarjeta no disponible" : "Tarjeta gr\xe1" "fica";
}

const char *dibujo_motivo(void)
{
	return g_pedido != DIBUJO_SOFTWARE && g_probada && !g_hay ? g_nombre : "";
}

void gpu_informe(FILE *f)
{
	int k;

	fprintf(f, "dibujo: %s\n%s: %s\n", gpu_dibuja() ? "tarjeta" : "procesador",
		g_hay ? "tarjeta" : "motivo", g_nombre);
	for (k = 0; k < g_n_intentos; k++)
		fprintf(f, "%s\n", g_intentos[k]);
}

int gpu_hay(void)
{
	return g_hay;
}

int gpu_dibuja(void)
{
	return g_hay && g_pedido != DIBUJO_SOFTWARE;
}

const char *gpu_nombre(void)
{
	return g_nombre;
}

int gpu_en(const ee_framebuffer *fb)
{
	return g_fb && fb == g_fb;
}

int gpu_en_escena(void)
{
	return g_en_escena;
}

void gpu_escena(int si)
{
	g_en_escena = si;
	g_alfa = 1.0f;
}

void gpu_alfa(float alfa)
{
	g_alfa = alfa;
}

float gpu_alfa_actual(void)
{
	return g_alfa;
}

void gpu_ventana(int *ancho, int *alto)
{
	*ancho = g_ancho;
	*alto = g_alto;
}

void gpu_empieza(ee_framebuffer *fb, int ancho, int alto)
{
	if (g_por_olvidar) {
		g_por_olvidar = 0;
		ee_gpu_olvida();
	}
	g_fb = fb;
	g_ancho = ancho;
	g_alto = alto;
	memset(fb->color, 0, (size_t)fb->width * (size_t)fb->height * 4);
}

void gpu_termina(ee_framebuffer *fb)
{
	g_fb = NULL;
	ee_gpu_capa(fb->color, fb->width, fb->height, g_ancho, g_alto);
}

void gpu_copia(ee_framebuffer *fb)
{
	ee_gpu_lee(fb->color, fb->width, fb->height);
}

#ifdef EE_HAVE_SDL
static SDL_GLContext g_contexto;
static SDL_Window *g_oculta;
static SDL_threadID g_su_hilo;
static int g_marca; /* la pantalla marca el ritmo */

void gpu_olvida(void)
{
	/* OpenGL es solo del hilo de la ventana, y las partidas se abren y se cierran en el que dibuja;
	 * hasta el siguiente fotograma de la GPU no hace falta */
	if (g_hay && SDL_ThreadID() == g_su_hilo)
		ee_gpu_olvida();
	else
		g_por_olvidar = g_hay;
}

static void *busca(const char *nombre)
{
	return SDL_GL_GetProcAddress(nombre);
}

/* -1 si no se puede; 1 si se podria, pero es OpenGL por software y no se ha pedido. */
static int abre_contexto(SDL_Window *win)
{
	char error[400];

	g_contexto = SDL_GL_CreateContext(win);
	if (!g_contexto) {
		snprintf(g_nombre, sizeof g_nombre, "%.180s", SDL_GetError());
		return -1;
	}
	if (ee_gpu_abre(busca, error, sizeof error) != 0) {
		snprintf(g_nombre, sizeof g_nombre, "%.190s", error);
		gpu_cierra();
		return -1;
	}
	snprintf(g_nombre, sizeof g_nombre, "%.190s", ee_gpu_nombre());
	if (g_pedido == DIBUJO_AUTO && ee_gpu_es_software()) {
		gpu_cierra();
		return 1;
	}
	g_su_hilo = SDL_ThreadID();
	g_marca = SDL_GL_SetSwapInterval(1) == 0;
	g_hay = 1;
	return 0;
}

/* En WSL la tarjeta se alcanza por Direct3D 12, pero Mesa elige el procesador si no se le pide.
 * Hay que decirselo antes de abrir OpenGL. 1 si se le ha pedido; lo que elija el usuario manda. */
static int pide_la_de_wsl(void)
{
#ifdef __linux__
	FILE *f;

	if (getenv("GALLIUM_DRIVER") || getenv("LIBGL_ALWAYS_SOFTWARE") ||
		getenv("MESA_LOADER_DRIVER_OVERRIDE") || !(f = fopen("/dev/dxg", "rb")))
		return 0;
	fclose(f);
	return setenv("GALLIUM_DRIVER", "d3d12", 1) == 0;
#else
	return 0;
#endif
}

static void olvida_la_de_wsl(void)
{
#ifdef __linux__
	unsetenv("GALLIUM_DRIVER");
#endif
}

/* La ventana con OpenGL, o NULL. */
static SDL_Window *ventana_con_gl(const char *titulo, int ancho, int alto, Uint32 opciones)
{
	const char *pedidas = getenv("EE_GPU_MUESTRAS"), *solo_es = getenv("EE_GPU_ES");
	int muestras = pedidas ? atoi(pedidas) : 4, sirve = -1, k;
	char motivo[sizeof g_nombre] = "";
	SDL_Window *win;

	/* OpenGL de escritorio, que es lo que siempre traen los controladores de un ordenador, y luego
	 * OpenGL ES 2.0; cada uno, con los bordes suaves y sin ellos */
	for (k = solo_es && atoi(solo_es) ? 2 : 0; k < 4 && sirve < 0; k++) {
		int es = k >= 2, n = k & 1 ? 0 : muestras;

		if (k & 1 && muestras <= 1)
			continue;
		SDL_GL_ResetAttributes();
		if (es)
			SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, es ? 0 : 1);
		SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
		SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
		SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, n > 1);
		SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, n > 1 ? n : 0);
		win = SDL_CreateWindow(titulo, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, ancho, alto,
			opciones | SDL_WINDOW_OPENGL);
		if (win)
			sirve = abre_contexto(win);
		else
			snprintf(g_nombre, sizeof g_nombre, "%.180s", SDL_GetError());
		snprintf(g_intentos[g_n_intentos], sizeof g_intentos[0], "intento %d, %s, %d muestras: %s%s",
			g_n_intentos + 1,
			es ? "OpenGL ES 2.0" : "OpenGL 2.1", n, g_nombre, sirve > 0 ? " (es por software)" : "");
		g_n_intentos++;
		if (!sirve)
			return win;
		if (win)
			SDL_DestroyWindow(win);
		/* si no sirve ninguno, el motivo que cuenta es el de OpenGL de escritorio */
		if (!es || !motivo[0])
			snprintf(motivo, sizeof motivo, "%s", g_nombre);
	}
	if (motivo[0])
		snprintf(g_nombre, sizeof g_nombre, "%s", motivo);
	return NULL;
}

SDL_Window *gpu_ventana_nueva(const char *titulo, int ancho, int alto, Uint32 opciones)
{
	SDL_Window *win;

	g_n_intentos = 0;
	g_probada = g_pedido != DIBUJO_SOFTWARE;
	g_sin_probar = !g_probada;
	if (g_probada) {
		int de_wsl = pide_la_de_wsl();

		win = ventana_con_gl(titulo, ancho, alto, opciones);
		if (!win && de_wsl) {
			olvida_la_de_wsl();
			win = ventana_con_gl(titulo, ancho, alto, opciones);
		}
		if (win)
			return win;
	}
	return SDL_CreateWindow(titulo, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, ancho, alto,
		opciones);
}

void gpu_cierra(void)
{
	if (g_contexto) {
		ee_gpu_cierra();
		SDL_GL_DeleteContext(g_contexto);
	}
	g_contexto = NULL;
	g_hay = g_por_olvidar = 0;
}

void gpu_recupera(void)
{
	char error[400];

	if (!g_hay)
		return;
	ee_gpu_cierra();
	g_contexto = SDL_GL_GetCurrentContext();
	g_por_olvidar = 0;
	if (!g_contexto || ee_gpu_abre(busca, error, sizeof error) != 0)
		ee_fatal("no se puede volver a usar la tarjeta grafica: %s", g_contexto ? error : SDL_GetError());
	(void)SDL_GL_SetSwapInterval(1);
}

void gpu_presenta(SDL_Window *win, const unsigned char *color, int ancho, int alto)
{
	int w, h;

	if (color) {
		SDL_GetWindowSize(win, &w, &h);
		ee_gpu_capa(color, ancho, alto, w, h);
	}
	SDL_GL_SwapWindow(win);
}

void gpu_ritmo(SDL_Window *win, Uint32 *minimo, Uint32 *dura)
{
	SDL_DisplayMode m;

	*minimo = *dura = 16;
	if (g_hay && g_marca && SDL_GetWindowDisplayMode(win, &m) == 0 && m.refresh_rate >= 50) {
		*dura = 1000u / (Uint32)m.refresh_rate;
		*minimo = *dura / 2;
	}
}

int gpu_abre_oculta(int ancho, int alto)
{
	g_pedido = DIBUJO_GPU;
	if (SDL_Init(SDL_INIT_VIDEO) != 0)
		return -1;
	g_oculta = gpu_ventana_nueva("ee-play", ancho, alto, SDL_WINDOW_HIDDEN);
	return g_oculta && g_hay ? 0 : -1;
}
#else
void gpu_olvida(void)
{
}

int gpu_abre_oculta(int ancho, int alto)
{
	(void)ancho;
	(void)alto;
	return -1;
}
#endif
