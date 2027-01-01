/* SPDX-License-Identifier: GPL-3.0-only */
/* Partidas en red sin ventana (ee/red.h). Con --check, todas las pruebas en un solo proceso, por
 * 127.0.0.1 y con un reloj propio; con --anfitrion y --entra, una partida entre procesos con
 * ordenes al azar que acaba diciendo su huella. */
#define _POSIX_C_SOURCE 200809L
#include "../src/red-interno.h"

#include "ee/caracter-ia.h"
#include "ee/economy.h"
#include "ee/ee.h"
#include "ee/escenario.h"
#include "ee/mapgen.h"
#include "ee/scn.h"
#include "ee/ssa.h"
#include "ee/techtree.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef _WIN32
#include <sys/socket.h>
#endif
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

#define PASOS_MINUTO 600ul
#define TIPO_ESPACIO 79u
#define ORILLA 0.01f
#define AQUI "127.0.0.1"
#define CLIENTES (EE_SK_TEAMS + 4)

static void usage(void)
{
	fprintf(stderr,
		"uso: ee-red --calculo\n"
		"     ee-red --busca [IP] [PUERTO]    partidas abiertas en la red\n"
		"     ee-red MODO MAPA --assets data.ssa [--also data.ssa] [opciones]\n"
		"MODO  --check             todas las pruebas, en este proceso y por 127.0.0.1\n"
		"      --simula            la partida de un solo equipo y su huella, sin red\n"
		"      --anfitrion         abre una partida; dice el puerto y empieza cuando estan todos\n"
		"      --entra IP:PUERTO   se une a ella; con --relay, --entra CODIGO\n"
		"MAPA  --mapa archivo.ssa entrada.scn | --mapa mapa.scn |\n"
		"      --aleatorio TAMANO BIOMA FORMA SEMILLA\n"
		"opciones: --jugadores N BANDOS (un digito por jugador; 0, por libre), --personas N (2),\n"
		"          --minutos N (5), --epoca N (1..15, o mapa), --maravillas N, --maravillas-minutos N, --niebla 0..3 (EE_SK_MAPA_*, 0), --libres,\n"
		"          --civs \"A,B...\" (la civilizacion de cada sitio; vacia, ninguna),\n"
		"          --azar N (semilla de las ordenes), --ip IP (127.0.0.1), --puerto N (0),\n"
		"          --busca-en N (puerto UDP; 0, no contesta), --ms N (por paso; 0, sin esperar),\n"
		"          --pierde N (altera la partida en el minuto N: tiene que notarse),\n"
		"          --sale N (se va en el minuto N), --relay URL (por internet: docs/RELAY.md)\n");
	exit(2);
}

/* ------------------------------------------------------------------- mapa */

typedef struct {
	ee_scn escenario;
	ee_scn_terrain terreno;
	ee_ssa datos, otros;
	int hay_otros;
	ee_economy_db economia;
	ee_techtree_db arbol;
	ee_religion_db religion;
	ee_civ_db civs;
	int hay_religion, hay_civs;
	ee_escenario_reparto reparto;
	ee_red_opciones opciones;
	int bando[EE_SK_TEAMS];
	const char *nombres; /* de las civilizaciones, con comas; o NULL */
	uint64_t mapa;
	uint32_t azar;
} mundo;

static float relieve(const void *datos, float x, float y)
{
	return ee_scn_height_at((const ee_scn_terrain *)datos, x, y);
}

/* La misma regla que ee-play. */
static int suelo(const void *datos, float x, float y)
{
	const ee_scn_terrain *t = (const ee_scn_terrain *)datos;
	int ok = 0;
	unsigned tipo = ee_scn_type_id(ee_scn_type_at(t, x, y, &ok));

	if (ok && tipo == TIPO_ESPACIO)
		return EE_SK_SUELO_ESPACIO;
	if (relieve(datos, x, y) < -ORILLA)
		return EE_SK_SUELO_AGUA;
	return ee_scn_type_at((const ee_scn_terrain *)datos, x, y, &ok) & EE_SCN_CORTA ? EE_SK_SUELO_RISCO :
		EE_SK_SUELO_TIERRA;
}

static void *lee_todo(const char *ruta, size_t *n)
{
	FILE *f = fopen(ruta, "rb");
	void *d;
	long t = 0;

	if (!f || fseek(f, 0, SEEK_END) != 0 || (t = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0)
		ee_fatal("no se puede leer '%s'", ruta);
	d = ee_malloc((size_t)t);
	*n = fread(d, 1, (size_t)t, f);
	fclose(f);
	return d;
}

static const char *sin_carpeta(const char *ruta)
{
	const char *barra = strrchr(ruta, '/');

	return barra ? barra + 1 : ruta;
}

static void abre_mapa(mundo *w, const char *archivo, const char *entrada)
{
	ee_guardado_cabecera *c = &w->opciones.partida;
	void *d = NULL;
	size_t n = 0;

	if (c->origen == EE_GUARDADO_ALEATORIO) {
		c->aleatorio.jugadores = c->jugadores;
		memcpy(c->aleatorio.bando, w->bando, sizeof c->aleatorio.bando);
		if (ee_mapgen_crea(&c->aleatorio, &w->escenario) != 0)
			ee_fatal("no se pudo generar el mapa");
		snprintf(c->mapa, sizeof c->mapa, "%s %s",
			ee_mapgen_nombre_forma(c->aleatorio.forma), ee_mapgen_nombre_bioma(c->aleatorio.bioma));
	} else {
		if (entrada) {
			ee_ssa a;
			int cual;

			if (ee_ssa_open(&a, archivo) != 0)
				ee_fatal("no se puede abrir '%s'", archivo);
			cual = ee_ssa_find(&a, entrada);
			if (cual < 0 || ee_ssa_read(&a, (uint32_t)cual, &d, &n) != 0)
				ee_fatal("no se puede leer '%s'", entrada);
			ee_ssa_close(&a);
			snprintf(c->entrada, sizeof c->entrada, "%s", entrada);
		} else {
			d = lee_todo(archivo, &n);
		}
		if (ee_scn_load(d, n, &w->escenario) != 0)
			ee_fatal("escenario no compatible");
		free(d);
		snprintf(c->archivo, sizeof c->archivo, "%s/%s", entrada ? "Campaigns" : "Scenarios",
			sin_carpeta(archivo));
		snprintf(c->mapa, sizeof c->mapa, "%.100s", sin_carpeta(entrada ? entrada : archivo));
	}
	if (ee_scn_get_terrain(&w->escenario, &w->terreno) != 0)
		ee_fatal("el mapa no tiene terreno");
}

static void abre_mundo(mundo *w, const char *archivo, const char *entrada, const char *datos,
		const char *otros)
{
	ee_guardado_cabecera *c = &w->opciones.partida;

	abre_mapa(w, archivo, entrada);
	if (ee_ssa_open(&w->datos, datos) != 0 || ee_economy_load(&w->datos, &w->economia) != 0 ||
		ee_techtree_load(&w->datos, &w->arbol) != 0)
		ee_fatal("no se pueden leer los datos de '%s'", datos);
	if (otros) {
		if (ee_ssa_open(&w->otros, otros) != 0)
			ee_fatal("no se puede abrir '%s'", otros);
		w->hay_otros = 1;
	}
	c->juego = ee_ssa_find(&w->datos, "models/men_citizenone_01.cem") < 0;
	c->datos = ee_guardado_huella_datos(&w->datos);
	c->otros_datos = ee_guardado_huella_datos(w->hay_otros ? &w->otros : NULL);
	w->mapa = ee_guardado_huella_mapa(&w->escenario);
	c->mapa_huella = c->origen == EE_GUARDADO_ARCHIVO ? w->mapa : 0;
	w->hay_religion = ee_religion_load(&w->datos, &w->economia, &w->arbol, &w->religion) == 0;
	w->hay_civs = ee_civ_load(&w->datos, &w->civs) == 0;
	if (ee_escenario_reparte(&w->escenario, EE_SK_TEAMS, &w->reparto) == 0) {
		c->jugadores = w->reparto.n;
		c->bando[0] = EE_ESCENARIO_BANDOS;
		ee_escenario_epocas(&w->escenario, &w->arbol, &w->economia, &w->reparto);
	}
	snprintf(w->opciones.titulo, sizeof w->opciones.titulo, "Prueba");
}

static void cierra_mundo(mundo *w)
{
	ee_scn_free(&w->escenario);
	ee_ssa_close(&w->datos);
	if (w->hay_otros)
		ee_ssa_close(&w->otros);
	ee_economy_free(&w->economia);
	ee_religion_free(&w->religion);
	ee_civ_free(&w->civs);
	ee_techtree_free(&w->arbol);
}

/* Azar propio, igual en los dos anchos. */
static uint32_t azar_estado;

static int azar(int n)
{
	azar_estado = azar_estado * 1664525u + 1013904223u;
	return n > 0 ? (int)((azar_estado >> 12) % (uint32_t)n) : 0;
}

static float azar_en(float n)
{
	return n * (float)azar(10000) / 10000.0f;
}

/* Un punto del mapa con ese suelo. 0 si no se encuentra. */
static int punto_de(const mundo *w, int cual, float *x, float *y)
{
	int k;

	for (k = 0; k < 400; k++) {
		*x = azar_en((float)w->terreno.width);
		*y = azar_en((float)w->terreno.height);
		if (suelo(&w->terreno, *x, *y) == cual)
			return 1;
	}
	return 0;
}

/* Fuentes, unidades y edificios del escenario, como hace ee-play. */
static void pon_escenario(const mundo *w, ee_sk_match *m, int por_equipo[EE_SK_TEAMS])
{
	ee_scn_object_placement *cosas = NULL;
	ee_scn_player_object *objetos = NULL;
	size_t n = 0, i;
	float x, y;

	if (ee_scn_get_object_placements(&w->escenario, &cosas, &n, NULL) == 0)
		for (i = 0; i < n; i++) {
			const ee_economy_object *o = ee_economy_get(&w->economia, cosas[i].object_id);

			if (!o || !(o->resource_amount > 0.0f) ||
				(cosas[i].owner_raw == EE_SCN_OWNER_NEUTRAL && o->id != EE_FISH_ID))
				continue;
			ee_scn_world_to_cell(&w->terreno, (float)cosas[i].x_raw + 0.5f,
				(float)cosas[i].y_raw + 0.5f, &x, &y);
			if (x >= 0.0f && y >= 0.0f && x < m->width && y < m->height)
				(void)ee_sk_add_source(m, o->id, o->resource_type, x, y, o->resource_amount);
		}
	free(cosas);
	n = 0;
	if (w->reparto.n && ee_scn_get_player_objects(&w->escenario, &objetos, &n) == 0)
		for (i = 0; i < n; i++) {
			const ee_economy_object *o = ee_economy_get(&w->economia, objetos[i].object_id);
			int team = w->reparto.sitio[objetos[i].player], k;

			if (team < 0)
				continue;
			ee_scn_world_to_cell(&w->terreno, objetos[i].x, objetos[i].y, &x, &y);
			if (x < 0.0f || y < 0.0f || x > m->width || y > m->height)
				continue;
			k = ee_sk_spawn_object(m, objetos[i].object_id, team, x, y, o && !o->population);
			if (k < 0)
				continue;
			por_equipo[team]++;
			if (objetos[i].object_id == EE_SK_CAPITAL_ID)
				m->capital[team] = k;
		}
	free(objetos);
}

/* Un edificio de cada y unas cuantas unidades por jugador, para que las ordenes tengan a quien. */
static void pon_de_todo(const mundo *w, ee_sk_match *m)
{
	size_t (*const listas[3])(const ee_sk_match *, uint32_t *, size_t) = {
		ee_sk_roster, ee_sk_roster_air, ee_sk_roster_sea
	};
	uint32_t ids[EE_SK_ROSTER_MAX];
	int team, l;
	size_t i, n;
	float x, y;

	for (team = 0; team < m->n_jugadores; team++) {
		n = ee_sk_roster_buildings(m, ids, EE_SK_ROSTER_MAX);
		for (i = 0; i < n; i++)
			if (ee_sk_available(m, team, ids[i]) && punto_de(w,
				ids[i] == EE_SK_DOCK_ID || ids[i] == EE_SK_SHIPYARD_ID ? EE_SK_SUELO_AGUA :
				EE_SK_SUELO_TIERRA, &x, &y) && ee_sk_find_site(m, ids[i], 0, 40, &x, &y) == 0)
				(void)ee_sk_spawn(m, ids[i], team, x, y);
		for (l = 0; l < 3; l++) {
			n = listas[l](m, ids, EE_SK_ROSTER_MAX);
			for (i = 0; i < n; i++)
				if (ee_sk_available(m, team, ids[i]) &&
					punto_de(w, l == 2 ? EE_SK_SUELO_AGUA : EE_SK_SUELO_TIERRA, &x, &y))
					(void)ee_sk_spawn(m, ids[i], team, x, y);
		}
	}
	/* con la regla extra, los portaaviones empiezan armados */
	for (i = 0; m->reglas_extra && i < m->n_entities; i++)
		if (ee_sk_can_arm(m, (int)i))
			for (l = 0; l < EE_SK_HUECOS; l++)
				m->entities[i].arma[l] = 1 + l % (EE_SK_ARMAS - 1);
}

/* Prepara la partida de una sala. Todos los equipos hacen lo mismo. */
static void empieza(const mundo *w, const ee_red_sala *s, ee_sk_match *m)
{
	const ee_guardado_cabecera *c = &s->opciones.partida;
	int por_equipo[EE_SK_TEAMS] = { 0 }, bando[EE_SK_TEAMS], team;

	azar_estado = c->aleatorio.semilla + 7u;
	ee_sk_init(m, &w->economia, (float)w->terreno.width, (float)w->terreno.height, c->rate_scale);
	m->unit_limit = c->limite_unidades;
	m->epoca_tope = (unsigned)c->epoca_final;
	m->maravillas_meta = c->maravillas;
	m->maravillas_minutos = c->maravillas_minutos;
	m->relieve = relieve;
	m->relieve_datos = &w->terreno;
	ee_sk_set_ground(m, suelo, &w->terreno);
	(void)ee_sk_set_stealth(m, (ee_ssa *)&w->datos);
	if (w->hay_religion)
		(void)ee_sk_set_religion(m, &w->religion);
	for (team = 0; team < EE_SK_TEAMS; team++)
		bando[team] = s->sitio[team].bando;
	if (c->jugadores > 2 && ee_sk_set_players(m, c->jugadores, bando, s->opciones.semilla) != 0)
		ee_fatal("no se admiten tantos jugadores");
	if (w->reparto.n > 2 && c->bando[0] == EE_ESCENARIO_BANDOS) {
		ee_escenario_alianzas(&w->reparto, &m->alianzas);
		ee_sk_relaciones(m);
	}
	ee_sk_set_diplomacy(m, s->opciones.alianzas_libres);
	m->reglas_extra = (unsigned)s->opciones.reglas_extra;
	for (team = 0; team < m->n_jugadores; team++)
		m->ia[team].caracter = ee_caracter_elige(s->sitio[team].caracter, s->opciones.semilla, team);
	ee_sk_set_techtree(m, &w->arbol);
	if (w->hay_civs)
		(void)ee_sk_set_civs(m, &w->civs);
	for (team = 0; team < m->n_jugadores; team++) {
		ee_civ civ;

		if (s->sitio[team].n_civ && w->hay_civs &&
			ee_civ_leer(&w->civs, s->sitio[team].civ, s->sitio[team].n_civ, &civ) == 0)
			(void)ee_sk_set_civ(m, team, &civ);
	}
	(void)ee_variante_carga((ee_ssa *)&w->datos, EE_VARIANTE_NORMAL, &m->variante);
	for (team = 0; team < m->n_jugadores; team++)
		m->epoch[team] = ee_escenario_epoca(&w->reparto, team, (unsigned)c->epoca_partida,
			m->epoca_tope);
	pon_escenario(w, m, por_equipo);
	for (team = 0; team < m->n_jugadores; team++)
		if (!por_equipo[team])
			ee_sk_start_team(m, team);
	ee_sk_reset(m);
	ee_red_reparte(s, m);
	pon_de_todo(w, m);
	ee_sk_set_fog(m, c->exploracion);
}

static int civ_vale(void *datos, const unsigned char *d, size_t n)
{
	const mundo *w = (const mundo *)datos;
	ee_civ civ;

	return w->hay_civs && ee_civ_leer(&w->civs, d, n, &civ) == 0 && !civ.n_desconocidos ? 0 : -1;
}

static size_t civ_llamada(const mundo *w, const char *nombre, unsigned char *d, size_t n)
{
	const ee_civ *c = w->hay_civs ? ee_civ_buscar(&w->civs, nombre) : NULL;

	return c ? ee_civ_escribir(&w->civs, c, d, n) : 0;
}

static size_t civ_al_azar(void *datos, uint32_t cual, unsigned char *d, size_t n)
{
	const mundo *w = (const mundo *)datos;

	return w->hay_civs && w->civs.n_civs ? ee_civ_escribir(&w->civs,
		&w->civs.civs[cual % w->civs.n_civs], d, n) : 0;
}

/* Cada paso deja la partida viva: las capitales no caen y llega gente nueva. No es una orden:
 * lo hacen todos los equipos a la vez y con el mismo azar. */
static void sostiene(const mundo *w, ee_sk_match *m)
{
	size_t (*const listas[4])(const ee_sk_match *, uint32_t *, size_t) = {
		ee_sk_roster, ee_sk_roster_sea, ee_sk_roster, ee_sk_roster_air
	};
	uint32_t ids[EE_SK_ROSTER_MAX];
	int team, k;
	float x, y;

	azar_estado = ((uint32_t)m->ticks + 77u) * 2654435761u;
	for (team = 0; team < m->n_jugadores; team++) {
		if (m->capital[team] >= 0)
			m->entities[m->capital[team]].hp = m->entities[m->capital[team]].max_hp;
		if (m->ticks % PASOS_MINUTO != 1)
			continue;
		for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++)
			m->stock[team][k] += 1000.0f;
		if (m->ticks == 1) { /* para poder pasar de epoca */
			for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++)
				m->stock[team][k] += 20000.0f;
			m->edificios_nuevos[team] = 20;
		}
		for (k = 0; k < 60 && ee_sk_population(m, team) < 40; k++) {
			size_t n = listas[k % 4](m, ids, EE_SK_ROSTER_MAX);
			uint32_t id = k % 6 == 0 ? EE_SK_CITIZEN_ID : k % 11 == 0 ? EE_SACERDOTE_ID :
				n ? ids[azar((int)n)] : 0u;

			if (ee_sk_available(m, team, id) &&
				punto_de(w, k % 4 == 1 ? EE_SK_SUELO_AGUA : EE_SK_SUELO_TIERRA, &x, &y))
				(void)ee_sk_spawn(m, id, team, x, y);
		}
	}
}

