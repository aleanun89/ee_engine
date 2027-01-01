/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: mezclador de efectos de sonido.
 *
 * Mezcla voces PCM de 16 bits en una salida estereo de 16 bits. No abre ningun
 * dispositivo ni depende de SDL: quien lo usa le pide muestras. No reserva memoria y las
 * muestras de cada voz son del que la lanza: tienen que seguir ahi mientras suene.
 *
 * La salida nunca recorta: un limitador que mira un bloque por delante baja el conjunto
 * antes de que se pase. Las voces entran y salen con una rampa corta, sin chasquidos. */
#ifndef EE_MEZCLADOR_H
#define EE_MEZCLADOR_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EE_MEZCLA_VOCES 32  /* las que suenan a la vez */
#define EE_MEZCLA_HUECOS 48 /* con las que se estan apagando */
#define EE_MEZCLA_BLOQUE 64 /* cuadros; tambien es el retraso de la salida */
#define EE_MEZCLA_TECHO 31000.0f

/* Cada grupo tiene su volumen. */
enum {
	EE_MEZCLA_INTERFAZ = 0, /* voces de las unidades, avisos y botones */
	EE_MEZCLA_MUNDO,        /* lo que pasa en el mapa */
	EE_MEZCLA_MUSICA,       /* lo que da `musica`; no lleva voces */
	EE_MEZCLA_GRUPOS
};

/* Lo que se pide al lanzar una voz. */
typedef struct {
	const int16_t *muestras; /* canales intercalados */
	uint32_t cuadros, frecuencia;
	int canales;        /* 1 o 2 */
	int clave;          /* que sonido es: cuenta para `copias` */
	int copias;         /* cuantas del mismo caben a la vez; 0, sin tope */
	int prioridad;      /* al llenarse se quita la menor y, de ellas, la mas floja */
	int canal;          /* si no es 0, corta lo que suene en ese canal */
	int grupo;
	float volumen;      /* de 0 a 1 */
	float lado;         /* -1 izquierda, 0 centro, 1 derecha */
} ee_mezcla_pedido;

typedef struct {
	ee_mezcla_pedido p;
	uint64_t pos, paso; /* en la fuente, con 32 bits de fraccion */
	float izq, der;
	float rampa, rampa_paso; /* de 0 a 1; al apagarse, el paso es negativo */
	uint32_t edad;      /* cuadros de salida desde que empezo */
	int viva;           /* 0 libre, 1 suena, 2 se apaga */
} ee_mezcla_voz;

/* Suma al bloque `cuadros` pares de muestras, izquierda y derecha, en la escala de 16 bits. */
typedef void (*ee_mezcla_musica)(void *datos, float *bloque, int cuadros);

typedef struct {
	uint32_t frecuencia;
	ee_mezcla_musica musica; /* NULL: no hay. Se pone con la salida parada */
	void *musica_datos;
	ee_mezcla_voz voz[EE_MEZCLA_HUECOS];
	float volumen[EE_MEZCLA_GRUPOS];       /* el que se quiere */
	float volumen_ahora[EE_MEZCLA_GRUPOS]; /* se acerca poco a poco */
	/* limitador: el bloque que espera, lo que pide y la ganancia con la que empieza */
	float espera[2 * EE_MEZCLA_BLOQUE], pide, ganancia;
	int16_t salida[2 * EE_MEZCLA_BLOQUE];
	int leidos;         /* cuadros de `salida` ya entregados */
	/* para las pruebas */
	unsigned long lanzadas, rechazadas, cortadas;
	int voces_max;
	float pico;         /* el mayor de la suma, antes de limitar */
} ee_mezclador;

void ee_mezclador_inicia(ee_mezclador *m, uint32_t frecuencia);
/* 1 si la voz va a sonar; 0 si no cabe, acaba de empezar otra igual o no se oiria. */
int ee_mezclador_suena(ee_mezclador *m, const ee_mezcla_pedido *p);
/* Apaga lo que suene en ese canal; durante unas milesimas sigue usando sus muestras. */
void ee_mezclador_corta(ee_mezclador *m, int canal);
/* Deja de usar ya todas las muestras. Es un corte seco: antes hay que parar la salida. */
void ee_mezclador_calla(ee_mezclador *m);
/* Volumen de un grupo, de 0 a 1. Cambia en unas centesimas de segundo. */
void ee_mezclador_volumen(ee_mezclador *m, int grupo, float volumen);
/* Escribe `cuadros` pares de muestras, izquierda y derecha. */
void ee_mezclador_mezcla(ee_mezclador *m, int16_t *salida, int cuadros);
/* Voces que suenan ahora, sin las que se estan apagando. */
int ee_mezclador_voces(const ee_mezclador *m);

#ifdef __cplusplus
}
#endif

#endif /* EE_MEZCLADOR_H */
