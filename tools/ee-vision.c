/* SPDX-License-Identifier: GPL-3.0-only */
/* Comprueba la vision, la ocultacion, los recuerdos y el misil nuclear, sin partida ni
 * ventana y con los datos reales. La salida es la misma en 32 y 64 bits; con --tiempo mide
 * ademas lo que cuesta. */
#define _POSIX_C_SOURCE 200809L

#include "ee/economy.h"
#include "ee/ee.h"
#include "ee/misil.h"
#include "ee/recuerdo.h"
#include "ee/sigilo.h"
#include "ee/ssa.h"
#include "ee/vision.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Lo mismo que EE_SK_CELDA_JUEGO y EE_SK_VELOCIDAD, que son de la partida. */
#define CELDA_JUEGO 0.70710678f
#define VELOCIDAD 6.0f
#define ID_TRIDENT 133u
#define ID_TRITON 134u
#define ID_SEA_KING 290u
#define ID_FRAGATA 246u
#define PASO 0.1f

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
	return a - b < 0.001f && b - a < 0.001f;
}

static uint32_t azar(uint32_t *s)
{
	*s = *s * 1664525u + 1013904223u;
	return *s >> 8;
}

/* ---- una partida de mentira ---- */

typedef struct {
	uint32_t tipo;
	int dueno, viva, clase, movil;
	float x, y, radio, sonar, vida;
	ee_oculto oculto;
} pieza;

typedef struct {
	pieza *piezas;
	size_t n;
	const ee_vision *v;
} tablero;

static int ojo_de(const void *datos, size_t i, ee_vision_ojo *ojo)
{
	const pieza *p = &((const tablero *)datos)->piezas[i];

	if (!p->viva)
		return 0;
	ojo->x = p->x;
	ojo->y = p->y;
	ojo->radio = p->radio;
	ojo->sonar = p->sonar;
	ojo->jugador = p->dueno;
	return 1;
}

static int foto_de(const void *datos, size_t i, ee_foto *f)
{
	const tablero *t = (const tablero *)datos;
	const pieza *p = &t->piezas[i];

	if (!p->viva)
		return 0;
	memset(f, 0, sizeof *f);
	f->tipo = p->tipo;
	f->dueno = p->dueno;
	f->x = p->x;
	f->y = p->y;
	f->medio = p->movil ? 0.0f : 0.7f;
	f->vida = p->vida;
	f->movil = p->movil;
	f->la_ven = ee_oculto_quien_ve(&p->oculto, p->clase, t->v, p->dueno, p->x, p->y, f->medio);
	return 1;
}

static pieza pon(int dueno, float x, float y, float radio, float sonar)
{
	pieza p;

	memset(&p, 0, sizeof p);
	p.dueno = dueno;
	p.viva = p.movil = 1;
	p.x = x;
	p.y = y;
	p.radio = radio;
	p.sonar = sonar;
	p.vida = 1.0f;
	return p;
}

static int lo_ve(const tablero *t, size_t i, int jugador)
{
	const pieza *p = &t->piezas[i];

	return ee_oculto_ve(&p->oculto, p->clase, t->v, p->dueno, jugador, p->x, p->y);
}

/* ---- datos ---- */

