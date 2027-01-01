/* SPDX-License-Identifier: GPL-3.0-only */
/* Animaciones, proyectiles, explosiones y caidos de ee-play; ver ee-play-efectos.h. Lo que
 * sale de los datos y lo que es suposicion esta en docs/ANIMACIONES.md. */
#include "ee-play-efectos.h"
#include "ee-play-navega.h"
#include "ee-play-gpu.h"
#include "ee/gpu.h"
#include "ee-play-escena.h"
#include "ee-play-religion.h"
#include "ee/ee.h"
#include "ee/sst.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "ee-play-nuclear.h"

/* Los modelos de unidad se dibujan mayores que en los datos (ver escala_modelo): los
 * tamanos de los efectos, que van en celdas del juego, crecen en parte con ellos. */
#define TAMANO_EFECTO (1.4f * EE_SK_CELDA_JUEGO)
/* El fuego y el humo, menos: en la grabacion del juego una explosion mide algo menos que el
 * avion que cae (ajuste a ojo). */
#define TAMANO_FUEGO (0.75f * EE_SK_CELDA_JUEGO)
/* Celdas por segundo por unidad de velocidad de un proyectil: la misma escala que las
 * unidades de tierra a su paso normal, asi una flecha es 3,6 veces mas rapida que un
 * ciudadano, como en los datos. */
#define VELOCIDAD_PROYECTIL 3.0f
#define VELOCIDAD_RAYO 25.0f
#define VELOCIDAD_GRANADA 12.0f
#define GRAVEDAD 3.0f
#define HUMO_TOPE 3.0f        /* segundos; en los datos dura hasta 20 */
#define CUERPO_SEGUNDOS 8.0f  /* lo que queda un cuerpo en el suelo */
#define HUNDE_SEGUNDOS 1.5f   /* lo que tarda en irse */
#define DERRUMBE_SEGUNDOS 1.6f
#define ESTELA_TOPE 28
#define NIVELES_EFECTO 6
#define EFECTO_PARTICULAS 48 /* las que suelta un impacto, como mucho */
#define SPRITE_FOTOGRAMAS 16

typedef struct {
	uint32_t tipo;
	uint32_t grafico;
	int equipo;
	unsigned char vivo, visto, estado, obra;
	signed char fila;
	float x, y, altura, dir_x, dir_y;
	float vx, vy;    /* celdas por segundo en el ultimo paso */
	float desde;     /* cuando empezo esta accion */
	float fase;      /* de andar, en fotogramas, al acabar el ultimo paso */
	float ritmo;     /* fotogramas por segundo */
	int disparos;    /* los hechos en esta accion */
	int bombas;      /* las que le quedaban a un avion B */
	float ultimo;    /* cuando fue el ultimo */
	float periodo;
} play_visto;

typedef struct {
	float t0, dura, fin;  /* sale, lo que tarda y cuando se borra (con su estela) */
	float de[3], a[3];
	int blanco;           /* entidad a la que sigue, o -1 */
	uint32_t blanco_tipo;
	const play_model *pm;
	float escala;
	int estela, impacto, envuelto;
	unsigned char arco, cae, suma, ha_dado, sangra;
	unsigned semilla;
} play_proyectil;

typedef struct {
	float t0, vida;
	float pos[3], vel[3];
	float desde, hasta, alfa;
	int grafico;
	const play_model *pm; /* un trozo; NULL si es una imagen */
	unsigned char pesa, sangre;
	unsigned semilla;
} play_particula;

enum { CAE_CUERPO, CAE_AVION, CAE_BARCO, CAE_MAQUINA, CAE_EDIFICIO };

typedef struct {
	float t0, fin;
	uint32_t grafico;
	play_model *base;
	int equipo, clase, impacto;
	float x, y, z, vx, vy, dir_x, dir_y, escala, suelo;
	unsigned char ha_dado;
} play_caido;

typedef struct {
	float t0;
	const play_model *pm;
	float x, y, dir_x, dir_y, escala, radio;
	int vivo;
} play_escombro;

typedef struct {
	unsigned char estado; /* 0 sin mirar, 1 lista, 2 no hay */
	unsigned char suma;   /* sin alfa: es luz y se suma */
	int n;
	ee_image px[SPRITE_FOTOGRAMAS];
} play_sprite;

static struct {
	ee_animaciones datos;
	int hay_datos;
	const ee_sk_match *partida;
	float tiempo;
	unsigned long pasos;
	int empezado;
	unsigned long disparos;
	play_visto *visto;
	size_t n_visto;
	float *avance;       /* por grafico y si lleva carga; -1 sin medir */
	play_sprite *sprite; /* por grafico */
	uint32_t n_graficos;
	play_proyectil proyectil[EE_PLAY_PROYECTILES];
	play_particula particula[EE_PLAY_PARTICULAS];
	play_caido caido[EE_PLAY_CAIDOS];
	play_escombro escombro[EE_PLAY_ESCOMBROS];
	int cupo; /* particulas que le quedan al efecto que se esta lanzando */
	unsigned i_proyectil, i_particula, i_caido, i_escombro;
	float centro_x, centro_y, alcance2; /* fuera de ahi no se crean efectos */
} ef;

float tiempo_vista(const play_game *g)
{
	return g->skirmish.time + 0.001f * (float)g->resto_ms;
}

const ee_animaciones *efectos_datos(void)
{
	return &ef.datos;
}

/* ------------------------------------------------------------- azar fijo */

static unsigned mezcla(unsigned a, unsigned b)
{
	uint32_t h = (uint32_t)a * 0x9e3779b1u ^ ((uint32_t)b + 0x7f4a7c15u) * 0x85ebca6bu;

	h ^= h >> 15;
	h *= 0x2c1b3c6du;
	h ^= h >> 12;
	h *= 0x297a2d39u;
	h ^= h >> 15;
	return h;
}

/* De 0 a 1 sin llegar. */
static float azar(unsigned semilla, unsigned cual)
{
	return (float)(mezcla(semilla, cual) >> 8) * (1.0f / 16777216.0f);
}

/* Direccion horizontal unitaria. */
static void azar_direccion(unsigned semilla, unsigned cual, float *x, float *y)
{
	float a = 2.0f * azar(semilla, cual) - 1.0f, b = 2.0f * azar(semilla, cual + 1) - 1.0f;
	float n = sqrtf(a * a + b * b);

	*x = n > 0.01f ? a / n : 1.0f;
	*y = n > 0.01f ? b / n : 0.0f;
}

/* ---------------------------------------------------- memoria y arranque */

static void vacia(void)
{
	memset(ef.proyectil, 0, sizeof ef.proyectil);
	memset(ef.particula, 0, sizeof ef.particula);
	memset(ef.caido, 0, sizeof ef.caido);
	memset(ef.escombro, 0, sizeof ef.escombro);
	ef.i_proyectil = ef.i_particula = ef.i_caido = ef.i_escombro = 0;
	ef.disparos = 0;
	ef.empezado = 0;
	ef.partida = NULL;
	if (ef.visto)
		memset(ef.visto, 0, EE_SK_MAX_ENTITIES * sizeof *ef.visto);
	ef.n_visto = 0;
	navega_olvida();
	nuclear_olvida();
}

void efectos_olvida(void)
{
	vacia();
}

void efectos_prepara(play_game *g)
{
	uint32_t i;

	efectos_libera();
	if (ee_animaciones_carga(&g->assets, &ef.datos) != 0)
		return;
	ef.hay_datos = 1;
	ef.n_graficos = g->n_models ? g->n_models : g->graphics.n_by_id;
	ef.visto = (play_visto *)ee_calloc(EE_SK_MAX_ENTITIES, sizeof *ef.visto);
	ef.sprite = (play_sprite *)ee_calloc(ef.n_graficos, sizeof *ef.sprite);
	ef.avance = (float *)ee_malloc((size_t)ef.n_graficos * 2 * sizeof *ef.avance);
	for (i = 0; i < ef.n_graficos * 2; i++)
		ef.avance[i] = -1.0f;
}

void efectos_libera(void)
{
	uint32_t i;
	int k;

	for (i = 0; ef.sprite && i < ef.n_graficos; i++)
		for (k = 0; k < ef.sprite[i].n; k++)
			ee_image_free(&ef.sprite[i].px[k]);
	navega_libera();
	nuclear_libera();
	free(ef.sprite);
	free(ef.avance);
	free(ef.visto);
	ef.sprite = NULL;
	ef.avance = NULL;
	ef.visto = NULL;
	ef.n_graficos = 0;
	ee_animaciones_libera(&ef.datos);
	ef.hay_datos = 0;
	vacia();
}

static const ee_objeto_fx *fx_de(uint32_t objeto)
{
	static const ee_objeto_fx nada;

	return objeto < ef.datos.n_objetos ? &ef.datos.objetos[objeto] : &nada;
}

/* ---------------------------------------------------------- que hace cada una */

/* Punto de la entidad en el que se le da: el centro o, en un edificio, el de su huella
 * mas cercano a (x, y), algo hacia dentro. */
static void punto_blanco(const ee_sk_match *m, const ee_sk_entity *e, float x, float y,
		float *bx, float *by)
{
	ee_sk_footprint h;
	float dx, dy, a, b;

	*bx = e->x;
	*by = e->y;
	if (!e->building)
		return;
	ee_sk_footprint_of(m, e, &h);
	dx = x - h.x;
	dy = y - h.y;
	a = dx * h.eje_x + dy * h.eje_y;
	b = -dx * h.eje_y + dy * h.eje_x;
	a = a > h.medio_a ? h.medio_a : a < -h.medio_a ? -h.medio_a : a;
	b = b > h.medio_b ? h.medio_b : b < -h.medio_b ? -h.medio_b : b;
	*bx = h.x + a * h.eje_x - b * h.eje_y;
	*by = h.y + a * h.eje_y + b * h.eje_x;
}

static int a_tiro(const play_game *g, const ee_sk_entity *e, const ee_sk_entity *b, float holgura)
{
	ee_sk_stats s;
	float x, y, dx, dy, r;

	ee_sk_stats_team(&g->skirmish, e->team, e->type_id, e->building, &s);
	if (!(s.attack > 0.0f))
		return 0;
	punto_blanco(&g->skirmish, b, e->x, e->y, &x, &y);
	dx = x - e->x;
	dy = y - e->y;
	r = s.range + holgura;
	return dx * dx + dy * dy <= r * r;
}

