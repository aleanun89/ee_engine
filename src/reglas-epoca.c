/* SPDX-License-Identifier: GPL-3.0-only */
/* Avance de epoca, variantes de partida y reservas iniciales; ver ee/reglas-epoca.h. */
#include "ee/reglas-epoca.h"

#include "ee/ee.h"

#include <stdlib.h>
#include <string.h>

/* dbgamevariant.dat y dbstartingresources.dat: contador y filas fijas. */
#define VARIANTE_FILA 276u
#define VARIANTE_AVANCE 208u
#define RESERVAS_FILA 132u
#define RESERVAS_CANTIDADES 112u
#define FILA_ID 100u

/* Familias de dbfamily.dat. */
#define FAMILIA_TORRE 37u
#define FAMILIA_MURALLA 44u

#define ID_CASA 37u
#define ID_GRANJA 42u
#define ID_GRANERO 52u
#define ID_GRANERO_MEJORADO 698u

static float lee_f32(const unsigned char *p)
{
	uint32_t bits = ee_u32(p);
	float v;

	memcpy(&v, &bits, sizeof v);
	return v;
}

/* Archivo entero, si son filas de ese tamano, y posicion de la que lleva el identificador;
 * NULL si no la hay. Lo libera quien llama. */
static unsigned char *busca_fila(ee_ssa *archive, const char *ruta, size_t fila, uint32_t id,
		size_t *donde)
{
	int indice = archive ? ee_ssa_find(archive, ruta) : -1;
	void *datos = NULL;
	const unsigned char *b;
	size_t n = 0;
	uint32_t i;

	if (indice < 0 || ee_ssa_read(archive, (uint32_t)indice, &datos, &n) != 0) {
		free(datos);
		return NULL;
	}
	b = (const unsigned char *)datos;
	if (n >= 4 && ee_u32(b) <= 1000u && n == 4 + (size_t)ee_u32(b) * fila)
		for (i = 0; i < ee_u32(b); i++) {
			*donde = 4 + (size_t)i * fila;
			if (ee_u32(b + *donde + FILA_ID) == id)
				return (unsigned char *)datos;
		}
	free(datos);
	return NULL;
}

int ee_variante_carga(ee_ssa *archive, uint32_t id, ee_variante *out)
{
	unsigned char *datos;
	size_t donde = 0;
	int k, rc = 0;

	for (k = 0; k < EE_VARIANTE_AVANCES; k++)
		out->avance[k] = 1.0f;
	datos = busca_fila(archive, "db/dbgamevariant.dat", VARIANTE_FILA, id, &donde);
	if (!datos)
		return -1;
	for (k = 0; k < EE_VARIANTE_AVANCES; k++) {
		float parte = lee_f32(datos + donde + VARIANTE_AVANCE + 4u * (size_t)k);

		if (parte >= 0.0f && parte <= 10.0f)
			out->avance[k] = parte;
		else
			rc = -1;
	}
	free(datos);
	return rc;
}

int ee_reservas_carga(ee_ssa *archive, uint32_t id, float out[EE_TECHTREE_RESOURCES])
{
	unsigned char *datos;
	size_t donde = 0;
	int k;

	for (k = 0; k < EE_TECHTREE_RESOURCES; k++)
		out[k] = 0.0f;
	datos = busca_fila(archive, "db/dbstartingresources.dat", RESERVAS_FILA, id, &donde);
	if (!datos)
		return -1;
	/* en el orden de EE_RESOURCE_*, de comida a hierro */
	for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++)
		out[k] = (float)ee_u32(datos + donde + RESERVAS_CANTIDADES +
			4u * (size_t)(k - EE_RESOURCE_FOOD));
	free(datos);
	return 0;
}

int ee_epoca_cuenta(uint32_t object_id, uint32_t familia)
{
	return familia != FAMILIA_TORRE && familia != FAMILIA_MURALLA && object_id != ID_CASA &&
		object_id != ID_GRANJA && object_id != ID_GRANERO && object_id != ID_GRANERO_MEJORADO;
}

void ee_epoca_coste(const ee_tech_node *fila, const ee_variante *v, int avances,
		float coste[EE_TECHTREE_RESOURCES])
{
	float parte = v && avances >= 0 && avances < EE_VARIANTE_AVANCES ? v->avance[avances] : 1.0f;
	int k;

	for (k = 0; k < EE_TECHTREE_RESOURCES; k++)
		coste[k] = fila ? (float)fila->cost[k] * parte : 0.0f;
}

int ee_epoca_estado(const ee_tech_node *fila, int en_curso, int hay_centro, int nuevos,
		const float coste[EE_TECHTREE_RESOURCES], const float reservas[EE_TECHTREE_RESOURCES])
{
	int k;

	if (en_curso)
		return EE_EPOCA_EN_CURSO;
	if (!fila)
		return EE_EPOCA_ULTIMA;
	if (!hay_centro)
		return EE_EPOCA_SIN_CENTRO;
	if (nuevos < 0 || (uint32_t)nuevos < fila->advance_buildings)
		return EE_EPOCA_FALTAN_EDIFICIOS;
	for (k = 0; k < EE_TECHTREE_RESOURCES; k++)
		if (reservas[k] < coste[k])
			return EE_EPOCA_FALTAN_RECURSOS;
	return EE_EPOCA_OK;
}

void ee_avance_empieza(ee_avance *a, int edificio, float segundos,
		const float coste[EE_TECHTREE_RESOURCES])
{
	a->en_curso = 1;
	a->edificio = edificio;
	a->total = a->falta = segundos > 0.0f ? segundos : 0.0f;
	memcpy(a->pagado, coste, sizeof a->pagado);
}

int ee_avance_paso(ee_avance *a, float dt, int en_pie)
{
	if (!a->en_curso)
		return EE_AVANCE_NADA;
	if (!en_pie) {
		a->en_curso = 0;
		return EE_AVANCE_ANULADO;
	}
	a->falta -= dt;
	if (a->falta > 0.0f)
		return EE_AVANCE_SIGUE;
	a->falta = 0.0f;
	a->en_curso = 0;
	return EE_AVANCE_COMPLETO;
}

int ee_avance_anula(ee_avance *a)
{
	if (!a->en_curso)
		return 0;
	a->en_curso = 0;
	return 1;
}
