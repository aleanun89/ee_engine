/* SPDX-License-Identifier: GPL-3.0-only */
/* Partida de campana en ee-play; ver ee-play-campana.h y docs/CAMPANAS.md.
 *
 * El guion corre dentro de la partida y deja sucesos en una rueda; campana_avanza los recoge.
 * Los tiempos de lo que se ensena van con el reloj de verdad, no con el de la partida, que en una
 * cinematica puede ir mas despacio. Lo que tarda la camara y a que distancia se pone no esta en
 * los datos: son valores propios, contrastados con lo que deja cada guion entre un plano y el
 * siguiente. */
#include "ee-play-campana.h"
#include "ee-play-efectos.h"
#include "ee-play-sonido.h"
#include "ee-play-translucidos.h"
#include "ee-play-trucos.h"

#include "ee/campana.h"
#include "ee/ee.h"
#include "ee/mision.h"
#include "ee/mp3.h"
#include "ee/sonidos.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define CHARLAS 6
#define BENGALAS 8
#define CAMINO 24          /* marcadores de una misma toma */
#define FUNDIDO_S 3.0f     /* lo que dice el manual del editor */
#define ARRANQUE_S 1.2f    /* a oscuras: es cuando el guion mira por primera vez */
#define BENGALA_S 12.0f
#define TEXTO_S 10.0f      /* lo que se ve un cambio de los objetivos */
#define MARCADOR_CAMARA 359u
#define CIELO 0x8fb0c8u
#define VOZ_CUADROS_MAX (44100u * 600u)

enum { HOJA_OBJETIVOS, HOJA_PISTAS, HOJA_HISTORIA, HOJA_MENSAJES, HOJAS };

typedef struct {
	float ojo[3], hacia[3]; /* donde esta y hacia donde mira, de largo 1 */
} plano;

/* Un marcador de camara del escenario, que el motor de la partida no sabe hacia donde mira. */
typedef struct {
	uint32_t ref;
	plano p;
	int sin_rumbo; /* solo marca un sitio */
} marcador;

typedef struct {
	const char *texto;
	float queda;
} linea;

struct play_campana {
	ee_guion guion;
	ee_ssa archivo;
	int con_archivo;
	marcador *marcadores;
	size_t n_marcadores;
	size_t fuentes_base, objetos_base, fuentes; /* las del mapa, y las que ya tienen objeto */
	unsigned vistos;   /* sucesos recogidos */
	/* Lo que se lee */
	const ee_guion_efecto *dialogo;
	float dialogo_s;
	uint32_t habla;    /* el objeto del retrato, o 0 */
	linea charla[CHARLAS];
	int n_charlas;
	uint32_t *mensajes;
	size_t n_mensajes, caben_mensajes;
	int nuevo;         /* hay objetivos sin leer */
	int hoja;          /* 0 cerrado; si no, HOJA_* + 1 */
	int salta, alto_hoja, alto_visto; /* en pixeles */
	char *texto_hoja;
	int escribe;
	char escrito[80];
	/* Camara */
	int cine, saltada;
	float antes_x, antes_y;
	plano camino[CAMINO];
	float tramo[CAMINO]; /* segundos hasta llegar a cada uno */
	int n_camino, va;
	float va_s;
	int mira, con;       /* a quien sigue la mirada y a quien acompana el ojo, o -1 */
	int con_mira;        /* se mira a un sitio, y no hacia donde diga el plano */
	float mira_en[3], con_desde[3];
	plano ahora;
	/* Fuera de las cinematicas, la de siempre se acerca poco a poco */
	int viaja;
	float viaja_x, viaja_y, viaja_s, puesta_x, puesta_y;
	float negro, negro_va; /* de 0 a 1, y cuanto cambia por segundo */
	struct {
		float x, y, queda;
	} bengala[BENGALAS];
};

/* ---------------------------------------------------------- abrir y cerrar */

static void lee_marcadores(play_game *g, play_campana *c)
{
	ee_scn_unidad *u = NULL;
	size_t n = 0, i;

	if (ee_scn_get_units(&g->scenario, &u, &n) != 0)
		return;
	c->marcadores = (marcador *)ee_calloc(n ? n : 1, sizeof *c->marcadores);
	for (i = 0; i < n; i++) {
		const ee_scn_player_object *o = &u[i].o;
		marcador *k = &c->marcadores[c->n_marcadores];
		float suelo, largo, *d = k->p.hacia;

		if (o->object_id != MARCADOR_CAMARA || u[i].fuera)
			continue;
		k->ref = (uint32_t)o->player << 24 | (o->serial & 0xffffffu);
		ee_scn_world_to_cell(&g->terrain, o->x, o->y, &k->p.ojo[0], &k->p.ojo[1]);
		suelo = ee_scn_height_at(&g->terrain, k->p.ojo[0], k->p.ojo[1]);
		k->p.ojo[2] = suelo + EE_SK_CELDA_JUEGO * (o->z - suelo);
		/* la segunda columna es hacia donde mira, pasada del marco del juego a la rejilla */
		d[0] = 0.5f * (o->rot[1] + o->rot[4]);
		d[1] = 0.5f * (o->rot[4] - o->rot[1]);
		d[2] = EE_SK_CELDA_JUEGO * o->rot[7];
		largo = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
		k->sin_rumbo = !(largo > 0.01f) || (o->rot[0] > 0.9999f && o->rot[4] > 0.9999f &&
			o->rot[8] > 0.9999f);
		if (largo > 0.01f) {
			d[0] /= largo;
			d[1] /= largo;
			d[2] /= largo;
		}
		c->n_marcadores++;
	}
	free(u);
}

int campana_abre(play_game *g, const char *archivo, char *error, size_t n)
{
	play_campana *c = (play_campana *)ee_calloc(1, sizeof *c);
	int hay = ee_guion_de_escenario(&g->scenario, &c->guion, error, n);

	if (hay != 1) {
		if (!hay)
			snprintf(error, n, "este escenario no trae guion");
		free(c);
		return -1;
	}
	c->con_archivo = archivo && ee_ssa_open(&c->archivo, archivo) == 0;
	c->fuentes_base = g->n_resources;
	c->objetos_base = g->n_objects;
	c->mira = c->con = -1;
	lee_marcadores(g, c);
	g->campana = c;
	return 0;
}

void campana_cierra(play_game *g)
{
	play_campana *c = g->campana;

	if (!c)
		return;
	sonido_voz(NULL, CAMPANA_VOZ);
	sonido_voz(NULL, CAMPANA_RUIDO);
	ee_guion_libera(&c->guion);
	if (c->con_archivo)
		ee_ssa_close(&c->archivo);
	free(c->marcadores);
	free(c->mensajes);
	free(c->texto_hoja);
	free(c);
	g->campana = NULL;
}

const ee_guion *campana_guion(const play_game *g)
{
	return g->campana ? &g->campana->guion : NULL;
}

int campana_reparte(play_game *g)
{
	return ee_mision_reparte(&g->scenario, &g->campana->guion, &g->reparto);
}

int campana_pon(play_game *g)
{
	return ee_mision_pon(&g->skirmish, &g->scenario, &g->campana->guion, &g->reparto,
		g->dificultad, 1u);
}

/* Las fuentes que han nacido despues (los animales que caen) se dibujan y se eligen como las del
 * mapa. */
