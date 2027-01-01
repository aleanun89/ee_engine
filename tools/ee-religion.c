/* SPDX-License-Identifier: GPL-3.0-only */
/* Comprueba la religion, sin partida ni ventana y con los datos del juego: zonas de los
 * templos y las universidades, conversiones y calamidades de los profetas.
 *
 *   ee-religion data.ssa          pruebas
 *   ee-religion data.ssa partida  lo mismo dentro de una partida: templos, sacerdotes, profetas
 *                                 y el rival religioso
 *   ee-religion data.ssa tablas   lo medido: zonas por epoca, calamidades y a quien afectan
 */
#include "ee/calamidades.h"
#include "ee/conversion.h"
#include "ee/economy.h"
#include "ee/ee.h"
#include "ee/graphics.h"
#include "ee/religion.h"
#include "ee/skirmish.h"
#include "ee/ssa.h"
#include "ee/techtree.h"
#include "ee/zonas.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CELDA 0.70710678f /* EE_SK_CELDA_JUEGO */
#define CENTRO 100.0f

typedef struct {
	ee_economy_db eco;
	ee_techtree_db arbol;
	ee_religion_db rel;
	ee_graphics_db graf;
	unsigned char *sabe; /* tecnologias investigadas, por ID */
	size_t n_sabe;
} datos;

static int pruebas, fallos;
static uint32_t huella = 2166136261u; /* de todos los resultados: igual en 32 y 64 bits */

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

static void anota(const void *p, size_t n)
{
	const unsigned char *b = (const unsigned char *)p;

	while (n--)
		huella = (huella ^ *b++) * 16777619u;
}

static void anota_f(float v)
{
	uint32_t bits;
	unsigned char b[4];

	memcpy(&bits, &v, sizeof bits);
	b[0] = (unsigned char)bits;
	b[1] = (unsigned char)(bits >> 8);
	b[2] = (unsigned char)(bits >> 16);
	b[3] = (unsigned char)(bits >> 24);
	anota(b, sizeof b);
}

/* Todas las tecnologias que ofrece `edificio` hasta esa epoca, o ninguna con -1. */
static void investiga(datos *d, uint32_t edificio, int epoca)
{
	size_t i;

	memset(d->sabe, 0, d->n_sabe);
	for (i = 0; i < d->arbol.n_nodes; i++) {
		const ee_tech_node *f = &d->arbol.nodes[i];

		if (ee_tech_node_is_research(f) && (int)f->start_epoch <= epoca &&
			ee_tech_node_can_be_offered(f, edificio))
			d->sabe[f->tech_id] = 1;
	}
}

/* Radio de la zona de ese edificio en celdas del juego, sin contar su huella. */
static float radio_de(datos *d, uint32_t edificio)
{
	ee_religion_mejora m;
	const ee_area_sagrada *a;

	ee_religion_mejoras(&d->eco, &d->arbol, d->sabe, d->n_sabe, edificio, &m);
	a = ee_religion_area(&d->rel, m.area ? m.area : ee_religion_get(&d->rel, edificio)->area);
	return a ? a->radio : 0.0f;
}

/* ---- zonas ---- */

static void prueba_crecimiento(datos *d)
{
	/* por epoca, de la Prehistoria a la Nano, con todo lo que se puede investigar */
	static const float templo[14] = { 8, 9, 9, 10, 10, 11, 11, 11, 12, 12, 12, 12, 12, 12 };
	static const float universidad[14] = { 8, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 12, 13, 13 };
	int e, bien_t = 1, bien_u = 1;

	for (e = 0; e < 14; e++) {
		investiga(d, EE_TEMPLO_ID, e);
		bien_t &= casi(radio_de(d, EE_TEMPLO_ID), templo[e]);
		investiga(d, EE_UNIVERSIDAD_ID, e);
		bien_u &= casi(radio_de(d, EE_UNIVERSIDAD_ID), universidad[e]);
	}
	espera(bien_t, "la zona del templo crece de 8 a 12 con las epocas");
	espera(bien_u, "la zona de la universidad crece de 8 a 13 con las epocas");
	investiga(d, EE_TEMPLO_ID, -1);
	espera(casi(radio_de(d, EE_TEMPLO_ID), 8.0f), "sin investigar nada no crece");
	espera(casi(radio_de(d, 62), 0.0f) && casi(radio_de(d, 41), 0.0f),
		"ni el hospital ni el capitolio son zonas de estas");
	espera(ee_religion_area(&d->rel, ee_religion_get(&d->rel, EE_TEMPLO_ID)->area)->tipo ==
		EE_AREA_TEMPLO && ee_religion_area(&d->rel, ee_religion_get(&d->rel,
		EE_UNIVERSIDAD_ID)->area)->tipo == EE_AREA_UNIVERSIDAD, "cada edificio con su tipo de area");
	espera(casi(ee_zonas_radio(8.0f, 2), 9.0f) && casi(ee_zonas_radio(0.0f, 2), 0.0f),
		"el radio se cuenta desde la pared");
}

static void prueba_zonas(void)
{
	/* el otro reparto: los dos protegen de las dos cosas y solo a los suyos */
	static const ee_zonas_regla los_dos[EE_ZONAS_REGLAS] = {
		{ EE_AREA_TEMPLO, EE_PROTEGE_CONVERSION | EE_PROTEGE_CALAMIDAD, 0 },
		{ EE_AREA_UNIVERSIDAD, EE_PROTEGE_CONVERSION | EE_PROTEGE_CALAMIDAD, 0 }
	};
	ee_zonas z;
	uint32_t a = 12345;
	int i, iguales = 1;

	memset(&z, 0, sizeof z);
	ee_zonas_prepara(&z, 200.0f, 200.0f);
	espera(ee_zonas_conversion(&z, 5.0f, 5.0f, 1u) < 0 && ee_zonas_calamidad(&z, 5.0f, 5.0f, 1u) < 0,
		"sin edificios no hay zonas");
	espera(ee_zonas_protege(NULL, EE_AREA_TEMPLO) == EE_PROTEGE_CALAMIDAD &&
		ee_zonas_protege(NULL, EE_AREA_UNIVERSIDAD) == EE_PROTEGE_CONVERSION &&
		ee_zonas_protege(NULL, 1) == 0, "templo, calamidades; universidad, conversiones");
	/* un templo del 0 en (50, 50) y una universidad del 1 en (62, 50): se pisan de 53 a 59 */
	ee_zonas_pon(&z, NULL, EE_AREA_TEMPLO, 0, 50.0f, 50.0f, 9.0f);
	ee_zonas_pon(&z, NULL, EE_AREA_UNIVERSIDAD, 1, 62.0f, 50.0f, 9.0f);
	ee_zonas_pon(&z, NULL, 1, 0, 150.0f, 150.0f, 9.0f);
	espera(z.n == 2, "un hospital no da ninguna de estas zonas");
	ee_zonas_prepara(&z, 200.0f, 200.0f);
	espera(ee_zonas_conversion(&z, 45.0f, 50.0f, 1u) < 0,
		"dentro de un templo si se puede convertir");
	espera(ee_zonas_calamidad(&z, 45.0f, 50.0f, 1u) == 0, "dentro de un templo no hay calamidades");
	espera(ee_zonas_calamidad(&z, 68.0f, 50.0f, 2u) < 0,
		"dentro de una universidad si entra una calamidad");
	espera(ee_zonas_conversion(&z, 68.0f, 50.0f, 2u) == 1,
		"dentro de una universidad no se convierte");
	espera(ee_zonas_calamidad(&z, 56.0f, 50.0f, 2u) == 0 &&
		ee_zonas_conversion(&z, 56.0f, 50.0f, 2u) == 1, "donde se solapan no entra ninguna");
	espera(ee_zonas_conversion(&z, 56.0f, 50.0f, 1u) < 0,
		"la universidad no ampara al enemigo que se mete en ella");
	espera(ee_zonas_conversion(&z, 56.0f, 50.0f, 1u | 2u) == 1, "y al aliado, si");
	espera(ee_zonas_calamidad(&z, 45.0f, 50.0f, 1u << 7) == 0,
		"el templo protege el sitio, tambien a los demas");
	espera(ee_zonas_calamidad(&z, 41.0f, 50.0f, 1u) == 0 &&
		ee_zonas_calamidad(&z, 40.99f, 50.0f, 1u) < 0, "el borde esta dentro");
	espera(ee_zonas_conversion(&z, 71.0f, 50.0f, 2u) == 1 &&
		ee_zonas_conversion(&z, 71.01f, 50.0f, 2u) < 0, "el borde de la universidad tambien");
	ee_zonas_vacia(&z);
	espera(ee_zonas_calamidad(&z, 50.0f, 50.0f, 1u) < 0, "al caer el edificio se acaba la zona");

	ee_zonas_pon(&z, los_dos, EE_AREA_TEMPLO, 3, 50.0f, 50.0f, 9.0f);
	ee_zonas_pon(&z, los_dos, EE_AREA_UNIVERSIDAD, 3, 90.0f, 50.0f, 9.0f);
	ee_zonas_prepara(&z, 200.0f, 200.0f);
	espera(ee_zonas_calamidad(&z, 50.0f, 50.0f, 8u) == 0 && ee_zonas_conversion(&z, 50.0f, 50.0f, 8u)
		== 0 && ee_zonas_calamidad(&z, 90.0f, 50.0f, 8u) == 1 &&
		ee_zonas_conversion(&z, 90.0f, 50.0f, 8u) == 1 && ee_zonas_calamidad(&z, 50.0f, 50.0f, 1u) < 0,
		"con la otra tabla, los dos protegen de todo y solo a los suyos");

	/* muchas, y algunas fuera del mapa: lo mismo que mirandolas una a una */
	ee_zonas_vacia(&z);
	for (i = 0; i < 300; i++) {
		a = a * 1103515245u + 12345u;
		ee_zonas_pon(&z, NULL, a >> 30 & 1u ? EE_AREA_TEMPLO : EE_AREA_UNIVERSIDAD, (int)(a >> 26 & 15u),
			(float)(a >> 8 & 255u), (float)(a >> 16 & 255u), 5.0f + (float)(a >> 24 & 7u));
	}
	ee_zonas_prepara(&z, 200.0f, 200.0f);
	for (i = 0; i < 20000; i++) {
		float x, y;
		int k, lenta = -1;

		a = a * 1103515245u + 12345u;
		x = (float)(a >> 8 & 1023u) * 0.25f - 20.0f;
		y = (float)(a >> 18 & 1023u) * 0.25f - 20.0f;
		for (k = 0; k < (int)z.n && lenta < 0; k++) {
			const ee_zona *q = &z.zonas[k];

			if (q->area == EE_AREA_UNIVERSIDAD && (q->equipo == 2 || q->equipo == 5) &&
				(x - q->x) * (x - q->x) + (y - q->y) * (y - q->y) <= q->radio * q->radio)
				lenta = k;
		}
		iguales &= lenta == ee_zonas_conversion(&z, x, y, 1u << 2 | 1u << 5);
		anota(&(unsigned char){ (unsigned char)(lenta & 255) }, 1);
	}
	espera(iguales, "el indice de zonas da lo mismo que mirarlas todas");
	ee_zonas_free(&z);
}

/* ---- conversion ---- */

static int puede(datos *d, const ee_religion_mejora *m, uint32_t quien, uint32_t a, int enemigos,
		int protegido)
{
	ee_conversion_caso c;

	memset(&c, 0, sizeof c);
	c.sacerdote = ee_religion_get(&d->rel, quien);
	c.mejora = m;
	c.victima = ee_religion_get(&d->rel, a);
	c.victima_id = a;
	c.enemigos = enemigos;
	c.protegido = protegido;
	return ee_conversion_puede(&ee_conversion_normal, &c);
}

