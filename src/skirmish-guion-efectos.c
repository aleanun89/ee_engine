/* SPDX-License-Identifier: GPL-3.0-only */
/* Lo que hacen los efectos del guion de una mision (docs/CAMPANAS.md). Lo que el motor no sabe
 * hacer no se imita: se cuenta en `sin_hacer` y se avisa una vez por efecto. */
#include "skirmish-guion-interno.h"

#include "ee/ee.h"
#include "ee/paths.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Radio en celdas del juego en el que se busca sitio al lado de algo. */
#define RADIO_AL_LADO 6
/* Velocidad de los datos por cada punto de la que se ve en pantalla. */
#define VELOCIDAD_VISTA 0.05f

static const uint32_t recursos[5] = { EE_RESOURCE_STONE, EE_RESOURCE_GOLD, EE_RESOURCE_WOOD,
	EE_RESOURCE_FOOD, EE_RESOURCE_IRON };

static void no_se_sabe(ee_sk_guion *q, uint32_t efecto, const char *que)
{
	const ee_guion_efecto *e = &q->g->efectos[efecto - 1];

	q->sin_hacer++;
	if (q->callado || q->avisado[efecto - 1])
		return;
	q->avisado[efecto - 1] = 1;
	fprintf(stderr, "guion: efecto sin hacer (%s: %s): %s\n", ee_guion_nombre_clase(e->clase),
		ee_guion_nombre_accion(e->clase, e->accion), que);
}

/* La entidad de un miembro, o NULL si es una fuente o ya no esta. */
static ee_sk_entity *entidad_de(ee_sk_match *m, int32_t v)
{
	ee_sk_guion *q = m->guion;

	return v >= 0 && q->fichas[v].entidad >= 0 ? &m->entities[q->fichas[v].entidad] : NULL;
}

/* Uno de los equipos de la mascara, al azar si hay varios; -1 si no hay. */
static int uno_de(ee_sk_guion *q, unsigned mascara)
{
	int k, n = 0, cual;

	for (k = 0; k < EE_SK_TEAMS; k++)
		n += (mascara >> k) & 1u;
	if (!n)
		return -1;
	cual = n > 1 ? (int)guion_azar(q, (uint32_t)n) : 0;
	for (k = 0; k < EE_SK_TEAMS; k++)
		if (((mascara >> k) & 1u) && !cual--)
			return k;
	return -1;
}

/* Lo que un efecto pone, suma o quita. */
static float cambia(float antes, float base, uint32_t modo, float valor, int porcentaje)
{
	if (porcentaje)
		valor *= 0.01f * base;
	return modo == EE_GV_PONER ? valor : modo == EE_GV_RESTAR ? antes - valor : antes + valor;
}

void pon_marcas(ee_sk_match *m, int i)
{
	ee_sk_entity *e = &m->entities[i];

	/* lo que el guion cita, lo manda el: los jugadores automaticos solo se quedan con lo que hacen
	 * ellos y con los ciudadanos */
	if (e->team != 0 && e->team != m->guion->mundo && !e->building && !ee_sk_is_builder(m, e))
		e->marcas |= EE_SK_MARCA_DEL_GUION;
	else
		e->marcas &= ~(unsigned)EE_SK_MARCA_DEL_GUION;
}

/* -------------------------------------------------------- fuera y de vuelta */

static void se_para(ee_sk_entity *e)
{
	if (e->a_bordo > 0)
		return;
	e->state = EE_SK_IDLE;
	e->modo = EE_SK_MODO_DERECHO;
	e->target = e->pendiente = e->build_site = -1;
	e->escolta = 0;
	e->fuera = 0;
	e->goal_x = e->x;
	e->goal_y = e->y;
	e->ruta_vale = 0;
}

void ee_sk_guion_saca(ee_sk_match *m, int i)
{
	ee_sk_entity *e;
	int f;

	if (!m || !m->guion || i < 0 || (size_t)i >= m->n_entities || !m->entities[i].alive)
		return;
	e = &m->entities[i];
	if (e->marcas & EE_SK_MARCA_FUERA)
		return;
	f = ficha_de(m, i);
	if (f >= 0) {
		m->guion->fichas[f].antes_x = e->x;
		m->guion->fichas[f].antes_y = e->y;
	}
	if (e->a_bordo > 0) { /* baja de su transporte */
		e->a_bordo = 0;
		e->ronda_va = 0;
	}
	se_para(e);
	e->marcas |= EE_SK_MARCA_FUERA;
	e->ausente = EE_SG_SIEMPRE;
	e->selected = 0;
	e->moving = 0;
	if (e->building)
		m->estorbos_cambio = 1;
}

static void vuelve_al_mapa(ee_sk_match *m, int i, float x, float y)
{
	ee_sk_entity *e = &m->entities[i];

	e->marcas &= ~(unsigned)EE_SK_MARCA_FUERA;
	e->ausente = 0.0f;
	e->x = e->goal_x = e->ancla_x = x;
	e->y = e->goal_y = e->ancla_y = y;
	e->ruta_meta = e->ruta_vale = 0;
	if (e->building)
		m->estorbos_cambio = 1;
}

/* ------------------------------------------------------------- donde poner */

/* Las celdas ocupadas por alguien, para no poner dos cosas encima. */
static unsigned char *celdas_ocupadas(const ee_sk_match *m, int lado)
{
	unsigned char *hay = (unsigned char *)ee_calloc((size_t)lado * (size_t)lado, 1);
	size_t i;

	for (i = 0; i < m->n_entities + m->n_sources; i++) {
		float a, b, x, y;
		int cx, cy;

		if (i < m->n_entities) {
			const ee_sk_entity *e = &m->entities[i];

			if (!e->alive || e->building || ee_sk_aboard(e) || (e->marcas & EE_SK_MARCA_ADORNO))
				continue;
			x = e->x;
			y = e->y;
		} else {
			const ee_sk_source *s = &m->sources[i - m->n_entities];

			if (s->dueno >= 0 || !(s->remaining > 0.0f))
				continue;
			x = s->x;
			y = s->y;
		}
		al_marco(m, x, y, &a, &b);
		cx = (int)floorf(a);
		cy = (int)floorf(b);
		if (cx >= 0 && cy >= 0 && cx < lado && cy < lado)
			hay[(size_t)cy * (size_t)lado + (size_t)cx] = 1;
	}
	return hay;
}

/* Como hay que poner algo de ese tipo. */
typedef struct {
	int edificio, vuela, clase, adorno;
	uint32_t tipo;
} como;

/* 1 si un tipo del que la partida no tiene regla es de los que no se mueven. */
static int es_de_construir(const ee_sk_match *m, uint32_t tipo)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, tipo) : NULL;

	return o && !o->air && !(o->velocity > 0.0f) && !ee_sk_es_marcador(tipo);
}

static como como_se_pone(const ee_sk_match *m, uint32_t tipo, int team)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, tipo) : NULL;
	const ee_sk_rule *r = ee_sk_rule_of(m, tipo);
	ee_sk_entity e;
	como c;

	memset(&e, 0, sizeof e);
	e.type_id = tipo;
	e.team = team;
	e.aire = o ? o->air : 0;
	c.tipo = tipo;
	c.edificio = r ? r->building : es_de_construir(m, tipo);
	c.vuela = e.aire != EE_AIR_NONE;
	c.adorno = ee_sk_es_marcador(tipo);
	c.clase = c.edificio ? EE_ANDA_TIERRA : clase_de(m, &e);
	return c;
}

