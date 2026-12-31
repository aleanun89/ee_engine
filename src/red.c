/* SPDX-License-Identifier: GPL-3.0-only */
/* Una partida en red: el anfitrion, los que entran, la sala y los turnos. Ver ee/red.h. */
#include "red-relay.h"

#include "ee/caracter-ia.h"
#include "ee/ee.h"
#include "ee/escenario.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CONEXIONES (EE_SK_TEAMS + 8)  /* con los que aun no han saludado o se estan yendo */
#define LATIDO_MS 2000
#define LATIDO_RELAY_MS 8000         /* cada mensaje cuenta en la cuota del relay */
#define SALUDO_MS 10000               /* para decir quien es */
#define DESPEDIDA_MS 2000             /* para que le llegue por que se le echa */
#define CONECTA_MS 8000
#define AVISA_ESPERA_MS 700
#define VENTANA_MAX 60
#define HUELLAS 64
#define ORDENES_TURNO 64              /* de cada jugador; lo demas, al siguiente */
#define BYTES_TURNO 40000u
#define COLA_MAX (256u << 10)
#define CHARLAS 8                     /* mensajes cada CHARLA_MS */
#define CHARLA_MS 10000

enum { VACIA = 0, SIN_SALUDAR, DENTRO, SE_VA };

typedef struct {
	uint32_t turno; /* 0, ninguna */
	uint64_t huella;
} huella_de;

/* En el anfitrion, cada uno de los demas; en los demas, la 0 es el anfitrion. */
typedef struct {
	int estado, sitio;
	red_enlace e;
	int64_t desde, oido, dicho;
	int cargada;
	uint64_t inicio, mapa;
	uint32_t hecho;           /* turno que ha terminado */
	red_bytes cola;           /* sus ordenes sin repartir: largo y bytes de cada una */
	huella_de huellas[HUELLAS];
	int64_t charla;
	int charlas;
} conexion;

typedef struct {
	uint32_t numero;
	unsigned char *d;
	size_t n;
} turno;

struct ee_red {
	int anfitrion, fase, por_que, yo;
	int64_t ahora;
	ee_red_sala sala;
	int pasos, huella_cada, ventana, ms_paso, silencio_ms, atasco_ms, carga_ms;
	int (*civ_vale)(void *, const unsigned char *, size_t);
	void *civ_datos;
	uint64_t calculo;
	char nombre[EE_RED_NOMBRE];

	red_zocalo escucha, anuncio;
	red_relay *relay;         /* NULL en la red local */
	int latido_ms;
	int puerto;
	conexion con[CONEXIONES];

	ee_red_suceso *sucesos;
	size_t n_sucesos, de_suceso, caben_sucesos;

	/* turnos recibidos y sin jugar */
	turno *turnos;
	size_t n_turnos, de_turno, caben_turnos;
	int quedan;               /* pasos del turno que se esta jugando */
	uint32_t jugando, hecho;
	uint32_t recibido;        /* el ultimo turno que ha llegado */

	/* anfitrion */
	uint32_t emitido;
	int64_t siguiente, bloqueo, carga_desde;
	int64_t emision; /* cuando salio el ultimo turno */
	int cargada;
	uint64_t inicio, mapa;
	red_bytes cola;           /* las ordenes propias */
	red_bytes salen;          /* RED_COSA_SALE para el proximo turno */
	unsigned n_salen;
	huella_de huellas[HUELLAS];

	int parada;               /* quien ha parado, o -1 */
	unsigned espera;
	int sel[EE_SK_MAX_ENTITIES];
};

/* ---------------------------------------------------------------- comun */

void ee_red_normal(ee_red_config *c)
{
	memset(c, 0, sizeof *c);
	c->ip = "0.0.0.0";
	c->puerto = EE_RED_PUERTO;
	c->puerto_busca = EE_RED_PUERTO_BUSCA;
	c->nombre = "";
	c->pasos = 2;
	c->huella_cada = 25;
	c->ventana = 10;
	c->ms_paso = EE_RED_PASO_MS;
	c->silencio_ms = 30000;
	c->atasco_ms = 60000;
	c->carga_ms = 180000;
}

static void sucede(ee_red *r, int que, int quien, int motivo, const char *texto)
{
	ee_red_suceso *s;

	if (r->de_suceso == r->n_sucesos)
		r->de_suceso = r->n_sucesos = 0;
	/* de la sala basta el ultimo */
	if ((que == EE_RED_HAY_SALA || que == EE_RED_HAY_OPCIONES) && r->n_sucesos > r->de_suceso &&
		r->sucesos[r->n_sucesos - 1].que == que)
		return;
	if (r->n_sucesos == r->caben_sucesos) {
		r->caben_sucesos = r->caben_sucesos ? r->caben_sucesos * 2 : 16;
		r->sucesos = ee_realloc(r->sucesos, r->caben_sucesos * sizeof *r->sucesos);
	}
	s = &r->sucesos[r->n_sucesos++];
	memset(s, 0, sizeof *s);
	s->que = que;
	s->quien = quien;
	s->motivo = motivo;
	snprintf(s->texto, sizeof s->texto, "%s", texto ? texto : "");
}

int ee_red_sucede(ee_red *r, ee_red_suceso *s)
{
	if (r->de_suceso == r->n_sucesos)
		return 0;
	*s = r->sucesos[r->de_suceso++];
	return 1;
}

static void olvida_turnos(ee_red *r)
{
	while (r->de_turno < r->n_turnos)
		free(r->turnos[r->de_turno++].d);
	r->n_turnos = r->de_turno = 0;
}

static void acaba(ee_red *r, int motivo)
{
	if (r->fase == EE_RED_ACABADA)
		return;
	r->fase = EE_RED_ACABADA;
	r->por_que = motivo;
	olvida_turnos(r);
	sucede(r, EE_RED_SE_ACABA, -1, motivo, NULL);
}

static void manda(ee_red *r, conexion *c, int tipo, const void *d, size_t n)
{
	red_enlace_manda(&c->e, tipo, d, n);
	c->dicho = r->ahora;
}

static void a_todos(ee_red *r, int tipo, const void *d, size_t n)
{
	int k;

	for (k = 0; k < CONEXIONES; k++)
		if (r->con[k].estado == DENTRO)
			manda(r, &r->con[k], tipo, d, n);
}

static void cierra_conexion(conexion *c)
{
	red_enlace_cierra(&c->e);
	red_suelta(&c->cola);
	memset(c, 0, sizeof *c);
	c->e.z = RED_SIN_ZOCALO;
	c->sitio = -1;
}

/* Las huellas se guardan por turnos, para comparar cuando esten las dos. */
static huella_de *sitio_de_huella(const ee_red *r, huella_de *h, uint32_t cual)
{
	return &h[cual / (uint32_t)r->huella_cada % HUELLAS];
}

/* ------------------------------------------------------------- anfitrion */

static void manda_sala(ee_red *r)
{
	red_bytes b = { NULL, 0, 0 };
	int k;

	if (!r->anfitrion || r->fase != EE_RED_EN_SALA)
		return;
	red_pon8(&b, 0);
	red_pon_sala(&b, &r->sala);
	for (k = 0; k < CONEXIONES; k++)
		if (r->con[k].estado == DENTRO) {
			b.d[0] = (unsigned char)r->con[k].sitio;
			manda(r, &r->con[k], RED_SALA, b.d, b.n);
		}
	red_suelta(&b);
	sucede(r, EE_RED_HAY_SALA, -1, 0, NULL);
}

