/* SPDX-License-Identifier: GPL-3.0-only */
/* Comprobaciones de las mejoras de unidades por puntos. */
#include "ee-play-hud.h"
#include "ee/ee.h"
#include "ee/skirmish.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* El garrote y los que salen de el; el lancero y el arquero, de otras familias. */
enum { GARROTE = 20, MAZA = 21, ESPADA = 22, ESPADA_LARGA = 23, ARQUERO = 207, LANCERO = 24 };

/* Falla diciendo donde. */
#define PIDE(condicion) do { \
	if (!(condicion)) { \
		printf("  mejoras, linea %d: %s\n", __LINE__, #condicion); \
		return -1; \
	} \
} while (0)

static void llena(ee_sk_match *m, float cuanto)
{
	int team, r;

	for (team = 0; team < EE_SK_TEAMS; team++)
		for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++)
			m->stock[team][r] = cuanto;
}

static void empieza(const play_game *g, ee_sk_match *m, int modo)
{
	ee_sk_free(m);
	ee_sk_init(m, &g->economy, 120.0f, 120.0f, EE_PLAY_RATE_SCALE);
	ee_sk_set_techtree(m, &g->techtree);
	m->epoch[0] = m->epoch[1] = 1;
	ee_sk_start(m);
	m->mejoras.modo = modo;
	m->ia_parada = 1;
	m->source_mask = ~0u; /* sin la racion de la capital */
	llena(m, 100000.0f);
}

static void pasa(ee_sk_match *m, float segundos)
{
	int paso, n = (int)(segundos * 10.0f + 0.5f);

	for (paso = 0; paso < n; paso++)
		ee_sk_update(m, 0.1f);
}

static int casi(float a, float b)
{
	return fabsf(a - b) <= 0.0005f * (1.0f + fabsf(b));
}

/* 1 si de `antes` a ahora ha pagado el tanto por ciento `por` de `coste`. */
static int ha_pagado(const ee_sk_match *m, const float *antes, const float *coste, float por)
{
	int r;

	for (r = 0; r < 7; r++)
		if (fabsf(antes[r] - m->stock[0][r] - coste[r] * por / 100.0f) > 0.501f)
			return 0;
	return 1;
}

static int mejora(ee_sk_match *m, uint32_t tipo, int stat)
{
	int estado = ee_sk_upgrade(m, 0, tipo, stat);

	pasa(m, EE_MEJORAS_TIEMPO + 0.2f);
	return estado;
}

