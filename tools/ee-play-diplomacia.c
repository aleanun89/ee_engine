/* SPDX-License-Identifier: GPL-3.0-only */
/* Diplomacia con los demas jugadores; ver ee-play-diplomacia.h. */
#include "ee-play-diplomacia.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

enum { HACE_NADA = 0, HACE_ALIANZA, HACE_PAZ, HACE_ROMPE, HACE_ACEPTA, HACE_RECHAZA };

static const char *const recursos[5] = { "Comida", "Madera", "Piedra", "Oro", "Hierro" };
static const int cantidades[DIP_CANTIDADES] = { 100, 500, 1000, 0 };

/* El nombre de un jugador, corto para que quepa en una frase. Valen dos a la vez. */
static const char *quien(const play_game *g, int k)
{
	static char nombre[2][40];
	static int cual;
	char *d = nombre[cual = !cual];

	nombre_de_jugador(g, k, d, sizeof nombre[0]);
	return d;
}

int dip_hay(const play_game *g)
{
	return g->skirmish.n_jugadores > 2;
}

static int en_juego(const play_game *g, int k)
{
	const ee_alianzas *a = &g->skirmish.alianzas;

	return a->estado[k] == EE_JUG_EN_JUEGO && a->estado[mi_equipo] == EE_JUG_EN_JUEGO;
}

void dip_relacion(const play_game *g, int k, char *destino, size_t n)
{
	const ee_alianzas *a = &g->skirmish.alianzas;
	const char *t;

	if (a->estado[k] != EE_JUG_EN_JUEGO)
		t = "Eliminado";
	else if (a->propuesta[k][mi_equipo])
		t = a->propuesta[k][mi_equipo] == EE_REL_ALIADO ? "Te pide alianza" : "Te pide la paz";
	else if (ee_alianzas_espera(a, mi_equipo, k) > 0.0f) {
		snprintf(destino, n, "Tregua: %d s", (int)ceilf(ee_alianzas_espera(a, mi_equipo, k)));
		return;
	} else
		t = ee_alianzas_aliados(a, mi_equipo, k) ? "Aliado" : ee_alianzas_enemigos(a, mi_equipo, k) ? "Enemigo" :
			"En paz";
	snprintf(destino, n, "%s", t);
}

static int que_hace(const play_game *g, int k, int cual)
{
	const ee_alianzas *a = &g->skirmish.alianzas;

	if (a->propuesta[k][mi_equipo])
		return cual ? HACE_RECHAZA : HACE_ACEPTA;
	if (ee_alianzas_aliados(a, mi_equipo, k))
		return cual ? HACE_ROMPE : HACE_NADA;
	if (!cual)
		return HACE_ALIANZA;
	return ee_alianzas_enemigos(a, mi_equipo, k) || ee_alianzas_espera(a, mi_equipo, k) > 0.0f ? HACE_PAZ :
		HACE_ROMPE;
}

const char *dip_boton(const play_game *g, int k, int cual, int *activo)
{
	const ee_alianzas *a = &g->skirmish.alianzas;
	int que = que_hace(g, k, cual);

	*activo = que != HACE_NADA && !a->fijas && en_juego(g, k);
	if ((que == HACE_ALIANZA || que == HACE_PAZ) && a->insiste[mi_equipo][k] > 0.0f)
		*activo = 0; /* acaba de decir que no */
	switch (que) {
	case HACE_PAZ: return "Pedir la paz";
	case HACE_ROMPE: return ee_alianzas_aliados(a, mi_equipo, k) ? "Romper" : "Declarar guerra";
	case HACE_ACEPTA: return "Aceptar";
	case HACE_RECHAZA: return "Rechazar";
	default: return "Pedir alianza";
	}
}

/* Lo que ha pasado con una orden de diplomacia, para la pantalla. `aliados`: si lo erais antes de
 * romper; -1, no se sabe. */
