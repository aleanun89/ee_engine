/* SPDX-License-Identifier: GPL-3.0-only */
/* Zonas protegidas; ver ee/zonas.h. */
#include "ee/zonas.h"

#include "ee/ee.h"
#include "ee/religion.h"

#include <stdlib.h>
#include <string.h>

#define CASILLA 8.0f
#define CASILLAS_MAX 512

/* EL UNICO SITIO en el que se dice de que protege cada edificio. */
const ee_zonas_regla ee_zonas_reparto[EE_ZONAS_REGLAS] = {
	{ EE_AREA_TEMPLO, EE_PROTEGE_CALAMIDAD, EE_PROTEGE_CALAMIDAD },
	{ EE_AREA_UNIVERSIDAD, EE_PROTEGE_CONVERSION, 0 }
};

void ee_zonas_free(ee_zonas *z)
{
	free(z->zonas);
	free(z->inicio);
	free(z->lista);
	memset(z, 0, sizeof *z);
}

void ee_zonas_vacia(ee_zonas *z)
{
	z->n = 0;
	z->ancho = z->alto = 0;
}

static const ee_zonas_regla *regla_de(const ee_zonas_regla *reglas, uint32_t area)
{
	int k;

	if (!reglas)
		reglas = ee_zonas_reparto;
	for (k = 0; k < EE_ZONAS_REGLAS; k++)
		if (reglas[k].area == area)
			return &reglas[k];
	return NULL;
}

unsigned ee_zonas_protege(const ee_zonas_regla *reglas, uint32_t area)
{
	const ee_zonas_regla *r = regla_de(reglas, area);

	return r ? r->protege : 0;
}

float ee_zonas_radio(float radio_area, uint32_t lado_huella)
{
	return radio_area > 0.0f ? radio_area + 0.5f * (float)lado_huella : 0.0f;
}

void ee_zonas_pon(ee_zonas *z, const ee_zonas_regla *reglas, uint32_t area, int equipo, float x,
		float y, float radio)
{
	const ee_zonas_regla *r = regla_de(reglas, area);
	ee_zona *nueva;

	if (!r || !(radio > 0.0f) || equipo < 0 || equipo > 15)
		return;
	if (z->n == z->caben) {
		z->caben = z->caben ? z->caben * 2 : 16;
		z->zonas = (ee_zona *)ee_realloc(z->zonas, z->caben * sizeof *z->zonas);
	}
	nueva = &z->zonas[z->n++];
	nueva->x = x;
	nueva->y = y;
	nueva->radio = radio;
	nueva->equipo = equipo;
	nueva->area = area;
	nueva->protege = r->protege;
	nueva->a_todos = r->a_todos;
	z->ancho = z->alto = 0; /* hay que volver a prepararlas */
}

/* Casilla de una coordenada; lo de fuera del mapa va a las del borde. */
static int casilla(float v, int cuantas)
{
	if (!(v > 0.0f))
		return 0;
	return v >= (float)cuantas * CASILLA ? cuantas - 1 : (int)(v / CASILLA);
}

static int cuantas_casillas(float lado)
{
	if (!(lado > CASILLA))
		return 1;
	return lado >= CASILLA * (float)CASILLAS_MAX ? CASILLAS_MAX : (int)(lado / CASILLA) + 1;
}

void ee_zonas_prepara(ee_zonas *z, float ancho, float alto)
{
	int vuelta, c, total;
	size_t i;

	z->ancho = cuantas_casillas(ancho);
	z->alto = cuantas_casillas(alto);
	total = z->ancho * z->alto;
	z->inicio = (int *)ee_realloc(z->inicio, ((size_t)total + 1) * sizeof *z->inicio);
	memset(z->inicio, 0, ((size_t)total + 1) * sizeof *z->inicio);
	/* primero se cuentan y luego se reparten, de atras adelante para que queden en orden */
	for (vuelta = 0; vuelta < 2; vuelta++) {
		for (i = z->n; i-- > 0;) {
			const ee_zona *a = &z->zonas[i];
			int x0 = casilla(a->x - a->radio, z->ancho), x1 = casilla(a->x + a->radio, z->ancho);
			int y0 = casilla(a->y - a->radio, z->alto), y1 = casilla(a->y + a->radio, z->alto);
			int x, y;

			for (y = y0; y <= y1; y++)
				for (x = x0; x <= x1; x++) {
					int *donde = &z->inicio[y * z->ancho + x];

					if (vuelta == 0)
						(*donde)++;
					else
						z->lista[--*donde] = (int)i;
				}
		}
		if (vuelta)
			break;
		for (c = 1; c <= total; c++)
			z->inicio[c] += z->inicio[c - 1];
		if ((size_t)z->inicio[total] > z->caben_lista) {
			z->caben_lista = (size_t)z->inicio[total];
			z->lista = (int *)ee_realloc(z->lista, z->caben_lista * sizeof *z->lista);
		}
	}
}

static int busca(const ee_zonas *z, float x, float y, unsigned bandos, unsigned de_que)
{
	int c, k;

	if (z->n == 0 || z->ancho == 0)
		return -1;
	c = casilla(y, z->alto) * z->ancho + casilla(x, z->ancho);
	for (k = z->inicio[c]; k < z->inicio[c + 1]; k++) {
		const ee_zona *a = &z->zonas[z->lista[k]];
		float dx = x - a->x, dy = y - a->y;

		if ((a->protege & de_que) && dx * dx + dy * dy <= a->radio * a->radio &&
			((a->a_todos & de_que) || (bandos & (1u << a->equipo))))
			return z->lista[k];
	}
	return -1;
}

int ee_zonas_conversion(const ee_zonas *z, float x, float y, unsigned bandos)
{
	return busca(z, x, y, bandos, EE_PROTEGE_CONVERSION);
}

int ee_zonas_calamidad(const ee_zonas *z, float x, float y, unsigned bandos)
{
	return busca(z, x, y, bandos, EE_PROTEGE_CALAMIDAD);
}
