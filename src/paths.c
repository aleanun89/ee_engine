/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: caminos por el mapa. Ver ee/paths.h. */
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "ee/ee.h"
#include "ee/paths.h"

/* Lo que cuesta un paso recto y uno en diagonal: enteros, para que 32 y 64 bits
 * elijan siempre el mismo camino. */
#define PASO_RECTO 10
#define PASO_DIAGONAL 14
/* Lo que se rodea antes que meterse entre los edificios propios y antes que echar
 * abajo una muralla. */
#define COSTE_APRETADO 2000
#define COSTE_DERRIBO 400

#define LADO 16 /* celdas por lado de un bloque */
#define CELDAS (LADO * LADO)
#define MAX_PIEZAS 255
#define PREVISTOS 6 /* bloques en los que se busca celda a celda */
#define VENTANA ((2 * PREVISTOS + 1) * LADO)
#define CAMPOS 16 /* destinos cuyo recorrido por bloques se recuerda */

/* Dos piezas que se tocan: una del bloque y otra de el mismo o del vecino `hacia`. */
typedef struct {
	unsigned char de, a, hacia;
} enlace;

typedef struct {
	int primera; /* numero de su primera pieza en todo el mapa */
	int n_piezas;
	int n_enlaces;
	unsigned char *tipo;   /* por pieza */
	unsigned char *centro; /* celda de la pieza mas cercana a su centro */
	enlace *enlaces;
	unsigned char sucio;
} bloque;

typedef struct {
	int prioridad, quien;
} pendiente;

typedef struct {
	pendiente *v;
	size_t n, max;
} monticulo;

/* Recorrido desde un destino hacia fuera: la siguiente pieza de cada una. Se amplia
 * cuando lo pide alguien de mas lejos. */
typedef struct {
	int clase, meta; /* meta -1: libre */
	unsigned uso;
	int32_t *coste, *siguiente; /* coste -1: sin tocar */
	unsigned char *cerrada;
	int caben;
	monticulo cola;
} campo;

struct ee_paths {
	int lado;         /* de la rejilla pedida */
	int ancho;        /* el de lo guardado: un numero entero de bloques */
	int bloques;      /* por lado */
	unsigned char *terreno, *paso;
	unsigned hay; /* un bit por cada terreno que tiene */
	unsigned char *pieza; /* por celda: numero en su bloque mas 1, o 0 */
	bloque *bloque;
	int *tocadas; /* celdas con algo encima */
	size_t n_tocadas, max_tocadas;
	int *antiguas; /* las que lo tenian antes de ee_paths_clear */
	size_t n_antiguas, max_antiguas;

	int n_piezas, caben;
	unsigned char *tipo;
	int32_t *centro;
	int32_t *vecinas, *inicio; /* las vecinas de i: vecinas[inicio[i]..inicio[i + 1]) */
	size_t max_vecinas;
	int32_t *zona[EE_ANDA_CLASES];
	int32_t *pila;
	uint32_t *sello, n_sello;

	campo campos[CAMPOS];
	unsigned n_uso;

	int equipos;                      /* los que juegan */
	unsigned cruza[EE_PATHS_TEAMS];   /* de quien cruza las puertas cada uno */
	unsigned nadan;                   /* quien tiene de las que nadan */
	int otras_zonas;                  /* 1 si hay que repartir otra vez las zonas */

	/* busqueda por celdas, en una ventana alrededor de la salida */
	uint32_t marca[VENTANA * VENTANA], busqueda;
	int32_t coste[VENTANA * VENTANA], previa[VENTANA * VENTANA];
	monticulo cola;
};

/* Los cuatro lados y despues las cuatro diagonales. */
static const int vecina[8][2] = {
	{ 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 }, { 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 }
};
/* A que bloque llevan los enlaces: el mismo y los cuatro de delante. */
enum { DENTRO, DERECHA, ABAJO, ABAJO_DERECHA, ABAJO_IZQUIERDA, DESTINOS };
static const int hacia_bloque[DESTINOS][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 }, { -1, 1 } };

/* Un bit por tipo de celda que puede pisar la clase. */
static unsigned pasa_por(const ee_paths *p, int clase)
{
	unsigned tierra = 1u << EE_PASO_TIERRA, todo = 0;
	int team;

	if (clase == EE_ANDA_MAR)
		return 1u << EE_PASO_AGUA;
	if (clase == EE_ANDA_ESPACIO)
		return 1u << EE_PASO_ESPACIO;
	if (clase >= EE_ANDA_NADA)
		return tierra | 1u << EE_PASO_AGUA | p->cruza[clase - EE_ANDA_NADA] << EE_PASO_PUERTA;
	if (clase >= EE_ANDA_APRETADO && clase < EE_ANDA_ASALTO) {
		team = clase - EE_ANDA_APRETADO;
		return tierra | p->cruza[team] << EE_PASO_PUERTA | 1u << (EE_PASO_EDIFICIO + team);
	}
	if (clase < EE_ANDA_APRETADO)
		return tierra | p->cruza[clase] << EE_PASO_PUERTA;
	for (team = 0; team < EE_PATHS_TEAMS; team++)
		todo |= 1u << (EE_PASO_PUERTA + team) | 1u << (EE_PASO_EDIFICIO + team);
	return tierra | todo | 1u << EE_PASO_MURO;
}