/* 1 si en el centro de esa celda cabe. */
static int cabe_en(const ee_sk_match *m, const como *c, const unsigned char *hay, int lado, int cx,
		int cy)
{
	float x, y, a = (float)cx + 0.5f, b = (float)cy + 0.5f;

	if (cx < 0 || cy < 0 || cx >= lado || cy >= lado)
		return 0;
	x = ((float)cx + (float)cy - m->height) * 0.5f;
	y = ((float)cy - (float)cx + m->height) * 0.5f;
	if (x < 0.0f || y < 0.0f || x > m->width || y > m->height)
		return 0;
	if (c->adorno)
		return 1;
	if (c->edificio) {
		ee_sk_footprint h;

		ee_sk_footprint_at(m, c->tipo, x, y, 0.0f, 0.0f, &h);
		return estado_sitio(m, c->tipo, &h, NULL) == EE_SK_OBRA_OK;
	}
	return !hay[(size_t)cy * (size_t)lado + (size_t)cx] && (c->vuela || !m->caminos ||
		ee_paths_zone(m->caminos, c->clase, ee_paths_cell(m->caminos, a, b)) != 0);
}

/* Donde se pone lo que pide un objeto: en una zona, cerca de otro o las dos cosas. */
typedef struct {
	uint32_t zona;             /* con las especiales, o UINT32_MAX si no pide ninguna */
	uint32_t cercania;
	const ee_sg_lista *otros;  /* o NULL */
} sitio_pedido;

/* Una celda cualquiera de las que valen. 0 si no hay ninguna. */
static int elige_celda(ee_sk_match *m, const como *c, const sitio_pedido *p,
		const unsigned char *hay, int lado, float *x, float *y)
{
	const ee_guion *g = m->guion->g;
	int x0 = 0, y0 = 0, x1 = lado - 1, y1 = lado - 1, ancho, alto, k, cx, cy;
	uint32_t desde, celdas, i, paso;
	float a, b;

	if (p->zona != UINT32_MAX) {
		const ee_guion_zona *z = &g->zonas[p->zona - EE_GUION_ZONA];

		if (z->forma == EE_GZ_RECTANGULO) {
			x0 = (int)floorf(z->x0);
			y0 = (int)floorf(z->y0);
			x1 = (int)floorf(z->x1);
			y1 = (int)floorf(z->y1);
		} else if (z->forma == EE_GZ_CASILLA) {
			x0 = x1 = (int)floorf(z->x);
			y0 = y1 = (int)floorf(z->y);
		}
	} else if (p->otros && p->otros->n) {
		float px, py;
		int radio;

		k = (int)guion_azar(m->guion, (uint32_t)p->otros->n);
		if (!sitio_de(m, p->otros->v[k], &px, &py))
			return 0;
		al_marco(m, px, py, &a, &b);
		radio = p->cercania == 2 ? RADIO_AL_LADO : (int)fmaxf(alcance_de(m, p->otros->v[k],
			p->cercania == 0), (float)RADIO_AL_LADO);
		x0 = (int)floorf(a) - radio;
		x1 = (int)floorf(a) + radio;
		y0 = (int)floorf(b) - radio;
		y1 = (int)floorf(b) + radio;
		if (p->cercania == 2) {
			/* pegado: la celda libre mas cercana */
			int r, i2, j2, medio = (int)floorf(a), medio_b = (int)floorf(b);

			for (r = 0; r <= RADIO_AL_LADO + 4; r++)
				for (j2 = -r; j2 <= r; j2++)
					for (i2 = -r; i2 <= r; i2 += j2 == -r || j2 == r || !r ? 1 : 2 * r)
						if (cabe_en(m, c, hay, lado, medio + i2, medio_b + j2)) {
							del_marco(m, (float)(medio + i2) + 0.5f, (float)(medio_b + j2) + 0.5f, x, y);
							return 1;
						}
			return 0;
		}
	}
	x0 = x0 < 0 ? 0 : x0;
	y0 = y0 < 0 ? 0 : y0;
	x1 = x1 >= lado ? lado - 1 : x1;
	y1 = y1 >= lado ? lado - 1 : y1;
	ancho = x1 - x0 + 1;
	alto = y1 - y0 + 1;
	if (ancho <= 0 || alto <= 0)
		return 0;
	/* unas cuantas al azar y, si no hay suerte, todas por orden */
	celdas = (uint32_t)ancho * (uint32_t)alto;
	desde = guion_azar(m->guion, celdas);
	for (paso = 0; paso < 2; paso++)
		for (i = 0; i < (paso ? celdas : celdas < 48u ? celdas : 48u); i++) {
			uint32_t cual = paso ? (desde + i) % celdas : guion_azar(m->guion, celdas);
			size_t j;
			float gx, gy;

			cx = x0 + (int)(cual % (uint32_t)ancho);
			cy = y0 + (int)(cual / (uint32_t)ancho);
			if (!cabe_en(m, c, hay, lado, cx, cy))
				continue;
			del_marco(m, (float)cx + 0.5f, (float)cy + 0.5f, &gx, &gy);
			if (p->zona != UINT32_MAX && !en_la_zona(m, p->zona, gx, gy))
				continue;
			if (p->otros) {
				for (j = 0; j < p->otros->n; j++) {
					float px, py, d = p->cercania == 2 ? 1.5f :
						fmaxf(alcance_de(m, p->otros->v[j], p->cercania == 0), 1.5f);

					if (sitio_de(m, p->otros->v[j], &px, &py) &&
						largo_exacto(px - gx, py - gy) <= d * EE_SK_CELDA_JUEGO)
						break;
				}
				if (j == p->otros->n)
					continue;
			}
			*x = gx;
			*y = gy;
			return 1;
		}
	return 0;
}

/* ------------------------------------------------------------------- crear */

/* Los tipos que puede ser ese objeto. */
static void tipos_de(ee_sk_match *m, uint32_t objeto, ee_sg_lista *l, unsigned *duenos, int hondo)
{
	ee_sk_guion *q = m->guion;
	const ee_guion_objeto *ob;
	uint32_t i;

	if (!objeto || objeto > q->g->n_objetos || hondo > 16)
		return;
	ob = &q->g->objetos[objeto - 1];
	if (ob->en_mapa || ob->n_refs) {
		for (i = 0; i < ob->n_refs; i++) {
			int f = ficha_de_ref(q, ob->refs[i]), s = f < 0 ? fuente_de_ref(q, ob->refs[i]) : -1;

			if (f >= 0 || s >= 0) {
				lista_pon(l, (int32_t)(f >= 0 ? q->fichas[f].tipo : m->sources[s].object_id));
				if (!hondo)
					*duenos |= 1u << (f >= 0 ? q->fichas[f].equipo : q->mundo);
			}
		}
	} else if (ob->clase) {
		lista_pon(l, (int32_t)ob->clase);
	} else if (ob->familia) {
		for (i = 1; m->economy && i < m->economy->n_objects; i++)
			if (es_de_familia(m, ob->familia, i) && ee_sk_rule_of(m, i) && ee_sk_available(m, 0, i))
				lista_pon(l, (int32_t)i);
	} else {
		tipos_de(m, ob->usa_objeto, l, duenos, hondo + 1);
	}
}

