/* SPDX-License-Identifier: GPL-3.0-only */
/* Calamidades de los profetas; ver ee/calamidades.h y docs/RELIGION.md. */
#include "ee/calamidades.h"

#include "ee/ee.h"

#include <stdlib.h>
#include <string.h>

#define PASO_MS 100
#define PASO_US (PASO_MS * 1000)
#define CASILLA 2.0f /* lado de las casillas del indice */
#define CASILLAS_MAX 512

/* Para ajustar aqui. [d]: el numero esta en la fila de dbcalamity.dat, aunque lo que
 * significa se deduce de comparar filas y no esta comprobado con el juego. [p]: VALOR PROPIO.
 * El coste (+220), el conjunto (+224), la duracion (+140) y la forma de apuntar (+136) se
 * leen de los datos, salvo donde se dice otra cosa. */
const ee_calamidad_regla ee_calamidades_normal[EE_CAL_TIPOS] = {
	[EE_CAL_TERREMOTO] = {
		.suelo = EE_CAL_TIERRA,
		.radio = 6.0f,                      /* [d] +200 */
		.periodo_ms = 700,                  /* [d] +196 */
		.dano_min = 5, .dano_max = 30,      /* [d] +180 y +184 */
		.acierto = 600,                     /* [p] en el centro quita unos 870 de media */
		.borde = 0.25f                      /* [p] */
	},
	[EE_CAL_HURACAN] = {
		.suelo = EE_CAL_AGUA,
		.radio = 5.0f,                      /* [d] +200 */
		.periodo_ms = 1000,                 /* [d] +184 */
		.dano_min = 100, .dano_max = 100,   /* [d] +180; un rayo, a un barco al azar [p] */
		.acierto = 1000, .borde = 1.0f,
		.velocidad = 1.0f                   /* [p] */
	},
	[EE_CAL_PESTE] = {
		.periodo_ms = 3000,                 /* [d] +184 */
		.dano_min = 6, .dano_max = 6,       /* [d] +180 */
		.acierto = 1000, .borde = 1.0f,
		.contagio = 0.9f, .contagia = 100   /* [d] +100 y +104 */
	},
	[EE_CAL_MALARIA] = {
		.radio = 3.0f,                      /* [p] el grupo que la coge */
		.duracion_ms = 60000,               /* [p] la fila dice 7000 */
		.periodo_ms = 2000,                 /* [d] +188 */
		.dano_min = 5, .dano_max = 5, .porcentaje = 1, /* [p] */
		.vida_minima = 25,                  /* [p] no mata: lo dice el manual */
		.acierto = 1000, .borde = 1.0f
	},
	[EE_CAL_VOLCAN] = {
		.suelo = EE_CAL_TIERRA | EE_CAL_AGUA,
		.radio_min = 2.0f, .radio = 9.0f,   /* [d] +192 y +196; los del objeto 366 */
		.periodo_ms = 300,                  /* [d] +188 */
		.dano_min = 250, .dano_max = 250,   /* [p] el objeto 366 trae 1001 */
		.acierto = 1000,
		.borde = 0.5f                       /* [p] */
	},
	[EE_CAL_FUEGO] = {
		.periodo_ms = 4000,                 /* [d] +192 */
		.dano_min = 50, .dano_max = 65,     /* [d] +184 y +188 */
		.acierto = 1000, .borde = 1.0f,
		.contagio = 4.3f, .contagia = 100,  /* [d] +100 y +104 */
		.de_uno_en_uno = 1                  /* [p] */
	},
	[EE_CAL_ESCUDO] = { .instante = 1 },
	[EE_CAL_PULSO] = {
		.suelo = EE_CAL_TIERRA | EE_CAL_AGUA,
		.radio = 4.0f,                      /* [p] */
		.instante = 1
	},
	/* [p] la fila dice 90 s y 35: un solo Hades tenia siempre a siete u ocho fuera */
	[EE_CAL_SALTO] = { .duracion_ms = 20000, .coste = 60, .instante = 1 },
	[EE_CAL_TELETRANSPORTE] = { .suelo = EE_CAL_TIERRA, .instante = 1 },
	[EE_CAL_RESONADOR] = {
		.suelo = EE_CAL_TIERRA | EE_CAL_AGUA,
		.radio = 3.0f,                      /* [p] */
		.instante = 1
	},
	[EE_CAL_TORMENTA] = {                   /* los numeros del huracan, tambien en los datos */
		.suelo = EE_CAL_TIERRA | EE_CAL_AGUA,
		.radio = 5.0f,                      /* [d] +200 */
		.periodo_ms = 1000,                 /* [d] +184 */
		.dano_min = 100, .dano_max = 100,   /* [d] +180 */
		.acierto = 1000, .borde = 1.0f,
		.velocidad = 1.0f                   /* [p] */
	},
	[EE_CAL_VIRUS] = {
		.duracion_ms = 45000,               /* [p] la fila dice 90000: 1800 de dano a cada robot */
		.periodo_ms = 3000,                 /* [d] +184 */
		.dano_min = 60, .dano_max = 60,     /* [d] +180 */
		.acierto = 1000, .borde = 1.0f,
		.contagio = 1.25f, .contagia = 100  /* [d] +100 y +104 */
	},
	/* [d] +132: hacen lo mismo que el pulso */
	[EE_CAL_GRITO_7] = { .suelo = EE_CAL_TIERRA | EE_CAL_AGUA, .radio = 4.0f, .instante = 1 },
	[EE_CAL_GRITO_8] = { .suelo = EE_CAL_TIERRA | EE_CAL_AGUA, .radio = 4.0f, .instante = 1 },
	[EE_CAL_GRITO_9] = { .suelo = EE_CAL_TIERRA | EE_CAL_AGUA, .radio = 4.0f, .instante = 1 }
};