static void *crece(void *v, size_t *max, size_t hacen_falta, size_t cada)
{
	if (hacen_falta <= *max)
		return v;
	*max = 2 * hacen_falta + 64;
	return ee_realloc(v, *max * cada);
}

/* --------------------------------------------------------------- monticulo */

/* 1 si `a` sale antes de la cola; a igual prioridad, el de menor numero. */
static int antes(const pendiente *a, const pendiente *b)
{
	return a->prioridad < b->prioridad ||
		(a->prioridad == b->prioridad && a->quien < b->quien);
}

static void encola(monticulo *c, int quien, int prioridad)
{
	pendiente nuevo;
	size_t i;

	c->v = (pendiente *)crece(c->v, &c->max, c->n + 1, sizeof *c->v);
	nuevo.prioridad = prioridad;
	nuevo.quien = quien;
	for (i = c->n++; i > 0 && antes(&nuevo, &c->v[(i - 1) / 2]); i = (i - 1) / 2)
		c->v[i] = c->v[(i - 1) / 2];
	c->v[i] = nuevo;
}

static pendiente desencola(monticulo *c)
{
	pendiente primero = c->v[0], ultimo = c->v[--c->n];
	size_t i = 0;

	for (;;) {
		size_t hijo = 2 * i + 1;

		if (hijo >= c->n)
			break;
		if (hijo + 1 < c->n && antes(&c->v[hijo + 1], &c->v[hijo]))
			hijo++;
		if (!antes(&c->v[hijo], &ultimo))
			break;
		c->v[i] = c->v[hijo];
		i = hijo;
	}
	c->v[i] = ultimo;
	return primero;
}

/* ----------------------------------------------------------------- rejilla */

ee_paths *ee_paths_new(int lado)
{
	ee_paths *p = (ee_paths *)ee_calloc(1, sizeof *p);
	size_t n;
	int i;

	p->lado = lado;
	p->bloques = (lado + LADO - 1) / LADO;
	p->ancho = p->bloques * LADO;
	n = (size_t)p->ancho * (size_t)p->ancho;
	p->terreno = (unsigned char *)ee_calloc(n, 1);
	p->paso = (unsigned char *)ee_calloc(n, 1);
	p->pieza = (unsigned char *)ee_calloc(n, 1);
	p->bloque = (bloque *)ee_calloc((size_t)p->bloques * (size_t)p->bloques, sizeof *p->bloque);
	for (i = 0; i < CAMPOS; i++)
		p->campos[i].meta = -1;
	p->equipos = EE_PATHS_TEAMS;
	for (i = 0; i < EE_PATHS_TEAMS; i++)
		p->cruza[i] = 1u << i;
	return p;
}

void ee_paths_players(ee_paths *p, int n)
{
	if (n < 1 || n > EE_PATHS_TEAMS || n == p->equipos)
		return;
	p->equipos = n;
	p->otras_zonas = 1;
}

void ee_paths_swim(ee_paths *p, unsigned equipos)
{
	if (equipos == p->nadan)
		return;
	p->nadan = equipos;
	p->otras_zonas = 1;
}

void ee_paths_pass(ee_paths *p, int team, unsigned duenos)
{
	if (team < 0 || team >= EE_PATHS_TEAMS)
		return;
	duenos = (duenos & ((1u << EE_PATHS_TEAMS) - 1u)) | 1u << team;
	if (duenos == p->cruza[team])
		return;
	p->cruza[team] = duenos;
	p->otras_zonas = 1;
}

void ee_paths_free(ee_paths *p)
{
	int i;

	if (!p)
		return;
	for (i = 0; i < p->bloques * p->bloques; i++) {
		free(p->bloque[i].tipo);
		free(p->bloque[i].centro);
		free(p->bloque[i].enlaces);
	}
	for (i = 0; i < CAMPOS; i++) {
		free(p->campos[i].coste);
		free(p->campos[i].siguiente);
		free(p->campos[i].cerrada);
		free(p->campos[i].cola.v);
	}
	for (i = 0; i < EE_ANDA_CLASES; i++)
		free(p->zona[i]);
	free(p->terreno);
	free(p->paso);
	free(p->pieza);
	free(p->bloque);
	free(p->tocadas);
	free(p->antiguas);
	free(p->tipo);
	free(p->centro);
	free(p->vecinas);
	free(p->inicio);
	free(p->pila);
	free(p->sello);
	free(p->cola.v);
	free(p);
}

static int dentro(const ee_paths *p, int cx, int cy)
{
	return cx >= 0 && cy >= 0 && cx < p->lado && cy < p->lado;
}

static int bloque_de(const ee_paths *p, int celda)
{
	return celda / p->ancho / LADO * p->bloques + celda % p->ancho / LADO;
}

