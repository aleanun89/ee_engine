/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: lectura del contenedor .ssa. */
#define _FILE_OFFSET_BITS 64
#define _POSIX_C_SOURCE 200809L

#include "ee/ssa.h"
#include "ee/dcl.h"
#include "ee/ee.h"

#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define ee_fseek _fseeki64
#define ee_ftell _ftelli64
#else
#include <sys/types.h>
#define ee_fseek fseeko
#define ee_ftell ftello
#endif

#define SSA_MAX_PATH 4096

static int read_exact(FILE *f, void *buf, size_t n)
{
	return fread(buf, 1, n, f) == n ? 0 : -1;
}

static char *read_string(FILE *f, uint32_t len)
{
	char *raw, *utf8;
	size_t rl;

	if (len > SSA_MAX_PATH)
		return NULL;
	raw = (char *)ee_malloc(len + 1);
	if (len && read_exact(f, raw, len) != 0) {
		free(raw);
		return NULL;
	}
	raw[len] = '\0';
	rl = strlen(raw);
	while (rl > 0 && (raw[rl - 1] == '\r' || raw[rl - 1] == '\n'))
		rl--;
	utf8 = ee_latin1_to_utf8(raw, rl);
	free(raw);
	{
		char *p;
		for (p = utf8; *p; p++)
			if (*p == '\\')
				*p = '/';
	}
	return utf8;
}

int ee_ssa_open(ee_ssa *a, const char *filename)
{
	unsigned char hdr[16];
	unsigned char buf[12];
	uint32_t cap = 0;
	uint64_t limit;
	long long pos;

	memset(a, 0, sizeof *a);
	a->f = fopen(filename, "rb");
	if (!a->f)
		return -1;
	a->filename = ee_strdup(filename);

	if (ee_fseek(a->f, 0, SEEK_END) != 0)
		goto fail;
	a->file_size = (uint64_t)ee_ftell(a->f);
	if (ee_fseek(a->f, 0, SEEK_SET) != 0)
		goto fail;

	if (read_exact(a->f, hdr, sizeof hdr) != 0)
		goto fail;
	if (memcmp(hdr, "rass", 4) != 0)
		goto fail;
	a->version_major = ee_u32(hdr + 4);
	a->version_minor = ee_u32(hdr + 8);
	a->data_start_offset = ee_u32(hdr + 12);

	limit = 16ull + a->data_start_offset;
	if (limit > a->file_size)
		goto fail;

	while ((uint64_t)ee_ftell(a->f) < limit) {
		ee_ssa_entry e;

		if (read_exact(a->f, buf, 4) != 0)
			goto fail;
		e.path = read_string(a->f, ee_u32(buf));
		if (!e.path)
			goto fail;
		if (read_exact(a->f, buf, 12) != 0) {
			free(e.path);
			goto fail;
		}
		e.start = ee_u32(buf);
		e.end = ee_u32(buf + 4);
		e.size = ee_u32(buf + 8);

		if (a->n_entries == cap) {
			cap = cap ? cap * 2 : 256;
			a->entries = (ee_ssa_entry *)ee_realloc(a->entries,
					(size_t)cap * sizeof *a->entries);
		}
		a->entries[a->n_entries++] = e;
	}

	/* Metadatos */
	if (read_exact(a->f, buf, 4) == 0) {
		uint32_t n = ee_u32(buf), i;

		if (n > 4096)
			goto fail;
		a->attrs = (ee_ssa_attr *)ee_calloc(n ? n : 1, sizeof *a->attrs);
		for (i = 0; i < n; i++) {
			if (read_exact(a->f, buf, 4) != 0)
				goto fail;
			a->attrs[i].key = read_string(a->f, ee_u32(buf));
			if (read_exact(a->f, buf, 4) != 0)
				goto fail;
			a->attrs[i].value = read_string(a->f, ee_u32(buf));
			if (!a->attrs[i].key || !a->attrs[i].value)
				goto fail;
			a->n_attrs++;
		}
	}

	pos = ee_ftell(a->f);
	if (a->n_entries && (uint64_t)pos != (uint64_t)a->entries[0].start)
		ee_warn("%s: el inicio de datos no coincide con el indice (%lld != %u)",
			filename, pos, a->entries[0].start);

	return 0;

fail:
	ee_ssa_close(a);
	return -1;
}

