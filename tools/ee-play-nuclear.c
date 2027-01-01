/* SPDX-License-Identifier: GPL-3.0-only */
/* El estallido nuclear. Los datos del juego solo piden un destello de seis segundos
 * (textures/sfx_nukeblast), aunque traen las piezas de un hongo. Este se hace con bocanadas de
 * su humo y de su fuego; las formas, los colores y los tiempos son propios. */
#include "ee-play-nuclear.h"
#include "ee-play-efectos.h"
#include "ee-play-gpu.h"
#include "ee/hilos.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define ESTALLIDOS 12
#define DURA_S 17.0f        /* el hongo */
#define SE_VA_S 10.0f       /* desde cuando se deshace */
#define QUEMADO_S 75.0f     /* lo que queda el suelo negro */
#define RADIO_NORMAL 2.475f /* el de la bomba, 3,5 celdas del juego: a el van las medidas */
#define GR_HUMO 482         /* textures/sfx_smokepuff */
#define GR_FUEGO 857        /* textures/sfx_fiery explosion */
#define LADO_BRILLO 64
#define SEGMENTOS 32
#define FILAS_BANDA 16

enum { COPA = 46, CORONA = 9, TRONCO = 20, FALDA = 44, ONDA = 52, BOLA = 12, BRASAS = 14,
	BOCANADAS = COPA + CORONA + TRONCO + FALDA + ONDA + BOLA + BRASAS + 1 }; /* y el brillo */

typedef struct {
	float t0, x, y, z, k; /* k: tamano, 1 el de la bomba */
	int vale, agua;
	unsigned semilla;
} estallido;

typedef struct {
	float pos[3], lado, alfa, lejos;
	const ee_image *img;
	int suma, cual;
	unsigned char tinte[3];
	unsigned semilla;
} bocanada;

static struct {
	estallido lista[ESTALLIDOS];
	unsigned siguiente;
	int estado; /* 0 sin hacer las imagenes, 1 listas, 2 no se puede */
	ee_image humo, fuego, brillo;
} nu;

int nuclear_es_misil(const ee_sk_estallido *s)
{
	return fabsf(s->radio - EE_SK_FURIA_RADIO) > 0.01f;
}

void nuclear_olvida(void)
{
	memset(nu.lista, 0, sizeof nu.lista);
	nu.siguiente = 0;
}

void nuclear_libera(void)
{
	nuclear_olvida();
	ee_image_free(&nu.humo);
	ee_image_free(&nu.fuego);
	ee_image_free(&nu.brillo);
	nu.estado = 0;
}

/* Cuanto queda a esa distancia del centro de una imagen: 1 dentro, 0 en el borde. */
static float redondea(int x, int y, int w, int h)
{
	float dx = ((float)x + 0.5f) / (float)w * 2.0f - 1.0f;
	float dy = ((float)y + 0.5f) / (float)h * 2.0f - 1.0f, r = 1.0f - sqrtf(dx * dx + dy * dy);

	r = r < 0.0f ? 0.0f : r > 0.45f ? 1.0f : r / 0.45f;
	return r * r * (3.0f - 2.0f * r);
}

/* Copia redonda de una imagen del juego, que son casi cuadradas; `sombra` oscurece lo de abajo. */
static int copia_redonda(const ee_image *de, ee_image *a, float sombra)
{
	int x, y, k;

	if (!de || !de->px || ee_image_alloc(a, de->width, de->height) != 0)
		return -1;
	for (y = 0; y < a->height; y++)
		for (x = 0; x < a->width; x++) {
			size_t i = ((size_t)y * (size_t)a->width + (size_t)x) * 4;
			float luz = 1.0f - sombra * (float)y / (float)a->height;

			for (k = 0; k < 3; k++)
				a->px[i + (size_t)k] = (unsigned char)((float)de->px[i + (size_t)k] * luz);
			a->px[i + 3] = (unsigned char)((float)de->px[i + 3] * redondea(x, y, a->width, a->height));
		}
	(void)ee_image_build_mips(a);
	return 0;
}

