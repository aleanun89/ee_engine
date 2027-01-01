/* SPDX-License-Identifier: GPL-3.0-only */
/* La religion en ee-play; ver ee-play-religion.h. Los graficos son los que citan las filas de
 * dbcalamity.dat y sus efectos de dbgfxeffects.dat; los tamanos y ritmos que no estan en los
 * datos son ajustes a ojo (docs/RELIGION.md). */
#include "ee-play-religion.h"
#include "ee-play-gpu.h"
#include "ee/gpu.h"
#include "ee-play-efectos.h"
#include "ee-play-hud.h"
#include "ee-play-poderes.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PROFETAS ((1u << EE_CAL_DE_PROFETA) - 1u)
#define COLOR_TEMPLO 0xc79bffu
#define COLOR_UNIVERSIDAD 0x7fc4ffu

enum {
	GR_BOLA = 187, GR_VOLCAN = 361, GR_RAYO = 438, GR_GRIETA = 464, GR_HUMO = 482,
	GR_HURACAN = 496, GR_RATAS = 497, GR_MOSCAS = 498, GR_LLAMA = 502, GR_RATAS_2 = 506,
	GR_RATAS_3 = 507, GR_BRILLO = 652, GR_EXPLOSION = 857,
	/* los de los robots */
	GR_PULSO = 785, GR_VORTICE = 788, GR_IMPACTO = 789, GR_ESCUDO = 791, GR_VIRUS = 793,
	GR_TORMENTA = 795, GR_DESTELLO = 802, GR_CHISPAS = 813
};
#define OBJETO_BOLA 367u /* lo que dispara el volcan */

const uint32_t religion_fila_boton[RELIGION_BOTONES] = { 625, 626, 616, 619, 627, 620,
	994, 995, 996, 997, 1009, 1010, 1011, 1247, 1247, 1247, 28 };

static const struct {
	const char *nombre, *aviso, *hace;
} textos[RELIGION_BOTONES] = {
	{ "Terremoto", "\xa1Un terremoto sacude tus edificios!", "Derriba edificios y murallas" },
	{ "Hurac\xe1n", "\xa1Un hurac\xe1n alcanza tus barcos!",
		"Lanza rayos a los barcos. Clic en \xe9l: llevarlo a otro sitio" },
	{ "Peste", "\xa1La peste ha llegado a los tuyos!",
		"Mata a la gente y se contagia: aparta a los enfermos" },
	{ "Malaria", "\xa1La malaria ha llegado a los tuyos!",
		"Deja casi sin vida a un grupo, pero no mata" },
	{ "Volc\xe1n", "\xa1Un volc\xe1n se abre junto a los tuyos!",
		"Bolas de fuego sobre todo lo que tiene alrededor" },
	{ "Lluvia de fuego", "\xa1" "Arde un edificio o un barco tuyo!",
		"Quema un edificio o un barco y pasa a los de al lado" },
	{ "Escudo", "", "Para la mitad de cada golpe durante 45 s, hasta 2000 puntos" },
	{ "Pulso i\xf3nico", "\xa1Un pulso i\xf3nico debilita a los tuyos!",
		"Los enemigos de alrededor reciben un 25 % m\xe1s de da\xf1o durante 90 s" },
	{ "Salto temporal", "\xa1Un Hades manda a uno de los tuyos a otra \xe9poca! Vuelve en 20 s",
		"La unidad desaparece del mapa y vuelve al cabo de 20 s" },
	{ "Teletransporte", "", "El Hades viaja en un instante, pero pierde la mitad de su vida" },
	{ "Resonador", "\xa1Un resonador golpea a los tuyos!",
		"Da\xf1" "a a los enemigos de alrededor, m\xe1s cuanto m\xe1s fuerte atacan" },
	{ "Tormenta de antimateria", "\xa1Una tormenta de antimateria alcanza a tus aviones!",
		"Da\xf1" "a a todo lo que vuela. Clic en ella: llevarla a otro sitio" },
	{ "Nanovirus", "\xa1Un nanovirus ha llegado a tus robots!",
		"Destruye poco a poco a un robot y se contagia a los de al lado" },
	{ "Grito de guerra", "\xa1Un grito de guerra debilita a los tuyos!",
		"Los enemigos de alrededor reciben un 25 % m\xe1s de da\xf1o durante 90 s" },
	{ "Grito de guerra", "\xa1Un grito de guerra debilita a los tuyos!",
		"Los enemigos de alrededor reciben un 25 % m\xe1s de da\xf1o durante 90 s" },
	{ "Grito de guerra", "\xa1Un grito de guerra debilita a los tuyos!",
		"Los enemigos de alrededor reciben un 25 % m\xe1s de da\xf1o durante 90 s" },
	{ "Estallar", "", "Las Furias elegidas estallan y da\xf1" "an a los enemigos de alrededor" }
};
static const char teclas[RELIGION_BOTONES + 1] = "ZXCVBNZXCVBNGUUUK";

/* Lo que ya se ha contado al jugador y a los efectos, y el huracan o la
 * tormenta que se va a mover. */
static struct {
	unsigned convertidos, sucesos;
	unsigned fx_convertidos, fx_sucesos;
	uint32_t huracan;
} visto;

/* debajo empiezan las de elegir edificio */
typedef char no_caben_las_casillas[EE_PLAY_CASILLA_CALAMIDAD - RELIGION_ESTALLA >
	EE_PLAY_CASILLA_ELIGE ? 1 : -1];

/* -------------------------------------------------------------------- datos */

void religion_carga(play_game *g)
{
	g->has_religion = g->assets_open && g->has_economy && g->has_techtree &&
		ee_religion_load(&g->assets, &g->economy, &g->techtree, &g->religion) == 0;
}

void religion_suelta(play_game *g)
{
	if (g->has_religion)
		ee_religion_free(&g->religion);
	g->has_religion = 0;
}

void religion_olvida(const play_game *g)
{
	const ee_calamidades *c = ee_sk_calamities(&g->skirmish);

	(void)ee_sk_conversions(&g->skirmish, &visto.convertidos);
	visto.sucesos = c ? c->n_sucesos : 0;
	visto.fx_convertidos = visto.convertidos;
	visto.fx_sucesos = visto.sucesos;
	visto.huracan = 0;
}

/* ----------------------------------------------------------------- casillas */

