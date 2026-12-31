/* SPDX-License-Identifier: GPL-3.0-only */
/* Conversion de los sacerdotes; ver ee/conversion.h. */
#include "ee/conversion.h"

/* VALORES PROPIOS, para ajustar aqui. Gastar los 100 de poder da, con los 4 por segundo de los
 * datos, 25 s de descanso, que es justo lo que dice el sacerdote en +140. */
const ee_conversion_reglas ee_conversion_normal = {
	.coste = 100.0f,
	.persona = 1.0f,    /* 4 s */
	.pesado = 2.0f,     /* 8 s */
	.religioso = 2.0f,  /* 8 s */
	.edificio = 5.0f,   /* 20 s */
	.margen = 1.0f,
	.olvido = 2.0f,
	.heroes = 0,
	.barcos = 0,
	.maravillas = 0,
	.capitolio = 0
};

int ee_conversion_puede(const ee_conversion_reglas *r, const ee_conversion_caso *c)
{
	unsigned rasgos = c->victima->rasgos;

	if (!(c->sacerdote->convierte > 0.0f))
		return EE_CONV_NO_CONVIERTE;
	if (!c->enemigos)
		return EE_CONV_NO_ENEMIGO;
	if (c->sacerdote->rasgos & EE_RASGO_ASIMILA) {
		/* el Poseidon solo puede con los robots, y para eso no hace falta investigar */
		if (!(rasgos & EE_RASGO_ASIMILABLE))
			return EE_CONV_INMUNE;
		return c->protegido ? EE_CONV_PROTEGIDO : EE_CONV_SE_PUEDE;
	}
	if (!(rasgos & EE_RASGO_CONVERTIBLE) || ((rasgos & EE_RASGO_HEROE) && !r->heroes) ||
		((rasgos & EE_RASGO_BARCO) && !r->barcos) ||
		((rasgos & EE_RASGO_MARAVILLA) && !r->maravillas) ||
		(c->victima_id == 41u && !r->capitolio))
		return EE_CONV_INMUNE;
	if ((rasgos & EE_RASGO_RELIGIOSO) && !(c->mejora && c->mejora->religiosos))
		return EE_CONV_FALTA_IMPRENTA;
	if ((rasgos & EE_RASGO_EDIFICIO) && !(c->mejora && c->mejora->edificios))
		return EE_CONV_FALTA_MISION;
	if (c->en_obras)
		return EE_CONV_EN_OBRAS;
	return c->protegido ? EE_CONV_PROTEGIDO : EE_CONV_SE_PUEDE;
}

float ee_conversion_tiempo(const ee_conversion_reglas *r, const ee_religion_objeto *sacerdote,
		const ee_religion_objeto *victima, uint32_t poblacion)
{
	float veces = poblacion > 1 ? r->pesado : r->persona;

	if (victima->rasgos & EE_RASGO_EDIFICIO)
		veces = r->edificio;
	else if (victima->rasgos & EE_RASGO_RELIGIOSO)
		veces = r->religioso;
	return sacerdote->convierte * veces;
}

int ee_conversion_paso(ee_conversion *c, const ee_conversion_reglas *r, int victima,
		float distancia, float alcance, float celda, float segundos, int cabe, float *poder,
		float dt)
{
	int cerca;

	if (c->victima != victima) {
		c->victima = victima;
		c->avance = 0.0f;
	}
	/* para empezar hay que estar a su alcance; para seguir, vale el margen */
	cerca = distancia <= alcance + (c->avance > 0.0f ? r->margen * celda : 0.0f);
	if (!cerca || *poder < r->coste) {
		c->avance -= r->olvido > 0.0f ? dt / r->olvido : 1.0f;
		if (c->avance < 0.0f)
			c->avance = 0.0f;
		return cerca ? EE_PREDICA_ESPERA : EE_PREDICA_ACERCATE;
	}
	c->avance += segundos > 0.0f ? dt / segundos : 1.0f;
	if (c->avance < 1.0f)
		return EE_PREDICA_SIGUE;
	c->avance = 1.0f;
	if (!cabe)
		return EE_PREDICA_SIN_SITIO;
	c->victima = -1;
	c->avance = 0.0f;
	*poder -= r->coste;
	return EE_PREDICA_HECHO;
}
