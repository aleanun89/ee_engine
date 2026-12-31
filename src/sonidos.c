/* SPDX-License-Identifier: GPL-3.0-only */
/* Tablas de sonido y decodificacion de .wav. La disposicion se midio con los
 * archivos reales del juego base y de The Art of Conquest: docs/SONIDO.md. */
#include "ee/sonidos.h"

#include "ee/ee.h"

#include <stdlib.h>
#include <string.h>

/* dbsounds.dat: recuento y, por fila, ruta con prefijo de longitud, nombre de
 * 100 bytes y ocho enteros. */
#define SONIDO_COLA (100u + 32u)

/* dbgraphics.dat: recuento y, por registro, 33 cadenas con prefijo de longitud,
 * nombre de 100 bytes, tres enteros y una cola fija. */
#define GRAFICO_CADENAS 33u
#define GRAFICO_CADENA_MAX 255u
#define GRAFICO_CABECERA 112u
#define GRAFICO_COLA 604u
#define GRAFICO_ID 104u
#define ANIM_INICIO 12u
#define ANIM_TAMANO 40u
#define ANIM_MUERTE_EXTRA 8u /* el bloque de la muerte mide 48 */

#define OBJETO_FILA_MIN 1948u
#define AMBIENTE_FILA 152u
#define MUSICA_FILA 196u
#define CALAMIDAD_FILA 236u
#define EFECTO_FILAS 2000u
/* dbevents.dat: nombre, secuencia, recuento y numeros de fila de dbeffects.dat. */
#define EVENTO_N_EFECTOS 104u
#define EVENTO_CABECERA 108u
#define EFECTO_FILA_MIN 68u

static int32_t entero(const unsigned char *p)
{
	uint32_t valor = ee_u32(p);
	int32_t salida;

	memcpy(&salida, &valor, sizeof salida);
	return salida;
}

static float flotante(const unsigned char *p)
{
	uint32_t valor = ee_u32(p);
	float salida;

	memcpy(&salida, &valor, sizeof salida);
	return salida;
}

/* Copia un texto de ancho fijo o con longitud, hasta el primer NUL. */
static void copia_texto(char *destino, size_t capacidad, const unsigned char *origen, size_t largo)
{
	size_t i;

	for (i = 0; i < largo && i + 1 < capacidad && origen[i]; i++)
		destino[i] = (char)origen[i];
	destino[i] = '\0';
}

static int hay_nulo(const unsigned char *p, size_t largo)
{
	return memchr(p, 0, largo) != NULL;
}

/* Las tablas de filas fijas: comprueba que el recuento cuadra con el tamano. */
static int filas_fijas(const unsigned char *p, size_t tamano, uint32_t *filas, size_t *paso)
{
	uint32_t n;

	if (tamano < 4)
		return -1;
	n = ee_u32(p);
	if (!n || (tamano - 4) % n != 0 || (tamano - 4) / n == 0)
		return -1;
	*filas = n;
	*paso = (tamano - 4) / n;
	return 0;
}

static int lee_sonidos(ee_sonidos_db *db, const unsigned char *p, size_t tamano)
{
	ee_sonido *lista;
	uint32_t n, i;
	size_t pos = 4;

	if (tamano < 4)
		return -1;
	n = ee_u32(p);
	if (!n || n > (tamano - 4) / (4 + SONIDO_COLA))
		return -1;
	lista = (ee_sonido *)ee_calloc(n, sizeof *lista);
	for (i = 0; i < n; i++) {
		ee_sonido *s = &lista[i];
		const unsigned char *fijo;
		uint32_t largo;
		char *barra;

		if (tamano - pos < 4)
			goto mal;
		largo = ee_u32(p + pos);
		pos += 4;
		if (largo > EE_SONIDO_RUTA_MAX || tamano - pos < (size_t)largo + SONIDO_COLA)
			goto mal;
		copia_texto(s->ruta, sizeof s->ruta, p + pos, largo);
		while ((barra = strchr(s->ruta, '\\')) != NULL)
			*barra = '/';
		fijo = p + pos + largo;
		pos += (size_t)largo + SONIDO_COLA;
		if (!hay_nulo(fijo, 100))
			goto mal;
		copia_texto(s->nombre, sizeof s->nombre, fijo, 100);
		s->id = ee_u32(fijo + 100);
		s->fila = entero(fijo + 104);
		s->maximo = ee_u32(fijo + 108);
		s->categoria = ee_u32(fijo + 112);
		s->campo_12 = ee_u32(fijo + 116);
		/* En las filas vacias de la expansion solo es cero el primer byte. */
		s->bucle = fijo[120] != 0;
		s->volumen = ee_u32(fijo + 124);
		if (s->ruta[0] && ((uint32_t)s->fila != i || s->volumen > 100))
			goto mal;
	}
	if (pos != tamano)
		goto mal;
	free(db->sonidos);
	db->sonidos = lista;
	db->n_sonidos = n;
	return 0;
mal:
	free(lista);
	return -1;
}