static void pon_fuentes(play_game *g)
{
	play_campana *c = g->campana;
	const ee_sk_match *m = &g->skirmish;
	size_t mas;

	if (c->fuentes >= m->n_sources)
		return;
	mas = m->n_sources - c->fuentes;
	g->resources = (play_resource *)ee_realloc(g->resources, (g->n_resources + mas) *
		sizeof *g->resources);
	g->objects = (play_object *)ee_realloc(g->objects, (g->n_objects + mas) * sizeof *g->objects);
	if (g->objeto_dibujado) {
		g->objeto_dibujado = (unsigned char *)ee_realloc(g->objeto_dibujado, g->n_objects + mas + 1);
		memset(g->objeto_dibujado + g->n_objects, 0, mas + 1);
	}
	for (; c->fuentes < m->n_sources; c->fuentes++) {
		const ee_sk_source *s = &m->sources[c->fuentes];
		play_resource *r = &g->resources[g->n_resources];
		play_object *o = &g->objects[g->n_objects++];

		r->object_id = o->object_id = s->object_id;
		r->resource_type = s->resource_type;
		r->x = o->x = s->x;
		r->y = o->y = s->y;
		r->initial = r->remaining = s->remaining;
		o->resource = (int)g->n_resources++;
	}
	zonas_prepara(g);
}

void campana_empieza(play_game *g)
{
	play_campana *c = g->campana;
	const ee_sk_guion *q = g->skirmish.guion;

	if (!c || !q)
		return;
	g->n_resources = c->fuentes_base;
	g->n_objects = c->objetos_base;
	c->fuentes = c->fuentes_base;
	zonas_prepara(g);
	pon_fuentes(g);
	c->vistos = q->n_sucesos;
	c->dialogo = NULL;
	c->n_charlas = 0;
	c->n_mensajes = 0;
	c->hoja = c->nuevo = c->escribe = 0;
	c->cine = q->cine != 0;
	c->saltada = 0;
	c->n_camino = c->va = 0;
	c->mira = c->con = -1;
	c->viaja = 0;
	c->antes_x = g->center_x;
	c->antes_y = g->center_y;
	c->negro = g->skirmish.time < 0.05f ? 1.0f : 0.0f;
	c->negro_va = 0.0f;
	memset(c->bengala, 0, sizeof c->bengala);
	sonido_voz(NULL, CAMPANA_VOZ);
	sonido_voz(NULL, CAMPANA_RUIDO);
}

/* ---------------------------------------------------------------- sonido */

typedef struct {
	const unsigned char *p;
	size_t queda;
} trozo;

static size_t da_trozo(void *datos, void *destino, size_t n)
{
	trozo *t = (trozo *)datos;

	n = n < t->queda ? n : t->queda;
	memcpy(destino, t->p, n);
	t->p += n;
	t->queda -= n;
	return n;
}

static int decodifica_mp3(const void *datos, size_t tam, ee_audio *a)
{
	trozo t;
	ee_mp3 *d;
	int16_t *v = NULL;
	size_t n = 0, caben = 0;
	uint32_t frecuencia = 0;
	int k;

	t.p = (const unsigned char *)datos;
	t.queda = tam;
	d = ee_mp3_abre(da_trozo, &t);
	while (d && n < VOZ_CUADROS_MAX) {
		if (caben < n + EE_MP3_CUADROS) {
			caben = 2 * caben + 64 * EE_MP3_CUADROS;
			v = (int16_t *)ee_realloc(v, caben * 2 * sizeof *v);
		}
		k = ee_mp3_lee(d, v + 2 * n, &frecuencia);
		if (k <= 0)
			break;
		n += (size_t)k;
	}
	if (d)
		ee_mp3_cierra(d);
	memset(a, 0, sizeof *a);
	if (!n || !frecuencia) {
		free(v);
		return -1;
	}
	a->muestras = v;
	a->cuadros = (uint32_t)n;
	a->frecuencia = frecuencia;
	a->canales = 2;
	a->bits = 16;
	return 0;
}

int campana_suena(ee_ssa *archivo, ee_ssa *datos, const char *nombre, int cual, float *segundos)
{
	static const char *const extension[2] = { ".mp3", ".wav" };
	ee_audio a;
	void *v = NULL;
	size_t n = 0, i;
	int k, indice = -1, rc = -1;
	char ruta[160];

	*segundos = 0.0f;
	if (!nombre || !nombre[0] || nombre[0] == '<')
		return 0;
	for (k = 0; k < 2 && archivo && indice < 0; k++)
		indice = ee_campana_entrada(archivo, "sounds", nombre, extension[k]);
	if (indice < 0 && datos) {
		const char *punto = strrchr(nombre, '.');

		archivo = datos;
		snprintf(ruta, sizeof ruta, "sounds/%.*s.wav", (int)(punto ? punto - nombre :
			(ptrdiff_t)strlen(nombre)), nombre);
		for (i = 0; ruta[i]; i++)
			if (ruta[i] >= 'A' && ruta[i] <= 'Z')
				ruta[i] = (char)(ruta[i] + 32);
		indice = ee_ssa_find(datos, ruta);
	}
	if (indice < 0 || ee_ssa_read(archivo, (uint32_t)indice, &v, &n) != 0)
		return 0;
	memset(&a, 0, sizeof a);
	rc = n > 4 && !memcmp(v, "RIFF", 4) ? ee_wav_decodifica(v, n, &a) : decodifica_mp3(v, n, &a);
	free(v);
	if (rc != 0 || !a.frecuencia)
		return 0;
	*segundos = (float)a.cuadros / (float)a.frecuencia;
	sonido_voz(&a, cual); /* se queda con las muestras */
	return 1;
}

static float suena(play_game *g, const char *nombre, int cual)
{
	float segundos;

	(void)campana_suena(g->campana->con_archivo ? &g->campana->archivo : NULL,
		g->assets_open ? &g->assets : NULL, nombre, cual, &segundos);
	return segundos;
}

/* ---------------------------------------------------------------- camara */

static float limita(float v, float a, float b)
{
	return v < a ? a : v > b ? b : v;
}

static void normaliza(float d[3], const float si_no[3])
{
	float largo = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
	int k;

	for (k = 0; k < 3; k++)
		d[k] = largo > 1.0e-4f ? d[k] / largo : si_no[k];
	/* en vertical no habria arriba ni abajo */
	if (d[2] > 0.985f || d[2] < -0.985f) {
		d[2] = d[2] > 0.0f ? 0.985f : -0.985f;
		if (d[0] * d[0] + d[1] * d[1] < 1.0e-6f)
			d[1] = 0.17f;
	}
}

static void plano_normal(const play_game *g, plano *p)
{
	p->ojo[0] = g->center_x;
	p->ojo[1] = g->center_y - g->distance * 0.70710678f;
	p->ojo[2] = g->distance * 0.70710678f;
	p->hacia[0] = 0.0f;
	p->hacia[1] = 0.70710678f;
	p->hacia[2] = -0.70710678f;
}

/* Lo que abulta una entidad, para no meterle la camara dentro. */
static float bulto(const play_game *g, int entidad)
{
	const ee_sk_match *m = &g->skirmish;
	ee_sk_footprint f;

	if (entidad < 0 || (size_t)entidad >= m->n_entities || !m->entities[entidad].building)
		return 0.3f;
	ee_sk_footprint_of(m, &m->entities[entidad], &f);
	return fmaxf(0.3f, fmaxf(f.medio_a, f.medio_b));
}

