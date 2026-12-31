/* SPDX-License-Identifier: GPL-3.0-only */
/* Pruebas del visor y constructor de civilizaciones; ver ee-play-civs.h. */
#include "ee-play-civs.h"

#include "ee/ee.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 800
#define H 600

#define PIDE(cond) do { \
	if (!(cond)) { \
		civs_consulta(&e); \
		ee_warn("civilizaciones: no se cumple (linea %d): %s [%s] %s", __LINE__, #cond, \
			e.nombre, e.error); \
		return -1; \
	} \
} while (0)

static const int tamano[][2] = {
	{ 640, 480 }, { 800, 600 }, { 1100, 760 }, { 1280, 720 }, { 1920, 1080 }, { 3840, 2160 }
};

static int dentro(const hud_zona *z, int w, int h)
{
	return z->x >= 0 && z->y >= 0 && z->w > 0 && z->h > 0 && z->x + z->w <= w && z->y + z->h <= h;
}

static int se_pisan(const hud_zona *a, const hud_zona *b)
{
	return a->x < b->x + b->w && b->x < a->x + a->w && a->y < b->y + b->h && b->y < a->y + a->h;
}

/* Controles y filas dentro de la ventana, sin pisarse, y textos que caben. */
static int todo_cabe(void)
{
	size_t t;
	int i, j;

	for (t = 0; t < sizeof tamano / sizeof *tamano; t++) {
		int w = tamano[t][0], h = tamano[t][1];
		civs_geo geo;

		civs_compone(w, h, &geo);
		for (i = 0; i < geo.n; i++) {
			if (!dentro(&geo.control[i].zona, w, h) ||
				se_pisan(&geo.control[i].zona, &geo.nota))
				return -1;
			for (j = 0; j < i; j++)
				if (se_pisan(&geo.control[i].zona, &geo.control[j].zona))
					return -1;
		}
		for (i = 0; i < CIVS_LISTAS; i++) {
			const civs_lista *l = &geo.lista[i];

			if (l->zona.w && l->y + l->filas * l->fila > l->zona.y + l->zona.h)
				return -1;
		}
		if (civs_textos_caben(w, h) != 0)
			return -1;
	}
	return 0;
}

static int teclas(int tecla, int veces)
{
	int rc = 0;

	while (veces-- > 0)
		rc |= civs_tecla(tecla, W, H);
	return rc;
}

static int clic(int x, int y)
{
	civs_raton_mueve(x, y, W, H);
	civs_raton_pulsa(EE_PLAY_BOTON_IZQUIERDO, x, y, W, H);
	return civs_raton_suelta(EE_PLAY_BOTON_IZQUIERDO, x, y, W, H);
}

/* 1 o 0 si pide volver o no; -1 si no esta o no esta activo. */
static int clic_en(int id)
{
	civs_geo geo;
	int i;

	civs_compone(W, H, &geo);
	for (i = 0; i < geo.n; i++)
		if (geo.control[i].id == id && geo.control[i].activo)
			return clic(geo.control[i].zona.x + geo.control[i].zona.w / 2,
				geo.control[i].zona.y + geo.control[i].zona.h / 2);
	return -1;
}

static int activo(int id)
{
	civs_geo geo;
	int i;

	civs_compone(W, H, &geo);
	for (i = 0; i < geo.n; i++)
		if (geo.control[i].id == id)
			return geo.control[i].activo;
	return 0;
}

/* Clic en una fila de las que se ven. */
static void clic_fila(int lista, int fila)
{
	civs_geo geo;
	const civs_lista *l = &geo.lista[lista];

	civs_compone(W, H, &geo);
	(void)clic(l->zona.x + 40, l->y + (fila - l->primera) * l->fila + l->fila / 2);
}

static void escribe(const char *texto)
{
	for (; *texto; texto++)
		(void)civs_tecla((unsigned char)*texto, W, H);
}

