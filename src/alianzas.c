/* SPDX-License-Identifier: GPL-3.0-only */
/* Alianzas, victoria, envios y comercio entre aliados; ver ee/alianzas.h. */
#include "ee/alianzas.h"

#include <string.h>

/* Lo que saca un barco en el puerto de un aliado y lo que se lleva ademas el aliado. */
#define COMERCIO_PROPIO 1.0f
#define COMERCIO_ALIADO 1.5f
#define COMERCIO_SOCIO 0.25f

/* Puntos para decir que si, y lo que suma o resta cada cosa a la disposicion. */
#define NOTA_SI 60
#define NOTA_ENEMIGO_COMUN 20
#define NOTA_ME_GANAN 20
#define NOTA_ES_POCO (-15)
#define NOTA_TRAICION (-30)
/* Alianzas rotas a partir de las cuales nadie se fia ya. */
#define TRAIDOR 3

static int existe(int j)
{
	return j >= 0 && j < EE_ALIANZAS_MAX;
}

static int juega(const ee_alianzas *a, int j)
{
	return existe(j) && a->estado[j] == EE_JUG_EN_JUEGO;
}

static void avisa(ee_alianzas *a, int que, int de, int para, int dato)
{
	ee_alianzas_aviso *v = &a->avisos[a->n_avisos++ % EE_ALIANZAS_AVISOS];

	v->que = que;
	v->de = de;
	v->a = para;
	v->dato = dato;
	v->hora = a->hora;
}

void ee_alianzas_rehace(ee_alianzas *a)
{
	int j, k;

	a->en_juego = 0;
	for (j = 0; j < EE_ALIANZAS_MAX; j++) {
		a->enemigos[j] = 0;
		a->aliados[j] = a->pasan[j] = (uint16_t)(1u << j);
		if (a->estado[j] == EE_JUG_EN_JUEGO)
			a->en_juego |= (uint16_t)(1u << j);
		if (a->estado[j] == EE_JUG_VACIO)
			continue;
		for (k = 0; k < EE_ALIANZAS_MAX; k++) {
			uint16_t bit = (uint16_t)(1u << k);

			/* lo que deja un eliminado sigue siendo de alguien: se puede derribar */
			if (k == j || a->estado[k] == EE_JUG_VACIO)
				continue;
			if (a->relacion[j][k] == EE_REL_ENEMIGO)
				a->enemigos[j] |= bit;
			else if (a->relacion[j][k] == EE_REL_ALIADO)
				a->aliados[j] |= bit;
			if (a->relacion[j][k] == EE_REL_ALIADO ||
				(a->guerra[j][k] > 0.0f && a->de_aliado[j][k]))
				a->pasan[j] |= bit;
		}
	}
}

static void olvida_propuestas(ee_alianzas *a, int j, int k)
{
	a->propuesta[j][k] = a->propuesta[k][j] = 0;
	a->caduca[j][k] = a->caduca[k][j] = 0.0f;
}

static void relaciona(ee_alianzas *a, int j, int k, int relacion)
{
	a->relacion[j][k] = a->relacion[k][j] = (unsigned char)relacion;
	a->guerra[j][k] = a->guerra[k][j] = 0.0f;
	a->de_aliado[j][k] = a->de_aliado[k][j] = 0;
	olvida_propuestas(a, j, k);
}

void ee_alianzas_init(ee_alianzas *a, int n)
{
	int j;

	memset(a, 0, sizeof *a);
	for (j = 0; j < EE_ALIANZAS_MAX; j++) {
		a->relacion[j][j] = EE_REL_ALIADO;
		a->estado[j] = j < n ? EE_JUG_EN_JUEGO : EE_JUG_VACIO;
	}
	ee_alianzas_rehace(a);
}

void ee_alianzas_ocupa(ee_alianzas *a, int jugador, int ocupado)
{
	int k;

	if (!existe(jugador))
		return;
	a->estado[jugador] = ocupado ? EE_JUG_EN_JUEGO : EE_JUG_VACIO;
	for (k = 0; k < EE_ALIANZAS_MAX; k++)
		olvida_propuestas(a, jugador, k);
	ee_alianzas_rehace(a);
}

void ee_alianzas_pon(ee_alianzas *a, int j, int k, int relacion)
{
	if (!existe(j) || !existe(k) || j == k || relacion < EE_REL_ENEMIGO || relacion > EE_REL_ALIADO)
		return;
	relaciona(a, j, k, relacion);
	ee_alianzas_rehace(a);
}

void ee_alianzas_bandos(ee_alianzas *a, const int *bando, int n)
{
	int j, k;

	for (j = 0; j < n && j < EE_ALIANZAS_MAX; j++)
		for (k = 0; k < j; k++)
			relaciona(a, j, k, bando[j] > 0 && bando[j] == bando[k] ? EE_REL_ALIADO :
				EE_REL_ENEMIGO);
	ee_alianzas_rehace(a);
}

