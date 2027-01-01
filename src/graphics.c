/* SPDX-License-Identifier: GPL-3.0-only */
/* Lectura de dbgraphics.dat: nombre, modelo y texturas de cada grafico.
 *
 * Disposicion medida con los archivos reales (juego base y Art of Conquest):
 *
 *   +0   u32  recuento de registros
 *   ...  registros de longitud variable, en orden de ID creciente
 *
 *   Cada registro:
 *     <u32> nombre                        cadena con prefijo de longitud
 *     area: cadenas de modelo y textura   uno o varios pares, en cualquier
 *                                         orden; las de sombra empiezan por
 *                                         "textures\sha_"
 *     region: ceros y entradas de modelo o textura con prefijo (texturas de
 *             muerte y, si no esta en el area, la de sombra)
 *     campo de 100 bytes que empieza por el nombre y un NUL
 *     u32 A, u32 ID, u32 X (0 o 1)
 *
 * Entre el nombre y el area puede haber un hueco de ceros. Las cadenas usan
 * barras invertidas y los modelos no llevan extension.
 *
 * El ID es el que usa dbobjects.dat en su campo de grafico. Solo se aceptan
 * IDs menores que el recuento y estrictamente crecientes: asi un bloque
 * espurio no puede desplazar a los registros siguientes.
 */
#include "ee/graphics.h"

#include "ee/ee.h"

#include <stdlib.h>
#include <string.h>

#define EE_GRAPHICS_ENTRY "db/dbgraphics.dat"
#define EE_GRAPHICS_RAW_FIELD 100u
#define EE_GRAPHICS_MAX_STRING 120u
#define EE_GRAPHICS_MAX_JUMP 4000u
#define EE_GRAPHICS_MAX_GAP 256u

static int imprimible(const unsigned char *s, uint32_t n)
{
	uint32_t i;

	for (i = 0; i < n; i++)
		if (s[i] < 32 || s[i] >= 127)
			return 0;
	return 1;
}

static int empieza_por(const char *s, uint32_t n, const char *prefijo)
{
	size_t largo = strlen(prefijo);

	return n >= largo && memcmp(s, prefijo, largo) == 0;
}

/* Lee en `p` una cadena con prefijo de longitud que cabe antes de `limite`.
 * Devuelve 1 y rellena `texto` y `largo` si es imprimible. */
static int lee_cadena(const unsigned char *data, size_t size, size_t p, size_t limite,
		const char **texto, uint32_t *largo)
{
	uint32_t n;

	if (p + 4 > size || p + 4 > limite)
		return 0;
	n = ee_u32(data + p);
	if (n > EE_GRAPHICS_MAX_STRING || p + 4 + n > size || p + 4 + n > limite)
		return 0;
	if (n && !imprimible(data + p + 4, n))
		return 0;
	*texto = (const char *)(data + p + 4);
	*largo = n;
	return 1;
}

/* Copia una ruta del juego normalizando las barras invertidas. */
static void copia_ruta(char *destino, size_t cap, const char *origen, uint32_t n)
{
	uint32_t i;
	size_t j = 0;

	if (!cap)
		return;
	for (i = 0; i < n && j + 1 < cap; i++)
		destino[j++] = origen[i] == '\\' ? '/' : origen[i];
	destino[j] = '\0';
}

/* 1 si el ultimo componente de la ruta lleva extension. */
static int tiene_extension(const char *ruta)
{
	const char *barra = strrchr(ruta, '/');
	const char *base = barra ? barra + 1 : ruta;

	return strchr(base, '.') != NULL;
}

/* Valida la region entre el area y el campo de nombre: solo ceros y entradas
 * de modelo o textura. La ultima textura de sombra que aparezca se guarda en
 * `sombra`, que puede venir ya rellena desde el area. */
static int region_valida(const unsigned char *data, size_t size, size_t desde, size_t hasta,
		char *sombra, size_t cap, char extra[2][EE_GRAPHICS_PATH_MAX + 1])
{
	size_t p = desde;
	int n_extra = 0;

	extra[0][0] = extra[1][0] = '\0';
	while (p < hasta) {
		const char *texto;
		uint32_t largo;

		if (data[p] == 0) {
			p++;
			continue;
		}
		if (!lee_cadena(data, size, p, hasta, &texto, &largo))
			return 0;
		if (!empieza_por(texto, largo, "models\\") &&
			!empieza_por(texto, largo, "textures\\"))
			return 0;
		if (empieza_por(texto, largo, "textures\\sha_"))
			copia_ruta(sombra, cap, texto, largo);
		else if (empieza_por(texto, largo, "textures\\") && n_extra < 2)
			copia_ruta(extra[n_extra++], sizeof extra[0], texto, largo);
		p += 4 + largo;
	}
	return 1;
}

