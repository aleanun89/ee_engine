/* SPDX-License-Identifier: GPL-3.0-only */
/* ee-model: inspecciona y verifica los modelos .cem del juego. */
#include "ee/cem.h"
#include "ee/ee.h"
#include "ee/ssa.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(void)
{
	fprintf(stderr,
		"uso: ee-model ARCHIVO.ssa info RUTA|INDICE\n"
		"     ee-model ARCHIVO.ssa --verify\n"
		"     ee-model ARCHIVO.ssa --nomesh\n"
		"     ee-model ARCHIVO.ssa --textures\n"
		"     ee-model ARCHIVO.ssa --texcheck\n"
		"     ee-model --file RUTA.cem info\n");
	exit(2);
}

static int load_entry(ee_ssa *a, const char *spec, void **data, size_t *size, int *index)
{
	int idx = ee_ssa_find(a, spec);
	char *end;
	long v;

	if (idx < 0) {
		v = strtol(spec, &end, 10);
		if (*spec && !*end && v >= 0 && (uint32_t)v < a->n_entries)
			idx = (int)v;
	}
	if (idx < 0)
		return -1;
	if (ee_ssa_read(a, (uint32_t)idx, data, size) != 0)
		return -1;
	*index = idx;
	return 0;
}

static void print_chunk(const ee_cem *m, int i)
{
	uint32_t l;
	int j;

	printf("  nodo %d \"%s\"  version 0x%08x  A=%u B=%u  malla=%s\n",
		i, m->name, m->version, m->n_tris, m->n_verts,
		m->has_mesh ? "si" : "no");
	printf("    centro %.4f %.4f %.4f  radio %.4f\n",
		m->center[0], m->center[1], m->center[2], m->radius);
	printf("    fotogramas de animacion: %d\n", ee_cem_frame_count(m));
	printf("    nombres (%d):", m->n_names);
	for (l = 0; l < (uint32_t)m->n_names; l++)
		printf(" [%s]", m->names[l]);
	printf("\n");
	printf("    niveles: %u\n", m->n_lods);
	for (l = 0; l < m->n_lods; l++)
		printf("      %2u  %5u triangulos\n", l, m->lod_tris[l]);
	if (m->n_materials < 1)
		return;
	printf("    materiales: %d\n", m->n_materials);
	for (j = 0; j < m->n_materials; j++) {
		const ee_cem_material *mt = &m->materials[j];

		printf("      %d  nombre [%s]  textura [%s]  indice %u%s\n",
			j, mt->name, mt->tex, mt->id,
			mt->player_color ? "  (color de jugador)" : "");
		printf("         vertices %u..%u\n", mt->main_base,
			mt->main_base + mt->main_verts + mt->extra_verts);
		printf("         triangulos por nivel (primero,cuantos):");
		for (l = 0; l < m->n_lods; l++)
			printf(" (%u,%u)", mt->lod_first[l],
				mt->lod_main[l] + mt->lod_extra[l]);
		printf("\n");
	}
}

static void show_model(const void *data, size_t size, const char *label)
{
	int n, i;

	printf("%s: %lu bytes\n", label, (unsigned long)size);
	n = ee_cem_count(data, size);
	printf("bloques SSMF: %d\n", n);
	for (i = 0; i < n; i++) {
		ee_cem m;
		if (ee_cem_load_chunk(data, size, i, &m) != 0) {
			printf("  nodo %d: no se pudo leer\n", i);
			continue;
		}
		print_chunk(&m, i);
		ee_cem_free(&m);
	}
}

static void cmd_info(ee_ssa *a, const char *spec)
{
	void *data = NULL;
	size_t size = 0;
	int idx = 0;

	if (load_entry(a, spec, &data, &size, &idx) != 0)
		ee_fatal("no se pudo leer '%s'", spec);
	show_model(data, size, a->entries[idx].path);
	free(data);
}

static void cmd_file(const char *path)
{
	FILE *f = fopen(path, "rb");
	void *data;
	long n;
	size_t got;

	if (!f)
		ee_fatal("no se pudo abrir '%s'", path);
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (n <= 0)
		ee_fatal("'%s' esta vacio", path);
	data = ee_malloc((size_t)n);
	got = fread(data, 1, (size_t)n, f);
	fclose(f);
	if (got != (size_t)n)
		ee_fatal("lectura incompleta de '%s'", path);
	show_model(data, (size_t)n, path);
	free(data);
}