/* Celdas alrededor de donde cae una bola del volcan: +144 del objeto 366. */
#define VOLCAN_IMPACTO 1.0f

static const int mal_de[EE_CALAMIDADES_MALES] = { EE_CAL_PESTE, EE_CAL_MALARIA, EE_CAL_FUEGO,
	EE_CAL_VIRUS };

/* xorshift32: solo enteros, igual en todas partes. */
static uint32_t azar(ee_calamidades *c)
{
	uint32_t a = c->azar;

	a ^= a << 13;
	a ^= a >> 17;
	a ^= a << 5;
	c->azar = a;
	return a;
}

/* Entero entre los dos, incluidos. */
static int entre(ee_calamidades *c, int menor, int mayor)
{
	return mayor > menor ? menor + (int)(azar(c) % (uint32_t)(mayor - menor + 1)) : menor;
}

static int casillas(float lado)
{
	if (!(lado > CASILLA))
		return 1;
	return lado >= CASILLA * (float)CASILLAS_MAX ? CASILLAS_MAX : (int)(lado / CASILLA) + 1;
}

void ee_calamidades_init(ee_calamidades *c, const ee_religion_db *db,
		const ee_calamidad_regla *reglas, float celda, float ancho, float alto, uint32_t semilla)
{
	memset(c, 0, sizeof *c);
	c->db = db;
	c->reglas = reglas ? reglas : ee_calamidades_normal;
	c->celda = celda;
	c->azar = semilla ? semilla : 0x9E3779B9u; /* con 0 no saldria nunca de 0 */
	c->ancho = casillas(ancho);
	c->alto = casillas(alto);
	c->ancho_mapa = ancho;
	c->alto_mapa = alto;
}

void ee_calamidades_free(ee_calamidades *c)
{
	free(c->males);
	free(c->cabeza);
	free(c->siguiente);
	memset(c, 0, sizeof *c);
}

static int vale_tipo(int tipo)
{
	return tipo >= 0 && tipo < EE_CAL_TIPOS;
}

float ee_calamidades_coste(const ee_calamidades *c, int tipo)
{
	if (!vale_tipo(tipo))
		return 0.0f;
	return c->reglas[tipo].coste > 0 ? (float)c->reglas[tipo].coste :
		(float)c->db->calamidad[tipo].coste;
}

float ee_calamidades_radio(const ee_calamidades *c, int tipo)
{
	return vale_tipo(tipo) ? c->reglas[tipo].radio * c->celda : 0.0f;
}

static int32_t duracion(const ee_calamidades *c, int tipo)
{
	return c->reglas[tipo].duracion_ms > 0 ? c->reglas[tipo].duracion_ms :
		(int32_t)c->db->calamidad[tipo].duracion_ms;
}