/* Busca el campo de nombre y el bloque numerico del registro. */
static int busca_bloque(const unsigned char *data, size_t size, size_t desde,
		const char *nombre, uint32_t largo, uint32_t ultimo_id, uint32_t count,
		size_t *campo, uint32_t *id, char *sombra, size_t cap,
		char extra[2][EE_GRAPHICS_PATH_MAX + 1])
{
	size_t f, tope;

	tope = desde + EE_GRAPHICS_MAX_JUMP;
	if (tope > size)
		tope = size;
	for (f = desde; f + EE_GRAPHICS_RAW_FIELD + 8 <= tope; f++) {
		uint32_t gid, x;

		if (memcmp(data + f, nombre, largo) != 0)
			continue;
		if (data[f + largo] != 0)
			continue;
		if (!region_valida(data, size, desde, f, sombra, cap, extra))
			continue;
		gid = ee_u32(data + f + EE_GRAPHICS_RAW_FIELD + 4);
		if (gid == 0 || gid >= count || gid <= ultimo_id)
			continue;
		x = ee_u32(data + f + EE_GRAPHICS_RAW_FIELD + 8);
		if (x > 1)
			continue;
		*campo = f;
		*id = gid;
		return 1;
	}
	return 0;
}

int ee_graphics_load(ee_ssa *archive, ee_graphics_db *out)
{
	const unsigned char *data;
	void *raw = NULL;
	size_t size = 0, p;
	uint32_t count, ultimo_id = 0, i;
	int index, rc = -1;

	if (!archive || !out)
		return -1;
	memset(out, 0, sizeof *out);
	index = ee_ssa_find(archive, EE_GRAPHICS_ENTRY);
	if (index < 0 || ee_ssa_read(archive, (uint32_t)index, &raw, &size) != 0)
		return -1;
	data = (const unsigned char *)raw;
	if (size < 8)
		goto done;
	count = ee_u32(data);
	if (count < 2 || count > 65536u)
		goto done;
	out->count = count;
	out->n_by_id = count;
	out->by_id = (ee_graphic *)ee_calloc(count, sizeof *out->by_id);
	for (i = 0; i < count; i++)
		out->by_id[i].id = EE_GRAPHICS_ID_INVALID;

	p = 4;
	while (p + 4 <= size) {
		const char *nombre, *modelo = NULL, *textura = NULL;
		uint32_t largo, n_modelo = 0, n_textura = 0, gid;
		size_t fin, campo, q;
		char sombra[EE_GRAPHICS_PATH_MAX + 1], extra[2][EE_GRAPHICS_PATH_MAX + 1];
		int tiene_area = 0;
		ee_graphic *grafico;

		if (!lee_cadena(data, size, p, size, &nombre, &largo)) {
			p++;
			continue;
		}
		if (largo == 0 || largo >= EE_GRAPHICS_RAW_FIELD ||
			empieza_por(nombre, largo, "models\\") ||
			empieza_por(nombre, largo, "textures\\")) {
			p += 4 + largo;
			continue;
		}
		fin = p + 4 + largo;
		/* hueco de ceros entre el nombre y el area */
		q = fin;
		while (q < size && q - fin < EE_GRAPHICS_MAX_GAP && data[q] == 0)
			q++;
		fin = q;
		sombra[0] = '\0';
		for (;;) {
			const char *cadena;
			uint32_t n;

			if (!lee_cadena(data, size, fin, size, &cadena, &n))
				break;
			if (!empieza_por(cadena, n, "models\\") &&
				!empieza_por(cadena, n, "textures\\"))
				break;
			if (empieza_por(cadena, n, "models\\")) {
				if (!modelo) {
					modelo = cadena;
					n_modelo = n;
				}
			} else if (empieza_por(cadena, n, "textures\\sha_")) {
				copia_ruta(sombra, sizeof sombra, cadena, n);
			} else if (!textura) {
				textura = cadena;
				n_textura = n;
			}
			tiene_area = 1;
			fin += 4 + n;
		}
		if (!tiene_area) {
			p += 4 + largo;
			continue;
		}
		if (!busca_bloque(data, size, fin, nombre, largo, ultimo_id, count, &campo, &gid,
				sombra, sizeof sombra, extra)) {
			p += 4 + largo;
			continue;
		}
		grafico = &out->by_id[gid];
		grafico->id = gid;
		copia_ruta(grafico->name, sizeof grafico->name, nombre, largo);
		if (modelo) {
			size_t l;

			copia_ruta(grafico->model, sizeof grafico->model, modelo, n_modelo);
			l = strlen(grafico->model);
			if (!tiene_extension(grafico->model) && l + 5 <= sizeof grafico->model)
				memcpy(grafico->model + l, ".cem", 5);
		}
		if (textura)
			copia_ruta(grafico->texture, sizeof grafico->texture, textura, n_textura);
		copia_ruta(grafico->shadow, sizeof grafico->shadow, sombra,
			(uint32_t)strlen(sombra));
		memcpy(grafico->extra, extra, sizeof grafico->extra);
		ultimo_id = gid;
		p = campo + EE_GRAPHICS_RAW_FIELD;
	}
	rc = 0;

done:
	free(raw);
	if (rc != 0)
		ee_graphics_free(out);
	return rc;
}

void ee_graphics_free(ee_graphics_db *db)
{
	if (!db)
		return;
	free(db->by_id);
	memset(db, 0, sizeof *db);
}

const ee_graphic *ee_graphics_get(const ee_graphics_db *db, uint32_t id)
{
	if (!db || !db->by_id || id >= db->n_by_id)
		return NULL;
	return db->by_id[id].id == EE_GRAPHICS_ID_INVALID ? NULL : &db->by_id[id];
}
