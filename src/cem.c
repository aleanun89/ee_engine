/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: modelos .cem (formato SSMF). */
#include "ee/cem.h"
#include "ee/ee.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CEM_HEADER_FIXED 0x28
#define CEM_CHILDREN 0x1c
#define CEM3_CHILDREN 0x24 /* en la version 3 */
#define CEM_MAX_DEPTH 16
#define CEM_VERT_STRIDE 32
#define CEM_MAX_COUNT 4000000u
#define CEM_MAX_NAME 256u
#define CEM_MAX_POINTS 256u
/* Detras de los vertices de cada fotograma: matriz 4x4 y caja min/max. */
#define CEM_FRAME_TAIL 88

static float rd_f32(const unsigned char *p)
{
	float f;
	memcpy(&f, p, 4);
	return f;
}

static int sane_float(float v)
{
	return v == v && fabsf(v) < 1.0e5f;
}

/* Siguiente bloque SSMF a partir de `from`. */
static int find_chunk(const unsigned char *p, size_t size, size_t from, size_t *off_out)
{
	size_t i;

	for (i = from; i + CEM_HEADER_FIXED + 4 <= size; i++) {
		uint32_t ver, nlen1, name_off;

		if (memcmp(p + i, "SSMF", 4) != 0)
			continue;
		ver = ee_u32(p + i + 4);
		if (ver == EE_CEM_VERSION_2) {
			nlen1 = ee_u32(p + i + 0x24);
			name_off = CEM_HEADER_FIXED;
		} else if (ver == EE_CEM_VERSION_3) {
			nlen1 = ee_u32(p + i + 0x28);
			name_off = CEM_HEADER_FIXED + 4;
		} else {
			continue;
		}
		if (nlen1 < 1 || nlen1 > CEM_MAX_NAME)
			continue;
		if (i + name_off + nlen1 > size)
			continue;
		*off_out = i;
		return 0;
	}
	return -1;
}

/* Lee un registro de vertice y normaliza su normal. */
static void copia_vertice(ee_cem_vertex *v, const unsigned char *r)
{
	int k;
	float nl;

	for (k = 0; k < EE_CEM_FLOATS; k++)
		v->f[k] = rd_f32(r + k * 4);
	/* algunos modelos guardan la normal sin normalizar */
	nl = sqrtf(v->f[3] * v->f[3] + v->f[4] * v->f[4] + v->f[5] * v->f[5]);
	if (nl > 1.0e-6f) {
		v->f[3] /= nl;
		v->f[4] /= nl;
		v->f[5] /= nl;
	}
}

static void copy_name(char *dst, const unsigned char *src, size_t len)
{
	size_t n = len;

	if (n > EE_CEM_NAME_MAX - 1)
		n = EE_CEM_NAME_MAX - 1;
	memcpy(dst, src, n);
	dst[n] = '\0';
}

/* Cadena con longitud: u32 con los caracteres mas el 0 final, y los caracteres.
 * Avanza `o`. En `out` (que puede ser NULL) queda recortada a su tamano. */
static int rd_str(const unsigned char *p, size_t *o, size_t end, char *out)
{
	uint32_t ln;

	if (*o > end || end - *o < 4)
		return -1;
	ln = ee_u32(p + *o);
	if (ln > CEM_MAX_NAME || ln > end - *o - 4)
		return -1;
	if (ln > 0 && p[*o + 4 + ln - 1] != 0)
		return -1;
	if (out)
		copy_name(out, p + *o + 4, ln > 0 ? ln - 1 : 0);
	*o += 4 + (size_t)ln;
	return 0;
}

static void apunta_nombre(ee_cem *out, const char *nombre)
{
	if (nombre[0] && out->n_names < EE_CEM_MAX_NAMES)
		memcpy(out->names[out->n_names++], nombre, EE_CEM_NAME_MAX);
}

/* Lee los materiales que van detras de los grupos de indices. Avanza `o`. */
static int lee_materiales(const unsigned char *p, size_t *o, size_t end, ee_cem *out)
{
	uint32_t l;
	int m, k;

	for (m = 0; m < out->n_materials; m++) {
		ee_cem_material *mt = &out->materials[m];
		uint32_t base, n_verts;

		if (rd_str(p, o, end, mt->name) != 0)
			return -1;
		if (end - *o < 4 + (size_t)out->n_lods * 8 + 8)
			return -1;
		mt->id = ee_u32(p + *o);
		*o += 4;
		mt->player_color = strcmp(mt->name, "player color") == 0;
		for (l = 0; l < out->n_lods; l++) {
			uint32_t first = ee_u32(p + *o), n = ee_u32(p + *o + 4);

			if (first > out->lod_tris[l] || n > out->lod_tris[l] - first)
				return -1;
			/* un nivel sin triangulos no dice donde empieza */
			mt->lod_first[l] = n ? first : 0;
			mt->lod_main[l] = mt->player_color ? 0 : n;
			mt->lod_extra[l] = mt->player_color ? n : 0;
			*o += 8;
		}
		base = ee_u32(p + *o);
		n_verts = ee_u32(p + *o + 4);
		*o += 8;
		if (base > out->n_verts || n_verts > out->n_verts - base)
			return -1;
		mt->main_base = mt->extra_base = base;
		mt->main_verts = mt->player_color ? 0 : n_verts;
		mt->extra_verts = mt->player_color ? n_verts : 0;
		if (rd_str(p, o, end, mt->tex) != 0)
			return -1;
	}
	/* los tramos de cada nivel cubren el grupo entero y no se pisan */
	for (l = 0; l < out->n_lods; l++) {
		uint32_t total = 0;

		for (m = 0; m < out->n_materials; m++) {
			const ee_cem_material *a = &out->materials[m];
			uint32_t na = a->lod_main[l] + a->lod_extra[l];

			total += na;
			for (k = 0; k < m; k++) {
				const ee_cem_material *b = &out->materials[k];
				uint32_t nb = b->lod_main[l] + b->lod_extra[l];

				if (na && nb && a->lod_first[l] < b->lod_first[l] + nb &&
					b->lod_first[l] < a->lod_first[l] + na)
					return -1;
			}
		}
		if (total != out->lod_tris[l])
			return -1;
	}
	return 0;
}

