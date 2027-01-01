/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: lectura del guion de un escenario. */
#include "ee/guion.h"

#include "ee/ee.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Lector con limites: el primer fallo lo deja parado y dice donde. */
typedef struct {
	const unsigned char *d;
	size_t tam, o;
	const char *falta; /* que se estaba leyendo cuando fallo; NULL si todo va bien */
	size_t donde;
} lector;

static void falla(lector *l, const char *que)
{
	if (!l->falta) {
		l->falta = que;
		l->donde = l->o;
	}
}

static const unsigned char *toma(lector *l, size_t n, const char *que)
{
	const unsigned char *p;

	if (l->falta || n > l->tam - l->o) {
		falla(l, que);
		return NULL;
	}
	p = l->d + l->o;
	l->o += n;
	return p;
}

static uint32_t entero(lector *l, const char *que)
{
	const unsigned char *p = toma(l, 4, que);

	return p ? ee_u32(p) : 0;
}

static int octeto(lector *l, const char *que)
{
	const unsigned char *p = toma(l, 1, que);

	return p ? p[0] : 0;
}

/* Un octeto que solo puede valer 0 o 1. */
static int marca(lector *l, const char *que)
{
	int v = octeto(l, que);

	if (v > 1)
		falla(l, que);
	return v;
}

static uint32_t cuenta(lector *l, const char *que)
{
	uint32_t n = entero(l, que);

	if (n > EE_GUION_LISTA_MAX) {
		falla(l, que);
		return 0;
	}
	return n;
}

/* Cadena con la longitud delante y el cero final incluido en ella. Tal cual, en latin-1. */
static char *cadena(lector *l, const char *que)
{
	uint32_t n = entero(l, que);
	const unsigned char *p;
	char *s;

	if (l->falta || n < 1 || n > EE_GUION_TEXTO_MAX) {
		falla(l, que);
		return ee_strdup("");
	}
	p = toma(l, n, que);
	if (!p || p[n - 1]) {
		falla(l, que);
		return ee_strdup("");
	}
	s = (char *)ee_malloc(n);
	memcpy(s, p, n);
	return s;
}

static float real(const unsigned char *p)
{
	uint32_t v = ee_u32(p);
	float f;

	memcpy(&f, &v, sizeof f);
	return f;
}

/* --------------------------------------------------------------- disparadores */

static void lee_disparador(lector *l, ee_guion_disparador *t)
{
	uint32_t i;

	t->nombre = cadena(l, "nombre de disparador");
	t->descripcion = cadena(l, "descripcion de disparador");
	t->encendido = marca(l, "disparador encendido");
	t->bucle = marca(l, "disparador en bucle");
	t->disparado = marca(l, "disparador disparado");
	t->en_cinematica = marca(l, "disparador en cinematica");
	t->segundos_cierta = entero(l, "segundos de la condicion");
	t->acumulado = entero(l, "tiempo acumulado");
	t->id = entero(l, "id de disparador");
	t->n_condiciones = cuenta(l, "condiciones del disparador");
	t->condiciones = (ee_guion_enlace_c *)ee_calloc(t->n_condiciones, sizeof *t->condiciones);
	for (i = 0; i < t->n_condiciones && !l->falta; i++) {
		t->condiciones[i].negada = marca(l, "NO de la condicion");
		t->condiciones[i].union_ = entero(l, "union de la condicion");
		t->condiciones[i].condicion = entero(l, "condicion");
		if (t->condiciones[i].union_ > EE_GUION_O)
			falla(l, "union de la condicion");
	}
	t->n_efectos = cuenta(l, "efectos del disparador");
	t->efectos = (ee_guion_enlace_e *)ee_calloc(t->n_efectos, sizeof *t->efectos);
	for (i = 0; i < t->n_efectos && !l->falta; i++) {
		t->efectos[i].retardo = entero(l, "retardo del efecto");
		t->efectos[i].union_ = entero(l, "union del efecto");
		t->efectos[i].efecto = entero(l, "efecto");
		if (t->efectos[i].union_ > EE_GUION_O)
			falla(l, "union del efecto");
	}
}

