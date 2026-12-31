/* SPDX-License-Identifier: GPL-3.0-only */
/* Partidas por internet a traves del relay de relay/: solo cambia por donde van los bytes. Lo que se
 * dice por el, en docs/RELAY.md. */
#ifndef EE_RED_RELAY_H
#define EE_RED_RELAY_H

#include "red-interno.h"

/* ---- red-relay-flujo.c: una conexion de bytes ---- */

typedef struct red_flujo red_flujo;
/* Con `seguro`, la cifrada de cada sistema: red-cifrado.h. Sin el, tal cual. NULL si no se puede; `motivo`, EE_RED_RELAY_*. */
red_flujo *red_flujo_abre(const char *host, int puerto, int seguro, int *motivo);
/* Bytes que ha cogido o dado; 0 si ahora no se puede; -1 si ya no hay conexion. */
int red_flujo_manda(red_flujo *f, const void *d, size_t n);
int red_flujo_recibe(red_flujo *f, void *d, size_t n);
int red_flujo_motivo(red_flujo *f); /* tras un -1: EE_RED_RELAY_NO o _TLS */
int red_flujo_por_salir(const red_flujo *f); /* 1 si tiene algo que aun no ha podido mandar */
red_zocalo red_flujo_zocalo(const red_flujo *f);
/* Lo que ya ha cogido sale. Admite NULL. */
void red_flujo_cierra(red_flujo *f);

/* ---- red-relay-ws.c: lo justo de HTTP/1.1 y WebSocket (RFC 6455) ---- */

int red_azar(void *d, size_t n); /* del sistema; 0 si va bien */
/* La clave de un saludo y lo que tiene que contestar el otro. */
void red_ws_clave(const unsigned char azar[16], char clave[25]);
void red_ws_acepta(const char *clave, char acepta[29]);
enum { RED_WS_SIGUE = 0, RED_WS_TEXTO = 1, RED_WS_BINARIO = 2, RED_WS_CIERRE = 8, RED_WS_PING = 9, RED_WS_PONG = 10 };
/* Anade un mensaje entero, enmascarado. -1 si no hay azar. */
int red_ws_pon(red_bytes *b, int op, const void *d, size_t n);
/* La trama que haya en `d`: lo que ocupa entera, 0 si no ha llegado, -1 si no vale. */
long red_ws_trama(const unsigned char *d, size_t hay, int *op, int *fin, const unsigned char **cuerpo, size_t *n);
/* La respuesta que haya en `d`, con la conexion ya `cerrada` o no. Devuelve su estado, 0 si falta, -1 si no
 * vale. `cuerpo` queda con cero detras; en un 101, `cabecera` es lo que ocupa hasta los datos. */
int red_http_respuesta(const unsigned char *d, size_t hay, int cerrada, char *cuerpo, size_t caben, size_t *cabecera);
/* El valor de una cabecera. -1 si no esta. */
int red_http_cabecera(const unsigned char *d, size_t hay, const char *nombre, char *valor, size_t n);

/* ---- red-relay.c ---- */

/* La direccion partida. 0 si vale; si no, `error` dice por que, en latin-1. */
typedef struct {
	char host[128], ruta[128];
	int puerto, seguro;
} red_relay_url;
int red_relay_lee_url(const char *texto, red_relay_url *u, char *error, size_t n);

/* `codigo` es NULL en el anfitrion: se pide uno. NULL si algo no vale. */
red_relay *red_relay_abre(const char *url, const char *codigo, char *error, size_t n);
void red_relay_mueve(red_relay *r, int64_t ahora);
int red_relay_dentro(const red_relay *r);
int red_relay_motivo(const red_relay *r); /* EE_RED_BIEN, o por que se ha acabado */
const char *red_relay_codigo(const red_relay *r, int64_t ahora, int *segundos);
void red_relay_renueva(red_relay *r); /* pide otro codigo */
void red_relay_puerta(red_relay *r);  /* que no entre nadie mas */
/* Se queda con uno que ha llegado: 0 si no hay ninguno. */
int red_relay_acepta(red_relay *r, red_enlace *e);
/* Lo que hace red-enlace.c cuando el enlace va por aqui. */
void red_relay_enlaza(red_relay *r, red_enlace *e); /* el del invitado con el anfitrion */
void red_relay_mueve_enlace(red_enlace *e);
void red_relay_no_mas(red_enlace *e);
void red_relay_suelta(red_enlace *e);
/* Donde esperar; `escribe`, si ademas hay que esperar a poder mandar. */
red_zocalo red_relay_zocalo(const red_relay *r, int *escribe);
void red_relay_cierra(red_relay *r); /* con lo que quede por salir. Admite NULL */

#endif /* EE_RED_RELAY_H */