/* Copia los indices, que vienen relativos a la base de su material, y los deja
 * en terminos absolutos. `grupos` apunta al primer grupo. */
static int lee_indices(const unsigned char *grupos, ee_cem *out)
{
	const unsigned char *g = grupos;
	uint32_t l, k;
	int m;

	for (l = 0; l < out->n_lods; l++) {
		for (m = 0; m < out->n_materials; m++) {
			const ee_cem_material *mt = &out->materials[m];
			uint32_t n = mt->lod_main[l] + mt->lod_extra[l];
			uint32_t n_verts = mt->main_verts + mt->extra_verts;

			for (k = mt->lod_first[l] * 3; k < (mt->lod_first[l] + n) * 3; k++) {
				uint32_t v = ee_u32(g + 4 + (size_t)k * 4);

				if (v >= n_verts)
					return -1;
				out->indices[out->lod_index[l] + k] = v + mt->main_base;
			}
		}
		g += 4 + (size_t)out->lod_tris[l] * 12;
	}
	return 0;
}

/* Copia los vertices y la matriz de todos los fotogramas. `paso` es lo que
 * ocupa cada uno. */
static int lee_fotogramas(const unsigned char *p, size_t paso, ee_cem *out)
{
	uint32_t i;
	int f, k;

	for (f = 0; f < out->n_frames; f++) {
		const unsigned char *bloque = p + (size_t)f * paso + 4;
		const unsigned char *cola = p + (size_t)(f + 1) * paso - CEM_FRAME_TAIL;

		/* las tres primeras filas; la cuarta es siempre 0 0 0 1 */
		for (k = 0; k < EE_CEM_MATRIX; k++) {
			float v = rd_f32(cola + k * 4);

			if (!sane_float(v))
				return -1;
			out->matrices[f * EE_CEM_MATRIX + k] = v;
		}
		for (i = 0; i < out->n_verts; i++) {
			ee_cem_vertex *v = &out->frames[(size_t)f * out->n_verts + i];

			copia_vertice(v, bloque + (size_t)i * CEM_VERT_STRIDE);
			for (k = 0; k < 6; k++)
				if (!sane_float(v->f[k]))
					return -1;
			/* bld_market_10 trae UV que no son numeros en cuatro vertices */
			for (; k < EE_CEM_FLOATS; k++)
				if (!sane_float(v->f[k]))
					v->f[k] = 0.0f;
		}
	}
	return 0;
}

/* Todo lo que va detras del nombre del nodo. -1 si no cumple el formato. */
static int lee_malla(const unsigned char *p, size_t o, size_t end, ee_cem *out,
		uint32_t n_points)
{
	size_t grupos, paso, total = 0;
	uint32_t l, i;
	int m;

	if (end - o < 12)
		return -1;
	out->center[0] = rd_f32(p + o);
	out->center[1] = rd_f32(p + o + 4);
	out->center[2] = rd_f32(p + o + 8);
	o += 12;
	grupos = o;
	for (l = 0; l < out->n_lods; l++) {
		uint32_t n;

		if (end - o < 4)
			return -1;
		n = ee_u32(p + o);
		if (n > out->n_tris || (size_t)n > (end - o - 4) / 12)
			return -1;
		out->lod_tris[l] = out->lod_main[l] = n;
		total += (size_t)n * 3;
		o += 4 + (size_t)n * 12;
	}
	if (lee_materiales(p, &o, end, out) != 0)
		return -1;
	for (m = 0; m < out->n_materials; m++) {
		if (!out->tex[0])
			memcpy(out->tex, out->materials[m].tex, sizeof out->tex);
		apunta_nombre(out, out->materials[m].tex);
	}
	for (m = 0; m < out->n_materials; m++)
		apunta_nombre(out, out->materials[m].name);
	for (i = 0; i < n_points; i++) {
		char nombre[EE_CEM_NAME_MAX];

		if (rd_str(p, &o, end, nombre) != 0)
			return -1;
		apunta_nombre(out, nombre);
	}

	/* fotogramas: radio, vertices, un punto (3 f32) por anclaje, matriz y caja */
	if (out->n_verts > end / CEM_VERT_STRIDE)
		return -1;
	paso = 4 + (size_t)out->n_verts * CEM_VERT_STRIDE + (size_t)n_points * 12 +
		CEM_FRAME_TAIL;
	if (paso > end - o || (size_t)out->n_frames > (end - o) / paso)
		return -1;
	out->radius = rd_f32(p + o);
	if (!sane_float(out->radius))
		return -1;

	out->lod_index = (uint32_t *)ee_calloc(EE_CEM_MAX_LODS, sizeof *out->lod_index);
	for (l = 1; l < out->n_lods; l++)
		out->lod_index[l] = out->lod_index[l - 1] + out->lod_tris[l - 1] * 3;
	out->n_indices = (uint32_t)total;
	out->indices = (uint32_t *)ee_malloc((total ? total : 1) * sizeof *out->indices);
	out->frames = (ee_cem_vertex *)ee_malloc((size_t)out->n_frames * out->n_verts *
		sizeof *out->frames);
	out->verts = out->frames;
	out->matrices = (float *)ee_malloc((size_t)out->n_frames * EE_CEM_MATRIX *
		sizeof *out->matrices);
	if (lee_indices(p + grupos, out) != 0 || lee_fotogramas(p + o, paso, out) != 0)
		return -1;
	out->has_mesh = 1;
	return 0;
}