/* Los elegidos que pueden lanzar alguna de `cuales`, un bit por EE_CAL_*. */
static size_t lanzan(const play_game *g, unsigned cuales, int *sel)
{
	const ee_sk_match *m = &g->skirmish;
	size_t i, n = 0;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive || e->team != mi_equipo || !e->selected || !(ee_sk_casts(m, e->type_id) & cuales) ||
			ee_sk_aboard(e))
			continue;
		if (sel)
			sel[n] = (int)i;
		n++;
	}
	return n;
}

int religion_casillas(const play_game *g, int casillas[EE_PLAY_ORDENES])
{
	const ee_sk_match *m = &g->skirmish;
	int k, n = 0, furias = 0;
	size_t i;

	/* con profetas elegidos, solo lo suyo: las teclas son las mismas */
	if (lanzan(g, PROFETAS, NULL)) {
		for (k = 0; k < EE_CAL_DE_PROFETA; k++)
			casillas[n++] = EE_PLAY_CASILLA_CALAMIDAD - k;
		return n;
	}
	for (k = EE_CAL_DE_PROFETA; k < EE_CAL_TIPOS; k++)
		if (lanzan(g, 1u << k, NULL))
			casillas[n++] = EE_PLAY_CASILLA_CALAMIDAD - k;
	for (i = 0; ee_sk_calamities(m) && i < m->n_entities; i++)
		furias |= m->entities[i].alive && m->entities[i].team == mi_equipo && m->entities[i].selected &&
			m->entities[i].type_id == EE_SK_FURIA_ID;
	if (furias)
		casillas[n++] = EE_PLAY_CASILLA_CALAMIDAD - RELIGION_ESTALLA;
	return n;
}

const char *religion_titulo(int casilla)
{
	if (poderes_es_casilla(casilla))
		return poderes_titulo(casilla);
	return EE_PLAY_CASILLA_CALAMIDAD - casilla < EE_CAL_DE_PROFETA ? "Calamidades" : "Habilidades";
}

int religion_es_casilla(int casilla)
{
	return poderes_es_casilla(casilla) || (casilla <= EE_PLAY_CASILLA_CALAMIDAD &&
		casilla > EE_PLAY_CASILLA_CALAMIDAD - RELIGION_BOTONES);
}

char religion_tecla(int casilla)
{
	return religion_es_casilla(casilla) ? teclas[EE_PLAY_CASILLA_CALAMIDAD - casilla] : '\0';
}

uint32_t religion_boton(const play_game *g, int casilla)
{
	if (poderes_es_casilla(casilla)) /* detras de las de aqui */
		return g->economy.n_objects + RELIGION_BOTONES + (uint32_t)poderes_boton(casilla);
	return g->economy.n_objects + (uint32_t)(EE_PLAY_CASILLA_CALAMIDAD - casilla);
}

/* Lo que le falta al que mas poder tiene de los elegidos que la lanzan. */
static float falta_poder(const play_game *g, int tipo)
{
	const ee_sk_match *m = &g->skirmish;
	int sel[EE_SK_MAX_ENTITIES];
	size_t n = lanzan(g, 1u << tipo, sel), i;
	float mas = 0.0f, falta;

	for (i = 0; i < n; i++)
		mas = fmaxf(mas, m->entities[sel[i]].poder);
	falta = ee_calamidades_coste(ee_sk_calamities(m), tipo) - mas;
	return falta > 0.0f ? falta : 0.0f;
}

int religion_estado_casilla(const play_game *g, int casilla, char *motivo, size_t n)
{
	int tipo = EE_PLAY_CASILLA_CALAMIDAD - casilla;
	float falta = tipo == RELIGION_ESTALLA ? 0.0f : falta_poder(g, tipo);

	if (!(falta > 0.0f))
		return EE_PLAY_ORDEN_LISTA;
	snprintf(motivo, n, "%s: falta reunir %d de poder", textos[tipo].nombre, (int)ceilf(falta));
	return EE_PLAY_ORDEN_ESPERA;
}

void religion_ayuda(const play_game *g, int casilla, char *titulo, size_t n_titulo,
		char lineas[2][160])
{
	const ee_sk_match *m = &g->skirmish;
	int tipo = EE_PLAY_CASILLA_CALAMIDAD - casilla;

	snprintf(titulo, n_titulo, "%s", textos[tipo].nombre);
	snprintf(lineas[0], sizeof lineas[0], "%s", textos[tipo].hace);
	if (tipo == RELIGION_ESTALLA)
		snprintf(lineas[1], sizeof lineas[1], "Tambi\xe9n estallan cuando las destruyen");
	else
		snprintf(lineas[1], sizeof lineas[1], "Poder %d. Se apunta a %s%s",
			(int)ee_calamidades_coste(ee_sk_calamities(m), tipo),
			ee_sk_calamity_aims(m, tipo) == EE_CAL_APUNTA_SITIO ? "un sitio" :
			tipo == EE_CAL_ESCUDO ? "uno de los tuyos" : "alguien",
			tipo < EE_CAL_DE_PROFETA || tipo == EE_CAL_TORMENTA || tipo == EE_CAL_VIRUS ?
			". Da\xf1" "a a todos, tambi\xe9n a los tuyos" : "");
}

void religion_elige(play_game *g, int casilla)
{
	int sel[EE_SK_MAX_ENTITIES];
	size_t i, n = 0;

	g->modo_poblar = 0;
	if (EE_PLAY_CASILLA_CALAMIDAD - casilla == RELIGION_ESTALLA) {
		for (i = 0; i < g->skirmish.n_entities; i++)
			if (g->skirmish.entities[i].alive && g->skirmish.entities[i].selected)
				sel[n++] = (int)i;
		(void)manda_orden(g, &(ee_orden){ .que = EE_ORD_ESTALLA, .sel = sel, .n = n }, NULL);
		g->modo_marcha = 0;
		return;
	}
	g->modo_marcha = EE_PLAY_MODO_CALAMIDAD + EE_PLAY_CASILLA_CALAMIDAD - casilla;
}

/* ------------------------------------------------------------------ apuntar */

int religion_modo(int modo)
{
	return modo == EE_PLAY_MODO_HURACAN || poderes_modo(modo) ||
		(modo >= EE_PLAY_MODO_CALAMIDAD && modo < EE_PLAY_MODO_CALAMIDAD + EE_CAL_TIPOS);
}

