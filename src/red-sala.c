/* SPDX-License-Identifier: GPL-3.0-only */
/* La sala de una partida en red: lo que lleva, como se manda y que se admite. */
#include "red-interno.h"

#include "ee/caracter-ia.h"
#include "ee/economy.h"
#include "ee/ee.h"
#include "ee/escenario.h"
#include "ee/mapgen.h"
#include "ee/mejoras.h"

#include <stdio.h>
#include <string.h>

#define TIPO_MAYOR 100000u /* de reservas_fila */

/* "Campaigns/x.ssa": sin salirse de la carpeta. */
static int ruta_vale(const char *s)
{
	const char *p = s;

	if (!*s || strlen(s) >= EE_GUARDADO_RUTA)
		return 0;
	while (*p) {
		size_t n = strcspn(p, "/");

		if (!n || strcspn(p, "\\:") < n || (n <= 2 && strspn(p, ".") >= n) || p[n - 1] == '.' ||
			p[n - 1] == ' ')
			return 0;
		p += n;
		if (*p && !*++p)
			return 0;
	}
	return 1;
}

static int real_vale(float v)
{
	return v > 0.0f && v <= 1000000.0f; /* falso con NaN */
}

int red_opciones_valen(const ee_red_opciones *o)
{
	const ee_guardado_cabecera *c = &o->partida;

	if (c->jugadores < 2 || c->jugadores > EE_SK_TEAMS)
		return 0;
	if (c->origen == EE_GUARDADO_ARCHIVO) {
		if (!ruta_vale(c->archivo) || !memchr(c->entrada, 0, sizeof c->entrada))
			return 0;
	} else if (c->origen != EE_GUARDADO_ALEATORIO || c->aleatorio.tamano < 0 ||
		c->aleatorio.tamano >= EE_MAPGEN_TAMANOS || c->aleatorio.bioma < 0 ||
		c->aleatorio.bioma >= EE_MAPGEN_BIOMAS || c->aleatorio.forma < 0 ||
		c->aleatorio.forma >= EE_MAPGEN_FORMAS ||
		c->jugadores > ee_mapgen_caben(c->aleatorio.tamano, c->aleatorio.forma)) {
		return 0;
	}
	return (c->bando[0] == 0 || c->bando[0] == EE_ESCENARIO_BANDOS) &&
		c->juego >= 0 && c->juego <= 1 &&
		(c->epoca_partida == EE_ESCENARIO_EPOCA ? c->origen == EE_GUARDADO_ARCHIVO :
		c->epoca_partida >= 0 && c->epoca_partida < EE_ECONOMY_EPOCHS) && c->epoca_final >= 0 &&
		c->epoca_final <= EE_ECONOMY_EPOCHS && c->maravillas >= 0 &&
		c->maravillas <= EE_SK_MARAVILLAS_META && c->maravillas_minutos >= 0 &&
		c->maravillas_minutos <= EE_SK_MARAVILLAS_MINUTOS_MAX && c->limite_unidades >= 0 &&
		c->limite_unidades <= EE_SK_UNIT_LIMIT_MAX && c->reservas_por >= 0 &&
		c->reservas_por <= 1000 && c->reservas_fila <= TIPO_MAYOR &&
		(c->rival_inactivo == 0 || c->rival_inactivo == 1) && real_vale(c->rate_scale) &&
		c->exploracion >= EE_SK_MAPA_SIN_REGLAS && c->exploracion <= EE_SK_MAPA_POR_EXPLORAR &&
		(o->alianzas_libres == 0 || o->alianzas_libres == 1) &&
		o->mejoras_modo >= 0 && o->mejoras_modo < EE_MEJORAS_MODOS &&
		o->reglas_extra >= 0 && !((unsigned)o->reglas_extra & ~EE_SK_REGLAS_EXTRA);
}

/* Un texto que puede pasar de 255. */
static void pon_largo(red_bytes *b, const char *s)
{
	red_pon16(b, (unsigned)strlen(s));
	red_pon(b, s, strlen(s));
}

static void lee_largo(red_lector *l, char *s, size_t n)
{
	size_t hay = red_lee16(l), i;
	const unsigned char *p = red_lee(l, hay);

	s[0] = 0;
	if (!p || hay >= n) {
		l->mal = 1;
		return;
	}
	for (i = 0; i < hay; i++)
		if (p[i] < 0x20 || p[i] == 0x7f) {
			l->mal = 1;
			return;
		}
	memcpy(s, p, hay);
	s[hay] = 0;
}

static void pon_real(red_bytes *b, float v)
{
	uint32_t u;

	memcpy(&u, &v, 4);
	red_pon32(b, u);
}

static float lee_real(red_lector *l)
{
	uint32_t u = red_lee32(l);
	float v;

	memcpy(&v, &u, 4);
	return v;
}