/* Donde se mira a una entidad, o a un sitio: a media altura. */
static void punto_mirado(const play_game *g, int entidad, float x, float y, float p[3])
{
	const ee_sk_match *m = &g->skirmish;

	if (entidad >= 0 && (size_t)entidad < m->n_entities && m->entities[entidad].alive) {
		x = m->entities[entidad].x;
		y = m->entities[entidad].y;
	}
	p[0] = x;
	p[1] = y;
	p[2] = altura_xy(&g->terrain, x, y) + 0.8f * bulto(g, entidad);
	if (entidad >= 0 && (size_t)entidad < m->n_entities)
		p[2] += m->entities[entidad].altura;
}

/* El ojo cerca de `p`, mirandolo desde el lado de `rumbo` (hacia donde mira). El acercamiento va
 * de -50, a ras de suelo mirando al cielo, a 50, un plano general; 0 es de cerca. */
static void plano_de(const play_game *g, const float p[3], const float rumbo[3], float bulto_p,
		int acerca, plano *s)
{
	float k = limita(0.02f * (float)acerca, 0.0f, 1.0f), cielo = limita(-0.02f * (float)acerca, 0.0f, 1.0f);
	float angulo = (8.0f + 42.0f * k) * EE_PLAY_PI / 180.0f;
	float lejos = 1.6f + 2.4f * bulto_p + 24.0f * k * sqrtf(k + 0.05f);
	float plano_largo = sqrtf(rumbo[0] * rumbo[0] + rumbo[1] * rumbo[1]);
	float rx = plano_largo > 0.01f ? rumbo[0] / plano_largo : 0.0f;
	float ry = plano_largo > 0.01f ? rumbo[1] / plano_largo : 1.0f;
	static const float norte[3] = { 0.0f, 1.0f, 0.0f };
	int j;

	(void)g;
	s->ojo[0] = p[0] - rx * lejos * cosf(angulo);
	s->ojo[1] = p[1] - ry * lejos * cosf(angulo);
	s->ojo[2] = p[2] + lejos * sinf(angulo);
	for (j = 0; j < 3; j++)
		s->hacia[j] = p[j] - s->ojo[j];
	normaliza(s->hacia, norte);
	s->hacia[2] += cielo;
	normaliza(s->hacia, norte);
}

static const marcador *marcador_de(const play_campana *c, uint32_t ref)
{
	size_t i;

	for (i = 0; i < c->n_marcadores; i++)
		if (c->marcadores[i].ref == ref)
			return &c->marcadores[i];
	return NULL;
}

static float separa(const float a[3], const float b[3])
{
	float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];

	return sqrtf(dx * dx + dy * dy + dz * dz);
}

/* Lo que tarda la camara en ir: con 99, la que menos corre. Valor propio: con el, tres de cada
 * cuatro vuelos de las campanas acaban antes de que el guion mande el siguiente. */
static float segundos_de_vuelo(int velocidad, float celdas)
{
	return velocidad <= 0 ? 0.0f : limita(0.04f * (float)velocidad * celdas / EE_SK_CELDA_JUEGO,
		0.4f, 60.0f);
}

/* Donde cae la mirada de un plano en el suelo. */
static void suelo_mirado(const play_game *g, const plano *p, float *x, float *y)
{
	float alto = p->ojo[2] - altura_xy(&g->terrain, p->ojo[0], p->ojo[1]);
	float t = p->hacia[2] < -0.03f ? limita(alto / -p->hacia[2], 0.0f, 30.0f) : 6.0f;

	*x = limita(p->ojo[0] + t * p->hacia[0], 0.0f, (float)g->terrain.width);
	*y = limita(p->ojo[1] + t * p->hacia[1], 0.0f, (float)g->terrain.height);
}

/* Fuera de una cinematica: solo lleva la de siempre a un sitio. */
static void lleva_la_normal(play_game *g, float x, float y, float segundos)
{
	play_campana *c = g->campana;

	c->viaja = segundos > 0.0f;
	c->viaja_x = x;
	c->viaja_y = y;
	c->viaja_s = fminf(segundos, 3.0f);
	if (!c->viaja) {
		g->center_x = x;
		g->center_y = y;
	}
	c->puesta_x = g->center_x;
	c->puesta_y = g->center_y;
}

static void mueve_camara(play_game *g, const ee_sg_suceso *s, const ee_guion_efecto *e)
{
	play_campana *c = g->campana;
	const ee_guion_objeto *o = !e->camara_en_zona && e->objeto_camara ?
		&c->guion.objetos[e->objeto_camara - 1] : NULL;
	int k, n = 0, acerca = e->camara_zoom ? (int)e->camara_zoom - 51 : 12, igual;
	int velocidad = e->camara_velocidad, sin_rumbo = 0;
	float p[3], q[3], rumbo[3], x, y;
	plano meta = c->ahora, camino[CAMINO];
	uint32_t i;

	igual = !e->ia_en_zona && !e->camara_en_zona && e->ia_objeto == e->objeto_camara;
	/* marcadores: la camara es la suya, y con varios pasa por todos */
	for (i = 0; o && i < o->n_refs && n < CAMINO; i++) {
		const marcador *k2 = marcador_de(c, o->refs[i]);

		if (k2) {
			camino[n++] = k2->p;
			sin_rumbo |= k2->sin_rumbo;
		}
	}
	if (n && sin_rumbo) { /* solo es un sitio */
		if (s->x < 0.0f)
			n = 0;
		else if (n > 1)
			n = 1;
	}
	c->con_mira = 0;
	c->mira = c->con = -1;
	if (s->mira_x >= 0.0f && !(igual && n && !sin_rumbo)) {
		c->con_mira = 1;
		c->mira = s->mira;
		punto_mirado(g, s->mira, s->mira_x, s->mira_y, c->mira_en);
	}
	if (n && !sin_rumbo) {
		meta = camino[n - 1];
	} else if (s->x >= 0.0f) {
		float cuanto = bulto(g, s->entidad);

		n = 0;
		punto_mirado(g, s->entidad, s->x, s->y, p);
		for (k = 0; k < 3; k++)
			rumbo[k] = c->ahora.hacia[k];
		if (c->con_mira && !igual) { /* detras de uno, mirando al otro */
			memcpy(q, c->mira_en, sizeof q);
			if (fabsf(q[0] - p[0]) + fabsf(q[1] - p[1]) > 0.5f) {
				rumbo[0] = q[0] - p[0];
				rumbo[1] = q[1] - p[1];
			}
		}
		plano_de(g, p, rumbo, cuanto, acerca, &meta);
		c->con = e->seguir || igual ? s->entidad : -1;
		memcpy(c->con_desde, p, sizeof p);
	} else {
		n = 0; /* gira donde esta */
	}
	if (!ee_sk_guion_cine(&g->skirmish)) {
		if (s->x >= 0.0f && !(n && !sin_rumbo)) {
			x = s->x;
			y = s->y;
		} else if (s->x < 0.0f) {
			return;
		} else {
			suelo_mirado(g, &meta, &x, &y);
		}
		lleva_la_normal(g, x, y, segundos_de_vuelo(velocidad, 10.0f));
		return;
	}
	if (n < 2) {
		c->camino[0] = c->ahora;
		c->camino[1] = meta;
		c->n_camino = 2;
		c->tramo[1] = segundos_de_vuelo(velocidad, fmaxf(3.0f, separa(c->ahora.ojo, meta.ojo)));
	} else { /* salta al primero */
		memcpy(c->camino, camino, (size_t)n * sizeof *camino);
		for (k = 1; k < n; k++)
			c->tramo[k] = segundos_de_vuelo(velocidad, separa(camino[k - 1].ojo, camino[k].ojo));
		c->n_camino = n;
	}
	c->va = 1;
	c->va_s = 0.0f;
}

