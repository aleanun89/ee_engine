/* SPDX-License-Identifier: GPL-3.0-only */
/* Comprueba las reglas sueltas, sin partida ni ventana: avance de epoca, granjas, tiros
 * contra murallas y plan del rival. Con las filas reales de los datos del juego. */
#include "ee/economy.h"
#include "ee/ee.h"
#include "ee/granjas.h"
#include "ee/plan-ia.h"
#include "ee/reglas-epoca.h"
#include "ee/ssa.h"
#include "ee/techtree.h"
#include "ee/tiro.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ID_CIUDADANO 32u
#define ID_CENTRO 35u
#define ID_CAPITOLIO 41u

static int pruebas, fallos;

static void espera(int bien, const char *que)
{
	pruebas++;
	if (!bien) {
		fallos++;
		printf("FALLO: %s\n", que);
	}
}

static int casi(float a, float b)
{
	return a - b < 0.01f && b - a < 0.01f;
}

/* ---- avance de epoca ---- */

static void prueba_variantes(ee_ssa *datos)
{
	ee_variante v;
	float r[EE_TECHTREE_RESOURCES];

	espera(ee_variante_carga(datos, EE_VARIANTE_NORMAL, &v) == 0 && casi(v.avance[0], 0.5f) &&
		casi(v.avance[1], 0.8f), "variante normal: 50 % y 80 %");
	espera(ee_variante_carga(datos, EE_VARIANTE_TORNEO, &v) == 0 && casi(v.avance[0], 0.2f) &&
		casi(v.avance[1], 0.5f), "variante de torneo: 20 % y 50 %");
	espera(ee_variante_carga(datos, EE_VARIANTE_ESCENARIO, &v) == 0 && casi(v.avance[0], 1.0f) &&
		casi(v.avance[1], 1.0f), "variante de escenario: a su precio");
	espera(ee_variante_carga(datos, 99, &v) != 0 && casi(v.avance[0], 1.0f),
		"variante que no existe: a su precio");
	espera(ee_reservas_carga(datos, EE_RESERVAS_NORMAL_BAJA, r) == 0 &&
		casi(r[EE_RESOURCE_FOOD], 500.0f) && casi(r[EE_RESOURCE_WOOD], 400.0f) &&
		casi(r[EE_RESOURCE_STONE], 630.0f) && casi(r[EE_RESOURCE_GOLD], 0.0f) &&
		casi(r[EE_RESOURCE_IRON], 0.0f), "reservas iniciales normales");
	espera(ee_reservas_carga(datos, EE_RESERVAS_TORNEO_DEFENSA, r) == 0 &&
		casi(r[EE_RESOURCE_STONE], 500.0f), "reservas de torneo con defensa");
	espera(ee_reservas_carga(datos, 99, r) != 0 && casi(r[EE_RESOURCE_FOOD], 0.0f),
		"reservas que no existen: a cero");
}

