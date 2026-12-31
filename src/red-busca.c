/* SPDX-License-Identifier: GPL-3.0-only */
/* Encontrar partidas en la red: quien busca pregunta por difusion UDP y cada anfitrion le
 * contesta a el. Nadie anuncia nada si no se le pregunta. */
#define _DEFAULT_SOURCE
#include "red-interno.h"

#include "ee/ee.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
typedef socklen_t red_largo;
#else
typedef int red_largo;
#endif

enum { PREGUNTA = 1, RESPUESTA = 2 };
/* La pregunta ocupa mas que la respuesta: contestar no sirve para inundar a un tercero. */
#define PAQUETE 256
#define MAPA_TEXTO 96
#define PREGUNTA_MS 1000
#define OLVIDA_MS 4000
#define PARTIDAS_MAX 64
#define REDES_MAX 16

struct ee_red_busca {
	red_zocalo z;
	int puerto;
	uint32_t solo;     /* a donde preguntar, o 0: a cada red */
	uint32_t senal;    /* para no creerse respuestas a preguntas de otro */
	int64_t ultima;
	ee_red_partida lista[PARTIDAS_MAX];
	size_t n;
};

typedef struct {
	uint32_t ip, difusion;
} red_local;

static size_t redes(red_local *r, size_t max)
{
	size_t n = 0;
#ifdef _WIN32
	INTERFACE_INFO info[REDES_MAX];
	DWORD hay = 0, k;
	SOCKET z;

	if (red_arranca() != 0 || (z = socket(AF_INET, SOCK_DGRAM, 0)) == INVALID_SOCKET)
		return 0;
	if (WSAIoctl(z, SIO_GET_INTERFACE_LIST, NULL, 0, info, sizeof info, &hay, NULL, NULL) == 0)
		for (k = 0; k < hay / sizeof info[0] && n < max; k++) {
			uint32_t ip, mascara;

			if (!(info[k].iiFlags & IFF_UP) || (info[k].iiFlags & IFF_LOOPBACK))
				continue;
			memcpy(&ip, &info[k].iiAddress.AddressIn.sin_addr, 4);
			memcpy(&mascara, &info[k].iiNetmask.AddressIn.sin_addr, 4);
			if (!ip)
				continue;
			r[n].ip = ip;
			r[n++].difusion = ip | ~mascara;
		}
	closesocket(z);
#else
	struct ifaddrs *todas = NULL, *a;

	if (getifaddrs(&todas) != 0)
		return 0;
	for (a = todas; a && n < max; a = a->ifa_next) {
		if (!a->ifa_addr || a->ifa_addr->sa_family != AF_INET || !(a->ifa_flags & IFF_UP) ||
			(a->ifa_flags & IFF_LOOPBACK))
			continue;
		memcpy(&r[n].ip, &((struct sockaddr_in *)(void *)a->ifa_addr)->sin_addr, 4);
		r[n].difusion = 0;
		if ((a->ifa_flags & IFF_BROADCAST) && a->ifa_broadaddr)
			memcpy(&r[n].difusion, &((struct sockaddr_in *)(void *)a->ifa_broadaddr)->sin_addr, 4);
		n++;
	}
	freeifaddrs(todas);
#endif
	return n;
}

size_t ee_red_direcciones(char (*ip)[EE_RED_IP], size_t max)
{
	red_local r[REDES_MAX];
	size_t n = redes(r, REDES_MAX), k;

	n = n > max ? max : n;
	for (k = 0; k < n; k++)
		red_ip_texto(r[k].ip, ip[k]);
	return n;
}

int ee_red_lee_codigo(const char *texto, char codigo[EE_RED_CODIGO])
{
	int n = 0;

	for (; *texto; texto++) {
		int c = *texto >= 'a' && *texto <= 'z' ? *texto - 32 : *texto;

		if (c == ' ' || c == '-')
			continue;
		if (n == 7 || !strchr("23456789ABCDEFGHJKMNPQRSTUVWXYZ", c))
			return -1;
		if (n == 4)
			codigo[n++] = '-';
		codigo[n++] = (char)c;
	}
	codigo[n] = 0;
	return n == 7 ? 0 : -1;
}

