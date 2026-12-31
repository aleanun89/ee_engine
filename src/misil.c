/* SPDX-License-Identifier: GPL-3.0-only */
/* Misil de los submarinos nucleares. */
#include "ee/misil.h"

#include "ee/ee.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

int ee_misil_tipo_de(const ee_economy_db *economia, const ee_sigilo_db *sigilo, uint32_t objeto,
		float celda, float velocidad, ee_misil_tipo *t)
{
	const ee_economy_object *o = ee_economy_get(economia, objeto), *p;
	const ee_sigilo_objeto *s = ee_sigilo_de(sigilo, objeto);

	memset(t, 0, sizeof *t);
	if (!o || o->family != EE_FAMILIA_SUBMARINO || !s->ataca_suelo || !(o->attack > 0.0f))
		return -1;
	p = ee_economy_get(economia, o->projectile);
	if (!p || !(p->velocity > 0.0f))
		return -1;
	t->lanzador = objeto;
	t->proyectil = o->projectile;
	t->alcance_min = s->alcance_min * celda;
	t->alcance = o->attack_range * celda;
	t->radio = o->blast_radius * celda;
	t->recarga = o->attack_period;
	t->velocidad = p->velocity * velocidad;
	t->golpe = o->attack;
	return 0;
}

int ee_misil_puede(const ee_misil_tipo *t, const ee_vision *v, int jugador, float falta,
		float x0, float y0, float x1, float y1, int a_objetivo)
{
	float dx = x1 - x0, dy = y1 - y0, d = dx * dx + dy * dy;
	int estado;

	if (v && (!(x1 >= 0.0f) || !(y1 >= 0.0f) || !(x1 < v->ancho) || !(y1 < v->alto)))
		return EE_MISIL_FUERA;
	estado = ee_vision_estado(v, jugador, x1, y1);
	if (estado == EE_SIN_EXPLORAR)
		return EE_MISIL_SIN_EXPLORAR;
	if (a_objetivo && estado != EE_A_LA_VISTA)
		return EE_MISIL_NO_SE_VE;
	if (d > t->alcance * t->alcance)
		return EE_MISIL_LEJOS;
	if (d < t->alcance_min * t->alcance_min)
		return EE_MISIL_CERCA;
	return falta > 0.0f ? EE_MISIL_RECARGA : EE_MISIL_OK;
}

float ee_misil_dano(const ee_economy_db *economia, const ee_misil_tipo *t,
		const ee_economy_object *objetivo)
{
	const ee_economy_object *o = ee_economy_get(economia, t->lanzador);
	float dano;

	if (!o || !objetivo)
		return 0.0f;
	dano = t->golpe * ee_economy_multiplier(economia, o, objetivo);
	if (dano > 0.0f && o->damage_type < EE_ARMOURS)
		dano = dano > objetivo->armour[o->damage_type] + 1.0f ?
			dano - objetivo->armour[o->damage_type] : 1.0f;
	return dano;
}

int ee_misil_interceptable(const ee_economy_db *economia, const ee_economy_object *defensa,
		const ee_economy_object *proyectil)
{
	return defensa && proyectil && proyectil->family == EE_FAMILIA_ICBM &&
		economia->multipliers && defensa->attack > 0.0f &&
		defensa->attack_class < EE_FAMILY_CLASSES &&
		ee_economy_multiplier(economia, defensa, proyectil) > 0.0f;
}

float ee_misil_a_la_huella(float x, float y, float cx, float cy, float eje_x, float eje_y,
		float medio_a, float medio_b)
{
	float a = fabsf((x - cx) * eje_x + (y - cy) * eje_y) - medio_a;
	float b = fabsf((y - cy) * eje_x - (x - cx) * eje_y) - medio_b;

	if (a < 0.0f)
		a = 0.0f;
	if (b < 0.0f)
		b = 0.0f;
	return sqrtf(a * a + b * b);
}

void ee_misiles_libera(ee_misiles *m)
{
	free(m->lista);
	memset(m, 0, sizeof *m);
}

void ee_misiles_lanza(ee_misiles *m, const ee_misil_tipo *t, int lanzador, int jugador,
		float x0, float y0, float x1, float y1, ee_jugadores amenazados)
{
	float dx = x1 - x0, dy = y1 - y0;
	ee_misil *q;

	if (m->n == m->caben) {
		m->caben = m->caben ? m->caben * 2 : 16;
		m->lista = (ee_misil *)ee_realloc(m->lista, m->caben * sizeof *m->lista);
	}
	q = &m->lista[m->n++];
	q->tipo = *t;
	q->lanzador = lanzador;
	q->jugador = jugador;
	q->x0 = x0;
	q->y0 = y0;
	q->x1 = x1;
	q->y1 = y1;
	q->total = (sqrtf(dx * dx + dy * dy) + 2.0f * EE_MISIL_ALTURA) / t->velocidad;
	q->queda = q->total;
	q->avisados = amenazados;
}

void ee_misiles_paso(ee_misiles *m, float dt, void (*estalla)(void *datos, const ee_misil *q),
		void *datos)
{
	size_t i, quedan = 0;

	for (i = 0; i < m->n; i++) {
		m->lista[i].queda -= dt;
		if (m->lista[i].queda > 0.0f) {
			m->lista[quedan++] = m->lista[i];
			continue;
		}
		m->lista[i].queda = 0.0f;
		estalla(datos, &m->lista[i]);
	}
	m->n = quedan;
}

void ee_misil_donde(const ee_misil *q, float *x, float *y, float *z, float dir[3])
{
	float dx = q->x1 - q->x0, dy = q->y1 - q->y0, d = sqrtf(dx * dx + dy * dy);
	float hecho = (q->total - q->queda) * q->tipo.velocidad, u;

	dir[0] = dir[1] = 0.0f;
	if (hecho < EE_MISIL_ALTURA) {
		*x = q->x0;
		*y = q->y0;
		*z = hecho;
		dir[2] = 1.0f;
	} else if (hecho < EE_MISIL_ALTURA + d) {
		u = (hecho - EE_MISIL_ALTURA) / d;
		*x = q->x0 + dx * u;
		*y = q->y0 + dy * u;
		*z = EE_MISIL_ALTURA;
		dir[0] = dx / d;
		dir[1] = dy / d;
		dir[2] = 0.0f;
	} else {
		u = 2.0f * EE_MISIL_ALTURA + d - hecho;
		*x = q->x1;
		*y = q->y1;
		*z = u > 0.0f ? u : 0.0f;
		dir[2] = -1.0f;
	}
}