static void prueba_epocas(const ee_economy_db *eco, const ee_techtree_db *arbol, ee_ssa *datos)
{
	static const uint32_t cuentan[] = { 34, 54, 64, 62, 43, 35 };
	static const uint32_t no_cuentan[] = { 37, 42, 47, 52, 698, 467, 473 };
	const ee_tech_node *fila = ee_techtree_epoch_node(arbol, 1);
	const float nada[EE_TECHTREE_RESOURCES] = { 0 };
	float coste[EE_TECHTREE_RESOURCES], rico[EE_TECHTREE_RESOURCES];
	ee_variante v;
	ee_avance a;
	unsigned e;
	size_t i;
	int n = 0, r = 0, filas = 0;

	for (e = 1; e < EE_TECHTREE_MAX_EPOCHS; e++) {
		const ee_tech_node *f = ee_techtree_epoch_node(arbol, e);
		int centro = 0, capitolio = 0;
		uint32_t k;

		if (!f)
			break;
		for (k = 0; k < f->n_builders; k++) {
			centro |= f->builders[k] == ID_CENTRO;
			capitolio |= f->builders[k] == ID_CAPITOLIO;
		}
		filas += f->advance_buildings == 2 && centro && capitolio &&
			f->build_time == 120000u + 5000u * e;
	}
	printf("epocas con siguiente: %u\n", e - 1);
	espera(e > 13 && filas == (int)e - 1,
		"cada epoca pide 2 edificios, en el centro o el capitolio, y 120 + 5 n segundos");
	if (!fila)
		return;
	for (i = 0; i < sizeof cuentan / sizeof cuentan[0]; i++) {
		const ee_economy_object *o = ee_economy_get(eco, cuentan[i]);

		n += o && ee_epoca_cuenta(o->id, o->family);
	}
	espera(n == 6, "cuartel, galeria, establo, hospital, asentamiento y centro cuentan");
	for (i = n = 0; i < sizeof no_cuentan / sizeof no_cuentan[0]; i++) {
		const ee_economy_object *o = ee_economy_get(eco, no_cuentan[i]);

		n += o && !ee_epoca_cuenta(o->id, o->family);
	}
	espera(n == 7, "casa, granja, torre, graneros, muralla y puerta no cuentan");

	ee_variante_carga(datos, EE_VARIANTE_NORMAL, &v);
	ee_epoca_coste(fila, &v, 0, coste);
	espera(casi(coste[EE_RESOURCE_FOOD], 425.0f), "la Edad de Piedra, primer avance: 425");
	ee_epoca_coste(ee_techtree_epoch_node(arbol, 2), &v, 1, rico);
	espera(casi(rico[EE_RESOURCE_FOOD], 600.0f) && casi(rico[EE_RESOURCE_GOLD], 320.0f) &&
		casi(rico[EE_RESOURCE_IRON], 320.0f), "la Edad de Cobre, segundo avance: 600 320 320");
	ee_epoca_coste(ee_techtree_epoch_node(arbol, 3), &v, 2, rico);
	espera(casi(rico[EE_RESOURCE_FOOD], 1000.0f), "del tercer avance en adelante, a su precio");
	ee_epoca_coste(fila, NULL, 0, rico);
	espera(casi(rico[EE_RESOURCE_FOOD], 850.0f), "sin variante, a su precio");

	espera(ee_epoca_estado(fila, 0, 1, 2, coste, coste) == EE_EPOCA_OK, "se puede avanzar");
	espera(ee_epoca_estado(NULL, 0, 1, 2, coste, coste) == EE_EPOCA_ULTIMA, "ultima epoca");
	espera(ee_epoca_estado(fila, 1, 1, 2, coste, coste) == EE_EPOCA_EN_CURSO, "ya en curso");
	espera(ee_epoca_estado(fila, 0, 0, 2, coste, coste) == EE_EPOCA_SIN_CENTRO, "sin centro");
	espera(ee_epoca_estado(fila, 0, 1, 1, coste, coste) == EE_EPOCA_FALTAN_EDIFICIOS,
		"con un edificio no basta");
	espera(ee_epoca_estado(fila, 0, 1, 2, coste, nada) == EE_EPOCA_FALTAN_RECURSOS,
		"sin recursos no se avanza");

	memset(&a, 0, sizeof a);
	espera(ee_avance_paso(&a, 1.0f, 1) == EE_AVANCE_NADA && !ee_avance_anula(&a),
		"sin avance no pasa nada");
	ee_avance_empieza(&a, 7, (float)fila->build_time / 1000.0f, coste);
	for (n = 0; n < 10000 && (r = ee_avance_paso(&a, 0.05f, 1)) == EE_AVANCE_SIGUE; n++)
		;
	printf("avance a la epoca 1: %d pasos de 0,05 s\n", n + 1);
	espera(r == EE_AVANCE_COMPLETO && n > 2490 && n < 2510 && !a.en_curso, "tarda 125 segundos");
	espera(ee_avance_paso(&a, 1.0f, 1) == EE_AVANCE_NADA, "se completa una sola vez");
	ee_avance_empieza(&a, 7, 125.0f, coste);
	ee_avance_paso(&a, 60.0f, 1);
	espera(ee_avance_paso(&a, 1.0f, 0) == EE_AVANCE_ANULADO && !a.en_curso &&
		casi(a.pagado[EE_RESOURCE_FOOD], 425.0f), "si cae el edificio se anula y se devuelve");
	espera(ee_avance_paso(&a, 1.0f, 0) == EE_AVANCE_NADA, "y se devuelve una sola vez");
	ee_avance_empieza(&a, 7, 125.0f, coste);
	espera(ee_avance_anula(&a) && !ee_avance_anula(&a), "se anula a mano una vez");
}