/* ------------------------------------------------------- ordenes al azar */

/* Entidades vivas del equipo elegidas al azar: del mismo tipo que la primera, o de todo. */
static size_t elige(const ee_sk_match *m, int team, int *sel, size_t max)
{
	size_t n = 0, i, de;
	int primera = -1, iguales = azar(3);

	if (!m->n_entities)
		return 0;
	de = (size_t)azar((int)m->n_entities);
	for (i = 0; i < m->n_entities && n < max; i++) {
		size_t k = (de + i) % m->n_entities;
		const ee_sk_entity *e = &m->entities[k];

		if (!e->alive || e->team != team || (primera >= 0 && iguales &&
			e->type_id != m->entities[primera].type_id))
			continue;
		if (primera < 0)
			primera = (int)k;
		sel[n++] = (int)k;
	}
	return n;
}

enum { UN_ENEMIGO, UN_EDIFICIO, UNA_OBRA, UN_TRANSPORTE, UN_PUERTO, UNA_PUERTA, UNA_MURALLA,
	UN_AMIGO };

/* Alguna entidad que cumpla lo que se pide, o -1. */
static int busca_una(const ee_sk_match *m, int team, int que)
{
	size_t i, de = m->n_entities ? (size_t)azar((int)m->n_entities) : 0;

	for (i = 0; i < m->n_entities; i++) {
		int k = (int)((de + i) % m->n_entities);
		const ee_sk_entity *e = &m->entities[k];

		if (e->alive && (e->team == team) == (que != UN_ENEMIGO) && (que == UN_ENEMIGO ||
			(que == UN_EDIFICIO && e->building) || (que == UN_AMIGO && !e->building) ||
			(que == UNA_OBRA && e->under_construction) ||
			(que == UN_TRANSPORTE && ee_sk_transport_slots(m, e) > 0) ||
			(que == UN_PUERTO && e->type_id == EE_SK_DOCK_ID) ||
			(que == UNA_PUERTA && e->grupo) || (que == UNA_MURALLA && e->muro == EE_SK_MURALLA)))
			return k;
	}
	return -1;
}

enum { OBREROS, MERCANTES, TRANSPORTES, DE_A_PIE, SACERDOTES, LANZAN, FURIAS, SILOS, SABOTEAN };

/* Los que pueden hacer algo concreto, para que las ordenes raras tambien salgan. */
static size_t elige_que(const ee_sk_match *m, int team, int *sel, size_t max, int que)
{
	size_t i, n = 0;

	for (i = 0; i < m->n_entities && n < max; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (e->alive && e->team == team && !ee_sk_aboard(e) &&
			(que == OBREROS ? ee_sk_is_builder(m, e) :
			que == SACERDOTES ? ee_sk_is_priest(m, e->type_id) :
			que == LANZAN ? ee_sk_casts(m, e->type_id) != 0 :
			que == FURIAS ? e->type_id == EE_SK_FURIA_ID :
			que == SILOS ? ee_sk_is_launcher(m, e, NULL) :
			que == SABOTEAN ? ee_sk_sabotage_state(m, e, -1) != EE_SK_SABOTEA_NO :
			que == MERCANTES ? ee_sk_is_merchant(e) :
			que == TRANSPORTES ? ee_sk_transport_slots(m, e) > 0 :
			!e->building && !e->aire && !ee_sk_is_ship(m, e) && azar(3) == 0))
			sel[n++] = (int)i;
	}
	return n;
}

static int toca_orden; /* la siguiente tiene que ser esta; 0, cualquiera */

