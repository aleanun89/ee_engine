/* SPDX-License-Identifier: GPL-3.0-only */
/* Comprueba el guardado de partidas (ee/guardado.h) sin ventana: juega con ordenes al azar,
 * guarda a medias, carga y mira que las dos partidas sigan iguales en todo. */
#include "ee/economy.h"
#include "ee/ee.h"
#include "ee/escenario.h"
#include "ee/guardado.h"
#include "ee/mapgen.h"
#include "ee/scn.h"
#include "ee/skirmish.h"
#include "ee/ssa.h"
#include "ee/techtree.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define PASO 0.1f /* EE_PLAY_PASO_MS */
#define PASOS_MINUTO 600ul
#define TIPO_ESPACIO 79u
#define ORILLA 0.01f

static void usage(void)
{
	fprintf(stderr,
		"uso: ee-guardado --campos\n"
		"     ee-guardado --info PARTIDA\n"
		"     ee-guardado MODO MAPA --assets data.ssa [--also data.ssa] [opciones]\n"
		"MODO  --check           guarda en el minuto A, carga y compara hasta el B; y los danos\n"
		"      --escribe FICHERO juega hasta el minuto A y guarda\n"
		"      --sigue FICHERO   carga y juega hasta el minuto B\n"
		"      --mide            lo que ocupa y tarda, sin comprobar nada\n"
		"MAPA  --mapa archivo.ssa entrada.scn | --mapa mapa.scn |\n"
		"      --aleatorio TAMANO BIOMA FORMA SEMILLA\n"
		"      --jugadores N BANDOS TIPOS (un digito por jugador; bando 0, por libre)\n"
		"      --epoca-final N (de ahi no pasa nadie)\n"
		"      --maravillas N (con cuantas se gana) --maravillas-minutos N\n"
		"opciones: --minutos A B (10 20), --epoca N (1..15, o mapa), --unidades N, --danos N,\n"
		"          --niebla 0..3 (EE_SK_MAPA_*, 0),\n"
		"          --civs \"A,B...\" (la civilizacion de cada jugador; vacia, ninguna),\n"
		"          --libres (las alianzas se pueden cambiar),\n"
		"          --armas (regla extra: portaaviones armados),\n"
		"          --azar N (semilla de las ordenes), --salida FICHERO (con --check)\n");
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
	const char *nombres; /* de la civilizacion de cada jugador, con comas; o NULL */
	ee_guardado_cabecera cabecera; /* de donde sale todo */
	ee_guardado_entorno entorno;
	uint32_t azar;
	int unidades, niebla, libres, armas;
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
	ee_guardado_cabecera *c = &w->cabecera;
	void *d = NULL;
	size_t n = 0;

	if (c->origen == EE_GUARDADO_ALEATORIO) {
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
	abre_mapa(w, archivo, entrada);
	if (ee_ssa_open(&w->datos, datos) != 0 || ee_economy_load(&w->datos, &w->economia) != 0 ||
		ee_techtree_load(&w->datos, &w->arbol) != 0)
		ee_fatal("no se pueden leer los datos de '%s'", datos);
	if (otros) {
		if (ee_ssa_open(&w->otros, otros) != 0)
			ee_fatal("no se puede abrir '%s'", otros);
		w->hay_otros = 1;
	}
	w->cabecera.juego = ee_ssa_find(&w->datos, "models/men_citizenone_01.cem") < 0;
	w->cabecera.datos = ee_guardado_huella_datos(&w->datos);
	w->cabecera.otros_datos = ee_guardado_huella_datos(w->hay_otros ? &w->otros : NULL);
	w->cabecera.mapa_huella = ee_guardado_huella_mapa(&w->escenario);
	w->entorno.economy = &w->economia;
	w->entorno.techtree = &w->arbol;
	w->entorno.sigilo = &w->datos;
	if (ee_religion_load(&w->datos, &w->economia, &w->arbol, &w->religion) == 0)
		w->entorno.religion = &w->religion;
	if (ee_civ_load(&w->datos, &w->civs) == 0)
		w->entorno.civs = &w->civs;
	w->entorno.ancho = (float)w->terreno.width;
	w->entorno.alto = (float)w->terreno.height;
	w->entorno.relieve = relieve;
	w->entorno.relieve_datos = &w->terreno;
	w->entorno.suelo = suelo;
	w->entorno.suelo_datos = &w->terreno;
	w->entorno.datos = w->cabecera.datos;
	w->entorno.otros_datos = w->cabecera.otros_datos;
	w->entorno.mapa_huella = w->cabecera.mapa_huella;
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
		*x = azar_en(w->entorno.ancho);
		*y = azar_en(w->entorno.alto);
		if (suelo(&w->terreno, *x, *y) == cual)
			return 1;
	}
	return 0;
}

