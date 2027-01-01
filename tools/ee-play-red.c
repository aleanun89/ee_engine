/* SPDX-License-Identifier: GPL-3.0-only */
/* Partida en red de ee-play; ver ee-play-red.h. */
#include "ee-play-red.h"
#include "ee-play-campana.h"

#include "ee-play-civs.h"
#include "ee-play-diplomacia.h"
#include "ee-play-hud.h"
#include "ee-play-menu.h"
#include "ee-play-niebla.h"
#include "ee-play-poderes.h"
#include "ee-play-religion.h"
#include "ee-play-trucos.h"
#include "ee/caracter-ia.h"
#include "ee/ee.h"
#include "ee/mapgen.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------- las ordenes */

static int mio(const ee_sk_match *m, int k)
{
	return k >= 0 && (size_t)k < m->n_entities && m->entities[k].alive &&
		m->entities[k].team == mi_equipo;
}

enum { OBREROS, AVIONES, DE_TIERRA, CARGADOS, MERCANTES, ENTRENAN, SE_MUEVEN };

static int cuantos(const ee_sk_match *m, const ee_orden *o, int que)
{
	int n = 0;
	size_t i;

	for (i = 0; i < o->n; i++) {
		const ee_sk_entity *e = mio(m, o->sel[i]) ? &m->entities[o->sel[i]] : NULL;

		if (!e || (que != ENTRENAN && ((e->building && !(que == CARGADOS && ee_sk_is_shelter(e))) ||
			ee_sk_aboard(e))))
			continue;
		n += que == OBREROS ? ee_sk_is_builder(m, e) : que == AVIONES ? e->aire == EE_AIR_PLANE :
			que == DE_TIERRA ? !ee_sk_is_vessel(m, e) && !e->aire :
			que == CARGADOS ? e->dentro > 0 && ee_sk_transport_slots(m, e) > 0 :
			que == SE_MUEVEN ? 1 : que == MERCANTES ? ee_sk_is_merchant(e) : !e->building ?
			ee_sk_plane_class(m, e->type_id) == EE_SK_AIRE_CAZA && ee_sk_is_air_base(m, e->base) :
			ee_sk_trains_any(m, e->type_id) || ee_sk_is_shelter(e);
	}
	return n;
}

static int menor(int a, int b)
{
	return a < b ? a : b;
}

/* Lo que se espera de una orden que se hara mas tarde: basta para saber si el clic era para eso y
 * para el aviso. Si al hacerse sale otra cosa, lo dice orden_hecha. */
