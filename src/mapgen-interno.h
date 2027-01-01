/* SPDX-License-Identifier: GPL-3.0-only */
/* Lo que comparten src/mapgen.c y src/mapgen-formas.c. No es parte de la interfaz. */
#ifndef EE_MAPGEN_INTERNO_H
#define EE_MAPGEN_INTERNO_H

#include "ee/mapgen.h"

#include <stdint.h>

#define UNO 1024            /* una unidad de altura, y el 1 de los pesos */
#define LLANO 600           /* altura de las tierras bajas */
#define ALTURA_INICIO 800   /* y la de los sitios de inicio */
#define FONDO (-4600)       /* lo mas hondo: los .scn del juego llegan a -4,9 */
#define TECHO 8000          /* lo mas alto: llegan a 8,16 */
#define RISCO 620           /* desnivel de una celda desde el que es un risco */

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
	int arboles_antes;               /* con `antiguo` */
	uint16_t arbol[2][MAX_ARBOLES];  /* dos clases de bosque; 0 = fin */
	struct {
		uint16_t id, donde;
	} adorno[MAX_ADORNOS];
	int espacio; /* de la expansion: vacio en vez de agua */
} bioma;

typedef struct {
	uint16_t id, x, y;
} objeto;

typedef struct {
	const bioma *bio;
	int ancho, alto, lado, forma;
	int antiguo;       /* 1: el primer reparto */
	int nuevo;         /* 1: el relieve y el reparto de ahora (src/mapgen-formas.c) */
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
	int exigente;      /* 1: si a alguien le tocan pocas minas, mejor otro intento */
	size_t tierra;     /* celdas en seco */
	size_t agua;       /* y con todo bajo el agua */
} mapa;

/* ------------------------------------------------------------------ numeros */

static inline uint32_t mezcla(uint32_t v)
{
	v ^= v >> 16;
	v *= 0x7feb352du;
	v ^= v >> 15;
	v *= 0x846ca68bu;
	v ^= v >> 16;
	return v;
}

/* Entero al azar en 0..n-1. */
static inline int al_azar(mapa *m, int n)
{
	m->azar += 0x9e3779b9u;
	return (int)(mezcla(m->azar) % (uint32_t)n);
}

static inline int entre(int v, int menor, int mayor)
{
	return v < menor ? menor : v > mayor ? mayor : v;
}

static inline int menor_de(int a, int b)
{
	return a < b ? a : b;
}

static inline int mayor_de(int a, int b)
{
	return a > b ? a : b;
}

static inline int raiz(int32_t v)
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
static inline int suave(int t)
{
	return (int)(((uint32_t)(t * t) * (uint32_t)(3 * UNO - 2 * t)) >> 20);
}

static inline int nudo(uint32_t semilla, int x, int y)
{
	return (int)(mezcla(semilla + (uint32_t)x * 0x9e3779b1u + (uint32_t)y * 0x85ebca77u) >> 22);
}

/* Ruido de valores entre 0 y 1023, con un nudo cada `escala` celdas. */
static inline int ruido_simple(uint32_t semilla, int x, int y, int escala)
{
	int cx = x / escala, cy = y / escala;
	int fx = suave((x % escala) * UNO / escala), fy = suave((y % escala) * UNO / escala);
	int a = nudo(semilla, cx, cy) * (UNO - fx) + nudo(semilla, cx + 1, cy) * fx;
	int b = nudo(semilla, cx, cy + 1) * (UNO - fx) + nudo(semilla, cx + 1, cy + 1) * fx;

	return (a / UNO * (UNO - fy) + b / UNO * fy) / UNO;
}

/* Suma de octavas, tambien entre 0 y 1023 y casi siempre cerca de 512. `campo`
 * separa los ruidos de un mismo mapa. */
static inline int ruido(const mapa *m, uint32_t campo, int x, int y, int escala, int octavas)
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
static inline int mapgen_separa(int forma)
{
	return forma == EE_MAPGEN_ISLAS || forma == EE_MAPGEN_ARCHIPIELAGO;
}

enum { R_COSTA = 1, R_COLINAS, R_RAMPA, R_LAGOS, R_ISLOTES, R_BOSQUE, R_CLASE, R_MANCHA,
	R_ONDA_X = R_MANCHA + MAX_MANCHAS, R_ONDA_Y, R_ANCHO, R_VADO, R_PLAYA, R_CAMINO,
	R_CHARCAS, R_ACANTILADO };

/* ---------------------------------------------------------------- geometria */

static inline size_t celda(const mapa *m, int x, int y)
{
	return (size_t)y * (size_t)m->lado + (size_t)x;
}

/* 1 si el vertice (x, y) esta en el mapa. */
static inline int hay_vertice(const mapa *m, int x, int y)
{
	int i = x + y - m->alto - 1, j = y - x + m->alto;

	return i >= 0 && j >= 0 && i <= 2 * m->ancho && j <= 2 * m->alto;
}

/* 1 si la celda (x, y) esta entera en el mapa. */
static inline int hay_celda(const mapa *m, int x, int y)
{
	int i = x + y - m->alto, j = y - x + m->alto; /* su centro */

	return i >= 1 && j >= 1 && i < 2 * m->ancho && j < 2 * m->alto;
}

/* Menor y mayor altura de las esquinas de una celda que estan en el mapa. */
static inline void alturas_celda(const mapa *m, int x, int y, int *baja, int *alta)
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
static inline int distancia_inicio(const mapa *m, int inicio, int x, int y)
{
	const int *c = m->inicio[inicio];
	int di = x + y - 1 - c[0] - c[1], dj = y - x - (c[1] - c[0]);

	return raiz(di * di + dj * dj);
}

/* La del inicio mas cercano. */
static inline int distancia_menor(const mapa *m, int x, int y)
{
	int k, menor = distancia_inicio(m, 0, x, y);

	for (k = 1; k < m->n_inicios; k++)
		menor = menor_de(menor, distancia_inicio(m, k, x, y));
	return menor;
}

/* 1 si dos bases son de bandos distintos. */
static inline int son_rivales(const mapa *m, int a, int b)
{
	return a != b && (!m->bando[a] || m->bando[a] != m->bando[b]);
}

/* 1 si por la celda se puede andar: seca y sin risco. */
static inline int caminable(const mapa *m, int x, int y)
{
	int baja, alta;

	if (!hay_celda(m, x, y))
		return 0;
	alturas_celda(m, x, y, &baja, &alta);
	return baja >= 0 && alta - baja < RISCO;
}

/* ------------------------------------------------------- src/mapgen-formas.c */

/* Terrazas de las tierras altas (src/mapgen.c). */
int mapgen_terraza(int n, int rampa);

/* Altura de un vertice con el relieve de ahora, sin los sitios de inicio. */
int mapgen_altura(const mapa *m, int x, int y);

/* Lo que el llano de una base pasa de su radio en ese rumbo, en medias celdas: asi no es un
 * circulo. Nunca es negativo. */
int mapgen_vuelo_inicio(const mapa *m, int x, int y);

#endif /* EE_MAPGEN_INTERNO_H */