/* La sube toda la familia: los que hay, los que vienen y los de otro escalon; nadie mas. */
static int prueba_familia(const play_game *g, ee_sk_match *m)
{
	int viejo, otro, rival, lancero, nuevo;
	float coste[7], antes[7], vida, base, mas, siguiente, parte;
	ee_sk_stats s;

	empieza(g, m, EE_MEJORAS_EQUILIBRADAS);
	parte = ee_economy_get(m->economy, GARROTE)->upgrade[EE_MEJORA_VIDA];
	PIDE(casi(parte, 0.15f) &&
		casi(ee_economy_get(m->economy, GARROTE)->upgrade[EE_MEJORA_VELOCIDAD], 0.10f));
	PIDE(ee_sk_family(m, GARROTE) == GARROTE && ee_sk_family(m, MAZA) == GARROTE &&
		ee_sk_family(m, ESPADA_LARGA) == GARROTE && ee_sk_family(m, LANCERO) != GARROTE);
	PIDE(!ee_sk_family(m, EE_SK_CITIZEN_ID) && !ee_sk_family(m, EE_SK_TOWER_ID));
	viejo = ee_sk_spawn(m, GARROTE, 0, 20.0f, 100.0f);
	otro = ee_sk_spawn(m, ESPADA, 0, 24.0f, 100.0f);
	lancero = ee_sk_spawn(m, LANCERO, 0, 28.0f, 100.0f);
	rival = ee_sk_spawn(m, GARROTE, 1, 100.0f, 20.0f);
	PIDE(viejo >= 0 && otro >= 0 && rival >= 0 && lancero >= 0);
	vida = m->entities[viejo].max_hp;
	m->entities[viejo].hp = 0.5f * vida;
	PIDE(ee_sk_object_cost(m, GARROTE, coste) == 0);
	memcpy(antes, m->stock[0], sizeof antes);
	PIDE(ee_sk_upgrade(m, 0, GARROTE, EE_MEJORA_VIDA) == EE_SK_MEJORA_OK);
	PIDE(ha_pagado(m, antes, coste, 100.0f)); /* la vida, entera */
	PIDE(ee_sk_upgrade(m, 0, ESPADA, EE_MEJORA_ATAQUE) == EE_SK_MEJORA_EN_MARCHA);
	PIDE(ee_sk_upgrade(m, 0, LANCERO, EE_MEJORA_ATAQUE) == EE_SK_MEJORA_OK); /* otra familia */
	pasa(m, EE_MEJORAS_TIEMPO - 0.5f);
	PIDE(m->entities[viejo].max_hp == vida);
	pasa(m, 1.0f);
	nuevo = ee_sk_spawn(m, GARROTE, 0, 32.0f, 100.0f);
	PIDE(casi(m->entities[viejo].max_hp, vida * (1.0f + parte)));
	PIDE(casi(m->entities[viejo].hp, 0.5f * vida * (1.0f + parte)));
	PIDE(m->entities[nuevo].max_hp == m->entities[viejo].max_hp &&
		m->entities[nuevo].hp == m->entities[nuevo].max_hp);
	ee_sk_stats_of(m, ESPADA, 0, &s);
	PIDE(casi(m->entities[otro].max_hp, s.hp * (1.0f + parte)));
	PIDE(m->entities[rival].max_hp == vida);
	ee_sk_stats_of(m, LANCERO, 0, &s);
	PIDE(m->entities[lancero].max_hp == s.hp);
	/* al evolucionar siguen: son los mismos puntos */
	PIDE(ee_sk_upgrades(m, 0, GARROTE) == ee_sk_upgrades(m, 0, ESPADA_LARGA));
	/* el ataque, a mitad de precio, y se nota en cada golpe */
	memcpy(antes, m->stock[0], sizeof antes);
	PIDE(mejora(m, GARROTE, EE_MEJORA_ATAQUE) == EE_SK_MEJORA_OK);
	PIDE(ha_pagado(m, antes, coste, 50.0f));
	ee_sk_stat(m, 0, GARROTE, EE_MEJORA_ATAQUE, &base, &mas, &siguiente);
	ee_sk_stats_team(m, 0, GARROTE, 0, &s);
	PIDE(casi(mas, 0.15f * base) && casi(siguiente, mas) && casi(s.golpe, base + mas));
	/* cuerpo a cuerpo no gana alcance; quien dispara, si */
	PIDE(ee_sk_upgrade(m, 0, GARROTE, EE_MEJORA_ALCANCE) == EE_SK_MEJORA_NO_HAY);
	PIDE(ee_sk_upgrade(m, 0, EE_SK_CITIZEN_ID, EE_MEJORA_VIDA) == EE_SK_MEJORA_NO_HAY);
	PIDE(mejora(m, ARQUERO, EE_MEJORA_ALCANCE) == EE_SK_MEJORA_OK);
	ee_sk_stats_of(m, ARQUERO, 0, &s);
	base = s.range;
	ee_sk_stats_team(m, 0, ARQUERO, 0, &s);
	PIDE(casi(s.range, 1.15f * base));
	return 0;
}

/* Repetir encarece la mejora; hay topes por estadistica y por familia, y solo del punto 11 al
 * 20 suben menos y encarecen las unidades nuevas. */
