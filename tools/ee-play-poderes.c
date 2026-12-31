/* SPDX-License-Identifier: GPL-3.0-only */
/* Los poderes de civilizacion en ee-play; ver ee-play-poderes.h. */
#include "ee-play-poderes.h"
#include "ee-play-hud.h"
#include "ee-play-religion.h"
#include "ee-play-sonido.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

const uint32_t poderes_fila_boton[PODERES_BOTONES] = {
	1500, 1501, 1502, 1503, 1504, 1505, 1506, 1507, 1344, 40, 20
};

/* Las tres ultimas pueden salir a la vez que las de los religiosos y los robots: la que ya tenga
 * otra no sale. */
static const char teclas[PODERES_BOTONES + 1] = "ZXCVBNM,SFC";
static const int se_cambia[4] = { EE_RESOURCE_FOOD, EE_RESOURCE_WOOD, EE_RESOURCE_STONE, EE_RESOURCE_IRON };

/* Lo que ya se ha contado al jugador. */
static struct {
	unsigned robos;
	unsigned char parado[EE_SK_MAX_ENTITIES];
} visto;

/* ----------------------------------------------------------------- casillas */

static int casilla_de(int boton)
{
	return boton == PODERES_FANATISMO ? EE_PLAY_CASILLA_FANATISMO :
		boton == PODERES_CONVIERTE ? EE_PLAY_CASILLA_CONVIERTE : EE_PLAY_CASILLA_PODER - boton;
}

int poderes_boton(int casilla)
{
	return casilla == EE_PLAY_CASILLA_FANATISMO ? PODERES_FANATISMO :
		casilla == EE_PLAY_CASILLA_CONVIERTE ? PODERES_CONVIERTE : EE_PLAY_CASILLA_PODER - casilla;
}

int poderes_es_casilla(int casilla)
{
	return casilla == EE_PLAY_CASILLA_FANATISMO || casilla == EE_PLAY_CASILLA_CONVIERTE || (casilla <= EE_PLAY_CASILLA_PODER &&
		casilla >= EE_PLAY_CASILLA_PODER - PODERES_SABOTAJE);
}

char poderes_tecla(int casilla)
{
	return poderes_es_casilla(casilla) ? teclas[poderes_boton(casilla)] : '\0';
}

const char *poderes_titulo(int casilla)
{
	return poderes_boton(casilla) < PODERES_SABOTAJE ? "Comprar y vender" : "Habilidades";
}

/* Los seleccionados del jugador, todos. */
static size_t elegidos(const play_game *g, int *sel)
{
	const ee_sk_match *m = &g->skirmish;
	size_t i, n = 0;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].team == mi_equipo && m->entities[i].selected)
			sel[n++] = (int)i;
	return n;
}

/* De los que solo convierten si se les manda. */
static int es_cruzado(const ee_sk_match *m, const ee_sk_entity *e)
{
	return !e->building && ee_sk_power_of(e->type_id) == EE_CIV_PODER_CRUZADOS &&
		ee_sk_is_priest(m, e->type_id);
}

int poderes_hay_cruzados(const ee_sk_match *m, const int *sel, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++)
		if (es_cruzado(m, &m->entities[sel[i]]))
			return 1;
	return 0;
}

/* Anade la casilla si cabe y su tecla no la tiene ya otra. */
static int anade(int casillas[EE_PLAY_ORDENES], int n, int boton)
{
	int k;

	for (k = 0; k < n; k++)
		if (tecla_de_orden(casillas[k]) == teclas[boton])
			return n;
	if (n < EE_PLAY_ORDENES)
		casillas[n++] = casilla_de(boton);
	return n;
}

