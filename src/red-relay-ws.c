/* SPDX-License-Identifier: GPL-3.0-only */
/* HTTP/1.1 y WebSocket del lado del cliente (RFC 9112 y RFC 6455); ver red-relay.h. */
#ifdef _WIN32
#define _CRT_RAND_S
#endif
#include "red-relay.h"

#include "ee/ee.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CABECERAS_MAX 16384u
#define TRAMA_MAX (1u << 20)

int red_azar(void *d, size_t n)
{
#ifdef _WIN32
	unsigned char *p = d;
	unsigned v;

	for (; n; n--) {
		if (rand_s(&v) != 0)
			return -1;
		*p++ = (unsigned char)(v >> 8);
	}
	return 0;
#else
	FILE *f = fopen("/dev/urandom", "rb");
	size_t k;

	if (!f)
		return -1;
	setvbuf(f, NULL, _IONBF, 0);
	k = fread(d, 1, n, f);
	fclose(f);
	return k == n ? 0 : -1;
#endif
}

/* ------------------------------------------------------------------ saludo */

static uint32_t gira(uint32_t v, int n)
{
	return v << n | v >> (32 - n);
}

/* SHA-1 (FIPS 180-4) de hasta 119 bytes. El RFC 6455 lo pide para reconocer a un servidor de WebSocket: no
 * protege nada. */
static void sha1(const char *s, unsigned char d[20])
{
	uint32_t h[5] = { 0x67452301u, 0xefcdab89u, 0x98badcfeu, 0x10325476u, 0xc3d2e1f0u }, w[80];
	unsigned char m[128] = { 0 };
	size_t n = strlen(s), largo = n + 9 <= 64 ? 64 : 128, b;
	int k;

	memcpy(m, s, n);
	m[n] = 0x80;
	m[largo - 2] = (unsigned char)(n * 8 >> 8);
	m[largo - 1] = (unsigned char)(n * 8);
	for (b = 0; b < largo; b += 64) {
		uint32_t v[5];

		memcpy(v, h, sizeof v);
		for (k = 0; k < 16; k++)
			w[k] = (uint32_t)m[b + 4 * k] << 24 | (uint32_t)m[b + 4 * k + 1] << 16 |
				(uint32_t)m[b + 4 * k + 2] << 8 | m[b + 4 * k + 3];
		for (; k < 80; k++)
			w[k] = gira(w[k - 3] ^ w[k - 8] ^ w[k - 14] ^ w[k - 16], 1);
		for (k = 0; k < 80; k++) {
			uint32_t f = k < 20 ? (v[1] & v[2]) | (~v[1] & v[3]) : k < 40 || k >= 60 ? v[1] ^ v[2] ^ v[3] :
				(v[1] & v[2]) | (v[1] & v[3]) | (v[2] & v[3]);
			uint32_t t = gira(v[0], 5) + f + v[4] + w[k] + (k < 20 ? 0x5a827999u : k < 40 ? 0x6ed9eba1u :
				k < 60 ? 0x8f1bbcdcu : 0xca62c1d6u);

			v[4] = v[3];
			v[3] = v[2];
			v[2] = gira(v[1], 30);
			v[1] = v[0];
			v[0] = t;
		}
		for (k = 0; k < 5; k++)
			h[k] += v[k];
	}
	for (k = 0; k < 20; k++)
		d[k] = (unsigned char)(h[k / 4] >> (24 - 8 * (k % 4)));
}

