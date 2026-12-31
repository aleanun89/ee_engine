/* SPDX-License-Identifier: GPL-3.0-only */
/* ee-inspect: inspector de archivos .ssa de Empire Earth. */
#include "ee/dcl.h"
#include "ee/ee.h"
#include "ee/ssa.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(void)
{
	fprintf(stderr,
		"uso: ee-inspect ARCHIVO.ssa COMANDO [argumentos]\n"
		"  list [patron]            lista las entradas (filtro por subcadena)\n"
		"  stat                     resumen por extension y compresion\n"
		"  meta                     metadatos del archivo\n"
		"  find patron              entradas cuya ruta contiene el patron\n"
		"  extract N|RUTA destino   extrae una entrada descomprimida\n"
		"  dump N|RUTA [off] [len]  volcado hexadecimal de una entrada\n"
		"  strings N|RUTA [min]     cadenas legibles de una entrada\n"
		"  verify                   comprueba indice y descompresion de todo\n");
	exit(2);
}

static int contains_ci(const char *hay, const char *needle)
{
	size_t nl = strlen(needle);

	if (!nl)
		return 1;
	for (; *hay; hay++) {
		size_t i;
		for (i = 0; i < nl; i++) {
			char a = hay[i], b = needle[i];
			if (!a)
				return 0;
			if (a >= 'A' && a <= 'Z')
				a = (char)(a - 'A' + 'a');
			if (b >= 'A' && b <= 'Z')
				b = (char)(b - 'A' + 'a');
			if (a != b)
				break;
		}
		if (i == nl)
			return 1;
	}
	return 0;
}

static int entry_is_compressed(ee_ssa *a, uint32_t i)
{
	unsigned char magic[4];
	const ee_ssa_entry *e = &a->entries[i];

	if (e->size < 4)
		return 0;
	if (fseek(a->f, (long)e->start, SEEK_SET) != 0)
		return 0;
	if (fread(magic, 1, 4, a->f) != 4)
		return 0;
	return memcmp(magic, "PK01", 4) == 0;
}

static int resolve(ee_ssa *a, const char *spec)
{
	char *end;
	long v = strtol(spec, &end, 10);

	if (*spec && !*end && v >= 0 && (uint32_t)v < a->n_entries)
		return (int)v;
	return ee_ssa_find(a, spec);
}

static void cmd_list(ee_ssa *a, const char *pattern)
{
	uint32_t i;

	for (i = 0; i < a->n_entries; i++) {
		const ee_ssa_entry *e = &a->entries[i];
		if (pattern && !contains_ci(e->path, pattern))
			continue;
		printf("%6u  %10u  %-3s  %s\n", i, e->size,
			entry_is_compressed(a, i) ? "zip" : "raw", e->path);
	}
}

struct bucket {
	char ext[16];
	uint32_t count;
	uint64_t bytes;
	uint32_t compressed;
};

static int bucket_find(struct bucket *b, uint32_t n, const char *ext)
{
	uint32_t i;

	for (i = 0; i < n; i++)
		if (strcmp(b[i].ext, ext) == 0)
			return (int)i;
	return -1;
}