/* Una orden cualquiera del jugador, de todas las que hay. Mira la partida como la interfaz. */
static void una_orden(const mundo *w, ee_sk_match *m, int team, ee_orden *o, int sel[24])
{
	size_t (*const listas[3])(const ee_sk_match *, uint32_t *, size_t) = {
		ee_sk_roster, ee_sk_roster_air, ee_sk_roster_sea
	};
	uint32_t ids[EE_SK_ROSTER_MAX];
	size_t n;
	int k;

	memset(o, 0, sizeof *o);
	o->que = 1 + azar(EE_ORDENES - 1);
	if (toca_orden) {
		o->que = toca_orden;
		toca_orden = 0;
	} else if ((o->que == EE_ORD_ESTALLA || o->que == EE_ORD_ROMPE || o->que == EE_ORD_MURALLA) && azar(4))
		o->que = EE_ORD_ENTRENA;
	o->n = elige(m, team, sel, 24);
	(void)punto_de(w, azar(4) ? EE_SK_SUELO_TIERRA : EE_SK_SUELO_AGUA, &o->x, &o->y);
	if (o->n && azar(2)) { /* cerca de alguien */
		o->x = m->entities[sel[0]].x + azar_en(16.0f) - 8.0f;
		o->y = m->entities[sel[0]].y + azar_en(16.0f) - 8.0f;
	}
	o->x2 = o->x + azar_en(24.0f) - 12.0f;
	o->y2 = o->y + azar_en(24.0f) - 12.0f;
	switch (o->que) {
	case EE_ORD_RECOLECTA:
		o->n = elige_que(m, team, sel, 6, OBREROS);
		o->a = m->n_sources ? azar((int)m->n_sources) : 0;
		break;
	case EE_ORD_REUNION:
		o->a = m->n_sources && azar(2) ? azar((int)m->n_sources) : -1;
		o->b = azar(5) == 0;
		break;
	case EE_ORD_ATACA:
		if (azar(3) == 0)
			o->n = elige_que(m, team, sel, 24, SACERDOTES);
		o->a = busca_una(m, team, UN_ENEMIGO);
		break;
	case EE_ORD_ATACA_RECUERDO:
		o->a = ee_sk_memories(m) && ee_sk_memories(m)->n ? azar((int)ee_sk_memories(m)->n) : 0;
		break;
	case EE_ORD_PUEBLA:
		o->n = elige_que(m, team, sel, 2, OBREROS);
		o->a = busca_una(m, team, UN_EDIFICIO);
		break;
	case EE_ORD_POSA: o->a = -1; break;
	case EE_ORD_CONSTRUYE:
		o->n = elige_que(m, team, sel, 5, OBREROS);
		n = ee_sk_roster_buildings(m, ids, EE_SK_ROSTER_MAX);
		o->a = azar(4) == 0 || !n ? (int)EE_SK_FARM_ID : (int)ids[azar((int)n)];
		(void)(o->a == (int)EE_SK_FARM_ID ? ee_sk_farm_site(m, team, &o->x, &o->y) :
			ee_sk_find_site(m, (uint32_t)o->a, 0, 20, &o->x, &o->y));
		break;
	case EE_ORD_OBRA:
	case EE_ORD_QUITA_OBRA:
		o->n = elige_que(m, team, sel, 5, OBREROS);
		o->a = busca_una(m, team, UNA_OBRA);
		break;
	case EE_ORD_REPARA:
		o->n = elige_que(m, team, sel, 3, OBREROS);
		o->a = busca_una(m, team, UN_EDIFICIO);
		break;
	case EE_ORD_MURALLA: o->n = elige_que(m, team, sel, 4, OBREROS); break;
	case EE_ORD_PUERTA:
		o->n = elige_que(m, team, sel, 4, OBREROS);
		k = busca_una(m, team, UNA_MURALLA);
		if (k >= 0) {
			o->x = m->entities[k].x;
			o->y = m->entities[k].y;
		}
		break;
	case EE_ORD_BLOQUEA:
		o->a = busca_una(m, team, UNA_PUERTA);
		o->b = azar(2);
		break;
	case EE_ORD_ENTRENA:
		n = listas[azar(3)](m, ids, EE_SK_ROSTER_MAX);
		o->b = azar(4) == 0 || !n ? (int)EE_SK_CITIZEN_ID : (int)ids[azar((int)n)];
		o->a = busca_una(m, team, UN_EDIFICIO);
		for (k = 0; k < (int)m->n_entities; k++)
			if (m->entities[k].alive && m->entities[k].team == team &&
				ee_sk_trains(m, m->entities[k].type_id, (uint32_t)o->b))
				o->a = k;
		break;
	case EE_ORD_QUITA_ENCARGO:
		if (m->n_colas) {
			const ee_sk_cola *c = &m->colas[azar((int)m->n_colas)];

			o->a = c->edificio;
			o->b = c->n ? azar(c->n) : 0;
			o->c = c->n ? (int)c->tipo[o->b] : 1;
		}
		break;
	case EE_ORD_INVESTIGA:
	case EE_ORD_QUITA_INVESTIGA:
		n = o->que == EE_ORD_QUITA_INVESTIGA ? ee_sk_research_queue(m, team, ids, EE_SK_ROSTER_MAX) :
			ee_sk_research_offers(m, ids, EE_SK_ROSTER_MAX);
		o->a = n ? (int)ids[azar((int)n)] : 1;
		break;
	case EE_ORD_MEJORA:
	case EE_ORD_QUITA_MEJORA:
		o->a = o->n ? (int)m->entities[sel[0]].type_id : 1;
		o->b = azar(EE_MEJORA_CUANTAS);
		break;
	case EE_ORD_SUBE:
		o->n = elige_que(m, team, sel, 6, DE_A_PIE);
		o->a = busca_una(m, team, UN_TRANSPORTE);
		break;
	case EE_ORD_BAJA:
		o->n = elige_que(m, team, sel, 3, TRANSPORTES);
		o->a = azar(2);
		break;
	case EE_ORD_COMERCIA:
		o->n = elige_que(m, team, sel, 5, MERCANTES);
		o->a = busca_una(m, team, UN_PUERTO);
		break;
	case EE_ORD_TRAE:
		o->n = elige_que(m, team, sel, 5, MERCANTES);
		o->a = EE_RESOURCE_FOOD + azar(5);
		break;
	case EE_ORD_MISIL: o->n = elige_que(m, team, sel, 24, SILOS); break;
	case EE_ORD_CALAMIDAD:
		o->n = elige_que(m, team, sel, 24, LANZAN);
		o->a = azar(3) ? azar(EE_CAL_TIPOS) : EE_CAL_HURACAN;
		o->b = busca_una(m, team, o->a == EE_CAL_ESCUDO ? UN_AMIGO : UN_ENEMIGO);
		if (o->a == EE_CAL_HURACAN) { /* en el agua, y a un sitio */
			o->b = -1;
			(void)punto_de(w, EE_SK_SUELO_AGUA, &o->x, &o->y);
		} else if (o->b >= 0 && azar(2)) { /* encima de el */
			o->x = m->entities[o->b].x;
			o->y = m->entities[o->b].y;
		}
		break;
	case EE_ORD_LLEVA_CALAMIDAD:
		o->a = azar(20);
		for (k = 0; ee_sk_calamities(m) && k < ee_sk_calamities(m)->n_activas; k++)
			if (ee_sk_calamities(m)->activa[k].equipo == team &&
				ee_sk_calamities(m)->activa[k].tipo == EE_CAL_HURACAN)
				o->a = (int)ee_sk_calamities(m)->activa[k].numero;
		break;
	case EE_ORD_ESTALLA: o->n = elige_que(m, team, sel, 1, FURIAS); break;
	case EE_ORD_PROPONE:
		o->a = azar(m->n_jugadores);
		o->b = 1 + azar(2);
		break;
	case EE_ORD_CONTESTA:
	case EE_ORD_ROMPE:
		o->a = azar(m->n_jugadores);
		o->b = azar(3) != 0;
		break;
	case EE_ORD_ENVIA:
		o->a = azar(m->n_jugadores);
		o->b = EE_RESOURCE_FOOD + azar(5);
		o->c = 100 * (1 + azar(5));
		break;
	case EE_ORD_CAMBIA:
		o->a = azar(5) == 0 ? EE_RESOURCE_GOLD : EE_RESOURCE_FOOD + azar(5);
		o->b = azar(2);
		break;
	case EE_ORD_SABOTEA:
		o->n = elige_que(m, team, sel, 5, SABOTEAN);
		o->a = busca_una(m, team, UN_ENEMIGO);
		for (k = 0; k < (int)m->n_entities && o->n; k++)
			if (ee_sk_sabotage_state(m, &m->entities[sel[0]], k) == EE_SK_SABOTEA_OK) {
				o->a = k;
				break;
			}
		break;
	case EE_ORD_INMEDIATA:
		o->a = busca_una(m, team, UN_EDIFICIO);
		o->b = azar(4) != 0;
		for (k = 0; k < (int)m->n_entities; k++)
			if (ee_sk_instant_state(m, team, k) == EE_SK_INMEDIATA_OK && azar(2))
				o->a = k;
		break;
	case EE_ORD_ARMA:
		o->a = busca_una(m, team, UN_EDIFICIO);
		for (k = 0; k < (int)m->n_entities; k++)
			if (ee_sk_can_arm(m, k) && m->entities[k].team == team)
				o->a = k;
		o->b = azar(EE_SK_HUECOS);
		o->c = azar(EE_SK_ARMAS);
		break;
	case EE_ORD_TAPA:
		o->a = busca_una(m, team, UN_EDIFICIO);
		for (k = 0; k < (int)m->n_entities; k++)
			if (ee_sk_cloak_state(m, team, k) == EE_SK_TAPA_OK)
				o->a = k;
		break;
	case EE_ORD_CONVIERTE:
		o->n = elige_que(m, team, sel, 6, SACERDOTES);
		o->a = busca_una(m, team, UN_ENEMIGO);
		break;
	case EE_ORD_ALISTA: o->n = elige_que(m, team, sel, 1, OBREROS); break;
	case EE_ORD_DESPEGA:
	case EE_ORD_REUNION_AIRE:
		for (k = 0, o->n = 0; k < (int)m->n_entities; k++)
			if ((ee_sk_is_air_base(m, k) || (o->que == EE_ORD_DESPEGA && m->entities[k].alive &&
				m->entities[k].aire == EE_AIR_PLANE && azar(4) == 0)) &&
				m->entities[k].team == team && o->n < 4)
				sel[o->n++] = k;
		o->a = azar(EE_SK_AIRE_CLASES);
		o->b = azar(o->que == EE_ORD_DESPEGA ? 3 : 2);
		break;
	case EE_ORD_ESCOLTA: o->a = busca_una(m, team, UN_AMIGO); break;
	case EE_ORD_ACTITUD: o->a = azar(EE_SK_ACTITUDES); break;
	default: break;
	}
	o->sel = sel;
}

/* ----------------------------------------------------------- un jugador */

/* Un equipo de la partida: su conexion, su simulacion y lo que ha ido viendo. */
typedef struct {
	const mundo *w;
	ee_red *r;
	ee_sk_match *m;
	int preparada;      /* `m` esta en uso */
	uint32_t azar;
	int cada;           /* da una orden de cada `cada` pasos; 0, ninguna */
	int primeras;       /* empieza con una de cada tipo, y van estas */
	int persiste;       /* 1: pide listo en cuanto puede */
	int parado;         /* 1: no juega, para probar la espera */
	unsigned long hasta;
	int fin;            /* motivo por el que se ha acabado; -1 si sigue */
	int salidos[EE_SK_TEAMS]; /* motivo + 1 de cada jugador que se ha ido */
	unsigned dadas[EE_ORDENES], hechas[EE_ORDENES]; /* de todos */
	unsigned chats, pausas;
	char ultimo_chat[EE_RED_CHAT];
} equipo;

static void cuenta(void *datos, int quien, const ee_orden *o, const ee_orden_resultado *res)
{
	equipo *e = (equipo *)datos;

	(void)quien;
	e->dadas[o->que]++;
	e->hechas[o->que] += res->hecha != 0;
}

static void prepara_equipo(equipo *e)
{
	if (e->preparada)
		ee_sk_free(e->m);
	else
		e->m = ee_calloc(1, sizeof *e->m);
	empieza(e->w, ee_red_mira(e->r), e->m);
	e->preparada = 1;
	ee_red_cargada(e->r, e->m, e->w->mapa);
}

static void suelta_equipo(equipo *e)
{
	ee_red_cierra(e->r);
	if (e->preparada)
		ee_sk_free(e->m);
	free(e->m);
	memset(e, 0, sizeof *e);
}

/* Lo que se le podria decir a la sala: que tiene los mismos datos y el mismo mapa. */
static int comprueba(const equipo *e)
{
	const ee_guardado_cabecera *suya = &ee_red_mira(e->r)->opciones.partida;
	const ee_guardado_cabecera *mia = &e->w->opciones.partida;

	return suya->juego != mia->juego ? EE_RED_SIN_JUEGO :
		suya->datos != mia->datos ? EE_RED_OTROS_DATOS :
		suya->origen != mia->origen ? EE_RED_SIN_MAPA :
		suya->mapa_huella != mia->mapa_huella ? EE_RED_OTRO_MAPA : EE_RED_BIEN;
}