int poderes_casillas(const play_game *g, int casillas[EE_PLAY_ORDENES], int n)
{
	const ee_sk_match *m = &g->skirmish;
	int sel[EE_SK_MAX_ENTITIES], mercado = 0, sabotea = 0, fanaticos = 0, cruzados = 0, k;
	size_t van = elegidos(g, sel), i;

	if (!m->civs)
		return n;
	for (i = 0; i < van; i++) {
		const ee_sk_entity *e = &m->entities[sel[i]];

		mercado |= e->type_id == EE_SK_MERCADO_ID && !e->under_construction;
		sabotea |= ee_sk_sabotage_state(m, e, -1) != EE_SK_SABOTEA_NO;
		cruzados |= es_cruzado(m, e);
		/* los que ya lo estan tambien, para que la casilla no salga y se vaya */
		fanaticos |= ee_sk_can_fanatic(m, e) || e->fanatico > 0.0f;
	}
	if (mercado && !n) {
		for (k = PODERES_COMPRA; k < PODERES_SABOTAJE; k++)
			casillas[n++] = casilla_de(k);
		return n;
	}
	if (sabotea)
		n = anade(casillas, n, PODERES_SABOTAJE);
	if (fanaticos)
		n = anade(casillas, n, PODERES_FANATISMO);
	if (cruzados)
		n = anade(casillas, n, PODERES_CONVIERTE);
	return n;
}

int poderes_elegida(const play_game *g, int casilla)
{
	return poderes_boton(casilla) == PODERES_SABOTAJE ? g->modo_marcha == EE_PLAY_MODO_SABOTAJE :
		poderes_boton(casilla) == PODERES_CONVIERTE && g->modo_marcha == EE_PLAY_MODO_CONVIERTE;
}

int poderes_estado(const play_game *g, int casilla, char *motivo, size_t n)
{
	const ee_sk_match *m = &g->skirmish;
	int sel[EE_SK_MAX_ENTITIES], boton = poderes_boton(casilla), vende, recurso;
	size_t van, i;
	float mas = 0.0f;

	if (boton < PODERES_SABOTAJE) {
		vende = boton >= PODERES_VENDE;
		recurso = se_cambia[boton % PODERES_VENDE];
		switch (ee_sk_market_state(m, mi_equipo, recurso, vende)) {
		case EE_SK_MERCADO_OK: return EE_PLAY_ORDEN_LISTA;
		case EE_SK_MERCADO_FALTA:
			if (vende)
				snprintf(motivo, n, "No tienes %d de %s", EE_SK_LOTE, hud_recurso[recurso]);
			else
				snprintf(motivo, n, "Falta oro: cuesta %d",
					(int)ceilf(ee_sk_market_price(m, mi_equipo, recurso, 0)));
			return EE_PLAY_ORDEN_SIN_RECURSOS;
		default:
			snprintf(motivo, n, "Hace falta un mercado terminado");
			return EE_PLAY_ORDEN_ESPERA;
		}
	}
	if (boton == PODERES_CONVIERTE)
		return EE_PLAY_ORDEN_LISTA; /* si les falta poder, van y lo reunen */
	van = elegidos(g, sel);
	for (i = 0; i < van; i++) {
		const ee_sk_entity *e = &m->entities[sel[i]];

		if (boton == PODERES_FANATISMO) {
			if (ee_sk_can_fanatic(m, e))
				return EE_PLAY_ORDEN_LISTA;
			continue;
		}
		if (ee_sk_sabotage_state(m, e, -1) == EE_SK_SABOTEA_OK)
			return EE_PLAY_ORDEN_LISTA;
		if (ee_sk_sabotage_state(m, e, -1) == EE_SK_SABOTEA_SIN_PODER)
			mas = fmaxf(mas, e->poder);
	}
	if (boton == PODERES_FANATISMO)
		snprintf(motivo, n, "Ya son fan\xe1ticos, o les queda muy poca vida");
	else
		snprintf(motivo, n, "A\xfan no ha reunido bastante poder: tiene %d", (int)mas);
	return EE_PLAY_ORDEN_ESPERA;
}

