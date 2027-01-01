/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: el guion de un escenario en texto legible. */
#include "ee/guion.h"

#include "ee/ee.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Escribe un texto del juego en utf-8 y en una sola linea. */
static void texto(FILE *f, const char *s)
{
	char *u = ee_latin1_to_utf8(s, strlen(s));
	const char *p;

	fputc('"', f);
	for (p = u; *p; p++)
		fputc((unsigned char)*p < 32 ? ' ' : *p, f);
	fputc('"', f);
	free(u);
}

static const char *seleccion(uint32_t j, char *dest, size_t tam)
{
	static const char *const n[] = { "el mundo", "algun humano", "alguna maquina", "todos los humanos",
		"todas las maquinas", "cualquiera", "cualquier jugador" };

	if (j < EE_GJ_JUGADOR_1)
		return n[j];
	snprintf(dest, tam, "jugador %u", (unsigned)(j - EE_GJ_JUGADOR_1 + 1));
	return dest;
}

static void pon_objeto(FILE *f, const ee_guion *g, uint32_t n)
{
	if (!n || n > g->n_objetos) {
		fprintf(f, "(ningun objeto)");
		return;
	}
	fprintf(f, "[%u ", (unsigned)n);
	texto(f, g->objetos[n - 1].nombre);
	fputc(']', f);
}

static void pon_zona(FILE *f, const ee_guion *g, uint32_t z)
{
	if (z == EE_GUION_FUERA)
		fprintf(f, "fuera del mapa");
	else if (z == EE_GUION_ANTERIOR)
		fprintf(f, "la posicion anterior");
	else if (z - EE_GUION_ZONA < g->n_zonas) {
		fprintf(f, "zona %u ", (unsigned)(z - EE_GUION_ZONA + 1));
		texto(f, g->zonas[z - EE_GUION_ZONA].nombre);
	} else
		fprintf(f, "zona ?");
}

static void pon_disparador(FILE *f, const ee_guion *g, uint32_t t)
{
	if (t >= g->n_disparadores) {
		fprintf(f, "(ningun disparador)");
		return;
	}
	fprintf(f, "<%u ", (unsigned)t);
	texto(f, g->disparadores[t].nombre);
	fputc('>', f);
}

static void pon_condicion(FILE *f, const ee_guion *g, const ee_guion_condicion *c)
{
	char a[32], b[32];

	fprintf(f, "%s: ", ee_guion_nombre_condicion(c->tipo));
	switch (c->tipo) {
	case EE_GC_OBJETO:
		pon_objeto(f, g, c->objeto);
		break;
	case EE_GC_JUGADOR:
		fprintf(f, "%s de %s %s ", ee_guion_nombre_atributo_jugador(c->atributo),
			seleccion(c->jugador, a, sizeof a), ee_guion_nombre_comparacion(c->comparacion));
		if (c->con_jugador2)
			fprintf(f, "%s de %s", ee_guion_nombre_atributo_jugador(c->atributo2),
				seleccion(c->jugador2, b, sizeof b));
		else
			fprintf(f, "%d", (int)(int32_t)c->cantidad);
		break;
	case EE_GC_TECNOLOGIA:
		fprintf(f, "%s tiene %s %u", seleccion(c->jugador, a, sizeof a),
			c->tecnologia <= 15 ? "la epoca" : "la tecnologia", (unsigned)c->tecnologia);
		break;
	case EE_GC_DISPARADOR:
		pon_disparador(f, g, c->disparador);
		fprintf(f, " %s", c->encendido ? "esta encendido" : "ha disparado");
		break;
	case EE_GC_DIPLOMACIA:
		fprintf(f, "%s y %s son %s", seleccion(c->jugador, a, sizeof a),
			seleccion(c->jugador2, b, sizeof b), c->diplomacia ? "enemigos" : "aliados");
		break;
	case EE_GC_PARTIDA:
		if (c->es_tiempo)
			fprintf(f, "tiempo de partida entre %u y %u s", (unsigned)c->tiempo_min,
				(unsigned)c->tiempo_max);
		else if (c->es_hora)
			fprintf(f, "desde las %u h", (unsigned)c->hora);
		else
			fprintf(f, "dificultad %u", (unsigned)c->dificultad);
		break;
	case EE_GC_CHARLA:
		fprintf(f, "%s escribe ", seleccion(c->jugador, a, sizeof a));
		texto(f, c->charla);
		break;
	default:
		break;
	}
}