/* Le dice por que se va fuera. Se queda un momento para que le llegue. */
static void echa(ee_red *r, conexion *c, int motivo)
{
	unsigned char m = (unsigned char)motivo;
	int sitio = c->sitio;

	if (c->estado == VACIA || c->estado == SE_VA)
		return;
	if (motivo != EE_RED_SE_VA)
		manda(r, c, RED_FUERA, &m, 1);
	c->estado = SE_VA;
	c->desde = r->ahora;
	c->sitio = -1;
	red_suelta(&c->cola);
	if (sitio < 0)
		return;
	if (r->fase == EE_RED_EN_SALA) {
		char nombre[EE_RED_NOMBRE];
		red_bytes b = { NULL, 0, 0 };

		snprintf(nombre, sizeof nombre, "%s", r->sala.sitio[sitio].nombre);
		red_sitio_libre(&r->sala, sitio);
		red_pon8(&b, EE_RED_SALE_UNO);
		red_pon8(&b, (unsigned)sitio);
		red_pon8(&b, (unsigned)motivo);
		red_pon_texto(&b, nombre);
		a_todos(r, RED_AVISO, b.d, b.n);
		red_suelta(&b);
		sucede(r, EE_RED_SALE_UNO, sitio, motivo, nombre);
		manda_sala(r);
	} else if (r->fase != EE_RED_ACABADA) {
		/* en el mismo turno para todos */
		red_pon8(&r->salen, RED_COSA_SALE);
		red_pon8(&r->salen, (unsigned)sitio);
		red_pon8(&r->salen, (unsigned)motivo);
		r->n_salen++;
		if (r->parada == sitio)
			ee_red_pausa(r, 0);
	}
}

static int sitio_para_uno(const ee_red_sala *s)
{
	int k;

	for (k = 0; k < s->opciones.partida.jugadores; k++)
		if (s->sitio[k].tipo == EE_RED_LIBRE)
			return k;
	return -1;
}

static void saluda(ee_red *r, conexion *c, red_lector *l)
{
	const unsigned char *magia = red_lee(l, 4);
	unsigned version = red_lee16(l);
	char nombre[EE_RED_NOMBRE];
	red_bytes b = { NULL, 0, 0 };
	uint64_t calculo;
	int k;

	if (!magia || memcmp(magia, RED_MAGIA, 4) != 0) {
		echa(r, c, EE_RED_MAL_MENSAJE);
		return;
	}
	if (version != EE_RED_VERSION) {
		echa(r, c, EE_RED_OTRA_VERSION);
		return;
	}
	calculo = red_lee64(l);
	red_lee_texto(l, nombre, sizeof nombre, 0);
	k = sitio_para_uno(&r->sala);
	if (!red_acabado(l) || calculo != r->calculo || r->fase != EE_RED_EN_SALA || k < 0) {
		echa(r, c, !red_acabado(l) ? EE_RED_MAL_MENSAJE : calculo != r->calculo ?
			EE_RED_OTRO_CALCULO : r->fase != EE_RED_EN_SALA ? EE_RED_EMPEZADA : EE_RED_LLENA);
		return;
	}
	c->estado = DENTRO;
	c->sitio = k;
	red_sitio_libre(&r->sala, k);
	r->sala.sitio[k].tipo = EE_RED_PERSONA;
	red_nombre(r->sala.sitio[k].nombre, nombre);
	red_nombre_unico(&r->sala, k);
	red_pon8(&b, EE_RED_ENTRA_UNO);
	red_pon8(&b, (unsigned)k);
	red_pon8(&b, 0);
	red_pon_texto(&b, r->sala.sitio[k].nombre);
	a_todos(r, RED_AVISO, b.d, b.n);
	red_suelta(&b);
	sucede(r, EE_RED_ENTRA_UNO, k, 0, r->sala.sitio[k].nombre);
	manda_sala(r);
}

static int color_vale(ee_red_sala *s, int k, int color)
{
	int i;

	if (color < 0 || color >= EE_SK_TEAMS)
		return 0;
	for (i = 0; i < EE_SK_TEAMS; i++)
		if (i != k && s->sitio[i].color == color) {
			if (i < s->opciones.partida.jugadores && s->sitio[i].tipo == EE_RED_PERSONA)
				return 0;
			s->sitio[i].color = s->sitio[k].color;
		}
	s->sitio[k].color = color;
	return 1;
}

static int civ_admitida(const ee_red *r, const unsigned char *civ, size_t n)
{
	return red_civ_se_lee(civ, n) && r->civ_vale && r->civ_vale(r->civ_datos, civ, n) == 0;
}

static void pon_civ(ee_red_sitio *s, int al_azar, const unsigned char *civ, size_t n)
{
	s->civ_al_azar = al_azar;
	s->n_civ = al_azar ? 0 : n;
	if (s->n_civ)
		memcpy(s->civ, civ, n);
}

/* Cambia dos sitios, con quien los ocupa. */
static int muda(ee_red *r, int de, int a)
{
	ee_red_sitio s;
	int k;

	if (a < 0 || a >= r->sala.opciones.partida.jugadores || a == de ||
		r->sala.sitio[a].tipo == EE_RED_PERSONA)
		return 0;
	s = r->sala.sitio[a];
	r->sala.sitio[a] = r->sala.sitio[de];
	r->sala.sitio[de] = s;
	for (k = 0; k < CONEXIONES; k++)
		if (r->con[k].estado == DENTRO && r->con[k].sitio == de)
			r->con[k].sitio = a;
	if (r->yo == de)
		r->yo = a;
	return 1;
}

/* Lo que pide uno para su sitio. Un valor que no vale es un mensaje malo; uno que ya no se
 * puede dar, no: puede haberse cruzado con otro. */
static int atiende_peticion(ee_red *r, conexion *c, red_lector *l)
{
	unsigned que = red_lee8(l), v = 0;
	ee_red_sitio *s;
	char nombre[EE_RED_NOMBRE] = "";
	const unsigned char *civ = NULL;
	size_t n = 0;

	if (que == RED_PIDE_NOMBRE)
		red_lee_texto(l, nombre, sizeof nombre, 0);
	else
		v = red_lee8(l);
	if (que == RED_PIDE_CIV) {
		n = l->n - l->i;
		civ = red_lee(l, n);
		if (v > 1 || (v && n) || (n && !red_civ_se_lee(civ, n)))
			return -1;
	}
	if (!red_acabado(l) || que < RED_PIDE_NOMBRE || que > RED_PIDE_SITIO)
		return -1;
	if (r->fase != EE_RED_EN_SALA)
		return 0;
	s = &r->sala.sitio[c->sitio];
	switch (que) {
	case RED_PIDE_NOMBRE:
		red_nombre(s->nombre, nombre);
		red_nombre_unico(&r->sala, c->sitio);
		break;
	case RED_PIDE_COLOR:
		if (v >= EE_SK_TEAMS)
			return -1;
		(void)color_vale(&r->sala, c->sitio, (int)v);
		break;
	case RED_PIDE_BANDO:
		if (v > 4)
			return -1;
		s->bando = (int)v;
		break;
	case RED_PIDE_CIV:
		if (!n || civ_admitida(r, civ, n))
			pon_civ(s, (int)v, civ, n);
		break;
	case RED_PIDE_LISTO:
		if (v > 1)
			return -1;
		s->listo = v && s->comprobado == EE_RED_BIEN;
		break;
	default:
		(void)muda(r, c->sitio, (int)v);
		break;
	}
	manda_sala(r);
	return 0;
}

