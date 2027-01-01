/* SPDX-License-Identifier: GPL-3.0-only */
/* Campanas en el menu; ver ee-play-misiones.h y docs/CAMPANAS.md.
 *
 * Lo superado va en campanas.txt, en la carpeta de las partidas: una linea por victoria, con la
 * campana, su escenario y la dificultad. Solo se anade al final, asi que no se pierde nada aunque
 * falte alguna de las campanas. */
#include "ee-play-misiones.h"
#include "ee-play-campana.h"
#include "ee-play-hud.h"
#include "ee-play-sonido.h"

#include "ee/campana.h"
#include "ee/ee.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define FICHERO "campanas.txt"

typedef struct {
	int mapa;         /* en la lista del menu */
	char titulo[96];  /* latin-1 */
	int superada;     /* -1 o la dificultad */
} una_mision;

typedef struct {
	char *archivo, *nombre; /* el .ssa, y su nombre sin ruta ni extension */
	int orden;
	int n;
	una_mision *mision;
} una_campana;

struct play_misiones {
	una_campana *v;
	int n;
	/* La presentacion */
	char *texto[2];   /* la historia y las instrucciones; latin-1 */
	char voz[96];
	float suena;      /* segundos que le quedan */
	int salta;        /* pixeles pasados */
	int alto_texto, alto_visto;
};

/* ------------------------------------------------------------- la lista */

/* El orden en que se ofrecen: la de aprendizaje, las del juego y las de la expansion. */
static int orden_de(const char *nombre)
{
	static const char *const orden[] = { "EELearningCampaign", "EETheGreeks", "EETheBritish",
		"EETheGermans", "EETheFuture", "AOCRoman", "AOCPacific", "AOCAsian" };
	int i;

	for (i = 0; i < (int)(sizeof orden / sizeof orden[0]); i++)
		if (!strcasecmp(nombre, orden[i]))
			break;
	return i;
}

static int por_orden(const void *a, const void *b)
{
	const una_campana *x = (const una_campana *)a, *y = (const una_campana *)b;

	return x->orden != y->orden ? x->orden - y->orden : strcmp(x->nombre, y->nombre);
}

/* La ultima parte de una ruta, detras del prefijo del idioma ("een1ve1s_"): con otro idioma del
 * juego, el progreso vale igual si el escenario se llama igual. */
static const char *base_de(const char *ruta)
{
	const char *b = strrchr(ruta, '/'), *raya;

	b = b ? b + 1 : ruta;
	raya = strchr(b, '_');
	return !strncasecmp(b, "een", 3) && raya ? raya + 1 : b;
}

static void anade_campana(play_menu *mn, struct play_misiones *p, const char *archivo)
{
	ee_campana c;
	una_campana *u;
	int i, k;

	if (ee_campana_abre(archivo, &c) != 0)
		return;
	p->v = (una_campana *)ee_realloc(p->v, (size_t)(p->n + 1) * sizeof *p->v);
	u = &p->v[p->n];
	memset(u, 0, sizeof *u);
	u->mision = (una_mision *)ee_calloc((size_t)c.n_misiones, sizeof *u->mision);
	for (i = 0; i < c.n_misiones; i++) {
		una_mision *m = &u->mision[u->n];

		for (k = 0; k < mn->n_mapas; k++)
			if (!strcmp(mn->mapas[k].archivo, archivo) && mn->mapas[k].ruta &&
				!strcmp(mn->mapas[k].ruta, c.misiones[i].ruta))
				break;
		if (k == mn->n_mapas)
			continue;
		m->mapa = k;
		m->superada = -1;
		menu_a_latin1(c.misiones[i].titulo, m->titulo, sizeof m->titulo);
		u->n++;
	}
	if (u->n) {
		u->archivo = ee_strdup(archivo);
		u->nombre = ee_strdup(c.nombre);
		u->orden = orden_de(c.nombre);
		p->n++;
	} else {
		free(u->mision);
	}
	ee_campana_libera(&c);
}

