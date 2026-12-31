/* SPDX-License-Identifier: GPL-3.0-only */
/* Lo que cada jugador recuerda de los demas. */
#include "ee/recuerdo.h"

#include "ee/ee.h"

#include <stdlib.h>
#include <string.h>

void ee_recuerdos_crea(ee_recuerdos *r)
{
	memset(r, 0, sizeof *r);
	r->libre = -1;
}

void ee_recuerdos_libera(ee_recuerdos *r)
{
	free(r->lista);
	free(r->cabeza);
	ee_recuerdos_crea(r);
}

size_t ee_recuerdos_memoria(const ee_recuerdos *r)
{
	return r->caben * sizeof *r->lista + r->entidades * sizeof *r->cabeza;
}

static int hueco(ee_recuerdos *r)
{
	int i = r->libre;

	if (i >= 0) {
		r->libre = r->lista[i].siguiente;
		return i;
	}
	if (r->n == r->caben) {
		r->caben = r->caben ? r->caben * 2 : 256;
		r->lista = (ee_recuerdo *)ee_realloc(r->lista, r->caben * sizeof *r->lista);
	}
	return (int)r->n++;
}

/* Quita a esos jugadores del apunte y, si se queda sin nadie, lo suelta. */
static void olvida(ee_recuerdos *r, int i, ee_jugadores quienes)
{
	ee_recuerdo *a = &r->lista[i];
	int *enlace;

	a->quien = (ee_jugadores)(a->quien & ~quienes);
	if (a->quien)
		return;
	for (enlace = &r->cabeza[a->entidad]; *enlace != i; enlace = &r->lista[*enlace].siguiente)
		;
	*enlace = a->siguiente;
	a->siguiente = r->libre;
	r->libre = i;
}

static int misma(const ee_foto *a, const ee_foto *b)
{
	return a->tipo == b->tipo && a->aspecto == b->aspecto && a->dueno == b->dueno &&
		a->x == b->x && a->y == b->y && a->vida == b->vida;
}

/* Esos jugadores estan viendo la entidad asi. */
static void apunta(ee_recuerdos *r, int entidad, const ee_foto *foto, ee_jugadores quienes,
		float ahora)
{
	int i, sigue, suyo = -1;

	/* sirve el que ya esta igual o el que solo recuerdan ellos */
	for (i = r->cabeza[entidad]; i >= 0; i = r->lista[i].siguiente)
		if (misma(&r->lista[i].foto, foto) || !(r->lista[i].quien & ~quienes)) {
			suyo = i;
			if (misma(&r->lista[i].foto, foto))
				break;
		}
	for (i = r->cabeza[entidad]; i >= 0; i = sigue) {
		sigue = r->lista[i].siguiente;
		if (i != suyo && (r->lista[i].quien & quienes))
			olvida(r, i, quienes);
	}
	if (suyo < 0) {
		suyo = hueco(r);
		r->lista[suyo].entidad = entidad;
		r->lista[suyo].quien = 0;
		r->lista[suyo].siguiente = r->cabeza[entidad];
		r->cabeza[entidad] = suyo;
	}
	r->lista[suyo].foto = *foto;
	r->lista[suyo].quien |= quienes;
	r->lista[suyo].cuando = ahora;
}

static void caben_entidades(ee_recuerdos *r, size_t n)
{
	size_t i;

	if (n <= r->entidades)
		return;
	n += n / 4 + 64;
	r->cabeza = (int *)ee_realloc(r->cabeza, n * sizeof *r->cabeza);
	for (i = r->entidades; i < n; i++)
		r->cabeza[i] = -1;
	r->entidades = n;
}

/* La entidad se ha ido de donde se recordaba, o es otra que usa su hueco. */
static int ya_no_esta(const ee_recuerdo *a, ee_foto_de foto, const void *datos, size_t n)
{
	ee_foto f;
	float dx, dy;

	if ((size_t)a->entidad >= n || !foto(datos, (size_t)a->entidad, &f))
		return 1;
	dx = f.x - a->foto.x;
	dy = f.y - a->foto.y;
	return f.dueno != a->foto.dueno || f.movil != a->foto.movil || dx * dx + dy * dy > 0.25f;
}