/* `s` recibe 4 * ((n + 2) / 3) letras y el cero. */
static void base64(const unsigned char *d, size_t n, char *s)
{
	static const char letra[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	size_t i;

	for (i = 0; i < n; i += 3) {
		uint32_t v = (uint32_t)d[i] << 16 | (i + 1 < n ? (uint32_t)d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);

		*s++ = letra[v >> 18];
		*s++ = letra[v >> 12 & 63];
		*s++ = i + 1 < n ? letra[v >> 6 & 63] : '=';
		*s++ = i + 2 < n ? letra[v & 63] : '=';
	}
	*s = 0;
}

void red_ws_clave(const unsigned char azar[16], char clave[25])
{
	base64(azar, 16, clave);
}

void red_ws_acepta(const char *clave, char acepta[29])
{
	char junto[64];
	unsigned char d[20];

	snprintf(junto, sizeof junto, "%.24s258EAFA5-E914-47DA-95CA-C5AB0DC85B11", clave);
	sha1(junto, d);
	base64(d, 20, acepta);
}

/* ------------------------------------------------------------------ tramas */

int red_ws_pon(red_bytes *b, int op, const void *d, size_t n)
{
	unsigned char mascara[4], *p;
	size_t i;

	if (red_azar(mascara, 4) != 0)
		return -1;
	red_pon8(b, 0x80u | (unsigned)op);
	if (n < 126) {
		red_pon8(b, 0x80u | (unsigned)n);
	} else if (n < 65536) {
		red_pon8(b, 0x80u | 126u);
		red_pon8(b, (unsigned)(n >> 8));
		red_pon8(b, (unsigned)(n & 255));
	} else {
		return -1; /* no se mandan tan largos */
	}
	red_pon(b, mascara, 4);
	p = red_hueco(b, n);
	for (i = 0; i < n; i++)
		p[i] = ((const unsigned char *)d)[i] ^ mascara[i & 3];
	return 0;
}

long red_ws_trama(const unsigned char *d, size_t hay, int *op, int *fin, const unsigned char **cuerpo, size_t *n)
{
	size_t cabe, k;

	if (hay < 2)
		return 0;
	*op = d[0] & 15;
	*fin = d[0] >> 7;
	*n = d[1] & 127;
	/* sin extensiones y sin enmascarar; las de control, cortas y enteras */
	if (d[0] & 0x70 || d[1] & 0x80 || (*op > RED_WS_BINARIO && *op < RED_WS_CIERRE) || *op > RED_WS_PONG ||
		(*op >= RED_WS_CIERRE && (!*fin || *n > 125)))
		return -1;
	cabe = *n == 126 ? 4 : *n == 127 ? 10 : 2;
	if (hay < cabe)
		return 0;
	if (cabe > 2)
		for (*n = 0, k = 2; k < cabe; k++) {
			if (*n > TRAMA_MAX)
				return -1;
			*n = *n << 8 | d[k];
		}
	if (*n > TRAMA_MAX)
		return -1;
	*cuerpo = d + cabe;
	return hay - cabe < *n ? 0 : (long)(cabe + *n);
}

/* -------------------------------------------------------------------- HTTP */

static int minuscula(int c)
{
	return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

/* Donde acaban las cabeceras, o 0. */
static size_t fin_de_cabeceras(const unsigned char *d, size_t hay)
{
	size_t i;

	for (i = 0; i + 4 <= hay; i++)
		if (memcmp(d + i, "\r\n\r\n", 4) == 0)
			return i + 4;
	return 0;
}

int red_http_cabecera(const unsigned char *d, size_t hay, const char *nombre, char *valor, size_t n)
{
	size_t fin = fin_de_cabeceras(d, hay), i = 0, k, largo = strlen(nombre);

	while (i < fin) {
		while (i < fin && d[i] != '\n')
			i++;
		i++;
		for (k = 0; k < largo && i + k < fin && minuscula(d[i + k]) == minuscula(nombre[k]); k++)
			;
		if (k < largo || i + k >= fin || d[i + k] != ':')
			continue;
		for (i += k + 1; i < fin && (d[i] == ' ' || d[i] == '\t'); i++)
			;
		for (k = 0; i < fin && d[i] != '\r' && d[i] != '\n'; i++)
			if (k + 1 < n)
				valor[k++] = (char)d[i];
		while (k && valor[k - 1] == ' ')
			k--;
		valor[k] = 0;
		return 0;
	}
	return -1;
}

int red_http_respuesta(const unsigned char *d, size_t hay, int cerrada, char *cuerpo, size_t caben, size_t *cabecera)
{
	size_t fin = fin_de_cabeceras(d, hay), n = 0, i;
	char valor[32];
	int estado;

	cuerpo[0] = 0;
	*cabecera = fin;
	if ((hay >= 5 && memcmp(d, "HTTP/", 5) != 0) || (!fin && hay > CABECERAS_MAX) || (!fin && cerrada))
		return -1;
	if (!fin)
		return 0;
	for (i = 5; i < fin && d[i] != ' '; i++)
		;
	for (estado = 0, n = 0, i++; i < fin && d[i] >= '0' && d[i] <= '9' && n < 4; i++, n++)
		estado = estado * 10 + (d[i] - '0');
	if (n != 3 || estado < 100)
		return -1;
	if (estado == 101)
		return estado;
	i = fin;
	n = 0;
	if (red_http_cabecera(d, hay, "transfer-encoding", valor, sizeof valor) == 0) {
		for (;;) {
			size_t trozo = 0;
			int cifras = 0;

			for (; i < hay && cifras < 6; i++, cifras++) {
				int c = minuscula(d[i]), v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;

				if (v < 0)
					break;
				trozo = trozo * 16 + (size_t)v;
			}
			while (i < hay && d[i] != '\n')
				i++;
			if (i >= hay)
				return cerrada ? -1 : 0;
			i++;
			if (!cifras)
				return -1;
			if (!trozo)
				return estado;
			if (hay - i < trozo + 2)
				return cerrada ? -1 : 0;
			if (n + trozo + 1 > caben)
				return -1;
			memcpy(cuerpo + n, d + i, trozo);
			cuerpo[n += trozo] = 0;
			i += trozo + 2;
		}
	}
	if (red_http_cabecera(d, hay, "content-length", valor, sizeof valor) == 0) {
		n = (size_t)strtoul(valor, NULL, 10);
		if (n + 1 > caben)
			return -1;
		if (hay - fin < n)
			return cerrada ? -1 : 0;
	} else {
		n = hay - fin;
		if (n + 1 > caben)
			return -1;
		if (!cerrada)
			return 0;
	}
	memcpy(cuerpo, d + fin, n);
	cuerpo[n] = 0;
	return estado;
}
