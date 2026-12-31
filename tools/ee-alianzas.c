/* SPDX-License-Identifier: GPL-3.0-only */
/* Comprueba lo que hace falta para jugar con mas de dos, sin ventana: alianzas,
 * victoria, envios, comercio entre aliados, colores, puntos de salida y tipos de jugador
 * automatico; y la diplomacia, en una partida corta. */
#include "ee/alianzas.h"
#include "ee/caracter-ia.h"
#include "ee/colores.h"
#include "ee/economy.h"
#include "ee/ee.h"
#include "ee/plan-ia.h"
#include "ee/salidas.h"
#include "ee/skirmish.h"
#include "ee/ssa.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

/* Azar propio, igual en los dos anchos. */
static uint32_t azar_estado;

static int azar(int n)
{
	azar_estado = azar_estado * 1664525u + 1013904223u;
	return (int)((azar_estado >> 16) % (uint32_t)n);
}

static void pasa(ee_alianzas *a, float segundos)
{
	for (; segundos > 0.0f; segundos -= 0.1f)
		(void)ee_alianzas_paso(a, 0.1f);
}

/* ---- relaciones ---- */

static void prueba_relaciones(void)
{
	static const int bandos[4] = { 1, 1, 2, 2 };
	ee_alianzas a;
	unsigned antes;

	ee_alianzas_init(&a, 4);
	espera(ee_alianzas_enemigos(&a, 0, 1) && !ee_alianzas_aliados(&a, 0, 1) &&
		ee_alianzas_aliados(&a, 2, 2) && !ee_alianzas_enemigos(&a, 2, 2),
		"al empezar, todos contra todos");
	espera(!ee_alianzas_enemigos(&a, 0, 9) && !ee_alianzas_enemigos(&a, 0, -1) &&
		!ee_alianzas_aliados(&a, -1, 0) && !ee_alianzas_cruza(&a, 16, 0) &&
		!ee_alianzas_aliados(&a, 0, 9), "los sitios vacios y lo que no es de nadie no cuentan");

	espera(ee_alianzas_propone(&a, 0, 1, EE_REL_ALIADO) == EE_ALI_OK &&
		ee_alianzas_enemigos(&a, 0, 1), "proponer no cambia nada");
	espera(ee_alianzas_propone(&a, 0, 1, EE_REL_ALIADO) == EE_ALI_YA, "ni se puede repetir");
	espera(ee_alianzas_acepta(&a, 2, 0) == EE_ALI_SIN_PROPUESTA, "no acepta otro");
	espera(ee_alianzas_acepta(&a, 1, 0) == EE_ALI_OK && ee_alianzas_aliados(&a, 0, 1) &&
		ee_alianzas_aliados(&a, 1, 0) && ee_alianzas_cruza(&a, 1, 0), "aceptada, son aliados los dos");
	espera(ee_alianzas_enemigos(&a, 1, 2) && ee_alianzas_enemigos(&a, 0, 2),
		"y no cambia nada con los demas");
	espera(ee_alianzas_propone(&a, 0, 1, EE_REL_NEUTRAL) == EE_ALI_YA, "de aliado no se baja asi");

	/* A y C aliados de B, enemigos entre si */
	ee_alianzas_pon(&a, 1, 2, EE_REL_ALIADO);
	espera(ee_alianzas_aliados(&a, 1, 0) && ee_alianzas_aliados(&a, 1, 2) &&
		ee_alianzas_enemigos(&a, 0, 2), "el aliado de mi enemigo puede ser mi aliado");

	espera(ee_alianzas_propone(&a, 0, 3, EE_REL_ALIADO) == EE_ALI_OK &&
		ee_alianzas_rechaza(&a, 3, 0) == EE_ALI_OK &&
		ee_alianzas_propone(&a, 0, 3, EE_REL_ALIADO) == EE_ALI_ESPERA, "tras un no hay que esperar");
	espera(ee_alianzas_propone(&a, 3, 0, EE_REL_ALIADO) == EE_ALI_OK, "el otro si puede");
	pasa(&a, EE_ALIANZAS_CADUCA + 1.0f);
	espera(ee_alianzas_acepta(&a, 0, 3) == EE_ALI_SIN_PROPUESTA, "las propuestas caducan");
	espera(ee_alianzas_propone(&a, 0, 3, EE_REL_ALIADO) == EE_ALI_OK &&
		ee_alianzas_propone(&a, 3, 0, EE_REL_ALIADO) == EE_ALI_OK && ee_alianzas_aliados(&a, 0, 3),
		"dos propuestas iguales cruzadas son un acuerdo");

	/* romper */
	espera(ee_alianzas_rompe(&a, 0, 1) == EE_ALI_OK && !ee_alianzas_aliados(&a, 0, 1) &&
		!ee_alianzas_enemigos(&a, 0, 1) && !ee_alianzas_enemigos(&a, 1, 0),
		"al romper dejan de ser aliados, pero aun no se atacan");
	espera(ee_alianzas_cruza(&a, 0, 1) && ee_alianzas_cruza(&a, 1, 0),
		"y pueden sacar a su gente por las puertas");
	espera(ee_alianzas_rompe(&a, 1, 0) == EE_ALI_YA, "no se acorta rompiendo otra vez");
	pasa(&a, EE_ALIANZAS_TREGUA - 1.0f);
	espera(!ee_alianzas_enemigos(&a, 0, 1) && ee_alianzas_espera(&a, 0, 1) > 0.0f, "un segundo antes, no");
	pasa(&a, 2.0f);
	espera(ee_alianzas_enemigos(&a, 0, 1) && ee_alianzas_enemigos(&a, 1, 0) &&
		!ee_alianzas_cruza(&a, 0, 1) && ee_alianzas_espera(&a, 0, 1) <= 0.0f, "despues, enemigos");
	espera(a.rotas[0] == 1 && a.rotas[1] == 0, "se recuerda quien rompio");
	espera(ee_alianzas_rompe(&a, 0, 1) == EE_ALI_YA, "con un enemigo no hay nada que romper");

	/* reconciliarse durante la espera y paz */
	(void)ee_alianzas_rompe(&a, 3, 0);
	(void)ee_alianzas_propone(&a, 0, 3, EE_REL_ALIADO);
	espera(ee_alianzas_acepta(&a, 3, 0) == EE_ALI_OK, "se pueden arrepentir");
	pasa(&a, EE_ALIANZAS_TREGUA * 2.0f);
	espera(ee_alianzas_aliados(&a, 0, 3), "y entonces no hay guerra");
	espera(ee_alianzas_propone(&a, 0, 1, EE_REL_NEUTRAL) == EE_ALI_OK &&
		ee_alianzas_acepta(&a, 1, 0) == EE_ALI_OK && !ee_alianzas_enemigos(&a, 0, 1) &&
		!ee_alianzas_aliados(&a, 0, 1) && !ee_alianzas_cruza(&a, 0, 1), "las paces los dejan neutrales");
	espera(ee_alianzas_rompe(&a, 1, 0) == EE_ALI_OK && !ee_alianzas_enemigos(&a, 0, 1) &&
		!ee_alianzas_cruza(&a, 0, 1), "a un neutral tambien se le avisa");
	pasa(&a, EE_ALIANZAS_DECLARACION + 0.5f);
	espera(ee_alianzas_enemigos(&a, 0, 1) && a.rotas[1] == 0, "la espera es mas corta y no es traicion");

	/* avisos */
	antes = a.n_avisos;
	(void)ee_alianzas_rompe(&a, 0, 3);
	espera(a.n_avisos == antes + 1 && a.avisos[antes % EE_ALIANZAS_AVISOS].que == EE_AVISO_ROMPE &&
		a.avisos[antes % EE_ALIANZAS_AVISOS].de == 0 && a.avisos[antes % EE_ALIANZAS_AVISOS].a == 3,
		"romper deja un aviso");

	ee_alianzas_init(&a, 4);
	ee_alianzas_bandos(&a, bandos, 4);
	a.fijas = 1;
	espera(ee_alianzas_aliados(&a, 0, 1) && ee_alianzas_aliados(&a, 2, 3) &&
		ee_alianzas_enemigos(&a, 1, 2) && ee_alianzas_propone(&a, 0, 2, EE_REL_ALIADO) == EE_ALI_FIJAS &&
		ee_alianzas_rompe(&a, 0, 1) == EE_ALI_FIJAS, "con bandos fijos no se negocia");
}

/* ---- quien gana ---- */

static void prueba_fin(void)
{
	static const int bandos[5] = { 1, 1, 2, 2, 0 };
	ee_alianzas a;
	unsigned g;

	ee_alianzas_init(&a, 2);
	espera(ee_alianzas_fin(&a, &g) == EE_FIN_EN_CURSO && g == 0, "dos enemigos: sigue");
	ee_alianzas_elimina(&a, 2u);
	espera(ee_alianzas_fin(&a, &g) == EE_FIN_VICTORIA && g == 1u, "gana el que queda");
	ee_alianzas_init(&a, 2);
	ee_alianzas_elimina(&a, 3u);
	espera(ee_alianzas_fin(&a, &g) == EE_FIN_EMPATE && g == 0, "caen a la vez: empate");

	ee_alianzas_init(&a, 5);
	ee_alianzas_bandos(&a, bandos, 5);
	ee_alianzas_elimina(&a, 1u << 0);
	espera(ee_alianzas_fin(&a, &g) == EE_FIN_EN_CURSO, "eliminado con un aliado vivo: sigue");
	espera(ee_alianzas_enemigos(&a, 2, 0) && ee_alianzas_enemigos(&a, 0, 2),
		"lo que dejo un eliminado se puede derribar");
	espera(ee_alianzas_propone(&a, 0, 2, EE_REL_ALIADO) == EE_ALI_JUGADOR, "pero ya no negocia");
	ee_alianzas_elimina(&a, 1u << 2 | 1u << 3);
	espera(ee_alianzas_fin(&a, &g) == EE_FIN_EN_CURSO, "queda el que va por libre");
	ee_alianzas_elimina(&a, 1u << 4);
	espera(ee_alianzas_fin(&a, &g) == EE_FIN_VICTORIA && g == 3u, "gana la alianza, tambien el eliminado");

	ee_alianzas_init(&a, 4);
	ee_alianzas_bandos(&a, bandos, 4);
	ee_alianzas_elimina(&a, 0xfu);
	espera(ee_alianzas_fin(&a, &g) == EE_FIN_EMPATE, "dos bandos que caen en el mismo paso: empate");
	ee_alianzas_init(&a, 4);
	ee_alianzas_bandos(&a, bandos, 4);
	ee_alianzas_elimina(&a, 0xeu);
	espera(ee_alianzas_fin(&a, &g) == EE_FIN_VICTORIA && g == 3u, "sobrevive uno solo de todos");

	ee_alianzas_init(&a, 3);
	ee_alianzas_ocupa(&a, 2, 0);
	ee_alianzas_elimina(&a, 1u << 1);
	espera(ee_alianzas_fin(&a, &g) == EE_FIN_VICTORIA && g == 1u, "un sitio vacio ni gana ni estorba");
	ee_alianzas_init(&a, 3);
	ee_alianzas_pon(&a, 0, 1, EE_REL_ALIADO);
	ee_alianzas_pon(&a, 1, 2, EE_REL_ALIADO);
	espera(ee_alianzas_fin(&a, &g) == EE_FIN_EN_CURSO, "dos aliados de un tercero que se pelean: sigue");
	ee_alianzas_pon(&a, 0, 2, EE_REL_NEUTRAL);
	espera(ee_alianzas_fin(&a, &g) == EE_FIN_EN_CURSO, "neutrales no basta");
}

