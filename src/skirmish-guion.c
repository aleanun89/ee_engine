/* SPDX-License-Identifier: GPL-3.0-only */
/* El guion de una mision: su reloj, sus disparadores y lo que preguntan. Lo que hacen esta en
 * skirmish-guion-efectos.c y como funciona todo, en docs/CAMPANAS.md. */
#include "skirmish-guion-interno.h"

#include "ee/ee.h"
#include "ee/paths.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Celdas del juego de hueco hasta las que dos cosas estan una al lado de otra. Valor propio: la
 * que da el manual es estar pegadas, y aqui las unidades se paran algo antes. */
#define AL_LADO 1.5f
/* Segundos que se esta muriendo quien ya no se levanta (estado 6001). */
#define MURIENDO 5.0f
/* Fondo desde el que el agua separa continentes. El manual del editor dice que dos o mas, y que
 * por uno se vadea; los fondos de los 63 escenarios van de 0,408 en 0,408, asi que dos son 0,817. */
#define OCEANO (-0.75f)
/* Hasta donde se levantan los ciudadanos a por el animal que acaban de cazar, en celdas. */
#define CAZA_CERCA 4.0f

/* ------------------------------------------------------------------ varios */

void lista_pon(ee_sg_lista *l, int32_t v)
{
	if (l->n == l->caben) {
		l->caben = 2 * l->caben + 16;
		l->v = (int32_t *)ee_realloc(l->v, l->caben * sizeof *l->v);
	}
	l->v[l->n++] = v;
}

uint32_t guion_azar(ee_sk_guion *q, uint32_t n)
{
	uint32_t a = q->azar ? q->azar : 0x9e3779b9u;

	a ^= a << 13;
	a ^= a >> 17;
	a ^= a << 5;
	q->azar = a;
	return n ? a % n : 0u;
}

void guion_dudosa(ee_sk_guion *q, const char *que)
{
	if (!q->dudosas++ && !q->callado)
		fprintf(stderr, "guion: no se sabe mirar %s; se da por falso (se avisa una vez)\n", que);
}

void guion_suceso(ee_sk_guion *q, int que, uint32_t efecto, int entidad, float x, float y)
{
	ee_sg_suceso *s = &q->sucesos[q->n_sucesos++ % EE_SG_SUCESOS];

	s->que = que;
	s->efecto = efecto;
	s->entidad = entidad;
	s->x = x;
	s->y = y;
	s->mira = -1;
	s->mira_x = s->mira_y = -1.0f;
}

unsigned equipos_de(const ee_sk_guion *q, const ee_sk_match *m, uint32_t seleccion, int *todos)
{
	unsigned mundo = 1u << q->mundo, los_demas = ((1u << m->n_jugadores) - 1u) & ~(mundo | 1u);

	if (todos)
		*todos = seleccion == EE_GJ_TODOS_HUMANOS || seleccion == EE_GJ_TODAS_MAQUINAS;
	switch (seleccion) {
	case EE_GJ_MUNDO:
		return mundo;
	case EE_GJ_ALGUN_HUMANO: case EE_GJ_TODOS_HUMANOS:
		return 1u; /* en una campana solo juega uno */
	case EE_GJ_ALGUNA_MAQUINA: case EE_GJ_TODAS_MAQUINAS:
		return los_demas;
	case EE_GJ_CUALQUIERA:
		return los_demas | mundo | 1u;
	case EE_GJ_CUALQUIERA_SIN_MUNDO:
		return los_demas | 1u;
	default:
		seleccion -= EE_GJ_JUGADOR_1 - 1u;
		return seleccion <= EE_SCN_MAX_PLAYERS && q->equipo[seleccion] >= 0 ?
			1u << q->equipo[seleccion] : 0u;
	}
}

int ee_sk_mundo(const ee_sk_match *m)
{
	return m && m->guion ? m->guion->mundo : -1;
}

int ee_sk_es_marcador(uint32_t tipo)
{
	return tipo == EE_SG_BANDERA || tipo == EE_SG_BANDERA_2 || tipo == EE_SG_CAMARA_ID ||
		tipo == EE_SG_BENGALA_ID || tipo == EE_SG_BENGALA_2 || ee_sk_marcador_oculto(tipo);
}

int ee_sk_marcador_oculto(uint32_t tipo)
{
	return tipo == EE_SG_CAMARA_ID || tipo == EE_SG_INVISIBLE || tipo == EE_SK_INVISIBLE_ID ||
		tipo == EE_SK_INVISIBLE_AOC_ID;
}

/* ------------------------------------------------------------------ fichas */

int ficha_de(ee_sk_match *m, int entidad)
{
	ee_sk_guion *q = m->guion;
	ee_sk_entity *e = &m->entities[entidad];
	ee_sg_ficha *f;
	size_t i;

	if (e->ficha > 0 && (size_t)e->ficha <= q->n_fichas && q->fichas[e->ficha - 1].entidad == entidad)
		return e->ficha - 1;
	for (i = q->libre; i < q->n_fichas && q->fichas[i].usada; i++)
		;
	q->libre = i;
	if (i == q->n_fichas) {
		if (q->n_fichas >= EE_SG_FICHAS_MAX)
			return -1;
		if (q->n_fichas == q->caben_fichas) {
			q->caben_fichas = 2 * q->caben_fichas + 256;
			q->fichas = (ee_sg_ficha *)ee_realloc(q->fichas, q->caben_fichas * sizeof *q->fichas);
		}
		q->n_fichas++;
	}
	f = &q->fichas[i];
	memset(f, 0, sizeof *f);
	f->usada = 1;
	f->entidad = entidad;
	f->tipo = e->type_id;
	f->equipo = e->team;
	f->x = f->antes_x = e->x;
	f->y = f->antes_y = e->y;
	f->escala = 1.0f;
	f->comida = -1.0f;
	e->ficha = (int)i + 1;
	if (ee_sk_es_marcador(e->type_id))
		e->marcas |= EE_SK_MARCA_ADORNO;
	return (int)i;
}

static int compara_refs(const void *a, const void *b)
{
	uint32_t x = ((const uint32_t *)a)[0], y = ((const uint32_t *)b)[0];

	return x < y ? -1 : x > y;
}

/* Las parejas (cita, ficha) por orden de su cita. */
static void ordena_refs(ee_sk_guion *q)
{
	size_t i, n = 0;

	for (i = 0; i < q->n_fichas; i++)
		n += q->fichas[i].usada && q->fichas[i].ref;
	q->por_ref = (uint32_t *)ee_realloc(q->por_ref, (n + 1) * 2 * sizeof *q->por_ref);
	q->n_por_ref = n;
	for (i = 0, n = 0; i < q->n_fichas; i++)
		if (q->fichas[i].usada && q->fichas[i].ref) {
			q->por_ref[2 * n] = q->fichas[i].ref;
			q->por_ref[2 * n++ + 1] = (uint32_t)i;
		}
	if (n > 1)
		qsort(q->por_ref, n, 2 * sizeof *q->por_ref, compara_refs);
}

int ficha_de_ref(ee_sk_guion *q, uint32_t ref)
{
	const uint32_t *p;

	if (!q->por_ref)
		ordena_refs(q);
	p = q->n_por_ref ? (const uint32_t *)bsearch(&ref, q->por_ref, q->n_por_ref, 2 * sizeof ref,
		compara_refs) : NULL;
	return p ? (int)p[1] : -1;
}

int fuente_de_ref(const ee_sk_guion *q, uint32_t ref)
{
	const ee_sg_fuente *p;

	if (ref >> 24 || !q->n_fuentes)
		return -1;
	/* `serie` es lo primero de ee_sg_fuente */
	p = (const ee_sg_fuente *)bsearch(&ref, q->fuentes, q->n_fuentes, sizeof *p, compara_refs);
	return p ? p->fuente : -1;
}

void ee_sk_guion_cita(ee_sk_match *m, int entidad, uint32_t ref)
{
	int f;

	if (!m || !m->guion || entidad < 0 || (size_t)entidad >= m->n_entities)
		return;
	f = ficha_de(m, entidad);
	if (f < 0)
		return;
	m->guion->fichas[f].ref = ref;
	free(m->guion->por_ref);
	m->guion->por_ref = NULL;
}

