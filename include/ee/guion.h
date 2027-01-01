/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: guion de los escenarios.
 *
 * El segundo bloque comprimido de un .scn es su guion: disparadores con sus condiciones y
 * efectos, los objetos y las zonas que citan, y los textos de la mision. Este modulo solo lo
 * lee; quien lo ejecuta es src/skirmish-guion.c. El formato esta medido en los 63 escenarios de
 * las ocho campanas (docs/FORMATOS.md) y los nombres de cada valor salen de las cadenas del
 * juego y del manual de su editor (docs/CAMPANAS.md).
 */
#ifndef EE_GUION_H
#define EE_GUION_H

#include "ee/scn.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Topes de lectura: lo medido queda muy por debajo. */
#define EE_GUION_LISTA_MAX 8192u
#define EE_GUION_TEXTO_MAX 65536u

/* Union de una condicion o un efecto con el siguiente. */
enum { EE_GUION_FIN = 0, EE_GUION_Y = 1, EE_GUION_O = 2 };

/* Seleccion de jugador. */
enum {
	EE_GJ_MUNDO = 0,
	EE_GJ_ALGUN_HUMANO,
	EE_GJ_ALGUNA_MAQUINA,
	EE_GJ_TODOS_HUMANOS,
	EE_GJ_TODAS_MAQUINAS,
	EE_GJ_CUALQUIERA,
	EE_GJ_CUALQUIERA_SIN_MUNDO,
	EE_GJ_JUGADOR_1 /* y los demas, seguidos */
};

typedef struct {
	int negada;
	uint32_t union_;
	uint32_t condicion; /* desde 1; 0: siempre cierto */
} ee_guion_enlace_c;

typedef struct {
	uint32_t retardo; /* segundos desde el disparo */
	uint32_t union_;
	uint32_t efecto; /* desde 1; 0: no hace nada */
} ee_guion_enlace_e;

typedef struct {
	char *nombre, *descripcion;
	int encendido, bucle, disparado, en_cinematica;
	uint32_t segundos_cierta; /* cuanto ha de llevar cierta la condicion */
	uint32_t acumulado;
	uint32_t id;
	uint32_t n_condiciones, n_efectos;
	ee_guion_enlace_c *condiciones;
	ee_guion_enlace_e *efectos;
} ee_guion_disparador;

/* Tipos de condicion. */
enum {
	EE_GC_SIEMPRE = 0,
	EE_GC_OBJETO,
	EE_GC_JUGADOR,
	EE_GC_TECNOLOGIA,
	EE_GC_DISPARADOR,
	EE_GC_DIPLOMACIA,
	EE_GC_PARTIDA,
	EE_GC_CHARLA,
	EE_GC_TIPOS
};

/* Comparaciones. */
enum { EE_G_MENOR = 0, EE_G_MENOR_IGUAL, EE_G_IGUAL, EE_G_MAYOR_IGUAL, EE_G_MAYOR };

/* Atributos de jugador. Del 21 al 30, cada recurso enviado y recibido. */
enum {
	EE_GA_ALGUN_RECURSO = 0, EE_GA_TODOS_RECURSOS, EE_GA_PIEDRA, EE_GA_ORO, EE_GA_MADERA,
	EE_GA_COMIDA, EE_GA_HIERRO, EE_GA_POBLACION, EE_GA_TOPE_POBLACION, EE_GA_UNIDADES,
	EE_GA_DIFICULTAD, EE_GA_VARIABLE_0, EE_GA_VARIABLE_9 = 20,
	EE_GA_TRIBUTO_POR_RECURSO, /* comida, madera, piedra, oro y hierro, enviado y recibido */
	EE_GA_EDIFICIOS_PERDIDOS = 31, EE_GA_EDIFICIOS_ARRASADOS, EE_GA_BAJAS, EE_GA_UNIDADES_PERDIDAS,
	EE_GA_CONVERSIONES, EE_GA_CALAMIDADES, EE_GA_COMIDA_RECOGIDA, EE_GA_MADERA_RECOGIDA,
	EE_GA_ORO_RECOGIDO, EE_GA_PIEDRA_RECOGIDA, EE_GA_HIERRO_RECOGIDO, EE_GA_EPOCA,
	EE_GA_EJERCITO, EE_GA_CIUDADANOS, EE_GA_HEROES, EE_GA_MARAVILLAS, EE_GA_TRIBUTO_ENVIADO,
	EE_GA_TRIBUTO_RECIBIDO, EE_GA_INVESTIGACIONES, EE_GA_ATRIBUTOS = 64
};