/* Atiende la red y da los pasos que se puedan. Devuelve cuantos. */
static int mueve_equipo(equipo *e, int64_t ahora)
{
	ee_red_suceso s;
	int pasos = 0;

	ee_red_atiende(e->r, ahora);
	while (ee_red_sucede(e->r, &s))
		switch (s.que) {
		case EE_RED_HAY_OPCIONES:
			ee_red_comprobado(e->r, ee_red_mira(e->r)->revision, comprueba(e));
			break;
		case EE_RED_HAY_SALA:
			if (e->persiste && ee_red_fase(e->r) == EE_RED_EN_SALA && !ee_red_anfitrion(e->r) &&
				!ee_red_mira(e->r)->sitio[ee_red_yo(e->r)].listo &&
				ee_red_mira(e->r)->sitio[ee_red_yo(e->r)].comprobado == EE_RED_BIEN)
				ee_red_pon_listo(e->r, 1);
			break;
		case EE_RED_HAY_CARGA: prepara_equipo(e); break;
		case EE_RED_SALE_UNO: e->salidos[s.quien] = s.motivo + 1; break;
		case EE_RED_HAY_CHAT:
			e->chats++;
			snprintf(e->ultimo_chat, sizeof e->ultimo_chat, "%s", s.texto);
			break;
		case EE_RED_HAY_PAUSA: e->pausas++; break;
		case EE_RED_SE_ACABA: e->fin = s.motivo; break;
		default: break;
		}
	while (e->preparada && !e->parado && pasos < 200 && ee_red_pasos(e->r) > 0 &&
		e->m->ticks < e->hasta) {
		int sel[24], k;
		ee_orden o;

		sostiene(e->w, e->m);
		azar_estado = (e->azar + 1u) * 2654435761u;
		for (k = 0; e->cada && azar(e->cada) == 0 && k < 6; k++) {
			if (e->primeras < EE_ORDENES - 1)
				toca_orden = 1 + e->primeras++;
			una_orden(e->w, e->m, ee_red_yo(e->r), &o, sel);
			if (ee_orden_vale(&o) != 0 && azar(4) == 0) /* sin a quien: a uno que no toca */
				o.a = azar((int)e->m->n_entities);
			(void)ee_red_manda(e->r, &o);
		}
		e->azar = azar_estado;
		if (azar(3) == 0 && e->m->n_entities) { /* lo que hace la pantalla no cambia nada */
			ee_sk_entity *u = &e->m->entities[azar((int)e->m->n_entities)];

			u->selected = azar(2);
			u->grupos ^= 1u << azar(10);
		}
		if (!ee_red_paso(e->r, e->m, cuenta, e))
			break;
		pasos++;
	}
	return pasos;
}

/* ----------------------------------------------------------- un cable malo */

/* Se pone entre dos equipos: parte los mensajes por donde sea, los retrasa, los calla o corta. */
typedef struct {
	red_zocalo z[2];
	red_bytes datos[2];   /* de 0 a 1 y de 1 a 0 */
	red_bytes marcas[2];  /* cuando ha llegado cada tanda: hora y bytes */
} hilo_de_cable;

typedef struct {
	red_zocalo escucha;
	int puerto, destino;
	hilo_de_cable hilo[CLIENTES];
	int n;
	int por_vez, retraso; /* bytes por vuelta, como mucho; ms */
	int calla, corta;
	unsigned long pasados;
} cable;

static void cable_abre(cable *c, int destino, int por_vez, int retraso)
{
	uint32_t ip;

	memset(c, 0, sizeof *c);
	(void)red_ip(AQUI, &ip);
	c->escucha = red_abre(ip, 0, 0, &c->puerto);
	if (c->escucha == RED_SIN_ZOCALO)
		ee_fatal("no se puede escuchar en " AQUI);
	c->destino = destino;
	c->por_vez = por_vez;
	c->retraso = retraso;
}

static void cable_pasa(cable *c, hilo_de_cable *h, int k, int64_t ahora)
{
	unsigned char d[4096];
	size_t puede = 0, i;
	int n;

	while (h->z[k] != RED_SIN_ZOCALO && (n = (int)recv(h->z[k], (char *)d, sizeof d, 0)) > 0) {
		red_pon(&h->datos[k], d, (size_t)n);
		red_pon64(&h->marcas[k], (uint64_t)ahora);
		red_pon32(&h->marcas[k], (uint32_t)n);
	}
	if (c->calla)
		return;
	for (i = 0; i + 12 <= h->marcas[k].n; i += 12) {
		red_lector l = { h->marcas[k].d + i, 12, 0, 0 };

		if ((int64_t)red_lee64(&l) + c->retraso > ahora)
			break;
		puede += red_lee32(&l);
	}
	if (c->por_vez && puede > 0) {
		size_t tope = (size_t)(1 + azar(c->por_vez));

		puede = puede > tope ? tope : puede;
	}
	if (!puede || (n = (int)send(h->z[!k], (const char *)h->datos[k].d, puede, MSG_NOSIGNAL)) <= 0)
		return;
	c->pasados += (unsigned long)n;
	red_quita(&h->datos[k], (size_t)n);
	while (n > 0) { /* lo que se ha mandado deja de estar apuntado */
		uint32_t hay = ee_u32(h->marcas[k].d + 8), quita = hay < (uint32_t)n ? hay : (uint32_t)n;

		n -= (int)quita;
		hay -= quita;
		if (!hay) {
			red_quita(&h->marcas[k], 12);
			continue;
		}
		for (i = 0; i < 4; i++)
			h->marcas[k].d[8 + i] = (unsigned char)(hay >> 8 * i);
	}
}

static void cable_mueve(cable *c, int64_t ahora)
{
	red_zocalo z;
	int i, k;

	if (!c->puerto)
		return;
	while (c->n < CLIENTES && (z = red_acepta(c->escucha)) != RED_SIN_ZOCALO) {
		red_enlace e;
		uint32_t ip;

		memset(&e, 0, sizeof e);
		(void)red_ip(AQUI, &ip);
		if (red_enlace_conecta(&e, ip, c->destino) != 0)
			ee_fatal("el cable no llega al anfitrion");
		c->hilo[c->n].z[0] = z;
		c->hilo[c->n++].z[1] = e.z;
	}
	for (i = 0; i < c->n; i++)
		for (k = 0; k < 2; k++) {
			if (c->corta && c->hilo[i].z[k] != RED_SIN_ZOCALO) {
				red_cierra_zocalo(c->hilo[i].z[k]);
				c->hilo[i].z[k] = RED_SIN_ZOCALO;
			}
			if (!c->corta)
				cable_pasa(c, &c->hilo[i], k, ahora);
		}
}

static void cable_cierra(cable *c)
{
	int i, k;

	c->corta = 1;
	cable_mueve(c, 0);
	for (i = 0; i < c->n; i++)
		for (k = 0; k < 2; k++) {
			red_suelta(&c->hilo[i].datos[k]);
			red_suelta(&c->hilo[i].marcas[k]);
		}
	red_cierra_zocalo(c->escucha);
	memset(c, 0, sizeof *c);
}

/* ---------------------------------------------------------- comprobaciones */

static unsigned fallos, pruebas;

static void espera(int bien, const char *que)
{
	pruebas++;
	if (bien)
		return;
	fallos++;
	printf("  MAL: %s\n", que);
}

/* Un grupo de equipos en este proceso: el 0 es el anfitrion. */
typedef struct {
	equipo e[1 + CLIENTES];
	cable cable[1 + CLIENTES]; /* el de cada uno, si tiene */
	int n;
	int64_t ahora;
} grupo;

static void config_de_prueba(ee_red_config *c, const mundo *w)
{
	ee_red_normal(c);
	c->ip = AQUI;
	c->puerto = 0;
	c->puerto_busca = 0;
	c->civ_vale = civ_vale;
	c->civ_datos = (void *)w;
}

static void abre_grupo(grupo *g, const mundo *w, const ee_red_config *c, const ee_red_opciones *o)
{
	char error[200];
	int k;

	memset(g, 0, sizeof *g);
	g->ahora = 1000;
	g->e[0].w = w;
	g->e[0].r = ee_red_crea(c, o, error, sizeof error);
	if (!g->e[0].r)
		ee_fatal("%s", error);
	g->n = 1;
	for (k = 0; k <= CLIENTES; k++) {
		g->e[k].hasta = ~0ul;
		g->e[k].fin = -1;
		g->e[k].azar = w->azar * 31u + (uint32_t)k * 977u;
		g->e[k].persiste = 1;
	}
}

/* Entra uno; con `por_vez` o `retraso`, por un cable malo. */
static equipo *entra(grupo *g, const ee_red_config *base, int por_vez, int retraso)
{
	equipo *e = &g->e[g->n];
	ee_red_config c = *base;
	char error[200];

	c.puerto = ee_red_puerto(g->e[0].r);
	if (por_vez || retraso) {
		cable_abre(&g->cable[g->n], c.puerto, por_vez, retraso);
		c.puerto = g->cable[g->n].puerto;
	}
	e->w = g->e[0].w;
	e->r = ee_red_entra(&c, error, sizeof error);
	if (!e->r)
		ee_fatal("%s", error);
	g->n++;
	return e;
}

static void mueve_grupo(grupo *g, int ms)
{
	int k, paso = 10;

	for (; ms > 0; ms -= paso) {
		g->ahora += paso;
		for (k = 0; k < g->n; k++)
			if (g->e[k].r)
				(void)mueve_equipo(&g->e[k], g->ahora);
		for (k = 0; k < g->n; k++)
			cable_mueve(&g->cable[k], g->ahora);
	}
}

static void cierra_grupo(grupo *g)
{
	int k;

	for (k = 0; k < g->n; k++) {
		if (g->e[k].r)
			suelta_equipo(&g->e[k]);
		if (g->cable[k].puerto)
			cable_cierra(&g->cable[k]);
	}
}

static int todos_en(const grupo *g, int fase)
{
	int k;

	for (k = 0; k < g->n; k++)
		if (g->e[k].r && ee_red_fase(g->e[k].r) != fase)
			return 0;
	return 1;
}

static void empieza_grupo(grupo *g)
{
	int k;

	for (k = 0; k < 2000 && (ee_red_conectados(g->e[0].r) < g->n - 1 ||
		!ee_red_puede_empezar(g->e[0].r, NULL)); k++)
		mueve_grupo(g, 10);
	espera(ee_red_empieza(g->e[0].r, civ_al_azar, (void *)g->e[0].w) == 0, "empieza la partida");
	for (k = 0; k < 3000 && !todos_en(g, EE_RED_JUGANDO); k++)
		mueve_grupo(g, 10);
	espera(todos_en(g, EE_RED_JUGANDO), "cargan todos y empieza la partida");
	for (k = 0; k < g->n; k++)
		if (g->e[k].fin >= 0)
			printf("  el %d: %s\n", k, ee_red_motivo(g->e[k].fin));
}

/* Todos juegan hasta el mismo paso y tienen que acabar con la misma huella. */
static void juega_grupo(grupo *g, unsigned long hasta, const char *que)
{
	uint64_t mia = 0;
	int k, vueltas, faltan = 1;

	for (k = 0; k < g->n; k++)
		g->e[k].hasta = hasta;
	for (vueltas = 0; faltan && vueltas < 400000; vueltas++) {
		mueve_grupo(g, 10);
		for (faltan = 0, k = 0; k < g->n; k++)
			faltan += g->e[k].r && ee_red_fase(g->e[k].r) == EE_RED_JUGANDO &&
				!g->e[k].parado && g->e[k].m->ticks < hasta;
	}
	espera(!faltan, "todos llegan al final");
	for (k = 0; k < g->n; k++) {
		if (!g->e[k].r || ee_red_fase(g->e[k].r) != EE_RED_JUGANDO || g->e[k].parado)
			continue;
		if (!mia)
			mia = ee_red_huella(g->e[k].m);
		espera(ee_red_huella(g->e[k].m) == mia, que);
	}
	printf("  %s: %d equipos, paso %lu, huella %016llx\n", que, g->n, hasta,
		(unsigned long long)mia);
	for (k = 0; k < g->n; k++)
		g->e[k].hasta = ~0ul;
}

/* ---- las ordenes como bytes ---- */