void dip_cuenta(const play_game *g, const ee_orden *o, const ee_orden_resultado *r, int aliados,
		char *nota, size_t n)
{
	int k = o->a, espera = (int)ceilf(ee_alianzas_espera(&g->skirmish.alianzas, mi_equipo, k));

	if (!r->hecha)
		return;
	switch (o->que) {
	case EE_ORD_PROPONE:
		if (r->motivo < 0)
			snprintf(nota, n, "Propuesta enviada a %s.", quien(g, k));
		else if (r->motivo == EE_RESP_SI)
			snprintf(nota, n, o->b == EE_REL_ALIADO ? "%s acepta: ya sois aliados." :
				"%s acepta: est\xe1is en paz.", quien(g, k));
		else
			snprintf(nota, n, r->motivo == EE_RESP_SIN_RIVAL ?
				"%s dice que no: se quedar\xed" "a sin enemigos." :
				r->motivo == EE_RESP_TRAIDOR ?
				"%s dice que no: has roto demasiadas alianzas." :
				"%s dice que no le interesa.", quien(g, k));
		break;
	case EE_ORD_ROMPE:
		if (aliados < 0)
			snprintf(nota, n, "Rompes con %s. En %d segundos ser\xe9is enemigos.", quien(g, k),
				espera);
		else
			snprintf(nota, n, aliados ? "Alianza rota. En %d segundos ser\xe9is enemigos." :
				"Guerra declarada. En %d segundos ser\xe9is enemigos.", espera);
		break;
	case EE_ORD_ENVIA:
		snprintf(nota, n, "%s: %d para %s, y %d de comisi\xf3n.", recursos[o->b - EE_RESOURCE_FOOD],
			o->c, quien(g, k), ee_alianzas_coste_envio(o->c, ee_sk_commission(&g->skirmish,
			mi_equipo)) - o->c);
		break;
	default:
		snprintf(nota, n, o->b ? "Has aceptado la propuesta de %s." :
			"Has rechazado la propuesta de %s.", quien(g, k));
		break;
	}
}

static void manda(play_game *g, const ee_orden *o, char *nota, size_t n)
{
	int aliados = ee_alianzas_aliados(&g->skirmish.alianzas, mi_equipo, o->a);
	ee_orden_resultado r;

	if (manda_orden(g, o, &r) && !g->red) /* en red se cuenta al hacerse: orden_hecha */
		dip_cuenta(g, o, &r, aliados, nota, n);
}

void dip_pulsa(play_game *g, int k, int cual, char *nota, size_t n)
{
	int activo, que = que_hace(g, k, cual);
	ee_orden o = { .a = k };

	(void)dip_boton(g, k, cual, &activo);
	if (!activo)
		return;
	o.que = que == HACE_ALIANZA || que == HACE_PAZ ? EE_ORD_PROPONE :
		que == HACE_ROMPE ? EE_ORD_ROMPE : EE_ORD_CONTESTA;
	o.b = o.que == EE_ORD_PROPONE ? que == HACE_ALIANZA ? EE_REL_ALIADO : EE_REL_NEUTRAL :
		que == HACE_ACEPTA;
	manda(g, &o, nota, n);
}

/* ------------------------------------------------------------------ envios */

void dip_recurso(const play_game *g, int recurso, char *destino, size_t n)
{
	snprintf(destino, n, "%s: %d", recursos[recurso],
		(int)g->skirmish.stock[mi_equipo][EE_RESOURCE_FOOD + recurso]);
}

const char *dip_cantidad(int cantidad)
{
	static const char *const textos[DIP_CANTIDADES] = { "100", "500", "1000", "Todo" };

	return textos[cantidad];
}

static int cuanto(const play_game *g, int recurso, int cantidad)
{
	return cantidades[cantidad] ? cantidades[cantidad] :
		ee_alianzas_envio_maximo(g->skirmish.stock[mi_equipo][EE_RESOURCE_FOOD + recurso],
			ee_sk_commission(&g->skirmish, mi_equipo));
}

int dip_puede_enviar(const play_game *g, int k, int recurso, int cantidad)
{
	int n = cuanto(g, recurso, cantidad);

	return en_juego(g, k) && k != mi_equipo && n > 0 &&
		g->skirmish.stock[mi_equipo][EE_RESOURCE_FOOD + recurso] >=
			(float)ee_alianzas_coste_envio(n, ee_sk_commission(&g->skirmish, mi_equipo));
}

void dip_envia(play_game *g, int k, int recurso, int cantidad, char *nota, size_t n)
{
	ee_orden o = { .que = EE_ORD_ENVIA, .a = k, .b = EE_RESOURCE_FOOD + recurso,
		.c = cuanto(g, recurso, cantidad) };

	if (dip_puede_enviar(g, k, recurso, cantidad))
		manda(g, &o, nota, n);
}