int ee_alianzas_enemigos(const ee_alianzas *a, int j, int k)
{
	return existe(j) && existe(k) && (a->enemigos[j] >> k & 1u);
}

int ee_alianzas_aliados(const ee_alianzas *a, int j, int k)
{
	return existe(j) && existe(k) && (a->aliados[j] >> k & 1u);
}

int ee_alianzas_cruza(const ee_alianzas *a, int quien, int dueno)
{
	return existe(quien) && existe(dueno) && (a->pasan[quien] >> dueno & 1u);
}

float ee_alianzas_espera(const ee_alianzas *a, int j, int k)
{
	return existe(j) && existe(k) ? a->guerra[j][k] : 0.0f;
}

/* ---- acuerdos ---- */

static int pueden_hablar(const ee_alianzas *a, int j, int k)
{
	if (j == k || !juega(a, j) || !juega(a, k))
		return EE_ALI_JUGADOR;
	return a->fijas ? EE_ALI_FIJAS : EE_ALI_OK;
}

static void acuerdan(ee_alianzas *a, int quien, int de, int relacion)
{
	relaciona(a, quien, de, relacion);
	ee_alianzas_rehace(a);
	avisa(a, EE_AVISO_ACUERDO, de, quien, relacion);
}

int ee_alianzas_propone(ee_alianzas *a, int de, int para, int relacion)
{
	int motivo = pueden_hablar(a, de, para);

	if (motivo != EE_ALI_OK)
		return motivo;
	/* de aliado a neutral no se propone: se rompe. Y durante la espera, volver a neutral es
	 * anularla */
	if ((relacion != EE_REL_ALIADO && relacion != EE_REL_NEUTRAL) ||
		(a->relacion[de][para] >= relacion && !(a->guerra[de][para] > 0.0f)) ||
		a->propuesta[de][para] == relacion)
		return EE_ALI_YA;
	if (a->propuesta[para][de] == relacion) {
		acuerdan(a, de, para, relacion);
		return EE_ALI_OK;
	}
	if (a->insiste[de][para] > 0.0f)
		return EE_ALI_ESPERA;
	a->propuesta[de][para] = (unsigned char)relacion;
	a->caduca[de][para] = EE_ALIANZAS_CADUCA;
	avisa(a, EE_AVISO_PROPONE, de, para, relacion);
	return EE_ALI_OK;
}

int ee_alianzas_acepta(ee_alianzas *a, int quien, int de)
{
	int motivo = pueden_hablar(a, quien, de);

	if (motivo != EE_ALI_OK)
		return motivo;
	if (!a->propuesta[de][quien])
		return EE_ALI_SIN_PROPUESTA;
	acuerdan(a, quien, de, a->propuesta[de][quien]);
	return EE_ALI_OK;
}

int ee_alianzas_rechaza(ee_alianzas *a, int quien, int de)
{
	int motivo = pueden_hablar(a, quien, de);

	if (motivo != EE_ALI_OK)
		return motivo;
	if (!a->propuesta[de][quien])
		return EE_ALI_SIN_PROPUESTA;
	avisa(a, EE_AVISO_RECHAZA, quien, de, a->propuesta[de][quien]);
	a->propuesta[de][quien] = 0;
	a->caduca[de][quien] = 0.0f;
	a->insiste[de][quien] = EE_ALIANZAS_INSISTIR;
	return EE_ALI_OK;
}

int ee_alianzas_rompe(ee_alianzas *a, int quien, int con)
{
	int motivo = pueden_hablar(a, quien, con), aliados;
	float espera;

	if (motivo != EE_ALI_OK)
		return motivo;
	if (a->relacion[quien][con] == EE_REL_ENEMIGO || a->guerra[quien][con] > 0.0f)
		return EE_ALI_YA;
	aliados = a->relacion[quien][con] == EE_REL_ALIADO;
	espera = aliados ? EE_ALIANZAS_TREGUA : EE_ALIANZAS_DECLARACION;
	a->rotas[quien] += aliados;
	relaciona(a, quien, con, EE_REL_NEUTRAL);
	a->guerra[quien][con] = a->guerra[con][quien] = espera;
	a->de_aliado[quien][con] = a->de_aliado[con][quien] = (unsigned char)aliados;
	ee_alianzas_rehace(a);
	avisa(a, EE_AVISO_ROMPE, quien, con, (int)espera);
	return EE_ALI_OK;
}

