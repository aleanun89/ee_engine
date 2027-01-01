/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: caminos por el mapa.
 *
 * Una rejilla cuadrada con las celdas del marco del juego. Cada celda es de un tipo
 * (tierra, agua, muralla...) y cada clase de unidad pasa por unos u otros. Las
 * posiciones van en celdas: la celda de (a, b) es la parte entera de cada una.
 *
 * La rejilla se parte en bloques de 16 x 16. Dentro de cada uno, las celdas del mismo
 * tipo que se tocan forman una pieza, y el mapa entero queda reducido al grafo de las
 * piezas: por el se sabe al momento si hay camino y por que bloques va, y celda a
 * celda solo se busca en los primeros. Al cambiar unas celdas se rehacen sus bloques,
 * no el mapa. */
#ifndef EE_PATHS_H
#define EE_PATHS_H

#ifdef __cplusplus
extern "C" {
#endif

#define EE_PATHS_TEAMS 12

/* Tipos de celda. */
enum {
	EE_PASO_FUERA = 0, /* fuera del mapa: ningun camino pasa, pero no corta una recta */
	EE_PASO_CERRADO,   /* no pasa nadie */
	EE_PASO_RISCO,     /* tampoco, pero es del terreno; los que se pisan van detras */
	EE_PASO_TIERRA,
	EE_PASO_AGUA,
	EE_PASO_ESPACIO,
	EE_PASO_MURO,
	EE_PASO_PUERTA, /* mas el equipo que la puede cruzar */
	EE_PASO_EDIFICIO = EE_PASO_PUERTA + EE_PATHS_TEAMS, /* mas su equipo */
	EE_PASO_TIPOS = EE_PASO_EDIFICIO + EE_PATHS_TEAMS
};

/* Clases de unidad. */
enum {
	EE_ANDA_TIERRA = 0, /* mas el equipo: la tierra y sus puertas */
	/* mas el equipo: ademas, entre sus propios edificios. Para quien se queda
	 * encerrado por ellos */
	EE_ANDA_APRETADO = EE_ANDA_TIERRA + EE_PATHS_TEAMS,
	/* todo lo que hay en tierra, tambien lo que habria que derribar */
	EE_ANDA_ASALTO = EE_ANDA_APRETADO + EE_PATHS_TEAMS,
	EE_ANDA_MAR,
	EE_ANDA_ESPACIO,
	/* mas el equipo: la tierra, sus puertas y el agua. Solo en los de ee_paths_swim */
	EE_ANDA_NADA,
	EE_ANDA_CLASES = EE_ANDA_NADA + EE_PATHS_TEAMS
};

typedef struct ee_paths ee_paths;

/* Rejilla de lado x lado celdas, todas EE_PASO_FUERA. */
ee_paths *ee_paths_new(int lado);
void ee_paths_free(ee_paths *p);
/* Cuantos equipos juegan: las clases de los demas no se calculan. Al crearla, todos. */
void ee_paths_players(ee_paths *p, int n);
/* De que equipos cruza las puertas `team`, un bit por equipo; las suyas, siempre. Como los
 * demas cambios, vale a partir de ee_paths_ready. */
void ee_paths_pass(ee_paths *p, int team, unsigned duenos);
/* Quien tiene unidades que nadan, un bit por equipo; al crearla, nadie. */
void ee_paths_swim(ee_paths *p, unsigned equipos);

/* El terreno de una celda, que queda debajo de lo que se le ponga encima. */
void ee_paths_ground(ee_paths *p, int cx, int cy, int paso);
/* 1 si alguna celda ha sido de ese terreno. */
int ee_paths_has(const ee_paths *p, int paso);
/* Quita todo lo puesto con ee_paths_set: vuelve a verse el terreno. */
void ee_paths_clear(ee_paths *p);
/* Lo que hay encima del terreno en una celda. */
void ee_paths_set(ee_paths *p, int cx, int cy, int paso);
/* Hay que llamarla despues de los cambios y antes de preguntar nada. 0 si por el mapa
 * se pasa igual que la ultima vez. */
int ee_paths_ready(ee_paths *p);

/* Numero de la celda, o -1 si no esta en la rejilla, y su centro. */
int ee_paths_cell(const ee_paths *p, float a, float b);
void ee_paths_center(const ee_paths *p, int celda, float *a, float *b);
/* Tipo de la celda, EE_PASO_*. */
int ee_paths_type(const ee_paths *p, int celda);
/* Zona de la celda para esa clase, o 0 si no puede pisarla. Entre dos celdas de la
 * misma zona hay camino. */
int ee_paths_zone(const ee_paths *p, int clase, int celda);
/* Celda de la zona (0: de cualquiera) mas cercana a (a, b), a `radio` celdas como
 * mucho, o -1. Con EE_ANDA_APRETADO no valen las de los edificios: por ellas se pasa,
 * pero no se queda nadie. */
int ee_paths_near(const ee_paths *p, int clase, int zona, int radio, float a, float b);

/* 1 si nada corta la recta. No se mira la celda de salida. Con `corte`, deja en el la
 * primera celda que corta. */
int ee_paths_line(const ee_paths *p, int clase, float a0, float b0, float a1, float b1,
		int *corte);
/* La misma, para un paso de una recta ya mirada: perdona el redondeo al rozar una
 * esquina. */
int ee_paths_step(const ee_paths *p, int clase, float a0, float b0, float a1, float b1,
		int *corte);
/* Punto al que ir en linea recta para llegar a (a1, b1) por un camino corto. Las celdas
 * que `clase` pisa y `vista` no, como los edificios propios, se cruzan de una en una y
 * solo si hace falta. Devuelve 1, o 0 si las dos celdas no son de la misma zona. */
int ee_paths_next(ee_paths *p, int clase, int vista, float a0, float b0, float a1, float b1,
		float *a, float *b);
/* Celdas que mide el camino mas corto entre los centros de las dos celdas, o -1 si no lo hay.
 * Recorre toda la zona: es para preguntas sueltas, no para cada paso. */
float ee_paths_length(const ee_paths *p, int clase, int de, int a);

#ifdef __cplusplus
}
#endif

#endif /* EE_PATHS_H */
