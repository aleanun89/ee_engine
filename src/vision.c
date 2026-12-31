/* SPDX-License-Identifier: GPL-3.0-only */
/* Rejilla de vision por jugador. */
#include "ee/vision.h"

#include "ee/ee.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static size_t celdas(const ee_vision *v)
{
	return (size_t)v->columnas * (size_t)v->filas;
}

static size_t bloques(const ee_vision *v)
{
	return (size_t)v->columnas_bloque * (size_t)v->filas_bloque;
}

int ee_vision_crea(ee_vision *v, float ancho, float alto, int con_sonar)
{
	float mayor = ancho > alto ? ancho : alto;
	size_t n;
	int j;

	memset(v, 0, sizeof *v);
	if (!(ancho >= 1.0f) || !(alto >= 1.0f) || !(mayor <= 65536.0f))
		return -1;
	v->ancho = ancho;
	v->alto = alto;
	v->celda = 1;
	while (mayor > (float)v->celda * (float)EE_VISION_LADO_MAX)
		v->celda++;
	v->columnas = (int)ceilf(ancho / (float)v->celda);
	v->filas = (int)ceilf(alto / (float)v->celda);
	n = celdas(v);
	v->explorado = (ee_jugadores *)ee_calloc(n, sizeof *v->explorado);
	v->visible = (ee_jugadores *)ee_calloc(n, sizeof *v->visible);
	v->nuevo = (ee_jugadores *)ee_calloc(n, sizeof *v->nuevo);
	if (con_sonar) {
		v->sonar = (ee_jugadores *)ee_calloc(n, sizeof *v->sonar);
		v->sonar_nuevo = (ee_jugadores *)ee_calloc(n, sizeof *v->sonar_nuevo);
	}
	v->columnas_bloque = (v->columnas + EE_VISION_BLOQUE - 1) / EE_VISION_BLOQUE;
	v->filas_bloque = (v->filas + EE_VISION_BLOQUE - 1) / EE_VISION_BLOQUE;
	v->visto = (uint32_t *)ee_calloc(bloques(v) * EE_VISION_JUGADORES, sizeof *v->visto);
	for (j = 0; j < EE_VISION_JUGADORES; j++)
		v->aliados[j] = EE_JUGADOR(j);
	return 0;
}

void ee_vision_libera(ee_vision *v)
{
	if (!v)
		return;
	free(v->explorado);
	free(v->visible);
	free(v->nuevo);
	free(v->sonar);
	free(v->sonar_nuevo);
	free(v->visto);
	memset(v, 0, sizeof *v);
}

size_t ee_vision_memoria(const ee_vision *v)
{
	if (!v)
		return 0;
	return celdas(v) * sizeof(ee_jugadores) * (v->sonar ? 5u : 3u) +
		bloques(v) * EE_VISION_JUGADORES * sizeof *v->visto;
}

void ee_vision_alia(ee_vision *v, int jugador, ee_jugadores aliados)
{
	if (v && jugador >= 0 && jugador < EE_VISION_JUGADORES)
		v->aliados[jugador] = (ee_jugadores)(aliados | EE_JUGADOR(jugador));
}

void ee_vision_revela(ee_vision *v, ee_jugadores quienes)
{
	size_t i, n;

	if (!v)
		return;
	n = celdas(v);
	for (i = 0; i < n; i++)
		v->explorado[i] |= quienes;
}

/* Primera y ultima celda cuyo centro queda entre `a` y `b`; 0 si ninguna. */
static int tramo(float a, float b, float lado, int n, int *i0, int *i1)
{
	float p = ceilf(a / lado - 0.5f), q = floorf(b / lado - 0.5f);

	if (!(p <= (float)(n - 1)) || !(q >= 0.0f))
		return 0;
	*i0 = p > 0.0f ? (int)p : 0;
	*i1 = q < (float)(n - 1) ? (int)q : n - 1;
	return *i0 <= *i1;
}

static int celda_de(const ee_vision *v, float x, float y, size_t *cual)
{
	if (!(x >= 0.0f) || !(y >= 0.0f) || !(x < v->ancho) || !(y < v->alto))
		return 0;
	*cual = (size_t)((int)y / v->celda) * (size_t)v->columnas + (size_t)((int)x / v->celda);
	return 1;
}

/* Pone el bit en las celdas con el centro a `radio` o menos, y siempre en la suya. */
static void circulo(const ee_vision *v, ee_jugadores *capa, ee_jugadores *otra, float x, float y,
		float radio, ee_jugadores bit)
{
	float lado = (float)v->celda;
	size_t suya;
	int j, j0, j1;

	if (celda_de(v, x, y, &suya)) {
		capa[suya] |= bit;
		if (otra)
			otra[suya] |= bit;
	}
	if (!tramo(y - radio, y + radio, lado, v->filas, &j0, &j1))
		return;
	for (j = j0; j <= j1; j++) {
		float dy = ((float)j + 0.5f) * lado - y, resto = radio * radio - dy * dy, medio;
		size_t base = (size_t)j * (size_t)v->columnas;
		int i, i0, i1;

		if (!(resto >= 0.0f))
			continue;
		medio = sqrtf(resto);
		if (!tramo(x - medio, x + medio, lado, v->columnas, &i0, &i1))
			continue;
		for (i = i0; i <= i1; i++)
			capa[base + (size_t)i] |= bit;
		if (otra)
			for (i = i0; i <= i1; i++)
				otra[base + (size_t)i] |= bit;
	}
}

