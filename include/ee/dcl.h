/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: descompresion PKWARE DCL (implode).
 *
 * Formato de un bloque comprimido dentro de un .ssa:
 *   "PK01"            4 bytes
 *   tamano original   int32 little-endian
 *   desconocido       int32 little-endian (siempre 0 en los datos revisados)
 *   flujo implode     el resto
 *
 * El flujo empieza con dos bytes: el primero indica si los literales van
 * codificados con Huffman (0 = sin codificar, 1 = codificados) y el segundo
 * el numero de bits extra de la distancia (4, 5 o 6).
 *
 * El decodificador se ha escrito a partir de la descripcion publica del
 * formato; no procede de ninguna descompilacion del juego.
 */
#ifndef EE_DCL_H
#define EE_DCL_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Indica si el bloque empieza por "PK01" y tiene cabecera completa. */
int ee_dcl_is_block(const void *data, size_t size);

/* Tamano original declarado en la cabecera (0 si no es un bloque). */
uint32_t ee_dcl_declared_size(const void *data, size_t size);

/* Descomprime el flujo implode de un bloque PK01 completo.
 * in/in_size: bloque entero, incluida la cabecera de 12 bytes.
 * out: buffer de out_size bytes.
 * Devuelve 0 si va bien y deja en *written los bytes escritos. */
int ee_dcl_explode(const void *in, size_t in_size, void *out, size_t out_size, size_t *written);

/* Comodidad: reserva el buffer segun el tamano declarado y descomprime.
 * Devuelve 0 y deja *out (a liberar con free) y *out_size. */
int ee_dcl_unpack(const void *block, size_t size, void **out, size_t *out_size);

#ifdef __cplusplus
}
#endif

#endif /* EE_DCL_H */