static void pon_atributo(ee_sk_match *m, uint32_t efecto, int32_t v, uint32_t atributo, uint32_t modo,
		float valor, int porcentaje);

static void crea(ee_sk_match *m, uint32_t efecto, const ee_guion_efecto *e)
{
	ee_sk_guion *q = m->guion;
	const ee_guion_objeto *ob;
	ee_sg_lista tipos = { 0 }, otros = { 0 }, nuevos = { 0 };
	unsigned duenos = 0;
	sitio_pedido p;
	unsigned char *hay;
	uint32_t k, cuantos;
	int lado = (int)(m->width + m->height) + 2, fuera;

	if (!e->objeto || e->objeto > q->g->n_objetos)
		return;
	ob = &q->g->objetos[e->objeto - 1];
	tipos_de(m, e->objeto, &tipos, &duenos, 0);
	if (!duenos)
		duenos = equipos_de(q, m, ob->dueno, NULL);
	if (!tipos.n || !duenos) {
		no_se_sabe(q, efecto, tipos.n ? "no juega su dueno" : "no se sabe que crear");
		free(tipos.v);
		return;
	}
	p.zona = ob->en_zona == EE_G3_SI ? ob->zona : UINT32_MAX;
	p.cercania = ob->cercania;
	p.otros = NULL;
	fuera = p.zona < EE_GUION_ZONA;
	if (ob->cerca_de == EE_G3_SI) {
		(void)busca_objeto(m, ob->objeto_cercano, &otros);
		p.otros = &otros;
	}
	if (p.zona == UINT32_MAX && !p.otros) {
		no_se_sabe(q, efecto, "no dice donde");
		free(tipos.v);
		return;
	}
	if (!fuera && p.otros && !otros.n) { /* no queda a quien ponerselo al lado */
		free(tipos.v);
		free(otros.v);
		return;
	}
	if (!m->caminos)
		ee_sk_walls_refresh(m);
	cuantos = ob->maximo ? ob->maximo : ob->minimo ? ob->minimo : 1u;
	hay = celdas_ocupadas(m, lado);
	for (k = 0; k < cuantos; k++) {
		uint32_t tipo = (uint32_t)tipos.v[ob->en_mapa ? k % tipos.n :
			guion_azar(q, (uint32_t)tipos.n)];
		int team = uno_de(q, duenos), nueva;
		como c = como_se_pone(m, tipo, team);
		const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, tipo) : NULL;
		float x = 0.5f * m->width, y = 0.5f * m->height, a, b;
		int32_t v;

		if (!o)
			break;
		if (!fuera && !elige_celda(m, &c, &p, hay, lado, &x, &y))
			break; /* no cabe nadie mas */
		if (team == q->mundo && o->family != EE_SG_FAMILIA_ANIMAL && o->resource_amount > 0.0f &&
			o->resource_type >= EE_RESOURCE_FOOD && o->resource_type <= EE_RESOURCE_IRON) {
			nueva = ee_sk_add_source(m, tipo, o->resource_type, x, y, o->resource_amount);
			if (nueva < 0)
				break;
			v = ~nueva;
			guion_suceso(q, EE_SG_FUENTE, efecto, nueva, x, y);
		} else {
			nueva = ee_sk_spawn_object(m, tipo, team, x, y, c.edificio);
			if (nueva < 0)
				break;
			v = ficha_de(m, nueva);
			if (v < 0)
				break;
			pon_marcas(m, nueva);
			if (tipo == EE_SK_CAPITAL_ID && m->capital[team] < 0)
				m->capital[team] = nueva;
			if (!fuera)
				cuenta_para_la_epoca(m, &m->entities[nueva]);
			if (c.vuela && m->entities[nueva].aire == EE_AIR_HOVER)
				m->entities[nueva].altura = m->entities[nueva].altura_vuelo;
			if (c.vuela && m->entities[nueva].aire == EE_AIR_PLANE)
				m->entities[nueva].altura = m->entities[nueva].altura_vuelo;
			if (fuera)
				ee_sk_guion_saca(m, nueva);
			if (c.edificio)
				ee_sk_walls_refresh(m); /* el siguiente ya no cabe ahi */
		}
		al_marco(m, x, y, &a, &b);
		if (a >= 0.0f && b >= 0.0f && (int)a < lado && (int)b < lado)
			hay[(size_t)(int)b * (size_t)lado + (size_t)(int)a] = 1;
		lista_pon(&nuevos, v);
		if (ob->con_atributo == EE_G3_SI)
			pon_atributo(m, efecto, v, ob->atributo, EE_GV_PONER, (float)(int32_t)ob->atributo_min,
				ob->porcentaje);
	}
	/* lo recien creado es lo que ese objeto quiere decir desde ahora */
	if (!ob->dinamico && nuevos.n)
		fija_objeto(q, e->objeto, &nuevos);
	free(hay);
	free(nuevos.v);
	free(tipos.v);
	free(otros.v);
}

/* ------------------------------------------------------------------ ordenes */

/* Los indices de entidad de una lista, para darles una orden. */
static int *indices_de(ee_sk_match *m, const ee_sg_lista *l, size_t *n)
{
	int *v = (int *)ee_malloc((l->n + 1) * sizeof *v);
	size_t i;

	*n = 0;
	for (i = 0; i < l->n; i++)
		if (entidad_de(m, l->v[i]))
			v[(*n)++] = m->guion->fichas[l->v[i]].entidad;
	return v;
}

/* Vuelve a mandar sobre los que estaban congelados y deja de mandar lo que hicieran. */
static void despierta(ee_sk_match *m, const int *v, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++) {
		m->entities[v[i]].marcas &= ~(unsigned)(EE_SK_MARCA_CONGELADA | EE_SK_MARCA_QUIETA);
		pon_marcas(m, v[i]);
	}
}

static void manda_a_sitio(ee_sk_match *m, const int *v, size_t n, uint32_t tarea, float x, float y)
{
	int team;

	for (team = 0; team < m->n_jugadores; team++) {
		int *suyos = (int *)ee_malloc((n + 1) * sizeof *suyos);
		size_t i, k = 0;

		for (i = 0; i < n; i++)
			if (m->entities[v[i]].team == team)
				suyos[k++] = v[i];
		if (k && tarea == EE_GN_PATRULLAR)
			ee_sk_order_patrol(m, team, suyos, k, x, y);
		else if (k && tarea == EE_GN_ATACAR)
			ee_sk_order_attack_move(m, team, suyos, k, x, y);
		else if (k && tarea == EE_GN_DESCARGAR) {
			/* los que no llevan a nadie van sin mas */
			if (!ee_sk_order_unload(m, team, suyos, k, 0, x, y))
				ee_sk_order_move(m, team, suyos, k, x, y);
		} else if (k)
			ee_sk_order_move(m, team, suyos, k, x, y);
		free(suyos);
	}
}