static int hace_imagenes(play_game *g)
{
	int x, y;

	if (nu.estado)
		return nu.estado == 1;
	nu.estado = 2;
	if (copia_redonda(efecto_textura(g, GR_HUMO), &nu.humo, 0.5f) != 0 ||
		copia_redonda(efecto_textura(g, GR_FUEGO), &nu.fuego, 0.0f) != 0 ||
		ee_image_alloc(&nu.brillo, LADO_BRILLO, LADO_BRILLO) != 0)
		return 0;
	for (y = 0; y < LADO_BRILLO; y++)
		for (x = 0; x < LADO_BRILLO; x++) {
			unsigned char *p = nu.brillo.px + (y * LADO_BRILLO + x) * 4;
			float dx = ((float)x + 0.5f) * 2.0f / LADO_BRILLO - 1.0f;
			float dy = ((float)y + 0.5f) * 2.0f / LADO_BRILLO - 1.0f;
			float r = 1.0f - sqrtf(dx * dx + dy * dy);

			r = r > 0.0f ? r * r : 0.0f;
			p[0] = (unsigned char)(255.0f * r);
			p[1] = (unsigned char)(225.0f * r);
			p[2] = (unsigned char)(170.0f * r);
			p[3] = 255; /* se suma */
		}
	(void)ee_image_build_mips(&nu.brillo);
	nu.estado = 1;
	return 1;
}

static float suelo(const play_game *g, float x, float y)
{
	float z = altura_xy(&g->terrain, fmaxf(0.0f, fminf(x, (float)g->terrain.width)),
		fmaxf(0.0f, fminf(y, (float)g->terrain.height)));

	return z > 0.0f ? z : 0.0f; /* sobre el agua */
}

void nuclear_estalla(play_game *g, float t0, float x, float y, float radio, unsigned semilla)
{
	estallido *e;
	int i;

	if (!hace_imagenes(g))
		return;
	for (i = 0; i < ESTALLIDOS; i++) {
		float dx, dy;

		e = &nu.lista[i];
		dx = e->x - x;
		dy = e->y - y;
		if (e->vale && fabsf(t0 - e->t0) < 1.5f && dx * dx + dy * dy < radio * radio)
			return;
	}
	e = &nu.lista[nu.siguiente++ % ESTALLIDOS];
	e->t0 = t0;
	e->x = x;
	e->y = y;
	e->z = suelo(g, x, y);
	e->agua = x >= 0.0f && y >= 0.0f && x <= (float)g->terrain.width && y <= (float)g->terrain.height &&
		ee_scn_height_at(&g->terrain, x, y) < 0.0f;
	e->k = radio / RADIO_NORMAL;
	e->k = e->k < 0.5f ? 0.5f : e->k > 1.6f ? 1.6f : e->k;
	e->semilla = semilla;
	e->vale = 1;
}

/* Segundos desde que estallo, o -1 si no hay que dibujarlo. */
static float edad_de(const play_game *g, const estallido *e, float dura)
{
	float hace = tiempo_vista(g) - e->t0;

	if (!e->vale || hace < 0.0f || hace >= dura ||
		ee_sk_seen(&g->skirmish, mi_equipo, e->x, e->y) != EE_A_LA_VISTA)
		return -1.0f;
	return hace;
}

int nuclear_cuantos(const play_game *g)
{
	int i, n = 0;

	for (i = 0; i < ESTALLIDOS; i++)
		n += nu.lista[i].vale && tiempo_vista(g) - nu.lista[i].t0 < QUEMADO_S;
	return n;
}

/* Direccion unitaria tras esas vueltas, sin trigonometria. */
static void direccion(float vueltas, float *x, float *y)
{
	float a = (vueltas - floorf(vueltas)) * 16.0f, u = a - floorf(a), n;
	int k = (int)a & 15;

	*x = hud_anillo[k][0] * (1.0f - u) + hud_anillo[(k + 1) & 15][0] * u;
	*y = hud_anillo[k][1] * (1.0f - u) + hud_anillo[(k + 1) & 15][1] * u;
	n = sqrtf(*x * *x + *y * *y);
	*x /= n;
	*y /= n;
}