/* Fuentes, unidades y edificios del escenario, como hace ee-play. */
static void pon_escenario(const mundo *w, ee_sk_match *m, const ee_escenario_reparto *r,
		int por_equipo[EE_SK_TEAMS])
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
	if (ee_scn_get_player_objects(&w->escenario, &objetos, &n) == 0)
		for (i = 0; i < n; i++) {
			const ee_economy_object *o = ee_economy_get(&w->economia, objetos[i].object_id);
			int team = r->sitio[objetos[i].player], k;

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

/* Con la regla extra, los portaaviones empiezan armados. */
static void arma_barcos(ee_sk_match *m)
{
	size_t i;
	int k;

	for (i = 0; i < m->n_entities; i++)
		if (ee_sk_can_arm(m, (int)i))
			for (k = 0; k < EE_SK_HUECOS; k++)
				m->entities[i].arma[k] = 1 + k % (EE_SK_ARMAS - 1);
}

/* Un poco de todo para los dos equipos, para que en la partida haya de todo que guardar. */
static void pon_de_todo(const mundo *w, ee_sk_match *m)
{
	size_t (*const listas[3])(const ee_sk_match *, uint32_t *, size_t) = {
		ee_sk_roster, ee_sk_roster_air, ee_sk_roster_sea
	};
	uint32_t ids[EE_SK_ROSTER_MAX];
	int team, l, k, puestas = 0;
	size_t i, n;
	float x, y;

	for (team = 0; team < m->n_jugadores; team++) {
		n = ee_sk_roster_buildings(m, ids, EE_SK_ROSTER_MAX);
		for (i = 0; i < n; i++) {
			if (!ee_sk_available(m, team, ids[i]) || !punto_de(w,
				ids[i] == EE_SK_DOCK_ID || ids[i] == EE_SK_SHIPYARD_ID ? EE_SK_SUELO_AGUA :
				EE_SK_SUELO_TIERRA, &x, &y))
				continue;
			/* dos puertos, para el comercio */
			for (k = 0; k < (ids[i] == EE_SK_DOCK_ID ? 3 : 1); k++)
				if (ee_sk_find_site(m, ids[i], 0, 40, &x, &y) == 0) {
					(void)ee_sk_spawn(m, ids[i], team, x, y);
					(void)punto_de(w, ids[i] == EE_SK_DOCK_ID ? EE_SK_SUELO_AGUA :
						EE_SK_SUELO_TIERRA, &x, &y);
				}
		}
		for (l = 0; l < 3; l++) {
			n = listas[l](m, ids, EE_SK_ROSTER_MAX);
			for (i = 0; i < n; i++)
				for (k = 0; k < 2 && ee_sk_available(m, team, ids[i]); k++)
					if (punto_de(w, l == 2 ? EE_SK_SUELO_AGUA : EE_SK_SUELO_TIERRA, &x, &y))
						(void)ee_sk_spawn(m, ids[i], team, x, y);
		}
	}
	n = ee_sk_roster(m, ids, EE_SK_ROSTER_MAX);
	for (k = 0; w->unidades && k < 100 * w->unidades && puestas < w->unidades; k++) {
		uint32_t id = ids[azar((int)n)];

		if (ee_sk_available(m, k % m->n_jugadores, id) && punto_de(w, EE_SK_SUELO_TIERRA, &x, &y))
			puestas += ee_sk_spawn(m, id, k % m->n_jugadores, x, y) >= 0;
	}
}

static void pon_civs(const mundo *w, ee_sk_match *m)
{
	const char *p = w->nombres;
	int team;

	if (w->entorno.civs)
		(void)ee_sk_set_civs(m, w->entorno.civs);
	for (team = 0; p && team < m->n_jugadores; team++) {
		char nombre[EE_CIV_NOMBRE_MAX + 1];
		size_t n = strcspn(p, ","), k = n < sizeof nombre ? n : sizeof nombre - 1;
		const ee_civ *c;

		memcpy(nombre, p, k);
		nombre[k] = 0;
		c = n && w->entorno.civs ? ee_civ_buscar(w->entorno.civs, nombre) : NULL;
		if (n && (!c || ee_sk_set_civ(m, team, c) != 0))
			ee_fatal("no hay civilizacion '%s'", nombre);
		p = p[n] ? p + n + 1 : NULL;
	}
}

static void empieza(mundo *w, ee_sk_match *m)
{
	int por_equipo[EE_SK_TEAMS] = { 0 }, team;
	ee_escenario_reparto r;

	if (ee_escenario_reparte(&w->escenario, EE_SK_TEAMS, &r) == 0) {
		w->cabecera.jugadores = r.n;
		w->cabecera.bando[0] = EE_ESCENARIO_BANDOS;
		ee_escenario_epocas(&w->escenario, &w->arbol, &w->economia, &r);
	}
	azar_estado = w->azar;
	ee_sk_init(m, &w->economia, w->entorno.ancho, w->entorno.alto, w->cabecera.rate_scale);
	m->unit_limit = w->cabecera.limite_unidades;
	m->epoca_tope = (unsigned)w->cabecera.epoca_final;
	m->maravillas_meta = w->cabecera.maravillas;
	m->maravillas_minutos = w->cabecera.maravillas_minutos;
	m->reglas_extra = w->armas ? EE_SK_REGLA_ARMAS : 0u;
	m->relieve = relieve;
	m->relieve_datos = &w->terreno;
	ee_sk_set_ground(m, suelo, &w->terreno);
	(void)ee_sk_set_stealth(m, &w->datos);
	if (w->entorno.religion)
		(void)ee_sk_set_religion(m, w->entorno.religion);
	if (w->cabecera.jugadores > 2 && ee_sk_set_players(m, w->cabecera.jugadores,
		w->cabecera.bando, w->cabecera.aleatorio.semilla) != 0)
		ee_fatal("no se admiten tantos jugadores");
	if (r.n > 2) {
		ee_escenario_alianzas(&r, &m->alianzas);
		ee_sk_relaciones(m);
	}
	ee_sk_set_diplomacy(m, w->libres);
	for (team = 0; team < m->n_jugadores; team++)
		m->ia[team].caracter = ee_caracter_elige(w->cabecera.tipo[team],
			w->cabecera.aleatorio.semilla, team);
	ee_sk_set_techtree(m, &w->arbol);
	pon_civs(w, m);
	(void)ee_variante_carga(&w->datos, EE_VARIANTE_NORMAL, &m->variante);
	for (team = 0; team < m->n_jugadores; team++)
		m->epoch[team] = ee_escenario_epoca(&r, team, (unsigned)w->cabecera.epoca_partida,
			m->epoca_tope);
	pon_escenario(w, m, &r, por_equipo);
	for (team = 0; team < m->n_jugadores; team++)
		if (!por_equipo[team])
			ee_sk_start_team(m, team);
	ee_sk_reset(m);
	pon_de_todo(w, m);
	arma_barcos(m);
	ee_sk_set_fog(m, w->niebla);
}

/* ---------------------------------------------------------------- ordenes */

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

/* Alguna entidad que cumpla lo que se pide, o -1. */
enum { UN_ENEMIGO, UN_EDIFICIO, UNA_OBRA, UN_TRANSPORTE, UN_PUERTO, UNA_PUERTA, UNA_MURALLA,
	UN_AMIGO };

static int busca_una(const ee_sk_match *m, int team, int que)
{
	size_t i, de = m->n_entities ? (size_t)azar((int)m->n_entities) : 0;

	for (i = 0; i < m->n_entities; i++) {
		int k = (int)((de + i) % m->n_entities);
		const ee_sk_entity *e = &m->entities[k];

		if (e->alive && (e->team == team) == (que != UN_ENEMIGO) && (que == UN_ENEMIGO ||
			(que == UN_EDIFICIO && e->building) || (que == UN_AMIGO && !e->building) || (que == UNA_OBRA && e->under_construction) ||
			(que == UN_TRANSPORTE && ee_sk_transport_slots(m, e) > 0) ||
			(que == UN_PUERTO && e->type_id == EE_SK_DOCK_ID) ||
			(que == UNA_PUERTA && e->grupo) || (que == UNA_MURALLA && e->muro == EE_SK_MURALLA)))
			return k;
	}
	return -1;
}

/* Los que pueden hacer algo concreto, para que las ordenes raras tambien salgan. */
static size_t elige_que(const ee_sk_match *m, int team, int *sel, size_t max, int que)
{
	size_t i, n = 0;

	for (i = 0; i < m->n_entities && n < max; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (e->alive && e->team == team && !ee_sk_aboard(e) && (que == 0 ? ee_sk_is_builder(m, e) :
			que == 4 ? ee_sk_is_priest(m, e->type_id) : que == 5 ? ee_sk_casts(m, e->type_id) != 0 :
			que == 6 ? e->type_id == EE_SK_FURIA_ID :
			que == 1 ? ee_sk_is_merchant(e) : que == 2 ? ee_sk_transport_slots(m, e) > 0 :
			!e->building && !e->aire && !ee_sk_is_ship(m, e) && azar(3) == 0))
			sel[n++] = (int)i;
	}
	return n;
}

/* Que la partida no se acabe antes de tiempo: las capitales no caen y llega gente nueva. */
static void sostiene(const mundo *w, ee_sk_match *m)
{
	size_t (*const listas[4])(const ee_sk_match *, uint32_t *, size_t) = {
		ee_sk_roster, ee_sk_roster_sea, ee_sk_roster, ee_sk_roster_air
	};
	static const uint32_t robots[5] = {
		EE_SK_APOLO_ID, EE_SK_HADES_ID, EE_SK_TEMPESTAD_ID, EE_SK_POSEIDON_ID, EE_SK_FURIA_ID
	};
	uint32_t ids[EE_SK_ROSTER_MAX];
	int team, k;
	float x, y;

	for (team = 0; team < m->n_jugadores; team++) {
		if (m->capital[team] >= 0)
			m->entities[m->capital[team]].hp = m->entities[m->capital[team]].max_hp;
		if (m->ticks % PASOS_MINUTO != 1)
			continue;
		for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++)
			m->stock[team][k] += team ? 500.0f : 2000.0f;
		for (k = 0; k < 4 && m->religion; k++)
			if (punto_de(w, EE_SK_SUELO_TIERRA, &x, &y))
				(void)ee_sk_spawn(m, k % 2 ? EE_PROFETA_ID : EE_SACERDOTE_ID, team, x, y);
		for (k = 0; k < 10 && m->religion && ee_sk_available(m, team, EE_SK_HADES_ID); k++)
			if (punto_de(w, EE_SK_SUELO_TIERRA, &x, &y))
				(void)ee_sk_spawn(m, robots[k % 5], team, x, y);
		for (k = 0; k < (int)m->n_entities; k++)
			if (m->entities[k].alive && m->entities[k].team == team)
				m->entities[k].poder = ee_sk_power_max(m, m->entities[k].type_id);
		for (k = 0; k < 80 && ee_sk_population(m, team) < 60; k++) {
			size_t n = listas[k % 4](m, ids, EE_SK_ROSTER_MAX);
			uint32_t id = k % 8 == 0 ? EE_SK_CITIZEN_ID : n ? ids[azar((int)n)] : 0u;

			if (ee_sk_available(m, team, id) &&
				punto_de(w, k % 4 == 1 ? EE_SK_SUELO_AGUA : EE_SK_SUELO_TIERRA, &x, &y))
				(void)ee_sk_spawn(m, id, team, x, y);
		}
	}
}