/* Pinta la pantalla en un par de tamanos: que no falle ni se salga. */
static int pinta(void)
{
	ee_framebuffer fb;
	int t;

	for (t = 0; t < 2; t++) {
		if (ee_fb_init(&fb, tamano[t][0], tamano[t][1]) != 0)
			return -1;
		civs_pinta(&fb);
		ee_fb_free(&fb);
	}
	return 0;
}

static int prueba_visor(civs_estado *pe)
{
	civs_estado e;
	civs_geo geo;
	char antes[EE_CIV_NOMBRE_MAX + 1];
	int j, i, vistas;

	for (j = 0; j < pe->n_juegos; j++) {
		/* con las flechas se pasa por todas, y todas caben */
		(void)teclas(EE_PLAY_TECLA_INICIO, 1);
		civs_consulta(&e);
		for (vistas = 1; vistas < 200; vistas++) {
			PIDE(todo_cabe() == 0 && e.nombre[0]);
			snprintf(antes, sizeof antes, "%s", e.nombre);
			(void)teclas(EE_PLAY_TECLA_ABAJO, 1);
			civs_consulta(&e);
			if (!strcmp(antes, e.nombre))
				break;
		}
		PIDE((size_t)vistas == e.db->n_civs + (size_t)e.n_propias);
		PIDE(pinta() == 0);
		/* la rueda y la barra desplazan sin cambiar la elegida */
		civs_compone(W, H, &geo);
		i = geo.lista[CIVS_CIVS].primera;
		PIDE(i > 0);
		civs_raton_mueve(geo.lista[CIVS_CIVS].zona.x + 20, geo.lista[CIVS_CIVS].zona.y + 50, W, H);
		civs_rueda(1, W, H);
		civs_compone(W, H, &geo);
		PIDE(geo.lista[CIVS_CIVS].primera == (i > 3 ? i - 3 : 0));
		civs_raton_pulsa(EE_PLAY_BOTON_IZQUIERDO, geo.lista[CIVS_CIVS].barra.x + 2,
			geo.lista[CIVS_CIVS].barra.y + 1, W, H);
		(void)civs_raton_suelta(EE_PLAY_BOTON_IZQUIERDO, 1, 1, W, H);
		civs_compone(W, H, &geo);
		PIDE(geo.lista[CIVS_CIVS].primera == 0);
		civs_consulta(&e);
		PIDE(!strcmp(antes, e.nombre));
		/* las del juego no se tocan */
		PIDE(!e.propia && !activo(CIVS_ID_CAMBIA) && !activo(CIVS_ID_BORRA) &&
			activo(CIVS_ID_COPIA));
		(void)teclas('m', 1);
		(void)teclas(EE_PLAY_TECLA_SUPR, 1);
		civs_consulta(&e);
		PIDE(e.pantalla == CIVS_VISOR && !e.dialogo);
		clic_fila(CIVS_CIVS, 1);
		(void)teclas(EE_PLAY_TECLA_DERECHA, 1);
		(void)teclas(EE_PLAY_TECLA_FIN, 1);
		(void)teclas(EE_PLAY_TECLA_AVPAG, 3);
		(void)teclas(EE_PLAY_TECLA_IZQUIERDA, 1);
		if (pe->n_juegos > 1)
			(void)teclas('j', 1);
	}
	return 0;
}

