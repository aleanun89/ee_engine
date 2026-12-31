/* SPDX-License-Identifier: GPL-3.0-only */
/* Comprobaciones de los heroes, las maravillas y la victoria por ellas, en un mapa llano con un
 * mar al fondo. */
#include "ee-play.h"
#include "ee-play-hud.h"
#include "ee-play-maravillas.h"
#include "ee/ee.h"
#include "ee/skirmish.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LADO 120.0f
#define COSTA 80.0f

enum { GARROTE = 20, TORRE = 47, NAVE_CAPITAL = 730, FRAGATA = 122, EPOCA = 5 };

/* Falla diciendo donde. */
#define PIDE(condicion) do { \
	if (!(condicion)) { \
		printf("  maravillas, linea %d: %s\n", __LINE__, #condicion); \
		return -1; \
	} \
} while (0)

static float relieve_llano(const void *datos, float x, float y)
{
	(void)datos;
	(void)x;
	(void)y;
	return 0.0f;
}

static int suelo_con_mar(const void *datos, float x, float y)
{
	(void)datos;
	(void)x;
	return y > COSTA ? EE_SK_SUELO_AGUA : EE_SK_SUELO_TIERRA;
}

static void pasa(ee_sk_match *m, float segundos)
{
	int paso, n = (int)(segundos * 10.0f + 0.5f);

	for (paso = 0; paso < n; paso++)
		ee_sk_update(m, 0.1f);
}

/* Una capital por jugador, lejos unas de otras, y nadie que piense. */
static void empieza(const play_game *g, ee_sk_match *m, int jugadores, unsigned epoca)
{
	int team, r;

	ee_sk_init(m, &g->economy, LADO, LADO, EE_PLAY_RATE_SCALE);
	if (g->has_religion)
		(void)ee_sk_set_religion(m, &g->religion);
	ee_sk_set_techtree(m, &g->techtree);
	m->relieve = relieve_llano;
	ee_sk_set_ground(m, suelo_con_mar, NULL);
	if (jugadores > 2)
		(void)ee_sk_set_players(m, jugadores, NULL, 1);
	for (team = 0; team < jugadores; team++)
		m->epoch[team] = epoca;
	ee_sk_reset(m);
	m->ia_parada = 1;
	for (team = 0; team < jugadores; team++) {
		m->capital[team] = ee_sk_spawn(m, EE_SK_CAPITAL_ID, team, 12.0f + 45.0f * (float)team, 12.0f);
		for (r = 0; r < 7; r++)
			m->stock[team][r] = 20000.0f;
	}
	pasa(m, 0.1f);
}

/* El heroe de esa clase que se puede hacer ahora, o 0. En `cuantos`, si hay mas de uno. */
static uint32_t heroe_de(const ee_sk_match *m, int clase, int *cuantos)
{
	uint32_t ids[EE_SK_ROSTER_MAX], cual = 0;
	size_t n = ee_sk_roster(m, ids, EE_SK_ROSTER_MAX), i;

	*cuantos = 0;
	for (i = 0; i < n; i++)
		if (ee_sk_hero_kind(m, ids[i]) == clase && ee_sk_available(m, 0, ids[i])) {
			cual = ids[i];
			++*cuantos;
		}
	return cual;
}

static uint32_t maravilla_de(const ee_sk_match *m, int poder)
{
	uint32_t ids[EE_SK_ROSTER_MAX];
	size_t n = ee_sk_roster_buildings(m, ids, EE_SK_ROSTER_MAX), i;

	for (i = 0; i < n; i++)
		if (ee_sk_wonder_kind(m, ids[i]) == poder)
			return ids[i];
	return 0;
}

static int pon(ee_sk_match *m, int poder, int team, float x, float y)
{
	int k = ee_sk_spawn_object(m, maravilla_de(m, poder), team, x, y, 1);

	pasa(m, 0.1f);
	return k;
}

