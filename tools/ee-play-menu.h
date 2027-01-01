/* SPDX-License-Identifier: GPL-3.0-only */
/* Menus de ee-play: inicio, configuracion de partida, opciones, pausa y final. */
#ifndef EE_PLAY_MENU_H
#define EE_PLAY_MENU_H

#include "ee-play.h"
#include "ee-play-red.h"
#include "ee/guardado.h"

#define MENU_JUEGOS 2     /* juego base y expansion */
#define MENU_CONTROLES 80

enum {
	MENU_INICIO = 0,
	MENU_PARTIDA,  /* configuracion de la partida */
	MENU_OPCIONES,
	MENU_CARGANDO,
	MENU_JUEGO,    /* sin menu: se juega */
	MENU_PAUSA,
	MENU_CONFIRMA,
	MENU_FIN,
	MENU_GUARDADAS, /* lista de partidas, para guardar o para cargar */
	MENU_REGLAS,    /* las que no son del juego original */
	MENU_JUGADORES, /* cuantos son, de que tipo y de que bando */
	MENU_DIPLOMACIA, /* con la partida parada: alianzas y envios */
	MENU_CIVS,      /* civilizaciones: ee-play-civs.c */
	MENU_RED,       /* partidas de la red local */
	MENU_SALA,      /* quienes van a jugar la que se ha creado o en la que se ha entrado */
	MENU_CORTADA,   /* se ha perdido la conexion a media partida */
	MENU_CAMPANAS,  /* las campanas y sus misiones: ee-play-misiones.c */
	MENU_MISION     /* lo que se lee antes de empezar una */
};

/* Controles. El orden no importa: el de cada pantalla lo da menu_compone. */
enum {
	MENU_ID_NINGUNO = 0,
	MENU_ID_ESCARAMUZA, MENU_ID_OPCIONES, MENU_ID_SALIR,
	MENU_ID_ORIGEN, MENU_ID_LISTA,
	MENU_ID_TAMANO_MAPA, MENU_ID_BIOMA, MENU_ID_FORMA, MENU_ID_SEMILLA, MENU_ID_OTRA_SEMILLA,
	MENU_ID_EPOCA, MENU_ID_EPOCA_FINAL, MENU_ID_MARAVILLAS, MENU_ID_CUENTA, MENU_ID_LIMITE, MENU_ID_RITMO, MENU_ID_RESERVAS, MENU_ID_RIVAL,
	MENU_ID_EXPLORACION, MENU_ID_MEJORAS,
	MENU_ID_VOLVER, MENU_ID_EMPEZAR,
	MENU_ID_SOMBRAS, MENU_ID_SUAVIZADO, MENU_ID_VENTANA, MENU_ID_VOLUMEN, MENU_ID_EFECTOS,
	MENU_ID_MUSICA,
	MENU_ID_CONTINUAR, MENU_ID_REINICIAR, MENU_ID_PRINCIPAL,
	MENU_ID_CANCELA, MENU_ID_ACEPTA,
	MENU_ID_GUARDAR, MENU_ID_CARGAR, /* abren la lista de partidas */
	MENU_ID_PARTIDAS, MENU_ID_NOMBRE, MENU_ID_BORRA, MENU_ID_GUARDA_YA, MENU_ID_CARGA_YA,
	MENU_ID_PANTALLA, MENU_ID_FICHAS, MENU_ID_BORDES, MENU_ID_DIBUJO, MENU_ID_CIVS,
	MENU_ID_JUGADORES, MENU_ID_CUANTOS, /* abre la pantalla, y cuantos son */
	MENU_ID_TIPO,  /* + jugador */
	MENU_ID_BANDO = MENU_ID_TIPO + EE_SK_TEAMS,
	MENU_ID_CIV = MENU_ID_BANDO + EE_SK_TEAMS,
	MENU_ID_DIP = MENU_ID_CIV + EE_SK_TEAMS, /* su fila; y sus botones: */
	MENU_ID_DIP_A = MENU_ID_DIP + EE_SK_TEAMS,
	MENU_ID_DIP_B = MENU_ID_DIP_A + EE_SK_TEAMS,
	MENU_ID_DIP_ENVIA = MENU_ID_DIP_B + EE_SK_TEAMS,
	MENU_ID_DIPLOMACIA = MENU_ID_DIP_ENVIA + EE_SK_TEAMS,
	MENU_ID_REGLAS, /* abre su pantalla */
	MENU_ID_REGLA,  /* + la suya, hasta ocho */
	MENU_ID_ALIANZAS = MENU_ID_REGLA + 8, MENU_ID_BANDOS_MAPA, MENU_ID_RECURSO, MENU_ID_CANTIDAD,
	MENU_ID_MULTI, MENU_ID_RED_NOMBRE, MENU_ID_RED_LISTA, MENU_ID_RED_DIRECCION, MENU_ID_RED_ENTRA,
	MENU_ID_RED_CREA, MENU_ID_RED_CHAT, MENU_ID_RED_PARA, MENU_ID_RED_SOLO,
	MENU_ID_SALA_LISTO, MENU_ID_SALA_EMPIEZA, MENU_ID_SALA_OPCIONES, MENU_ID_SALA_EXPULSA,
	MENU_ID_SALA_COLOR, /* + sitio */
	MENU_ID_SALA_QUIEN = MENU_ID_SALA_COLOR + EE_SK_TEAMS,
	MENU_ID_SALA_CIV = MENU_ID_SALA_QUIEN + EE_SK_TEAMS,
	MENU_ID_SALA_BANDO = MENU_ID_SALA_CIV + EE_SK_TEAMS,
	MENU_ID_SALA_FIN = MENU_ID_SALA_BANDO + EE_SK_TEAMS,
	MENU_ID_RED_INTERNET,
	MENU_ID_CAMPANAS, MENU_ID_CAMPANA, MENU_ID_MISIONES, MENU_ID_DIFICULTAD, MENU_ID_MISION,
	MENU_ID_ESCUCHA, MENU_ID_SIGUIENTE, MENU_ID_OBJETIVOS,
	MENU_ID_ULTIMO
};