void ee_paths_ground(ee_paths *p, int cx, int cy, int paso)
{
	int celda = cy * p->ancho + cx;

	if (!dentro(p, cx, cy) || p->terreno[celda] == paso)
		return;
	if (p->paso[celda] == p->terreno[celda])
		p->paso[celda] = (unsigned char)paso;
	p->terreno[celda] = (unsigned char)paso;
	p->hay |= 1u << paso;
	p->bloque[bloque_de(p, celda)].sucio = 1;
}

int ee_paths_has(const ee_paths *p, int paso)
{
	return p && (p->hay >> paso & 1u) != 0;
}

void ee_paths_clear(ee_paths *p)
{
	size_t i;

	p->antiguas = (int *)crece(p->antiguas, &p->max_antiguas, p->n_antiguas + p->n_tocadas,
		sizeof *p->antiguas);
	for (i = 0; i < p->n_tocadas; i++) {
		p->antiguas[p->n_antiguas++] = p->tocadas[i];
		p->paso[p->tocadas[i]] = p->terreno[p->tocadas[i]];
	}
	p->n_tocadas = 0;
}

void ee_paths_set(ee_paths *p, int cx, int cy, int paso)
{
	if (!dentro(p, cx, cy))
		return;
	p->tocadas = (int *)crece(p->tocadas, &p->max_tocadas, p->n_tocadas + 1,
		sizeof *p->tocadas);
	p->tocadas[p->n_tocadas++] = cy * p->ancho + cx;
	p->paso[cy * p->ancho + cx] = (unsigned char)paso;
}

int ee_paths_cell(const ee_paths *p, float a, float b)
{
	if (!(a >= 0.0f && b >= 0.0f && a < (float)p->lado && b < (float)p->lado))
		return -1;
	return (int)b * p->ancho + (int)a;
}

void ee_paths_center(const ee_paths *p, int celda, float *a, float *b)
{
	*a = (float)(celda % p->ancho) + 0.5f;
	*b = (float)(celda / p->ancho) + 0.5f;
}

int ee_paths_type(const ee_paths *p, int celda)
{
	return celda < 0 ? EE_PASO_FUERA : p->paso[celda];
}

/* Numero de la pieza de la celda en todo el mapa, o -1. */
static int pieza_de(const ee_paths *p, int celda)
{
	return p->pieza[celda] ? p->bloque[bloque_de(p, celda)].primera + p->pieza[celda] - 1 : -1;
}

int ee_paths_zone(const ee_paths *p, int clase, int celda)
{
	int k = celda < 0 || !p->n_piezas ? -1 : pieza_de(p, celda);

	return k < 0 ? 0 : p->zona[clase][k];
}

/* 1 si la clase puede pisar la celda. */
static int libre(const ee_paths *p, unsigned pasa, int cx, int cy)
{
	return dentro(p, cx, cy) && (pasa >> p->paso[cy * p->ancho + cx] & 1u);
}

int ee_paths_near(const ee_paths *p, int clase, int zona, int radio, float a, float b)
{
	int cx = (int)floorf(a), cy = (int)floorf(b), r, i, j, mejor = -1;
	float mejor_d = 0.0f;

	for (r = 0; r <= radio; r++) {
		/* lo menos que puede distar una celda de este anillo */
		float menos = (float)r - 0.5f;

		if (mejor >= 0 && r > 0 && menos * menos > mejor_d)
			break;
		for (j = -r; j <= r; j++)
			for (i = -r; i <= r; i += j == -r || j == r || !r ? 1 : 2 * r) {
				float dx = (float)(cx + i) + 0.5f - a, dy = (float)(cy + j) + 0.5f - b;
				int celda = (cy + j) * p->ancho + cx + i, z;

				if (!dentro(p, cx + i, cy + j) ||
					(mejor >= 0 && dx * dx + dy * dy >= mejor_d))
					continue;
				z = ee_paths_zone(p, clase, celda);
				if (!z || (zona && z != zona) || (clase >= EE_ANDA_APRETADO &&
					clase < EE_ANDA_ASALTO && p->paso[celda] >= EE_PASO_EDIFICIO))
					continue;
				mejor = celda;
				mejor_d = dx * dx + dy * dy;
			}
	}
	return mejor;
}

/* ------------------------------------------------------------------ piezas */