int accion_entidad(const play_game *g, const ee_sk_entity *e)
{
	const ee_sk_match *m = &g->skirmish;

	if (e->building)
		return EE_ANIM_QUIETO;
	if (ee_sk_preaching(e) > 0.0f && !e->moving)
		return EE_ANIM_MINA; /* la fila de la conversion */
	if (e->target >= 0 && (size_t)e->target < m->n_entities && m->entities[e->target].alive &&
		ee_sk_enemigos(m, e->team, m->entities[e->target].team) &&
		(e->aire == EE_AIR_PLANE ? e->altura > 0.0f && e->state != EE_SK_LAND : !e->moving) &&
		(e->state == EE_SK_ATTACK || e->state == EE_SK_IDLE || e->state == EE_SK_MOVE) &&
		a_tiro(g, e, &m->entities[e->target], e->aire ? 0.5f : 0.35f))
		return EE_ANIM_ATAQUE;
	if (e->moving)
		return e->carga > 0.0f ? EE_ANIM_CARGA : EE_ANIM_ANDAR;
	if ((e->state == EE_SK_BUILD || e->state == EE_SK_REPAIR) && e->build_site >= 0 &&
		(size_t)e->build_site < m->n_entities && m->entities[e->build_site].alive)
		return EE_ANIM_OBRA;
	if (e->state == EE_SK_GATHER && !e->de_vuelta && e->source >= 0 &&
		(size_t)e->source < m->n_sources && g->has_economy) {
		const ee_economy_object *o = ee_economy_get(&g->economy,
			m->sources[e->source].object_id);

		switch (o ? ee_economy_gather_attribute(o) : 0) {
		case EE_ATTRIBUTE_GATHER_WOOD:
			return EE_ANIM_TALA;
		case EE_ATTRIBUTE_GATHER_STONE:
		case EE_ATTRIBUTE_GATHER_GOLD:
		case EE_ATTRIBUTE_GATHER_IRON:
			return EE_ANIM_MINA;
		case EE_ATTRIBUTE_GATHER_HUNT:
			return EE_ANIM_CAZA;
		case EE_ATTRIBUTE_GATHER_FORAGE:
			return EE_ANIM_FORRAJE;
		case EE_ATTRIBUTE_GATHER_FARM:
			return EE_ANIM_GRANJA;
		default:
			return EE_ANIM_QUIETO;
		}
	}
	return EE_ANIM_QUIETO;
}

/* La fila del grafico para una accion: la suya o la que mas se le parece. */
static const ee_anim *fila_para(uint32_t grafico, int accion, int *fila)
{
	static const signed char otra[EE_ANIM_N] = {
		EE_ANIM_MINA /* la conversion de los sacerdotes */, EE_ANIM_QUIETO, EE_ANIM_QUIETO2,
		-1, -1, -1, -1, EE_ANIM_ATAQUE, EE_ANIM_OBRA, EE_ANIM_GRANJA, EE_ANIM_FORRAJE,
		EE_ANIM_OBRA, EE_ANIM_MINA, EE_ANIM_ANDAR
	};
	const ee_anim *f = NULL;
	int k;

	for (k = 0; k < 3 && accion >= 0 && !f; k++) {
		f = ee_anim_fila(&ef.datos, grafico, accion);
		*fila = accion;
		accion = otra[accion];
	}
	return f;
}

/* Lo que tarda el gesto de ataque: el de los datos, o menos si no cabe entre dos golpes. */
static float gesto_ataque(const ee_anim *f, float periodo, float *acelera)
{
	float dura = f ? f->segundos * (float)f->n : 0.0f;

	*acelera = periodo > 0.05f && dura > periodo ? dura / periodo : 1.0f;
	return dura / *acelera;
}

/* Cuando sale el golpe dentro del gesto: en el fotograma clave. Los arcos y los canones lo
 * tienen al empezar, con la cuerda tensa, y el resto del gesto es volver a cargar. */
static float momento_golpe(const ee_anim *f, float periodo)
{
	float acelera;

	if (!f)
		return 0.0f;
	(void)gesto_ataque(f, periodo, &acelera);
	return f->segundos * (float)f->clave / acelera;
}

static float periodo_de(const play_game *g, uint32_t tipo)
{
	const ee_economy_object *o = g->has_economy ? ee_economy_get(&g->economy, tipo) : NULL;

	return o && o->attack_period > 0.05f && o->attack_period < 60.0f ? o->attack_period : 2.0f;
}

/* Fotogramas por segundo del paso a `v` celdas por segundo: los pies retroceden lo que
 * avanza la unidad. */
static float ritmo_paso(play_game *g, const ee_sk_entity *e, uint32_t grafico, int fila,
		const ee_anim *f, float v)
{
	const ee_economy_object *o = ee_economy_get(&g->economy, e->type_id);
	float escala = escala_modelo(g, e->type_id, 0), propio, zancada, *guardado, tope;
	play_model *pm;

	if (!(f->segundos > 0.0f))
		return 0.0f;
	propio = 1.0f / f->segundos;
	/* helices y remos giran a lo suyo */
	if (e->aire || !o || !(o->velocity > 0.0f) || grafico >= ef.n_graficos)
		return propio;
	guardado = &ef.avance[(size_t)grafico * 2 + (fila == EE_ANIM_CARGA)];
	if (*guardado < 0.0f) {
		pm = modelo_de_fila(g, grafico, fila, modelo_entidad(g, e));
		*guardado = pm && pm->n_nodes ? ee_anim_avance(&pm->node[0], f) : 0.0f;
	}
	/* lo que avanza en los datos en un ciclo, con el modelo al tamano que se dibuja */
	zancada = o->velocity * f->segundos * (float)f->n * EE_SK_CELDA_JUEGO;
	if (o->model_scale > 0.0f)
		zancada *= escala / (o->model_scale * EE_SK_CELDA_JUEGO);
	if (*guardado * escala > 0.4f * zancada && *guardado * escala < 2.5f * zancada)
		zancada = *guardado * escala;
	if (!(zancada > 0.0f))
		return propio;
	tope = 3.0f * propio;
	v = v * (float)f->n / zancada;
	return v < tope ? v : tope;
}

play_model *pose_objeto(play_game *g, size_t indice, play_model *base, int *fotograma)
{
	const ee_economy_object *o = ee_economy_get(&g->economy, g->objects[indice].object_id);
	const ee_anim *f = NULL;
	play_model *pm;
	int fila;

	*fotograma = 0;
	if (!base || !o || !ef.hay_datos)
		return base;
	f = fila_para(o->graphic_id, EE_ANIM_QUIETO, &fila);
	if (!f) /* el delfin y el aguila solo traen el de moverse */
		f = ee_anim_fila(&ef.datos, o->graphic_id, fila = EE_ANIM_ANDAR);
	if (!f)
		return base;
	pm = modelo_de_fila(g, o->graphic_id, fila, base);
	*fotograma = ee_anim_fotograma(f, tiempo_vista(g) + azar((unsigned)indice, 1) *
		(f->segundos * (float)f->n + (f->pausa < 10.0f ? f->pausa : 10.0f)), 1);
	if (*fotograma >= pm->node[0].n_frames)
		*fotograma = 0;
	return pm;
}

play_model *pose_entidad(play_game *g, const ee_sk_entity *e, size_t indice, play_model *base,
		int *fotograma, float *retroceso)
{
	float t = tiempo_vista(g), dt, acelera, dura;
	const play_visto *s;
	const ee_anim *f;
	play_model *pm;
	int fila, clave;

	*fotograma = 0;
	if (retroceso)
		*retroceso = 0.0f;
	if (!base || e->building || !ef.hay_datos || indice >= EE_SK_MAX_ENTITIES)
		return base;
	s = &ef.visto[indice];
	if (!s->vivo || s->tipo != e->type_id || s->equipo != e->team) {
		/* recien llegada: aun no se la ha mirado */
		f = fila_para(grafico_entidad(g, e), EE_ANIM_QUIETO, &fila);
		if (!f)
			return base;
		pm = modelo_de_fila(g, grafico_entidad(g, e), fila, base);
		*fotograma = f->inicio < pm->node[0].n_frames ? f->inicio : 0;
		return pm;
	}
	f = fila_para(s->grafico, s->fila, &fila);
	dt = t - s->desde;
	if (s->fila == EE_ANIM_ATAQUE) {
		/* las maquinas y los barcos no traen gesto: el canon retrocede */
		if (retroceso && !ee_anim_fila(&ef.datos, s->grafico, EE_ANIM_ATAQUE) && !e->aire &&
			s->disparos > 0 && t >= s->ultimo && t - s->ultimo < 0.4f)
			*retroceso = 0.07f * (1.0f - (t - s->ultimo) / 0.4f);
		if (f && (fila == EE_ANIM_ATAQUE || fila == EE_ANIM_MINA)) {
			dura = gesto_ataque(f, s->periodo, &acelera);
			dt = dt > 0.0f ? dt - s->periodo * (float)(int)(dt / s->periodo) : 0.0f;
			if (dt < dura || f->n == 1) {
				pm = modelo_de_fila(g, s->grafico, fila, base);
				clave = ee_anim_fotograma(f, dt * acelera, 0);
				*fotograma = clave < pm->node[0].n_frames ? clave : 0;
				return pm;
			}
		}
		f = fila_para(s->grafico, EE_ANIM_QUIETO, &fila);
	}
	if (!f)
		return base;
	pm = modelo_de_fila(g, s->grafico, fila, base);
	if (fila == EE_ANIM_ANDAR || fila == EE_ANIM_CARGA) {
		dt = s->fase + s->ritmo * (t - g->skirmish.time);
		if (dt < 0.0f)
			dt += (float)f->n;
		*fotograma = f->inicio + (int)dt % f->n;
	} else {
		/* cada una a su aire */
		*fotograma = ee_anim_fotograma(f, dt + azar((unsigned)indice, 1) *
			(f->segundos * (float)f->n + (f->pausa < 10.0f ? f->pausa : 10.0f)), 1);
	}
	if (*fotograma >= pm->node[0].n_frames)
		*fotograma = 0;
	return pm;
}

/* --------------------------------------------------------------- efectos */

static int cerca(float x, float y)
{
	float dx = x - ef.centro_x, dy = y - ef.centro_y;

	return dx * dx + dy * dy < ef.alcance2;
}

