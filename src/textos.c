/* SPDX-License-Identifier: GPL-3.0-only */
/* Tabla de cadenas de Language.dll; ver ee/textos.h. */
#include "ee/textos.h"

#include "ee/ee.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAYOR (16u << 20)
#define MAX_TEXTOS 200000u
#define RECURSO_TEXTO 6u
#define SUBCARPETA 0x80000000u

/* Fuera del fichero todo vale cero. */
static uint32_t lee(const ee_textos *t, size_t i, unsigned bytes)
{
	uint32_t v = 0;
	unsigned k;

	if (i > t->n_datos || bytes > t->n_datos - i)
		return 0;
	for (k = 0; k < bytes; k++)
		v |= (uint32_t)t->datos[i + k] << (8 * k);
	return v;
}

/* Lugar del fichero de una direccion de memoria, o 0. */
static size_t sitio_de(const ee_textos *t, size_t secciones, unsigned n, uint32_t direccion)
{
	unsigned i;

	for (i = 0; i < n; i++) {
		size_t s = secciones + 40u * (size_t)i;
		uint32_t desde = lee(t, s + 12, 4), largo = lee(t, s + 16, 4);

		if (direccion >= desde && direccion - desde < largo)
			return (size_t)lee(t, s + 20, 4) + (direccion - desde);
	}
	return 0;
}

static unsigned hijos(const ee_textos *t, size_t carpeta)
{
	return lee(t, carpeta + 12, 2) + lee(t, carpeta + 14, 2);
}

static void apunta(ee_textos *t, uint32_t id, size_t sitio, uint32_t largo)
{
	if (t->n == t->caben) {
		t->caben = t->caben ? 2 * t->caben : 1024;
		t->textos = (ee_texto *)ee_realloc(t->textos, t->caben * sizeof *t->textos);
	}
	t->textos[t->n].id = id;
	t->textos[t->n].sitio = (uint32_t)sitio;
	t->textos[t->n].largo = largo;
	t->n++;
}

/* Un bloque son 16 textos seguidos, cada uno con su largo delante. */
static void lee_bloque(ee_textos *t, uint32_t bloque, size_t i)
{
	unsigned k;

	for (k = 0; k < 16 && i <= t->n_datos && t->n_datos - i >= 2; k++) {
		uint32_t largo = lee(t, i, 2);

		i += 2;
		if (largo * 2 > t->n_datos - i)
			return;
		if (largo && t->n < MAX_TEXTOS)
			apunta(t, (bloque - 1) * 16 + k, i, largo);
		i += largo * 2;
	}
}

static int por_id(const void *a, const void *b)
{
	const ee_texto *x = (const ee_texto *)a, *y = (const ee_texto *)b;

	if (x->id != y->id)
		return x->id < y->id ? -1 : 1;
	return x->sitio < y->sitio ? -1 : x->sitio > y->sitio;
}

