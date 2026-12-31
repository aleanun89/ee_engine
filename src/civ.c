/* SPDX-License-Identifier: GPL-3.0-only */
/* Lectura de las civilizaciones; disposicion en ee/civ.h. */
#include "ee/civ.h"

#include "ee/ee.h"

#include <stdlib.h>
#include <string.h>

#define FILA_CIV_BASE 416u
#define FILA_CIV_AOC 600u
#define FILA_PREDEFINIDA 120u
#define FILA_PODER 152u
#define OFF_CIV_NUMERO 4u
#define OFF_CIV_NOMBRE 8u
#define OFF_CIV_TEXTO 108u
#define OFF_CIV_ENCARECE 112u
#define OFF_CIV_CONJUNTO 116u
#define OFF_CIV_PAREJAS 120u
#define OFF_PRED_NOMBRE 8u
#define OFF_PRED_TEXTO 112u
#define OFF_PRED_EPOCAS 116u
#define OFF_PODER_NUMERO 104u
#define OFF_PODER_COSTE 108u
#define OFF_PODER_CONJUNTO 112u
#define OFF_PODER_TECNOLOGIA 116u
#define OFF_PODER_CUANTOS 120u
#define OFF_PODER_VALOR 132u
#define MAX_FILAS 1000u

static uint32_t lee_u32(const unsigned char *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
		((uint32_t)p[3] << 24);
}

/* Entre 0 y `tope`; lo que no lo sea (NaN, basura) queda en 0. */
static float lee_hasta(const unsigned char *p, float tope)
{
	uint32_t bits = lee_u32(p);
	float v;

	memcpy(&v, &bits, sizeof v);
	return v > 0.0f && v <= tope ? v : 0.0f;
}

static float lee_parte(const unsigned char *p)
{
	return lee_hasta(p, 10.0f);
}

static void copia_nombre(char *destino, const unsigned char *origen, size_t n)
{
	size_t i;

	for (i = 0; i < n && i < EE_CIV_NOMBRE_MAX && origen[i] != '\0'; i++)
		destino[i] = (char)origen[i];
	destino[i] = '\0';
}

static int minuscula(int c)
{
	return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
}

static int mismo_nombre(const char *a, const char *b)
{
	while (*a && minuscula((unsigned char)*a) == minuscula((unsigned char)*b)) {
		a++;
		b++;
	}
	return *a == '\0' && *b == '\0';
}

/* Lee una entrada db/... que sea un contador y filas fijas que la llenan exacta. */
static unsigned char *lee_tabla(ee_ssa *archivo, const char *ruta, size_t fila,
		uint32_t *filas)
{
	void *datos = NULL;
	size_t n = 0;
	int i = ee_ssa_find(archivo, ruta);
	uint32_t cuantas;

	*filas = 0;
	if (i < 0 || ee_ssa_read(archivo, (uint32_t)i, &datos, &n) != 0)
		return NULL;
	cuantas = n >= 4 ? lee_u32((const unsigned char *)datos) : 0;
	if (cuantas == 0 || cuantas > MAX_FILAS || n != 4 + (size_t)cuantas * fila) {
		free(datos);
		return NULL;
	}
	*filas = cuantas;
	return (unsigned char *)datos;
}

static int carga_categorias(ee_ssa *archivo, ee_civ_db *db)
{
	uint32_t filas, i;
	size_t fila = FILA_CIV_BASE;
	unsigned char *datos = lee_tabla(archivo, "db/dbcivilization.dat", fila, &filas);

	if (!datos) {
		fila = FILA_CIV_AOC;
		datos = lee_tabla(archivo, "db/dbcivilization.dat", fila, &filas);
	}
	if (!datos)
		return -1;
	for (i = 0; i < filas; i++) {
		const unsigned char *r = datos + 4 + (size_t)i * fila;
		ee_civ_categoria *c;
		unsigned a;

		if (lee_u32(r + OFF_CIV_NUMERO) == 0)
			continue; /* fila vacia: no cuenta en los .civ */
		if (db->n_categorias == EE_CIV_CATEGORIAS_MAX) {
			free(datos);
			return -1;
		}
		c = &db->categorias[db->n_categorias];
		copia_nombre(c->nombre, r + OFF_CIV_NOMBRE, EE_CIV_NOMBRE_MAX);
		c->texto = lee_u32(r + OFF_CIV_TEXTO);
		c->conjunto = lee_u32(r + OFF_CIV_CONJUNTO);
		c->encarece = lee_u32(r + OFF_CIV_ENCARECE) <= EE_CIV_PRESUPUESTO ?
			(int)lee_u32(r + OFF_CIV_ENCARECE) : 0;
		c->general = db->n_categorias == 0;
		for (a = 1; a < EE_CIV_ATRIBUTOS; a++) {
			const unsigned char *p = r + OFF_CIV_PAREJAS + 8u * (a - 1u);

			c->parte[a] = lee_parte(p);
			c->coste[a] = lee_parte(p + 4);
		}
		db->n_categorias++;
	}
	free(datos);
	return db->n_categorias ? 0 : -1;
}

