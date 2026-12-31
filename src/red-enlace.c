/* SPDX-License-Identifier: GPL-3.0-only */
/* Zocalos, mensajes enteros y bytes de la partida en red; ver src/red-interno.h. */
#define _POSIX_C_SOURCE 200809L
#include "red-relay.h"

#include "ee/ee.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
typedef socklen_t red_largo;
#else
typedef int red_largo;
#endif

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

/* ----------------------------------------------------------------- bytes */

unsigned char *red_hueco(red_bytes *b, size_t n)
{
	if (b->caben - b->n < n) {
		b->caben = (b->n + n) * 2 < 256 ? 256 : (b->n + n) * 2;
		b->d = ee_realloc(b->d, b->caben);
	}
	b->n += n;
	return b->d + b->n - n;
}

void red_pon(red_bytes *b, const void *d, size_t n)
{
	if (n)
		memcpy(red_hueco(b, n), d, n);
}

void red_pon8(red_bytes *b, unsigned v)
{
	*red_hueco(b, 1) = (unsigned char)v;
}

void red_pon16(red_bytes *b, unsigned v)
{
	red_pon8(b, v & 0xffu);
	red_pon8(b, v >> 8 & 0xffu);
}

void red_pon32(red_bytes *b, uint32_t v)
{
	red_pon16(b, v & 0xffffu);
	red_pon16(b, v >> 16);
}

void red_pon64(red_bytes *b, uint64_t v)
{
	red_pon32(b, (uint32_t)v);
	red_pon32(b, (uint32_t)(v >> 32));
}

void red_pon_texto(red_bytes *b, const char *s)
{
	size_t n = strlen(s);

	n = n > 255 ? 255 : n;
	red_pon8(b, (unsigned)n);
	red_pon(b, s, n);
}

void red_quita(red_bytes *b, size_t n)
{
	if (n >= b->n) {
		b->n = 0;
		return;
	}
	if (n)
		memmove(b->d, b->d + n, b->n - n);
	b->n -= n;
}

void red_suelta(red_bytes *b)
{
	free(b->d);
	memset(b, 0, sizeof *b);
}

const unsigned char *red_lee(red_lector *l, size_t n)
{
	if (l->mal || l->n - l->i < n) {
		l->mal = 1;
		return NULL;
	}
	l->i += n;
	return l->d + l->i - n;
}

unsigned red_lee8(red_lector *l)
{
	const unsigned char *p = red_lee(l, 1);

	return p ? p[0] : 0u;
}

unsigned red_lee16(red_lector *l)
{
	const unsigned char *p = red_lee(l, 2);

	return p ? (unsigned)p[0] | (unsigned)p[1] << 8 : 0u;
}

uint32_t red_lee32(red_lector *l)
{
	const unsigned char *p = red_lee(l, 4);

	return p ? ee_u32(p) : 0u;
}

uint64_t red_lee64(red_lector *l)
{
	uint32_t bajo = red_lee32(l);

	return (uint64_t)red_lee32(l) << 32 | bajo;
}

void red_lee_texto(red_lector *l, char *s, size_t n, int utf8)
{
	size_t hay = red_lee8(l), i;
	const unsigned char *p = red_lee(l, hay);

	s[0] = 0;
	if (!p || hay >= n) {
		l->mal = 1;
		return;
	}
	for (i = 0; i < hay; i++)
		if (p[i] < 0x20 || p[i] == 0x7f || (!utf8 && p[i] >= 0x80 && p[i] < 0xa0)) {
			l->mal = 1;
			return;
		}
	memcpy(s, p, hay);
	s[hay] = 0;
}

int red_acabado(const red_lector *l)
{
	return !l->mal && l->i == l->n;
}

/* --------------------------------------------------------------- zocalos */

int red_arranca(void)
{
#ifdef _WIN32
	static int hecho;
	WSADATA datos;

	if (!hecho && WSAStartup(MAKEWORD(2, 2), &datos) != 0)
		return -1;
	hecho = 1;
#endif
	return 0;
}

int64_t ee_red_ahora(void)
{
#ifdef _WIN32
	return (int64_t)GetTickCount64();
#else
	struct timespec t;

	(void)clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
#endif
}

int red_ip(const char *t, uint32_t *ip)
{
	unsigned char b[4];
	int k, cifras;
	unsigned v;

	for (k = 0; k < 4; k++) {
		for (v = 0, cifras = 0; *t >= '0' && *t <= '9' && cifras < 3; t++, cifras++)
			v = v * 10u + (unsigned)(*t - '0');
		if (!cifras || v > 255u || *t != (k < 3 ? '.' : 0))
			return -1;
		t++;
		b[k] = (unsigned char)v;
	}
	memcpy(ip, b, 4);
	return 0;
}

