/* SPDX-License-Identifier: GPL-3.0-only */
/* ee-guion pruebas: las reglas del guion, una a una, en una partida de prueba con un guion hecho
 * aqui. Cada comprobacion dice lo que ha de pasar y lo que no: si se altera la regla, falla.
 * Los numeros de los objetos son filas de dbobjects.dat del juego base.
 */
#include "ee-guion.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { CIUDADANO = 32, GARROTE = 20, CENTRO = 35, ASENTAMIENTO = 43, CASA = 37, CUARTEL = 34,
	CAPITOLIO = 41, TRANSPORTE = 111, BANDERA = 237, CAMION = 215 };
/* Filas de dbtechtree.dat: el Capitolio, el centro de ciudad y el guerrero con garrote. */
enum { TEC_CAPITOLIO = 1053, TEC_CENTRO = 1025, TEC_GARROTE = 1073 };
enum { YO = EE_GJ_JUGADOR_1, EL = EE_GJ_JUGADOR_1 + 1 };
#define FAMILIA_EDIFICIOS 18u /* la 3 de dbfamily.dat: los edificios */
#define LADO 60.0f

enum { DISPARADORES = 8, CONDICIONES = 8, EFECTOS = 8, OBJETOS = 8, ZONAS = 4, ENLACES = 4 };

typedef struct {
	ee_sk_match m;
	ee_guion g;
	ee_guion_disparador disparadores[DISPARADORES];
	ee_guion_enlace_c si[DISPARADORES][ENLACES];
	ee_guion_enlace_e hace[DISPARADORES][ENLACES];
	ee_guion_condicion condiciones[CONDICIONES];
	ee_guion_efecto efectos[EFECTOS];
	ee_guion_objeto objetos[OBJETOS];
	ee_guion_zona zonas[ZONAS];
} prueba;

static const juego *datos;
static int hechas, malas;

static void comprueba(int bien, const char *que)
{
	hechas++;
	if (bien)
		return;
	malas++;
	printf("FALLO: %s\n", que);
}

/* Tierra a un lado y a otro de un canal en x = 28..32: dos continentes. */
static int canal(const void *nada, float x, float y)
{
	(void)nada;
	(void)y;
	return x < 28.0f || x > 32.0f ? EE_SK_SUELO_TIERRA : EE_SK_SUELO_AGUA;
}

/* Una partida vacia: el jugador, un enemigo que no hace nada y el mundo. */
static prueba *empieza(void)
{
	prueba *p = (prueba *)ee_calloc(1, sizeof *p);
	int equipo[EE_SCN_MAX_PLAYERS + 1], i;

	ee_sk_init(&p->m, &datos->economia, LADO, LADO, 1000.0f);
	ee_sk_set_ground(&p->m, canal, NULL);
	ee_sk_set_techtree(&p->m, &datos->arbol);
	if (ee_sk_set_players(&p->m, 3, NULL, 1u) != 0)
		ee_fatal("no se puede preparar la partida de prueba");
	ee_sk_reset(&p->m);
	p->g.n_disparadores = DISPARADORES;
	p->g.n_condiciones = CONDICIONES;
	p->g.n_efectos = EFECTOS;
	p->g.n_objetos = OBJETOS;
	p->g.n_zonas = ZONAS;
	p->g.disparadores = p->disparadores;
	p->g.condiciones = p->condiciones;
	p->g.efectos = p->efectos;
	p->g.objetos = p->objetos;
	p->g.zonas = p->zonas;
	for (i = 0; i < DISPARADORES; i++) {
		p->disparadores[i].nombre = (char *)"";
		p->disparadores[i].condiciones = p->si[i];
		p->disparadores[i].efectos = p->hace[i];
	}
	for (i = 0; i < EFECTOS; i++)
		p->efectos[i].nombre = p->efectos[i].mensaje = p->efectos[i].texto = (char *)"";
	for (i = 0; i < OBJETOS; i++) {
		p->objetos[i].nombre = (char *)"";
		p->objetos[i].dinamico = 1;
		p->objetos[i].minimo = p->objetos[i].maximo = 1;
	}
	for (i = 0; i <= EE_SCN_MAX_PLAYERS; i++)
		equipo[i] = -1;
	equipo[0] = 2;
	equipo[1] = 0;
	equipo[2] = 1;
	if (ee_sk_guion_pon(&p->m, &p->g, equipo, 14, 1u) != 0)
		ee_fatal("no se puede poner el guion de prueba");
	p->m.guion->callado = 1;
	for (i = 0; i < EE_SK_TEAMS; i++)
		p->m.ia[i].automatico = 0;
	return p;
}

static void acaba(prueba *p)
{
	ee_sk_free(&p->m);
	free(p);
}

static void pasa_tiempo(prueba *p, float segundos)
{
	int i;

	for (i = 0; i < (int)(segundos / PASO + 0.5f); i++)
		ee_sk_update(&p->m, PASO);
}

static int pon(prueba *p, uint32_t tipo, int team, float x, float y)
{
	const ee_sk_rule *r = ee_sk_rule_of(&p->m, tipo);
	int i = ee_sk_spawn_object(&p->m, tipo, team, x, y, r ? r->building : tipo != CAMION);

	if (i < 0)
		ee_fatal("no se puede poner el objeto %u", tipo);
	pasa_tiempo(p, PASO); /* el guion la apunta en su paso */
	return i;
}

/* El objeto `n` (desde 1): los `clase` de ese dueno. */
static ee_guion_objeto *objeto(prueba *p, int n, uint32_t dueno, uint32_t clase)
{
	ee_guion_objeto *o = &p->objetos[n - 1];

	memset(o, 0, sizeof *o);
	o->nombre = (char *)"";
	o->dinamico = 1;
	o->minimo = o->maximo = 1;
	o->dueno = dueno;
	o->clase = clase;
	return o;
}