/* Resta el tiempo; 1 si vence justo ahora. */
static int vence(float *queda, float dt)
{
	if (!(*queda > 0.0f))
		return 0;
	*queda -= dt;
	if (*queda > 0.0f)
		return 0;
	*queda = 0.0f;
	return 1;
}

int ee_alianzas_paso(ee_alianzas *a, float dt)
{
	int j, k, cambia = 0;

	if (!(dt > 0.0f))
		return 0;
	a->hora += dt;
	for (j = 0; j < EE_ALIANZAS_MAX; j++)
		for (k = 0; k < EE_ALIANZAS_MAX; k++) {
			(void)vence(&a->insiste[j][k], dt);
			if (vence(&a->caduca[j][k], dt))
				a->propuesta[j][k] = 0;
			if (k < j && vence(&a->guerra[j][k], dt)) {
				relaciona(a, j, k, EE_REL_ENEMIGO);
				avisa(a, EE_AVISO_GUERRA, k, j, 0);
				cambia = 1;
			} else if (k < j) {
				a->guerra[k][j] = a->guerra[j][k];
			}
		}
	if (cambia)
		ee_alianzas_rehace(a);
	return cambia;
}

void ee_alianzas_elimina(ee_alianzas *a, unsigned caidos)
{
	int j, k;

	for (j = 0; j < EE_ALIANZAS_MAX; j++) {
		if (!(caidos >> j & 1u) || !juega(a, j))
			continue;
		a->estado[j] = EE_JUG_ELIMINADO;
		for (k = 0; k < EE_ALIANZAS_MAX; k++)
			if (k != j)
				olvida_propuestas(a, j, k);
		avisa(a, EE_AVISO_ELIMINADO, j, j, 0);
	}
	ee_alianzas_rehace(a);
}

int ee_alianzas_fin(const ee_alianzas *a, unsigned *ganan)
{
	unsigned mascara = 0;
	int j;

	if (ganan)
		*ganan = 0;
	if (!a->en_juego)
		return EE_FIN_EMPATE;
	for (j = 0; j < EE_ALIANZAS_MAX; j++) {
		/* aliado de todos los que quedan */
		if (a->estado[j] != EE_JUG_VACIO && (a->en_juego & ~a->aliados[j]) == 0)
			mascara |= 1u << j;
		else if (juega(a, j))
			return EE_FIN_EN_CURSO;
	}
	if (ganan)
		*ganan = mascara;
	return EE_FIN_VICTORIA;
}

/* ---- envios ---- */

/* El float positivo de justo debajo. */
static float el_anterior(float v)
{
	uint32_t bits;

	memcpy(&bits, &v, sizeof bits);
	bits--;
	memcpy(&v, &bits, sizeof v);
	return v;
}

int ee_alianzas_coste_envio(int cantidad, int comision)
{
	return (int)(((long long)cantidad * (100 + comision) + 99) / 100);
}

int ee_alianzas_envio_maximo(float reserva, int comision)
{
	if (!(reserva >= 1.0f) || !(reserva < 1.0e9f))
		return 0;
	return (int)((long long)reserva * 100 / (100 + comision));
}

int ee_alianzas_envia(ee_alianzas *a, int de, int para, int recurso, int cantidad, int comision,
		float reservas_de[EE_ALIANZAS_RECURSOS], float reservas_a[EE_ALIANZAS_RECURSOS])
{
	float antes_de, antes_a, queda, recibe;
	double sale, coste;

	if (de == para || !juega(a, de) || !juega(a, para) || reservas_de == reservas_a)
		return EE_ALI_JUGADOR;
	if (recurso < 0 || recurso >= EE_ALIANZAS_RECURSOS || cantidad <= 0 || cantidad > 1000000000 ||
		comision < 0 || comision > 100)
		return EE_ALI_CANTIDAD;
	coste = (double)ee_alianzas_coste_envio(cantidad, comision);
	antes_de = reservas_de[recurso];
	antes_a = reservas_a[recurso];
	/* escrito asi, tampoco pasa lo que no es un numero */
	if (!((double)antes_de >= coste) || !(antes_a >= 0.0f) || !(antes_de < 1.0e9f) ||
		!(antes_a < 1.0e9f))
		return EE_ALI_CANTIDAD;
	queda = antes_de - (float)coste;
	recibe = antes_a + (float)cantidad;
	/* las dos restas son exactas en double, porque son entre floats de tamano parecido: si el
	 * redondeo diera de mas, se baja hasta que no */
	sale = (double)antes_de - (double)queda;
	while (recibe > antes_a && (double)recibe - (double)antes_a > sale)
		recibe = el_anterior(recibe);
	reservas_de[recurso] = queda;
	reservas_a[recurso] = recibe;
	avisa(a, EE_AVISO_ENVIO, de, para, recurso);
	return EE_ALI_OK;
}

/* ---- comercio ---- */