/* Una orden cualquiera del equipo 0. Solo depende de la partida y de su numero de paso: la
 * que no se ha parado y la cargada reciben las mismas. */
static void ordena(const mundo *w, ee_sk_match *m)
{
	uint32_t ids[EE_SK_ROSTER_MAX];
	int sel[24], team = 0, k;
	size_t n, cuantos;
	float x, y, x2, y2, devuelto[7] = { 0 };

	azar_estado = (w->azar ^ (uint32_t)m->ticks) * 2654435761u;
	sostiene(w, m);
	if (azar(6))
		return;
	n = elige(m, team, sel, 24);
	(void)punto_de(w, azar(4) ? EE_SK_SUELO_TIERRA : EE_SK_SUELO_AGUA, &x, &y);
	if (n && azar(2)) { /* cerca de alguien */
		x = m->entities[sel[0]].x + azar_en(16.0f) - 8.0f;
		y = m->entities[sel[0]].y + azar_en(16.0f) - 8.0f;
		x = x < 0.0f ? 0.0f : x > m->width ? m->width : x;
		y = y < 0.0f ? 0.0f : y > m->height ? m->height : y;
	}
	x2 = x + azar_en(24.0f) - 12.0f;
	y2 = y + azar_en(24.0f) - 12.0f;
	if (w->libres && azar(8) == 0) {
		k = azar(m->n_jugadores);
		switch (azar(4)) {
		case 0: (void)ee_sk_propose(m, team, k, 1 + azar(2), NULL); break;
		case 1: (void)ee_sk_break(m, team, k); break;
		case 2: (void)ee_sk_answer(m, team, k, azar(3)); break;
		default:
			(void)ee_sk_send(m, team, k, EE_RESOURCE_FOOD + azar(5), 100 * (1 + azar(5)));
			break;
		}
		return;
	}
	switch (azar(m->religion ? 40 : 34)) {
	case 34:
	case 35:
	case 36: { /* los sacerdotes, a por alguien cercano a donde esten */
		int victima = busca_una(m, team, UN_ENEMIGO);

		n = elige_que(m, team, sel, 24, 4);
		(void)ee_sk_order_convert(m, team, sel, n, victima);
		break;
	}
	case 37:
	case 38:
	case 39:
		if (!azar(6)) {
			n = elige_que(m, team, sel, 24, 6);
			(void)ee_sk_order_blow_up(m, team, sel, n > 1 ? 1 : n);
			break;
		}
		n = elige_que(m, team, sel, 24, 5);
		k = azar(EE_CAL_TIPOS);
		if (n && azar(3)) {
			x = m->entities[sel[0]].x + azar_en(8.0f) - 4.0f;
			y = m->entities[sel[0]].y + azar_en(8.0f) - 4.0f;
		}
		(void)ee_sk_order_calamity(m, team, sel, n, k, busca_una(m, team,
			k == EE_CAL_ESCUDO ? UN_AMIGO : azar(2) ? UN_ENEMIGO : UN_EDIFICIO), x, y);
		break;
	case 29:
		for (n = 0, k = 0; (size_t)k < m->n_entities && n < 24; k++)
			if (m->entities[k].team == team)
				if (m->entities[k].alive && ee_sk_is_launcher(m, &m->entities[k], NULL))
					sel[n++] = k;
		(void)ee_sk_order_missile(m, team, sel, n, x, y, NULL);
		break;
	case 0: ee_sk_order_move(m, team, sel, n, x, y); break;
	case 1: ee_sk_order_attack_move(m, team, sel, n, x, y); break;
	case 2: ee_sk_order_patrol(m, team, sel, n, x, y); break;
	case 3:
	case 4:
		n = elige_que(m, team, sel, 6, 0);
		if (m->n_sources)
			ee_sk_order_gather(m, team, sel, n, azar((int)m->n_sources));
		break;
	case 5:
		(void)ee_sk_order_rally(m, team, sel, n, x, y,
			m->n_sources && azar(2) ? azar((int)m->n_sources) : -1, azar(5) == 0);
		break;
	case 6: ee_sk_order_attack(m, team, sel, n, busca_una(m, team, UN_ENEMIGO)); break;
	case 7:
		n = elige_que(m, team, sel, 2, 0);
		(void)ee_sk_order_populate(m, team, sel, n, busca_una(m, team, UN_EDIFICIO));
		break;
	case 8: (void)ee_sk_order_land(m, team, sel, n, -1); break;
	case 9:
	case 10:
	case 11:
		n = elige_que(m, team, sel, 5, 0);
		cuantos = ee_sk_roster_buildings(m, ids, EE_SK_ROSTER_MAX);
		k = cuantos ? (int)ids[azar((int)cuantos)] : 0;
		if (azar(4) == 0)
			k = EE_SK_FARM_ID;
		if (k == (int)EE_SK_FARM_ID ? ee_sk_farm_site(m, team, &x, &y) :
			ee_sk_find_site(m, (uint32_t)k, 0, 20, &x, &y) == 0)
			(void)ee_sk_order_build(m, team, sel, n, (uint32_t)k, x, y);
		break;
	case 12:
		n = elige_que(m, team, sel, 5, 0);
		(void)ee_sk_order_work(m, team, sel, n, busca_una(m, team, UNA_OBRA));
		break;
	case 13:
		n = elige_que(m, team, sel, 3, 0);
		(void)ee_sk_order_repair(m, team, sel, n, busca_una(m, team, UN_EDIFICIO));
		break;
	case 14:
		n = elige_que(m, team, sel, 4, 0);
		if (azar(5) == 0)
			(void)ee_sk_order_wall(m, team, sel, n, x, y, x2, y2);
		break;
	case 15:
		k = busca_una(m, team, UNA_MURALLA);
		n = elige_que(m, team, sel, 4, 0);
		if (k >= 0)
			(void)ee_sk_order_gate(m, team, sel, n, m->entities[k].x, m->entities[k].y);
		break;
	case 16: (void)ee_sk_lock_gate(m, team, busca_una(m, team, UNA_PUERTA), azar(2)); break;
	case 17:
	case 18:
	case 19:
		cuantos = azar(3) ? ee_sk_roster(m, ids, EE_SK_ROSTER_MAX) :
			azar(2) ? ee_sk_roster_air(m, ids, EE_SK_ROSTER_MAX) :
			ee_sk_roster_sea(m, ids, EE_SK_ROSTER_MAX);
		for (k = 0; cuantos && k < 5; k++)
			(void)ee_sk_queue(m, team, ids[azar((int)cuantos)]);
		break;
	case 20:
		cuantos = ee_sk_research_offers(m, ids, EE_SK_ROSTER_MAX);
		for (k = 0; cuantos && k < 20; k++)
			if (ee_sk_queue_research(m, team, ids[azar((int)cuantos)]) == 0)
				break;
		break;
	case 21: (void)ee_sk_advance_epoch(m, team); break;
	case 22:
		switch (azar(4)) {
		case 0:
			if (m->n_colas)
				(void)ee_sk_cancel_training(m, team, m->colas[azar((int)m->n_colas)].edificio, 0,
					devuelto);
			break;
		case 1: (void)ee_sk_cancel_research(m, team, 0, devuelto); break;
		case 2: (void)ee_sk_cancel_work(m, team, busca_una(m, team, UNA_OBRA), devuelto); break;
		default: (void)ee_sk_cancel_epoch(m, team, devuelto); break;
		}
		break;
	case 23:
	case 24:
		n = elige_que(m, team, sel, 6, 3);
		(void)ee_sk_order_board(m, team, sel, n, busca_una(m, team, UN_TRANSPORTE));
		break;
	case 25:
		n = elige_que(m, team, sel, 3, 2);
		(void)ee_sk_order_unload(m, team, sel, n, azar(2), x, y);
		break;
	case 26:
	case 27:
		n = elige_que(m, team, sel, 5, 1);
		(void)ee_sk_order_trade(m, team, sel, n, busca_una(m, team, UN_PUERTO), NULL);
		break;
	case 28:
		n = elige_que(m, team, sel, 5, 1);
		(void)ee_sk_order_trade_resource(m, team, sel, n, (uint32_t)(2 + azar(5)));
		break;
	case 30:
	case 31:
	case 32: /* mejora algo de la primera que se deje; o cancela lo que este en marcha */
		k = azar(EE_MEJORA_CUANTAS);
		for (cuantos = 0; cuantos < n; cuantos++) {
			uint32_t tipo = m->entities[sel[cuantos]].type_id;

			if (azar(8) ? ee_sk_upgrade(m, team, tipo, k) == EE_SK_MEJORA_OK :
				ee_sk_cancel_upgrade(m, team, tipo, devuelto) == 0)
				break;
		}
		break;
	default: /* lo que hace la interfaz con la seleccion */
		for (cuantos = 0; cuantos < n; cuantos++) {
			m->entities[sel[cuantos]].selected = azar(2);
			m->entities[sel[cuantos]].grupos ^= 1u << azar(10);
		}
	}
}