static void prueba_quien(datos *d)
{
	/* maza, arquero, ciudadana, elefante, catapulta, medico, tanque */
	static const uint32_t si[] = { 21, 10, 32, 480, 13, 104, 407, 776 };
	/* Alejandro, robots, caza, submarino, murallas, puerta; arbol y mina */
	static const uint32_t no[] = { 173, 230, 298, 303, 267, 5, 133, 467, 472, 370, 9999 };
	static const uint32_t edificios[] = { 34, 37, 39, 60, 35, 47, 145 };
	ee_religion_mejora nada, todo;
	size_t k;

	memset(&nada, 0, sizeof nada);
	for (k = 0; k < sizeof si / sizeof si[0] - !d->arbol.aoc_layout; k++)
		espera(puede(d, &nada, EE_SACERDOTE_ID, si[k], 1, 0) == EE_CONV_SE_PUEDE,
			"a una unidad de tierra se la convierte");
	for (k = 0; k < sizeof no / sizeof no[0]; k++)
		espera(puede(d, &nada, EE_SACERDOTE_ID, no[k], 1, 0) == EE_CONV_INMUNE,
			"ni heroes, ni robots, ni aviones, ni submarinos, ni murallas, ni lobos");
	espera(puede(d, &nada, EE_SACERDOTE_ID, 108, 1, 0) == EE_CONV_INMUNE, "ni barcos");
	espera(puede(d, &nada, EE_SACERDOTE_ID, 21, 0, 0) == EE_CONV_NO_ENEMIGO, "ni a los aliados");
	espera(puede(d, &nada, EE_SACERDOTE_ID, 21, 1, 1) == EE_CONV_PROTEGIDO, "ni a los protegidos");
	espera(puede(d, &nada, EE_PROFETA_ID, 21, 1, 0) == EE_CONV_NO_CONVIERTE &&
		puede(d, &nada, 21, 10, 1, 0) == EE_CONV_NO_CONVIERTE, "solo convierten los sacerdotes");
	investiga(d, EE_TEMPLO_ID, 6);
	ee_religion_mejoras(&d->eco, &d->arbol, d->sabe, d->n_sabe, EE_SACERDOTE_ID, &todo);
	espera(todo.religiosos && !todo.edificios, "la imprenta llega antes que los misioneros");
	espera(puede(d, &nada, EE_SACERDOTE_ID, 1, 1, 0) == EE_CONV_FALTA_IMPRENTA &&
		puede(d, &nada, EE_SACERDOTE_ID, 216, 1, 0) == EE_CONV_FALTA_IMPRENTA &&
		puede(d, &todo, EE_SACERDOTE_ID, 1, 1, 0) == EE_CONV_SE_PUEDE &&
		puede(d, &todo, EE_SACERDOTE_ID, 216, 1, 0) == EE_CONV_SE_PUEDE,
		"a sacerdotes y profetas, con la imprenta");
	espera(puede(d, &todo, EE_SACERDOTE_ID, 34, 1, 0) == EE_CONV_FALTA_MISION,
		"para los edificios faltan los misioneros");
	investiga(d, EE_TEMPLO_ID, 13);
	ee_religion_mejoras(&d->eco, &d->arbol, d->sabe, d->n_sabe, EE_SACERDOTE_ID, &todo);
	for (k = 0; k < sizeof edificios / sizeof edificios[0]; k++)
		espera(puede(d, &todo, EE_SACERDOTE_ID, edificios[k], 1, 0) == EE_CONV_SE_PUEDE,
			"con los misioneros, los edificios");
	espera(puede(d, &todo, EE_SACERDOTE_ID, 41, 1, 0) == EE_CONV_INMUNE &&
		puede(d, &todo, EE_SACERDOTE_ID, 58, 1, 0) == EE_CONV_INMUNE &&
		puede(d, &todo, EE_SACERDOTE_ID, 467, 1, 0) == EE_CONV_INMUNE,
		"pero ni el capitolio, ni las maravillas, ni las murallas");
	espera(casi(todo.alcance, 4.0f) && casi(todo.recarga, 1.0f),
		"cuatro mejoras de alcance y una de recarga (+20 % de 5)");
	ee_religion_mejoras(&d->eco, &d->arbol, d->sabe, d->n_sabe, EE_PROFETA_ID, &todo);
	espera(casi(todo.alcance, 3.0f) && !todo.edificios, "el profeta, tres de alcance");
}

static void prueba_predica(datos *d)
{
	const ee_conversion_reglas *r = &ee_conversion_normal;
	const ee_religion_objeto *cura = ee_religion_get(&d->rel, EE_SACERDOTE_ID);
	const ee_religion_objeto *maza = ee_religion_get(&d->rel, 21);
	ee_conversion c = { -1, 0.0f };
	float poder = 0.0f, t, tiempo = ee_conversion_tiempo(r, cura, maza, 1);
	int que = 0, pasos;

	espera(casi(cura->poder, 100.0f) && casi(cura->recarga, 4.0f) && casi(cura->convierte, 4.0f) &&
		casi(ee_economy_get(&d->eco, EE_SACERDOTE_ID)->attack_range, 4.0f),
		"sacerdote: 100 de poder, 4 por segundo, 4 s y alcance 4");
	for (t = 0.0f; poder < r->coste; t += 0.05f)
		poder = ee_religion_recarga(cura, NULL, poder, 0.05f);
	espera(t > 24.9f && t < 25.1f, "se recupera en 25 s, lo que dice su +140");
	espera(casi(tiempo, 4.0f) && casi(ee_conversion_tiempo(r, cura, maza, 2), 8.0f) &&
		casi(ee_conversion_tiempo(r, cura, cura, 1), 8.0f) &&
		casi(ee_conversion_tiempo(r, cura, ee_religion_get(&d->rel, 34), 0), 20.0f),
		"4 s una persona, 8 un jinete u otro sacerdote y 20 un edificio");
	espera(ee_conversion_paso(&c, r, 7, 9.0f, 4.0f, 1.0f, tiempo, 1, &poder, 0.05f) ==
		EE_PREDICA_ACERCATE && c.avance == 0.0f, "de lejos no se predica");
	for (pasos = 0; pasos < 200 && que != EE_PREDICA_HECHO; pasos++)
		que = ee_conversion_paso(&c, r, 7, 3.0f, 4.0f, 1.0f, tiempo, 1, &poder, 0.05f);
	espera(pasos >= 80 && pasos <= 81 && c.victima == -1 && casi(poder, 0.0f),
		"convence a los 4 s y se queda sin poder");
	espera(ee_conversion_paso(&c, r, 8, 3.0f, 4.0f, 1.0f, tiempo, 1, &poder, 0.05f) ==
		EE_PREDICA_ESPERA, "despues, a descansar");
	poder = 100.0f;
	for (pasos = 0; pasos < 40; pasos++)
		que = ee_conversion_paso(&c, r, 8, 3.0f, 4.0f, 1.0f, tiempo, 1, &poder, 0.05f);
	espera(que == EE_PREDICA_SIGUE && casi(c.avance, 0.5f), "a mitad de camino");
	espera(ee_conversion_paso(&c, r, 8, 4.9f, 4.0f, 1.0f, tiempo, 1, &poder, 0.05f) ==
		EE_PREDICA_SIGUE, "si se aleja un poco, sigue");
	que = ee_conversion_paso(&c, r, 8, 6.0f, 4.0f, 1.0f, tiempo, 1, &poder, 0.5f);
	espera(que == EE_PREDICA_ACERCATE && c.avance < 0.3f && c.avance > 0.2f,
		"si se escapa, se va olvidando");
	(void)ee_conversion_paso(&c, r, 9, 3.0f, 4.0f, 1.0f, tiempo, 1, &poder, 0.05f);
	espera(c.victima == 9 && c.avance < 0.02f, "con otra victima se empieza de cero");
	for (pasos = 0; pasos < 200; pasos++)
		que = ee_conversion_paso(&c, r, 9, 3.0f, 4.0f, 1.0f, tiempo, 0, &poder, 0.05f);
	espera(que == EE_PREDICA_SIN_SITIO && casi(poder, 100.0f), "si no cabe, espera sin gastar");
	que = ee_conversion_paso(&c, r, 9, 3.0f, 4.0f, 1.0f, tiempo, 1, &poder, 0.05f);
	espera(que == EE_PREDICA_HECHO && casi(poder, 0.0f), "y en cuanto cabe, es suya");
	if (d->arbol.aoc_layout) {
		const ee_religion_objeto *torre = ee_religion_get(&d->rel, EE_TORRE_SACERDOTES_ID);

		espera(casi(torre->convierte, 1.5f) && casi(torre->recarga, 6.0f) &&
			(torre->rasgos & EE_RASGO_EDIFICIO), "la torre de sacerdotes tarda 1,5 s");
	}
}

/* ---- calamidades ---- */

#define GENTE 400

typedef struct {
	ee_calamidades c;
	ee_cal_blanco b[GENTE];
	int n;
	float dano[GENTE];
	int golpes[GENTE], equipo;
	ee_zonas z;
} escena;

static void golpe(void *p, int blanco, float dano, int equipo, int tipo)
{
	escena *s = (escena *)p;

	s->dano[blanco] += dano;
	s->golpes[blanco]++;
	s->equipo = equipo;
}

/* El mapa es tierra a la izquierda de x = 100 y agua a la derecha. */
static int suelo(const void *p, float x, float y)
{
	return x < 100.0f ? EE_CAL_TIERRA : EE_CAL_AGUA;
}

static escena *monta(datos *d, uint32_t semilla)
{
	escena *s = (escena *)ee_calloc(1, sizeof *s);

	ee_calamidades_init(&s->c, &d->rel, NULL, CELDA, 200.0f, 200.0f, semilla);
	return s;
}

static void desmonta(escena *s)
{
	int i;

	for (i = 0; i < s->n; i++) {
		anota_f(s->b[i].vida);
		anota_f(s->dano[i]);
	}
	ee_calamidades_free(&s->c);
	ee_zonas_free(&s->z);
	free(s);
}

static int pon(datos *d, escena *s, uint32_t objeto, int equipo, float x, float y)
{
	ee_cal_blanco *b = &s->b[s->n];

	b->x = x;
	b->y = y;
	b->vida = b->vida_max = ee_economy_get(&d->eco, objeto)->hit_points;
	b->afecta = ee_religion_get(&d->rel, objeto)->afecta;
	b->bandos = 1u << equipo;
	b->presente = 1;
	return s->n++;
}

static ee_cal_orden orden(int tipo, float x, float y, int blanco)
{
	ee_cal_orden o;

	memset(&o, 0, sizeof o);
	o.tipo = tipo;
	o.x = o.de_x = x;
	o.y = o.de_y = y;
	o.blanco = blanco;
	o.poder = 100.0f;
	o.alcance = 6.0f * CELDA;
	o.suelo = suelo(NULL, x, y);
	return o;
}

static int lanza(escena *s, int tipo, float x, float y, int blanco)
{
	ee_cal_orden o = orden(tipo, x, y, blanco);

	if (blanco >= 0) {
		o.de_x = s->b[blanco].x;
		o.de_y = s->b[blanco].y;
	}
	return ee_calamidades_lanza(&s->c, &o, s->b, (size_t)s->n, &s->z);
}

static void corre(escena *s, float segundos, float dt)
{
	int pasos = (int)(segundos / dt + 0.5f);

	while (pasos-- > 0)
		ee_calamidades_paso(&s->c, s->b, (size_t)s->n, &s->z, dt, golpe, s, suelo, NULL);
}

static void templo(escena *s, float x, float y, float radio)
{
	ee_zonas_pon(&s->z, NULL, EE_AREA_TEMPLO, 1, x, y, radio);
	ee_zonas_prepara(&s->z, 200.0f, 200.0f);
}

static void prueba_a_quien(datos *d)
{
	static const struct { uint32_t id; unsigned males; const char *que; } casos[] = {
		{ 32, 1u << EE_CAL_PESTE | 1u << EE_CAL_MALARIA | 1u << EE_CAL_VOLCAN, "ciudadano" },
		{ 21, 1u << EE_CAL_PESTE | 1u << EE_CAL_MALARIA | 1u << EE_CAL_VOLCAN, "infanteria" },
		{ 173, 1u << EE_CAL_PESTE | 1u << EE_CAL_MALARIA | 1u << EE_CAL_VOLCAN, "heroe" },
		{ 230, 1u << EE_CAL_VOLCAN, "robot" },
		{ 34, 1u << EE_CAL_TERREMOTO | 1u << EE_CAL_VOLCAN | 1u << EE_CAL_FUEGO, "cuartel" },
		{ 108, 1u << EE_CAL_HURACAN | 1u << EE_CAL_VOLCAN | 1u << EE_CAL_FUEGO, "barco" },
		{ 5, 0, "avion" }
	};
	size_t k;
	unsigned muralla = ee_religion_get(&d->rel, 467)->afecta;
	unsigned torre = ee_religion_get(&d->rel, 47)->afecta;
	unsigned bambu = ee_religion_get(&d->rel, 802)->afecta; /* solo en la expansion */

	for (k = 0; k < sizeof casos / sizeof casos[0]; k++)
		espera((ee_religion_get(&d->rel, casos[k].id)->afecta & ((1u << EE_CAL_DE_PROFETA) - 1u)) ==
			casos[k].males, casos[k].que);
	espera((muralla & torre & 1u << EE_CAL_TERREMOTO) && !((muralla | torre) & 1u << EE_CAL_FUEGO),
		"las murallas y las torres de piedra tiemblan, pero no arden");
	espera(((bambu & 1u << EE_CAL_FUEGO) != 0) == (d->arbol.aoc_layout != 0),
		"las torres de bambu de la expansion si arden");
	espera(ee_religion_get(&d->rel, EE_PROFETA_ID)->rasgos & EE_RASGO_PROFETA &&
		!(ee_religion_get(&d->rel, EE_SACERDOTE_ID)->rasgos & EE_RASGO_PROFETA),
		"las lanza el profeta y no el sacerdote");
}

