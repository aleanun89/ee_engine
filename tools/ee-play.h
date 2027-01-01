/* SPDX-License-Identifier: GPL-3.0-only */
/* Interfaz interna de ee-play: tipos, constantes y funciones compartidas entre
 * sus ficheros. No la usa ninguna otra herramienta. */
#ifndef EE_PLAY_H
#define EE_PLAY_H

#include "ee/cem.h"
#include "ee/colores.h"
#include "ee/economy.h"
#include "ee/effects.h"
#include "ee/escenario.h"
#include "ee/graphics.h"
#include "ee/img.h"
#include "ee/ordenes.h"
#include "ee/red.h"
#include "ee/religion.h"
#include "ee/civ.h"
#include "ee/render.h"
#include "ee/scn.h"
#include "ee/skirmish.h"
#include "ee/sombras.h"
#include "ee/ssa.h"
#include "ee/techtree.h"
#include "ee/terrain.h"

#include "ee-play-terreno.h"

#include <stddef.h>
#include <stdint.h>

#define EE_PLAY_UNITS 8
#define EE_PLAY_TEAM 4
#define EE_PLAY_FOV 42.0f
#define EE_PLAY_PI 3.14159265f
#define EE_PLAY_RESOURCE_RADIUS 12
/* Lo que ocupa un recurso para el raton, en celdas: el medio ancho y el alto desde su
 * base. De cerca, 12 pixeles no llegan ni al tronco de un arbol. */
#define EE_PLAY_RECURSO_ANCHO 0.6f
#define EE_PLAY_RECURSO_ALTO 1.1f
/* La partida avanza siempre en pasos iguales, los mismos de las pruebas, vaya como vaya
 * el dibujo; entre paso y paso se interpola lo que se ve. */
#define EE_PLAY_PASO_MS 100
/* Divisor provisional de las tasas, sin calibrar contra una partida original. */
#define EE_PLAY_RATE_SCALE 1000.0f
/* Nodos con malla que se dibujan por modelo (los .cem traen varios bloques). */
#define EE_PLAY_MAX_NODES 16
/* Triangulos de modelo que se dibujan como mucho por fotograma; superado el
 * tope, lo que queda se dibuja con marcadores para no perder la interaccion. */
#define EE_PLAY_TRI_BUDGET 500000
#define EE_PLAY_TRI_GPU 8000000
/* Tope de instancias del bloque mundo que se guardan para dibujar. */
#define EE_PLAY_MAX_OBJECTS EE_SCN_MAX_OBJETOS
/* Tamano en pantalla (en pixeles) por debajo del cual no se dibuja el modelo. */
#define EE_PLAY_MIN_MODEL_PX 1.5f
/* Escala del Capitolio en celdas por unidad de modelo: su campo +232 de
 * dbobjects.dat (1,5) por EE_SK_CELDA_JUEGO. Es la que se usa para lo que no
 * trae la suya. */
#define EE_PLAY_MODEL_SCALE 1.0606602f

/* Distancia de la camara a su punto de mira, en celdas y la misma en todos los
 * mapas. Provisionales, elegidas mirando capturas: a tope cabe una base amurallada
 * con sus alrededores y un ciudadano mide unos 9 pixeles a 1100x760. */
#define EE_PLAY_DISTANCIA_MIN 4.0f
#define EE_PLAY_DISTANCIA_MAX 28.0f
#define EE_PLAY_DISTANCIA_INICIO 20.0f

/* Proporcion de las unidades frente a los edificios y el mapa: las unidades se
 * dibujan a la mitad de la escala del Capitolio (un ciudadano mide 0,52 celdas y el
 * Capitolio, 1,6 de ancho). Se puede cambiar con --escala-unidad. */
#define EE_PLAY_ESCALA_UNIDAD 0.5f

typedef struct {
	float x, y;
	float goal_x, goal_y;
	float hp;
	uint32_t object_id;
	int team;
	int selected;
	int gather_target;
} play_unit;

typedef struct {
	uint32_t object_id;
	uint32_t resource_type;
	float x, y;
	float initial;
	float remaining;
} play_resource;

/* Instancia del bloque mundo: fuente de recurso o decoracion. */
typedef struct {
	uint32_t object_id;
	float x, y;
	int resource; /* indice en play_game.resources, o -1 si es decoracion */
} play_object;

/* Modelo de un grafico de dbgraphics.dat, con sus nodos y texturas. */
typedef struct {
	ee_cem node[EE_PLAY_MAX_NODES];
	/* una textura por nodo y material; los nodos sin bloques de material
	 * legibles usan solo la primera */
	ee_image tex[EE_PLAY_MAX_NODES][EE_CEM_MAX_MATERIALS];
	int has_tex[EE_PLAY_MAX_NODES][EE_CEM_MAX_MATERIALS];
	int n_nodes;
	float min[3], max[3]; /* caja envolvente del conjunto de nodos */
	float radius;        /* radio de la caja, en unidades de modelo */
	float boca[3];       /* de donde sale su disparo, si con_boca */
	int con_boca;
	float giro[EE_PLAY_MAX_NODES]; /* grados por segundo de cada pieza; casi todas, 0 */
	int parcela;         /* 1: una granja, a ras de suelo */
	int banco;           /* 1: un banco de peces, que nadan y saltan */
	int por_origen;      /* 1: se coloca por su origen y no por el centro */
	int state;           /* 0 sin cargar, 1 listo, -1 no disponible */
} play_model;

/* La mision de campana en curso (ee-play-campana.h). */
typedef struct play_campana play_campana;

/* Camara y matrices del fotograma, para proyectar sin recalcularlas. */
typedef struct {
	ee_camera cam;
	ee_mat4 view, proj;
	int w, h;
	float focal_px;
} play_view;

