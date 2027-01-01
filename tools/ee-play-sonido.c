/* SPDX-License-Identifier: GPL-3.0-only */
/* Sonido de ee-play; ver ee-play-sonido.h. La mezcla es de src/mezclador.c y las tablas, de
 * src/sonidos.c: aqui esta la salida de audio, cuando suena cada cosa y cuanto se oye.
 *
 * El hilo del juego solo decide que suena y lo encarga en una cola, sin esperar a nadie. El
 * del audio lee los .wav la primera vez que hacen falta, decodifica la musica y lanza las
 * voces; el dispositivo, en el suyo, mezcla. Con --sonido-wav lo hace todo el del juego. */
#include "ee-play-sonido.h"
#include "ee-play-efectos.h"
#include "ee-play-musica.h"
#include "ee-play-nuclear.h"
#include "ee/ee.h"
#include "ee/hilos.h"
#include "ee/mezclador.h"
#include "ee/sonidos.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(__has_include) && !defined(EE_NO_SDL)
# if __has_include(<SDL2/SDL.h>)
#  define EE_HAVE_SDL 1
# endif
#endif
#ifdef EE_HAVE_SDL
# include <SDL2/SDL.h>
#endif

#define FRECUENCIA 44100
/* Filas de dbsounds.dat que no cita ninguna tabla: las usaba el programa. */
#define FILA_CLIC 519   /* "Button 1" */
#define FILA_RAYO 374      /* "Lightning" */
#define FILA_BOLA 371      /* "Volcano shoot" */
#define FILA_CONVERTIDO 483 /* convert2-8.wav */
#define FONDO_CALAMIDAD 4.0f /* cada cuantos segundos se repite el ruido de una */
#define FILA_EPOCA 439  /* "Trumpets" */
#define FILA_ALARMA 397 /* "Under Attack" */

#define CANAL_VOZ 1        /* las unidades responden de una en una */
#define CANAL_GUION 2      /* y el siguiente: lo que hace sonar el guion de una mision */
#define PRIORIDAD_GUION 30
#define VOCES_GUION 6      /* las que suenan y las que se estan apagando */
#define PRIORIDAD_AVISO 20 /* por encima de cualquier categoria de los datos */
#define PRIORIDAD_VOZ 10
#define PENDIENTES 256     /* impactos de lo que aun va por el aire */
#define ENCARGOS 256u      /* los que caben en la cola del hilo; potencia de dos */
#define TARDE_MS 400u      /* un efecto del mapa que espero mas que esto ya no pega */
#define VUELO 3.0f         /* celdas por segundo por unidad de velocidad: ee-play-efectos.c */

/* Lo que se ha visto de cada entidad. */
typedef struct {
	uint32_t tipo;
	int equipo;
	unsigned char vivo, obra, escondido, poblando, elegido;
	signed char accion;
	float x, y;
	float desde;    /* cuando empezo esta accion; en una torre, su siguiente disparo */
	float periodo;
	/* Lo que cambia al darle una orden */
	int estado, objetivo, fuente, sitio, modo, reunion, comercio;
	uint32_t trae;
	float meta_x, meta_y, reunion_x, reunion_y;
} so_visto;

typedef struct {
	float cuando, x, y;
	int32_t fila; /* 0: hueco libre */
	int equipo;
} so_pendiente;

/* Lo que se encarga al hilo del audio. */
typedef struct {
	int32_t fila;
	int grupo, canal, prioridad;
	float volumen, lado;
	unsigned hora; /* ms */
} so_encargo;

/* Que ha sonado, para la prueba. */
enum {
	SO_ATAQUE, SO_IMPACTO, SO_MUERTE, SO_TRABAJO, SO_SELECCION, SO_ORDEN, SO_LISTA, SO_OBRA,
	SO_EPOCA, SO_ALARMA, SO_CALAMIDAD, SO_CLIC, SO_CLASES
};

static struct {
	int desactivado, sin_dispositivo, silencio;
	int volumen[SONIDO_VOLUMENES];  /* 0 a 10 */
	int cambiado;    /* 1: hay volumenes que guardar */
	float narracion; /* segundos que le quedan a la voz del guion */
	float apagada;   /* de 0 a 1: cuanto se ha quitado la musica del menu para oirla */
	unsigned golpes; /* los propios que ya cuentan para la musica */
	int abierto;     /* 1: hay adonde mandar la mezcla */
	FILE *wav;
	unsigned long wav_cuadros;
	double wav_debe; /* cuadros que faltan por escribir */
	unsigned long cuenta[SO_CLASES];
	ee_mezclador mezcla;
#ifdef EE_HAVE_SDL
	SDL_AudioDeviceID dispositivo;
	/* El hilo del audio. `puesto` lo mueve el del juego y `hecho`, el del audio; los dos,
	 * `salir`, `duerme`, `quiere` y `quiere_va` son atomicos. */
	ee_hilo *hilo;
	SDL_sem *hay;
	int salir, duerme;
	so_encargo cola[ENCARGOS];
	unsigned puesto, hecho;
	float quiere[EE_MEZCLA_GRUPOS]; /* volumenes */
	unsigned quiere_va;             /* sube cada vez que cambian */
#endif
	/* Tablas y muestras del juego abierto. Con hilo, `archivo`, `audio` y `leido` son suyos:
	 * el del juego solo los toca despues de espera_al_hilo() */
	char *ruta[2];
	ee_ssa archivo[2];
	int n_archivos, hay_datos, con_epocas;
	ee_sonidos_db db;
	ee_audio *audio;          /* por fila */
	unsigned char *leido;     /* 1: ya se ha intentado */
	/* Partida */
	so_visto *visto;
	size_t n_visto;
	float ancho, alto; /* del mapa */
	int empezado, alarma_ms;
	float tiempo;
	unsigned epoca, clic_ms, variante;
	unsigned nuevas, sucesos, conversiones; /* los que ya han sonado */
	so_pendiente pendiente[PENDIENTES];
} so = { .volumen = { 8, 10, 5 } };

/* --------------------------------------------------------------- salida */

static void bloquea(void)
{
#ifdef EE_HAVE_SDL
	if (so.dispositivo)
		SDL_LockAudioDevice(so.dispositivo);
#endif
}

static void suelta(void)
{
#ifdef EE_HAVE_SDL
	if (so.dispositivo)
		SDL_UnlockAudioDevice(so.dispositivo);
#endif
}

#ifdef EE_HAVE_SDL
static void SDLCALL sirve(void *datos, Uint8 *salida, int n)
{
	ee_mezclador_mezcla((ee_mezclador *)datos, (int16_t *)(void *)salida, n / 4);
}
#endif

#ifdef EE_HAVE_SDL
/* Solo si duerme: avisar cuesta mas que encargar, y a menudo hay varios seguidos. */
static void despierta(void)
{
	if (__atomic_exchange_n(&so.duerme, 0, __ATOMIC_SEQ_CST))
		SDL_SemPost(so.hay);
}
#endif