typedef struct {
	char *nombre, *descripcion, *charla;
	uint32_t tipo;
	uint32_t objeto; /* desde 1 */
	uint32_t jugador, atributo, comparacion, cantidad;
	uint32_t jugador2, atributo2;
	uint32_t tecnologia; /* hasta 15 es una epoca */
	uint32_t disparador; /* desde 0 */
	int encendido;       /* 1: que este encendido; 0: que haya disparado */
	int ha_disparado;
	int con_jugador2;    /* compara con el atributo del segundo jugador */
	uint32_t tiempo_max, tiempo_min;
	uint32_t hora;
	uint32_t dificultad;
	int es_tiempo, es_hora;
	uint32_t suelto;     /* sin identificar */
	uint32_t diplomacia; /* 0 aliado, 1 enemigo */
	uint32_t id;
} ee_guion_condicion;

/* Clases de efecto. */
enum { EE_GE_NADA = 0, EE_GE_OBJETO, EE_GE_JUGADOR, EE_GE_DISPARADOR, EE_GE_MEDIA, EE_GE_PARTIDA,
	EE_GE_IA, EE_GE_CLASES };

/* Acciones de cada clase. */
enum { EE_GO_CREAR = 0, EE_GO_CONGELAR, EE_GO_DESCONGELAR, EE_GO_MATAR, EE_GO_QUITAR,
	EE_GO_MANDAR_A_OBJETO, EE_GO_MANDAR_A_ZONA, EE_GO_POSTURA, EE_GO_ATRIBUTO, EE_GO_DUENO,
	EE_GO_NOMBRE, EE_GO_ORIENTAR, EE_GO_CLASE, EE_GO_ACCIONES };
enum { EE_GP_VICTORIA = 0, EE_GP_CAMARA, EE_GP_DERROTA, EE_GP_DIPLOMACIA, EE_GP_ATRIBUTO,
	EE_GP_TECNOLOGIA, EE_GP_PUNTOS_CIV, EE_GP_FUNDIDO_ENTRADA, EE_GP_FUNDIDO_SALIDA,
	EE_GP_VISIBLE, EE_GP_NO_VISIBLE, EE_GP_BENGALA, EE_GP_ACCIONES };
enum { EE_GD_ENCENDER = 0, EE_GD_APAGAR, EE_GD_DISPARADO, EE_GD_NO_DISPARADO, EE_GD_ACCIONES };
enum { EE_GM_SONIDO = 0, EE_GM_TEXTO, EE_GM_DIALOGO, EE_GM_CHARLA, EE_GM_ACCIONES };
enum { EE_GT_HORA = 0, EE_GT_CICLO, EE_GT_CALAMIDAD, EE_GT_GRAFICO, EE_GT_EMPIEZA_CINEMATICA,
	EE_GT_ACABA_CINEMATICA, EE_GT_CLIMA, EE_GT_ACCIONES };
enum { EE_GI_OBJETIVO = 0, EE_GI_GRUPO, EE_GI_CONSTRUIR, EE_GI_MANTENER, EE_GI_INTERRUPTOR,
	EE_GI_VARIABLE, EE_GI_FAVORITAS, EE_GI_ACCIONES };
/* Orden que lleva una unidad mandada. */
enum { EE_GN_NORMAL = 0, EE_GN_PATRULLAR, EE_GN_ATACAR, EE_GN_CARGAR, EE_GN_DESCARGAR, EE_GN_GUARNECER };
/* Como cambia un valor: en los de unidad y clase, y en los de jugador. */
enum { EE_GV_SUMAR = 0, EE_GV_RESTAR, EE_GV_PONER };
enum { EE_GVJ_PONER = 0, EE_GVJ_SUMAR, EE_GVJ_RESTAR };

