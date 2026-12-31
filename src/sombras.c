/* SPDX-License-Identifier: GPL-3.0-only */
/* Mapa de sombras oblicuo de los modelos sobre el suelo. */
#include "ee/sombras.h"
#include "ee/ee.h"
#include "ee/hilos.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Como en src/render.c: las mismas cuentas que sin SSE2, varias a la vez. */
#if defined(__SSE2__) && !defined(EE_SIN_SSE)
#define EE_CON_SSE
#include <emmintrin.h>
#endif

#define LADO_BLOQUE 16  /* del mapa, en texeles */
#define LADO_BALDOSA 16 /* de la pantalla, en pixeles */
#define ALTURA_VACIA -1.0e30f
/* Lo que tiene que sobresalir algo del suelo, en celdas, para darle sombra. */
#define MARGEN_ALTURA 0.02f
/* Escalones del tamano del texel: fijo mientras no cambie el zoom, para que las
 * sombras no tiemblen al mover la camara. */
#define TEXEL_MINIMO 0.002f
#define TEXEL_ESCALON 1.2f

/* Fondo a partir del cual la sombra es del todo la del agua. */
#define HONDURA_AGUA 0.15f

/* Luz que queda en plena sombra en rojo, verde y azul: la del cielo. */
static const float resto_suelo[3] = { 0.50f, 0.53f, 0.61f };
static const float resto_agua[3] = { 0.72f, 0.75f, 0.80f };

/* fminf y fmaxf son llamadas a la biblioteca */
static inline float menor(float a, float b)
{
	return a < b ? a : b;
}

static inline float mayor(float a, float b)
{
	return a > b ? a : b;
}

static void amplia(float caja[4], float x, float y)
{
	caja[0] = x < caja[0] ? x : caja[0];
	caja[1] = y < caja[1] ? y : caja[1];
	caja[2] = x > caja[2] ? x : caja[2];
	caja[3] = y > caja[3] ? y : caja[3];
}

/* Rayo de la camara por el punto (nx, ny) de la pantalla, de -1 a 1, con
 * componente 1 a lo largo del eje de la vista. */
static void rayo(const ee_mat4 *vista, const ee_mat4 *proy, float nx, float ny, float out[3])
{
	const float *m = vista->m;
	float a = nx / proy->m[0], b = ny / proy->m[5];
	int k;

	for (k = 0; k < 3; k++)
		out[k] = m[k] * a + m[4 + k] * b - m[8 + k];
}

/* Vertice en el mapa: texeles, altura y textura. */
typedef struct {
	float x, y, z, u, v;
} ee_vs;

/* Triangulo listo para rellenar, con los texeles que puede tocar. */
typedef struct ee_ts {
	struct ee_ts *siguiente;
	ee_vs v[3];
	float area, zmax;
	const unsigned char *px; /* nivel elegido de su textura, o NULL */
	int tw, th;
	int x0, y0, x1, y1;
} ee_ts;

/* Tramo de una malla pendiente. */
typedef struct {
	ee_draw d;
	const uint32_t *idx;
	uint32_t n;
	ee_ts *primero, *ultimo;
	int y0, y1; /* filas del mapa que tocan sus triangulos */
} ee_encargo;

struct ee_sombras_cola {
	ee_encargo *encargo;
	int n, capacidad;
	ee_bolsa bolsa[EE_HILOS_MAX];
};

