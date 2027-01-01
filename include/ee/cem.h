/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: modelos .cem (formato SSMF).
 *
 * Un fichero .cem contiene uno o varios bloques "SSMF" concatenados. Cada
 * bloque es un nodo con su malla. Estructura de la version 2, comprobada byte a
 * byte con los 1198 nodos de esa version (1006 del juego base y 192 de Art of
 * Conquest); str es un u32 con la longitud, incluido el 0 final, y los
 * caracteres:
 *
 *   cabecera
 *     0x00  "SSMF"                     4 bytes
 *     0x04  version                    u32 (2; la 3, en docs/FORMATOS.md)
 *     0x08  A                          u32  triangulos del mayor nivel
 *     0x0c  V                          u32  vertices del nodo
 *     0x10  P                          u32  puntos de anclaje
 *     0x14  M                          u32  materiales
 *     0x18  X                          u32  fotogramas de animacion
 *     0x1c  nodos hijos                u32; los nodos van en preorden
 *     0x20  L                          u32  niveles de detalle
 *     0x24  nombre                     str
 *   centro                             3 f32: centro de la caja envolvente
 *   L niveles                          u32 n y n*3 indices u32, relativos al
 *                                      primer vertice de su material
 *   M materiales
 *     nombre                           str (puede estar vacio)
 *     indice de material               u32: la parte "player color" repite el
 *                                      del material al que pertenece
 *     L tramos                         u32 primer triangulo, u32 cuantos
 *     vertices                         u32 primero, u32 cuantos
 *     textura                          str
 *   P nombres de puntos de anclaje     str
 *   X fotogramas
 *     radio                            f32: esfera envolvente
 *     V vertices                       8 f32: x y z  nx ny nz  u v
 *     P posiciones de anclaje          3 f32
 *     matriz 4x4 por filas             coloca el nodo respecto a su padre
 *     caja minima/maxima               6 f32
 *
 * Los tramos de los materiales cubren cada nivel entero y no se pisan. Los
 * indices valen para todos los fotogramas; las UV pueden cambiar de uno a otro.
 *
 * Los datos no estan alineados a 4 bytes: todas las lecturas se hacen por
 * bytes.
 */
#ifndef EE_CEM_H
#define EE_CEM_H

#include <stddef.h>
#include <stdint.h>

#include "ee/ssa.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EE_CEM_FLOATS 8
#define EE_CEM_MAX_LODS 16
#define EE_CEM_MATRIX 12 /* 3 filas de 4: giro y traslacion */
#define EE_CEM_NAME_MAX 64
#define EE_CEM_MAX_NAMES 16
#define EE_CEM_MAX_MATERIALS 8

/* Tope de fotogramas de animacion por nodo. */
#define EE_CEM_MAX_FRAMES 1024

/* Versiones vistas en los ficheros del juego. La 3 (once modelos del juego base) tiene
 * otra disposicion, descrita en docs/FORMATOS.md; al leerla queda como la 2, con un solo
 * nivel de detalle. */
#define EE_CEM_VERSION_2 2u
#define EE_CEM_VERSION_3 0x00030001u

typedef struct {
	float f[EE_CEM_FLOATS]; /* x y z nx ny nz u v */
} ee_cem_vertex;

/* Un material de la malla. En el formato la parte de color de jugador es un
 * material mas, de nombre "player color". Aqui todos sus triangulos quedan en
 * el tramo "extra" y los de los demas materiales en el "principal". */
typedef struct {
	char name[EE_CEM_NAME_MAX]; /* nombre del material; puede estar vacio */
	char tex[EE_CEM_NAME_MAX];  /* nombre de textura; puede diferir del nombre */
	uint32_t id;                /* indice de material segun el fichero */

	uint32_t main_base, main_verts;   /* rango de vertices del tramo principal */
	uint32_t extra_base, extra_verts; /* rango de vertices del tramo extra */

	/* por nivel: primer triangulo del material dentro del grupo, y cuantos
	 * triangulos tiene de cada tramo */
	uint32_t lod_first[EE_CEM_MAX_LODS];
	uint32_t lod_main[EE_CEM_MAX_LODS];
	uint32_t lod_extra[EE_CEM_MAX_LODS];

	int player_color; /* 1 si es la parte de color de jugador */
} ee_cem_material;

