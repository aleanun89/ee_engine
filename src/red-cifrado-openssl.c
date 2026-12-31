/* SPDX-License-Identifier: GPL-3.0-only */
/* Conexion cifrada de Linux, con el programa `openssl` del sistema (3 o posterior) al otro lado de un par de
 * zocalos; ver red-cifrado.h. No se enlaza ninguna biblioteca: si el programa no esta, no hay internet. */
#if defined(__linux__) && !defined(__ANDROID__) && !defined(EE_CIFRADO_PROPIO)
#define _GNU_SOURCE
#include "red-cifrado.h"

#include "ee/ee.h"

#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;

struct red_cifrado {
	red_zocalo z;
	int motivo;
	pid_t hijo;
	int quejas;            /* por donde dice que ha fallado */
	char queja[4096];
	size_t n_queja;
	int hablado;           /* ya ha llegado algo: el certificado era bueno */
};

/* Los que ya no hacen falta y no han acabado todavia. */
static pid_t huerfano[16];

static void recoge(pid_t nuevo)
{
	size_t k;

	for (k = 0; k < sizeof huerfano / sizeof *huerfano; k++) {
		if (huerfano[k] && waitpid(huerfano[k], NULL, WNOHANG) != 0)
			huerfano[k] = 0;
		if (!huerfano[k] && nuevo) {
			huerfano[k] = nuevo;
			nuevo = 0;
		}
	}
}

static int abre(red_cifrado *f, const char *host, int puerto)
{
	char a_donde[160], nombre[128];
	/* -verify con -verify_return_error: si el certificado no es bueno o no es de `host`, no se habla. Las
	 * letras sueltas no son ordenes para el, y se va cuando cerramos. */
	char *args[] = { "openssl", "s_client", "-quiet", "-no_ign_eof", "-nocommands", "-verify", "8",
		"-verify_return_error", "-verify_hostname", nombre, "-servername", nombre, "-connect", a_donde, NULL };
	posix_spawn_file_actions_t hace;
	posix_spawnattr_t como;
	sigset_t ninguna, normales;
	int par[2], quejas[2], rc;

	recoge(0);
	snprintf(nombre, sizeof nombre, "%s", host);
	snprintf(a_donde, sizeof a_donde, "%s:%d", host, puerto);
	if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, par) != 0)
		return -1;
	if (pipe2(quejas, O_CLOEXEC) != 0) {
		close(par[0]);
		close(par[1]);
		return -1;
	}
	posix_spawn_file_actions_init(&hace);
	posix_spawn_file_actions_adddup2(&hace, par[1], 0);
	posix_spawn_file_actions_adddup2(&hace, par[1], 1);
	posix_spawn_file_actions_adddup2(&hace, quejas[1], 2);
	posix_spawnattr_init(&como);
	sigemptyset(&ninguna);
	sigemptyset(&normales);
	sigaddset(&normales, SIGPIPE);
	posix_spawnattr_setsigmask(&como, &ninguna);
	posix_spawnattr_setsigdefault(&como, &normales);
	/* en otro grupo: Ctrl+C en la terminal es para el juego, que se despide antes de irse */
	posix_spawnattr_setflags(&como, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETPGROUP);
	rc = posix_spawnp(&f->hijo, "openssl", &hace, &como, args, environ);
	posix_spawn_file_actions_destroy(&hace);
	posix_spawnattr_destroy(&como);
	close(par[1]);
	close(quejas[1]);
	f->quejas = quejas[0];
	f->z = par[0];
	(void)fcntl(f->quejas, F_SETFL, O_NONBLOCK);
	if (rc != 0) {
		f->hijo = 0;
		f->motivo = EE_RED_RELAY_SIN_TLS;
		return -1;
	}
	return red_no_espera(par[0]);
}

/* Por que se ha ido openssl: lo dice por su salida de errores. */
static void escucha_quejas(red_cifrado *f)
{
	char *q = f->queja;
	ssize_t k;

	while (f->n_queja + 1 < sizeof f->queja &&
		(k = read(f->quejas, q + f->n_queja, sizeof f->queja - 1 - f->n_queja)) > 0)
		f->n_queja += (size_t)k;
	q[f->n_queja] = 0;
	if (f->hablado)
		return;
	if (strstr(q, "verify error") || strstr(q, "verify failed") || strstr(q, "SSL routines"))
		f->motivo = EE_RED_RELAY_TLS;
	else if (strstr(q, "nknown option") || strstr(q, "nvalid command"))
		f->motivo = EE_RED_RELAY_SIN_TLS; /* openssl es anterior al 3 */
}

int red_cifrado_manda(red_cifrado *f, const void *d, size_t n) { return red_zocalo_manda(f->z, d, n); }

int red_cifrado_recibe(red_cifrado *f, void *d, size_t n)
{
	int k = red_zocalo_recibe(f->z, d, n);

	if (k > 0)
		f->hablado = 1;
	else if (k < 0)
		escucha_quejas(f);
	return k;
}

int red_cifrado_por_salir(const red_cifrado *f) { return 0; }
int red_cifrado_motivo(const red_cifrado *f) { return f->motivo; }
red_zocalo red_cifrado_zocalo(const red_cifrado *f) { return f->z; }

red_cifrado *red_cifrado_abre(const char *host, int puerto, int *motivo)
{
	red_cifrado *f = ee_calloc(1, sizeof *f);

	f->z = RED_SIN_ZOCALO;
	f->quejas = -1;
	f->motivo = EE_RED_RELAY_NO;
	if (abre(f, host, puerto) == 0)
		return f;
	*motivo = f->motivo;
	red_cifrado_cierra(f);
	return NULL;
}

void red_cifrado_cierra(red_cifrado *f)
{
	red_cierra_zocalo(f->z);
	if (f->quejas >= 0)
		close(f->quejas);
	/* manda lo que le quede y se va al ver que hemos cerrado; si ni ha conectado, no hay nada que mandar */
	if (f->hijo > 0) {
		if (!f->hablado)
			(void)kill(f->hijo, SIGTERM);
		recoge(f->hijo);
	}
	free(f);
}

#else
typedef int red_cifrado_openssl_no; /* un fichero no puede estar vacio */
#endif
