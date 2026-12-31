/* SPDX-License-Identifier: GPL-3.0-only */
/* Conexion cifrada de Windows, con su Schannel; ver red-cifrado.h. Se usa sobre el mismo zocalo que lo demas y
 * no WinHTTP, que trae su propio WebSocket y necesita hilos: asi solo cambia esto entre un sistema y otro. */
#if defined(_WIN32) && !defined(EE_CIFRADO_PROPIO)
#define SECURITY_WIN32
#include "red-cifrado.h"

#include "ee/ee.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <security.h>
#include <schannel.h>
#ifndef SCH_USE_STRONG_CRYPTO
#define SCH_USE_STRONG_CRYPTO 0x00400000
#endif

struct red_cifrado {
	red_enlace e;          /* el zocalo; de el solo se usa como se conecta */
	int motivo;
	char host[128];
	CredHandle cred;
	CtxtHandle ctx;
	int hay_cred, hay_ctx, saludado, acabado;
	SecPkgContext_StreamSizes medidas;
	red_bytes crudo;       /* recibido y sin descifrar */
	red_bytes claro;       /* descifrado y sin entregar */
	red_bytes sale;        /* cifrado y sin mandar */
};

static int saca(red_cifrado *f)
{
	while (f->sale.n) {
		int k = red_zocalo_manda(f->e.z, f->sale.d, f->sale.n);

		if (k <= 0)
			return k;
		red_quita(&f->sale, (size_t)k);
	}
	return 0;
}

static int abre(red_cifrado *f, const char *host, int puerto)
{
	struct addrinfo pide, *lista = NULL, *a;
	SCHANNEL_CRED c;
	char servicio[8];
	int rc = -1;

	memset(&pide, 0, sizeof pide);
	pide.ai_family = AF_INET;
	pide.ai_socktype = SOCK_STREAM;
	snprintf(servicio, sizeof servicio, "%d", puerto);
	if (getaddrinfo(host, servicio, &pide, &lista) != 0)
		return -1;
	for (a = lista; a && rc != 0; a = a->ai_next) {
		uint32_t ip;

		memcpy(&ip, &((struct sockaddr_in *)a->ai_addr)->sin_addr, 4);
		rc = red_enlace_conecta(&f->e, ip, puerto);
	}
	freeaddrinfo(lista);
	if (rc != 0)
		return -1;
	memset(&c, 0, sizeof c);
	c.dwVersion = SCHANNEL_CRED_VERSION;
	c.grbitEnabledProtocols = SP_PROT_TLS1_2_CLIENT;
	/* AUTO: Windows comprueba la cadena, las fechas y el nombre antes de dar el saludo por bueno */
	c.dwFlags = SCH_CRED_AUTO_CRED_VALIDATION | SCH_CRED_NO_DEFAULT_CREDS | SCH_USE_STRONG_CRYPTO;
	if (AcquireCredentialsHandleA(NULL, (char *)UNISP_NAME_A, SECPKG_CRED_OUTBOUND, NULL, &c, NULL, NULL,
		&f->cred, NULL) != SEC_E_OK) {
		f->motivo = EE_RED_RELAY_TLS;
		return -1;
	}
	f->hay_cred = 1;
	snprintf(f->host, sizeof f->host, "%s", host);
	return 0;
}

