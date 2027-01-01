/* SPDX-License-Identifier: GPL-3.0-only */
/* Estela, espuma, balanceo y giros de los barcos (ee-play-navega.h). Las medidas son un
 * ajuste a ojo: en los datos del juego no las hay. */
#include "ee-play-navega.h"
#include "ee-play-nuclear.h"
#include "ee-play-efectos.h"
#include "ee-play-gpu.h"
#include "ee-play-hud.h"
#include "ee/ee.h"
#include "ee/gpu.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PUNTOS 48             /* de la estela, por barco */
#define ESTELA_SEGUNDOS 5.0f  /* lo que tarda en borrarse */
#define SOBRE_EL_AGUA 0.01f
#define FAMILIA_SUBMARINOS 7u
#define COLOR_ESPUMA 0xe6f2f5u
#define PIXELES_MINIMOS 9.0f  /* con menos eslora en pantalla no se dibuja la estela */

/* Celdas entre dos puntos de la estela. */
#define PASO(eslora) entre(0.16f * (eslora), 0.1f, 0.4f)

typedef struct {
	float x, y, dir_x, dir_y, t, fuerza;
	unsigned numero; /* fija la forma de la espuma en ese sitio del agua */
} punto_estela;

typedef struct {
	uint32_t type_id;
	int vivo, sumergible;
	float x, y, visto;          /* donde estaba en el ultimo paso y cuando fue */
	float eslora, manga;        /* celdas */
	float dir_x, dir_y, dir0_x, dir0_y; /* rumbo que se ve, ahora y un paso antes */
	float ladeo, ladeo0, marcha, marcha0;
	punto_estela punto[PUNTOS]; /* en anillo; `n` puestos desde el principio */
	unsigned n;
} nave;

static struct {
	nave **de; /* por entidad; se crean al ver un barco */
	const ee_sk_match *partida;
	float tiempo;
} na;

void navega_olvida(void)
{
	size_t i;

	na.partida = NULL;
	na.tiempo = 0.0f;
	for (i = 0; na.de && i < EE_SK_MAX_ENTITIES; i++) {
		free(na.de[i]);
		na.de[i] = NULL;
	}
}

void navega_libera(void)
{
	navega_olvida();
	free(na.de);
	na.de = NULL;
}

int navega_puntos(size_t indice)
{
	const nave *b = na.de && indice < EE_SK_MAX_ENTITIES ? na.de[indice] : NULL;

	return !b ? 0 : b->n < PUNTOS ? (int)b->n : PUNTOS;
}

/* Seno de `vueltas` vueltas, con parabolas: el de la biblioteca no da lo mismo en todas. */
static float onda(float vueltas)
{
	float f = vueltas - floorf(vueltas);

	return f < 0.5f ? 16.0f * f * (0.5f - f) : -16.0f * (f - 0.5f) * (1.0f - f);
}

static float entre(float v, float a, float b)
{
	return v < a ? a : v > b ? b : v;
}

/* ------------------------------------------------------------ seguimiento */

static void empieza_nave(play_game *g, nave *b, const ee_sk_match *m, const ee_sk_entity *e)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, e->type_id) : NULL;
	const play_model *pm = modelo_entidad(g, e);
	float escala = pm ? escala_modelo(g, e->type_id, 0) : 0.0f;

	memset(b, 0, sizeof *b);
	b->type_id = e->type_id;
	b->vivo = 1;
	b->sumergible = o && o->family == FAMILIA_SUBMARINOS;
	b->eslora = pm ? entre((pm->max[1] - pm->min[1]) * escala, 0.3f, 6.0f) : 1.0f;
	b->manga = pm ? entre((pm->max[0] - pm->min[0]) * escala, 0.12f, 0.5f * b->eslora) : 0.3f;
	b->x = e->x;
	b->y = e->y;
	b->dir_x = b->dir0_x = e->dir_x;
	b->dir_y = b->dir0_y = e->dir_y;
}