static void aplica_volumen(void)
{
	/* al cuadrado: el oido nota mejor los pasos */
	float general = so.silencio ? 0.0f : 0.1f * (float)so.volumen[SONIDO_GENERAL];
	float efectos = 0.1f * (float)so.volumen[SONIDO_EFECTOS];
	float musica = 0.1f * (float)so.volumen[SONIDO_MUSICA] * (1.0f - so.apagada);

	float v[EE_MEZCLA_GRUPOS];
	int k;

	v[EE_MEZCLA_INTERFAZ] = general * general;
	v[EE_MEZCLA_MUNDO] = general * general * efectos * efectos;
	v[EE_MEZCLA_MUSICA] = general * general * musica * musica;
#ifdef EE_HAVE_SDL
	if (so.hilo) {
		for (k = 0; k < EE_MEZCLA_GRUPOS; k++)
			__atomic_store(&so.quiere[k], &v[k], __ATOMIC_RELAXED);
		__atomic_add_fetch(&so.quiere_va, 1u, __ATOMIC_SEQ_CST);
		despierta();
		return;
	}
#endif
	bloquea();
	for (k = 0; k < EE_MEZCLA_GRUPOS; k++)
		ee_mezclador_volumen(&so.mezcla, k, v[k]);
	suelta();
}

/* Vuelve cuando el hilo del audio ha acabado con todo lo encargado. Solo al abrir otro juego o
 * leer otra tabla: durante la partida nadie le espera. */
static void espera_al_hilo(void)
{
#ifdef EE_HAVE_SDL
	while (so.hilo && __atomic_load_n(&so.hecho, __ATOMIC_ACQUIRE) != so.puesto)
		SDL_Delay(1);
#endif
}

static void prepara(void)
{
	ee_mezclador_inicia(&so.mezcla, FRECUENCIA);
	if (!so.wav)
		musica_abre(&so.mezcla, (unsigned)time(NULL));
	aplica_volumen();
	memcpy(so.mezcla.volumen_ahora, so.mezcla.volumen, sizeof so.mezcla.volumen);
	so.visto = (so_visto *)ee_calloc(EE_SK_MAX_ENTITIES, sizeof *so.visto);
	so.empezado = 0;
	so.abierto = 1;
}

void sonido_desactiva(void)
{
	so.desactivado = 1;
}

/* ---------------------------------------------------------------- datos */

static void libera_datos(void)
{
	uint32_t i;
	int k;

	espera_al_hilo();
	bloquea();
	ee_mezclador_calla(&so.mezcla);
	suelta();
	for (i = 0; so.audio && i < so.db.n_sonidos; i++)
		ee_audio_libera(&so.audio[i]);
	free(so.audio);
	free(so.leido);
	so.audio = NULL;
	so.leido = NULL;
	ee_sonidos_libera(&so.db);
	for (k = 0; k < so.n_archivos; k++)
		ee_ssa_close(&so.archivo[k]);
	for (k = 0; k < 2; k++) {
		free(so.ruta[k]);
		so.ruta[k] = NULL;
	}
	so.n_archivos = so.hay_datos = so.con_epocas = 0;
}

static int misma_ruta(const char *a, const char *b)
{
	return a && b ? !strcmp(a, b) : a == b;
}

/* Abre las tablas y los .wav de un juego, si no son los que ya hay. `otra` es el data.ssa
 * con lo que falte en `datos`: la expansion usa los sonidos del juego base. */
static void carga_datos(const char *datos, const char *otra)
{
	const char *ruta[2];
	int k;

	if (!datos || (misma_ruta(datos, so.ruta[0]) && misma_ruta(otra, so.ruta[1])))
		return;
	libera_datos();
	ruta[0] = datos;
	ruta[1] = otra;
	for (k = 0; k < 2; k++)
		so.ruta[k] = ruta[k] ? ee_strdup(ruta[k]) : NULL;
	for (k = 0; k < 2 && ruta[k]; k++) {
		if (ee_ssa_open(&so.archivo[k], ruta[k]) != 0)
			break;
		so.n_archivos++;
	}
	if (!so.n_archivos || ee_sonidos_carga(&so.archivo[0], &so.db) != 0) {
		ee_warn("'%s' no trae las tablas de sonido: se juega en silencio", datos);
		return;
	}
	so.audio = (ee_audio *)ee_calloc(so.db.n_sonidos, sizeof *so.audio);
	so.leido = (unsigned char *)ee_calloc(so.db.n_sonidos, 1);
	so.hay_datos = 1;
}

/* Las voces que cambian al pasar de epoca. */
static void carga_epocas(const play_game *g)
{
	uint32_t evento[EE_ECONOMY_EPOCHS];
	unsigned e, n = 0;

	if (so.con_epocas || !g->has_techtree)
		return;
	so.con_epocas = 1;
	for (e = 0; e < EE_ECONOMY_EPOCHS && e < g->techtree.n_epochs; e++, n++) {
		const ee_tech_node *nodo = ee_techtree_epoch_node(&g->techtree, e);

		evento[e] = nodo ? nodo->event_id : UINT32_MAX;
	}
	espera_al_hilo(); /* lee del mismo archivo */
	(void)ee_sonidos_fecha_cambios(&so.db, &so.archivo[0], evento, n);
}

/* Las muestras de una fila, leidas la primera vez que suenan; NULL si no las hay. */
static const ee_audio *audio_de(int32_t fila)
{
	const ee_sonido *s = ee_sonidos_fila(&so.db, fila);
	int k;

	if (!s)
		return NULL;
	for (k = 0; k < so.n_archivos && !so.leido[fila]; k++) {
		int indice = ee_ssa_find(&so.archivo[k], s->ruta);
		void *datos = NULL;
		size_t tamano = 0;

		if (indice < 0)
			continue;
		if (ee_ssa_read(&so.archivo[k], (uint32_t)indice, &datos, &tamano) == 0 &&
			ee_wav_decodifica(datos, tamano, &so.audio[fila]) != 0)
			ee_warn("'%s' no es un .wav que se sepa leer", s->ruta);
		free(datos);
		break;
	}
	so.leido[fila] = 1;
	return so.audio[fila].muestras ? &so.audio[fila] : NULL;
}

/* Lanza ya lo encargado, leyendo antes el .wav si hace falta. */
static int lanza_ya(const so_encargo *q)
{
	const ee_sonido *s = ee_sonidos_fila(&so.db, q->fila);
	const ee_audio *a = audio_de(q->fila);
	ee_mezcla_pedido p;
	int rc;

	if (!a)
		return 0;
	memset(&p, 0, sizeof p);
	p.muestras = a->muestras;
	p.cuadros = a->cuadros;
	p.frecuencia = a->frecuencia;
	p.canales = a->canales;
	p.clave = q->fila;
	p.copias = s->maximo ? (int)s->maximo : 1;
	p.canal = q->canal;
	p.prioridad = q->prioridad;
	p.grupo = q->grupo;
	p.volumen = 0.01f * (float)(s->volumen < 100 ? s->volumen : 100) * q->volumen;
	p.lado = q->lado;
	bloquea();
	rc = ee_mezclador_suena(&so.mezcla, &p);
	suelta();
	return rc;
}

/* --------------------------------------------------- el hilo del audio */