static void preve(const ee_sk_match *m, const ee_orden *o, ee_orden_resultado *r)
{
	const ee_sk_cola *c;
	const ee_mejora *f;
	ee_sk_wall_cell tramos[EE_SK_WALL_CELLS];
	float coste[7], hay[7];
	size_t i, n;
	int v = 1;

	memset(r, 0, sizeof *r);
	switch (o->que) {
	case EE_ORD_OBRA:
		v = mio(m, o->a) && m->entities[o->a].under_construction ? cuantos(m, o, OBREROS) : 0;
		break;
	case EE_ORD_REPARA:
		v = ee_sk_can_repair(m, mi_equipo, o->a) ? cuantos(m, o, OBREROS) : 0;
		break;
	case EE_ORD_POSA:
		v = o->a < 0 || (mio(m, o->a) && ee_sk_produces(&m->entities[o->a]) &&
			(m->entities[o->a].type_id == EE_SK_AIRPORT_ID ||
			ee_sk_is_carrier(&m->entities[o->a]))) ? cuantos(m, o, AVIONES) : 0;
		break;
	case EE_ORD_PUEBLA:
		v = mio(m, o->a) ? menor(ee_sk_populate_room(m, o->a), cuantos(m, o, OBREROS)) : 0;
		break;
	case EE_ORD_SUBE:
		v = mio(m, o->a) ? menor(ee_sk_transport_slots(m, &m->entities[o->a]) -
			m->entities[o->a].dentro, cuantos(m, o, DE_TIERRA)) : 0;
		break;
	case EE_ORD_BAJA: v = cuantos(m, o, CARGADOS); break;
	case EE_ORD_COMERCIA:
	case EE_ORD_TRAE: v = cuantos(m, o, MERCANTES); break;
	case EE_ORD_REUNION: v = cuantos(m, o, ENTRENAN); break;
	case EE_ORD_ESCOLTA:
		v = ee_sk_can_escort(m, mi_equipo, o->a) ? cuantos(m, o, SE_MUEVEN) -
			(o->n == 1 && o->sel[0] == o->a) : 0;
		break;
	case EE_ORD_EXPLORA: v = ee_sk_has_fog(m) ? cuantos(m, o, SE_MUEVEN) : 0; break;
	case EE_ORD_ACTITUD:
		for (i = 0, v = 0; i < o->n; i++)
			v += mio(m, o->sel[i]) && ee_sk_has_stance(m, &m->entities[o->sel[i]]);
		break;
	case EE_ORD_DESPEGA:
		for (i = 0, v = 0; i < o->n; i++)
			if (mio(m, o->sel[i]) && ee_sk_is_air_base(m, o->sel[i])) {
				int hay = ee_sk_planes_of(m, o->sel[i], o->a, NULL, NULL);

				v += o->b ? menor(o->b, hay) : hay;
			} else if (mio(m, o->sel[i])) { /* un avion suelto */
				v += m->entities[o->sel[i]].aire == EE_AIR_PLANE &&
					m->entities[o->sel[i]].altura <= 0.0f && m->entities[o->sel[i]].state == EE_SK_IDLE;
			}
		break;
	case EE_ORD_REUNION_AIRE:
		for (i = 0, v = 0; i < o->n; i++)
			v += mio(m, o->sel[i]) && ee_sk_is_air_base(m, o->sel[i]);
		break;
	case EE_ORD_MURALLA:
		n = ee_sk_wall_plan_of(m, mi_equipo, o->a, o->x, o->y, o->x2, o->y2, tramos, EE_SK_WALL_CELLS);
		for (i = 0, v = 0; i < n; i++)
			v += tramos[i].estado == EE_SK_OBRA_OK;
		break;
	case EE_ORD_QUITA_ENCARGO:
		c = mio(m, o->a) ? ee_sk_queue_of(m, o->a) : NULL;
		v = c && o->b >= 0 && o->b < c->n;
		break;
	case EE_ORD_QUITA_INVESTIGA:
		for (i = 0, v = 0; (int)i < (int)m->research_len[mi_equipo]; i++)
			v |= m->research_queue[mi_equipo][i] == (uint32_t)o->a;
		break;
	case EE_ORD_QUITA_OBRA:
		v = mio(m, o->a) && m->entities[o->a].building && m->entities[o->a].under_construction;
		break;
	case EE_ORD_QUITA_EPOCA: v = m->avance[mi_equipo].en_curso != 0; break;
	case EE_ORD_MEJORA:
		r->valor = ee_sk_upgrade_state(m, mi_equipo, (uint32_t)o->a, o->b);
		r->hecha = r->valor == EE_SK_MEJORA_OK;
		return;
	case EE_ORD_QUITA_MEJORA:
		f = ee_sk_upgrades(m, mi_equipo, (uint32_t)o->a);
		v = f && f->en_marcha;
		break;
	case EE_ORD_CAMBIA:
		r->valor = ee_sk_market_state(m, mi_equipo, o->a, o->b);
		r->hecha = r->valor == EE_SK_MERCADO_OK;
		return;
	case EE_ORD_INMEDIATA:
		r->valor = ee_sk_instant_state(m, mi_equipo, o->a);
		if (r->valor == EE_SK_INMEDIATA_PRONTO && !o->b)
			r->valor = EE_SK_INMEDIATA_OK;
		r->hecha = r->valor == EE_SK_INMEDIATA_OK;
		return;
	case EE_ORD_FANATISMO:
		for (i = 0, v = 0; i < o->n; i++)
			v += mio(m, o->sel[i]) && ee_sk_can_fanatic(m, &m->entities[o->sel[i]]);
		break;
	case EE_ORD_SABOTEA:
		for (i = 0, v = 0; i < o->n; i++)
			v += mio(m, o->sel[i]) && ee_sk_sabotage_state(m, &m->entities[o->sel[i]], o->a) ==
				EE_SK_SABOTEA_OK;
		break;
	case EE_ORD_ARMA:
		r->valor = ee_sk_weapon_state(m, mi_equipo, o->a, o->b, o->c);
		r->hecha = r->valor == EE_SK_ARMA_OK;
		return;
	case EE_ORD_TAPA:
		r->valor = ee_sk_cloak_state(m, mi_equipo, o->a);
		r->hecha = r->valor == EE_SK_TAPA_OK;
		return;
	case EE_ORD_CONVIERTE:
		for (i = 0, v = 0; i < o->n; i++)
			v += mio(m, o->sel[i]) && ee_sk_is_priest(m, m->entities[o->sel[i]].type_id) &&
				ee_sk_convert_state(m, o->sel[i], o->a) == EE_CONV_SE_PUEDE;
		break;
	case EE_ORD_ALISTA:
		v = ee_sk_enlist_state(m, mi_equipo, coste) == EE_SK_ALISTA_OK ? cuantos(m, o, OBREROS) : 0;
		/* hasta donde llegue el dinero; el oro que vale por hierro lo cuenta la partida */
		ee_sk_stock_for(m, mi_equipo, coste, hay);
		for (i = 0; v > 0 && i < 7; i++)
			if (coste[i] > 0.0f)
				v = menor(v, (int)(hay[i] / coste[i]));
		break;
	default:
		r->hecha = 1;
		return;
	}
	r->valor = v > 0 ? v : 0;
	r->hecha = v > 0;
}

int manda_orden(play_game *g, const ee_orden *o, ee_orden_resultado *r)
{
	ee_orden_resultado aqui;

	if (!r)
		r = &aqui;
	if (campana_cine(g)) {
		memset(r, 0, sizeof *r);
		return 0;
	}
	if (!g->red)
		return ee_orden_aplica(&g->skirmish, mi_equipo, o, r);
	if (ee_orden_vale(o) != 0) {
		memset(r, 0, sizeof *r);
		return 0;
	}
	preve(&g->skirmish, o, r);
	if (r->hecha && ee_red_manda(g->red, o) != 0)
		r->hecha = r->valor = 0;
	return r->hecha;
}

int manda_a(play_game *g, int que, const int *sel, size_t n, int a)
{
	const ee_orden o = { .que = que, .a = a, .sel = sel, .n = n };
	ee_orden_resultado r;

	(void)manda_orden(g, &o, &r);
	return r.valor;
}

int resultado_local(const play_game *g)
{
	return g->en_red ? ee_red_resultado(&g->skirmish, mi_equipo) : g->skirmish.result;
}

static void no_ha_podido(play_game *g, const char *texto)
{
	snprintf(g->aviso, sizeof g->aviso, "%s", texto);
	g->aviso_error = 1;
	muestra_aviso(g);
}

/* Se acaba de hacer una orden de cualquiera. Con las propias se avisa de lo que antes no se
 * sabia: lo que se devuelve, lo que contesta el otro o por que no ha podido ser. */
