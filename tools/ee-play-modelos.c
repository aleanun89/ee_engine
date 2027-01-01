/* SPDX-License-Identifier: GPL-3.0-only */
/* Modelos .cem de ee-play: busqueda en los archivos, carga, texturas y
 * dibujo de unidades, edificios y objetos del mapa. */
#define _POSIX_C_SOURCE 200809L
#include "ee-play-navega.h"
#include "ee-play-campana.h"
#include "ee-play-efectos.h"
#include "ee-play-escena.h"
#include "ee-play-gpu.h"
#include "ee-play-poderes.h"
#include "ee-play-translucidos.h"
#include "ee/cem.h"
#include "ee/economy.h"
#include "ee/effects.h"
#include "ee/ee.h"
#include "ee/graphics.h"
#include "ee/gpu.h"
#include "ee/img.h"
#include "ee/render.h"
#include "ee/scn.h"
#include "ee/skirmish.h"
#include "ee/ssa.h"
#include "ee/sst.h"
#include "ee/techtree.h"
#include "ee/terrain.h"
#include "ee/tga.h"
#include "ee/walls.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

/* ------------------------------------------------------ modelos del mapa */

/* Archivo de datos del que salio una entrada: 0 = --assets, 1 = --also. */
ee_ssa *archivo_de(play_game *g, int archivo)
{
	return archivo ? &g->also : &g->assets;
}

/* Entrada con esa ruta en el archivo principal o, si no esta, en el auxiliar.
 * `archivo` recibe de cual salio. */
int busca_entrada(const play_game *g, const char *ruta, int *archivo)
{
	int idx = ee_ssa_find(&g->assets, ruta);

	if (idx >= 0) {
		*archivo = 0;
		return idx;
	}
	if (g->also_open && (idx = ee_ssa_find(&g->also, ruta)) >= 0) {
		*archivo = 1;
		return idx;
	}
	return -1;
}

/* Textura citada por dbgraphics.dat o por un nodo del modelo. */
int busca_textura(const play_game *g, const char *nombre, int *archivo)
{
	int idx = ee_ssa_find_texture(&g->assets, nombre);

	if (idx >= 0) {
		*archivo = 0;
		return idx;
	}
	if (g->also_open && (idx = ee_ssa_find_texture(&g->also, nombre)) >= 0) {
		*archivo = 1;
		return idx;
	}
	return -1;
}

/* Decodifica la entrada `idx` de `a` como textura (.sst o .tga). `frame` es
 * el fotograma del .sst (0 si no tiene). */
int carga_textura_entrada(ee_ssa *a, int idx, int frame, ee_image *img)
{
	void *data = NULL;
	size_t size = 0;
	const char *ext = ee_ssa_ext(a->entries[idx].path);
	int rc = -1;

	if (ee_ssa_read(a, (uint32_t)idx, &data, &size) != 0)
		return -1;
	ee_image_init(img);
	if (!strcmp(ext, ".sst")) {
		ee_sst_info info;

		if (ee_sst_parse(data, size, &info) >= 0 && info.n_frames > 0) {
			if (frame < 0 || frame >= info.n_frames)
				frame = 0;
			rc = ee_sst_decode(data, size, &info, frame, img);
		}
	} else if (!strcmp(ext, ".tga")) {
		rc = ee_tga_decode(data, size, img);
	}
	free(data);
	if (rc != 0)
		ee_image_free(img);
	else
		ee_image_build_mips(img);
	return rc;
}

/* Textura de un material de un nodo: se prueba en el archivo principal y, si
 * no esta, en el auxiliar. `frame` recibe el fotograma que le corresponde. */
static int busca_textura_material(const play_game *g, const ee_cem *m, int mat,
		const char *model_path, int *archivo, int *frame)
{
	int idx;

	*frame = 0;
	idx = ee_cem_find_material_texture(&g->assets, m, mat, model_path, frame, NULL);
	if (idx >= 0) {
		*archivo = 0;
		return idx;
	}
	if (g->also_open) {
		int f = 0;

		idx = ee_cem_find_material_texture(&g->also, m, mat, model_path, &f, NULL);
		if (idx >= 0) {
			*archivo = 1;
			*frame = f;
			return idx;
		}
	}
	return -1;
}

/* Los de las filas de animacion con modelo o textura propios, por grafico y fila. */
static play_model **g_filas;
static size_t g_n_filas;

/* La granja. Su modelo es un marco sin textura (fx_dummy_farm) y el grafico da aparte la de
 * los ocho surcos, vistos desde arriba, y la del trigo. El juego original monta el resto por
 * su cuenta; aqui, una hilera de trigo de pie en cada surco, con la altura que tienen las
 * caras verticales del marco. Donde va cada hilera sale de la textura. */
#define GRANJA_SURCOS 8
#define GRANJA_REPITE 5.0f /* veces que cabe el trigo a lo largo de un surco */

/* 1 si es una parcela: un marco a ras de suelo sin ninguna textura. */
static int es_parcela(const play_model *pm)
{
	int i, j;

	if (pm->max[2] - pm->min[2] > 0.1f * (pm->max[0] - pm->min[0]))
		return 0;
	for (i = 0; i < pm->n_nodes; i++)
		for (j = 0; j < EE_CEM_MAX_MATERIALS; j++)
			if (pm->has_tex[i][j])
				return 0;
	return 1;
}

static void rectangulo(ee_cem *m, uint32_t cual, const float esquina[4][5], const float normal[3])
{
	static const uint32_t orden[6] = { 0, 1, 2, 2, 1, 3 };
	int i;

	for (i = 0; i < 4; i++) {
		ee_cem_vertex *v = &m->verts[4 * cual + (uint32_t)i];

		memcpy(v->f, esquina[i], 3 * sizeof(float));
		memcpy(v->f + 3, normal, 3 * sizeof(float));
		v->f[6] = esquina[i][3];
		v->f[7] = esquina[i][4];
	}
	for (i = 0; i < 6; i++)
		m->indices[6 * cual + (uint32_t)i] = 4 * cual + orden[i];
}

static void malla_de_rectangulos(ee_cem *m, uint32_t n)
{
	memset(m, 0, sizeof *m);
	m->verts = ee_calloc(4 * n, sizeof *m->verts);
	m->indices = ee_calloc(6 * n, sizeof *m->indices);
	m->lod_index = ee_calloc(1, sizeof *m->lod_index);
	m->n_verts = 4 * n;
	m->n_indices = 6 * n;
	m->n_lods = 1;
	m->n_tris = m->lod_tris[0] = m->lod_main[0] = 2 * n;
	m->has_mesh = 1;
	m->radius = 0.75f;
}

