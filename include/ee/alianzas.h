/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: quien es amigo de quien, y quien gana.
 *
 * No conoce la partida: recibe numeros de jugador, tiempos y reservas. Hasta 16 jugadores,
 * de 0 a 15. Reglas propias; que la relacion vaya por pares y sea la misma en los dos
 * sentidos es lo que se ha medido en los escenarios (docs/FORMATOS.md).
 *
 * - Es simetrica: si A es aliado de B, B lo es de A. Aliarse y hacer las paces piden el
 *   acuerdo de los dos; romper lo decide uno solo.
 * - No es transitiva: aliarse con alguien no cambia nada con sus amigos ni con sus
 *   enemigos. "El aliado de mi enemigo" sigue siendo lo que ya era para mi.
 * - Romper no es atacar: primero hay una tregua en la que ninguno puede atacar al otro y
 *   los dos siguen pudiendo cruzar las puertas del que dejan, para sacar a su gente. Al
 *   acabar, son enemigos. Si vuelven a acordar algo, se anula.
 * - Neutral: no se atacan ni comparten nada. Para atacar a un neutral tambien hay que
 *   avisar, con una espera mas corta.
 * - Gana la partida quien no tiene a nadie en contra: se acaba cuando todos los que siguen
 *   en juego son aliados entre si. Tambien ganan los eliminados que fueran aliados de
 *   todos ellos. Los sitios vacios no cuentan nunca. */
#ifndef EE_ALIANZAS_H
#define EE_ALIANZAS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EE_ALIANZAS_MAX 16
#define EE_ALIANZAS_RECURSOS 7 /* indices EE_RESOURCE_* */
#define EE_ALIANZAS_AVISOS 32

/* Segundos de partida. */
#define EE_ALIANZAS_TREGUA 60.0f         /* entre romper una alianza y poder atacar */
#define EE_ALIANZAS_DECLARACION 20.0f    /* lo mismo contra un neutral */
#define EE_ALIANZAS_CADUCA 60.0f         /* lo que dura una propuesta sin respuesta */
#define EE_ALIANZAS_INSISTIR 60.0f       /* tras un no, antes de volver a proponer */

enum { EE_REL_ENEMIGO = 0, EE_REL_NEUTRAL, EE_REL_ALIADO };

enum { EE_JUG_VACIO = 0, EE_JUG_EN_JUEGO, EE_JUG_ELIMINADO };

/* Por que no se ha podido hacer algo. */
enum {
	EE_ALI_OK = 0,
	EE_ALI_JUGADOR,      /* no existe, esta vacio, eliminado o es el mismo */
	EE_ALI_FIJAS,        /* la partida se juega con bandos fijos */
	EE_ALI_YA,           /* ya estan asi, o ya se ha propuesto */
	EE_ALI_ESPERA,       /* acaba de decir que no */
	EE_ALI_SIN_PROPUESTA,
	EE_ALI_NO_ALIADO,
	EE_ALI_CANTIDAD      /* nada que enviar, o no le llega */
};

enum {
	EE_AVISO_PROPONE = 0, /* de -> a; `dato`, EE_REL_ALIADO o EE_REL_NEUTRAL */
	EE_AVISO_ACUERDO,     /* lo mismo, ya aceptado */
	EE_AVISO_RECHAZA,
	EE_AVISO_ROMPE,       /* empieza la espera; `dato`, los segundos */
	EE_AVISO_GUERRA,      /* ya se pueden atacar */
	EE_AVISO_ENVIO,       /* `dato`, el recurso */
	EE_AVISO_ELIMINADO    /* de */
};

typedef struct {
	int que, de, a, dato;
	float hora;
} ee_alianzas_aviso;