/* La proa va hacia el rumbo poco a poco, y mas despacio cuanto mas largo es el barco. */
static void vira(nave *b, const ee_sk_entity *e)
{
	float k = entre(0.26f - 0.05f * b->eslora, 0.08f, 0.22f), n;
	float hacia_x = e->dir_x, hacia_y = e->dir_y;
	float cruz = b->dir_x * e->dir_y - b->dir_y * e->dir_x;

	b->dir0_x = b->dir_x;
	b->dir0_y = b->dir_y;
	b->ladeo0 = b->ladeo;
	if (b->dir_x * e->dir_x + b->dir_y * e->dir_y < 0.0f) { /* mas de un cuarto: por ese lado */
		hacia_x = cruz >= 0.0f ? -b->dir_y : b->dir_y;
		hacia_y = cruz >= 0.0f ? b->dir_x : -b->dir_x;
		cruz = cruz >= 0.0f ? 1.0f : -1.0f;
	}
	b->dir_x += k * (hacia_x - b->dir_x);
	b->dir_y += k * (hacia_y - b->dir_y);
	n = sqrtf(b->dir_x * b->dir_x + b->dir_y * b->dir_y);
	if (n > 1.0e-3f) {
		b->dir_x /= n;
		b->dir_y /= n;
	}
	/* al virar se tumba hacia fuera */
	b->ladeo += 0.15f * (0.16f * cruz * b->marcha - b->ladeo);
}

static void sigue(play_game *g, const ee_sk_match *m, size_t i, float dt)
{
	const ee_sk_entity *e = &m->entities[i];
	nave *b = na.de[i];
	int esta = e->alive && !ee_sk_aboard(e) && ee_sk_is_vessel(m, e);
	float dx, dy, d, paso;

	if (!esta) {
		if (!b)
			return;
		b->vivo = 0;
		if (na.tiempo - b->visto > ESTELA_SEGUNDOS) {
			free(b);
			na.de[i] = NULL;
		}
		return;
	}
	if (!b)
		b = na.de[i] = (nave *)ee_malloc(sizeof *b);
	else if (b->vivo && b->type_id == e->type_id && fabsf(e->x - b->x) < 2.0f && fabsf(e->y - b->y) < 2.0f)
		goto sigue_igual;
	empieza_nave(g, b, m, e);
	b->visto = na.tiempo;
	return;
sigue_igual:
	dx = e->x - b->x;
	dy = e->y - b->y;
	d = sqrtf(dx * dx + dy * dy);
	b->marcha0 = b->marcha;
	if (dt > 0.0f)
		b->marcha += 0.2f * (entre(d / dt / 0.9f, 0.0f, 1.0f) - b->marcha);
	vira(b, e);
	b->x = e->x;
	b->y = e->y;
	b->visto = na.tiempo;
	if (b->marcha < 0.05f)
		return;
	paso = PASO(b->eslora);
	if (b->n) {
		const punto_estela *u = &b->punto[(b->n - 1) % PUNTOS];

		dx = e->x - u->x;
		dy = e->y - u->y;
		if (dx * dx + dy * dy < paso * paso)
			return;
	}
	{
		punto_estela *p = &b->punto[b->n % PUNTOS];

		p->x = e->x;
		p->y = e->y;
		p->dir_x = b->dir_x;
		p->dir_y = b->dir_y;
		p->t = na.tiempo;
		p->fuerza = b->marcha;
		p->numero = b->n++;
	}
}

void navega_avanza(play_game *g, const ee_sk_match *m)
{
	size_t i, n = m->n_entities < EE_SK_MAX_ENTITIES ? m->n_entities : EE_SK_MAX_ENTITIES;
	float dt;

	if (na.partida != m || m->time < na.tiempo) {
		navega_olvida();
		na.partida = m;
		na.tiempo = m->time;
	}
	if (!na.de)
		na.de = (nave **)ee_calloc(EE_SK_MAX_ENTITIES, sizeof *na.de);
	dt = m->time - na.tiempo;
	na.tiempo = m->time;
	for (i = 0; i < n; i++)
		if (na.de[i] || (m->entities[i].alive && !m->entities[i].building))
			sigue(g, m, i, dt);
}

