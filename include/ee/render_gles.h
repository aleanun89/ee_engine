/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: backend acelerado opcional (OpenGL ES 2.0).
 *
 * Es un camino alternativo al rasterizador por software de src/render.c. Dibuja
 * las mismas mallas (ee_cem) con la misma camara (ee_camera) y el mismo modelo
 * de luz por vertice, pero dentro de un contexto GLES 2.0 fuera de pantalla
 * (EGL con superficie pbuffer), de modo que no hace falta ventana ni SDL2.
 *
 * Solo se compila con -DEE_HAVE_GLES (make GLES=1). Sin esa macro todas las
 * funciones devuelven -1 y no hacen nada, y la compilacion de 32 bits y la de
 * 64 bits siguen siendo identicas a las de siempre.
 *
 * Las mallas y las texturas que se van a dibujar mas de una vez se registran con
 * ee_gles_retain_*(): se suben una vez a la GPU y se quedan alli. Lo que no se
 * registra se sube en cada dibujo, como un recurso de usar y tirar.
 *
 * No se busca equivalencia pixel a pixel con el rasterizador por software: las
 * reglas de relleno y el muestreo de textura son los de la implementacion de
 * GL que haya en la maquina. Con las opciones a cero el aspecto es el mismo;
 * `ee-gles --compara` mide la diferencia.
 */
#ifndef EE_RENDER_GLES_H
#define EE_RENDER_GLES_H

#include "ee/render.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 1 si el backend se compilo con EE_HAVE_GLES. */
int ee_gles_available(void);

/* Ultimo error del backend; cadena vacia si no hay ninguno. */
const char *ee_gles_error(void);

/* Calidad del dibujo. Todo a cero = el aspecto del rasterizador por software. */
typedef struct {
	int samples;     /* muestras por pixel (MSAA): 0 = sin suavizado */
	int mipmaps;     /* 1 = niveles de mipmap y filtro trilineal al reducir */
	int anisotropy;  /* filtro anisotropico maximo; 0 o 1 = no */
	/* 1 = en las mallas opacas sin descarte dibuja primero las caras que miran a
	 * la camara y aleja un poco las traseras: donde el modelo tiene dos caras en
	 * el mismo plano (velas, escudos) gana siempre la que se ve de frente */
	int caras_frontales;
	int solo_basico; /* 1 = no usa extensiones (comprueba las alternativas) */
} ee_gles_options;

/* Opciones para el siguiente ee_gles_init(); NULL = todo a cero. Lo que la
 * maquina no ofrece se reduce a lo mas parecido. */
void ee_gles_set_options(const ee_gles_options *o);
/* Lo que esta activo de verdad en el contexto actual. */
void ee_gles_get_options(ee_gles_options *o);

/* Crea un contexto GLES 2.0 de width x height. 0 si va bien, -1 si no. */
int ee_gles_init(int width, int height);
void ee_gles_shutdown(void);
int ee_gles_width(void);
int ee_gles_height(void);

/* Borra el color y la profundidad. */
void ee_gles_clear(unsigned char r, unsigned char g, unsigned char b);

/* Deja residente en la GPU una malla (todos sus fotogramas y niveles) o una
 * textura. Se identifican por su direccion: el contenido no puede cambiar
 * mientras esten registradas y hay que llamar a ee_gles_release_*() ANTES de
 * liberarlas. La subida se hace en el primer dibujo, y se repite sola si el
 * contexto se vuelve a crear. 0 si va bien, -1 si el puntero es NULL o el
 * backend no esta compilado. */
int ee_gles_retain_mesh(const ee_cem *mesh);
int ee_gles_retain_texture(const ee_image *tex);
void ee_gles_release_mesh(const ee_cem *mesh);
void ee_gles_release_texture(const ee_image *tex);
/* Olvida todos los recursos registrados. */
void ee_gles_release_all(void);

/* Contadores desde ee_gles_init() o desde la ultima puesta a cero. */
typedef struct {
	unsigned long draws;            /* llamadas de dibujo a GL */
	unsigned long triangles;
	unsigned long mesh_uploads;
	unsigned long texture_uploads;
	unsigned long long bytes;       /* bytes subidos a la GPU */
} ee_gles_stats;

void ee_gles_get_stats(ee_gles_stats *s);
void ee_gles_reset_stats(void);

/* Dibuja una malla con la misma estructura ee_draw que usa el rasterizador por
 * software. Devuelve el numero de triangulos dibujados. */
int ee_gles_draw(const ee_draw *d, const ee_camera *cam);

/* Lee el fotograma como RGBA de 8 bits con la fila superior primero. -1 si no
 * hay contexto o si GL ha dado un error desde la ultima lectura (el motivo, en
 * ee_gles_error()). */
int ee_gles_read(unsigned char *rgba);

/* Version y renderizador del contexto, o "" si no hay ninguno. */
const char *ee_gles_renderer(void);

#ifdef __cplusplus
}
#endif

#endif /* EE_RENDER_GLES_H */
