/* SPDX-License-Identifier: GPL-3.0-only */
/* Civilizaciones sin ventana: lista, detalle y prueba con los datos del juego.
 *
 *   ee-civ data.ssa                      lista
 *   ee-civ data.ssa NOMBRE               sus bonificaciones
 *   ee-civ data.ssa NOMBRE ID_DE_OBJETO  lo que le toca a ese objeto
 *   ee-civ data.ssa --prueba [CARPETA]   comprueba valores concretos, los .civ de ida y
 *                                        vuelta y el presupuesto; con una carpeta vacia,
 *                                        tambien guardar, cambiar y borrar las propias
 *   ee-civ data.ssa --partida            lo que hacen en una partida */
#include "ee/civ.h"
#include "ee/guardado.h"
#include "ee/civ-propias.h"
#include "ee/religion.h"
#include "ee/skirmish.h"
#include "ee/techtree.h"
#include "ee/textos.h"
#include "ee/ee.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* En tanto por ciento y sin coma, para que la salida no dependa del redondeo. */
static int ciento(float parte)
{
	return (int)(parte * 100.0f + 0.5f);
}

static void imprime_suma(const ee_civ_suma *s)
{
	unsigned a;

	for (a = 1; a < EE_CIV_ATRIBUTOS; a++)
		if (s->parte[a] != 0.0f)
			printf("  %s +%d %%\n", ee_civ_atributo_nombre(a), ciento(s->parte[a]));
}

static void detalle(const ee_civ_db *db, const ee_civ *c)
{
	unsigned i;

	printf("%s: %u bonificaciones, coste %d, con encarecimiento y poder %d, desconocidas %u\n",
		c->nombre, c->n_bonos, ciento(c->coste), ee_civ_gastado(db, c), c->n_desconocidos);
	for (i = 0; i < c->n_bonos; i++) {
		const ee_civ_bono *b = &c->bonos[i];

		printf("  %-36s %-28s %3d %%  coste %d\n", db->categorias[b->categoria].nombre,
			ee_civ_atributo_nombre(b->atributo), ciento(b->parte), ee_civ_coste_bono(db, c, i));
	}
	for (i = 0; i < c->n_poderes; i++)
		printf("  poder%s: %s, coste %d\n",
			ee_civ_poder_se_aplica(c->poder[i]->numero) ? "" : " (no se aplica)",
			c->poder[i]->nombre, ciento(c->poder[i]->coste));
}

static int fallos, comprobaciones;

static void comprueba(int bien, const char *que)
{
	comprobaciones++;
	if (!bien) {
		fallos++;
		printf("FALLO: %s\n", que);
	}
}

/* Parte, en tanto por ciento, que da la civilizacion al objeto. */
static int toca(const ee_civ_db *db, const ee_economy_db *eco, const char *civ,
		uint32_t objeto, unsigned atributo)
{
	ee_civ_suma s;

	ee_civ_suma_objeto(db, ee_civ_buscar(db, civ), eco, objeto, &s);
	return ciento(s.parte[atributo]);
}

static int jugador(const ee_civ_db *db, const char *civ, unsigned atributo)
{
	ee_civ_suma s;

	ee_civ_suma_jugador(db, ee_civ_buscar(db, civ), &s);
	return ciento(s.parte[atributo]);
}

static const char *poder(const ee_civ_db *db, const char *civ)
{
	const ee_civ *c = ee_civ_buscar(db, civ);

	return c && c->n_poderes ? c->poder[0]->nombre : "";
}

static int categoria(const ee_civ_db *db, const char *nombre)
{
	unsigned i;

	for (i = 0; i < db->n_categorias; i++)
		if (!strcmp(db->categorias[i].nombre, nombre))
			return (int)i;
	return 0;
}

/* Los .civ del archivo: leidos y vueltos a escribir son los mismos bytes, y cortados o
 * cambiados se rechazan o dan una civilizacion que se puede volver a leer. */
static void prueba_ficheros(ee_ssa *archivo, const ee_civ_db *db)
{
	unsigned char salida[EE_CIV_FICHERO_MAX], otra[EE_CIV_FICHERO_MAX];
	uint32_t i, azar = 1;
	unsigned leidos = 0, iguales = 0, cortados = 0, raros = 0;
	ee_civ c, d;

	for (i = 0; i < archivo->n_entries; i++) {
		const char *ruta = archivo->entries[i].path;
		size_t largo = strlen(ruta), n = 0, m, k;
		unsigned char *b;
		void *datos = NULL;

		if (largo < 4 || strcmp(ruta + largo - 4, ".civ") ||
				ee_ssa_read(archivo, i, &datos, &n) != 0)
			continue;
		b = (unsigned char *)datos;
		leidos++;
		iguales += ee_civ_leer(db, b, n, &c) == 0 &&
			ee_civ_escribir(db, &c, salida, sizeof salida) == n && !memcmp(salida, b, n);
		comprueba(ee_civ_escribir(db, &c, salida, n - 1) == 0, "no escribe donde no cabe");
		for (k = 0; k < n; k++) {
			/* en un bloque de su tamano, para que ASan vea si se sale */
			unsigned char *corto = (unsigned char *)ee_malloc(k ? k : 1);

			memcpy(corto, b, k);
			cortados += ee_civ_leer(db, corto, k, &d) == 0;
			free(corto);
		}
		for (k = 0; k < 2000; k++) {
			unsigned char *malo = (unsigned char *)ee_malloc(n);

			memcpy(malo, b, n);
			azar = azar * 1664525u + 1013904223u;
			malo[(azar >> 8) % n] = (unsigned char)(azar >> 24);
			if (k & 1)
				malo[(azar >> 12) % n] ^= (unsigned char)(1u << (azar >> 29));
			if (ee_civ_leer(db, malo, n, &d) == 0) {
				m = ee_civ_escribir(db, &d, salida, sizeof salida);
				raros += !m || ee_civ_leer(db, salida, m, &c) != 0 ||
					ee_civ_escribir(db, &c, otra, sizeof otra) != m ||
					memcmp(salida, otra, m) != 0 ||
					ee_civ_gastado(db, &c) != ee_civ_gastado(db, &d);
			}
			free(malo);
		}
		free(datos);
	}
	comprueba(leidos == db->n_civs && iguales == leidos, "los .civ del juego, byte a byte");
	comprueba(cortados == 0, "ningun .civ cortado se acepta");
	comprueba(raros == 0, "los .civ cambiados siguen siendo coherentes");
	printf("%u .civ: %u iguales de ida y vuelta\n", leidos, iguales);
}

/* Costes y encarecimiento que da la guia oficial de The Art of Conquest (paginas 164 a
 * 174), con su ejemplo de los bombarderos. */
static void prueba_constructor(const ee_civ_db *db)
{
	static const struct {
		const char *nombre;
		int encarece;
	} guia[] = {
		{ "Aircraft - Bombers", 2 }, { "Aircraft - Fighters", 2 }, { "Aircraft - Helicopters", 2 },
		{ "Archers - Foot", 4 }, { "Cavalry - Ranged", 4 }, { "Cavalry - Sword", 3 },
		{ "Civ - Citizens", 2 }, { "Civ - Bldgs, Walls, Towers", 3 }, { "Civ - Economy", 6 },
		{ "Civ - General", 0 }, { "Mechs - Combat", 4 }, { "Mechs - Ultra", 2 },
		{ "Field Cannon & AT Guns", 4 }, { "Infantry - Ranged", 5 }, { "Infantry - Sword", 3 },
		{ "Religion - Priests", 2 }, { "Ships - Battleships, Carriers", 3 },
		{ "Siege Weapons", 2 }, { "Tanks", 4 }
	};
	static ee_civ c;
	unsigned b = (unsigned)categoria(db, "Aircraft - Bombers"), i, a;
	unsigned eco = (unsigned)categoria(db, "Civ - Economy");
	const ee_civ *griegos = ee_civ_buscar(db, "classical greece");
	int rc, antes;

	for (i = 0; i < sizeof guia / sizeof *guia; i++)
		comprueba(db->categorias[categoria(db, guia[i].nombre)].encarece == guia[i].encarece,
			guia[i].nombre);
	memset(&c, 0, sizeof c);
	snprintf(c.nombre, sizeof c.nombre, "Prueba");
	comprueba(ee_civ_precio(db, &c, b, EE_CIV_DANO_AREA) == 5 &&
		ee_civ_precio(db, &c, b, EE_CIV_VIDA) == 2, "bombarderos: precio de partida");
	comprueba(ee_civ_pon(db, &c, b, EE_CIV_VELOCIDAD) == 0 &&
		ee_civ_precio(db, &c, b, EE_CIV_DANO_AREA) == 7 &&
		ee_civ_precio(db, &c, b, EE_CIV_VIDA) == 4, "bombarderos: con velocidad, +2");
	comprueba(ee_civ_pon(db, &c, b, EE_CIV_VIDA) == 0 && ee_civ_gastado(db, &c) == 6 &&
		ee_civ_precio(db, &c, b, EE_CIV_MENOS_COSTE) == 10, "bombarderos: con vida, +4");
	comprueba(ee_civ_precio(db, &c, eco, EE_CIV_ORO) == 11, "las demas no se encarecen");
	comprueba(ee_civ_pon(db, &c, b, EE_CIV_VIDA) == EE_CIV_NO_HAY, "no se repite");
	comprueba(ee_civ_pon(db, &c, b, EE_CIV_ALCANCE) == EE_CIV_NO_HAY &&
		ee_civ_pon(db, &c, 63, 1) == EE_CIV_NO_HAY && ee_civ_pon(db, &c, b, 60) == EE_CIV_NO_HAY,
		"no se pone lo que no se ofrece");
	ee_civ_quita(&c, b, EE_CIV_VELOCIDAD);
	comprueba(ee_civ_gastado(db, &c) == 2 && c.n_bonos == 1, "al quitar se devuelven");
	/* todo lo que se pueda: nunca pasa del presupuesto */
	for (i = 0; i < db->n_categorias; i++)
		for (a = 1; a < EE_CIV_ATRIBUTOS; a++) {
			antes = ee_civ_gastado(db, &c);
			rc = ee_civ_pon(db, &c, i, a);
			comprueba(ee_civ_gastado(db, &c) <= EE_CIV_PRESUPUESTO &&
				(rc == 0 || ee_civ_gastado(db, &c) == antes), "no se pasa de puntos");
		}
	if (db->n_poderes) {
		comprueba(ee_civ_pon_poder(db, &c, 0) == EE_CIV_SIN_PUNTOS && !c.n_poderes,
			"sin puntos para un poder");
		memset(&c, 0, sizeof c);
		comprueba(ee_civ_pon_poder(db, &c, 0) == 0 && ee_civ_gastado(db, &c) == 25 &&
			ee_civ_pon_poder(db, &c, 2) == 0 && ee_civ_gastado(db, &c) == 55, "dos poderes");
		comprueba(ee_civ_pon_poder(db, &c, 2) == EE_CIV_NO_HAY &&
			ee_civ_pon_poder(db, &c, 1) == EE_CIV_SIN_HUECO && c.n_poderes == 2,
			"ni repetido ni un tercero");
		comprueba(ee_civ_pon(db, &c, b, EE_CIV_VIDA) == 0 && c.pos_poder[0] == 1 &&
			c.pos_poder[1] == 1, "los poderes, detras de las mejoras");
		{
			unsigned char bytes[EE_CIV_FICHERO_MAX];
			size_t largo = ee_civ_escribir(db, &c, bytes, sizeof bytes);
			ee_civ leida;

			comprueba(largo && ee_civ_leer(db, bytes, largo, &leida) == 0 &&
				!leida.n_desconocidos && leida.n_poderes == 2 && leida.poder[0] == c.poder[0] &&
				leida.poder[1] == c.poder[1] && ee_civ_gastado(db, &leida) == ee_civ_gastado(db, &c),
				"dos poderes: escritos y leidos");
			/* con el segundo repetido solo cuenta uno */
			memcpy(bytes + largo - 4, bytes + largo - 8, 4);
			comprueba(ee_civ_leer(db, bytes, largo, &leida) == 0 && leida.n_poderes == 1 &&
				leida.n_desconocidos == 1, "un poder repetido no se aplica");
		}
		ee_civ_quita(&c, b, EE_CIV_VIDA);
		ee_civ_quita_poder(&c, db->poderes[0].numero);
		comprueba(c.n_poderes == 1 && c.poder[0] == &db->poderes[2] && !c.poder[1] &&
			ee_civ_gastado(db, &c) == 30, "quitar el primero deja el segundo");
		ee_civ_quita_poder(&c, db->poderes[2].numero);
		comprueba(!c.n_poderes && ee_civ_gastado(db, &c) == 0, "y sin ninguno no gasta");
	}
	comprueba(griegos && ee_civ_gastado(db, griegos) == (db->n_poderes ? 125 : 100),
		"griegos: 100 puntos, mas 25 del poder");
}

static void escribe_mal(const char *carpeta, const char *nombre, const void *datos, size_t n)
{
	char ruta[EE_CIV_RUTA + 64];
	FILE *f;

	snprintf(ruta, sizeof ruta, "%s/%s", carpeta, nombre);
	f = fopen(ruta, "wb");
	comprueba(f && fwrite(datos, 1, n, f) == n && fclose(f) == 0, nombre);
}

static void prueba_propias(const ee_civ_db *db, const char *dentro)
{
	char carpeta[EE_CIV_RUTA], fichero[EE_CIV_FICHERO] = "", otro[EE_CIV_FICHERO] = "", error[128];
	char ruta[64];
	static unsigned char grande[5000];
	ee_civ_propia *l;
	ee_civ c, d;
	size_t n, i;

	comprueba(ee_civ_carpeta("/a/partidas", ruta, sizeof ruta) == 0 &&
		!strcmp(ruta, "/a/civilizaciones"), "carpeta junto a la de partidas");
	comprueba(ee_civ_carpeta("/a/otra/", ruta, sizeof ruta) == 0 &&
		!strcmp(ruta, "/a/otra/civilizaciones"), "carpeta dentro de la pedida");
	comprueba(ee_civ_carpeta("", ruta, sizeof ruta) == -1 &&
		ee_civ_carpeta("/a/partidas", ruta, 8) == -1, "sin carpeta o sin sitio");
	if (ee_civ_carpeta(dentro, carpeta, sizeof carpeta) != 0)
		ee_fatal("carpeta no valida: '%s'", dentro);
	ee_civ_propias_lista(carpeta, db, &l, &n);
	if (n)
		ee_fatal("'%s' tiene que estar vacia", carpeta);
	memset(&c, 0, sizeof c);
	(void)ee_civ_pon(db, &c, 0, EE_CIV_POBLACION);
	(void)ee_civ_pon(db, &c, 1, EE_CIV_ATAQUE);
	comprueba(ee_civ_propias_guarda(carpeta, db, &c, fichero, error, sizeof error) == -1,
		"sin nombre no se guarda");
	snprintf(c.nombre, sizeof c.nombre, "babylon");
	comprueba(ee_civ_propias_guarda(carpeta, db, &c, fichero, error, sizeof error) == -1,
		"nombre del juego no se guarda");
	snprintf(c.nombre, sizeof c.nombre, "../..\\Espa\xf1" "a: \"uno\"");
	comprueba(ee_civ_propias_guarda(carpeta, db, &c, fichero, error, sizeof error) == 0 &&
		!strcmp(fichero, "______Espana_ _uno_.civ"), "nombre de fichero saneado");
	comprueba(ee_civ_obtener(db, carpeta, "../..\\ESPA\xf1" "A: \"UNO\"", &d) == EE_CIV_PROPIA &&
		d.n_bonos == 2 && ee_civ_gastado(db, &d) == ee_civ_gastado(db, &c), "propia por nombre");
	comprueba(ee_civ_obtener(db, carpeta, "Babylon", &d) == EE_CIV_DEL_JUEGO &&
		ee_civ_obtener(db, NULL, "nadie", &d) == EE_CIV_FALTA, "del juego por nombre");
	/* otra con el mismo nombre de fichero, y la misma con otro nombre */
	c.nombre[0] = '_';
	comprueba(ee_civ_propias_guarda(carpeta, db, &c, otro, error, sizeof error) == 0 &&
		!strcmp(otro, "______Espana_ _uno_-2.civ"), "dos nombres con el mismo fichero");
	comprueba(ee_civ_propias_guarda(carpeta, db, &c, fichero, error, sizeof error) == -1,
		"nombre repetido");
	snprintf(c.nombre, sizeof c.nombre, "con");
	comprueba(ee_civ_propias_guarda(carpeta, db, &c, otro, error, sizeof error) == 0 &&
		!strcmp(otro, "_on.civ"), "cambio de nombre y nombre reservado");
	ee_civ_propias_lista(carpeta, db, &l, &n);
	comprueba(n == 2, "el fichero anterior ya no esta");
	free(l);
	/* estropeados: se ven, pero no se obtienen */
	escribe_mal(carpeta, "vacia.civ", "", 0);
	escribe_mal(carpeta, "corta.civ", "\xff\xff\xff\xff....", 8);
	escribe_mal(carpeta, "grande.civ", grande, sizeof grande);
	escribe_mal(carpeta, "otra.txt", "x", 1);
	ee_civ_propias_lista(carpeta, db, &l, &n);
	comprueba(n == 5 && l[0].vale && l[1].vale && !l[2].vale && !l[4].vale &&
		!strcmp(l[2].civ.nombre, "corta.civ"), "las estropeadas, al final");
	comprueba(ee_civ_propias_borra(carpeta, "../otra.civ") == -1 &&
		ee_civ_propias_borra(carpeta, "otra.txt") == -1, "solo se borran .civ de la carpeta");
	for (i = 0; i < n; i++)
		comprueba(ee_civ_propias_borra(carpeta, l[i].fichero) == 0, "borrar");
	free(l);
	ee_civ_propias_lista(carpeta, db, &l, &n);
	comprueba(n == 0, "carpeta vacia al final");
	snprintf(ruta, sizeof ruta, "%s", "otra.txt");
	{
		char resto[EE_CIV_RUTA + 64];

		snprintf(resto, sizeof resto, "%s/%s", carpeta, ruta);
		(void)remove(resto);
	}
}