/* ---- envios ---- */

static void prueba_envios(void)
{
	ee_alianzas a;
	float r[3][EE_ALIANZAS_RECURSOS] = { { 0 } }, nan_ = 0.0f;
	double antes, despues;
	int k, j, bien = 1, hechos = 0;

	ee_alianzas_init(&a, 3);
	ee_alianzas_pon(&a, 0, 1, EE_REL_ALIADO);
	r[0][3] = 500.0f;
	espera(ee_alianzas_envia(&a, 0, 1, 3, 200, 0, r[0], r[1]) == EE_ALI_OK && casi(r[0][3], 300.0f) &&
		casi(r[1][3], 200.0f), "un envio");
	espera(ee_alianzas_envia(&a, 0, 1, 3, 301, 0, r[0], r[1]) == EE_ALI_CANTIDAD &&
		ee_alianzas_envia(&a, 0, 1, 3, 0, 0, r[0], r[1]) == EE_ALI_CANTIDAD &&
		ee_alianzas_envia(&a, 0, 1, 3, -50, 0, r[0], r[1]) == EE_ALI_CANTIDAD &&
		ee_alianzas_envia(&a, 0, 1, 7, 1, 0, r[0], r[1]) == EE_ALI_CANTIDAD &&
		casi(r[0][3], 300.0f) && casi(r[1][3], 200.0f), "ni de mas, ni nada, ni al reves");
	/* a un enemigo tambien, y la comision la paga quien manda, redondeada hacia arriba */
	espera(ee_alianzas_envia(&a, 0, 2, 3, 100, 50, r[0], r[2]) == EE_ALI_OK && casi(r[0][3], 150.0f) &&
		casi(r[2][3], 100.0f), "a un enemigo, con comision");
	espera(ee_alianzas_envia(&a, 0, 2, 3, 101, 50, r[0], r[2]) == EE_ALI_CANTIDAD &&
		ee_alianzas_envio_maximo(150.0f, 50) == 100 && ee_alianzas_coste_envio(1, 25) == 2 &&
		ee_alianzas_coste_envio(100, 25) == 125 && ee_alianzas_envio_maximo(0.9f, 0) == 0,
		"tiene que llegar para la comision");
	{
		int k_, c_, bien_ = 1;

		for (c_ = 0; c_ <= 50; c_ += 25)
			for (k_ = 1; k_ < 5000; k_++) {
				int tope_ = ee_alianzas_envio_maximo((float)k_, c_);

				bien_ &= ee_alianzas_coste_envio(tope_, c_) <= k_ &&
					ee_alianzas_coste_envio(tope_ + 1, c_) > k_;
			}
		espera(bien_, "lo maximo que se puede mandar es justo lo que da la reserva");
	}
	r[0][3] = 300.0f;
	espera(
		ee_alianzas_envia(&a, 0, 0, 3, 1, 0, r[0], r[0]) == EE_ALI_JUGADOR, "a uno mismo, no");
	nan_ = nan_ / nan_;
	r[0][4] = nan_;
	espera(ee_alianzas_envia(&a, 0, 1, 4, 1, 0, r[0], r[1]) == EE_ALI_CANTIDAD, "lo que no es un numero no pasa");
	(void)ee_alianzas_rompe(&a, 0, 1);
	espera(ee_alianzas_envia(&a, 0, 1, 3, 1, 0, r[0], r[1]) == EE_ALI_OK, "rota la alianza, tambien");

	/* veinte mil envios al azar entre tres aliados, con reservas con decimales y de tamanos
	 * muy distintos: la suma nunca sube y casi no baja */
	ee_alianzas_init(&a, 3);
	for (j = 0; j < 3; j++)
		for (k = 0; k < j; k++)
			ee_alianzas_pon(&a, j, k, EE_REL_ALIADO);
	azar_estado = 12345u;
	r[0][3] = 0.1f;
	r[1][3] = 12345.678f;
	r[2][3] = 9876543.0f;
	antes = despues = (double)r[0][3] + (double)r[1][3] + (double)r[2][3];
	for (k = 0; k < 20000; k++) {
		int de = azar(3), para = azar(3), tope = azar(3) ? 1000 : 3000000;
		double ahora;

		hechos += ee_alianzas_envia(&a, de, para, 3, 1 + azar(tope), 0, r[de], r[para]) == EE_ALI_OK;
		ahora = (double)r[0][3] + (double)r[1][3] + (double)r[2][3];
		bien &= ahora <= despues && r[0][3] >= 0.0f && r[1][3] >= 0.0f && r[2][3] >= 0.0f;
		despues = ahora;
	}
	printf("envios: %d hechos; de %.3f quedan %.3f\n", hechos, antes, despues);
	espera(bien && hechos > 5000, "ninguna secuencia de envios crea recursos");
	espera(antes - despues < 0.001 * antes, "y lo que se pierde por redondear es menos de uno por mil");
}

/* ---- comercio ---- */

static void prueba_comercio(void)
{
	ee_alianzas a;
	float propio, aliado, socio;

	ee_alianzas_init(&a, 3);
	ee_alianzas_pon(&a, 0, 1, EE_REL_ALIADO);
	propio = ee_alianzas_comercio(&a, 0, 0);
	aliado = ee_alianzas_comercio(&a, 0, 1);
	socio = ee_alianzas_comercio_socio(&a, 0, 1);
	printf("comercio: propio %.2f, con un aliado %.2f, y %.2f para el\n", propio, aliado, socio);
	espera(casi(propio, 1.0f) && casi(aliado, 1.5f) && casi(socio, 0.25f), "multiplicadores");
	espera(casi(ee_alianzas_comercio_socio(&a, 0, 0), 0.0f), "con uno mismo no hay parte del socio");
	espera(!ee_alianzas_comercia(&a, 0, 2) && casi(ee_alianzas_comercio(&a, 0, 2), 0.0f) &&
		casi(ee_alianzas_comercio_socio(&a, 0, 2), 0.0f), "con un enemigo no se comercia");
	(void)ee_alianzas_rompe(&a, 1, 0);
	espera(!ee_alianzas_comercia(&a, 0, 1), "al romper se corta, tambien durante la espera");
	ee_alianzas_pon(&a, 0, 1, EE_REL_ALIADO);
	ee_alianzas_elimina(&a, 1u << 1);
	espera(!ee_alianzas_comercia(&a, 0, 1), "ni en el puerto de un eliminado");
}

/* ---- respuesta de los automaticos ---- */

static void prueba_respuestas(void)
{
	static const ee_alianzas_trato facil = { 60, 0 }, normal = { 30, 0 }, nunca = { 0, 0 },
		falso = { 20, 1 };
	int fuerza[EE_ALIANZAS_MAX] = { 100, 100, 100, 100 };
	ee_alianzas a;
	int k;

	ee_alianzas_init(&a, 2);
	espera(ee_alianzas_responde(&a, &facil, 1, 0, EE_REL_ALIADO, fuerza) == EE_RESP_SIN_RIVAL &&
		ee_alianzas_responde(&a, &facil, 1, 0, EE_REL_NEUTRAL, fuerza) == EE_RESP_SIN_RIVAL,
		"con dos jugadores no hay paz que valga");
	ee_alianzas_init(&a, 4);
	espera(ee_alianzas_responde(&a, &facil, 1, 0, EE_REL_ALIADO, fuerza) == EE_RESP_SI, "el facil acepta");
	espera(ee_alianzas_responde(&a, &normal, 1, 0, EE_REL_ALIADO, fuerza) == EE_RESP_NO_INTERESA,
		"el normal, si va bien, no");
	fuerza[2] = 200;
	espera(ee_alianzas_responde(&a, &normal, 1, 0, EE_REL_ALIADO, fuerza) == EE_RESP_SI,
		"y si le ganan, si");
	espera(ee_alianzas_responde(&a, &nunca, 1, 0, EE_REL_ALIADO, fuerza) == EE_RESP_NO_INTERESA, "y el que nunca, nunca");
	fuerza[0] = 20;
	espera(ee_alianzas_responde(&a, &normal, 1, 0, EE_REL_ALIADO, fuerza) == EE_RESP_NO_INTERESA,
		"con quien no puede ayudar, no");
	fuerza[0] = 100;
	for (k = 0; k < 3; k++) {
		ee_alianzas_pon(&a, 0, 3, EE_REL_ALIADO);
		(void)ee_alianzas_rompe(&a, 0, 3);
	}
	espera(ee_alianzas_responde(&a, &facil, 1, 0, EE_REL_ALIADO, fuerza) == EE_RESP_TRAIDOR,
		"de quien ha roto tres, no se fia nadie");

	ee_alianzas_init(&a, 4);
	fuerza[3] = 150;
	espera(ee_alianzas_a_quien(&a, &facil, 1, fuerza) == 3, "propone al segundo, contra el primero");
	(void)ee_alianzas_propone(&a, 1, 3, EE_REL_ALIADO);
	espera(ee_alianzas_a_quien(&a, &facil, 1, fuerza) == -1, "una vez");
	ee_alianzas_elimina(&a, 1u << 0 | 1u << 3);
	espera(ee_alianzas_a_quien(&a, &facil, 1, fuerza) == -1, "si solo queda un rival, a nadie");

	ee_alianzas_init(&a, 3);
	ee_alianzas_pon(&a, 0, 1, EE_REL_ALIADO);
	fuerza[0] = 300;
	fuerza[1] = 100;
	fuerza[2] = 100;
	espera(ee_alianzas_a_quien_rompe(&a, &falso, 0, fuerza) == 1 &&
		ee_alianzas_a_quien_rompe(&a, &normal, 0, fuerza) == -1, "solo el falso traiciona al debil");
	fuerza[2] = 200;
	espera(ee_alianzas_a_quien_rompe(&a, &falso, 0, fuerza) == -1, "y no si aun hay quien le tosa");
	ee_alianzas_init(&a, 2);
	ee_alianzas_pon(&a, 0, 1, EE_REL_NEUTRAL);
	espera(ee_alianzas_a_quien_rompe(&a, &normal, 0, fuerza) == 1, "sin enemigos, declara la guerra al neutral");
}