float ee_calamidades_dura(const ee_calamidades *c, int tipo)
{
	return vale_tipo(tipo) ? (float)duracion(c, tipo) * 0.001f : 0.0f;
}

static void anota(ee_calamidades *c, int que, int tipo, float x, float y, float de_x, float de_y)
{
	ee_cal_suceso *s = &c->sucesos[c->n_sucesos++ % EE_CALAMIDADES_SUCESOS];

	s->que = que;
	s->tipo = tipo;
	s->x = x;
	s->y = y;
	s->de_x = de_x;
	s->de_y = de_y;
}

/* ---- quien hay cerca ---- */

static int casilla(float v, int cuantas)
{
	if (!(v > 0.0f))
		return 0;
	return v >= (float)cuantas * CASILLA ? cuantas - 1 : (int)(v / CASILLA);
}

static void indexa(ee_calamidades *c, const ee_cal_blanco *b, size_t n)
{
	size_t total = (size_t)c->ancho * (size_t)c->alto, i;

	if (total > c->caben_cabeza) {
		c->cabeza = (int *)ee_realloc(c->cabeza, total * sizeof *c->cabeza);
		c->caben_cabeza = total;
	}
	if (n > c->caben_siguiente) {
		c->siguiente = (int *)ee_realloc(c->siguiente, n * sizeof *c->siguiente);
		c->caben_siguiente = n;
	}
	for (i = 0; i < total; i++)
		c->cabeza[i] = -1;
	/* de atras adelante: en cada casilla quedan por orden */
	for (i = n; i-- > 0;) {
		int *cabeza;

		if (!b[i].presente || !b[i].afecta)
			continue;
		cabeza = &c->cabeza[casilla(b[i].y, c->alto) * c->ancho + casilla(b[i].x, c->ancho)];
		c->siguiente[i] = *cabeza;
		*cabeza = (int)i;
	}
}

/* Recorre a los afectados por `tipo` a menos de `radio`: el que sigue a `*donde`, o -1. */
typedef struct {
	float x, y, radio;
	unsigned bit;
	int x0, x1, y1, cx, cy, i;
} cercanos;

static void empieza(const ee_calamidades *c, cercanos *r, int tipo, float x, float y, float radio)
{
	r->x = x;
	r->y = y;
	r->radio = radio;
	r->bit = 1u << tipo;
	r->x0 = r->cx = casilla(x - radio, c->ancho);
	r->x1 = casilla(x + radio, c->ancho);
	r->cy = casilla(y - radio, c->alto);
	r->y1 = casilla(y + radio, c->alto);
	r->i = c->cabeza[r->cy * c->ancho + r->cx];
}

/* `d2`, si no es NULL, recibe la distancia al cuadrado. */
static int siguiente(const ee_calamidades *c, cercanos *r, const ee_cal_blanco *b, float *d2)
{
	for (;;) {
		while (r->i >= 0) {
			int i = r->i;
			float dx = b[i].x - r->x, dy = b[i].y - r->y, d = dx * dx + dy * dy;

			r->i = c->siguiente[i];
			if (d <= r->radio * r->radio && (b[i].afecta & r->bit) && b[i].presente &&
				b[i].vida > 0.0f) {
				if (d2)
					*d2 = d;
				return i;
			}
		}
		if (++r->cx > r->x1) {
			r->cx = r->x0;
			if (++r->cy > r->y1)
				return -1;
		}
		r->i = c->cabeza[r->cy * c->ancho + r->cx];
	}
}

static int a_salvo(const ee_zonas *z, const ee_cal_blanco *b, int tipo)
{
	return z && tipo < EE_CAL_DE_PROFETA && ee_zonas_calamidad(z, b->x, b->y, b->bandos) >= 0;
}

/* ---- males que lleva cada uno ---- */

static void sitio_males(ee_calamidades *c, size_t n)
{
	size_t caben = c->n_males;

	if (n <= caben)
		return;
	c->males = (ee_cal_mal *)ee_realloc(c->males, n * EE_CALAMIDADES_MALES * sizeof *c->males);
	memset(c->males + caben * EE_CALAMIDADES_MALES, 0,
		(n - caben) * EE_CALAMIDADES_MALES * sizeof *c->males);
	c->n_males = n;
}