#ifdef EE_HAVE_SDL
static void bucle(void *datos)
{
	unsigned va = 0, ahora, hecho = 0;
	int k, queda = 0;

	(void)datos;
	while (!__atomic_load_n(&so.salir, __ATOMIC_ACQUIRE)) {
		/* la musica pide un vistazo de vez en cuando aunque no haya encargos */
		if (!queda) {
			__atomic_store_n(&so.duerme, 1, __ATOMIC_SEQ_CST);
			/* lo que se haya encargado justo antes no trae aviso */
			if (hecho == __atomic_load_n(&so.puesto, __ATOMIC_SEQ_CST))
				(void)SDL_SemWaitTimeout(so.hay, 20);
			__atomic_store_n(&so.duerme, 0, __ATOMIC_SEQ_CST);
		}
		ahora = __atomic_load_n(&so.quiere_va, __ATOMIC_ACQUIRE);
		if (ahora != va) {
			va = ahora;
			bloquea();
			for (k = 0; k < EE_MEZCLA_GRUPOS; k++) {
				float v;

				__atomic_load(&so.quiere[k], &v, __ATOMIC_RELAXED);
				ee_mezclador_volumen(&so.mezcla, k, v);
			}
			suelta();
		}
		while (hecho != __atomic_load_n(&so.puesto, __ATOMIC_ACQUIRE)) {
			const so_encargo *q = &so.cola[hecho % ENCARGOS];

			if (q->grupo != EE_MEZCLA_MUNDO || SDL_GetTicks() - q->hora < TARDE_MS)
				(void)lanza_ya(q);
			__atomic_store_n(&so.hecho, ++hecho, __ATOMIC_RELEASE);
		}
		queda = musica_rellena();
	}
}

/* Sin hilo se sigue oyendo todo: lo hace el del juego, como con --sonido-wav. */
static void arranca_hilo(void)
{
	so.salir = so.duerme = 0;
	so.puesto = so.hecho = so.quiere_va = 0;
	so.hay = SDL_CreateSemaphore(0);
	so.hilo = so.hay ? ee_hilo_crea(bucle, NULL) : NULL;
	if (!so.hilo)
		ee_warn("no se pudo crear el hilo del audio");
}

static void para_hilo(void)
{
	if (so.hilo) {
		__atomic_store_n(&so.salir, 1, __ATOMIC_RELEASE);
		SDL_SemPost(so.hay);
		ee_hilo_espera(so.hilo);
	}
	if (so.hay)
		SDL_DestroySemaphore(so.hay);
	so.hilo = NULL;
	so.hay = NULL;
}
#endif

/* ------------------------------------------------------ abrir y cerrar */

/* Donde se guardan los ajustes: junto a `motor` en la carpeta portable, que se conoce por
 * su marca, y si no en la del usuario, como las partidas. */
#ifdef EE_HAVE_SDL
FILE *ajustes_abre(const char *fichero, const char *modo)
{
	char *base = SDL_GetBasePath(), *mia, ruta[1024];
	FILE *f = NULL, *marca = NULL;

	if (base && (size_t)snprintf(ruta, sizeof ruta, "%s.portable-motor-ee", base) < sizeof ruta)
		marca = fopen(ruta, "rb");
	if (marca) {
		fclose(marca);
		if ((size_t)snprintf(ruta, sizeof ruta, "%s../%s", base, fichero) < sizeof ruta)
			f = fopen(ruta, modo);
	}
	SDL_free(base);
	if (f)
		return f;
	mia = SDL_GetPrefPath("", "motor-ee");
	if (mia && (size_t)snprintf(ruta, sizeof ruta, "%s%s", mia, fichero) < sizeof ruta)
		f = fopen(ruta, modo);
	SDL_free(mia);
	return f;
}

static const char *const nombre_ajuste[SONIDO_VOLUMENES] = { "general", "efectos", "musica" };

static void lee_ajustes(void)
{
	FILE *f = ajustes_abre("sonido.txt", "r");
	char linea[64], nombre[16];
	int v, k;

	while (f && fgets(linea, sizeof linea, f))
		for (k = 0; k < SONIDO_VOLUMENES; k++)
			if (sscanf(linea, "%15s %d", nombre, &v) == 2 && !strcmp(nombre, nombre_ajuste[k]) &&
				v >= 0 && v <= 10)
				so.volumen[k] = v;
	if (f)
		fclose(f);
}

static void guarda_ajustes(void)
{
	FILE *f = so.cambiado ? ajustes_abre("sonido.txt", "w") : NULL;
	int k;

	for (k = 0; f && k < SONIDO_VOLUMENES; k++)
		fprintf(f, "%s %d\n", nombre_ajuste[k], so.volumen[k]);
	if (f)
		fclose(f);
	so.cambiado = 0;
}

void sonido_guarda(void)
{
	if (so.dispositivo)
		guarda_ajustes();
}
#endif

void sonido_abre(const char *datos)
{
#ifdef EE_HAVE_SDL
	SDL_AudioSpec quiero, da;

	if (so.abierto || so.desactivado)
		return;
	memset(&quiero, 0, sizeof quiero);
	quiero.freq = FRECUENCIA;
	quiero.format = AUDIO_S16SYS;
	quiero.channels = 2;
	quiero.samples = 1024;
	quiero.callback = sirve;
	quiero.userdata = &so.mezcla;
	/* sin cambios permitidos: si el aparato es otro, convierte SDL */
	if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0 ||
		!(so.dispositivo = SDL_OpenAudioDevice(NULL, 0, &quiero, &da, 0))) {
		fprintf(stderr, "sin sonido: %s\n", SDL_GetError());
		so.sin_dispositivo = 1;
		return;
	}
	so.sin_dispositivo = 0;
	lee_ajustes();
	prepara(); /* el dispositivo empieza en pausa */
	carga_datos(datos, NULL);
	arranca_hilo();
	SDL_PauseAudioDevice(so.dispositivo, 0);
#else
	(void)datos;
#endif
}

static void pon_u32(unsigned char *p, unsigned long v)
{
	int k;

	for (k = 0; k < 4; k++)
		p[k] = (unsigned char)(v >> (8 * k));
}

/* Cabecera de un .wav PCM estereo de 16 bits. */
static void cabecera_wav(void)
{
	unsigned char c[44];
	unsigned long bytes = so.wav_cuadros * 4;

	memcpy(c, "RIFF----WAVEfmt ", 16);
	pon_u32(c + 4, 36 + bytes);
	pon_u32(c + 16, 16);
	pon_u32(c + 20, 1u | 2u << 16);
	pon_u32(c + 24, FRECUENCIA);
	pon_u32(c + 28, FRECUENCIA * 4);
	pon_u32(c + 32, 4u | 16u << 16);
	memcpy(c + 36, "data", 4);
	pon_u32(c + 40, bytes);
	if (fseek(so.wav, 0, SEEK_SET) != 0 || fwrite(c, 1, sizeof c, so.wav) != sizeof c)
		ee_warn("no se pudo escribir la cabecera del .wav");
}

int sonido_a_fichero(const char *ruta)
{
	if (so.abierto || so.desactivado)
		return 0;
	so.wav = fopen(ruta, "wb");
	if (!so.wav)
		return -1;
	cabecera_wav();
	prepara();
	(void)atexit(sonido_cierra);
	return 0;
}

