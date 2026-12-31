/* SPDX-License-Identifier: GPL-3.0-only */
/* Comprobacion de las animaciones, los proyectiles y las bajas de ee-play. Cada partida
 * es la aislada de comprueba_escaramuza: sin rival y sin relieve que estorbe. */
#include "ee-play-efectos.h"
#include "ee/ee.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FLECHA 98u
#define GARROTE 20u /* Inf01 - Clubman */

static int falla(const char *que)
{
	printf("  animaciones: %s\n", que);
	return -1;
}

static int en_fila(const ee_anim *f, int fotograma)
{
	return f && fotograma >= f->inicio && fotograma < f->inicio + f->n;
}

/* Un paso de la partida y lo que se ve de el. */
static void paso(play_game *g)
{
	ee_sk_update(&g->skirmish, 0.1f);
	efectos_avanza(g);
}

/* Los oficios del ciudadano: cada uno con su fila y distinto a la vista de los demas. */
static int comprueba_oficios(play_game *g)
{
	static const int fila[] = { EE_ANIM_ANDAR, EE_ANIM_QUIETO, EE_ANIM_TALA, EE_ANIM_MINA,
		EE_ANIM_OBRA, EE_ANIM_GRANJA, EE_ANIM_FORRAJE, EE_ANIM_CAZA, EE_ANIM_CARGA,
		EE_ANIM_MUERTE };
	const ee_economy_object *o = ee_economy_get(&g->economy, EE_SK_CITIZEN_ID);
	play_model *base = modelo_de(g, EE_SK_CITIZEN_ID), *pm[10];
	const ee_anim *f[10];
	size_t i, j;

	for (i = 0; i < 10; i++) {
		f[i] = ee_anim_fila(efectos_datos(), o->graphic_id, fila[i]);
		if (!f[i] || !(f[i]->segundos > 0.0f))
			return falla("al ciudadano le falta un oficio");
		pm[i] = modelo_de_fila(g, o->graphic_id, fila[i], base);
		if (f[i]->inicio + f[i]->n > pm[i]->node[0].n_frames)
			return falla("fotogramas que el modelo no tiene");
		for (j = 0; j < i; j++)
			if (pm[i] == pm[j] && f[i]->inicio == f[j]->inicio)
				return falla("dos oficios se ven iguales");
	}
	return 0;
}

/* Quieto y andando usa sus filas, y el paso va con la velocidad: al doble de rapido, el
 * doble de fotogramas. */
static int comprueba_paso(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	const ee_economy_object *o = ee_economy_get(&g->economy, EE_SK_CITIZEN_ID);
	const ee_anim *andar = ee_anim_fila(efectos_datos(), o->graphic_id, EE_ANIM_ANDAR);
	ee_sk_entity *e;
	int u = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 0, m->entities[m->capital[0]].x + 2.0f,
		m->entities[m->capital[0]].y), i, vistos = 0, antes = -1, f;

	if (u < 0)
		return -1;
	e = &m->entities[u];
	efectos_avanza(g);
	f = fotograma_entidad(g, e, (size_t)u);
	if (!en_fila(ee_anim_fila(efectos_datos(), o->graphic_id, EE_ANIM_QUIETO), f))
		return falla("quieto no usa su fila");
	ee_sk_order_move(m, 0, &u, 1, e->x + 6.0f, e->y);
	for (i = 0; i < 12; i++) {
		paso(g);
		if (!e->moving)
			break;
		f = fotograma_entidad(g, e, (size_t)u);
		if (!en_fila(andar, f))
			return falla("andando no usa su fila");
		vistos += f != antes;
		antes = f;
	}
	return vistos >= 4 ? 0 : falla("andando no mueve los pies");
}

/* Un tirador dispara a su ritmo, la flecha llega, el blanco cae y queda en el suelo; todo
 * sin tocar la partida, y volver atras en el tiempo lo borra. */
