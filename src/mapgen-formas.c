/* SPDX-License-Identifier: GPL-3.0-only */
/* Relieve de los mapas aleatorios de ahora. El de las partidas guardadas de antes sigue en
 * src/mapgen.c: de el sale su mapa, asi que no se toca.
 *
 * Las formas se miden en un marco deformado con ruido, para que ni las costas ni los
 * canales salgan rectos o redondos. Junto a las bases la deformacion se apaga: su llano y
 * la separacion entre rivales estan donde se cuenta con ellos.
 *
 * Distancias en medias celdas de la rejilla; alturas en 1/1024. */
#include "mapgen-interno.h"

#define SIN_RIVAL (1 << 20)
#define CUESTA 150        /* lo que baja el fondo cada media celda */
#define FUNDIDO 1500      /* margen de alturas en el que dos tierras se funden */

typedef struct {
	int i, j;         /* el punto, deformado */
	int libre;        /* cuanto se ha podido mover; 0 junto a las bases */
	int cerca;        /* la base mas cercana, y a cuanto */
	int r;
	int frontera;     /* a cuanto esta la linea que separa de los rivales */
	int costa;        /* altura de la costa sin tope: lo tierra adentro que queda */
} sitio;

/* Cuadrado de la distancia de (i, j) a una base. */
static int32_t cuadrado(const mapa *m, int k, int i, int j)
{
	int di = i + m->alto - m->inicio[k][0] - m->inicio[k][1];
	int dj = j - m->alto - (m->inicio[k][1] - m->inicio[k][0]);

	return di * di + dj * dj;
}

/* El mayor de dos, sin arista donde se cruzan. */
static int funde(int a, int b)
{
	int h = FUNDIDO - (a > b ? a - b : b - a), mayor = mayor_de(a, b);

	return h <= 0 ? mayor : mayor + h * h / (4 * FUNDIDO);
}

static void situa(const mapa *m, int x, int y, sitio *s)
{
	int i = x + y - m->alto - 1, j = y - x + m->alto, k;
	int lado = m->ancho, onda = entre(lado / 4, 20, 180);
	int32_t cual[EE_MAPGEN_JUGADORES] = { 0 }, menor;

	menor = cuadrado(m, 0, i, j);
	for (k = 1; k < m->n_inicios; k++) {
		int32_t v = cuadrado(m, k, i, j);

		if (v < menor)
			menor = v;
	}
	s->libre = entre((raiz(menor) - 2 * m->radio_inicio - 12) / 2, 0, lado / 5 + 4);
	s->i = i + (ruido(m, R_ONDA_X, x, y, onda, 4) - 512) * s->libre / 330;
	s->j = j + (ruido(m, R_ONDA_Y, x, y, onda, 4) - 512) * s->libre / 330;
	s->cerca = 0;
	for (k = 0; k < m->n_inicios; k++) {
		cual[k] = cuadrado(m, k, s->i, s->j);
		if (cual[k] < cual[s->cerca])
			s->cerca = k;
	}
	s->r = raiz(cual[s->cerca]);
	s->frontera = SIN_RIVAL;
	for (k = 0; k < m->n_inicios; k++) {
		int32_t di, dj;

		if (!son_rivales(m, s->cerca, k))
			continue;
		di = m->inicio[k][0] + m->inicio[k][1] - m->inicio[s->cerca][0] - m->inicio[s->cerca][1];
		dj = m->inicio[k][1] - m->inicio[k][0] - m->inicio[s->cerca][1] + m->inicio[s->cerca][0];
		/* a la mediatriz de las dos bases */
		s->frontera = menor_de(s->frontera, (cual[k] - cual[s->cerca]) /
			(2 * mayor_de(1, raiz(di * di + dj * dj))));
	}
}

/* Islas sin dueno: donde el ruido pasa de `corte`. */
static int islotes(const mapa *m, int x, int y, int escala, int corte)
{
	return (ruido(m, R_ISLOTES, x, y, escala, 4) - corte) * 14;
}

/* Alrededor de su base siempre hay tierra. */
static int tierra_de_base(const mapa *m, const sitio *s, int costa, int radio)
{
	return menor_de((radio - s->r) * CUESTA + costa * m->radio_inicio, LLANO);
}

/* Las islas: `propia` es el radio de la de cada base. El mar corta siempre por la frontera,
 * tambien los islotes, asi que los rivales quedan separados. */
