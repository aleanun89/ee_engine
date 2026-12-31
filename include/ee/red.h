/* SPDX-License-Identifier: GPL-3.0-only */
/* Partidas en red local, o por internet a traves de un relay (docs/RELAY.md), de 2 a 8 jugadores entre personas y automaticos.
 *
 * Por la red no viaja la partida, sino las ordenes (ee/ordenes.h): cada equipo lleva la suya y
 * todas son la misma porque reciben lo mismo en el mismo turno. Uno es el anfitrion: los demas
 * se conectan a el por TCP y le mandan sus ordenes, y el las reparte ordenadas en turnos. Cada
 * cierto tiempo comparan una huella del estado para saber si las partidas se han separado.
 *
 * El protocolo es propio y no es el del juego original. Se explica en docs/LAN.md. No hay
 * hilos: todo avanza en ee_red_atiende, que nunca espera, y la hora la da quien llama.
 *
 * Nada de lo que llega es de fiar: lo que no se entiende corta la conexion. No hay contrasena
 * ni cifrado: es para una red de confianza. Los textos van en latin-1. */
#ifndef EE_RED_H
#define EE_RED_H

#include <stddef.h>
#include <stdint.h>

#include "ee/civ.h"
#include "ee/guardado.h"
#include "ee/ordenes.h"
#include "ee/skirmish.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Sube si cambia cualquier mensaje, el numero de una orden o una regla de la partida: con otra
 * version no se juega. */
#define EE_RED_VERSION 17
#define EE_RED_PUERTO 47810       /* TCP, la partida */
#define EE_RED_PUERTO_BUSCA 47811 /* UDP, para encontrarla */
#define EE_RED_NOMBRE 25 /* con el cero */
#define EE_RED_CHAT 121
#define EE_RED_IP 16
#define EE_RED_CODIGO 8 /* "J7KP-4Q" */
#define EE_RED_PASO_MS 100 /* lo que dura un paso de la partida */

/* Por que se ha acabado la conexion, o por que no se puede jugar. */
enum {
	EE_RED_BIEN = 0,
	EE_RED_SE_VA,        /* se ha ido por su voluntad */
	EE_RED_CORTE,        /* se ha cortado la conexion */
	EE_RED_SILENCIO,     /* lleva demasiado sin decir nada */
	EE_RED_ATASCO,       /* no sigue el ritmo */
	EE_RED_SEPARADA,     /* su partida ya no es la misma */
	EE_RED_OTRA_VERSION,
	EE_RED_OTRO_CALCULO, /* su equipo no redondea igual */
	EE_RED_LLENA,
	EE_RED_EMPEZADA,
	EE_RED_EXPULSADO,
	EE_RED_MAL_MENSAJE,
	EE_RED_INUNDA,       /* manda mas de lo que se admite */
	EE_RED_NO_CONECTA,
	EE_RED_OTROS_DATOS,  /* los .dat no son los del anfitrion */
	EE_RED_SIN_JUEGO,    /* no tiene ese juego */
	EE_RED_SIN_MAPA,
	EE_RED_OTRO_MAPA,
	EE_RED_NO_CARGA,
	EE_RED_OTRO_INICIO,  /* ha cargado algo distinto */
	/* por internet; no se mandan nunca */
	EE_RED_RELAY_NO,     /* no se llega, o contesta algo raro */
	EE_RED_RELAY_TLS,    /* su certificado no vale */
	EE_RED_RELAY_SIN_TLS, /* este equipo no tiene con que cifrar */
	EE_RED_RELAY_CODIGO, /* el codigo no vale o ha caducado */
	EE_RED_RELAY_LLENO,  /* demasiados intentos, salas o jugadores */
	EE_RED_MOTIVOS
};
/* En latin-1, para detras de un nombre: "se ha ido". */
const char *ee_red_motivo(int motivo);
/* Una frase entera, para quien se queda fuera: "El anfitrion se ha ido". */
const char *ee_red_motivo_propio(int motivo);

enum { EE_RED_LIBRE = 0, EE_RED_PERSONA, EE_RED_MAQUINA };

