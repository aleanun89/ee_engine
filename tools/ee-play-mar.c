/* SPDX-License-Identifier: GPL-3.0-only */
/* Ordenes de los transportes y los mercantes en ee-play: casillas, teclas, textos y clics. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ee-play-poderes.h"
#include "ee-play-religion.h"

/* Teclas de las casillas de orden: comida, madera, piedra, oro, hierro y desembarcar. Son de
 * edificios, pero solo con ciudadanos seleccionados, y entonces no hay casillas de orden. */
static const char tecla_recurso[] = "ZXCVN";
#define TECLA_BAJAR 'B'

/* Seleccionados: mercantes, o transportes y edificios que guardan unidades. */
static size_t barcos_elegidos(const play_game *g, int mercantes, int *sel)
{
	const ee_sk_match *m = &g->skirmish;
	size_t i, n = 0;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive || e->team != mi_equipo || !e->selected ||
			(e->building && !ee_sk_is_shelter(e)) ||
			(mercantes ? !ee_sk_is_merchant(e) : !ee_sk_transport_slots(m, e)))
			continue;
		if (sel)
			sel[n] = (int)i;
		n++;
	}
	return n;
}

int hud_lista_ordenes(const play_game *g, int casillas[EE_PLAY_ORDENES])
{
	int n = 0, r;

	if (!g->has_economy || hud_construye(g))
		return 0;
	if (barcos_elegidos(g, 1, NULL))
		for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++)
			casillas[n++] = EE_PLAY_CASILLA_TRAE - r;
	if (barcos_elegidos(g, 0, NULL))
		casillas[n++] = EE_PLAY_CASILLA_BAJA;
	return n ? n : poderes_casillas(g, casillas, religion_casillas(g, casillas));
}

char tecla_de_orden(int casilla)
{
	if (casilla == EE_PLAY_CASILLA_BAJA)
		return TECLA_BAJAR;
	if (poderes_es_casilla(casilla))
		return poderes_tecla(casilla);
	if (religion_es_casilla(casilla))
		return religion_tecla(casilla);
	return casilla <= EE_PLAY_CASILLA_TRAE - EE_RESOURCE_FOOD &&
		casilla >= EE_PLAY_CASILLA_TRAE - EE_RESOURCE_IRON ?
		tecla_recurso[EE_PLAY_CASILLA_TRAE - EE_RESOURCE_FOOD - casilla] : '\0';
}

int orden_de_tecla(const play_game *g, int tecla)
{
	int casillas[EE_PLAY_ORDENES], n = hud_lista_ordenes(g, casillas), i;

	for (i = 0; i < n; i++)
		if (hud_tecla_en_minuscula(tecla_de_orden(casillas[i])) == tecla)
			return casillas[i];
	return -1;
}

int orden_elegida(const play_game *g, int casilla)
{
	const ee_sk_match *m = &g->skirmish;
	int sel[EE_SK_MAX_ENTITIES];
	size_t n, i;

	if (poderes_es_casilla(casilla))
		return poderes_elegida(g, casilla);
	if (religion_es_casilla(casilla))
		return g->modo_marcha == EE_PLAY_MODO_CALAMIDAD + EE_PLAY_CASILLA_CALAMIDAD - casilla;
	n = casilla == EE_PLAY_CASILLA_BAJA ? 0 : barcos_elegidos(g, 1, sel);
	for (i = 0; i < n; i++)
		if (m->entities[sel[i]].comercio_trae != (uint32_t)(EE_PLAY_CASILLA_TRAE - casilla))
			return 0;
	return n > 0;
}