static void lee_condicion(lector *l, ee_guion_condicion *c)
{
	const unsigned char *p;

	c->nombre = cadena(l, "nombre de condicion");
	c->descripcion = cadena(l, "descripcion de condicion");
	c->charla = cadena(l, "charla de condicion");
	p = toma(l, 70, "campos de condicion");
	if (!p)
		return;
	c->tipo = ee_u32(p);
	c->objeto = ee_u32(p + 4);
	c->jugador = ee_u32(p + 8);
	c->atributo = ee_u32(p + 12);
	c->comparacion = ee_u32(p + 16);
	c->cantidad = ee_u32(p + 20);
	c->jugador2 = ee_u32(p + 24);
	c->atributo2 = ee_u32(p + 28);
	c->tecnologia = ee_u32(p + 32);
	c->disparador = ee_u32(p + 36);
	c->encendido = p[40];
	c->ha_disparado = p[41];
	c->con_jugador2 = p[42];
	c->tiempo_max = ee_u32(p + 43);
	c->tiempo_min = ee_u32(p + 47);
	c->hora = ee_u32(p + 51);
	c->dificultad = p[55];
	c->es_tiempo = p[56];
	c->es_hora = p[57];
	c->suelto = ee_u32(p + 58);
	c->diplomacia = ee_u32(p + 62);
	c->id = ee_u32(p + 66);
	if (c->tipo >= EE_GC_TIPOS || c->comparacion > EE_G_MAYOR)
		falla(l, "tipo o comparacion de condicion");
}

static void lee_efecto(lector *l, ee_guion_efecto *e)
{
	const unsigned char *p;
	uint32_t i;
	int k;

	e->nombre = cadena(l, "nombre de efecto");
	e->descripcion = cadena(l, "descripcion de efecto");
	e->duracion = entero(l, "duracion de efecto");
	e->mensaje = cadena(l, "mensaje de efecto");
	for (k = 0; k < 2; k++) /* vacias en todo lo medido */
		free(cadena(l, "cadena de efecto"));
	e->clase_nombre = cadena(l, "nombre de clase de efecto");
	e->sonido = cadena(l, "sonido de efecto");
	e->texto = cadena(l, "texto de efecto");
	p = toma(l, 180, "campos de efecto");
	if (!p)
		return;
	memcpy(e->fijo, p, 180);
#define CAMPO(n) ee_u32(p + 4 * (n))
	e->clase = CAMPO(10);
	switch (e->clase) {
	case EE_GE_OBJETO: e->accion = CAMPO(11); break;
	case EE_GE_JUGADOR: e->accion = CAMPO(8); break;
	case EE_GE_DISPARADOR: e->accion = CAMPO(9); break;
	case EE_GE_MEDIA: e->accion = CAMPO(6); break;
	case EE_GE_PARTIDA: e->accion = CAMPO(18); break;
	case EE_GE_IA: e->accion = ee_u32(p + 155); break;
	default: falla(l, "clase de efecto"); break;
	}
	e->atributo_jugador = CAMPO(0);
	e->diplomacia = CAMPO(1);
	e->jugador_destino = CAMPO(2);
	e->dueno = CAMPO(3);
	e->jugador = CAMPO(4);
	e->jugador2 = CAMPO(5);
	e->tecnologia = CAMPO(12);
	e->grafico = CAMPO(13);
	e->zona_grafico = CAMPO(14);
	e->objeto_grafico = CAMPO(15);
	e->hora = CAMPO(16);
	e->ciclo = CAMPO(17);
	e->anadir = CAMPO(19);
	e->atributo = CAMPO(20);
	e->modo = CAMPO(24);
	e->valor = (int32_t)CAMPO(25);
	e->objeto = CAMPO(26);
	e->postura = CAMPO(27);
	e->tarea = CAMPO(28);
	e->zona_destino = CAMPO(29);
	e->objeto_destino = CAMPO(30);
	e->clase_texto = CAMPO(31);
	e->modo_jugador = CAMPO(32);
	e->cantidad = (int32_t)CAMPO(33);
	e->zona_camara = CAMPO(34);
	e->objeto_camara = CAMPO(35);
	e->disparador = CAMPO(36);
#undef CAMPO
	e->camara_en_zona = p[150] != 0;
	e->porcentaje = p[151] != 0;
	e->dar = p[152] != 0;
	e->grafico_en_zona = p[153] != 0;
	e->seguir = p[154] != 0;
	e->ia[0] = ee_u32(p + 155);
	e->ia[1] = ee_u32(p + 159);
	e->ia[2] = ee_u32(p + 163);
	e->ia_encendido = p[167] != 0;
	e->velocidad = real(p + 168);
	e->camara_velocidad = (int32_t)ee_u32(p + 172);
	e->camara_zoom = ee_u32(p + 176);
	e->n_grupo = cuenta(l, "grupo del efecto");
	e->grupo = (uint32_t *)ee_calloc(e->n_grupo, sizeof *e->grupo);
	for (i = 0; i < e->n_grupo && !l->falta; i++)
		e->grupo[i] = entero(l, "grupo del efecto");
	p = toma(l, 20, "cola de efecto");
	if (p) {
		memcpy(e->cola, p, 20);
		e->ia_objeto = ee_u32(p + 4);
		e->ia_en_zona = p[12] != 0;
		e->ia_ataca = p[18] != 0;
		e->ia_rellena = p[19] != 0;
	}
	e->ia_zona = e->ia[1];
	if (e->clase == EE_GE_PARTIDA && e->accion == EE_GT_EMPIEZA_CINEMATICA)
		e->velocidad = (float)(e->hora < 100 ? e->hora + 1 : 10) / 10.0f; /* en decimas, desde 0,1 */
	/* asi escrito tampoco pasa lo que no sea un numero */
	if (!(e->velocidad >= -1.0e9f && e->velocidad <= 1.0e9f))
		e->velocidad = 0.0f;
}