static ee_guion_condicion *condicion(prueba *p, int n, uint32_t tipo)
{
	ee_guion_condicion *c = &p->condiciones[n - 1];

	memset(c, 0, sizeof *c);
	c->nombre = (char *)"";
	c->tipo = tipo;
	return c;
}

static ee_guion_efecto *efecto(prueba *p, int n, uint32_t clase, uint32_t accion)
{
	ee_guion_efecto *e = &p->efectos[n - 1];

	memset(e, 0, sizeof *e);
	e->nombre = e->mensaje = e->texto = (char *)"";
	e->clase = clase;
	e->accion = accion;
	return e;
}

static void rectangulo(prueba *p, int n, float x0, float y0, float x1, float y1)
{
	ee_guion_zona *z = &p->zonas[n - 1];

	z->forma = EE_GZ_RECTANGULO;
	z->x0 = x0;
	z->y0 = y0;
	z->x1 = x1;
	z->y1 = y1;
}

/* La casilla del marco del juego de un punto de la rejilla. */
static void casilla(const prueba *p, float x, float y, float *a, float *b)
{
	*a = floorf(x - y + p->m.height + 0.5f);
	*b = floorf(x + y + 0.5f);
}

/* Un disparador con su condicion (0, siempre) y su efecto. */
static ee_guion_disparador *disparador(prueba *p, int i, uint32_t cond, uint32_t efec)
{
	ee_guion_disparador *d = &p->disparadores[i];

	d->n_condiciones = d->n_efectos = 1;
	memset(p->si[i], 0, sizeof p->si[i]);
	memset(p->hace[i], 0, sizeof p->hace[i]);
	p->si[i][0].condicion = cond;
	p->hace[i][0].efecto = efec;
	d->bucle = 0;
	d->segundos_cierta = 0;
	p->m.guion->disparadores[i].encendido = 1;
	p->m.guion->disparadores[i].disparado = 0;
	p->m.guion->disparadores[i].cierta = 0;
	return d;
}

static int hay(prueba *p, int n_objeto)
{
	condicion(p, CONDICIONES, EE_GC_OBJETO)->objeto = (uint32_t)n_objeto;
	return ee_sk_guion_cumple(&p->m, CONDICIONES);
}

static float variable(const prueba *p, int k)
{
	return (float)p->m.guion->variable[0][k];
}

/* El efecto `n` suma uno a la variable `cual` del jugador. */
static void cuenta(prueba *p, int n, uint32_t cual)
{
	ee_guion_efecto *e = efecto(p, n, EE_GE_JUGADOR, EE_GP_ATRIBUTO);

	e->jugador = YO;
	e->atributo_jugador = EE_GA_VARIABLE_0 + cual;
	e->modo_jugador = EE_GVJ_SUMAR;
	e->cantidad = 1;
}

/* ----------------------------------------------------------- disparadores */