const char *religion_texto_modo(int modo)
{
#define GRITO "Grito de guerra: clic donde ha de llegar (derecho o Esc cancela)"
	static const char *const frase[EE_CAL_TIPOS] = {
		"Terremoto: clic donde ha de ocurrir (derecho o Esc cancela)",
		"Hurac\xe1n: clic en el agua (derecho o Esc cancela)",
		"Peste: clic en una unidad (derecho o Esc cancela)",
		"Malaria: clic en una unidad (derecho o Esc cancela)",
		"Volc\xe1n: clic donde se ha de abrir (derecho o Esc cancela)",
		"Lluvia de fuego: clic en un edificio o un barco (derecho o Esc cancela)",
		"Escudo: clic en uno de los tuyos (derecho o Esc cancela)",
		"Pulso i\xf3nico: clic donde ha de llegar (derecho o Esc cancela)",
		"Salto temporal: clic en una unidad (derecho o Esc cancela)",
		"Teletransporte: clic en un sitio que conozcas (derecho o Esc cancela)",
		"Resonador: clic donde ha de llegar (derecho o Esc cancela)",
		"Tormenta de antimateria: clic donde ha de formarse (derecho o Esc cancela)",
		"Nanovirus: clic en un robot (derecho o Esc cancela)",
		GRITO, GRITO, GRITO
	};

	if (poderes_modo(modo))
		return poderes_texto_modo(modo);
	return modo == EE_PLAY_MODO_HURACAN ?
		"Clic adonde ha de ir (derecho o Esc cancela)" :
		frase[modo - EE_PLAY_MODO_CALAMIDAD];
}

static void motivo_calamidad(int estado, int tipo, char *buf, size_t n)
{
	static const char *const a_quien[EE_CAL_TIPOS - EE_CAL_DE_PROFETA] = {
		"El escudo es para una unidad tuya o de un aliado", "", "A ese no se le puede mandar a otro tiempo",
		"", "", "", "Se\xf1" "ala un robot", "", "", ""
	};
	const char *texto = "Los profetas no pueden lanzarla ahora";
	int robot = tipo >= EE_CAL_DE_PROFETA;

	switch (estado) {
	case EE_LANZA_SIN_PODER: texto = tipo >= EE_CAL_DE_ROBOT ? "El h\xe9roe a\xfan no ha reunido bastante poder" :
		robot ? "El robot a\xfan no ha reunido bastante poder" :
		"El profeta a\xfan no ha reunido bastante poder"; break;
	case EE_LANZA_BLANCO:
		texto = robot ? a_quien[tipo - EE_CAL_DE_PROFETA] : tipo == EE_CAL_FUEGO ? "Se\xf1"
			"ala un edificio o un barco que pueda arder" :
			"Se\xf1"
			"ala una unidad que pueda enfermar";
		break;
	case EE_LANZA_SUELO:
		texto = tipo == EE_CAL_TELETRANSPORTE ? "Solo puede ir a tierra que ya conozcas" :
			tipo == EE_CAL_HURACAN ? "Un hurac\xe1n solo se forma en el agua" :
			"Ah\xed no puede ocurrir";
		break;
	case EE_LANZA_PROTEGIDO: texto = "Un templo protege ese sitio de las calamidades"; break;
	case EE_LANZA_DEMASIADAS: texto = "Ya hay demasiadas calamidades a la vez"; break;
	default: break;
	}
	snprintf(buf, n, "%s", texto);
}

/* `estado` es EE_LANZA_*; `tipo`, EE_CAL_*. */
void religion_avisa_lanzada(play_game *g, int estado, int tipo)
{
	g->aviso_ms = EE_PLAY_AVISO_MS;
	g->aviso_error = estado != EE_LANZA_OK;
	if (estado == EE_LANZA_OK)
		snprintf(g->aviso, sizeof g->aviso, tipo < EE_CAL_DE_PROFETA ?
			"%s: el profeta va a concentrarse" : "%s", textos[tipo].nombre);
	else
		motivo_calamidad(estado, tipo, g->aviso, sizeof g->aviso);
}

void religion_apunta(play_game *g, int modo, int blanco, float x, float y)
{
	int sel[EE_SK_MAX_ENTITIES], tipo = modo - EE_PLAY_MODO_CALAMIDAD;
	ee_orden_resultado r;
	size_t n;

	if (poderes_modo(modo)) {
		poderes_apunta(g, modo, blanco);
		return;
	}
	if (modo == EE_PLAY_MODO_HURACAN) {
		/* el numero de la calamidad cabe en un entero con signo de 32 bits, con sus mismos bits */
		g->aviso_error = !manda_orden(g, &(ee_orden){ .que = EE_ORD_LLEVA_CALAMIDAD,
			.a = (int)visto.huracan, .x = x, .y = y }, NULL);
		g->aviso_ms = EE_PLAY_AVISO_MS;
		snprintf(g->aviso, sizeof g->aviso, g->aviso_error ? "Ya ha pasado" :
			"Va hacia all\xed");
		return;
	}
	n = lanzan(g, 1u << tipo, sel);
	(void)manda_orden(g, &(ee_orden){ .que = EE_ORD_CALAMIDAD, .a = tipo, .b = blanco, .x = x, .y = y,
		.sel = sel, .n = n }, &r);
	if (!g->red) /* en red se avisa al hacerse: orden_hecha */
		religion_avisa_lanzada(g, r.valor, tipo);
}

static int se_mueve(int tipo)
{
	return tipo == EE_CAL_HURACAN || tipo == EE_CAL_TORMENTA;
}

int religion_coge_huracan(play_game *g, float x, float y)
{
	const ee_calamidades *c = ee_sk_calamities(&g->skirmish);
	int i;

	for (i = 0; c && i < c->n_activas; i++) {
		const ee_calamidad *a = &c->activa[i];
		float dx = a->x - x, dy = a->y - y;
		float radio = 0.5f * ee_calamidades_radio(c, a->tipo);

		if (!se_mueve(a->tipo) || a->equipo != mi_equipo || dx * dx + dy * dy > radio * radio)
			continue;
		visto.huracan = a->numero;
		g->modo_marcha = EE_PLAY_MODO_HURACAN;
		return 1;
	}
	return 0;
}

static const char *motivo_conversion(int estado)
{
	switch (estado) {
	case EE_CONV_INMUNE: return "A ese no se le puede convertir";
	case EE_CONV_FALTA_IMPRENTA:
		return "Para convertir religiosos hay que investigar la imprenta";
	case EE_CONV_FALTA_MISION:
		return "Para convertir edificios hay que investigar los misioneros";
	case EE_CONV_EN_OBRAS: return "No se puede convertir lo que est\xe1 en obras";
	case EE_CONV_PROTEGIDO: return "Una universidad lo protege de las conversiones";
	default: return "Los sacerdotes no pueden convertirlo";
	}
}