static void lee_objeto(lector *l, ee_guion_objeto *ob)
{
	const unsigned char *p;
	uint32_t i;

	ob->nombre = cadena(l, "nombre de objeto");
	ob->n_refs = cuenta(l, "unidades del objeto");
	ob->refs = (uint32_t *)ee_calloc(ob->n_refs, sizeof *ob->refs);
	for (i = 0; i < ob->n_refs && !l->falta; i++)
		ob->refs[i] = entero(l, "unidad del objeto");
	p = toma(l, 91, "campos de objeto");
	if (!p)
		return;
	ob->en_mapa = p[0] != 0;
	ob->dueno = ee_u32(p + 1);
	ob->familia = ee_u32(p + 5);
	ob->clase = ee_u32(p + 9);
	ob->usa_objeto = ee_u32(p + 13);
	ob->minimo = ee_u32(p + 17);
	ob->maximo = ee_u32(p + 21);
	ob->dinamico = p[25] != 0;
	ob->en_zona = ee_u32(p + 26);
	ob->cerca_de = ee_u32(p + 30);
	ob->con_atributo = ee_u32(p + 34);
	ob->visible = ee_u32(p + 38);
	ob->con_estado = ee_u32(p + 42);
	ob->elegido = ee_u32(p + 46);
	ob->zona = ee_u32(p + 50);
	ob->cercania = ee_u32(p + 54);
	ob->objeto_cercano = ee_u32(p + 58);
	ob->atributo = ee_u32(p + 62);
	ob->atributo_min = ee_u32(p + 66);
	ob->atributo_max = ee_u32(p + 70);
	ob->visible_por = ee_u32(p + 74);
	ob->estado = ee_u32(p + 78);
	ob->elegido_por = ee_u32(p + 82);
	ob->porcentaje = p[86] != 0;
	ob->id = ee_u32(p + 87);
	if (ob->en_zona > EE_G3_NO || ob->cerca_de > EE_G3_NO || ob->con_atributo > EE_G3_NO ||
		ob->visible > EE_G3_NO || ob->con_estado > EE_G3_NO || ob->elegido > EE_G3_NO)
		falla(l, "estado pedido de objeto");
}

