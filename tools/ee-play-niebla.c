/* SPDX-License-Identifier: GPL-3.0-only */
/* Niebla de guerra y misiles en ee-play. Lo que se ve lo decide la partida
 * (src/skirmish-niebla.c); aqui solo se dibuja. */
#include "ee-play-niebla.h"
#include "ee-play-nuclear.h"
#include "ee-play-gpu.h"
#include "ee/gpu.h"

#include "ee/ee.h"
#include "ee/hilos.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__SSE2__) && !defined(EE_SIN_SSE)
# include <emmintrin.h>
#endif

/* Lo que tarda la niebla en cerrarse o abrirse del todo. */
#define CAMBIO_MS 400
#define FILAS_BANDA 16 /* las de cada tarea al pintar el velo */
/* Lo que se ve una explosion, en segundos de partida. */
#define DURA_ESTALLIDO 1.5f

static int elegida = EE_SK_MAPA_SIN_REGLAS;

/* El velo del jugador: un byte por celda de vision, de una partida a otra se rehace. */
static struct {
	unsigned char *celda; /* el que se dibuja: el de `nitido`, con el borde difuminado */
	unsigned char *nitido;
	size_t caben;
	int listo;         /* 0: el siguiente se pone de golpe */
	int quieto;        /* 1: ya es el de `vueltas` */
	uint32_t vueltas;
	unsigned reloj_ms;
} velo;

static size_t avisados; /* misiles que ya se han anunciado: en vuelo con el jugador avisado */

void niebla_elige(int modo)
{
	elegida = modo;
}

int niebla_elegida(void)
{
	return elegida;
}

void niebla_prepara(play_game *g)
{
	ee_sk_set_fog(&g->skirmish, elegida);
	velo.listo = 0;
	avisados = 0;
}

void niebla_libera(void)
{
	free(velo.celda);
	free(velo.nitido);
	memset(&velo, 0, sizeof velo);
}

int niebla_explorado(const play_game *g, float x, float y)
{
	return !g->escaramuza || ee_sk_seen(&g->skirmish, mi_equipo, x, y) != EE_SIN_EXPLORAR;
}

/* Media de cada celda con las de alrededor (1 2 1 en cada eje): sin ella los circulos
 * ensenan los escalones de la rejilla. */
static void difumina(int columnas, int filas)
{
	int i, j;

	for (j = 0; j < filas; j++) {
		const unsigned char *b = velo.nitido + (size_t)j * (size_t)columnas;
		const unsigned char *a = j ? b - columnas : b, *c = j + 1 < filas ? b + columnas : b;
		unsigned char *o = velo.celda + (size_t)j * (size_t)columnas;
		int antes = a[0] + 2 * b[0] + c[0], esta = antes, luego;

		for (i = 0; i < columnas; i++) {
			luego = i + 1 < columnas ? a[i + 1] + 2 * b[i + 1] + c[i + 1] : esta;
			o[i] = (unsigned char)((antes + 2 * esta + luego) >> 4);
			antes = esta;
			esta = luego;
		}
	}
}

/* Lo acerca a lo que se ve ahora. */
static const ee_vision *prepara_velo(const play_game *g)
{
	const ee_vision *v = ee_sk_vision(&g->skirmish);
	size_t n;
	int paso;

	if (!v || !ee_sk_has_fog(&g->skirmish))
		return NULL;
	n = (size_t)v->columnas * (size_t)v->filas;
	if (n > velo.caben) {
		velo.celda = (unsigned char *)ee_realloc(velo.celda, n);
		velo.nitido = (unsigned char *)ee_realloc(velo.nitido, n);
		velo.caben = n;
		velo.listo = 0;
	}
	if (!velo.listo) {
		memset(velo.nitido, 0, n);
		(void)ee_vision_velo(v, mi_equipo, velo.nitido, 255);
		difumina(v->columnas, v->filas);
		velo.listo = velo.quieto = 1;
	} else if (!velo.quieto || velo.vueltas != v->vueltas) {
		paso = (int)((g->reloj_ms - velo.reloj_ms) * 255u / CAMBIO_MS);
		if (paso <= 0)
			return v; /* la partida esta parada, o no ha dado tiempo */
		velo.quieto = ee_vision_velo(v, mi_equipo, velo.nitido, paso < 255 ? paso : 255) == 0;
		if (!velo.quieto)
			difumina(v->columnas, v->filas);
	}
	velo.vueltas = v->vueltas;
	velo.reloj_ms = g->reloj_ms;
	return v;
}