static void prueba_lanzar(datos *d)
{
	static const uint32_t coste[EE_CAL_TIPOS] = { 50, 100, 100, 100, 60, 75,
		50, 100, 60, 25, 75, 100, 80, 75, 75, 75 };
	escena *s = monta(d, 1);
	int hombre = pon(d, s, 21, 1, 40.0f, 40.0f), casa = pon(d, s, 37, 1, 50.0f, 40.0f), k;
	ee_cal_orden o;

	for (k = 0; k < EE_CAL_TIPOS; k++)
		espera((d->rel.calamidad[k].coste == coste[k] || k == EE_CAL_SALTO) && casi(ee_calamidades_coste(&s->c, k),
			(float)coste[k]), "poder que gasta cada calamidad");
	espera(casi(ee_religion_get(&d->rel, EE_PROFETA_ID)->recarga, 1.0f), "el profeta gana 1 por segundo");
	espera(lanza(s, EE_CAL_HURACAN, 50.0f, 50.0f, -1) == EE_LANZA_SUELO &&
		lanza(s, EE_CAL_TERREMOTO, 150.0f, 50.0f, -1) == EE_LANZA_SUELO &&
		lanza(s, EE_CAL_TERREMOTO, 500.0f, 50.0f, -1) == EE_LANZA_SUELO,
		"huracanes en el agua y terremotos en tierra");
	espera(lanza(s, EE_CAL_PESTE, 40.0f, 40.0f, -1) == EE_LANZA_BLANCO &&
		lanza(s, EE_CAL_PESTE, 0.0f, 0.0f, casa) == EE_LANZA_BLANCO &&
		lanza(s, EE_CAL_FUEGO, 0.0f, 0.0f, hombre) == EE_LANZA_BLANCO,
		"la peste es para la gente y el fuego para los edificios");
	espera(lanza(s, 77, 0.0f, 0.0f, -1) == EE_LANZA_NO_EXISTE, "no hay mas calamidades");
	o = orden(EE_CAL_TERREMOTO, 20.0f, 20.0f, -1);
	o.poder = 49.0f;
	espera(ee_calamidades_puede(&s->c, &o, s->b, 2, &s->z) == EE_LANZA_SIN_PODER, "sin poder, no");
	o.poder = 50.0f;
	o.de_x = 25.0f;
	espera(ee_calamidades_puede(&s->c, &o, s->b, 2, &s->z) == EE_LANZA_LEJOS, "de lejos, tampoco");
	templo(s, 50.0f, 40.0f, 8.0f);
	espera(lanza(s, EE_CAL_TERREMOTO, 50.0f, 47.9f, -1) == EE_LANZA_PROTEGIDO &&
		lanza(s, EE_CAL_VOLCAN, 42.5f, 40.0f, -1) == EE_LANZA_PROTEGIDO &&
		lanza(s, EE_CAL_FUEGO, 0.0f, 0.0f, casa) == EE_LANZA_PROTEGIDO,
		"dentro de la zona de un templo no se lanza nada");
	o = orden(EE_CAL_TERREMOTO, 50.0f, 50.0f, -1);
	o.de_y = 47.0f;
	espera(ee_calamidades_puede(&s->c, &o, s->b, 2, &s->z) == EE_LANZA_OK,
		"desde dentro hacia fuera si");
	for (k = 0; k < EE_CALAMIDADES_ACTIVAS; k++)
		(void)lanza(s, EE_CAL_TERREMOTO, 5.0f, 5.0f, -1);
	espera(lanza(s, EE_CAL_TERREMOTO, 5.0f, 5.0f, -1) == EE_LANZA_DEMASIADAS, "hay un tope");
	desmonta(s);
}

static void prueba_terremoto(datos *d)
{
	escena *s = monta(d, 7);
	int centro = pon(d, s, 34, 1, 40.0f, 40.0f), borde = pon(d, s, 34, 0, 44.0f, 40.0f);
	int fuera = pon(d, s, 34, 1, 44.5f, 40.0f), hombre = pon(d, s, 21, 1, 40.0f, 41.0f);
	int salvado = pon(d, s, 34, 1, 40.0f, 37.0f), en_uni = pon(d, s, 34, 1, 37.0f, 40.0f);

	templo(s, 40.0f, 31.0f, 6.5f);
	/* y una universidad encima de otro: no le sirve de nada */
	ee_zonas_pon(&s->z, NULL, EE_AREA_UNIVERSIDAD, 1, 37.0f, 40.0f, 2.0f);
	ee_zonas_prepara(&s->z, 200.0f, 200.0f);
	espera(lanza(s, EE_CAL_TERREMOTO, 40.0f, 40.0f, -1) == EE_LANZA_OK, "tiembla la tierra");
	corre(s, 59.0f, 0.05f);
	espera(s->c.n_activas == 1, "dura un minuto");
	corre(s, 2.0f, 0.05f);
	espera(s->c.n_activas == 0, "y se acaba");
	espera(s->dano[centro] > 600.0f && s->dano[centro] < 1100.0f,
		"en el centro le quita mas de la mitad a un cuartel de 1500");
	espera(s->dano[borde] > 0.0f && s->dano[borde] < 0.6f * s->dano[centro],
		"en el borde hace menos, y tambien a los propios");
	espera(s->golpes[fuera] == 0 && s->golpes[hombre] == 0, "ni fuera del area ni a la gente");
	espera(s->golpes[salvado] == 0, "la que viene de fuera no toca lo que ampara un templo");
	espera(s->dano[en_uni] > 0.0f, "la universidad no para un terremoto");
	desmonta(s);
}

static void prueba_huracan(datos *d)
{
	escena *s = monta(d, 3);
	int barco = pon(d, s, 108, 1, 120.0f, 50.0f), lejos = pon(d, s, 108, 1, 140.0f, 50.0f);
	uint32_t numero;
	float vida = s->b[barco].vida;

	s->b[barco].vida = s->b[barco].vida_max = 5000.0f;
	s->b[lejos].vida = s->b[lejos].vida_max = 5000.0f;
	espera(vida > 0.0f && lanza(s, EE_CAL_HURACAN, 120.0f, 51.0f, -1) == EE_LANZA_OK, "sopla el huracan");
	corre(s, 10.05f, 0.05f);
	espera(s->golpes[barco] == 10 && casi(s->dano[barco], 1000.0f) && s->golpes[lejos] == 0,
		"un rayo de 100 por segundo al barco que tiene debajo");
	numero = s->c.activa[0].numero;
	espera(ee_calamidades_mueve(&s->c, numero, 5, 140.0f, 50.0f) != 0 &&
		ee_calamidades_mueve(&s->c, numero, 0, 140.0f, 50.0f) == 0, "solo lo mueve su dueno");
	corre(s, 45.0f, 0.05f);
	espera(s->golpes[lejos] > 0 && s->c.activa[0].x > 130.0f, "y alcanza a otro barco");
	(void)ee_calamidades_mueve(&s->c, numero, 0, 90.0f, 50.0f);
	corre(s, 24.0f, 0.05f);
	espera(s->c.n_activas == 1 && s->c.activa[0].x > 100.0f, "no se mete en tierra");
	corre(s, 2.0f, 0.05f);
	espera(s->c.n_activas == 0, "a los 80 s amaina");
	espera(s->c.n_sucesos > 20 && s->c.sucesos[1].que == EE_SUCESO_RAYO, "y deja dicho donde cae cada rayo");
	desmonta(s);
}

static void prueba_peste(datos *d)
{
	escena *s = monta(d, 11);
	int i, enfermos = 0, muertos = 0, hombre, dentro;

	for (i = 0; i < 100; i++)
		(void)pon(d, s, 21, 1, 30.0f + 0.5f * (float)(i % 10), 30.0f + 0.5f * (float)(i / 10));
	hombre = pon(d, s, 21, 1, 60.0f, 60.0f);      /* solo, lejos de todos */
	dentro = pon(d, s, 21, 1, 29.5f, 30.0f);      /* pegado al grupo, en un templo */
	templo(s, 20.0f, 30.0f, 9.6f);
	espera(lanza(s, EE_CAL_PESTE, 0.0f, 0.0f, 0) == EE_LANZA_OK, "la peste entra en un campamento");
	espera(ee_calamidades_males(&s->c, 0) == 1u << EE_CAL_PESTE && !ee_calamidades_males(&s->c, 1),
		"primero la coge uno");
	corre(s, 3.05f, 0.05f);
	espera(casi(s->dano[0], 6.0f), "6 puntos cada 3 s");
	corre(s, 60.0f, 0.05f);
	for (i = 0; i < 100; i++)
		enfermos += ee_calamidades_males(&s->c, i) != 0;
	espera(enfermos > 10, "y se contagia");
	espera(!ee_calamidades_males(&s->c, hombre) && !ee_calamidades_males(&s->c, dentro),
		"ni al que esta lejos ni al que ampara un templo");
	corre(s, 240.0f, 0.05f);
	for (i = 0; i < 100; i++)
		muertos += !(s->b[i].vida > 0.0f);
	espera(muertos > 50 && s->c.enfermos == 0, "mata despacio y a los cinco minutos se acaba");
	desmonta(s);

	/* el enfermo que se refugia en un templo deja de sufrir, pero no se cura */
	s = monta(d, 12);
	hombre = pon(d, s, 21, 1, 50.0f, 50.0f);
	s->b[hombre].vida = s->b[hombre].vida_max = 10000.0f;
	(void)lanza(s, EE_CAL_PESTE, 0.0f, 0.0f, hombre);
	corre(s, 30.0f, 0.1f);
	espera(s->golpes[hombre] == 10, "diez golpes en medio minuto");
	templo(s, 50.0f, 50.0f, 5.0f);
	corre(s, 30.0f, 0.1f);
	espera(s->golpes[hombre] == 10 && ee_calamidades_males(&s->c, hombre), "en el templo, ninguno");
	s->b[hombre].x = 90.0f;
	corre(s, 30.0f, 0.1f);
	espera(s->golpes[hombre] == 20, "al salir vuelve a sufrir");
	s->b[hombre].presente = 0;
	corre(s, 30.0f, 0.1f);
	espera(s->golpes[hombre] == 20, "dentro de un transporte tampoco");
	ee_calamidades_olvida(&s->c, hombre);
	espera(!ee_calamidades_males(&s->c, hombre) && s->c.enfermos == 0,
		"el que ocupa el sitio de un muerto nace sano");
	desmonta(s);
}

static void prueba_malaria(datos *d)
{
	escena *s = monta(d, 21);
	int uno = pon(d, s, 21, 1, 30.0f, 30.0f), cerca = pon(d, s, 13, 1, 32.0f, 30.0f);
	int lejos = pon(d, s, 21, 1, 33.0f, 30.0f), robot = pon(d, s, 230, 1, 30.0f, 31.0f);

	espera(lanza(s, EE_CAL_MALARIA, 0.0f, 0.0f, uno) == EE_LANZA_OK, "malaria");
	espera(ee_calamidades_males(&s->c, cerca) && !ee_calamidades_males(&s->c, lejos) &&
		!ee_calamidades_males(&s->c, robot), "la coge el grupo, menos los robots");
	corre(s, 70.0f, 0.05f);
	espera(casi(s->b[uno].vida, 0.25f * s->b[uno].vida_max) &&
		casi(s->b[cerca].vida, 0.25f * s->b[cerca].vida_max) && s->golpes[lejos] == 0,
		"los deja en la cuarta parte, sin matar a nadie");
	desmonta(s);
}