/* Parte el bloque en piezas: celdas del mismo tipo que se tocan por un lado. */
static void parte_bloque(ee_paths *p, int bx, int by)
{
	bloque *b = &p->bloque[by * p->bloques + bx];
	int origen = by * LADO * p->ancho + bx * LADO, n = 0, i, k;
	unsigned char tipo[MAX_PIEZAS], centro[MAX_PIEZAS], etiqueta[CELDAS], pila[CELDAS];

	memset(etiqueta, 0, sizeof etiqueta);
	for (i = 0; i < CELDAS; i++) {
		int de = p->paso[origen + i / LADO * p->ancho + i % LADO], n_pila = 0, cuantas = 0;
		int sx = 0, sy = 0, cerca = 0, mejor_d = 0;

		if (etiqueta[i] || de <= EE_PASO_CERRADO || n == MAX_PIEZAS)
			continue;
		tipo[n++] = (unsigned char)de;
		etiqueta[i] = (unsigned char)n;
		pila[n_pila++] = (unsigned char)i;
		while (n_pila > 0) {
			int c = pila[--n_pila], x = c % LADO, y = c / LADO;

			cuantas++;
			sx += x;
			sy += y;
			for (k = 0; k < 4; k++) {
				int ox = x + vecina[k][0], oy = y + vecina[k][1], o = oy * LADO + ox;

				if (ox < 0 || oy < 0 || ox >= LADO || oy >= LADO || etiqueta[o] ||
					p->paso[origen + oy * p->ancho + ox] != de)
					continue;
				etiqueta[o] = (unsigned char)n;
				pila[n_pila++] = (unsigned char)o;
			}
		}
		for (k = 0; k < CELDAS; k++) {
			int dx = k % LADO * cuantas - sx, dy = k / LADO * cuantas - sy;
			int d = abs(dx) + abs(dy);

			if (etiqueta[k] == n && (!cerca || d < mejor_d)) {
				cerca = k + 1;
				mejor_d = d;
			}
		}
		centro[n - 1] = (unsigned char)(cerca - 1);
	}
	for (i = 0; i < LADO; i++)
		memcpy(p->pieza + origen + i * p->ancho, etiqueta + i * LADO, LADO);
	free(b->tipo);
	free(b->centro);
	b->tipo = b->centro = NULL;
	b->n_piezas = n;
	if (n) {
		b->tipo = (unsigned char *)ee_malloc((size_t)n);
		b->centro = (unsigned char *)ee_malloc((size_t)n);
		memcpy(b->tipo, tipo, (size_t)n);
		memcpy(b->centro, centro, (size_t)n);
	}
}

typedef struct {
	enlace v[4 * CELDAS];
	int n, desde; /* desde: donde empiezan los del vecino en curso */
} lista_enlaces;

static void une(lista_enlaces *l, int de, int a, int hacia)
{
	int i;

	if (!de || !a || (hacia == DENTRO && de == a))
		return;
	for (i = l->desde; i < l->n; i++)
		if (l->v[i].de == de - 1 && l->v[i].a == a - 1)
			return;
	l->v[l->n].de = (unsigned char)(de - 1);
	l->v[l->n].a = (unsigned char)(a - 1);
	l->v[l->n++].hacia = (unsigned char)hacia;
}

/* Pieza de la celda (x, y) del bloque, que puede caer en uno vecino, o 0. */
static int pieza_en(const ee_paths *p, int cx, int cy)
{
	return dentro(p, cx, cy) ? p->pieza[cy * p->ancho + cx] : 0;
}

/* Enlaces de las piezas de un bloque entre si y con las de los bloques de delante. En
 * diagonal solo pasan las que dejan libres las dos celdas de al lado. */
static void enlaza_bloque(ee_paths *p, int bx, int by, lista_enlaces *l)
{
	bloque *b = &p->bloque[by * p->bloques + bx];
	int x0 = bx * LADO, y0 = by * LADO, x1 = x0 + LADO - 1, y1 = y0 + LADO - 1, i, j;

	free(b->enlaces);
	b->enlaces = NULL;
	b->n_enlaces = l->n = l->desde = 0;
	if (!b->n_piezas)
		return;
	for (j = y0; b->n_piezas > 1 && j <= y1; j++)
		for (i = x0; i <= x1; i++) {
			if (i < x1)
				une(l, pieza_en(p, i, j), pieza_en(p, i + 1, j), DENTRO);
			if (j < y1)
				une(l, pieza_en(p, i, j), pieza_en(p, i, j + 1), DENTRO);
		}
	l->desde = l->n;
	for (j = y0; j <= y1; j++)
		une(l, pieza_en(p, x1, j), pieza_en(p, x1 + 1, j), DERECHA);
	l->desde = l->n;
	for (i = x0; i <= x1; i++)
		une(l, pieza_en(p, i, y1), pieza_en(p, i, y1 + 1), ABAJO);
	for (i = 0; i < 2; i++) {
		int x = i ? x0 : x1, dx = i ? -1 : 1, de = pieza_en(p, x, y1), tipo;

		l->desde = l->n;
		if (!de || !dentro(p, x + dx, y1 + 1))
			continue;
		tipo = p->paso[y1 * p->ancho + x];
		if (p->paso[y1 * p->ancho + x + dx] == tipo && p->paso[(y1 + 1) * p->ancho + x] == tipo &&
			p->paso[(y1 + 1) * p->ancho + x + dx] == tipo)
			une(l, de, pieza_en(p, x + dx, y1 + 1), i ? ABAJO_IZQUIERDA : ABAJO_DERECHA);
	}
	if (l->n) {
		b->enlaces = (enlace *)ee_malloc((size_t)l->n * sizeof *b->enlaces);
		memcpy(b->enlaces, l->v, (size_t)l->n * sizeof *b->enlaces);
		b->n_enlaces = l->n;
	}
}