static int lee_objetos(ee_sonidos_db *db, const unsigned char *p, size_t tamano)
{
	ee_sonido_objeto *lista;
	uint32_t n, i, usados = 0;
	size_t paso;
	int k;

	if (filas_fijas(p, tamano, &n, &paso) != 0 || paso < OBJETO_FILA_MIN)
		return -1;
	lista = (ee_sonido_objeto *)ee_calloc(n, sizeof *lista);
	for (i = 0; i < n; i++) {
		const unsigned char *fila = p + 4 + (size_t)i * paso;
		ee_sonido_objeto *o = &lista[usados];

		if (!hay_nulo(fila, 100)) {
			free(lista);
			return -1;
		}
		if (!fila[0])
			continue; /* hueco de numeracion */
		copia_texto(o->nombre, sizeof o->nombre, fila, 100);
		o->id = ee_u32(fila + 116);
		o->proyectil = entero(fila + 220);
		o->grafico = entero(fila + 300);
		for (k = 0; k < EE_OBJ_COLUMNAS; k++)
			o->sonido[k] = entero(fila + 336 + 4 * k);
		usados++;
	}
	free(db->objetos);
	db->objetos = lista;
	db->n_objetos = usados;
	return 0;
}

static void lee_animaciones(ee_sonido_grafico *g, const unsigned char *cola)
{
	int k;

	for (k = 0; k < EE_BLOQUE_TOTAL; k++) {
		const unsigned char *b = cola + ANIM_INICIO + (size_t)k * ANIM_TAMANO +
			(k > EE_BLOQUE_MUERTE ? ANIM_MUERTE_EXTRA : 0);
		ee_sonido_anim *a = &g->anim[k];

		a->inicio = entero(b);
		a->fin = entero(b + 4);
		a->milisegundos = entero(b + 8);
		a->sonido[0] = a->sonido[1] = EE_SONIDO_NINGUNO;
		if (k == EE_BLOQUE_MUERTE)
			continue;
		a->fotograma[0] = entero(b + 20);
		a->fotograma[1] = entero(b + 24);
		a->sonido[0] = entero(b + 28);
		a->sonido[1] = entero(b + 32);
	}
}

static int lee_graficos(ee_sonidos_db *db, const unsigned char *p, size_t tamano)
{
	const size_t fijo = GRAFICO_CABECERA + GRAFICO_COLA;
	ee_sonido_grafico *lista;
	uint32_t n, i, k;
	size_t pos = 4;

	if (tamano < 4)
		return -1;
	n = ee_u32(p);
	if (!n || n > (tamano - 4) / (4 * GRAFICO_CADENAS + fijo))
		return -1;
	lista = (ee_sonido_grafico *)ee_calloc(n, sizeof *lista);
	for (i = 0; i < n; i++) {
		for (k = 0; k < GRAFICO_CADENAS; k++) {
			uint32_t largo;

			if (tamano - pos < 4)
				goto mal;
			largo = ee_u32(p + pos);
			pos += 4;
			if (largo > GRAFICO_CADENA_MAX || tamano - pos < largo)
				goto mal;
			pos += largo;
		}
		if (tamano - pos < fijo || !hay_nulo(p + pos, 100))
			goto mal;
		if (p[pos]) {
			if (ee_u32(p + pos + GRAFICO_ID) != i)
				goto mal;
			lista[i].presente = 1;
			copia_texto(lista[i].nombre, sizeof lista[i].nombre, p + pos, 100);
			lee_animaciones(&lista[i], p + pos + GRAFICO_CABECERA);
		}
		pos += fijo;
	}
	if (pos != tamano)
		goto mal;
	free(db->graficos);
	db->graficos = lista;
	db->n_graficos = n;
	return 0;
mal:
	free(lista);
	return -1;
}

