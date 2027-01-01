/* SPDX-License-Identifier: GPL-3.0-only */
/* La vista del ejercito. A la izquierda de la pantalla, una ficha por grupo de control; con F4,
 * un panel con todas las unidades por grupo, clase y tipo, para elegirlas y repartirlas.
 *
 * Solo toca lo seleccionado y los grupos, que son de cada pantalla: no da ordenes a la partida
 * y por eso no viaja por la red. */
#include "ee-play-ejercito.h"

#include "ee-play-hud.h"
#include "ee-play-sonido.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define MAX_TIPOS 128
#define POR_PAGINA 10 /* tarjetas, en dos columnas */
#define HERIDO 0.6f   /* con menos parte de su vida */

enum { ROL_INFANTERIA, ROL_CABALLERIA, ROL_BLINDADOS, ROL_ARTILLERIA, ROL_APOYO, ROL_FLOTA,
	ROL_AVIACION, ROL_TRABAJO, ROLES };

static const char *const nombre_rol[ROLES] = {
	"Infanter\xed" "a", "Caballer\xed" "a", "Blindados", "Artiller\xed" "a", "Apoyo", "Flota",
	"Aviaci\xf3n", "Trabajo"
};
static const char *const nombre_clase[EJ_CLASES] = { "Todo", "Tierra", "Mar", "Aire", "Trabajo" };
static const char *const nombre_accion[EJ_ACCIONES] = {
	"Elegir", "Parados", "Heridos", "Ir all\xed", "Repartir", "Disolver"
};

/* Lo que se cuenta de unas cuantas unidades. */
typedef struct {
	int n, parados, luchan, heridos, dentro;
	float vida, maxima;
} cuenta;

typedef struct {
	uint32_t tipo[MAX_TIPOS];
	int rol[MAX_TIPOS], n;
	int hay[EJ_VISTAS][MAX_TIPOS];
	cuenta de[EJ_VISTAS];
} recuento;

typedef struct {
	uint32_t tipo;
	cuenta c;
} tarjeta;

static int grupo_de_vista(int vista)
{
	return (vista - EJ_GRUPO + 1) % 10;
}

static int es_mia(const ee_sk_entity *e)
{
	return e->alive && !e->building && e->team == mi_equipo;
}

/* 1 si no se puede elegir en el mapa: va a bordo o esta guardado en su base. */
static int esta_dentro(const ee_sk_match *m, const ee_sk_entity *e)
{
	return ee_sk_aboard(e) || ee_sk_hidden(m, e);
}

static int rol_de(const ee_sk_match *m, const ee_sk_entity *e)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, e->type_id) : NULL;

	/* la familia 36 son los ciudadanos, tambien los de los escenarios */
	if (e->type_id == EE_SK_CITIZEN_ID || (o && o->family == 36) || ee_sk_is_merchant(e))
		return ROL_TRABAJO;
	if (ee_sk_is_vessel(m, e))
		return m->economy && ee_economy_can_gather(o, ee_economy_get(m->economy, EE_FISH_ID),
			m->epoch[e->team]) ? ROL_TRABAJO : ROL_FLOTA;
	if (e->aire)
		return ROL_AVIACION;
	if (ee_sk_is_priest(m, e->type_id) || ee_sk_is_prophet(m, e->type_id) ||
		(o && !(o->attack > 0.0f)))
		return ROL_APOYO;
	switch (o ? o->family : 0) { /* las de hud_que_es */
	case 14: case 15: case 19: case 41: case 48: case 49: case 54:
		return ROL_CABALLERIA;
	case 2: case 25: case 26: case 27: case 28: case 33: case 34:
		return ROL_BLINDADOS;
	case 4: case 11: case 30: case 31: case 32: case 39: case 53:
		return ROL_ARTILLERIA;
	default:
		return ROL_INFANTERIA;
	}
}

static int en_clase(int rol, int clase)
{
	switch (clase) {
	case EJ_TIERRA: return rol <= ROL_APOYO;
	case EJ_MAR: return rol == ROL_FLOTA;
	case EJ_AIRE: return rol == ROL_AVIACION;
	case EJ_TRABAJO: return rol == ROL_TRABAJO;
	default: return 1;
	}
}

static int en_vista(const ee_sk_entity *e, int vista)
{
	return vista == EJ_TODO || (vista == EJ_SUELTO ? !e->grupos :
		(e->grupos >> grupo_de_vista(vista) & 1u) != 0);
}

static int lucha(const ee_sk_entity *e)
{
	return e->state == EE_SK_ATTACK && e->target >= 0;
}

static int herido(const ee_sk_entity *e)
{
	return e->hp < HERIDO * e->max_hp;
}

static void apunta(const ee_sk_match *m, const ee_sk_entity *e, cuenta *c)
{
	int dentro = esta_dentro(m, e);

	c->n++;
	c->dentro += dentro;
	c->parados += !dentro && e->state == EE_SK_IDLE;
	c->luchan += lucha(e);
	c->heridos += herido(e);
	c->vida += e->hp;
	c->maxima += e->max_hp;
}

