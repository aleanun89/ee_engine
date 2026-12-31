/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: mapas aleatorios propios. Ver ee/mapgen.h.
 *
 * Se trabaja en el marco del juego (X, Y), donde el mapa es un rombo dentro de un
 * cuadrado de ancho + alto + 1 vertices de lado. El vertice (X, Y) esta en el
 * punto (i, j) = (X + Y - alto - 1, Y - X + alto) de la semirrejilla, y la celda
 * (X, Y) tiene ese vertice en su esquina de menor X e Y, que es tambien donde el
 * .scn guarda su tipo.
 *
 * Las alturas son enteros en 1/1024 de unidad: pasan a float sin redondeo. */
#include "ee/mapgen.h"
#include "ee/salidas.h"

#include "ee/ee.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define UNO 1024            /* una unidad de altura, y el 1 de los pesos */
#define LLANO 600           /* altura de las tierras bajas */
#define ALTURA_INICIO 800   /* y la de los sitios de inicio */
#define FONDO (-4600)       /* lo mas hondo: los .scn del juego llegan a -4,9 */
#define TECHO 8000          /* lo mas alto: llegan a 8,16 */
#define RISCO 620           /* desnivel de una celda desde el que es un risco */
#define CUESTA_CAMINO 180   /* lo que sube el camino entre bases en cada paso */
#define HONDO (-900)        /* desde aqui se pinta el fondo y no la orilla */
#define INTENTOS 8
/* ee_scn_get_object_placements y ee-play admiten 100000 objetos. En los mapas mas
 * grandes, estos topes mandan sobre las densidades. */
#define MAX_OBJETOS 90000
#define MAX_ARBOLES_MAPA 72000
#define MAX_GRUPOS 900      /* de cada recurso: unos 11000 objetos entre todos */
#define MAX_ADORNOS_MAPA 5000
#define MAX_PECES 700
/* Desde aqui los recursos ralean, y se juntan mas cerca de los inicios. */
#define LADO_RALO 512
#define CERCA_DE_INICIO 90  /* celdas de la rejilla */
#define SUBTIPO 300         /* el de los objetos del juego base... */
#define SUBTIPO_EXPANSION 500 /* ...y el de los de la expansion */
#define PASO_RECTO 5
#define PASO_DIAGONAL 7
#define CUBOS 256           /* mas que el paso mas caro de busca_camino */

/* Marcas de una celda. */
#define OCUPADA 1   /* ya tiene un objeto */
#define RESERVADA 2 /* camino entre bases o alrededor de un recurso */
#define INICIO 4    /* llano de una base */
#define SUELO_MINA 8
#define SUELO_BOSQUE 16

static const struct {
	const char *nombre;
	int lado;
	int codigo; /* el de siempre: no se cambia ni se repite */
} tamanos[EE_MAPGEN_TAMANOS] = {
	{ "Diminuto", 80, 0 }, { "Reducido", 112, 1 }, { "Mediano", 152, 2 }, { "Grande", 200, 3 },
	{ "Muy grande", 280, 4 }, { "Enorme", 400, 5 }, { "Colosal", 512, 6 },
	{ "Gigantesco", 1024, 7 }, { "Inmenso", 1280, 11 }, { "Descomunal", 2048, 8 },
	{ "Monumental", 3072, 9 }, { "Inabarcable", 3840, 10 }
};

/* Desde este lado, solo en 64 bits. */
#define LADO_SOLO_64 2048

static const char *const formas[EE_MAPGEN_FORMAS] = {
	"Continente", "Tierras altas", "Islas", "Mar interior", "Llanuras"
};

enum { EN_TIERRA = 0, EN_ORILLA, EN_BAJIO };

#define MAX_MANCHAS 4
#define MAX_ARBOLES 6
#define MAX_ADORNOS 12

/* Tipos de dbterrain.dat y objetos de dbobjects.dat de cada bioma, del juego base
 * salvo en el espacio. Que va con que sale de contar los escenarios de campana
 * (docs/FORMATOS.md, "Mapas aleatorios"); las proporciones son propias. */
typedef struct {
	const char *nombre;
	unsigned char base, bosque, mina, alto;
	unsigned char orilla, hondo;
	unsigned char risco[2];
	struct {
		unsigned char tipo, por_ciento;
	} mancha[MAX_MANCHAS];
	int arboles_por_mil;             /* de las celdas de tierra */
	uint16_t arbol[2][MAX_ARBOLES];  /* dos clases de bosque; 0 = fin */
	struct {
		uint16_t id, donde;
	} adorno[MAX_ADORNOS];
	int espacio; /* de la expansion: vacio en vez de agua */
} bioma;

static const bioma biomas[EE_MAPGEN_BIOMAS] = {
	{ "Templado", 3, 56, 39, 18, 31, 26, { 50, 51 },
		{ { 56, 16 }, { 64, 7 }, { 16, 4 } }, 110,
		{ { 337, 338, 339, 340, 341, 342 }, { 238, 239, 282, 439 } },
		{ { 550, EN_TIERRA }, { 551, EN_TIERRA }, { 554, EN_TIERRA }, { 555, EN_TIERRA },
		{ 582, EN_TIERRA }, { 584, EN_TIERRA }, { 585, EN_TIERRA }, { 564, EN_ORILLA },
		{ 623, EN_ORILLA }, { 560, EN_BAJIO }, { 563, EN_BAJIO } }, 0 },
	{ "Desierto", 19, 52, 39, 18, 31, 26, { 50, 51 },
		{ { 52, 14 }, { 57, 14 }, { 39, 6 } }, 45,
		{ { 353, 354, 355 }, { 356, 357, 358 } },
		{ { 570, EN_TIERRA }, { 571, EN_TIERRA }, { 702, EN_TIERRA }, { 573, EN_TIERRA },
		{ 453, EN_TIERRA }, { 451, EN_TIERRA }, { 452, EN_TIERRA }, { 624, EN_ORILLA },
		{ 457, EN_ORILLA } }, 0 },
	{ "Nieve", 67, 27, 69, 18, 20, 26, { 74, 75 },
		{ { 27, 18 }, { 68, 8 }, { 20, 4 } }, 90,
		{ { 691, 692, 693, 694, 695, 696 }, { 696, 692, 338, 341, 284, 285 } },
		{ { 554, EN_TIERRA }, { 555, EN_TIERRA }, { 583, EN_TIERRA }, { 490, EN_TIERRA },
		{ 488, EN_TIERRA }, { 703, EN_BAJIO }, { 704, EN_BAJIO }, { 705, EN_BAJIO } }, 0 },
	{ "Tropical", 3, 64, 39, 18, 57, 26, { 50, 51 },
		{ { 64, 30 }, { 21, 8 }, { 23, 4 } }, 140,
		{ { 358, 354, 355 }, { 356, 357, 358, 353 } },
		{ { 552, EN_TIERRA }, { 550, EN_TIERRA }, { 551, EN_TIERRA }, { 556, EN_TIERRA },
		{ 555, EN_TIERRA }, { 564, EN_ORILLA }, { 458, EN_ORILLA }, { 456, EN_ORILLA },
		{ 560, EN_BAJIO }, { 561, EN_BAJIO }, { 562, EN_BAJIO } }, 0 },
	{ "Sabana", 56, 56, 39, 18, 31, 26, { 50, 51 },
		{ { 22, 18 }, { 39, 14 }, { 52, 10 }, { 25, 4 } }, 40,
		{ { 238, 439, 239, 285 }, { 284, 283, 285, 439 } },
		{ { 550, EN_TIERRA }, { 551, EN_TIERRA }, { 553, EN_TIERRA }, { 555, EN_TIERRA },
		{ 573, EN_TIERRA }, { 496, EN_TIERRA }, { 621, EN_ORILLA }, { 564, EN_ORILLA },
		{ 561, EN_BAJIO }, { 562, EN_BAJIO } }, 0 },
	{ "Bosque seco", 3, 25, 39, 18, 31, 26, { 50, 51 },
		{ { 56, 16 }, { 25, 14 }, { 39, 5 }, { 16, 3 } }, 120,
		{ { 238, 239, 282, 439 }, { 283, 284, 285, 282 } },
		{ { 554, EN_TIERRA }, { 496, EN_TIERRA }, { 555, EN_TIERRA }, { 553, EN_TIERRA },
		{ 550, EN_TIERRA }, { 583, EN_TIERRA }, { 564, EN_ORILLA }, { 620, EN_ORILLA },
		{ 563, EN_BAJIO } }, 0 },
	{ "Espacio", 82, 87, 88, 90, 82, 79, { 50, 51 },
		{ { 84, 16 }, { 83, 10 }, { 89, 8 } }, 45,
		{ { 763, 763, 763, 774 }, { 775, 774, 763 } },
		{ { 490, EN_TIERRA }, { 488, EN_TIERRA }, { 489, EN_TIERRA }, { 618, EN_TIERRA },
		{ 321, EN_TIERRA }, { 322, EN_TIERRA } }, 1 }
};

