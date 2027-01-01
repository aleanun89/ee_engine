/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: las calamidades que invocan los profetas y las habilidades de
 * los robots, que son filas de la misma tabla.
 *
 * No conoce la partida: recibe quien hay y donde, y avisa de cada golpe. El coste, la
 * duracion, a quien alcanza y como se apunta salen de los datos; el resto esta en una tabla,
 * `ee_calamidades_normal`, que dice de donde sale cada numero (docs/RELIGION.md).
 *
 * - Danan a TODOS, tambien al que las lanza y a sus aliados (lo dice el manual).
 * - No se pueden lanzar sobre un sitio protegido por un templo y las que vienen de fuera no
 *   tocan a quien esta dentro (ee/zonas.h). El enfermo que entra en la zona no sufre ni
 *   contagia, pero no se cura: su tiempo sigue corriendo.
 * - A los robots los templos no les afectan: ni a lo que lanzan ni a lo que reciben. La
 *   tormenta es como el huracan y el virus, como la peste; las otras, `instante`, solo se
 *   comprueban y se anotan aqui, y las aplica la partida (src/skirmish-robots.c).
 * - Avanzan a pasos de 0,1 s, con su propio azar: la misma semilla y las mismas ordenes dan
 *   lo mismo en 32 y en 64 bits y con cualquier reparto del tiempo.
 */
#ifndef EE_CALAMIDADES_H
#define EE_CALAMIDADES_H

#include <stddef.h>
#include <stdint.h>

#include "ee/religion.h"
#include "ee/zonas.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EE_CALAMIDADES_ACTIVAS 64  /* terremotos, huracanes y volcanes a la vez */
#define EE_CALAMIDADES_SUCESOS 64
#define EE_CALAMIDADES_MALES 4     /* peste, malaria, fuego y virus: van con su victima */

/* Suelo (los numeros son los de EE_SK_SUELO_*). */
enum { EE_CAL_TIERRA = 1, EE_CAL_AGUA = 2 };

typedef struct {
	int suelo;             /* EE_CAL_TIERRA, EE_CAL_AGUA o los dos, si se apunta a un sitio */
	float radio_min, radio; /* celdas del marco del juego */
	int duracion_ms;       /* 0: la de los datos */
	int coste;             /* 0: el de los datos */
	int periodo_ms;        /* entre golpes */
	int dano_min, dano_max;
	int porcentaje;        /* 1: el dano es un tanto por ciento de la vida entera */
	int vida_minima;       /* tanto por ciento de vida del que no baja */
	int acierto;           /* de cada 1000, cuantos golpes dan a cada uno */
	float borde;           /* parte del dano que llega al borde del area */
	float contagio;        /* celdas a las que se propaga; 0 si no se propaga */
	int contagia;          /* de cada 1000, en cada golpe */
	int de_uno_en_uno;     /* 1: como mucho a un vecino en cada golpe */
	float velocidad;       /* celdas por segundo, si se puede mover */
	int instante;          /* 1: no dura aqui; la aplica la partida */
} ee_calamidad_regla;

extern const ee_calamidad_regla ee_calamidades_normal[EE_CAL_TIPOS];

/* Alguien a quien le puede pasar algo. */
typedef struct {
	float x, y;
	float vida, vida_max;
	unsigned afecta;   /* ee_religion_objeto.afecta */
	unsigned bandos;   /* un bit por jugador que lo ampara: su dueno y los aliados de este */
	int presente;      /* 0: muerto, o dentro de un transporte: no le pasa nada */
} ee_cal_blanco;

typedef struct {
	int tipo, equipo;
	float x, y, meta_x, meta_y;
	int32_t edad_ms, dura_ms;
	uint32_t numero;   /* no se repite: para seleccionarla y moverla */
} ee_calamidad;

typedef struct {
	int32_t resto_ms, golpe_ms; /* lo que le queda, 0 si esta sano, y lo que falta para el golpe */
	int equipo;                 /* quien la lanzo */
} ee_cal_mal;

/* Para dibujar y para los sonidos. */
enum {
	EE_SUCESO_EMPIEZA = 0,
	EE_SUCESO_SACUDIDA,  /* terremoto */
	EE_SUCESO_RAYO,      /* huracan, sobre un barco */
	EE_SUCESO_BOLA       /* volcan: cae una bola de fuego en (x, y) desde (de_x, de_y) */
};
typedef struct {
	int que, tipo;
	float x, y, de_x, de_y;
} ee_cal_suceso;