/* Pone todo lo que se puede en todas las categorias, mirando los puntos a cada paso. */
static int prueba_presupuesto(void)
{
	civs_estado e;
	civs_geo geo;
	int c, f, antes, pasadas = 0, puestas = 0;

	PIDE(clic_en(CIVS_ID_NUEVA) == 0);
	civs_consulta(&e);
	PIDE(e.pantalla == CIVS_EDITOR && e.gastado == 0 && !activo(CIVS_ID_GUARDA));
	(void)teclas(EE_PLAY_TECLA_TAB, 1);
	civs_compone(W, H, &geo);
	for (c = geo.lista[CIVS_CATEGORIAS].total - 1; c >= 0; c--) {
		(void)teclas(EE_PLAY_TECLA_INICIO, 1);
		(void)teclas(EE_PLAY_TECLA_ABAJO, c);
		(void)teclas(EE_PLAY_TECLA_DERECHA, 1);
		civs_compone(W, H, &geo);
		for (f = 0; f < geo.lista[CIVS_MEJORAS].total; f++) {
			civs_consulta(&e);
			antes = e.gastado;
			(void)teclas(EE_PLAY_TECLA_INTRO, 1);
			civs_consulta(&e);
			PIDE(e.gastado <= EE_CIV_PRESUPUESTO);
			puestas += e.gastado > antes;
			if (e.gastado == antes) {
				PIDE(e.error[0]);
				pasadas++;
			}
			if (f % 4 == 0)
				PIDE(todo_cabe() == 0);
			(void)teclas(EE_PLAY_TECLA_ABAJO, 1);
		}
		(void)teclas(EE_PLAY_TECLA_IZQUIERDA, 1);
	}
	PIDE(puestas > 3 && pasadas > 20 && pinta() == 0);
	/* sin guardar: pregunta, se puede seguir y se puede descartar */
	PIDE(teclas(EE_PLAY_TECLA_ESC, 1) == 0);
	civs_consulta(&e);
	PIDE(e.dialogo == CIVS_DESCARTAR && todo_cabe() == 0 && pinta() == 0);
	PIDE(clic_en(CIVS_ID_NO) == 0);
	civs_consulta(&e);
	PIDE(e.pantalla == CIVS_EDITOR && !e.dialogo && e.gastado > 90);
	(void)teclas(EE_PLAY_TECLA_ESC, 1);
	PIDE(clic_en(CIVS_ID_SI) == 0);
	civs_consulta(&e);
	PIDE(e.pantalla == CIVS_VISOR && e.n_propias == 0);
	return 0;
}

