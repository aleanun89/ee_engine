/* SPDX-License-Identifier: GPL-3.0-only */
/* Musica de fondo de ee-play; ver ee-play-musica.h.
 *
 * Hay dos platos, para que un tema entre mientras otro se va. Un plato es siempre de uno
 * solo, segun su `estado`, y asi no hace falta cerrojo: el que manda (el hilo principal) lo
 * coge libre y pide un tema; el hilo del audio lo abre y va llenando su cola; el
 * mezclador la vacia y, al acabar o apagarse, lo devuelve; el hilo lo cierra. */
#define _POSIX_C_SOURCE 200809L
#include "ee-play-musica.h"
#include "ee/ee.h"
#include "ee/mp3.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define PLATOS 2
#define COLA 131072 /* cuadros, potencia de dos: tres segundos a 44100 */
#define DE_UNA (4 * EE_MP3_CUADROS) /* lo que se decodifica sin mirar otra cosa */
#define RUTA_MAX 1024
#define TEMAS_MAX 512

/* Segundos de cada cosa. */
#define ENTRA_SUAVE 0.3f  /* tras un silencio */
#define ENTRA_CRUCE 2.0f  /* mientras otro se va */
#define SALE 2.5f
#define SILENCIO_MIN 3.0f /* entre dos temas, y hasta el doble y pico */
#define SILENCIO_MAS 4.0f
/* Con estos segundos seguidos por debajo de esta muestra se da por acabado un tema. */
#define COLA_MUDA 5
#define MUDO 16
/* Combate: con cuanta pelea empieza, lo que se olvida por segundo, lo que tiene que durar
 * la calma para dejarlo, lo menos que dura y lo menos que pasa hasta el siguiente. */
#define PELEA_EMPIEZA 8.0f
#define PELEA_TOPE 16.0f
#define PELEA_OLVIDA 1.0f
#define CALMA_ANTES 20.0f
#define COMBATE_MIN 40.0f
#define COMBATE_OTRO 20.0f

enum { LIBRE = 0, PIDE, SUENA, SUELTA };

typedef struct {
	int estado;  /* atomico: de quien es el plato */
	char ruta[RUTA_MAX];
	float entra; /* segundos; lo pone quien pide */
	int sale;    /* atomico: 1, que se vaya apagando */
	/* del hilo */
	FILE *f;
	ee_mp3 *mp3;
	int16_t trama[2 * EE_MP3_CUADROS];
	int n_trama, i_trama;
	uint32_t frecuencia, fase;
	int16_t antes[2]; /* cuadro anterior, para cambiar la frecuencia */
	unsigned callado; /* cuadros seguidos sin sonido */
	int rota;         /* no se ha podido sacar nada */
	/* la cola: `escrito` es del hilo y `leido`, del mezclador; los dos, atomicos */
	int16_t *cola;
	unsigned escrito, leido;
	int fin;          /* atomico: no hay mas que lo que queda en la cola */
	/* del mezclador */
	float ganancia;
} plato;

typedef struct {
	char *ruta;
	int lista;
	int mala; /* no se deja leer */
	int oido; /* ya ha sonado en esta vuelta */
} tema;

static struct {
	char carpeta[RUTA_MAX];
	int abierta, mirada;
	uint32_t frecuencia;
	plato plato[PLATOS];
	tema temas[TEMAS_MAX];
	int n_temas;
	int ultimo;
	uint32_t azar;
	/* lo que suena */
	int lista, actual, tema_actual;
	float espera;
	/* combate */
	int combate;
	float pelea, sin_pelea, dura;
} mu = { .actual = -1, .lista = -1, .ultimo = -1 };

#define LEE(x) __atomic_load_n(&(x), __ATOMIC_ACQUIRE)
#define PON(x, v) __atomic_store_n(&(x), (v), __ATOMIC_RELEASE)

/* -------------------------------------------------- el hilo del audio */