void ee_sk_guion_cita_fuentes(ee_sk_match *m, const ee_sg_fuente *fuentes, size_t n)
{
	ee_sk_guion *q = m ? m->guion : NULL;

	if (!q)
		return;
	free(q->fuentes);
	q->fuentes = (ee_sg_fuente *)ee_malloc((n + 1) * sizeof *q->fuentes);
	if (n)
		memcpy(q->fuentes, fuentes, n * sizeof *fuentes);
	q->n_fuentes = n;
	if (n > 1)
		qsort(q->fuentes, n, sizeof *q->fuentes, compara_refs);
}

int sitio_de(const ee_sk_match *m, int32_t v, float *x, float *y)
{
	const ee_sk_guion *q = m->guion;
	const ee_sg_ficha *f;

	if (v < 0) {
		if ((size_t)~v >= m->n_sources || !(m->sources[~v].remaining > 0.0f))
			return 0;
		*x = m->sources[~v].x;
		*y = m->sources[~v].y;
		return 1;
	}
	f = &q->fichas[v];
	*x = f->x;
	*y = f->y;
	if (f->entidad < 0)
		return f->cadaver > 0.0f;
	*x = m->entities[f->entidad].x;
	*y = m->entities[f->entidad].y;
	return !(m->entities[f->entidad].marcas & EE_SK_MARCA_FUERA);
}

/* 1 si no esta ni fuera del mapa ni dentro de un transporte. */
static int esta_en_el_mapa(const ee_sk_match *m, int32_t v)
{
	const ee_sk_guion *q = m->guion;

	return v < 0 || q->fichas[v].entidad < 0 || !ee_sk_aboard(&m->entities[q->fichas[v].entidad]);
}

/* Lo que mide de ancho desde el centro, en celdas del juego. */
static float medio_de(const ee_sk_match *m, int32_t v)
{
	const ee_sk_guion *q = m->guion;
	int e = v < 0 ? -1 : q->fichas[v].entidad;

	return e >= 0 && m->entities[e].building ? 0.5f * (float)lado_huella(m, m->entities[e].type_id) :
		0.5f;
}

float distancia_celdas(const ee_sk_match *m, int32_t a, int32_t b)
{
	float ax, ay, bx, by, p, s, t, dx, dy, medios = medio_de(m, a) + medio_de(m, b);

	if (!sitio_de(m, a, &p, &s))
		return 1.0e9f;
	al_marco(m, p, s, &ax, &ay);
	if (!sitio_de(m, b, &p, &t))
		return 1.0e9f;
	al_marco(m, p, t, &bx, &by);
	dx = fmaxf(fabsf(ax - bx) - medios, 0.0f);
	dy = fmaxf(fabsf(ay - by) - medios, 0.0f);
	return largo_exacto(dx, dy);
}

float alcance_de(const ee_sk_match *m, int32_t v, int vista)
{
	const ee_sk_guion *q = m->guion;
	const ee_sk_entity *e;
	ee_sk_stats stats;
	ee_sk_heal cura;
	float area;

	if (v < 0 || q->fichas[v].entidad < 0)
		return 0.0f;
	e = &m->entities[q->fichas[v].entidad];
	if (vista)
		return ee_sk_sight_data(m, e->team, e->type_id, 0) / EE_SK_CELDA_JUEGO;
	ee_sk_stats_team(m, e->team, e->type_id, e->building, &stats);
	area = fmaxf(stats.alcance_juego, 0.0f);
	if (stats.attack > 0.0f || !e->building)
		return area;
	/* un edificio sin ataque, hasta donde llega su efecto */
	area = fmaxf(area, ee_sk_morale_radius(m, e->type_id) / EE_SK_CELDA_JUEGO);
	return ee_sk_heals(m, e->team, e->type_id, &cura) ? fmaxf(area, cura.radio) : area;
}

/* ------------------------------------------------------------------- zonas */

/* Marca las celdas del continente, o del oceano, en el que cae la zona. */
static unsigned char *llena_continente(const ee_sk_match *m, const ee_guion_zona *z)
{
	int lado = (int)(m->width + m->height) + 2, cx, cy, mar = 0, primera, k;
	size_t celdas = (size_t)lado * (size_t)lado, n = 0;
	unsigned char *es = (unsigned char *)ee_calloc(celdas, 1); /* 1 fuera, 2 mar, 4 suya */
	int *cola = (int *)ee_malloc(celdas * sizeof *cola);
	static const int pasos[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };

	for (cy = 0; cy < lado; cy++)
		for (cx = 0; cx < lado; cx++) {
			float x = ((float)cx + (float)cy - m->height) * 0.5f;
			float y = ((float)cy - (float)cx + m->height) * 0.5f;
			unsigned char *c = &es[(size_t)cy * (size_t)lado + (size_t)cx];

			if (x < 0.0f || y < 0.0f || x > m->width || y > m->height)
				*c = 1;
			else if (m->suelo && m->suelo(m->suelo_datos, x, y) != EE_SK_SUELO_TIERRA &&
				(!m->relieve || m->relieve(m->relieve_datos, x, y) < OCEANO))
				*c = 2;
		}
	cx = (int)floorf(z->x);
	cy = (int)floorf(z->y);
	if (cx >= 0 && cy >= 0 && cx < lado && cy < lado) {
		primera = cy * lado + cx;
		if (!(es[primera] & 1)) {
			mar = es[primera] & 2;
			es[primera] |= 4;
			cola[n++] = primera;
		}
	}
	while (n) {
		int c = cola[--n];

		for (k = 0; k < 4; k++) {
			int x = c % lado + pasos[k][0], y = c / lado + pasos[k][1], otra = y * lado + x;

			if (x < 0 || y < 0 || x >= lado || y >= lado || (es[otra] & 5) || (es[otra] & 2) != mar)
				continue;
			es[otra] |= 4;
			cola[n++] = otra;
		}
	}
	free(cola);
	return es;
}

static int en_el_continente(ee_sk_match *m, uint32_t zona, const ee_guion_zona *z, float a, float b)
{
	ee_sk_guion *q = m->guion;
	int lado = (int)(m->width + m->height) + 2, cx = (int)floorf(a), cy = (int)floorf(b);

	if (!q->continentes)
		q->continentes = (unsigned char **)ee_calloc(q->g->n_zonas, sizeof *q->continentes);
	if (!q->continentes[zona])
		q->continentes[zona] = llena_continente(m, z);
	return cx >= 0 && cy >= 0 && cx < lado && cy < lado &&
		(q->continentes[zona][(size_t)cy * (size_t)lado + (size_t)cx] & 4) != 0;
}

/* Una ciudad es lo que alcanza la moral de los centros que cubren su casilla (suposicion). */
static int en_la_ciudad(const ee_sk_match *m, const ee_guion_zona *z, float a, float b)
{
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		float radio, ex, ey;

		if (!e->alive || !e->building || e->under_construction || ee_sk_aboard(e))
			continue;
		radio = ee_sk_morale_radius(m, e->type_id) / EE_SK_CELDA_JUEGO;
		if (!(radio > 0.0f))
			continue;
		al_marco(m, e->x, e->y, &ex, &ey);
		if (largo_exacto(ex - z->x - 0.5f, ey - z->y - 0.5f) <= radio &&
			largo_exacto(ex - a, ey - b) <= radio)
			return 1;
	}
	return 0;
}

int en_la_zona(ee_sk_match *m, uint32_t zona, float x, float y)
{
	const ee_guion *g = m->guion->g;
	const ee_guion_zona *z;
	float a, b;

	if (zona < EE_GUION_ZONA || zona - EE_GUION_ZONA >= g->n_zonas)
		return 0;
	z = &g->zonas[zona - EE_GUION_ZONA];
	al_marco(m, x, y, &a, &b);
	switch (z->forma) {
	case EE_GZ_CONTINENTE:
		return en_el_continente(m, zona - EE_GUION_ZONA, z, a, b);
	case EE_GZ_CIUDAD:
		return en_la_ciudad(m, z, a, b);
	case EE_GZ_CASILLA:
		return floorf(a) == floorf(z->x) && floorf(b) == floorf(z->y);
	default:
		/* las dos esquinas son de dentro */
		return floorf(a) >= floorf(z->x0) && floorf(a) <= floorf(z->x1) &&
			floorf(b) >= floorf(z->y0) && floorf(b) <= floorf(z->y1);
	}
}