void religion_avisa_conversion(play_game *g, const int *sel, size_t n, int victima)
{
	const ee_sk_match *m = &g->skirmish;
	int estado = EE_CONV_SE_PUEDE;
	size_t i;

	for (i = 0; i < n; i++) {
		if (!ee_sk_is_priest(m, m->entities[sel[i]].type_id))
			return;
		estado = ee_sk_convert_state(m, sel[i], victima);
		if (estado == EE_CONV_SE_PUEDE)
			return;
	}
	if (estado == EE_CONV_SE_PUEDE)
		return; /* no habia nadie */
	snprintf(g->aviso, sizeof g->aviso, "%s", motivo_conversion(estado));
	g->aviso_error = 1;
	g->aviso_ms = EE_PLAY_AVISO_MS;
}

/* ------------------------------------------------------------------- textos */

int texto_religioso(const ee_sk_match *m, const ee_sk_entity *e, char *buf, size_t n)
{
	int va = (int)(100.0f * ee_sk_preaching(e));
	const char *nombre = e->target >= 0 && (size_t)e->target < m->n_entities ?
		hud_nombre_objeto(m, m->entities[e->target].type_id) : "";

	if (e->state == EE_SK_CONVERT) {
		if (va > 0)
			snprintf(buf, n, "Convirtiendo (%d %%): %s", va, nombre);
		else if (!e->moving && e->poder < ee_conversion_normal.coste)
			snprintf(buf, n, "Reuniendo poder: %s", nombre);
		else
			snprintf(buf, n, "Va a convertir: %s", nombre);
		return 1;
	}
	if (e->state != EE_SK_CALAMITY || e->calamidad < 1 || e->calamidad > EE_CAL_TIPOS)
		return 0;
	if (va > 0)
		snprintf(buf, n, "%s: concentr\xe1ndose (%d %%)", textos[e->calamidad - 1].nombre, va);
	else
		snprintf(buf, n, "%s: acerc\xe1ndose", textos[e->calamidad - 1].nombre);
	return 1;
}

int religion_linea_poder(const ee_sk_match *m, const ee_sk_entity *e, char *buf, size_t n)
{
	float tope = ee_sk_power_max(m, e->type_id);

	if (!(tope > 0.0f))
		return 0;
	snprintf(buf, n, "Poder %d de %d", (int)e->poder, (int)tope);
	return 1;
}

int religion_linea_males(const ee_sk_match *m, const ee_sk_entity *e, char *buf, size_t n)
{
	unsigned males = ee_sk_ills(m, (int)(e - m->entities));

	if (!males)
		return 0;
	snprintf(buf, n, males >> EE_CAL_FUEGO & 1u ? "En llamas" : males >> EE_CAL_VIRUS & 1u ?
		"Tiene un nanovirus" : males >> EE_CAL_PESTE & 1u ? "Tiene la peste" : "Tiene malaria");
	return 1;
}

int religion_linea_robots(const ee_sk_entity *e, char *buf, size_t n)
{
	if (e->pulso > 0.0f)
		snprintf(buf, n, "Ionizado %d s (+25 %%)", (int)ceilf(e->pulso));
	else if (e->escudo > 0.0f)
		snprintf(buf, n, "Escudo %d s (%d)", (int)ceilf(e->escudo), (int)e->escudo_resto);
	else
		return 0;
	return 1;
}

/* ------------------------------------------------------------------- avisos */

/* Donde ha de volver cada una de las propias, y en cuanto. */
void religion_pinta_ausentes(const play_game *g, ee_framebuffer *fb)
{
	const ee_sk_match *m = &g->skirmish;
	hud_geo geo;
	size_t i;

	if (!g->has_religion || !hud_geometria(g, fb->width, fb->height, &geo))
		return;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		int x, y, alto = hud_menor(&geo);
		char texto[16];

		if (!e->alive || e->team != mi_equipo || !(e->ausente > 0.0f) || e->marcas)
			continue;
		proyecta_xy(g, e->x, e->y, altura_xy(&g->terrain, e->x, e->y), fb->width, fb->height, &x, &y);
		if (x < 0 || y < 0 || x >= fb->width || y >= fb->height)
			continue;
		aro_terreno(g, fb, e->x, e->y, 0.6f, 14, 200, 0x9fd0ffu, 255);
		snprintf(texto, sizeof texto, "%d s", (int)e->ausente + 1);
		(void)hud_texto(fb, x - hud_ancho_texto(texto, alto, 1) / 2, y - alto / 2, alto, 1, 0xffffffu,
			texto);
	}
}

/* Si la ha lanzado alguien del jugador: sigue donde la lanzo. */
static int es_mia(const ee_sk_match *m, const ee_cal_suceso *s)
{
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		float dx = e->x - s->de_x, dy = e->y - s->de_y;

		if (e->alive && e->team == mi_equipo && (ee_sk_casts(m, e->type_id) >> s->tipo & 1u) &&
			dx * dx + dy * dy < 0.25f)
			return 1;
	}
	return 0;
}

/* Si le puede tocar a algo del jugador. */
static int me_toca(const play_game *g, const ee_cal_suceso *s)
{
	const ee_sk_match *m = &g->skirmish;
	float radio = ee_calamidades_radio(ee_sk_calamities(m), s->tipo) + 0.5f;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		float dx = e->x - s->x, dy = e->y - s->y;

		if (e->alive && e->team == mi_equipo && dx * dx + dy * dy < radio * radio &&
			(ee_religion_get(&g->religion, e->type_id)->afecta >> s->tipo & 1u))
			return 1;
	}
	return 0;
}

static void escribe(play_game *g, int error, const char *formato, const char *que)
{
	snprintf(g->aviso, sizeof g->aviso, formato, que);
	g->aviso_error = error;
	g->aviso_ms = EE_PLAY_AVISO_MS;
}

