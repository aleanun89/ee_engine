/* SPDX-License-Identifier: GPL-3.0-only */
/* ee-scn: inspecciona un escenario .scn (suelto o dentro de un .ssa) y
 * dibuja su terreno. */
#define _POSIX_C_SOURCE 200809L
#include "ee/cem.h"
#include "ee/economy.h"
#include "ee/ee.h"
#include "ee/escenario.h"
#include "ee/graphics.h"
#include "ee/guion.h"
#include "ee/img.h"
#include "ee/render.h"
#include "ee/scn.h"
#include "ee/skirmish.h"
#include "ee/ssa.h"
#include "ee/suelo.h"
#include "ee/terrain.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

static void usage(void)
{
	fprintf(stderr,
		"uso: ee-scn RUTA.scn COMANDO [argumentos]\n"
		"     ee-scn ARCHIVO.ssa RUTA.scn COMANDO [argumentos]\n"
		"     ee-scn ARCHIVO.ssa RUTA.scn objetos --assets data.ssa\n"
		"     ee-scn ARCHIVO.ssa RUTA.scn unidades|disparadores --assets data.ssa\n"
		"     ee-scn ARCHIVO.ssa RUTA.scn tipos|tiposv --assets data.ssa\n"
		"     ee-scn RUTA.scn mapa SALIDA.png tipos --assets data.ssa\n"
		"comandos:\n"
		"  info                  cabecera, bloques y estructura del terreno\n"
		"  disparadores          el guion: disparadores, objetos, zonas y textos; con\n"
		"                        --assets, tambien el nombre de cada clase\n"
		"  inicio                epocas, recursos y tecnologias con que empieza cada jugador\n"
		"  alturas               rejilla de vertices (ancho+1 x alto+1), en milesimas\n"
		"  celdas                rejilla de celdas (ancho x alto), en milesimas\n"
		"  tipos                 rejilla de tipos de terreno de las celdas\n"
		"  tiposv                rejilla de tipos de terreno de los vertices\n"
		"  objetos               instancias del bloque mundo con firma reconocida;\n"
		"                        con --assets, tambien grafico, modelo y textura de cada tipo\n"
		"  unidades              unidades y edificios de cada jugador, con su posicion;\n"
		"                        con --assets, tambien el nombre y si el objeto es estatico\n"
		"  jugadores             nombre, color y alianzas de cada jugador\n"
		"  partida [N]           quien es cada uno en una partida de N jugadores\n"
		"  arboles               instancias de palmeras reconocidas en el bloque mundo\n"
		"  mapa SALIDA.png [alturas|tipos] [--assets data.ssa [--also base-data.ssa]]\n"
		"                        dibuja el terreno en perspectiva; con \"alturas\"\n"
		"                        usa un color plano y con \"tipos\" (por defecto)\n"
		"                        colorea por tipo; --assets pone las texturas, el agua\n"
		"                        y las transiciones de ee-play\n");
	exit(2);
}

/* Lee el .scn de un fichero suelto o de una entrada del .ssa. */
static int carga(const char *a1, const char *a2, void **data, size_t *size, char *etiqueta,
		size_t etiqueta_size)
{
	if (a2) {
		ee_ssa ssa;
		int idx;

		if (ee_ssa_open(&ssa, a1) != 0)
			ee_fatal("no se pudo abrir '%s'", a1);
		idx = ee_ssa_find(&ssa, a2);
		if (idx < 0)
			ee_fatal("no se encontro '%s' en '%s'", a2, a1);
		if (ee_ssa_read(&ssa, (uint32_t)idx, data, size) != 0)
			ee_fatal("no se pudo leer '%s'", a2);
		snprintf(etiqueta, etiqueta_size, "%s", ssa.entries[idx].path);
		ee_ssa_close(&ssa);
	} else {
		FILE *f = fopen(a1, "rb");
		off_t n = -1;
		size_t got;

		if (!f)
			ee_fatal("no se pudo abrir '%s'", a1);
		/* fseeko/ftello: en 32 bits `long` no llega a ficheros de mas de 2 GB */
		if (fseeko(f, 0, SEEK_END) != 0 || (n = ftello(f)) <= 0 ||
			fseeko(f, 0, SEEK_SET) != 0 || (uintmax_t)n > (uintmax_t)SIZE_MAX) {
			fclose(f);
			ee_fatal("no se pudo medir '%s'", a1);
		}
		*data = ee_malloc((size_t)n);
		got = fread(*data, 1, (size_t)n, f);
		fclose(f);
		if (got != (size_t)n)
			ee_fatal("lectura incompleta de '%s'", a1);
		*size = (size_t)n;
		snprintf(etiqueta, etiqueta_size, "%s", a1);
	}
	return 0;
}

static void imprime_bloque(const ee_scn *s, int i)
{
	const ee_scn_block *b = &s->block[i];
	const unsigned char *d = (const unsigned char *)b->data;
	size_t k;

	printf("  bloque %d: 0x%06lx  %lu bytes  u32:", i + 1, (unsigned long)b->offset,
		(unsigned long)b->size);
	for (k = 0; k < 4 && (k + 1) * 4 <= b->size; k++)
		printf(" %u", ee_scn_u32(d, k));
	printf("\n");
}

/* Cuenta, en un rango de registros, cuantos tienen cada campo distinto de
 * cero, y el rango del flotante del campo 0 (si `flotante`; en la segunda capa
 * los registros no son flotantes y no tiene sentido). */
static void resumen_rango(const ee_scn_terrain *t, size_t desde, size_t hasta, const char *nombre,
		int flotante)
{
	size_t usados[EE_SCN_RECORD_FIELDS];
	size_t i, k, con_datos = 0;
	float minimo = 0.0f, maximo = 0.0f;
	int primero = 1;

	memset(usados, 0, sizeof usados);
	for (i = desde; i < hasta && i < t->n_records; i++) {
		const unsigned char *r = t->records + i * EE_SCN_RECORD;
		int algo = 0;

		for (k = 0; k < EE_SCN_RECORD_FIELDS; k++) {
			if (ee_scn_u32(r, k) != 0) {
				usados[k]++;
				algo = 1;
			}
		}
		if (algo)
			con_datos++;
		{
			float f = ee_scn_f32(r, 0);

			if (primero) {
				minimo = maximo = f;
				primero = 0;
			} else {
				if (f < minimo)
					minimo = f;
				if (f > maximo)
					maximo = f;
			}
		}
	}
	printf("  %s: registros %lu..%lu (%lu), con algun campo: %lu\n", nombre,
		(unsigned long)desde, (unsigned long)(hasta ? hasta - 1 : 0),
		(unsigned long)(hasta - desde), (unsigned long)con_datos);
	printf("    campos con datos:");
	for (k = 0; k < EE_SCN_RECORD_FIELDS; k++)
		printf(" c%02lu=%lu", (unsigned long)(k * 4), (unsigned long)usados[k]);
	printf("\n");
	if (flotante)
		printf("    campo 0 como flotante: min %.4f  max %.4f\n", minimo, maximo);
}