static int lee_ambientes(ee_sonidos_db *db, const unsigned char *p, size_t tamano)
{
	ee_sonido_ambiente *lista;
	uint32_t n, i;
	size_t paso;

	if (filas_fijas(p, tamano, &n, &paso) != 0 || paso != AMBIENTE_FILA)
		return -1;
	lista = (ee_sonido_ambiente *)ee_calloc(n, sizeof *lista);
	for (i = 0; i < n; i++) {
		const unsigned char *fila = p + 4 + (size_t)i * paso;
		ee_sonido_ambiente *a = &lista[i];

		/* La fila 0 esta sin usar y puede traer restos de memoria. */
		copia_texto(a->nombre, sizeof a->nombre, fila, 100);
		a->id = ee_u32(fila + 100);
		a->fila = entero(fila + 104);
		a->sonido = entero(fila + 108);
		a->volumen_max = flotante(fila + 112);
		a->volumen_min = flotante(fila + 116);
		a->tono_max = flotante(fila + 120);
		a->tono_min = flotante(fila + 124);
		a->frecuencia = flotante(fila + 128);
		a->intervalo = entero(fila + 144);
	}
	free(db->ambientes);
	db->ambientes = lista;
	db->n_ambientes = n;
	return 0;
}

static int lee_musicas(ee_sonidos_db *db, const unsigned char *p, size_t tamano)
{
	ee_sonido_musica *lista;
	uint32_t n, i;
	size_t paso;
	int k;

	if (filas_fijas(p, tamano, &n, &paso) != 0 || paso != MUSICA_FILA)
		return -1;
	lista = (ee_sonido_musica *)ee_calloc(n, sizeof *lista);
	for (i = 0; i < n; i++) {
		const unsigned char *fila = p + 4 + (size_t)i * paso;
		ee_sonido_musica *m = &lista[i];

		m->id = entero(fila);
		m->fila = entero(fila + 4);
		copia_texto(m->nombre, sizeof m->nombre, fila + 8, 100);
		copia_texto(m->segmento, sizeof m->segmento, fila + 108, 52);
		for (k = 0; k < 3; k++)
			m->parametro[k] = flotante(fila + 164 + 4 * k);
		memcpy(m->marcas, fila + 180, sizeof m->marcas);
	}
	free(db->musicas);
	db->musicas = lista;
	db->n_musicas = n;
	return 0;
}

static int lee_calamidades(ee_sonidos_db *db, const unsigned char *p, size_t tamano)
{
	ee_sonido_calamidad *lista;
	uint32_t n, i;
	size_t paso;

	if (filas_fijas(p, tamano, &n, &paso) != 0 || paso != CALAMIDAD_FILA)
		return -1;
	lista = (ee_sonido_calamidad *)ee_calloc(n, sizeof *lista);
	for (i = 0; i < n; i++) {
		const unsigned char *fila = p + 4 + (size_t)i * paso;

		copia_texto(lista[i].nombre, sizeof lista[i].nombre, fila, 100);
		lista[i].sonido[0] = entero(fila + 212);
		lista[i].sonido[1] = entero(fila + 216);
	}
	free(db->calamidades);
	db->calamidades = lista;
	db->n_calamidades = n;
	return 0;
}

/* Columna de dbobjects.dat que cambia cada tipo de efecto, o -1. */
static int columna_efecto(uint32_t tipo)
{
	switch (tipo) {
	case 15: return EE_OBJ_ORDEN_1;
	case 17: return EE_OBJ_MUERTE;
	case 18: return EE_OBJ_SELECCION_1;
	case 20: return EE_OBJ_ORDEN_2;
	case 21: return EE_OBJ_SELECCION_2;
	default: return -1;
	}
}

static int lee_cambios(ee_sonidos_db *db, const unsigned char *p, size_t tamano)
{
	ee_sonido_cambio *lista;
	uint32_t i, usados = 0;
	size_t paso = tamano / EFECTO_FILAS;

	/* Sin cabecera: siempre 2000 filas, de 68 bytes u 88 en la expansion. */
	if (tamano % EFECTO_FILAS != 0 || paso < EFECTO_FILA_MIN)
		return -1;
	lista = (ee_sonido_cambio *)ee_calloc(EFECTO_FILAS, sizeof *lista);
	for (i = 0; i < EFECTO_FILAS; i++) {
		const unsigned char *fila = p + (size_t)i * paso;
		int columna = columna_efecto(ee_u32(fila + 32));
		int32_t sonido = entero(fila + 48);

		if (columna < 0 || sonido <= 0)
			continue;
		lista[usados].efecto = i;
		lista[usados].objeto = entero(fila + 20);
		lista[usados].columna = columna;
		lista[usados].sonido = sonido;
		lista[usados].epoca = -1;
		usados++;
	}
	free(db->cambios);
	db->cambios = lista;
	db->n_cambios = usados;
	return 0;
}

