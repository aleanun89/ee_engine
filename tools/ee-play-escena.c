/* SPDX-License-Identifier: GPL-3.0-only */
/* Escena 3D de ee-play: terreno, sombras, objetos del mapa y entidades. Lo
 * que va encima (marcas, huellas, interfaz) lo pinta ee-play.c. */
#include "ee-play-escena.h"
#include "ee-play-campana.h"
#include "ee-play-navega.h"
#include "ee-play-banco.h"
#include "ee-play-efectos.h"
#include "ee-play-gpu.h"
#include "ee-play-niebla.h"
#include "ee-play-nuclear.h"
#include "ee-play-religion.h"
#include "ee-play-translucidos.h"

#include "ee/gpu.h"

#include <math.h>
#include <string.h>

/* 1 si la fuente `indice` ya no tiene recurso. En la escaramuza manda la
 * partida; en el modo antiguo, la lista de fuentes. */
int recurso_agotado(const play_game *g, int indice)
{
	if (g->escaramuza && (size_t)indice < g->skirmish.n_sources)
		return !(g->skirmish.sources[indice].remaining > 0.0f);
	return !(g->resources[indice].remaining > 0.0f);
}

/* Rellena un cuadrilatero convexo de vertices en dieciseisavos de pixel. */
void rellena_cuadrilatero(ee_framebuffer *fb, const int *vx, const int *vy,
		uint32_t color, int alfa)
{
	int x0 = vx[0], x1 = vx[0], y0 = vy[0], y1 = vy[0], i, x, y;

	for (i = 0; i < 4; i++) {
		if (vx[i] < -200000 || vx[i] > 200000 || vy[i] < -200000 || vy[i] > 200000)
			return;
		x0 = vx[i] < x0 ? vx[i] : x0;
		x1 = vx[i] > x1 ? vx[i] : x1;
		y0 = vy[i] < y0 ? vy[i] : y0;
		y1 = vy[i] > y1 ? vy[i] : y1;
	}
	x0 = x0 < 0 ? 0 : x0 / 16;
	y0 = y0 < 0 ? 0 : y0 / 16;
	x1 = x1 / 16 < fb->width ? x1 / 16 : fb->width - 1;
	y1 = y1 / 16 < fb->height ? y1 / 16 : fb->height - 1;
	for (y = y0; y <= y1; y++)
		for (x = x0; x <= x1; x++) {
			int mas = 0, menos = 0;

			for (i = 0; i < 4; i++) {
				int j = (i + 1) % 4;
				int64_t lado = (int64_t)(vx[j] - vx[i]) * (y * 16 + 8 - vy[i]) -
					(int64_t)(vy[j] - vy[i]) * (x * 16 + 8 - vx[i]);

				/* un borde compartido solo lo pinta uno de los dos vecinos */
				if (lado > 0 || (lado == 0 && (vy[j] > vy[i] ||
					(vy[j] == vy[i] && vx[j] < vx[i]))))
					mas++;
				else
					menos++;
			}
			if (mas == 4 || menos == 4)
				hud_rect(fb, x, y, 1, 1, color, alfa);
		}
}

/* Modelos de las instancias del bloque mundo: recursos y decoracion. Lo que
 * queda fuera de pantalla, sin modelo o sin presupuesto no se dibuja aqui y
 * pasa a los marcadores. */
void pinta_objetos_modelos(play_game *g, ee_framebuffer *fb, const play_view *v)
{
	size_t i;

	if (g->objeto_dibujado)
		memset(g->objeto_dibujado, 0, g->n_objects);
	zonas_marca(g, v, NULL, zonas_radio(g));
	for (i = zonas_sigue(g, 0); i < g->n_objects; i = zonas_sigue(g, i + 1)) {
		const play_object *o = &g->objects[i];
		play_model *pm;
		float radio_px, z, escala;
		int resto, fotograma;

		if (o->resource >= 0 && recurso_agotado(g, o->resource))
			continue;
		pm = modelo_de(g, o->object_id);
		if (!pm)
			continue;
		resto = campana_resto(g, i, &pm, &fotograma); /* un animal muerto */
		if (!resto)
			pm = pose_objeto(g, i, pm, &fotograma);
		z = altura_xy(&g->terrain, o->x, o->y);
		escala = escala_modelo(g, o->object_id, !resto);
		if (!encuadra(v, o->x, o->y, z + 0.5f * pm->radius * escala,
				pm->radius * escala, &radio_px))
			continue;
		if (radio_px < EE_PLAY_MIN_MODEL_PX)
			continue;
		if (g->n_model_tris >= tope_triangulos())
			break; /* el resto se queda como marcador */
		g->n_model_draws++;
		g->n_model_tris += (unsigned long)dibuja_modelo(g, fb, v, pm, o->x, o->y,
			radio_px, -1, fotograma, EE_SK_FRENTE, EE_SK_FRENTE, escala);
		if (g->objeto_dibujado)
			g->objeto_dibujado[i] = 1;
	}
}