typedef struct {
	uint32_t version;
	char name[EE_CEM_NAME_MAX]; /* nombre del nodo */
	char tex[EE_CEM_NAME_MAX];  /* primera textura no vacia de sus materiales */
	char names[EE_CEM_MAX_NAMES][EE_CEM_NAME_MAX]; /* texturas, materiales y anclajes */
	int n_names;                 /* cadenas no vacias guardadas en names */

	uint32_t n_tris;       /* A: tamano del mayor grupo de indices */
	uint32_t n_verts;      /* B: vertices totales */

	uint32_t n_lods;
	uint32_t lod_tris[EE_CEM_MAX_LODS]; /* triangulos de cada grupo */
	uint32_t lod_main[EE_CEM_MAX_LODS]; /* triangulos principales de cada nivel */
	uint32_t *lod_index;                /* desplazamiento de cada nivel en indices */
	uint32_t *indices;                  /* indices de todos los niveles, en orden */
	uint32_t n_indices;

	/* Materiales del nodo. Solo es 0 en las mallas que construye el motor
	 * (terreno, pruebas): ahi los indices son absolutos y los triangulos que
	 * van detras de lod_main[l] son los de color de jugador. */
	int n_materials;
	ee_cem_material materials[EE_CEM_MAX_MATERIALS];

	ee_cem_vertex *verts; /* n_verts: el fotograma 0 (la malla) */

	/* Fotogramas de animacion del nodo: n_frames bloques de n_verts
	 * vertices. `frames` es el bloque completo y `verts` apunta al primer
	 * fotograma. Un nodo sin animacion tiene n_frames = 1. */
	int n_frames;
	ee_cem_vertex *frames; /* n_frames * n_verts */

	/* Por fotograma, la matriz que lleva el nodo al espacio del modelo. Los
	 * vertices, el centro y el radio ya la traen aplicada. */
	float *matrices; /* n_frames * EE_CEM_MATRIX */
	uint32_t n_children;

	float center[3]; /* centro de la caja envolvente */
	float radius;    /* radio de la esfera envolvente */

	size_t chunk_offset; /* posicion del bloque SSMF en el fichero */
	/* Solo en la version 3: cuantos puntos de anclaje hay y donde estan en el fichero sus
	 * nombres y, en el fotograma 0, sus posiciones; ancla_paso, hasta las del siguiente. */
	uint32_t anclas;
	size_t ancla_nombres, ancla_puntos, ancla_paso;
	int has_mesh;        /* 1 si hay indices y vertices */
} ee_cem;

/* Numero de bloques SSMF del fichero. */
int ee_cem_count(const void *data, size_t size);

/* Carga el bloque numero `index` (0 = el primero). 0 si la cabecera se pudo
 * leer; mire has_mesh para saber si el nodo tiene malla. -1 si no existe. */
int ee_cem_load_chunk(const void *data, size_t size, int index, ee_cem *out);

/* Carga el primer bloque con malla; si ninguno la tiene, el primero. */
int ee_cem_load(const void *data, size_t size, ee_cem *out);

void ee_cem_free(ee_cem *m);

/* Triangulos de un nivel: devuelve el puntero a sus indices y, si los
 * punteros no son NULL, cuantos son principales y cuantos en total. */
const uint32_t *ee_cem_lod(const ee_cem *m, int lod, uint32_t *n_main, uint32_t *n_all);

/* Materiales del nodo. 0 si el nodo no trae bloques de material legibles. */
int ee_cem_material_count(const ee_cem *m);

