/* SPDX-License-Identifier: GPL-3.0-only */
/* Las murallas de los jugadores automaticos y el cuidado de sus edificios. Lo llama
 * skirmish-ia.c una vez por segundo.
 *
 * El cinturon es un rectangulo alrededor de la capital. Cada lado elige a que distancia va: en
 * la linea en la que haya que levantar menos y queden menos huecos, y el que ya tiene muralla
 * se queda donde esta. Asi no hace falta recordar nada: lo que hay en el mapa es el plan.
 *
 * Para no encerrarse, primero van las puertas, una por lado, y mientras no esten todas no se
 * levanta nada mas. Todos los numeros son propios (docs/RIVALES.md). */
#include "ia-interno.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* De donde a donde puede ir cada lado, en celdas del marco del juego desde la capital. */
#define CERCA 12
#define LEJOS 20
/* Celdas libres entre un edificio suyo y la muralla: por ahi pasa la gente. */
#define PASILLO 2
/* La vista de alrededor de la capital, en la que se mira todo de una vez. */
#define MARGEN 4
#define LADO (2 * (LEJOS + MARGEN) + 1)
/* Lo que cuesta una celda en la que no cabe muralla y se pasa, frente a una por levantar. */
#define PESA_HUECO 4
/* Con cuantas celdas de muralla en una linea se da por elegida. */
#define YA_ELEGIDO 3
/* Celdas despejadas delante y detras de una puerta. */
#define UMBRAL 2
/* Puertas como mucho, y a partir de que rodeo se abre otra. */
#define PUERTAS 8
#define RODEO 9
/* Obreros a la vez en las murallas. */
#define ALBANILES 3
/* No se trabaja con enemigos a esta distancia. */
#define A_SALVO 10.0f
/* Se repara lo que baja de esta parte de su vida, y se deja como nuevo. */
#define DANADO 0.7f

enum {
	C_TIERRA = 0, /* cabe */
	C_CERRADA,    /* no se pasa: agua, un edificio, el borde del mapa */
	C_HUECO,      /* se pasa y no cabe */
	C_MURO,
	C_PUERTA
};

typedef struct {
	const ee_sk_match *m;
	int team, ox, oy;             /* la celda de la esquina de la vista */
	int zona, clase;
	unsigned char que[LADO][LADO]; /* C_* de lo que hay encima; [y][x] */
	unsigned char obra[LADO][LADO];
	unsigned char centro[LADO][LADO]; /* 1 en la celda central de una puerta */
} vista_muro;

static void celda_de(const ee_sk_match *m, float x, float y, int *cx, int *cy)
{
	float a, b;

	al_marco(m, x, y, &a, &b);
	*cx = (int)floorf(a);
	*cy = (int)floorf(b);
}

static void centro_de_celda(const ee_sk_match *m, int cx, int cy, float *x, float *y)
{
	*x = ((float)cx + (float)cy - m->height) * 0.5f;
	*y = ((float)cy - (float)cx + m->height) * 0.5f;
}

/* Apunta en la vista la huella de `lado` celdas de lo que hay en (x, y). */
static void ocupa(vista_muro *v, float x, float y, int lado, int que)
{
	float a, b;
	int x0, y0, i, j;

	al_marco(v->m, x, y, &a, &b);
	x0 = (int)floorf(a - 0.5f * (float)lado + 0.5f) - v->ox;
	y0 = (int)floorf(b - 0.5f * (float)lado + 0.5f) - v->oy;
	if (x0 >= LADO || y0 >= LADO || x0 + lado <= 0 || y0 + lado <= 0)
		return;
	for (j = y0 < 0 ? 0 : y0; j < y0 + lado && j < LADO; j++)
		for (i = x0 < 0 ? 0 : x0; i < x0 + lado && i < LADO; i++)
			if (v->que[j][i] == C_TIERRA || que == C_CERRADA)
				v->que[j][i] = (unsigned char)que;
}