enum { PIEDRA = 0, ORO, HIERRO, COMIDA, N_RECURSOS };
static const uint16_t id_recurso[N_RECURSOS] = { 38, 50, 224, 55 };
#define ID_PEZ 315u

typedef struct {
	uint16_t id, x, y;
} objeto;

typedef struct {
	const bioma *bio;
	int ancho, alto, lado, forma;
	int centro;        /* ancho + alto: la celda c refleja a centro - c */
	int radio_inicio;  /* en celdas de la rejilla */
	int n_inicios;
	int inicio[EE_MAPGEN_JUGADORES][2]; /* celda (X, Y) de cada base; con dos, X = Y */
	int bando[EE_MAPGEN_JUGADORES];
	uint32_t semilla;  /* la de este intento: los ruidos salen de ella */
	uint32_t azar;
	int32_t *z;
	unsigned char *tipo, *marca;
	objeto *objetos;
	size_t n_objetos;
	size_t tierra;     /* celdas en seco */
} mapa;

/* ------------------------------------------------------------------ numeros */

static uint32_t mezcla(uint32_t v)
{
	v ^= v >> 16;
	v *= 0x7feb352du;
	v ^= v >> 15;
	v *= 0x846ca68bu;
	v ^= v >> 16;
	return v;
}

/* Entero al azar en 0..n-1. */
static int al_azar(mapa *m, int n)
{
	m->azar += 0x9e3779b9u;
	return (int)(mezcla(m->azar) % (uint32_t)n);
}

static int entre(int v, int menor, int mayor)
{
	return v < menor ? menor : v > mayor ? mayor : v;
}

static int menor_de(int a, int b)
{
	return a < b ? a : b;
}

static int mayor_de(int a, int b)
{
	return a > b ? a : b;
}

static int raiz(int32_t v)
{
	int32_t r = 0, bit = 1 << 28;

	while (bit > v)
		bit >>= 2;
	for (; bit; bit >>= 2) {
		if (v >= r + bit) {
			v -= r + bit;
			r = (r >> 1) + bit;
		} else {
			r >>= 1;
		}
	}
	return (int)r;
}

/* Paso suave de 0 a UNO. */
static int suave(int t)
{
	return (int)(((uint32_t)(t * t) * (uint32_t)(3 * UNO - 2 * t)) >> 20);
}

static int nudo(uint32_t semilla, int x, int y)
{
	return (int)(mezcla(semilla + (uint32_t)x * 0x9e3779b1u + (uint32_t)y * 0x85ebca77u) >> 22);
}

/* Ruido de valores entre 0 y 1023, con un nudo cada `escala` celdas. */
static int ruido_simple(uint32_t semilla, int x, int y, int escala)
{
	int cx = x / escala, cy = y / escala;
	int fx = suave((x % escala) * UNO / escala), fy = suave((y % escala) * UNO / escala);
	int a = nudo(semilla, cx, cy) * (UNO - fx) + nudo(semilla, cx + 1, cy) * fx;
	int b = nudo(semilla, cx, cy + 1) * (UNO - fx) + nudo(semilla, cx + 1, cy + 1) * fx;

	return (a / UNO * (UNO - fy) + b / UNO * fy) / UNO;
}

/* Suma de octavas, tambien entre 0 y 1023 y casi siempre cerca de 512. `campo`
 * separa los ruidos de un mismo mapa. */
static int ruido(const mapa *m, uint32_t campo, int x, int y, int escala, int octavas)
{
	int suma = 0, pesos = 0, k;

	for (k = 0; k < octavas && escala > 1; k++, escala /= 2) {
		int peso = 1 << (octavas - 1 - k);

		suma += peso * ruido_simple(m->semilla + campo * 0x1f123bb5u + (uint32_t)k * 0x5bd1e995u,
			x, y, escala);
		pesos += peso;
	}
	return pesos ? suma / pesos : 512;
}

/* Campos de ruido. */
enum { R_COSTA = 1, R_COLINAS, R_RAMPA, R_LAGOS, R_ISLOTES, R_BOSQUE, R_CLASE, R_MANCHA };

/* ---------------------------------------------------------------- geometria */

static size_t celda(const mapa *m, int x, int y)
{
	return (size_t)y * (size_t)m->lado + (size_t)x;
}

/* 1 si el vertice (x, y) esta en el mapa. */
static int hay_vertice(const mapa *m, int x, int y)
{
	int i = x + y - m->alto - 1, j = y - x + m->alto;

	return i >= 0 && j >= 0 && i <= 2 * m->ancho && j <= 2 * m->alto;
}

/* 1 si la celda (x, y) esta entera en el mapa. */
static int hay_celda(const mapa *m, int x, int y)
{
	int i = x + y - m->alto, j = y - x + m->alto; /* su centro */

	return i >= 1 && j >= 1 && i < 2 * m->ancho && j < 2 * m->alto;
}

/* Menor y mayor altura de las esquinas de una celda que estan en el mapa. */
static void alturas_celda(const mapa *m, int x, int y, int *baja, int *alta)
{
	int k;

	*baja = TECHO + UNO;
	*alta = FONDO - UNO;
	for (k = 0; k < 4; k++) {
		int vx = x + (k & 1), vy = y + (k >> 1), z;

		if (!hay_vertice(m, vx, vy))
			continue;
		z = m->z[celda(m, vx, vy)];
		if (z < *baja)
			*baja = z;
		if (z > *alta)
			*alta = z;
	}
}

/* Distancia de un vertice a un inicio, en medias celdas de la rejilla. */
static int distancia_inicio(const mapa *m, int inicio, int x, int y)
{
	const int *c = m->inicio[inicio];
	int di = x + y - 1 - c[0] - c[1], dj = y - x - (c[1] - c[0]);

	return raiz(di * di + dj * dj);
}

/* La del inicio mas cercano. */
static int distancia_menor(const mapa *m, int x, int y)
{
	int k, menor = distancia_inicio(m, 0, x, y);

	for (k = 1; k < m->n_inicios; k++)
		menor = menor_de(menor, distancia_inicio(m, k, x, y));
	return menor;
}

/* 1 si dos bases son de bandos distintos. */
static int son_rivales(const mapa *m, int a, int b)
{
	return a != b && (!m->bando[a] || m->bando[a] != m->bando[b]);
}

/* 1 si por la celda se puede andar: seca y sin risco. */
static int caminable(const mapa *m, int x, int y)
{
	int baja, alta;

	if (!hay_celda(m, x, y))
		return 0;
	alturas_celda(m, x, y, &baja, &alta);
	return baja >= 0 && alta - baja < RISCO;
}

/* ------------------------------------------------------------------ relieve */

/* Terrazas de las tierras altas: escalones con el borde cortado y, donde lo dice
 * `rampa`, en cuesta suave. */
static int terraza(int n, int rampa)
{
	int t = (n - 400) * UNO / 105, nivel, resto, cortado, mezclado;

	if (t <= 0)
		return 0;
	nivel = t / UNO;
	resto = t % UNO;
	cortado = resto < 700 ? 0 : (resto - 700) * UNO / 324;
	rampa = entre((rampa - 470) * 8, 0, UNO);
	mezclado = (cortado * (UNO - rampa) + resto * rampa) / UNO;
	return nivel * 1500 + mezclado * 1500 / UNO;
}

