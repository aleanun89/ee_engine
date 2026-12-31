/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: murallas y puertas. */
#include "ee/walls.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const int ee_muro_dir[8][2] = {
	{ 0, 1 }, { 1, 1 }, { 1, 0 }, { 1, -1 },
	{ 0, -1 }, { -1, -1 }, { -1, 0 }, { -1, 1 }
};

unsigned ee_muro_enlaces(ee_muro_hay hay, void *datos, int x, int y)
{
	unsigned vecinas = 0, enlaces;
	int d;

	for (d = 0; d < 8; d++)
		if (hay(datos, x + ee_muro_dir[d][0], y + ee_muro_dir[d][1]))
			vecinas |= 1u << d;
	enlaces = vecinas & 0x55u; /* los lados */
	for (d = 1; d < 8; d += 2)
		if ((vecinas & (1u << d)) && !(vecinas & (1u << (d - 1))) &&
			!(vecinas & (1u << ((d + 1) % 8))))
			enlaces |= 1u << d;
	return enlaces;
}

int ee_muro_pieza(unsigned enlaces, int *dir)
{
	int d;

	for (d = 0; d < 4; d++)
		if (enlaces == (0x11u << d)) {
			*dir = d;
			return d % 2 ? EE_MURO_DIAGONAL : EE_MURO_RECTO;
		}
	*dir = 0;
	return EE_MURO_CONECTOR;
}

size_t ee_muro_linea(int x0, int y0, int x1, int y1, int (*celdas)[2], size_t max)
{
	int dx = x1 - x0, dy = y1 - y0;
	int ax = abs(dx), ay = abs(dy);
	int sx = (dx > 0) - (dx < 0), sy = (dy > 0) - (dy < 0);
	int recto = abs(ax - ay), total = ax > ay ? ax : ay, i;
	size_t n = 0;

	/* primero el tramo recto y luego el diagonal */
	for (i = 0; i <= total; i++) {
		if (n < max) {
			celdas[n][0] = x0;
			celdas[n][1] = y0;
			n++;
		}
		if (i < recto) {
			if (ax > ay)
				x0 += sx;
			else
				y0 += sy;
		} else {
			x0 += sx;
			y0 += sy;
		}
	}
	return n;
}

int ee_muro_sitio_puerta(ee_muro_hay hay, void *datos, int x, int y,
		int celdas[EE_PUERTA_CELDAS][2])
{
	/* cuantas celdas quedan por detras de la pedida: primero, centrada */
	static const int detras[EE_PUERTA_CELDAS] = { 2, 1, 3, 0, 4 };
	int i, j, d;

	if (!hay(datos, x, y))
		return -1;
	for (i = 0; i < EE_PUERTA_CELDAS; i++)
		for (d = 0; d < 4; d++) {
			int dx = ee_muro_dir[d][0], dy = ee_muro_dir[d][1];

			for (j = 0; j < EE_PUERTA_CELDAS; j++) {
				unsigned enlaces, linea = 0x11u << d;

				celdas[j][0] = x + (j - detras[i]) * dx;
				celdas[j][1] = y + (j - detras[i]) * dy;
				if (!hay(datos, celdas[j][0], celdas[j][1]))
					break;
				enlaces = ee_muro_enlaces(hay, datos, celdas[j][0], celdas[j][1]);
				/* las puntas pueden ser el final de la muralla */
				if (j == 0 || j == EE_PUERTA_CELDAS - 1) {
					if (enlaces & ~linea)
						break;
				} else if (enlaces != linea) {
					break;
				}
			}
			if (j == EE_PUERTA_CELDAS)
				return d;
		}
	return -1;
}

void ee_muro_dir_rejilla(int dir, float *x, float *y)
{
	/* x = (X + Y) / 2, y = (Y - X) / 2: el marco del juego va girado 45 grados.
	 * Constantes, para que 32 y 64 bits coincidan. */
	static const float r = 0.70710678f;
	const int dx = ee_muro_dir[dir & 7][0], dy = ee_muro_dir[dir & 7][1];
	int gx = dx + dy, gy = dy - dx;

	*x = gx && gy ? (float)gx * r : (float)((gx > 0) - (gx < 0));
	*y = gx && gy ? (float)gy * r : (float)((gy > 0) - (gy < 0));
}

int ee_muro_modelo(const char *recto, int pieza, char *out, size_t size)
{
	static const char *const prefijos[3] = { "models/bld_wall_", "models/bld_gates_",
		"models/bld_gate_" };
	int i, n;

	for (i = 0; i < 3; i++) {
		size_t largo = strlen(prefijos[i]);
		const char *base = i == 0 && pieza == EE_MURO_CONECTOR ? "models/bld_connector_" :
			i == 0 ? "models/bld_wall_diag_" : "models/bld_gates_diag_";

		if (strncmp(recto, prefijos[i], largo) != 0)
			continue;
		if (pieza == EE_MURO_RECTO || (i > 0 && pieza == EE_MURO_CONECTOR))
			n = snprintf(out, size, "%s", recto);
		else
			n = snprintf(out, size, "%s%s", base, recto + largo);
		return n < 0 || (size_t)n >= size ? -1 : 0;
	}
	return -1;
}