/* Un paso del saludo con lo que haya en `crudo`. 1 si se ha gastado algo o ha acabado, 0 si falta, -1. */
static int saluda(red_cifrado *f)
{
	const DWORD pide = ISC_REQ_SEQUENCE_DETECT | ISC_REQ_REPLAY_DETECT | ISC_REQ_CONFIDENTIALITY |
		ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_STREAM;
	SecBuffer dentro[2], fuera[1];
	SecBufferDesc di = { SECBUFFER_VERSION, 2, dentro }, df = { SECBUFFER_VERSION, 1, fuera };
	DWORD da = 0;
	SECURITY_STATUS s;

	if (f->hay_ctx && !f->crudo.n)
		return 0;
	dentro[0].BufferType = SECBUFFER_TOKEN;
	dentro[0].pvBuffer = f->crudo.d;
	dentro[0].cbBuffer = (unsigned long)f->crudo.n;
	dentro[1].BufferType = SECBUFFER_EMPTY;
	dentro[1].pvBuffer = NULL;
	dentro[1].cbBuffer = 0;
	fuera[0].BufferType = SECBUFFER_TOKEN;
	fuera[0].pvBuffer = NULL;
	fuera[0].cbBuffer = 0;
	s = InitializeSecurityContextA(&f->cred, f->hay_ctx ? &f->ctx : NULL, f->host, pide, 0, 0,
		f->hay_ctx ? &di : NULL, 0, &f->ctx, &df, &da, NULL);
	if (s == SEC_E_INCOMPLETE_MESSAGE)
		return 0;
	if (s == SEC_E_OK || s == SEC_I_CONTINUE_NEEDED) {
		if (fuera[0].pvBuffer)
			red_pon(&f->sale, fuera[0].pvBuffer, fuera[0].cbBuffer);
		if (!f->hay_ctx)
			red_quita(&f->crudo, f->crudo.n);
		else
			red_quita(&f->crudo, f->crudo.n - (dentro[1].BufferType == SECBUFFER_EXTRA ? dentro[1].cbBuffer : 0));
		f->hay_ctx = 1;
	}
	if (fuera[0].pvBuffer)
		FreeContextBuffer(fuera[0].pvBuffer);
	if (s == SEC_I_CONTINUE_NEEDED)
		return 1;
	if (s != SEC_E_OK || !(da & ISC_RET_CONFIDENTIALITY) ||
		QueryContextAttributesA(&f->ctx, SECPKG_ATTR_STREAM_SIZES, &f->medidas) != SEC_E_OK) {
		f->motivo = EE_RED_RELAY_TLS;
		return -1;
	}
	f->saludado = 1;
	return 1;
}

/* 1 si ya se puede hablar, 0 si aun no, -1 si no se va a poder. */
static int listo(red_cifrado *f)
{
	int k;

	red_enlace_termina(&f->e);
	if (f->e.roto || f->e.conectando)
		return f->e.roto ? -1 : 0;
	while (!f->saludado) {
		if (saca(f) < 0)
			return -1;
		k = saluda(f);
		if (k < 0)
			return -1;
		if (!k) {
			unsigned char *p = red_hueco(&f->crudo, 8192);

			k = red_zocalo_recibe(f->e.z, p, 8192);
			f->crudo.n -= 8192 - (size_t)(k > 0 ? k : 0);
			if (k <= 0)
				return k;
		}
	}
	return saca(f) < 0 ? -1 : 1;
}

int red_cifrado_manda(red_cifrado *f, const void *d, size_t n)
{
	SecBuffer b[4];
	SecBufferDesc desc = { SECBUFFER_VERSION, 4, b };
	unsigned char *p;
	size_t antes, todo;
	int k = listo(f);

	if (k <= 0)
		return k;
	if (!n || f->sale.n)
		return 0; /* aun no ha salido lo de antes */
	n = n > f->medidas.cbMaximumMessage ? f->medidas.cbMaximumMessage : n;
	antes = f->sale.n;
	todo = f->medidas.cbHeader + n + f->medidas.cbTrailer;
	p = red_hueco(&f->sale, todo);
	memcpy(p + f->medidas.cbHeader, d, n);
	b[0].BufferType = SECBUFFER_STREAM_HEADER;
	b[0].pvBuffer = p;
	b[0].cbBuffer = f->medidas.cbHeader;
	b[1].BufferType = SECBUFFER_DATA;
	b[1].pvBuffer = p + f->medidas.cbHeader;
	b[1].cbBuffer = (unsigned long)n;
	b[2].BufferType = SECBUFFER_STREAM_TRAILER;
	b[2].pvBuffer = p + f->medidas.cbHeader + n;
	b[2].cbBuffer = f->medidas.cbTrailer;
	b[3].BufferType = SECBUFFER_EMPTY;
	b[3].pvBuffer = NULL;
	b[3].cbBuffer = 0;
	if (EncryptMessage(&f->ctx, 0, &desc, 0) != SEC_E_OK) {
		f->sale.n = antes;
		return -1;
	}
	f->sale.n = antes + b[0].cbBuffer + b[1].cbBuffer + b[2].cbBuffer;
	return saca(f) < 0 ? -1 : (int)n;
}

