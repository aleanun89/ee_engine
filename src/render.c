/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: rasterizador 3D por software. */
#include "ee/render.h"
#include "ee/ee.h"
#include "ee/hilos.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Con SSE2 se hacen varias cuentas de cada vez: las mismas y en el mismo orden que
 * sin el, asi que los pixeles no cambian. -DEE_SIN_SSE lo quita, para compararlo. */
#if defined(__SSE2__) && !defined(EE_SIN_SSE)
#define EE_CON_SSE
#include <emmintrin.h>
#endif

/* Vertice ya proyectado a pantalla. Los atributos que se interpolan con
 * correccion de perspectiva van multiplicados por 1/w. */
typedef struct {
	float x, y; /* posicion en pantalla */
	float z;    /* profundidad 0..1, lineal en pantalla */
	float iw;   /* 1/w */
	float u, v;
	float r, g, b;
} ee_pv;

/* Cuanto se alejan las caras traseras, como parte del radio de la malla. Las dos
 * caras de una vela no siempre estan trianguladas igual, y la trasera puede
 * sobresalir un poco por delante de la otra. */
#define EE_SEPARACION_TRASERA 0.03f

/* Luz y muestreo: cada malla en cola se queda con los de su momento. */
typedef struct {
	float light[3];
	float ambient, diffuse;
	int bilinear;
	int con_cielo; /* 1 = luz de ee_render_set_sky */
	float cielo[3], suelo[3], sol[3];
	float tope;    /* luz maxima de un pixel */
} ee_luz;