/* 1 si es un tramo de muralla o puerta al que aun no ha llegado nadie: se marca
 * su sitio en vez de dibujarlo. */
int tramo_sin_empezar(const ee_sk_entity *e)
{
	return e->muro && e->under_construction && e->build_left >= e->build_total;
}

/* Sombra de lo que vuela cuando no se puede dibujar la de su modelo: una mancha en
 * el suelo que dice sobre que punto esta. */
static void pinta_sombra_aerea(play_game *g, ee_framebuffer *fb, const play_view *v,
		const ee_sk_entity *e)
{
	const play_model *pm = modelo_entidad(g, e);
	float radio = 0.4f, px;
	int sx[4], sy[4], i, k;

	if (pm)
		radio = 0.32f * escala_modelo(g, e->type_id, 0) *
			fmaxf(pm->max[0] - pm->min[0], pm->max[1] - pm->min[1]);
	if (!encuadra(v, e->x, e->y, altura_xy(&g->terrain, e->x, e->y), radio, &px) || px < 1.0f)
		return;
	for (i = 0; i < 16; i += 2) {
		float mundo[4][3];

		for (k = 0; k < 4; k++) {
			float r = k ? radio : 0.0f;
			float x = e->x + r * hud_anillo[(i + (k ? k - 1 : 0)) % 16][0];
			float y = e->y + r * hud_anillo[(i + (k ? k - 1 : 0)) % 16][1];

			mundo[k][0] = x;
			mundo[k][1] = y;
			mundo[k][2] = altura_xy(&g->terrain, x, y) + 0.03f;
			proyecta_xy(g, x, y, mundo[k][2], fb->width * 16, fb->height * 16, &sx[k], &sy[k]);
		}
		if (gpu_en(fb)) {
			ee_gpu_mancha((const float (*)[3])mundo, 0x0a0f14u, 90.0f / 255.0f);
			continue;
		}
		rellena_cuadrilatero(fb, sx, sy, 0x0a0f14u, 90);
	}
}

int escena_se_dibuja(const ee_sk_match *m, const ee_sk_entity *e)
{
	return !ee_sk_hidden(m, e) && !(m->guion && ee_sk_marcador_oculto(e->type_id));
}

static void pinta_entidades_modelos(play_game *g, ee_framebuffer *fb, const play_view *v)
{
	size_t i;

	if (g->entidad_dibujada)
		memset(g->entidad_dibujada, 0, EE_SK_MAX_ENTITIES);
	for (i = 0; i < g->skirmish.n_entities && i < EE_SK_MAX_ENTITIES; i++)
		if (g->skirmish.entities[i].alive && escena_se_dibuja(&g->skirmish, &g->skirmish.entities[i]) &&
			!tramo_sin_empezar(&g->skirmish.entities[i]) && !translucido(i) &&
			dibuja_modelo_entidad(g, fb, v, &g->skirmish.entities[i], i) &&
			g->entidad_dibujada)
			g->entidad_dibujada[i] = 1;
}

/* Texeles por lado del mapa de sombras: a 1100x760, algo menos de uno por pixel. */
#define LADO_SOMBRAS 1280
#define LADO_SOMBRAS_GPU 2048

static int g_con_sombras = 1, g_con_suavizado = 1;
static ee_sombras g_sombras;
static ee_suavizado g_suavizado;
static ee_cola *g_cola_modelos; /* sin suavizado */

void escena_opciones(int sombras, int suavizado)
{
	g_con_sombras = sombras;
	g_con_suavizado = suavizado;
}

void escena_libera(void)
{
	ee_sombras_libera(&g_sombras);
	ee_suavizado_libera(&g_suavizado);
	ee_render_cola_libera(g_cola_modelos);
	g_cola_modelos = NULL;
	translucidos_libera();
}

/* Sombras de todo lo que tiene modelo sobre el terreno ya dibujado. No miran si el
 * modelo se ve: su sombra puede asomar aunque el quede fuera de la pantalla. */
