/* SPDX-License-Identifier: GPL-3.0-only */
/* Heroes y maravillas en ee-play; ver ee-play-maravillas.h. */
#include "ee-play-maravillas.h"
#include "ee-play-hud.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* Un salto asi en el reloj de la partida es que se ha cargado otra. */
#define SALTO 5.0f
/* Lo que duran el aviso de una maravilla y su marca en el minimapa. */
#define MARCA_MS 8000

void maravillas_hace(const ee_sk_match *m, uint32_t id, char *buf, size_t n)
{
	static const char *const maravilla[EE_SK_MARAVILLAS] = {
		"",
		"Los sacerdotes convierten a varios",
		"Murallas y torres: +50 % de vida",
		"Revela el agua de los alrededores",
		"M\xe1s poblaci\xf3n tuya, menos enemiga",
		"Ves todos los edificios enemigos",
		"Tus unidades se curan solas poco a poco",
		"Moral para todas tus naves"
	};
	float radio = 0.0f;
	int moral = ee_sk_aura(m, id, &radio);

	buf[0] = '\0';
	if (ee_sk_wonder_kind(m, id))
		snprintf(buf, n, "%s", maravilla[ee_sk_wonder_kind(m, id)]);
	else if (ee_sk_hero_kind(m, id) == EE_SK_GUERRERO && moral)
		snprintf(buf, n, "Moral +%d a los tuyos a menos de %d", moral,
			(int)(radio / EE_SK_CELDA_JUEGO + 0.5f));
	else if (ee_sk_hero_kind(m, id) == EE_SK_ESTRATEGA)
		snprintf(buf, n, "Cura a los tuyos y tiene el grito de guerra");
}

void maravillas_meta(const ee_sk_match *m, char *buf, size_t n)
{
	buf[0] = '\0';
	if (m->maravillas_meta)
		snprintf(buf, n, "Con %d en pie durante %d min se gana: tienes %d", m->maravillas_meta,
			ee_sk_wonder_minutes(m), ee_sk_wonder_count(m, mi_equipo, 1));
}

int maravillas_reloj(const play_game *g, int k, int *team, char *buf, size_t n)
{
	const ee_sk_match *m = &g->skirmish;
	int t, falta;

	for (t = 0; t < m->n_jugadores; t++) {
		unsigned bando = m->maravillas_bando[t];
		char quien[48];

		/* cada bando, una vez: con el primero de los suyos */
		if (!(m->maravillas_falta[t] > 0.0f) || (bando & ((1u << t) - 1u)) || k--)
			continue;
		falta = (int)ceilf(m->maravillas_falta[t]);
		*team = bando >> mi_equipo & 1u ? mi_equipo : t;
		if (*team == mi_equipo) {
			snprintf(buf, n, "Ganas por tus maravillas en %d:%02d", falta / 60, falta % 60);
		} else {
			nombre_de_jugador(g, t, quien, sizeof quien);
			snprintf(buf, n, "%s gana por sus maravillas en %d:%02d", quien, falta / 60,
				falta % 60);
		}
		return 1;
	}
	return 0;
}

/* En que parte del mapa cae, con el norte arriba como en el minimapa. */
static const char *donde_cae(const ee_sk_match *m, float x, float y)
{
	static const char *const zona[3][3] = {
		{ "al suroeste", "al sur", "al sureste" },
		{ "al oeste", "en el centro", "al este" },
		{ "al noroeste", "al norte", "al noreste" }
	};
	int cx = (int)(3.0f * x / m->width), cy = (int)(3.0f * y / m->height);

	return zona[cy < 0 ? 0 : cy > 2 ? 2 : cy][cx < 0 ? 0 : cx > 2 ? 2 : cx];
}

int maravillas_vigila(play_game *g)
{
	enum { NADA, OBRA, HECHA };
	static float antes = -1.0f;
	static unsigned char estaba[EE_SK_MAX_ENTITIES];
	const ee_sk_match *m = &g->skirmish;
	int callado = m->time < antes || m->time > antes + SALTO, escrito = 0;
	size_t i;

	antes = m->time;
	for (i = 0; i < EE_SK_MAX_ENTITIES; i++) {
		const ee_sk_entity *e = i < m->n_entities ? &m->entities[i] : NULL;
		int ahora = !e || !e->alive || !e->building || !ee_sk_wonder_kind(m, e->type_id) ? NADA :
			e->under_construction ? OBRA : HECHA;
		int nueva = ahora > estaba[i];
		char quien[48];

		estaba[i] = (unsigned char)ahora;
		if (!nueva || callado || (e->team == mi_equipo && ahora == OBRA))
			continue;
		nombre_de_jugador(g, e->team, quien, sizeof quien);
		if (e->team == mi_equipo)
			snprintf(g->aviso, sizeof g->aviso, "Maravilla terminada: %s",
				hud_nombre_objeto(m, e->type_id));
		else
			snprintf(g->aviso, sizeof g->aviso, "%s ha %s una maravilla %s: %s", quien,
				ahora == HECHA ? "terminado" : "empezado", donde_cae(m, e->x, e->y),
				hud_nombre_objeto(m, e->type_id));
		g->aviso_error = ee_sk_enemigos(m, mi_equipo, e->team);
		g->aviso_ms = MARCA_MS;
		g->maravilla_ms = MARCA_MS;
		g->maravilla_x = e->x;
		g->maravilla_y = e->y;
		escrito = 1;
	}
	return escrito;
}

int maravillas_final(const play_game *g, char *buf, size_t n)
{
	const ee_sk_match *m = &g->skirmish;
	char quien[48];

	if (!m->maravillas_gana)
		return 0;
	if (m->maravillas_bando[m->maravillas_gana - 1] >> mi_equipo & 1u) {
		snprintf(buf, n, "Has ganado por tus maravillas");
	} else {
		nombre_de_jugador(g, m->maravillas_gana - 1, quien, sizeof quien);
		snprintf(buf, n, "%s ha ganado por sus maravillas", quien);
	}
	return 1;
}