static void compara_huella(ee_red *r, conexion *c, uint32_t cual)
{
	const huella_de *mia = sitio_de_huella(r, r->huellas, cual);
	const huella_de *suya = sitio_de_huella(r, c->huellas, cual);

	if (mia->turno == cual && suya->turno == cual && mia->huella != suya->huella)
		echa(r, c, EE_RED_SEPARADA);
}

static int atiende_voy(ee_red *r, conexion *c, red_lector *l)
{
	uint32_t cual = red_lee32(l);

	if (r->fase != EE_RED_JUGANDO || cual != c->hecho + 1 || cual > r->emitido)
		return -1;
	c->hecho = cual;
	if (cual % (uint32_t)r->huella_cada == 0) {
		huella_de *h = sitio_de_huella(r, c->huellas, cual);

		h->huella = red_lee64(l);
		h->turno = cual;
	}
	if (!red_acabado(l))
		return -1;
	if (cual % (uint32_t)r->huella_cada == 0)
		compara_huella(r, c, cual);
	return 0;
}

/* Guarda una orden para el proximo turno. */
static int encola(red_bytes *cola, const unsigned char *d, size_t n)
{
	if (cola->n + n + 4 > COLA_MAX)
		return -1;
	red_pon32(cola, (uint32_t)n);
	red_pon(cola, d, n);
	return 0;
}

static void reparte_chat(ee_red *r, int quien, const char *texto)
{
	red_bytes b = { NULL, 0, 0 };

	red_pon8(&b, (unsigned)quien);
	red_pon_texto(&b, texto);
	a_todos(r, RED_CHAT, b.d, b.n);
	red_suelta(&b);
	sucede(r, EE_RED_HAY_CHAT, quien, 0, texto);
}

static void pon_parada(ee_red *r, int quien, int parada)
{
	unsigned char d[2];

	if (r->fase != EE_RED_JUGANDO || (r->parada >= 0) == (parada != 0))
		return;
	r->parada = parada ? quien : -1;
	r->siguiente = r->ahora;
	d[0] = (unsigned char)quien;
	d[1] = parada != 0;
	a_todos(r, RED_PAUSA, d, 2);
	sucede(r, EE_RED_HAY_PAUSA, quien, parada != 0, NULL);
}

/* 0 si vale; -1 si hay que cortar por mal mensaje; otro, ese motivo. */
static int del_que_entra(ee_red *r, conexion *c, int tipo, red_lector *l)
{
	char texto[EE_RED_CHAT];
	ee_orden o;
	unsigned v;

	if (c->estado == SIN_SALUDAR) {
		if (tipo != RED_HOLA)
			return -1;
		saluda(r, c, l);
		return 0;
	}
	switch (tipo) {
	case RED_PIDE: return atiende_peticion(r, c, l);
	case RED_COMPRUEBA: {
		uint32_t revision = red_lee32(l);

		v = red_lee8(l);
		if (!red_acabado(l) || v >= EE_RED_MOTIVOS)
			return -1;
		if (r->fase == EE_RED_EN_SALA && revision == r->sala.revision) {
			r->sala.sitio[c->sitio].comprobado = (int)v;
			if (v)
				r->sala.sitio[c->sitio].listo = 0;
			manda_sala(r);
		}
		return 0;
	}
	case RED_CARGADA:
		v = red_lee8(l);
		c->inicio = red_lee64(l);
		c->mapa = red_lee64(l);
		if (!red_acabado(l) || v > 1 || r->fase != EE_RED_CARGANDO || c->cargada)
			return -1;
		c->cargada = 1;
		return v ? 0 : EE_RED_NO_CARGA;
	case RED_ORDEN:
		if (r->fase != EE_RED_JUGANDO ||
			ee_orden_lee(l->d, l->n, &o, r->sel, EE_SK_MAX_ENTITIES) != l->n)
			return -1;
		return encola(&c->cola, l->d, l->n) == 0 ? 0 : EE_RED_INUNDA;
	case RED_VOY: return atiende_voy(r, c, l);
	case RED_ADIOS: return red_acabado(l) ? EE_RED_SE_VA : -1;
	case RED_LATIDO: return red_acabado(l) ? 0 : -1;
	case RED_PAUSA:
		v = red_lee8(l);
		if (!red_acabado(l) || v > 1)
			return -1;
		pon_parada(r, c->sitio, (int)v);
		return 0;
	case RED_CHAT:
		red_lee_texto(l, texto, sizeof texto, 0);
		if (!red_acabado(l))
			return -1;
		if (r->ahora - c->charla > CHARLA_MS) {
			c->charla = r->ahora;
			c->charlas = 0;
		}
		if (texto[0] && ++c->charlas <= CHARLAS)
			reparte_chat(r, c->sitio, texto);
		return 0;
	default: return -1;
	}
}

/* Pasa ordenes de una cola al turno. */
static unsigned reparte_cola(red_bytes *turno_, red_bytes *cola, int quien)
{
	size_t i = 0;
	unsigned n = 0;

	while (i < cola->n && n < ORDENES_TURNO) {
		size_t largo = ee_u32(cola->d + i);

		if (n && i + 4 + largo > BYTES_TURNO)
			break;
		red_pon8(turno_, (unsigned)quien);
		red_pon(turno_, cola->d + i + 4, largo);
		i += 4 + largo;
		n++;
	}
	red_quita(cola, i);
	return n;
}

static void apunta_turno(ee_red *r, uint32_t numero, const unsigned char *d, size_t n)
{
	turno *t;

	if (r->de_turno && r->de_turno == r->n_turnos)
		r->de_turno = r->n_turnos = 0;
	if (r->n_turnos == r->caben_turnos) {
		if (r->de_turno > r->n_turnos / 2) {
			memmove(r->turnos, r->turnos + r->de_turno,
				(r->n_turnos - r->de_turno) * sizeof *r->turnos);
			r->n_turnos -= r->de_turno;
			r->de_turno = 0;
		} else {
			r->caben_turnos = r->caben_turnos ? r->caben_turnos * 2 : 16;
			r->turnos = ee_realloc(r->turnos, r->caben_turnos * sizeof *r->turnos);
		}
	}
	t = &r->turnos[r->n_turnos++];
	t->numero = numero;
	t->n = n;
	t->d = ee_malloc(n ? n : 1);
	memcpy(t->d, d, n);
	r->recibido = numero;
}

static void emite_uno(ee_red *r)
{
	red_bytes b = { NULL, 0, 0 };
	unsigned n, sitio;
	int k;

	red_pon32(&b, ++r->emitido);
	red_pon16(&b, 0);
	n = r->n_salen;
	red_pon(&b, r->salen.d, r->salen.n);
	r->salen.n = 0;
	r->n_salen = 0;
	/* en el orden de los sitios: si dos chocan, no depende de quien llego antes */
	for (sitio = 0; sitio < EE_SK_TEAMS; sitio++) {
		if ((int)sitio == r->yo)
			n += reparte_cola(&b, &r->cola, r->yo);
		for (k = 0; k < CONEXIONES; k++)
			if (r->con[k].estado == DENTRO && r->con[k].sitio == (int)sitio)
				n += reparte_cola(&b, &r->con[k].cola, (int)sitio);
	}
	b.d[4] = (unsigned char)n;
	b.d[5] = (unsigned char)(n >> 8);
	a_todos(r, RED_TURNO, b.d, b.n);
	apunta_turno(r, r->emitido, b.d + 4, b.n - 4);
	red_suelta(&b);
}