static void juega_hasta(const mundo *w, ee_sk_match *m, unsigned long paso)
{
	while (m->ticks < paso) {
		ordena(w, m);
		ee_sk_update(m, PASO);
	}
}

/* Lo que hay en la partida al guardar: si algo esta a cero, no se ha probado. */
static void cuenta_lo_que_hay(const ee_sk_match *m)
{
	unsigned vivos = 0, obras = 0, abordo = 0, comercio = 0, aviones = 0, reunion = 0, muros = 0;
	unsigned puertas = 0, recolectan = 0, marchas = 0, granjas = 0, cola = 0, estudio = 0, rutas = 0;
	unsigned bonos = 0, recuerdos = 0, puntos = 0, mejoran = 0;
	size_t i;
	int t;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive)
			continue;
		vivos++;
		obras += e->under_construction != 0;
		abordo += ee_sk_aboard(e) != 0;
		comercio += e->state == EE_SK_TRADE;
		aviones += ee_sk_on_deck(m, e) != 0;
		reunion += e->reunion != 0;
		muros += e->muro == EE_SK_MURALLA;
		puertas += e->muro == EE_SK_PUERTA;
		recolectan += e->state == EE_SK_GATHER;
		marchas += e->modo != EE_SK_MODO_DERECHO;
		rutas += e->ruta_vale == 1;
	}
	for (i = 0; i < m->granjas.n; i++)
		granjas += m->granjas.lazos[i].granja >= 0;
	for (i = 0; i < m->researched_n * EE_SK_TEAMS; i++)
		bonos += m->researched[i] & 1u;
	for (i = 0; i < m->n_colas; i++)
		cola += (unsigned)m->colas[i].n;
	for (i = 0; i < m->mejoras.n; i++) {
		puntos += (unsigned)ee_mejoras_puntos(&m->mejoras.lista[i]);
		mejoran += m->mejoras.lista[i].en_marcha != 0;
	}
	for (t = 0; t < m->n_jugadores; t++)
		estudio += (unsigned)m->research_len[t] + (unsigned)m->avance[t].en_curso;
	for (i = 0; ee_sk_memories(m) && i < ee_sk_memories(m)->n; i++)
		recuerdos += ee_sk_memories(m)->lista[i].quien != 0;
	printf("  niebla %d: %u recuerdos, %lu misiles en el aire\n", ee_sk_fog(m), recuerdos,
		(unsigned long)m->misiles.n);
	printf("  mejoras: %u puntos en %lu familias, %u en marcha\n", puntos,
		(unsigned long)m->mejoras.n, mejoran);
	if (m->religion) {
		unsigned convertidos, religiosos = 0, escudos = 0, pulsos = 0, ausentes = 0, ocultos = 0;

		(void)ee_sk_conversions(m, &convertidos);
		for (i = 0; i < m->n_entities; i++)
			religiosos += m->entities[i].alive && ee_sk_power_max(m, m->entities[i].type_id) > 0.0f;
		printf("  religion: %u religiosos, %u conversiones, %u calamidades lanzadas, %d activas, "
			"%lu enfermos\n", religiosos, convertidos, (unsigned)ee_sk_calamities(m)->numero,
			ee_sk_calamities(m)->n_activas, (unsigned long)ee_sk_calamities(m)->enfermos);
		for (i = 0; i < m->n_entities; i++) {
			const ee_sk_entity *e = &m->entities[i];

			escudos += e->alive && e->escudo > 0.0f;
			pulsos += e->alive && e->pulso > 0.0f;
			ausentes += e->alive && e->ausente > 0.0f;
			ocultos += e->alive && e->camuflado > 0.0f;
		}
		printf("  robots: %u con escudo, %u ionizados, %u en otro tiempo, %u camuflados\n", escudos,
			pulsos, ausentes, ocultos);
	}
	if (!m->alianzas.fijas) {
		unsigned pactos = 0, rotas = 0;
		int k;

		for (t = 0; t < m->n_jugadores; t++) {
			rotas += (unsigned)m->alianzas.rotas[t];
			for (k = 0; k < t; k++)
				pactos += (unsigned)ee_sk_aliados(m, t, k);
		}
		printf("  diplomacia: %u alianzas y %u rotas\n", pactos, rotas);
	}
	for (t = 0; t < m->n_jugadores; t++)
		if (ee_sk_civ(m, t))
			printf("  jugador %d: %s, %u esclavos\n", t, ee_sk_civ(m, t)->nombre,
				ee_sk_civ_slaves(m, t));
	printf("  hay: %u vivos, %lu fuentes, %u obras, %u a bordo, %u mercantes en ruta, "
		"%u aviones en cubierta, %u reuniones, %u murallas, %u puertas, %u recolectan, "
		"%u marchas, %u con camino a medias, %u granjas, %u en cola, %u investigando, "
		"%u tecnologias, resultado %d\n", vivos, (unsigned long)m->n_sources, obras, abordo, comercio, aviones,
		reunion, muros, puertas, recolectan, marchas, rutas, granjas, cola, estudio, bonos,
		m->result);
}