void zona_centro(const ee_sk_match *m, const ee_guion_zona *z, float *x, float *y)
{
	if (z->forma == EE_GZ_RECTANGULO)
		del_marco(m, 0.5f * (floorf(z->x0) + floorf(z->x1) + 1.0f),
			0.5f * (floorf(z->y0) + floorf(z->y1) + 1.0f), x, y);
	else
		del_marco(m, floorf(z->x) + 0.5f, floorf(z->y) + 0.5f, x, y);
}

/* ----------------------------------------------------------------- objetos */

/* Las familias del guion: hasta 14 o 15, una epoca; luego, las de dbfamily.dat y detras los
 * conjuntos de dbunitset.dat. Las cuentas salen de las 55 y 60 filas de cada juego. */
int es_de_familia(const ee_sk_match *m, uint32_t v, uint32_t tipo)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, tipo) : NULL;
	int expansion = m->guion->n_epocas > 14;
	uint32_t primera = expansion ? 16u : 15u, conjuntos = expansion ? 117u : 113u;

	if (!o || !v)
		return 0;
	if (v < primera) {
		const ee_tech_node *n = m->techtree ? ee_techtree_for_object(m->techtree, tipo) : NULL;

		return n && n->start_epoch + 1u == v;
	}
	if (v >= conjuntos)
		return ee_economy_in_set(m->economy, v - conjuntos, o);
	return o->family == v - primera;
}

static int cuantos_a_bordo(const ee_sk_match *m, int32_t transporte)
{
	size_t i;
	int n = 0;

	for (i = 0; i < m->n_entities; i++)
		n += m->entities[i].alive && m->entities[i].a_bordo == transporte + 1;
	return n;
}

/* Lo que vale ese atributo en un miembro. 0 si no se sabe. */
static int atributo_de(const ee_sk_match *m, int32_t v, uint32_t atributo, int porcentaje,
		float *vale)
{
	const ee_sk_guion *q = m->guion;
	const ee_sk_entity *e = v >= 0 && q->fichas[v].entidad >= 0 ? &m->entities[q->fichas[v].entidad] :
		NULL;
	const ee_economy_object *o;
	uint32_t tipo = v < 0 ? m->sources[~v].object_id : q->fichas[v].tipo;
	float base = 0.0f, x = 0.0f;
	ee_sk_stats stats;
	static const uint32_t recurso[5] = { EE_RESOURCE_STONE, EE_RESOURCE_GOLD, EE_RESOURCE_WOOD,
		EE_RESOURCE_FOOD, EE_RESOURCE_IRON };

	o = m->economy ? ee_economy_get(m->economy, tipo) : NULL;
	if (atributo >= EE_GU_ALGUN_RECURSO && atributo <= EE_GU_HIERRO) {
		uint32_t cual = atributo > EE_GU_ALGUN_RECURSO ? recurso[atributo - EE_GU_PIEDRA] : 0u;

		if (v < 0) {
			const ee_sk_source *s = &m->sources[~v];

			x = !cual || s->resource_type == cual ? s->remaining : 0.0f;
			base = s->initial;
		} else if (e) {
			x = !cual || e->carga_tipo == cual ? e->carga : 0.0f;
			base = o ? o->capacity : 0.0f;
		}
	} else if (atributo >= EE_GU_VARIABLE_1 && atributo <= EE_GU_VARIABLE_3) {
		x = v < 0 ? 0.0f : (float)q->fichas[v].variable[atributo - EE_GU_VARIABLE_1];
	} else if (!e) {
		/* un muerto sigue teniendo su tipo, y nada mas */
		if (atributo == EE_GU_TOTAL_ARMADURA + 18 && o) /* la velocidad de sus datos */
			x = 20.0f * o->velocity;
		else if (atributo != EE_GU_VIDA)
			return 0;
	} else {
		ee_sk_stats_team(m, e->team, e->type_id, e->building, &stats);
		switch (atributo) {
		case EE_GU_VIDA:
			x = e->hp;
			base = e->max_hp;
			break;
		case EE_GU_VUELO: /* el que ha gastado */
			x = stats.tiempo_vuelo - e->combustible;
			base = stats.tiempo_vuelo;
			break;
		case EE_GU_CARGA:
			/* unidades, no plazas: Combate y defensa pide cuatro armas de asedio, que ocupan ocho */
			x = (float)cuantos_a_bordo(m, v);
			base = (float)ee_sk_transport_slots(m, e);
			break;
		case EE_GU_GUARNICION:
			x = (float)(e->building ? e->dentro : 0);
			base = o ? (float)o->garrison_max : 0.0f;
			break;
		case EE_GU_ESCALA:
			x = q->fichas[v].escala;
			base = 1.0f;
			break;
		case EE_GU_PODER:
			x = e->poder;
			base = 100.0f;
			break;
		case EE_GU_CONSTRUIDO:
			x = e->under_construction ? 0.0f : 1.0f;
			base = 1.0f;
			break;
		case EE_GU_MAS_ATAQUE: case 49:
			x = stats.golpe;
			break;
		case EE_GU_MAS_ALCANCE: case 58:
			x = stats.alcance_juego;
			break;
		case EE_GU_MAS_VISTA: case 59:
			x = ee_sk_sight_data(m, e->team, e->type_id, 0) / EE_SK_CELDA_JUEGO;
			break;
		case EE_GU_MAS_VIDA: case 55:
			x = stats.hp;
			base = o ? o->hit_points : 0.0f;
			break;
		case EE_GU_MAS_VELOCIDAD: case 60:
			x = o ? 20.0f * o->velocity : 0.0f;
			break;
		case EE_GU_MAS_VUELO: case 51:
			x = stats.tiempo_vuelo;
			break;
		case 53: /* lo que cabe dentro */
			x = o ? (float)(o->garrison_max ? o->garrison_max : o->slots) : 0.0f;
			break;
		case 61:
			x = con_poder(m, e->type_id) ? 100.0f : 0.0f;
			break;
		case 66:
			x = (float)lado_huella(m, e->type_id);
			break;
		case 67:
			x = o ? o->altitude : 0.0f;
			break;
		default:
			if (o && atributo >= EE_GU_MAS_ARMADURA && atributo < EE_GU_MAS_ARMADURA + EE_ARMOURS)
				x = o->armour[atributo - EE_GU_MAS_ARMADURA];
			else if (o && atributo >= EE_GU_TOTAL_ARMADURA &&
				atributo < EE_GU_TOTAL_ARMADURA + EE_ARMOURS)
				x = o->armour[atributo - EE_GU_TOTAL_ARMADURA];
			else
				return 0;
		}
	}
	/* en Crecimiento, un granero "construido 1..1 %": en lo que es si o no el tanto no cuenta */
	*vale = porcentaje && atributo != EE_GU_CONSTRUIDO ? (base > 0.0f ? 100.0f * x / base : 0.0f) : x;
	return 1;
}

/* Lo que hace ahora, con los numeros que usa el guion. 1 si, 0 no y -1 si no se sabe. */
static int en_estado(const ee_sk_match *m, int32_t v, uint32_t estado)
{
	const ee_sk_guion *q = m->guion;
	const ee_sg_ficha *f = v < 0 ? NULL : &q->fichas[v];
	const ee_sk_entity *e = f && f->entidad >= 0 ? &m->entities[f->entidad] : NULL;

	if (estado == 6001 || estado == 6002) {
		if (!f || e || !(f->cadaver > 0.0f))
			return 0;
		return estado == 6002 || f->cadaver > EE_SG_CADAVER + f->dura_mas - MURIENDO;
	}
	if (estado != 5000 && estado != 4004 && estado != 4002 && estado != 2001 && estado != 2021 &&
		estado != 1002 && estado != 1008 && estado != 1012)
		return -1;
	if (!e || ee_sk_aboard(e))
		return 0;
	switch (estado) {
	case 5000:
		return e->state == EE_SK_IDLE && e->target < 0;
	case 4004:
		return e->state == EE_SK_GATHER;
	case 4002:
		return e->state == EE_SK_BUILD || e->state == EE_SK_REPAIR;
	case 2001: case 2021:
		return e->target >= 0 && !e->moving && (e->state == EE_SK_ATTACK || e->state == EE_SK_IDLE ||
			e->state == EE_SK_MOVE);
	case 1002: /* rueda por la pista */
		return e->aire == EE_AIR_PLANE && !(e->altura > 0.0f) && e->moving;
	case 1012:
		return e->aire == EE_AIR_PLANE && e->altura > 0.0f && e->state == EE_SK_LAND;
	default:
		return e->aire == EE_AIR_PLANE && e->altura > 0.0f && e->state == EE_SK_IDLE;
	}
}