static void prueba_textos(const char *archivo, const ee_civ_db *db)
{
	ee_textos t, mala;
	char texto[64];
	size_t i, faltan = 0, k;
	uint32_t azar = 7;

	if (ee_textos_del_juego(&t, archivo) != 0) {
		printf("sin Language.dll: no se prueban los textos\n");
		return;
	}
	for (i = 0; i < db->n_civs; i++)
		faltan += !ee_textos_da(&t, db->civs[i].texto_nombre, texto, sizeof texto) ||
			!ee_textos_da(&t, db->civs[i].texto_epocas, texto, sizeof texto);
	for (i = 0; i < db->n_categorias; i++)
		faltan += !ee_textos_da(&t, db->categorias[i].texto, texto, sizeof texto);
	for (i = 0; i < db->n_poderes; i++)
		faltan += !ee_textos_da(&t, 32912 + db->poderes[i].numero, texto, sizeof texto);
	comprueba(faltan == 0, "textos de civilizaciones, categorias y poderes");
	comprueba(ee_textos_da(&t, 29717, texto, 4) <= 3 && strlen(texto) <= 3, "texto recortado");
	comprueba(ee_textos_da(&t, 4000000000u, texto, sizeof texto) == 0 && !texto[0],
		"texto que no existe");
	/* estropeados: que no se salga del fichero */
	for (k = 0; k < 60; k++) {
		size_t n = k < 20 ? t.n_datos * k / 20 : t.n_datos;
		unsigned char *b = (unsigned char *)ee_malloc(n ? n : 1);

		memcpy(b, t.datos, n);
		for (i = 0; k >= 20 && n && i < 400; i++) {
			azar = azar * 1664525u + 1013904223u;
			/* la cabecera, la carpeta de recursos o cualquier sitio */
			b[(azar >> 8) % (i % 2 ? n : 1024)] = (unsigned char)(azar >> 24);
		}
		if (n >= 0x40 && k >= 40) {
			memcpy(b, t.datos, 1024); /* con la cabecera buena se llega mas lejos */
		}
		if (ee_textos_lee(&mala, b, n) == 0) {
			for (i = 0; i < mala.n; i += 97)
				(void)ee_textos_da(&mala, mala.textos[i].id, texto, sizeof texto);
			ee_textos_libera(&mala);
		}
		free(b);
	}
	ee_textos_libera(&t);
}

/* Objetos: 10 arquero, 24 lancero, 32 ciudadano, 37 casa. */
static int prueba(ee_ssa *archivo, const char *ruta, const ee_civ_db *db,
		const ee_economy_db *eco, const char *carpeta)
{
	int aoc = db->n_civs == 23;
	unsigned desconocidas = 0, bonos = 0, poderes = 0;
	size_t i;
	const ee_civ *griegos = ee_civ_buscar(db, "classical greece");
	unsigned char mala[12] = { 0xff, 0xff, 0xff, 0xff, 0, 0, 0, 0, 0, 0, 0, 0 };
	ee_civ suelta;

	for (i = 0; i < db->n_civs; i++) {
		desconocidas += db->civs[i].n_desconocidos;
		bonos += db->civs[i].n_bonos;
		poderes += db->civs[i].n_poderes;
	}
	comprueba(db->n_civs == 21 || aoc, "21 o 23 civilizaciones");
	comprueba(db->n_categorias == (aoc ? 27u : 25u), "categorias");
	comprueba(bonos == (aoc ? 327u : 288u), "bonificaciones de todas las civilizaciones");
	comprueba(desconocidas == 0, "ningun codigo sin entender");
	comprueba(poderes == (aoc ? 23u : 0u), "un poder por civilizacion, solo en AoC");
	comprueba(griegos && griegos->n_bonos == 15 && ciento(griegos->coste) == 67,
		"griegos: 15 bonificaciones, coste 67");
	comprueba(griegos && griegos->texto_nombre == 31826, "griegos: texto del nombre");
	comprueba(db->n_civs && !strcmp(db->civs[0].nombre, "Classical Greece"),
		"orden de dbpremadecivs");

	comprueba(toca(db, eco, "Classical Greece", 32, EE_CIV_VELOCIDAD) == 20,
		"griegos: ciudadano velocidad 20");
	comprueba(toca(db, eco, "Classical Greece", 32, EE_CIV_ORO) == 15,
		"griegos: oro 15");
	comprueba(toca(db, eco, "Classical Greece", 32, EE_CIV_CAZA_FORRAJE) == 20,
		"griegos: caza y forraje 20");
	comprueba(toca(db, eco, "Classical Greece", 24, EE_CIV_ATAQUE) == 25,
		"griegos: lancero ataque 25");
	comprueba(toca(db, eco, "Classical Greece", 24, EE_CIV_VIDA) == 20,
		"griegos: lancero vida 20");
	comprueba(toca(db, eco, "Classical Greece", 10, EE_CIV_ATAQUE) == 0,
		"griegos: arquero sin ataque");
	comprueba(toca(db, eco, "Classical Greece", 32, EE_CIV_ATAQUE) == 0,
		"griegos: ciudadano sin ataque");
	comprueba(jugador(db, "Classical Greece", EE_CIV_RESISTE_CONVERSION) == 50,
		"griegos: resistencia a la conversion 50");
	comprueba(toca(db, eco, "Assyrian Empire", 10, EE_CIV_ATAQUE) == 20,
		"asirios: arquero ataque 20");
	comprueba(toca(db, eco, "Assyrian Empire", 10, EE_CIV_VELOCIDAD) == 20,
		"asirios: arquero velocidad 20");
	comprueba(toca(db, eco, "Assyrian Empire", 37, EE_CIV_VIDA) == 50,
		"asirios: casa vida 50");
	comprueba(toca(db, eco, "Assyrian Empire", 37, EE_CIV_MENOS_TIEMPO) == 30,
		"asirios: casa menos tiempo 30");
	comprueba(jugador(db, "Assyrian Empire", EE_CIV_POBLACION) == 15,
		"asirios: poblacion 15");
	comprueba(toca(db, eco, "Babylon", 32, EE_CIV_MADERA) == 15, "babilonia: madera 15");
	comprueba(!strcmp(poder(db, "Germany"), aoc ? "Bundeswehr" : ""), "alemania: poder");
	comprueba(!strcmp(poder(db, "Great Britain"), aoc ? "SAS" : ""), "britania: poder");
	if (aoc) {
		comprueba(!strcmp(poder(db, "Japan"), "Cyber Ninja"), "japon: poder");
		comprueba(!strcmp(poder(db, "Spain"), "Conquistadors"), "espana: poder");
		comprueba(!strcmp(poder(db, "Assyrian Empire"), "Slavery"), "asirios: poder");
	} else {
		comprueba(ee_civ_buscar(db, "Japan") == NULL, "base sin Japon");
	}
	comprueba(ee_civ_leer(db, mala, sizeof mala, &suelta) == -1, "civ corta se rechaza");
	comprueba(ee_civ_leer(db, mala + 4, 7, &suelta) == -1, "civ truncada se rechaza");
	prueba_ficheros(archivo, db);
	prueba_constructor(db);
	prueba_textos(ruta, db);
	if (carpeta)
		prueba_propias(db, carpeta);
	printf("%d comprobaciones, %d fallos (%s: %u civilizaciones, %u bonos)\n",
		comprobaciones, fallos, aoc ? "AoC" : "base", (unsigned)db->n_civs, bonos);
	return fallos != 0;
}

/* ------------------------------------------------------------ en la partida */

#define LADO 100.0f
#define CELDA EE_SK_CELDA_JUEGO
#define GUERRERO 24u /* lancero */
#define PARTISANO 679u
#define MARINE 31u
#define GUARDIAN 151u
#define SACERDOTE 1u
#define ARQUERO 10u
#define CATAPULTA 104u
#define BOMBARDA 187u /* la que estalla */

typedef struct {
	const ee_civ_db *db;
	const ee_economy_db *eco;
	ee_techtree_db arbol;
	ee_religion_db rel;
	ee_ssa *archivo;
} datos;

static uint64_t huella = 1469598103934665603ull;

static void anota(float v)
{
	uint32_t u;

	memcpy(&u, &v, sizeof u);
	huella = (huella ^ u) * 1099511628211ull;
}

static int casi(float a, float b)
{
	float d = a - b, t = 0.0005f * (b > 1.0f ? b : 1.0f);

	return d < t && d > -t;
}

/* Medio mapa en alto, para las cuestas. */
static float ladera(const void *nada, float x, float y)
{
	(void)nada;
	(void)y;
	return x < 50.0f ? 3.0f : 1.0f;
}

/* Dos jugadores con su capital y una civilizacion cada uno, o NULL. */
static void nueva(const datos *d, ee_sk_match *m, unsigned epoca, const ee_civ *a, const ee_civ *b)
{
	int k;

	ee_sk_init(m, d->eco, LADO, LADO, 1000.0f);
	(void)ee_sk_set_stealth(m, d->archivo);
	(void)ee_sk_set_religion(m, &d->rel);
	ee_sk_set_techtree(m, &d->arbol);
	(void)ee_sk_set_civs(m, d->db);
	(void)ee_sk_set_civ(m, 0, a);
	(void)ee_sk_set_civ(m, 1, b);
	m->epoch[0] = m->epoch[1] = epoca;
	ee_sk_reset(m);
	m->ia_parada = 1;
	for (k = 0; k < 2; k++)
		m->capital[k] = ee_sk_spawn(m, EE_SK_CAPITAL_ID, k, k ? 85.0f : 15.0f, 85.0f);
}

static void pasa(ee_sk_match *m, float segundos)
{
	int k, n = (int)(segundos * 10.0f + 0.5f);

	for (k = 0; k < n; k++)
		ee_sk_update(m, 0.1f);
}

static int nuevo(ee_sk_match *m, uint32_t tipo, int equipo, float x, float y)
{
	int k = ee_sk_spawn(m, tipo, equipo, x, y);

	if (k < 0)
		ee_fatal("no se pudo poner el objeto %u", (unsigned)tipo);
	return k;
}

static void llena(ee_sk_match *m, int equipo, float cuanto)
{
	int k;

	for (k = EE_RESOURCE_FOOD; k <= EE_RESOURCE_IRON; k++)
		m->stock[equipo][k] = cuanto;
}

static int cuantos(const ee_sk_match *m, int equipo, uint32_t tipo)
{
	size_t i;
	int n = 0;

	for (i = 0; i < m->n_entities; i++)
		n += m->entities[i].alive && m->entities[i].team == equipo && m->entities[i].type_id == tipo;
	return n;
}

static ee_civ con_poder(const datos *d, uint32_t numero)
{
	ee_civ c;
	size_t i;

	memset(&c, 0, sizeof c);
	snprintf(c.nombre, sizeof c.nombre, "Poder %u", (unsigned)numero);
	for (i = 0; i < d->db->n_poderes; i++)
		if (d->db->poderes[i].numero == numero)
			c.poder[c.n_poderes++] = &d->db->poderes[i];
	comprueba(c.n_poderes == 1, "el poder esta en los datos");
	return c;
}

/* Una con esas bonificaciones: categoria y atributo, hasta la categoria -1. */
static ee_civ a_medida(const datos *d, const int (*que)[2])
{
	ee_civ c;

	memset(&c, 0, sizeof c);
	snprintf(c.nombre, sizeof c.nombre, "A medida");
	for (; (*que)[0] >= 0; que++) {
		ee_civ_bono *b = &c.bonos[c.n_bonos++];

		b->categoria = (unsigned char)(*que)[0];
		b->atributo = (unsigned char)(*que)[1];
		b->parte = d->db->categorias[b->categoria].parte[b->atributo];
		comprueba(b->parte > 0.0f, "la categoria ofrece esa mejora");
	}
	return c;
}