/* Valor de la segunda capa en una celda o en un vertice de la rejilla ancho x
 * alto, que son los dos centros de celdas del rombo. */
static uint16_t tipo_en(const ee_scn_terrain *t, const uint16_t *tipos, size_t i, int vertices)
{
	size_t fila = (size_t)t->width + (vertices ? 1 : 0), d = vertices ? 0 : 1;

	return tipos[(2 * (i / fila) + d) * (2 * (size_t)t->width + 1) + 2 * (i % fila) + d];
}

/* Resumen de la segunda capa: cuantos valores hay de cada identificador de tipo
 * y si el estado del agua (byte alto) cuadra con las alturas. */
static void info_capa2(const ee_scn_terrain *t)
{
	size_t cuenta[256];
	size_t i, n, hundidos = 0, con_bit = 0, cuadran = 0, orilla = 0;
	int id;

	if (!t->types) {
		printf("  segunda capa (tipos): no disponible\n");
		return;
	}
	/* un valor por vertice, en el mismo orden que las alturas */
	n = t->n_samples;
	memset(cuenta, 0, sizeof cuenta);
	for (i = 0; i < n; i++) {
		unsigned v = t->types[2 * i] | ((unsigned)t->types[2 * i + 1] << 8);
		int hundido = ee_scn_f32(t->records + i * EE_SCN_RECORD, 0) < 0.0f;
		int bit = (int)((v >> 8) & 1u);

		cuenta[v & 0xffu]++;
		hundidos += (size_t)hundido;
		con_bit += (size_t)bit;
		cuadran += hundido == bit;
		orilla += bit && ((v >> 9) & 15u);
	}
	printf("  segunda capa (tipos): %lu valores de 16 bits, uno por vertice\n",
		(unsigned long)n);
	printf("    identificadores:");
	for (id = 0; id < 256; id++)
		if (cuenta[id])
			printf(" %d=%lu", id, (unsigned long)cuenta[id]);
	printf("\n");
	printf("    agua: %lu vertices con el bit y %lu con altura negativa (coinciden %lu de %lu); "
		"%lu de orilla\n", (unsigned long)con_bit, (unsigned long)hundidos,
		(unsigned long)cuadran, (unsigned long)n, (unsigned long)orilla);
}

static void info_terreno(const ee_scn *s)
{
	ee_scn_terrain t;

	if (ee_scn_get_terrain(s, &t) != 0) {
		printf("terreno: no disponible\n");
		return;
	}
	printf("terreno: %u x %u (version %u), %lu celdas, %lu registros de %u bytes\n",
		t.width, t.height, t.version, (unsigned long)t.n_cells, (unsigned long)t.n_records,
		EE_SCN_RECORD);
	printf("  rombo del juego: %lu vertices con altura (capa 1) y tipo (capa 2)\n",
		(unsigned long)t.n_samples);
	printf("  segunda capa en el registro %lu (%lu registros)\n",
		(unsigned long)t.layer2, (unsigned long)t.n_layer2);
	resumen_rango(&t, 0, t.n_samples, "capa de alturas", 1);
	/* los registros que quedan tras la cabecera de la segunda capa son los bytes
	 * del array de tipos, no registros de 44 bytes: no se resumen como tales */
	info_capa2(&t);
}

/* Imprime una rejilla de alturas derivada de la capa 1: la de los vertices de
 * la rejilla (ancho+1 x alto+1) o la de los centros de celda (ancho x alto). */
static void imprime_rejilla(const ee_scn_terrain *t, int vertices)
{
	size_t ancho = vertices ? (size_t)t->width + 1 : t->width;
	size_t alto = vertices ? (size_t)t->height + 1 : t->height;
	size_t x, y;

	printf("rejilla de %s %lu x %lu (alturas en milesimas)\n",
		vertices ? "vertices" : "celdas", (unsigned long)ancho, (unsigned long)alto);
	for (y = 0; y < alto; y++) {
		for (x = 0; x < ancho; x++) {
			size_t i = y * ancho + x;
			float f = vertices ? ee_scn_vertex_height(t, i) : ee_scn_cell_height(t, i);

			printf("%6d", (int)(f * 1000.0f + (f < 0 ? -0.5f : 0.5f)));
		}
		printf("\n");
	}
}

/* Imprime una rejilla de identificadores de tipo de terreno. */
static void imprime_tipos(const ee_scn_terrain *t, const uint16_t *tipos, int vertices)
{
	size_t ancho = vertices ? (size_t)t->width + 1 : t->width;
	size_t alto = vertices ? (size_t)t->height + 1 : t->height;
	size_t x, y;

	printf("rejilla de tipos %s %lu x %lu (identificador de terreno)\n",
		vertices ? "de vertices" : "de celdas", (unsigned long)ancho, (unsigned long)alto);
	for (y = 0; y < alto; y++) {
		for (x = 0; x < ancho; x++) {
			size_t i = y * ancho + x;

			printf("%4u", ee_scn_type_id(tipo_en(t, tipos, i, vertices)));
		}
		printf("\n");
	}
}

static void cmd_rejilla(void *data, size_t size, const char *etiqueta, int vertices)
{
	ee_scn s;
	ee_scn_terrain t;

	if (ee_scn_load(data, size, &s) != 0)
		ee_fatal("'%s' no parece un escenario .scn", etiqueta);
	if (ee_scn_get_terrain(&s, &t) != 0)
		ee_fatal("'%s' no tiene bloque de terreno", etiqueta);
	imprime_rejilla(&t, vertices);
	ee_scn_free(&s);
}

static void imprime_leyenda_tipos(const ee_scn_terrain *t, const uint16_t *tipos, int vertices,
		const ee_terrain_db *terrain_db)
{
	unsigned char seen[256] = { 0 };
	size_t i, count = vertices ? (size_t)(t->width + 1) * (t->height + 1) : t->n_cells;

	if (!terrain_db)
		return;
	for (i = 0; i < count; i++)
		seen[ee_scn_type_id(tipo_en(t, tipos, i, vertices))] = 1;
	printf("asociaciones de dbterrain.dat:\n");
	for (i = 0; i < sizeof seen; i++)
		if (seen[i]) {
			const ee_terrain_entry *entry = ee_terrain_get(terrain_db, (uint32_t)i);
			if (entry)
				printf("  tipo %3lu: %-28s %s (%ux%u)\n", (unsigned long)i,
					entry->name, entry->path, entry->tiles_x, entry->tiles_y);
			else
				printf("  tipo %3lu: sin entrada de textura\n", (unsigned long)i);
		}
}