/* Miles de jugadas al azar: las reglas que no se pueden romper nunca. */
static void prueba_azar(void)
{
	int vuelta, paso, j, k, bien = 1, sin_aviso = 1, victorias = 0, empates = 0;
	uint32_t huella = 2166136261u;

	azar_estado = 777u;
	for (vuelta = 0; vuelta < 200; vuelta++) {
		int n = 2 + azar(15);
		uint16_t antes[EE_ALIANZAS_MAX];
		ee_alianzas a;

		ee_alianzas_init(&a, n);
		for (paso = 0; paso < 400; paso++) {
			unsigned ganan;
			int fin;

			memcpy(antes, a.aliados, sizeof antes);
			j = azar(n);
			k = azar(n);
			switch (azar(6)) {
			case 0: (void)ee_alianzas_propone(&a, j, k, azar(2) ? EE_REL_ALIADO : EE_REL_NEUTRAL); break;
			case 1: (void)ee_alianzas_acepta(&a, j, k); break;
			case 2: (void)ee_alianzas_rechaza(&a, j, k); break;
			case 3: (void)ee_alianzas_rompe(&a, j, k); break;
			case 4: (void)ee_alianzas_paso(&a, (float)azar(100) * 0.1f); break;
			default:
				if (!azar(10))
					ee_alianzas_elimina(&a, 1u << j | 1u << k);
				break;
			}
			for (j = 0; j < EE_ALIANZAS_MAX; j++) {
				bien &= ee_alianzas_aliados(&a, j, j) && !(a.enemigos[j] & a.aliados[j]);
				for (k = 0; k < EE_ALIANZAS_MAX; k++) {
					bien &= a.relacion[j][k] == a.relacion[k][j] && a.guerra[j][k] == a.guerra[k][j];
					if (k != j && (j >= n || k >= n))
						bien &= !ee_alianzas_enemigos(&a, j, k) && !ee_alianzas_aliados(&a, j, k);
					/* de aliado a enemigo no se pasa en un solo paso */
					if (antes[j] >> k & 1u)
						sin_aviso &= !ee_alianzas_enemigos(&a, j, k);
				}
			}
			fin = ee_alianzas_fin(&a, &ganan);
			bien &= (fin == EE_FIN_VICTORIA) == (ganan != 0);
			huella = (huella ^ (uint32_t)fin ^ ganan << 2 ^ (uint32_t)a.n_avisos << 18) * 16777619u;
			if (fin != EE_FIN_EN_CURSO) {
				victorias += fin == EE_FIN_VICTORIA;
				empates += fin == EE_FIN_EMPATE;
				break;
			}
		}
	}
	printf("azar: %d victorias, %d empates, huella %08lx\n", victorias, empates, (unsigned long)huella);
	espera(bien, "siempre simetrica y sin contar a los vacios");
	espera(sin_aviso, "nunca se pasa de aliado a enemigo sin espera");
}

/* ---- colores ---- */

static int mas_parecidos(const ee_colores *c, int *a, int *b)
{
	int j, k, menos = 100000;

	for (j = 0; j < EE_COLORES_JUGADORES; j++)
		for (k = 0; k < j; k++) {
			int d = ee_colores_distancia(c->color[j], c->color[k]);

			if (d < menos) {
				menos = d;
				*a = k;
				*b = j;
			}
		}
	return menos;
}

static void prueba_colores(ee_ssa *datos)
{
	static const float naranja[3] = { 1.0f, 0.6f, 0.06666667f };
	ee_colores juego, propia;
	int a = 0, b = 0, d, j, k, relaciones = 1;

	espera(ee_colores_carga(datos, &juego) == EE_COLORES_JUGADORES, "los 16 colores del juego");
	printf("colores del juego:");
	for (j = 0; j < EE_COLORES_JUGADORES; j++)
		printf(" %06lx", (unsigned long)juego.color[j]);
	d = mas_parecidos(&juego, &a, &b);
	printf("\n  los mas parecidos, %d y %d, a %d\n", a + 1, b + 1, d);
	espera(juego.color[0] == 0x0000ffu && juego.color[1] == 0xff0000u && juego.color[2] == 0xffff00u,
		"azul, rojo y amarillo");
	espera(d >= 100, "los del juego se distinguen");
	espera(ee_colores_busca(&juego, naranja) == 4, "un color del .scn encuentra su numero");
	espera(ee_colores_carga(NULL, &propia) == 0, "sin datos, la paleta propia");
	d = mas_parecidos(&propia, &a, &b);
	printf("  paleta propia: los mas parecidos, %d y %d, a %d\n", a + 1, b + 1, d);
	espera(d >= 130, "los propios se distinguen");
	for (j = 0; j < 4; j++)
		for (k = 0; k < j; k++)
			relaciones &= ee_colores_distancia(ee_colores_relacion(j, j == 3),
				ee_colores_relacion(k, 0)) >= 200;
	espera(relaciones, "los colores por relacion se distinguen");
	espera(ee_colores_distancia(0x123456u, 0x123456u) == 0 && ee_colores_distancia(0, 0xffffffu) > 700,
		"la distancia va de 0 a mas de 700");
}

/* ---- salidas ---- */

static void prueba_salidas(void)
{
	static const int dos_contra_dos[4] = { 1, 2, 1, 2 };
	float p[EE_SALIDAS_MAX][2], q[EE_SALIDAS_MAX][2];
	int n, j, k, dentro = 1, justas = 1, mueve = 0;
	unsigned giro;

	espera(ee_salidas(400.0f, 300.0f, NULL, 2, 5, p) == 0 && p[0][0] == 100.0f && p[0][1] == 150.0f &&
		p[1][0] == 300.0f && p[1][1] == 150.0f, "con dos, donde siempre");
	espera(ee_salidas(400.0f, 300.0f, NULL, 1, 0, p) != 0 && ee_salidas(400.0f, 300.0f, NULL, 17, 0, p) != 0 &&
		ee_salidas(0.0f, 300.0f, NULL, 4, 0, p) != 0, "ni uno, ni diecisiete, ni sin mapa");
	for (n = 3; n <= EE_SALIDAS_MAX; n++) {
		float cerca = 1.0e30f, lejos = 0.0f;

		for (giro = 0; giro < 64; giro++) {
			(void)ee_salidas(200.0f, 200.0f, NULL, n, giro, p);
			for (j = 0; j < n; j++) {
				float suyo = 1.0e30f;

				dentro &= p[j][0] >= 29.0f && p[j][0] <= 171.0f && p[j][1] >= 29.0f && p[j][1] <= 171.0f;
				for (k = 0; k < n; k++) {
					float dx = p[j][0] - p[k][0], dy = p[j][1] - p[k][1];

					if (k != j && dx * dx + dy * dy < suyo)
						suyo = dx * dx + dy * dy;
				}
				cerca = suyo < cerca ? suyo : cerca;
				lejos = suyo > lejos ? suyo : lejos;
			}
		}
		/* al vecino mas cercano: en las esquinas se ataja */
		justas &= cerca * 2.05f >= lejos;
	}
	espera(dentro, "todas dentro y lejos del borde");
	espera(justas, "nadie tiene al vecino a menos del 70 % de lo que otro");
	(void)ee_salidas(200.0f, 200.0f, dos_contra_dos, 4, 0, p);
	(void)ee_salidas(200.0f, 200.0f, dos_contra_dos, 4, 9, q);
	for (j = 0; j < 4; j++)
		mueve += p[j][0] != q[j][0] || p[j][1] != q[j][1];
	espera(mueve == 4, "la semilla los mueve");
	{
		float ax = p[0][0] - p[2][0], ay = p[0][1] - p[2][1];
		float bx = p[1][0] - p[3][0], by = p[1][1] - p[3][1];
		int juntos = 1;

		for (j = 0; j < 4; j += 2)
			for (k = 1; k < 4; k += 2) {
				float dx = p[j][0] - p[k][0], dy = p[j][1] - p[k][1];

				juntos &= dx * dx + dy * dy > ax * ax + ay * ay && dx * dx + dy * dy > bx * bx + by * by;
			}
		espera(juntos, "2 contra 2: el aliado, mas cerca que los rivales");
	}
	printf("salidas: caben %d en 80 x 80, %d en 120 x 120 y %d en 400 x 400\n",
		ee_salidas_caben(80.0f, 80.0f), ee_salidas_caben(120.0f, 120.0f), ee_salidas_caben(400.0f, 400.0f));
	espera(ee_salidas_caben(80.0f, 80.0f) >= 4 && ee_salidas_caben(400.0f, 400.0f) == 16,
		"en el mapa menor caben cuatro, y en uno grande, todos");
}

/* ---- tipos de jugador automatico ---- */

/* Un estado holgado en el que solo se puede levantar una clase de obra. */
static void estado_de_prueba(ee_plan_estado *e, int obra)
{
	int k;

	memset(e, 0, sizeof *e);
	for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++) {
		e->reservas[k] = 100000.0f;
		e->ritmo[k] = 1.0f;
		e->plazas[k] = 100;
	}
	for (k = 0; k < EE_PLAN_OBRAS; k++)
		e->obra[k].coste[EE_RESOURCE_WOOD] = 100.0f;
	e->obra[EE_PLAN_CUARTEL].tiene = 1;
	if (obra >= 0)
		e->obra[obra].disponible = 1;
	e->coste_ciudadano[EE_RESOURCE_FOOD] = e->coste_soldado[EE_RESOURCE_FOOD] = 50.0f;
	e->ciudadanos = 32;
	e->tope = 250;
	e->escala = e->cabe = e->ha_atacado = 1;
	e->epoca = 4;
	e->oleada = 12;
}