/* Un sitio de la sala: el jugador del mismo numero de la partida. */
typedef struct {
	int tipo;                    /* EE_RED_LIBRE... */
	char nombre[EE_RED_NOMBRE];  /* solo de personas */
	int color;                   /* 0..EE_SK_TEAMS - 1, sin repetir */
	int bando;                   /* 0, por libre; 1..4 */
	int caracter;                /* EE_CARACTER_*, tambien _AZAR; solo de automaticos */
	int civ_al_azar;             /* la decide el anfitrion al empezar */
	size_t n_civ;                /* 0, ninguna */
	unsigned char civ[EE_CIV_FICHERO_MAX]; /* un .civ: ee_civ_leer */
	int listo;
	int comprobado;              /* -1, aun no; si no, EE_RED_BIEN o por que no puede jugar */
} ee_red_sitio;

/* A que se juega. */
typedef struct {
	char titulo[EE_RED_NOMBRE + 12];
	/* Mapa y opciones. No se usan nombre, fecha, bando, tipo ni lo que pone
	 * ee_guardado_escribe. Lleva `jugadores`, de 2 a 8, tambien en los escenarios; bando[0] es
	 * EE_ESCENARIO_BANDOS si las alianzas son las del mapa. `mapa_huella` es 0 en los mapas
	 * aleatorios: se comprueba al cargar. */
	ee_guardado_cabecera partida;
	int alianzas_libres;
	int mejoras_modo;
	int reglas_extra; /* bits EE_SK_REGLA_* */
	uint32_t semilla; /* de lo que se elige al azar al empezar */
} ee_red_opciones;

typedef struct {
	uint32_t revision; /* cambia con `opciones` */
	ee_red_opciones opciones;
	ee_red_sitio sitio[EE_SK_TEAMS]; /* los primeros opciones.partida.jugadores */
} ee_red_sala;

typedef struct {
	const char *ip;      /* donde escucha el anfitrion, o a donde se conecta el otro; numerica */
	int puerto;          /* 0: lo elige el sistema (anfitrion) */
	int puerto_busca;    /* UDP para contestar a quien busca partidas; 0, no contesta */
	const char *nombre;  /* del jugador; "" es "Jugador" */
	/* Solo cuentan en el anfitrion; los demas las reciben. */
	int pasos;           /* de partida en cada turno: 2 */
	int huella_cada;     /* turnos: 25 */
	int ventana;         /* turnos que puede ir uno por detras: 10 */
	int ms_paso;         /* EE_RED_PASO_MS; 0, tan deprisa como se pueda (pruebas) */
	int silencio_ms, atasco_ms, carga_ms;
	/* 0 si esa civilizacion se puede usar. NULL: no se admiten. */
	int (*civ_vale)(void *datos, const unsigned char *civ, size_t n);
	void *civ_datos;
	/* Por internet: la direccion del relay, "https://...". Entonces no se usan `ip`, `puerto` ni
	 * `puerto_busca`, y no se abre ningun puerto. NULL, en la red local. */
	const char *relay;
	const char *codigo;  /* de la sala en la que se entra por el relay */
	uint64_t calculo;    /* 0: ee_red_calculo(); otro, para probar el aviso */
} ee_red_config;

void ee_red_normal(ee_red_config *c);

typedef struct ee_red ee_red;

/* Abre una partida y ocupa el sitio 0. NULL si no se puede escuchar; `error` dice por que. */
ee_red *ee_red_crea(const ee_red_config *c, const ee_red_opciones *o, char *error, size_t n);
/* Empieza a conectar. NULL solo si la direccion no vale. */
ee_red *ee_red_entra(const ee_red_config *c, char *error, size_t n);
/* Avisa a los demas y cierra. Admite NULL. */
void ee_red_cierra(ee_red *r);

/* Manda y recibe lo que haya, sin esperar. Hay que llamarla a menudo: en cada fotograma. */
void ee_red_atiende(ee_red *r, int64_t ahora_ms);
/* Un reloj para `ahora_ms`: milisegundos que nunca van hacia atras. */
int64_t ee_red_ahora(void);
/* Espera hasta `ms` a que llegue algo; con NULL, los espera enteros. Para los programas sin
 * ventana. */