static void prueba_datos(const ee_economy_db *eco, const ee_sigilo_db *sig)
{
	static const uint32_t submarinos[] = { 250, 131, 132, 133, 134 };
	/* galera, acorazado, crucero, portaaviones, helicoptero de ataque, antiaereo */
	static const uint32_t sordos[] = { 97, 118, 44, 126, 140, 147, 32, 41 };
	static const uint32_t oyen[] = { 246, 193, 234, 290, 51, 250, 131, 132, 47, 466 };
	uint32_t i;

	for (i = 0; i < 5; i++) {
		const ee_economy_object *o = ee_economy_get(eco, submarinos[i]);

		espera(o && ee_oculto_clase(sig, o) == EE_OCULTO_SUMERGIDO &&
			casi(ee_sigilo_de(sig, o->id)->sigilo, 14.0f), "los cinco submarinos, +816 = 14");
	}
	espera(ee_oculto_clase(sig, ee_economy_get(eco, 674)) == EE_OCULTO_SIGILO &&
		casi(ee_sigilo_de(sig, 674)->sigilo, 4.0f), "francotirador: sigilo 4");
	espera(ee_oculto_clase(sig, ee_economy_get(eco, 41)) == EE_OCULTO_NO &&
		ee_oculto_clase(sig, ee_economy_get(eco, ID_SEA_KING)) == EE_OCULTO_NO,
		"ni el capitolio ni el helicoptero se ocultan");
	for (i = 0; i < sizeof sordos / sizeof *sordos; i++)
		espera(!(ee_sigilo_sonar(sig, eco, ee_economy_get(eco, sordos[i])) > 0.0f),
			"no descubre submarinos quien no puede atacarlos");
	for (i = 0; i < sizeof oyen / sizeof *oyen; i++) {
		const ee_economy_object *o = ee_economy_get(eco, oyen[i]);

		espera(o && casi(ee_sigilo_sonar(sig, eco, o), o->sight),
			"fragatas, Sea King, submarinos y torres los descubren hasta donde ven");
	}
	espera(!(ee_sigilo_sonar(sig, eco, ee_economy_get(eco, ID_TRIDENT)) > 0.0f),
		"el nuclear no descubre a otros submarinos");
	espera(casi(ee_sigilo_de(sig, 143)->alcance_min, 3.0f) &&
		casi(ee_sigilo_de(sig, 105)->alcance_min, 1.0f) &&
		casi(ee_sigilo_de(sig, ID_TRIDENT)->alcance_min, 0.0f), "alcances minimos");
	espera(ee_sigilo_de(sig, ID_TRITON)->sale_vertical &&
		!ee_sigilo_de(sig, ID_FRAGATA)->sale_vertical, "el misil sale hacia arriba");
	printf("detectores de submarinos (objeto, vision y sonar en celdas del juego):\n");
	for (i = 0; i < eco->n_objects; i++) {
		const ee_economy_object *o = ee_economy_get(eco, i);
		float s = o ? ee_sigilo_sonar(sig, eco, o) : 0.0f;

		if (s > 0.0f)
			printf("  %3u %-34s %4.1f %4.1f\n", (unsigned)i, o->name, (double)o->sight, (double)s);
	}
}

/* ---- vision ---- */

/* Compara la rejilla con la cuenta directa, celda a celda. */
static int circulos_bien(float ancho, float alto, size_t n, uint32_t semilla)
{
	pieza *p = (pieza *)ee_calloc(n, sizeof *p);
	tablero t = { p, n, NULL };
	ee_vision v;
	int i, j, bien = 1;
	size_t k;

	for (k = 0; k < n; k++) {
		/* algunos fuera del mapa, para los bordes */
		p[k] = pon((int)(azar(&semilla) % 16), (float)(azar(&semilla) % 4096) / 4096.0f * (ancho +
			4.0f) - 2.0f, (float)(azar(&semilla) % 4096) / 4096.0f * (alto + 4.0f) - 2.0f,
			(float)(azar(&semilla) % 1000) / 100.0f, 0.0f);
	}
	if (ee_vision_crea(&v, ancho, alto, 0) != 0) {
		free(p);
		return 0;
	}
	ee_vision_completa(&v, ojo_de, &t, n);
	for (j = 0; j < v.filas; j++)
		for (i = 0; i < v.columnas; i++) {
			float cx = ((float)i + 0.5f) * (float)v.celda, cy = ((float)j + 0.5f) * (float)v.celda;
			ee_jugadores debe = 0, puede = 0, hay = v.visible[j * v.columnas + i];

			for (k = 0; k < n; k++) {
				float dx = p[k].x - cx, dy = p[k].y - cy, d2 = dx * dx + dy * dy;
				float r = p[k].radio;
				int suya = p[k].x >= 0.0f && p[k].y >= 0.0f && p[k].x < ancho && p[k].y < alto &&
					(int)p[k].x / v.celda == i && (int)p[k].y / v.celda == j;

				if (!(r > 0.0f))
					continue;
				/* margen para el redondeo de la raiz justo en el borde */
				if (d2 <= r * r - 0.01f || suya)
					debe |= EE_JUGADOR(p[k].dueno);
				if (d2 <= r * r + 0.01f || suya)
					puede |= EE_JUGADOR(p[k].dueno);
			}
			if ((debe & ~hay) || (hay & ~puede) || (hay & ~v.explorado[j * v.columnas + i]))
				bien = 0;
		}
	ee_vision_libera(&v);
	free(p);
	return bien;
}