/* Atributos de unidad y de clase. Los 20 a 41 son los que se suman a los de su tipo. */
enum {
	EE_GU_VIDA = 0, EE_GU_ALGUN_RECURSO, EE_GU_PIEDRA, EE_GU_ORO, EE_GU_MADERA, EE_GU_COMIDA,
	EE_GU_HIERRO, EE_GU_VUELO, EE_GU_CARGA, EE_GU_GUARNICION, EE_GU_MUNICION, EE_GU_PAUSA,
	EE_GU_RECARGA, EE_GU_ESCALA, EE_GU_PODER, EE_GU_PUDRIRSE, EE_GU_CONSTRUIDO,
	EE_GU_VARIABLE_1, EE_GU_VARIABLE_2, EE_GU_VARIABLE_3,
	EE_GU_MAS_ARMADURA, /* las seis: choque, flecha, perforante, bala, laser y misil */
	EE_GU_MAS_RECARGA = 26, EE_GU_MAS_ATAQUE, EE_GU_MAS_TRABAJO, EE_GU_MAS_VUELO, EE_GU_MAS_MANDO,
	EE_GU_MAS_CARGA, EE_GU_MAS_REPARAR, EE_GU_MAS_VIDA, EE_GU_MAS_ACARREO, EE_GU_MAS_CURA,
	EE_GU_MAS_ALCANCE, EE_GU_MAS_VISTA, EE_GU_MAS_VELOCIDAD, EE_GU_MAS_PODER, EE_GU_IA_ANIMAL,
	EE_GU_CAMARA, EE_GU_TOTAL_ARMADURA, EE_GU_TOTAL_RECARGA = 48, EE_GU_ATRIBUTOS = 80
};

/* Zonas de un efecto o un objeto: la 0 es fuera del mapa, la 1 la posicion anterior y las del
 * escenario empiezan en la 2. */
#define EE_GUION_FUERA 0u
#define EE_GUION_ANTERIOR 1u
#define EE_GUION_ZONA 2u

typedef struct {
	char *nombre, *descripcion;
	uint32_t duracion; /* segundos */
	char *mensaje, *clase_nombre, *sonido, *texto;
	uint32_t n_grupo;
	uint32_t *grupo; /* objetos del grupo militar de la IA */
	uint32_t clase, accion;
	uint32_t atributo_jugador, diplomacia, jugador_destino, dueno, jugador, jugador2;
	uint32_t tecnologia, grafico; /* el grafico, tambien la calamidad */
	uint32_t zona_grafico, objeto_grafico;
	int grafico_en_zona;
	uint32_t hora, ciclo;
	uint32_t anadir;           /* anade la linea al texto; 0 lo borra */
	uint32_t atributo;         /* de unidad o de clase */
	uint32_t modo;
	int32_t valor;
	int porcentaje;            /* en orientar, de golpe */
	uint32_t objeto, postura, tarea, zona_destino, objeto_destino;
	uint32_t clase_texto;      /* 0 pistas, 1 instrucciones, 2 historia; puntos de civilizacion */
	uint32_t modo_jugador;
	int32_t cantidad;
	uint32_t zona_camara, objeto_camara;
	int camara_en_zona;
	int dar;                   /* la tecnologia se da; 0, se quita */
	uint32_t disparador;       /* desde 0 */
	int seguir;                /* la camara sigue al objeto */
	uint32_t ia[3];            /* accion; ajuste o zona; y variable */
	/* A donde va un grupo de la maquina, o que se apunta como objetivo militar */
	int ia_en_zona, ia_ataca;  /* si no ataca, defiende */
	int ia_rellena;            /* con las unidades favoritas */
	uint32_t ia_zona, ia_objeto;
	int ia_encendido;
	float velocidad;           /* de la partida en la cinematica (decimas en `hora`); o valor de la variable de la IA */
	int32_t camara_velocidad;
	uint32_t camara_zoom;
	unsigned char fijo[180];   /* los campos tal cual, para el volcado */
	unsigned char cola[20];
} ee_guion_efecto;

/* Un estado que se pide a los objetos: da igual, si o no. */
enum { EE_G3_IGUAL = 0, EE_G3_SI, EE_G3_NO };

