/* SPDX-License-Identifier: GPL-3.0-only */
/* ee-sonidos: consulta y comprueba las tablas de sonido. No reproduce nada. */
#include "ee/ee.h"
#include "ee/mezclador.h"
#include "ee/mp3.h"
#include "ee/sonidos.h"
#include "ee/ssa.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ARCHIVOS_MAX 2

typedef struct {
	ee_ssa ssa[ARCHIVOS_MAX];
	int total;
} archivos;

static void uso(void)
{
	fprintf(stderr,
		"uso: ee-sonidos data.ssa [--base otro.ssa] [ORDEN]\n"
		"     ee-sonidos --mp3 tema.mp3 [salida.wav]\n"
		"  --lista                  todas las tablas (es la orden por defecto)\n"
		"  --objeto ID              sonidos de un objeto en cada suceso\n"
		"  --wav RUTA|FILA salida   decodifica un sonido a .wav de 16 bits\n"
		"  --prueba                 valida las tablas, decodifica todos los .wav y prueba la mezcla\n"
		"  --base otro.ssa          donde buscar los .wav que no esten en el primero\n"
		"                           (la expansion usa los del juego base)\n");
	exit(2);
}

/* Busca un fichero en los archivos, por orden. Devuelve el indice o -1. */
static int busca_fichero(const archivos *a, const char *ruta, int *cual)
{
	int i;

	for (i = 0; i < a->total; i++) {
		int indice = ee_ssa_find(&a->ssa[i], ruta);

		if (indice >= 0) {
			*cual = i;
			return indice;
		}
	}
	return -1;
}

static const char *ruta_fila(const ee_sonidos_db *db, int32_t fila)
{
	const ee_sonido *s = ee_sonidos_fila(db, fila);

	return s ? s->ruta : "-";
}

static void imprime_texto(const char *texto)
{
	char *utf8 = ee_latin1_to_utf8(texto, strlen(texto));

	fputs(utf8, stdout);
	free(utf8);
}

static void orden_lista(const ee_sonidos_db *db)
{
	uint32_t i;
	int k;

	printf("sonidos: fila id maximo categoria campo_12 bucle volumen ruta nombre\n");
	for (i = 0; i < db->n_sonidos; i++) {
		const ee_sonido *s = ee_sonidos_fila(db, (int32_t)i);

		if (!s)
			continue;
		printf("%5u %5u %u %u %2u %d %3u  %-36s ", i, s->id, s->maximo, s->categoria,
			s->campo_12, s->bucle, s->volumen, s->ruta);
		imprime_texto(s->nombre);
		putchar('\n');
	}
	printf("\nambientes: fila id volumen tono frecuencia intervalo ruta nombre\n");
	for (i = 0; i < db->n_ambientes; i++) {
		const ee_sonido_ambiente *a = &db->ambientes[i];

		if (a->sonido <= 0)
			continue;
		printf("%5u %5u  %.3f-%.3f  %.2f-%.2f  %.3f %3d  %-28s ", i, a->id,
			a->volumen_min, a->volumen_max, a->tono_min, a->tono_max, a->frecuencia,
			a->intervalo, ruta_fila(db, a->sonido));
		imprime_texto(a->nombre);
		putchar('\n');
	}
	printf("\nmusicas: fila id segmento parametros marcas nombre\n");
	for (i = 0; i < db->n_musicas; i++) {
		const ee_sonido_musica *m = &db->musicas[i];

		if (!m->segmento[0])
			continue;
		printf("%5u %5d  %s.sgt  %.3f %.1f %.0f  ", i, m->id, m->segmento,
			m->parametro[0], m->parametro[1], m->parametro[2]);
		for (k = 0; k < 16; k++)
			printf("%u", m->marcas[k]);
		printf("  %s\n", m->nombre);
	}
	printf("\ncalamidades: fila sonido sonido_2 nombre\n");
	for (i = 0; i < db->n_calamidades; i++) {
		const ee_sonido_calamidad *c = &db->calamidades[i];

		if (c->sonido[0] > 0 || c->sonido[1] > 0)
			printf("%5u  %s  %s  %s\n", i, ruta_fila(db, c->sonido[0]),
				ruta_fila(db, c->sonido[1]), c->nombre);
	}
	printf("\ncambios de voz: efecto objeto columna sonido\n");
	for (i = 0; i < db->n_cambios; i++)
		printf("%5u  %d  %d  %s\n", db->cambios[i].efecto, db->cambios[i].objeto,
			db->cambios[i].columna, ruta_fila(db, db->cambios[i].sonido));
}