static const char *modo(uint32_t m, int de_jugador)
{
	static const char *const unidad[] = { "+", "-", "= " }, *const jugador[] = { "= ", "+", "-" };

	return m < 3 ? (de_jugador ? jugador : unidad)[m] : "? ";
}

static void pon_efecto(FILE *f, const ee_guion *g, const ee_guion_efecto *e)
{
	char a[32], b[32];
	uint32_t k;

	fprintf(f, "%s", ee_guion_nombre_clase(e->clase));
	if (e->clase == EE_GE_NADA)
		return;
	fprintf(f, ": %s ", ee_guion_nombre_accion(e->clase, e->accion));
	switch (e->clase) {
	case EE_GE_OBJETO:
		pon_objeto(f, g, e->objeto);
		switch (e->accion) {
		case EE_GO_MANDAR_A_OBJETO:
			fprintf(f, " -> ");
			pon_objeto(f, g, e->objeto_destino);
			fprintf(f, " tarea %u", (unsigned)e->tarea);
			break;
		case EE_GO_MANDAR_A_ZONA:
		case EE_GO_CREAR:
			fprintf(f, " -> ");
			pon_zona(f, g, e->zona_destino);
			if (e->accion == EE_GO_MANDAR_A_ZONA)
				fprintf(f, " tarea %u", (unsigned)e->tarea);
			break;
		case EE_GO_POSTURA:
			fprintf(f, " postura %u", (unsigned)e->postura);
			break;
		case EE_GO_ATRIBUTO:
		case EE_GO_CLASE:
			fprintf(f, " %s %s%d%s", ee_guion_nombre_atributo_unidad(e->atributo), modo(e->modo, 0),
				(int)e->valor, e->porcentaje ? " %" : "");
			break;
		case EE_GO_DUENO:
			fprintf(f, " para %s", seleccion(e->dueno, a, sizeof a));
			break;
		case EE_GO_NOMBRE:
			fputc(' ', f);
			texto(f, e->clase_nombre);
			break;
		case EE_GO_ORIENTAR:
			fprintf(f, " a %d grados%s", (int)e->valor, e->porcentaje ? " de golpe" : "");
			break;
		default:
			break;
		}
		break;
	case EE_GE_JUGADOR:
		fprintf(f, "de %s", seleccion(e->jugador, a, sizeof a));
		if (e->accion == EE_GP_CAMARA || e->accion == EE_GP_BENGALA) {
			fprintf(f, " en ");
			if (e->camara_en_zona)
				pon_zona(f, g, e->zona_camara);
			else
				pon_objeto(f, g, e->objeto_camara);
			if (e->accion == EE_GP_CAMARA)
				fprintf(f, " velocidad %d zoom %u%s", (int)e->camara_velocidad,
					(unsigned)e->camara_zoom, e->seguir ? " siguiendolo" : "");
		} else if (e->accion == EE_GP_DIPLOMACIA)
			fprintf(f, " con %s: %s", seleccion(e->jugador2, b, sizeof b),
				e->diplomacia ? "enemigos" : "aliados");
		else if (e->accion == EE_GP_ATRIBUTO)
			fprintf(f, ": %s %s%d", ee_guion_nombre_atributo_jugador(e->atributo_jugador),
				modo(e->modo_jugador, 1), (int)e->cantidad);
		else if (e->accion == EE_GP_TECNOLOGIA)
			fprintf(f, ": %s %u", e->dar ? "da" : "quita", (unsigned)e->tecnologia);
		else if (e->accion == EE_GP_PUNTOS_CIV)
			fprintf(f, ": %u", (unsigned)e->clase_texto);
		break;
	case EE_GE_DISPARADOR:
		pon_disparador(f, g, e->disparador);
		break;
	case EE_GE_MEDIA:
		if (e->accion == EE_GM_TEXTO) {
			static const char *const donde[] = { "pistas", "instrucciones", "historia" };

			fprintf(f, "(%s, %s) ", e->clase_texto < 3 ? donde[e->clase_texto] : "?",
				e->anadir ? "anadir" : "borrar");
			texto(f, e->texto);
			break;
		}
		fprintf(f, "a %s ", seleccion(e->jugador_destino, a, sizeof a));
		if (e->accion != EE_GM_SONIDO)
			texto(f, e->mensaje);
		if (e->accion == EE_GM_DIALOGO) {
			fprintf(f, " de ");
			pon_objeto(f, g, e->objeto);
		}
		if (e->sonido[0]) {
			fprintf(f, " sonido ");
			texto(f, e->sonido);
		}
		fprintf(f, " %u s", (unsigned)e->duracion);
		break;
	case EE_GE_PARTIDA:
		if (e->accion == EE_GT_HORA)
			fprintf(f, "%u h", (unsigned)e->hora);
		else if (e->accion == EE_GT_CICLO)
			fprintf(f, "%u s", (unsigned)e->ciclo);
		else if (e->accion == EE_GT_CALAMIDAD || e->accion == EE_GT_GRAFICO) {
			fprintf(f, "%u en ", (unsigned)e->grafico);
			if (e->grafico_en_zona)
				pon_zona(f, g, e->zona_grafico);
			else
				pon_objeto(f, g, e->objeto_grafico);
			fprintf(f, " %u s", (unsigned)e->duracion);
		} else if (e->accion == EE_GT_EMPIEZA_CINEMATICA)
			fprintf(f, "velocidad %.2f", (double)e->velocidad);
		break;
	case EE_GE_IA:
		fprintf(f, "de %s: ", seleccion(e->jugador, a, sizeof a));
		if (e->accion <= EE_GI_GRUPO) {
			fprintf(f, "%s ", e->ia_ataca ? "atacar" : "defender");
			if (e->ia_en_zona)
				pon_zona(f, g, e->ia_zona);
			else
				pon_objeto(f, g, e->ia_objeto);
			fprintf(f, "%s", e->ia_rellena ? ", con sus favoritas" : "");
		} else
			fprintf(f, "%u %u %s valor %.2f", (unsigned)e->ia[1], (unsigned)e->ia[2],
				e->ia_encendido ? "si" : "no", (double)e->velocidad);
		for (k = 0; k < e->n_grupo; k++) {
			fputc(' ', f);
			pon_objeto(f, g, e->grupo[k]);
		}
		break;
	default:
		break;
	}
}