/* En un dialogo, la camara puede ir a quien habla: de 1 a 10, y 10 es la mas rapida. */
static void mira_al_que_habla(play_game *g, const ee_sg_suceso *s, const ee_guion_efecto *e)
{
	play_campana *c = g->campana;
	const ee_sk_match *m = &g->skirmish;
	float segundos = e->camara_velocidad > 0 ? 0.35f * (float)(11 - (e->camara_velocidad > 10 ? 10 :
		e->camara_velocidad)) : 0.0f, p[3], rumbo[3];

	if (e->camara_velocidad < 0 || s->x < 0.0f)
		return;
	if (!ee_sk_guion_cine(m)) {
		lleva_la_normal(g, s->x, s->y, segundos);
		return;
	}
	punto_mirado(g, s->entidad, s->x, s->y, p);
	memcpy(rumbo, c->ahora.hacia, sizeof rumbo);
	if (s->entidad >= 0 && !m->entities[s->entidad].building) { /* de cara, algo ladeada */
		const ee_sk_entity *h = &m->entities[s->entidad];

		rumbo[0] = -(0.9f * h->dir_x - 0.43f * h->dir_y);
		rumbo[1] = -(0.9f * h->dir_y + 0.43f * h->dir_x);
	}
	c->camino[0] = c->ahora;
	plano_de(g, p, rumbo, bulto(g, s->entidad), 6, &c->camino[1]);
	c->n_camino = 2;
	c->tramo[1] = segundos;
	c->va = 1;
	c->va_s = 0.0f;
	c->con_mira = 1;
	c->mira = c->con = s->entidad;
	memcpy(c->mira_en, p, sizeof p);
	memcpy(c->con_desde, p, sizeof p);
}

static void avanza_camara(play_game *g, float segundos)
{
	static const float norte[3] = { 0.0f, 1.0f, 0.0f };
	play_campana *c = g->campana;
	const plano *a, *b;
	plano p;
	float t, suelo;
	int k;

	if (!c->n_camino) {
		plano_normal(g, &c->ahora);
		return;
	}
	c->va_s += segundos;
	while (c->va < c->n_camino - 1 && c->va_s >= c->tramo[c->va]) {
		c->va_s -= c->tramo[c->va];
		c->va++;
	}
	a = &c->camino[c->va - 1];
	b = &c->camino[c->va];
	t = c->tramo[c->va] > 0.0f ? limita(c->va_s / c->tramo[c->va], 0.0f, 1.0f) : 1.0f;
	/* solo arranca y para despacio en los extremos del recorrido */
	if (c->n_camino == 2)
		t = t * t * (3.0f - 2.0f * t);
	else if (c->va == 1)
		t = t * t * (2.0f - t);
	else if (c->va == c->n_camino - 1)
		t = t + t * t - t * t * t;
	p = *b;
	if (c->con >= 0 && c->va == c->n_camino - 1) {
		float en[3];

		punto_mirado(g, c->con, c->con_desde[0], c->con_desde[1], en);
		if (g->skirmish.entities[c->con].alive)
			for (k = 0; k < 3; k++)
				p.ojo[k] += en[k] - c->con_desde[k];
	}
	if (c->con_mira && c->mira >= 0 && (size_t)c->mira < g->skirmish.n_entities &&
		g->skirmish.entities[c->mira].alive)
		punto_mirado(g, c->mira, c->mira_en[0], c->mira_en[1], c->mira_en);
	if (c->con_mira && c->mira != c->con) {
		for (k = 0; k < 3; k++)
			p.hacia[k] = c->mira_en[k] - p.ojo[k];
		normaliza(p.hacia, norte);
	}
	for (k = 0; k < 3; k++) {
		c->ahora.ojo[k] = a->ojo[k] + t * (p.ojo[k] - a->ojo[k]);
		c->ahora.hacia[k] = a->hacia[k] + t * (p.hacia[k] - a->hacia[k]);
	}
	normaliza(c->ahora.hacia, p.hacia);
	suelo = altura_xy(&g->terrain, c->ahora.ojo[0], c->ahora.ojo[1]) + 0.15f;
	if (c->ahora.ojo[2] < suelo)
		c->ahora.ojo[2] = suelo;
	/* lo que mira a la camara de siempre (sonido, recortes) tiene que saber por donde anda */
	suelo_mirado(g, &c->ahora, &g->center_x, &g->center_y);
}

static void empieza_cine(play_game *g)
{
	play_campana *c = g->campana;

	if (!c->cine) {
		c->antes_x = g->center_x;
		c->antes_y = g->center_y;
	}
	c->cine = 1;
	c->saltada = 0;
	c->viaja = 0;
	c->n_camino = 0;
	c->n_charlas = 0;
	c->con_mira = 0;
	c->mira = c->con = -1;
	plano_normal(g, &c->ahora);
	c->dialogo = NULL;
	sonido_voz(NULL, CAMPANA_VOZ); /* lo que sonara se corta */
	sonido_voz(NULL, CAMPANA_RUIDO);
	translucidos_libera();
	g->recuadro = EE_PLAY_RECUADRO_NO;
	g->traza_muro = g->arrastra_minimapa = 0;
	g->modo_construccion = 0;
	g->modo_marcha = g->modo_poblar = g->modo_investigacion = 0;
}

static void acaba_cine(play_game *g)
{
	play_campana *c = g->campana;

	/* al saltarsela, las tomas que faltaban ya no llegan: se vuelve adonde se estaba */
	if (c->saltada) {
		g->center_x = c->antes_x;
		g->center_y = c->antes_y;
		c->dialogo = NULL;
		sonido_voz(NULL, CAMPANA_VOZ);
		sonido_voz(NULL, CAMPANA_RUIDO);
	}
	c->cine = c->saltada = 0;
	c->n_camino = 0;
	c->negro = 0.0f;
	c->negro_va = 0.0f;
}

int campana_camara(const play_game *g, ee_camera *cam)
{
	const play_campana *c = g->campana;
	int k;

	if (!c || !c->cine || !c->n_camino)
		return 0;
	for (k = 0; k < 3; k++) {
		cam->eye[k] = c->ahora.ojo[k];
		cam->target[k] = c->ahora.ojo[k] + 4.0f * c->ahora.hacia[k];
	}
	cam->up[0] = cam->up[1] = 0.0f;
	cam->up[2] = 1.0f;
	cam->fov_deg = EE_PLAY_FOV;
	cam->near_plane = 0.1f;
	cam->far_plane = 110.0f;
	return 1;
}

uint32_t campana_cielo(const play_game *g)
{
	return g->campana && g->campana->cine && g->campana->n_camino ? CIELO : 0;
}

