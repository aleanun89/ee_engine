/* SPDX-License-Identifier: GPL-3.0-only */
/* Decisiones de economia, obras y epocas del rival; ver ee/plan-ia.h. */
#include "ee/plan-ia.h"

#include <string.h>

/* Los numeros que cambian con el tipo de jugador estan en src/caracter-ia.c. */
#define GRANJAS_GRANERO 8
/* Torres que levanta antes que las murallas quien las quiere. */
#define TORRES_PRIMERO 2
/* Con mas obras a medias que estas no empieza un aeropuerto ni un astillero. */
#define OBRAS_AEROPUERTO 2

static const ee_caracter *su_caracter(const ee_plan_estado *e)
{
	return e->caracter ? e->caracter : ee_caracter_de(EE_CARACTER_ESTANDAR);
}

/* Lista de deseos a medio recorrer: lo que queda por gastar y lo que falta por juntar. */
typedef struct {
	float queda[EE_PLAN_RECURSOS];
	float pide[EE_PLAN_RECURSOS];
	float reserva[EE_PLAN_RECURSOS];
	int apartado; /* 1 si ya se ahorra para algo */
} lista;

/* Siguiente deseo. Devuelve 1 si se puede pagar ya con lo que dejan los anteriores; si no,
 * aparta su coste. */
static int desea(lista *l, const float *coste)
{
	int k, llega = 1;

	for (k = 0; k < EE_PLAN_RECURSOS; k++)
		llega &= coste[k] <= 0.0f || l->queda[k] >= coste[k];
	for (k = 0; k < EE_PLAN_RECURSOS; k++) {
		l->queda[k] -= coste[k];
		l->pide[k] += coste[k];
		if (!llega)
			l->reserva[k] += coste[k];
	}
	l->apartado |= !llega;
	return llega;
}

/* Lo que se va a seguir gastando, solo para repartir a la gente. */
static void preve(lista *l, const float *coste, int veces)
{
	int k;

	for (k = 0; veces > 0 && k < EE_PLAN_RECURSOS; k++)
		l->pide[k] += coste[k] * (float)veces;
}

static int menor(int a, int b)
{
	return a < b ? a : b;
}

int ee_plan_ciudadanos(const ee_plan_estado *e)
{
	return ee_caracter_ciudadanos(su_caracter(e), e->epoca, e->tope, e->escala);
}

/* Desea la obra si se puede levantar; la primera que se pueda pagar es la elegida. */
static void desea_obra(const ee_plan_estado *e, ee_plan_decision *d, lista *l, int cual)
{
	if (e->obra[cual].disponible && desea(l, e->obra[cual].coste) && d->obra < 0)
		d->obra = cual;
}

/* Los edificios que pide la epoca siguiente, los que de paso sirvan de algo: con dos
 * cuarteles se entrena a dos a la vez. */
static void desea_edificios(const ee_plan_estado *e, ee_plan_decision *d, lista *l)
{
	static const int solo_un_cuartel[] = {
		EE_PLAN_TROPAS, EE_PLAN_AEROPUERTO, EE_PLAN_CUARTEL, EE_PLAN_TEMPLO, EE_PLAN_UNIVERSIDAD,
		EE_PLAN_ASENTAMIENTO, EE_PLAN_HOSPITAL
	};
	static const int pocos[] = {
		EE_PLAN_TROPAS, EE_PLAN_AEROPUERTO, EE_PLAN_TEMPLO, EE_PLAN_UNIVERSIDAD, EE_PLAN_ASENTAMIENTO,
		EE_PLAN_HOSPITAL, EE_PLAN_CUARTEL
	};
	static const int muchos[] = {
		EE_PLAN_TROPAS, EE_PLAN_AEROPUERTO, EE_PLAN_TEMPLO, EE_PLAN_UNIVERSIDAD, EE_PLAN_HOSPITAL,
		EE_PLAN_CUARTEL, EE_PLAN_ASENTAMIENTO
	};
	const ee_caracter *c = su_caracter(e);
	const int *orden = e->obra[EE_PLAN_CUARTEL].tiene < c->cuarteles ? solo_un_cuartel :
		e->obra[EE_PLAN_ASENTAMIENTO].tiene < c->asentamientos ? pocos : muchos;
	size_t i;

	for (i = 0; i < sizeof pocos / sizeof pocos[0]; i++) {
		if (!e->obra[orden[i]].disponible ||
			(orden[i] == EE_PLAN_AEROPUERTO && e->obra[orden[i]].tiene >= c->aeropuertos) ||
			(orden[i] == EE_PLAN_HOSPITAL && e->obra[orden[i]].tiene) ||
			(orden[i] == EE_PLAN_TEMPLO && e->obra[orden[i]].tiene >= c->templos) ||
			(orden[i] == EE_PLAN_UNIVERSIDAD && e->obra[orden[i]].tiene >= c->universidades))
			continue;
		desea_obra(e, d, l, orden[i]);
		preve(l, e->obra[orden[i]].coste, e->edificios_faltan - 1);
		return;
	}
}