/* Con mas de dos bases, cada una tiene su isla, que se come el fondo hasta donde se
 * acerca la de un rival. Los del mismo bando pueden compartirla. */
static int altura_islas(const mapa *m, int x, int y, int costa)
{
	int lado = menor_de(m->ancho, m->alto), e = FONDO, a, b, cerca = 0;
	int r[EE_MAPGEN_JUGADORES], hueco = 4 * m->ancho;

	for (a = 0; a < m->n_inicios; a++) {
		r[a] = distancia_inicio(m, a, x, y);
		if (r[a] < r[cerca])
			cerca = a;
	}
	for (b = 0; b < m->n_inicios; b++)
		if (son_rivales(m, cerca, b))
			hueco = menor_de(hueco, r[b] - r[cerca]);
	e = (2 * (m->ancho / 5) - r[cerca]) * 150 + costa * (lado / 8) * 300 / 512;
	return menor_de(e, hueco * 75 - (2 + m->ancho / 80) * 300);
}

/* Altura de un vertice segun la forma del mapa, sin los sitios de inicio. */
static int altura_forma(const mapa *m, int x, int y)
{
	int i = x + y - m->alto - 1, j = y - x + m->alto;
	int lado = menor_de(m->ancho, m->alto);
	int borde = menor_de(menor_de(i, 2 * m->ancho - i), menor_de(j, 2 * m->alto - j));
	/* en los mapas grandes la costa crece con ellos, con mas octavas de detalle */
	int costa = ruido(m, R_COSTA, x, y, entre(lado / 3, 24, mayor_de(90, lado / 5)),
		4 + (lado > 700) + (lado > 1400)) - 512;
	int e = LLANO, colinas, lagos, con_lagos = 1;

	switch (m->forma) {
	case EE_MAPGEN_CONTINENTE: {
		/* mar todo alrededor, a una decima parte del borde, y esquinas redondas */
		int di = i - m->ancho, dj = j - m->alto;

		borde = menor_de(borde, lado * 6 / 5 - raiz(di * di + dj * dj));
		e = borde * 150 - (lado / 10) * 300 + costa * (lado / 4) * 300 / 512;
		break;
	}
	case EE_MAPGEN_ISLAS: {
		/* el estrecho del medio serpentea con la altura del mapa */
		int k, islotes, mitad = i - m->ancho +
			(ruido(m, R_CLASE, 0, j, entre(lado / 2, 30, mayor_de(200, lado / 4)), 2) - 512) * lado / 1100;

		e = FONDO;
		for (k = 0; k < 2 && m->n_inicios == 2; k++) {
			int di = i - (k ? 3 * m->ancho / 2 : m->ancho / 2), dj = (j - m->alto) * 3 / 4;
			int r = raiz(di * di + dj * dj);
			int isla = (2 * (m->ancho / 5) - r) * 150 + costa * (lado / 8) * 300 / 512;

			if (isla > e)
				e = isla;
		}
		if (m->n_inicios > 2) {
			e = altura_islas(m, x, y, costa);
			e = menor_de(e, borde * 150 - 900 - (ruido(m, R_CLASE, x, y, 24, 2) * 4));
			con_lagos = 0;
			break;
		}
		islotes = (ruido(m, R_ISLOTES, x, y, entre(lado / 5, 16, mayor_de(48, lado / 10)), 3) - 640) * 14;
		if (islotes > e)
			e = islotes;
		/* el borde y la franja del medio son siempre mar */
		e = menor_de(e, borde * 150 - 900 - (ruido(m, R_CLASE, x, y, 24, 2) * 4));
		e = menor_de(e, (mitad < 0 ? -mitad : mitad) * 150 - (4 + m->ancho / 40) * 300);
		con_lagos = 0;
		break;
	}
	case EE_MAPGEN_MAR_INTERIOR: {
		int rx = m->ancho / 4 - m->radio_inicio - 4, ry = m->alto * 3 / 10;
		int dx, dy, q;

		if (rx < 6)
			rx = 6;
		dx = (i - m->ancho) * (UNO / 2) / rx;
		dy = (j - m->alto) * (UNO / 2) / ry;
		q = raiz(dx * dx + dy * dy) - UNO;
		e = entre(q, -UNO, 2 * UNO) * rx * 300 / UNO + costa * rx * 180 / 512;
		break;
	}
	default:
		break;
	}
	/* con mas de dos, las bases quedan mas cerca del borde: llevan su tierra */
	if (m->n_inicios > 2 && m->forma != EE_MAPGEN_ISLAS)
		e = mayor_de(e, (3 * m->radio_inicio - distancia_menor(m, x, y)) * 150 +
			costa * m->radio_inicio * 150 / 512);
	e = menor_de(e, LLANO);
	if (con_lagos) {
		/* en el espacio son huecos grandes: sin costa, son el unico vacio */
		int corte = !m->bio->espacio ? 250 : m->forma == EE_MAPGEN_TIERRAS_ALTAS ||
			m->forma == EE_MAPGEN_LLANURAS ? 440 : 330;

		lagos = ruido(m, R_LAGOS, x, y, m->bio->espacio ? 44 : 28, 3);
		if (lagos < corte)
			e = menor_de(e, LLANO - (corte - lagos) * 25);
	}
	if (e <= 0)
		return e < FONDO ? FONDO : e;
	if (m->forma == EE_MAPGEN_TIERRAS_ALTAS) {
		colinas = terraza(ruido(m, R_COLINAS, x, y, 44, 4), ruido(m, R_RAMPA, x, y, 18, 2));
	} else {
		int corte = m->forma == EE_MAPGEN_LLANURAS ? 700 : 610;

		colinas = ruido(m, R_COLINAS, x, y, 30, 3) - corte;
		colinas = colinas > 0 ? colinas * 12 : 0;
	}
	/* cerca del agua, mas bajas */
	return menor_de(e + colinas * e / LLANO, TECHO);
}

static void crea_relieve(mapa *m)
{
	int x, y, k, plano = 2 * m->radio_inicio;
	int falda = m->forma == EE_MAPGEN_TIERRAS_ALTAS ? 28 : 10;
	int32_t *antes = (int32_t *)ee_malloc((size_t)m->lado * (size_t)m->lado * sizeof *antes);

	for (y = 0; y < m->lado; y++)
		for (x = 0; x < m->lado; x++)
			antes[celda(m, x, y)] = hay_vertice(m, x, y) ? altura_forma(m, x, y) : 0;
	/* se suavizan las aristas con los cuatro vecinos */
	for (y = 0; y < m->lado; y++)
		for (x = 0; x < m->lado; x++) {
			static const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
			int z = antes[celda(m, x, y)], suma = 4 * z;

			if (!hay_vertice(m, x, y))
				continue;
			for (k = 0; k < 4; k++)
				suma += hay_vertice(m, x + dx[k], y + dy[k]) ?
					antes[celda(m, x + dx[k], y + dy[k])] : z;
			z = suma / 8;
			/* llano de los inicios, con una falda hasta el terreno */
			for (k = 0; k < m->n_inicios; k++) {
				int r = distancia_inicio(m, k, x, y) - plano;

				if (r < falda) {
					int peso = r <= 0 ? 0 : suave(r * UNO / falda);

					z = (z * peso + ALTURA_INICIO * (UNO - peso)) / UNO;
				}
			}
			m->z[celda(m, x, y)] = z;
		}
	free(antes);
}

/* --------------------------------------------------------- camino por tierra */

static const int vecino[8][2] = {
	{ 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 }, { 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 }
};

/* Camino mas corto entre dos inicios por los vertices, evitando el agua, los
 * riscos y el borde mientras se pueda. Devuelve los vertices, y en *n cuantos. */