/* Los que van demasiado atras para seguir. */
static unsigned atrasados(const ee_red *r)
{
	unsigned mascara = r->emitido - r->hecho >= (uint32_t)r->ventana && r->yo >= 0 ?
		1u << r->yo : 0u;
	int k;

	for (k = 0; k < CONEXIONES; k++)
		if (r->con[k].estado == DENTRO &&
			r->emitido - r->con[k].hecho >= (uint32_t)r->ventana)
			mascara |= 1u << r->con[k].sitio;
	return mascara;
}

static void pon_espera(ee_red *r, unsigned mascara)
{
	unsigned char m = (unsigned char)mascara;

	if (r->espera == mascara)
		return;
	r->espera = mascara;
	a_todos(r, RED_ESPERA, &m, 1);
}

static void emite(ee_red *r)
{
	int64_t periodo = (int64_t)r->pasos * r->ms_paso;
	unsigned atras = 0;
	int k;

	if (r->parada >= 0) {
		r->siguiente = r->emision = r->ahora;
		r->bloqueo = 0;
		pon_espera(r, 0);
		return;
	}
	while (r->ahora >= r->siguiente && !(atras = atrasados(r))) {
		emite_uno(r);
		r->emision = r->ahora;
		r->siguiente += periodo;
		if (r->ahora - r->siguiente > 500)
			r->siguiente = r->ahora; /* no se recupera de golpe lo perdido */
	}
	if (!atras) {
		r->bloqueo = 0;
		pon_espera(r, 0);
		return;
	}
	if (!r->bloqueo)
		r->bloqueo = r->ahora;
	if (r->ahora - r->bloqueo >= AVISA_ESPERA_MS && r->ms_paso)
		pon_espera(r, atras);
	/* quien va lento pero avanza no se echa: la partida va a su paso */
	if (r->ahora - r->emision >= r->atasco_ms)
		for (k = 0; k < CONEXIONES; k++)
			if (r->con[k].estado == DENTRO && (atras >> r->con[k].sitio & 1u))
				echa(r, &r->con[k], EE_RED_ATASCO);
}

/* Han cargado todos: se compara con lo que ha cargado el anfitrion y se empieza. */
static void mira_carga(ee_red *r)
{
	int k;

	for (k = 0; k < CONEXIONES; k++) {
		conexion *c = &r->con[k];

		if (c->estado != DENTRO)
			continue;
		if (r->cargada && c->cargada && (c->mapa != r->mapa || c->inicio != r->inicio))
			echa(r, c, c->mapa != r->mapa ? EE_RED_OTRO_MAPA : EE_RED_OTRO_INICIO);
		else if (!c->cargada && r->ahora - r->carga_desde > r->carga_ms)
			echa(r, c, EE_RED_ATASCO);
	}
	if (!r->cargada)
		return;
	for (k = 0; k < CONEXIONES; k++)
		if (r->con[k].estado == DENTRO && !r->con[k].cargada)
			return;
	r->fase = EE_RED_JUGANDO;
	r->siguiente = r->emision = r->ahora;
	a_todos(r, RED_INICIO, NULL, 0);
	sucede(r, EE_RED_HAY_INICIO, -1, 0, NULL);
}

static void recibe_nuevos(ee_red *r)
{
	int k;
	red_zocalo z;
	red_enlace e;

	/* hay sitio para todos los que deja entrar el relay, y para los que se estan yendo */
	for (k = 0; r->relay && k < CONEXIONES; k++) {
		if (r->con[k].estado != VACIA)
			continue;
		memset(&e, 0, sizeof e);
		if (!red_relay_acepta(r->relay, &e))
			break;
		cierra_conexion(&r->con[k]);
		r->con[k].e = e;
		r->con[k].estado = SIN_SALUDAR;
		r->con[k].desde = r->con[k].oido = r->con[k].dicho = r->ahora;
	}
	while ((z = red_acepta(r->escucha)) != RED_SIN_ZOCALO) {
		for (k = 0; k < CONEXIONES && r->con[k].estado != VACIA; k++)
			;
		if (k == CONEXIONES) {
			red_cierra_zocalo(z);
			continue;
		}
		cierra_conexion(&r->con[k]);
		r->con[k].e.z = z;
		r->con[k].estado = SIN_SALUDAR;
		r->con[k].desde = r->con[k].oido = r->con[k].dicho = r->ahora;
	}
}

static void atiende_conexion(ee_red *r, conexion *c)
{
	size_t antes = c->e.entra.n - c->e.leido;
	int64_t tope = r->fase == EE_RED_CARGANDO ? r->carga_ms : r->silencio_ms;
	red_lector l;
	int tipo, mal;

	red_enlace_mueve(&c->e);
	if (c->estado == SE_VA) {
		c->e.leido = c->e.entra.n; /* lo que diga ya no cuenta */
		if (!c->e.sale.n)
			red_enlace_no_mas(&c->e);
		if (c->e.roto || r->ahora - c->desde > DESPEDIDA_MS)
			cierra_conexion(c);
		return;
	}
	if (c->e.entra.n - c->e.leido != antes)
		c->oido = r->ahora;
	while ((c->estado == DENTRO || c->estado == SIN_SALUDAR) &&
		(tipo = red_enlace_mensaje(&c->e, &l)) != 0) {
		mal = tipo < 0 ? -1 : del_que_entra(r, c, tipo, &l);
		if (mal) {
			echa(r, c, mal < 0 ? EE_RED_MAL_MENSAJE : mal);
			return;
		}
		if (c->estado != VACIA)
			red_enlace_hecho(&c->e, &l);
	}
	if (c->estado != DENTRO && c->estado != SIN_SALUDAR)
		return;
	if (c->e.roto)
		echa(r, c, EE_RED_CORTE);
	else if (c->estado == SIN_SALUDAR ? r->ahora - c->desde > SALUDO_MS :
		r->ahora - c->oido > tope)
		echa(r, c, EE_RED_SILENCIO);
	else if (c->e.sale.n > RED_SALIDA_MAX)
		echa(r, c, EE_RED_ATASCO);
	else if (c->estado == DENTRO && r->ahora - c->dicho > r->latido_ms)
		manda(r, c, RED_LATIDO, NULL, 0);
}

/* 0 si ya no hay sala. Con la partida empezada, los demas salen como si se hubieran cortado. */
static int atiende_relay(ee_red *r)
{
	int motivo;

	red_relay_mueve(r->relay, r->ahora);
	motivo = red_relay_motivo(r->relay);
	if (r->fase != EE_RED_EN_SALA)
		return 1;
	if (motivo) {
		acaba(r, motivo == EE_RED_CORTE ? EE_RED_RELAY_NO : motivo);
		return 0;
	}
	if (!red_relay_codigo(r->relay, r->ahora, NULL)[0])
		red_relay_renueva(r->relay);
	return 1;
}