static int carga_parcela(play_game *g, play_model *pm, const ee_graphic *grafico)
{
	static const float arriba[3] = { 0.0f, 0.0f, 1.0f }, frente[3] = { 0.0f, -0.6f, 0.8f };
	float x0 = pm->min[0], x1 = pm->max[0], y0 = pm->min[1], y1 = pm->max[1];
	float z0 = pm->min[2], z1 = pm->max[2];
	const float suelo[4][5] = { { x0, y1, z0, 0.0f, 0.0f }, { x0, y0, z0, 0.0f, 1.0f },
		{ x1, y1, z0, 1.0f, 0.0f }, { x1, y0, z0, 1.0f, 1.0f } };
	ee_image textura[2];
	int i, idx, archivo;

	for (i = 0; i < 2; i++) {
		archivo = 0;
		idx = grafico->extra[i][0] ? busca_textura(g, grafico->extra[i], &archivo) : -1;
		if (idx < 0 || carga_textura_entrada(archivo_de(g, archivo), idx, 0, &textura[i]) != 0) {
			if (i)
				ee_image_free(&textura[0]);
			return -1;
		}
	}
	for (i = 0; i < pm->n_nodes; i++)
		ee_cem_free(&pm->node[i]);
	pm->n_nodes = 2;
	malla_de_rectangulos(&pm->node[0], 1);
	rectangulo(&pm->node[0], 0, suelo, arriba);
	malla_de_rectangulos(&pm->node[1], GRANJA_SURCOS);
	for (i = 0; i < GRANJA_SURCOS; i++) {
		float y = y1 - (y1 - y0) * ((float)i + 0.5f) / (float)GRANJA_SURCOS;
		float u = 0.37f * (float)i; /* que no salgan todas iguales */
		const float hilera[4][5] = { { x0, y, z1, u, 0.0f }, { x0, y, z0, u, 1.0f },
			{ x1, y, z1, u + GRANJA_REPITE, 0.0f }, { x1, y, z0, u + GRANJA_REPITE, 1.0f } };

		rectangulo(&pm->node[1], (uint32_t)i, hilera, frente);
	}
	for (i = 0; i < 2; i++) {
		pm->tex[i][0] = textura[i];
		pm->has_tex[i][0] = 1;
	}
	return 0;
}

/* Lo que gira sola una pieza: lo dice su nombre, orbital_cw_375_1 u orbital_ccw_375_1. Que
 * sean grados por segundo es una suposicion: con vueltas por minuto los peces y las ratas
 * irian disparados. */
static float giro_de(const ee_cem *pieza)
{
	if (!strncmp(pieza->name, "orbital_cw_", 11))
		return -(float)strtoul(pieza->name + 11, NULL, 10);
	if (!strncmp(pieza->name, "orbital_ccw_", 12))
		return (float)strtoul(pieza->name + 12, NULL, 10);
	return 0.0f;
}

/* Carga los nodos con malla del modelo del grafico y su textura. La textura
 * citada por dbgraphics.dat manda sobre los nombres del nodo: se ha medido que
 * el nombre del nodo no siempre es una textura del archivo (por ejemplo
 * "bld_towncenter_02AT" no existe y si "bld_towncenter_02T"). */
static void carga_modelo(play_game *g, play_model *pm, const ee_graphic *grafico)
{
	const ee_anim *ataque = ee_anim_fila(efectos_datos(), grafico->id, EE_ANIM_ATAQUE);
	int golpe = ataque ? ataque->inicio + ataque->clave : 0;
	void *data = NULL;
	size_t size = 0;
	int idx, archivo = 0, n, i, k, primero = 1;

	pm->state = -1;
	idx = busca_entrada(g, grafico->model, &archivo);
	if (idx < 0 || ee_ssa_read(archivo_de(g, archivo), (uint32_t)idx, &data, &size) != 0)
		return;
	n = ee_cem_count(data, size);
	for (i = 0; i < n && pm->n_nodes < EE_PLAY_MAX_NODES; i++) {
		ee_cem nodo;

		if (ee_cem_load_chunk(data, size, i, &nodo) != 0)
			continue;
		if (!nodo.has_mesh) {
			ee_cem_free(&nodo);
			continue;
		}
		if (!pm->con_boca && ee_anim_ancla(data, size, &nodo, "attack", golpe, pm->boca) == 0)
			pm->con_boca = 1;
		pm->node[pm->n_nodes++] = nodo;
	}
	free(data);
	if (!pm->n_nodes)
		return;
	for (i = 0; i < pm->n_nodes; i++) {
		float bmin[3], bmax[3];

		pm->giro[i] = giro_de(&pm->node[i]);
		if (pm->giro[i] != 0.0f && strstr(grafico->model, "amb_fishies"))
			pm->banco = 1;
		if (ee_mesh_bounds(&pm->node[i], bmin, bmax) != 0)
			continue;
		if (primero) {
			memcpy(pm->min, bmin, sizeof pm->min);
			memcpy(pm->max, bmax, sizeof pm->max);
			primero = 0;
			continue;
		}
		for (k = 0; k < 3; k++) {
			if (bmin[k] < pm->min[k])
				pm->min[k] = bmin[k];
			if (bmax[k] > pm->max[k])
				pm->max[k] = bmax[k];
		}
	}
	if (primero)
		return;
	{
		float dx = pm->max[0] - pm->min[0];
		float dy = pm->max[1] - pm->min[1];
		float dz = pm->max[2] - pm->min[2];

		pm->radius = 0.5f * sqrtf(dx * dx + dy * dy + dz * dz);
	}
	for (i = 0; i < pm->n_nodes; i++) {
		const ee_cem *c = &pm->node[i];
		int n_mat = ee_cem_material_count(c);
		int j, n_draw = n_mat > 0 ? n_mat : 1;

		for (j = 0; j < EE_CEM_MAX_MATERIALS; j++) {
			ee_image_init(&pm->tex[i][j]);
			pm->has_tex[i][j] = 0;
		}
		for (j = 0; j < n_draw; j++) {
			int tidx = -1, tarchivo = 0, frame = 0;

			if (grafico->texture[0]) {
				tidx = busca_textura(g, grafico->texture, &tarchivo);
				if (tidx >= 0 && n_mat > 0) {
					/* el archivo lo pone dbgraphics.dat; el fotograma, el
					 * sufijo A/B del nombre de textura del material */
					int f = ee_cem_material_frame(c, j);

					frame = f < 0 ? 0 : f;
				}
			}
			if (tidx < 0 && n_mat > 0) {
				tidx = busca_textura_material(g, c, j, grafico->model, &tarchivo,
					&frame);
			}
			if (tidx < 0) {
				tidx = ee_cem_find_texture(&g->assets, c, grafico->model, NULL);
				tarchivo = 0;
				if (tidx < 0 && g->also_open) {
					tidx = ee_cem_find_texture(&g->also, c, grafico->model, NULL);
					tarchivo = 1;
				}
			}
			if (tidx >= 0 && carga_textura_entrada(archivo_de(g, tarchivo), tidx, frame,
					&pm->tex[i][j]) == 0)
				pm->has_tex[i][j] = 1;
		}
	}
	pm->parcela = es_parcela(pm);
	if (pm->parcela)
		(void)carga_parcela(g, pm, grafico);
	pm->state = 1;
}

/* Modelo de una pieza (EE_MURO_*) del grafico de un objeto en una epoca; las que
 * no son la recta solo existen en las murallas y puertas. La primera llamada lo
 * carga; las siguientes solo lo devuelven. */