/* Descifra un registro de `crudo`. 1 si ha podido, 0 si falta, -1 si se ha acabado. */
static int descifra(red_cifrado *f)
{
	SecBuffer b[4];
	SecBufferDesc desc = { SECBUFFER_VERSION, 4, b };
	SECURITY_STATUS s;
	size_t sobra = 0;
	int k;

	if (!f->crudo.n)
		return 0;
	memset(b, 0, sizeof b);
	b[0].BufferType = SECBUFFER_DATA;
	b[0].pvBuffer = f->crudo.d;
	b[0].cbBuffer = (unsigned long)f->crudo.n;
	for (k = 1; k < 4; k++)
		b[k].BufferType = SECBUFFER_EMPTY;
	s = DecryptMessage(&f->ctx, &desc, 0, NULL);
	if (s == SEC_E_INCOMPLETE_MESSAGE)
		return 0;
	if (s != SEC_E_OK)
		return -1; /* tambien si pide volver a saludar: no se hace */
	for (k = 0; k < 4; k++) {
		if (b[k].BufferType == SECBUFFER_DATA)
			red_pon(&f->claro, b[k].pvBuffer, b[k].cbBuffer);
		if (b[k].BufferType == SECBUFFER_EXTRA)
			sobra = b[k].cbBuffer;
	}
	red_quita(&f->crudo, f->crudo.n - sobra);
	return 1;
}

int red_cifrado_recibe(red_cifrado *f, void *d, size_t n)
{
	int k = listo(f);

	if (k <= 0)
		return k;
	while (!f->claro.n && !f->acabado) {
		unsigned char *p;

		k = descifra(f);
		if (k < 0)
			f->acabado = 1;
		if (k)
			continue;
		p = red_hueco(&f->crudo, 16384);
		k = red_zocalo_recibe(f->e.z, p, 16384);
		f->crudo.n -= 16384 - (size_t)(k > 0 ? k : 0);
		if (k < 0)
			f->acabado = 1;
		if (!k)
			return 0;
	}
	if (!f->claro.n)
		return -1;
	n = n < f->claro.n ? n : f->claro.n;
	memcpy(d, f->claro.d, n);
	red_quita(&f->claro, n);
	return (int)n;
}

int red_cifrado_por_salir(const red_cifrado *f) { return f->e.conectando || f->sale.n > 0; }
int red_cifrado_motivo(const red_cifrado *f) { return f->motivo; }
red_zocalo red_cifrado_zocalo(const red_cifrado *f) { return f->e.z; }

red_cifrado *red_cifrado_abre(const char *host, int puerto, int *motivo)
{
	red_cifrado *f = ee_calloc(1, sizeof *f);

	f->e.z = RED_SIN_ZOCALO;
	f->motivo = EE_RED_RELAY_NO;
	if (abre(f, host, puerto) == 0)
		return f;
	*motivo = f->motivo;
	red_cifrado_cierra(f);
	return NULL;
}

void red_cifrado_cierra(red_cifrado *f)
{
	if (f->saludado) {
		DWORD que = SCHANNEL_SHUTDOWN;
		SecBuffer b = { sizeof que, SECBUFFER_TOKEN, &que };
		SecBufferDesc desc = { SECBUFFER_VERSION, 1, &b };
		SecBuffer sale = { 0, SECBUFFER_TOKEN, NULL };
		SecBufferDesc ds = { SECBUFFER_VERSION, 1, &sale };
		DWORD da = 0;

		(void)ApplyControlToken(&f->ctx, &desc);
		(void)InitializeSecurityContextA(&f->cred, &f->ctx, f->host, ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_STREAM |
			ISC_REQ_CONFIDENTIALITY, 0, 0, NULL, 0, &f->ctx, &ds, &da, NULL);
		if (sale.pvBuffer) {
			red_pon(&f->sale, sale.pvBuffer, sale.cbBuffer);
			FreeContextBuffer(sale.pvBuffer);
		}
		(void)saca(f);
	}
	if (f->hay_ctx)
		DeleteSecurityContext(&f->ctx);
	if (f->hay_cred)
		FreeCredentialsHandle(&f->cred);
	red_suelta(&f->crudo);
	red_suelta(&f->claro);
	red_suelta(&f->sale);
	red_enlace_cierra(&f->e);
	free(f);
}

#else
typedef int red_cifrado_windows_no; /* un fichero no puede estar vacio */
#endif