/* --------------------------------------------------------------- mensajes */

/* Lo que se tarda en leer un texto que no dice cuanto dura. Valor propio. */
static float segundos_de_lectura(const char *texto)
{
	return 2.0f + 0.06f * (float)strlen(texto);
}

static void apunta_mensaje(play_campana *c, uint32_t efecto)
{
	if (c->n_mensajes == c->caben_mensajes) {
		c->caben_mensajes = 2 * c->caben_mensajes + 32;
		c->mensajes = (uint32_t *)ee_realloc(c->mensajes, c->caben_mensajes * sizeof *c->mensajes);
	}
	c->mensajes[c->n_mensajes++] = efecto;
}

static void pon_charla(play_campana *c, const char *texto, float segundos)
{
	if (!texto[0])
		return;
	if (c->n_charlas == CHARLAS)
		memmove(&c->charla[0], &c->charla[1], (size_t)--c->n_charlas * sizeof c->charla[0]);
	c->charla[c->n_charlas].texto = texto;
	c->charla[c->n_charlas++].queda = segundos;
}

static void empieza_dialogo(play_game *g, const ee_sg_suceso *s, const ee_guion_efecto *e)
{
	play_campana *c = g->campana;
	float dura;

	sonido_voz(NULL, CAMPANA_VOZ);
	dura = suena(g, e->sonido, CAMPANA_VOZ) + (float)e->duracion;
	c->dialogo = e->mensaje[0] ? e : NULL;
	c->dialogo_s = dura > 0.0f ? dura : segundos_de_lectura(e->mensaje);
	c->habla = s->entidad >= 0 ? g->skirmish.entities[s->entidad].type_id : 0;
	if (e->mensaje[0])
		apunta_mensaje(c, s->efecto);
	mira_al_que_habla(g, s, e);
}

static void recoge(play_game *g, const ee_sg_suceso *s)
{
	play_campana *c = g->campana;
	const ee_guion_efecto *e = s->efecto ? &c->guion.efectos[s->efecto - 1] : NULL;
	int k, vieja = 0;

	switch (s->que) {
	case EE_SG_DIALOGO:
		empieza_dialogo(g, s, e);
		break;
	case EE_SG_CHARLA:
		if (e->mensaje[0])
			apunta_mensaje(c, s->efecto);
		pon_charla(c, e->mensaje, e->duracion ? (float)e->duracion : segundos_de_lectura(e->mensaje));
		break;
	case EE_SG_TEXTO:
		c->nuevo = 1;
		if (e->anadir && !c->cine)
			pon_charla(c, e->texto, TEXTO_S);
		break;
	case EE_SG_SONIDO:
		(void)suena(g, e->sonido, CAMPANA_RUIDO);
		break;
	case EE_SG_CAMARA:
		mueve_camara(g, s, e);
		break;
	case EE_SG_BENGALA:
		for (k = 1; k < BENGALAS; k++)
			if (c->bengala[k].queda < c->bengala[vieja].queda)
				vieja = k;
		c->bengala[vieja].x = s->x;
		c->bengala[vieja].y = s->y;
		c->bengala[vieja].queda = BENGALA_S;
		break;
	case EE_SG_FUNDIDO_ENTRADA:
		if (c->cine) {
			c->negro = 1.0f;
			c->negro_va = -1.0f / FUNDIDO_S;
		}
		break;
	case EE_SG_FUNDIDO_SALIDA:
		if (c->cine)
			c->negro_va = 1.0f / FUNDIDO_S;
		break;
	case EE_SG_GRAFICO:
		efecto_de_datos(g, (int)e->grafico, s->x, s->y);
		break;
	case EE_SG_CINE_EMPIEZA:
		empieza_cine(g);
		break;
	case EE_SG_CINE_ACABA:
		acaba_cine(g);
		break;
	default:
		break;
	}
}

/* Con el panel del ejercito o el de investigacion abierto, el dialogo espera: van en el mismo
 * sitio. */
static int dialogo_espera(const play_game *g)
{
	return !campana_cine(g) && (g->modo_ejercito || g->modo_investigacion);
}

void campana_avanza(play_game *g, float segundos)
{
	play_campana *c = g->campana;
	const ee_sk_guion *q = g->skirmish.guion;
	int k, n;

	if (!c || !q)
		return;
	if (g->skirmish.n_sources > c->fuentes)
		pon_fuentes(g);
	/* a oscuras hasta que el guion ha podido poner su primera cinematica */
	if (c->negro >= 1.0f && !c->negro_va && !c->cine && g->skirmish.time > ARRANQUE_S)
		c->negro_va = -2.0f;
	if (q->n_sucesos - c->vistos > EE_SG_SUCESOS)
		c->vistos = q->n_sucesos - EE_SG_SUCESOS;
	for (; c->vistos != q->n_sucesos; c->vistos++) {
		ee_sg_suceso s = q->sucesos[c->vistos % EE_SG_SUCESOS];

		recoge(g, &s);
		if (s.que == EE_SG_CINE_EMPIEZA && c->negro >= 1.0f && !c->negro_va)
			c->negro_va = -2.0f; /* salvo que venga detras un fundido */
	}
	if (c->dialogo && !dialogo_espera(g) && (c->dialogo_s -= segundos) <= 0.0f)
		c->dialogo = NULL;
	for (k = n = 0; k < c->n_charlas; k++)
		if ((c->charla[k].queda -= segundos) > 0.0f)
			c->charla[n++] = c->charla[k];
	c->n_charlas = n;
	for (k = 0; k < BENGALAS; k++)
		c->bengala[k].queda -= segundos;
	c->negro = limita(c->negro + c->negro_va * segundos, 0.0f, 1.0f);
	if (c->cine) {
		avanza_camara(g, segundos);
	} else if (c->viaja) {
		/* si el jugador la mueve, manda el */
		if (g->center_x != c->puesta_x || g->center_y != c->puesta_y || segundos >= c->viaja_s) {
			if (g->center_x == c->puesta_x && g->center_y == c->puesta_y) {
				g->center_x = c->viaja_x;
				g->center_y = c->viaja_y;
			}
			c->viaja = 0;
		} else {
			g->center_x += (c->viaja_x - g->center_x) * segundos / c->viaja_s;
			g->center_y += (c->viaja_y - g->center_y) * segundos / c->viaja_s;
			c->viaja_s -= segundos;
			c->puesta_x = g->center_x;
			c->puesta_y = g->center_y;
		}
	}
}

int campana_parada(const play_game *g)
{
	return g->campana && g->campana->hoja;
}

int campana_cine(const play_game *g)
{
	return g->campana && ee_sk_guion_cine(&g->skirmish) > 0.0f;
}

float campana_ritmo(const play_game *g)
{
	float v = g->campana ? ee_sk_guion_cine(&g->skirmish) : 0.0f;

	return v > 0.0f ? v : 1.0f;
}

void campana_entrada(play_game *g)
{
	int elegidas[EE_SK_MAX_ENTITIES];
	size_t i, n = 0;

	if (!g->campana)
		return;
	for (i = 0; i < g->skirmish.n_entities; i++)
		if (g->skirmish.entities[i].alive && g->skirmish.entities[i].selected)
			elegidas[n++] = (int)i;
	/* de lo ajeno se elige una cosa: asi se compra en un taller o se habla con alguien */
	if (!n && ajeno_elegido(g) >= 0)
		elegidas[n++] = g->ajeno_en;
	ee_sk_guion_elegidas(&g->skirmish, elegidas, n);
}