static void atiende_anfitrion(ee_red *r)
{
	int k;

	if (r->relay && !atiende_relay(r))
		return;
	recibe_nuevos(r);
	red_anuncia_atiende(r->anuncio, &r->sala, r->puerto, r->fase != EE_RED_EN_SALA);
	for (k = 0; k < CONEXIONES; k++)
		if (r->con[k].estado != VACIA)
			atiende_conexion(r, &r->con[k]);
	if (r->fase == EE_RED_CARGANDO)
		mira_carga(r);
	if (r->fase == EE_RED_JUGANDO)
		emite(r);
	for (k = 0; k < CONEXIONES; k++)
		if (r->con[k].estado != VACIA && r->con[k].e.sale.n)
			red_enlace_mueve(&r->con[k].e);
	if (r->relay)
		red_relay_mueve(r->relay, r->ahora);
}

/* ---------------------------------------------------------- los que entran */

static int del_anfitrion(ee_red *r, int tipo, red_lector *l)
{
	char texto[EE_RED_CHAT];
	unsigned v, quien, motivo;
	uint32_t numero;

	switch (tipo) {
	case RED_SALA: {
		static ee_red_sala nueva;
		uint32_t antes = r->fase == EE_RED_EN_SALA ? r->sala.revision : 0;

		quien = red_lee8(l);
		if (r->fase > EE_RED_EN_SALA || red_lee_sala(l, &nueva) != 0 || !red_acabado(l) ||
			(int)quien >= nueva.opciones.partida.jugadores ||
			nueva.sitio[quien].tipo != EE_RED_PERSONA)
			return -1;
		r->sala = nueva;
		r->yo = (int)quien;
		r->fase = EE_RED_EN_SALA;
		sucede(r, EE_RED_HAY_SALA, -1, 0, NULL);
		if (nueva.revision != antes)
			sucede(r, EE_RED_HAY_OPCIONES, -1, 0, NULL);
		return 0;
	}
	case RED_AVISO:
		v = red_lee8(l);
		quien = red_lee8(l);
		motivo = red_lee8(l);
		red_lee_texto(l, texto, EE_RED_NOMBRE, 0);
		if (!red_acabado(l) || (v != EE_RED_ENTRA_UNO && v != EE_RED_SALE_UNO) ||
			quien >= EE_SK_TEAMS || motivo >= EE_RED_MOTIVOS)
			return -1;
		sucede(r, (int)v, (int)quien, (int)motivo, texto);
		return 0;
	case RED_CARGA:
		r->pasos = (int)red_lee8(l);
		r->huella_cada = (int)red_lee16(l);
		r->ms_paso = (int)red_lee16(l);
		if (!red_acabado(l) || r->fase != EE_RED_EN_SALA || r->pasos < 1 || r->pasos > 20 ||
			r->huella_cada < 1 || r->ms_paso > 1000)
			return -1;
		r->fase = EE_RED_CARGANDO;
		sucede(r, EE_RED_HAY_CARGA, -1, 0, NULL);
		return 0;
	case RED_INICIO:
		if (!red_acabado(l) || r->fase != EE_RED_CARGANDO || !r->cargada)
			return -1;
		r->fase = EE_RED_JUGANDO;
		sucede(r, EE_RED_HAY_INICIO, -1, 0, NULL);
		return 0;
	case RED_TURNO:
		numero = red_lee32(l);
		/* el anfitrion no se adelanta mas que su ventana */
		if (l->mal || r->fase != EE_RED_JUGANDO || numero != r->recibido + 1 ||
			r->n_turnos - r->de_turno > VENTANA_MAX + 1)
			return -1;
		apunta_turno(r, numero, l->d + l->i, l->n - l->i);
		return 0;
	case RED_ESPERA:
		r->espera = red_lee8(l);
		return red_acabado(l) ? 0 : -1;
	case RED_PAUSA:
		quien = red_lee8(l);
		v = red_lee8(l);
		if (!red_acabado(l) || quien >= EE_SK_TEAMS || v > 1)
			return -1;
		r->parada = v ? (int)quien : -1;
		sucede(r, EE_RED_HAY_PAUSA, (int)quien, (int)v, NULL);
		return 0;
	case RED_CHAT:
		quien = red_lee8(l);
		red_lee_texto(l, texto, sizeof texto, 0);
		if (!red_acabado(l) || quien >= EE_SK_TEAMS)
			return -1;
		sucede(r, EE_RED_HAY_CHAT, (int)quien, 0, texto);
		return 0;
	case RED_LATIDO: return red_acabado(l) ? 0 : -1;
	case RED_FUERA:
		v = red_lee8(l);
		if (!red_acabado(l) || !v || v >= EE_RED_MOTIVOS)
			return -1;
		return (int)v;
	default: return -1;
	}
}

static void atiende_cliente(ee_red *r)
{
	conexion *c = &r->con[0];
	size_t antes = c->e.entra.n - c->e.leido;
	int conectaba = c->e.conectando;
	int64_t tope = r->fase == EE_RED_CARGANDO ? r->carga_ms : r->silencio_ms;
	red_lector l;
	int tipo, mal;

	if (!c->desde)
		c->desde = c->oido = c->dicho = r->ahora;
	if (r->relay)
		red_relay_mueve(r->relay, r->ahora);
	red_enlace_mueve(&c->e);
	if (conectaba && !c->e.conectando)
		c->oido = r->ahora;
	if (c->e.entra.n - c->e.leido != antes)
		c->oido = r->ahora;
	while (r->fase != EE_RED_ACABADA && (tipo = red_enlace_mensaje(&c->e, &l)) != 0) {
		mal = tipo < 0 ? -1 : del_anfitrion(r, tipo, &l);
		if (mal) {
			acaba(r, mal < 0 ? EE_RED_MAL_MENSAJE : mal);
			break;
		}
		red_enlace_hecho(&c->e, &l);
	}
	if (r->fase == EE_RED_ACABADA) {
		red_enlace_cierra(&c->e);
		return;
	}
	if (c->e.roto || (c->e.conectando && !r->relay && r->ahora - c->desde > CONECTA_MS)) {
		int motivo = r->relay ? red_relay_motivo(r->relay) : EE_RED_BIEN;

		acaba(r, r->fase != EE_RED_CONECTANDO ? EE_RED_CORTE : motivo && motivo != EE_RED_CORTE ? motivo :
			EE_RED_NO_CONECTA);
	} else if (!c->e.conectando && r->ahora - c->oido > tope) {
		acaba(r, EE_RED_SILENCIO);
	} else if (!c->e.conectando && r->ahora - c->dicho > r->latido_ms && r->yo >= 0) {
		manda(r, c, RED_LATIDO, NULL, 0);
	}
	if (r->fase == EE_RED_ACABADA)
		red_enlace_cierra(&c->e);
	else if (c->e.sale.n)
		red_enlace_mueve(&c->e);
	if (r->relay)
		red_relay_mueve(r->relay, r->ahora);
}

/* ------------------------------------------------------- abrir y cerrar */

static ee_red *nueva(const ee_red_config *c)
{
	ee_red *r = ee_calloc(1, sizeof *r);
	int k;

	for (k = 0; k < CONEXIONES; k++) {
		r->con[k].e.z = RED_SIN_ZOCALO;
		r->con[k].sitio = -1;
	}
	r->escucha = r->anuncio = RED_SIN_ZOCALO;
	r->yo = r->parada = -1;
	r->latido_ms = c->relay ? LATIDO_RELAY_MS : LATIDO_MS;
	r->pasos = c->pasos < 1 ? 1 : c->pasos > 20 ? 20 : c->pasos;
	r->huella_cada = c->huella_cada < 1 ? 1 : c->huella_cada > 60000 ? 60000 : c->huella_cada;
	r->ventana = c->ventana < 1 ? 1 : c->ventana > VENTANA_MAX ? VENTANA_MAX : c->ventana;
	r->ms_paso = c->ms_paso < 0 ? 0 : c->ms_paso > 1000 ? 1000 : c->ms_paso;
	r->silencio_ms = c->silencio_ms;
	r->atasco_ms = c->atasco_ms;
	r->carga_ms = c->carga_ms;
	r->civ_vale = c->civ_vale;
	r->civ_datos = c->civ_datos;
	r->calculo = c->calculo ? c->calculo : ee_red_calculo();
	red_nombre(r->nombre, c->nombre);
	return r;
}