static void cmd_tipos(void *data, size_t size, const char *etiqueta, int vertices,
		const ee_terrain_db *terrain_db)
{
	ee_scn s;
	ee_scn_terrain t;
	uint16_t *tipos;

	if (ee_scn_load(data, size, &s) != 0)
		ee_fatal("'%s' no parece un escenario .scn", etiqueta);
	if (ee_scn_get_terrain(&s, &t) != 0)
		ee_fatal("'%s' no tiene bloque de terreno", etiqueta);
	tipos = ee_terrain_types(&t);
	if (!tipos)
		ee_fatal("'%s' no tiene segunda capa de tipos", etiqueta);
	imprime_tipos(&t, tipos, vertices);
	imprime_leyenda_tipos(&t, tipos, vertices, terrain_db);
	free(tipos);
	ee_scn_free(&s);
}

static int carga_terrenos(const char *path, ee_terrain_db *db)
{
	ee_ssa archive;
	int rc;

	if (ee_ssa_open(&archive, path) != 0)
		return -1;
	rc = ee_terrain_load(&archive, db);
	ee_ssa_close(&archive);
	return rc;
}

static void cmd_info(void *data, size_t size, const char *etiqueta)
{
	ee_scn s;
	int i;

	if (ee_scn_load(data, size, &s) != 0)
		ee_fatal("'%s' no parece un escenario .scn", etiqueta);
	printf("%s: %lu bytes (declara %u)\n", etiqueta, (unsigned long)size, s.declared_size);
	printf("  nombre: %s\n", s.name);
	printf("  descripcion: %s\n", s.description);
	printf("  marcador: %u\n", s.marker);
	printf("  nombres: %.400s\n", s.names);
	printf("  cabecera leida: %lu bytes\n", (unsigned long)s.header_size);
	printf("  bloques PK01: %d (fallidos: %d)\n", s.n_blocks, s.n_failed);
	for (i = 0; i < s.n_blocks; i++)
		imprime_bloque(&s, i);
	info_terreno(&s);
	ee_scn_free(&s);
}

static const char *nombre_de_objeto(uint32_t id, void *contexto)
{
	const ee_economy_object *def = ee_economy_get((const ee_economy_db *)contexto, id);

	return def ? def->name : "?";
}

/* El guion entero: disparadores, objetos, zonas y textos (include/ee/guion.h). */
static void cmd_disparadores(void *data, size_t size, const char *etiqueta,
		ee_economy_db *economia)
{
	ee_scn s;
	ee_guion g;
	char error[160];

	if (ee_scn_load(data, size, &s) != 0)
		ee_fatal("'%s' no parece un escenario .scn", etiqueta);
	switch (ee_guion_de_escenario(&s, &g, error, sizeof error)) {
	case 1:
		break;
	case 0:
		ee_fatal("'%s' no trae guion", etiqueta);
		break;
	default:
		ee_fatal("'%s': el guion no se entiende: %s", etiqueta, error);
	}
	printf("%s: guion de %lu bytes, leido entero: %u disparadores, %u condiciones, %u efectos, "
		"%u objetos y %u zonas\n", etiqueta, (unsigned long)g.leidos, (unsigned)g.n_disparadores,
		(unsigned)g.n_condiciones, (unsigned)g.n_efectos, (unsigned)g.n_objetos, (unsigned)g.n_zonas);
	ee_guion_vuelca(stdout, &g, economia ? nombre_de_objeto : NULL, economia);
	ee_guion_libera(&g);
	ee_scn_free(&s);
}

/* Con que empieza cada jugador. */
static void cmd_inicio(void *data, size_t size, const char *etiqueta)
{
	ee_scn_inicio *inicio = (ee_scn_inicio *)ee_malloc(EE_SCN_MAX_PLAYERS * sizeof *inicio);
	ee_scn s;
	int n = 0, i;

	if (ee_scn_load(data, size, &s) != 0)
		ee_fatal("'%s' no parece un escenario .scn", etiqueta);
	if (ee_scn_get_inicio(&s, inicio, EE_SCN_MAX_PLAYERS, &n) != 0)
		ee_fatal("'%s' no trae el estado inicial de sus jugadores", etiqueta);
	for (i = 0; i < n; i++) {
		uint32_t k, hechas = 0, retiradas = 0;

		for (k = 0; k < inicio[i].n_tecnologias; k++) {
			hechas += (inicio[i].tecnologias[k].marcas & EE_SCN_TEC_HECHA) != 0;
			retiradas += (inicio[i].tecnologias[k].marcas & EE_SCN_TEC_RETIRADA) != 0;
		}
		printf("jugador %u: epoca %u (de %u a %u), comida %u madera %u piedra %u oro %u hierro %u, "
			"poblacion %+d, %u tecnologias hechas y %u retiradas\n", (unsigned)inicio[i].player,
			(unsigned)inicio[i].epoca + 1, (unsigned)inicio[i].epoca_inicial + 1,
			(unsigned)inicio[i].epoca_final + 1, (unsigned)inicio[i].recursos[0],
			(unsigned)inicio[i].recursos[1], (unsigned)inicio[i].recursos[2],
			(unsigned)inicio[i].recursos[3], (unsigned)inicio[i].recursos[4],
			(int)inicio[i].ajuste_poblacion, (unsigned)hechas, (unsigned)retiradas);
	}
	free(inicio);
	ee_scn_free(&s);
}

static void cmd_arboles(void *data, size_t size, const char *etiqueta)
{
	ee_scn s;
	ee_scn_palm_tree *trees = NULL;
	size_t n_trees = 0, i;
	uint32_t n_world = 0;
	static const uint32_t ids[] = { 353, 354, 355, 356, 357, 358 };
	size_t counts[sizeof ids / sizeof ids[0]] = { 0 };

	if (ee_scn_load(data, size, &s) != 0)
		ee_fatal("'%s' no parece un escenario .scn", etiqueta);
	if (ee_scn_get_palm_trees(&s, &trees, &n_trees, &n_world) != 0)
		ee_fatal("no se reconocio el bloque mundo de '%s'", etiqueta);
	for (i = 0; i < n_trees; i++) {
		size_t j;
		for (j = 0; j < sizeof ids / sizeof ids[0]; j++)
			if (trees[i].object_id == ids[j])
				counts[j]++;
	}
	printf("%s: elementos declarados en World %u; palmeras reconocidas %lu\n",
		etiqueta, n_world, (unsigned long)n_trees);
	for (i = 0; i < sizeof ids / sizeof ids[0]; i++)
		printf("  %3u %-16s %lu\n", ids[i], ee_scn_palm_tree_name(ids[i]),
			(unsigned long)counts[i]);
	for (i = 0; i < n_trees && i < 12; i++)
		printf("  muestra: id %u owner_raw=%u x_raw=%u y_raw=%u aux=%u (offset 0x%06lx)\n",
			trees[i].object_id, trees[i].owner_raw, trees[i].x_raw, trees[i].y_raw,
			trees[i].auxiliary_raw, (unsigned long)trees[i].offset);
	free(trees);
	ee_scn_free(&s);
}