static int prueba_heroes(const play_game *g, ee_sk_match *m)
{
	int clase, n, quien[3] = { -1, -1, -1 }, cerca, lejos, otro, i;
	uint32_t id[3] = { 0 };
	unsigned e, con = 0, distintos = 0;
	float radio = 0.0f;
	char texto[160];

	/* de cada clase no hay dos a elegir en la misma epoca, y casi todas tienen */
	empieza(g, m, 2, EPOCA);
	for (e = 0; e < g->economy.n_epochs; e++)
		for (clase = EE_SK_ESTRATEGA; clase <= EE_SK_GUERRERO; clase++) {
			uint32_t cual;

			m->epoch[0] = e;
			ee_sk_reset(m);
			cual = heroe_de(m, clase, &n);
			con += cual != 0;
			distintos += cual && cual != id[clase];
			id[clase] = cual ? cual : id[clase];
			PIDE(n <= 1);
		}
	/* desde el Cobre, y otro mejor en cada epoca hasta la ultima, menos en la decimosegunda: en
	 * los datos, los suyos piden una mejora de la siguiente */
	PIDE(con == 2 * (g->economy.n_epochs - 2) && distintos == con - 2);
	m->epoch[0] = EPOCA;
	ee_sk_reset(m);
	for (n = 0; n < 7; n++)
		m->stock[0][n] = 20000.0f;
	for (clase = EE_SK_ESTRATEGA; clase <= EE_SK_GUERRERO; clase++) {
		id[clase] = heroe_de(m, clase, &n);
		PIDE(id[clase] && ee_sk_trains(m, EE_SK_CAPITAL_ID, id[clase]));
		maravillas_hace(m, id[clase], texto, sizeof texto);
		PIDE(texto[0]);
		PIDE(ee_sk_queue(m, 0, id[clase]) == 0);
		PIDE(ee_sk_queue(m, 0, id[clase]) != 0); /* ya hay uno encargado */
	}
	pasa(m, 400.0f);
	for (i = 0; i < (int)m->n_entities; i++)
		for (clase = 1; clase < 3; clase++)
			if (m->entities[i].alive && m->entities[i].type_id == id[clase])
				quien[clase] = i;
	PIDE(quien[1] >= 0 && quien[2] >= 0);
	PIDE(ee_sk_queue(m, 0, id[2]) != 0 && ee_sk_heroes(m, 0, EE_SK_GUERRERO) == 1);
	/* el guerrero da moral a los suyos de alrededor, y no a si mismo */
	PIDE(ee_sk_aura(m, id[2], &radio) == 2 && fabsf(radio - 7.0f * EE_SK_CELDA_JUEGO) < 0.01f);
	m->entities[quien[2]].x = 40.0f;
	m->entities[quien[2]].y = 50.0f;
	cerca = ee_sk_spawn(m, GARROTE, 0, 40.0f + radio * 0.8f, 50.0f);
	lejos = ee_sk_spawn(m, GARROTE, 0, 40.0f + radio * 1.3f, 50.0f);
	otro = ee_sk_spawn(m, GARROTE, 1, 40.0f, 50.0f + radio * 0.8f);
	PIDE(ee_sk_morale(m, cerca) == 2 && ee_sk_morale(m, lejos) == 0 && ee_sk_morale(m, otro) == 0 &&
		ee_sk_morale(m, quien[2]) == 0);
	m->entities[quien[2]].alive = 0;
	PIDE(ee_sk_morale(m, cerca) == 0);
	PIDE(ee_sk_queue(m, 0, id[2]) == 0); /* muerto, se puede hacer otro */
	/* el estratega cura */
	m->entities[otro].alive = 0;
	m->entities[quien[1]].x = m->entities[cerca].x + 0.8f;
	m->entities[quien[1]].y = m->entities[cerca].y;
	m->entities[cerca].hp = 5.0f;
	pasa(m, 3.0f);
	PIDE(m->entities[cerca].hp > 8.0f);
	return 0;
}