const char *ee_sonidos_ruta_tabla(unsigned tabla)
{
	switch (tabla) {
	case EE_TABLA_SONIDOS: return "db/dbsounds.dat";
	case EE_TABLA_OBJETOS: return "db/dbobjects.dat";
	case EE_TABLA_GRAFICOS: return "db/dbgraphics.dat";
	case EE_TABLA_AMBIENTES: return "db/dbambientsounds.dat";
	case EE_TABLA_MUSICAS: return "db/dbmusic.dat";
	case EE_TABLA_CALAMIDADES: return "db/dbcalamity.dat";
	case EE_TABLA_CAMBIOS: return "db/dbeffects.dat";
	default: return NULL;
	}
}

int ee_sonidos_lee_tabla(ee_sonidos_db *db, unsigned tabla, const void *datos, size_t tamano)
{
	const unsigned char *p = (const unsigned char *)datos;
	int rc = -1;

	if (!db || !p)
		return -1;
	switch (tabla) {
	case EE_TABLA_SONIDOS: rc = lee_sonidos(db, p, tamano); break;
	case EE_TABLA_OBJETOS: rc = lee_objetos(db, p, tamano); break;
	case EE_TABLA_GRAFICOS: rc = lee_graficos(db, p, tamano); break;
	case EE_TABLA_AMBIENTES: rc = lee_ambientes(db, p, tamano); break;
	case EE_TABLA_MUSICAS: rc = lee_musicas(db, p, tamano); break;
	case EE_TABLA_CALAMIDADES: rc = lee_calamidades(db, p, tamano); break;
	case EE_TABLA_CAMBIOS: rc = lee_cambios(db, p, tamano); break;
	default: break;
	}
	if (rc == 0)
		db->tablas |= tabla;
	return rc;
}

int ee_sonidos_carga(ee_ssa *archivo, ee_sonidos_db *db)
{
	const unsigned basicas = EE_TABLA_SONIDOS | EE_TABLA_OBJETOS | EE_TABLA_GRAFICOS;
	unsigned tabla;

	if (!archivo || !db)
		return -1;
	memset(db, 0, sizeof *db);
	for (tabla = 1; tabla < EE_TABLA_TODAS; tabla <<= 1) {
		int indice = ee_ssa_find(archivo, ee_sonidos_ruta_tabla(tabla));
		void *datos = NULL;
		size_t tamano = 0;

		if (indice < 0 || ee_ssa_read(archivo, (uint32_t)indice, &datos, &tamano) != 0)
			continue;
		ee_sonidos_lee_tabla(db, tabla, datos, tamano);
		free(datos);
	}
	if ((db->tablas & basicas) != basicas) {
		ee_sonidos_libera(db);
		return -1;
	}
	return 0;
}

void ee_sonidos_libera(ee_sonidos_db *db)
{
	if (!db)
		return;
	free(db->sonidos);
	free(db->objetos);
	free(db->graficos);
	free(db->ambientes);
	free(db->musicas);
	free(db->calamidades);
	free(db->cambios);
	memset(db, 0, sizeof *db);
}

int ee_sonidos_fecha_cambios(ee_sonidos_db *db, ee_ssa *archivo, const uint32_t *evento,
		unsigned n_epocas)
{
	int indice = db && archivo && evento ? ee_ssa_find(archivo, "db/dbevents.dat") : -1;
	void *datos = NULL;
	size_t tamano = 0, pos = 0;
	uint32_t numero, k, i;
	unsigned e;
	int con_epoca = 0;

	if (indice < 0 || ee_ssa_read(archivo, (uint32_t)indice, &datos, &tamano) != 0)
		return -1;
	/* filas de largo variable: hay que pasar por todas */
	for (numero = 0; tamano - pos >= EVENTO_CABECERA; numero++) {
		const unsigned char *fila = (const unsigned char *)datos + pos;
		uint32_t n = ee_u32(fila + EVENTO_N_EFECTOS);

		if (n > (tamano - pos - EVENTO_CABECERA) / 4)
			break;
		for (e = 0; e < n_epocas; e++)
			for (k = 0; evento[e] == numero && k < n; k++)
				for (i = 0; i < db->n_cambios; i++)
					if (db->cambios[i].efecto == ee_u32(fila + EVENTO_CABECERA + 4 * (size_t)k))
						db->cambios[i].epoca = (int32_t)e;
		pos += EVENTO_CABECERA + 4 * (size_t)n;
	}
	free(datos);
	for (i = 0; i < db->n_cambios; i++)
		con_epoca += db->cambios[i].epoca >= 0;
	return con_epoca;
}