static void llena(vista_muro *v, const ee_sk_match *m, int team, int guia)
{
	const ee_sk_entity *capital = &m->entities[m->capital[team]], *g = &m->entities[guia];
	const float lejos = (float)LADO; /* de sobra: la vista mide la mitad */
	fuentes_zona zona;
	int cx, cy, i, j;
	size_t k;

	memset(v, 0, sizeof *v);
	v->m = m;
	v->team = team;
	celda_de(m, capital->x, capital->y, &cx, &cy);
	v->ox = cx - LADO / 2;
	v->oy = cy - LADO / 2;
	v->clase = clase_apretada(clase_de(m, g));
	v->zona = ee_paths_zone(m->caminos, v->clase, celda_en(m, g->x, g->y));
	for (j = 0; j < LADO; j++)
		for (i = 0; i < LADO; i++) {
			int celda = ee_paths_cell(m->caminos, (float)(v->ox + i) + 0.5f, (float)(v->oy + j) + 0.5f);
			int paso = celda < 0 ? EE_PASO_FUERA : ee_paths_type(m->caminos, celda);

			/* a lo que no llega el tampoco llega nadie andando desde fuera, o es de otro */
			if (paso == EE_PASO_FUERA || paso == EE_PASO_CERRADO || paso == EE_PASO_RISCO ||
				paso == EE_PASO_AGUA ||
				paso == EE_PASO_ESPACIO || (paso == EE_PASO_TIERRA && v->zona &&
				ee_paths_zone(m->caminos, v->clase, celda) != v->zona))
				v->que[j][i] = C_CERRADA;
		}
	zona = fuentes_en(m, capital->x - lejos, capital->y - lejos, capital->x + lejos,
		capital->y + lejos);
	while ((i = fuentes_sigue(&zona)) >= 0) {
		const ee_sk_source *s = &m->sources[i];

		if (s->remaining > 0.0f && fabsf(s->x - capital->x) < lejos && fabsf(s->y - capital->y) < lejos)
			ocupa(v, s->x, s->y, (int)lado_huella(m, s->object_id), C_HUECO);
	}
	for (k = 0; k < m->n_entities; k++) {
		const ee_sk_entity *e = &m->entities[k];

		if (!e->alive || !e->building || fabsf(e->x - capital->x) >= lejos ||
			fabsf(e->y - capital->y) >= lejos)
			continue;
		if (e->muro && e->team == team) {
			celda_de(m, e->x, e->y, &cx, &cy);
			cx -= v->ox;
			cy -= v->oy;
			if (cx < 0 || cy < 0 || cx >= LADO || cy >= LADO)
				continue;
			v->que[cy][cx] = e->muro == EE_SK_PUERTA ? C_PUERTA : C_MURO;
			v->obra[cy][cx] = e->under_construction != 0;
			v->centro[cy][cx] = e->puerta == EE_PUERTA_CELDAS / 2 + 1;
			continue;
		}
		ocupa(v, e->x, e->y, (int)lado_huella(m, e->type_id),
			ee_sk_is_farm(e->type_id) ? C_HUECO : C_CERRADA);
	}
}

/* Los cuatro lados: 0, abajo; 1, a la derecha; 2, arriba, y 3, a la izquierda. La celda `i` de
 * un lado que esta a `r` de la capital, en la vista. */
static void celda_del_lado(int lado, int r, int i, int *x, int *y)
{
	const int c = LADO / 2;

	*x = lado == 1 ? c + r : lado == 3 ? c - r : c + i;
	*y = lado == 0 ? c - r : lado == 2 ? c + r : c + i;
}

/* Lo minimo a lo que puede ir cada lado para dejar dentro sus edificios. Los de fuera del todo,
 * como un asentamiento junto a una mina, se quedan fuera. */
static void deja_dentro(const vista_muro *v, int r[4])
{
	const ee_sk_match *m = v->m;
	size_t k;
	int lado;

	for (lado = 0; lado < 4; lado++)
		r[lado] = CERCA;
	for (k = 0; k < m->n_entities; k++) {
		const ee_sk_entity *e = &m->entities[k];
		int cx, cy, medio, fuera[4];

		if (!e->alive || e->team != v->team || !e->building || e->muro ||
			ee_sk_is_farm(e->type_id) || e->type_id == EE_SK_SETTLEMENT_ID ||
			e->type_id == EE_SK_DOCK_ID || e->type_id == EE_SK_SHIPYARD_ID)
			continue;
		celda_de(m, e->x, e->y, &cx, &cy);
		cx -= v->ox + LADO / 2;
		cy -= v->oy + LADO / 2;
		medio = (int)lado_huella(m, e->type_id) / 2 + PASILLO;
		if (abs(cx) + medio > LEJOS || abs(cy) + medio > LEJOS)
			continue;
		fuera[0] = medio - cy;
		fuera[1] = medio + cx;
		fuera[2] = medio + cy;
		fuera[3] = medio - cx;
		for (lado = 0; lado < 4; lado++)
			if (fuera[lado] > r[lado])
				r[lado] = fuera[lado];
	}
}