static size_t lee_fichero(void *datos, void *destino, size_t n)
{
	return fread(destino, 1, n, (FILE *)datos);
}

static void cierra_plato(plato *p)
{
	if (p->mp3)
		ee_mp3_cierra(p->mp3);
	if (p->f)
		fclose(p->f);
	p->mp3 = NULL;
	p->f = NULL;
}

/* Siguiente cuadro del tema a su frecuencia. 0 si se ha acabado. */
static int cuadro(plato *p, int16_t c[2])
{
	if (p->i_trama >= p->n_trama) {
		p->n_trama = ee_mp3_lee(p->mp3, p->trama, &p->frecuencia);
		p->i_trama = 0;
		if (p->n_trama <= 0)
			return 0;
	}
	c[0] = p->trama[2 * p->i_trama];
	c[1] = p->trama[2 * p->i_trama + 1];
	p->i_trama++;
	/* muchos temas traen medio minuto callado al final */
	p->callado = abs(c[0]) <= MUDO && abs(c[1]) <= MUDO ? p->callado + 1 : 0;
	return p->callado < p->frecuencia * COLA_MUDA;
}

/* Llena la cola del plato hasta `tope` cuadros. */
static void llena(plato *p, unsigned tope)
{
	unsigned escrito = p->escrito, hay = escrito - LEE(p->leido);

	while (hay < tope && !p->fin) {
		int16_t *destino = p->cola + 2 * (escrito & (COLA - 1)), c[2];

		if (p->i_trama >= p->n_trama || p->frecuencia == mu.frecuencia) {
			if (!cuadro(p, c)) {
				PON(p->fin, 1);
				break;
			}
			if (p->frecuencia == mu.frecuencia) {
				destino[0] = c[0];
				destino[1] = c[1];
				escrito++;
				hay++;
				continue;
			}
			p->i_trama--;
		}
		/* otra frecuencia: en linea recta entre dos cuadros */
		c[0] = p->trama[2 * p->i_trama];
		c[1] = p->trama[2 * p->i_trama + 1];
		if (p->fase >= mu.frecuencia) {
			p->fase -= mu.frecuencia;
			p->antes[0] = c[0];
			p->antes[1] = c[1];
			p->i_trama++;
			continue;
		}
		destino[0] = (int16_t)(p->antes[0] + (int)((int64_t)(c[0] - p->antes[0]) * p->fase /
			mu.frecuencia));
		destino[1] = (int16_t)(p->antes[1] + (int)((int64_t)(c[1] - p->antes[1]) * p->fase /
			mu.frecuencia));
		p->fase += p->frecuencia;
		escrito++;
		hay++;
	}
	PON(p->escrito, escrito);
}

/* 1 si ha quedado sitio en su cola. */
static int atiende(plato *p)
{
	unsigned hay;

	switch (LEE(p->estado)) {
	case PIDE:
		p->n_trama = p->i_trama = 0;
		p->fase = 0;
		p->callado = 0;
		p->antes[0] = p->antes[1] = 0;
		p->escrito = p->leido = 0;
		p->fin = 0;
		p->ganancia = 0.0f;
		p->f = fopen(p->ruta, "rb");
		if (p->f)
			p->mp3 = ee_mp3_abre(lee_fichero, p->f);
		if (p->mp3)
			llena(p, COLA / 4);
		p->rota = !p->escrito;
		if (p->rota)
			cierra_plato(p);
		PON(p->estado, p->rota ? LIBRE : SUENA);
		break;
	case SUENA:
		/* de a poco: entre un trozo y otro se lanzan los efectos */
		hay = p->escrito - LEE(p->leido);
		if (hay + DE_UNA >= COLA - EE_MP3_CUADROS) {
			llena(p, COLA - EE_MP3_CUADROS);
			break;
		}
		llena(p, hay + DE_UNA);
		return !p->fin;
	case SUELTA:
		cierra_plato(p);
		PON(p->estado, LIBRE);
		break;
	default:
		break;
	}
	return 0;
}