static int entre(int v, int menor, int mayor)
{
	return v < menor ? menor : v > mayor ? mayor : v;
}

/* Rayo de la camara por un punto de la pantalla, de -1 a 1, para profundidad 1. */
static void rayo(const play_view *v, float nx, float ny, float r[3])
{
	int k;

	for (k = 0; k < 3; k++)
		r[k] = nx / v->proj.m[0] * v->view.m[k] + ny / v->proj.m[5] * v->view.m[4 + k] -
			v->view.m[8 + k];
}

typedef struct {
	const ee_vision *v;
	const play_view *vista;
	ee_framebuffer *fb;
	float esquina[3], derecha[3], abajo[3], escala;
} velo_dibujo;

/* Oscurece un pixel. (u, t): donde cae, en 256 partes de celda de vision y sin recortar. */
static void vela(const ee_vision *v, unsigned char *o, int u, int t)
{
	const unsigned char *c, *d;
	int i, j, i1, luz;

	u = entre(u, 0, (v->columnas - 1) * 256);
	t = entre(t, 0, (v->filas - 1) * 256);
	i = u >> 8;
	j = t >> 8;
	i1 = i + 1 < v->columnas;
	c = velo.celda + (size_t)j * (size_t)v->columnas + (size_t)i;
	d = j + 1 < v->filas ? c + v->columnas : c;
	if ((c[0] & c[i1] & d[0] & d[i1]) == 255)
		return; /* a la vista: lo mas corriente */
	u &= 255;
	t &= 255;
	luz = c[0] * (256 - u) + c[i1] * u;
	luz = (luz * (256 - t) + (d[0] * (256 - u) + d[i1] * u) * t) >> 16;
	luz += luz >> 7; /* de 0 a 256 */
	o[0] = (unsigned char)(o[0] * luz >> 8);
	o[1] = (unsigned char)(o[1] * luz >> 8);
	o[2] = (unsigned char)(o[2] * luz >> 8);
}

static void vela_banda(void *datos, int tarea, int hilo)
{
	const velo_dibujo *q = (const velo_dibujo *)datos;
	const play_view *vista = q->vista;
	const ee_framebuffer *fb = q->fb;
	const float *eye = vista->cam.eye, *esquina = q->esquina, *derecha = q->derecha;
	const float *abajo = q->abajo;
	float escala = q->escala;
	int x, y = tarea * FILAS_BANDA, y1 = y + FILAS_BANDA < fb->height ? y + FILAS_BANDA : fb->height;

	(void)hilo;
	for (; y < y1; y++) {
		const float *prof = fb->depth + (size_t)y * (size_t)fb->width;
		unsigned char *o = fb->color + (size_t)y * (size_t)fb->width * 4;
		float fx = esquina[0] + abajo[0] * (float)y, fy = esquina[1] + abajo[1] * (float)y;
		float fz = esquina[2] + abajo[2] * (float)y;

		x = 0;
#if defined(__SSE2__) && !defined(EE_SIN_SSE)
		/* las mismas cuentas de abajo, de cuatro en cuatro */
		for (; x + 4 <= fb->width; x += 4, o += 16) {
			const __m128 uno = _mm_set1_ps(1.0f), cero = _mm_setzero_ps();
			const __m128i medio = _mm_set1_epi32(128);
			__m128 p = _mm_loadu_ps(prof + x), rx, ry, rz, w, bajo;
			__m128 fxs = _mm_cvtepi32_ps(_mm_setr_epi32(x, x + 1, x + 2, x + 3));
			int dentro = _mm_movemask_ps(_mm_cmpnge_ps(p, uno)), u[4], t[4], k;

			if (!dentro)
				continue;
			rx = _mm_add_ps(_mm_set1_ps(fx), _mm_mul_ps(_mm_set1_ps(derecha[0]), fxs));
			ry = _mm_add_ps(_mm_set1_ps(fy), _mm_mul_ps(_mm_set1_ps(derecha[1]), fxs));
			rz = _mm_add_ps(_mm_set1_ps(fz), _mm_mul_ps(_mm_set1_ps(derecha[2]), fxs));
			w = _mm_div_ps(_mm_set1_ps(vista->proj.m[11]), _mm_add_ps(_mm_sub_ps(_mm_mul_ps(p,
				_mm_set1_ps(2.0f)), uno), _mm_set1_ps(vista->proj.m[10])));
			bajo = _mm_and_ps(_mm_cmplt_ps(rz, cero), _mm_cmplt_ps(_mm_add_ps(_mm_set1_ps(eye[2]),
				_mm_mul_ps(rz, w)), cero));
			w = _mm_or_ps(_mm_andnot_ps(bajo, w), _mm_and_ps(bajo, _mm_div_ps(_mm_set1_ps(-eye[2]),
				rz)));
			_mm_storeu_si128((__m128i *)(void *)u, _mm_sub_epi32(_mm_cvttps_epi32(_mm_mul_ps(
				_mm_add_ps(_mm_set1_ps(eye[0]), _mm_mul_ps(rx, w)), _mm_set1_ps(escala))), medio));
			_mm_storeu_si128((__m128i *)(void *)t, _mm_sub_epi32(_mm_cvttps_epi32(_mm_mul_ps(
				_mm_add_ps(_mm_set1_ps(eye[1]), _mm_mul_ps(ry, w)), _mm_set1_ps(escala))), medio));
			for (k = 0; k < 4; k++)
				if (dentro >> k & 1)
					vela(q->v, o + 4 * k, u[k], t[k]);
		}
#endif
		for (; x < fb->width; x++, o += 4) {
			float rx, ry, rz, w;

			if (prof[x] >= 1.0f)
				continue; /* fuera del mapa */
			rx = fx + derecha[0] * (float)x;
			ry = fy + derecha[1] * (float)x;
			rz = fz + derecha[2] * (float)x;
			w = vista->proj.m[11] / (prof[x] * 2.0f - 1.0f + vista->proj.m[10]);
			if (rz < 0.0f && eye[2] + rz * w < 0.0f)
				w = -eye[2] / rz; /* el fondo del agua cuenta como su superficie */
			vela(q->v, o, (int)((eye[0] + rx * w) * escala) - 128,
				(int)((eye[1] + ry * w) * escala) - 128);
		}
	}
}