static void escribe_mezcla(float segundos)
{
	so.wav_debe += (double)segundos * FRECUENCIA;
	while (so.wav_debe >= 1.0) {
		int16_t s[2 * 512];
		unsigned char b[4 * 512];
		int n = so.wav_debe < 512.0 ? (int)so.wav_debe : 512, k;

		(void)musica_rellena();
		ee_mezclador_mezcla(&so.mezcla, s, n);
		for (k = 0; k < 2 * n; k++) {
			b[2 * k] = (unsigned char)((uint16_t)s[k] & 255);
			b[2 * k + 1] = (unsigned char)((uint16_t)s[k] >> 8);
		}
		if (fwrite(b, 4, (size_t)n, so.wav) != (size_t)n)
			ee_warn("no se pudo escribir el .wav");
		so.wav_cuadros += (unsigned long)n;
		so.wav_debe -= n;
	}
}

void sonido_cierra(void)
{
	static const char *const nombres[SO_CLASES] = {
		"ataque", "impacto", "muerte", "trabajo", "seleccion", "orden", "unidad lista",
		"obra terminada", "epoca", "alarma", "calamidad", "clic"
	};
	int k;

	if (!so.abierto)
		return;
#ifdef EE_HAVE_SDL
	para_hilo(); /* antes que el dispositivo: usa su cerrojo */
	if (so.dispositivo)
		SDL_CloseAudioDevice(so.dispositivo); /* espera a que acabe sirve() */
	if (so.dispositivo)
		guarda_ajustes();
	so.dispositivo = 0;
#endif
	if (so.wav) {
		escribe_mezcla(1.5f); /* que acabe lo ultimo */
		cabecera_wav();
		fclose(so.wav);
		so.wav = NULL;
		printf("sonido: %.1f s;", (double)so.wav_cuadros / FRECUENCIA);
		for (k = 0; k < SO_CLASES; k++)
			printf(" %s %lu%s", nombres[k], so.cuenta[k], k + 1 < SO_CLASES ? "," : ";");
		printf(" voces a la vez %d, pico sin limitar %.0f\n", so.mezcla.voces_max,
			(double)so.mezcla.pico);
	}
	musica_cierra();
	libera_datos();
	sonido_voz(NULL, 0); /* ya no suena nada: las suelta */
	free(so.visto);
	so.visto = NULL;
	so.abierto = 0;
}

/* ------------------------------------------------------ cuanto se oye */

/* El unico sitio que decide si se oye algo que pasa en (x, y) y lo ha hecho `equipo`: con
 * niebla de guerra, aqui hay que devolver 0 para lo ajeno que el jugador 0 no ve. Los
 * avisos y las voces propias no pasan por aqui.
 *
 * Con 1, `volumen` es lo que queda de el (entero cerca del centro de la vista, menos de la
 * mitad en el borde y nada a dos vistas) y `lado`, de -1 a 1. La curva es propia: los
 * datos no traen distancias. */
static int se_oye(const play_game *g, float x, float y, int equipo, float *volumen, float *lado)
{
	float camara = g->distance < 4.0f ? 4.0f : g->distance > 40.0f ? 40.0f : g->distance;
	float vista = 0.6f * camara, dx = (x - g->center_x) / vista, dy = (y - g->center_y) / vista;
	float d = dx * dx + dy * dy, v;

	if (!(d < 4.0f))
		return 0;
	/* lo ajeno que no se ve tampoco se oye */
	if (equipo != mi_equipo && ee_sk_seen(&g->skirmish, mi_equipo, x, y) != EE_A_LA_VISTA)
		return 0;
	d = sqrtf(d);
	v = d <= 0.5f ? 1.0f : (2.0f - d) / 1.5f;
	/* desde lejos, mas bajo */
	*volumen = v * v * (1.0f - 0.5f * (camara - 4.0f) / 36.0f);
	*lado = dx < -1.0f ? -0.8f : dx > 1.0f ? 0.8f : 0.8f * dx;
	return 1;
}

/* 1 si va a sonar o, con hilo, si se ha encargado. */
static int lanza(int32_t fila, int grupo, int canal, int prioridad, float volumen, float lado)
{
	const ee_sonido *s = ee_sonidos_fila(&so.db, fila);
	so_encargo q;

	if (!s || !s->volumen)
		return 0;
	q.fila = fila;
	q.grupo = grupo;
	q.canal = canal;
	q.prioridad = prioridad;
	q.volumen = volumen;
	q.lado = lado;
	q.hora = 0;
#ifdef EE_HAVE_SDL
	if (so.hilo) {
		/* llena: el hilo lleva retraso y uno mas no se notaria */
		if (so.puesto - __atomic_load_n(&so.hecho, __ATOMIC_ACQUIRE) >= ENCARGOS)
			return 0;
		q.hora = SDL_GetTicks();
		so.cola[so.puesto % ENCARGOS] = q;
		__atomic_store_n(&so.puesto, so.puesto + 1, __ATOMIC_SEQ_CST);
		despierta();
		return 1;
	}
#endif
	return lanza_ya(&q);
}

/* Algo que pasa en el mapa. */
static void suena_en(const play_game *g, int32_t fila, float x, float y, int equipo, int clase)
{
	const ee_sonido *s = ee_sonidos_fila(&so.db, fila);
	float volumen, lado;

	if (!s || !se_oye(g, x, y, equipo, &volumen, &lado))
		return;
	so.cuenta[clase] += (unsigned long)lanza(fila, EE_MEZCLA_MUNDO, 0, (int)s->categoria, volumen,
		lado);
}

static void suena_aviso(int32_t fila, int clase)
{
	so.cuenta[clase] += (unsigned long)lanza(fila, EE_MEZCLA_INTERFAZ, 0, PRIORIDAD_AVISO, 1.0f,
		0.0f);
}

#define APAGA 0.6f    /* segundos en quitarse la musica al empezar la narracion... */
#define ENCIENDE 1.5f /* ...y en volver */

/* La presentacion de una mision trae su propia musica: mientras se oye, la del menu calla. */
static void hace_sitio(int en_partida, float segundos)
{
	float antes = so.apagada;

	so.narracion = so.narracion > segundos ? so.narracion - segundos : 0.0f;
	if (!en_partida && so.narracion > 0.0f)
		so.apagada = fminf(1.0f, so.apagada + segundos / APAGA);
	else
		so.apagada = fmaxf(0.0f, so.apagada - segundos / ENCIENDE);
	if (so.apagada != antes)
		aplica_volumen();
}

void sonido_fotograma(const play_game *g, int en_partida, float segundos)
{
	if (so.abierto)
		hace_sitio(en_partida, segundos);
#ifdef EE_HAVE_SDL
	if (so.dispositivo && !so.hilo)
		(void)musica_rellena();
#endif
	if (so.abierto)
		musica_avanza(!en_partida ? MUSICA_MENU : resultado_local(g) > 0 ? MUSICA_VICTORIA :
			resultado_local(g) < 0 ? MUSICA_DERROTA : MUSICA_CALMA, segundos);
}

static ee_audio voces[VOCES_GUION];

/* Suelta las muestras que ya no usa nadie. Con la salida parada. */
static void suelta_voces(void)
{
	int k, j;

	for (k = 0; k < VOCES_GUION; k++) {
		for (j = 0; voces[k].muestras && j < EE_MEZCLA_HUECOS; j++)
			if (so.mezcla.voz[j].viva && so.mezcla.voz[j].p.muestras == voces[k].muestras)
				break;
		if (voces[k].muestras && j == EE_MEZCLA_HUECOS)
			ee_audio_libera(&voces[k]);
	}
}