int ee_sombras_encuadra(ee_sombras *s, const ee_camera *cam, float aspecto, const float luz[3],
		const float limite[4], float zmax, int lado)
{
	static const float esquina[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
	float caja[4] = { 1.0e30f, 1.0e30f, -1.0e30f, -1.0e30f };
	float tope[4] = { 1.0e30f, 1.0e30f, -1.0e30f, -1.0e30f };
	float medida, texel = TEXEL_MINIMO;
	ee_mat4 vista, proy;
	int k, j;

	s->ancho = s->alto = 0;
	if (!(luz[2] > 0.0f) || lado < 16)
		return -1;
	if (zmax < 0.0f)
		zmax = 0.0f;
	s->corre_x = luz[0] / luz[2];
	s->corre_y = luz[1] / luz[2];
	ee_view_matrix(cam, &vista);
	ee_proj_matrix(cam, aspecto, &proy);
	/* lo visible del suelo esta entre los planos z = 0 y z = zmax: basta con los
	 * cortes de las cuatro aristas de la vista con los dos */
	for (k = 0; k < 4; k++) {
		float d[3];

		rayo(&vista, &proy, esquina[k][0], esquina[k][1], d);
		for (j = 0; j < 2; j++) {
			float z = j ? zmax : 0.0f, t = cam->far_plane, p[3];
			int c;

			if (cam->eye[2] <= z)
				t = 0.0f;
			else if (d[2] * cam->far_plane < z - cam->eye[2])
				t = (z - cam->eye[2]) / d[2];
			for (c = 0; c < 3; c++)
				p[c] = cam->eye[c] + d[c] * t;
			amplia(caja, p[0] - p[2] * s->corre_x, p[1] - p[2] * s->corre_y);
			amplia(tope, limite[k == 1 || k == 2 ? 2 : 0] - z * s->corre_x,
				limite[k >= 2 ? 3 : 1] - z * s->corre_y);
		}
	}
	for (k = 0; k < 2; k++) {
		caja[k] = caja[k] > tope[k] ? caja[k] : tope[k];
		caja[k + 2] = caja[k + 2] < tope[k + 2] ? caja[k + 2] : tope[k + 2];
		if (!(caja[k] < caja[k + 2]))
			return -1;
	}
	medida = mayor(caja[2] - caja[0], caja[3] - caja[1]);
	while (texel * (float)(lado - 6) < medida)
		texel *= TEXEL_ESCALON;
	s->texel = texel;
	/* la esquina cae siempre en la misma rejilla del mundo; dos texeles de
	 * margen para el suavizado del borde */
	s->x0 = (floorf(caja[0] / texel) - 2.0f) * texel;
	s->y0 = (floorf(caja[1] / texel) - 2.0f) * texel;
	s->ancho = (int)((caja[2] - s->x0) / texel) + 4;
	s->alto = (int)((caja[3] - s->y0) / texel) + 4;
	return 0;
}

int ee_sombras_prepara(ee_sombras *s, const ee_camera *cam, float aspecto, const float luz[3],
		const float limite[4], float zmax, int lado)
{
	size_t n, i;
	int k;

	if (!s->cola)
		s->cola = (struct ee_sombras_cola *)ee_calloc(1, sizeof *s->cola);
	s->cola->n = 0;
	for (k = 0; k < EE_HILOS_MAX; k++)
		ee_bolsa_vacia(&s->cola->bolsa[k]);
	if (ee_sombras_encuadra(s, cam, aspecto, luz, limite, zmax, lado) != 0)
		return -1;
	n = (size_t)s->ancho * (size_t)s->alto;
	if (n > s->capacidad) {
		free(s->altura);
		s->altura = (float *)ee_malloc(n * sizeof *s->altura);
		s->capacidad = n;
	}
	for (i = 0; i < n; i++)
		s->altura[i] = ALTURA_VACIA;
	s->bloques_x = s->ancho / LADO_BLOQUE + 1;
	s->bloques_y = s->alto / LADO_BLOQUE + 1;
	n = (size_t)s->bloques_x * (size_t)s->bloques_y;
	if (n > s->capacidad_bloques) {
		free(s->cima);
		s->cima = (float *)ee_malloc(n * sizeof *s->cima);
		s->capacidad_bloques = n;
	}
	for (i = 0; i < n; i++)
		s->cima[i] = ALTURA_VACIA;
	return 0;
}

void ee_sombras_libera(ee_sombras *s)
{
	int k;

	if (s->cola) {
		for (k = 0; k < EE_HILOS_MAX; k++)
			ee_bolsa_libera(&s->cola->bolsa[k]);
		free(s->cola->encargo);
		free(s->cola);
	}
	free(s->altura);
	free(s->cima);
	free(s->baldosa);
	memset(s, 0, sizeof *s);
}

int ee_sombras_toca(const ee_sombras *s, float x, float y, float z, float radio)
{
	float u = x - z * s->corre_x - s->x0, v = y - z * s->corre_y - s->y0;
	float rx = radio * (1.0f + fabsf(s->corre_x)), ry = radio * (1.0f + fabsf(s->corre_y));

	return s->ancho > 0 && u > -rx && v > -ry && u < rx + (float)s->ancho * s->texel &&
		v < ry + (float)s->alto * s->texel;
}

/* floorf es una llamada en SSE2; las coordenadas de textura son pequenas. */
static inline float abajo(float v)
{
	float e = (float)(int)v;

	return e > v ? e - 1.0f : e;
}

/* Prepara un triangulo y lo deja en la bolsa. NULL si no toca el mapa. */
static ee_ts *prepara_tri(const ee_sombras *s, ee_bolsa *bolsa, const ee_vs v[3],
		const ee_image *tex)
{
	const ee_vs *a = &v[0], *b = &v[1], *c = &v[2];
	float area = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
	float fx0 = menor(a->x, menor(b->x, c->x)), fx1 = mayor(a->x, mayor(b->x, c->x));
	float fy0 = menor(a->y, menor(b->y, c->y)), fy1 = mayor(a->y, mayor(b->y, c->y));
	ee_ts *t;

	if (fabsf(area) < 1.0e-6f || !(fx1 > 0.0f) || !(fy1 > 0.0f) || !(fx0 < (float)s->ancho) ||
		!(fy0 < (float)s->alto))
		return NULL;
	t = (ee_ts *)ee_bolsa_pide(bolsa, sizeof *t);
	memset(t, 0, sizeof *t);
	memcpy(t->v, v, sizeof t->v);
	t->area = area;
	t->zmax = mayor(a->z, mayor(b->z, c->z));
	t->x0 = fx0 > 0.0f ? (int)fx0 : 0;
	t->y0 = fy0 > 0.0f ? (int)fy0 : 0;
	t->x1 = fx1 < (float)(s->ancho - 1) ? (int)fx1 : s->ancho - 1;
	t->y1 = fy1 < (float)(s->alto - 1) ? (int)fy1 : s->alto - 1;
	if (tex) {
		/* mismo criterio de nivel que el dibujo */
		float texeles = fabsf((b->u - a->u) * (c->v - a->v) - (c->u - a->u) * (b->v - a->v)) *
			(float)tex->width * (float)tex->height;
		float cabe = fabsf(area) * 2.0f;
		int nivel = 0;

		while (nivel < tex->n_mips && texeles > cabe) {
			cabe *= 4.0f;
			nivel++;
		}
		t->px = ee_image_level(tex, nivel, &t->tw, &t->th);
	}
	return t;
}

/* 1 si la textura tapa la luz en el punto de pesos `wb` y `wc`. */
static inline int opaco(const ee_ts *t, float wb, float wc)
{
	const ee_vs *a = &t->v[0], *b = &t->v[1], *c = &t->v[2];
	float u = a->u + (b->u - a->u) * wb + (c->u - a->u) * wc;
	float v = 1.0f - a->v - (b->v - a->v) * wb - (c->v - a->v) * wc;
	int tx = (int)((u - abajo(u)) * (float)t->tw);
	int ty = (int)((v - abajo(v)) * (float)t->th);

	tx = tx < t->tw ? tx : t->tw - 1;
	ty = ty < t->th ? ty : t->th - 1;
	return t->px[((size_t)ty * (size_t)t->tw + (size_t)tx) * 4 + 3] >= 128;
}

/* Rellena la parte de un triangulo que cae en la fila `fila_bloque` de bloques. El
 * mapa se queda con el maximo: el orden de los triangulos da igual. */
static void rellena(ee_sombras *s, const ee_ts *t, int fila_bloque)
{
	const ee_vs *a = &t->v[0], *b = &t->v[1], *c = &t->v[2];
	const unsigned char *px = t->px;
	const int x0 = t->x0, x1 = t->x1;
	const float inv = 1.0f / t->area, zmax = t->zmax;
	float bx, by, cx, cy, cota, inv_pend[3];
	int x, y, y0 = fila_bloque * LADO_BLOQUE, y1 = y0 + LADO_BLOQUE - 1;

	/* con dos texeles de margen, que es lo que mira el suavizado */
	for (x = (x0 > 2 ? x0 - 2 : 0) / LADO_BLOQUE; x <= (x1 + 2) / LADO_BLOQUE &&
		x < s->bloques_x; x++) {
		float *cima = &s->cima[(size_t)fila_bloque * (size_t)s->bloques_x + (size_t)x];

		*cima = zmax > *cima ? zmax : *cima;
	}
	y0 = t->y0 > y0 ? t->y0 : y0;
	y1 = t->y1 < y1 ? t->y1 : y1;
	if (y0 > y1)
		return;
	/* pesos de b y de c por texel y por fila */
	bx = (c->y - a->y) * inv;
	by = (a->x - c->x) * inv;
	cx = (a->y - b->y) * inv;
	cy = (b->x - a->x) * inv;
	cota = 0.05f + 4.0e-6f * (fabsf(a->x) + (float)s->ancho);
	inv_pend[0] = bx;
	inv_pend[1] = cx;
	inv_pend[2] = -bx - cx;
	for (x = 0; x < 3; x++)
		inv_pend[x] = fabsf(inv_pend[x]) < 1.0e-6f ? 0.0f : 1.0f / inv_pend[x];
	for (y = y0; y <= y1; y++) {
		float *fila = s->altura + (size_t)y * (size_t)s->ancho;
		float dy = (float)y + 0.5f - a->y, fb = by * dy, fc = cy * dy;

		float x_min = (float)x0, x_max = (float)x1;
		int fin, k;

		/* parte de la fila dentro del triangulo, como en src/render.c */
		for (k = 0; k < 3; k++) {
			float base = k == 0 ? fb : k == 1 ? fc : 1.0f - fb - fc, corte;

			if (inv_pend[k] == 0.0f)
				continue;
			corte = a->x - 0.5f - base * inv_pend[k];
			if (inv_pend[k] > 0.0f)
				x_min = mayor(x_min, corte - cota);
			else
				x_max = menor(x_max, corte + cota);
		}
		if (!(x_min <= x_max))
			continue;
		x = (int)x_min;
		x += (float)x < x_min;
		fin = (int)x_max;
#ifdef EE_CON_SSE
		/* de cuatro en cuatro mientras quepan; el resto, uno a uno */
		for (; x + 3 <= fin; x += 4) {
			__m128 dx = _mm_sub_ps(_mm_add_ps(_mm_add_ps(_mm_set1_ps((float)x),
				_mm_set_ps(3.0f, 2.0f, 1.0f, 0.0f)), _mm_set1_ps(0.5f)), _mm_set1_ps(a->x));
			__m128 wb = _mm_add_ps(_mm_set1_ps(fb), _mm_mul_ps(_mm_set1_ps(bx), dx));
			__m128 wc = _mm_add_ps(_mm_set1_ps(fc), _mm_mul_ps(_mm_set1_ps(cx), dx));
			__m128 hay = _mm_loadu_ps(fila + x), z, pasa;
			int dentro;

			z = _mm_add_ps(_mm_add_ps(_mm_set1_ps(a->z), _mm_mul_ps(_mm_set1_ps(b->z - a->z),
				wb)), _mm_mul_ps(_mm_set1_ps(c->z - a->z), wc));
			pasa = _mm_and_ps(_mm_and_ps(_mm_cmpge_ps(wb, _mm_setzero_ps()),
				_mm_cmpge_ps(wc, _mm_setzero_ps())), _mm_and_ps(_mm_cmple_ps(
				_mm_add_ps(wb, wc), _mm_set1_ps(1.0f)), _mm_cmpgt_ps(z, hay)));
			dentro = _mm_movemask_ps(pasa);
			if (!dentro)
				continue;
			if (px) {
				float b4[4], c4[4], z4[4];

				_mm_storeu_ps(b4, wb);
				_mm_storeu_ps(c4, wc);
				_mm_storeu_ps(z4, z);
				for (k = 0; k < 4; k++)
					if ((dentro >> k & 1) && opaco(t, b4[k], c4[k]))
						fila[x + k] = z4[k];
			} else {
				_mm_storeu_ps(fila + x, _mm_or_ps(_mm_and_ps(pasa, z),
					_mm_andnot_ps(pasa, hay)));
			}
		}
#endif
		for (; x <= fin; x++) {
			float dx = (float)x + 0.5f - a->x, z;
			float wb = fb + bx * dx, wc = fc + cx * dx;

			if (wb < 0.0f || wc < 0.0f || wb + wc > 1.0f)
				continue;
			z = a->z + (b->z - a->z) * wb + (c->z - a->z) * wc;
			if (z <= fila[x])
				continue;
			if (px && !opaco(t, wb, wc))
				continue;
			fila[x] = z;
		}
	}
}

/* Lleva al mapa los triangulos de un encargo. */
static void proyecta(void *datos, int tarea, int hilo)
{
	const ee_sombras *s = (const ee_sombras *)datos;
	ee_encargo *e = &s->cola->encargo[tarea];
	const ee_draw *d = &e->d;
	const uint32_t *idx = e->idx, n = e->n;
	const ee_cem *malla = d->mesh;
	const ee_cem_vertex *verts = ee_cem_frame_verts(malla, d->frame);
	const float *m = d->model.m;
	int con_tex = d->alpha_test && d->tex && d->uv_a >= 0 && d->uv_b >= 0;
	float inv = 1.0f / s->texel;
	uint32_t t;
	int k;

	if (!verts)
		verts = malla->verts;
	for (t = 0; t < n; t++) {
		ee_vs v[3];
		ee_ts *nuevo;

		for (k = 0; k < 3; k++) {
			uint32_t vi = idx[t * 3 + (uint32_t)k];
			const float *f;
			float x, y, z;

			if (vi >= malla->n_verts)
				return;
			f = verts[vi].f;
			x = m[0] * f[0] + m[1] * f[1] + m[2] * f[2] + m[3];
			y = m[4] * f[0] + m[5] * f[1] + m[6] * f[2] + m[7];
			z = m[8] * f[0] + m[9] * f[1] + m[10] * f[2] + m[11];
			v[k].x = (x - z * s->corre_x - s->x0) * inv;
			v[k].y = (y - z * s->corre_y - s->y0) * inv;
			v[k].z = z;
			v[k].u = con_tex ? f[d->uv_a] : 0.0f;
			v[k].v = con_tex ? f[d->uv_b] : 0.0f;
		}
		nuevo = prepara_tri(s, &s->cola->bolsa[hilo], v, con_tex ? d->tex : NULL);
		if (!nuevo)
			continue;
		if (e->ultimo)
			e->ultimo->siguiente = nuevo;
		else
			e->primero = nuevo;
		e->ultimo = nuevo;
		e->y0 = nuevo->y0 < e->y0 ? nuevo->y0 : e->y0;
		e->y1 = nuevo->y1 > e->y1 ? nuevo->y1 : e->y1;
	}
}

/* Una fila de bloques del mapa. */
static void rellena_fila(void *datos, int tarea, int hilo)
{
	ee_sombras *s = (ee_sombras *)datos;
	/* con el margen de `cima` */
	int y0 = tarea * LADO_BLOQUE - 2, y1 = (tarea + 1) * LADO_BLOQUE + 1, i;

	(void)hilo;
	for (i = 0; i < s->cola->n; i++) {
		const ee_encargo *e = &s->cola->encargo[i];
		const ee_ts *t;

		if (!e->primero || e->y0 > y1 || e->y1 < y0)
			continue;
		for (t = e->primero; t; t = t->siguiente)
			if (t->y0 <= y1 && t->y1 >= y0)
				rellena(s, t, tarea);
	}
}

static void tramo(ee_sombras *s, const ee_draw *d, const uint32_t *idx, uint32_t n)
{
	struct ee_sombras_cola *c = s->cola;
	ee_encargo *e;

	if (c->n == c->capacidad) {
		c->capacidad = c->capacidad ? c->capacidad * 2 : 256;
		c->encargo = (ee_encargo *)ee_realloc(c->encargo,
			(size_t)c->capacidad * sizeof *c->encargo);
	}
	e = &c->encargo[c->n++];
	e->d = *d;
	e->idx = idx;
	e->n = n;
	e->primero = e->ultimo = NULL;
	e->y0 = s->alto;
	e->y1 = 0;
}

void ee_sombras_modelo(ee_sombras *s, const ee_draw *d)
{
	const ee_cem *malla = d ? d->mesh : NULL;
	const uint32_t *idx;
	uint32_t n_main = 0, n = 0;
	int nivel, i;

	if (!s || s->ancho <= 0 || !malla || !malla->has_mesh || !malla->verts ||
		!malla->indices || malla->n_lods == 0)
		return;
	nivel = d->lod < 0 || (uint32_t)d->lod >= malla->n_lods ? 0 : d->lod;
	if (malla->n_materials <= 0) {
		idx = ee_cem_lod(malla, nivel, &n_main, &n);
		if (idx && n)
			tramo(s, d, idx, n);
		return;
	}
	for (i = 0; i < malla->n_materials; i++) {
		if (d->material >= 0 && d->material < malla->n_materials && i != d->material)
			continue;
		idx = ee_cem_lod_material(malla, nivel, i, &n_main, &n);
		if (idx && n)
			tramo(s, d, idx, n);
	}
}

/* Parte tapada, de 0 a 1, de una ventana de dos texeles de lado centrada en
 * (u, v): el borde de la sombra queda suave. */
static float tapado(const ee_sombras *s, float u, float v, float z)
{
	float fx, fy, suma = 0.0f, px[3], py[3];
	const float *fila;
	int x, y, i;

	u -= 0.5f;
	v -= 0.5f;
	x = (int)u;
	y = (int)v;
	fx = u - (float)x;
	fy = v - (float)y;
	/* el texel mas cercano entero y lo que cubre la ventana de sus vecinos */
	if (fx >= 0.5f) {
		x++;
		fx -= 1.0f;
	}
	if (fy >= 0.5f) {
		y++;
		fy -= 1.0f;
	}
	px[0] = 0.5f - fx;
	px[1] = 1.0f;
	px[2] = 0.5f + fx;
	py[0] = 0.5f - fy;
	py[1] = 1.0f;
	py[2] = 0.5f + fy;
	fila = s->altura + (size_t)(y - 1) * (size_t)s->ancho + (size_t)(x - 1);
	for (i = 0; i < 3; i++, fila += s->ancho)
		suma += py[i] * ((fila[0] > z ? px[0] : 0.0f) + (fila[1] > z ? px[1] : 0.0f) +
			(fila[2] > z ? px[2] : 0.0f));
	return suma * 0.25f;
}

/* Marca las baldosas de la pantalla donde puede caer alguna sombra. Lo que recibe
 * la de un bloque del mapa esta en sus rayos de luz, entre z = 0 y lo mas alto que
 * hay dibujado en el. */
static void marca_baldosas(ee_sombras *s, const ee_framebuffer *fb, const ee_camera *cam,
		const ee_mat4 *vista, const ee_mat4 *proy)
{
	float lado = s->texel * LADO_BLOQUE;
	size_t n;
	int bx, by, k, x, y;

	s->baldosas_x = (fb->width + LADO_BALDOSA - 1) / LADO_BALDOSA;
	s->baldosas_y = (fb->height + LADO_BALDOSA - 1) / LADO_BALDOSA;
	n = (size_t)s->baldosas_x * (size_t)s->baldosas_y;
	if (n > s->capacidad_baldosas) {
		free(s->baldosa);
		s->baldosa = (unsigned char *)ee_malloc(n);
		s->capacidad_baldosas = n;
	}
	memset(s->baldosa, 0, n);
	for (by = 0; by < s->bloques_y; by++)
		for (bx = 0; bx < s->bloques_x; bx++) {
			float cima = s->cima[(size_t)by * (size_t)s->bloques_x + (size_t)bx];
			float caja[4] = { 1.0e30f, 1.0e30f, -1.0e30f, -1.0e30f };
			int todo = 0, r[4];

			if (cima <= 0.0f)
				continue;
			for (k = 0; k < 8; k++) {
				float z = k & 4 ? cima : 0.0f, w;
				float px = s->x0 + (float)(bx + (k & 1)) * lado + z * s->corre_x;
				float py = s->y0 + (float)(by + (k >> 1 & 1)) * lado + z * s->corre_y;
				const float *m = vista->m;

				w = -(m[8] * px + m[9] * py + m[10] * z + m[11]);
				if (w < cam->near_plane) {
					todo = 1;
					break;
				}
				amplia(caja, ((m[0] * px + m[1] * py + m[2] * z + m[3]) * proy->m[0] / w *
						0.5f + 0.5f) * (float)fb->width,
					(0.5f - (m[4] * px + m[5] * py + m[6] * z + m[7]) * proy->m[5] / w *
						0.5f) * (float)fb->height);
			}
			if (todo) {
				memset(s->baldosa, 1, n);
				return;
			}
			if (!(caja[2] > -1.0f && caja[3] > -1.0f && caja[0] < (float)fb->width + 1.0f &&
				caja[1] < (float)fb->height + 1.0f))
				continue;
			/* con un pixel de margen por el redondeo */
			r[0] = caja[0] > 1.0f ? (int)(caja[0] - 1.0f) / LADO_BALDOSA : 0;
			r[1] = caja[1] > 1.0f ? (int)(caja[1] - 1.0f) / LADO_BALDOSA : 0;
			r[2] = caja[2] + 1.0f < (float)fb->width ? (int)(caja[2] + 1.0f) / LADO_BALDOSA :
				s->baldosas_x - 1;
			r[3] = caja[3] + 1.0f < (float)fb->height ? (int)(caja[3] + 1.0f) / LADO_BALDOSA :
				s->baldosas_y - 1;
			for (y = r[1]; y <= r[3]; y++)
				for (x = r[0]; x <= r[2]; x++)
					s->baldosa[(size_t)y * (size_t)s->baldosas_x + (size_t)x] = 1;
		}
}

/* Lo que comparten los hilos al oscurecer la pantalla. */
typedef struct {
	const ee_sombras *s;
	ee_framebuffer *fb;
	const ee_camera *cam;
	ee_mat4 proy;
	float d0[3], dx[3], dy[3]; /* rayo del primer pixel y sus incrementos */
} ee_oscurece;

/* Oscurece el pixel `o`, que cae en el punto (u, v) del mapa, a la altura z y con
 * `agua` de fondo, si tiene sombra. */
static inline void oscurece(const ee_sombras *s, unsigned char *o, float u, float v, float z,
		float agua)
{
	float t;
	int k, parte;

	if (s->cima[(size_t)((int)v / LADO_BLOQUE) * (size_t)s->bloques_x +
		(size_t)((int)u / LADO_BLOQUE)] <= z + MARGEN_ALTURA)
		return;
	t = tapado(s, u, v, z + MARGEN_ALTURA);
	if (t <= 0.0f)
		return;
	for (k = 0; k < 3; k++) {
		float resto = resto_suelo[k] + (resto_agua[k] - resto_suelo[k]) * agua;

		parte = (int)(256.0f * (1.0f - t * (1.0f - resto)));
		o[k] = (unsigned char)((o[k] * parte) >> 8);
	}
}

#ifdef EE_CON_SSE
static inline __m128 elige(__m128 cual, __m128 si, __m128 no)
{
	return _mm_or_ps(_mm_and_ps(cual, si), _mm_andnot_ps(cual, no));
}

/* Cuatro pixeles seguidos desde la columna x; las cuentas son las de
 * oscurece_fila. */
static inline void oscurece_cuatro(const ee_oscurece *q, const float r[3], const float *prof,
		unsigned char *o, int x)
{
	const ee_sombras *s = q->s;
	const __m128 cero = _mm_setzero_ps(), uno = _mm_set1_ps(1.0f), dos = _mm_set1_ps(2.0f);
	const __m128 inv = _mm_set1_ps(1.0f / s->texel);
	__m128 col = _mm_add_ps(_mm_set1_ps((float)x), _mm_set_ps(3.0f, 2.0f, 1.0f, 0.0f));
	__m128 p = _mm_loadu_ps(prof), rx, ry, rz, w, z, u, v, mojado, agua, menos_z;
	float u4[4], v4[4], z4[4], agua4[4];
	int k, vale = _mm_movemask_ps(_mm_cmplt_ps(p, uno));

	if (!vale)
		return;
	rx = _mm_add_ps(_mm_set1_ps(r[0]), _mm_mul_ps(_mm_set1_ps(q->dx[0]), col));
	ry = _mm_add_ps(_mm_set1_ps(r[1]), _mm_mul_ps(_mm_set1_ps(q->dx[1]), col));
	rz = _mm_add_ps(_mm_set1_ps(r[2]), _mm_mul_ps(_mm_set1_ps(q->dx[2]), col));
	w = _mm_div_ps(_mm_set1_ps(q->proy.m[11]), _mm_add_ps(_mm_sub_ps(_mm_mul_ps(p, dos), uno),
		_mm_set1_ps(q->proy.m[10])));
	z = _mm_add_ps(_mm_set1_ps(q->cam->eye[2]), _mm_mul_ps(rz, w));
	mojado = _mm_and_ps(_mm_cmplt_ps(z, cero), _mm_cmplt_ps(rz, cero));
	menos_z = _mm_xor_ps(z, _mm_set1_ps(-0.0f));
	agua = _mm_and_ps(mojado, elige(_mm_cmpgt_ps(z, _mm_set1_ps(-HONDURA_AGUA)),
		_mm_div_ps(menos_z, _mm_set1_ps(HONDURA_AGUA)), uno));
	w = elige(mojado, _mm_div_ps(_mm_set1_ps(-q->cam->eye[2]), rz), w);
	z = _mm_andnot_ps(mojado, z);
	u = _mm_mul_ps(_mm_sub_ps(_mm_sub_ps(_mm_add_ps(_mm_set1_ps(q->cam->eye[0]),
		_mm_mul_ps(rx, w)), _mm_mul_ps(z, _mm_set1_ps(s->corre_x))), _mm_set1_ps(s->x0)), inv);
	v = _mm_mul_ps(_mm_sub_ps(_mm_sub_ps(_mm_add_ps(_mm_set1_ps(q->cam->eye[1]),
		_mm_mul_ps(ry, w)), _mm_mul_ps(z, _mm_set1_ps(s->corre_y))), _mm_set1_ps(s->y0)), inv);
	vale &= _mm_movemask_ps(_mm_and_ps(
		_mm_and_ps(_mm_cmpge_ps(u, dos), _mm_cmpge_ps(v, dos)),
		_mm_and_ps(_mm_cmplt_ps(u, _mm_set1_ps((float)(s->ancho - 2))),
			_mm_cmplt_ps(v, _mm_set1_ps((float)(s->alto - 2))))));
	if (!vale)
		return;
	_mm_storeu_ps(u4, u);
	_mm_storeu_ps(v4, v);
	_mm_storeu_ps(z4, z);
	_mm_storeu_ps(agua4, agua);
	for (k = 0; k < 4; k++)
		if (vale >> k & 1)
			oscurece(s, o + k * 4, u4[k], v4[k], z4[k], agua4[k]);
}
#endif

/* Una fila de baldosas de la pantalla. */
static void oscurece_fila(void *datos, int tarea, int hilo)
{
	const ee_oscurece *q = (const ee_oscurece *)datos;
	const ee_sombras *s = q->s;
	const ee_camera *cam = q->cam;
	ee_framebuffer *fb = q->fb;
	const float *d0 = q->d0, *dx = q->dx, *dy = q->dy, *proy = q->proy.m;
	const float inv = 1.0f / s->texel;
	const float umax = (float)(s->ancho - 2), vmax = (float)(s->alto - 2);
	int x, y, k;

	(void)hilo;
	for (y = tarea * LADO_BALDOSA; y < (tarea + 1) * LADO_BALDOSA && y < fb->height; y++) {
		const float *prof = fb->depth + (size_t)y * (size_t)fb->width;
		const unsigned char *baldosa = s->baldosa +
			(size_t)(y / LADO_BALDOSA) * (size_t)s->baldosas_x;
		unsigned char *o = fb->color + (size_t)y * (size_t)fb->width * 4;
		float r[3];

		for (k = 0; k < 3; k++)
			r[k] = d0[k] + dy[k] * (float)y;
		for (x = 0; x < fb->width; x++, o += 4) {
			float rx, ry, rz, w, z, u, v, agua = 0.0f;

			if (!baldosa[x / LADO_BALDOSA]) {
				o += (LADO_BALDOSA - 1) * 4;
				x += LADO_BALDOSA - 1;
				continue;
			}
#ifdef EE_CON_SSE
			/* una baldosa entera son cuatro grupos; en el borde puede no haberlos */
			if (x + 3 < fb->width) {
				oscurece_cuatro(q, r, prof + x, o, x);
				x += 3;
				o += 12;
				continue;
			}
#endif
			if (prof[x] >= 1.0f)
				continue; /* aqui no hay suelo */
			rx = r[0] + dx[0] * (float)x;
			ry = r[1] + dx[1] * (float)x;
			rz = r[2] + dx[2] * (float)x;
			/* distancia a lo largo del eje de la vista */
			w = proy[11] / (prof[x] * 2.0f - 1.0f + proy[10]);
			z = cam->eye[2] + rz * w;
			if (z < 0.0f && rz < 0.0f) {
				/* el suelo a ras del agua no da un cero exacto: el paso de
				 * una a otra es gradual */
				agua = z > -HONDURA_AGUA ? -z / HONDURA_AGUA : 1.0f;
				w = -cam->eye[2] / rz;
				z = 0.0f;
			}
			u = (cam->eye[0] + rx * w - z * s->corre_x - s->x0) * inv;
			v = (cam->eye[1] + ry * w - z * s->corre_y - s->y0) * inv;
			if (!(u >= 2.0f && v >= 2.0f && u < umax && v < vmax))
				continue;
			oscurece(s, o, u, v, z, agua);
		}
	}
}

void ee_sombras_aplica(ee_sombras *s, ee_framebuffer *fb, const ee_camera *cam)
{
	ee_mat4 vista;
	ee_oscurece q;
	int k;

	if (!s || s->ancho <= 0 || !fb || !fb->color || !fb->depth)
		return;
	if (s->cola->n > 0) {
		ee_hilos_reparte(s->cola->n, proyecta, s);
		ee_hilos_reparte(s->bloques_y, rellena_fila, s);
		s->cola->n = 0;
	}
	q.s = s;
	q.fb = fb;
	q.cam = cam;
	ee_view_matrix(cam, &vista);
	ee_proj_matrix(cam, (float)fb->width / (float)fb->height, &q.proy);
	/* rayo del primer pixel y lo que cambia por columna y por fila */
	rayo(&vista, &q.proy, 1.0f / (float)fb->width - 1.0f, 1.0f - 1.0f / (float)fb->height, q.d0);
	for (k = 0; k < 3; k++) {
		q.dx[k] = vista.m[k] / q.proy.m[0] * 2.0f / (float)fb->width;
		q.dy[k] = -vista.m[4 + k] / q.proy.m[5] * 2.0f / (float)fb->height;
	}
	marca_baldosas(s, fb, cam, &vista, &q.proy);
	ee_hilos_reparte(s->baldosas_y, oscurece_fila, &q);
}
