/* SPDX-License-Identifier: GPL-3.0-only */
/* ee-guion: los guiones de las campanas. Los lee, los cuenta y los ejecuta sin ventana. */
#define _POSIX_C_SOURCE 200809L
#include "ee-guion.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void uso(void)
{
	fprintf(stderr,
		"uso: ee-guion censo CAMPANA.ssa...\n"
		"         lee el guion de todos sus escenarios y cuenta que condiciones y efectos usan\n"
		"     ee-guion corre DATOS.ssa CAMPANA.ssa [opciones]\n"
		"         juega cada mision sin que nadie mande y escribe su huella: la misma en 32 y en\n"
		"         64 bits. A la mitad la guarda, la carga y sigue con las dos, que han de acabar\n"
		"         iguales\n"
		"         --mision N (todas) --segundos N (180) --traza (lo que va diciendo el guion)\n"
		"         --dificultad 0..2 (1) --objeto N (cada diez segundos, quien es ese objeto)\n"
		"     ee-guion juega DATOS.ssa CAMPANA.ssa ORDENES.txt [--segundos N] [--dificultad 0..2]\n"
		"         [--traza] [--mapa (al acabar, donde esta cada cosa)]\n"
		"         juega una mision con las ordenes de un fichero (tools/misiones; que se puede\n"
		"         escribir esta en tools/ee-guion-juega.c) y dice si se gana\n"
		"     ee-guion pruebas DATOS.ssa\n"
		"         las condiciones y los efectos, uno a uno, en una partida de prueba\n");
	exit(2);
}

static void abre_mision(ee_ssa *archivo, const char *ruta, ee_scn *s)
{
	void *datos;
	size_t tam;
	int e = ee_ssa_find(archivo, ruta);

	if (e < 0 || ee_ssa_read(archivo, (uint32_t)e, &datos, &tam) != 0)
		ee_fatal("no se pudo leer '%s'", ruta);
	if (ee_scn_load(datos, tam, s) != 0)
		ee_fatal("'%s' no parece un escenario .scn", ruta);
	free(datos);
}

/* ---------------------------------------------------------------------- censo */

#define ATRIBUTOS 64

typedef struct {
	unsigned escenarios, con_guion;
	unsigned disparadores, condiciones[EE_GC_TIPOS];
	unsigned efectos[EE_GE_CLASES][16];
	unsigned atributo_condicion[ATRIBUTOS], atributo_efecto[ATRIBUTOS];
	unsigned atributo_unidad[EE_GU_ATRIBUTOS], atributo_clase[EE_GU_ATRIBUTOS];
	unsigned calamidad[32];
	unsigned pedido[6], cercania[3];
	unsigned refs, refs_halladas, refs_mundo, refs_mundo_halladas;
} censo;

static int compara_u32(const void *a, const void *b)
{
	uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;

	return x < y ? -1 : x > y;
}

/* Las unidades que hay en el escenario, como las citan los objetos del guion. */
static uint32_t *series_del_escenario(const ee_scn *s, size_t *n)
{
	ee_scn_unidad *unidades = NULL;
	ee_scn_object_placement *fijas = NULL;
	size_t a = 0, c = 0, i, k = 0;
	uint32_t *v;

	ee_scn_get_units(s, &unidades, &a);
	ee_scn_get_map_objects(s, &fijas, &c);
	v = (uint32_t *)ee_malloc((a + c) * sizeof *v);
	for (i = 0; i < a; i++)
		v[k++] = unidades[i].o.player << 24 | unidades[i].o.serial;
	for (i = 0; i < c; i++)
		v[k++] = fijas[i].auxiliary_raw & 0xffffffu;
	free(unidades);
	free(fijas);
	qsort(v, k, sizeof *v, compara_u32);
	*n = k;
	return v;
}