static void prueba_disparadores(void)
{
	prueba *p = empieza();
	ee_guion_condicion *c;
	ee_guion_disparador *d;

	cuenta(p, 1, 0);
	cuenta(p, 2, 1);
	(void)disparador(p, 0, 0, 1);
	pasa_tiempo(p, 5.0f);
	comprueba(variable(p, 0) == 1.0f, "un disparador sin bucle dispara una sola vez");
	comprueba(p->m.guion->disparadores[0].disparado && !p->m.guion->disparadores[0].encendido,
		"al disparar se apaga y queda como disparado");
	d = disparador(p, 0, 0, 1);
	d->bucle = 1;
	pasa_tiempo(p, 5.0f);
	comprueba(variable(p, 0) == 6.0f, "en bucle dispara una vez por segundo");
	p->m.guion->disparadores[0].encendido = 0;
	pasa_tiempo(p, 5.0f);
	comprueba(variable(p, 0) == 6.0f, "apagado no dispara");
	(void)disparador(p, 0, 0, 1);
	p->si[0][0].negada = 1;
	pasa_tiempo(p, 5.0f);
	comprueba(variable(p, 0) == 6.0f, "NO siempre no se cumple nunca");
	acaba(p);

	/* cuanto ha de llevar cierta, y que vuelve a empezar si deja de estarlo */
	p = empieza();
	cuenta(p, 1, 0);
	c = condicion(p, 1, EE_GC_JUGADOR);
	c->jugador = YO;
	c->atributo = EE_GA_MADERA;
	c->comparacion = EE_G_MAYOR_IGUAL;
	c->cantidad = 100;
	p->m.stock[0][EE_RESOURCE_WOOD] = 100.0f;
	disparador(p, 0, 1, 1)->segundos_cierta = 5;
	pasa_tiempo(p, 4.0f);
	comprueba(variable(p, 0) == 0.0f, "no dispara antes de llevar cierta lo que pide");
	p->m.stock[0][EE_RESOURCE_WOOD] = 0.0f;
	pasa_tiempo(p, 2.0f);
	p->m.stock[0][EE_RESOURCE_WOOD] = 100.0f;
	pasa_tiempo(p, 4.0f);
	comprueba(variable(p, 0) == 0.0f, "si deja de ser cierta, la cuenta vuelve a empezar");
	pasa_tiempo(p, 3.0f);
	comprueba(variable(p, 0) == 1.0f, "dispara cuando la lleva");
	acaba(p);

	/* Y ata mas que O: (no Y si) O si */
	p = empieza();
	cuenta(p, 1, 0);
	(void)disparador(p, 0, 0, 1);
	p->disparadores[0].n_condiciones = 3;
	p->si[0][0].negada = 1;
	p->si[0][0].union_ = EE_GUION_Y;
	p->si[0][1].union_ = EE_GUION_O;
	pasa_tiempo(p, 2.0f);
	comprueba(variable(p, 0) == 1.0f, "falso Y cierto O cierto es cierto");
	(void)disparador(p, 0, 0, 1);
	p->disparadores[0].n_condiciones = 3;
	p->si[0][0].union_ = EE_GUION_O;
	p->si[0][1].negada = 1;
	p->si[0][1].union_ = EE_GUION_Y;
	pasa_tiempo(p, 2.0f);
	comprueba(variable(p, 0) == 2.0f, "cierto O falso Y cierto es cierto");
	(void)disparador(p, 0, 0, 1);
	p->disparadores[0].n_condiciones = 3;
	p->si[0][0].union_ = EE_GUION_Y;
	p->si[0][1].negada = 1;
	p->si[0][1].union_ = EE_GUION_Y;
	pasa_tiempo(p, 2.0f);
	comprueba(variable(p, 0) == 2.0f, "cierto Y falso Y cierto es falso");
	acaba(p);

	/* retardos, y efectos separados por O: solo uno */
	p = empieza();
	cuenta(p, 1, 0);
	cuenta(p, 2, 1);
	(void)disparador(p, 0, 0, 1);
	p->hace[0][0].retardo = 10;
	pasa_tiempo(p, 8.0f);
	comprueba(variable(p, 0) == 0.0f, "un efecto con retardo espera");
	p->m.guion->disparadores[0].encendido = 0;
	pasa_tiempo(p, 5.0f);
	comprueba(variable(p, 0) == 1.0f, "y se hace aunque su disparador ya este apagado");
	(void)disparador(p, 1, 0, 1);
	p->disparadores[1].n_efectos = 2;
	p->disparadores[1].bucle = 1;
	p->hace[1][0].union_ = EE_GUION_O;
	p->hace[1][1].efecto = 2;
	p->m.guion->variable[0][0] = p->m.guion->variable[0][1] = 0;
	pasa_tiempo(p, 30.0f);
	comprueba(variable(p, 0) + variable(p, 1) == 30.0f, "de los efectos separados por O se hace uno");
	comprueba(variable(p, 0) > 0.0f && variable(p, 1) > 0.0f, "y no siempre el mismo");
	acaba(p);

	/* encender y apagar otro, y la condicion que mira a otro */
	p = empieza();
	cuenta(p, 1, 0);
	efecto(p, 3, EE_GE_DISPARADOR, EE_GD_ENCENDER)->disparador = 1;
	efecto(p, 4, EE_GE_DISPARADOR, EE_GD_APAGAR)->disparador = 1;
	c = condicion(p, 2, EE_GC_DISPARADOR);
	c->disparador = 1;
	disparador(p, 1, 0, 1)->bucle = 1;
	p->m.guion->disparadores[1].encendido = 0;
	pasa_tiempo(p, 3.0f);
	comprueba(!ee_sk_guion_cumple(&p->m, 2) && variable(p, 0) == 0.0f, "aun no ha disparado");
	ee_sk_guion_haz(&p->m, 3);
	c->encendido = 1;
	comprueba(ee_sk_guion_cumple(&p->m, 2), "encender otro disparador");
	c->encendido = 0;
	pasa_tiempo(p, 3.0f);
	comprueba(ee_sk_guion_cumple(&p->m, 2) && variable(p, 0) > 0.0f, "el encendido dispara");
	ee_sk_guion_haz(&p->m, 4);
	p->m.guion->variable[0][0] = 0;
	pasa_tiempo(p, 3.0f);
	comprueba(variable(p, 0) == 0.0f, "apagar otro disparador");
	acaba(p);
}

/* ------------------------------------------------------------ condiciones */