static int elegida(const ee_sk_match *m, int32_t v)
{
	const ee_sk_guion *q = m->guion;
	size_t i;

	if (v < 0 || q->fichas[v].entidad < 0)
		return 0;
	for (i = 0; i < q->n_elegidas; i++)
		if (q->elegidas[i] == q->fichas[v].entidad)
			return 1;
	return 0;
}

static int cerca_de_alguno(const ee_sk_match *m, int32_t v, const ee_sg_lista *otros,
		uint32_t cercania)
{
	size_t i;

	if (!esta_en_el_mapa(m, v))
		return 0;
	for (i = 0; i < otros->n; i++) {
		float d, hasta = AL_LADO;

		if (otros->v[i] == v || !esta_en_el_mapa(m, otros->v[i]))
			continue;
		d = distancia_celdas(m, v, otros->v[i]);
		/* la vista y el alcance son los del otro: los guiones suben los de los muelles y huracanes a
		 * los que hay que acercarse, y bajan la vista de las patrullas que buscan a alguien */
		if (cercania < 2)
			hasta = alcance_de(m, otros->v[i], cercania == 0);
		if (d <= hasta)
			return 1;
	}
	return 0;
}

/* 1 si pasa lo que se le pide. `pedido` es EE_G3_*. */
static int pasa(uint32_t pedido, int cumple)
{
	return pedido == EE_G3_IGUAL || (pedido == EE_G3_SI) == (cumple != 0);
}

static int cumple_lo_suyo(ee_sk_match *m, const ee_guion_objeto *ob, const ee_sg_lista *otros,
		int32_t v)
{
	ee_sk_guion *q = m->guion;
	float x = 0.0f, y = 0.0f, vale;

	if (ob->en_zona) {
		/* quien va en un transporte esta fuera del mapa: «P1 half loaded in boats» de Agincourt */
		int en = sitio_de(m, v, &x, &y) && esta_en_el_mapa(m, v);

		if (!pasa(ob->en_zona, ob->zona == EE_GUION_FUERA ? !en : en && en_la_zona(m, ob->zona, x, y)))
			return 0;
	}
	if (ob->con_atributo) {
		if (!atributo_de(m, v, ob->atributo, ob->porcentaje, &vale)) {
			if (v >= 0 && q->fichas[v].entidad >= 0)
				guion_dudosa(q, ee_guion_nombre_atributo_unidad(ob->atributo));
			return 0;
		}
		/* los de verdad, con lo que se ve en pantalla: enteros */
		if (ob->atributo != EE_GU_ESCALA)
			vale = ob->atributo == EE_GU_VIDA && vale > 0.0f && vale < 1.0f ? 1.0f : floorf(vale + 0.001f);
		if (!pasa(ob->con_atributo, vale >= (float)(int32_t)ob->atributo_min &&
			vale <= (float)(int32_t)ob->atributo_max))
			return 0;
	}
	if (ob->con_estado) {
		int en = en_estado(m, v, ob->estado);

		if (en < 0) {
			guion_dudosa(q, "ese estado de una unidad");
			return 0;
		}
		if (!pasa(ob->con_estado, en))
			return 0;
	}
	if (ob->elegido && !pasa(ob->elegido, (equipos_de(q, m, ob->elegido_por, NULL) & 1u) &&
		elegida(m, v)))
		return 0;
	if (ob->visible) {
		unsigned quienes = equipos_de(q, m, ob->visible_por, NULL);
		int k, ve = 0, en = sitio_de(m, v, &x, &y) && esta_en_el_mapa(m, v);

		for (k = 0; k < m->n_jugadores && en && !ve; k++)
			if (quienes & (1u << k))
				ve = v < 0 ? punto_a_la_vista(m, k, x, y) :
					q->fichas[v].entidad >= 0 && ee_sk_can_see(m, k, &m->entities[q->fichas[v].entidad]);
		if (!pasa(ob->visible, ve))
			return 0;
	}
	return pasa(ob->cerca_de, ob->cerca_de && cerca_de_alguno(m, v, otros, ob->cercania));
}

static int quiere_muertos(const ee_guion_objeto *ob)
{
	return ob->con_estado == EE_G3_SI && (ob->estado == 6001 || ob->estado == 6002);
}

/* 1 si aun hay algo: vivo o, si se piden, su cadaver. */
static int queda(const ee_sk_match *m, int32_t v, int muertos)
{
	const ee_sk_guion *q = m->guion;

	if (v < 0)
		return (size_t)~v < m->n_sources && m->sources[~v].remaining > 0.0f;
	return q->fichas[v].usada && (q->fichas[v].entidad >= 0 ? !muertos :
		muertos && q->fichas[v].cadaver > 0.0f);
}

void fija_objeto(ee_sk_guion *q, uint32_t objeto, const ee_sg_lista *l)
{
	size_t i, n = 0;

	for (i = 0; i < q->n_fijas; i++)
		if (q->fijas[i].objeto != objeto)
			q->fijas[n++] = q->fijas[i];
	q->n_fijas = n;
	for (i = 0; i < l->n; i++) {
		if (q->n_fijas == q->caben_fijas) {
			q->caben_fijas = 2 * q->caben_fijas + 64;
			q->fijas = (ee_sg_fija *)ee_realloc(q->fijas, q->caben_fijas * sizeof *q->fijas);
		}
		q->fijas[q->n_fijas].objeto = objeto;
		q->fijas[q->n_fijas++].miembro = l->v[i];
	}
}

/* 1 si ya estaba elegido; en `l`, los que quedan. */
static int ya_fijado(const ee_sk_match *m, uint32_t objeto, int muertos, ee_sg_lista *l)
{
	const ee_sk_guion *q = m->guion;
	size_t i;
	int hay = 0;

	for (i = 0; i < q->n_fijas; i++)
		if (q->fijas[i].objeto == objeto) {
			hay = 1;
			if (queda(m, q->fijas[i].miembro, muertos))
				lista_pon(l, q->fijas[i].miembro);
		}
	return hay;
}

/* `solo_que` dice que solo cuenta que objetos son, no lo que se les pide: asi se mira el que va
 * dentro de otro cuando son unidades elegidas en el mapa. */