/* Los poderes solo estan en AoC. */
static void carga_poderes(ee_ssa *archivo, ee_civ_db *db)
{
	uint32_t filas, i;
	unsigned char *datos = lee_tabla(archivo, "db/dbcivpowers.dat", FILA_PODER, &filas);

	if (!datos)
		return;
	db->poderes = (ee_civ_poder *)ee_calloc(filas, sizeof *db->poderes);
	db->n_poderes = filas;
	for (i = 0; i < filas; i++) {
		const unsigned char *r = datos + 4 + (size_t)i * FILA_PODER;

		copia_nombre(db->poderes[i].nombre, r, EE_CIV_NOMBRE_MAX);
		db->poderes[i].numero = lee_u32(r + OFF_PODER_NUMERO);
		db->poderes[i].coste = lee_parte(r + OFF_PODER_COSTE);
		db->poderes[i].conjunto = lee_u32(r + OFF_PODER_CONJUNTO);
		db->poderes[i].tecnologia = lee_u32(r + OFF_PODER_TECNOLOGIA);
		if (db->poderes[i].tecnologia == 0xffffffffu)
			db->poderes[i].tecnologia = 0;
		db->poderes[i].cuantos = lee_u32(r + OFF_PODER_CUANTOS);
		if (db->poderes[i].cuantos > EE_CIV_CUANTOS_MAX)
			db->poderes[i].cuantos = 0;
		db->poderes[i].valor = lee_hasta(r + OFF_PODER_VALOR, 1000.0f);
	}
	free(datos);
}

int ee_civ_poder_se_aplica(uint32_t numero)
{
	static const unsigned char hechos[] = { EE_CIV_PODER_ESCLAVITUD, EE_CIV_PODER_TORRE, EE_CIV_PODER_CRUZADOS,
		EE_CIV_PODER_EMISARIOS,
		EE_CIV_PODER_EXPLORACION, EE_CIV_PODER_SEGURO, EE_CIV_PODER_METALURGIA,
		EE_CIV_PODER_MINERIA, EE_CIV_PODER_CAMUFLAJE, EE_CIV_PODER_BUNDESWEHR,
		EE_CIV_PODER_FANATISMO, EE_CIV_PODER_FLECHAS, EE_CIV_PODER_SAS,
		EE_CIV_PODER_PARACAIDISTAS, EE_CIV_PODER_MERCADO,
		EE_CIV_PODER_NINJA, EE_CIV_PODER_MISILES,
		EE_CIV_PODER_OCULTACION, EE_CIV_PODER_ADAPTACION,
		EE_CIV_PODER_EXPANSION, EE_CIV_PODER_CONQUISTADORES, EE_CIV_PODER_INMEDIATA };
	size_t i;

	for (i = 0; i < sizeof hechos; i++)
		if (hechos[i] == numero)
			return 1;
	return 0;
}

const char *ee_civ_atributo_nombre(unsigned atributo)
{
	static const char *const nombres[EE_CIV_ATRIBUTOS] = {
		NULL, "ataque", "vida", "cadencia", "armadura", "alcance", "velocidad",
		"tiempo de vuelo", "dano de area", "caza y forraje", "madera", "oro", "granja",
		"piedra", "hierro", "menos tiempo de obra", "resistencia a la conversion",
		"pesca", NULL, NULL, "combate en montana", "tope de poblacion", NULL,
		"menos coste"
	};

	return atributo < EE_CIV_ATRIBUTOS ? nombres[atributo] : NULL;
}