static FILE *abre_progreso(const play_menu *mn, const char *modo)
{
	char ruta[EE_GUARDADO_RUTA + 32];

	if (!mn->partidas[0] || (size_t)snprintf(ruta, sizeof ruta, "%s/%s", mn->partidas, FICHERO) >=
		sizeof ruta)
		return NULL;
	return fopen(ruta, modo);
}

/* "2 EETheGreeks la guerra de troya.scn" */
static void lee_progreso(play_menu *mn)
{
	struct play_misiones *p = mn->misiones;
	FILE *f = abre_progreso(mn, "rb");
	char linea[512], *campana, *escenario;
	int i, k;

	for (i = 0; i < p->n; i++)
		for (k = 0; k < p->v[i].n; k++)
			p->v[i].mision[k].superada = -1;
	while (f && fgets(linea, sizeof linea, f)) {
		int dificultad = linea[0] - '0';

		linea[strcspn(linea, "\r\n")] = '\0';
		campana = linea + 2;
		if (dificultad < 0 || dificultad >= MISIONES_DIFICULTADES || linea[1] != ' ' ||
			(escenario = strchr(campana, ' ')) == NULL)
			continue;
		*escenario++ = '\0';
		for (i = 0; i < p->n; i++)
			for (k = 0; k < p->v[i].n && !strcasecmp(p->v[i].nombre, campana); k++) {
				una_mision *m = &p->v[i].mision[k];

				if (!strcasecmp(base_de(mn->mapas[m->mapa].ruta), escenario) &&
					dificultad > m->superada)
					m->superada = dificultad;
			}
	}
	if (f)
		fclose(f);
}

int misiones_abre(play_menu *mn)
{
	struct play_misiones *p = mn->misiones;
	int i, k;

	if (!p) {
		p = mn->misiones = (struct play_misiones *)ee_calloc(1, sizeof *p);
		for (i = 0; i < mn->n_mapas; i++) {
			if (!mn->mapas[i].ruta)
				continue;
			for (k = 0; k < i && strcmp(mn->mapas[k].archivo, mn->mapas[i].archivo); k++)
				;
			if (k == i)
				anade_campana(mn, p, mn->mapas[i].archivo);
		}
		if (p->n)
			qsort(p->v, (size_t)p->n, sizeof *p->v, por_orden);
	}
	lee_progreso(mn);
	return p->n;
}

static void olvida_textos(struct play_misiones *p)
{
	free(p->texto[0]);
	free(p->texto[1]);
	p->texto[0] = p->texto[1] = NULL;
	p->voz[0] = '\0';
	p->salta = p->alto_texto = p->alto_visto = 0;
}

void misiones_cierra(play_menu *mn)
{
	struct play_misiones *p = mn->misiones;
	int i;

	if (!p)
		return;
	misiones_calla(mn);
	olvida_textos(p);
	for (i = 0; i < p->n; i++) {
		free(p->v[i].archivo);
		free(p->v[i].nombre);
		free(p->v[i].mision);
	}
	free(p->v);
	free(p);
	mn->misiones = NULL;
}

/* ------------------------------------------------------------ consultas */

static const una_campana *la_campana(const play_menu *mn, int campana)
{
	return mn->misiones && campana >= 0 && campana < mn->misiones->n ? &mn->misiones->v[campana] :
		NULL;
}

static una_mision *la_mision(const play_menu *mn, int campana, int mision)
{
	const una_campana *c = la_campana(mn, campana);

	return c && mision >= 0 && mision < c->n ? &c->mision[mision] : NULL;
}

int misiones_campanas(const play_menu *mn)
{
	return mn->misiones ? mn->misiones->n : 0;
}

const char *misiones_nombre_campana(const play_menu *mn, int campana)
{
	const una_mision *m = la_mision(mn, campana, 0);

	return m ? mn->mapas[m->mapa].grupo : "";
}

int misiones_cuantas(const play_menu *mn, int campana)
{
	const una_campana *c = la_campana(mn, campana);

	return c ? c->n : 0;
}