static int busca(ee_sk_match *m, uint32_t objeto, ee_sg_lista *l, int solo_que, int hondo)
{
	ee_sk_guion *q = m->guion;
	const ee_guion_objeto *ob;
	ee_sg_lista posibles = { 0 }, otros = { 0 };
	unsigned duenos;
	int muertos;
	size_t i, desde = l->n, maximo;

	if (!objeto || objeto > q->g->n_objetos || hondo > 16)
		return 0;
	ob = &q->g->objetos[objeto - 1];
	muertos = quiere_muertos(ob);
	/* los elegidos en el mapa traen de 1 a 1 si no se toca, tambien los grupos de sesenta y las
	 * series de marcadores que la camara recorre enteras: son todos. Y el que va dentro de otro da
	 * todos los que valgan, que el otro elegira: con el tope, "uno cualquiera en el continente" y
	 * luego "en la playa" solo miraria en la playa al primero */
	maximo = solo_que || hondo || !ob->maximo || (ob->maximo == 1u && ob->n_refs > 1u) ? (size_t)-1 : ob->maximo;
	if (!ob->dinamico && ya_fijado(m, objeto, muertos, l))
		return l->n - desde >= (ob->minimo ? ob->minimo : 1u);
	if (ob->en_mapa || ob->n_refs) {
		for (i = 0; i < ob->n_refs; i++) {
			int f = ficha_de_ref(q, ob->refs[i]), s = f < 0 ? fuente_de_ref(q, ob->refs[i]) : -1;

			if (f >= 0 || s >= 0)
				lista_pon(&posibles, f >= 0 ? f : ~s);
		}
	} else {
		/* la clase manda si la familia no la contiene: es lo que querian los autores */
		int familia = ob->familia && (!ob->clase || es_de_familia(m, ob->familia, ob->clase));

		duenos = equipos_de(q, m, ob->dueno, NULL);
		if (!ob->familia && !ob->clase && ob->usa_objeto) {
			const ee_guion_objeto *de = &q->g->objetos[ob->usa_objeto - 1];

			(void)busca(m, ob->usa_objeto, &posibles, de->en_mapa || de->n_refs, hondo + 1);
			for (i = 0, desde = 0; i < posibles.n; i++) {
				int32_t v = posibles.v[i];

				if (duenos & (1u << (v < 0 ? q->mundo : q->fichas[v].equipo)))
					posibles.v[desde++] = v;
			}
			posibles.n = desde;
			desde = l->n;
		} else {
			uint32_t ultimo = 0;
			int era = 0;

			for (i = 0; i < q->n_fichas; i++) {
				const ee_sg_ficha *f = &q->fichas[i];

				if (!f->usada || !(duenos & (1u << f->equipo)) || !queda(m, (int32_t)i, muertos))
					continue;
				if (f->tipo != ultimo) {
					ultimo = f->tipo;
					era = familia ? es_de_familia(m, ob->familia, ultimo) : !ob->clase || ob->clase == ultimo;
				}
				/* sin decir que, cualquier cosa del mundo es un animal, no un arbol */
				if (era)
					lista_pon(&posibles, (int32_t)i);
			}
			for (i = 0; (duenos & (1u << q->mundo)) && (ob->clase || ob->familia) && !muertos &&
				i < m->n_sources; i++)
				if (m->sources[i].dueno < 0 && m->sources[i].remaining > 0.0f && (familia ?
					es_de_familia(m, ob->familia, m->sources[i].object_id) :
					m->sources[i].object_id == ob->clase))
					lista_pon(&posibles, ~(int32_t)i);
		}
	}
	if (ob->cerca_de && !solo_que && posibles.n)
		(void)busca(m, ob->objeto_cercano, &otros, 0, hondo + 1);
	for (i = 0; i < posibles.n && l->n - desde < maximo; i++)
		if (queda(m, posibles.v[i], muertos) &&
			(solo_que || cumple_lo_suyo(m, ob, &otros, posibles.v[i])))
			lista_pon(l, posibles.v[i]);
	free(posibles.v);
	free(otros.v);
	if (solo_que)
		return 1;
	if (l->n - desde < ob->minimo)
		return 0;
	/* dentro de otro se mira como si fuera dinamico: lo dice el manual */
	if (!ob->dinamico && !hondo && l->n > desde) {
		ee_sg_lista suyos;

		suyos.v = l->v + desde;
		suyos.n = suyos.caben = l->n - desde;
		fija_objeto(q, objeto, &suyos);
	}
	return l->n > desde || !ob->minimo;
}

int busca_objeto(ee_sk_match *m, uint32_t objeto, ee_sg_lista *l)
{
	return busca(m, objeto, l, 0, 0);
}

size_t ee_sk_guion_busca(ee_sk_match *m, uint32_t objeto, int *entidades, size_t max)
{
	ee_sg_lista l = { 0 };
	size_t i, n;

	if (!m || !m->guion)
		return 0;
	(void)busca_objeto(m, objeto, &l);
	n = l.n;
	for (i = 0; i < l.n && i < max; i++)
		entidades[i] = l.v[i] < 0 ? -1 : m->guion->fichas[l.v[i]].entidad;
	free(l.v);
	return n;
}

/* ------------------------------------------------------------- condiciones */

static int compara(double a, uint32_t como, double b)
{
	switch (como) {
	case EE_G_MENOR: return a < b;
	case EE_G_MENOR_IGUAL: return a <= b;
	case EE_G_IGUAL: return a == b;
	case EE_G_MAYOR_IGUAL: return a >= b;
	case EE_G_MAYOR: return a > b;
	default: return 0;
	}
}

static const uint32_t recursos_guion[5] = { EE_RESOURCE_STONE, EE_RESOURCE_GOLD, EE_RESOURCE_WOOD,
	EE_RESOURCE_FOOD, EE_RESOURCE_IRON };

/* Cuenta las unidades de un equipo que valen para ese atributo. */
static int cuenta_unidades(const ee_sk_match *m, int team, uint32_t atributo)
{
	size_t i;
	int n = 0;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		const ee_sk_rule *r;

		if (!e->alive || e->team != team || (e->marcas & EE_SK_MARCA_ADORNO))
			continue;
		r = ee_sk_rule_of(m, e->type_id);
		if (atributo == EE_GA_CIUDADANOS)
			n += !e->building && ee_sk_is_builder(m, e);
		else if (atributo == EE_GA_EJERCITO) {
			ee_sk_stats stats;

			if (e->building || ee_sk_is_builder(m, e))
				continue;
			ee_sk_stats_team(m, team, e->type_id, 0, &stats);
			n += stats.golpe > 0.0f;
		} else if (atributo == EE_GA_HEROES)
			n += r && r->heroe;
		else if (atributo == EE_GA_MARAVILLAS)
			n += r && r->maravilla && !e->under_construction;
		else
			n += !e->building;
	}
	return n;
}

/* Un atributo de jugador que es un solo numero. 0 si no se sabe. */
static int numero_de(const ee_sk_match *m, int team, uint32_t atributo, double *v)
{
	const ee_sk_guion *q = m->guion;
	int k;
	/* en el orden de las cadenas del juego: comida, madera, piedra, oro y hierro */
	static const uint32_t tributo[5] = { EE_RESOURCE_FOOD, EE_RESOURCE_WOOD, EE_RESOURCE_STONE,
		EE_RESOURCE_GOLD, EE_RESOURCE_IRON };
	static const uint32_t recoge[5] = { EE_RESOURCE_FOOD, EE_RESOURCE_WOOD, EE_RESOURCE_GOLD,
		EE_RESOURCE_STONE, EE_RESOURCE_IRON };

	*v = 0.0;
	if (atributo >= EE_GA_PIEDRA && atributo <= EE_GA_HIERRO) {
		*v = floor((double)m->stock[team][recursos_guion[atributo - EE_GA_PIEDRA]] + 0.001);
	} else if (atributo >= EE_GA_VARIABLE_0 && atributo <= EE_GA_VARIABLE_9) {
		*v = q->variable[team][atributo - EE_GA_VARIABLE_0];
	} else if (atributo >= EE_GA_TRIBUTO_POR_RECURSO && atributo < EE_GA_EDIFICIOS_PERDIDOS) {
		k = (int)(atributo - EE_GA_TRIBUTO_POR_RECURSO);
		*v = floor((double)(k % 2 ? q->recibido : q->enviado)[team][tributo[k / 2]] + 0.001);
	} else if (atributo >= EE_GA_COMIDA_RECOGIDA && atributo <= EE_GA_HIERRO_RECOGIDO) {
		*v = floor((double)q->recogido[team][recoge[atributo - EE_GA_COMIDA_RECOGIDA]] + 0.001);
	} else {
		switch (atributo) {
		case EE_GA_POBLACION:
			*v = ee_sk_population(m, team);
			break;
		case EE_GA_TOPE_POBLACION:
			*v = ee_sk_pop_cap(m, team);
			break;
		case EE_GA_UNIDADES: case EE_GA_CIUDADANOS: case EE_GA_EJERCITO: case EE_GA_HEROES:
		case EE_GA_MARAVILLAS:
			*v = cuenta_unidades(m, team, atributo);
			break;
		case EE_GA_DIFICULTAD:
			*v = q->dificultad;
			break;
		case EE_GA_EDIFICIOS_PERDIDOS:
			*v = m->derribados[team];
			break;
		case EE_GA_UNIDADES_PERDIDAS:
			*v = m->perdidas[team];
			break;
		case EE_GA_EPOCA:
			*v = m->epoch[team] + 1;
			break;
		case EE_GA_INVESTIGACIONES:
			*v = m->investigadas[team];
			break;
		case EE_GA_TRIBUTO_ENVIADO: case EE_GA_TRIBUTO_RECIBIDO:
			for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++)
				*v += (double)(atributo == EE_GA_TRIBUTO_RECIBIDO ? q->recibido : q->enviado)[team][k];
			*v = floor(*v + 0.001);
			break;
		default:
			return 0;
		}
	}
	return 1;
}