int ee_alianzas_comercia(const ee_alianzas *a, int dueno_barco, int dueno_puerto)
{
	return juega(a, dueno_barco) && juega(a, dueno_puerto) &&
		ee_alianzas_aliados(a, dueno_barco, dueno_puerto);
}

float ee_alianzas_comercio(const ee_alianzas *a, int dueno_barco, int dueno_puerto)
{
	if (!ee_alianzas_comercia(a, dueno_barco, dueno_puerto))
		return 0.0f;
	return dueno_barco == dueno_puerto ? COMERCIO_PROPIO : COMERCIO_ALIADO;
}

float ee_alianzas_comercio_socio(const ee_alianzas *a, int dueno_barco, int dueno_puerto)
{
	return dueno_barco != dueno_puerto && ee_alianzas_comercia(a, dueno_barco, dueno_puerto) ?
		COMERCIO_SOCIO : 0.0f;
}

/* ---- jugadores automaticos ---- */

int ee_alianzas_responde(const ee_alianzas *a, const ee_alianzas_trato *trato, int quien,
		int de, int relacion, const int fuerza[EE_ALIANZAS_MAX])
{
	int nota = trato->disposicion, k, rival = -1, comun = 0;

	if (pueden_hablar(a, quien, de) != EE_ALI_OK ||
		(relacion != EE_REL_ALIADO && relacion != EE_REL_NEUTRAL))
		return EE_RESP_IMPOSIBLE;
	/* el mas fuerte de los demas enemigos */
	for (k = 0; k < EE_ALIANZAS_MAX; k++) {
		if (k == quien || k == de || !juega(a, k) || !ee_alianzas_enemigos(a, quien, k))
			continue;
		if (rival < 0 || fuerza[k] > fuerza[rival])
			rival = k;
		comun |= ee_alianzas_enemigos(a, de, k);
	}
	if (rival < 0)
		return EE_RESP_SIN_RIVAL;
	if (a->rotas[de] >= TRAIDOR)
		return EE_RESP_TRAIDOR;
	nota += NOTA_TRAICION * a->rotas[de];
	if (comun)
		nota += NOTA_ENEMIGO_COMUN;
	if (fuerza[rival] > fuerza[quien])
		nota += NOTA_ME_GANAN;
	if (3 * fuerza[de] < fuerza[quien])
		nota += NOTA_ES_POCO; /* poco puede ayudar */
	return trato->disposicion > 0 && nota >= NOTA_SI ? EE_RESP_SI : EE_RESP_NO_INTERESA;
}

int ee_alianzas_a_quien(const ee_alianzas *a, const ee_alianzas_trato *trato, int quien,
		const int fuerza[EE_ALIANZAS_MAX])
{
	int k, primero = -1, segundo = -1;

	if (!juega(a, quien) || a->fijas || trato->disposicion <= 0)
		return -1;
	/* a igualdad, el de menor numero */
	for (k = 0; k < EE_ALIANZAS_MAX; k++) {
		if (k == quien || !juega(a, k) || ee_alianzas_aliados(a, quien, k))
			continue;
		if (primero < 0 || fuerza[k] > fuerza[primero]) {
			segundo = primero;
			primero = k;
		} else if (segundo < 0 || fuerza[k] > fuerza[segundo]) {
			segundo = k;
		}
	}
	return segundo >= 0 && !(a->insiste[quien][segundo] > 0.0f) && !a->propuesta[quien][segundo] ?
		segundo : -1;
}

int ee_alianzas_a_quien_rompe(const ee_alianzas *a, const ee_alianzas_trato *trato, int quien,
		const int fuerza[EE_ALIANZAS_MAX])
{
	int k, neutral = -1, debil = -1, enemigos = 0, espera = 0, amenaza = 0;

	if (!juega(a, quien) || a->fijas)
		return -1;
	for (k = 0; k < EE_ALIANZAS_MAX; k++) {
		if (k == quien || !juega(a, k))
			continue;
		if (a->guerra[quien][k] > 0.0f) {
			espera = 1;
		} else if (ee_alianzas_enemigos(a, quien, k)) {
			enemigos = 1;
			amenaza |= 2 * fuerza[k] >= fuerza[quien];
		} else if (ee_alianzas_aliados(a, quien, k)) {
			if (fuerza[quien] > 2 * fuerza[k] && (debil < 0 || fuerza[k] < fuerza[debil]))
				debil = k;
		} else if (neutral < 0 || fuerza[k] < fuerza[neutral]) {
			neutral = k;
		}
	}
	/* una guerra cada vez */
	if (espera)
		return -1;
	if (!enemigos && neutral >= 0)
		return neutral;
	return trato->rompe && enemigos && !amenaza ? debil : -1;
}
