/* SPDX-License-Identifier: GPL-3.0-only */
/* Partidas por el relay: pedir la sala o canjear el codigo, y repartir los bytes de cada enlace; ver
 * red-relay.h. */
#include "red-relay.h"

#include "ee/ee.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* El relay corta a quien pasa de 30 mensajes por segundo: aqui no se pasa de 20. Ademas, lo que se junta en
 * un mensaje cuenta una sola vez en la cuota. */
#define ENTRE_MENSAJES 50
#define MENSAJE_ANFITRION 48000u
#define MENSAJE_INVITADO 2048u
#define PREGUNTA_MS 30000
#define SILENCIO_MS 75000
#define ABRE_MS 20000
#define COLA_SALIDA (128u << 10)
#define COLA_CANAL (4u << 20)
#define CANALES (EE_SK_TEAMS + 8)

#define A_VARIOS 255 /* un trozo para varios canales: cuantos, cuales y lo que se les dice */
enum { AVISO_ENTRA = 1, AVISO_SALE, AVISO_CODIGO, PIDE_CODIGO, CIERRA_PUERTA };
enum { PIDE = 0, SALUDA, DENTRO, ACABADO };
enum { LIBRE = 0, ESPERA_SITIO, ENLAZADO, SOLTADO };

typedef struct {
	int estado, numero;
	int cerrado;           /* el otro ya no esta */
	int despide;           /* cuando salga lo suyo, fuera */
	red_bytes entra, sale;
} canal;

struct red_relay {
	red_relay_url url;
	int anfitrion, fase, motivo;
	int64_t ahora, movido, desde, oido, mandado, preguntado, pedido;
	char codigo[EE_RED_CODIGO], token[200], clave[25];
	int64_t caduca;
	red_flujo *f;
	red_bytes entra, sale, mensaje;
	int tipo;              /* del mensaje a medias */
	int renueva, puerta, turno;
	canal c[CANALES];      /* en un invitado, solo el 0 */
};

/* --------------------------------------------------------------- direccion */

static int letra_de_nombre(int c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.';
}

int red_relay_lee_url(const char *t, red_relay_url *u, char *error, size_t n)
{
	size_t k = 0;
	int claro = 0;

	memset(u, 0, sizeof *u);
	snprintf(error, n, "La direcci\xf3n del relay no vale: tiene que ser como https://relay.ejemplo.com");
	if (strncmp(t, "https://", 8) == 0)
		t += 8;
	else if (strncmp(t, "wss://", 6) == 0)
		t += 6;
	else if (strncmp(t, "http://", 7) == 0)
		t += 7, claro = 1;
	else if (strncmp(t, "ws://", 5) == 0)
		t += 5, claro = 1;
	/* empieza por letra o cifra: tambien se le pasa a otro programa */
	if (!letra_de_nombre((unsigned char)*t) || *t == '-' || *t == '.')
		return -1;
	for (; letra_de_nombre((unsigned char)*t) && k + 1 < sizeof u->host; t++)
		u->host[k++] = *t;
	u->puerto = claro ? 80 : 443;
	if (*t == ':') {
		for (u->puerto = 0, t++; *t >= '0' && *t <= '9' && u->puerto < 100000; t++)
			u->puerto = u->puerto * 10 + (*t - '0');
		if (u->puerto < 1 || u->puerto > 65535)
			return -1;
	}
	for (k = 0; *t && k + 1 < sizeof u->ruta; t++) {
		if (!(letra_de_nombre((unsigned char)*t) || *t == '_' || *t == '~' || (*t == '/')) || (!k && *t != '/'))
			return -1;
		u->ruta[k++] = *t;
	}
	if (*t)
		return -1;
	while (k && u->ruta[k - 1] == '/')
		u->ruta[--k] = 0;
	u->seguro = !claro;
	error[0] = 0;
	return 0;
}

/* ----------------------------------------------------------------- abrirlo */

static void acaba(red_relay *r, int motivo)
{
	int k;

	if (r->fase == ACABADO)
		return;
	r->fase = ACABADO;
	r->motivo = motivo;
	red_flujo_cierra(r->f);
	r->f = NULL;
	for (k = 0; k < CANALES; k++)
		r->c[k].cerrado = 1;
}

