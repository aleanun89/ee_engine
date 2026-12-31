/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: donde empieza cada jugador.
 *
 * Reparte de 2 a 16 salidas por un rectangulo centrado en el mapa, con los del mismo bando
 * seguidos y mas hueco entre bandos. No mira el terreno: quien llama busca el sitio libre
 * mas cercano, como ya se hace con dos.
 *
 * Con dos jugadores da los puntos de siempre: el 25 % y el 75 % del ancho, a media altura. */
#ifndef EE_SALIDAS_H
#define EE_SALIDAS_H

#ifdef __cplusplus
extern "C" {
#endif

#define EE_SALIDAS_MAX 16
/* Celdas que deberia haber entre dos capitales vecinas. Es una eleccion propia: lo justo
 * para que cada una tenga sus primeros recursos. */
#define EE_SALIDAS_SEPARACION 24.0f

/* `bando[j]` > 0 junta a los que lo tengan igual; 0, o `bando` NULL, es ir por libre. Con mas
 * de dos, `giro` mueve a todos por el rectangulo: la misma semilla, el mismo sitio. Escribe
 * (x, y) en celdas. 0 si va bien, -1 si `n` no esta entre 2 y 16 o el mapa no tiene tamano. */
int ee_salidas(float ancho, float alto, const int *bando, int n, unsigned giro,
		float salida[][2]);

/* Los que caben con esa separacion, de 2 a 16, yendo cada uno por libre. */
int ee_salidas_caben(float ancho, float alto);

#ifdef __cplusplus
}
#endif

#endif /* EE_SALIDAS_H */
