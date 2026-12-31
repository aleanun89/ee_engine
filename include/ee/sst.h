/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: texturas .sst.
 *
 * Formato verificado con los archivos reales del juego. Un .sst es una cadena
 * de fotogramas; cada uno lleva su cabecera y sus pixeles crudos:
 *
 *   primera cabecera (33 bytes)
 *     0      u8   0
 *     1      u8   indicadores (1 en casi todos; 3 y 7 en los que llevan mipmaps)
 *     2      u8   variante (1..4)
 *     3      u8   0
 *     4      u16  0
 *     6      u16  ancho
 *     8      u16  0
 *     10     u16  alto
 *     12     u32  0
 *     16     u16  0x0200
 *     18     u32  0
 *     22     u32  0
 *     26     u8   0
 *     27     u16  ancho (repetido)
 *     29     u16  alto (repetido)
 *     31     u8   bits por pixel (24 o 32)
 *     32     u8   bits de alfa (8 si son 32, 0 si son 24)
 *
 *   cabeceras siguientes (19 bytes)
 *     0      u32  2 en los archivos revisados
 *     4      u32  0
 *     8      u32  0
 *     12     u8   0
 *     13     u16  ancho
 *     15     u16  alto
 *     17     u8   bits por pixel
 *     18     u8   bits de alfa
 *
 *   pixeles: ancho * alto * (bits / 8) bytes, sin compresion.
 *
 * El canal azul y el rojo llegan en el orden habitual de Windows (BGR/BGRA);
 * el decodificador los convierte a RGBA8888.
 */
#ifndef EE_SST_H
#define EE_SST_H

#include <stddef.h>
#include <stdint.h>

#include "ee/img.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EE_SST_MAX_FRAMES 64

typedef struct {
	uint16_t width;
	uint16_t height;
	uint8_t bpp;
	size_t offset; /* posicion del primer pixel */
} ee_sst_frame;

typedef struct {
	uint8_t flags;
	uint8_t variant;
	uint16_t width;  /* del primer fotograma */
	uint16_t height;
	uint8_t bpp;
	int n_frames;
	ee_sst_frame frames[EE_SST_MAX_FRAMES];
} ee_sst_info;

/* Recorre la cadena de fotogramas.
 * Devuelve 0 si la cadena consume el archivo exacto, 1 si encaja solo en
 * parte y -1 si los datos no parecen un .sst. */
int ee_sst_parse(const void *data, size_t size, ee_sst_info *info);

/* Decodifica un fotograma a RGBA8888. 0 si va bien. */
int ee_sst_decode(const void *data, size_t size, const ee_sst_info *info, int frame, ee_image *out);

#ifdef __cplusplus
}
#endif

#endif /* EE_SST_H */