static void prueba_volcan(datos *d)
{
	escena *s = monta(d, 31);
	int i, x, y, tocados = 0, encima;

	for (y = -10; y <= 10; y++)
		for (x = -9; x <= 9; x++)
			(void)pon(d, s, 21, 1, 50.0f + (float)x, 50.0f + (float)y);
	encima = 10 * 19 + 9;
	(void)pon(d, s, 5, 1, 50.0f, 54.0f); /* un avion */
	templo(s, 56.0f, 50.0f, 3.0f);
	espera(lanza(s, EE_CAL_VOLCAN, 50.0f, 50.0f, -1) == EE_LANZA_OK, "nace un volcan");
	corre(s, 13.0f, 0.05f);
	for (i = 0; i < s->n; i++) {
		float dx = s->b[i].x - 50.0f, dy = s->b[i].y - 50.0f, r = (9.0f + 1.0f) * CELDA + 0.01f;

		if (s->golpes[i] == 0)
			continue;
		tocados++;
		if (dx * dx + dy * dy > r * r || ee_zonas_calamidad(&s->z, s->b[i].x, s->b[i].y, 0) >= 0)
			tocados = -1000;
	}
	espera(tocados > 15 && s->c.n_activas == 0, "sus bolas caen alrededor y no en la zona del templo");
	espera(s->golpes[encima] == 0, "justo encima no cae ninguna");
	espera(s->golpes[s->n - 1] == 0, "ni a los aviones");
	espera(s->c.n_sucesos == 41, "cuarenta bolas en 12 s");
	desmonta(s);
	s = monta(d, 32);
	espera(lanza(s, EE_CAL_VOLCAN, 150.0f, 50.0f, -1) == EE_LANZA_OK, "tambien en el agua");
	desmonta(s);
}

static void prueba_fuego(datos *d)
{
	escena *s = monta(d, 41);
	int i, arden = 0, muralla, lejos;

	for (i = 0; i < 20; i++)
		(void)pon(d, s, 37, 1, 30.0f + 1.5f * (float)i, 30.0f);
	muralla = pon(d, s, 467, 1, 30.0f, 31.0f);
	lejos = pon(d, s, 34, 1, 30.0f, 45.0f);
	for (i = 0; i < s->n; i++)
		s->b[i].vida = s->b[i].vida_max = 1000.0f;
	espera(lanza(s, EE_CAL_FUEGO, 0.0f, 0.0f, 0) == EE_LANZA_OK, "arde una casa");
	corre(s, 71.0f, 0.05f);
	for (i = 0; i < 20; i++)
		arden += s->golpes[i] > 0;
	espera(s->golpes[0] == 17 && s->dano[0] >= 850.0f && s->dano[0] <= 1000.0f,
		"17 golpes de 50 a 65: casi un edificio de 1000");
	espera(arden >= 2 && s->golpes[muralla] == 0 && s->golpes[lejos] == 0,
		"pasa a las casas de al lado, no a la piedra ni a lo que esta lejos");
	espera(s->c.enfermos == 0, "y se apaga al cabo de 70 s, tambien en las que se han contagiado");
	desmonta(s);
}

static void prueba_repetible(datos *d)
{
	float antes[GENTE];
	int vuelta, i, iguales = 1;

	/* todas a la vez; el mismo tiempo repartido de otra manera */
	for (vuelta = 0; vuelta < 3; vuelta++) {
		escena *s = monta(d, vuelta < 2 ? 99 : 100);

		for (i = 0; i < 300; i++)
			(void)pon(d, s, i % 5 == 0 ? 34 : i % 7 == 0 ? 13 : 21, i % 8,
				60.0f + 0.7f * (float)(i % 20), 60.0f + 0.7f * (float)(i / 20));
		templo(s, 74.0f, 70.0f, 3.0f);
		(void)lanza(s, EE_CAL_TERREMOTO, 65.0f, 65.0f, -1);
		(void)lanza(s, EE_CAL_VOLCAN, 68.0f, 62.0f, -1);
		(void)lanza(s, EE_CAL_PESTE, 0.0f, 0.0f, 1);
		(void)lanza(s, EE_CAL_MALARIA, 0.0f, 0.0f, 47);
		(void)lanza(s, EE_CAL_FUEGO, 0.0f, 0.0f, 25);
		corre(s, 90.0f, vuelta == 0 ? 0.05f : 0.5f);
		if (vuelta == 0)
			for (i = 0; i < s->n; i++)
				antes[i] = s->b[i].vida;
		else if (vuelta == 1)
			for (i = 0; i < s->n; i++)
				iguales &= antes[i] == s->b[i].vida;
		else {
			int distintos = 0;

			for (i = 0; i < s->n; i++)
				distintos += antes[i] != s->b[i].vida;
			espera(distintos > 10, "con otra semilla sale otra cosa");
		}
		desmonta(s);
	}
	espera(iguales, "la misma semilla da lo mismo, con pasos cortos o largos");
}

/* Nueve mil enfermos apinados: lo peor que cabe en una partida. */
static void prueba_multitud(datos *d)
{
	size_t n = 9000, i, sanos = 0;
	ee_cal_blanco *b = (ee_cal_blanco *)ee_calloc(n, sizeof *b);
	ee_calamidades c;
	ee_cal_orden o = orden(EE_CAL_PESTE, 20.0f, 20.0f, 0);

	ee_calamidades_init(&c, &d->rel, NULL, CELDA, 200.0f, 200.0f, 5);
	for (i = 0; i < n; i++) {
		b[i].x = 20.0f + 0.4f * (float)(i % 95);
		b[i].y = 20.0f + 0.4f * (float)(i / 95);
		b[i].vida = b[i].vida_max = 1000.0f;
		b[i].afecta = ee_religion_get(&d->rel, 21)->afecta;
		b[i].presente = 1;
	}
	(void)ee_calamidades_lanza(&c, &o, b, n, NULL);
	for (i = 0; i < 6200; i++)
		ee_calamidades_paso(&c, b, n, NULL, 0.05f, NULL, NULL, NULL, NULL);
	for (i = 0; i < n; i++) {
		sanos += b[i].vida == 1000.0f;
		anota_f(b[i].vida);
	}
	espera(sanos < n && c.enfermos == 0, "nueve mil a la vez");
	ee_calamidades_free(&c);
	free(b);
}

static void prueba_profeta(void)
{
	float t = 0.0f;
	int pasos = 0;

	espera(ee_profeta_paso(&t, EE_LANZA_LEJOS, EE_PROFETA_CONCENTRA, 0.05f) == EE_PROFETA_ACERCATE &&
		ee_profeta_paso(&t, EE_LANZA_SIN_PODER, EE_PROFETA_CONCENTRA, 0.05f) == EE_PROFETA_ESPERA && t == 0.0f,
		"se acerca y espera a tener poder");
	while (pasos < 1000 && ee_profeta_paso(&t, EE_LANZA_OK, EE_PROFETA_CONCENTRA, 0.05f) != EE_PROFETA_LANZA)
		pasos++;
	espera(pasos >= 58 && pasos <= 61, "se concentra 3 s");
	espera(ee_profeta_paso(&t, EE_LANZA_PROTEGIDO, EE_PROFETA_CONCENTRA, 0.05f) == EE_PROFETA_DEJALO && t == 0.0f,
		"si le ponen un templo, lo deja");
}

/* ---- tablas ---- */

static const char *modelo(datos *d, uint32_t objeto)
{
	const ee_economy_object *o = ee_economy_get(&d->eco, objeto);
	const ee_graphic *g = o ? ee_graphics_get(&d->graf, o->graphic_id) : NULL;

	return g ? g->model : "-";
}

static void tablas(datos *d)
{
	static const uint32_t graficos[] = { 361, 349, 438, 464, 496, 497, 498, 506, 507, 547, 548, 652,
		759, 785, 788, 789, 791, 793, 795, 796, 798, 802, 804, 813 };
	static const uint32_t quienes[] = { 1, 216, 221, 475, 298, 724, 742, 752 };
	unsigned e;
	size_t k;
	uint32_t i;

	printf("zonas por epoca, con todo investigado (radio desde la pared, celdas del juego)\n");
	for (e = 0; e < d->arbol.n_epochs; e++) {
		float t;

		investiga(d, EE_TEMPLO_ID, (int)e);
		t = radio_de(d, EE_TEMPLO_ID);
		investiga(d, EE_UNIVERSIDAD_ID, (int)e);
		printf("  %-18s templo %4.1f  universidad %4.1f\n", ee_economy_epoch_name(e), t,
			ee_economy_available(ee_economy_get(&d->eco, EE_UNIVERSIDAD_ID), e) ?
			radio_de(d, EE_UNIVERSIDAD_ID) : 0.0f);
	}
	printf("calamidades\n");
	for (k = 0; k < EE_CAL_TIPOS; k++) {
		const ee_calamidad_fila *c = &d->rel.calamidad[k];
		int n = 0;

		for (i = 0; i < d->rel.n_objetos; i++)
			n += (d->rel.objetos[i].afecta >> k & 1u) != 0;
		printf("  %2u %-10s apunta %u coste %3u dura %6u ms conjunto %3u (%d objetos) crea %u %s "
			"param %u %u %u %u %u %u factor %g %g %g %g\n", c->fila, c->nombre, c->apunta, c->coste,
			c->duracion_ms, c->conjunto, n, c->objeto, c->objeto ? modelo(d, c->objeto) : "",
			c->param[0], c->param[1], c->param[2], c->param[3], c->param[4], c->param[5],
			(double)c->factor[0], (double)c->factor[1], (double)c->factor[2], (double)c->factor[3]);
	}
	printf("religiosos\n");
	for (k = 0; k < sizeof quienes / sizeof quienes[0]; k++) {
		const ee_economy_object *o = ee_economy_get(&d->eco, quienes[k]);
		const ee_religion_objeto *r = ee_religion_get(&d->rel, quienes[k]);

		if (o)
			printf("  %3u %-30s vida %g alcance %g poder %g recarga %g convierte %g s rasgos %u %s\n",
				o->id, o->name, (double)o->hit_points, (double)o->attack_range, (double)r->poder,
				(double)r->recarga, (double)r->convierte, r->rasgos, modelo(d, o->id));
	}
	printf("graficos\n");
	for (k = 0; k < sizeof graficos / sizeof graficos[0]; k++) {
		const ee_graphic *g = ee_graphics_get(&d->graf, graficos[k]);

		if (g)
			printf("  %u %s: %s %s\n", g->id, g->name, g->model, g->texture);
	}
}

/* ------------------------------------------------------------ en la partida */

#define TPARTIDA 100.0f

static void nueva_partida(const datos *d, ee_sk_match *m, int jugadores, const int *bando,
		unsigned epoca)
{
	int k;

	ee_sk_init(m, &d->eco, TPARTIDA, TPARTIDA, 1000.0f);
	(void)ee_sk_set_religion(m, &d->rel);
	ee_sk_set_techtree(m, &d->arbol);
	(void)ee_sk_set_players(m, jugadores, bando, 7);
	for (k = 0; k < jugadores; k++)
		m->epoch[k] = epoca;
	ee_sk_reset(m);
	m->ia_parada = 1;
	/* cada uno, con su capital en una esquina */
	for (k = 0; k < jugadores; k++) {
		m->capital[k] = ee_sk_spawn(m, EE_SK_CAPITAL_ID, k, k % 2 ? 90.0f : 10.0f, 90.0f - 25.0f * (float)(k / 2));
		(void)ee_sk_spawn(m, EE_SK_CITIZEN_ID, k, k % 2 ? 90.0f : 10.0f, 97.0f);
	}
}

static void pasa(ee_sk_match *m, float segundos)
{
	int k, n = (int)(segundos * 10.0f + 0.5f);

	for (k = 0; k < n; k++)
		ee_sk_update(m, 0.1f);
}

static int nuevo(ee_sk_match *m, uint32_t tipo, int equipo, float x, float y)
{
	int k = ee_sk_spawn(m, tipo, equipo, x, y);

	if (k < 0)
		ee_fatal("no se pudo poner el objeto %u", (unsigned)tipo);
	return k;
}

static int investiga_ya(ee_sk_match *m, int equipo, uint32_t tec)
{
	int k;

	for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++)
		m->stock[equipo][k] = 10000.0f;
	if (ee_sk_queue_research(m, equipo, tec) != 0)
		return 0;
	pasa(m, 20.0f);
	return ee_sk_research_done(m, equipo, tec);
}