static const play_model *modelo_grafico(play_game *g, int id)
{
	return id >= 0 ? modelo_por_grafico(g, (uint32_t)id) : NULL;
}

static play_particula *nueva_particula(float t0, float vida, const float pos[3], unsigned semilla)
{
	play_particula *p = &ef.particula[ef.i_particula++ % EE_PLAY_PARTICULAS];

	ef.cupo--;
	memset(p, 0, sizeof *p);
	p->t0 = t0;
	p->vida = vida;
	memcpy(p->pos, pos, sizeof p->pos);
	p->semilla = semilla;
	p->alfa = 1.0f;
	p->grafico = -1;
	return p;
}

/* Echa a andar un efecto de dbgfxeffects.dat. Las particulas nacen ya con su hora, que
 * puede no haber llegado. `vel` es la que les da quien las suelta. */
static void lanza_efecto(play_game *g, int id, float t0, const float pos[3], const float vel[3],
		float radio, unsigned semilla, int nivel)
{
	const ee_efecto *e = ee_efecto_de(&ef.datos, id);
	const ee_anim *f;
	const play_model *pm;
	play_particula *p;
	float cada, vida, donde[3], v[3];
	int k, j, h, n, tope;

	if (!nivel)
		ef.cupo = EFECTO_PARTICULAS;
	if (!e || nivel > NIVELES_EFECTO || ef.cupo <= 0)
		return;
	switch (e->tipo) {
	case EE_EFECTO_GRUPO:
		for (k = 0; k < 3; k++)
			lanza_efecto(g, e->hijo[k], t0, pos, vel, radio, mezcla(semilla, 11u + (unsigned)k),
				nivel + 1);
		return;
	case EE_EFECTO_EMISOR:
	case EE_EFECTO_HUMO_CAIDA:
		/* el humo de lo que se derrumba sale de toda su planta mientras cae */
		cada = e->tipo == EE_EFECTO_HUMO_CAIDA ? 0.12f : e->cada > 0.02f ? e->cada : 0.05f;
		vida = e->tipo == EE_EFECTO_HUMO_CAIDA ? DERRUMBE_SEGUNDOS : e->vida;
		if (!(vida > 0.0f) || vida > 5.0f)
			return; /* los que no paran son estelas: ver pinta_estela */
		n = e->cuantos > 0 ? e->cuantos : 1;
		n = n > 16 ? 16 : n;
		if (e->tipo == EE_EFECTO_EMISOR && e->radio > 0.0f && !(radio > e->radio * TAMANO_EFECTO))
			radio = e->radio * TAMANO_EFECTO;
		/* las explosiones de area anidan un emisor en otro: serian cientos de particulas */
		tope = nivel < 4 ? 8 : 1;
		if (vida > cada * (float)tope)
			cada = vida / (float)tope;
		for (k = 0; k < tope && ((float)k * cada < vida || !k); k++)
			for (j = 0; j < n; j++) {
				unsigned s = mezcla(semilla, 100u + (unsigned)(k * 16 + j));
				float r = radio * sqrtf(azar(s, 3)), dx, dy, rapidez;

				azar_direccion(s, 1, &dx, &dy);
				donde[0] = pos[0] + r * dx;
				donde[1] = pos[1] + r * dy;
				donde[2] = pos[2];
				azar_direccion(s, 4, &dx, &dy);
				rapidez = (e->rapidez + e->varia * (2.0f * azar(s, 6) - 1.0f)) * TAMANO_EFECTO;
				v[0] = vel[0] + rapidez * dx * 0.6f;
				v[1] = vel[1] + rapidez * dy * 0.6f;
				v[2] = vel[2] + rapidez * (0.6f + 0.5f * azar(s, 7));
				for (h = 0; h < 3; h++)
					lanza_efecto(g, e->hijo[h], t0 + (float)k * cada, donde, v, 0.0f,
						mezcla(s, 8u + (unsigned)h), nivel + 1);
			}
		return;
	case EE_EFECTO_TROZO:
		pm = modelo_grafico(g, e->grafico);
		if (!pm)
			return;
		p = nueva_particula(t0, e->vida < 2.5f ? e->vida : 2.5f, pos, semilla);
		p->pm = pm;
		p->pesa = 1;
		memcpy(p->vel, vel, sizeof p->vel);
		p->desde = p->hasta = e->desde * TAMANO_EFECTO;
		return;
	case EE_EFECTO_NUCLEAR:
		/* nace con el radio de dano de la bomba */
		nuclear_estalla(g, t0, pos[0], pos[1], e->desde * EE_SK_CELDA_JUEGO, semilla);
		return;
	case EE_EFECTO_PARTICULA:
	case EE_EFECTO_FOGONAZO:
	case EE_EFECTO_CHISPA:
	case EE_EFECTO_SANGRE:
	case EE_EFECTO_HUMO_BOCA:
	case EE_EFECTO_ONDA:
	case EE_EFECTO_SALPICA:
	case EE_EFECTO_EXPLOSION_3D:
		break;
	default:
		return;
	}
	vida = e->vida;
	/* las imagenes con fotogramas duran lo que ellos: 200 ms el fogonazo */
	f = e->grafico >= 0 ? ee_anim_fila(&ef.datos, (uint32_t)e->grafico, EE_ANIM_ATAQUE) : NULL;
	if (e->grafico >= 0 && (e->tipo == EE_EFECTO_FOGONAZO || e->tipo == EE_EFECTO_SANGRE))
		vida = f ? f->segundos * (float)f->n : 0.2f;
	if (vida < 0.1f)
		vida = 0.1f;
	if (vida > HUMO_TOPE)
		vida = HUMO_TOPE;
	p = nueva_particula(t0, vida, pos, semilla);
	memcpy(p->vel, vel, sizeof p->vel);
	if (e->tipo == EE_EFECTO_PARTICULA || e->tipo == EE_EFECTO_HUMO_BOCA)
		p->vel[2] += e->sube < 1.0f ? e->sube : 1.0f;
	n = e->tipo == EE_EFECTO_PARTICULA;
	p->desde = e->desde * (n ? TAMANO_FUEGO : TAMANO_EFECTO);
	p->hasta = e->hasta * (n ? TAMANO_FUEGO : TAMANO_EFECTO);
	p->grafico = e->grafico;
	p->sangre = e->tipo == EE_EFECTO_SANGRE;
	if (e->tipo == EE_EFECTO_PARTICULA && e->alfa > 0.0f && e->alfa < 1.0f)
		p->alfa = e->alfa;
	if (e->tipo == EE_EFECTO_HUMO_BOCA)
		p->alfa = 0.6f;
	if (e->tipo == EE_EFECTO_EXPLOSION_3D)
		p->pm = modelo_grafico(g, e->grafico);
}

static const float quieto3[3];

#define HUMO_CADA 0.8f

/* Los efectos que pide el guion de una mision (docs/CAMPANAS.md). */
void efecto_de_datos(play_game *g, int id, float x, float y)
{
	const ee_efecto *e = ee_efecto_de(&ef.datos, id);
	float t0 = g->skirmish.time, pos[3], vel[3] = { 0.05f, 0.03f, 0.35f };
	unsigned semilla = mezcla((unsigned)id, (unsigned)(x * 64.0f) * 4099u + (unsigned)(y * 64.0f));
	int k, n;

	if (!e || x < 0.0f)
		return;
	pos[0] = x;
	pos[1] = y;
	pos[2] = altura_xy(&g->terrain, x, y) + 0.1f;
	/* tipo 11, una bocanada de humo, que los guiones repiten cada segundo; el 43 las echa seguidas
	 * mientras dura */
	n = 1;
	if (e->tipo == 43) {
		n = (int)((e->vida < 30.0f ? e->vida : 30.0f) / HUMO_CADA) + 1;
		e = ee_efecto_de(&ef.datos, e->hijo[0]);
	}
	if (!e || e->tipo != 11) {
		lanza_efecto(g, id, t0, pos, quieto3, 0.0f, semilla, 0);
		return;
	}
	for (k = 0; k < n; k++)
		efecto_imagen(e->grafico, t0 + HUMO_CADA * (float)k, 6.0f, pos, vel, e->desde * TAMANO_EFECTO,
			e->hasta * TAMANO_EFECTO, 0.6f, mezcla(semilla, (unsigned)k));
}

int efecto_cerca(float x, float y)
{
	return cerca(x, y);
}

unsigned efecto_mezcla(unsigned a, unsigned b)
{
	return mezcla(a, b);
}

float efecto_azar(unsigned semilla, unsigned cual)
{
	return azar(semilla, cual);
}

void efecto_imagen(int grafico, float t0, float vida, const float pos[3], const float vel[3],
		float desde, float hasta, float alfa, unsigned semilla)
{
	play_particula *p = nueva_particula(t0, vida, pos, semilla);

	memcpy(p->vel, vel, sizeof p->vel);
	p->grafico = grafico;
	p->desde = desde;
	p->hasta = hasta;
	p->alfa = alfa;
}

void efecto_bola(play_game *g, uint32_t objeto, float t0, float dura, const float de[3],
		const float a[3], unsigned semilla)
{
	const ee_objeto_fx *fx = fx_de(objeto);
	play_proyectil *p = &ef.proyectil[ef.i_proyectil++ % EE_PLAY_PROYECTILES];

	memset(p, 0, sizeof *p);
	p->t0 = t0;
	p->dura = dura;
	p->fin = t0 + dura + (fx->estela ? 1.5f : 0.0f);
	p->blanco = -1;
	p->semilla = semilla;
	memcpy(p->de, de, sizeof p->de);
	memcpy(p->a, a, sizeof p->a);
	p->pm = modelo_de(g, objeto);
	p->escala = escala_modelo(g, objeto, 1) * 1.4f;
	p->arco = (unsigned char)fx->arco;
	p->estela = fx->estela;
	p->impacto = fx->cae;
}

/* Donde le dan a una entidad, a media altura. */
static void centro_blanco(play_game *g, const ee_sk_entity *e, float x, float y, float punto[3])
{
	const play_model *pm = modelo_entidad(g, e);
	float alto = pm ? (pm->max[2] - pm->min[2]) * escala_modelo(g, e->type_id, e->building) : 0.5f;

	punto_blanco(&g->skirmish, e, x, y, &punto[0], &punto[1]);
	punto[2] = altura_xy(&g->terrain, e->x, e->y) + e->altura + 0.5f * (alto < 2.0f ? alto : 2.0f);
}