void poderes_ayuda(const play_game *g, int casilla, char *titulo, size_t n_titulo, char lineas[2][160])
{
	const ee_sk_match *m = &g->skirmish;
	int boton = poderes_boton(casilla), vende, recurso;

	if (boton < PODERES_SABOTAJE) {
		vende = boton >= PODERES_VENDE;
		recurso = se_cambia[boton % PODERES_VENDE];
		snprintf(titulo, n_titulo, "%s %s", vende ? "Vender" : "Comprar", hud_recurso[recurso]);
		snprintf(lineas[0], sizeof lineas[0], vende ? "%d de %s por %d de oro" :
			"%d de %s: cuesta %d de oro", EE_SK_LOTE, hud_recurso[recurso],
			(int)(ee_sk_market_price(m, mi_equipo, recurso, vende) + 0.5f));
		snprintf(lineas[1], sizeof lineas[1], vende ? "Cada venta lo abarata; con el tiempo vuelve a su "
			"precio" : "Cada compra lo encarece; con el tiempo vuelve a su precio");
	} else if (boton == PODERES_FANATISMO) {
		snprintf(titulo, n_titulo, "Fanatismo");
		snprintf(lineas[0], sizeof lineas[0], "Hacen un %d %% m\xe1s de da\xf1o durante %d s",
			(int)(100.0f * EE_SK_FANATICO_DANO + 0.5f), (int)EE_SK_FANATICO_DURA);
		snprintf(lineas[1], sizeof lineas[1], "Pierden el %d %% de su vida m\xe1xima",
			(int)(100.0f * EE_SK_FANATICO_VIDA + 0.5f));
	} else if (boton == PODERES_CONVIERTE) {
		snprintf(titulo, n_titulo, "Convertir");
		snprintf(lineas[0], sizeof lineas[0], "Se se\xf1" "ala a quien. Con el clic derecho atacan");
		snprintf(lineas[1], sizeof lineas[1], "Necesitan haber reunido poder");
	} else {
		snprintf(titulo, n_titulo, "Sabotear un edificio");
		snprintf(lineas[0], sizeof lineas[0], "SAS: le ponen una carga que estalla sola");
		snprintf(lineas[1], sizeof lineas[1], "Ciberninjas: lo dejan parado un rato, desde lejos");
	}
}

int poderes_accion(play_game *g, int casilla, char *aviso, size_t n_aviso)
{
	const ee_sk_match *m = &g->skirmish;
	int sel[EE_SK_MAX_ENTITIES], boton = poderes_boton(casilla), vende, recurso, oro;
	size_t n = elegidos(g, sel);
	int van;

	if (boton == PODERES_SABOTAJE || boton == PODERES_CONVIERTE) {
		g->modo_poblar = 0;
		g->modo_marcha = boton == PODERES_SABOTAJE ? EE_PLAY_MODO_SABOTAJE : EE_PLAY_MODO_CONVIERTE;
		aviso[0] = '\0';
		return 0;
	}
	if (boton == PODERES_FANATISMO) {
		van = manda_a(g, EE_ORD_FANATISMO, sel, n, 0);
		snprintf(aviso, n_aviso, "%d %s fanatismo", van, van == 1 ? "pelea con" : "pelean con");
		return van > 0 ? 0 : -1;
	}
	vende = boton >= PODERES_VENDE;
	recurso = se_cambia[boton % PODERES_VENDE];
	oro = (int)(ee_sk_market_price(m, mi_equipo, recurso, vende) + 0.5f);
	if (!manda_orden(g, &(ee_orden){ .que = EE_ORD_CAMBIA, .a = recurso, .b = vende }, NULL))
		return -1;
	snprintf(aviso, n_aviso, vende ? "Vendes %d de %s por %d de oro" : "Compras %d de %s por %d de oro",
		EE_SK_LOTE, hud_recurso[recurso], oro);
	return 0;
}

int poderes_modo(int modo)
{
	return modo == EE_PLAY_MODO_SABOTAJE || modo == EE_PLAY_MODO_CONVIERTE;
}

const char *poderes_texto_modo(int modo)
{
	return modo == EE_PLAY_MODO_CONVIERTE ? "Convertir: clic en un enemigo (derecho o Esc cancela)" :
		"Sabotear: clic en un edificio enemigo (derecho o Esc cancela)";
}

/* De `sel` se quedan los que convierten. */
static size_t predicadores(const play_game *g, int *sel, size_t n, int edificios)
{
	const ee_sk_match *m = &g->skirmish;
	size_t i, van = 0;

	for (i = 0; i < n; i++)
		if (m->entities[sel[i]].building == edificios && ee_sk_is_priest(m, m->entities[sel[i]].type_id))
			sel[van++] = sel[i];
	return van;
}