/* Deja el nodo sin malla, pero con lo que dice su cabecera. */
static void quita_malla(ee_cem *out)
{
	free(out->indices);
	free(out->lod_index);
	free(out->frames);
	free(out->matrices);
	out->matrices = NULL;
	out->indices = NULL;
	out->lod_index = NULL;
	out->frames = out->verts = NULL;
	out->n_indices = 0;
	out->n_lods = 0;
	out->n_materials = 0;
	out->n_frames = 0;
	out->has_mesh = 0;
}

/* ---------------------------------------------------------------- version 3 */

/* Lo que ocupa la esquina de un triangulo: su numero, u v, cinco unos y dos valores mas. */
#define CEM3_ESQUINA 40
/* Detras de las esquinas distintas, la posicion de cada una y un f32. */
#define CEM3_PAR 8

/* Un bloque de version 3 a medio leer; los punteros van al fichero. */
typedef struct {
	uint32_t n_mat, n_pos, n_tris, n_grupos, n_esq, n_puntos;
	const unsigned char *corner, *pares, *cuadros;
	size_t paso;          /* lo que ocupa cada fotograma */
	unsigned char *color; /* por triangulo: 1 si es de color de jugador */
	uint32_t *pos;        /* por esquina distinta, su posicion */
	uint32_t *esquina;    /* por vertice de salida, su esquina distinta */
	float *uv;            /* por vertice de salida */
} cem3;

/* Lista de triangulos: u32 cuantos y sus numeros. Avanza `o`. NULL si no cabe. */
static const unsigned char *lee_lista(const unsigned char *p, size_t *o, size_t end,
		uint32_t n_tris, uint32_t *n)
{
	const unsigned char *lista;
	uint32_t i;

	if (end - *o < 4)
		return NULL;
	*n = ee_u32(p + *o);
	if (*n > n_tris || (size_t)*n > (end - *o - 4) / 4)
		return NULL;
	lista = p + *o + 4;
	for (i = 0; i < *n; i++)
		if (ee_u32(lista + (size_t)i * 4) >= n_tris)
			return NULL;
	*o += 4 + (size_t)*n * 4;
	return lista;
}

/* Vertice de salida de la esquina `k` entre los que hay desde `base`; lo anade si es nuevo. */
static uint32_t pon_esquina(cem3 *c, uint32_t k, uint32_t base, uint32_t *n)
{
	const unsigned char *r = c->corner + (size_t)k * CEM3_ESQUINA;
	uint32_t cual = ee_u32(r), i;
	float u = rd_f32(r + 4), v = rd_f32(r + 8);

	if (!sane_float(u))
		u = 0.0f;
	if (!sane_float(v))
		v = 0.0f;
	for (i = base; i < *n; i++)
		if (c->esquina[i] == cual && c->uv[i * 2] == u && c->uv[i * 2 + 1] == v)
			return i;
	c->esquina[*n] = cual;
	c->uv[*n * 2] = u;
	c->uv[*n * 2 + 1] = v;
	return (*n)++;
}

/* Anade al nodo los triangulos de la lista que son (o no) de color de jugador. */
static void pon_material(cem3 *c, ee_cem *out, const unsigned char *lista, uint32_t n,
		const char *textura, uint32_t imagen, int color, uint32_t *n_verts)
{
	ee_cem_material *mt = &out->materials[out->n_materials];
	uint32_t base = *n_verts, primero = out->n_indices / 3, i, k, cuantos;

	for (i = 0; i < n; i++) {
		uint32_t t = ee_u32(lista + (size_t)i * 4);

		if (c->color[t] != color || out->n_indices >= c->n_tris * 3)
			continue;
		for (k = 0; k < 3; k++)
			out->indices[out->n_indices++] = pon_esquina(c, t * 3 + k, base, n_verts);
	}
	cuantos = out->n_indices / 3 - primero;
	if (!cuantos)
		return;
	out->n_materials++;
	copy_name(mt->name, (const unsigned char *)(color ? "player color" : ""), color ? 12 : 0);
	memcpy(mt->tex, textura, strlen(textura) + 1);
	/* el numero de imagen es el orden del material: en bld_towncenter_10, el unico con dos, la
	 * letra de los nombres va al reves, como en bld_capital_10 */
	mt->id = imagen;
	mt->player_color = color;
	mt->main_base = mt->extra_base = base;
	mt->main_verts = color ? 0 : *n_verts - base;
	mt->extra_verts = color ? *n_verts - base : 0;
	mt->lod_first[0] = primero;
	mt->lod_main[0] = color ? 0 : cuantos;
	mt->lod_extra[0] = color ? cuantos : 0;
}

/* Vertices y matriz de cada fotograma. Las normales vienen en dos bytes por esquina que no
 * se sabe leer: se sacan de la malla, juntando los triangulos que comparten la esquina. */