/* ----------------------------------------------------------- comprobaciones */

static const ee_guardado_vista vista_de_prueba = { 12.5f, 20.25f, 18.0f, 70 };

static void guarda(const mundo *w, const ee_sk_match *m, ee_guardado_bufer *b)
{
	char error[256];

	if (ee_guardado_escribe(m, &w->cabecera, &vista_de_prueba, b, error, sizeof error) != 0)
		ee_fatal("no se puede guardar en el paso %lu: %s", m->ticks, error);
}

static void carga(const mundo *w, const ee_guardado_bufer *b, ee_sk_match *m)
{
	ee_guardado_cabecera c;
	ee_guardado_vista v;
	char error[256];

	if (ee_guardado_lee(b->datos, b->n, &w->entorno, m, &c, &v, error, sizeof error) != 0)
		ee_fatal("no se puede cargar: %s", error);
	if (v.centro_x != vista_de_prueba.centro_x || v.centro_y != vista_de_prueba.centro_y ||
		v.distancia != vista_de_prueba.distancia || v.resto_ms != vista_de_prueba.resto_ms ||
		strcmp(c.nombre, w->cabecera.nombre) || strcmp(c.mapa, w->cabecera.mapa) ||
		strcmp(c.archivo, w->cabecera.archivo) || strcmp(c.entrada, w->cabecera.entrada) ||
		c.fecha != w->cabecera.fecha || c.hora != m->time || c.exploracion != w->niebla || c.epoca != (int)m->epoch[0] ||
		memcmp(&c.aleatorio, &w->cabecera.aleatorio, sizeof c.aleatorio) ||
		c.rate_scale != w->cabecera.rate_scale ||
		c.limite_unidades != w->cabecera.limite_unidades ||
		c.epoca_partida != w->cabecera.epoca_partida)
		ee_fatal("la cabecera o la camara no vuelven como se guardaron");
}

/* Las dos partidas enteras, byte a byte. */
static void compara(const mundo *w, const ee_sk_match *a, const ee_sk_match *b, const char *que)
{
	ee_guardado_bufer x = { 0 }, y = { 0 };
	char texto[256];

	guarda(w, a, &x);
	guarda(w, b, &y);
	if (ee_guardado_diferencia(&x, &y, texto, sizeof texto) != 0)
		ee_fatal("%s: se separan en el paso %lu o antes: %s", que, a->ticks, texto);
	if (ee_guardado_huella(a) != ee_guardado_huella(b))
		ee_fatal("%s: la huella no coincide", que);
	ee_guardado_libera(&x);
	ee_guardado_libera(&y);
}

static void pon_u64(unsigned char *d, uint64_t v)
{
	int i;

	for (i = 0; i < 8; i++)
		d[i] = (unsigned char)(v >> 8 * i);
}

/* La huella del fichero tal como la describe docs/GUARDADO.md, para los que llegan danados
 * pero con la huella rehecha. */
