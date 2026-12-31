/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: los jugadores de un escenario en la partida.
 *
 * Un .scn tiene hasta 16 jugadores, casi todos vacios. Aqui se reparten los que tienen algo
 * entre los sitios de la partida (`team`), con su nombre, su color y sus alianzas. No conoce
 * la partida: la usan ee-play y ee-guardado. Reglas propias:
 *
 * - El jugador 1 es siempre el sitio 0, el de la pantalla. Los demas van por su numero.
 * - Quien solo tiene banderas no juega: lo suyo pasa al que mas se le parece en alianzas.
 * - Si no caben todos, los que menos tienen se juntan, tambien con el mas parecido.
 * - Si el mapa no le da ningun enemigo al jugador 1 (se los daban los guiones, que no se
 *   ejecutan), todos son sus enemigos; entre ellos se quedan como esten.
 * - Siempre hay dos sitios por lo menos: el segundo puede no ser nadie del mapa. */
#ifndef EE_ESCENARIO_H
#define EE_ESCENARIO_H

#include <stdint.h>

#include "ee/alianzas.h"
#include "ee/colores.h"
#include "ee/economy.h"
#include "ee/scn.h"
#include "ee/techtree.h"

#ifdef __cplusplus
extern "C" {
#endif

/* En bando[0] de la partida y de su cabecera: las alianzas son las del mapa. Los bandos que
 * se eligen a mano van de 0 a 4. */
#define EE_ESCENARIO_BANDOS 8

/* En la epoca inicial de la partida y de su cabecera: cada jugador empieza en la suya. Las
 * que se eligen a mano van de 0 a EE_ECONOMY_EPOCHS - 1. */
#define EE_ESCENARIO_EPOCA 100

typedef struct {
	int n;                                  /* sitios ocupados, 2 como poco */
	int sitio[EE_SCN_MAX_PLAYERS + 1];      /* de cada jugador del .scn; -1, no tiene nada */
	int jugador[EE_ALIANZAS_MAX];           /* el del .scn de cada sitio; 0, ninguno */
	uint32_t objetos[EE_ALIANZAS_MAX];      /* los suyos y los que ha recibido */
	char nombre[EE_ALIANZAS_MAX][EE_SCN_PLAYER_NAME_MAX]; /* latin-1; "" si no se sabe */
	float color[EE_ALIANZAS_MAX][3];
	unsigned char relacion[EE_ALIANZAS_MAX][EE_ALIANZAS_MAX]; /* EE_REL_* */
	int epoca[EE_ALIANZAS_MAX]; /* desde 0; -1 si no se sabe. Ver ee_escenario_epocas */
	int con_bandos;    /* 1: nombre, color y relacion son los del mapa */
	int sin_enemigos;  /* 1: en el mapa el jugador 1 no tenia ninguno */
	int juntados;      /* jugadores que comparten sitio con otro */
} ee_escenario_reparto;

/* `tope` es el numero de sitios, de 2 a EE_ALIANZAS_MAX. 0 si va bien; -1 si el escenario no
 * tiene objetos de ningun jugador (los mapas aleatorios) o no se puede leer. */
int ee_escenario_reparte(const ee_scn *s, int tope, ee_escenario_reparto *r);

/* La epoca en la que empieza cada sitio. Hasta aqui `epoca` es solo la del plan de su IA; el
 * escenario no guarda ninguna otra que se conozca, y el jugador 1 no tiene. Regla propia:
 *
 * - La de sus unidades: la mayor a la que llega al menos una de cada diez.
 * - Con plan, la mayor de las dos.
 * - Sin plan y con solo ciudadanos, la de sus edificios. Sin unidades, tambien la que mas se
 *   repite en los planes de los demas, si es mayor. */
void ee_escenario_epocas(const ee_scn *s, const ee_techtree_db *arbol, const ee_economy_db *economia,
		ee_escenario_reparto *r);

/* Epoca inicial de un sitio si la partida se ha pedido en `pedida`, que puede ser
 * EE_ESCENARIO_EPOCA. `tope` es ee_sk_match.epoca_tope: nadie empieza mas alla. */
unsigned ee_escenario_epoca(const ee_escenario_reparto *r, int sitio, unsigned pedida, unsigned tope);

/* Pone en `a`, ya empezada con r->n jugadores, las alianzas del mapa. */
void ee_escenario_alianzas(const ee_escenario_reparto *r, ee_alianzas *a);

/* El color de cada sitio: el del mapa, ajustado al de la `paleta`. Dos que no son aliados no
 * lo comparten: el segundo recibe el que mejor se distinga de los demas. */
void ee_escenario_colores(const ee_escenario_reparto *r, const ee_colores *paleta,
		ee_colores *salida);

#ifdef __cplusplus
}
#endif

#endif /* EE_ESCENARIO_H */
