/* SPDX-License-Identifier: GPL-3.0-only */
/* Sombras de los modelos sobre el suelo, por software.
 *
 * Es un mapa de sombras visto desde el sol, pero en vez de una camara usa una
 * proyeccion oblicua: cada punto (x, y, z) cae, siguiendo el rayo de luz, en el
 * punto (x - z * lx / lz, y - z * ly / lz) del plano z = 0, y el mapa guarda la
 * altura maxima de lo que tapa el sol en ese rayo. Un punto del suelo esta en
 * sombra si el mapa tiene ahi algo mas alto que el. Asi la sombra sigue el
 * relieve y, por muchos modelos que se solapen, cada pixel se oscurece una vez.
 *
 * Uso en cada fotograma: ee_sombras_prepara, un ee_sombras_modelo por malla y,
 * con el suelo ya dibujado y antes que los modelos, ee_sombras_aplica. */
#ifndef EE_SOMBRAS_H
#define EE_SOMBRAS_H

#include "ee/render.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
	int ancho, alto;       /* texeles en uso este fotograma */
	float x0, y0;          /* esquina del mapa en el plano z = 0 */
	float texel;           /* lado de un texel, en celdas */
	float corre_x, corre_y; /* lo que corre la sombra por unidad de altura */
	float *altura;         /* altura maxima por texel */
	size_t capacidad;
	float *cima;           /* lo mismo por bloque de texeles, para descartar deprisa */
	int bloques_x, bloques_y;
	size_t capacidad_bloques;
	unsigned char *baldosa; /* 1 en las partes de la pantalla que pueden tener sombra */
	int baldosas_x, baldosas_y;
	size_t capacidad_baldosas;
	struct ee_sombras_cola *cola; /* mallas de este fotograma */
} ee_sombras;

/* Encuadra el mapa en el suelo que ve la camara. `luz` apunta hacia el sol
 * (luz[2] > 0); `limite` es el rectangulo del mapa del juego (x0, y0, x1, y1);
 * `zmax`, la altura maxima del suelo, y `lado`, los texeles que puede medir como
 * mucho cada lado. 0 si hay algo que dibujar. La estructura empieza a ceros y se
 * reutiliza de un fotograma a otro. */
int ee_sombras_prepara(ee_sombras *s, const ee_camera *cam, float aspecto, const float luz[3],
		const float limite[4], float zmax, int lado);
/* Solo el encuadre: x0, y0, texel, ancho, alto y corre_x, corre_y. Es lo que necesita quien
 * dibuja el mapa en la GPU, y basta para ee_sombras_toca. */
int ee_sombras_encuadra(ee_sombras *s, const ee_camera *cam, float aspecto, const float luz[3],
		const float limite[4], float zmax, int lado);
void ee_sombras_libera(ee_sombras *s);

/* 1 si la sombra de la esfera puede caer en el mapa. */
int ee_sombras_toca(const ee_sombras *s, float x, float y, float z, float radio);

/* Anade la sombra de una malla. De `d` se usan la malla, el nivel, el material,
 * el fotograma, la matriz y, con alpha_test, la textura en uv_a y uv_b: las hojas
 * dan sombra de hoja. Solo la apunta: la malla y la textura tienen que seguir donde
 * estan hasta ee_sombras_aplica, que reparte el trabajo entre los hilos. */
void ee_sombras_modelo(ee_sombras *s, const ee_draw *d);

/* Oscurece lo dibujado en `fb` que este en sombra, a partir de su profundidad.
 * Lo que queda por debajo de z = 0 es el fondo del agua: ahi la sombra se pinta
 * sobre la superficie y mas suave. */
void ee_sombras_aplica(ee_sombras *s, ee_framebuffer *fb, const ee_camera *cam);

#ifdef __cplusplus
}
#endif

#endif /* EE_SOMBRAS_H */