static void hace_recuento(const play_game *g, recuento *r)
{
	const ee_sk_match *m = &g->skirmish;
	size_t i;
	int k = 0, v;

	memset(r, 0, sizeof *r);
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!es_mia(e))
			continue;
		if (k >= r->n || r->tipo[k] != e->type_id)
			for (k = 0; k < r->n && r->tipo[k] != e->type_id; k++)
				;
		if (k == r->n && r->n < MAX_TIPOS) {
			r->rol[k] = rol_de(m, e);
			r->tipo[r->n++] = e->type_id;
		}
		for (v = 0; v < EJ_VISTAS; v++)
			if (en_vista(e, v)) {
				apunta(m, e, &r->de[v]);
				if (k < r->n)
					r->hay[v][k]++;
			}
	}
}

/* Lo que mas abunda en una vista: su tipo y su papel, o -1 si esta repartida. */
static int que_abunda(const recuento *r, int vista, uint32_t *tipo)
{
	int rol[ROLES] = { 0 }, k, mejor = 0, papel = 0;

	*tipo = 0;
	for (k = 0; k < r->n; k++) {
		rol[r->rol[k]] += r->hay[vista][k];
		if (r->hay[vista][k] > mejor) {
			mejor = r->hay[vista][k];
			*tipo = r->tipo[k];
		}
	}
	for (k = 1; k < ROLES; k++)
		if (rol[k] > rol[papel])
			papel = k;
	return 5 * rol[papel] >= 3 * r->de[vista].n ? papel : -1;
}

/* Los tipos de la vista y la pestana abiertas, de los que mas hay a los que menos. */
static int hace_tarjetas(const play_game *g, tarjeta *t)
{
	const ee_sk_match *m = &g->skirmish;
	int n = 0, k, j;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!es_mia(e) || !en_vista(e, g->ejercito_vista) ||
			(g->ejercito_clase && !en_clase(rol_de(m, e), g->ejercito_clase)))
			continue;
		for (k = 0; k < n && t[k].tipo != e->type_id; k++)
			;
		if (k == n) {
			if (n == MAX_TIPOS)
				continue;
			memset(&t[n], 0, sizeof t[n]);
			t[n++].tipo = e->type_id;
		}
		apunta(m, e, &t[k].c);
	}
	for (k = 1; k < n; k++) {
		tarjeta esta = t[k];

		for (j = k; j > 0 && (t[j - 1].c.n < esta.c.n ||
			(t[j - 1].c.n == esta.c.n && t[j - 1].tipo > esta.tipo)); j--)
			t[j] = t[j - 1];
		t[j] = esta;
	}
	return n;
}

static int paginas_de(int n)
{
	return n > POR_PAGINA ? (n + POR_PAGINA - 1) / POR_PAGINA : 1;
}

/* ------------------------------------------------------------- geometria */

#define COLUMNA 146 /* la de los grupos */
#define ALTO_PANEL 338

static void zona(hud_zona *z, const hud_geo *geo, const hud_zona *en, int x, int y, int w, int h)
{
	z->x = en->x + hud_u(geo, x);
	z->y = en->y + hud_u(geo, y);
	z->w = hud_u(geo, x + w) - hud_u(geo, x);
	z->h = hud_u(geo, y + h) - hud_u(geo, y);
}

static void zona_panel(const hud_geo *geo, hud_zona *z)
{
	*z = geo->investigacion;
	z->h = hud_u(geo, ALTO_PANEL);
}

/* Cuantos grupos con gente hay delante de este: su ficha va en ese puesto. */
static int puesto_de_ficha(const play_game *g, int grupo)
{
	const ee_sk_match *m = &g->skirmish;
	unsigned hay = 0;
	int k, puesto = 0;
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		if (es_mia(&m->entities[i]))
			hay |= m->entities[i].grupos;
	if (!(hay >> grupo & 1u))
		return -1;
	for (k = 1; k != (grupo ? grupo : 10); k++)
		puesto += (hay >> k % 10 & 1u) != 0;
	return puesto;
}