static int prueba_grito(const play_game *g, ee_sk_match *m)
{
	uint32_t id;
	int heroe, enemigo, casa, suyo, n, tipo;

	if (!g->has_religion)
		return 0;
	empieza(g, m, 2, EPOCA);
	id = heroe_de(m, EE_SK_ESTRATEGA, &n);
	heroe = ee_sk_spawn(m, id, 0, 40.0f, 50.0f);
	enemigo = ee_sk_spawn(m, GARROTE, 1, 45.0f, 50.0f);
	casa = ee_sk_spawn(m, EE_SK_HOUSE_ID, 1, 45.0f, 53.0f);
	suyo = ee_sk_spawn(m, GARROTE, 0, 45.0f, 48.0f);
	for (tipo = EE_CAL_GRITO_7; tipo <= EE_CAL_GRITO_9; tipo++)
		if (ee_sk_casts(m, id) >> tipo & 1u)
			break;
	PIDE(tipo <= EE_CAL_GRITO_9);
	m->entities[heroe].poder = 0.0f;
	PIDE(ee_sk_calamity_state(m, heroe, tipo, -1, 45.0f, 50.0f) == EE_LANZA_SIN_PODER);
	m->entities[heroe].poder = 100.0f;
	(void)ee_sk_order_calamity(m, 0, &heroe, 1, tipo, -1, 45.0f, 50.0f);
	pasa(m, 8.0f);
	PIDE(m->entities[enemigo].pulso > 60.0f);
	PIDE(!(m->entities[casa].pulso > 0.0f) && !(m->entities[suyo].pulso > 0.0f));
	PIDE(m->entities[heroe].poder < 90.0f);
	return 0;
}

static int prueba_poderes(const play_game *g, ee_sk_match *m)
{
	int k, torre, soldado, tope[2], barco, lejos;
	float vida, antes;
	char texto[160];

	empieza(g, m, 2, EPOCA);
	for (k = EE_SK_MARAVILLA_BABILONIA; k <= EE_SK_MARAVILLA_ZEUS; k++) {
		PIDE(maravilla_de(m, k));
		PIDE(ee_sk_available(m, 0, maravilla_de(m, k)));
		maravillas_hace(m, maravilla_de(m, k), texto, sizeof texto);
		PIDE(texto[0]);
	}
	m->epoch[1] = 0;
	PIDE(!ee_sk_available(m, 1, maravilla_de(m, EE_SK_MARAVILLA_ZEUS))); /* desde el Cobre */
	m->epoch[1] = EPOCA;

	/* Ishtar: las torres y murallas aguantan mas mientras este en pie; dos no suman */
	torre = ee_sk_spawn_object(m, TORRE, 0, 40.0f, 40.0f, 1);
	soldado = ee_sk_spawn(m, GARROTE, 0, 30.0f, 50.0f);
	vida = m->entities[torre].max_hp;
	antes = m->entities[soldado].max_hp;
	k = pon(m, EE_SK_MARAVILLA_ISHTAR, 0, 60.0f, 60.0f);
	PIDE(fabsf(m->entities[torre].max_hp - vida * (1.0f + EE_SK_ISHTAR_VIDA)) < 1.0f);
	PIDE(fabsf(m->entities[torre].hp - m->entities[torre].max_hp) < 1.0f);
	PIDE(fabsf(m->entities[soldado].max_hp - antes) < 0.01f);
	m->entities[k].alive = 0;
	pasa(m, 0.1f);
	PIDE(fabsf(m->entities[torre].max_hp - vida) < 1.0f && !m->maravillas[0]);

	/* Zeus: se curan solos, despacio */
	m->entities[soldado].hp = 5.0f;
	pasa(m, 10.0f);
	PIDE(fabsf(m->entities[soldado].hp - 5.0f) < 0.01f);
	k = pon(m, EE_SK_MARAVILLA_ZEUS, 0, 60.0f, 60.0f);
	pasa(m, 10.0f);
	PIDE(m->entities[soldado].hp > 5.0f + 8.0f * EE_SK_ZEUS_CURA &&
		m->entities[soldado].hp < 5.0f + 12.0f * EE_SK_ZEUS_CURA);
	m->entities[k].alive = 0;

	/* Coliseo: sube su tope y baja el del enemigo */
	tope[0] = ee_sk_pop_cap(m, 0);
	tope[1] = ee_sk_pop_cap(m, 1);
	k = pon(m, EE_SK_MARAVILLA_COLISEO, 0, 60.0f, 60.0f);
	PIDE(ee_sk_pop_cap(m, 0) > tope[0] && ee_sk_pop_cap(m, 1) < tope[1] &&
		ee_sk_pop_cap(m, 0) + ee_sk_pop_cap(m, 1) == tope[0] + tope[1]);
	m->entities[k].alive = 0;

	/* Biblioteca: se ve el edificio enemigo, pero no a su soldado */
	soldado = ee_sk_spawn(m, GARROTE, 1, 57.0f, 22.0f);
	ee_sk_set_fog(m, EE_SK_MAPA_POR_EXPLORAR);
	pasa(m, 1.0f);
	ee_sk_view_begin(m, 0);
	k = m->entities[m->capital[1]].alive;
	ee_sk_view_end(m);
	PIDE(!k);
	(void)pon(m, EE_SK_MARAVILLA_BIBLIOTECA, 0, 20.0f, 60.0f);
	pasa(m, 1.0f);
	ee_sk_view_begin(m, 0);
	k = m->entities[m->capital[1]].alive && !m->entities[soldado].alive;
	ee_sk_view_end(m);
	PIDE(k);

	/* Faro: el agua de alrededor, pero no la tierra, ni el agua de mas alla */
	barco = ee_sk_spawn(m, FRAGATA, 1, 30.0f, 88.0f);
	PIDE(barco >= 0 && ee_sk_seen(m, 0, 30.0f, 88.0f) != EE_A_LA_VISTA);
	lejos = ee_sk_seen(m, 0, 40.0f, 60.0f) == EE_A_LA_VISTA;
	(void)pon(m, EE_SK_MARAVILLA_FARO, 0, 20.0f, 74.0f);
	pasa(m, 1.0f);
	PIDE(!lejos && ee_sk_seen(m, 0, 30.0f, 88.0f) == EE_A_LA_VISTA &&
		ee_sk_seen(m, 0, 40.0f, 60.0f) != EE_A_LA_VISTA &&
		ee_sk_seen(m, 0, 20.0f + EE_SK_FARO_ALCANCE * EE_SK_CELDA_JUEGO + 8.0f, 90.0f) != EE_A_LA_VISTA);
	return 0;
}