static void partida_templo(const datos *d)
{
	ee_sk_match m;
	ee_sk_stats s;
	float coste[7];
	int templo, k, n = 0;
	size_t i;

	nueva_partida(d, &m, 2, NULL, 0);
	espera(ee_sk_can_build(&m, 0, EE_TEMPLO_ID, 40.0f, 40.0f) == 0 || m.stock[0][EE_RESOURCE_WOOD] >= 225.0f,
		"el templo se puede levantar si se paga");
	espera(ee_sk_available(&m, 0, EE_TEMPLO_ID) && !ee_sk_available(&m, 0, EE_UNIVERSIDAD_ID),
		"templo desde la primera epoca; universidad, no");
	espera(ee_sk_object_cost(&m, EE_TEMPLO_ID, coste) == 0 && casi(coste[EE_RESOURCE_WOOD], 225.0f) &&
		casi(coste[EE_RESOURCE_STONE], 50.0f), "coste del templo");
	espera(!ee_sk_can_train(&m, 0, EE_SACERDOTE_ID), "sin templo no hay sacerdotes");
	templo = nuevo(&m, EE_TEMPLO_ID, 0, 30.0f, 30.0f);
	espera(ee_sk_can_train(&m, 0, EE_SACERDOTE_ID) && ee_sk_can_train(&m, 0, EE_PROFETA_ID),
		"el templo entrena sacerdotes y profetas");
	espera(ee_sk_protects(&m, EE_TEMPLO_ID) == EE_PROTEGE_CALAMIDAD &&
		ee_sk_protects(&m, EE_UNIVERSIDAD_ID) == EE_PROTEGE_CONVERSION, "de que protege cada uno");
	m.stock[0][EE_RESOURCE_FOOD] = m.stock[0][EE_RESOURCE_GOLD] = 1000.0f;
	espera(ee_sk_queue_at(&m, 0, templo, EE_SACERDOTE_ID) == 0 &&
		ee_sk_queue_at(&m, 0, templo, EE_PROFETA_ID) == 0, "encarga los dos");
	pasa(&m, 100.0f);
	for (i = 0; i < m.n_entities; i++)
		n += m.entities[i].alive && ee_sk_power_max(&m, m.entities[i].type_id) > 0.0f;
	espera(n == 2 && ee_sk_population(&m, 0) == 7, "salen el sacerdote y el profeta, que cuenta 5");
	/* las investigaciones */
	m.epoch[0] = 4;
	ee_sk_stats_team(&m, 0, EE_SACERDOTE_ID, 0, &s);
	espera(casi(s.alcance_juego, 4.0f), "alcance 4 del sacerdote");
	espera(investiga_ya(&m, 0, 3071), "se investiga Polytheism");
	ee_sk_stats_team(&m, 0, EE_SACERDOTE_ID, 0, &s);
	espera(casi(s.alcance_juego, 5.0f) && casi(s.range, 5.0f * CELDA), "y su alcance pasa a 5");
	espera(casi(ee_sk_sacred_radius(&m, 0, EE_TEMPLO_ID),
		(8.0f + ee_economy_get(&d->eco, EE_TEMPLO_ID)->footprint * 0.5f) * CELDA), "zona del templo: 8");
	espera(investiga_ya(&m, 0, 2051), "se investiga Ancestor Worship");
	espera(casi(ee_sk_sacred_radius(&m, 0, EE_TEMPLO_ID),
		(9.0f + ee_economy_get(&d->eco, EE_TEMPLO_ID)->footprint * 0.5f) * CELDA) &&
		ee_sk_sacred_radius(&m, 1, EE_TEMPLO_ID) < ee_sk_sacred_radius(&m, 0, EE_TEMPLO_ID),
		"crece la suya y no la del otro");
	for (k = 0; k < (int)m.n_entities; k++)
		anota_f(m.entities[k].poder);
	ee_sk_free(&m);
}

static void partida_conversion(const datos *d)
{
	ee_sk_match m;
	int cura, garrote, casa, otro, k, uni, quieto;
	unsigned n;

	nueva_partida(d, &m, 2, NULL, 7);
	cura = nuevo(&m, EE_SACERDOTE_ID, 0, 50.0f, 50.0f);
	garrote = nuevo(&m, EE_SK_CITIZEN_ID, 1, 51.5f, 50.0f);
	casa = nuevo(&m, EE_SK_HOUSE_ID, 1, 50.0f, 56.0f);
	pasa(&m, 20.0f);
	espera(m.entities[garrote].team == 1, "sin poder no convierte a nadie");
	pasa(&m, 12.0f);
	espera(m.entities[garrote].team == 0 && m.entities[garrote].alive,
		"con el poder lleno convierte solo al que tiene al lado");
	(void)ee_sk_conversions(&m, &n);
	espera(n == 1 && m.golpes[1] > 0, "queda apuntado y se le avisa al que lo pierde");
	espera(m.entities[cura].poder < 40.0f && m.entities[cura].state == EE_SK_IDLE,
		"gasta el poder y vuelve a esperar");
	/* edificios: hacen falta los misioneros */
	m.entities[cura].poder = 100.0f;
	espera(ee_sk_convert_state(&m, cura, casa) == EE_CONV_FALTA_MISION &&
		!ee_sk_order_convert(&m, 0, &cura, 1, casa), "un edificio pide Missionaries");
	espera(investiga_ya(&m, 0, 8085) == 0, "que no se puede investigar sin templo");
	(void)nuevo(&m, EE_TEMPLO_ID, 0, 20.0f, 20.0f);
	espera(investiga_ya(&m, 0, 8085), "con templo, si");
	ee_sk_order_attack(&m, 0, &cura, 1, casa);
	espera(m.entities[cura].state == EE_SK_CONVERT, "la orden de atacar le vale al sacerdote");
	pasa(&m, 40.0f);
	espera(m.entities[casa].team == 0, "convierte la casa");
	/* un religioso, con la imprenta */
	otro = nuevo(&m, EE_SACERDOTE_ID, 1, m.entities[cura].x + 1.5f, m.entities[cura].y);
	espera(ee_sk_convert_state(&m, cura, otro) == EE_CONV_FALTA_IMPRENTA, "un sacerdote pide la imprenta");
	m.entities[otro].alive = 0;
	espera(ee_sk_convert_state(&m, cura, m.capital[1]) == EE_CONV_INMUNE, "el capitolio no");
	/* la universidad del otro lo ampara */
	uni = nuevo(&m, EE_UNIVERSIDAD_ID, 1, 70.0f, 30.0f);
	quieto = nuevo(&m, EE_SK_CITIZEN_ID, 1, 70.0f, 34.0f);
	espera(ee_sk_convert_state(&m, cura, quieto) == EE_CONV_PROTEGIDO, "la universidad protege");
	m.entities[cura].x = 70.0f;
	m.entities[cura].y = 36.0f;
	m.entities[cura].goal_x = 70.0f;
	m.entities[cura].goal_y = 36.0f;
	m.entities[cura].poder = 100.0f;
	pasa(&m, 15.0f);
	espera(m.entities[quieto].team == 1, "y dentro de ella no lo convierte");
	/* que el ciudadano, que se defiende, no lo mate antes */
	espera(m.entities[cura].hp < m.entities[cura].max_hp, "el que esta a tiro le pega");
	if (!m.entities[cura].alive)
		cura = nuevo(&m, EE_SACERDOTE_ID, 0, 70.0f, 36.0f);
	m.entities[cura].poder = 100.0f;
	m.entities[uni].alive = 0;
	m.estorbos_cambio = 1;
	pasa(&m, 8.0f);
	espera(m.entities[quieto].team == 0, "cuando cae, si");
	/* sin sitio en la poblacion se queda esperando */
	m.entities[quieto].alive = 0; /* que no se peleen */
	garrote = nuevo(&m, EE_SK_CITIZEN_ID, 1, 71.0f, 37.0f);
	m.unit_limit = 2 * ee_sk_population(&m, 0);
	m.entities[cura].poder = 100.0f;
	espera(ee_sk_order_convert(&m, 0, &cura, 1, garrote) == 1, "se lo manda");
	pasa(&m, 10.0f);
	espera(m.entities[garrote].team == 1 && casi(ee_sk_preaching(&m.entities[cura]), 1.0f) &&
		casi(m.entities[cura].poder, 100.0f), "convencido, pero no cabe");
	m.unit_limit += 2;
	pasa(&m, 0.2f);
	espera(m.entities[garrote].team == 0, "en cuanto cabe, cambia");
	for (k = 0; k < (int)m.n_entities; k++) {
		anota_f(m.entities[k].x);
		anota_f(m.entities[k].hp);
	}
	ee_sk_free(&m);
}

static void partida_edificios(const datos *d)
{
	ee_sk_match m;
	int base, avion, granja, cura, cuartel;
	float antes;

	nueva_partida(d, &m, 2, NULL, 10);
	(void)nuevo(&m, EE_TEMPLO_ID, 0, 20.0f, 20.0f);
	(void)investiga_ya(&m, 0, 8085);
	base = nuevo(&m, EE_SK_AIRPORT_ID, 1, 60.0f, 60.0f);
	avion = nuevo(&m, 72, 1, 60.0f, 60.0f);
	granja = nuevo(&m, EE_SK_FARM_ID, 1, 40.0f, 60.0f);
	cuartel = nuevo(&m, EE_SK_BARRACKS_ID, 1, 40.0f, 40.0f);
	cura = nuevo(&m, EE_SACERDOTE_ID, 0, 40.0f, 57.0f);
	pasa(&m, 5.0f);
	m.stock[1][EE_RESOURCE_FOOD] = m.stock[1][EE_RESOURCE_GOLD] = m.stock[1][EE_RESOURCE_IRON] =
		m.stock[1][EE_RESOURCE_WOOD] = 1000.0f;
	antes = m.stock[1][EE_RESOURCE_FOOD] + m.stock[1][EE_RESOURCE_GOLD] + m.stock[1][EE_RESOURCE_IRON] +
		m.stock[1][EE_RESOURCE_WOOD];
	{
		uint32_t ids[EE_SK_ROSTER_MAX];
		size_t n = ee_sk_roster(&m, ids, EE_SK_ROSTER_MAX), i;

		for (i = 0; i < n && ee_sk_queue_at(&m, 1, cuartel, ids[i]) != 0; i++)
			;
		espera(i < n && ee_sk_queue_of(&m, cuartel) != NULL, "el cuartel tiene un encargo");
	}
	m.entities[cura].poder = 100.0f;
	espera(ee_sk_order_convert(&m, 0, &cura, 1, granja) == 1, "a por la granja");
	pasa(&m, 25.0f);
	espera(m.entities[granja].team == 0 && m.entities[granja].source >= 0 &&
		m.sources[m.entities[granja].source].dueno == 0, "la granja cambia con su comida");
	m.entities[cura].x = m.entities[cura].goal_x = 40.0f;
	m.entities[cura].y = m.entities[cura].goal_y = 44.0f;
	m.entities[cura].poder = 100.0f;
	(void)ee_sk_order_convert(&m, 0, &cura, 1, cuartel);
	{
		int k;

		/* que no de tiempo a que salga: se mira solo que el encargo se devuelve */
		for (k = 0; k < 300 && m.entities[cuartel].team == 1; k++) {
			if (m.n_colas)
				m.colas[0].falta = 50.0f;
			pasa(&m, 0.1f);
		}
	}
	espera(m.entities[cuartel].team == 0 && !ee_sk_queue_of(&m, cuartel) &&
		m.stock[1][EE_RESOURCE_FOOD] + m.stock[1][EE_RESOURCE_GOLD] + m.stock[1][EE_RESOURCE_IRON] +
		m.stock[1][EE_RESOURCE_WOOD] >= antes - 0.5f, "el encargo del cuartel se le devuelve");
	m.entities[cura].x = m.entities[cura].goal_x = 60.0f;
	m.entities[cura].y = m.entities[cura].goal_y = 54.0f;
	m.entities[cura].poder = 100.0f;
	espera(m.entities[avion].base == base, "el avion tiene su aeropuerto");
	(void)ee_sk_order_convert(&m, 0, &cura, 1, base);
	pasa(&m, 30.0f);
	espera(m.entities[base].team == 0 && (m.entities[avion].altura > 0.0f || m.entities[avion].team == 0),
		"los aviones posados van con el aeropuerto");
	pasa(&m, 5.0f);
	ee_sk_free(&m);
}