/* Lo que dice cada bonificacion, contra los datos del objeto. */
static void partida_numeros(const datos *d)
{
	static const int que[][2] = { { 21, EE_CIV_ATAQUE }, { 21, EE_CIV_VIDA }, { 21, EE_CIV_ARMADURA },
		{ 21, EE_CIV_VELOCIDAD }, { 21, EE_CIV_MENOS_TIEMPO }, { 21, EE_CIV_MENOS_COSTE },
		{ 1, EE_CIV_ALCANCE }, { 15, EE_CIV_CADENCIA }, { 2, EE_CIV_TIEMPO_VUELO },
		{ 3, EE_CIV_VIDA }, { 3, EE_CIV_MENOS_TIEMPO }, { 3, EE_CIV_MENOS_COSTE },
		{ 0, EE_CIV_POBLACION }, { 24, EE_CIV_ORO }, { 24, EE_CIV_PESCA }, { 24, EE_CIV_GRANJA },
		{ -1, 0 } };
	const ee_economy_object *o = ee_economy_get(d->eco, GUERRERO);
	ee_civ c = a_medida(d, que);
	ee_sk_match m;
	ee_sk_stats con, sin;
	float a[7], b[7], base, mas, otro;
	int obra, cuartel, gente, k;

	nueva(d, &m, 2, &c, NULL);
	ee_sk_stats_team(&m, 0, GUERRERO, 0, &con);
	ee_sk_stats_team(&m, 1, GUERRERO, 0, &sin);
	comprueba(casi(sin.hp, o->hit_points) && casi(con.hp, o->hit_points * 1.20f), "vida 20");
	comprueba(casi(sin.golpe, o->attack) && casi(con.golpe, o->attack * 1.25f) &&
		casi(con.attack, sin.attack * 1.25f), "ataque 25");
	comprueba(casi(con.speed, sin.speed * 1.20f), "velocidad 20");
	comprueba(casi(con.range, sin.range), "y cuerpo a cuerpo no llega mas lejos");
	ee_sk_stat(&m, 0, GUERRERO, EE_MEJORA_VIDA, &base, &mas, &otro);
	comprueba(casi(base, o->hit_points * 1.20f) && mas == 0.0f, "el panel ensena la vida con ella");
	for (k = 0; k < EE_ARMOURS; k++) {
		ee_sk_stat(&m, 0, GUERRERO, EE_MEJORA_ARMADURA + k, &base, &mas, &otro);
		comprueba(casi(base, o->armour[k] * 1.20f), "y la armadura");
	}
	ee_sk_stats_team(&m, 0, ARQUERO, 0, &con);
	ee_sk_stats_team(&m, 1, ARQUERO, 0, &sin);
	comprueba(casi(con.alcance_juego, ee_economy_get(d->eco, ARQUERO)->attack_range * 1.20f) &&
		casi(con.range, sin.range * 1.20f) && casi(con.hp, sin.hp), "alcance 20 del arquero");
	ee_sk_stats_team(&m, 0, CATAPULTA, 0, &con);
	ee_sk_stats_team(&m, 1, CATAPULTA, 0, &sin);
	comprueba(casi(con.golpe, sin.golpe) && casi(con.attack, sin.attack * 1.25f), "cadencia 25");
	ee_sk_stats_team(&m, 0, 72, 0, &con);
	ee_sk_stats_team(&m, 1, 72, 0, &sin);
	comprueba(sin.tiempo_vuelo > 0.0f && casi(con.tiempo_vuelo, sin.tiempo_vuelo * 1.20f),
		"tiempo de vuelo 20");
	/* precios y tiempos */
	(void)ee_sk_object_cost(&m, GUERRERO, a);
	(void)ee_sk_team_cost(&m, 0, GUERRERO, b);
	for (k = 0; k < 7; k++)
		comprueba(b[k] == floorf(a[k] * 0.8f + 0.5f), "coste 20 menos, en enteros");
	comprueba(casi(ee_sk_team_time(&m, 0, GUERRERO), ee_sk_object_time(&m, GUERRERO) * 0.7f) &&
		casi(ee_sk_team_time(&m, 1, GUERRERO), ee_sk_object_time(&m, GUERRERO)), "tiempo 30 menos");
	(void)ee_sk_object_cost(&m, EE_SK_BARRACKS_ID, a);
	llena(&m, 0, 1000.0f);
	gente = nuevo(&m, EE_SK_CITIZEN_ID, 0, 30.0f, 30.0f);
	obra = ee_sk_order_build(&m, 0, &gente, 1, EE_SK_BARRACKS_ID, 34.0f, 30.0f);
	comprueba(obra >= 0 && casi(m.entities[obra].build_total,
		ee_sk_object_time(&m, EE_SK_BARRACKS_ID) * 0.7f) && casi(m.stock[0][EE_RESOURCE_WOOD],
		1000.0f - floorf(a[EE_RESOURCE_WOOD] * 0.85f + 0.5f)), "la obra cuesta y tarda menos");
	comprueba(obra >= 0 && casi(m.entities[obra].max_hp,
		ee_economy_get(d->eco, EE_SK_BARRACKS_ID)->hit_points * 1.5f), "y aguanta la mitad mas");
	cuartel = nuevo(&m, EE_SK_BARRACKS_ID, 0, 30.0f, 50.0f);
	llena(&m, 0, 1000.0f);
	comprueba(ee_sk_queue_at(&m, 0, cuartel, GUERRERO) == 0 &&
		casi(ee_sk_queue_of(&m, cuartel)->falta, ee_sk_object_time(&m, GUERRERO) * 0.7f) &&
		casi(ee_sk_queue_of(&m, cuartel)->pagado[0][EE_RESOURCE_FOOD], b[EE_RESOURCE_FOOD]) &&
		casi(m.stock[0][EE_RESOURCE_FOOD], 1000.0f - b[EE_RESOURCE_FOOD]), "y el encargo");
	/* el jugador */
	comprueba(ee_sk_pop_cap(&m, 1) == m.unit_limit / 2 &&
		ee_sk_pop_cap(&m, 0) == (int)((float)(m.unit_limit / 2) * 1.15f + 0.5f), "poblacion 15");
	{
		static const struct { uint32_t quien, de; float mas; } r[] = {
			{ EE_SK_CITIZEN_ID, 0, 0.15f }, { EE_SK_CITIZEN_ID, 42, 0.20f },
			{ 109, EE_FISH_ID, 0.20f }, { EE_SK_CITIZEN_ID, 55, 0.0f } };
		uint32_t oro = 0;

		for (k = 1; k < 900 && !oro; k++) {
			const ee_economy_object *f = ee_economy_get(d->eco, (uint32_t)k);

			if (f && f->resource_type == EE_RESOURCE_GOLD && f->resource_amount > 0.0f)
				oro = (uint32_t)k;
		}
		for (k = 0; k < (int)(sizeof r / sizeof r[0]); k++) {
			uint32_t de = r[k].de ? r[k].de : oro;
			float antes = ee_sk_gather_rate(&m, 1, r[k].quien, de);

			comprueba(antes > 0.0f && casi(ee_sk_gather_rate(&m, 0, r[k].quien, de),
				antes * (1.0f + r[k].mas)), "lo que se recolecta");
		}
	}
	ee_sk_free(&m);
}

/* Vida que pierde `victima` con un golpe de reloj de `quien`. */
static float quita(ee_sk_match *m, int quien, int victima)
{
	float antes = m->entities[victima].hp;

	(void)ee_sk_order_attack(m, m->entities[quien].team, &quien, 1, victima);
	ee_sk_update(m, 0.1f);
	anota(antes - m->entities[victima].hp);
	return antes - m->entities[victima].hp;
}

static void partida_combate(const datos *d)
{
	static const int armadura[][2] = { { 21, EE_CIV_ARMADURA }, { 0, EE_CIV_COMBATE_MONTANA }, { -1, 0 } };
	static const int area[][2] = { { 15, EE_CIV_DANO_AREA }, { -1, 0 } };
	static const int terco[][2] = { { 0, EE_CIV_RESISTE_CONVERSION }, { -1, 0 } };
	ee_civ c = a_medida(d, armadura), t = a_medida(d, terco), g = a_medida(d, area);
	const ee_economy_object *l = ee_economy_get(d->eco, GUERRERO);
	ee_sk_match m;
	float llano, abajo, arriba, tardan[2], radio;
	int a, b, k;

	nueva(d, &m, 5, &c, NULL);
	m.relieve = ladera;
	a = nuevo(&m, GUERRERO, 0, 40.0f, 40.0f);
	b = nuevo(&m, GUERRERO, 1, 40.6f, 40.0f);
	llano = quita(&m, a, b);
	comprueba(llano > 0.0f, "en llano pega lo suyo");
	/* la armadura se resta de cada golpe: el mismo lancero contra uno y otro */
	{
		float al_mio = l->attack * ee_economy_multiplier(d->eco, l, l), mia = l->armour[l->damage_type];
		float espera = al_mio - mia * 1.2f, sin = al_mio - mia;

		if (espera < 1.0f)
			espera = 1.0f;
		if (sin < 1.0f)
			sin = 1.0f;
		m.entities[a].hp = m.entities[a].max_hp;
		m.entities[b].hp = m.entities[b].max_hp;
		comprueba(casi(quita(&m, b, a) / llano, espera / sin), "armadura 20");
	}
	m.entities[a].x = 49.8f;
	m.entities[b].x = 50.4f;
	m.entities[a].hp = m.entities[b].hp = m.entities[b].max_hp;
	abajo = quita(&m, a, b);
	comprueba(casi(abajo, llano * 1.2f), "cuesta abajo, 20 mas");
	m.entities[a].x = 50.4f;
	m.entities[b].x = 49.8f;
	m.entities[b].hp = m.entities[b].max_hp;
	arriba = quita(&m, a, b);
	comprueba(casi(arriba, llano), "cuesta arriba, lo de siempre");
	ee_sk_free(&m);

	/* un 20 por ciento mas de radio: llega a quien esta justo fuera, con su anillo */
	radio = ee_economy_get(d->eco, BOMBARDA)->blast_radius * CELDA;
	comprueba(radio > 0.0f, "la bombarda estalla");
	for (k = 0; k < 2; k++) {
		int cerca;

		nueva(d, &m, 5, k ? &g : NULL, NULL);
		a = nuevo(&m, BOMBARDA, 0, 40.0f, 40.0f);
		b = nuevo(&m, EE_SK_CITIZEN_ID, 1, 44.0f, 40.0f);
		cerca = nuevo(&m, EE_SK_CITIZEN_ID, 1, 44.0f, 40.0f + radio * EE_SK_ZONA_BORDE * 1.1f);
		comprueba(quita(&m, a, b) > 0.0f, "da en el blanco");
		comprueba((m.entities[cerca].hp < m.entities[cerca].max_hp) == k, "area 20");
		ee_sk_free(&m);
	}
	/* convertir a uno que se resiste cuesta la mitad mas */
	for (k = 0; k < 2; k++) {
		int cura, casa, i;

		nueva(d, &m, 5, NULL, k ? &t : NULL);
		cura = nuevo(&m, EE_SACERDOTE_ID, 0, 40.0f, 40.0f);
		casa = nuevo(&m, EE_SK_CITIZEN_ID, 1, 40.6f, 40.0f);
		m.entities[casa].hp = m.entities[cura].hp = 1.0e6f;
		m.entities[cura].poder = 100.0f;
		(void)ee_sk_order_convert(&m, 0, &cura, 1, casa);
		for (i = 0; i < 600 && m.entities[casa].team == 1; i++)
			ee_sk_update(&m, 0.1f);
		tardan[k] = (float)i;
		ee_sk_free(&m);
	}
	comprueba(tardan[0] > 5.0f && tardan[1] > tardan[0] * 1.4f && tardan[1] < tardan[0] * 1.6f,
		"resistencia a la conversion 50");
}

static void partida_poderes(const datos *d)
{
	ee_civ c, otro;
	ee_sk_match m;
	float antes[2], coste[7], hay[7];
	int a, b, k;

	/* dos poderes a la vez: valen los dos, y solo para quien los tiene */
	c = con_poder(d, EE_CIV_PODER_ESCLAVITUD);
	otro = con_poder(d, EE_CIV_PODER_MERCADO);
	c.poder[c.n_poderes++] = otro.poder[0];
	nueva(d, &m, 5, &c, NULL);
	comprueba(ee_sk_civ_power(&m, 0, EE_CIV_PODER_ESCLAVITUD) &&
		ee_sk_civ_power(&m, 0, EE_CIV_PODER_MERCADO) && !ee_sk_civ_power(&m, 0, EE_CIV_PODER_SEGURO) &&
		!ee_sk_civ_power(&m, 1, EE_CIV_PODER_MERCADO), "dos poderes en la misma partida");
	ee_sk_free(&m);
	/* esclavitud: el primero, por uno; los de su propio bando no cuentan */
	c = con_poder(d, EE_CIV_PODER_ESCLAVITUD);
	nueva(d, &m, 5, &c, NULL);
	for (k = 0; k < 7; k++) {
		a = nuevo(&m, GUERRERO, 0, 50.0f, 50.0f);
		b = nuevo(&m, EE_SK_CITIZEN_ID, 1, 50.6f, 50.0f);
		m.entities[b].hp = 0.01f;
		(void)quita(&m, a, b);
		comprueba(!m.entities[b].alive, "cae");
		m.entities[a].alive = 0;
		pasa(&m, 0.2f);
		comprueba(cuantos(&m, 0, EE_SK_CITIZEN_ID) == (k < 5 ? k + 1 : k == 5 ? 5 : 6),
			"un ciudadano por cada uno; desde el sexto, por cada dos");
	}
	ee_sk_free(&m);

	c = con_poder(d, EE_CIV_PODER_SEGURO);
	nueva(d, &m, 5, NULL, &c);
	a = nuevo(&m, GUERRERO, 0, 50.0f, 50.0f);
	b = nuevo(&m, GUERRERO, 1, 50.6f, 50.0f);
	m.entities[b].hp = 0.01f;
	for (k = 0; k < 2; k++)
		antes[k] = m.stock[k][EE_RESOURCE_FOOD];
	(void)ee_sk_object_cost(&m, GUERRERO, coste);
	(void)quita(&m, a, b);
	comprueba(coste[EE_RESOURCE_FOOD] > 0.0f && casi((m.stock[1][EE_RESOURCE_FOOD] - antes[1]) -
		(m.stock[0][EE_RESOURCE_FOOD] - antes[0]), coste[EE_RESOURCE_FOOD] * 0.1f), "seguro: vuelve la decima parte");
	ee_sk_free(&m);

	c = con_poder(d, EE_CIV_PODER_METALURGIA);
	nueva(d, &m, 4, &c, NULL);
	memset(coste, 0, sizeof coste);
	coste[EE_RESOURCE_IRON] = 100.0f;
	coste[EE_RESOURCE_GOLD] = 30.0f;
	m.stock[0][EE_RESOURCE_IRON] = m.stock[1][EE_RESOURCE_IRON] = 40.0f;
	m.stock[0][EE_RESOURCE_GOLD] = m.stock[1][EE_RESOURCE_GOLD] = 90.0f;
	ee_sk_stock_for(&m, 0, coste, hay);
	comprueba(casi(hay[EE_RESOURCE_IRON], 100.0f) && casi(hay[EE_RESOURCE_GOLD], 90.0f),
		"metalurgia: el oro que sobra vale por hierro");
	ee_sk_stock_for(&m, 1, coste, hay);
	comprueba(casi(hay[EE_RESOURCE_IRON], 40.0f), "y al otro no");
	/* un arquero cuesta madera y oro */
	a = nuevo(&m, 54, 0, 30.0f, 30.0f);
	m.researched[5080] = 1;
	(void)ee_sk_object_cost(&m, 15, coste);
	for (k = 0; k < 2; k++) {
		llena(&m, 0, 1000.0f);
		m.stock[0][EE_RESOURCE_GOLD] = 10.0f;
		m.stock[0][EE_RESOURCE_IRON] = k ? coste[EE_RESOURCE_GOLD] - 10.0f : 0.0f;
		comprueba((ee_sk_queue_at(&m, 0, a, 15) == 0) == k, "se paga con los dos o no se paga");
	}
	comprueba(coste[EE_RESOURCE_GOLD] > 10.0f && casi(m.stock[0][EE_RESOURCE_GOLD], 0.0f) &&
		casi(m.stock[0][EE_RESOURCE_IRON], 0.0f), "y se gastan los dos");
	ee_sk_free(&m);

	c = con_poder(d, EE_CIV_PODER_EXPLORACION);
	nueva(d, &m, 5, &c, NULL);
	comprueba(casi(ee_sk_sight(&m, 0, EE_SK_CAPITAL_ID, 1) - ee_sk_sight(&m, 1, EE_SK_CAPITAL_ID, 1),
		50.0f * CELDA) && casi(ee_sk_sight(&m, 0, GUERRERO, 0), ee_sk_sight(&m, 1, GUERRERO, 0)),
		"exploracion: el capitolio ve 50 mas");
	ee_sk_free(&m);

	c = con_poder(d, EE_CIV_PODER_CONQUISTADORES);
	nueva(d, &m, 7, &c, NULL);
	comprueba(casi(ee_sk_sight(&m, 0, 2, 0) - ee_sk_sight(&m, 1, 2, 0), 10.0f * CELDA) &&
		casi(ee_sk_sight(&m, 0, GUERRERO, 0), ee_sk_sight(&m, 1, GUERRERO, 0)),
		"conquistadores: el dragon ve 10 mas");
	ee_sk_free(&m);

	c = con_poder(d, EE_CIV_PODER_EXPANSION);
	nueva(d, &m, 5, &c, NULL);
	a = nuevo(&m, EE_SK_CITIZEN_ID, 0, 30.0f, 30.0f);
	llena(&m, 0, 1000.0f);
	b = ee_sk_order_build(&m, 0, &a, 1, EE_SK_SETTLEMENT_ID, 34.0f, 30.0f);
	comprueba(b >= 0, "empieza un asentamiento");
	for (k = 0; b >= 0 && k < 3000 && m.entities[b].under_construction; k++) {
		comprueba(m.entities[b].type_id == EE_SK_SETTLEMENT_ID, "en obras lo sigue siendo");
		ee_sk_update(&m, 0.1f);
	}
	pasa(&m, 0.2f);
	comprueba(b >= 0 && m.entities[b].type_id == EE_SK_TOWN_CENTER_ID && casi(m.entities[b].hp,
		m.entities[b].max_hp), "y acaba en centro de ciudad");
	b = nuevo(&m, EE_SK_SETTLEMENT_ID, 1, 70.0f, 30.0f);
	pasa(&m, 0.2f);
	comprueba(m.entities[b].type_id == EE_SK_SETTLEMENT_ID, "el del otro, no");
	ee_sk_free(&m);

	/* los que se ocultan: hace falta mirar con la niebla */
	c = con_poder(d, EE_CIV_PODER_CAMUFLAJE);
	nueva(d, &m, 5, &c, NULL);
	ee_sk_set_fog(&m, EE_SK_MAPA_EXPLORADO);
	a = nuevo(&m, ARQUERO, 0, 40.0f, 20.0f);
	b = nuevo(&m, GUERRERO, 0, 41.5f, 20.0f);
	m.entities[a].hp = m.entities[b].hp = 1.0e6f;
	pasa(&m, 9.0f);
	comprueba(m.entities[a].camuflado == 0.0f, "aun no");
	pasa(&m, 2.0f);
	comprueba(m.entities[a].camuflado > 0.0f && m.entities[b].camuflado == 0.0f,
		"a los diez segundos el arquero se camufla y el lancero no");
	/* mira desde mas lejos de lo que ven ellos, para que no salgan a por ella */
	(void)nuevo(&m, CATAPULTA, 1, 45.3f, 20.0f);
	pasa(&m, 1.0f);
	comprueba(!ee_sk_can_see(&m, 1, &m.entities[a]) && ee_sk_can_see(&m, 1, &m.entities[b]) &&
		ee_sk_can_see(&m, 0, &m.entities[a]), "y el otro deja de verlo");
	ee_sk_order_move(&m, 0, &a, 1, 40.0f, 12.0f);
	pasa(&m, 1.0f);
	comprueba(m.entities[a].camuflado == 0.0f && m.entities[a].quieto == 0.0f, "si anda, se le ve");
	ee_sk_free(&m);

	c = con_poder(d, EE_CIV_PODER_EMISARIOS);
	nueva(d, &m, 5, &c, &c);
	ee_sk_set_fog(&m, EE_SK_MAPA_EXPLORADO);
	a = nuevo(&m, EE_SACERDOTE_ID, 0, 40.0f, 20.0f);
	b = nuevo(&m, EE_SK_CITIZEN_ID, 0, 41.0f, 20.0f);
	(void)nuevo(&m, CATAPULTA, 1, 45.3f, 20.0f);
	pasa(&m, 1.0f);
	comprueba(!ee_sk_can_see(&m, 1, &m.entities[a]) && ee_sk_can_see(&m, 1, &m.entities[b]),
		"emisarios: al sacerdote no se le ve");
	ee_sk_free(&m);
}

