/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: escenarios .scn. */
#include "ee/scn.h"

#include "ee/dcl.h"
#include "ee/ee.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static uint32_t lee_u32(const unsigned char *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
		((uint32_t)p[3] << 24);
}

static float lee_f32(const unsigned char *p)
{
	uint32_t v = lee_u32(p);
	float f;

	memcpy(&f, &v, sizeof f);
	return f;
}

static uint16_t lee_u16(const unsigned char *p)
{
	return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

uint32_t ee_scn_u32(const unsigned char *rec, size_t campo)
{
	return lee_u32(rec + campo * 4);
}

float ee_scn_f32(const unsigned char *rec, size_t campo)
{
	return lee_f32(rec + campo * 4);
}

/* Copia una cadena con longitud (u32 + bytes) en un buffer de tamano fijo.
 * Devuelve el numero de bytes consumidos del origen, o 0 si no cabe. */
static size_t lee_cadena(const unsigned char *d, size_t size, size_t o, char *dest,
		size_t dest_size)
{
	uint32_t len;

	if (o + 4 > size)
		return 0;
	len = lee_u32(d + o);
	if (len > size - o - 4)
		return 0;
	if (len >= dest_size)
		len = (uint32_t)dest_size - 1;
	memcpy(dest, d + o + 4, len);
	dest[len] = '\0';
	/* el byte de cierre del origen no se copia si no cabe en el destino */
	return (size_t)4 + lee_u32(d + o);
}

int ee_scn_load(const void *data, size_t size, ee_scn *out)
{
	const unsigned char *d = (const unsigned char *)data;
	size_t o;
	int i;

	if (!d || !out || size < 16)
		return -1;
	memset(out, 0, sizeof *out);
	out->declared_size = lee_u32(d);
	if ((size_t)out->declared_size + 4 != size)
		return -1; /* el tamano declarado no cuadra: no parece un .scn */

	o = 4;
	o += lee_cadena(d, size, o, out->name, sizeof out->name);
	if (o == 4)
		return -1;
	o += lee_cadena(d, size, o, out->description, sizeof out->description);
	if (o + 12 > size)
		return -1;
	/* u32 0 y u32 231 */
	o += 4;
	out->marker = lee_u32(d + o);
	o += 4;
	o += lee_cadena(d, size, o, out->names, sizeof out->names);
	out->header_size = o;

	/* bloques PK01 incrustados */
	for (i = 0; (size_t)i + 12 <= size; i++) {
		void *blk = NULL;
		size_t blk_size = 0;
		ee_scn_block *b;

		if (memcmp(d + i, "PK01", 4) != 0)
			continue;
		if (ee_dcl_unpack(d + i, size - (size_t)i, &blk, &blk_size) != 0) {
			out->n_failed++;
			continue;
		}
		if (out->n_blocks >= EE_SCN_MAX_BLOCKS) {
			free(blk);
			break;
		}
		b = &out->block[out->n_blocks++];
		b->offset = (size_t)i;
		b->data = blk;
		b->size = blk_size;
		i += 11; /* la cabecera del bloque ya esta leida; se sigue explorando */
	}
	return 0;
}

void ee_scn_free(ee_scn *s)
{
	int i;

	if (!s)
		return;
	for (i = 0; i < s->n_blocks; i++)
		free(s->block[i].data);
	memset(s, 0, sizeof *s);
}

/* ------------------------------------------------------------------ terreno */

/* Numero de vertices del rombo (capa 1) y de celdas del rombo (capa 2). */
static size_t cuenta_puntos(uint32_t width, uint32_t height)
{
	return (size_t)(width + 1) * (height + 1) + (size_t)width * height;
}

int ee_scn_get_terrain(const ee_scn *s, ee_scn_terrain *t)
{
	const unsigned char *d;
	size_t size, i;

	if (!s || !t || s->n_blocks < 1)
		return -1;
	d = (const unsigned char *)s->block[0].data;
	size = s->block[0].size;
	if (!d || size < 12 + EE_SCN_RECORD)
		return -1;
	memset(t, 0, sizeof *t);
	t->width = lee_u32(d);
	t->height = lee_u32(d + 4);
	t->version = lee_u32(d + 8);
	if (t->width == 0 || t->height == 0 || t->width > 4096 || t->height > 4096)
		return -1;
	t->records = d + 12;
	t->n_records = (size - 12) / EE_SCN_RECORD;
	t->n_cells = (size_t)t->width * t->height;
	t->n_samples = cuenta_puntos(t->width, t->height) - 1;
	/* el bloque tiene que traer la capa de alturas completa: si falta algo,
	 * esta truncado y no se reconoce */
	if (t->n_records < t->n_samples)
		return -1;
	t->layer2 = t->n_records;
	t->n_layer2 = 0;
	/* la segunda capa empieza en un registro que repite ancho y alto */
	for (i = 1; i + 1 < t->n_records; i++) {
		const unsigned char *r = t->records + i * EE_SCN_RECORD;

		if (lee_u32(r) == t->width && lee_u32(r + 4) == t->height) {
			t->layer2 = i;
			t->n_layer2 = t->n_records - i;
			break;
		}
	}
	/* tras esa cabecera de 8 bytes vienen los tipos, uno por celda del rombo.
	 * Solo se aceptan si la cabecera esta donde el modelo medido la situa. */
	if (t->layer2 == t->n_samples) {
		size_t inicio = 12 + t->layer2 * EE_SCN_RECORD + 8;
		size_t n = t->n_samples + 1;

		if (inicio + n * 2 <= size) {
			t->types = d + inicio;
			t->n_types = n;
		}
	}
	return 0;
}

/* Indice del primer elemento de la diagonal D (puntos con i + j = D) de una
 * capa con la paridad dada (1 = alturas, 0 = tipos). Las diagonales se leen
 * en orden de D ascendente y, dentro de cada una, de i ascendente. Devuelve 0
 * si D no pertenece a la capa. */
static int inicio_diagonal(const ee_scn_terrain *t, size_t D, size_t paridad, size_t *inicio)
{
	size_t a, b, suma, n, j, m, d0, inicio_cola;

	if ((D & 1u) != paridad)
		return 0;
	a = t->width < t->height ? t->width : t->height;
	b = t->width < t->height ? t->height : t->width;
	suma = (size_t)t->width + t->height;
	if (D > 2 * suma)
		return 0;
	if (D < 2 * a) {
		/* cabeza: longitudes 1, 3, 5, ... (tipos) o 2, 4, 6, ... (alturas) */
		n = (D - paridad) / 2;
		*inicio = n * (n + paridad);
		return 1;
	}
	if (D <= 2 * b) {
		/* meseta: todas las diagonales miden 2*a + 1 */
		j = (D - 2 * a - paridad) / 2;
		*inicio = a * (a + paridad) + j * (2 * a + 1);
		return 1;
	}
	/* cola: longitudes decrecientes de 2 en 2 */
	inicio_cola = a * (a + paridad) + ((b - a) - paridad + 1) * (2 * a + 1);
	d0 = 2 * b + 2 - paridad;
	m = (D - d0) / 2;
	*inicio = inicio_cola + m * (2 * suma - d0 + 1) - m * (m - 1);
	return 1;
}

/* Indice del punto (i, j) de la semirrejilla en la capa de la paridad dada. */
static int indice_punto(const ee_scn_terrain *t, size_t i, size_t j, size_t paridad,
		size_t *indice)
{
	size_t D = i + j, inicio, i0;

	if (i > 2 * (size_t)t->width || j > 2 * (size_t)t->height)
		return 0;
	if (!inicio_diagonal(t, D, paridad, &inicio))
		return 0;
	i0 = D > 2 * (size_t)t->height ? D - 2 * (size_t)t->height : 0;
	if (i < i0)
		return 0;
	*indice = inicio + (i - i0);
	return 1;
}

float ee_scn_sample_height(const ee_scn_terrain *t, size_t i, size_t j, int *ok)
{
	size_t k;

	if (ok)
		*ok = 0;
	if (!t || !t->records)
		return 0.0f;
	if (!indice_punto(t, i, j, 1, &k) || k >= t->n_samples)
		return 0.0f;
	if (ok)
		*ok = 1;
	return ee_scn_f32(t->records + k * EE_SCN_RECORD, 0);
}

uint16_t ee_scn_sample_type(const ee_scn_terrain *t, size_t i, size_t j, int *ok)
{
	size_t k;

	if (ok)
		*ok = 0;
	if (!t || !t->types)
		return 0;
	/* la capa guarda el tipo de cada celda en su vertice de menor X e Y, en el
	 * orden de las alturas; la media celda del borde toma el de la vecina */
	if (i > 0)
		i--;
	else
		j = j < 2 * (size_t)t->height ? j + 1 : j - 1;
	if (!indice_punto(t, i, j, 1, &k) || k >= t->n_samples)
		return 0;
	if (ok)
		*ok = 1;
	return lee_u16(t->types + k * 2);
}

uint16_t ee_scn_type_at(const ee_scn_terrain *t, float x, float y, int *ok)
{
	float p, q;
	long a, b;

	if (ok)
		*ok = 0;
	if (!t || !t->width || !t->height)
		return 0;
	/* sin llegar al borde, para no caer en una celda de fuera */
	p = fminf(fmaxf(2.0f * x, 0.01f), 2.0f * (float)t->width - 0.01f);
	q = fminf(fmaxf(2.0f * y, 0.01f), 2.0f * (float)t->height - 0.01f);
	/* en estos ejes las celdas del rombo son cuadrados de lado uno */
	a = (long)floorf(0.5f * (p + q) + 0.5f);
	b = (long)floorf(0.5f * (p - q) + 0.5f);
	return ee_scn_sample_type(t, (size_t)(a + b), (size_t)(a - b), ok);
}

/* Media de los vertices del rombo que rodean un punto de la rejilla. */
static float media_alrededor(const ee_scn_terrain *t, const long *di, const long *dj, long x,
		long y)
{
	float suma = 0.0f;
	int n = 0, k;

	for (k = 0; k < 4; k++) {
		long i = 2 * x + di[k], j = 2 * y + dj[k];
		int ok = 0;
		float h;

		if (i < 0 || j < 0)
			continue;
		h = ee_scn_sample_height(t, (size_t)i, (size_t)j, &ok);
		if (ok) {
			suma += h;
			n++;
		}
	}
	return n ? suma / (float)n : 0.0f;
}

float ee_scn_vertex_height(const ee_scn_terrain *t, size_t vertice)
{
	static const long di[4] = { -1, 1, 0, 0 };
	static const long dj[4] = { 0, 0, -1, 1 };
	size_t vw;

	if (!t || !t->records)
		return 0.0f;
	vw = (size_t)t->width + 1;
	if (vertice >= vw * ((size_t)t->height + 1))
		return 0.0f;
	/* el vertice de la rejilla es el centro de una celda del rombo */
	return media_alrededor(t, di, dj, (long)(vertice % vw), (long)(vertice / vw));
}

float ee_scn_cell_height(const ee_scn_terrain *t, size_t celda)
{
	static const long di[4] = { 1, 2, 1, 0 };
	static const long dj[4] = { 0, 1, 2, 1 };

	if (!t || !t->records || celda >= t->n_cells)
		return 0.0f;
	/* el centro de la celda es el centro de la celda del rombo que forman los
	 * puntos medios de sus cuatro aristas */
	return media_alrededor(t, di, dj, (long)(celda % t->width), (long)(celda / t->width));
}

float ee_scn_height_at(const ee_scn_terrain *t, float x, float y)
{
	float u, v, fu, fv, suma = 0.0f, pesos = 0.0f;
	long m, n;
	int du, dv;

	if (!t || !t->records)
		return 0.0f;
	if (x < 0.0f)
		x = 0.0f;
	if (y < 0.0f)
		y = 0.0f;
	if (x > (float)t->width)
		x = (float)t->width;
	if (y > (float)t->height)
		y = (float)t->height;
	/* en el marco (u, v) = (x + y, x - y) las muestras caen en los puntos
	 * semienteros y la celda del rombo es el cuadrado unidad que los rodea */
	u = x + y;
	v = x - y;
	m = (long)u;
	n = (long)v;
	if ((float)m > u)
		m--;
	if ((float)n > v)
		n--;
	fu = u - (float)m;
	fv = v - (float)n;
	for (du = 0; du <= 1; du++) {
		for (dv = 0; dv <= 1; dv++) {
			long i = m + n + 1 + du + dv;
			long j = m - n + du - dv;
			int ok = 0;
			float h, peso;

			if (i < 0 || j < 0)
				continue;
			h = ee_scn_sample_height(t, (size_t)i, (size_t)j, &ok);
			if (!ok)
				continue;
			peso = (du ? fu : 1.0f - fu) * (dv ? fv : 1.0f - fv);
			suma += h * peso;
			pesos += peso;
		}
	}
	return pesos > 0.0f ? suma / pesos : 0.0f;
}

uint16_t ee_scn_cell_type(const ee_scn_terrain *t, size_t celda)
{
	if (!t || !t->types || celda >= t->n_cells)
		return 0;
	/* el centro de la celda de la rejilla es una celda del rombo */
	return ee_scn_sample_type(t, 2 * (celda % t->width) + 1, 2 * (celda / t->width) + 1, NULL);
}

uint16_t ee_scn_vertex_type(const ee_scn_terrain *t, size_t vertice)
{
	size_t vw;

	if (!t || !t->types)
		return 0;
	vw = (size_t)t->width + 1;
	if (vertice >= vw * ((size_t)t->height + 1))
		return 0;
	/* el vertice de la rejilla tambien es el centro de una celda del rombo */
	return ee_scn_sample_type(t, 2 * (vertice % vw), 2 * (vertice / vw), NULL);
}

unsigned ee_scn_type_id(uint16_t tipo)
{
	return (unsigned)(tipo & 0xffu);
}

unsigned ee_scn_type_var(uint16_t tipo)
{
	return (unsigned)(tipo >> 8);
}

void ee_scn_world_to_cell(const ee_scn_terrain *t, float mundo_x, float mundo_y, float *x,
		float *y)
{
	float alto;

	if (!t)
		return;
	alto = (float)t->height;
	if (x)
		*x = (mundo_x + mundo_y - alto - 1.0f) * 0.5f;
	if (y)
		*y = (mundo_y - mundo_x + alto) * 0.5f;
}

void ee_scn_cell_to_world(const ee_scn_terrain *t, float x, float y, float *mundo_x,
		float *mundo_y)
{
	float alto;

	if (!t)
		return;
	alto = (float)t->height;
	if (mundo_x)
		*mundo_x = x - y + alto + 0.5f;
	if (mundo_y)
		*mundo_y = x + y + 0.5f;
}

/* ------------------------------------------------------------- bloque mundo */

const char *ee_scn_palm_tree_name(uint32_t object_id)
{
	switch (object_id) {
	case 353: return "Tree 21 [Palm]";
	case 354: return "Tree 22 [Palm]";
	case 355: return "Tree 23 [Palm]";
	case 356: return "Tree 26 [Palm]";
	case 357: return "Tree 29 [Palm]";
	case 358: return "Tree 28 [Palm]";
	default: return NULL;
	}
}

/* Subtipos del campo +9 de las instancias con firma 0x301 que se aceptan.
 * 300 y 400 son los medidos en el juego base; 500, el de la expansion. */
static int subtipo_conocido(uint32_t subtipo)
{
	return subtipo == 300 || subtipo == 400 || subtipo == 500;
}

/* Desplazamiento maximo del ID que se prueba: 17, 21, 25, ... hasta 97 (hasta
 * 20 campos de prefijo). El mayor medido en los escenarios de campana es +77,
 * en un elemento de 97 bytes. */
#define ID_OFFSET_MAX 97

/* Cabecera comun de los elementos del bloque mundo: firma en +0 (1..0xffff),
 * 0x80000000 en +4 y 0x3f en +8. */
static int cabecera_elemento(const unsigned char *world, size_t world_size, size_t o)
{
	uint32_t firma;

	if (o + 13 > world_size)
		return 0;
	firma = ee_scn_u32(world + o, 0);
	if (firma == 0 || firma > 0xffff)
		return 0;
	return ee_scn_u32(world + o + 4, 0) == 0x80000000u && world[o + 8] == 0x3f;
}

/* Bloque mundo: el que tiene la tabla de objetos y la cola "World". */
typedef struct {
	const unsigned char *data;
	size_t size;
	size_t object_start; /* primer byte tras la cola "World" */
	uint32_t n_records;  /* filas de la tabla de objetos */
	uint32_t declared;   /* elementos declarados por el bloque */
} ee_scn_world;

/* Final de las `n` filas de la tabla de objetos que empieza en `o`, o 0 si no lo es. Cada
 * una: ID (u32, estrictamente creciente), nombre propio del objeto para ese jugador
 * (longitud y texto acabado en 0; casi siempre vacio, y entonces la fila mide 77 bytes) y
 * 17 campos u32. */
static size_t fin_de_filas(const unsigned char *d, size_t size, size_t o, uint32_t n)
{
	uint32_t previous_id = 0;
	size_t i;

	if (n == 0)
		return 0;
	for (i = 0; i < n; i++) {
		uint32_t id, letras;

		if (o > size || size - o < 77)
			return 0;
		id = lee_u32(d + o);
		letras = lee_u32(d + o + 4);
		if (id <= previous_id || letras < 1 || letras > 256 || size - o < 76 + (size_t)letras ||
			d[o + 8 + letras - 1] != 0)
			return 0;
		previous_id = id;
		o += 76 + (size_t)letras;
	}
	return o;
}

/* Lo mismo con la tabla que abre un bloque de jugador: la cabecera (n, 16) y las filas
 * detras. */
static size_t fin_de_tabla(const unsigned char *d, size_t size, size_t o, uint32_t n)
{
	if (o + 8 > size || lee_u32(d + o) != n || lee_u32(d + o + 4) != 16)
		return 0;
	return fin_de_filas(d, size, o + 8, n);
}

static int busca_mundo(const ee_scn *s, ee_scn_world *w)
{
	int b, found = 0;

	if (!s || !w)
		return -1;
	memset(w, 0, sizeof *w);
	for (b = 0; b < s->n_blocks; b++) {
		const unsigned char *d = (const unsigned char *)s->block[b].data;
		size_t size = s->block[b].size, after;
		uint32_t n_records;

		/* el numero de registros y el rango de IDs cambian entre el juego base
		 * (574 registros, IDs hasta 723) y la expansion (700, hasta 847): se
		 * validan la forma de las filas y la cola "World", no esas cifras. Los
		 * 17 campos u32 de cada fila no se comprueban: en 5 de los 37
		 * escenarios de campana medidos hay 1 a 3 filas con contadores
		 * distintos de 1/0 (objetos como Res - Wolf o Res - Gold Mine) */
		if (!d || size < 0x40 || ee_scn_u32(d, 0) != 17 || ee_scn_u32(d, 0x3c / 4) != 16)
			continue;
		n_records = ee_scn_u32(d, 0x38 / 4);
		after = fin_de_filas(d, size, 0x40, n_records);
		if (!after || size - after < 60 || ee_u16(d + after) != 0)
			continue;
		if (ee_scn_u32(d + after + 6, 0) != 0 ||
			ee_scn_u32(d + after + 10, 0) != 0x3f800000u ||
			ee_scn_u32(d + after + 14, 0) != 0x3f800000u ||
			ee_scn_u32(d + after + 18, 0) != 0x3f800000u ||
			ee_scn_u32(d + after + 22, 0) != 6 ||
			memcmp(d + after + 26, "World\0", 6) != 0)
			continue;
		if (found)
			return -1;
		w->data = d;
		w->size = size;
		w->object_start = after + 60;
		w->n_records = n_records;
		w->declared = ee_scn_u32(d + after + 2, 0);
		found = 1;
	}
	return found ? 0 : -1;
}

int ee_scn_get_object_placements(const ee_scn *s, ee_scn_object_placement **objects,
		size_t *n_objects, uint32_t *n_world_elements)
{
	ee_scn_world w;
	const unsigned char *world;
	size_t world_size, object_start, capacity = 0, count = 0, scan;
	ee_scn_object_placement *result = NULL;

	if (objects)
		*objects = NULL;
	if (n_objects)
		*n_objects = 0;
	if (n_world_elements)
		*n_world_elements = 0;
	if (!objects || !n_objects || busca_mundo(s, &w) != 0)
		return -1;
	world = w.data;
	world_size = w.size;
	object_start = w.object_start;

	/* Cada elemento lleva la cabecera comun y, tras el subtipo de +9, un
	 * prefijo de campos u32 que termina justo antes del ID. El ID esta en +17,
	 * +21, +25, ...; los campos del prefijo son todos cero salvo el ultimo, que
	 * es el tamano del grupo (elementos de la cabecera esta incluida) cuando el
	 * elemento abre un grupo. La cola son 20 bytes (ID u32, propietario u16,
	 * x u32, y u32, auxiliar u32 y un u16 a cero) y el siguiente elemento
	 * empieza justo detras. */
	for (scan = 0; scan <= world_size - object_start && world_size - object_start - scan >= 37;
		scan++) {
		size_t o = object_start + scan, k;
		uint32_t id = 0, subtype, x = 0, y = 0, group = 0;
		uint16_t owner = 0;
		int accepted = 0;

		if (ee_scn_u32(world + o, 0) != 0x301 ||
			ee_scn_u32(world + o + 4, 0) != 0x80000000u || world[o + 8] != 0x3f)
			continue;
		subtype = ee_scn_u32(world + o + 9, 0);
		if (!subtipo_conocido(subtype))
			continue;
		for (k = 17; k <= ID_OFFSET_MAX; k += 4) {
			size_t j;
			uint32_t last;
			int prefijo_ok = 1;

			if (o + k + 20 > world_size)
				break;
			/* campos del prefijo anteriores al ultimo: todos a cero */
			for (j = 13; j + 8 <= k; j += 4)
				if (ee_scn_u32(world + o + j, 0) != 0) {
					prefijo_ok = 0;
					break;
				}
			if (!prefijo_ok)
				break; /* ningun desplazamiento mayor puede cumplirlo */
			last = ee_scn_u32(world + o + k - 4, 0);
			if (k == 17 ? last != 0 : last == 0)
				continue;
			id = ee_scn_u32(world + o + k, 0);
			owner = ee_u16(world + o + k + 4);
			x = ee_scn_u32(world + o + k + 6, 0);
			y = ee_scn_u32(world + o + k + 10, 0);
			if (id == 0 || id > 4095 || (owner > 16 && owner != EE_SCN_OWNER_NEUTRAL) || x > UINT16_MAX || y > UINT16_MAX)
				continue;
			if (ee_u16(world + o + k + 18) != 0)
				continue;
			if (o + k + 20 < world_size && !cabecera_elemento(world, world_size, o + k + 20))
				continue;
			group = k > 17 ? last : 0;
			accepted = 1;
			break;
		}
		if (!accepted)
			continue;
		if (count == EE_SCN_MAX_OBJETOS) {
			free(result);
			return -1;
		}
		if (count == capacity) {
			size_t next = capacity ? capacity * 2 : 64;
			ee_scn_object_placement *grown;

			if (next > EE_SCN_MAX_OBJETOS)
				next = EE_SCN_MAX_OBJETOS;
			grown = (ee_scn_object_placement *)realloc(result, next * sizeof *result);
			if (!grown) {
				free(result);
				return -1;
			}
			result = grown;
			capacity = next;
		}
		result[count].object_id = id;
		result[count].subtype_raw = subtype;
		result[count].owner_raw = owner;
		result[count].x_raw = x;
		result[count].y_raw = y;
		result[count].auxiliary_raw = ee_scn_u32(world + o + k + 14, 0);
		result[count].id_offset = (uint16_t)k;
		result[count].group_size = group;
		result[count].offset = o;
		count++;
		scan += k + 20 - 1; /* el elemento completo: no se mira dentro */
	}
	*objects = result;
	*n_objects = count;
	if (n_world_elements)
		*n_world_elements = w.declared;
	return 0;
}

/* ID, dueno, x, y, serie y un u16 a cero */
#define TAM_COLOCADO 20u
#define TAM_RECURSO 17u /* 01 clase 00 00, 0, 1.0f, cantidad y 0, sin alinear */

static int es_colocado(const unsigned char *p, ee_scn_object_placement *o)
{
	uint32_t marca = lee_u32(p + TAM_COLOCADO), clase = marca >> 8;

	if ((marca & 0xffu) != 1u || clase == 1u || clase > 6u || lee_u32(p + 24) != 0x80000000u ||
		p[28] != 0x3f || lee_u32(p + 33) != 0 || lee_u16(p + 18) != 0)
		return 0;
	o->object_id = lee_u32(p);
	o->owner_raw = lee_u16(p + 4);
	o->x_raw = lee_u32(p + 6);
	o->y_raw = lee_u32(p + 10);
	o->auxiliary_raw = lee_u32(p + 14);
	o->subtype_raw = lee_u32(p + 29);
	return o->object_id != 0 && o->object_id <= 4095 && (o->owner_raw <= EE_SCN_MAX_PLAYERS ||
		o->owner_raw == EE_SCN_OWNER_NEUTRAL) && o->x_raw <= UINT16_MAX && o->y_raw <= UINT16_MAX;
}

int ee_scn_get_map_objects(const ee_scn *s, ee_scn_object_placement **objects, size_t *n_objects)
{
	ee_scn_object_placement *v = NULL, o;
	size_t n = 0, caben = 0, i;
	ee_scn_world w;

	if (!objects || !n_objects)
		return -1;
	*objects = NULL;
	*n_objects = 0;
	if (busca_mundo(s, &w) != 0)
		return -1;
	memset(&o, 0, sizeof o);
	for (i = w.object_start; i + TAM_COLOCADO + TAM_RECURSO <= w.size; i++) {
		if (!es_colocado(w.data + i, &o))
			continue;
		if (n == caben) {
			caben = caben ? caben * 2 : 256;
			v = (ee_scn_object_placement *)ee_realloc(v, caben * sizeof *v);
		}
		o.offset = i;
		v[n++] = o;
		i += TAM_COLOCADO + TAM_RECURSO - 1;
	}
	*objects = v;
	*n_objects = n;
	return 0;
}

int ee_scn_get_palm_trees(const ee_scn *s, ee_scn_palm_tree **trees, size_t *n_trees,
		uint32_t *n_world_elements)
{
	ee_scn_object_placement *objects = NULL;
	ee_scn_palm_tree *result = NULL;
	size_t n_objects = 0, n_trees_found = 0, i;
	uint32_t declared = 0;

	if (trees)
		*trees = NULL;
	if (n_trees)
		*n_trees = 0;
	if (n_world_elements)
		*n_world_elements = 0;
	if (!trees || !n_trees || ee_scn_get_object_placements(s, &objects, &n_objects, &declared) != 0)
		return -1;
	for (i = 0; i < n_objects; i++)
		if (ee_scn_palm_tree_name(objects[i].object_id))
			n_trees_found++;
	if (n_trees_found) {
		result = (ee_scn_palm_tree *)ee_malloc(n_trees_found * sizeof *result);
		for (i = 0, n_trees_found = 0; i < n_objects; i++)
			if (ee_scn_palm_tree_name(objects[i].object_id))
				result[n_trees_found++] = objects[i];
	}
	free(objects);
	*trees = result;
	*n_trees = n_trees_found;
	if (n_world_elements)
		*n_world_elements = declared;
	return 0;
}

/* --------------------------------------------------------------- jugadores */

/* Valor absoluto de un flotante, sin depender de <math.h>. */
static float absoluto(float v)
{
	return v < 0.0f ? -v : v;
}

/* Reconoce un registro de unidad o edificio en `o` de la cola de un jugador.
 * Los criterios son los medidos en seis escenarios:
 *   u16(+0x08) == 0x0101
 *   u32(+0x04) = ID de objeto presente en la tabla del bloque
 *   byte(+0x15) = indice del jugador
 *   en +0x45, 12 flotantes: rotacion ortonormal (filas 0 y 1) y traslacion
 *     dentro de un rango razonable
 * Devuelve 1 si el registro es valido y rellena `out`. */
static int registro_de_jugador(const unsigned char *cola, size_t tam, size_t o, uint32_t jugador,
		const unsigned char *ids, ee_scn_player_object *out)
{
	float v[12], n0, n1, producto;
	uint32_t id;
	int k;

	if (o + EE_SCN_OBJECT_MIN > tam)
		return 0;
	if (lee_u16(cola + o + 8) != 0x0101)
		return 0;
	id = lee_u32(cola + o + 4);
	if (id == 0 || id >= 4096 || !(ids[id >> 3] & (unsigned char)(1u << (id & 7u))))
		return 0;
	if (cola[o + 0x15] != jugador)
		return 0;
	for (k = 0; k < 12; k++) {
		v[k] = ee_scn_f32(cola + o + 0x45, (size_t)k);
		if (v[k] != v[k] || absoluto(v[k]) > 1.0e9f)
			return 0;
	}
	/* las nueve entradas de rotacion no pueden pasar de 1 */
	if (absoluto(v[0]) > 1.001f || absoluto(v[1]) > 1.001f || absoluto(v[2]) > 1.001f ||
		absoluto(v[4]) > 1.001f || absoluto(v[5]) > 1.001f || absoluto(v[6]) > 1.001f ||
		absoluto(v[8]) > 1.001f || absoluto(v[9]) > 1.001f || absoluto(v[10]) > 1.001f)
		return 0;
	n0 = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
	n1 = v[4] * v[4] + v[5] * v[5] + v[6] * v[6];
	if (n0 < 0.99f || n0 > 1.01f || n1 < 0.99f || n1 > 1.01f)
		return 0;
	producto = v[0] * v[4] + v[1] * v[5] + v[2] * v[6];
	if (absoluto(producto) > 0.02f)
		return 0;
	if (v[3] < 0.0f || v[3] > 4000.0f || v[7] < 0.0f || v[7] > 4000.0f ||
		absoluto(v[11]) > 1000.0f)
		return 0;
	out->object_id = id;
	out->player = jugador;
	out->counter = lee_u32(cola + o);
	out->cell_a = lee_u32(cola + o + 0x0a);
	out->cell_b = lee_u32(cola + o + 0x0e);
	out->serial = lee_u32(cola + o + 0x12) & 0xffffffu;
	out->x = v[3];
	out->y = v[7];
	out->z = v[11];
	out->rot[0] = v[0];
	out->rot[1] = v[1];
	out->rot[2] = v[2];
	out->rot[3] = v[4];
	out->rot[4] = v[5];
	out->rot[5] = v[6];
	out->rot[6] = v[8];
	out->rot[7] = v[9];
	out->rot[8] = v[10];
	out->offset = o;
	return 1;
}

/* Nombre del jugador, guardado al principio de su cola. */
static void nombre_de_cola(const unsigned char *cola, size_t tam, char *destino, size_t destino_size)
{
	uint32_t n;
	size_t i;

	destino[0] = '\0';
	if (tam < 0x1a + 1)
		return;
	n = lee_u32(cola + 0x16);
	if (n < 1 || n > 64 || (size_t)0x1a + n > tam)
		return;
	if (n >= destino_size)
		n = (uint32_t)destino_size - 1;
	for (i = 0; i < n; i++) {
		unsigned char c = cola[0x1a + i];

		destino[i] = (c >= 32 && c < 127) ? (char)c : '\0';
		if (!destino[i])
			break;
	}
	destino[i] = '\0';
	/* las cadenas del juego vienen con relleno de ceros: se recorta */
	while (i > 0 && (destino[i - 1] == '\0' || destino[i - 1] == ' '))
		destino[--i] = '\0';
}

/* Recorre los bloques de jugador del bloque mundo. Cada bloque empieza con una
 * copia de la tabla de objetos y sigue con la cola de sus unidades y edificios,
 * hasta el siguiente bloque o el final del bloque mundo. */
static int recorre_jugadores(const ee_scn *s, ee_scn_player_object **objects, size_t *n_objects,
		ee_scn_player *players, int max_players, int *n_players)
{
	ee_scn_world w;
	unsigned char ids[512];
	size_t inicio[EE_SCN_MAX_PLAYERS + 1], colas[EE_SCN_MAX_PLAYERS];
	size_t capacity = 0, count = 0, scan;
	ee_scn_player_object *result = NULL;
	uint32_t i, n_tablas = 0;
	int j;

	if (objects)
		*objects = NULL;
	if (n_objects)
		*n_objects = 0;
	if (n_players)
		*n_players = 0;
	if (busca_mundo(s, &w) != 0)
		return -1;

	/* IDs presentes en la tabla de objetos del bloque */
	memset(ids, 0, sizeof ids);
	for (i = 0, scan = 0x40; i < w.n_records; i++, scan += 76 + (size_t)lee_u32(w.data + scan + 4)) {
		uint32_t id = lee_u32(w.data + scan);

		if (id < 4096)
			ids[id >> 3] |= (unsigned char)(1u << (id & 7u));
	}

	/* posiciones de las tablas que abren cada bloque de jugador */
	for (scan = w.object_start; scan + 8 <= w.size; scan++) {
		size_t fin = fin_de_tabla(w.data, w.size, scan, w.n_records);

		if (!fin)
			continue;
		if (n_tablas < EE_SCN_MAX_PLAYERS) {
			inicio[n_tablas] = scan;
			colas[n_tablas] = fin;
		}
		n_tablas++;
		scan = fin - 1;
	}
	if (n_tablas == 0 || n_tablas > EE_SCN_MAX_PLAYERS)
		return -1;
	inicio[n_tablas] = w.size;

	for (j = 0; j < (int)n_tablas; j++) {
		size_t cola_inicio = colas[j];
		size_t cola_tam = inicio[j + 1] - cola_inicio;
		const unsigned char *cola = w.data + cola_inicio;
		uint32_t jugador = (uint32_t)j + 1;
		uint32_t n_cola = 0;
		size_t o;

		if (players && j < max_players) {
			players[j].player = jugador;
			nombre_de_cola(cola, cola_tam, players[j].name, sizeof players[j].name);
			players[j].queue_offset = cola_inicio;
			players[j].queue_size = cola_tam;
		}
		for (o = 0; o + EE_SCN_OBJECT_MIN <= cola_tam; ) {
			ee_scn_player_object registro;

			if (!registro_de_jugador(cola, cola_tam, o, jugador, ids, &registro)) {
				o++;
				continue;
			}
			n_cola++;
			if (objects) {
				if (count == 100000) {
					free(result);
					return -1;
				}
				if (count == capacity) {
					size_t next = capacity ? capacity * 2 : 64;
					ee_scn_player_object *grown;

					grown = (ee_scn_player_object *)realloc(result,
						next * sizeof *result);
					if (!grown) {
						free(result);
						return -1;
					}
					result = grown;
					capacity = next;
				}
				result[count++] = registro;
			}
			/* el siguiente registro empieza detras de los campos conocidos */
			o += EE_SCN_OBJECT_MIN;
		}
		if (players && j < max_players)
			players[j].n_objects = n_cola;
	}
	if (objects)
		*objects = result;
	if (n_objects)
		*n_objects = count;
	if (n_players)
		*n_players = (int)n_tablas;
	return 0;
}

int ee_scn_get_players(const ee_scn *s, ee_scn_player *players, int max_players, int *n_players)
{
	if (!players || max_players <= 0 || !n_players)
		return -1;
	return recorre_jugadores(s, NULL, NULL, players, max_players, n_players);
}

int ee_scn_get_player_objects(const ee_scn *s, ee_scn_player_object **objects, size_t *n_objects)
{
	if (!objects || !n_objects)
		return -1;
	return recorre_jugadores(s, objects, n_objects, NULL, 0, NULL);
}

/* ------------------------------------------------------------------ bandos */

/* La cola empieza con: un byte a 1, otro a 0 o 1, un u32, el numero de jugador (u32), su
 * color (3 x f32) y su nombre con la longitud delante. */
#define BANDO_JUGADOR 0x06u
#define BANDO_COLOR 0x0au
#define BANDO_NOMBRE 0x16u

static int cabecera_bando(const unsigned char *cola, size_t tam, uint32_t jugador,
		ee_scn_bando *b)
{
	uint32_t n;
	int k;

	if (tam < BANDO_NOMBRE + 4 || cola[0] != 1 || cola[1] > 1 ||
		lee_u32(cola + BANDO_JUGADOR) != jugador)
		return -1;
	for (k = 0; k < 3; k++) {
		b->color[k] = ee_scn_f32(cola + BANDO_COLOR, (size_t)k);
		/* asi escrito, tampoco pasan los que no son numeros */
		if (!(b->color[k] >= 0.0f && b->color[k] <= 1.0f))
			return -1;
	}
	n = lee_u32(cola + BANDO_NOMBRE);
	if (n < 1 || n > 256 || n > tam - BANDO_NOMBRE - 4 || cola[BANDO_NOMBRE + 4 + n - 1])
		return -1;
	if (n > sizeof b->name)
		n = sizeof b->name;
	memcpy(b->name, cola + BANDO_NOMBRE + 4, n);
	b->name[n - 1] = '\0';
	return 0;
}

/* 17 registros de 5 bytes: relacion (u32) con el jugador de ese numero, empezando por el
 * mundo, y un byte a 1. Detras siempre va un numero pequeno, asi que cinco bytes mas alla a
 * veces parece que hay otra tabla: la buena es la primera. */
static int relaciones_bando(const unsigned char *cola, size_t tam, uint32_t jugador,
		ee_scn_bando *b)
{
	const size_t n = EE_SCN_MAX_PLAYERS + 1;
	size_t o, k;

	for (o = 0; o + n * 5 <= tam; o++) {
		for (k = 0; k < n; k++) {
			const unsigned char *r = cola + o + k * 5;

			if (r[0] > EE_SCN_ENEMIGO || r[1] || r[2] || r[3] || r[4] != 1)
				break;
			b->relacion[k] = r[0];
		}
		if (k == n && b->relacion[0] == EE_SCN_ENEMIGO && b->relacion[jugador] == EE_SCN_ALIADO)
			return 0;
	}
	return -1;
}

/* Detras del plan de entrenamiento de la IA van un 3 y constantes; el plan son parejas de
 * objeto y epoca (u32), con tres por epoca en el juego base y cuatro en la expansion. Lo
 * llevan todos los rivales con objetos de los 63 escenarios medidos. */
static int plan_en(const unsigned char *cola, size_t tam, size_t resto, size_t por_epoca)
{
	const unsigned char *fin;
	uint32_t epoca;
	size_t k;

	if (tam < resto + 8 * por_epoca)
		return -1;
	fin = cola + tam - resto;
	epoca = lee_u32(fin - 4);
	if (lee_u32(fin) != 3 || epoca > 14)
		return -1;
	for (k = 1; k < por_epoca; k++)
		if (lee_u32(fin - 4 - 8 * k) != epoca)
			return -1;
	return (int)epoca;
}

int ee_scn_get_bandos(const ee_scn *s, ee_scn_bando *bandos, int max_bandos, int *n_bandos)
{
	ee_scn_player jugadores[EE_SCN_MAX_PLAYERS];
	ee_scn_world w;
	int n = 0, i, j;

	if (n_bandos)
		*n_bandos = 0;
	if (!bandos || max_bandos <= 0 || !n_bandos || busca_mundo(s, &w) != 0 ||
		ee_scn_get_players(s, jugadores, EE_SCN_MAX_PLAYERS, &n) != 0 || n > max_bandos)
		return -1;
	for (i = 0; i < n; i++) {
		const unsigned char *cola = w.data + jugadores[i].queue_offset;
		size_t tam = jugadores[i].queue_size;

		memset(&bandos[i], 0, sizeof bandos[i]);
		bandos[i].player = jugadores[i].player;
		bandos[i].n_objects = jugadores[i].n_objects;
		bandos[i].epoca_plan = plan_en(cola, tam, 205, 4);
		if (bandos[i].epoca_plan < 0)
			bandos[i].epoca_plan = plan_en(cola, tam, 177, 3);
		if (cabecera_bando(cola, tam, bandos[i].player, &bandos[i]) != 0 ||
			relaciones_bando(cola, tam, bandos[i].player, &bandos[i]) != 0)
			return -1;
	}
	for (i = 0; i < n; i++)
		for (j = 0; j < i; j++)
			if (bandos[i].relacion[j + 1] != bandos[j].relacion[i + 1])
				return -1;
	*n_bandos = n;
	return 0;
}

/* --------------------------------------------- objetos del mundo y estado inicial */

/* Registro completo de una entidad de cualquier jugador, tambien del mundo (0). A los de
 * ee_scn_get_player_objects anade los que llevan algo delante de la matriz, que son
 * los transportes con gente dentro y las unidades con un camino pendiente:
 *   +0x31 u32 cuantas lleva dentro y sus referencias (u32)
 *   despues, u32 puntos del camino y 20 bytes por punto
 *   despues, 12 bytes y la matriz de +0x45
 * y los que estan fuera del mapa, con -10000 en la celda y en la posicion. */
#define FUERA_DEL_MAPA 0xffffd8f0u
#define DENTRO_MAX 64u
#define CAMINO_MAX 64u

static size_t registro_de_unidad(const unsigned char *d, size_t tam, size_t o, uint32_t jugador,
		const unsigned char *ids, ee_scn_unidad *u)
{
	uint32_t id, dentro, camino;
	size_t m, k;
	float v[12], escala, n1;

	if (o + EE_SCN_OBJECT_MIN > tam || lee_u16(d + o + 8) != 0x0101)
		return 0;
	id = lee_u32(d + o + 4);
	if (id == 0 || id >= 4096 || !(ids[id >> 3] & (unsigned char)(1u << (id & 7u))) ||
		d[o + 0x15] != jugador)
		return 0;
	dentro = lee_u32(d + o + 0x31);
	if (dentro > DENTRO_MAX || o + 0x35 + 4 * (size_t)dentro + 4 > tam)
		return 0;
	camino = lee_u32(d + o + 0x35 + 4 * (size_t)dentro);
	if (camino > CAMINO_MAX)
		return 0;
	m = o + 0x45 + 4 * (size_t)dentro + 20 * (size_t)camino;
	if (m + 48 > tam)
		return 0;
	for (k = 0; k < 12; k++) {
		v[k] = ee_scn_f32(d + m, k);
		if (v[k] != v[k] || absoluto(v[k]) > 1.0e6f)
			return 0;
	}
	escala = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
	n1 = v[4] * v[4] + v[5] * v[5] + v[6] * v[6];
	if (escala < 0.99f || escala > 1.01f || n1 < 0.99f || n1 > 1.01f ||
		absoluto(v[0] * v[4] + v[1] * v[5] + v[2] * v[6]) > 0.02f)
		return 0;
	memset(u, 0, sizeof *u);
	u->fuera = lee_u32(d + o + 0x0a) == FUERA_DEL_MAPA && lee_u32(d + o + 0x0e) == FUERA_DEL_MAPA;
	if (!u->fuera && (v[3] < 0.0f || v[3] > 4000.0f || v[7] < 0.0f || v[7] > 4000.0f ||
		absoluto(v[11]) > 1000.0f))
		return 0;
	u->o.object_id = id;
	u->o.player = jugador;
	u->o.counter = lee_u32(d + o);
	u->o.cell_a = u->fuera ? 0 : lee_u32(d + o + 0x0a);
	u->o.cell_b = u->fuera ? 0 : lee_u32(d + o + 0x0e);
	u->o.serial = lee_u32(d + o + 0x12) & 0xffffffu;
	if (!u->fuera) {
		u->o.x = v[3];
		u->o.y = v[7];
		u->o.z = v[11];
	}
	for (k = 0; k < 9; k++)
		u->o.rot[k] = v[k + k / 3];
	u->o.offset = o;
	u->n_dentro = dentro;
	for (k = 0; k < dentro && k < EE_SCN_DENTRO_MAX; k++)
		u->dentro[k] = lee_u32(d + o + 0x35 + 4 * k);
	return m + 48 - o;
}

int ee_scn_get_units(const ee_scn *s, ee_scn_unidad **unidades, size_t *n_unidades)
{
	ee_scn_world w;
	ee_scn_player jugadores[EE_SCN_MAX_PLAYERS];
	unsigned char ids[512];
	size_t capacidad = 0, n = 0, scan;
	ee_scn_unidad *lista = NULL;
	uint32_t i;
	int n_jugadores = 0, j;

	if (unidades)
		*unidades = NULL;
	if (n_unidades)
		*n_unidades = 0;
	if (!unidades || !n_unidades || busca_mundo(s, &w) != 0)
		return -1;
	memset(ids, 0, sizeof ids);
	for (i = 0, scan = 0x40; i < w.n_records; i++, scan += 76 + (size_t)lee_u32(w.data + scan + 4)) {
		uint32_t id = lee_u32(w.data + scan);

		if (id < 4096)
			ids[id >> 3] |= (unsigned char)(1u << (id & 7u));
	}
	if (ee_scn_get_players(s, jugadores, EE_SCN_MAX_PLAYERS, &n_jugadores) != 0)
		return -1;
	/* el mundo acaba donde empieza la tabla del primer jugador, que va antes de su cola */
	for (j = 0; j <= n_jugadores; j++) {
		const unsigned char *d = w.data + (j ? jugadores[j - 1].queue_offset : w.object_start);
		size_t tam = j ? jugadores[j - 1].queue_size :
			(n_jugadores ? jugadores[0].queue_offset : w.size) - w.object_start, o;

		for (o = 0; o + EE_SCN_OBJECT_MIN <= tam; ) {
			ee_scn_unidad u;
			size_t largo = registro_de_unidad(d, tam, o, (uint32_t)j, ids, &u);

			if (!largo) {
				o++;
				continue;
			}
			if (n == 100000) {
				free(lista);
				return -1;
			}
			if (n == capacidad) {
				capacidad = capacidad ? capacidad * 2 : 64;
				lista = (ee_scn_unidad *)ee_realloc(lista, capacidad * sizeof *lista);
			}
			lista[n++] = u;
			o += largo;
		}
	}
	*unidades = lista;
	*n_unidades = n;
	return 0;
}

/* Tabla de tecnologias de la cola de un jugador, con las epocas y los recursos detras:
 *   u8 1, u32 epocas (14 o 15), u32 1 o 2, u32 cuenta, cuenta - 1 filas de 7 bytes (id u32 y
 *   tres marcas), u32 epoca actual, 3 bytes, epoca actual, inicial y final (u32), un u32 por
 *   epoca, 16 bytes y los cinco recursos (u32).
 * Devuelve cuantos sitios de la cola cumplen todo eso: solo vale si es uno. */
static int estado_en_cola(const unsigned char *cola, size_t tam, ee_scn_inicio *out)
{
	int hallados = 0;
	size_t o;

	for (o = 0; o + 13 <= tam; o++) {
		uint32_t n_epocas, cuenta, n, i;
		size_t e, k;
		int malo = 0;

		if (cola[o] != 1)
			continue;
		n_epocas = lee_u32(cola + o + 1);
		if ((n_epocas != 14 && n_epocas != 15) || lee_u32(cola + o + 5) < 1 || lee_u32(cola + o + 5) > 2)
			continue;
		cuenta = lee_u32(cola + o + 9);
		if (cuenta < 1 || cuenta - 1 > EE_SCN_TECNOLOGIAS_MAX)
			continue;
		n = cuenta - 1;
		e = o + 13 + 7 * (size_t)n;
		k = e + 19 + 4 * (size_t)n_epocas;
		if (k + 36 > tam)
			continue;
		for (i = 0; i < n && !malo; i++) {
			const unsigned char *f = cola + o + 13 + 7 * (size_t)i;

			malo = f[4] > 1 || f[5] > 1 || f[6] > 1;
		}
		if (malo || lee_u32(cola + e) >= n_epocas || lee_u32(cola + e + 11) >= n_epocas ||
			lee_u32(cola + e + 15) >= n_epocas)
			continue;
		if (hallados++)
			continue;
		out->n_epocas = n_epocas;
		out->epoca = lee_u32(cola + e);
		out->epoca_inicial = lee_u32(cola + e + 11);
		out->epoca_final = lee_u32(cola + e + 15);
		out->ajuste_poblacion = (int32_t)lee_u32(cola + k);
		for (i = 0; i < 5; i++)
			out->recursos[i] = lee_u32(cola + k + 16 + 4 * (size_t)i);
		out->n_tecnologias = n;
		for (i = 0; i < n; i++) {
			const unsigned char *f = cola + o + 13 + 7 * (size_t)i;

			out->tecnologias[i].id = lee_u32(f);
			out->tecnologias[i].marcas = (unsigned char)(f[4] | f[5] << 1 | f[6] << 2);
		}
	}
	return hallados;
}

int ee_scn_get_inicio(const ee_scn *s, ee_scn_inicio *inicio, int max_inicio, int *n_inicio)
{
	ee_scn_player jugadores[EE_SCN_MAX_PLAYERS];
	ee_scn_world w;
	int n = 0, i;

	if (n_inicio)
		*n_inicio = 0;
	if (!inicio || max_inicio <= 0 || !n_inicio || busca_mundo(s, &w) != 0 ||
		ee_scn_get_players(s, jugadores, EE_SCN_MAX_PLAYERS, &n) != 0 || n > max_inicio)
		return -1;
	for (i = 0; i < n; i++) {
		memset(&inicio[i], 0, sizeof inicio[i]);
		inicio[i].player = jugadores[i].player;
		if (estado_en_cola(w.data + jugadores[i].queue_offset, jugadores[i].queue_size,
			&inicio[i]) != 1)
			return -1;
	}
	*n_inicio = n;
	return 0;
}

/* El bloque acaba en f32 0,35, f32 1, u32 limite, f32 1,5 y unas marcas: medido en los 63. */
uint32_t ee_scn_get_limite(const ee_scn *s)
{
	static const unsigned char antes[8] = { 0x33, 0x33, 0xb3, 0x3e, 0, 0, 0x80, 0x3f };
	static const unsigned char detras[4] = { 0, 0, 0xc0, 0x3f };
	uint32_t limite = 0;
	int b, hallados = 0;
	size_t i;

	for (b = 0; s && b < s->n_blocks; b++) {
		const unsigned char *d = (const unsigned char *)s->block[b].data;

		if (!d || s->block[b].size > 1024) /* los otros son mucho mayores */
			continue;
		for (i = 0; i + 16 <= s->block[b].size; i++)
			if (!memcmp(d + i, antes, sizeof antes) && !memcmp(d + i + 12, detras, sizeof detras)) {
				limite = lee_u32(d + i + 8);
				hallados++;
			}
	}
	return hallados == 1 && limite >= 1 && limite <= 100000 ? limite : 0;
}