static void prueba_objetos(void)
{
	prueba *p = empieza();
	ee_guion_objeto *o;
	int uno, dos, centro, barco, otro, i;
	float a, b;

	uno = pon(p, GARROTE, 0, 10.0f, 30.0f);
	dos = pon(p, GARROTE, 0, 14.0f, 30.0f);
	(void)pon(p, GARROTE, 1, 50.0f, 30.0f);
	pasa_tiempo(p, 0.2f);
	o = objeto(p, 1, YO, GARROTE);
	o->minimo = o->maximo = 2;
	comprueba(hay(p, 1), "hay dos de esa clase y dueno");
	o->minimo = o->maximo = 3;
	comprueba(!hay(p, 1), "pero no tres: el del enemigo no cuenta");
	o = objeto(p, 1, EE_GJ_CUALQUIERA_SIN_MUNDO, GARROTE);
	o->minimo = o->maximo = 3;
	comprueba(hay(p, 1), "de cualquier jugador, tres");
	(void)objeto(p, 1, YO, CUARTEL);
	comprueba(!hay(p, 1), "de otra clase no hay");
	/* una familia que no contiene la clase no estorba; sola, elige por familia */
	objeto(p, 1, YO, GARROTE)->familia = FAMILIA_EDIFICIOS;
	comprueba(hay(p, 1), "la clase manda sobre una familia que no la contiene");
	objeto(p, 1, YO, 0)->familia = FAMILIA_EDIFICIOS;
	comprueba(!hay(p, 1), "de la familia de los edificios no hay");
	(void)pon(p, CASA, 0, 6.0f, 40.0f);
	comprueba(hay(p, 1), "ahora si");

	/* zonas: el rectangulo incluye sus dos esquinas */
	casilla(p, 10.0f, 30.0f, &a, &b);
	rectangulo(p, 1, a, b, a, b);
	o = objeto(p, 1, YO, GARROTE);
	o->en_zona = EE_G3_SI;
	o->zona = EE_GUION_ZONA;
	comprueba(hay(p, 1), "en su casilla");
	o->minimo = o->maximo = 2;
	comprueba(!hay(p, 1), "el otro esta fuera de la zona");
	o->minimo = o->maximo = 1;
	rectangulo(p, 1, a + 1.0f, b, a + 1.0f, b);
	comprueba(!hay(p, 1), "la casilla de al lado no es la suya");
	o->en_zona = EE_G3_NO;
	comprueba(hay(p, 1), "NO en la zona");
	/* un continente es la tierra que no corta el agua */
	casilla(p, 5.0f, 30.0f, &a, &b);
	p->zonas[1].forma = EE_GZ_CONTINENTE;
	p->zonas[1].x = a;
	p->zonas[1].y = b;
	o = objeto(p, 1, YO, GARROTE);
	o->en_zona = EE_G3_SI;
	o->zona = EE_GUION_ZONA + 1u;
	o->minimo = o->maximo = 2;
	comprueba(hay(p, 1), "los dos estan en el continente");
	o->dueno = EL;
	o->minimo = o->maximo = 1;
	comprueba(!hay(p, 1), "el enemigo, al otro lado del canal, no");

	/* cerca de otro */
	o = objeto(p, 1, YO, GARROTE);
	o->cerca_de = EE_G3_SI;
	o->cercania = 2;
	o->objeto_cercano = 2;
	(void)objeto(p, 2, EL, GARROTE);
	comprueba(!hay(p, 1), "no esta al lado del enemigo");
	i = pon(p, GARROTE, 1, 11.0f, 30.0f);
	comprueba(hay(p, 1), "y ahora si");
	ee_sk_guion_saca(&p->m, i);
	comprueba(!hay(p, 1), "fuera del mapa no se esta al lado de nadie");

	/* el de dentro no pone tope: dos en el continente y uno de ellos en la zona */
	casilla(p, 14.0f, 30.0f, &a, &b);
	rectangulo(p, 1, a, b, a, b);
	o = objeto(p, 2, YO, 0);
	o->en_zona = EE_G3_SI;
	o->zona = EE_GUION_ZONA + 1u;
	o = objeto(p, 1, YO, 0);
	o->usa_objeto = 2;
	o->en_zona = EE_G3_SI;
	o->zona = EE_GUION_ZONA;
	comprueba(hay(p, 1), "un objeto dentro de otro los mira a todos");

	/* atributos: vida, y en tanto por ciento */
	o = objeto(p, 1, YO, GARROTE);
	o->con_atributo = EE_G3_SI;
	o->atributo = EE_GU_VIDA;
	o->porcentaje = 1;
	o->atributo_max = 50;
	comprueba(!hay(p, 1), "nadie esta a media vida");
	p->m.entities[uno].hp = 0.5f * p->m.entities[uno].max_hp;
	comprueba(hay(p, 1), "el herido, si");
	o->porcentaje = 0;
	o->atributo_min = 1;
	comprueba(!hay(p, 1), "en puntos tiene mas de cincuenta");
	p->m.entities[uno].hp = p->m.entities[uno].max_hp;

	/* elegido */
	o = objeto(p, 1, YO, GARROTE);
	o->elegido = EE_G3_SI;
	o->elegido_por = YO;
	comprueba(!hay(p, 1), "nadie esta elegido");
	ee_sk_guion_elegidas(&p->m, &dos, 1);
	comprueba(hay(p, 1), "elegido por el jugador");
	o->elegido_por = EL;
	comprueba(!hay(p, 1), "pero no por el otro");

	/* sin acabar no vale lo que se pide construido, y acabado vale aunque diga 1..1 % */
	centro = pon(p, ASENTAMIENTO, 0, 20.0f, 50.0f);
	o = objeto(p, 1, YO, ASENTAMIENTO);
	o->con_atributo = EE_G3_SI;
	o->atributo = EE_GU_CONSTRUIDO;
	o->atributo_min = o->atributo_max = 1;
	o->porcentaje = 1;
	comprueba(hay(p, 1), "construido, aunque se pida en tanto por ciento");
	p->m.entities[centro].under_construction = 1;
	comprueba(!hay(p, 1), "una obra no esta construida");
	p->m.entities[centro].under_construction = 0;

	/* la carga son unidades, no plazas */
	barco = pon(p, TRANSPORTE, 0, 29.5f, 30.0f);
	p->m.entities[uno].x = 27.5f;
	pasa_tiempo(p, 0.2f);
	(void)ee_sk_order_board(&p->m, 0, &uno, 1, barco);
	pasa_tiempo(p, 10.0f);
	o = objeto(p, 1, YO, TRANSPORTE);
	o->con_atributo = EE_G3_SI;
	o->atributo = EE_GU_CARGA;
	o->atributo_min = o->atributo_max = 1;
	comprueba(ee_sk_aboard(&p->m.entities[uno]) && hay(p, 1), "un barco con uno a bordo lleva 1");
	otro = pon(p, GARROTE, 1, 27.5f, p->m.entities[barco].y);
	o = objeto(p, 1, YO, GARROTE);
	o->cerca_de = EE_G3_SI;
	o->objeto_cercano = 2;
	(void)objeto(p, 2, EL, GARROTE);
	comprueba(!hay(p, 1), "quien va dentro no esta cerca de nadie");
	o = objeto(p, 1, YO, GARROTE);
	o->minimo = o->maximo = 1;
	o->en_zona = EE_G3_SI;
	o->zona = EE_GUION_FUERA;
	comprueba(hay(p, 1), "y esta fuera del mapa");

	/* un camion lleva gente, y la deja donde esta (sin nadie que le pegue mientras) */
	p->m.entities[otro].alive = 0;
	(void)ee_sk_order_unload(&p->m, 0, &barco, 1, 1, 0.0f, 0.0f);
	pasa_tiempo(p, 5.0f);
	comprueba(!hay(p, 1), "al bajar vuelve al mapa");
	barco = pon(p, CAMION, 0, p->m.entities[uno].x, p->m.entities[uno].y + 4.0f);
	(void)ee_sk_order_board(&p->m, 0, &uno, 1, barco);
	pasa_tiempo(p, 15.0f);
	comprueba(ee_sk_aboard(&p->m.entities[uno]) && hay(p, 1), "un camion lleva a uno");
	(void)ee_sk_order_unload(&p->m, 0, &barco, 1, 1, 0.0f, 0.0f);
	pasa_tiempo(p, 5.0f);
	comprueba(!ee_sk_aboard(&p->m.entities[uno]) && !hay(p, 1), "y lo deja a su lado");
	acaba(p);
}