int ee_civ_leer(const ee_civ_db *db, const void *datos, size_t n, ee_civ *out)
{
	const unsigned char *b = (const unsigned char *)datos;
	uint32_t largo, cuantos, i;
	size_t j;

	if (!db || !b || !out || n < 8)
		return -1;
	largo = lee_u32(b);
	if (largo > n - 8)
		return -1;
	cuantos = lee_u32(b + 4 + largo);
	if (cuantos > (n - 8 - largo) / 4 || n != 8 + (size_t)largo + (size_t)cuantos * 4)
		return -1;
	memset(out, 0, sizeof *out);
	copia_nombre(out->nombre, b + 4, largo);
	for (i = 0; i < cuantos; i++) {
		uint32_t codigo = lee_u32(b + 8 + largo + 4u * i);
		uint32_t fila = codigo >> 6, columna = codigo & 63u;
		ee_civ_bono *bono;

		if (fila == db->n_categorias && out->n_poderes < EE_CIV_PODERES_MAX &&
				!ee_civ_su_poder(out, columna)) {
			for (j = 0; j < db->n_poderes && db->poderes[j].numero != columna; j++)
				;
			if (j < db->n_poderes) {
				out->pos_poder[out->n_poderes] = out->n_bonos;
				out->poder[out->n_poderes++] = &db->poderes[j];
				continue;
			}
		}
		if (fila >= db->n_categorias || !ee_civ_atributo_nombre(columna) ||
				db->categorias[fila].parte[columna] == 0.0f ||
				ee_civ_tiene(out, fila, columna) >= 0 ||
				out->n_bonos == EE_CIV_BONOS_MAX) {
			out->n_desconocidos++;
			continue;
		}
		bono = &out->bonos[out->n_bonos++];
		bono->categoria = (unsigned char)fila;
		bono->atributo = (unsigned char)columna;
		bono->parte = db->categorias[fila].parte[columna];
		bono->coste = db->categorias[fila].coste[columna];
		out->coste += bono->coste;
	}
	return 0;
}

static size_t pon_u32(unsigned char *b, size_t i, uint32_t v)
{
	b[i] = (unsigned char)v;
	b[i + 1] = (unsigned char)(v >> 8);
	b[i + 2] = (unsigned char)(v >> 16);
	b[i + 3] = (unsigned char)(v >> 24);
	return i + 4;
}

size_t ee_civ_escribir(const ee_civ_db *db, const ee_civ *civ, void *datos, size_t n)
{
	unsigned char *b = (unsigned char *)datos;
	size_t largo = strlen(civ->nombre), i = 0;
	unsigned k, p, codigos = civ->n_bonos + civ->n_poderes;

	if (n < 8 + largo + 4u * (size_t)codigos)
		return 0;
	i = pon_u32(b, i, (uint32_t)largo);
	memcpy(b + i, civ->nombre, largo);
	i = pon_u32(b, i + largo, codigos);
	for (k = 0; k <= civ->n_bonos; k++) {
		for (p = 0; p < civ->n_poderes; p++)
			if (k == civ->pos_poder[p])
				i = pon_u32(b, i, db->n_categorias << 6 | civ->poder[p]->numero);
		if (k < civ->n_bonos)
			i = pon_u32(b, i, (uint32_t)civ->bonos[k].categoria << 6 | civ->bonos[k].atributo);
	}
	return i;
}

/* --------------------------------------------------------- constructor */

int ee_civ_puntos(float coste)
{
	return (int)(coste * 100.0f + 0.5f);
}

int ee_civ_coste_bono(const ee_civ_db *db, const ee_civ *civ, unsigned i)
{
	unsigned k, antes = 0;

	if (i >= civ->n_bonos)
		return 0;
	for (k = 0; k < i; k++)
		antes += civ->bonos[k].categoria == civ->bonos[i].categoria;
	return ee_civ_puntos(civ->bonos[i].coste) +
		(int)antes * db->categorias[civ->bonos[i].categoria].encarece;
}

int ee_civ_gastado_en(const ee_civ_db *db, const ee_civ *civ, unsigned categoria)
{
	unsigned i;
	int total = 0;

	for (i = 0; i < civ->n_bonos; i++)
		if (civ->bonos[i].categoria == categoria)
			total += ee_civ_coste_bono(db, civ, i);
	return total;
}

int ee_civ_gastado(const ee_civ_db *db, const ee_civ *civ)
{
	unsigned i;
	int total = 0;

	for (i = 0; i < civ->n_poderes; i++)
		total += ee_civ_puntos(civ->poder[i]->coste);
	for (i = 0; i < civ->n_bonos; i++)
		total += ee_civ_coste_bono(db, civ, i);
	return total;
}