static void convierte(play_game *g, int blanco)
{
	const ee_sk_match *m = &g->skirmish;
	int sel[EE_SK_MAX_ENTITIES], van;
	size_t n = predicadores(g, sel, elegidos(g, sel), 0);

	if (!n || blanco < 0 || !ee_sk_enemigos(m, mi_equipo, m->entities[blanco].team)) {
		snprintf(g->aviso, sizeof g->aviso, "Se\xf1" "ala a un enemigo para convertirlo");
		g->aviso_error = 1;
		muestra_aviso(g);
		return;
	}
	van = manda_a(g, EE_ORD_CONVIERTE, sel, n, blanco);
	if (van) {
		snprintf(g->aviso, sizeof g->aviso, "%d %s a convertir: %s", van, van == 1 ? "va" : "van",
			hud_nombre_objeto(m, m->entities[blanco].type_id));
		g->aviso_error = 0;
		muestra_aviso(g);
	} else {
		religion_avisa_conversion(g, sel, n, blanco);
	}
}

int poderes_torres(play_game *g, int blanco)
{
	const ee_sk_match *m = &g->skirmish;
	int sel[EE_SK_MAX_ENTITIES];
	size_t n = predicadores(g, sel, elegidos(g, sel), 1);

	if (!n || blanco < 0 || !ee_sk_enemigos(m, mi_equipo, m->entities[blanco].team))
		return 0;
	(void)manda_a(g, EE_ORD_ATACA, sel, n, blanco);
	if (!g->red) /* en red se avisa al hacerse: orden_hecha */
		poderes_avisa_torres(g, sel, n, blanco);
	return 1;
}

void poderes_avisa_torres(play_game *g, const int *sel, size_t n, int blanco)
{
	const ee_sk_match *m = &g->skirmish;
	int torre = -1;
	size_t i;

	for (i = 0; i < n; i++) {
		const ee_sk_entity *e = &m->entities[sel[i]];

		if ((size_t)sel[i] >= m->n_entities || !e->alive || !e->building ||
			!ee_sk_is_priest(m, e->type_id))
			return;
		torre = sel[i];
		if (e->state == EE_SK_CONVERT && e->target == blanco)
			return;
	}
	if (torre < 0 || blanco < 0 || (size_t)blanco >= m->n_entities)
		return;
	if (ee_sk_convert_state(m, torre, blanco) == EE_CONV_SE_PUEDE) {
		snprintf(g->aviso, sizeof g->aviso, "La torre no llega hasta ah\xed");
		g->aviso_error = 1;
		muestra_aviso(g);
	} else {
		religion_avisa_conversion(g, sel, n, blanco);
	}
}

void poderes_apunta(play_game *g, int modo, int blanco)
{
	static const char *const motivos[] = {
		"", "Selecciona antes comandos SAS o ciberninjas",
		"Se\xf1" "ala un edificio enemigo que siga funcionando", "A\xfan no han reunido bastante poder"
	};
	const ee_sk_match *m = &g->skirmish;
	int sel[EE_SK_MAX_ENTITIES], estado = EE_SK_SABOTEA_NO, uno, van = 0;
	size_t n = elegidos(g, sel), i;

	if (modo == EE_PLAY_MODO_CONVIERTE) {
		convierte(g, blanco);
		return;
	}
	if (blanco >= 0 && n)
		van = manda_a(g, EE_ORD_SABOTEA, sel, n, blanco);
	for (i = 0; !van && i < n; i++) {
		uno = blanco < 0 ? EE_SK_SABOTEA_BLANCO : ee_sk_sabotage_state(m, &m->entities[sel[i]], blanco);
		estado = uno == EE_SK_SABOTEA_NO ? estado : uno;
	}
	if (van)
		snprintf(g->aviso, sizeof g->aviso, "%d %s a sabotear: %s", van, van == 1 ? "va" : "van",
			hud_nombre_objeto(m, m->entities[blanco].type_id));
	else
		snprintf(g->aviso, sizeof g->aviso, "%s", motivos[estado]);
	g->aviso_error = !van;
	muestra_aviso(g);
}

/* -------------------------------------------------------------- boton suelto */

/* El edificio elegido que puede tener la fabricacion inmediata, o -1. */
static int edificio_inmediato(const play_game *g)
{
	int cual = hud_construye(g) ? -1 : hud_edificio(g);

	return cual >= 0 && ee_sk_instant_state(&g->skirmish, mi_equipo, cual) != EE_SK_INMEDIATA_NO ? cual : -1;
}

