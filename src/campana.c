/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: campanas del juego y el orden de sus misiones. */
#include "ee/campana.h"

#include "ee/ee.h"
#include "ee/guion.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Minusculas de un texto en UTF-8, tambien en las letras con acento del latin-1. */
static void minusculas(char *s)
{
	unsigned char *p = (unsigned char *)s;

	for (; *p; p++) {
		if (*p >= 'A' && *p <= 'Z')
			*p = (unsigned char)(*p + 32);
		else if (*p == 0xc3 && p[1] >= 0x80 && p[1] <= 0x9e && p[1] != 0x97) {
			p++;
			*p = (unsigned char)(*p + 32);
		}
	}
}

static char *en_minusculas(const char *s)
{
	char *r = ee_strdup(s);

	minusculas(r);
	return r;
}

static const char *sin_ruta(const char *s)
{
	const char *b = strrchr(s, '/'), *w = strrchr(s, '\\');

	if (w && (!b || w > b))
		b = w;
	return b ? b + 1 : s;
}

/* Lo que va detras del prefijo de idioma, que acaba en el primer guion bajo. */
static const char *sin_prefijo(const char *nombre)
{
	return !strncmp(nombre, "een", 3) && strchr(nombre, '_') ? strchr(nombre, '_') + 1 : nombre;
}

static int acaba_en(const char *s, const char *fin)
{
	size_t a = strlen(s), b = strlen(fin);

	return a >= b && !strcmp(s + a - b, fin);
}

int ee_campana_entrada(const ee_ssa *archivo, const char *carpeta, const char *nombre,
		const char *ext)
{
	size_t largo = strlen(carpeta);
	char *busca = ee_latin1_to_utf8(nombre, strlen(nombre)), *punto;
	uint32_t i;
	int hallada = -1;

	minusculas(busca);
	punto = strrchr(busca, '.');
	if (punto && !strcmp(punto, ext))
		*punto = '\0';
	for (i = 0; busca[0] && i < archivo->n_entries && hallada < 0; i++) {
		char *ruta = en_minusculas(archivo->entries[i].path);
		const char *base;

		if (!strncmp(ruta, carpeta, largo) && ruta[largo] == '/' && acaba_en(ruta, ext)) {
			ruta[strlen(ruta) - strlen(ext)] = '\0';
			base = sin_ruta(ruta);
			if (!strcmp(base, busca) || !strcmp(sin_prefijo(base), busca))
				hallada = (int)i;
		}
		free(ruta);
	}
	free(busca);
	return hallada;
}

static void anade(ee_campana *c, char *titulo, const char *ruta)
{
	c->misiones = (ee_campana_mision *)ee_realloc(c->misiones,
		(size_t)(c->n_misiones + 1) * sizeof *c->misiones);
	c->misiones[c->n_misiones].titulo = titulo;
	c->misiones[c->n_misiones].ruta = ee_strdup(ruta);
	c->n_misiones++;
}

static int esta_puesta(const ee_campana *c, const char *ruta)
{
	int i;

	for (i = 0; i < c->n_misiones; i++)
		if (!strcmp(c->misiones[i].ruta, ruta))
			return 1;
	return 0;
}

int ee_campana_lee(ee_ssa *archivo, const char *fichero, ee_campana *c)
{
	char **lista = NULL, *punto;
	uint32_t i;
	int n = 0, k;

	memset(c, 0, sizeof *c);
	c->fichero = ee_strdup(fichero);
	c->nombre = ee_strdup(sin_ruta(fichero));
	punto = strrchr(c->nombre, '.');
	if (punto)
		*punto = '\0';
	for (i = 0; i < archivo->n_entries && !lista; i++) {
		void *datos = NULL;
		size_t tam = 0;

		if (!acaba_en(archivo->entries[i].path, "scenariolist.txt") ||
			ee_ssa_read(archivo, i, &datos, &tam) != 0)
			continue;
		n = ee_guion_lista_misiones(datos, tam, &lista);
		free(datos);
	}
	for (k = 0; k < n; k++) {
		int e = ee_campana_entrada(archivo, "scenarios", lista[k], ".scn");
		char *titulo;

		if (e < 0 || esta_puesta(c, archivo->entries[e].path))
			continue;
		titulo = ee_latin1_to_utf8(lista[k], strlen(lista[k]));
		if (acaba_en(titulo, ".scn"))
			titulo[strlen(titulo) - 4] = '\0';
		anade(c, titulo, archivo->entries[e].path);
	}
	free(lista);
	for (i = 0; i < archivo->n_entries; i++) {
		const char *ruta = archivo->entries[i].path;

		if (!strncmp(ruta, "scenarios/", 10) && acaba_en(ruta, ".scn") && !esta_puesta(c, ruta)) {
			char *titulo = ee_strdup(sin_prefijo(sin_ruta(ruta)));

			titulo[strlen(titulo) - 4] = '\0';
			anade(c, titulo, ruta);
		}
	}
	if (!c->n_misiones) {
		ee_campana_libera(c);
		return -1;
	}
	return 0;
}

int ee_campana_abre(const char *fichero, ee_campana *c)
{
	ee_ssa archivo;
	int r;

	memset(c, 0, sizeof *c);
	if (ee_ssa_open(&archivo, fichero) != 0)
		return -1;
	r = ee_campana_lee(&archivo, fichero, c);
	ee_ssa_close(&archivo);
	return r;
}

void ee_campana_libera(ee_campana *c)
{
	int i;

	for (i = 0; i < c->n_misiones; i++) {
		free(c->misiones[i].titulo);
		free(c->misiones[i].ruta);
	}
	free(c->misiones);
	free(c->fichero);
	free(c->nombre);
	memset(c, 0, sizeof *c);
}