/* Cuantos tiene de esa obra cuando el plan de hoy deja de pedirla. */
static int hasta_cuantos(int obra)
{
	ee_plan_estado e;
	ee_plan_decision d;
	int n;

	for (n = 0; n < 100; n++) {
		estado_de_prueba(&e, obra);
		e.obra[obra].tiene = n;
		if (obra == EE_PLAN_GRANJA) {
			e.plazas[EE_RESOURCE_FOOD] = 0;
			e.obra[EE_PLAN_GRANERO].tiene = 20;
		}
		ee_plan_decide(&e, &d);
		if (d.obra != obra)
			break;
	}
	return n;
}

/* El estandar tiene que ser lo que hace el plan de hoy: se le pregunta a el, no se copian sus
 * numeros. Lo de la oleada y la investigacion esta en skirmish.c y aqui no se ve. */
static void prueba_estandar(void)
{
	const ee_caracter *c = ee_caracter_de(EE_CARACTER_ESTANDAR);
	ee_plan_estado e;
	ee_plan_decision d;
	int tope, escala, iguales = 1, n, toca = 1;
	unsigned epoca;
	float t;

	for (epoca = 0; epoca < 15; epoca++)
		for (escala = 1; escala <= 18; escala++)
			for (tope = 0; tope <= 4500; tope += 7) {
				memset(&e, 0, sizeof e);
				e.epoca = epoca;
				e.escala = escala;
				e.tope = tope;
				iguales &= ee_plan_ciudadanos(&e) == ee_caracter_ciudadanos(c, epoca, tope, escala);
			}
	espera(iguales, "estandar: los mismos ciudadanos que el plan");
	espera(hasta_cuantos(EE_PLAN_TORRE) == c->torres && hasta_cuantos(EE_PLAN_CASA) == c->casas &&
		hasta_cuantos(EE_PLAN_GRANJA) == c->granjas, "estandar: las mismas torres, casas y granjas");
	for (n = 0; n < 100; n++) { /* a partir de cuanto sitio no hace granero */
		estado_de_prueba(&e, EE_PLAN_GRANERO);
		e.plazas[EE_RESOURCE_FOOD] = n;
		ee_plan_decide(&e, &d);
		if (d.obra != EE_PLAN_GRANERO)
			break;
	}
	espera(n == c->comida_holgada, "estandar: el mismo momento para plantar");
	for (n = 0; n < 100; n++) { /* soldados que mantiene entre ataques */
		estado_de_prueba(&e, -1);
		e.ciudadanos = 15;
		e.hay_soldado = 1;
		e.soldados = n;
		ee_plan_decide(&e, &d);
		if (!d.soldado)
			break;
	}
	espera(n == c->defensa, "estandar: la misma defensa");
	for (n = 0; n < 100; n++) { /* ciudadanos antes de los soldados del ataque */
		estado_de_prueba(&e, -1);
		e.ciudadanos = n;
		e.hay_soldado = 1;
		e.ha_atacado = 0;
		ee_plan_decide(&e, &d);
		if (d.soldado)
			break;
	}
	espera(n == c->ciudadanos_minimo, "estandar: la misma gente antes de atacar");
	for (n = 1; n < 10; n++) { /* cuarteles para la epoca siguiente, antes que asentamientos */
		estado_de_prueba(&e, EE_PLAN_CUARTEL);
		e.obra[EE_PLAN_ASENTAMIENTO].disponible = e.hay_epoca = 1;
		e.edificios_faltan = 2;
		e.obra[EE_PLAN_CUARTEL].tiene = n;
		ee_plan_decide(&e, &d);
		if (d.obra != EE_PLAN_CUARTEL)
			break;
	}
	espera(n == c->cuarteles, "estandar: los mismos cuarteles");
	for (n = 0; n < 10; n++) {
		estado_de_prueba(&e, EE_PLAN_CUARTEL);
		e.obra[EE_PLAN_ASENTAMIENTO].disponible = e.hay_epoca = 1;
		e.edificios_faltan = 2;
		e.obra[EE_PLAN_CUARTEL].tiene = 5;
		e.obra[EE_PLAN_ASENTAMIENTO].tiene = n;
		ee_plan_decide(&e, &d);
		if (d.obra != EE_PLAN_ASENTAMIENTO)
			break;
	}
	espera(n == c->asentamientos, "estandar: los mismos asentamientos");
	for (t = 0.0f; t < 400.0f; t += 0.5f)
		for (n = 0; n < 2; n++) {
			estado_de_prueba(&e, -1);
			e.ciudadanos = 8; /* menos de la mitad de los que quiere: solo pide los del ataque */
			e.hay_soldado = 1;
			e.soldados = 5;
			e.sin_atacar = t;
			e.ha_atacado = n;
			ee_plan_decide(&e, &d);
			toca &= d.soldado == ee_caracter_toca(c, t, n, t, 0);
		}
	espera(toca, "estandar: ataca cuando el plan");
	espera(ee_caracter_oleada(c, 0, 1) == 4 && ee_caracter_oleada(c, 3, 1) == 10 &&
		ee_caracter_oleada(c, 9, 1) == 12 && ee_caracter_oleada(c, 1, 3) == 10 &&
		ee_caracter_oleada(c, 99, 3) == 36, "estandar: las oleadas de siempre");
	espera(c->epoca_despues == 0 && c->guardia == 0 && c->murallas == 0 && !(c->propone_cada > 0.0f) &&
		c->envia_desde == 0 && c->puertos == EE_CARACTER_LO_NORMAL, "estandar: nada que hoy no haga");
}

/* El barco segun la prisa que tenga, y la poblacion que se le guarda a un transporte. */
static void prueba_plan_barcos(void)
{
	ee_plan_estado e;
	ee_plan_decision d;
	int prisa, barco[4], epoca[4];

	for (prisa = 1; prisa <= 3; prisa++) { /* no llega para la epoca y el barco a la vez */
		estado_de_prueba(&e, -1);
		e.hay_epoca = 1;
		e.soldados = 100;
		e.reservas[EE_RESOURCE_WOOD] = 500.0f;
		e.coste_epoca[EE_RESOURCE_WOOD] = e.coste_barco[EE_RESOURCE_WOOD] = 400.0f;
		e.hay_barco = prisa;
		ee_plan_decide(&e, &d);
		barco[prisa] = d.barco;
		epoca[prisa] = d.avanza;
	}
	espera(barco[1] && !epoca[1] && barco[3] && !epoca[3], "el barco con prisa, antes que la epoca");
	espera(!barco[2] && epoca[2], "y el que puede esperar, despues");
	estado_de_prueba(&e, -1);
	e.ciudadanos = 1;
	e.hay_soldado = 1;
	e.hay_barco = 3;
	ee_plan_decide(&e, &d);
	espera(!d.barco && d.soldado, "sin defensa ni gente, primero eso");
	estado_de_prueba(&e, -1);
	e.ciudadanos = 15;
	e.hay_soldado = e.hay_barco = 1;
	ee_plan_decide(&e, &d);
	espera(d.barco && d.soldado && d.ciudadano, "con sitio para todos, los tres");
	e.hueco = 1;
	ee_plan_decide(&e, &d);
	espera(d.barco && !d.soldado && !d.ciudadano, "el ultimo hueco es para el transporte");
}

static int entre(int v, int desde, int hasta)
{
	return v >= desde && v <= hasta;
}