const char *dip_ayuda(const play_game *g)
{
	static char texto[160];

	snprintf(texto, sizeof texto, "%s Mandar recursos cuesta un %d %% m\xe1s de lo que llega%s.",
		g->skirmish.alianzas.fijas ? "Las alianzas son fijas." :
		"Al romper una alianza hay un minuto de tregua.", ee_sk_commission(&g->skirmish, mi_equipo),
		ee_sk_commission(&g->skirmish, mi_equipo) > 25 ? "; la Ley comercial lo baja" : "");
	return texto;
}

/* ------------------------------------------------------------------ avisos */

/* El texto de un aviso, o 0 si no le importa al jugador. */
static int texto_aviso(const play_game *g, const ee_alianzas_aviso *v, char *t, size_t n)
{
	int conmigo = v->de == mi_equipo || v->a == mi_equipo, otro = v->de != mi_equipo ? v->de : v->a;

	switch (v->que) {
	case EE_AVISO_PROPONE:
		if (v->a != mi_equipo)
			return 0;
		snprintf(t, n, v->dato == EE_REL_ALIADO ?
			"%s te propone una alianza (F6)" : "%s te pide la paz (F6)", quien(g, otro));
		return 1;
	case EE_AVISO_ACUERDO:
		if (conmigo)
			snprintf(t, n, v->dato == EE_REL_ALIADO ? "%s y t\xfa sois aliados" :
				"%s y t\xfa est\xe1is en paz", quien(g, otro));
		else
			snprintf(t, n, v->dato == EE_REL_ALIADO ? "%s y %s son aliados" :
				"%s y %s est\xe1n en paz", quien(g, v->de), quien(g, v->a));
		return 1;
	case EE_AVISO_ROMPE:
		if (v->a == mi_equipo)
			snprintf(t, n, "%s rompe contigo: guerra en %d segundos", quien(g, otro), v->dato);
		else if (v->de != mi_equipo)
			snprintf(t, n, "%s rompe con %s", quien(g, v->de), quien(g, v->a));
		else
			return 0; /* lo acaba de hacer el */
		return 1;
	case EE_AVISO_GUERRA:
		if (!conmigo)
			return 0;
		snprintf(t, n, "Est\xe1s en guerra con %s", quien(g, otro));
		return 1;
	case EE_AVISO_ENVIO:
		if (v->a != mi_equipo || v->dato < EE_RESOURCE_FOOD || v->dato > EE_RESOURCE_IRON)
			return 0;
		snprintf(t, n, "%s te manda recursos: %s", quien(g, otro),
			recursos[v->dato - EE_RESOURCE_FOOD]);
		return 1;
	case EE_AVISO_ELIMINADO:
		if (v->de == mi_equipo)
			return 0;
		snprintf(t, n, "Fuera de la partida: %s", quien(g, v->de));
		return 1;
	default: return 0;
	}
}

void dip_avisa(play_game *g)
{
	const ee_alianzas *a = &g->skirmish.alianzas;

	if (g->avisos_vistos > a->n_avisos)
		g->avisos_vistos = 0; /* otra partida */
	if (a->n_avisos - g->avisos_vistos > EE_ALIANZAS_AVISOS)
		g->avisos_vistos = a->n_avisos - EE_ALIANZAS_AVISOS;
	while (dip_hay(g) && g->aviso_ms <= 0 && g->avisos_vistos < a->n_avisos) {
		const ee_alianzas_aviso *v = &a->avisos[g->avisos_vistos++ % EE_ALIANZAS_AVISOS];

		if (!texto_aviso(g, v, g->aviso, sizeof g->aviso))
			continue;
		/* los envios llegan de varios en varios: van en un solo aviso */
		while (v->que == EE_AVISO_ENVIO && g->avisos_vistos < a->n_avisos) {
			const ee_alianzas_aviso *w = &a->avisos[g->avisos_vistos % EE_ALIANZAS_AVISOS];
			size_t n = strlen(g->aviso);

			if (w->que != EE_AVISO_ENVIO || w->a != mi_equipo || w->de != v->de ||
				w->dato < EE_RESOURCE_FOOD || w->dato > EE_RESOURCE_IRON)
				break;
			snprintf(g->aviso + n, sizeof g->aviso - n, ", %s", recursos[w->dato - EE_RESOURCE_FOOD]);
			g->avisos_vistos++;
		}
		g->aviso_error = v->que == EE_AVISO_GUERRA || (v->que == EE_AVISO_ROMPE && v->a == mi_equipo);
		muestra_aviso(g);
	}
}