/* Material numero `mat` (0 = el primero), o NULL si no existe. */
const ee_cem_material *ee_cem_get_material(const ee_cem *m, int mat);

/* Triangulos de un material en un nivel: devuelve el puntero a sus indices
 * (absolutos) y, si los punteros no son NULL, cuantos son del tramo principal
 * y cuantos en total. NULL si el material o el nivel no existen. */
const uint32_t *ee_cem_lod_material(const ee_cem *m, int lod, int mat, uint32_t *n_main,
		uint32_t *n_all);

/* Fotogramas de animacion del nodo, incluido el 0 (que es la malla). */
int ee_cem_frame_count(const ee_cem *m);

/* Vertices del fotograma `frame` (0 = la malla); NULL si no existe. */
const ee_cem_vertex *ee_cem_frame_verts(const ee_cem *m, int frame);

/* Fotograma de la textura que le corresponde a un material: un .sst puede traer
 * varias imagenes, y el indice de material del fichero es el numero de imagen.
 * Si se pasa de las que hay vale la 0 (bld_thetempleofzeus_04, o los materiales
 * con un .sst propio); eso lo comprueba quien abre la textura. -1 si el
 * material no existe. */
int ee_cem_material_frame(const ee_cem *m, int mat);

void ee_cem_position(const ee_cem *m, uint32_t i, float out[3]);
void ee_cem_normal(const ee_cem *m, uint32_t i, float out[3]);
void ee_cem_uv(const ee_cem *m, uint32_t i, float out[2]);

/* Textura de un nodo: prueba cada uno de sus nombres y, si ninguno es una
 * textura del archivo, el nombre del fichero del modelo mas "t" (convencion
 * del juego: models/X.cem -> textures/Xt.sst). Devuelve el indice de la
 * entrada o -1; `which_name`, si no es NULL, recibe el indice del nombre que
 * sirvio, o -1 si sirvio el respaldo, o -2 si no hay textura. */
int ee_cem_find_texture(const ee_ssa *a, const ee_cem *m, const char *model_path,
		int *which_name);

/* Textura de un material: devuelve el indice de la entrada del archivo y, en
 * `frame`, lo que diga ee_cem_material_frame. Si el nombre de textura del
 * material no existe tal cual, se prueba sin la letra A/B final: los
 * materiales "XAT" y "XBT" comparten el archivo "Xt.sst". Si el material no trae nombre de textura se usa el respaldo del
 * nodo (sus nombres y, si no, el nombre del fichero del modelo mas "t").
 * -1 si no hay textura. */
int ee_cem_find_material_texture(const ee_ssa *a, const ee_cem *m, int mat,
		const char *model_path, int *frame, int *which_name);

/* 1 si la malla de ese nivel es cerrada: cada arista, considerada por
 * posiciones y no por indices de vertice, la comparten exactamente dos
 * triangulos con giros opuestos. En una malla cerrada se pueden descartar las
 * caras traseras; en una abierta (banderas, hojas, vallas) no, porque se
 * verian huecos. `n_boundary` y `n_edges`, si no son NULL, reciben cuantas
 * aristas se quedan sin pareja y cuantas hay en total. */
int ee_cem_is_closed(const ee_cem *m, int lod, uint32_t *n_boundary, uint32_t *n_edges);

/* Estadisticas de aristas de un nivel, para decidir el descarte de caras con
 * otros criterios. 0 si se pudieron calcular, -1 si el nodo no tiene malla.
 * `n_boundary` cuenta las aristas dirigidas sin su opuesta (los bordes de una
 * malla abierta), `n_dup` las aristas dirigidas repetidas (geometria duplicada
 * con el mismo giro) y `n_edges` el total de aristas (3 por triangulo). */
int ee_cem_edge_stats(const ee_cem *m, int lod, uint32_t *n_boundary, uint32_t *n_dup,
		uint32_t *n_edges);

#ifdef __cplusplus
}
#endif

#endif /* EE_CEM_H */