static void cmd_stat(ee_ssa *a)
{
	struct bucket *b = NULL;
	uint32_t nb = 0, i;
	uint64_t total_bytes = 0, comp_bytes = 0;
	uint32_t total_comp = 0;

	for (i = 0; i < a->n_entries; i++) {
		const ee_ssa_entry *e = &a->entries[i];
		const char *ext = ee_ssa_ext(e->path);
		int k = bucket_find(b, nb, ext);
		int comp = entry_is_compressed(a, i);

		if (k < 0) {
			b = (struct bucket *)ee_realloc(b, (size_t)(nb + 1) * sizeof *b);
			memset(&b[nb], 0, sizeof *b);
			strncpy(b[nb].ext, ext, sizeof b[nb].ext - 1);
			k = (int)nb++;
		}
		b[k].count++;
		b[k].bytes += e->size;
		total_bytes += e->size;
		if (comp) {
			b[k].compressed++;
			total_comp++;
			comp_bytes += e->size;
		}
	}

	printf("archivo:      %s\n", a->filename);
	printf("version:      %u.%u\n", a->version_major, a->version_minor);
	printf("tamano:       %llu bytes\n", (unsigned long long)a->file_size);
	printf("entradas:     %u\n", a->n_entries);
	printf("comprimidas:  %u (%llu bytes)\n", total_comp, (unsigned long long)comp_bytes);
	printf("datos:        %llu bytes\n\n", (unsigned long long)total_bytes);
	printf("%-12s %8s %14s %8s\n", "extension", "entradas", "bytes", "zip");
	for (i = 0; i < nb; i++)
		printf("%-12s %8u %14llu %8u\n", b[i].ext, b[i].count,
			(unsigned long long)b[i].bytes, b[i].compressed);
	free(b);
}

static void cmd_meta(ee_ssa *a)
{
	uint32_t i;

	printf("metadatos: %u\n", a->n_attrs);
	for (i = 0; i < a->n_attrs; i++)
		printf("  %s = %s\n", a->attrs[i].key, a->attrs[i].value);
}

static void cmd_find(ee_ssa *a, const char *pattern)
{
	uint32_t i;

	if (!pattern)
		usage();
	for (i = 0; i < a->n_entries; i++)
		if (contains_ci(a->entries[i].path, pattern))
			printf("%6u  %10u  %s\n", i, a->entries[i].size, a->entries[i].path);
}

static void cmd_extract(ee_ssa *a, const char *spec, const char *dest)
{
	int idx = resolve(a, spec);
	void *data = NULL;
	size_t size = 0;
	FILE *out;

	if (idx < 0)
		ee_fatal("no existe la entrada '%s'", spec);
	if (ee_ssa_read(a, (uint32_t)idx, &data, &size) != 0)
		ee_fatal("no se pudo leer la entrada %d", idx);
	out = fopen(dest, "wb");
	if (!out)
		ee_fatal("no se pudo crear '%s'", dest);
	if (size && fwrite(data, 1, size, out) != size)
		ee_fatal("error escribiendo '%s'", dest);
	fclose(out);
	free(data);
	printf("%s: %lu bytes\n", dest, (unsigned long)size);
}

static void hexdump(const unsigned char *p, size_t n, size_t base)
{
	size_t i;

	for (i = 0; i < n; i += 16) {
		size_t j;
		printf("%08lx  ", (unsigned long)(base + i));
		for (j = 0; j < 16; j++) {
			if (i + j < n)
				printf("%02x ", p[i + j]);
			else
				printf("   ");
		}
		printf(" ");
		for (j = 0; j < 16 && i + j < n; j++) {
			unsigned char c = p[i + j];
			putchar((c >= 32 && c < 127) ? c : '.');
		}
		putchar('\n');
	}
}

static void cmd_dump(ee_ssa *a, const char *spec, const char *off_s, const char *len_s)
{
	int idx = resolve(a, spec);
	void *data = NULL;
	size_t size = 0, off = 0, len = 0;

	if (idx < 0)
		ee_fatal("no existe la entrada '%s'", spec);
	if (ee_ssa_read(a, (uint32_t)idx, &data, &size) != 0)
		ee_fatal("no se pudo leer la entrada %d", idx);
	if (off_s)
		off = (size_t)strtoul(off_s, NULL, 0);
	if (len_s)
		len = (size_t)strtoul(len_s, NULL, 0);
	else
		len = size - (off < size ? off : size);
	if (off > size)
		off = size;
	if (off + len > size)
		len = size - off;
	printf("%s: %lu bytes, mostrando %lu..%lu\n", a->entries[idx].path,
		(unsigned long)size, (unsigned long)off, (unsigned long)(off + len));
	hexdump((const unsigned char *)data + off, len, off);
	free(data);
}