static int zona_en(const play_game *g, const hud_geo *geo, int pieza, int cual, hud_zona *z)
{
	hud_zona p;

	if (pieza == EJ_ABRE || pieza == EJ_FICHA) {
		int puesto = pieza == EJ_FICHA ? puesto_de_ficha(g, cual) : 0, tope;

		if (g->modo_investigacion || puesto < 0)
			return 0;
		p = geo->recursos;
		p.y += p.h;
		zona(z, geo, &p, 0, pieza == EJ_ABRE ? 6 : 30 + 25 * puesto, 92, pieza == EJ_ABRE ? 20 : 23);
		/* lo que no cabe sobre los paneles de abajo no se pone */
		tope = geo->armas.w ? geo->armas.y : geo->hangar.w ? geo->hangar.y : geo->ficha.y;
		return z->y + z->h < tope;
	}
	if (!g->modo_ejercito)
		return 0;
	zona_panel(geo, &p);
	switch (pieza) {
	case EJ_FONDO:
		*z = p;
		return 1;
	case EJ_CERRAR:
		*z = geo->cerrar;
		return 1;
	case EJ_FILA:
		zona(z, geo, &p, 8, 32 + 22 * cual, cual >= EJ_GRUPO ? COLUMNA - 20 : COLUMNA, 20);
		return cual >= 0 && cual < EJ_VISTAS;
	case EJ_MAS:
		zona(z, geo, &p, 8 + COLUMNA - 18, 32 + 22 * cual, 18, 20);
		return cual >= EJ_GRUPO && cual < EJ_VISTAS;
	case EJ_PESTANA:
		zona(z, geo, &p, 162 + 74 * cual, 32, 72, 20);
		return cual >= 0 && cual < EJ_CLASES;
	case EJ_TARJETA:
		zona(z, geo, &p, 162 + 186 * (cual % 2), 56 + 44 * (cual / 2), 182, 41);
		return cual >= 0 && cual < POR_PAGINA;
	case EJ_PAGINA:
		zona(z, geo, &p, cual > 0 ? 504 : 432, 280, 26, 17);
		return 1;
	case EJ_ACCION:
		zona(z, geo, &p, 8 + 88 * cual, 306, 84, 24);
		return cual >= 0 && cual < EJ_ACCIONES;
	default:
		return 0;
	}
}

int ejercito_zona(const play_game *g, int pieza, int cual, int w, int h, hud_zona *z)
{
	hud_geo geo;

	return hud_geometria(g, w, h, &geo) && zona_en(g, &geo, pieza, cual, z);
}

int ejercito_pieza(const play_game *g, int mx, int my, int w, int h, int *cual)
{
	static const struct {
		int pieza, desde, hasta;
	} orden[] = {
		{ EJ_CERRAR, 0, 0 }, { EJ_MAS, EJ_GRUPO, EJ_VISTAS - 1 }, { EJ_FILA, 0, EJ_VISTAS - 1 },
		{ EJ_PESTANA, 0, EJ_CLASES - 1 }, { EJ_TARJETA, 0, POR_PAGINA - 1 },
		{ EJ_PAGINA, 0, 1 }, { EJ_ACCION, 0, EJ_ACCIONES - 1 }, { EJ_FONDO, 0, 0 },
		{ EJ_ABRE, 0, 0 }, { EJ_FICHA, 0, 9 }
	};
	hud_geo geo;
	hud_zona z;
	size_t i;

	*cual = 0;
	if (!hud_geometria(g, w, h, &geo))
		return EJ_NADA;
	for (i = 0; i < sizeof orden / sizeof orden[0]; i++)
		for (*cual = orden[i].desde; *cual <= orden[i].hasta; ++*cual)
			if (zona_en(g, &geo, orden[i].pieza, *cual, &z) && hud_dentro(&z, mx, my))
				return orden[i].pieza;
	*cual = 0;
	return EJ_NADA;
}

/* ---------------------------------------------------------- lo que se hace */

static void dice(play_game *g, int mal, const char *texto)
{
	snprintf(g->aviso, sizeof g->aviso, "%s", texto);
	g->aviso_error = mal;
	muestra_aviso(g);
}

/* Elige lo de una vista y una pestana: todo (`que` EJ_ELEGIR), los parados o los heridos; con
 * `tipo`, solo los de ese. `sumar` deja lo que ya estaba elegido. Devuelve cuantos. */
static int elige(play_game *g, int vista, int clase, uint32_t tipo, int que, int sumar)
{
	ee_sk_match *m = &g->skirmish;
	int n = 0, dentro = 0, pasada;
	size_t i;

	/* antes de cambiar nada se mira si hay alguno */
	for (pasada = 0; pasada < 2; pasada++) {
		for (i = 0; i < m->n_entities; i++) {
			ee_sk_entity *e = &m->entities[i];
			int vale = es_mia(e) && en_vista(e, vista) && (!tipo || e->type_id == tipo) &&
				(que != EJ_PARADOS || e->state == EE_SK_IDLE) && (que != EJ_HERIDOS || herido(e)) &&
				(!clase || en_clase(rol_de(m, e), clase));

			if (pasada)
				e->selected = (vale && !esta_dentro(m, e)) || (sumar && e->selected);
			else if (vale && esta_dentro(m, e))
				dentro++;
			else
				n += vale;
		}
		if (!n)
			break;
	}
	if (!n) {
		dice(g, 1, dentro ? "Est\xe1n dentro de un transporte o de su base" :
			que == EJ_PARADOS ? "Aqu\xed no hay nadie parado" :
			que == EJ_HERIDOS ? "Aqu\xed no hay heridos" : "Aqu\xed no hay nadie");
		return 0;
	}
	g->tarjeta_pagina = 0;
	g->modo_marcha = g->modo_poblar = 0;
	g->recurso_en = g->ajeno_en = -1;
	return n;
}