int ee_red_lee_direccion(const char *texto, char ip[EE_RED_IP], int *puerto)
{
	char copia[32], *dos;
	uint32_t numero;
	size_t n;
	long p;

	while (*texto == ' ')
		texto++;
	n = strlen(texto);
	while (n && texto[n - 1] == ' ')
		n--;
	if (!n || n >= sizeof copia)
		return -1;
	memcpy(copia, texto, n);
	copia[n] = 0;
	dos = strchr(copia, ':');
	if (dos) {
		*dos++ = 0;
		if (!*dos || strspn(dos, "0123456789") != strlen(dos) || strlen(dos) > 5)
			return -1;
		p = strtol(dos, NULL, 10);
		if (p < 1 || p > 65535)
			return -1;
		*puerto = (int)p;
	}
	if (red_ip(copia, &numero) != 0)
		return -1;
	red_ip_texto(numero, ip);
	return 0;
}

/* ------------------------------------------------------------- anfitrion */

red_zocalo red_anuncia(uint32_t ip, int puerto)
{
	return red_abre(ip, puerto, 1, NULL);
}

static void cabeza(red_bytes *b, int que, uint32_t senal)
{
	red_pon(b, RED_MAGIA, 4);
	red_pon16(b, EE_RED_VERSION);
	red_pon8(b, (unsigned)que);
	red_pon32(b, senal);
}

void red_anuncia_atiende(red_zocalo z, const ee_red_sala *s, int puerto, int empezada)
{
	unsigned char d[PAQUETE + 1];
	struct sockaddr_in de;
	int veces, k, personas = 0;

	if (z == RED_SIN_ZOCALO)
		return;
	for (veces = 0; veces < 32; veces++) {
		red_largo largo = sizeof de;
		int n = (int)recvfrom(z, (char *)d, sizeof d, 0, (struct sockaddr *)&de, &largo);
		red_bytes b = { NULL, 0, 0 };
		char mapa[MAPA_TEXTO];

		if (n < 0 && red_seria_esperar())
			return;
		if (n != PAQUETE || memcmp(d, RED_MAGIA, 4) != 0 || d[6] != PREGUNTA)
			continue; /* en Windows tambien llega aqui el aviso de que el otro ya no esta */
		for (personas = 0, k = 0; k < s->opciones.partida.jugadores; k++)
			personas += s->sitio[k].tipo == EE_RED_PERSONA;
		cabeza(&b, RESPUESTA, ee_u32(d + 7));
		red_pon16(&b, (unsigned)puerto);
		red_pon8(&b, (unsigned)personas);
		red_pon8(&b, (unsigned)s->opciones.partida.jugadores);
		red_pon8(&b, empezada != 0);
		red_pon_texto(&b, s->opciones.titulo);
		snprintf(mapa, sizeof mapa, "%.*s", MAPA_TEXTO - 1, s->opciones.partida.mapa);
		red_pon_texto(&b, mapa);
		(void)sendto(z, (const char *)b.d, b.n, 0, (struct sockaddr *)&de, sizeof de);
		red_suelta(&b);
	}
}

/* -------------------------------------------------------------- quien busca */

ee_red_busca *ee_red_busca_abre(const char *ip, int puerto, char *error, size_t n)
{
	ee_red_busca *b;
	uint32_t solo = 0, todas;
	int si = 1;

	if ((ip && red_ip(ip, &solo) != 0) || puerto < 1 || puerto > 65535) {
		snprintf(error, n, "la direcci\xf3n no vale");
		return NULL;
	}
	if (red_arranca() != 0) {
		snprintf(error, n, "este equipo no tiene red");
		return NULL;
	}
	b = ee_calloc(1, sizeof *b);
	(void)red_ip("0.0.0.0", &todas);
	b->z = red_abre(todas, 0, 1, NULL);
	if (b->z == RED_SIN_ZOCALO ||
		setsockopt(b->z, SOL_SOCKET, SO_BROADCAST, (const char *)&si, sizeof si) != 0) {
		snprintf(error, n, "no se puede preguntar a la red");
		ee_red_busca_cierra(b);
		return NULL;
	}
	b->solo = solo;
	b->puerto = puerto;
	b->senal = (uint32_t)(uintptr_t)b * 2654435761u;
	b->ultima = -PREGUNTA_MS;
	return b;
}