void sonido_voz(ee_audio *audio, int cual)
{
	static int numero;
	ee_mezcla_pedido p;
	int k, libre = -1;

	bloquea();
	ee_mezclador_corta(&so.mezcla, CANAL_GUION + cual);
	suelta_voces();
	suelta();
	if (cual == 0)
		so.narracion = 0.0f;
	for (k = 0; k < VOCES_GUION && libre < 0; k++)
		if (!voces[k].muestras)
			libre = k;
	if (!audio)
		return;
	if (!so.abierto || libre < 0) {
		ee_audio_libera(audio);
		return;
	}
	voces[libre] = *audio;
	memset(audio, 0, sizeof *audio);
	memset(&p, 0, sizeof p);
	p.muestras = voces[libre].muestras;
	p.cuadros = voces[libre].cuadros;
	p.frecuencia = voces[libre].frecuencia;
	p.canales = voces[libre].canales;
	p.clave = -1 - (numero = (numero + 1) % 1000); /* ninguna fila */
	p.canal = CANAL_GUION + cual;
	p.prioridad = PRIORIDAD_GUION;
	p.grupo = EE_MEZCLA_INTERFAZ;
	p.volumen = 0.95f;
	if (cual == 0 && p.frecuencia)
		so.narracion = (float)p.cuadros / (float)p.frecuencia;
	bloquea();
	(void)ee_mezclador_suena(&so.mezcla, &p);
	suelta();
}

int sonido_prueba_narracion(void)
{
	float normal, voz;
	int k, rc = -1;

	if (so.abierto) /* solo sin salida: no se toca lo que este sonando */
		return 0;
	so.narracion = so.apagada = 0.0f;
	aplica_volumen();
	normal = so.mezcla.volumen[EE_MEZCLA_MUSICA];
	voz = so.mezcla.volumen[EE_MEZCLA_INTERFAZ];
	so.narracion = 5.0f;
	for (k = 0; k < 20; k++)
		hace_sitio(0, 0.1f);
	if (!(normal > 0.0f) || so.mezcla.volumen[EE_MEZCLA_MUSICA] > 0.0f ||
		so.mezcla.volumen[EE_MEZCLA_INTERFAZ] != voz)
		goto fin;
	/* al acabar vuelve a lo de antes, y dentro de la partida no se toca */
	for (k = 0; k < 60; k++)
		hace_sitio(0, 0.1f);
	if (so.mezcla.volumen[EE_MEZCLA_MUSICA] != normal)
		goto fin;
	so.narracion = 5.0f;
	hace_sitio(1, 0.1f);
	rc = so.mezcla.volumen[EE_MEZCLA_MUSICA] == normal ? 0 : -1;
fin:
	so.narracion = so.apagada = 0.0f;
	aplica_volumen();
	return rc;
}

void sonido_clic(void)
{
	if (so.abierto && so.hay_datos)
		suena_aviso(FILA_CLIC, SO_CLIC);
}

/* ------------------------------------------------- lo que hace el jugador */

static void voz_de(const play_game *g, const ee_sk_entity *e, int columna, int clase)
{
	unsigned epoca = g->skirmish.epoch[mi_equipo];
	int cual = (int)(so.variante++ & 1u);
	int32_t fila;

	fila = ee_sonidos_voz(&so.db, e->type_id, columna + cual, epoca);
	if (fila == EE_SONIDO_NINGUNO)
		fila = ee_sonidos_voz(&so.db, e->type_id, columna + !cual, epoca);
	so.cuenta[clase] += (unsigned long)lanza(fila, EE_MEZCLA_INTERFAZ, CANAL_VOZ, PRIORIDAD_VOZ,
		1.0f, 0.0f);
}

static void apunta_ordenes(so_visto *s, const ee_sk_entity *e)
{
	s->elegido = (unsigned char)(e->selected != 0);
	s->estado = e->state;
	s->objetivo = e->target;
	s->fuente = e->source;
	s->sitio = e->build_site;
	s->modo = e->modo;
	s->reunion = e->reunion;
	s->comercio = e->puerto[1];
	s->trae = e->comercio_trae;
	s->meta_x = e->goal_x;
	s->meta_y = e->goal_y;
	s->reunion_x = e->reunion_x;
	s->reunion_y = e->reunion_y;
}

/* Entre dos pasos solo el jugador cambia lo que hace una unidad. */
static int con_orden(const so_visto *s, const ee_sk_entity *e)
{
	if (e->building)
		return e->reunion && (!s->reunion || s->reunion_x != e->reunion_x ||
			s->reunion_y != e->reunion_y);
	return s->estado != e->state || s->objetivo != e->target || s->fuente != e->source ||
		s->sitio != e->build_site || s->modo != e->modo || s->comercio != e->puerto[1] ||
		s->trae != e->comercio_trae || s->meta_x != e->goal_x || s->meta_y != e->goal_y;
}

/* 0 si la partida que hay en `g` es otra que la ultima vez (nueva, reiniciada o cargada): se
 * empieza de nuevo, sin contar como sucesos lo que ya habia. */
static int es_la_misma(const play_game *g)
{
	const ee_sk_match *m = &g->skirmish;

	return so.empezado && so.ancho == m->width && so.alto == m->height && m->time >= so.tiempo &&
		m->time < so.tiempo + 2.0f;
}

static int lista_para_sonar(play_game *g)
{
	if (!so.abierto || !g->escaramuza || !g->has_economy || !g->skirmish.entities)
		return 0;
	carga_datos(g->assets_path, g->also_path);
	if (!so.hay_datos)
		return 0;
	carga_epocas(g);
	return 1;
}

void sonido_entrada(play_game *g)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_sk_entity *nueva = NULL, *mandada = NULL;
	size_t i;

	if (!lista_para_sonar(g))
		return;
	if (!es_la_misma(g)) {
		sonido_avanza(g);
		return;
	}
	for (i = 0; i < m->n_entities && i < so.n_visto; i++) {
		const ee_sk_entity *e = &m->entities[i];
		so_visto *s = &so.visto[i];

		if (!e->alive || e->team != mi_equipo || !s->vivo || s->tipo != e->type_id)
			continue;
		if (e->selected && !s->elegido && !nueva && !e->under_construction)
			nueva = e;
		if ((e->selected || s->elegido) && !mandada && con_orden(s, e))
			mandada = e;
		apunta_ordenes(s, e);
	}
	/* otro clic sobre lo que ya estaba elegido tambien contesta */
	if (g->clic_ms != so.clic_ms && g->clic_en >= 0 && (size_t)g->clic_en < m->n_entities &&
		m->entities[g->clic_en].alive && m->entities[g->clic_en].selected &&
		m->entities[g->clic_en].team == mi_equipo && !m->entities[g->clic_en].under_construction)
		nueva = &m->entities[g->clic_en];
	so.clic_ms = g->clic_ms;
	if (mandada)
		voz_de(g, mandada, EE_OBJ_ORDEN_1, SO_ORDEN);
	else if (nueva)
		voz_de(g, nueva, EE_OBJ_SELECCION_1, SO_SELECCION);
	/* ee-play solo la pone si lo atacado no se ve en pantalla, y de vez en cuando */
	if (g->alarma_ms > so.alarma_ms)
		suena_aviso(FILA_ALARMA, SO_ALARMA);
	so.alarma_ms = g->alarma_ms;
}