static void pon_estado(FILE *f, uint32_t pedido, const char *que)
{
	if (pedido != EE_G3_IGUAL)
		fprintf(f, ", %s%s", pedido == EE_G3_NO ? "NO " : "", que);
}

static void vuelca_objetos(FILE *f, const ee_guion *g, const char *(*nombre)(uint32_t, void *),
		void *contexto)
{
	uint32_t i, k;
	char a[32];

	fprintf(f, "\nOBJETOS %u\n", (unsigned)g->n_objetos);
	for (i = 0; i < g->n_objetos; i++) {
		const ee_guion_objeto *ob = &g->objetos[i];

		fprintf(f, "  %u ", (unsigned)(i + 1));
		texto(f, ob->nombre);
		if (ob->en_mapa || ob->n_refs) {
			fprintf(f, " en el mapa:");
			for (k = 0; k < ob->n_refs && k < 12; k++)
				fprintf(f, " %u/%u", (unsigned)(ob->refs[k] >> 24), (unsigned)(ob->refs[k] & 0xffffffu));
			if (ob->n_refs > 12)
				fprintf(f, " y %u mas", (unsigned)(ob->n_refs - 12));
		} else {
			fprintf(f, " de %s", seleccion(ob->dueno, a, sizeof a));
			if (ob->usa_objeto) {
				fprintf(f, " usando ");
				pon_objeto(f, g, ob->usa_objeto);
			} else if (ob->clase)
				fprintf(f, " clase %u%s%s", (unsigned)ob->clase, nombre ? " " : "",
					nombre ? nombre(ob->clase, contexto) : "");
			if (ob->familia)
				fprintf(f, " familia %u", (unsigned)ob->familia);
		}
		fprintf(f, " %u..%u%s", (unsigned)ob->minimo, (unsigned)ob->maximo,
			ob->dinamico ? " dinamico" : "");
		if (ob->en_zona) {
			pon_estado(f, ob->en_zona, "en ");
			pon_zona(f, g, ob->zona);
		}
		if (ob->cerca_de) {
			pon_estado(f, ob->cerca_de, ob->cercania == 0 ? "a la vista de " :
				ob->cercania == 1 ? "al alcance de " : "al lado de ");
			pon_objeto(f, g, ob->objeto_cercano);
		}
		if (ob->con_atributo) {
			pon_estado(f, ob->con_atributo, ee_guion_nombre_atributo_unidad(ob->atributo));
			fprintf(f, " (%u) %d..%d%s", (unsigned)ob->atributo, (int)(int32_t)ob->atributo_min, (int)(int32_t)ob->atributo_max,
				ob->porcentaje ? " %" : "");
		}
		if (ob->visible) {
			pon_estado(f, ob->visible, "visible por ");
			fprintf(f, "%s", seleccion(ob->visible_por, a, sizeof a));
		}
		if (ob->con_estado) {
			pon_estado(f, ob->con_estado, "estado ");
			fprintf(f, "%u", (unsigned)ob->estado);
		}
		if (ob->elegido) {
			pon_estado(f, ob->elegido, "elegido por ");
			fprintf(f, "%s", seleccion(ob->elegido_por, a, sizeof a));
		}
		fputc('\n', f);
	}
}