static play_model *modelo_pieza(play_game *g, uint32_t object_id, unsigned epoca, int pieza)
{
	const ee_economy_object *object;
	const ee_graphic *grafico;
	uint32_t id;
	play_model *pm;

	if (!g->use_models || !g->has_economy || !g->has_graphics || !g->models)
		return NULL;
	object = ee_economy_get(&g->economy, object_id);
	if (!object)
		return NULL;
	id = ee_epoch_graphics_get(&g->graficos_epoca, object_id, epoca, object->graphic_id);
	if (id >= g->n_models)
		return NULL;
	pm = pieza == EE_MURO_RECTO ? &g->models[id] : &g->models_muro[pieza - 1][id];
	if (pm->state == 0) {
		grafico = ee_graphics_get(&g->graphics, id);
		if (!grafico || !grafico->model[0] || !g->assets_open) {
			pm->state = -1;
			g->n_models_missing++;
		} else {
			ee_graphic variante = *grafico;
			const ee_sk_rule *rule = ee_sk_rule_of(&g->skirmish, object_id);

			if (pieza != EE_MURO_RECTO && ee_muro_modelo(grafico->model, pieza,
				variante.model, sizeof variante.model) != 0)
				variante.model[0] = '\0';
			carga_modelo(g, pm, &variante);
			/* el aeropuerto trae la pista en el modelo: el origen es el hangar */
			pm->por_origen = (rule && rule->muro) || object_id == EE_SK_AIRPORT_ID;
			if (pm->state == 1)
				g->n_models_ready++;
			else
				g->n_models_missing++;
		}
	}
	return pm->state == 1 ? pm : NULL;
}

/* Modelo de un grafico cualquiera, o NULL. */
play_model *modelo_por_grafico(play_game *g, uint32_t id)
{
	const ee_graphic *grafico = ee_graphics_get(&g->graphics, id);
	play_model *pm;

	if (!grafico || !grafico->model[0] || id >= g->n_models || !g->assets_open)
		return NULL;
	pm = &g->models[id];
	if (pm->state == 0)
		carga_modelo(g, pm, grafico);
	return pm->state == 1 ? pm : NULL;
}

/* Modelo de un objeto en una epoca, o NULL. */
play_model *modelo_de_epoca(play_game *g, uint32_t object_id, unsigned epoca)
{
	return modelo_pieza(g, object_id, epoca, EE_MURO_RECTO);
}

static play_model **hueco_de_fila(const play_game *g, uint32_t id, int fila)
{
	if (id >= g->n_models || !g->assets_open)
		return NULL;
	if (!g_filas) {
		g_filas = (play_model **)ee_calloc((size_t)g->n_models * EE_ANIM_N, sizeof *g_filas);
		g_n_filas = (size_t)g->n_models * EE_ANIM_N;
	}
	return &g_filas[(size_t)id * EE_ANIM_N + (size_t)fila];
}

/* Modelo con el que se ve una fila de animacion (EE_ANIM_*) del grafico `id`. Es `base`
 * salvo que la fila traiga su modelo o su textura: la herramienta de cada oficio o la
 * chapa quemada de un tanque. */
play_model *modelo_de_fila(play_game *g, uint32_t id, int fila, play_model *base)
{
	const ee_animaciones *a = efectos_datos();
	const ee_graphic *grafico = ee_graphics_get(&g->graphics, id);
	const char *modelo, *textura;
	play_model **hueco, *pm;
	ee_graphic variante;

	if (!ee_anim_fila(a, id, fila) || !grafico || id >= g->n_models || !g->assets_open)
		return base;
	modelo = a->graficos[id]->modelo[fila];
	textura = a->graficos[id]->textura[fila];
	if ((!modelo[0] || !strcmp(modelo, grafico->model)) &&
		(!textura[0] || !strcmp(textura, grafico->texture)))
		return base;
	hueco = hueco_de_fila(g, id, fila);
	if (!*hueco) {
		pm = *hueco = (play_model *)ee_calloc(1, sizeof *pm);
		variante = *grafico;
		if (modelo[0])
			memcpy(variante.model, modelo, sizeof variante.model);
		if (textura[0])
			memcpy(variante.texture, textura, sizeof variante.texture);
		carga_modelo(g, pm, &variante);
		/* se coloca como el suyo de siempre: al cambiar de uno a otro no da saltos */
		if (pm->state == 1 && base) {
			memcpy(pm->min, base->min, sizeof pm->min);
			memcpy(pm->max, base->max, sizeof pm->max);
			pm->por_origen = base->por_origen;
		}
	}
	return (*hueco)->state == 1 ? *hueco : base;
}

/* Los restos de una maquina que no trae su muerte: ella misma con la chapa quemada que
 * llevan en los datos las que si (gen_deathT). Ocupa el sitio de la fila que no usa nadie. */
play_model *modelo_quemado(play_game *g, uint32_t id, play_model *base)
{
	const ee_graphic *grafico = ee_graphics_get(&g->graphics, id);
	play_model **hueco = hueco_de_fila(g, id, EE_ANIM_6);
	ee_graphic variante;

	if (!hueco || !grafico || !grafico->model[0])
		return base;
	if (!*hueco) {
		*hueco = (play_model *)ee_calloc(1, sizeof **hueco);
		variante = *grafico;
		snprintf(variante.texture, sizeof variante.texture, "textures/gen_deathT");
		carga_modelo(g, *hueco, &variante);
	}
	return (*hueco)->state == 1 ? *hueco : base;
}

play_model *modelo_con_fichero(play_game *g, uint32_t id, const char *fichero,
		const unsigned char tinte[3])
{
	const ee_graphic *grafico = ee_graphics_get(&g->graphics, id);
	play_model **hueco = hueco_de_fila(g, id, EE_ANIM_6);
	ee_graphic variante;
	ee_image *img;
	size_t i;

	if (!hueco || !grafico)
		return NULL;
	if (!*hueco) {
		*hueco = (play_model *)ee_calloc(1, sizeof **hueco);
		variante = *grafico;
		snprintf(variante.model, sizeof variante.model, "%s", fichero);
		carga_modelo(g, *hueco, &variante);
		img = &(*hueco)->tex[0][0];
		if ((*hueco)->state == 1 && (*hueco)->has_tex[0][0]) {
			for (i = 0; i < (size_t)img->width * (size_t)img->height * 4; i++)
				if (i % 4 < 3)
					img->px[i] = (unsigned char)(img->px[i] * tinte[i % 4] / 255);
			(void)ee_image_build_mips(img);
		}
	}
	return (*hueco)->state == 1 ? *hueco : NULL;
}

/* Grafico con el que se ve una entidad: el de la epoca de su equipo o, si ese no tiene
 * modelo, el de siempre. */
uint32_t grafico_entidad(play_game *g, const ee_sk_entity *e)
{
	const ee_economy_object *o = g->has_economy ? ee_economy_get(&g->economy, e->type_id) : NULL;
	unsigned epoca = e->team >= 0 && e->team < EE_SK_TEAMS ? g->skirmish.epoch[e->team] : 0;

	if (!o)
		return EE_GRAPHICS_ID_INVALID;
	if (!modelo_pieza(g, e->type_id, epoca, EE_MURO_RECTO))
		epoca = 0;
	return ee_epoch_graphics_get(&g->graficos_epoca, e->type_id, epoca, o->graphic_id);
}