static int prueba_topes(const play_game *g, ee_sk_match *m)
{
	static const float repite[3] = { 100.0f, 150.0f, 200.0f };
	static const float parte_de[5] = { 12.0f, 10.0f, 8.0f, 5.0f, 3.0f };
	float coste[7], antes[7], ahora[7], base, mas, otro, vida;
	int k, r, quien, encargado = 0, stat;
	ee_sk_stats s;

	empieza(g, m, EE_MEJORAS_EQUILIBRADAS);
	quien = ee_sk_spawn(m, GARROTE, 0, 20.0f, 100.0f);
	vida = m->entities[quien].max_hp;
	PIDE(ee_sk_object_cost(m, GARROTE, coste) == 0);
	for (k = 0; k < 10; k++) {
		memcpy(antes, m->stock[0], sizeof antes);
		PIDE(mejora(m, GARROTE, EE_MEJORA_VIDA) == EE_SK_MEJORA_OK);
		PIDE(ha_pagado(m, antes, coste, repite[k < 2 ? k : 2]));
		PIDE(casi(m->entities[quien].max_hp, vida * (1.0f + 0.15f * (float)(k + 1))));
	}
	PIDE(ee_sk_upgrade(m, 0, GARROTE, EE_MEJORA_VIDA) == EE_SK_MEJORA_TOPE);
	PIDE(ee_sk_team_cost(m, 0, GARROTE, ahora) == 0 && !memcmp(ahora, coste, sizeof coste));
	for (k = 0; k < 10; k++) {
		stat = k < 5 ? EE_MEJORA_ATAQUE : EE_MEJORA_VELOCIDAD;
		ee_sk_stat(m, 0, GARROTE, stat, &base, &mas, &otro);
		PIDE(casi(otro, base * ee_economy_get(m->economy, GARROTE)->upgrade[stat] *
			parte_de[k / 2] / 15.0f));
		PIDE(mejora(m, GARROTE, stat) == EE_SK_MEJORA_OK);
		PIDE(ee_sk_team_cost(m, 0, GARROTE, ahora) == 0);
		for (r = 0; r < 7; r++)
			PIDE(fabsf(ahora[r] - coste[r] * (1.0f + 0.02f * (float)(k + 1))) <= 0.501f);
	}
	PIDE(ee_mejoras_puntos(ee_sk_upgrades(m, 0, GARROTE)) == EE_MEJORAS_TOPE);
	PIDE(ee_sk_upgrade(m, 0, GARROTE, EE_MEJORA_ATAQUE) == EE_SK_MEJORA_SIN_PUNTOS);
	/* el recargo es de las nuevas de la familia; ni las de otra ni las del rival */
	PIDE(ee_sk_team_cost(m, 1, GARROTE, ahora) == 0 && !memcmp(ahora, coste, sizeof coste));
	PIDE(ee_sk_team_cost(m, 0, LANCERO, ahora) == 0 && ee_sk_object_cost(m, LANCERO, coste) == 0 &&
		!memcmp(ahora, coste, sizeof coste));
	ee_sk_stats_team(m, 0, GARROTE, 0, &s);
	PIDE(casi(s.hp, 2.5f * vida));
	/* y se paga al encargarla */
	r = ee_sk_spawn(m, EE_SK_BARRACKS_ID, 0, 40.0f, 90.0f);
	for (k = GARROTE; k <= ESPADA_LARGA && !encargado; k++) {
		PIDE(ee_sk_team_cost(m, 0, (uint32_t)k, ahora) == 0);
		memcpy(antes, m->stock[0], sizeof antes);
		encargado = ee_sk_queue_at(m, 0, r, (uint32_t)k) == 0;
	}
	PIDE(encargado && ha_pagado(m, antes, ahora, 100.0f));
	/* al reiniciar no queda nada */
	ee_sk_reset(m);
	PIDE(!ee_sk_upgrades(m, 0, GARROTE) && m->mejoras.modo == EE_MEJORAS_EQUILIBRADAS);
	return 0;
}