/* ------------------------------------------------------ lo que pasa solo */

/* De 0 a 1 sin llegar, siempre igual para la misma entidad: el mismo reparto que en
 * ee-play-efectos.c, para que el golpe suene cuando se ve. */
static float reparto(unsigned a, unsigned b)
{
	uint32_t h = (uint32_t)a * 0x9e3779b1u ^ ((uint32_t)b + 0x7f4a7c15u) * 0x85ebca6bu;

	h ^= h >> 15;
	h *= 0x2c1b3c6du;
	h ^= h >> 12;
	h *= 0x297a2d39u;
	h ^= h >> 15;
	return (float)(h >> 8) * (1.0f / 16777216.0f);
}

/* 1 si entre `antes` y `t` se cumple alguna de las veces inicio + k * periodo, k >= 0. */
static int toca(float inicio, float periodo, float antes, float t, float *cuando)
{
	float k;

	if (!(periodo > 0.01f) || t < inicio)
		return 0;
	k = floorf((t - inicio) / periodo);
	*cuando = inicio + k * periodo;
	return *cuando > antes;
}

/* Suceso de sonido y fila de animacion de cada accion, y otra que hace lo mismo para los
 * graficos que no la traen. */
static int suceso_de(int accion, int *otra)
{
	switch (accion) {
	case EE_ANIM_ATAQUE: *otra = EE_ANIM_MINA; return EE_SUCESO_ATAQUE;
	case EE_ANIM_CAZA: *otra = EE_ANIM_ATAQUE; return EE_SUCESO_ESPECIAL;
	case EE_ANIM_MINA: *otra = EE_ANIM_OBRA; return EE_SUCESO_MINA;
	case EE_ANIM_FORRAJE: *otra = EE_ANIM_GRANJA; return EE_SUCESO_FORRAJE;
	case EE_ANIM_GRANJA: *otra = EE_ANIM_FORRAJE; return EE_SUCESO_GRANJA;
	case EE_ANIM_TALA: *otra = EE_ANIM_OBRA; return EE_SUCESO_TALA;
	case EE_ANIM_OBRA: *otra = EE_ANIM_MINA; return EE_SUCESO_OBRA;
	default: *otra = -1; return -1;
	}
}

/* Los sonidos del gesto que hace ahora, en su fotograma. */
static int32_t sonido_gesto(uint32_t grafico, int accion, int variante, const ee_anim **f,
		int *fotograma)
{
	const ee_animaciones *a = efectos_datos();
	int otra, suceso = suceso_de(accion, &otra);
	int32_t fila = ee_sonidos_resuelve_grafico(&so.db, (int32_t)grafico,
		(ee_suceso_sonido)suceso, variante);
	const ee_sonido_anim *b;

	*f = ee_anim_fila(a, grafico, accion);
	if (!*f && otra >= 0 && fila == EE_SONIDO_NINGUNO) {
		accion = otra;
		suceso = suceso_de(accion, &otra);
		*f = ee_anim_fila(a, grafico, accion);
		fila = ee_sonidos_resuelve_grafico(&so.db, (int32_t)grafico, (ee_suceso_sonido)suceso,
			variante);
	}
	*fotograma = 0;
	if (fila == EE_SONIDO_NINGUNO)
		return fila;
	/* los bloques de ee/sonidos.h van uno por detras de las filas desde la sexta */
	b = &so.db.graficos[grafico].anim[accion > EE_ANIM_RESTO ? accion - 1 : accion];
	if (b->fotograma[variante] >= b->inicio && b->fotograma[variante] <= b->fin)
		*fotograma = b->fotograma[variante] - b->inicio;
	return fila;
}

/* El impacto de lo que se lanza en `t0`: es la "muerte" del proyectil. */
static void programa_impacto(const play_game *g, const ee_sk_entity *e, const ee_sk_entity *b,
		float t0)
{
	const ee_economy_object *o = ee_economy_get(&g->economy, e->type_id), *p;
	int32_t fila = ee_sonidos_resuelve(&so.db, e->type_id, EE_SUCESO_IMPACTO, 0);
	float dx = b->x - e->x, dy = b->y - e->y, dura = 0.5f;
	int k;

	if (fila == EE_SONIDO_NINGUNO)
		return;
	p = o ? ee_economy_get(&g->economy, o->projectile) : NULL;
	if (!p)
		return;
	if (p->velocity > 0.0f)
		dura = sqrtf(dx * dx + dy * dy) / (p->velocity * VUELO);
	if (e->aire == EE_AIR_PLANE && efectos_datos()->n_objetos > (uint32_t)o->projectile &&
		!efectos_datos()->objetos[o->projectile].estela)
		dura = 1.1f; /* una bomba */
	dura = dura < 0.12f ? 0.12f : dura > 3.0f ? 3.0f : dura;
	for (k = 0; k < PENDIENTES; k++)
		if (!so.pendiente[k].fila) {
			so.pendiente[k].fila = fila;
			so.pendiente[k].cuando = t0 + dura;
			so.pendiente[k].x = b->x;
			so.pendiente[k].y = b->y;
			so.pendiente[k].equipo = e->team;
			return;
		}
}

static void suenan_impactos(const play_game *g, float t)
{
	int k;

	for (k = 0; k < PENDIENTES; k++) {
		so_pendiente *p = &so.pendiente[k];

		if (!p->fila || p->cuando > t)
			continue;
		suena_en(g, p->fila, p->x, p->y, p->equipo, SO_IMPACTO);
		p->fila = 0;
	}
}

static void ataca(play_game *g, const ee_sk_entity *e, const so_visto *s, float antes, float t)
{
	uint32_t grafico = grafico_entidad(g, e);
	const ee_anim *f = NULL;
	float cuando, acelera = 1.0f, dura;
	int32_t fila;
	int v, foto;

	if (toca(s->desde, s->periodo, antes, t, &cuando))
		musica_pelea(1.0f);
	for (v = 0; v < 2; v++) {
		fila = sonido_gesto(grafico, EE_ANIM_ATAQUE, v, &f, &foto);
		/* el gesto se acelera si no cabe entre dos golpes */
		dura = f ? f->segundos * (float)f->n : 0.0f;
		acelera = s->periodo > 0.05f && dura > s->periodo ? dura / s->periodo : 1.0f;
		if (fila != EE_SONIDO_NINGUNO && toca(s->desde + (f ? f->segundos * (float)foto /
			acelera : 0.0f), s->periodo, antes, t, &cuando))
			suena_en(g, fila, e->x, e->y, e->team, SO_ATAQUE);
	}
	f = ee_anim_fila(efectos_datos(), grafico, EE_ANIM_ATAQUE);
	if (toca(s->desde + (f ? f->segundos * (float)f->clave / acelera : 0.0f), s->periodo, antes,
		t, &cuando))
		programa_impacto(g, e, &g->skirmish.entities[e->target], cuando);
}