static int prueba_babilonia(const play_game *g, ee_sk_match *m)
{
	int con, i, sacerdote, v[4], suyos[2];

	if (!g->has_religion)
		return 0;
	for (con = 0; con < 2; con++) {
		empieza(g, m, 2, EPOCA);
		sacerdote = ee_sk_spawn(m, EE_SACERDOTE_ID, 0, 40.0f, 50.0f);
		for (i = 0; i < 4; i++)
			v[i] = ee_sk_spawn(m, EE_SK_CITIZEN_ID, 1, i == 3 ? 66.0f : 44.0f + (float)i, 50.0f);
		if (con)
			(void)pon(m, EE_SK_MARAVILLA_BABILONIA, 0, 20.0f, 60.0f);
		m->entities[sacerdote].poder = 100.0f;
		ee_sk_order_attack(m, 0, &sacerdote, 1, v[0]);
		for (i = 0; i < 600 && m->entities[v[0]].team == 1; i++)
			ee_sk_update(m, 0.1f);
		for (suyos[con] = i = 0; i < 4; i++)
			suyos[con] += m->entities[v[i]].alive && m->entities[v[i]].team == 0;
		if (!con)
			ee_sk_free(m);
	}
	PIDE(suyos[0] == 1 && suyos[1] == 3); /* al que esta lejos, no */
	return 0;
}