/* Numera las piezas de todo el mapa y apunta las vecinas de cada una. */
static void monta_grafo(ee_paths *p)
{
	int n_bloques = p->bloques * p->bloques, i, k, vuelta;
	size_t total = 0;

	for (i = 0, p->n_piezas = 0; i < n_bloques; i++) {
		p->bloque[i].primera = p->n_piezas;
		p->n_piezas += p->bloque[i].n_piezas;
		total += 2 * (size_t)p->bloque[i].n_enlaces;
	}
	if (p->n_piezas > p->caben || !p->inicio) {
		size_t n = (size_t)(p->caben = p->n_piezas + p->n_piezas / 4 + 64);

		p->tipo = (unsigned char *)ee_realloc(p->tipo, n);
		p->centro = (int32_t *)ee_realloc(p->centro, n * sizeof *p->centro);
		p->inicio = (int32_t *)ee_realloc(p->inicio, (n + 2) * sizeof *p->inicio);
		p->pila = (int32_t *)ee_realloc(p->pila, n * sizeof *p->pila);
		free(p->sello);
		p->sello = (uint32_t *)ee_calloc(n, sizeof *p->sello);
		p->n_sello = 0;
		for (i = 0; i < EE_ANDA_CLASES; i++)
			p->zona[i] = (int32_t *)ee_realloc(p->zona[i], n * sizeof *p->zona[i]);
	}
	p->vecinas = (int32_t *)crece(p->vecinas, &p->max_vecinas, total + 1, sizeof *p->vecinas);
	memset(p->inicio, 0, ((size_t)p->n_piezas + 2) * sizeof *p->inicio);
	/* primero se cuentan las vecinas de cada una y despues se escriben */
	for (vuelta = 0; vuelta < 2; vuelta++) {
		for (i = 0; i < n_bloques; i++) {
			const bloque *b = &p->bloque[i];

			for (k = 0; k < b->n_piezas && !vuelta; k++) {
				p->tipo[b->primera + k] = b->tipo[k];
				p->centro[b->primera + k] = (i / p->bloques * LADO + b->centro[k] / LADO) *
					p->ancho + i % p->bloques * LADO + b->centro[k] % LADO;
			}
			for (k = 0; k < b->n_enlaces; k++) {
				const enlace *e = &b->enlaces[k];
				const bloque *o = b + hacia_bloque[e->hacia][1] * p->bloques +
					hacia_bloque[e->hacia][0];
				int de = b->primera + e->de, a = o->primera + e->a;

				if (vuelta) {
					p->vecinas[p->inicio[de + 1]++] = a;
					p->vecinas[p->inicio[a + 1]++] = de;
				} else {
					p->inicio[de + 2]++;
					p->inicio[a + 2]++;
				}
			}
		}
		for (i = 2; !vuelta && i <= p->n_piezas + 1; i++)
			p->inicio[i] += p->inicio[i - 1];
	}
}

/* Reparte las piezas en zonas para cada clase. */
static void reparte_zonas(ee_paths *p)
{
	int clase, i, k;

	for (clase = 0; clase < EE_ANDA_CLASES; clase++) {
		unsigned pasa = pasa_por(p, clase);
		int32_t *zona = p->zona[clase], zonas = 0;

		memset(zona, 0, (size_t)p->n_piezas * sizeof *zona);
		if (clase < EE_ANDA_ASALTO && clase % EE_PATHS_TEAMS >= p->equipos)
			continue;
		if (clase >= EE_ANDA_NADA && !(p->nadan >> (clase - EE_ANDA_NADA) & 1u))
			continue;
		for (i = 0; i < p->n_piezas; i++) {
			int n_pila = 0;

			if (zona[i] || !(pasa >> p->tipo[i] & 1u))
				continue;
			zona[i] = ++zonas;
			p->pila[n_pila++] = i;
			while (n_pila > 0) {
				int de = p->pila[--n_pila];

				for (k = p->inicio[de]; k < p->inicio[de + 1]; k++) {
					int a = p->vecinas[k];

					if (zona[a] || !(pasa >> p->tipo[a] & 1u))
						continue;
					zona[a] = zonas;
					p->pila[n_pila++] = a;
				}
			}
		}
	}
}