/* un aliado no ensena lo que ve: hay que encontrarlo */
static void prueba_vista(void)
{
	prueba *p = empieza();
	ee_guion_objeto *o;
	int uno;

	uno = pon(p, GARROTE, 0, 10.0f, 30.0f);
	(void)pon(p, GARROTE, 1, 50.0f, 30.0f);
	ee_sk_set_fog(&p->m, EE_SK_MAPA_POR_EXPLORAR);
	p->m.alianzas.aliados[0] = p->m.alianzas.aliados[1] = 3u;
	ee_sk_relaciones(&p->m);
	pasa_tiempo(p, 1.0f);
	comprueba(ee_sk_aliados(&p->m, 0, 1), "son aliados");
	o = objeto(p, 1, EL, GARROTE);
	o->visible = EE_G3_SI;
	o->visible_por = YO;
	comprueba(!hay(p, 1), "un aliado lejos no esta a la vista");
	p->m.entities[uno].x = p->m.entities[uno].goal_x = 48.5f;
	pasa_tiempo(p, 1.0f);
	comprueba(hay(p, 1), "y de cerca, si");
	acaba(p);
}

static int compara_con(prueba *p, uint32_t atributo, uint32_t como, int cantidad)
{
	ee_guion_condicion *c = condicion(p, 1, EE_GC_JUGADOR);

	c->jugador = YO;
	c->atributo = atributo;
	c->comparacion = como;
	c->cantidad = (uint32_t)cantidad;
	return ee_sk_guion_cumple(&p->m, 1);
}

static void prueba_jugador(void)
{
	prueba *p = empieza();
	ee_guion_condicion *c;
	int k;
	/* menor, menor o igual, igual, mayor o igual y mayor, con 99, 100 y 101 */
	static const char vale[5][3] = { { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 }, { 0, 1, 1 }, { 0, 0, 1 } };

	for (k = 0; k < 15; k++) {
		p->m.stock[0][EE_RESOURCE_GOLD] = 99.0f + (float)(k % 3);
		comprueba(compara_con(p, EE_GA_ORO, (uint32_t)(k / 3), 100) == vale[k / 3][k % 3],
			"las comparaciones de un atributo de jugador");
	}
	for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++)
		p->m.stock[0][k] = 0.0f;
	p->m.stock[0][EE_RESOURCE_GOLD] = 50.0f;
	comprueba(compara_con(p, EE_GA_ALGUN_RECURSO, EE_G_MAYOR_IGUAL, 50) &&
		!compara_con(p, EE_GA_TODOS_RECURSOS, EE_G_MAYOR_IGUAL, 50), "algun recurso no es todos");
	comprueba(compara_con(p, EE_GA_MADERA, EE_G_IGUAL, 0) && compara_con(p, EE_GA_ORO, EE_G_IGUAL, 50),
		"cada recurso es el suyo");

	/* la poblacion: ni banderas ni bengalas */
	(void)pon(p, GARROTE, 0, 10.0f, 30.0f);
	(void)pon(p, CIUDADANO, 0, 12.0f, 30.0f);
	(void)pon(p, CASA, 0, 6.0f, 40.0f);
	k = pon(p, BANDERA, 0, 14.0f, 34.0f);
	p->m.entities[k].marcas |= EE_SK_MARCA_ADORNO;
	pasa_tiempo(p, 0.2f);
	comprueba(compara_con(p, EE_GA_POBLACION, EE_G_IGUAL, 2), "la poblacion son las unidades");
	comprueba(compara_con(p, EE_GA_CIUDADANOS, EE_G_IGUAL, 1) &&
		compara_con(p, EE_GA_EJERCITO, EE_G_IGUAL, 1), "ciudadanos y ejercito se cuentan aparte");

	/* con el atributo de otro jugador */
	c = condicion(p, 1, EE_GC_JUGADOR);
	c->jugador = YO;
	c->atributo = c->atributo2 = EE_GA_HIERRO;
	c->con_jugador2 = 1;
	c->jugador2 = EL;
	c->comparacion = EE_G_MAYOR;
	p->m.stock[0][EE_RESOURCE_IRON] = 10.0f;
	p->m.stock[1][EE_RESOURCE_IRON] = 20.0f;
	comprueba(!ee_sk_guion_cumple(&p->m, 1), "menos hierro que el otro");
	p->m.stock[0][EE_RESOURCE_IRON] = 30.0f;
	comprueba(ee_sk_guion_cumple(&p->m, 1), "mas hierro que el otro");

	/* epocas y tecnologias */
	c = condicion(p, 1, EE_GC_TECNOLOGIA);
	c->jugador = YO;
	c->tecnologia = 1;
	comprueba(!ee_sk_guion_cumple(&p->m, 1), "aun esta en la primera epoca");
	p->m.epoch[0] = 1;
	comprueba(ee_sk_guion_cumple(&p->m, 1), "la tecnologia 1 es la segunda epoca");

	/* diplomacia */
	c = condicion(p, 1, EE_GC_DIPLOMACIA);
	c->jugador = YO;
	c->jugador2 = EL;
	c->diplomacia = 1;
	comprueba(ee_sk_guion_cumple(&p->m, 1), "son enemigos");
	c->diplomacia = 0;
	comprueba(!ee_sk_guion_cumple(&p->m, 1), "y no aliados");

	/* tiempo, dificultad y lo que escribe el jugador */
	c = condicion(p, 1, EE_GC_PARTIDA);
	c->es_tiempo = 1;
	c->tiempo_min = 10;
	c->tiempo_max = 12;
	comprueba(!ee_sk_guion_cumple(&p->m, 1), "aun no es la hora");
	pasa_tiempo(p, 11.0f);
	comprueba(ee_sk_guion_cumple(&p->m, 1), "entre 10 y 12 segundos");
	pasa_tiempo(p, 3.0f);
	comprueba(!ee_sk_guion_cumple(&p->m, 1), "ya ha pasado");
	c->es_tiempo = 0;
	c->dificultad = 2;
	comprueba(!ee_sk_guion_cumple(&p->m, 1), "no se juega en dificil");
	p->m.guion->dificultad = 2;
	comprueba(ee_sk_guion_cumple(&p->m, 1), "ahora si");
	c = condicion(p, 1, EE_GC_CHARLA);
	c->charla = (char *)"win";
	comprueba(!ee_sk_guion_cumple(&p->m, 1), "no ha escrito nada");
	ee_sk_guion_escribe(&p->m, "I WIN now");
	comprueba(ee_sk_guion_cumple(&p->m, 1), "lo escrito, sin mirar mayusculas");
	acaba(p);
}