static void prueba_vision(void)
{
	pieza p[2];
	tablero t = { p, 2, NULL };
	ee_vision v;
	int k, cambia = 0;

	espera(circulos_bien(64.0f, 48.0f, 40, 1), "circulos iguales a la cuenta directa");
	espera(circulos_bien(97.5f, 31.2f, 60, 7), "lo mismo con lados que no son enteros");
	espera(circulos_bien(1.0f, 1.0f, 3, 3), "mapa de una celda");
	espera(ee_vision_crea(&v, 0.0f, 10.0f, 0) != 0, "un mapa vacio no vale");
	espera(ee_vision_ve(NULL, 0, 5.0f, 5.0f) && ee_vision_quien_ve(NULL, 1.0f, 1.0f, 0.0f) ==
		0xffffu, "sin vision todo esta a la vista");

	p[0] = pon(0, 10.5f, 10.5f, 4.0f, 0.0f);
	p[1] = pon(3, 40.5f, 10.5f, 4.0f, 0.0f);
	espera(ee_vision_crea(&v, 64.0f, 64.0f, 0) == 0, "crea");
	espera(ee_vision_estado(&v, 0, 10.5f, 10.5f) == EE_SIN_EXPLORAR, "al crear, nada");
	for (k = 0; k < 4; k++)
		cambia += ee_vision_paso(&v, ojo_de, &t, 2, PASO);
	espera(!cambia && !ee_vision_ve(&v, 0, 10.5f, 10.5f), "a media vuelta no cambia lo visto");
	cambia = ee_vision_paso(&v, ojo_de, &t, 2, PASO + 0.01f);
	espera(cambia && ee_vision_ve(&v, 0, 10.5f, 14.5f) && !ee_vision_ve(&v, 0, 10.5f, 15.5f),
		"al acabar la vuelta ve hasta su radio");
	espera(!ee_vision_ve(&v, 0, 40.5f, 10.5f) && ee_vision_ve(&v, 3, 40.5f, 10.5f),
		"cada jugador, lo suyo");
	ee_vision_alia(&v, 0, EE_JUGADOR(3));
	espera(ee_vision_ve(&v, 0, 40.5f, 10.5f) && !ee_vision_ve(&v, 3, 10.5f, 10.5f),
		"el aliado comparte, sin rehacer nada, y solo en el sentido pedido");
	espera(ee_vision_quien_ve(&v, 40.5f, 10.5f, 0.0f) == (EE_JUGADOR(0) | EE_JUGADOR(3)),
		"quien ve un sitio, con los aliados");
	ee_vision_alia(&v, 0, 0);
	p[0].x = 30.5f;
	ee_vision_completa(&v, ojo_de, &t, 2);
	espera(ee_vision_estado(&v, 0, 10.5f, 10.5f) == EE_EXPLORADO &&
		ee_vision_estado(&v, 0, 60.5f, 60.5f) == EE_SIN_EXPLORAR, "lo que deja atras, con niebla");
	ee_vision_revela(&v, EE_JUGADOR(0));
	espera(ee_vision_estado(&v, 0, 60.5f, 60.5f) == EE_EXPLORADO &&
		ee_vision_estado(&v, 3, 60.5f, 60.5f) == EE_SIN_EXPLORAR, "mapa revelado para uno");
	espera(ee_vision_estado(&v, 0, -1.0f, 5.0f) == EE_SIN_EXPLORAR &&
		ee_vision_estado(&v, 0, 64.0f, 5.0f) == EE_SIN_EXPLORAR, "fuera del mapa, nada");
	{
		unsigned char velo[64 * 64];

		memset(velo, 0, sizeof velo);
		espera(ee_vision_velo(&v, 0, velo, 255) == 64 * 64 && velo[10 * 64 + 30] == 255 &&
			velo[10 * 64 + 10] == EE_VELO_NIEBLA && ee_vision_velo(&v, 0, velo, 255) == 0,
			"velo del dibujo");
		memset(velo, 0, sizeof velo);
		(void)ee_vision_velo(&v, 0, velo, 40);
		espera(velo[10 * 64 + 30] == 40 && velo[0] == 40, "el velo cambia poco a poco");
	}
	ee_vision_libera(&v);
}

static int media_izquierda(const void *datos, float x, float y)
{
	(void)datos;
	(void)y;
	return x < 60.0f;
}

/* Un explorador acaba viendo todos los bloques a los que puede ir. */
static void prueba_explorador(void)
{
	pieza p = pon(2, 5.0f, 5.0f, 4.0f, 0.0f);
	tablero t = { &p, 1, NULL };
	ee_vision v;
	float x = 0.0f, y = 0.0f;
	int viajes = 0, que;

	(void)ee_vision_crea(&v, 120.0f, 90.0f, 0);
	ee_vision_completa(&v, ojo_de, &t, 1);
	while ((que = ee_vision_por_explorar(&v, 2, p.x, p.y, media_izquierda, NULL, &x, &y)) ==
		EE_SIN_EXPLORAR && viajes < 1000) {
		p.x = x;
		p.y = y;
		ee_vision_completa(&v, ojo_de, &t, 1);
		viajes++;
	}
	espera(que == EE_EXPLORADO && viajes >= 80 && viajes <= 8 * 12,
		"el explorador recorre lo que puede y despues vuelve a lo mas viejo");
	espera(!ee_vision_ve(&v, 2, 100.0f, 50.0f) &&
		ee_vision_estado(&v, 2, 100.0f, 50.0f) == EE_SIN_EXPLORAR, "sin entrar donde no pasa");
	printf("explorador: %d viajes en media isla de 60 x 90 celdas\n", viajes);
	ee_vision_libera(&v);
}