/* ----------------------------------------------------------------- el suelo */

/* Corona circular sobre el relieve, con un alfa en cada borde. */
static void corona(const play_game *g, ee_framebuffer *fb, const play_view *v, const estallido *e,
		float r0, float r1, float a0, float a1, uint32_t color)
{
	float alfa[4] = { a0, a1, a1, a0 };
	int i, j;

	for (i = 0; i < SEGMENTOS; i++) {
		float p[4][3];

		for (j = 0; j < 4; j++) {
			float dx, dy, r = j == 1 || j == 2 ? r1 : r0;

			direccion((float)(i + (j >= 2)) / SEGMENTOS, &dx, &dy);
			p[j][0] = e->x + r * dx;
			p[j][1] = e->y + r * dy;
			if (p[j][0] < 0.0f || p[j][1] < 0.0f || p[j][0] > (float)g->terrain.width ||
				p[j][1] > (float)g->terrain.height)
				break;
			p[j][2] = suelo(g, p[j][0], p[j][1]) + 0.03f;
		}
		if (j == 4)
			navega_cuadro(fb, v, (const float (*)[3])p, color, alfa);
	}
}

void nuclear_pinta_suelo(play_game *g, ee_framebuffer *fb, const play_view *v)
{
	int i, j;

	for (i = 0; i < ESTALLIDOS; i++) {
		const estallido *e = &nu.lista[i];
		float hace = edad_de(g, e, QUEMADO_S), a, r;

		if (hace < 0.0f)
			continue;
		if (!e->agua) {
			a = hace < QUEMADO_S * 0.6f ? 1.0f : (QUEMADO_S - hace) / (QUEMADO_S * 0.4f);
			a *= hace < 0.6f ? hace / 0.6f : 1.0f;
			corona(g, fb, v, e, 0.0f, 1.3f * e->k, 0.80f * a, 0.74f * a, 0x15110eu);
			corona(g, fb, v, e, 1.3f * e->k, 2.5f * e->k, 0.74f * a, 0.45f * a, 0x15110eu);
			corona(g, fb, v, e, 2.5f * e->k, 3.6f * e->k, 0.45f * a, 0.0f, 0x15110eu);
		}
		/* el resplandor, que baja con la bola de fuego */
		if (hace < 5.0f) {
			a = 1.0f - hace / 5.0f;
			a = 0.75f * a * a;
			for (j = 0; j < 3; j++)
				corona(g, fb, v, e, 2.6f * e->k * (float)j, 2.6f * e->k * (float)(j + 1),
					a * (float)(3 - j) / 3.0f, a * (float)(2 - j) / 3.0f, 0xff9a40u);
		}
		/* el frente de la onda */
		if (hace < 1.8f) {
			r = e->k * 13.0f * hace / (hace + 0.9f);
			a = 0.8f * (1.0f - hace / 1.8f);
			corona(g, fb, v, e, 0.72f * r, r, 0.0f, a, 0xfff2d8u);
			corona(g, fb, v, e, r, 1.06f * r, a, 0.0f, 0xfff2d8u);
		}
	}
}

/* ----------------------------------------------------------------- el hongo */

static void tine(bocanada *b, const float frio[3], float calor, float luz)
{
	static const float ascua[3] = { 255.0f, 122.0f, 38.0f }, blanco[3] = { 255.0f, 232.0f, 178.0f };
	int j;

	calor = calor < 0.0f ? 0.0f : calor > 1.0f ? 1.0f : calor;
	for (j = 0; j < 3; j++) {
		float c = calor < 0.5f ? frio[j] * luz + (ascua[j] - frio[j] * luz) * calor * 2.0f :
			ascua[j] + (blanco[j] - ascua[j]) * (calor * 2.0f - 1.0f);

		b->tinte[j] = (unsigned char)(c < 0.0f ? 0.0f : c > 255.0f ? 255.0f : c);
	}
}

