/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: animaciones y efectos de los objetos.
 *
 * Que fotogramas del .cem son cada accion, con que modelo y textura, y que proyectil,
 * fogonazo y explosion tiene cada objeto. Sale de dbgraphics.dat, dbgfxeffects.dat y
 * dbobjects.dat; lo medido y lo supuesto esta en docs/ANIMACIONES.md. */
#ifndef EE_ANIMACIONES_H
#define EE_ANIMACIONES_H

#include <stddef.h>
#include <stdint.h>

#include "ee/cem.h"
#include "ee/graphics.h"
#include "ee/ssa.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Filas de la tabla de animaciones, en su orden. */
enum {
	EE_ANIM_ATAQUE = 0,
	EE_ANIM_ANDAR,
	EE_ANIM_QUIETO,
	EE_ANIM_QUIETO2,
	EE_ANIM_MUERTE,
	EE_ANIM_RESTO, /* el cuerpo en el suelo */
	EE_ANIM_6,     /* vacia en todos los graficos */
	EE_ANIM_CAZA,  /* en los heroes, su grito de guerra */
	EE_ANIM_MINA,  /* en los sacerdotes, la conversion */
	EE_ANIM_FORRAJE,
	EE_ANIM_GRANJA,
	EE_ANIM_TALA,
	EE_ANIM_OBRA,
	EE_ANIM_CARGA, /* andar con la carga a cuestas */
	EE_ANIM_N
};

/* Una accion. No la hay si `n` es 0. */
typedef struct {
	int inicio, n;     /* primer fotograma y cuantos */
	float segundos;    /* lo que dura cada uno; 0 si es una pose */
	float pausa;       /* segundos entre una vez y la siguiente (suposicion) */
	int clave;         /* fotograma del golpe, contado desde `inicio` */
} ee_anim;

typedef struct {
	ee_anim fila[EE_ANIM_N];
	/* Modelo y textura propios de cada fila; vacios si son los del grafico. */
	char modelo[EE_ANIM_N][EE_GRAPHICS_PATH_MAX + 1];
	char textura[EE_ANIM_N][EE_GRAPHICS_PATH_MAX + 1];
} ee_anim_grafico;

/* Un efecto de dbgfxeffects.dat. */
typedef struct {
	int tipo;          /* +108: EE_EFECTO_* o algun otro */
	int grafico;       /* +116, o -1 */
	float desde, hasta;/* +120 y +124: tamano al nacer y al morir */
	float vida;        /* +140, en segundos */
	float cada;        /* +144, segundos entre emisiones */
	int cuantos;       /* +152, por emision */
	int hijo[3];       /* +156, +160 y +164, o -1 */
	float alfa;        /* +172; en los emisores, un angulo */
	float sube;        /* +180 */
	float rapidez, varia; /* +188 y +192, de los emisores */
	float radio;       /* +216 */
} ee_efecto;

enum {
	EE_EFECTO_ESTELA = 3,
	EE_EFECTO_CHISPA = 6,
	EE_EFECTO_SANGRE = 7,
	EE_EFECTO_FOGONAZO = 9,
	EE_EFECTO_ONDA = 18,
	EE_EFECTO_HUMO_BOCA = 20,
	EE_EFECTO_EXPLOSION_3D = 24,
	EE_EFECTO_SALPICA = 27,
	EE_EFECTO_HUMO_CAIDA = 30,
	EE_EFECTO_RAYO = 33,      /* trazadoras y laseres */
	EE_EFECTO_PROYECTIL = 38, /* granadas de tanque */
	EE_EFECTO_NUCLEAR = 40,
	EE_EFECTO_PARTICULA = 46,
	EE_EFECTO_TROZO = 57,
	EE_EFECTO_EMISOR = 58,
	EE_EFECTO_GRUPO = 59
};

/* Los efectos que cita un objeto de dbobjects.dat; 0 si no hay. */
typedef struct {
	int cae;       /* +588: al morir; en un proyectil, al dar en el blanco */
	int fogonazo;  /* +596: al atacar */
	int chispas;   /* +620: al recibir un golpe, lo que no sangra */
	int sangre;    /* +624: lo mismo, lo que sangra */
	int estela;    /* +628: mientras existe */
	int envuelto;  /* +636: la bola de fuego de los proyectiles que arden */
	int disparo;   /* +668: trazadora, granada, laser o humo del arma */
	int arco;      /* +538: el proyectil describe un arco */
	int andamio;   /* +804: el objeto de los andamios de su obra */
	int escombros; /* +808: el que queda al caer */
} ee_objeto_fx;

typedef struct {
	ee_anim_grafico **graficos; /* por ID; NULL si no tiene ninguna fila */
	uint32_t n_graficos;
	ee_efecto *efectos;
	uint32_t n_efectos;
	ee_objeto_fx *objetos;      /* por ID de objeto */
	uint32_t n_objetos;
} ee_animaciones;

/* Lee las tres tablas. 0 si al menos estan las animaciones; -1 si no. */
int ee_animaciones_carga(ee_ssa *archivo, ee_animaciones *out);
void ee_animaciones_libera(ee_animaciones *a);

/* La fila de un grafico, o NULL si no la trae. */
const ee_anim *ee_anim_fila(const ee_animaciones *a, uint32_t grafico, int fila);
const ee_efecto *ee_efecto_de(const ee_animaciones *a, int id);

/* Fotograma del .cem que toca `t` segundos despues de empezar. Con `bucle`, cada vez va
 * seguida de su pausa, en la que se queda en el primero; sin el, acaba en el ultimo. */
int ee_anim_fotograma(const ee_anim *f, float t, int bucle);

/* Lo que avanza el modelo en un ciclo de la fila, en sus unidades: lo que retroceden los
 * pies que estan en el suelo. 0 si no se puede medir (ruedas, orugas, remos). */
float ee_anim_avance(const ee_cem *nodo, const ee_anim *f);

/* Punto de anclaje `nombre` del nodo `nodo`, que se cargo de `datos`, en un fotograma y en
 * el espacio del modelo. 0 si lo hay. */
int ee_anim_ancla(const void *datos, size_t n, const ee_cem *nodo, const char *nombre,
		int fotograma, float punto[3]);

#ifdef __cplusplus
}
#endif

#endif /* EE_ANIMACIONES_H */