/* Comprueba la coherencia de una malla ya cargada. Devuelve 0 si esta bien. */
static int check_mesh(const ee_cem *m)
{
	uint32_t i, l, k;
	float worst = 0.0f, rmax = 0.0f;

	if (!m->has_mesh)
		return 0;
	for (l = 0; l < m->n_lods; l++) {
		const uint32_t *idx = m->indices + m->lod_index[l];
		for (k = 0; k < m->lod_tris[l] * 3; k++) {
			if (idx[k] >= m->n_verts)
				return 2;
		}
	}
	for (i = 0; i < m->n_verts; i++) {
		const float *f = m->verts[i].f;
		float nl = sqrtf(f[3] * f[3] + f[4] * f[4] + f[5] * f[5]);
		float d, dx = f[0] - m->center[0], dy = f[1] - m->center[1], dz = f[2] - m->center[2];
		if (!(f[0] == f[0]) || !(f[1] == f[1]) || !(f[2] == f[2]))
			return 3;
		d = sqrtf(dx * dx + dy * dy + dz * dz);
		if (d > rmax)
			rmax = d;
		if (nl > 0.01f) {
			d = fabsf(nl - 1.0f);
			if (d > worst)
				worst = d;
		}
		if (!(fabsf(f[6]) < 1.0e5f) || !(fabsf(f[7]) < 1.0e5f))
			return 4;
	}
	/* las normales se normalizan al cargar */
	if (worst > 0.02f)
		return 5;
	/* la esfera del fichero envuelve la malla; en las piezas que giran es algo
	 * mayor que la medida (hasta un 14 % en los datos del juego) */
	if (rmax > m->radius + 1.0e-3f * (m->radius > 1.0f ? m->radius : 1.0f) ||
		rmax < m->radius * 0.8f - 1.0e-3f)
		return 6;
	return 0;
}

static void cmd_verify(ee_ssa *a)
{
	uint32_t e;
	long total = 0, with_mesh = 0, chunks = 0, chunk_mesh = 0, bad = 0, no_mesh_chunks = 0;
	long tris = 0, verts = 0, v3 = 0;

	for (e = 0; e < a->n_entries; e++) {
		void *data = NULL;
		size_t size = 0;
		int n, i, any = 0, err = 0, is_v3 = 0;

		if (strcmp(ee_ssa_ext(a->entries[e].path), ".cem") != 0)
			continue;
		total++;
		if (ee_ssa_read(a, e, &data, &size) != 0) {
			bad++;
			printf("  ERROR lectura: %s\n", a->entries[e].path);
			continue;
		}
		n = ee_cem_count(data, size);
		if (n <= 0) {
			bad++;
			printf("  ERROR sin bloques SSMF: %s\n", a->entries[e].path);
			free(data);
			continue;
		}
		for (i = 0; i < n; i++) {
			ee_cem m;
			if (ee_cem_load_chunk(data, size, i, &m) != 0) {
				err = 1;
				printf("  ERROR nodo %d: %s\n", i, a->entries[e].path);
				continue;
			}
			chunks++;
			if (m.version == EE_CEM_VERSION_3)
				is_v3 = 1;
			if (m.has_mesh) {
				chunk_mesh++;
				any = 1;
				tris += m.lod_tris[0];
				verts += m.n_verts;
			} else {
				no_mesh_chunks++;
			}
			if (check_mesh(&m) != 0) {
				err = 1;
				printf("  ERROR malla incoherente (nodo %d, codigo %d): %s\n", i, check_mesh(&m),
					a->entries[e].path);
			}
			ee_cem_free(&m);
		}
		if (is_v3)
			v3++;
		if (any)
			with_mesh++;
		if (err)
			bad++;
		free(data);
	}
	printf("modelos .cem: %ld  con malla: %ld  version 3 (no soportada): %ld  errores: %ld\n",
		total, with_mesh, v3, bad);
	printf("nodos: %ld  con malla: %ld  sin malla: %ld\n", chunks, chunk_mesh, no_mesh_chunks);
	printf("triangulos del nivel 0: %ld  vertices: %ld\n", tris, verts);
}

static void cmd_nomesh(ee_ssa *a)
{
	uint32_t e;
	long n_models = 0;

	for (e = 0; e < a->n_entries; e++) {
		void *data = NULL;
		size_t size = 0;
		int n, i, any = 0;
		ee_cem first;

		if (strcmp(ee_ssa_ext(a->entries[e].path), ".cem") != 0)
			continue;
		if (ee_ssa_read(a, e, &data, &size) != 0)
			continue;
		n = ee_cem_count(data, size);
		memset(&first, 0, sizeof first);
		for (i = 0; i < n; i++) {
			ee_cem m;
			if (ee_cem_load_chunk(data, size, i, &m) != 0)
				continue;
			if (i == 0)
				first = m;
			if (m.has_mesh)
				any = 1;
			ee_cem_free(&m);
		}
		if (!any) {
			n_models++;
			printf("%-44s nodos=%d  version=0x%08x  A=%u B=%u  nombre=\"%s\"  tam=%lu\n",
				a->entries[e].path, n, first.version, first.n_tris, first.n_verts,
				first.name, (unsigned long)size);
		}
		free(data);
	}
	printf("modelos sin malla: %ld\n", n_models);
}