/* Cancelar devuelve todo, y sin recursos no se empieza. */
static int prueba_cancelar(const play_game *g, ee_sk_match *m)
{
	float antes[7], devuelto[7] = { 0 }, coste[7];
	int r;

	empieza(g, m, EE_MEJORAS_EQUILIBRADAS);
	memcpy(antes, m->stock[0], sizeof antes);
	PIDE(ee_sk_cancel_upgrade(m, 0, GARROTE, devuelto) != 0);
	PIDE(ee_sk_upgrade_cost(m, 0, GARROTE, EE_MEJORA_ATAQUE, coste) == 0);
	PIDE(ee_sk_upgrade(m, 0, GARROTE, EE_MEJORA_ATAQUE) == EE_SK_MEJORA_OK);
	pasa(m, 5.0f);
	PIDE(memcmp(antes, m->stock[0], sizeof antes) != 0);
	PIDE(ee_sk_cancel_upgrade(m, 0, MAZA, devuelto) == 0); /* vale cualquiera de la familia */
	PIDE(!memcmp(antes, m->stock[0], sizeof antes) && !memcmp(devuelto, coste, sizeof coste));
	pasa(m, EE_MEJORAS_TIEMPO + 1.0f);
	PIDE(ee_mejoras_puntos(ee_sk_upgrades(m, 0, GARROTE)) == 0);
	for (r = 0; r < 7; r++)
		m->stock[0][r] = coste[r] > 0.0f ? coste[r] - 1.0f : 0.0f;
	PIDE(ee_sk_upgrade(m, 0, GARROTE, EE_MEJORA_ATAQUE) == EE_SK_MEJORA_RECURSOS);
	return 0;
}

/* Clasicas: en el acto, siempre al mismo precio, diez puntos y sin encarecer nada. */
static int prueba_clasicas(const play_game *g, ee_sk_match *m)
{
	float coste[7], antes[7], ahora[7], vida;
	int k, quien;

	empieza(g, m, EE_MEJORAS_CLASICAS);
	quien = ee_sk_spawn(m, GARROTE, 0, 20.0f, 100.0f);
	vida = m->entities[quien].max_hp;
	PIDE(ee_sk_object_cost(m, GARROTE, coste) == 0);
	for (k = 0; k < 10; k++) {
		memcpy(antes, m->stock[0], sizeof antes);
		PIDE(ee_sk_upgrade(m, 0, GARROTE, k < 5 ? EE_MEJORA_VIDA : EE_MEJORA_ATAQUE) ==
			EE_SK_MEJORA_OK);
		PIDE(ha_pagado(m, antes, coste, k < 5 ? 100.0f : 50.0f));
	}
	PIDE(casi(m->entities[quien].max_hp, 1.75f * vida));
	PIDE(ee_sk_upgrade(m, 0, GARROTE, EE_MEJORA_ATAQUE) == EE_SK_MEJORA_SIN_PUNTOS);
	PIDE(ee_sk_team_cost(m, 0, GARROTE, ahora) == 0 && !memcmp(ahora, coste, sizeof coste));
	return 0;
}

/* Lo que `quien` le quita en unos segundos a `contra`, con `puntos` en la armadura que lo para
 * o, con `en_ataque`, en su propio ataque. */
static float dano(const play_game *g, ee_sk_match *m, uint32_t quien, uint32_t contra, int puntos,
		int en_ataque)
{
	const ee_economy_object *o = ee_economy_get(&g->economy, quien);
	int a, b;

	empieza(g, m, EE_MEJORAS_CLASICAS);
	while (puntos-- > 0)
		(void)ee_sk_upgrade(m, 0, en_ataque ? quien : contra,
			en_ataque ? EE_MEJORA_ATAQUE : EE_MEJORA_ARMADURA + (int)o->damage_type);
	a = ee_sk_spawn(m, quien, en_ataque ? 0 : 1, 60.0f, 60.0f);
	b = ee_sk_spawn(m, contra, en_ataque ? 1 : 0, 61.0f, 60.0f);
	m->entities[b].hp = m->entities[b].max_hp = 5000.0f;
	ee_sk_order_attack(m, en_ataque ? 0 : 1, &a, 1, b);
	pasa(m, 6.0f);
	return 5000.0f - m->entities[b].hp;
}

