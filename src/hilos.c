/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: reparto de trabajo entre hilos. */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE /* sched_getaffinity */
#endif
#if defined(_WIN32) && !defined(_WIN32_WINNT)
#define _WIN32_WINNT 0x0600 /* CONDITION_VARIABLE */
#endif
#include "ee/hilos.h"
#include "ee/ee.h"

#include <stdlib.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static SRWLOCK g_cerrojo = SRWLOCK_INIT;
static CONDITION_VARIABLE g_hay_trabajo = CONDITION_VARIABLE_INIT;
static CONDITION_VARIABLE g_acabado = CONDITION_VARIABLE_INIT;

#define CIERRA() AcquireSRWLockExclusive(&g_cerrojo)
#define ABRE() ReleaseSRWLockExclusive(&g_cerrojo)
#define ESPERA(c) SleepConditionVariableSRW(&(c), &g_cerrojo, INFINITE, 0)
#define DESPIERTA_TODOS(c) WakeAllConditionVariable(&(c))
#define DESPIERTA(c) WakeConditionVariable(&(c))
#else
#include <pthread.h>
#include <sched.h>
#include <time.h>
#include <unistd.h>

static pthread_mutex_t g_cerrojo = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_hay_trabajo = PTHREAD_COND_INITIALIZER;
static pthread_cond_t g_acabado = PTHREAD_COND_INITIALIZER;

#define CIERRA() pthread_mutex_lock(&g_cerrojo)
#define ABRE() pthread_mutex_unlock(&g_cerrojo)
#define ESPERA(c) pthread_cond_wait(&(c), &g_cerrojo)
#define DESPIERTA_TODOS(c) pthread_cond_broadcast(&(c))
#define DESPIERTA(c) pthread_cond_signal(&(c))
#endif

/* Medido en 10 nucleos con 20 hilos: con mas de estos el dibujo no va mas deprisa
 * y despertarlos cuesta. */
#define HILOS_DE_PARTIDA 12

/* Todo esto lo protege el cerrojo, menos g_siguiente, que es atomico. */
static ee_tarea g_hace;
static void *g_datos;
static int g_n;             /* tareas del reparto */
static int g_abierto;       /* 1 = aun se puede entrar en el */
static int g_dentro;        /* hilos que estan en el */
static unsigned g_vuelta;   /* numero del reparto */
static int g_siguiente;     /* primera tarea sin hacer */
static int g_hilos;         /* 0 = sin preparar */

static void trabaja(ee_tarea hace, void *datos, int n, int hilo)
{
	int i;

	while ((i = __atomic_fetch_add(&g_siguiente, 1, __ATOMIC_RELAXED)) < n)
		hace(datos, i, hilo);
}

static void bucle(int hilo)
{
	unsigned vista = 0;

	CIERRA();
	for (;;) {
		ee_tarea hace;
		void *datos;
		int n;

		while (!g_abierto || g_vuelta == vista)
			ESPERA(g_hay_trabajo);
		vista = g_vuelta;
		hace = g_hace;
		datos = g_datos;
		n = g_n;
		g_dentro++;
		ABRE();
		trabaja(hace, datos, n, hilo);
		CIERRA();
		if (--g_dentro == 0 && !g_abierto)
			DESPIERTA(g_acabado);
	}
}

#ifdef _WIN32
static DWORD WINAPI entrada(LPVOID p)
{
	bucle((int)(INT_PTR)p);
	return 0;
}

static int crea(int hilo)
{
	HANDLE h = CreateThread(NULL, 0, entrada, (LPVOID)(INT_PTR)hilo, 0, NULL);

	if (!h)
		return -1;
	CloseHandle(h);
	return 0;
}

static int procesadores(void)
{
	DWORD_PTR mios = 0, todos = 0;
	int n = 0;

	if (GetProcessAffinityMask(GetCurrentProcess(), &mios, &todos))
		for (; mios; mios &= mios - 1)
			n++;
	return n;
}
#else
static void *entrada(void *p)
{
	bucle((int)(size_t)p);
	return NULL;
}

static int crea(int hilo)
{
	pthread_t t;

	if (pthread_create(&t, NULL, entrada, (void *)(size_t)hilo) != 0)
		return -1;
	pthread_detach(t);
	return 0;
}

static int procesadores(void)
{
#ifdef __linux__
	cpu_set_t mios;

	if (sched_getaffinity(0, sizeof mios, &mios) == 0)
		return CPU_COUNT(&mios);
#endif
	return (int)sysconf(_SC_NPROCESSORS_ONLN);
}
#endif

