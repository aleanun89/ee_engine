/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: guardar y cargar partidas de escaramuza.
 *
 * Se guarda todo lo que influye en la simulacion, para que la partida cargada siga paso a
 * paso como si no se hubiera parado. El formato, las reglas para ampliarlo y como se usa
 * desde el menu estan en docs/GUARDADO.md.
 *
 * Un fichero guardado es entrada no fiable: se comprueba entero antes de tocar nada, y si
 * algo no cuadra la partida en curso queda como estaba.
 *
 * Las funciones que pueden fallar devuelven -1 y dejan el motivo, en ASCII, en `error`. */
#ifndef EE_GUARDADO_H
#define EE_GUARDADO_H

#include <stddef.h>
#include <stdint.h>

#include "ee/guion.h"
#include "ee/mapgen.h"
#include "ee/scn.h"
#include "ee/skirmish.h"
#include "ee/ssa.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EE_GUARDADO_TEXTO 128 /* con el cero final */
#define EE_GUARDADO_RUTA 512
#define EE_GUARDADO_MAYOR (256u << 20) /* un fichero mas grande no se lee */

/* De donde sale el mapa. */
enum {
	EE_GUARDADO_ARCHIVO = 0,
	EE_GUARDADO_ALEATORIO /* de ee/mapgen.h */
};

/* Que partida es y con que se juega. Se puede leer sola, sin cargar lo demas. */
typedef struct {
	char nombre[EE_GUARDADO_TEXTO]; /* el que le pone el jugador, en UTF-8 */
	int64_t fecha;                  /* segundos desde 1970, en UTC; la pone quien guarda */

	/* Mapa. Las rutas son relativas a la carpeta Data de su juego y van con '/'. */
	int origen;                     /* EE_GUARDADO_ARCHIVO o _ALEATORIO */
	int juego;                      /* 0: juego base; 1: The Art of Conquest */
	char archivo[EE_GUARDADO_RUTA]; /* "Campaigns/EETheGreeks.ssa", "Scenarios/x.scn" */
	char entrada[EE_GUARDADO_RUTA]; /* dentro del .ssa, o "" si `archivo` es el .scn */
	char mapa[EE_GUARDADO_TEXTO];   /* su nombre, para la lista */
	ee_mapgen_config aleatorio;

	/* Con que se empezo, para reiniciarla: los campos del mismo nombre de play_game. */
	int epoca_partida;              /* desde 0, o EE_ESCENARIO_EPOCA: cada uno en la del mapa */
	int limite_unidades, reservas_por, rival_inactivo;
	uint32_t reservas_fila;
	float rate_scale;
	int epoca_final;                /* ee_sk_match.epoca_tope */
	int maravillas;                 /* ee_sk_match.maravillas_meta */
	int maravillas_minutos;         /* lo que dura su cuenta atras; 0, lo normal */
	int jugadores;                  /* 0 son 2 */
	int bando[EE_SK_TEAMS];         /* los de ee_sk_set_players */
	int tipo[EE_SK_TEAMS];          /* EE_CARACTER_*, tambien _AZAR; el del 0 no se usa */
	int campana;                    /* 1: es una mision de campana, con su guion */
	int dificultad;                 /* ee_sk_guion.dificultad */

	/* Huellas de lo que se uso: ee_guardado_huella_datos y ee_guardado_huella_mapa. Los otros
	 * datos son los del segundo juego (--also), o 0. */
	uint64_t datos, otros_datos, mapa_huella;

	/* Esto lo pone ee_guardado_escribe con lo que hay en la partida. */
	float hora;                     /* segundos de partida */
	int epoca;                      /* la del jugador, desde 0 */
	int resultado;                  /* ee_sk_match.result */
	int exploracion;                /* ee_sk_fog: EE_SK_MAPA_* */
	float ancho, alto;
} ee_guardado_cabecera;

/* Lo que se ve y no es de la simulacion. La seleccion y los grupos van en las entidades. */
typedef struct {
	float centro_x, centro_y, distancia; /* camara */
	int resto_ms; /* lo que llevaba de paso: play_game.resto_ms */
} ee_guardado_vista;

