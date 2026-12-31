/* SPDX-License-Identifier: GPL-3.0-only */
/* Civilizaciones: db/dbcivilization.dat, db/dbpremadecivs.dat, db/dbcivpowers.dat
 * y los ficheros civilizations/NOMBRE.civ.
 *
 * Medido con bytes reales (juego base y The Art of Conquest):
 *
 *   NOMBRE.civ      u32 longitud del nombre, nombre, u32 cuantas bonificaciones y
 *                   un u32 por cada una: fila * 64 + columna.
 *   dbcivilization  u32 filas; 416 bytes por fila en la base y 600 en AoC. +0 y +4
 *                   son numeros de fila (+4 vale 0 en las filas vacias), +8 nombre
 *                   (100), +108 texto de Language.dll, +112 u32 puntos que se
 *                   encarecen las demas de la fila por cada una que ya se tiene, +116
 *                   conjunto de dbunitset.dat y, desde +120, una pareja por columna:
 *                   f32 parte que se anade (0,2 = 20 %) y f32 lo que cuesta (en
 *                   tanto por uno del presupuesto). La fila de un .civ cuenta solo
 *                   las filas no vacias. La columna empieza en 1.
 *   El nombre de cada columna es el texto 29716 + columna de Language.dll.
 *   La fila que sigue a la ultima (solo AoC) es un poder de civilizacion y la
 *   columna es el +104 de su fila de dbcivpowers.dat (152 bytes: +0 nombre, +104
 *   numero, +108 f32 coste).
 *                   El texto que lo explica es el 32912 + numero.
 *   dbpremadecivs   u32 filas de 120: +4 indice, +8 nombre (100), +112 texto del
 *                   nombre, +116 texto de la franja de epocas.
 *
 * Presupuesto: la guia oficial de The Art of Conquest (pagina 164) da 100 puntos y un solo
 * poder. Aqui son 135 y dos: es una regla propia, y no se ha comprobado que el juego original
 * admita un .civ asi. Una civilizacion cuesta la suma de sus bonificaciones mas el encarecimiento de cada
 * categoria: la segunda vale +112 mas, la tercera el doble... No depende del orden. Las
 * del juego no se cinen a el: van de 92 a 132 sin contar el poder.
 *
 *   En dbcivpowers, ademas: +112 u32 conjunto de unidades al que afecta (0 si ninguno), +116
 *   u32 fila de dbtechtree.dat que lo pone en marcha (0xffffffff si no hay), +120 u32, 7 en
 *   Advanced Mining, y +132 f32 cuanto: 0,1 en Insurance y 50 en Exploration.
 *
 * No depende de la escaramuza: lo que se aplica en una partida esta en src/skirmish-civ.c. */
#ifndef EE_CIV_H
#define EE_CIV_H

#include <stddef.h>
#include <stdint.h>

#include "ee/economy.h"
#include "ee/ssa.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EE_CIV_NOMBRE_MAX 100
#define EE_CIV_BONOS_MAX 64
#define EE_CIV_CATEGORIAS_MAX 32
#define EE_CIV_PRESUPUESTO 135
#define EE_CIV_PODERES_MAX 2
#define EE_CIV_CUANTOS_MAX 8 /* lo mas que se admite en +120 de un poder */
/* Lo mas que ocupa un .civ que escribe ee_civ_escribir. */
#define EE_CIV_FICHERO_MAX (8 + EE_CIV_NOMBRE_MAX + 4 * (EE_CIV_BONOS_MAX + EE_CIV_PODERES_MAX))

/* Columna de dbcivilization.dat. Las que ninguna fila usa (18, 19, 22 y 24) tienen
 * nombre en Language.dll pero no se dan por entendidas. */
