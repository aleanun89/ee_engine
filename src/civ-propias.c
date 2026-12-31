/* SPDX-License-Identifier: GPL-3.0-only */
/* Carpeta de civilizaciones del jugador; ver ee/civ-propias.h. */
#define _POSIX_C_SOURCE 200809L
#include "ee/civ-propias.h"

#include "ee/ee.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef _WIN32
# define WIN32_LEAN_AND_MEAN
# include <windows.h>
# include <direct.h>
# include <io.h>
#endif

#define EXTENSION ".civ"
#define RUTA (EE_CIV_RUTA + EE_CIV_FICHERO + 16)
/* Un .civ mayor no es una civilizacion: no hay tantas bonificaciones. */
#define FICHERO_MAYOR 4096

static int falla(char *error, size_t n, const char *motivo)
{
	if (n)
		snprintf(error, n, "%s", motivo);
	return -1;
}

static int minuscula(int c)
{
	return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
}

static int compara(const char *a, const char *b)
{
	int x, y;

	do {
		x = minuscula((unsigned char)*a++);
		y = minuscula((unsigned char)*b++);
	} while (x && x == y);
	return x - y;
}

static int es_barra(char c)
{
	return c == '/' || c == '\\';
}

int ee_civ_carpeta(const char *partidas, char *ruta, size_t n)
{
	size_t largo = strlen(partidas);
	const char *ultima = "partidas";
	size_t k = strlen(ultima);
	int escrito;

	while (largo > 1 && es_barra(partidas[largo - 1]))
		largo--;
	if (largo > k && es_barra(partidas[largo - k - 1]) &&
			!strncmp(partidas + largo - k, ultima, k))
		escrito = snprintf(ruta, n, "%.*scivilizaciones", (int)(largo - k), partidas);
	else
		escrito = snprintf(ruta, n, "%.*s/civilizaciones", (int)largo, partidas);
	if (!largo || escrito < 0 || (size_t)escrito >= n || escrito >= EE_CIV_RUTA) {
		if (n)
			ruta[0] = '\0';
		return -1;
	}
	return 0;
}

/* Un nombre de fichero suelto y acabado en .civ: nada que salga de la carpeta. */
static int fichero_valido(const char *fichero)
{
	size_t n = strlen(fichero);

	return n > 4 && n < EE_CIV_FICHERO && fichero[0] != '.' && !strpbrk(fichero, "/\\:") &&
		!compara(fichero + n - 4, EXTENSION);
}

static int existe(const char *ruta)
{
	struct stat s;

	return stat(ruta, &s) == 0;
}

static int lee_fichero(const char *ruta, const ee_civ_db *db, ee_civ *civ)
{
	unsigned char datos[FICHERO_MAYOR + 1];
	struct stat s;
	size_t n;
	FILE *f;

	if (stat(ruta, &s) != 0 || !S_ISREG(s.st_mode) || s.st_size > FICHERO_MAYOR)
		return -1;
	f = fopen(ruta, "rb");
	if (!f)
		return -1;
	n = fread(datos, 1, sizeof datos, f);
	fclose(f);
	if (n > FICHERO_MAYOR || ee_civ_leer(db, datos, n, civ) != 0 || !civ->nombre[0])
		return -1;
	return 0;
}

static int por_nombre(const void *a, const void *b)
{
	const ee_civ_propia *x = (const ee_civ_propia *)a, *y = (const ee_civ_propia *)b;
	int d = x->vale != y->vale ? y->vale - x->vale : compara(x->civ.nombre, y->civ.nombre);

	return d ? d : strcmp(x->fichero, y->fichero);
}