/* De donde sale el disparo: el anclaje "attack" del modelo o, si no lo trae, el pecho o lo
 * alto de una torre. */
static void punto_boca(play_game *g, const ee_sk_entity *e, float punto[3])
{
	const play_model *pm = modelo_entidad(g, e);
	float escala = escala_modelo(g, e->type_id, e->building), l, a, z;

	punto[0] = e->x;
	punto[1] = e->y;
	punto[2] = altura_xy(&g->terrain, e->x, e->y) + e->altura;
	if (!pm) {
		punto[2] += 0.3f;
		return;
	}
	l = 0.0f;
	a = e->building ? 0.0f : 0.35f * (pm->max[1] - pm->min[1]);
	z = (e->building ? 0.85f : 0.65f) * (pm->max[2] - pm->min[2]);
	if (pm->con_boca) {
		l = pm->boca[0] - (pm->por_origen ? 0.0f : 0.5f * (pm->min[0] + pm->max[0]));
		a = pm->boca[1] - (pm->por_origen ? 0.0f : 0.5f * (pm->min[1] + pm->max[1]));
		z = pm->boca[2] - pm->min[2];
	}
	punto[0] += escala * (l * e->dir_y + a * e->dir_x);
	punto[1] += escala * (-l * e->dir_x + a * e->dir_y);
	punto[2] += escala * z;
}

/* Un golpe en el blanco: su sangre o sus chispas. */
static void golpea(play_game *g, int blanco, float t0, const float pos[3], unsigned semilla)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_objeto_fx *fx;

	if (blanco < 0 || (size_t)blanco >= m->n_entities)
		return;
	fx = fx_de(m->entities[blanco].type_id);
	lanza_efecto(g, fx->sangre ? fx->sangre : fx->chispas, t0, pos, quieto3, 0.0f, semilla, 0);
}

/* El disparo `n` de la entidad `i`, que salio en el instante t0 y es como los de `tipo`. */
static void dispara_como(play_game *g, size_t i, uint32_t tipo, int blanco, float t0, unsigned n)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_sk_entity *e = &m->entities[i], *b = &m->entities[blanco];
	const ee_economy_object *o = ee_economy_get(&g->economy, tipo), *po = NULL;
	const ee_objeto_fx *fx = fx_de(tipo), *pfx;
	const ee_efecto *rayo = ee_efecto_de(&ef.datos, fx->disparo);
	unsigned semilla = mezcla((unsigned)i, n);
	play_proyectil *p;
	float boca[3], punto[3], d, v, dx, dy, dz;

	if (!o || !cerca(e->x, e->y))
		return;
	ef.disparos++;
	punto_boca(g, e, boca);
	centro_blanco(g, b, e->x, e->y, punto);
	lanza_efecto(g, fx->fogonazo, t0, boca, quieto3, 0.0f, mezcla(semilla, 1), 0);
	if (rayo && rayo->tipo == EE_EFECTO_HUMO_BOCA) {
		lanza_efecto(g, fx->disparo, t0, boca, quieto3, 0.0f, mezcla(semilla, 2), 0);
		rayo = NULL;
	}
	if (o->projectile > 0)
		po = ee_economy_get(&g->economy, o->projectile);
	if (!po && !rayo) {
		/* cuerpo a cuerpo, o balas que no se ven */
		dx = punto[0] - e->x;
		dy = punto[1] - e->y;
		d = sqrtf(dx * dx + dy * dy);
		if (d > 0.01f) {
			/* en el lado por el que llega */
			punto[0] -= dx / d * (d < 0.15f ? d : 0.15f);
			punto[1] -= dy / d * (d < 0.15f ? d : 0.15f);
		}
		golpea(g, blanco, t0, punto, semilla);
		return;
	}
	dx = punto[0] - boca[0];
	dy = punto[1] - boca[1];
	dz = punto[2] - boca[2];
	d = sqrtf(dx * dx + dy * dy + dz * dz);
	p = &ef.proyectil[ef.i_proyectil++ % EE_PLAY_PROYECTILES];
	memset(p, 0, sizeof *p);
	p->t0 = t0;
	p->blanco = blanco;
	p->blanco_tipo = b->type_id;
	p->semilla = semilla;
	memcpy(p->de, boca, sizeof p->de);
	memcpy(p->a, punto, sizeof p->a);
	if (po) {
		pfx = fx_de(o->projectile);
		p->pm = modelo_de(g, o->projectile);
		p->escala = escala_modelo(g, o->projectile, 1) * 1.4f;
		p->arco = (unsigned char)pfx->arco;
		p->estela = pfx->estela;
		p->impacto = pfx->cae;
		p->envuelto = pfx->envuelto;
		v = po->velocity * VELOCIDAD_PROYECTIL;
		/* una bomba: se suelta sin impulso y cae */
		p->cae = e->aire == EE_AIR_PLANE && !pfx->estela;
	} else {
		p->pm = modelo_grafico(g, rayo->grafico);
		p->escala = rayo->desde * TAMANO_EFECTO;
		p->suma = 1;
		v = rayo->tipo == EE_EFECTO_PROYECTIL ? VELOCIDAD_GRANADA : VELOCIDAD_RAYO;
	}
	if (p->pm) {
		/* que se llegue a ver: al menos un cuarto de celda de largo */
		float largo = (p->pm->max[1] - p->pm->min[1]) * p->escala;

		if (largo > 0.0f && largo < 0.25f)
			p->escala *= largo > 0.125f ? 0.25f / largo : 2.0f;
	}
	p->dura = v > 0.1f ? d / v : 0.5f;
	if (p->cae)
		p->dura = 1.1f;
	p->dura = p->dura < 0.12f ? 0.12f : p->dura > 3.0f ? 3.0f : p->dura;
	p->fin = p->t0 + p->dura + (p->estela ? 1.5f : 0.0f);
}

/* Con una muralla enemiga por medio el golpe es para ella, y ahi va lo que se dispara. */
static void dispara(play_game *g, size_t i, int blanco, float t0, unsigned n)
{
	int muro = ee_sk_wall_between(&g->skirmish, (int)i, blanco);

	if (muro >= 0)
		blanco = muro;
	dispara_como(g, i, g->skirmish.entities[i].type_id, blanco, t0, n);
}

int arma_dispara(const ee_sk_match *m, size_t i, int hueco, float antes, float t, float *cuando,
		unsigned *n)
{
	const ee_sk_entity *e = &m->entities[i];
	const ee_sk_arma *a = ee_sk_weapon(e->arma[hueco]);
	float desfase;

	if (!e->alive || !e->arma_blanco[hueco] || !a)
		return 0;
	/* cada hueco a su aire */
	desfase = a->cadencia * azar((unsigned)i, 40u + (unsigned)hueco);
	*n = (unsigned)((t + desfase) / a->cadencia);
	*cuando = (float)*n * a->cadencia - desfase;
	return *cuando > antes && *cuando <= t;
}

/* Las armas de un portaaviones, que tiran aunque el barco haga otra cosa. */
static void vigila_armas(play_game *g, size_t i, float antes, float t)
{
	const ee_sk_entity *e = &g->skirmish.entities[i];
	float cuando;
	unsigned n;
	int k;

	for (k = 0; k < EE_SK_HUECOS; k++)
		if (arma_dispara(&g->skirmish, i, k, antes, t, &cuando, &n))
			dispara_como(g, i, ee_sk_weapon(e->arma[k])->objeto, e->arma_blanco[k] - 1, cuando,
				n * EE_SK_HUECOS + (unsigned)k);
}

/* Donde va el proyectil en la fraccion `u` de su vuelo. */
static void punto_vuelo(const play_proyectil *p, float u, float pos[3])
{
	float dx = p->a[0] - p->de[0], dy = p->a[1] - p->de[1];

	pos[0] = p->de[0] + dx * u;
	pos[1] = p->de[1] + dy * u;
	pos[2] = p->de[2] + (p->a[2] - p->de[2]) * (p->cae ? u * u : u);
	if (p->arco)
		pos[2] += 0.22f * sqrtf(dx * dx + dy * dy) * 4.0f * u * (1.0f - u);
}

/* ------------------------------------------------------ bajas y escombros */

static void cae_entidad(play_game *g, size_t i, const play_visto *s, float t0)
{
	const ee_objeto_fx *fx = fx_de(s->tipo);
	const ee_economy_object *o = ee_economy_get(&g->economy, s->tipo);
	ee_sk_entity copia;
	play_caido *c;
	float pos[3], lado;
	int edificio = o && !o->population && !o->air;
	unsigned semilla = mezcla((unsigned)i, 77u + (unsigned)(t0 * 10.0f));

	if (!o)
		return;
	edificio = g->skirmish.entities[i].type_id == s->tipo ? g->skirmish.entities[i].building :
		edificio;
	/* el modelo que tenia: el hueco puede ser ya de otra */
	memset(&copia, 0, sizeof copia);
	copia.type_id = s->tipo;
	copia.team = s->equipo;
	copia.building = edificio;
	pos[0] = s->x;
	pos[1] = s->y;
	pos[2] = altura_xy(&g->terrain, s->x, s->y);
	if (edificio) {
		play_escombro *r;
		const play_model *pm;

		if (s->obra)
			return;
		pm = fx->escombros ? modelo_de(g, (uint32_t)fx->escombros) : NULL;
		lado = (float)o->footprint * EE_SK_CELDA_JUEGO;
		if (pm) {
			r = &ef.escombro[ef.i_escombro++ % EE_PLAY_ESCOMBROS];
			r->t0 = t0;
			r->pm = pm;
			r->x = s->x;
			r->y = s->y;
			azar_direccion(semilla, 1, &r->dir_x, &r->dir_y);
			r->escala = escala_modelo(g, (uint32_t)fx->escombros, 1);
			r->radio = 0.5f * lado;
			r->vivo = 1;
		}
		if (cerca(s->x, s->y) && fx->cae)
			lanza_efecto(g, fx->cae, t0, pos, quieto3, 0.45f * lado, semilla, 0);
	}
	if (!cerca(s->x, s->y))
		return;
	c = &ef.caido[ef.i_caido++ % EE_PLAY_CAIDOS];
	memset(c, 0, sizeof *c);
	c->t0 = t0;
	c->grafico = s->grafico;
	c->base = modelo_entidad(g, &copia);
	c->equipo = s->equipo;
	c->x = s->x;
	c->y = s->y;
	c->suelo = pos[2];
	c->z = pos[2] + s->altura;
	c->dir_x = s->dir_x;
	c->dir_y = s->dir_y;
	c->escala = escala_modelo(g, s->tipo, edificio);
	c->impacto = fx->cae;
	c->ha_dado = 1;
	if (edificio) {
		c->clase = CAE_EDIFICIO;
		c->fin = t0 + DERRUMBE_SEGUNDOS;
		return;
	}
	if (s->altura > 0.2f) {
		c->clase = CAE_AVION;
		c->vx = s->vx;
		c->vy = s->vy;
		c->fin = t0 + sqrtf(2.0f * s->altura / GRAVEDAD);
		c->ha_dado = 0; /* estalla al llegar abajo */
		return;
	}
	pos[2] += 0.2f;
	if (ee_scn_height_at(&g->terrain, s->x, s->y) < -EE_PLAY_ORILLA) {
		c->clase = CAE_BARCO;
		c->fin = t0 + 4.0f;
	} else if (ee_anim_fila(&ef.datos, s->grafico, EE_ANIM_MUERTE) && !fx->cae) {
		c->clase = CAE_CUERPO;
		c->fin = t0 + CUERPO_SEGUNDOS + HUNDE_SEGUNDOS;
	} else {
		c->clase = CAE_MAQUINA;
		c->fin = t0 + CUERPO_SEGUNDOS + HUNDE_SEGUNDOS;
	}
	if (fx->cae)
		lanza_efecto(g, fx->cae, t0, pos, quieto3, 0.0f, semilla, 0);
}

