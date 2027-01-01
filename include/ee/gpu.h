/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: dibujo de la partida con la GPU.
 *
 * Usa solo lo que comparten OpenGL ES 2.0 y OpenGL 2.1, mas extensiones que se piden al
 * arrancar y sin las que tambien funciona. No abre ventanas ni enlaza con OpenGL: quien lo
 * usa crea el contexto (en ee-play, SDL2) y da la funcion que busca las de OpenGL. Todas
 * las llamadas van en el hilo de ese contexto.
 *
 * Un fotograma: ee_gpu_empieza, lo que se quiera en cualquier orden (se apunta) y
 * ee_gpu_pinta, que lo dibuja: mapa de sombras, suelo, modelos, translucidos y luces. Despues,
 * ee_gpu_capa pone encima la interfaz, que sigue haciendose por software. Las mallas y las
 * texturas se suben la primera vez que se usan y se recuerdan por la direccion de sus datos: al
 * liberarlas hay que llamar a ee_gpu_olvida. */
#ifndef EE_GPU_H
#define EE_GPU_H

#include "ee/render.h"
#include "ee/sombras.h"
#include "ee/suelo.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Como SDL_GL_GetProcAddress. */
typedef void *(*ee_gpu_busca)(const char *nombre);

/* Prepara el dibujo en el contexto actual. -1 y el motivo en `error` si no puede ser. */
int ee_gpu_abre(ee_gpu_busca busca, char *error, size_t n_error);
void ee_gpu_cierra(void);
const char *ee_gpu_nombre(void);
/* 1 si detras no hay una GPU, sino otro rasterizador por software: el propio va mejor. */
int ee_gpu_es_software(void);
/* Suelta las mallas, las texturas y el suelo subidos; se vuelven a subir si hacen falta. */
void ee_gpu_olvida(void);

/* `ancho` x `alto` es el tamano de la ventana y `aspecto`, el de la imagen. */
void ee_gpu_empieza(int ancho, int alto, const ee_camera *cam, float aspecto);
/* Detras de ella: el color 0xRRGGBB de donde no hay nada, para este fotograma. */
void ee_gpu_fondo(uint32_t color);

void ee_gpu_suelo(const ee_suelo *s, float tiempo);
/* Velo de lo que no se ve: de 0, negro, a 255, a la vista. Una casilla mide `celda` celdas. */
void ee_gpu_niebla(const unsigned char *velo, int columnas, int filas, float celda);
/* Encuadre del mapa de sombras (ee_sombras_encuadra); sin el no hay sombras. */
void ee_gpu_sombras(const ee_sombras *encuadre);
void ee_gpu_sombra_modelo(const ee_draw *d);

/* Devuelve los triangulos. `alfa` menor que 1 lo hace translucido entero, sin que se vean
 * unas partes del modelo a traves de otras. */
int ee_gpu_modelo(const ee_draw *d, float alfa);
/* Imagen de cara a la camara, de `lado` celdas. Con `suma` se suma a lo que hay detras. */
void ee_gpu_imagen(const ee_image *img, int suma, const unsigned char *tinte, const float pos[3],
		float lado, float alfa, unsigned semilla);
/* Trazo de un pixel. `color` es 0xRRGGBB. */
void ee_gpu_trazo(const float a[3], const float b[3], unsigned color, float alfa);
/* Cuadrilatero sobre el suelo, debajo de los modelos. */
void ee_gpu_mancha(const float p[4][3], unsigned color, float alfa);
/* Lo mismo con un alfa por esquina. */
void ee_gpu_mancha_degradada(const float p[4][3], unsigned color, const float alfa[4]);

void ee_gpu_pinta(void);
/* Con los bordes suaves, que es como empieza, o sin ellos. En OpenGL ES no se pueden quitar. */
void ee_gpu_suaviza(int si);

/* Imagen RGBA con el color ya multiplicado por su alfa, estirada sobre toda la ventana. */
void ee_gpu_capa(const unsigned char *rgba, int ancho, int alto, int ventana_w, int ventana_h);
/* Copia la ventana en `rgba`, con la fila de arriba primero. */
void ee_gpu_lee(unsigned char *rgba, int ancho, int alto);
/* Espera a que la GPU acabe, para medir. */
void ee_gpu_espera(void);

typedef struct {
	unsigned llamadas, modelos;
	unsigned long triangulos;
	int instancias; /* 1 si se agrupan los modelos iguales */
} ee_gpu_medida;
void ee_gpu_mide(ee_gpu_medida *m);

#ifdef __cplusplus
}
#endif

#endif /* EE_GPU_H */