static void desea_epoca(const ee_plan_estado *e, ee_plan_decision *d, lista *l)
{
	if (!e->hay_epoca || e->avanzando)
		return;
	if (e->edificios_faltan > 0)
		desea_edificios(e, d, l);
	/* con los edificios en marcha ya se junta lo que cuesta */
	if (desea(l, e->coste_epoca) && e->edificios_faltan <= 0 && e->edificios_obras <= 0)
		d->avanza = 1;
}

static void desea_soldados(const ee_plan_estado *e, ee_plan_decision *d, lista *l, int hasta)
{
	if (!e->hay_soldado || e->soldados >= hasta)
		return;
	if (e->cabe && !e->hueco && desea(l, e->coste_soldado))
		d->soldado = 1;
	preve(l, e->coste_soldado, menor(hasta - e->soldados - 1, 4));
}

static void desea_comida(const ee_plan_estado *e, ee_plan_decision *d, lista *l)
{
	const ee_plan_obra *granero = &e->obra[EE_PLAN_GRANERO], *granja = &e->obra[EE_PLAN_GRANJA];
	const ee_caracter *c = su_caracter(e);
	int quiere = menor(e->ciudadanos / 2, c->granjas);

	if (e->plazas[EE_RESOURCE_FOOD] >= c->comida_holgada && granja->tiene == 0)
		return;
	if (granja->tiene >= quiere || e->plazas[EE_RESOURCE_FOOD] >= quiere + 2)
		return;
	if (granja->tiene < GRANJAS_GRANERO * granero->tiene)
		desea_obra(e, d, l, EE_PLAN_GRANJA);
	else
		desea_obra(e, d, l, EE_PLAN_GRANERO);
}

static void desea_religiosos(const ee_plan_estado *e, ee_plan_decision *d, lista *l)
{
	if (e->hay_religioso && e->cabe && desea(l, e->coste_religioso))
		d->religioso = 1;
}