/* Crear con el raton, volver a abrir, cambiar el nombre, obtenerla, copiarla y borrarla. */
static int prueba_guardar(const play_menu *mn)
{
	civs_estado e;
	ee_civ c;
	int gastado, juego;

	civs_consulta(&e);
	juego = e.juego;
	PIDE(clic_en(CIVS_ID_NUEVA) == 0);
	escribe("babylon");
	PIDE(activo(CIVS_ID_GUARDA) && clic_en(CIVS_ID_GUARDA) == 0);
	civs_consulta(&e);
	PIDE(e.pantalla == CIVS_EDITOR && e.error[0]); /* es de una del juego */
	(void)teclas(EE_PLAY_TECLA_BORRA, 20);
	escribe("los \xf1us");
	civs_consulta(&e);
	PIDE(!strcmp(e.nombre, "Los \xd1us"));
	clic_fila(CIVS_CATEGORIAS, 2);
	clic_fila(CIVS_MEJORAS, 0);
	clic_fila(CIVS_MEJORAS, 1);
	clic_fila(CIVS_MEJORAS, 2);
	clic_fila(CIVS_MEJORAS, 1); /* quitar */
	civs_consulta(&e);
	gastado = e.gastado;
	PIDE(gastado > 0 && todo_cabe() == 0 && clic_en(CIVS_ID_GUARDA) == 0);
	civs_consulta(&e);
	PIDE(e.pantalla == CIVS_VISOR && e.n_propias == 1 && e.propia && e.gastado == gastado &&
		!strcmp(e.nombre, "Los \xd1us"));
	PIDE(ee_civ_obtener(e.db, e.carpeta, "LOS \xd1us", &c) == EE_CIV_PROPIA && c.n_bonos == 2 &&
		ee_civ_gastado(e.db, &c) == gastado);
	/* sigue ahi al salir y volver a entrar */
	PIDE(clic_en(CIVS_ID_VOLVER) == 1 && civs_abre(mn) == 0);
	civs_consulta(&e);
	if (e.juego != juego) /* se abre siempre con el ultimo */
		(void)teclas('j', 1);
	(void)teclas(EE_PLAY_TECLA_INICIO, 1);
	civs_consulta(&e);
	PIDE(e.propia && e.gastado == gastado && todo_cabe() == 0);
	/* modificar: otro nombre y una mejora mas */
	PIDE(clic_en(CIVS_ID_CAMBIA) == 0 && clic_en(CIVS_ID_NOMBRE) == 0);
	escribe(" dos");
	clic_fila(CIVS_CATEGORIAS, 3);
	clic_fila(CIVS_MEJORAS, 0);
	PIDE(clic_en(CIVS_ID_GUARDA) == 0);
	civs_consulta(&e);
	PIDE(e.n_propias == 1 && !strcmp(e.nombre, "Los \xd1us Dos") && e.gastado > gastado);
	PIDE(ee_civ_obtener(e.db, e.carpeta, "Los \xd1us", &c) == EE_CIV_FALTA);
	/* una copia con el mismo nombre no vale; con el que propone, si */
	(void)teclas('c', 1);
	escribe("los \xf1us dos");
	PIDE(clic_en(CIVS_ID_GUARDA) == 0);
	civs_consulta(&e);
	PIDE(e.pantalla == CIVS_EDITOR && e.error[0] && todo_cabe() == 0);
	escribe(" bis");
	PIDE(clic_en(CIVS_ID_GUARDA) == 0);
	civs_consulta(&e);
	PIDE(e.pantalla == CIVS_VISOR && e.n_propias == 2 && pinta() == 0);
	/* borrar pregunta antes */
	while (e.n_propias) {
		int antes = e.n_propias;

		(void)teclas(EE_PLAY_TECLA_INICIO, 1);
		(void)teclas(EE_PLAY_TECLA_SUPR, 1);
		civs_consulta(&e);
		PIDE(e.dialogo == CIVS_BORRAR && todo_cabe() == 0);
		(void)teclas(EE_PLAY_TECLA_ESC, 1);
		civs_consulta(&e);
		PIDE(e.n_propias == antes && !e.dialogo);
		(void)teclas(EE_PLAY_TECLA_SUPR, 1);
		PIDE(clic_en(CIVS_ID_SI) == 0);
		civs_consulta(&e);
		PIDE(e.n_propias == antes - 1 && !e.dialogo);
	}
	return 0;
}

/* Una del juego que se pasa: no se guarda hasta quitar lo que sobra. */
static int prueba_copia(void)
{
	civs_estado e;
	int c, f;

	(void)teclas(EE_PLAY_TECLA_INICIO, 1);
	civs_consulta(&e);
	for (f = 0; e.gastado <= EE_CIV_PRESUPUESTO; f++) {
		if (f > 200)
			return 0; /* las del juego base no se pasan: llegan a 112 */
		(void)teclas(EE_PLAY_TECLA_ABAJO, 1);
		civs_consulta(&e);
	}
	PIDE(clic_en(CIVS_ID_COPIA) == 0);
	civs_consulta(&e);
	PIDE(e.pantalla == CIVS_EDITOR && e.gastado > EE_CIV_PRESUPUESTO && e.error[0] &&
		!activo(CIVS_ID_GUARDA) && todo_cabe() == 0 && pinta() == 0);
	/* pulsar dos veces deja lo puesto igual: se quita lo que haya y no se puede volver a poner
	 * mientras se pase */
	(void)teclas(EE_PLAY_TECLA_TAB, 1);
	for (c = 0; c < 26 && e.gastado > EE_CIV_PRESUPUESTO; c++) {
		(void)teclas(EE_PLAY_TECLA_DERECHA, 1);
		for (f = 0; f < 24 && e.gastado > EE_CIV_PRESUPUESTO; f++) {
			int antes = e.gastado;

			(void)teclas(' ', 1);
			civs_consulta(&e);
			PIDE(e.gastado <= antes || e.gastado <= EE_CIV_PRESUPUESTO);
			(void)teclas(EE_PLAY_TECLA_ABAJO, 1);
		}
		(void)teclas(EE_PLAY_TECLA_IZQUIERDA, 1);
		(void)teclas(EE_PLAY_TECLA_ABAJO, 1);
	}
	PIDE(e.gastado <= EE_CIV_PRESUPUESTO && activo(CIVS_ID_GUARDA));
	(void)teclas(EE_PLAY_TECLA_ESC, 1);
	PIDE(clic_en(CIVS_ID_SI) == 0);
	return 0;
}

