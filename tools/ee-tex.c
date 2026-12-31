/* SPDX-License-Identifier: GPL-3.0-only */
/* ee-tex: convierte texturas del juego (.sst y .tga) a PNG y las verifica. */
#include "ee/ee.h"
#include "ee/img.h"
#include "ee/ssa.h"
#include "ee/sst.h"
#include "ee/tga.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(void)
{
	fprintf(stderr,
		"uso: ee-tex ARCHIVO.ssa RUTA salida.png [fotograma]\n"
		"     ee-tex ARCHIVO.ssa --info RUTA\n"
		"     ee-tex ARCHIVO.ssa --verify\n");
	exit(2);
}

static int has_ext(const char *path, const char *ext)
{
	size_t n = strlen(path), m = strlen(ext);

	return n >= m && strcmp(path + n - m, ext) == 0;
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

static void cmd_info(ee_ssa *a, const char *spec)
{
	void *data = NULL;
	size_t size = 0;
	int idx = 0;
	ee_sst_info info;

	if (load_entry(a, spec, &data, &size, &idx) != 0)
		ee_fatal("no se pudo leer '%s'", spec);
	if (!has_ext(a->entries[idx].path, ".sst"))
		ee_fatal("'%s' no es un .sst", a->entries[idx].path);

	printf("%s: %lu bytes\n", a->entries[idx].path, (unsigned long)size);
	switch (ee_sst_parse(data, size, &info)) {
	case 0:
		printf("  indicadores: 0x%02x  variante: %u\n", info.flags, info.variant);
		printf("  fotogramas: %d\n", info.n_frames);
		{
			int i;
			for (i = 0; i < info.n_frames; i++)
				printf("    %2d  %4ux%-4u  %2u bpp  offset %lu\n", i,
					info.frames[i].width, info.frames[i].height,
					info.frames[i].bpp,
					(unsigned long)info.frames[i].offset);
		}
		break;
	case 1:
		printf("  la cadena de fotogramas no cubre el archivo entero\n");
		break;
	default:
		printf("  no parece un .sst valido\n");
		break;
	}
	free(data);
}

static void cmd_convert(ee_ssa *a, const char *spec, const char *dest, const char *frame_s)
{
	void *data = NULL;
	size_t size = 0;
	int idx = 0, frame = 0;
	ee_image img;

	if (frame_s)
		frame = atoi(frame_s);
	if (load_entry(a, spec, &data, &size, &idx) != 0)
		ee_fatal("no se pudo leer '%s'", spec);

	ee_image_init(&img);
	if (has_ext(a->entries[idx].path, ".sst")) {
		ee_sst_info info;
		int rc = ee_sst_parse(data, size, &info);

		if (rc != 0)
			ee_fatal("'%s': .sst no reconocido (codigo %d)",
				a->entries[idx].path, rc);
		if (ee_sst_decode(data, size, &info, frame, &img) != 0)
			ee_fatal("no se pudo decodificar el fotograma %d", frame);
		printf("%s: .sst %ux%u %u bpp, fotograma %d de %d\n",
			a->entries[idx].path, info.frames[frame].width,
			info.frames[frame].height, info.frames[frame].bpp,
			frame, info.n_frames);
	} else if (has_ext(a->entries[idx].path, ".tga")) {
		if (ee_tga_decode(data, size, &img) != 0)
			ee_fatal("'%s': .tga no reconocido", a->entries[idx].path);
		printf("%s: .tga %dx%d\n", a->entries[idx].path, img.width, img.height);
	} else {
		ee_fatal("'%s' no es una textura soportada", a->entries[idx].path);
	}

	if (ee_image_write_png(&img, dest) != 0)
		ee_fatal("no se pudo escribir '%s'", dest);
	printf("escrito %s (%dx%d)\n", dest, img.width, img.height);
	ee_image_free(&img);
	free(data);
}

static void cmd_verify(ee_ssa *a)
{
	uint32_t i, sst = 0, sst_ok = 0, sst_partial = 0, sst_bad = 0;
	uint32_t tga = 0, tga_ok = 0, tga_bad = 0;
	int shown = 0;

	for (i = 0; i < a->n_entries; i++) {
		const char *path = a->entries[i].path;
		void *data = NULL;
		size_t size = 0;
		int is_sst = has_ext(path, ".sst");
		int is_tga = has_ext(path, ".tga");

		if (!is_sst && !is_tga)
			continue;
		if (ee_ssa_read(a, i, &data, &size) != 0) {
			if (is_sst)
				sst_bad++;
			else
				tga_bad++;
			continue;
		}
		if (is_sst) {
			ee_sst_info info;
			int rc;

			sst++;
			rc = ee_sst_parse(data, size, &info);
			if (rc == 0) {
				ee_image img;
				ee_image_init(&img);
				if (ee_sst_decode(data, size, &info, 0, &img) == 0) {
					sst_ok++;
				} else {
					sst_bad++;
					if (shown++ < 10)
						printf("  .sst sin decodificar: %s\n", path);
				}
				ee_image_free(&img);
			} else if (rc == 1) {
				sst_partial++;
				if (shown++ < 10)
					printf("  .sst parcial (%d fotogramas): %s\n", info.n_frames, path);
			} else {
				sst_bad++;
				if (shown++ < 10)
					printf("  .sst invalido: %s\n", path);
			}
		} else {
			ee_image img;
			ee_image_init(&img);
			tga++;
			if (ee_tga_decode(data, size, &img) == 0)
				tga_ok++;
			else {
				tga_bad++;
				if (shown++ < 10)
					printf("  .tga invalido: %s\n", path);
			}
			ee_image_free(&img);
		}
		free(data);
	}

	printf("sst: %u  ok: %u  parciales: %u  fallos: %u\n", sst, sst_ok, sst_partial, sst_bad);
	printf("tga: %u  ok: %u  fallos: %u\n", tga, tga_ok, tga_bad);
	if (sst_bad || tga_bad || sst_partial)
		exit(1);
}

int main(int argc, char **argv)
{
	ee_ssa a;

	if (argc < 3)
		usage();
	if (ee_ssa_open(&a, argv[1]) != 0)
		ee_fatal("no se pudo abrir '%s'", argv[1]);

	if (!strcmp(argv[2], "--verify")) {
		cmd_verify(&a);
	} else if (!strcmp(argv[2], "--info")) {
		if (argc < 4)
			usage();
		cmd_info(&a, argv[3]);
	} else {
		if (argc < 4)
			usage();
		cmd_convert(&a, argv[2], argv[3], argc > 4 ? argv[4] : NULL);
	}

	ee_ssa_close(&a);
	return 0;
}