void orden_hecha(void *juego, int quien, const ee_orden *o, const ee_orden_resultado *r)
{
	play_game *g = (play_game *)juego;
	const ee_sk_match *m = &g->skirmish;
	const ee_tech_node *t;
	char que[96];

	if (quien != mi_equipo)
		return;
	switch (o->que) {
	case EE_ORD_QUITA_ENCARGO:
		if (r->hecha)
			avisa_devuelto(g, hud_nombre_objeto(m, (uint32_t)o->c), r->devuelto);
		break;
	case EE_ORD_QUITA_INVESTIGA:
		t = m->techtree ? ee_techtree_get(m->techtree, (uint32_t)o->a) : NULL;
		if (r->hecha && t)
			avisa_devuelto(g, t->name, r->devuelto);
		break;
	case EE_ORD_QUITA_OBRA:
		if (r->hecha && (size_t)o->a < m->n_entities)
			avisa_devuelto(g, hud_nombre_objeto(m, m->entities[o->a].type_id), r->devuelto);
		break;
	case EE_ORD_QUITA_EPOCA:
		snprintf(que, sizeof que, "avanzar a %s",
			hud_etiqueta(ee_economy_epoch_name(m->epoch[mi_equipo] + 1)));
		if (r->hecha)
			avisa_devuelto(g, que, r->devuelto);
		break;
	case EE_ORD_MISIL: misil_avisa(g, r->valor, r->falta); break;
	case EE_ORD_CALAMIDAD: religion_avisa_lanzada(g, r->valor, o->a); break;
	case EE_ORD_COMERCIA:
		avisa_ruta(g, o->sel, o->n, r);
		muestra_aviso(g);
		break;
	case EE_ORD_PROPONE:
	case EE_ORD_CONTESTA:
	case EE_ORD_ROMPE:
	case EE_ORD_ENVIA:
		dip_cuenta(g, o, r, -1, g->dip_nota, sizeof g->dip_nota);
		if (r->hecha && g->dip_nota[0]) {
			snprintf(g->aviso, sizeof g->aviso, "%s", g->dip_nota);
			g->aviso_error = 0;
			muestra_aviso(g);
		}
		break;
	case EE_ORD_SUBE:
		if (!r->hecha)
			no_ha_podido(g, "El transporte no puede llegar a donde est\xe1n");
		break;
	case EE_ORD_LLEVA_CALAMIDAD:
		if (!r->hecha)
			no_ha_podido(g, "Ya ha pasado");
		break;
	case EE_ORD_CONSTRUYE:
	case EE_ORD_PUERTA:
	case EE_ORD_MURALLA:
		if (!r->hecha)
			no_ha_podido(g, "La obra no se ha podido empezar: algo ha cambiado");
		break;
	case EE_ORD_ENTRENA:
	case EE_ORD_INVESTIGA:
	case EE_ORD_EPOCA:
	case EE_ORD_MEJORA:
		if (!r->hecha)
			no_ha_podido(g, "Al final no se ha podido: faltan recursos o sitio en la cola");
		break;
	case EE_ORD_CAMBIA:
		if (!r->hecha)
			no_ha_podido(g, "Al final el mercado no ha podido hacer el cambio");
		break;
	case EE_ORD_SABOTEA:
		if (!r->hecha)
			no_ha_podido(g, "Ya no se puede sabotear ese edificio");
		break;
	case EE_ORD_EXPLORA:
		if (!r->hecha)
			no_ha_podido(g, "No queda nada por explorar a su alcance");
		break;
	case EE_ORD_ATACA: poderes_avisa_torres(g, o->sel, o->n, o->a); break;
	case EE_ORD_INMEDIATA:
	case EE_ORD_ARMA:
	case EE_ORD_TAPA:
	case EE_ORD_CONVIERTE:
	case EE_ORD_ALISTA:
		if (!r->hecha)
			no_ha_podido(g, "Al final no se ha podido: algo ha cambiado");
		break;
	default: break;
	}
}

/* -------------------------------------------------------- lo de la sala en `g` */

static ee_red_sala jugada; /* la sala con la que se ha empezado */

void red_colores(play_game *g)
{
	const ee_colores paleta = g->colores;
	play_game *otra = (play_game *)ee_malloc(sizeof *otra);
	int k;

	for (k = 0; k < EE_SK_TEAMS; k++)
		g->colores.color[k] = paleta.color[g->color_red[k]];
	/* con dos jugadores los modelos son azules y rojos; aqui, del color de la sala */
	*otra = *g;
	otra->skirmish.n_jugadores = EE_SK_TEAMS;
	modelos_colores(otra);
	free(otra);
}

void red_civs(play_game *g)
{
	int k;

	for (k = 0; k < EE_SK_TEAMS; k++) {
		const ee_red_sitio *s = &jugada.sitio[k];

		g->con_civ[k] = g->has_civs && s->n_civ &&
			ee_civ_leer(&g->civs, s->civ, s->n_civ, &g->civ_de[k]) == 0;
	}
}

void red_pon_partida(const play_menu *mn, play_game *g)
{
	int k;

	jugada = *ee_red_mira(mn->red.r);
	g->en_red = 1;
	mi_equipo = ee_red_yo(mn->red.r);
	for (k = 0; k < EE_SK_TEAMS; k++) {
		const ee_red_sitio *s = &jugada.sitio[k];

		g->color_red[k] = s->color;
		snprintf(g->nombre_red[k], sizeof g->nombre_red[k], "%s",
			s->tipo == EE_RED_PERSONA ? s->nombre : "");
	}
	g->alianzas_libres = jugada.opciones.alianzas_libres;
	g->mejoras_modo = jugada.opciones.mejoras_modo;
	g->reglas_extra = (unsigned)jugada.opciones.reglas_extra;
	if (jugada.opciones.partida.origen != EE_GUARDADO_ALEATORIO)
		g->giro = jugada.opciones.semilla;
}

/* --------------------------------------------------------------- mensajes */

static void apunta(play_menu *mn, int quien, const char *texto)
{
	play_red *red = &mn->red;

	if (red->n_mensajes == RED_MENSAJES) {
		memmove(&red->mensaje[0], &red->mensaje[1], (RED_MENSAJES - 1) * sizeof red->mensaje[0]);
		red->n_mensajes--;
	}
	snprintf(red->mensaje[red->n_mensajes].texto, sizeof red->mensaje[0].texto, "%.*s",
		(int)sizeof red->mensaje[0].texto - 1, texto);
	red->mensaje[red->n_mensajes].quien = quien;
	red->mensaje[red->n_mensajes].ms = mn->g->reloj_ms;
	red->n_mensajes++;
}

int red_escribe(char *texto, size_t caben, int c)
{
	size_t n = strlen(texto);

	if (c == EE_PLAY_TECLA_BORRA) {
		if (n)
			texto[n - 1] = '\0';
		return 1;
	}
	if (c < 32 || c > 255 || (c >= 127 && c < 160))
		return 0;
	if (n + 1 < caben) {
		texto[n] = (char)c;
		texto[n + 1] = '\0';
	}
	return 1;
}

