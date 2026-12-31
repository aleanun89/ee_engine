/* SPDX-License-Identifier: GPL-3.0-only */
/* Ordenes de los jugadores como datos; ver ee/ordenes.h. */
#include "ee/ordenes.h"

#include <limits.h>
#include <math.h>
#include <string.h>

/* Que campos lleva cada una. */
#define SEL 1u
#define P 2u
#define Q 4u
#define A 8u
#define B 16u
#define C 32u

#define ENTIDAD { 0, EE_SK_MAX_ENTITIES - 1 }
#define ENTIDAD_O_NADA { -1, EE_SK_MAX_ENTITIES - 1 }
#define TIPO { 1, 0xffff }
#define NUMERO { INT_MIN, INT_MAX }
#define JUGADOR { 0, EE_SK_TEAMS - 1 }
#define SI_NO { 0, 1 }
#define NADA { 0, 0 }

static const struct {
	const char *nombre;
	unsigned campos;
	int limite[3][2]; /* de a, b y c */
} tabla[EE_ORDENES] = {
	[EE_ORD_MUEVE] = { "mueve", SEL | P, { NADA, NADA, NADA } },
	[EE_ORD_AVANZA] = { "avanza", SEL | P, { NADA, NADA, NADA } },
	[EE_ORD_PATRULLA] = { "patrulla", SEL | P, { NADA, NADA, NADA } },
	[EE_ORD_RECOLECTA] = { "recolecta", SEL | A, { { 0, INT_MAX }, NADA, NADA } },
	[EE_ORD_REUNION] = { "reunion", SEL | P | A | B, { { -1, INT_MAX }, SI_NO, NADA } },
	[EE_ORD_ATACA] = { "ataca", SEL | A, { ENTIDAD, NADA, NADA } },
	[EE_ORD_ATACA_RECUERDO] = { "ataca-recuerdo", SEL | A, { { 0, INT_MAX }, NADA, NADA } },
	[EE_ORD_PUEBLA] = { "puebla", SEL | A, { ENTIDAD, NADA, NADA } },
	[EE_ORD_POSA] = { "posa", SEL | A, { ENTIDAD_O_NADA, NADA, NADA } },
	[EE_ORD_CONSTRUYE] = { "construye", SEL | P | A, { TIPO, NADA, NADA } },
	[EE_ORD_OBRA] = { "obra", SEL | A, { ENTIDAD, NADA, NADA } },
	[EE_ORD_REPARA] = { "repara", SEL | A, { ENTIDAD, NADA, NADA } },
	[EE_ORD_MURALLA] = { "muralla", SEL | P | Q | A, { SI_NO, NADA, NADA } },
	[EE_ORD_PUERTA] = { "puerta", SEL | P, { NADA, NADA, NADA } },
	[EE_ORD_BLOQUEA] = { "bloquea", A | B, { ENTIDAD, SI_NO, NADA } },
	[EE_ORD_ENTRENA] = { "entrena", A | B, { ENTIDAD, TIPO, NADA } },
	[EE_ORD_QUITA_ENCARGO] = { "quita-encargo", A | B | C, { ENTIDAD, { 0, EE_SK_QUEUE - 1 }, TIPO } },
	[EE_ORD_INVESTIGA] = { "investiga", A, { TIPO, NADA, NADA } },
	[EE_ORD_QUITA_INVESTIGA] = { "quita-investiga", A, { TIPO, NADA, NADA } },
	[EE_ORD_QUITA_OBRA] = { "quita-obra", A, { ENTIDAD, NADA, NADA } },
	[EE_ORD_EPOCA] = { "epoca", 0, { NADA, NADA, NADA } },
	[EE_ORD_QUITA_EPOCA] = { "quita-epoca", 0, { NADA, NADA, NADA } },
	[EE_ORD_MEJORA] = { "mejora", A | B, { TIPO, { 0, EE_MEJORA_CUANTAS - 1 }, NADA } },
	[EE_ORD_QUITA_MEJORA] = { "quita-mejora", A, { TIPO, NADA, NADA } },
	[EE_ORD_SUBE] = { "sube", SEL | A, { ENTIDAD, NADA, NADA } },
	[EE_ORD_BAJA] = { "baja", SEL | P | A | B, { SI_NO,
		{ EE_SK_MODO_DERECHO, EE_SK_MODO_ATACA }, NADA } },
	[EE_ORD_COMERCIA] = { "comercia", SEL | A, { ENTIDAD, NADA, NADA } },
	[EE_ORD_TRAE] = { "trae", SEL | A, { { EE_RESOURCE_FOOD, EE_RESOURCE_IRON }, NADA, NADA } },
	[EE_ORD_MISIL] = { "misil", SEL | P, { NADA, NADA, NADA } },
	[EE_ORD_CALAMIDAD] = { "calamidad", SEL | P | A | B, { { 0, EE_CAL_TIPOS - 1 }, ENTIDAD_O_NADA, NADA } },
	[EE_ORD_LLEVA_CALAMIDAD] = { "lleva-calamidad", P | A, { NUMERO, NADA, NADA } },
	[EE_ORD_ESTALLA] = { "estalla", SEL, { NADA, NADA, NADA } },
	[EE_ORD_PROPONE] = { "propone", A | B, { JUGADOR, { EE_REL_NEUTRAL, EE_REL_ALIADO }, NADA } },
	[EE_ORD_CONTESTA] = { "contesta", A | B, { JUGADOR, SI_NO, NADA } },
	[EE_ORD_ROMPE] = { "rompe", A, { JUGADOR, NADA, NADA } },
	[EE_ORD_ENVIA] = { "envia", A | B | C, { JUGADOR, { EE_RESOURCE_FOOD, EE_RESOURCE_IRON },
		{ 1, 1000000000 } } },
	[EE_ORD_CAMBIA] = { "cambia", A | B, { { EE_RESOURCE_FOOD, EE_RESOURCE_IRON }, SI_NO, NADA } },
	[EE_ORD_FANATISMO] = { "fanatismo", SEL, { NADA, NADA, NADA } },
	[EE_ORD_SABOTEA] = { "sabotea", SEL | A, { ENTIDAD, NADA, NADA } },
	[EE_ORD_INMEDIATA] = { "inmediata", A | B, { ENTIDAD, SI_NO, NADA } },
	[EE_ORD_ALISTA] = { "alista", SEL, { NADA, NADA, NADA } },
	[EE_ORD_TAPA] = { "tapa", A, { ENTIDAD, NADA, NADA } },
	[EE_ORD_CONVIERTE] = { "convierte", SEL | A, { ENTIDAD, NADA, NADA } },
	[EE_ORD_DESPEGA] = { "despega", SEL | A | B, { { 0, EE_SK_AIRE_CLASES - 1 },
		{ 0, EE_SK_HANGAR }, NADA } },
	[EE_ORD_REUNION_AIRE] = { "reunion-aire", SEL | P | A | B, { { 0, EE_SK_AIRE_CLASES - 1 },
		SI_NO, NADA } },
	[EE_ORD_ACTITUD] = { "actitud", SEL | A, { { 0, EE_SK_ACTITUDES - 1 }, NADA, NADA } },
	[EE_ORD_ARMA] = { "arma", A | B | C, { ENTIDAD, { 0, EE_SK_HUECOS - 1 },
		{ 0, EE_SK_ARMAS - 1 } } },
	[EE_ORD_ESCOLTA] = { "escolta", SEL | A, { ENTIDAD, NADA, NADA } },
	[EE_ORD_EXPLORA] = { "explora", SEL, { NADA, NADA, NADA } }
};