int estado_orden(const play_game *g, int casilla, char *motivo, size_t n)
{
	const ee_sk_match *m = &g->skirmish;
	int sel[EE_SK_MAX_ENTITIES], dentro = 0, edificio = 0;
	size_t van, i;

	if (poderes_es_casilla(casilla))
		return poderes_estado(g, casilla, motivo, n);
	if (religion_es_casilla(casilla))
		return religion_estado_casilla(g, casilla, motivo, n);
	if (casilla != EE_PLAY_CASILLA_BAJA)
		return EE_PLAY_ORDEN_LISTA;
	van = barcos_elegidos(g, 0, sel);
	for (i = 0; i < van; i++)
		if (m->entities[sel[i]].dentro) {
			dentro++;
			/* sin sitio en la poblacion no sale nadie de una fortaleza */
			edificio += m->entities[sel[i]].type_id == EE_SK_FORTRESS_ID;
		}
	if (dentro && (edificio < dentro || ee_sk_population(m, mi_equipo) +
		ee_sk_queue_population(m, mi_equipo) < ee_sk_pop_cap(m, mi_equipo)))
		return EE_PLAY_ORDEN_LISTA;
	snprintf(motivo, n, dentro ? "No hay sitio en la poblaci\xf3n: nadie puede salir" :
		"No lleva a nadie: selecciona tropas y clic derecho en \xe9l");
	return EE_PLAY_ORDEN_ESPERA;
}

void ayuda_orden(const play_game *g, int casilla, char *titulo, size_t n_titulo, char lineas[2][160])
{
	const ee_sk_match *m = &g->skirmish;
	uint32_t r = (uint32_t)(EE_PLAY_CASILLA_TRAE - casilla);
	int sel[EE_SK_MAX_ENTITIES] = { 0 }, decimas;
	size_t n, i;

	lineas[0][0] = lineas[1][0] = '\0';
	if (poderes_es_casilla(casilla)) {
		poderes_ayuda(g, casilla, titulo, n_titulo, lineas);
		return;
	}
	if (religion_es_casilla(casilla)) {
		religion_ayuda(g, casilla, titulo, n_titulo, lineas);
		return;
	}
	if (casilla == EE_PLAY_CASILLA_BAJA) {
		if (barcos_elegidos(g, 0, sel) && m->entities[sel[0]].building) {
			snprintf(titulo, n_titulo, "Salir todos");
			if (m->entities[sel[0]].type_id == EE_SK_TELEPORTER_ID)
				snprintf(lineas[0], sizeof lineas[0],
					"Clic derecho en tierra explorada: aparecer all\xed");
			else
				snprintf(lineas[0], sizeof lineas[0], "Salen los que quepan en la poblaci\xf3n");
			return;
		}
		if (m->entities[sel[0]].aire) {
			snprintf(titulo, n_titulo, "Bajar aqu\xed");
			snprintf(lineas[0], sizeof lineas[0], "En la tierra libre m\xe1s cercana");
			snprintf(lineas[1], sizeof lineas[1], "Clic derecho en tierra: ir a dejarlos all\xed");
			return;
		}
		snprintf(titulo, n_titulo, "Desembarcar aqu\xed");
		snprintf(lineas[0], sizeof lineas[0], "En la orilla m\xe1s cercana al barco");
		snprintf(lineas[1], sizeof lineas[1], "Clic derecho en tierra: ir a desembarcar all\xed");
		return;
	}
	snprintf(titulo, n_titulo, "Traer %s", hud_recurso[r]);
	n = barcos_elegidos(g, 1, sel);
	for (i = 0; i < n; i++) {
		ee_sk_entity e = m->entities[sel[i]];
		ee_sk_ruta ruta;

		e.comercio_trae = r;
		if (!ee_sk_trade_route(m, &e, &ruta))
			continue;
		decimas = (int)(ruta.por_minuto * 10.0f + 0.5f);
		snprintf(lineas[0], sizeof lineas[0], "%d en cada viaje: %d,%d por minuto y barco",
			(int)(ruta.viaje + 0.5f), decimas / 10, decimas % 10);
		snprintf(lineas[1], sizeof lineas[1], "Cambia en la siguiente carga");
		return;
	}
	snprintf(lineas[0], sizeof lineas[0], "Clic derecho en otro puerto tuyo: abrir la ruta");
}