/* Sin nadie mas en la partida: lo escrito se queda en la pantalla y puede ser un truco. */
static void dice_a_solas(play_menu *mn, const char *s)
{
	char texto[EE_RED_CHAT + 8], respuesta[400], *linea, *fin;

	snprintf(texto, sizeof texto, "T\xfa: %s", s);
	apunta(mn, 0, texto);
	if (!trucos_prueba(mn->g, s, respuesta, sizeof respuesta))
		return;
	for (linea = respuesta; linea; linea = fin) {
		fin = strchr(linea, '\n');
		if (fin)
			*fin++ = '\0';
		apunta(mn, -1, linea);
	}
}

void red_dice(play_menu *mn)
{
	const char *s = mn->red.chat;

	while (*s == ' ')
		s++;
	if (*s && mn->red.r)
		ee_red_dice(mn->red.r, s);
	else if (*s && !mn->g->en_red)
		dice_a_solas(mn, s);
	mn->red.chat[0] = '\0';
}

void red_olvida_charla(play_menu *mn)
{
	mn->red.n_mensajes = 0;
	mn->red.chat[0] = '\0';
	mn->red.escribe = 0;
}

/* --------------------------------------------------------------- opciones */

static const ee_civ_db *civs_de(const play_menu *mn, civs_estado *e)
{
	(void)civs_donde(mn); /* deja elegido el juego del mapa */
	civs_consulta(e);
	return e->n_juegos ? e->db : NULL;
}

/* Las del juego, tal cual; las propias, si no se pasan de puntos. */
static int civ_vale(void *datos, const unsigned char *d, size_t n)
{
	civs_estado e;
	const ee_civ_db *db = civs_de((const play_menu *)datos, &e);
	const ee_civ *suya;
	unsigned char otra[EE_CIV_FICHERO_MAX];
	ee_civ civ;

	if (!db || ee_civ_leer(db, d, n, &civ) != 0 || civ.n_desconocidos)
		return -1;
	suya = ee_civ_buscar(db, civ.nombre);
	if (suya && ee_civ_escribir(db, suya, otra, sizeof otra) == n && !memcmp(otra, d, n))
		return 0;
	return ee_civ_jugable(db, &civ) ? 0 : -1;
}

static size_t civ_al_azar(void *datos, uint32_t cual, unsigned char *d, size_t n)
{
	civs_estado e;
	const ee_civ_db *db = civs_de((const play_menu *)datos, &e);

	return db && db->n_civs ? ee_civ_escribir(db, &db->civs[cual % db->n_civs], d, n) : 0;
}

/* Huella de los .dat de un juego del menu. */
static uint64_t datos_de(play_menu *mn, int juego)
{
	ee_ssa a;

	if (!mn->red.datos[juego] && ee_ssa_open(&a, mn->juegos[juego].datos) == 0) {
		mn->red.datos[juego] = ee_guardado_huella_datos(&a);
		ee_ssa_close(&a);
	}
	return mn->red.datos[juego];
}

/* Lo elegido en el menu, como opciones de la sala. */
static int opciones_elegidas(play_menu *mn, ee_red_opciones *o)
{
	ee_guardado_cabecera *c = &o->partida;

	memset(o, 0, sizeof *o);
	if (!mn->eleccion.aleatorio) {
		menu_lee_previa(mn);
		if (mn->previa_estado != 1) {
			snprintf(mn->red.por_que, sizeof mn->red.por_que, "Este mapa no se puede leer");
			return -1;
		}
	}
	if (menu_cabecera_elegida(mn, c) != 0) {
		snprintf(mn->red.por_que, sizeof mn->red.por_que,
			"Este mapa no est\xe1 en la carpeta del juego: los dem\xe1s no lo encontrar\xed" "an");
		return -1;
	}
	c->datos = datos_de(mn, menu_juego_elegido(mn));
	c->mapa_huella = mn->eleccion.aleatorio ? 0 : ee_guardado_huella_mapa(&mn->previa);
	snprintf(o->titulo, sizeof o->titulo, "Partida de %s",
		mn->red.nombre[0] ? mn->red.nombre : "Jugador");
	o->alianzas_libres = mn->eleccion.alianzas_libres;
	o->mejoras_modo = mn->eleccion.mejoras;
	o->reglas_extra = (int)mn->eleccion.reglas_extra;
	o->semilla = (uint32_t)ee_red_ahora() * 2654435761u + mn->eleccion.semilla;
	return 0;
}

/* Si aqui se puede jugar a lo que dice la sala; lo deja elegido en el menu. */
static int comprueba(play_menu *mn)
{
	const ee_red_opciones *o = &ee_red_mira(mn->red.r)->opciones;
	const ee_guardado_cabecera *c = &o->partida;
	int juego;

	for (juego = 0; juego < mn->n_juegos && mn->juegos[juego].base == c->juego; juego++)
		;
	if (juego == mn->n_juegos)
		return EE_RED_SIN_JUEGO;
	if (!ee_red_anfitrion(mn->red.r)) {
		if (menu_elige_guardada(mn, c) != 0)
			return EE_RED_SIN_MAPA;
		mn->eleccion.alianzas_libres = o->alianzas_libres;
		mn->eleccion.mejoras = o->mejoras_modo;
		mn->eleccion.reglas_extra = (unsigned)o->reglas_extra;
	}
	if (datos_de(mn, juego) != c->datos)
		return EE_RED_OTROS_DATOS;
	if (mn->eleccion.aleatorio)
		return EE_RED_BIEN;
	menu_lee_previa(mn);
	return mn->previa_estado != 1 ? EE_RED_SIN_MAPA :
		ee_guardado_huella_mapa(&mn->previa) != c->mapa_huella ? EE_RED_OTRO_MAPA : EE_RED_BIEN;
}

void red_manda_opciones(play_menu *mn)
{
	ee_red_opciones o;

	mn->red.por_que[0] = '\0';
	if (!mn->red.r || !ee_red_anfitrion(mn->red.r) || opciones_elegidas(mn, &o) != 0)
		return;
	if (ee_red_pon_opciones(mn->red.r, &o) != 0)
		snprintf(mn->red.por_que, sizeof mn->red.por_que,
			"Hay m\xe1s personas en la sala de las que caben en ese mapa");
}