static int orden_objeto(const ee_sonidos_db *db, uint32_t id)
{
	const ee_sonido_objeto *o = ee_sonidos_objeto(db, id);
	const ee_sonido_grafico *g = NULL;
	int suceso, variante, k;

	if (!o) {
		fprintf(stderr, "ee-sonidos: no existe el objeto %u\n", id);
		return 1;
	}
	if (o->grafico >= 0 && (uint32_t)o->grafico < db->n_graficos)
		g = &db->graficos[o->grafico];
	printf("objeto %u: %s (grafico %d", o->id, o->nombre, o->grafico);
	if (g)
		printf(", %s", g->nombre);
	printf(")\n");
	for (suceso = 0; suceso < EE_SUCESO_TOTAL; suceso++) {
		for (variante = 0; variante < 2; variante++) {
			int32_t fila = ee_sonidos_resuelve(db, id, (ee_suceso_sonido)suceso, variante);
			const ee_sonido *s = ee_sonidos_fila(db, fila);

			if (s)
				printf("  %-10s %d  fila %4d  %-34s volumen %3u%s\n",
					ee_suceso_nombre((ee_suceso_sonido)suceso), variante + 1, fila,
					s->ruta, s->volumen, s->bucle ? "  bucle" : "");
		}
	}
	if (!g)
		return 0;
	printf("  animaciones: numero, fotogramas, ms, fotograma de cada sonido\n");
	for (k = 0; k < EE_BLOQUE_TOTAL; k++) {
		const ee_sonido_anim *a = &g->anim[k];

		if (a->inicio || a->fin)
			printf("  %2d  %d..%d  %d ms  %d %d\n", k, a->inicio, a->fin,
				a->milisegundos, a->fotograma[0], a->fotograma[1]);
	}
	return 0;
}

static void pon_u32(unsigned char *p, uint32_t v)
{
	p[0] = (unsigned char)v;
	p[1] = (unsigned char)(v >> 8);
	p[2] = (unsigned char)(v >> 16);
	p[3] = (unsigned char)(v >> 24);
}

static void escribe_wav(const char *salida, const ee_audio *audio)
{
	unsigned char cabecera[44];
	size_t i, total = (size_t)audio->cuadros * (size_t)audio->canales;
	uint32_t bytes = (uint32_t)(total * 2);
	FILE *f = fopen(salida, "wb");
	int mal;

	if (!f)
		ee_fatal("no se pudo crear '%s'", salida);
	memcpy(cabecera, "RIFF----WAVEfmt ", 16);
	pon_u32(cabecera + 4, 36 + bytes);
	pon_u32(cabecera + 16, 16);
	pon_u32(cabecera + 20, 1u | (uint32_t)audio->canales << 16);
	pon_u32(cabecera + 24, audio->frecuencia);
	pon_u32(cabecera + 28, audio->frecuencia * (uint32_t)audio->canales * 2);
	pon_u32(cabecera + 32, (uint32_t)audio->canales * 2 | 16u << 16);
	memcpy(cabecera + 36, "data", 4);
	pon_u32(cabecera + 40, bytes);
	mal = fwrite(cabecera, 1, sizeof cabecera, f) != sizeof cabecera;
	for (i = 0; i < total && !mal; i++) {
		uint16_t v = (uint16_t)audio->muestras[i];

		mal = putc(v & 255, f) == EOF || putc(v >> 8, f) == EOF;
	}
	if (fclose(f) != 0 || mal)
		ee_fatal("no se pudo escribir '%s'", salida);
}