ee_red *ee_red_crea(const ee_red_config *c, const ee_red_opciones *o, char *error, size_t n)
{
	uint32_t ip;
	ee_red *r;

	if (!red_opciones_valen(o)) {
		snprintf(error, n, "las opciones de la partida no valen");
		return NULL;
	}
	if (!c->relay && (red_ip(c->ip, &ip) != 0 || c->puerto < 0 || c->puerto > 65535)) {
		snprintf(error, n, "la direcci\xf3n no vale");
		return NULL;
	}
	if (red_arranca() != 0) {
		snprintf(error, n, "este equipo no tiene red");
		return NULL;
	}
	r = nueva(c);
	if (c->relay && (r->relay = red_relay_abre(c->relay, NULL, error, n)) == NULL) {
		ee_red_cierra(r);
		return NULL;
	}
	if (!c->relay)
		r->escucha = red_abre(ip, c->puerto, 0, &r->puerto);
	if (!c->relay && r->escucha == RED_SIN_ZOCALO) {
		snprintf(error, n, "no se puede escuchar en el puerto %d: puede que lo use otra partida",
			c->puerto);
		ee_red_cierra(r);
		return NULL;
	}
	if (!c->relay && c->puerto_busca > 0 && c->puerto_busca <= 65535)
		r->anuncio = red_anuncia(ip, c->puerto_busca);
	r->anfitrion = 1;
	r->fase = EE_RED_EN_SALA;
	r->yo = 0;
	red_sala_vacia(&r->sala, o);
	r->sala.sitio[0].tipo = EE_RED_PERSONA;
	r->sala.sitio[0].listo = 1;
	snprintf(r->sala.sitio[0].nombre, EE_RED_NOMBRE, "%s", r->nombre);
	sucede(r, EE_RED_HAY_SALA, -1, 0, NULL);
	sucede(r, EE_RED_HAY_OPCIONES, -1, 0, NULL);
	return r;
}

ee_red *ee_red_entra(const ee_red_config *c, char *error, size_t n)
{
	red_bytes b = { NULL, 0, 0 };
	uint32_t ip;
	ee_red *r;

	if (!c->relay && (red_ip(c->ip, &ip) != 0 || c->puerto < 1 || c->puerto > 65535)) {
		snprintf(error, n, "la direcci\xf3n no vale");
		return NULL;
	}
	if (red_arranca() != 0) {
		snprintf(error, n, "este equipo no tiene red");
		return NULL;
	}
	r = nueva(c);
	r->fase = EE_RED_CONECTANDO;
	if (c->relay) {
		r->relay = red_relay_abre(c->relay, c->codigo ? c->codigo : "", error, n);
		if (!r->relay) {
			ee_red_cierra(r);
			return NULL;
		}
		red_relay_enlaza(r->relay, &r->con[0].e);
	} else if (red_enlace_conecta(&r->con[0].e, ip, c->puerto) != 0) {
		acaba(r, EE_RED_NO_CONECTA);
		return r;
	}
	r->con[0].estado = DENTRO;
	red_pon(&b, RED_MAGIA, 4);
	red_pon16(&b, EE_RED_VERSION);
	red_pon64(&b, r->calculo);
	red_pon_texto(&b, r->nombre);
	red_enlace_manda(&r->con[0].e, RED_HOLA, b.d, b.n);
	red_suelta(&b);
	return r;
}

void ee_red_cierra(ee_red *r)
{
	unsigned char m = EE_RED_SE_VA;
	int k;

	if (!r)
		return;
	for (k = 0; k < CONEXIONES; k++) {
		conexion *c = &r->con[k];

		if (c->estado == DENTRO && !c->e.conectando) {
			red_enlace_manda(&c->e, r->anfitrion ? RED_FUERA : RED_ADIOS, &m, r->anfitrion ? 1 : 0);
			red_enlace_mueve(&c->e);
			red_enlace_no_mas(&c->e);
		}
		cierra_conexion(c);
	}
	red_relay_cierra(r->relay);
	red_cierra_zocalo(r->escucha);
	red_cierra_zocalo(r->anuncio);
	olvida_turnos(r);
	free(r->turnos);
	free(r->sucesos);
	red_suelta(&r->cola);
	red_suelta(&r->salen);
	free(r);
}

void ee_red_atiende(ee_red *r, int64_t ahora_ms)
{
	r->ahora = ahora_ms > 0 ? ahora_ms : 1;
	if (r->fase == EE_RED_ACABADA)
		return;
	if (r->anfitrion)
		atiende_anfitrion(r);
	else
		atiende_cliente(r);
}

void ee_red_espera(ee_red *r, int ms)
{
	red_zocalo z[CONEXIONES + 3];
	int escribe[CONEXIONES + 3], k;

	if (!r) {
		red_espera_a(NULL, NULL, 0, ms);
		return;
	}
	for (k = 0; k < CONEXIONES; k++) {
		z[k] = r->con[k].e.z;
		escribe[k] = r->con[k].e.conectando || r->con[k].e.sale.n > 0;
	}
	z[k] = r->escucha;
	escribe[k++] = 0;
	z[k] = r->anuncio;
	escribe[k++] = 0;
	if (r->relay) {
		z[k] = red_relay_zocalo(r->relay, &escribe[k]);
		k++;
	}
	red_espera_a(z, escribe, k, ms);
}

int ee_red_fase(const ee_red *r) { return r->fase; }
int ee_red_anfitrion(const ee_red *r) { return r->anfitrion; }
int ee_red_yo(const ee_red *r) { return r->yo; }

int ee_red_conectados(const ee_red *r)
{
	int k, n = 0;

	for (k = 0; k < CONEXIONES; k++)
		n += r->con[k].estado == DENTRO;
	return n;
}

int ee_red_puerto(const ee_red *r) { return r->puerto; }
int ee_red_se_anuncia(const ee_red *r) { return r->anuncio != RED_SIN_ZOCALO; }
int ee_red_por_relay(const ee_red *r) { return r->relay != NULL; }

const char *ee_red_codigo(const ee_red *r, int *segundos)
{
	if (segundos)
		*segundos = 0;
	return r->relay ? red_relay_codigo(r->relay, r->ahora, segundos) : "";
}

int ee_red_relay_vale(const char *url, char *error, size_t n)
{
	red_relay_url u;

	return red_relay_lee_url(url, &u, error, n);
}

int ee_red_por_que(const ee_red *r) { return r->por_que; }
const ee_red_sala *ee_red_mira(const ee_red *r) { return &r->sala; }
int ee_red_parada(const ee_red *r) { return r->parada; }
unsigned ee_red_esperando(const ee_red *r) { return r->espera; }
uint32_t ee_red_turno(const ee_red *r) { return r->hecho; }

/* ----------------------------------------------------------------- la sala */

