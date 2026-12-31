/* SPDX-License-Identifier: GPL-3.0-only */
/* Edificios translucidos; ver ee-play-translucidos.h.
 *
 * Una unidad esta tapada si la linea que va de ella a la camara cruza la caja del edificio.
 * Se dibujan aparte: sobre una copia de la escena terminada, opacos, y se mezcla el resultado
 * con la copia. Asi de cada edificio se ve una sola capa, sin sus caras de dentro. */
#include "ee-play-translucidos.h"
#include "ee-play-efectos.h"
#include "ee-play-escena.h"
#include "ee-play-gpu.h"

#include "ee/ee.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* De opaco (0) a translucido del todo, y lo que tarda cada paso, en segundos. */
#define NIVELES 4
#define PASO_NIVEL 0.04f
/* Lo que queda del edificio en el ultimo nivel, de 256 partes. */
#define PESO_TRANSLUCIDO 110
/* La caja es mayor que el edificio: parte de su planta y de su altura que se cuenta, y lo que
 * la linea tiene que cruzar de ella, en celdas. */
#define PARTE_PLANTA 0.85f
#define PARTE_ALTURA 0.85f
#define CRUZA_MINIMO 0.2f
#define ANCHO_COLUMNA 32

typedef struct {
	float p[3];
	float sx, sy;
	int siguiente; /* de su columna, o -1 */
} tapable;

static unsigned char nivel[EE_SK_MAX_ENTITIES];
static int rect_de[EE_SK_MAX_ENTITIES][4]; /* solo vale con nivel > 0 */
static float ultimo = -1.0f;
static tapable *unidad;
static size_t n_unidades, caben_unidades;
static int *columna;
static int n_columnas;
static unsigned char *copia_color;
static float *copia_prof;
static size_t cabe_copia;

void translucidos_libera(void)
{
	free(unidad);
	free(columna);
	free(copia_color);
	free(copia_prof);
	unidad = NULL;
	columna = NULL;
	copia_color = NULL;
	copia_prof = NULL;
	n_unidades = caben_unidades = cabe_copia = 0;
	n_columnas = 0;
	ultimo = -1.0f;
	memset(nivel, 0, sizeof nivel);
}

int translucido(size_t indice)
{
	return indice < EE_SK_MAX_ENTITIES && nivel[indice] > 0;
}

/* Donde cae en la pantalla. 0 si queda detras de la camara. */
static int en_pantalla(const play_view *v, float x, float y, float z, float *sx, float *sy)
{
	const float *m = v->view.m, *p = v->proj.m;
	float vx = m[0] * x + m[1] * y + m[2] * z + m[3];
	float vy = m[4] * x + m[5] * y + m[6] * z + m[7];
	float vz = m[8] * x + m[9] * y + m[10] * z + m[11];

	if (-vz < 0.05f)
		return 0;
	*sx = (p[0] * vx / -vz * 0.5f + 0.5f) * (float)v->w;
	*sy = (0.5f - (p[5] * vy + p[6] * vz) / -vz * 0.5f) * (float)v->h;
	return 1;
}

/* Las unidades que se ven, repartidas por columnas de la pantalla. Lo que vuela y los aviones
 * en su base no cuentan. */
static void reune_unidades(play_game *g, const play_view *v)
{
	const ee_sk_match *m = &g->skirmish;
	int k, cuantas = v->w / ANCHO_COLUMNA + 1;
	size_t i;

	if (cuantas > n_columnas)
		columna = (int *)ee_realloc(columna, (size_t)cuantas * sizeof *columna);
	n_columnas = cuantas;
	for (k = 0; k < n_columnas; k++)
		columna[k] = -1;
	n_unidades = 0;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		const play_model *pm;
		tapable u;

		if (!e->alive || e->building || e->aire || e->altura > 0.1f || ee_sk_aboard(e))
			continue;
		u.p[0] = e->x;
		u.p[1] = e->y;
		u.p[2] = altura_xy(&g->terrain, e->x, e->y);
		if (!en_pantalla(v, u.p[0], u.p[1], u.p[2], &u.sx, &u.sy) || u.sx < 0.0f ||
			u.sy < 0.0f || u.sx >= (float)v->w || u.sy >= (float)v->h)
			continue;
		pm = modelo_entidad(g, e);
		if (!pm)
			continue;
		u.p[2] += 0.5f * (pm->max[2] - pm->min[2]) * escala_modelo(g, e->type_id, 0);
		if (!en_pantalla(v, u.p[0], u.p[1], u.p[2], &u.sx, &u.sy) || u.sx < 0.0f ||
			u.sx >= (float)v->w)
			continue;
		if (n_unidades == caben_unidades) {
			caben_unidades = caben_unidades ? 2 * caben_unidades : 256;
			unidad = (tapable *)ee_realloc(unidad, caben_unidades * sizeof *unidad);
		}
		k = (int)u.sx / ANCHO_COLUMNA;
		u.siguiente = columna[k];
		columna[k] = (int)n_unidades;
		unidad[n_unidades++] = u;
	}
}