/* --------------------------------------------------------------- efectos */

static void hazlo(prueba *p, int n)
{
	ee_sk_guion_haz(&p->m, (uint32_t)n);
}

static void prueba_efectos_de_objeto(void)
{
	prueba *p = empieza();
	ee_guion_efecto *e;
	ee_guion_objeto *o;
	int uno, i, v[8];
	float a, b, x;

	/* crear en una zona, y las que se pidan */
	casilla(p, 12.0f, 30.0f, &a, &b);
	rectangulo(p, 1, a - 2.0f, b - 2.0f, a + 2.0f, b + 2.0f);
	o = objeto(p, 1, YO, GARROTE);
	o->minimo = o->maximo = 3;
	o->en_zona = EE_G3_SI;
	o->zona = EE_GUION_ZONA;
	efecto(p, 1, EE_GE_OBJETO, EE_GO_CREAR)->objeto = 1;
	hazlo(p, 1);
	comprueba(ee_sk_guion_busca(&p->m, 1, v, 8) == 3 && ee_sk_population(&p->m, 0) == 3,
		"crea las que se piden, en su zona");
	uno = v[0];

	/* congelada no obedece; descongelada, si */
	e = efecto(p, 2, EE_GE_OBJETO, EE_GO_MANDAR_A_ZONA);
	e->objeto = 1;
	e->zona_destino = EE_GUION_ZONA + 1u;
	casilla(p, 12.0f, 45.0f, &a, &b);
	rectangulo(p, 2, a, b, a, b);
	efecto(p, 3, EE_GE_OBJETO, EE_GO_CONGELAR)->objeto = 1;
	efecto(p, 4, EE_GE_OBJETO, EE_GO_DESCONGELAR)->objeto = 1;
	x = p->m.entities[uno].y;
	hazlo(p, 3);
	ee_sk_order_move(&p->m, 0, &uno, 1, 12.0f, 45.0f);
	(void)pon(p, GARROTE, 1, 11.0f, x);
	pasa_tiempo(p, 10.0f);
	comprueba(p->m.entities[uno].y == x && p->m.entities[uno].hp == p->m.entities[uno].max_hp,
		"congelada ni obedece ni recibe dano");
	hazlo(p, 2);
	comprueba(!(p->m.entities[uno].marcas & EE_SK_MARCA_CONGELADA), "mandarla la descongela");
	hazlo(p, 3);
	hazlo(p, 4);
	hazlo(p, 2);
	pasa_tiempo(p, 60.0f);
	comprueba(p->m.entities[uno].y > 42.0f && !hay(p, 1), "descongelada va a la zona");

	/* atributos: poner, restar y en tanto por ciento; a cero, muere */
	(void)objeto(p, 1, YO, GARROTE);
	e = efecto(p, 5, EE_GE_OBJETO, EE_GO_ATRIBUTO);
	e->objeto = 1;
	e->atributo = EE_GU_VIDA;
	e->modo = EE_GV_PONER;
	e->valor = 50;
	e->porcentaje = 1;
	hazlo(p, 5);
	i = ee_sk_guion_busca(&p->m, 1, v, 8) ? v[0] : 0;
	comprueba(fabsf(p->m.entities[i].hp - 0.5f * p->m.entities[i].max_hp) < 0.01f, "vida al 50 %");
	e->porcentaje = 0;
	e->modo = EE_GV_RESTAR;
	e->valor = 10;
	hazlo(p, 5);
	comprueba(fabsf(p->m.entities[i].hp - 0.5f * p->m.entities[i].max_hp + 10.0f) < 0.01f,
		"y diez puntos menos");
	e->valor = 5000;
	hazlo(p, 5);
	comprueba(!p->m.entities[i].alive && ee_sk_population(&p->m, 0) == 2, "sin vida, muere");
	pasa_tiempo(p, PASO);
	e = efecto(p, 5, EE_GE_OBJETO, EE_GO_CLASE);
	e->objeto = 1;
	e->atributo = EE_GU_MAS_VIDA;
	e->modo = EE_GV_SUMAR;
	e->valor = 100;
	e->porcentaje = 1;
	i = ee_sk_guion_busca(&p->m, 1, v, 8) ? v[0] : 0;
	x = p->m.entities[i].max_hp;
	hazlo(p, 5);
	comprueba(fabsf(p->m.entities[i].max_hp - 2.0f * x) < 1.0f, "la clase entera, el doble de vida");

	/* de otro dueno, y nombre por clase y jugador */
	e = efecto(p, 6, EE_GE_OBJETO, EE_GO_DUENO);
	e->objeto = 1;
	e->dueno = EL;
	hazlo(p, 6);
	comprueba(p->m.entities[i].team == 1 && ee_sk_population(&p->m, 0) == 1, "cambia de dueno una");
	e = efecto(p, 6, EE_GE_OBJETO, EE_GO_NOMBRE);
	e->objeto = 1;
	e->clase_nombre = (char *)"Hierakles";
	hazlo(p, 6);
	comprueba(ee_sk_guion_nombre(&p->m, 0, GARROTE) != NULL && !ee_sk_guion_nombre(&p->m, 1, GARROTE),
		"el nombre es de la clase de ese jugador");

	/* matar deja cadaver y quitar, no */
	o = objeto(p, 2, YO, GARROTE);
	o->con_estado = EE_G3_SI;
	o->estado = 6002;
	efecto(p, 7, EE_GE_OBJETO, EE_GO_QUITAR)->objeto = 1;
	efecto(p, 8, EE_GE_OBJETO, EE_GO_MATAR)->objeto = 1;
	pasa_tiempo(p, 60.0f);
	hazlo(p, 7);
	pasa_tiempo(p, 0.2f);
	comprueba(!hay(p, 1) && !hay(p, 2), "la quitada desaparece sin cadaver");
	i = pon(p, GARROTE, 0, 20.0f, 20.0f);
	pasa_tiempo(p, 0.2f);
	hazlo(p, 8);
	pasa_tiempo(p, 5.0f);
	comprueba(!p->m.entities[i].alive && hay(p, 2), "la muerta deja el suyo");
	acaba(p);
}