static void prueba_ordenes(const mundo *w)
{
	static unsigned char d[EE_ORDEN_BYTES + 8];
	static int sel[EE_SK_MAX_ENTITIES], leida[EE_SK_MAX_ENTITIES];
	ee_red_sala s;
	ee_sk_match *m = ee_calloc(1, sizeof *m);
	ee_orden o, l;
	size_t n, k, i;
	int que, veces, malas = 0;
	unsigned aplicadas = 0, basura = 0;

	red_sala_vacia(&s, &w->opciones);
	empieza(w, &s, m);
	azar_estado = 5u;
	for (que = 1; que < EE_ORDENES; que++)
		espera(ee_orden_nombre(que) != NULL && ee_orden_nombre(que)[0], "toda orden tiene nombre");
	espera(!ee_orden_nombre(0) && !ee_orden_nombre(EE_ORDENES) && !ee_orden_nombre(-1),
		"las que no existen no tienen nombre");
	for (veces = 0; veces < 20000; veces++) {
		una_orden(w, m, azar(m->n_jugadores), &o, sel);
		n = ee_orden_escribe(&o, d, sizeof d);
		if (!n) { /* sin blanco que elegir, no vale: no se manda */
			malas += ee_orden_vale(&o) == 0;
			continue;
		}
		memset(&l, 0xa5, sizeof l);
		malas += ee_orden_lee(d, n + 3, &l, leida, EE_SK_MAX_ENTITIES) != n || l.que != o.que;
		malas += ee_orden_con_elegidos(o.que) &&
			(l.n != o.n || (o.n && memcmp(l.sel, o.sel, o.n * sizeof *sel) != 0));
		if (o.que == EE_ORD_MURALLA)
			malas += l.x != o.x || l.y != o.y || l.x2 != o.x2 || l.y2 != o.y2;
		if (o.que == EE_ORD_ENVIA)
			malas += l.a != o.a || l.b != o.b || l.c != o.c;
		if (o.que == EE_ORD_REUNION || o.que == EE_ORD_REUNION_AIRE || o.que == EE_ORD_DESPEGA)
			malas += l.a != o.a || l.b != o.b;
		malas += ee_orden_escribe(&l, d, sizeof d) != n;
		for (k = 0; k < n; k++)
			malas += ee_orden_lee(d, k, &l, leida, EE_SK_MAX_ENTITIES) != 0;
	}
	espera(!malas, "lo escrito se lee igual, y cortado no se lee");
	memset(&o, 0, sizeof o);
	o.que = EE_ORD_MUEVE;
	o.sel = sel;
	o.n = EE_SK_MAX_ENTITIES;
	memset(sel, 0, sizeof sel);
	espera(ee_orden_escribe(&o, d, sizeof d) > 0 && ee_orden_escribe(&o, d, 100) == 0,
		"caben todas las unidades, y sin sitio no escribe");
	espera(ee_orden_lee(d, sizeof d, &l, leida, 10) == 0, "mas elegidos de los que caben");
	o.x = NAN;
	espera(ee_orden_vale(&o) != 0, "un NaN");
	o.x = INFINITY;
	espera(ee_orden_vale(&o) != 0, "un infinito");
	o.x = 0.0f;
	sel[3] = -1;
	espera(ee_orden_vale(&o) != 0, "un elegido negativo");
	sel[3] = EE_SK_MAX_ENTITIES;
	espera(ee_orden_vale(&o) != 0, "un elegido que no cabe");
	sel[3] = 0;
	for (que = -3; que < 300; que++) {
		static const int raros[] = { -2147483647 - 1, -2, -1, 0, 1, 7, 8, 40, 16383, 16384, 65536,
			2147483647 };

		for (k = 0; k < sizeof raros / sizeof *raros; k++)
			for (i = 0; i < sizeof raros / sizeof *raros; i++) {
				memset(&o, 0, sizeof o);
				o.que = que;
				o.a = raros[k];
				o.b = raros[i];
				o.c = raros[(k + i) % (sizeof raros / sizeof *raros)];
				o.sel = sel;
				o.n = 1;
				sel[0] = azar((int)m->n_entities + 20);
				(void)ee_orden_aplica(m, azar(10) - 1, &o, NULL);
			}
	}
	sel[0] = 0;
	/* bytes al azar, y ordenes buenas con bytes cambiados */
	for (veces = 0; veces < 400000; veces++) {
		if (veces % 2) {
			una_orden(w, m, azar(m->n_jugadores), &o, sel);
			n = ee_orden_escribe(&o, d, sizeof d);
			for (k = 0; k < 2 && n; k++)
				d[azar((int)n)] = (unsigned char)azar(256);
			n = n ? n : 1;
		} else {
			n = (size_t)(1 + azar(60));
			for (k = 0; k < n; k++)
				d[k] = (unsigned char)(azar(3) ? azar(256) : 0);
			d[0] = (unsigned char)azar(EE_ORDENES + 2);
		}
		if (!ee_orden_lee(d, n, &l, leida, EE_SK_MAX_ENTITIES)) {
			basura++;
			continue;
		}
		aplicadas++;
		if (l.que == EE_ORD_MURALLA && azar(50)) /* planea caminos: unas pocas */
			continue;
		(void)ee_orden_aplica(m, azar(m->n_jugadores), &l, NULL);
		if (veces % 2000 == 0)
			ee_red_un_paso(m);
	}
	printf("  ordenes: %d tipos, %u de bytes al azar aplicadas y %u rechazadas\n",
		EE_ORDENES - 1, aplicadas, basura);
	espera(aplicadas > 1000 && basura > 1000, "hay de las dos");
	/* una entidad de otro no obedece. Las obras y las murallas son de quien las paga */
	for (k = 0; k < m->n_entities; k++)
		if (m->entities[k].alive && m->entities[k].team == 1 && !m->entities[k].building)
			break;
	if (k < m->n_entities) {
		uint64_t antes = ee_red_huella(m);

		memset(&o, 0, sizeof o);
		sel[0] = (int)k;
		o.sel = sel;
		o.n = 1;
		o.x = o.y = 5.0f;
		for (que = 1; que < EE_ORDENES; que++) {
			if (!ee_orden_con_elegidos(que) || que == EE_ORD_CONSTRUYE || que == EE_ORD_MURALLA)
				continue;
			o.que = que;
			o.a = que == EE_ORD_TRAE ? EE_RESOURCE_WOOD : 0;
			(void)ee_orden_aplica(m, 0, &o, NULL);
			if (ee_red_huella(m) != antes)
				break;
		}
		if (que < EE_ORDENES)
			printf("  cambia algo: %s\n", ee_orden_nombre(que));
		espera(que == EE_ORDENES, "las unidades de otro no hacen caso");
	}
	ee_sk_free(m);
	free(m);
}

/* ---- la sala ---- */

static void prueba_sala(const mundo *w)
{
	static grupo g;
	ee_red_config c, otra;
	ee_red_opciones o = w->opciones;
	const ee_red_sala *s;
	equipo *a, *b;
	unsigned char civ[EE_CIV_FICHERO_MAX];
	size_t n;
	int quien, k;

	config_de_prueba(&c, w);
	c.nombre = "Jugador";
	if (o.partida.origen == EE_GUARDADO_ALEATORIO)
		o.partida.jugadores = o.partida.aleatorio.jugadores = 4;
	if (o.partida.jugadores < 3)
		return;
	abre_grupo(&g, w, &c, &o);
	g.e[0].persiste = 0;
	a = entra(&g, &c, 0, 0);
	b = entra(&g, &c, 60, 30);
	a->persiste = b->persiste = 0;
	mueve_grupo(&g, 3000);
	s = ee_red_mira(g.e[0].r);
	espera(ee_red_fase(a->r) == EE_RED_EN_SALA && ee_red_fase(b->r) == EE_RED_EN_SALA &&
		s->sitio[1].tipo == EE_RED_PERSONA && s->sitio[2].tipo == EE_RED_PERSONA, "entran dos");
	espera(strcmp(s->sitio[1].nombre, "Jugador 2") == 0 &&
		strcmp(s->sitio[2].nombre, "Jugador 3") == 0, "no hay dos nombres iguales");
	espera(s->sitio[1].comprobado == EE_RED_BIEN, "los dos tienen el mapa");
	espera(!ee_red_puede_empezar(g.e[0].r, &quien) && quien == 1, "falta que esten listos");
	ee_red_pon_listo(a->r, 1);
	ee_red_pon_listo(b->r, 1);
	ee_red_pon_nombre(a->r, "  Zo\xe9\t ");
	ee_red_pon_color(b->r, ee_red_yo(b->r), 7);
	ee_red_pon_color(a->r, ee_red_yo(a->r), 0); /* es el del anfitrion */
	ee_red_pon_bando(a->r, ee_red_yo(a->r), 3);
	mueve_grupo(&g, 1000);
	espera(strcmp(s->sitio[1].nombre, "Zo\xe9") == 0, "el nombre se limpia");
	espera(s->sitio[2].color == 7 && s->sitio[1].color == 1, "los colores no se repiten");
	espera(s->sitio[1].bando == 3 && s->sitio[1].listo && s->sitio[2].listo, "bando y listos");
	espera(ee_red_puede_empezar(g.e[0].r, NULL), "ya se puede empezar");
	if (o.partida.jugadores > 3) {
		ee_red_cambia_sitio(b->r, 3);
		ee_red_cambia_sitio(a->r, 0); /* ocupado */
		mueve_grupo(&g, 1000);
		espera(ee_red_yo(b->r) == 3 && ee_red_yo(a->r) == 1 && s->sitio[3].color == 7 &&
			s->sitio[2].tipo == EE_RED_LIBRE, "se cambia de sitio con lo suyo");
	}
	n = civ_llamada(w, w->hay_civs && w->civs.n_civs ? w->civs.civs[0].nombre : "", civ, sizeof civ);
	if (n) {
		ee_red_pon_civ(a->r, 1, 0, civ, n);
		mueve_grupo(&g, 500);
		espera(s->sitio[1].n_civ == n && memcmp(s->sitio[1].civ, civ, n) == 0, "civilizacion");
		civ[n - 1] = 0xff; /* un bono que no existe: el anfitrion no la admite */
		ee_red_pon_civ(a->r, 1, 0, civ, n);
		mueve_grupo(&g, 500);
		espera(s->sitio[1].civ[n - 1] != 0xff, "una civilizacion que no vale no se pone");
	}
	ee_red_dice(a->r, "hola\n a todos");
	mueve_grupo(&g, 500);
	espera(g.e[0].chats == 1 && b->chats == 1 && a->chats == 1 &&
		strcmp(b->ultimo_chat, "hola a todos") == 0, "el chat llega a todos");
	for (k = 0; k < 50; k++)
		ee_red_dice(a->r, "spam");
	mueve_grupo(&g, 500);
	espera(b->chats < 12, "no se puede inundar el chat");
	/* cambiar las opciones: hay que mirarlas otra vez */
	o.partida.epoca_partida = 2;
	o.partida.maravillas = 3;
	o.partida.maravillas_minutos = 20;
	if (o.partida.origen == EE_GUARDADO_ALEATORIO)
		o.partida.jugadores = o.partida.aleatorio.jugadores = 3;
	espera(ee_red_pon_opciones(g.e[0].r, &o) == 0, "cambia las opciones");
	espera(!s->sitio[1].listo && !ee_red_puede_empezar(g.e[0].r, NULL), "ya no estan listos");
	mueve_grupo(&g, 1000);
	k = o.partida.origen == EE_GUARDADO_ALEATORIO ? 2 : ee_red_yo(b->r);
	espera(ee_red_mira(b->r)->opciones.partida.maravillas == 3 &&
		ee_red_mira(b->r)->opciones.partida.maravillas_minutos == 20,
		"llega con cuantas maravillas se gana y en cuanto tiempo");
	espera(ee_red_mira(b->r)->opciones.partida.epoca_partida == 2 && ee_red_yo(b->r) == k &&
		s->sitio[k].comprobado == EE_RED_BIEN, "les llegan, y el del sitio quitado pasa a otro");
	if (o.partida.origen == EE_GUARDADO_ALEATORIO) {
		o.partida.jugadores = 2;
		espera(ee_red_pon_opciones(g.e[0].r, &o) != 0, "no caben: no se cambia");
	}
	/* quienes no pueden entrar */
	otra = c;
	otra.calculo = 1234u;
	a = entra(&g, &otra, 0, 0);
	mueve_grupo(&g, 1000);
	espera(a->fin == EE_RED_OTRO_CALCULO, "otro calculo no entra");
	while (ee_red_conectados(g.e[0].r) + 1 < s->opciones.partida.jugadores && g.n < CLIENTES) {
		(void)entra(&g, &c, 0, 0);
		mueve_grupo(&g, 300);
	}
	a = entra(&g, &c, 0, 0);
	mueve_grupo(&g, 1000);
	espera(a->fin == EE_RED_LLENA, "no cabe uno mas");
	ee_red_expulsa(g.e[0].r, 1);
	mueve_grupo(&g, 1000);
	espera(g.e[1].fin == EE_RED_EXPULSADO && s->sitio[1].tipo == EE_RED_LIBRE, "se puede expulsar");
	k = ee_red_yo(b->r);
	ee_red_cierra(b->r);
	b->r = NULL;
	mueve_grupo(&g, 1000);
	espera(s->sitio[k].tipo == EE_RED_LIBRE && g.e[0].salidos[k] == EE_RED_SE_VA + 1,
		"el que se va deja el sitio libre");
	cierra_grupo(&g);
}