/* Mineria avanzada: siete por fuente de piedra, oro, hierro y forraje, y nada mas. */
static void poder_mineria(const datos *d)
{
	static const uint32_t recursos[] = { EE_RESOURCE_GOLD, EE_RESOURCE_STONE, EE_RESOURCE_IRON,
		EE_RESOURCE_WOOD, EE_RESOURCE_FOOD };
	ee_civ c = con_poder(d, EE_CIV_PODER_MINERIA);
	ee_sk_match m;
	uint32_t id;
	size_t r;
	int gente[8], de, k, team;

	comprueba(c.n_poderes && c.poder[0]->cuantos == 7, "mineria: el siete esta en los datos");
	for (r = 0; r < sizeof recursos / sizeof recursos[0]; r++)
		for (team = 0; team < 2; team++) {
			int caben = team == 0 && recursos[r] != EE_RESOURCE_WOOD ? 7 : 6, trabajan = 0;

			nueva(d, &m, 5, &c, NULL);
			if (recursos[r] == EE_RESOURCE_FOOD)
				id = 55;
			else
				for (id = 1; id < 900; id++) {
					const ee_economy_object *f = ee_economy_get(d->eco, id);

					if (f && f->resource_type == recursos[r] && f->resource_amount > 0.0f)
						break;
				}
			de = ee_sk_add_source(&m, id, recursos[r], 50.0f, 50.0f, 1.0e6f);
			comprueba(ee_sk_source_slots(&m, team, de) == caben, "mineria: siete plazas");
			for (k = 0; k < 8; k++)
				gente[k] = nuevo(&m, EE_SK_CITIZEN_ID, team, 46.0f + (float)k, 46.0f);
			ee_sk_order_gather(&m, team, gente, 8, de);
			pasa(&m, 4.0f);
			for (k = 0; k < 8; k++)
				trabajan += m.entities[gente[k]].source == de && m.entities[gente[k]].carga > 0.0f;
			comprueba(trabajan == caben && ee_sk_source_workers(&m, de) == caben,
				"mineria: y trabajan los que caben");
			anota(m.sources[de].remaining);
			ee_sk_free(&m);
		}
}

/* Guarda la partida, la carga dos veces, mira que una de ellas siga como la que no se ha
 * parado y deja la otra. */
static void vuelve(const datos *d, ee_sk_match *m)
{
	ee_guardado_cabecera c;
	ee_guardado_vista v = { 12.5f, 20.25f, 18.0f, 70 };
	ee_guardado_entorno e;
	ee_guardado_bufer b = { 0 };
	ee_sk_match otra, sigue;
	char error[256] = "";
	size_t i;
	int bien, k;

	/* en un mapa sin fuentes, la 0 del punto de reunion no existe */
	for (i = 0; !m->n_sources && i < m->n_entities; i++)
		m->entities[i].reunion_fuente = -1;
	memset(&c, 0, sizeof c);
	memset(&e, 0, sizeof e);
	strcpy(c.nombre, "prueba");
	strcpy(c.archivo, "prueba.scn");
	c.rate_scale = m->rate_scale;
	c.limite_unidades = m->unit_limit;
	e.economy = d->eco;
	e.techtree = &d->arbol;
	e.sigilo = d->archivo;
	e.religion = &d->rel;
	e.civs = d->db;
	e.ancho = m->width;
	e.alto = m->height;
	e.suelo = m->suelo;
	bien = ee_guardado_escribe(m, &c, &v, &b, error, sizeof error) == 0 &&
		ee_guardado_lee(b.datos, b.n, &e, &otra, NULL, NULL, error, sizeof error) == 0 &&
		ee_guardado_lee(b.datos, b.n, &e, &sigue, NULL, NULL, error, sizeof error) == 0;
	if (!bien)
		printf("%s\n", error);
	comprueba(bien, "se guarda y se carga");
	if (bien) {
		comprueba(ee_guardado_huella(m) == ee_guardado_huella(&otra), "vuelve como estaba");
		otra.ia_parada = sigue.ia_parada = m->ia_parada;
		for (k = 0; k < 40; k++) {
			ee_sk_update(m, 0.1f);
			ee_sk_update(&sigue, 0.1f);
		}
		comprueba(ee_guardado_huella(m) == ee_guardado_huella(&sigue), "y sigue igual");
		ee_sk_free(&sigue);
		ee_sk_free(m);
		*m = otra;
	}
	ee_guardado_libera(&b);
}

/* Mercado: solo con el poder, desde la X, por lo que dicen los datos. */
static void poder_mercado(const datos *d)
{
	ee_civ c = con_poder(d, EE_CIV_PODER_MERCADO);
	uint32_t ids[EE_SK_ROSTER_MAX];
	ee_sk_match m;
	float coste[7], compra, vende;
	size_t n, i;
	int a, b, k;

	nueva(d, &m, 9, &c, NULL);
	comprueba(ee_sk_power_of(EE_SK_MERCADO_ID) == EE_CIV_PODER_MERCADO &&
		ee_sk_available(&m, 0, EE_SK_MERCADO_ID) && !ee_sk_available(&m, 1, EE_SK_MERCADO_ID) &&
		ee_sk_offers(&m, 0, EE_SK_MERCADO_ID) && !ee_sk_offers(&m, 1, EE_SK_MERCADO_ID),
		"mercado: solo se le ofrece a quien tiene el poder");
	n = ee_sk_roster_buildings(&m, ids, EE_SK_ROSTER_MAX);
	for (i = 0; i < n && ids[i] != EE_SK_MERCADO_ID; i++)
		;
	comprueba(i == n - 1, "mercado: es el ultimo edificio de la lista");
	m.epoch[0] = 8;
	comprueba(!ee_sk_available(&m, 0, EE_SK_MERCADO_ID), "mercado: antes de la X, no");
	m.epoch[0] = 9;
	comprueba(ee_sk_team_cost(&m, 0, EE_SK_MERCADO_ID, coste) == 0 && casi(coste[EE_RESOURCE_WOOD],
		500.0f) && casi(coste[EE_RESOURCE_STONE], 250.0f) &&
		casi(ee_sk_team_time(&m, 0, EE_SK_MERCADO_ID), 45.0f), "mercado: 500 de madera y 250 de piedra");
	a = nuevo(&m, EE_SK_CITIZEN_ID, 0, 30.0f, 30.0f);
	b = nuevo(&m, EE_SK_CITIZEN_ID, 1, 70.0f, 30.0f);
	llena(&m, 0, 1000.0f);
	llena(&m, 1, 1000.0f);
	comprueba(ee_sk_order_build(&m, 1, &b, 1, EE_SK_MERCADO_ID, 74.0f, 30.0f) < 0, "mercado: el otro no puede");
	b = ee_sk_order_build(&m, 0, &a, 1, EE_SK_MERCADO_ID, 34.0f, 30.0f);
	comprueba(b >= 0 && casi(m.stock[0][EE_RESOURCE_WOOD], 500.0f), "mercado: se paga");
	comprueba(ee_sk_market_trade(&m, 0, EE_RESOURCE_FOOD, 1) == EE_SK_MERCADO_NO_HAY,
		"mercado: en obras no se cambia nada");
	pasa(&m, 60.0f);
	comprueba(ee_sk_market(&m, 0) == b && ee_sk_market(&m, 1) < 0, "mercado: y se termina");
	llena(&m, 0, 1000.0f);
	compra = ee_sk_market_price(&m, 0, EE_RESOURCE_IRON, 0);
	vende = ee_sk_market_price(&m, 0, EE_RESOURCE_IRON, 1);
	comprueba(compra > vende && vende > 0.0f, "mercado: comprar cuesta mas de lo que dan al vender");
	comprueba(ee_sk_market_trade(&m, 0, EE_RESOURCE_IRON, 0) == EE_SK_MERCADO_OK &&
		casi(m.stock[0][EE_RESOURCE_IRON], 1100.0f) && casi(m.stock[0][EE_RESOURCE_GOLD],
		1000.0f - compra), "mercado: compra un lote");
	comprueba(ee_sk_market_price(&m, 0, EE_RESOURCE_IRON, 0) > compra &&
		casi(ee_sk_market_price(&m, 0, EE_RESOURCE_WOOD, 0), compra), "mercado: y ese recurso se encarece");
	comprueba(ee_sk_market_trade(&m, 0, EE_RESOURCE_WOOD, 1) == EE_SK_MERCADO_OK &&
		casi(m.stock[0][EE_RESOURCE_WOOD], 900.0f) && casi(m.stock[0][EE_RESOURCE_GOLD],
		1000.0f - compra + vende) && ee_sk_market_price(&m, 0, EE_RESOURCE_WOOD, 1) < vende,
		"mercado: vende otro y baja");
	vuelve(d, &m);
	comprueba(ee_sk_market_price(&m, 0, EE_RESOURCE_IRON, 0) > compra && ee_sk_market(&m, 0) == b &&
		ee_sk_offers(&m, 0, EE_SK_MERCADO_ID), "mercado: los precios se guardan");
	comprueba(ee_sk_market_trade(&m, 0, EE_RESOURCE_GOLD, 1) == EE_SK_MERCADO_RECURSO &&
		ee_sk_market_trade(&m, 1, EE_RESOURCE_WOOD, 1) == EE_SK_MERCADO_NO_HAY, "mercado: el oro, no");
	m.stock[0][EE_RESOURCE_GOLD] = 50.0f;
	comprueba(ee_sk_market_trade(&m, 0, EE_RESOURCE_IRON, 0) == EE_SK_MERCADO_FALTA, "mercado: sin oro, no");
	for (k = 0; k < 40; k++)
		(void)ee_sk_market_trade(&m, 0, EE_RESOURCE_WOOD, k & 1 ? 0 : 1);
	pasa(&m, 900.0f);
	comprueba(casi(ee_sk_market_price(&m, 0, EE_RESOURCE_IRON, 0), compra) &&
		casi(ee_sk_market_price(&m, 0, EE_RESOURCE_WOOD, 1), vende), "mercado: los precios vuelven");
	for (k = 0; k < 7; k++)
		anota(m.stock[0][k]);
	ee_sk_free(&m);
}

/* Fabricacion inmediata: lo que se encarga sale en el acto por la mitad mas. */
static void poder_inmediata(const datos *d)
{
	ee_civ c = con_poder(d, EE_CIV_PODER_INMEDIATA);
	ee_sk_match m;
	float coste[7], antes[7];
	int a, b, casa, n;

	nueva(d, &m, 2, &c, NULL);
	a = nuevo(&m, EE_SK_BARRACKS_ID, 0, 30.0f, 30.0f);
	b = nuevo(&m, EE_SK_BARRACKS_ID, 1, 70.0f, 30.0f);
	casa = nuevo(&m, EE_SK_HOUSE_ID, 0, 40.0f, 40.0f);
	llena(&m, 0, 5000.0f);
	llena(&m, 1, 5000.0f);
	comprueba(ee_sk_set_instant(&m, 0, a, 1) == EE_SK_INMEDIATA_PRONTO && !m.entities[a].inmediata,
		"inmediata: no antes de los cinco minutos");
	pasa(&m, 301.0f);
	comprueba(ee_sk_set_instant(&m, 1, b, 1) == EE_SK_INMEDIATA_NO &&
		ee_sk_set_instant(&m, 0, b, 1) == EE_SK_INMEDIATA_NO &&
		ee_sk_set_instant(&m, 0, casa, 1) == EE_SK_INMEDIATA_NO,
		"inmediata: ni sin el poder, ni en lo ajeno, ni en lo que no entrena");
	memcpy(antes, m.stock[0], sizeof antes);
	comprueba(ee_sk_queue_at(&m, 0, a, GUERRERO) == 0 && ee_sk_queue_of(&m, a) != NULL,
		"inmediata: sin ella, a la cola");
	comprueba(ee_sk_set_instant(&m, 0, a, 1) == EE_SK_INMEDIATA_OK && m.entities[a].inmediata &&
		ee_sk_queue_of(&m, a) == NULL && !memcmp(antes, m.stock[0], sizeof antes),
		"inmediata: al ponerla se vacia la cola y se devuelve");
	vuelve(d, &m);
	comprueba(m.entities[a].inmediata, "inmediata: se guarda");
	n = cuantos(&m, 0, GUERRERO);
	(void)ee_sk_queue_cost(&m, 0, -1, GUERRERO, coste);
	comprueba(ee_sk_queue_at(&m, 0, a, GUERRERO) == 0 && cuantos(&m, 0, GUERRERO) == n + 1 &&
		ee_sk_queue_of(&m, a) == NULL && casi(antes[EE_RESOURCE_FOOD] - m.stock[0][EE_RESOURCE_FOOD],
		floorf(coste[EE_RESOURCE_FOOD] * EE_SK_INMEDIATA_RECARGO + 0.5f)), "inmediata: sale ya, y mas cara");
	comprueba(ee_sk_set_instant(&m, 0, m.capital[0], 1) == EE_SK_INMEDIATA_OK && !m.entities[a].inmediata,
		"inmediata: solo en uno");
	llena(&m, 0, 1.0f);
	comprueba(ee_sk_queue_at(&m, 0, m.capital[0], EE_SK_CITIZEN_ID) != 0, "inmediata: sin recursos, no");
	comprueba(ee_sk_set_instant(&m, 0, m.capital[0], 0) == EE_SK_INMEDIATA_OK &&
		!m.entities[m.capital[0]].inmediata, "inmediata: y se quita");
	anota(antes[EE_RESOURCE_FOOD] - m.stock[0][EE_RESOURCE_FOOD]);
	ee_sk_free(&m);
}

/* Bundeswehr: ciudadanos a partisanos por 40 de hierro, de la IX a la XII. */
static void poder_bundeswehr(const datos *d)
{
	ee_civ c = con_poder(d, EE_CIV_PODER_BUNDESWEHR);
	ee_sk_match m;
	float coste[7];
	int sel[4], k;

	nueva(d, &m, 8, &c, NULL);
	llena(&m, 0, 100.0f);
	llena(&m, 1, 100.0f);
	for (k = 0; k < 3; k++)
		sel[k] = nuevo(&m, EE_SK_CITIZEN_ID, 0, 30.0f + (float)k, 30.0f);
	sel[3] = nuevo(&m, EE_SK_CITIZEN_ID, 1, 70.0f, 30.0f);
	m.entities[sel[0]].hp *= 0.5f;
	m.entities[sel[0]].carga = 5.0f;
	m.epoch[0] = 7;
	comprueba(ee_sk_enlist_state(&m, 0, NULL) == EE_SK_ALISTA_EPOCA, "bundeswehr: antes de la IX, no");
	m.epoch[0] = 12;
	comprueba(ee_sk_enlist_state(&m, 0, NULL) == EE_SK_ALISTA_EPOCA, "bundeswehr: ni desde la XIII");
	m.epoch[0] = 11;
	comprueba(ee_sk_enlist_state(&m, 0, coste) == EE_SK_ALISTA_OK && casi(coste[EE_RESOURCE_IRON], 40.0f),
		"bundeswehr: 40 de hierro");
	m.epoch[0] = 8;
	comprueba(ee_sk_order_enlist(&m, 1, sel + 3, 1) == 0 && ee_sk_order_enlist(&m, 0, sel + 3, 1) == 0,
		"bundeswehr: ni sin el poder ni a los de otro");
	comprueba(ee_sk_order_enlist(&m, 0, sel, 3) == 2 && cuantos(&m, 0, PARTISANO) == 2 &&
		m.entities[sel[2]].type_id == EE_SK_CITIZEN_ID && casi(m.stock[0][EE_RESOURCE_IRON], 20.0f),
		"bundeswehr: hasta donde llega el hierro");
	comprueba(casi(m.entities[sel[0]].hp * 2.0f, m.entities[sel[0]].max_hp) &&
		casi(m.entities[sel[0]].carga, 0.0f), "bundeswehr: conservan el dano y pierden la carga");
	comprueba(ee_sk_enlist_state(&m, 0, NULL) == EE_SK_ALISTA_FALTA, "bundeswehr: ya no hay para otro");
	vuelve(d, &m);
	pasa(&m, 5.0f);
	anota(m.entities[sel[0]].hp);
	ee_sk_free(&m);
}