/* ---- ocultacion ---- */

static void prueba_ocultacion(const ee_economy_db *eco, const ee_sigilo_db *sig)
{
	float fragata = ee_economy_get(eco, ID_FRAGATA)->sight * CELDA_JUEGO;
	float galera = 8.0f * CELDA_JUEGO, sub = ee_economy_get(eco, 131)->sight * CELDA_JUEGO;
	pieza p[4];
	tablero t = { p, 4, NULL };
	ee_vision v;
	int k;

	(void)ee_vision_crea(&v, 128.0f, 128.0f, 1);
	t.v = &v;
	/* 0: submarino del jugador 0; 1: galera del 1; 2: fragata del 1, lejos; 3: del 2 */
	p[0] = pon(0, 50.5f, 50.5f, sub, 0.0f);
	p[0].clase = ee_oculto_clase(sig, ee_economy_get(eco, 131));
	p[1] = pon(1, 53.5f, 50.5f, galera, 0.0f);
	p[2] = pon(1, 100.5f, 50.5f, fragata, ee_sigilo_sonar(sig, eco, ee_economy_get(eco,
		ID_FRAGATA)) * CELDA_JUEGO);
	p[3] = pon(2, 10.5f, 10.5f, 5.0f, 0.0f);
	ee_vision_alia(&v, 2, EE_JUGADOR(0));
	ee_vision_alia(&v, 0, EE_JUGADOR(2));
	ee_vision_completa(&v, ojo_de, &t, 4);
	espera(ee_vision_ve(&v, 1, 50.5f, 50.5f) && !lo_ve(&t, 0, 1),
		"una galera al lado no ve al submarino, aunque vea el agua");
	espera(lo_ve(&t, 0, 0) && lo_ve(&t, 0, 2), "su dueno y su aliado si");
	espera(lo_ve(&t, 1, 0) && lo_ve(&t, 1, 2), "el submarino ve a la galera, y su aliado");
	p[2].x = 50.5f + fragata - 1.0f;
	ee_vision_completa(&v, ojo_de, &t, 4);
	espera(lo_ve(&t, 0, 1), "la fragata lo descubre al entrar en su vision");
	espera(ee_oculto_quien_ve(&p[0].oculto, p[0].clase, &v, 0, 50.5f, 50.5f, 0.0f) ==
		(EE_JUGADOR(0) | EE_JUGADOR(1) | EE_JUGADOR(2)), "lista de los que lo ven");
	p[2].x = 50.5f + fragata + 1.0f;
	ee_vision_completa(&v, ojo_de, &t, 4);
	espera(!lo_ve(&t, 0, 1), "y lo pierde al alejarse");
	p[2].x = 50.5f;
	p[2].viva = 0;
	ee_vision_completa(&v, ojo_de, &t, 4);
	espera(!lo_ve(&t, 0, 1), "o al hundirse");

	/* dispara a la galera */
	ee_oculto_ataca(&p[0].oculto, &v, 1, p[0].x, p[0].y);
	espera(lo_ve(&t, 0, 1) && !lo_ve(&t, 0, 5), "al atacar lo ve el atacado, y nadie mas");
	for (k = 0; k < 49; k++)
		ee_oculto_paso(&p[0].oculto, PASO);
	espera(lo_ve(&t, 0, 1), "casi cinco segundos despues, todavia");
	ee_oculto_paso(&p[0].oculto, PASO * 2.0f);
	espera(!lo_ve(&t, 0, 1) && !p[0].oculto.a_quien, "y despues vuelve a ocultarse");
	p[1].x = 90.5f;
	ee_vision_completa(&v, ojo_de, &t, 4);
	ee_oculto_ataca(&p[0].oculto, &v, 1, p[0].x, p[0].y);
	espera(!ee_vision_ve(&v, 1, 50.5f, 50.5f) && lo_ve(&t, 0, 1),
		"el atacado lo ve aunque no alcance a ver el sitio");
	espera(ee_oculto_ve(&p[0].oculto, p[0].clase, NULL, 0, 7, 0.0f, 0.0f),
		"sin vision no hay ocultacion");
	memset(&p[0].oculto, 0, sizeof p[0].oculto);
	v.sin_niebla = 1;
	espera(lo_ve(&t, 1, 5) && !lo_ve(&t, 0, 5), "sin niebla se ve todo menos lo sumergido");
	v.sin_niebla = 0;

	/* sigilo: solo de cerca */
	p[0].clase = EE_OCULTO_SIGILO;
	p[1].x = 53.5f;
	ee_vision_completa(&v, ojo_de, &t, 4);
	espera(!lo_ve(&t, 0, 1), "un francotirador a la vista sigue oculto");
	p[0].oculto.cerca = EE_JUGADOR(1);
	espera(lo_ve(&t, 0, 1), "hasta que se acercan");
	ee_vision_libera(&v);
}

