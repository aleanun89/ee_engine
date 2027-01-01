/* SPDX-License-Identifier: GPL-3.0-only */
/* Tiros que se paran en una muralla; ver ee/tiro.h. */
#include "ee/tiro.h"

#include <math.h>
#include <stdlib.h>

/* Las flechas pasan por encima de las murallas porque asi se ha decidido para este motor.
 * En los datos, el cuerpo a cuerpo llega como mucho a 1,3 y el tiro mas corto, a 2. */
#define ALCANCE_CUERPO 1.5f

#define DANO_FLECHA 1u /* damage_type de arcos, ballestas y hondas */

static int de_lejos(const ee_economy_object *tirador, const ee_economy_object *objetivo)
{
	return tirador && objetivo && tirador->attack_range > ALCANCE_CUERPO && !tirador->air &&
		!objetivo->air;
}

int ee_tiro_por_encima(const ee_economy_object *tirador, const ee_economy_object *objetivo)
{
	return de_lejos(tirador, objetivo) &&
		(tirador->indirect_fire || tirador->damage_type == DANO_FLECHA);
}

int ee_tiro_rasante(const ee_economy_object *tirador, const ee_economy_object *objetivo)
{
	return de_lejos(tirador, objetivo) && !ee_tiro_por_encima(tirador, objetivo);
}

int ee_tiro_cortado(float a0, float b0, float a1, float b1, ee_tiro_para para, void *datos,
		int *cx, int *cy)
{
	int x = (int)floorf(a0), y = (int)floorf(b0);
	int nx = abs((int)floorf(a1) - x), ny = abs((int)floorf(b1) - y);
	int sx = a1 > a0 ? 1 : -1, sy = b1 > b0 ? 1 : -1;
	float da = fabsf(a1 - a0), db = fabsf(b1 - b0);
	/* lo que falta en cada eje hasta el siguiente borde de celda */
	float ta = sx > 0 ? (float)(x + 1) - a0 : a0 - (float)x;
	float tb = sy > 0 ? (float)(y + 1) - b0 : b0 - (float)y;

	while (nx + ny > 1) {
		/* multiplicado por da * db, para no dividir */
		if (ny == 0 || (nx > 0 && ta * db <= tb * da)) {
			x += sx;
			ta += 1.0f;
			nx--;
		} else {
			y += sy;
			tb += 1.0f;
			ny--;
		}
		if (para(datos, x, y)) {
			*cx = x;
			*cy = y;
			return 1;
		}
	}
	return 0;
}