/* A que distancia va cada lado. */
static void elige_lados(const vista_muro *v, int r[4])
{
	int lado, d, i;

	deja_dentro(v, r);
	for (lado = 0; lado < 4; lado++) {
		int menor = r[lado], mejor = menor, mejor_nota = 0, mas_muros = 0;

		for (d = CERCA; d <= LEJOS; d++) {
			int muros = 0, nota = d;

			for (i = -CERCA; i <= CERCA; i++) {
				int x, y;

				celda_del_lado(lado, d, i, &x, &y);
				muros += v->que[y][x] == C_MURO || v->que[y][x] == C_PUERTA;
				nota += v->que[y][x] == C_TIERRA ? 1 : v->que[y][x] == C_HUECO ? PESA_HUECO : 0;
			}
			if (muros >= YA_ELEGIDO && muros > mas_muros) {
				mas_muros = muros;
				mejor = d;
			}
			if (!mas_muros && d >= menor && (d == menor || nota < mejor_nota)) {
				mejor_nota = nota;
				mejor = d;
			}
		}
		r[lado] = mejor;
	}
}

/* 1 si se puede pasar por esa celda de la vista, o se podra. */
static int despejada(const vista_muro *v, int x, int y)
{
	return x >= 0 && y >= 0 && x < LADO && y < LADO && (v->que[y][x] == C_TIERRA ||
		v->que[y][x] == C_HUECO);
}

/* 1 si en la celda `i` de ese lado cabe el centro de una puerta: cinco en linea, lejos de las
 * esquinas, y por las tres de en medio se entra y se sale. */
static int cabe_puerta(const vista_muro *v, int lado, int r, int i, int menor, int mayor)
{
	int k, d, x, y;

	if (i - EE_PUERTA_CELDAS / 2 <= menor || i + EE_PUERTA_CELDAS / 2 >= mayor)
		return 0;
	for (k = -(EE_PUERTA_CELDAS / 2); k <= EE_PUERTA_CELDAS / 2; k++) {
		celda_del_lado(lado, r, i + k, &x, &y);
		if (v->que[y][x] != C_TIERRA && v->que[y][x] != C_MURO)
			return 0;
		for (d = -UMBRAL; d <= UMBRAL && abs(k) < EE_PUERTA_CELDAS / 2; d++) {
			celda_del_lado(lado, r + d, i + k, &x, &y);
			if (d && !despejada(v, x, y))
				return 0;
		}
	}
	return 1;
}

/* Lo que queda de la celda despues de mirar si el terreno vale. */
static int se_puede(const vista_muro *v, const ee_sk_match *vacio, uint32_t tipo, int x, int y)
{
	ee_sk_footprint h;
	float px, py;

	centro_de_celda(v->m, v->ox + x, v->oy + y, &px, &py);
	if (ee_sk_seen(v->m, v->team, px, py) == EE_SIN_EXPLORAR)
		return 0;
	ee_sk_footprint_at(v->m, tipo, px, py, 0.0f, 0.0f, &h);
	return ee_sk_site_state(vacio, &h, NULL) == EE_SK_OBRA_OK;
}

/* Hacia donde esta el enemigo que mas cerca conoce o, si no sabe de ninguno, el punto opuesto
 * del mapa: por ese lado se empieza. */
static void lados_por_orden(const ee_sk_match *m, int team, int orden[4])
{
	const ee_sk_entity *capital = &m->entities[m->capital[team]];
	float x, y, a, b, ca, cb, cerca = 1.0e30f, nota[4];
	size_t i;
	int k, j;

	enfrente(m, team, &x, &y);
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		float dx = e->x - capital->x, dy = e->y - capital->y, d = dx * dx + dy * dy;

		if (e->alive && e->building && e->type_id == EE_SK_CAPITAL_ID && d < cerca &&
			es_rival(m, team, e->team) && lo_conoce(m, team, e)) {
			cerca = d;
			x = e->x;
			y = e->y;
		}
	}
	al_marco(m, x, y, &a, &b);
	al_marco(m, capital->x, capital->y, &ca, &cb);
	nota[0] = cb - b;
	nota[1] = a - ca;
	nota[2] = b - cb;
	nota[3] = ca - a;
	for (k = 0; k < 4; k++) {
		orden[k] = k;
		for (j = k; j > 0 && nota[orden[j]] > nota[orden[j - 1]]; j--) {
			int otro = orden[j];

			orden[j] = orden[j - 1];
			orden[j - 1] = otro;
		}
	}
}

