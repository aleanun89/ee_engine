/* SPDX-License-Identifier: GPL-3.0-only */
/* Lo que comparten src/red*.c: conexiones, mensajes y el estado de una partida en red. */
#ifndef EE_RED_INTERNO_H
#define EE_RED_INTERNO_H

#include "ee/red.h"

#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET red_zocalo;
#define RED_SIN_ZOCALO INVALID_SOCKET
#else
typedef int red_zocalo;
#define RED_SIN_ZOCALO (-1)
#endif

/* Lo primero de cada saludo y de cada paquete de busqueda. No cambia nunca, ni la version que
 * va detras: asi dos versiones distintas se entienden lo justo para decirlo. */
#define RED_MAGIA "EERL"

/* ---- zocalos: src/red-enlace.c ---- */

int red_arranca(void); /* 0 si hay red; se puede llamar varias veces */
/* La direccion en numero, en el orden de la red. 0 si no vale. */
int red_ip(const char *texto, uint32_t *ip);
/* Lo mismo con un nombre de equipo, que se pregunta a la red: puede tardar. 0 si lo encuentra. */
int red_busca_ip(const char *nombre, uint32_t *ip);
void red_ip_texto(uint32_t ip, char texto[EE_RED_IP]);
/* TCP a la escucha, o UDP si `udp`. RED_SIN_ZOCALO si no se puede. */
red_zocalo red_abre(uint32_t ip, int puerto, int udp, int *real);
void red_cierra_zocalo(red_zocalo z);
int red_no_espera(red_zocalo z); /* 0 si queda en modo de no esperar */
int red_seria_esperar(void);     /* el ultimo fallo es solo que ahora no hay nada */

typedef struct {
	unsigned char *d;
	size_t n, caben;
} red_bytes;

unsigned char *red_hueco(red_bytes *b, size_t n); /* anade n bytes sin escribir */
void red_pon(red_bytes *b, const void *d, size_t n);
void red_pon8(red_bytes *b, unsigned v);
void red_pon16(red_bytes *b, unsigned v);
void red_pon32(red_bytes *b, uint32_t v);
void red_pon64(red_bytes *b, uint64_t v);
void red_pon_texto(red_bytes *b, const char *s); /* hasta 255 */
void red_quita(red_bytes *b, size_t n);          /* los primeros */
void red_suelta(red_bytes *b);

/* Lector: si se pasa del final, `mal` queda a 1 y lo demas son ceros. */
typedef struct {
	const unsigned char *d;
	size_t n, i;
	int mal;
} red_lector;

unsigned red_lee8(red_lector *l);
unsigned red_lee16(red_lector *l);
uint32_t red_lee32(red_lector *l);
uint64_t red_lee64(red_lector *l);
const unsigned char *red_lee(red_lector *l, size_t n); /* NULL si no los hay */
/* latin-1 que se pueda dibujar; con `utf8`, cualquier byte que no sea de control. */
void red_lee_texto(red_lector *l, char *s, size_t n, int utf8);
int red_acabado(const red_lector *l); /* 1 si iba bien y no sobra nada */

typedef struct red_relay red_relay; /* src/red-relay.h */

typedef struct {
	red_zocalo z;
	red_relay *via;  /* por internet no hay zocalo: va por aqui (red-relay.c) */
	int canal;
	int conectando, roto;
	size_t leido; /* de `entra`, lo que ya se ha usado: se quita al recibir mas */
	red_bytes entra, sale;
} red_enlace;

#define RED_SALIDA_MAX (4u << 20) /* lo que puede quedar sin mandar antes de cortar */

/* 0 si ha empezado a conectar. */
int red_enlace_conecta(red_enlace *e, uint32_t ip, int puerto);
/* Mira si ya ha acabado de conectar: deja `conectando` a 0, o `roto` a 1. */
void red_enlace_termina(red_enlace *e);
/* Se queda con uno que ha llegado. RED_SIN_ZOCALO si no hay ninguno. */
red_zocalo red_acepta(red_zocalo escucha);
/* Manda y recibe lo que pueda. `roto` queda a 1 si ya no hay conexion. */
void red_enlace_mueve(red_enlace *e);
void red_enlace_manda(red_enlace *e, int tipo, const void *cuerpo, size_t n);
/* El siguiente mensaje entero: su tipo, o 0 si no hay, o -1 si no vale. Los bytes son de
 * e->entra: valen hasta red_enlace_mueve. */
int red_enlace_mensaje(red_enlace *e, red_lector *l);
void red_enlace_hecho(red_enlace *e, const red_lector *l);
void red_enlace_no_mas(red_enlace *e); /* no manda mas; sigue recibiendo */
void red_enlace_cierra(red_enlace *e);
void red_espera_a(const red_zocalo *z, const int *escribe, int n, int ms);

/* ---- mensajes ---- */

enum {
	/* al anfitrion */
	RED_HOLA = 1,   /* magia, version, familia, calculo, nombre */
	RED_PIDE,       /* RED_PIDE_*, lo que sea */
	RED_COMPRUEBA,  /* revision, motivo */
	RED_CARGADA,    /* si ha podido, huella inicial, huella del mapa */
	RED_ORDEN,      /* una orden: ee_orden_escribe */
	RED_VOY,        /* turno hecho y, si toca, su huella */
	RED_ADIOS,
	/* en los dos sentidos */
	RED_LATIDO,
	RED_CHAT,       /* del anfitrion, con quien delante */
	RED_PAUSA,      /* 1 o 0; del anfitrion, con quien delante */
	/* del anfitrion */
	RED_SALA = 20,  /* el sitio de quien la recibe y la sala entera */
	RED_AVISO,      /* entra o sale alguien de la sala: que, quien, motivo, nombre */
	RED_CARGA,      /* a cargar: pasos por turno y cada cuantos turnos hay huella */
	RED_INICIO,     /* han cargado todos */
	RED_TURNO,      /* numero, cuantas cosas y las cosas */
	RED_ESPERA,     /* mascara de a quien se espera */
	RED_FUERA       /* motivo */
};
size_t red_tope(int tipo); /* lo mas que ocupa su cuerpo, o 0 si no existe */

enum { RED_PIDE_NOMBRE = 1, RED_PIDE_COLOR, RED_PIDE_BANDO, RED_PIDE_CIV, RED_PIDE_LISTO, RED_PIDE_SITIO };

/* En un turno: el jugador y su orden, o esto, quien se va y por que. */
#define RED_COSA_SALE 0xfeu

/* ---- la sala: src/red-sala.c ---- */

int red_opciones_valen(const ee_red_opciones *o);
void red_pon_sala(red_bytes *b, const ee_red_sala *s);
int red_lee_sala(red_lector *l, ee_red_sala *s); /* 0 si va bien */
int red_civ_se_lee(const unsigned char *d, size_t n); /* que no este rota; no mira los datos */
void red_nombre(char destino[EE_RED_NOMBRE], const char *s); /* solo lo que se puede dibujar */
void red_sala_vacia(ee_red_sala *s, const ee_red_opciones *o);
void red_sitio_libre(ee_red_sala *s, int k);
void red_nombre_unico(ee_red_sala *s, int k);

/* ---- busqueda: src/red-busca.c ---- */

red_zocalo red_anuncia(uint32_t ip, int puerto);
/* Contesta a quien pregunta. */
void red_anuncia_atiende(red_zocalo z, const ee_red_sala *s, int puerto, int empezada);

#endif /* EE_RED_INTERNO_H */