void niebla_a_la_gpu(play_game *g)
{
	const ee_vision *v = prepara_velo(g);

	if (v)
		ee_gpu_niebla(velo.celda, v->columnas, v->filas, (float)v->celda);
}

void niebla_pinta(play_game *g, ee_framebuffer *fb, const play_view *vista)
{
	velo_dibujo q;
	int k;

	if (gpu_en(fb))
		return;
	q.v = prepara_velo(g);
	if (!q.v)
		return;
	q.vista = vista;
	q.fb = fb;
	rayo(vista, 1.0f / (float)fb->width - 1.0f, 1.0f - 1.0f / (float)fb->height, q.esquina);
	for (k = 0; k < 3; k++) {
		q.derecha[k] = vista->view.m[k] / vista->proj.m[0] * 2.0f / (float)fb->width;
		q.abajo[k] = -vista->view.m[4 + k] / vista->proj.m[5] * 2.0f / (float)fb->height;
	}
	/* en 256 partes de celda de vision, para mezclar las cuatro de alrededor con enteros */
	q.escala = 256.0f / (float)q.v->celda;
	ee_hilos_reparte((fb->height + FILAS_BANDA - 1) / FILAS_BANDA, vela_banda, &q);
}

void niebla_minimapa(const play_game *g, ee_framebuffer *fb, const hud_zona *z)
{
	const ee_vision *v = ee_sk_has_fog(&g->skirmish) ? ee_sk_vision(&g->skirmish) : NULL;
	int i, j, i0 = z->x < 0 ? -z->x : 0;
	int i1 = z->x + z->w > fb->width ? fb->width - z->x : z->w;

	/* sin velo de este mapa todavia: lo prepara niebla_pinta, que va antes */
	if (!v || !velo.listo)
		return;
	for (j = 0; j < z->h; j++) {
		const unsigned char *fila = velo.celda + (size_t)(z->h - 1 - j) * (size_t)v->filas /
			(size_t)z->h * (size_t)v->columnas;
		unsigned char *o;

		if (z->y + j < 0 || z->y + j >= fb->height)
			continue;
		o = fb->color + ((size_t)(z->y + j) * (size_t)fb->width + (size_t)(z->x + i0)) * 4;
		for (i = i0; i < i1; i++, o += 4) {
			unsigned luz = fila[(uint32_t)i * (uint32_t)v->columnas / (uint32_t)z->w];

			if (luz == 255)
				continue;
			/* 0x05070a encima, como hud_rect() */
			o[0] = (unsigned char)((o[0] * luz + 5u * (255u - luz)) / 255u);
			o[1] = (unsigned char)((o[1] * luz + 7u * (255u - luz)) / 255u);
			o[2] = (unsigned char)((o[2] * luz + 10u * (255u - luz)) / 255u);
			o[3] = 255;
		}
	}
}