enum { MENU_BOTON = 0, MENU_SELECTOR, MENU_LISTA, MENU_TEXTO, MENU_ROTULO /* solo se lee */,
	MENU_SITIO /* de la sala: quien es y como esta */, MENU_COLOR };

typedef struct {
	int id, tipo;
	hud_zona zona;
	const char *texto; /* latin-1 */
	char valor[48];    /* lo elegido en un selector */
	int activo;
	int principal;     /* 1: el boton destacado de la pantalla */
} menu_control;

/* Lo que se ve en una pantalla para un tamano de ventana. Lo usan el dibujo, el
 * raton, el teclado y las pruebas. */
typedef struct {
	int escala;           /* tanto por ciento sobre las medidas de 800x600 */
	hud_zona panel;       /* cuadro de dialogo, o ancho 0 */
	int titulo_x, titulo_y, titulo_alto;
	hud_zona lista, barra, pulgar; /* lista de mapas y su desplazamiento */
	int fila, filas, primera;      /* alto de fila, cuantas caben y la primera */
	hud_zona previa, mapa;         /* ficha del mapa y su miniatura */
	hud_zona nota;                 /* donde va el error o la nota */
	hud_zona resumen, charla;      /* de la sala: a que se juega y los mensajes */
	hud_zona relato;               /* de una mision: su historia y sus instrucciones */
	menu_control control[MENU_CONTROLES];
	int n;
} menu_geo;

typedef struct {
	char *archivo; /* .ssa o .scn */
	char *ruta;    /* entrada del .ssa, o NULL */
	char nombre[96], grupo[40]; /* latin-1 */
	int juego;     /* indice en play_menu.juegos */
} menu_mapa;

typedef struct {
	char *datos; /* su data.ssa */
	const char *nombre;
	int base;    /* 1: juego base, 0: expansion */
	unsigned n_epocas;
	ee_colores colores;
	unsigned con_tropas; /* un bit por epoca con algun soldado de tierra */
} menu_juego;

/* Una fila de la lista de partidas guardadas. */
typedef struct {
	char fichero[64];
	int vale;          /* 0: no se puede leer, y `motivo` dice por que */
	char nombre[96], mapa[64], dia[24]; /* latin-1 */
	char motivo[160];
	int64_t fecha;
	int epoca, minutos;
} menu_guardada;

