/* SPDX-License-Identifier: GPL-3.0-only */
/* Textos del juego: la tabla de cadenas de Language.dll (recursos RT_STRING de un
 * ejecutable de Windows). Se lee como un fichero de datos: no se ejecuta nada. */
#ifndef EE_TEXTOS_H
#define EE_TEXTOS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
	uint32_t id;
	uint32_t sitio, largo; /* en `datos`; el largo, en letras de 16 bits */
} ee_texto;

typedef struct {
	unsigned char *datos;
	size_t n_datos;
	ee_texto *textos; /* por orden de id */
	size_t n, caben;
} ee_textos;

/* 0 si va bien; -1 si no esta o no es lo que se espera. */
int ee_textos_abre(ee_textos *t, const char *ruta);
/* Lo mismo con el Language.dll del juego de ese data.ssa (la carpeta de encima). */
int ee_textos_del_juego(ee_textos *t, const char *data_ssa);
/* Con los bytes ya leidos, que copia. */
int ee_textos_lee(ee_textos *t, const void *datos, size_t n);
void ee_textos_libera(ee_textos *t);

/* Copia el texto en latin-1 y devuelve su largo, o 0 si no existe. */
size_t ee_textos_da(const ee_textos *t, uint32_t id, char *destino, size_t n);

#ifdef __cplusplus
}
#endif

#endif /* EE_TEXTOS_H */