/* Modelo del grafico de un objeto de dbobjects.dat, el de la primera epoca, o
 * NULL si no hay. */
play_model *modelo_de(play_game *g, uint32_t object_id)
{
	return modelo_pieza(g, object_id, 0, EE_MURO_RECTO);
}

/* Modelo de una entidad: el de la epoca de su equipo y, en las murallas y
 * puertas, el de su pieza. Si el de la epoca no se puede cargar, el de siempre. */
play_model *modelo_entidad(play_game *g, const ee_sk_entity *e)
{
	unsigned epoca = e->team >= 0 && e->team < EE_SK_TEAMS ? g->skirmish.epoch[e->team] : 0;
	uint32_t id = ee_sk_is_merchant(e) ? ee_sk_merchant_look(&g->skirmish, e->team) : e->type_id;
	play_model *pm = e->muro ? modelo_pieza(g, id, epoca, e->pieza) : NULL;

	if (!pm)
		pm = modelo_pieza(g, id, epoca, EE_MURO_RECTO);
	return pm ? pm : modelo_de(g, id);
}

static void libera_lista(play_model *modelos, uint32_t n)
{
	uint32_t i;
	int k;

	for (i = 0; modelos && i < n; i++) {
		play_model *pm = &modelos[i];

		for (k = 0; k < pm->n_nodes; k++) {
			int j;

			for (j = 0; j < EE_CEM_MAX_MATERIALS; j++)
				if (pm->has_tex[k][j])
					ee_image_free(&pm->tex[k][j]);
			ee_cem_free(&pm->node[k]);
		}
	}
	free(modelos);
}

void libera_modelos(play_game *g)
{
	size_t i;

	gpu_olvida();
	efectos_libera();
	for (i = 0; i < g_n_filas; i++)
		if (g_filas[i])
			libera_lista(g_filas[i], 1);
	free(g_filas);
	g_filas = NULL;
	g_n_filas = 0;
	libera_lista(g->models, g->n_models);
	libera_lista(g->models_muro[0], g->n_models);
	libera_lista(g->models_muro[1], g->n_models);
	g->models = g->models_muro[0] = g->models_muro[1] = NULL;
	g->n_models = 0;
	ee_epoch_graphics_free(&g->graficos_epoca);
}

/* Prepara la base de graficos y la escala de los modelos. */
int prepara_modelos(play_game *g)
{
	const ee_economy_object *capital;

	if (!g->use_models || !g->assets_open)
		return -1;
	if (ee_graphics_load(&g->assets, &g->graphics) != 0)
		return -1;
	g->has_graphics = 1;
	efectos_prepara(g);
	g->n_models = g->graphics.n_by_id;
	g->models = (play_model *)ee_calloc(g->n_models, sizeof *g->models);
	g->models_muro[0] = (play_model *)ee_calloc(g->n_models, sizeof *g->models);
	g->models_muro[1] = (play_model *)ee_calloc(g->n_models, sizeof *g->models);
	if (!g->models) {
		g->n_models = 0;
		return -1;
	}
	/* sin estos datos cada objeto se queda con su grafico de siempre */
	if (g->has_economy && g->has_techtree)
		(void)ee_epoch_graphics_load(&g->assets, &g->techtree, g->economy.n_objects,
			&g->graficos_epoca);
	capital = g->has_economy ? ee_economy_get(&g->economy, EE_SK_CAPITAL_ID) : NULL;
	g->model_scale = capital && capital->model_scale > 0.0f ?
		capital->model_scale * EE_SK_CELDA_JUEGO : EE_PLAY_MODEL_SCALE;
	return 0;
}

/* Celdas por unidad de modelo de un objeto. Lo estatico (edificios, recursos y
 * decoracion) usa su escala de dbobjects.dat, con la que cada modelo llena su
 * huella; las unidades, una comun que es una fraccion de la del Capitolio. */
float escala_modelo(const play_game *g, uint32_t object_id, int estatico)
{
	const ee_economy_object *o = g->has_economy ?
		ee_economy_get(&g->economy, object_id) : NULL;

	if (!estatico) {
		const ee_economy_object *c = g->has_economy ?
			ee_economy_get(&g->economy, EE_SK_CITIZEN_ID) : NULL;
		float comun = g->model_scale * (g->escala_unidad > 0.0f ? g->escala_unidad : 1.0f);

		/* las aeronaves guardan con el ciudadano la proporcion de sus datos */
		if (o && o->air && o->model_scale > 0.0f && c && c->model_scale > 0.0f)
			return comun * o->model_scale / c->model_scale;
		/* y el portaaviones, la suya: con la comun saldria menor que sus aviones */
		if ((object_id == EE_SK_CARRIER_ID || object_id == EE_SK_CARRIER_2_ID) && o)
			return fmaxf(comun, o->model_scale * EE_SK_CELDA_JUEGO);
		return comun;
	}
	return o && o->model_scale > 0.0f ? o->model_scale * EE_SK_CELDA_JUEGO : g->model_scale;
}

/* 1 si la esfera de radio `radio` (en celdas) centrada en (x, y, z) toca la
 * pantalla; `radio_px` recibe su tamano aproximado en pixeles. */
int encuadra(const play_view *v, float x, float y, float z, float radio,
		float *radio_px)
{
	float vx = v->view.m[0] * x + v->view.m[1] * y + v->view.m[2] * z + v->view.m[3];
	float vy = v->view.m[4] * x + v->view.m[5] * y + v->view.m[6] * z + v->view.m[7];
	float vz = v->view.m[8] * x + v->view.m[9] * y + v->view.m[10] * z + v->view.m[11];
	float cx = v->proj.m[0] * vx;
	float cy = v->proj.m[5] * vy + v->proj.m[6] * vz;
	float cw = -vz;
	float sx, sy, r;

	if (cw <= radio + 1.0e-3f)
		return 0; /* detras de la camara o pegado a ella */
	r = radio * v->focal_px / cw;
	sx = (cx / cw * 0.5f + 0.5f) * (float)v->w;
	sy = (1.0f - (cy / cw * 0.5f + 0.5f)) * (float)v->h;
	if (sx < -r || sx > (float)v->w + r || sy < -r || sy > (float)v->h + r)
		return 0;
	*radio_px = r;
	return 1;
}

/* Nivel de detalle: el mas detallado cuyo numero de triangulos cabe en lo que
 * la pantalla puede mostrar; si ninguno cabe, el mas grueso. Los grupos de un
 * .cem van de mas a menos triangulos. */
static int elige_lod(const ee_cem *m, float radio_px)
{
	float presupuesto = radio_px * radio_px * 0.35f;
	uint32_t l;

	if (presupuesto < 8.0f)
		presupuesto = 8.0f;
	for (l = 0; l < m->n_lods; l++)
		if ((float)m->lod_tris[l] <= presupuesto)
			return (int)l;
	return (int)m->n_lods - 1;
}