int navega_como(const play_game *g, const ee_sk_match *m, const ee_sk_entity *e, size_t indice,
		navega_pose *p)
{
	const nave *b = na.de && na.partida == m && indice < EE_SK_MAX_ENTITIES ? na.de[indice] : NULL;
	float k, n, t, fase, mar, marcha;

	if (!b || !b->vivo || b->type_id != e->type_id)
		return 0;
	k = entre((float)g->resto_ms / (float)EE_PLAY_PASO_MS, 0.0f, 1.0f);
	p->dir_x = b->dir0_x + k * (b->dir_x - b->dir0_x);
	p->dir_y = b->dir0_y + k * (b->dir_y - b->dir0_y);
	n = sqrtf(p->dir_x * p->dir_x + p->dir_y * p->dir_y);
	if (!(n > 1.0e-3f))
		return 0;
	p->dir_x /= n;
	p->dir_y /= n;
	marcha = b->marcha0 + k * (b->marcha - b->marcha0);
	/* cuanto mas largo, menos lo mueve el mar y mas despacio; sumergido, casi nada */
	mar = 1.0f / (1.0f + b->eslora * b->eslora);
	if (b->sumergible)
		mar *= 0.3f;
	t = tiempo_vista(g) / (1.0f + 0.3f * b->eslora);
	fase = (float)(efecto_mezcla((unsigned)indice, 7u) & 255u) / 256.0f;
	p->alabeo = b->ladeo0 + k * (b->ladeo - b->ladeo0) +
		mar * (0.055f + 0.02f * marcha) * onda(0.37f * t + fase);
	p->cabeceo = mar * ((0.02f + 0.05f * marcha) * onda(0.51f * t + 1.7f * fase) + 0.03f * marcha);
	p->sube = mar * 0.018f * onda(0.29f * t + 2.3f * fase);
	return 1;
}

/* ----------------------------------------------------------------- dibujo */

/* Una fila de la malla de la estela, de babor a estribor. */
#define FILA 11
#define SIN_AGUA -1.0f /* en `alfa`: tierra o fuera del mapa */
typedef struct {
	float p[FILA][3], alfa[FILA];
} fila_estela;

/* Triangulo con un alfa por esquina; `x` e `y`, en dieciseisavos de pixel. Con enteros, para
 * que un borde compartido lo pinte solo uno de los dos vecinos. */
static void triangulo(ee_framebuffer *fb, const int *x, const int *y, const int *alfa, uint32_t color)
{
	int a = 0, b = 1, c = 2, x0, x1, y0, y1, i, j, k;
	int64_t area = alfa[0] + alfa[1] + alfa[2] <= 0 ? 0 : (int64_t)(x[1] - x[0]) * (y[2] - y[0]) - (int64_t)(y[1] - y[0]) * (x[2] - x[0]);
	int64_t fila[3], dx[3], dy[3];
	int v[3], borde[3];
	double por_area;

	if (!area)
		return;
	if (area < 0) {
		b = 2;
		c = 1;
		area = -area;
	}
	por_area = 1.0 / (double)area;
	v[0] = a;
	v[1] = b;
	v[2] = c;
	x0 = x1 = x[0];
	y0 = y1 = y[0];
	for (k = 1; k < 3; k++) {
		x0 = x[k] < x0 ? x[k] : x0;
		x1 = x[k] > x1 ? x[k] : x1;
		y0 = y[k] < y0 ? y[k] : y0;
		y1 = y[k] > y1 ? y[k] : y1;
	}
	if (x1 < 0 || y1 < 0)
		return;
	x0 = x0 < 0 ? 0 : x0 / 16;
	y0 = y0 < 0 ? 0 : y0 / 16;
	x1 = x1 / 16 < fb->width ? x1 / 16 : fb->width - 1;
	y1 = y1 / 16 < fb->height ? y1 / 16 : fb->height - 1;
	for (k = 0; k < 3; k++) { /* el peso de la esquina k es el lado de enfrente */
		int p = v[(k + 1) % 3], q = v[(k + 2) % 3];

		dx[k] = -(int64_t)(y[q] - y[p]) * 16;
		dy[k] = (int64_t)(x[q] - x[p]) * 16;
		fila[k] = (int64_t)(x[q] - x[p]) * (y0 * 16 + 8 - y[p]) -
			(int64_t)(y[q] - y[p]) * (x0 * 16 + 8 - x[p]);
		borde[k] = y[q] > y[p] || (y[q] == y[p] && x[q] < x[p]);
	}
	for (j = y0; j <= y1; j++) {
		int64_t w[3] = { fila[0], fila[1], fila[2] };
		int dentro = 0;
		unsigned char *pixel = fb->color + ((size_t)j * (size_t)fb->width + (size_t)x0) * 4;

		for (i = x0; i <= x1; i++, pixel += 4) {
			if ((w[0] > 0 || (!w[0] && borde[0])) && (w[1] > 0 || (!w[1] && borde[1])) &&
				(w[2] > 0 || (!w[2] && borde[2]))) {
				int m = (int)((double)(w[0] * alfa[v[0]] + w[1] * alfa[v[1]] + w[2] * alfa[v[2]]) *
					por_area);

				dentro = 1;
				for (k = 0; k < 3; k++)
					pixel[k] = (unsigned char)((pixel[k] * (255 - m) +
						(int)(color >> (16 - 8 * k) & 255u) * m + 127) / 255);
			} else if (dentro) {
				break; /* ya se ha salido por la derecha */
			}
			for (k = 0; k < 3; k++)
				w[k] += dx[k];
		}
		for (k = 0; k < 3; k++)
			fila[k] += dy[k];
	}
}