int accion_orden(play_game *g, int casilla, char *aviso, size_t n_aviso)
{
	const ee_sk_match *m = &g->skirmish;
	int sel[EE_SK_MAX_ENTITIES], van;
	size_t n;

	if (poderes_es_casilla(casilla))
		return poderes_accion(g, casilla, aviso, n_aviso);
	if (religion_es_casilla(casilla)) {
		religion_elige(g, casilla);
		aviso[0] = '\0';
		return 0;
	}
	if (casilla == EE_PLAY_CASILLA_BAJA) {
		n = barcos_elegidos(g, 0, sel);
		van = manda_orden(g, &(ee_orden){ .que = EE_ORD_BAJA, .a = 1, .sel = sel, .n = n }, NULL);
		snprintf(aviso, n_aviso, n && m->entities[sel[0]].building ? "Saliendo" : "Desembarcando");
		return van > 0 ? 0 : -1;
	}
	n = barcos_elegidos(g, 1, sel);
	van = manda_a(g, EE_ORD_TRAE, sel, n, EE_PLAY_CASILLA_TRAE - casilla);
	snprintf(aviso, n_aviso, "%s %s desde la siguiente carga", van == 1 ? "Traer\xe1" :
		"Traer\xe1n", hud_recurso[EE_PLAY_CASILLA_TRAE - casilla]);
	return van > 0 ? 0 : -1;
}

const char *const hangar_clase[EE_SK_AIRE_CLASES] = {
	"Cazas y cazabombarderos", "Bombarderos", "Bombarderos nucleares"
};
const uint32_t hangar_color[EE_SK_AIRE_CLASES] = { 0x5fc4f0u, 0xf5b84bu, 0xf0705fu };

static void hangar_avisa(play_game *g, int error, const char *texto)
{
	snprintf(g->aviso, sizeof g->aviso, "%s", texto);
	g->aviso_error = error;
	muestra_aviso(g);
}

void hangar_saca(play_game *g, int base, int clase, int uno)
{
	const ee_orden o = { .que = EE_ORD_DESPEGA, .a = clase, .b = uno ? 1 : 0, .sel = &base, .n = 1 };
	ee_orden_resultado r;
	char texto[128];

	if (!manda_orden(g, &o, &r)) {
		snprintf(texto, sizeof texto, "%s: no hay ninguno en el hangar que pueda salir",
			hangar_clase[clase]);
		hangar_avisa(g, 1, texto);
		return;
	}
	snprintf(texto, sizeof texto, "%s: %d %s del hangar", hangar_clase[clase], r.valor,
		r.valor == 1 ? "sale" : "salen");
	hangar_avisa(g, 0, texto);
}

void hangar_pide_reunion(play_game *g, int clase)
{
	g->modo_poblar = 0;
	g->aviso_ms = 0;
	g->modo_marcha = EE_PLAY_MODO_AIRE + clase;
}

int hangar_modo(int modo)
{
	return modo >= EE_PLAY_MODO_AIRE && modo <= EE_PLAY_MODO_CAZAS;
}

/* Los cazas propios elegidos, en `sel`. */
static size_t cazas_elegidos(const play_game *g, int *sel)
{
	const ee_sk_match *m = &g->skirmish;
	size_t i, n = 0;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].selected && m->entities[i].team == mi_equipo &&
			ee_sk_plane_class(m, m->entities[i].type_id) == EE_SK_AIRE_CAZA)
			sel[n++] = (int)i;
	return n;
}

int cazas_piden_reunion(play_game *g)
{
	int sel[EE_SK_MAX_ENTITIES];

	if (!cazas_elegidos(g, sel))
		return 0;
	hangar_pide_reunion(g, EE_SK_AIRE_CLASES);
	return 1;
}

/* El clic del punto de reunion propio de los cazas; sobre una base, se quita. */
static void cazas_reunen(play_game *g, float x, float y, int encima)
{
	int sel[EE_SK_MAX_ENTITIES], quita = ee_sk_is_air_base(&g->skirmish, encima);
	const ee_orden o = { .que = EE_ORD_REUNION, .a = -1, .b = quita, .x = x, .y = y, .sel = sel,
		.n = cazas_elegidos(g, sel) };

	if (!manda_orden(g, &o, NULL))
		hangar_avisa(g, 1, "Hacen falta cazas con aeropuerto o portaaviones");
	else
		hangar_avisa(g, 0, quita ? "Sin punto de reuni\xf3n propio" : "Punto de reuni\xf3n propio");
}

