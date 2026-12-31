/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: rasterizador 3D por software.
 *
 * Dibuja en un bufer de color RGBA8888 con bufer de profundidad, sin OpenGL:
 * el triangulo se recorta contra el plano cercano, se proyecta y se rellena
 * con interpolacion de coordenadas de textura con correccion de perspectiva.
 * Sirve para el visor y para generar imagenes de comprobacion sin ventana.
 */
#ifndef EE_RENDER_H
#define EE_RENDER_H

#include "ee/cem.h"
#include "ee/img.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
	int width;
	int height;
	unsigned char *color; /* RGBA8888 */
	float *depth;         /* z en coordenadas de pantalla, menor = mas cerca */
} ee_framebuffer;

int ee_fb_init(ee_framebuffer *fb, int width, int height);
void ee_fb_clear(ee_framebuffer *fb, unsigned char r, unsigned char g, unsigned char b);
void ee_fb_free(ee_framebuffer *fb);

typedef struct {
	float eye[3];
	float target[3];
	float up[3];
	float fov_deg;
	float near_plane;
	float far_plane;
} ee_camera;

/* Matriz 4x4 en orden por filas (m[fila*4+columna]). */
typedef struct {
	float m[16];
} ee_mat4;

void ee_mat4_identity(ee_mat4 *m);
void ee_mat4_mul(ee_mat4 *out, const ee_mat4 *a, const ee_mat4 *b);
void ee_mat4_translate(ee_mat4 *m, float x, float y, float z);
void ee_mat4_scale(ee_mat4 *m, float x, float y, float z);
void ee_mat4_rotate_y(ee_mat4 *m, float radians);
void ee_mat4_rotate_x(ee_mat4 *m, float radians);
void ee_mat4_rotate_z(ee_mat4 *m, float radians);

/* Matriz de vista y de proyeccion, en orden por filas. */
void ee_view_matrix(const ee_camera *cam, ee_mat4 *out);
void ee_proj_matrix(const ee_camera *cam, float aspect, ee_mat4 *out);

/* Luz direccional fija en coordenadas de mundo (z hacia arriba). */
void ee_render_set_light(float x, float y, float z, float ambient, float diffuse);

/* Luz ambiente segun la orientacion y sol de color, solo del rasterizador por
 * software: lo que mira hacia arriba recibe `cielo` y lo que mira hacia abajo,
 * `suelo`, con lo intermedio entre los dos, y el sol suma `sol` por el coseno
 * (rojo, verde y azul). La direccion es la de ee_render_set_light. Con esta luz
 * un texel puede salir mas claro que en su textura, hasta EE_LUZ_TOPE. Un puntero
 * NULL vuelve a la luz de ee_render_set_light, que es la de partida. */
#define EE_LUZ_TOPE 1.3f
void ee_render_set_sky(const float cielo[3], const float suelo[3], const float sol[3]);

/* Estado actual de la luz y del muestreo, para que otros backends (por ejemplo
 * el de OpenGL ES) usen lo mismo que el rasterizador por software. */
void ee_render_get_light(float light[3], float *ambient, float *diffuse);
int ee_render_get_filter(void);
/* 1 si la luz es la de ee_render_set_sky. */
int ee_render_get_sky(float cielo[3], float suelo[3], float sol[3]);

/* Muestreo de texturas: 0 = punto mas cercano (por defecto), 1 = bilineal. */
void ee_render_set_filter(int bilinear);

/* Una malla con su transformacion y su aspecto. */
typedef struct {
	const ee_cem *mesh;
	int lod;              /* nivel de detalle; -1 = el mas detallado */
	ee_mat4 model;
	const ee_image *tex;  /* NULL = color plano */
	int uv_a, uv_b;       /* campos del vertice usados como u y v; -1 = sin textura */
	float uv_scale_x, uv_scale_y; /* 0 = 1; escala periodica de la textura */
	unsigned char color[4]; /* color plano si no hay textura */
	int tint_extra;       /* 1 = los triangulos extra se tinen con tint */
	unsigned char tint[4];
	int alpha_test;       /* 1 = descarta los texeles con alfa < 128 */
	int blend;            /* EE_BLEND_* */
	int cull;             /* EE_CULL_* */
	/* Material que se dibuja: -1 (o fuera de rango) = todos los del nodo. Con
	 * un material concreto solo se dibujan sus triangulos, y su tramo extra
	 * solo se tine si el material declara el color de jugador. */
	int material;
	/* Fotograma de animacion del nodo: 0 = la malla. */
	int frame;
} ee_draw;