static void contagia(ee_calamidades *c, int k, int blanco, int equipo, int32_t dura)
{
	ee_cal_mal *mal = &c->males[(size_t)blanco * EE_CALAMIDADES_MALES + (size_t)k];

	if (mal->resto_ms <= 0) {
		mal->golpe_ms = c->reglas[mal_de[k]].periodo_ms;
		mal->equipo = equipo;
		c->enfermos++;
	}
	if (dura > mal->resto_ms)
		mal->resto_ms = dura;
}

static void cura_mal(ee_calamidades *c, ee_cal_mal *mal)
{
	if (mal->resto_ms > 0)
		c->enfermos--;
	mal->resto_ms = 0;
}

unsigned ee_calamidades_males(const ee_calamidades *c, int blanco)
{
	unsigned lleva = 0;
	int k;

	for (k = 0; k < EE_CALAMIDADES_MALES; k++)
		if (blanco >= 0 && (size_t)blanco < c->n_males &&
			c->males[(size_t)blanco * EE_CALAMIDADES_MALES + (size_t)k].resto_ms > 0)
			lleva |= 1u << mal_de[k];
	return lleva;
}

void ee_calamidades_olvida(ee_calamidades *c, int blanco)
{
	int k;

	for (k = 0; k < EE_CALAMIDADES_MALES; k++)
		if (blanco >= 0 && (size_t)blanco < c->n_males)
			cura_mal(c, &c->males[(size_t)blanco * EE_CALAMIDADES_MALES + (size_t)k]);
}

void ee_calamidades_repone(ee_calamidades *c, size_t n, int blanco, int k, const ee_cal_mal *mal)
{
	ee_cal_mal *suyo;

	sitio_males(c, n);
	suyo = &c->males[(size_t)blanco * EE_CALAMIDADES_MALES + (size_t)k];
	c->enfermos += (size_t)(mal->resto_ms > 0) - (size_t)(suyo->resto_ms > 0);
	*suyo = *mal;
}

/* ---- lanzarlas ---- */

int ee_calamidades_puede(const ee_calamidades *c, const ee_cal_orden *o,
		const ee_cal_blanco *b, size_t n, const ee_zonas *z)
{
	float x = o->x, y = o->y, dx, dy;
	unsigned bandos = 0; /* un sitio solo lo cierran las zonas que valen para todos */

	if (!vale_tipo(o->tipo))
		return EE_LANZA_NO_EXISTE;
	if (c->db->calamidad[o->tipo].apunta == EE_CAL_APUNTA_BLANCO) {
		const ee_cal_blanco *a;

		if (o->blanco < 0 || (size_t)o->blanco >= n)
			return EE_LANZA_BLANCO;
		a = &b[o->blanco];
		if (!a->presente || !(a->vida > 0.0f) || !(a->afecta & (1u << o->tipo)))
			return EE_LANZA_BLANCO;
		x = a->x;
		y = a->y;
		bandos = a->bandos;
	} else {
		if (!(x >= 0.0f && y >= 0.0f && x <= c->ancho_mapa && y <= c->alto_mapa) ||
			!(c->reglas[o->tipo].suelo & o->suelo))
			return EE_LANZA_SUELO;
		if (!c->reglas[o->tipo].instante && c->n_activas >= EE_CALAMIDADES_ACTIVAS)
			return EE_LANZA_DEMASIADAS;
	}
	if (z && o->tipo < EE_CAL_DE_PROFETA && ee_zonas_calamidad(z, x, y, bandos) >= 0)
		return EE_LANZA_PROTEGIDO;
	if (o->poder < ee_calamidades_coste(c, o->tipo))
		return EE_LANZA_SIN_PODER;
	dx = x - o->de_x;
	dy = y - o->de_y;
	return dx * dx + dy * dy <= o->alcance * o->alcance ? EE_LANZA_OK : EE_LANZA_LEJOS;
}