static void cmd_objetos(void *data, size_t size, const char *etiqueta,
		const ee_economy_db *economy, const ee_graphics_db *graphics)
{
	ee_scn s;
	ee_scn_terrain terrain;
	ee_scn_object_placement *objects = NULL;
	size_t n_objects = 0, i, subtype300 = 0, subtype400 = 0, subtype500 = 0;
	size_t por_offset[21] = { 0 }; /* ID en +17, +21, ..., +97 */
	size_t cabeceras = 0, max_grupo = 0;
	uint32_t n_world = 0;
	size_t counts[4096];
	uint32_t id;
	int has_terrain;

	if (ee_scn_load(data, size, &s) != 0)
		ee_fatal("'%s' no parece un escenario .scn", etiqueta);
	if (ee_scn_get_object_placements(&s, &objects, &n_objects, &n_world) != 0)
		ee_fatal("no se reconocio el bloque mundo de '%s'", etiqueta);
	/* el terreno solo hace falta para comparar las escalas: sin el, el resto
	 * del inventario sigue siendo util */
	has_terrain = ee_scn_get_terrain(&s, &terrain) == 0;
	if (!has_terrain)
		ee_warn("no se reconocio el terreno de '%s'; se omiten las comparaciones de escala",
			etiqueta);
	memset(counts, 0, sizeof counts);
	for (i = 0; i < n_objects; i++) {
		counts[objects[i].object_id]++;
		if (objects[i].subtype_raw == 300)
			subtype300++;
		else if (objects[i].subtype_raw == 400)
			subtype400++;
		else if (objects[i].subtype_raw == 500)
			subtype500++;
		if (objects[i].id_offset >= 17 && objects[i].id_offset <= 97 &&
			(objects[i].id_offset - 17) % 4 == 0)
			por_offset[(objects[i].id_offset - 17) / 4]++;
		if (objects[i].group_size) {
			cabeceras++;
			if (objects[i].group_size > max_grupo)
				max_grupo = objects[i].group_size;
		}
	}
	printf("%s: elementos declarados en World %u; instancias con firma 0x301 %lu\n",
		etiqueta, n_world, (unsigned long)n_objects);
	printf("  subtipos observados en +9: 300=%lu 400=%lu 500=%lu\n",
		(unsigned long)subtype300, (unsigned long)subtype400, (unsigned long)subtype500);
	printf("  posicion del ID (elemento de id_offset+20 bytes):");
	for (i = 0; i < sizeof por_offset / sizeof por_offset[0]; i++)
		if (por_offset[i])
			printf(" +%lu=%lu", (unsigned long)(17 + 4 * i), (unsigned long)por_offset[i]);
	printf("\n");
	printf("  cabeceras de grupo: %lu; tamano de grupo maximo: %lu\n",
		(unsigned long)cabeceras, (unsigned long)max_grupo);
	if (has_terrain)
		printf("  terreno %u x %u; coordenadas en bruto X/Y: ", terrain.width, terrain.height);
	else
		printf("  terreno no reconocido; coordenadas en bruto X/Y: ");
	if (n_objects) {
		uint32_t min_x = objects[0].x_raw, max_x = objects[0].x_raw;
		uint32_t min_y = objects[0].y_raw, max_y = objects[0].y_raw;
		size_t dentro = 0;
		float x0 = 0.0f, x1 = 0.0f, y0 = 0.0f, y1 = 0.0f;

		for (i = 1; i < n_objects; i++) {
			if (objects[i].x_raw < min_x) min_x = objects[i].x_raw;
			if (objects[i].x_raw > max_x) max_x = objects[i].x_raw;
			if (objects[i].y_raw < min_y) min_y = objects[i].y_raw;
			if (objects[i].y_raw > max_y) max_y = objects[i].y_raw;
		}
		printf("%u..%u / %u..%u\n", min_x, max_x, min_y, max_y);
		if (!has_terrain) {
			printf("  sin terreno: no se comprueba el marco del juego\n");
		} else {
			/* el objeto esta en el centro de su celda del rombo */
			for (i = 0; i < n_objects; i++) {
				float x, y;

				ee_scn_world_to_cell(&terrain, (float)objects[i].x_raw + 0.5f,
					(float)objects[i].y_raw + 0.5f, &x, &y);
				if (x < -0.001f || y < -0.001f || x > (float)terrain.width + 0.001f ||
					y > (float)terrain.height + 0.001f)
					continue;
				if (!dentro) {
					x0 = x1 = x;
					y0 = y1 = y;
				} else {
					if (x < x0) x0 = x;
					if (x > x1) x1 = x;
					if (y < y0) y0 = y;
					if (y > y1) y1 = y;
				}
				dentro++;
			}
			printf("  marco del juego: dentro del terreno %lu/%lu; x %.1f..%.1f  y %.1f..%.1f\n",
				(unsigned long)dentro, (unsigned long)n_objects, x0, x1, y0, y1);
		}
	} else {
		printf("sin instancias\n");
	}
	for (id = 1; id < 4096; id++)
		if (counts[id]) {
			const ee_economy_object *object = ee_economy_get(economy, id);
			const char *name = object ? object->name : ee_scn_palm_tree_name(id);
			printf("  %3u %-30s %lu", id, name ? name : "(pendiente)",
				(unsigned long)counts[id]);
			if (object) {
				const ee_graphic *grafico = ee_graphics_get(graphics, object->graphic_id);

				printf("  grafico=%u recurso=%u cantidad=%.0f", object->graphic_id,
					object->resource_type, object->resource_amount);
				if (graphics)
					printf("  modelo=%s textura=%s",
						grafico && grafico->model[0] ? grafico->model : "(sin modelo)",
						grafico && grafico->texture[0] ? grafico->texture : "(sin textura)");
			}
			printf("\n");
		}
	free(objects);
	ee_scn_free(&s);
}

/* ---------------------------------------------------------------- terreno */

