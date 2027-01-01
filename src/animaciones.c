/* SPDX-License-Identifier: GPL-3.0-only */
/* Animaciones y efectos de los objetos; ver ee/animaciones.h.
 *
 * dbgraphics.dat, medido en los dos juegos (consume el fichero exacto): recuento y, por
 * grafico, 33 cadenas con prefijo de longitud y una cola fija de 716 bytes. Cadenas: 0 el
 * nombre, 1 el modelo, 2 la textura, 3..30 catorce parejas de textura y modelo y 32 la
 * sombra. Cola: el nombre (100 bytes), tres enteros (el segundo, el ID), dos mas y las filas
 * de animacion, de 40 bytes salvo las de muerte y resto, de 24:
 *   +4 primer fotograma, +8 ultimo, +12 milisegundos de cada uno, +20 pausa en milisegundos,
 *   +24 fotograma en que suena (el del golpe), +32 sonido */
#include "ee/animaciones.h"

#include "ee/ee.h"

#include <stdlib.h>
#include <string.h>

#define CADENAS 33
#define COLA 716u
#define COLA_FILAS 120u
#define FILA_LARGA 40u
#define FILA_CORTA 24u
#define EFECTO_BYTES 232u
#define FOTOGRAMAS_TOPE 4096u
#define EFECTO_TIPO_TOPE 200u
#define CEM_CABECERA 0x28u
#define CEM_COLA 88u

static float real(const unsigned char *p)
{
	uint32_t u = ee_u32(p);
	float f;

	memcpy(&f, &u, sizeof f);
	/* ni infinitos ni valores sin sentido */
	return f > -1.0e6f && f < 1.0e6f ? f : 0.0f;
}

/* Entero de una columna que cita una fila de otra tabla; 0 si no cita ninguna. */
static int cita(const unsigned char *p, uint32_t n)
{
	uint32_t v = ee_u32(p);

	return v < n ? (int)v : 0;
}

/* Pareja de textura y modelo de cada fila. En The Art of Conquest los ficheros se llaman
 * como su accion (men_roman_centurion_attack, _die, _idle, _walk) y en el ciudadano, las
 * texturas (men_citizenchop_06T, men_citizenmine_06T...). */
static const signed char pareja[EE_ANIM_N] = { 0, 13, 7, 8, 4, 5, -1, 11, 9, 10, 6, 3, 1, 2 };

static void copia_ruta(char *destino, const unsigned char *origen, uint32_t n, int modelo)
{
	uint32_t i;

	if (!n || n + 5 > EE_GRAPHICS_PATH_MAX)
		return;
	for (i = 0; i < n; i++)
		destino[i] = origen[i] == '\\' ? '/' : (char)origen[i];
	destino[n] = '\0';
	if (modelo && !strchr(destino, '.'))
		memcpy(destino + n, ".cem", 5);
}

static void lee_fila(const unsigned char *p, int corta, ee_anim *f)
{
	uint32_t inicio = ee_u32(p + 4), fin = ee_u32(p + 8), ms = ee_u32(p + 12);
	uint32_t pausa = corta ? 0 : ee_u32(p + 20), clave = corta ? 0 : ee_u32(p + 24);

	memset(f, 0, sizeof *f);
	/* 0..0 es una fila sin usar */
	if (inicio > fin || fin == 0 || fin >= FOTOGRAMAS_TOPE)
		return;
	f->inicio = (int)inicio;
	f->n = (int)(fin - inicio + 1);
	f->segundos = ms <= 10000 ? (float)ms * 0.001f : 0.0f;
	f->pausa = pausa <= 600000 ? (float)pausa * 0.001f : 0.0f;
	f->clave = clave >= inicio && clave <= fin ? (int)(clave - inicio) : 0;
}