/* Un edificio nuevo se levanta sobre los escombros que hubiera. */
static void despeja(const play_game *g, const ee_sk_entity *e)
{
	const ee_economy_object *o = ee_economy_get(&g->economy, e->type_id);
	float r = o ? 0.5f * (float)o->footprint * EE_SK_CELDA_JUEGO : 0.5f;
	int k;

	for (k = 0; k < EE_PLAY_ESCOMBROS; k++) {
		play_escombro *s = &ef.escombro[k];
		float dx = s->x - e->x, dy = s->y - e->y, d = 0.8f * (r + s->radio);

		if (s->vivo && dx * dx + dy * dy < d * d)
			s->vivo = 0;
	}
}

/* --------------------------------------------------------------- vigilar */

/* El enemigo mas cercano que tiene a tiro un edificio que dispara, o -1. */
static int blanco_de_torre(const play_game *g, const ee_sk_entity *e)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_economy_object *o = ee_economy_get(&g->economy, e->type_id), *b;
	ee_sk_stats s;
	float mejor;
	int cual = -1;
	size_t i;

	ee_sk_stats_team(m, e->team, e->type_id, 1, &s);
	mejor = s.range * s.range;
	if (!(s.attack > 0.0f))
		return -1;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *x = &m->entities[i];
		float dx = x->x - e->x, dy = x->y - e->y, d = dx * dx + dy * dy;

		if (!x->alive || !ee_sk_enemigos(m, e->team, x->team) || d > mejor || !ee_sk_can_see(m, e->team, x))
			continue;
		b = ee_economy_get(&g->economy, x->type_id);
		if (!b || !(ee_economy_multiplier(&g->economy, o, b) > 0.0f))
			continue;
		mejor = d;
		cual = (int)i;
	}
	return cual;
}

static void vigila_torre(play_game *g, size_t i, play_visto *s, float antes, float t)
{
	const ee_sk_entity *e = &g->skirmish.entities[i];
	const ee_economy_object *o = ee_economy_get(&g->economy, e->type_id);
	int b;

	if (!o || !(o->attack > 0.0f) || !(o->attack_range > 0.0f) || e->under_construction ||
		!cerca(e->x, e->y))
		return;
	if (s->desde <= antes - s->periodo) /* sin nadie a la vista, se mira cada poco */
		s->desde = antes + 0.4f * azar((unsigned)i, (unsigned)(t * 2.0f));
	if (s->desde > t)
		return;
	b = blanco_de_torre(g, e);
	if (b < 0) {
		s->desde += 0.5f;
		return;
	}
	dispara(g, i, b, s->desde, (unsigned)++s->disparos);
	s->desde += s->periodo;
}

/* Los disparos de una unidad que ataca entre `antes` y `t`. */
static void vigila_ataque(play_game *g, size_t i, play_visto *s, float antes, float t)
{
	const ee_sk_entity *e = &g->skirmish.entities[i];
	const ee_anim *f = ee_anim_fila(&ef.datos, s->grafico, EE_ANIM_ATAQUE);
	float golpe = momento_golpe(f, s->periodo);
	int k = s->disparos, tope = 0;

	for (; s->desde + golpe + (float)k * s->periodo <= t && tope < 64; k++) {
		float cuando = s->desde + golpe + (float)k * s->periodo;

		if (cuando > antes) {
			dispara(g, i, e->target, cuando, (unsigned)k + (unsigned)(s->desde * 10.0f));
			tope++;
		}
		s->ultimo = cuando;
	}
	s->disparos = k;
}

static void vigila(play_game *g, size_t i, float antes, float t, int primera)
{
	ee_sk_entity *e = &g->skirmish.entities[i];
	play_visto *s = &ef.visto[i];
	float dx = e->x - s->x, dy = e->y - s->y, dt = t - antes, v;
	const ee_anim *f;
	int accion, fila, nueva;

	/* otra en el mismo hueco: la de antes cayo entre dos miradas */
	if (s->vivo && e->alive && s->equipo != e->team && s->tipo == e->type_id &&
		dx * dx + dy * dy <= 1.0f)
		s->equipo = e->team; /* lo han convertido */
	if (s->vivo && (!e->alive || s->equipo != e->team ||
		(s->tipo != e->type_id && dx * dx + dy * dy > 1.0f))) {
		if (s->estado != EE_SK_POPULATE)
			cae_entidad(g, i, s, t);
		s->vivo = 0;
	}
	if (!e->alive)
		return;
	nueva = !s->vivo;
	if (nueva) {
		memset(s, 0, sizeof *s);
		s->vivo = 1;
		s->x = e->x;
		s->y = e->y;
		s->fila = -1;
		dx = dy = 0.0f;
		s->fase = azar((unsigned)i, 2) * 8.0f;
		if (e->building && !primera)
			despeja(g, e);
	}
	s->grafico = grafico_entidad(g, e); /* cambia con la epoca */
	if (s->tipo != e->type_id)
		s->periodo = periodo_de(g, e->type_id) / (1.0f + ee_sk_civ_part(&g->skirmish, e->team,
			e->type_id, EE_CIV_CADENCIA));
	s->tipo = e->type_id;
	s->equipo = e->team;
	s->estado = (unsigned char)e->state;
	s->obra = (unsigned char)(e->under_construction != 0);
	s->x = e->x;
	s->y = e->y;
	s->altura = e->altura;
	s->dir_x = e->dir_x;
	s->dir_y = e->dir_y;
	if (e->building) {
		if (nueva)
			s->desde = primera ? t - azar((unsigned)i, 3) * s->periodo : t;
		vigila_torre(g, i, s, primera ? t - 1.5f : antes, t);
		return;
	}
	if (dt > 0.0f && !nueva) {
		s->vx = dx / dt;
		s->vy = dy / dt;
	}
	accion = accion_entidad(g, e);
	if (accion != s->fila) {
		/* a la primera no se sabe desde cuando lo hacen: cada una por su lado */
		s->desde = primera ? t - (1.0f + azar((unsigned)i, 3)) * s->periodo :
			t + (accion == EE_ANIM_ATAQUE ? 0.25f * azar((unsigned)i, 4) : 0.0f);
		s->fila = (signed char)accion;
		s->disparos = 0;
	}
	if (ee_avion_b_normal(e->type_id)) {
		/* las bombas de verdad: se ven cuando las suelta */
		if (!nueva && e->bombas < s->bombas && e->target >= 0)
			dispara(g, i, e->target, t, (unsigned)++s->disparos);
		s->bombas = e->bombas;
	} else if (accion == EE_ANIM_ATAQUE)
		vigila_ataque(g, i, s, primera ? t - 1.5f : antes, t);
	f = e->moving ? fila_para(s->grafico, accion == EE_ANIM_CARGA ? accion : EE_ANIM_ANDAR,
		&fila) : NULL;
	s->ritmo = 0.0f;
	if (f && (fila == EE_ANIM_ANDAR || fila == EE_ANIM_CARGA)) {
		v = sqrtf(s->vx * s->vx + s->vy * s->vy);
		if (nueva || !(dt > 0.0f)) {
			ee_sk_stats st;

			ee_sk_stats_team(&g->skirmish, e->team, e->type_id, 0, &st);
			v = st.speed;
		}
		s->ritmo = ritmo_paso(g, e, s->grafico, fila, f, v);
		s->fase += s->ritmo * dt;
		if (s->fase >= (float)f->n)
			s->fase -= (float)f->n * (float)(int)(s->fase / (float)f->n);
	}
}