/* Pixeles que ocupa ahi una celda, o 0 si lo que hay a `radio` celdas no cae en pantalla. Al
 * reves que `encuadra`, vale con la camara dentro de ese radio. */
static float a_la_vista(const play_view *v, float x, float y, float radio)
{
	const float *m = v->view.m;
	float vx = m[0] * x + m[1] * y + m[3], vy = m[4] * x + m[5] * y + m[7];
	float w = -(m[8] * x + m[9] * y + m[11]), ancho, alto;

	if (w < -radio)
		return 0.0f;
	ancho = 0.5f * (float)v->w / v->focal_px;
	alto = 0.5f * (float)v->h / v->focal_px;
	/* distancia a los planos de los lados, sin normalizar: siempre de mas */
	if (fabsf(vx) > ancho * w + radio * (1.0f + ancho) || fabsf(vy) > alto * w + radio * (1.0f + alto))
		return 0.0f;
	return v->focal_px / (w > 0.5f ? w : 0.5f);
}

static int a_pixeles(const play_view *v, const float p[3], int *sx, int *sy)
{
	const float *m = v->view.m;
	float x = m[0] * p[0] + m[1] * p[1] + m[2] * p[2] + m[3];
	float y = m[4] * p[0] + m[5] * p[1] + m[6] * p[2] + m[7];
	float z = m[8] * p[0] + m[9] * p[1] + m[10] * p[2] + m[11], w = -z;

	if (w < 0.05f)
		return 0;
	x = (v->proj.m[0] * x / w * 0.5f + 0.5f) * (float)v->w * 16.0f;
	y = (0.5f - (v->proj.m[5] * y + v->proj.m[6] * z) / w * 0.5f) * (float)v->h * 16.0f;
	if (!(fabsf(x) < 400000.0f && fabsf(y) < 400000.0f))
		return 0;
	*sx = (int)floorf(x);
	*sy = (int)floorf(y);
	return 1;
}

void navega_cuadro(ee_framebuffer *fb, const play_view *v, const float p[4][3], uint32_t color,
		const float alfa[4])
{
	int x[4], y[4], m[4], j;

	if (gpu_en(fb)) {
		ee_gpu_mancha_degradada(p, color, alfa);
		return;
	}
	for (j = 0; j < 4; j++) {
		if (!a_pixeles(v, p[j], &x[j], &y[j]))
			return;
		m[j] = (int)(alfa[j] * 255.0f);
	}
	triangulo(fb, x, y, m, color);
	x[1] = x[2];
	y[1] = y[2];
	m[1] = m[2];
	x[2] = x[3];
	y[2] = y[3];
	m[2] = m[3];
	triangulo(fb, x, y, m, color);
}

static void une_filas(ee_framebuffer *fb, const play_view *v, const fila_estela *a, const fila_estela *b)
{
	int ax[FILA], ay[FILA], bx[FILA], by[FILA], k, bien = 1, gpu = gpu_en(fb);

	for (k = 0; k < FILA && !gpu && bien; k++)
		bien = a_pixeles(v, a->p[k], &ax[k], &ay[k]) && a_pixeles(v, b->p[k], &bx[k], &by[k]);
	if (!bien)
		return;
	for (k = 0; k + 1 < FILA; k++) {
		float alfa[4] = { a->alfa[k], a->alfa[k + 1], b->alfa[k + 1], b->alfa[k] };

		if (alfa[0] < 0.0f || alfa[1] < 0.0f || alfa[2] < 0.0f || alfa[3] < 0.0f ||
			alfa[0] + alfa[1] + alfa[2] + alfa[3] < 0.08f)
			continue;
		if (gpu) {
			float p[4][3];

			memcpy(p[0], a->p[k], sizeof p[0]);
			memcpy(p[1], a->p[k + 1], sizeof p[1]);
			memcpy(p[2], b->p[k + 1], sizeof p[2]);
			memcpy(p[3], b->p[k], sizeof p[3]);
			ee_gpu_mancha_degradada((const float (*)[3])p, COLOR_ESPUMA, alfa);
		} else {
			int x[4] = { ax[k], ax[k + 1], bx[k + 1], bx[k] };
			int y[4] = { ay[k], ay[k + 1], by[k + 1], by[k] }, m[4], j;
			int x2[3] = { x[0], x[2], x[3] }, y2[3] = { y[0], y[2], y[3] }, m2[3];

			for (j = 0; j < 4; j++)
				m[j] = (int)(alfa[j] * 255.0f);
			m2[0] = m[0];
			m2[1] = m[2];
			m2[2] = m[3];
			triangulo(fb, x, y, m, COLOR_ESPUMA);
			triangulo(fb, x2, y2, m2, COLOR_ESPUMA);
		}
	}
}

