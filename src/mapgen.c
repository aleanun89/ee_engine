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
#include "mapgen-interno.h"
#include "ee/salidas.h"

#include "ee/ee.h"
#include "ee/hilos.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CUESTA_CAMINO 180   /* lo que sube el camino entre bases en cada paso */
#define HONDO (-900)        /* desde aqui se pinta el fondo y no la orilla */
#define INTENTOS 8
#define INTENTOS_PEQUENO 30 /* hasta 200 de lado, donde a tantos les cuesta caber */
/* Topes del mapa, por debajo de los EE_SCN_MAX_OBJETOS que admiten ee_scn_get_object_placements
 * y ee-play. Solo los de arboles mandan sobre las densidades, y solo pasados los 2048 de lado. */
#define MAX_OBJETOS 1390000
#define MAX_ARBOLES_MAPA 1200000
#define MAX_GRUPOS 6000     /* de cada recurso */
#define MAX_ADORNOS_MAPA 40000
#define MAX_BANCOS 9000     /* de cinco peces, mas o menos */
/* Los de antes, con `antiguo`. */
#define MAX_ARBOLES_ANTIGUO 72000
#define MAX_GRUPOS_ANTIGUO 900
#define MAX_ADORNOS_ANTIGUO 5000
#define MAX_PECES_ANTIGUO 700 /* de uno en uno */
#define BANCO_LEJOS 110     /* hasta donde se busca el mar de cada inicio, en celdas de la rejilla */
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
#define CORTA 32    /* risco, o alto sin subida: por aqui no se pasa */
#define VISTA 64    /* de cierra_altos */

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
	"Continente", "Tierras altas", "Islas", "Mar interior", "Llanuras",
	"Rios", "Lagos", "Costa", "Archipielago", "Cordilleras"
};

enum { EN_TIERRA = 0, EN_ORILLA, EN_BAJIO };

static const bioma biomas[EE_MAPGEN_BIOMAS] = {
	{ "Templado", 3, 56, 39, 18, 31, 26, { 50, 51 },
		{ { 56, 16 }, { 64, 7 }, { 16, 4 } }, 210, 110,
		{ { 337, 338, 339, 340, 341, 342 }, { 238, 239, 282, 439 } },
		{ { 550, EN_TIERRA }, { 551, EN_TIERRA }, { 554, EN_TIERRA }, { 555, EN_TIERRA },
		{ 582, EN_TIERRA }, { 584, EN_TIERRA }, { 585, EN_TIERRA }, { 564, EN_ORILLA },
		{ 623, EN_ORILLA }, { 560, EN_BAJIO }, { 563, EN_BAJIO } }, 0 },
	{ "Desierto", 19, 52, 39, 18, 31, 26, { 50, 51 },
		{ { 52, 14 }, { 57, 14 }, { 39, 6 } }, 100, 45,
		{ { 353, 354, 355 }, { 356, 357, 358 } },
		{ { 570, EN_TIERRA }, { 571, EN_TIERRA }, { 702, EN_TIERRA }, { 573, EN_TIERRA },
		{ 453, EN_TIERRA }, { 451, EN_TIERRA }, { 452, EN_TIERRA }, { 624, EN_ORILLA },
		{ 457, EN_ORILLA } }, 0 },
	{ "Nieve", 67, 27, 69, 18, 20, 26, { 74, 75 },
		{ { 27, 18 }, { 68, 8 }, { 20, 4 } }, 180, 90,
		{ { 691, 692, 693, 694, 695, 696 }, { 696, 692, 338, 341, 284, 285 } },
		{ { 554, EN_TIERRA }, { 555, EN_TIERRA }, { 583, EN_TIERRA }, { 490, EN_TIERRA },
		{ 488, EN_TIERRA }, { 703, EN_BAJIO }, { 704, EN_BAJIO }, { 705, EN_BAJIO } }, 0 },
	{ "Tropical", 3, 64, 39, 18, 57, 26, { 50, 51 },
		{ { 64, 30 }, { 21, 8 }, { 23, 4 } }, 250, 140,
		{ { 358, 354, 355 }, { 356, 357, 358, 353 } },
		{ { 552, EN_TIERRA }, { 550, EN_TIERRA }, { 551, EN_TIERRA }, { 556, EN_TIERRA },
		{ 555, EN_TIERRA }, { 564, EN_ORILLA }, { 458, EN_ORILLA }, { 456, EN_ORILLA },
		{ 560, EN_BAJIO }, { 561, EN_BAJIO }, { 562, EN_BAJIO } }, 0 },
	{ "Sabana", 56, 56, 39, 18, 31, 26, { 50, 51 },
		{ { 22, 18 }, { 39, 14 }, { 52, 10 }, { 25, 4 } }, 100, 40,
		{ { 238, 439, 239, 285 }, { 284, 283, 285, 439 } },
		{ { 550, EN_TIERRA }, { 551, EN_TIERRA }, { 553, EN_TIERRA }, { 555, EN_TIERRA },
		{ 573, EN_TIERRA }, { 496, EN_TIERRA }, { 621, EN_ORILLA }, { 564, EN_ORILLA },
		{ 561, EN_BAJIO }, { 562, EN_BAJIO } }, 0 },
	{ "Bosque seco", 3, 25, 39, 18, 31, 26, { 50, 51 },
		{ { 56, 16 }, { 25, 14 }, { 39, 5 }, { 16, 3 } }, 230, 120,
		{ { 238, 239, 282, 439 }, { 283, 284, 285, 282 } },
		{ { 554, EN_TIERRA }, { 496, EN_TIERRA }, { 555, EN_TIERRA }, { 553, EN_TIERRA },
		{ 550, EN_TIERRA }, { 583, EN_TIERRA }, { 564, EN_ORILLA }, { 620, EN_ORILLA },
		{ 563, EN_BAJIO } }, 0 },
	{ "Espacio", 82, 87, 88, 90, 82, 79, { 50, 51 },
		{ { 84, 16 }, { 83, 10 }, { 89, 8 } }, 80, 45,
		{ { 763, 763, 763, 774 }, { 775, 774, 763 } },
		{ { 490, EN_TIERRA }, { 488, EN_TIERRA }, { 489, EN_TIERRA }, { 618, EN_TIERRA },
		{ 321, EN_TIERRA }, { 322, EN_TIERRA } }, 1 }
};