void efectos_avanza(play_game *g)
{
	const ee_sk_match *m = &g->skirmish;
	float t = m->time, antes, r;
	int primera, k;
	size_t i, n;

	/* en la vista de un jugador, lo que no ve pareceria haber caido */
	if (!g->escaramuza || !ef.hay_datos || !g->has_economy || !m->entities || ee_sk_in_view(m))
		return;
	if (ef.partida != m || t < ef.tiempo || m->n_entities < ef.n_visto)
		vacia();
	primera = !ef.empezado;
	if (!primera && t <= ef.tiempo && m->n_entities == ef.n_visto && m->ticks == ef.pasos)
		return;
	antes = primera ? t : ef.tiempo;
	ef.partida = m;
	ef.empezado = 1;
	ef.centro_x = g->center_x;
	ef.centro_y = g->center_y;
	r = 1.6f * g->distance + 4.0f;
	ef.alcance2 = r * r;
	n = m->n_entities < EE_SK_MAX_ENTITIES ? m->n_entities : EE_SK_MAX_ENTITIES;
	for (i = 0; i < n; i++)
		if (m->entities[i].alive || ef.visto[i].vivo)
			vigila(g, i, antes, t, primera);
	for (i = 0; m->reglas_extra && i < n; i++)
		vigila_armas(g, i, antes, t);
	for (i = 0; i < n; i++) /* lo que han prendido las flechas ardientes */
		if (m->entities[i].alive && m->entities[i].fuego > 0.0f && ((unsigned)m->ticks + i) % 3u == 0 &&
			!ee_sk_aboard(&m->entities[i]) && cerca(m->entities[i].x, m->entities[i].y))
			religion_arde(g, &m->entities[i], t, mezcla((unsigned)i, (unsigned)m->ticks));
	religion_efectos(g, t, primera);
	navega_avanza(g, m);
	for (k = 0; k < EE_SK_ESTALLIDOS && (unsigned)k < m->n_estallidos; k++) { /* los misiles */
		const ee_sk_estallido *s = &m->estallidos[k];

		if (s->cuando > antes && s->cuando <= t && nuclear_es_misil(s))
			nuclear_estalla(g, s->cuando, s->x, s->y, s->radio, mezcla((unsigned)k, m->n_estallidos));
	}
	ef.n_visto = m->n_entities;
	ef.tiempo = t;
	ef.pasos = m->ticks;
	/* los proyectiles siguen a su blanco y le dan */
	for (k = 0; k < EE_PLAY_PROYECTILES; k++) {
		play_proyectil *p = &ef.proyectil[k];
		const ee_sk_entity *b;

		if (!(p->fin > 0.0f) || p->ha_dado)
			continue;
		b = p->blanco >= 0 && (size_t)p->blanco < m->n_entities ? &m->entities[p->blanco] : NULL;
		if (b && b->alive && b->type_id == p->blanco_tipo && !b->building)
			centro_blanco(g, b, p->de[0], p->de[1], p->a);
		else if (b && !b->alive)
			p->blanco = -1;
		if (t < p->t0 + p->dura)
			continue;
		p->ha_dado = 1;
		if (p->impacto)
			lanza_efecto(g, p->impacto, p->t0 + p->dura, p->a, quieto3, 0.0f,
				mezcla(p->semilla, 3), 0);
		else
			golpea(g, p->blanco, p->t0 + p->dura, p->a, mezcla(p->semilla, 4));
	}
	/* los aviones, al suelo */
	for (k = 0; k < EE_PLAY_CAIDOS; k++) {
		play_caido *c = &ef.caido[k];
		float pos[3], dt = c->fin - c->t0;

		if (c->ha_dado || !(c->fin > 0.0f) || t < c->fin)
			continue;
		c->ha_dado = 1;
		pos[0] = c->x + c->vx * dt;
		pos[1] = c->y + c->vy * dt;
		pos[2] = altura_xy(&g->terrain, pos[0], pos[1]) + 0.15f;
		lanza_efecto(g, c->impacto, c->fin, pos, quieto3, 0.0f, mezcla((unsigned)k, 5), 0);
	}
}

void efectos_cuentas(const play_game *g, efectos_cuenta *c)
{
	float t = tiempo_vista(g);
	int k;

	memset(c, 0, sizeof *c);
	c->disparos = ef.disparos;
	c->lanzados = ef.i_proyectil;
	for (k = 0; k < EE_PLAY_PROYECTILES; k++) {
		const play_proyectil *p = &ef.proyectil[k];

		if (!(p->fin > 0.0f) || p->ha_dado)
			continue;
		c->proyectiles++;
		c->a_murallas += p->blanco >= 0 && (size_t)p->blanco < g->skirmish.n_entities &&
			g->skirmish.entities[p->blanco].muro;
	}
	for (k = 0; k < EE_PLAY_PARTICULAS; k++)
		c->particulas += ef.particula[k].vida > 0.0f &&
			t < ef.particula[k].t0 + ef.particula[k].vida;
	for (k = 0; k < EE_PLAY_CAIDOS; k++)
		c->caidos += ef.caido[k].fin > t;
	for (k = 0; k < EE_PLAY_ESCOMBROS; k++)
		c->escombros += ef.escombro[k].vivo;
}

/* ---------------------------------------------------------------- dibujo */

/* Andamios de una obra empezada, o NULL. */
static play_model *andamio_de(play_game *g, const ee_sk_entity *e, float *escala)
{
	const ee_objeto_fx *fx = fx_de(e->type_id);
	const ee_economy_object *o;
	play_model *pm;
	float ancho;

	if (!e->alive || !e->under_construction || e->muro || !fx->andamio ||
		e->build_left >= e->build_total)
		return NULL;
	o = ee_economy_get(&g->economy, e->type_id);
	pm = modelo_de_epoca(g, (uint32_t)fx->andamio, g->skirmish.epoch[e->team]);
	/* en las primeras epocas es un modelo de relleno, sin textura: no los hay */
	if (!pm || !o || !pm->has_tex[0][0])
		return NULL;
	if (pm->min[2] < 0.0f)
		pm->min[2] = 0.0f; /* las patas van clavadas: el suelo es el origen del modelo */
	/* rodea la huella: en los datos no hay una escala que valga (0,001) */
	ancho = pm->max[0] - pm->min[0] < pm->max[1] - pm->min[1] ? pm->max[0] - pm->min[0] :
		pm->max[1] - pm->min[1];
	*escala = ancho > 0.0f ? 1.15f * (float)o->footprint * EE_SK_CELDA_JUEGO / ancho : 1.0f;
	return pm;
}

/* 1 si el jugador ve ese punto: lo que pasa en la niebla no se dibuja. */
static int se_ve(const play_game *g, float x, float y)
{
	return ee_sk_seen(&g->skirmish, mi_equipo, x, y) == EE_A_LA_VISTA;
}

void efectos_sombras(play_game *g, ee_sombras *s, const play_view *v)
{
	const ee_sk_match *m = &g->skirmish;
	float escala;
	size_t i;
	int k;

	(void)v;
	if (!ef.hay_datos || ef.partida != m)
		return;
	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].under_construction) {
			const ee_sk_entity *e = &m->entities[i];
			play_model *pm = andamio_de(g, e, &escala);

			if (pm)
				sombra_modelo(g, s, pm, 0, e->x, e->y, e->dir_x, e->dir_y, escala);
		}
	for (k = 0; k < EE_PLAY_ESCOMBROS; k++) {
		const play_escombro *r = &ef.escombro[k];

		if (r->vivo && se_ve(g, r->x, r->y))
			sombra_modelo(g, s, r->pm, 0, r->x, r->y, r->dir_x, r->dir_y, r->escala);
	}
}

/* De lejos, un proyectil a su tamano no llega a un pixel: se dibuja como poco de diez
 * de largo, sin pasar de cinco veces el suyo (ajuste a ojo: en los datos no lo hay). */
static float escala_visible(const play_view *v, const play_proyectil *p, const float pos[3])
{
	const float *m = v->view.m;
	float w = -(m[8] * pos[0] + m[9] * pos[1] + m[10] * pos[2] + m[11]);
	float px = w > 0.1f ? (p->pm->max[1] - p->pm->min[1]) * p->escala * v->focal_px / w : 10.0f;

	if (px >= 10.0f || !(px > 0.0f))
		return p->escala;
	return p->escala * (px > 2.0f ? 10.0f / px : 5.0f);
}

static void pinta_caido(play_game *g, ee_framebuffer *fb, const play_view *v, play_caido *c,
		float t)
{
	const ee_anim *f = ee_anim_fila(&ef.datos, c->grafico, EE_ANIM_MUERTE);
	const ee_anim *r = ee_anim_fila(&ef.datos, c->grafico, EE_ANIM_RESTO);
	play_model *pm = c->base;
	float dt = t - c->t0, pos[3], apunta[3], n, alto, dura;
	const float *hacia = NULL;
	int fotograma = 0;
	float ladeo = 0.0f;

	if (!pm || dt < 0.0f || t >= c->fin)
		return;
	alto = (pm->max[2] - pm->min[2]) * c->escala;
	pos[0] = c->x;
	pos[1] = c->y;
	pos[2] = c->z;
	switch (c->clase) {
	case CAE_AVION:
		pos[0] += c->vx * dt;
		pos[1] += c->vy * dt;
		pos[2] -= 0.5f * GRAVEDAD * dt * dt;
		pos[2] += 0.5f * alto;
		apunta[0] = c->dir_x;
		apunta[1] = c->dir_y;
		apunta[2] = -0.7f * dt;
		n = sqrtf(1.0f + apunta[2] * apunta[2]);
		for (int k = 0; k < 3; k++)
			apunta[k] /= n;
		hacia = apunta;
		break;
	case CAE_BARCO:
		pos[2] -= dt / (c->fin - c->t0) * 1.2f * alto;
		break;
	case CAE_EDIFICIO:
		/* cada vez mas deprisa */
		n = dt / DERRUMBE_SEGUNDOS;
		pos[2] -= n * n * alto;
		break;
	default:
		dura = f ? f->segundos * (float)f->n : 0.0f;
		if (!f && dt > 0.25f) {
			pm = modelo_quemado(g, c->grafico, pm);
			ladeo = 0.12f;
		}
		if (r && dt >= dura) {
			pm = modelo_de_fila(g, c->grafico, EE_ANIM_RESTO, pm);
			fotograma = ee_anim_fotograma(r, dt - dura, 0);
		} else if (f) {
			pm = modelo_de_fila(g, c->grafico, EE_ANIM_MUERTE, pm);
			fotograma = ee_anim_fotograma(f, dt, 0);
		}
		if (dt > CUERPO_SEGUNDOS)
			pos[2] -= (dt - CUERPO_SEGUNDOS) / HUNDE_SEGUNDOS *
				(c->clase == CAE_CUERPO ? 0.35f * alto : alto);
		break;
	}
	if (!se_ve(g, pos[0], pos[1]))
		return;
	if (fotograma >= pm->node[0].n_frames)
		fotograma = 0;
	dibuja_modelo_libre(g, fb, v, pm, pos, hacia, c->dir_x, c->dir_y, ladeo, c->escala, c->equipo,
		fotograma, EE_BLEND_OPAQUE);
}

