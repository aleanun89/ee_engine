/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: tablas de sonido y decodificacion de .wav.
 *
 * Lee dbsounds.dat y las tablas que citan sus filas, y dice que sonido
 * corresponde a un objeto en un suceso. No reproduce nada ni depende de SDL.
 * Los desplazamientos y su evidencia estan en docs/SONIDO.md.
 *
 * Un sonido se cita siempre por su numero de fila en dbsounds.dat, nunca por
 * su identificador; 0 y -1 significan "sin sonido".
 */
#ifndef EE_SONIDOS_H
#define EE_SONIDOS_H

#include <stddef.h>
#include <stdint.h>

#include "ee/ssa.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EE_SONIDO_NOMBRE_MAX 100
#define EE_SONIDO_RUTA_MAX 128
#define EE_SONIDO_NINGUNO (-1)

/* Fila de dbsounds.dat. */
typedef struct {
	uint32_t id;     /* identificador propio; ninguna tabla lo usa para citar */
	int32_t fila;    /* -1 en las filas vacias */
	char nombre[EE_SONIDO_NOMBRE_MAX + 1];
	char ruta[EE_SONIDO_RUTA_MAX + 1]; /* "sounds/x.wav"; vacia si no hay sonido */
	uint32_t maximo;    /* 1 a 4; suposicion: copias que suenan a la vez */
	uint32_t categoria; /* 1 a 6; suposicion: familia y prioridad (6, ataques) */
	uint32_t campo_12;  /* 20, 30, 40 o 50; desconocido */
	int bucle;
	uint32_t volumen;   /* 0 a 100 */
} ee_sonido;

/* Bloques de animacion de cada grafico, en el orden de dbgraphics.dat. No son las filas
 * de ee/animaciones.h (EE_ANIM_*): desde la 6 van una por detras. */
enum {
	EE_BLOQUE_ATAQUE = 0,
	EE_BLOQUE_ANDAR = 1,
	EE_BLOQUE_QUIETO = 2,
	EE_BLOQUE_QUIETO_2 = 3, /* en arqueros y sacerdotes repite el ataque */
	EE_BLOQUE_MUERTE = 4,   /* sin sonido propio: suena el del objeto */
	EE_BLOQUE_5 = 5,        /* sin usar en los datos */
	EE_BLOQUE_ESPECIAL = 6, /* caza en los ciudadanos, grito en los heroes */
	EE_BLOQUE_MINA = 7,     /* en los sacerdotes, la conversion */
	EE_BLOQUE_FORRAJE = 8,
	EE_BLOQUE_GRANJA = 9,
	EE_BLOQUE_TALA = 10,
	EE_BLOQUE_OBRA = 11,
	EE_BLOQUE_ANDAR_2 = 12, /* otro paso del ciudadano */
	EE_BLOQUE_TOTAL = 13
};

typedef struct {
	int32_t inicio, fin; /* fotogramas del .cem, los dos incluidos */
	int32_t milisegundos;
	int32_t fotograma[2]; /* fotograma en el que arranca cada sonido */
	int32_t sonido[2];    /* fila de dbsounds.dat o EE_SONIDO_NINGUNO */
} ee_sonido_anim;

typedef struct {
	int presente; /* 0 en los huecos de numeracion */
	char nombre[EE_SONIDO_NOMBRE_MAX + 1];
	ee_sonido_anim anim[EE_BLOQUE_TOTAL];
} ee_sonido_grafico;

/* Columnas de sonido de dbobjects.dat, a partir de +336. */
enum {
	EE_OBJ_CREADO = 0,
	EE_OBJ_ORDEN_1,
	EE_OBJ_ORDEN_2,
	EE_OBJ_SELECCION_1,
	EE_OBJ_SELECCION_2,
	EE_OBJ_MUERTE,
	EE_OBJ_COLUMNAS
};

typedef struct {
	uint32_t id;
	char nombre[EE_SONIDO_NOMBRE_MAX + 1];
	int32_t grafico;    /* +300 */
	int32_t proyectil;  /* +220: objeto que lanza, o <= 0 */
	int32_t sonido[EE_OBJ_COLUMNAS];
} ee_sonido_objeto;

/* Fila de dbambientsounds.dat. */
typedef struct {
	uint32_t id;
	int32_t fila;
	char nombre[EE_SONIDO_NOMBRE_MAX + 1];
	int32_t sonido;
	/* Suposiciones, por sus valores: volumen y tono, mayor y menor, frecuencia y
	 * segundos entre repeticiones. */
	float volumen_max, volumen_min, tono_max, tono_min, frecuencia;
	int32_t intervalo;
} ee_sonido_ambiente;

/* Fila de dbmusic.dat. */
typedef struct {
	int32_t id;
	int32_t fila;
	char nombre[EE_SONIDO_NOMBRE_MAX + 1];
	char segmento[53]; /* fichero de Data/Music sin ".sgt" */
	float parametro[3];
	unsigned char marcas[16];
} ee_sonido_musica;

/* Fila de dbcalamity.dat. */
typedef struct {
	char nombre[EE_SONIDO_NOMBRE_MAX + 1];
	int32_t sonido[2];
} ee_sonido_calamidad;

/* Fila de dbeffects.dat que cambia una voz de un objeto, al pasar de epoca. */
typedef struct {
	uint32_t efecto;  /* numero de fila */
	int32_t objeto;
	int32_t columna;  /* EE_OBJ_... */
	int32_t sonido;
	int32_t epoca;    /* desde cual vale (0, Prehistoria), o -1 si no se sabe */
} ee_sonido_cambio;