int religion_vigila(play_game *g)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_calamidades *c = ee_sk_calamities(m);
	const ee_sk_convertido *lista;
	unsigned n;
	int escrito = 0;

	if (!c || !g->has_religion)
		return 0;
	lista = ee_sk_conversions(m, &n);
	if (n < visto.convertidos || c->n_sucesos < visto.sucesos)
		religion_olvida(g); /* es otra partida */
	if (n - visto.convertidos > EE_SK_CONVERTIDOS)
		visto.convertidos = n - EE_SK_CONVERTIDOS;
	for (; visto.convertidos != n; visto.convertidos++) {
		const ee_sk_convertido *v = &lista[visto.convertidos % EE_SK_CONVERTIDOS];

		if (v->de != mi_equipo && v->a != mi_equipo)
			continue;
		escribe(g, v->de == mi_equipo, v->de == mi_equipo ? "Han convertido a uno de los tuyos: %s" :
			"Se une a ti: %s", hud_nombre_objeto(m, v->tipo));
		escrito = 1;
	}
	if (c->n_sucesos - visto.sucesos > EE_CALAMIDADES_SUCESOS)
		visto.sucesos = c->n_sucesos - EE_CALAMIDADES_SUCESOS;
	for (; visto.sucesos != c->n_sucesos; visto.sucesos++) {
		const ee_cal_suceso *s = &c->sucesos[visto.sucesos % EE_CALAMIDADES_SUCESOS];

		if (s->que != EE_SUCESO_EMPIEZA)
			continue;
		if (s->tipo == EE_CAL_ESCUDO || s->tipo == EE_CAL_TELETRANSPORTE)
			continue; /* solo le importan a su dueno */
		if (es_mia(m, s))
			escribe(g, 0, s->tipo == EE_CAL_TORMENTA ?
				"%s: haz clic en ella para llevarla a otro sitio" : s->tipo == EE_CAL_HURACAN ?
				"%s: haz clic en \xe9l para llevarlo a otro sitio" : s->tipo < EE_CAL_DE_PROFETA ? "%s: ha empezado" : "%s",
				textos[s->tipo].nombre);
		else if (me_toca(g, s))
			escribe(g, 1, "%s", textos[s->tipo].aviso);
		else
			continue;
		escrito = 1;
	}
	return escrito;
}

/* ------------------------------------------------------------ sobre el mapa */

void religion_pinta_zonas(const play_game *g, ee_framebuffer *fb, int hay_sitio, float x, float y)
{
	const ee_sk_match *m = &g->skirmish;
	unsigned nuevo = g->modo_construccion ? ee_sk_protects(m, g->modo_construccion) : 0u, que;
	size_t i;

	if (!ee_sk_calamities(m))
		return;
	if (g->modo_marcha != EE_PLAY_MODO_HURACAN && religion_modo(g->modo_marcha) &&
		g->modo_marcha < EE_PLAY_MODO_CALAMIDAD + EE_CAL_DE_PROFETA)
		nuevo = EE_PROTEGE_CALAMIDAD;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive || !e->building || e->under_construction ||
			!(que = ee_sk_protects(m, e->type_id)))
			continue;
		/* al apuntar cuentan los de cualquiera; al construir, los propios */
		if (!(e->team == mi_equipo && e->selected) &&
			!((que & nuevo) && (e->team == mi_equipo || !g->modo_construccion)))
			continue;
		aro_terreno(g, fb, e->x, e->y, ee_sk_sacred_radius(m, e->team, e->type_id), 0,
			e->selected || !g->modo_construccion ? 104 : 56,
			que & EE_PROTEGE_CALAMIDAD ? COLOR_TEMPLO : COLOR_UNIVERSIDAD, 230);
	}
	if (hay_sitio && g->modo_construccion && nuevo)
		aro_terreno(g, fb, x, y, ee_sk_sacred_radius(m, mi_equipo, g->modo_construccion), 0, 104,
			nuevo & EE_PROTEGE_CALAMIDAD ? COLOR_TEMPLO : COLOR_UNIVERSIDAD, 230);
}

void religion_pinta_apunte(const play_game *g, ee_framebuffer *fb, int encima, int hay_suelo,
		float x, float y)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_calamidades *c = ee_sk_calamities(m);
	int modo = g->modo_marcha, tipo = modo - EE_PLAY_MODO_CALAMIDAD, sel[EE_SK_MAX_ENTITIES];
	int estado = EE_LANZA_NO_EXISTE;
	size_t n, i;
	float radio;

	if (!c || !religion_modo(modo) || poderes_modo(modo))
		return;
	if (modo == EE_PLAY_MODO_HURACAN) {
		for (i = 0; i < (size_t)c->n_activas; i++)
			if (c->activa[i].numero == visto.huracan) {
				radio = ee_calamidades_radio(c, c->activa[i].tipo);
				aro_terreno(g, fb, c->activa[i].x, c->activa[i].y, radio, 0, 72,
					COLOR_UNIVERSIDAD, 200);
				if (hay_suelo)
					aro_terreno(g, fb, x, y, radio, 0, 104, COLOR_UNIVERSIDAD, 255);
			}
		return;
	}
	if (ee_sk_calamity_aims(m, tipo) == EE_CAL_APUNTA_BLANCO) {
		hay_suelo = encima >= 0;
		x = hay_suelo ? m->entities[encima].x : x;
		y = hay_suelo ? m->entities[encima].y : y;
	}
	if (!hay_suelo)
		return;
	n = lanzan(g, 1u << tipo, sel);
	for (i = 0; i < n && estado != EE_LANZA_OK && estado != EE_LANZA_LEJOS; i++)
		estado = ee_sk_calamity_state(m, sel[i], tipo, encima, x, y);
	radio = ee_calamidades_radio(c, tipo);
	aro_terreno(g, fb, x, y, radio > 0.6f ? radio : 0.6f, 9, 112,
		estado == EE_LANZA_OK || estado == EE_LANZA_LEJOS ? 0xffb14au : HUD_ROJO, 255);
}

/* ------------------------------------------------------------------ efectos */

static float suelo_en(const play_game *g, float x, float y)
{
	float z = altura_xy(&g->terrain, fmaxf(0.0f, fminf(x, (float)g->terrain.width)),
		fmaxf(0.0f, fminf(y, (float)g->terrain.height)));

	return z > 0.0f ? z : 0.0f; /* en el mar, la superficie */
}

/* Una imagen que sale de (x, y), a `alto` del suelo, y sube. */
static void suelta_imagen(play_game *g, int grafico, float t, float vida, float x, float y,
		float alto, float sube, float desde, float hasta, float alfa, unsigned semilla)
{
	float pos[3], vel[3] = { 0.0f, 0.0f, 0.0f };

	pos[0] = x;
	pos[1] = y;
	pos[2] = suelo_en(g, x, y) + alto;
	vel[2] = sube;
	efecto_imagen(grafico, t, vida, pos, vel, desde, hasta, alfa, semilla);
}