static int comprueba_tiro(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	const ee_economy_object *o = NULL;
	ee_sk_entity *copia;
	efectos_cuenta c;
	float x = 5.0f, y = 5.0f, hora;
	unsigned long antes;
	int a, b, i, en_vuelo = 0, golpes = 0, distinta;
	uint32_t id;

	for (id = 0; id < g->economy.n_objects && !o; id++) {
		const ee_economy_object *q = ee_economy_get(&g->economy, id);

		if (q && q->projectile == FLECHA && q->population && !q->air && ee_sk_rule_of(m, id) &&
			q->attack > 0.0f && modelo_de(g, id))
			o = q;
	}
	if (!o)
		return 0; /* el archivo no trae arqueros */
	/* lejos de la capital, que tambien dispara */
	if (m->entities[m->capital[0]].x < 0.5f * m->width)
		x = m->width - 5.0f;
	if (m->entities[m->capital[0]].y < 0.5f * m->height)
		y = m->height - 5.0f;
	a = ee_sk_spawn(m, o->id, 0, x, y);
	b = ee_sk_spawn(m, GARROTE, 1, x < 6.0f ? x + 2.0f : x - 2.0f, y);
	if (a < 0 || b < 0)
		return -1;
	g->center_x = x;
	g->center_y = y;
	m->entities[b].hp = m->entities[b].max_hp = 100000.0f;
	efectos_avanza(g);
	efectos_cuentas(g, &c);
	antes = c.lanzados;
	ee_sk_order_attack(m, 0, &a, 1, b);
	copia = (ee_sk_entity *)ee_malloc(m->n_entities * sizeof *copia);
	hora = m->time;
	for (i = 0; i < 100; i++) {
		ee_sk_update(m, 0.1f);
		memcpy(copia, m->entities, m->n_entities * sizeof *copia);
		efectos_avanza(g);
		distinta = memcmp(copia, m->entities, m->n_entities * sizeof *copia) != 0;
		efectos_cuentas(g, &c);
		en_vuelo += c.proyectiles > 0;
		golpes += accion_entidad(g, &m->entities[a]) == EE_ANIM_ATAQUE;
		if (distinta) {
			free(copia);
			return falla("los efectos cambian la partida");
		}
	}
	free(copia);
	i = (int)(c.lanzados - antes);
	if (!golpes || !en_vuelo)
		return falla("el arquero no dispara");
	if ((float)i > 10.0f / o->attack_period + 2.0f || (float)i < 0.5f * 10.0f / o->attack_period)
		return falla("el arquero no dispara a su ritmo");
	m->entities[b].hp = 0.001f;
	for (i = 0; i < 30 && m->entities[b].alive; i++)
		paso(g);
	efectos_cuentas(g, &c);
	if (m->entities[b].alive || c.caidos < 1)
		return falla("el caido no queda en el suelo");
	for (i = 0; i < 120; i++)
		paso(g);
	efectos_cuentas(g, &c);
	if (c.caidos)
		return falla("el caido no se va");
	m->time = hora;
	efectos_avanza(g);
	efectos_cuentas(g, &c);
	return c.disparos || c.proyectiles || c.particulas ? falla("queda algo al volver atras") : 0;
}

/* Un edificio que cae deja sus escombros, y otro que se levanta encima los quita. */
static int comprueba_escombros(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	efectos_cuenta c;
	float x = m->entities[m->capital[0]].x + 5.0f, y = m->entities[m->capital[0]].y;
	int b = ee_sk_spawn(m, EE_SK_BARRACKS_ID, 0, x, y), i;

	if (b < 0)
		return -1;
	g->center_x = x;
	g->center_y = y;
	paso(g);
	m->entities[b].alive = 0;
	for (i = 0; i < 40; i++)
		paso(g);
	efectos_cuentas(g, &c);
	if (c.escombros != 1)
		return falla("el edificio no deja escombros");
	if (ee_sk_spawn(m, EE_SK_BARRACKS_ID, 0, x, y) < 0)
		return -1;
	paso(g);
	efectos_cuentas(g, &c);
	return c.escombros ? falla("el edificio nuevo no quita los escombros") : 0;
}

/* El mismo instante da la misma imagen. */
static int comprueba_repetible(play_game *g)
{
	ee_framebuffer fb[2];
	int k, rc = 0;

	for (k = 0; k < 2; k++) {
		if (ee_fb_init(&fb[k], 320, 240) != 0)
			return -1;
		render_escaramuza(g, &fb[k]);
	}
	if (memcmp(fb[0].color, fb[1].color, 320u * 240u * 4u))
		rc = falla("dos dibujos del mismo instante no son iguales");
	ee_fb_free(&fb[0]);
	ee_fb_free(&fb[1]);
	return rc;
}

int comprueba_animaciones(play_game *g)
{
	play_model *pm = g->use_models ? modelo_de(g, EE_SK_CITIZEN_ID) : NULL;
	float cx = g->center_x, cy = g->center_y;
	int rc;

	/* sin modelos no hay nada que comprobar */
	if (!pm || ee_cem_frame_count(&pm->node[0]) <= 1)
		return 0;
	rc = comprueba_oficios(g) != 0 || comprueba_paso(g) != 0 || comprueba_tiro(g) != 0 ||
		comprueba_escombros(g) != 0 || comprueba_repetible(g) != 0;
	g->center_x = cx;
	g->center_y = cy;
	return rc ? -1 : 0;
}