/* Un modelo colocado. (x, y, z) es el centro de su base; `pendiente`, lo que sube
 * por celda hacia su frente, y `alabeo`, el seno de su inclinacion a la derecha.
 * `equipo` >= 0 tine de color de jugador el tramo extra de los materiales que lo
 * declaran; -1 lo deja neutro. `fotograma` es el fotograma de animacion del nodo
 * (0 = la malla). (dir_x, dir_y) es hacia donde mira (el frente del modelo es +Y;
 * (0, 1) lo deja como esta) y `escala` son las celdas por unidad de modelo. */
typedef struct {
	const play_model *pm;
	float x, y, z, pendiente, alabeo;
	int equipo, fotograma;
	float dir_x, dir_y, escala;
	/* las hojas de una puerta: de 0, cerradas, a 1 o -1, abiertas a un lado o al
	 * otro */
	float abertura;
	/* hacia donde apunta en el espacio, para lo que vuela libre: entonces (x, y, z) es
	 * el centro del modelo y no valen ni (dir_x, dir_y) ni la pendiente */
	const float *apunta;
	int mezcla; /* EE_BLEND_* */
	float sube_x, sube_y; /* cuanto sube por celda, para lo que se tiende sobre una cuesta */
	float gira; /* por cuanto se multiplica lo que giran sus piezas; 0, paradas */
} modelo_puesto;

static ee_suavizado *g_capa;

unsigned long tope_triangulos(void)
{
	return gpu_en_escena() ? EE_PLAY_TRI_GPU : EE_PLAY_TRI_BUDGET;
}

void modelos_en_capa(ee_suavizado *capa)
{
	g_capa = capa;
}

/* Lo que se levanta una parcela, en celdas: su fondo coincide con el suelo. */
#define PARCELA_SOBRE_SUELO 0.02f

static void matriz_modelo(const modelo_puesto *p, ee_mat4 *out)
{
	const play_model *pm = p->pm;
	ee_mat4 giro;
	/* las murallas encajan entre si por el origen de sus modelos */
	float cx = pm->por_origen ? 0.0f : 0.5f * (pm->min[0] + pm->max[0]);
	float cy = pm->por_origen ? 0.0f : 0.5f * (pm->min[1] + pm->max[1]);

	/* Giro en el plano: lleva +Y del modelo a (dir_x, dir_y). Se construye la
	 * matriz directamente, sin trigonometria, para que 32 y 64 bits coincidan. */
	ee_mat4_identity(&giro);
	if (p->apunta) {
		const float *f = p->apunta;
		float plano = sqrtf(f[0] * f[0] + f[1] * f[1]);
		float rx = plano > 1.0e-4f ? f[1] / plano : 1.0f, ry = plano > 1.0e-4f ? -f[0] / plano : 0.0f;

		/* derecha, frente y arriba, en columnas */
		giro.m[0] = rx;
		giro.m[4] = ry;
		giro.m[1] = f[0];
		giro.m[5] = f[1];
		giro.m[9] = f[2];
		giro.m[2] = ry * f[2];
		giro.m[6] = -rx * f[2];
		giro.m[10] = rx * f[1] - ry * f[0];
		ee_mat4_identity(out);
		ee_mat4_translate(out, p->x, p->y, p->z);
		ee_mat4_mul(out, out, &giro);
		ee_mat4_scale(out, p->escala, p->escala, p->escala);
		ee_mat4_translate(out, -cx, -cy, -0.5f * (pm->min[2] + pm->max[2]));
		return;
	}
	giro.m[0] = p->dir_y;
	giro.m[1] = p->dir_x;
	giro.m[4] = -p->dir_x;
	giro.m[5] = p->dir_y;
	giro.m[9] = p->pendiente;
	if (p->alabeo != 0.0f) {
		/* giro sobre su eje largo antes que ningun otro */
		ee_mat4 ladeo;

		ee_mat4_identity(&ladeo);
		ladeo.m[0] = ladeo.m[10] = sqrtf(1.0f - p->alabeo * p->alabeo);
		ladeo.m[2] = p->alabeo;
		ladeo.m[8] = -p->alabeo;
		ee_mat4_mul(&giro, &giro, &ladeo);
	}
	/* el centro de la base del modelo cae en (x, y, z) */
	ee_mat4_identity(out);
	ee_mat4_translate(out, p->x, p->y, p->z);
	ee_mat4_mul(out, out, &giro);
	ee_mat4_scale(out, p->escala, p->escala, p->escala);
	ee_mat4_translate(out, -cx, -cy, -pm->min[2]);
	if (p->sube_x != 0.0f || p->sube_y != 0.0f) {
		int k;

		for (k = 0; k < 4; k++)
			out->m[8 + k] += p->sube_x * (out->m[k] - (k == 3 ? p->x : 0.0f)) +
				p->sube_y * (out->m[4 + k] - (k == 3 ? p->y : 0.0f));
	}
}

/* Gira la hoja de una puerta sobre su bisagra, que es su lado mas cercano al poste
 * (el origen del modelo). Sin trigonometria: 32 y 64 bits tienen que coincidir. */
static void abre_hoja(const ee_cem *hoja, float abertura, ee_mat4 *modelo)
{
	float bmin[3], bmax[3], c = 1.0f - fabsf(abertura), s = abertura, norma, bisagra;
	ee_mat4 giro;

	if (ee_mesh_bounds(hoja, bmin, bmax) != 0)
		return;
	bisagra = fabsf(bmin[1]) < fabsf(bmax[1]) ? bmin[1] : bmax[1];
	norma = sqrtf(c * c + s * s);
	c /= norma;
	s /= norma;
	ee_mat4_identity(&giro);
	giro.m[0] = giro.m[5] = c;
	giro.m[1] = -s;
	giro.m[4] = s;
	giro.m[3] = s * bisagra;
	giro.m[7] = bisagra - c * bisagra;
	ee_mat4_mul(modelo, modelo, &giro);
}

static float g_reloj;

void modelos_reloj(float t)
{
	g_reloj = t;
}

/* Gira la pieza sobre su propio eje Z, que con su origen esta en su matriz: medido en las
 * 146 que hay. */
static void gira_pieza(const ee_cem *pieza, int fotograma, float grados, ee_mat4 *modelo)
{
	const float *m = pieza->matrices;
	float a = fmodf(grados, 360.0f) * 0.017453293f, c = cosf(a), s = sinf(a), eje[3], o[3], l;
	ee_mat4 giro;
	int i, j;

	if (!m)
		return;
	if (fotograma > 0 && fotograma < pieza->n_frames)
		m += (size_t)fotograma * EE_CEM_MATRIX;
	for (i = 0; i < 3; i++) {
		eje[i] = m[i * 4 + 2];
		o[i] = m[i * 4 + 3];
	}
	l = sqrtf(eje[0] * eje[0] + eje[1] * eje[1] + eje[2] * eje[2]);
	if (!(l > 1.0e-6f))
		return;
	for (i = 0; i < 3; i++)
		eje[i] /= l;
	ee_mat4_identity(&giro);
	for (i = 0; i < 3; i++) {
		for (j = 0; j < 3; j++)
			giro.m[i * 4 + j] = eje[i] * eje[j] * (1.0f - c) + (i == j ? c : 0.0f);
		giro.m[i * 4 + (i + 1) % 3] -= s * eje[(i + 2) % 3];
		giro.m[i * 4 + (i + 2) % 3] += s * eje[(i + 1) % 3];
	}
	for (i = 0; i < 3; i++)
		giro.m[i * 4 + 3] = o[i] - giro.m[i * 4] * o[0] - giro.m[i * 4 + 1] * o[1] -
			giro.m[i * 4 + 2] * o[2];
	ee_mat4_mul(modelo, modelo, &giro);
}