int ee_textos_lee(ee_textos *t, const void *datos, size_t n)
{
	size_t pe, opcional, secciones, raiz, tipo = 0;
	unsigned n_secciones, i, cuantos;

	memset(t, 0, sizeof *t);
	if (n < 64 || n > MAYOR)
		return -1;
	t->datos = (unsigned char *)ee_malloc(n);
	memcpy(t->datos, datos, n);
	t->n_datos = n;
	pe = lee(t, 0x3c, 4);
	if (lee(t, 0, 2) != 0x5a4d || lee(t, pe, 4) != 0x4550)
		goto mal;
	n_secciones = lee(t, pe + 6, 2);
	opcional = pe + 24;
	secciones = opcional + lee(t, pe + 20, 2);
	/* la carpeta de recursos es la tercera; en los de 64 bits, 16 bytes mas alla */
	raiz = sitio_de(t, secciones, n_secciones,
		lee(t, opcional + (lee(t, opcional, 2) == 0x20b ? 128 : 112), 4));
	if (!raiz)
		goto mal;
	cuantos = hijos(t, raiz);
	for (i = 0; i < cuantos && !tipo; i++)
		if (lee(t, raiz + 16 + 8u * (size_t)i, 4) == RECURSO_TEXTO)
			tipo = raiz + (lee(t, raiz + 20 + 8u * (size_t)i, 4) & ~SUBCARPETA);
	cuantos = tipo ? hijos(t, tipo) : 0;
	for (i = 0; i < cuantos; i++) {
		uint32_t bloque = lee(t, tipo + 16 + 8u * (size_t)i, 4);
		/* si hay varios idiomas, el primero */
		size_t idioma = raiz + (lee(t, tipo + 20 + 8u * (size_t)i, 4) & ~SUBCARPETA);
		size_t hoja = raiz + (lee(t, idioma + 20, 4) & ~SUBCARPETA);
		size_t sitio = sitio_de(t, secciones, n_secciones, lee(t, hoja, 4));

		if (bloque && bloque <= 4096 && sitio)
			lee_bloque(t, bloque, sitio);
	}
	if (!t->n)
		goto mal;
	qsort(t->textos, t->n, sizeof *t->textos, por_id);
	return 0;
mal:
	ee_textos_libera(t);
	return -1;
}

int ee_textos_abre(ee_textos *t, const char *ruta)
{
	FILE *f = fopen(ruta, "rb");
	unsigned char *datos;
	long n;
	int rc = -1;

	memset(t, 0, sizeof *t);
	if (!f)
		return -1;
	if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) > 0 && n <= (long)MAYOR &&
			fseek(f, 0, SEEK_SET) == 0) {
		datos = (unsigned char *)ee_malloc((size_t)n);
		if (fread(datos, 1, (size_t)n, f) == (size_t)n)
			rc = ee_textos_lee(t, datos, (size_t)n);
		free(datos);
	}
	fclose(f);
	return rc;
}

int ee_textos_del_juego(ee_textos *t, const char *data_ssa)
{
	static const char *const nombres[] = { "Language.dll", "language.dll", "LANGUAGE.DLL" };
	size_t n = strlen(data_ssa), caben = n + 32;
	char *ruta = (char *)ee_malloc(caben);
	unsigned i;
	int rc = -1, barras = 0;

	memset(t, 0, sizeof *t);
	/* .../Data/data.ssa: se quita el fichero */
	while (n && !(barras = data_ssa[n - 1] == '/' || data_ssa[n - 1] == '\\'))
		n--;
	for (i = 0; barras && rc != 0 && i < sizeof nombres / sizeof *nombres; i++) {
		snprintf(ruta, caben, "%.*s../%s", (int)n, data_ssa, nombres[i]);
		rc = ee_textos_abre(t, ruta);
	}
	free(ruta);
	return rc;
}

void ee_textos_libera(ee_textos *t)
{
	free(t->datos);
	free(t->textos);
	memset(t, 0, sizeof *t);
}

static char a_latin1(uint32_t c)
{
	switch (c) {
	case 0x2018: case 0x2019: return '\'';
	case 0x201c: case 0x201d: return '"';
	case 0x2013: case 0x2014: return '-';
	case '\t': case '\n': case '\r': return ' ';
	default: return c >= 0x20 && c < 0x100 && !(c >= 0x7f && c < 0xa0) ? (char)c : '?';
	}
}

size_t ee_textos_da(const ee_textos *t, uint32_t id, char *destino, size_t n)
{
	size_t menor = 0, mayor = t->n, i;

	if (n)
		destino[0] = '\0';
	while (menor < mayor) {
		size_t medio = menor + (mayor - menor) / 2;

		if (t->textos[medio].id < id)
			menor = medio + 1;
		else
			mayor = medio;
	}
	if (!n || menor == t->n || t->textos[menor].id != id)
		return 0;
	for (i = 0; i + 1 < n && i < t->textos[menor].largo; i++)
		destino[i] = a_latin1(lee(t, t->textos[menor].sitio + 2 * i, 2));
	destino[i] = '\0';
	return i;
}