/* ---- granjas y mejoras de recoleccion ---- */

static void prueba_granjas(const ee_economy_db *eco)
{
	const ee_economy_object *ciudadano = ee_economy_get(eco, ID_CIUDADANO);
	const ee_economy_object *granja = ee_economy_get(eco, EE_GRANJA_ID);
	const ee_economy_object *granero = ee_economy_get(eco, EE_GRANERO_ID);
	ee_granjas g;
	unsigned ocupados = 0;
	int k, j, bien = 1;

	espera(granja && granja->resource_type == EE_RESOURCE_FOOD &&
		casi(granja->resource_amount, 300000.0f) && granja->footprint == 2,
		"la granja es comida, 300000, y mide 2");
	espera(granero && granero->footprint == 2 && granero->garrison_max == EE_GRANJAS_POR_GRANERO,
		"el granero mide 2 y caben 8");
	espera(ee_fuente_plazas(EE_GRANJA_ID) == 1 && ee_fuente_plazas(55) == 6, "plazas por fuente");
	for (k = 0; k < EE_GRANJAS_POR_GRANERO; k++) {
		float a, b, c, d;

		ee_granja_hueco(k, &a, &b);
		bien &= ee_granja_en_hueco(a, b) == k && ee_granja_libre(ocupados) == k;
		ocupados |= 1u << k;
		/* no se pisan entre si ni con el granero */
		bien &= a >= 2.0f || a <= -2.0f || b >= 2.0f || b <= -2.0f;
		for (j = 0; j < k; j++) {
			ee_granja_hueco(j, &c, &d);
			bien &= a - c >= 2.0f || c - a >= 2.0f || b - d >= 2.0f || d - b >= 2.0f;
		}
	}
	espera(bien, "ocho huecos distintos alrededor del granero, sin pisarse");
	espera(ee_granja_libre(ocupados) == -1 && ee_granja_en_hueco(1.0f, 0.0f) == -1,
		"ni un noveno hueco ni uno a medias");
	espera(ee_granero_lleno(EE_GRANERO_ID, 8, 8) == EE_GRANERO_MEJORADO_ID &&
		!ee_granero_lleno(EE_GRANERO_ID, 7, 8) && !ee_granero_lleno(EE_GRANERO_MEJORADO_ID, 8, 8),
		"el granero mejora al llenarse, una sola vez");

	memset(&g, 0, sizeof g);
	espera(ee_granjas_reutiliza(&g) == -1, "sin granjas no hay fuente que aprovechar");
	for (k = 0; k < 100; k++)
		ee_granjas_une(&g, 500 + k, 1000 + k);
	espera(ee_granjas_fuente(&g, 1042) == 542 && ee_granjas_granja(&g, 542) == 1042,
		"de la granja a la fuente y al reves");
	espera(ee_granjas_quita(&g, 1042) == 542 && ee_granjas_quita(&g, 1042) == -1 &&
		ee_granjas_granja(&g, 542) == -1, "al caer deja su fuente vacia, una vez");
	espera(ee_granjas_fuente(&g, 1041) == 541 && ee_granjas_fuente(&g, 1043) == 543,
		"las demas conservan su fuente");
	k = ee_granjas_reutiliza(&g);
	ee_granjas_une(&g, k, 2000);
	espera(k == 542 && g.n == 100 && ee_granjas_fuente(&g, 2000) == 542 &&
		ee_granjas_reutiliza(&g) == -1, "la siguiente aprovecha esa fuente");
	espera(ee_granjas_granja(&g, 3) == -1, "una fuente del mapa no es de nadie");
	ee_granjas_libera(&g);

	if (!ciudadano || !granja)
		return;
	espera(casi(1000.0f / ee_economy_gather_rate(ciudadano, granja), 4600.0f),
		"una unidad de granja cada 4,6 s");
	espera(ee_economy_gather_attribute(granja) == EE_ATTRIBUTE_GATHER_FARM &&
		ee_economy_gather_attribute(ee_economy_get(eco, 55)) == EE_ATTRIBUTE_GATHER_FORAGE,
		"cada fuente con su mejora");
	espera(casi(ee_economy_gather_rate_with(ciudadano, granja, 0.0f),
		ee_economy_gather_rate(ciudadano, granja)) &&
		casi(1000.0f / ee_economy_gather_rate_with(ciudadano, granja, -0.15f), 3910.0f),
		"con regadio, cada 3,91 s");
}