int comprueba_civs(const play_menu *mn)
{
	civs_estado e;
	int j, n;

	if (civs_abre(mn) != 0) {
		printf("civilizaciones: los datos no traen; no se prueban\n");
		return 0;
	}
	civs_consulta(&e);
	n = e.n_juegos;
	PIDE(e.carpeta[0] && e.n_propias == 0);
	PIDE(prueba_visor(&e) == 0);
	for (j = 0; j < n; j++) {
		PIDE(prueba_presupuesto() == 0);
		PIDE(prueba_guardar(mn) == 0);
		PIDE(prueba_copia() == 0);
		if (n > 1)
			(void)teclas('j', 1);
	}
	/* cualquier tecla y clic en cualquier parte, a varios tamanos */
	{
		uint32_t azar = 3;
		int i;

		for (i = 0; i < 6000; i++) {
			static const int raras[] = { EE_PLAY_TECLA_ARRIBA, EE_PLAY_TECLA_ABAJO,
				EE_PLAY_TECLA_IZQUIERDA, EE_PLAY_TECLA_DERECHA, EE_PLAY_TECLA_INTRO,
				EE_PLAY_TECLA_TAB, EE_PLAY_TECLA_ESC, EE_PLAY_TECLA_REPAG, EE_PLAY_TECLA_AVPAG,
				EE_PLAY_TECLA_FIN, EE_PLAY_TECLA_INICIO, EE_PLAY_TECLA_BORRA, 'n', 'c', 'm', 'j',
				' ', EE_PLAY_TECLA_SUPR };
			int w = tamano[i / 50 % 4][0], h = tamano[i / 50 % 4][1], x, y;

			azar = azar * 1664525u + 1013904223u;
			x = (int)((azar >> 6) % (uint32_t)w);
			y = (int)((azar >> 14) % (uint32_t)h);
			switch (azar >> 30) {
			case 0:
				civs_raton_pulsa(EE_PLAY_BOTON_IZQUIERDO, x, y, w, h);
				break;
			case 1:
				(void)civs_raton_suelta(EE_PLAY_BOTON_IZQUIERDO, x, y, w, h);
				civs_rueda((int)(azar >> 8 & 1), w, h);
				break;
			default:
				(void)civs_tecla(raras[(azar >> 9) % (sizeof raras / sizeof *raras)], w, h);
				break;
			}
			civs_consulta(&e);
			PIDE(e.pantalla == CIVS_VISOR || e.gastado <= 200);
			if (i % 500 == 0)
				PIDE(pinta() == 0);
		}
	}
	/* lo que haya guardado el azar */
	{
		ee_civ_propia *l;
		size_t cuantas, i;

		civs_consulta(&e);
		ee_civ_propias_lista(e.carpeta, e.db, &l, &cuantas);
		for (i = 0; i < cuantas; i++)
			(void)ee_civ_propias_borra(e.carpeta, l[i].fichero);
		free(l);
	}
	civs_cierra();
	printf("civilizaciones: visor, presupuesto, guardar, cambiar, copiar y borrar con %d juego%s: "
		"ok\n", n, n == 1 ? "" : "s");
	return 0;
}
