/* SPDX-License-Identifier: GPL-3.0-only */
/* Los arboles y demas objetos fijos del mapa por zonas, para dibujar sin repasarlos todos: en
 * los mapas grandes hay cientos de miles y en la pantalla caben unos pocos. Las zonas se
 * descartan con las mismas cuentas que cada objeto y con holgura, asi que lo que se dibuja y
 * su orden no cambian. */
#include "ee-play.h"

#include "ee/ee.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define LADO_ZONA 16
#define HOLGURA 0.25f /* celdas, por el redondeo */

struct play_zonas {
	int ancho, alto;
	uint32_t *desde;      /* donde empieza cada zona en `ids` */
	uint32_t *ids;
	float (*z)[2];        /* alturas minima y maxima de lo que hay en cada una */
	uint32_t *clases;     /* los object_id distintos, por orden de aparicion */
	size_t n_clases;
	uint64_t *marcas;     /* un bit por objeto: los que hay que mirar */
	size_t palabras;
};

static size_t zona_de(const play_zonas *q, const play_object *o)
{
	return (size_t)((int)o->y / LADO_ZONA) * (size_t)q->ancho + (size_t)((int)o->x / LADO_ZONA);
}

void zonas_libera(play_game *g)
{
	if (!g->zonas)
		return;
	free(g->zonas->desde);
	free(g->zonas->ids);
	free(g->zonas->z);
	free(g->zonas->clases);
	free(g->zonas->marcas);
	free(g->zonas);
	g->zonas = NULL;
}

/* Los objetos estan siempre dentro del terreno: lo mira carga_fuentes. */
void zonas_prepara(play_game *g)
{
	play_zonas *q;
	size_t i, k, n = g->n_objects, zonas;

	zonas_libera(g);
	q = g->zonas = (play_zonas *)ee_calloc(1, sizeof *q);
	q->ancho = (int)g->terrain.width / LADO_ZONA + 1;
	q->alto = (int)g->terrain.height / LADO_ZONA + 1;
	zonas = (size_t)q->ancho * (size_t)q->alto;
	q->desde = (uint32_t *)ee_calloc(zonas + 2, sizeof *q->desde);
	q->ids = (uint32_t *)ee_malloc((n + 1) * sizeof *q->ids);
	q->z = (float (*)[2])ee_calloc(zonas, sizeof *q->z);
	q->palabras = n / 64 + 1;
	q->marcas = (uint64_t *)ee_calloc(q->palabras, sizeof *q->marcas);
	for (i = 0; i < n; i++)
		q->desde[zona_de(q, &g->objects[i]) + 2]++;
	for (i = 2; i < zonas + 2; i++)
		q->desde[i] += q->desde[i - 1];
	for (i = 0; i < n; i++) {
		const play_object *o = &g->objects[i];
		size_t zona = zona_de(q, o);
		float z = altura_xy(&g->terrain, o->x, o->y);
		uint32_t donde = q->desde[zona + 1]++;

		q->z[zona][0] = donde == q->desde[zona] ? z : fminf(q->z[zona][0], z);
		q->z[zona][1] = donde == q->desde[zona] ? z : fmaxf(q->z[zona][1], z);
		q->ids[donde] = (uint32_t)i;
		for (k = 0; k < q->n_clases && q->clases[k] != o->object_id; k++)
			;
		if (k == q->n_clases) {
			q->clases = (uint32_t *)ee_realloc(q->clases, (k + 1) * sizeof *q->clases);
			q->clases[q->n_clases++] = o->object_id;
		}
	}
}

float zonas_radio(play_game *g)
{
	const play_zonas *q = g->zonas;
	float radio = 0.0f;
	size_t k;

	for (k = 0; q && k < q->n_clases; k++) {
		const play_model *pm = modelo_de(g, q->clases[k]);

		if (pm)
			radio = fmaxf(radio, pm->radius * escala_modelo(g, q->clases[k], 1) *
				(pm->por_origen ? 2.0f : 1.0f));
	}
	return radio;
}