/* Lo mismo solo en las celdas que cuentan, a la vista y al sonar. */
static void a_lo_lejos(const ee_vision *v, const ee_vision_ojo *o, const void *datos)
{
	float lado = (float)v->celda;
	int i, j, i0, i1, j0, j1;

	if (!tramo(o->y - o->lejos, o->y + o->lejos, lado, v->filas, &j0, &j1) ||
		!tramo(o->x - o->lejos, o->x + o->lejos, lado, v->columnas, &i0, &i1))
		return;
	for (j = j0; j <= j1; j++)
		for (i = i0; i <= i1; i++) {
			float x = ((float)i + 0.5f) * lado, y = ((float)j + 0.5f) * lado;
			float dx = x - o->x, dy = y - o->y;
			size_t k = (size_t)j * (size_t)v->columnas + (size_t)i;

			if (dx * dx + dy * dy > o->lejos * o->lejos || !o->cuenta(datos, x, y))
				continue;
			v->nuevo[k] |= EE_JUGADOR(o->jugador);
			v->explorado[k] |= EE_JUGADOR(o->jugador);
			if (v->sonar)
				v->sonar_nuevo[k] |= EE_JUGADOR(o->jugador);
		}
}

/* Mira por las entidades hasta la `hasta`, sin incluirla. Lo explorado se apunta ya. */
static void mira(ee_vision *v, ee_vision_ojo_de ojo, const void *datos, size_t hasta)
{
	ee_vision_ojo o;

	for (; v->cursor < hasta; v->cursor++) {
		memset(&o, 0, sizeof o);
		if (!ojo(datos, v->cursor, &o) || o.jugador < 0 || o.jugador >= EE_VISION_JUGADORES)
			continue;
		if (o.radio > 0.0f)
			circulo(v, v->nuevo, v->explorado, o.x, o.y, o.radio, EE_JUGADOR(o.jugador));
		if (o.sonar > 0.0f && v->sonar)
			circulo(v, v->sonar_nuevo, NULL, o.x, o.y, o.sonar, EE_JUGADOR(o.jugador));
		if (o.lejos > 0.0f && o.cuenta)
			a_lo_lejos(v, &o, datos);
	}
}

static size_t centro_del_bloque(const ee_vision *v, int bi, int bj)
{
	int i = bi * EE_VISION_BLOQUE + EE_VISION_BLOQUE / 2;
	int j = bj * EE_VISION_BLOQUE + EE_VISION_BLOQUE / 2;

	if (i >= v->columnas)
		i = v->columnas - 1;
	if (j >= v->filas)
		j = v->filas - 1;
	return (size_t)j * (size_t)v->columnas + (size_t)i;
}

static void publica(ee_vision *v)
{
	ee_jugadores *vieja = v->visible;
	int bi, bj, k;

	v->visible = v->nuevo;
	v->nuevo = vieja;
	memset(v->nuevo, 0, celdas(v) * sizeof *v->nuevo);
	if (v->sonar) {
		vieja = v->sonar;
		v->sonar = v->sonar_nuevo;
		v->sonar_nuevo = vieja;
		memset(v->sonar_nuevo, 0, celdas(v) * sizeof *v->sonar_nuevo);
	}
	v->cursor = 0;
	v->vueltas++;
	for (bj = 0; bj < v->filas_bloque; bj++)
		for (bi = 0; bi < v->columnas_bloque; bi++) {
			ee_jugadores quien = v->visible[centro_del_bloque(v, bi, bj)];
			uint32_t *visto = v->visto + ((size_t)bj * (size_t)v->columnas_bloque +
				(size_t)bi) * EE_VISION_JUGADORES;

			for (k = 0; quien; k++, quien = (ee_jugadores)(quien >> 1))
				if (quien & 1u)
					visto[k] = v->vueltas;
		}
}

int ee_vision_paso(ee_vision *v, ee_vision_ojo_de ojo, const void *datos, size_t n, float dt)
{
	float parte;
	size_t hasta;

	if (!v)
		return 0;
	v->avance += dt;
	parte = v->avance / EE_VISION_PERIODO;
	if (parte >= 1.0f) {
		mira(v, ojo, datos, n);
		publica(v);
		/* lo que sobra cuenta para la siguiente, salvo que se haya parado el reloj */
		v->avance -= EE_VISION_PERIODO;
		if (!(v->avance < EE_VISION_PERIODO))
			v->avance = 0.0f;
		return 1;
	}
	hasta = (size_t)((float)n * parte);
	mira(v, ojo, datos, hasta < n ? hasta : n);
	return 0;
}

void ee_vision_completa(ee_vision *v, ee_vision_ojo_de ojo, const void *datos, size_t n)
{
	if (!v)
		return;
	mira(v, ojo, datos, n);
	publica(v);
	v->avance = 0.0f;
}