void hangar_reune(play_game *g, int modo, float x, float y, int encima)
{
	const ee_sk_match *m = &g->skirmish;
	int sel[EE_SK_MAX_ENTITIES], clase = modo - EE_PLAY_MODO_AIRE;
	ee_orden o = { .que = EE_ORD_REUNION_AIRE, .a = clase, .x = x, .y = y, .sel = sel };
	char texto[128];
	size_t i;

	if (modo == EE_PLAY_MODO_CAZAS) {
		cazas_reunen(g, x, y, encima);
		return;
	}
	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].selected && m->entities[i].team == mi_equipo &&
			ee_sk_is_air_base(m, (int)i))
			sel[o.n++] = (int)i;
	o.b = encima >= 0 && m->entities[encima].selected && ee_sk_is_air_base(m, encima);
	if (!manda_orden(g, &o, NULL)) {
		hangar_avisa(g, 1, "Hace falta un aeropuerto o un portaaviones elegido");
		return;
	}
	snprintf(texto, sizeof texto, o.b ? "%s: sin punto de reuni\xf3n" : "%s: punto de reuni\xf3n",
		hangar_clase[clase]);
	hangar_avisa(g, 0, texto);
}

/* Con aeropuertos o portaaviones elegidos, pasa la seleccion a sus aviones. -1 si no hay ninguno
 * elegido; si no, cuantos aviones hay. */
int elige_aviones_de_a_bordo(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	int n = 0, bases = 0;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		bases += e->team == mi_equipo && e->selected && ee_sk_is_air_base(m, (int)i);
	}
	if (!bases)
		return -1;
	/* primero los aviones, mirando a sus bases; despues se sueltan las bases */
	for (i = 0; i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];

		if (!e->alive || e->team != mi_equipo || !e->aire || e->base < 0)
			continue;
		e->selected = m->entities[e->base].selected && ee_sk_is_air_base(m, e->base);
		n += e->selected;
	}
	for (i = 0; n && i < m->n_entities; i++)
		if (!m->entities[i].aire)
			m->entities[i].selected = 0;
	return n;
}

/* Lo que ha pasado al pedir una ruta para los barcos de `sel`. */
void avisa_ruta(play_game *g, const int *sel, size_t n, const ee_orden_resultado *r)
{
	static const char *const motivos[] = {
		"", "Hace falta otro puerto tuyo", "Con ese puerto no se puede comerciar",
		"Los barcos no pueden ir por agua de un puerto a otro",
		"Los puertos est\xe1n demasiado cerca para comerciar"
	};
	const ee_sk_match *m = &g->skirmish;
	size_t i;

	if (r->hecha) {
		ee_sk_ruta ruta = { 0 };

		for (i = 0; i < n; i++)
			if (ee_sk_trade_route(m, &m->entities[sel[i]], &ruta))
				break;
		snprintf(g->aviso, sizeof g->aviso, "Ruta de %d celdas: cada viaje trae %d de %s",
			(int)(ruta.celdas + 0.5f), (int)(ruta.viaje + 0.5f),
			i < n ? hud_recurso[m->entities[sel[i]].comercio_trae] : "");
	} else {
		snprintf(g->aviso, sizeof g->aviso, "%s", motivos[r->motivo]);
	}
	g->aviso_error = !r->hecha;
}

/* 1 si el clic en la entidad propia `cual` era para un barco: subir a un transporte o abrir
 * una ruta. Deja el aviso escrito. */