int ee_paths_ready(ee_paths *p)
{
	lista_enlaces *l;
	size_t i;
	int bx, by, k, cambia = !p->inicio || p->otras_zonas;

	for (i = 0; i < p->n_antiguas + p->n_tocadas; i++) {
		int celda = i < p->n_antiguas ? p->antiguas[i] : p->tocadas[i - p->n_antiguas];
		bloque *b = &p->bloque[bloque_de(p, celda)];
		int antes = p->pieza[celda] ? b->tipo[p->pieza[celda] - 1] : EE_PASO_CERRADO;

		/* si su pieza es de otro tipo es que ha cambiado */
		if ((p->paso[celda] < EE_PASO_CERRADO ? EE_PASO_CERRADO : p->paso[celda]) != antes)
			b->sucio = 1;
	}
	p->n_antiguas = 0;
	for (by = 0; by < p->bloques; by++)
		for (bx = 0; bx < p->bloques; bx++)
			if (p->bloque[by * p->bloques + bx].sucio) {
				parte_bloque(p, bx, by);
				cambia = 1;
			}
	if (!cambia)
		return 0;
	/* los enlaces los guarda el bloque de detras: se rehacen los de los sucios, los de
	 * los que tienen a uno sucio delante y los del de su derecha, que cruza en diagonal
	 * hacia abajo rozandolo */
	l = (lista_enlaces *)ee_malloc(sizeof *l);
	for (by = 0; by < p->bloques; by++)
		for (bx = 0; bx < p->bloques; bx++)
			for (k = 0; k <= DESTINOS; k++) {
				int ox = bx + (k < DESTINOS ? hacia_bloque[k][0] : -1);
				int oy = by + (k < DESTINOS ? hacia_bloque[k][1] : 0);

				if (ox < 0 || ox >= p->bloques || oy >= p->bloques ||
					!p->bloque[oy * p->bloques + ox].sucio)
					continue;
				enlaza_bloque(p, bx, by, l);
				break;
			}
	free(l);
	for (k = 0; k < p->bloques * p->bloques; k++)
		p->bloque[k].sucio = 0;
	monta_grafo(p);
	reparte_zonas(p);
	p->otras_zonas = 0;
	for (k = 0; k < CAMPOS; k++)
		p->campos[k].meta = -1;
	return 1;
}

/* ----------------------------------------------------------------- caminos */

/* 1 si la celda deja pasar; fuera del mapa no corta a nadie: el mapa es convexo. */
static int no_corta(const ee_paths *p, unsigned pasa, int cx, int cy)
{
	return !dentro(p, cx, cy) || (pasa >> p->paso[cy * p->ancho + cx] & 1u);
}

/* Lo cerca que pasa la recta de una esquina, en celdas, para contar como que la toca.
 * Se elige el camino con mas margen del que se pide luego al andarlo: asi el redondeo no
 * para a nadie a mitad. */
#define ESQUINA_AL_MIRAR 0.02f
#define ESQUINA_AL_ANDAR 0.01f

/* Recorre las celdas de la recta. Al tocar una esquina, con `estricta` hacen falta libres
 * las dos celdas de los lados y sin ella basta con una. */
static int recorre(const ee_paths *p, int clase, float a0, float b0, float a1, float b1,
		int estricta, int *corte)
{
	unsigned pasa = pasa_por(p, clase) | 1u << EE_PASO_FUERA;
	int cx = (int)floorf(a0), cy = (int)floorf(b0);
	int fx = (int)floorf(a1), fy = (int)floorf(b1);
	int sx = fx > cx ? 1 : -1, sy = fy > cy ? 1 : -1;
	int nx = abs(fx - cx), ny = abs(fy - cy);
	float da = fabsf(a1 - a0), db = fabsf(b1 - b0);
	float margen = (da > db ? da : db) * (estricta ? ESQUINA_AL_MIRAR : ESQUINA_AL_ANDAR);
	/* cuanto falta para el siguiente borde de cada eje */
	float ta = sx > 0 ? (float)(cx + 1) - a0 : a0 - (float)cx;
	float tb = sy > 0 ? (float)(cy + 1) - b0 : b0 - (float)cy;

	while (nx > 0 || ny > 0) {
		/* se cruza antes el borde de menor distancia / velocidad; en los dos
		 * lados se multiplica por da * db para no dividir */
		float antes = ta * db - tb * da;

		if (nx > 0 && ny > 0 && fabsf(antes) <= margen) {
			int por_a = no_corta(p, pasa, cx + sx, cy), por_b = no_corta(p, pasa, cx, cy + sy);

			if (estricta ? !por_a || !por_b : !por_a && !por_b) {
				if (corte)
					*corte = por_a ? (cy + sy) * p->ancho + cx : cy * p->ancho + cx + sx;
				return 0;
			}
			cx += sx;
			cy += sy;
			ta += 1.0f;
			tb += 1.0f;
			nx--;
			ny--;
		} else if (ny == 0 || (nx > 0 && antes <= 0.0f)) {
			cx += sx;
			ta += 1.0f;
			nx--;
		} else {
			cy += sy;
			tb += 1.0f;
			ny--;
		}
		if (!no_corta(p, pasa, cx, cy)) {
			if (corte)
				*corte = cy * p->ancho + cx;
			return 0;
		}
	}
	return 1;
}

int ee_paths_line(const ee_paths *p, int clase, float a0, float b0, float a1, float b1,
		int *corte)
{
	return recorre(p, clase, a0, b0, a1, b1, 1, corte);
}

int ee_paths_step(const ee_paths *p, int clase, float a0, float b0, float a1, float b1,
		int *corte)
{
	return recorre(p, clase, a0, b0, a1, b1, 0, corte);
}

/* Lo menos que puede costar ir de una celda a otra. */
static int estima(int ax, int ay, int bx, int by)
{
	int dx = abs(ax - bx), dy = abs(ay - by);

	return dx > dy ? PASO_RECTO * dx + (PASO_DIAGONAL - PASO_RECTO) * dy :
		PASO_RECTO * dy + (PASO_DIAGONAL - PASO_RECTO) * dx;
}