static int en_el_agua(const play_game *g, float x, float y)
{
	return x >= 0.0f && y >= 0.0f && x <= (float)g->terrain.width && y <= (float)g->terrain.height &&
		ee_scn_height_at(&g->terrain, x, y) < 0.0f;
}

static int despejado(const play_game *g, const float p[3])
{
	return en_el_agua(g, p[0], p[1]) &&
		ee_sk_seen(&g->skirmish, mi_equipo, p[0], p[1]) == EE_A_LA_VISTA;
}

/* La espuma se apaga en las ultimas celdas del mapa, donde el agua se corta a picos. */
static float al_borde(const play_game *g, float x, float y)
{
	float dx = x < (float)g->terrain.width - x ? x : (float)g->terrain.width - x;
	float dy = y < (float)g->terrain.height - y ? y : (float)g->terrain.height - y;

	return entre(0.5f * (dx < dy ? dx : dy) - 1.0f, 0.0f, 1.0f);
}

/* Pone la fila que cruza la estela en (x, y): dos brazos de espuma que se abren y, entre ellos,
 * el remolino de la helice. `tras` es lo que queda la proa por delante; `fuerza`, de 0 a 1. */
static void pon_fila(const play_game *g, const nave *b, fila_estela *f, float x, float y, float dir_x,
		float dir_y, float tras, float fuerza, float edad, unsigned numero)
{
	/* de babor a estribor: brazo (3), remolino (5) y brazo (3) */
	float casco = 0.5f * b->manga, abre = tras / (0.35f * b->eslora), brazo, grueso, centro, lado[FILA];
	float popa = entre((tras - 0.9f * b->eslora) / (0.25f * b->eslora), 0.0f, 1.0f);
	float queda = 1.0f - edad;
	float cerca = entre(1.6f - 0.6f * tras / b->eslora, 0.0f, 1.0f); /* recien batida, mas blanca */
	int k;

	brazo = casco * entre(abre, 0.0f, 1.0f) * 1.05f;
	fuerza *= al_borde(g, x, y);
	if (tras > 0.35f * b->eslora)
		brazo += 0.17f * (tras - 0.35f * b->eslora);
	grueso = 0.05f * b->eslora + 0.035f * tras;
	centro = casco * (0.75f + 0.6f * edad);
	if (centro > brazo - 0.3f * grueso)
		centro = brazo - 0.3f * grueso;
	if (centro < 0.0f)
		centro = 0.0f;
	lado[5] = 0.0f;
	lado[6] = 0.5f * centro;
	lado[7] = centro;
	lado[8] = brazo - 0.3f * grueso > centro ? brazo - 0.3f * grueso : centro;
	lado[9] = brazo > lado[8] ? brazo : lado[8];
	lado[10] = brazo + 0.7f * grueso;
	for (k = 0; k < 5; k++)
		lado[k] = -lado[10 - k];
	for (k = 0; k < FILA; k++) {
		unsigned azar = efecto_mezcla(numero, (unsigned)k + 31u);
		float roto = 0.45f + 0.55f * (float)(azar & 255u) / 255.0f, a = 0.0f;

		f->p[k][0] = x + dir_y * lado[k];
		f->p[k][1] = y - dir_x * lado[k];
		f->p[k][2] = SOBRE_EL_AGUA;
		if (k == 1 || k == 9)
			a = (0.55f + 0.35f * cerca) * queda * queda;
		else if (k >= 4 && k <= 6)
			a = (k == 5 ? 0.45f + 0.4f * cerca : 0.35f + 0.3f * cerca) * popa * queda * queda;
		else if (k == 2 || k == 8 || k == 3 || k == 7)
			a = 0.08f * popa * queda;
		a *= roto * fuerza * (b->sumergible ? 0.35f : 1.0f);
		f->alfa[k] = a;
	}
	/* con los dos lados y el centro en agua a la vista, lo de en medio tambien lo esta */
	for (k = 0; k < FILA && despejado(g, f->p[k]); k += FILA / 2)
		;
	for (k = k < FILA ? 0 : FILA; k < FILA; k++)
		if (!en_el_agua(g, f->p[k][0], f->p[k][1]))
			f->alfa[k] = SIN_AGUA;
		else if (!despejado(g, f->p[k]))
			f->alfa[k] = 0.0f;
}