/* Unidades y edificios de los jugadores del bloque mundo. */
static void cmd_unidades(void *data, size_t size, const char *etiqueta,
		const ee_economy_db *economy)
{
	ee_scn s;
	ee_scn_terrain terrain;
	ee_scn_player players[EE_SCN_MAX_PLAYERS];
	ee_scn_player_object *objects = NULL;
	size_t n_objects = 0, i, coinciden = 0, con_z = 0;
	size_t counts[4096];
	size_t por_jugador[EE_SCN_MAX_PLAYERS + 1];
	int n_players = 0, has_terrain, j;
	uint32_t id;

	if (ee_scn_load(data, size, &s) != 0)
		ee_fatal("'%s' no parece un escenario .scn", etiqueta);
	if (ee_scn_get_player_objects(&s, &objects, &n_objects) != 0)
		ee_fatal("no se reconocieron las colas de jugador de '%s'", etiqueta);
	has_terrain = ee_scn_get_terrain(&s, &terrain) == 0;
	memset(counts, 0, sizeof counts);
	memset(por_jugador, 0, sizeof por_jugador);
	for (i = 0; i < n_objects; i++) {
		if (objects[i].object_id < 4096)
			counts[objects[i].object_id]++;
		if (objects[i].player <= EE_SCN_MAX_PLAYERS)
			por_jugador[objects[i].player]++;
	}
	if (ee_scn_get_players(&s, players, EE_SCN_MAX_PLAYERS, &n_players) != 0)
		n_players = 0;
	printf("%s: %d jugadores; %lu unidades y edificios\n", etiqueta, n_players,
		(unsigned long)n_objects);
	for (j = 0; j < n_players; j++)
		printf("  P%-2d %-32s cola %6lu bytes, %lu objetos\n", players[j].player,
			players[j].name, (unsigned long)players[j].queue_size,
			(unsigned long)por_jugador[players[j].player]);
	{
		size_t distintos = 0;

		for (id = 0; id < 4096; id++)
			if (counts[id])
				distintos++;
		printf("  objetos distintos: %lu\n", (unsigned long)distintos);
		for (id = 0; id < 4096; id++) {
			const ee_economy_object *object;

			if (!counts[id])
				continue;
			object = ee_economy_get(economy, id);
			printf("  %4u %-32s %lu", id, object ? object->name : "(sin datos)",
				(unsigned long)counts[id]);
			if (object)
				printf("  %s", object->population ? "movil" : "estatico");
			printf("\n");
		}
	}
	for (i = 0; i < n_objects; i++) {
		const ee_scn_player_object *o = &objects[i];
		const ee_economy_object *object = ee_economy_get(economy, o->object_id);
		float x = 0.0f, y = 0.0f, altura = 0.0f;

		if (has_terrain) {
			ee_scn_world_to_cell(&terrain, o->x, o->y, &x, &y);
			altura = ee_scn_height_at(&terrain, x, y);
			con_z++;
			if (altura - o->z < 0.01f && o->z - altura < 0.01f)
				coinciden++;
		}
		printf("  P%-2d id=%4d %-28s celda=(%u,%u) pos=(%.3f, %.3f, %.3f)",
			o->player, o->object_id, object ? object->name : "?",
			o->cell_a, o->cell_b, o->x, o->y, o->z);
		if (has_terrain)
			printf("  rejilla=(%.2f, %.2f) altura=%.3f", x, y, altura);
		printf("\n");
	}
	if (has_terrain && con_z)
		printf("  z del registro frente a la altura del terreno: %lu de %lu coinciden "
			"(|diferencia| < 0,01)\n", (unsigned long)coinciden, (unsigned long)con_z);
	free(objects);
	ee_scn_free(&s);
}

/* Nombre, color y alianzas de los jugadores. */
static void cmd_jugadores(void *data, size_t size, const char *etiqueta)
{
	ee_scn s;
	ee_scn_bando b[EE_SCN_MAX_PLAYERS];
	int n = 0, i, j;

	if (ee_scn_load(data, size, &s) != 0)
		ee_fatal("'%s' no parece un escenario .scn", etiqueta);
	if (ee_scn_get_bandos(&s, b, EE_SCN_MAX_PLAYERS, &n) != 0)
		ee_fatal("no se reconocieron los bandos de '%s'", etiqueta);
	printf("%s: %d jugadores\n", etiqueta, n);
	for (i = 0; i < n; i++) {
		char *nombre = ee_latin1_to_utf8(b[i].name, strlen(b[i].name));
		int aliados = 0;

		printf("  P%-2d %-32s color %.2f %.2f %.2f  %5lu objetos  aliados:", (int)b[i].player, nombre,
			b[i].color[0], b[i].color[1], b[i].color[2], (unsigned long)b[i].n_objects);
		for (j = 1; j <= n; j++)
			if (j != (int)b[i].player && b[i].relacion[j] == EE_SCN_ALIADO) {
				printf(" P%d", j);
				aliados++;
			}
		printf("%s\n", aliados ? "" : " ninguno");
		free(nombre);
	}
	ee_scn_free(&s);
}

/* Como se reparten los jugadores en una partida de `tope` sitios. */
static void cmd_partida(void *data, size_t size, const char *etiqueta, int tope)
{
	ee_scn s;
	ee_escenario_reparto r;
	ee_colores paleta, colores;
	int j, k;

	if (ee_scn_load(data, size, &s) != 0)
		ee_fatal("'%s' no parece un escenario .scn", etiqueta);
	if (ee_escenario_reparte(&s, tope, &r) != 0)
		ee_fatal("'%s' no tiene objetos de ningun jugador", etiqueta);
	ee_colores_propios(&paleta);
	ee_escenario_colores(&r, &paleta, &colores);
	printf("%s: %d en la partida%s%s\n", etiqueta, r.n, r.con_bandos ? "" : "; el mapa no dice los bandos",
		r.sin_enemigos ? "; el mapa no le da enemigos al jugador 1" : "");
	for (k = 0; k < r.n; k++) {
		char *nombre = ee_latin1_to_utf8(r.nombre[k], strlen(r.nombre[k]));

		printf("  %d  %-32s color %06lx %5lu objetos  del mapa:", k + 1, nombre,
			(unsigned long)colores.color[k], (unsigned long)r.objetos[k]);
		for (j = 1; j <= EE_SCN_MAX_PLAYERS; j++)
			if (r.sitio[j] == k)
				printf(" P%d", j);
		printf("%s", r.jugador[k] ? "" : " nadie");
		if (r.epoca[k] >= 0)
			printf("  plan hasta la epoca %d", r.epoca[k] + 1);
		printf("  aliados:");
		for (j = 0; j < r.n; j++)
			if (j != k && r.relacion[k][j] == EE_REL_ALIADO)
				printf(" %d", j + 1);
		printf("\n");
		free(nombre);
	}
	ee_scn_free(&s);
}