/* La camara, a lo que haya en una vista y pestana. */
static void va(play_game *g, int vista, int clase)
{
	const ee_sk_match *m = &g->skirmish;
	float x = 0.0f, y = 0.0f, mejor = 0.0f;
	int n = 0, cual = -1;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (es_mia(e) && en_vista(e, vista) && !esta_dentro(m, e) &&
			(!clase || en_clase(rol_de(m, e), clase))) {
			x += e->x;
			y += e->y;
			n++;
		}
	}
	if (!n)
		return;
	x /= (float)n;
	y /= (float)n;
	/* al que este mas en medio: el centro de dos tropas lejanas es un sitio vacio */
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		float d = hypotf(e->x - x, e->y - y);

		if (es_mia(e) && en_vista(e, vista) && !esta_dentro(m, e) &&
			(!clase || en_clase(rol_de(m, e), clase)) && (cual < 0 || d < mejor)) {
			cual = (int)i;
			mejor = d;
		}
	}
	g->center_x = m->entities[cual].x;
	g->center_y = m->entities[cual].y;
}

/* Mete lo elegido en un grupo, sin sacar a quien ya esta. */
static void suma_al_grupo(play_game *g, int grupo)
{
	ee_sk_match *m = &g->skirmish;
	int n = 0;
	char texto[80];
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];

		if (!es_mia(e) || !e->selected)
			continue;
		n++;
		e->grupos |= 1u << grupo;
	}
	if (!n) {
		dice(g, 1, "Selecciona antes lo que va a formar el grupo");
		return;
	}
	snprintf(texto, sizeof texto, "Grupo %d: entran %d", grupo, n);
	dice(g, 0, texto);
}

static void disuelve(play_game *g, int vista)
{
	ee_sk_match *m = &g->skirmish;
	char texto[80];
	size_t i;

	if (vista < EJ_GRUPO) {
		dice(g, 1, "Elige antes un grupo de la lista");
		return;
	}
	/* tambien los edificios que se hubieran guardado en el */
	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].team == mi_equipo)
			m->entities[i].grupos &= ~(1u << grupo_de_vista(vista));
	snprintf(texto, sizeof texto, "Grupo %d disuelto", grupo_de_vista(vista));
	dice(g, 0, texto);
}

int ejercito_reparte(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	int destino[ROLES], v, k, n = 0;
	unsigned usados = 0;
	char texto[80];
	uint32_t tipo;
	recuento r;
	size_t i;

	hace_recuento(g, &r);
	for (k = 0; k < ROLES; k++)
		destino[k] = -1;
	for (i = 0; i < m->n_entities; i++) /* con edificios dentro tampoco esta libre */
		if (m->entities[i].alive && m->entities[i].team == mi_equipo)
			usados |= m->entities[i].grupos;
	for (v = EJ_GRUPO; v < EJ_VISTAS; v++)
		if (r.de[v].n && (k = que_abunda(&r, v, &tipo)) >= 0 && destino[k] < 0)
			destino[k] = grupo_de_vista(v);
	for (i = 0; i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];
		int rol;

		if (!es_mia(e) || e->grupos || (rol = rol_de(m, e)) == ROL_TRABAJO)
			continue;
		for (v = EJ_GRUPO; destino[rol] < 0 && v < EJ_VISTAS; v++)
			if (!(usados >> grupo_de_vista(v) & 1u)) {
				destino[rol] = grupo_de_vista(v);
				usados |= 1u << destino[rol];
			}
		if (destino[rol] < 0)
			continue; /* no queda ninguno libre */
		e->grupos |= 1u << destino[rol];
		n++;
	}
	if (n)
		snprintf(texto, sizeof texto, "%d unidades repartidas en grupos", n);
	else
		snprintf(texto, sizeof texto, "No queda ej\xe9rcito sin grupo");
	dice(g, !n, texto);
	return n;
}

static void cambia_vista(play_game *g, int vista)
{
	g->ejercito_vista = vista;
	g->ejercito_pagina = 0;
}

static void pasa(play_game *g, int cuantas)
{
	tarjeta t[MAX_TIPOS];
	int paginas = paginas_de(hace_tarjetas(g, t)), p = g->ejercito_pagina + cuantas;

	g->ejercito_pagina = p < 0 ? 0 : p >= paginas ? paginas - 1 : p;
}

void ejercito_cierra(play_game *g)
{
	g->modo_ejercito = 0;
	g->ejercito_clic = 0;
	cambia_vista(g, EJ_TODO);
	g->ejercito_clase = EJ_CLASE_TODO;
}

static void abre(play_game *g, int abierto)
{
	g->modo_ejercito = abierto;
	if (abierto)
		g->modo_investigacion = 0;
}

/* 1 si es el segundo clic seguido en el mismo sitio. */
static int es_doble(play_game *g, int pieza, int cual)
{
	int clave = pieza * 100 + cual + 1;
	int doble = g->ejercito_clic == clave && g->reloj_ms - g->ejercito_ms <= EE_PLAY_DOBLE_CLIC_MS;

	g->ejercito_clic = doble ? 0 : clave;
	g->ejercito_ms = g->reloj_ms;
	return doble;
}