int ee_calamidades_lanza(ee_calamidades *c, const ee_cal_orden *o, const ee_cal_blanco *b,
		size_t n, const ee_zonas *z)
{
	int motivo = ee_calamidades_puede(c, o, b, n, z), k;

	if (motivo != EE_LANZA_OK)
		return motivo;
	c->numero++;
	if (c->reglas[o->tipo].instante) {
		int a_alguien = c->db->calamidad[o->tipo].apunta == EE_CAL_APUNTA_BLANCO;

		anota(c, EE_SUCESO_EMPIEZA, o->tipo, a_alguien ? b[o->blanco].x : o->x,
			a_alguien ? b[o->blanco].y : o->y, o->de_x, o->de_y);
	} else if (c->db->calamidad[o->tipo].apunta == EE_CAL_APUNTA_BLANCO) {
		const ee_cal_blanco *a = &b[o->blanco];

		sitio_males(c, n);
		for (k = 0; k < EE_CALAMIDADES_MALES; k++) {
			if (mal_de[k] != o->tipo)
				continue;
			contagia(c, k, o->blanco, o->equipo, duracion(c, o->tipo));
			if (c->reglas[o->tipo].radio > 0.0f) {
				cercanos r;
				int i;

				indexa(c, b, n);
				empieza(c, &r, o->tipo, a->x, a->y, ee_calamidades_radio(c, o->tipo));
				while ((i = siguiente(c, &r, b, NULL)) >= 0)
					if (!a_salvo(z, &b[i], o->tipo))
						contagia(c, k, i, o->equipo, duracion(c, o->tipo));
			}
		}
		anota(c, EE_SUCESO_EMPIEZA, o->tipo, a->x, a->y, o->de_x, o->de_y);
	} else {
		ee_calamidad *a = &c->activa[c->n_activas++];

		a->tipo = o->tipo;
		a->equipo = o->equipo;
		a->x = a->meta_x = o->x;
		a->y = a->meta_y = o->y;
		a->edad_ms = 0;
		a->dura_ms = duracion(c, o->tipo);
		a->numero = c->numero;
		anota(c, EE_SUCESO_EMPIEZA, o->tipo, o->x, o->y, o->de_x, o->de_y);
	}
	return EE_LANZA_OK;
}

int ee_calamidades_mueve(ee_calamidades *c, uint32_t numero, int equipo, float x, float y)
{
	int i;

	for (i = 0; i < c->n_activas; i++) {
		ee_calamidad *a = &c->activa[i];

		if (a->numero != numero || a->equipo != equipo || !(c->reglas[a->tipo].velocidad > 0.0f))
			continue;
		a->meta_x = x;
		a->meta_y = y;
		return 0;
	}
	return -1;
}

/* ---- lo que hacen ---- */

typedef struct {
	ee_cal_blanco *b;
	size_t n;
	const ee_zonas *z;
	ee_cal_golpe golpea;
	void *datos;
	ee_cal_suelo suelo;
	const void *mapa;
} entorno;

static void golpea(ee_calamidades *c, const entorno *e, int blanco, int tipo, int equipo,
		float parte)
{
	const ee_calamidad_regla *r = &c->reglas[tipo];
	ee_cal_blanco *b = &e->b[blanco];
	float dano = (float)entre(c, r->dano_min, r->dano_max) * parte;
	float queda = b->vida_max * (float)r->vida_minima / 100.0f;

	if (r->porcentaje)
		dano = dano * b->vida_max / 100.0f;
	if (dano > b->vida - queda)
		dano = b->vida - queda;
	if (!(dano > 0.0f))
		return;
	b->vida -= dano;
	if (e->golpea)
		e->golpea(e->datos, blanco, dano, equipo, tipo);
}

/* Todos los que estan a menos de `radio`, con menos dano cuanto mas lejos. El cuadrado de la
 * distancia ahorra raices: la parte baja despacio cerca del centro y deprisa en el borde. */
static void golpea_area(ee_calamidades *c, const entorno *e, const ee_calamidad *a, float x,
		float y, float radio)
{
	const ee_calamidad_regla *r = &c->reglas[a->tipo];
	cercanos cerca;
	float d2;
	int i;

	empieza(c, &cerca, a->tipo, x, y, radio);
	while ((i = siguiente(c, &cerca, e->b, &d2)) >= 0)
		if (!a_salvo(e->z, &e->b[i], a->tipo) && entre(c, 1, 1000) <= r->acierto)
			golpea(c, e, i, a->tipo, a->equipo, 1.0f - (1.0f - r->borde) * d2 / (radio * radio));
}

