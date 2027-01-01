/* SPDX-License-Identifier: GPL-3.0-only */
/* Mezclador de efectos de sonido; ver ee/mezclador.h. */
#include "ee/mezclador.h"

#include <math.h>
#include <string.h>

/* Segundos de las rampas y de la recuperacion del limitador. */
#define RAMPA_ENTRA 0.001f
#define RAMPA_CORTE 0.008f
#define RAMPA_FINAL 0.003f
#define RAMPA_VOLUMEN 0.05f
#define RECUPERA 0.4f
/* Dos iguales casi a la vez no suenan a dos, sino al doble de fuerte. */
#define SEPARACION 0.045f
#define INAUDIBLE 0.01f

void ee_mezclador_inicia(ee_mezclador *m, uint32_t frecuencia)
{
	int k;

	memset(m, 0, sizeof *m);
	m->frecuencia = frecuencia ? frecuencia : 44100;
	m->ganancia = m->pide = 1.0f;
	m->leidos = EE_MEZCLA_BLOQUE;
	for (k = 0; k < EE_MEZCLA_GRUPOS; k++)
		m->volumen[k] = m->volumen_ahora[k] = 1.0f;
}

void ee_mezclador_calla(ee_mezclador *m)
{
	memset(m->voz, 0, sizeof m->voz);
}

void ee_mezclador_volumen(ee_mezclador *m, int grupo, float volumen)
{
	if (grupo >= 0 && grupo < EE_MEZCLA_GRUPOS)
		m->volumen[grupo] = volumen > 0.0f ? volumen < 1.0f ? volumen : 1.0f : 0.0f;
}

int ee_mezclador_voces(const ee_mezclador *m)
{
	int k, n = 0;

	for (k = 0; k < EE_MEZCLA_HUECOS; k++)
		n += m->voz[k].viva == 1;
	return n;
}

static void apaga(ee_mezclador *m, ee_mezcla_voz *v)
{
	v->viva = 2;
	v->rampa_paso = -1.0f / (RAMPA_CORTE * (float)m->frecuencia);
	m->cortadas++;
}

void ee_mezclador_corta(ee_mezclador *m, int canal)
{
	int k;

	for (k = 0; canal && k < EE_MEZCLA_HUECOS; k++)
		if (m->voz[k].viva == 1 && m->voz[k].p.canal == canal)
			apaga(m, &m->voz[k]);
}

/* La que menos importa: la de menor prioridad y, entre iguales, la mas floja. Con
 * `clave`, solo entre las de ese sonido. */
static ee_mezcla_voz *la_menor(ee_mezclador *m, int con_clave, int clave)
{
	ee_mezcla_voz *peor = NULL;
	int k;

	for (k = 0; k < EE_MEZCLA_HUECOS; k++) {
		ee_mezcla_voz *v = &m->voz[k];

		if (v->viva != 1 || (con_clave && v->p.clave != clave))
			continue;
		if (!peor || v->p.prioridad < peor->p.prioridad ||
			(v->p.prioridad == peor->p.prioridad && v->p.volumen < peor->p.volumen))
			peor = v;
	}
	return peor;
}

int ee_mezclador_suena(ee_mezclador *m, const ee_mezcla_pedido *p)
{
	ee_mezcla_voz *v, *quita = NULL, *hueco = NULL;
	int k, iguales = 0;
	float lado, angulo;

	if (!p->muestras || !p->cuadros || !p->frecuencia || p->canales < 1 || p->canales > 2 ||
		p->grupo < 0 || p->grupo >= EE_MEZCLA_GRUPOS || !(p->volumen >= INAUDIBLE))
		return 0;
	for (k = 0; k < EE_MEZCLA_HUECOS; k++) {
		v = &m->voz[k];
		if (v->viva == 1 && v->p.clave == p->clave) {
			iguales++;
			if ((float)v->edad < SEPARACION * (float)m->frecuencia) {
				m->rechazadas++;
				return 0;
			}
		}
	}
	if (p->copias > 0 && iguales >= p->copias)
		quita = la_menor(m, 1, p->clave);
	else if (ee_mezclador_voces(m) >= EE_MEZCLA_VOCES)
		quita = la_menor(m, 0, 0);
	/* la nueva solo echa a otra si importa mas */
	if (quita && !(p->canal && p->canal == quita->p.canal) &&
		(p->prioridad < quita->p.prioridad || (p->prioridad == quita->p.prioridad &&
			p->volumen <= quita->p.volumen * 1.1f))) {
		m->rechazadas++;
		return 0;
	}
	for (k = 0; k < EE_MEZCLA_HUECOS && !hueco; k++)
		if (!m->voz[k].viva)
			hueco = &m->voz[k];
	if (!hueco) {
		m->rechazadas++;
		return 0;
	}
	if (quita)
		apaga(m, quita);
	ee_mezclador_corta(m, p->canal);
	memset(hueco, 0, sizeof *hueco);
	hueco->p = *p;
	if (hueco->p.volumen > 1.0f)
		hueco->p.volumen = 1.0f;
	hueco->paso = ((uint64_t)p->frecuencia << 32) / m->frecuencia;
	/* misma potencia en cualquier lado */
	lado = p->lado < -1.0f ? -1.0f : p->lado > 1.0f ? 1.0f : p->lado;
	angulo = (lado + 1.0f) * 0.78539816f;
	hueco->izq = cosf(angulo) * hueco->p.volumen;
	hueco->der = sinf(angulo) * hueco->p.volumen;
	hueco->rampa_paso = 1.0f / (RAMPA_ENTRA * (float)m->frecuencia);
	hueco->viva = 1;
	m->lanzadas++;
	k = ee_mezclador_voces(m);
	if (k > m->voces_max)
		m->voces_max = k;
	return 1;
}