static int orden_wav(archivos *a, const ee_sonidos_db *db, const char *que, const char *salida)
{
	const ee_sonido *s = NULL;
	const char *ruta = que;
	char *fin;
	long numero = strtol(que, &fin, 10);
	int indice, cual = 0;
	void *datos = NULL;
	size_t tamano = 0;
	ee_audio audio;

	if (*que && !*fin) {
		if (numero > 0 && numero < (long)db->n_sonidos)
			s = ee_sonidos_fila(db, (int32_t)numero);
		if (!s)
			ee_fatal("la fila %s no tiene sonido", que);
		ruta = s->ruta;
	}
	indice = busca_fichero(a, ruta, &cual);
	if (indice < 0)
		ee_fatal("no esta '%s'", ruta);
	if (ee_ssa_read(&a->ssa[cual], (uint32_t)indice, &datos, &tamano) != 0)
		ee_fatal("no se pudo leer '%s'", ruta);
	if (ee_wav_decodifica(datos, tamano, &audio) != 0)
		ee_fatal("'%s' no es un .wav PCM de 8 o 16 bits", ruta);
	free(datos);
	escribe_wav(salida, &audio);
	printf("%s: %u cuadros, %u Hz, %d canal(es), %d bits de origen\n", ruta, audio.cuadros,
		audio.frecuencia, audio.canales, audio.bits);
	ee_audio_libera(&audio);
	return 0;
}

/* --- Pruebas --- */

/* Cuenta una cita a dbsounds.dat. Devuelve 1 si apunta a una fila vacia. */
static int cita(const ee_sonidos_db *db, unsigned char *citadas, int32_t fila, uint32_t *citas)
{
	if (fila == 0 || fila == EE_SONIDO_NINGUNO)
		return 0;
	(*citas)++;
	if (!ee_sonidos_fila(db, fila))
		return 1;
	citadas[fila] = 1;
	return 0;
}

static int informe_citas(const char *tabla, uint32_t citas, int malas)
{
	printf("  %-16s %5u citas, %d a filas vacias\n", tabla, citas, malas);
	return malas;
}

static int prueba_citas(const ee_sonidos_db *db)
{
	unsigned char *citadas = (unsigned char *)ee_calloc(db->n_sonidos, 1);
	uint32_t i, citas, sin_citar = 0;
	int k, j, malas, mal = 0;

	printf("citas\n");
	for (citas = 0, malas = 0, i = 0; i < db->n_objetos; i++)
		for (k = 0; k < EE_OBJ_COLUMNAS; k++)
			malas += cita(db, citadas, db->objetos[i].sonido[k], &citas);
	mal += informe_citas("dbobjects", citas, malas);
	for (citas = 0, malas = 0, i = 0; i < db->n_graficos; i++)
		for (k = 0; k < EE_BLOQUE_TOTAL; k++)
			for (j = 0; j < 2 && db->graficos[i].presente; j++)
				malas += cita(db, citadas, db->graficos[i].anim[k].sonido[j], &citas);
	mal += informe_citas("dbgraphics", citas, malas);
	for (citas = 0, malas = 0, i = 0; i < db->n_ambientes; i++)
		malas += cita(db, citadas, db->ambientes[i].sonido, &citas);
	mal += informe_citas("dbambientsounds", citas, malas);
	for (citas = 0, malas = 0, i = 0; i < db->n_calamidades; i++)
		for (j = 0; j < 2; j++)
			malas += cita(db, citadas, db->calamidades[i].sonido[j], &citas);
	mal += informe_citas("dbcalamity", citas, malas);
	for (citas = 0, malas = 0, i = 0; i < db->n_cambios; i++)
		malas += cita(db, citadas, db->cambios[i].sonido, &citas);
	mal += informe_citas("dbeffects", citas, malas);
	printf("  sin citar:");
	for (i = 0; i < db->n_sonidos; i++)
		if (ee_sonidos_fila(db, (int32_t)i) && !citadas[i]) {
			printf(" %u", i);
			sin_citar++;
		}
	printf("  (%u)\n", sin_citar);
	free(citadas);
	return mal;
}

