/* SPDX-License-Identifier: GPL-3.0-only */
/* Mejoras de las unidades por puntos: ver ee/mejoras.h. */
#include "ee/mejoras.h"

#include "ee/ee.h"

#include <stdlib.h>
#include <string.h>

/* dbupgrade.dat: contador y filas de 240 bytes, una por clase de unidad. */
#define FILA 240u
#define FILA_PARTES 100u /* flotantes: ataque, vida, velocidad, alcance y las cinco armaduras */
#define FILA_COMBUSTIBLE 140u
#define FILA_NUMERO 224u

/* Por encima de EE_MEJORAS_BASE, por cada par de puntos: lo que pesan y el % de su precio. */
static const int pesos[] = { 12, 10, 8, 5, 3 };
static const int recargos[] = { 120, 140, 160, 180, 200 };
/* % del precio la primera vez que se mejora una estadistica, la segunda y las demas. */
static const int repetida[] = { 100, 150, 200 };

typedef char faltan_pesos_en_mejoras_c[EE_MEJORAS_TOPE - EE_MEJORAS_BASE ==
	2 * (int)(sizeof pesos / sizeof pesos[0]) && sizeof pesos == sizeof recargos ? 1 : -1];

/* Los portaaviones: los dos del mar, el segundo mas duro, y el del espacio. */
static const struct {
	uint32_t objeto;
	float parte;
} blindados[] = { { 126u, 0.15f }, { 127u, 0.25f }, { 755u, 0.15f } };

static void pone_blindaje(ee_economy_db *db)
{
	size_t i;

	for (i = 0; i < sizeof blindados / sizeof blindados[0]; i++)
		if (ee_economy_get(db, blindados[i].objeto)) {
			ee_economy_object *o = &db->objects[blindados[i].objeto];

			o->plating = blindados[i].parte;
			o->upgrade[EE_MEJORA_BLINDAJE] = o->upgrade_row ? EE_BLINDAJE_PUNTO : 0.0f;
		}
}

int ee_mejoras_carga(ee_ssa *archivo, ee_economy_db *db)
{
	int cual = ee_ssa_find(archivo, "db/dbupgrade.dat"), k;
	void *datos = NULL;
	const unsigned char *d;
	size_t bytes = 0;
	uint32_t i, n;

	if (cual < 0 || ee_ssa_read(archivo, (uint32_t)cual, &datos, &bytes) != 0)
		return -1;
	d = (const unsigned char *)datos;
	n = bytes >= 4 ? ee_u32(d) : 0;
	if (!n || (bytes - 4) / FILA < n) {
		free(datos);
		return -1;
	}
	for (i = 0; i < db->n_objects; i++) {
		ee_economy_object *o = &db->objects[i];
		const unsigned char *fila;

		if (!o->upgrade_row || o->upgrade_row >= n)
			continue;
		fila = d + 4 + (size_t)o->upgrade_row * FILA;
		if (ee_u32(fila + FILA_NUMERO) != o->upgrade_row)
			continue;
		for (k = 0; k <= EE_MEJORA_COMBUSTIBLE; k++) {
			uint32_t bits = ee_u32(fila + (k == EE_MEJORA_COMBUSTIBLE ? FILA_COMBUSTIBLE :
				FILA_PARTES + 4u * (uint32_t)k));
			float parte;

			memcpy(&parte, &bits, sizeof parte);
			o->upgrade[k] = parte > 0.0f && parte <= 1.0f ? parte : 0.0f;
		}
	}
	free(datos);
	pone_blindaje(db);
	return 0;
}

void ee_mejoras_libera(ee_mejoras *m)
{
	free(m->lista);
	m->lista = NULL;
	m->n = m->caben = 0;
}

/* Donde esta esa familia en la lista, o donde iria. */
static size_t lugar(const ee_mejoras *m, int equipo, uint32_t familia)
{
	size_t a = 0, b = m->n;

	while (a < b) {
		size_t c = a + (b - a) / 2;
		const ee_mejora *f = &m->lista[c];

		if (f->equipo < equipo || (f->equipo == equipo && f->familia < familia))
			a = c + 1;
		else
			b = c;
	}
	return a;
}

static ee_mejora *busca(const ee_mejoras *m, int equipo, uint32_t familia)
{
	size_t i = m->n ? lugar(m, equipo, familia) : 0;

	return i < m->n && m->lista[i].equipo == equipo && m->lista[i].familia == familia ?
		&m->lista[i] : NULL;
}

const ee_mejora *ee_mejoras_de(const ee_mejoras *m, int equipo, uint32_t familia)
{
	return familia ? busca(m, equipo, familia) : NULL;
}

int ee_mejoras_tope(int modo)
{
	return modo == EE_MEJORAS_CLASICAS ? EE_MEJORAS_BASE : EE_MEJORAS_TOPE;
}

int ee_mejoras_peso(int ordinal)
{
	if (ordinal <= EE_MEJORAS_BASE)
		return EE_MEJORAS_PESO;
	return ordinal <= EE_MEJORAS_TOPE ? pesos[(ordinal - EE_MEJORAS_BASE - 1) / 2] : 0;
}