static int lee_fotogramas3(const cem3 *c, ee_cem *out)
{
	float *normal = (float *)ee_malloc((size_t)c->n_esq * 3 * sizeof *normal);
	uint32_t i, j, k;
	int f, rc = 0;

	for (f = 0; f < out->n_frames && rc == 0; f++) {
		const unsigned char *b = c->cuadros + (size_t)f * c->paso + 4;
		const unsigned char *cola = b + c->paso - 4 - CEM_FRAME_TAIL;
		ee_cem_vertex *v = out->frames + (size_t)f * out->n_verts;

		for (i = 0; i < c->n_pos * 3; i++)
			if (!sane_float(rd_f32(b + (size_t)i * 4)))
				rc = -1;
		for (i = 0; i < EE_CEM_MATRIX; i++) {
			float x = rd_f32(cola + i * 4);

			if (!sane_float(x))
				rc = -1;
			out->matrices[(size_t)f * EE_CEM_MATRIX + i] = x;
		}
		if (rc != 0)
			break;
		for (i = 0; i < c->n_esq * 3; i++)
			normal[i] = 0.0f;
		for (i = 0; i < c->n_tris; i++) {
			float q[3][3], n[3];
			uint32_t e[3];

			for (j = 0; j < 3; j++) {
				e[j] = ee_u32(c->corner + (size_t)(i * 3 + j) * CEM3_ESQUINA);
				for (k = 0; k < 3; k++)
					q[j][k] = rd_f32(b + ((size_t)c->pos[e[j]] * 3 + k) * 4);
			}
			for (j = 1; j < 3; j++)
				for (k = 0; k < 3; k++)
					q[j][k] -= q[0][k];
			n[0] = q[1][1] * q[2][2] - q[1][2] * q[2][1];
			n[1] = q[1][2] * q[2][0] - q[1][0] * q[2][2];
			n[2] = q[1][0] * q[2][1] - q[1][1] * q[2][0];
			for (j = 0; j < 3; j++)
				for (k = 0; k < 3; k++)
					normal[(size_t)e[j] * 3 + k] += n[k];
		}
		for (i = 0; i < out->n_verts; i++) {
			const float *n = normal + (size_t)c->esquina[i] * 3;
			float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);

			for (k = 0; k < 3; k++) {
				v[i].f[k] = rd_f32(b + ((size_t)c->pos[c->esquina[i]] * 3 + k) * 4);
				v[i].f[3 + k] = l > 1.0e-12f ? n[k] / l : k == 2 ? 1.0f : 0.0f;
			}
			v[i].f[6] = c->uv[i * 2];
			v[i].f[7] = c->uv[i * 2 + 1];
		}
	}
	free(normal);
	return rc;
}

/* Lo que va detras del centro. -1 si no cumple el formato. */
static int lee_malla3(const unsigned char *p, size_t o, size_t end, cem3 *c, ee_cem *out)
{
	const unsigned char *lista[EE_CEM_MAX_MATERIALS / 2];
	uint32_t n_lista[EE_CEM_MAX_MATERIALS / 2], i, k, n, total = 0, n_verts = 0;
	char textura[EE_CEM_MAX_MATERIALS / 2][EE_CEM_NAME_MAX], nombre[EE_CEM_NAME_MAX];
	size_t nombres;

	/* un byte y un u32 por posicion, que no se sabe que son: parecen del nivel de detalle */
	if (end - o < 1 || c->n_pos > (end - o - 1) / 4)
		return -1;
	o += 1 + (size_t)c->n_pos * 4;
	if (c->n_tris > (end - o) / (3 * CEM3_ESQUINA))
		return -1;
	c->corner = p + o;
	for (i = 0; i < c->n_tris * 3; i++)
		if (ee_u32(c->corner + (size_t)i * CEM3_ESQUINA) >= c->n_esq)
			return -1;
	o += (size_t)c->n_tris * 3 * CEM3_ESQUINA;
	c->color = (unsigned char *)ee_calloc(c->n_tris, 1);
	for (i = 0; i < c->n_grupos; i++) {
		const unsigned char *t;

		if (rd_str(p, &o, end, nombre) != 0 || !(t = lee_lista(p, &o, end, c->n_tris, &n)))
			return -1;
		for (k = 0; k < n && !strcmp(nombre, "player color"); k++)
			c->color[ee_u32(t + (size_t)k * 4)] = 1;
	}
	for (i = 0; i < c->n_mat; i++) {
		textura[i][0] = '\0';
		if (!(lista[i] = lee_lista(p, &o, end, c->n_tris, &n_lista[i])) || end - o < 1)
			return -1;
		total += n_lista[i];
		if (!p[o++])
			continue; /* sin textura */
		if (rd_str(p, &o, end, textura[i]) != 0 || end - o < 4)
			return -1;
		o += 4; /* siempre 2 */
	}
	if (total != c->n_tris || c->n_esq > (end - o) / CEM3_PAR)
		return -1;
	c->pos = (uint32_t *)ee_malloc((size_t)c->n_esq * sizeof *c->pos);
	for (i = 0; i < c->n_esq; i++)
		if ((c->pos[i] = ee_u32(p + o + (size_t)i * CEM3_PAR)) >= c->n_pos)
			return -1;
	o += (size_t)c->n_esq * CEM3_PAR;

	out->indices = (uint32_t *)ee_calloc((size_t)c->n_tris * 3, sizeof *out->indices);
	out->lod_index = (uint32_t *)ee_calloc(EE_CEM_MAX_LODS, sizeof *out->lod_index);
	c->esquina = (uint32_t *)ee_malloc((size_t)c->n_tris * 3 * sizeof *c->esquina);
	c->uv = (float *)ee_malloc((size_t)c->n_tris * 6 * sizeof *c->uv);
	for (i = 0; i < c->n_mat; i++) {
		pon_material(c, out, lista[i], n_lista[i], textura[i], i, 0, &n_verts);
		pon_material(c, out, lista[i], n_lista[i], textura[i], i, 1, &n_verts);
		if (!out->tex[0])
			memcpy(out->tex, textura[i], sizeof out->tex);
		apunta_nombre(out, textura[i]);
	}
	if (out->n_indices != c->n_tris * 3)
		return -1; /* un triangulo en dos materiales y otro en ninguno */
	out->n_lods = 1;
	out->n_verts = n_verts;
	out->lod_tris[0] = c->n_tris;
	for (i = 0; i < (uint32_t)out->n_materials; i++)
		out->lod_main[0] += out->materials[i].lod_main[0];
	nombres = o;
	for (i = 0; i < c->n_puntos; i++) {
		if (rd_str(p, &o, end, nombre) != 0)
			return -1;
		apunta_nombre(out, nombre);
	}

	/* fotogramas: radio, posiciones, normal de cada esquina, anclajes, matriz y caja */
	c->paso = 4 + (size_t)c->n_pos * 12 + (size_t)c->n_esq * 2 + (size_t)c->n_puntos * 12 +
		CEM_FRAME_TAIL;
	if (c->paso > end - o || (size_t)out->n_frames > (end - o) / c->paso)
		return -1;
	c->cuadros = p + o;
	out->anclas = c->n_puntos;
	out->ancla_nombres = nombres;
	out->ancla_puntos = o + 4 + (size_t)c->n_pos * 12 + (size_t)c->n_esq * 2;
	out->ancla_paso = c->paso;
	out->radius = rd_f32(p + o);
	if (!sane_float(out->radius))
		return -1;
	out->frames = (ee_cem_vertex *)ee_malloc((size_t)out->n_frames * n_verts * sizeof *out->frames);
	out->verts = out->frames;
	out->matrices = (float *)ee_malloc((size_t)out->n_frames * EE_CEM_MATRIX *
		sizeof *out->matrices);
	if (lee_fotogramas3(c, out) != 0)
		return -1;
	out->has_mesh = 1;
	return 0;
}