int musica_rellena(void)
{
	int k, queda = 0;

	for (k = 0; mu.abierta && k < PLATOS; k++)
		queda |= atiende(&mu.plato[k]);
	return queda;
}

/* --------------------------------------------------------- el mezclador */

static void suma(void *datos, float *bloque, int cuadros)
{
	int k, i;

	(void)datos;
	for (k = 0; k < PLATOS; k++) {
		plato *p = &mu.plato[k];
		unsigned leido, hay;
		int fin, sale;
		float paso;

		if (LEE(p->estado) != SUENA)
			continue;
		fin = LEE(p->fin); /* antes que `escrito`: si acaba, ya esta todo */
		hay = LEE(p->escrito) - p->leido;
		leido = p->leido;
		sale = LEE(p->sale);
		paso = sale ? -1.0f / (SALE * (float)mu.frecuencia) :
			1.0f / (p->entra * (float)mu.frecuencia);
		for (i = 0; i < cuadros && hay; i++, hay--, leido++) {
			const int16_t *c = p->cola + 2 * (leido & (COLA - 1));

			p->ganancia += paso;
			if (p->ganancia > 1.0f)
				p->ganancia = 1.0f;
			if (p->ganancia <= 0.0f)
				break;
			bloque[2 * i] += (float)c[0] * p->ganancia;
			bloque[2 * i + 1] += (float)c[1] * p->ganancia;
		}
		PON(p->leido, leido);
		/* si el hilo no ha llegado a tiempo, hay un hueco, pero el tema sigue */
		if ((sale && p->ganancia <= 0.0f) || (fin && !hay))
			PON(p->estado, SUELTA);
	}
}

/* ----------------------------------------------------- la lista de temas */

void musica_carpeta(const char *carpeta)
{
	snprintf(mu.carpeta, sizeof mu.carpeta, "%s", carpeta);
}

void musica_busca(const char *carpeta_juego)
{
	DIR *d;
	struct dirent *e;

	if (mu.carpeta[0] || !(d = opendir(carpeta_juego)))
		return;
	while ((e = readdir(d)) != NULL)
		if (!strcasecmp(e->d_name, "Musica")) {
			if ((size_t)snprintf(mu.carpeta, sizeof mu.carpeta, "%s/%s", carpeta_juego,
				e->d_name) >= sizeof mu.carpeta)
				mu.carpeta[0] = '\0';
			break;
		}
	closedir(d);
}

/* Cuando toca un tema, por su nombre sin numero ni "(alternative)". */
static int lista_de(const char *fichero)
{
	static const struct {
		const char *nombre;
		int lista;
	} conocidos[] = {
		{ "main theme", MUSICA_MENU },
		{ "battle", MUSICA_COMBATE }, { "siege", MUSICA_COMBATE },
		{ "emnity", MUSICA_COMBATE }, { "enmity", MUSICA_COMBATE },
		{ "guillotine", MUSICA_COMBATE },
		{ "honor", MUSICA_VICTORIA }, { "the fallen", MUSICA_DERROTA }
	};
	char nombre[128];
	size_t n = 0, k;
	char *fin;

	while (isdigit((unsigned char)*fichero) || *fichero == ' ' || *fichero == '.' ||
		*fichero == '-' || *fichero == '_')
		fichero++;
	for (; *fichero && n + 1 < sizeof nombre; fichero++)
		nombre[n++] = *fichero == '_' ? ' ' : (char)tolower((unsigned char)*fichero);
	nombre[n] = '\0';
	fin = strrchr(nombre, '.');
	if (fin)
		*fin = '\0';
	fin = strstr(nombre, " (alternative)");
	if (fin)
		*fin = '\0';
	for (k = 0; k < sizeof conocidos / sizeof *conocidos; k++)
		if (!strcmp(nombre, conocidos[k].nombre))
			return conocidos[k].lista;
	return MUSICA_CALMA;
}