static void partida_calamidades(const datos *d)
{
	static const int bandos[3] = { 1, 2, 1 };
	ee_sk_match m;
	int profeta, casa, templo, soldado, amigo, k, lejos;
	float vida;

	nueva_partida(d, &m, 3, bandos, 5);
	profeta = nuevo(&m, EE_PROFETA_ID, 0, 50.0f, 50.0f);
	casa = nuevo(&m, EE_SK_HOUSE_ID, 1, 60.0f, 50.0f);
	espera(ee_sk_calamity_state(&m, profeta, EE_CAL_TERREMOTO, -1, 60.0f, 50.0f) == EE_LANZA_SIN_PODER,
		"sin poder no hay calamidad");
	m.entities[profeta].poder = 100.0f;
	espera(ee_sk_calamity_state(&m, profeta, EE_CAL_HURACAN, -1, 60.0f, 50.0f) == EE_LANZA_SUELO,
		"un huracan en tierra, no");
	espera(ee_sk_order_calamity(&m, 0, &profeta, 1, EE_CAL_TERREMOTO, -1, 60.0f, 50.0f) == EE_LANZA_OK,
		"manda un terremoto lejos");
	pasa(&m, 1.0f);
	espera(m.entities[profeta].moving && !ee_sk_calamities(&m)->n_activas, "primero se acerca");
	for (k = 0; k < 200 && !ee_sk_calamities(&m)->n_activas; k++)
		pasa(&m, 0.1f);
	espera(ee_sk_calamities(&m)->n_activas == 1 && m.entities[profeta].poder < 60.0f, "y lo lanza");
	pasa(&m, 65.0f);
	espera(!m.entities[casa].alive && !ee_sk_calamities(&m)->n_activas, "la casa cae y el terremoto pasa");
	/* el templo cierra el sitio */
	templo = nuevo(&m, EE_TEMPLO_ID, 1, 60.0f, 30.0f);
	m.entities[profeta].poder = 100.0f;
	espera(ee_sk_calamity_state(&m, profeta, EE_CAL_TERREMOTO, -1, 60.0f, 31.0f) == EE_LANZA_PROTEGIDO,
		"dentro de la zona de un templo no se puede");
	vida = m.entities[templo].hp;
	/* la peste alcanza a todos y no sube a los barcos */
	soldado = nuevo(&m, EE_SK_CITIZEN_ID, 1, 52.0f, 60.0f);
	amigo = nuevo(&m, EE_SK_CITIZEN_ID, 2, 52.4f, 60.0f);
	lejos = nuevo(&m, EE_SK_CITIZEN_ID, 1, 20.0f, 60.0f);
	espera(ee_sk_calamity_state(&m, profeta, EE_CAL_PESTE, m.capital[1], 0.0f, 0.0f) == EE_LANZA_BLANCO,
		"la peste no es para los edificios");
	espera(ee_sk_order_calamity(&m, 0, &profeta, 1, EE_CAL_PESTE, soldado, 0.0f, 0.0f) == EE_LANZA_OK,
		"manda la peste");
	for (k = 0; k < 300 && !ee_sk_ills(&m, soldado); k++)
		pasa(&m, 0.1f);
	espera(ee_sk_ills(&m, soldado) == 1u << EE_CAL_PESTE, "queda apestado");
	for (k = 0; k < 1200 && m.entities[soldado].alive && !ee_sk_ills(&m, amigo); k++)
		pasa(&m, 0.1f);
	espera(!m.entities[soldado].alive || ee_sk_ills(&m, amigo), "y mata o contagia al de al lado");
	pasa(&m, 100.0f);
	espera(m.entities[lejos].alive && !ee_sk_ills(&m, lejos) && casi(m.entities[templo].hp, vida),
		"a lo que esta lejos no le pasa nada");
	espera(!m.result, "la partida sigue");
	for (k = 0; k < (int)m.n_entities; k++)
		anota_f(m.entities[k].hp);
	ee_sk_free(&m);
}

static int agua_a_la_izquierda(const void *datos, float x, float y)
{
	(void)datos;
	(void)y;
	return x < 60.0f ? EE_SK_SUELO_AGUA : EE_SK_SUELO_TIERRA;
}

/* Deja a un profeta de un jugador automatico con todo su poder a ver que lanza en dos minutos:
 * su tipo, o -1. En `m` esta ya lo que tenga delante. */
static int que_lanza(ee_sk_match *m, float x, float y)
{
	const ee_calamidades *c = ee_sk_calamities(m);
	int profeta = nuevo(m, EE_PROFETA_ID, 1, x, y), k;
	unsigned antes = c->n_sucesos;

	m->entities[profeta].poder = 100.0f;
	m->ia_parada = 0;
	for (k = 0; k < 1200; k++) {
		ee_sk_update(m, 0.1f);
		for (; antes < c->n_sucesos; antes++)
			if (c->sucesos[antes % EE_CALAMIDADES_SUCESOS].que == EE_SUCESO_EMPIEZA)
				return c->sucesos[antes % EE_CALAMIDADES_SUCESOS].tipo;
	}
	return -1;
}

/* Que lanzan los profetas de los jugadores automaticos y donde se lo piensan. */
static void partida_profetas(const datos *d)
{
	static const int bandos[3] = { 1, 2, 2 };
	unsigned vistas = 0;
	int caso, k, tipo;

	for (caso = 0; caso < 9; caso++) {
		static const char *const que[9] = {
			"sobre unas casas, un terremoto o fuego", "con una suya al lado, nada",
			"con una de un aliado al lado, nada", "con un templo encima, nada",
			"sobre mucha gente, algo que la mate", "con los suyos en medio, nada",
			"sobre mucha gente con una casa suya al lado, una enfermedad", "sobre unos barcos, un huracan o fuego",
			"con un barco suyo al lado, nada"
		};
		ee_sk_match m;
		int bien;

		nueva_partida(d, &m, 3, bandos, 7);
		if (caso >= 7)
			ee_sk_set_ground(&m, agua_a_la_izquierda, NULL);
		m.ia[1].caracter = EE_CARACTER_RELIGIOSA;
		if (caso <= 3)
			for (k = 0; k < 4; k++)
				(void)nuevo(&m, EE_SK_HOUSE_ID, 0, 64.0f + 3.0f * (float)(k % 2), 78.0f + 3.0f * (float)(k / 2));
		if (caso == 6)
			(void)nuevo(&m, EE_SK_HOUSE_ID, 1, 80.0f, 80.0f);
		if (caso == 1 || caso == 2)
			(void)nuevo(&m, EE_SK_HOUSE_ID, caso, 61.0f, 79.0f);
		if (caso == 3)
			(void)nuevo(&m, EE_TEMPLO_ID, 0, 70.0f, 79.0f);
		if (caso >= 4 && caso <= 6)
			for (k = 0; k < 12; k++)
				(void)nuevo(&m, EE_SK_CITIZEN_ID, 0, 74.0f + 0.5f * (float)(k % 4), 80.0f + 0.5f * (float)(k / 4));
		if (caso == 5)
			for (k = 0; k < 12; k++) {
				int uno = nuevo(&m, EE_SK_CITIZEN_ID, 2, 74.2f + 0.5f * (float)(k % 4), 80.2f + 0.5f * (float)(k / 4));

				/* que los otros no los maten antes */
				m.entities[uno].hp = m.entities[uno].max_hp = 1.0e5f;
			}
		if (caso >= 7)
			for (k = 0; k < 3; k++)
				(void)nuevo(&m, 108, 0, 58.0f, 86.0f + 2.0f * (float)k);
		if (caso == 8)
			(void)nuevo(&m, 108, 2, 55.0f, 88.0f);
		tipo = que_lanza(&m, 78.0f, 88.0f);
		bien = caso == 0 ? tipo == EE_CAL_TERREMOTO || tipo == EE_CAL_FUEGO :
			caso == 4 ? tipo == EE_CAL_VOLCAN || tipo == EE_CAL_PESTE || tipo == EE_CAL_MALARIA :
			caso == 6 ? tipo == EE_CAL_PESTE || tipo == EE_CAL_MALARIA : caso == 7 ? tipo == EE_CAL_HURACAN || tipo == EE_CAL_FUEGO : tipo < 0;
		if (tipo >= 0)
			vistas |= 1u << tipo;
		printf("profeta, %s: %d\n", que[caso], tipo);
		espera(bien, que[caso]);
		ee_sk_free(&m);
	}
	espera((vistas & (vistas - 1u)) != 0, "no lanzan siempre la misma");
}

/* Veinte minutos de un rival religioso contra otro normal, en llano y con recursos regalados. */
static void partida_rival(const datos *d)
{
	ee_sk_match m;
	unsigned convertidos, templos = 0, religiosos = 0, sagrados = 0;
	size_t i;
	int k;

	ee_sk_init(&m, &d->eco, TPARTIDA, TPARTIDA, 1000.0f);
	(void)ee_sk_set_religion(&m, &d->rel);
	ee_sk_set_techtree(&m, &d->arbol);
	(void)ee_sk_set_players(&m, 2, NULL, 3);
	m.epoch[0] = m.epoch[1] = 4;
	for (k = 0; k < 2; k++)
		ee_sk_start_team(&m, k);
	ee_sk_reset(&m);
	m.ia[0].automatico = 1;
	m.ia[0].caracter = EE_CARACTER_ESTANDAR;
	m.ia[1].caracter = EE_CARACTER_RELIGIOSA;
	for (k = 0; k < 12000 && !m.result; k++) {
		int e;

		for (e = 0; e < 2 && k % 10 == 0; e++)
			for (i = EE_RESOURCE_FOOD; i <= EE_RESOURCE_IRON; i++)
				m.stock[e][i] += 12.0f;
		ee_sk_update(&m, 0.1f);
		if (k % 600 == 0)
			for (i = 0, religiosos = 0; i < m.n_entities; i++)
				religiosos += m.entities[i].alive && m.entities[i].team == 1 &&
					ee_sk_power_max(&m, m.entities[i].type_id) > 0.0f;
		if (religiosos > sagrados)
			sagrados = religiosos;
	}
	for (i = 0; i < m.n_entities; i++)
		templos += m.entities[i].team == 1 && m.entities[i].type_id == EE_TEMPLO_ID;
	(void)ee_sk_conversions(&m, &convertidos);
	printf("rival: minuto %.0f, resultado %d, %u templos, hasta %u religiosos, %u conversiones, "
		"%u calamidades\n", (double)m.time / 60.0, m.result, templos, sagrados, convertidos,
		(unsigned)ee_sk_calamities(&m)->numero);
	espera(templos > 0 && sagrados > 2, "el religioso levanta templos y entrena sacerdotes");
	espera(convertidos > 0, "y convierte a alguien");
	espera(ee_sk_calamities(&m)->numero > 0, "y algun profeta lanza algo");
	for (i = 0; i < m.n_entities; i++)
		anota_f(m.entities[i].hp);
	ee_sk_free(&m);
}

/* Sin los datos, la partida es la de siempre. */
static void partida_sin_religion(const datos *d)
{
	ee_sk_match m;
	uint32_t ofertas[EE_SK_ROSTER_MAX];
	size_t n, i;
	int hay = 0;

	ee_sk_init(&m, &d->eco, TPARTIDA, TPARTIDA, 1.0f);
	ee_sk_set_techtree(&m, &d->arbol);
	n = ee_sk_roster_buildings(&m, ofertas, EE_SK_ROSTER_MAX);
	for (i = 0; i < n; i++)
		hay |= ofertas[i] == EE_TEMPLO_ID;
	n = ee_sk_roster(&m, ofertas, EE_SK_ROSTER_MAX);
	for (i = 0; i < n; i++)
		hay |= ofertas[i] == EE_SACERDOTE_ID || ofertas[i] == EE_PROFETA_ID;
	espera(!hay && !ee_sk_calamities(&m), "sin religion no hay templo ni religiosos");
	ee_sk_free(&m);
}

/* ------------------------------------------------------------------ robots */

#define LABORATORIO_ID 586u

/* src/skirmish.c: el golpe de cualquier ataque */
void ee_ski_dana(ee_sk_match *m, int indice, float cantidad);

/* Manda a `e` contra `blanco` o a (x, y) con el poder justo y deja pasar un momento. */
static int usa(ee_sk_match *m, int e, int tipo, int blanco, float x, float y)
{
	int que;

	m->entities[e].poder = ee_calamidades_coste(ee_sk_calamities(m), tipo);
	que = ee_sk_order_calamity(m, m->entities[e].team, &e, 1, tipo, blanco, x, y);
	pasa(m, 0.2f);
	return que == EE_LANZA_OK && m->entities[e].poder < 5.0f;
}