/* ---- tiros ---- */

typedef struct {
	int x, y, miradas;
} muro;

static int para_muro(void *datos, int cx, int cy)
{
	muro *m = (muro *)datos;

	m->miradas++;
	return cx == m->x && cy == m->y;
}

static void prueba_tiros(const ee_economy_db *eco)
{
	const ee_economy_object *arquero = ee_economy_get(eco, 10);
	const ee_economy_object *mazo = ee_economy_get(eco, 20);
	const ee_economy_object *objetivo = ee_economy_get(eco, ID_CIUDADANO);
	uint32_t i;
	int directo = 0, indirecto = 0, cx = 0, cy = 0, volador = -1;
	muro m = { 5, 0, 0 };

	for (i = 0; i < eco->n_objects; i++) {
		const ee_economy_object *o = &eco->objects[i];

		if (o->air == EE_AIR_PLANE && volador < 0)
			volador = (int)i;
		if (ee_tiro_rasante(o, objetivo))
			directo++;
		else if (o->attack_range > 1.5f && !o->air)
			indirecto++;
	}
	printf("atacan de lejos: %d en linea recta y %d por encima\n", directo, indirecto);
	espera(directo > 0 && indirecto > 0, "hay quien tira recto y quien tira por encima");
	espera(!ee_tiro_rasante(arquero, objetivo) && ee_tiro_por_encima(arquero, objetivo) &&
		arquero->projectile == 98, "el arquero, por encima");
	espera(mazo && !ee_tiro_rasante(mazo, objetivo), "el cuerpo a cuerpo no dispara");
	espera(volador >= 0 && !ee_tiro_rasante(arquero, &eco->objects[volador]) &&
		!ee_tiro_rasante(&eco->objects[volador], objetivo), "nada para el tiro si uno vuela");
	espera(!ee_tiro_rasante(NULL, objetivo) && !ee_tiro_rasante(arquero, NULL), "sin objeto, no");

	espera(ee_tiro_cortado(0.5f, 0.5f, 9.5f, 0.5f, para_muro, &m, &cx, &cy) && cx == 5 &&
		cy == 0 && m.miradas == 5, "el muro de en medio lo para");
	espera(ee_tiro_cortado(9.5f, 0.5f, 0.5f, 0.5f, para_muro, &m, &cx, &cy) && cx == 5,
		"y desde el otro lado");
	espera(!ee_tiro_cortado(0.5f, 1.5f, 9.5f, 1.5f, para_muro, &m, &cx, &cy), "por al lado, no");
	espera(!ee_tiro_cortado(5.5f, 0.5f, 9.5f, 0.5f, para_muro, &m, &cx, &cy) &&
		!ee_tiro_cortado(0.5f, 0.5f, 5.5f, 0.5f, para_muro, &m, &cx, &cy),
		"ni la celda de salida ni la de llegada");
	m.x = -3;
	m.y = -4;
	espera(ee_tiro_cortado(-0.2f, 0.3f, -5.7f, -8.1f, para_muro, &m, &cx, &cy) == 1,
		"en diagonal y con negativos");
	m.miradas = 0;
	espera(!ee_tiro_cortado(3.2f, 3.2f, 3.8f, 3.9f, para_muro, &m, &cx, &cy) && !m.miradas,
		"dentro de una celda no mira ninguna");
}