static int prueba_dano(const play_game *g, ee_sk_match *m)
{
	int golpe = (int)ee_economy_get(&g->economy, ESPADA_LARGA)->damage_type;
	uint32_t blanco = 0, id;
	float nada;

	/* alguna de tierra con armadura contra ese golpe que se pueda mejorar */
	empieza(g, m, EE_MEJORAS_CLASICAS);
	for (id = 1; id < 400 && !blanco; id++) {
		const ee_economy_object *o = ee_economy_get(&g->economy, id);

		if (ee_sk_family(m, id) && !o->air && !ee_sk_rule_of(m, id)->mar &&
			o->upgrade[EE_MEJORA_ARMADURA + golpe] > 0.0f && o->armour[golpe] >= 2.0f)
			blanco = id;
	}
	PIDE(blanco);
	nada = dano(g, m, ESPADA_LARGA, blanco, 0, 0);
	PIDE(nada > 0.0f);
	PIDE(dano(g, m, ESPADA_LARGA, blanco, 6, 0) < nada);
	PIDE(dano(g, m, ESPADA_LARGA, blanco, 6, 1) > 1.3f * nada);
	return 0;
}

/* El rival mejora la familia que mas tiene si le sobra; con lo justo, no. */
static int prueba_rival(const play_game *g, ee_sk_match *m)
{
	float justo = 0.0f, coste[7];
	int k, r;

	empieza(g, m, EE_MEJORAS_EQUILIBRADAS);
	for (k = 0; k < 4; k++)
		PIDE(ee_sk_spawn(m, GARROTE, 1, 90.0f + (float)k, 30.0f) >= 0);
	m->ia_parada = 0;
	llena(m, 5000.0f);
	pasa(m, 90.0f);
	PIDE(m->mejoras.n > 0 && m->mejoras.lista[0].equipo == 1);
	for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++)
		PIDE(m->stock[1][r] >= 0.0f);
	empieza(g, m, EE_MEJORAS_EQUILIBRADAS);
	for (k = 0; k < 4; k++)
		(void)ee_sk_spawn(m, GARROTE, 1, 90.0f + (float)k, 30.0f);
	PIDE(ee_sk_object_cost(m, GARROTE, coste) == 0);
	for (r = 0; r < 7; r++)
		justo = coste[r] > justo ? coste[r] : justo;
	m->ia_parada = 0;
	for (k = 0; k < 60; k++) {
		llena(m, justo);
		pasa(m, 1.0f);
	}
	PIDE(m->mejoras.n == 0);
	return 0;
}

int comprueba_mejoras(play_game *g)
{
	static const struct {
		const char *nombre;
		int (*prueba)(const play_game *g, ee_sk_match *m);
	} pruebas[] = {
		{ "la familia", prueba_familia },
		{ "los topes", prueba_topes },
		{ "cancelar", prueba_cancelar },
		{ "las clasicas", prueba_clasicas },
		{ "el dano", prueba_dano },
		{ "el rival", prueba_rival }
	};
	ee_sk_match *m;
	size_t i;
	int rc = 0;

	if (!g->has_techtree || !g->has_economy)
		return 0;
	m = (ee_sk_match *)ee_calloc(1, sizeof *m);
	for (i = 0; i < sizeof pruebas / sizeof pruebas[0]; i++)
		if (pruebas[i].prueba(g, m) != 0) {
			printf("  mejoras: falla %s\n", pruebas[i].nombre);
			rc = -1;
		}
	ee_sk_free(m);
	free(m);
	return rc;
}