static int entre_piezas(const ee_paths *p, int de, int a)
{
	int c = p->centro[de], d = p->centro[a];

	return 1 + estima(c % p->ancho, c / p->ancho, d % p->ancho, d / p->ancho);
}

/* Lo que cuesta de mas pasar por una celda de ese tipo. */
static int recargo(int clase, int tipo)
{
	if (clase == EE_ANDA_ASALTO)
		return tipo >= EE_PASO_MURO ? COSTE_DERRIBO : 0;
	return tipo >= EE_PASO_EDIFICIO ? COSTE_APRETADO : 0;
}

/* Recorrido hacia la pieza `meta` que llega ya hasta `desde`. */
static const campo *campo_hacia(ee_paths *p, int clase, int meta, int desde)
{
	unsigned pasa = pasa_por(p, clase);
	campo *c = NULL;
	int i, k;

	for (i = 0; i < CAMPOS && !c; i++)
		if (p->campos[i].meta == meta && p->campos[i].clase == clase)
			c = &p->campos[i];
	if (!c) {
		for (i = 0; i < CAMPOS; i++)
			if (!c || p->campos[i].meta < 0 || (c->meta >= 0 && p->campos[i].uso < c->uso)) {
				c = &p->campos[i];
				if (c->meta < 0)
					break;
			}
		if (c->caben < p->n_piezas) {
			c->caben = p->caben;
			c->coste = (int32_t *)ee_realloc(c->coste, (size_t)c->caben * sizeof *c->coste);
			c->siguiente = (int32_t *)ee_realloc(c->siguiente,
				(size_t)c->caben * sizeof *c->siguiente);
			c->cerrada = (unsigned char *)ee_realloc(c->cerrada, (size_t)c->caben);
		}
		memset(c->coste, 0xff, (size_t)p->n_piezas * sizeof *c->coste); /* -1 */
		memset(c->cerrada, 0, (size_t)p->n_piezas);
		c->clase = clase;
		c->meta = meta;
		c->cola.n = 0;
		c->coste[meta] = 0;
		c->siguiente[meta] = meta;
		encola(&c->cola, meta, 0);
	}
	c->uso = ++p->n_uso;
	while (!c->cerrada[desde] && c->cola.n) {
		int de = desencola(&c->cola).quien;

		if (c->cerrada[de])
			continue;
		c->cerrada[de] = 1;
		for (k = p->inicio[de]; k < p->inicio[de + 1]; k++) {
			int a = p->vecinas[k], coste;

			if (c->cerrada[a] || !(pasa >> p->tipo[a] & 1u))
				continue;
			coste = c->coste[de] + entre_piezas(p, de, a) + recargo(clase, p->tipo[de]);
			if (c->coste[a] >= 0 && c->coste[a] <= coste)
				continue;
			c->coste[a] = coste;
			c->siguiente[a] = de;
			encola(&c->cola, a, coste);
		}
	}
	return c->cerrada[desde] ? c : NULL;
}

/* Camino por celdas de `salida` a `llegada` sin salir de las piezas selladas. Llena
 * `previa` desde la llegada: siguiendola desde la salida sale en orden. (x0, y0) es la
 * celda de la esquina de la ventana. */
static int busca(ee_paths *p, unsigned pasa, int salida, int llegada, int x0, int y0)
{
	int sx = salida % p->ancho - x0, sy = salida / p->ancho - y0;
	int lx = llegada % p->ancho - x0, ly = llegada / p->ancho - y0, k;
	int fin = sy * VENTANA + sx, inicio = ly * VENTANA + lx;

	if (++p->busqueda == 0) {
		memset(p->marca, 0, sizeof p->marca);
		p->busqueda = 1;
	}
	p->cola.n = 0;
	p->marca[inicio] = p->busqueda;
	p->coste[inicio] = 0;
	p->previa[inicio] = inicio;
	encola(&p->cola, inicio, estima(lx, ly, sx, sy));
	while (p->cola.n > 0) {
		pendiente mejor = desencola(&p->cola);
		int de = mejor.quien, x = de % VENTANA, y = de / VENTANA;

		if (de == fin)
			return 1;
		if (mejor.prioridad > p->coste[de] + estima(x, y, sx, sy))
			continue; /* despues se llego a ella por menos */
		for (k = 0; k < 8; k++) {
			int ox = x + vecina[k][0], oy = y + vecina[k][1], a = oy * VENTANA + ox;
			int coste = p->coste[de] + (k < 4 ? PASO_RECTO : PASO_DIAGONAL), pieza;

			if (ox < 0 || oy < 0 || ox >= VENTANA || oy >= VENTANA ||
				!libre(p, pasa, x0 + ox, y0 + oy) ||
				(k >= 4 && (!libre(p, pasa, x0 + ox, y0 + y) ||
				!libre(p, pasa, x0 + x, y0 + oy))))
				continue;
			if (p->marca[a] == p->busqueda && p->coste[a] <= coste)
				continue;
			pieza = pieza_de(p, (y0 + oy) * p->ancho + x0 + ox);
			if (pieza < 0 || p->sello[pieza] != p->n_sello)
				continue;
			p->marca[a] = p->busqueda;
			p->coste[a] = coste;
			p->previa[a] = de;
			encola(&p->cola, a, coste + estima(ox, oy, sx, sy));
		}
	}
	return 0;
}