static int jugador_cumple(ee_sk_match *m, const ee_guion_condicion *c, int team, double con)
{
	double v;
	uint32_t k;
	int todos = c->atributo == EE_GA_TODOS_RECURSOS;

	if (c->atributo <= EE_GA_TODOS_RECURSOS) {
		for (k = 0; k < 5; k++) {
			(void)numero_de(m, team, EE_GA_PIEDRA + k, &v);
			if (compara(v, c->comparacion, con) != todos)
				return !todos;
		}
		return todos;
	}
	if (!numero_de(m, team, c->atributo, &v)) {
		guion_dudosa(m->guion, ee_guion_nombre_atributo_jugador(c->atributo));
		return 0;
	}
	return compara(v, c->comparacion, con);
}

/* 1 si el jugador ha llegado a esa epoca, ha investigado la tecnologia o puede hacer la unidad. */
static int tiene_tecnologia(const ee_sk_match *m, int team, uint32_t tech)
{
	const ee_tech_node *n = m->techtree ? ee_techtree_get(m->techtree, tech) : NULL;

	if (tech <= 15u)
		return m->epoch[team] >= tech;
	if (!n)
		return 0;
	return ee_tech_type_is_research(n->tech_type) ? ee_sk_research_done(m, team, tech) :
		ee_sk_available(m, team, n->object_id);
}

static int contiene(const char *en, const char *busca_esto)
{
	size_t i, k;

	if (!en || !busca_esto || !*busca_esto)
		return 0;
	for (i = 0; en[i]; i++) {
		for (k = 0; busca_esto[k] && tolower((unsigned char)en[i + k]) ==
			tolower((unsigned char)busca_esto[k]); k++)
			;
		if (!busca_esto[k])
			return 1;
	}
	return 0;
}

int guion_cumple(ee_sk_match *m, const ee_guion_condicion *c)
{
	ee_sk_guion *q = m->guion;
	ee_sg_lista l = { 0 };
	const ee_sg_disparador *d;
	unsigned quienes, otros;
	int todos = 0, todos2 = 0, a, b, hay, segundos;

	switch (c->tipo) {
	case EE_GC_SIEMPRE:
		return 1;
	case EE_GC_OBJETO:
		hay = busca_objeto(m, c->objeto, &l);
		free(l.v);
		return hay;
	case EE_GC_JUGADOR: case EE_GC_TECNOLOGIA:
		quienes = equipos_de(q, m, c->jugador, &todos);
		otros = c->tipo == EE_GC_JUGADOR && c->con_jugador2 ? equipos_de(q, m, c->jugador2, &todos2) : 0u;
		if (!quienes)
			return 0;
		for (a = 0; a < m->n_jugadores; a++) {
			if (!(quienes & (1u << a)))
				continue;
			if (c->tipo == EE_GC_TECNOLOGIA) {
				hay = tiene_tecnologia(m, a, c->tecnologia);
			} else if (!c->con_jugador2) {
				hay = jugador_cumple(m, c, a, (double)(int32_t)c->cantidad);
			} else {
				hay = todos2 && otros;
				for (b = 0; b < m->n_jugadores; b++) {
					double con;

					if (!(otros & (1u << b)))
						continue;
					if (!numero_de(m, b, c->atributo2, &con)) {
						guion_dudosa(q, ee_guion_nombre_atributo_jugador(c->atributo2));
						return 0;
					}
					if (jugador_cumple(m, c, a, con) != todos2) {
						hay = !todos2;
						break;
					}
				}
			}
			if (hay != todos)
				return hay;
		}
		return todos;
	case EE_GC_DISPARADOR:
		if (c->disparador >= q->g->n_disparadores)
			return 0;
		d = &q->disparadores[c->disparador];
		return c->encendido ? d->encendido && !d->disparado : d->disparado;
	case EE_GC_DIPLOMACIA:
		quienes = equipos_de(q, m, c->jugador, &todos);
		otros = equipos_de(q, m, c->jugador2, &todos2);
		hay = 0;
		for (a = 0; a < m->n_jugadores; a++)
			for (b = 0; b < m->n_jugadores; b++) {
				int si;

				if (a == b || !(quienes & (1u << a)) || !(otros & (1u << b)))
					continue;
				hay = 1;
				si = c->diplomacia ? ee_sk_enemigos(m, a, b) : ee_sk_aliados(m, a, b);
				if (si != (todos || todos2))
					return si;
			}
		return hay && (todos || todos2);
	case EE_GC_PARTIDA:
		segundos = (int)m->time;
		if (c->es_tiempo)
			return segundos >= (int)c->tiempo_min && (!c->tiempo_max || segundos <= (int)c->tiempo_max);
		if (c->es_hora)
			return q->hora >= (float)c->hora;
		return q->dificultad == c->dificultad;
	case EE_GC_CHARLA:
		return contiene(q->escrito, c->charla);
	default:
		return 0;
	}
}

int ee_sk_guion_cumple(ee_sk_match *m, uint32_t condicion)
{
	return m && m->guion && condicion && condicion <= m->guion->g->n_condiciones ?
		guion_cumple(m, &m->guion->g->condiciones[condicion - 1]) : 0;
}

/* Las condiciones, con sus Y, que atan mas, y sus O. */
static int cumple_todo(ee_sk_match *m, const ee_guion_disparador *t)
{
	const ee_guion *g = m->guion->g;
	uint32_t k;
	int bien = 1;

	for (k = 0; k < t->n_condiciones; k++) {
		const ee_guion_enlace_c *e = &t->condiciones[k];

		if (bien) {
			int si = !e->condicion || guion_cumple(m, &g->condiciones[e->condicion - 1]);

			bien = si != (e->negada != 0);
		}
		if (e->union_ == EE_GUION_O || k + 1 == t->n_condiciones) {
			if (bien)
				return 1;
			bien = 1;
		}
	}
	return !t->n_condiciones;
}

/* -------------------------------------------------------------- disparadores */

static void espera(ee_sk_guion *q, uint32_t efecto, uint32_t retardo, uint32_t de_cine)
{
	ee_sg_espera *w;

	if (q->n_esperas == q->caben_esperas) {
		q->caben_esperas = 2 * q->caben_esperas + 32;
		q->esperas = (ee_sg_espera *)ee_realloc(q->esperas, q->caben_esperas * sizeof *q->esperas);
	}
	w = &q->esperas[q->n_esperas++];
	w->efecto = efecto;
	w->cuando = q->reloj + 1000u * retardo;
	w->numero = q->numeradas++;
	w->de_cine = de_cine;
}

/* 1 si el efecto `k` del disparador cae entre su Â«empieza la cinematicaÂ» y su Â«acabaÂ». */
static int dentro_de_su_cine(const ee_guion *g, const ee_guion_disparador *t, uint32_t k)
{
	uint32_t i, empieza = 0, acaba = 0;
	int hay_principio = 0, hay_final = 0;

	for (i = 0; i < t->n_efectos; i++) {
		const ee_guion_efecto *e = t->efectos[i].efecto ? &g->efectos[t->efectos[i].efecto - 1] : NULL;

		if (!e || e->clase != EE_GE_PARTIDA)
			continue;
		if (e->accion == EE_GT_EMPIEZA_CINEMATICA && !hay_principio) {
			hay_principio = 1;
			empieza = i;
		}
		if (e->accion == EE_GT_ACABA_CINEMATICA && !hay_final) {
			hay_final = 1;
			acaba = i;
		}
	}
	if (!hay_principio || k == empieza || (hay_final && k == acaba))
		return 0;
#define ANTES(a, b) (t->efectos[a].retardo < t->efectos[b].retardo || \
	(t->efectos[a].retardo == t->efectos[b].retardo && (a) < (b)))
	return ANTES(empieza, k) && (!hay_final || ANTES(k, acaba));