int campana_bengala(const play_game *g, int cual, float *x, float *y)
{
	const play_campana *c = g->campana;
	int k;

	for (k = 0; c && k < BENGALAS; k++)
		if (c->bengala[k].queda > 0.0f && cual-- == 0) {
			*x = c->bengala[k].x;
			*y = c->bengala[k].y;
			return 1;
		}
	return 0;
}

const char *campana_nombre(const play_game *g, int team, uint32_t type_id)
{
	const char *n = ee_sk_guion_nombre(&g->skirmish, team, type_id);

	return n && n[0] ? n : hud_nombre_objeto(&g->skirmish, type_id);
}

float campana_escala(const play_game *g, const ee_sk_entity *e)
{
	const ee_sk_guion *q = g->skirmish.guion;

	return q && e->ficha > 0 && (size_t)e->ficha <= q->n_fichas && q->fichas[e->ficha - 1].escala > 0.0f ?
		q->fichas[e->ficha - 1].escala : 1.0f;
}

int campana_resto(play_game *g, size_t i, play_model **pm, int *fotograma)
{
	const play_campana *c = g->campana;
	const ee_economy_object *o;
	const ee_anim *f;
	int fila = EE_ANIM_MUERTE;

	*fotograma = 0;
	if (!c || i < c->objetos_base || i >= g->n_objects)
		return 0;
	o = ee_economy_get(&g->economy, g->objects[i].object_id);
	if (!o || o->family != 17) /* los animales */
		return 0;
	f = ee_anim_fila(efectos_datos(), o->graphic_id, fila);
	if (!f)
		f = ee_anim_fila(efectos_datos(), o->graphic_id, fila = EE_ANIM_RESTO);
	if (!f || !*pm)
		return 1;
	*pm = modelo_de_fila(g, o->graphic_id, fila, *pm);
	*fotograma = f->inicio + (fila == EE_ANIM_MUERTE ? f->n - 1 : 0);
	if (*fotograma >= (*pm)->node[0].n_frames)
		*fotograma = 0;
	return 1;
}

/* ---------------------------------------------------------------- entrada */

/* Los mensajes que ha habido, el ultimo delante. */
static char *junta_mensajes(const play_campana *c)
{
	size_t i, n = 0, largo = 1;
	char *s;

	for (i = 0; i < c->n_mensajes; i++)
		largo += strlen(c->guion.efectos[c->mensajes[i] - 1].mensaje) + 2;
	s = (char *)ee_malloc(largo);
	for (i = c->n_mensajes; i-- > 0;) {
		const char *t = c->guion.efectos[c->mensajes[i] - 1].mensaje;

		memcpy(s + n, t, strlen(t));
		n += strlen(t);
		if (i) {
			s[n++] = '\n';
			s[n++] = '\n';
		}
	}
	s[n] = '\0';
	return s;
}

static void abre_hoja(play_game *g, int hoja)
{
	static const int texto[HOJAS] = { EE_GX_INSTRUCCIONES, EE_GX_PISTAS, EE_GX_HISTORIA, 0 };
	play_campana *c = g->campana;

	free(c->texto_hoja);
	c->texto_hoja = hoja == HOJA_MENSAJES ? junta_mensajes(c) :
		ee_sk_guion_texto(&g->skirmish, texto[hoja]);
	c->hoja = hoja + 1;
	c->salta = 0;
	if (hoja == HOJA_OBJETIVOS)
		c->nuevo = 0;
	g->recuadro = EE_PLAY_RECUADRO_NO;
	g->arrastra_minimapa = 0;
}

void campana_abre_objetivos(play_game *g)
{
	if (g->campana && g->skirmish.guion && !campana_cine(g))
		abre_hoja(g, HOJA_OBJETIVOS);
}

int campana_escribe(const play_game *g)
{
	return g->campana && g->campana->escribe;
}

static void pasa_texto(play_campana *c, int pixeles)
{
	int tope = c->alto_hoja - c->alto_visto;

	c->salta += pixeles;
	c->salta = c->salta > tope ? tope : c->salta;
	c->salta = c->salta < 0 ? 0 : c->salta;
}

static int salta_cine(play_game *g)
{
	if (!campana_cine(g))
		return 0;
	g->campana->saltada = 1;
	return ee_sk_guion_salta_cine(&g->skirmish);
}

/* Lo escrito en una mision es un truco o algo que espera su guion. */
static void dice(play_game *g, const char *texto)
{
	char respuesta[400];

	if (!trucos_prueba(g, texto, respuesta, sizeof respuesta)) {
		ee_sk_guion_escribe(&g->skirmish, texto);
		return;
	}
	snprintf(g->aviso, sizeof g->aviso, "%.*s", (int)sizeof g->aviso - 1, strchr(respuesta, '\n') ?
		"La lista de trucos est\xe1 en el manual" : respuesta);
	g->aviso_error = 0;
	g->aviso_ms = EE_PLAY_AVISO_MS;
}

int campana_tecla(play_game *g, int tecla)
{
	play_campana *c = g->campana;
	size_t n;

	if (!c || !g->skirmish.guion || resultado_local(g))
		return 0;
	if (campana_cine(g)) {
		if (tecla == EE_PLAY_TECLA_ESC)
			(void)salta_cine(g);
		/* la pausa es del menu; lo demas espera a que acabe */
		return tecla != 'p' && tecla != EE_PLAY_TECLA_F5 && tecla != EE_PLAY_TECLA_F9;
	}
	if (c->escribe) {
		n = strlen(c->escrito);
		if (tecla == EE_PLAY_TECLA_ESC) {
			c->escribe = 0;
		} else if (tecla == EE_PLAY_TECLA_INTRO) {
			if (n)
				dice(g, c->escrito);
			c->escribe = 0;
		} else if (tecla == EE_PLAY_TECLA_BORRA) {
			if (n)
				c->escrito[n - 1] = '\0';
		} else if (tecla >= 32 && tecla < 256 && tecla != EE_PLAY_TECLA_SUPR && n + 1 < sizeof c->escrito) {
			c->escrito[n] = (char)tecla;
			c->escrito[n + 1] = '\0';
		}
		return 1;
	}
	if (c->hoja) {
		switch (tecla) {
		case EE_PLAY_TECLA_ESC: case EE_PLAY_TECLA_F1: case EE_PLAY_TECLA_INTRO: c->hoja = 0; break;
		case EE_PLAY_TECLA_TAB: case EE_PLAY_TECLA_DERECHA: abre_hoja(g, c->hoja % HOJAS); break;
		case EE_PLAY_TECLA_IZQUIERDA: abre_hoja(g, (c->hoja + HOJAS - 2) % HOJAS); break;
		case EE_PLAY_TECLA_ARRIBA: pasa_texto(c, -40); break;
		case EE_PLAY_TECLA_ABAJO: pasa_texto(c, 40); break;
		case EE_PLAY_TECLA_REPAG: pasa_texto(c, -c->alto_visto * 4 / 5); break;
		case EE_PLAY_TECLA_AVPAG: pasa_texto(c, c->alto_visto * 4 / 5); break;
		default: break;
		}
		return 1;
	}
	if (tecla == EE_PLAY_TECLA_F1) {
		abre_hoja(g, HOJA_OBJETIVOS);
		return 1;
	}
	if (tecla == EE_PLAY_TECLA_INTRO) {
		c->escribe = 1;
		c->escrito[0] = '\0';
		return 1;
	}
	return 0;
}