typedef struct {
	const ee_religion_db *db;
	const ee_calamidad_regla *reglas; /* EE_CAL_TIPOS */
	float celda;       /* lo que mide una celda de los datos en las distancias de aqui */
	uint32_t azar;
	uint32_t numero;
	int32_t resto_us;  /* tiempo que aun no llega a un paso */
	ee_calamidad activa[EE_CALAMIDADES_ACTIVAS];
	int n_activas;
	ee_cal_mal *males; /* EE_CALAMIDADES_MALES por blanco */
	size_t n_males, enfermos;
	/* los ultimos sucesos; el numero k esta en k % EE_CALAMIDADES_SUCESOS */
	ee_cal_suceso sucesos[EE_CALAMIDADES_SUCESOS];
	unsigned n_sucesos;
	/* indice de quien hay cerca */
	int *cabeza, *siguiente;
	size_t caben_cabeza, caben_siguiente;
	int ancho, alto;
	float ancho_mapa, alto_mapa;
} ee_calamidades;

/* Avisa de un golpe: la vida del blanco ya esta restada. */
typedef void (*ee_cal_golpe)(void *datos, int blanco, float dano, int equipo, int tipo);
/* EE_CAL_TIERRA o EE_CAL_AGUA (o 0, el espacio) en un punto. */
typedef int (*ee_cal_suelo)(const void *datos, float x, float y);

/* `reglas` NULL son las normales. */
void ee_calamidades_init(ee_calamidades *c, const ee_religion_db *db,
		const ee_calamidad_regla *reglas, float celda, float ancho, float alto, uint32_t semilla);
void ee_calamidades_free(ee_calamidades *c);

enum {
	EE_LANZA_OK = 0,
	EE_LANZA_NO_EXISTE,
	EE_LANZA_SIN_PODER,
	EE_LANZA_BLANCO,     /* a eso no le hace nada, o no se ha elegido a nadie */
	EE_LANZA_SUELO,      /* un huracan en tierra, un terremoto en el agua */
	EE_LANZA_PROTEGIDO,  /* por un templo */
	EE_LANZA_LEJOS,      /* el profeta tiene que acercarse */
	EE_LANZA_DEMASIADAS
};

typedef struct {
	int tipo, equipo;
	float x, y;          /* el sitio; si se apunta a alguien, no hace falta */
	int blanco;          /* a quien, o -1 */
	float poder;
	float de_x, de_y, alcance; /* el profeta */
	int suelo;           /* el del sitio: EE_CAL_TIERRA, EE_CAL_AGUA o 0 */
} ee_cal_orden;

/* EE_LANZA_*. */
int ee_calamidades_puede(const ee_calamidades *c, const ee_cal_orden *o,
		const ee_cal_blanco *b, size_t n, const ee_zonas *z);
/* La lanza si se puede. Quien llama le quita al profeta ee_calamidades_coste. */
int ee_calamidades_lanza(ee_calamidades *c, const ee_cal_orden *o, const ee_cal_blanco *b,
		size_t n, const ee_zonas *z);
float ee_calamidades_coste(const ee_calamidades *c, int tipo);
float ee_calamidades_dura(const ee_calamidades *c, int tipo); /* en segundos */
/* Lo que ocupa al apuntar, en la medida de quien llama. */
float ee_calamidades_radio(const ee_calamidades *c, int tipo);

/* Pasa el tiempo. `golpea` puede ser NULL, y `suelo` tambien: entonces el huracan se mueve
 * por cualquier sitio. */
void ee_calamidades_paso(ee_calamidades *c, ee_cal_blanco *b, size_t n, const ee_zonas *z,
		float dt, ee_cal_golpe golpea, void *datos, ee_cal_suelo suelo, const void *mapa);

/* Lleva a otro sitio el huracan con ese numero. 0 si es de ese equipo y se puede. */
int ee_calamidades_mueve(ee_calamidades *c, uint32_t numero, int equipo, float x, float y);
/* Un bit por EE_CAL_* que lleva encima: los apestados no suben a los transportes. */
unsigned ee_calamidades_males(const ee_calamidades *c, int blanco);
/* Hay que llamarla cuando un indice pasa a ser de otra entidad. */
void ee_calamidades_olvida(ee_calamidades *c, int blanco);
/* Al cargar una partida: el mal `k`, de 0 a EE_CALAMIDADES_MALES - 1, de uno de `n` blancos. */
void ee_calamidades_repone(ee_calamidades *c, size_t n, int blanco, int k, const ee_cal_mal *mal);

/* ---- el profeta ---- */

/* Segundos que se concentra, quieto, antes de que ocurra. Valor propio. */
#define EE_PROFETA_CONCENTRA 3.0f

enum { EE_PROFETA_ACERCATE = 0, EE_PROFETA_ESPERA, EE_PROFETA_LANZA, EE_PROFETA_DEJALO };

/* Que hace con su orden, segun lo que diga ee_calamidades_puede. `espera` empieza a 0 y la
 * lleva este paso; `tarda`, lo que se concentra (los robots, nada). */
int ee_profeta_paso(float *espera, int puede, float tarda, float dt);

#ifdef __cplusplus
}
#endif

#endif /* EE_CALAMIDADES_H */