/* ---- plan del rival ---- */

static void prueba_reparto(void)
{
	float necesidad[EE_PLAN_RECURSOS] = { 0 }, ritmo[EE_PLAN_RECURSOS] = { 0 };
	int plazas[EE_PLAN_RECURSOS] = { 0 }, r[EE_PLAN_RECURSOS], q[EE_PLAN_RECURSOS] = { 0 };
	int k, de, a;

	for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++) {
		ritmo[k] = 0.2f;
		plazas[k] = 100;
	}
	necesidad[EE_RESOURCE_FOOD] = 600.0f;
	necesidad[EE_RESOURCE_GOLD] = 300.0f;
	ee_plan_reparte(necesidad, ritmo, plazas, 9, r);
	espera(r[EE_RESOURCE_FOOD] == 6 && r[EE_RESOURCE_GOLD] == 3 && !r[EE_RESOURCE_WOOD],
		"a doble necesidad, doble de gente");
	ritmo[EE_RESOURCE_GOLD] = 0.1f;
	ee_plan_reparte(necesidad, ritmo, plazas, 8, r);
	espera(r[EE_RESOURCE_FOOD] == 4 && r[EE_RESOURCE_GOLD] == 4, "a mitad de ritmo, doble de gente");
	plazas[EE_RESOURCE_FOOD] = 2;
	ee_plan_reparte(necesidad, ritmo, plazas, 8, r);
	espera(r[EE_RESOURCE_FOOD] == 2 && r[EE_RESOURCE_GOLD] == 6, "no manda a mas de los que caben");
	memset(ritmo, 0, sizeof ritmo);
	ee_plan_reparte(necesidad, ritmo, plazas, 8, r);
	for (k = 0, a = 0; k < EE_PLAN_RECURSOS; k++)
		a += r[k];
	espera(a == 0, "sin fuentes no manda a nadie");

	memset(r, 0, sizeof r);
	r[EE_RESOURCE_FOOD] = 5;
	q[EE_RESOURCE_WOOD] = 5;
	espera(ee_plan_mueve(q, r, &de, &a) && de == EE_RESOURCE_WOOD && a == EE_RESOURCE_FOOD,
		"mueve de donde sobra a donde falta");
	espera(!ee_plan_mueve(r, r, &de, &a), "si cuadra, no mueve a nadie");
	espera(casi(ee_plan_ritmo(4600.0f, 15.0f, 0.0f, 2.7f, 0.0f), 0.2174f) &&
		ee_plan_ritmo(4600.0f, 15.0f, 20.0f, 2.7f, 0.0f) < 0.2f &&
		ee_plan_ritmo(0.0f, 15.0f, 0.0f, 2.7f, 0.0f) <= 0.0f, "el viaje resta ritmo");
	espera(ee_plan_compensa_poblar(3.0f, 0.03f, 50.0f, 900.0f) &&
		!ee_plan_compensa_poblar(0.5f, 0.03f, 50.0f, 900.0f), "poblar cuando se amortiza");
}

/* Una economia de juguete, sin mapa ni enemigo, con los costes y tiempos de los datos: dice
 * si el plan llega a cada epoca. */
typedef struct {
	int minuto[EE_TECHTREE_MAX_EPOCHS];
	int epocas, ciudadanos, soldados, granjas, graneros;
	float menor;
} resumen;

static void cuesta(const ee_techtree_db *arbol, uint32_t id, float *coste, float *segundos)
{
	const ee_tech_node *f = ee_techtree_for_object(arbol, id);
	int k;

	for (k = 0; k < EE_PLAN_RECURSOS; k++)
		coste[k] = f ? (float)f->cost[k] : 0.0f;
	if (segundos)
		*segundos = f ? (float)f->build_time / 1000.0f : 1.0f;
}