/* Tinte del sin equipo y de cada jugador. */
static unsigned char color_equipo[EE_SK_TEAMS + 1][3] = {
	{ 255, 255, 255 }, { 65, 145, 255 }, { 245, 68, 55 }
};

void modelos_colores(const play_game *g)
{
	static const unsigned char dos[2][3] = { { 65, 145, 255 }, { 245, 68, 55 } };
	int team;

	for (team = 0; team < EE_SK_TEAMS; team++) {
		uint32_t color = color_de_equipo(g, team);

		if (g->skirmish.n_jugadores <= 2 && !jugadores_del_mapa(g)) {
			memcpy(color_equipo[team + 1], team < 2 ? dos[team] : color_equipo[0], 3);
			continue;
		}
		color_equipo[team + 1][0] = (unsigned char)(color >> 16);
		color_equipo[team + 1][1] = (unsigned char)(color >> 8);
		color_equipo[team + 1][2] = (unsigned char)color;
	}
}

/* Un pez de un banco. Con lo que dicen los datos (17 centesimas de celda y una vuelta cada
 * nueve segundos) a la distancia normal son motas quietas: van mas deprisa, se dibujan
 * mayores y saltan por turnos, con el morro arriba al salir y abajo al caer. */
#define PEZ_PRISA 2.5f
#define PEZ_TAMANO 1.7f
#define PEZ_CADA 7.0f  /* segundos entre dos saltos del mismo pez */
#define PEZ_SALTO 0.9f /* lo que dura uno */
#define PEZ_ALTO 0.55f

static void nada_pez(const ee_cem *pez, int i, float giro, float fase, ee_mat4 *modelo)
{
	const float *m = pez->matrices;
	float bmin[3], bmax[3], c[3], t, u, frente[2], l;
	ee_mat4 salto;
	int k;

	gira_pieza(pez, 0, giro * PEZ_PRISA * g_reloj + fase, modelo);
	if (!m || ee_mesh_bounds(pez, bmin, bmax) != 0)
		return;
	for (k = 0; k < 3; k++)
		c[k] = 0.5f * (bmin[k] + bmax[k]);
	ee_mat4_identity(&salto);
	for (k = 0; k < 3; k++) {
		salto.m[k * 5] = PEZ_TAMANO;
		salto.m[k * 4 + 3] = c[k] * (1.0f - PEZ_TAMANO);
	}
	t = fmodf(g_reloj + fase + (float)i * 2.3f, PEZ_CADA);
	/* hacia donde nada: la tangente de su vuelta, que va al reves si su eje mira abajo */
	if (m[10] < 0.0f)
		giro = -giro;
	frente[0] = giro > 0.0f ? m[7] - c[1] : c[1] - m[7];
	frente[1] = giro > 0.0f ? c[0] - m[3] : m[3] - c[0];
	l = sqrtf(frente[0] * frente[0] + frente[1] * frente[1]);
	if (t >= 0.0f && t < PEZ_SALTO && l > 1.0e-4f) {
		u = t / PEZ_SALTO;
		for (k = 0; k < 2; k++) {
			float sube = (1.0f - 2.0f * u) * frente[k] / l;

			salto.m[8 + k] = PEZ_TAMANO * sube;
			salto.m[11] -= PEZ_TAMANO * sube * c[k];
		}
		salto.m[11] += PEZ_ALTO * 4.0f * u * (1.0f - u);
	}
	ee_mat4_mul(modelo, modelo, &salto);
}

/* Dibuja un modelo en `fb` o, si `sombras` no es NULL, solo anade su sombra.
 * `radio_px` es su tamano, en pixeles o en texeles de sombra. Devuelve los
 * triangulos dibujados. */
static int dibuja_puesto(ee_framebuffer *fb, const ee_camera *cam, ee_sombras *sombras,
		const modelo_puesto *p, float radio_px)
{
	const play_model *pm = p->pm;
	const unsigned char *tinte = color_equipo[p->equipo >= 0 && p->equipo < EE_SK_TEAMS ?
		p->equipo + 1 : 0];
	ee_draw draw;
	ee_mat4 base;
	int i, j, tris = 0;

	memset(&draw, 0, sizeof draw);
	matriz_modelo(p, &draw.model);
	draw.frame = p->fotograma;
	draw.uv_a = 6;
	draw.uv_b = 7;
	draw.color[0] = draw.color[1] = draw.color[2] = 220;
	if (pm->parcela) {
		if (sombras)
			return 0;
		if (!pm->has_tex[0][0]) { /* sin sus texturas, tierra labrada */
			draw.color[0] = 116;
			draw.color[1] = 88;
			draw.color[2] = 58;
		}
		draw.model.m[11] += PARCELA_SOBRE_SUELO;
	}
	draw.color[3] = 255;
	draw.tint_extra = p->equipo >= 0;
	memcpy(draw.tint, tinte, 3);
	draw.tint[3] = 255;
	draw.blend = p->mezcla;
	/* los translucidos traen cada cara por los dos lados: solo se mezcla la que mira */
	draw.cull = p->mezcla == EE_BLEND_ALPHA ? EE_CULL_BACK : EE_CULL_NONE;
	base = draw.model;
	for (i = 0; i < pm->n_nodes; i++) {
		const ee_cem *m = &pm->node[i];
		int n_mat = ee_cem_material_count(m);
		int n_draw = n_mat > 0 ? n_mat : 1;

		draw.model = base;
		if (p->abertura != 0.0f && !strcmp(m->name, "gate"))
			abre_hoja(m, p->abertura, &draw.model);
		if (pm->banco && pm->giro[i] != 0.0f)
			nada_pez(m, i, pm->giro[i], 37.0f * (p->x + p->y), &draw.model);
		else if (pm->giro[i] != 0.0f && p->gira > 0.0f) /* cada modelo, a su aire */
			gira_pieza(m, p->fotograma, pm->giro[i] * p->gira * g_reloj + 37.0f * (p->x + p->y),
				&draw.model);
		draw.mesh = m;
		draw.lod = elige_lod(m, radio_px);
		if (!sombras && g_capa && g_capa->destino == fb) {
			int rect[4];

			if (!ee_render_rect(&draw, cam, fb->width, fb->height, rect))
				continue;
			ee_suavizado_abre(g_capa, rect);
		}
		for (j = 0; j < n_draw; j++) {
			draw.tex = pm->has_tex[i][j] ? &pm->tex[i][j] : NULL;
			draw.alpha_test = pm->has_tex[i][j] && p->mezcla == EE_BLEND_OPAQUE;
			draw.material = n_mat > 0 ? j : -1;
			if (sombras && gpu_en_escena())
				ee_gpu_sombra_modelo(&draw);
			else if (sombras)
				ee_sombras_modelo(sombras, &draw);
			else if (gpu_en(fb))
				tris += ee_gpu_modelo(&draw, gpu_alfa_actual());
			else
				tris += ee_render_draw(g_capa && g_capa->destino == fb ? &g_capa->capa : fb,
					&draw, cam);
		}
	}
	return tris;
}