static bocanada *pon(bocanada *lista, int *n, const estallido *e, const ee_image *img, float dx,
		float dy, float z, float lado, float alfa, unsigned semilla)
{
	bocanada *b = &lista[*n];

	b->pos[0] = e->x + e->k * dx;
	b->pos[1] = e->y + e->k * dy;
	b->pos[2] = e->z + e->k * z;
	b->lado = e->k * lado;
	b->alfa = alfa;
	b->img = img;
	b->suma = 0;
	b->semilla = semilla & 1u; /* sin volverla del reves: la sombra va abajo */
	b->cual = *n;
	b->tinte[0] = b->tinte[1] = b->tinte[2] = 255;
	if (alfa > 0.004f)
		++*n;
	return b;
}

/* Las bocanadas de un estallido a esa edad, en su orden y sin ordenar por distancia. */
static int hongo(const play_game *g, const estallido *e, float hace, bocanada *b)
{
	static const float polvo[3] = { 178.0f, 156.0f, 128.0f }, vapor[3] = { 214.0f, 224.0f, 232.0f };
	static const float hollin[3] = { 148.0f, 132.0f, 122.0f };
	const float *base = e->agua ? vapor : polvo, *nube = e->agua ? vapor : hollin;
	float s = hace / (hace + 2.0f), alto = 0.8f + 7.6f * s, aro = 0.35f + 1.75f * s;
	float tubo = 0.7f + 0.75f * s, va = hace < SE_VA_S ? 1.0f : (DURA_S - hace) / (DURA_S - SE_VA_S);
	float calor = 1.15f / (1.0f + 0.16f * hace * hace), nace = hace < 0.25f ? hace / 0.25f : 1.0f;
	int i, n = 0;

	alto += 0.05f * hace;
	for (i = 0; i < ONDA && hace < 3.2f; i++) { /* polvo que levanta la onda */
		unsigned q = efecto_mezcla(e->semilla, 100u + (unsigned)i);
		float r = 12.0f * hace / (hace + 0.9f) * (0.80f + 0.20f * efecto_azar(q, 1)), dx, dy, u;

		u = hace / 3.2f;
		direccion(((float)i + efecto_azar(q, 2)) / ONDA, &dx, &dy);
		tine(pon(b, &n, e, &nu.humo, r * dx, r * dy, suelo(g, e->x + e->k * r * dx,
			e->y + e->k * r * dy) / e->k - e->z / e->k + 0.2f + 0.4f * u, 1.3f + 2.4f * u,
			0.6f * nace * (1.0f - u), q), base, 0.9f - 2.5f * u, 1.0f);
	}
	for (i = 0; i < FALDA; i++) { /* la nube baja, alrededor del pie */
		unsigned q = efecto_mezcla(e->semilla, 200u + (unsigned)i);
		float u = hace / (hace + 1.6f), r = 0.3f + (0.4f + 2.9f * efecto_azar(q, 1)) * u, dx, dy;

		direccion(((float)i + efecto_azar(q, 2)) / FALDA * 2.0f, &dx, &dy);
		tine(pon(b, &n, e, &nu.humo, r * dx, r * dy, 0.3f + (0.8f - 0.2f * r) * u * efecto_azar(q, 3),
			1.0f + (0.9f + 0.8f * efecto_azar(q, 4)) * u, 0.8f * nace * va, q), base, 0.75f * calor - 0.15f, 0.95f);
	}
	for (i = 0; i < TRONCO; i++) { /* sube sin parar del pie a la copa */
		unsigned q = efecto_mezcla(e->semilla, 300u + (unsigned)i);
		float f = ((float)i + 0.5f) / TRONCO + 0.10f * hace, ancho, dx, dy;

		f -= floorf(f);
		ancho = 0.30f + 0.75f * (1.0f - f) * (1.0f - f) * s + 0.35f * f * f * s;
		direccion(efecto_azar(q, 1) + 0.05f * hace, &dx, &dy);
		tine(pon(b, &n, e, &nu.humo, 0.5f * ancho * dx, 0.5f * ancho * dy, 0.4f + (alto - 0.4f) * f,
			1.15f + 1.3f * ancho, 0.95f * nace * va, q), nube,
			calor * (0.55f + 0.5f * f) - 0.1f, 0.85f);
	}
	for (i = 0; i < COPA; i++) { /* un rosco que rueda: sube por dentro y baja por fuera */
		unsigned q = efecto_mezcla(e->semilla, 400u + (unsigned)i);
		float gira = efecto_azar(q, 1) + 0.55f * s + 0.012f * hace, dx, dy, fuera, sube, r;

		direccion(((float)i + 0.7f * efecto_azar(q, 2)) / COPA * 3.0f, &dx, &dy);
		direccion(-gira, &fuera, &sube);
		r = aro + 0.72f * tubo * fuera;
		/* por debajo sigue ardiendo cuando lo de arriba ya es humo */
		tine(pon(b, &n, e, &nu.humo, r * dx, r * dy, alto + 0.55f * tubo * sube,
			tubo * (1.25f + 0.5f * efecto_azar(q, 3)), 0.96f * nace * va, q), nube,
			calor * (0.72f - 0.22f * sube + 0.16f * efecto_azar(q, 4)) - 0.1f, 0.90f + 0.22f * sube);
	}
	for (i = 0; i < CORONA; i++) { /* tapa el hueco por arriba */
		unsigned q = efecto_mezcla(e->semilla, 500u + (unsigned)i);
		float r = aro * 0.75f * efecto_azar(q, 1), dx, dy;

		direccion((float)i / CORONA, &dx, &dy);
		tine(pon(b, &n, e, &nu.humo, r * dx, r * dy, alto + 0.60f * tubo, tubo * 1.6f,
			0.96f * nace * va, q), nube, 0.6f * calor - 0.1f, 1.14f);
	}
	for (i = 0; i < BRASAS && hace < 7.0f; i++) { /* fuego entre el humo */
		unsigned q = efecto_mezcla(e->semilla, 600u + (unsigned)i);
		float dx, dy, u = 1.0f - hace / 7.0f, r = aro * (0.5f + 0.9f * efecto_azar(q, 1));

		direccion((float)i / BRASAS + 0.03f * hace, &dx, &dy);
		(void)pon(b, &n, e, &nu.fuego, r * dx, r * dy, alto - (0.2f + 0.5f * efecto_azar(q, 3)) * tubo,
			tubo * 1.3f, 0.85f * nace * u * u, q);
	}
	for (i = 0; i < BOLA && hace < 2.6f; i++) { /* la bola de fuego */
		unsigned q = efecto_mezcla(e->semilla, 700u + (unsigned)i);
		float dx, dy, u = hace / 2.6f, r = (0.2f + 1.5f * s) * efecto_azar(q, 1);

		direccion((float)i / BOLA, &dx, &dy);
		(void)pon(b, &n, e, &nu.fuego, r * dx, r * dy, alto + (efecto_azar(q, 3) - 0.5f) * tubo,
			1.6f + 3.4f * s, 1.0f - u * u, q);
	}
	return n;
}