int red_lanza(play_menu *mn)
{
	return mn->red.r ? ee_red_empieza(mn->red.r, civ_al_azar, mn) : -1;
}

/* ---------------------------------------------------------------- conexion */

void red_prepara(play_red *red)
{
	memset(red, 0, sizeof *red);
	red->puerto = EE_RED_PUERTO;
	red->puerto_busca = EE_RED_PUERTO_BUSCA;
	red->ms_paso = EE_RED_PASO_MS;
}

void red_busca(play_menu *mn, int abierta)
{
	char error[160];

	if (!abierta || mn->red.sin_busca) {
		ee_red_busca_cierra(mn->red.busca);
		mn->red.busca = NULL;
		return;
	}
	if (mn->red.busca)
		return;
	mn->red.elegida = mn->red.primera = 0;
	mn->red.busca = ee_red_busca_abre(mn->red.busca_ip[0] ? mn->red.busca_ip : NULL,
		mn->red.puerto_busca, error, sizeof error);
	if (!mn->red.busca)
		snprintf(mn->red.por_que, sizeof mn->red.por_que,
			"No se pueden buscar partidas en la red: escribe la direcci\xf3n");
}

size_t red_partidas(const play_menu *mn, const ee_red_partida **lista)
{
	*lista = NULL;
	return mn->red.busca ? ee_red_busca_lista(mn->red.busca, lista) : 0;
}

static void configura(play_menu *mn, ee_red_config *c)
{
	ee_red_normal(c);
	c->nombre = mn->red.nombre;
	c->ms_paso = mn->red.ms_paso;
	c->civ_vale = civ_vale;
	c->civ_datos = mn;
	mn->red.por_que[0] = '\0';
	mn->red.n_mensajes = 0;
	mn->red.chat[0] = '\0';
	mn->red.cargando = mn->red.cargada = mn->red.escribe = mn->red.fin_visto = 0;
	memset(mn->red.civ, 0, sizeof mn->red.civ);
}

int red_crea(play_menu *mn)
{
	ee_red_config c;
	ee_red_opciones o;
	int k;

	red_deja(mn);
	configura(mn, &c);
	c.ip = mn->red.escucha_ip[0] ? mn->red.escucha_ip : "0.0.0.0";
	c.puerto = mn->red.puerto;
	c.puerto_busca = mn->red.sin_busca ? 0 : mn->red.puerto_busca;
	c.relay = mn->red.por_internet ? mn->red.relay : NULL;
	if (opciones_elegidas(mn, &o) != 0)
		return -1;
	mn->red.r = ee_red_crea(&c, &o, mn->red.por_que, sizeof mn->red.por_que);
	if (!mn->red.r)
		return -1;
	/* los rivales que ya estaban elegidos en "Jugadores y bandos" siguen */
	for (k = 0; k < o.partida.jugadores; k++) {
		ee_red_pon_bando(mn->red.r, k, mn->eleccion.bando[k]);
		if (k)
			ee_red_pon_caracter(mn->red.r, k, mn->eleccion.tipo[k]);
	}
	return 0;
}

int red_pon_relay(play_menu *mn)
{
	const char *t = mn->red.direccion;

	while (*t == ' ')
		t++;
	mn->red.relay_puesto = 0;
	if (!strstr(t, "://"))
		return 0;
	mn->red.por_que[0] = '\0';
	if (ee_red_relay_vale(t, mn->red.por_que, sizeof mn->red.por_que) != 0)
		return 1;
	snprintf(mn->red.relay, sizeof mn->red.relay, "%s", t);
	mn->red.direccion[0] = '\0';
	mn->red.relay_nuevo = mn->red.relay_puesto = 1;
	return 1;
}

int red_entra(play_menu *mn)
{
	ee_red_config c;
	char ip[EE_RED_IP], codigo[EE_RED_CODIGO];
	int puerto = mn->red.puerto;

	red_deja(mn);
	configura(mn, &c);
	if (ee_red_lee_codigo(mn->red.direccion, codigo) == 0) {
		if (!mn->red.relay[0]) {
			snprintf(mn->red.por_que, sizeof mn->red.por_que,
				"Para entrar con un c\xf3" "digo hay que escribir antes la direcci\xf3n del relay: https://...");
			return -1;
		}
		c.relay = mn->red.relay;
		c.codigo = codigo;
	} else if (ee_red_lee_direccion(mn->red.direccion, ip, &puerto) != 0) {
		snprintf(mn->red.por_que, sizeof mn->red.por_que,
			"Escribe una direcci\xf3n como 192.168.1.20, o elige una partida de la lista");
		return -1;
	}
	c.ip = ip;
	c.puerto = puerto;
	mn->red.r = ee_red_entra(&c, mn->red.por_que, sizeof mn->red.por_que);
	return mn->red.r ? 0 : -1;
}

void red_deja(play_menu *mn)
{
	ee_red_cierra(mn->red.r);
	mn->red.r = NULL;
	mn->g->red = NULL;
	mn->red.cargando = mn->red.cargada = mn->red.escribe = 0;
	mn->red.prepara = RED_NO;
}

static void copia_civs(play_menu *mn)
{
	const ee_red_sala *s = ee_red_mira(mn->red.r);
	civs_estado e;
	const ee_civ_db *db = NULL;
	ee_civ civ;
	int k;

	for (k = 0; k < EE_SK_TEAMS; k++) {
		const ee_red_sitio *t = &s->sitio[k];

		mn->red.civ[k][0] = '\0';
		if (t->civ_al_azar) {
			snprintf(mn->red.civ[k], sizeof mn->red.civ[k], "%s", EE_PLAY_CIV_AZAR);
		} else if (t->n_civ) {
			if (!db)
				db = civs_de(mn, &e);
			if (db && ee_civ_leer(db, t->civ, t->n_civ, &civ) == 0)
				snprintf(mn->red.civ[k], sizeof mn->red.civ[k], "%s", civ.nombre);
		}
	}
}