int ee_hilos_numero(void)
{
	if (!g_hilos) {
		const char *pedidos = getenv("EE_HILOS");
		int n = pedidos ? atoi(pedidos) : 0, i;

		if (n <= 0) {
			n = procesadores();
			n = n < HILOS_DE_PARTIDA ? n : HILOS_DE_PARTIDA;
		}
		if (n > EE_HILOS_MAX)
			n = EE_HILOS_MAX;
		for (i = 1; i < n; i++)
			if (crea(i) != 0)
				break;
		g_hilos = i;
	}
	return g_hilos;
}

void ee_hilos_reparte(int n, ee_tarea hace, void *datos)
{
	int i;

	if (n <= 1 || ee_hilos_numero() <= 1) {
		for (i = 0; i < n; i++)
			hace(datos, i, 0);
		return;
	}
	CIERRA();
	g_hace = hace;
	g_datos = datos;
	g_n = n;
	__atomic_store_n(&g_siguiente, 0, __ATOMIC_RELAXED);
	g_vuelta++;
	g_abierto = 1;
	DESPIERTA_TODOS(g_hay_trabajo);
	ABRE();
	trabaja(hace, datos, n, 0);
	/* quien no haya llegado a tiempo ya no entra: no se le espera */
	CIERRA();
	g_abierto = 0;
	while (g_dentro > 0)
		ESPERA(g_acabado);
	ABRE();
}

/* ------------------------------------------------------------ hilos sueltos */

struct ee_hilo {
	void (*hace)(void *datos);
	void *datos;
#ifdef _WIN32
	HANDLE hilo;
#else
	pthread_t hilo;
#endif
};

#ifdef _WIN32
static DWORD WINAPI entrada_suelto(LPVOID p)
{
	((ee_hilo *)p)->hace(((ee_hilo *)p)->datos);
	return 0;
}
#else
static void *entrada_suelto(void *p)
{
	((ee_hilo *)p)->hace(((ee_hilo *)p)->datos);
	return NULL;
}
#endif

ee_hilo *ee_hilo_crea(void (*hace)(void *datos), void *datos)
{
	ee_hilo *h = (ee_hilo *)ee_malloc(sizeof *h);
	int bien;

	h->hace = hace;
	h->datos = datos;
#ifdef _WIN32
	h->hilo = CreateThread(NULL, 0, entrada_suelto, h, 0, NULL);
	bien = h->hilo != NULL;
#else
	bien = pthread_create(&h->hilo, NULL, entrada_suelto, h) == 0;
#endif
	if (!bien) {
		free(h);
		return NULL;
	}
	return h;
}

void ee_hilo_espera(ee_hilo *h)
{
	if (!h)
		return;
#ifdef _WIN32
	WaitForSingleObject(h->hilo, INFINITE);
	CloseHandle(h->hilo);
#else
	pthread_join(h->hilo, NULL);
#endif
	free(h);
}

void ee_hilo_duerme(int milisegundos)
{
#ifdef _WIN32
	Sleep((DWORD)milisegundos);
#else
	struct timespec t;

	t.tv_sec = milisegundos / 1000;
	t.tv_nsec = (long)(milisegundos % 1000) * 1000000L;
	nanosleep(&t, NULL);
#endif
}

/* ------------------------------------------------------------------ bolsas */

#define BYTES_BLOQUE ((size_t)256 * 1024)

void *ee_bolsa_pide(ee_bolsa *b, size_t bytes)
{
	void *p;

	bytes = (bytes + 15) & ~(size_t)15;
	if (bytes > BYTES_BLOQUE)
		ee_fatal("bolsa: trozo demasiado grande");
	if (b->n_bloques > 0 && b->usado + bytes > BYTES_BLOQUE) {
		b->actual++;
		b->usado = 0;
	}
	if (b->actual >= b->n_bloques) {
		b->bloque = (unsigned char **)ee_realloc(b->bloque,
			(size_t)(b->n_bloques + 1) * sizeof *b->bloque);
		b->bloque[b->n_bloques++] = (unsigned char *)ee_malloc(BYTES_BLOQUE);
	}
	p = b->bloque[b->actual] + b->usado;
	b->usado += bytes;
	return p;
}

void ee_bolsa_vacia(ee_bolsa *b)
{
	b->actual = 0;
	b->usado = 0;
}

void ee_bolsa_libera(ee_bolsa *b)
{
	int i;

	for (i = 0; i < b->n_bloques; i++)
		free(b->bloque[i]);
	free(b->bloque);
	b->bloque = NULL;
	b->n_bloques = 0;
	ee_bolsa_vacia(b);
}