static void pide(ee_red *r, int que, const void *d, size_t n)
{
	red_bytes b = { NULL, 0, 0 };

	if (r->fase != EE_RED_EN_SALA)
		return;
	red_pon8(&b, (unsigned)que);
	red_pon(&b, d, n);
	manda(r, &r->con[0], RED_PIDE, b.d, b.n);
	red_suelta(&b);
}

static void pide8(ee_red *r, int que, int v)
{
	unsigned char d = (unsigned char)v;

	pide(r, que, &d, 1);
}

/* 1 si el anfitrion puede tocar ese sitio: el suyo y los que no son de otra persona. */
static int es_mio(const ee_red *r, int sitio)
{
	return r->fase == EE_RED_EN_SALA && sitio >= 0 && sitio < r->sala.opciones.partida.jugadores &&
		(sitio == r->yo || (r->anfitrion && r->sala.sitio[sitio].tipo != EE_RED_PERSONA));
}

void ee_red_pon_nombre(ee_red *r, const char *nombre)
{
	red_bytes b = { NULL, 0, 0 };

	red_nombre(r->nombre, nombre);
	if (r->fase != EE_RED_EN_SALA)
		return;
	if (r->anfitrion) {
		snprintf(r->sala.sitio[r->yo].nombre, EE_RED_NOMBRE, "%s", r->nombre);
		red_nombre_unico(&r->sala, r->yo);
		manda_sala(r);
		return;
	}
	red_pon_texto(&b, r->nombre);
	pide(r, RED_PIDE_NOMBRE, b.d, b.n);
	red_suelta(&b);
}

void ee_red_pon_color(ee_red *r, int sitio, int color)
{
	if (!es_mio(r, sitio) || color < 0 || color >= EE_SK_TEAMS)
		return;
	if (!r->anfitrion)
		pide8(r, RED_PIDE_COLOR, color);
	else if (color_vale(&r->sala, sitio, color))
		manda_sala(r);
}

void ee_red_pon_bando(ee_red *r, int sitio, int bando)
{
	if (!es_mio(r, sitio) || bando < 0 || bando > 4)
		return;
	if (!r->anfitrion) {
		pide8(r, RED_PIDE_BANDO, bando);
		return;
	}
	r->sala.sitio[sitio].bando = bando;
	manda_sala(r);
}

void ee_red_pon_civ(ee_red *r, int sitio, int al_azar, const unsigned char *civ, size_t n)
{
	if (!es_mio(r, sitio) || (n && !red_civ_se_lee(civ, n)))
		return;
	if (r->anfitrion) {
		if (al_azar || !n || civ_admitida(r, civ, n))
			pon_civ(&r->sala.sitio[sitio], al_azar != 0, civ, n);
		manda_sala(r);
	} else {
		red_bytes b = { NULL, 0, 0 };

		red_pon8(&b, al_azar != 0);
		if (!al_azar)
			red_pon(&b, civ, n);
		pide(r, RED_PIDE_CIV, b.d, b.n);
		red_suelta(&b);
	}
}

void ee_red_pon_listo(ee_red *r, int listo)
{
	if (!r->anfitrion) /* el anfitrion lo esta siempre: empieza el */
		pide8(r, RED_PIDE_LISTO, listo != 0);
}

void ee_red_cambia_sitio(ee_red *r, int sitio)
{
	if (r->fase != EE_RED_EN_SALA || sitio < 0 || sitio >= EE_SK_TEAMS)
		return;
	if (!r->anfitrion)
		pide8(r, RED_PIDE_SITIO, sitio);
	else if (muda(r, r->yo, sitio))
		manda_sala(r);
}

void ee_red_comprobado(ee_red *r, uint32_t revision, int motivo)
{
	red_bytes b = { NULL, 0, 0 };

	if (r->fase != EE_RED_EN_SALA || revision != r->sala.revision)
		return;
	if (r->anfitrion) {
		r->sala.sitio[r->yo].comprobado = motivo;
		manda_sala(r);
		return;
	}
	red_pon32(&b, revision);
	red_pon8(&b, (unsigned)motivo);
	manda(r, &r->con[0], RED_COMPRUEBA, b.d, b.n);
	red_suelta(&b);
}

int ee_red_pon_opciones(ee_red *r, const ee_red_opciones *o)
{
	int k, libre, n = o->partida.jugadores;

	if (!r->anfitrion || r->fase != EE_RED_EN_SALA || !red_opciones_valen(o))
		return -1;
	for (k = 0, libre = 0; k < EE_SK_TEAMS; k++)
		libre += r->sala.sitio[k].tipo == EE_RED_PERSONA;
	if (libre > n)
		return -1;
	/* los que se quedan sin sitio pasan a otro */
	for (k = n; k < EE_SK_TEAMS; k++) {
		if (r->sala.sitio[k].tipo == EE_RED_PERSONA) {
			for (libre = 0; libre < n && r->sala.sitio[libre].tipo == EE_RED_PERSONA; libre++)
				;
			(void)muda(r, k, libre);
		}
		red_sitio_libre(&r->sala, k);
	}
	r->sala.opciones = *o;
	r->sala.revision++;
	for (k = 0; k < EE_SK_TEAMS; k++) {
		r->sala.sitio[k].comprobado = -1;
		r->sala.sitio[k].listo = k == r->yo;
	}
	manda_sala(r);
	sucede(r, EE_RED_HAY_OPCIONES, -1, 0, NULL);
	return 0;
}

void ee_red_pon_tipo(ee_red *r, int sitio, int tipo)
{
	if (!r->anfitrion || !es_mio(r, sitio) || sitio == r->yo ||
		(tipo != EE_RED_LIBRE && tipo != EE_RED_MAQUINA))
		return;
	r->sala.sitio[sitio].tipo = tipo;
	manda_sala(r);
}

void ee_red_pon_caracter(ee_red *r, int sitio, int caracter)
{
	if (!r->anfitrion || !es_mio(r, sitio) || caracter < 0 || caracter > EE_CARACTER_AZAR)
		return;
	r->sala.sitio[sitio].caracter = caracter;
	manda_sala(r);
}

void ee_red_expulsa(ee_red *r, int sitio)
{
	int k;

	for (k = 0; r->anfitrion && k < CONEXIONES; k++)
		if (r->con[k].estado == DENTRO && r->con[k].sitio == sitio)
			echa(r, &r->con[k], EE_RED_EXPULSADO);
}

int ee_red_puede_empezar(const ee_red *r, int *quien)
{
	const ee_red_sala *s = &r->sala;
	int k, n = s->opciones.partida.jugadores, contra = 0, nadie;

	if (!quien)
		quien = &nadie;
	*quien = -1;
	for (k = 0; k < n; k++) {
		const ee_red_sitio *t = &s->sitio[k];

		contra |= !t->bando || t->bando != s->sitio[0].bando;
		if (t->tipo == EE_RED_PERSONA && (t->comprobado != EE_RED_BIEN || !t->listo)) {
			*quien = k;
			return 0;
		}
	}
	return s->opciones.partida.bando[0] == EE_ESCENARIO_BANDOS || contra;
}