static void lee_zona(lector *l, ee_guion_zona *z)
{
	const unsigned char *p;

	z->nombre = cadena(l, "nombre de zona");
	z->descripcion = cadena(l, "descripcion de zona");
	p = toma(l, 38, "campos de zona");
	if (!p)
		return;
	z->x = real(p);
	z->y = real(p + 4);
	z->x0 = real(p + 8);
	z->y0 = real(p + 12);
	z->x1 = real(p + 16);
	z->y1 = real(p + 20);
	z->rectangulo = p[24] != 0;
	z->casilla = p[25] != 0;
	z->tipo = ee_u32(p + 26);
	z->id = ee_u32(p + 34);
	/* manda el tipo: 14 zonas guardan ademas un rectangulo, casi siempre de una casilla, y por su
	 * nombre y su uso ("Cont:Europe", "Architect in France") son el continente o la ciudad */
	z->forma = z->tipo == 1 ? EE_GZ_CONTINENTE : z->tipo == 2 ? EE_GZ_CIUDAD :
		z->rectangulo ? EE_GZ_RECTANGULO : EE_GZ_CASILLA;
	if (!(fabsf(z->x) < 1.0e6f && fabsf(z->y) < 1.0e6f && fabsf(z->x0) < 1.0e6f &&
		fabsf(z->y0) < 1.0e6f && fabsf(z->x1) < 1.0e6f && fabsf(z->y1) < 1.0e6f))
		falla(l, "coordenadas de zona");
}

/* ------------------------------------------------------------- comprobaciones */

/* Referencias fuera de rango: nada del motor tiene que volver a mirarlo. Los disparadores van
 * desde 0 y lo demas desde 1. */
static const char *referencias_malas(const ee_guion *g)
{
	uint32_t i, k;

	for (i = 0; i < g->n_disparadores; i++) {
		const ee_guion_disparador *t = &g->disparadores[i];

		for (k = 0; k < t->n_condiciones; k++)
			if (t->condiciones[k].condicion > g->n_condiciones)
				return "condicion citada que no existe";
		for (k = 0; k < t->n_efectos; k++)
			if (t->efectos[k].efecto > g->n_efectos)
				return "efecto citado que no existe";
	}
	for (i = 0; i < g->n_condiciones; i++)
		if (g->condiciones[i].objeto > g->n_objetos)
			return "objeto de condicion que no existe";
	for (i = 0; i < g->n_efectos; i++) {
		const ee_guion_efecto *e = &g->efectos[i];

		/* en los de la IA ese campo es otra cosa (llega a 680 con 160 objetos) */
		if ((e->clase != EE_GE_IA && e->objeto > g->n_objetos) || e->objeto_destino > g->n_objetos ||
			e->objeto_camara > g->n_objetos || e->objeto_grafico > g->n_objetos)
			return "objeto de efecto que no existe";
		if (e->zona_destino > g->n_zonas + 1 || e->zona_camara > g->n_zonas + 1 ||
			e->zona_grafico > g->n_zonas + 1)
			return "zona de efecto que no existe";
		for (k = 0; k < e->n_grupo; k++)
			if (e->grupo[k] > g->n_objetos)
				return "objeto de grupo que no existe";
	}
	for (i = 0; i < g->n_objetos; i++) {
		const ee_guion_objeto *ob = &g->objetos[i];

		if (ob->usa_objeto > g->n_objetos || ob->objeto_cercano > g->n_objetos)
			return "objeto citado por otro que no existe";
		if (ob->zona > g->n_zonas + 1)
			return "zona de objeto que no existe";
	}
	return NULL;
}