/* ---- recuerdos ---- */

static void prueba_recuerdos(void)
{
	pieza p[3];
	tablero t = { p, 3, NULL };
	const ee_recuerdo *a;
	ee_recuerdos r;
	ee_vision v;
	float ahora = 0.0f;
	int k;

	(void)ee_vision_crea(&v, 128.0f, 128.0f, 0);
	ee_recuerdos_crea(&r);
	t.v = &v;
	p[0] = pon(0, 20.5f, 20.5f, 6.0f, 0.0f); /* mira */
	p[1] = pon(1, 24.5f, 20.5f, 2.0f, 0.0f); /* edificio ajeno */
	p[1].movil = 0;
	p[1].tipo = 47;
	p[2] = pon(1, 22.5f, 22.5f, 2.0f, 0.0f); /* unidad ajena */
	p[2].tipo = 20;
#define MIRA() (ee_vision_completa(&v, ojo_de, &t, 3), \
	ee_recuerdos_completa(&r, &v, foto_de, &t, 3, ahora))
	MIRA();
	espera(ee_recuerdos_busca(&r, 1, 0) && ee_recuerdos_busca(&r, 2, 0) &&
		!ee_recuerdos_busca(&r, 0, 0) && !ee_recuerdos_busca(&r, 1, 1),
		"se apunta lo ajeno que se ve, no lo propio");
	p[0].x = 90.5f;
	ahora = 10.0f;
	MIRA();
	p[1].tipo = 461; /* mejora sin que nadie mire */
	p[1].vida = 0.5f;
	MIRA();
	a = ee_recuerdos_busca(&r, 1, 0);
	espera(a && a->foto.tipo == 47 && casi(a->foto.vida, 1.0f) && casi(a->cuando, 0.0f),
		"el edificio se recuerda como se vio");
	p[1].viva = 0;
	MIRA();
	espera(ee_recuerdos_busca(&r, 1, 0) != NULL, "aunque haya caido");
	/* otra cosa ocupa su hueco en la lista de entidades */
	p[1] = pon(1, 5.5f, 100.5f, 2.0f, 0.0f);
	MIRA();
	a = ee_recuerdos_busca(&r, 1, 0);
	espera(a && a->foto.tipo == 47 && casi(a->foto.x, 24.5f),
		"y aunque otra use su hueco");
	p[0].x = 20.5f;
	MIRA();
	espera(!ee_recuerdos_busca(&r, 1, 0), "al volver a mirar se olvida");
	p[0].x = 90.5f;
	ahora = 60.0f;
	MIRA();
	espera(ee_recuerdos_busca(&r, 2, 0) != NULL, "una unidad se recuerda un rato");
	ahora = 71.0f;
	MIRA();
	espera(!ee_recuerdos_busca(&r, 2, 0), "y despues caduca");

	/* dos que miran en momentos distintos: cada uno, su recuerdo */
	p[0] = pon(0, 20.5f, 20.5f, 6.0f, 0.0f);
	p[1] = pon(1, 24.5f, 20.5f, 0.0f, 0.0f);
	p[1].movil = 0;
	p[1].tipo = 47;
	p[2] = pon(2, 28.5f, 20.5f, 6.0f, 0.0f);
	MIRA();
	espera(ee_recuerdos_busca(&r, 1, 0) == ee_recuerdos_busca(&r, 1, 2), "mismo apunte");
	p[0].x = 90.5f;
	MIRA();
	p[1].tipo = 461;
	MIRA();
	espera(ee_recuerdos_busca(&r, 1, 0)->foto.tipo == 47 &&
		ee_recuerdos_busca(&r, 1, 2)->foto.tipo == 461, "cada uno, como lo vio");
	p[0].x = 20.5f;
	MIRA();
	espera(ee_recuerdos_busca(&r, 1, 0) == ee_recuerdos_busca(&r, 1, 2), "y otra vez el mismo");
	for (k = 0; k < 40; k++) { /* a trozos, como en la partida */
		(void)ee_vision_paso(&v, ojo_de, &t, 3, PASO);
		ee_recuerdos_paso(&r, &v, foto_de, &t, 3, ahora, PASO);
	}
	espera(ee_recuerdos_busca(&r, 1, 0) && r.n <= 8, "los apuntes se reutilizan");
#undef MIRA
	ee_recuerdos_libera(&r);
	ee_vision_libera(&v);
}

/* ---- misil ---- */

static int caidos;

static void cae(void *datos, const ee_misil *q)
{
	float *donde = (float *)datos;

	caidos++;
	donde[0] = q->x1;
	donde[1] = q->y1;
}