int ee_red_empieza(ee_red *r, size_t (*civ)(void *datos, uint32_t azar, unsigned char *d, size_t n),
		void *datos)
{
	red_bytes b = { NULL, 0, 0 };
	int k;

	if (!r->anfitrion || r->fase != EE_RED_EN_SALA || !ee_red_puede_empezar(r, NULL))
		return -1;
	for (k = 0; k < r->sala.opciones.partida.jugadores; k++) {
		ee_red_sitio *s = &r->sala.sitio[k];

		if (s->tipo == EE_RED_LIBRE)
			s->tipo = EE_RED_MAQUINA;
		if (s->civ_al_azar) {
			size_t n = civ ? civ(datos, r->sala.opciones.semilla * 31u + (uint32_t)k, s->civ,
				sizeof s->civ) : 0;

			s->civ_al_azar = 0;
			s->n_civ = red_civ_se_lee(s->civ, n) ? n : 0;
		}
	}
	manda_sala(r);
	red_pon8(&b, (unsigned)r->pasos);
	red_pon16(&b, (unsigned)r->huella_cada);
	red_pon16(&b, (unsigned)r->ms_paso);
	a_todos(r, RED_CARGA, b.d, b.n);
	red_suelta(&b);
	r->fase = EE_RED_CARGANDO;
	r->carga_desde = r->ahora;
	if (r->relay)
		red_relay_puerta(r->relay);
	sucede(r, EE_RED_HAY_CARGA, -1, 0, NULL);
	return 0;
}

/* -------------------------------------------------------------- la partida */

void ee_red_cargada(ee_red *r, const ee_sk_match *m, uint64_t mapa)
{
	red_bytes b = { NULL, 0, 0 };

	if (r->fase != EE_RED_CARGANDO || r->cargada)
		return;
	if (!m && r->anfitrion) {
		unsigned char motivo = EE_RED_NO_CARGA;

		a_todos(r, RED_FUERA, &motivo, 1);
		atiende_anfitrion(r);
		acaba(r, EE_RED_NO_CARGA);
		return;
	}
	r->inicio = m ? ee_guardado_huella(m) : 0;
	r->mapa = mapa;
	r->cargada = 1;
	if (r->anfitrion)
		return;
	red_pon8(&b, m != NULL);
	red_pon64(&b, r->inicio);
	red_pon64(&b, r->mapa);
	manda(r, &r->con[0], RED_CARGADA, b.d, b.n);
	red_suelta(&b);
}

int ee_red_manda(ee_red *r, const ee_orden *o)
{
	unsigned char *d;
	size_t n;
	int rc = 0;

	if (r->fase != EE_RED_JUGANDO)
		return -1;
	d = ee_malloc(EE_ORDEN_BYTES);
	n = ee_orden_escribe(o, d, EE_ORDEN_BYTES);
	if (!n)
		rc = -1;
	else if (r->anfitrion)
		rc = encola(&r->cola, d, n);
	else
		manda(r, &r->con[0], RED_ORDEN, d, n);
	free(d);
	return rc;
}

void ee_red_dice(ee_red *r, const char *texto)
{
	char limpio[EE_RED_CHAT];
	red_bytes b = { NULL, 0, 0 };
	size_t n = 0;

	if (r->fase < EE_RED_EN_SALA || r->fase > EE_RED_JUGANDO)
		return;
	for (; *texto && n + 1 < sizeof limpio; texto++) {
		unsigned char c = (unsigned char)*texto;

		if (c >= 0x20 && c != 0x7f && !(c >= 0x80 && c < 0xa0))
			limpio[n++] = (char)c;
	}
	limpio[n] = 0;
	if (!n)
		return;
	if (r->anfitrion) {
		reparte_chat(r, r->yo, limpio);
		return;
	}
	red_pon_texto(&b, limpio);
	manda(r, &r->con[0], RED_CHAT, b.d, b.n);
	red_suelta(&b);
}

void ee_red_pausa(ee_red *r, int parada)
{
	unsigned char d = parada != 0;

	if (r->fase != EE_RED_JUGANDO)
		return;
	if (r->anfitrion)
		pon_parada(r, r->yo, parada);
	else
		manda(r, &r->con[0], RED_PAUSA, &d, 1);
}

int ee_red_pasos(const ee_red *r)
{
	return r->fase == EE_RED_JUGANDO ?
		r->quedan + (int)(r->n_turnos - r->de_turno) * r->pasos : r->quedan;
}

int ee_red_ritmo(const ee_red *r)
{
	size_t n = r->n_turnos - r->de_turno;

	return n <= 1 ? 100 : n == 2 ? 115 : n <= 4 ? 150 : 300;
}

/* Las ordenes de un turno. 0 si se entiende entero. */
static int aplica_turno(ee_red *r, const turno *t, ee_sk_match *m, ee_red_al_aplicar f, void *datos)
{
	ee_orden_resultado res;
	red_lector l = { t->d, t->n, 0, 0 };
	unsigned n = red_lee16(&l), quien, a, motivo;
	ee_orden o;
	size_t largo;

	while (n-- && !l.mal) {
		quien = red_lee8(&l);
		if (quien == RED_COSA_SALE) {
			a = red_lee8(&l);
			motivo = red_lee8(&l);
			if (l.mal || a >= EE_SK_TEAMS || motivo >= EE_RED_MOTIVOS)
				return -1;
			ee_red_deja(m, (int)a);
			sucede(r, EE_RED_SALE_UNO, (int)a, (int)motivo, r->sala.sitio[a].nombre);
			r->sala.sitio[a].tipo = EE_RED_MAQUINA;
			continue;
		}
		largo = l.mal ? 0 : ee_orden_lee(l.d + l.i, l.n - l.i, &o, r->sel, EE_SK_MAX_ENTITIES);
		if (!largo || (int)quien >= m->n_jugadores)
			return -1;
		l.i += largo;
		/* quien ya no juega mira, pero no manda */
		if (m->alianzas.estado[quien] != EE_JUG_EN_JUEGO || m->result)
			continue;
		(void)ee_orden_aplica(m, (int)quien, &o, &res);
		if (f)
			f(datos, (int)quien, &o, &res);
	}
	return red_acabado(&l) ? 0 : -1;
}

static void acaba_turno(ee_red *r, ee_sk_match *m)
{
	red_bytes b = { NULL, 0, 0 };
	int toca = r->jugando % (uint32_t)r->huella_cada == 0, k;
	uint64_t huella = toca ? ee_red_huella(m) : 0;

	r->hecho = r->jugando;
	if (r->fase != EE_RED_JUGANDO)
		return;
	if (!r->anfitrion) {
		red_pon32(&b, r->hecho);
		if (toca)
			red_pon64(&b, huella);
		manda(r, &r->con[0], RED_VOY, b.d, b.n);
		red_suelta(&b);
		return;
	}
	if (!toca)
		return;
	*sitio_de_huella(r, r->huellas, r->hecho) = (huella_de){ r->hecho, huella };
	for (k = 0; k < CONEXIONES; k++)
		if (r->con[k].estado == DENTRO)
			compara_huella(r, &r->con[k], r->hecho);
}

int ee_red_paso(ee_red *r, ee_sk_match *m, ee_red_al_aplicar aplica, void *datos)
{
	if (!r->quedan) {
		turno t;
		int mal;

		if (r->fase != EE_RED_JUGANDO || r->de_turno == r->n_turnos)
			return 0;
		t = r->turnos[r->de_turno++];
		mal = aplica_turno(r, &t, m, aplica, datos);
		free(t.d);
		if (mal) {
			acaba(r, EE_RED_MAL_MENSAJE);
			return 0;
		}
		r->jugando = t.numero;
		r->quedan = r->pasos;
	}
	ee_red_un_paso(m);
	if (--r->quedan == 0)
		acaba_turno(r, m);
	return 1;
}