int campana_rueda(play_game *g, int arriba)
{
	if (!g->campana)
		return 0;
	if (g->campana->hoja)
		pasa_texto(g->campana, arriba ? -60 : 60);
	return g->campana->hoja || campana_cine(g);
}

/* ------------------------------------------------------------------ dibujo */

static int uni(const hud_geo *geo, int v)
{
	return (v * geo->escala + 50) / 100;
}

static int letra(const hud_geo *geo)
{
	int v = uni(geo, 10);

	return v > 9 ? v : 9;
}

static int alto_linea(int alto)
{
	return alto * 17 / 10 + 1;
}

/* Las comillas y los puntos suspensivos de Windows-1252, con los que hay en la letra. */
static size_t pon_letra(char *linea, size_t n, unsigned char c)
{
	switch (c) {
	case 0x85: memcpy(linea + n, "...", 3); return n + 3;
	case 0x91: case 0x92: c = '\''; break;
	case 0x93: case 0x94: case 0xab: case 0xbb: c = '"'; break;
	case 0x96: case 0x97: case 0xad: c = '-'; break;
	case '\t': case 0xa0: c = ' '; break;
	default: break;
	}
	if (c >= 32 && !(c >= 0x7f && c < 0xa0))
		linea[n++] = (char)c;
	return n;
}

int campana_parrafo(ee_framebuffer *fb, const hud_zona *z, int alto, uint32_t color, const char *texto,
		int salta)
{
	char linea[512], palabra[128];
	int y = 0, paso = alto_linea(alto), ancho = 0, espacio = hud_ancho_texto(" ", alto, 0), huecos = 0;
	size_t n = 0, k;

	for (;;) {
		int w;

		for (k = 0; *texto && *texto != ' ' && *texto != '\n' && *texto != '\r' && k < sizeof palabra - 4;
			texto++)
			k = pon_letra(palabra, k, (unsigned char)*texto);
		palabra[k] = '\0';
		w = k ? hud_ancho_texto(palabra, alto, 0) : 0;
		if (k && n && (ancho + huecos * espacio + w > z->w || n + k + (size_t)huecos + 1 > sizeof linea)) {
			linea[n] = '\0';
			if (fb && y >= salta && y - salta + paso <= z->h)
				(void)hud_texto(fb, z->x, z->y + y - salta + (paso - alto) / 2, alto, 0, color, linea);
			y += paso;
			n = 0;
			ancho = huecos = 0;
		}
		if (k) {
			for (; huecos > 0; huecos--, ancho += espacio)
				linea[n++] = ' ';
			memcpy(linea + n, palabra, k);
			n += k;
			ancho += w;
		}
		if (*texto == ' ') {
			huecos = huecos < 3 ? huecos + 1 : huecos;
			texto++;
		} else if (*texto == '\n' || *texto == '\r' || !*texto) {
			int fin = !*texto;

			if (*texto == '\r' && texto[1] == '\n')
				texto++;
			linea[n] = '\0';
			if (n && fb && y >= salta && y - salta + paso <= z->h)
				(void)hud_texto(fb, z->x, z->y + y - salta + (paso - alto) / 2, alto, 0, color, linea);
			if (n || !fin)
				y += n ? paso : paso / 2;
			if (fin)
				return y;
			texto++;
			n = 0;
			ancho = huecos = 0;
		}
	}
}

/* Un texto en su recuadro. Devuelve donde acaba. */
static int pinta_nota(ee_framebuffer *fb, const hud_geo *geo, int x, int y, int w, const char *texto,
		uint32_t retrato, const play_game *g, uint32_t borde)
{
	int margen = uni(geo, 9), cara = retrato && miniatura_de(g, retrato) ? uni(geo, 44) : 0, alto;
	hud_zona z;

	z.x = x + margen + (cara ? cara + margen : 0);
	z.y = y + margen - uni(geo, 2);
	z.w = w - (z.x - x) - margen;
	z.h = 1 << 20;
	alto = campana_parrafo(NULL, &z, letra(geo), HUD_TEXTO, texto, 0);
	z.h = alto;
	alto = (alto > cara ? alto : cara) + 2 * margen - uni(geo, 3);
	hud_redondo(fb, x, y, w, alto, uni(geo, 8), HUD_FONDO, 206);
	hud_contorno(fb, x, y, w, alto, uni(geo, 8), 1, borde, borde == HUD_BORDE ? 40 : 130);
	if (cara)
		(void)hud_miniatura(g, fb, retrato, x + margen, y + margen - uni(geo, 1), cara, cara, uni(geo, 5), 0);
	(void)campana_parrafo(fb, &z, letra(geo), HUD_TEXTO, texto, 0);
	return y + alto;
}

static void zona_boton(const hud_geo *geo, hud_zona *z)
{
	z->x = geo->recursos.x + uni(geo, 98); /* a la derecha del de Ejercito */
	z->y = geo->avisos.y;
	z->h = geo->avisos.h;
	z->w = hud_ancho_texto("F1  Objetivos", letra(geo) - 1, 1) + 2 * uni(geo, 9);
}

static void zona_salta(const hud_geo *geo, int w, int h, hud_zona *z)
{
	z->w = hud_ancho_texto("Esc  Saltar", letra(geo) - 1, 1) + 2 * uni(geo, 9);
	z->h = uni(geo, 22);
	z->x = w - geo->margen - z->w;
	z->y = h - geo->margen - z->h;
}

static void pinta_boton(ee_framebuffer *fb, const hud_geo *geo, const hud_zona *z, const char *tecla,
		const char *texto, int brilla)
{
	int alto = letra(geo) - 1, x = z->x + uni(geo, 9), y = z->y + (z->h - alto) / 2;

	hud_redondo(fb, z->x, z->y, z->w, z->h, z->h / 2, brilla ? HUD_RELLENO_ALTO : HUD_FONDO, 214);
	hud_contorno(fb, z->x, z->y, z->w, z->h, z->h / 2, 1, brilla ? HUD_ACENTO : HUD_BORDE,
		brilla ? 220 : 40);
	x = hud_texto(fb, x, y, alto, 1, HUD_ACENTO, tecla);
	(void)hud_texto(fb, x, y, alto, 1, HUD_TEXTO, texto);
}

static const char *const nombre_hoja[HOJAS] = { "Objetivos", "Pistas", "Historia", "Mensajes" };

static void zona_hoja(const hud_geo *geo, int w, int h, hud_zona *z, hud_zona *texto)
{
	int m = uni(geo, 16);

	z->w = w - 4 * geo->margen < uni(geo, 600) ? w - 4 * geo->margen : uni(geo, 600);
	z->h = h - 8 * geo->margen < uni(geo, 440) ? h - 8 * geo->margen : uni(geo, 440);
	z->x = (w - z->w) / 2;
	z->y = (h - z->h) / 2;
	texto->x = z->x + m;
	texto->y = z->y + uni(geo, 48);
	texto->w = z->w - 2 * m - uni(geo, 8);
	texto->h = z->h - uni(geo, 48) - uni(geo, 32);
}