int ee_civ_precio(const ee_civ_db *db, const ee_civ *civ, unsigned categoria, unsigned atributo)
{
	const ee_civ_categoria *c;
	unsigned i, tiene = 0;

	if (categoria >= db->n_categorias || !ee_civ_atributo_nombre(atributo))
		return -1;
	c = &db->categorias[categoria];
	if (c->parte[atributo] == 0.0f)
		return -1;
	for (i = 0; i < civ->n_bonos; i++)
		tiene += civ->bonos[i].categoria == categoria;
	return ee_civ_puntos(c->coste[atributo]) + (int)tiene * c->encarece;
}

int ee_civ_tiene(const ee_civ *civ, unsigned categoria, unsigned atributo)
{
	unsigned i;

	for (i = 0; i < civ->n_bonos; i++)
		if (civ->bonos[i].categoria == categoria && civ->bonos[i].atributo == atributo)
			return (int)i;
	return -1;
}

int ee_civ_pon(const ee_civ_db *db, ee_civ *civ, unsigned categoria, unsigned atributo)
{
	int precio = ee_civ_precio(db, civ, categoria, atributo);
	ee_civ_bono *b;
	unsigned k;

	if (precio < 0 || ee_civ_tiene(civ, categoria, atributo) >= 0 ||
			civ->n_bonos == EE_CIV_BONOS_MAX)
		return EE_CIV_NO_HAY;
	if (ee_civ_gastado(db, civ) + precio > EE_CIV_PRESUPUESTO)
		return EE_CIV_SIN_PUNTOS;
	/* los poderes se quedan los ultimos, como en casi todas las del juego */
	for (k = 0; k < civ->n_poderes; k++)
		civ->pos_poder[k] += civ->pos_poder[k] == civ->n_bonos;
	b = &civ->bonos[civ->n_bonos++];
	b->categoria = (unsigned char)categoria;
	b->atributo = (unsigned char)atributo;
	b->parte = db->categorias[categoria].parte[atributo];
	b->coste = db->categorias[categoria].coste[atributo];
	civ->coste += b->coste;
	return EE_CIV_BIEN;
}

void ee_civ_quita(ee_civ *civ, unsigned categoria, unsigned atributo)
{
	int i = ee_civ_tiene(civ, categoria, atributo);
	unsigned k;

	if (i < 0)
		return;
	civ->n_bonos--;
	memmove(&civ->bonos[i], &civ->bonos[i + 1],
		(civ->n_bonos - (unsigned)i) * sizeof civ->bonos[0]);
	for (k = 0; k < civ->n_poderes; k++)
		civ->pos_poder[k] -= civ->pos_poder[k] > (unsigned)i;
	/* se vuelve a sumar: restando quedarian restos de redondeo */
	civ->coste = 0.0f;
	for (k = 0; k < civ->n_bonos; k++)
		civ->coste += civ->bonos[k].coste;
}

const ee_civ_poder *ee_civ_su_poder(const ee_civ *civ, uint32_t numero)
{
	unsigned k;

	for (k = 0; k < civ->n_poderes; k++)
		if (civ->poder[k]->numero == numero)
			return civ->poder[k];
	return NULL;
}

int ee_civ_pon_poder(const ee_civ_db *db, ee_civ *civ, size_t i)
{
	if (i >= db->n_poderes || ee_civ_su_poder(civ, db->poderes[i].numero))
		return EE_CIV_NO_HAY;
	if (civ->n_poderes == EE_CIV_PODERES_MAX)
		return EE_CIV_SIN_HUECO;
	if (ee_civ_gastado(db, civ) + ee_civ_puntos(db->poderes[i].coste) > EE_CIV_PRESUPUESTO)
		return EE_CIV_SIN_PUNTOS;
	civ->pos_poder[civ->n_poderes] = civ->n_bonos;
	civ->poder[civ->n_poderes++] = &db->poderes[i];
	return EE_CIV_BIEN;
}

void ee_civ_quita_poder(ee_civ *civ, uint32_t numero)
{
	unsigned k;

	for (k = 0; k < civ->n_poderes && civ->poder[k]->numero != numero; k++)
		;
	if (k == civ->n_poderes)
		return;
	for (civ->n_poderes--; k < civ->n_poderes; k++) {
		civ->poder[k] = civ->poder[k + 1];
		civ->pos_poder[k] = civ->pos_poder[k + 1];
	}
	civ->poder[k] = NULL;
	civ->pos_poder[k] = 0;
}