#define EE_BLEND_OPAQUE 0  /* escribe el color tal cual */
#define EE_BLEND_ALPHA 1   /* mezcla con el fondo segun el alfa de la textura */
#define EE_BLEND_ADD 2     /* suma al fondo (efectos de luz) */

#define EE_CULL_NONE 0   /* dibuja las dos caras */
#define EE_CULL_BACK 1   /* descarta las caras que miran away de la camara */
#define EE_CULL_FRONT 2  /* descarta las que miran hacia la camara */

/* Dibuja una malla. Devuelve el numero de triangulos dibujados. */
int ee_render_draw(ee_framebuffer *fb, const ee_draw *d, const ee_camera *cam);

/* Cola de dibujo, para repartirlo entre hilos. Mientras esta abierta, ee_render_draw
 * apunta lo que iria a `fb` en vez de dibujarlo (y devuelve los mismos triangulos),
 * asi que las mallas y las texturas tienen que seguir donde estan hasta el final.
 * Solo puede haber una abierta. El resultado es el mismo que sin ella. */
typedef struct ee_cola ee_cola;

/* Abre la cola, vacia. Con `c` NULL la crea; si no, reutiliza su memoria. */
ee_cola *ee_render_cola_abre(ee_cola *c, ee_framebuffer *fb);
/* La cierra y dibuja lo que hay en ella. */
void ee_render_cola_pinta(ee_cola *c);
/* Lo mismo en dos partes, para quien reparte las bandas: cerrarla deja listos los
 * triangulos, y cada banda dibuja las filas de `y0` a `y1`, con el final fuera. Se
 * pueden dibujar a la vez bandas que no se pisen. */
void ee_render_cola_cierra(ee_cola *c);
void ee_render_cola_banda(const ee_cola *c, int y0, int y1);
void ee_render_cola_libera(ee_cola *c);

/* Rectangulo de pantalla que puede tocar ee_render_draw con `d`, en pixeles de un
 * bufer de `width` x `height`: x0, y0, x1, y1, con el final fuera. Vale para
 * todos los materiales del nivel de `d`. 0 si no toca la pantalla. */
int ee_render_rect(const ee_draw *d, const ee_camera *cam, int width, int height, int rect[4]);

/* Atajo: nivel mas detallado, sin transformacion y con la textura en los
 * campos 6 y 7 (los de los modelos .cem). */
int ee_render_mesh(ee_framebuffer *fb, const ee_cem *mesh, const ee_camera *cam,
		const ee_image *tex, int uv_a, int uv_b);

/* Caja envolvente del modelo (minimo y maximo por eje). */
int ee_mesh_bounds(const ee_cem *mesh, float min[3], float max[3]);

/* Sonda para decidir el descarte de caras: dibuja la malla en un bufer pequeno
 * desde 17 direcciones con la camara por encima del suelo (z hacia arriba), una
 * vez con todas las caras y otra solo con las delanteras, y mide que fraccion
 * de los pixeles dibujados se queda sin nada al descartar las traseras.
 * `max_frac` recibe la peor direccion y `mean_frac` la media; una malla de una
 * sola cara (bandera, hoja, valla) da valores altos y en ella no se pueden
 * descartar las caras traseras. 0 si se pudo medir, -1 si la malla no tiene
 * geometria visible. */
int ee_render_cull_loss(const ee_cem *mesh, int lod, float *max_frac,
		float *mean_frac);

#ifdef __cplusplus
}
#endif

#endif /* EE_RENDER_H */