/* Nombres de textura citados por los modelos, con el numero de nodos. */
static void cmd_textures(ee_ssa *a)
{
	struct {
		char name[EE_CEM_NAME_MAX];
		long count;
	} *tab;
	uint32_t e;
	size_t n = 0, cap = 256;
	long nodes = 0;

	tab = ee_malloc(cap * sizeof *tab);
	for (e = 0; e < a->n_entries; e++) {
		void *data = NULL;
		size_t size = 0;
		int n_chunks, i;

		if (strcmp(ee_ssa_ext(a->entries[e].path), ".cem") != 0)
			continue;
		if (ee_ssa_read(a, e, &data, &size) != 0)
			continue;
		n_chunks = ee_cem_count(data, size);
		for (i = 0; i < n_chunks; i++) {
			ee_cem m;
			size_t k;

			if (ee_cem_load_chunk(data, size, i, &m) != 0)
				continue;
			if (m.tex[0]) {
				nodes++;
				for (k = 0; k < n; k++) {
					if (!strcmp(tab[k].name, m.tex))
						break;
				}
				if (k == n) {
					if (n == cap) {
						cap *= 2;
						tab = ee_realloc(tab, cap * sizeof *tab);
					}
					snprintf(tab[n].name, sizeof tab[n].name, "%s", m.tex);
					tab[n].count = 0;
					n++;
				}
				tab[k].count++;
			}
			ee_cem_free(&m);
		}
		free(data);
	}
	printf("nodos con nombre de textura: %ld  nombres distintos: %lu\n", nodes, (unsigned long)n);
	for (e = 0; e < n; e++)
		printf("%6ld  %s\n", tab[e].count, tab[e].name);
	free(tab);
}

/* Comprueba para cada nodo como se resuelve su textura: por uno de sus
 * nombres, por el respaldo del nombre del modelo, o sin textura. */
static void cmd_texcheck(ee_ssa *a)
{
	uint32_t e;
	long nodes = 0, by_name[EE_CEM_MAX_NAMES], fallback = 0, none = 0, shown = 0;
	int k;

	for (k = 0; k < EE_CEM_MAX_NAMES; k++)
		by_name[k] = 0;

	for (e = 0; e < a->n_entries; e++) {
		void *data = NULL;
		size_t size = 0;
		int n_chunks, i;

		if (strcmp(ee_ssa_ext(a->entries[e].path), ".cem") != 0)
			continue;
		if (ee_ssa_read(a, e, &data, &size) != 0)
			continue;
		n_chunks = ee_cem_count(data, size);
		for (i = 0; i < n_chunks; i++) {
			ee_cem m;
			int which = -2;

			if (ee_cem_load_chunk(data, size, i, &m) != 0)
				continue;
			if (!m.has_mesh) {
				ee_cem_free(&m);
				continue;
			}
			nodes++;
			ee_cem_find_texture(a, &m, a->entries[e].path, &which);
			if (which >= 0)
				by_name[which]++;
			else if (which == -1)
				fallback++;
			else
				none++;
			if (which == -2 && shown++ < 25) {
				printf("  sin textura: %s nodo %d \"%s\" nombres:", a->entries[e].path, i, m.name);
				for (k = 0; k < m.n_names; k++)
					printf(" [%s]", m.names[k]);
				printf("\n");
			}
			ee_cem_free(&m);
		}
		free(data);
	}
	printf("nodos con malla: %ld\n", nodes);
	for (k = 0; k < EE_CEM_MAX_NAMES; k++)
		printf("  por el nombre %d: %ld\n", k, by_name[k]);
	printf("  por el respaldo (modelo + t): %ld\n", fallback);
	printf("  sin textura: %ld\n", none);
}

int main(int argc, char **argv)
{
	ee_ssa a;
	const char *cmd;

	if (argc >= 3 && !strcmp(argv[1], "--file")) {
		if (argc < 4)
			usage();
		cmd_file(argv[2]);
		return 0;
	}
	if (argc < 3)
		usage();
	if (ee_ssa_open(&a, argv[1]) != 0)
		ee_fatal("no se pudo abrir '%s'", argv[1]);
	cmd = argv[2];
	if (!strcmp(cmd, "--verify")) {
		cmd_verify(&a);
	} else if (!strcmp(cmd, "--nomesh")) {
		cmd_nomesh(&a);
	} else if (!strcmp(cmd, "--textures")) {
		cmd_textures(&a);
	} else if (!strcmp(cmd, "--texcheck")) {
		cmd_texcheck(&a);
	} else if (!strcmp(cmd, "info")) {
		if (argc < 4)
			usage();
		cmd_info(&a, argv[3]);
	} else {
		usage();
	}
	ee_ssa_close(&a);
	return 0;
}