/* Dibuja un modelo de pie sobre el terreno. Devuelve los triangulos dibujados. */
int dibuja_modelo(const play_game *g, ee_framebuffer *fb, const play_view *v,
		const play_model *pm, float x, float y, float radio_px, int equipo,
		int fotograma, float dir_x, float dir_y, float escala)
{
	modelo_puesto p = { pm, x, y, altura_xy(&g->terrain, x, y), 0.0f, 0.0f, equipo, fotograma,
		dir_x, dir_y, escala, 0.0f, NULL, EE_BLEND_OPAQUE, 0.0f, 0.0f, 1.0f };

	return dibuja_puesto(fb, &v->cam, NULL, &p, radio_px);
}

/* Dibuja un modelo a cualquier altura. Con `apunta` (unitario) su frente va hacia ahi y
 * `pos` es su centro; sin el, `pos` es el centro de su base y mira a (dir_x, dir_y). */
void dibuja_modelo_libre(play_game *g, ee_framebuffer *fb, const play_view *v,
		const play_model *pm, const float pos[3], const float *apunta, float dir_x, float dir_y,
		float pendiente, float escala, int equipo, int fotograma, int mezcla)
{
	modelo_puesto p = { pm, pos[0], pos[1], pos[2], pendiente, 0.0f, equipo, fotograma, dir_x,
		dir_y, escala, 0.0f, apunta, mezcla, 0.0f, 0.0f, 1.0f };
	float radio_px;

	if (!encuadra(v, pos[0], pos[1], pos[2], pm->radius * escala * (pm->por_origen ? 2.0f : 1.0f),
			&radio_px) || g->n_model_tris >= tope_triangulos())
		return;
	g->n_model_draws++;
	g->n_model_tris += (unsigned long)dibuja_puesto(fb, &v->cam, NULL, &p, radio_px);
}

/* Anade la sombra de un modelo colocado si cae en el mapa y se llega a ver. */
static void sombra_puesto(ee_sombras *s, const modelo_puesto *p)
{
	/* desde el origen: el modelo puede no estar centrado en el */
	float radio = p->pm->radius * p->escala * (p->pm->por_origen ? 2.0f : 1.0f);

	if (radio < s->texel || !ee_sombras_toca(s, p->x, p->y, p->z + 0.5f * radio, radio))
		return;
	/* a la sombra le basta una malla mas gruesa que a lo que se ve */
	(void)dibuja_puesto(NULL, NULL, s, p, 0.6f * p->pm->radius * p->escala / s->texel);
}

void sombra_modelo(const play_game *g, ee_sombras *s, const play_model *pm, int fotograma, float x,
		float y, float dir_x, float dir_y, float escala)
{
	modelo_puesto p = { pm, x, y, altura_xy(&g->terrain, x, y), 0.0f, 0.0f, -1, fotograma, dir_x, dir_y,
		escala, 0.0f, NULL, EE_BLEND_OPAQUE, 0.0f, 0.0f, 1.0f };

	sombra_puesto(s, &p);
}

/* Altura y pendiente de un tramo de muralla: la recta entre los dos bordes de su
 * celda, que comparte con los tramos vecinos, para que no haya escalones. En una
 * puerta, la recta va de un poste al otro y las hojas se juntan en medio. */
static float pendiente_muro(const play_game *g, const ee_sk_entity *e, float *z)
{
	const ee_scn_terrain *t = &g->terrain;
	/* celdas de la rejilla entre dos tramos: mas en diagonal */
	float paso = e->pieza == EE_MURO_DIAGONAL ? 1.0f : EE_SK_CELDA_JUEGO, a, b;

	*z = altura_xy(t, e->x, e->y);
	if (e->pieza == EE_MURO_CONECTOR)
		return 0.0f;
	if (e->muro == EE_SK_PUERTA) {
		paso *= (float)(EE_PUERTA_CELDAS - 1);
		return e->puerta ? (altura_xy(t, e->x + e->dir_x * paso, e->y + e->dir_y * paso) -
			*z) / paso : 0.0f;
	}
	a = altura_xy(t, e->x - 0.5f * paso * e->dir_x, e->y - 0.5f * paso * e->dir_y);
	b = altura_xy(t, e->x + 0.5f * paso * e->dir_x, e->y + 0.5f * paso * e->dir_y);
	*z = 0.5f * (a + b);
	return (b - a) / paso;
}

/* Modelo de una unidad del modo antiguo. 1 si se dibujo algo. */
int dibuja_modelo_unidad(play_game *g, ee_framebuffer *fb, const play_view *v,
		const play_unit *u)
{
	play_model *pm = modelo_de(g, u->object_id);
	float radio_px;

	if (!pm)
		return 0;
	if (!encuadra(v, u->x, u->y,
			altura_xy(&g->terrain, u->x, u->y) + 0.5f * pm->radius * g->model_scale,
			pm->radius * g->model_scale, &radio_px))
		return 0;
	g->n_model_draws++;
	g->n_model_tris += (unsigned long)dibuja_modelo(g, fb, v, pm, u->x, u->y,
		radio_px, u->team, 0, 0.0f, 1.0f, g->model_scale);
	return 1;
}

/* Fotograma de animacion de una entidad de la escaramuza, segun lo que este haciendo. */
int fotograma_entidad(play_game *g, const ee_sk_entity *e, size_t indice)
{
	int fotograma = 0;

	(void)pose_entidad(g, e, indice, modelo_entidad(g, e), &fotograma, NULL);
	return fotograma;
}

/* Lo que se levanta la pista sobre el punto mas alto, en celdas: a ras, el
 * terreno le asoma entre las muestras y por la profundidad. */
#define PISTA_SOBRE_SUELO 0.05f

/* Punto mas alto bajo el hangar y la pista, que son planos: apoyados ahi, el
 * terreno no asoma por encima. */
static float altura_pista(const play_game *g, const ee_sk_entity *e)
{
	ee_sk_footprint h;
	float z = 0.0f;
	int i, j;

	ee_sk_footprint_of(&g->skirmish, e, &h);
	for (i = -16; i <= 16; i++)
		for (j = -4; j <= 4; j++) {
			float a = h.medio_a * (float)i / 16.0f, b = h.medio_b * (float)j / 4.0f;
			float s = altura_xy(&g->terrain, h.x + a * h.eje_x - b * h.eje_y,
				h.y + a * h.eje_y + b * h.eje_x);

			if (s > z)
				z = s;
		}
	return z + PISTA_SOBRE_SUELO;
}