int red_busca_ip(const char *nombre, uint32_t *ip)
{
	struct addrinfo pide, *lista = NULL;

	if (red_ip(nombre, ip) == 0)
		return 0;
	memset(&pide, 0, sizeof pide);
	pide.ai_family = AF_INET;
	pide.ai_socktype = SOCK_STREAM;
	if (getaddrinfo(nombre, NULL, &pide, &lista) != 0 || !lista)
		return -1;
	memcpy(ip, &((struct sockaddr_in *)lista->ai_addr)->sin_addr, 4);
	freeaddrinfo(lista);
	return 0;
}

void red_ip_texto(uint32_t ip, char texto[EE_RED_IP])
{
	unsigned char b[4];

	memcpy(b, &ip, 4);
	snprintf(texto, EE_RED_IP, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
}

int red_seria_esperar(void)
{
#ifdef _WIN32
	int e = WSAGetLastError();

	return e == WSAEWOULDBLOCK || e == WSAEINTR;
#else
	return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
#endif
}

int red_no_espera(red_zocalo z)
{
#ifdef _WIN32
	u_long uno = 1;

	return ioctlsocket(z, FIONBIO, &uno) == 0 ? 0 : -1;
#else
	int modo = fcntl(z, F_GETFL, 0);

	if (z >= FD_SETSIZE)
		return -1;
	(void)fcntl(z, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
	{
		int uno = 1; /* en Mac no hay MSG_NOSIGNAL: sin esto, mandar a quien se ha ido acaba el programa */

		(void)setsockopt(z, SOL_SOCKET, SO_NOSIGPIPE, &uno, sizeof uno);
	}
#endif
	return modo >= 0 && fcntl(z, F_SETFL, modo | O_NONBLOCK) == 0 ? 0 : -1;
#endif
}

void red_cierra_zocalo(red_zocalo z)
{
	if (z == RED_SIN_ZOCALO)
		return;
#ifdef _WIN32
	closesocket(z);
#else
	close(z);
#endif
}

static struct sockaddr_in direccion(uint32_t ip, int puerto)
{
	struct sockaddr_in d;

	memset(&d, 0, sizeof d);
	d.sin_family = AF_INET;
	d.sin_port = htons((uint16_t)puerto);
	memcpy(&d.sin_addr, &ip, 4);
	return d;
}

red_zocalo red_abre(uint32_t ip, int puerto, int udp, int *real)
{
	struct sockaddr_in d = direccion(ip, puerto);
	red_largo largo = sizeof d;
	red_zocalo z = socket(AF_INET, udp ? SOCK_DGRAM : SOCK_STREAM, 0);
	int uno = 1;

	if (z == RED_SIN_ZOCALO)
		return z;
#ifdef _WIN32
	/* en Windows SO_REUSEADDR dejaria que otro programa se quedara con el puerto */
	(void)setsockopt(z, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&uno, sizeof uno);
#else
	if (!udp)
		(void)setsockopt(z, SOL_SOCKET, SO_REUSEADDR, &uno, sizeof uno);
#endif
	if (red_no_espera(z) != 0 || bind(z, (struct sockaddr *)&d, sizeof d) != 0 ||
		(!udp && listen(z, 8) != 0) || getsockname(z, (struct sockaddr *)&d, &largo) != 0) {
		red_cierra_zocalo(z);
		return RED_SIN_ZOCALO;
	}
	if (real)
		*real = ntohs(d.sin_port);
	return z;
}

static void sin_demora(red_zocalo z)
{
	int uno = 1;

	(void)setsockopt(z, IPPROTO_TCP, TCP_NODELAY, (const char *)&uno, sizeof uno);
}

red_zocalo red_acepta(red_zocalo escucha)
{
	red_zocalo z = accept(escucha, NULL, NULL);

	if (z == RED_SIN_ZOCALO)
		return z;
	if (red_no_espera(z) != 0) {
		red_cierra_zocalo(z);
		return RED_SIN_ZOCALO;
	}
	sin_demora(z);
	return z;
}

int red_enlace_conecta(red_enlace *e, uint32_t ip, int puerto)
{
	struct sockaddr_in d = direccion(ip, puerto);

	e->z = socket(AF_INET, SOCK_STREAM, 0);
	if (e->z == RED_SIN_ZOCALO)
		return -1;
	if (red_no_espera(e->z) != 0) {
		red_enlace_cierra(e);
		return -1;
	}
	sin_demora(e->z);
	e->conectando = 1;
	if (connect(e->z, (struct sockaddr *)&d, sizeof d) == 0) {
		e->conectando = 0;
		return 0;
	}
#ifdef _WIN32
	if (WSAGetLastError() == WSAEWOULDBLOCK)
#else
	if (errno == EINPROGRESS || errno == EINTR)
#endif
		return 0;
	red_enlace_cierra(e);
	return -1;
}

/* Mira si ya ha conectado: 1 si si, -1 si ha fallado. */
static int ha_conectado(red_zocalo z)
{
	struct timeval nada = { 0, 0 };
	fd_set escribe, falla;
	int e = 0;
	red_largo n = sizeof e;

	FD_ZERO(&escribe);
	FD_ZERO(&falla);
	FD_SET(z, &escribe);
	FD_SET(z, &falla);
	if (select((int)z + 1, NULL, &escribe, &falla, &nada) <= 0)
		return 0;
	if (getsockopt(z, SOL_SOCKET, SO_ERROR, (char *)&e, &n) != 0 || e)
		return -1;
	return FD_ISSET(z, &escribe) ? 1 : -1;
}

void red_enlace_termina(red_enlace *e)
{
	int k = e->conectando ? ha_conectado(e->z) : 1;

	if (k < 0)
		e->roto = 1;
	if (k > 0)
		e->conectando = 0;
}

void red_enlace_mueve(red_enlace *e)
{
	size_t recibido = 0;

	red_quita(&e->entra, e->leido);
	e->leido = 0;
	if (e->via && !e->roto)
		red_relay_mueve_enlace(e);
	if (e->z == RED_SIN_ZOCALO || e->roto)
		return;
	red_enlace_termina(e);
	if (e->roto || e->conectando)
		return;
	while (e->sale.n) {
		size_t tanda = e->sale.n > 65536 ? 65536 : e->sale.n;
		int k = (int)send(e->z, (const char *)e->sale.d, tanda, MSG_NOSIGNAL);

		if (k < 0 && !red_seria_esperar())
			e->roto = 1; /* aun puede haber algo que leer: por que nos ha echado */
		if (k <= 0)
			break;
		red_quita(&e->sale, (size_t)k);
	}
	/* no mas de esto cada vez, para que uno solo no ocupe todo el tiempo */
	while (recibido < (1u << 20)) {
		unsigned char *p = red_hueco(&e->entra, 16384);
		int k = (int)recv(e->z, (char *)p, 16384, 0);

		e->entra.n -= 16384 - (size_t)(k > 0 ? k : 0);
		if (k == 0 || (k < 0 && !red_seria_esperar()))
			e->roto = 1;
		if (k <= 0)
			break;
		recibido += (size_t)k;
	}
}

void red_enlace_manda(red_enlace *e, int tipo, const void *cuerpo, size_t n)
{
	if ((e->z == RED_SIN_ZOCALO && !e->via) || e->roto)
		return;
	red_pon32(&e->sale, (uint32_t)n + 1u);
	red_pon8(&e->sale, (unsigned)tipo);
	red_pon(&e->sale, cuerpo, n);
}

int red_enlace_mensaje(red_enlace *e, red_lector *l)
{
	const unsigned char *d = e->entra.d + e->leido;
	size_t largo, hay = e->entra.n - e->leido;
	int tipo;

	memset(l, 0, sizeof *l);
	if (hay < 5)
		return 0;
	largo = ee_u32(d);
	tipo = d[4];
	/* se mira antes de esperar al resto: nadie nos hace guardar lo que no toca */
	if (largo < 1 || !red_tope(tipo) || largo > red_tope(tipo))
		return -1;
	if (hay - 4 < largo)
		return 0;
	l->d = d + 5;
	l->n = largo - 1;
	return tipo;
}

void red_enlace_hecho(red_enlace *e, const red_lector *l)
{
	e->leido += l->n + 5;
}

void red_enlace_no_mas(red_enlace *e)
{
	if (e->via)
		red_relay_no_mas(e);
	if (e->z != RED_SIN_ZOCALO)
#ifdef _WIN32
		(void)shutdown(e->z, SD_SEND);
#else
		(void)shutdown(e->z, SHUT_WR);
#endif
}

void red_enlace_cierra(red_enlace *e)
{
	if (e->via)
		red_relay_suelta(e);
	red_cierra_zocalo(e->z);
	e->z = RED_SIN_ZOCALO;
	e->conectando = 0;
	e->leido = 0;
	red_suelta(&e->entra);
	red_suelta(&e->sale);
}

void red_espera_a(const red_zocalo *z, const int *escribe, int n, int ms)
{
	struct timeval t = { ms / 1000, ms % 1000 * 1000 };
	fd_set lee, manda;
	int mayor = -1, k;

	FD_ZERO(&lee);
	FD_ZERO(&manda);
	for (k = 0; k < n; k++) {
		if (z[k] == RED_SIN_ZOCALO)
			continue;
		FD_SET(z[k], &lee);
		if (escribe[k])
			FD_SET(z[k], &manda);
		mayor = (int)z[k] > mayor ? (int)z[k] : mayor;
	}
	if (mayor >= 0)
		(void)select(mayor + 1, &lee, &manda, NULL, &t);
#ifdef _WIN32
	else
		Sleep((DWORD)ms); /* select no espera si no hay ninguno */
#else
	else
		(void)select(0, NULL, NULL, NULL, &t);
#endif
}