void ee_civ_propias_lista(const char *carpeta, const ee_civ_db *db, ee_civ_propia **lista,
		size_t *n)
{
	DIR *d = carpeta && carpeta[0] ? opendir(carpeta) : NULL;
	struct dirent *e;
	size_t caben = 0;
	char ruta[RUTA];

	*lista = NULL;
	*n = 0;
	while (d && *n < EE_CIV_PROPIAS_MAX && (e = readdir(d)) != NULL) {
		ee_civ_propia *p;

		if (!fichero_valido(e->d_name))
			continue;
		if (*n == caben) {
			caben = caben ? 2 * caben : 16;
			*lista = (ee_civ_propia *)ee_realloc(*lista, caben * sizeof **lista);
		}
		p = &(*lista)[(*n)++];
		memset(p, 0, sizeof *p);
		memcpy(p->fichero, e->d_name, strlen(e->d_name) + 1);
		snprintf(ruta, sizeof ruta, "%.*s/%s", EE_CIV_RUTA, carpeta, p->fichero);
		p->vale = lee_fichero(ruta, db, &p->civ) == 0;
		if (!p->vale) {
			memset(&p->civ, 0, sizeof p->civ);
			snprintf(p->civ.nombre, sizeof p->civ.nombre, "%s", p->fichero);
		}
	}
	if (d)
		closedir(d);
	if (*n)
		qsort(*lista, *n, sizeof **lista, por_nombre);
}

/* El nombre en ASCII y sin nada que un sistema de ficheros no admita. */
static void nombre_de_fichero(const char *nombre, char *destino, size_t n)
{
	static const char *const reservados[] = { "con", "prn", "aux", "nul", "com", "lpt" };
	size_t i = 0, k;

	for (; *nombre && i + 1 < n; nombre++) {
		unsigned char c = (unsigned char)*nombre;

		if (c == 0xf1 || c == 0xd1)
			c = c == 0xf1 ? 'n' : 'N';
		if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') &&
				c != '-' && (c != ' ' || !i))
			c = '_';
		destino[i++] = (char)c;
	}
	while (i && destino[i - 1] == ' ')
		i--;
	destino[i] = '\0';
	/* en Windows son aparatos, tambien con extension */
	for (k = 0; k < sizeof reservados / sizeof *reservados; k++) {
		size_t largo = k < 4 ? 3 : 4;
		char tres[4];

		if (i != largo)
			continue;
		memcpy(tres, destino, 3);
		tres[3] = '\0';
		if (!compara(tres, reservados[k]))
			destino[0] = '_';
	}
}

static int crea_carpeta(const char *ruta)
{
#ifdef _WIN32
	return _mkdir(ruta) == 0 || errno == EEXIST ? 0 : -1;
#else
	return mkdir(ruta, 0700) == 0 || errno == EEXIST ? 0 : -1;
#endif
}