static uint64_t junta(uint64_t h, uint64_t v)
{
	h = (h ^ v) * UINT64_C(0x9e3779b97f4a7c15);
	return h ^ h >> 29;
}

static void rehace_huella(unsigned char *d, size_t n)
{
	uint64_t h = junta(1, n - 32), resto = 0;
	size_t i;

	for (i = 32; i + 8 <= n; i += 8)
		h = junta(h, (uint64_t)ee_u32(d + i) | (uint64_t)ee_u32(d + i + 4) << 32);
	for (; i < n; i++)
		resto = resto << 8 | d[i];
	pon_u64(d + 24, junta(h, resto));
}

/* Ficheros cortados y con bytes cambiados. Los que se dejan cargar tienen que poder jugarse
 * un rato sin salirse de la memoria: eso lo miran ASan y UBSan. */
static void prueba_danos(const mundo *w, ee_sk_match *en_curso, const ee_guardado_bufer *b, int veces)
{
	static const uint32_t raros[] = { 0u, 1u, 2u, 7u, 0xffffffffu, 0xfffffffeu, 0x7fffffffu,
		0x80000000u, 0x7fc00000u, 0x7f800000u, 0xff800000u, 0x4e6e6b28u, 0xce6e6b28u, 16384u,
		65536u };
	ee_guardado_entorno otro;
	unsigned char *d;
	uint64_t antes = ee_guardado_huella(en_curso);
	size_t secciones[64], n_secciones = 0, i;
	int k, cargan = 0, no = 0, pasos;
	char error[256];
	ee_sk_match m;
	uint32_t mio;

	azar_estado = 77u;
	/* otros datos u otro mapa */
	for (k = 0; k < 4; k++) {
		otro = w->entorno;
		*(k == 0 ? &otro.datos : k == 1 ? &otro.otros_datos : &otro.mapa_huella) ^= k < 3;
		otro.ancho += k == 3 ? 1.0f : 0.0f;
		if (ee_guardado_lee(b->datos, b->n, &otro, &m, NULL, NULL, error, sizeof error) == 0)
			ee_fatal("se carga con otros datos o en otro mapa");
	}
	/* cada corte va en un bloque de su tamano justo, para que ASan vea lo que se lea de mas */
	for (i = 0; i < b->n; i += i < 3000 ? 1 : 1 + b->n / 400) {
		ee_guardado_cabecera c;

		d = (unsigned char *)ee_malloc(i);
		memcpy(d, b->datos, i);
		(void)ee_guardado_lee_cabecera(d, i, &c, error, sizeof error);
		if (ee_guardado_lee(d, i, &w->entorno, &m, NULL, NULL, error, sizeof error) == 0)
			ee_fatal("se carga cortada en el byte %lu", (unsigned long)i);
		if (i >= 32) { /* cortada, pero diciendo que esta entera */
			pon_u64(d + 16, i);
			rehace_huella(d, i);
			if (ee_guardado_lee(d, i, &w->entorno, &m, NULL, NULL, error, sizeof error) == 0)
				ee_fatal("se carga cortada en el byte %lu con la huella rehecha", (unsigned long)i);
		}
		free(d);
	}
	d = (unsigned char *)ee_malloc(b->n);
	memcpy(d, b->datos, b->n);
	for (k = 0; k < 300; k++) {
		size_t donde = (size_t)(((uint64_t)(uint32_t)azar(1 << 20) * b->n) >> 20);

		d[donde] ^= (unsigned char)(1 << azar(8));
		if (ee_guardado_lee(d, b->n, &w->entorno, &m, NULL, NULL, error, sizeof error) == 0)
			ee_fatal("se carga con el byte %lu cambiado", (unsigned long)donde);
		d[donde] = b->datos[donde];
	}
	for (i = 32; i + 20 <= b->n && n_secciones < 64; i += 20 + (size_t)ee_u32(b->datos + i + 12))
		secciones[n_secciones++] = i;
	for (k = 0; k < veces; k++) {
		size_t s = secciones[azar((int)n_secciones)], largo = ee_u32(b->datos + s + 12) + 20u;
		int cambios = 1 + azar(3);

		memcpy(d, b->datos, b->n);
		while (cambios-- > 0) {
			/* las cabeceras y los primeros registros, mas a menudo que el resto */
			size_t tope = azar(2) && largo > 4000 ? 4000 : largo;
			size_t donde = s + (size_t)azar((int)(tope / 4)) * 4u;
			uint32_t v = azar(2) ? raros[azar((int)(sizeof raros / sizeof raros[0]))] :
				ee_u32(d + donde) + (uint32_t)azar(9) - 4u;

			if (donde + 4 > b->n)
				continue;
			if (azar(4) == 0) {
				d[donde + (size_t)azar(4)] = (unsigned char)azar(256);
				continue;
			}
			d[donde] = (unsigned char)v;
			d[donde + 1] = (unsigned char)(v >> 8);
			d[donde + 2] = (unsigned char)(v >> 16);
			d[donde + 3] = (unsigned char)(v >> 24);
		}
		rehace_huella(d, b->n);
		if (ee_guardado_lee(d, b->n, &w->entorno, &m, NULL, NULL, error, sizeof error) != 0) {
			no++;
			continue;
		}
		cargan++;
		mio = azar_estado; /* ordena() pone el suyo */
		for (pasos = 0; pasos < 30; pasos++) {
			ordena(w, &m);
			ee_sk_update(&m, PASO);
		}
		ee_sk_free(&m);
		azar_estado = mio;
	}
	free(d);
	if (ee_guardado_huella(en_curso) != antes)
		ee_fatal("una carga fallida ha tocado la partida en curso");
	if (veces)
		printf("  danos: cortes y bytes cambiados, rechazados; %d con la huella rehecha: %d "
			"rechazados y %d jugados\n", veces, no, cargan);
}