#define MAPA_ANCHO 1200
#define MAPA_ALTO 800

/* Paleta de 16 colores de depuracion para los tipos de terreno. El color se
 * asigna por orden de frecuencia, de modo que los tipos presentes en el mapa
 * salen con colores distintos y la imagen es reproducible. No son los colores
 * del juego: solo sirven para distinguir los tipos. */
static const unsigned char paleta[16][3] = {
	{ 86, 140, 62 },	{ 60, 96, 150 },	{ 214, 178, 96 }, { 168, 112, 60 },
	{ 190, 60, 50 },	{ 100, 160, 200 }, { 150, 190, 90 }, { 110, 80, 130 },
	{ 200, 150, 110 }, { 70, 70, 90 },	{ 180, 200, 210 }, { 140, 110, 70 },
	{ 40, 110, 90 },	{ 232, 220, 180 }, { 120, 120, 120 }, { 240, 240, 240 }
};

/* Calcula el color de cada identificador de tipo presente en las celdas, por
 * orden de frecuencia (y por identificador en caso de empate), y lo imprime. */
static void colores_de_tipo(const ee_scn_terrain *t, const uint16_t *tipos,
		unsigned char color[256][3], size_t cuenta[256])
{
	size_t i;
	unsigned orden[256];
	unsigned n = 0, a, b;

	memset(cuenta, 0, sizeof(size_t) * 256);
	for (i = 0; i < t->n_cells; i++)
		cuenta[ee_scn_type_id(tipo_en(t, tipos, i, 0))]++;
	for (a = 0; a < 256; a++)
		if (cuenta[a])
			orden[n++] = a;
	/* ordenacion por frecuencia descendente; empates por identificador */
	for (a = 1; a < n; a++) {
		unsigned v = orden[a];

		b = a;
		while (b > 0 && (cuenta[orden[b - 1]] < cuenta[v] ||
				 (cuenta[orden[b - 1]] == cuenta[v] && orden[b - 1] > v))) {
			orden[b] = orden[b - 1];
			b--;
		}
		orden[b] = v;
	}
	for (a = 0; a < n; a++) {
		unsigned id = orden[a];

		memcpy(color[id], paleta[a % 16], 3);
		printf("  tipo %3u: %6lu celdas  color #%02x%02x%02x\n", id,
			(unsigned long)cuenta[id], color[id][0], color[id][1], color[id][2]);
	}
}


/* Rellena la rejilla de vertices del terreno: posicion (x, y, altura) y normal
 * por diferencias centrales. */
static ee_cem_vertex *construye_vertices(const ee_scn_terrain *t)
{
	size_t vw = (size_t)t->width + 1, vh = (size_t)t->height + 1;
	size_t x, y;
	ee_cem_vertex *v = ee_calloc(vw * vh, sizeof *v);

	for (y = 0; y < vh; y++)
		for (x = 0; x < vw; x++) {
			size_t i = y * vw + x;

			v[i].f[0] = (float)x;
			v[i].f[1] = (float)y;
			v[i].f[2] = ee_scn_vertex_height(t, i);
			v[i].f[6] = (float)x;
			v[i].f[7] = (float)y;
		}
	for (y = 0; y < vh; y++)
		for (x = 0; x < vw; x++) {
			size_t i = y * vw + x;
			size_t xl = x > 0 ? x - 1 : x, xr = x + 1 < vw ? x + 1 : x;
			size_t yu = y > 0 ? y - 1 : y, yd = y + 1 < vh ? y + 1 : y;
			float dx = (v[y * vw + xr].f[2] - v[y * vw + xl].f[2]) / (float)(xr - xl);
			float dy = (v[yd * vw + x].f[2] - v[yu * vw + x].f[2]) / (float)(yd - yu);
			float nx = -dx, ny = -dy, nz = 1.0f;
			float l = sqrtf(nx * nx + ny * ny + nz * nz);

			v[i].f[3] = nx / l;
			v[i].f[4] = ny / l;
			v[i].f[5] = nz / l;
		}
	return v;
}

/* Indices de las celdas marcadas en `sel` (NULL = todas): dos triangulos por
 * celda. Devuelve el numero de triangulos en *n_tris. */
static uint32_t *construye_indices(const ee_scn_terrain *t, const unsigned char *sel,
		uint32_t *n_tris)
{
	size_t vw = (size_t)t->width + 1;
	size_t x, y, n = 0;
	uint32_t *idx = ee_malloc(t->n_cells * 6 * sizeof *idx);

	for (y = 0; y < t->height; y++)
		for (x = 0; x < t->width; x++) {
			size_t c = y * t->width + x;
			uint32_t v00, v10, v01, v11;

			if (sel && !sel[c])
				continue;
			v00 = (uint32_t)(y * vw + x);
			v10 = v00 + 1;
			v01 = v00 + (uint32_t)vw;
			v11 = v01 + 1;
			idx[n++] = v00;
			idx[n++] = v10;
			idx[n++] = v11;
			idx[n++] = v00;
			idx[n++] = v11;
			idx[n++] = v01;
		}
	*n_tris = (uint32_t)(n / 3);
	return idx;
}

/* Prepara un ee_cem sintetico que apunta a los vertices e indices dados. */
static void prepara_malla(ee_cem *m, ee_cem_vertex *verts, uint32_t n_verts, uint32_t *idx,
		uint32_t n_tris)
{
	memset(m, 0, sizeof *m);
	m->verts = verts;
	m->n_verts = n_verts;
	m->indices = idx;
	m->n_indices = n_tris * 3;
	m->n_lods = 1;
	m->lod_tris[0] = n_tris;
	m->lod_main[0] = n_tris;
	m->lod_index = ee_calloc(EE_CEM_MAX_LODS, sizeof *m->lod_index);
	m->lod_index[0] = 0;
	m->has_mesh = 1;
}

static void dibuja_malla(ee_framebuffer *fb, const ee_camera *cam, const ee_cem *m,
		const unsigned char color[3])
{
	ee_draw d;

	memset(&d, 0, sizeof d);
	d.mesh = m;
	d.lod = 0;
	ee_mat4_identity(&d.model);
	d.tex = NULL;
	d.uv_a = d.uv_b = -1;
	d.color[0] = color[0];
	d.color[1] = color[1];
	d.color[2] = color[2];
	d.color[3] = 255;
	d.blend = EE_BLEND_OPAQUE;
	d.cull = EE_CULL_NONE;
	ee_render_draw(fb, &d, cam);
}