const char *ee_orden_nombre(int que)
{
	return que > EE_ORD_NINGUNA && que < EE_ORDENES ? tabla[que].nombre : NULL;
}

int ee_orden_con_elegidos(int que)
{
	return ee_orden_nombre(que) && (tabla[que].campos & SEL) != 0;
}

static int coordenada(float v)
{
	return v >= -EE_ORDEN_LEJOS && v <= EE_ORDEN_LEJOS; /* falso con NaN */
}

int ee_orden_vale(const ee_orden *o)
{
	const int v[3] = { o->a, o->b, o->c };
	unsigned campos;
	size_t i;
	int k;

	if (!ee_orden_nombre(o->que))
		return -1;
	campos = tabla[o->que].campos;
	for (k = 0; k < 3; k++)
		if ((campos & (A << k)) &&
			(v[k] < tabla[o->que].limite[k][0] || v[k] > tabla[o->que].limite[k][1]))
			return -1;
	if ((campos & P) && (!coordenada(o->x) || !coordenada(o->y)))
		return -1;
	if ((campos & Q) && (!coordenada(o->x2) || !coordenada(o->y2)))
		return -1;
	if (!(campos & SEL))
		return 0;
	if (o->n > EE_SK_MAX_ENTITIES || (o->n && !o->sel))
		return -1;
	for (i = 0; i < o->n; i++)
		if (o->sel[i] < 0 || o->sel[i] >= EE_SK_MAX_ENTITIES)
			return -1;
	return 0;
}