static void prueba_efectos_de_jugador(void)
{
	prueba *p = empieza();
	ee_guion_efecto *e;
	int cuartel;

	e = efecto(p, 1, EE_GE_JUGADOR, EE_GP_ATRIBUTO);
	e->jugador = YO;
	e->atributo_jugador = EE_GA_MADERA;
	e->modo_jugador = EE_GVJ_PONER;
	e->cantidad = 300;
	hazlo(p, 1);
	e->modo_jugador = EE_GVJ_SUMAR;
	e->cantidad = 50;
	hazlo(p, 1);
	e->modo_jugador = EE_GVJ_RESTAR;
	e->cantidad = 100;
	hazlo(p, 1);
	comprueba(p->m.stock[0][EE_RESOURCE_WOOD] == 250.0f, "poner, sumar y restar un recurso");
	e->cantidad = 1000;
	hazlo(p, 1);
	comprueba(p->m.stock[0][EE_RESOURCE_WOOD] == 0.0f, "sin pasar de cero");

	/* quitar una tecnologia y volver a darla */
	cuartel = pon(p, CUARTEL, 0, 10.0f, 30.0f);
	(void)cuartel;
	comprueba(ee_sk_available(&p->m, 0, GARROTE), "el guerrero se puede entrenar");
	e = efecto(p, 2, EE_GE_JUGADOR, EE_GP_TECNOLOGIA);
	e->jugador = YO;
	e->tecnologia = TEC_GARROTE;
	hazlo(p, 2);
	comprueba(!ee_sk_available(&p->m, 0, GARROTE) && ee_sk_available(&p->m, 1, GARROTE),
		"quitada, ya no; y solo a ese jugador");
	e->dar = 1;
	hazlo(p, 2);
	comprueba(ee_sk_available(&p->m, 0, GARROTE), "dada, otra vez");

	/* diplomacia */
	e = efecto(p, 3, EE_GE_JUGADOR, EE_GP_DIPLOMACIA);
	e->jugador = YO;
	e->jugador2 = EL;
	hazlo(p, 3);
	e->jugador = EL;
	e->jugador2 = YO;
	hazlo(p, 3);
	comprueba(ee_sk_aliados(&p->m, 0, 1), "aliados cuando lo dicen los dos efectos");
	e->diplomacia = 1;
	hazlo(p, 3);
	comprueba(ee_sk_enemigos(&p->m, 1, 0), "y enemigos otra vez");

	/* la derrota de otro no acaba la partida; la victoria de un enemigo es perder */
	e = efecto(p, 4, EE_GE_JUGADOR, EE_GP_DERROTA);
	e->jugador = EL;
	hazlo(p, 4);
	comprueba(p->m.result == 0, "la derrota del otro no acaba la mision");
	e = efecto(p, 5, EE_GE_JUGADOR, EE_GP_VICTORIA);
	e->jugador = YO;
	hazlo(p, 5);
	comprueba(p->m.result == 1, "la victoria del jugador es ganar");
	p->m.result = 0;
	e->jugador = EL;
	hazlo(p, 5);
	comprueba(p->m.result == -1, "la victoria del enemigo es perder");
	p->m.result = 0;
	efecto(p, 6, EE_GE_JUGADOR, EE_GP_DERROTA)->jugador = YO;
	hazlo(p, 6);
	comprueba(p->m.result == -1, "y la derrota propia, tambien");
	acaba(p);
}