typedef struct {
	char *nombre;
	uint32_t n_refs;
	uint32_t *refs; /* 24 bits de numero de serie y el jugador en el byte alto */
	int en_mapa;    /* elegidos en el mapa */
	uint32_t dueno, familia, clase, usa_objeto; /* seleccion de jugador, fila, id y desde 1 */
	uint32_t minimo, maximo;
	int dinamico;
	uint32_t en_zona, cerca_de, con_atributo, visible, con_estado, elegido;
	uint32_t zona;      /* con las dos especiales delante */
	uint32_t cercania;  /* 0 a la vista, 1 al alcance, 2 al lado */
	uint32_t objeto_cercano; /* desde 1 */
	uint32_t atributo, atributo_min, atributo_max;
	uint32_t visible_por, estado, elegido_por;
	int porcentaje;
	uint32_t id;
} ee_guion_objeto;

enum { EE_GZ_RECTANGULO = 0, EE_GZ_CASILLA, EE_GZ_CONTINENTE, EE_GZ_CIUDAD };

typedef struct {
	char *nombre, *descripcion;
	float x, y;           /* donde se puso, en el marco del juego */
	float x0, y0, x1, y1; /* rectangulo, en el marco del juego */
	int forma;
	uint32_t tipo;        /* 0, 1 continente o 2 ciudad */
	int rectangulo, casilla;
	uint32_t id;
} ee_guion_zona;

/* Textos de la mision. */
enum { EE_GX_SUELTO = 0, EE_GX_PISTAS, EE_GX_HISTORIA, EE_GX_PELICULA, EE_GX_SONIDO,
	EE_GX_INSTRUCCIONES, EE_GX_IMAGEN, EE_GX_TEXTOS };

typedef struct {
	uint32_t n_disparadores, n_condiciones, n_efectos, n_objetos, n_zonas;
	ee_guion_disparador *disparadores;
	ee_guion_condicion *condiciones;
	ee_guion_efecto *efectos;
	ee_guion_objeto *objetos;
	ee_guion_zona *zonas;
	char *textos[EE_GX_TEXTOS];
	char *idioma;       /* fichero .lcl */
	uint32_t ultimos[5];
	size_t leidos;      /* bytes consumidos del bloque: siempre todos */
} ee_guion;

/* Lee el bloque de guion entero. Devuelve 0 si se consume exacto y todas las referencias caen
 * dentro; si no, -1 y, en `error`, donde y por que. */
int ee_guion_lee(const void *datos, size_t tam, ee_guion *g, char *error, size_t error_tam);
/* El del escenario: 1 si lo hay y se ha leido, 0 si no trae, -1 si no se entiende. */
int ee_guion_de_escenario(const ee_scn *s, ee_guion *g, char *error, size_t error_tam);
void ee_guion_libera(ee_guion *g);

/* Huella de lo leido, para comprobar que una partida guardada lleva el mismo guion. */
uint32_t ee_guion_huella(const void *datos, size_t tam);

/* Nombres en ASCII para los volcados y los avisos; nunca NULL. */
const char *ee_guion_nombre_condicion(uint32_t tipo);
const char *ee_guion_nombre_clase(uint32_t clase);
const char *ee_guion_nombre_accion(uint32_t clase, uint32_t accion);
const char *ee_guion_nombre_atributo_jugador(uint32_t atributo);
const char *ee_guion_nombre_atributo_unidad(uint32_t atributo);
const char *ee_guion_nombre_comparacion(uint32_t comparacion);

/* Escribe el guion en texto legible. `nombre` da el nombre de un objeto de dbobjects.dat, o NULL. */
void ee_guion_vuelca(FILE *f, const ee_guion *g, const char *(*nombre)(uint32_t, void *),
		void *contexto);

/* Orden de las misiones de una campana: `campaigns/een1ve1s_scenariolist.txt` de su .ssa, una
 * lista de cadenas con la longitud delante. Devuelve cuantas hay o -1; las cadenas, en una
 * reserva que libera el llamante con free(). */
int ee_guion_lista_misiones(const void *datos, size_t tam, char ***misiones);

#ifdef __cplusplus
}
#endif

#endif /* EE_GUION_H */
