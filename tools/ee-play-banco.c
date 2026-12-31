/* SPDX-License-Identifier: GPL-3.0-only */
/* Banco de rendimiento de ee-play: dibuja la misma escena muchas veces y dice cuanto
 * tarda cada parte. Se queda con la mediana, que no se altera porque el sistema se
 * entretenga en algun fotograma. */
#define _POSIX_C_SOURCE 200809L
#include "ee-play-banco.h"
#include "ee-play-gpu.h"
#include "ee/ee.h"
#include "ee/gpu.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
# include <windows.h>
#else
# include <time.h>
#endif

#define PARTES 16
#define CUADROS_DE_CALENTAMIENTO 3
#define PASOS 300 /* los ultimos de la partida */
#define SOLDADO 31u /* objeto de los que se ponen a pelear */
#define SEPARACION 0.7f

static struct {
	const char *nombre;
	double *ms; /* uno por cuadro */
} partes[PARTES];
static int n_partes, activo, cuadro;
static double desde;
static double pasos[PASOS];
static unsigned long n_pasos;

static double reloj_ms(void)
{
#ifdef _WIN32
	LARGE_INTEGER t, f;

	QueryPerformanceFrequency(&f);
	QueryPerformanceCounter(&t);
	return (double)t.QuadPart * 1000.0 / (double)f.QuadPart;
#else
	struct timespec t;

	(void)clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec * 1000.0 + (double)t.tv_nsec / 1000000.0;
#endif
}

void banco_marca(const char *parte)
{
	double t;
	int i;

	if (!activo)
		return;
	t = reloj_ms();
	if (parte) {
		for (i = 0; i < n_partes && strcmp(partes[i].nombre, parte); i++)
			;
		if (i == n_partes && n_partes < PARTES) {
			partes[i].nombre = parte;
			partes[i].ms = (double *)ee_malloc(sizeof(double) * (size_t)activo);
			memset(partes[i].ms, 0, sizeof(double) * (size_t)activo);
			n_partes++;
		}
		if (i < n_partes)
			partes[i].ms[cuadro] += t - desde;
	}
	desde = reloj_ms();
}

void banco_pon_unidades(play_game *g, int n)
{
	ee_sk_match *m = &g->skirmish;
	float cx = m->width * 0.5f, cy = m->height * 0.5f;
	int lado = (int)ceilf(sqrtf((float)n * 0.5f));
	int *sel = (int *)ee_malloc(sizeof(int) * (size_t)EE_SK_MAX_ENTITIES);
	int i, equipo, puestas = 0;

	for (i = 0; i < n; i++) {
		int k = i / 2;
		float x = cx + (i & 1 ? 1.0f : -1.0f) * (2.0f + SEPARACION * (float)(k % lado));
		float y = cy + SEPARACION * (float)(k / lado - lado / 2);

		if (x > 2.0f && y > 2.0f && x < m->width - 2.0f && y < m->height - 2.0f &&
			ee_sk_spawn(m, SOLDADO, i & 1, x, y) >= 0)
			puestas++;
	}
	for (equipo = 0; equipo < 2; equipo++) {
		size_t e, cuantos = 0;

		for (e = 0; e < m->n_entities; e++)
			if (m->entities[e].alive && m->entities[e].team == equipo && !m->entities[e].building)
				sel[cuantos++] = (int)e;
		ee_sk_order_attack_move(m, equipo, sel, cuantos, cx + (equipo ? -8.0f : 8.0f), cy);
	}
	free(sel);
	if (!g->centro_fijo) {
		g->center_x = cx;
		g->center_y = cy;
	}
	printf("banco: %d de %d unidades puestas\n", puestas, n);
}

void banco_paso(play_game *g, float dt)
{
	double t = reloj_ms();

	ee_sk_update(&g->skirmish, dt);
	pasos[n_pasos++ % PASOS] = reloj_ms() - t;
}

static int compara(const void *a, const void *b)
{
	double x = *(const double *)a, y = *(const double *)b;

	return x < y ? -1 : x > y;
}

void banco_mide(play_game *g, ee_framebuffer *fb, int cuadros)
{
	double *total = (double *)ee_malloc(sizeof(double) * (size_t)cuadros);
	size_t e, vivas = 0;
	int i, n;

	for (i = 0; i < CUADROS_DE_CALENTAMIENTO; i++)
		pinta_fotograma(g, fb);
	activo = cuadros;
	for (cuadro = 0; cuadro < cuadros; cuadro++) {
		double t = reloj_ms();

		pinta_fotograma(g, fb);
		if (gpu_dibuja()) {
			banco_marca("capa");
			ee_gpu_espera();
			banco_marca("esperar");
		}
		total[cuadro] = reloj_ms() - t;
	}
	activo = 0;
	for (e = 0; e < g->skirmish.n_entities; e++)
		vivas += g->skirmish.entities[e].alive != 0;
	printf("banco: %lu entidades vivas, %lu modelos y %lu triangulos dibujados, %dx%d\n",
		(unsigned long)vivas, g->n_model_draws, g->n_model_tris, fb->width, fb->height);
	if (gpu_dibuja()) {
		ee_gpu_medida m;

		ee_gpu_mide(&m);
		printf("GPU: %u llamadas, %lu triangulos, %s\n", m.llamadas, m.triangulos,
			m.instancias ? "con instancias" : "sin instancias");
	}
	printf("dibujo en ms (mediana de %d):", cuadros);
	for (i = 0; i < n_partes; i++) {
		qsort(partes[i].ms, (size_t)cuadros, sizeof(double), compara);
		printf(" %s %.2f", partes[i].nombre, partes[i].ms[cuadros / 2]);
		free(partes[i].ms);
	}
	n_partes = 0;
	qsort(total, (size_t)cuadros, sizeof(double), compara);
	printf(" | total %.2f, peor %.2f\n", total[cuadros / 2], total[cuadros - 1]);
	free(total);
	n = n_pasos < PASOS ? (int)n_pasos : PASOS;
	if (n) {
		qsort(pasos, (size_t)n, sizeof(double), compara);
		printf("paso de partida en ms (ultimos %d): mediana %.2f, peor %.2f\n", n,
			pasos[n / 2], pasos[n - 1]);
	}
}
