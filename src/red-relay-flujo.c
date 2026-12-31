/* SPDX-License-Identifier: GPL-3.0-only */
/* La conexion con el relay; ver red-relay.h. Cifrada, la de cada sistema (red-cifrado.h); sin cifrar, solo si quien juega
 * ha escrito http:// en la direccion de su relay. */
#define _POSIX_C_SOURCE 200809L
#include "red-cifrado.h"
#include "red-relay.h"

#include "ee/ee.h"

#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <sys/socket.h>
#endif
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

struct red_flujo {
	red_cifrado *c; /* o NULL y por `e` */
	red_enlace e;
};

int red_zocalo_recibe(red_zocalo z, void *d, size_t n)
{
	int k = (int)recv(z, (char *)d, n > 65536 ? 65536 : n, 0);

	return k > 0 ? k : k < 0 && red_seria_esperar() ? 0 : -1;
}

int red_zocalo_manda(red_zocalo z, const void *d, size_t n)
{
	int k = n ? (int)send(z, (const char *)d, n > 65536 ? 65536 : n, MSG_NOSIGNAL) : 0;

	return k > 0 ? k : !n || red_seria_esperar() ? 0 : -1;
}

red_flujo *red_flujo_abre(const char *host, int puerto, int seguro, int *motivo)
{
	red_flujo *f = ee_calloc(1, sizeof *f);
	uint32_t ip;

	*motivo = EE_RED_RELAY_NO;
	f->e.z = RED_SIN_ZOCALO;
	if (red_arranca() == 0 && (seguro ? (f->c = red_cifrado_abre(host, puerto, motivo)) != NULL :
		red_busca_ip(host, &ip) == 0 && red_enlace_conecta(&f->e, ip, puerto) == 0))
		return f;
	free(f);
	return NULL;
}

/* 1 si ya esta conectado, 0 si aun no, -1 si no se ha podido. */
static int conectado(red_flujo *f)
{
	red_enlace_termina(&f->e);
	return f->e.roto ? -1 : !f->e.conectando;
}

int red_flujo_manda(red_flujo *f, const void *d, size_t n)
{
	int k = f->c ? 0 : conectado(f);

	return f->c ? red_cifrado_manda(f->c, d, n) : k <= 0 ? k : red_zocalo_manda(f->e.z, d, n);
}

int red_flujo_recibe(red_flujo *f, void *d, size_t n)
{
	int k = f->c ? 0 : conectado(f);

	return f->c ? red_cifrado_recibe(f->c, d, n) : k <= 0 ? k : red_zocalo_recibe(f->e.z, d, n);
}

int red_flujo_motivo(red_flujo *f) { return f->c ? red_cifrado_motivo(f->c) : EE_RED_RELAY_NO; }
int red_flujo_por_salir(const red_flujo *f) { return f->c ? red_cifrado_por_salir(f->c) : f->e.conectando; }
red_zocalo red_flujo_zocalo(const red_flujo *f) { return f->c ? red_cifrado_zocalo(f->c) : f->e.z; }

void red_flujo_cierra(red_flujo *f)
{
	if (!f)
		return;
	if (f->c)
		red_cifrado_cierra(f->c);
	red_enlace_cierra(&f->e);
	free(f);
}