static void prueba_tipos(void)
{
	const ee_caracter *c[EE_CARACTERES];
	int k, j, i, veces[EE_CARACTERES] = { 0 }, bien = 1, distintos = 1, iguales = 1;

	for (k = 0; k < EE_CARACTERES; k++) {
		const ee_caracter *t = c[k] = ee_caracter_de(k);
		char *nombre = ee_latin1_to_utf8(t->nombre, strlen(t->nombre));
		char *frase = ee_latin1_to_utf8(t->frase, strlen(t->frase));

		printf("tipo %d %s%s: %s\n", k, nombre, t->disponible ? "" : " (no disponible)", frase);
		if (t->disponible)
			printf("  gente hasta %d (%d %%), oleadas desde %.0f s cada %.0f s de %d a %d, en casa %d+%d, "
				"torres %d, puertos %d\n", t->ciudadanos_maximo, t->ciudadanos_parte, t->primera_oleada,
				t->entre_oleadas, t->oleada_inicio, t->oleada_maxima, t->defensa, t->guardia, t->torres,
				t->puertos);
		free(nombre);
		free(frase);
		bien &= entre(t->ciudadanos_minimo, 4, t->ciudadanos_inicio) &&
			entre(t->ciudadanos_inicio, 8, t->ciudadanos_maximo) && entre(t->ciudadanos_epoca, 0, 10) &&
			entre(t->ciudadanos_maximo, 16, 60) && entre(t->ciudadanos_parte, 20, 70);
		bien &= t->primera_oleada >= 0.0f && t->primera_oleada <= 1800.0f && t->entre_oleadas >= 60.0f &&
			t->entre_oleadas <= 900.0f && t->sin_motivo_desde >= 0.0f && t->sin_motivo_desde <= 3600.0f;
		bien &= entre(t->oleada_inicio, 1, t->oleada_maxima) && entre(t->oleada_crece, 1, 10) &&
			entre(t->oleada_maxima, 6, 40);
		/* si mantuviera en casa menos soldados que guardia, no saldria ninguno */
		bien &= entre(t->defensa, 1, 20) && entre(t->guardia, 0, t->defensa) && entre(t->torres, 0, 12) &&
			entre(t->murallas, 0, 1) && entre(t->aeropuertos, 0, 3) && entre(t->aviones, 0, 12) &&
			entre(t->cazas, 0, 12) && entre(t->antiaereos, 0, 10) && entre(t->submarinos, 0, 10) &&
			entre(t->portaaviones, 0, 2) && entre(t->medicos, 0, 5);
		bien &= entre(t->casas, 0, 10) && entre(t->cuarteles, 1, 6) && entre(t->asentamientos, 0, 8) &&
			entre(t->comida_holgada, 6, 24) && entre(t->granjas, 0, 24) && entre(t->epoca_despues, 0, 12) &&
			entre(t->investiga_desde, 0, 20) && entre(t->investiga_parte, 0, 100) &&
			entre(t->puertos, -1, 6) && entre(t->mercantes, -1, 20);
		for (j = 0; j < EE_TROPAS; j++)
			bien &= entre(t->tropas[j], 25, 200);
		bien &= entre(t->trato.disposicion, 0, 100) && entre(t->trato.rompe, 0, 1) &&
			(t->propone_cada <= 0.0f || t->propone_cada >= EE_ALIANZAS_INSISTIR) &&
			entre(t->envia_parte, 0, 50) && (t->envia_desde == 0) == (t->envia_parte == 0);
	}
	espera(bien, "todos los numeros, dentro de sus limites");
	espera(!ee_caracter_de(-1) && !ee_caracter_de(EE_CARACTERES), "no hay mas tipos");
	/* entre dos cualesquiera de los que se ofrecen cambian al menos seis de estos */
	for (k = 0; k < EE_CARACTERES; k++)
		for (j = 0; j < k; j++) {
			int d = 0;

			if (!c[k]->disponible || !c[j]->disponible)
				continue;
			d += c[k]->ciudadanos_maximo != c[j]->ciudadanos_maximo;
			d += c[k]->entre_oleadas != c[j]->entre_oleadas;
			d += c[k]->primera_oleada != c[j]->primera_oleada;
			d += c[k]->oleada_inicio != c[j]->oleada_inicio;
			d += c[k]->oleada_maxima != c[j]->oleada_maxima;
			d += c[k]->defensa != c[j]->defensa;
			d += c[k]->torres != c[j]->torres;
			d += c[k]->granjas != c[j]->granjas;
			d += c[k]->puertos != c[j]->puertos;
			d += c[k]->trato.disposicion != c[j]->trato.disposicion;
			distintos &= d >= 6;
		}
	espera(distintos, "los tipos se distinguen entre si");
	for (k = 0; k < EE_CARACTERES; k++) {
		if (k == EE_CARACTER_ESTANDAR || !c[k]->disponible)
			continue;
		if (k != EE_CARACTER_BELICA)
			espera(c[k]->entre_oleadas > c[EE_CARACTER_BELICA]->entre_oleadas &&
				c[k]->primera_oleada > c[EE_CARACTER_BELICA]->primera_oleada &&
				c[k]->oleada_maxima < c[EE_CARACTER_BELICA]->oleada_maxima &&
				c[k]->ciudadanos_maximo > c[EE_CARACTER_BELICA]->ciudadanos_maximo,
				"la belica ataca antes, mas y con menos economia");
		espera(k == EE_CARACTER_DEFENSIVA || (c[k]->torres < c[EE_CARACTER_DEFENSIVA]->torres &&
			c[k]->guardia < c[EE_CARACTER_DEFENSIVA]->guardia), "la defensiva, la que mas se queda en casa");
		espera(k == EE_CARACTER_COMERCIANTE || c[k]->mercantes < c[EE_CARACTER_COMERCIANTE]->mercantes,
			"la comerciante, la de mas barcos");
		espera(k == EE_CARACTER_PACIFICA || c[k]->trato.disposicion < c[EE_CARACTER_PACIFICA]->trato.disposicion,
			"la pacifica, la que mas alianzas acepta");
		espera(k == EE_CARACTER_RELIGIOSA || (c[k]->sacerdotes < c[EE_CARACTER_RELIGIOSA]->sacerdotes &&
			c[k]->profetas < c[EE_CARACTER_RELIGIOSA]->profetas &&
			c[k]->oleada_maxima > c[EE_CARACTER_RELIGIOSA]->oleada_maxima),
			"la religiosa, la de mas sacerdotes y menos soldados");
	}
	espera(!ee_caracter_toca(c[EE_CARACTER_PACIFICA], 2000.0f, 0, 2000.0f, 0) &&
		ee_caracter_toca(c[EE_CARACTER_PACIFICA], 2000.0f, 0, 2000.0f, 1) &&
		ee_caracter_toca(c[EE_CARACTER_PACIFICA], 3100.0f, 0, 3100.0f, 0),
		"la pacifica, si la atacan o a los 50 minutos");
	espera(c[EE_CARACTER_RELIGIOSA]->disponible &&
		ee_caracter_elige(EE_CARACTER_RELIGIOSA, 1, 0) == EE_CARACTER_RELIGIOSA, "la religiosa se ofrece");
	for (i = 0; i < 4000; i++) {
		k = ee_caracter_elige(EE_CARACTER_AZAR, (uint32_t)(i / 8), i % 8);
		iguales &= k == ee_caracter_elige(EE_CARACTER_AZAR, (uint32_t)(i / 8), i % 8);
		if (k >= 0 && k < EE_CARACTERES)
			veces[k]++;
	}
	printf("al azar, 4000 veces:");
	for (k = 0; k < EE_CARACTERES; k++) {
		printf(" %d", veces[k]);
		iguales &= c[k]->disponible ? entre(veces[k], 560, 770) : veces[k] == 0;
	}
	putchar('\n');
	espera(iguales, "al azar: todos los disponibles por igual, y siempre el mismo con la misma semilla");
	espera(ee_caracter_envia(c[EE_CARACTER_PACIFICA], 2300.0f, 100.0f) == 200 &&
		ee_caracter_envia(c[EE_CARACTER_PACIFICA], 1400.0f, 100.0f) == 0 &&
		ee_caracter_envia(c[EE_CARACTER_PACIFICA], 2300.0f, 900.0f) == 0 &&
		ee_caracter_envia(c[EE_CARACTER_ESTANDAR], 9000.0f, 0.0f) == 0, "manda parte de lo que le sobra, al que le falta");
}

/* ---- en una partida ---- */

typedef struct {
	ee_economy_db eco;
	ee_techtree_db arbol;
} datos_partida;

static unsigned epoca_de_prueba = 2;

/* `n` jugadores con su capital y seis lanceros cada uno, sin que piense nadie. */
static void nueva_partida(const datos_partida *d, ee_sk_match *m, int n, const int *bando, int libre)
{
	int k, i;

	ee_sk_init(m, &d->eco, 120.0f, 120.0f, 1000.0f);
	if (ee_sk_set_players(m, n, bando, 0) != 0)
		ee_fatal("no se admiten %d jugadores", n);
	ee_sk_set_diplomacy(m, libre);
	ee_sk_set_techtree(m, &d->arbol);
	for (k = 0; k < n; k++)
		m->epoch[k] = epoca_de_prueba;
	ee_sk_reset(m);
	m->ia_parada = 1;
	for (k = 0; k < n; k++) {
		float x = k % 2 ? 100.0f : 20.0f, y = 15.0f + 28.0f * (float)(k / 2);

		m->capital[k] = ee_sk_spawn(m, EE_SK_CAPITAL_ID, k, x, y);
		for (i = 0; i < 6; i++)
			(void)ee_sk_spawn(m, 24, k, x + 8.0f * (k % 2 ? -1.0f : 1.0f), y + (float)i);
	}
	ee_sk_set_fog(m, EE_SK_MAPA_EXPLORADO);
}

static void corre(ee_sk_match *m, float segundos)
{
	int k, n = (int)(segundos * 10.0f + 0.5f);

	for (k = 0; k < n; k++)
		ee_sk_update(m, 0.1f);
}

static unsigned avisos_de(const ee_sk_match *m, int que)
{
	unsigned k, n = 0;

	for (k = 0; k < m->alianzas.n_avisos && k < EE_ALIANZAS_AVISOS; k++)
		n += m->alianzas.avisos[k].que == que;
	return n;
}