/* Lo mas que llega a valer en la caja a*x + b*y + c*z + d. */
static float mayor_en(const float centro[3], const float medio[3], const float p[4])
{
	return p[0] * centro[0] + p[1] * centro[1] + p[2] * centro[2] + p[3] +
		fabsf(p[0]) * medio[0] + fabsf(p[1]) * medio[1] + fabsf(p[2]) * medio[2];
}

/* 0 si `encuadra` descarta cualquier esfera de ese radio con el centro en la caja: cada una de
 * sus condiciones, multiplicada por la distancia, es un plano. */
static int puede_verse(const play_view *v, const float centro[3], const float medio[3],
		float radio)
{
	float cx[4], cy[4], cw[4], p[4], mas = radio * v->focal_px;
	int k, lado;

	for (k = 0; k < 4; k++) {
		cx[k] = v->proj.m[0] * v->view.m[k];
		cy[k] = v->proj.m[5] * v->view.m[4 + k] + v->proj.m[6] * v->view.m[8 + k];
		cw[k] = -v->view.m[8 + k];
	}
	if (mayor_en(centro, medio, cw) <= 0.0f)
		return 0;
	for (lado = -1; lado <= 1; lado += 2) {
		for (k = 0; k < 4; k++)
			p[k] = 0.5f * (float)v->w * (cw[k] + (float)lado * cx[k]);
		if (mayor_en(centro, medio, p) + mas < 0.0f)
			return 0;
		for (k = 0; k < 4; k++)
			p[k] = 0.5f * (float)v->h * (cw[k] + (float)lado * cy[k]);
		if (mayor_en(centro, medio, p) + mas < 0.0f)
			return 0;
	}
	return 1;
}

void zonas_marca(const play_game *g, const play_view *v, const ee_sombras *s, float radio)
{
	play_zonas *q = g->zonas;
	int i, j;

	if (!q)
		return;
	memset(q->marcas, 0, q->palabras * sizeof *q->marcas);
	for (j = 0; j < q->alto; j++)
		for (i = 0; i < q->ancho; i++) {
			size_t zona = (size_t)j * (size_t)q->ancho + (size_t)i;
			uint32_t k = q->desde[zona], fin = q->desde[zona + 1];
			float centro[3], medio[3], alto;

			if (k == fin)
				continue;
			centro[0] = ((float)i + 0.5f) * (float)LADO_ZONA;
			centro[1] = ((float)j + 0.5f) * (float)LADO_ZONA;
			medio[0] = medio[1] = 0.5f * (float)LADO_ZONA + HOLGURA;
			/* los modelos se miran a media altura */
			alto = q->z[zona][1] + 0.5f * radio;
			centro[2] = 0.5f * (q->z[zona][0] + alto);
			medio[2] = 0.5f * (alto - q->z[zona][0]) + HOLGURA;
			if (s ? !ee_sombras_toca(s, centro[0], centro[1], centro[2],
				radio + fmaxf(medio[0], medio[2])) :
				!puede_verse(v, centro, medio, radio + HOLGURA))
				continue;
			for (; k < fin; k++)
				q->marcas[q->ids[k] / 64] |= (uint64_t)1 << (q->ids[k] % 64);
		}
}

size_t zonas_sigue(const play_game *g, size_t i)
{
	const play_zonas *q = g->zonas;
	size_t palabra = i / 64;
	uint64_t resto;

	if (!q)
		return i < g->n_objects ? i : g->n_objects;
	if (palabra >= q->palabras)
		return g->n_objects;
	resto = q->marcas[palabra] >> (i % 64) << (i % 64);
	while (!resto) {
		if (++palabra >= q->palabras)
			return g->n_objects;
		resto = q->marcas[palabra];
	}
	i = palabra * 64;
	while (!(resto & 0xff)) {
		resto >>= 8;
		i += 8;
	}
	while (!(resto & 1)) {
		resto >>= 1;
		i++;
	}
	return i;
}