enum { PIEDRA = 0, ORO, HIERRO, COMIDA, N_RECURSOS };
static const uint16_t id_recurso[N_RECURSOS] = { 38, 50, 224, 55 };
#define ID_PEZ 315u

/* ------------------------------------------------------------------ relieve */

/* Terrazas de las tierras altas: escalones con el borde cortado y, donde lo dice
 * `rampa`, en cuesta suave. */
int mapgen_terraza(int n, int rampa)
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
		colinas = mapgen_terraza(ruido(m, R_COLINAS, x, y, 44, 4), ruido(m, R_RAMPA, x, y, 18, 2));
	} else {
		int corte = m->forma == EE_MAPGEN_LLANURAS ? 700 : 610;

		colinas = ruido(m, R_COLINAS, x, y, 30, 3) - corte;
		colinas = colinas > 0 ? colinas * 12 : 0;
	}
	/* cerca del agua, mas bajas */
	return menor_de(e + colinas * e / LLANO, TECHO);
}

/* Alturas antes de suavizar. Va por filas repartidas entre hilos: cada vertice sale solo de
 * la semilla. */
typedef struct {
	const mapa *m;
	int32_t *z;
} fila_relieve;

static void levanta_fila(void *datos, int y, int hilo)
{
	const fila_relieve *f = (const fila_relieve *)datos;
	const mapa *m = f->m;
	int x;

	(void)hilo;
	for (x = 0; x < m->lado; x++)
		f->z[celda(m, x, y)] = !hay_vertice(m, x, y) ? 0 : m->nuevo ? mapgen_altura(m, x, y) :
			altura_forma(m, x, y);
}