static void cuenta_guion(const ee_guion *g, const ee_scn *s, censo *c)
{
	size_t n_series;
	uint32_t i, k, *series = series_del_escenario(s, &n_series);

	c->disparadores += g->n_disparadores;
	/* cuenta lo que usan los disparadores, no lo que solo esta declarado */
	for (i = 0; i < g->n_disparadores; i++) {
		const ee_guion_disparador *t = &g->disparadores[i];

		for (k = 0; k < t->n_condiciones; k++) {
			const ee_guion_condicion *q;

			if (!t->condiciones[k].condicion) {
				c->condiciones[EE_GC_SIEMPRE]++;
				continue;
			}
			q = &g->condiciones[t->condiciones[k].condicion - 1];
			c->condiciones[q->tipo]++;
			if (q->tipo == EE_GC_JUGADOR && q->atributo < ATRIBUTOS)
				c->atributo_condicion[q->atributo]++;
		}
		for (k = 0; k < t->n_efectos; k++) {
			const ee_guion_efecto *e;

			if (!t->efectos[k].efecto) {
				c->efectos[EE_GE_NADA][0]++;
				continue;
			}
			e = &g->efectos[t->efectos[k].efecto - 1];
			if (e->accion < 16)
				c->efectos[e->clase][e->accion]++;
			if (e->clase == EE_GE_JUGADOR && e->accion == EE_GP_ATRIBUTO &&
				e->atributo_jugador < ATRIBUTOS)
				c->atributo_efecto[e->atributo_jugador]++;
			if (e->clase == EE_GE_OBJETO && e->accion == EE_GO_ATRIBUTO &&
				e->atributo < EE_GU_ATRIBUTOS)
				c->atributo_unidad[e->atributo]++;
			if (e->clase == EE_GE_OBJETO && e->accion == EE_GO_CLASE &&
				e->atributo < EE_GU_ATRIBUTOS)
				c->atributo_clase[e->atributo]++;
			if (e->clase == EE_GE_PARTIDA && e->accion == EE_GT_CALAMIDAD && e->grafico < 32)
				c->calamidad[e->grafico]++;
		}
	}
	for (i = 0; i < g->n_objetos; i++) {
		const ee_guion_objeto *ob = &g->objetos[i];
		const uint32_t pedidos[6] = { ob->en_zona, ob->cerca_de, ob->con_atributo, ob->visible,
			ob->con_estado, ob->elegido };

		for (k = 0; k < 6; k++)
			c->pedido[k] += pedidos[k] != EE_G3_IGUAL;
		if (ob->cerca_de && ob->cercania < 3)
			c->cercania[ob->cercania]++;
		for (k = 0; k < ob->n_refs; k++) {
			int hallada = bsearch(&ob->refs[k], series, n_series, sizeof *series, compara_u32) != NULL;

			if (ob->refs[k] >> 24) {
				c->refs++;
				c->refs_halladas += (unsigned)hallada;
			} else {
				c->refs_mundo++;
				c->refs_mundo_halladas += (unsigned)hallada;
			}
		}
	}
	free(series);
}

static int cmd_censo(int argc, char **argv)
{
	static const char *const pedidos[6] = { "en una zona", "cerca de otro", "con un atributo",
		"visible por", "en un estado", "elegido por" };
	censo c;
	int fallos = 0, i;
	unsigned k, m;

	if (argc < 1)
		uso();
	memset(&c, 0, sizeof c);
	for (i = 0; i < argc; i++) {
		ee_campana campana;
		ee_ssa archivo;
		int j;

		if (ee_ssa_open(&archivo, argv[i]) != 0 ||
			ee_campana_lee(&archivo, argv[i], &campana) != 0)
			ee_fatal("no se pudo leer la campana '%s'", argv[i]);
		printf("%s\n", campana.nombre);
		for (j = 0; j < campana.n_misiones; j++) {
			const char *titulo = campana.misiones[j].titulo;
			ee_guion g;
			char error[160];
			ee_scn s;
			ee_scn_inicio *inicio = (ee_scn_inicio *)ee_malloc(EE_SCN_MAX_PLAYERS * sizeof *inicio);
			int jugadores = 0, hay;

			abre_mision(&archivo, campana.misiones[j].ruta, &s);
			hay = ee_guion_de_escenario(&s, &g, error, sizeof error);
			c.escenarios++;
			if (hay != 1 || ee_scn_get_inicio(&s, inicio, EE_SCN_MAX_PLAYERS, &jugadores) != 0) {
				printf("FALLO  %s: %s\n", titulo, hay != 1 ? error[0] ? error : "sin guion" :
					"sin estado inicial");
				fallos++;
			} else {
				c.con_guion++;
				cuenta_guion(&g, &s, &c);
				printf("%2d. %-44s %4u disparadores %4u condiciones %4u efectos %4u objetos "
					"%3u zonas %2d jugadores\n", j + 1, titulo,
					(unsigned)g.n_disparadores, (unsigned)g.n_condiciones, (unsigned)g.n_efectos,
					(unsigned)g.n_objetos, (unsigned)g.n_zonas, jugadores);
			}
			ee_guion_libera(&g);
			ee_scn_free(&s);
			free(inicio);
		}
		ee_campana_libera(&campana);
		ee_ssa_close(&archivo);
	}
	printf("\n%u de %u escenarios leidos enteros, con %u disparadores\n", c.con_guion, c.escenarios,
		c.disparadores);
	printf("unidades citadas que estan en el mapa: %u de %u de jugadores y %u de %u del mundo\n",
		c.refs_halladas, c.refs, c.refs_mundo_halladas, c.refs_mundo);
	printf("\ncondiciones en uso\n");
	for (k = 0; k < EE_GC_TIPOS; k++)
		printf("  %5u %s\n", c.condiciones[k], ee_guion_nombre_condicion(k));
	printf("\natributos de jugador en las condiciones y en los efectos\n");
	for (k = 0; k < ATRIBUTOS; k++)
		if (c.atributo_condicion[k] || c.atributo_efecto[k])
			printf("  %5u %5u %s\n", c.atributo_condicion[k], c.atributo_efecto[k],
				ee_guion_nombre_atributo_jugador(k));
	printf("\nefectos en uso\n");
	for (k = 0; k < EE_GE_CLASES; k++)
		for (m = 0; m < 16; m++)
			if (c.efectos[k][m])
				printf("  %5u %s: %s\n", c.efectos[k][m], ee_guion_nombre_clase(k),
					ee_guion_nombre_accion(k, m));
	printf("\natributos de unidad y de clase\n");
	for (k = 0; k < EE_GU_ATRIBUTOS; k++)
		if (c.atributo_unidad[k] || c.atributo_clase[k])
			printf("  %5u %5u %s\n", c.atributo_unidad[k], c.atributo_clase[k],
				ee_guion_nombre_atributo_unidad(k));
	printf("\ncalamidades por numero:");
	for (k = 0; k < 32; k++)
		if (c.calamidad[k])
			printf(" %u:%u", k, c.calamidad[k]);
	printf("\n\nlo que se pide a los objetos\n");
	for (k = 0; k < 6; k++)
		printf("  %5u %s\n", c.pedido[k], pedidos[k]);
	printf("  cercania: %u a la vista, %u al alcance y %u al lado\n", c.cercania[0], c.cercania[1],
		c.cercania[2]);
	return fallos != 0;
}