void ee_guion_vuelca(FILE *f, const ee_guion *g, const char *(*nombre)(uint32_t, void *),
		void *contexto)
{
	static const char *const formas[] = { "rectangulo", "casilla", "continente", "ciudad" };
	static const char *const titulos[] = { "suelto", "pistas", "historia", "pelicula", "sonido",
		"instrucciones", "imagen" };
	uint32_t i, k;

	fprintf(f, "TEXTOS\n");
	for (i = 0; i < EE_GX_TEXTOS; i++)
		if (g->textos[i][0]) {
			fprintf(f, "  %s: ", titulos[i]);
			texto(f, g->textos[i]);
			fputc('\n', f);
		}
	fprintf(f, "\nDISPARADORES %u\n", (unsigned)g->n_disparadores);
	for (i = 0; i < g->n_disparadores; i++) {
		const ee_guion_disparador *t = &g->disparadores[i];

		fprintf(f, "<%u> ", (unsigned)i);
		texto(f, t->nombre);
		fprintf(f, " %s%s%s", t->encendido ? "encendido" : "apagado", t->bucle ? ", en bucle" : "",
			t->en_cinematica ? ", en cinematica" : "");
		if (t->segundos_cierta)
			fprintf(f, ", tras %u s", (unsigned)t->segundos_cierta);
		fputc('\n', f);
		for (k = 0; k < t->n_condiciones; k++) {
			const ee_guion_enlace_c *e = &t->condiciones[k];

			fprintf(f, "    si %s", e->negada ? "NO " : "");
			if (e->condicion)
				pon_condicion(f, g, &g->condiciones[e->condicion - 1]);
			else
				fprintf(f, "siempre");
			fprintf(f, "%s\n", e->union_ == EE_GUION_Y ? " Y" : e->union_ == EE_GUION_O ? " O" : "");
		}
		for (k = 0; k < t->n_efectos; k++) {
			const ee_guion_enlace_e *e = &t->efectos[k];

			fprintf(f, "    +%u s ", (unsigned)e->retardo);
			if (e->efecto)
				pon_efecto(f, g, &g->efectos[e->efecto - 1]);
			else
				fprintf(f, "nada");
			fprintf(f, "%s\n", e->union_ == EE_GUION_O ? " O" : "");
		}
	}
	vuelca_objetos(f, g, nombre, contexto);
	fprintf(f, "\nZONAS %u\n", (unsigned)g->n_zonas);
	for (i = 0; i < g->n_zonas; i++) {
		const ee_guion_zona *z = &g->zonas[i];

		fprintf(f, "  %u ", (unsigned)(i + 1));
		texto(f, z->nombre);
		fprintf(f, " %s en %.1f %.1f, de %.1f %.1f a %.1f %.1f\n", formas[z->forma], (double)z->x,
			(double)z->y, (double)z->x0, (double)z->y0, (double)z->x1, (double)z->y1);
	}
}
