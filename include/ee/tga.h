/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: imagenes .tga.
 *
 * Se soportan los tipos 2 (color real sin comprimir), 3 (escala de grises),
 * 10 y 11 (los mismos con RLE), de 24 y 32 bits, y el origen de filas
 * indicado en el descriptor.
 */
#ifndef EE_TGA_H
#define EE_TGA_H

#include <stddef.h>

#include "ee/img.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Devuelve 0 si la imagen se decodifica por completo. */
int ee_tga_decode(const void *data, size_t size, ee_image *out);

#ifdef __cplusplus
}
#endif

#endif /* EE_TGA_H */