static int32_t *busca_camino(const mapa *m, int a, int b, size_t *n)
{
	size_t total = (size_t)m->lado * (size_t)m->lado, k;
	int32_t *coste = (int32_t *)ee_malloc(total * sizeof *coste);
	int32_t *sigue = (int32_t *)ee_malloc(total * sizeof *sigue);
	int32_t *previo = (int32_t *)ee_malloc(total * sizeof *previo);
	unsigned char *desde = (unsigned char *)ee_calloc(total, 1);
	int32_t cubo[CUBOS], salida = (int32_t)celda(m, m->inicio[a][0], m->inicio[a][1]);
	int32_t llegada = (int32_t)celda(m, m->inicio[b][0], m->inicio[b][1]), v, *camino;
	int actual, vacios = 0;

	for (k = 0; k < total; k++)
		coste[k] = INT32_MAX;
	for (k = 0; k < CUBOS; k++)
		cubo[k] = -1;
	coste[salida] = 0;
	sigue[salida] = previo[salida] = -1;
	cubo[0] = salida;
	/* Dijkstra con un cubo por coste: los pasos son enteros pequenos */
	for (actual = 0; vacios < CUBOS && coste[llegada] == INT32_MAX; actual++) {
		vacios++;
		while ((v = cubo[actual % CUBOS]) >= 0) {
			int x = v % m->lado, y = v / m->lado, d;

			vacios = 0;
			cubo[actual % CUBOS] = sigue[v];
			if (sigue[v] >= 0)
				previo[sigue[v]] = -1;
			for (d = 0; d < 8; d++) {
				int ox = x + vecino[d][0], oy = y + vecino[d][1], c, salto;
				int32_t o;

				if (!hay_celda(m, ox, oy) || !hay_celda(m, ox - 1, oy - 1))
					continue;
				o = (int32_t)celda(m, ox, oy);
				salto = m->z[o] - m->z[v];
				c = actual + (d < 4 ? PASO_RECTO : PASO_DIAGONAL);
				if (m->z[o] < 200)
					c += 60;
				if (salto > 400 || salto < -400)
					c += 40;
				if (!hay_celda(m, ox + 4, oy) || !hay_celda(m, ox - 4, oy) ||
					!hay_celda(m, ox, oy + 4) || !hay_celda(m, ox, oy - 4))
					c += 30;
				if (c >= coste[o])
					continue;
				if (coste[o] != INT32_MAX) { /* sale de su cubo */
					if (previo[o] >= 0)
						sigue[previo[o]] = sigue[o];
					else
						cubo[coste[o] % CUBOS] = sigue[o];
					if (sigue[o] >= 0)
						previo[sigue[o]] = previo[o];
				}
				coste[o] = c;
				desde[o] = (unsigned char)d;
				previo[o] = -1;
				sigue[o] = cubo[c % CUBOS];
				if (sigue[o] >= 0)
					previo[sigue[o]] = o;
				cubo[c % CUBOS] = o;
			}
		}
	}
	*n = 0;
	camino = NULL;
	if (coste[llegada] != INT32_MAX) {
		for (k = 1, v = llegada; v != salida; k++)
			v -= vecino[desde[v]][1] * m->lado + vecino[desde[v]][0];
		camino = (int32_t *)ee_malloc(k * sizeof *camino);
		*n = k;
		for (v = llegada; ; v -= vecino[desde[v]][1] * m->lado + vecino[desde[v]][0]) {
			camino[--k] = v;
			if (v == salida)
				break;
		}
	}
	free(coste);
	free(sigue);
	free(previo);
	free(desde);
	return camino;
}

/* Deja andable el camino entre dos bases, vadeando o rebajando lo que haga
 * falta, y lo reserva para que no crezca nada en medio. */
static void abre_camino(mapa *m, int a, int b)
{
	size_t n, k, cabeza = 0, cola = 0, total = (size_t)m->lado * (size_t)m->lado;
	int32_t *camino = busca_camino(m, a, b, &n), *perfil, *cercano, *pila;
	unsigned char *lejos;

	if (!camino)
		return;
	perfil = (int32_t *)ee_malloc(n * sizeof *perfil);
	for (k = 0; k < n; k++)
		perfil[k] = m->z[camino[k]] < 300 ? 300 : m->z[camino[k]];
	/* de los inicios se baja en cuesta: su llano no se toca */
	for (k = 0; k < n; k++) {
		int32_t v = camino[k];
		int e;

		for (e = 0; e < m->n_inicios; e++) {
			int r = distancia_inicio(m, e, v % m->lado, v / m->lado) - 2 * m->radio_inicio;
			int paso = ALTURA_INICIO - CUESTA_CAMINO * (r < 0 ? 0 : r / 2);
			if (perfil[k] < paso)
				perfil[k] = paso;
		}
	}
	for (k = 1; k < n; k++)
		if (perfil[k] > perfil[k - 1] + CUESTA_CAMINO)
			perfil[k] = perfil[k - 1] + CUESTA_CAMINO;
	for (k = n - 1; k-- > 0; )
		if (perfil[k] > perfil[k + 1] + CUESTA_CAMINO)
			perfil[k] = perfil[k + 1] + CUESTA_CAMINO;

	/* punto del camino mas cercano a cada vertice, hasta seis pasos */
	cercano = (int32_t *)ee_malloc(total * sizeof *cercano);
	pila = (int32_t *)ee_malloc(total * sizeof *pila);
	lejos = (unsigned char *)ee_malloc(total);
	memset(lejos, 255, total);
	for (k = 0; k < n; k++) {
		lejos[camino[k]] = 0;
		cercano[camino[k]] = (int32_t)k;
		pila[cola++] = camino[k];
	}
	while (cabeza < cola) {
		int32_t v = pila[cabeza++];
		int x = v % m->lado, y = v / m->lado, d, p = perfil[cercano[v]], z = m->z[v];

		if (lejos[v] > 2) {
			int peso = suave((lejos[v] - 2) * UNO / 5);

			z = (z * peso + p * (UNO - peso)) / UNO;
		} else {
			z = p;
		}
		if (distancia_menor(m, x, y) > 2 * m->radio_inicio)
			m->z[v] = z;
		if (lejos[v] <= 2)
			m->marca[v] |= RESERVADA;
		if (lejos[v] == 6)
			continue;
		for (d = 0; d < 8; d++) {
			int ox = x + vecino[d][0], oy = y + vecino[d][1];
			size_t o;

			if (ox < 0 || oy < 0 || ox >= m->lado || oy >= m->lado || !hay_vertice(m, ox, oy))
				continue;
			o = celda(m, ox, oy);
			if (lejos[o] != 255)
				continue;
			lejos[o] = (unsigned char)(lejos[v] + 1);
			cercano[o] = cercano[v];
			pila[cola++] = (int32_t)o;
		}
	}
	free(camino);
	free(perfil);
	free(cercano);
	free(pila);
	free(lejos);
}

/* Une todas las bases: cada una, con la mas cercana de las que ya lo estan. */
static void abre_caminos(mapa *m)
{
	unsigned char unida[EE_MAPGEN_JUGADORES] = { 1 };
	int van, a, b;

	for (van = 1; van < m->n_inicios; van++) {
		int de = 0, hasta = 0, menor = INT32_MAX;

		for (a = 0; a < m->n_inicios; a++)
			for (b = 0; unida[a] && b < m->n_inicios; b++) {
				int r;

				if (unida[b])
					continue;
				r = distancia_inicio(m, a, m->inicio[b][0], m->inicio[b][1]);
				if (r < menor) {
					menor = r;
					de = a;
					hasta = b;
				}
			}
		abre_camino(m, de, hasta);
		unida[hasta] = 1;
	}
}

/* Marca en `visto` lo que se alcanza andando desde una base. Con `estorban`, los
 * objetos cortan el paso; sin ello se cruza tambien cualquier risco. */