static int atiende_suceso(play_menu *mn, const ee_red_suceso *s)
{
	play_game *g = mn->g;
	char texto[sizeof mn->red.mensaje[0].texto];

	switch (s->que) {
	case EE_RED_HAY_SALA:
		if (ee_red_fase(mn->red.r) == EE_RED_EN_SALA)
			copia_civs(mn);
		break;
	case EE_RED_HAY_OPCIONES:
		ee_red_comprobado(mn->red.r, ee_red_mira(mn->red.r)->revision, comprueba(mn));
		break;
	case EE_RED_HAY_CARGA:
		mn->red.cargando = 1;
		mn->red.cargada = 0;
		return RED_HAY_QUE_CARGAR;
	case EE_RED_HAY_INICIO: return RED_EMPIEZA;
	case EE_RED_HAY_CHAT:
		snprintf(texto, sizeof texto, "%s: %s", s->quien >= 0 && s->quien < EE_SK_TEAMS ?
			ee_red_mira(mn->red.r)->sitio[s->quien].nombre : "", s->texto);
		if (g->en_red && s->quien >= 0 && s->quien < EE_SK_TEAMS && g->nombre_red[s->quien][0])
			snprintf(texto, sizeof texto, "%s: %s", g->nombre_red[s->quien], s->texto);
		apunta(mn, s->quien, texto);
		break;
	case EE_RED_ENTRA_UNO:
		snprintf(texto, sizeof texto, "%s ha entrado", s->texto);
		apunta(mn, -1, texto);
		break;
	case EE_RED_SALE_UNO:
		snprintf(texto, sizeof texto, "%s %s%s", s->texto, ee_red_motivo(s->motivo),
			g->red ? ". Lo lleva el ordenador" : "");
		if (g->en_red && s->quien >= 0 && s->quien < EE_SK_TEAMS)
			snprintf(g->nombre_red[s->quien], sizeof g->nombre_red[0], "%.18s (PC)", s->texto);
		apunta(mn, -1, texto);
		break;
	case EE_RED_HAY_PAUSA:
		if (s->quien >= 0 && s->quien < EE_SK_TEAMS) {
			snprintf(texto, sizeof texto, s->motivo ? "%s ha parado la partida" :
				"%s la ha puesto en marcha", ee_red_mira(mn->red.r)->sitio[s->quien].nombre);
			apunta(mn, -1, texto);
		}
		break;
	case EE_RED_SE_ACABA:
		snprintf(mn->red.por_que, sizeof mn->red.por_que, "%s", ee_red_motivo_propio(s->motivo));
		return g->red ? RED_SE_CORTA : RED_SE_ACABA;
	default: break;
	}
	return RED_NADA;
}

int red_avanza(play_menu *mn, float dt)
{
	play_red *red = &mn->red;
	int64_t ahora = red->r || red->busca ? ee_red_ahora() : 0;
	ee_red_suceso s;
	int hace = RED_NADA;

	if (red->busca)
		ee_red_busca_atiende(red->busca, ahora);
	if (!red->r)
		return RED_NADA;
	ee_red_atiende(red->r, ahora);
	if (red->solo_internet && strcmp(red->dicho, ee_red_codigo(red->r, NULL)) != 0) {
		snprintf(red->dicho, sizeof red->dicho, "%s", ee_red_codigo(red->r, NULL));
		if (red->dicho[0])
			printf("red: codigo %s\n", red->dicho);
		fflush(stdout);
	}
	while (hace == RED_NADA && ee_red_sucede(red->r, &s))
		hace = atiende_suceso(mn, &s);
	if (mn->g->red && ee_red_pasos(red->r) <= 0 && ee_red_parada(red->r) < 0)
		red->quieta_ms += (int)(dt * 1000.0f + 0.5f);
	else
		red->quieta_ms = 0;
	return hace;
}

int red_monta(play_menu *mn, char *error, size_t n)
{
	const ee_red_sala *s = ee_red_mira(mn->red.r);
	ee_guardado_cabecera c = s->opciones.partida;
	int k, del_mapa = c.bando[0] == EE_ESCENARIO_BANDOS;
	ee_scn escenario;

	for (k = 0; k < EE_SK_TEAMS; k++) {
		c.bando[k] = c.jugadores > 2 && k < c.jugadores ? s->sitio[k].bando : 0;
		c.tipo[k] = s->sitio[k].caracter;
	}
	if (del_mapa)
		c.bando[0] = EE_ESCENARIO_BANDOS;
	if (menu_elige_guardada(mn, &c) != 0 ||
		menu_abre_elegido(mn, &escenario, error, n) != 0 ||
		menu_monta_partida(mn, &escenario, &c, error, n) != 0) {
		menu_quita_partida(mn);
		ee_red_cargada(mn->red.r, NULL, 0);
		return -1;
	}
	ee_red_reparte(&jugada, &mn->g->skirmish);
	ee_red_cargada(mn->red.r, &mn->g->skirmish, ee_guardado_huella_mapa(&mn->g->scenario));
	mn->red.cargada = 1;
	return 0;
}

void red_empieza(play_menu *mn)
{
	mn->g->red = mn->red.r;
	mn->red.cargando = mn->red.cargada = 0;
	mn->red.quieta_ms = 0;
}

void red_sigue_solo(play_menu *mn)
{
	ee_sk_match *m = &mn->g->skirmish;
	int k;

	red_deja(mn);
	for (k = 0; k < m->n_jugadores; k++)
		if (k != mi_equipo && !m->ia[k].automatico) {
			ee_red_deja(m, k);
			mn->g->nombre_red[k][0] = '\0';
		}
}

/* -------------------------------------------------------------------- sala */

const ee_red_sala *red_sala(const play_menu *mn)
{
	return mn->red.r && ee_red_fase(mn->red.r) != EE_RED_CONECTANDO ? ee_red_mira(mn->red.r) : NULL;
}

int red_mio(const play_menu *mn, int sitio)
{
	const ee_red_sala *s = red_sala(mn);

	return s && ee_red_fase(mn->red.r) == EE_RED_EN_SALA && (sitio == ee_red_yo(mn->red.r) ||
		(ee_red_anfitrion(mn->red.r) && s->sitio[sitio].tipo != EE_RED_PERSONA));
}