static void prueba_partida(const datos_partida *d)
{
	ee_sk_match m;
	int a, b, r, k;
	float antes, comida[2];

	/* con las alianzas fijas no se toca nada, pero a un aliado se le manda */
	{
		static const int bandos[3] = { 1, 1, 0 };

		nueva_partida(d, &m, 3, bandos, 0);
		espera(ee_sk_propose(&m, 0, 2, EE_REL_ALIADO, NULL) == EE_ALI_FIJAS &&
			ee_sk_break(&m, 0, 1) == EE_ALI_FIJAS && ee_sk_aliados(&m, 0, 1), "fijas, no se cambian");
		m.stock[0][EE_RESOURCE_WOOD] = 500.0f;
		antes = m.stock[1][EE_RESOURCE_WOOD];
		espera(ee_sk_send(&m, 0, 1, EE_RESOURCE_WOOD, 300) == EE_ALI_OK &&
			casi(m.stock[0][EE_RESOURCE_WOOD], 50.0f) &&
			casi(m.stock[1][EE_RESOURCE_WOOD], antes + 300.0f), "se mandan recursos a un aliado");
		espera(ee_sk_send(&m, 0, 1, EE_RESOURCE_WOOD, 300) == EE_ALI_CANTIDAD &&
			ee_sk_send(&m, 0, 7, EE_RESOURCE_WOOD, 100) == EE_ALI_JUGADOR &&
			ee_sk_send(&m, 0, 1, EE_RESOURCE_ALL, 100) == EE_ALI_CANTIDAD,
			"lo que no se tiene o a quien no esta, no");
		m.stock[0][EE_RESOURCE_WOOD] = 150.0f;
		antes = m.stock[2][EE_RESOURCE_WOOD];
		espera(ee_sk_send(&m, 0, 2, EE_RESOURCE_WOOD, 100) == EE_ALI_OK &&
			casi(m.stock[0][EE_RESOURCE_WOOD], 0.0f) &&
			casi(m.stock[2][EE_RESOURCE_WOOD], antes + 100.0f), "y a un enemigo");
		if (m.techtree && m.researched && m.researched_n > 5051) {
			espera(ee_sk_commission(&m, 0) == 50, "sin investigar, la mitad");
			m.researched[5051] = 1;
			espera(ee_sk_commission(&m, 0) == 25 && ee_sk_commission(&m, 1) == 50,
				"la Ley comercial la deja en la cuarta parte, solo a quien la investiga");
			m.researched[5051] = 0;
		}
		ee_sk_free(&m);
	}
	nueva_partida(d, &m, 2, NULL, 1);
	espera(ee_sk_propose(&m, 0, 1, EE_REL_ALIADO, NULL) == EE_ALI_FIJAS, "entre dos no hay pactos");
	ee_sk_free(&m);

	/* dejan de pelear al aliarse y vuelven al acabar la tregua */
	nueva_partida(d, &m, 3, NULL, 1);
	m.ia[1].caracter = EE_CARACTER_PACIFICA;
	a = ee_sk_spawn(&m, 24, 0, 60.0f, 60.0f);
	b = ee_sk_spawn(&m, 24, 1, 60.6f, 60.0f);
	m.entities[a].hp = m.entities[a].max_hp = m.entities[b].hp = m.entities[b].max_hp = 1.0e5f;
	ee_sk_order_attack(&m, 0, &a, 1, b);
	corre(&m, 3.0f);
	espera(m.entities[a].hp < 1.0e5f && m.entities[b].hp < 1.0e5f, "enemigos, se pegan");
	espera(!ee_sk_can_see(&m, 0, &m.entities[m.capital[1]]), "y no se ven las ciudades");
	espera(ee_sk_propose(&m, 0, 1, EE_REL_ALIADO, &r) == EE_ALI_OK && r == EE_RESP_SI &&
		ee_sk_aliados(&m, 0, 1), "el pacifico acepta al momento");
	corre(&m, 1.0f);
	comida[0] = m.entities[a].hp;
	comida[1] = m.entities[b].hp;
	corre(&m, 5.0f);
	espera(m.entities[a].hp >= comida[0] && m.entities[b].hp >= comida[1] &&
		m.entities[a].state != EE_SK_ATTACK, "aliados, ya no se pegan");
	espera(ee_sk_can_see(&m, 0, &m.entities[m.capital[1]]), "y comparten la vista");
	ee_sk_order_attack(&m, 0, &a, 1, b);
	corre(&m, 1.0f);
	espera(m.entities[b].hp >= comida[1], "ni queriendo se ataca a un aliado");
	espera(ee_sk_break(&m, 0, 1) == EE_ALI_OK && !ee_sk_aliados(&m, 0, 1) &&
		!ee_sk_enemigos(&m, 0, 1), "romper deja una tregua");
	corre(&m, 50.0f);
	espera(m.entities[b].hp >= comida[1] && !ee_sk_enemigos(&m, 0, 1), "en la que nadie pega");
	corre(&m, 15.0f);
	espera(ee_sk_enemigos(&m, 0, 1) && m.entities[b].hp < comida[1], "y luego, la guerra");
	espera(!ee_sk_can_see(&m, 0, &m.entities[m.capital[1]]), "sin compartir la vista");
	espera(avisos_de(&m, EE_AVISO_ACUERDO) == 1 && avisos_de(&m, EE_AVISO_ROMPE) == 1 &&
		avisos_de(&m, EE_AVISO_GUERRA) == 1, "un aviso de cada cosa");
	ee_sk_free(&m);

	/* el belico dice que no, y ninguno se queda sin enemigos */
	nueva_partida(d, &m, 3, NULL, 1);
	m.ia[1].caracter = m.ia[2].caracter = EE_CARACTER_BELICA;
	(void)ee_sk_spawn(&m, 14, 1, 95.0f, 25.0f);
	espera(ee_sk_propose(&m, 0, 1, EE_REL_ALIADO, &r) == EE_ALI_OK && r == EE_RESP_NO_INTERESA &&
		ee_sk_enemigos(&m, 0, 1), "el belico, no");
	espera(ee_sk_propose(&m, 0, 1, EE_REL_ALIADO, &r) == EE_ALI_ESPERA, "y no se le insiste");
	m.ia[1].caracter = m.ia[2].caracter = EE_CARACTER_PACIFICA;
	espera(ee_sk_propose(&m, 0, 2, EE_REL_ALIADO, &r) == EE_ALI_OK && r == EE_RESP_SI, "el pacifico, si");
	espera(ee_sk_propose(&m, 1, 2, EE_REL_ALIADO, &r) == EE_ALI_OK && r == EE_RESP_SIN_RIVAL &&
		ee_sk_enemigos(&m, 1, 2), "pero nadie regala la partida");
	corre(&m, 1.0f);
	espera(!m.result, "que sigue");
	ee_sk_free(&m);

	/* los pacificos proponen solos, tambien al jugador, que contesta cuando quiere */
	nueva_partida(d, &m, 4, NULL, 1);
	m.ia_parada = 0;
	for (k = 1; k < 4; k++)
		m.ia[k].caracter = EE_CARACTER_PACIFICA;
	for (k = 0; k < 6; k++)
		(void)ee_sk_spawn(&m, 24, 0, 25.0f, 20.0f + (float)k);
	for (k = 0; k < 4; k++)
		(void)ee_sk_spawn(&m, 24, 3, 95.0f, 45.0f + (float)k);
	for (k = 0; k < 6; k++)
		(void)ee_sk_spawn(&m, 24, 3, 94.0f, 45.0f + (float)k);
	for (k = 0; k < 3000 && !m.alianzas.propuesta[1][0] && !m.alianzas.propuesta[2][0]; k++)
		ee_sk_update(&m, 0.1f);
	r = m.alianzas.propuesta[1][0] ? 1 : 2;
	espera(m.alianzas.propuesta[r][0] == EE_REL_ALIADO && m.time > 200.0f, "le proponen una alianza");
	espera(ee_sk_enemigos(&m, 0, r) && ee_sk_answer(&m, 0, r, 1) == EE_ALI_OK &&
		ee_sk_aliados(&m, 0, r) && ee_sk_answer(&m, 0, r, 1) == EE_ALI_SIN_PROPUESTA,
		"y es el jugador quien la acepta");
	corre(&m, 30.0f);
	espera(!m.result, "la partida sigue");
	ee_sk_free(&m);
}

/* ---- las murallas de la defensiva ---- */

/* Celdas en pie de murallas y de puertas de `team`, y donde esta la primera puerta. */
static int cuenta_muros(const ee_sk_match *m, int team, int *puertas, int *una)
{
	size_t i;
	int n = 0;

	*puertas = 0;
	*una = -1;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive || e->team != team || !e->muro || e->under_construction)
			continue;
		n++;
		if (e->puerta == 1) {
			++*puertas;
			if (*una < 0)
				*una = (int)i;
		}
	}
	return n;
}

static int recolectan(const ee_sk_match *m, int team)
{
	size_t i;
	int n = 0;

	for (i = 0; i < m->n_entities; i++)
		n += m->entities[i].alive && m->entities[i].team == team &&
			m->entities[i].state == EE_SK_GATHER;
	return n;
}

/* Dos jugadores automaticos con una ciudad pequena y de todo. */
static void nueva_ciudad(const datos_partida *d, ee_sk_match *m, int caracter)
{
	int k, i, r;

	nueva_partida(d, m, 2, NULL, 0);
	for (k = 0; k < 2; k++) {
		float x = m->entities[m->capital[k]].x, y = 60.0f;

		m->entities[m->capital[k]].alive = 0;
		m->capital[k] = ee_sk_spawn(m, EE_SK_CAPITAL_ID, k, x, y);
		m->ia[k].caracter = caracter;
		for (i = 0; i < 12; i++)
			(void)ee_sk_spawn(m, EE_SK_CITIZEN_ID, k, x + (float)(i % 6), y + 4.0f + (float)(i / 6));
		for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++)
			m->stock[k][r] = 20000.0f;
		/* un bosque a cada lado, por fuera del cinturon */
		for (i = 0; i < 24; i++)
			(void)ee_sk_add_source(m, 0, EE_RESOURCE_WOOD, x + (float)(i % 6) - 3.0f,
				y + (i < 12 ? -22.0f : 20.0f) + (float)(i / 6 % 2), 5000.0f);
	}
	ee_sk_relaciones(m);
}

static void prueba_murallas(const datos_partida *d)
{
	ee_sk_match m;
	int puertas, una, muros, dentro, fuera, k, antes, cerca, obra;
	size_t i;
	float x, y;

	nueva_ciudad(d, &m, EE_CARACTER_ESTANDAR);
	m.ia_parada = 0;
	corre(&m, 600.0f);
	espera(cuenta_muros(&m, 0, &puertas, &una) == 0 && cuenta_muros(&m, 1, &puertas, &una) == 0,
		"el estandar no se amuralla");
	ee_sk_free(&m);

	nueva_ciudad(d, &m, EE_CARACTER_DEFENSIVA);
	/* el otro no se defiende: que aguante hasta el final */
	m.entities[m.capital[0]].hp = m.entities[m.capital[0]].max_hp = 1.0e7f;
	m.ia_parada = 0;
	corre(&m, 1800.0f);
	muros = cuenta_muros(&m, 1, &puertas, &una);
	printf("la defensiva, a los 30 minutos: %d celdas de muralla, %d puertas, %d recolectan\n", muros,
		puertas, recolectan(&m, 1));
	espera(muros >= 90 && puertas >= 4, "la defensiva se amuralla, con sus puertas");
	espera(recolectan(&m, 1) >= 12, "y sus ciudadanos siguen en lo suyo");

	/* por las puertas pasan los suyos y los demas no */
	m.ia_parada = 1;
	for (i = 0; i < m.n_entities; i++)
		if (m.entities[i].alive && !m.entities[i].building &&
			(m.entities[i].team == 1 || m.entities[i].type_id != EE_SK_CITIZEN_ID))
			m.entities[i].alive = 0;
	x = m.entities[m.capital[1]].x;
	y = m.entities[m.capital[1]].y;
	dentro = ee_sk_spawn(&m, EE_SK_CITIZEN_ID, 1, x - 6.0f, y);
	fuera = ee_sk_spawn(&m, EE_SK_CITIZEN_ID, 0, x - 40.0f, y);
	m.entities[fuera].hp = m.entities[fuera].max_hp = 1.0e6f; /* las torres le tiran */
	ee_sk_order_move(&m, 1, &dentro, 1, x - 40.0f, y);
	ee_sk_order_move(&m, 0, &fuera, 1, x - 6.0f, y);
	corre(&m, 90.0f);
	espera(m.entities[dentro].alive && m.entities[dentro].x < x - 36.0f, "los suyos salen");
	espera(m.entities[fuera].alive && m.entities[fuera].x < x - 9.0f, "los enemigos no entran");
	m.entities[fuera].alive = 0;

	/* rehace lo que le tiran, repara lo danado y termina lo que quedo a medias */
	for (k = 0; k < 12; k++)
		(void)ee_sk_spawn(&m, EE_SK_CITIZEN_ID, 1, x + (float)(k % 6), y + 4.0f + (float)(k / 6));
	antes = cuenta_muros(&m, 1, &puertas, &una);
	for (i = 0, k = 0; i < m.n_entities && k < 4; i++)
		if (m.entities[i].alive && m.entities[i].team == 1 && m.entities[i].muro == EE_SK_MURALLA) {
			m.entities[i].alive = 0;
			k++;
		}
	ee_sk_walls_refresh(&m);
	m.entities[m.capital[1]].hp = 0.4f * m.entities[m.capital[1]].max_hp;
	m.ia_parada = 0;
	corre(&m, 300.0f);
	espera(!m.result && cuenta_muros(&m, 1, &puertas, &una) >= antes, "rehace el trozo caido");
	espera(m.entities[m.capital[1]].hp > 0.9f * m.entities[m.capital[1]].max_hp, "y repara la capital");
	ee_sk_free(&m);

	nueva_ciudad(d, &m, EE_CARACTER_ESTANDAR);
	x = m.entities[m.capital[1]].x;
	y = m.entities[m.capital[1]].y;
	cerca = ee_sk_spawn(&m, EE_SK_CITIZEN_ID, 1, x + 4.0f, y - 8.0f);
	obra = ee_sk_order_build(&m, 1, &cerca, 1, EE_SK_HOUSE_ID, x + 6.0f, y - 10.0f);
	m.entities[cerca].alive = 0;
	corre(&m, 60.0f);
	espera(obra >= 0 && m.entities[obra].under_construction, "sin obrero no se acaba la obra");
	m.ia_parada = 0;
	corre(&m, 120.0f);
	espera(obra >= 0 && m.entities[obra].alive && !m.entities[obra].under_construction,
		"y manda a otro a terminarla");
	ee_sk_free(&m);
}