/* Las casillas del panel: las nueve en su sitio, y con clic mejora y cancela. */
int comprueba_mejoras_con_raton(play_game *g)
{
	static const int ventanas[][2] = { { 640, 480 }, { 800, 600 }, { 1280, 720 }, { 1920, 1080 } };
	ee_sk_match *m = &g->skirmish;
	int i, k, x, y, quien, vistas, w = g->width, h = g->height, cual, px = 0, py = 0;
	float antes[7];
	hud_zona f;
	hud_geo geo;

	if (!m->techtree || !m->economy)
		return 0;
	ee_sk_reset(m);
	llena(m, 20000.0f);
	cual = ee_sk_spawn(m, ARQUERO, 0, 0.3f * m->width, 0.7f * m->height);
	PIDE(cual >= 0);
	for (i = 0; i < (int)m->n_entities; i++)
		m->entities[i].selected = i == cual;
	for (i = 0; i < (int)(sizeof ventanas / sizeof ventanas[0]); i++) {
		int an = ventanas[i][0], al = ventanas[i][1];

		vistas = 0;
		PIDE(hud_geometria(g, an, al, &geo));
		for (y = geo.seleccion.y; y < geo.seleccion.y + geo.seleccion.h; y++)
			for (x = geo.seleccion.x; x < geo.seleccion.x + geo.seleccion.w; x++) {
				k = hud_mejora(g, x, y, an, al, &quien);
				if (k < 0 || (vistas >> k & 1))
					continue;
				PIDE(quien == cual);
				vistas |= 1 << k;
				/* su ficha cabe y no tapa el panel */
				g->raton_x = x + 2;
				g->raton_y = y + 2;
				g->raton_dentro = 1;
				PIDE(hud_ficha(g, an, al, &f) && f.x >= 0 && f.y >= 0 && f.x + f.w <= an &&
					f.y + f.h <= geo.seleccion.y);
			}
		/* todas menos el combustible, que es de los aviones */
		PIDE(vistas == (1 << EE_MEJORA_COMBUSTIBLE) - 1);
		/* la ultima fila no llega al borde del panel */
		PIDE(hud_mejora(g, geo.seleccion.x + geo.seleccion.w / 2, geo.seleccion.y +
			geo.seleccion.h - 2, an, al, &quien) < 0);
	}
	PIDE(hud_geometria(g, w, h, &geo));
	for (y = geo.seleccion.y; y < geo.seleccion.y + geo.seleccion.h; y += 4)
		for (x = geo.seleccion.x; x < geo.seleccion.x + geo.seleccion.w; x += 4)
			if (hud_mejora(g, x, y, w, h, &quien) == EE_MEJORA_ATAQUE) {
				px = x;
				py = y;
			}
	memcpy(antes, m->stock[0], sizeof antes);
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, px, py, w, h, 0);
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, px, py, w, h);
	PIDE(m->mejoras.n == 1 && m->mejoras.lista[0].en_marcha == EE_MEJORA_ATAQUE + 1 &&
		!g->aviso_error && g->aviso_ms > 0 && m->entities[cual].selected);
	raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, px, py, w, h, 0);
	raton_suelta(g, EE_PLAY_BOTON_IZQUIERDO, px, py, w, h);
	PIDE(g->aviso_error); /* ya esta en marcha */
	raton_pulsa(g, EE_PLAY_BOTON_DERECHO, px, py, w, h, 0);
	raton_suelta(g, EE_PLAY_BOTON_DERECHO, px, py, w, h);
	PIDE(!m->mejoras.lista[0].en_marcha && !memcmp(antes, m->stock[0], sizeof antes));
	/* con dos elegidas no hay casillas */
	i = ee_sk_spawn(m, ARQUERO, 0, 0.3f * m->width, 0.6f * m->height);
	PIDE(i >= 0);
	m->entities[i].selected = 1;
	PIDE(hud_mejora(g, px, py, w, h, &quien) < 0);
	return 0;
}
