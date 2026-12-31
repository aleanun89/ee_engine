/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: imagenes RGBA8888 en memoria y salida PNG. */
#ifndef EE_IMG_H
#define EE_IMG_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
	int width;
	int height;
	unsigned char *px; /* RGBA8888, 4 bytes por pixel, fila superior primero */
	/* Niveles reducidos, seguidos, del 1 al n_mips; NULL si no se han hecho. */
	unsigned char *mips;
	int n_mips;
} ee_image;

void ee_image_init(ee_image *img);
void ee_image_free(ee_image *img);
int ee_image_alloc(ee_image *img, int width, int height);

/* Calcula los niveles reducidos hasta 1x1 (mitad de lado cada uno). En las
 * texturas de recorte conserva la parte de texeles que se ve, o las hojas y las
 * vallas desaparecerian al alejarse. Hay que repetirlo si cambia px. */
int ee_image_build_mips(ee_image *img);

/* Texeles y tamano de un nivel (0 = la imagen); si no hay tantos, el ultimo. */
const unsigned char *ee_image_level(const ee_image *img, int level, int *width, int *height);

/* Escribe la imagen como PNG (RGBA de 8 bits, sin compresion). 0 si va bien. */
int ee_image_write_png(const ee_image *img, const char *path);

#ifdef __cplusplus
}
#endif

#endif /* EE_IMG_H */
