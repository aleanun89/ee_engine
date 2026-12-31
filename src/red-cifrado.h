/* SPDX-License-Identifier: GPL-3.0-only */
/* La conexion cifrada con el relay: lo unico de las partidas por internet que cambia de un sistema a otro. No sabe
 * nada de WebSocket ni del juego, solo lleva bytes. Que tiene que cumplir cada una, en docs/RELAY.md.
 *
 * Aqui no se hace TLS a mano: lo pone el sistema. Y tiene que comprobar el certificado, con los que el sistema da
 * por buenos, y que sea de `host`; si no lo es, no se manda ni un byte. */
#ifndef EE_RED_CIFRADO_H
#define EE_RED_CIFRADO_H

#include "red-interno.h"

typedef struct red_cifrado red_cifrado;

/* Empieza a conectar, sin esperar. NULL si ya se sabe que no se puede; `motivo`, EE_RED_RELAY_NO, _TLS o _SIN_TLS. */
red_cifrado *red_cifrado_abre(const char *host, int puerto, int *motivo);
/* Las dos vuelven enseguida: los bytes que cogen o dan (1 o mas), 0 si ahora no se puede (tambien mientras conecta) y
 * -1 si ya no hay conexion. Lo recibido antes de un corte se entrega antes del -1. */
int red_cifrado_manda(red_cifrado *f, const void *d, size_t n);
int red_cifrado_recibe(red_cifrado *f, void *d, size_t n);
int red_cifrado_motivo(const red_cifrado *f); /* tras un -1: EE_RED_RELAY_NO, _TLS o _SIN_TLS */
/* Para dormir hasta que haya algo (solo lo usa ee-red): RED_SIN_ZOCALO si no lo hay. */
red_zocalo red_cifrado_zocalo(const red_cifrado *f);
int red_cifrado_por_salir(const red_cifrado *f); /* 1 si ademas espera a poder mandar */
/* Lo que ya ha cogido tiene que salir, sin esperar aqui. */
void red_cifrado_cierra(red_cifrado *f);

/* Lo mismo sobre un zocalo que no espera, para quien lo necesite: red-relay-flujo.c. */
int red_zocalo_manda(red_zocalo z, const void *d, size_t n);
int red_zocalo_recibe(red_zocalo z, void *d, size_t n);

#endif /* EE_RED_CIFRADO_H */
