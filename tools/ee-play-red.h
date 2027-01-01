/* SPDX-License-Identifier: GPL-3.0-only */
/* Partida en red de ee-play: la conexion, la sala y las ordenes que pasan por ella. Las pantallas
 * las compone y las dibuja ee-play-menu.c; lo que se ve durante la partida, este fichero. El
 * protocolo y los turnos estan en ee/red.h. */
#ifndef EE_PLAY_RED_H
#define EE_PLAY_RED_H

#include "ee-play.h"

struct play_menu;

#define RED_MENSAJES 8
#define RED_MENSAJE_MS 9000 /* lo que se ve en la partida */

/* Lo que tiene que hacer el menu despues de red_avanza. */
enum {
	RED_NADA = 0,
	RED_HAY_QUE_CARGAR,
	RED_EMPIEZA,
	RED_SE_ACABA,       /* en la sala o cargando: `por_que` dice el motivo */
	RED_SE_CORTA        /* en la partida */
};

/* Para que es la pantalla de configuracion de la partida. */
enum { RED_NO = 0, RED_CREA, RED_CAMBIA };

typedef struct {
	/* De la linea de ordenes; "" y 0 son los normales. Las pruebas usan 127.0.0.1. */
	char busca_ip[EE_RED_IP], escucha_ip[EE_RED_IP];
	int puerto, puerto_busca, ms_paso;
	int sin_busca;   /* 1: ni pregunta ni contesta */
	char relay[256]; /* por donde se juega por internet; "", no se puede */
	int relay_nuevo; /* 1: escrito en el menu y sin guardar */
	int relay_puesto; /* 1: y se dice que ya esta */
	int por_internet;   /* 1: la sala que se crea va por el relay */
	int solo_internet;  /* 1: todas; y se dice el codigo por la salida (pruebas) */
	char dicho[EE_RED_CODIGO];

	ee_red *r;
	ee_red_busca *busca;
	int prepara;     /* RED_CREA... */
	char nombre[EE_RED_NOMBRE], direccion[EE_RED_CHAT], chat[EE_RED_CHAT]; /* lo que se escribe; latin-1 */
	int elegida, primera; /* de la lista de partidas */
	char por_que[160];
	char civ[EE_SK_TEAMS][EE_CIV_NOMBRE_MAX + 1]; /* la ultima elegida para cada sitio */

	struct {
		char texto[EE_RED_CHAT + EE_RED_NOMBRE + 4];
		int quien;       /* -1, un aviso */
		unsigned ms;     /* reloj_ms cuando llego */
	} mensaje[RED_MENSAJES]; /* el ultimo es el n_mensajes - 1 */
	int n_mensajes;

	int cargando;    /* 1: la partida que se abre es la de la sala */
	int cargada;     /* 1: a la espera de los demas */
	int escribe;     /* 1: escribiendo un mensaje en la partida */
	int fin_visto;   /* 1: ya se ha ensenado como ha acabado */
	int quieta_ms;   /* lo que lleva la partida sin avanzar */
	uint64_t datos[2]; /* huellas de los .dat de los juegos del menu, o 0 */
} play_red;

/* Lo de la partida. */
void orden_hecha(void *juego, int quien, const ee_orden *o, const ee_orden_resultado *r);
/* Colores de la sala, en g->colores y en los modelos. */
void red_colores(play_game *g);
/* Las civilizaciones de la sala, en lugar de civs_elige. */
void red_civs(play_game *g);

/* Conexion. */
void red_prepara(play_red *red);
void red_busca(struct play_menu *mn, int abierta);
size_t red_partidas(const struct play_menu *mn, const ee_red_partida **lista);
int red_crea(struct play_menu *mn);  /* con lo elegido en el menu. -1 y el motivo en por_que */
/* Si lo escrito en `direccion` es la de un relay (http:// o https://), se queda con ella y devuelve 1;
 * si es de las que no valen, tambien 1, y `por_que` lo dice. */
int red_pon_relay(struct play_menu *mn);
int red_entra(struct play_menu *mn); /* en `direccion`, que tambien puede ser un codigo */
void red_deja(struct play_menu *mn);
/* Atiende la conexion, tambien durante la partida. Devuelve RED_*. */
int red_avanza(struct play_menu *mn, float dt);
/* Abre la partida de la sala. */
int red_monta(struct play_menu *mn, char *error, size_t n);
/* Lo de la sala que va en `g`, con el juego aun por cargar. */
void red_pon_partida(const struct play_menu *mn, play_game *g);
/* Sigue sin los demas: los lleva el ordenador. */
void red_sigue_solo(struct play_menu *mn);
void red_empieza(struct play_menu *mn);

/* Sala. */
const ee_red_sala *red_sala(const struct play_menu *mn); /* NULL si no hay */
int red_mio(const struct play_menu *mn, int sitio);      /* 1 si se puede cambiar desde aqui */
void red_manda_opciones(struct play_menu *mn); /* lo elegido en el menu, si es el anfitrion */
void red_gira_quien(struct play_menu *mn, int sitio, int paso);
void red_gira_civ(struct play_menu *mn, int sitio, int paso);
void red_gira_color(struct play_menu *mn, int sitio, int paso);
void red_gira_bando(struct play_menu *mn, int sitio, int paso);
void red_texto_quien(const struct play_menu *mn, int sitio, char *nombre, size_t n, char *estado,
		size_t n_estado);
void red_texto_civ(const struct play_menu *mn, int sitio, char *destino, size_t n);
void red_texto_bando(const struct play_menu *mn, int sitio, char *destino, size_t n);
void red_texto_direcciones(const struct play_menu *mn, char *destino, size_t n);
/* Empieza, si es el anfitrion y todos estan listos. */
int red_lanza(struct play_menu *mn);
/* Por que no se puede empezar, o "". */
void red_texto_falta(const struct play_menu *mn, char *destino, size_t n);

/* Texto. `c` en latin-1 o EE_PLAY_TECLA_BORRA. 1 si la tecla era para el. */
int red_escribe(char *texto, size_t caben, int c);
/* Manda lo escrito a los demas o, a solas, lo apunta y mira si es un truco. */
void red_dice(struct play_menu *mn);
/* Al empezar otra partida a solas. */
void red_olvida_charla(struct play_menu *mn);
/* Los mensajes, quien falta y si esta parada, sobre la partida. */
void red_pinta(const struct play_menu *mn, ee_framebuffer *fb);

/* ee-play-pruebas-red.c: juega sola, sin ventana, con el raton y el teclado de mentira. */
typedef struct {
	int crea, personas;     /* anfitrion, y con cuantos empieza */
	const char *entra;      /* o a donde entra */
	float minutos;
	uint32_t azar;
	const char *captura, *captura_sala;
	int quieto;             /* 1: no toca nada */
	int sigue;              /* 1: si se corta, sigue contra el ordenador */
} red_prueba;
int red_juega(struct play_menu *mn, const red_prueba *p);
/* La pantalla del jugador 2 ensena y manda lo suyo. */
int comprueba_otro_jugador(play_game *g);

#endif /* EE_PLAY_RED_H */