/* Ciudadanos elegidos, si se pueden alistar. */
static size_t reclutas(const play_game *g, int *sel)
{
	const ee_sk_match *m = &g->skirmish;
	size_t todos = elegidos(g, sel), i, n = 0;

	if (!hud_construye(g) || ee_sk_enlist_state(m, mi_equipo, NULL) == EE_SK_ALISTA_NO)
		return 0;
	for (i = 0; i < todos; i++)
		if (m->entities[sel[i]].type_id == EE_SK_CITIZEN_ID ||
			ee_sk_is_builder(m, &m->entities[sel[i]]))
			sel[n++] = sel[i];
	return n;
}

/* El Capitolio elegido que puede ocultar su zona, o -1. */
static int capitolio(const play_game *g)
{
	const ee_sk_match *m = &g->skirmish;
	int sel[EE_SK_MAX_ENTITIES];
	size_t n = elegidos(g, sel), i;

	if (hud_construye(g) || !ee_sk_civ_power(m, mi_equipo, EE_CIV_PODER_OCULTACION))
		return -1;
	for (i = 0; i < n; i++)
		if (ee_sk_cloak_state(m, mi_equipo, sel[i]) != EE_SK_TAPA_NO)
			return sel[i];
	return -1;
}

static void texto_alista(const ee_sk_match *m, size_t van, char *texto, size_t n)
{
	float coste[7];
	int k, usado = snprintf(texto, n, "F7  Alistar como partisanos:");

	(void)ee_sk_enlist_state(m, mi_equipo, coste);
	for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON && (size_t)usado < n; k++)
		if (coste[k] > 0.0f)
			usado += snprintf(texto + usado, n - (size_t)usado, " %d de %s", (int)coste[k],
				hud_recurso[k]);
	if ((size_t)usado < n && van > 1)
		(void)snprintf(texto + usado, n - (size_t)usado, " cada uno");
}

static int texto_suelto(const play_game *g, int cual, char *texto, size_t n)
{
	const ee_sk_match *m = &g->skirmish;
	int sel[EE_SK_MAX_ENTITIES], quien;
	size_t van;

	switch (cual) {
	case SUELTO_INMEDIATA:
		quien = edificio_inmediato(g);
		if (quien < 0)
			return 0;
		snprintf(texto, n, m->entities[quien].inmediata ? "\xd1  Fabricaci\xf3n inmediata: puesta "
			"(cuesta un %d %% m\xe1s)" : "\xd1  Fabricaci\xf3n inmediata (un %d %% m\xe1s cara)",
			(int)(100.0f * (EE_SK_INMEDIATA_RECARGO - 1.0f) + 0.5f));
		return 1;
	case SUELTO_ALISTA:
		van = reclutas(g, sel);
		if (van)
			texto_alista(m, van, texto, n);
		return van > 0;
	default:
		quien = capitolio(g);
		if (quien < 0)
			return 0;
		if (m->entities[quien].tapa > 0.0f)
			snprintf(texto, n, "Zona oculta: quedan %d s", (int)ceilf(m->entities[quien].tapa));
		else
			snprintf(texto, n, "F7  Ocultar la zona (poder %d de %d)",
				(int)m->entities[quien].poder, (int)EE_SK_TAPA_COSTE);
		return 1;
	}
}

int poderes_suelto(const play_game *g, int cual, int w, int h, hud_zona *z, char *texto, size_t n)
{
	int letra, k, debajo = 0;
	hud_geo geo;

	if (!g->skirmish.civs || !hud_geometria(g, w, h, &geo))
		return 0;
	for (k = 0; k < cual; k++)
		debajo += texto_suelto(g, k, texto, n);
	if (!texto_suelto(g, cual, texto, n))
		return 0;
	letra = 9 * geo.escala / 100;
	letra = letra < 7 ? 7 : letra;
	z->h = 2 * letra + 4;
	z->w = hud_ancho_texto(texto, letra, 1) + 2 * letra;
	z->x = geo.tarjeta.x + (geo.tarjeta.w - z->w) / 2;
	z->y = geo.tarjeta.y - (debajo + 1) * (z->h + geo.margen / 2);
	return letra;
}