void ee_plan_decide(const ee_plan_estado *e, ee_plan_decision *d)
{
	const ee_caracter *c = su_caracter(e);
	int meta = ee_plan_ciudadanos(e), escala = e->escala > 0 ? e->escala : 1, k;
	int toca = !e->espera && (!e->ha_atacado || e->sin_atacar >= c->entre_oleadas);
	lista l;

	memset(d, 0, sizeof *d);
	memset(&l, 0, sizeof l);
	d->obra = -1;
	memcpy(l.queda, e->reservas, sizeof l.queda);

	/* sin gente no hay nada: primero unos pocos, el cuartel y los que lo defiendan */
	if (toca && e->ciudadanos >= c->ciudadanos_minimo) {
		if (!e->obra[EE_PLAN_CUARTEL].tiene)
			desea_obra(e, d, &l, EE_PLAN_CUARTEL);
		desea_soldados(e, d, &l, e->oleada + c->guardia);
	}
	if (e->ciudadanos < meta) {
		if (e->cabe && !e->hueco && e->cola_ciudadanos < 2 && desea(&l, e->coste_ciudadano))
			d->ciudadano = 1;
		preve(&l, e->coste_ciudadano, menor(meta - e->ciudadanos - 1, 5));
	}
	if (e->ciudadanos >= c->ciudadanos_minimo || !l.apartado) {
		if (!e->obra[EE_PLAN_CUARTEL].tiene && (!toca || e->ciudadanos < c->ciudadanos_minimo))
			desea_obra(e, d, &l, EE_PLAN_CUARTEL);
		if (!toca)
			desea_soldados(e, d, &l, c->defensa * escala);
		/* quien pelea con sacerdotes no los deja para cuando le sobre */
		if (c->sacerdotes > c->defensa) {
			if (!e->obra[EE_PLAN_TEMPLO].tiene)
				desea_obra(e, d, &l, EE_PLAN_TEMPLO);
			desea_religiosos(e, d, &l);
		}
		desea_comida(e, d, &l);
		if (e->lejos)
			desea_obra(e, d, &l, EE_PLAN_ASENTAMIENTO);
		/* antes que la epoca: entre islas, sin barcos no hay guerra ni lo que falte */
		desea_obra(e, d, &l, EE_PLAN_PUERTO);
		if (e->hay_barco == 1 && e->cabe && desea(&l, e->coste_barco))
			d->barco = 1;
	}
	if (2 * e->ciudadanos >= meta) {
		if (e->obra[EE_PLAN_ANTIAEREO].tiene < c->antiaereos)
			desea_obra(e, d, &l, EE_PLAN_ANTIAEREO);
		/* quien vive detras de una muralla no la deja para cuando le sobre: un par de torres y
		 * el cinturon, trozo a trozo, con la piedra que ninguna otra cosa espera */
		if (c->murallas && 2 * e->soldados >= c->defensa) {
			if (!e->en_obras && e->obra[EE_PLAN_TORRE].tiene < TORRES_PRIMERO)
				desea_obra(e, d, &l, EE_PLAN_TORRE);
			desea_obra(e, d, &l, EE_PLAN_MURALLA);
		}
		/* con el aeropuerto hecho salen baratos: hierro, que casi nadie mas pide. La primera
		 * escuadrilla, antes que la epoca, y los demas, con lo que sobre */
		if (e->hay_avion > 1 && e->cabe && 2 * e->soldados >= c->defensa && desea(&l, e->coste_avion))
			d->avion = 1;
		if (e->hay_barco == 3 && e->cabe && 2 * e->soldados >= c->defensa && desea(&l, e->coste_barco))
			d->barco = 1;
		if (e->soldados >= c->epoca_despues)
			desea_epoca(e, d, &l);
		if (!toca)
			desea_soldados(e, d, &l, e->oleada + c->guardia);
		if (c->sacerdotes <= c->defensa && e->soldados >= c->defensa)
			desea_religiosos(e, d, &l);
		if (e->soldados >= c->defensa && e->en_obras <= OBRAS_AEROPUERTO)
			desea_obra(e, d, &l, EE_PLAN_ASTILLERO);
		if (e->hay_barco == 2 && e->cabe && e->soldados >= c->defensa && desea(&l, e->coste_barco))
			d->barco = 1;
		if (e->hay_avion == 1 && e->cabe && e->soldados >= c->defensa && desea(&l, e->coste_avion))
			d->avion = 1;
		if (e->hay_medico && e->cabe && desea(&l, e->coste_medico))
			d->medico = 1;
		if (e->obra[EE_PLAN_AEROPUERTO].tiene < c->aeropuertos && e->en_obras <= OBRAS_AEROPUERTO &&
			2 * e->soldados >= c->defensa)
			desea_obra(e, d, &l, EE_PLAN_AEROPUERTO);
		if (!e->en_obras) {
			if (e->obra[EE_PLAN_CASA].tiene < c->casas)
				desea_obra(e, d, &l, EE_PLAN_CASA);
			desea_obra(e, d, &l, EE_PLAN_TROPAS);
			if (e->obra[EE_PLAN_TEMPLO].tiene < c->templos)
				desea_obra(e, d, &l, EE_PLAN_TEMPLO);
			if (e->obra[EE_PLAN_UNIVERSIDAD].tiene < c->universidades)
				desea_obra(e, d, &l, EE_PLAN_UNIVERSIDAD);
			if (!e->obra[EE_PLAN_HOSPITAL].tiene)
				desea_obra(e, d, &l, EE_PLAN_HOSPITAL);
			if (e->obra[EE_PLAN_TORRE].tiene < c->torres)
				desea_obra(e, d, &l, EE_PLAN_TORRE);
			if (e->obra[EE_PLAN_CUARTEL].tiene < escala)
				desea_obra(e, d, &l, EE_PLAN_CUARTEL);
		}
	}
	memcpy(d->reserva, l.reserva, sizeof d->reserva);
	for (k = 0; k < EE_PLAN_RECURSOS; k++) {
		l.pide[k] -= e->reservas[k];
		if (l.pide[k] < 0.0f)
			l.pide[k] = 0.0f;
	}
	ee_plan_reparte(l.pide, e->ritmo, e->plazas, e->ciudadanos - e->cola_ciudadanos, d->reparto);
}