/* Los que estan fuera del mapa entran por la zona, cada uno en una celda libre. */
static void devuelve_al_mapa(ee_sk_match *m, const int *v, size_t n, uint32_t zona,
		const ee_sg_lista *otros)
{
	int lado = (int)(m->width + m->height) + 2;
	unsigned char *hay = NULL;
	size_t i;

	for (i = 0; i < n; i++) {
		ee_sk_entity *e = &m->entities[v[i]];
		como c;
		sitio_pedido p;
		float x, y, a, b;
		int f;

		if (!(e->marcas & EE_SK_MARCA_FUERA))
			continue;
		if (!m->caminos)
			ee_sk_walls_refresh(m);
		if (!hay)
			hay = celdas_ocupadas(m, lado);
		c = como_se_pone(m, e->type_id, e->team);
		c.edificio = e->building;
		if (zona == EE_GUION_ANTERIOR) {
			f = ficha_de(m, v[i]);
			if (f < 0)
				continue;
			vuelve_al_mapa(m, v[i], m->guion->fichas[f].antes_x, m->guion->fichas[f].antes_y);
			if (!e->building)
				pon_en_su_sitio(m, v[i]);
			continue;
		}
		p.zona = zona;
		p.cercania = 2;
		p.otros = otros;
		if (!elige_celda(m, &c, &p, hay, lado, &x, &y))
			continue; /* el manual: si no hay sitio, no vuelve */
		vuelve_al_mapa(m, v[i], x, y);
		al_marco(m, x, y, &a, &b);
		hay[(size_t)(int)b * (size_t)lado + (size_t)(int)a] = 1;
	}
	free(hay);
}

static void manda_a_zona(ee_sk_match *m, uint32_t efecto, const ee_guion_efecto *e,
		const ee_sg_lista *l)
{
	const ee_guion *g = m->guion->g;
	size_t n, i;
	int *v = indices_de(m, l, &n);
	float x, y;

	despierta(m, v, n);
	if (e->zona_destino == EE_GUION_FUERA) {
		for (i = 0; i < n; i++)
			ee_sk_guion_saca(m, v[i]);
	} else if (e->zona_destino == EE_GUION_ANTERIOR) {
		devuelve_al_mapa(m, v, n, EE_GUION_ANTERIOR, NULL);
	} else if (e->zona_destino - EE_GUION_ZONA < g->n_zonas) {
		int *van = (int *)ee_malloc((n + 1) * sizeof *van);
		size_t k = 0;

		/* los que vuelven ya estan en la zona: no hace falta que vayan */
		for (i = 0; i < n; i++)
			if (!(m->entities[v[i]].marcas & EE_SK_MARCA_FUERA))
				van[k++] = v[i];
		devuelve_al_mapa(m, v, n, e->zona_destino, NULL);
		zona_centro(m, &g->zonas[e->zona_destino - EE_GUION_ZONA], &x, &y);
		manda_a_sitio(m, van, k, e->tarea, x, y);
		if (e->tarea == EE_GN_GUARNECER)
			no_se_sabe(m->guion, efecto, "guarnecerse en una zona");
		free(van);
	}
	free(v);
}

static void manda_a_objeto(ee_sk_match *m, uint32_t efecto, const ee_guion_efecto *e,
		const ee_sg_lista *l)
{
	ee_sk_guion *q = m->guion;
	ee_sg_lista a_quien = { 0 };
	size_t n, i, k;
	int *v = indices_de(m, l, &n), t;
	float x, y;
	ee_sk_entity *o;

	despierta(m, v, n);
	(void)busca_objeto(m, e->objeto_destino, &a_quien);
	/* a uno que siga en el mapa */
	for (k = 0; k < a_quien.n && !sitio_de(m, a_quien.v[k], &x, &y); k++)
		;
	if (k == a_quien.n || !n) {
		free(a_quien.v);
		free(v);
		return;
	}
	devuelve_al_mapa(m, v, n, UINT32_MAX, &a_quien);
	o = entidad_de(m, a_quien.v[k]);
	t = o ? q->fichas[a_quien.v[k]].entidad : -1;
	if (e->tarea == EE_GN_PATRULLAR || e->tarea == EE_GN_ATACAR || e->tarea == EE_GN_DESCARGAR) {
		manda_a_sitio(m, v, n, e->tarea, x, y);
	} else {
		for (i = 0; i < n; i++) {
			ee_sk_entity *u = &m->entities[v[i]];
			int team = u->team, hecho = 0;

			if (v[i] == t || u->building)
				continue;
			if (!o) { /* una fuente */
				if (ee_sk_is_builder(m, u) || ee_economy_fishes(u->type_id)) {
					ee_sk_order_gather(m, team, &v[i], 1, ~a_quien.v[k]);
					hecho = u->state == EE_SK_GATHER;
				}
			} else if (ee_sk_enemigos(m, team, o->team)) {
				if (team == q->mundo)
					u->marcas |= EE_SK_MARCA_HOSTIL;
				ee_sk_order_attack(m, team, &v[i], 1, t);
				hecho = u->state == EE_SK_ATTACK || u->state == EE_SK_CONVERT;
				if (!hecho) { /* aun no lo ve, o no puede con el: va hacia alli */
					ee_sk_order_attack_move(m, team, &v[i], 1, x, y);
					hecho = 1;
				}
			} else if (ee_sk_transport_slots(m, o) > 0 && o->team == team) {
				hecho = ee_sk_order_board(m, team, &v[i], 1, t) > 0;
			} else if (o->building && o->team == team && e->tarea == EE_GN_GUARNECER) {
				hecho = ee_sk_order_populate(m, team, &v[i], 1, t) > 0;
			} else if (o->building && o->team == team && ee_sk_is_builder(m, u) &&
				(o->under_construction || o->hp < o->max_hp)) {
				hecho = o->under_construction ? ee_sk_order_work(m, team, &v[i], 1, t) > 0 :
					ee_sk_order_repair(m, team, &v[i], 1, t) > 0;
			}
			if (hecho)
				v[i] = -1;
		}
		for (i = k = 0; i < n; i++)
			if (v[i] >= 0)
				v[k++] = v[i];
		manda_a_sitio(m, v, k, EE_GN_NORMAL, x, y);
	}
	if (e->tarea > EE_GN_GUARNECER)
		no_se_sabe(q, efecto, "esa tarea");
	free(a_quien.v);
	free(v);
}

enum { POSTURA_EXPLORA = 0, POSTURA_QUIETA, POSTURA_CERRADA, POSTURA_ABIERTA, POSTURA_PATRULLA,
	POSTURA_BUSCA, POSTURA_MANTIENE, POSTURA_GUARDIA, POSTURA_ACOSA, POSTURA_CAUTA, POSTURA_AGRESIVA };