static void usa_inmediata(play_game *g)
{
	const ee_sk_match *m = &g->skirmish;
	int cual = edificio_inmediato(g), pone = !m->entities[cual].inmediata;
	ee_orden_resultado r;

	(void)manda_orden(g, &(ee_orden){ .que = EE_ORD_INMEDIATA, .a = cual, .b = pone }, &r);
	if (r.valor == EE_SK_INMEDIATA_PRONTO)
		snprintf(g->aviso, sizeof g->aviso, "Hasta los %d minutos de partida no se puede",
			(int)(EE_SK_INMEDIATA_DESDE / 60.0f));
	else
		snprintf(g->aviso, sizeof g->aviso, pone ? "Fabricaci\xf3n inmediata en: %s" :
			"Fabricaci\xf3n normal en: %s", hud_nombre_objeto(m, m->entities[cual].type_id));
	g->aviso_error = !r.hecha;
}

static void usa_alista(play_game *g)
{
	int sel[EE_SK_MAX_ENTITIES], van = 0;
	size_t n = reclutas(g, sel);

	switch (ee_sk_enlist_state(&g->skirmish, mi_equipo, NULL)) {
	case EE_SK_ALISTA_EPOCA:
		snprintf(g->aviso, sizeof g->aviso, "Solo se alistan de la \xe9poca IX a la XII");
		break;
	case EE_SK_ALISTA_FALTA:
		snprintf(g->aviso, sizeof g->aviso, "Falta hierro para alistar a uno");
		break;
	default:
		van = manda_a(g, EE_ORD_ALISTA, sel, n, 0);
		snprintf(g->aviso, sizeof g->aviso, van == 1 ? "%d ciudadano pasa a ser partisano" :
			"%d ciudadanos pasan a ser partisanos", van);
		break;
	}
	g->aviso_error = van <= 0;
}

static void usa_tapa(play_game *g)
{
	int cual = capitolio(g);
	ee_orden_resultado r;

	(void)manda_orden(g, &(ee_orden){ .que = EE_ORD_TAPA, .a = cual }, &r);
	if (r.hecha)
		snprintf(g->aviso, sizeof g->aviso, "La zona queda oculta durante %d s", (int)EE_SK_TAPA_DURA);
	else if (r.valor == EE_SK_TAPA_YA)
		snprintf(g->aviso, sizeof g->aviso, "La zona ya est\xe1 oculta");
	else
		snprintf(g->aviso, sizeof g->aviso, "El Capitolio a\xfan no tiene %d de poder",
			(int)EE_SK_TAPA_COSTE);
	g->aviso_error = !r.hecha;
}

static void usa_suelto(play_game *g, int cual)
{
	static void (*const usa[SUELTOS])(play_game *) = { usa_inmediata, usa_alista, usa_tapa };

	sonido_clic();
	usa[cual](g);
	muestra_aviso(g);
}

int poderes_pulsa(play_game *g, int boton, int mx, int my, int w, int h)
{
	char texto[96];
	hud_zona z;
	int k;

	for (k = 0; k < SUELTOS; k++)
		if (poderes_suelto(g, k, w, h, &z, texto, sizeof texto) && hud_dentro(&z, mx, my)) {
			if (boton == EE_PLAY_BOTON_IZQUIERDO)
				usa_suelto(g, k);
			return 1;
		}
	return 0;
}

int poderes_pulsa_tecla(play_game *g, int tecla)
{
	char texto[96];
	int k;

	if (!g->skirmish.civs || (tecla != 0xf1 && tecla != EE_PLAY_TECLA_F7))
		return 0;
	/* la enie es la de un edificio si hay ciudadanos: solo vale para la primera */
	for (k = tecla == 0xf1 ? 0 : SUELTOS - 1; k >= 0; k--)
		if (texto_suelto(g, k, texto, sizeof texto)) {
			usa_suelto(g, k);
			return 1;
		}
	return 0;
}