void efectos_pinta_modelos(play_game *g, ee_framebuffer *fb, const play_view *v)
{
	const ee_sk_match *m = &g->skirmish;
	float t = tiempo_vista(g), escala, pos[3], otro[3], dir[3], n, u;
	size_t i;
	int k, j;

	if (!ef.hay_datos || ef.partida != m)
		return;
	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].under_construction) {
			const ee_sk_entity *e = &m->entities[i];
			play_model *pm = andamio_de(g, e, &escala);

			if (!pm)
				continue;
			pos[0] = e->x;
			pos[1] = e->y;
			pos[2] = altura_xy(&g->terrain, e->x, e->y);
			dibuja_modelo_libre(g, fb, v, pm, pos, NULL, e->dir_x, e->dir_y, 0.0f, escala, -1, 0,
				EE_BLEND_OPAQUE);
		}
	for (k = 0; k < EE_PLAY_ESCOMBROS; k++) {
		const play_escombro *r = &ef.escombro[k];

		if (!r->vivo || t < r->t0 || !se_ve(g, r->x, r->y))
			continue;
		pos[0] = r->x;
		pos[1] = r->y;
		pos[2] = altura_xy(&g->terrain, r->x, r->y);
		/* asoman mientras cae el edificio */
		u = (t - r->t0) / DERRUMBE_SEGUNDOS;
		if (u < 1.0f)
			pos[2] -= (1.0f - u) * (r->pm->max[2] - r->pm->min[2]) * r->escala;
		dibuja_modelo_libre(g, fb, v, r->pm, pos, NULL, r->dir_x, r->dir_y, 0.0f, r->escala, -1, 0,
			EE_BLEND_OPAQUE);
	}
	for (k = 0; k < EE_PLAY_CAIDOS; k++)
		if (ef.caido[k].fin > t)
			pinta_caido(g, fb, v, &ef.caido[k], t);
	for (k = 0; k < EE_PLAY_PROYECTILES; k++) {
		const play_proyectil *p = &ef.proyectil[k];

		if (!p->pm || p->suma || t < p->t0 || t >= p->t0 + p->dura)
			continue;
		u = (t - p->t0) / p->dura;
		punto_vuelo(p, u, pos);
		if (!se_ve(g, pos[0], pos[1]))
			continue;
		punto_vuelo(p, u + 0.02f, otro);
		for (n = 0.0f, j = 0; j < 3; j++) {
			dir[j] = otro[j] - pos[j];
			n += dir[j] * dir[j];
		}
		n = sqrtf(n);
		if (!(n > 1.0e-6f))
			continue;
		for (j = 0; j < 3; j++)
			dir[j] /= n;
		dibuja_modelo_libre(g, fb, v, p->pm, pos, dir, 0.0f, 1.0f, 0.0f,
			escala_visible(v, p, pos), -1, 0,
			EE_BLEND_OPAQUE);
	}
	for (k = 0; k < EE_PLAY_PARTICULAS; k++) {
		const play_particula *p = &ef.particula[k];
		float dt = t - p->t0, suelo;

		if (!p->pm || dt < 0.0f || dt >= p->vida)
			continue;
		for (j = 0; j < 3; j++)
			pos[j] = p->pos[j] + p->vel[j] * dt;
		if (!se_ve(g, pos[0], pos[1]))
			continue;
		if (p->pesa) {
			pos[2] -= 0.5f * GRAVEDAD * dt * dt;
			suelo = altura_xy(&g->terrain, pos[0], pos[1]);
			if (pos[2] < suelo)
				continue; /* ya ha caido */
		}
		azar_direccion(p->semilla, 9, &dir[0], &dir[1]);
		u = dt / p->vida;
		dibuja_modelo_libre(g, fb, v, p->pm, pos, NULL, dir[0], dir[1], 0.0f,
			p->desde + (p->hasta - p->desde) * u, -1, 0, EE_BLEND_OPAQUE);
	}
	religion_pinta_modelos(g, fb, v);
}

/* Imagen del grafico `id`, con todos sus fotogramas. */
static const play_sprite *sprite_de(play_game *g, int id)
{
	const ee_graphic *grafico;
	play_sprite *s;
	ee_sst_info info;
	void *datos = NULL;
	size_t n = 0, j;
	int idx, archivo = 0, k, cuantos = 1, transparente = 0;

	if (id < 0 || (uint32_t)id >= ef.n_graficos)
		return NULL;
	s = &ef.sprite[id];
	if (s->estado)
		return s->estado == 1 ? s : NULL;
	s->estado = 2;
	grafico = ee_graphics_get(&g->graphics, (uint32_t)id);
	idx = grafico && grafico->texture[0] ? busca_textura(g, grafico->texture, &archivo) : -1;
	if (idx < 0)
		return NULL;
	if (ee_ssa_read(archivo_de(g, archivo), (uint32_t)idx, &datos, &n) == 0 &&
		ee_sst_parse(datos, n, &info) >= 0 && info.n_frames > 0)
		cuantos = info.n_frames < SPRITE_FOTOGRAMAS ? info.n_frames : SPRITE_FOTOGRAMAS;
	free(datos);
	for (k = 0; k < cuantos; k++) {
		if (carga_textura_entrada(archivo_de(g, archivo), idx, k, &s->px[s->n]) != 0)
			break;
		for (j = 0; j < (size_t)s->px[s->n].width * (size_t)s->px[s->n].height; j++)
			transparente |= s->px[s->n].px[j * 4 + 3] < 255;
		s->n++;
	}
	s->suma = !transparente;
	s->estado = s->n ? 1 : 2;
	return s->n ? s : NULL;
}

const ee_image *efecto_textura(play_game *g, int grafico)
{
	const play_sprite *s = sprite_de(g, grafico);

	return s ? &s->px[0] : NULL;
}

/* Una imagen de cara a la camara, de `lado` celdas y con el color `tinte` (o NULL), que no escribe profundidad: asi el
 * humo no recorta lo que se pinta despues. `alfa` va de 0 a 256. */
static void pinta_filas(ee_framebuffer *fb, const play_view *v, const ee_image *img, int suma,
		const unsigned char *tinte, const float pos[3], float lado, int alfa, unsigned semilla,
		int fila0, int fila1)
{
	const float *m = v->view.m;
	float vx = m[0] * pos[0] + m[1] * pos[1] + m[2] * pos[2] + m[3];
	float vy = m[4] * pos[0] + m[5] * pos[1] + m[6] * pos[2] + m[7];
	float w = -(m[8] * pos[0] + m[9] * pos[1] + m[10] * pos[2] + m[11]), px, cx, cy, z;
	const unsigned char *texel = img->px;
	int x0, y0, x1, y1, x, y, ancho = img->width, alto = img->height, nivel;
	float paso_u, paso_v;

	if (gpu_en(fb)) {
		ee_gpu_imagen(img, suma, tinte, pos, lado, (float)alfa / 256.0f, semilla);
		return;
	}
	if (w < 0.2f || alfa <= 0 || ancho < 1 || alto < 1)
		return;
	px = 0.5f * lado * v->focal_px / w;
	if (px < 0.4f)
		return;
	cx = (v->proj.m[0] * vx / w * 0.5f + 0.5f) * (float)fb->width;
	cy = (1.0f - ((v->proj.m[5] * vy - v->proj.m[6] * w) / w * 0.5f + 0.5f)) * (float)fb->height;
	/* un poco hacia la camara, para que el suelo no lo corte por la mitad */
	w -= 0.35f * lado;
	w = w < 0.15f ? 0.15f : w;
	z = (-v->proj.m[10] * w + v->proj.m[11]) / w * 0.5f + 0.5f;
	if (cx + px < 0.0f || cy + px < 0.0f || cx - px >= (float)fb->width ||
		cy - px >= (float)fb->height)
		return;
	x0 = cx - px > 0.0f ? (int)(cx - px) : 0;
	y0 = cy - px > 0.0f ? (int)(cy - px) : 0;
	x1 = cx + px < (float)(fb->width - 1) ? (int)(cx + px) : fb->width - 1;
	y1 = cy + px < (float)(fb->height - 1) ? (int)(cy + px) : fb->height - 1;
	/* el nivel reducido que mas se acerca a su tamano en pantalla */
	for (nivel = 0; img->mips && nivel < img->n_mips && (float)ancho > 3.0f * px; nivel++) {
		texel = nivel ? texel + (size_t)ancho * (size_t)alto * 4 : img->mips;
		ancho = ancho > 1 ? ancho / 2 : 1;
		alto = alto > 1 ? alto / 2 : 1;
	}
	y0 = y0 > fila0 ? y0 : fila0;
	y1 = y1 < fila1 ? y1 : fila1;
	paso_u = (float)ancho / (2.0f * px);
	paso_v = (float)alto / (2.0f * px);
	for (y = y0; y <= y1; y++) {
		int tv = (int)(((float)y + 0.5f - (cy - px)) * paso_v * 256.0f) - 128;

		for (x = x0; x <= x1; x++) {
			size_t i = (size_t)y * (size_t)fb->width + (size_t)x;
			unsigned char *c = fb->color + i * 4;
			int tu, u, q, fu, fv, u1, q1, k, a, canal[4];
			const unsigned char *p[4];

			if (z >= fb->depth[i])
				continue;
			tu = (int)(((float)x + 0.5f - (cx - px)) * paso_u * 256.0f) - 128;
			u = tu < 0 ? 0 : tu >> 8;
			q = tv < 0 ? 0 : tv >> 8;
			if (u >= ancho || q >= alto)
				continue;
			fu = tu < 0 ? 0 : tu & 255;
			fv = tv < 0 ? 0 : tv & 255;
			u1 = u + 1 < ancho ? u + 1 : u;
			q1 = q + 1 < alto ? q + 1 : q;
			/* reflejos distintos para que no se vean todas iguales */
			if (semilla & 1u) {
				u = ancho - 1 - u;
				u1 = ancho - 1 - u1;
			}
			if (semilla & 2u) {
				q = alto - 1 - q;
				q1 = alto - 1 - q1;
			}
			p[0] = texel + ((size_t)q * (size_t)ancho + (size_t)u) * 4;
			p[1] = texel + ((size_t)q * (size_t)ancho + (size_t)u1) * 4;
			p[2] = texel + ((size_t)q1 * (size_t)ancho + (size_t)u) * 4;
			p[3] = texel + ((size_t)q1 * (size_t)ancho + (size_t)u1) * 4;
			for (k = 0; k < 4; k++)
				canal[k] = ((p[0][k] * (256 - fu) + p[1][k] * fu) * (256 - fv) +
					(p[2][k] * (256 - fu) + p[3][k] * fu) * fv) >> 16;
			for (k = 0; tinte && k < 3; k++)
				canal[k] = canal[k] * tinte[k] / 255;
			a = suma ? alfa : canal[3] * alfa / 255;
			for (k = 0; k < 3; k++) {
				int s = suma ? c[k] + canal[k] * a / 256 :
					(canal[k] * a + c[k] * (256 - a)) / 256;

				c[k] = (unsigned char)(s > 255 ? 255 : s);
			}
		}
	}
}

