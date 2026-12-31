/* SPDX-License-Identifier: GPL-3.0-only */
/* Reparto de trabajo entre hilos, con pthreads o con la API de Windows.
 *
 * Los hilos se crean la primera vez que hacen falta y se quedan dormidos entre
 * repartos. Quien reparte trabaja como uno mas; con un solo procesador, o si no se
 * puede crear ninguno, lo hace todo el. Son tantos como procesadores, hasta 12; la
 * variable de entorno EE_HILOS fija otro numero. */
#ifndef EE_HILOS_H
#define EE_HILOS_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EE_HILOS_MAX 32

/* `tarea` va de 0 a n - 1 y `hilo`, de 0 a EE_HILOS_MAX - 1: dos tareas que se
 * hacen a la vez nunca llevan el mismo. */
typedef void (*ee_tarea)(void *datos, int tarea, int hilo);

/* Hilos que trabajan, contando el que reparte. */
int ee_hilos_numero(void);

/* Hace las `n` tareas, en cualquier orden, y vuelve cuando han acabado todas. Solo
 * reparte el hilo principal; dentro de una tarea no se puede volver a repartir. */
void ee_hilos_reparte(int n, ee_tarea hace, void *datos);

/* Un hilo aparte del reparto, para algo que no es del dibujo. NULL si no se puede crear.
 * Tiene que acabar por si solo cuando se le diga, y entonces se le espera. */
typedef struct ee_hilo ee_hilo;
ee_hilo *ee_hilo_crea(void (*hace)(void *datos), void *datos);
void ee_hilo_espera(ee_hilo *h);
/* Para al hilo que la llama. */
void ee_hilo_duerme(int milisegundos);

/* Memoria de un hilo para lo que produce en un reparto: se pide a trozos, que no se
 * mueven, y se vacia de golpe conservando los bloques. Empieza a ceros. */
typedef struct {
	unsigned char **bloque;
	int n_bloques, actual;
	size_t usado; /* del bloque actual */
} ee_bolsa;

void *ee_bolsa_pide(ee_bolsa *b, size_t bytes);
void ee_bolsa_vacia(ee_bolsa *b);
void ee_bolsa_libera(ee_bolsa *b);

#ifdef __cplusplus
}
#endif

#endif /* EE_HILOS_H */