/* Abre una conexion y deja la peticion lista para salir. */
static void pide(red_relay *r, int fase)
{
	char texto[1024], cuerpo[16] = "", host[140];
	unsigned char azar[16];
	int motivo = EE_RED_RELAY_NO;

	red_flujo_cierra(r->f);
	r->f = NULL;
	r->entra.n = r->sale.n = 0;
	r->fase = fase;
	snprintf(host, sizeof host, r->url.puerto == (r->url.seguro ? 443 : 80) ? "%s" : "%s:%d", r->url.host,
		r->url.puerto);
	if (fase == PIDE) {
		if (!r->anfitrion)
			snprintf(cuerpo, sizeof cuerpo, "%s", r->codigo);
		snprintf(texto, sizeof texto, "POST %s/%s HTTP/1.1\r\nHost: %s\r\nContent-Type: text/plain\r\n"
			"Content-Length: %u\r\nConnection: close\r\n\r\n%s", r->url.ruta, r->anfitrion ? "salas" : "canje",
			host, (unsigned)strlen(cuerpo), cuerpo);
	} else {
		if (red_azar(azar, sizeof azar) != 0) {
			acaba(r, EE_RED_RELAY_NO);
			return;
		}
		red_ws_clave(azar, r->clave);
		snprintf(texto, sizeof texto, "GET %s/ws HTTP/1.1\r\nHost: %s\r\nUpgrade: websocket\r\n"
			"Connection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: %s\r\n"
			"Authorization: Bearer %s\r\n\r\n", r->url.ruta, host, r->clave, r->token);
		memset(r->token, 0, sizeof r->token); /* solo vale una vez */
	}
	red_pon(&r->sale, texto, strlen(texto));
	memset(texto, 0, sizeof texto);
	r->f = red_flujo_abre(r->url.host, r->url.puerto, r->url.seguro, &motivo);
	if (!r->f)
		acaba(r, motivo);
}

red_relay *red_relay_abre(const char *url, const char *codigo, char *error, size_t n)
{
	red_relay_url u;
	red_relay *r;

	if (red_relay_lee_url(url, &u, error, n) != 0)
		return NULL;
	r = ee_calloc(1, sizeof *r);
	r->url = u;
	r->anfitrion = codigo == NULL;
	if (codigo && ee_red_lee_codigo(codigo, r->codigo) != 0) {
		snprintf(error, n, "Ese c\xf3" "digo no vale: tiene que ser como J7KP-4Q");
		free(r);
		return NULL;
	}
	pide(r, PIDE);
	return r;
}

/* La respuesta a la peticion. */
static void lee_token(red_relay *r, int cerrada)
{
	char cuerpo[1024];
	size_t cabecera;
	int estado = red_http_respuesta(r->entra.d, r->entra.n, cerrada, cuerpo, sizeof cuerpo, &cabecera);

	if (!estado)
		return;
	if (estado == 200 || estado == 201) {
		size_t k = strncmp(cuerpo, "token ", 6) == 0 ? strcspn(cuerpo + 6, " \r\n") : 0, i;

		for (i = 0; i < k && cuerpo[6 + i] > 32 && cuerpo[6 + i] < 127; i++)
			;
		if (k && i == k && k < sizeof r->token) {
			memcpy(r->token, cuerpo + 6, k);
			r->token[k] = 0;
			memset(cuerpo, 0, sizeof cuerpo);
			memset(r->entra.d, 0, r->entra.n);
			pide(r, SALUDA);
			return;
		}
	}
	acaba(r, estado == 404 && !r->anfitrion ? EE_RED_RELAY_CODIGO :
		estado == 429 || estado == 503 ? EE_RED_RELAY_LLENO : EE_RED_RELAY_NO);
}

static void lee_saludo(red_relay *r, int cerrada)
{
	char cuerpo[256], valor[64], acepta[29];
	size_t cabecera;
	int estado = red_http_respuesta(r->entra.d, r->entra.n, cerrada, cuerpo, sizeof cuerpo, &cabecera);

	if (!estado)
		return;
	red_ws_acepta(r->clave, acepta);
	/* 404: la sala se ha cerrado mientras tanto */
	if (estado != 101 || red_http_cabecera(r->entra.d, r->entra.n, "sec-websocket-accept", valor,
		sizeof valor) != 0 || strcmp(valor, acepta) != 0) {
		acaba(r, estado == 404 ? EE_RED_RELAY_CODIGO : estado == 503 || estado == 429 ? EE_RED_RELAY_LLENO :
			EE_RED_RELAY_NO);
		return;
	}
	red_quita(&r->entra, cabecera);
	r->fase = DENTRO;
	r->preguntado = r->pedido = r->ahora;
}

/* ------------------------------------------------------------------ canales */

static canal *el_canal(red_relay *r, int numero)
{
	int k;

	for (k = 0; k < CANALES; k++)
		if (r->c[k].estado != LIBRE && r->c[k].numero == numero)
			return &r->c[k];
	return NULL;
}

