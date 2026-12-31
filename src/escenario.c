/* SPDX-License-Identifier: GPL-3.0-only */
/* Los jugadores de un escenario en la partida; ver ee/escenario.h. */
#include "ee/escenario.h"

#include <stdlib.h>
#include <string.h>

/* "x Flag 1" y "x Flag 2" de dbobjects.dat, iguales en los dos juegos. */
#define BANDERA_1 237u
#define BANDERA_2 244u

/* Familia de Poseidon (dbfamily.dat): lo invoca un profeta y no dice la epoca de nadie. */
#define FAMILIA_POSEIDON 43u

#define JUGADORES (EE_SCN_MAX_PLAYERS + 1) /* el 0 es el mundo */

typedef struct {
	uint32_t objetos[JUGADORES]; /* todos */
	uint32_t cuentan[JUGADORES]; /* los que no son banderas */
	ee_scn_bando bandos[EE_SCN_MAX_PLAYERS];
	const ee_scn_bando *de[JUGADORES]; /* el bando de cada uno, o NULL */
} jugadores;

/* Si el mapa no lo dice, todos contra el jugador 1. */
static int aliados(const jugadores *q, int a, int b)
{
	if (!q->de[a] || !q->de[b])
		return a != 1 && b != 1;
	return q->de[a]->relacion[b] == EE_SCN_ALIADO;
}

/* Lo parecidos que son `a` y `b` en alianzas: que esten igual con el 1 pesa mas que todo lo
 * demas, y despues que sean aliados. */
static int parecido(const jugadores *q, const int sitio[JUGADORES], int a, int b)
{
	int puntos = 0, k;

	if (aliados(q, a, 1) == (b == 1 || aliados(q, b, 1)))
		puntos += 1000;
	if (aliados(q, a, b))
		puntos += 100;
	for (k = 1; k < JUGADORES; k++)
		if (k != a && k != b && sitio[k] >= 0 && aliados(q, a, k) == aliados(q, b, k))
			puntos++;
	return puntos;
}

/* Con quien se junta el jugador `a`: otro que tenga sitio. El 1, el de la pantalla, solo si
 * son aliados o no hay nadie mas. 0 si no queda ninguno. */
static int con_quien(const jugadores *q, const int sitio[JUGADORES], int a)
{
	int k, mejor = 0, puntos = -1;

	for (k = 1; k < JUGADORES; k++) {
		int p;

		if (k == a || sitio[k] < 0)
			continue;
		p = k == 1 && !aliados(q, a, 1) ? 0 : parecido(q, sitio, a, k);
		if (p > puntos) {
			mejor = k;
			puntos = p;
		}
	}
	return mejor;
}

/* Lo de `a`, que se ha quedado sin sitio, pasa a otro. */
static void junta(jugadores *q, const int sitio[JUGADORES], int destino[JUGADORES], int a)
{
	destino[a] = con_quien(q, sitio, a);
	q->objetos[destino[a]] += q->objetos[a];
	q->objetos[a] = 0;
}

static int lee_jugadores(const ee_scn *s, jugadores *q)
{
	ee_scn_player_object *objetos = NULL;
	size_t n = 0, i;
	int n_bandos = 0, k;

	memset(q, 0, sizeof *q);
	if (ee_scn_get_player_objects(s, &objetos, &n) != 0)
		return -1;
	for (i = 0; i < n; i++) {
		uint32_t p = objetos[i].player, id = objetos[i].object_id;

		if (p < 1 || p >= JUGADORES)
			continue;
		q->objetos[p]++;
		q->cuentan[p] += id != BANDERA_1 && id != BANDERA_2;
	}
	free(objetos);
	if (!n)
		return -1;
	if (ee_scn_get_bandos(s, q->bandos, EE_SCN_MAX_PLAYERS, &n_bandos) != 0)
		n_bandos = 0;
	for (k = 0; k < n_bandos; k++)
		if (q->bandos[k].player >= 1 && q->bandos[k].player < JUGADORES)
			q->de[q->bandos[k].player] = &q->bandos[k];
	return 0;
}