int ejercito_pulsa(play_game *g, int boton, int mx, int my, int w, int h, int aditivo)
{
	int cual, pieza = ejercito_pieza(g, mx, my, w, h, &cual), sumar = aditivo & EE_PLAY_RATON_MAYUS;
	int vista;

	if (pieza == EJ_NADA)
		return 0;
	if (boton == EE_PLAY_BOTON_DERECHO) {
		/* en una ficha, abre el panel por su grupo; en el panel, lo cierra */
		if (pieza == EJ_FICHA) {
			abre(g, 1);
			cambia_vista(g, EJ_GRUPO + (cual + 9) % 10);
		} else if (pieza != EJ_ABRE) {
			abre(g, 0);
		}
		return 1;
	}
	if (boton != EE_PLAY_BOTON_IZQUIERDO)
		return 1;
	if (pieza != EJ_FONDO)
		sonido_clic();
	switch (pieza) {
	case EJ_ABRE:
		abre(g, !g->modo_ejercito);
		break;
	case EJ_CERRAR:
		abre(g, 0);
		break;
	case EJ_FICHA:
		vista = EJ_GRUPO + (cual + 9) % 10;
		if (aditivo & EE_PLAY_RATON_CTRL)
			suma_al_grupo(g, cual);
		else if (elige(g, vista, EJ_CLASE_TODO, 0, EJ_ELEGIR, sumar) &&
			es_doble(g, pieza, cual))
			va(g, vista, EJ_CLASE_TODO);
		break;
	case EJ_FILA:
		cambia_vista(g, cual);
		if (es_doble(g, pieza, cual) && elige(g, cual, g->ejercito_clase, 0, EJ_ELEGIR, sumar))
			va(g, cual, g->ejercito_clase);
		break;
	case EJ_MAS:
		suma_al_grupo(g, grupo_de_vista(cual));
		break;
	case EJ_PESTANA:
		g->ejercito_clase = cual;
		g->ejercito_pagina = 0;
		break;
	case EJ_PAGINA:
		pasa(g, cual ? 1 : -1);
		break;
	case EJ_TARJETA: {
		tarjeta t[MAX_TIPOS];
		int n = hace_tarjetas(g, t);

		pasa(g, 0);
		cual += g->ejercito_pagina * POR_PAGINA;
		if (cual < n)
			(void)elige(g, g->ejercito_vista, g->ejercito_clase, t[cual].tipo, EJ_ELEGIR, sumar);
		break;
	}
	case EJ_ACCION:
		if (cual == EJ_IR)
			va(g, g->ejercito_vista, g->ejercito_clase);
		else if (cual == EJ_REPARTIR)
			(void)ejercito_reparte(g);
		else if (cual == EJ_DISOLVER)
			disuelve(g, g->ejercito_vista);
		else
			(void)elige(g, g->ejercito_vista, g->ejercito_clase, 0, cual, sumar);
		break;
	default:
		break;
	}
	return 1;
}

int ejercito_tecla(play_game *g, int tecla)
{
	if (tecla == EE_PLAY_TECLA_F4) {
		abre(g, !g->modo_ejercito);
		return 1;
	}
	if (!g->modo_ejercito)
		return 0;
	switch (tecla) {
	case EE_PLAY_TECLA_ESC:
		abre(g, 0);
		return 1;
	case EE_PLAY_TECLA_TAB:
		g->ejercito_clase = (g->ejercito_clase + 1) % EJ_CLASES;
		g->ejercito_pagina = 0;
		return 1;
	case EE_PLAY_TECLA_REPAG:
	case EE_PLAY_TECLA_AVPAG:
		pasa(g, tecla == EE_PLAY_TECLA_AVPAG ? 1 : -1);
		return 1;
	default:
		return 0;
	}
}

int ejercito_rueda(play_game *g, int arriba)
{
	hud_zona z;

	if (!g->raton_dentro || !ejercito_zona(g, EJ_FONDO, 0, g->width, g->height, &z) ||
		!hud_dentro(&z, g->raton_x, g->raton_y))
		return 0;
	pasa(g, arriba ? -1 : 1);
	return 1;
}