static void libera(canal *c)
{
	red_suelta(&c->entra);
	red_suelta(&c->sale);
	memset(c, 0, sizeof *c);
}

/* Lo que dice el relay por el canal 0. -1 si no se entiende. */
static int lee_aviso(red_relay *r, const unsigned char *d, size_t n)
{
	canal *c;
	int k;

	if (n == 2 && d[0] == AVISO_ENTRA && d[1] && !el_canal(r, d[1])) {
		for (k = 0; k < CANALES && r->c[k].estado != LIBRE; k++)
			;
		if (k == CANALES) {
			/* no cabe: que lo eche */
			unsigned char fuera[5] = { 0, 2, 0, AVISO_SALE, d[1] };

			return red_ws_pon(&r->sale, RED_WS_BINARIO, fuera, sizeof fuera);
		}
		r->c[k].estado = ESPERA_SITIO;
		r->c[k].numero = d[1];
		return 0;
	}
	if (n == 2 && d[0] == AVISO_SALE) {
		c = el_canal(r, d[1]);
		if (c)
			c->cerrado = 1;
		if (c && c->estado != ENLAZADO)
			libera(c);
		return 0;
	}
	if (n > 3 && n < 3 + 16 && d[0] == AVISO_CODIGO) {
		char texto[16];

		memcpy(texto, d + 3, n - 3);
		texto[n - 3] = 0;
		r->caduca = r->ahora + (int64_t)(d[1] | d[2] << 8) * 1000;
		r->pedido = 0;
		return ee_red_lee_codigo(texto, r->codigo);
	}
	return -1;
}

static int reparte(red_relay *r, const unsigned char *d, size_t n)
{
	size_t i, largo;

	if (!r->anfitrion) {
		if (r->c[0].estado == ENLAZADO)
			red_pon(&r->c[0].entra, d, n);
		return r->c[0].entra.n > COLA_CANAL ? -1 : 0;
	}
	for (i = 0; i < n; i += 3 + largo) {
		canal *c;

		if (n - i < 3 || n - i - 3 < (largo = d[i + 1] | (size_t)d[i + 2] << 8) || !largo)
			return -1;
		if (!d[i]) {
			if (lee_aviso(r, d + i + 3, largo) != 0)
				return -1;
			continue;
		}
		c = el_canal(r, d[i]);
		if (!c || c->estado == SOLTADO || c->despide || c->cerrado)
			continue;
		red_pon(&c->entra, d + i + 3, largo);
		if (c->entra.n > COLA_CANAL)
			c->cerrado = c->despide = 1; /* nadie lo esta leyendo */
	}
	return 0;
}

static void lee_tramas(red_relay *r)
{
	const unsigned char *d;
	size_t n, leido = 0;
	int op, fin;
	long k;

	while (r->fase == DENTRO &&
		(k = red_ws_trama(r->entra.d + leido, r->entra.n - leido, &op, &fin, &d, &n)) != 0) {
		if (k < 0) {
			acaba(r, EE_RED_RELAY_NO);
			return;
		}
		leido += (size_t)k;
		if (op == RED_WS_PING) {
			(void)red_ws_pon(&r->sale, RED_WS_PONG, d, n);
			continue;
		}
		if (op == RED_WS_PONG)
			continue;
		if (op == RED_WS_CIERRE) {
			acaba(r, EE_RED_CORTE);
			return;
		}
		/* un mensaje nuevo no empieza con otro a medias, ni sigue uno que no ha empezado */
		if ((op == RED_WS_SIGUE) != (r->tipo != 0) || r->mensaje.n + n > (1u << 20)) {
			acaba(r, EE_RED_RELAY_NO);
			return;
		}
		if (op)
			r->tipo = op;
		red_pon(&r->mensaje, d, n);
		if (!fin)
			continue;
		/* de texto solo contesta "ee!" */
		if (r->tipo == RED_WS_BINARIO && reparte(r, r->mensaje.d, r->mensaje.n) != 0) {
			acaba(r, EE_RED_RELAY_NO);
			return;
		}
		r->mensaje.n = 0;
		r->tipo = 0;
	}
	red_quita(&r->entra, leido);
}

static void pon_trozo(red_bytes *b, int numero, const void *d, size_t n)
{
	red_pon8(b, (unsigned)numero);
	red_pon16(b, (unsigned)n);
	red_pon(b, d, n);
}

