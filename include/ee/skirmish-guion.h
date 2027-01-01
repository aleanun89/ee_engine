/* SPDX-License-Identifier: GPL-3.0-only */
/* El guion de un escenario dentro de la partida (docs/CAMPANAS.md).
 *
 * Con guion, la partida la deciden sus disparadores: se miran una vez por segundo, en orden, y
 * todo lo que cambian va dentro de ee_sk_update, asi que sale igual en 32 y en 64 bits y se
 * guarda con la partida. Lo que es de pantalla (dialogos, camara, fundidos...) sale como
 * sucesos, que recoge quien dibuja. Sin guion, `m->guion` es NULL y nada cambia.
 *
 * Lo que un efecto pide y el motor no sabe hacer no se inventa: se cuenta en `sin_hacer`.
 */
#ifndef EE_SKIRMISH_GUION_H
#define EE_SKIRMISH_GUION_H

#include "ee/guion.h"
#include "ee/skirmish.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EE_SG_SUCESOS 256
#define EE_SG_FICHAS_MAX 200000 /* las de los muertos citados se quedan */
#define EE_SG_VARIABLES 10
#define EE_SG_VARIABLES_UNIDAD 3
#define EE_SG_RECURSOS 7 /* indices EE_RESOURCE_* */
/* Segundos que queda en el campo quien muere, para lo que pregunta el guion. Valor propio. */
#define EE_SG_CADAVER 30.0f

/* Lo que se apunta para la pantalla. */
enum {
	EE_SG_DIALOGO = 1, EE_SG_CHARLA, EE_SG_TEXTO, EE_SG_SONIDO, EE_SG_CAMARA, EE_SG_BENGALA,
	EE_SG_FUNDIDO_ENTRADA, EE_SG_FUNDIDO_SALIDA, EE_SG_GRAFICO, EE_SG_CINE_EMPIEZA, EE_SG_CINE_ACABA,
	EE_SG_FUENTE, /* ha nacido la fuente `entidad` */
	EE_SG_VICTORIA, EE_SG_DERROTA
};

typedef struct {
	int que;         /* EE_SG_* */
	uint32_t efecto; /* el del guion, desde 1; 0 si no viene de ninguno */
	int entidad;     /* la que habla, sigue la camara o nace; -1 si ninguna */
	float x, y;      /* donde, en la rejilla del mapa; negativas si no hay sitio */
	int mira;        /* a quien mira la camara, y donde esta; igual que las de arriba */
	float mira_x, mira_y;
} ee_sg_suceso;

typedef struct {
	unsigned char encendido, disparado;
	uint32_t cierta; /* segundos seguidos que lleva cierta su condicion */
} ee_sg_disparador;

#define EE_SG_SE_PIERDE 1u /* si la cinematica acaba antes, ya no pasa */
#define EE_SG_NO_PARA 2u   /* corre durante las cinematicas; los demas esperan a que acaben */

/* Un efecto que espera a que le toque. */
typedef struct {
	uint32_t efecto;   /* desde 1 */
	uint32_t cuando;   /* del reloj del guion, en milisegundos */
	uint32_t numero;   /* orden de llegada */
	uint32_t de_cine;  /* EE_SG_SE_PIERDE | EE_SG_NO_PARA */
} ee_sg_espera;

/* Lo que el guion recuerda de cada unidad. La de una entidad es `ficha` - 1. */
typedef struct {
	uint32_t usada;
	uint32_t ref;      /* con que la cita el escenario: serie y jugador; 0 si ha nacido despues */
	int32_t entidad;   /* -1 si ya no esta */
	uint32_t tipo;
	int32_t equipo;
	float x, y;        /* donde estaba en el ultimo paso */
	float antes_x, antes_y; /* donde estaba al sacarla del mapa */
	int32_t variable[EE_SG_VARIABLES_UNIDAD];
	float cadaver;     /* segundos que le quedan de cadaver; 0 si vive o ya no hay nada */
	float dura_mas;    /* lo que durara de mas */
	float escala;      /* de su dibujo; 1, la suya */
	float comida;      /* la que deja al morir si es un animal; negativa, la de los datos */
} ee_sg_ficha;