static void recorre(const mapa *m, int base, int estorban, int32_t *pila, unsigned char *visto)
{
	size_t n = 0;

	pila[n++] = (int32_t)celda(m, m->inicio[base][0], m->inicio[base][1]);
	visto[pila[0]] = 1;
	while (n) {
		int32_t v = pila[--n];
		int d;

		for (d = 0; d < (estorban ? 4 : 8); d++) {
			int x = v % m->lado + vecino[d][0], y = v / m->lado + vecino[d][1];
			size_t o;
			int baja, alta;

			if (!hay_celda(m, x, y))
				continue;
			o = celda(m, x, y);
			if (visto[o])
				continue;
			if (estorban && (!caminable(m, x, y) || (m->marca[o] & OCUPADA)))
				continue;
			alturas_celda(m, x, y, &baja, &alta);
			if (alta < 0)
				continue;
			visto[o] = 1;
			pila[n++] = (int32_t)o;
		}
	}
}

/* 1 si las bases estan como promete la forma: unidas todas por tierra o, en las
 * islas, separadas de las de los rivales. */
static int bases_en_regla(const mapa *m)
{
	size_t total = (size_t)m->lado * (size_t)m->lado;
	int32_t *pila = (int32_t *)ee_malloc(total * sizeof *pila);
	unsigned char *visto = (unsigned char *)ee_calloc(total, 1);
	int islas = m->forma == EE_MAPGEN_ISLAS, a, b, bien = 1;

	for (a = 0; bien && a < (islas ? m->n_inicios - 1 : 1); a++) {
		if (a)
			memset(visto, 0, total);
		recorre(m, a, !islas, pila, visto);
		for (b = a + 1; b < m->n_inicios; b++) {
			int llega = visto[celda(m, m->inicio[b][0], m->inicio[b][1])];

			if (islas ? llega && son_rivales(m, a, b) : !llega)
				bien = 0;
		}
	}
	free(pila);
	free(visto);
	return bien;
}

/* ------------------------------------------------------------------ objetos */

static void pon_objeto(mapa *m, uint32_t id, int x, int y)
{
	objeto *o;

	if (m->n_objetos == MAX_OBJETOS)
		return;
	/* los recursos de dos bases vecinas pueden tocarse */
	if (m->n_inicios > 2 && (m->marca[celda(m, x, y)] & OCUPADA))
		return;
	o = &m->objetos[m->n_objetos++];
	o->id = (uint16_t)id;
	o->x = (uint16_t)x;
	o->y = (uint16_t)y;
	m->marca[celda(m, x, y)] |= OCUPADA;
}

static int clase_de_bosque(const mapa *m, int x, int y)
{
	return ruido(m, R_CLASE, x, y, 36, 2) > 512;
}

static void pon_arbol(mapa *m, int clase, int x, int y)
{
	int n = 0;

	while (n < MAX_ARBOLES && m->bio->arbol[clase][n])
		n++;
	pon_objeto(m, m->bio->arbol[clase][al_azar(m, n)], x, y);
	m->marca[celda(m, x, y)] |= SUELO_BOSQUE;
}

/* Celdas de cada grupo, respecto a su centro. */
static const signed char grupo_mina[3][2] = { { 0, 0 }, { 1, 1 }, { -1, 1 } };
static const signed char grupo_comida[6][2] = {
	{ 0, 0 }, { 2, 0 }, { 0, 2 }, { -2, 1 }, { 1, -2 }, { -1, -2 }
};

/* Un grupo de recursos; con `reflejo` va girado media vuelta. */
static void pon_grupo(mapa *m, int recurso, int x, int y, int cuantos, int reflejo)
{
	const signed char (*g)[2] = recurso == COMIDA ? grupo_comida : grupo_mina;
	int k, dx, dy;

	for (k = 0; k < cuantos; k++)
		pon_objeto(m, id_recurso[recurso], x + (reflejo ? -g[k][0] : g[k][0]),
			y + (reflejo ? -g[k][1] : g[k][1]));
	for (dy = -3; dy <= 3; dy++)
		for (dx = -3; dx <= 3; dx++) {
			if (!hay_celda(m, x + dx, y + dy))
				continue;
			m->marca[celda(m, x + dx, y + dy)] |= RESERVADA;
			if (recurso != COMIDA && dx * dx + dy * dy <= 5)
				m->marca[celda(m, x + dx, y + dy)] |= SUELO_MINA;
		}
}

/* Recursos de los inicios: los mismos, girados media vuelta en una de cada dos. Seis
 * grupos cada 60 grados, con el reparto y el giro al azar. */
static void recursos_de_inicio(mapa *m)
{
	/* 1024 * coseno de 0, 15, 30... 90 grados */
	static const int cosenos[7] = { 1024, 989, 887, 724, 512, 265, 0 };
	int orden[6] = { PIEDRA, ORO, HIERRO, COMIDA, 4, 5 }, giro = al_azar(m, 4), k, lado;

	for (k = 5; k > 0; k--) {
		int otro = al_azar(m, k + 1), t = orden[k];

		orden[k] = orden[otro];
		orden[otro] = t;
	}
	for (k = 0; k < 6; k++) {
		int rumbo = giro + 4 * k, que = orden[k], cuadrante = rumbo / 6, a = rumbo % 6;
		int lejos = que == COMIDA ? 8 : que < 4 ? 10 : 12, clase = 0, t, dx, dy, i;
		int c = cosenos[a], s = cosenos[6 - a];
		int corona[24][2], n_corona = 0;

		for (i = 0; i < cuadrante; i++) {
			t = c;
			c = -s;
			s = t;
		}
		dx = c * lejos / UNO;
		dy = s * lejos / UNO;
		if (que >= 4) { /* arboleda: 14 de las 24 celdas alrededor de su centro */
			clase = al_azar(m, 2);
			for (i = 0; i < 25; i++) {
				if (i == 12)
					continue;
				corona[n_corona][0] = i % 5 - 2;
				corona[n_corona++][1] = i / 5 - 2;
			}
			for (i = 0; i < 14; i++) {
				int otro = i + al_azar(m, 24 - i);

				for (t = 0; t < 2; t++) {
					int v = corona[i][t];

					corona[i][t] = corona[otro][t];
					corona[otro][t] = v;
				}
			}
		}
		for (lado = 0; lado < m->n_inicios; lado++) {
			int signo = lado & 1 ? -1 : 1;
			int x = m->inicio[lado][0] + signo * dx, y = m->inicio[lado][1] + signo * dy;

			if (que < 4)
				pon_grupo(m, que, x, y, que == COMIDA ? 6 : 2, lado & 1);
			else
				for (i = 0; i < 14; i++)
					pon_arbol(m, clase, x + signo * corona[i][0], y + signo * corona[i][1]);
		}
	}
}

/* 1 si cabe un grupo de recursos: llano, en seco y sin nada cerca. */
static int cabe_grupo(const mapa *m, int x, int y)
{
	int dx, dy, baja = TECHO, alta = FONDO;

	for (dy = -3; dy <= 3; dy++)
		for (dx = -3; dx <= 3; dx++) {
			int b, a;

			if (x + dx < 0 || y + dy < 0 || !hay_celda(m, x + dx, y + dy) ||
				(m->marca[celda(m, x + dx, y + dy)] & (OCUPADA | RESERVADA | INICIO)))
				return 0;
			alturas_celda(m, x + dx, y + dy, &b, &a);
			if (b < baja)
				baja = b;
			if (a > alta)
				alta = a;
			if (a - b > 300)
				return 0;
		}
	return baja >= 150 && alta - baja <= 1200;
}

/* Recursos por el resto del mapa, de dos en dos: cada grupo busca su reflejo al
 * otro lado para que ningun equipo salga ganando. */