static void pinta_sombras(play_game *g, ee_framebuffer *fb, const play_view *v)
{
	static const float sol[3] = { EE_PLAY_SOL_X, EE_PLAY_SOL_Y, EE_PLAY_SOL_Z };
	const float limite[4] = { 0.0f, 0.0f, (float)g->terrain.width, (float)g->terrain.height };
	const float aspecto = (float)fb->width / (float)fb->height;
	int gpu = gpu_en(fb), hay = g_con_sombras && (gpu ? ee_sombras_encuadra(&g_sombras, &v->cam,
		aspecto, sol, limite, g->terrain_max_z, LADO_SOMBRAS_GPU) : ee_sombras_prepara(&g_sombras,
		&v->cam, aspecto, sol, limite, g->terrain_max_z, LADO_SOMBRAS)) == 0;
	size_t i;

	if (hay)
		zonas_marca(g, v, &g_sombras, zonas_radio(g));
	for (i = hay ? zonas_sigue(g, 0) : g->n_objects; i < g->n_objects;
		i = zonas_sigue(g, i + 1)) {
		const play_object *o = &g->objects[i];
		play_model *pm;

		if (o->resource >= 0 && recurso_agotado(g, o->resource))
			continue;
		pm = modelo_de(g, o->object_id);
		if (pm) {
			int fotograma;

			if (!campana_resto(g, i, &pm, &fotograma))
				pm = pose_objeto(g, i, pm, &fotograma);
			sombra_modelo(g, &g_sombras, pm, fotograma, o->x, o->y, EE_SK_FRENTE, EE_SK_FRENTE,
				escala_modelo(g, o->object_id, 1));
		}
	}
	for (i = 0; i < g->skirmish.n_entities; i++) {
		const ee_sk_entity *e = &g->skirmish.entities[i];

		if (!e->alive || !escena_se_dibuja(&g->skirmish, e) || tramo_sin_empezar(e))
			continue;
		if (!(hay && sombra_modelo_entidad(g, &g_sombras, e, i)) && e->altura > 0.1f)
			pinta_sombra_aerea(g, fb, v, e);
	}
	if (hay)
		efectos_sombras(g, &g_sombras, v);
	if (hay && gpu)
		ee_gpu_sombras(&g_sombras);
	else if (hay)
		ee_sombras_aplica(&g_sombras, fb, &v->cam);
}

/* La misma escena con la GPU: se apunta entera, con su niebla, y se dibuja al final. */
static void pinta_escena_gpu(play_game *g, ee_framebuffer *fb, const play_view *v)
{
	int ancho, alto;

	gpu_ventana(&ancho, &alto);
	ee_gpu_empieza(ancho, alto, &v->cam, (float)fb->width / (float)fb->height);
	if (campana_cielo(g))
		ee_gpu_fondo(campana_cielo(g));
	gpu_escena(1);
	niebla_a_la_gpu(g);
	pinta_terreno(g, fb, &v->cam);
	religion_pinta_suelo(g, fb);
	navega_pinta(g, fb, v);
	nuclear_pinta_suelo(g, fb, v);
	pinta_sombras(g, fb, v);
	banco_marca("sombras");
	if (!campana_cine(g))
		translucidos_mira(g, v);
	modelos_en_capa(NULL);
	pinta_objetos_modelos(g, fb, v);
	pinta_entidades_modelos(g, fb, v);
	efectos_pinta_modelos(g, fb, v);
	translucidos_pinta(g, fb, v, NULL);
	efectos_pinta_luces(g, fb, v);
	gpu_escena(0);
	banco_marca("preparar");
	ee_gpu_suaviza(g_con_suavizado);
	ee_gpu_pinta();
	banco_marca("GPU");
}

/* Dibuja la escena en `fb`, que se borra antes. */
void pinta_escena(play_game *g, ee_framebuffer *fb, const play_view *v)
{
	uint32_t cielo = campana_cielo(g);
	int suave;

	efectos_avanza(g);
	modelos_reloj(tiempo_vista(g));
	if (gpu_en(fb)) {
		pinta_escena_gpu(g, fb, v);
		return;
	}
	if (cielo)
		ee_fb_clear(fb, (unsigned char)(cielo >> 16), (unsigned char)(cielo >> 8), (unsigned char)cielo);
	else
		ee_fb_clear(fb, 20, 26, 30);
	pinta_terreno(g, fb, &v->cam);
	religion_pinta_suelo(g, fb);
	navega_pinta(g, fb, v);
	nuclear_pinta_suelo(g, fb, v);
	banco_marca("suelo");
	pinta_sombras(g, fb, v);
	banco_marca("sombras");
	if (!campana_cine(g))
		translucidos_mira(g, v);
	suave = g_con_suavizado && ee_suavizado_empieza(&g_suavizado, fb) == 0;
	if (!suave)
		g_cola_modelos = ee_render_cola_abre(g_cola_modelos, fb);
	modelos_en_capa(suave ? &g_suavizado : NULL);
	pinta_objetos_modelos(g, fb, v);
	pinta_entidades_modelos(g, fb, v);
	efectos_pinta_modelos(g, fb, v);
	modelos_en_capa(NULL);
	banco_marca("preparar");
	if (suave)
		ee_suavizado_termina(&g_suavizado);
	else
		ee_render_cola_pinta(g_cola_modelos);
	banco_marca("relleno");
	translucidos_pinta(g, fb, v, suave ? &g_suavizado : NULL);
	efectos_pinta_luces(g, fb, v);
	banco_marca("luces");
}