static void cmd_strings(ee_ssa *a, const char *spec, const char *min_s)
{
	int idx = resolve(a, spec);
	void *data = NULL;
	size_t size = 0, i, start = 0;
	size_t min = min_s ? (size_t)strtoul(min_s, NULL, 0) : 4;
	const unsigned char *p;

	if (idx < 0)
		ee_fatal("no existe la entrada '%s'", spec);
	if (ee_ssa_read(a, (uint32_t)idx, &data, &size) != 0)
		ee_fatal("no se pudo leer la entrada %d", idx);
	p = (const unsigned char *)data;

	for (i = 0; i <= size; i++) {
		int printable = (i < size) && p[i] >= 32 && p[i] < 127;

		if (printable) {
			if (!start)
				start = i + 1;
			continue;
		}
		if (start && i + 1 - start >= min)
			printf("%08lx  %.*s\n", (unsigned long)(start - 1),
				(int)(i + 1 - start), p + start - 1);
		start = 0;
	}
	free(data);
}

static void cmd_verify(ee_ssa *a)
{
	uint32_t i, ok = 0, bad = 0, comp = 0, bad_index = 0;
	uint64_t out_bytes = 0;
	uint32_t prev_end = 0;

	for (i = 0; i < a->n_entries; i++) {
		const ee_ssa_entry *e = &a->entries[i];
		void *data = NULL;
		size_t size = 0;

		if (e->end != e->start + e->size - 1 && e->size != 0)
			bad_index++;
		if (i && e->start != prev_end + 1)
			bad_index++;
		prev_end = e->end;

		if (ee_ssa_read_raw(a, i, &data, &size) != 0) {
			bad++;
			continue;
		}
		if (ee_dcl_is_block(data, size)) {
			void *plain = NULL;
			size_t plain_size = 0;

			comp++;
			if (ee_dcl_unpack(data, size, &plain, &plain_size) == 0) {
				ok++;
				out_bytes += plain_size;
				free(plain);
			} else {
				bad++;
				printf("  fallo de descompresion: %s\n", e->path);
			}
		}
		free(data);
	}

	printf("entradas: %u\n", a->n_entries);
	printf("indice incoherente: %u\n", bad_index);
	printf("comprimidas: %u  ok: %u  fallos: %u\n", comp, ok, bad);
	printf("bytes descomprimidos: %llu\n", (unsigned long long)out_bytes);
	if (bad || bad_index)
		exit(1);
}

int main(int argc, char **argv)
{
	ee_ssa a;
	const char *cmd;

	if (argc < 3)
		usage();
	if (ee_ssa_open(&a, argv[1]) != 0)
		ee_fatal("no se pudo abrir '%s'", argv[1]);
	cmd = argv[2];

	if (!strcmp(cmd, "list"))
		cmd_list(&a, argc > 3 ? argv[3] : NULL);
	else if (!strcmp(cmd, "stat"))
		cmd_stat(&a);
	else if (!strcmp(cmd, "meta"))
		cmd_meta(&a);
	else if (!strcmp(cmd, "find"))
		cmd_find(&a, argc > 3 ? argv[3] : NULL);
	else if (!strcmp(cmd, "extract")) {
		if (argc < 5)
			usage();
		cmd_extract(&a, argv[3], argv[4]);
	} else if (!strcmp(cmd, "dump")) {
		if (argc < 4)
			usage();
		cmd_dump(&a, argv[3], argc > 4 ? argv[4] : NULL, argc > 5 ? argv[5] : NULL);
	} else if (!strcmp(cmd, "strings")) {
		if (argc < 4)
			usage();
		cmd_strings(&a, argv[3], argc > 4 ? argv[4] : NULL);
	} else if (!strcmp(cmd, "verify"))
		cmd_verify(&a);
	else
		usage();

	ee_ssa_close(&a);
	return 0;
}