/* ---------------------------------------------------------------------- corre */

#define TIPO_ESPACIO 79u
#define ORILLA 0.01f

static float relieve(const void *datos, float x, float y)
{
	return ee_scn_height_at((const ee_scn_terrain *)datos, x, y);
}

/* La misma regla que ee-play. */
static int suelo(const void *datos, float x, float y)
{
	int ok = 0;
	unsigned tipo = ee_scn_type_id(ee_scn_type_at((const ee_scn_terrain *)datos, x, y, &ok));

	if (ok && tipo == TIPO_ESPACIO)
		return EE_SK_SUELO_ESPACIO;
	if (relieve(datos, x, y) < -ORILLA)
		return EE_SK_SUELO_AGUA;
	return ee_scn_type_at((const ee_scn_terrain *)datos, x, y, &ok) & EE_SCN_CORTA ? EE_SK_SUELO_RISCO :
		EE_SK_SUELO_TIERRA;
}

void abre_juego(juego *j, const char *ruta)
{
	memset(j, 0, sizeof *j);
	if (ee_ssa_open(&j->datos, ruta) != 0 || ee_economy_load(&j->datos, &j->economia) != 0 ||
		ee_techtree_load(&j->datos, &j->arbol) != 0)
		ee_fatal("no se pueden leer los datos de '%s'", ruta);
	j->con_religion = ee_religion_load(&j->datos, &j->economia, &j->arbol, &j->religion) == 0;
}