/* Un barco al azar de los que tiene debajo. */
static void rayo(ee_calamidades *c, const entorno *e, const ee_calamidad *a)
{
	cercanos cerca;
	int i, elegido = -1, vistos = 0;

	empieza(c, &cerca, a->tipo, a->x, a->y, ee_calamidades_radio(c, a->tipo));
	while ((i = siguiente(c, &cerca, e->b, NULL)) >= 0)
		if (!a_salvo(e->z, &e->b[i], a->tipo) && entre(c, 0, vistos++) == 0)
			elegido = i;
	if (elegido < 0)
		return;
	anota(c, EE_SUCESO_RAYO, a->tipo, e->b[elegido].x, e->b[elegido].y, a->x, a->y);
	golpea(c, e, elegido, a->tipo, a->equipo, 1.0f);
}

/* Una bola cae en un punto cualquiera del anillo entre los dos radios. */
static void bola(ee_calamidades *c, const entorno *e, const ee_calamidad *a)
{
	const ee_calamidad_regla *r = &c->reglas[a->tipo];
	int mayor = (int)(r->radio * 1000.0f), menor = (int)(r->radio_min * 1000.0f), dx, dy, d2;
	float x, y;

	do {
		dx = entre(c, -mayor, mayor);
		dy = entre(c, -mayor, mayor);
		d2 = dx * dx + dy * dy;
	} while (d2 > mayor * mayor || d2 < menor * menor);
	x = a->x + (float)dx / 1000.0f * c->celda;
	y = a->y + (float)dy / 1000.0f * c->celda;
	anota(c, EE_SUCESO_BOLA, a->tipo, x, y, a->x, a->y);
	golpea_area(c, e, a, x, y, VOLCAN_IMPACTO * c->celda);
}

/* Se acerca a su meta sin salir de su suelo. Avanza primero por el eje en el que mas le
 * falta: asi no hace falta ninguna raiz. */
static void navega(const ee_calamidades *c, const entorno *e, ee_calamidad *a)
{
	float paso = c->reglas[a->tipo].velocidad * c->celda * (float)PASO_MS / 1000.0f;
	float dx = a->meta_x - a->x, dy = a->meta_y - a->y, lx = dx < 0.0f ? -dx : dx;
	float ly = dy < 0.0f ? -dy : dy, largo = lx > ly ? lx + 0.5f * ly : ly + 0.5f * lx, x, y;

	if (!(largo > 0.0f))
		return;
	if (largo > paso) {
		dx = dx * paso / largo;
		dy = dy * paso / largo;
	}
	x = a->x + dx;
	y = a->y + dy;
	if (!(x >= 0.0f && y >= 0.0f && x <= c->ancho_mapa && y <= c->alto_mapa) ||
		(e->suelo && !(e->suelo(e->mapa, x, y) & c->reglas[a->tipo].suelo))) {
		a->meta_x = a->x;
		a->meta_y = a->y;
		return;
	}
	a->x = x;
	a->y = y;
}

static void paso_activa(ee_calamidades *c, const entorno *e, ee_calamidad *a)
{
	const ee_calamidad_regla *r = &c->reglas[a->tipo];

	a->edad_ms += PASO_MS;
	if (r->velocidad > 0.0f)
		navega(c, e, a);
	if (a->edad_ms % r->periodo_ms)
		return;
	if (a->tipo == EE_CAL_TERREMOTO) {
		anota(c, EE_SUCESO_SACUDIDA, a->tipo, a->x, a->y, a->x, a->y);
		golpea_area(c, e, a, a->x, a->y, ee_calamidades_radio(c, a->tipo));
	} else if (a->tipo == EE_CAL_HURACAN || a->tipo == EE_CAL_TORMENTA) {
		rayo(c, e, a);
	} else {
		bola(c, e, a);
	}
}