static void prueba_ficheros(const archivos *a, const ee_sonidos_db *db)
{
	uint32_t i, j, filas = 0, propios = 0, ajenos = 0, faltan = 0, sobran = 0;

	printf("ficheros\n");
	for (i = 0; i < db->n_sonidos; i++) {
		const ee_sonido *s = ee_sonidos_fila(db, (int32_t)i);
		int cual = 0;

		if (!s)
			continue;
		filas++;
		if (busca_fichero(a, s->ruta, &cual) < 0) {
			if (a->total > 1)
				printf("  falta %s (fila %u, %s)\n", s->ruta, i, s->nombre);
			faltan++;
		} else if (cual == 0) {
			propios++;
		} else {
			ajenos++;
		}
	}
	for (i = 0; i < a->ssa[0].n_entries; i++) {
		const char *ruta = a->ssa[0].entries[i].path;

		if (strncmp(ruta, "sounds/", 7) != 0)
			continue;
		for (j = 0; j < db->n_sonidos; j++) {
			const ee_sonido *s = ee_sonidos_fila(db, (int32_t)j);

			if (s && ee_ssa_find(&a->ssa[0], s->ruta) == (int)i)
				break;
		}
		if (j == db->n_sonidos) {
			printf("  sin fila: %s\n", ruta);
			sobran++;
		}
	}
	printf("  %u filas con ruta: %u en este archivo, %u en --base, %u sin fichero; %u ficheros sin fila\n",
		filas, propios, ajenos, faltan, sobran);
}

/* Lee cada .wav dos veces: entero y cortado. La copia tiene el tamano justo para
 * que el analizador de memoria vea cualquier lectura de mas. */
static int prueba_wavs(archivos *a)
{
	uint32_t i, wavs = 0, otros = 0, mal = 0, resumen = 2166136261u;
	uint32_t por_formato[2][2] = { { 0, 0 }, { 0, 0 } };
	uint64_t cuadros = 0;
	ee_ssa *ssa = &a->ssa[0];

	for (i = 0; i < ssa->n_entries; i++) {
		const char *ruta = ssa->entries[i].path;
		void *datos = NULL;
		size_t tamano = 0, corte, k;
		ee_audio audio;

		if (strncmp(ruta, "sounds/", 7) != 0)
			continue;
		if (strcmp(ee_ssa_ext(ruta), ".wav") != 0) {
			otros++;
			continue;
		}
		wavs++;
		if (ee_ssa_read(ssa, i, &datos, &tamano) != 0 ||
			ee_wav_decodifica(datos, tamano, &audio) != 0) {
			printf("  no se decodifica: %s\n", ruta);
			free(datos);
			mal++;
			continue;
		}
		por_formato[audio.bits == 16][audio.canales == 2]++;
		cuadros += audio.cuadros;
		for (k = 0; k < (size_t)audio.cuadros * (size_t)audio.canales; k++)
			resumen = (resumen ^ (uint16_t)audio.muestras[k]) * 16777619u;
		ee_audio_libera(&audio);
		for (corte = 0; corte < 64 && corte < tamano; corte++) {
			unsigned char *trozo = (unsigned char *)ee_malloc(corte + 1);

			memcpy(trozo, datos, corte);
			trozo = (unsigned char *)ee_realloc(trozo, corte ? corte : 1);
			if (ee_wav_decodifica(trozo, corte, &audio) == 0) {
				printf("  acepta cortado a %u: %s\n", (unsigned)corte, ruta);
				ee_audio_libera(&audio);
				mal++;
			}
			free(trozo);
		}
		free(datos);
	}
	printf("audio\n  %u .wav: 8 bits mono %u, 8 bits estereo %u, 16 bits mono %u, 16 bits estereo %u; %u fallos\n",
		wavs, por_formato[0][0], por_formato[0][1], por_formato[1][0], por_formato[1][1], mal);
	if (!wavs) {
		printf("  no se ha encontrado ningun .wav\n");
		mal++;
	}
	printf("  %llu cuadros, resumen %08x; %u ficheros que no son .wav\n",
		(unsigned long long)cuadros, resumen, otros);
	return (int)mal;
}

/* Tablas cortadas y con bytes cambiados: tienen que rechazarse o leerse sin salir
 * del bufer. Cortada nunca puede darse por buena. */
