/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: comercio entre puertos.
 *
 * Es una regla propia: en los datos del juego no hay ni mercantes ni rutas. Un mercante va
 * al puerto lejano, carga alli el recurso que se le pide y lo entrega en el suyo. Aqui solo
 * estan las cuentas; la partida lleva los barcos (src/skirmish-mar.c). */
#ifndef EE_COMERCIO_H
#define EE_COMERCIO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Celdas de agua que tiene que haber por lo menos entre los dos puertos, y a partir de
 * cuantas ya no se gana mas. */
#define EE_COMERCIO_MINIMO 20.0f
#define EE_COMERCIO_MAXIMO 200.0f
/* Segundos que pasa el barco en cada puerto. */
#define EE_COMERCIO_PARADA 4.0f
/* Barcos que mantiene llenos una ruta: con mas, se reparten la misma mercancia. */
#define EE_COMERCIO_BARCOS 3

/* Lo que trae un viaje completo de `celdas` por agua, en unidades de ese recurso, con
 * `barcos` en la ruta. 0 si la ruta es demasiado corta o el recurso no se comercia. */
float ee_comercio_viaje(float celdas, uint32_t recurso, int barcos);

/* Lo que tarda ese viaje, ida y vuelta con las dos paradas, a `velocidad` celdas por
 * segundo. */
float ee_comercio_tiempo(float celdas, float velocidad);

/* Unidades por minuto de cada barco. */
float ee_comercio_por_minuto(float celdas, uint32_t recurso, int barcos, float velocidad);

/* Unidades del recurso que valen lo que una de oro; 0 si no se comercia. */
float ee_comercio_por_oro(uint32_t recurso);

#ifdef __cplusplus
}
#endif

#endif /* EE_COMERCIO_H */