static void apunta(muralla_ia *p, const vista_muro *v, int que, int lado, int r, int i0, int i1)
{
	int x, y;

	p->que = que;
	celda_del_lado(lado, r, i0, &x, &y);
	p->desde[0] = v->ox + x;
	p->desde[1] = v->oy + y;
	celda_del_lado(lado, r, i1, &x, &y);
	p->hasta[0] = v->ox + x;
	p->hasta[1] = v->oy + y;
}

/* Con el cinturon cerrado, una puerta mas donde alguien que recolecta tenga que dar un rodeo. */
static void abre_paso(muralla_ia *p, const vista_muro *v, const int r[4])
{
	const ee_sk_match *m = v->m;
	const int c = LADO / 2;
	size_t k;

	for (k = 0; k < m->n_entities && p->que == EE_IA_MURO_NADA; k++) {
		const ee_sk_entity *e = &m->entities[k];
		int x, y, lado, r_lado, i, j, menor, mayor, rodeo = 2 * LADO;

		if (!e->alive || e->team != v->team || e->state != EE_SK_GATHER || e->source < 0 ||
			m->sources[e->source].dueno >= 0)
			continue;
		celda_de(m, m->sources[e->source].x, m->sources[e->source].y, &x, &y);
		x -= v->ox + c;
		y -= v->oy + c;
		/* pegada por fuera a un lado, y no en una esquina */
		lado = y < -r[0] ? 0 : x > r[1] ? 1 : y > r[2] ? 2 : x < -r[3] ? 3 : -1;
		if (lado < 0)
			continue;
		i = lado == 0 || lado == 2 ? x : y;
		r_lado = lado == 0 ? -y : lado == 1 ? x : lado == 2 ? y : -x;
		menor = lado == 0 || lado == 2 ? -r[3] : -r[0];
		mayor = lado == 0 || lado == 2 ? r[1] : r[2];
		if (r_lado > r[lado] + RODEO || i <= menor || i >= mayor)
			continue;
		if (i < menor + 4)
			i = menor + 4;
		if (i > mayor - 4)
			i = mayor - 4;
		for (j = menor; j <= mayor; j++) {
			celda_del_lado(lado, r[lado], j, &x, &y);
			if ((v->centro[y][x] || v->que[y][x] == C_HUECO) && abs(j - i) < rodeo)
				rodeo = abs(j - i);
		}
		if (rodeo <= RODEO || !cabe_puerta(v, lado, r[lado], i, menor, mayor))
			continue;
		for (j = -2; j <= 2; j++) {
			celda_del_lado(lado, r[lado], i + j, &x, &y);
			if (v->que[y][x] != C_MURO || v->obra[y][x])
				break;
		}
		if (j > 2)
			apunta(p, v, EE_IA_MURO_ABRE, lado, r[lado], i, i);
	}
}