static void simula(const ee_techtree_db *arbol, const ee_variante *v, int minutos, resumen *res)
{
	static const uint32_t obras[EE_PLAN_OBRAS] = { 34, 43, 52, 42, 54, 37, 62, 47, 36 };
	static const int epoca_obra[EE_PLAN_OBRAS] = { 0, 0, 2, 2, 1, 0, 0, 0, 99 };
	float falta_ciudadano = 0, falta_soldado = 0, falta_obra = 0, t_ciudadano, t_soldado, t_obra;
	int en_obra = -1, nuevos = 0, s, k;
	ee_plan_estado e;
	ee_avance a;

	memset(res, 0, sizeof *res);
	memset(&e, 0, sizeof e);
	memset(&a, 0, sizeof a);
	e.ciudadanos = 5;
	e.tope = 100;
	e.cabe = e.escala = 1;
	e.oleada = 6;
	e.hay_epoca = 1;
	cuesta(arbol, ID_CIUDADANO, e.coste_ciudadano, &t_ciudadano);
	cuesta(arbol, 20, e.coste_soldado, &t_soldado);
	e.reservas[EE_RESOURCE_FOOD] = 200.0f;
	e.reservas[EE_RESOURCE_WOOD] = 300.0f;
	for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++)
		e.ritmo[k] = k == EE_RESOURCE_STONE ? 0.09f : 0.17f;
	for (s = 0; s < 60 * minutos; s++) {
		const ee_tech_node *f = ee_techtree_epoch_node(arbol, e.epoca + 1);
		ee_plan_decision d;

		/* poco forraje: la comida que falta tiene que salir de las granjas */
		for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++)
			e.plazas[k] = k == EE_RESOURCE_FOOD ? 6 + e.obra[EE_PLAN_GRANJA].tiene : 12;
		for (k = 0; k < EE_PLAN_OBRAS; k++) {
			cuesta(arbol, obras[k], e.obra[k].coste, NULL);
			e.obra[k].disponible = (int)e.epoca >= epoca_obra[k];
		}
		if (e.obra[EE_PLAN_TROPAS].tiene)
			e.obra[EE_PLAN_TROPAS].disponible = 0;
		e.hay_soldado = e.obra[EE_PLAN_CUARTEL].tiene > (en_obra == EE_PLAN_CUARTEL);
		e.en_obras = en_obra >= 0;
		e.edificios_obras = en_obra >= 0 && ee_epoca_cuenta(obras[en_obra],
			en_obra == EE_PLAN_TORRE ? 37u : 0u);
		e.hay_epoca = f != NULL;
		e.avanzando = a.en_curso;
		e.edificios_faltan = f ? (int)f->advance_buildings - nuevos - e.edificios_obras : 0;
		e.cola_ciudadanos = falta_ciudadano > 0.0f;
		ee_epoca_coste(f, v, (int)e.epoca, e.coste_epoca);
		ee_plan_decide(&e, &d);
		if (d.avanza && ee_epoca_estado(f, a.en_curso, 1, nuevos, e.coste_epoca, e.reservas) ==
			EE_EPOCA_OK) {
			for (k = 0; k < EE_PLAN_RECURSOS; k++)
				e.reservas[k] -= e.coste_epoca[k];
			ee_avance_empieza(&a, 0, (float)f->build_time / 1000.0f, e.coste_epoca);
		}
		if (d.ciudadano && falta_ciudadano <= 0.0f) {
			for (k = 0; k < EE_PLAN_RECURSOS; k++)
				e.reservas[k] -= e.coste_ciudadano[k];
			falta_ciudadano = t_ciudadano;
			e.ciudadanos++;
		}
		if (d.soldado && falta_soldado <= 0.0f) {
			for (k = 0; k < EE_PLAN_RECURSOS; k++)
				e.reservas[k] -= e.coste_soldado[k];
			falta_soldado = t_soldado;
			e.soldados++;
			res->soldados++;
		}
		if (d.obra >= 0 && en_obra < 0) {
			for (k = 0; k < EE_PLAN_RECURSOS; k++)
				e.reservas[k] -= e.obra[d.obra].coste[k];
			en_obra = d.obra;
			cuesta(arbol, obras[en_obra], e.obra[en_obra].coste, &t_obra);
			falta_obra = t_obra;
			e.obra[en_obra].tiene++;
		}
		for (k = 0; k < EE_PLAN_RECURSOS; k++) {
			if (e.reservas[k] < res->menor)
				res->menor = e.reservas[k];
			e.reservas[k] += e.ritmo[k] * (float)d.reparto[k];
		}
		falta_ciudadano -= 1.0f;
		falta_soldado -= 1.0f;
		falta_obra -= 1.0f;
		if (en_obra >= 0 && falta_obra <= 0.0f) {
			nuevos += ee_epoca_cuenta(obras[en_obra], en_obra == EE_PLAN_TORRE ? 37u : 0u);
			en_obra = -1;
		}
		if (e.soldados >= e.oleada) { /* la oleada sale y no vuelve */
			e.soldados = 0;
			e.ha_atacado = 1;
		}
		if (ee_avance_paso(&a, 1.0f, 1) == EE_AVANCE_COMPLETO) {
			e.epoca++;
			nuevos = 0;
			e.ha_atacado = 0;
			if (res->epocas < EE_TECHTREE_MAX_EPOCHS)
				res->minuto[res->epocas++] = (s + 30) / 60;
		}
	}
	res->ciudadanos = e.ciudadanos;
	res->granjas = e.obra[EE_PLAN_GRANJA].tiene;
	res->graneros = e.obra[EE_PLAN_GRANERO].tiene;
}