/* Una fuente del mapa, con la que la cita el escenario. */
typedef struct {
	uint32_t serie;
	int32_t fuente;
} ee_sg_fuente;

/* Seleccion de un objeto que no es dinamico, ya hecha. */
typedef struct {
	uint32_t objeto; /* desde 1 */
	int32_t miembro; /* de sus unidades: la ficha, o ~fuente */
} ee_sg_fija;

/* Nombre que da el guion a una clase de un jugador. */
typedef struct {
	int32_t equipo;
	uint32_t tipo;
	uint32_t efecto; /* el que lo trae, desde 1 */
} ee_sg_nombre;

enum { EE_SG_TEC_QUITADA = 1, EE_SG_TEC_DADA = 2 };

typedef struct ee_sk_guion {
	const ee_guion *g;     /* tiene que durar lo que la partida */
	uint32_t n_epocas;     /* 14 en el juego base y 15 en la expansion */
	int32_t equipo[EE_SCN_MAX_PLAYERS + 1];  /* de cada jugador del escenario, o -1; el 0, el mundo */
	int32_t mundo;         /* el equipo de lo que no es de nadie */
	uint32_t azar;
	uint32_t reloj;        /* milisegundos reales: en una cinematica no van con los de la partida */
	float resto;           /* lo que falta por apuntar en el, en milisegundos */
	uint32_t segundo;      /* el ultimo en el que se han mirado los disparadores, desde 1 */
	uint32_t numeradas;    /* esperas que ha habido */
	ee_sg_disparador *disparadores;
	ee_sg_espera *esperas;
	size_t n_esperas, caben_esperas;
	ee_sg_ficha *fichas;
	size_t n_fichas, caben_fichas, libre; /* antes de `libre` no hay ningun hueco */
	ee_sg_fuente *fuentes; /* por serie */
	size_t n_fuentes;
	ee_sg_fija *fijas;
	size_t n_fijas, caben_fijas;
	ee_sg_nombre *nombres;
	size_t n_nombres, caben_nombres;
	uint32_t *textos;      /* los efectos que han cambiado los textos de la mision, en orden */
	size_t n_textos, caben_textos;
	unsigned char *tecnologias; /* EE_SG_TEC_*, EE_SK_TEAMS * n_tecnologias */
	size_t n_tecnologias;
	uint32_t *quietos;     /* tipos de animal que no se mueven solos */
	size_t n_quietos, caben_quietos;
	int32_t variable[EE_SK_TEAMS][EE_SG_VARIABLES];
	float recogido[EE_SK_TEAMS][EE_SG_RECURSOS], enviado[EE_SK_TEAMS][EE_SG_RECURSOS],
		recibido[EE_SK_TEAMS][EE_SG_RECURSOS];
	int32_t puntos_civ[EE_SK_TEAMS];
	int32_t tope[EE_SK_TEAMS];       /* de poblacion */
	int32_t epoca_final[EE_SK_TEAMS];
	uint32_t ve_todo;      /* un bit por equipo con todo el mapa a la vista */
	uint32_t cine;         /* 1 durante una cinematica */
	float cine_velocidad;  /* a cuanto va la partida mientras */
	float hora, ciclo;     /* del dia, y segundos que dura; 0, no pasa */
	uint32_t dificultad;   /* 0 facil, 1 media y 2 dificil */
	uint32_t sin_hacer;    /* efectos pedidos que el motor no sabe hacer */
	uint32_t dudosas;      /* veces que se ha preguntado algo que no se sabe mirar */
	uint32_t hechos;       /* efectos que si */
	uint32_t disparos;     /* disparadores que han disparado */

	/* Lo que no se guarda */
	ee_sg_suceso sucesos[EE_SG_SUCESOS]; /* en rueda: el k esta en k % EE_SG_SUCESOS */
	unsigned n_sucesos;
	int *elegidas;         /* lo que tiene elegido el jugador de la pantalla */
	size_t n_elegidas, caben_elegidas;
	char *escrito;         /* lo ultimo que ha escrito, hasta que se miran los disparadores */
	int piensa;            /* 1 mientras da ordenes un jugador automatico */
	uint32_t *por_ref;     /* las fichas que se citan, por orden de su cita */
	size_t n_por_ref;
	unsigned char **continentes; /* por zona: sus celdas, cuando ya se ha mirado */
	unsigned char *avisado; /* por efecto: ya se ha dicho que no se sabe hacer */
	int callado;           /* 1: no avisa de lo que no sabe hacer */
} ee_sk_guion;