static int prueba_estacion(const play_game *g, ee_sk_match *m)
{
	int nave, soldado, k;

	if (!ee_economy_get(&g->economy, 799))
		return 0; /* solo en la expansion */
	empieza(g, m, 2, g->economy.n_epochs - 1);
	nave = ee_sk_spawn(m, NAVE_CAPITAL, 0, 100.0f, 60.0f);
	soldado = ee_sk_spawn(m, GARROTE, 0, 30.0f, 60.0f);
	PIDE(nave >= 0 && ee_sk_morale(m, nave) == 0);
	k = pon(m, EE_SK_MARAVILLA_ESTACION, 0, 20.0f, 60.0f);
	PIDE(k >= 0 && ee_sk_morale(m, nave) == 3 && ee_sk_morale(m, soldado) == 0);
	m->entities[k].alive = 0;
	pasa(m, 0.1f);
	PIDE(ee_sk_morale(m, nave) == 0);
	return 0;
}

static int prueba_victoria(const play_game *g, ee_sk_match *m)
{
	int k, obra;
	float falta;
	char texto[160];

	/* sin haberlo pedido no se gana, por muchas que haya */
	empieza(g, m, 3, EPOCA);
	(void)pon(m, EE_SK_MARAVILLA_ZEUS, 0, 20.0f, 60.0f);
	pasa(m, 2.0f);
	PIDE(!(m->maravillas_falta[0] > 0.0f));
	maravillas_meta(m, texto, sizeof texto);
	PIDE(!texto[0]);

	/* con dos: una en obras no cuenta */
	m->maravillas_meta = 2;
	maravillas_meta(m, texto, sizeof texto);
	PIDE(texto[0]);
	obra = ee_sk_spawn_object(m, maravilla_de(m, EE_SK_MARAVILLA_ZEUS), 0, 40.0f, 60.0f, 1);
	m->entities[obra].under_construction = 1;
	pasa(m, 2.0f);
	PIDE(!(m->maravillas_falta[0] > 0.0f) && ee_sk_wonder_count(m, 0, 0) == 1);
	m->entities[obra].under_construction = 0; /* repetida, vale */
	pasa(m, 10.0f);
	falta = m->maravillas_falta[0];
	PIDE(fabsf(falta - (EE_SK_MARAVILLAS_ESPERA - 10.0f)) < 0.5f && !(m->maravillas_falta[1] > 0.0f));

	/* y mientras corre el reloj, todos saben donde estan */
	ee_sk_set_fog(m, EE_SK_MAPA_POR_EXPLORAR);
	pasa(m, 1.0f);
	ee_sk_view_begin(m, 2);
	k = m->entities[obra].alive && !m->entities[m->capital[0]].alive;
	ee_sk_view_end(m);
	PIDE(k);

	/* si cae, se para, y al volver a tenerla empieza de nuevo */
	m->entities[obra].alive = 0;
	pasa(m, 1.0f);
	PIDE(!(m->maravillas_falta[0] > 0.0f));
	(void)pon(m, EE_SK_MARAVILLA_COLISEO, 0, 40.0f, 60.0f);
	pasa(m, 60.0f);
	PIDE(m->maravillas_falta[0] < EE_SK_MARAVILLAS_ESPERA - 55.0f);

	/* un aliado nuevo las comparte y reinicia el reloj */
	ee_alianzas_pon(&m->alianzas, 0, 1, EE_REL_ALIADO);
	ee_sk_relaciones(m);
	pasa(m, 1.0f);
	PIDE(m->maravillas_falta[0] > EE_SK_MARAVILLAS_ESPERA - 2.0f && m->maravillas_falta[1] > 0.0f &&
		m->maravillas_bando[0] == 3u && m->maravillas_bando[1] == 3u);
	pasa(m, EE_SK_MARAVILLAS_ESPERA - 10.0f);
	PIDE(!m->result && !m->maravillas_gana);
	for (k = 0; k < 200 && !m->result; k++)
		ee_sk_update(m, 0.1f);
	PIDE(m->result == 1 && m->maravillas_gana && m->alianzas.estado[2] == EE_JUG_ELIMINADO &&
		m->alianzas.estado[1] == EE_JUG_EN_JUEGO);
	return 0;
}