static void robots_quien(const datos *d)
{
	static const struct {
		uint32_t id;
		int tipo;
	} suyas[] = {
		{ EE_SK_APOLO_ID, EE_CAL_ESCUDO }, { EE_SK_APOLO_ID, EE_CAL_PULSO },
		{ EE_SK_HADES_ID, EE_CAL_SALTO }, { EE_SK_HADES_ID, EE_CAL_TELETRANSPORTE },
		{ EE_SK_HADES_ID, EE_CAL_VIRUS }, { EE_SK_TEMPESTAD_ID, EE_CAL_RESONADOR },
		{ EE_SK_TEMPESTAD_ID, EE_CAL_TORMENTA }
	};
	const ee_religion_objeto *o;
	unsigned todas = 0;
	size_t i;

	for (i = 0; i < sizeof suyas / sizeof suyas[0]; i++) {
		espera(ee_religion_get(&d->rel, suyas[i].id)->lanza >> suyas[i].tipo & 1u, "cada una, su robot");
		todas |= 1u << suyas[i].tipo;
	}
	espera(todas == ((1u << EE_CAL_DE_ROBOT) - 1u) - ((1u << EE_CAL_DE_PROFETA) - 1u), "no falta ninguna");
	o = ee_religion_get(&d->rel, EE_SK_POSEIDON_ID);
	espera((o->rasgos & EE_RASGO_ASIMILA) && !o->lanza, "el Poseidon solo asimila");
	espera((ee_religion_get(&d->rel, EE_SK_HADES_ID)->rasgos & EE_RASGO_ASIMILABLE) &&
		!(ee_religion_get(&d->rel, EE_SK_CITIZEN_ID)->rasgos & EE_RASGO_ASIMILABLE), "y solo a robots");
	espera(!(ee_religion_get(&d->rel, EE_SK_CITIZEN_ID)->afecta >> EE_CAL_VIRUS & 1u) &&
		(ee_religion_get(&d->rel, EE_SK_HADES_ID)->afecta >> EE_CAL_VIRUS & 1u), "el virus, para robots");
	espera(ee_religion_get(&d->rel, EE_PROFETA_ID)->lanza == (1u << EE_CAL_DE_PROFETA) - 1u,
		"las del profeta siguen siendo las suyas");
}

static void robots_apolo(const datos *d)
{
	ee_sk_match m;
	int apolo, amigo, otro, casa, k;
	float antes, sin, con;

	nueva_partida(d, &m, 2, NULL, 13);
	m.ia_parada = 1;
	apolo = nuevo(&m, EE_SK_APOLO_ID, 0, 50.0f, 50.0f);
	amigo = nuevo(&m, EE_SK_HADES_ID, 0, 52.0f, 50.0f);
	otro = nuevo(&m, EE_SK_HADES_ID, 1, 50.0f, 54.0f);
	casa = nuevo(&m, EE_SK_HOUSE_ID, 1, 46.0f, 54.0f);
	espera(ee_sk_calamity_state(&m, apolo, EE_CAL_ESCUDO, amigo, 0.0f, 0.0f) == EE_LANZA_SIN_PODER,
		"sin poder no hay escudo");
	m.entities[apolo].poder = 100.0f;
	espera(ee_sk_calamity_state(&m, apolo, EE_CAL_ESCUDO, otro, 0.0f, 0.0f) == EE_LANZA_BLANCO,
		"a un enemigo no se le escuda");
	espera(ee_sk_calamity_state(&m, apolo, EE_CAL_SALTO, otro, 0.0f, 0.0f) == EE_LANZA_NO_EXISTE,
		"el Apolo no tiene lo del Hades");
	espera(usa(&m, apolo, EE_CAL_ESCUDO, amigo, 0.0f, 0.0f), "escuda al suyo");
	espera(m.entities[amigo].escudo > 44.0f && casi(m.entities[amigo].escudo_resto, 2000.0f),
		"45 segundos y 2000 puntos");
	antes = m.entities[amigo].hp;
	ee_ski_dana(&m, amigo, 100.0f);
	con = antes - m.entities[amigo].hp;
	antes = m.entities[otro].hp;
	ee_ski_dana(&m, otro, 100.0f);
	sin = antes - m.entities[otro].hp;
	espera(casi(con * 2.0f, sin), "le quita la mitad del golpe");
	pasa(&m, 46.0f);
	espera(!(m.entities[amigo].escudo > 0.0f) && !(m.entities[amigo].escudo_resto > 0.0f), "y se acaba");
	espera(usa(&m, apolo, EE_CAL_PULSO, -1, 49.0f, 54.0f), "suelta un pulso");
	espera(m.entities[otro].pulso > 89.0f && !(m.entities[casa].pulso > 0.0f) &&
		!(m.entities[amigo].pulso > 0.0f), "a los enemigos, y no a los edificios ni a los suyos");
	antes = m.entities[otro].hp;
	ee_ski_dana(&m, otro, 100.0f);
	espera(casi(antes - m.entities[otro].hp, sin * 1.25f), "que reciben un cuarto mas de dano");
	for (k = 0; k < (int)m.n_entities; k++)
		anota_f(m.entities[k].hp);
	ee_sk_free(&m);
}

static void robots_hades(const datos *d)
{
	ee_sk_match m;
	int hades[2], otro, vecino, avion, soldado, transporte, k;
	float vida;

	nueva_partida(d, &m, 2, NULL, 13);
	m.ia_parada = 1;
	hades[0] = nuevo(&m, EE_SK_HADES_ID, 0, 50.0f, 50.0f);
	hades[1] = nuevo(&m, EE_SK_HADES_ID, 0, 52.0f, 50.0f);
	soldado = nuevo(&m, EE_SK_CITIZEN_ID, 1, 50.0f, 53.0f);
	/* el salto */
	espera(usa(&m, hades[0], EE_CAL_SALTO, soldado, 0.0f, 0.0f), "manda a uno a otro tiempo");
	espera(m.entities[soldado].alive && ee_sk_aboard(&m.entities[soldado]), "ya no esta");
	espera(ee_sk_calamity_state(&m, hades[1], EE_CAL_SALTO, soldado, 0.0f, 0.0f) == EE_LANZA_BLANCO,
		"y nadie lo encuentra");
	vida = m.entities[soldado].hp;
	ee_ski_dana(&m, soldado, 1000.0f);
	espera(casi(m.entities[soldado].hp, vida), "ni le hace nada");
	(void)nuevo(&m, EE_SK_HOUSE_ID, 0, 50.0f, 53.0f);
	m.estorbos_cambio = 1;
	pasa(&m, 15.0f);
	espera(ee_sk_aboard(&m.entities[soldado]), "sigue fuera");
	pasa(&m, 6.0f);
	espera(m.entities[soldado].alive && !ee_sk_aboard(&m.entities[soldado]) &&
		fabsf(m.entities[soldado].x - 50.0f) + fabsf(m.entities[soldado].y - 53.0f) > 0.5f,
		"vuelve a los veinte segundos, fuera de la casa nueva");
	m.entities[hades[0]].poder = 100.0f;
	espera(ee_sk_calamity_state(&m, hades[0], EE_CAL_SALTO, soldado, 0.0f, 0.0f) == EE_LANZA_BLANCO,
		"y tarda en poder saltar otra vez");
	pasa(&m, 46.0f);
	espera(ee_sk_calamity_state(&m, hades[0], EE_CAL_SALTO, soldado, 0.0f, 0.0f) != EE_LANZA_BLANCO,
		"hasta que descansa");
	transporte = nuevo(&m, EE_SK_APOLO_ID, 1, 55.0f, 50.0f);
	m.entities[transporte].dentro = 1;
	m.entities[hades[0]].poder = 100.0f;
	espera(ee_sk_calamity_state(&m, hades[0], EE_CAL_SALTO, transporte, 0.0f, 0.0f) == EE_LANZA_BLANCO,
		"a quien lleva a otros, no");
	m.entities[transporte].dentro = 0;
	m.entities[transporte].alive = 0;
	/* el teletransporte */
	vida = m.entities[hades[0]].hp;
	m.entities[hades[0]].poder = m.entities[hades[1]].poder = 60.0f;
	espera(ee_sk_order_calamity(&m, 0, hades, 2, EE_CAL_TELETRANSPORTE, -1, 80.0f, 70.0f) == EE_LANZA_OK,
		"viajan");
	pasa(&m, 0.2f);
	for (k = 0; k < 2; k++)
		espera(fabsf(m.entities[hades[k]].x - 80.0f) < 2.0f && fabsf(m.entities[hades[k]].y - 70.0f) < 2.0f,
			"los dos llegan");
	espera(casi(m.entities[hades[0]].hp, vida * 0.5f), "con la mitad de la vida");
	espera(m.entities[hades[0]].x != m.entities[hades[1]].x ||
		m.entities[hades[0]].y != m.entities[hades[1]].y, "y no encima uno de otro");
	espera(ee_sk_calamity_state(&m, hades[0], EE_CAL_TELETRANSPORTE, -1, 1.0e6f, 5.0f) != EE_LANZA_OK,
		"fuera del mapa, no");
	/* el virus */
	otro = nuevo(&m, EE_SK_HADES_ID, 1, 82.0f, 74.0f);
	vecino = nuevo(&m, EE_SK_POSEIDON_ID, 1, 82.6f, 74.0f);
	avion = nuevo(&m, EE_SK_CITIZEN_ID, 1, 82.0f, 74.6f);
	m.entities[vecino].poder = 0.0f;
	vida = m.entities[otro].hp;
	espera(usa(&m, hades[0], EE_CAL_VIRUS, otro, 0.0f, 0.0f), "suelta el virus");
	espera(ee_sk_ills(&m, otro) == 1u << EE_CAL_VIRUS, "enferma");
	pasa(&m, 30.0f);
	espera(!m.entities[otro].alive || m.entities[otro].hp <= vida - 500.0f, "60 puntos cada 3 segundos");
	pasa(&m, 30.0f);
	espera(ee_sk_ills(&m, vecino) || m.entities[vecino].hp < m.entities[vecino].max_hp || !m.entities[vecino].alive,
		"y se contagia al robot de al lado");
	espera(!(ee_sk_ills(&m, avion) & 1u << EE_CAL_VIRUS), "pero no a la gente");
	/* de los datos, doce veces; el Poseidon, a medio ritmo */
	espera(ee_economy_multiplier(&d->eco, ee_economy_get(&d->eco, EE_SK_TEMPESTAD_ID),
		ee_economy_get(&d->eco, 151)) > 10.0f && casi(ee_sk_attack_factor(&d->eco,
		ee_economy_get(&d->eco, EE_SK_TEMPESTAD_ID), ee_economy_get(&d->eco, 151)),
		EE_SK_TEMPESTAD_VECES), "la Tempestad no pasa de tres veces");
	otro = nuevo(&m, EE_SK_POSEIDON_ID, 0, 20.0f, 20.0f);
	m.entities[otro].poder = 0.0f;
	pasa(&m, 10.0f);
	espera(fabsf(m.entities[otro].poder - 20.0f) < 0.5f, "el Poseidon tarda 50 s en recargarse");
	for (k = 0; k < (int)m.n_entities; k++) {
		anota_f(m.entities[k].hp);
		anota_f(m.entities[k].x);
	}
	ee_sk_free(&m);
}

static void robots_tempestad(const datos *d)
{
	ee_sk_match m;
	int tempestad, tanque, civil, casa, vuela, k;
	float vida, vida_casa;

	nueva_partida(d, &m, 2, NULL, 13);
	m.ia_parada = 1;
	tempestad = nuevo(&m, EE_SK_TEMPESTAD_ID, 0, 50.0f, 50.0f);
	tanque = nuevo(&m, EE_SK_TEMPESTAD_ID, 1, 50.0f, 55.0f);
	civil = nuevo(&m, EE_SK_HADES_ID, 1, 51.0f, 55.0f);
	casa = nuevo(&m, EE_SK_HOUSE_ID, 1, 48.0f, 55.0f);
	vida = m.entities[tanque].hp;
	vida_casa = m.entities[casa].hp;
	m.entities[tempestad].poder = 100.0f;
	(void)ee_sk_order_calamity(&m, 0, &tempestad, 1, EE_CAL_RESONADOR, -1, 50.0f, 55.0f);
	pasa(&m, 0.1f);
	espera(m.entities[tanque].alive && vida - m.entities[tanque].hp >= 0.45f * vida &&
		vida - m.entities[tanque].hp <= 0.55f * vida,
		"el resonador devuelve su ataque a quien pega fuerte, hasta media vida");
	espera(m.entities[civil].hp > m.entities[civil].max_hp - 60.0f, "y casi nada a quien no pega");
	espera(m.entities[casa].hp > vida_casa - 200.0f, "ni a los edificios");
	/* la tormenta */
	vuela = nuevo(&m, 72, 1, 60.0f, 60.0f);
	m.entities[tempestad].poder = 100.0f;
	espera(ee_sk_order_calamity(&m, 0, &tempestad, 1, EE_CAL_TORMENTA, -1, 53.0f, 53.0f) == EE_LANZA_OK,
		"levanta una tormenta");
	pasa(&m, 0.2f);
	espera(ee_sk_calamities(&m)->n_activas == 1, "ahi esta");
	espera(ee_sk_move_calamity(&m, 0, ee_sk_calamities(&m)->activa[0].numero, 60.0f, 60.0f) == 0 &&
		ee_sk_move_calamity(&m, 1, ee_sk_calamities(&m)->activa[0].numero, 10.0f, 10.0f) != 0,
		"que mueve su dueno y nadie mas");
	vida = m.entities[vuela].hp;
	for (k = 0; k < 400 && m.entities[vuela].alive; k++) {
		m.entities[vuela].x = 58.0f;
		m.entities[vuela].y = 58.0f;
		m.entities[vuela].altura = 3.0f;
		pasa(&m, 0.1f);
	}
	espera(!m.entities[vuela].alive || m.entities[vuela].hp < vida, "dana a lo que vuela");
	espera(!m.entities[civil].alive || m.entities[civil].hp > m.entities[civil].max_hp * 0.2f,
		"y no a lo de abajo");
	pasa(&m, 85.0f);
	espera(ee_sk_calamities(&m)->n_activas == 0, "y pasa");
	for (k = 0; k < (int)m.n_entities; k++)
		anota_f(m.entities[k].hp);
	ee_sk_free(&m);
}