typedef struct {
	ee_scn scenario;
	ee_scn_terrain terrain;
	ee_cem ground;
	play_terreno suelo; /* texturas y capas, de ee-play-terreno.c */
	play_unit units[EE_PLAY_UNITS];
	play_resource *resources;
	size_t n_resources;
	play_object *objects;
	size_t n_objects;
	struct play_zonas *zonas; /* `objects` por zonas, de ee-play-zonas.c */
	/* Modelos del mapa: un play_model por graphic_id, cargados la primera vez
	 * que se necesitan. */
	ee_ssa assets, also;
	int assets_open, also_open;
	ee_graphics_db graphics;
	int has_graphics;
	ee_epoch_graphics graficos_epoca; /* aspecto de los objetos en cada epoca */
	play_model *models;
	uint32_t n_models;
	/* piezas de muralla: tramo diagonal y poste (EE_MURO_*) por graphic_id */
	play_model *models_muro[2];
	float model_scale; /* celdas por unidad de modelo del Capitolio */
	float escala_unidad; /* factor de las unidades sobre model_scale */
	int use_models;
	unsigned n_models_ready, n_models_missing;
	unsigned long n_model_draws, n_model_tris;
	unsigned char *objeto_dibujado;  /* por instancia del mapa, en el fotograma */
	unsigned char *entidad_dibujada; /* por entidad de la escaramuza */
	float stock[7];
	float center_x, center_y, distance;
	int distancia_fija, centro_fijo;
	float distancia_pedida, centro_pedido_x, centro_pedido_y;
	float terrain_min_z, terrain_max_z;
	ee_image *miniaturas; /* por ID de objeto; sin pixeles si no la hay */
	uint32_t n_miniaturas;
	uint32_t *tec_miniatura; /* tecnologias con retrato, en orden */
	uint32_t n_tec_miniatura, primera_tec; /* cuantas, y donde empiezan en `miniaturas` */
	float rate_scale;
	int limite_unidades; /* 0: el que trae el motor */
	unsigned epoca_partida; /* epoca en la que empieza la escaramuza, desde 0, o EE_ESCENARIO_EPOCA */
	unsigned epoca_final;   /* cuantas epocas hay, contando desde la primera; 0, todas */
	int maravillas;         /* las que hay que tener en pie para ganar; 0, no se gana asi */
	int maravillas_minutos; /* y cuanto tiempo; 0, EE_SK_MARAVILLAS_MINUTOS */
	int reservas_por;       /* multiplica las reservas iniciales; 0 o 1, las normales */
	uint32_t reservas_fila; /* EE_RESERVAS_* del juego con las que se empieza, o 0 */
	int rival_inactivo;     /* 1: los rivales solo se defienden */
	int jugadores;          /* 0 son 2; con mas, empiezan donde diga ee_salidas */
	int bando[EE_SK_TEAMS]; /* 0, por libre */
	int bandos_a_mano;      /* 1: en un escenario se juega con esos, y no con sus alianzas */
	ee_escenario_reparto reparto; /* los jugadores del escenario; n es 0 si no los trae */
	int tipo[EE_SK_TEAMS];  /* EE_CARACTER_* de cada rival, tambien _AZAR */
	/* La civilizacion de cada uno: su nombre, "" si no lleva o EE_PLAY_CIV_AZAR; y, ya cargada,
	 * con la que juega. Las propias se buscan en civs_carpeta. */
	char civ[EE_SK_TEAMS][EE_CIV_NOMBRE_MAX + 1];
	const char *civs_carpeta;
	ee_civ civ_de[EE_SK_TEAMS];
	int con_civ[EE_SK_TEAMS];
	int alianzas_libres;    /* 1: se pueden cambiar durante la partida */
	unsigned avisos_vistos; /* cuantos avisos de las alianzas se han ensenado ya */
	uint32_t civ_azar;      /* con que se eligen las que van al azar */
	uint32_t giro;          /* semilla del mapa: reparte las salidas y los tipos al azar */
	ee_colores colores;     /* los de los jugadores, con mas de dos */
	int mejoras_modo;       /* EE_MEJORAS_* */
	unsigned reglas_extra;  /* EE_SK_REGLA_*: las que no son del juego original */
	unsigned paneles;       /* PANEL_*: los que se han abierto desde la ficha */
	int arma_barco, arma_hueco; /* el hueco para el que se elige arma: la entidad y su numero, mas 1 */
	int con_sombras, con_suavizado;
	int con_menu;           /* 1: la partida la lleva el menu */
	int width, height;
	int frame_limit;
	const char *shot;
	const char *assets_path;
	const char *also_path;
	ee_economy_db economy;
	int has_economy;
	ee_techtree_db techtree;
	int has_techtree;
	ee_religion_db religion;    /* ee-play-religion.c */
	int has_religion;
	ee_civ_db civs;             /* ee-play-civs.c */
	int has_civs;
	int use_terrain_textures;
	unsigned epoch, initial_epoch;
	int result;
	int escaramuza;
	uint32_t modo_construccion; /* edificio elegido para construir, o 0 */
	int modo_marcha; /* EE_SK_MODO_ATACA o _PATRULLA: el siguiente clic dice hasta donde */
	int modo_poblar; /* 1: el siguiente clic elige el edificio que se puebla */
	int modo_investigacion;     /* 1 si el panel de investigacion esta abierto */
	int modo_ejercito;          /* 1 si la vista del ejercito esta abierta */
	int ejercito_vista, ejercito_clase, ejercito_pagina; /* que ensena: EJ_* */
	int ejercito_clic;          /* donde fue el ultimo clic y cuando, para el doble */
	unsigned ejercito_ms;
	int investigacion_pagina;   /* pagina que se muestra del panel */
	int investigacion_grupo;    /* y su pestana, TEC_* */
	int tarjeta_pagina;         /* pagina de la tarjeta de ordenes */
	int raton_x, raton_y;       /* ultima posicion del raton, en pixeles */
	int raton_dentro;           /* 1 si el raton esta sobre la ventana */
	int traza_muro;             /* 1 mientras se arrastra para trazar una muralla */
	float muro_x, muro_y;       /* donde empezo el trazo */
	int raton_pulsado;          /* 1 con el boton izquierdo apretado */
	int arrastra_minimapa;      /* 1 si se arrastra la camara por el minimapa */
	/* Recuadro de seleccion: EE_PLAY_RECUADRO_*, donde empezo y si suma */
	int recuadro, recuadro_x, recuadro_y, recuadro_suma;
	unsigned reloj_ms;          /* tiempo de juego, para el doble clic */
	float borde_s;           /* segundos que lleva el raton en el borde */
	int tecla_ficha;         /* Alt pulsada */
	unsigned raton_ms;       /* reloj_ms cuando se movio el raton por ultima vez */
	int resto_ms;               /* tiempo que aun no llena un paso de EE_PLAY_PASO_MS */
	unsigned clic_ms;           /* cuando y sobre quien fue el ultimo clic */
	int clic_en;                /* entidad, o -1 */
	int recurso_en;             /* fuente del mapa elegida con un clic, o -1: recurso_elegido */
	int ajeno_en;               /* entidad de otro jugador elegida con un clic, o -1: ajeno_elegido */
	uint32_t ajeno_tipo;
	int parado_en;              /* ultimo ciudadano parado que se enseno, o -1 */
	int edificio_en;            /* ultimo edificio elegido en la tarjeta, o -1, y cuando */
	unsigned edificio_ms;
	unsigned rutas_cortadas;    /* las del comercio que ya se han avisado */
	unsigned golpes;            /* los propios que ya se han contado */
	int ataque_ms;              /* lo que queda de su marca en el minimapa */
	int maravilla_ms;           /* y de la ultima maravilla de la que se ha avisado, que esta ahi */
	float maravilla_x, maravilla_y;
	int alarma_ms;              /* lo que falta para poder avisar otra vez */
	char aviso[160];            /* ultimo aviso (latin-1) */
	int aviso_error;            /* 1 si dice por que no se pudo */
	int aviso_ms;               /* lo que le queda en pantalla */
	const char *teclas_captura; /* teclas que se pulsan antes de la captura */
	const char *capture;
	unsigned long capture_steps;
	int banco, banco_unidades; /* --banco: fotogramas que se miden; 0 no */
	const char *con_captura; /* --con */
	int arrastra_captura, arrastra_x, arrastra_y; /* --arrastra */
	int estallido_captura; /* decimas de segundo que lleva el hongo nuclear en la captura; 0, no hay */
	int seleccion_captura; /* entidad del equipo 0 que se selecciona al capturar */
	/* Partida en red (ee-play-red.c): el jugador de la pantalla es mi_equipo y los demas pueden ser
	 * personas. `en_red` se queda a 1 si se corta la conexion y se sigue contra el ordenador;
	 * `red` es NULL cuando no hay conexion. */
	uint32_t huella_turno; /* en que turno se apunta `huella_red`; 0, en ninguno (pruebas) */
	uint64_t huella_red;
	int en_red;
	ee_red *red;
	int color_red[EE_SK_TEAMS];                /* de la sala: cual de la paleta */
	char nombre_red[EE_SK_TEAMS][EE_RED_NOMBRE]; /* de las personas; latin-1 */
	char dip_nota[160]; /* lo que ha pasado con una orden de diplomacia, para su pantalla */
	/* Una mision de campana, con su guion: `mision` se pone antes de cargar la partida */
	int mision, dificultad;     /* 0 facil, 1 media y 2 dificil */
	const char *mision_archivo; /* el .ssa del que sale, por sus voces; o NULL */
	play_campana *campana;      /* NULL en las demas partidas */
	ee_sk_match skirmish;
} play_game;

