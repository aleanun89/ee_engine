/* SPDX-License-Identifier: GPL-3.0-only */
/* Terreno de ee-play: malla, texturas por tipo y dibujo. */
#include "ee-play-escena.h"
#include "ee-play-gpu.h"

#include "ee/ee.h"
#include "ee/gpu.h"

#include <math.h>
#include <string.h>

/* Carga las texturas del mapa y prepara el suelo texturizado. */
int prepara_terreno_texturas(play_game *g)
{
	ee_ssa archive, fallback;
	int fallback_open = 0, rc = -1;

	if (!g || !g->assets_path)
		return -1;
	if (ee_ssa_open(&archive, g->assets_path) != 0)
		return -1;
	if (g->also_path && strcmp(g->assets_path, g->also_path)) {
		if (ee_ssa_open(&fallback, g->also_path) != 0)
			goto done;
		fallback_open = 1;
	}
	if (ee_suelo_crea(&g->suelo.mapa, &g->terrain, &archive,
			fallback_open ? &fallback : NULL) != 0)
		goto done;
	g->suelo.listo = 1;
	g->suelo.n_texturas = g->suelo.mapa.n_texturas;
	rc = 0;

done:
	if (fallback_open)
		ee_ssa_close(&fallback);
	ee_ssa_close(&archive);
	return rc;
}

void libera_terreno_texturas(play_game *g)
{
	gpu_olvida();
	if (g->suelo.listo)
		ee_suelo_libera(&g->suelo.mapa);
	g->suelo.listo = 0;
}

int construye_terreno(play_game *g)
{
	const ee_scn_terrain *t = &g->terrain;
	size_t vw = (size_t)t->width + 1, vh = (size_t)t->height + 1;
	size_t x, y, n_verts = vw * vh, n_indices = t->n_cells * 6;
	ee_cem *m = &g->ground;
	float bounds_min[3], bounds_max[3];

	if (n_verts > UINT32_MAX || n_indices > UINT32_MAX || n_indices / 3 > UINT32_MAX)
		return -1;
	memset(m, 0, sizeof *m);
	m->verts = ee_calloc(n_verts, sizeof *m->verts);
	m->indices = ee_malloc(n_indices * sizeof *m->indices);
	m->lod_index = ee_calloc(1, sizeof *m->lod_index);
	m->n_verts = (uint32_t)n_verts;
	m->n_indices = (uint32_t)n_indices;
	m->n_lods = 1;
	m->lod_tris[0] = (uint32_t)(n_indices / 3);
	m->lod_main[0] = m->lod_tris[0];
	m->has_mesh = 1;

	for (y = 0; y < vh; y++)
		for (x = 0; x < vw; x++) {
			size_t i = y * vw + x;
			m->verts[i].f[0] = (float)x;
			m->verts[i].f[1] = (float)y;
			m->verts[i].f[2] = ee_scn_vertex_height(t, i);
			m->verts[i].f[6] = (float)x;
			m->verts[i].f[7] = (float)y;
		}
	for (y = 0; y < vh; y++)
		for (x = 0; x < vw; x++) {
			size_t i = y * vw + x;
			size_t xl = x ? x - 1 : x, xr = x + 1 < vw ? x + 1 : x;
			size_t yd = y ? y - 1 : y, yu = y + 1 < vh ? y + 1 : y;
			float dx = (m->verts[y * vw + xr].f[2] - m->verts[y * vw + xl].f[2]) /
				(float)(xr - xl ? xr - xl : 1);
			float dy = (m->verts[yu * vw + x].f[2] - m->verts[yd * vw + x].f[2]) /
				(float)(yu - yd ? yu - yd : 1);
			float nx = -dx, ny = -dy, nz = 1.0f;
			float len = sqrtf(nx * nx + ny * ny + nz * nz);

			m->verts[i].f[3] = nx / len;
			m->verts[i].f[4] = ny / len;
			m->verts[i].f[5] = nz / len;
		}
	{
		size_t n = 0;
		for (y = 0; y < t->height; y++)
			for (x = 0; x < t->width; x++) {
				uint32_t v00 = (uint32_t)(y * vw + x);
				uint32_t v10 = v00 + 1;
				uint32_t v01 = v00 + (uint32_t)vw;
				uint32_t v11 = v01 + 1;

				m->indices[n++] = v00;
				m->indices[n++] = v10;
				m->indices[n++] = v11;
				m->indices[n++] = v00;
				m->indices[n++] = v11;
				m->indices[n++] = v01;
			}
	}
	if (ee_mesh_bounds(m, bounds_min, bounds_max) != 0)
		return -1;
	g->terrain_min_z = bounds_min[2];
	g->terrain_max_z = bounds_max[2];
	return 0;
}

/* Dibuja el terreno: con las texturas del juego o, sin ellas (o con
 * --terreno-plano), en un color plano. Lo comparten el modo antiguo y la
 * escaramuza, que mueve el agua con el tiempo de la partida. */
void pinta_terreno(play_game *g, ee_framebuffer *fb, const ee_camera *cam)
{
	/* cielo algo azulado, rebote calido del suelo y sol amarillento */
	static const float cielo[3] = { 0.50f, 0.53f, 0.60f };
	static const float rebote[3] = { 0.36f, 0.33f, 0.28f };
	static const float sol[3] = { 0.78f, 0.73f, 0.62f };
	ee_draw draw;

	/* tambien es la luz de los modelos que se dibujan despues */
	ee_render_set_light(EE_PLAY_SOL_X, EE_PLAY_SOL_Y, EE_PLAY_SOL_Z, 0.48f, 0.62f);
	ee_render_set_sky(cielo, rebote, sol);
	if (g->suelo.listo && !g->suelo.plano && gpu_en(fb)) {
		ee_gpu_suelo(&g->suelo.mapa, g->escaramuza ? g->skirmish.time : 0.0f);
		return;
	}
	if (g->suelo.listo && !g->suelo.plano) {
		ee_suelo_pinta(&g->suelo.mapa, fb, cam, g->escaramuza ? g->skirmish.time : 0.0f,
			&g->suelo.medida);
		return;
	}
	memset(&draw, 0, sizeof draw);
	draw.mesh = &g->ground;
	draw.lod = 0;
	ee_mat4_identity(&draw.model);
	draw.color[0] = 105;
	draw.color[1] = 132;
	draw.color[2] = 82;
	draw.color[3] = 255;
	draw.uv_a = draw.uv_b = -1;
	draw.alpha_test = 0;
	draw.blend = EE_BLEND_OPAQUE;
	draw.cull = EE_CULL_NONE;
	if (gpu_en(fb))
		(void)ee_gpu_modelo(&draw, 1.0f);
	else
		(void)ee_render_draw(fb, &draw, cam);
}