static void recursos_repartidos(mapa *m)
{
	/* celdas de tierra por cada grupo */
	static const int cada[N_RECURSOS] = { 4400, 3800, 3800, 3400 };
	int recurso;

	for (recurso = 0; recurso < N_RECURSOS; recurso++) {
		int faltan = menor_de((int)(m->tierra / (size_t)cada[recurso]) + 2, MAX_GRUPOS);
		int cerca = m->ancho > LADO_RALO ? 12 * m->n_inicios : 0, intento, limite = 4000 + 4 * faltan;

		for (intento = 0; faltan > 0 && intento < limite; intento++) {
			int x = al_azar(m, m->lado), y = al_azar(m, m->lado);
			int cuantos = recurso == COMIDA ? 4 + al_azar(m, 3) : 1 + al_azar(m, 3);

			if (cerca > 0 && intento < 600) {
				/* con dos basta uno, que el otro tiene los reflejos */
				const int *base = m->inicio[m->n_inicios > 2 ? intento % m->n_inicios : 0];

				/* +-1,4 celdas del juego por cada una de la rejilla */
				x = base[0] + al_azar(m, 2 * CERCA_DE_INICIO) - CERCA_DE_INICIO;
				y = base[1] + al_azar(m, 2 * CERCA_DE_INICIO) - CERCA_DE_INICIO;
			}
			if (!cabe_grupo(m, x, y))
				continue;
			/* si el reflejo no cabe, mejor otro sitio; al final vale cualquiera */
			if (!cabe_grupo(m, m->centro - x, m->centro - y) && intento < limite * 5 / 8)
				continue;
			pon_grupo(m, recurso, x, y, cuantos, 0);
			faltan--;
			cerca--;
			if (cabe_grupo(m, m->centro - x, m->centro - y)) {
				pon_grupo(m, recurso, m->centro - x, m->centro - y, cuantos, 1);
				faltan--;
			}
		}
	}
}

/* Corte del ruido que deja por encima `quiero` elementos. */
static int corte_de(const size_t cuenta[UNO], size_t quiero)
{
	size_t suma = 0;
	int k;

	for (k = UNO - 1; k > 0; k--) {
		suma += cuenta[k];
		if (suma >= quiero)
			break;
	}
	return k;
}

static int cabe_arbol(const mapa *m, int x, int y)
{
	int baja, alta;

	if (!hay_celda(m, x, y) ||
		(m->marca[celda(m, x, y)] & (OCUPADA | RESERVADA | INICIO)))
		return 0;
	alturas_celda(m, x, y, &baja, &alta);
	return baja >= 100 && alta - baja < RISCO;
}

static void planta_bosques(mapa *m)
{
	size_t cuenta[2][UNO], sitios[2] = { 0, 0 }, arboles;
	int16_t *campo = (int16_t *)ee_malloc((size_t)m->lado * (size_t)m->lado * sizeof *campo);
	/* manchas mayores en los mapas grandes, donde hay menos bosque por celda */
	int x, y, k, corte[2], sueltos, escala = entre(m->ancho / 26, 20, 60);

	memset(cuenta, 0, sizeof cuenta);
	for (y = 0; y < m->lado; y++)
		for (x = 0; x < m->lado; x++) {
			int v = -1;

			if (cabe_arbol(m, x, y)) {
				v = ruido(m, R_BOSQUE, x, y, escala, 3);
				if (m->ancho > LADO_RALO) {
					int r = distancia_menor(m, x, y);

					/* hasta 200 mas junto a los inicios: ahi el bosque es el normal */
					if (r < 2 * CERCA_DE_INICIO)
						v = menor_de(v + menor_de(200, 2 * CERCA_DE_INICIO - r), UNO - 1);
				}
				k = x + y > m->centro;
				cuenta[k][v]++;
				sitios[k]++;
			}
			campo[celda(m, x, y)] = (int16_t)v;
		}
	arboles = m->tierra / 1000 * (size_t)m->bio->arboles_por_mil;
	if (arboles > MAX_ARBOLES_MAPA)
		arboles = MAX_ARBOLES_MAPA;
	/* se planta algo mas de la mitad de las celdas de un bosque */
	/* cada equipo tiene en su mitad la misma madera: el corte pasa de uno a otro
	 * poco a poco por el centro */
	for (k = 0; k < 2; k++)
		corte[k] = corte_de(cuenta[k], (size_t)menor_de((int)(arboles * 50 / 55),
			(int)(sitios[k] * 6 / 10)));
	for (y = 0; y < m->lado; y++)
		for (x = 0; x < m->lado; x++) {
			int peso = entre((x + y - m->centro) * 2 + m->ancho / 2, 0, m->ancho);

			if (campo[celda(m, x, y)] < 0 || campo[celda(m, x, y)] <
				(corte[0] * (m->ancho - peso) + corte[1] * peso) / m->ancho)
				continue;
			m->marca[celda(m, x, y)] |= SUELO_BOSQUE;
			if (al_azar(m, 100) < 55)
				pon_arbol(m, clase_de_bosque(m, x, y), x, y);
		}
	free(campo);
	for (sueltos = (int)(arboles / 25); sueltos > 0; sueltos--) {
		x = al_azar(m, m->lado);
		y = al_azar(m, m->lado);
		if (cabe_arbol(m, x, y))
			pon_objeto(m, m->bio->arbol[clase_de_bosque(m, x, y)][al_azar(m, 3)], x, y);
	}
}

static void pon_adornos(mapa *m)
{
	int n = 0, faltan = menor_de((int)(m->tierra / 70), MAX_ADORNOS_MAPA), peces, k;

	while (n < MAX_ADORNOS && m->bio->adorno[n].id)
		n++;
	for (; faltan > 0; faltan--) {
		int x = al_azar(m, m->lado), y = al_azar(m, m->lado), baja, alta, cual, donde;

		if (!hay_celda(m, x, y) || (m->marca[celda(m, x, y)] & (OCUPADA | RESERVADA | INICIO)))
			continue;
		alturas_celda(m, x, y, &baja, &alta);
		if (alta - baja > 500)
			continue;
		donde = baja >= 350 ? EN_TIERRA : baja >= 0 ? EN_ORILLA :
			alta < -80 && baja > -1100 ? EN_BAJIO : -1;
		cual = al_azar(m, n);
		for (k = 0; k < n && m->bio->adorno[cual].donde != donde; k++)
			cual = (cual + 1) % n;
		if (m->bio->adorno[cual].donde == donde)
			pon_objeto(m, m->bio->adorno[cual].id, x, y);
	}
	if (m->bio->espacio)
		return;
	/* bancos de peces en lo hondo */
	peces = menor_de(m->ancho * m->alto / 1500, MAX_PECES);
	for (k = 0; k < 40 * peces && peces > 0; k++) {
		int x = al_azar(m, m->lado), y = al_azar(m, m->lado), baja, alta;

		if (!hay_celda(m, x, y) || (m->marca[celda(m, x, y)] & (OCUPADA | RESERVADA)))
			continue;
		alturas_celda(m, x, y, &baja, &alta);
		if (alta > HONDO)
			continue;
		pon_objeto(m, ID_PEZ, x, y);
		peces--;
	}
}

/* ------------------------------------------------------------------- suelos */

/* 1 si algun vertice a un paso de la celda esta bajo el agua. */
static int junto_al_agua(const mapa *m, int x, int y)
{
	int vx, vy;

	for (vy = y - 1; vy <= y + 2; vy++)
		for (vx = x - 1; vx <= x + 2; vx++)
			if (vx >= 0 && vy >= 0 && vx < m->lado && vy < m->lado &&
				hay_vertice(m, vx, vy) && m->z[celda(m, vx, vy)] < 0)
				return 1;
	return 0;
}

/* 1 si la celda o alguna de sus ocho vecinas lleva la marca. */
static int marca_cerca(const mapa *m, int x, int y, int marca)
{
	int cx, cy;

	for (cy = y - 1; cy <= y + 1; cy++)
		for (cx = x - 1; cx <= x + 1; cx++)
			if (cx >= 0 && cy >= 0 && cx < m->lado && cy < m->lado &&
				(m->marca[celda(m, cx, cy)] & marca))
				return 1;
	return 0;
}