static int de_lejos_a_cerca(const void *a, const void *b)
{
	const bocanada *p = (const bocanada *)a, *q = (const bocanada *)b;

	if (p->lejos != q->lejos)
		return p->lejos > q->lejos ? -1 : 1;
	return p->cual - q->cual;
}

typedef struct {
	ee_framebuffer *fb;
	const play_view *v;
	const bocanada *b;
	int n;
} encargo;

static void pinta_banda(void *datos, int banda, int hilo)
{
	const encargo *q = (const encargo *)datos;
	int k;

	(void)hilo;
	for (k = 0; k < q->n; k++) {
		const bocanada *b = &q->b[k];

		efecto_pinta_imagen(q->fb, q->v, b->img, b->suma, b->suma ? NULL : b->tinte, b->pos, b->lado,
			(int)(256.0f * b->alfa), b->semilla, banda * FILAS_BANDA, (banda + 1) * FILAS_BANDA - 1);
	}
}

void nuclear_pinta(play_game *g, ee_framebuffer *fb, const play_view *v)
{
	bocanada b[BOCANADAS];
	encargo q = { fb, v, b, 0 };
	const float *m = v->view.m;
	int i, k, n;

	for (i = 0; i < ESTALLIDOS; i++) {
		const estallido *e = &nu.lista[i];
		float hace = edad_de(g, e, DURA_S), a;

		if (hace < 0.0f)
			continue;
		n = hongo(g, e, hace, b);
		for (k = 0; k < n; k++)
			b[k].lejos = -(m[8] * b[k].pos[0] + m[9] * b[k].pos[1] + m[10] * b[k].pos[2] + m[11]);
		qsort(b, (size_t)n, sizeof *b, de_lejos_a_cerca);
		if (hace < 4.0f) { /* la luz que lo envuelve, encima de todo */
			a = 1.0f - hace / 4.0f;
			pon(b, &n, e, &nu.brillo, 0.0f, 0.0f, 0.8f + 7.6f * hace / (hace + 2.0f), 9.0f + 5.0f * a,
				a * a, 0)->suma = 1;
		}
		q.n = n;
		if (gpu_en(fb)) /* se apuntan todas, en orden */
			pinta_banda(&q, 0, 0);
		else
			ee_hilos_reparte((fb->height + FILAS_BANDA - 1) / FILAS_BANDA, pinta_banda, &q);
	}
}