int misiones_superadas(const play_menu *mn, int campana)
{
	const una_campana *c = la_campana(mn, campana);
	int i, n = 0;

	for (i = 0; c && i < c->n; i++)
		n += c->mision[i].superada >= 0;
	return n;
}

const char *misiones_titulo(const play_menu *mn, int campana, int mision)
{
	const una_mision *m = la_mision(mn, campana, mision);

	return m ? m->titulo : "";
}

int misiones_superada(const play_menu *mn, int campana, int mision)
{
	const una_mision *m = la_mision(mn, campana, mision);

	return m ? m->superada : -1;
}

const char *misiones_dificultad(int dificultad)
{
	static const char *const nombre[MISIONES_DIFICULTADES] = { "F\xe1" "cil", "Media", "Dif\xed" "cil" };

	return nombre[dificultad < 0 || dificultad >= MISIONES_DIFICULTADES ? 1 : dificultad];
}

/* ------------------------------------------------------------- eleccion */

void misiones_elige(play_menu *mn, int campana, int mision)
{
	const una_campana *c = la_campana(mn, campana);

	if (!c)
		return;
	mision = mision < 0 ? 0 : mision >= c->n ? c->n - 1 : mision;
	mn->eleccion.campana = campana;
	mn->eleccion.mision = mision;
	if (mn->eleccion.aleatorio) {
		mn->eleccion.aleatorio = 0;
		mn->previa_estado = 0;
	}
	menu_elige_mapa(mn, c->mision[mision].mapa);
}

void misiones_elige_campana(play_menu *mn, int campana)
{
	const una_campana *c = la_campana(mn, campana);
	int i;

	for (i = 0; c && i < c->n && c->mision[i].superada >= 0; i++)
		;
	misiones_elige(mn, campana, c && i < c->n ? i : 0);
}

int misiones_busca(const play_menu *mn, int mapa, int *campana, int *mision)
{
	int i, k;

	for (i = 0; mn->misiones && i < mn->misiones->n; i++)
		for (k = 0; k < mn->misiones->v[i].n; k++)
			if (mn->misiones->v[i].mision[k].mapa == mapa) {
				*campana = i;
				*mision = k;
				return 0;
			}
	return -1;
}

int misiones_hay_siguiente(const play_menu *mn)
{
	return la_mision(mn, mn->eleccion.campana, mn->eleccion.mision + 1) != NULL;
}

int misiones_siguiente(play_menu *mn)
{
	if (!misiones_hay_siguiente(mn))
		return -1;
	misiones_elige(mn, mn->eleccion.campana, mn->eleccion.mision + 1);
	return 0;
}

void misiones_apunta(play_menu *mn)
{
	const una_campana *c = la_campana(mn, mn->eleccion.campana);
	una_mision *m = la_mision(mn, mn->eleccion.campana, mn->eleccion.mision);
	FILE *f;

	if (!m || m->superada >= mn->eleccion.dificultad)
		return;
	m->superada = mn->eleccion.dificultad;
	f = abre_progreso(mn, "ab");
	if (!f || fprintf(f, "%d %s %s\n", m->superada, c->nombre,
		base_de(mn->mapas[m->mapa].ruta)) < 0)
		ee_warn("no se ha podido apuntar la mision superada");
	if (f)
		fclose(f);
}

/* --------------------------------------------------------- presentacion */

int misiones_presenta(play_menu *mn, int con_voz)
{
	struct play_misiones *p = mn->misiones;
	static const int cual[2] = { EE_GX_HISTORIA, EE_GX_INSTRUCCIONES };
	char error[256];
	ee_guion g;
	int i;

	misiones_calla(mn);
	olvida_textos(p);
	menu_lee_previa(mn);
	if (mn->previa_estado != 1 || ee_guion_de_escenario(&mn->previa, &g, error, sizeof error) != 1)
		return -1;
	for (i = 0; i < 2; i++)
		if (g.textos[cual[i]] && strcmp(g.textos[cual[i]], "<NONE>"))
			p->texto[i] = ee_strdup(g.textos[cual[i]]);
	if (g.textos[EE_GX_SONIDO] && strcmp(g.textos[EE_GX_SONIDO], "<NONE>"))
		snprintf(p->voz, sizeof p->voz, "%s", g.textos[EE_GX_SONIDO]);
	ee_guion_libera(&g);
	if (con_voz)
		misiones_voz(mn);
	return 0;
}