/* Enteros pequenos y sin signo; uno que no lo sea se queda en -1 y no vale en ningun sitio. */
static int lee_entero(red_lector *l)
{
	uint32_t v = red_lee32(l);

	return v <= 0x7fffffffu ? (int)v : -1;
}

void red_pon_sala(red_bytes *b, const ee_red_sala *s)
{
	const ee_guardado_cabecera *c = &s->opciones.partida;
	int k;

	red_pon32(b, s->revision);
	red_pon_texto(b, s->opciones.titulo);
	red_pon8(b, (unsigned)c->origen);
	red_pon8(b, (unsigned)c->juego);
	pon_largo(b, c->origen == EE_GUARDADO_ARCHIVO ? c->archivo : "");
	pon_largo(b, c->origen == EE_GUARDADO_ARCHIVO ? c->entrada : "");
	pon_largo(b, c->mapa);
	red_pon32(b, c->aleatorio.semilla);
	red_pon32(b, (uint32_t)c->aleatorio.tamano);
	red_pon32(b, (uint32_t)c->aleatorio.bioma);
	red_pon32(b, (uint32_t)c->aleatorio.forma);
	red_pon32(b, (uint32_t)c->jugadores);
	red_pon32(b, (uint32_t)c->bando[0]);
	red_pon32(b, (uint32_t)c->epoca_partida);
	red_pon32(b, (uint32_t)c->epoca_final);
	red_pon32(b, (uint32_t)c->maravillas);
	red_pon32(b, (uint32_t)c->maravillas_minutos);
	red_pon32(b, (uint32_t)c->limite_unidades);
	red_pon32(b, (uint32_t)c->reservas_por);
	red_pon32(b, c->reservas_fila);
	red_pon32(b, (uint32_t)c->rival_inactivo);
	red_pon32(b, (uint32_t)c->exploracion);
	pon_real(b, c->rate_scale);
	red_pon64(b, c->datos);
	red_pon64(b, c->otros_datos);
	red_pon64(b, c->mapa_huella);
	red_pon8(b, (unsigned)s->opciones.alianzas_libres);
	red_pon8(b, (unsigned)s->opciones.mejoras_modo);
	red_pon8(b, (unsigned)s->opciones.reglas_extra);
	red_pon32(b, s->opciones.semilla);
	for (k = 0; k < c->jugadores; k++) {
		const ee_red_sitio *t = &s->sitio[k];

		red_pon8(b, (unsigned)t->tipo);
		red_pon_texto(b, t->nombre);
		red_pon8(b, (unsigned)t->color);
		red_pon8(b, (unsigned)t->bando);
		red_pon8(b, (unsigned)t->caracter);
		red_pon8(b, (unsigned)t->civ_al_azar);
		red_pon16(b, (unsigned)t->n_civ);
		red_pon(b, t->civ, t->n_civ);
		red_pon8(b, (unsigned)t->listo);
		red_pon8(b, (unsigned)(t->comprobado + 1));
	}
}

int red_civ_se_lee(const unsigned char *d, size_t n)
{
	uint32_t largo, codigos;
	size_t i;

	if (n < 8 || n > EE_CIV_FICHERO_MAX)
		return 0;
	largo = ee_u32(d);
	if (!largo || largo > EE_CIV_NOMBRE_MAX || n - 8 < largo)
		return 0;
	for (i = 0; i < largo; i++)
		if (d[4 + i] < 0x20 || d[4 + i] == 0x7f || (d[4 + i] >= 0x80 && d[4 + i] < 0xa0))
			return 0;
	codigos = ee_u32(d + 4 + largo);
	return codigos <= EE_CIV_BONOS_MAX + EE_CIV_PODERES_MAX && n - 8 - largo == 4u * (size_t)codigos;
}