static int lee_graficos(const unsigned char *d, size_t n, ee_animaciones *out)
{
	uint32_t cuantos, i, k;
	size_t p = 4;

	if (n < 4)
		return -1;
	cuantos = ee_u32(d);
	if (cuantos < 1 || cuantos > n / COLA)
		return -1;
	out->graficos = (ee_anim_grafico **)ee_calloc(cuantos, sizeof *out->graficos);
	out->n_graficos = cuantos;
	for (i = 0; i < cuantos; i++) {
		size_t cadena[CADENAS], fila;
		ee_anim leidas[EE_ANIM_N];
		uint32_t id;
		int hay = 0;

		for (k = 0; k < CADENAS; k++) {
			if (n - p < 4 || ee_u32(d + p) > n - p - 4)
				return -1;
			cadena[k] = p;
			p += 4 + (size_t)ee_u32(d + p);
		}
		if (n - p < COLA)
			return -1;
		id = ee_u32(d + p + 104);
		fila = p + COLA_FILAS;
		p += COLA;
		for (k = 0; k < EE_ANIM_N; k++) {
			int corta = k == EE_ANIM_MUERTE || k == EE_ANIM_RESTO;

			lee_fila(d + fila, corta, &leidas[k]);
			hay |= leidas[k].n > 0;
			fila += corta ? FILA_CORTA : FILA_LARGA;
		}
		if (!hay || id >= cuantos || out->graficos[id])
			continue;
		out->graficos[id] = (ee_anim_grafico *)ee_calloc(1, sizeof **out->graficos);
		memcpy(out->graficos[id]->fila, leidas, sizeof leidas);
		for (k = 0; k < EE_ANIM_N; k++) {
			size_t t, m;

			if (pareja[k] < 0)
				continue;
			t = cadena[3 + 2 * pareja[k]];
			m = cadena[4 + 2 * pareja[k]];
			copia_ruta(out->graficos[id]->textura[k], d + t + 4, ee_u32(d + t), 0);
			copia_ruta(out->graficos[id]->modelo[k], d + m + 4, ee_u32(d + m), 1);
		}
	}
	return p == n ? 0 : -1;
}

static void lee_efectos(const unsigned char *d, size_t n, ee_animaciones *out)
{
	uint32_t cuantos, i, k;

	if (n < 4)
		return;
	cuantos = ee_u32(d);
	if (cuantos < 1 || cuantos > (n - 4) / EFECTO_BYTES)
		return;
	out->efectos = (ee_efecto *)ee_calloc(cuantos, sizeof *out->efectos);
	out->n_efectos = cuantos;
	for (i = 0; i < cuantos; i++) {
		const unsigned char *b = d + 4 + (size_t)i * EFECTO_BYTES;
		uint32_t grafico = ee_u32(b + 116), v;
		ee_efecto *e = &out->efectos[i];

		v = ee_u32(b + 108);
		e->tipo = v < EFECTO_TIPO_TOPE ? (int)v : 0;
		e->grafico = grafico < out->n_graficos ? (int)grafico : -1;
		e->desde = real(b + 120);
		e->hasta = real(b + 124);
		v = ee_u32(b + 140);
		e->vida = v < 100000000u ? (float)v * 0.001f : 0.0f;
		v = ee_u32(b + 144);
		e->cada = v < 100000000u ? (float)v * 0.001f : 0.0f;
		v = ee_u32(b + 152);
		e->cuantos = v < 1000 ? (int)v : 0;
		for (k = 0; k < 3; k++) {
			v = ee_u32(b + 156 + 4 * k);
			/* la 0 ("None") y la propia fila no son un efecto */
			e->hijo[k] = v > 0 && v < cuantos && v != i ? (int)v : -1;
		}
		e->alfa = real(b + 172);
		e->sube = real(b + 180);
		e->rapidez = real(b + 188);
		e->varia = real(b + 192);
		e->radio = real(b + 216);
	}
}