/* 1 si todos los vertices caen dentro del margen (en coordenadas de pantalla
 * normalizadas, -1..1) con esa camara. */
static int cabe(const ee_camera *cam, const ee_cem_vertex *verts, size_t n_verts, float aspecto,
		float margen)
{
	ee_mat4 view, proj;
	size_t i;

	ee_view_matrix(cam, &view);
	ee_proj_matrix(cam, aspecto, &proj);
	for (i = 0; i < n_verts; i++) {
		const float *f = verts[i].f;
		float vx = view.m[0] * f[0] + view.m[1] * f[1] + view.m[2] * f[2] + view.m[3];
		float vy = view.m[4] * f[0] + view.m[5] * f[1] + view.m[6] * f[2] + view.m[7];
		float vz = view.m[8] * f[0] + view.m[9] * f[1] + view.m[10] * f[2] + view.m[11];
		float w = -vz;

		if (w <= 1.0e-4f)
			return 0;
		if (fabsf(proj.m[0] * vx / w) > margen || fabsf(proj.m[5] * vy / w) > margen)
			return 0;
	}
	return 1;
}

static void cmd_mapa(void *data, size_t size, const char *etiqueta, const char *salida,
		const char *modo, ee_ssa *assets, ee_ssa *reserva)
{
	static const unsigned char fondo[3] = { 24, 28, 36 };
	ee_scn s;
	ee_scn_terrain t;
	ee_framebuffer fb;
	ee_camera cam;
	ee_image img;
	ee_cem_vertex *verts;
	size_t vw, vh, i, cubiertos = 0;
	int por_tipos;
	uint32_t n_verts;

	if (ee_scn_load(data, size, &s) != 0)
		ee_fatal("'%s' no parece un escenario .scn", etiqueta);
	if (ee_scn_get_terrain(&s, &t) != 0)
		ee_fatal("'%s' no tiene bloque de terreno", etiqueta);
	por_tipos = !modo || !strcmp(modo, "tipos");
	if (por_tipos && !t.types)
		ee_fatal("'%s' no tiene segunda capa de tipos", etiqueta);
	if (modo && strcmp(modo, "tipos") && strcmp(modo, "alturas"))
		usage();

	vw = (size_t)t.width + 1;
	vh = (size_t)t.height + 1;
	n_verts = (uint32_t)(vw * vh);
	verts = construye_vertices(&t);

	if (ee_fb_init(&fb, MAPA_ANCHO, MAPA_ALTO) != 0)
		ee_fatal("no se pudo crear el bufer de %d x %d", MAPA_ANCHO, MAPA_ALTO);
	ee_fb_clear(&fb, fondo[0], fondo[1], fondo[2]);

	/* camara en perspectiva, por encima y en diagonal, mirando al centro; la
	 * distancia se ajusta para que todo el terreno entre en la imagen */
	{
		float cx = (float)t.width * 0.5f, cy = (float)t.height * 0.5f;
		float d = (float)(t.width > t.height ? t.width : t.height);
		float r = 0.5f * sqrtf((float)t.width * (float)t.width +
				       (float)t.height * (float)t.height);
		float dir[3] = { -0.30f, -0.95f, 0.85f };
		float l = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
		float lo = 1.05f * r, hi = 20.0f * d;
		int it;

		dir[0] /= l;
		dir[1] /= l;
		dir[2] /= l;
		cam.target[0] = cx;
		cam.target[1] = cy;
		cam.target[2] = 0.0f;
		cam.up[0] = 0.0f;
		cam.up[1] = 0.0f;
		cam.up[2] = 1.0f;
		cam.fov_deg = 45.0f;
		for (it = 0; it < 40; it++) {
			float mid = 0.5f * (lo + hi);

			cam.eye[0] = cx + dir[0] * mid;
			cam.eye[1] = cy + dir[1] * mid;
			cam.eye[2] = dir[2] * mid;
			cam.near_plane = 0.02f * mid;
			cam.far_plane = 4.0f * mid;
			if (cabe(&cam, verts, n_verts, (float)MAPA_ANCHO / (float)MAPA_ALTO, 0.94f))
				hi = mid;
			else
				lo = mid;
		}
		cam.eye[0] = cx + dir[0] * hi;
		cam.eye[1] = cy + dir[1] * hi;
		cam.eye[2] = dir[2] * hi;
		cam.near_plane = 0.02f * hi;
		cam.far_plane = 4.0f * hi;
	}

	if (!por_tipos) {
		static const unsigned char verde[3] = { 118, 148, 86 };
		ee_cem m;
		uint32_t n_tris;
		uint32_t *idx = construye_indices(&t, NULL, &n_tris);

		prepara_malla(&m, verts, n_verts, idx, n_tris);
		dibuja_malla(&fb, &cam, &m, verde);
		printf("modo alturas: %u triangulos\n", n_tris);
		free(idx);
		free(m.lod_index);
	} else if (assets) {
		ee_suelo suelo;
		ee_suelo_medida medida;

		if (ee_suelo_crea(&suelo, &t, assets, reserva) != 0)
			ee_fatal("no se pudieron cargar las texturas del terreno");
		ee_suelo_pinta(&suelo, &fb, &cam, 0.0f, &medida);
		printf("modo tipos: %lu triangulos en %u x %u celdas; %u texturas, %u bloques de %u\n",
			medida.triangulos, t.width, t.height, suelo.n_texturas, medida.bloques_dibujados,
			medida.bloques);
		ee_suelo_libera(&suelo);
	} else {
		unsigned char color[256][3];
		uint16_t *tipos = ee_terrain_types(&t);
		size_t cuenta[256];
		unsigned id;
		uint32_t total = 0;
		unsigned char *sel = ee_calloc(t.n_cells, 1);

		colores_de_tipo(&t, tipos, color, cuenta);
		for (id = 0; id < 256; id++) {
			size_t n_sel = 0;
			ee_cem m;
			uint32_t n_tris = 0;
			uint32_t *idx;

			for (i = 0; i < t.n_cells; i++) {
				sel[i] = (unsigned char)(ee_scn_type_id(tipo_en(&t, tipos, i, 0)) == id);
				n_sel += sel[i];
			}
			if (!n_sel)
				continue;
			idx = construye_indices(&t, sel, &n_tris);
			prepara_malla(&m, verts, n_verts, idx, n_tris);
			dibuja_malla(&fb, &cam, &m, color[id]);
			total += n_tris;
			free(idx);
			free(m.lod_index);
		}
		printf("modo tipos: %u triangulos en %u x %u celdas\n", total, t.width, t.height);
		free(tipos);
		free(sel);
	}

	for (i = 0; i < (size_t)MAPA_ANCHO * MAPA_ALTO; i++) {
		const unsigned char *p = fb.color + i * 4;

		if (p[0] != fondo[0] || p[1] != fondo[1] || p[2] != fondo[2])
			cubiertos++;
	}
	printf("pixeles de terreno: %lu de %d\n", (unsigned long)cubiertos, MAPA_ANCHO * MAPA_ALTO);

	img.width = fb.width;
	img.height = fb.height;
	img.px = fb.color;
	if (ee_image_write_png(&img, salida) != 0)
		ee_fatal("no se pudo escribir '%s'", salida);
	printf("escrito %s\n", salida);

	ee_fb_free(&fb);
	free(verts);
	ee_scn_free(&s);
}