static void que_destruye(const ee_economy_db *eco, const ee_misil_tipo *t)
{
	static const uint32_t blancos[] = { 32, 30, 155, 101, 146, 37, 34, 47, 466, 472, 65, 35, 41, 58,
		126, 290 };
	size_t i;

	printf("%s: golpe %.0f, radio %.1f celdas del juego, uno cada %.0f s, alcance %.0f\n",
		ee_economy_get(eco, t->lanzador)->name, (double)t->golpe,
		(double)(t->radio / CELDA_JUEGO), (double)t->recarga, (double)(t->alcance / CELDA_JUEGO));
	for (i = 0; i < sizeof blancos / sizeof *blancos; i++) {
		const ee_economy_object *o = ee_economy_get(eco, blancos[i]);
		float dano = o ? ee_misil_dano(eco, t, o) : 0.0f;
		int tiros = dano > 0.0f ? (int)(o->hit_points / dano) : 0;

		if (!o)
			continue;
		if (dano > 0.0f && (float)tiros * dano < o->hit_points)
			tiros++;
		printf("  %3u %-34s vida %5.0f  dano %5.0f  misiles %d\n", (unsigned)o->id, o->name,
			(double)o->hit_points, (double)dano, tiros);
	}
}

static void prueba_misil(const ee_economy_db *eco, const ee_sigilo_db *sig)
{
	const ee_economy_object *presa;
	ee_misil_tipo t, u;
	ee_misiles m;
	pieza p[2];
	tablero tab = { p, 2, NULL };
	ee_vision v;
	float x, y, z, dir[3], donde[2] = { 0.0f, 0.0f }, tarda;
	int pasos = 0;

	memset(&m, 0, sizeof m);
	espera(ee_misil_tipo_de(eco, sig, ID_TRIDENT, CELDA_JUEGO, VELOCIDAD, &t) == 0 &&
		ee_misil_tipo_de(eco, sig, ID_TRITON, CELDA_JUEGO, VELOCIDAD, &u) == 0,
		"los dos nucleares lanzan misiles");
	espera(casi(t.golpe, 800.0f) && casi(u.golpe, 1000.0f) && casi(t.recarga, 15.0f) &&
		casi(t.alcance, 24.0f * CELDA_JUEGO) && casi(t.radio, CELDA_JUEGO) &&
		t.proyectil == 231 && casi(t.alcance_min, 0.0f), "con los valores de los datos");
	espera(ee_misil_tipo_de(eco, sig, 131, CELDA_JUEGO, VELOCIDAD, &u) != 0 &&
		ee_misil_tipo_de(eco, sig, 143, CELDA_JUEGO, VELOCIDAD, &u) != 0,
		"ni el torpedero ni la artilleria");
	(void)ee_misil_tipo_de(eco, sig, ID_TRITON, CELDA_JUEGO, VELOCIDAD, &u);
	espera(casi(ee_misil_dano(eco, &t, ee_economy_get(eco, 41)), 800.0f) &&
		casi(ee_misil_dano(eco, &t, ee_economy_get(eco, 472)), 400.0f),
		"entero contra edificios y la mitad contra murallas");
	espera(!(ee_misil_dano(eco, &t, ee_economy_get(eco, 126)) > 0.0f) &&
		!(ee_misil_dano(eco, &t, ee_economy_get(eco, 250)) > 0.0f) &&
		!(ee_misil_dano(eco, &t, ee_economy_get(eco, ID_SEA_KING)) > 0.0f),
		"nada contra barcos, submarinos ni helicopteros");
	que_destruye(eco, &t);
	que_destruye(eco, &u);
	presa = ee_economy_get(eco, 231);
	espera(!ee_misil_interceptable(eco, ee_economy_get(eco, 741), presa) &&
		!ee_misil_interceptable(eco, ee_economy_get(eco, 147), presa),
		"nada para el misil del submarino");
	if (ee_economy_get(eco, 750) && ee_economy_get(eco, 741))
		espera(ee_misil_interceptable(eco, ee_economy_get(eco, 741), ee_economy_get(eco, 750)) &&
			!ee_misil_interceptable(eco, ee_economy_get(eco, 147), ee_economy_get(eco, 750)),
			"el antimisiles solo para el ICBM de la expansion");

	(void)ee_vision_crea(&v, 100.0f, 100.0f, 1);
	p[0] = pon(0, 20.5f, 20.5f, ee_economy_get(eco, ID_TRIDENT)->sight * CELDA_JUEGO, 0.0f);
	p[1] = pon(0, 30.5f, 20.5f, 3.0f, 0.0f); /* el que apunta */
	ee_vision_completa(&v, ojo_de, &tab, 2);
	espera(ee_misil_puede(&t, &v, 0, 0.0f, 20.5f, 20.5f, 30.5f, 20.5f, 1) == EE_MISIL_OK,
		"con alguien que mira, lanza a 10 celdas");
	espera(ee_misil_puede(&t, &v, 0, 3.0f, 20.5f, 20.5f, 30.5f, 20.5f, 1) == EE_MISIL_RECARGA,
		"recargando, no");
	p[1].viva = 0;
	ee_vision_completa(&v, ojo_de, &tab, 2);
	espera(ee_misil_puede(&t, &v, 0, 0.0f, 20.5f, 20.5f, 30.5f, 20.5f, 1) == EE_MISIL_NO_SE_VE &&
		ee_misil_puede(&t, &v, 0, 0.0f, 20.5f, 20.5f, 30.5f, 20.5f, 0) == EE_MISIL_OK,
		"sin nadie que mire, solo al suelo ya explorado");
	espera(ee_misil_puede(&t, &v, 0, 0.0f, 20.5f, 20.5f, 20.5f, 30.5f, 0) ==
		EE_MISIL_SIN_EXPLORAR && ee_misil_puede(&t, &v, 0, 0.0f, 20.5f, 20.5f, -1.0f, 0.0f, 0) ==
		EE_MISIL_FUERA, "ni a lo que no se ha visto ni fuera del mapa");
	espera(ee_misil_puede(&t, NULL, 0, 0.0f, 0.0f, 0.0f, 17.5f, 0.0f, 0) == EE_MISIL_LEJOS &&
		ee_misil_puede(&t, NULL, 0, 0.0f, 0.0f, 0.0f, 16.9f, 0.0f, 0) == EE_MISIL_OK,
		"alcance de 24 celdas del juego");
	u.alcance_min = 2.0f;
	espera(ee_misil_puede(&u, NULL, 0, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0) == EE_MISIL_CERCA,
		"alcance minimo, si lo hubiera");
	ee_vision_libera(&v);

	ee_misiles_lanza(&m, &t, 0, 0, 10.0f, 10.0f, 26.0f, 10.0f, EE_JUGADOR(1));
	ee_misiles_lanza(&m, &t, 0, 0, 10.0f, 10.0f, 10.0f, 10.0f, 0);
	tarda = m.lista[0].total;
	ee_misil_donde(&m.lista[0], &x, &y, &z, dir);
	espera(casi(x, 10.0f) && casi(z, 0.0f) && casi(dir[2], 1.0f), "sale hacia arriba");
	while (m.n && pasos < 1000) {
		ee_misiles_paso(&m, 0.05f, cae, donde);
		if (pasos == 24 && m.n) {
			ee_misil_donde(&m.lista[0], &x, &y, &z, dir);
			espera(m.n == 1 && casi(z, EE_MISIL_ALTURA) && casi(dir[0], 1.0f) && x > 10.0f &&
				x < 26.0f, "a medio camino va recto hacia el punto");
		}
		pasos++;
	}
	espera(caidos == 2 && casi(donde[0], 26.0f) && (float)pasos * 0.05f >= tarda - 0.001f &&
		(float)pasos * 0.05f <= tarda + 0.1f,
		"cae en su punto");
	printf("vuelo a 16 celdas: %.2f s\n", (double)tarda);
	espera(casi(ee_misil_a_la_huella(5.0f, 5.0f, 5.5f, 5.0f, 1.0f, 0.0f, 1.0f, 1.0f), 0.0f) &&
		casi(ee_misil_a_la_huella(9.0f, 5.0f, 5.0f, 5.0f, 1.0f, 0.0f, 1.0f, 1.0f), 3.0f) &&
		casi(ee_misil_a_la_huella(5.0f, 9.0f, 5.0f, 5.0f, 0.0f, 1.0f, 2.0f, 1.0f), 2.0f),
		"distancia a una huella");
	ee_misiles_libera(&m);
}