/* Suma una voz al bloque. `g0` y `g1` son el volumen de su grupo al empezar y al acabar. */
static void suma_voz(const ee_mezclador *m, ee_mezcla_voz *v, float *bloque, float g0, float g1)
{
	const int16_t *s = v->p.muestras;
	int k, dos = v->p.canales == 2;
	/* cuadros de la fuente en los que se apaga al final */
	float final = RAMPA_FINAL * (float)v->p.frecuencia;

	(void)m;
	for (k = 0; k < EE_MEZCLA_BLOQUE; k++) {
		uint32_t i = (uint32_t)(v->pos >> 32), j = i + 1;
		float f = (float)(uint32_t)(v->pos & 0xffffffffu) * (1.0f / 4294967296.0f);
		float a, b, g, queda;

		if (i >= v->p.cuadros) {
			v->viva = 0;
			return;
		}
		if (j >= v->p.cuadros)
			j = i;
		if (dos) {
			a = (float)s[2 * i] + f * (float)(s[2 * j] - s[2 * i]);
			b = (float)s[2 * i + 1] + f * (float)(s[2 * j + 1] - s[2 * i + 1]);
		} else {
			a = b = (float)s[i] + f * (float)(s[j] - s[i]);
		}
		v->rampa += v->rampa_paso;
		if (v->rampa >= 1.0f) {
			v->rampa = 1.0f;
			v->rampa_paso = 0.0f;
		} else if (v->rampa <= 0.0f) {
			v->viva = 0;
			return;
		}
		g = (g0 + (g1 - g0) * (float)k * (1.0f / EE_MEZCLA_BLOQUE)) * v->rampa;
		queda = (float)(v->p.cuadros - i) - f;
		if (queda < final)
			g *= queda / final;
		bloque[2 * k] += a * v->izq * g;
		bloque[2 * k + 1] += b * v->der * g;
		v->pos += v->paso;
		v->edad++;
	}
}

/* Mezcla un bloque nuevo y deja en `salida` el que esperaba, ya limitado. */
static void produce(ee_mezclador *m)
{
	float nuevo[2 * EE_MEZCLA_BLOQUE], pico = 0.0f, pide, siguiente, tope, g[EE_MEZCLA_GRUPOS];
	float paso = (float)EE_MEZCLA_BLOQUE / (float)m->frecuencia;
	int k;

	memset(nuevo, 0, sizeof nuevo);
	for (k = 0; k < EE_MEZCLA_GRUPOS; k++) {
		float falta = m->volumen[k] - m->volumen_ahora[k], d = paso / RAMPA_VOLUMEN;

		g[k] = m->volumen_ahora[k] + (falta > d ? d : falta < -d ? -d : falta);
	}
	for (k = 0; k < EE_MEZCLA_HUECOS; k++)
		if (m->voz[k].viva)
			suma_voz(m, &m->voz[k], nuevo, m->volumen_ahora[m->voz[k].p.grupo],
				g[m->voz[k].p.grupo]);
	if (m->musica) {
		float musica[2 * EE_MEZCLA_BLOQUE], g0 = m->volumen_ahora[EE_MEZCLA_MUSICA];

		memset(musica, 0, sizeof musica);
		m->musica(m->musica_datos, musica, EE_MEZCLA_BLOQUE);
		for (k = 0; k < 2 * EE_MEZCLA_BLOQUE; k++)
			nuevo[k] += musica[k] * (g0 + (g[EE_MEZCLA_MUSICA] - g0) * (float)(k / 2) *
				(1.0f / EE_MEZCLA_BLOQUE));
	}
	memcpy(m->volumen_ahora, g, sizeof g);
	for (k = 0; k < 2 * EE_MEZCLA_BLOQUE; k++) {
		float v = fabsf(nuevo[k]);

		pico = v > pico ? v : pico;
	}
	m->pico = pico > m->pico ? pico : m->pico;
	pide = pico > EE_MEZCLA_TECHO ? EE_MEZCLA_TECHO / pico : 1.0f;
	/* en la frontera entre los dos bloques vale la menor de las que piden: dentro de cada
	 * uno la ganancia va en linea recta y nunca pasa de la suya */
	siguiente = pide < m->pide ? pide : m->pide;
	tope = m->ganancia + paso / RECUPERA;
	siguiente = siguiente < tope ? siguiente : tope;
	for (k = 0; k < 2 * EE_MEZCLA_BLOQUE; k++) {
		float u = (float)(k / 2) * (1.0f / EE_MEZCLA_BLOQUE);
		float v = m->espera[k] * (m->ganancia + (siguiente - m->ganancia) * u);

		v = v > 32767.0f ? 32767.0f : v < -32767.0f ? -32767.0f : v;
		m->salida[k] = (int16_t)(v >= 0.0f ? v + 0.5f : v - 0.5f);
	}
	memcpy(m->espera, nuevo, sizeof nuevo);
	m->pide = pide;
	m->ganancia = siguiente;
	m->leidos = 0;
}

void ee_mezclador_mezcla(ee_mezclador *m, int16_t *salida, int cuadros)
{
	while (cuadros > 0) {
		int n = EE_MEZCLA_BLOQUE - m->leidos;

		if (!n) {
			produce(m);
			n = EE_MEZCLA_BLOQUE;
		}
		n = n < cuadros ? n : cuadros;
		memcpy(salida, m->salida + 2 * m->leidos, (size_t)n * 2 * sizeof *salida);
		m->leidos += n;
		salida += 2 * n;
		cuadros -= n;
	}
}