void ee_ssa_close(ee_ssa *a)
{
	uint32_t i;

	if (!a)
		return;
	if (a->f)
		fclose(a->f);
	for (i = 0; i < a->n_entries; i++)
		free(a->entries[i].path);
	free(a->entries);
	for (i = 0; i < a->n_attrs; i++) {
		free(a->attrs[i].key);
		free(a->attrs[i].value);
	}
	free(a->attrs);
	free(a->filename);
	memset(a, 0, sizeof *a);
}

int ee_ssa_read_raw(ee_ssa *a, uint32_t index, void **data, size_t *size)
{
	const ee_ssa_entry *e;
	void *buf;

	if (!a || !a->f || index >= a->n_entries)
		return -1;
	e = &a->entries[index];
	if ((uint64_t)e->start + e->size > a->file_size)
		return -1;
	if (ee_fseek(a->f, (long long)e->start, SEEK_SET) != 0)
		return -1;
	buf = ee_malloc(e->size ? e->size : 1);
	if (e->size && read_exact(a->f, buf, e->size) != 0) {
		free(buf);
		return -1;
	}
	*data = buf;
	*size = e->size;
	return 0;
}

int ee_ssa_read(ee_ssa *a, uint32_t index, void **data, size_t *size)
{
	void *raw = NULL;
	size_t raw_size = 0;
	int rc;

	rc = ee_ssa_read_raw(a, index, &raw, &raw_size);
	if (rc != 0)
		return rc;

	if (ee_dcl_is_block(raw, raw_size)) {
		rc = ee_dcl_unpack(raw, raw_size, data, size);
		free(raw);
		return rc;
	}
	*data = raw;
	*size = raw_size;
	return 0;
}

static int ci_equal(const char *a, const char *b)
{
	while (*a && *b) {
		char ca = *a, cb = *b;
		if (ca >= 'A' && ca <= 'Z')
			ca = (char)(ca - 'A' + 'a');
		if (cb >= 'A' && cb <= 'Z')
			cb = (char)(cb - 'A' + 'a');
		if (ca != cb)
			return 0;
		a++;
		b++;
	}
	return *a == *b;
}

int ee_ssa_find(const ee_ssa *a, const char *path)
{
	uint32_t i;

	if (!a || !path)
		return -1;
	for (i = 0; i < a->n_entries; i++)
		if (ci_equal(a->entries[i].path, path))
			return (int)i;
	return -1;
}

const char *ee_ssa_ext(const char *path)
{
	static char buf[16];
	const char *dot = strrchr(path, '.');
	size_t i;

	if (!dot || dot == path || strlen(dot) >= sizeof buf)
		return "";
	for (i = 0; dot[i]; i++) {
		char c = dot[i];
		if (c >= 'A' && c <= 'Z')
			c = (char)(c - 'A' + 'a');
		buf[i] = c;
	}
	buf[i] = '\0';
	return buf;
}

int ee_ssa_find_texture(const ee_ssa *a, const char *name)
{
	static const char *const dirs[] = { "textures/", "" };
	static const char *const exts[] = { ".sst", ".tga", "" };
	char buf[512];
	size_t d, e;

	if (!a || !name || !*name)
		return -1;
	/* si el nombre ya trae ruta o extension, se prueba tal cual */
	if (strchr(name, '/') || strchr(name, '.')) {
		int idx = ee_ssa_find(a, name);
		if (idx >= 0)
			return idx;
	}
	for (d = 0; d < sizeof dirs / sizeof dirs[0]; d++) {
		for (e = 0; e < sizeof exts / sizeof exts[0]; e++) {
			int n = snprintf(buf, sizeof buf, "%s%s%s", dirs[d], name, exts[e]);
			int idx;

			if (n < 0 || (size_t)n >= sizeof buf)
				continue;
			idx = ee_ssa_find(a, buf);
			if (idx >= 0)
				return idx;
		}
	}
	return -1;
}
