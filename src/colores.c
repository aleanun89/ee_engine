/* SPDX-License-Identifier: GPL-3.0-only */
/* Colores de los jugadores; ver ee/colores.h. */
#include "ee/colores.h"

#include "ee/alianzas.h"
#include "ee/ee.h"

#include <stdlib.h>
#include <string.h>

/* dbcolortable.dat: contador y filas de 168 bytes. */
#define FILA 168u
#define FILA_ID 100u     /* el del jugador, desde 1 */
#define FILA_ORDEN 104u  /* desde 0 */
#define FILA_COLOR 108u  /* 3 x f32 de 0 a 1; detras va otro, mas claro en algunas filas */

static const uint32_t propios[EE_COLORES_JUGADORES] = {
	0x2f6fe0u, 0xd83a2eu, 0xf2d024u, 0xd23cc8u, 0xf08a1cu, 0x2f9e3cu, 0x3fd6e0u, 0x7a1616u,
	0x4a4a4au, 0x5a2490u, 0x9a9a9au, 0xf4f4f4u, 0xfaf884u, 0xa4e83cu, 0x9fb4ffu, 0xffa6c8u
};

static const char *const nombres[EE_COLORES_JUGADORES] = {
	"Azul", "Rojo", "Amarillo", "Magenta", "Naranja", "Verde", "Cian", "Granate",
	"Gris oscuro", "Morado", "Gris", "Gris claro", "Crema", "Lima", "Azul claro", "Rosa"
};

void ee_colores_propios(ee_colores *c)
{
	memcpy(c->color, propios, sizeof c->color);
}

static float lee_f32(const unsigned char *p)
{
	uint32_t bits = ee_u32(p);
	float v;

	memcpy(&v, &bits, sizeof v);
	return v;
}

/* 0xRRGGBB, o -1 si algun canal no esta entre 0 y 1. */
static long a_color(const float rgb[3])
{
	long color = 0;
	int k;

	for (k = 0; k < 3; k++) {
		if (!(rgb[k] >= 0.0f && rgb[k] <= 1.0f))
			return -1;
		color = color << 8 | (long)(rgb[k] * 255.0f + 0.5f);
	}
	return color;
}

int ee_colores_carga(ee_ssa *archivo, ee_colores *c)
{
	int indice = archivo ? ee_ssa_find(archivo, "db/dbcolortable.dat") : -1, j, leidos = 0;
	void *datos = NULL;
	size_t n = 0;

	ee_colores_propios(c);
	if (indice < 0 || ee_ssa_read(archivo, (uint32_t)indice, &datos, &n) != 0) {
		free(datos);
		return 0;
	}
	for (j = 0; j < EE_COLORES_JUGADORES && n >= 4; j++) {
		const unsigned char *fila = (const unsigned char *)datos + 4 + (size_t)j * FILA;
		float rgb[3];
		long color;
		int k;

		if ((uint32_t)j >= ee_u32(datos) || 4 + ((size_t)j + 1) * FILA > n)
			break;
		if (ee_u32(fila + FILA_ID) != (uint32_t)j + 1 || ee_u32(fila + FILA_ORDEN) != (uint32_t)j)
			continue;
		for (k = 0; k < 3; k++)
			rgb[k] = lee_f32(fila + FILA_COLOR + 4u * (size_t)k);
		color = a_color(rgb);
		if (color < 0)
			continue;
		c->color[j] = (uint32_t)color;
		leidos++;
	}
	free(datos);
	return leidos;
}

const char *ee_colores_nombre(int jugador)
{
	return jugador >= 0 && jugador < EE_COLORES_JUGADORES ? nombres[jugador] : "";
}

int ee_colores_distancia(uint32_t a, uint32_t b)
{
	long ra = (long)(a >> 16 & 255u), rb = (long)(b >> 16 & 255u), rojo = (ra + rb) / 2;
	long dr = ra - rb, dg = (long)(a >> 8 & 255u) - (long)(b >> 8 & 255u);
	long db = (long)(a & 255u) - (long)(b & 255u);
	/* el ojo distingue mejor los verdes, y los azules cuanto menos rojo hay */
	long d2 = ((512 + rojo) * dr * dr >> 8) + 4 * dg * dg + ((767 - rojo) * db * db >> 8);
	int raiz = 0;

	while ((long)(raiz + 1) * (raiz + 1) <= d2)
		raiz++;
	return raiz;
}

int ee_colores_busca(const ee_colores *c, const float rgb[3])
{
	long color = a_color(rgb);
	int j, mejor = 0;

	for (j = 1; j < EE_COLORES_JUGADORES && color >= 0; j++)
		if (ee_colores_distancia(c->color[j], (uint32_t)color) <
			ee_colores_distancia(c->color[mejor], (uint32_t)color))
			mejor = j;
	return mejor;
}

uint32_t ee_colores_relacion(int relacion, int propio)
{
	if (propio)
		return 0x4a9bf5u; /* los dos que ya usa ee-play con dos jugadores */
	return relacion == EE_REL_ENEMIGO ? 0xe8503fu : relacion == EE_REL_ALIADO ? 0xf5dc4au : 0xb4b4b4u;
}
