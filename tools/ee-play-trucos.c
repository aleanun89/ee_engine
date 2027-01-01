/* SPDX-License-Identifier: GPL-3.0-only */
/* Los trucos del juego original. Las frases y lo que hacen salen de listas publicas. */
#include "ee-play-trucos.h"

#include <stdio.h>
#include <string.h>

enum { SUMA, VACIA, REVELA, SUMA_Y_REVELA, GANA, PIERDE, PODER, CURA, VUELO, LISTA };

#define B(r) (1u << (r))
#define TODOS (B(EE_RESOURCE_FOOD) | B(EE_RESOURCE_WOOD) | B(EE_RESOURCE_STONE) | \
	B(EE_RESOURCE_GOLD) | B(EE_RESOURCE_IRON))
#define MUCHO 100000.0f

static const struct {
	const char *frase; /* en minusculas */
	int que;
	unsigned recursos; /* un bit por EE_RESOURCE_* */
	float cuanto;
} truco[] = {
	{ "atm", SUMA, B(EE_RESOURCE_GOLD), 1000.0f },
	{ "you said wood", SUMA, B(EE_RESOURCE_WOOD), 1000.0f },
	{ "rock&roll", SUMA, B(EE_RESOURCE_STONE), 1000.0f },
	{ "creatine", SUMA, B(EE_RESOURCE_IRON), 1000.0f },
	{ "boston food sucks", SUMA, B(EE_RESOURCE_FOOD), 1000.0f },
	{ "all your base are belong to us", SUMA, TODOS, MUCHO },
	{ "my name is methos", SUMA_Y_REVELA, TODOS, MUCHO },
	{ "asus drivers", REVELA, 0u, 0.0f },
	{ "coffee train", CURA, 0u, 0.0f },
	{ "i have the power", PODER, 0u, 0.0f },
	{ "friendly skies", VUELO, 0u, 0.0f },
	{ "the big dig", VACIA, TODOS, 0.0f },
	{ "boston rent", VACIA, B(EE_RESOURCE_GOLD), 0.0f },
	{ "uh, smoke?", VACIA, B(EE_RESOURCE_WOOD), 0.0f },
	{ "un, smoke?", VACIA, B(EE_RESOURCE_WOOD), 0.0f },
	{ "slimfast", VACIA, B(EE_RESOURCE_FOOD), 0.0f },
	{ "mine your own business", VACIA,
		B(EE_RESOURCE_STONE) | B(EE_RESOURCE_GOLD) | B(EE_RESOURCE_IRON), 0.0f },
	{ "win", GANA, 0u, 0.0f },
	{ "somebody set up us the bomb", GANA, 0u, 0.0f },
	{ "ahhhcool", PIERDE, 0u, 0.0f },
	{ "display cheats", LISTA, 0u, 0.0f },
	{ "display cheat", LISTA, 0u, 0.0f }
};

/* En minusculas, sin espacios en los extremos y con uno solo entre palabras. */
static void limpia(const char *texto, char *destino, size_t n)
{
	size_t k = 0;

	for (; *texto && k + 1 < n; texto++) {
		char c = *texto;

		if (c >= 'A' && c <= 'Z')
			c = (char)(c - 'A' + 'a');
		if (c == ' ' && (!k || destino[k - 1] == ' '))
			continue;
		destino[k++] = c;
	}
	while (k && destino[k - 1] == ' ')
		k--;
	destino[k] = '\0';
}

/* Devuelve a cuantas unidades del jugador les ha tocado. */
static int rellena(ee_sk_match *m, int que)
{
	size_t i;
	int n = 0;

	for (i = 0; i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];
		float lleno;

		if (!e->alive || e->building || e->team != mi_equipo)
			continue;
		if (que == CURA) {
			if (e->hp >= e->max_hp)
				continue;
			e->hp = e->max_hp;
		} else if (que == PODER) {
			lleno = ee_sk_power_max(m, e->type_id);
			if (!(lleno > e->poder))
				continue;
			e->poder = lleno;
		} else {
			ee_sk_stats stats;

			ee_sk_stats_team(m, e->team, e->type_id, 0, &stats);
			if (!(stats.tiempo_vuelo > e->combustible))
				continue;
			e->combustible = stats.tiempo_vuelo;
		}
		n++;
	}
	return n;
}

int trucos_prueba(play_game *g, const char *texto, char *respuesta, size_t n)
{
	ee_sk_match *m = &g->skirmish;
	char frase[64];
	size_t i;
	int r, cuantas;

	if (g->red || g->en_red || m->result || mi_equipo < 0 || mi_equipo >= m->n_jugadores)
		return 0;
	limpia(texto, frase, sizeof frase);
	for (i = 0; i < sizeof truco / sizeof truco[0]; i++)
		if (!strcmp(frase, truco[i].frase))
			break;
	if (i == sizeof truco / sizeof truco[0])
		return 0;
	switch (truco[i].que) {
	case SUMA: case SUMA_Y_REVELA: case VACIA:
		for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++)
			if (truco[i].recursos & B(r))
				m->stock[mi_equipo][r] = truco[i].que == VACIA ? 0.0f :
					m->stock[mi_equipo][r] + truco[i].cuanto;
		if (truco[i].que == SUMA_Y_REVELA)
			ee_sk_reveal(m, mi_equipo);
		snprintf(respuesta, n, truco[i].que == VACIA ? "Truco: te quedas sin recursos" :
			truco[i].que == SUMA_Y_REVELA ? "Truco: +%.0f de cada recurso y mapa descubierto" :
			truco[i].recursos == TODOS ? "Truco: +%.0f de cada recurso" : "Truco: +%.0f",
			(double)truco[i].cuanto);
		break;
	case REVELA:
		ee_sk_reveal(m, mi_equipo);
		snprintf(respuesta, n, "Truco: mapa descubierto");
		break;
	case GANA: case PIERDE:
		/* el resultado se apunta como lo ve el jugador 0, y a solas es el de la pantalla */
		m->result = truco[i].que == GANA ? 1 : -1;
		snprintf(respuesta, n, truco[i].que == GANA ? "Truco: victoria" : "Truco: derrota");
		break;
	case LISTA:
		snprintf(respuesta, n, "atm | you said wood | rock&roll | creatine | boston food sucks\n"
			"all your base are belong to us | my name is methos | asus drivers\n"
			"coffee train | i have the power | friendly skies | win | ahhhcool\n"
			"the big dig | boston rent | uh, smoke? | slimfast | mine your own business");
		break;
	default:
		cuantas = rellena(m, truco[i].que);
		snprintf(respuesta, n, truco[i].que == CURA ? "Truco: unidades curadas: %d" :
			truco[i].que == PODER ? "Truco: unidades con todo su poder: %d" :
			"Truco: aviones con el dep\xf3sito lleno: %d", cuantas);
		break;
	}
	return 1;
}
