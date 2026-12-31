/* SPDX-License-Identifier: GPL-3.0-only */
/* Tipos de jugador automatico; ver ee/caracter-ia.h. */
#include "ee/caracter-ia.h"

#include <stddef.h>

static const ee_caracter tipos[EE_CARACTERES] = {
	[EE_CARACTER_ESTANDAR] = {
		"Est\341ndar", "Equilibrada: econom\355a, \351pocas y ataques cada vez mayores.", 1,
		16, 4, 32, 45, 8,
		0.0f, 180.0f, 4, 2, 12, 0.0f,
		3, 0, 2, 0,
		4, 2, 3, 12, 12, 0, 4, 50, EE_CARACTER_LO_NORMAL, EE_CARACTER_LO_NORMAL,
		{ 100, 100, 100, 100, 100 },
		{ 30, 0 }, 0.0f, 0, 0,
		1, 1, 2, 1,
		1, 4, 3, 2,
		3, 1, 1
	},
	/* menos gente y menos ladrillo: todo lo que entra se va en soldados */
	[EE_CARACTER_BELICA] = {
		"B\351lica", "Ataca antes, m\341s a menudo y con m\341s tropas; descuida la econom\355a.", 1,
		12, 3, 24, 30, 6,
		0.0f, 75.0f, 4, 3, 24, 0.0f,
		4, 0, 0, 0,
		1, 4, 2, 12, 8, 6, 8, 35, 0, 0,
		{ 110, 100, 120, 140, 130 },
		{ 20, 1 }, 0.0f, 0, 0,
		1, 0, 1, 1,
		1, 8, 2, 1,
		4, 1, 2
	},
	[EE_CARACTER_PACIFICA] = {
		"Pac\355fica", "Crece, se defiende y acepta alianzas; casi solo ataca si la atacan.", 1,
		20, 5, 45, 60, 12,
		600.0f, 600.0f, 8, 2, 12, 3000.0f,
		6, 4, 4, 0,
		6, 1, 4, 16, 16, 3, 3, 60, 1, 2,
		{ 100, 120, 80, 60, 100 },
		{ 60, 0 }, 240.0f, 1500, 25,
		1, 1, 1, 0,
		1, 2, 4, 4,
		2, 0, 2
	},
	[EE_CARACTER_DEFENSIVA] = {
		"Defensiva", "Torres, murallas y tropas en casa; ataca tarde y con lo que le sobra.", 1,
		16, 4, 36, 45, 8,
		900.0f, 420.0f, 8, 2, 16, 0.0f,
		10, 8, 8, 1,
		4, 2, 3, 12, 12, 6, 5, 50, EE_CARACTER_LO_NORMAL, EE_CARACTER_LO_NORMAL,
		{ 90, 140, 70, 80, 110 },
		{ 40, 0 }, 420.0f, 0, 0,
		1, 1, 2, 0,
		1, 3, 5, 6,
		3, 0, 2
	},
	[EE_CARACTER_COMERCIANTE] = {
		"Comerciante", "Puertos, rutas y aliados; con lo que gana avanza de \351poca y ataca tarde.", 1,
		18, 4, 34, 50, 10,
		720.0f, 360.0f, 6, 2, 12, 0.0f,
		5, 2, 2, 0,
		4, 1, 4, 12, 10, 3, 4, 60, 3, 8,
		{ 100, 100, 100, 80, 110 },
		{ 55, 0 }, 180.0f, 1000, 20,
		1, 1, 1, 0,
		1, 4, 3, 2,
		5, 1, 1
	},
	/* menos soldados: los pone el enemigo */
	[EE_CARACTER_RELIGIOSA] = {
		"Religiosa", "Templos, sacerdotes que convierten a los enemigos y profetas.", 1,
		16, 4, 38, 50, 8,
		360.0f, 270.0f, 5, 2, 10, 0.0f,
		4, 1, 3, 0,
		4, 1, 3, 12, 14, 3, 3, 60, EE_CARACTER_LO_NORMAL, EE_CARACTER_LO_NORMAL,
		{ 100, 110, 90, 80, 100 },
		{ 35, 0 }, 0.0f, 0, 0,
		2, 1, 8, 2,
		1, 2, 2, 2,
		1, 0, 1
	}
};

const ee_caracter *ee_caracter_de(int tipo)
{
	return tipo >= 0 && tipo < EE_CARACTERES ? &tipos[tipo] : NULL;
}

int ee_caracter_elige(int tipo, uint32_t semilla, int jugador)
{
	uint32_t h = semilla ^ ((uint32_t)jugador + 1u) * 0x9e3779b9u;
	int k, hay = 0, cual;

	if (tipo != EE_CARACTER_AZAR)
		return tipo >= 0 && tipo < EE_CARACTERES && tipos[tipo].disponible ? tipo :
			EE_CARACTER_ESTANDAR;
	/* se revuelven los bits: las semillas suelen ser numeros seguidos */
	h = (h ^ h >> 16) * 0x45d9f3bu;
	h = (h ^ h >> 16) * 0x45d9f3bu;
	h ^= h >> 16;
	for (k = 0; k < EE_CARACTERES; k++)
		hay += tipos[k].disponible;
	cual = (int)(h % (uint32_t)hay);
	for (k = 0; k < EE_CARACTERES; k++)
		if (tipos[k].disponible && cual-- == 0)
			return k;
	return EE_CARACTER_ESTANDAR;
}

static int menor(int a, int b)
{
	return a < b ? a : b;
}

int ee_caracter_ciudadanos(const ee_caracter *c, unsigned epoca, int tope, int escala)
{
	int meta = menor(c->ciudadanos_inicio + c->ciudadanos_epoca * (int)epoca, c->ciudadanos_maximo);

	return menor(meta * (escala > 0 ? escala : 1),
		(int)((float)c->ciudadanos_parte / 100.0f * (float)tope));
}

int ee_caracter_oleada(const ee_caracter *c, int n, int escala)
{
	if (escala < 1)
		escala = 1;
	/* la primera no crece con el limite de unidades: asi es como ha sido siempre */
	return menor(c->oleada_inicio + c->oleada_crece * escala * n, c->oleada_maxima * escala);
}

int ee_caracter_toca(const ee_caracter *c, float hora, int ha_atacado, float sin_atacar,
		int le_han_atacado)
{
	if (hora < c->primera_oleada || (hora < c->sin_motivo_desde && !le_han_atacado))
		return 0;
	return !ha_atacado || sin_atacar >= c->entre_oleadas;
}

int ee_caracter_envia(const ee_caracter *c, float reserva, float reserva_del_aliado)
{
	float sobra = reserva - (float)c->envia_desde;

	if (c->envia_desde <= 0 || !(sobra > 0.0f) || !(sobra < 1.0e8f) ||
		!(reserva_del_aliado < 0.5f * (float)c->envia_desde))
		return 0;
	return (int)(sobra * (float)c->envia_parte / 100.0f);
}