typedef struct {
	int fijas; /* 1: ni se proponen ni se rompen alianzas */
	float hora;
	unsigned char estado[EE_ALIANZAS_MAX];                    /* EE_JUG_* */
	unsigned char relacion[EE_ALIANZAS_MAX][EE_ALIANZAS_MAX]; /* EE_REL_*, simetrica */
	float guerra[EE_ALIANZAS_MAX][EE_ALIANZAS_MAX];     /* lo que falta para que lo sean; 0 si nada */
	unsigned char de_aliado[EE_ALIANZAS_MAX][EE_ALIANZAS_MAX]; /* la espera viene de una alianza */
	/* lo que [de] ha propuesto a [a]: EE_REL_ALIADO, EE_REL_NEUTRAL o 0, y lo que le queda */
	unsigned char propuesta[EE_ALIANZAS_MAX][EE_ALIANZAS_MAX];
	float caduca[EE_ALIANZAS_MAX][EE_ALIANZAS_MAX];
	float insiste[EE_ALIANZAS_MAX][EE_ALIANZAS_MAX]; /* antes de que [de] pueda volver a proponer */
	int rotas[EE_ALIANZAS_MAX]; /* alianzas que ha roto cada uno: las recuerdan todos */
	/* los mismos datos como mascaras de bits, para mirarlos deprisa */
	uint16_t enemigos[EE_ALIANZAS_MAX], aliados[EE_ALIANZAS_MAX], pasan[EE_ALIANZAS_MAX];
	uint16_t en_juego;
	/* los ultimos avisos; el numero k de la partida esta en k % EE_ALIANZAS_AVISOS */
	ee_alianzas_aviso avisos[EE_ALIANZAS_AVISOS];
	unsigned n_avisos;
} ee_alianzas;

/* `n` jugadores en juego, todos enemigos entre si. Los demas sitios quedan vacios. */
void ee_alianzas_init(ee_alianzas *a, int n);
/* Un sitio vacio deja de contar; uno ocupado, vuelve a contar. */
void ee_alianzas_ocupa(ee_alianzas *a, int jugador, int ocupado);
/* Fija la relacion al preparar la partida, sin acuerdos ni avisos. */
void ee_alianzas_pon(ee_alianzas *a, int j, int k, int relacion);
/* Los que tengan el mismo bando (> 0) empiezan aliados; el 0 es ir por libre. */
void ee_alianzas_bandos(ee_alianzas *a, const int *bando, int n);

/* Rehace las mascaras a partir de `estado`, `relacion` y `guerra`, al cargar una partida. */
void ee_alianzas_rehace(ee_alianzas *a);

/* Todas valen con cualquier numero de jugador, tambien con el dueno -1 de lo que no es de
 * nadie: no es enemigo ni aliado. Uno mismo es su aliado, tambien eliminado. */
int ee_alianzas_enemigos(const ee_alianzas *a, int j, int k);
int ee_alianzas_aliados(const ee_alianzas *a, int j, int k);
/* 1 si `quien` cruza las puertas de `dueno`: las suyas, las de un aliado y, durante la
 * espera, las del que lo era. */
int ee_alianzas_cruza(const ee_alianzas *a, int quien, int dueno);
/* Segundos que faltan para que puedan atacarse, o 0 si no hay ninguna espera. */
float ee_alianzas_espera(const ee_alianzas *a, int j, int k);

/* `relacion` es EE_REL_ALIADO o EE_REL_NEUTRAL (hacer las paces). Si el otro ya habia
 * propuesto lo mismo, quedan de acuerdo. Devuelven EE_ALI_*. */
int ee_alianzas_propone(ee_alianzas *a, int de, int para, int relacion);
int ee_alianzas_acepta(ee_alianzas *a, int quien, int de);
int ee_alianzas_rechaza(ee_alianzas *a, int quien, int de);
/* Empieza la espera para ser enemigos. Pasan a neutrales mientras tanto. */
int ee_alianzas_rompe(ee_alianzas *a, int quien, int con);

/* Pasa el tiempo: vencen esperas y propuestas. Devuelve 1 si ha cambiado alguna relacion;
 * entonces hay que soltar los objetivos y mirar otra vez las puertas. */
int ee_alianzas_paso(ee_alianzas *a, float dt);

/* Los de la mascara dejan de jugar, todos a la vez. */
void ee_alianzas_elimina(ee_alianzas *a, unsigned caidos);