static void prueba_busca(const mundo *w)
{
	ee_red_config c;
	ee_red *r;
	ee_red_busca *b;
	const ee_red_partida *lista;
	char error[200], ip[EE_RED_IP];
	uint32_t numero;
	red_zocalo z;
	int puerto = 0, k;

	/* un puerto libre: el sistema da uno y se suelta */
	(void)red_ip(AQUI, &numero);
	z = red_abre(numero, 0, 1, &puerto);
	red_cierra_zocalo(z);
	config_de_prueba(&c, w);
	c.puerto_busca = puerto;
	r = ee_red_crea(&c, &w->opciones, error, sizeof error);
	b = ee_red_busca_abre(AQUI, puerto, error, sizeof error);
	if (!r || !b)
		ee_fatal("%s", error);
	espera(ee_red_se_anuncia(r), "contesta a quien busca");
	for (k = 1; k < 50; k++) {
		ee_red_busca_atiende(b, k * 100);
		ee_red_atiende(r, k * 100);
	}
	espera(ee_red_busca_lista(b, &lista) == 1 && lista[0].puerto == ee_red_puerto(r) &&
		strcmp(lista[0].ip, AQUI) == 0 && lista[0].personas == 1 && !lista[0].empezada &&
		strcmp(lista[0].titulo, "Prueba") == 0 && lista[0].version == EE_RED_VERSION,
		"se encuentra la partida");
	ee_red_cierra(r);
	for (; k < 150; k++)
		ee_red_busca_atiende(b, k * 100);
	espera(ee_red_busca_lista(b, &lista) == 0, "y se olvida cuando ya no esta");
	ee_red_busca_cierra(b);
	k = 7;
	espera(ee_red_lee_direccion(" 192.168.1.20 ", ip, &k) == 0 && k == 7 &&
		strcmp(ip, "192.168.1.20") == 0, "una direccion");
	espera(ee_red_lee_direccion("10.0.0.1:4000", ip, &k) == 0 && k == 4000, "con su puerto");
	espera(ee_red_lee_direccion("10.0.0", ip, &k) && ee_red_lee_direccion("10.0.0.256", ip, &k) &&
		ee_red_lee_direccion("10.0.0.1:0", ip, &k) && ee_red_lee_direccion("10.0.0.1:70000", ip, &k) &&
		ee_red_lee_direccion("equipo", ip, &k) && ee_red_lee_direccion("", ip, &k) &&
		ee_red_lee_direccion("10.0.0.1.5", ip, &k) && ee_red_lee_direccion("1.2.3.4:", ip, &k),
		"las que no lo son");
}

/* ---- partidas ---- */

static void prueba_partida(const mundo *w, unsigned long pasos)
{
	static grupo g;
	ee_red_config c;
	equipo *e;
	unsigned tipos = 0, hechas = 0;
	int k, n = w->opciones.partida.jugadores, juntos = n > 3 ? 3 : n;

	config_de_prueba(&c, w);
	c.huella_cada = 5;
	abre_grupo(&g, w, &c, &w->opciones);
	for (k = 1; k < juntos; k++)
		(void)entra(&g, &c, k == 1 ? 200 : 0, k == 1 ? 80 : 150);
	for (k = 0; k < juntos; k++)
		g.e[k].cada = 2;
	empieza_grupo(&g);
	juega_grupo(&g, pasos, "con mensajes partidos y retraso");
	for (k = 1; k < EE_ORDENES; k++) {
		tipos += g.e[0].dadas[k] > 0;
		hechas += g.e[0].hechas[k] > 0;
	}
	printf("  %u tipos de orden dados, %u con efecto, %d bytes por segundo de partida y jugador\n",
		tipos, hechas, (int)(g.cable[1].pasados * 10 / (pasos ? pasos : 1)));
	espera(tipos == EE_ORDENES - 1, "salen ordenes de todos los tipos");
	/* parar y seguir */
	ee_red_pausa(g.e[1].r, 1);
	mueve_grupo(&g, 3000);
	for (k = 0; k < g.n; k++)
		espera(ee_red_parada(g.e[k].r) == 1 && g.e[k].pausas == 1, "todos ven quien la ha parado");
	pasos = g.e[0].m->ticks;
	mueve_grupo(&g, 3000);
	espera(g.e[0].m->ticks == pasos, "parada no avanza");
	ee_red_pausa(g.e[0].r, 0);
	mueve_grupo(&g, 2000);
	espera(g.e[0].m->ticks > pasos && ee_red_parada(g.e[1].r) < 0, "y sigue");
	/* uno se retrasa: se le espera, y si no vuelve se queda fuera */
	e = &g.e[juntos - 1];
	e->parado = 1;
	mueve_grupo(&g, 6000);
	espera(ee_red_esperando(g.e[0].r) == 1u << (juntos - 1) &&
		ee_red_esperando(e->r) == 1u << (juntos - 1), "se espera al que se retrasa");
	pasos = g.e[0].m->ticks;
	mueve_grupo(&g, 3000);
	espera(g.e[0].m->ticks == pasos, "nadie se adelanta");
	e->parado = 0;
	mueve_grupo(&g, 3000);
	espera(!ee_red_esperando(g.e[0].r) && g.e[0].m->ticks > pasos, "cuando vuelve, se sigue");
	juega_grupo(&g, g.e[0].m->ticks + 20, "despues de esperar");
	e->parado = 1;
	mueve_grupo(&g, 70000);
	espera(e->fin == EE_RED_ATASCO && g.e[0].salidos[juntos - 1] == EE_RED_ATASCO + 1 &&
		g.e[0].m->ia[juntos - 1].automatico, "si no vuelve, lo lleva el ordenador");
	juega_grupo(&g, g.e[0].m->ticks + 200, "sin el atascado");
	cierra_grupo(&g);
}

/* Un punto de agua lejos de todos: cerca de una base matan al profeta antes de que acabe. */
static void agua_apartada(const mundo *w, const ee_sk_match *m, float *x, float *y)
{
	float mejor = -1.0f;
	int k;

	for (k = 0; k < 40; k++) {
		float px, py, cerca = 1.0e9f;
		size_t i;

		if (!punto_de(w, EE_SK_SUELO_AGUA, &px, &py))
			return;
		for (i = 0; i < m->n_entities; i++) {
			const ee_sk_entity *e = &m->entities[i];
			float dx = e->x - px, dy = e->y - py;

			if (e->alive && dx * dx + dy * dy < cerca)
				cerca = dx * dx + dy * dy;
		}
		if (cerca > mejor) {
			mejor = cerca;
			*x = px;
			*y = py;
		}
	}
}

/* Un profeta lanza un huracan y luego lo lleva a otro sitio: al azar no sale casi nunca. */
static void prueba_huracan(const mundo *w)
{
	static grupo g;
	ee_red_config c;
	ee_orden o = { .que = EE_ORD_CALAMIDAD, .a = EE_CAL_HURACAN, .b = -1, .n = 1 };
	float x, y;
	int k, quien = -1;

	azar_estado = 99u;
	if (!w->hay_religion || !punto_de(w, EE_SK_SUELO_AGUA, &x, &y))
		return;
	config_de_prueba(&c, w);
	abre_grupo(&g, w, &c, &w->opciones);
	(void)entra(&g, &c, 0, 20);
	empieza_grupo(&g);
	juega_grupo(&g, 10, "antes del huracan");
	agua_apartada(w, g.e[0].m, &x, &y);
	for (k = 0; k < g.n; k++) { /* lo mismo en los dos y en el mismo paso */
		quien = ee_sk_spawn(g.e[k].m, EE_PROFETA_ID, 1, x, y);
		if (quien >= 0)
			g.e[k].m->entities[quien].poder = 100.0f;
	}
	o.sel = &quien;
	o.x = x;
	o.y = y;
	espera(quien >= 0 && ee_red_manda(g.e[1].r, &o) == 0, "el jugador 2 pide un huracan");
	juega_grupo(&g, 60, "con el huracan");
	for (k = 0; k < g.n; k++)
		espera(ee_sk_calamities(g.e[k].m)->n_activas == 1, "el huracan esta en los dos");
	memset(&o, 0, sizeof o);
	o.que = EE_ORD_LLEVA_CALAMIDAD;
	o.a = (int)ee_sk_calamities(g.e[1].m)->activa[0].numero;
	o.x = x + 3.0f;
	o.y = y;
	(void)ee_red_manda(g.e[0].r, &o); /* no es suyo */
	(void)ee_red_manda(g.e[1].r, &o);
	juega_grupo(&g, 90, "llevandolo");
	espera(g.e[0].hechas[EE_ORD_LLEVA_CALAMIDAD] == 1 && g.e[1].hechas[EE_ORD_LLEVA_CALAMIDAD] == 1,
		"solo lo lleva su dueno");
	cierra_grupo(&g);
}

/* Se corta el cable de uno: los demas siguen, con el ordenador en su sitio y en el mismo turno. */
static void prueba_corte(const mundo *w, int calla)
{
	static grupo g;
	ee_red_config c;
	int k, n = w->opciones.partida.jugadores;

	if (n < 3)
		return;
	config_de_prueba(&c, w);
	abre_grupo(&g, w, &c, &w->opciones);
	(void)entra(&g, &c, 0, 5);
	(void)entra(&g, &c, 0, 40);
	for (k = 0; k < 3; k++)
		g.e[k].cada = 5;
	empieza_grupo(&g);
	juega_grupo(&g, 100, "antes del corte");
	g.cable[1].corta = !calla;
	g.cable[1].calla = calla;
	mueve_grupo(&g, calla ? 65000 : 3000);
	espera(g.e[1].fin == (calla ? EE_RED_SILENCIO : EE_RED_CORTE), "el cortado se entera");
	espera(g.e[0].salidos[1] == g.e[2].salidos[1] &&
		g.e[0].salidos[1] == (calla ? EE_RED_SILENCIO : EE_RED_CORTE) + 1, "y los demas saben por que");
	juega_grupo(&g, g.e[0].m->ticks + 300, calla ? "tras el silencio" : "tras el corte");
	espera(g.e[2].m->ia[1].automatico && !g.e[2].m->ia[2].automatico, "su sitio es del ordenador");
	/* se va el anfitrion */
	ee_red_cierra(g.e[0].r);
	g.e[0].r = NULL;
	ee_sk_free(g.e[0].m);
	free(g.e[0].m);
	mueve_grupo(&g, 1000);
	espera(g.e[2].fin == EE_RED_SE_VA, "sin anfitrion se acaba la red");
	ee_red_deja(g.e[2].m, 0);
	for (k = 0; k < 50; k++)
		ee_red_un_paso(g.e[2].m);
	espera(g.e[2].m->ia[0].automatico, "y se puede seguir contra el ordenador");
	cierra_grupo(&g);
}