static void zona_pestana(const hud_geo *geo, const hud_zona *z, int k, hud_zona *p)
{
	int m = uni(geo, 12), w = (z->w - 2 * m) / HOJAS;

	p->x = z->x + m + k * w;
	p->y = z->y + uni(geo, 10);
	p->w = w - uni(geo, 4);
	p->h = uni(geo, 26);
}

static void pinta_hoja(const play_game *g, ee_framebuffer *fb, const hud_geo *geo)
{
	play_campana *c = g->campana;
	const char *texto = c->texto_hoja && c->texto_hoja[0] ? c->texto_hoja :
		"No hay nada por ahora.", *pie = "Esc: volver a la partida, que espera";
	int k, alto = letra(geo);
	hud_zona z, t;

	hud_rect(fb, 0, 0, fb->width, fb->height, 0x000000u, 110);
	zona_hoja(geo, fb->width, fb->height, &z, &t);
	hud_redondo(fb, z.x, z.y, z.w, z.h, uni(geo, 12), HUD_FONDO, 244);
	hud_contorno(fb, z.x, z.y, z.w, z.h, uni(geo, 12), 1, HUD_BORDE, 60);
	for (k = 0; k < HOJAS; k++) {
		int esta = c->hoja == k + 1, ancho = hud_ancho_texto(nombre_hoja[k], alto, 1);
		hud_zona p;

		zona_pestana(geo, &z, k, &p);
		hud_redondo(fb, p.x, p.y, p.w, p.h, uni(geo, 6), esta ? HUD_RELLENO_ALTO : HUD_APAGADO, 255);
		(void)hud_texto(fb, p.x + (p.w - ancho) / 2, p.y + (p.h - alto) / 2, alto, 1,
			esta ? HUD_ACENTO : HUD_SUAVE, nombre_hoja[k]);
	}
	c->alto_visto = t.h;
	c->alto_hoja = campana_parrafo(NULL, &t, alto + 1, HUD_TEXTO, texto, 0);
	pasa_texto(c, 0);
	(void)campana_parrafo(fb, &t, alto + 1, HUD_TEXTO, texto, c->salta);
	if (c->alto_hoja > t.h) {
		int w = uni(geo, 4), x = t.x + t.w + uni(geo, 6), largo = t.h * t.h / c->alto_hoja;

		hud_redondo(fb, x, t.y, w, t.h, w / 2, HUD_RELLENO, 255);
		hud_redondo(fb, x, t.y + (int)((int64_t)(t.h - largo) * c->salta / (c->alto_hoja - t.h)), w,
			largo, w / 2, HUD_SUAVE, 255);
	}
	(void)hud_texto(fb, z.x + (z.w - hud_ancho_texto(pie, alto - 1, 0)) / 2, z.y + z.h - uni(geo, 20),
		alto - 1, 0, HUD_SUAVE, pie);
}

int campana_raton(play_game *g, int boton, int mx, int my, int w, int h)
{
	play_campana *c = g->campana;
	hud_geo geo;
	hud_zona z, t;
	int k;

	if (!c || !g->skirmish.guion || resultado_local(g) || !hud_geometria(g, w, h, &geo))
		return 0;
	if (campana_cine(g)) {
		zona_salta(&geo, w, h, &z);
		if (boton == EE_PLAY_BOTON_IZQUIERDO && hud_dentro(&z, mx, my))
			(void)salta_cine(g);
		return 1;
	}
	if (c->hoja) {
		zona_hoja(&geo, w, h, &z, &t);
		for (k = 0; k < HOJAS; k++) {
			hud_zona p;

			zona_pestana(&geo, &z, k, &p);
			if (hud_dentro(&p, mx, my))
				abre_hoja(g, k);
		}
		if (!hud_dentro(&z, mx, my))
			c->hoja = 0;
		sonido_clic();
		return 1;
	}
	zona_boton(&geo, &z);
	if (!hud_dentro(&z, mx, my))
		return 0;
	if (boton == EE_PLAY_BOTON_IZQUIERDO) {
		abre_hoja(g, HOJA_OBJETIVOS);
		sonido_clic();
	}
	return 1;
}

void campana_pinta(play_game *g, ee_framebuffer *fb)
{
	play_campana *c = g->campana;
	int cine, k, y, x, w = fb->width, h = fb->height;
	hud_geo geo;
	hud_zona z;

	if (!c || !g->skirmish.guion)
		return;
	cine = campana_cine(g);
	if (!cine)
		for (k = 0; k < BENGALAS; k++)
			if (c->bengala[k].queda > 0.0f && (g->reloj_ms / 300) % 3)
				aro_terreno(g, fb, c->bengala[k].x, c->bengala[k].y, 0.8f + 0.4f *
					(float)((g->reloj_ms / 300) % 3), 14, 200, HUD_ACENTO, 220);
	if (c->negro > 0.0f)
		hud_rect(fb, 0, 0, w, h, 0x000000u, (int)(255.0f * c->negro + 0.5f));
	if (cine) {
		hud_rect(fb, 0, 0, w, h * 11 / 100, 0x000000u, 255);
		hud_rect(fb, 0, h - h * 11 / 100, w, h * 11 / 100, 0x000000u, 255);
	}
	if (!hud_geometria(g, w, h, &geo))
		return;
	x = geo.recursos.x;
	y = cine ? uni(&geo, 12) : geo.avisos.y;
	if (!cine && !resultado_local(g)) {
		zona_boton(&geo, &z);
		pinta_boton(fb, &geo, &z, "F1  ", "Objetivos", c->nuevo && (g->reloj_ms / 500) % 2);
		x = z.x; /* a la izquierda van las fichas de los grupos */
		y = z.y + z.h + uni(&geo, 8);
	}
	if (c->dialogo && !dialogo_espera(g)) {
		int ancho = w * 64 / 100 < uni(&geo, 540) ? w * 64 / 100 : uni(&geo, 540);

		y = pinta_nota(fb, &geo, (w - ancho) / 2, y, ancho, c->dialogo->mensaje, c->habla, g,
			HUD_ACENTO) + uni(&geo, 8);
	}
	if (cine && y < h * 11 / 100 + uni(&geo, 8))
		y = h * 11 / 100 + uni(&geo, 8);
	for (k = 0; k < c->n_charlas; k++) {
		int ancho = w * 46 / 100 < uni(&geo, 360) ? w * 46 / 100 : uni(&geo, 360);

		if (y > geo.seleccion.y - uni(&geo, 60))
			break;
		y = pinta_nota(fb, &geo, x, y, ancho, c->charla[k].texto, 0, g, HUD_BORDE) + uni(&geo, 5);
	}
	if (cine) {
		zona_salta(&geo, w, h, &z);
		pinta_boton(fb, &geo, &z, "Esc  ", "Saltar", 0);
	}
	if (c->escribe) {
		char linea[128];

		snprintf(linea, sizeof linea, "Decir: %s_", c->escrito);
		z.w = uni(&geo, 420);
		(void)pinta_nota(fb, &geo, (w - z.w) / 2, geo.seleccion.y - uni(&geo, 46), z.w, linea, 0, g,
			HUD_ACENTO);
	}
	if (c->hoja)
		pinta_hoja(g, fb, &geo);
}