enum {
	EE_CIV_ATAQUE = 1,
	EE_CIV_VIDA = 2,
	EE_CIV_CADENCIA = 3,     /* golpes por segundo */
	EE_CIV_ARMADURA = 4,
	EE_CIV_ALCANCE = 5,
	EE_CIV_VELOCIDAD = 6,
	EE_CIV_TIEMPO_VUELO = 7,
	EE_CIV_DANO_AREA = 8,
	EE_CIV_CAZA_FORRAJE = 9,
	EE_CIV_MADERA = 10,
	EE_CIV_ORO = 11,
	EE_CIV_GRANJA = 12,
	EE_CIV_PIEDRA = 13,
	EE_CIV_HIERRO = 14,
	EE_CIV_MENOS_TIEMPO = 15, /* parte que se quita del tiempo de obra o entrenamiento */
	EE_CIV_RESISTE_CONVERSION = 16,
	EE_CIV_PESCA = 17,
	EE_CIV_COMBATE_MONTANA = 20,
	EE_CIV_POBLACION = 21,    /* tope de poblacion */
	EE_CIV_MENOS_COSTE = 23,  /* parte que se quita del coste */
	EE_CIV_ATRIBUTOS = 24
};

/* Categoria: una fila no vacia de dbcivilization.dat. */
typedef struct {
	char nombre[EE_CIV_NOMBRE_MAX + 1];
	uint32_t conjunto;                  /* fila de dbunitset.dat */
	uint32_t texto;                     /* +108 */
	float parte[EE_CIV_ATRIBUTOS];
	float coste[EE_CIV_ATRIBUTOS];
	int encarece; /* +112: puntos que suben las demas por cada una que se tiene */
	int general; /* 1 la de "Civ - General": es del jugador, no de un objeto */
} ee_civ_categoria;

typedef struct {
	uint32_t numero; /* +104 */
	char nombre[EE_CIV_NOMBRE_MAX + 1];
	float coste;
	uint32_t conjunto, tecnologia; /* 0 si no tiene */
	float valor;
	uint32_t cuantos; /* +120: ciudadanos por fuente; 0 en los que no lo usan */
} ee_civ_poder;

/* Los poderes que se aplican en la partida (docs/CIVILIZACIONES.md). */
enum {
	EE_CIV_PODER_ESCLAVITUD = 39,
	EE_CIV_PODER_TORRE = 40,
	EE_CIV_PODER_CRUZADOS = 41,
	EE_CIV_PODER_EMISARIOS = 43,
	EE_CIV_PODER_EXPLORACION = 44,
	EE_CIV_PODER_SEGURO = 45,
	EE_CIV_PODER_METALURGIA = 46,
	EE_CIV_PODER_MINERIA = 47,
	EE_CIV_PODER_CAMUFLAJE = 49,
	EE_CIV_PODER_BUNDESWEHR = 50,
	EE_CIV_PODER_FANATISMO = 42,
	EE_CIV_PODER_FLECHAS = 38, /* el primero */
	EE_CIV_PODER_SAS = 51,
	EE_CIV_PODER_PARACAIDISTAS = 52,
	EE_CIV_PODER_MERCADO = 53,
	EE_CIV_PODER_NINJA = 54,
	EE_CIV_PODER_MISILES = 55,
	EE_CIV_PODER_OCULTACION = 56,
	EE_CIV_PODER_ADAPTACION = 57,
	EE_CIV_PODER_EXPANSION = 58,
	EE_CIV_PODER_CONQUISTADORES = 59,
	EE_CIV_PODER_INMEDIATA = 60
};
int ee_civ_poder_se_aplica(uint32_t numero);

typedef struct {
	unsigned char categoria; /* indice en db->categorias */
	unsigned char atributo;  /* EE_CIV_* */
	float parte;
	float coste;
} ee_civ_bono;

typedef struct {
	char nombre[EE_CIV_NOMBRE_MAX + 1];
	ee_civ_bono bonos[EE_CIV_BONOS_MAX];
	unsigned n_bonos;
	unsigned n_desconocidos;       /* codigos que no se entienden o repetidos: no se aplican */
	const ee_civ_poder *poder[EE_CIV_PODERES_MAX]; /* sin huecos: los que sobran, NULL */
	unsigned pos_poder[EE_CIV_PODERES_MAX]; /* cuantos bonos van delante en el fichero */
	unsigned n_poderes;
	float coste;                   /* suma del de los bonos, sin encarecer ni el poder */
	uint32_t texto_nombre;         /* de dbpremadecivs; 0 si no esta alli */
	uint32_t texto_epocas;
} ee_civ;