/* Partida elegida: indices en las tablas de ee-play-menu.c, salvo la semilla. */
typedef struct {
	int mapa;
	int aleatorio;
	int tamano, bioma, forma;
	uint32_t semilla;
	int antiguo; /* ee_mapgen_config.antiguo; solo de una partida cargada */
	int epoca_final; /* como play_game.epoca_final */
	int maravillas, maravillas_minutos;  /* como los de play_game */
	int epoca, limite, ritmo, reservas, rival, exploracion, mejoras;
	/* Los jugadores del mapa aleatorio; los tipos y las civilizaciones, tambien en los
	 * escenarios, y los bandos si `bandos_a_mano`. */
	int jugadores, bando[EE_SK_TEAMS], tipo[EE_SK_TEAMS];
	char civ[EE_SK_TEAMS][EE_CIV_NOMBRE_MAX + 1]; /* como play_game.civ */
	int alianzas_libres;
	unsigned reglas_extra; /* EE_SK_REGLA_* */
	int bandos_a_mano; /* en un escenario; si no, sus alianzas son las del mapa */
	int epocas_mapa;   /* en un escenario, cada uno empieza en la suya y no en `epoca` */
	int del_mapa;      /* los que trae el escenario, o 0 si aun no se ha leido */
	/* Con guion, lo que se juega es la mision, que es de ese mapa, y lo demas no cuenta */
	int con_guion, campana, mision, dificultad;
} menu_eleccion;

typedef struct play_menu {
	play_game *g;
	play_game plantilla; /* `g` sin partida: lo que fija la linea de ordenes */
	menu_juego juegos[MENU_JUEGOS];
	int n_juegos;
	menu_mapa *mapas;
	int n_mapas;
	int pantalla;
	int foco;             /* MENU_ID_* con el foco */
	int primera;          /* primera fila visible de la lista */
	menu_eleccion eleccion;
	ee_escenario_reparto reparto; /* los jugadores del escenario elegido; vale con del_mapa */
	int hay_partida;      /* 1 si `g` tiene una cargada */
	int opciones_desde;   /* pantalla a la que vuelven las opciones */
	int confirma_desde, confirma_accion;
	int carga_espera;     /* pasos desde que se pidio cargar */
	char error[160];      /* latin-1 */
	/* La pantalla de diplomacia: lo elegido para enviar, lo ultimo que ha pasado y a donde vuelve */
	int dip_recurso, dip_cantidad, dip_desde;
	char dip_nota[160];   /* latin-1 */
	int salir;            /* 1: hay que cerrar el programa */
	int pide_ancho, pide_alto; /* tamano de ventana pedido, o 0 */
	int ancho, alto;      /* el ultimo que se ha visto */
	int raton_x, raton_y, raton_control; /* control que se apreto, o 0 */
	int arrastra_barra;
	/* Terreno del mapa elegido, para la ficha y el fondo */
	ee_scn previa;
	ee_scn_terrain previa_terreno;
	float previa_min_z, previa_max_z;
	int previa_estado;    /* 0 pendiente, 1 lista, 2 no se hace, -1 no se puede leer */
	float previa_espera;  /* segundos hasta leerla */
	unsigned char *fondo; /* curvas de nivel ya pintadas (RGBA) */
	int fondo_w, fondo_h;
	/* Partidas guardadas: ee-play-partidas.c */
	char partidas[EE_GUARDADO_RUTA]; /* su carpeta, o "" si no se puede guardar */
	menu_guardada *guardadas;
	int n_guardadas, guardada, primera_guardada; /* la fila elegida y la primera que se ve */
	int guardando;        /* 1: la lista es para guardar, y su primera fila es una nueva */
	int guardadas_desde;  /* pantalla a la que vuelve */
	char nombre[48];      /* el que se esta escribiendo */
	int nombre_propuesto; /* 1: la primera letra lo sustituye */
	char carga_fichero[64], carga_nombre[96]; /* la que se esta cargando, o "" */
	int carga_desde;
	uint64_t huellas[3];  /* datos, otros datos y mapa de la partida; a 0 si faltan */
	/* En red */
	play_red red;
	menu_eleccion antes;  /* lo elegido antes de cambiar las opciones de la sala */
	int expulsa;          /* a quien, mientras se confirma */
	int primera_mision;   /* la primera fila que se ve de su lista */
	struct play_misiones *misiones; /* las campanas: ee-play-misiones.c */
	float auto_hora;      /* minuto de la partida del siguiente guardado automatico, en segundos */
} play_menu;