void poderes_pinta(const play_game *g, ee_framebuffer *fb)
{
	const ee_sk_match *m = &g->skirmish;
	char texto[96];
	hud_zona z;
	int k, letra, quien, encima, puesta;

	for (k = 0; k < SUELTOS; k++) {
		letra = poderes_suelto(g, k, fb->width, fb->height, &z, texto, sizeof texto);
		if (!letra)
			continue;
		quien = k == SUELTO_INMEDIATA ? edificio_inmediato(g) : k == SUELTO_TAPA ? capitolio(g) : -1;
		puesta = quien >= 0 && (k == SUELTO_TAPA ? m->entities[quien].tapa > 0.0f :
			m->entities[quien].inmediata);
		encima = g->raton_dentro && hud_dentro(&z, g->raton_x, g->raton_y);
		hud_redondo(fb, z.x, z.y, z.w, z.h, z.h / 3, encima ? HUD_RELLENO_ALTO : HUD_RELLENO, 240);
		hud_contorno(fb, z.x, z.y, z.w, z.h, z.h / 3, 1, puesta || encima ? HUD_ACENTO : HUD_BORDE,
			puesta || encima ? 255 : 40);
		(void)hud_texto(fb, z.x + letra, z.y + (z.h - letra) / 2, letra, 1,
			puesta ? HUD_ACENTO : HUD_TEXTO, texto);
	}
}

void poderes_pinta_zonas(const play_game *g, ee_framebuffer *fb)
{
	const ee_sk_match *m = &g->skirmish;
	int quien = m->civs ? capitolio(g) : -1;
	size_t i;

	for (i = 0; m->civs && i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (e->alive && (e->team == mi_equipo || ee_sk_aliados(m, mi_equipo, e->team)) &&
			(e->tapa > 0.0f || (int)i == quien))
			aro_terreno(g, fb, e->x, e->y, ee_sk_cloak_radius(m, e->type_id), 0, 72, 0xc79bffu,
				e->tapa > 0.0f ? 255 : 110);
	}
}

/* ------------------------------------------------------------------- avisos */

void poderes_olvida(const play_game *g)
{
	const ee_sk_match *m = &g->skirmish;
	size_t i;

	memset(&visto, 0, sizeof visto);
	visto.robos = ee_sk_stolen(m, mi_equipo, NULL);
	for (i = 0; i < m->n_entities && i < EE_SK_MAX_ENTITIES; i++)
		visto.parado[i] = m->entities[i].alive && ee_sk_disabled(&m->entities[i]);
}

int poderes_vigila(play_game *g)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_tech_node *t;
	const ee_civ_poder *p;
	uint32_t que = 0;
	unsigned robos;
	int avisado = 0;
	size_t i;

	if (!m->civs)
		return 0;
	for (i = 0; i < m->n_entities && i < EE_SK_MAX_ENTITIES; i++) {
		const ee_sk_entity *e = &m->entities[i];
		int parado = e->alive && ee_sk_disabled(e);

		if (parado && !visto.parado[i] && e->team == mi_equipo) {
			snprintf(g->aviso, sizeof g->aviso, "\xa1Una bomba l\xf3gica ha parado un edificio tuyo! %s: %d s",
				hud_nombre_objeto(m, e->type_id), (int)ceilf(e->apagado));
			g->aviso_error = 1;
			avisado = 1;
		}
		visto.parado[i] = (unsigned char)parado;
	}
	robos = ee_sk_stolen(m, mi_equipo, &que);
	if (robos > visto.robos) {
		t = que >= 1000 && m->techtree ? ee_techtree_get(m->techtree, que) : NULL;
		p = que < 1000 ? ee_sk_civ_power(m, mi_equipo, que) : NULL;
		snprintf(g->aviso, sizeof g->aviso, "Adaptaci\xf3n: ahora tambi\xe9n es tuyo %s",
			t ? t->name : p ? p->nombre : "lo que sab\xed" "an");
		g->aviso_error = 0;
		avisado = 1;
	}
	visto.robos = robos;
	if (avisado)
		muestra_aviso(g);
	return avisado;
}

/* ------------------------------------------------------------------ dibujo */

float poderes_calado(const ee_sk_match *m, const ee_sk_entity *e)
{
	return e->type_id == EE_SK_SAS_ID && !ee_sk_aboard(e) && !ee_sk_is_land(m, e->x, e->y) ? 0.14f : 0.0f;
}