int ee_guion_lee(const void *datos, size_t tam, ee_guion *g, char *error, size_t error_tam)
{
	lector l;
	uint32_t i;
	const unsigned char *p;
	const char *malas;

	if (error && error_tam)
		error[0] = '\0';
	if (!g)
		return -1;
	memset(g, 0, sizeof *g);
	if (!datos)
		return -1;
	memset(&l, 0, sizeof l);
	l.d = (const unsigned char *)datos;
	l.tam = tam;

	g->n_disparadores = cuenta(&l, "cuenta de disparadores");
	g->disparadores = (ee_guion_disparador *)ee_calloc(g->n_disparadores, sizeof *g->disparadores);
	for (i = 0; i < g->n_disparadores && !l.falta; i++)
		lee_disparador(&l, &g->disparadores[i]);
	g->n_condiciones = cuenta(&l, "cuenta de condiciones");
	g->condiciones = (ee_guion_condicion *)ee_calloc(g->n_condiciones, sizeof *g->condiciones);
	for (i = 0; i < g->n_condiciones && !l.falta; i++)
		lee_condicion(&l, &g->condiciones[i]);
	g->n_efectos = cuenta(&l, "cuenta de efectos");
	g->efectos = (ee_guion_efecto *)ee_calloc(g->n_efectos, sizeof *g->efectos);
	for (i = 0; i < g->n_efectos && !l.falta; i++)
		lee_efecto(&l, &g->efectos[i]);
	g->n_objetos = cuenta(&l, "cuenta de objetos");
	g->objetos = (ee_guion_objeto *)ee_calloc(g->n_objetos, sizeof *g->objetos);
	for (i = 0; i < g->n_objetos && !l.falta; i++)
		lee_objeto(&l, &g->objetos[i]);
	g->n_zonas = cuenta(&l, "cuenta de zonas");
	g->zonas = (ee_guion_zona *)ee_calloc(g->n_zonas, sizeof *g->zonas);
	for (i = 0; i < g->n_zonas && !l.falta; i++)
		lee_zona(&l, &g->zonas[i]);

	toma(&l, 8, "cola del guion");
	for (i = 0; i < 5; i++)
		g->ultimos[i] = entero(&l, "ultimos ids");
	toma(&l, 8, "cola del guion");
	for (i = 0; i < EE_GX_TEXTOS; i++)
		g->textos[i] = cadena(&l, "textos de la mision");
	p = toma(&l, 14, "cola del guion");
	if (p)
		for (i = 0; i < 14; i++)
			if (p[i])
				falla(&l, "cola del guion");
	g->idioma = cadena(&l, "fichero de idioma");
	free(cadena(&l, "ultima cadena"));
	if (!l.falta && l.o != l.tam)
		falla(&l, "final del bloque");
	g->leidos = l.o;
	malas = l.falta ? NULL : referencias_malas(g);
	if (l.falta || malas) {
		if (error && error_tam) {
			if (malas)
				snprintf(error, error_tam, "%s", malas);
			else
				snprintf(error, error_tam, "%s en el byte %lu de %lu", l.falta,
					(unsigned long)l.donde, (unsigned long)tam);
		}
		ee_guion_libera(g);
		return -1;
	}
	return 0;
}

int ee_guion_de_escenario(const ee_scn *s, ee_guion *g, char *error, size_t error_tam)
{
	memset(g, 0, sizeof *g);
	if (error && error_tam)
		error[0] = '\0';
	/* los mapas aleatorios propios no lo traen */
	if (s->n_blocks < 3 || s->block[1].size < 4)
		return 0;
	return ee_guion_lee(s->block[1].data, s->block[1].size, g, error, error_tam) == 0 ? 1 : -1;
}