/* El jugador que ve y manda esta pantalla: 0, salvo en red. */
extern int mi_equipo;
/* Todas las ordenes de la interfaz pasan por aqui. Sin red se hacen ya; en red se mandan, se haran
 * unas decimas despues y en `r` va lo que se espera de ellas. Devuelve r->hecha; `r` puede ser
 * NULL. */
int manda_orden(play_game *g, const ee_orden *o, ee_orden_resultado *r);
/* Pasa a la siguiente actitud, o con -1 a la anterior, a lo seleccionado. 0 si nadie puede. */
int cambia_actitud(play_game *g, int paso);
/* Las que solo llevan elegidos y `a`. Devuelve r->valor: casi siempre, cuantos van. */
int manda_a(play_game *g, int que, const int *sel, size_t n, int a);
/* Como le va al jugador de la pantalla: 0 en curso, 1 ha ganado, -1 ha perdido. */
int resultado_local(const play_game *g);

/* El nombre de "Al azar" en play_game.civ: ninguna civilizacion se puede llamar asi. */
#define EE_PLAY_CIV_AZAR "?"
/* ee-play-civs.c: las civilizaciones de los datos abiertos y la de cada jugador. */
void civs_carga(play_game *g);
void civs_elige(play_game *g);
/* Ensena g->aviso, que ya esta puesto. */
void muestra_aviso(play_game *g);
/* El aviso de con cual juega el jugador; nada si no lleva ninguna. */
void civs_anuncia(play_game *g);
void civs_suelta(play_game *g);

/* ------------------------------------------------------------- interfaz */

/* Ventana minima con HUD; por debajo solo se ve el mapa. */
#define EE_HUD_MIN_ANCHO 640
#define EE_HUD_MIN_ALTO 480

/* Como ocupa la pantalla la ventana del juego. Sin bordes tapa el escritorio pero deja salir
 * el raton; la completa lo retiene. Ninguna cambia la resolucion del monitor. */