/* Pone el guion en una partida recien preparada, detras de ee_sk_reset y de poner sus unidades.
 * `equipo` da el de cada jugador del escenario (-1, ninguno) y el del mundo en el 0. `semilla`
 * es la del azar. */
int ee_sk_guion_pon(ee_sk_match *m, const ee_guion *g, const int equipo[EE_SCN_MAX_PLAYERS + 1],
		uint32_t n_epocas, uint32_t semilla);
/* La entidad que el escenario cita con esa serie (y su jugador en el byte alto). */
void ee_sk_guion_cita(ee_sk_match *m, int entidad, uint32_t ref);
/* Las fuentes del mapa con su serie; se copian. */
void ee_sk_guion_cita_fuentes(ee_sk_match *m, const ee_sg_fuente *fuentes, size_t n);
/* La saca del mapa: ni se ve, ni ocupa sitio, hasta que un efecto la devuelva. */
void ee_sk_guion_saca(ee_sk_match *m, int entidad);

/* Lo que hace el jugador de la pantalla y miran los disparadores. */
void ee_sk_guion_elegidas(ee_sk_match *m, const int *entidades, size_t n);
void ee_sk_guion_escribe(ee_sk_match *m, const char *texto);
/* Se salta la cinematica. 1 si la habia. */
int ee_sk_guion_salta_cine(ee_sk_match *m);

/* A que velocidad va la partida por la cinematica, o 0 si no hay ninguna. */
float ee_sk_guion_cine(const ee_sk_match *m);
/* 1 si ese equipo tiene todo el mapa a la vista. */
int ee_sk_guion_ve_todo(const ee_sk_match *m, int team);
/* El nombre que le ha dado el guion a esa clase, en latin-1, o NULL. */
const char *ee_sk_guion_nombre(const ee_sk_match *m, int team, uint32_t type_id);
/* Los textos de la mision, EE_GX_PISTAS, _HISTORIA o _INSTRUCCIONES, con lo que ha cambiado el
 * guion. La memoria es del llamante. */
char *ee_sk_guion_texto(const ee_sk_match *m, int cual);
/* El centro de una zona del guion (desde 1), en la rejilla. -1 si no la hay. */
int ee_sk_guion_zona(const ee_sk_match *m, uint32_t zona, float *x, float *y);
/* El equipo del mundo, o -1 sin guion. */
int ee_sk_mundo(const ee_sk_match *m);
/* 1 si es una bandera, una bengala o un marcador de camara: ni se elige ni se ataca. */
int ee_sk_es_marcador(uint32_t type_id);
/* 1 si es un marcador que no se dibuja. */
int ee_sk_marcador_oculto(uint32_t type_id);

/* Para las pruebas: si la condicion (desde 1) se cumple ahora, y hacer un efecto ya. */
int ee_sk_guion_cumple(ee_sk_match *m, uint32_t condicion);
void ee_sk_guion_haz(ee_sk_match *m, uint32_t efecto);
/* Las unidades de ese objeto (desde 1): escribe hasta `max` indices de entidad y devuelve
 * cuantas hay, contando fuentes y cadaveres. */
size_t ee_sk_guion_busca(ee_sk_match *m, uint32_t objeto, int *entidades, size_t max);

#ifdef __cplusplus
}
#endif

#endif /* EE_SKIRMISH_GUION_H */