static void trabaja(play_game *g, const ee_sk_entity *e, size_t i, const so_visto *s, float antes,
		float t)
{
	const ee_anim *f;
	float ciclo, gesto, cuando;
	int32_t fila;
	int v, foto;

	for (v = 0; v < 2; v++) {
		fila = sonido_gesto(grafico_entidad(g, e), s->accion, v, &f, &foto);
		if (fila == EE_SONIDO_NINGUNO || !f)
			continue;
		gesto = f->segundos * (float)f->n;
		ciclo = gesto + f->pausa;
		/* cada uno a su aire, como en pose_entidad() */
		if (toca(s->desde + f->segundos * (float)foto - reparto((unsigned)i, 1) *
			(gesto + (f->pausa < 10.0f ? f->pausa : 10.0f)), ciclo > 0.5f ? ciclo : 0.5f, antes,
			t, &cuando))
			suena_en(g, fila, e->x, e->y, e->team, SO_TRABAJO);
	}
}

/* El enemigo mas cercano que tiene a tiro un edificio que dispara, o -1: la partida no dice
 * a quien tira. */
static int blanco_de_torre(const play_game *g, const ee_sk_entity *e)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_economy_object *o = ee_economy_get(&g->economy, e->type_id), *b;
	ee_sk_stats st;
	float mejor;
	int cual = -1;
	size_t i;

	ee_sk_stats_team(m, e->team, e->type_id, 1, &st);
	mejor = st.range * st.range;
	if (!(st.attack > 0.0f))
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

static void vigila_torre(play_game *g, size_t i, so_visto *s, float antes, float t)
{
	const ee_sk_entity *e = &g->skirmish.entities[i];
	const ee_economy_object *o = ee_economy_get(&g->economy, e->type_id);
	const ee_anim *f;
	float volumen, lado;
	int b, v, foto;

	if (!o || !(o->attack > 0.0f) || !(o->attack_range > 0.0f) || e->under_construction ||
		!se_oye(g, e->x, e->y, e->team, &volumen, &lado))
		return;
	if (s->desde <= antes - s->periodo)
		s->desde = antes + 0.4f * reparto((unsigned)i, (unsigned)(t * 2.0f));
	if (s->desde > t)
		return;
	b = blanco_de_torre(g, e);
	if (b < 0) {
		s->desde += 0.5f;
		return;
	}
	for (v = 0; v < 2; v++)
		suena_en(g, sonido_gesto(grafico_entidad(g, e), EE_ANIM_ATAQUE, v, &f, &foto), e->x, e->y,
			e->team, SO_ATAQUE);
	musica_pelea(1.0f);
	programa_impacto(g, e, &g->skirmish.entities[b], s->desde);
	s->desde += s->periodo;
}

/* Las armas de un portaaviones (regla extra) suenan como el barco del que tiran. */
static void vigila_armas(play_game *g, size_t i, float antes, float t)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_sk_entity *e = &m->entities[i];
	const ee_anim *f;
	float cuando, volumen, lado;
	unsigned n;
	int k, v, foto;

	for (k = 0; k < EE_SK_HUECOS; k++) {
		ee_sk_entity tira;

		if (!arma_dispara(m, i, k, antes, t, &cuando, &n) ||
			!se_oye(g, e->x, e->y, e->team, &volumen, &lado))
			continue;
		tira = *e;
		tira.type_id = ee_sk_weapon(e->arma[k])->objeto;
		for (v = 0; v < 2; v++)
			suena_en(g, sonido_gesto(grafico_entidad(g, &tira), EE_ANIM_ATAQUE, v, &f, &foto), e->x,
				e->y, e->team, SO_ATAQUE);
		musica_pelea(1.0f);
		programa_impacto(g, &tira, &m->entities[e->arma_blanco[k] - 1], cuando);
	}
}

static float periodo_de(const play_game *g, uint32_t tipo)
{
	const ee_economy_object *o = ee_economy_get(&g->economy, tipo);

	return o && o->attack_period > 0.05f && o->attack_period < 60.0f ? o->attack_period : 2.0f;
}

/* Ha caido la que habia en el hueco. */
static void cae(const play_game *g, const so_visto *s)
{
	unsigned epoca = s->equipo >= 0 && s->equipo < EE_SK_TEAMS ? g->skirmish.epoch[s->equipo] : 0;

	/* lo que se queda en un edificio, va dentro de un barco o no llego a hacerse no suena */
	if (!s->poblando && !s->escondido && !s->obra)
		suena_en(g, ee_sonidos_voz(&so.db, s->tipo, EE_OBJ_MUERTE, epoca), s->x, s->y, s->equipo,
			SO_MUERTE);
}

/* Una unidad recien hecha o una obra acabada. Las propias se avisan esten donde esten. */
static void aparece(const play_game *g, const ee_sk_entity *e, int clase)
{
	unsigned epoca = e->team >= 0 && e->team < EE_SK_TEAMS ? g->skirmish.epoch[e->team] : 0;
	int32_t fila = ee_sonidos_voz(&so.db, e->type_id, EE_OBJ_CREADO, epoca);
	float volumen, lado;

	if (e->team != mi_equipo || e->muro)
		suena_en(g, fila, e->x, e->y, e->team, clase);
	else
		so.cuenta[clase] += (unsigned long)lanza(fila, EE_MEZCLA_INTERFAZ, 0, PRIORIDAD_VOZ - 1,
			0.8f, se_oye(g, e->x, e->y, 0, &volumen, &lado) ? lado : 0.0f);
}

static void vigila(play_game *g, size_t i, float antes, float t, int primera)
{
	const ee_sk_entity *e = &g->skirmish.entities[i];
	so_visto *s = &so.visto[i];
	float dx = e->x - s->x, dy = e->y - s->y, volumen, lado;
	int accion, nueva;

	if (s->vivo && (!e->alive || (s->tipo != e->type_id && dx * dx + dy * dy > 1.0f))) {
		cae(g, s);
		s->vivo = 0;
	}
	if (!e->alive)
		return;
	nueva = !s->vivo;
	if (nueva) {
		memset(s, 0, sizeof *s);
		s->accion = -1;
		if (!primera && !e->under_construction && !e->building)
			aparece(g, e, SO_LISTA);
	} else if (s->obra && !e->under_construction) {
		aparece(g, e, SO_OBRA);
	}
	if (nueva || s->tipo != e->type_id)
		s->periodo = periodo_de(g, e->type_id);
	s->vivo = 1;
	s->tipo = e->type_id;
	s->equipo = e->team;
	s->obra = (unsigned char)(e->under_construction != 0);
	s->escondido = (unsigned char)(ee_sk_aboard(e) || ee_sk_hidden(&g->skirmish, e));
	s->poblando = e->state == EE_SK_POPULATE;
	s->x = e->x;
	s->y = e->y;
	if (e->building) {
		if (nueva)
			s->desde = primera ? t - reparto((unsigned)i, 3) * s->periodo : t;
		vigila_torre(g, i, s, antes, t);
		return;
	}
	accion = accion_entidad(g, e);
	if (accion != s->accion) {
		s->desde = primera ? t - (1.0f + reparto((unsigned)i, 3)) * s->periodo :
			t + (accion == EE_ANIM_ATAQUE ? 0.25f * reparto((unsigned)i, 4) : 0.0f);
		s->accion = (signed char)accion;
	}
	if (s->escondido || !se_oye(g, e->x, e->y, e->team, &volumen, &lado))
		return;
	if (accion == EE_ANIM_ATAQUE)
		ataca(g, e, s, antes, t);
	else if (accion >= EE_ANIM_CAZA && accion <= EE_ANIM_OBRA)
		trabaja(g, e, i, s, antes, t);
}