static int lee_version3(const unsigned char *p, size_t off, size_t end, ee_cem *out)
{
	uint32_t nlen = ee_u32(p + off + CEM_HEADER_FIXED), n_frames = ee_u32(p + off + 0x08);
	size_t o = off + CEM_HEADER_FIXED + 4 + nlen;
	cem3 c;
	int k;

	memset(&c, 0, sizeof c);
	copy_name(out->name, p + off + CEM_HEADER_FIXED + 4, nlen - 1);
	c.n_mat = ee_u32(p + off + 0x0c);
	c.n_pos = ee_u32(p + off + 0x10);
	c.n_tris = out->n_tris = ee_u32(p + off + 0x14);
	c.n_grupos = ee_u32(p + off + 0x18);
	c.n_esq = ee_u32(p + off + 0x1c);
	c.n_puntos = ee_u32(p + off + 0x20);
	out->n_children = ee_u32(p + off + CEM3_CHILDREN);
	if (c.n_pos < 1 || c.n_tris < 1 || c.n_esq < 1 || c.n_pos > CEM_MAX_COUNT ||
		c.n_tris > CEM_MAX_COUNT || c.n_esq > CEM_MAX_COUNT || c.n_puntos > CEM_MAX_POINTS ||
		c.n_grupos > CEM_MAX_POINTS || c.n_mat < 1 || c.n_mat > EE_CEM_MAX_MATERIALS / 2 ||
		n_frames < 1 || n_frames > EE_CEM_MAX_FRAMES || end - o < 12)
		return 0;
	out->n_frames = (int)n_frames;
	for (k = 0; k < 3; k++)
		out->center[k] = rd_f32(p + o + (size_t)k * 4);
	if (lee_malla3(p, o + 12, end, &c, out) != 0)
		quita_malla(out);
	free(c.color);
	free(c.pos);
	free(c.esquina);
	free(c.uv);
	return 0;
}

static int parse_chunk(const unsigned char *p, size_t off, size_t end, ee_cem *out)
{
	uint32_t nlen, n_points, n_materials, n_frames, n_lods;

	memset(out, 0, sizeof *out);
	out->chunk_offset = off;
	out->version = ee_u32(p + off + 4);
	if (out->version == EE_CEM_VERSION_3)
		return lee_version3(p, off, end, out);
	/* find_chunk ya comprobo la version y que el nombre cabe */
	out->n_tris = ee_u32(p + off + 0x08);
	out->n_verts = ee_u32(p + off + 0x0c);
	n_points = ee_u32(p + off + 0x10);
	n_materials = ee_u32(p + off + 0x14);
	n_frames = ee_u32(p + off + 0x18);
	out->n_children = ee_u32(p + off + CEM_CHILDREN);
	n_lods = ee_u32(p + off + 0x20);
	nlen = ee_u32(p + off + 0x24);
	if (out->n_tris > CEM_MAX_COUNT || out->n_verts > CEM_MAX_COUNT)
		return -1;
	copy_name(out->name, p + off + CEM_HEADER_FIXED, nlen - 1);
	if (out->n_verts == 0 || out->n_tris == 0 || n_points > CEM_MAX_POINTS ||
		n_materials < 1 || n_materials > EE_CEM_MAX_MATERIALS || n_frames < 1 ||
		n_frames > EE_CEM_MAX_FRAMES || n_lods < 1 || n_lods > EE_CEM_MAX_LODS)
		return 0;
	out->n_materials = (int)n_materials;
	out->n_frames = (int)n_frames;
	out->n_lods = n_lods;
	if (lee_malla(p, off + CEM_HEADER_FIXED + nlen, end, out, n_points) != 0)
		quita_malla(out);
	return 0;
}