static void lee_objetos(const unsigned char *d, size_t n, ee_animaciones *out)
{
	uint32_t cuantos, i;
	size_t paso;

	if (n < 4)
		return;
	cuantos = ee_u32(d);
	if (cuantos < 1 || cuantos > n / 812)
		return;
	paso = (n - 4) / cuantos;
	if (paso < 812)
		return;
	out->objetos = (ee_objeto_fx *)ee_calloc(cuantos, sizeof *out->objetos);
	out->n_objetos = cuantos;
	for (i = 0; i < cuantos; i++) {
		const unsigned char *b = d + 4 + (size_t)i * paso;
		uint32_t id = ee_u32(b + 116);
		ee_objeto_fx *o;

		if (!b[0] || id >= cuantos)
			continue;
		o = &out->objetos[id];
		o->cae = cita(b + 588, out->n_efectos);
		o->fogonazo = cita(b + 596, out->n_efectos);
		o->chispas = cita(b + 620, out->n_efectos);
		o->sangre = cita(b + 624, out->n_efectos);
		o->estela = cita(b + 628, out->n_efectos);
		o->envuelto = cita(b + 636, out->n_efectos);
		o->disparo = cita(b + 668, out->n_efectos);
		o->arco = b[538] == 1;
		o->andamio = cita(b + 804, cuantos);
		o->escombros = cita(b + 808, cuantos);
	}
}

static void *lee_tabla(ee_ssa *archivo, const char *ruta, size_t *n)
{
	void *datos = NULL;
	int i = ee_ssa_find(archivo, ruta);

	*n = 0;
	if (i < 0 || ee_ssa_read(archivo, (uint32_t)i, &datos, n) != 0)
		return NULL;
	return datos;
}

int ee_animaciones_carga(ee_ssa *archivo, ee_animaciones *out)
{
	void *datos;
	size_t n;
	int rc = -1;

	memset(out, 0, sizeof *out);
	datos = lee_tabla(archivo, "db/dbgraphics.dat", &n);
	if (datos)
		rc = lee_graficos((const unsigned char *)datos, n, out);
	free(datos);
	if (rc != 0) {
		ee_animaciones_libera(out);
		return -1;
	}
	datos = lee_tabla(archivo, "db/dbgfxeffects.dat", &n);
	if (datos)
		lee_efectos((const unsigned char *)datos, n, out);
	free(datos);
	datos = lee_tabla(archivo, "db/dbobjects.dat", &n);
	if (datos)
		lee_objetos((const unsigned char *)datos, n, out);
	free(datos);
	return 0;
}

void ee_animaciones_libera(ee_animaciones *a)
{
	uint32_t i;

	for (i = 0; a->graficos && i < a->n_graficos; i++)
		free(a->graficos[i]);
	free(a->graficos);
	free(a->efectos);
	free(a->objetos);
	memset(a, 0, sizeof *a);
}

const ee_anim *ee_anim_fila(const ee_animaciones *a, uint32_t grafico, int fila)
{
	if (!a->graficos || grafico >= a->n_graficos || !a->graficos[grafico] || fila < 0 ||
		fila >= EE_ANIM_N || a->graficos[grafico]->fila[fila].n <= 0)
		return NULL;
	return &a->graficos[grafico]->fila[fila];
}

const ee_efecto *ee_efecto_de(const ee_animaciones *a, int id)
{
	return id > 0 && (uint32_t)id < a->n_efectos ? &a->efectos[id] : NULL;
}

int ee_anim_fotograma(const ee_anim *f, float t, int bucle)
{
	float dura = f->segundos * (float)f->n;
	int k;

	if (!(f->segundos > 0.0f) || !(t > 0.0f))
		return f->inicio;
	if (bucle) {
		t -= (dura + f->pausa) * (float)(int)(t / (dura + f->pausa));
		if (t >= dura)
			return f->inicio;
	} else if (t >= dura) {
		return f->inicio + f->n - 1;
	}
	k = (int)(t / f->segundos);
	return f->inicio + (k < f->n ? k : f->n - 1);
}