static void pon_relaciones(const jugadores *q, ee_escenario_reparto *r)
{
	int j, k, enemigos = 0;

	/* EE_REL_ENEMIGO es 0 */
	for (j = 0; j < r->n; j++)
		for (k = 0; k < r->n; k++)
			if (j == k || (r->jugador[j] && r->jugador[k] &&
				aliados(q, r->jugador[j], r->jugador[k])))
				r->relacion[j][k] = EE_REL_ALIADO;
	for (k = 1; k < r->n; k++)
		enemigos += r->relacion[0][k] == EE_REL_ENEMIGO;
	r->sin_enemigos = !enemigos;
	for (k = 1; k < r->n && !enemigos; k++)
		r->relacion[0][k] = r->relacion[k][0] = EE_REL_ENEMIGO;
}

int ee_escenario_reparte(const ee_scn *s, int tope, ee_escenario_reparto *r)
{
	jugadores q;
	int destino[JUGADORES]; /* con quien va cada uno; el mismo si tiene sitio */
	int sitio[JUGADORES], k, n = 0;

	memset(r, 0, sizeof *r);
	if (!s || tope < 2 || tope > EE_ALIANZAS_MAX || lee_jugadores(s, &q) != 0)
		return -1;
	for (k = 0; k < JUGADORES; k++) {
		destino[k] = k;
		sitio[k] = k == 1 || q.cuentan[k] ? 0 : -1;
		n += sitio[k] == 0;
	}
	for (k = 2; k < JUGADORES; k++)
		if (sitio[k] < 0 && q.objetos[k]) {
			junta(&q, sitio, destino, k);
			r->juntados++;
		}
	for (; n > tope; n--) {
		int menor = 0;

		for (k = 2; k < JUGADORES; k++)
			if (sitio[k] >= 0 && (!menor || q.objetos[k] < q.objetos[menor]))
				menor = k;
		sitio[menor] = -1;
		junta(&q, sitio, destino, menor);
		r->juntados++;
	}
	for (k = 1; k < JUGADORES; k++)
		if (sitio[k] >= 0) {
			sitio[k] = r->n++;
			r->jugador[sitio[k]] = k;
		}
	r->sitio[0] = -1;
	for (k = 1; k < JUGADORES; k++) {
		int en = k;

		/* quien ha recibido a otro puede haberse juntado despues con un tercero */
		while (sitio[en] < 0 && destino[en] != en)
			en = destino[en];
		r->sitio[k] = sitio[en];
	}
	for (k = 0; k < r->n; k++) {
		const ee_scn_bando *b = q.de[r->jugador[k]];

		r->objetos[k] = q.objetos[r->jugador[k]];
		r->epoca[k] = b ? b->epoca_plan : -1;
		if (!b)
			continue;
		r->con_bandos = 1;
		memcpy(r->nombre[k], b->name, sizeof r->nombre[k]);
		memcpy(r->color[k], b->color, sizeof r->color[k]);
	}
	for (; r->n < 2; r->n++)
		r->epoca[r->n] = -1;
	pon_relaciones(&q, r);
	return 0;
}

/* La mayor epoca a la que llega al menos uno de cada diez; -1 si no hay ninguno. */
static int epoca_de(const uint32_t cuantos[EE_ECONOMY_EPOCHS])
{
	uint32_t total = 0, van = 0;
	int e;

	for (e = 0; e < EE_ECONOMY_EPOCHS; e++)
		total += cuantos[e];
	for (e = EE_ECONOMY_EPOCHS - 1; e >= 0; e--) {
		van += cuantos[e];
		if (van && van * 10 >= total)
			return e;
	}
	return -1;
}

/* La que mas se repite en los planes; de las que empaten, la menor. */
static int epoca_comun(const ee_escenario_reparto *r)
{
	int veces[EE_ECONOMY_EPOCHS] = { 0 }, k, mejor = -1;

	for (k = 0; k < r->n; k++)
		if (r->epoca[k] >= 0 && r->epoca[k] < EE_ECONOMY_EPOCHS)
			veces[r->epoca[k]]++;
	for (k = 0; k < EE_ECONOMY_EPOCHS; k++)
		if (veces[k] && (mejor < 0 || veces[k] > veces[mejor]))
			mejor = k;
	return mejor;
}