static void prueba_separada(const mundo *w)
{
	static grupo g;
	ee_red_config c;
	unsigned long paso;

	config_de_prueba(&c, w);
	abre_grupo(&g, w, &c, &w->opciones);
	(void)entra(&g, &c, 0, 0);
	empieza_grupo(&g);
	juega_grupo(&g, 60, "antes de separarse");
	paso = g.e[1].m->ticks;
	g.e[1].m->stock[1][EE_RESOURCE_WOOD] += 1.0f; /* una madera de mas */
	mueve_grupo(&g, 8000);
	espera(g.e[1].fin == EE_RED_SEPARADA, "se nota que una partida ya no es la misma");
	espera(g.e[1].m->ticks - paso <= 50 + 20, "en la siguiente huella");
	espera(g.e[0].salidos[1] == EE_RED_SEPARADA + 1, "y el anfitrion sigue sin el");
	cierra_grupo(&g);
}

/* Alguien que dice cosas raras: el anfitrion lo echa y su partida ni se entera. */
static void prueba_basura(const mundo *w)
{
	static grupo g;
	static const int tipos[] = { RED_HOLA, RED_PIDE, RED_COMPRUEBA, RED_CARGADA, RED_ORDEN, RED_VOY,
		RED_ADIOS, RED_LATIDO, RED_CHAT, RED_PAUSA, RED_SALA, RED_AVISO, RED_CARGA, RED_INICIO,
		RED_TURNO, RED_ESPERA, RED_FUERA, 0, 99, 255 };
	ee_red_config c;
	uint32_t ip;
	int veces, k, rechazos = 0, jugando;

	(void)red_ip(AQUI, &ip);
	config_de_prueba(&c, w);
	for (jugando = 0; jugando < 2; jugando++) {
		abre_grupo(&g, w, &c, &w->opciones);
		(void)entra(&g, &c, 0, 0);
		g.e[0].cada = g.e[1].cada = 6;
		if (jugando)
			empieza_grupo(&g);
		else
			mueve_grupo(&g, 500);
		for (veces = 0; veces < 400; veces++) {
			red_enlace e;
			red_bytes b = { NULL, 0, 0 };
			unsigned char d[300];
			int n, saluda = azar(3) != 0;

			memset(&e, 0, sizeof e);
			azar_estado = (uint32_t)veces * 2654435761u + (uint32_t)jugando;
			if (red_enlace_conecta(&e, ip, ee_red_puerto(g.e[0].r)) != 0)
				ee_fatal("no se puede conectar");
			if (saluda) { /* con un saludo bueno, y luego lo que sea */
				red_pon(&b, RED_MAGIA, 4);
				red_pon16(&b, EE_RED_VERSION + (azar(8) == 0));
				red_pon64(&b, ee_red_calculo());
				red_pon_texto(&b, "Raro");
				red_enlace_manda(&e, RED_HOLA, b.d, b.n);
			}
			for (k = 0; k < 6; k++) {
				int tipo = azar(2) ? RED_PIDE + azar(9) : tipos[azar((int)(sizeof tipos / sizeof *tipos))], i;

				n = azar(5) ? azar(40) : azar(300);
				for (i = 0; i < n; i++)
					d[i] = (unsigned char)(azar(2) ? azar(256) : azar(4));
				if (azar(6) == 0)
					red_pon(&e.sale, d, (size_t)n); /* ni siquiera es un mensaje */
				else if (azar(8) == 0) {
					red_pon32(&e.sale, azar(2) ? 0xffffffffu : (uint32_t)azar(100000));
					red_pon8(&e.sale, (unsigned)tipo);
				} else
					red_enlace_manda(&e, tipo, d, (size_t)n);
			}
			for (k = 0; k < 6; k++) {
				red_enlace_mueve(&e);
				mueve_grupo(&g, 10);
			}
			rechazos += e.roto;
			red_enlace_cierra(&e);
			red_suelta(&b);
			mueve_grupo(&g, 10);
		}
		espera(rechazos > 100, "a los raros se les echa");
		espera(g.e[1].fin < 0 && ee_red_fase(g.e[1].r) == (jugando ? EE_RED_JUGANDO : EE_RED_EN_SALA),
			"y los demas ni se enteran");
		if (jugando)
			juega_grupo(&g, g.e[0].m->ticks + 100, "despues de la basura");
		cierra_grupo(&g);
	}
	printf("  basura: 800 conexiones raras, %d cortadas\n", rechazos);
}

/* Uno que ha entrado bien y, ya jugando, manda basura con forma de mensaje; y un anfitrion que
 * se la manda a los que entran. */
static void prueba_basura_dentro(const mundo *w)
{
	static grupo g;
	ee_red_config c;
	uint32_t ip;
	int veces, k, cortes = 0, i;

	config_de_prueba(&c, w);
	(void)red_ip(AQUI, &ip);
	for (veces = 0; veces < 60; veces++) {
		red_enlace e;
		red_zocalo escucha;
		red_lector l;
		red_bytes b = { NULL, 0, 0 };
		unsigned char d[400];
		char error[100];
		ee_red *r;
		int puerto, fase = 0;

		/* el anfitrion es de mentira */
		escucha = red_abre(ip, 0, 0, &puerto);
		c.puerto = puerto;
		r = ee_red_entra(&c, error, sizeof error);
		memset(&e, 0, sizeof e);
		e.z = RED_SIN_ZOCALO;
		for (k = 1; k < 200 && ee_red_fase(r) != EE_RED_ACABADA; k++) {
			ee_red_suceso s;

			ee_red_atiende(r, k * 10);
			while (ee_red_sucede(r, &s))
				;
			if (e.z == RED_SIN_ZOCALO) {
				e.z = red_acepta(escucha);
				continue;
			}
			red_enlace_mueve(&e);
			while (red_enlace_mensaje(&e, &l) > 0)
				red_enlace_hecho(&e, &l);
			azar_estado = (uint32_t)(veces * 1000 + k) * 2654435761u;
			if (fase == 0 && veces % 3) { /* una sala buena, a veces con un byte cambiado */
				ee_red_sala s2;

				red_sala_vacia(&s2, &w->opciones);
				s2.sitio[1].tipo = EE_RED_PERSONA;
				snprintf(s2.sitio[1].nombre, EE_RED_NOMBRE, "Yo");
				b.n = 0;
				red_pon8(&b, 1);
				red_pon_sala(&b, &s2);
				if (veces % 3 == 2)
					b.d[azar((int)b.n)] ^= (unsigned char)(1 + azar(255));
				red_enlace_manda(&e, RED_SALA, b.d, b.n);
				fase = 1;
			} else if (fase == 1 && veces % 6 == 1) {
				static const unsigned char carga[5] = { 2, 25, 0, 100, 0 };

				red_enlace_manda(&e, RED_CARGA, carga, 5);
				fase = 2;
			} else {
				int n = azar(400);

				for (i = 0; i < n; i++)
					d[i] = (unsigned char)(azar(3) ? azar(4) : azar(256));
				red_enlace_manda(&e, RED_CHAT + azar(RED_FUERA - RED_CHAT + 1), d, (size_t)n);
			}
		}
		cortes += ee_red_fase(r) == EE_RED_ACABADA;
		ee_red_cierra(r);
		red_enlace_cierra(&e);
		red_cierra_zocalo(escucha);
		red_suelta(&b);
	}
	espera(cortes == 60, "quien entra tampoco se fia del anfitrion");
	/* turnos con ordenes malas: la partida del que las recibe se corta sin aplicar nada raro */
	config_de_prueba(&c, w);
	abre_grupo(&g, w, &c, &w->opciones);
	(void)entra(&g, &c, 0, 0);
	empieza_grupo(&g);
	for (k = 0; k < 300; k++) {
		ee_orden o;
		static const int nadie[2] = { 0, 1 };

		memset(&o, 0, sizeof o);
		o.que = EE_ORD_MUEVE;
		o.sel = nadie;
		o.n = 2;
		(void)ee_red_manda(g.e[1].r, &o);
	}
	mueve_grupo(&g, 4000);
	espera(g.e[1].fin < 0 && g.e[0].dadas[EE_ORD_MUEVE] == 300, "300 ordenes de golpe se reparten");
	cierra_grupo(&g);
}

/* Que la partida no se acabe para todos cuando cae el jugador 0. */
static void prueba_final(const mundo *w)
{
	ee_red_opciones o = w->opciones;
	ee_red_sala s;
	ee_sk_match *m;
	size_t i;
	int k;

	if (o.partida.jugadores < 3)
		return;
	m = ee_calloc(1, sizeof *m);
	red_sala_vacia(&s, &o);
	empieza(w, &s, m);
	ee_alianzas_init(&m->alianzas, m->n_jugadores);
	ee_sk_relaciones(m);
	m->ia_parada = 1;
	for (k = 0; k < m->n_jugadores; k++) {
		if (k == m->n_jugadores - 1) {
			espera(m->result != 0 && ee_red_resultado(m, k) == 1, "gana el ultimo");
			break;
		}
		espera(!m->result && ee_red_resultado(m, m->n_jugadores - 1) == 0, "la partida sigue");
		for (i = 0; i < m->n_entities; i++)
			if (m->entities[i].team == k)
				m->entities[i].hp = 0.0f, m->entities[i].alive = 0;
		m->capital[k] = -1;
		ee_red_un_paso(m);
		espera(ee_red_resultado(m, k) == -1, "el que cae ha perdido");
	}
	ee_sk_free(m);
	free(m);
}

static int comprueba_todo(const mundo *w, int minutos)
{
	espera(ee_red_calculo() == ee_red_calculo(), "la huella de calculo es siempre la misma");
	printf("ordenes\n");
	prueba_ordenes(w);
	printf("sala\n");
	prueba_busca(w);
	prueba_sala(w);
	printf("partidas\n");
	prueba_partida(w, (unsigned long)minutos * PASOS_MINUTO);
	prueba_huracan(w);
	prueba_corte(w, 0);
	prueba_corte(w, 1);
	prueba_separada(w);
	printf("basura\n");
	prueba_basura(w);
	prueba_basura_dentro(w);
	prueba_final(w);
	printf("%u comprobaciones, %u fallos\n", pruebas, fallos);
	return fallos != 0;
}

/* ------------------------------------------------------- entre procesos */

static void duerme(int ms)
{
#ifdef _WIN32
	Sleep((DWORD)ms);
#else
	struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000 };

	(void)nanosleep(&t, NULL);
#endif
}

typedef struct {
	int anfitrion, personas, minutos, pierde, sale;
	const char *ip;
	int puerto, busca, ms;
	const char *relay, *codigo;
	char titulo[32];
} encargo;

/* La que le toca de --civs. */
static void civ_del_sitio(const mundo *w, ee_red *r, int sitio)
{
	const char *p = w->nombres;
	char nombre[EE_CIV_NOMBRE_MAX + 1];
	unsigned char civ[EE_CIV_FICHERO_MAX];
	size_t n = p ? strcspn(p, ",") : 0, cabe;
	int k;

	for (k = 0; p && k < sitio; k++) {
		p = p[n] ? p + n + 1 : NULL;
		n = p ? strcspn(p, ",") : 0;
	}
	if (!n)
		return;
	cabe = n < sizeof nombre ? n : sizeof nombre - 1;
	memcpy(nombre, p, cabe);
	nombre[cabe] = 0;
	cabe = civ_llamada(w, nombre, civ, sizeof civ);
	if (!cabe)
		ee_fatal("no hay civilizacion '%s'", nombre);
	ee_red_pon_civ(r, sitio, 0, civ, cabe);
}

/* 1 si a las personas ya les ha llegado la suya: hasta entonces no se empieza. */
static int con_su_civ(const mundo *w, const ee_red *r, int personas)
{
	const char *p = w->nombres;
	int k;

	for (k = 0; p && k < personas; k++) {
		size_t n = strcspn(p, ",");

		if (n && !ee_red_mira(r)->sitio[k].n_civ)
			return 0;
		p = p[n] ? p + n + 1 : NULL;
	}
	return 1;
}