static void propaga(ee_calamidades *c, const entorno *e, int k, int blanco, const ee_cal_mal *mal)
{
	const ee_calamidad_regla *r = &c->reglas[mal_de[k]];
	const ee_cal_blanco *a = &e->b[blanco];
	int32_t queda = mal->resto_ms;
	int equipo = mal->equipo, elegido = -1, vistos = 0, i;
	cercanos cerca;

	if (r->de_uno_en_uno && entre(c, 1, 1000) > r->contagia)
		return;
	empieza(c, &cerca, mal_de[k], a->x, a->y, r->contagio * c->celda);
	while ((i = siguiente(c, &cerca, e->b, NULL)) >= 0) {
		if (i == blanco || a_salvo(e->z, &e->b[i], mal_de[k]) ||
			c->males[(size_t)i * EE_CALAMIDADES_MALES + (size_t)k].resto_ms > 0)
			continue;
		if (r->de_uno_en_uno) {
			if (entre(c, 0, vistos++) == 0)
				elegido = i;
		} else if (entre(c, 1, 1000) <= r->contagia) {
			contagia(c, k, i, equipo, queda);
		}
	}
	if (elegido >= 0)
		contagia(c, k, elegido, equipo, queda);
}

static void paso_males(ee_calamidades *c, const entorno *e)
{
	size_t i;
	int k;

	for (i = 0; i < e->n && i < c->n_males && c->enfermos > 0; i++)
		for (k = 0; k < EE_CALAMIDADES_MALES; k++) {
			ee_cal_mal *mal = &c->males[i * EE_CALAMIDADES_MALES + (size_t)k];

			if (mal->resto_ms <= 0)
				continue;
			if (!(e->b[i].vida > 0.0f)) {
				cura_mal(c, mal);
				continue;
			}
			if (mal->resto_ms <= PASO_MS)
				mal->resto_ms = 1; /* aun le toca este paso */
			else
				mal->resto_ms -= PASO_MS;
			mal->golpe_ms -= PASO_MS;
			if (mal->golpe_ms <= 0) {
				mal->golpe_ms += c->reglas[mal_de[k]].periodo_ms;
				/* lo que hereda el contagiado es lo que le queda a este: el brote se
				 * acaba cuando se acabaria la calamidad */
				if (e->b[i].presente && !a_salvo(e->z, &e->b[i], mal_de[k])) {
					if (c->reglas[mal_de[k]].contagio > 0.0f && mal->resto_ms > 1)
						propaga(c, e, k, (int)i, mal);
					golpea(c, e, (int)i, mal_de[k], mal->equipo, 1.0f);
				}
			}
			if (mal->resto_ms <= 1 || !(e->b[i].vida > 0.0f))
				cura_mal(c, mal);
		}
}

void ee_calamidades_paso(ee_calamidades *c, ee_cal_blanco *b, size_t n, const ee_zonas *z,
		float dt, ee_cal_golpe avisa, void *datos, ee_cal_suelo suelo, const void *mapa)
{
	entorno e;
	int i, quedan;

	/* en microsegundos enteros: 1/60 seis veces es un paso, sin errores que se sumen */
	if (dt > 0.0f)
		c->resto_us += dt < 1000.0f ? (int32_t)(dt * 1000000.0f + 0.5f) : 1000000000;
	/* sin nada en marcha no hay nada que contar */
	if (c->n_activas == 0 && c->enfermos == 0) {
		c->resto_us = 0;
		return;
	}
	if (c->resto_us < PASO_US)
		return;
	e.b = b;
	e.n = n;
	e.z = z;
	e.golpea = avisa;
	e.datos = datos;
	e.suelo = suelo;
	e.mapa = mapa;
	sitio_males(c, n);
	indexa(c, b, n);
	while (c->resto_us >= PASO_US) {
		c->resto_us -= PASO_US;
		for (i = quedan = 0; i < c->n_activas; i++) {
			paso_activa(c, &e, &c->activa[i]);
			if (c->activa[i].edad_ms < c->activa[i].dura_ms)
				c->activa[quedan++] = c->activa[i];
		}
		c->n_activas = quedan;
		paso_males(c, &e);
	}
}

/* ---- el profeta ---- */

int ee_profeta_paso(float *espera, int puede, float tarda, float dt)
{
	if (puede == EE_LANZA_LEJOS || puede == EE_LANZA_SIN_PODER) {
		*espera = 0.0f;
		return puede == EE_LANZA_LEJOS ? EE_PROFETA_ACERCATE : EE_PROFETA_ESPERA;
	}
	if (puede != EE_LANZA_OK) {
		*espera = 0.0f;
		return EE_PROFETA_DEJALO;
	}
	*espera += dt;
	return *espera >= tarda ? EE_PROFETA_LANZA : EE_PROFETA_ESPERA;
}