enum { EE_FIN_EN_CURSO = 0, EE_FIN_VICTORIA, EE_FIN_EMPATE };
/* Empate es que no queda nadie. `ganan`, si no es NULL, recibe la mascara de ganadores. */
int ee_alianzas_fin(const ee_alianzas *a, unsigned *ganan);

/* Lo que sale de las reservas al mandar `cantidad`: la comision se cobra aparte y se redondea
 * hacia arriba. `comision`, en tanto por ciento. */
int ee_alianzas_coste_envio(int cantidad, int comision);
/* Lo mas que se puede mandar con esa reserva, pagando la comision. */
int ee_alianzas_envio_maximo(float reserva, int comision);
/* Pasa `cantidad` unidades enteras de un recurso a otro jugador, aliado o no; quien manda paga
 * ademas la comision. Lo que recibe uno nunca es mas de lo que pierde el otro, ni por el
 * redondeo. Devuelve EE_ALI_*. */
int ee_alianzas_envia(ee_alianzas *a, int de, int para, int recurso, int cantidad, int comision,
		float reservas_de[EE_ALIANZAS_RECURSOS], float reservas_a[EE_ALIANZAS_RECURSOS]);

/* ---- comercio ---- */

/* 1 si un barco de `dueno_barco` puede comerciar en un puerto de `dueno_puerto`: propio o
 * de un aliado que siga en juego. */
int ee_alianzas_comercia(const ee_alianzas *a, int dueno_barco, int dueno_puerto);
/* Por cuanto se multiplica lo que gana el dueno del barco: 1 en un puerto propio, 1,5 en el
 * de un aliado y 0 si no puede. */
float ee_alianzas_comercio(const ee_alianzas *a, int dueno_barco, int dueno_puerto);
/* Lo que gana ademas el dueno del puerto, sobre esa misma ganancia sin multiplicar: 0,25 si
 * es un aliado y 0 si no. */
float ee_alianzas_comercio_socio(const ee_alianzas *a, int dueno_barco, int dueno_puerto);

/* ---- jugadores automaticos ---- */

/* Como trata a los demas; sale del caracter (ee/caracter-ia.h). */
typedef struct {
	int disposicion;  /* 0..100: lo facil que es que diga que si */
	int rompe;        /* 1 si deja a un aliado cuando le conviene */
} ee_alianzas_trato;

enum {
	EE_RESP_SI = 0,
	EE_RESP_SIN_RIVAL, /* si acepta no le queda ningun enemigo: no regala la partida */
	EE_RESP_TRAIDOR,
	EE_RESP_NO_INTERESA,
	EE_RESP_IMPOSIBLE  /* no se puede: el mismo, eliminado, bandos fijos... */
};

/* Que contesta `quien` a que `de` le proponga `relacion`. `fuerza` es el valor del ejercito
 * de cada jugador en la medida que sea, de 0 a 100 millones. No tira ningun dado: lo mismo, con lo
 * mismo delante. */
int ee_alianzas_responde(const ee_alianzas *a, const ee_alianzas_trato *trato, int quien,
		int de, int relacion, const int fuerza[EE_ALIANZAS_MAX]);
/* A quien le propondria una alianza, o -1: contra el mas fuerte de los que no son sus
 * aliados, el siguiente. Si solo queda uno, a nadie. */
int ee_alianzas_a_quien(const ee_alianzas *a, const ee_alianzas_trato *trato, int quien,
		const int fuerza[EE_ALIANZAS_MAX]);
/* Con quien romperia ahora, o -1: sin enemigos, el neutral mas debil, para que la partida no
 * se quede parada; y, solo si `rompe`, un aliado al que doble en fuerza cuando ningun
 * enemigo llega a la mitad de la suya. */
int ee_alianzas_a_quien_rompe(const ee_alianzas *a, const ee_alianzas_trato *trato, int quien,
		const int fuerza[EE_ALIANZAS_MAX]);

#ifdef __cplusplus
}
#endif

#endif /* EE_ALIANZAS_H */