int ee_paths_next(ee_paths *p, int clase, int vista, float a0, float b0, float a1, float b1,
		float *a, float *b)
{
	int salida = ee_paths_cell(p, a0, b0), llegada = ee_paths_cell(p, a1, b1), x0, y0, k;
	int pieza, meta, celda, fin, zona = ee_paths_zone(p, clase, salida), exacta;

	if (!zona || zona != ee_paths_zone(p, clase, llegada))
		return 0;
	*a = a1;
	*b = b1;
	if (salida == llegada)
		return 1;
	if (++p->n_sello == 0) {
		memset(p->sello, 0, (size_t)p->caben * sizeof *p->sello);
		p->n_sello = 1;
	}
	pieza = pieza_de(p, salida);
	meta = pieza_de(p, llegada);
	p->sello[pieza] = p->n_sello;
	if (pieza != meta) {
		const campo *c = campo_hacia(p, clase, meta, pieza);

		if (!c)
			return 0;
		for (k = 0; k < PREVISTOS && pieza != meta; k++) {
			pieza = c->siguiente[pieza];
			p->sello[pieza] = p->n_sello;
		}
	}
	exacta = pieza == meta;
	fin = exacta ? llegada : p->centro[pieza];
	x0 = (salida % p->ancho / LADO - PREVISTOS) * LADO;
	y0 = (salida / p->ancho / LADO - PREVISTOS) * LADO;
	if (!busca(p, pasa_por(p, clase), salida, fin, x0, y0))
		return 0;
	/* la celda mas lejana del camino que se ve desde aqui */
	fin = (fin / p->ancho - y0) * VENTANA + fin % p->ancho - x0;
	celda = p->previa[(salida / p->ancho - y0) * VENTANA + salida % p->ancho - x0];
	while (celda != fin) {
		int otra = p->previa[celda];

		*a = (float)(celda % VENTANA + x0) + 0.5f;
		*b = (float)(celda / VENTANA + y0) + 0.5f;
		if (!ee_paths_line(p, vista, a0, b0, (float)(otra % VENTANA + x0) + 0.5f,
			(float)(otra / VENTANA + y0) + 0.5f, NULL))
			return 1;
		celda = otra;
	}
	if (!exacta) {
		*a = (float)(fin % VENTANA + x0) + 0.5f;
		*b = (float)(fin / VENTANA + y0) + 0.5f;
		return 1;
	}
	*a = a1;
	*b = b1;
	return 1;
}

/* Turnos del reloj de ee_paths_length: mas que lo que cuesta el paso mas largo. */
#define TURNOS 16

float ee_paths_length(const ee_paths *p, int clase, int de, int a)
{
	int zona = ee_paths_zone(p, clase, de), casillas = p->ancho * p->ancho, coste, quedan = 1, k;
	int32_t *lleva, *ficha, turno[TURNOS], n = 1;
	unsigned pasa = pasa_por(p, clase);
	float largo = -1.0f;

	if (!zona || ee_paths_zone(p, clase, a) != zona)
		return -1.0f;
	/* una lista de fichas {celda, siguiente} por cada coste. La celda que mejora se apunta otra
	 * vez; la ficha vieja se descarta al salir, porque su coste ya no es el de la celda */
	lleva = (int32_t *)ee_calloc((size_t)casillas, sizeof *lleva); /* coste mas 1 */
	ficha = (int32_t *)ee_calloc((size_t)casillas * 8u + 1u, 2 * sizeof *ficha);
	for (k = 0; k < TURNOS; k++)
		turno[k] = -1;
	ficha[0] = de;
	ficha[1] = -1;
	turno[0] = 0;
	lleva[de] = 1;
	for (coste = 0; quedan > 0 && largo < 0.0f; coste++) {
		int32_t *lista = &turno[coste % TURNOS];

		while (*lista >= 0) {
			int celda = ficha[2 * *lista], x = celda % p->ancho, y = celda / p->ancho;

			*lista = ficha[2 * *lista + 1];
			quedan--;
			if (lleva[celda] != coste + 1)
				continue;
			if (celda == a) {
				largo = (float)coste / (float)PASO_RECTO;
				break;
			}
			for (k = 0; k < 8; k++) {
				int ox = x + vecina[k][0], oy = y + vecina[k][1], otra = oy * p->ancho + ox;
				int nuevo = coste + (k < 4 ? PASO_RECTO : PASO_DIAGONAL);

				if (!libre(p, pasa, ox, oy) || (k >= 4 &&
					(!libre(p, pasa, ox, y) || !libre(p, pasa, x, oy))) ||
					(lleva[otra] && lleva[otra] <= nuevo + 1))
					continue;
				lleva[otra] = nuevo + 1;
				ficha[2 * n] = otra;
				ficha[2 * n + 1] = turno[nuevo % TURNOS];
				turno[nuevo % TURNOS] = n++;
				quedan++;
			}
		}
	}
	free(lleva);
	free(ficha);
	return largo;
}