const ee_sonido *ee_sonidos_fila(const ee_sonidos_db *db, int32_t fila)
{
	if (!db || fila <= 0 || (uint32_t)fila >= db->n_sonidos || !db->sonidos[fila].ruta[0])
		return NULL;
	return &db->sonidos[fila];
}

const ee_sonido_objeto *ee_sonidos_objeto(const ee_sonidos_db *db, uint32_t id)
{
	uint32_t i;

	if (!db)
		return NULL;
	for (i = 0; i < db->n_objetos; i++)
		if (db->objetos[i].id == id)
			return &db->objetos[i];
	return NULL;
}

const char *ee_suceso_nombre(ee_suceso_sonido suceso)
{
	static const char *const nombres[EE_SUCESO_TOTAL] = {
		"creado", "seleccion", "orden", "muerte", "impacto", "ataque", "andar",
		"quieto", "quieto 2", "especial", "mina", "forraje", "granja", "tala",
		"obra", "andar 2"
	};

	if ((int)suceso < 0 || suceso >= EE_SUCESO_TOTAL)
		return "?";
	return nombres[suceso];
}

static int animacion_suceso(ee_suceso_sonido suceso)
{
	switch (suceso) {
	case EE_SUCESO_ATAQUE: return EE_BLOQUE_ATAQUE;
	case EE_SUCESO_ANDAR: return EE_BLOQUE_ANDAR;
	case EE_SUCESO_QUIETO: return EE_BLOQUE_QUIETO;
	case EE_SUCESO_QUIETO_2: return EE_BLOQUE_QUIETO_2;
	case EE_SUCESO_ESPECIAL: return EE_BLOQUE_ESPECIAL;
	case EE_SUCESO_MINA: return EE_BLOQUE_MINA;
	case EE_SUCESO_FORRAJE: return EE_BLOQUE_FORRAJE;
	case EE_SUCESO_GRANJA: return EE_BLOQUE_GRANJA;
	case EE_SUCESO_TALA: return EE_BLOQUE_TALA;
	case EE_SUCESO_OBRA: return EE_BLOQUE_OBRA;
	case EE_SUCESO_ANDAR_2: return EE_BLOQUE_ANDAR_2;
	default: return -1;
	}
}

static int32_t fila_valida(const ee_sonidos_db *db, int32_t fila)
{
	return ee_sonidos_fila(db, fila) ? fila : EE_SONIDO_NINGUNO;
}

int32_t ee_sonidos_resuelve_grafico(const ee_sonidos_db *db, int32_t grafico,
		ee_suceso_sonido suceso, int variante)
{
	int k = animacion_suceso(suceso);

	if (!db || k < 0 || variante < 0 || variante > 1 || grafico < 0 ||
		(uint32_t)grafico >= db->n_graficos || !db->graficos[grafico].presente)
		return EE_SONIDO_NINGUNO;
	return fila_valida(db, db->graficos[grafico].anim[k].sonido[variante]);
}

int32_t ee_sonidos_voz(const ee_sonidos_db *db, uint32_t objeto, int columna, unsigned epoca)
{
	const ee_sonido_objeto *o = ee_sonidos_objeto(db, objeto);
	int32_t desde = -1, fila;
	uint32_t i;

	if (!o || columna < 0 || columna >= EE_OBJ_COLUMNAS)
		return EE_SONIDO_NINGUNO;
	fila = o->sonido[columna];
	for (i = 0; i < db->n_cambios; i++) {
		const ee_sonido_cambio *c = &db->cambios[i];

		if (c->objeto == (int32_t)objeto && c->columna == columna && c->epoca > desde &&
			c->epoca <= (int32_t)epoca && ee_sonidos_fila(db, c->sonido)) {
			desde = c->epoca;
			fila = c->sonido;
		}
	}
	return fila_valida(db, fila);
}

