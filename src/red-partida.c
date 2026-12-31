/* SPDX-License-Identifier: GPL-3.0-only */
/* Lo que una partida en red hace con la simulacion: el paso, las huellas y quien es quien. */
#include "red-interno.h"

#include "ee/caracter-ia.h"
#include "ee/ee.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void ee_red_un_paso(ee_sk_match *m)
{
	ee_sk_update(m, 0.1f);
	/* ee_sk_update da la partida por perdida cuando cae el jugador 0; aqui solo es uno mas */
	if (m->result && ee_alianzas_fin(&m->alianzas, NULL) == EE_FIN_EN_CURSO)
		m->result = 0;
}

int ee_red_resultado(const ee_sk_match *m, int quien)
{
	unsigned ganan = 0;

	if (quien < 0 || quien >= m->n_jugadores)
		return 0;
	if (ee_alianzas_fin(&m->alianzas, &ganan) != EE_FIN_EN_CURSO)
		return ganan >> quien & 1u ? 1 : -1;
	return m->alianzas.estado[quien] == EE_JUG_ELIMINADO &&
		!(m->alianzas.aliados[quien] & m->alianzas.en_juego) ? -1 : 0;
}

void ee_red_reparte(const ee_red_sala *s, ee_sk_match *m)
{
	int k;

	for (k = 0; k < m->n_jugadores; k++)
		m->ia[k].automatico = s->sitio[k].tipo != EE_RED_PERSONA;
}

void ee_red_deja(ee_sk_match *m, int quien)
{
	if (quien < 0 || quien >= m->n_jugadores)
		return;
	m->ia[quien].automatico = 1;
	m->ia[quien].caracter = EE_CARACTER_ESTANDAR;
}

uint64_t ee_red_huella(ee_sk_match *m)
{
	struct { int elegida; unsigned grupos; } *aparte =
		ee_malloc((m->n_entities + 1) * sizeof *aparte);
	uint64_t huella;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		aparte[i].elegida = m->entities[i].selected;
		aparte[i].grupos = m->entities[i].grupos;
		m->entities[i].selected = 0;
		m->entities[i].grupos = 0;
	}
	huella = ee_guardado_huella(m);
	for (i = 0; i < m->n_entities; i++) {
		m->entities[i].selected = aparte[i].elegida;
		m->entities[i].grupos = aparte[i].grupos;
	}
	free(aparte);
	return huella;
}

/* Entre +0 y -0, las de cada biblioteca devuelven uno u otro segun el orden, y el compilador puede
 * cambiar ese orden. Estas no lo miran, y el Makefile hace que todo el programa las use con otro
 * nombre (-Dfmaxf=ee_fmaxf): asi sale lo mismo en todas partes. */
float fmaxf(float a, float b)
{
	if (a != a || b != b)
		return a != a ? b : a;
	return a > b || (a == b && !signbit(a)) ? a : b;
}

float fminf(float a, float b)
{
	if (a != a || b != b)
		return a != a ? b : a;
	return a < b || (a == b && signbit(a)) ? a : b;
}

/* FNV-1a sobre los bits de cada resultado. */
static uint64_t suma(uint64_t h, float v)
{
	uint32_t u;
	int k;

	memcpy(&u, &v, 4);
	for (k = 0; k < 4; k++)
		h = (h ^ (u >> 8 * k & 0xffu)) * 1099511628211ull;
	return h;
}

uint64_t ee_red_calculo(void)
{
	/* `volatile` para que las haga el equipo que juega, no el compilador */
	volatile float a, b;
	uint64_t h = 14695981039346656037ull;
	uint32_t azar = 12345u;
	int k;

	for (k = 0; k < 20000; k++) {
		float x, y;

		azar = azar * 1664525u + 1013904223u;
		a = (float)(azar >> 8) / 4099.0f;
		azar = azar * 1664525u + 1013904223u;
		b = (float)(azar >> 12) / 977.0f - 500.0f;
		x = a;
		y = b;
		h = suma(h, sqrtf(x * x + y * y));
		h = suma(h, x / (fabsf(y) + 0.1f) - y * 0.3f);
		h = suma(h, floorf(y) + ceilf(x) * fminf(x, y) - fmaxf(y, 0.7f));
		h = suma(h, (float)((double)x * 0.1 + (double)y / 3.0));
		h = suma(h, (float)(int)(y * 1.7f) + (float)(unsigned)x);
		h = suma(h, x * y + x - x * 0.333f); /* distinto si se funde en una sola cuenta */
	}
	for (k = 0; k < 4; k++) { /* con cada signo del cero */
		a = k & 1 ? -0.0f : 0.0f;
		b = k & 2 ? -0.0f : 0.0f;
		h = suma(suma(h, fmaxf(a, b)), fminf(a, b));
	}
	return h;
}

