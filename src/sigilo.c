/* SPDX-License-Identifier: GPL-3.0-only */
/* Unidades que se ocultan: datos, quien las descubre y cuando se delatan. */
#include "ee/sigilo.h"

#include "ee/ee.h"

#include <stdlib.h>
#include <string.h>

#define FILA_BASE 1948u
#define FILA_AOC 1960u
#define CAMPO_ID 116u
#define CAMPO_ALCANCE_MIN 128u
#define CAMPO_ATACA_SUELO 436u /* un byte */
#define CAMPO_ANGULO 528u
#define CAMPO_SIGILO 816u
#define SIGILO_MAX 1000u

static float lee_f32(const unsigned char *p)
{
	uint32_t bits = ee_u32(p);
	float v;

	memcpy(&v, &bits, sizeof v);
	return v;
}

int ee_sigilo_carga(ee_ssa *archivo, ee_sigilo_db *db)
{
	int indice = ee_ssa_find(archivo, "db/dbobjects.dat");
	const unsigned char *bytes;
	void *datos = NULL;
	size_t largo = 0, fila;
	uint32_t n, i;

	memset(db, 0, sizeof *db);
	if (indice < 0 || ee_ssa_read(archivo, (uint32_t)indice, &datos, &largo) != 0)
		return -1;
	bytes = (const unsigned char *)datos;
	n = largo >= 4 ? ee_u32(bytes) : 0;
	fila = n >= 1 && n <= 2048 && (largo - 4) % n == 0 ? (largo - 4) / n : 0;
	if (fila != FILA_BASE && fila != FILA_AOC) {
		free(datos);
		return -1;
	}
	db->objetos = (ee_sigilo_objeto *)ee_calloc(n, sizeof *db->objetos);
	db->n = n;
	for (i = 0; i < n; i++) {
		const unsigned char *f = bytes + 4 + (size_t)i * fila;
		ee_sigilo_objeto *o = &db->objetos[i];
		uint32_t sigilo = ee_u32(f + CAMPO_SIGILO);
		float minimo = lee_f32(f + CAMPO_ALCANCE_MIN);

		if (ee_u32(f + CAMPO_ID) != i)
			continue; /* fila vacia */
		o->sigilo = sigilo <= SIGILO_MAX ? (float)sigilo : 0.0f;
		o->alcance_min = minimo > 0.0f && minimo <= 1000.0f ? minimo : 0.0f;
		o->ataca_suelo = f[CAMPO_ATACA_SUELO] == 1;
		o->sale_vertical = lee_f32(f + CAMPO_ANGULO) == 90.0f;
	}
	free(datos);
	return 0;
}

void ee_sigilo_libera(ee_sigilo_db *db)
{
	free(db->objetos);
	memset(db, 0, sizeof *db);
}

const ee_sigilo_objeto *ee_sigilo_de(const ee_sigilo_db *db, uint32_t id)
{
	static const ee_sigilo_objeto ninguno;

	return db && id < db->n ? &db->objetos[id] : &ninguno;
}

int ee_oculto_clase(const ee_sigilo_db *db, const ee_economy_object *objeto)
{
	if (!objeto || !(ee_sigilo_de(db, objeto->id)->sigilo > 0.0f))
		return EE_OCULTO_NO;
	return objeto->family == EE_FAMILIA_SUBMARINO ? EE_OCULTO_SUMERGIDO : EE_OCULTO_SIGILO;
}

float ee_sigilo_sonar(const ee_sigilo_db *db, const ee_economy_db *economia,
		const ee_economy_object *objeto)
{
	const ee_economy_object *presa = economia ? ee_economy_get(economia, EE_ID_SUBMARINO) :
		NULL;
	float tope;

	if (!objeto || !presa)
		return 0.0f;
	/* sin dbfamily.dat o sin clase de ataque el multiplicador es 1 y no dice nada */
	if (EE_SOLO_DETECTORES && (!economia->multipliers || !(objeto->attack > 0.0f) ||
		objeto->attack_class >= EE_FAMILY_CLASSES ||
		!(ee_economy_multiplier(economia, objeto, presa) > 0.0f)))
		return 0.0f;
	tope = ee_sigilo_de(db, presa->id)->sigilo;
	return tope > 0.0f && tope < objeto->sight ? tope : objeto->sight;
}

void ee_oculto_ataca(ee_oculto *o, const ee_vision *v, int atacado, float x, float y)
{
	ee_jugadores quienes = ee_vision_companeros(v, atacado);

	if (v)
		quienes |= ee_vision_quien_ve(v, x, y, 0.0f);
	/* lo que quede de un ataque anterior sigue contando */
	o->a_quien = (ee_jugadores)(o->delatado > 0.0f ? o->a_quien | quienes : quienes);
	o->delatado = EE_DELATADO;
}

void ee_oculto_paso(ee_oculto *o, float dt)
{
	if (!(o->delatado > 0.0f))
		return;
	o->delatado -= dt;
	if (!(o->delatado > 0.0f)) {
		o->delatado = 0.0f;
		o->a_quien = 0;
	}
}

int ee_oculto_ve(const ee_oculto *o, int clase, const ee_vision *v, int dueno, int jugador,
		float x, float y)
{
	if (jugador < 0 || jugador >= EE_VISION_JUGADORES)
		return 0;
	if (!v || jugador == dueno || (dueno >= 0 && dueno < EE_VISION_JUGADORES &&
		(v->aliados[jugador] & EE_JUGADOR(dueno))))
		return 1;
	if (o && clase != EE_OCULTO_NO && o->delatado > 0.0f && (o->a_quien & EE_JUGADOR(jugador)))
		return 1; /* tambien fuera de su vista: se sabe de donde ha venido el golpe */
	if (!ee_vision_ve(v, jugador, x, y))
		return 0;
	if (clase == EE_OCULTO_SUMERGIDO)
		return ee_vision_sonar(v, jugador, x, y);
	if (clase == EE_OCULTO_SIGILO)
		return o && (o->cerca & v->aliados[jugador]) != 0;
	return 1;
}

ee_jugadores ee_oculto_quien_ve(const ee_oculto *o, int clase, const ee_vision *v, int dueno,
		float x, float y, float medio)
{
	ee_jugadores quienes;
	int j;

	if (!v || clase == EE_OCULTO_NO)
		return (ee_jugadores)(ee_vision_quien_ve(v, x, y, medio) |
			ee_vision_companeros(v, dueno));
	quienes = 0;
	for (j = 0; j < EE_VISION_JUGADORES; j++)
		if (ee_oculto_ve(o, clase, v, dueno, j, x, y))
			quienes |= EE_JUGADOR(j);
	return quienes;
}