int ee_cem_count(const void *data, size_t size)
{
	const unsigned char *p = (const unsigned char *)data;
	size_t at = 0, off;
	int n = 0;

	if (!p)
		return 0;
	while (find_chunk(p, size, at, &off) == 0) {
		n++;
		at = off + 4;
	}
	return n;
}

/* Posicion del nodo `index` y su padre, o -1 si no tiene. Los nodos van en
 * preorden: detras de cada uno, sus hijos con toda su descendencia. */
static int busca_nodo(const unsigned char *p, size_t size, int index, size_t *off, int *padre)
{
	uint32_t faltan[CEM_MAX_DEPTH];
	int nodo[CEM_MAX_DEPTH];
	size_t at = 0;
	int i, nivel = 0;

	for (i = 0; find_chunk(p, size, at, off) == 0; i++) {
		uint32_t hijos = ee_u32(p + *off + (ee_u32(p + *off + 4) == EE_CEM_VERSION_2 ?
			CEM_CHILDREN : CEM3_CHILDREN));

		while (nivel > 0 && faltan[nivel - 1] == 0)
			nivel--;
		*padre = nivel > 0 ? nodo[nivel - 1] : -1;
		if (i == index)
			return 0;
		if (nivel > 0)
			faltan[nivel - 1]--;
		if (hijos > 0 && nivel < CEM_MAX_DEPTH) {
			faltan[nivel] = hijos;
			nodo[nivel++] = i;
		}
		at = *off + 4;
	}
	return -1;
}

static int es_identidad(const float *m)
{
	int k;

	for (k = 0; k < EE_CEM_MATRIX; k++)
		if (m[k] != (k % 5 == 0 ? 1.0f : 0.0f))
			return 0;
	return 1;
}

static void transforma(const float *m, const float *v, float w, float *out)
{
	int i;

	for (i = 0; i < 3; i++)
		out[i] = m[i * 4] * v[0] + m[i * 4 + 1] * v[1] + m[i * 4 + 2] * v[2] +
			m[i * 4 + 3] * w;
}

/* Compone las matrices del nodo con las de su padre (ya absolutas; NULL si no
 * tiene) y lleva la malla de cada fotograma al espacio del modelo. */
static void coloca_nodo(ee_cem *m, const ee_cem *padre)
{
	uint32_t i;
	int f, j, k;

	for (f = 0; f < m->n_frames; f++) {
		float *mat = m->matrices + (size_t)f * EE_CEM_MATRIX;
		ee_cem_vertex *v = m->frames + (size_t)f * m->n_verts;
		float c[3];

		if (padre && padre->has_mesh) {
			const float *a = padre->matrices +
				(size_t)(f < padre->n_frames ? f : 0) * EE_CEM_MATRIX;
			float t[EE_CEM_MATRIX];

			for (j = 0; j < 3; j++)
				for (k = 0; k < 4; k++)
					t[j * 4 + k] = a[j * 4] * mat[k] + a[j * 4 + 1] * mat[4 + k] +
						a[j * 4 + 2] * mat[8 + k] + (k == 3 ? a[j * 4 + 3] : 0.0f);
			memcpy(mat, t, sizeof t);
		}
		if (es_identidad(mat))
			continue;
		for (i = 0; i < m->n_verts; i++) {
			float pos[3], n[3], l;

			transforma(mat, v[i].f, 1.0f, pos);
			transforma(mat, v[i].f + 3, 0.0f, n);
			l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
			for (k = 0; k < 3; k++) {
				v[i].f[k] = pos[k];
				v[i].f[3 + k] = l > 1.0e-6f ? n[k] / l : n[k];
			}
		}
		if (f == 0) {
			float mayor = 0.0f;

			transforma(mat, m->center, 1.0f, c);
			memcpy(m->center, c, sizeof c);
			/* casi todas son giros; las pocas con escala cambian el radio */
			for (k = 0; k < 3; k++) {
				float l = sqrtf(mat[k] * mat[k] + mat[4 + k] * mat[4 + k] +
					mat[8 + k] * mat[8 + k]);

				if (l > mayor)
					mayor = l;
			}
			m->radius *= mayor;
		}
	}
}

static int carga_nodo(const unsigned char *p, size_t size, int index, int nivel, ee_cem *out)
{
	size_t off, next;
	int indice_padre;

	if (busca_nodo(p, size, index, &off, &indice_padre) != 0)
		return -1;
	if (find_chunk(p, size, off + 4, &next) != 0)
		next = size;
	if (parse_chunk(p, off, next, out) != 0)
		return -1;
	if (out->has_mesh) {
		ee_cem padre;
		int hay = indice_padre >= 0 && nivel < CEM_MAX_DEPTH &&
			carga_nodo(p, size, indice_padre, nivel + 1, &padre) == 0;

		coloca_nodo(out, hay ? &padre : NULL);
		if (hay)
			ee_cem_free(&padre);
	}
	return 0;
}