/* Lo que es igual para varios (los turnos) va una vez, y el relay lo copia. */
static void pon_comunes(red_relay *r, red_bytes *b, size_t cabe)
{
	unsigned char quien[CANALES + 1];
	int i, k;

	for (i = 0; i < CANALES; i++) {
		canal *c = &r->c[i];
		size_t n = c->sale.n, cuantos = 0;

		if (c->estado == LIBRE || c->cerrado || !n)
			continue;
		for (k = i; k < CANALES; k++)
			if (r->c[k].estado != LIBRE && !r->c[k].cerrado && r->c[k].sale.n == n &&
				memcmp(r->c[k].sale.d, c->sale.d, n) == 0)
				quien[++cuantos] = (unsigned char)r->c[k].numero;
		if (cuantos < 2 || b->n + n + cuantos + 32 > cabe)
			continue;
		quien[0] = (unsigned char)cuantos;
		red_pon8(b, A_VARIOS);
		red_pon16(b, (unsigned)(n + cuantos + 1));
		red_pon(b, quien, cuantos + 1);
		red_pon(b, c->sale.d, n);
		for (k = 1; k <= (int)cuantos; k++)
			el_canal(r, quien[k])->sale.n = 0;
	}
}

/* Un mensaje con lo que haya, si toca. 1 si lo ha habido. */
static int junta(red_relay *r, int sin_esperar)
{
	red_bytes b = { NULL, 0, 0 };
	size_t cabe = r->anfitrion ? MENSAJE_ANFITRION : MENSAJE_INVITADO, n;
	int k, hay;

	if (r->fase != DENTRO || (!sin_esperar && (r->ahora - r->mandado < ENTRE_MENSAJES || r->sale.n > COLA_SALIDA)))
		return 0;
	if (!r->anfitrion) {
		n = r->c[0].sale.n < cabe ? r->c[0].sale.n : cabe;
		red_pon(&b, r->c[0].sale.d, n);
		red_quita(&r->c[0].sale, n);
	} else {
		if (r->renueva || r->puerta) {
			unsigned char que = (unsigned char)(r->puerta ? CIERRA_PUERTA : PIDE_CODIGO);

			pon_trozo(&b, 0, &que, 1);
			r->renueva = r->puerta = 0;
		}
		pon_comunes(r, &b, cabe);
		for (k = 0; k < CANALES; k++) {
			canal *c = &r->c[(r->turno + k) % CANALES];

			if (c->estado == LIBRE)
				continue;
			if (c->cerrado)
				c->sale.n = 0;
			n = b.n + 16 >= cabe ? 0 : cabe - b.n - 16;
			n = c->sale.n < n ? c->sale.n : n;
			if (n) {
				pon_trozo(&b, c->numero, c->sale.d, n);
				red_quita(&c->sale, n);
			}
			if (c->despide && !c->sale.n && b.n + 5 <= cabe + 16) {
				unsigned char fuera[2] = { AVISO_SALE, (unsigned char)c->numero };

				if (c->despide == 1)
					pon_trozo(&b, 0, fuera, 2);
				c->despide = 2;
			}
			if (c->estado == SOLTADO && !c->sale.n)
				libera(c);
		}
		r->turno = (r->turno + 1) % CANALES; /* que no empiece siempre el mismo */
	}
	hay = b.n > 0;
	if (hay) {
		if (red_ws_pon(&r->sale, RED_WS_BINARIO, b.d, b.n) != 0)
			acaba(r, EE_RED_RELAY_NO);
		r->mandado = r->ahora;
	}
	red_suelta(&b);
	return hay;
}

static void manda(red_relay *r)
{
	while (r->f && r->sale.n) {
		int k = red_flujo_manda(r->f, r->sale.d, r->sale.n);

		if (k <= 0)
			break; /* si se ha roto, lo dira al recibir: puede quedar algo por leer */
		red_quita(&r->sale, (size_t)k);
	}
}

/* ----------------------------------------------------------------- moverlo */