static void prueba_cinematica(void)
{
	prueba *p = empieza();

	cuenta(p, 1, 0);
	cuenta(p, 2, 1);
	(void)efecto(p, 3, EE_GE_PARTIDA, EE_GT_EMPIEZA_CINEMATICA);
	(void)efecto(p, 4, EE_GE_PARTIDA, EE_GT_ACABA_CINEMATICA);
	p->efectos[2].velocidad = 1.0f;
	/* dentro de la cinematica, el efecto 1 a los 8 s; detras de su final, el 2 */
	(void)disparador(p, 0, 0, 3);
	p->disparadores[0].n_efectos = 4;
	p->hace[0][1].efecto = 1;
	p->hace[0][1].retardo = 8;
	p->hace[0][2].efecto = 4;
	p->hace[0][2].retardo = 10;
	p->hace[0][3].efecto = 2;
	p->hace[0][3].retardo = 12;
	pasa_tiempo(p, 3.0f);
	comprueba(ee_sk_guion_cine(&p->m) > 0.0f, "empieza la cinematica");
	comprueba(ee_sk_guion_salta_cine(&p->m) == 1 && ee_sk_guion_cine(&p->m) == 0.0f, "se puede saltar");
	pasa_tiempo(p, 15.0f);
	comprueba(variable(p, 0) == 0.0f && variable(p, 1) == 1.0f,
		"lo de dentro se pierde y lo de detras se hace");
	acaba(p);

	/* otro con las mismas condiciones dispara a la vez, pero lo que hace espera al final */
	p = empieza();
	cuenta(p, 1, 0);
	cuenta(p, 2, 1);
	(void)efecto(p, 3, EE_GE_PARTIDA, EE_GT_EMPIEZA_CINEMATICA);
	(void)efecto(p, 4, EE_GE_PARTIDA, EE_GT_ACABA_CINEMATICA);
	p->efectos[2].velocidad = 1.0f;
	(void)disparador(p, 0, 0, 3);
	p->disparadores[0].n_efectos = 2;
	p->hace[0][1].efecto = 4;
	p->hace[0][1].retardo = 10;
	(void)disparador(p, 1, 0, 1);
	p->disparadores[1].n_efectos = 2;
	p->hace[1][1].efecto = 2;
	p->hace[1][1].retardo = 3;
	pasa_tiempo(p, 5.0f);
	comprueba(ee_sk_guion_cine(&p->m) > 0.0f && p->m.guion->disparadores[1].disparado,
		"el que empieza a la vez que la cinematica dispara");
	comprueba(variable(p, 0) == 0.0f, "y espera a que acabe");
	pasa_tiempo(p, 6.5f);
	comprueba(ee_sk_guion_cine(&p->m) == 0.0f && variable(p, 0) == 1.0f, "para hacer lo suyo");
	comprueba(variable(p, 1) == 0.0f, "los retardos se cuentan desde ahi");
	pasa_tiempo(p, 3.0f);
	comprueba(variable(p, 1) == 1.0f, "y tambien se hacen");
	acaba(p);
}

/* ------------------------------------------------- reglas de las misiones */

static void quita(prueba *p, int team, uint32_t tech)
{
	p->m.guion->tecnologias[(size_t)team * p->m.guion->n_tecnologias + tech] = EE_SG_TEC_QUITADA;
}

static void prueba_reglas(void)
{
	prueba *p = empieza();
	int gente[5], i, casa;
	ee_guion_objeto *o;
	ee_guion_efecto *e;

	/* un Capitolio desde cero, si el arbol lo deja y no hay ni Capitolio ni centro de ciudad */
	comprueba(ee_sk_can_found(&p->m, 0), "sin ciudad se puede fundar un Capitolio");
	quita(p, 0, TEC_CAPITOLIO);
	comprueba(!ee_sk_can_found(&p->m, 0), "con su tecnologia quitada, no");
	comprueba(ee_sk_can_found(&p->m, 1), "al otro no le afecta");
	(void)pon(p, CENTRO, 1, 50.0f, 30.0f);
	comprueba(!ee_sk_can_found(&p->m, 1), "con un centro de ciudad, tampoco");
	acaba(p);

	/* un asentamiento lleno pasa a centro de ciudad, salvo que el guion lo haya quitado */
	p = empieza();
	casa = pon(p, ASENTAMIENTO, 0, 10.0f, 30.0f);
	quita(p, 0, TEC_CENTRO);
	for (i = 0; i < 5; i++)
		gente[i] = pon(p, CIUDADANO, 0, 12.0f + (float)i, 34.0f);
	pasa_tiempo(p, 0.2f);
	(void)ee_sk_order_populate(&p->m, 0, gente, 5, casa);
	pasa_tiempo(p, 60.0f);
	comprueba(p->m.entities[casa].type_id == ASENTAMIENTO && p->m.entities[casa].dentro == 5,
		"lleno, pero sin la mejora");
	e = efecto(p, 1, EE_GE_JUGADOR, EE_GP_TECNOLOGIA);
	e->jugador = YO;
	e->tecnologia = TEC_CENTRO;
	e->dar = 1;
	hazlo(p, 1);
	comprueba(p->m.entities[casa].type_id == CENTRO, "al darla, el que estaba lleno mejora");
	acaba(p);

	/* los edificios que da el guion cuentan para avanzar de epoca; las casas, no */
	p = empieza();
	(void)pon(p, CASA, 1, 50.0f, 20.0f);
	(void)pon(p, CUARTEL, 1, 50.0f, 30.0f);
	pasa_tiempo(p, 0.2f);
	o = objeto(p, 1, EL, 0);
	o->familia = FAMILIA_EDIFICIOS;
	o->maximo = 9;
	e = efecto(p, 1, EE_GE_OBJETO, EE_GO_DUENO);
	e->objeto = 1;
	e->dueno = YO;
	hazlo(p, 1);
	comprueba(p->m.edificios_nuevos[0] == 1, "de una casa y un cuartel dados cuenta el cuartel");
	acaba(p);

	/* lo que hace el jugador no lo decide la capital, sino el guion */
	p = empieza();
	(void)pon(p, GARROTE, 1, 50.0f, 30.0f);
	pasa_tiempo(p, 30.0f);
	comprueba(p->m.result == 0, "sin nada en el mapa no se pierde: lo dice el guion");
	acaba(p);
}

int cmd_pruebas(int argc, char **argv)
{
	juego j;

	if (argc != 1)
		uso();
	abre_juego(&j, argv[0]);
	datos = &j;
	prueba_disparadores();
	prueba_objetos();
	prueba_vista();
	prueba_jugador();
	prueba_efectos_de_objeto();
	prueba_efectos_de_jugador();
	prueba_cinematica();
	prueba_reglas();
	printf("guion: %d comprobaciones, %d fallos\n", hechas, malas);
	return malas ? 1 : 0;
}