int ee_cem_load_chunk(const void *data, size_t size, int index, ee_cem *out)
{
	if (!data || !out || index < 0)
		return -1;
	return carga_nodo((const unsigned char *)data, size, index, 0, out);
}

int ee_cem_load(const void *data, size_t size, ee_cem *out)
{
	int n, i;
	ee_cem tmp;

	if (!data || !out)
		return -1;
	n = ee_cem_count(data, size);
	if (n <= 0)
		return -1;
	for (i = 0; i < n; i++) {
		if (ee_cem_load_chunk(data, size, i, &tmp) != 0)
			continue;
		if (tmp.has_mesh) {
			*out = tmp;
			return 0;
		}
		ee_cem_free(&tmp);
	}
	return ee_cem_load_chunk(data, size, 0, out);
}

void ee_cem_free(ee_cem *m)
{
	if (!m)
		return;
	free(m->indices);
	free(m->lod_index);
	/* los nodos leidos de un .cem traen los fotogramas (y `verts` apunta al
	 * primero); las mallas sinteticas del terreno solo traen `verts` */
	free(m->frames ? m->frames : m->verts);
	free(m->matrices);
	m->matrices = NULL;
	m->indices = NULL;
	m->lod_index = NULL;
	m->frames = NULL;
	m->verts = NULL;
	m->n_frames = 0;
	m->has_mesh = 0;
	m->n_indices = 0;
}

int ee_cem_frame_count(const ee_cem *m)
{
	return m ? m->n_frames : 0;
}

const ee_cem_vertex *ee_cem_frame_verts(const ee_cem *m, int frame)
{
	if (!m || !m->frames || frame < 0 || frame >= m->n_frames)
		return NULL;
	return m->frames + (size_t)frame * m->n_verts;
}

const uint32_t *ee_cem_lod(const ee_cem *m, int lod, uint32_t *n_main, uint32_t *n_all)
{
	if (!m || !m->indices || lod < 0 || (uint32_t)lod >= m->n_lods)
		return NULL;
	if (n_main)
		*n_main = m->lod_main[lod];
	if (n_all)
		*n_all = m->lod_tris[lod];
	return m->indices + m->lod_index[lod];
}

int ee_cem_material_count(const ee_cem *m)
{
	return m ? m->n_materials : 0;
}

const ee_cem_material *ee_cem_get_material(const ee_cem *m, int mat)
{
	if (!m || mat < 0 || mat >= m->n_materials)
		return NULL;
	return &m->materials[mat];
}

const uint32_t *ee_cem_lod_material(const ee_cem *m, int lod, int mat, uint32_t *n_main,
		uint32_t *n_all)
{
	const ee_cem_material *mt;

	if (!m || !m->indices || lod < 0 || (uint32_t)lod >= m->n_lods)
		return NULL;
	mt = ee_cem_get_material(m, mat);
	if (!mt)
		return NULL;
	if (n_main)
		*n_main = mt->lod_main[lod];
	if (n_all)
		*n_all = mt->lod_main[lod] + mt->lod_extra[lod];
	return m->indices + m->lod_index[lod] + (size_t)mt->lod_first[lod] * 3;
}

int ee_cem_material_frame(const ee_cem *m, int mat)
{
	const ee_cem_material *mt = ee_cem_get_material(m, mat);

	if (!mt)
		return -1;
	return mt->id < 0x7fffffffu ? (int)mt->id : 0;
}

void ee_cem_position(const ee_cem *m, uint32_t i, float out[3])
{
	out[0] = m->verts[i].f[0];
	out[1] = m->verts[i].f[1];
	out[2] = m->verts[i].f[2];
}

void ee_cem_normal(const ee_cem *m, uint32_t i, float out[3])
{
	out[0] = m->verts[i].f[3];
	out[1] = m->verts[i].f[4];
	out[2] = m->verts[i].f[5];
}

void ee_cem_uv(const ee_cem *m, uint32_t i, float out[2])
{
	out[0] = m->verts[i].f[6];
	out[1] = m->verts[i].f[7];
}

typedef struct {
	int32_t q[3];
	uint32_t v;
} ee_vkey;

static int cmp_vkey(const void *pa, const void *pb)
{
	const ee_vkey *a = (const ee_vkey *)pa;
	const ee_vkey *b = (const ee_vkey *)pb;
	int k;

	for (k = 0; k < 3; k++) {
		if (a->q[k] != b->q[k])
			return a->q[k] < b->q[k] ? -1 : 1;
	}
	return 0;
}

typedef struct {
	uint64_t e; /* vertice de origen en los 32 bits altos, destino en los bajos */
} ee_edge;

static int cmp_edge(const void *pa, const void *pb)
{
	const ee_edge *a = (const ee_edge *)pa;
	const ee_edge *b = (const ee_edge *)pb;

	if (a->e != b->e)
		return a->e < b->e ? -1 : 1;
	return 0;
}