/* ------------------------------------------------------------------ bytes */

static unsigned char *pon32(unsigned char *d, uint32_t v)
{
	d[0] = (unsigned char)v;
	d[1] = (unsigned char)(v >> 8);
	d[2] = (unsigned char)(v >> 16);
	d[3] = (unsigned char)(v >> 24);
	return d + 4;
}

static uint32_t lee32(const unsigned char *d)
{
	return (uint32_t)d[0] | (uint32_t)d[1] << 8 | (uint32_t)d[2] << 16 | (uint32_t)d[3] << 24;
}

static unsigned char *pon_real(unsigned char *d, float v)
{
	uint32_t u;

	memcpy(&u, &v, 4);
	return pon32(d, u);
}

static float lee_real(const unsigned char *d)
{
	uint32_t u = lee32(d);
	float v;

	memcpy(&v, &u, 4);
	return v;
}

/* Un entero con signo de sus 32 bits, sin depender del compilador. */
static int con_signo(uint32_t u)
{
	return u <= 0x7fffffffu ? (int)u : -(int)(0xffffffffu - u) - 1;
}

/* Lo que ocupa sin los elegidos: el tipo, sus numeros y, si los lleva, cuantos son. */
static size_t bytes_fijos(unsigned campos)
{
	size_t n = 1;
	unsigned k;

	for (k = 0; k < 3; k++)
		n += campos & (A << k) ? 4u : 0u;
	return n + (campos & P ? 8u : 0u) + (campos & Q ? 8u : 0u) + (campos & SEL ? 2u : 0u);
}

size_t ee_orden_escribe(const ee_orden *o, unsigned char *d, size_t n)
{
	const int v[3] = { o->a, o->b, o->c };
	unsigned char *p = d;
	unsigned campos;
	size_t i, hacen;
	int k;

	if (ee_orden_vale(o) != 0)
		return 0;
	campos = tabla[o->que].campos;
	hacen = bytes_fijos(campos) + (campos & SEL ? 2 * o->n : 0);
	if (n < hacen)
		return 0;
	*p++ = (unsigned char)o->que;
	for (k = 0; k < 3; k++)
		if (campos & (A << k))
			p = pon32(p, (uint32_t)v[k]);
	if (campos & P)
		p = pon_real(pon_real(p, o->x), o->y);
	if (campos & Q)
		p = pon_real(pon_real(p, o->x2), o->y2);
	if (campos & SEL) {
		*p++ = (unsigned char)o->n;
		*p++ = (unsigned char)(o->n >> 8);
		for (i = 0; i < o->n; i++) {
			*p++ = (unsigned char)o->sel[i];
			*p++ = (unsigned char)(o->sel[i] >> 8);
		}
	}
	return hacen;
}

size_t ee_orden_lee(const unsigned char *d, size_t n, ee_orden *o, int *sel, size_t max)
{
	int v[3] = { 0, 0, 0 }, k;
	const unsigned char *p = d;
	unsigned campos;
	size_t i, hacen;

	memset(o, 0, sizeof *o);
	if (n < 1 || !ee_orden_nombre(d[0]))
		return 0;
	o->que = *p++;
	campos = tabla[o->que].campos;
	hacen = bytes_fijos(campos);
	if (n < hacen)
		return 0;
	for (k = 0; k < 3; k++)
		if (campos & (A << k)) {
			v[k] = con_signo(lee32(p));
			p += 4;
		}
	o->a = v[0];
	o->b = v[1];
	o->c = v[2];
	if (campos & P) {
		o->x = lee_real(p);
		o->y = lee_real(p + 4);
		p += 8;
	}
	if (campos & Q) {
		o->x2 = lee_real(p);
		o->y2 = lee_real(p + 4);
		p += 8;
	}
	if (campos & SEL) {
		o->n = (size_t)p[0] | (size_t)p[1] << 8;
		p += 2;
		if (o->n > max || (n - hacen) / 2 < o->n)
			return 0;
		for (i = 0; i < o->n; i++, p += 2)
			sel[i] = p[0] | p[1] << 8;
		o->sel = sel;
		hacen += 2 * o->n;
	}
	return ee_orden_vale(o) == 0 ? hacen : 0;
}