/* Se escribe un temporal al lado y se cambia de nombre al terminar. */
static int escribe(const char *ruta, const void *datos, size_t n)
{
	char temporal[RUTA + 8];
	FILE *f;
	int bien;

	snprintf(temporal, sizeof temporal, "%s.tmp", ruta);
	f = fopen(temporal, "wb");
	if (!f)
		return -1;
	bien = fwrite(datos, 1, n, f) == n && fflush(f) == 0;
#ifdef _WIN32
	bien = bien && _commit(_fileno(f)) == 0;
	bien = fclose(f) == 0 && bien;
	bien = bien && MoveFileExA(temporal, ruta,
		MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
#else
	bien = bien && fsync(fileno(f)) == 0;
	bien = fclose(f) == 0 && bien;
	bien = bien && rename(temporal, ruta) == 0;
#endif
	if (!bien)
		(void)remove(temporal);
	return bien ? 0 : -1;
}

int ee_civ_jugable(const ee_civ_db *db, const ee_civ *civ)
{
	return !civ->n_desconocidos && ee_civ_gastado(db, civ) <= EE_CIV_PRESUPUESTO;
}

int ee_civ_propias_guarda(const char *carpeta, const ee_civ_db *db, const ee_civ *civ,
		char fichero[EE_CIV_FICHERO], char *error, size_t n_error)
{
	unsigned char datos[EE_CIV_FICHERO_MAX];
	char base[48], nuevo[EE_CIV_FICHERO] = "", ruta[RUTA], antes[RUTA];
	ee_civ_propia *lista;
	size_t n, i, largo;
	int repetido = 0, k;

	if (!carpeta || !carpeta[0] || strlen(carpeta) >= EE_CIV_RUTA)
		return falla(error, n_error, "no hay carpeta donde guardar");
	if (strspn(civ->nombre, " ") == strlen(civ->nombre))
		return falla(error, n_error, "ponle un nombre");
	if (ee_civ_buscar(db, civ->nombre))
		return falla(error, n_error, "ese nombre ya es de una del juego");
	if (ee_civ_gastado(db, civ) > EE_CIV_PRESUPUESTO)
		return falla(error, n_error, "gasta mas puntos de los que hay");
	largo = ee_civ_escribir(db, civ, datos, sizeof datos);
	if (!largo || (fichero[0] && !fichero_valido(fichero)))
		return falla(error, n_error, "no se puede guardar");
	ee_civ_propias_lista(carpeta, db, &lista, &n);
	for (i = 0; i < n; i++)
		repetido |= lista[i].vale && strcmp(lista[i].fichero, fichero) != 0 &&
			!compara(lista[i].civ.nombre, civ->nombre);
	free(lista);
	if (repetido)
		return falla(error, n_error, "ya tienes otra con ese nombre");
	if (n >= EE_CIV_PROPIAS_MAX && !fichero[0])
		return falla(error, n_error, "hay demasiadas: borra alguna");
	if (crea_carpeta(carpeta) != 0)
		return falla(error, n_error, "no se puede crear la carpeta");
	nombre_de_fichero(civ->nombre, base, sizeof base);
	for (k = 1; k < 1000; k++) {
		if (k == 1)
			snprintf(nuevo, sizeof nuevo, "%s" EXTENSION, base);
		else
			snprintf(nuevo, sizeof nuevo, "%s-%d" EXTENSION, base, k);
		snprintf(ruta, sizeof ruta, "%s/%s", carpeta, nuevo);
		if (!strcmp(nuevo, fichero) || !existe(ruta))
			break;
	}
	if (k == 1000 || escribe(ruta, datos, largo) != 0)
		return falla(error, n_error, "no se ha podido escribir en la carpeta");
	/* con otro nombre es otro fichero: el de antes sobra cuando el nuevo ya esta */
	if (fichero[0] && strcmp(nuevo, fichero) != 0) {
		snprintf(antes, sizeof antes, "%s/%s", carpeta, fichero);
		(void)remove(antes);
	}
	snprintf(fichero, EE_CIV_FICHERO, "%s", nuevo);
	return 0;
}

int ee_civ_propias_borra(const char *carpeta, const char *fichero)
{
	char ruta[RUTA];

	if (!carpeta || !carpeta[0] || strlen(carpeta) >= EE_CIV_RUTA || !fichero_valido(fichero))
		return -1;
	snprintf(ruta, sizeof ruta, "%s/%s", carpeta, fichero);
	return remove(ruta) == 0 ? 0 : -1;
}

int ee_civ_obtener(const ee_civ_db *db, const char *carpeta, const char *nombre, ee_civ *out)
{
	const ee_civ *c = ee_civ_buscar(db, nombre);
	ee_civ_propia *lista;
	size_t n, i;
	int rc = EE_CIV_FALTA;

	if (c) {
		*out = *c;
		return EE_CIV_DEL_JUEGO;
	}
	if (!nombre || !nombre[0])
		return rc;
	ee_civ_propias_lista(carpeta, db, &lista, &n);
	for (i = 0; i < n && rc == EE_CIV_FALTA; i++)
		if (lista[i].vale && !compara(lista[i].civ.nombre, nombre) &&
				ee_civ_jugable(db, &lista[i].civ)) {
			*out = lista[i].civ;
			rc = EE_CIV_PROPIA;
		}
	free(lista);
	return rc;
}