/* ---- tamano y coste ---- */

static double reloj(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec * 1000.0 + (double)t.tv_nsec / 1.0e6;
}

static uint32_t resumen(uint32_t h, const void *datos, size_t n)
{
	const unsigned char *b = (const unsigned char *)datos;
	size_t i;

	for (i = 0; i < n; i++)
		h = (h ^ b[i]) * 16777619u;
	return h;
}

static void prueba_grande(float lado, size_t n, int con_tiempo)
{
	pieza *p = (pieza *)ee_calloc(n, sizeof *p);
	tablero t = { p, n, NULL };
	uint32_t s = 12345, h = 2166136261u;
	double total = 0.0, peor = 0.0, total_r = 0.0, peor_r = 0.0, t_velo;
	unsigned char *velo;
	ee_recuerdos r;
	ee_vision v;
	size_t i, vivos = 0;
	int k, pasos = 100;

	for (i = 0; i < n; i++) {
		p[i] = pon((int)(azar(&s) % 16), (float)(azar(&s) % 65536) / 65536.0f * lado,
			(float)(azar(&s) % 65536) / 65536.0f * lado,
			(float)(2 + azar(&s) % 10) * CELDA_JUEGO, i % 3 ? 0.0f : 9.0f * CELDA_JUEGO);
		p[i].tipo = 1 + azar(&s) % 700;
		p[i].clase = i % 5 == 1 ? EE_OCULTO_SUMERGIDO : EE_OCULTO_NO;
		p[i].movil = i % 4 != 0;
	}
	if (ee_vision_crea(&v, lado, lado, 1) != 0)
		ee_fatal("no se puede crear la vision");
	for (k = 0; k < EE_VISION_JUGADORES; k++)
		ee_vision_alia(&v, k, (ee_jugadores)(3u << (k & ~1)));
	t.v = &v;
	ee_recuerdos_crea(&r);
	for (k = 0; k < pasos; k++) {
		double a, b, c;

		for (i = 0; i < n; i++)
			if (p[i].movil) {
				p[i].x += (float)((int)(azar(&s) % 5) - 2) * 0.1f;
				p[i].y += (float)((int)(azar(&s) % 5) - 2) * 0.1f;
			}
		a = reloj();
		(void)ee_vision_paso(&v, ojo_de, &t, n, PASO);
		b = reloj();
		ee_recuerdos_paso(&r, &v, foto_de, &t, n, (float)k * PASO, PASO);
		c = reloj();
		total += b - a;
		peor = b - a > peor ? b - a : peor;
		total_r += c - b;
		peor_r = c - b > peor_r ? c - b : peor_r;
	}
	h = resumen(h, v.visible, (size_t)v.columnas * (size_t)v.filas * sizeof *v.visible);
	h = resumen(h, v.explorado, (size_t)v.columnas * (size_t)v.filas * sizeof *v.explorado);
	h = resumen(h, v.sonar, (size_t)v.columnas * (size_t)v.filas * sizeof *v.sonar);
	for (i = 0; i < r.n; i++)
		if (r.lista[i].quien) {
			h = resumen(h, &r.lista[i].quien, sizeof r.lista[i].quien);
			h = resumen(h, &r.lista[i].foto.x, sizeof(float));
			vivos++;
		}
	velo = (unsigned char *)ee_calloc((size_t)v.columnas * (size_t)v.filas, 1);
	t_velo = reloj();
	(void)ee_vision_velo(&v, 0, velo, 32);
	t_velo = reloj() - t_velo;
	h = resumen(h, velo, (size_t)v.columnas * (size_t)v.filas);
	printf("mapa de %.0f x %.0f con %u entidades: rejilla %d x %d (celda de %d), vision %.1f MB, "
		"%u apuntes, resumen %08x\n", (double)lado, (double)lado, (unsigned)n, v.columnas,
		v.filas, v.celda, (double)ee_vision_memoria(&v) / 1048576.0, (unsigned)vivos, (unsigned)h);
	if (con_tiempo)
		printf("  vision: %.3f ms por paso de 0,1 s, peor %.3f; recuerdos: %.3f, peor %.3f, "
			"%.2f MB; velo %.2f ms\n", total / pasos, peor, total_r / pasos, peor_r,
			(double)ee_recuerdos_memoria(&r) / 1048576.0, t_velo);
	free(velo);
	ee_recuerdos_libera(&r);
	ee_vision_libera(&v);
	free(p);
}