/* Lo que sueltan los robots al usar cada una. */
static void efecto_robot(play_game *g, const ee_cal_suceso *s, float t, float radio, unsigned cual)
{
	int k;

	switch (s->tipo) {
	case EE_CAL_ESCUDO:
		suelta_imagen(g, GR_ESCUDO, t, 1.2f, s->x, s->y, 0.4f, 0.2f, 0.5f, 2.2f, 1.0f, cual);
		break;
	case EE_CAL_GRITO_7:
	case EE_CAL_GRITO_8:
	case EE_CAL_GRITO_9:
		suelta_imagen(g, GR_DESTELLO, t, 0.6f, s->de_x, s->de_y, 0.8f, 0.0f, 0.3f, 1.6f, 1.0f, cual);
		suelta_imagen(g, GR_IMPACTO, t + 0.1f, 1.0f, s->x, s->y, 0.3f, 0.0f, 0.6f, 2.0f * radio, 1.0f,
			cual);
		break;
	case EE_CAL_PULSO:
		suelta_imagen(g, GR_PULSO, t, 0.5f, s->de_x, s->de_y, 0.8f, 0.0f, 0.4f, 1.4f, 1.0f, cual);
		suelta_imagen(g, GR_IMPACTO, t + 0.2f, 1.2f, s->x, s->y, 0.3f, 0.0f, 0.6f, 2.0f * radio, 1.0f,
			cual);
		break;
	case EE_CAL_SALTO:
		suelta_imagen(g, GR_VORTICE, t, 1.6f, s->x, s->y, 0.5f, 0.2f, 2.4f, 0.2f, 1.0f, cual);
		suelta_imagen(g, GR_DESTELLO, t + 0.8f, 0.8f, s->x, s->y, 0.6f, 0.4f, 0.4f, 1.6f, 1.0f, cual);
		break;
	case EE_CAL_TELETRANSPORTE:
		suelta_imagen(g, GR_BRILLO, t, 0.9f, s->de_x, s->de_y, 0.4f, 0.6f, 2.0f, 0.4f, 1.0f, cual);
		suelta_imagen(g, GR_BRILLO, t, 1.2f, s->x, s->y, 0.4f, 0.2f, 0.4f, 2.4f, 1.0f, cual);
		break;
	case EE_CAL_RESONADOR:
		for (k = 0; k < 8; k++) {
			unsigned semilla = efecto_mezcla(cual, (unsigned)k + 90u);

			suelta_imagen(g, GR_CHISPAS, t + 0.1f * (float)k, 0.7f,
				s->x + (2.0f * efecto_azar(semilla, 1) - 1.0f) * radio * 0.7f,
				s->y + (2.0f * efecto_azar(semilla, 2) - 1.0f) * radio * 0.7f, 0.4f, 0.2f, 0.4f, 1.8f,
				1.0f, semilla);
		}
		break;
	case EE_CAL_VIRUS:
		suelta_imagen(g, GR_VIRUS, t, 1.2f, s->x, s->y, 0.4f, 0.2f, 0.4f, 1.8f, 1.0f, cual);
		break;
	default:
		break;
	}
}

/* Lo que se ve de cada unidad mientras le dura lo que le han hecho. */
static void efecto_en_unidad(play_game *g, const ee_sk_entity *e, unsigned males, float t,
		unsigned turno, unsigned semilla)
{
	float dx = 0.5f * efecto_azar(semilla, 1) - 0.25f, dy = 0.5f * efecto_azar(semilla, 2) - 0.25f;

	if (e->ausente > 0.0f) {
		if (e->ausente < 0.5f && turno % 5u == 0) /* esta a punto de volver */
			suelta_imagen(g, GR_VORTICE, t, 1.2f, e->x, e->y, 0.5f, 0.2f, 0.3f, 2.2f, 1.0f, semilla);
		return;
	}
	if (e->escudo > 0.0f && turno % 8u == 0)
		suelta_imagen(g, GR_ESCUDO, t, 1.0f, e->x, e->y, 0.4f + e->altura, 0.0f, 1.2f, 1.5f, 0.6f,
			semilla);
	if (e->pulso > 0.0f && turno % 12u == 0)
		suelta_imagen(g, GR_IMPACTO, t, 0.6f, e->x + dx, e->y + dy, 0.4f + e->altura, 0.2f, 0.2f,
			0.7f, 0.8f, semilla);
	if ((males >> EE_CAL_VIRUS & 1u) && turno % 6u == 0)
		suelta_imagen(g, GR_VIRUS, t, 0.9f, e->x + dx, e->y + dy, 0.3f + e->altura, 0.3f, 0.3f, 0.8f,
			0.9f, semilla);
}

/* Lo que ha ocurrido de golpe: sacudidas, rayos y bolas. */
static void efecto_suceso(play_game *g, const ee_calamidades *c, const ee_cal_suceso *s, float t,
		unsigned cual)
{
	float radio = ee_calamidades_radio(c, s->tipo), de[3], a[3];
	int k;

	if (!efecto_cerca(s->x, s->y))
		return;
	switch (s->que) {
	case EE_SUCESO_SACUDIDA:
		for (k = 0; k < 7; k++) {
			unsigned semilla = efecto_mezcla(cual, (unsigned)k + 50u);
			float dx = 2.0f * efecto_azar(semilla, 1) - 1.0f;
			float dy = 2.0f * efecto_azar(semilla, 2) - 1.0f;

			suelta_imagen(g, GR_HUMO, t + 0.1f * (float)k, 1.6f, s->x + dx * radio * 0.8f,
				s->y + dy * radio * 0.8f, 0.1f, 0.35f, 0.3f, 1.3f, 0.55f, semilla);
		}
		break;
	case EE_SUCESO_RAYO:
		suelta_imagen(g, GR_RAYO, t, 0.5f, s->x, s->y, 1.2f, 0.0f, 2.6f, 2.6f, 1.0f, cual);
		suelta_imagen(g, GR_EXPLOSION, t, 0.7f, s->x, s->y, 0.2f, 0.1f, 0.3f, 1.2f, 1.0f, cual);
		break;
	case EE_SUCESO_BOLA:
		de[0] = s->de_x;
		de[1] = s->de_y;
		de[2] = suelo_en(g, s->de_x, s->de_y) + 0.9f;
		a[0] = s->x;
		a[1] = s->y;
		a[2] = suelo_en(g, s->x, s->y);
		efecto_bola(g, OBJETO_BOLA, t, 0.6f, de, a, cual);
		break;
	default:
		if (s->tipo >= EE_CAL_DE_PROFETA)
			efecto_robot(g, s, t, radio, cual);
		else if (s->tipo == EE_CAL_FUEGO)
			suelta_imagen(g, GR_RAYO, t, 0.5f, s->x, s->y, 1.2f, 0.0f, 2.6f, 2.6f, 1.0f, cual);
		break;
	}
}