float ee_anim_avance(const ee_cem *nodo, const ee_anim *f)
{
	float suelo = 1.0e30f, techo = -1.0e30f, total = 0.0f;
	uint32_t i;
	int k, medidos = 0;

	if (!nodo || f->n < 4 || f->inicio + f->n > nodo->n_frames)
		return 0.0f;
	for (k = 0; k < f->n; k++) {
		const ee_cem_vertex *v = ee_cem_frame_verts(nodo, f->inicio + k);

		for (i = 0; i < nodo->n_verts; i++) {
			suelo = v[i].f[2] < suelo ? v[i].f[2] : suelo;
			techo = v[i].f[2] > techo ? v[i].f[2] : techo;
		}
	}
	suelo += 0.05f * (techo - suelo);
	for (k = 0; k < f->n; k++) {
		const ee_cem_vertex *a = ee_cem_frame_verts(nodo, f->inicio + k);
		const ee_cem_vertex *b = ee_cem_frame_verts(nodo, f->inicio + (k + 1) % f->n);
		float suma = 0.0f;
		int n = 0;

		/* los pies apoyados en los dos fotogramas van hacia atras; el frente es +Y */
		for (i = 0; i < nodo->n_verts; i++)
			if (a[i].f[2] < suelo && b[i].f[2] < suelo && a[i].f[1] > b[i].f[1]) {
				suma += a[i].f[1] - b[i].f[1];
				n++;
			}
		if (n) {
			total += suma / (float)n;
			medidos++;
		}
	}
	return medidos * 2 >= f->n ? total / (float)medidos * (float)f->n : 0.0f;
}

/* Salta una cadena con prefijo de longitud. */
static int salta(const unsigned char *d, size_t n, size_t *p)
{
	if (n - *p < 4 || ee_u32(d + *p) > n - *p - 4)
		return -1;
	*p += 4 + (size_t)ee_u32(d + *p);
	return 0;
}

static int avanza(size_t n, size_t *p, size_t bytes)
{
	if (bytes > n - *p)
		return -1;
	*p += bytes;
	return 0;
}

int ee_anim_ancla(const void *datos, size_t n, const ee_cem *nodo, const char *nombre,
		int fotograma, float punto[3])
{
	const unsigned char *d = (const unsigned char *)datos;
	size_t p = nodo->chunk_offset, paso, largo = strlen(nombre);
	int tres = nodo->version == EE_CEM_VERSION_3;
	uint32_t puntos, i;
	int cual = -1, k;
	float v[3];
	const float *m;

	if (!nodo->has_mesh || !nodo->matrices || p > n || n - p < CEM_CABECERA)
		return -1;
	puntos = tres ? nodo->anclas : ee_u32(d + p + 0x10);
	p = tres ? nodo->ancla_nombres : p + CEM_CABECERA - 4;
	if (puntos > 4096 || p > n || (!tres && (salta(d, n, &p) != 0 || avanza(n, &p, 12) != 0)))
		return -1;
	for (i = 0; !tres && i < nodo->n_lods; i++)
		if (avanza(n, &p, 4 + (size_t)nodo->lod_tris[i] * 12) != 0)
			return -1;
	for (k = 0; !tres && k < nodo->n_materials; k++)
		if (salta(d, n, &p) != 0 || avanza(n, &p, 12 + (size_t)nodo->n_lods * 8) != 0 ||
			salta(d, n, &p) != 0)
			return -1;
	for (i = 0; i < puntos; i++) {
		size_t aqui = p;

		if (salta(d, n, &p) != 0)
			return -1;
		if (cual < 0 && p - aqui - 4 >= largo && !memcmp(d + aqui + 4, nombre, largo))
			cual = (int)i;
	}
	if (fotograma < 0 || fotograma >= nodo->n_frames)
		fotograma = 0;
	paso = tres ? nodo->ancla_paso :
		4 + (size_t)nodo->n_verts * 32 + (size_t)puntos * 12 + CEM_COLA;
	if (cual < 0 || (size_t)fotograma + 1 > (n - p) / paso)
		return -1;
	p = (tres ? nodo->ancla_puntos : p + 4 + (size_t)nodo->n_verts * 32) +
		(size_t)fotograma * paso + (size_t)cual * 12;
	for (k = 0; k < 3; k++)
		v[k] = real(d + p + 4 * (size_t)k);
	m = nodo->matrices + (size_t)fotograma * EE_CEM_MATRIX;
	for (k = 0; k < 3; k++)
		punto[k] = m[k * 4] * v[0] + m[k * 4 + 1] * v[1] + m[k * 4 + 2] * v[2] + m[k * 4 + 3];
	return 0;
}
