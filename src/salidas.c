/* SPDX-License-Identifier: GPL-3.0-only */
/* Puntos de salida alrededor del mapa; ver ee/salidas.h. */
#include "ee/salidas.h"

#include <stddef.h>

/* Lo que se deja hasta el borde, en partes del lado. Con dos jugadores, un cuarto. */
#define MARGEN_DOS 0.25f
#define MARGEN 0.15f
/* Hueco entre dos vecinos del mismo bando y de bandos distintos. */
#define HUECO_ALIADO 2
#define HUECO_RIVAL 3

/* Punto a `t` (0 a 1) del recorrido por un cuadrado de lado 1, empezando en la mitad del
 * lado izquierdo y hacia arriba. */
static void en_el_borde(float t, float *x, float *y)
{
	float s = 4.0f * t + 0.5f;

	if (s >= 4.0f)
		s -= 4.0f;
	if (s < 1.0f) {
		*x = 0.0f;
		*y = 1.0f - s;
	} else if (s < 2.0f) {
		*x = s - 1.0f;
		*y = 0.0f;
	} else if (s < 3.0f) {
		*x = 1.0f;
		*y = s - 2.0f;
	} else {
		*x = 4.0f - s;
		*y = 1.0f;
	}
}

int ee_salidas(float ancho, float alto, const int *bando, int n, unsigned giro,
		float salida[][2])
{
	int orden[EE_SALIDAS_MAX], puesto[EE_SALIDAS_MAX] = { 0 }, j, k, van = 0, total = 0, paso = 0;
	float margen = n == 2 ? MARGEN_DOS : MARGEN;

	if (n < 2 || n > EE_SALIDAS_MAX || !(ancho > 0.0f) || !(alto > 0.0f))
		return -1;
	/* los bandos, por orden de aparicion, con los suyos detras */
	for (j = 0; j < n; j++)
		for (k = j; k < n; k++)
			if (!puesto[k] && (k == j || (bando && bando[j] > 0 && bando[k] == bando[j]))) {
				orden[van++] = k;
				puesto[k] = 1;
			} else if (k == j) {
				break; /* ya fue con los suyos */
			}
	for (j = 0; j < n; j++) {
		int a = orden[j], b = orden[(j + 1) % n];

		total += bando && bando[a] > 0 && bando[a] == bando[b] ? HUECO_ALIADO : HUECO_RIVAL;
	}
	for (j = 0; j < n; j++) {
		int a = orden[j], b = orden[(j + 1) % n];
		float t = (float)paso / (float)total, x, y;

		if (n > 2) {
			/* de 64 sitios del recorrido, el que toque */
			t += (float)(giro % 64u) / 64.0f;
			if (t >= 1.0f)
				t -= 1.0f;
		}
		en_el_borde(t, &x, &y);
		salida[a][0] = ancho * (margen + (1.0f - 2.0f * margen) * x);
		salida[a][1] = alto * (margen + (1.0f - 2.0f * margen) * y);
		paso += bando && bando[a] > 0 && bando[a] == bando[b] ? HUECO_ALIADO : HUECO_RIVAL;
	}
	return 0;
}

int ee_salidas_caben(float ancho, float alto)
{
	int n;

	for (n = EE_SALIDAS_MAX; n > 2; n--) {
		float p[EE_SALIDAS_MAX][2], cerca = 1.0e30f;
		int j, k;

		if (ee_salidas(ancho, alto, NULL, n, 0, p) != 0)
			return 2;
		for (j = 0; j < n; j++)
			for (k = 0; k < j; k++) {
				float dx = p[j][0] - p[k][0], dy = p[j][1] - p[k][1];

				if (dx * dx + dy * dy < cerca)
					cerca = dx * dx + dy * dy;
			}
		if (cerca >= EE_SALIDAS_SEPARACION * EE_SALIDAS_SEPARACION)
			return n;
	}
	return 2;
}