void ia_muralla_mira(const ee_sk_match *m, int team, int guia, muralla_ia *p)
{
	uint32_t tipo = ee_sk_wall_type(m, team, EE_SK_MURALLA);
	int r[4], orden[4], k, i, x, y, sin_puerta = -1, sitio = 0;
	ee_sk_match vacio; /* el mismo mapa sin nada encima, para mirar solo el terreno */
	vista_muro v;

	memset(p, 0, sizeof *p);
	if (guia < 0 || !m->caminos || !tipo || !ee_sk_available(m, team, tipo) ||
		!ee_sk_available(m, team, ee_sk_wall_type(m, team, EE_SK_PUERTA)))
		return;
	llena(&v, m, team, guia);
	elige_lados(&v, r);
	p->x0 = v.ox + LADO / 2 - r[3];
	p->x1 = v.ox + LADO / 2 + r[1];
	p->y0 = v.oy + LADO / 2 - r[0];
	p->y1 = v.oy + LADO / 2 + r[2];
	vacio = *m;
	vacio.n_entities = vacio.n_sources = 0;
	lados_por_orden(m, team, orden);
	for (k = 0; k < 4; k++) {
		int lado = orden[k], menor = lado % 2 ? -r[0] : -r[3], mayor = lado % 2 ? r[2] : r[1];
		int suyas = 0, libres = 0;

		/* las esquinas son de los lados 0 y 2 */
		for (i = menor + lado % 2; i <= mayor - lado % 2; i++) {
			celda_del_lado(lado, r[lado], i, &x, &y);
			if (v.que[y][x] == C_TIERRA && !se_puede(&v, &vacio, tipo, x, y))
				v.que[y][x] = C_HUECO;
			libres += v.que[y][x] == C_TIERRA;
			p->huecos += v.que[y][x] == C_HUECO;
			p->muros += v.que[y][x] == C_MURO;
			p->en_obras += v.obra[y][x];
			suyas += v.centro[y][x];
		}
		p->libres += libres;
		p->puertas += suyas;
		if (suyas || sin_puerta >= 0 || !libres)
			continue;
		/* la puerta, lo mas centrada que quepa */
		for (i = 0; i <= 2 * (mayor - menor); i++) {
			int donde = (menor + mayor) / 2 + (i % 2 ? (i + 1) / 2 : -i / 2);

			if (cabe_puerta(&v, lado, r[lado], donde, menor, mayor)) {
				sin_puerta = lado;
				sitio = donde;
				break;
			}
		}
	}
	p->hay = p->puertas > 0 || sin_puerta >= 0;
	if (!p->hay || p->en_obras)
		return; /* de trozo en trozo */
	if (sin_puerta >= 0) {
		apunta(p, &v, EE_IA_MURO_PUERTA, sin_puerta, r[sin_puerta], sitio - EE_PUERTA_CELDAS / 2,
			sitio + EE_PUERTA_CELDAS / 2);
		return;
	}
	for (k = 0; k < 4 && p->que == EE_IA_MURO_NADA; k++) {
		int lado = orden[k], menor = lado % 2 ? -r[0] : -r[3], mayor = lado % 2 ? r[2] : r[1];

		for (i = menor + lado % 2; i <= mayor - lado % 2; i++) {
			int n = 0;

			celda_del_lado(lado, r[lado], i, &x, &y);
			while (n < EE_IA_TRAMO && i + n <= mayor - lado % 2 && v.que[y][x] == C_TIERRA) {
				n++;
				if (i + n <= mayor - lado % 2)
					celda_del_lado(lado, r[lado], i + n, &x, &y);
			}
			if (!n)
				continue;
			apunta(p, &v, EE_IA_MURO_TRAMO, lado, r[lado], i, i + n - 1);
			break;
		}
	}
	if (p->que == EE_IA_MURO_NADA && p->puertas < PUERTAS)
		abre_paso(p, &v, r);
}

/* Hasta `caben` ciudadanos para una obra en (x, y), los mas cercanos. */
static size_t obreros(const ee_sk_match *m, int team, float x, float y, int *lista, size_t caben)
{
	float d[ALBANILES];
	size_t n = 0, i, j;

	if (caben > ALBANILES)
		caben = ALBANILES;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		float dx = e->x - x, dy = e->y - y, suya;

		/* los que llevan algo encima, primero lo entregan */
		if (!e->alive || e->team != team || e->type_id != EE_SK_CITIZEN_ID ||
			(e->state != EE_SK_IDLE && (e->state != EE_SK_GATHER || e->de_vuelta)))
			continue;
		suya = dx * dx + dy * dy;
		for (j = n; j > 0 && suya < d[j - 1]; j--)
			if (j < caben) {
				d[j] = d[j - 1];
				lista[j] = lista[j - 1];
			}
		if (j < caben) {
			d[j] = suya;
			lista[j] = (int)i;
			n += n < caben;
		}
	}
	return n;
}

int ia_hay_peligro(const ee_sk_match *m, int team, float x, float y, float radio)
{
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		float dx = e->x - x, dy = e->y - y;
		const ee_economy_object *o;

		if (!e->alive || e->building || dx * dx + dy * dy > radio * radio || !es_rival(m, team, e->team) ||
			!ee_sk_can_see(m, team, e))
			continue;
		o = ee_economy_get(m->economy, e->type_id);
		if (o && o->attack > 0.0f && e->type_id != EE_SK_CITIZEN_ID)
			return 1;
	}
	return 0;
}