/* --------------------------------------------------------------- misiles */

static size_t elegidos(const play_game *g, int *sel)
{
	const ee_sk_match *m = &g->skirmish;
	size_t i, n = 0;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].team == mi_equipo && m->entities[i].selected &&
			ee_sk_is_launcher(m, &m->entities[i], NULL))
			sel[n++] = (int)i;
	return n;
}

/* Las bases no se mueven. */
static int hay_barco(const play_game *g)
{
	int sel[EE_SK_MAX_ENTITIES];
	size_t n = elegidos(g, sel), i;

	for (i = 0; i < n; i++)
		if (!g->skirmish.entities[sel[i]].building)
			return 1;
	return 0;
}

int misil_elegido(const play_game *g, float *falta)
{
	int sel[EE_SK_MAX_ENTITIES];
	size_t n = elegidos(g, sel), i;

	for (i = 0; falta && i < n; i++)
		if (!i || g->skirmish.entities[sel[i]].recarga < *falta)
			*falta = fmaxf(g->skirmish.entities[sel[i]].recarga, 0.0f);
	return n > 0;
}

/* `rc` es EE_MISIL_*; `falta`, los segundos para el siguiente. */
void misil_avisa(play_game *g, int rc, float falta)
{
	switch (rc) {
	case EE_MISIL_OK: snprintf(g->aviso, sizeof g->aviso, "Misil lanzado"); break;
	case EE_MISIL_RECARGA:
		snprintf(g->aviso, sizeof g->aviso, "Faltan %d s para el siguiente misil",
			(int)ceilf(falta));
		break;
	case EE_MISIL_LEJOS:
		snprintf(g->aviso, sizeof g->aviso, "El misil no llega tan lejos%s",
			hay_barco(g) ? ": acerca el submarino" : "");
		break;
	case EE_MISIL_SIN_EXPLORAR:
		snprintf(g->aviso, sizeof g->aviso, "Ah\xed no se ha explorado: el misil necesita saber "
			"a d\xf3nde va");
		break;
	default:
		snprintf(g->aviso, sizeof g->aviso, "El misil no se puede lanzar ah\xed");
		break;
	}
	g->aviso_error = rc != EE_MISIL_OK;
	g->aviso_ms = EE_PLAY_AVISO_MS;
}

void misil_lanza(play_game *g, float x, float y)
{
	int sel[EE_SK_MAX_ENTITIES];
	size_t n = elegidos(g, sel);
	ee_orden_resultado r;

	(void)manda_orden(g, &(ee_orden){ .que = EE_ORD_MISIL, .x = x, .y = y, .sel = sel, .n = n }, &r);
	if (!g->red) /* en red se avisa al hacerse: orden_hecha */
		misil_avisa(g, r.valor, r.falta);
}

int misil_vigila(play_game *g)
{
	const ee_misiles *q = &g->skirmish.misiles;
	size_t i, n = 0;
	int nuevo;

	for (i = 0; i < q->n; i++)
		n += q->lista[i].jugador != mi_equipo && (q->lista[i].avisados & EE_JUGADOR(mi_equipo));
	nuevo = n > avisados;
	avisados = n;
	if (nuevo) {
		snprintf(g->aviso, sizeof g->aviso, "\xa1Viene un misil! Aparta a los tuyos del c\xedrculo");
		g->aviso_error = 1;
		g->aviso_ms = EE_PLAY_AVISO_MS;
	}
	return nuevo;
}

static float suelo_en(const play_game *g, float x, float y)
{
	return altura_xy(&g->terrain, fmaxf(0.0f, fminf(x, (float)g->terrain.width)),
		fmaxf(0.0f, fminf(y, (float)g->terrain.height)));
}