void ee_plan_reparte(const float necesidad[EE_PLAN_RECURSOS],
		const float ritmo[EE_PLAN_RECURSOS], const int plazas[EE_PLAN_RECURSOS], int n,
		int reparto[EE_PLAN_RECURSOS])
{
	int k;

	memset(reparto, 0, EE_PLAN_RECURSOS * sizeof *reparto);
	for (; n > 0; n--) {
		int peor = -1;
		float mas = 0.0f;

		/* uno mas donde mas se tarda. El que no tiene a nadie tarda lo que tardaria uno
		 * solo, y va antes que cualquiera que ya tenga */
		for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++) {
			float tarda;

			if (!(ritmo[k] > 0.0f) || reparto[k] >= plazas[k])
				continue;
			/* lo que no hace falta, solo si sobra gente */
			tarda = (necesidad[k] > 0.0f ? 1000.0f * necesidad[k] : 1.0f) /
				(ritmo[k] * (reparto[k] ? (float)reparto[k] : 0.5f));
			if (tarda > mas) {
				mas = tarda;
				peor = k;
			}
		}
		if (peor < 0)
			return;
		reparto[peor]++;
	}
}

int ee_plan_mueve(const int ahora[EE_PLAN_RECURSOS], const int reparto[EE_PLAN_RECURSOS],
		int *de, int *a)
{
	int k, sobra = 0, falta = 0;

	*de = *a = -1;
	for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++) {
		if (ahora[k] - reparto[k] > sobra) {
			sobra = ahora[k] - reparto[k];
			*de = k;
		}
		if (reparto[k] - ahora[k] > falta) {
			falta = reparto[k] - ahora[k];
			*a = k;
		}
	}
	/* por uno de diferencia no se mueve a nadie, salvo que no haya ninguno */
	return *de >= 0 && *a >= 0 && (falta > 1 || sobra > 1 || !ahora[*a]);
}

float ee_plan_ritmo(float ms, float carga, float distancia, float velocidad, float bono)
{
	float viaje;

	if (!(ms > 0.0f) || !(carga > 0.0f) || !(velocidad > 0.0f))
		return 0.0f;
	viaje = 2.0f * (distancia > 0.0f ? distancia : 0.0f) / velocidad;
	return carga * (1.0f + bono) / (carga * ms / 1000.0f + viaje);
}

int ee_plan_compensa_poblar(float trae, float parte, float coste, float plazo)
{
	return trae * parte * plazo >= coste && trae > 0.0f && parte > 0.0f;
}