int ee_cem_edge_stats(const ee_cem *m, int lod, uint32_t *n_boundary, uint32_t *n_dup,
		uint32_t *n_edges)
{
	const uint32_t *idx;
	uint32_t n_main = 0, n_all = 0, i, nedges, boundary = 0, dup = 0;
	ee_vkey *vk;
	ee_edge *ed;
	uint32_t *canon;
	float inv;

	if (n_boundary)
		*n_boundary = 0;
	if (n_dup)
		*n_dup = 0;
	if (n_edges)
		*n_edges = 0;
	if (!m || !m->verts || !m->indices)
		return -1;
	idx = ee_cem_lod(m, lod, &n_main, &n_all);
	if (!idx || n_all == 0)
		return -1;

	/* identificador canonico de cada vertice: los que estan en la misma
	 * posicion (dentro de la precision del radio) se consideran el mismo */
	vk = ee_malloc((size_t)m->n_verts * sizeof *vk);
	inv = 8192.0f / (m->radius > 1.0e-6f ? m->radius : 1.0f);
	for (i = 0; i < m->n_verts; i++) {
		int k;

		for (k = 0; k < 3; k++)
			vk[i].q[k] = (int32_t)floorf(m->verts[i].f[k] * inv + 0.5f);
		vk[i].v = i;
	}
	qsort(vk, m->n_verts, sizeof *vk, cmp_vkey);
	canon = ee_malloc((size_t)m->n_verts * sizeof *canon);
	{
		uint32_t id = 0;

		for (i = 0; i < m->n_verts; i++) {
			if (i > 0 && cmp_vkey(&vk[i], &vk[i - 1]) != 0)
				id++;
			canon[vk[i].v] = id;
		}
	}
	free(vk);

	nedges = n_all * 3;
	ed = ee_malloc((size_t)nedges * sizeof *ed);
	for (i = 0; i < n_all; i++) {
		uint32_t c[3];
		int j;

		for (j = 0; j < 3; j++)
			c[j] = canon[idx[i * 3 + j]];
		ed[i * 3 + 0].e = ((uint64_t)c[0] << 32) | c[1];
		ed[i * 3 + 1].e = ((uint64_t)c[1] << 32) | c[2];
		ed[i * 3 + 2].e = ((uint64_t)c[2] << 32) | c[0];
	}
	free(canon);
	qsort(ed, nedges, sizeof *ed, cmp_edge);

	for (i = 0; i < nedges; i++) {
		ee_edge rev;

		if (i > 0 && ed[i].e == ed[i - 1].e) {
			dup++;
			continue;
		}
		rev.e = (ed[i].e << 32) | (ed[i].e >> 32);
		if (!bsearch(&rev, ed, nedges, sizeof *ed, cmp_edge))
			boundary++;
	}
	free(ed);

	if (n_boundary)
		*n_boundary = boundary;
	if (n_dup)
		*n_dup = dup;
	if (n_edges)
		*n_edges = nedges;
	return 0;
}

int ee_cem_is_closed(const ee_cem *m, int lod, uint32_t *n_boundary, uint32_t *n_edges)
{
	uint32_t boundary = 0, dup = 0, edges = 0;

	if (ee_cem_edge_stats(m, lod, &boundary, &dup, &edges) != 0)
		return 0;
	if (n_boundary)
		*n_boundary = boundary;
	if (n_edges)
		*n_edges = edges;
	return boundary == 0 && dup == 0;
}

int ee_cem_find_texture(const ee_ssa *a, const ee_cem *m, const char *model_path,
		int *which_name)
{
	char buf[256];
	const char *base, *dot;
	size_t n;
	int i, idx;

	if (which_name)
		*which_name = -2;
	if (!a || !m)
		return -1;
	for (i = 0; i < m->n_names; i++) {
		idx = ee_ssa_find_texture(a, m->names[i]);
		if (idx >= 0) {
			if (which_name)
				*which_name = i;
			return idx;
		}
	}
	if (!model_path)
		return -1;
	base = strrchr(model_path, '/');
	base = base ? base + 1 : model_path;
	dot = strrchr(base, '.');
	n = dot ? (size_t)(dot - base) : strlen(base);
	if (n == 0 || n + 2 >= sizeof buf)
		return -1;
	memcpy(buf, base, n);
	buf[n] = 't';
	buf[n + 1] = '\0';
	idx = ee_ssa_find_texture(a, buf);
	if (idx >= 0 && which_name)
		*which_name = -1;
	return idx;
}

int ee_cem_find_material_texture(const ee_ssa *a, const ee_cem *m, int mat,
		const char *model_path, int *frame, int *which_name)
{
	const ee_cem_material *mt;
	char buf[256];
	size_t n;
	int idx, f;

	if (frame)
		*frame = 0;
	if (which_name)
		*which_name = -2;
	if (!a || !m)
		return -1;
	mt = ee_cem_get_material(m, mat);
	if (!mt || !mt->tex[0])
		return ee_cem_find_texture(a, m, model_path, which_name);
	f = ee_cem_material_frame(m, mat);
	if (frame)
		*frame = f < 0 ? 0 : f;

	idx = ee_ssa_find_texture(a, mt->tex);
	if (idx >= 0) {
		if (which_name)
			*which_name = -1;
		return idx;
	}

	/* "XAT"/"XBT": el archivo es "Xt" y cada material usa un fotograma */
	n = strlen(mt->tex);
	if (n >= 3 && n < sizeof buf && (mt->tex[n - 1] == 'T' || mt->tex[n - 1] == 't') &&
	    (mt->tex[n - 2] == 'A' || mt->tex[n - 2] == 'a' || mt->tex[n - 2] == 'B' ||
	     mt->tex[n - 2] == 'b')) {
		memcpy(buf, mt->tex, n - 2);
		buf[n - 2] = mt->tex[n - 1];
		buf[n - 1] = '\0';
		idx = ee_ssa_find_texture(a, buf);
		if (idx >= 0) {
			if (which_name)
				*which_name = -1;
			return idx;
		}
	}
	return ee_cem_find_texture(a, m, model_path, which_name);
}