/* Llamas y humo de lo que arde, repartidos por su planta. */
void religion_arde(play_game *g, const ee_sk_entity *e, float t, unsigned semilla)
{
	float dx = efecto_azar(semilla, 1) - 0.5f, dy = efecto_azar(semilla, 2) - 0.5f, x, y;
	float alto = 0.2f + 0.6f * efecto_azar(semilla, 3);
	ee_sk_footprint h;

	ee_sk_footprint_of(&g->skirmish, e, &h);
	x = h.x + 1.5f * (dx * h.medio_a * h.eje_x - dy * h.medio_b * h.eje_y);
	y = h.y + 1.5f * (dx * h.medio_a * h.eje_y + dy * h.medio_b * h.eje_x);
	suelta_imagen(g, GR_EXPLOSION, t, 0.9f, x, y, alto, 0.5f, 0.35f, 0.8f, 0.9f, semilla);
	if (semilla & 1u)
		suelta_imagen(g, GR_HUMO, t + 0.4f, 2.0f, x, y, alto + 0.4f, 0.7f, 0.4f, 1.3f, 0.5f,
			semilla);
}

void religion_efectos(play_game *g, float t, int primera)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_calamidades *c = ee_sk_calamities(m);
	const ee_sk_convertido *lista;
	unsigned paso = (unsigned)m->ticks, n;
	size_t i;
	int k;

	if (!c)
		return;
	lista = ee_sk_conversions(m, &n);
	if (primera || n < visto.fx_convertidos || c->n_sucesos < visto.fx_sucesos) {
		visto.fx_convertidos = n;
		visto.fx_sucesos = c->n_sucesos;
	}
	if (n - visto.fx_convertidos > EE_SK_CONVERTIDOS)
		visto.fx_convertidos = n - EE_SK_CONVERTIDOS;
	for (; visto.fx_convertidos != n; visto.fx_convertidos++) {
		const ee_sk_convertido *v = &lista[visto.fx_convertidos % EE_SK_CONVERTIDOS];

		if (efecto_cerca(v->x, v->y))
			suelta_imagen(g, GR_BRILLO, t, 1.0f, v->x, v->y, 0.4f, 0.4f, 0.6f, 2.4f, 1.0f,
				visto.fx_convertidos);
	}
	if (c->n_sucesos - visto.fx_sucesos > EE_CALAMIDADES_SUCESOS)
		visto.fx_sucesos = c->n_sucesos - EE_CALAMIDADES_SUCESOS;
	for (; visto.fx_sucesos != c->n_sucesos; visto.fx_sucesos++)
		efecto_suceso(g, c, &c->sucesos[visto.fx_sucesos % EE_CALAMIDADES_SUCESOS], t,
			visto.fx_sucesos);
	/* el crater echa humo y fuego mientras dura */
	for (k = 0; k < c->n_activas; k++) {
		const ee_calamidad *a = &c->activa[k];

		if (a->tipo != EE_CAL_VOLCAN || !efecto_cerca(a->x, a->y))
			continue;
		suelta_imagen(g, paso & 1u ? GR_HUMO : GR_EXPLOSION, t, paso & 1u ? 2.4f : 0.8f, a->x, a->y,
			0.9f, 0.9f, 0.5f, paso & 1u ? 2.0f : 1.1f, 0.8f, efecto_mezcla(paso, a->numero));
	}
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		unsigned semilla = efecto_mezcla((unsigned)i, paso);

		if (!e->alive || !efecto_cerca(e->x, e->y))
			continue;
		efecto_en_unidad(g, e, c->enfermos ? ee_sk_ills(m, (int)i) : 0u, t, paso + (unsigned)i,
			semilla);
		/* la luz de quien se concentra, y la de a quien esta convenciendo */
		if ((paso + (unsigned)i) % 5u == 0 && ee_sk_preaching(e) > 0.0f) {
			const ee_sk_entity *v = e->state == EE_SK_CONVERT && e->target >= 0 ?
				&m->entities[e->target] : e;

			suelta_imagen(g, GR_BRILLO, t, 0.9f, v->x, v->y, 0.35f, 0.15f, 0.3f, 1.0f, 0.7f,
				semilla);
		}
		if (c->enfermos && (paso + (unsigned)i) % 2u == 0 &&
			(ee_sk_ills(m, (int)i) >> EE_CAL_FUEGO & 1u))
			religion_arde(g, e, t, semilla);
	}
}

/* ------------------------------------------------------------ suelo y modelos */

#define GRIETA_LADO 128 /* cuadros en que se parte la imagen */

/* La imagen de la grieta, tendida sobre el relieve. Cada cuadro lleva el color medio de los
 * suyos; se pinta antes que los modelos, que la tapan. */
static void pinta_grieta(play_game *g, ee_framebuffer *fb, const ee_image *img, float x, float y,
		float lado, int giro, float alfa)
{
	int paso_u = img->width / GRIETA_LADO, paso_v = img->height / GRIETA_LADO, i, j, u, v, k;

	if (paso_u < 1 || paso_v < 1)
		return;
	for (j = 0; j < GRIETA_LADO; j++)
		for (i = 0; i < GRIETA_LADO; i++) {
			int suma[4] = { 0, 0, 0, 0 }, sx[4], sy[4], a;
			float mundo[4][3];
			uint32_t color;

			for (v = 0; v < paso_v; v++)
				for (u = 0; u < paso_u; u++) {
					const unsigned char *p = img->px + ((size_t)(j * paso_v + v) *
						(size_t)img->width + (size_t)(i * paso_u + u)) * 4;

					for (k = 0; k < 3; k++)
						suma[k] += p[k] * p[3];
					suma[3] += p[3];
				}
			a = (int)(alfa * (float)suma[3] / (float)(paso_u * paso_v));
			if (a < 8)
				continue;
			for (k = 0; k < 4; k++) {
				float px = ((float)(i + (k == 1 || k == 2)) / GRIETA_LADO - 0.5f) * lado, q;
				float py = ((float)(j + (k >= 2)) / GRIETA_LADO - 0.5f) * lado;

				for (u = 0; u < giro; u++) {
					q = px;
					px = -py;
					py = q;
				}
				mundo[k][0] = x + px;
				mundo[k][1] = y + py;
				mundo[k][2] = suelo_en(g, x + px, y + py) + 0.02f;
				proyecta_xy(g, x + px, y + py, mundo[k][2], fb->width * 16, fb->height * 16, &sx[k],
					&sy[k]);
			}
			color = (uint32_t)(suma[0] / suma[3]) << 16 | (uint32_t)(suma[1] / suma[3]) << 8 |
				(uint32_t)(suma[2] / suma[3]);
			if (gpu_en(fb))
				ee_gpu_mancha((const float (*)[3])mundo, color, (float)a / 255.0f);
			else
				rellena_cuadrilatero(fb, sx, sy, color, a);
		}
}