static void crea_relieve(mapa *m)
{
	int x, y, k;
	int falda = m->forma == EE_MAPGEN_TIERRAS_ALTAS ? 28 : m->nuevo && !mapgen_separa(m->forma) ?
		14 : 10;
	int32_t *antes = (int32_t *)ee_malloc((size_t)m->lado * (size_t)m->lado * sizeof *antes);
	fila_relieve filas;

	filas.m = m;
	filas.z = antes;
	ee_hilos_reparte(m->lado, levanta_fila, &filas);
	/* se suavizan las aristas con los cuatro vecinos */
	for (y = 0; y < m->lado; y++)
		for (x = 0; x < m->lado; x++) {
			static const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
			int z = antes[celda(m, x, y)], suma = 4 * z, plano = 2 * m->radio_inicio;

			if (!hay_vertice(m, x, y))
				continue;
			for (k = 0; k < 4; k++)
				suma += hay_vertice(m, x + dx[k], y + dy[k]) ?
					antes[celda(m, x + dx[k], y + dy[k])] : z;
			z = suma / 8;
			if (m->nuevo && distancia_menor(m, x, y) < 3 * m->radio_inicio + falda)
				plano += mapgen_vuelo_inicio(m, x, y);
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
				if (m->nuevo) /* que no vaya a regla */
					c += entre((ruido(m, R_CAMINO, ox, oy, 18, 2) - 300) / 16, 0, 25);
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
	int islas = mapgen_separa(m->forma), a, b, bien = 1;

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
		int lado_arboleda = m->antiguo ? 5 : 7, en_arboleda = m->antiguo ? 14 : 30;
		int celdas = lado_arboleda * lado_arboleda;
		int lejos = que == COMIDA ? 8 : que < 4 ? 10 : 12, clase = 0, t, dx, dy, i;
		int c = cosenos[a], s = cosenos[6 - a];
		int corona[48][2], n_corona = 0;

		for (i = 0; i < cuadrante; i++) {
			t = c;
			c = -s;
			s = t;
		}
		dx = c * lejos / UNO;
		dy = s * lejos / UNO;
		if (que >= 4) { /* arboleda: algo mas de la mitad de las celdas alrededor de su centro */
			clase = al_azar(m, 2);
			for (i = 0; i < celdas; i++) {
				if (i == celdas / 2)
					continue;
				corona[n_corona][0] = i % lado_arboleda - lado_arboleda / 2;
				corona[n_corona++][1] = i / lado_arboleda - lado_arboleda / 2;
			}
			for (i = 0; i < en_arboleda; i++) {
				int otro = i + al_azar(m, n_corona - i);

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
				for (i = 0; i < en_arboleda; i++)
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
				(m->marca[celda(m, x + dx, y + dy)] & (OCUPADA | RESERVADA | INICIO | CORTA)))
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
		int faltan = menor_de((int)(m->tierra / (size_t)cada[recurso]) + 2,
			m->antiguo ? MAX_GRUPOS_ANTIGUO : MAX_GRUPOS);
		int cerca = m->ancho > LADO_RALO ? 12 * m->n_inicios : 0, intento, limite;

		/* en la montana pocos sitios valen */
		limite = 4000 + (m->antiguo ? 4 : 12) * faltan;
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

static int base_cercana(const mapa *m, int x, int y)
{
	int k, r, menor = distancia_inicio(m, 0, x, y), cual = 0;

	for (k = 1; k < m->n_inicios; k++) {
		r = distancia_inicio(m, k, x, y);
		if (r < menor) {
			menor = r;
			cual = k;
		}
	}
	return cual;
}

#define ZONA_GRUPO 14 /* lado de los cuadros en los que se procura un solo grupo */

/* Recursos por el resto del mapa, con la misma cuenta para cada jugador: los que tiene mas
 * cerca que nadie. Los primeros de cada uno van al salir de su base. 1 si salen parejos. */
static int recursos_por_jugador(mapa *m)
{
	/* celdas de tierra por cada grupo; son mayores y menos que los de antes */
	static const int cada[N_RECURSOS] = { 5600, 4900, 4900, 3600 };
	int zonas = m->lado / ZONA_GRUPO + 1, recurso, k;
	unsigned char *tomada = (unsigned char *)ee_calloc((size_t)zonas * (size_t)zonas, 1);
	int proximos = m->ancho > LADO_RALO ? 12 : 2, suyos[EE_MAPGEN_JUGADORES] = { 0 }, menos, mas;
	size_t o;


	for (recurso = 0; recurso < N_RECURSOS; recurso++) {
		int total = menor_de((int)(m->tierra / (size_t)cada[recurso]) + 2, MAX_GRUPOS);
		int faltan[EE_MAPGEN_JUGADORES], quedan = 0, intento, limite;

		for (k = 0; k < m->n_inicios; k++) {
			int puestos = 0, alcance = m->radio_inicio + (m->ancho > LADO_RALO ? CERCA_DE_INICIO : 28);

			faltan[k] = mayor_de(1, (total + m->n_inicios - 1) / m->n_inicios);
			for (intento = 0; intento < 900 && puestos < proximos && faltan[k] > 0; intento++) {
				int x = m->inicio[k][0] + al_azar(m, 2 * alcance + 1) - alcance;
				int y = m->inicio[k][1] + al_azar(m, 2 * alcance + 1) - alcance;
				int cuantos = recurso == COMIDA ? 4 + al_azar(m, 3) : 2 + al_azar(m, 2);

				if (!cabe_grupo(m, x, y) || base_cercana(m, x, y) != k ||
					(tomada[y / ZONA_GRUPO * zonas + x / ZONA_GRUPO] && intento < 600))
					continue;
				pon_grupo(m, recurso, x, y, cuantos, 0);
				tomada[y / ZONA_GRUPO * zonas + x / ZONA_GRUPO] = 1;
				puestos++;
				faltan[k]--;
			}
			quedan += faltan[k];
		}
		/* los demas, donde caigan; si a uno no le caben en lo suyo, al final va en otro sitio */
		limite = 6000 + 30 * quedan;
		for (intento = 0; quedan > 0 && intento < limite; intento++) {
			int x = al_azar(m, m->lado), y = al_azar(m, m->lado);
			int cuantos = recurso == COMIDA ? 4 + al_azar(m, 3) : 2 + al_azar(m, 2);
			unsigned char *zona = &tomada[y / ZONA_GRUPO * zonas + x / ZONA_GRUPO];

			if ((*zona && intento < limite / 2) || !cabe_grupo(m, x, y))
				continue;
			k = base_cercana(m, x, y);
			if (faltan[k] <= 0 && intento < limite * 3 / 4)
				continue;
			if (faltan[k] <= 0) {
				for (k = 0; faltan[k] <= 0; k++)
					;
			}
			pon_grupo(m, recurso, x, y, cuantos, 0);
			*zona = 1;
			faltan[k]--;
			quedan--;
		}
	}
	free(tomada);
	/* las de los inicios tambien cuentan; ya hay arboles de sus arboledas */
	for (o = 0; o < m->n_objetos; o++)
		if (m->objetos[o].id == id_recurso[PIEDRA] || m->objetos[o].id == id_recurso[ORO] ||
			m->objetos[o].id == id_recurso[HIERRO] || m->objetos[o].id == id_recurso[COMIDA])
			suyos[base_cercana(m, m->objetos[o].x, m->objetos[o].y)]++;
	menos = mas = suyos[0];
	for (k = 1; k < m->n_inicios; k++) {
		menos = menor_de(menos, suyos[k]);
		mas = mayor_de(mas, suyos[k]);
	}
	return menos * 5 >= mas * 3;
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
		(m->marca[celda(m, x, y)] & (OCUPADA | RESERVADA | INICIO | CORTA)))
		return 0;
	alturas_celda(m, x, y, &baja, &alta);
	return baja >= 100 && alta - baja < RISCO;
}

#define NADA (-1)
#define CASI_IGUAL 60 /* medias celdas en las que el corte pasa del de una base al de otra */

typedef struct {
	const mapa *m;
	int16_t *campo; /* ruido de 0 a UNO - 1, mas UNO por la base mas cercana; NADA si no cabe */
	int escala, favor;
} fila_bosque;

static void mira_fila(void *datos, int y, int hilo)
{
	const fila_bosque *f = (const fila_bosque *)datos;
	const mapa *m = f->m;
	int x;

	(void)hilo;
	for (x = 0; x < m->lado; x++) {
		int v = NADA;

		if (cabe_arbol(m, x, y)) {
			int k = base_cercana(m, x, y);

			v = ruido(m, R_BOSQUE, x, y, f->escala, 4);
			if (m->ancho > LADO_RALO) {
				int r = distancia_inicio(m, k, x, y);

				if (r < 2 * CERCA_DE_INICIO)
					v = menor_de(v + menor_de(f->favor, 2 * CERCA_DE_INICIO - r), UNO - 1);
			}
			v += k * UNO;
		}
		f->campo[celda(m, x, y)] = (int16_t)v;
	}
}

/* Bosques con la misma madera para cada jugador, espesos por dentro y ralos en el borde. */
static void planta_por_jugador(mapa *m)
{
	size_t (*cuenta)[UNO] = (size_t (*)[UNO])ee_calloc((size_t)m->n_inicios, sizeof *cuenta);
	size_t sitios[EE_MAPGEN_JUGADORES] = { 0 };
	size_t arboles = m->tierra / 1000 * (size_t)m->bio->arboles_por_mil;
	int corte[EE_MAPGEN_JUGADORES], x, y, k, sueltos;
	fila_bosque filas;

	filas.m = m;
	filas.escala = entre(m->ancho / 7, 26, 80);
	filas.favor = arboles > MAX_ARBOLES_MAPA ?
		(int)(200 * (arboles - MAX_ARBOLES_MAPA) / arboles) : 0;
	filas.campo = (int16_t *)ee_malloc((size_t)m->lado * (size_t)m->lado * sizeof *filas.campo);
	if (arboles > MAX_ARBOLES_MAPA)
		arboles = MAX_ARBOLES_MAPA;
	ee_hilos_reparte(m->lado, mira_fila, &filas);
	for (y = 0; y < m->lado; y++)
		for (x = 0; x < m->lado; x++) {
			int v = filas.campo[celda(m, x, y)];

			if (v == NADA)
				continue;
			cuenta[v / UNO][v % UNO]++;
			sitios[v / UNO]++;
		}
	/* con arbol en dos de cada tres celdas, y sin llenar mas de la mitad de lo de nadie */
	for (k = 0; k < m->n_inicios; k++)
		corte[k] = corte_de(cuenta[k], (size_t)menor_de(
			(int)(arboles * 100 / 68 / (size_t)m->n_inicios), (int)(sitios[k] / 100 * 48)));
	for (y = 0; y < m->lado; y++)
		for (x = 0; x < m->lado; x++) {
			int v = filas.campo[celda(m, x, y)], c, dentro, otra, r;

			if (v == NADA)
				continue;
			k = v / UNO;
			v %= UNO;
			c = corte[k];
			/* junto a la linea con otra base, a medias entre los dos cortes */
			r = distancia_inicio(m, k, x, y);
			for (otra = 0; otra < m->n_inicios; otra++) {
				int hueco;

				if (otra == k || corte[otra] == corte[k])
					continue;
				hueco = distancia_inicio(m, otra, x, y) - r;
				if (hueco < CASI_IGUAL)
					c += (corte[otra] - corte[k]) * (CASI_IGUAL - hueco) / (2 * CASI_IGUAL);
			}
			dentro = v - c;
			if (dentro < 0)
				continue;
			if (dentro > 12)
				m->marca[celda(m, x, y)] |= SUELO_BOSQUE;
			if (al_azar(m, 100) < entre(38 + dentro, 38, 86))
				pon_arbol(m, clase_de_bosque(m, x, y), x, y);
		}
	free(filas.campo);
	free(cuenta);
	for (sueltos = (int)(arboles / 25); sueltos > 0; sueltos--) {
		x = al_azar(m, m->lado);
		y = al_azar(m, m->lado);
		if (cabe_arbol(m, x, y))
			pon_objeto(m, m->bio->arbol[clase_de_bosque(m, x, y)][al_azar(m, 3)], x, y);
	}
}

static void planta_bosques(mapa *m)
{
	size_t cuenta[2][UNO], sitios[2] = { 0, 0 }, arboles;
	int16_t *campo = (int16_t *)ee_malloc((size_t)m->lado * (size_t)m->lado * sizeof *campo);
	/* manchas mayores en los mapas grandes, donde hay menos bosque por celda */
	int x, y, k, corte[2], sueltos, escala = m->antiguo ? entre(m->ancho / 26, 20, 60) :
		entre(m->ancho / 7, 26, 80);
	/* de las celdas de un bosque, las que llevan arbol; y hasta donde pueden llenar la tierra */
	int espeso = m->antiguo ? 55 : 72, lleno = m->antiguo ? 60 : 45;
	/* lo que se favorece el alrededor de los inicios, segun lo que haya que ralear */
	int favor = 200;

	arboles = m->tierra / 1000 * (size_t)(m->antiguo ? m->bio->arboles_antes :
		m->bio->arboles_por_mil);
	if (!m->antiguo)
		favor = arboles > MAX_ARBOLES_MAPA ?
			(int)(200 * (arboles - MAX_ARBOLES_MAPA) / arboles) : 0;
	if (arboles > (size_t)(m->antiguo ? MAX_ARBOLES_ANTIGUO : MAX_ARBOLES_MAPA))
		arboles = (size_t)(m->antiguo ? MAX_ARBOLES_ANTIGUO : MAX_ARBOLES_MAPA);
	memset(cuenta, 0, sizeof cuenta);
	for (y = 0; y < m->lado; y++)
		for (x = 0; x < m->lado; x++) {
			int v = -1;

			if (cabe_arbol(m, x, y)) {
				v = ruido(m, R_BOSQUE, x, y, escala, 3);
				if (m->ancho > LADO_RALO) {
					int r = distancia_menor(m, x, y);

					/* mas alto junto a los inicios: ahi el bosque es el normal */
					if (r < 2 * CERCA_DE_INICIO)
						v = menor_de(v + menor_de(favor, 2 * CERCA_DE_INICIO - r), UNO - 1);
				}
				k = x + y > m->centro;
				cuenta[k][v]++;
				sitios[k]++;
			}
			campo[celda(m, x, y)] = (int16_t)v;
		}
	/* cada equipo tiene en su mitad la misma madera: el corte pasa de uno a otro
	 * poco a poco por el centro */
	for (k = 0; k < 2; k++)
		corte[k] = corte_de(cuenta[k], (size_t)menor_de((int)(arboles * 50 / (size_t)espeso),
			(int)(sitios[k] * (size_t)lleno / 100)));
	for (y = 0; y < m->lado; y++)
		for (x = 0; x < m->lado; x++) {
			int peso = entre((x + y - m->centro) * 2 + m->ancho / 2, 0, m->ancho);

			if (campo[celda(m, x, y)] < 0 || campo[celda(m, x, y)] <
				(corte[0] * (m->ancho - peso) + corte[1] * peso) / m->ancho)
				continue;
			m->marca[celda(m, x, y)] |= SUELO_BOSQUE;
			if (al_azar(m, 100) < espeso)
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

/* 1 si cabe un banco de peces: hondo donde van y con mar alrededor, que los estanques no
 * admiten puerto. */
static int cabe_banco(const mapa *m, int x, int y)
{
	static const int lejos[8][2] = { { 9, 0 }, { 6, 6 }, { 0, 9 }, { -6, 6 }, { -9, 0 },
		{ -6, -6 }, { 0, -9 }, { 6, -6 } };
	int dx, dy, k, baja, alta, mar = 0;

	for (dy = -2; dy <= 2; dy++)
		for (dx = -2; dx <= 2; dx++) {
			if (!hay_celda(m, x + dx, y + dy) ||
				(m->marca[celda(m, x + dx, y + dy)] & (OCUPADA | RESERVADA)))
				return 0;
			alturas_celda(m, x + dx, y + dy, &baja, &alta);
			if (alta > -300)
				return 0;
		}
	for (k = 0; k < 8; k++) {
		if (!hay_celda(m, x + lejos[k][0], y + lejos[k][1]))
			continue;
		alturas_celda(m, x + lejos[k][0], y + lejos[k][1], &baja, &alta);
		mar += alta < 0;
	}
	return mar >= 6;
}

/* De cuatro a seis peces juntos. */
static void pon_banco(mapa *m, int x, int y, int cuantos, int signo)
{
	static const signed char sitio[6][2] = {
		{ 0, 0 }, { 2, 1 }, { -1, 2 }, { -2, -1 }, { 1, -2 }, { -2, 1 }
	};
	int k, dx, dy;

	for (k = 0; k < cuantos; k++)
		pon_objeto(m, ID_PEZ, x + signo * sitio[k][0], y + signo * sitio[k][1]);
	/* el siguiente, un poco mas alla */
	for (dy = -4; dy <= 4; dy++)
		for (dx = -4; dx <= 4; dx++)
			if (hay_celda(m, x + dx, y + dy))
				m->marca[celda(m, x + dx, y + dy)] |= RESERVADA;
}

/* Dos bancos en el mar mas cercano a cada inicio, si lo tiene, y los demas repartidos con su
 * reflejo al otro lado. */
static void pon_peces(mapa *m)
{
	int faltan = menor_de((int)(m->agua / 1600) + 2, MAX_BANCOS), k, n, intento;

	for (k = 0; k < m->n_inicios; k++)
		for (n = 0; n < 2; n++) {
			int mejor = BANCO_LEJOS, bx = 0, by = 0, dx, dy;

			for (dy = -BANCO_LEJOS; dy <= BANCO_LEJOS; dy++)
				for (dx = -BANCO_LEJOS; dx <= BANCO_LEJOS; dx++) {
					int x = m->inicio[k][0] + dx, y = m->inicio[k][1] + dy, r;

					if (x < 0 || y < 0 || x >= m->lado || y >= m->lado)
						continue;
					r = distancia_inicio(m, k, x, y);
					if (r < mejor && cabe_banco(m, x, y)) {
						mejor = r;
						bx = x;
						by = y;
					}
				}
			if (mejor < BANCO_LEJOS)
				pon_banco(m, bx, by, 5, 1);
		}
	for (intento = 0; faltan > 0 && intento < 2000 + 60 * faltan; intento++) {
		int x = al_azar(m, m->lado), y = al_azar(m, m->lado), cuantos = 4 + al_azar(m, 3);

		if (!hay_celda(m, x, y) || !cabe_banco(m, x, y))
			continue;
		pon_banco(m, x, y, cuantos, 1);
		faltan--;
		x = m->centro - x;
		y = m->centro - y;
		if (cabe_banco(m, x, y)) {
			pon_banco(m, x, y, cuantos, -1);
			faltan--;
		}
	}
}

static void pon_adornos(mapa *m)
{
	int n = 0, faltan = menor_de((int)(m->tierra / 70), m->antiguo ? MAX_ADORNOS_ANTIGUO : MAX_ADORNOS_MAPA);
	int peces, k;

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
	if (!m->antiguo) {
		pon_peces(m);
		return;
	}
	/* peces sueltos en lo hondo */
	peces = menor_de(m->ancho * m->alto / 1500, MAX_PECES_ANTIGUO);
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

typedef struct {
	mapa *m;
	int corte[MAX_MANCHAS];
} fila_suelo;

static void pinta_fila_suelo(void *datos, int y, int hilo)
{
	const fila_suelo *f = (const fila_suelo *)datos;
	mapa *m = f->m;
	const bioma *b = m->bio;
	int x, k;

	(void)hilo;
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
		} else if (junto_al_agua(m, x, y) && !(m->marca[celda(m, x, y)] & CORTA)) {
			tipo = b->orilla;
		} else if (alta - baja >= RISCO) {
			/* los dos dibujos de risco, por tramos */
			tipo = b->risco[ruido(m, R_RAMPA, x, y, 12, 1) > 700 ? 0 : 1];
		} else if (m->nuevo && baja < entre(ruido(m, R_PLAYA, x, y, 14, 2) - 330, 0, 400)) {
			tipo = b->orilla; /* playas mas anchas a trechos */
		} else if (m->marca[celda(m, x, y)] & SUELO_MINA) {
			tipo = b->mina;
		} else if (marca_cerca(m, x, y, SUELO_BOSQUE)) {
			tipo = b->bosque;
		} else if (alta > 5200) {
			tipo = b->alto;
		} else {
			for (k = 0; k < MAX_MANCHAS && b->mancha[k].por_ciento; k++)
				if (ruido(m, R_MANCHA + (uint32_t)k, x, y, 16, 3) >= f->corte[k]) {
					tipo = b->mancha[k].tipo;
					break;
				}
		}
		m->tipo[celda(m, x, y)] = (unsigned char)tipo;
	}
}

static void pinta_suelos(mapa *m)
{
	const bioma *b = m->bio;
	size_t cuenta[UNO];
	int k, x, y;
	fila_suelo filas;

	filas.m = m;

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
		filas.corte[k] = corte_de(cuenta, total * b->mancha[k].por_ciento / 100);
	}
	ee_hilos_reparte(m->lado, pinta_fila_suelo, &filas);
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
			pon_u16(d + capa2 + 8 + k * 2, m->tipo[c] | (bits_de_agua(m, x, y) << 8) |
				(m->marca[c] & CORTA ? EE_SCN_CORTA : 0u));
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

/* ------------------------------------------------------------------- riscos */

/* Marca los riscos y cierra lo alto a lo que no se sube: cada trozo por el que se anda tiene
 * una base o da al agua, que por ahi si se llega. */
static void cierra_altos(mapa *m)
{
	size_t total = (size_t)m->lado * (size_t)m->lado, o;
	int32_t *trozo = (int32_t *)ee_malloc(total * sizeof *trozo);
	int k;

	for (o = 0; o < total; o++) {
		int x = (int)(o % (size_t)m->lado), y = (int)(o / (size_t)m->lado), baja, alta;

		if (!hay_celda(m, x, y))
			continue;
		alturas_celda(m, x, y, &baja, &alta);
		if (baja >= 0 && alta - baja >= RISCO)
			m->marca[o] |= CORTA;
	}
	for (o = 0; o < total; o++) {
		size_t van = 0, n = 0;
		int abierto = 0;

		if ((m->marca[o] & (VISTA | CORTA)) || !caminable(m, (int)(o % (size_t)m->lado),
			(int)(o / (size_t)m->lado)))
			continue;
		trozo[n++] = (int32_t)o;
		m->marca[o] |= VISTA;
		while (van < n) {
			int32_t v = trozo[van++];
			int d;

			for (k = 0; k < m->n_inicios; k++)
				abierto |= v == (int32_t)celda(m, m->inicio[k][0], m->inicio[k][1]);
			for (d = 0; d < 4; d++) {
				int x = v % m->lado + vecino[d][0], y = v / m->lado + vecino[d][1];
				size_t c;

				if (!hay_celda(m, x, y))
					continue;
				c = celda(m, x, y);
				if (m->marca[c] & (VISTA | CORTA))
					continue;
				if (!caminable(m, x, y)) {
					abierto = 1; /* da al agua */
					continue;
				}
				m->marca[c] |= VISTA;
				trozo[n++] = (int32_t)c;
			}
		}
		for (van = 0; !abierto && van < n; van++)
			m->marca[trozo[van]] |= CORTA;
	}
	free(trozo);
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
	m->tierra = m->agua = 0;
	crea_relieve(m);
	if (!mapgen_separa(m->forma))
		abre_caminos(m);
	for (y = 0; y < m->lado; y++)
		for (x = 0; x < m->lado; x++) {
			int baja, alta;

			if (!hay_celda(m, x, y))
				continue;
			alturas_celda(m, x, y, &baja, &alta);
			m->tierra += baja >= 0;
			m->agua += alta < 0;
			for (k = 0; k < m->n_inicios; k++) {
				const int *c = m->inicio[k];
				int di = x + y - c[0] - c[1], dj = y - x - (c[1] - c[0]);

				int r = 2 * m->radio_inicio;

				if (m->nuevo && di * di + dj * dj <= 9 * m->radio_inicio * m->radio_inicio)
					r += mapgen_vuelo_inicio(m, x, y);
				if (di * di + dj * dj <= r * r)
					m->marca[celda(m, x, y)] |= INICIO;
			}
		}
	if (m->nuevo)
		cierra_altos(m);
	recursos_de_inicio(m);
	if (m->nuevo) {
		if (!recursos_por_jugador(m) && m->exigente)
			return -1;
		planta_por_jugador(m);
	} else {
		recursos_repartidos(m);
		planta_bosques(m);
	}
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
	float rival = (float)(2 * radio_de(lado) + (mapgen_separa(forma) ? 14 + lado / 40 : 0));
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
	int intento, intentos, rc = -1;

	if (!config || !salida || !ee_mapgen_lado(config->tamano) || config->bioma < 0 ||
		config->bioma >= EE_MAPGEN_BIOMAS || config->forma < 0 ||
		config->forma >= EE_MAPGEN_FORMAS || config->antiguo < 0 ||
		config->antiguo >= EE_MAPGEN_ANTIGUOS || (config->antiguo && config->forma > EE_MAPGEN_LLANURAS))
		return -1;
	memset(salida, 0, sizeof *salida);
	memset(&m, 0, sizeof m);
	m.bio = &biomas[config->bioma];
	m.forma = config->forma;
	m.antiguo = config->antiguo == EE_MAPGEN_PRIMERO;
	m.nuevo = config->antiguo == EE_MAPGEN_ACTUAL;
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
	intentos = m.nuevo && m.ancho <= 200 ? INTENTOS_PEQUENO : INTENTOS;
	for (intento = 0; intento < intentos && rc != 0; intento++) {
		/* el bioma no entra: con la misma semilla sale la misma costa (salvo en el
		 * espacio, que tiene otros huecos) */
		m.semilla = mezcla(config->semilla ^ mezcla((uint32_t)(tamanos[config->tamano].codigo * 64 +
			config->forma) + (uint32_t)intento * 0x9e3779b9u));
		m.azar = mezcla(m.semilla ^ 0xa5a5a5a5u);
		m.exigente = intento < intentos - 2;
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

int ee_mapgen_separa(int forma)
{
	return mapgen_separa(forma);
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
