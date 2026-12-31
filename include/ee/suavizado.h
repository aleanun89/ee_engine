/* SPDX-License-Identifier: GPL-3.0-only */
/* Bordes suaves de los modelos: supermuestreo de 2x2 solo donde hace falta.
 *
 * El suelo llena la pantalla, es lo mas caro y no lo necesita (sus texturas ya
 * van filtradas), asi que se dibuja al tamano final. Los modelos se dibujan en
 * una capa del doble de ancho y de alto, dividida en baldosas: antes de dibujar
 * uno se abren las que puede tocar, copiando ahi el fondo, y al final solo esas
 * se reducen al tamano final. */
#ifndef EE_SUAVIZADO_H
#define EE_SUAVIZADO_H

#include "ee/render.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
	ee_framebuffer capa;    /* el doble que `destino`; aqui se dibuja */
	ee_framebuffer *destino;
	unsigned char *abierta; /* por baldosa */
	int baldosas_x, baldosas_y;
	ee_cola *cola;          /* lo dibujado en `capa`, hasta el final */
} ee_suavizado;

/* Lo que se dibuja en `capa` queda en una cola: no hay nada en ella hasta
 * ee_suavizado_termina, que lo reparte entre los hilos.
 *
 * Empieza un fotograma sobre `destino`, que ya tiene el fondo con su
 * profundidad. 0 si va bien; -1 si es demasiado grande (la capa ocupa 32 bytes
 * por pixel de `destino`) y hay que dibujar en el directamente. La estructura
 * empieza a ceros y se reutiliza de un fotograma a otro. */
int ee_suavizado_empieza(ee_suavizado *s, ee_framebuffer *destino);

/* Deja lista la zona x0, y0, x1, y1 de `destino` (ver ee_render_rect) para
 * dibujar en `capa`. */
void ee_suavizado_abre(ee_suavizado *s, const int rect[4]);

/* Dibuja y pasa lo dibujado a `destino`: el color, promediado, y la profundidad mas
 * cercana de las cuatro muestras. */
void ee_suavizado_termina(ee_suavizado *s);

void ee_suavizado_libera(ee_suavizado *s);

#ifdef __cplusplus
}
#endif

#endif /* EE_SUAVIZADO_H */