void ee_red_espera(ee_red *r, int ms);

enum { EE_RED_CONECTANDO = 0, EE_RED_EN_SALA, EE_RED_CARGANDO, EE_RED_JUGANDO, EE_RED_ACABADA };
int ee_red_fase(const ee_red *r);
int ee_red_anfitrion(const ee_red *r);
int ee_red_yo(const ee_red *r);     /* el sitio propio, o -1 */
int ee_red_conectados(const ee_red *r); /* los que siguen conectados con el anfitrion */
int ee_red_puerto(const ee_red *r); /* en el que escucha */
int ee_red_se_anuncia(const ee_red *r); /* 1 si contesta a quien busca partidas */
int ee_red_por_relay(const ee_red *r);
/* El codigo con el que entran los demas por el relay y lo que le queda; "" mientras no lo hay. Al
 * caducar en la sala se pide otro. */
const char *ee_red_codigo(const ee_red *r, int *segundos);
int ee_red_por_que(const ee_red *r); /* en EE_RED_ACABADA */
const ee_red_sala *ee_red_mira(const ee_red *r);

/* Lo que ha pasado desde la ultima vez, en orden. */
enum {
	EE_RED_HAY_SALA = 1, /* ha cambiado la sala */
	EE_RED_HAY_OPCIONES, /* han cambiado las opciones: hay que mirar si se tiene lo que piden */
	EE_RED_HAY_CARGA,    /* a cargar: ee_red_cargada */
	EE_RED_HAY_INICIO,   /* empiezan los turnos */
	EE_RED_HAY_CHAT,     /* quien, texto */
	EE_RED_ENTRA_UNO,    /* quien, texto: su nombre */
	EE_RED_SALE_UNO,     /* quien, motivo, texto: su nombre */
	EE_RED_HAY_PAUSA,    /* quien; motivo: 1 para, 0 sigue */
	EE_RED_SE_ACABA      /* motivo: ha terminado la conexion con el anfitrion */
};
typedef struct {
	int que, quien, motivo;
	char texto[EE_RED_CHAT];
} ee_red_suceso;
int ee_red_sucede(ee_red *r, ee_red_suceso *s); /* 0 si no hay mas */

/* ---- en la sala ---- */

/* Lo propio; el anfitrion tambien cambia lo de los automaticos y los sitios libres. Los demas
 * lo piden y se ve cuando contesta. */
void ee_red_pon_nombre(ee_red *r, const char *nombre);
void ee_red_pon_color(ee_red *r, int sitio, int color);
void ee_red_pon_bando(ee_red *r, int sitio, int bando);
void ee_red_pon_civ(ee_red *r, int sitio, int al_azar, const unsigned char *civ, size_t n);
void ee_red_pon_listo(ee_red *r, int listo);
void ee_red_cambia_sitio(ee_red *r, int sitio);
/* Si se puede jugar con las opciones de esa revision: EE_RED_BIEN o el motivo. */
void ee_red_comprobado(ee_red *r, uint32_t revision, int motivo);

/* Del anfitrion. */
int ee_red_pon_opciones(ee_red *r, const ee_red_opciones *o); /* -1 si hay mas gente que sitios */
void ee_red_pon_tipo(ee_red *r, int sitio, int tipo);         /* LIBRE o MAQUINA */
void ee_red_pon_caracter(ee_red *r, int sitio, int caracter);
void ee_red_expulsa(ee_red *r, int sitio);
/* 1 si todos estan listos y pueden; si no, `quien` es el primero que falta, o -1 si no hay a
 * quien enfrentarse porque todos son del mismo bando. */
int ee_red_puede_empezar(const ee_red *r, int *quien);
/* A cargar. Los sitios libres pasan a ser automaticos. `civ`, si no es NULL, elige las que van
 * al azar: escribe un .civ en `d` y devuelve lo que ocupa. */
int ee_red_empieza(ee_red *r, size_t (*civ)(void *datos, uint32_t azar, unsigned char *d, size_t n),
		void *datos);

/* ---- la partida ---- */