static void pon_postura(ee_sk_match *m, uint32_t efecto, uint32_t postura, int i)
{
	ee_sk_entity *e = &m->entities[i];
	static const int actitud[] = { EE_SK_AGRESIVO, EE_SK_AGRESIVO, EE_SK_AGRESIVO, EE_SK_AGRESIVO,
		EE_SK_AGRESIVO, EE_SK_AGRESIVO, EE_SK_MANTIENE, EE_SK_DEFIENDE, EE_SK_AGRESIVO, EE_SK_DEFIENDE,
		EE_SK_AGRESIVO };

	if (postura > POSTURA_AGRESIVA) {
		no_se_sabe(m->guion, efecto, "esa postura");
		return;
	}
	if (postura == POSTURA_CERRADA || postura == POSTURA_ABIERTA) {
		(void)ee_sk_lock_gate(m, e->team, i, postura == POSTURA_CERRADA);
		return;
	}
	if (e->building)
		return;
	e->marcas &= ~(unsigned)EE_SK_MARCA_QUIETA;
	if (postura == POSTURA_QUIETA) {
		e->marcas |= EE_SK_MARCA_QUIETA;
		if (e->state == EE_SK_ATTACK || e->state == EE_SK_IDLE)
			se_para(e);
		return;
	}
	if (postura == POSTURA_EXPLORA || postura == POSTURA_BUSCA) {
		if (!(e->marcas & EE_SK_MARCA_FUERA) && !ee_sk_order_explore(m, e->team, &i, 1))
			no_se_sabe(m->guion, efecto, "que explore");
		return;
	}
	e->actitud = actitud[postura];
	e->fuera = 0;
	e->ancla_x = e->x;
	e->ancla_y = e->y;
}

/* --------------------------------------------------------------- atributos */

static void pon_atributo(ee_sk_match *m, uint32_t efecto, int32_t v, uint32_t atributo, uint32_t modo,
		float valor, int porcentaje)
{
	ee_sk_guion *q = m->guion;
	ee_sk_entity *e = entidad_de(m, v);
	const ee_economy_object *o;
	ee_sk_stats stats;
	float x;

	if (atributo >= EE_GU_VARIABLE_1 && atributo <= EE_GU_VARIABLE_3 && v >= 0) {
		int32_t *var = &q->fichas[v].variable[atributo - EE_GU_VARIABLE_1];

		*var = (int32_t)cambia((float)*var, 0.0f, modo, valor, 0);
		return;
	}
	if (atributo == EE_GU_PUDRIRSE && v >= 0) {
		ee_sg_ficha *f = &q->fichas[v];
		float mas = porcentaje ? 0.01f * valor * EE_SG_CADAVER : valor;

		mas = modo == EE_GV_PONER ? mas - EE_SG_CADAVER : modo == EE_GV_RESTAR ? -mas : mas;
		f->dura_mas += mas;
		if (f->cadaver > 0.0f)
			f->cadaver = fmaxf(f->cadaver + mas, 0.1f);
		return;
	}
	if (atributo >= EE_GU_ALGUN_RECURSO && atributo <= EE_GU_HIERRO) {
		uint32_t cual = atributo > EE_GU_ALGUN_RECURSO ? recursos[atributo - EE_GU_PIEDRA] : 0u;

		if (v < 0) {
			ee_sk_source *s = &m->sources[~v];

			if (cual && s->resource_type != cual)
				return;
			s->remaining = fmaxf(cambia(s->remaining, s->initial, modo, valor, porcentaje), 0.0f);
			s->initial = fmaxf(s->initial, s->remaining);
			return;
		}
		if (!e)
			return;
		o = m->economy ? ee_economy_get(m->economy, e->type_id) : NULL;
		if (e->team == q->mundo && o && o->family == EE_SG_FAMILIA_ANIMAL) {
			x = q->fichas[v].comida < 0.0f ? o->resource_amount : q->fichas[v].comida;
			q->fichas[v].comida = fmaxf(cambia(x, o->resource_amount, modo, valor, porcentaje), 0.0f);
			return;
		}
		if (!ee_sk_is_builder(m, e)) {
			no_se_sabe(q, efecto, "recursos en algo que no los lleva");
			return;
		}
		if (!cual)
			cual = e->carga_tipo ? e->carga_tipo : EE_RESOURCE_FOOD;
		x = e->carga_tipo == cual ? e->carga : 0.0f;
		e->carga = fmaxf(cambia(x, o ? o->capacity : 0.0f, modo, valor, porcentaje), 0.0f);
		e->carga_tipo = cual;
		return;
	}
	if (!e)
		return;
	ee_sk_stats_team(m, e->team, e->type_id, e->building, &stats);
	switch (atributo) {
	case EE_GU_VIDA:
		x = cambia(e->hp, e->max_hp, modo, valor, porcentaje);
		if (x <= 0.0f)
			retira_entidad(m, q->fichas[v].entidad, 1);
		else
			e->hp = fminf(x, e->max_hp);
		break;
	case EE_GU_VUELO:
		x = cambia(stats.tiempo_vuelo - e->combustible, stats.tiempo_vuelo, modo, valor, porcentaje);
		e->combustible = stats.tiempo_vuelo - x;
		break;
	case EE_GU_GUARNICION:
		o = m->economy ? ee_economy_get(m->economy, e->type_id) : NULL;
		if (!e->building || ee_sk_is_shelter(e) || !o || !o->garrison_max) {
			no_se_sabe(q, efecto, "guarnicion de algo que no la tiene");
			break;
		}
		x = cambia((float)e->dentro, (float)o->garrison_max, modo, valor, porcentaje);
		e->dentro = (int)fmaxf(fminf(x, (float)o->garrison_max), 0.0f);
		break;
	case EE_GU_ESCALA:
		q->fichas[v].escala = fmaxf(cambia(q->fichas[v].escala, 1.0f, modo,
			valor, porcentaje), 0.01f);
		break;
	case EE_GU_PODER:
		e->poder = fmaxf(fminf(cambia(e->poder, 100.0f, modo, valor, porcentaje), 100.0f), 0.0f);
		break;
	case EE_GU_CONSTRUIDO:
		break; /* lo que se crea ya esta hecho */
	default:
		no_se_sabe(q, efecto, ee_guion_nombre_atributo_unidad(atributo));
	}
}