void ee_guion_libera(ee_guion *g)
{
	uint32_t i;

	if (!g)
		return;
	for (i = 0; g->disparadores && i < g->n_disparadores; i++) {
		free(g->disparadores[i].nombre);
		free(g->disparadores[i].descripcion);
		free(g->disparadores[i].condiciones);
		free(g->disparadores[i].efectos);
	}
	for (i = 0; g->condiciones && i < g->n_condiciones; i++) {
		free(g->condiciones[i].nombre);
		free(g->condiciones[i].descripcion);
		free(g->condiciones[i].charla);
	}
	for (i = 0; g->efectos && i < g->n_efectos; i++) {
		free(g->efectos[i].nombre);
		free(g->efectos[i].descripcion);
		free(g->efectos[i].mensaje);
		free(g->efectos[i].clase_nombre);
		free(g->efectos[i].sonido);
		free(g->efectos[i].texto);
		free(g->efectos[i].grupo);
	}
	for (i = 0; g->objetos && i < g->n_objetos; i++) {
		free(g->objetos[i].nombre);
		free(g->objetos[i].refs);
	}
	for (i = 0; g->zonas && i < g->n_zonas; i++) {
		free(g->zonas[i].nombre);
		free(g->zonas[i].descripcion);
	}
	for (i = 0; i < EE_GX_TEXTOS; i++)
		free(g->textos[i]);
	free(g->idioma);
	free(g->disparadores);
	free(g->condiciones);
	free(g->efectos);
	free(g->objetos);
	free(g->zonas);
	memset(g, 0, sizeof *g);
}

uint32_t ee_guion_huella(const void *datos, size_t tam)
{
	const unsigned char *p = (const unsigned char *)datos;
	uint32_t h = 2166136261u;
	size_t i;

	for (i = 0; i < tam; i++)
		h = (h ^ p[i]) * 16777619u;
	return h;
}

/* -------------------------------------------------------------------- nombres */

#define DE_LISTA(lista, n) ((n) < sizeof (lista) / sizeof *(lista) ? (lista)[n] : "?")

const char *ee_guion_nombre_condicion(uint32_t tipo)
{
	static const char *const n[] = { "siempre", "objeto existe", "atributo de jugador", "tecnologia",
		"disparador", "diplomacia", "partida", "charla" };

	return DE_LISTA(n, tipo);
}

const char *ee_guion_nombre_clase(uint32_t clase)
{
	static const char *const n[] = { "nada", "objeto", "jugador", "disparador", "media", "partida", "IA" };

	return DE_LISTA(n, clase);
}

const char *ee_guion_nombre_accion(uint32_t clase, uint32_t accion)
{
	static const char *const objeto[] = { "crear", "congelar", "descongelar", "matar", "quitar",
		"mandar a objeto", "mandar a zona", "postura", "atributo de unidad", "cambiar dueno",
		"nombre de clase", "orientar", "atributo de clase" };
	static const char *const jugador[] = { "victoria", "camara", "derrota", "diplomacia",
		"atributo de jugador", "arbol tecnologico", "puntos de civilizacion", "fundido de entrada",
		"fundido de salida", "mapa visible", "mapa no visible", "bengala" };
	static const char *const disparador[] = { "encender", "apagar", "dar por disparado",
		"dar por no disparado" };
	static const char *const media[] = { "sonido", "cambiar texto", "dialogo", "charla" };
	static const char *const partida[] = { "hora", "ciclo del dia", "calamidad", "efecto grafico",
		"empieza la cinematica", "acaba la cinematica", "clima" };
	static const char *const ia[] = { "objetivo militar", "grupo militar", "construir", "mantener",
		"interruptor", "variable", "favoritas" };

	switch (clase) {
	case EE_GE_OBJETO: return DE_LISTA(objeto, accion);
	case EE_GE_JUGADOR: return DE_LISTA(jugador, accion);
	case EE_GE_DISPARADOR: return DE_LISTA(disparador, accion);
	case EE_GE_MEDIA: return DE_LISTA(media, accion);
	case EE_GE_PARTIDA: return DE_LISTA(partida, accion);
	case EE_GE_IA: return DE_LISTA(ia, accion);
	default: return "?";
	}
}