enum { PANTALLA_VENTANA = 0, PANTALLA_SIN_BORDES, PANTALLA_COMPLETA, PANTALLAS };
int pantalla_modo(void);
void pantalla_pide(int modo);
/* Cuando salen las fichas de unidades y casillas: con Alt pulsada, al parar el raton o nunca. */
enum { FICHAS_CON_ALT = 0, FICHAS_SIEMPRE, FICHAS_NUNCA, FICHAS_MODOS };
int fichas_modo(void);
void fichas_pide(int modo);
/* Si con el modo elegido y la tecla toca ensenar la ficha. */
int fichas_visibles(const play_game *g);
/* La camara se mueve al llevar el raton al borde de la pantalla: nada o a que velocidad. */
enum { BORDES_NO = 0, BORDES_LENTO, BORDES_NORMAL, BORDES_RAPIDO, BORDES_MODOS };
int bordes_modo(void);
void bordes_pide(int modo);
void bordes_camara(play_game *g, float dt, int w, int h);
void bordes_fuera(play_game *g, float dt, int mx, int my, int w, int h);
#define EE_HUD_INV_FILAS 9 /* tecnologias por pagina (teclas 1-9) */
#define HUD_ACENTO 0xf5b84bu /* color de acento: seleccion, avance y elegido */

/* Casillas de la interfaz: 0..n-1 son unidades; estas, lo demas. */
#define EE_PLAY_CASILLA_EPOCA (-2)
#define EE_PLAY_CASILLA_INVESTIGA (-3)
#define EE_PLAY_CASILLA_PAGINA (-4) /* pasa la pagina de la tarjeta */
#define EE_PLAY_CASILLA_SIGUIENTE (-5) /* selecciona el siguiente edificio del mismo tipo */
/* Ordenes de los barcos seleccionados: que traiga ese recurso (menos EE_RESOURCE_*) y dejar
 * en tierra a los que lleva. */
#define EE_PLAY_CASILLA_TRAE (-20)
#define EE_PLAY_CASILLA_BAJA (-30)
/* Poderes de civilizacion (ee-play-poderes.h): el mercado y el sabotaje, el fanatismo y convertir
 * con los cruzados. */
#define EE_PLAY_CASILLA_PODER (-31) /* hasta -39 */
#define EE_PLAY_CASILLA_FANATISMO (-29)
#define EE_PLAY_CASILLA_CONVIERTE (-28)
/* Lo que lanzan los profetas y los robots seleccionados: esta menos EE_CAL_*; la que sigue a
 * la ultima, hacer estallar a las Furias. */
#define EE_PLAY_CASILLA_CALAMIDAD (-41) /* hasta -57 */
/* Sin un edificio que entrene seleccionado, los tipos que tiene el jugador: esta menos su
 * indice en la pagina. */
#define EE_PLAY_CASILLA_ELIGE (-80)
#define EE_PLAY_ORDENES 8            /* las que caben a la vez */
#define EE_PLAY_POR_PAGINA 10        /* unidades o edificios por pagina de la tarjeta */
/* casilla de edificio: EE_PLAY_CASILLA_EDIFICIO menos su indice */
#define EE_PLAY_CASILLA_EDIFICIO (-100)

/* Estado de una casilla, para dibujarla y para explicar por que no se puede. */
enum {
	EE_PLAY_ORDEN_LISTA = 0,
	EE_PLAY_ORDEN_SIN_RECURSOS,
	EE_PLAY_ORDEN_ESPERA,   /* cola llena o tope de poblacion */
	EE_PLAY_ORDEN_BLOQUEADA /* epoca, tecnologia o edificio que falta */
};

/* Botones del raton y teclas sin letra (los numeros son los de SDL). */
#define EE_PLAY_BOTON_IZQUIERDO 1
#define EE_PLAY_BOTON_DERECHO 3
#define EE_PLAY_TECLA_ESC 27
#define EE_PLAY_TECLA_REPAG 256
#define EE_PLAY_TECLA_AVPAG 257

#define EE_PLAY_TECLA_TAB 9
#define EE_PLAY_TECLA_INTRO 13
#define EE_PLAY_TECLA_ARRIBA 258
#define EE_PLAY_TECLA_ABAJO 259
#define EE_PLAY_TECLA_IZQUIERDA 260
#define EE_PLAY_TECLA_DERECHA 261
#define EE_PLAY_TECLA_INICIO 262
#define EE_PLAY_TECLA_FIN 263
#define EE_PLAY_TECLA_F5 264
#define EE_PLAY_TECLA_F9 265
#define EE_PLAY_TECLA_F6 266
#define EE_PLAY_TECLA_F7 267
#define EE_PLAY_TECLA_F4 268
#define EE_PLAY_TECLA_F1 269
#define EE_PLAY_TECLA_BORRA 8 /* el codigo que le da SDL */
#define EE_PLAY_TECLA_SUPR 127 /* el codigo que le da SDL */
/* Se suma a la tecla si va con Ctrl. */
#define EE_PLAY_CON_CTRL 0x1000
/* Teclas que se pueden tener apretadas al pulsar el raton (`aditivo`). */
#define EE_PLAY_RATON_MAYUS 1
#define EE_PLAY_RATON_CTRL 2
/* Modo del siguiente clic, junto a los EE_SK_MODO_* de play_game.modo_marcha: el punto de
 * reunion de una clase de aviones (se suma EE_SK_AIRE_*) o el de los cazas elegidos. */
#define EE_PLAY_MODO_AIRE 160
#define EE_PLAY_MODO_CAZAS (EE_PLAY_MODO_AIRE + EE_SK_AIRE_CLASES)
#define EE_PLAY_MODO_REUNION (EE_PLAY_MODO_CAZAS + 1) /* el de los edificios elegidos */

#define EE_PLAY_TIPO_ESPACIO 79 /* tipo de terreno del espacio, en su byte bajo */
#define EE_PLAY_ORILLA 0.01f    /* por debajo de esa altura (en negativo) hay agua */

#define EE_PLAY_AVISO_MS 3000 /* lo que dura un aviso en pantalla */
#define EE_PLAY_ALARMA_MS 12000 /* de un aviso de ataque al siguiente */
#define EE_PLAY_ATAQUE_MS 3000  /* lo que se marca el ultimo golpe en el minimapa */
#define EE_PLAY_DOBLE_CLIC_MS 400 /* entre los dos clics, como mucho */
#define EE_PLAY_ARRASTRE 6        /* pixeles que hay que mover para abrir el recuadro */