static void pinta_suelos(mapa *m)
{
	const bioma *b = m->bio;
	size_t cuenta[UNO];
	int corte[MAX_MANCHAS], k, x, y;

	/* las manchas se cortan para que ocupen su parte de la tierra */
	for (k = 0; k < MAX_MANCHAS && b->mancha[k].por_ciento; k++) {
		size_t total = 0;

		memset(cuenta, 0, sizeof cuenta);
		/* una de cada nueve celdas basta para el corte */
		for (y = 0; y < m->lado; y += 3)
			for (x = 0; x < m->lado; x += 3)
				if (hay_vertice(m, x, y)) {
					cuenta[ruido(m, R_MANCHA + (uint32_t)k, x, y, 16, 3)]++;
					total++;
				}
		corte[k] = corte_de(cuenta, total * b->mancha[k].por_ciento / 100);
	}
	for (y = 0; y < m->lado; y++)
		for (x = 0; x < m->lado; x++) {
			int baja, alta, tipo = b->base;

			if (!hay_vertice(m, x, y))
				continue;
			alturas_celda(m, x, y, &baja, &alta);
			if (b->espacio && m->z[celda(m, x, y)] < 0) {
				/* el vacio va con su vertice, como en los escenarios */
				tipo = b->hondo;
			} else if (!b->espacio && baja < HONDO) {
				tipo = b->hondo;
			} else if (junto_al_agua(m, x, y)) {
				tipo = b->orilla;
			} else if (alta - baja >= RISCO) {
				/* los dos dibujos de risco, por tramos */
				tipo = b->risco[ruido(m, R_RAMPA, x, y, 12, 1) > 700 ? 0 : 1];
			} else if (m->marca[celda(m, x, y)] & SUELO_MINA) {
				tipo = b->mina;
			} else if (marca_cerca(m, x, y, SUELO_BOSQUE)) {
				tipo = b->bosque;
			} else if (alta > 5200) {
				tipo = b->alto;
			} else {
				for (k = 0; k < MAX_MANCHAS && b->mancha[k].por_ciento; k++)
					if (ruido(m, R_MANCHA + (uint32_t)k, x, y, 16, 3) >= corte[k]) {
						tipo = b->mancha[k].tipo;
						break;
					}
			}
			m->tipo[celda(m, x, y)] = (unsigned char)tipo;
		}
}

/* ------------------------------------------------------------------ bloques */

static void pon_u16(unsigned char *p, uint32_t v)
{
	p[0] = (unsigned char)v;
	p[1] = (unsigned char)(v >> 8);
}

static void pon_u32(unsigned char *p, uint32_t v)
{
	pon_u16(p, v);
	pon_u16(p + 2, v >> 16);
}

static void pon_f32(unsigned char *p, float f)
{
	uint32_t v;

	memcpy(&v, &f, sizeof v);
	pon_u32(p, v);
}

/* Estado de un vertice: el bit 0 si esta hundido en el agua, o el 7 si da al espacio,
 * y entonces un bit por cada celda de las que lo tocan con alguna esquina en tierra. */
static unsigned bits_de_agua(const mapa *m, int x, int y)
{
	static const int cx[4] = { -1, -1, 0, 0 }, cy[4] = { -1, 0, 0, -1 };
	unsigned bits = m->bio->espacio ? 0x80u : 1u;
	int k, baja, alta;

	if (m->z[celda(m, x, y)] >= 0)
		return 0;
	for (k = 0; k < 4; k++) {
		alturas_celda(m, x + cx[k], y + cy[k], &baja, &alta);
		if (alta >= 0)
			bits |= 2u << k;
	}
	return bits;
}

static void monta_terreno(const mapa *m, ee_scn_block *bloque)
{
	size_t n = 2 * (size_t)m->ancho * (size_t)m->alto + (size_t)m->ancho + (size_t)m->alto;
	size_t capa2 = 12 + n * EE_SCN_RECORD, k = 0;
	unsigned char *d;
	int x, y;

	/* el lector pide sitio para un valor de mas detras de los tipos */
	bloque->size = capa2 + 8 + (n + 1) * 2;
	bloque->data = d = (unsigned char *)ee_calloc(bloque->size, 1);
	pon_u32(d, (uint32_t)m->ancho);
	pon_u32(d + 4, (uint32_t)m->alto);
	pon_u32(d + 8, 17);
	pon_u32(d + capa2, (uint32_t)m->ancho);
	pon_u32(d + capa2 + 4, (uint32_t)m->alto);
	/* las dos capas van por filas del rombo: Y y, dentro de ella, X */
	for (y = 0; y < m->lado; y++)
		for (x = 0; x < m->lado; x++) {
			size_t c = celda(m, x, y);

			if (!hay_vertice(m, x, y))
				continue;
			/* el espacio esta a la altura 0 */
			pon_f32(d + 12 + k * EE_SCN_RECORD, m->bio->espacio && m->z[c] < 0 ? 0.0f :
				(float)m->z[c] / (float)UNO);
			pon_u16(d + capa2 + 8 + k * 2, m->tipo[c] | (bits_de_agua(m, x, y) << 8));
			k++;
		}
}

#define FILA 77
#define ELEMENTO 37
#define COLA_JUGADOR 64

static unsigned char *pon_tabla(unsigned char *p, const unsigned char *usado, uint32_t n)
{
	uint32_t id;
	int k;

	pon_u32(p, n);
	pon_u32(p + 4, 16);
	p += 8;
	for (id = 1; id < 1024; id++) {
		if (!usado[id])
			continue;
		pon_u32(p, id);
		pon_u32(p + 4, 1);
		for (k = 0; k < 16; k++)
			pon_u32(p + 9 + 4 * k, 1);
		p += FILA;
	}
	return p;
}

static void monta_mundo(const mapa *m, ee_scn_block *bloque)
{
	unsigned char usado[1024] = { 0 }, *d, *p;
	uint32_t n = 0;
	size_t k;
	int j;

	for (k = 0; k < m->n_objetos; k++)
		if (!usado[m->objetos[k].id]) {
			usado[m->objetos[k].id] = 1;
			n++;
		}
	bloque->size = 0x40 + n * FILA + 60 + m->n_objetos * ELEMENTO + 13 +
		(size_t)m->n_inicios * (8 + (size_t)n * FILA + COLA_JUGADOR);
	bloque->data = d = (unsigned char *)ee_calloc(bloque->size, 1);
	pon_u32(d, 17);
	pon_u32(d + 4, (uint32_t)m->n_inicios);
	pon_u32(d + 8, 1);
	p = pon_tabla(d + 0x38, usado, n);
	pon_u32(p + 2, (uint32_t)m->n_objetos);
	for (j = 0; j < 3; j++)
		pon_f32(p + 10 + 4 * j, 1.0f);
	pon_u32(p + 22, 6);
	memcpy(p + 26, "World", 5);
	p += 60;
	for (k = 0; k < m->n_objetos; k++, p += ELEMENTO) {
		pon_u32(p, 0x301);
		pon_u32(p + 4, 0x80000000u);
		p[8] = 0x3f;
		pon_u32(p + 9, m->bio->espacio ? SUBTIPO_EXPANSION : SUBTIPO);
		pon_u32(p + 17, m->objetos[k].id);
		pon_u16(p + 21, 1);
		pon_u32(p + 23, m->objetos[k].x);
		pon_u32(p + 27, m->objetos[k].y);
	}
	/* detras de cada objeto tiene que empezar otro elemento: este cierra */
	pon_u32(p, 1);
	pon_u32(p + 4, 0x80000000u);
	p[8] = 0x3f;
	p += 13;
	for (j = 0; j < m->n_inicios; j++) {
		char nombre[24];

		p = pon_tabla(p, usado, n);
		snprintf(nombre, sizeof nombre, "Jugador %d", j + 1);
		pon_u32(p + 0x16, (uint32_t)strlen(nombre) + 1);
		memcpy(p + 0x1a, nombre, strlen(nombre));
		p += COLA_JUGADOR;
	}
}

/* ------------------------------------------------------------------ interfaz */