/* ----------------------------------------------------------- pantalla y camara */

/* De 1, encima, a 0, lejos de lo que mira la camara. */
static float cerca_de_la_camara(const play_game *g, const estallido *e)
{
	float dx = e->x - g->center_x, dy = e->y - g->center_y, lejos = 1.6f * g->distance + 6.0f;
	float u = 1.0f - sqrtf(dx * dx + dy * dy) / lejos;

	u = u > 0.0f ? (u > 0.5f ? 1.0f : 2.0f * u) : 0.0f;
	return e->k < 1.0f ? u * e->k : u;
}

void nuclear_pinta_destello(const play_game *g, ee_framebuffer *fb)
{
	float mayor = 0.0f;
	int i;

	for (i = 0; i < ESTALLIDOS; i++) {
		float hace = edad_de(g, &nu.lista[i], 1.3f), a;

		if (hace < 0.0f)
			continue;
		a = hace < 0.1f ? 1.0f : 1.0f - (hace - 0.1f) / 1.2f;
		mayor = fmaxf(mayor, 0.9f * a * a * a * cerca_de_la_camara(g, &nu.lista[i]));
	}
	if (mayor > 0.004f)
		hud_rect(fb, 0, 0, fb->width, fb->height, 0xfff6e0u, (int)(255.0f * mayor));
}

void nuclear_tiembla(const play_game *g, float *dx, float *dy)
{
	float t = tiempo_vista(g) * 22.0f, u = t - floorf(t), mayor = 0.0f;
	unsigned paso = (unsigned)(int)t;
	int i;

	*dx = *dy = 0.0f;
	for (i = 0; i < ESTALLIDOS; i++) {
		float hace = edad_de(g, &nu.lista[i], 2.4f), a;

		if (hace < 0.0f)
			continue;
		a = 1.0f - hace / 2.4f;
		mayor = fmaxf(mayor, a * a * cerca_de_la_camara(g, &nu.lista[i]));
	}
	if (!(mayor > 0.0f))
		return;
	mayor *= 0.014f * g->distance;
	*dx = mayor * (2.0f * (efecto_azar(paso, 1) * (1.0f - u) + efecto_azar(paso + 1u, 1) * u) - 1.0f);
	*dy = mayor * (2.0f * (efecto_azar(paso, 2) * (1.0f - u) + efecto_azar(paso + 1u, 2) * u) - 1.0f);
}