int32_t ee_sonidos_resuelve(const ee_sonidos_db *db, uint32_t objeto,
		ee_suceso_sonido suceso, int variante)
{
	const ee_sonido_objeto *o = ee_sonidos_objeto(db, objeto);

	if (!o || variante < 0 || variante > 1)
		return EE_SONIDO_NINGUNO;
	switch (suceso) {
	case EE_SUCESO_CREADO:
		return variante ? EE_SONIDO_NINGUNO : fila_valida(db, o->sonido[EE_OBJ_CREADO]);
	case EE_SUCESO_SELECCION:
		return fila_valida(db, o->sonido[EE_OBJ_SELECCION_1 + variante]);
	case EE_SUCESO_ORDEN:
		return fila_valida(db, o->sonido[EE_OBJ_ORDEN_1 + variante]);
	case EE_SUCESO_MUERTE:
		return variante ? EE_SONIDO_NINGUNO : fila_valida(db, o->sonido[EE_OBJ_MUERTE]);
	case EE_SUCESO_IMPACTO:
		if (variante || o->proyectil <= 0)
			return EE_SONIDO_NINGUNO;
		o = ee_sonidos_objeto(db, (uint32_t)o->proyectil);
		return o ? fila_valida(db, o->sonido[EE_OBJ_MUERTE]) : EE_SONIDO_NINGUNO;
	default:
		return ee_sonidos_resuelve_grafico(db, o->grafico, suceso, variante);
	}
}

int ee_wav_decodifica(const void *datos, size_t tamano, ee_audio *audio)
{
	const unsigned char *p = (const unsigned char *)datos, *formato = NULL, *pcm = NULL;
	size_t pos = 12, largo_pcm = 0, i, total;
	uint32_t frecuencia;
	unsigned canales, bits, bloque;

	if (!audio)
		return -1;
	memset(audio, 0, sizeof *audio);
	if (!p || tamano < 12 || memcmp(p, "RIFF", 4) != 0 || memcmp(p + 8, "WAVE", 4) != 0)
		return -1;
	while (tamano - pos >= 8) {
		uint32_t largo = ee_u32(p + pos + 4);
		const unsigned char *cuerpo = p + pos + 8;
		size_t queda = tamano - pos - 8;

		if (largo > queda)
			return -1;
		if (memcmp(p + pos, "fmt ", 4) == 0 && !formato) {
			if (largo < 16)
				return -1;
			formato = cuerpo;
		} else if (memcmp(p + pos, "data", 4) == 0 && !pcm) {
			pcm = cuerpo;
			largo_pcm = largo;
		}
		/* Lo que siga a las muestras sobra, y en un fichero de la expansion
		 * (sp_cit_shot-8.wav) va mal alineado: le falta el byte de relleno. */
		if ((formato && pcm) || largo == queda)
			break;
		pos += 8 + (size_t)largo + (largo & 1u);
	}
	if (!formato || !pcm || ee_u16(formato) != 1)
		return -1;
	canales = ee_u16(formato + 2);
	frecuencia = ee_u32(formato + 4);
	bloque = ee_u16(formato + 12);
	bits = ee_u16(formato + 14);
	if ((canales != 1 && canales != 2) || (bits != 8 && bits != 16) ||
		bloque != canales * bits / 8 || !frecuencia || frecuencia > 192000 ||
		!largo_pcm || largo_pcm % bloque != 0 || largo_pcm > (size_t)INT32_MAX / 2)
		return -1;
	total = largo_pcm / (bits / 8);
	audio->muestras = (int16_t *)ee_malloc(total * sizeof *audio->muestras);
	for (i = 0; i < total; i++) {
		int valor;

		if (bits == 8) {
			valor = ((int)pcm[i] - 128) * 256;
		} else {
			valor = ee_u16(pcm + 2 * i);
			if (valor >= 32768)
				valor -= 65536;
		}
		audio->muestras[i] = (int16_t)valor;
	}
	audio->cuadros = (uint32_t)(largo_pcm / bloque);
	audio->frecuencia = frecuencia;
	audio->canales = (int)canales;
	audio->bits = (int)bits;
	return 0;
}

void ee_audio_libera(ee_audio *audio)
{
	if (!audio)
		return;
	free(audio->muestras);
	memset(audio, 0, sizeof *audio);
}