int clic_en_barcos(play_game *g, const int *sel, size_t n, int cual)
{
	ee_sk_match *m = &g->skirmish;
	const ee_sk_entity *o = &m->entities[cual];
	ee_orden_resultado r;
	int van;
	size_t i, tierra = 0;

	for (i = 0; i < n; i++)
		tierra += !ee_sk_is_vessel(m, &m->entities[sel[i]]) && !m->entities[sel[i]].aire;
	if (tierra && ee_sk_transport_slots(m, o)) {
		const char *va = o->building ? "va a entrar" : "va a subir";
		const char *van_a = o->building ? "van a entrar" : "van a subir";

		van = manda_a(g, EE_ORD_SUBE, sel, n, cual);
		if (van && (size_t)van < tierra)
			snprintf(g->aviso, sizeof g->aviso, "%d %s; los dem\xe1s no caben (%d plazas)", van,
				van == 1 ? va : van_a, ee_sk_transport_slots(m, o));
		else if (van)
			snprintf(g->aviso, sizeof g->aviso, "%d %s", van, van == 1 ? va : van_a);
		else if (o->building)
			snprintf(g->aviso, sizeof g->aviso, "No caben: %d plazas ocupadas de %d", o->dentro,
				ee_sk_transport_slots(m, o));
		else
			snprintf(g->aviso, sizeof g->aviso, o->dentro < ee_sk_transport_slots(m, o) ?
				"El transporte no puede llegar a donde est\xe1n" : "El transporte est\xe1 lleno");
		g->aviso_error = !van;
		return 1;
	}
	if (o->type_id != EE_SK_DOCK_ID || !barcos_elegidos(g, 1, NULL))
		return 0;
	(void)manda_orden(g, &(ee_orden){ .que = EE_ORD_COMERCIA, .a = cual, .sel = sel, .n = n }, &r);
	if (g->red) /* se avisa al hacerse: orden_hecha */
		g->aviso[0] = '\0';
	else
		avisa_ruta(g, sel, n, &r);
	return 1;
}

/* Con un teletransportador elegido y gente dentro, el clic derecho los manda alli. 0 si el
 * clic no era para eso. */
int clic_teletransporte(play_game *g, float x, float y)
{
	static const char *const motivo[] = { "", "Aqu\xed no se puede", "",
		"Al teletransportador le falta poder", "Solo a tierra explorada" };
	const ee_sk_match *m = &g->skirmish;
	int sel[EE_SK_MAX_ENTITIES], estado = EE_SK_TELE_VACIO;
	size_t n = barcos_elegidos(g, 0, sel), i;

	for (i = 0; i < n && estado != EE_SK_TELE_OK; i++)
		if (m->entities[sel[i]].type_id == EE_SK_TELEPORTER_ID && m->entities[sel[i]].dentro > 0)
			estado = ee_sk_teleport_state(m, mi_equipo, sel[i], x, y);
	if (estado == EE_SK_TELE_VACIO)
		return 0;
	if (estado == EE_SK_TELE_OK && manda_orden(g, &(ee_orden){ .que = EE_ORD_BAJA, .x = x, .y = y,
		.sel = sel, .n = n }, NULL)) {
		snprintf(g->aviso, sizeof g->aviso, "Teletransportados");
		g->aviso_error = 0;
	} else {
		snprintf(g->aviso, sizeof g->aviso, "%s", motivo[estado == EE_SK_TELE_OK ? 1 : estado]);
		g->aviso_error = 1;
	}
	muestra_aviso(g);
	return 1;
}

/* Manda a desembarcar a los transportes cargados si el punto esta en tierra. Devuelve cuantos
 * de `sel` quedan por mandar, que deja al principio. */
size_t desembarcan_los_cargados(play_game *g, int *sel, size_t n, float x, float y, int modo)
{
	ee_sk_match *m = &g->skirmish;
	int cargados[EE_SK_MAX_ENTITIES];
	size_t van = 0, quedan = 0, i;

	if (modo == EE_SK_MODO_PATRULLA || !ee_sk_is_land(m, x, y))
		return n;
	for (i = 0; i < n; i++) {
		const ee_sk_entity *e = &m->entities[sel[i]];

		if (e->dentro > 0 && ee_sk_transport_slots(m, e))
			cargados[van++] = sel[i];
		else
			sel[quedan++] = sel[i];
	}
	if (!van)
		return n;
	(void)manda_orden(g, &(ee_orden){ .que = EE_ORD_BAJA, .b = modo, .x = x, .y = y, .sel = cargados,
		.n = van }, NULL);
	return quedan;
}