int ejercito_ayuda(int pieza, int cual, const char **titulo, const char *linea[EJ_LINEAS])
{
	static const char *const accion[EJ_ACCIONES] = {
		"Selecciona todo lo de esta lista", "Selecciona solo a los que no tienen \xf3rdenes",
		"Selecciona a los que tienen menos del 60 % de su vida", "Lleva la c\xe1mara hasta ellos",
		"Pone en grupos el ej\xe9rcito que no tiene ninguno, cada clase en el suyo",
		"Deshace el grupo; sus unidades se quedan"
	};

	if (pieza == EJ_ABRE) {
		*titulo = "Vista del ej\xe9rcito";
		linea[0] = "Todas tus unidades, por grupo, clase y tipo";
		return 1;
	}
	if (pieza == EJ_FICHA) {
		*titulo = "Grupo de control";
		linea[0] = "Clic: seleccionarlo. Doble clic: ir all\xed";
		linea[1] = "May\xfas+clic: a\xf1" "adirlo a lo seleccionado";
		linea[2] = "Ctrl+clic: meter en \xe9l lo seleccionado. Derecho: verlo";
		return 3;
	}
	if (pieza == EJ_MAS) {
		*titulo = "A\xf1" "adir al grupo";
		linea[0] = "Mete en \xe9l lo que tengas seleccionado";
		return 1;
	}
	if (pieza == EJ_ACCION) {
		*titulo = nombre_accion[cual];
		linea[0] = accion[cual];
		return 1;
	}
	return 0;
}

/* ------------------------------------------------------------------ dibujo */

static uint32_t color_vida(const cuenta *c)
{
	float parte = c->maxima > 0.0f ? c->vida / c->maxima : 0.0f;

	return parte > 0.6f ? HUD_VERDE : parte > 0.3f ? HUD_ACENTO : HUD_ROJO;
}

static void barra_vida(ee_framebuffer *fb, const cuenta *c, int x, int y, int w, int h)
{
	hud_barra(fb, x, y, w, h, c->maxima > 0.0f ? (int)(1000.0f * c->vida / c->maxima) : 0, 1000,
		color_vida(c));
}

/* El fondo de algo que se pulsa. */
static void boton(const play_game *g, ee_framebuffer *fb, const hud_geo *geo, const hud_zona *z,
		int puesto)
{
	int encima = hud_encima(g, z);

	hud_redondo(fb, z->x, z->y, z->w, z->h, hud_u(geo, 4),
		encima && !g->raton_pulsado ? HUD_RELLENO_ALTO : HUD_RELLENO, 255);
	if (puesto)
		hud_redondo(fb, z->x, z->y, z->w, z->h, hud_u(geo, 4), HUD_ACENTO, 60);
	if (puesto || encima)
		hud_contorno(fb, z->x, z->y, z->w, z->h, hud_u(geo, 4), 1, HUD_ACENTO, 255);
}

static void texto_en(ee_framebuffer *fb, const hud_zona *z, int alto, uint32_t color,
		const char *texto)
{
	int ancho;

	while (alto > 6 && hud_ancho_texto(texto, alto, 1) > z->w - 4)
		alto--;
	ancho = hud_ancho_texto(texto, alto, 1);
	hud_texto(fb, z->x + (z->w - ancho) / 2, z->y + (z->h - alto) / 2, alto, 1, color, texto);
}

/* Los grupos, siempre a la vista. */
static void pinta_fichas(const play_game *g, ee_framebuffer *fb, const hud_geo *geo,
		const recuento *r)
{
	int alto = hud_menor(geo), k;
	char linea[24];
	hud_zona z;

	if (zona_en(g, geo, EJ_ABRE, 0, &z)) {
		boton(g, fb, geo, &z, g->modo_ejercito);
		hud_texto(fb, z.x + hud_u(geo, 7), z.y + (z.h - alto) / 2, alto, 1, HUD_TEXTO,
			"Ej\xe9rcito");
		hud_texto(fb, z.x + z.w - hud_u(geo, 7) - hud_ancho_texto("F4", alto, 0),
			z.y + (z.h - alto) / 2, alto, 0, HUD_SUAVE, "F4");
	}
	for (k = 0; k < 10; k++) {
		const cuenta *c = &r->de[EJ_GRUPO + (k + 9) % 10];
		int lado, x;
		uint32_t tipo;

		if (!zona_en(g, geo, EJ_FICHA, k, &z))
			continue;
		(void)que_abunda(r, EJ_GRUPO + (k + 9) % 10, &tipo);
		hud_panel(fb, &z, hud_u(geo, 5));
		if (hud_encima(g, &z))
			hud_contorno(fb, z.x, z.y, z.w, z.h, hud_u(geo, 5), 1, HUD_ACENTO, 255);
		lado = z.h - hud_u(geo, 4);
		x = z.x + hud_u(geo, 6);
		/* en rojo el que esta peleando */
		snprintf(linea, sizeof linea, "%d", k);
		hud_texto(fb, x, z.y + (z.h - alto) / 2, alto, 1, c->luchan ? HUD_ROJO : HUD_ACENTO, linea);
		x += hud_u(geo, 11);
		hud_retrato(g, fb, tipo, x, z.y + (z.h - lado) / 2, lado, hud_u(geo, 3));
		x += lado + hud_u(geo, 5);
		snprintf(linea, sizeof linea, "%d", c->n);
		hud_texto(fb, x, z.y + hud_u(geo, 4), alto, 1, HUD_TEXTO, linea);
		if (c->parados)
			hud_redondo(fb, z.x + z.w - hud_u(geo, 11), z.y + hud_u(geo, 6), hud_u(geo, 5),
				hud_u(geo, 5), hud_u(geo, 2), c->parados == c->n ? HUD_SUAVE : HUD_TENUE, 255);
		barra_vida(fb, c, x, z.y + z.h - hud_u(geo, 7), z.x + z.w - hud_u(geo, 6) - x,
			hud_u(geo, 3) > 2 ? hud_u(geo, 3) : 2);
	}
}