/* ------------------------------------------------------------------ main */

static int es_comando(const char *s)
{
	return !strcmp(s, "info") || !strcmp(s, "disparadores") || !strcmp(s, "inicio") ||
		!strcmp(s, "alturas") || !strcmp(s, "celdas") ||
		!strcmp(s, "tipos") || !strcmp(s, "tiposv") || !strcmp(s, "objetos") ||
		!strcmp(s, "unidades") || !strcmp(s, "arboles") ||
		!strcmp(s, "jugadores") || !strcmp(s, "partida") ||
		!strcmp(s, "mapa");
}

int main(int argc, char **argv)
{
	void *data = NULL;
	size_t size = 0;
	char etiqueta[512];
	const char *a1, *a2 = NULL, *cmd;
	const char *assets_path = NULL, *also_path = NULL;
	const char *map_output = NULL, *map_mode = NULL;
	ee_economy_db economy;
	ee_graphics_db graphics;
	ee_ssa map_archive, also_archive;
	int has_economy = 0, has_graphics = 0;
	ee_terrain_db terrain_db;
	int has_terrain_db = 0, map_archive_open = 0;
	int resto;

	memset(&economy, 0, sizeof economy);
	memset(&graphics, 0, sizeof graphics);
	memset(&terrain_db, 0, sizeof terrain_db);

	if (argc < 3)
		usage();
	if (es_comando(argv[2])) {
		a1 = argv[1];
		cmd = argv[2];
		resto = 3;
	} else if (argc >= 4 && es_comando(argv[3])) {
		a1 = argv[1];
		a2 = argv[2];
		cmd = argv[3];
		resto = 4;
	} else {
		usage();
		return 2;
	}
	carga(a1, a2, &data, &size, etiqueta, sizeof etiqueta);
	if (!strcmp(cmd, "info"))
		cmd_info(data, size, etiqueta);
	else if (!strcmp(cmd, "inicio"))
		cmd_inicio(data, size, etiqueta);
	else if (!strcmp(cmd, "objetos") || !strcmp(cmd, "unidades") || !strcmp(cmd, "disparadores")) {
		int es_unidades = !strcmp(cmd, "unidades");

		if (argc - resto == 2 && !strcmp(argv[resto], "--assets"))
			assets_path = argv[resto + 1];
		else if (argc != resto)
			usage();
		if (assets_path) {
			ee_ssa archive;
			if (ee_ssa_open(&archive, assets_path) != 0)
				ee_fatal("no se pudo abrir '%s'", assets_path);
			if (ee_economy_load(&archive, &economy) != 0) {
				ee_ssa_close(&archive);
				ee_fatal("no se pudieron cargar los objetos de '%s'", assets_path);
			}
			/* sin dbgraphics.dat se sigue mostrando el inventario, sin modelo */
			if (!strcmp(cmd, "objetos") && ee_graphics_load(&archive, &graphics) == 0)
				has_graphics = 1;
			ee_ssa_close(&archive);
			has_economy = 1;
		}
		if (!strcmp(cmd, "disparadores"))
			cmd_disparadores(data, size, etiqueta, has_economy ? &economy : NULL);
		else if (es_unidades)
			cmd_unidades(data, size, etiqueta, has_economy ? &economy : NULL);
		else
			cmd_objetos(data, size, etiqueta, has_economy ? &economy : NULL,
				has_graphics ? &graphics : NULL);
		ee_economy_free(&economy);
		ee_graphics_free(&graphics);
	} else if (!strcmp(cmd, "jugadores"))
		cmd_jugadores(data, size, etiqueta);
	else if (!strcmp(cmd, "partida")) {
		int tope = argc - resto == 1 ? atoi(argv[resto]) : EE_SK_TEAMS;

		if (argc - resto > 1 || tope < 2 || tope > EE_ALIANZAS_MAX)
			usage();
		cmd_partida(data, size, etiqueta, tope);
	}
	else if (!strcmp(cmd, "arboles"))
		cmd_arboles(data, size, etiqueta);
	else if (!strcmp(cmd, "tipos") || !strcmp(cmd, "tiposv")) {
		if (argc - resto == 2 && !strcmp(argv[resto], "--assets")) {
			if (carga_terrenos(argv[resto + 1], &terrain_db) != 0)
				ee_fatal("no se pudo leer dbterrain.dat de '%s'", argv[resto + 1]);
			has_terrain_db = 1;
		} else if (argc != resto) {
			usage();
		}
		cmd_tipos(data, size, etiqueta, !strcmp(cmd, "tiposv"),
			has_terrain_db ? &terrain_db : NULL);
	} else if (!strcmp(cmd, "mapa")) {
		int arg;
		if (resto >= argc)
			usage();
		map_output = argv[resto++];
		for (arg = resto; arg < argc; arg++) {
			if ((!strcmp(argv[arg], "alturas") || !strcmp(argv[arg], "tipos")) && !map_mode)
				map_mode = argv[arg];
			else if (!strcmp(argv[arg], "--assets") && arg + 1 < argc && !assets_path)
				assets_path = argv[++arg];
			else if (!strcmp(argv[arg], "--also") && arg + 1 < argc && !also_path)
				also_path = argv[++arg];
			else
				usage();
		}
		if (also_path && !assets_path)
			usage();
		if (assets_path) {
			if (ee_ssa_open(&map_archive, assets_path) != 0)
				ee_fatal("no se pudo abrir '%s'", assets_path);
			map_archive_open = 1;
			if (also_path && ee_ssa_open(&also_archive, also_path) != 0)
				ee_fatal("no se pudo abrir '%s'", also_path);
		}
		cmd_mapa(data, size, etiqueta, map_output, map_mode,
			map_archive_open ? &map_archive : NULL, also_path ? &also_archive : NULL);
		if (also_path)
			ee_ssa_close(&also_archive);
		if (map_archive_open)
			ee_ssa_close(&map_archive);
	} else
		cmd_rejilla(data, size, etiqueta, !strcmp(cmd, "alturas"));
	free(data);
	return 0;
}