/* Fanatismo: vida por dano, un rato. */
static void poder_fanatismo(const datos *d)
{
	ee_civ c = con_poder(d, EE_CIV_PODER_FANATISMO);
	ee_sk_match m;
	int sel[5], b;
	float vida, antes, con;

	nueva(d, &m, 2, &c, NULL);
	sel[0] = nuevo(&m, GUERRERO, 0, 30.0f, 30.0f);
	sel[1] = nuevo(&m, EE_SK_CITIZEN_ID, 0, 30.0f, 33.0f);
	sel[2] = nuevo(&m, CATAPULTA, 0, 30.0f, 36.0f);
	sel[3] = nuevo(&m, GUERRERO, 1, 70.0f, 70.0f);
	sel[4] = nuevo(&m, SACERDOTE, 0, 30.0f, 39.0f);
	b = nuevo(&m, EE_SK_HOUSE_ID, 1, 31.0f, 30.0f);
	m.entities[b].hp = 2000.0f; /* que aguante el rato */
	antes = quita(&m, sel[0], b);
	vida = m.entities[sel[0]].hp;
	comprueba(ee_sk_order_fanatic(&m, 0, sel, 5) == 1 && casi(m.entities[sel[0]].hp,
		vida - EE_SK_FANATICO_VIDA * m.entities[sel[0]].max_hp), "fanatismo: solo la infanteria, y cuesta vida");
	comprueba(ee_sk_order_fanatic(&m, 1, sel + 3, 1) == 0, "fanatismo: sin el poder, no");
	comprueba(ee_sk_order_fanatic(&m, 0, sel, 1) == 0, "fanatismo: no se suma");
	m.entities[sel[1]].alive = m.entities[sel[2]].alive = m.entities[sel[4]].alive = 0; /* que no ayuden */
	vuelve(d, &m);
	con = quita(&m, sel[0], b);
	comprueba(casi(con, antes * (1.0f + EE_SK_FANATICO_DANO)), "fanatismo: un cuarto mas de dano");
	pasa(&m, EE_SK_FANATICO_DURA);
	comprueba(casi(quita(&m, sel[0], b), antes), "fanatismo: y se pasa");
	m.entities[sel[0]].hp = EE_SK_FANATICO_VIDA * m.entities[sel[0]].max_hp;
	comprueba(ee_sk_order_fanatic(&m, 0, sel, 1) == 0, "fanatismo: nadie muere de ello");
	anota(con);
	ee_sk_free(&m);
}