int ee_mejoras_puntos(const ee_mejora *f)
{
	int k, n = 0;

	for (k = 0; f && k < EE_MEJORA_CUANTAS; k++)
		n += f->puntos[k];
	return n;
}

float ee_mejoras_parte(const ee_mejora *f, int estadistica, float por_punto)
{
	return f ? por_punto * (float)f->peso[estadistica] / (float)EE_MEJORAS_PESO : 0.0f;
}

void ee_mejoras_precio(int modo, const ee_mejora *f, int estadistica, const float coste[7],
		float precio[7])
{
	int ya = f ? f->puntos[estadistica] : 0, ordinal = ee_mejoras_puntos(f) + 1, k;
	int64_t por = estadistica == EE_MEJORA_VIDA ? EE_MEJORAS_PRECIO_VIDA : EE_MEJORAS_PRECIO;
	int64_t entre = 100;

	if (modo != EE_MEJORAS_CLASICAS) {
		por *= repetida[ya < 2 ? ya : 2];
		entre *= 100;
		if (ordinal > EE_MEJORAS_BASE && ordinal <= EE_MEJORAS_TOPE) {
			por *= recargos[(ordinal - EE_MEJORAS_BASE - 1) / 2];
			entre *= 100;
		}
	}
	/* en enteros, redondeado al mas cercano */
	for (k = 0; k < 7; k++)
		precio[k] = (float)(((int64_t)coste[k] * por + entre / 2) / entre);
}

void ee_mejoras_encarece(const ee_mejora *f, float coste[7])
{
	int de_mas = ee_mejoras_puntos(f) - EE_MEJORAS_BASE, k;

	for (k = 0; de_mas > 0 && k < 7; k++)
		coste[k] = (float)(((int64_t)coste[k] * (100 + EE_MEJORAS_ENCARECE * de_mas) + 50) / 100);
}

/* Se acaba la que estaba en marcha. */
static void acaba(ee_mejora *f)
{
	int k = f->en_marcha - 1;

	f->peso[k] += ee_mejoras_peso(ee_mejoras_puntos(f) + 1);
	f->puntos[k]++;
	f->en_marcha = 0;
	f->falta = 0.0f;
	memset(f->pagado, 0, sizeof f->pagado);
}

int ee_mejoras_empieza(ee_mejoras *m, int equipo, uint32_t familia, int estadistica,
		const float precio[7])
{
	ee_mejora *f = busca(m, equipo, familia);

	if (!f) {
		size_t i = lugar(m, equipo, familia);

		if (m->n == m->caben) {
			m->caben = m->caben ? m->caben * 2 : 16;
			m->lista = (ee_mejora *)ee_realloc(m->lista, m->caben * sizeof *m->lista);
		}
		f = &m->lista[i];
		memmove(f + 1, f, (m->n++ - i) * sizeof *f);
		memset(f, 0, sizeof *f);
		f->equipo = equipo;
		f->familia = familia;
	}
	f->en_marcha = estadistica + 1;
	f->falta = EE_MEJORAS_TIEMPO;
	memcpy(f->pagado, precio, sizeof f->pagado);
	if (m->modo != EE_MEJORAS_CLASICAS)
		return 0;
	acaba(f);
	return 1;
}

int ee_mejoras_cancela(ee_mejoras *m, int equipo, uint32_t familia, float pagado[7])
{
	ee_mejora *f = busca(m, equipo, familia);

	if (!f || !f->en_marcha)
		return -1;
	memcpy(pagado, f->pagado, sizeof f->pagado);
	f->en_marcha = 0;
	f->falta = 0.0f;
	memset(f->pagado, 0, sizeof f->pagado);
	return 0;
}

unsigned ee_mejoras_paso(ee_mejoras *m, float dt)
{
	unsigned cambian = 0;
	size_t i;

	for (i = 0; i < m->n; i++) {
		ee_mejora *f = &m->lista[i];

		if (!f->en_marcha)
			continue;
		f->falta -= dt;
		if (f->falta > 0.0f)
			continue;
		acaba(f);
		cambian |= 1u << f->equipo;
	}
	return cambian;
}

int ee_mejoras_vale(int modo, const ee_mejora *f)
{
	int total = ee_mejoras_puntos(f), pesan = 0, deben = 0, k;

	if (!f->familia || total + (f->en_marcha > 0) > ee_mejoras_tope(modo))
		return 0;
	for (k = 0; k < EE_MEJORA_CUANTAS; k++) {
		if (f->puntos[k] + (f->en_marcha == k + 1) > EE_MEJORAS_POR_ESTADISTICA ||
			f->peso[k] > f->puntos[k] * EE_MEJORAS_PESO)
			return 0;
		pesan += f->peso[k];
	}
	for (k = 1; k <= total; k++)
		deben += ee_mejoras_peso(k);
	return pesan == deben;
}