/* Rectangulo de la pantalla que ocupa la caja, sin recortar. 0 si no se ve. */
static int rect_caja(const play_view *v, const caja_edificio *c, float r[4])
{
	int i;

	r[0] = r[1] = 1.0e9f;
	r[2] = r[3] = -1.0e9f;
	for (i = 0; i < 8; i++) {
		float a = i & 1 ? c->medio_x : -c->medio_x, b = i & 2 ? c->medio_y : -c->medio_y;
		float sx, sy;

		if (!en_pantalla(v, c->x + c->dir_y * a + c->dir_x * b,
			c->y - c->dir_x * a + c->dir_y * b, c->z + (i & 4 ? c->alto : 0.0f), &sx, &sy))
			return 0;
		r[0] = fminf(r[0], sx);
		r[1] = fminf(r[1], sy);
		r[2] = fmaxf(r[2], sx);
		r[3] = fmaxf(r[3], sy);
	}
	return r[2] > 0.0f && r[3] > 0.0f && r[0] < (float)v->w && r[1] < (float)v->h;
}

/* 1 si la caja esta entre el punto y la camara. */
static int tapa(const caja_edificio *c, const float p[3], const float ojo[3])
{
	const float medio[2] = { PARTE_PLANTA * c->medio_x, PARTE_PLANTA * c->medio_y };
	float desde[3], hacia[3], entra = 0.0f, sale = 1.0f, largo;
	float px = p[0] - c->x, py = p[1] - c->y, ox = ojo[0] - p[0], oy = ojo[1] - p[1];
	int k;

	desde[0] = c->dir_y * px - c->dir_x * py;
	desde[1] = c->dir_x * px + c->dir_y * py;
	desde[2] = p[2] - c->z;
	hacia[0] = c->dir_y * ox - c->dir_x * oy;
	hacia[1] = c->dir_x * ox + c->dir_y * oy;
	hacia[2] = ojo[2] - p[2];
	largo = sqrtf(hacia[0] * hacia[0] + hacia[1] * hacia[1] + hacia[2] * hacia[2]);
	for (k = 0; k < 3; k++) {
		float menor = k < 2 ? -medio[k] : 0.0f, mayor = k < 2 ? medio[k] : PARTE_ALTURA * c->alto;
		float a, b;

		if (fabsf(hacia[k]) < 1.0e-6f) {
			if (desde[k] < menor || desde[k] > mayor)
				return 0;
			continue;
		}
		a = (menor - desde[k]) / hacia[k];
		b = (mayor - desde[k]) / hacia[k];
		entra = fmaxf(entra, a < b ? a : b);
		sale = fminf(sale, a < b ? b : a);
	}
	return (sale - entra) * largo > CRUZA_MINIMO;
}

static int tapa_alguna(const play_view *v, const caja_edificio *c, const float r[4])
{
	int k0 = r[0] > 0.0f ? (int)r[0] / ANCHO_COLUMNA : 0, k, i;
	int k1 = r[2] < (float)v->w ? (int)r[2] / ANCHO_COLUMNA : n_columnas - 1;

	for (k = k0; k <= k1 && k < n_columnas; k++)
		for (i = columna[k]; i >= 0; i = unidad[i].siguiente)
			if (unidad[i].sx >= r[0] && unidad[i].sx <= r[2] && unidad[i].sy >= r[1] &&
				unidad[i].sy <= r[3] && tapa(c, unidad[i].p, v->cam.eye))
				return 1;
	return 0;
}

void translucidos_mira(play_game *g, const play_view *v)
{
	const ee_sk_match *m = &g->skirmish;
	float t = tiempo_vista(g);
	int salto = ultimo < 0.0f || t < ultimo || t > ultimo + 1.0f;
	int pasos = salto ? NIVELES : (int)((t - ultimo) / PASO_NIVEL);
	size_t i;

	ultimo = salto ? t : ultimo + (float)pasos * PASO_NIVEL;
	reune_unidades(g, v);
	for (i = 0; i < EE_SK_MAX_ENTITIES; i++) {
		const ee_sk_entity *e = i < m->n_entities ? &m->entities[i] : NULL;
		int quiere = 0, k, oculto;
		caja_edificio c;
		float r[4];

		/* si se ve, es del jugador o de un aliado, o alguien lo ha detectado */
		oculto = e && e->alive && (e->tapado || e->camuflado > 0.0f) &&
			escena_se_dibuja(m, e) && !tramo_sin_empezar(e);
		if (!e || !e->alive || (!oculto && (!e->building || e->under_construction ||
			(!n_unidades && !nivel[i]))) || !caja_entidad(g, e, i, &c) || !rect_caja(v, &c, r)) {
			nivel[i] = 0;
			continue;
		}
		if (oculto || tapa_alguna(v, &c, r))
			quiere = NIVELES;
		k = oculto ? NIVELES : nivel[i];
		k = quiere > k ? (k + pasos < quiere ? k + pasos : quiere) :
			(k - pasos > quiere ? k - pasos : quiere);
		nivel[i] = (unsigned char)k;
		if (k) {
			/* con margen para lo que se mueve o asoma de la caja */
			float mx = 0.1f * (r[2] - r[0]) + 8.0f, my = 0.1f * (r[3] - r[1]) + 8.0f;

			rect_de[i][0] = r[0] > mx ? (int)(r[0] - mx) : 0;
			rect_de[i][1] = r[1] > my ? (int)(r[1] - my) : 0;
			rect_de[i][2] = r[2] + mx < (float)v->w ? (int)(r[2] + mx) : v->w;
			rect_de[i][3] = r[3] + my < (float)v->h ? (int)(r[3] + my) : v->h;
		}
	}
}