enum {
	EE_PLAY_RECUADRO_NO = 0,
	EE_PLAY_RECUADRO_APRETADO, /* boton apretado en el mundo, sin arrastrar aun */
	EE_PLAY_RECUADRO_ABIERTO
};

typedef struct {
	int x, y, w, h;
} hud_zona;

/* Geometria del HUD para un tamano de ventana, en pixeles. */
typedef struct {
	int escala; /* tanto por ciento sobre las medidas de 800x600 */
	int margen;
	hud_zona recursos, epoca, boton_investiga;
	hud_zona seleccion, tarjeta;
	hud_zona minimapa, mapa; /* el panel y el mapa que lleva dentro */
	hud_zona avisos;
	hud_zona investigacion, cerrar;
	int cabecera_investigacion, fila_investigacion;
	int ranura, paso, ranuras_y, unidades_x, edificios_x;
	int n_unidades, n_edificios; /* las de la pagina que se ve */
	int n_elige;                 /* tipos de edificio que entrenan, sin ninguno elegido */
	int n_ordenes, orden[EE_PLAY_ORDENES]; /* de barcos, profetas o robots, no unidades */
	int primer_edificio;         /* cuantos hay en las paginas anteriores */
	int pagina, paginas;
	hud_zona boton_pagina;       /* vacia si hay una sola pagina */
	hud_zona boton_siguiente;    /* vacia si no hay otro edificio del mismo tipo */
	int columnas_unidades, columnas_edificios;
	/* todo el panel de lo elegido: `seleccion` y, si la hay, la franja de ordenes de encima */
	hud_zona ficha;
	hud_zona tropa;              /* franja con las ordenes de marcha; vacia sin unidades elegidas */
	/* en esa misma franja, con edificios que entrenan: poner y quitar el punto de reunion */
	hud_zona boton_reunion, boton_sin_reunion;
	int con_reunion;             /* 1 si alguno lo tiene */
	/* los iconos de la ficha que abren y cierran los dos siguientes; vacios si no los tiene */
	hud_zona boton_hangar, boton_armas;
	int hangar_dentro;           /* aviones guardados */
	hud_zona hangar;             /* una miniatura por avion de la base elegida; o vacia */
	int hangar_base;
	hud_zona armas;              /* las del portaaviones elegido; vacia si no hay */
	int armas_barco, armas_hueco; /* la entidad, y el hueco que se esta llenando o -1 */
} hud_geo;

/* ee-play.c: carga, camara, simulacion, dibujo de la escena y ordenes */
void prepara_escaramuza(play_game *g, int con_escenario);
int carga_economia(const char *path, ee_economy_db *db, char *error, size_t n_error);
/* Lee un .scn suelto (`b` NULL) o la entrada `b` del .ssa `a`. -1 y el motivo en
 * `error` si no se puede. */
int lee_escenario(const char *a, const char *b, ee_scn *escenario, char *error, size_t n_error);
/* Prepara la partida sobre un escenario ya leido o generado, con las opciones que
 * trae `g`; lo demas de `g` tiene que estar a cero. Se queda con `escenario` siempre.
 * Con -1, el motivo queda en `error` y hay que llamar a cierra_partida. */
int carga_partida(play_game *g, ee_scn *escenario, const char *nombre, char *error, size_t n_error);
/* Libera todo lo de la partida. `g` no se puede reutilizar sin ponerlo a cero. */
void cierra_partida(play_game *g);
void camara_inicial(play_game *g);
/* ee-play-terreno.c */
int construye_terreno(play_game *g);
int prepara_terreno_texturas(play_game *g);
void libera_terreno_texturas(play_game *g);
void pinta_terreno(play_game *g, ee_framebuffer *fb, const ee_camera *cam);

/* ee-play-zonas.c */
typedef struct play_zonas play_zonas;
void zonas_prepara(play_game *g);
void zonas_libera(play_game *g);
/* El mayor radio de los modelos de los objetos del mapa; carga los que falten. */
float zonas_radio(play_game *g);
/* Marca los objetos de las zonas que pueden verse o, con `s`, dar sombra. */
void zonas_marca(const play_game *g, const play_view *v, const ee_sombras *s, float radio);
/* El primero marcado desde `i`, o n_objects. */
size_t zonas_sigue(const play_game *g, size_t i);

/* ee-play-escena.c */
void pinta_escena(play_game *g, ee_framebuffer *fb, const play_view *v);
void pinta_objetos_modelos(play_game *g, ee_framebuffer *fb, const play_view *v);
int recurso_agotado(const play_game *g, int indice);
int tramo_sin_empezar(const ee_sk_entity *e);
void rellena_cuadrilatero(ee_framebuffer *fb, const int *vx, const int *vy,
		uint32_t color, int alfa);

float altura_xy(const ee_scn_terrain *t, float x, float y);
void reinicia(play_game *g);
void vista_de_camara(const ee_camera *cam, play_view *v, int w, int h);
void proyecta_xy(const play_game *g, float x, float y, float z, int w, int h,
		int *sx, int *sy);
void proyecta(const play_game *g, const play_unit *u, int w, int h, int *sx, int *sy);
int recurso_cercano(const play_game *g, int mx, int my, int w, int h);
int recurso_bajo_raton(const play_game *g, int w, int h);
int recurso_elegido(const play_game *g);
int ajeno_elegido(const play_game *g);
int desproyecta_terreno(const play_game *g, int mx, int my, int w, int h,
		float *x, float *y);
int punto_en_plano(const play_game *g, int mx, int my, int w, int h, float *x, float *y);
void ordena_movimiento(play_game *g, int mx, int my, int w, int h);
int selecciona(play_game *g, int mx, int my, int w, int h, int aditivo);
void recolecta(play_game *g, play_unit *u, float dt);
void actualiza(play_game *g, float dt);
void pixel(ee_framebuffer *fb, int x, int y, unsigned char r, unsigned char g, unsigned char b);
void disco(ee_framebuffer *fb, int cx, int cy, int radius,
		unsigned char r, unsigned char g, unsigned char b);
void proyecta_entidad(const play_game *g, const ee_sk_entity *e, int w, int h,
		int *sx, int *sy);