/* Un intento de mapa. 0 si cumple lo prometido en la cabecera. */
static int intenta(mapa *m)
{
	size_t total = (size_t)m->lado * (size_t)m->lado;
	int x, y, k;

	memset(m->z, 0, total * sizeof *m->z);
	memset(m->tipo, 0, total);
	memset(m->marca, 0, total);
	m->n_objetos = 0;
	m->tierra = 0;
	crea_relieve(m);
	if (m->forma != EE_MAPGEN_ISLAS)
		abre_caminos(m);
	for (y = 0; y < m->lado; y++)
		for (x = 0; x < m->lado; x++) {
			int baja, alta;

			if (!hay_celda(m, x, y))
				continue;
			alturas_celda(m, x, y, &baja, &alta);
			m->tierra += baja >= 0;
			for (k = 0; k < m->n_inicios; k++) {
				const int *c = m->inicio[k];
				int di = x + y - c[0] - c[1], dj = y - x - (c[1] - c[0]);

				if (di * di + dj * dj <= 4 * m->radio_inicio * m->radio_inicio)
					m->marca[celda(m, x, y)] |= INICIO;
			}
		}
	recursos_de_inicio(m);
	recursos_repartidos(m);
	planta_bosques(m);
	pon_adornos(m);
	pinta_suelos(m);
	return bases_en_regla(m) ? 0 : -1;
}

static int radio_de(int lado)
{
	return menor_de(12 + (lado - 80) / 24, 30);
}

/* Celdas del juego entre las dos salidas mas juntas, en el peor de los giros. */
static float hueco_menor(int lado, const int *bando, int n)
{
	float salida[EE_MAPGEN_JUGADORES][2], menor = 1.0e30f;
	unsigned giro;
	int a, b;

	for (giro = 0; giro < 64; giro++) {
		if (ee_salidas((float)lado, (float)lado, bando, n, giro, salida) != 0)
			return 0.0f;
		for (a = 0; a < n; a++)
			for (b = 0; b < a; b++) {
				float dx = salida[a][0] - salida[b][0], dy = salida[a][1] - salida[b][1];

				if (dx * dx + dy * dy < menor)
					menor = dx * dx + dy * dy;
			}
	}
	return menor;
}

int ee_mapgen_caben(int tamano, int forma)
{
	/* dos bandos es lo que mas junta a los aliados: que no se pisen los recursos */
	static const int aliados[EE_MAPGEN_JUGADORES] = { 1, 1, 1, 1, 2, 2, 2, 2 };
	int lado = ee_mapgen_lado(tamano), n;
	/* entre rivales caben los dos llanos y, en las islas, tambien el mar */
	float rival = (float)(2 * radio_de(lado) + (forma == EE_MAPGEN_ISLAS ? 14 + lado / 40 : 0));
	float aliado = 20.0f;

	if (!lado)
		return 0;
	for (n = EE_MAPGEN_JUGADORES; n > 2; n--)
		if (hueco_menor(lado, NULL, n) >= rival * rival &&
			hueco_menor(lado, aliados + (EE_MAPGEN_JUGADORES - n) / 2, n) >= aliado * aliado)
			return n;
	return 2;
}

/* Donde va cada base: lo mismo que reparte la partida. */
static int pon_inicios(mapa *m, const ee_mapgen_config *config)
{
	float salida[EE_MAPGEN_JUGADORES][2];
	int k;

	m->n_inicios = config->jugadores ? config->jugadores : 2;
	if (m->n_inicios < 2 || m->n_inicios > ee_mapgen_caben(config->tamano, config->forma))
		return -1;
	if (m->n_inicios == 2) {
		m->inicio[0][0] = m->inicio[0][1] = (m->ancho / 2 + m->alto) / 2;
		m->inicio[1][0] = m->inicio[1][1] = m->centro - m->inicio[0][0];
		return 0;
	}
	for (k = 0; k < m->n_inicios; k++)
		m->bando[k] = config->bando[k];
	if (ee_salidas((float)m->ancho, (float)m->alto, m->bando, m->n_inicios, config->semilla,
		salida) != 0)
		return -1;
	for (k = 0; k < m->n_inicios; k++) {
		int x = (int)salida[k][0], y = (int)salida[k][1];

		m->inicio[k][0] = x - y + m->alto;
		m->inicio[k][1] = x + y;
	}
	return 0;
}

int ee_mapgen_crea(const ee_mapgen_config *config, ee_scn *salida)
{
	mapa m;
	size_t total;
	int intento, rc = -1;

	if (!config || !salida || !ee_mapgen_lado(config->tamano) || config->bioma < 0 ||
		config->bioma >= EE_MAPGEN_BIOMAS || config->forma < 0 ||
		config->forma >= EE_MAPGEN_FORMAS)
		return -1;
	memset(salida, 0, sizeof *salida);
	memset(&m, 0, sizeof m);
	m.bio = &biomas[config->bioma];
	m.forma = config->forma;
	m.ancho = m.alto = ee_mapgen_lado(config->tamano);
	m.centro = m.ancho + m.alto;
	m.lado = m.centro + 1;
	m.radio_inicio = radio_de(m.ancho);
	if (pon_inicios(&m, config) != 0)
		return -1;
	total = (size_t)m.lado * (size_t)m.lado;
	m.z = (int32_t *)ee_malloc(total * sizeof *m.z);
	m.tipo = (unsigned char *)ee_malloc(total);
	m.marca = (unsigned char *)ee_malloc(total);
	m.objetos = (objeto *)ee_malloc(MAX_OBJETOS * sizeof *m.objetos);
	for (intento = 0; intento < INTENTOS && rc != 0; intento++) {
		/* el bioma no entra: con la misma semilla sale la misma costa (salvo en el
		 * espacio, que tiene otros huecos) */
		m.semilla = mezcla(config->semilla ^ mezcla((uint32_t)(tamanos[config->tamano].codigo * 64 +
			config->forma) + (uint32_t)intento * 0x9e3779b9u));
		m.azar = mezcla(m.semilla ^ 0xa5a5a5a5u);
		rc = intenta(&m);
	}
	if (rc == 0) {
		salida->marker = 231;
		snprintf(salida->name, sizeof salida->name, "%s, %s, %s (%lu)", m.bio->nombre,
			formas[config->forma], tamanos[config->tamano].nombre,
			(unsigned long)config->semilla);
		snprintf(salida->description, sizeof salida->description, "Mapa aleatorio de %d x %d",
			m.ancho, m.alto);
		for (intento = 0, total = 0; intento < m.n_inicios; intento++)
			total += (size_t)snprintf(salida->names + total, sizeof salida->names - total,
				"%sJugador %d", intento ? " " : "", intento + 1);
		salida->n_blocks = 2;
		monta_terreno(&m, &salida->block[0]);
		monta_mundo(&m, &salida->block[1]);
	}
	free(m.z);
	free(m.tipo);
	free(m.marca);
	free(m.objetos);
	return rc;
}

const char *ee_mapgen_nombre_tamano(int i)
{
	return ee_mapgen_lado(i) ? tamanos[i].nombre : NULL;
}

const char *ee_mapgen_nombre_bioma(int i)
{
	return i >= 0 && i < EE_MAPGEN_BIOMAS ? biomas[i].nombre : NULL;
}

const char *ee_mapgen_nombre_forma(int i)
{
	return i >= 0 && i < EE_MAPGEN_FORMAS ? formas[i] : NULL;
}

int ee_mapgen_bioma_expansion(int i)
{
	return i >= 0 && i < EE_MAPGEN_BIOMAS && biomas[i].espacio;
}

int ee_mapgen_lado(int tamano)
{
	if (tamano < 0 || tamano >= EE_MAPGEN_TAMANOS ||
		(sizeof(void *) < 8 && tamanos[tamano].lado >= LADO_SOLO_64))
		return 0;
	return tamanos[tamano].lado;
}

int ee_mapgen_codigo(int tamano)
{
	return tamano >= 0 && tamano < EE_MAPGEN_TAMANOS ? tamanos[tamano].codigo : -1;
}

int ee_mapgen_de_codigo(int codigo)
{
	int i;

	for (i = 0; i < EE_MAPGEN_TAMANOS; i++)
		if (tamanos[i].codigo == codigo)
			return i;
	return -1;
}

int ee_mapgen_es_marino(uint32_t object_id)
{
	return object_id == ID_PEZ || (object_id >= 560 && object_id <= 563) ||
		(object_id >= 703 && object_id <= 705);
}