typedef struct {
	ee_civ_categoria categorias[EE_CIV_CATEGORIAS_MAX];
	unsigned n_categorias;
	ee_civ_poder *poderes;
	size_t n_poderes;
	ee_civ *civs; /* primero las de dbpremadecivs, en su orden */
	size_t n_civs;
} ee_civ_db;

/* Suma de las bonificaciones que tocan algo. parte[a] es 0 si no hay ninguna. */
typedef struct {
	float parte[EE_CIV_ATRIBUTOS];
} ee_civ_suma;

/* 0 si va bien; -1 si faltan los archivos o no tienen la disposicion medida. */
int ee_civ_load(ee_ssa *archivo, ee_civ_db *db);
void ee_civ_free(ee_civ_db *db);

/* Interpreta el contenido de un .civ (tambien uno suelto, hecho por el jugador). */
int ee_civ_leer(const ee_civ_db *db, const void *datos, size_t n, ee_civ *out);

/* Lo contrario: los bytes de su .civ, con los bonos y los poderes en su orden. Devuelve
 * cuantos son, o 0 si no caben en `n`. Los codigos desconocidos no se guardan. */
size_t ee_civ_escribir(const ee_civ_db *db, const ee_civ *civ, void *datos, size_t n);

/* ---- Constructor: puntos enteros de un presupuesto de EE_CIV_PRESUPUESTO ---- */

/* Codigos de ee_civ_pon y ee_civ_pon_poder. */
enum { EE_CIV_BIEN = 0, EE_CIV_NO_HAY = -1, EE_CIV_SIN_PUNTOS = -2, EE_CIV_SIN_HUECO = -3 };

int ee_civ_puntos(float coste);
/* Puntos gastados en total, y los de una categoria (con lo que se encarece). */
int ee_civ_gastado(const ee_civ_db *db, const ee_civ *civ);
int ee_civ_gastado_en(const ee_civ_db *db, const ee_civ *civ, unsigned categoria);
/* Lo que cuesta el bono i de los que tiene, comprados en su orden. */
int ee_civ_coste_bono(const ee_civ_db *db, const ee_civ *civ, unsigned i);
/* Lo que costaria anadir uno, o -1 si la categoria no lo ofrece. */
int ee_civ_precio(const ee_civ_db *db, const ee_civ *civ, unsigned categoria, unsigned atributo);
/* Lugar que ocupa entre los que tiene, o -1. */
int ee_civ_tiene(const ee_civ *civ, unsigned categoria, unsigned atributo);
/* Lo anade si hay puntos. Devuelve EE_CIV_NO_HAY si no se ofrece o ya se tiene. */
int ee_civ_pon(const ee_civ_db *db, ee_civ *civ, unsigned categoria, unsigned atributo);
void ee_civ_quita(ee_civ *civ, unsigned categoria, unsigned atributo);
/* Anade db->poderes[i]. EE_CIV_SIN_HUECO si ya tiene EE_CIV_PODERES_MAX. */
int ee_civ_pon_poder(const ee_civ_db *db, ee_civ *civ, size_t i);
void ee_civ_quita_poder(ee_civ *civ, uint32_t numero);
/* El poder de ese numero, si lo tiene, o NULL. */
const ee_civ_poder *ee_civ_su_poder(const ee_civ *civ, uint32_t numero);

/* Civilizacion por nombre, sin distinguir mayusculas, o NULL. */
const ee_civ *ee_civ_buscar(const ee_civ_db *db, const char *nombre);

/* Nombre de la columna, o NULL si no se da por entendida. */
const char *ee_civ_atributo_nombre(unsigned atributo);

/* Bonificaciones que tocan al objeto (sin las de "Civ - General"). */
void ee_civ_suma_objeto(const ee_civ_db *db, const ee_civ *civ,
		const ee_economy_db *economia, uint32_t objeto, ee_civ_suma *out);
/* Las del jugador entero: conversion, montana y poblacion. */
void ee_civ_suma_jugador(const ee_civ_db *db, const ee_civ *civ, ee_civ_suma *out);

#ifdef __cplusplus
}
#endif

#endif /* EE_CIV_H */
