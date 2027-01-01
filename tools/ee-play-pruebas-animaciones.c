/* SPDX-License-Identifier: GPL-3.0-only */
/* Comprobacion de las animaciones, los proyectiles y las bajas de ee-play. Cada partida
 * es la aislada de comprueba_escaramuza: sin rival y sin relieve que estorbe. */
#include "ee-play-efectos.h"
#include "ee-play-escena.h"
#include "ee-play-nuclear.h"
#include "ee/ee.h"

#include <math.h>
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

#define TRABUQUETE 105 /* tira recto y con proyectil */

/* Con una muralla enemiga por medio, lo que tira recto va a la muralla y no a quien esta detras. */
static int comprueba_tiro_a_muralla(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	efectos_cuenta c;
	float x = m->entities[m->capital[0]].x < 0.5f * m->width ? m->width - 9.5f : 9.5f;
	float y = m->entities[m->capital[0]].y < 0.5f * m->height ? m->height - 9.5f : 9.5f;
	int arquero, casa, muro[9], i, a_muro = 0, vuelan = 0;
	float gasto = 0.0f;

	if (!ee_sk_rule_of(m, TRABUQUETE) || !modelo_de(g, TRABUQUETE) || !ee_economy_get(&g->economy, EE_SK_WALL_ID))
		return 0;
	/* sin los de la prueba de antes, que vendrian a tirarle desde otro lado */
	for (i = 0; i < (int)m->n_entities; i++)
		if (fabsf(m->entities[i].x - x) < 15.0f && fabsf(m->entities[i].y - y) < 15.0f)
			m->entities[i].alive = 0;
	/* las murallas van en diagonal */
	for (i = 0; i < 9; i++) {
		muro[i] = ee_sk_spawn(m, EE_SK_WALL_ID, 1, x + 0.5f * (float)(i - 4),
			y + 0.5f * (float)(i - 4));
		if (muro[i] < 0)
			return -1;
		m->entities[muro[i]].hp = m->entities[muro[i]].max_hp = 1.0e6f;
	}
	arquero = ee_sk_spawn(m, TRABUQUETE, 0, x + 0.7f, y - 0.7f);
	casa = ee_sk_spawn(m, GARROTE, 1, x - 0.7f, y + 0.7f);
	if (arquero < 0 || casa < 0)
		return -1;
	m->entities[casa].hp = m->entities[casa].max_hp = 1.0e6f;
	m->entities[arquero].hp = m->entities[arquero].max_hp = 1.0e6f;
	ee_sk_walls_refresh(m);
	paso(g); /* para que la partida sepa donde estan */
	if (ee_sk_wall_between(m, arquero, casa) < 0) /* en ese mapa no caben en linea */
		return falla("la muralla no esta por medio");
	g->center_x = x;
	g->center_y = y;
	for (i = 0; i < 60; i++) {
		/* quietos los dos: en reposo se tira a lo que hay a tiro */
		m->entities[casa].x = x - 0.7f;
		m->entities[casa].y = y + 0.7f;
		m->entities[casa].state = EE_SK_IDLE;
		m->entities[casa].target = -1;
		paso(g);
		efectos_cuentas(g, &c);
		a_muro += c.a_murallas;
		vuelan += c.proyectiles;
	}
	for (i = 0; i < 9; i++)
		gasto += 1.0e6f - m->entities[muro[i]].hp;
	if (!(gasto > 0.0f) || m->entities[casa].hp < 1.0e6f)
		return falla("la muralla no para el tiro");
	return !vuelan || a_muro != vuelan ? falla("el tiro recto pasa por encima de la muralla") : 0;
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

/* La bomba atomica levanta su hongo donde cae, una sola vez aunque el avion siga tirando, y el
 * misil el suyo. */
static int comprueba_hongo(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	float x = m->entities[m->capital[0]].x + 5.0f, y = m->entities[m->capital[0]].y;
	int avion, casa, i, antes;

	if (!ee_sk_rule_of(m, EE_SK_B29_ID))
		return 0;
	avion = ee_sk_spawn(m, EE_SK_B29_ID, 0, x - 5.0f, y);
	casa = ee_sk_spawn(m, EE_SK_BARRACKS_ID, 1, x, y);
	if (avion < 0 || casa < 0)
		return -1;
	m->entities[casa].hp = m->entities[casa].max_hp = 1.0e6f;
	g->center_x = x;
	g->center_y = y;
	ee_sk_order_attack(m, 0, &avion, 1, casa);
	for (i = 0; i < 400 && !nuclear_cuantos(g); i++)
		paso(g);
	if (!nuclear_cuantos(g))
		return falla("la bomba atomica no levanta su hongo");
	m->entities[avion].alive = m->entities[casa].alive = 0;
	for (i = 0; i < 20; i++) /* la que aun caiga */
		paso(g);
	antes = nuclear_cuantos(g);
	m->estallidos[m->n_estallidos % EE_SK_ESTALLIDOS] = (ee_sk_estallido){ x + 8.0f, y, EE_SK_FURIA_RADIO,
		m->time + 0.05f, 0 };
	m->n_estallidos++;
	paso(g);
	if (nuclear_cuantos(g) != antes)
		return falla("una Furia levanta un hongo");
	m->estallidos[m->n_estallidos % EE_SK_ESTALLIDOS] = (ee_sk_estallido){ x + 8.0f, y, 0.7f,
		m->time + 0.05f, 0 };
	m->n_estallidos++;
	paso(g);
	if (nuclear_cuantos(g) != antes + 1)
		return falla("el misil nuclear no levanta su hongo");
	return comprueba_repetible(g);
}


/* Dibuja `pm` solo, a la hora `t`, y devuelve cuanto cambia `fb` respecto a lo que tenia. */
static int cambia_a(play_game *g, ee_framebuffer *fb, play_model *pm, float t)
{
	play_view v;
	const float pos[3] = { g->center_x, g->center_y, altura_xy(&g->terrain, g->center_x, g->center_y) };
	size_t bytes = (size_t)fb->width * (size_t)fb->height * 4u, i;
	unsigned char *antes = (unsigned char *)ee_malloc(bytes);
	int cambian = 0;

	prepara_vista(g, &v, fb->width, fb->height);
	memcpy(antes, fb->color, bytes);
	ee_fb_clear(fb, 0, 0, 0);
	modelos_en_capa(NULL);
	modelos_reloj(t);
	dibuja_modelo_libre(g, fb, &v, pm, pos, NULL, 0.0f, 1.0f, 0.0f, 3.0f, -1, 0, EE_BLEND_OPAQUE);
	for (i = 0; i < bytes; i += 4)
		cambian += memcmp(antes + i, (const unsigned char *)fb->color + i, 4) != 0;
	free(antes);
	return cambian;
}

/* Las helices y los bancos de peces giran y una casa no. Los animales respiran. Y todo lo que
 * se entrena o se levanta tiene su modelo, tambien los que vienen en la version 3 del .cem. */
static int comprueba_giros(play_game *g)
{
	static const struct { uint32_t tipo; int gira; } caso[] = { { 6, 1 }, { 315, 1 }, { EE_SK_HOUSE_ID, 0 } };
	static const uint32_t nuevos[] = { EE_SK_AA_ID, 163, 349 };
	const float distancia = g->distance;
	ee_framebuffer fb;
	size_t k;
	int rc = 0;

	for (k = 0; k < sizeof nuevos / sizeof nuevos[0]; k++) {
		const ee_economy_object *o = ee_economy_get(&g->economy, nuevos[k]);

		if (o && !modelo_de(g, nuevos[k])) {
			fprintf(stderr, "  animaciones: el objeto %u no tiene modelo\n", (unsigned)nuevos[k]);
			return -1;
		}
	}
	if (ee_fb_init(&fb, 320, 240) != 0)
		return -1;
	g->distance = 15.0f; /* con el mapa entero a la vista, un pez son cuatro pixeles */
	for (k = 0; k < sizeof caso / sizeof caso[0]; k++) {
		play_model *pm = modelo_de(g, caso[k].tipo);

		if (!pm)
			continue;
		(void)cambia_a(g, &fb, pm, 1.0f);
		if ((cambia_a(g, &fb, pm, 1.4f) > 0) != caso[k].gira) {
			fprintf(stderr, "  animaciones: el giro del objeto %u no es el suyo\n",
				(unsigned)caso[k].tipo);
			rc = -1;
		}
	}
	/* y los peces, que se note tambien a la distancia a la que se juega */
	g->distance = 25.0f;
	if (modelo_de(g, 315)) {
		(void)cambia_a(g, &fb, modelo_de(g, 315), 1.0f);
		/* 705 pixeles; con el giro y el tamano de los datos, 272 */
		if (cambia_a(g, &fb, modelo_de(g, 315), 1.4f) < 450) {
			fprintf(stderr, "  animaciones: los peces parecen quietos a la distancia normal\n");
			rc = -1;
		}
	}
	g->distance = distancia;
	ee_fb_free(&fb);
	for (k = 0; k < g->n_objects && rc == 0; k++) {
		const ee_economy_object *o = ee_economy_get(&g->economy, g->objects[k].object_id);
		const ee_anim *f = o ? ee_anim_fila(efectos_datos(), o->graphic_id, EE_ANIM_QUIETO) : NULL;
		play_model *pm = f && f->n > 1 ? modelo_de(g, g->objects[k].object_id) : NULL;
		float hora = g->skirmish.time;
		int i, uno, otro, cambia = 0;

		if (!pm || pm->node[0].n_frames <= f->inicio + 1)
			continue;
		(void)pose_objeto(g, k, pm, &uno);
		for (i = 1; i < 400 && !cambia; i++) {
			g->skirmish.time = hora + 0.1f * (float)i;
			(void)pose_objeto(g, k, pm, &otro);
			cambia = uno != otro;
		}
		g->skirmish.time = hora;
		rc = cambia ? 0 : falla("un animal del mapa no se mueve");
		break;
	}
	return rc;
}

/* La granja trae sus surcos y su trigo, y no un cuadro de un solo color. */
static int comprueba_granja(play_game *g)
{
	const play_model *pm = modelo_de(g, EE_SK_FARM_ID);

	if (!pm)
		return 0;
	return pm->parcela && pm->n_nodes == 2 && pm->has_tex[0][0] && pm->has_tex[1][0] ? 0 :
		falla("la granja no tiene sus texturas");
}

int comprueba_animaciones(play_game *g)
{
	play_model *pm = g->use_models ? modelo_de(g, EE_SK_CITIZEN_ID) : NULL;
	float cx = g->center_x, cy = g->center_y;
	int rc;

	/* sin modelos no hay nada que comprobar */
	if (!pm || ee_cem_frame_count(&pm->node[0]) <= 1)
		return 0;
	rc = comprueba_granja(g) != 0 || comprueba_giros(g) != 0 || comprueba_oficios(g) != 0 || comprueba_paso(g) != 0 || comprueba_tiro(g) != 0 ||
		comprueba_tiro_a_muralla(g) != 0 ||
		comprueba_escombros(g) != 0 || comprueba_repetible(g) != 0 || comprueba_hongo(g) != 0;
	g->center_x = cx;
	g->center_y = cy;
	return rc ? -1 : 0;
}