static void pregunta(ee_red_busca *b)
{
	red_local r[REDES_MAX];
	red_bytes p = { NULL, 0, 0 };
	struct sockaddr_in a;
	size_t n = 0, k;

	if (b->solo) {
		r[0].difusion = b->solo;
		n = 1;
	} else {
		n = redes(r, REDES_MAX);
	}
	cabeza(&p, PREGUNTA, b->senal);
	memset(red_hueco(&p, PAQUETE - p.n), 0, PAQUETE - 11);
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons((uint16_t)b->puerto);
	for (k = 0; k < n; k++) {
		if (!r[k].difusion)
			continue;
		memcpy(&a.sin_addr, &r[k].difusion, 4);
		(void)sendto(b->z, (const char *)p.d, p.n, 0, (struct sockaddr *)&a, sizeof a);
	}
	red_suelta(&p);
}

static void apunta(ee_red_busca *b, const ee_red_partida *p)
{
	size_t k;

	for (k = 0; k < b->n; k++)
		if (strcmp(b->lista[k].ip, p->ip) == 0 && b->lista[k].puerto == p->puerto)
			break;
	if (k == PARTIDAS_MAX)
		return;
	b->lista[k] = *p;
	b->n += k == b->n;
}

static void lee_respuesta(ee_red_busca *b, const unsigned char *d, size_t n, uint32_t ip,
		int64_t ahora)
{
	red_lector l = { d, n, 0, 0 };
	const unsigned char *magia = red_lee(&l, 4);
	ee_red_partida p;

	memset(&p, 0, sizeof p);
	p.version = (int)red_lee16(&l);
	if (!magia || memcmp(magia, RED_MAGIA, 4) != 0 || red_lee8(&l) != RESPUESTA ||
		red_lee32(&l) != b->senal || l.mal)
		return;
	p.puerto = (int)red_lee16(&l);
	p.personas = (int)red_lee8(&l);
	p.sitios = (int)red_lee8(&l);
	p.empezada = (int)red_lee8(&l);
	red_lee_texto(&l, p.titulo, sizeof p.titulo, 0);
	red_lee_texto(&l, p.mapa, sizeof p.mapa, 1);
	/* de otra version solo se cree lo primero */
	if (!p.puerto || (p.version == EE_RED_VERSION && (!red_acabado(&l) || p.sitios > EE_SK_TEAMS ||
		p.personas > p.sitios || p.empezada > 1)))
		return;
	red_ip_texto(ip, p.ip);
	p.vista = ahora;
	apunta(b, &p);
}

void ee_red_busca_atiende(ee_red_busca *b, int64_t ahora)
{
	unsigned char d[512];
	struct sockaddr_in de;
	size_t k, quedan = 0;
	int veces;

	if (ahora - b->ultima >= PREGUNTA_MS) {
		b->ultima = ahora;
		pregunta(b);
	}
	for (veces = 0; veces < 256; veces++) {
		red_largo largo = sizeof de;
		int n = (int)recvfrom(b->z, (char *)d, sizeof d, 0, (struct sockaddr *)&de, &largo);
		uint32_t ip;

		if (n < 0 && red_seria_esperar())
			break;
		if (n <= 0)
			continue;
		memcpy(&ip, &de.sin_addr, 4);
		lee_respuesta(b, d, (size_t)n, ip, ahora);
	}
	for (k = 0; k < b->n; k++)
		if (ahora - b->lista[k].vista <= OLVIDA_MS)
			b->lista[quedan++] = b->lista[k];
	b->n = quedan;
}

size_t ee_red_busca_lista(const ee_red_busca *b, const ee_red_partida **lista)
{
	*lista = b->lista;
	return b->n;
}

void ee_red_busca_cierra(ee_red_busca *b)
{
	if (!b)
		return;
	red_cierra_zocalo(b->z);
	free(b);
}