void empieza_mision(mision *w, juego *j, ee_ssa *archivo, const char *ruta, int dificultad)
{
	char error[160];

	memset(w, 0, sizeof *w);
	w->j = j;
	abre_mision(archivo, ruta, &w->escenario);
	if (ee_guion_de_escenario(&w->escenario, &w->guion, error, sizeof error) != 1 ||
		ee_scn_get_terrain(&w->escenario, &w->terreno) != 0 ||
		ee_mision_reparte(&w->escenario, &w->guion, &w->reparto) != 0)
		ee_fatal("la mision '%s' no se entiende", ruta);
	ee_sk_init(&w->m, &j->economia, (float)w->terreno.width, (float)w->terreno.height, 1000.0f);
	w->m.relieve = relieve;
	w->m.relieve_datos = &w->terreno;
	ee_sk_set_ground(&w->m, suelo, &w->terreno);
	(void)ee_sk_set_stealth(&w->m, &j->datos);
	if (j->con_religion)
		(void)ee_sk_set_religion(&w->m, &j->religion);
	ee_sk_set_techtree(&w->m, &j->arbol);
	(void)ee_variante_carga(&j->datos, EE_VARIANTE_NORMAL, &w->m.variante);
	if (ee_mision_pon(&w->m, &w->escenario, &w->guion, &w->reparto, dificultad, 1u) != 0)
		ee_fatal("no se puede preparar '%s'", ruta);
	ee_sk_set_fog(&w->m, EE_SK_MAPA_POR_EXPLORAR);

	w->cabecera.campana = 1;
	w->cabecera.dificultad = dificultad;
	w->cabecera.rate_scale = 1000.0f;
	w->cabecera.limite_unidades = w->m.unit_limit;
	w->cabecera.jugadores = w->m.n_jugadores;
	w->cabecera.bando[0] = EE_ESCENARIO_BANDOS;
	w->cabecera.epoca_partida = EE_ESCENARIO_EPOCA;
	snprintf(w->cabecera.archivo, sizeof w->cabecera.archivo, "Campaigns/x.ssa");
	snprintf(w->cabecera.mapa, sizeof w->cabecera.mapa, "x");
	w->cabecera.mapa_huella = ee_guardado_huella_mapa(&w->escenario);
	w->entorno.economy = &j->economia;
	w->entorno.techtree = &j->arbol;
	w->entorno.sigilo = &j->datos;
	w->entorno.religion = j->con_religion ? &j->religion : NULL;
	w->entorno.guion = &w->guion;
	w->entorno.ancho = (float)w->terreno.width;
	w->entorno.alto = (float)w->terreno.height;
	w->entorno.relieve = relieve;
	w->entorno.relieve_datos = &w->terreno;
	w->entorno.suelo = suelo;
	w->entorno.suelo_datos = &w->terreno;
	w->entorno.mapa_huella = w->cabecera.mapa_huella;
}

void acaba_mision(mision *w)
{
	ee_sk_free(&w->m);
	ee_guion_libera(&w->guion);
	ee_scn_free(&w->escenario);
}

void copia_partida(const mision *w, ee_sk_match *otra)
{
	static const ee_guardado_vista vista = { 1.0f, 1.0f, 10.0f, 0 };
	ee_guardado_bufer b = { 0 };
	char error[256];

	if (ee_guardado_escribe(&w->m, &w->cabecera, &vista, &b, error, sizeof error) != 0)
		ee_fatal("no se puede guardar: %s", error);
	if (ee_guardado_lee(b.datos, b.n, &w->entorno, otra, NULL, NULL, error, sizeof error) != 0)
		ee_fatal("no se puede cargar: %s", error);
	ee_guardado_libera(&b);
}

/* Lo que ha dicho el guion desde el suceso `desde`. */
unsigned cuenta_sucesos(const ee_sk_match *m, unsigned desde)
{
	static const char *const nombre[] = { "", "dialogo", "charla", "texto", "sonido", "camara",
		"bengala", "se aclara", "se oscurece", "grafico", "empieza cine", "acaba cine", "fuente",
		"VICTORIA", "DERROTA" };
	const ee_sk_guion *q = m->guion;

	for (; desde != q->n_sucesos; desde++) {
		const ee_sg_suceso *s = &q->sucesos[desde % EE_SG_SUCESOS];
		const ee_guion_efecto *e = s->efecto ? &q->g->efectos[s->efecto - 1] : NULL;

		printf("  %6.1f %-12s", (double)m->time, nombre[s->que]);
		if (s->x >= 0.0f)
			printf(" (%.0f, %.0f)", (double)s->x, (double)s->y);
		if (e)
			printf(" %s: %.300s", e->nombre, s->que == EE_SG_DIALOGO || s->que == EE_SG_CHARLA ?
				e->mensaje : s->que == EE_SG_TEXTO ? e->texto : e->sonido);
		printf("\n");
	}
	return desde;
}

/* Quien cumple ahora lo que pide un objeto del guion. */
static void ensena_objeto(ee_sk_match *m, uint32_t objeto)
{
	int v[24];
	size_t i, n = ee_sk_guion_busca(m, objeto, v, 24);

	printf("  %6.1f [%u \"%s\"] %u:", (double)m->time, (unsigned)objeto,
		m->guion->g->objetos[objeto - 1].nombre, (unsigned)n);
	for (i = 0; i < n && i < 24; i++) {
		const ee_sk_entity *e = v[i] >= 0 ? &m->entities[v[i]] : NULL;

		if (e)
			printf(" %u/%d(%.1f,%.1f vida %.0f estado %d%s)", (unsigned)e->type_id, e->team,
				(double)e->x, (double)e->y, (double)e->hp, e->state,
				e->marcas & EE_SK_MARCA_FUERA ? " fuera" : "");
		else
			printf(" fuente o cadaver");
	}
	printf("\n");
}