#undef ANTES
}

static int empieza_cine(const ee_guion *g, const ee_guion_disparador *t)
{
	uint32_t i;

	for (i = 0; i < t->n_efectos; i++) {
		const ee_guion_efecto *e = t->efectos[i].efecto ? &g->efectos[t->efectos[i].efecto - 1] : NULL;

		if (e && e->clase == EE_GE_PARTIDA && e->accion == EE_GT_EMPIEZA_CINEMATICA)
			return 1;
	}
	return 0;
}

static void dispara_disparador(ee_sk_match *m, uint32_t i)
{
	ee_sk_guion *q = m->guion;
	const ee_guion_disparador *t = &q->g->disparadores[i];
	ee_sg_disparador *d = &q->disparadores[i];
	uint32_t k, grupos = 1, grupo = 0, elegido = 0;
	uint32_t sigue = t->en_cinematica || empieza_cine(q->g, t) ? EE_SG_NO_PARA : 0u;

	d->disparado = 1;
	d->cierta = 0;
	if (!t->bucle)
		d->encendido = 0;
	q->disparos++;
	/* separados por O, se hace uno de los grupos, al azar */
	for (k = 0; k + 1 < t->n_efectos; k++)
		grupos += t->efectos[k].union_ == EE_GUION_O;
	if (grupos > 1)
		elegido = guion_azar(q, grupos);
	for (k = 0; k < t->n_efectos; k++) {
		if (grupo == elegido && t->efectos[k].efecto)
			espera(q, t->efectos[k].efecto, t->efectos[k].retardo,
				sigue | ((q->cine && sigue) || dentro_de_su_cine(q->g, t, k) ? EE_SG_SE_PIERDE : 0u));
		grupo += t->efectos[k].union_ == EE_GUION_O;
	}
}

/* Hace los efectos a los que ya les toca, por orden de hora y de llegada. */
static void hace_los_que_tocan(ee_sk_match *m)
{
	ee_sk_guion *q = m->guion;

	while (!m->result) {
		size_t i, cual = q->n_esperas;
		uint32_t efecto;

		for (i = 0; i < q->n_esperas; i++) {
			const ee_sg_espera *w = &q->esperas[i];

			if (q->cine && !(w->de_cine & EE_SG_NO_PARA))
				continue;
			if (w->cuando <= q->reloj && (cual == q->n_esperas || w->cuando < q->esperas[cual].cuando ||
				(w->cuando == q->esperas[cual].cuando && w->numero < q->esperas[cual].numero)))
				cual = i;
		}
		if (cual == q->n_esperas)
			return;
		efecto = q->esperas[cual].efecto;
		q->esperas[cual] = q->esperas[--q->n_esperas];
		guion_haz(m, efecto);
	}
}

void acaba_cine(ee_sk_match *m)
{
	ee_sk_guion *q = m->guion;
	size_t i, n = 0;

	if (!q->cine)
		return;
	q->cine = 0;
	q->cine_velocidad = 1.0f;
	/* lo que estaba por pasar en ella ya no pasa */
	for (i = 0; i < q->n_esperas; i++)
		if (!(q->esperas[i].de_cine & EE_SG_SE_PIERDE))
			q->esperas[n++] = q->esperas[i];
	q->n_esperas = n;
	guion_suceso(q, EE_SG_CINE_ACABA, 0, -1, -1.0f, -1.0f);
}

int ee_sk_guion_salta_cine(ee_sk_match *m)
{
	if (!m || !m->guion || !m->guion->cine)
		return 0;
	acaba_cine(m);
	return 1;
}

float ee_sk_guion_cine(const ee_sk_match *m)
{
	return m && m->guion && m->guion->cine ? m->guion->cine_velocidad : 0.0f;
}

/* Todos los de una pasada se miran como estaba al empezarla: dos con las mismas condiciones, la
 * cinematica y lo que cambia en la partida, disparan a la vez (el coche de «El Cocodrilo»). */
static void mira_disparadores(ee_sk_match *m)
{
	ee_sk_guion *q = m->guion;
	const int cine = q->cine;
	uint32_t i;

	for (i = 0; i < q->g->n_disparadores && !m->result; i++) {
		const ee_guion_disparador *t = &q->g->disparadores[i];
		ee_sg_disparador *d = &q->disparadores[i];

		if (!d->encendido || (cine && !t->en_cinematica))
			continue;
		if (!cumple_todo(m, t)) {
			d->cierta = 0;
			continue;
		}
		if (d->cierta++ < t->segundos_cierta)
			continue;
		dispara_disparador(m, i);
		hace_los_que_tocan(m);
	}
	free(q->escrito);
	q->escrito = NULL;
}

/* -------------------------------------------------------------------- paso */

/* Un animal muerto deja su comida, y los ciudadanos que lo cazaban se ponen a cogerla. */
static void deja_comida(ee_sk_match *m, ee_sg_ficha *f)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, f->tipo) : NULL;
	float comida = f->comida;
	int fuente;
	size_t i;

	if (!o || o->family != EE_SG_FAMILIA_ANIMAL || f->equipo != m->guion->mundo)
		return;
	if (comida < 0.0f)
		comida = o->resource_type == EE_RESOURCE_FOOD ? o->resource_amount : 0.0f;
	if (!(comida > 0.0f))
		return;
	fuente = ee_sk_add_source(m, f->tipo, EE_RESOURCE_FOOD, f->x, f->y, comida);
	if (fuente < 0)
		return;
	f->dura_mas = 0.0f;
	f->cadaver = 0.0f; /* lo que se ve es la fuente */
	guion_suceso(m->guion, EE_SG_FUENTE, 0, fuente, f->x, f->y);
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		int quien = (int)i;
		float dx = e->x - f->x, dy = e->y - f->y;

		if (!e->alive || !ee_sk_is_builder(m, e) || (e->state != EE_SK_IDLE && (e->state != EE_SK_ATTACK ||
			(e->target >= 0 && (size_t)e->target < m->n_entities && m->entities[e->target].alive))) ||
			dx * dx + dy * dy > CAZA_CERCA * CAZA_CERCA)
			continue;
		ee_sk_order_gather(m, e->team, &quien, 1, fuente);
	}
}

/* Pone al dia lo que se recuerda de cada unidad: donde esta y si acaba de morir. */
static void repasa_fichas(ee_sk_match *m, float dt)
{
	ee_sk_guion *q = m->guion;
	size_t i, n;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && !m->entities[i].ficha)
			(void)ficha_de(m, (int)i);
	for (i = 0, n = q->n_fichas; i < n; i++) {
		ee_sg_ficha *f = &q->fichas[i];

		if (!f->usada)
			continue;
		if (f->entidad >= 0) {
			ee_sk_entity *e = &m->entities[f->entidad];

			if (e->alive && e->ficha == (int)i + 1) {
				f->tipo = e->type_id;
				f->equipo = e->team;
				if (!(e->marcas & EE_SK_MARCA_FUERA)) {
					f->x = e->x;
					f->y = e->y;
				}
				continue;
			}
			f->entidad = -1;
			f->cadaver = EE_SG_CADAVER + f->dura_mas;
			deja_comida(m, f);
			f = &q->fichas[i];
		} else {
			f->cadaver -= dt;
		}
		if (f->cadaver <= 0.0f) {
			f->cadaver = 0.0f;
			if (!f->ref) { /* nadie puede volver a preguntar por ella */
				size_t k, van = 0;

				for (k = 0; k < q->n_fijas; k++)
					van += q->fijas[k].miembro == (int32_t)i;
				if (!van) {
					f->usada = 0;
					if (i < q->libre)
						q->libre = i;
				}
			}
		}
	}
}