/* ---- los aviones ---- */

/* Pasa el tiempo y apunta lo que hacen los aviones de cada uno. */
typedef struct {
	int aviones, cazas; /* los mas que ha tenido */
	int bombardea, derriba, juntos; /* a un edificio, a algo que vuela, y cuantos a la vez */
	int antiaereos;
} vuelos;

static void mira_vuelos(ee_sk_match *m, float segundos, vuelos v[2])
{
	int k, n = (int)segundos;
	size_t i;

	memset(v, 0, 2 * sizeof *v);
	for (k = 0; k < n; k++) {
		vuelos a[2];

		/* que ninguno gane antes de tiempo */
		for (i = 0; i < 2; i++)
			m->entities[m->capital[i]].hp = m->entities[m->capital[i]].max_hp;
		corre(m, 1.0f);
		memset(a, 0, sizeof a);
		for (i = 0; i < m->n_entities; i++) {
			const ee_sk_entity *e = &m->entities[i];
			vuelos *suyo = &a[e->team & 1];

			if (!e->alive)
				continue;
			suyo->antiaereos += e->building &&
				ee_sk_targets(m, e->type_id) == (EE_SK_A_AVIONES | EE_SK_A_HELICOPTEROS);
			if (e->aire != EE_AIR_PLANE)
				continue;
			suyo->aviones++;
			suyo->cazas += !(ee_sk_targets(m, e->type_id) & (EE_SK_A_TIERRA | EE_SK_A_EDIFICIOS));
			if (e->state != EE_SK_ATTACK || e->target < 0)
				continue;
			suyo->bombardea += m->entities[e->target].building;
			suyo->derriba += m->entities[e->target].altura >= 0.5f;
		}
		for (i = 0; i < 2; i++) {
			v[i].aviones = a[i].aviones > v[i].aviones ? a[i].aviones : v[i].aviones;
			v[i].cazas = a[i].cazas > v[i].cazas ? a[i].cazas : v[i].cazas;
			v[i].antiaereos = a[i].antiaereos > v[i].antiaereos ? a[i].antiaereos : v[i].antiaereos;
			v[i].juntos = a[i].bombardea > v[i].juntos ? a[i].bombardea : v[i].juntos;
			v[i].bombardea += a[i].bombardea;
			v[i].derriba += a[i].derriba;
		}
	}
}

static void prueba_aviones(const datos_partida *d)
{
	ee_sk_match m;
	vuelos v[2];
	int puntos;
	size_t i;

	/* contra quien no vuela */
	epoca_de_prueba = 10;
	nueva_ciudad(d, &m, EE_CARACTER_ESTANDAR);
	m.ia_parada = 0;
	mira_vuelos(&m, 1200.0f, v);
	printf("aviones: %d, %d a la vez, %d cazas, %d antiaereos\n", v[1].aviones, v[1].juntos, v[1].cazas,
		v[1].antiaereos);
	espera(v[1].aviones >= 4 && v[1].bombardea > 0 && v[1].juntos >= 3, "bombardea con una escuadrilla");
	espera(!v[1].cazas && !v[1].antiaereos, "sin nadie que vuele, ni cazas ni antiaereos");
	for (i = 0, puntos = 0; i < m.mejoras.n; i++)
		if (m.mejoras.lista[i].equipo == 1)
			puntos += m.mejoras.lista[i].puntos[EE_MEJORA_COMBUSTIBLE];
	printf("mejoras de combustible: %d\n", puntos);
	espera(puntos > 0, "y les mejora el combustible");
	ee_sk_free(&m);

	/* los dos vuelan; esta tiene mas tropas en casa y aguanta */
	nueva_ciudad(d, &m, EE_CARACTER_DEFENSIVA);
	m.ia[0].automatico = 1;
	m.ia[0].caracter = EE_CARACTER_ESTANDAR;
	ee_sk_set_fog(&m, EE_SK_MAPA_VISIBLE); /* que sepa que hay un aeropuerto */
	m.ia_parada = 0;
	mira_vuelos(&m, 1800.0f, v);
	printf("contra otro que vuela: %d cazas, %d antiaereos, %d segundos persiguiendo\n", v[1].cazas,
		v[1].antiaereos, v[1].derriba);
	espera(v[1].cazas > 0 && v[1].derriba > 0, "contra quien vuela, cazas que lo persiguen");
	espera(v[1].antiaereos >= 2, "y antiaereos");
	ee_sk_free(&m);

	/* quien aun no ataca no bombardea */
	nueva_ciudad(d, &m, EE_CARACTER_PACIFICA);
	m.ia_parada = 0;
	mira_vuelos(&m, 900.0f, v);
	espera(v[1].aviones > 0 && !v[1].bombardea, "la pacifica no bombardea a quien no la ataca");
	ee_sk_free(&m);
	epoca_de_prueba = 2;
}

/* ---- el astillero y los medicos ---- */

static int brazo_de_mar(const void *datos, float x, float y)
{
	(void)datos;
	(void)y;
	return x > 40.0f && x < 80.0f ? EE_SK_SUELO_AGUA : EE_SK_SUELO_TIERRA;
}

static int brazo_de_vacio(const void *datos, float x, float y)
{
	return brazo_de_mar(datos, x, y) == EE_SK_SUELO_AGUA ? EE_SK_SUELO_ESPACIO : EE_SK_SUELO_TIERRA;
}

/* Con el vacio por medio, el rival levanta un muelle espacial y cruza. Solo en la expansion. */
static void prueba_espacio(const datos_partida *d)
{
	int muelles = 0, transportes = 0, cruzan = 0, k;
	ee_sk_match m;
	size_t i;

	if (!ee_economy_get(&d->eco, EE_SK_SPACE_DOCK_ID))
		return;
	epoca_de_prueba = 14;
	nueva_ciudad(d, &m, EE_CARACTER_ESTANDAR);
	ee_sk_set_ground(&m, brazo_de_vacio, NULL);
	m.ia_parada = 0;
	for (k = 0; k < 2000 && !cruzan; k++) {
		m.entities[m.capital[0]].hp = m.entities[m.capital[0]].max_hp;
		corre(&m, 1.0f);
		for (i = 0; i < m.n_entities; i++) {
			const ee_sk_entity *e = &m.entities[i];

			if (!e->alive || e->team != 1)
				continue;
			muelles |= e->type_id == EE_SK_SPACE_DOCK_ID;
			transportes |= e->type_id == EE_SK_SPACE_TRANSPORT_ID;
			cruzan |= !e->building && !e->aire && !ee_sk_aboard(e) && e->x < 40.0f;
		}
	}
	printf("con el vacio por medio: muelle %d, transporte %d, desembarca a los %d segundos\n", muelles,
		transportes, cruzan ? k : -1);
	espera(muelles && transportes, "levanta un muelle espacial y hace transportes");
	espera(cruzan, "y desembarca al otro lado");
	ee_sk_free(&m);
	epoca_de_prueba = 2;
}

static int es_submarino(const ee_sk_match *m, const ee_sk_entity *e)
{
	const ee_economy_object *o = ee_economy_get(m->economy, e->type_id);

	return !e->building && o && o->family == 7;
}