int ee_vision_estado(const ee_vision *v, int jugador, float x, float y)
{
	size_t c;

	if (!v)
		return EE_A_LA_VISTA;
	if (jugador < 0 || jugador >= EE_VISION_JUGADORES || !celda_de(v, x, y, &c))
		return EE_SIN_EXPLORAR;
	if (v->sin_niebla || (v->visible[c] & v->aliados[jugador]))
		return EE_A_LA_VISTA;
	return v->explorado[c] & v->aliados[jugador] ? EE_EXPLORADO : EE_SIN_EXPLORAR;
}

int ee_vision_ve(const ee_vision *v, int jugador, float x, float y)
{
	return ee_vision_estado(v, jugador, x, y) == EE_A_LA_VISTA;
}

int ee_vision_sonar(const ee_vision *v, int jugador, float x, float y)
{
	size_t c;

	if (!v || !v->sonar || jugador < 0 || jugador >= EE_VISION_JUGADORES ||
		!celda_de(v, x, y, &c))
		return 0;
	return (v->sonar[c] & v->aliados[jugador]) != 0;
}

/* Los que reciben la vista de alguno de `quienes`. */
static ee_jugadores reparte(const ee_vision *v, ee_jugadores quienes)
{
	ee_jugadores todos = 0;
	int j;

	for (j = 0; quienes && j < EE_VISION_JUGADORES; j++)
		if (v->aliados[j] & quienes)
			todos |= EE_JUGADOR(j);
	return todos;
}

ee_jugadores ee_vision_companeros(const ee_vision *v, int jugador)
{
	if (jugador < 0 || jugador >= EE_VISION_JUGADORES)
		return 0;
	return v ? reparte(v, EE_JUGADOR(jugador)) : EE_JUGADOR(jugador);
}

ee_jugadores ee_vision_quien_ve(const ee_vision *v, float x, float y, float medio)
{
	ee_jugadores quienes = 0;
	size_t c;
	int i, j;

	if (!v || v->sin_niebla)
		return 0xffffu;
	for (j = -1; j <= 1; j++)
		for (i = -1; i <= 1; i++)
			if (((!i && !j) || medio > 0.0f) &&
				celda_de(v, x + (float)i * medio, y + (float)j * medio, &c))
				quienes |= v->visible[c];
	return reparte(v, quienes);
}

size_t ee_vision_velo(const ee_vision *v, int jugador, unsigned char *velo, int paso)
{
	size_t i, n, cambios = 0;
	ee_jugadores mascara;

	if (!v || jugador < 0 || jugador >= EE_VISION_JUGADORES)
		return 0;
	n = celdas(v);
	mascara = v->aliados[jugador];
	for (i = 0; i < n; i++) {
		int quiere = v->sin_niebla || (v->visible[i] & mascara) ? 255 : v->explorado[i] & mascara ?
			EE_VELO_NIEBLA : 0;
		int falta = quiere - velo[i];

		if (!falta)
			continue;
		velo[i] = (unsigned char)(velo[i] + (falta > paso ? paso : falta < -paso ? -paso :
			falta));
		cambios++;
	}
	return cambios;
}

int ee_vision_por_explorar(const ee_vision *v, int jugador, float x, float y,
		ee_vision_pasa pasa, const void *datos, float *ox, float *oy)
{
	uint32_t mejor_visto = 0;
	float mejor_d = 0.0f;
	int bi, bj, k, hay = 0;

	if (!v || jugador < 0 || jugador >= EE_VISION_JUGADORES)
		return -1;
	for (bj = 0; bj < v->filas_bloque; bj++)
		for (bi = 0; bi < v->columnas_bloque; bi++) {
			size_t c = centro_del_bloque(v, bi, bj);
			const uint32_t *vistos = v->visto + ((size_t)bj * (size_t)v->columnas_bloque +
				(size_t)bi) * EE_VISION_JUGADORES;
			float cx = ((float)(c % (size_t)v->columnas) + 0.5f) * (float)v->celda;
			float cy = ((float)(c / (size_t)v->columnas) + 0.5f) * (float)v->celda;
			float d = (cx - x) * (cx - x) + (cy - y) * (cy - y);
			uint32_t visto = 0;

			for (k = 0; k < EE_VISION_JUGADORES; k++)
				if ((v->aliados[jugador] & EE_JUGADOR(k)) && vistos[k] > visto)
					visto = vistos[k];
			/* con el mapa revelado ya se sabe que hay: se va adonde hace mas que no mira */
			if (hay && (visto > mejor_visto || (visto == mejor_visto && !(d < mejor_d))))
				continue;
			if (visto == v->vueltas && visto)
				continue; /* lo esta viendo */
			if (cx >= v->ancho || cy >= v->alto || (pasa && !pasa(datos, cx, cy)))
				continue;
			hay = 1;
			mejor_visto = visto;
			mejor_d = d;
			*ox = cx;
			*oy = cy;
		}
	return !hay ? -1 : mejor_visto ? EE_EXPLORADO : EE_SIN_EXPLORAR;
}