static int juega(const mundo *w, const encargo *en)
{
	ee_red_config c;
	equipo e;
	char error[200], codigo[EE_RED_CODIGO] = "";
	int64_t limite = ee_red_ahora() + 60000, fin = 0;
	unsigned long hasta = (unsigned long)en->minutos * PASOS_MINUTO;
	unsigned tipos = 0;
	int k, empezada = 0, elegida = 0, alterada = 0, rc = 1;

	memset(&e, 0, sizeof e);
	ee_red_normal(&c);
	c.ip = en->ip;
	c.puerto = en->puerto;
	c.puerto_busca = en->busca;
	c.ms_paso = en->ms;
	c.relay = en->relay;
	c.codigo = en->codigo;
	c.civ_vale = civ_vale;
	c.civ_datos = (void *)w;
	e.r = en->anfitrion ? ee_red_crea(&c, &w->opciones, error, sizeof error) :
		ee_red_entra(&c, error, sizeof error);
	if (!e.r)
		ee_fatal("%s", error);
	e.w = w;
	e.hasta = hasta;
	e.fin = -1;
	e.azar = w->azar;
	e.persiste = 1;
	e.cada = 4;
	if (en->anfitrion) {
		for (k = 0; k < w->opciones.partida.jugadores; k++) {
			ee_red_pon_bando(e.r, k, w->bando[k]);
			civ_del_sitio(w, e.r, k);
		}
		if (!en->relay)
			printf("puerto %d\n", ee_red_puerto(e.r));
		fflush(stdout);
	}
	for (;;) {
		int pasos = mueve_equipo(&e, ee_red_ahora());

		if (en->anfitrion && strcmp(codigo, ee_red_codigo(e.r, NULL)) != 0 && ee_red_codigo(e.r, NULL)[0]) {
			snprintf(codigo, sizeof codigo, "%s", ee_red_codigo(e.r, NULL));
			printf("codigo %s\n", codigo);
			fflush(stdout);
		}
		if (!en->anfitrion && !elegida && ee_red_fase(e.r) == EE_RED_EN_SALA && ee_red_yo(e.r) > 0) {
			elegida = 1;
			civ_del_sitio(w, e.r, ee_red_yo(e.r));
		}
		if (en->anfitrion && !empezada && ee_red_fase(e.r) == EE_RED_EN_SALA &&
			ee_red_conectados(e.r) == en->personas - 1 && con_su_civ(w, e.r, en->personas) &&
			ee_red_puede_empezar(e.r, NULL))
			empezada = ee_red_empieza(e.r, civ_al_azar, (void *)w) == 0;
		if (e.fin >= 0)
			break;
		if (!e.preparada && ee_red_ahora() > limite) {
			printf("no ha empezado la partida\n");
			break;
		}
		if (e.preparada && en->pierde && !alterada &&
			e.m->ticks >= (unsigned long)en->pierde * PASOS_MINUTO) {
			alterada = 1;
			e.m->stock[ee_red_yo(e.r)][EE_RESOURCE_WOOD] += 1.0f;
		}
		if (e.preparada && en->sale && e.m->ticks >= (unsigned long)en->sale * PASOS_MINUTO) {
			printf("se va en el paso %lu\n", e.m->ticks);
			rc = 0;
			break;
		}
		if (e.preparada && e.m->ticks >= hasta) {
			/* el anfitrion espera a que lleguen los demas */
			if (!fin)
				fin = ee_red_ahora();
			rc = 0;
			if (!en->anfitrion || !ee_red_conectados(e.r) || ee_red_ahora() - fin > 60000)
				break;
		}
		if (!pasos)
			ee_red_espera(e.r, 2);
	}
	if (e.fin >= 0)
		printf("cortada: %s\n", ee_red_motivo(e.fin));
	for (k = 0; k < EE_SK_TEAMS; k++)
		if (e.salidos[k])
			printf("jugador %d: %s\n", k + 1, ee_red_motivo(e.salidos[k] - 1));
	for (k = 1; k < EE_ORDENES; k++)
		tipos += e.hechas[k] > 0;
	printf("sin efecto:");
	for (k = 1; k < EE_ORDENES; k++)
		if (!e.hechas[k])
			printf(" %s", ee_orden_nombre(k));
	printf("\n");
	if (e.preparada)
		printf("jugador %d paso %lu entidades %lu tipos %u resultado %d huella %016llx\n", ee_red_yo(e.r) + 1,
			e.m->ticks, (unsigned long)e.m->n_entities, tipos, e.m->result,
			(unsigned long long)ee_red_huella(e.m));
	suelta_equipo(&e);
	return rc;
}

/* La misma partida con ordenes de todos los jugadores, sin red. Para comparar dos equipos que no
 * se pueden conectar. */
static int simula(const mundo *w, int minutos)
{
	ee_red_sala s;
	ee_sk_match *m = ee_calloc(1, sizeof *m);
	int sel[24], k;
	ee_orden o;

	red_sala_vacia(&s, &w->opciones);
	for (k = 0; k < EE_SK_TEAMS; k++) {
		s.sitio[k].bando = w->bando[k];
		s.sitio[k].tipo = k % 2 ? EE_RED_MAQUINA : EE_RED_PERSONA;
	}
	empieza(w, &s, m);
	printf("inicio %016llx\n", (unsigned long long)ee_red_huella(m));
	while (m->ticks < (unsigned long)minutos * PASOS_MINUTO) {
		sostiene(w, m);
		azar_estado = (w->azar + (uint32_t)m->ticks) * 2654435761u;
		for (k = 0; k < m->n_jugadores; k += 2)
			if (azar(3) == 0) {
				una_orden(w, m, k, &o, sel);
				(void)ee_orden_aplica(m, k, &o, NULL);
			}
		ee_red_un_paso(m);
		if (m->ticks % PASOS_MINUTO == 0)
			printf("minuto %lu entidades %lu huella %016llx\n", m->ticks / PASOS_MINUTO,
				(unsigned long)m->n_entities, (unsigned long long)ee_red_huella(m));
	}
	ee_sk_free(m);
	free(m);
	return 0;
}

static int busca(const char *ip, int puerto)
{
	char error[200], mias[8][EE_RED_IP];
	ee_red_busca *b = ee_red_busca_abre(ip, puerto, error, sizeof error);
	const ee_red_partida *lista;
	size_t n, k;
	int64_t hasta = ee_red_ahora() + 2500;

	if (!b)
		ee_fatal("%s", error);
	n = ee_red_direcciones(mias, 8);
	for (k = 0; k < n; k++)
		printf("este equipo es %s\n", mias[k]);
	while (ee_red_ahora() < hasta) {
		ee_red_busca_atiende(b, ee_red_ahora());
		duerme(20);
	}
	n = ee_red_busca_lista(b, &lista);
	for (k = 0; k < n; k++)
		printf("%s:%d  %d de %d jugadores%s\n", lista[k].ip, lista[k].puerto, lista[k].personas,
			lista[k].sitios, lista[k].version != EE_RED_VERSION ? ", otra version" :
			lista[k].empezada ? ", empezada" : "");
	printf("%lu partidas\n", (unsigned long)n);
	ee_red_busca_cierra(b);
	return 0;
}

int main(int argc, char **argv)
{
	static mundo w;
	encargo en = { 0, 2, 5, 0, 0, AQUI, 0, 0, 0, NULL, NULL, "" };
	ee_guardado_cabecera *c = &w.opciones.partida;
	const char *modo = argc > 1 ? argv[1] : "", *archivo = NULL, *entrada = NULL;
	const char *datos = NULL, *otros = NULL;
	char ip[EE_RED_IP] = "", codigo[EE_RED_CODIGO];
	int i, k, rc;

	setvbuf(stdout, NULL, _IOLBF, 4096);
	if (strcmp(modo, "--calculo") == 0) {
		printf("%016llx\n", (unsigned long long)ee_red_calculo());
		return 0;
	}
	if (strcmp(modo, "--busca") == 0)
		return busca(argc > 2 ? argv[2] : NULL, argc > 3 ? atoi(argv[3]) : EE_RED_PUERTO_BUSCA);
	c->limite_unidades = 1200;
	c->rate_scale = 1.0f;
	c->jugadores = 2;
	c->epoca_partida = 9;
	c->exploracion = 0;
	w.azar = 1;
	for (i = 2; i < argc; i++) {
#define QUEDAN(n) (i + (n) < argc)
		if (strcmp(modo, "--entra") == 0 && i == 2) {
			if (ee_red_lee_codigo(argv[2], codigo) == 0)
				en.codigo = codigo;
			else if (ee_red_lee_direccion(argv[2], ip, &en.puerto) != 0)
				usage();
			en.ip = ip;
		} else if (strcmp(argv[i], "--mapa") == 0 && QUEDAN(1)) {
			c->origen = EE_GUARDADO_ARCHIVO;
			archivo = argv[++i];
			if (QUEDAN(1) && strncmp(argv[i + 1], "--", 2) != 0)
				entrada = argv[++i];
		} else if (strcmp(argv[i], "--aleatorio") == 0 && QUEDAN(4)) {
			c->origen = EE_GUARDADO_ALEATORIO;
			c->aleatorio.tamano = atoi(argv[i + 1]);
			c->aleatorio.bioma = atoi(argv[i + 2]);
			c->aleatorio.forma = atoi(argv[i + 3]);
			c->aleatorio.semilla = (uint32_t)strtoul(argv[i + 4], NULL, 0);
			i += 4;
		} else if (strcmp(argv[i], "--jugadores") == 0 && QUEDAN(2)) {
			c->jugadores = atoi(argv[++i]);
			i++;
			for (k = 0; k < EE_SK_TEAMS && argv[i][k]; k++)
				w.bando[k] = argv[i][k] - '0';
		} else if (strcmp(argv[i], "--assets") == 0 && QUEDAN(1)) {
			datos = argv[++i];
		} else if (strcmp(argv[i], "--also") == 0 && QUEDAN(1)) {
			otros = argv[++i];
		} else if (strcmp(argv[i], "--civs") == 0 && QUEDAN(1)) {
			w.nombres = argv[++i];
		} else if (strcmp(argv[i], "--relay") == 0 && QUEDAN(1)) {
			en.relay = argv[++i];
		} else if (strcmp(argv[i], "--ip") == 0 && QUEDAN(1)) {
			en.ip = argv[++i];
		} else if (strcmp(argv[i], "--libres") == 0) {
			w.opciones.alianzas_libres = 1;
		} else if (strcmp(argv[i], "--armas") == 0) {
			w.opciones.reglas_extra = EE_SK_REGLA_ARMAS;
		} else if (argv[i][0] == '-' && QUEDAN(1)) {
			int v = atoi(argv[i + 1]);
			const char *que = argv[i++];

			if (strcmp(que, "--personas") == 0)
				en.personas = v;
			else if (strcmp(que, "--minutos") == 0)
				en.minutos = v;
			else if (strcmp(que, "--epoca") == 0)
				c->epoca_partida = strcmp(argv[i], "mapa") == 0 ? EE_ESCENARIO_EPOCA : v - 1;
			else if (strcmp(que, "--maravillas") == 0)
				c->maravillas = v;
			else if (strcmp(que, "--maravillas-minutos") == 0)
				c->maravillas_minutos = v;
			else if (strcmp(que, "--niebla") == 0)
				c->exploracion = v;
			else if (strcmp(que, "--azar") == 0)
				w.azar = (uint32_t)v;
			else if (strcmp(que, "--puerto") == 0)
				en.puerto = v;
			else if (strcmp(que, "--busca-en") == 0)
				en.busca = v;
			else if (strcmp(que, "--ms") == 0)
				en.ms = v;
			else if (strcmp(que, "--pierde") == 0)
				en.pierde = v;
			else if (strcmp(que, "--sale") == 0)
				en.sale = v;
			else
				usage();
		} else {
			usage();
		}
	}
	if ((en.codigo != NULL) != (en.relay && !strcmp(modo, "--entra")))
		ee_fatal("por internet hacen falta --relay URL y el codigo de la sala");
	if (!datos || (c->origen == EE_GUARDADO_ARCHIVO && !archivo))
		usage();
	w.opciones.semilla = w.azar;
	abre_mundo(&w, archivo, entrada, datos, otros);
	en.anfitrion = strcmp(modo, "--anfitrion") == 0;
	if (strcmp(modo, "--check") == 0)
		rc = comprueba_todo(&w, en.minutos);
	else if (strcmp(modo, "--simula") == 0)
		rc = simula(&w, en.minutos);
	else if (en.anfitrion || strcmp(modo, "--entra") == 0)
		rc = juega(&w, &en);
	else
		usage();
	cierra_mundo(&w);
	return rc;
}