static int prueba_danos(ee_ssa *ssa)
{
	uint32_t azar = 12345, cortes = 0, cambios = 0, aceptadas = 0;
	unsigned tabla;
	int mal = 0;

	for (tabla = 1; tabla < EE_TABLA_TODAS; tabla <<= 1) {
		int indice = ee_ssa_find(ssa, ee_sonidos_ruta_tabla(tabla));
		void *datos = NULL;
		size_t tamano = 0, corte;
		int k;

		if (indice < 0 || ee_ssa_read(ssa, (uint32_t)indice, &datos, &tamano) != 0)
			continue;
		for (k = 0; k < 160; k++) {
			unsigned char *copia;
			ee_sonidos_db db;

			memset(&db, 0, sizeof db);
			azar = azar * 1103515245u + 12345u;
			if (k < 40)
				corte = (size_t)k;
			else if (k < 60)
				corte = tamano - (size_t)(k - 39);
			else if (k < 100)
				corte = (size_t)(azar >> 4) % tamano;
			else
				corte = tamano;
			if (corte > tamano)
				corte = tamano;
			copia = (unsigned char *)ee_malloc(corte ? corte : 1);
			memcpy(copia, datos, corte);
			if (k >= 100) {
				int veces;

				for (veces = 0; veces < 1 + k % 7; veces++) {
					azar = azar * 1103515245u + 12345u;
					/* la mitad de las veces, en el recuento o la primera fila */
					copia[(azar >> 4) % (k & 1 ? 140u : (uint32_t)tamano)] =
						k % 3 ? 255 : (unsigned char)(azar >> 20);
				}
			}
			if (ee_sonidos_lee_tabla(&db, tabla, copia, corte) == 0) {
				uint32_t i;
				int s;

				if (corte < tamano) {
					printf("  %s cortada a %u se da por buena\n",
						ee_sonidos_ruta_tabla(tabla), (unsigned)corte);
					mal++;
				}
				for (i = 0; i < 1000; i += 37)
					for (s = 0; s < EE_SUCESO_TOTAL; s++)
						ee_sonidos_resuelve(&db, i, (ee_suceso_sonido)s, (int)(i & 1));
				aceptadas++;
			}
			if (corte < tamano)
				cortes++;
			else
				cambios++;
			ee_sonidos_libera(&db);
			free(copia);
		}
		free(datos);
	}
	printf("danos\n  %u tablas cortadas y %u con bytes cambiados (%u legibles); %d fallos\n",
		cortes, cambios, aceptadas, mal);
	return mal;
}

/* Mezclador: sin recortes ni saltos, y dentro de sus topes. Usa tonos sinteticos. */
static int prueba_mezclador(void)
{
	static int16_t liso[22050], fuerte[22050], salida[2 * 441];
	ee_mezclador m;
	ee_mezcla_pedido p;
	int i, k, ultimo = 0, salto = 0, pico = 0, voces = 0, mal = 0;

	for (i = 0; i < 22050; i++) {
		liso[i] = 20000;
		fuerte[i] = i / 50 % 2 ? 32767 : -32768;
	}
	/* una senal constante: cualquier salto lo pone el mezclador, al entrar, al acabar, al
	 * cortarla otra de su canal o al cambiar el volumen */
	ee_mezclador_inicia(&m, 44100);
	memset(&p, 0, sizeof p);
	p.muestras = liso;
	p.cuadros = 22050;
	p.frecuencia = 22050;
	p.canales = 1;
	p.canal = 1;
	p.volumen = 1.0f;
	for (i = 0; i < 300; i++) {
		if (i == 0 || i == 30 || i == 140) {
			p.clave = i;
			mal += !ee_mezclador_suena(&m, &p);
		}
		if (i == 60)
			ee_mezclador_volumen(&m, EE_MEZCLA_INTERFAZ, 0.2f);
		ee_mezclador_mezcla(&m, salida, 441);
		for (k = 0; k < 441; k++) {
			int d = abs(salida[2 * k] - ultimo);

			salto = d > salto ? d : salto;
			ultimo = salida[2 * k];
		}
	}
	mal += salto > 600 || ultimo != 0;
	/* mucho mas de lo que cabe, y todo a la vez */
	ee_mezclador_inicia(&m, 44100);
	p.muestras = fuerte;
	p.canal = 0;
	p.copias = 2;
	p.grupo = EE_MEZCLA_MUNDO;
	for (i = 0; i < 300; i++) {
		int iguales = 0;

		for (k = 0; k < 10; k++) {
			p.clave = 1 + (i * 10 + k) % 97;
			p.prioridad = k % 6;
			p.volumen = 0.2f + 0.08f * (float)k;
			p.lado = 0.2f * (float)k - 1.0f;
			(void)ee_mezclador_suena(&m, &p);
		}
		ee_mezclador_mezcla(&m, salida, 441);
		for (k = 0; k < 2 * 441; k++)
			pico = abs(salida[k]) > pico ? abs(salida[k]) : pico;
		k = ee_mezclador_voces(&m);
		voces = k > voces ? k : voces;
		for (k = 0; k < EE_MEZCLA_HUECOS; k++)
			iguales += m.voz[k].viva == 1 && m.voz[k].p.clave == 1;
		mal += iguales > 2;
	}
	mal += pico > (int)EE_MEZCLA_TECHO + 1 || pico < 20000 || voces != EE_MEZCLA_VOCES;
	printf("mezclador\n  salto mayor %d; con %lu voces lanzadas, %d a la vez y la suma en %.0f, la "
		"salida llega a %d; %d fallos\n", salto, m.lanzadas, voces, (double)m.pico, pico, mal);
	return mal;
}