static void pinta_grupos(const play_game *g, ee_framebuffer *fb, const hud_geo *geo,
		const recuento *r)
{
	int alto = hud_menor(geo), v, hay_elegidos = 0;
	char linea[48];
	hud_zona z;
	size_t i;

	for (i = 0; i < g->skirmish.n_entities && !hay_elegidos; i++)
		hay_elegidos = es_mia(&g->skirmish.entities[i]) && g->skirmish.entities[i].selected;
	for (v = 0; v < EJ_VISTAS; v++) {
		const cuenta *c = &r->de[v];
		int x, ty, fin, papel;
		uint32_t tipo;

		(void)zona_en(g, geo, EJ_FILA, v, &z);
		boton(g, fb, geo, &z, g->ejercito_vista == v);
		papel = que_abunda(r, v, &tipo);
		x = z.x + hud_u(geo, 6);
		ty = z.y + (z.h - alto) / 2;
		if (v >= EJ_GRUPO) {
			snprintf(linea, sizeof linea, "%d", grupo_de_vista(v));
			hud_texto(fb, x, ty, alto, 1, c->luchan ? HUD_ROJO : c->n ? HUD_ACENTO : HUD_TENUE, linea);
			x += hud_u(geo, 12);
		}
		fin = z.x + z.w - hud_u(geo, 6);
		if (c->n) {
			snprintf(linea, sizeof linea, "%d", c->n);
			fin -= hud_ancho_texto(linea, alto, 1);
			hud_texto(fb, fin, ty, alto, 1, HUD_TEXTO, linea);
			fin -= hud_u(geo, 4);
		}
		hud_texto_corto(fb, x, ty, alto, 0, c->n ? HUD_TEXTO : HUD_TENUE, v == EJ_TODO ?
			"Todas" : v == EJ_SUELTO ? "Sin grupo" : !c->n ? "Vac\xedo" : papel < 0 ? "Mixto" :
			nombre_rol[papel], fin - x);
		if (c->n && v >= EJ_GRUPO)
			barra_vida(fb, c, z.x + hud_u(geo, 4), z.y + z.h - hud_u(geo, 3), z.w - hud_u(geo, 8),
				hud_u(geo, 2) > 1 ? hud_u(geo, 2) : 1);
		if (zona_en(g, geo, EJ_MAS, v, &z)) {
			boton(g, fb, geo, &z, 0);
			texto_en(fb, &z, hud_cuerpo(geo), hay_elegidos ? HUD_ACENTO : HUD_TENUE, "+");
		}
	}
}

/* Como estan, en pocas palabras. */
static void texto_estado(const cuenta *c, char *buf, size_t n)
{
	int k = 0;

	buf[0] = '\0';
	if (c->luchan)
		k += snprintf(buf + k, n - (size_t)k, "%d %s", c->luchan, c->luchan == 1 ? "lucha" : "luchan");
	if (c->parados && k < (int)n)
		k += snprintf(buf + k, n - (size_t)k, "%s%d %s", k ? ", " : "", c->parados,
			c->parados == 1 ? "parado" : "parados");
	if (c->heridos && k < (int)n)
		k += snprintf(buf + k, n - (size_t)k, "%s%d %s", k ? ", " : "", c->heridos,
			c->heridos == 1 ? "herido" : "heridos");
	if (c->dentro && k < (int)n)
		k += snprintf(buf + k, n - (size_t)k, "%s%d dentro", k ? ", " : "", c->dentro);
	if (!k)
		snprintf(buf, n, "en marcha");
}