void ee_escenario_epocas(const ee_scn *s, const ee_techtree_db *arbol, const ee_economy_db *economia,
		ee_escenario_reparto *r)
{
	uint32_t moviles[EE_ALIANZAS_MAX][EE_ECONOMY_EPOCHS] = { { 0 } };
	uint32_t fijos[EE_ALIANZAS_MAX][EE_ECONOMY_EPOCHS] = { { 0 } };
	ee_scn_player_object *objetos = NULL;
	size_t n = 0, i;
	int comun = epoca_comun(r), k;

	if (!arbol || !economia || ee_scn_get_player_objects(s, &objetos, &n) != 0)
		return;
	for (i = 0; i < n; i++) {
		uint32_t p = objetos[i].player, id = objetos[i].object_id;
		const ee_tech_node *nodo = ee_techtree_for_object(arbol, id);
		const ee_economy_object *o = ee_economy_get(economia, id);

		if (p < 1 || p >= JUGADORES || r->sitio[p] < 0 || !nodo || !o ||
			nodo->start_epoch >= EE_ECONOMY_EPOCHS || o->family == FAMILIA_POSEIDON)
			continue;
		(o->population ? moviles : fijos)[r->sitio[p]][nodo->start_epoch]++;
	}
	free(objetos);
	for (k = 0; k < r->n; k++) {
		int e = epoca_de(moviles[k]), con_plan = r->epoca[k] >= 0, sin_gente = e < 0;

		if (!con_plan && e <= 0 && epoca_de(fijos[k]) > e)
			e = epoca_de(fijos[k]);
		if (!con_plan && sin_gente && comun > e)
			e = comun;
		if (e > r->epoca[k])
			r->epoca[k] = e;
	}
}

unsigned ee_escenario_epoca(const ee_escenario_reparto *r, int sitio, unsigned pedida, unsigned tope)
{
	if (pedida != EE_ESCENARIO_EPOCA)
		return pedida;
	pedida = sitio < r->n && r->epoca[sitio] > 0 ? (unsigned)r->epoca[sitio] : 0u;
	return tope && pedida >= tope ? tope - 1 : pedida;
}

void ee_escenario_alianzas(const ee_escenario_reparto *r, ee_alianzas *a)
{
	int j, k;

	for (j = 0; j < r->n; j++)
		for (k = 0; k < j; k++)
			ee_alianzas_pon(a, j, k, r->relacion[j][k]);
}

/* El de la paleta que mas se distingue de los que ya hay. */
static uint32_t color_libre(const ee_colores *paleta, const ee_colores *c, int n)
{
	uint32_t mejor = paleta->color[0];
	int j, k, distancia = -1;

	for (j = 0; j < EE_COLORES_JUGADORES; j++) {
		int menor = 1000;

		for (k = 0; k < n; k++) {
			int d = ee_colores_distancia(paleta->color[j], c->color[k]);

			if (d < menor)
				menor = d;
		}
		if (menor > distancia) {
			distancia = menor;
			mejor = paleta->color[j];
		}
	}
	return mejor;
}

void ee_escenario_colores(const ee_escenario_reparto *r, const ee_colores *paleta,
		ee_colores *salida)
{
	int j, k;

	*salida = *paleta;
	if (!r->con_bandos)
		return;
	for (k = 0; k < r->n; k++) {
		int repetido = !r->jugador[k];

		if (!repetido)
			salida->color[k] = paleta->color[ee_colores_busca(paleta, r->color[k])];
		for (j = 0; j < k; j++)
			repetido |= salida->color[j] == salida->color[k] &&
				r->relacion[j][k] != EE_REL_ALIADO;
		if (repetido)
			salida->color[k] = color_libre(paleta, salida, k);
	}
}