static int orden_prueba(archivos *a, const ee_sonidos_db *db)
{
	uint32_t i, graficos = 0;
	int mal = 0;

	for (i = 0; i < db->n_graficos; i++)
		graficos += (uint32_t)db->graficos[i].presente;
	printf("tablas\n  sonidos %u, objetos %u, graficos %u de %u, ambientes %u, musicas %u, "
		"calamidades %u, cambios de voz %u\n", db->n_sonidos, db->n_objetos, graficos,
		db->n_graficos, db->n_ambientes, db->n_musicas, db->n_calamidades, db->n_cambios);
	if (db->tablas != EE_TABLA_TODAS) {
		printf("  faltan tablas o estan danadas: mascara %u de %u\n", db->tablas,
			(unsigned)EE_TABLA_TODAS);
		mal++;
	}
	mal += prueba_citas(db);
	prueba_ficheros(a, db);
	mal += prueba_wavs(a);
	mal += prueba_danos(&a->ssa[0]);
	mal += prueba_mezclador();
	printf("%s\n", mal ? "FALLO" : "todo bien");
	return mal ? 1 : 0;
}

/* --- MP3 --- */

typedef struct {
	const unsigned char *datos;
	size_t tamano, pos;
} memoria;

static size_t lee_memoria(void *datos, void *destino, size_t n)
{
	memoria *m = (memoria *)datos;

	n = n < m->tamano - m->pos ? n : m->tamano - m->pos;
	memcpy(destino, m->datos + m->pos, n);
	m->pos += n;
	return n;
}

/* Decodifica un tema en memoria y devuelve sus cuadros. `audio` puede ser NULL. */
static unsigned long decodifica_mp3(const unsigned char *datos, size_t tamano, ee_audio *audio,
		unsigned long *tramas, unsigned long *malas)
{
	int16_t trama[2 * EE_MP3_CUADROS];
	memoria m;
	unsigned long total = 0, sitio = 0;
	uint32_t frecuencia = 0;
	ee_mp3 *d;
	int n;

	m.datos = datos;
	m.tamano = tamano;
	m.pos = 0;
	d = ee_mp3_abre(lee_memoria, &m);
	while ((n = ee_mp3_lee(d, trama, &frecuencia)) > 0) {
		if (audio && total + (unsigned long)n > sitio) {
			sitio = 2 * sitio + EE_MP3_CUADROS;
			audio->muestras = (int16_t *)ee_realloc(audio->muestras, sitio * 4);
		}
		if (audio)
			memcpy(audio->muestras + 2 * total, trama, (size_t)n * 4);
		total += (unsigned long)n;
	}
	ee_mp3_cuenta(d, tramas, malas);
	ee_mp3_cierra(d);
	if (audio) {
		audio->cuadros = (uint32_t)total;
		audio->frecuencia = frecuencia;
		audio->canales = 2;
	}
	return total;
}