static void pinta_tarjetas(const play_game *g, ee_framebuffer *fb, const hud_geo *geo)
{
	const ee_sk_match *m = &g->skirmish;
	int alto = hud_menor(geo), n, k, pagina, paginas;
	tarjeta t[MAX_TIPOS];
	char linea[96];
	hud_zona z, otra = { 0, 0, 0, 0 };

	n = hace_tarjetas(g, t);
	paginas = paginas_de(n);
	pagina = g->ejercito_pagina < paginas ? g->ejercito_pagina : paginas - 1;
	for (k = 0; k < POR_PAGINA && k + pagina * POR_PAGINA < n; k++) {
		const tarjeta *esta = &t[k + pagina * POR_PAGINA];
		int lado, x, ancho, elegidos = 0;
		size_t i;

		for (i = 0; i < m->n_entities; i++)
			elegidos += es_mia(&m->entities[i]) && m->entities[i].selected &&
				m->entities[i].type_id == esta->tipo && en_vista(&m->entities[i], g->ejercito_vista);
		(void)zona_en(g, geo, EJ_TARJETA, k, &z);
		boton(g, fb, geo, &z, elegidos > 0);
		lado = z.h - hud_u(geo, 8);
		hud_retrato(g, fb, esta->tipo, z.x + hud_u(geo, 4), z.y + hud_u(geo, 4), lado,
			hud_u(geo, 3));
		x = z.x + lado + hud_u(geo, 10);
		ancho = z.x + z.w - hud_u(geo, 6) - x;
		snprintf(linea, sizeof linea, "%d", esta->c.n);
		x = hud_texto(fb, x, z.y + hud_u(geo, 6), alto, 1, HUD_ACENTO, linea) + hud_u(geo, 4);
		hud_texto_corto(fb, x, z.y + hud_u(geo, 6), alto, 1, HUD_TEXTO,
			hud_nombre_objeto(m, esta->tipo), z.x + z.w - hud_u(geo, 6) - x);
		x = z.x + lado + hud_u(geo, 10);
		texto_estado(&esta->c, linea, sizeof linea);
		hud_texto_corto(fb, x, z.y + hud_u(geo, 19), alto, 0, esta->c.luchan ? HUD_ROJO : HUD_SUAVE,
			linea, ancho);
		barra_vida(fb, &esta->c, x, z.y + z.h - hud_u(geo, 8), ancho,
			hud_u(geo, 3) > 2 ? hud_u(geo, 3) : 2);
	}
	if (!n) {
		(void)zona_en(g, geo, EJ_TARJETA, 0, &z);
		hud_texto(fb, z.x + hud_u(geo, 4), z.y + hud_u(geo, 12), alto, 0, HUD_TENUE,
			g->ejercito_vista >= EJ_GRUPO ? "Selecciona unidades y pulsa el + del grupo" :
			"Aqu\xed no hay unidades");
	}
	if (paginas < 2)
		return;
	for (k = 0; k < 2; k++) {
		(void)zona_en(g, geo, EJ_PAGINA, k, &z);
		boton(g, fb, geo, &z, 0);
		texto_en(fb, &z, alto, HUD_TEXTO, k ? ">" : "<");
	}
	(void)zona_en(g, geo, EJ_PAGINA, 0, &otra);
	otra.x += otra.w;
	otra.w = z.x - otra.x;
	snprintf(linea, sizeof linea, "%d/%d", pagina + 1, paginas);
	texto_en(fb, &otra, alto, HUD_SUAVE, linea);
}

void ejercito_pinta(const play_game *g, ee_framebuffer *fb)
{
	const cuenta *c;
	char linea[96];
	recuento r;
	hud_geo geo;
	hud_zona z;
	int k, x;

	if (!hud_geometria(g, fb->width, fb->height, &geo))
		return;
	hace_recuento(g, &r);
	pinta_fichas(g, fb, &geo, &r);
	if (!zona_en(g, &geo, EJ_FONDO, 0, &z))
		return;
	hud_panel(fb, &z, hud_u(&geo, 8));
	hud_redondo(fb, z.x, z.y, z.w, z.h, hud_u(&geo, 8), HUD_FONDO, 150); /* que se lea */
	x = hud_texto(fb, z.x + hud_u(&geo, 10), z.y + hud_u(&geo, 11), hud_titulo(&geo), 1, HUD_TEXTO,
		"Ej\xe9rcito") + hud_u(&geo, 12);
	c = &r.de[EJ_TODO];
	snprintf(linea, sizeof linea, "Unidades: %d   Sin grupo: %d   Heridas: %d", c->n, r.de[EJ_SUELTO].n,
		c->heridos);
	hud_texto_corto(fb, x, z.y + hud_u(&geo, 13), hud_menor(&geo), 0, HUD_SUAVE, linea,
		geo.cerrar.x - hud_u(&geo, 6) - x);
	(void)zona_en(g, &geo, EJ_CERRAR, 0, &z);
	boton(g, fb, &geo, &z, 0);
	texto_en(fb, &z, hud_cuerpo(&geo), HUD_SUAVE, "x");
	pinta_grupos(g, fb, &geo, &r);
	for (k = 0; k < EJ_CLASES; k++) {
		(void)zona_en(g, &geo, EJ_PESTANA, k, &z);
		boton(g, fb, &geo, &z, g->ejercito_clase == k);
		texto_en(fb, &z, hud_menor(&geo), g->ejercito_clase == k ? HUD_ACENTO : HUD_TEXTO,
			nombre_clase[k]);
	}
	pinta_tarjetas(g, fb, &geo);
	for (k = 0; k < EJ_ACCIONES; k++) {
		int vale = k == EJ_DISOLVER ? g->ejercito_vista >= EJ_GRUPO : r.de[EJ_TODO].n > 0;

		(void)zona_en(g, &geo, EJ_ACCION, k, &z);
		boton(g, fb, &geo, &z, 0);
		texto_en(fb, &z, hud_menor(&geo), vale ? HUD_TEXTO : HUD_TENUE, nombre_accion[k]);
	}
}