static void prueba_flota(const datos_partida *d)
{
	int astilleros = 0, submarinos = 0, portaaviones = 0, a_bordo = 0, atacan = 0, medicos = 0, k, vuelan;
	int cura = 0;
	ee_sk_match m;
	size_t i;

	epoca_de_prueba = 10;
	nueva_ciudad(d, &m, EE_CARACTER_ESTANDAR);
	ee_sk_set_ground(&m, brazo_de_mar, NULL);
	m.ia[0].automatico = 1;
	m.ia_parada = 0;
	for (k = 0; k < 2400; k++) {
		int s = 0, p = 0;

		for (i = 0; i < 2; i++)
			m.entities[m.capital[i]].hp = m.entities[m.capital[i]].max_hp;
		corre(&m, 1.0f);
		for (i = 0; i < m.n_entities; i++) {
			const ee_sk_entity *e = &m.entities[i];

			if (!e->alive || e->team != 1)
				continue;
			astilleros |= e->type_id == EE_SK_SHIPYARD_ID;
			if (es_submarino(&m, e)) {
				s++;
				atacan += e->state == EE_SK_ATTACK && e->target >= 0 &&
					ee_sk_is_ship(&m, &m.entities[e->target]);
			}
			if (e->type_id == EE_SK_CARRIER_ID || e->type_id == EE_SK_CARRIER_2_ID) {
				p++;
				if (ee_sk_planes_aboard(&m, (int)i, &vuelan) + vuelan > a_bordo)
					a_bordo = ee_sk_planes_aboard(&m, (int)i, &vuelan) + vuelan;
			}
		}
		submarinos = s > submarinos ? s : submarinos;
		portaaviones = p > portaaviones ? p : portaaviones;
	}
	printf("con el mar por medio: astillero %d, %d submarinos (%d segundos atacando barcos), "
		"%d portaaviones con %d aviones\n", astilleros, submarinos, atacan, portaaviones, a_bordo);
	espera(astilleros && submarinos >= 2, "levanta un astillero y hace submarinos");
	espera(atacan > 0, "que atacan a los barcos");
	espera(portaaviones == 1 && a_bordo >= 3, "y un portaaviones con sus aviones");
	ee_sk_free(&m);

	/* en tierra, un medico que va con los soldados */
	nueva_ciudad(d, &m, EE_CARACTER_BELICA);
	m.ia_parada = 0;
	for (k = 0; k < 900; k++) {
		int n = 0;

		m.entities[m.capital[0]].hp = m.entities[m.capital[0]].max_hp;
		corre(&m, 1.0f);
		for (i = 0; i < m.n_entities; i++) {
			const ee_sk_entity *e = &m.entities[i];

			if (!e->alive || e->team != 1 || e->building ||
				(e->type_id != 665 && e->type_id != 407 && e->type_id != 668))
				continue;
			n++;
			cura |= e->x < 70.0f;
		}
		medicos = n > medicos ? n : medicos;
	}
	espera(medicos >= 1 && medicos <= 2, "entrena algun medico, y no mas");
	espera(cura, "que va detras de los que atacan");
	ee_sk_free(&m);
	epoca_de_prueba = 2;
}

/* El brazo de mar de siempre, con otra isla vacia al norte de la orilla de enfrente. */
static int isla_vacia(const void *datos, float x, float y)
{
	return x < 40.0f && y > 86.0f && y < 94.0f ? EE_SK_SUELO_AGUA : brazo_de_mar(datos, x, y);
}

/* Los soldados que se quedan en una isla sin nadie vuelven a embarcar. */
static void prueba_varados(const datos_partida *d)
{
	int tropa[8], fuera = 0, vuelven = 0, k, i;
	ee_sk_match m;

	epoca_de_prueba = 10;
	nueva_ciudad(d, &m, EE_CARACTER_ESTANDAR);
	ee_sk_set_ground(&m, isla_vacia, NULL);
	for (i = 0; i < 8; i++)
		tropa[i] = ee_sk_spawn(&m, 24, 1, 14.0f + (float)(i % 4), 104.0f + (float)(i / 4));
	m.ia_parada = 0;
	for (k = 0; k < 1200 && fuera < 8; k++) {
		m.entities[m.capital[0]].hp = m.entities[m.capital[0]].max_hp;
		corre(&m, 1.0f);
		for (i = fuera = 0; i < 8; i++) {
			const ee_sk_entity *e = &m.entities[tropa[i]];

			fuera += !e->alive || ee_sk_aboard(e) || e->x > 40.0f || e->y < 90.0f;
			vuelven |= e->alive && ee_sk_aboard(e);
		}
	}
	printf("en una isla vacia: a los %d segundos han salido %d de 8\n", k, fuera);
	espera(vuelven && fuera == 8, "va a buscar a los que se quedan en una isla vacia");
	ee_sk_free(&m);
	epoca_de_prueba = 2;
}

static int transportes_de(const ee_sk_match *m, int team)
{
	size_t i;
	int n = 0;

	for (i = 0; i < m->n_entities; i++)
		n += m->entities[i].alive && m->entities[i].team == team && !m->entities[i].building &&
			ee_sk_transport_slots(m, &m->entities[i]) > 0;
	return n;
}

/* Con la poblacion casi llena y soldados por hacer, lo que queda es para el transporte. */
static void prueba_hueco(const datos_partida *d)
{
	ee_sk_match m;
	size_t j;
	int k, i;

	epoca_de_prueba = 10;
	nueva_ciudad(d, &m, EE_CARACTER_ESTANDAR);
	ee_sk_set_ground(&m, brazo_de_mar, NULL);
	m.ia_parada = 0;
	for (k = 0; k < 600 && !transportes_de(&m, 1); k++)
		corre(&m, 1.0f);
	espera(transportes_de(&m, 1), "con el mar por medio hace un transporte");
	/* ya sabe por donde cruzar: se queda sin el, sin tropas ni encargos, y con sitio para uno */
	for (j = 0; j < m.n_entities; j++)
		while (ee_sk_cancel_order(&m, 1, (int)j, 0, NULL) == 0)
			;
	for (j = 0; j < m.n_entities; j++)
		if (m.entities[j].team == 1 && !m.entities[j].building &&
			m.entities[j].type_id != EE_SK_CITIZEN_ID)
			m.entities[j].alive = 0;
	for (i = 0; ee_sk_population(&m, 1) + 1 < ee_sk_pop_cap(&m, 1) && i < 2000; i++)
		(void)ee_sk_spawn(&m, EE_SK_CITIZEN_ID, 1, 86.0f + (float)(i % 10),
			20.0f + 0.5f * (float)(i / 10 % 60));
	printf("poblacion %d de %d", ee_sk_population(&m, 1), ee_sk_pop_cap(&m, 1));
	corre(&m, 3.0f);
	for (j = 0, i = 0; j < m.n_colas; j++)
		for (k = 0; m.colas[j].equipo == 1 && k < m.colas[j].n; k++) {
			const ee_economy_object *o = ee_economy_get(m.economy, m.colas[j].tipo[k]);

			i |= ee_sk_current(&m, 1, EE_SK_TRANSPORT_ID) == m.colas[j].tipo[k] ? 1 : 2;
			printf(", encarga %s", o ? o->name : "?");
		}
	printf("\n");
	espera(i == 1, "y el ultimo sitio de la poblacion es para otro");
	ee_sk_free(&m);
	epoca_de_prueba = 2;
}

/* El rival hace sus heroes, levanta maravillas si dan la victoria y va a por la del otro. */
static void prueba_maravillas(const datos_partida *d)
{
	ee_sk_match m;
	int k, heroes = 0, obras = 0, paso, suya, heridas = 0;
	size_t i;
	float vida;

	epoca_de_prueba = 6;
	nueva_ciudad(d, &m, EE_CARACTER_ESTANDAR);
	m.maravillas_meta = 1;
	m.entities[m.capital[0]].max_hp = 1.0e6f; /* que no gane antes echandola abajo */
	m.ia_parada = 0;
	for (paso = 0; paso < 240 && !m.result; paso++) {
		m.entities[m.capital[0]].hp = m.entities[m.capital[0]].max_hp;
		for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++)
			m.stock[1][k] = 5000.0f;
		corre(&m, 10.0f);
		k = ee_sk_heroes(&m, 1, EE_SK_ESTRATEGA) + ee_sk_heroes(&m, 1, EE_SK_GUERRERO);
		heroes = k > heroes ? k : heroes;
		espera(k <= 2 * EE_SK_HEROES_TOPE, "de cada clase, los que caben");
		for (k = 0, i = 0; i < m.n_entities; i++)
			k += m.entities[i].alive && m.entities[i].team == 1 && m.entities[i].building &&
				ee_sk_wonder_kind(&m, m.entities[i].type_id) != 0;
		obras = k > obras ? k : obras;
	}
	printf("maravillas del rival: %d heroes, %d maravillas, gana %d a los %d segundos\n", heroes, obras,
		m.maravillas_gana, (int)m.time);
	espera(heroes >= 1, "hace heroes");
	espera(obras >= 1 && m.maravillas_gana == 2 && m.result == -1, "y gana con su maravilla");
	ee_sk_free(&m);

	/* la del otro, con el reloj en marcha, es lo primero que ataca */
	nueva_ciudad(d, &m, EE_CARACTER_ESTANDAR);
	m.maravillas_meta = 1;
	suya = ee_sk_spawn_object(&m, EE_SK_ZEUS_ID, 0, m.entities[m.capital[0]].x,
		m.entities[m.capital[0]].y + 14.0f, 1);
	m.ia_parada = 0;
	vida = m.entities[suya].hp;
	for (paso = 0; paso < 30 && !m.result && !heridas; paso++) {
		m.entities[m.capital[0]].hp = m.entities[m.capital[0]].max_hp;
		corre(&m, 10.0f);
		heridas = m.entities[suya].hp < vida || !m.entities[suya].alive;
	}
	printf("va a por la del otro: a los %d segundos\n", (int)m.time);
	espera(heridas, "ataca pronto la maravilla del que va a ganar");
	ee_sk_free(&m);
	epoca_de_prueba = 2;
}

int main(int argc, char **argv)
{
	ee_ssa datos;

	if (argc != 2) {
		fprintf(stderr, "uso: ee-alianzas data.ssa\n"
			"  comprueba las alianzas, la victoria, los envios y el comercio entre aliados, los\n"
			"  colores, los puntos de salida y los tipos de jugador automatico, y la\n"
			"  diplomacia en una partida; no abre ventana\n");
		return 2;
	}
	if (ee_ssa_open(&datos, argv[1]) != 0)
		ee_fatal("no se puede abrir %s", argv[1]);
	prueba_relaciones();
	prueba_fin();
	prueba_envios();
	prueba_comercio();
	prueba_respuestas();
	prueba_azar();
	prueba_colores(&datos);
	prueba_salidas();
	prueba_estandar();
	prueba_plan_barcos();
	prueba_tipos();
	{
		datos_partida d;

		if (ee_economy_load(&datos, &d.eco) != 0 || ee_techtree_load(&datos, &d.arbol) != 0)
			ee_fatal("faltan los objetos o el arbol");
		prueba_partida(&d);
		prueba_murallas(&d);
		prueba_aviones(&d);
		prueba_flota(&d);
		prueba_varados(&d);
		prueba_hueco(&d);
		prueba_espacio(&d);
		prueba_maravillas(&d);
		ee_techtree_free(&d.arbol);
		ee_economy_free(&d.eco);
	}
	ee_ssa_close(&datos);
	printf("%d comprobaciones, %d fallos\n", pruebas, fallos);
	return fallos ? 1 : 0;
}