int red_lee_sala(red_lector *l, ee_red_sala *s)
{
	ee_guardado_cabecera *c = &s->opciones.partida;
	int k;

	memset(s, 0, sizeof *s);
	s->revision = red_lee32(l);
	red_lee_texto(l, s->opciones.titulo, sizeof s->opciones.titulo, 0);
	c->origen = (int)red_lee8(l);
	c->juego = (int)red_lee8(l);
	lee_largo(l, c->archivo, sizeof c->archivo);
	lee_largo(l, c->entrada, sizeof c->entrada);
	lee_largo(l, c->mapa, sizeof c->mapa);
	c->aleatorio.semilla = red_lee32(l);
	c->aleatorio.tamano = lee_entero(l);
	c->aleatorio.bioma = lee_entero(l);
	c->aleatorio.forma = lee_entero(l);
	c->jugadores = lee_entero(l);
	c->bando[0] = lee_entero(l);
	c->epoca_partida = lee_entero(l);
	c->epoca_final = lee_entero(l);
	c->maravillas = lee_entero(l);
	c->maravillas_minutos = lee_entero(l);
	c->limite_unidades = lee_entero(l);
	c->reservas_por = lee_entero(l);
	c->reservas_fila = red_lee32(l);
	c->rival_inactivo = lee_entero(l);
	c->exploracion = lee_entero(l);
	c->rate_scale = lee_real(l);
	c->datos = red_lee64(l);
	c->otros_datos = red_lee64(l);
	c->mapa_huella = red_lee64(l);
	s->opciones.alianzas_libres = (int)red_lee8(l);
	s->opciones.mejoras_modo = (int)red_lee8(l);
	s->opciones.reglas_extra = (int)red_lee8(l);
	s->opciones.semilla = red_lee32(l);
	if (l->mal || !red_opciones_valen(&s->opciones))
		return -1;
	c->aleatorio.jugadores = c->jugadores;
	for (k = 0; k < c->jugadores; k++) {
		ee_red_sitio *t = &s->sitio[k];
		const unsigned char *civ;

		t->tipo = (int)red_lee8(l);
		red_lee_texto(l, t->nombre, sizeof t->nombre, 0);
		t->color = (int)red_lee8(l);
		t->bando = (int)red_lee8(l);
		t->caracter = (int)red_lee8(l);
		t->civ_al_azar = (int)red_lee8(l);
		t->n_civ = red_lee16(l);
		civ = red_lee(l, t->n_civ);
		if (l->mal || (t->n_civ && !red_civ_se_lee(civ, t->n_civ)))
			return -1;
		memcpy(t->civ, civ, t->n_civ);
		t->listo = (int)red_lee8(l);
		t->comprobado = (int)red_lee8(l) - 1;
		if (l->mal || t->tipo > EE_RED_MAQUINA || t->color >= EE_SK_TEAMS || t->bando > 4 ||
			t->caracter > EE_CARACTER_AZAR || t->civ_al_azar > 1 || t->listo > 1 ||
			t->comprobado >= EE_RED_MOTIVOS || (t->tipo == EE_RED_PERSONA && !t->nombre[0]))
			return -1;
	}
	for (; k < EE_SK_TEAMS; k++)
		red_sitio_libre(s, k);
	return l->mal ? -1 : 0;
}

/* ----------------------------------------------------------------- sitios */

void red_nombre(char destino[EE_RED_NOMBRE], const char *s)
{
	size_t n = 0;

	for (; s && *s && n + 1 < EE_RED_NOMBRE; s++) {
		unsigned char c = (unsigned char)*s;

		if (c < 0x20 || c == 0x7f || (c >= 0x80 && c < 0xa0) || (c == ' ' && !n))
			continue;
		destino[n++] = (char)c;
	}
	while (n && destino[n - 1] == ' ')
		n--;
	destino[n] = 0;
	if (!n)
		snprintf(destino, EE_RED_NOMBRE, "Jugador");
}

static int nombre_cogido(const ee_red_sala *s, int k, const char *nombre)
{
	int i;

	for (i = 0; i < EE_SK_TEAMS; i++)
		if (i != k && s->sitio[i].tipo == EE_RED_PERSONA && strcmp(s->sitio[i].nombre, nombre) == 0)
			return 1;
	return 0;
}

/* "Jugador" y "Jugador 2". */
void red_nombre_unico(ee_red_sala *s, int k)
{
	char base[EE_RED_NOMBRE], otro[EE_RED_NOMBRE + 8];
	int n;

	snprintf(base, sizeof base, "%s", s->sitio[k].nombre);
	for (n = 2; nombre_cogido(s, k, s->sitio[k].nombre) && n <= EE_SK_TEAMS; n++) {
		snprintf(otro, sizeof otro, "%.*s %d", EE_RED_NOMBRE - (n < 10 ? 3 : 4), base, n);
		snprintf(s->sitio[k].nombre, EE_RED_NOMBRE, "%.*s", EE_RED_NOMBRE - 1, otro);
	}
}

/* Conserva el color: no hay dos iguales. */
void red_sitio_libre(ee_red_sala *s, int k)
{
	int color = s->sitio[k].color, bando = s->sitio[k].bando;

	memset(&s->sitio[k], 0, sizeof s->sitio[k]);
	s->sitio[k].color = color;
	s->sitio[k].bando = bando;
	s->sitio[k].caracter = EE_CARACTER_ESTANDAR;
	s->sitio[k].comprobado = -1;
}

void red_sala_vacia(ee_red_sala *s, const ee_red_opciones *o)
{
	int k;

	memset(s, 0, sizeof *s);
	s->revision = 1;
	s->opciones = *o;
	for (k = 0; k < EE_SK_TEAMS; k++) {
		s->sitio[k].color = k;
		red_sitio_libre(s, k);
	}
}