static int altura_islas(const mapa *m, int x, int y, const sitio *s, int costa, int propia,
		int escala, int corte)
{
	int i = x + y - m->alto - 1, j = y - x + m->alto, lado = m->ancho;
	int borde = menor_de(menor_de(i, 2 * m->ancho - i), menor_de(j, 2 * m->alto - j));
	int canal = (4 + lado / 40) * (m->n_inicios == 2 ? 2 : 1) +
		s->libre * ruido(m, R_ANCHO, x, y, entre(lado / 5, 24, 120), 2) / 2048;
	int e = (propia - s->r) * CUESTA + costa * lado / 14;

	e = mayor_de(e, islotes(m, x, y, escala, corte));
	e = menor_de(e, borde * CUESTA - 900 - ruido(m, R_CLASE, x, y, 24, 2) * 4 -
		s->libre * ruido(m, R_VADO, x, y, entre(lado / 5, 24, 120), 2) / 12);
	if (s->frontera != SIN_RIVAL)
		e = menor_de(e, (s->frontera - canal) * CUESTA);
	return e;
}

/* Altura de la costa, sin lagos ni colinas: hasta LLANO. */
static int altura_costa(const mapa *m, int x, int y, sitio *s)
{
	int lado = m->ancho, radio = m->radio_inicio, e = LLANO;
	int costa = ruido(m, R_COSTA, x, y, entre(lado / 3, 24, mayor_de(90, lado / 5)),
		5 + (lado > 700) + (lado > 1400)) - 512;
	int mar_adentro = entre(lado / 6, 18, 110);

	switch (m->forma) {
	case EE_MAPGEN_CONTINENTE: {
		int di = s->i - m->ancho, dj = s->j - m->alto;
		int borde = menor_de(menor_de(s->i, 2 * m->ancho - s->i),
			menor_de(s->j, 2 * m->alto - s->j));

		borde = menor_de(borde, lado * 6 / 5 - raiz(di * di + dj * dj));
		s->costa = borde * CUESTA - lado * 27 + costa * lado / 7;
		e = menor_de(s->costa, LLANO);
		/* y algun islote frente a la costa */
		e = mayor_de(e, menor_de(islotes(m, x, y, mar_adentro, 690), -e - 1500));
		e = funde(e, tierra_de_base(m, s, costa, 3 * radio + 4));
		break;
	}
	case EE_MAPGEN_ISLAS:
		return altura_islas(m, x, y, s, costa, 2 * (lado / 5) + 6, mar_adentro, 640);
	case EE_MAPGEN_ARCHIPIELAGO:
		return altura_islas(m, x, y, s, costa, 2 * radio + 12 + lado / 12,
			entre(lado / 7, 16, 90), 545);
	case EE_MAPGEN_MAR_INTERIOR: {
		int rx = mayor_de(m->ancho / 4 - radio - 4, 6), ry = m->alto * 3 / 10;
		int dx = (s->i - m->ancho) * (UNO / 2) / rx, dy = (s->j - m->alto) * (UNO / 2) / ry;
		int q = raiz(dx * dx + dy * dy) - UNO;

		s->costa = entre(q, -UNO, 2 * UNO) * rx * 300 / UNO + costa * rx / 2;
		e = menor_de(s->costa, LLANO);
		e = mayor_de(e, menor_de(islotes(m, x, y, mar_adentro, 690), -e - 1500));
		e = funde(e, tierra_de_base(m, s, costa, 3 * radio));
		break;
	}
	case EE_MAPGEN_COSTA: {
		/* el mar, a un lado, que cambia con la semilla. Con mas de dos hay bases tambien
		 * en ese lado: entra menos, y cada una lleva buena tierra */
		int mar = m->n_inicios > 2 ? 7 : 13, suya = m->n_inicios > 2 ? lado / 5 : 0;
		int j = m->semilla & 1u ? s->j : 2 * m->alto - s->j;

		s->costa = (j - m->alto * mar / 20) * CUESTA + costa * lado / 6;
		e = menor_de(s->costa, LLANO);
		e = mayor_de(e, menor_de(islotes(m, x, y, mar_adentro, 660), -e - 1500));
		e = funde(e, tierra_de_base(m, s, costa, 3 * radio + suya));
		break;
	}
	case EE_MAPGEN_RIOS: {
		/* por la frontera, mas ancho a trechos y con vados */
		int ancho = 6 + lado / 45 +
			s->libre * ruido(m, R_ANCHO, x, y, entre(lado / 6, 20, 90), 2) / 9000;
		int vado = (ruido(m, R_VADO, x, y, entre(lado / 5, 18, 70), 1) - 760) * 8;

		if (s->frontera != SIN_RIVAL)
			e = menor_de((s->frontera - ancho) * CUESTA, LLANO);
		e = mayor_de(e, menor_de(vado, 260));
		break;
	}
	case EE_MAPGEN_LAGOS:
		e = menor_de((ruido(m, R_LAGOS, x, y, entre(lado / 4, 24, 130), 4) - 455) * 40, LLANO);
		e = funde(e, tierra_de_base(m, s, costa, 3 * radio + (m->n_inicios > 2 ? lado / 10 : 0)));
		break;
	default:
		break;
	}
	return menor_de(e, LLANO);
}