static ee_luz g_luz = { { 0.45f, 0.55f, 0.70f }, 0.35f, 0.75f, 0, 0, { 0.0f, 0.0f, 0.0f },
	{ 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, 1.0f };

void ee_render_set_filter(int bilinear)
{
	g_luz.bilinear = bilinear;
}

void ee_render_set_light(float x, float y, float z, float ambient, float diffuse)
{
	float l = sqrtf(x * x + y * y + z * z);

	if (l > 1.0e-6f) {
		g_luz.light[0] = x / l;
		g_luz.light[1] = y / l;
		g_luz.light[2] = z / l;
	}
	g_luz.ambient = ambient;
	g_luz.diffuse = diffuse;
}

void ee_render_set_sky(const float cielo[3], const float suelo[3], const float sol[3])
{
	g_luz.con_cielo = cielo && suelo && sol;
	g_luz.tope = g_luz.con_cielo ? EE_LUZ_TOPE : 1.0f;
	if (!g_luz.con_cielo)
		return;
	memcpy(g_luz.cielo, cielo, sizeof g_luz.cielo);
	memcpy(g_luz.suelo, suelo, sizeof g_luz.suelo);
	memcpy(g_luz.sol, sol, sizeof g_luz.sol);
}

int ee_render_get_sky(float cielo[3], float suelo[3], float sol[3])
{
	memcpy(cielo, g_luz.cielo, sizeof g_luz.cielo);
	memcpy(suelo, g_luz.suelo, sizeof g_luz.suelo);
	memcpy(sol, g_luz.sol, sizeof g_luz.sol);
	return g_luz.con_cielo;
}

void ee_render_get_light(float light[3], float *ambient, float *diffuse)
{
	if (light) {
		light[0] = g_luz.light[0];
		light[1] = g_luz.light[1];
		light[2] = g_luz.light[2];
	}
	if (ambient)
		*ambient = g_luz.ambient;
	if (diffuse)
		*diffuse = g_luz.diffuse;
}

int ee_render_get_filter(void)
{
	return g_luz.bilinear;
}

int ee_fb_init(ee_framebuffer *fb, int width, int height)
{
	if (!fb || width <= 0 || height <= 0)
		return -1;
	fb->width = width;
	fb->height = height;
	fb->color = (unsigned char *)ee_calloc((size_t)width * height, 4);
	fb->depth = (float *)ee_malloc((size_t)width * height * sizeof *fb->depth);
	ee_fb_clear(fb, 0, 0, 0);
	return 0;
}

/* Filas de una banda, que es lo que hace un hilo de cada vez. */
#define FILAS_BANDA 16

static int bandas_de(const ee_framebuffer *fb)
{
	return (fb->height + FILAS_BANDA - 1) / FILAS_BANDA;
}

typedef struct {
	ee_framebuffer *fb;
	unsigned char pixel[4];
} ee_borrado;

static void borra_banda(void *datos, int tarea, int hilo)
{
	const ee_borrado *b = (const ee_borrado *)datos;
	const ee_framebuffer *fb = b->fb;
	int y0 = tarea * FILAS_BANDA;
	int y1 = y0 + FILAS_BANDA < fb->height ? y0 + FILAS_BANDA : fb->height;
	size_t i, desde = (size_t)y0 * (size_t)fb->width, hasta = (size_t)y1 * (size_t)fb->width;

	(void)hilo;
	for (i = desde; i < hasta; i++)
		memcpy(fb->color + i * 4, b->pixel, 4);
	if (fb->depth)
		for (i = desde; i < hasta; i++)
			fb->depth[i] = 1.0e30f;
}

void ee_fb_clear(ee_framebuffer *fb, unsigned char r, unsigned char g, unsigned char b)
{
	ee_borrado borrado;
	int i, n;

	if (!fb || !fb->color)
		return;
	borrado.fb = fb;
	borrado.pixel[0] = r;
	borrado.pixel[1] = g;
	borrado.pixel[2] = b;
	borrado.pixel[3] = 255;
	n = bandas_de(fb);
	/* en los pequenos cuesta mas despertar a los hilos */
	if ((size_t)fb->width * (size_t)fb->height >= 256 * 256)
		ee_hilos_reparte(n, borra_banda, &borrado);
	else
		for (i = 0; i < n; i++)
			borra_banda(&borrado, i, 0);
}

void ee_fb_free(ee_framebuffer *fb)
{
	if (!fb)
		return;
	free(fb->color);
	free(fb->depth);
	fb->color = NULL;
	fb->depth = NULL;
	fb->width = fb->height = 0;
}

/* ---------------------------------------------------------------- matrices */

void ee_mat4_identity(ee_mat4 *m)
{
	int i;

	for (i = 0; i < 16; i++)
		m->m[i] = (i % 5 == 0) ? 1.0f : 0.0f;
}

void ee_mat4_mul(ee_mat4 *out, const ee_mat4 *a, const ee_mat4 *b)
{
	ee_mat4 r;
	int i, j, k;

	for (i = 0; i < 4; i++) {
		for (j = 0; j < 4; j++) {
			float s = 0.0f;
			for (k = 0; k < 4; k++)
				s += a->m[i * 4 + k] * b->m[k * 4 + j];
			r.m[i * 4 + j] = s;
		}
	}
	*out = r;
}

void ee_mat4_translate(ee_mat4 *m, float x, float y, float z)
{
	ee_mat4 t;

	ee_mat4_identity(&t);
	t.m[3] = x;
	t.m[7] = y;
	t.m[11] = z;
	ee_mat4_mul(m, m, &t);
}

void ee_mat4_scale(ee_mat4 *m, float x, float y, float z)
{
	ee_mat4 t;

	ee_mat4_identity(&t);
	t.m[0] = x;
	t.m[5] = y;
	t.m[10] = z;
	ee_mat4_mul(m, m, &t);
}

void ee_mat4_rotate_y(ee_mat4 *m, float radians)
{
	ee_mat4 t;
	float c = cosf(radians), s = sinf(radians);

	ee_mat4_identity(&t);
	t.m[0] = c;
	t.m[2] = -s;
	t.m[8] = s;
	t.m[10] = c;
	ee_mat4_mul(m, m, &t);
}

void ee_mat4_rotate_x(ee_mat4 *m, float radians)
{
	ee_mat4 t;
	float c = cosf(radians), s = sinf(radians);

	ee_mat4_identity(&t);
	t.m[5] = c;
	t.m[6] = s;
	t.m[9] = -s;
	t.m[10] = c;
	ee_mat4_mul(m, m, &t);
}

void ee_mat4_rotate_z(ee_mat4 *m, float radians)
{
	ee_mat4 t;
	float c = cosf(radians), s = sinf(radians);

	ee_mat4_identity(&t);
	t.m[0] = c;
	t.m[1] = s;
	t.m[4] = -s;
	t.m[5] = c;
	ee_mat4_mul(m, m, &t);
}

static void mat4_vec(const ee_mat4 *m, const float v[3], float out[3])
{
	out[0] = m->m[0] * v[0] + m->m[1] * v[1] + m->m[2] * v[2];
	out[1] = m->m[4] * v[0] + m->m[5] * v[1] + m->m[6] * v[2];
	out[2] = m->m[8] * v[0] + m->m[9] * v[1] + m->m[10] * v[2];
}

static void mat4_point(const ee_mat4 *m, const float v[3], float out[3])
{
	out[0] = m->m[0] * v[0] + m->m[1] * v[1] + m->m[2] * v[2] + m->m[3];
	out[1] = m->m[4] * v[0] + m->m[5] * v[1] + m->m[6] * v[2] + m->m[7];
	out[2] = m->m[8] * v[0] + m->m[9] * v[1] + m->m[10] * v[2] + m->m[11];
}

void ee_view_matrix(const ee_camera *cam, ee_mat4 *out)
{
	float f[3], s[3], u[3], up[3];
	float l;
	int i;

	for (i = 0; i < 3; i++) {
		f[i] = cam->target[i] - cam->eye[i];
		up[i] = cam->up[i];
	}
	l = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
	if (l < 1.0e-9f) {
		ee_mat4_identity(out);
		return;
	}
	for (i = 0; i < 3; i++)
		f[i] /= l;

	s[0] = f[1] * up[2] - f[2] * up[1];
	s[1] = f[2] * up[0] - f[0] * up[2];
	s[2] = f[0] * up[1] - f[1] * up[0];
	l = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
	if (l < 1.0e-9f) {
		/* la direccion de la vista es paralela a la de arriba */
		s[0] = 1.0f;
		s[1] = 0.0f;
		s[2] = 0.0f;
	} else {
		for (i = 0; i < 3; i++)
			s[i] /= l;
	}
	u[0] = s[1] * f[2] - s[2] * f[1];
	u[1] = s[2] * f[0] - s[0] * f[2];
	u[2] = s[0] * f[1] - s[1] * f[0];

	ee_mat4_identity(out);
	out->m[0] = s[0];
	out->m[1] = s[1];
	out->m[2] = s[2];
	out->m[3] = -(s[0] * cam->eye[0] + s[1] * cam->eye[1] + s[2] * cam->eye[2]);
	out->m[4] = u[0];
	out->m[5] = u[1];
	out->m[6] = u[2];
	out->m[7] = -(u[0] * cam->eye[0] + u[1] * cam->eye[1] + u[2] * cam->eye[2]);
	out->m[8] = -f[0];
	out->m[9] = -f[1];
	out->m[10] = -f[2];
	out->m[11] = (f[0] * cam->eye[0] + f[1] * cam->eye[1] + f[2] * cam->eye[2]);
}

void ee_proj_matrix(const ee_camera *cam, float aspect, ee_mat4 *out)
{
	float f = 1.0f / tanf(cam->fov_deg * 3.14159265f / 360.0f);
	float n = cam->near_plane, fa = cam->far_plane;

	ee_mat4_identity(out);
	out->m[0] = f / aspect;
	out->m[5] = f;
	out->m[10] = (fa + n) / (n - fa);
	out->m[11] = (2.0f * fa * n) / (n - fa);
	out->m[14] = -1.0f;
	out->m[15] = 0.0f;
}

/* ------------------------------------------------------------- rasterizado */

static float edge_fn(const ee_pv *p0, const ee_pv *p1, float x, float y)
{
	return (p1->x - p0->x) * (y - p0->y) - (p1->y - p0->y) * (x - p0->x);
}

/* Nivel de una textura, ya elegido. */
typedef struct {
	const unsigned char *px;
	int width, height;
} ee_nivel;

/* Elige el nivel reducido de un triangulo por la relacion entre los texeles y
 * los pixeles que ocupa: uno por nivel cada vez que se cuadruplica. Es el mismo
 * en todo el triangulo; los modelos y el terreno usan triangulos pequenos. */
static void elige_nivel(const ee_image *tex, const ee_pv *a, const ee_pv *b, const ee_pv *c,
		float area, ee_nivel *out)
{
	int nivel = 0;

	if (tex->n_mips > 0) {
		float ua = a->u / a->iw, va = a->v / a->iw;
		float ub = b->u / b->iw - ua, vb = b->v / b->iw - va;
		float uc = c->u / c->iw - ua, vc = c->v / c->iw - va;
		float texeles = fabsf(ub * vc - uc * vb) * (float)tex->width * (float)tex->height;
		float pixeles = fabsf(area) * 2.0f;

		while (nivel < tex->n_mips && texeles > pixeles) {
			pixeles *= 4.0f;
			nivel++;
		}
	}
	out->px = ee_image_level(tex, nivel, &out->width, &out->height);
}

/* Parte entera hacia abajo; floorf es una llamada en SSE2. Las coordenadas de
 * textura no se acercan al limite de int. */
static inline int entero_abajo(float v)
{
	int i = (int)v;

	return i - (v < (float)i);
}

/* Texel repetido; casi todas las texturas tienen lados potencia de dos. */
static inline int repite(int x, int lado)
{
	if (!(lado & (lado - 1)))
		return x & (lado - 1);
	x %= lado;
	return x < 0 ? x + lado : x;
}

static inline void sample_tex(const ee_nivel *tex, float u, float v, int bilinear,
		unsigned char out[4])
{
	/* las texturas del juego se repiten; la v va como en OpenGL: 1 es la
	 * fila superior de la imagen, 0 la inferior */
	if (!bilinear) {
		int x = repite(entero_abajo(u * tex->width), tex->width);
		int y = repite(entero_abajo((1.0f - v) * tex->height), tex->height);

		memcpy(out, tex->px + ((size_t)y * tex->width + x) * 4, 4);
	} else {
		/* en 1/256 de texel */
		int fx = entero_abajo((u * tex->width - 0.5f) * 256.0f);
		int fy = entero_abajo(((1.0f - v) * tex->height - 0.5f) * 256.0f);
		int wx = fx & 255, wy = fy & 255, k;
		/* un desplazamiento a la derecha de un negativo depende del compilador */
		int x0 = (fx - wx) / 256, y0 = (fy - wy) / 256;
		const unsigned char *f0 = tex->px + (size_t)repite(y0, tex->height) * tex->width * 4;
		const unsigned char *f1 = tex->px + (size_t)repite(y0 + 1, tex->height) * tex->width * 4;
		size_t c0 = (size_t)repite(x0, tex->width) * 4;
		size_t c1 = (size_t)repite(x0 + 1, tex->width) * 4;
		uint32_t p[4], par[2];

		memcpy(&p[0], f0 + c0, 4);
		memcpy(&p[1], f0 + c1, 4);
		memcpy(&p[2], f1 + c0, 4);
		memcpy(&p[3], f1 + c1, 4);
		/* dos canales de cada vez; el orden de los bytes da igual porque a
		 * todos se les hace lo mismo */
		for (k = 0; k < 2; k++) {
			uint32_t a = (p[0] >> (8 * k) & 0xff00ffu) * (uint32_t)(256 - wx) +
				(p[1] >> (8 * k) & 0xff00ffu) * (uint32_t)wx;
			uint32_t b = (p[2] >> (8 * k) & 0xff00ffu) * (uint32_t)(256 - wx) +
				(p[3] >> (8 * k) & 0xff00ffu) * (uint32_t)wx;

			a = a >> 8 & 0xff00ffu;
			b = b >> 8 & 0xff00ffu;
			par[k] = (a * (uint32_t)(256 - wy) + b * (uint32_t)wy) >> 8 & 0xff00ffu;
		}
		p[0] = par[0] | par[1] << 8;
		memcpy(out, p, 4);
	}
}

#ifndef EE_CON_SSE
/* La luz puede pasar de 1 (EE_LUZ_TOPE). */
static inline unsigned char canal(float v)
{
	return (unsigned char)(v < 255.0f ? v : 255.0f);
}

static inline float tope(float v, float maximo)
{
	v = v > 0.0f ? v : 0.0f;
	return v < maximo ? v : maximo;
}
#endif

/* Lo que comparten los triangulos de un tramo. */
typedef struct {
	const ee_image *tex; /* NULL = color plano */
	unsigned char flat[4];
	float tint[3];
	int alpha_test, blend, bilinear;
	float tope;
} ee_aspecto;

/* Triangulo ya proyectado, con las filas que puede tocar (el final, fuera). */
typedef struct ee_tri {
	struct ee_tri *siguiente;
	const ee_aspecto *aspecto;
	ee_pv v[3];
	float area;
	int x0, y0, x1, y1;
	ee_nivel nivel;
} ee_tri;

/* Prepara un triangulo para un bufer de `ancho` x `alto`. 0 si no lo toca. */
static int prepara_tri(ee_tri *t, int ancho, int alto, const ee_pv *a, const ee_pv *b,
		const ee_pv *c, const ee_image *tex)
{
	float area;
	float minx, miny, maxx, maxy;
	int x0, x1, y0, y1;

	area = edge_fn(a, b, c->x, c->y);
	if (fabsf(area) < 1.0e-8f)
		return 0;

	minx = a->x;
	if (b->x < minx)
		minx = b->x;
	if (c->x < minx)
		minx = c->x;
	maxx = a->x;
	if (b->x > maxx)
		maxx = b->x;
	if (c->x > maxx)
		maxx = c->x;
	miny = a->y;
	if (b->y < miny)
		miny = b->y;
	if (c->y < miny)
		miny = c->y;
	maxy = a->y;
	if (b->y > maxy)
		maxy = b->y;
	if (c->y > maxy)
		maxy = c->y;

	x0 = (int)floorf(minx);
	x1 = (int)ceilf(maxx);
	y0 = (int)floorf(miny);
	y1 = (int)ceilf(maxy);
	if (x0 < 0)
		x0 = 0;
	if (y0 < 0)
		y0 = 0;
	if (x1 > ancho - 1)
		x1 = ancho - 1;
	if (y1 > alto - 1)
		y1 = alto - 1;
	if (x0 > x1 || y0 > y1)
		return 0;
	memset(&t->nivel, 0, sizeof t->nivel);
	if (tex)
		elige_nivel(tex, a, b, c, area, &t->nivel);
	t->v[0] = *a;
	t->v[1] = *b;
	t->v[2] = *c;
	t->area = area;
	t->x0 = x0;
	t->y0 = y0;
	t->x1 = x1;
	t->y1 = y1 + 1;
	return 1;

}

#ifdef EE_CON_SSE
/* Un triangulo preparado para calcular cuatro pixeles seguidos a la vez: cada
 * atributo, repetido, en los vertices a, b y c. */
typedef struct {
	__m128 iw[3], u[3], v[3], rgb[3][3];
	__m128 g1x, g2x, dzx, ax;
	__m128 fondo[3], tint[3]; /* color plano y tinte */
	__m128 maximo, ancho, alto; /* de la luz y del nivel de textura */
	/* si los dos lados son potencia de dos: por cuanto se desplaza la fila y las
	 * mascaras que repiten la textura */
	int directa;
	__m128i salto, repite_x, repite_y;
} ee_cuatro;

static void prepara_cuatro(ee_cuatro *q, const ee_tri *t, float g1x, float g2x, float dzx)
{
	const ee_aspecto *as = t->aspecto;
	int k;

	for (k = 0; k < 3; k++) {
		q->iw[k] = _mm_set1_ps(t->v[k].iw);
		q->u[k] = _mm_set1_ps(t->v[k].u);
		q->v[k] = _mm_set1_ps(t->v[k].v);
		q->rgb[0][k] = _mm_set1_ps(t->v[k].r);
		q->rgb[1][k] = _mm_set1_ps(t->v[k].g);
		q->rgb[2][k] = _mm_set1_ps(t->v[k].b);
		q->fondo[k] = _mm_set1_ps(as->flat[k]);
		q->tint[k] = _mm_set1_ps(as->tint[k]);
	}
	q->g1x = _mm_set1_ps(g1x);
	q->g2x = _mm_set1_ps(g2x);
	q->dzx = _mm_set1_ps(dzx);
	q->ax = _mm_set1_ps(t->v[0].x);
	q->maximo = _mm_set1_ps(as->tope);
	q->ancho = _mm_set1_ps((float)t->nivel.width);
	q->alto = _mm_set1_ps((float)t->nivel.height);
	q->directa = as->tex && !as->bilinear && !(t->nivel.width & (t->nivel.width - 1)) &&
		!(t->nivel.height & (t->nivel.height - 1));
	for (k = 0; k < 30 && 1 << k < t->nivel.width; k++)
		;
	q->salto = _mm_cvtsi32_si128(k);
	q->repite_x = _mm_set1_epi32(t->nivel.width - 1);
	q->repite_y = _mm_set1_epi32(t->nivel.height - 1);
}

static inline __m128 interpola(const __m128 v[3], __m128 b0, __m128 b1, __m128 b2)
{
	return _mm_add_ps(_mm_add_ps(_mm_mul_ps(b0, v[0]), _mm_mul_ps(b1, v[1])),
		_mm_mul_ps(b2, v[2]));
}

/* entero_abajo de cuatro valores */
static inline __m128i enteros_abajo(__m128 v)
{
	__m128i i = _mm_cvttps_epi32(v);

	return _mm_add_epi32(i, _mm_castps_si128(_mm_cmplt_ps(v, _mm_cvtepi32_ps(i))));
}

/* Texeles de los pixeles de `dentro`, que se queda sin los transparentes. */
static inline __m128i texeles(const ee_cuatro *q, const ee_tri *t, __m128 u, __m128 v,
		int *dentro)
{
	const ee_nivel *n = &t->nivel;
	const int recorta = t->aspecto->alpha_test;
	uint32_t texel[4] = { 0, 0, 0, 0 };
	int i;

	if (q->directa) {
		__m128i x = enteros_abajo(_mm_mul_ps(u, q->ancho));
		__m128i y = enteros_abajo(_mm_mul_ps(_mm_sub_ps(_mm_set1_ps(1.0f), v), q->alto));
		__m128i en;
		int e[4];

		/* con las mascaras, los pixeles de fuera tambien caen en la textura: se
		 * leen todos */
		en = _mm_or_si128(_mm_sll_epi32(_mm_and_si128(y, q->repite_y), q->salto),
			_mm_and_si128(x, q->repite_x));
		_mm_storeu_si128((__m128i *)e, en);
		for (i = 0; i < 4; i++)
			memcpy(&texel[i], n->px + (size_t)e[i] * 4, 4);
		en = _mm_unpacklo_epi64(
			_mm_unpacklo_epi32(_mm_cvtsi32_si128((int)texel[0]), _mm_cvtsi32_si128((int)texel[1])),
			_mm_unpacklo_epi32(_mm_cvtsi32_si128((int)texel[2]), _mm_cvtsi32_si128((int)texel[3])));
		if (recorta) /* alfa >= 128: su bit alto es el del signo */
			*dentro &= _mm_movemask_ps(_mm_castsi128_ps(en));
		return en;
	}
	if (t->aspecto->bilinear) {
		float u4[4], v4[4];

		_mm_storeu_ps(u4, u);
		_mm_storeu_ps(v4, v);
		for (i = 0; i < 4; i++) {
			unsigned char c[4];

			if (!(*dentro >> i & 1))
				continue;
			sample_tex(n, u4[i], v4[i], 1, c);
			memcpy(&texel[i], c, 4);
		}
	} else {
		__m128i x = enteros_abajo(_mm_mul_ps(u, q->ancho));
		__m128i y = enteros_abajo(_mm_mul_ps(_mm_sub_ps(_mm_set1_ps(1.0f), v), q->alto));
		int x4[4], y4[4];

		_mm_storeu_si128((__m128i *)x4, x);
		_mm_storeu_si128((__m128i *)y4, y);
		for (i = 0; i < 4; i++)
			if (*dentro >> i & 1)
				memcpy(&texel[i], n->px + ((size_t)repite(y4[i], n->height) *
					(size_t)n->width + (size_t)repite(x4[i], n->width)) * 4, 4);
	}
	if (recorta)
		for (i = 0; i < 4; i++)
			if (texel[i] >> 24 < 128)
				*dentro &= ~(1 << i);
	return _mm_loadu_si128((const __m128i *)texel);
}

/* Color sobre lo que ya hay en `o`, con el alfa del texel. */
static void mezcla_pixel(unsigned char *o, uint32_t color, unsigned alfa, int blend)
{
	int k;

	for (k = 0; k < 3; k++) {
		int c = (int)(color >> (8 * k) & 255), a = (int)alfa;
		int v = blend == EE_BLEND_ALPHA ? (c * a + o[k] * (255 - a)) / 255 : o[k] + c;

		o[k] = (unsigned char)(v > 255 ? 255 : v);
	}
	o[3] = 255;
}

/* Una fila, de `ini` a `fin`, los dos incluidos. */
static inline void fila_cuatro(ee_framebuffer *fb, const ee_cuatro *q, const ee_tri *t, int py,
		int ini, int fin, float g1, float g2, float zfila)
{
	const __m128 cero = _mm_setzero_ps(), uno = _mm_set1_ps(1.0f);
	const __m128 orden = _mm_set_ps(3.0f, 2.0f, 1.0f, 0.0f);
	const ee_aspecto *as = t->aspecto;
	size_t fila = (size_t)py * (size_t)fb->width;
	int px, i, k;

	for (px = ini; px <= fin; px += 4) {
		float *prof = fb->depth + fila + (size_t)px;
		unsigned char *o = fb->color + (fila + (size_t)px) * 4;
		int quedan = fin - px + 1, dentro = quedan < 4 ? (1 << quedan) - 1 : 15;
		__m128 dx, b0, b1, b2, z, hay, bien, iw, w;
		__m128i texel = _mm_setzero_si128(), color;

		if (px + 3 < fb->width) {
			hay = _mm_loadu_ps(prof);
		} else {
			/* junto al borde derecho, sin salirse de la fila */
			float borde[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

			for (i = 0; i < quedan; i++)
				borde[i] = prof[i];
			hay = _mm_loadu_ps(borde);
		}
		/* las columnas son exactas en float: da igual sumar antes o despues */
		dx = _mm_sub_ps(_mm_add_ps(_mm_add_ps(_mm_set1_ps((float)px), orden),
			_mm_set1_ps(0.5f)), q->ax);
		b1 = _mm_add_ps(_mm_set1_ps(g1), _mm_mul_ps(q->g1x, dx));
		b2 = _mm_add_ps(_mm_set1_ps(g2), _mm_mul_ps(q->g2x, dx));
		b0 = _mm_sub_ps(_mm_sub_ps(uno, b1), b2);
		z = _mm_add_ps(_mm_set1_ps(zfila), _mm_mul_ps(q->dzx, dx));
		bien = _mm_and_ps(_mm_and_ps(_mm_cmpge_ps(b0, cero), _mm_cmpge_ps(b1, cero)),
			_mm_and_ps(_mm_cmpge_ps(b2, cero), _mm_cmplt_ps(z, hay)));
		dentro &= _mm_movemask_ps(bien);
		if (!dentro)
			continue;
		iw = interpola(q->iw, b0, b1, b2);
		dentro &= _mm_movemask_ps(_mm_cmpgt_ps(iw, _mm_set1_ps(1.0e-9f)));
		w = _mm_div_ps(uno, iw);
		if (as->tex) {
			texel = texeles(q, t, _mm_mul_ps(interpola(q->u, b0, b1, b2), w),
				_mm_mul_ps(interpola(q->v, b0, b1, b2), w), &dentro);
		}
		if (!dentro)
			continue;
		color = _mm_set1_epi32((int)0xff000000u); /* en x86 el alfa es el byte alto */
		for (k = 0; k < 3; k++) {
			__m128 c = _mm_mul_ps(interpola(q->rgb[k], b0, b1, b2), w);

			c = _mm_min_ps(_mm_max_ps(c, cero), q->maximo);
			if (as->tex)
				c = _mm_mul_ps(_mm_mul_ps(_mm_cvtepi32_ps(_mm_and_si128(
					_mm_srli_epi32(texel, 8 * k), _mm_set1_epi32(255))), c), q->tint[k]);
			else
				c = _mm_mul_ps(q->fondo[k], c);
			color = _mm_or_si128(color, _mm_slli_epi32(_mm_cvttps_epi32(
				_mm_min_ps(c, _mm_set1_ps(255.0f))), 8 * k));
		}
		if (px + 3 < fb->width && as->blend == EE_BLEND_OPAQUE) {
			/* los de fuera se quedan como estaban: son de la misma fila */
			__m128i cual = _mm_and_si128(_mm_set1_epi32(dentro), _mm_set_epi32(8, 4, 2, 1));
			__m128i fuera = _mm_cmpeq_epi32(cual, _mm_setzero_si128());

			_mm_storeu_si128((__m128i *)o, _mm_or_si128(_mm_andnot_si128(fuera, color),
				_mm_and_si128(fuera, _mm_loadu_si128((const __m128i *)o))));
			_mm_storeu_ps(prof, _mm_or_ps(_mm_andnot_ps(_mm_castsi128_ps(fuera), z),
				_mm_and_ps(_mm_castsi128_ps(fuera), hay)));
		} else {
			uint32_t color4[4], texel4[4];
			float z4[4];

			_mm_storeu_si128((__m128i *)color4, color);
			_mm_storeu_si128((__m128i *)texel4, texel);
			_mm_storeu_ps(z4, z);
			for (i = 0; i < 4; i++) {
				if (!(dentro >> i & 1))
					continue;
				if (as->blend == EE_BLEND_OPAQUE)
					memcpy(o + i * 4, &color4[i], 4);
				else
					mezcla_pixel(o + i * 4, color4[i], as->tex ? texel4[i] >> 24 : 255,
						as->blend);
				prof[i] = z4[i];
			}
		}
	}
}
#endif

/* Rellena las filas del triangulo que caen entre `y0` e `y1`, con el final fuera.
 * Cada pixel se calcula desde el vertice a: sale igual sea cual sea la banda. */
static void raster_tri(ee_framebuffer *fb, const ee_tri *tri, int y0, int y1)
{
	const ee_pv *a = &tri->v[0], *b = &tri->v[1], *c = &tri->v[2];
#ifdef EE_CON_SSE
	ee_cuatro cuatro;
#else
	const ee_aspecto *as = tri->aspecto;
	const ee_image *tex = as->tex;
	const unsigned char *flat = as->flat;
	const float *tint = as->tint;
	const float maximo = as->tope;
	const int alpha_test = as->alpha_test, blend = as->blend, bilinear = as->bilinear;
	const ee_nivel nivel = tri->nivel;
	float iw, z, u, v, r, g, bl;
	unsigned char t[4];
	int px;
#endif
	float inv_area = 1.0f / tri->area;
	int x0 = tri->x0, x1 = tri->x1, py;
	float g1x, g1y, g1, g2x, g2y, g2, cota, dzx, dzy, inv_pend[3];

	if (y0 < tri->y0)
		y0 = tri->y0;
	if (y1 > tri->y1)
		y1 = tri->y1;
	/* pesos de b y c: el de a es lo que falta hasta 1. Se calculan desde a en
	 * cada pixel; sumando incrementos, el error acumulado en un triangulo grande
	 * llega a la profundidad y el suelo asoma por encima de lo que lo tapa. */
	g1x = (c->y - a->y) * inv_area;
	g1y = (a->x - c->x) * inv_area;
	g2x = (a->y - b->y) * inv_area;
	g2y = (b->x - a->x) * inv_area;
	/* holgura del recorrido por el redondeo, en pixeles; quien decide es la
	 * prueba de cada pixel */
	cota = 0.05f + 4.0e-6f * (fabsf(a->x) + (float)fb->width);
	inv_pend[0] = g1x;
	inv_pend[1] = g2x;
	inv_pend[2] = -g1x - g2x;
	for (py = 0; py < 3; py++)
		inv_pend[py] = fabsf(inv_pend[py]) < 1.0e-6f ? 0.0f : 1.0f / inv_pend[py];
	/* la profundidad es lineal en la pantalla */
	dzx = g1x * (b->z - a->z) + g2x * (c->z - a->z);
	dzy = g1y * (b->z - a->z) + g2y * (c->z - a->z);

#ifdef EE_CON_SSE
	prepara_cuatro(&cuatro, tri, g1x, g2x, dzx);
#endif

	for (py = y0; py < y1; py++) {
		float dy = (float)py + 0.5f - a->y, x_min = (float)x0, x_max = (float)x1;
		int ini, fin, k;

		g1 = g1y * dy;
		g2 = g2y * dy;
		/* parte de la fila donde los tres pesos son positivos */
		for (k = 0; k < 3; k++) {
			float base = k == 0 ? g1 : k == 1 ? g2 : 1.0f - g1 - g2, corte;

			if (inv_pend[k] == 0.0f)
				continue; /* casi paralela a la fila: decide cada pixel */
			corte = a->x - 0.5f - base * inv_pend[k];
			if (inv_pend[k] > 0.0f)
				x_min = corte - cota > x_min ? corte - cota : x_min;
			else
				x_max = corte + cota < x_max ? corte + cota : x_max;
		}
		if (!(x_min <= x_max))
			continue;
		ini = (int)x_min;
		ini += (float)ini < x_min;
		fin = (int)x_max;
#ifdef EE_CON_SSE
		fila_cuatro(fb, &cuatro, tri, py, ini, fin, g1, g2, a->z + dzy * dy);
#else
		for (px = ini; px <= fin; px++) {
			float dx = (float)px + 0.5f - a->x;
			float b1 = g1 + g1x * dx, b2 = g2 + g2x * dx, b0 = 1.0f - b1 - b2;

			if (b0 >= 0.0f && b1 >= 0.0f && b2 >= 0.0f) {
				size_t idx = (size_t)py * fb->width + px;

				z = a->z + dzy * dy + dzx * dx;
				if (z < fb->depth[idx]) {
					iw = b0 * a->iw + b1 * b->iw + b2 * c->iw;
					if (iw > 1.0e-9f) {
						float w = 1.0f / iw;
						unsigned char cr, cg, cb;

						if (tex) {
							u = (b0 * a->u + b1 * b->u + b2 * c->u) * w;
							v = (b0 * a->v + b1 * b->v + b2 * c->v) * w;
							sample_tex(&nivel, u, v, bilinear, t);
							if (alpha_test && t[3] < 128)
								continue;
						}
						r = tope((b0 * a->r + b1 * b->r + b2 * c->r) * w, maximo);
						g = tope((b0 * a->g + b1 * b->g + b2 * c->g) * w, maximo);
						bl = tope((b0 * a->b + b1 * b->b + b2 * c->b) * w, maximo);
						if (tex) {
							cr = canal(t[0] * r * tint[0]);
							cg = canal(t[1] * g * tint[1]);
							cb = canal(t[2] * bl * tint[2]);
						} else {
							t[3] = 255;
							cr = canal(flat[0] * r);
							cg = canal(flat[1] * g);
							cb = canal(flat[2] * bl);
						}
						if (blend == EE_BLEND_OPAQUE) {
							fb->color[idx * 4 + 0] = cr;
							fb->color[idx * 4 + 1] = cg;
							fb->color[idx * 4 + 2] = cb;
						} else if (blend == EE_BLEND_ALPHA) {
							int al = t[3];
							unsigned char *dst = fb->color + idx * 4;

							dst[0] = (unsigned char)((cr * al + dst[0] * (255 - al)) / 255);
							dst[1] = (unsigned char)((cg * al + dst[1] * (255 - al)) / 255);
							dst[2] = (unsigned char)((cb * al + dst[2] * (255 - al)) / 255);
						} else { /* EE_BLEND_ADD */
							unsigned char *dst = fb->color + idx * 4;
							int s;

							s = dst[0] + cr;
							dst[0] = (unsigned char)(s > 255 ? 255 : s);
							s = dst[1] + cg;
							dst[1] = (unsigned char)(s > 255 ? 255 : s);
							s = dst[2] + cb;
							dst[2] = (unsigned char)(s > 255 ? 255 : s);
						}
						fb->color[idx * 4 + 3] = 255;
						fb->depth[idx] = z;
					}
				}
			}
		}
#endif
	}
}

/* Trabajo en cola: una malla, o un material suyo, con todo lo que hace falta para
 * dibujarla despues. */
typedef struct {
	ee_draw d;
	ee_mat4 mv, proj;
	ee_luz luz;
	float near_z, separacion;
	const uint32_t *idx;
	uint32_t n_main, n_all;
	int tint_extra;
	int proyectado; /* 1 = ya tiene sus triangulos */
	ee_tri *primero, *ultimo;
	int y0, y1;
} ee_encargo;

struct ee_cola {
	ee_framebuffer *fb;
	ee_encargo *encargo;
	int n, capacidad;
	ee_bolsa bolsa[EE_HILOS_MAX];
};

static ee_cola *g_cola; /* la que esta abierta */

/* A donde van los triangulos de un tramo: al bufer, o a su encargo si no es NULL. */
typedef struct {
	ee_framebuffer *fb;
	ee_encargo *encargo;
	ee_bolsa *bolsa;
} ee_salida;

static void emite(const ee_salida *s, const ee_pv *a, const ee_pv *b, const ee_pv *c,
		const ee_aspecto *as)
{
	ee_encargo *e = s->encargo;
	ee_tri t, *nuevo;

	if (!prepara_tri(&t, s->fb->width, s->fb->height, a, b, c, as->tex))
		return;
	t.siguiente = NULL;
	t.aspecto = as;
	if (!e) {
		raster_tri(s->fb, &t, 0, s->fb->height);
		return;
	}
	nuevo = (ee_tri *)ee_bolsa_pide(s->bolsa, sizeof *nuevo);
	*nuevo = t;
	if (e->ultimo)
		e->ultimo->siguiente = nuevo;
	else
		e->primero = nuevo;
	e->ultimo = nuevo;
	e->y0 = t.y0 < e->y0 ? t.y0 : e->y0;
	e->y1 = t.y1 > e->y1 ? t.y1 : e->y1;
}

/* Proyecta un punto en coordenadas de vista a pantalla. `lejos` lo aleja solo
 * en la profundidad: ni se mueve en la pantalla ni cambia su 1/w. */
static void project(const ee_mat4 *proj, const float v[3], float lejos, ee_framebuffer *fb,
		ee_pv *out)
{
	float cx, cy, cw, vz = v[2] - lejos, cz = proj->m[10] * vz + proj->m[11];

	cx = proj->m[0] * v[0] + proj->m[2] * v[2];
	cy = proj->m[5] * v[1] + proj->m[6] * v[2];
	cw = -v[2];
	if (cw < 1.0e-9f)
		cw = 1.0e-9f;
	out->iw = 1.0f / cw;
	out->x = ((cx * out->iw) * 0.5f + 0.5f) * fb->width;
	out->y = (1.0f - ((cy * out->iw) * 0.5f + 0.5f)) * fb->height;
	out->z = (lejos > 0.0f ? cz / -vz : cz * out->iw) * 0.5f + 0.5f;
}

/* Recorta un poligono en coordenadas de vista contra el plano z = -near. */
static int clip_near(const ee_pv *in, int n, float near_z, ee_pv *out)
{
	int i, m = 0;

	for (i = 0; i < n; i++) {
		const ee_pv *a = &in[i];
		const ee_pv *b = &in[(i + 1) % n];
		float da = a->z - near_z, db = b->z - near_z;

		if (da <= 0.0f)
			out[m++] = *a;
		if ((da < 0.0f && db > 0.0f) || (da > 0.0f && db < 0.0f)) {
			float t = da / (da - db);
			ee_pv p;
			p.x = a->x + (b->x - a->x) * t;
			p.y = a->y + (b->y - a->y) * t;
			p.z = a->z + (b->z - a->z) * t;
			p.iw = a->iw + (b->iw - a->iw) * t;
			p.u = a->u + (b->u - a->u) * t;
			p.v = a->v + (b->v - a->v) * t;
			p.r = a->r + (b->r - a->r) * t;
			p.g = a->g + (b->g - a->g) * t;
			p.b = a->b + (b->b - a->b) * t;
			out[m++] = p;
		}
	}
	return m;
}

/* Dibuja un tramo de triangulos: los `n_main` primeros son del tramo principal
 * y el resto, si `tint_extra`, se tinen con el color de jugador. `separacion`:
 * cuanto se alejan las caras traseras cuando se dibujan las dos. */
static int draw_range(const ee_salida *salida, const ee_draw *d, const ee_luz *luz_de,
		const ee_aspecto aspecto[2], const ee_mat4 *mv, const ee_mat4 *proj, float near_z,
		const uint32_t *idx, uint32_t n_main,
		uint32_t n_all, int tint_extra, float separacion)
{
	const ee_cem *mesh = d->mesh;
	const ee_cem_vertex *verts = ee_cem_frame_verts(mesh, d->frame);
	uint32_t t, k;
	int drawn = 0;

	if (!verts)
		verts = mesh->verts;
	if (!verts)
		return 0;

	for (t = 0; t < n_all; t++) {
		ee_pv vin[3], vout[4], pv[4];
		int i, n_clip;
		const ee_aspecto *as = &aspecto[t >= n_main && tint_extra];
		float lejos = 0.0f;

		for (i = 0; i < 3; i++) {
			uint32_t vi = idx[t * 3 + i];
			const float *f;
			float pos[3], nrm[3];
			float luz[3];

			if (vi >= mesh->n_verts)
				return drawn;
			f = verts[vi].f;
			mat4_point(mv, f, pos);
			/* la normal se lleva a coordenadas de mundo y se ilumina ahi */
			mat4_vec(&d->model, f + 3, nrm);
			{
				float l = sqrtf(nrm[0] * nrm[0] + nrm[1] * nrm[1] + nrm[2] * nrm[2]);
				if (l > 1.0e-6f) {
					nrm[0] /= l;
					nrm[1] /= l;
					nrm[2] /= l;
				} else {
					nrm[0] = nrm[1] = 0.0f;
					nrm[2] = 1.0f;
				}
			}
			{
				float nd = nrm[0] * luz_de->light[0] + nrm[1] * luz_de->light[1] + nrm[2] * luz_de->light[2];
				if (nd < 0.0f)
					nd = 0.0f;
				if (luz_de->con_cielo) {
					float alto = 0.5f + 0.5f * nrm[2];

					for (k = 0; k < 3; k++)
						luz[k] = luz_de->suelo[k] + (luz_de->cielo[k] - luz_de->suelo[k]) * alto +
							luz_de->sol[k] * nd;
				} else {
					luz[0] = luz_de->ambient + luz_de->diffuse * nd;
					if (luz[0] > 1.0f)
						luz[0] = 1.0f;
					luz[1] = luz[2] = luz[0];
				}
			}

			vin[i].x = pos[0];
			vin[i].y = pos[1];
			vin[i].z = pos[2];
			vin[i].iw = 1.0f;
			if (d->tex && d->uv_a >= 0 && d->uv_b >= 0) {
				vin[i].u = f[d->uv_a] * (d->uv_scale_x > 0.0f ? d->uv_scale_x : 1.0f);
				vin[i].v = f[d->uv_b] * (d->uv_scale_y > 0.0f ? d->uv_scale_y : 1.0f);
			} else {
				vin[i].u = 0.0f;
				vin[i].v = 0.0f;
			}
			vin[i].r = luz[0];
			vin[i].g = luz[1];
			vin[i].b = luz[2];
		}

		n_clip = clip_near(vin, 3, near_z, vout);
		if (n_clip < 3)
			continue;

		if (d->cull != EE_CULL_NONE || separacion > 0.0f) {
			/* La camara esta en el origen: la cara la mira si su normal apunta
			 * hacia el, es decir, si normal * vertice < 0. Se comprueba antes
			 * de recortar. */
			const ee_pv *p0 = &vin[0];
			float e1[3], e2[3], hacia;
			int front;

			e1[0] = vin[1].x - p0->x;
			e1[1] = vin[1].y - p0->y;
			e1[2] = vin[1].z - p0->z;
			e2[0] = vin[2].x - p0->x;
			e2[1] = vin[2].y - p0->y;
			e2[2] = vin[2].z - p0->z;
			hacia = (e1[1] * e2[2] - e1[2] * e2[1]) * p0->x +
				(e1[2] * e2[0] - e1[0] * e2[2]) * p0->y +
				(e1[0] * e2[1] - e1[1] * e2[0]) * p0->z;
			front = hacia < 0.0f;
			if (d->cull != EE_CULL_NONE && (d->cull == EE_CULL_BACK) != front)
				continue;
			if (!front)
				lejos = separacion;
		}
		for (i = 0; i < n_clip; i++) {
			float v3[3];

			/* project() solo escribe posicion y 1/w: el resto de atributos
			 * (uv y color ya divididos por w) vienen del vertice recortado */
			pv[i] = vout[i];
			v3[0] = vout[i].x;
			v3[1] = vout[i].y;
			v3[2] = vout[i].z;
			project(proj, v3, lejos, salida->fb, &pv[i]);
			/* los atributos se interpolan divididos por w */
			pv[i].u *= pv[i].iw;
			pv[i].v *= pv[i].iw;
			pv[i].r *= pv[i].iw;
			pv[i].g *= pv[i].iw;
			pv[i].b *= pv[i].iw;
		}
		for (k = 1; k + 1 < (uint32_t)n_clip; k++) {
			emite(salida, &pv[0], &pv[k], &pv[k + 1], as);
			drawn++;
		}
	}
	return drawn;
}

/* Aspecto de los triangulos normales de un tramo y de los de color de jugador. */
static void prepara_aspecto(const ee_draw *d, const ee_luz *luz, ee_aspecto as[2])
{
	int k, i;

	for (k = 0; k < 2; k++) {
		as[k].tex = d->tex;
		as[k].alpha_test = d->alpha_test;
		as[k].blend = d->blend;
		as[k].bilinear = luz->bilinear;
		as[k].tope = luz->tope;
		for (i = 0; i < 3; i++) {
			as[k].flat[i] = k ? d->tint[i] : d->color[i];
			as[k].tint[i] = k ? d->tint[i] / 255.0f : 1.0f;
		}
		as[k].flat[3] = 255;
	}
}

/* Triangulos que dara un tramo si es facil saberlo: ninguno se descarta ni se
 * recorta. -1 si no. */
static int cuenta_tramo(const ee_draw *d, const ee_mat4 *mv, float near_z, const uint32_t *idx,
		uint32_t n_all)
{
	const ee_cem_vertex *verts = ee_cem_frame_verts(d->mesh, d->frame);
	const float *m = mv->m;
	uint32_t i;

	if (d->cull != EE_CULL_NONE)
		return -1;
	if (!verts)
		verts = d->mesh->verts;
	for (i = 0; i < n_all * 3; i++) {
		const float *f;

		if (idx[i] >= d->mesh->n_verts)
			return -1;
		f = verts[idx[i]].f;
		if (!(m[8] * f[0] + m[9] * f[1] + m[10] * f[2] + m[11] <= near_z))
			return -1;
	}
	return (int)n_all;
}

/* Prepara los triangulos de un encargo. Devuelve cuantos son. */
static int proyecta_encargo(ee_cola *c, ee_encargo *e, int hilo)
{
	/* en la bolsa: los encargos cambian de sitio si la cola crece */
	ee_aspecto *as = (ee_aspecto *)ee_bolsa_pide(&c->bolsa[hilo], 2 * sizeof *as);
	ee_salida salida;

	prepara_aspecto(&e->d, &e->luz, as);
	salida.fb = c->fb;
	salida.encargo = e;
	salida.bolsa = &c->bolsa[hilo];
	e->proyectado = 1;
	e->y0 = c->fb->height;
	e->y1 = 0;
	return draw_range(&salida, &e->d, &e->luz, as, &e->mv, &e->proj, e->near_z, e->idx,
		e->n_main, e->n_all, e->tint_extra, e->separacion);
}

/* Dibuja un tramo o, si su bufer tiene la cola abierta, lo deja en ella. */
static int dibuja_tramo(ee_framebuffer *fb, const ee_draw *d, const ee_mat4 *mv,
		const ee_mat4 *proj, float near_z, const uint32_t *idx, uint32_t n_main,
		uint32_t n_all, int tint_extra, float separacion)
{
	ee_cola *c = g_cola;
	ee_aspecto as[2];
	ee_salida salida;
	ee_encargo *e;
	int n;

	if (c && c->fb == fb) {
		if (c->n == c->capacidad) {
			c->capacidad = c->capacidad ? c->capacidad * 2 : 256;
			c->encargo = (ee_encargo *)ee_realloc(c->encargo,
				(size_t)c->capacidad * sizeof *c->encargo);
		}
		e = &c->encargo[c->n++];
		memset(e, 0, sizeof *e);
		e->d = *d;
		e->mv = *mv;
		e->proj = *proj;
		e->luz = g_luz;
		e->near_z = near_z;
		e->separacion = separacion;
		e->idx = idx;
		e->n_main = n_main;
		e->n_all = n_all;
		e->tint_extra = tint_extra;
		n = cuenta_tramo(d, mv, near_z, idx, n_all);
		return n >= 0 ? n : proyecta_encargo(c, e, 0);
	}
	prepara_aspecto(d, &g_luz, as);
	salida.fb = fb;
	salida.encargo = NULL;
	salida.bolsa = NULL;
	return draw_range(&salida, d, &g_luz, as, mv, proj, near_z, idx, n_main, n_all, tint_extra,
		separacion);
}

ee_cola *ee_render_cola_abre(ee_cola *c, ee_framebuffer *fb)
{
	int k;

	if (!c)
		c = (ee_cola *)ee_calloc(1, sizeof *c);
	c->fb = fb;
	c->n = 0;
	for (k = 0; k < EE_HILOS_MAX; k++)
		ee_bolsa_vacia(&c->bolsa[k]);
	g_cola = c;
	return c;
}

static void proyecta_tarea(void *datos, int tarea, int hilo)
{
	ee_cola *c = (ee_cola *)datos;

	if (!c->encargo[tarea].proyectado)
		(void)proyecta_encargo(c, &c->encargo[tarea], hilo);
}

void ee_render_cola_cierra(ee_cola *c)
{
	if (g_cola == c)
		g_cola = NULL;
	ee_hilos_reparte(c->n, proyecta_tarea, c);
}

void ee_render_cola_banda(const ee_cola *c, int y0, int y1)
{
	int i;

	for (i = 0; i < c->n; i++) {
		const ee_encargo *e = &c->encargo[i];
		const ee_tri *t;

		if (e->y0 >= y1 || e->y1 <= y0)
			continue;
		for (t = e->primero; t; t = t->siguiente)
			if (t->y0 < y1 && t->y1 > y0)
				raster_tri(c->fb, t, y0, y1);
	}
}

static void banda_tarea(void *datos, int tarea, int hilo)
{
	(void)hilo;
	ee_render_cola_banda((const ee_cola *)datos, tarea * FILAS_BANDA, (tarea + 1) * FILAS_BANDA);
}

void ee_render_cola_pinta(ee_cola *c)
{
	ee_render_cola_cierra(c);
	ee_hilos_reparte(c->n ? bandas_de(c->fb) : 0, banda_tarea, c);
}

void ee_render_cola_libera(ee_cola *c)
{
	int k;

	if (!c)
		return;
	if (g_cola == c)
		g_cola = NULL;
	for (k = 0; k < EE_HILOS_MAX; k++)
		ee_bolsa_libera(&c->bolsa[k]);
	free(c->encargo);
	free(c);
}

int ee_render_draw(ee_framebuffer *fb, const ee_draw *d, const ee_camera *cam)
{
	ee_mat4 view, proj, mv;
	const ee_cem *mesh;
	const uint32_t *idx;
	uint32_t n_main = 0, n_all = 0;
	int lod, drawn = 0;
	float near_z, separacion = 0.0f;

	if (!fb || !fb->color || !d || !d->mesh || !cam)
		return 0;
	mesh = d->mesh;
	if (!mesh->has_mesh || !mesh->verts || !mesh->indices || mesh->n_lods == 0)
		return 0;
	lod = d->lod < 0 ? 0 : d->lod;
	if ((uint32_t)lod >= mesh->n_lods)
		lod = 0;

	ee_view_matrix(cam, &view);
	ee_proj_matrix(cam, (float)fb->width / (float)fb->height, &proj);
	ee_mat4_mul(&mv, &view, &d->model);
	near_z = -cam->near_plane;

	if (mesh->n_materials > 0) {
		/* un material, o todos si el indice no senala ninguno */
		int i, from = 0, to = mesh->n_materials;
		const float *mm = d->model.m;

		/* velas, escudos y banderas traen dos caras en el mismo sitio, cada una
		 * con su textura: gana la que mira a la camara */
		if (d->cull == EE_CULL_NONE && d->blend == EE_BLEND_OPAQUE)
			separacion = EE_SEPARACION_TRASERA * mesh->radius *
				sqrtf(mm[0] * mm[0] + mm[4] * mm[4] + mm[8] * mm[8]);

		if (d->material >= 0 && d->material < mesh->n_materials) {
			from = d->material;
			to = from + 1;
		}
		for (i = from; i < to; i++) {
			const ee_cem_material *mt = &mesh->materials[i];

			idx = ee_cem_lod_material(mesh, lod, i, &n_main, &n_all);
			if (!idx || n_all == 0)
				continue;
			drawn += dibuja_tramo(fb, d, &mv, &proj, near_z, idx, n_main, n_all,
				d->tint_extra && mt->player_color, separacion);
		}
		return drawn;
	}

	/* mallas del motor (terreno): un solo tramo, con los triangulos extra al final */
	idx = ee_cem_lod(mesh, lod, &n_main, &n_all);
	if (!idx || n_all == 0)
		return 0;
	return dibuja_tramo(fb, d, &mv, &proj, near_z, idx, n_main, n_all, d->tint_extra,
		separacion);
}

int ee_render_rect(const ee_draw *d, const ee_camera *cam, int width, int height, int rect[4])
{
	const ee_cem_vertex *verts;
	ee_mat4 view, proj, mv;
	float x0 = 1.0e30f, y0 = 1.0e30f, x1 = -1.0e30f, y1 = -1.0e30f;
	float w = (float)width, h = (float)height;
	uint32_t i;
	int lod, m, n_mat;

	if (!d || !d->mesh || !cam || !d->mesh->verts || !d->mesh->indices ||
		d->mesh->n_lods == 0 || width <= 0 || height <= 0)
		return 0;
	verts = ee_cem_frame_verts(d->mesh, d->frame);
	if (!verts)
		verts = d->mesh->verts;
	lod = d->lod < 0 || (uint32_t)d->lod >= d->mesh->n_lods ? 0 : d->lod;
	n_mat = d->mesh->n_materials;
	ee_view_matrix(cam, &view);
	ee_proj_matrix(cam, w / h, &proj);
	ee_mat4_mul(&mv, &view, &d->model);
	rect[0] = rect[1] = 0;
	rect[2] = width;
	rect[3] = height;
	for (m = 0; m < (n_mat > 0 ? n_mat : 1); m++) {
		uint32_t n_main = 0, n = 0;
		const uint32_t *idx = n_mat > 0 ? ee_cem_lod_material(d->mesh, lod, m, &n_main, &n) :
			ee_cem_lod(d->mesh, lod, &n_main, &n);

		for (i = 0; idx && i < n * 3; i++) {
			float v[3], iw, x, y;

			if (idx[i] >= d->mesh->n_verts)
				break;
			mat4_point(&mv, verts[idx[i]].f, v);
			if (v[2] > -cam->near_plane)
				return 1; /* se recorta: puede llegar a cualquier borde */
			iw = 1.0f / -v[2];
			x = (proj.m[0] * v[0] * iw * 0.5f + 0.5f) * w;
			y = (0.5f - proj.m[5] * v[1] * iw * 0.5f) * h;
			x0 = x < x0 ? x : x0;
			x1 = x > x1 ? x : x1;
			y0 = y < y0 ? y : y0;
			y1 = y > y1 ? y : y1;
		}
	}
	/* un pixel de margen: el relleno redondea hacia fuera */
	if (!(x0 < w + 1.0f && y0 < h + 1.0f && x1 > -1.0f && y1 > -1.0f))
		return 0;
	rect[0] = x0 > 1.0f ? (int)x0 - 1 : 0;
	rect[1] = y0 > 1.0f ? (int)y0 - 1 : 0;
	rect[2] = x1 + 2.0f < w ? (int)x1 + 2 : width;
	rect[3] = y1 + 2.0f < h ? (int)y1 + 2 : height;
	return rect[0] < rect[2] && rect[1] < rect[3];
}

int ee_render_mesh(ee_framebuffer *fb, const ee_cem *mesh, const ee_camera *cam,
		const ee_image *tex, int uv_a, int uv_b)
{
	ee_draw d;

	memset(&d, 0, sizeof d);
	d.mesh = mesh;
	d.lod = -1;
	ee_mat4_identity(&d.model);
	d.tex = tex;
	d.uv_a = uv_a;
	d.uv_b = uv_b;
	d.color[0] = d.color[1] = d.color[2] = 200;
	d.color[3] = 255;
	d.alpha_test = 1;
	d.blend = EE_BLEND_OPAQUE;
	d.material = -1;
	return ee_render_draw(fb, &d, cam);
}

int ee_mesh_bounds(const ee_cem *mesh, float min[3], float max[3])
{
	uint32_t i;
	int k;

	if (!mesh || !mesh->verts || mesh->n_verts == 0)
		return -1;
	for (k = 0; k < 3; k++) {
		min[k] = max[k] = mesh->verts[0].f[k];
	}
	for (i = 1; i < mesh->n_verts; i++) {
		for (k = 0; k < 3; k++) {
			float v = mesh->verts[i].f[k];
			if (v < min[k])
				min[k] = v;
			if (v > max[k])
				max[k] = v;
		}
	}
	return 0;
}

/* ------------------------------------------------------------------ sonda */

#define EE_PROBE_SIZE 64

/* Direcciones desde las que se mira la malla: las 17 combinaciones de
 * (-1,0,1) en x e y y (0,1) en z, sin la nula. El juego nunca pone la camara
 * bajo el suelo (z hacia arriba), asi que no se mira desde abajo: una caja
 * sin fondo no cuenta como malla de una sola cara. */
int ee_render_cull_loss(const ee_cem *mesh, int lod, float *max_frac, float *mean_frac)
{
	ee_framebuffer fa, ff;
	ee_draw d;
	float mn[3], mx[3], center[3], radius;
	float worst = 0.0f, sum = 0.0f;
	int ndir = 0, k, x, y, z;

	if (max_frac)
		*max_frac = 0.0f;
	if (mean_frac)
		*mean_frac = 0.0f;
	if (!mesh || !mesh->has_mesh || !mesh->verts || mesh->n_verts == 0)
		return -1;
	if (ee_mesh_bounds(mesh, mn, mx) != 0)
		return -1;
	for (k = 0; k < 3; k++)
		center[k] = (mn[k] + mx[k]) * 0.5f;
	radius = 0.5f * sqrtf((mx[0] - mn[0]) * (mx[0] - mn[0]) +
		(mx[1] - mn[1]) * (mx[1] - mn[1]) + (mx[2] - mn[2]) * (mx[2] - mn[2]));
	if (!(radius > 1.0e-6f))
		return -1; /* malla degenerada: no hay nada que ver */

	if (ee_fb_init(&fa, EE_PROBE_SIZE, EE_PROBE_SIZE) != 0)
		return -1;
	if (ee_fb_init(&ff, EE_PROBE_SIZE, EE_PROBE_SIZE) != 0) {
		ee_fb_free(&fa);
		return -1;
	}

	memset(&d, 0, sizeof d);
	d.mesh = mesh;
	d.lod = lod;
	ee_mat4_identity(&d.model);
	d.tex = NULL;
	d.uv_a = d.uv_b = -1;
	d.color[0] = d.color[1] = d.color[2] = 200;
	d.color[3] = 255;
	d.alpha_test = 0;
	d.blend = EE_BLEND_OPAQUE;
	d.material = -1;

	for (x = -1; x <= 1; x++) {
		for (y = -1; y <= 1; y++) {
			for (z = 0; z <= 1; z++) {
				ee_camera cam;
				float dir[3], len;
				long painted = 0, lost = 0;
				size_t i, n;

				if (x == 0 && y == 0 && z == 0)
					continue;
				dir[0] = (float)x;
				dir[1] = (float)y;
				dir[2] = (float)z;
				len = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
				for (k = 0; k < 3; k++) {
					dir[k] /= len;
					cam.eye[k] = center[k] + dir[k] * radius * 3.0f;
					cam.target[k] = center[k];
				}
				/* el vector "arriba" no puede ser paralelo a la direccion */
				if (dir[2] > 0.9f) {
					cam.up[0] = 0.0f;
					cam.up[1] = 1.0f;
					cam.up[2] = 0.0f;
				} else {
					cam.up[0] = 0.0f;
					cam.up[1] = 0.0f;
					cam.up[2] = 1.0f;
				}
				cam.fov_deg = 40.0f;
				cam.near_plane = radius * 0.05f;
				cam.far_plane = radius * 8.0f;

				/* todas las caras por un lado, solo las delanteras por otro */
				ee_fb_clear(&fa, 0, 0, 0);
				d.cull = EE_CULL_NONE;
				ee_render_draw(&fa, &d, &cam);
				ee_fb_clear(&ff, 0, 0, 0);
				d.cull = EE_CULL_BACK;
				ee_render_draw(&ff, &d, &cam);

				n = (size_t)fa.width * fa.height;
				for (i = 0; i < n; i++) {
					float da = fa.depth[i], df = ff.depth[i];

					if (da >= 1.0e29f)
						continue; /* aqui no hay nada dibujado */
					painted++;
					/* al descartar las caras traseras este pixel se queda sin
					 * nada: es cobertura perdida. Si en su lugar aparece otra
					 * cara delantera mas lejana no se cuenta: el descarte solo
					 * ha elegido la cara correcta entre dos coincidentes. */
					if (df >= 1.0e29f)
						lost++;
				}
				if (painted > 0) {
					float f = (float)lost / (float)painted;

					if (f > worst)
						worst = f;
					sum += f;
					ndir++;
				}
			}
		}
	}

	ee_fb_free(&fa);
	ee_fb_free(&ff);
	if (ndir == 0)
		return -1; /* no se vio nada desde ninguna direccion */
	if (max_frac)
		*max_frac = worst;
	if (mean_frac)
		*mean_frac = sum / (float)ndir;
	return 0;
}