static void comprueba(mundo *w, unsigned long a, unsigned long b, int danos, const char *salida)
{
	ee_guardado_bufer x = { 0 }, y = { 0 };
	ee_sk_match una, otra, eslabon;
	unsigned long paso;
	unsigned cargas = 0;
	char error[256];

	empieza(w, &una);
	/* recien empezada, sin haber dado un paso */
	guarda(w, &una, &x);
	carga(w, &x, &otra);
	juega_hasta(w, &una, 50);
	juega_hasta(w, &otra, 50);
	compara(w, &una, &otra, "guardada al empezar");
	ee_sk_free(&otra);

	juega_hasta(w, &una, a);
	guarda(w, &una, &x);
	guarda(w, &una, &y);
	if (x.n != y.n || memcmp(x.datos, y.datos, x.n))
		ee_fatal("guardar dos veces lo mismo no da los mismos bytes");
	printf("minuto %.1f: %lu bytes, huella %08lx%08lx\n", (double)a / PASOS_MINUTO,
		(unsigned long)x.n, (unsigned long)(ee_guardado_huella(&una) >> 32),
		(unsigned long)(ee_guardado_huella(&una) & 0xffffffffu));
	cuenta_lo_que_hay(&una);
	if (salida && (ee_guardado_a_fichero(salida, &x, error, sizeof error) != 0 ||
		ee_guardado_a_fichero(salida, &x, error, sizeof error) != 0 ||
		ee_guardado_de_fichero(salida, &y, error, sizeof error) != 0 ||
		ee_guardado_cabecera_de_fichero(salida, &w->cabecera, error, sizeof error) != 0))
		ee_fatal("%s", error);
	if (x.n != y.n || memcmp(x.datos, y.datos, x.n))
		ee_fatal("el fichero no trae lo que se escribio");
	carga(w, &y, &otra);
	compara(w, &una, &otra, "recien cargada");
	prueba_danos(w, &una, &x, danos);

	/* la tercera se guarda y se carga a cada poco, tambien entre una orden y su paso */
	carga(w, &y, &eslabon);
	for (paso = a; paso < b;) {
		unsigned long hasta = paso + PASOS_MINUTO / 2 < b ? paso + PASOS_MINUTO / 2 : b;

		juega_hasta(w, &una, hasta);
		juega_hasta(w, &otra, hasta);
		while (eslabon.ticks < hasta) {
			ordena(w, &eslabon);
			if (eslabon.ticks % 37 == 5) {
				ee_sk_match nueva;

				guarda(w, &eslabon, &y);
				carga(w, &y, &nueva);
				ee_sk_free(&eslabon);
				eslabon = nueva;
				cargas++;
			}
			ee_sk_update(&eslabon, PASO);
		}
		compara(w, &una, &otra, "cargada una vez");
		compara(w, &una, &eslabon, "cargada muchas veces");
		paso = hasta;
	}
	printf("minuto %.1f: huella %08lx%08lx sin parar, cargada una vez y cargada %u veces\n",
		(double)b / PASOS_MINUTO, (unsigned long)(ee_guardado_huella(&una) >> 32),
		(unsigned long)(ee_guardado_huella(&una) & 0xffffffffu), cargas);
	cuenta_lo_que_hay(&una);
	ee_sk_free(&una);
	ee_sk_free(&otra);
	ee_sk_free(&eslabon);
	ee_guardado_libera(&x);
	ee_guardado_libera(&y);
}

static double ms_desde(clock_t t)
{
	return 1000.0 * (double)(clock() - t) / CLOCKS_PER_SEC;
}

static void mide(mundo *w, unsigned long a, const char *salida)
{
	ee_guardado_bufer b = { 0 };
	double escribir = 0.0, leer = 0.0, disco = 0.0;
	ee_sk_match m, otra;
	char error[256];
	size_t i, vivos = 0;
	int k;

	empieza(w, &m);
	juega_hasta(w, &m, a ? a : 1);
	for (i = 0; i < m.n_entities; i++)
		vivos += m.entities[i].alive && !m.entities[i].building;
	for (k = 0; k < 5; k++) {
		clock_t t = clock();

		guarda(w, &m, &b);
		escribir += ms_desde(t) / 5.0;
		t = clock();
		carga(w, &b, &otra);
		leer += ms_desde(t) / 5.0;
		ee_sk_free(&otra);
		if (salida) {
			t = clock();
			if (ee_guardado_a_fichero(salida, &b, error, sizeof error) != 0)
				ee_fatal("%s", error);
			disco += ms_desde(t) / 5.0;
		}
	}
	printf("mapa de %.0f x %.0f, %lu unidades vivas, %lu entidades, %lu fuentes: %lu bytes; "
		"guardar %.1f ms, cargar %.1f ms, fichero %.1f ms de procesador\n", (double)m.width,
		(double)m.height, (unsigned long)vivos, (unsigned long)m.n_entities,
		(unsigned long)m.n_sources, (unsigned long)b.n, escribir, leer, disco);
	ee_sk_free(&m);
	ee_guardado_libera(&b);
}

static void informa(const char *ruta)
{
	ee_guardado_cabecera c;
	char error[256];

	if (ee_guardado_cabecera_de_fichero(ruta, &c, error, sizeof error) != 0)
		ee_fatal("%s", error);
	printf("%s\n  fecha %ld (UTC, desde 1970), minuto %.1f, epoca %d, resultado %d\n", c.nombre,
		(long)c.fecha, (double)c.hora / 60.0, c.epoca + 1, c.resultado);
	if (c.origen == EE_GUARDADO_ALEATORIO)
		printf("  mapa aleatorio: semilla %u, tamano %d, bioma %d, forma %d\n",
			(unsigned)c.aleatorio.semilla, c.aleatorio.tamano, c.aleatorio.bioma, c.aleatorio.forma);
	else
		printf("  mapa %s: %s %s\n", c.mapa, c.archivo, c.entrada);
	printf("  juego %s, epoca inicial %d, limite %d, ritmo %g\n",
		c.juego ? "The Art of Conquest" : "base", c.epoca_partida + 1, c.limite_unidades,
		(double)c.rate_scale);
}

static long numero(const char *texto, long menor, long mayor)
{
	char *fin;
	long v = strtol(texto, &fin, 10);

	if (!*texto || *fin || v < menor || v > mayor)
		ee_fatal("numero no valido: %s", texto);
	return v;
}