static int es_civ(const char *ruta)
{
	size_t n = strlen(ruta);
	const char *prefijo = "civilizations/";
	size_t k;

	for (k = 0; prefijo[k]; k++)
		if (minuscula((unsigned char)ruta[k]) != prefijo[k])
			return 0;
	return n > k + 4 && mismo_nombre(ruta + n - 4, ".civ");
}

static int carga_civs(ee_ssa *archivo, ee_civ_db *db)
{
	ee_civ *sueltas, *ordenadas;
	unsigned char *usada, *pred;
	uint32_t i, filas = 0;
	size_t total = 0, n = 0, k;

	for (i = 0; i < archivo->n_entries; i++)
		total += es_civ(archivo->entries[i].path) != 0;
	if (total == 0)
		return -1;
	sueltas = (ee_civ *)ee_calloc(total, sizeof *sueltas);
	for (i = 0; i < archivo->n_entries; i++) {
		void *datos = NULL;
		size_t tam = 0;

		if (!es_civ(archivo->entries[i].path) ||
				ee_ssa_read(archivo, i, &datos, &tam) != 0)
			continue;
		if (ee_civ_leer(db, datos, tam, &sueltas[n]) == 0)
			n++;
		free(datos);
	}
	ordenadas = (ee_civ *)ee_calloc(total, sizeof *ordenadas);
	usada = (unsigned char *)ee_calloc(total, 1);
	pred = lee_tabla(archivo, "db/dbpremadecivs.dat", FILA_PREDEFINIDA, &filas);
	for (i = 0; pred && i < filas; i++) {
		const unsigned char *r = pred + 4 + (size_t)i * FILA_PREDEFINIDA;
		char nombre[EE_CIV_NOMBRE_MAX + 1];

		copia_nombre(nombre, r + OFF_PRED_NOMBRE, EE_CIV_NOMBRE_MAX);
		for (k = 0; k < n; k++)
			if (!usada[k] && mismo_nombre(sueltas[k].nombre, nombre)) {
				ee_civ *c = &ordenadas[db->n_civs++];

				*c = sueltas[k];
				c->texto_nombre = lee_u32(r + OFF_PRED_TEXTO);
				c->texto_epocas = lee_u32(r + OFF_PRED_EPOCAS);
				usada[k] = 1;
				break;
			}
	}
	for (k = 0; k < n; k++)
		if (!usada[k])
			ordenadas[db->n_civs++] = sueltas[k];
	db->civs = ordenadas;
	free(pred);
	free(usada);
	free(sueltas);
	return db->n_civs ? 0 : -1;
}

int ee_civ_load(ee_ssa *archivo, ee_civ_db *db)
{
	if (!archivo || !db)
		return -1;
	memset(db, 0, sizeof *db);
	if (carga_categorias(archivo, db) != 0) {
		ee_civ_free(db);
		return -1;
	}
	carga_poderes(archivo, db);
	if (carga_civs(archivo, db) != 0) {
		ee_civ_free(db);
		return -1;
	}
	return 0;
}

void ee_civ_free(ee_civ_db *db)
{
	if (!db)
		return;
	free(db->poderes);
	free(db->civs);
	memset(db, 0, sizeof *db);
}

const ee_civ *ee_civ_buscar(const ee_civ_db *db, const char *nombre)
{
	size_t i;

	for (i = 0; db && nombre && i < db->n_civs; i++)
		if (mismo_nombre(db->civs[i].nombre, nombre))
			return &db->civs[i];
	return NULL;
}

void ee_civ_suma_objeto(const ee_civ_db *db, const ee_civ *civ,
		const ee_economy_db *economia, uint32_t objeto, ee_civ_suma *out)
{
	const ee_economy_object *o = economia ? ee_economy_get(economia, objeto) : NULL;
	unsigned i;

	if (!out)
		return;
	memset(out, 0, sizeof *out);
	for (i = 0; db && civ && o && i < civ->n_bonos; i++) {
		const ee_civ_bono *b = &civ->bonos[i];
		const ee_civ_categoria *c = &db->categorias[b->categoria];

		if (!c->general && ee_economy_in_set(economia, c->conjunto, o))
			out->parte[b->atributo] += b->parte;
	}
}

void ee_civ_suma_jugador(const ee_civ_db *db, const ee_civ *civ, ee_civ_suma *out)
{
	unsigned i;

	if (!out)
		return;
	memset(out, 0, sizeof *out);
	for (i = 0; db && civ && i < civ->n_bonos; i++)
		if (db->categorias[civ->bonos[i].categoria].general)
			out->parte[civ->bonos[i].atributo] += civ->bonos[i].parte;
}