void red_relay_mueve(red_relay *r, int64_t ahora)
{
	size_t recibido = 0;
	int k = 0;

	r->ahora = ahora;
	/* si el juego ha estado parado (cargando), ese rato no cuenta como silencio del otro */
	if (r->movido && ahora - r->movido > 1000)
		r->oido += ahora - r->movido;
	r->movido = ahora;
	if (!r->desde)
		r->desde = r->oido = ahora;
	if (r->fase == ACABADO)
		return;
	if (r->fase == DENTRO && ahora - r->preguntado > PREGUNTA_MS) {
		(void)red_ws_pon(&r->sale, RED_WS_TEXTO, "ee?", 3);
		r->preguntado = ahora;
	}
	(void)junta(r, 0);
	manda(r);
	while (r->f && recibido < (1u << 20)) {
		unsigned char *p = red_hueco(&r->entra, 16384);

		k = red_flujo_recibe(r->f, p, 16384);
		r->entra.n -= 16384 - (size_t)(k > 0 ? k : 0);
		if (k <= 0)
			break;
		recibido += (size_t)k;
	}
	if (recibido)
		r->oido = ahora;
	if (r->fase == PIDE || r->fase == SALUDA) {
		int antes = r->fase;

		if (k < 0 && !r->entra.n) {
			acaba(r, red_flujo_motivo(r->f));
			return;
		}
		if (r->entra.n)
			(antes == PIDE ? lee_token : lee_saludo)(r, k < 0);
		if (r->fase != DENTRO) {
			if (ahora - r->desde > ABRE_MS)
				acaba(r, EE_RED_RELAY_NO);
			return;
		}
	}
	lee_tramas(r);
	if (r->fase != DENTRO)
		return;
	if (k < 0 || ahora - r->oido > SILENCIO_MS)
		acaba(r, EE_RED_CORTE);
}

int red_relay_dentro(const red_relay *r) { return r->fase == DENTRO; }
int red_relay_motivo(const red_relay *r) { return r->fase == ACABADO ? r->motivo : EE_RED_BIEN; }

const char *red_relay_codigo(const red_relay *r, int64_t ahora, int *segundos)
{
	int64_t quedan = (r->caduca - ahora) / 1000;

	if (segundos)
		*segundos = quedan > 0 ? (int)quedan : 0;
	return r->fase == DENTRO && r->anfitrion && quedan > 0 ? r->codigo : "";
}

void red_relay_renueva(red_relay *r)
{
	if (r->fase != DENTRO || !r->anfitrion || (r->pedido && r->ahora - r->pedido < 10000))
		return;
	r->pedido = r->ahora;
	r->renueva = 1;
}

void red_relay_puerta(red_relay *r)
{
	r->puerta = 1;
	r->caduca = 0;
}

int red_relay_acepta(red_relay *r, red_enlace *e)
{
	int k;

	for (k = 0; k < CANALES; k++)
		if (r->c[k].estado == ESPERA_SITIO) {
			r->c[k].estado = ENLAZADO;
			e->z = RED_SIN_ZOCALO;
			e->via = r;
			e->canal = k;
			return 1;
		}
	return 0;
}

void red_relay_enlaza(red_relay *r, red_enlace *e)
{
	r->c[0].estado = ENLAZADO;
	r->c[0].numero = 1;
	e->via = r;
	e->canal = 0;
	e->conectando = 1;
}

void red_relay_mueve_enlace(red_enlace *e)
{
	canal *c = &e->via->c[e->canal];

	if (e->via->fase == PIDE || e->via->fase == SALUDA)
		return;
	e->conectando = 0;
	red_pon(&e->entra, c->entra.d, c->entra.n);
	c->entra.n = 0;
	if (c->cerrado) {
		e->roto = 1;
		return;
	}
	if (c->sale.n < COLA_SALIDA) {
		red_pon(&c->sale, e->sale.d, e->sale.n);
		e->sale.n = 0;
	}
}

void red_relay_no_mas(red_enlace *e)
{
	canal *c = &e->via->c[e->canal];

	if (!c->despide)
		c->despide = 1;
}

void red_relay_suelta(red_enlace *e)
{
	canal *c = &e->via->c[e->canal];

	red_relay_no_mas(e);
	if (c->cerrado)
		libera(c);
	else
		c->estado = SOLTADO;
	e->via = NULL;
}

red_zocalo red_relay_zocalo(const red_relay *r, int *escribe)
{
	*escribe = r->f && (r->sale.n > 0 || red_flujo_por_salir(r->f));
	return r->f ? red_flujo_zocalo(r->f) : RED_SIN_ZOCALO;
}

void red_relay_cierra(red_relay *r)
{
	static const unsigned char bien[2] = { 1000 >> 8, 1000 & 255 };
	int k;

	if (!r)
		return;
	if (r->fase == DENTRO) {
		for (k = 0; k < 50 && junta(r, 1); k++)
			;
		(void)red_ws_pon(&r->sale, RED_WS_CIERRE, bien, 2);
		manda(r);
	}
	red_flujo_cierra(r->f);
	for (k = 0; k < CANALES; k++)
		libera(&r->c[k]);
	red_suelta(&r->entra);
	red_suelta(&r->sale);
	red_suelta(&r->mensaje);
	free(r);
}