/* Cambia los datos de una clase para un equipo. */
static void cambia_clase(ee_sk_match *m, uint32_t efecto, const ee_guion_efecto *e, int team,
		uint32_t tipo)
{
	ee_sk_guion *q = m->guion;
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, tipo) : NULL;
	float v = (float)e->valor * (e->modo == EE_GV_RESTAR ? -1.0f : 1.0f);
	float base = 0.0f;
	size_t i, n = 0;

	if (!o)
		return;
	if (e->atributo == EE_GU_IA_ANIMAL) {
		for (i = 0; i < q->n_quietos; i++)
			if (q->quietos[i] != tipo)
				q->quietos[n++] = q->quietos[i];
		q->n_quietos = n;
		if (v < 0.0f) {
			if (q->n_quietos == q->caben_quietos) {
				q->caben_quietos = 2 * q->caben_quietos + 8;
				q->quietos = (uint32_t *)ee_realloc(q->quietos, q->caben_quietos * sizeof *q->quietos);
			}
			q->quietos[q->n_quietos++] = tipo;
		}
		for (i = 0; i < m->n_entities; i++)
			if (m->entities[i].alive && m->entities[i].team == team && m->entities[i].type_id == tipo) {
				if (v < 0.0f)
					m->entities[i].marcas |= EE_SK_MARCA_QUIETA;
				else
					m->entities[i].marcas &= ~(unsigned)EE_SK_MARCA_QUIETA;
			}
		return;
	}
	switch (e->atributo) {
	case EE_GU_MAS_VIDA: base = o->hit_points; break;
	case EE_GU_MAS_ATAQUE: base = o->attack; break;
	case EE_GU_MAS_VELOCIDAD: base = o->velocity / VELOCIDAD_VISTA; break;
	case EE_GU_MAS_VISTA: base = o->sight; break;
	case EE_GU_MAS_ALCANCE: base = o->attack_range; break;
	default:
		no_se_sabe(q, efecto, ee_guion_nombre_atributo_unidad(e->atributo));
		return;
	}
	if (e->porcentaje)
		v *= 0.01f * base;
	if (e->modo == EE_GV_PONER)
		v -= base;
	switch (e->atributo) {
	case EE_GU_MAS_VIDA:
		bonifica_clase(m, team, tipo, base > 0.0f ? v / base : 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
		break;
	case EE_GU_MAS_ATAQUE:
		bonifica_clase(m, team, tipo, 0.0f, v, 0.0f, 0.0f, 0.0f);
		break;
	case EE_GU_MAS_VELOCIDAD:
		bonifica_clase(m, team, tipo, 0.0f, 0.0f, v * VELOCIDAD_VISTA, 0.0f, 0.0f);
		break;
	case EE_GU_MAS_VISTA:
		bonifica_clase(m, team, tipo, 0.0f, 0.0f, 0.0f, v, 0.0f);
		break;
	default:
		bonifica_clase(m, team, tipo, 0.0f, 0.0f, 0.0f, 0.0f, v);
	}
}

/* Da ese nombre, o ese cambio, a cada clase y dueno que salga en la lista. */
static void por_clases(ee_sk_match *m, uint32_t efecto, const ee_guion_efecto *e, const ee_sg_lista *l)
{
	ee_sk_guion *q = m->guion;
	const ee_guion_objeto *ob = &q->g->objetos[e->objeto - 1];
	ee_sg_lista pares = { 0 };
	size_t i, k;
	int team;

	/* primero se apuntan: al cambiar la vida puede morir alguno */
	for (i = 0; i < l->n; i++)
		if (l->v[i] >= 0) {
			const ee_sg_ficha *f = &q->fichas[l->v[i]];

			lista_pon(&pares, (int32_t)(f->tipo * EE_SK_TEAMS) + f->equipo);
		}
	if (!pares.n && ob->clase && !ob->en_mapa) { /* aun no hay ninguna: vale para las que vengan */
		unsigned quienes = equipos_de(q, m, ob->dueno, NULL);

		for (team = 0; team < m->n_jugadores; team++)
			if (quienes & (1u << team))
				lista_pon(&pares, (int32_t)(ob->clase * EE_SK_TEAMS) + team);
	}
	for (i = 0; i < pares.n; i++) {
		uint32_t tipo = (uint32_t)pares.v[i] / EE_SK_TEAMS;

		team = (int)((uint32_t)pares.v[i] % EE_SK_TEAMS);
		for (k = 0; k < i && pares.v[k] != pares.v[i]; k++)
			;
		if (k < i)
			continue;
		if (e->accion == EE_GO_CLASE) {
			cambia_clase(m, efecto, e, team, tipo);
			continue;
		}
		for (k = 0; k < q->n_nombres; k++)
			if (q->nombres[k].equipo == team && q->nombres[k].tipo == tipo)
				break;
		if (k == q->n_nombres) {
			if (q->n_nombres == q->caben_nombres) {
				q->caben_nombres = 2 * q->caben_nombres + 16;
				q->nombres = (ee_sg_nombre *)ee_realloc(q->nombres,
					q->caben_nombres * sizeof *q->nombres);
			}
			q->n_nombres++;
		}
		q->nombres[k].equipo = team;
		q->nombres[k].tipo = tipo;
		q->nombres[k].efecto = efecto;
	}
	free(pares.v);
}

/* De grados. La de la biblioteca puede cambiar en la ultima cifra de un sistema a otro. */
static double seno(double grados)
{
	double x, x2;

	while (grados > 180.0)
		grados -= 360.0;
	while (grados < -180.0)
		grados += 360.0;
	if (grados > 90.0)
		grados = 180.0 - grados;
	else if (grados < -90.0)
		grados = -180.0 - grados;
	x = grados * 0.017453292519943295;
	x2 = x * x;
	return x * (1.0 - x2 / 6.0 * (1.0 - x2 / 20.0 * (1.0 - x2 / 42.0 * (1.0 - x2 / 72.0 *
		(1.0 - x2 / 110.0)))));
}

static void orienta(const ee_guion_efecto *e, ee_sk_entity *o)
{
	/* 0 grados, arriba a la derecha de la pantalla, y en contra de las agujas del reloj: los ejes del
	 * marco del juego */
	float dx = (float)seno((double)e->valor + 90.0), dy = (float)seno((double)e->valor);

	/* que gire poco a poco es solo dibujo: aqui, de golpe */
	o->dir_x = (dx + dy) * 0.70710678f;
	o->dir_y = (dy - dx) * 0.70710678f;
}

static void hace_objeto(ee_sk_match *m, uint32_t efecto, const ee_guion_efecto *e)
{
	ee_sk_guion *q = m->guion;
	ee_sg_lista l = { 0 };
	unsigned para;
	size_t i;

	if (e->accion == EE_GO_CREAR) {
		crea(m, efecto, e);
		return;
	}
	if (!e->objeto || e->objeto > q->g->n_objetos)
		return;
	/* aunque haya menos de las que pide, el efecto es para las que hay (suposicion) */
	(void)busca_objeto(m, e->objeto, &l);
	switch (e->accion) {
	case EE_GO_MANDAR_A_OBJETO:
		manda_a_objeto(m, efecto, e, &l);
		break;
	case EE_GO_MANDAR_A_ZONA:
		manda_a_zona(m, efecto, e, &l);
		break;
	case EE_GO_NOMBRE: case EE_GO_CLASE:
		por_clases(m, efecto, e, &l);
		break;
	default:
		para = e->accion == EE_GO_DUENO ? equipos_de(q, m, e->dueno, NULL) : 0u;
		for (i = 0; i < l.n; i++) {
			ee_sk_entity *o = entidad_de(m, l.v[i]);
			int n = o ? q->fichas[l.v[i]].entidad : -1, team;

			if (e->accion == EE_GO_ATRIBUTO) {
				pon_atributo(m, efecto, l.v[i], e->atributo, e->modo, (float)e->valor, e->porcentaje);
				continue;
			}
			if (!o) {
				if (l.v[i] < 0 && (e->accion == EE_GO_MATAR || e->accion == EE_GO_QUITAR))
					m->sources[~l.v[i]].remaining = 0.0f;
				if (l.v[i] >= 0 && e->accion == EE_GO_QUITAR)
					q->fichas[l.v[i]].cadaver = 0.0f;
				continue;
			}
			switch (e->accion) {
			case EE_GO_CONGELAR:
				se_para(o);
				o->marcas |= EE_SK_MARCA_CONGELADA;
				break;
			case EE_GO_DESCONGELAR:
				o->marcas &= ~(unsigned)EE_SK_MARCA_CONGELADA;
				break;
			case EE_GO_MATAR:
				retira_entidad(m, n, 1);
				break;
			case EE_GO_QUITAR:
				retira_entidad(m, n, 0);
				/* desaparece del todo: ni cadaver ni comida */
				q->fichas[l.v[i]].entidad = -1;
				q->fichas[l.v[i]].cadaver = 0.0f;
				break;
			case EE_GO_POSTURA:
				pon_postura(m, efecto, e->postura, n);
				break;
			case EE_GO_DUENO:
				team = uno_de(q, para);
				if (team < 0 || team == o->team)
					break;
				cambia_de_dueno(m, n, team);
				q->fichas[l.v[i]].equipo = team;
				o->marcas &= ~(unsigned)EE_SK_MARCA_HOSTIL;
				pon_marcas(m, n);
				if (o->type_id == EE_SK_CAPITAL_ID && m->capital[team] < 0)
					m->capital[team] = n;
				cuenta_para_la_epoca(m, o);
				break;
			case EE_GO_ORIENTAR:
				orienta(e, o);
				break;
			default:
				no_se_sabe(q, efecto, "esa accion");
			}
		}
	}
	free(l.v);
}

