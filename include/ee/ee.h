/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: utilidades comunes. */
#ifndef EE_EE_H
#define EE_EE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Reserva de memoria que aborta si falla. */
void *ee_malloc(size_t n);
void *ee_calloc(size_t n, size_t size);
void *ee_realloc(void *p, size_t n);
char *ee_strdup(const char *s);

/* Mensaje por stderr y salida con codigo 1. */
void ee_fatal(const char *fmt, ...);
/* Aviso por stderr. */
void ee_warn(const char *fmt, ...);

/* Convierte una cadena latin-1 (bytes tal cual llegan del juego) a UTF-8.
   Devuelve memoria reservada nueva; el llamante la libera. */
char *ee_latin1_to_utf8(const char *s, size_t len);

/* Lectura de enteros little-endian desde un buffer. */
static inline uint16_t ee_u16(const void *p)
{
	const unsigned char *b = (const unsigned char *)p;
	return (uint16_t)(b[0] | (b[1] << 8));
}

static inline uint32_t ee_u32(const void *p)
{
	const unsigned char *b = (const unsigned char *)p;
	return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}

#ifdef __cplusplus
}
#endif

#endif /* EE_EE_H */