static int da_vuelta(int v, int paso, int n)
{
	return (v + paso + n) % n;
}

void red_gira_quien(play_menu *mn, int sitio, int paso)
{
	const ee_red_sala *s = red_sala(mn);
	const ee_red_sitio *t = s ? &s->sitio[sitio] : NULL;
	int k;

	if (!t || t->tipo == EE_RED_PERSONA)
		return;
	if (!ee_red_anfitrion(mn->red.r)) {
		ee_red_cambia_sitio(mn->red.r, sitio);
		return;
	}
	/* libre y, detras, los tipos de rival */
	k = t->tipo == EE_RED_LIBRE ? 0 : t->caracter + 1;
	do
		k = da_vuelta(k, paso, EE_CARACTER_AZAR + 2);
	while (k && k - 1 != EE_CARACTER_AZAR && !ee_caracter_de(k - 1)->disponible);
	if (k)
		ee_red_pon_caracter(mn->red.r, sitio, k - 1);
	ee_red_pon_tipo(mn->red.r, sitio, k ? EE_RED_MAQUINA : EE_RED_LIBRE);
}

void red_gira_civ(play_menu *mn, int sitio, int paso)
{
	unsigned char d[EE_CIV_FICHERO_MAX];
	civs_estado e;
	const ee_civ_db *db;
	ee_civ civ;
	size_t n;

	if (!red_mio(mn, sitio))
		return;
	civs_gira(mn, mn->red.civ[sitio], paso);
	if (!mn->red.civ[sitio][0] || !strcmp(mn->red.civ[sitio], EE_PLAY_CIV_AZAR)) {
		ee_red_pon_civ(mn->red.r, sitio, mn->red.civ[sitio][0] != '\0', NULL, 0);
		return;
	}
	db = civs_de(mn, &e);
	if (!db || ee_civ_obtener(db, e.carpeta, mn->red.civ[sitio], &civ) == EE_CIV_FALTA)
		return;
	n = ee_civ_escribir(db, &civ, d, sizeof d);
	if (n)
		ee_red_pon_civ(mn->red.r, sitio, 0, d, n);
}

void red_gira_color(play_menu *mn, int sitio, int paso)
{
	const ee_red_sala *s = red_sala(mn);
	int color, k, n;

	if (!red_mio(mn, sitio))
		return;
	n = s->opciones.partida.jugadores;
	color = s->sitio[sitio].color;
	/* el siguiente que no lleve otra persona */
	do {
		color = da_vuelta(color, paso, EE_SK_TEAMS);
		for (k = 0; k < n && !(k != sitio && s->sitio[k].tipo == EE_RED_PERSONA &&
			s->sitio[k].color == color); k++)
			;
	} while (k < n);
	ee_red_pon_color(mn->red.r, sitio, color);
}

void red_gira_bando(play_menu *mn, int sitio, int paso)
{
	const ee_red_sala *s = red_sala(mn);

	if (red_mio(mn, sitio))
		ee_red_pon_bando(mn->red.r, sitio, da_vuelta(s->sitio[sitio].bando, paso, 5));
}

/* El nombre que da el escenario al sitio, o "". */
static const char *nombre_del_mapa(const play_menu *mn, int sitio)
{
	return !mn->eleccion.aleatorio && mn->eleccion.del_mapa && sitio < mn->reparto.n ?
		mn->reparto.nombre[sitio] : "";
}

void red_texto_quien(const play_menu *mn, int sitio, char *nombre, size_t n, char *estado,
		size_t n_estado)
{
	const ee_red_sitio *t = &ee_red_mira(mn->red.r)->sitio[sitio];
	const char *mapa = nombre_del_mapa(mn, sitio);
	const char *quien = t->tipo == EE_RED_PERSONA ? t->nombre : t->tipo == EE_RED_LIBRE ? "Libre" :
		t->caracter == EE_CARACTER_AZAR ? "Al azar" : ee_caracter_de(t->caracter)->nombre;

	if (mapa[0])
		snprintf(nombre, n, "%s: %s", quien, mapa);
	else
		snprintf(nombre, n, "%s", quien);
	snprintf(estado, n_estado, "%s", t->tipo == EE_RED_MAQUINA ? "ordenador" :
		t->tipo == EE_RED_LIBRE ? "" : sitio == 0 && t->comprobado == EE_RED_BIEN ? "anfitri\xf3n" :
		t->comprobado < 0 ? "comprobando" : t->comprobado != EE_RED_BIEN ? "no puede" :
		t->listo ? "listo" : "eligiendo");
}

void red_texto_civ(const play_menu *mn, int sitio, char *destino, size_t n)
{
	const char *nombre = mn->red.civ[sitio];

	civs_titulo(mn, nombre, destino, n);
	/* la que ha hecho otra persona no esta en la lista de aqui */
	if (nombre[0] && !strncmp(destino, "Sin civ", 7))
		snprintf(destino, n, "%s", nombre);
}

void red_texto_bando(const play_menu *mn, int sitio, char *destino, size_t n)
{
	const ee_red_sala *s = ee_red_mira(mn->red.r);
	int yo = ee_red_yo(mn->red.r);

	if (s->opciones.partida.bando[0] != EE_ESCENARIO_BANDOS) {
		if (s->sitio[sitio].bando)
			snprintf(destino, n, "%d", s->sitio[sitio].bando);
		else
			snprintf(destino, n, "Ninguno");
	} else {
		snprintf(destino, n, "%s", sitio == yo ? "T\xfa" : yo >= 0 && yo < mn->reparto.n &&
			sitio < mn->reparto.n && mn->reparto.relacion[yo][sitio] == EE_REL_ALIADO ? "Aliado" :
			"Enemigo");
	}
}

