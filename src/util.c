/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: utilidades comunes. */
#include "ee/ee.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void *ee_xalloc(void *p, size_t n)
{
	if (!p && n) {
		fprintf(stderr, "ee: sin memoria para %lu bytes\n", (unsigned long)n);
		exit(1);
	}
	return p;
}

void *ee_malloc(size_t n)
{
	return ee_xalloc(malloc(n ? n : 1), n);
}

void *ee_calloc(size_t n, size_t size)
{
	return ee_xalloc(calloc(n ? n : 1, size ? size : 1), n * size);
}

void *ee_realloc(void *p, size_t n)
{
	return ee_xalloc(realloc(p, n ? n : 1), n);
}

char *ee_strdup(const char *s)
{
	size_t n = strlen(s) + 1;
	char *r = (char *)ee_malloc(n);
	memcpy(r, s, n);
	return r;
}

void ee_fatal(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	fprintf(stderr, "ee: error: ");
	vfprintf(stderr, fmt, ap);
	fprintf(stderr, "\n");
	va_end(ap);
	exit(1);
}

void ee_warn(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	fprintf(stderr, "ee: aviso: ");
	vfprintf(stderr, fmt, ap);
	fprintf(stderr, "\n");
	va_end(ap);
}

char *ee_latin1_to_utf8(const char *s, size_t len)
{
	size_t i, n = 0;
	char *out, *w;

	for (i = 0; i < len; i++)
		n += ((unsigned char)s[i] < 0x80) ? 1 : 2;

	out = (char *)ee_malloc(n + 1);
	w = out;
	for (i = 0; i < len; i++) {
		unsigned char c = (unsigned char)s[i];
		if (c < 0x80) {
			*w++ = (char)c;
		} else {
			*w++ = (char)(0xC0 | (c >> 6));
			*w++ = (char)(0x80 | (c & 0x3F));
		}
	}
	*w = '\0';
	return out;
}