/* Lo que sale en pantalla: el reloj de cada bando, los avisos y como ha acabado. */
static int prueba_pantalla(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	char texto[160];
	int team = -1, rival;

	empieza(g, m, 2, EPOCA);
	m->maravillas_meta = 1;
	(void)maravillas_vigila(g);
	PIDE(!maravillas_vigila(g) && !maravillas_reloj(g, 0, &team, texto, sizeof texto));
	rival = ee_sk_spawn_object(m, maravilla_de(m, EE_SK_MARAVILLA_ZEUS), 1, 40.0f, 60.0f, 1);
	m->entities[rival].under_construction = 1;
	PIDE(maravillas_vigila(g) && g->aviso_error && strstr(g->aviso, "empezado") &&
		strstr(g->aviso, "en el centro") && g->maravilla_ms > 0 && g->maravilla_x == m->entities[rival].x);
	PIDE(!maravillas_vigila(g)); /* una vez */
	m->entities[rival].under_construction = 0;
	PIDE(maravillas_vigila(g) && strstr(g->aviso, "terminado"));
	pasa(m, 5.0f);
	PIDE(maravillas_reloj(g, 0, &team, texto, sizeof texto) && team == 1 && strstr(texto, "9:5") &&
		!maravillas_reloj(g, 1, &team, texto, sizeof texto));
	PIDE(!maravillas_final(g, texto, sizeof texto));
	(void)pon(m, EE_SK_MARAVILLA_COLISEO, 0, 20.0f, 60.0f);
	PIDE(maravillas_reloj(g, 0, &team, texto, sizeof texto) && team == 0 &&
		maravillas_reloj(g, 1, &team, texto, sizeof texto) && team == 1);
	pasa(m, EE_SK_MARAVILLAS_ESPERA);
	/* la del rival estaba antes */
	PIDE(m->result && m->maravillas_gana == 2 && maravillas_final(g, texto, sizeof texto) &&
		!strstr(texto, "Has"));
	/* con otra cuenta atras; y de una segunda igual tambien se avisa */
	ee_sk_free(m);
	empieza(g, m, 2, EPOCA);
	m->maravillas_meta = 1;
	m->maravillas_minutos = 2;
	(void)maravillas_vigila(g);
	(void)pon(m, EE_SK_MARAVILLA_ZEUS, 1, 40.0f, 60.0f);
	PIDE(maravillas_vigila(g));
	maravillas_meta(m, texto, sizeof texto);
	PIDE(strstr(texto, "2 min"));
	(void)pon(m, EE_SK_MARAVILLA_ZEUS, 1, 100.0f, 20.0f);
	PIDE(maravillas_vigila(g) && strstr(g->aviso, "al sureste"));
	pasa(m, 110.0f);
	PIDE(!m->result && m->maravillas_falta[1] > 0.0f);
	pasa(m, 15.0f);
	PIDE(m->result == -1 && m->maravillas_gana == 2);
	g->maravilla_ms = 0;
	return 0;
}

int comprueba_maravillas(play_game *g)
{
	static const struct {
		const char *nombre;
		int (*prueba)(const play_game *g, ee_sk_match *m);
	} pruebas[] = {
		{ "heroes", prueba_heroes },
		{ "grito", prueba_grito },
		{ "poderes", prueba_poderes },
		{ "babilonia", prueba_babilonia },
		{ "estacion", prueba_estacion },
		{ "victoria", prueba_victoria },
	};
	ee_sk_match *m;
	size_t i;
	int rc = 0;

	if (!g->has_techtree || !g->has_economy)
		return 0;
	m = (ee_sk_match *)ee_calloc(1, sizeof *m);
	for (i = 0; i < sizeof pruebas / sizeof pruebas[0]; i++) {
		if (pruebas[i].prueba(g, m) != 0) {
			printf("  maravillas: falla %s\n", pruebas[i].nombre);
			rc = -1;
		}
		ee_sk_free(m);
	}
	free(m);
	ee_sk_free(&g->skirmish);
	if (prueba_pantalla(g) != 0) {
		printf("  maravillas: falla pantalla\n");
		rc = -1;
	}
	g->aviso_ms = g->aviso_error = 0;
	g->aviso[0] = '\0';
	return rc;
}
