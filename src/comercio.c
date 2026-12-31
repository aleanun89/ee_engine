/* SPDX-License-Identifier: GPL-3.0-only */
/* Cuentas del comercio entre puertos; ver ee/comercio.h. Los numeros son propios. */
#include "ee/comercio.h"

#include "ee/economy.h"

/* Oro por celda de una ruta muy corta, y a que distancia se dobla. Como lo que se gana crece
 * mas deprisa que lo que se tarda, un puerto lejano siempre compensa. A 60 celdas un barco
 * da algo mas que un ciudadano en una mina pegada al deposito. */
#define ORO_POR_CELDA 0.10f
#define CELDAS_DOBLE 400.0f

/* Equivalencias: cuantas unidades de cada recurso valen una de oro. Salen de lo que saca un
 * ciudadano por minuto con el deposito a cinco celdas (granja 12,4, madera 13,0, piedra 5,6,
 * oro 9,6 y hierro 9,6), para que ningun recurso salga mas a cuenta que los demas. */
static const float por_oro[] = {
	[EE_RESOURCE_FOOD] = 1.30f,
	[EE_RESOURCE_WOOD] = 1.35f,
	[EE_RESOURCE_STONE] = 0.60f,
	[EE_RESOURCE_GOLD] = 1.00f,
	[EE_RESOURCE_IRON] = 1.00f
};

float ee_comercio_por_oro(uint32_t recurso)
{
	return recurso < sizeof por_oro / sizeof por_oro[0] ? por_oro[recurso] : 0.0f;
}

float ee_comercio_viaje(float celdas, uint32_t recurso, int barcos)
{
	float oro;

	if (!(celdas >= EE_COMERCIO_MINIMO))
		return 0.0f;
	if (celdas > EE_COMERCIO_MAXIMO)
		celdas = EE_COMERCIO_MAXIMO;
	oro = ORO_POR_CELDA * celdas * (1.0f + celdas / CELDAS_DOBLE);
	if (barcos > EE_COMERCIO_BARCOS)
		oro *= (float)EE_COMERCIO_BARCOS / (float)barcos;
	return oro * ee_comercio_por_oro(recurso);
}

float ee_comercio_tiempo(float celdas, float velocidad)
{
	return velocidad > 0.0f ? 2.0f * (celdas / velocidad + EE_COMERCIO_PARADA) : 0.0f;
}

float ee_comercio_por_minuto(float celdas, uint32_t recurso, int barcos, float velocidad)
{
	float tiempo = ee_comercio_tiempo(celdas, velocidad);

	return tiempo > 0.0f ? 60.0f * ee_comercio_viaje(celdas, recurso, barcos) / tiempo : 0.0f;
}