/* 1 si el motor trae el generador de mapas aleatorios. */
int menu_hay_generador(void);

/* Prepara el menu sobre `g`, que trae las opciones de la linea de ordenes, con los
 * juegos y mapas que hay en `ruta` (una carpeta con el juego, su Data o las dos). */
int menu_abre(play_menu *mn, play_game *g, const char *ruta, char *error, size_t n);
/* Lo mismo con un juego sin mapas y, despues, los de un .ssa o un .scn. */
void menu_prepara(play_menu *mn, play_game *g);
int menu_anade_juego(play_menu *mn, const char *datos);
int menu_anade_mapas(play_menu *mn, const char *archivo, int juego);
void menu_cierra(play_menu *mn);

void menu_compone(const play_menu *mn, int w, int h, menu_geo *geo);
const menu_control *menu_busca_control(const menu_geo *geo, int id);
/* 0 si todos los textos de la pantalla caben en su sitio. */
int menu_textos_caben(const play_menu *mn, int w, int h);
void menu_elige_mapa(play_menu *mn, int mapa);
/* Elige el primer escenario con ese texto en el nombre, sin mirar mayusculas. 0 si lo hay. */
int menu_busca_mapa(play_menu *mn, const char *texto);
/* Lee ya la ficha del mapa elegido, si falta. */
void menu_lee_previa(play_menu *mn);

/* Para ee-play-partidas.c. */
void menu_a_latin1(const char *utf8, char *destino, size_t n);
int menu_juego_elegido(const play_menu *mn);
const char *menu_nombre_elegido(const play_menu *mn);
int menu_abre_elegido(const play_menu *mn, ee_scn *escenario, char *error, size_t n);
/* Ruta del mapa dentro de la carpeta Data de su juego. */
int menu_ruta_mapa(const play_menu *mn, int mapa, char *ruta, size_t n);
/* Mapa y opciones elegidos, como los de una partida guardada; sin huellas. -1 si el mapa no esta
 * en la carpeta del juego. */
int menu_cabecera_elegida(const play_menu *mn, ee_guardado_cabecera *c);
/* Deja elegido lo mismo que en esa partida. -1 si no esta su mapa o su juego. */
int menu_elige_guardada(play_menu *mn, const ee_guardado_cabecera *c);
/* Abre el mapa elegido con las opciones de esa partida, en lugar de la que hubiera. */
int menu_monta_partida(play_menu *mn, ee_scn *escenario, const ee_guardado_cabecera *c,
		char *error, size_t n);
void menu_quita_partida(play_menu *mn);

/* Entrada, paso y dibujo. En MENU_JUEGO pasan la entrada a la partida. */
void menu_tecla(play_menu *mn, int tecla, int w, int h);
void menu_raton_pulsa(play_menu *mn, int boton, int mx, int my, int w, int h, int aditivo);
void menu_raton_mueve(play_menu *mn, int mx, int my, int w, int h);
void menu_raton_suelta(play_menu *mn, int boton, int mx, int my, int w, int h);
/* 1 si se esta escribiendo un texto: las letras, con sus mayusculas y acentos, van a menu_tecla. */
int menu_escribe(const play_menu *mn);
void menu_rueda(play_menu *mn, int arriba, int w, int h);
void menu_avanza(play_menu *mn, float dt);
void menu_pinta(play_menu *mn, ee_framebuffer *fb);

/* Capturas: va a una pantalla por su nombre, con `pasos` de partida, y la guarda. */
int menu_salta_a(play_menu *mn, const char *pantalla, unsigned long pasos);
int menu_captura(play_menu *mn, const char *png);

/* ee-play-pruebas.c: abre todos los mapas de la lista (--check --menu). */
int comprueba_lista_menu(play_menu *mn);

#endif /* EE_PLAY_MENU_H */