/* --------------------------------------------------------------- aplicar */

/* El encargo que se quiere quitar: el del puesto `k` o, si la cola ha corrido desde que se dio la
 * orden, el ultimo de ese tipo. */
static int quita_encargo(ee_sk_match *m, int team, const ee_orden *o, float devuelto[7])
{
	const ee_sk_cola *c = ee_sk_queue_of(m, o->a);

	if (!c)
		return -1;
	if (o->b < c->n && c->tipo[o->b] == (uint32_t)o->c)
		return ee_sk_cancel_order(m, team, o->a, o->b, devuelto);
	return ee_sk_cancel_training(m, team, o->a, (uint32_t)o->c, devuelto);
}

int ee_orden_aplica(ee_sk_match *m, int team, const ee_orden *o, ee_orden_resultado *r)
{
	ee_orden_resultado aqui;
	static const int nadie;
	const int *sel;
	size_t n, i;
	int v = 0, cuenta = 0; /* 1: hecha si v > 0; 0: hecha si v es 0 */

	if (!r)
		r = &aqui;
	memset(r, 0, sizeof *r);
	if (!m || team < 0 || team >= m->n_jugadores || ee_orden_vale(o) != 0)
		return 0;
	sel = o->sel ? o->sel : &nadie;
	n = o->sel ? o->n : 0;
	switch (o->que) {
	case EE_ORD_MUEVE: ee_sk_order_move(m, team, sel, n, o->x, o->y); break;
	case EE_ORD_AVANZA: ee_sk_order_attack_move(m, team, sel, n, o->x, o->y); break;
	case EE_ORD_PATRULLA: ee_sk_order_patrol(m, team, sel, n, o->x, o->y); break;
	case EE_ORD_ESCOLTA:
		v = ee_sk_order_escort(m, team, sel, n, o->a);
		cuenta = 1;
		break;
	case EE_ORD_EXPLORA:
		v = ee_sk_order_explore(m, team, sel, n);
		cuenta = 1;
		break;
	case EE_ORD_RECOLECTA: ee_sk_order_gather(m, team, sel, n, o->a); break;
	case EE_ORD_REUNION:
		v = ee_sk_order_rally(m, team, sel, n, o->x, o->y, o->a, o->b);
		cuenta = 1;
		break;
	case EE_ORD_ATACA: ee_sk_order_attack(m, team, sel, n, o->a); break;
	case EE_ORD_ATACA_RECUERDO: ee_sk_order_attack_memory(m, team, sel, n, o->a); break;
	case EE_ORD_PUEBLA:
		v = ee_sk_order_populate(m, team, sel, n, o->a);
		cuenta = 1;
		break;
	case EE_ORD_POSA:
		v = ee_sk_order_land(m, team, sel, n, o->a);
		cuenta = 1;
		break;
	case EE_ORD_CONSTRUYE:
		v = ee_sk_order_build(m, team, sel, n, (uint32_t)o->a, o->x, o->y);
		r->hecha = v >= 0;
		r->valor = v;
		return r->hecha;
	case EE_ORD_OBRA:
		v = ee_sk_order_work(m, team, sel, n, o->a);
		cuenta = 1;
		break;
	case EE_ORD_REPARA:
		v = ee_sk_order_repair(m, team, sel, n, o->a);
		cuenta = 1;
		break;
	case EE_ORD_MURALLA:
		v = ee_sk_order_wall_of(m, team, sel, n, o->a, o->x, o->y, o->x2, o->y2);
		cuenta = 1;
		break;
	case EE_ORD_PUERTA:
		v = ee_sk_order_gate(m, team, sel, n, o->x, o->y);
		r->hecha = v >= 0;
		r->valor = v;
		return r->hecha;
	case EE_ORD_BLOQUEA: v = ee_sk_lock_gate(m, team, o->a, o->b); break;
	case EE_ORD_ENTRENA: v = ee_sk_queue_at(m, team, o->a, (uint32_t)o->b); break;
	case EE_ORD_QUITA_ENCARGO: v = quita_encargo(m, team, o, r->devuelto); break;
	case EE_ORD_INVESTIGA: v = ee_sk_queue_research(m, team, (uint32_t)o->a); break;
	case EE_ORD_QUITA_INVESTIGA:
		v = ee_sk_cancel_research(m, team, (uint32_t)o->a, r->devuelto);
		break;
	case EE_ORD_QUITA_OBRA: v = ee_sk_cancel_work(m, team, o->a, r->devuelto); break;
	case EE_ORD_EPOCA: v = ee_sk_advance_epoch(m, team); break;
	case EE_ORD_QUITA_EPOCA: v = ee_sk_cancel_epoch(m, team, r->devuelto); break;
	case EE_ORD_MEJORA: v = ee_sk_upgrade(m, team, (uint32_t)o->a, o->b); break;
	case EE_ORD_QUITA_MEJORA:
		v = ee_sk_cancel_upgrade(m, team, (uint32_t)o->a, r->devuelto);
		break;
	case EE_ORD_SUBE:
		v = ee_sk_order_board(m, team, sel, n, o->a);
		cuenta = 1;
		break;
	case EE_ORD_BAJA:
		v = ee_sk_order_unload(m, team, sel, n, o->a, o->x, o->y);
		for (i = 0; i < n; i++)
			if (sel[i] >= 0 && (size_t)sel[i] < m->n_entities && m->entities[sel[i]].alive &&
				m->entities[sel[i]].team == team && m->entities[sel[i]].state == EE_SK_UNLOAD)
				m->entities[sel[i]].modo = o->b;
		cuenta = 1;
		break;
	case EE_ORD_COMERCIA:
		v = ee_sk_order_trade(m, team, sel, n, o->a, &r->motivo);
		cuenta = 1;
		break;
	case EE_ORD_TRAE:
		v = ee_sk_order_trade_resource(m, team, sel, n, (uint32_t)o->a);
		cuenta = 1;
		break;
	case EE_ORD_MISIL: v = ee_sk_order_missile(m, team, sel, n, o->x, o->y, &r->falta); break;
	case EE_ORD_CALAMIDAD:
		/* el blanco puede haber dejado su hueco libre */
		if (o->b >= 0 && (size_t)o->b >= m->n_entities)
			return 0;
		v = ee_sk_order_calamity(m, team, sel, n, o->a, o->b, o->x, o->y);
		break;
	case EE_ORD_LLEVA_CALAMIDAD:
		v = ee_sk_move_calamity(m, team, (uint32_t)o->a, o->x, o->y);
		break;
	case EE_ORD_ESTALLA:
		v = ee_sk_order_blow_up(m, team, sel, n);
		cuenta = 1;
		break;
	case EE_ORD_PROPONE: v = ee_sk_propose(m, team, o->a, o->b, &r->motivo); break;
	case EE_ORD_CONTESTA: v = ee_sk_answer(m, team, o->a, o->b); break;
	case EE_ORD_ROMPE: v = ee_sk_break(m, team, o->a); break;
	case EE_ORD_ENVIA: v = ee_sk_send(m, team, o->a, o->b, o->c); break;
	case EE_ORD_CAMBIA: v = ee_sk_market_trade(m, team, o->a, o->b); break;
	case EE_ORD_FANATISMO:
		v = ee_sk_order_fanatic(m, team, sel, n);
		cuenta = 1;
		break;
	case EE_ORD_SABOTEA:
		v = ee_sk_order_sabotage(m, team, sel, n, o->a);
		cuenta = 1;
		break;
	case EE_ORD_INMEDIATA: v = ee_sk_set_instant(m, team, o->a, o->b); break;
	case EE_ORD_ALISTA:
		v = ee_sk_order_enlist(m, team, sel, n);
		cuenta = 1;
		break;
	case EE_ORD_TAPA: v = ee_sk_order_cloak(m, team, o->a); break;
	case EE_ORD_CONVIERTE:
		v = ee_sk_order_convert(m, team, sel, n, o->a);
		cuenta = 1;
		break;
	case EE_ORD_DESPEGA:
		v = ee_sk_order_launch(m, team, sel, n, o->a, o->b);
		cuenta = 1;
		break;
	case EE_ORD_REUNION_AIRE:
		v = ee_sk_order_air_rally(m, team, sel, n, o->a, o->x, o->y, o->b);
		cuenta = 1;
		break;
	case EE_ORD_ACTITUD:
		v = ee_sk_order_stance(m, team, sel, n, o->a);
		cuenta = 1;
		break;
	case EE_ORD_ARMA: v = ee_sk_order_weapon(m, team, o->a, o->b, o->c); break;
	default: return 0;
	}
	r->valor = v;
	r->hecha = cuenta ? v > 0 : v == 0;
	return r->hecha;
}