/* `m`, ya preparada; NULL si no se ha podido cargar. */
void ee_red_cargada(ee_red *r, const ee_sk_match *m, uint64_t mapa);
/* Manda una orden propia; se hara en un turno de los siguientes. -1 si no vale. */
int ee_red_manda(ee_red *r, const ee_orden *o);
void ee_red_dice(ee_red *r, const char *texto);
void ee_red_pausa(ee_red *r, int parada);
/* Quien ha parado la partida, o -1. */
int ee_red_parada(const ee_red *r);
/* Mascara de los jugadores a los que se espera. */
unsigned ee_red_esperando(const ee_red *r);
/* Pasos que se pueden dar ya. */
int ee_red_pasos(const ee_red *r);
/* A que velocidad hay que ir para no quedarse atras, en tanto por ciento: 100 es la normal. */
int ee_red_ritmo(const ee_red *r);

typedef void (*ee_red_al_aplicar)(void *datos, int quien, const ee_orden *o,
		const ee_orden_resultado *res);
/* Da un paso de la partida, con las ordenes de su turno si es el primero de el. 0 si aun no se
 * puede. Nadie mas debe llamar a ee_sk_update con esta partida. `aplica` puede ser NULL. */
int ee_red_paso(ee_red *r, ee_sk_match *m, ee_red_al_aplicar aplica, void *datos);
uint32_t ee_red_turno(const ee_red *r); /* el ultimo jugado; el primero es el 1 */

/* Un paso de una partida en la que el jugador de la pantalla puede no ser el 0: ee_sk_update y
 * que `m->result` no se de por decidido hasta que acabe para todos. */
void ee_red_un_paso(ee_sk_match *m);
/* Como le ha ido a un jugador: 0 en curso, 1 ha ganado, -1 ha perdido, aunque los demas sigan. */
int ee_red_resultado(const ee_sk_match *m, int quien);
/* Prepara quien es persona y quien no, segun la sala. */
void ee_red_reparte(const ee_red_sala *s, ee_sk_match *m);
/* La civilizacion de `quien` pasa al ordenador. */
void ee_red_deja(ee_sk_match *m, int quien);

/* Huella de la partida sin lo que es de cada pantalla (seleccion y grupos). Tiene que ser la
 * misma en todos. Deja `m` como estaba. */
uint64_t ee_red_huella(ee_sk_match *m);
/* Huella de una bateria de cuentas con las funciones que usa la partida: si dos equipos no la
 * tienen igual, no pueden jugar juntos. */
uint64_t ee_red_calculo(void);

/* ---- buscar partidas ---- */

typedef struct {
	char ip[EE_RED_IP];
	int puerto, version;
	int personas, sitios, empezada;
	char titulo[EE_RED_NOMBRE + 12], mapa[EE_GUARDADO_TEXTO]; /* `mapa`, en UTF-8 */
	int64_t vista; /* cuando contesto */
} ee_red_partida;

typedef struct ee_red_busca ee_red_busca;
/* Pregunta cada segundo por difusion. `ip` NULL es la de cada red del equipo; otra, solo a esa
 * (en las pruebas, 127.0.0.1). */
ee_red_busca *ee_red_busca_abre(const char *ip, int puerto, char *error, size_t n);
void ee_red_busca_atiende(ee_red_busca *b, int64_t ahora_ms);
size_t ee_red_busca_lista(const ee_red_busca *b, const ee_red_partida **lista);
void ee_red_busca_cierra(ee_red_busca *b);

/* Las direcciones de este equipo en sus redes, sin 127.0.0.1. Devuelve cuantas. */
size_t ee_red_direcciones(char (*ip)[EE_RED_IP], size_t max);
/* "192.168.1.20" o "192.168.1.20:47810". 0 si vale. */
int ee_red_lee_direccion(const char *texto, char ip[EE_RED_IP], int *puerto);
/* Un codigo de sala, escrito de cualquier manera: "j7kp4q". 0 si puede serlo. */
int ee_red_lee_codigo(const char *texto, char codigo[EE_RED_CODIGO]);
/* 0 si puede ser la direccion de un relay; si no, por que, en latin-1. */
int ee_red_relay_vale(const char *url, char *error, size_t n);

#ifdef __cplusplus
}
#endif

#endif /* EE_RED_H */