/* Lo que hace un barco que no es de guerra. 0 si es otra cosa. */
int texto_barco(const ee_sk_match *m, const ee_sk_entity *e, char *buf, size_t n)
{
	const char *que = e->carga_tipo <= EE_RESOURCE_IRON ? hud_recurso[e->carga_tipo] : "";

	switch (e->state) {
	case EE_SK_BOARD:
		snprintf(buf, n, "Va a subir a un transporte");
		return 1;
	case EE_SK_UNLOAD:
		snprintf(buf, n, e->ronda_va ? "Desembarcando" : "Va a desembarcar");
		return 1;
	case EE_SK_TRADE:
		if (e->reloj > 0.0f)
			snprintf(buf, n, e->comercio_va ? "Cargando %s" : "Descargando %s",
				e->comercio_va ? hud_recurso[e->comercio_trae] : que);
		else if (e->comercio_va)
			snprintf(buf, n, "En ruta: va a por %s", hud_recurso[e->comercio_trae]);
		else
			snprintf(buf, n, "En ruta: trae %d de %s", (int)(e->carga + 0.5f), que);
		return 1;
	default:
		if (e->state != EE_SK_IDLE || !ee_sk_is_merchant(e))
			return 0;
		if (e->carga > 0.0f)
			snprintf(buf, n, "Sin ruta, con %d de %s", (int)(e->carga + 0.5f), que);
		else
			snprintf(buf, n, "Sin ruta: elige otro puerto");
		(void)m;
		return 1;
	}
}

/* Las dos lineas del panel de un transporte o de un mercante, en lugar de sus armas. Devuelve
 * cuantas son. */
int lineas_barco(const ee_sk_match *m, const ee_sk_entity *e, char lineas[2][160])
{
	int plazas = ee_sk_transport_slots(m, e), decimas;
	ee_sk_ruta ruta;

	lineas[0][0] = lineas[1][0] = '\0';
	if (plazas) {
		snprintf(lineas[0], sizeof lineas[0], "A bordo %d de %d", e->dentro, plazas);
		snprintf(lineas[1], sizeof lineas[1], e->dentro ? "B: desembarcar aqu\xed" :
			"Tropas y clic derecho en \xe9l: subir");
		if (e->building) {
			snprintf(lineas[0], sizeof lineas[0], "Dentro %d de %d plazas", e->dentro, plazas);
			if (e->type_id == EE_SK_TELEPORTER_ID)
				snprintf(lineas[1], sizeof lineas[1], "Poder %d de %d%s", (int)e->poder,
					(int)EE_SK_TELE_PODER, e->dentro ? "   Clic derecho: enviar" : "");
			else
				snprintf(lineas[1], sizeof lineas[1], e->dentro ? "B: salir todos" :
					"Tropas y clic derecho en \xe9l: entrar");
		}
		return 2;
	}
	if (!ee_sk_is_merchant(e))
		return 0;
	if (!ee_sk_trade_route(m, e, &ruta)) {
		snprintf(lineas[0], sizeof lineas[0], "Traer\xe1 %s", hud_recurso[e->comercio_trae]);
		return 1;
	}
	decimas = (int)(ruta.por_minuto * 10.0f + 0.5f);
	snprintf(lineas[0], sizeof lineas[0], "%s: %d por viaje, %d,%d por minuto",
		hud_recurso[e->comercio_trae], (int)(ruta.viaje + 0.5f), decimas / 10, decimas % 10);
	lineas[0][0] = (char)(lineas[0][0] - 'a' + 'A');
	snprintf(lineas[1], sizeof lineas[1], "Ruta de %d celdas, %d %s", (int)(ruta.celdas + 0.5f),
		ruta.barcos, ruta.barcos == 1 ? "barco" : "barcos");
	return 2;
}

/* Avisa de las rutas que se han quedado sin uno de sus puertos. 1 si ha escrito el aviso. */
int vigila_rutas(play_game *g)
{
	const ee_sk_match *m = &g->skirmish;

	if (m->rutas_cortadas[mi_equipo] == g->rutas_cortadas)
		return 0;
	g->rutas_cortadas = m->rutas_cortadas[mi_equipo];
	snprintf(g->aviso, sizeof g->aviso, m->ruta_corte[mi_equipo] == EE_SK_RUTA_OK ?
		"Una ruta ha perdido un puerto: el mercante sigue con otro" :
		"Un mercante se ha quedado sin ruta: no tiene otro puerto");
	g->aviso_error = 1;
	return 1;
}
