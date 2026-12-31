/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: decodificador de MP3 (MPEG-1 y MPEG-2, capa III).
 *
 * Escrito a partir de las normas ISO/IEC 11172-3 y 13818-3. Lee el fichero a trozos y
 * entrega el sonido trama a trama, sin guardar nunca el tema entero. El contenido no es de
 * fiar: una trama danada sale en silencio o se salta, y siempre se acaba. No admite caudal
 * libre ni MPEG-2.5 (8 a 12 kHz). */
#ifndef EE_MP3_H
#define EE_MP3_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EE_MP3_CUADROS 1152 /* los que da una trama, como mucho */

typedef struct ee_mp3 ee_mp3;

/* Deja en `destino` hasta `n` bytes del fichero y devuelve cuantos; 0 al acabar. */
typedef size_t (*ee_mp3_fuente)(void *datos, void *destino, size_t n);

ee_mp3 *ee_mp3_abre(ee_mp3_fuente fuente, void *datos);
void ee_mp3_cierra(ee_mp3 *d);

/* Siguiente trama, en `salida`: pares izquierda y derecha, tambien si es mono. Devuelve
 * cuantos cuadros hay (sitio para EE_MP3_CUADROS) o 0 al acabar. `frecuencia` puede ser
 * NULL. Lo que el codificador anade al principio y al final se quita si el fichero lo dice. */
int ee_mp3_lee(ee_mp3 *d, int16_t *salida, uint32_t *frecuencia);

/* Tramas que se han leido y las que no se pudieron decodificar. */
void ee_mp3_cuenta(const ee_mp3 *d, unsigned long *tramas, unsigned long *malas);

#ifdef __cplusplus
}
#endif

#endif /* EE_MP3_H */