static void pinta_estela(play_game *g, ee_framebuffer *fb, const play_view *v, const nave *b,
		const ee_sk_entity *e, size_t indice, float pixeles)
{
	float t = tiempo_vista(g), dir_x = b->dir_x, dir_y = b->dir_y, x = b->x, y = b->y;
	float tras = 0.5f * b->eslora, ax, ay;
	unsigned k, hay = b->n < PUNTOS ? b->n : PUNTOS;
	fila_estela fila[2];
	int cual = 0, puesta = 0;
	unsigned salto = 1; /* de lejos, uno de cada tantos puntos; siempre los mismos */

	while (salto < 8 && (float)salto * PASO(b->eslora) * pixeles < 7.0f)
		salto *= 2;

	if (e) {
		navega_pose p;
		float marcha = b->marcha0 + entre((float)g->resto_ms / (float)EE_PLAY_PASO_MS, 0.0f, 1.0f) *
			(b->marcha - b->marcha0);

		if (navega_como(g, &g->skirmish, e, indice, &p)) {
			dir_x = p.dir_x;
			dir_y = p.dir_y;
		}
		x = e->x;
		y = e->y;
		/* a lo largo del casco, desde la proa */
		for (k = 0; k < 6 && marcha > 0.03f; k += salto > 1 && k < 4 ? 2 : 1) {
			float s = (0.02f + 0.16f * (float)k) * b->eslora, d = 0.5f * b->eslora - s;

			pon_fila(g, b, &fila[cual], x + d * dir_x, y + d * dir_y, dir_x, dir_y, s, marcha,
				0.0f, b->n + k * 5u);
			if (puesta)
				une_filas(fb, v, &fila[!cual], &fila[cual]);
			puesta = 1;
			cual = !cual;
		}
	}
	ax = x;
	ay = y;
	for (k = 0; k < hay; k++) {
		const punto_estela *p = &b->punto[(b->n - 1 - k) % PUNTOS];
		float edad = (t - p->t) / ESTELA_SEGUNDOS, dx = ax - p->x, dy = ay - p->y, fin;

		if (edad >= 1.0f)
			break;
		if (p->numero % salto)
			continue;
		/* los que aun tapa el casco ya estan puestos */
		if (e && (x - p->x) * dir_x + (y - p->y) * dir_y < 0.42f * b->eslora && tras < b->eslora)
			continue;
		tras += sqrtf(dx * dx + dy * dy);
		ax = p->x;
		ay = p->y;
		fin = entre((float)(hay - 1 - k) / 6.0f, 0.0f, 1.0f);
		if (!(a_la_vista(v, p->x, p->y, b->eslora + 0.3f * tras) > 0.0f)) {
			puesta = 0;
			continue;
		}
		pon_fila(g, b, &fila[cual], p->x, p->y, p->dir_x, p->dir_y, tras, p->fuerza * fin,
			entre(edad, 0.0f, 1.0f), p->numero);
		if (puesta)
			une_filas(fb, v, &fila[!cual], &fila[cual]);
		puesta = 1;
		cual = !cual;
	}
}

void navega_pinta(play_game *g, ee_framebuffer *fb, const play_view *v)
{
	const ee_sk_match *m = &g->skirmish;
	size_t i, n = m->n_entities < EE_SK_MAX_ENTITIES ? m->n_entities : EE_SK_MAX_ENTITIES;

	if (!na.de || na.partida != m || !g->use_models)
		return;
	for (i = 0; i < n; i++) {
		const nave *b = na.de[i];
		const ee_sk_entity *e = &m->entities[i];
		float pixeles;

		/* vivo pero sin verse: su estela lo delataria */
		if (!b || !b->n || (b->vivo && !e->alive) || (!b->vivo && b->sumergible))
			continue;
		/* 20 celdas: lo mas que mide una estela */
		pixeles = a_la_vista(v, b->x, b->y, 20.0f);
		if (pixeles * b->eslora < PIXELES_MINIMOS)
			continue;
		pinta_estela(g, fb, v, b, b->vivo ? e : NULL, i, pixeles);
	}
}