const char *ee_guion_nombre_atributo_jugador(uint32_t atributo)
{
	static const char *const n[] = { "algun recurso", "todos los recursos", "piedra", "oro", "madera",
		"comida", "hierro", "poblacion", "tope de poblacion", "unidades", "dificultad", "variable 0",
		"variable 1", "variable 2", "variable 3", "variable 4", "variable 5", "variable 6",
		"variable 7", "variable 8", "variable 9", "comida enviada", "comida recibida",
		"madera enviada", "madera recibida", "piedra enviada", "piedra recibida", "oro enviado",
		"oro recibido", "hierro enviado", "hierro recibido", "edificios perdidos",
		"edificios arrasados", "bajas causadas", "unidades perdidas", "conversiones", "calamidades",
		"comida recogida", "madera recogida", "oro recogido", "piedra recogida", "hierro recogido",
		"epoca", "ejercito", "ciudadanos", "heroes", "maravillas", "tributo enviado",
		"tributo recibido", "investigaciones" };

	return DE_LISTA(n, atributo);
}

const char *ee_guion_nombre_atributo_unidad(uint32_t atributo)
{
	static const char *const n[] = { "vida", "algun recurso", "piedra", "oro", "madera", "comida",
		"hierro", "tiempo de vuelo", "carga", "guarnicion", "municion", "animacion en pausa",
		"recarga", "escala", "poder", "tiempo de pudrirse", "construido", "variable 1",
		"variable 2", "variable 3", "+armadura de choque", "+armadura de flecha",
		"+armadura perforante", "+armadura de bala", "+armadura de laser", "+armadura de misil",
		"+recarga", "+ataque", "+trabajo", "+tiempo de vuelo", "+mando", "+plazas", "+reparacion",
		"+vida", "+acarreo", "+cura de los de dentro", "+alcance", "+vista", "+velocidad", "+poder",
		"IA animal", "camara", "total de choque", "total de flecha", "total perforante",
		"total de bala", "total de laser", "total de misil", "total de recarga",
		"total de ataque", "total de trabajo", "total de vuelo", "total de mando", "plazas",
		"total de reparacion", "vida entera", "total de acarreo", "total de cura",
		"total de alcance", "total de vista", "total de velocidad", "total de poder", "?", "?",
		"peso que lleva", "peso", "tamano", "altura de vuelo", "alcance minimo",
		"plazas de aire", "plazas de tierra", "plazas de mar" };

	return DE_LISTA(n, atributo);
}

const char *ee_guion_nombre_comparacion(uint32_t comparacion)
{
	static const char *const n[] = { "<", "<=", "=", ">=", ">" };

	return DE_LISTA(n, comparacion);
}

/* ----------------------------------------------------------- lista de misiones */

int ee_guion_lista_misiones(const void *datos, size_t tam, char ***misiones)
{
	const unsigned char *d = (const unsigned char *)datos;
	size_t o, letras = 0;
	int n = 0, i;
	char **lista, *w;

	*misiones = NULL;
	if (!d)
		return -1;
	for (o = 0; o < tam; n++) {
		uint32_t largo;

		if (tam - o < 4 || n >= 256)
			return -1;
		largo = ee_u32(d + o);
		if (largo < 1 || largo > 512 || largo > tam - o - 4 || d[o + 4 + largo - 1])
			return -1;
		letras += largo;
		o += 4 + (size_t)largo;
	}
	lista = (char **)ee_malloc((size_t)n * sizeof *lista + letras);
	w = (char *)(lista + n);
	for (i = 0, o = 0; i < n; i++) {
		uint32_t largo = ee_u32(d + o);

		memcpy(w, d + o + 4, largo);
		lista[i] = w;
		w += largo;
		o += 4 + (size_t)largo;
	}
	*misiones = lista;
	return n;
}