void accion_investigacion(play_game *g, uint32_t tech_id, char *aviso, size_t n_aviso);
int estado_casilla(const play_game *g, int casilla, char *motivo, size_t n);
int accion_casilla(play_game *g, int casilla, char *aviso, size_t n_aviso);
void coloca_obra(play_game *g, float x, float y, char *aviso, size_t n_aviso);
int motivo_sitio(const play_game *g, int w, int h, char *buf, size_t n);
int texto_muralla(const play_game *g, int w, int h, char *buf, size_t n);
extern const char hud_tecla_edificio[];
int hud_tecla_en_minuscula(int tecla);
void render_escaramuza(play_game *g, ee_framebuffer *fb);
void pinta_fotograma(play_game *g, ee_framebuffer *fb);
int selecciona_escaramuza(play_game *g, int mx, int my, int w, int h, int aditivo);
/* Selecciona las unidades propias de ese rectangulo de la pantalla, con las esquinas en
 * cualquier orden. Si hay soldados, los ciudadanos se quedan fuera. Devuelve cuantas. */
int selecciona_recuadro(play_game *g, int x0, int y0, int x1, int y1, int w, int h, int aditivo);
/* Anade todas las del mismo tipo que se ven en pantalla. Devuelve cuantas hay. */
int selecciona_iguales(play_game *g, int cual, int w, int h);
void ordena_escaramuza(play_game *g, int mx, int my, int w, int h);
void raton_pulsa(play_game *g, int boton, int mx, int my, int w, int h, int aditivo);
void raton_mueve(play_game *g, int mx, int my, int w, int h);
void raton_suelta(play_game *g, int boton, int mx, int my, int w, int h);
int pulsa_tecla(play_game *g, int tecla);
/* Acerca (factor < 1) o aleja la camara sin pasar de sus topes. Si la distancia ya
 * estaba fuera, por --distancia, solo puede volver hacia ellos. */
void zoom_camara(play_game *g, float factor);
/* Desplaza la camara sin que su centro salga del mapa. */
void desplaza_camara(play_game *g, float dx, float dy);
/* Mueve o acerca la camara; 0 si la tecla no es de la camara. */
int tecla_camara(play_game *g, int tecla);
void rueda_camara(play_game *g, int acerca);
void avanza_escaramuza(play_game *g, float dt);
/* Escribe lo devuelto detras de `que`: "Cancelado: Casa (+30 madera)". */
void avisa_devuelto(play_game *g, const char *que, const float *devuelto);
/* Anillo sobre el relieve; con `min_px`, crece para que se vea de lejos. */
void aro_terreno(const play_game *g, ee_framebuffer *fb, float x, float y, float radio,
		int min_px, int grosor, uint32_t color, int alfa);
int escribe_png(const ee_framebuffer *fb, const char *path);

/* ee-play-modelos.c: modelos .cem del mapa y de las unidades */
int busca_entrada(const play_game *g, const char *ruta, int *archivo);
ee_ssa *archivo_de(play_game *g, int archivo);
int busca_textura(const play_game *g, const char *nombre, int *archivo);
int carga_textura_entrada(ee_ssa *a, int idx, int frame, ee_image *img);
play_model *modelo_de(play_game *g, uint32_t object_id);
play_model *modelo_entidad(play_game *g, const ee_sk_entity *e);
void libera_modelos(play_game *g);
int prepara_modelos(play_game *g);
float escala_modelo(const play_game *g, uint32_t object_id, int estatico);
int encuadra(const play_view *v, float x, float y, float z, float radio,
		float *radio_px);
int dibuja_modelo(const play_game *g, ee_framebuffer *fb, const play_view *v,
		const play_model *pm, float x, float y, float radio_px, int equipo,
		int fotograma, float dir_x, float dir_y, float escala);
int dibuja_modelo_unidad(play_game *g, ee_framebuffer *fb, const play_view *v,
		const play_unit *u);
int fotograma_entidad(play_game *g, const ee_sk_entity *e, size_t indice);
int dibuja_modelo_entidad(play_game *g, ee_framebuffer *fb, const play_view *v,
		const ee_sk_entity *e, size_t indice);

/* ee-play-mar.c: ordenes de los transportes y los mercantes */
int hud_lista_ordenes(const play_game *g, int casillas[EE_PLAY_ORDENES]);
char tecla_de_orden(int casilla);
int elige_aviones_de_a_bordo(play_game *g);
/* Un clic en la casilla de los aviones de esa clase de la base: los saca del hangar, de uno en
 * uno con `uno`, o espera el clic que dira su punto de reunion. */
void hangar_saca(play_game *g, int base, int clase, int uno);
/* Los paneles que se abren y se cierran con un icono de la ficha; empiezan cerrados. */
enum { PANEL_HANGAR = 1, PANEL_ARMAS = 2 };
int paneles_pulsa(play_game *g, int mx, int my, int w, int h); /* 1 si el clic era para eso */
/* Sitio de la miniatura del avion que ocupa ese puesto de la base, y el avion que hay ahi o -1. */
int hud_zona_avion(const hud_geo *geo, int puesto, hud_zona *z);
/* El clic en una: el que esta dentro sale, y el derecho lo elige a el. 1 si era para eso. */
int hangar_pulsa(play_game *g, int derecho, int mx, int my, int w, int h);
void hangar_pide_reunion(play_game *g, int clase);
/* 1 si es un modo de EE_PLAY_MODO_AIRE. Y el clic que lo termina: `encima` es la entidad propia
 * que hay alli, o -1; en la propia base, lo quita. */