void red_texto_direcciones(const play_menu *mn, char *destino, size_t n)
{
	char ip[3][EE_RED_IP];
	size_t cuantas, i, usado;
	int segundos;

	if (ee_red_por_relay(mn->red.r)) {
		const char *codigo = ee_red_codigo(mn->red.r, &segundos);

		if (codigo[0])
			snprintf(destino, n, "Los dem\xe1s entran por internet con el c\xf3" "digo %s (vale %d min m\xe1s%s)", codigo,
				segundos / 60 + 1, !strncmp(mn->red.relay, "http://", 7) || !strncmp(mn->red.relay, "ws://", 5) ?
				"; sin cifrar" : "");
		else
			snprintf(destino, n, "Pidiendo un c\xf3" "digo al relay...");
		return;
	}
	cuantas = ee_red_direcciones(ip, 3);
	if (!cuantas) {
		snprintf(destino, n, "Este equipo no est\xe1 en ninguna red");
		return;
	}
	usado = (size_t)snprintf(destino, n, "Los dem\xe1s entran en ");
	for (i = 0; i < cuantas && usado < n; i++) {
		usado += (size_t)snprintf(destino + usado, n - usado, "%s%s", i ? " o " : "", ip[i]);
		if (usado < n && ee_red_puerto(mn->red.r) != EE_RED_PUERTO)
			usado += (size_t)snprintf(destino + usado, n - usado, ":%d", ee_red_puerto(mn->red.r));
	}
	if (usado < n && !ee_red_se_anuncia(mn->red.r))
		(void)snprintf(destino + usado, n - usado, " (no sale en la lista)");
}

void red_texto_falta(const play_menu *mn, char *destino, size_t n)
{
	const ee_red_sala *s = red_sala(mn);
	int quien, k;

	destino[0] = '\0';
	if (!s)
		return;
	for (k = 0; k < s->opciones.partida.jugadores; k++)
		if (s->sitio[k].tipo == EE_RED_PERSONA && s->sitio[k].comprobado > EE_RED_BIEN) {
			if (k == ee_red_yo(mn->red.r))
				snprintf(destino, n, "%s", ee_red_motivo_propio(s->sitio[k].comprobado));
			else
				snprintf(destino, n, "%s %s", s->sitio[k].nombre,
					ee_red_motivo(s->sitio[k].comprobado));
			return;
		}
	if (ee_red_anfitrion(mn->red.r) && !ee_red_puede_empezar(mn->red.r, &quien)) {
		if (quien >= 0)
			snprintf(destino, n, "Falta que %s est\xe9 listo", s->sitio[quien].nombre);
		else
			snprintf(destino, n, "Est\xe1is todos en el mismo bando: hace falta un enemigo");
	}
}

/* ----------------------------------------------------- sobre la partida */

static void letrero(ee_framebuffer *fb, int y, int alto, const char *texto, uint32_t color)
{
	int ancho = hud_ancho_texto(texto, alto, 1), x;

	ancho = menor(ancho, fb->width - 4 * alto);
	x = (fb->width - ancho) / 2;
	hud_redondo(fb, x - alto, y - alto, ancho + 2 * alto, 3 * alto, alto / 2, HUD_FONDO, 225);
	(void)hud_texto_corto(fb, x, y, alto, 1, color, texto, ancho + 1);
}

void red_pinta(const play_menu *mn, ee_framebuffer *fb)
{
	const play_red *red = &mn->red;
	const play_game *g = mn->g;
	char texto[200];
	hud_geo geo;
	int k, x, y, alto, linea, vistos = 0;
	unsigned espera;

	if (!hud_geometria(g, fb->width, fb->height, &geo))
		return;
	alto = 9 * geo.escala / 100;
	alto = alto < 8 ? 8 : alto;
	linea = 2 * alto;
	x = geo.margen;
	/* debajo del panel de recursos: los ultimos, o todos los que haya mientras se escribe */
	y = geo.recursos.y + geo.recursos.h + geo.margen + (geo.avisos.x < fb->width / 3 ?
		geo.avisos.h + geo.margen : 0);
	for (k = 0; k < red->n_mensajes; k++) {
		uint32_t color = red->mensaje[k].quien < 0 ? HUD_SUAVE : HUD_TEXTO;
		int ancho;

		if (!red->escribe && g->reloj_ms - red->mensaje[k].ms > RED_MENSAJE_MS)
			continue;
		if (red->n_mensajes - k > 5)
			continue;
		ancho = menor(hud_ancho_texto(red->mensaje[k].texto, alto, 0) + 2 * alto, fb->width / 2);
		hud_rect(fb, x, y, ancho, linea, HUD_FONDO, 170);
		(void)hud_texto_corto(fb, x + alto, y + alto / 2, alto, 0, color, red->mensaje[k].texto,
			ancho - 2 * alto + 1);
		y += linea;
		vistos++;
	}
	if (red->escribe) {
		snprintf(texto, sizeof texto, "Mensaje: %s_", red->chat);
		hud_rect(fb, x, y + vistos, fb->width / 2, linea + alto, HUD_FONDO, 230);
		(void)hud_texto_corto(fb, x + alto, y + vistos + alto, alto, 1, HUD_ACENTO, texto,
			fb->width / 2 - 2 * alto);
	}
	if (!g->red)
		return;
	y = fb->height / 3;
	k = ee_red_parada(g->red);
	espera = ee_red_esperando(g->red);
	if (k >= 0 && k < EE_SK_TEAMS) {
		snprintf(texto, sizeof texto, "Partida parada por %s. P: men\xfa para reanudarla",
			g->nombre_red[k][0] ? g->nombre_red[k] : "un jugador");
		letrero(fb, y, alto + 1, texto, HUD_ACENTO);
	} else if (espera) {
		size_t usado = (size_t)snprintf(texto, sizeof texto, "Esperando a ");
		int n = 0;

		for (k = 0; k < EE_SK_TEAMS && usado < sizeof texto; k++)
			if (espera >> k & 1u && k != mi_equipo)
				usado += (size_t)snprintf(texto + usado, sizeof texto - usado, "%s%s",
					n++ ? ", " : "", g->nombre_red[k][0] ? g->nombre_red[k] : "un jugador");
		if (n)
			letrero(fb, y, alto + 1, texto, HUD_ACENTO);
	} else if (red->quieta_ms > 1500) {
		letrero(fb, y, alto + 1, ee_red_anfitrion(g->red) ? "Esperando a los dem\xe1s" :
			"Esperando al anfitri\xf3n", HUD_ACENTO);
	}
}