static int orden_mp3(const char *ruta, const char *salida)
{
	unsigned char *datos = NULL, *copia;
	size_t tamano = 0, leidos, corto;
	unsigned long tramas, malas, cuadros = 0;
	uint32_t azar = 12345;
	ee_audio audio;
	FILE *f = fopen(ruta, "rb");
	int i, k;

	if (!f)
		ee_fatal("no se pudo abrir '%s'", ruta);
	do {
		datos = (unsigned char *)ee_realloc(datos, tamano + 65536);
		leidos = fread(datos + tamano, 1, 65536, f);
		tamano += leidos;
	} while (leidos);
	fclose(f);
	memset(&audio, 0, sizeof audio);
	if (!decodifica_mp3(datos, tamano, &audio, &tramas, &malas))
		ee_fatal("'%s' no es un MP3 que se sepa leer", ruta);
	printf("%s: %.2f s a %u Hz, %lu tramas, %lu malas\n", ruta, (double)audio.cuadros /
		audio.frecuencia, audio.frecuencia, tramas, malas);
	if (salida)
		escribe_wav(salida, &audio);
	ee_audio_libera(&audio);
	/* cortado y con bytes cambiados: tiene que acabar siempre */
	corto = tamano < 100000 ? tamano : 100000;
	copia = (unsigned char *)ee_malloc(corto);
	for (i = 0; i < 60; i++) {
		size_t largo = i % 3 ? corto : corto * (size_t)i / 60;

		memcpy(copia, datos, corto);
		for (k = 0; k < i * i; k++) {
			azar = azar * 1664525u + 1013904223u;
			copia[(azar >> 8) % corto] = (unsigned char)(azar >> 3);
		}
		cuadros += decodifica_mp3(copia, largo, NULL, &tramas, &malas);
	}
	printf("  60 copias danadas: %lu cuadros\n", cuadros);
	free(copia);
	free(datos);
	return 0;
}

int main(int argc, char **argv)
{
	archivos a;
	ee_sonidos_db db;
	const char *orden = "--lista", *uno = NULL, *dos = NULL, *base = NULL;
	int i, rc = 0;

	if ((argc == 3 || argc == 4) && !strcmp(argv[1], "--mp3"))
		return orden_mp3(argv[2], argc == 4 ? argv[3] : NULL);
	if (argc < 2 || argv[1][0] == '-')
		uso();
	for (i = 2; i < argc; i++) {
		if (strcmp(argv[i], "--base") == 0 && i + 1 < argc) {
			base = argv[++i];
		} else if (strcmp(argv[i], "--lista") == 0 || strcmp(argv[i], "--prueba") == 0) {
			orden = argv[i];
		} else if (strcmp(argv[i], "--objeto") == 0 && i + 1 < argc) {
			orden = argv[i];
			uno = argv[++i];
		} else if (strcmp(argv[i], "--wav") == 0 && i + 2 < argc) {
			orden = argv[i];
			uno = argv[++i];
			dos = argv[++i];
		} else {
			uso();
		}
	}
	memset(&a, 0, sizeof a);
	if (ee_ssa_open(&a.ssa[0], argv[1]) != 0)
		ee_fatal("no se pudo abrir '%s'", argv[1]);
	a.total = 1;
	if (base) {
		if (ee_ssa_open(&a.ssa[1], base) != 0)
			ee_fatal("no se pudo abrir '%s'", base);
		a.total = 2;
	}
	if (ee_sonidos_carga(&a.ssa[0], &db) != 0)
		ee_fatal("faltan las tablas de sonido o estan danadas");
	if (strcmp(orden, "--prueba") == 0) {
		rc = orden_prueba(&a, &db);
	} else if (strcmp(orden, "--objeto") == 0) {
		char *fin;
		unsigned long id = strtoul(uno, &fin, 10);

		if (uno[0] < '0' || uno[0] > '9' || *fin)
			uso();
		rc = orden_objeto(&db, (uint32_t)id);
	} else if (strcmp(orden, "--wav") == 0) {
		rc = orden_wav(&a, &db, uno, dos);
	} else {
		orden_lista(&db);
	}
	ee_sonidos_libera(&db);
	for (i = 0; i < a.total; i++)
		ee_ssa_close(&a.ssa[i]);
	return rc;
}