/* Los que ven el sitio y no lo que recordaban alli lo olvidan. */
static void repasa(ee_recuerdos *r, int i, const ee_vision *v, ee_foto_de foto,
		const void *datos, size_t n, float ahora)
{
	const ee_recuerdo *a = &r->lista[i];
	ee_jugadores ven;

	if (!a->quien)
		return;
	if (a->foto.movil && ahora - a->cuando > EE_RECUERDO_MOVIL) {
		olvida(r, i, 0xffffu);
		return;
	}
	ven = (ee_jugadores)(ee_vision_quien_ve(v, a->foto.x, a->foto.y, a->foto.medio) & a->quien);
	if (ven && ya_no_esta(a, foto, datos, n))
		olvida(r, i, ven);
}

static size_t parte(size_t cuantos, float fraccion)
{
	size_t k = (size_t)((float)cuantos * fraccion);

	return k < cuantos ? k : cuantos;
}

/* Entidades y apuntes comparten cursor: primero unas y luego otros. */
static void avanza(ee_recuerdos *r, const ee_vision *v, ee_foto_de foto, const void *datos,
		size_t n, float ahora, float fraccion)
{
	size_t hasta = fraccion >= 1.0f ? n + r->n : parte(n + r->n, fraccion);

	caben_entidades(r, n);
	for (; r->cursor < hasta || (fraccion >= 1.0f && r->cursor < n + r->n); r->cursor++) {
		ee_foto f;
		ee_jugadores quienes;

		if (r->cursor >= n) {
			repasa(r, (int)(r->cursor - n), v, foto, datos, n, ahora);
			continue;
		}
		if (!foto(datos, r->cursor, &f))
			continue;
		/* de lo propio y lo de los aliados no hace falta recuerdo */
		quienes = (ee_jugadores)(f.la_ven & ~ee_vision_companeros(v, f.dueno));
		if (quienes)
			apunta(r, (int)r->cursor, &f, quienes, ahora);
	}
}

void ee_recuerdos_paso(ee_recuerdos *r, const ee_vision *v, ee_foto_de foto, const void *datos,
		size_t n, float ahora, float dt)
{
	if (!v)
		return;
	r->avance += dt;
	if (r->avance < EE_VISION_PERIODO) {
		avanza(r, v, foto, datos, n, ahora, r->avance / EE_VISION_PERIODO);
		return;
	}
	avanza(r, v, foto, datos, n, ahora, 1.0f);
	r->cursor = 0;
	r->avance -= EE_VISION_PERIODO;
	if (!(r->avance < EE_VISION_PERIODO))
		r->avance = 0.0f;
}

void ee_recuerdos_completa(ee_recuerdos *r, const ee_vision *v, ee_foto_de foto,
		const void *datos, size_t n, float ahora)
{
	if (!v)
		return;
	r->cursor = 0;
	avanza(r, v, foto, datos, n, ahora, 1.0f);
	r->cursor = 0;
	r->avance = 0.0f;
}

const ee_recuerdo *ee_recuerdos_de(const ee_recuerdos *r, size_t i, int jugador)
{
	if (i >= r->n || jugador < 0 || jugador >= EE_VISION_JUGADORES ||
		!(r->lista[i].quien & EE_JUGADOR(jugador)))
		return NULL;
	return &r->lista[i];
}

const ee_recuerdo *ee_recuerdos_busca(const ee_recuerdos *r, size_t entidad, int jugador)
{
	int i;

	if (entidad >= r->entidades || jugador < 0 || jugador >= EE_VISION_JUGADORES)
		return NULL;
	for (i = r->cabeza[entidad]; i >= 0; i = r->lista[i].siguiente)
		if (r->lista[i].quien & EE_JUGADOR(jugador))
			return &r->lista[i];
	return NULL;
}