void guion_paso(ee_sk_match *m, float dt)
{
	ee_sk_guion *q = m->guion;
	uint32_t pasa_ms;
	size_t i;

	repasa_fichas(m, dt);
	if (q->ciclo > 0.0f) {
		q->hora += 24.0f * dt / q->ciclo;
		if (q->hora >= 24.0f)
			q->hora -= 24.0f;
	}
	if (m->result)
		return;
	/* el primer paso es el segundo 0: se mira antes de que pase el tiempo */
	hace_los_que_tocan(m);
	while (!m->result && q->segundo <= q->reloj / 1000u) {
		mira_disparadores(m);
		q->segundo++;
	}
	q->resto += 1000.0f * dt / (q->cine && q->cine_velocidad > 0.0f ? q->cine_velocidad : 1.0f);
	pasa_ms = (uint32_t)q->resto;
	q->resto -= (float)pasa_ms;
	for (i = 0; q->cine && i < q->n_esperas; i++)
		if (!(q->esperas[i].de_cine & EE_SG_NO_PARA))
			q->esperas[i].cuando += pasa_ms;
	q->reloj += pasa_ms;
}

int guion_ocupa(ee_sk_match *m, ee_sk_entity *e)
{
	(void)m;
	if (!(e->marcas & (EE_SK_MARCA_CONGELADA | EE_SK_MARCA_ADORNO)))
		return 0;
	e->moving = 0;
	if (e->a_bordo > 0)
		lleva_a_bordo(m, e);
	return 1;
}

int obedece(const ee_sk_match *m, const ee_sk_entity *e)
{
	return !m->guion || !(e->marcas & (EE_SK_MARCA_CONGELADA | EE_SK_MARCA_ADORNO |
		(m->guion->piensa ? EE_SK_MARCA_DEL_GUION : 0)));
}

void guion_recoge(ee_sk_match *m, int team, uint32_t recurso, float cuanto)
{
	if (m->guion && recurso < EE_SG_RECURSOS)
		m->guion->recogido[team][recurso] += cuanto;
}

void guion_envia(ee_sk_match *m, int de, int para, int recurso, float cuanto)
{
	if (!m->guion || recurso < 0 || recurso >= EE_SG_RECURSOS)
		return;
	m->guion->enviado[de][recurso] += cuanto;
	m->guion->recibido[para][recurso] += cuanto;
}

unsigned guion_tecnologia(const ee_sk_match *m, int team, uint32_t tech)
{
	const ee_sk_guion *q = m ? m->guion : NULL;

	return q && team >= 0 && team < EE_SK_TEAMS && tech < q->n_tecnologias ?
		q->tecnologias[(size_t)team * q->n_tecnologias + tech] : 0u;
}

int ee_sk_guion_ve_todo(const ee_sk_match *m, int team)
{
	return m && m->guion && team >= 0 && ((m->guion->ve_todo >> team) & 1u);
}

/* ----------------------------------------------------------- poner y quitar */

int ee_sk_guion_pon(ee_sk_match *m, const ee_guion *g, const int equipo[EE_SCN_MAX_PLAYERS + 1],
		uint32_t n_epocas, uint32_t semilla)
{
	ee_sk_guion *q;
	uint32_t i;
	int k;

	if (!m || !g || equipo[0] < 1 || equipo[0] >= m->n_jugadores)
		return -1;
	guion_libera(m);
	q = (ee_sk_guion *)ee_calloc(1, sizeof *q);
	m->guion = q;
	q->g = g;
	q->n_epocas = n_epocas;
	for (k = 0; k <= EE_SCN_MAX_PLAYERS; k++)
		q->equipo[k] = equipo[k] < m->n_jugadores ? equipo[k] : -1;
	q->mundo = equipo[0];
	q->azar = semilla ? semilla : 1u;
	q->cine_velocidad = 1.0f;
	q->hora = 12.0f;
	q->dificultad = 1;
	q->disparadores = (ee_sg_disparador *)ee_calloc(g->n_disparadores, sizeof *q->disparadores);
	for (i = 0; i < g->n_disparadores; i++) {
		q->disparadores[i].encendido = g->disparadores[i].encendido != 0;
		q->disparadores[i].disparado = g->disparadores[i].disparado != 0;
	}
	q->n_tecnologias = m->techtree ? (size_t)ee_techtree_max_id(m->techtree) + 1u : 0u;
	q->tecnologias = (unsigned char *)ee_calloc(q->n_tecnologias * EE_SK_TEAMS, 1);
	for (k = 0; k < EE_SK_TEAMS; k++) {
		q->tope[k] = m->unit_limit / m->n_jugadores;
		q->epoca_final[k] = EE_ECONOMY_EPOCHS;
	}
	q->avisado = (unsigned char *)ee_calloc(g->n_efectos, 1);
	if (m->niebla)
		comparte_vista(m, &m->niebla->vision);
	/* lo que ya hay entra en la lista */
	repasa_fichas(m, 0.0f);
	return 0;
}

void guion_libera(ee_sk_match *m)
{
	ee_sk_guion *q = m->guion;
	uint32_t i;

	if (!q)
		return;
	for (i = 0; q->continentes && i < q->g->n_zonas; i++)
		free(q->continentes[i]);
	free(q->continentes);
	free(q->disparadores);
	free(q->esperas);
	free(q->fichas);
	free(q->fuentes);
	free(q->fijas);
	free(q->nombres);
	free(q->textos);
	free(q->tecnologias);
	free(q->quietos);
	free(q->elegidas);
	free(q->escrito);
	free(q->por_ref);
	free(q->avisado);
	free(q);
	m->guion = NULL;
}

void ee_sk_guion_elegidas(ee_sk_match *m, const int *entidades, size_t n)
{
	ee_sk_guion *q = m ? m->guion : NULL;

	if (!q)
		return;
	if (q->caben_elegidas < n) {
		q->caben_elegidas = n + 64;
		q->elegidas = (int *)ee_realloc(q->elegidas, q->caben_elegidas * sizeof *q->elegidas);
	}
	if (n)
		memcpy(q->elegidas, entidades, n * sizeof *entidades);
	q->n_elegidas = n;
}

void ee_sk_guion_escribe(ee_sk_match *m, const char *texto)
{
	size_t n = texto ? strlen(texto) : 0;

	if (!m || !m->guion)
		return;
	free(m->guion->escrito);
	m->guion->escrito = (char *)ee_malloc(n + 1);
	memcpy(m->guion->escrito, texto ? texto : "", n + 1);
}

const char *ee_sk_guion_nombre(const ee_sk_match *m, int team, uint32_t tipo)
{
	const ee_sk_guion *q = m ? m->guion : NULL;
	size_t i;

	for (i = q ? q->n_nombres : 0; i-- > 0;)
		if (q->nombres[i].equipo == team && q->nombres[i].tipo == tipo)
			return q->g->efectos[q->nombres[i].efecto - 1].clase_nombre;
	return NULL;
}

char *ee_sk_guion_texto(const ee_sk_match *m, int cual)
{
	const ee_sk_guion *q = m ? m->guion : NULL;
	/* en el efecto van en otro orden */
	static const int texto[3] = { EE_GX_PISTAS, EE_GX_INSTRUCCIONES, EE_GX_HISTORIA };
	const char *base = q && cual >= 0 && cual < EE_GX_TEXTOS && q->g->textos[cual] ?
		q->g->textos[cual] : "";
	size_t n = strlen(base), i;
	char *s = (char *)ee_malloc(n + 1);

	memcpy(s, base, n + 1);
	for (i = 0; q && i < q->n_textos; i++) {
		const ee_guion_efecto *e = &q->g->efectos[q->textos[i] - 1];
		size_t mas = strlen(e->texto);

		if (e->clase_texto >= 3 || texto[e->clase_texto] != cual)
			continue;
		if (!e->anadir) {
			n = 0;
			s[0] = '\0';
			continue;
		}
		s = (char *)ee_realloc(s, n + mas + 2);
		if (n)
			s[n++] = '\n';
		memcpy(s + n, e->texto, mas + 1);
		n += mas;
	}
	return s;
}

int ee_sk_guion_zona(const ee_sk_match *m, uint32_t zona, float *x, float *y)
{
	if (!m->guion || !zona || zona > m->guion->g->n_zonas)
		return -1;
	zona_centro(m, &m->guion->g->zonas[zona - 1], x, y);
	return 0;
}