int hangar_modo(int modo);
/* Pide el punto de reunion de los cazas elegidos. 0 si no hay ninguno. */
int cazas_piden_reunion(play_game *g);
void hangar_reune(play_game *g, int modo, float x, float y, int encima);
extern const char *const hangar_clase[EE_SK_AIRE_CLASES];
extern const uint32_t hangar_color[EE_SK_AIRE_CLASES];
int orden_de_tecla(const play_game *g, int tecla);
int orden_elegida(const play_game *g, int casilla);
int estado_orden(const play_game *g, int casilla, char *motivo, size_t n);
void ayuda_orden(const play_game *g, int casilla, char *titulo, size_t n_titulo, char lineas[2][160]);
int accion_orden(play_game *g, int casilla, char *aviso, size_t n_aviso);
int clic_teletransporte(play_game *g, float x, float y);
int clic_en_barcos(play_game *g, const int *sel, size_t n, int cual);
size_t desembarcan_los_cargados(play_game *g, int *sel, size_t n, float x, float y, int modo);
int texto_barco(const ee_sk_match *m, const ee_sk_entity *e, char *buf, size_t n);
int lineas_barco(const ee_sk_match *m, const ee_sk_entity *e, char lineas[2][160]);
int vigila_rutas(play_game *g);
void avisa_ruta(play_game *g, const int *sel, size_t n, const ee_orden_resultado *r);

/* ee-play-miniaturas.c: retratos de unidades y edificios */
void prepara_miniaturas(play_game *g);
uint32_t miniatura_tecnologia(const play_game *g, uint32_t tech_id); /* para miniatura_de */
void libera_miniaturas(play_game *g);
/* El del objeto, o NULL si no tiene. */
const ee_image *miniatura_de(const play_game *g, uint32_t object_id);

/* ee-play-hud.c: tipografia, iconos, paneles y geometria de la interfaz */
extern const float hud_anillo[16][2];
extern const char *const hud_recurso[7];
void hud_rect(ee_framebuffer *fb, int x, int y, int w, int h, uint32_t color, int alfa);
void hud_aro(ee_framebuffer *fb, const int *x, const int *y, int grosor, uint32_t color,
		int alfa);
void hud_barra_mundo(ee_framebuffer *fb, int cx, int y, int w, float parte, float total,
		int obra);
void nombre_ascii(const char *origen, char *destino, size_t n);
const char *hud_etiqueta(const char *nombre);
const char *hud_nombre_objeto(const ee_sk_match *m, uint32_t id);
const char *texto_estado_tech(int estado);
/* Lo que entrena el edificio elegido; nada si no hay ninguno. */
size_t hud_lista_unidades(const play_game *g, uint32_t *ids, size_t max);
/* Tipos de edificio del jugador que entrenan algo ahora, de todas las paginas. */
size_t hud_lista_elige(const play_game *g, uint32_t *ids, size_t max);
/* El de la casilla EE_PLAY_CASILLA_ELIGE menos `k`, o 0. */
uint32_t hud_tipo_elige(const play_game *g, int k);
/* Edificio propio terminado que manda en la tarjeta, o -1. */
int hud_edificio(const play_game *g);
/* De los edificios elegidos, el que se queda con el siguiente encargo de esa unidad, o -1 si
 * ninguno puede. */
int hud_quien_entrena(const play_game *g, uint32_t id);
/* Y aquel al que se le quita el ultimo: el que tiene mas trabajo de los que la tienen
 * encargada. Con 0, cualquier unidad. */
int hud_quien_cancela(const play_game *g, uint32_t id);
/* Encargo que se ve bajo el raton en el panel de seleccion, y de que edificio es; o -1. */
int hud_encargo(const play_game *g, int mx, int my, int w, int h, int *edificio);
/* Estadistica (EE_MEJORA_*) que hay bajo el raton en ese panel, y de que unidad; o -1. */
int hud_mejora(const play_game *g, int mx, int my, int w, int h, int *quien);
/* Clase de avion (EE_SK_AIRE_*) de la casilla del hangar que hay bajo el raton, y de que base;
 * o -1. */
/* Las armas del portaaviones: los huecos son 0..EE_SK_HUECOS - 1 y, detras, las que se ofrecen
 * para el que se esta llenando. */
/* Las ordenes de marcha de las unidades elegidas, en la franja de su ficha: avanzar, patrullar,
 * escoltar y explorar. */
enum { TROPA_AVANZA, TROPA_PATRULLA, TROPA_ESCOLTA, TROPA_EXPLORA, TROPA_BOTONES };
int hud_zona_tropa(const hud_geo *geo, int cual, hud_zona *z);
int tropa_pulsa(play_game *g, int mx, int my, int w, int h); /* 1 si el clic era para eso */
/* La da, o pide el clic que le falta: es lo que hacen el boton y la tecla. */
void tropa_manda(play_game *g, int cual);
/* Los botones del punto de reunion de los edificios elegidos. 1 si el clic era para eso. */
int reunion_pulsa(play_game *g, int mx, int my, int w, int h);
void reunion_quita(play_game *g);
int hud_zona_arma(const hud_geo *geo, int cual, hud_zona *z);
/* El clic en ellas; con `quita`, el derecho. 1 si era para eso. */
int armas_pulsa(play_game *g, int quita, int mx, int my, int w, int h);
int hud_hangar(const play_game *g, int mx, int my, int w, int h, int *base);
/* Actitud de lo seleccionado, EE_SK_AGRESIVO...; -1 si nadie puede tenerla y EE_SK_ACTITUDES si
 * las hay distintas. */
int hud_actitud(const play_game *g);
extern const char *const hud_nombre_actitud[EE_SK_ACTITUDES + 1];
/* La casilla que la cambia, en el panel de la seleccion. 0 si no sale. */
int hud_zona_actitud(const play_game *g, int w, int h, hud_zona *z);
/* Un clic ahi: la mejora o, con `cancela`, deja la que esta en marcha. Escribe el aviso.
 * Devuelve 0 si no es una de esas casillas. */