/* Los numeros que el motor lleva escritos, contra la fila de dbcalamity.dat: el cero final. */
static void comprueba_fila(const datos *d, uint32_t fila, const uint32_t (*pares)[2], const char *que)
{
	int i = ee_ssa_find(d->archivo, "db/dbcalamity.dat"), bien;
	void *datos = NULL;
	size_t n = 0;

	bien = i >= 0 && ee_ssa_read(d->archivo, (uint32_t)i, &datos, &n) == 0 && n >= 4u + 236u * (fila + 1u);
	for (; bien && (*pares)[0]; pares++) {
		const unsigned char *p = (const unsigned char *)datos + 4 + 236u * fila + (*pares)[0];

		bien = ((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24) ==
			(*pares)[1];
	}
	comprueba(bien, que);
	free(datos);
}

/* Flechas ardientes: incendian edificios y barcos. */
static void poder_flechas(const datos *d)
{
	static const uint32_t flecha[][2] = { { 140, 70000 }, { 192, 4000 }, { 184, 5 }, { 188, 10 },
		{ 220, 50 }, { 224, 83 }, { 100, 0x4089999au }, { 104, 0x3d4ccccdu }, { 0, 0 } };
	static const uint32_t contagiado[][2] = { { 140, 35000 }, { 192, 2000 }, { 184, 10 }, { 188, 30 },
		{ 224, 83 }, { 100, 0x4089999au }, { 104, 0x3d4ccccdu }, { 0, 0 } };
	ee_civ c = con_poder(d, EE_CIV_PODER_FLECHAS);
	ee_sk_match m;
	int a, b, v, casa, k, contagios = 0;
	float vida;

	comprueba_fila(d, 23, flecha, "flechas: los numeros son los de la fila 23");
	comprueba_fila(d, 24, contagiado, "flechas: y los del contagio, los de la 24");
	comprueba(casi(ee_religion_get(&d->rel, 726)->poder, 100.0f) &&
		casi(ee_religion_get(&d->rel, 726)->recarga, 4.0f), "flechas: el poder, el de la version ardiente");
	nueva(d, &m, 3, &c, NULL);
	a = nuevo(&m, ARQUERO, 0, 30.0f, 30.0f);
	b = nuevo(&m, ARQUERO, 1, 70.0f, 70.0f);
	v = nuevo(&m, GUERRERO, 1, 31.0f, 60.0f);
	casa = nuevo(&m, EE_SK_BARRACKS_ID, 1, 32.0f, 30.0f);
	comprueba(casi(ee_sk_civ_power_max(&m, 0, ARQUERO), 100.0f) &&
		casi(ee_sk_civ_power_max(&m, 1, ARQUERO), 0.0f) &&
		casi(ee_sk_civ_power_max(&m, 0, GUERRERO), 0.0f), "flechas: solo los arqueros de quien tiene el poder");
	m.entities[a].poder = 49.0f;
	(void)quita(&m, a, casa);
	comprueba(!(m.entities[casa].fuego > 0.0f), "flechas: sin poder reunido, no arde");
	for (k = 0; k < 5 && !(m.entities[casa].fuego > 0.0f); k++)
		(void)quita(&m, a, casa);
	comprueba(m.entities[casa].fuego > 69.0f && m.entities[a].poder < 1.0f && !(m.entities[b].poder > 0.0f),
		"flechas: con 50, si, y se gastan");
	vuelve(d, &m);
	m.entities[a].alive = 0;
	vida = m.entities[casa].hp;
	pasa(&m, 60.0f);
	vida -= m.entities[casa].hp;
	anota(vida);
	comprueba(vida >= 5.0f * 14.0f && vida <= 10.0f * 15.0f, "flechas: de 5 a 10 cada cuatro segundos");
	pasa(&m, 11.0f);
	comprueba(!(m.entities[casa].fuego > 0.0f) && !m.entities[casa].fuego_de, "flechas: y se apaga");
	a = nuevo(&m, ARQUERO, 0, 30.0f, 60.0f);
	m.entities[a].poder = 100.0f;
	(void)quita(&m, a, v);
	comprueba(!(m.entities[v].fuego > 0.0f) && m.entities[a].poder > 99.0f, "flechas: a las personas, no");
	m.entities[a].alive = m.entities[v].alive = 0;
	/* al vecino: una de cada veinte veces */
	v = nuevo(&m, EE_SK_HOUSE_ID, 1, 34.5f, 30.0f);
	k = nuevo(&m, EE_SK_HOUSE_ID, 0, 32.0f, 33.0f);
	for (a = 0; a < 400 && !contagios; a++) {
		m.entities[casa].hp = m.entities[casa].max_hp;
		m.entities[casa].fuego = 70.0f;
		m.entities[casa].fuego_de = 1;
		pasa(&m, 1.0f);
		contagios = m.entities[v].fuego > 0.0f;
	}
	comprueba(contagios && a > 4 && m.entities[v].fuego_ajeno && !(m.entities[k].fuego > 0.0f),
		"flechas: se contagia al vecino, y no a lo de quien lo prendio");
	anota((float)a);
	ee_sk_free(&m);
}

/* Comandos SAS: del cuartel, desde la X, con cargas para los edificios. */
static void poder_sas(const datos *d)
{
	static const uint32_t fila[][2] = { { 140, 1500 }, { 220, 50 }, { 224, 101 }, { 176, 773 }, { 0, 0 } };
	ee_civ c = con_poder(d, EE_CIV_PODER_SAS);
	ee_sk_match m;
	float coste[7], vida;
	int cuartel, a, b, casa, mia, i;

	comprueba_fila(d, 29, fila, "sas: los numeros son los de la fila 29");
	nueva(d, &m, 9, &c, NULL);
	cuartel = nuevo(&m, EE_SK_BARRACKS_ID, 0, 30.0f, 50.0f);
	b = nuevo(&m, EE_SK_BARRACKS_ID, 1, 80.0f, 50.0f);
	llena(&m, 0, 1000.0f);
	llena(&m, 1, 1000.0f);
	comprueba(ee_sk_queue_at(&m, 1, b, EE_SK_SAS_ID) != 0 && !ee_sk_offers(&m, 1, EE_SK_SAS_ID),
		"sas: sin el poder, no");
	comprueba(ee_sk_team_cost(&m, 0, EE_SK_SAS_ID, coste) == 0 && casi(coste[EE_RESOURCE_GOLD], 40.0f) &&
		casi(coste[EE_RESOURCE_IRON], 40.0f) && casi(ee_sk_team_time(&m, 0, EE_SK_SAS_ID), 40.0f),
		"sas: 40 de oro, 40 de hierro y 40 segundos");
	comprueba(ee_sk_queue_at(&m, 0, cuartel, EE_SK_SAS_ID) == 0, "sas: los entrena el cuartel");
	pasa(&m, 41.0f);
	comprueba(cuantos(&m, 0, EE_SK_SAS_ID) == 1, "sas: y salen");
	for (i = 0; i < (int)m.n_entities && m.entities[i].type_id != EE_SK_SAS_ID; i++)
		;
	a = i;
	casa = nuevo(&m, EE_SK_HOUSE_ID, 1, 45.0f, 30.0f);
	mia = nuevo(&m, EE_SK_HOUSE_ID, 0, 30.0f, 30.0f);
	m.entities[casa].hp = m.entities[casa].max_hp = 5000.0f;
	m.entities[a].poder = 0.0f;
	comprueba(ee_sk_order_sabotage(&m, 0, &a, 1, casa) == 0 &&
		ee_sk_sabotage_state(&m, &m.entities[a], casa) == EE_SK_SABOTEA_SIN_PODER, "sas: con 50 de poder");
	pasa(&m, 13.0f);
	comprueba(ee_sk_sabotage_state(&m, &m.entities[a], mia) == EE_SK_SABOTEA_BLANCO &&
		ee_sk_order_sabotage(&m, 0, &a, 1, casa) == 1, "sas: y solo a los edificios del enemigo");
	pasa(&m, 0.5f);
	vuelve(d, &m);
	vida = m.entities[casa].hp;
	for (i = 0; i < 600 && !(m.entities[casa].bomba > 0.0f); i++)
		ee_sk_update(&m, 0.1f);
	comprueba(m.entities[casa].bomba > 1.0f && m.entities[a].poder < 51.0f && casi(m.entities[casa].hp, vida),
		"sas: llega y la pone");
	vuelve(d, &m);
	m.entities[a].alive = 0; /* que no dispare */
	pasa(&m, 2.0f);
	vida -= m.entities[casa].hp;
	anota(vida);
	comprueba(vida > 1000.0f && m.entities[casa].bomba_de == 0, "sas: y estalla sola");
	ee_sk_free(&m);
}

/* Un rio que parte el mapa en dos. */
static int rio(const void *datos, float x, float y)
{
	(void)datos;
	(void)y;
	return x > 45.0f && x < 55.0f ? EE_SK_SUELO_AGUA : EE_SK_SUELO_TIERRA;
}

static void sas_nada(const datos *d)
{
	ee_civ c = con_poder(d, EE_CIV_PODER_SAS);
	ee_sk_match m;
	int sel[2], en_el_agua = 0, k;

	nueva(d, &m, 9, &c, NULL);
	ee_sk_set_ground(&m, rio, NULL);
	sel[0] = nuevo(&m, EE_SK_SAS_ID, 0, 40.0f, 30.0f);
	sel[1] = nuevo(&m, PARTISANO, 0, 40.0f, 34.0f);
	ee_sk_order_move(&m, 0, sel, 2, 70.0f, 30.0f);
	for (k = 0; k < 900; k++) {
		ee_sk_update(&m, 0.1f);
		en_el_agua += rio(NULL, m.entities[sel[0]].x, 0.0f) == EE_SK_SUELO_AGUA;
		if (en_el_agua == 5)
			vuelve(d, &m);
	}
	comprueba(en_el_agua > 10 && m.entities[sel[0]].x > 65.0f, "sas: cruza el rio a nado");
	comprueba(m.entities[sel[1]].x < 46.0f, "sas: el partisano se queda en la orilla");
	anota((float)en_el_agua);
	ee_sk_free(&m);
}

/* Ciberninja: deja parado un edificio. */
static void poder_ninja(const datos *d)
{
	static const uint32_t fila[][2] = { { 120, 0x40e00000u }, { 140, 150000 }, { 220, 75 }, { 224, 101 },
		{ 0, 0 } };
	ee_civ c = con_poder(d, EE_CIV_PODER_NINJA);
	ee_sk_match m;
	float coste[7], falta, lejos;
	int cuartel, torre, a, b, i;

	comprueba_fila(d, 28, fila, "ninja: los numeros son los de la fila 28");
	nueva(d, &m, 13, &c, NULL);
	cuartel = nuevo(&m, EE_SK_BARRACKS_ID, 0, 30.0f, 50.0f);
	comprueba(!ee_sk_available(&m, 0, EE_SK_NINJA_ID), "ninja: no antes de la XV");
	m.epoch[0] = m.epoch[1] = 14;
	llena(&m, 0, 1000.0f);
	comprueba(ee_sk_team_cost(&m, 0, EE_SK_NINJA_ID, coste) == 0 && casi(coste[EE_RESOURCE_FOOD], 50.0f) &&
		casi(coste[EE_RESOURCE_GOLD], 100.0f) && casi(coste[EE_RESOURCE_IRON], 100.0f) &&
		ee_sk_queue_at(&m, 0, cuartel, EE_SK_NINJA_ID) == 0 && !ee_sk_offers(&m, 1, EE_SK_NINJA_ID),
		"ninja: 50 de comida, 100 de oro y 100 de hierro, en el cuartel");
	pasa(&m, 31.0f);
	comprueba(cuantos(&m, 0, EE_SK_NINJA_ID) == 1, "ninja: y sale");
	a = nuevo(&m, EE_SK_NINJA_ID, 0, 50.0f, 20.0f);
	b = nuevo(&m, EE_SK_BARRACKS_ID, 1, 75.0f, 20.0f);
	m.entities[b].hp = m.entities[b].max_hp = 50000.0f;
	llena(&m, 1, 5000.0f);
	comprueba(ee_sk_queue_at(&m, 1, b, PARTISANO) == 0 || ee_sk_queue_at(&m, 1, b, GUARDIAN) == 0,
		"ninja: el cuartel del otro entrena");
	m.entities[a].poder = 74.0f;
	comprueba(ee_sk_order_sabotage(&m, 0, &a, 1, b) == 0, "ninja: con 75 de poder");
	m.entities[a].poder = 100.0f;
	comprueba(ee_sk_order_sabotage(&m, 0, &a, 1, b) == 1, "ninja: va");
	for (i = 0; i < 300 && !ee_sk_disabled(&m.entities[b]); i++)
		ee_sk_update(&m, 0.1f);
	lejos = m.entities[b].x - m.entities[a].x;
	comprueba(ee_sk_disabled(&m.entities[b]) && lejos > 3.0f && m.entities[a].poder < 60.0f,
		"ninja: lo deja parado desde lejos");
	m.entities[a].alive = 0;
	ee_sk_queue_of(&m, b) ? (void)(falta = ee_sk_queue_of(&m, b)->falta) : (void)(falta = -1.0f);
	vuelve(d, &m);
	pasa(&m, 100.0f);
	comprueba(ee_sk_queue_of(&m, b) && casi(ee_sk_queue_of(&m, b)->falta, falta), "ninja: la cola espera");
	pasa(&m, 100.0f);
	comprueba(!ee_sk_disabled(&m.entities[b]) && !ee_sk_queue_of(&m, b), "ninja: y a los 150 segundos sigue");
	/* lo que solo se investiga en el */
	for (i = 0; i < (int)m.n_research_offers && !m.research_len[1]; i++) {
		const ee_tech_node *t = ee_techtree_get(&d->arbol, m.research_offers[i]);

		if (t && t->n_builders && t->builders[0] == EE_SK_BARRACKS_ID)
			(void)ee_sk_queue_research(&m, 1, t->tech_id);
	}
	falta = m.research_left[1];
	m.entities[b].apagado = 1.0f;
	pasa(&m, 0.9f);
	comprueba(m.research_len[1] == 1 && casi(m.research_left[1], falta), "ninja: ni investiga");
	pasa(&m, 0.5f);
	comprueba(m.research_left[1] < falta, "ninja: hasta que vuelve");
	/* una torre */
	torre = nuevo(&m, EE_SK_TOWER_ID, 1, 75.0f, 60.0f);
	a = nuevo(&m, EE_SK_CITIZEN_ID, 0, 77.0f, 60.0f);
	m.entities[torre].apagado = 5.0f;
	falta = m.entities[a].hp;
	pasa(&m, 4.0f);
	comprueba(casi(m.entities[a].hp, falta), "ninja: una torre parada no dispara");
	pasa(&m, 3.0f);
	comprueba(m.entities[a].hp < falta, "ninja: y despues, si");
	anota(lejos);
	ee_sk_free(&m);
}

/* Base de misiles: se guardan hasta cinco, y solo los para la bateria antimisiles. */
static void poder_misiles(const datos *d)
{
	ee_civ c = con_poder(d, EE_CIV_PODER_MISILES);
	ee_sk_match m;
	float coste[7], falta, vida;
	int a, base, casa, lejos, bateria, k;

	nueva(d, &m, 12, &c, NULL);
	comprueba(ee_sk_available(&m, 0, EE_SK_BASE_MISILES_ID) &&
		!ee_sk_available(&m, 1, EE_SK_BASE_MISILES_ID), "misiles: solo con el poder");
	comprueba(ee_sk_team_cost(&m, 0, EE_SK_BASE_MISILES_ID, coste) == 0 &&
		casi(coste[EE_RESOURCE_WOOD], 2000.0f) && ee_sk_team_cost(&m, 0, EE_SK_ICBM_ID, coste) == 0 &&
		casi(coste[EE_RESOURCE_GOLD], 1000.0f) && casi(coste[EE_RESOURCE_IRON], 1000.0f) &&
		casi(ee_sk_team_time(&m, 0, EE_SK_ICBM_ID), 25.0f), "misiles: lo que cuestan");
	llena(&m, 0, 100000.0f);
	a = nuevo(&m, EE_SK_CITIZEN_ID, 0, 30.0f, 30.0f);
	base = ee_sk_order_build(&m, 0, &a, 1, EE_SK_BASE_MISILES_ID, 34.0f, 30.0f);
	pasa(&m, 65.0f);
	comprueba(base >= 0 && !m.entities[base].under_construction &&
		casi(m.entities[base].max_hp, 6000.0f), "misiles: se levanta");
	comprueba(!ee_sk_is_launcher(&m, &m.entities[base], NULL), "misiles: vacia no lanza");
	for (k = 0; k < 6; k++)
		(void)ee_sk_queue_at(&m, 0, base, EE_SK_ICBM_ID);
	comprueba(ee_sk_queue_of(&m, base) && ee_sk_queue_of(&m, base)->n == EE_SK_ICBM_MAX,
		"misiles: no se encargan mas de los que caben");
	k = ee_sk_population(&m, 0);
	pasa(&m, 51.0f);
	comprueba(m.entities[base].misiles == 2 && ee_sk_population(&m, 0) == k && !cuantos(&m, 0, EE_SK_ICBM_ID),
		"misiles: se quedan en la base");
	casa = nuevo(&m, EE_SK_BARRACKS_ID, 1, 80.0f, 40.0f);
	lejos = nuevo(&m, EE_SK_BARRACKS_ID, 1, 80.0f, 55.0f);
	vida = m.entities[lejos].hp;
	comprueba(ee_sk_order_missile(&m, 0, &base, 1, 80.0f, 40.0f, &falta) == EE_MISIL_OK &&
		m.misiles.n == 1 && m.entities[base].misiles == 1, "misiles: sale");
	comprueba(ee_sk_order_missile(&m, 0, &base, 1, 80.0f, 40.0f, &falta) == EE_MISIL_RECARGA &&
		falta > 29.0f, "misiles: y el siguiente, a los 30 segundos");
	vuelve(d, &m);
	pasa(&m, 12.0f);
	comprueba(!m.misiles.n && !m.entities[casa].alive && casi(m.entities[lejos].hp, vida),
		"misiles: acaba con lo que hay alli y con nada mas");
	/* con una bateria al lado */
	bateria = nuevo(&m, 741, 1, 78.0f, 56.0f);
	(void)nuevo(&m, 145, 1, 82.0f, 52.0f);
	pasa(&m, 20.0f);
	comprueba(ee_sk_order_missile(&m, 0, &base, 1, 80.0f, 55.0f, &falta) == EE_MISIL_OK, "misiles: otro");
	pasa(&m, 12.0f);
	comprueba(!m.misiles.n && m.entities[lejos].alive && casi(m.entities[lejos].hp, vida),
		"misiles: la bateria lo derriba");
	m.entities[bateria].alive = 0;
	m.entities[base].misiles = 1;
	pasa(&m, 20.0f);
	(void)ee_sk_order_missile(&m, 0, &base, 1, 80.0f, 55.0f, &falta);
	pasa(&m, 12.0f);
	comprueba(!m.entities[lejos].alive, "misiles: un antiaereo no");
	anota(m.stock[0][EE_RESOURCE_GOLD]);
	ee_sk_free(&m);
}

/* Paracaidistas: ocho soldados donde diga la bandera del aeropuerto. */
static void poder_paracaidistas(const datos *d)
{
	ee_civ c = con_poder(d, EE_CIV_PODER_PARACAIDISTAS);
	ee_sk_match m;
	float coste[7], x = 0.0f;
	int base, otra, avion, k, n;

	nueva(d, &m, 10, &c, NULL);
	ee_sk_set_ground(&m, rio, NULL);
	base = nuevo(&m, EE_SK_AIRPORT_ID, 0, 25.0f, 50.0f);
	otra = nuevo(&m, EE_SK_AIRPORT_ID, 1, 80.0f, 80.0f);
	llena(&m, 0, 5000.0f);
	llena(&m, 1, 5000.0f);
	comprueba(ee_sk_queue_at(&m, 1, otra, EE_SK_PARACAIDISTAS_ID) != 0, "paracaidistas: solo con el poder");
	comprueba(ee_sk_team_cost(&m, 0, EE_SK_PARACAIDISTAS_ID, coste) == 0 &&
		casi(coste[EE_RESOURCE_FOOD], 320.0f) && casi(coste[EE_RESOURCE_GOLD], 100.0f) &&
		casi(coste[EE_RESOURCE_IRON], 320.0f) &&
		casi(ee_sk_team_time(&m, 0, EE_SK_PARACAIDISTAS_ID), 80.0f), "paracaidistas: lo que cuestan");
	for (k = 0; k < 3; k++)
		(void)ee_sk_queue_at(&m, 0, base, EE_SK_PARACAIDISTAS_ID);
	pasa(&m, 81.0f);
	for (avion = 0; avion < (int)m.n_entities && m.entities[avion].type_id != EE_SK_PARACAIDISTAS_ID; avion++)
		;
	comprueba(cuantos(&m, 0, EE_SK_PARACAIDISTAS_ID) == 1 && m.entities[avion].altura <= 0.0f &&
		ee_sk_population(&m, 0) == EE_SK_PARACAIDISTAS, "paracaidistas: espera en tierra a la bandera");
	(void)ee_sk_order_rally(&m, 0, &base, 1, 75.0f, 50.0f, -1, 0);
	pasa(&m, 3.0f);
	comprueba(m.entities[avion].altura > 0.0f, "paracaidistas: y sale");
	vuelve(d, &m);
	n = ee_sk_population(&m, 0);
	pasa(&m, 15.0f);
	comprueba(cuantos(&m, 0, MARINE) == EE_SK_PARACAIDISTAS && !cuantos(&m, 0, EE_SK_PARACAIDISTAS_ID) &&
		ee_sk_population(&m, 0) == n, "paracaidistas: caen ocho, y el avion se va");
	for (k = 0; k < (int)m.n_entities; k++)
		if (m.entities[k].alive && m.entities[k].type_id == MARINE) {
			comprueba(m.entities[k].x > 68.0f && m.entities[k].x < 82.0f, "paracaidistas: alli");
			x += m.entities[k].x + m.entities[k].y;
			m.entities[k].alive = 0;
		}
	anota(x);
	/* el segundo se cae por el camino */
	pasa(&m, 62.0f);
	for (k = 0; k < 400 && !cuantos(&m, 0, EE_SK_PARACAIDISTAS_ID); k++)
		ee_sk_update(&m, 0.1f);
	pasa(&m, 4.0f);
	for (k = 0; k < (int)m.n_entities; k++)
		if (m.entities[k].alive && m.entities[k].type_id == EE_SK_PARACAIDISTAS_ID)
			m.entities[k].alive = 0;
	pasa(&m, 15.0f);
	comprueba(!cuantos(&m, 0, MARINE), "paracaidistas: si lo derriban, se pierden");
	/* al tercero se le acaba el combustible encima del agua */
	for (k = 0; k < 900 && !cuantos(&m, 0, EE_SK_PARACAIDISTAS_ID); k++)
		ee_sk_update(&m, 0.1f);
	for (avion = 0; avion < (int)m.n_entities && !(m.entities[avion].alive &&
		m.entities[avion].type_id == EE_SK_PARACAIDISTAS_ID); avion++)
		;
	for (k = 0; k < 300 && avion < (int)m.n_entities && m.entities[avion].x < 49.0f; k++)
		ee_sk_update(&m, 0.1f);
	comprueba(avion < (int)m.n_entities, "paracaidistas: el tercero");
	m.entities[avion < (int)m.n_entities ? avion : 0].combustible = 0.05f;
	pasa(&m, 0.2f);
	for (k = n = 0; k < (int)m.n_entities; k++)
		n += m.entities[k].alive && m.entities[k].type_id == MARINE &&
			(m.entities[k].x < 46.0f || m.entities[k].x > 54.0f); /* media celda */
	comprueba(n == EE_SK_PARACAIDISTAS, "paracaidistas: sin combustible, los suelta, y llegan a la orilla");
	ee_sk_free(&m);
}

/* Adaptacion: al convertir un centro se roba el poder del otro y, si no, un avance. */
static void poder_adaptacion(const datos *d)
{
	ee_civ c = con_poder(d, EE_CIV_PODER_ADAPTACION), otra = con_poder(d, EE_CIV_PODER_MERCADO);
	ee_sk_match m;
	uint32_t que = 0;
	int sel[4], templo, centro, k, i;

	nueva(d, &m, 10, &c, &otra);
	llena(&m, 0, 20000.0f);
	llena(&m, 1, 20000.0f);
	/* sin investigar nada, los centros si y los demas edificios no */
	sel[0] = nuevo(&m, SACERDOTE, 0, 50.0f, 30.0f);
	centro = ee_sk_spawn_object(&m, EE_SK_SETTLEMENT_ID, 1, 54.0f, 30.0f, 1);
	k = ee_sk_spawn_object(&m, EE_SK_BARRACKS_ID, 1, 60.0f, 24.0f, 1);
	comprueba(centro >= 0 && ee_sk_convert_state(&m, sel[0], centro) == EE_CONV_SE_PUEDE,
		"adaptacion: convierte un centro sin investigarlo");
	comprueba(k >= 0 && ee_sk_convert_state(&m, sel[0], k) != EE_CONV_SE_PUEDE,
		"adaptacion: un cuartel, no");
	m.entities[sel[0]].alive = m.entities[centro].alive = m.entities[k].alive = 0;
	templo = nuevo(&m, EE_TEMPLO_ID, 0, 25.0f, 60.0f);
	(void)templo;
	for (i = 0; i < (int)m.n_research_offers; i++) { /* con lo que los sacerdotes convierten edificios */
		const ee_tech_node *t = ee_techtree_get(&d->arbol, m.research_offers[i]);

		if (t && t->n_builders && t->builders[0] == EE_TEMPLO_ID && t->start_epoch <= 10)
			(void)ee_sk_queue_research(&m, 0, t->tech_id);
		if (m.research_len[0] >= EE_SK_RESEARCH_QUEUE)
			pasa(&m, 400.0f);
	}
	pasa(&m, 1500.0f);
	for (k = 0; k < 4; k++)
		sel[k] = nuevo(&m, SACERDOTE, 0, 50.0f, 40.0f + (float)k);
	for (k = 0; k < 4; k++)
		m.entities[sel[k]].poder = 100.0f;
	for (i = 0; i < 2; i++) {
		centro = ee_sk_spawn_object(&m, i ? EE_SK_SETTLEMENT_ID : EE_SK_TOWN_CENTER_ID, 1, 54.0f,
			42.0f + 12.0f * (float)i, 1);
		comprueba(centro >= 0, "adaptacion: el centro del otro");
		m.entities[centro].dentro = 5;
		for (k = 0; k < 4000 && m.entities[centro].team == 1; k++) {
			if (k % 100 == 0)
				(void)ee_sk_order_convert(&m, 0, sel, 4, centro);
			ee_sk_update(&m, 0.1f);
		}
		comprueba(m.entities[centro].team == 0 && m.entities[centro].type_id == EE_SK_SETTLEMENT_ID,
			"adaptacion: el centro pasa a ser un asentamiento suyo");
		k = (int)ee_sk_stolen(&m, 0, &que);
		anota((float)que);
		if (!i) {
			comprueba(k == 1 && que == EE_CIV_PODER_MERCADO && ee_sk_civ_power(&m, 0, EE_CIV_PODER_MERCADO) &&
				ee_sk_civ_power(&m, 0, EE_CIV_PODER_ADAPTACION) && ee_sk_civ_power(&m, 1, EE_CIV_PODER_MERCADO),
				"adaptacion: primero roba el poder, y el otro no lo pierde");
			comprueba(ee_sk_offers(&m, 0, EE_SK_MERCADO_ID) && ee_sk_available(&m, 0, EE_SK_MERCADO_ID),
				"adaptacion: y ya puede levantar mercados");
			vuelve(d, &m);
			comprueba(ee_sk_offers(&m, 0, EE_SK_MERCADO_ID) && ee_sk_stolen(&m, 0, NULL) == 1,
				"adaptacion: lo robado se guarda");
			/* algo que robarle despues */
			(void)nuevo(&m, EE_SK_BARRACKS_ID, 1, 80.0f, 30.0f);
			for (k = 0; k < (int)m.n_research_offers && !m.research_len[1]; k++) {
				const ee_tech_node *t = ee_techtree_get(&d->arbol, m.research_offers[k]);

				if (t && !t->requires_tech && !ee_sk_research_done(&m, 0, t->tech_id))
					(void)ee_sk_queue_research(&m, 1, t->tech_id);
			}
			comprueba(m.research_len[1] == 1, "adaptacion: el otro investiga algo");
			pasa(&m, 300.0f);
		} else {
			comprueba(k == 2 && que >= 1000u && ee_sk_research_done(&m, 0, que) &&
				ee_sk_research_done(&m, 1, que), "adaptacion: despues, un avance que le falte");
		}
	}
	ee_sk_reset(&m);
	comprueba(!ee_sk_stolen(&m, 0, NULL) && !ee_sk_offers(&m, 0, EE_SK_MERCADO_ID),
		"adaptacion: al empezar otra, sin lo robado");
	ee_sk_free(&m);
}

/* Pasos hasta que cambia de dueno, o `tope`. */
static int hasta_convertir(ee_sk_match *m, int victima, int tope)
{
	int de = m->entities[victima].team, k;

	for (k = 0; k < tope && m->entities[victima].team == de; k++)
		ee_sk_update(m, 0.1f);
	return k;
}

/* Torre de sacerdotes: convierte a los que se le acercan, de uno en uno. */
static void poder_torre(const datos *d)
{
	const ee_religion_objeto *o = ee_religion_get(&d->rel, EE_TORRE_SACERDOTES_ID);
	ee_civ c = con_poder(d, EE_CIV_PODER_TORRE);
	ee_sk_match m;
	ee_sk_stats antes, luego;
	float coste[7], x;
	int gente, torre, sel[3], casa, uni, k;

	comprueba(casi(o->poder, 100.0f) && casi(o->recarga, 6.0f) && casi(o->convierte, 1.5f),
		"torre: poder 100, 6 por segundo y segundo y medio por conversion");
	nueva(d, &m, 1, &c, NULL);
	comprueba(ee_sk_available(&m, 0, EE_TORRE_SACERDOTES_ID) && ee_sk_offers(&m, 0, EE_TORRE_SACERDOTES_ID) &&
		!ee_sk_offers(&m, 1, EE_TORRE_SACERDOTES_ID) && !ee_sk_available(&m, 1, EE_TORRE_SACERDOTES_ID),
		"torre: solo con el poder");
	comprueba(ee_sk_team_cost(&m, 0, EE_TORRE_SACERDOTES_ID, coste) == 0 &&
		casi(coste[EE_RESOURCE_WOOD], 100.0f) && casi(coste[EE_RESOURCE_GOLD], 60.0f) &&
		casi(ee_sk_team_time(&m, 0, EE_TORRE_SACERDOTES_ID), 50.0f), "torre: 100 de madera, 60 de oro, 50 s");
	llena(&m, 0, 10000.0f);
	gente = nuevo(&m, EE_SK_CITIZEN_ID, 0, 47.0f, 30.0f);
	torre = ee_sk_order_build(&m, 0, &gente, 1, EE_TORRE_SACERDOTES_ID, 50.0f, 30.0f);
	pasa(&m, 30.0f);
	comprueba(torre >= 0 && m.entities[torre].under_construction && !(m.entities[torre].poder > 0.0f),
		"torre: en obras no reune poder");
	pasa(&m, 40.0f);
	comprueba(!m.entities[torre].under_construction && casi(m.entities[torre].max_hp, 1050.0f) &&
		m.entities[torre].poder > 10.0f, "torre: se levanta");
	m.entities[gente].alive = 0;
	x = m.entities[torre].x;
	/* tres a tiro y uno fuera */
	for (k = 0; k < 3; k++)
		sel[k] = nuevo(&m, EE_SK_CITIZEN_ID, 1, 51.5f + 0.4f * (float)k, 30.0f);
	casa = nuevo(&m, EE_SK_CITIZEN_ID, 1, 50.0f, 46.0f);
	m.entities[torre].poder = 99.0f;
	k = hasta_convertir(&m, sel[0], 100);
	anota((float)k);
	comprueba(k >= 15 && k <= 24, "torre: convierte sola al mas cercano en segundo y medio");
	comprueba(m.entities[sel[1]].team == 1 && m.entities[torre].poder < 2.0f, "torre: a uno, y gasta los 100");
	vuelve(d, &m);
	k = hasta_convertir(&m, sel[1], 400);
	anota((float)k);
	comprueba(k > 170 && k < 200 && m.entities[sel[2]].team == 1, "torre: y al siguiente, cuando los reune");
	/* mandada, al que se le diga */
	(void)hasta_convertir(&m, sel[2], 400);
	m.entities[torre].poder = 0.0f;
	for (k = 0; k < 3; k++)
		m.entities[sel[k]].alive = 0;
	for (k = 0; k < 3; k++)
		sel[k] = nuevo(&m, EE_SK_CITIZEN_ID, 1, 51.5f + 0.4f * (float)k, 30.0f);
	for (k = 0; k < 3; k++)
		m.entities[sel[k]].hp = m.entities[sel[k]].max_hp = 50000.0f; /* se pegan entre ellos */
	comprueba(ee_sk_order_convert(&m, 0, &torre, 1, casa) == 0, "torre: no a los que tiene lejos");
	comprueba(ee_sk_order_convert(&m, 0, &torre, 1, sel[2]) == 1 &&
		hasta_convertir(&m, sel[2], 400) < 400 && m.entities[sel[0]].team == 1,
		"torre: al que se le mande, aunque no sea el mas cercano");
	comprueba(casi(m.entities[torre].x, x) && m.entities[casa].team == 1, "torre: sin moverse");
	/* una bomba logica, y una universidad */
	m.entities[torre].apagado = 30.0f;
	m.entities[torre].poder = 100.0f;
	pasa(&m, 20.0f);
	comprueba(m.entities[sel[0]].team == 1, "torre: parada no convierte");
	pasa(&m, 14.0f);
	comprueba(m.entities[sel[0]].team == 0, "torre: y despues, si");
	uni = nuevo(&m, EE_UNIVERSIDAD_ID, 1, 56.0f, 30.0f);
	pasa(&m, 40.0f);
	comprueba(m.entities[torre].poder > 99.0f && m.entities[sel[1]].team == 1, "torre: ni a quien ampara una universidad");
	m.entities[uni].alive = 0;
	pasa(&m, 4.0f);
	comprueba(m.entities[sel[1]].team == 0, "torre: hasta que cae");
	/* las mejoras de las murallas y las torres tambien son para ella */
	ee_sk_stats_team(&m, 0, EE_TORRE_SACERDOTES_ID, 1, &antes);
	m.epoch[0] = 2;
	comprueba(ee_sk_queue_research(&m, 0, 3051) == 0, "torre: se investiga la siguiente torre");
	pasa(&m, 60.0f);
	ee_sk_stats_team(&m, 0, EE_TORRE_SACERDOTES_ID, 1, &luego);
	comprueba(casi(luego.hp, antes.hp * 1.2f) && casi(luego.alcance_juego, antes.alcance_juego + 1.0f),
		"torre: con la siguiente, un quinto mas de vida y una celda mas");
	ee_sk_free(&m);
}

/* Cruzados: espadas y caballeria que, si se les manda, convierten. */
static void poder_cruzados(const datos *d)
{
	static const uint32_t pares[][2] = { { 22, 742 }, { 23, 743 }, { 137, 744 }, { 139, 745 } };
	ee_civ c = con_poder(d, EE_CIV_PODER_CRUZADOS), a = con_poder(d, EE_CIV_PODER_ADAPTACION);
	const ee_religion_objeto *o = ee_religion_get(&d->rel, 742);
	ee_sk_match m;
	float una[7], otra[7], vida;
	int cuartel, establo, suyo, x, v, w, k, i;

	comprueba(casi(o->poder, 100.0f) && casi(o->recarga, 3.0f) && casi(o->convierte, 6.0f) &&
		casi(o->alcance, 4.0f), "cruzados: poder 100, 3 por segundo, 6 s y 4 celdas");
	nueva(d, &m, 2, &c, NULL);
	cuartel = nuevo(&m, EE_SK_BARRACKS_ID, 0, 30.0f, 50.0f);
	establo = nuevo(&m, 64, 0, 30.0f, 60.0f);
	suyo = nuevo(&m, EE_SK_BARRACKS_ID, 1, 80.0f, 50.0f);
	(void)nuevo(&m, 64, 1, 80.0f, 60.0f);
	llena(&m, 0, 100000.0f);
	llena(&m, 1, 100000.0f);
	comprueba(!ee_sk_available(&m, 0, 742) && !ee_sk_available(&m, 0, 744), "cruzados: no antes de la IV");
	m.epoch[0] = m.epoch[1] = 3;
	for (k = 0; k < 4; k++) {
		(void)ee_sk_team_cost(&m, 0, pares[k][0], una);
		(void)ee_sk_team_cost(&m, 0, pares[k][1], otra);
		comprueba(!memcmp(una, otra, sizeof una) && casi(ee_sk_object_time(&m, pares[k][0]),
			ee_sk_object_time(&m, pares[k][1])) && !ee_sk_offers(&m, 1, pares[k][1]) &&
			!ee_sk_available(&m, 1, pares[k][1]), "cruzados: cuestan lo mismo, y solo con el poder");
	}
	comprueba(ee_sk_available(&m, 0, 744) && !ee_sk_available(&m, 0, 137) && ee_sk_available(&m, 1, 137) &&
		ee_sk_current(&m, 0, 137) == 744 && ee_sk_current(&m, 1, 137) == 137, "cruzados: en lugar de la caballeria");
	/* las mejoras de las espadas, las suyas */
	x = nuevo(&m, 21, 0, 35.0f, 50.0f);
	comprueba(ee_sk_research_state(&m, 0, 4081) != EE_SK_TECH_OK && !ee_sk_research_open(&m, 0, 4081) &&
		ee_sk_research_state(&m, 1, 4080) != EE_SK_TECH_OK && !ee_sk_research_open(&m, 1, 4080) &&
		ee_sk_queue_research(&m, 0, 4080) == 0 && ee_sk_queue_research(&m, 1, 4081) == 0,
		"cruzados: cada uno investiga la suya");
	pasa(&m, 45.0f);
	comprueba(m.entities[x].type_id == 742 && ee_sk_available(&m, 0, 742) && !ee_sk_available(&m, 0, 22) &&
		ee_sk_available(&m, 1, 22) && ee_sk_current(&m, 0, 21) == 742 && ee_sk_current(&m, 1, 21) == 22,
		"cruzados: y salen de los maceros");
	comprueba(ee_sk_queue_at(&m, 0, cuartel, 742) == 0 && ee_sk_queue_at(&m, 0, establo, 744) == 0 &&
		ee_sk_queue_at(&m, 1, suyo, 742) != 0 && ee_sk_queue_at(&m, 1, suyo, 22) == 0,
		"cruzados: en el cuartel y en el establo");
	pasa(&m, 45.0f);
	comprueba(cuantos(&m, 0, 742) == 2 && cuantos(&m, 0, 744) == 1 && cuantos(&m, 1, 22) == 1,
		"cruzados: y salen");
	/* pelean como los demas, y no predican si no se les dice */
	m.entities[x].hp = m.entities[x].max_hp = 50000.0f;
	m.entities[x].x = 50.0f;
	m.entities[x].y = 20.0f;
	m.entities[x].poder = 100.0f;
	v = nuevo(&m, 137, 1, 52.0f, 20.0f);
	m.entities[v].hp = m.entities[v].max_hp = 50000.0f;
	vida = m.entities[v].hp;
	pasa(&m, 15.0f);
	comprueba(m.entities[v].hp < vida && m.entities[v].team == 1 && m.entities[x].poder > 99.0f,
		"cruzados: solos, pelean");
	(void)ee_sk_order_attack(&m, 0, &x, 1, v);
	comprueba(m.entities[x].state == EE_SK_ATTACK, "cruzados: y si se les manda atacar, atacan");
	m.entities[v].alive = 0;
	v = nuevo(&m, 137, 1, 60.0f, 20.0f);
	m.entities[v].hp = m.entities[v].max_hp = 50000.0f;
	comprueba(ee_sk_order_convert(&m, 0, &x, 1, v) == 1, "cruzados: van a convertirlo");
	pasa(&m, 2.0f);
	vuelve(d, &m);
	k = hasta_convertir(&m, v, 400);
	anota((float)k);
	comprueba(k > 90 && k < 200 && m.entities[x].poder < 20.0f && m.entities[x].state != EE_SK_CONVERT,
		"cruzados: a la caballeria, en 12 segundos, y se les gasta el poder");
	w = nuevo(&m, SACERDOTE, 1, 60.0f, 24.0f);
	comprueba(ee_sk_convert_state(&m, x, w) == EE_CONV_FALTA_IMPRENTA && ee_sk_convert_state(&m, x, suyo) ==
		EE_CONV_FALTA_MISION, "cruzados: ni religiosos ni edificios");
	ee_sk_free(&m);

	/* empezando mas tarde, ya con las espadas largas */
	nueva(d, &m, 5, &c, NULL);
	comprueba(ee_sk_available(&m, 0, 743) && ee_sk_available(&m, 0, 745) && !ee_sk_available(&m, 0, 23) &&
		!ee_sk_available(&m, 0, 742) && ee_sk_current(&m, 0, 21) == 743 && ee_sk_current(&m, 0, 137) == 745 &&
		ee_sk_available(&m, 1, 23) && ee_sk_current(&m, 1, 21) == 23 && ee_sk_current(&m, 1, 137) == 139 &&
		ee_sk_family(&m, 743) == ee_sk_family(&m, 23), "cruzados: en la VI, los de la VI");
	ee_sk_reset(&m);
	comprueba(ee_sk_available(&m, 0, 743) && ee_sk_current(&m, 0, 21) == 743, "cruzados: y en la siguiente partida");
	vuelve(d, &m);
	ee_sk_free(&m);

	/* robados a media partida: los que ya tiene tambien */
	nueva(d, &m, 5, &a, &c);
	x = nuevo(&m, 23, 0, 40.0f, 20.0f);
	w = nuevo(&m, SACERDOTE, 0, 50.0f, 40.0f);
	m.entities[w].poder = 100.0f;
	v = ee_sk_spawn_object(&m, EE_SK_SETTLEMENT_ID, 1, 54.0f, 40.0f, 1);
	comprueba(ee_sk_current(&m, 0, 21) == 23 && ee_sk_order_convert(&m, 0, &w, 1, v) == 1 &&
		hasta_convertir(&m, v, 600) < 600, "cruzados: les roban un centro");
	for (i = 0, k = 0; i < (int)m.n_research_offers; i++)
		k += ee_sk_research_open(&m, 0, m.research_offers[i]) && m.research_offers[i] == 6087;
	comprueba(m.entities[x].type_id == 743 && ee_sk_available(&m, 0, 743) && !ee_sk_available(&m, 0, 23) && !k,
		"cruzados: y el poder: los que habia ya lo son");
	vuelve(d, &m);
	ee_sk_free(&m);
}

/* Ocultacion: lo que rodea al Capitolio deja de verse, y no se le puede dar. */
static void poder_ocultacion(const datos *d)
{
	static const uint32_t fila[][2] = { { 120, 0x41000000u }, { 140, 45000 }, { 220, 75 }, { 224, 81 },
		{ 0, 0 } };
	ee_civ c = con_poder(d, EE_CIV_PODER_OCULTACION);
	ee_sk_match m;
	int cap, otra, lejana, torre, fuera, dentro, amigo, k;
	float vida, x = 40.0f, y = 50.0f;

	comprueba_fila(d, 31, fila, "ocultacion: los numeros son los de la fila 31");
	nueva(d, &m, 5, &c, NULL);
	ee_sk_set_fog(&m, EE_SK_MAPA_POR_EXPLORAR);
	cap = nuevo(&m, EE_SK_CAPITAL_ID, 0, x, y);
	comprueba(ee_sk_cloak_state(&m, 0, cap) == EE_SK_TAPA_SIN_PODER &&
		ee_sk_cloak_state(&m, 1, m.capital[1]) == EE_SK_TAPA_NO, "ocultacion: solo con el poder");
	pasa(&m, 20.0f);
	comprueba(m.entities[cap].poder > 59.0f && m.entities[cap].poder < 61.0f,
		"ocultacion: tres por segundo");
	pasa(&m, 20.0f);
	comprueba(casi(m.entities[cap].poder, 100.0f) && casi(m.entities[m.capital[1]].poder, 0.0f) &&
		ee_sk_cloak_state(&m, 0, cap) == EE_SK_TAPA_OK, "ocultacion: hasta cien");
	/* otro cuya zona toca la suya, y otro lejos */
	otra = nuevo(&m, EE_SK_CAPITAL_ID, 0, x, y - 12.0f);
	lejana = m.capital[0];
	m.entities[otra].poder = 80.0f;
	torre = nuevo(&m, EE_SK_TOWER_ID, 0, x + 4.0f, y);
	dentro = nuevo(&m, 23, 0, x + 4.0f, y + 2.0f);
	fuera = nuevo(&m, 23, 0, x, y + 9.0f);
	amigo = nuevo(&m, 23, 1, x + 5.5f, y + 1.0f); /* un enemigo, al lado */
	for (k = 0; k < 2; k++)
		m.entities[k ? fuera : dentro].hp = m.entities[k ? fuera : dentro].max_hp = 50000.0f;
	m.entities[torre].hp = m.entities[torre].max_hp = m.entities[amigo].hp = m.entities[amigo].max_hp =
		50000.0f;
	pasa(&m, 3.0f);
	comprueba(ee_sk_can_see(&m, 1, &m.entities[torre]) && ee_sk_can_see(&m, 1, &m.entities[dentro]),
		"ocultacion: antes se ven");
	comprueba(ee_sk_order_cloak(&m, 0, cap) == EE_SK_TAPA_OK && m.entities[cap].poder < 26.0f &&
		m.entities[otra].tapa > 0.0f && m.entities[otra].poder < 15.0f && !(m.entities[lejana].tapa > 0.0f),
		"ocultacion: 75 de poder, y tambien el que comparte zona");
	comprueba(ee_sk_order_cloak(&m, 0, cap) == EE_SK_TAPA_YA, "ocultacion: ya esta puesta");
	ee_sk_order_attack(&m, 1, &amigo, 1, torre);
	ee_sk_update(&m, 0.1f);
	comprueba(!ee_sk_can_see(&m, 1, &m.entities[torre]) && !ee_sk_can_see(&m, 1, &m.entities[dentro]) &&
		!ee_sk_can_see(&m, 1, &m.entities[cap]) && ee_sk_can_see(&m, 0, &m.entities[torre]) &&
		!m.entities[amigo].tapado, "ocultacion: ni la torre, ni el soldado, ni el Capitolio");
	comprueba(!ee_sk_remembers(&m, 1, &m.entities[torre]) &&
		!ee_sk_can_hit(&m, &m.entities[amigo], &m.entities[torre]), "ocultacion: ni se les puede dar");
	comprueba(!m.entities[fuera].tapado, "ocultacion: a mas de diez celdas, no");
	vida = m.entities[amigo].hp;
	k = (int)m.entities[torre].hp + (int)m.entities[dentro].hp;
	vuelve(d, &m);
	pasa(&m, 6.0f);
	comprueba(m.entities[amigo].hp < vida && (int)m.entities[torre].hp + (int)m.entities[dentro].hp == k,
		"ocultacion: pelean y no reciben");
	comprueba(!ee_sk_can_see(&m, 1, &m.entities[dentro]), "ocultacion: atacar no los delata");
	ee_sk_view_begin(&m, 1);
	comprueba(!m.entities[torre].alive && !m.entities[dentro].alive, "ocultacion: ni se dibujan");
	ee_sk_view_end(&m);
	comprueba(m.entities[cap].poder < 26.0f, "ocultacion: mientras dura no reune poder");
	m.entities[amigo].x = m.entities[amigo].goal_x = x + 5.5f;
	m.entities[amigo].y = m.entities[amigo].goal_y = y + 1.0f;
	pasa(&m, 38.0f);
	comprueba(m.entities[cap].tapa > 0.0f && m.entities[torre].tapado, "ocultacion: casi 45 s");
	pasa(&m, 2.0f);
	comprueba(!(m.entities[cap].tapa > 0.0f) && !m.entities[torre].tapado, "ocultacion: a los 45 s se acaba");
	/* el ciberninja la quita, y los aliados tambien se tapan */
	m.entities[cap].poder = 100.0f;
	comprueba(ee_sk_order_cloak(&m, 0, cap) == EE_SK_TAPA_OK, "ocultacion: otra vez");
	ee_sk_update(&m, 0.1f);
	m.entities[cap].apagado = 10.0f;
	ee_sk_update(&m, 0.1f);
	comprueba(!m.entities[dentro].tapado && ee_sk_cloak_state(&m, 0, cap) == EE_SK_TAPA_NO,
		"ocultacion: parado no tapa");
	m.entities[cap].apagado = 0.0f;
	m.entities[cap].poder = 100.0f;
	comprueba(ee_sk_order_cloak(&m, 0, cap) == EE_SK_TAPA_OK && !m.entities[amigo].tapado,
		"ocultacion: y otra");
	ee_alianzas_pon(&m.alianzas, 0, 1, EE_REL_ALIADO);
	ee_sk_relaciones(&m);
	ee_sk_update(&m, 0.1f);
	comprueba(m.entities[amigo].tapado && ee_sk_can_see(&m, 1, &m.entities[torre]) &&
		ee_sk_can_see(&m, 0, &m.entities[amigo]), "ocultacion: tapa a los aliados, y entre ellos se ven");
	anota(m.entities[amigo].hp);
	anota(m.entities[cap].poder);
	ee_sk_free(&m);
}

/* Lo que la IA cambia en su mercado en veinte segundos, sin nadie que recolecte. */
static void ia_cambia(const datos *d, const float *hay, int con_mercado, float *queda)
{
	ee_civ c = con_poder(d, EE_CIV_PODER_MERCADO);
	ee_sk_match m;

	nueva(d, &m, 9, NULL, &c);
	if (con_mercado)
		(void)nuevo(&m, EE_SK_MERCADO_ID, 1, 75.0f, 75.0f);
	m.ia_parada = 0;
	memcpy(m.stock[1], hay, sizeof m.stock[1]);
	pasa(&m, 20.0f);
	memcpy(queda, m.stock[1], sizeof m.stock[1]);
	anota(queda[EE_RESOURCE_GOLD]);
	ee_sk_free(&m);
}

static void ia_mercado(const datos *d)
{
	float hay[7] = { 0 }, con[7], sin[7];
	ee_civ c = con_poder(d, EE_CIV_PODER_MERCADO);
	ee_sk_match m;
	int i;

	hay[EE_RESOURCE_WOOD] = 9000.0f;
	ia_cambia(d, hay, 1, con);
	ia_cambia(d, hay, 0, sin);
	comprueba(con[EE_RESOURCE_WOOD] < sin[EE_RESOURCE_WOOD] - 300.0f &&
		con[EE_RESOURCE_GOLD] + con[EE_RESOURCE_FOOD] + con[EE_RESOURCE_IRON] + con[EE_RESOURCE_STONE] >
		sin[EE_RESOURCE_GOLD] + sin[EE_RESOURCE_FOOD] + sin[EE_RESOURCE_IRON] + sin[EE_RESOURCE_STONE] + 100.0f,
		"ia: vende la madera que le sobra");
	hay[EE_RESOURCE_WOOD] = 0.0f;
	hay[EE_RESOURCE_GOLD] = 9000.0f;
	ia_cambia(d, hay, 1, con);
	ia_cambia(d, hay, 0, sin);
	comprueba(con[EE_RESOURCE_GOLD] < sin[EE_RESOURCE_GOLD] - 300.0f, "ia: compra lo que le falta");
	/* y lo levanta */
	nueva(d, &m, 9, NULL, &c);
	for (i = 0; i < 24; i++)
		(void)nuevo(&m, i < 12 ? EE_SK_CITIZEN_ID : PARTISANO, 1, 70.0f + (float)(i % 12), i < 12 ? 70.0f : 74.0f);
	m.ia_parada = 0;
	for (i = 0; i < 40 && ee_sk_market(&m, 1) < 0; i++) {
		llena(&m, 1, 20000.0f);
		pasa(&m, 5.0f);
	}
	comprueba(ee_sk_market(&m, 1) >= 0, "ia: levanta el mercado");
	ee_sk_free(&m);
}

/* Una base con un misil y unos edificios enemigos a los que tirar; `que` cambia una cosa.
 * Devuelve cuantos han salido en dos segundos y medio. */
enum { IA_NADA = 0, IA_SUYO, IA_SUYO_VA, IA_ALIADO, IA_PAZ, IA_PAZ_VISTA, IA_PAZ_JUNTO, IA_BATERIA, IA_NO_CONOCE,
	IA_PARADA };

static int ia_dispara(const datos *d, int que, int *encargados)
{
	ee_civ c = con_poder(d, EE_CIV_PODER_MISILES);
	ee_sk_match m;
	int base, i, k;

	ee_sk_init(&m, d->eco, LADO, LADO, 1000.0f);
	(void)ee_sk_set_players(&m, 3, NULL, 0);
	(void)ee_sk_set_stealth(&m, d->archivo);
	ee_sk_set_techtree(&m, &d->arbol);
	(void)ee_sk_set_civs(&m, d->db);
	(void)ee_sk_set_civ(&m, 1, &c);
	m.epoch[0] = m.epoch[1] = m.epoch[2] = 12;
	ee_sk_reset(&m);
	m.ia_parada = 1;
	m.capital[0] = nuevo(&m, EE_SK_CAPITAL_ID, 0, 15.0f, 15.0f);
	m.capital[1] = nuevo(&m, EE_SK_CAPITAL_ID, 1, 80.0f, 80.0f);
	m.capital[2] = nuevo(&m, EE_SK_CAPITAL_ID, 2, 15.0f, 85.0f);
	base = nuevo(&m, EE_SK_BASE_MISILES_ID, 1, 72.0f, 72.0f);
	m.entities[base].misiles = 1;
	for (i = 0; i < 3; i++)
		(void)nuevo(&m, EE_SK_BARRACKS_ID, 0, 46.0f + 2.0f * (float)i, 40.0f);
	if (que == IA_BATERIA)
		(void)nuevo(&m, 741, 0, 49.0f, 43.0f);
	for (i = 0; i < 3; i++)
		for (k = i + 1; k < 3; k++)
			ee_alianzas_pon(&m.alianzas, i, k, EE_REL_ENEMIGO);
	if (que == IA_ALIADO || (que >= IA_PAZ && que <= IA_PAZ_JUNTO)) {
		ee_alianzas_pon(&m.alianzas, 1, 2, que == IA_ALIADO ? EE_REL_ALIADO : EE_REL_NEUTRAL);
		if (que == IA_ALIADO || que == IA_PAZ_JUNTO)
			(void)nuevo(&m, EE_SK_HOUSE_ID, 2, 48.0f, 42.0f);
	}
	ee_sk_relaciones(&m);
	ee_sk_set_fog(&m, que == IA_PAZ_VISTA || que == IA_PAZ_JUNTO ? EE_SK_MAPA_VISIBLE :
		EE_SK_MAPA_POR_EXPLORAR);
	/* un explorador que lo ha visto, y se ha ido o no */
	if (que != IA_NO_CONOCE) {
		k = nuevo(&m, EE_SK_CITIZEN_ID, 1, 46.75f, 42.5f);
		i = nuevo(&m, EE_SK_TOWER_ID, 1, 52.5f, 42.0f); /* que ve mas, y luego cae */
		m.entities[k].hp = m.entities[k].max_hp = 1.0e6f;
		pasa(&m, 3.0f);
		m.entities[i].alive = 0;
		if (que == IA_SUYO_VA)
			m.entities[k].y = m.entities[k].goal_y = 52.0f;
		else if (que != IA_SUYO)
			m.entities[k].x = m.entities[k].goal_x = 78.0f;
		if (que == IA_BATERIA)
			for (i = 0; i < 4; i++) /* que la ven */
				(void)nuevo(&m, EE_SK_TOWER_ID, 1, i % 2 ? 46.0f : 50.0f, i / 2 ? 45.0f : 35.0f);
		pasa(&m, 3.0f);
		if (que == IA_SUYO_VA)
			ee_sk_order_move(&m, 1, &k, 1, 47.0f, 42.5f);
	}
	m.time = 5000.0f;
	m.ia_parada = que == IA_PARADA;
	llena(&m, 1, 20000.0f);
	for (i = 0, k = 0; i < 25; i++) {
		size_t antes = m.misiles.n;

		ee_sk_update(&m, 0.1f);
		k += m.misiles.n > antes;
	}
	if (encargados)
		*encargados = m.entities[base].misiles + (ee_sk_queue_of(&m, base) ? ee_sk_queue_of(&m, base)->n : 0);
	ee_sk_free(&m);
	return k;
}

static void ia_misiles(const datos *d)
{
	int quedan = 0;

	comprueba(ia_dispara(d, IA_NADA, &quedan) == 1 && quedan >= 1, "ia: lanza el misil y encarga otro");
	comprueba(!ia_dispara(d, IA_PARADA, NULL), "ia: parada, no");
	comprueba(!ia_dispara(d, IA_SUYO, NULL), "ia: no donde esta uno suyo");
	comprueba(!ia_dispara(d, IA_SUYO_VA, NULL), "ia: ni a donde va");
	comprueba(!ia_dispara(d, IA_ALIADO, NULL), "ia: ni junto a un aliado");
	comprueba(!ia_dispara(d, IA_PAZ_JUNTO, NULL), "ia: ni junto a quien esta en paz");
	comprueba(!ia_dispara(d, IA_PAZ, NULL), "ia: si hay alguien en paz, no a ciegas");
	comprueba(ia_dispara(d, IA_PAZ_VISTA, NULL) == 1, "ia: y si ve el sitio, si");
	comprueba(!ia_dispara(d, IA_BATERIA, NULL), "ia: ni donde sabe que lo derribaran");
	comprueba(!ia_dispara(d, IA_NO_CONOCE, NULL), "ia: ni a lo que no conoce");
}

/* Dos rivales, cada uno con una de las del juego, juegan solos un rato. */
static void partida_sola(const datos *d, const char *una, const char *otra)
{
	ee_sk_match m;
	size_t i;

	nueva(d, &m, 5, ee_civ_buscar(d->db, una), ee_civ_buscar(d->db, otra));
	m.ia_parada = 0;
	m.ia[0].automatico = 1;
	for (i = 0; i < 6; i++) {
		(void)nuevo(&m, EE_SK_CITIZEN_ID, 0, 20.0f + (float)i, 78.0f);
		(void)nuevo(&m, EE_SK_CITIZEN_ID, 1, 75.0f + (float)i, 78.0f);
	}
	llena(&m, 0, 3000.0f);
	llena(&m, 1, 3000.0f);
	pasa(&m, 240.0f);
	comprueba(ee_sk_population(&m, 0) + ee_sk_population(&m, 1) > 20 || m.result, "los rivales juegan");
	for (i = 0; i < m.n_entities; i++) {
		anota(m.entities[i].x);
		anota(m.entities[i].hp);
	}
	printf("  %s (%d) contra %s (%d)\n", una, ee_sk_population(&m, 0), otra, ee_sk_population(&m, 1));
	ee_sk_free(&m);
}

static int partida(ee_ssa *archivo, const ee_civ_db *db, const ee_economy_db *eco)
{
	datos d;

	d.db = db;
	d.eco = eco;
	d.archivo = archivo;
	if (ee_techtree_load(archivo, &d.arbol) != 0 ||
		ee_religion_load(archivo, eco, &d.arbol, &d.rel) != 0)
		ee_fatal("faltan el arbol o la religion");
	partida_numeros(&d);
	partida_combate(&d);
	if (db->n_poderes) {
		partida_poderes(&d);
		poder_mineria(&d);
		poder_mercado(&d);
		poder_inmediata(&d);
		poder_bundeswehr(&d);
		poder_fanatismo(&d);
		poder_flechas(&d);
		poder_sas(&d);
		sas_nada(&d);
		poder_ninja(&d);
		poder_misiles(&d);
		poder_paracaidistas(&d);
		poder_adaptacion(&d);
		poder_torre(&d);
		poder_cruzados(&d);
		poder_ocultacion(&d);
		ia_mercado(&d);
		ia_misiles(&d);
	}
	partida_sola(&d, "Assyrian Empire", "Byzantine Rome");
	partida_sola(&d, "Ottoman Empire", "Kingdom of Italy");
	if (db->n_poderes)
		{
			partida_sola(&d, "Franks", "Babylon");
			partida_sola(&d, "Rebel Forces", "Novaya Russia");
		}
	printf("%d comprobaciones en la partida, %d fallos; huella %016llx\n", comprobaciones, fallos,
		(unsigned long long)huella);
	ee_religion_free(&d.rel);
	ee_techtree_free(&d.arbol);
	return fallos != 0;
}

int main(int argc, char **argv)
{
	static ee_civ_db db;
	static ee_economy_db eco;
	ee_ssa archivo;
	const ee_civ *c;
	int rc = 0;
	size_t i;

	if (argc < 2 || argc > 4) {
		fprintf(stderr, "uso: %s data.ssa [NOMBRE [ID] | --prueba [CARPETA] | --partida]\n", argv[0]);
		return 2;
	}
	if (ee_ssa_open(&archivo, argv[1]) != 0)
		ee_fatal("no se pudo abrir '%s'", argv[1]);
	if (ee_civ_load(&archivo, &db) != 0 || ee_economy_load(&archivo, &eco) != 0)
		ee_fatal("civilizaciones u objetos no reconocidos en '%s'", argv[1]);
	if (argc == 2) {
		for (i = 0; i < db.n_civs; i++)
			printf("%-20s %2u bonos, coste %3d, en total %3d, poder %s\n", db.civs[i].nombre,
				db.civs[i].n_bonos, ciento(db.civs[i].coste), ee_civ_gastado(&db, &db.civs[i]),
				db.civs[i].n_poderes ? db.civs[i].poder[0]->nombre : "-");
	} else if (!strcmp(argv[2], "--prueba")) {
		rc = prueba(&archivo, argv[1], &db, &eco, argc == 4 ? argv[3] : NULL);
	} else if (!strcmp(argv[2], "--partida")) {
		rc = partida(&archivo, &db, &eco);
	} else if (!(c = ee_civ_buscar(&db, argv[2]))) {
		ee_fatal("no hay civilizacion '%s'", argv[2]);
	} else if (argc == 3) {
		detalle(&db, c);
	} else {
		ee_civ_suma s;

		ee_civ_suma_objeto(&db, c, &eco, (uint32_t)strtoul(argv[3], NULL, 10), &s);
		imprime_suma(&s);
	}
	ee_ssa_close(&archivo);
	ee_civ_free(&db);
	ee_economy_free(&eco);
	return rc;
}