static int compara(const void *a, const void *b)
{
	return strcmp(((const tema *)a)->ruta, ((const tema *)b)->ruta);
}

static void lee_carpeta(void)
{
	DIR *d = mu.carpeta[0] ? opendir(mu.carpeta) : NULL;
	struct dirent *e;

	if (!d) {
		if (mu.carpeta[0])
			ee_warn("no se puede abrir la carpeta de musica '%s'", mu.carpeta);
		return;
	}
	while ((e = readdir(d)) != NULL && mu.n_temas < TEMAS_MAX) {
		size_t n = strlen(e->d_name);
		char ruta[RUTA_MAX];

		if (e->d_name[0] == '.' || n < 5 || strcasecmp(e->d_name + n - 4, ".mp3") ||
			(size_t)snprintf(ruta, sizeof ruta, "%s/%s", mu.carpeta, e->d_name) >= sizeof ruta)
			continue;
		mu.temas[mu.n_temas].ruta = ee_strdup(ruta);
		mu.temas[mu.n_temas].lista = lista_de(e->d_name);
		mu.temas[mu.n_temas++].mala = 0;
	}
	closedir(d);
	/* readdir los da en cualquier orden */
	if (mu.n_temas)
		qsort(mu.temas, (size_t)mu.n_temas, sizeof *mu.temas, compara);
}

/* Honor y The Fallen tambien suenan durante la partida. */
static int es_de(const tema *t, int lista)
{
	return !t->mala && (t->lista == lista || (lista == MUSICA_CALMA &&
		(t->lista == MUSICA_VICTORIA || t->lista == MUSICA_DERROTA)));
}

static int hay_de(int lista)
{
	int i, n = 0;

	for (i = 0; i < mu.n_temas; i++)
		n += es_de(&mu.temas[i], lista);
	return n;
}

static uint32_t tira(uint32_t n)
{
	mu.azar ^= mu.azar << 13;
	mu.azar ^= mu.azar >> 17;
	mu.azar ^= mu.azar << 5;
	return mu.azar % n;
}

/* Uno al azar de los de la lista que aun no han sonado; cuando ya han sonado todos, vuelta a
 * empezar, sin repetir el ultimo. Lo ya oido se recuerda aunque por medio haya otra lista. */
static int siguiente(int lista)
{
	int vuelta, i, n;

	for (vuelta = 0; vuelta < 3; vuelta++) {
		n = 0;
		for (i = 0; i < mu.n_temas; i++)
			n += es_de(&mu.temas[i], lista) && !mu.temas[i].oido &&
				(i != mu.ultimo || vuelta == 2);
		if (n) {
			n = (int)tira((uint32_t)n);
			for (i = 0; i < mu.n_temas; i++)
				if (es_de(&mu.temas[i], lista) && !mu.temas[i].oido &&
					(i != mu.ultimo || vuelta == 2) && n-- == 0) {
					mu.temas[i].oido = 1;
					return i;
				}
		}
		for (i = 0; i < mu.n_temas; i++)
			if (es_de(&mu.temas[i], lista))
				mu.temas[i].oido = 0;
	}
	return -1;
}

/* ------------------------------------------------------- abrir y cerrar */

void musica_abre(ee_mezclador *mezcla, unsigned semilla)
{
	int k;

	if (mu.abierta || mu.mirada)
		return;
	mu.mirada = 1;
	lee_carpeta();
	if (!mu.n_temas)
		return;
	mu.frecuencia = mezcla->frecuencia;
	mu.azar = semilla * 2654435761u | 1u;
	for (k = 0; k < PLATOS; k++) {
		memset(&mu.plato[k], 0, sizeof mu.plato[k]);
		mu.plato[k].cola = (int16_t *)ee_malloc((size_t)COLA * 2 * sizeof(int16_t));
	}
	mu.abierta = 1;
	mu.actual = mu.lista = mu.ultimo = -1;
	musica_olvida_pelea();
	mezcla->musica = suma;
}