/* El balanceo y los giros de un barco. */
static void coloca_a_flote(play_game *g, const ee_sk_entity *e, size_t indice, modelo_puesto *p)
{
	const ee_sk_match *m = &g->skirmish;
	navega_pose a;

	if (e->building || !navega_como(g, m, e, indice, &a))
		return;
	p->z += a.sube;
	p->dir_x = a.dir_x;
	p->dir_y = a.dir_y;
	p->alabeo += a.alabeo;
	p->pendiente += a.cabeceo;
}

/* Tiende una parcela sobre el suelo: con su cuesta y tan alta como haga falta para que ninguna
 * de sus esquinas ni sus lados quede debajo. */
static void tiende_parcela(const play_game *g, modelo_puesto *p)
{
	float medio = 0.5f * (p->pm->max[0] - p->pm->min[0]) * p->escala, alto[3][3], falta = 0.0f;
	int i, j;

	for (i = 0; i < 3; i++)
		for (j = 0; j < 3; j++) {
			float a = (float)(i - 1) * medio, b = (float)(j - 1) * medio;

			alto[i][j] = altura_xy(&g->terrain, p->x + a * p->dir_y + b * p->dir_x,
				p->y - a * p->dir_x + b * p->dir_y);
		}
	{
		/* lo que sube a lo largo de cada lado, y de ahi a los ejes del mapa */
		float a = (alto[2][0] + alto[2][2] - alto[0][0] - alto[0][2]) / (4.0f * medio);
		float b = (alto[0][2] + alto[2][2] - alto[0][0] - alto[2][0]) / (4.0f * medio);

		for (i = 0; i < 3; i++)
			for (j = 0; j < 3; j++)
				falta = fmaxf(falta, alto[i][j] - p->z -
					medio * (a * (float)(i - 1) + b * (float)(j - 1)));
		p->sube_x = a * p->dir_y + b * p->dir_x;
		p->sube_y = -a * p->dir_x + b * p->dir_y;
	}
	p->z += falta;
}

/* Coloca el modelo de una entidad de la escaramuza. 0 si no tiene. */
static int coloca_entidad(play_game *g, const ee_sk_entity *e, size_t indice, modelo_puesto *p)
{
	float retroceso = 0.0f;

	memset(p, 0, sizeof *p);
	p->pm = modelo_entidad(g, e);
	if (!p->pm)
		return 0;
	p->x = e->x;
	p->y = e->y;
	p->z = altura_xy(&g->terrain, e->x, e->y) + e->altura;
	p->z -= poderes_calado(&g->skirmish, e);
	if (e->type_id == EE_SK_AIRPORT_ID)
		p->z = altura_pista(g, e);
	if (e->muro)
		p->pendiente = pendiente_muro(g, e, &p->z);
	p->alabeo = 0.6f * e->alabeo;
	/* los postes se miran: para abrir al mismo lado giran al reves */
	p->abertura = e->puerta == 1 ? e->abertura : -e->abertura;
	p->equipo = e->team;
	p->dir_x = e->dir_x;
	p->dir_y = e->dir_y;
	coloca_a_flote(g, e, indice, p);
	p->pm = pose_entidad(g, e, indice, modelo_entidad(g, e), &p->fotograma, &retroceso);
	p->x -= retroceso * e->dir_x;
	p->y -= retroceso * e->dir_y;
	p->escala = escala_modelo(g, e->type_id, e->building) * campana_escala(g, e);
	/* las helices y los rotores van mas deprisa que en su nombre, que a 200 grados por segundo
	 * parecen parados; en tierra no giran, ni en una obra */
	p->gira = e->under_construction || (e->aire && !(e->altura > 0.05f)) ? 0.0f : e->aire ? 3.0f : 1.0f;
	if (p->pm->parcela)
		tiende_parcela(g, p);
	return 1;
}

int caja_entidad(play_game *g, const ee_sk_entity *e, size_t indice, caja_edificio *c)
{
	modelo_puesto p;
	float cx = 0.0f, cy = 0.0f;

	if (!coloca_entidad(g, e, indice, &p))
		return 0;
	/* los que se colocan por su origen no estan centrados en el */
	if (p.pm->por_origen) {
		cx = 0.5f * (p.pm->min[0] + p.pm->max[0]) * p.escala;
		cy = 0.5f * (p.pm->min[1] + p.pm->max[1]) * p.escala;
	}
	c->x = p.x + p.dir_y * cx + p.dir_x * cy;
	c->y = p.y - p.dir_x * cx + p.dir_y * cy;
	c->z = p.z;
	c->dir_x = p.dir_x;
	c->dir_y = p.dir_y;
	c->medio_x = 0.5f * (p.pm->max[0] - p.pm->min[0]) * p.escala;
	c->medio_y = 0.5f * (p.pm->max[1] - p.pm->min[1]) * p.escala;
	c->alto = (p.pm->max[2] - p.pm->min[2]) * p.escala;
	return 1;
}

/* De una puerta solo se ven los dos postes: las hojas cubren el hueco. */
static int hueco_de_puerta(const ee_sk_entity *e)
{
	return e->puerta > 1 && e->puerta < EE_PUERTA_CELDAS;
}

int sombra_modelo_entidad(play_game *g, ee_sombras *s, const ee_sk_entity *e, size_t indice)
{
	modelo_puesto p;

	if (!coloca_entidad(g, e, indice, &p))
		return 0;
	if (hueco_de_puerta(e))
		return 1;
	/* la sombra de lo que vuela cae justo debajo, no donde la llevaria el sol:
	 * dice sobre que punto del suelo esta */
	p.x += e->altura * s->corre_x;
	p.y += e->altura * s->corre_y;
	sombra_puesto(s, &p);
	return 1;
}

/* Modelo de una entidad de la escaramuza (unidad o edificio). 1 si se dibujo. */
int dibuja_modelo_entidad(play_game *g, ee_framebuffer *fb, const play_view *v,
		const ee_sk_entity *e, size_t indice)
{
	modelo_puesto p;
	float radio_px, radio, cx = e->x, cy = e->y;

	if (!coloca_entidad(g, e, indice, &p))
		return 0;
	if (hueco_de_puerta(e))
		return 1;
	if (e->type_id == EE_SK_AIRPORT_ID) {
		float adelante = 0.5f * (p.pm->min[1] + p.pm->max[1]) * p.escala;

		cx += adelante * e->dir_x;
		cy += adelante * e->dir_y;
	}
	radio = p.pm->radius * p.escala;
	if (!encuadra(v, cx, cy, p.z + 0.5f * radio, radio, &radio_px))
		return 0;
	if (radio_px < EE_PLAY_MIN_MODEL_PX * p.escala / g->model_scale)
		return 0;
	if (g->n_model_tris >= tope_triangulos())
		return 0;
	g->n_model_draws++;
	g->n_model_tris += (unsigned long)dibuja_puesto(fb, &v->cam, NULL, &p, radio_px);
	return 1;
}