void misiones_calla(play_menu *mn)
{
	if (mn->misiones && mn->misiones->suena > 0.0f) {
		sonido_voz(NULL, CAMPANA_VOZ);
		mn->misiones->suena = 0.0f;
	}
}

void misiones_voz(play_menu *mn)
{
	struct play_misiones *p = mn->misiones;
	const una_campana *c = la_campana(mn, mn->eleccion.campana);
	ee_ssa archivo;

	if (misiones_suena(mn)) {
		misiones_calla(mn);
		return;
	}
	if (!c || !p->voz[0] || ee_ssa_open(&archivo, c->archivo) != 0)
		return;
	(void)campana_suena(&archivo, NULL, p->voz, CAMPANA_VOZ, &p->suena);
	ee_ssa_close(&archivo);
}

int misiones_hay_voz(const play_menu *mn)
{
	return mn->misiones && mn->misiones->voz[0];
}

int misiones_suena(const play_menu *mn)
{
	return mn->misiones && mn->misiones->suena > 0.0f;
}

void misiones_avanza(play_menu *mn, float dt)
{
	if (misiones_suena(mn) && (mn->misiones->suena -= dt) < 0.0f)
		mn->misiones->suena = 0.0f;
}

void misiones_pinta(const play_menu *mn, ee_framebuffer *fb, const hud_zona *z, int alto)
{
	static const char *const titulo[2] = { "Historia", "Instrucciones" };
	struct play_misiones *p = mn->misiones;
	int i, vez, y, paso = alto * 2;

	/* primero se mide: asi no se puede pasar del final */
	for (vez = 0; vez < 2; vez++) {
		for (i = 0, y = vez ? -p->salta : 0; i < 2; i++) {
			hud_zona parte = *z;
			int salta = 0;

			if (!p->texto[i])
				continue;
			if (vez && y >= 0 && y + alto <= z->h)
				(void)hud_texto(fb, z->x, z->y + y, alto, 1, HUD_ACENTO, titulo[i]);
			y += paso;
			if (y < 0)
				salta = -y;
			else
				parte.y += y;
			parte.h = z->y + z->h - parte.y;
			y += campana_parrafo(vez && parte.h > 0 ? fb : NULL, &parte, alto, HUD_TEXTO, p->texto[i],
				salta) + paso;
		}
		if (vez)
			break;
		p->alto_texto = y - paso;
		p->alto_visto = z->h;
		if (p->salta > p->alto_texto - z->h)
			p->salta = p->alto_texto - z->h;
		if (p->salta < 0)
			p->salta = 0;
	}
	if (!p->texto[0] && !p->texto[1])
		(void)hud_texto(fb, z->x, z->y, alto, 0, HUD_SUAVE, "Esta misi\xf3n no trae presentaci\xf3n.");
	if (p->alto_texto > z->h && z->h > 0) { /* por donde va */
		int h = z->h * z->h / p->alto_texto, ancho = alto / 3 > 3 ? alto / 3 : 3;

		hud_redondo(fb, z->x + z->w + ancho, z->y, ancho, z->h, ancho / 2, HUD_RELLENO, 160);
		hud_redondo(fb, z->x + z->w + ancho, z->y + (int)((long)(z->h - h) * p->salta /
			(p->alto_texto - z->h)), ancho, h, ancho / 2, HUD_TENUE, 255);
	}
}

void misiones_pasa(play_menu *mn, int pixeles)
{
	struct play_misiones *p = mn->misiones;
	int tope;

	if (!p)
		return;
	tope = p->alto_texto > p->alto_visto ? p->alto_texto - p->alto_visto : 0;
	p->salta += pixeles;
	p->salta = p->salta < 0 ? 0 : p->salta > tope ? tope : p->salta;
}