void musica_cierra(void)
{
	int k;

	for (k = 0; k < PLATOS; k++) {
		cierra_plato(&mu.plato[k]);
		free(mu.plato[k].cola);
		mu.plato[k].cola = NULL;
		mu.plato[k].estado = LIBRE;
	}
	while (mu.n_temas > 0)
		free(mu.temas[--mu.n_temas].ruta);
	mu.abierta = 0;
}

int musica_hay(void)
{
	return mu.abierta;
}

/* ------------------------------------------------------------ que suena */

void musica_pelea(float cuanta)
{
	mu.pelea += cuanta;
	if (mu.pelea > PELEA_TOPE)
		mu.pelea = PELEA_TOPE;
	mu.sin_pelea = 0.0f;
}

void musica_olvida_pelea(void)
{
	mu.combate = 0;
	mu.pelea = mu.sin_pelea = 0.0f;
	mu.dura = COMBATE_OTRO;
}

/* Entra con bastante pelea seguida y sale tras un rato de calma; `dura` es lo que lleva
 * igual, para que no vaya y venga. */
static void vigila_pelea(float segundos)
{
	mu.dura += segundos;
	mu.sin_pelea += segundos;
	mu.pelea = mu.pelea > PELEA_OLVIDA * segundos ? mu.pelea - PELEA_OLVIDA * segundos : 0.0f;
	if (mu.combate ? mu.sin_pelea >= CALMA_ANTES && mu.dura >= COMBATE_MIN :
		mu.pelea >= PELEA_EMPIEZA && mu.dura >= COMBATE_OTRO) {
		mu.combate = !mu.combate;
		mu.dura = 0.0f;
	}
}

static void empieza(int cual)
{
	int k;

	for (k = 0; k < PLATOS && LEE(mu.plato[k].estado) != LIBRE; k++)
		;
	if (k == PLATOS)
		return; /* aun se estan yendo dos: en el siguiente paso */
	mu.tema_actual = siguiente(cual);
	if (mu.tema_actual < 0)
		return;
	mu.ultimo = mu.tema_actual;
	mu.actual = k;
	snprintf(mu.plato[k].ruta, RUTA_MAX, "%s", mu.temas[mu.tema_actual].ruta);
	/* si el otro plato aun suena, se cruzan */
	mu.plato[k].entra = LEE(mu.plato[1 - k].estado) == LIBRE ? ENTRA_SUAVE : ENTRA_CRUCE;
	mu.plato[k].sale = 0;
	mu.plato[k].rota = 0;
	PON(mu.plato[k].estado, PIDE);
}

void musica_avanza(int escena, float segundos)
{
	int quiere = escena, estado;

	if (!mu.abierta)
		return;
	if (escena == MUSICA_CALMA) {
		vigila_pelea(segundos);
		if (mu.combate)
			quiere = MUSICA_COMBATE;
	} else {
		musica_olvida_pelea();
	}
	/* sin temas para ese momento valen los de siempre */
	if (!hay_de(quiere))
		quiere = MUSICA_CALMA;
	if (mu.actual >= 0) {
		plato *p = &mu.plato[mu.actual];

		estado = LEE(p->estado);
		if (estado == LIBRE || estado == SUELTA) {
			mu.espera = SILENCIO_MIN + SILENCIO_MAS * 0.001f * (float)tira(1000);
			if (estado == LIBRE && p->rota) {
				ee_warn("'%s' no es un MP3 que se sepa leer", p->ruta);
				mu.temas[mu.tema_actual].mala = 1;
				mu.espera = 0.0f;
			}
			mu.actual = -1;
		}
	}
	if (quiere != mu.lista) {
		if (mu.actual >= 0)
			PON(mu.plato[mu.actual].sale, 1);
		mu.actual = -1;
		mu.lista = quiere;
		mu.espera = 0.0f;
	}
	if (mu.actual < 0) {
		mu.espera -= segundos;
		if (mu.espera <= 0.0f)
			empieza(quiere);
	}
}