static int juega_mision(mision *w, int segundos, int traza, uint32_t objeto)
{
	ee_sk_match otra;
	long pasos = 10L * segundos, i;
	unsigned vistos = 0;
	int hay_otra = 0, k, solos = 0;
	uint64_t huella;

	w->m.guion->callado = !traza;
	memset(&otra, 0, sizeof otra);
	for (k = 0; k < w->m.n_jugadores; k++)
		solos += w->m.ia[k].automatico;
	for (i = 0; i < pasos; i++) {
		if (i == pasos / 2) {
			copia_partida(w, &otra);
			otra.guion->callado = 1;
			hay_otra = 1;
		}
		ee_sk_update(&w->m, PASO);
		if (hay_otra)
			ee_sk_update(&otra, PASO);
		if (traza)
			vistos = cuenta_sucesos(&w->m, vistos);
		if (objeto && objeto <= w->guion.n_objetos && i % 100 == 0)
			ensena_objeto(&w->m, objeto);
	}
	huella = ee_guardado_huella(&w->m);
	printf("%08x%08x %s %5.0f s %5u disparos %5u efectos %4u sin hacer %4u dudas %d solos\n",
		(unsigned)(huella >> 32), (unsigned)(huella & 0xffffffffu),
		w->m.result > 0 ? "gana  " : w->m.result < 0 ? "pierde" : "sigue ", (double)w->m.time,
		w->m.guion->disparos, w->m.guion->hechos, w->m.guion->sin_hacer, w->m.guion->dudosas, solos);
	k = hay_otra && ee_guardado_huella(&otra) != huella;
	if (k)
		printf("FALLO: la partida cargada no acaba igual\n");
	if (hay_otra)
		ee_sk_free(&otra);
	return k;
}

static int cmd_corre(int argc, char **argv)
{
	int cual = 0, segundos = 180, traza = 0, dificultad = 1, objeto = 0, i, fallos = 0;
	ee_campana campana;
	ee_ssa archivo;
	juego j;

	if (argc < 2)
		uso();
	for (i = 2; i < argc; i++) {
		if (!strcmp(argv[i], "--traza"))
			traza = 1;
		else if (!strcmp(argv[i], "--mision") && i + 1 < argc)
			cual = atoi(argv[++i]);
		else if (!strcmp(argv[i], "--segundos") && i + 1 < argc)
			segundos = atoi(argv[++i]);
		else if (!strcmp(argv[i], "--objeto") && i + 1 < argc)
			objeto = atoi(argv[++i]);
		else if (!strcmp(argv[i], "--dificultad") && i + 1 < argc)
			dificultad = atoi(argv[++i]);
		else
			uso();
	}
	abre_juego(&j, argv[0]);
	if (ee_ssa_open(&archivo, argv[1]) != 0 || ee_campana_lee(&archivo, argv[1], &campana) != 0)
		ee_fatal("no se pudo leer la campana '%s'", argv[1]);
	for (i = 0; i < campana.n_misiones; i++) {
		mision *w;

		if (cual && cual != i + 1)
			continue;
		w = (mision *)ee_malloc(sizeof *w);
		empieza_mision(w, &j, &archivo, campana.misiones[i].ruta, dificultad);
		printf("%s %2d %-40.40s ", campana.nombre, i + 1, campana.misiones[i].titulo);
		if (traza || objeto)
			printf("\n");
		fallos += juega_mision(w, segundos, traza, (uint32_t)objeto);
		fflush(stdout);
		acaba_mision(w);
		free(w);
	}
	ee_campana_libera(&campana);
	ee_ssa_close(&archivo);
	return fallos != 0;
}

int main(int argc, char **argv)
{
	if (argc < 2)
		uso();
	if (!strcmp(argv[1], "censo"))
		return cmd_censo(argc - 2, argv + 2);
	if (!strcmp(argv[1], "corre"))
		return cmd_corre(argc - 2, argv + 2);
	if (!strcmp(argv[1], "juega"))
		return cmd_juega(argc - 2, argv + 2);
	if (!strcmp(argv[1], "pruebas"))
		return cmd_pruebas(argc - 2, argv + 2);
	uso();
	return 2;
}