/* Lo que da quien carga: los datos y el mapa que dice la cabecera, ya abiertos. */
typedef struct {
	const ee_economy_db *economy;
	const ee_techtree_db *techtree; /* o NULL */
	ee_ssa *sigilo; /* para ee_sk_set_stealth, si la partida lo usa; o NULL */
	const ee_religion_db *religion; /* para ee_sk_set_religion; o NULL */
	const ee_civ_db *civs; /* para ee_sk_set_civs; o NULL */
	const ee_guion *guion; /* el del escenario, si es una mision; tiene que durar lo que la partida */
	float ancho, alto;
	float (*relieve)(const void *datos, float x, float y);
	const void *relieve_datos;
	int (*suelo)(const void *datos, float x, float y);
	const void *suelo_datos;
	uint64_t datos, otros_datos, mapa_huella;
} ee_guardado_entorno;

typedef struct {
	unsigned char *datos;
	size_t n, caben;
} ee_guardado_bufer;

void ee_guardado_libera(ee_guardado_bufer *b);

/* Escribe la partida en `salida`, que se vacia antes. Comprueba lo escrito como lo hara
 * quien lo lea: si no se fuera a poder cargar, se sabe ahora. Lo mismo da los mismos bytes,
 * tambien en 32 y 64 bits. No llamar desde dentro de ee_sk_update ni
 * entre ee_sk_view_begin y ee_sk_view_end. */
int ee_guardado_escribe(const ee_sk_match *m, const ee_guardado_cabecera *cabecera,
		const ee_guardado_vista *vista, ee_guardado_bufer *salida, char *error, size_t n_error);

/* Lee la cabecera. Bastan los primeros EE_GUARDADO_PRINCIPIO bytes del fichero. */
#define EE_GUARDADO_PRINCIPIO 4096u
int ee_guardado_lee_cabecera(const void *datos, size_t n, ee_guardado_cabecera *cabecera,
		char *error, size_t n_error);

/* Carga la partida en `m`, que solo se escribe si todo va bien: no se libera lo que tuviera.
 * Hay que cargar en una variable aparte y, al acabar, soltar la partida vieja con ee_sk_free
 * y copiar la nueva encima. `cabecera` y `vista` pueden ser NULL. */
int ee_guardado_lee(const void *datos, size_t n, const ee_guardado_entorno *entorno,
		ee_sk_match *m, ee_guardado_cabecera *cabecera, ee_guardado_vista *vista, char *error,
		size_t n_error);

/* Ficheros. Al escribir se hace un temporal al lado y se cambia de nombre al terminar: si se
 * corta, queda la partida anterior. Las rutas van en UTF-8, tambien en Windows. */
int ee_guardado_a_fichero(const char *ruta, const ee_guardado_bufer *b, char *error,
		size_t n_error);
int ee_guardado_de_fichero(const char *ruta, ee_guardado_bufer *b, char *error, size_t n_error);
/* Solo la cabecera, para una lista de partidas. Tambien avisa si el fichero esta cortado. */
int ee_guardado_cabecera_de_fichero(const char *ruta, ee_guardado_cabecera *cabecera,
		char *error, size_t n_error);

/* Parte de `fichero` que va detras de la carpeta `datos`, con '/', para `archivo`. -1 si no
 * esta dentro de ella. */
int ee_guardado_ruta(const char *datos, const char *fichero, char *relativa, size_t n);

/* Huella de los .dat de un data.ssa que usa la simulacion. 0 si `a` es NULL. */
uint64_t ee_guardado_huella_datos(ee_ssa *a);
uint64_t ee_guardado_huella_mapa(const ee_scn *mapa);
/* Huella de todo el estado de la partida, el mismo que se guarda. */
uint64_t ee_guardado_huella(const ee_sk_match *m);

/* Primera diferencia entre dos partidas guardadas: "ENTI 12 ruta_x: 3.5 y 3.75". 0 si son
 * iguales. */
int ee_guardado_diferencia(const ee_guardado_bufer *a, const ee_guardado_bufer *b, char *texto,
		size_t n);
/* 0 si estan apuntados todos los campos de las estructuras que se guardan; si no, -1 y cual
 * falta. */
int ee_guardado_campos(char *error, size_t n_error);

#ifdef __cplusplus
}
#endif

#endif /* EE_GUARDADO_H */