/* ----------------------------------------------------------------- jugador */

static void cambia_jugador(ee_sk_match *m, uint32_t efecto, const ee_guion_efecto *e, int team)
{
	ee_sk_guion *q = m->guion;
	uint32_t a = e->atributo_jugador, k;
	int signo = e->modo_jugador == EE_GVJ_RESTAR ? -1 : 1;
	int pone = e->modo_jugador == EE_GVJ_PONER;

	if (a <= EE_GA_HIERRO) {
		uint32_t cual = a == EE_GA_ALGUN_RECURSO ? guion_azar(q, 5) : a - EE_GA_PIEDRA;

		for (k = 0; k < 5; k++) {
			float *s = &m->stock[team][recursos[k]];

			if (a != EE_GA_TODOS_RECURSOS && k != cual)
				continue;
			*s = fmaxf((pone ? 0.0f : *s) + (float)signo * (float)e->cantidad, 0.0f);
		}
	} else if (a >= EE_GA_VARIABLE_0 && a <= EE_GA_VARIABLE_9) {
		int32_t *v = &q->variable[team][a - EE_GA_VARIABLE_0];

		*v = (pone ? 0 : *v) + signo * e->cantidad;
	} else if (a == EE_GA_TOPE_POBLACION) {
		q->tope[team] = (pone ? 0 : q->tope[team]) + signo * e->cantidad;
		if (q->tope[team] < 0)
			q->tope[team] = 0;
	} else {
		no_se_sabe(q, efecto, ee_guion_nombre_atributo_jugador(a));
	}
}

static void pon_tecnologia(ee_sk_match *m, uint32_t efecto, const ee_guion_efecto *e, int team)
{
	ee_sk_guion *q = m->guion;
	unsigned char *t;
	size_t i;

	if (e->tecnologia >= q->n_tecnologias) {
		no_se_sabe(q, efecto, "una tecnologia que no esta en el arbol");
		return;
	}
	t = &q->tecnologias[(size_t)team * q->n_tecnologias + e->tecnologia];
	*t = e->dar ? EE_SG_TEC_DADA : EE_SG_TEC_QUITADA;
	/* los que se llenaron con la mejora quitada */
	for (i = 0; e->dar && i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].building && m->entities[i].team == team)
			mejora_si_lleno(m, (int)i);
}

/* Donde mira la camara, va la bengala o cae el efecto. 0 si no hay sitio. */
static int punto_de(ee_sk_match *m, int en_zona, uint32_t zona, uint32_t objeto, float *x, float *y,
		int *entidad)
{
	ee_sg_lista l = { 0 };
	size_t i;
	int hay = 0;

	*entidad = -1;
	*x = *y = -1.0f;
	if (en_zona) {
		if (zona < EE_GUION_ZONA || zona - EE_GUION_ZONA >= m->guion->g->n_zonas)
			return 0;
		zona_centro(m, &m->guion->g->zonas[zona - EE_GUION_ZONA], x, y);
		return 1;
	}
	(void)busca_objeto(m, objeto, &l);
	for (i = 0; i < l.n && !hay; i++)
		if (sitio_de(m, l.v[i], x, y)) {
			hay = 1;
			*entidad = l.v[i] < 0 ? -1 : m->guion->fichas[l.v[i]].entidad;
		}
	free(l.v);
	if (!hay)
		*x = *y = -1.0f;
	return hay;
}

static void gana(ee_sk_match *m, unsigned quienes, uint32_t efecto)
{
	int k, mio = (int)(quienes & 1u);

	for (k = 1; k < m->n_jugadores && !mio; k++)
		mio = ((quienes >> k) & 1u) && ee_sk_aliados(m, 0, k);
	m->result = mio ? 1 : -1;
	guion_suceso(m->guion, mio ? EE_SG_VICTORIA : EE_SG_DERROTA, efecto, -1, -1.0f, -1.0f);
}

static void hace_jugador(ee_sk_match *m, uint32_t efecto, const ee_guion_efecto *e)
{
	ee_sk_guion *q = m->guion;
	unsigned quienes = equipos_de(q, m, e->jugador, NULL), otros;
	int a, b, entidad;
	float x, y;

	switch (e->accion) {
	case EE_GP_VICTORIA:
		gana(m, quienes, efecto);
		return;
	case EE_GP_DERROTA:
		if (quienes & 1u) {
			m->result = -1;
			guion_suceso(q, EE_SG_DERROTA, efecto, -1, -1.0f, -1.0f);
			return;
		}
		quienes &= ~(1u << q->mundo);
		if (quienes) {
			ee_alianzas_elimina(&m->alianzas, quienes);
			ee_sk_relaciones(m);
		}
		return;
	case EE_GP_CAMARA: case EE_GP_BENGALA:
		if (!(quienes & 1u))
			return;
		(void)punto_de(m, e->camara_en_zona, e->zona_camara, e->objeto_camara, &x, &y, &entidad);
		if (x >= 0.0f || e->accion == EE_GP_CAMARA) /* sin sitio, solo se acerca o se aleja */
			guion_suceso(q, e->accion == EE_GP_CAMARA ? EE_SG_CAMARA : EE_SG_BENGALA, efecto,
				entidad, x, y);
		if (e->accion == EE_GP_CAMARA) {
			ee_sg_suceso *s = &q->sucesos[(q->n_sucesos - 1) % EE_SG_SUCESOS];

			(void)punto_de(m, e->ia_en_zona, e->ia_zona, e->ia_objeto, &s->mira_x, &s->mira_y, &s->mira);
		}
		return;
	case EE_GP_FUNDIDO_ENTRADA: case EE_GP_FUNDIDO_SALIDA:
		if (quienes & 1u)
			guion_suceso(q, e->accion == EE_GP_FUNDIDO_ENTRADA ? EE_SG_FUNDIDO_ENTRADA :
				EE_SG_FUNDIDO_SALIDA, efecto, -1, -1.0f, -1.0f);
		return;
	case EE_GP_DIPLOMACIA:
		otros = equipos_de(q, m, e->jugador2, NULL);
		for (a = 0; a < m->n_jugadores; a++)
			for (b = 0; b < m->n_jugadores; b++)
				if (a != b && (quienes & (1u << a)) && (otros & (1u << b)))
					ee_alianzas_pon(&m->alianzas, a, b, e->diplomacia ? EE_REL_ENEMIGO : EE_REL_ALIADO);
		ee_sk_relaciones(m);
		return;
	default:
		break;
	}
	for (a = 0; a < m->n_jugadores; a++) {
		if (!(quienes & (1u << a)))
			continue;
		switch (e->accion) {
		case EE_GP_ATRIBUTO:
			cambia_jugador(m, efecto, e, a);
			break;
		case EE_GP_TECNOLOGIA:
			pon_tecnologia(m, efecto, e, a);
			break;
		case EE_GP_PUNTOS_CIV:
			q->puntos_civ[a] += (int32_t)e->clase_texto;
			break;
		case EE_GP_VISIBLE:
			q->ve_todo |= 1u << a;
			if (m->niebla)
				ee_vision_revela(&m->niebla->vision, (ee_jugadores)(1u << a));
			break;
		case EE_GP_NO_VISIBLE:
			q->ve_todo &= ~(1u << a);
			break;
		default:
			no_se_sabe(q, efecto, "esa accion");
		}
	}
}