static void robots_poseidon(const datos *d)
{
	ee_sk_match m;
	int poseidon, robot, civil, suyo, k;

	nueva_partida(d, &m, 2, NULL, 13);
	m.ia_parada = 1;
	poseidon = nuevo(&m, EE_SK_POSEIDON_ID, 0, 50.0f, 50.0f);
	robot = nuevo(&m, EE_SK_HADES_ID, 1, 50.0f, 54.0f);
	civil = nuevo(&m, EE_SK_CITIZEN_ID, 1, 53.0f, 50.0f);
	m.entities[poseidon].poder = 100.0f;
	espera(ee_sk_convert_state(&m, poseidon, robot) == EE_CONV_SE_PUEDE &&
		ee_sk_convert_state(&m, poseidon, civil) == EE_CONV_INMUNE, "asimila robots y nada mas");
	ee_sk_order_attack(&m, 0, &poseidon, 1, robot);
	espera(m.entities[poseidon].state == EE_SK_CONVERT, "con la orden de atacar");
	pasa(&m, 12.0f);
	espera(m.entities[robot].team == 0 && m.entities[civil].team == 1, "y se lo queda");
	m.entities[civil].alive = 0;
	/* el camuflaje */
	ee_sk_set_fog(&m, EE_SK_MAPA_VISIBLE);
	suyo = nuevo(&m, EE_SK_CITIZEN_ID, 0, 47.0f, 50.0f);
	pasa(&m, 1.0f);
	espera(!ee_sk_can_see(&m, 1, &m.entities[suyo]) && ee_sk_can_see(&m, 1, &m.entities[poseidon]),
		"oculta a los suyos y no a el");
	civil = nuevo(&m, EE_SK_POSEIDON_ID, 1, 47.0f, 48.5f);
	pasa(&m, 1.0f);
	espera(ee_sk_can_see(&m, 1, &m.entities[suyo]), "de cerca se les ve");
	m.entities[civil].alive = 0;
	m.entities[poseidon].alive = 0;
	pasa(&m, 2.0f);
	espera(ee_sk_can_see(&m, 1, &m.entities[suyo]), "y sin Poseidon tambien");
	for (k = 0; k < (int)m.n_entities; k++)
		anota_f(m.entities[k].hp);
	ee_sk_free(&m);
}

static void robots_furia(const datos *d)
{
	ee_sk_match m;
	int furia[3], otro, amigo, casa, k;
	float vida;

	nueva_partida(d, &m, 2, NULL, 13);
	m.ia_parada = 1;
	furia[0] = nuevo(&m, EE_SK_FURIA_ID, 0, 50.0f, 50.0f);
	otro = nuevo(&m, EE_SK_POSEIDON_ID, 1, 51.0f, 50.0f);
	amigo = nuevo(&m, EE_SK_CITIZEN_ID, 0, 49.5f, 50.0f);
	casa = nuevo(&m, EE_SK_HOUSE_ID, 1, 50.0f, 52.5f);
	vida = m.entities[otro].hp;
	espera(ee_sk_order_blow_up(&m, 0, &otro, 1) == 0 && ee_sk_order_blow_up(&m, 1, furia, 1) == 0,
		"solo estallan las Furias propias");
	espera(ee_sk_order_blow_up(&m, 0, furia, 1) == 1 && !m.entities[furia[0]].alive, "estalla");
	espera(m.entities[otro].hp < vida && m.entities[casa].hp < m.entities[casa].max_hp &&
		casi(m.entities[amigo].hp, m.entities[amigo].max_hp), "dana a los enemigos y no a los suyos");
	espera(m.n_estallidos == 1, "y se ve");
	/* al morir, y en cadena */
	furia[0] = nuevo(&m, EE_SK_FURIA_ID, 0, 70.0f, 50.0f);
	furia[1] = nuevo(&m, EE_SK_FURIA_ID, 1, 71.0f, 50.0f);
	furia[2] = nuevo(&m, EE_SK_FURIA_ID, 0, 72.0f, 50.0f);
	for (k = 0; k < 3; k++)
		m.entities[furia[k]].hp = 1.0f;
	ee_ski_dana(&m, furia[0], 50.0f);
	espera(!m.entities[furia[0]].alive, "cae una");
	pasa(&m, 0.1f);
	espera(!m.entities[furia[1]].alive && !m.entities[furia[2]].alive && m.n_estallidos == 4,
		"y se lleva a las de al lado");
	for (k = 0; k < (int)m.n_entities; k++)
		anota_f(m.entities[k].hp);
	ee_sk_free(&m);
}

/* Se entrenan con religion y no sin ella; y el rival los usa. */
static void robots_rival(const datos *d)
{
	static const uint32_t apoyo[3] = { EE_SK_APOLO_ID, EE_SK_HADES_ID, EE_SK_POSEIDON_ID };
	uint32_t ids[EE_SK_ROSTER_MAX];
	ee_sk_match m;
	int hay[3] = { 0 }, vistos[3] = { 0 }, k, e;
	size_t n, i;

	ee_sk_init(&m, &d->eco, TPARTIDA, TPARTIDA, 1.0f);
	ee_sk_set_techtree(&m, &d->arbol);
	n = ee_sk_roster(&m, ids, EE_SK_ROSTER_MAX);
	for (i = 0; i < n; i++)
		hay[0] |= ids[i] == EE_SK_HADES_ID || ids[i] == EE_SK_POSEIDON_ID;
	espera(!hay[0], "sin religion no hay Hades ni Poseidon");
	ee_sk_free(&m);
	ee_sk_init(&m, &d->eco, TPARTIDA, TPARTIDA, 1000.0f);
	(void)ee_sk_set_religion(&m, &d->rel);
	ee_sk_set_techtree(&m, &d->arbol);
	(void)ee_sk_set_players(&m, 2, NULL, 5);
	m.epoch[0] = m.epoch[1] = 13;
	n = ee_sk_roster(&m, ids, EE_SK_ROSTER_MAX);
	for (hay[0] = 0, i = 0; i < n; i++)
		for (k = 0; k < 3; k++)
			hay[k] |= ids[i] == apoyo[k];
	espera(hay[0] && hay[1] && hay[2], "con ella, si");
	for (k = 0; k < 2; k++)
		ee_sk_start_team(&m, k);
	ee_sk_reset(&m);
	m.ia[0].automatico = 1;
	/* con ejercito y donde hacerlo: lo que se mira es que hacen con el */
	for (e = 0; e < 2; e++) {
		(void)nuevo(&m, LABORATORIO_ID, e, e ? 80.0f : 20.0f, 30.0f);
		(void)nuevo(&m, LABORATORIO_ID, e, e ? 80.0f : 20.0f, 70.0f);
		for (k = 0; k < 10; k++) {
			(void)nuevo(&m, EE_SK_CITIZEN_ID, e, (e ? 85.0f : 5.0f) + (float)k, 40.0f);
			(void)nuevo(&m, EE_SK_TEMPESTAD_ID, e, (e ? 85.0f : 5.0f) + (float)k, 60.0f);
		}
	}
	for (k = 0; k < 7200 && !m.result; k++) {
		for (e = 0; e < 2 && k % 10 == 0; e++) {
			/* que ninguno gane pronto */
			m.entities[m.capital[e]].hp = m.entities[m.capital[e]].max_hp;
			for (i = EE_RESOURCE_FOOD; i <= EE_RESOURCE_IRON; i++)
				m.stock[e][i] += 20.0f;
		}
		ee_sk_update(&m, 0.1f);
		for (i = 0; k % 100 == 0 && i < m.n_entities; i++)
			for (e = 0; e < 3; e++)
				vistos[e] |= m.entities[i].alive && m.entities[i].type_id == apoyo[e];
	}
	printf("rival con robots: minuto %.0f, resultado %d, Apolo %d, Hades %d, Poseidon %d, "
		"%u habilidades\n", (double)m.time / 60.0, m.result, vistos[0], vistos[1], vistos[2],
		(unsigned)ee_sk_calamities(&m)->numero);
	espera(vistos[0] + vistos[1] + vistos[2] >= 2, "el rival los entrena");
	espera(ee_sk_calamities(&m)->numero > 0, "y usa lo que saben hacer");
	for (i = 0; i < m.n_entities; i++)
		anota_f(m.entities[i].hp);
	ee_sk_free(&m);
}

int main(int argc, char **argv)
{
	ee_ssa ssa;
	datos d;

	if (argc < 2 || argc > 3 || (argc == 3 && strcmp(argv[2], "tablas") != 0 && strcmp(argv[2], "partida") != 0 &&
		strcmp(argv[2], "robots") != 0)) {
		fprintf(stderr, "uso: ee-religion DATA.ssa [partida | robots | tablas]\n");
		return 2;
	}
	memset(&d, 0, sizeof d);
	if (ee_ssa_open(&ssa, argv[1]) != 0)
		ee_fatal("no se pudo abrir '%s'", argv[1]);
	if (ee_economy_load(&ssa, &d.eco) != 0 || ee_techtree_load(&ssa, &d.arbol) != 0 ||
		ee_religion_load(&ssa, &d.eco, &d.arbol, &d.rel) != 0)
		ee_fatal("faltan los datos de la religion en '%s'", argv[1]);
	d.n_sabe = (size_t)ee_techtree_max_id(&d.arbol) + 1;
	d.sabe = (unsigned char *)ee_calloc(d.n_sabe, 1);
	if (argc == 3 && !strcmp(argv[2], "partida")) {
		partida_sin_religion(&d);
		partida_templo(&d);
		partida_conversion(&d);
		partida_edificios(&d);
		partida_calamidades(&d);
		partida_profetas(&d);
		partida_rival(&d);
		printf("religion en la partida: %d comprobaciones, %d fallos, huella %08x\n", pruebas, fallos,
			(unsigned)huella);
	} else if (argc == 3 && !strcmp(argv[2], "robots")) {
		robots_quien(&d);
		robots_apolo(&d);
		robots_hades(&d);
		robots_tempestad(&d);
		robots_poseidon(&d);
		robots_furia(&d);
		robots_rival(&d);
		printf("robots en la partida: %d comprobaciones, %d fallos, huella %08x\n", pruebas, fallos,
			(unsigned)huella);
	} else if (argc == 3) {
		(void)ee_graphics_load(&ssa, &d.graf);
		tablas(&d);
		ee_graphics_free(&d.graf);
	} else {
		prueba_crecimiento(&d);
		prueba_zonas();
		prueba_quien(&d);
		prueba_predica(&d);
		prueba_a_quien(&d);
		prueba_lanzar(&d);
		prueba_terremoto(&d);
		prueba_huracan(&d);
		prueba_peste(&d);
		prueba_malaria(&d);
		prueba_volcan(&d);
		prueba_fuego(&d);
		prueba_repetible(&d);
		prueba_multitud(&d);
		prueba_profeta();
		printf("religion: %d comprobaciones, %d fallos, huella %08x\n", pruebas, fallos,
			(unsigned)huella);
	}
	free(d.sabe);
	ee_religion_free(&d.rel);
	ee_techtree_free(&d.arbol);
	ee_economy_free(&d.eco);
	ee_ssa_close(&ssa);
	return fallos ? 1 : 0;
}