void ia_muralla_actua(ee_sk_match *m, int team, const muralla_ia *v)
{
	float x0, y0, x1, y1, mx, my;
	int sel[ALBANILES];
	size_t n;

	if (v->que == EE_IA_MURO_NADA)
		return;
	centro_de_celda(m, v->desde[0], v->desde[1], &x0, &y0);
	centro_de_celda(m, v->hasta[0], v->hasta[1], &x1, &y1);
	mx = 0.5f * (x0 + x1);
	my = 0.5f * (y0 + y1);
	n = obreros(m, team, mx, my, sel, ALBANILES);
	if (!n || ia_hay_peligro(m, team, mx, my, A_SALVO))
		return;
	if (v->que == EE_IA_MURO_ABRE) {
		(void)ee_sk_order_gate(m, team, sel, 1, x0, y0);
		return;
	}
	(void)ee_sk_order_wall(m, team, sel, n, x0, y0, x1, y1);
	if (v->que == EE_IA_MURO_PUERTA)
		(void)ee_sk_order_gate(m, team, sel, n, mx, my);
}

int ia_muralla_tapa(const ee_sk_match *m, int team, uint32_t type_id, float x, float y)
{
	int medio = (int)lado_huella(m, type_id) / 2 + UMBRAL + 1, cx, cy, px, py;
	size_t i;

	celda_de(m, x, y, &cx, &cy);
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive || e->team != team || e->puerta != EE_PUERTA_CELDAS / 2 + 1)
			continue;
		celda_de(m, e->x, e->y, &px, &py);
		if (abs(px - cx) <= medio && abs(py - cy) <= medio)
			return 1;
	}
	return 0;
}

/* ------------------------------------------------------------ mantenimiento */

void ia_repara(ee_sk_match *m, int team, int cuantos)
{
	int peor = -1, quien;
	float peor_nota = 0.0f;
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].team == team &&
			m->entities[i].state == EE_SK_REPAIR && --cuantos <= 0)
			return;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		float nota;

		if (!e->alive || e->team != team || !e->building || !(e->hp < DANADO * e->max_hp) ||
			!ee_sk_can_repair(m, team, (int)i))
			continue;
		/* la capital, antes que nada, y las murallas, lo ultimo */
		nota = 1.0f - e->hp / e->max_hp + (e->type_id == EE_SK_CAPITAL_ID ? 1.0f : 0.0f) -
			(e->muro ? 1.0f : 0.0f);
		if (peor < 0 || nota > peor_nota) {
			peor = (int)i;
			peor_nota = nota;
		}
	}
	if (peor < 0 || ia_hay_peligro(m, team, m->entities[peor].x, m->entities[peor].y, A_SALVO))
		return;
	quien = ciudadano_para(m, team, m->entities[peor].x, m->entities[peor].y);
	if (quien >= 0 && llega_a_edificio(m, &m->entities[quien], peor))
		(void)ee_sk_order_repair(m, team, &quien, 1, peor);
}

void ia_remata(ee_sk_match *m, int team)
{
	size_t i, j;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *s = &m->entities[i];
		int quien;

		if (!s->alive || s->team != team || !s->under_construction ||
			(s->grupo && s->puerta != EE_PUERTA_CELDAS / 2 + 1))
			continue;
		for (j = 0; j < m->n_entities; j++) {
			const ee_sk_entity *e = &m->entities[j];

			/* con alguien en la muralla basta: al acabar un tramo sigue con el siguiente */
			if (e->alive && e->team == team && e->state == EE_SK_BUILD && e->build_site >= 0 &&
				(e->build_site == (int)i || (s->muro && m->entities[e->build_site].muro)))
				break;
		}
		if (j < m->n_entities || ia_hay_peligro(m, team, s->x, s->y, A_SALVO))
			continue;
		quien = ciudadano_para(m, team, s->x, s->y);
		if (quien < 0)
			return;
		if (llega_a_edificio(m, &m->entities[quien], (int)i)) {
			(void)ee_sk_order_work(m, team, &quien, 1, (int)i);
			return; /* de uno en uno */
		}
	}
}