/* Trechos de la costa que caen a pico: suben al borde y bajan poco a poco tierra adentro. */
static int acantilado(const mapa *m, int x, int y, const sitio *s)
{
	int hay = ruido(m, R_ACANTILADO, x, y, entre(m->ancho / 6, 22, 90), 2) - 560;

	if (hay <= 0 || s->costa <= 0 || s->costa >= 4000)
		return 0;
	hay = menor_de(hay * 45, 2600);
	hay = menor_de(hay, s->libre * 110); /* junto a las bases, playa */
	return s->costa < 500 ? hay * s->costa / 500 : hay * (4000 - s->costa) / 3500;
}

/* Sierra por la frontera con cada rival, con pasos a trechos. El camino entre bases abre
 * siempre uno mas. */
static int sierra(const mapa *m, int x, int y, const sitio *s)
{
	int ancho = menor_de(9 + m->ancho / 24, 4 + s->libre), dentro = ancho - s->frontera;
	int paso = ruido(m, R_VADO, x, y, entre(m->ancho / 5, 20, 70), 1);
	int cima = 2600 + ruido(m, R_ANCHO, x, y, 20, 3) * 4;

	if (s->frontera == SIN_RIVAL || dentro <= 0)
		return 0;
	cima = cima * entre((800 - paso) * 8, 0, UNO) / UNO;
	return menor_de(dentro * 480, cima);
}

int mapgen_altura(const mapa *m, int x, int y)
{
	int lado = m->ancho, e, colinas, suelo;
	sitio s;

	situa(m, x, y, &s);
	s.costa = 1 << 20;
	e = altura_costa(m, x, y, &s);
	if (!mapgen_separa(m->forma) && (m->forma != EE_MAPGEN_LAGOS || m->bio->espacio)) {
		/* pocos lagos, y de buen tamano; en el espacio son huecos grandes */
		int corte = !m->bio->espacio ? 275 : m->forma == EE_MAPGEN_TIERRAS_ALTAS ||
			m->forma == EE_MAPGEN_LLANURAS || m->forma == EE_MAPGEN_CORDILLERAS ? 440 : 350;
		int lagos = ruido(m, R_CHARCAS, x, y, entre(lado / 6, 28, 80), 3);

		if (lagos < corte && s.r > 2 * m->radio_inicio)
			e = menor_de(e, LLANO - (corte - lagos) * 25);
	}
	if (e <= 0)
		return mayor_de(e, FONDO);
	if (e > LLANO)
		e = LLANO;
	if (m->forma == EE_MAPGEN_TIERRAS_ALTAS) {
		colinas = mapgen_terraza(ruido(m, R_COLINAS, x, y, entre(lado / 6, 44, 90), 5),
			ruido(m, R_RAMPA, x, y, 18, 2));
	} else {
		int corte = m->forma == EE_MAPGEN_LLANURAS ? 690 : 600;

		colinas = ruido(m, R_COLINAS, x, y, entre(lado / 9, 30, 56), 4) - corte;
		colinas = colinas > 0 ? colinas * 13 : 0;
	}
	colinas += acantilado(m, x, y, &s);
	if (m->forma == EE_MAPGEN_CORDILLERAS)
		colinas = mayor_de(colinas, sierra(m, x, y, &s));
	/* el llano ondula un poco: una tabla lisa no parece campo */
	suelo = (ruido(m, R_PLAYA, x, y, 22, 2) - 512) * 220 / 512;
	return entre(e + (colinas + suelo) * e / LLANO, 1, TECHO);
}

int mapgen_vuelo_inicio(const mapa *m, int x, int y)
{
	/* entre rivales con mar en medio no hay sitio de sobra */
	if (mapgen_separa(m->forma))
		return 0;
	return ruido(m, R_PLAYA, x, y, 16, 2) * m->radio_inicio / 1024;
}
