/* SPDX-License-Identifier: GPL-3.0-only */
/* Miniaturas de unidades y edificios: los retratos de los botones del juego, leidos
 * de la copia del usuario. db/dbbuttons.dat trae filas con el nombre y la textura de
 * cada boton, y dbobjects.dat dice cual es el de cada objeto. */
#include <stdlib.h>
#include <string.h>

#include "ee/ee.h"
#include "ee-play-poderes.h"
#include "ee-play-religion.h"

#define BOTON_FILA 224u
#define BOTON_TEXTURA 100u
#define BOTON_NOMBRE_MAX 100u
/* La granja y el granero llevan el mismo retrato en los datos: a la granja se le pone el del
 * boton de replantar, que si se distingue. */
#define BOTON_REPLANTAR 19u

/* Retrato del boton `boton` en `img`. 0 si se ha podido cargar. */
static int carga_retrato(play_game *g, const unsigned char *filas, uint32_t n, uint32_t boton,
		ee_image *img)
{
	char nombre[BOTON_NOMBRE_MAX + 1], *punto, *barra;
	int archivo, idx;

	if (boton >= n)
		return -1;
	memcpy(nombre, filas + (size_t)boton * BOTON_FILA + BOTON_TEXTURA, BOTON_NOMBRE_MAX);
	nombre[BOTON_NOMBRE_MAX] = '\0';
	if (!nombre[0])
		return -1;
	/* la expansion pone la extension en unos si y en otros no */
	punto = strrchr(nombre, '.');
	if (punto && !strcmp(punto, ".sst"))
		*punto = '\0';
	/* viene como "textures\\nombre"; el buscador quiere solo el nombre */
	barra = strrchr(nombre, '\\');
	idx = busca_textura(g, barra ? barra + 1 : nombre, &archivo);
	return idx < 0 ? -1 : carga_textura_entrada(archivo_de(g, archivo), idx, 0, img);
}

/* Carga las de todo lo que se puede entrenar o construir. Sin ellas el HUD usa sus
 * iconos. */
void prepara_miniaturas(play_game *g)
{
	void *datos = NULL;
	size_t size = 0;
	const unsigned char *bytes;
	uint32_t n, id;
	ee_sk_match reglas; /* solo para saber que objetos se usan */
	int k;
	int archivo, idx = busca_entrada(g, "db/dbbuttons.dat", &archivo);

	if (!g->has_economy || idx < 0 ||
		ee_ssa_read(archivo_de(g, archivo), (uint32_t)idx, &datos, &size) != 0)
		return;
	ee_sk_init(&reglas, &g->economy, 1.0f, 1.0f, 1.0f);
	if (g->has_religion)
		(void)ee_sk_set_religion(&reglas, &g->religion);
	if (g->has_techtree)
		ee_sk_set_techtree(&reglas, &g->techtree);
	bytes = (const unsigned char *)datos;
	n = size >= 4 ? (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 |
		(uint32_t)bytes[3] << 24 : 0;
	if (n > 0 && n < 100000 && size == 4 + (size_t)n * BOTON_FILA) {
		/* detras de los objetos, los botones de las calamidades y los de los poderes */
		uint32_t ofertas[EE_HUD_OFERTAS];

		/* y al final, los de las tecnologias */
		g->primera_tec = g->economy.n_objects + RELIGION_BOTONES + PODERES_BOTONES;
		g->n_tec_miniatura = g->has_techtree ?
			(uint32_t)ee_sk_research_offers(&reglas, ofertas, EE_HUD_OFERTAS) : 0;
		g->n_miniaturas = g->primera_tec + g->n_tec_miniatura;
		g->miniaturas = (ee_image *)ee_calloc(g->n_miniaturas, sizeof *g->miniaturas);
		for (id = 1; id < g->economy.n_objects; id++) {
			const ee_economy_object *o = ee_economy_get(&g->economy, id);

			if (o && (ee_sk_rule_of(&reglas, id) || ee_sk_power_of(id) ||
				id == EE_MERCHANT_LOOK_NEW_ID) &&
				carga_retrato(g, bytes + 4, n, id == EE_SK_FARM_ID ? BOTON_REPLANTAR :
					o->button_id, &g->miniaturas[id]) != 0)
				memset(&g->miniaturas[id], 0, sizeof g->miniaturas[id]);
		}
		g->tec_miniatura = (uint32_t *)ee_calloc(g->n_tec_miniatura + 1u,
			sizeof *g->tec_miniatura);
		for (id = 0; id < g->n_tec_miniatura; id++) {
			const ee_tech_node *node = ee_techtree_get(&g->techtree, ofertas[id]);
			ee_image *img = &g->miniaturas[g->primera_tec + id];

			g->tec_miniatura[id] = ofertas[id];
			if (!node || carga_retrato(g, bytes + 4, n, node->button_id, img) != 0)
				memset(img, 0, sizeof *img);
		}
		for (k = 0; k < PODERES_BOTONES; k++) {
			id = g->economy.n_objects + RELIGION_BOTONES + (uint32_t)k;
			if (carga_retrato(g, bytes + 4, n, poderes_fila_boton[k], &g->miniaturas[id]) != 0)
				memset(&g->miniaturas[id], 0, sizeof g->miniaturas[id]);
		}
		for (k = 0; g->has_religion && k < RELIGION_BOTONES; k++) {
			id = g->economy.n_objects + (uint32_t)k;
			if (carga_retrato(g, bytes + 4, n, religion_fila_boton[k], &g->miniaturas[id]) != 0)
				memset(&g->miniaturas[id], 0, sizeof g->miniaturas[id]);
		}
	}
	free(datos);
	ee_sk_free(&reglas);
}

void libera_miniaturas(play_game *g)
{
	uint32_t i;

	for (i = 0; i < g->n_miniaturas; i++)
		if (g->miniaturas[i].px)
			ee_image_free(&g->miniaturas[i]);
	free(g->miniaturas);
	free(g->tec_miniatura);
	g->tec_miniatura = NULL;
	g->n_tec_miniatura = 0;
	g->miniaturas = NULL;
	g->n_miniaturas = 0;
}

uint32_t miniatura_tecnologia(const play_game *g, uint32_t tech_id)
{
	uint32_t i;

	for (i = 0; i < g->n_tec_miniatura; i++)
		if (g->tec_miniatura[i] == tech_id)
			return g->primera_tec + i;
	return UINT32_MAX;
}

const ee_image *miniatura_de(const play_game *g, uint32_t object_id)
{
	if (object_id == EE_SK_MERCHANT_ID) /* es propio: lleva el del barco que imita */
		object_id = EE_MERCHANT_LOOK_NEW_ID;
	return object_id < g->n_miniaturas && g->miniaturas[object_id].px ?
		&g->miniaturas[object_id] : NULL;
}