int hud_pulsa_mejora(play_game *g, int cancela, int mx, int my, int w, int h);
/* Las de la pagina que se ve, en el orden de sus teclas: caben EE_PLAY_POR_PAGINA. */
size_t hud_unidades_pagina(const play_game *g, uint32_t *ids);
/* Edificios de la tarjeta, de todas las paginas: `ids` es de EE_SK_ROSTER_MAX. */
size_t hud_lista_edificios(const play_game *g, uint32_t *ids);
/* Tecnologias que ensena el panel: las de esta epoca y, detras, las que vendran. */
size_t hud_lista_investigacion(const play_game *g, uint32_t *ids, size_t max);
/* ee-play-tecnologias.c: las pestanas del panel de investigacion y lo que dice cada fila. */
enum { TEC_TODAS, TEC_ECONOMIA, TEC_CIUDAD, TEC_TIERRA, TEC_MAR, TEC_AIRE, TEC_GRUPOS };
extern const char *const tec_grupo_nombre[TEC_GRUPOS];
void tec_nombre(const ee_sk_match *m, uint32_t tech_id, char *buf, size_t n);
/* A quien sustituye la que cambia unas unidades por otras. 0 si no es de esas. */
int tec_texto_cambio(const ee_sk_match *m, uint32_t tech_id, char *buf, size_t n);
/* Las del grupo sin investigar: delante las que se pueden pedir y al final las de otra epoca.
 * En `listas`, si no es NULL, cuantas se pueden pedir en cada grupo. */
size_t tec_lista(const play_game *g, int grupo, uint32_t *ids, size_t max, int *listas);
/* El estado en pocas palabras, y que le falta. */
void tec_falta(const play_game *g, uint32_t tech_id, int estado, char *buf, size_t n);
#define EE_HUD_OFERTAS 256
/* Cuantos hay a la vista de ese grupo (Ctrl+cifra), y su centro si `x` no es NULL. Con alguien, la
 * cifra es del grupo aunque haya un edificio elegido. */
int cuantos_del_grupo(const play_game *g, int grupo, float *x, float *y);
/* 1 si hay seleccionado un edificio propio que entrena algo de lo que se ofrece: las
 * cifras sin grupo son entonces de la tarjeta. */
int hud_entrena(const play_game *g);
/* 1 si hay algun ciudadano propio seleccionado: la tarjeta ofrece edificios. */
int hud_construye(const play_game *g);
int hud_geometria(const play_game *g, int w, int h, hud_geo *geo);
int hud_dentro(const hud_zona *z, int x, int y);
int hud_zona_casilla(const hud_geo *geo, int casilla, hud_zona *z);
int hud_casilla_orden(const play_game *g, int mx, int my, int w, int h);
int hud_bloquea_raton(const play_game *g, int mx, int my, int w, int h);
/* Ciudadanos propios sin ordenes. */
int hud_parados(const play_game *g);
int hud_punto_minimapa(const play_game *g, int mx, int my, int w, int h, float *x, float *y);
int hud_ficha(const play_game *g, int w, int h, hud_zona *f);
/* Lo que recibiria el clic donde esta el raton, o -1 (ee-play.c). */
int entidad_bajo_raton(const play_game *g, int w, int h);
uint32_t hud_fila_investigacion(const play_game *g, int fila);
/* Que pieza del panel de investigacion hay en ese punto y, en `cual`, su numero. */
enum { INV_NADA, INV_FONDO, INV_CERRAR, INV_FILA, INV_GRUPO, INV_COLA, INV_PAGINA };
int hud_pieza_investigacion(const play_game *g, int mx, int my, int w, int h, int *cual);
int hud_investigacion_paginas(const play_game *g);
int hud_punto_investigacion(const play_game *g, int mx, int my, int w, int h,
		uint32_t *tech_id, int *cerrar);
void hud_escaramuza(const play_game *g, ee_framebuffer *fb);
void hud_libera(void);

void hud_barra_color(ee_framebuffer *fb, int cx, int y, int w, float parte, float total,
		uint32_t color);

/* ee-play-pruebas.c: comprobaciones sin ventana (--check) */
/* Camara desde la que se ve el mapa entero: las comprobaciones pinchan en cualquier
 * sitio. Respeta --centro y --distancia. */
void camara_general(play_game *g);
size_t cuenta_equipo(const ee_sk_match *m, int team, int soldados);
/* 0xRRGGBB del jugador: azul y rojo con dos, y los del juego con mas. */
uint32_t color_de_equipo(const play_game *g, int team);
/* 1 si la partida la juegan los del escenario, con el nombre y el color que les da. */
int jugadores_del_mapa(const play_game *g);
/* "Prusianos" o, si no tiene nombre, "Jugador 3"; en latin-1. */
void nombre_de_jugador(const play_game *g, int team, char *destino, size_t n);
/* Los de los modelos (ee-play-modelos.c), al preparar la partida. */
void modelos_colores(const play_game *g);
int comprueba_objetos_escenario(play_game *g);
/* ee-play-pruebas-mar.c */
int comprueba_mar(play_game *g);
int comprueba_espacio(play_game *g);
int comprueba_maravillas(play_game *g);
/* ee-play-pruebas-colas.c: la cola de cada edificio, y como se maneja */
int comprueba_colas(play_game *g);
int comprueba_colas_con_raton(play_game *g);
/* ee-play-pruebas-mejoras.c: los puntos de cada familia, y las casillas del panel */
int comprueba_mejoras(play_game *g);
int comprueba_mejoras_con_raton(play_game *g);
int simula_partida(play_game *g, unsigned long pasos);
int comprueba_escaramuza(play_game *g);
int comprueba_economia(const ee_economy_db *db);
void imprime_reglas_economia(const ee_economy_db *db);
int comprueba_recoleccion(const ee_economy_db *db, float rate_scale);
int comprueba_raton_escaramuza(play_game *g);
int comprueba_interfaz(play_game *g);
int comprueba_controles(play_game *g);
int comprueba_dibujo_escaramuza(play_game *g);
int comprueba_simulacion(play_game *g);
int comprueba_modelo_ciudadano(play_game *g);
int comprueba_modelos_mundo(play_game *g);
int comprueba_aspecto_epocas(play_game *g);
/* Menu con el escenario del argumento y, si `b` sale de un .ssa, tambien con otro. */
int comprueba_menu(const play_game *g, const char *a, const char *b);

#endif /* EE_PLAY_H */