/* Dibuja los de un nivel y los mezcla con lo que habia. */
static void pinta_nivel(play_game *g, ee_framebuffer *fb, const play_view *v,
		ee_suavizado *suave, ee_cola **cola, int cual)
{
	int r[4] = { fb->width, fb->height, 0, 0 }, x, y, ancho;
	int peso = 256 - (256 - PESO_TRANSLUCIDO) * cual / NIVELES;
	size_t i, n;

	for (i = 0; i < g->skirmish.n_entities && i < EE_SK_MAX_ENTITIES; i++)
		if (nivel[i] == cual) {
			r[0] = rect_de[i][0] < r[0] ? rect_de[i][0] : r[0];
			r[1] = rect_de[i][1] < r[1] ? rect_de[i][1] : r[1];
			r[2] = rect_de[i][2] > r[2] ? rect_de[i][2] : r[2];
			r[3] = rect_de[i][3] > r[3] ? rect_de[i][3] : r[3];
		}
	ancho = r[2] - r[0];
	if (ancho <= 0 || r[3] <= r[1])
		return;
	n = (size_t)ancho * (size_t)(r[3] - r[1]);
	if (n > cabe_copia) {
		cabe_copia = n;
		copia_color = (unsigned char *)ee_realloc(copia_color, n * 4);
		copia_prof = (float *)ee_realloc(copia_prof, n * sizeof(float));
	}
	for (y = r[1]; y < r[3]; y++) {
		size_t de = (size_t)y * (size_t)fb->width + (size_t)r[0];
		size_t a = (size_t)(y - r[1]) * (size_t)ancho;

		memcpy(copia_color + a * 4, fb->color + de * 4, (size_t)ancho * 4);
		memcpy(copia_prof + a, fb->depth + de, (size_t)ancho * sizeof(float));
	}

	if (suave && ee_suavizado_empieza(suave, fb) != 0)
		suave = NULL;
	if (!suave)
		*cola = ee_render_cola_abre(*cola, fb);
	modelos_en_capa(suave);
	for (i = 0; i < g->skirmish.n_entities && i < EE_SK_MAX_ENTITIES; i++)
		if (nivel[i] == cual && !tramo_sin_empezar(&g->skirmish.entities[i]) &&
			dibuja_modelo_entidad(g, fb, v, &g->skirmish.entities[i], i) && g->entidad_dibujada)
			g->entidad_dibujada[i] = 1;
	modelos_en_capa(NULL);
	if (suave)
		ee_suavizado_termina(suave);
	else
		ee_render_cola_pinta(*cola);

	for (y = r[1]; y < r[3]; y++) {
		size_t de = (size_t)y * (size_t)fb->width + (size_t)r[0];
		size_t a = (size_t)(y - r[1]) * (size_t)ancho;
		unsigned char *o = fb->color + de * 4;
		const unsigned char *antes = copia_color + a * 4;

		for (x = 0; x < ancho * 4; x++)
			o[x] = (unsigned char)((o[x] * peso + antes[x] * (256 - peso)) >> 8);
		memcpy(fb->depth + de, copia_prof + a, (size_t)ancho * sizeof(float));
	}
}

void translucidos_pinta(play_game *g, ee_framebuffer *fb, const play_view *v,
		ee_suavizado *suave)
{
	ee_cola *cola = NULL;
	int hay[NIVELES + 1] = { 0 }, k;
	size_t i;

	if (gpu_en(fb)) {
		for (i = 0; i < g->skirmish.n_entities && i < EE_SK_MAX_ENTITIES; i++) {
			if (!nivel[i] || tramo_sin_empezar(&g->skirmish.entities[i]))
				continue;
			gpu_alfa((float)(256 - (256 - PESO_TRANSLUCIDO) * nivel[i] / NIVELES) / 256.0f);
			if (dibuja_modelo_entidad(g, fb, v, &g->skirmish.entities[i], i) && g->entidad_dibujada)
				g->entidad_dibujada[i] = 1;
		}
		gpu_alfa(1.0f);
		return;
	}

	for (i = 0; i < EE_SK_MAX_ENTITIES; i++)
		hay[nivel[i]] = 1;
	for (k = 1; k <= NIVELES; k++)
		if (hay[k])
			pinta_nivel(g, fb, v, suave, &cola, k);
	ee_render_cola_libera(cola);
}