/* Aro sobre el relieve y, con `relleno`, su interior. */
static void aro(const play_game *g, ee_framebuffer *fb, float x, float y, float radio, int grosor,
		uint32_t color, int alfa, int relleno)
{
	int sx[17], sy[17], i, k;

	for (i = 0; i < 17; i++) {
		float r = i < 16 ? radio : 0.0f, px = x + r * hud_anillo[i % 16][0];
		float py = y + r * hud_anillo[i % 16][1];

		proyecta_xy(g, px, py, suelo_en(g, px, py) + 0.04f, fb->width * 16, fb->height * 16,
			&sx[i], &sy[i]);
		if (sx[i] <= -100000)
			return; /* detras de la camara */
	}
	for (i = 0; relleno > 0 && i < 16; i += 2) {
		int vx[4], vy[4];

		for (k = 0; k < 4; k++) {
			vx[k] = sx[k ? (i + k - 1) % 16 : 16];
			vy[k] = sy[k ? (i + k - 1) % 16 : 16];
		}
		rellena_cuadrilatero(fb, vx, vy, color, relleno);
	}
	if (grosor > 0)
		hud_aro(fb, sx, sy, grosor, color, alfa);
}

/* El misil y su humo. */
static void pinta_misil(const play_game *g, ee_framebuffer *fb, const ee_misil *q)
{
	int k;

	for (k = 6; k >= 0; k--) {
		ee_misil antes = *q;
		float x, y, z, dir[3];
		int sx, sy;

		antes.queda += 0.12f * (float)k;
		if (antes.queda > antes.total)
			continue;
		ee_misil_donde(&antes, &x, &y, &z, dir);
		proyecta_xy(g, x, y, suelo_en(g, x, y) + z, fb->width, fb->height, &sx, &sy);
		if (sx < 0 || sy < 0 || sx >= fb->width || sy >= fb->height)
			continue;
		if (k)
			disco(fb, sx, sy, 2 + k / 2, (unsigned char)(225 - 12 * k),
				(unsigned char)(225 - 12 * k), (unsigned char)(228 - 10 * k));
		else
			disco(fb, sx, sy, 3, 255, 150, 60);
	}
}

void misil_pinta(const play_game *g, ee_framebuffer *fb)
{
	const ee_sk_match *m = &g->skirmish;
	unsigned k;
	size_t i;

	for (i = 0; g->modo_marcha == EE_PLAY_MODO_MISIL && i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		ee_misil_tipo t;
		float x, y;

		if (!e->alive || e->team != mi_equipo || !e->selected || !ee_sk_is_launcher(m, e, &t))
			continue;
		aro(g, fb, e->x, e->y, t.alcance, 72, 0xf0705fu, 200, 0);
		if (g->raton_dentro && !hud_bloquea_raton(g, g->raton_x, g->raton_y, fb->width,
			fb->height) && desproyecta_terreno(g, g->raton_x, g->raton_y, fb->width,
			fb->height, &x, &y) == 0)
			aro(g, fb, x, y, t.radio, 96, 0xf0705fu, 255, 70);
	}
	for (i = 0; i < m->misiles.n; i++) {
		const ee_misil *q = &m->misiles.lista[i];
		float x, y, z, dir[3];

		ee_misil_donde(q, &x, &y, &z, dir);
		if (q->jugador == mi_equipo || (q->avisados & EE_JUGADOR(mi_equipo)))
			aro(g, fb, q->x1, q->y1, q->tipo.radio, 96, 0xff5040u, 255, 60);
		if (q->jugador == mi_equipo || ee_sk_seen(m, mi_equipo, x, y) == EE_A_LA_VISTA)
			pinta_misil(g, fb, q);
	}
	for (k = 0; k < EE_SK_ESTALLIDOS && k < m->n_estallidos; k++) {
		const ee_sk_estallido *s = &m->estallidos[k];
		float hace = (m->time - s->cuando) / DURA_ESTALLIDO;

		if (hace < 0.0f || hace >= 1.0f || (nuclear_es_misil(s) && nuclear_cuantos(g)) || (s->equipo != mi_equipo &&
			ee_sk_seen(m, mi_equipo, s->x, s->y) != EE_A_LA_VISTA))
			continue;
		aro(g, fb, s->x, s->y, s->radio * (0.6f + 1.2f * hace), 0, hace < 0.4f ? 0xffc04au :
			0x8a7a70u, 0, (int)(230.0f * (1.0f - hace)));
		aro(g, fb, s->x, s->y, s->radio * (0.3f + 0.5f * hace), 0, 0xfff0c0u, 0,
			(int)(230.0f * (1.0f - hace)));
	}
}