int main(int argc, char **argv)
{
	static mundo w;
	const char *modo = argc > 1 ? argv[1] : "", *fichero = NULL, *archivo = NULL, *entrada = NULL;
	const char *datos = NULL, *otros = NULL;
	unsigned long a = 10, b = 20;
	ee_guardado_bufer x = { 0 };
	int i = 2, danos = 0, hay_mapa = 0;
	char error[256];
	ee_sk_match m;

	if (ee_guardado_campos(error, sizeof error) != 0)
		ee_fatal("%s", error);
	if (!strcmp(modo, "--campos") && argc == 2) {
		printf("campos: todos apuntados\n");
		return 0;
	}
	if (!strcmp(modo, "--info") && argc == 3) {
		informa(argv[2]);
		return 0;
	}
	if (!strcmp(modo, "--escribe") || !strcmp(modo, "--sigue")) {
		if (argc < 3)
			usage();
		fichero = argv[i++];
	} else if (strcmp(modo, "--check") && strcmp(modo, "--mide")) {
		usage();
	}
	snprintf(w.cabecera.nombre, sizeof w.cabecera.nombre, "Partida de prueba \xc3\xb1");
	w.cabecera.fecha = 1767225600; /* fija: lo mismo tiene que dar los mismos bytes */
	w.cabecera.limite_unidades = 800;
	w.cabecera.rate_scale = 1000.0f;
	w.cabecera.reservas_por = 1;
	w.azar = 1;
	for (; i < argc; i++) {
		int quedan = argc - i - 1;

		if (!strcmp(argv[i], "--mapa") && quedan >= 1) {
			hay_mapa = 1;
			archivo = argv[++i];
			if (quedan >= 2 && argv[i + 1][0] != '-')
				entrada = argv[++i];
		} else if (!strcmp(argv[i], "--aleatorio") && quedan >= 4) {
			hay_mapa = 1;
			w.cabecera.origen = EE_GUARDADO_ALEATORIO;
			w.cabecera.aleatorio.tamano = (int)numero(argv[++i], 0, EE_MAPGEN_TAMANOS - 1);
			w.cabecera.aleatorio.bioma = (int)numero(argv[++i], 0, EE_MAPGEN_BIOMAS - 1);
			w.cabecera.aleatorio.forma = (int)numero(argv[++i], 0, EE_MAPGEN_FORMAS - 1);
			w.cabecera.aleatorio.semilla = (uint32_t)numero(argv[++i], 0, 2147483647L);
		} else if (!strcmp(argv[i], "--jugadores") && quedan >= 3) {
			const char *bandos, *tipos;
			int k;

			w.cabecera.jugadores = (int)numero(argv[++i], 2, EE_SK_TEAMS);
			bandos = argv[++i];
			tipos = argv[++i];
			for (k = 0; k < w.cabecera.jugadores; k++) {
				if (!bandos[k] || !tipos[k] || (k && (!bandos[k - 1] || !tipos[k - 1])))
					usage();
				w.cabecera.bando[k] = bandos[k] - '0';
				w.cabecera.tipo[k] = tipos[k] - '0';
			}
		} else if (!strcmp(argv[i], "--assets") && quedan >= 1) {
			datos = argv[++i];
		} else if (!strcmp(argv[i], "--also") && quedan >= 1) {
			otros = argv[++i];
		} else if (!strcmp(argv[i], "--minutos") && quedan >= 2) {
			a = (unsigned long)numero(argv[++i], 0, 600);
			b = (unsigned long)numero(argv[++i], 0, 600);
		} else if (!strcmp(argv[i], "--epoca") && quedan >= 1) {
			w.cabecera.epoca_partida = !strcmp(argv[i + 1], "mapa") ? (i++, EE_ESCENARIO_EPOCA) :
				(int)numero(argv[++i], 1, EE_ECONOMY_EPOCHS - 1) - 1;
		} else if (!strcmp(argv[i], "--epoca-final") && quedan >= 1) {
			w.cabecera.epoca_final = (int)numero(argv[++i], 1, EE_ECONOMY_EPOCHS);
		} else if (!strcmp(argv[i], "--maravillas") && quedan >= 1) {
			w.cabecera.maravillas = (int)numero(argv[++i], 0, EE_SK_MARAVILLAS_META);
		} else if (!strcmp(argv[i], "--maravillas-minutos") && quedan >= 1) {
			w.cabecera.maravillas_minutos = (int)numero(argv[++i], 1, EE_SK_MARAVILLAS_MINUTOS_MAX);
		} else if (!strcmp(argv[i], "--unidades") && quedan >= 1) {
			w.unidades = (int)numero(argv[++i], 0, EE_SK_UNIT_LIMIT_MAX);
			w.cabecera.limite_unidades = EE_SK_UNIT_LIMIT_MAX;
		} else if (!strcmp(argv[i], "--danos") && quedan >= 1) {
			danos = (int)numero(argv[++i], 0, 10000000);
		} else if (!strcmp(argv[i], "--niebla") && quedan >= 1) {
			w.niebla = (int)numero(argv[++i], 0, 3);
		} else if (!strcmp(argv[i], "--libres")) {
			w.libres = 1;
		} else if (!strcmp(argv[i], "--armas")) {
			w.armas = 1;
		} else if (!strcmp(argv[i], "--civs") && quedan >= 1) {
			w.nombres = argv[++i];
		} else if (!strcmp(argv[i], "--azar") && quedan >= 1) {
			w.azar = (uint32_t)numero(argv[++i], 0, 2147483647L);
		} else if (!strcmp(argv[i], "--salida") && quedan >= 1) {
			fichero = argv[++i];
		} else {
			usage();
		}
	}
	if (!hay_mapa || !datos)
		usage();
	if (w.cabecera.origen == EE_GUARDADO_ALEATORIO) {
		w.cabecera.aleatorio.jugadores = w.cabecera.jugadores;
		memcpy(w.cabecera.aleatorio.bando, w.cabecera.bando, sizeof w.cabecera.aleatorio.bando);
		if (!strcmp(modo, "--sigue")) {
			/* con el reparto de recursos con el que se hizo el mapa */
			ee_guardado_cabecera hecha;
			char error[256];

			if (ee_guardado_cabecera_de_fichero(fichero, &hecha, error, sizeof error) != 0)
				ee_fatal("%s", error);
			w.cabecera.aleatorio.antiguo = hecha.aleatorio.antiguo;
		}
	}
	abre_mundo(&w, archivo, entrada, datos, otros);
	if (!strcmp(modo, "--check")) {
		comprueba(&w, a * PASOS_MINUTO, b * PASOS_MINUTO, danos, fichero);
	} else if (!strcmp(modo, "--mide")) {
		mide(&w, a * PASOS_MINUTO, fichero);
	} else if (!strcmp(modo, "--escribe")) {
		empieza(&w, &m);
		juega_hasta(&w, &m, a * PASOS_MINUTO);
		guarda(&w, &m, &x);
		if (ee_guardado_a_fichero(fichero, &x, error, sizeof error) != 0)
			ee_fatal("%s", error);
		juega_hasta(&w, &m, b * PASOS_MINUTO);
	} else {
		if (ee_guardado_de_fichero(fichero, &x, error, sizeof error) != 0)
			ee_fatal("%s", error);
		carga(&w, &x, &m);
		juega_hasta(&w, &m, b * PASOS_MINUTO);
	}
	if (!strcmp(modo, "--escribe") || !strcmp(modo, "--sigue")) {
		printf("minuto %lu: huella %08lx%08lx\n", b, (unsigned long)(ee_guardado_huella(&m) >> 32),
			(unsigned long)(ee_guardado_huella(&m) & 0xffffffffu));
		ee_sk_free(&m);
	}
	ee_guardado_libera(&x);
	cierra_mundo(&w);
	return 0;
}