static int a_la_vista(const play_game *g, float x, float y)
{
	return ee_sk_seen(&g->skirmish, mi_equipo, x, y) == EE_A_LA_VISTA;
}

void religion_pinta_suelo(play_game *g, ee_framebuffer *fb)
{
	const ee_calamidades *c = ee_sk_calamities(&g->skirmish);
	int k;

	for (k = 0; c && k < c->n_activas; k++) {
		const ee_calamidad *a = &c->activa[k];
		const ee_image *img;
		float u = 0.001f * (float)(a->edad_ms + g->resto_ms) / 6.0f;
		float queda = 0.001f * (float)(a->dura_ms - a->edad_ms) / 5.0f;

		if (a->tipo != EE_CAL_TERREMOTO || !a_la_vista(g, a->x, a->y) ||
			!(img = efecto_textura(g, GR_GRIETA)))
			continue;
		/* se abre en seis segundos y se cierra en los cinco ultimos */
		pinta_grieta(g, fb, img, a->x, a->y, 2.0f * ee_calamidades_radio(c, a->tipo) *
			(u < 1.0f ? 0.1f + 0.9f * u : 1.0f), (int)(a->numero % 4u),
			queda < 1.0f ? (queda > 0.0f ? queda : 0.0f) : 1.0f);
	}
}

/* Direccion unitaria tras `vueltas` vueltas, sin trigonometria. */
static void gira_a(float vueltas, float *x, float *y)
{
	float a = (vueltas - floorf(vueltas)) * 16.0f, u, n;
	int k = (int)a & 15;

	u = a - floorf(a);
	*x = hud_anillo[k][0] * (1.0f - u) + hud_anillo[(k + 1) & 15][0] * u;
	*y = hud_anillo[k][1] * (1.0f - u) + hud_anillo[(k + 1) & 15][1] * u;
	n = sqrtf(*x * *x + *y * *y);
	*x /= n;
	*y /= n;
}

/* El huracan, la tormenta y el volcan. */
static void pinta_activa(play_game *g, ee_framebuffer *fb, const play_view *v,
		const ee_calamidades *c, const ee_calamidad *a)
{
	/* la textura es gris claro: el color es suposicion */
	static const unsigned char lava[3] = { 128, 92, 74 };
	float edad = 0.001f * (float)(a->edad_ms + g->resto_ms);
	float queda = 0.001f * (float)a->dura_ms - edad, pos[3], dx = 0.0f, dy = 1.0f, escala, u;
	const play_model *pm = a->tipo == EE_CAL_HURACAN ? modelo_por_grafico(g, GR_HURACAN) :
		a->tipo == EE_CAL_TORMENTA ? modelo_por_grafico(g, GR_TORMENTA) :
		a->tipo == EE_CAL_VOLCAN ? modelo_con_fichero(g, GR_VOLCAN, "models/sfx_volcano_00.cem", lava) :
		NULL;

	if (!pm || !a_la_vista(g, a->x, a->y) || !(pm->max[0] > pm->min[0]))
		return;
	pos[0] = a->x;
	pos[1] = a->y;
	pos[2] = suelo_en(g, a->x, a->y);
	/* tarda en formarse y en irse */
	u = fminf(1.0f, fminf(edad, queda) / 1.5f);
	u = u > 0.02f ? u : 0.02f;
	if (se_mueve(a->tipo)) {
		escala = 1.6f * ee_calamidades_radio(c, a->tipo) / (pm->max[0] - pm->min[0]) * u;
		gira_a(-0.5f * edad, &dx, &dy);
		pos[2] += a->tipo == EE_CAL_TORMENTA ? 1.6f : 0.25f; /* a la altura de los aviones */
	} else {
		escala = 2.0f * ee_calamidades_normal[a->tipo].radio_min * EE_SK_CELDA_JUEGO /
			(pm->max[0] - pm->min[0]);
		pos[2] -= (1.0f - u) * escala * (pm->max[2] - pm->min[2]);
	}
	dibuja_modelo_libre(g, fb, v, pm, pos, NULL, dx, dy, 0.0f, escala, -1, 0,
		se_mueve(a->tipo) ? EE_BLEND_ALPHA : EE_BLEND_OPAQUE);
}

void religion_pinta_huracanes(play_game *g, ee_framebuffer *fb, const play_view *v)
{
	const ee_calamidades *c = ee_sk_calamities(&g->skirmish);
	int k;

	for (k = 0; c && k < c->n_activas; k++)
		if (se_mueve(c->activa[k].tipo))
			pinta_activa(g, fb, v, c, &c->activa[k]);
}

void religion_pinta_modelos(play_game *g, ee_framebuffer *fb, const play_view *v)
{
	static const uint32_t ratas[3] = { GR_RATAS, GR_RATAS_2, GR_RATAS_3 };
	const ee_sk_match *m = &g->skirmish;
	const ee_calamidades *c = ee_sk_calamities(m);
	float t = tiempo_vista(g), pos[3], dx, dy;
	size_t i;
	int k;

	for (k = 0; c && k < c->n_activas; k++)
		if (c->activa[k].tipo == EE_CAL_VOLCAN)
			pinta_activa(g, fb, v, c, &c->activa[k]);
	for (i = 0; c && c->enfermos && i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		unsigned males = e->alive && !ee_sk_aboard(e) ? ee_sk_ills(m, (int)i) : 0u;
		const play_model *pm;
		int peste = (males >> EE_CAL_PESTE & 1u) != 0;

		if (!(peste || males >> EE_CAL_MALARIA & 1u) || !a_la_vista(g, e->x, e->y))
			continue;
		pm = modelo_por_grafico(g, peste ? ratas[i % 3] : GR_MOSCAS);
		if (!pm || !(pm->radius > 0.0f))
			continue;
		pos[0] = e->x;
		pos[1] = e->y;
		pos[2] = suelo_en(g, e->x, e->y) + e->altura + (peste ? 0.02f : 0.3f);
		gira_a((peste ? 0.25f : 0.6f) * t + 0.13f * (float)(i % 8), &dx, &dy);
		dibuja_modelo_libre(g, fb, v, pm, pos, NULL, dx, dy, 0.0f, 0.4f / pm->radius, -1,
			(int)(t * 8.0f) % pm->node[0].n_frames, EE_BLEND_OPAQUE);
	}
}