/* Fila de dbcalamity.dat de cada EE_CAL_*, que cita su sonido; el fuego no trae ninguno. */
static int32_t sonido_calamidad(const play_game *g, int tipo)
{
	uint32_t fila = g->religion.calamidad[tipo].fila;

	return fila < so.db.n_calamidades ? so.db.calamidades[fila].sonido[0] : EE_SONIDO_NINGUNO;
}

/* Las calamidades: su ruido al empezar y mientras duran, y cada rayo y cada bola. */
static void suena_religion(const play_game *g, float antes, float t, int primera)
{
	const ee_calamidades *c = ee_sk_calamities(&g->skirmish);
	const ee_sk_convertido *lista = ee_sk_conversions(&g->skirmish, &so.nuevas);
	int k;

	if (!c || !g->has_religion)
		return;
	if (primera || c->n_sucesos < so.sucesos || so.nuevas < so.conversiones) {
		so.sucesos = c->n_sucesos;
		so.conversiones = so.nuevas;
	}
	if (c->n_sucesos - so.sucesos > EE_CALAMIDADES_SUCESOS)
		so.sucesos = c->n_sucesos - EE_CALAMIDADES_SUCESOS;
	for (; so.sucesos != c->n_sucesos; so.sucesos++) {
		const ee_cal_suceso *s = &c->sucesos[so.sucesos % EE_CALAMIDADES_SUCESOS];

		if (s->que == EE_SUCESO_SACUDIDA)
			continue; /* ya lleva su ruido de fondo */
		suena_en(g, s->que == EE_SUCESO_RAYO || (s->que == EE_SUCESO_EMPIEZA &&
			s->tipo == EE_CAL_FUEGO) ? FILA_RAYO : s->que == EE_SUCESO_BOLA ? FILA_BOLA :
			sonido_calamidad(g, s->tipo), s->x, s->y, 1, SO_CALAMIDAD);
	}
	for (k = 0; k < c->n_activas; k++) {
		const ee_calamidad *a = &c->activa[k];

		/* si aun suena el anterior, el mezclador no pone otro */
		if ((int)(antes / FONDO_CALAMIDAD) != (int)(t / FONDO_CALAMIDAD))
			suena_en(g, sonido_calamidad(g, a->tipo), a->x, a->y, 1, SO_CALAMIDAD);
	}
	if (so.nuevas - so.conversiones > EE_SK_CONVERTIDOS)
		so.conversiones = so.nuevas - EE_SK_CONVERTIDOS;
	for (; so.conversiones != so.nuevas; so.conversiones++) {
		const ee_sk_convertido *v = &lista[so.conversiones % EE_SK_CONVERTIDOS];

		suena_en(g, FILA_CONVERTIDO, v->x, v->y, v->de == 0 || v->a == 0 ? 0 : 1, SO_CALAMIDAD);
	}
}

void sonido_avanza(play_game *g)
{
	const ee_sk_match *m = &g->skirmish;
	int primera;
	size_t i, n;

	if (!lista_para_sonar(g))
		return;
	primera = !es_la_misma(g);
	if (!primera && m->time == so.tiempo)
		return;
	if (primera) {
		memset(so.visto, 0, EE_SK_MAX_ENTITIES * sizeof *so.visto);
		memset(so.pendiente, 0, sizeof so.pendiente);
		so.n_visto = 0;
		so.ancho = m->width;
		so.alto = m->height;
		so.tiempo = m->time;
		so.epoca = m->epoch[mi_equipo];
		so.alarma_ms = g->alarma_ms;
		so.clic_ms = g->clic_ms;
		so.golpes = m->golpes[mi_equipo];
		so.empezado = 1;
		musica_olvida_pelea();
	}
	n = m->n_entities < EE_SK_MAX_ENTITIES ? m->n_entities : EE_SK_MAX_ENTITIES;
	for (i = 0; i < n || i < so.n_visto; i++) {
		if (i >= n) { /* la lista se ha acortado */
			so.visto[i].vivo = 0;
			continue;
		}
		vigila(g, i, so.tiempo, m->time, primera);
		if (m->reglas_extra)
			vigila_armas(g, i, so.tiempo, m->time);
		apunta_ordenes(&so.visto[i], &m->entities[i]);
	}
	so.n_visto = n;
	suenan_impactos(g, m->time);
	for (i = 0; !primera && i < EE_SK_ESTALLIDOS && i < m->n_estallidos; i++) /* los misiles, como la bomba */
		if (nuclear_es_misil(&m->estallidos[i]) && m->estallidos[i].cuando > so.tiempo && m->estallidos[i].cuando <= m->time)
			suena_en(g, ee_sonidos_resuelve(&so.db, EE_SK_B29_ID, EE_SUCESO_IMPACTO, 0),
				m->estallidos[i].x, m->estallidos[i].y, m->estallidos[i].equipo, SO_IMPACTO);
	suena_religion(g, so.tiempo, m->time, primera);
	if (m->epoch[mi_equipo] > so.epoca)
		suena_aviso(FILA_EPOCA, SO_EPOCA);
	so.epoca = m->epoch[mi_equipo];
	/* que te ataquen cuenta aunque no se vea */
	if (m->golpes[mi_equipo] != so.golpes)
		musica_pelea(0.4f);
	so.golpes = m->golpes[mi_equipo];
	if (so.wav) {
		musica_abre(&so.mezcla, 1);
		sonido_fotograma(g, 1, m->time - so.tiempo);
		escribe_mezcla(m->time - so.tiempo);
	}
	so.tiempo = m->time;
}

/* -------------------------------------------------------------- opciones */

void sonido_cambia_volumen(int cual, int paso)
{
	int v = so.volumen[cual] + paso;

	so.volumen[cual] = v < 0 ? 0 : v > 10 ? 10 : v;
	so.silencio = 0;
	so.cambiado = 1;
	aplica_volumen();
}

void sonido_texto_volumen(int cual, char *texto, size_t n)
{
	if (so.desactivado || so.sin_dispositivo)
		snprintf(texto, n, "Sin sonido");
	else if (so.silencio)
		snprintf(texto, n, "En silencio");
	else if (cual == SONIDO_MUSICA && so.abierto && !musica_hay())
		snprintf(texto, n, "No hay temas");
	else
		snprintf(texto, n, "%d %%", so.volumen[cual] * 10);
}

void sonido_silencia(play_game *g)
{
	so.silencio = !so.silencio;
	aplica_volumen();
	snprintf(g->aviso, sizeof g->aviso, "%s", !so.abierto ? "No hay sonido" :
		so.silencio ? "Sonido apagado (F8 lo enciende)" : "Sonido encendido");
	g->aviso_error = 0;
	g->aviso_ms = EE_PLAY_AVISO_MS;
}