static void pinta_imagen(ee_framebuffer *fb, const play_view *v, const ee_image *img, int suma,
		const unsigned char *tinte, const float pos[3], float lado, int alfa, unsigned semilla)
{
	pinta_filas(fb, v, img, suma, tinte, pos, lado, alfa, semilla, 0, fb->height - 1);
}

void efecto_pinta_imagen(ee_framebuffer *fb, const play_view *v, const ee_image *img, int suma,
		const unsigned char *tinte, const float pos[3], float lado, int alfa, unsigned semilla,
		int fila0, int fila1)
{
	pinta_filas(fb, v, img, suma, tinte, pos, lado, alfa, semilla, fila0, fila1);
}

static int punto_pantalla(const ee_framebuffer *fb, const play_view *v, const float pos[3],
		float sale[3])
{
	const float *m = v->view.m;
	float vx = m[0] * pos[0] + m[1] * pos[1] + m[2] * pos[2] + m[3];
	float vy = m[4] * pos[0] + m[5] * pos[1] + m[6] * pos[2] + m[7];
	float w = -(m[8] * pos[0] + m[9] * pos[1] + m[10] * pos[2] + m[11]);

	if (w < 0.2f)
		return -1;
	sale[0] = (v->proj.m[0] * vx / w * 0.5f + 0.5f) * (float)fb->width;
	sale[1] = (1.0f - ((v->proj.m[5] * vy - v->proj.m[6] * w) / w * 0.5f + 0.5f)) *
		(float)fb->height;
	sale[2] = (-v->proj.m[10] * w + v->proj.m[11]) / w * 0.5f + 0.5f;
	return 0;
}

/* Una flecha de lejos tiene menos de un pixel de grueso y se pierde contra el suelo: va
 * sobre un trazo oscuro de un pixel de su mismo largo. De cerca lo tapa el modelo. */
static void pinta_trazo(ee_framebuffer *fb, const play_view *v, const float a[3], const float b[3])
{
	static const int color[3] = { 52, 36, 22 };
	float p[3], q[3], largo;
	int pasos, k, c;

	if (punto_pantalla(fb, v, a, p) != 0 || punto_pantalla(fb, v, b, q) != 0)
		return;
	largo = fmaxf(fabsf(q[0] - p[0]), fabsf(q[1] - p[1]));
	if (!(largo < 64.0f))
		return;
	if (gpu_en(fb)) {
		ee_gpu_trazo(a, b, 0x342416u, 0.75f);
		return;
	}
	pasos = (int)largo + 1;
	for (k = 0; k <= pasos; k++) {
		float u = (float)k / (float)pasos, x = p[0] + (q[0] - p[0]) * u;
		float y = p[1] + (q[1] - p[1]) * u, z = p[2] + (q[2] - p[2]) * u;
		size_t i;

		if (!(x >= 0.0f && y >= 0.0f && x < (float)fb->width && y < (float)fb->height))
			continue;
		i = (size_t)(int)y * (size_t)fb->width + (size_t)(int)x;
		if (z >= fb->depth[i])
			continue;
		for (c = 0; c < 3; c++)
			fb->color[i * 4 + (size_t)c] =
				(unsigned char)((color[c] * 3 + fb->color[i * 4 + (size_t)c]) / 4);
	}
}

/* La estela de un proyectil: las bocanadas que ha ido soltando, cada una con su edad. */
static void pinta_estela(play_game *g, ee_framebuffer *fb, const play_view *v,
		const play_proyectil *p, float t, int id, int nivel)
{
	const ee_efecto *e = ee_efecto_de(&ef.datos, id), *h;
	const play_sprite *s;
	float cada, vuela = t < p->t0 + p->dura ? t - p->t0 : p->dura, pos[3], u;
	int k, n;

	if (!e || nivel > 3)
		return;
	if (e->tipo == EE_EFECTO_GRUPO) {
		for (k = 0; k < 3; k++)
			pinta_estela(g, fb, v, p, t, e->hijo[k], nivel + 1);
		return;
	}
	h = e->tipo == EE_EFECTO_EMISOR ? ee_efecto_de(&ef.datos, e->hijo[0]) : NULL;
	s = h && h->vida > 0.0f ? sprite_de(g, h->grafico) : NULL;
	if (!s)
		return;
	cada = e->cada > 0.02f ? e->cada : 0.02f;
	if (p->dura > cada * (float)ESTELA_TOPE)
		cada = p->dura / (float)ESTELA_TOPE;
	n = (int)(vuela / cada);
	for (k = 0; k <= n; k++) {
		float nace = (float)k * cada, edad = t - p->t0 - nace;

		if (edad < 0.0f || edad >= h->vida)
			continue;
		punto_vuelo(p, nace / p->dura, pos);
		if (!se_ve(g, pos[0], pos[1]))
			continue;
		pos[2] += h->sube * 0.5f * edad;
		u = edad / h->vida;
		pinta_imagen(fb, v, &s->px[(int)(u * (float)s->n)], s->suma, NULL, pos,
			(h->desde + (h->hasta - h->desde) * u) * TAMANO_EFECTO * 1.5f,
			(int)(256.0f * (h->alfa > 0.0f && h->alfa < 1.0f ? h->alfa : 1.0f) * (1.0f - u)),
			mezcla(p->semilla, (unsigned)k));
	}
}

typedef struct {
	float lejos;
	int cual;
} play_orden;

/* Lo que se ha alejado al cabo de `dt` lo que sale despedido: el aire frena el humo. */
static float frena(float dt)
{
	return dt / (1.0f + 3.0f * dt);
}

static int por_distancia(const void *a, const void *b)
{
	const play_orden *x = (const play_orden *)a, *y = (const play_orden *)b;

	if (x->lejos != y->lejos)
		return x->lejos > y->lejos ? -1 : 1;
	return x->cual - y->cual;
}

void efectos_pinta_luces(play_game *g, ee_framebuffer *fb, const play_view *v)
{
	static play_orden orden[EE_PLAY_PARTICULAS];
	/* la imagen de la sangre es blanca: el color es suposicion */
	static const unsigned char rojo[3] = { 165, 18, 12 };
	const float *m = v->view.m;
	float t = tiempo_vista(g), pos[3], otro[3], dir[3], n, u, dt;
	int k, j, cuantas = 0;

	if (!ef.hay_datos || ef.partida != &g->skirmish)
		return;
	for (k = 0; k < EE_PLAY_PROYECTILES; k++) {
		const play_proyectil *p = &ef.proyectil[k];
		const ee_efecto *bola;
		const play_sprite *s;

		if (t < p->t0 || t >= p->fin)
			continue;
		if (p->estela)
			pinta_estela(g, fb, v, p, t, p->estela, 0);
		if (t >= p->t0 + p->dura)
			continue;
		u = (t - p->t0) / p->dura;
		punto_vuelo(p, u, pos);
		if (!se_ve(g, pos[0], pos[1]))
			continue;
		bola = ee_efecto_de(&ef.datos, p->envuelto);
		s = bola ? sprite_de(g, bola->grafico) : NULL;
		if (s)
			pinta_imagen(fb, v, &s->px[(int)(t * 10.0f) % s->n], s->suma, NULL, pos,
				bola->desde * TAMANO_EFECTO * 1.5f, 256, p->semilla);
		if (!p->pm)
			continue;
		punto_vuelo(p, u + 0.02f, otro);
		for (n = 0.0f, j = 0; j < 3; j++) {
			dir[j] = otro[j] - pos[j];
			n += dir[j] * dir[j];
		}
		n = sqrtf(n);
		if (!(n > 1.0e-6f))
			continue;
		for (j = 0; j < 3; j++)
			dir[j] /= n;
		if (!p->suma) {
			float escala = escala_visible(v, p, pos);
			float medio = 0.5f * (p->pm->max[1] - p->pm->min[1]) * escala;

			if (!p->estela && p->pm->max[1] - p->pm->min[1] >
				4.0f * (p->pm->max[2] - p->pm->min[2])) {
				for (j = 0; j < 3; j++) {
					otro[j] = pos[j] - medio * dir[j];
					pos[j] += medio * dir[j];
				}
				pinta_trazo(fb, v, otro, pos);
			}
			continue;
		}
		dibuja_modelo_libre(g, fb, v, p->pm, pos, dir, 0.0f, 1.0f, 0.0f,
			escala_visible(v, p, pos), -1, 0,
			EE_BLEND_ADD);
	}
	religion_pinta_huracanes(g, fb, v);
	/* de lejos a cerca */
	for (k = 0; k < EE_PLAY_PARTICULAS; k++) {
		const play_particula *p = &ef.particula[k];

		dt = t - p->t0;
		if (p->pm || p->grafico < 0 || !(p->vida > 0.0f) || dt < 0.0f || dt >= p->vida)
			continue;
		for (j = 0; j < 3; j++)
			pos[j] = p->pos[j] + p->vel[j] * frena(dt);
		if (!se_ve(g, pos[0], pos[1]))
			continue;
		orden[cuantas].lejos = -(m[8] * pos[0] + m[9] * pos[1] + m[10] * pos[2] + m[11]);
		orden[cuantas++].cual = k;
	}
	qsort(orden, (size_t)cuantas, sizeof *orden, por_distancia);
	for (k = 0; k < cuantas; k++) {
		const play_particula *p = &ef.particula[orden[k].cual];
		const play_sprite *s = sprite_de(g, p->grafico);
		float alfa;

		if (!s)
			continue;
		dt = t - p->t0;
		u = dt / p->vida;
		for (j = 0; j < 3; j++)
			pos[j] = p->pos[j] + p->vel[j] * frena(dt);
		/* crece deprisa al principio y se va desvaneciendo al final */
		alfa = p->alfa * (u < 0.4f ? 1.0f : (1.0f - u) / 0.6f);
		pinta_imagen(fb, v, &s->px[(int)(u * (float)s->n)], s->suma,
			p->sangre ? rojo : NULL, pos,
			p->desde + (p->hasta - p->desde) * u * (2.0f - u), (int)(256.0f * alfa), p->semilla);
	}
	nuclear_pinta(g, fb, v);
}