/* Que tablas se han leido bien. */
enum {
	EE_TABLA_SONIDOS = 1,
	EE_TABLA_OBJETOS = 2,
	EE_TABLA_GRAFICOS = 4,
	EE_TABLA_AMBIENTES = 8,
	EE_TABLA_MUSICAS = 16,
	EE_TABLA_CALAMIDADES = 32,
	EE_TABLA_CAMBIOS = 64,
	EE_TABLA_TODAS = 127
};

typedef struct {
	unsigned tablas; /* mascara de EE_TABLA_... */
	ee_sonido *sonidos;
	uint32_t n_sonidos;
	ee_sonido_objeto *objetos;
	uint32_t n_objetos;
	ee_sonido_grafico *graficos; /* por identificador */
	uint32_t n_graficos;
	ee_sonido_ambiente *ambientes;
	uint32_t n_ambientes;
	ee_sonido_musica *musicas;
	uint32_t n_musicas;
	ee_sonido_calamidad *calamidades;
	uint32_t n_calamidades;
	ee_sonido_cambio *cambios;
	uint32_t n_cambios;
} ee_sonidos_db;

/* Carga las siete tablas. 0 si estan bien las tres primeras (sonidos, objetos
 * y graficos); `tablas` dice cuales de las otras faltan o estan danadas. */
int ee_sonidos_carga(ee_ssa *archivo, ee_sonidos_db *db);
void ee_sonidos_libera(ee_sonidos_db *db);

/* Pone la epoca de cada cambio de voz: `evento[e]` es el evento de la epoca `e`
 * (`event_id` de dbtechtree.dat) y sus efectos estan en db/dbevents.dat. Devuelve
 * cuantos cambios la tienen, o -1 si no se puede leer. */
int ee_sonidos_fecha_cambios(ee_sonidos_db *db, ee_ssa *archivo, const uint32_t *evento,
		unsigned n_epocas);

/* Voz de un objeto (EE_OBJ_...) en una epoca, con los cambios anteriores aplicados, o
 * EE_SONIDO_NINGUNO. */
int32_t ee_sonidos_voz(const ee_sonidos_db *db, uint32_t objeto, int columna, unsigned epoca);

/* Lee una sola tabla (EE_TABLA_...) desde memoria y la anade a `db`, que debe
 * venir a cero o de otra llamada. 0 si va bien; si no, no cambia `db`. */
int ee_sonidos_lee_tabla(ee_sonidos_db *db, unsigned tabla, const void *datos, size_t tamano);

/* Ruta de la tabla dentro del .ssa ("db/dbsounds.dat"), o NULL. */
const char *ee_sonidos_ruta_tabla(unsigned tabla);

/* Fila de dbsounds.dat, o NULL si no existe o esta vacia. */
const ee_sonido *ee_sonidos_fila(const ee_sonidos_db *db, int32_t fila);

const ee_sonido_objeto *ee_sonidos_objeto(const ee_sonidos_db *db, uint32_t id);

typedef enum {
	EE_SUCESO_CREADO = 0, /* unidad lista o edificio puesto */
	EE_SUCESO_SELECCION,
	EE_SUCESO_ORDEN,      /* en los edificios, el punto de reunion */
	EE_SUCESO_MUERTE,
	EE_SUCESO_IMPACTO,    /* muerte del proyectil que lanza el objeto */
	EE_SUCESO_ATAQUE,
	EE_SUCESO_ANDAR,
	EE_SUCESO_QUIETO,
	EE_SUCESO_QUIETO_2,
	EE_SUCESO_ESPECIAL,
	EE_SUCESO_MINA,
	EE_SUCESO_FORRAJE,
	EE_SUCESO_GRANJA,
	EE_SUCESO_TALA,
	EE_SUCESO_OBRA,
	EE_SUCESO_ANDAR_2,
	EE_SUCESO_TOTAL
} ee_suceso_sonido;

const char *ee_suceso_nombre(ee_suceso_sonido suceso);

/* Fila del sonido de un objeto en un suceso, o EE_SONIDO_NINGUNO. `variante`
 * vale 0 o 1: la seleccion y la orden tienen dos voces, y las animaciones, dos
 * sonidos con su fotograma. La fila devuelta siempre existe. */
int32_t ee_sonidos_resuelve(const ee_sonidos_db *db, uint32_t objeto,
		ee_suceso_sonido suceso, int variante);

/* Lo mismo con otro grafico: el aspecto de un objeto cambia con la epoca, y los
 * sonidos de sus animaciones van en el grafico. */
int32_t ee_sonidos_resuelve_grafico(const ee_sonidos_db *db, int32_t grafico,
		ee_suceso_sonido suceso, int variante);

/* Audio decodificado: PCM de 16 bits con signo, canales intercalados. */
typedef struct {
	int16_t *muestras;
	uint32_t cuadros; /* muestras por canal */
	uint32_t frecuencia;
	int canales;
	int bits;         /* los del fichero: 8 o 16 */
} ee_audio;

/* Decodifica un .wav PCM de 8 o 16 bits, mono o estereo. 0 si va bien. */
int ee_wav_decodifica(const void *datos, size_t tamano, ee_audio *audio);
void ee_audio_libera(ee_audio *audio);

#ifdef __cplusplus
}
#endif

#endif /* EE_SONIDOS_H */