int main(int argc, char **argv)
{
	int con_tiempo = argc == 3 && !strcmp(argv[2], "--tiempo");
	ee_economy_db eco;
	ee_sigilo_db sig;
	ee_ssa datos;

	if (argc != 2 && !con_tiempo) {
		fprintf(stderr, "uso: ee-vision data.ssa [--tiempo]\n");
		return 2;
	}
	if (ee_ssa_open(&datos, argv[1]) != 0)
		ee_fatal("no se puede abrir %s", argv[1]);
	if (ee_economy_load(&datos, &eco) != 0 || ee_sigilo_carga(&datos, &sig) != 0)
		ee_fatal("faltan datos en %s", argv[1]);
	ee_ssa_close(&datos);
	prueba_datos(&eco, &sig);
	prueba_vision();
	prueba_explorador();
	prueba_ocultacion(&eco, &sig);
	prueba_recuerdos();
	prueba_misil(&eco, &sig);
	prueba_grande(256.0f, 1000, con_tiempo);
	prueba_grande(1024.0f, 9000, con_tiempo);
	prueba_grande(3072.0f, 9000, con_tiempo);
	ee_sigilo_libera(&sig);
	ee_economy_free(&eco);
	printf("%d comprobaciones, %d fallos\n", pruebas, fallos);
	return fallos != 0;
}