static void prueba_plan(const ee_techtree_db *arbol, ee_ssa *datos)
{
	ee_variante v;
	resumen r;
	int k;

	ee_variante_carga(datos, EE_VARIANTE_NORMAL, &v);
	simula(arbol, &v, 90, &r);
	printf("plan en 90 min: %d ciudadanos, %d soldados, %d graneros, %d granjas; epocas en el "
		"minuto", r.ciudadanos, r.soldados, r.graneros, r.granjas);
	for (k = 0; k < r.epocas; k++)
		printf(" %d", r.minuto[k]);
	putchar('\n');
	espera(r.epocas >= 3, "el plan avanza de epoca");
	espera(r.soldados >= 6 * r.epocas, "y no deja de atacar");
	espera(r.granjas > 0 && r.granjas <= 8 * r.graneros, "planta granjas con su granero");
	espera(r.menor > -0.01f, "nunca gasta lo que no tiene");
}

int main(int argc, char **argv)
{
	ee_ssa datos;
	ee_economy_db eco;
	ee_techtree_db arbol;

	if (argc != 2) {
		fprintf(stderr, "uso: ee-reglas data.ssa\n"
			"  comprueba el avance de epoca, las granjas, los tiros contra murallas y el plan\n"
			"  del rival con los datos del juego; no abre ventana ni juega una partida\n");
		return 2;
	}
	if (ee_ssa_open(&datos, argv[1]) != 0)
		ee_fatal("no se puede abrir %s", argv[1]);
	if (ee_economy_load(&datos, &eco) != 0 || ee_techtree_load(&datos, &arbol) != 0)
		ee_fatal("%s no trae los datos de objetos y tecnologias", argv[1]);
	prueba_variantes(&datos);
	prueba_epocas(&eco, &arbol, &datos);
	prueba_granjas(&eco);
	prueba_tiros(&eco);
	prueba_reparto();
	prueba_plan(&arbol, &datos);
	ee_techtree_free(&arbol);
	ee_economy_free(&eco);
	ee_ssa_close(&datos);
	printf("%d comprobaciones, %d fallos\n", pruebas, fallos);
	return fallos ? 1 : 0;
}