const char *ee_red_motivo(int motivo)
{
	static const char *const textos[EE_RED_MOTIVOS] = {
		[EE_RED_BIEN] = "puede jugar",
		[EE_RED_SE_VA] = "se ha ido",
		[EE_RED_CORTE] = "ha perdido la conexi\xf3n",
		[EE_RED_SILENCIO] = "no contesta",
		[EE_RED_ATASCO] = "no segu\xed" "a el ritmo de la partida",
		[EE_RED_SEPARADA] = "llevaba una partida distinta de la de los dem\xe1s",
		[EE_RED_OTRA_VERSION] = "tiene otra versi\xf3n del motor",
		[EE_RED_OTRO_CALCULO] = "tiene un equipo que no calcula igual",
		[EE_RED_LLENA] = "no cabe: la partida est\xe1 llena",
		[EE_RED_EMPEZADA] = "llega tarde: la partida ya ha empezado",
		[EE_RED_EXPULSADO] = "ha sido expulsado",
		[EE_RED_MAL_MENSAJE] = "ha mandado algo que no se entiende",
		[EE_RED_INUNDA] = "mandaba demasiadas \xf3rdenes",
		[EE_RED_NO_CONECTA] = "no se ha podido conectar",
		[EE_RED_OTROS_DATOS] = "tiene otros datos del juego",
		[EE_RED_SIN_JUEGO] = "no tiene ese juego",
		[EE_RED_SIN_MAPA] = "no tiene el mapa",
		[EE_RED_OTRO_MAPA] = "tiene un mapa distinto con el mismo nombre",
		[EE_RED_NO_CARGA] = "no ha podido cargar la partida",
		[EE_RED_OTRO_INICIO] = "ha cargado una partida distinta",
		[EE_RED_RELAY_NO] = "no llega al relay",
		[EE_RED_RELAY_TLS] = "no se f\xed" "a del relay",
		[EE_RED_RELAY_SIN_TLS] = "no puede cifrar la conexi\xf3n",
		[EE_RED_RELAY_CODIGO] = "tiene un c\xf3" "digo que no vale",
		[EE_RED_RELAY_LLENO] = "no cabe en el relay"
	};

	return motivo >= 0 && motivo < EE_RED_MOTIVOS ? textos[motivo] : "";
}

const char *ee_red_motivo_propio(int motivo)
{
	static const char *const textos[EE_RED_MOTIVOS] = {
		[EE_RED_BIEN] = "",
		[EE_RED_SE_VA] = "El anfitri\xf3n se ha ido.",
		[EE_RED_CORTE] = "Se ha cortado la conexi\xf3n con el anfitri\xf3n.",
		[EE_RED_SILENCIO] = "El anfitri\xf3n no contesta.",
		[EE_RED_ATASCO] = "Tu equipo no segu\xed" "a el ritmo de la partida.",
		[EE_RED_SEPARADA] = "Tu partida ha dejado de ser igual que la del anfitri\xf3n y se ha cortado.",
		[EE_RED_OTRA_VERSION] = "El anfitri\xf3n tiene otra versi\xf3n del motor.",
		[EE_RED_OTRO_CALCULO] = "Tu equipo y el del anfitri\xf3n no calculan igual: no pueden jugar juntos.",
		[EE_RED_LLENA] = "La partida est\xe1 llena.",
		[EE_RED_EMPEZADA] = "La partida ya ha empezado.",
		[EE_RED_EXPULSADO] = "El anfitri\xf3n te ha expulsado.",
		[EE_RED_MAL_MENSAJE] = "Ha llegado algo que no se entiende y se ha cortado la conexi\xf3n.",
		[EE_RED_INUNDA] = "Has mandado demasiadas \xf3rdenes a la vez.",
		[EE_RED_NO_CONECTA] = "No se ha podido conectar: comprueba la direcci\xf3n y el cortafuegos.",
		[EE_RED_OTROS_DATOS] = "Tus datos del juego no son iguales que los del anfitri\xf3n.",
		[EE_RED_SIN_JUEGO] = "No tienes el juego de esta partida.",
		[EE_RED_SIN_MAPA] = "No tienes el mapa de esta partida.",
		[EE_RED_OTRO_MAPA] = "Tu mapa no es igual que el del anfitri\xf3n.",
		[EE_RED_NO_CARGA] = "No se ha podido cargar la partida.",
		[EE_RED_OTRO_INICIO] = "Tu partida no ha empezado igual que la del anfitri\xf3n.",
		[EE_RED_RELAY_NO] = "No se ha podido hablar con el relay: comprueba su direcci\xf3n y la conexi\xf3n a internet.",
		[EE_RED_RELAY_TLS] = "El certificado del relay no es de fiar, o no se ha podido cifrar: no se ha conectado.",
		[EE_RED_RELAY_SIN_TLS] = "Este equipo no puede cifrar la conexi\xf3n con el relay. En Linux hace falta el programa openssl, versi\xf3n 3.",
		[EE_RED_RELAY_CODIGO] = "Ese c\xf3" "digo no vale o ha caducado: pide otro al anfitri\xf3n.",
		[EE_RED_RELAY_LLENO] = "El relay no admite m\xe1s ahora: demasiados intentos, salas o jugadores."
	};

	return motivo >= 0 && motivo < EE_RED_MOTIVOS ? textos[motivo] : "";
}

/* Los topes de los mensajes: src/red-enlace.c los mira antes de guardar nada. */
size_t red_tope(int tipo)
{
	switch (tipo) {
	case RED_HOLA: return 64;
	case RED_PIDE: return 8 + EE_CIV_FICHERO_MAX;
	case RED_COMPRUEBA: return 8;
	case RED_CARGADA: return 24;
	case RED_ORDEN: return EE_ORDEN_BYTES + 1;
	case RED_VOY: return 16;
	case RED_ADIOS:
	case RED_LATIDO:
	case RED_INICIO: return 1;
	case RED_CHAT:
	case RED_AVISO: return 8 + EE_RED_CHAT;
	case RED_PAUSA: return 3;
	case RED_SALA: return 4096 + EE_SK_TEAMS * (64 + EE_CIV_FICHERO_MAX);
	case RED_CARGA: return 8;
	case RED_TURNO: return 400000;
	case RED_ESPERA:
	case RED_FUERA: return 2;
	default: return 0;
	}
}