/* ------------------------------------------------------------ lo demas */

static void hace_partida(ee_sk_match *m, uint32_t efecto, const ee_guion_efecto *e)
{
	ee_sk_guion *q = m->guion;
	int entidad;
	float x, y;

	switch (e->accion) {
	case EE_GT_HORA:
		q->hora = (float)(e->hora % 24u);
		break;
	case EE_GT_CICLO:
		q->ciclo = (float)e->ciclo;
		break;
	case EE_GT_CALAMIDAD:
		if (!punto_de(m, e->grafico_en_zona, e->zona_grafico, e->objeto_grafico, &x, &y, &entidad))
			break;
		if (!guion_calamidad(m, q->mundo, e->grafico, entidad, x, y))
			no_se_sabe(q, efecto, "esa calamidad en ese sitio");
		break;
	case EE_GT_GRAFICO:
		if (punto_de(m, e->grafico_en_zona, e->zona_grafico, e->objeto_grafico, &x, &y, &entidad))
			guion_suceso(q, EE_SG_GRAFICO, efecto, entidad, x, y);
		break;
	case EE_GT_EMPIEZA_CINEMATICA:
		q->cine = 1;
		q->cine_velocidad = e->velocidad >= 0.1f && e->velocidad <= 20.0f ? e->velocidad : 1.0f;
		guion_suceso(q, EE_SG_CINE_EMPIEZA, efecto, -1, -1.0f, -1.0f);
		break;
	case EE_GT_ACABA_CINEMATICA:
		acaba_cine(m);
		break;
	default:
		no_se_sabe(q, efecto, "el motor no tiene ese tiempo");
	}
}

static void hace_ia(ee_sk_match *m, uint32_t efecto, const ee_guion_efecto *e)
{
	ee_sk_guion *q = m->guion;
	unsigned quienes = equipos_de(q, m, e->jugador, NULL) & ~(1u | 1u << q->mundo);
	ee_sg_lista l = { 0 };
	int k, entidad, *v;
	uint32_t i;
	size_t n;
	float x, y;

	switch (e->accion) {
	case EE_GI_INTERRUPTOR:
		if (e->ia[1] != 0) {
			no_se_sabe(q, efecto, "ese ajuste de la maquina");
			break;
		}
		for (k = 0; k < m->n_jugadores; k++)
			if (quienes & (1u << k))
				m->ia[k].automatico = e->ia_encendido != 0;
		break;
	case EE_GI_GRUPO:
		if (e->ia_en_zona && e->ia_zona == EE_GUION_FUERA)
			break;
		if (!punto_de(m, e->ia_en_zona, e->ia_zona, e->ia_objeto, &x, &y, &entidad)) {
			no_se_sabe(q, efecto, "no hay sitio al que mandar al grupo");
			break;
		}
		for (i = 0; i < e->n_grupo; i++)
			(void)busca_objeto(m, e->grupo[i], &l);
		v = indices_de(m, &l, &n);
		despierta(m, v, n);
		/* atacar o defender un sitio es ir alli atacando a quien se cruce; quien defiende, se queda */
		manda_a_sitio(m, v, n, EE_GN_ATACAR, x, y);
		for (i = 0; i < n; i++)
			m->entities[v[i]].actitud = e->ia_ataca ? EE_SK_AGRESIVO : EE_SK_DEFIENDE;
		free(v);
		free(l.v);
		break;
	default:
		no_se_sabe(q, efecto, "los jugadores automaticos no lo tienen en cuenta");
	}
}

void guion_haz(ee_sk_match *m, uint32_t efecto)
{
	ee_sk_guion *q = m->guion;
	const ee_guion_efecto *e;
	ee_sg_disparador *d;
	int entidad;
	float x, y;

	if (!efecto || efecto > q->g->n_efectos)
		return;
	e = &q->g->efectos[efecto - 1];
	q->hechos++;
	switch (e->clase) {
	case EE_GE_OBJETO:
		hace_objeto(m, efecto, e);
		break;
	case EE_GE_JUGADOR:
		hace_jugador(m, efecto, e);
		break;
	case EE_GE_DISPARADOR:
		if (e->disparador >= q->g->n_disparadores)
			break;
		d = &q->disparadores[e->disparador];
		if (e->accion == EE_GD_ENCENDER || e->accion == EE_GD_APAGAR) {
			if (d->encendido != (e->accion == EE_GD_ENCENDER))
				d->cierta = 0;
			d->encendido = e->accion == EE_GD_ENCENDER;
			/* volverlo a encender lo deja como nuevo: puede volver a disparar */
		} else {
			d->disparado = e->accion == EE_GD_DISPARADO;
		}
		break;
	case EE_GE_MEDIA:
		if (e->accion == EE_GM_TEXTO) {
			if (q->n_textos == q->caben_textos) {
				q->caben_textos = 2 * q->caben_textos + 16;
				q->textos = (uint32_t *)ee_realloc(q->textos, q->caben_textos * sizeof *q->textos);
			}
			q->textos[q->n_textos++] = efecto;
			guion_suceso(q, EE_SG_TEXTO, efecto, -1, -1.0f, -1.0f);
			break;
		}
		if (!(equipos_de(q, m, e->jugador_destino, NULL) & 1u))
			break;
		x = y = -1.0f;
		entidad = -1;
		if (e->accion == EE_GM_DIALOGO && e->objeto)
			(void)punto_de(m, 0, 0, e->objeto, &x, &y, &entidad);
		guion_suceso(q, e->accion == EE_GM_SONIDO ? EE_SG_SONIDO : e->accion == EE_GM_DIALOGO ?
			EE_SG_DIALOGO : EE_SG_CHARLA, efecto, entidad, x, y);
		break;
	case EE_GE_PARTIDA:
		hace_partida(m, efecto, e);
		break;
	case EE_GE_IA:
		hace_ia(m, efecto, e);
		break;
	default:
		break;
	}
}

void ee_sk_guion_haz(ee_sk_match *m, uint32_t efecto)
{
	if (m && m->guion)
		guion_haz(m, efecto);
}
