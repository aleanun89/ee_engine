/* SPDX-License-Identifier: GPL-3.0-only */
/* Visor y constructor de civilizaciones; ver ee-play-civs.h. Los costes, el encarecimiento y
 * el presupuesto son de ee/civ.h. */
#include "ee-play-civs.h"
#include "ee-play-hud.h"
#include "ee-play-sonido.h"

#include "ee/ee.h"
#include "ee/textos.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CUANTOS(t) ((int)(sizeof (t) / sizeof *(t)))
#define NOMBRE_ESCRITO 40 /* letras que deja escribir */
#define FILAS_DETALLE (EE_CIV_BONOS_MAX + EE_CIV_CATEGORIAS_MAX + 16 * EE_CIV_PODERES_MAX)
#define TEXTO_ATRIBUTO 29716u /* + columna */
#define TEXTO_PODER 32912u    /* + numero del poder */

/* Una fila de la lista de civilizaciones. */
enum { FILA_TITULO = 0, FILA_JUEGO, FILA_PROPIA };
typedef struct {
	int tipo, i;
	char texto[EE_CIV_NOMBRE_MAX + 1];
} fila_civ;

/* Una fila del detalle. */
enum { DETALLE_CATEGORIA = 0, DETALLE_MEJORA, DETALLE_TEXTO };
typedef struct {
	int tipo;
	char texto[112], parte[12], puntos[24];
} fila_detalle;

typedef struct {
	ee_civ_db db;
	ee_textos textos;
	const char *nombre;
	int origen;    /* cual es de los del menu */
	int en_ingles; /* sus textos se cambian por los de aqui */
} juego_civs;

static struct {
	juego_civs juegos[MENU_JUEGOS];
	int n_juegos, juego;
	char carpeta[EE_CIV_RUTA];
	ee_civ_propia *propias;
	size_t n_propias;
	fila_civ *filas;
	int n_filas;
	int pantalla, dialogo, foco;
	int elegida[CIVS_LISTAS], primera[CIVS_LISTAS];
	int apretado, arrastra; /* control apretado y lista cuya barra se arrastra */
	int raton_x, raton_y;
	/* lo que se modifica, como estaba y su fichero ("" si es nueva) */
	ee_civ borrador, original;
	char fichero[EE_CIV_FICHERO];
	int propuesto; /* 1: la primera letra sustituye al nombre */
	char error[160];
} est;

/* ---------------------------------------------------------------- textos */

/* La copia del juego puede estar en ingles y el motor habla espanol. Las traducciones son
 * propias. Con un Language.dll en otro idioma se usan sus textos. */
static const struct {
	uint32_t id;
	const char *texto;
} traduccion[] = {
	{ 5850, "Naves espaciales" }, { 5851, "Cazas espaciales" },
	{ 29717, "Ataque" }, { 29718, "Vida" }, { 29719, "Cadencia de tiro" }, { 29720, "Armadura" },
	{ 29721, "Alcance" }, { 29722, "Velocidad" }, { 29723, "Tiempo de vuelo" },
	{ 29724, "Da\xf1o de \xe1rea" }, { 29725, "Caza y forraje" }, { 29726, "Madera" },
	{ 29727, "Oro" }, { 29728, "Granjas" }, { 29729, "Piedra" }, { 29730, "Hierro" },
	{ 29731, "Menos tiempo de creaci\xf3n" }, { 29732, "Resistencia a la conversi\xf3n" },
	{ 29733, "Pesca" }, { 29736, "Combate en monta\xf1" "a" },
	{ 29737, "L\xedmite de poblaci\xf3n" }, { 29739, "Menos coste" },
	{ 31500, "Civilizaci\xf3n: general" }, { 31501, "Arqueros a pie" }, { 31502, "Aviones: cazas" },
	{ 31503, "Edificios, muros y torres" }, { 31504, "Ciudadanos y pesqueros" },
	{ 31505, "Caballer\xed" "a: espada" }, { 31507, "Aviones: bombarderos" },
	{ 31508, "Helic\xf3pteros" }, { 31509, "Infanter\xed" "a: a distancia" },
	{ 31510, "Infanter\xed" "a: espada" }, { 31511, "Robots de combate" },
	{ 31512, "Caballer\xed" "a: a distancia" }, { 31513, "Sacerdotes" }, { 31514, "Profetas" },
	{ 31515, "Acorazados y portaaviones" }, { 31516, "Asedio y antia\xe9reos" },
	{ 31517, "Fragatas y cruceros" }, { 31518, "Tanques" }, { 31519, "Robots especiales" },
	{ 31520, "Galeras y submarinos" }, { 31521, "Infanter\xed" "a: lanza" },
	{ 31522, "Caballer\xed" "a: lanza" }, { 31523, "Ca\xf1ones y antitanques" },
	{ 31524, "Civilizaci\xf3n: econom\xed" "a" },
	{ 31750, "Jap\xf3n" }, { 31751, "Corea" },
	{ 31816, "Prehistoria a Alta Edad Media" }, { 31817, "Edad Media a Industrial" },
	{ 31818, "At\xf3mica a Nano" },
	{ 31820, "Babilonia" }, { 31821, "Imperio asirio" }, { 31822, "Austria" },
	{ 31823, "Roma bizantina" }, { 31824, "Cartago" }, { 31825, "China" },
	{ 31826, "Antigua Grecia" }, { 31827, "Inglaterra" }, { 31828, "Francia" },
	{ 31829, "Francos" }, { 31830, "Alemania" }, { 31831, "Gran Breta\xf1" "a" },
	{ 31832, "Italia" }, { 31833, "Reino de Israel" }, { 31834, "Reino de Italia" },
	{ 31835, "Novaya Russia" }, { 31836, "Imperio otomano" }, { 31837, "Fuerzas rebeldes" },
	{ 31838, "Rusia" }, { 31839, "Espa\xf1" "a" }, { 31840, "Estados Unidos" },
	{ 32950, "Los arqueros lanzan flechas ardientes que incendian edificios." },
	{ 32951, "Al matar ciudadanos enemigos aparecen ciudadanos en tu capitolio." },
	{ 32952, "Los ciudadanos construyen una torre que convierte unidades enemigas." },
	{ 32953, "La caballer\xed" "a y los espadachines convierten unidades enemigas." },
	{ 32954, "La infanter\xed" "a puede volverse fan\xe1tica y hacer m\xe1s da\xf1o." },
	{ 32955, "Los sacerdotes son invisibles." },
	{ 32956, "Los capitolios y centros urbanos ven m\xe1s lejos." },
	{ 32957, "Se recupera parte del coste al perder unidades o edificios." },
	{ 32958, "El hierro y el oro valen uno por otro." },
	{ 32959, "Caben m\xe1s ciudadanos en cada recurso." },
	{ 32960, "Ciudadanos, infanter\xed" "a y arqueros a pie cruzan bosques y riscos." },
	{ 32961, "Las unidades se vuelven invisibles tras un rato quietas." },
	{ 32962, "Los ciudadanos se convierten en militares pagando un precio." },
	{ 32963, "El cuartel entrena comandos SAS, que ponen bombas." },
	{ 32964, "El aeropuerto tiene un avi\xf3n que suelta tropas en cualquier sitio." },
	{ 32965, "Los ciudadanos construyen un mercado para cambiar recursos." },
	{ 32966, "El cuartel entrena ciberninjas, que inutilizan edificios." },
	{ 32967, "Los ciudadanos construyen una base de misiles nucleares." },
	{ 32968, "El capitolio oculta un rato lo que tiene cerca." },
	{ 32969, "Los sacerdotes convierten centros urbanos y roban sus avances." },
	{ 32970, "Se construyen centros urbanos en vez de asentamientos." },
	{ 32971, "Las unidades montadas ven m\xe1s lejos." },
	{ 32972, "Las unidades se crean al momento pagando m\xe1s." }
};

/* Nombres de los poderes, que en los datos vienen en ingles: del 38 en adelante. */
static const char *const nombre_poder[] = {
	"Flechas ardientes", "Esclavitud", "Torre de sacerdotes", "Cruzados", "Fanatismo",
	"Emisarios", "Exploraci\xf3n", "Seguro", "Metalurgia", "Miner\xed" "a avanzada",
	"Campo a trav\xe9s", "Camuflaje", "Bundeswehr", "Comandos SAS", "Paracaidistas", "Mercado",
	"Ciberninja", "Base de misiles", "Ocultaci\xf3n", "Adaptaci\xf3n", "Expansionismo",
	"Conquistadores", "Fabricaci\xf3n inmediata"
};
#define PRIMER_PODER 38u
#define POR_HACER "A\xfan no funciona en la partida."

static const juego_civs *actual(void)
{
	return &est.juegos[est.juego];
}

/* El texto del juego, traducido si esta en ingles, o `respaldo`. */
static void texto_de(uint32_t id, const char *respaldo, char *destino, size_t n)
{
	const juego_civs *j = actual();
	int i;

	if (j->en_ingles) {
		/* la ultima franja cambia de la base a la expansion */
		if (id == 31819) {
			snprintf(destino, n, j->db.n_poderes ? "Digital a Espacial" : "Digital a Nano");
			return;
		}
		for (i = 0; i < CUANTOS(traduccion); i++)
			if (traduccion[i].id == id) {
				snprintf(destino, n, "%s", traduccion[i].texto);
				return;
			}
	}
	if (!id || !ee_textos_da(&j->textos, id, destino, n))
		snprintf(destino, n, "%s", respaldo);
}

static void texto_categoria(int i, char *destino, size_t n)
{
	const ee_civ_categoria *c = &actual()->db.categorias[i];

	texto_de(c->texto, c->nombre, destino, n);
}

static void texto_atributo(unsigned a, char *destino, size_t n)
{
	texto_de(TEXTO_ATRIBUTO + a, ee_civ_atributo_nombre(a), destino, n);
}

static void texto_poder(const ee_civ_poder *p, char *destino, size_t n)
{
	uint32_t k = p->numero - PRIMER_PODER;

	snprintf(destino, n, "%.*s", (int)n - 1, actual()->en_ingles && k < (uint32_t)CUANTOS(nombre_poder) ?
		nombre_poder[k] : p->nombre);
}

static void texto_civ(const ee_civ *c, char *destino, size_t n)
{
	texto_de(c->texto_nombre, c->nombre, destino, n);
}

static void texto_puntos(int puntos, char *destino, size_t n)
{
	snprintf(destino, n, puntos == 1 ? "%d punto" : "%d puntos", puntos);
}

/* ---------------------------------------------------------------- estado */

static const fila_civ *fila_elegida(void)
{
	int i = est.elegida[CIVS_CIVS];

	return i >= 0 && i < est.n_filas ? &est.filas[i] : NULL;
}

/* La civilizacion elegida en el visor, o NULL si no se puede leer. */
static const ee_civ *civ_elegida(void)
{
	const fila_civ *f = fila_elegida();

	if (!f || f->tipo == FILA_TITULO)
		return NULL;
	if (f->tipo == FILA_JUEGO)
		return &actual()->db.civs[f->i];
	return est.propias[f->i].vale ? &est.propias[f->i].civ : NULL;
}

static void anade_fila(int tipo, int i, const char *texto)
{
	fila_civ *f = &est.filas[est.n_filas++];

	f->tipo = tipo;
	f->i = i;
	snprintf(f->texto, sizeof f->texto, "%s", texto);
}

/* Lee las propias con los datos del juego elegido y rehace la lista: primero ellas y despues
 * las del juego, por franjas de epocas. Deja elegida la propia de `fichero` si esta. */
static void rehace_lista(const char *fichero)
{
	const ee_civ_db *db = &actual()->db;
	char texto[EE_CIV_NOMBRE_MAX + 1];
	uint32_t franja = 0;
	size_t i;
	int k, elegida = -1;

	free(est.propias);
	ee_civ_propias_lista(est.carpeta, db, &est.propias, &est.n_propias);
	free(est.filas);
	/* un titulo por cada una, como mucho */
	est.filas = (fila_civ *)ee_calloc(2 * (db->n_civs + est.n_propias) + 2, sizeof *est.filas);
	est.n_filas = 0;
	if (est.n_propias)
		anade_fila(FILA_TITULO, 0, "Tus civilizaciones");
	for (i = 0; i < est.n_propias; i++) {
		if (fichero && !strcmp(fichero, est.propias[i].fichero))
			elegida = est.n_filas;
		anade_fila(FILA_PROPIA, (int)i, est.propias[i].civ.nombre);
	}
	for (i = 0; i < db->n_civs; i++) {
		const ee_civ *c = &db->civs[i];

		if (!i || c->texto_epocas != franja) {
			franja = c->texto_epocas;
			texto_de(franja, "Del juego", texto, sizeof texto);
			anade_fila(FILA_TITULO, 0, texto);
		}
		texto_civ(c, texto, sizeof texto);
		anade_fila(FILA_JUEGO, (int)i, texto);
	}
	if (elegida < 0) {
		elegida = est.elegida[CIVS_CIVS];
		if (elegida >= est.n_filas)
			elegida = est.n_filas - 1;
		for (k = 0; k < est.n_filas && (elegida < 1 || est.filas[elegida].tipo == FILA_TITULO); k++)
			elegida = (elegida + 1) % est.n_filas;
	}
	est.elegida[CIVS_CIVS] = elegida;
	est.primera[CIVS_DETALLE] = 0;
}

void civs_cierra(void)
{
	int i;

	for (i = 0; i < est.n_juegos; i++) {
		ee_civ_free(&est.juegos[i].db);
		ee_textos_libera(&est.juegos[i].textos);
	}
	free(est.propias);
	free(est.filas);
	memset(&est, 0, sizeof est);
}

int civs_abre(const play_menu *mn)
{
	char texto[16];
	int i;

	civs_cierra();
	for (i = 0; i < mn->n_juegos; i++) {
		juego_civs *j = &est.juegos[est.n_juegos];
		ee_ssa archivo;
		int rc;

		if (ee_ssa_open(&archivo, mn->juegos[i].datos) != 0)
			continue;
		rc = ee_civ_load(&archivo, &j->db);
		ee_ssa_close(&archivo);
		if (rc != 0) {
			ee_warn("sin civilizaciones en '%s'", mn->juegos[i].datos);
			continue;
		}
		j->origen = i;
		j->nombre = mn->juegos[i].base ? "Juego base" : "Art of Conquest";
		j->en_ingles = ee_textos_del_juego(&j->textos, mn->juegos[i].datos) != 0 ||
			!ee_textos_da(&j->textos, TEXTO_ATRIBUTO + EE_CIV_ATAQUE, texto, sizeof texto) ||
			!strcmp(texto, "Attack");
		est.n_juegos++;
	}
	if (!est.n_juegos)
		return -1;
	est.juego = est.n_juegos - 1; /* la expansion, que lo tiene todo */
	(void)ee_civ_carpeta(mn->partidas, est.carpeta, sizeof est.carpeta);
	est.foco = CIVS_ID_CIVS;
	est.apretado = CIVS_ID_NINGUNO;
	est.arrastra = -1;
	est.raton_x = est.raton_y = -1;
	rehace_lista(NULL);
	return 0;
}

/* --------------------------------------------------------- constructor */

/* Categorias que se ofrecen: -1 es la de los poderes. */
static int categorias(int *lista)
{
	const ee_civ_db *db = &actual()->db;
	unsigned i, a;
	int n = 0;

	if (db->n_poderes)
		lista[n++] = -1;
	for (i = 0; i < db->n_categorias; i++)
		for (a = 1; a < EE_CIV_ATRIBUTOS; a++)
			if (ee_civ_precio(db, &est.borrador, i, a) >= 0) {
				lista[n++] = (int)i;
				break;
			}
	return n;
}

static int categoria_elegida(void)
{
	int lista[EE_CIV_CATEGORIAS_MAX + 1], n = categorias(lista), i = est.elegida[CIVS_CATEGORIAS];

	return i >= 0 && i < n ? lista[i] : lista[0];
}

/* Columna de la mejora que va en la fila `fila` de una categoria, o 0. */
static unsigned atributo_de(int categoria, int fila)
{
	unsigned a;

	for (a = 1; a < EE_CIV_ATRIBUTOS; a++)
		if (ee_civ_precio(&actual()->db, &est.borrador, (unsigned)categoria, a) >= 0 && fila-- == 0)
			return a;
	return 0;
}

static int n_mejoras(int categoria)
{
	int n = 0;

	if (categoria < 0)
		return (int)actual()->db.n_poderes;
	while (atributo_de(categoria, n))
		n++;
	return n;
}

static int quedan(void)
{
	return EE_CIV_PRESUPUESTO - ee_civ_gastado(&actual()->db, &est.borrador);
}

/* Lo que gasta en poderes. */
static int gastado_en_poderes(const ee_civ *c)
{
	unsigned k;
	int total = 0;

	for (k = 0; k < c->n_poderes; k++)
		total += ee_civ_puntos(c->poder[k]->coste);
	return total;
}

/* Lo que se tiene y lo que cuesta la fila `fila`: 1 si ya esta puesta, 0 si se puede poner y
 * -1 si no hay puntos o ya no caben mas poderes. */
static int estado_mejora(int categoria, int fila, int *puntos)
{
	const ee_civ_db *db = &actual()->db;
	const ee_civ *c = &est.borrador;

	if (categoria < 0) {
		const ee_civ_poder *p = &db->poderes[fila];

		*puntos = ee_civ_puntos(p->coste);
		if (ee_civ_su_poder(c, p->numero))
			return 1;
		return c->n_poderes == EE_CIV_PODERES_MAX || quedan() < *puntos ? -1 : 0;
	} else {
		unsigned a = atributo_de(categoria, fila);
		int i = ee_civ_tiene(c, (unsigned)categoria, a);

		*puntos = i >= 0 ? ee_civ_coste_bono(db, c, (unsigned)i) :
			ee_civ_precio(db, c, (unsigned)categoria, a);
		return i >= 0 ? 1 : quedan() < *puntos ? -1 : 0;
	}
}

static void avisa(const char *texto)
{
	snprintf(est.error, sizeof est.error, "%s", texto);
}

/* Con una copia que se pasa de puntos, se dice hasta que deja de pasarse. */
static void revisa_puntos(void)
{
	est.error[0] = '\0';
	if (quedan() < 0)
		snprintf(est.error, sizeof est.error,
			quedan() == -1 ? "Se pasa %d punto: quita algo para poder guardarla." :
			"Se pasa %d puntos: quita algo para poder guardarla.", -quedan());
}

/* Pone o quita la mejora de la fila elegida. */
static void cambia_mejora(void)
{
	const ee_civ_db *db = &actual()->db;
	int categoria = categoria_elegida(), fila = est.elegida[CIVS_MEJORAS], puntos;
	int estado, rc = EE_CIV_BIEN;
	char texto[96];

	if (fila < 0 || fila >= n_mejoras(categoria))
		return;
	sonido_clic();
	estado = estado_mejora(categoria, fila, &puntos);
	if (categoria < 0 && estado == 1)
		ee_civ_quita_poder(&est.borrador, db->poderes[fila].numero);
	else if (categoria < 0)
		rc = ee_civ_pon_poder(db, &est.borrador, (size_t)fila);
	else if (estado == 1)
		ee_civ_quita(&est.borrador, (unsigned)categoria, atributo_de(categoria, fila));
	else
		rc = ee_civ_pon(db, &est.borrador, (unsigned)categoria, atributo_de(categoria, fila));
	revisa_puntos();
	if (rc == EE_CIV_SIN_HUECO && quedan() >= 0)
		avisa("Solo se pueden tener dos poderes: quita uno antes.");
	if (rc == EE_CIV_SIN_PUNTOS && quedan() >= 0) {
		snprintf(texto, sizeof texto, quedan() == 1 ? "Cuesta %d y solo queda %d punto." :
			"Cuesta %d y solo quedan %d puntos.", puntos, quedan());
		avisa(texto);
	}
}

static void va_al_editor(const ee_civ *de, const char *nombre, const char *fichero)
{
	if (de)
		est.borrador = *de;
	else
		memset(&est.borrador, 0, sizeof est.borrador);
	est.borrador.texto_nombre = est.borrador.texto_epocas = 0;
	snprintf(est.borrador.nombre, sizeof est.borrador.nombre, "%s", nombre);
	snprintf(est.fichero, sizeof est.fichero, "%s", fichero);
	est.original = est.borrador;
	est.propuesto = !fichero[0];
	est.pantalla = CIVS_EDITOR;
	est.foco = fichero[0] ? CIVS_ID_CATEGORIAS : CIVS_ID_NOMBRE;
	est.elegida[CIVS_CATEGORIAS] = est.primera[CIVS_CATEGORIAS] = 0;
	est.elegida[CIVS_MEJORAS] = est.primera[CIVS_MEJORAS] = 0;
	revisa_puntos();
}

static void va_al_visor(int foco)
{
	est.pantalla = CIVS_VISOR;
	est.dialogo = CIVS_SIN_DIALOGO;
	est.foco = foco;
	est.error[0] = '\0';
}

static int cambiada(void)
{
	unsigned char a[EE_CIV_FICHERO_MAX], b[EE_CIV_FICHERO_MAX];
	size_t n = ee_civ_escribir(&actual()->db, &est.borrador, a, sizeof a);

	return n != ee_civ_escribir(&actual()->db, &est.original, b, sizeof b) || memcmp(a, b, n);
}

/* El nombre de una del juego no vale, ni como esta en los datos ni como se ve. */
static int nombre_del_juego(const char *nombre)
{
	int antes = est.juego, i, rc = 0;
	size_t k;

	for (i = 0; i < est.n_juegos; i++) {
		est.juego = i;
		rc |= ee_civ_buscar(&actual()->db, nombre) != NULL;
		for (k = 0; k < actual()->db.n_civs; k++) {
			ee_civ una[1];
			ee_civ_db sola;

			/* la misma comparacion, con el nombre que se ve */
			memset(&sola, 0, sizeof sola);
			una[0] = actual()->db.civs[k];
			texto_civ(&una[0], una[0].nombre, sizeof una[0].nombre);
			sola.civs = una;
			sola.n_civs = 1;
			rc |= ee_civ_buscar(&sola, nombre) != NULL;
		}
	}
	est.juego = antes;
	return rc;
}

static int se_puede_guardar(void)
{
	return est.carpeta[0] && quedan() >= 0 &&
		strspn(est.borrador.nombre, " ") < strlen(est.borrador.nombre);
}

static void guarda(void)
{
	ee_civ c = est.borrador;
	size_t n = strlen(c.nombre);
	char error[128];

	while (n && c.nombre[n - 1] == ' ')
		c.nombre[--n] = '\0';
	if (nombre_del_juego(c.nombre))
		snprintf(error, sizeof error, "ese nombre ya es de una del juego");
	else if (ee_civ_propias_guarda(est.carpeta, &actual()->db, &c, est.fichero, error,
		sizeof error) == 0) {
		rehace_lista(est.fichero);
		va_al_visor(CIVS_ID_CIVS);
		return;
	}
	snprintf(est.error, sizeof est.error, "No se ha guardado: %s.", error);
	est.foco = CIVS_ID_NOMBRE;
}

/* 1 si hay que volver al menu. */
static int activa(int id)
{
	const fila_civ *f = fila_elegida();
	const ee_civ *c = civ_elegida();
	char nombre[EE_CIV_NOMBRE_MAX + 16];

	sonido_clic();
	switch (id) {
	case CIVS_ID_VOLVER: return 1;
	case CIVS_ID_JUEGO:
		est.juego = (est.juego + 1) % est.n_juegos;
		rehace_lista(NULL);
		break;
	case CIVS_ID_NUEVA:
		va_al_editor(NULL, "", "");
		break;
	case CIVS_ID_COPIA:
		snprintf(nombre, sizeof nombre, "Copia de %.*s", NOMBRE_ESCRITO - 9, f->texto);
		va_al_editor(c, nombre, "");
		break;
	case CIVS_ID_CAMBIA:
		va_al_editor(c, c->nombre, est.propias[f->i].fichero);
		break;
	case CIVS_ID_BORRA:
		est.dialogo = CIVS_BORRAR;
		est.foco = CIVS_ID_NO;
		break;
	case CIVS_ID_CANCELA:
		if (cambiada()) {
			est.dialogo = CIVS_DESCARTAR;
			est.foco = CIVS_ID_NO;
		} else {
			va_al_visor(CIVS_ID_CIVS);
		}
		break;
	case CIVS_ID_NOMBRE:
		est.foco = CIVS_ID_CATEGORIAS;
		break;
	case CIVS_ID_GUARDA:
		guarda();
		break;
	case CIVS_ID_NO:
		est.foco = est.dialogo == CIVS_BORRAR ? CIVS_ID_BORRA : CIVS_ID_CATEGORIAS;
		est.dialogo = CIVS_SIN_DIALOGO;
		break;
	case CIVS_ID_SI:
		if (est.dialogo == CIVS_DESCARTAR) {
			va_al_visor(CIVS_ID_CIVS);
			break;
		}
		if (ee_civ_propias_borra(est.carpeta, est.propias[f->i].fichero) == 0) {
			rehace_lista(NULL);
			va_al_visor(CIVS_ID_CIVS);
		} else {
			va_al_visor(CIVS_ID_CIVS);
			avisa("No se ha podido borrar.");
		}
		break;
	default: break;
	}
	return 0;
}

/* --------------------------------------------------------------- detalle */

static void anade_detalle(fila_detalle *f, int *n, int tipo, const char *texto)
{
	if (*n == FILAS_DETALLE)
		return;
	memset(&f[*n], 0, sizeof *f);
	f[*n].tipo = tipo;
	snprintf(f[*n].texto, sizeof f[*n].texto, "%.*s", (int)sizeof f[*n].texto - 1, texto);
	(*n)++;
}

/* Parte un texto en filas de `ancho` pixeles, por los espacios. */
static void anade_parrafo(fila_detalle *f, int *n, const char *texto, int alto, int ancho)
{
	char linea[112];

	while (*texto) {
		size_t largo = 0, corte = 0;

		while (texto[largo] && largo + 1 < sizeof linea) {
			linea[largo] = texto[largo];
			largo++;
			linea[largo] = '\0';
			if (hud_ancho_texto(linea, alto, 0) > ancho)
				break;
			if (!texto[largo] || texto[largo] == ' ')
				corte = largo;
		}
		if (!corte)
			corte = largo;
		linea[corte] = '\0';
		anade_detalle(f, n, DETALLE_TEXTO, linea);
		texto += corte;
		while (*texto == ' ')
			texto++;
	}
}

/* Las filas del detalle: los poderes y las mejoras, agrupadas por categoria. */
static int filas_detalle(const ee_civ *c, fila_detalle *f, int alto, int ancho)
{
	const ee_civ_db *db = &actual()->db;
	char texto[160];
	unsigned i, k;
	int n = 0;

	if (!c)
		return 0;
	if (c->n_poderes) {
		anade_detalle(f, &n, DETALLE_CATEGORIA, c->n_poderes > 1 ? "Poderes" : "Poder");
		texto_puntos(gastado_en_poderes(c), f[n - 1].puntos, sizeof f->puntos);
	}
	for (k = 0; k < c->n_poderes; k++) {
		texto_poder(c->poder[k], texto, sizeof texto);
		anade_detalle(f, &n, DETALLE_MEJORA, texto);
		if (c->n_poderes > 1)
			snprintf(f[n - 1].puntos, sizeof f->puntos, "%d", ee_civ_puntos(c->poder[k]->coste));
		texto_de(TEXTO_PODER + c->poder[k]->numero, "", texto, sizeof texto);
		anade_parrafo(f, &n, texto, alto, ancho);
		if (!ee_civ_poder_se_aplica(c->poder[k]->numero))
			anade_parrafo(f, &n, POR_HACER, alto, ancho);
	}
	for (i = 0; i < db->n_categorias; i++) {
		int puesta = 0;

		for (k = 0; k < c->n_bonos; k++) {
			const ee_civ_bono *b = &c->bonos[k];

			if (b->categoria != i)
				continue;
			if (!puesta++) {
				texto_categoria((int)i, texto, sizeof texto);
				anade_detalle(f, &n, DETALLE_CATEGORIA, texto);
				texto_puntos(ee_civ_gastado_en(db, c, i), f[n - 1].puntos, sizeof f->puntos);
			}
			texto_atributo(b->atributo, texto, sizeof texto);
			anade_detalle(f, &n, DETALLE_MEJORA, texto);
			snprintf(f[n - 1].parte, sizeof f->parte, "%d %%", ee_civ_puntos(b->parte));
			snprintf(f[n - 1].puntos, sizeof f->puntos, "%d", ee_civ_coste_bono(db, c, k));
		}
	}
	return n;
}

/* -------------------------------------------------------------- geometria */

static int menor_de(int a, int b)
{
	return a < b ? a : b;
}

static int mayor_de(int a, int b)
{
	return a > b ? a : b;
}

static int u(const civs_geo *geo, int v)
{
	return (v * geo->escala + 50) / 100;
}

static int cuerpo(const civs_geo *geo)
{
	return mayor_de(u(geo, 10), 8);
}

static int menor(const civs_geo *geo)
{
	return mayor_de(u(geo, 9), 7);
}

static void pon_zona(hud_zona *z, int x, int y, int w, int h)
{
	z->x = x;
	z->y = y;
	z->w = w;
	z->h = h;
}

static menu_control *pon(civs_geo *geo, int id, int tipo, const char *texto, int x, int y, int w,
		int h)
{
	menu_control *c = &geo->control[geo->n++];

	c->id = id;
	c->tipo = tipo;
	c->texto = texto;
	pon_zona(&c->zona, x, y, w, h);
	c->activo = 1;
	return c;
}

/* Una lista con `cabeza` pixeles para su encabezado y la barra si no cabe entera. */
static void pon_lista(civs_geo *geo, int id, int x, int y, int w, int fondo, int cabeza, int alto,
		int total)
{
	civs_lista *l = &geo->lista[id];
	int pad = u(geo, 4);

	(void)pon(geo, id, MENU_LISTA, "", x, y, w, fondo - y);
	pon_zona(&l->zona, x, y, w, fondo - y);
	l->y = y + pad + cabeza;
	l->fila = alto;
	l->filas = mayor_de((fondo - pad - l->y) / alto, 1);
	l->total = total;
	l->primera = mayor_de(menor_de(est.primera[id], total - l->filas), 0);
	if (total > l->filas) {
		int largo = l->filas * alto;

		pon_zona(&l->barra, 0, l->y, mayor_de(u(geo, 8), 6), largo);
		l->barra.x = x + w - l->barra.w - pad;
		l->pulgar = l->barra;
		l->pulgar.h = mayor_de(largo * l->filas / total, u(geo, 20));
		l->pulgar.y += (largo - l->pulgar.h) * l->primera / (total - l->filas);
	}
}

/* Ancho util de una fila: sin margenes ni barra, la haya o no. */
static int ancho_fila(const civs_geo *geo, const civs_lista *l)
{
	return l->zona.w - 3 * u(geo, 4) - mayor_de(u(geo, 8), 6);
}

static void compone_visor(civs_geo *geo, int x, int y, int ancho, int pie)
{
	const fila_civ *f = fila_elegida();
	const ee_civ *c = civ_elegida();
	int propia = f && f->tipo == FILA_PROPIA, izquierda = u(geo, 250), hueco = u(geo, 12);
	int fondo = pie - u(geo, 32), alto = u(geo, 38), arriba = y + u(geo, 44);
	int dx = x + izquierda + hueco, d = x + ancho;
	fila_detalle *filas = (fila_detalle *)ee_malloc(FILAS_DETALLE * sizeof *filas);
	civs_lista falsa;
	menu_control *p;

	memset(&falsa, 0, sizeof falsa);
	falsa.zona.w = d - dx;
	if (est.n_juegos > 1) {
		p = pon(geo, CIVS_ID_JUEGO, MENU_SELECTOR, "", d - u(geo, 230), y - u(geo, 4), u(geo, 230),
			u(geo, 34));
		snprintf(p->valor, sizeof p->valor, "%s", actual()->nombre);
	}
	pon_lista(geo, CIVS_ID_CIVS, x, arriba, izquierda, fondo, 0, u(geo, 22), est.n_filas);
	pon_lista(geo, CIVS_ID_DETALLE, dx, arriba, d - dx, fondo, u(geo, 52), u(geo, 19),
		filas_detalle(c, filas, menor(geo), ancho_fila(geo, &falsa) - u(geo, 28)));
	free(filas);
	pon_zona(&geo->nota, x, fondo + u(geo, 4), ancho, u(geo, 24));
	(void)pon(geo, CIVS_ID_VOLVER, MENU_BOTON, "Volver", x, pie, u(geo, 110), alto);
	pon(geo, CIVS_ID_BORRA, MENU_BOTON, "Borrar", x + u(geo, 118), pie, u(geo, 110),
		alto)->activo = propia;
	/* la que trae algo que no se entiende se perderia en parte al guardarla */
	pon(geo, CIVS_ID_CAMBIA, MENU_BOTON, "Modificar", d - u(geo, 382), pie, u(geo, 122),
		alto)->activo = propia && c && !c->n_desconocidos;
	pon(geo, CIVS_ID_COPIA, MENU_BOTON, "Copiar", d - u(geo, 252), pie, u(geo, 122),
		alto)->activo = c && !c->n_desconocidos && est.carpeta[0];
	p = pon(geo, CIVS_ID_NUEVA, MENU_BOTON, "Nueva", d - u(geo, 122), pie, u(geo, 122), alto);
	p->activo = est.carpeta[0] != '\0';
	p->principal = 1;
}

static void compone_editor(civs_geo *geo, int x, int y, int ancho, int pie)
{
	int lista[EE_CIV_CATEGORIAS_MAX + 1], izquierda = u(geo, 300), hueco = u(geo, 12);
	int fondo = pie - u(geo, 32), alto = u(geo, 38), arriba = y + u(geo, 84);
	int dx = x + izquierda + hueco, d = x + ancho;
	menu_control *p;

	(void)pon(geo, CIVS_ID_NOMBRE, MENU_TEXTO, "Nombre", x, y + u(geo, 38), u(geo, 440),
		u(geo, 34));
	pon_zona(&geo->puntos, x + u(geo, 456), y + u(geo, 38), d - x - u(geo, 456), u(geo, 34));
	pon_lista(geo, CIVS_ID_CATEGORIAS, x, arriba, izquierda, fondo, 0, u(geo, 22),
		categorias(lista));
	pon_lista(geo, CIVS_ID_MEJORAS, dx, arriba, d - dx, fondo, u(geo, 48), u(geo, 28),
		n_mejoras(categoria_elegida()));
	pon_zona(&geo->nota, x, fondo + u(geo, 4), ancho, u(geo, 24));
	(void)pon(geo, CIVS_ID_CANCELA, MENU_BOTON, "Cancelar", x, pie, u(geo, 130), alto);
	p = pon(geo, CIVS_ID_GUARDA, MENU_BOTON, "Guardar", d - u(geo, 200), pie, u(geo, 200), alto);
	p->principal = 1;
	p->activo = se_puede_guardar();
}

static void compone_dialogo(civs_geo *geo, int w, int h)
{
	hud_zona *p = &geo->panel;
	int margen = u(geo, 22), ancho, y;

	pon_zona(p, 0, 0, u(geo, 420), u(geo, 156));
	p->x = (w - p->w) / 2;
	p->y = (h - p->h) / 2;
	ancho = (p->w - 2 * margen - u(geo, 10)) / 2;
	geo->titulo_x = p->x + margen;
	geo->titulo_y = p->y + u(geo, 24);
	geo->titulo_alto = u(geo, 17);
	pon_zona(&geo->nota, geo->titulo_x, p->y + u(geo, 56), p->w - 2 * margen, u(geo, 24));
	y = p->y + p->h - u(geo, 58);
	(void)pon(geo, CIVS_ID_NO, MENU_BOTON, est.dialogo == CIVS_BORRAR ? "Cancelar" : "Seguir",
		geo->titulo_x, y, ancho, u(geo, 38));
	pon(geo, CIVS_ID_SI, MENU_BOTON, est.dialogo == CIVS_BORRAR ? "Borrar" : "Descartar",
		geo->titulo_x + ancho + u(geo, 10), y, ancho, u(geo, 38))->principal = 1;
}

/* La pantalla, sin el dialogo que pueda tener encima. */
static void compone_pantalla(int w, int h, civs_geo *geo)
{
	int m = menor_de(w * 100 / 800, h * 100 / 600), margen, bw, bh, x, y;

	memset(geo, 0, sizeof *geo);
	/* la misma escala que los demas menus */
	geo->escala = m <= 100 ? mayor_de(m, 40) : menor_de(100 + (m - 100) / 2, 260);
	margen = u(geo, 24);
	bw = menor_de(w - 2 * margen, u(geo, 960));
	bh = menor_de(h - 2 * margen, u(geo, 760));
	x = (w - bw) / 2;
	y = (h - bh) / 2;
	geo->titulo_x = x;
	geo->titulo_y = y + u(geo, 4);
	geo->titulo_alto = u(geo, 20);
	if (!est.n_juegos)
		return;
	if (est.pantalla == CIVS_EDITOR)
		compone_editor(geo, x, y, bw, y + bh - u(geo, 62));
	else
		compone_visor(geo, x, y, bw, y + bh - u(geo, 62));
}

void civs_compone(int w, int h, civs_geo *geo)
{
	compone_pantalla(w, h, geo);
	if (est.dialogo) {
		int escala = geo->escala;

		memset(geo, 0, sizeof *geo);
		geo->escala = escala;
		compone_dialogo(geo, w, h);
	}
}

static const menu_control *busca_control(const civs_geo *geo, int id)
{
	int i;

	for (i = 0; i < geo->n; i++)
		if (geo->control[i].id == id)
			return &geo->control[i];
	return NULL;
}

static const menu_control *control_en(const civs_geo *geo, int mx, int my)
{
	int i;

	for (i = 0; i < geo->n; i++)
		if (geo->control[i].activo && hud_dentro(&geo->control[i].zona, mx, my))
			return &geo->control[i];
	return NULL;
}

/* --------------------------------------------------------------- entrada */

/* Fila elegible mas cercana a `fila`, yendo hacia `paso` si es un titulo. */
static int fila_civ_valida(int fila, int paso)
{
	fila = mayor_de(menor_de(fila, est.n_filas - 1), 0);
	while (fila > 0 && fila < est.n_filas - 1 && est.filas[fila].tipo == FILA_TITULO)
		fila += paso;
	/* la primera es siempre un titulo */
	return est.filas[fila].tipo == FILA_TITULO ? 1 : fila;
}

static void elige(int id, int fila, int paso)
{
	if (id == CIVS_CIVS) {
		fila = fila_civ_valida(fila, paso);
		if (fila != est.elegida[id])
			est.primera[CIVS_DETALLE] = 0;
		est.error[0] = '\0';
	} else if (id == CIVS_CATEGORIAS) {
		int lista[EE_CIV_CATEGORIAS_MAX + 1];

		fila = mayor_de(menor_de(fila, categorias(lista) - 1), 0);
		if (fila != est.elegida[id])
			est.elegida[CIVS_MEJORAS] = est.primera[CIVS_MEJORAS] = 0;
	} else if (id == CIVS_MEJORAS) {
		fila = mayor_de(menor_de(fila, n_mejoras(categoria_elegida()) - 1), 0);
	}
	est.elegida[id] = fila;
}

/* Mueve la lista con el teclado; el detalle solo se desplaza. */
static void tecla_de_lista(int id, int tecla, const civs_geo *geo)
{
	const civs_lista *l = &geo->lista[id];
	int *primera = &est.primera[id];
	int antes = id == CIVS_DETALLE ? l->primera : est.elegida[id], fila = antes;

	switch (tecla) {
	case EE_PLAY_TECLA_ARRIBA: fila--; break;
	case EE_PLAY_TECLA_ABAJO: fila++; break;
	case EE_PLAY_TECLA_REPAG: fila -= l->filas; break;
	case EE_PLAY_TECLA_AVPAG: fila += l->filas; break;
	case EE_PLAY_TECLA_INICIO: fila = 0; break;
	case EE_PLAY_TECLA_FIN: fila = l->total - 1; break;
	default: return;
	}
	if (id == CIVS_DETALLE) {
		*primera = mayor_de(menor_de(fila, l->total - l->filas), 0);
		return;
	}
	elige(id, fila, fila < antes ? -1 : 1);
	fila = est.elegida[id];
	*primera = l->primera;
	/* que se vea tambien el titulo de encima */
	if (id == CIVS_CIVS && fila > 0 && est.filas[fila - 1].tipo == FILA_TITULO)
		fila--;
	if (fila < *primera)
		*primera = fila;
	if (est.elegida[id] >= *primera + l->filas)
		*primera = est.elegida[id] - l->filas + 1;
}

static void mueve_foco(const civs_geo *geo, int paso)
{
	int i, k;

	for (i = 0; i < geo->n && geo->control[i].id != est.foco; i++)
		;
	if (i == geo->n)
		i = paso > 0 ? geo->n - 1 : 0;
	for (k = 0; k < geo->n; k++) {
		i = (i + paso + geo->n) % geo->n;
		if (geo->control[i].activo) {
			est.foco = geo->control[i].id;
			return;
		}
	}
}

/* Las teclas llegan sin mayusculas: se ponen al empezar cada palabra. */
static int escribe_nombre(int tecla)
{
	char *nombre = est.borrador.nombre;
	size_t n = strlen(nombre);

	if (tecla == EE_PLAY_TECLA_BORRA) {
		if (n)
			nombre[n - 1] = '\0';
	} else if ((tecla >= 32 && tecla < 127) || tecla == 0xf1) {
		if (est.propuesto)
			n = 0;
		if (n < NOMBRE_ESCRITO) {
			if (((tecla >= 'a' && tecla <= 'z') || tecla == 0xf1) && (!n || nombre[n - 1] == ' '))
				tecla -= 32;
			nombre[n] = (char)tecla;
			nombre[n + 1] = '\0';
		}
	} else {
		return 0;
	}
	est.propuesto = 0;
	revisa_puntos();
	return 1;
}

int civs_tecla(int tecla, int w, int h)
{
	const menu_control *c;
	civs_geo geo;
	int i, paso;

	if (!tecla || !est.n_juegos)
		return tecla == EE_PLAY_TECLA_ESC;
	if (tecla == EE_PLAY_TECLA_ESC)
		return activa(est.dialogo ? CIVS_ID_NO : est.pantalla == CIVS_EDITOR ? CIVS_ID_CANCELA :
			CIVS_ID_VOLVER);
	civs_compone(w, h, &geo);
	c = busca_control(&geo, est.foco);
	if (est.foco == CIVS_ID_NOMBRE && !est.dialogo && escribe_nombre(tecla))
		return 0;
	if (tecla == EE_PLAY_TECLA_TAB) {
		mueve_foco(&geo, 1);
		return 0;
	}
	if (est.pantalla == CIVS_VISOR && !est.dialogo) {
		static const struct {
			int tecla, id;
		} atajo[] = {
			{ 'n', CIVS_ID_NUEVA }, { 'c', CIVS_ID_COPIA }, { 'm', CIVS_ID_CAMBIA },
			{ EE_PLAY_TECLA_SUPR, CIVS_ID_BORRA }, { 'j', CIVS_ID_JUEGO }
		};

		for (i = 0; i < CUANTOS(atajo); i++)
			if (tecla == atajo[i].tecla) {
				c = busca_control(&geo, atajo[i].id);
				return c && c->activo ? activa(c->id) : 0;
			}
	}
	if (!c)
		return 0;
	if (tecla == EE_PLAY_TECLA_INTRO || tecla == ' ') {
		if (c->id == CIVS_ID_MEJORAS) {
			cambia_mejora();
		} else if (c->id == CIVS_ID_CATEGORIAS) {
			est.foco = CIVS_ID_MEJORAS;
		} else if (c->id == CIVS_ID_CIVS || c->id == CIVS_ID_DETALLE) {
			/* las propias se modifican y las del juego se copian */
			c = busca_control(&geo, CIVS_ID_CAMBIA);
			if (!c->activo)
				c = busca_control(&geo, CIVS_ID_COPIA);
			if (c->activo)
				return activa(c->id);
		} else if (c->activo) {
			return activa(c->id);
		}
		return 0;
	}
	paso = tecla == EE_PLAY_TECLA_DERECHA ? 1 : tecla == EE_PLAY_TECLA_IZQUIERDA ? -1 : 0;
	if (c->tipo == MENU_LISTA) {
		if (paso)
			est.foco = est.pantalla == CIVS_EDITOR ?
				(paso > 0 ? CIVS_ID_MEJORAS : CIVS_ID_CATEGORIAS) :
				(paso > 0 ? CIVS_ID_DETALLE : CIVS_ID_CIVS);
		else
			tecla_de_lista(c->id, tecla, &geo);
	} else if (paso && c->tipo == MENU_SELECTOR) {
		return activa(c->id); /* solo hay dos juegos */
	} else if (paso) {
		/* al boton mas cercano de la misma fila */
		const menu_control *mejor = NULL;

		for (i = 0; i < geo.n; i++) {
			const menu_control *otro = &geo.control[i];

			if (otro->activo && otro->tipo == MENU_BOTON && otro->zona.y == c->zona.y &&
				(otro->zona.x - c->zona.x) * paso > 0 &&
				(!mejor || (otro->zona.x - mejor->zona.x) * paso < 0))
				mejor = otro;
		}
		if (mejor)
			est.foco = mejor->id;
	} else if (tecla == EE_PLAY_TECLA_ARRIBA) {
		mueve_foco(&geo, -1);
	} else if (tecla == EE_PLAY_TECLA_ABAJO) {
		mueve_foco(&geo, 1);
	}
	return 0;
}

static void arrastra_barra(const civs_geo *geo, int id, int my)
{
	const civs_lista *l = &geo->lista[id];
	int recorrido = l->barra.h - l->pulgar.h;
	int y = mayor_de(menor_de(my - l->barra.y - l->pulgar.h / 2, recorrido), 0);

	if (recorrido > 0)
		est.primera[id] = (y * (l->total - l->filas) + recorrido / 2) / recorrido;
}

/* Barra algo mas ancha que su dibujo, para acertar con el raton. */
static int en_barra(const civs_geo *geo, const civs_lista *l, int mx, int my)
{
	hud_zona z = l->barra;

	z.x -= u(geo, 4);
	z.w += u(geo, 8);
	return l->barra.w > 0 && hud_dentro(&z, mx, my);
}

static int fila_en(const civs_geo *geo, const civs_lista *l, int mx, int my)
{
	int fila;

	if (!l->zona.w || !hud_dentro(&l->zona, mx, my) || en_barra(geo, l, mx, my) || my < l->y)
		return -1;
	fila = (my - l->y) / l->fila;
	return fila < l->filas && l->primera + fila < l->total ? l->primera + fila : -1;
}

void civs_raton_mueve(int mx, int my, int w, int h)
{
	const menu_control *c;
	civs_geo geo;

	est.raton_x = mx;
	est.raton_y = my;
	civs_compone(w, h, &geo);
	if (est.arrastra >= 0 && geo.lista[est.arrastra].zona.w) {
		arrastra_barra(&geo, est.arrastra, my);
		return;
	}
	c = control_en(&geo, mx, my);
	/* escribiendo el nombre, el foco no se va solo por mover el raton */
	if (c && c->tipo != MENU_LISTA && est.apretado == CIVS_ID_NINGUNO &&
		est.foco != CIVS_ID_NOMBRE)
		est.foco = c->id;
}

void civs_raton_pulsa(int boton, int mx, int my, int w, int h)
{
	const menu_control *c;
	const civs_lista *l;
	civs_geo geo;
	int fila;

	civs_raton_mueve(mx, my, w, h);
	if (boton != EE_PLAY_BOTON_IZQUIERDO)
		return;
	civs_compone(w, h, &geo);
	c = control_en(&geo, mx, my);
	if (!c)
		return;
	est.foco = c->id;
	if (c->tipo != MENU_LISTA) {
		est.apretado = c->id;
		return;
	}
	l = &geo.lista[c->id];
	if (en_barra(&geo, l, mx, my)) {
		est.arrastra = c->id;
		arrastra_barra(&geo, c->id, my);
		return;
	}
	fila = fila_en(&geo, l, mx, my);
	if (fila < 0 || c->id == CIVS_ID_DETALLE ||
		(c->id == CIVS_ID_CIVS && est.filas[fila].tipo == FILA_TITULO))
		return;
	elige(c->id, fila, 1);
	if (c->id == CIVS_ID_MEJORAS)
		cambia_mejora();
}

int civs_raton_suelta(int boton, int mx, int my, int w, int h)
{
	const menu_control *c;
	civs_geo geo;
	int apretado = est.apretado;

	if (boton != EE_PLAY_BOTON_IZQUIERDO)
		return 0;
	est.apretado = CIVS_ID_NINGUNO;
	est.arrastra = -1;
	civs_compone(w, h, &geo);
	c = control_en(&geo, mx, my);
	/* como en cualquier boton: vale si se suelta donde se apreto */
	if (!c || c->id != apretado || c->tipo == MENU_TEXTO)
		return 0;
	return activa(c->id);
}

void civs_rueda(int arriba, int w, int h)
{
	civs_geo geo;
	int i, id = est.foco;

	civs_compone(w, h, &geo);
	/* la lista de debajo del raton o, si no hay, la del foco */
	for (i = 0; i < CIVS_LISTAS; i++)
		if (geo.lista[i].zona.w && hud_dentro(&geo.lista[i].zona, est.raton_x, est.raton_y))
			id = i;
	if (id < CIVS_LISTAS && geo.lista[id].zona.w)
		est.primera[id] = mayor_de(menor_de(geo.lista[id].primera + (arriba ? -3 : 3),
			geo.lista[id].total - geo.lista[id].filas), 0);
}

/* ---------------------------------------------------------------- dibujo */

static void texto_derecha(ee_framebuffer *fb, int x, int y, int alto, int negrita, uint32_t color,
		const char *texto)
{
	(void)hud_texto(fb, x - hud_ancho_texto(texto, alto, negrita), y, alto, negrita, color, texto);
}

static void pinta_control(ee_framebuffer *fb, const civs_geo *geo, const menu_control *c)
{
	const hud_zona *z = &c->zona;
	int foco = c->id == est.foco && c->activo, r = u(geo, 7), alto = cuerpo(geo);
	int y = z->y + (z->h - alto) / 2, margen = u(geo, 14);
	uint32_t color = c->activo ? HUD_TEXTO : HUD_TENUE;

	if (c->tipo == MENU_LISTA)
		return;
	if (c->principal && c->activo) {
		hud_redondo(fb, z->x, z->y, z->w, z->h, r, HUD_ACENTO, foco ? 255 : 205);
		color = 0x1a1409u;
	} else {
		hud_redondo(fb, z->x, z->y, z->w, z->h, r, foco ? HUD_RELLENO_ALTO : HUD_RELLENO,
			c->activo ? 235 : 120);
	}
	if (foco)
		hud_contorno(fb, z->x, z->y, z->w, z->h, r, mayor_de(u(geo, 2), 1),
			c->principal ? HUD_TEXTO : HUD_ACENTO, 255);
	if (c->tipo == MENU_TEXTO) {
		char nombre[EE_CIV_NOMBRE_MAX + 2];
		int x = z->x + margen + hud_ancho_texto(c->texto, alto, 0) + margen;

		snprintf(nombre, sizeof nombre, "%s%s", est.borrador.nombre, foco ? "_" : "");
		(void)hud_texto(fb, z->x + margen, y, alto, 0, HUD_SUAVE, c->texto);
		(void)hud_texto_corto(fb, x, y, alto, 1, color, nombre, z->x + z->w - margen - x);
	} else {
		const char *texto = c->tipo == MENU_SELECTOR ? c->valor : c->texto;

		if (c->tipo == MENU_SELECTOR) {
			uint32_t flecha = foco ? HUD_ACENTO : HUD_TENUE;

			(void)hud_texto(fb, z->x + u(geo, 10), y, alto, 1, flecha, "<");
			texto_derecha(fb, z->x + z->w - u(geo, 10), y, alto, 1, flecha, ">");
		}
		(void)hud_texto(fb, z->x + (z->w - hud_ancho_texto(texto, alto, 1)) / 2, y, alto, 1,
			color, texto);
	}
}

/* Fondo de una lista, su barra y si tiene el foco. */
static void pinta_marco(ee_framebuffer *fb, const civs_geo *geo, int id)
{
	const civs_lista *l = &geo->lista[id];
	const hud_zona *z = &l->zona;

	hud_panel(fb, z, u(geo, 8));
	if (est.foco == id)
		hud_contorno(fb, z->x, z->y, z->w, z->h, u(geo, 8), 1, HUD_ACENTO, 170);
	if (l->barra.w) {
		hud_redondo(fb, l->barra.x, l->barra.y, l->barra.w, l->barra.h, l->barra.w / 2,
			HUD_RELLENO, 160);
		hud_redondo(fb, l->pulgar.x, l->pulgar.y, l->pulgar.w, l->pulgar.h, l->pulgar.w / 2,
			est.arrastra == id ? HUD_ACENTO : HUD_TENUE, 255);
	}
}

/* Fondo de una fila: elegida o con el raton encima. Devuelve su `y`. */
static int pinta_fila(ee_framebuffer *fb, const civs_geo *geo, const civs_lista *l, int i,
		int elegida)
{
	int y = l->y + (i - l->primera) * l->fila, x = l->zona.x + u(geo, 4);
	int bajo = !est.dialogo && fila_en(geo, l, est.raton_x, est.raton_y) == i;

	if (elegida)
		hud_redondo(fb, x, y, ancho_fila(geo, l), l->fila, u(geo, 5), HUD_ACENTO, 60);
	else if (bajo)
		hud_redondo(fb, x, y, ancho_fila(geo, l), l->fila, u(geo, 5), HUD_RELLENO, 200);
	return y;
}

static int ultima_fila(const civs_lista *l)
{
	return menor_de(l->primera + l->filas, l->total);
}

static void pinta_civs(ee_framebuffer *fb, const civs_geo *geo)
{
	const civs_lista *l = &geo->lista[CIVS_CIVS];
	int alto = cuerpo(geo), chico = menor(geo), i;
	int x = l->zona.x + u(geo, 12), ancho = ancho_fila(geo, l) - u(geo, 16);

	pinta_marco(fb, geo, CIVS_CIVS);
	for (i = l->primera; i < ultima_fila(l); i++) {
		const fila_civ *f = &est.filas[i];
		int elegida = i == est.elegida[CIVS_CIVS], y;

		if (f->tipo == FILA_TITULO) {
			(void)hud_texto_corto(fb, x, l->y + (i - l->primera) * l->fila + l->fila - chico -
				u(geo, 5), chico, 1, HUD_SUAVE, f->texto, ancho);
			continue;
		}
		y = pinta_fila(fb, geo, l, i, elegida) + (l->fila - alto) / 2;
		(void)hud_texto_corto(fb, x + u(geo, 10), y, alto, 0,
			f->tipo == FILA_PROPIA && !est.propias[f->i].vale ? HUD_TENUE :
			elegida ? HUD_ACENTO : HUD_TEXTO, f->texto, ancho - u(geo, 10));
	}
}

/* Segunda linea del detalle: de quien es, cuantas mejoras y lo que gasta. */
static void resumen(const ee_civ *c, char *destino, size_t n)
{
	const fila_civ *f = fila_elegida();
	int total;

	if (!f || !c) {
		snprintf(destino, n, "No se puede leer este fichero.");
		return;
	}
	total = ee_civ_gastado(&actual()->db, c);
	if (c->n_poderes && f->tipo == FILA_JUEGO)
		snprintf(destino, n, "%u mejoras y un poder: %d puntos (%d + %d)", c->n_bonos, total,
			total - gastado_en_poderes(c), gastado_en_poderes(c));
	else if (f->tipo == FILA_JUEGO) /* estas no se cinen al presupuesto */
		snprintf(destino, n, "%u mejoras: %d puntos", c->n_bonos, total);
	else
		snprintf(destino, n, c->n_bonos == 1 ? "%u mejora%s: %d de %d puntos" :
			"%u mejoras%s: %d de %d puntos", c->n_bonos, c->n_poderes > 1 ? " y dos poderes" :
			c->n_poderes ? " y un poder" : "", total,
			EE_CIV_PRESUPUESTO);
}

static void pinta_detalle(ee_framebuffer *fb, const civs_geo *geo)
{
	const civs_lista *l = &geo->lista[CIVS_DETALLE];
	const fila_civ *f = fila_elegida();
	const ee_civ *c = civ_elegida();
	int alto = cuerpo(geo), chico = menor(geo), i, n;
	int x = l->zona.x + u(geo, 14), fin = l->zona.x + u(geo, 4) + ancho_fila(geo, l) - u(geo, 6);
	fila_detalle *filas = (fila_detalle *)ee_malloc(FILAS_DETALLE * sizeof *filas);
	char texto[128];

	pinta_marco(fb, geo, CIVS_DETALLE);
	if (f)
		(void)hud_texto_corto(fb, x, l->zona.y + u(geo, 12), u(geo, 14), 1, HUD_TEXTO, f->texto,
			fin - x);
	resumen(c, texto, sizeof texto);
	(void)hud_texto_corto(fb, x, l->zona.y + u(geo, 35), chico, 0, c ? HUD_SUAVE : HUD_ROJO, texto,
		fin - x);
	n = filas_detalle(c, filas, chico, ancho_fila(geo, l) - u(geo, 28));
	for (i = l->primera; i < ultima_fila(l) && i < n; i++) {
		int base = l->y + (i - l->primera) * l->fila, y = base + (l->fila - alto) / 2;

		if (filas[i].tipo == DETALLE_CATEGORIA) {
			if (i > l->primera)
				hud_rect(fb, x, base, fin - x, 1, HUD_BORDE, 26);
			y = base + l->fila - alto - u(geo, 3);
			(void)hud_texto(fb, x, y, alto, 1, HUD_ACENTO, filas[i].texto);
			texto_derecha(fb, fin, y, chico, 0, HUD_SUAVE, filas[i].puntos);
		} else if (filas[i].tipo == DETALLE_TEXTO) {
			(void)hud_texto(fb, x + u(geo, 12), base + (l->fila - chico) / 2, chico, 0, HUD_SUAVE,
				filas[i].texto);
		} else {
			(void)hud_texto(fb, x + u(geo, 12), y, alto, 0, HUD_TEXTO, filas[i].texto);
			texto_derecha(fb, fin - u(geo, 60), y, alto, 1, HUD_VERDE, filas[i].parte);
			texto_derecha(fb, fin, y, chico, 0, HUD_TENUE, filas[i].puntos);
		}
	}
	free(filas);
}

/* Lo que se lleva puesto en una categoria, a la derecha de su fila. */
static int puesto_en(int categoria, char *destino, size_t n)
{
	const ee_civ_db *db = &actual()->db;
	const ee_civ *c = &est.borrador;
	unsigned i;
	int cuantas = 0;

	destino[0] = '\0';
	if (categoria < 0) {
		if (c->n_poderes)
			texto_puntos(gastado_en_poderes(c), destino, n);
		return (int)c->n_poderes;
	}
	for (i = 0; i < c->n_bonos; i++)
		cuantas += c->bonos[i].categoria == (unsigned)categoria;
	if (cuantas)
		texto_puntos(ee_civ_gastado_en(db, c, (unsigned)categoria), destino, n);
	return cuantas;
}

static void nombre_categoria(int categoria, char *destino, size_t n)
{
	if (categoria < 0)
		snprintf(destino, n, "Poderes");
	else
		texto_categoria(categoria, destino, n);
}

static void pinta_categorias(ee_framebuffer *fb, const civs_geo *geo)
{
	const civs_lista *l = &geo->lista[CIVS_CATEGORIAS];
	int lista[EE_CIV_CATEGORIAS_MAX + 1], alto = cuerpo(geo), chico = menor(geo), i;
	int x = l->zona.x + u(geo, 12), fin = l->zona.x + u(geo, 4) + ancho_fila(geo, l) - u(geo, 6);

	(void)categorias(lista);
	pinta_marco(fb, geo, CIVS_CATEGORIAS);
	for (i = l->primera; i < ultima_fila(l); i++) {
		int elegida = i == est.elegida[CIVS_CATEGORIAS], y = pinta_fila(fb, geo, l, i, elegida);
		char texto[EE_CIV_NOMBRE_MAX + 1], puesto[40];
		int tiene = puesto_en(lista[i], puesto, sizeof puesto);

		nombre_categoria(lista[i], texto, sizeof texto);
		(void)hud_texto_corto(fb, x, y + (l->fila - alto) / 2, alto, 0,
			elegida ? HUD_ACENTO : tiene ? HUD_TEXTO : HUD_SUAVE, texto,
			fin - x - hud_ancho_texto(puesto, chico, 0) - (tiene ? u(geo, 8) : 0));
		texto_derecha(fb, fin, y + (l->fila - chico) / 2, chico, 0, HUD_VERDE, puesto);
	}
}

/* La casilla de una mejora, marcada o no. */
static void pinta_casilla(ee_framebuffer *fb, const civs_geo *geo, int x, int y, int lado,
		int estado)
{
	int borde = mayor_de(u(geo, 1), 1);

	hud_redondo(fb, x, y, lado, lado, u(geo, 3), HUD_APAGADO, 255);
	hud_contorno(fb, x, y, lado, lado, u(geo, 3), borde, estado > 0 ? HUD_ACENTO :
		estado ? HUD_RELLENO_ALTO : HUD_SUAVE, 255);
	if (estado > 0) {
		int d = lado / 4;

		hud_redondo(fb, x + d, y + d, lado - 2 * d, lado - 2 * d, u(geo, 2), HUD_ACENTO, 255);
	}
}

/* Lo que dice bajo el nombre de la categoria. */
static void aviso_categoria(int categoria, char *destino, size_t n)
{
	int sube = categoria < 0 ? 0 : actual()->db.categorias[categoria].encarece;

	if (categoria < 0)
		snprintf(destino, n, "Se pueden tener dos como mucho.");
	else if (sube)
		snprintf(destino, n, "Cada una que elijas encarece las dem\xe1s de este grupo en %d.", sube);
	else
		snprintf(destino, n, "En este grupo los precios no suben.");
}

static void pinta_mejoras(ee_framebuffer *fb, const civs_geo *geo)
{
	const ee_civ_db *db = &actual()->db;
	const civs_lista *l = &geo->lista[CIVS_MEJORAS];
	int alto = cuerpo(geo), chico = menor(geo), i, categoria = categoria_elegida();
	int x = l->zona.x + u(geo, 14), fin = l->zona.x + u(geo, 4) + ancho_fila(geo, l) - u(geo, 8);
	int lado = u(geo, 15);
	char texto[EE_CIV_NOMBRE_MAX + 1];

	pinta_marco(fb, geo, CIVS_MEJORAS);
	nombre_categoria(categoria, texto, sizeof texto);
	(void)hud_texto_corto(fb, x, l->zona.y + u(geo, 12), u(geo, 13), 1, HUD_TEXTO, texto, fin - x);
	aviso_categoria(categoria, texto, sizeof texto);
	(void)hud_texto_corto(fb, x, l->zona.y + u(geo, 33), chico, 0, HUD_SUAVE, texto, fin - x);
	for (i = l->primera; i < ultima_fila(l); i++) {
		int puntos, estado = estado_mejora(categoria, i, &puntos);
		int y = pinta_fila(fb, geo, l, i, est.foco == CIVS_ID_MEJORAS && i ==
			est.elegida[CIVS_MEJORAS]), ty = y + (l->fila - alto) / 2;
		uint32_t color = estado > 0 ? HUD_ACENTO : estado ? HUD_TENUE : HUD_TEXTO;

		pinta_casilla(fb, geo, x, y + (l->fila - lado) / 2, lado, estado);
		if (categoria < 0) {
			texto_poder(&db->poderes[i], texto, sizeof texto);
		} else {
			unsigned a = atributo_de(categoria, i);
			char parte[16];

			snprintf(parte, sizeof parte, "%d %%", ee_civ_puntos(db->categorias[categoria].parte[a]));
			texto_derecha(fb, fin - u(geo, 80), ty, alto, 1, estado < 0 ? HUD_TENUE : HUD_VERDE,
				parte);
			texto_atributo(a, texto, sizeof texto);
		}
		(void)hud_texto(fb, x + u(geo, 24), ty, alto, estado > 0, color, texto);
		texto_puntos(puntos, texto, sizeof texto);
		texto_derecha(fb, fin, y + (l->fila - chico) / 2, chico, 0, estado < 0 ? HUD_ROJO :
			HUD_SUAVE, texto);
	}
}

static void texto_presupuesto(char *destino, size_t n)
{
	int q = quedan();

	if (q < 0)
		snprintf(destino, n, "Gastados %d de %d", EE_CIV_PRESUPUESTO - q, EE_CIV_PRESUPUESTO);
	else
		snprintf(destino, n, "Gastados %d   %s %d", EE_CIV_PRESUPUESTO - q,
			q == 1 ? "Queda" : "Quedan", q);
}

static void pinta_presupuesto(ee_framebuffer *fb, const civs_geo *geo)
{
	const hud_zona *z = &geo->puntos;
	int q = quedan(), alto = u(geo, 8), y = z->y + z->h - alto;
	char texto[48];

	texto_presupuesto(texto, sizeof texto);
	(void)hud_texto(fb, z->x, z->y + u(geo, 4), cuerpo(geo), 1, q < 0 ? HUD_ROJO : HUD_TEXTO, texto);
	hud_redondo(fb, z->x, y, z->w, alto, alto / 2, HUD_RELLENO, 255);
	if (q < EE_CIV_PRESUPUESTO)
		hud_redondo(fb, z->x, y, mayor_de(z->w * menor_de(EE_CIV_PRESUPUESTO - q,
			EE_CIV_PRESUPUESTO) / EE_CIV_PRESUPUESTO, alto), alto, alto / 2,
			q < 0 ? HUD_ROJO : HUD_ACENTO, 255);
}

static const char *titulo(void)
{
	if (est.dialogo == CIVS_BORRAR)
		return "Borrar la civilizaci\xf3n";
	if (est.dialogo == CIVS_DESCARTAR)
		return "Descartar los cambios";
	if (est.pantalla == CIVS_VISOR)
		return "Civilizaciones";
	return est.fichero[0] ? "Modificar civilizaci\xf3n" : "Nueva civilizaci\xf3n";
}

/* El error si lo hay (y entonces devuelve 1), la explicacion del poder o el recordatorio. */
static int nota(char *destino, size_t n)
{
	const ee_civ *c = civ_elegida();

	if (est.dialogo) {
		snprintf(destino, n, est.dialogo == CIVS_BORRAR ? "No se puede deshacer." :
			"Se perder\xe1 lo que no has guardado.");
		return 0;
	}
	if (est.error[0]) {
		snprintf(destino, n, "%s", est.error);
		return 1;
	}
	if (est.pantalla == CIVS_EDITOR && categoria_elegida() < 0) {
		int i = est.elegida[CIVS_MEJORAS];

		texto_de(TEXTO_PODER + actual()->db.poderes[i].numero, "", destino, n);
		return 0;
	}
	if (est.pantalla == CIVS_VISOR && !est.carpeta[0]) {
		snprintf(destino, n, "No hay carpeta donde guardar las tuyas: solo se pueden ver.");
		return 1;
	}
	if (est.pantalla == CIVS_VISOR && c && c->n_desconocidos) {
		snprintf(destino, n, "Trae mejoras que no son de este juego: no se puede modificar aqu\xed.");
		return 1;
	}
	snprintf(destino, n, "La de cada jugador se elige en Jugadores y bandos, al preparar la partida.");
	return 0;
}

static const char *pie(void)
{
	if (est.dialogo)
		return "Flechas: elegir   Intro: aceptar   Esc: cancelar";
	if (est.pantalla == CIVS_VISOR)
		return "Flechas: elegir   N: nueva   C: copiar   M: modificar   Supr: borrar   J: juego   "
			"Esc: volver";
	return est.foco == CIVS_ID_NOMBRE ? "Escribe el nombre   Intro o Tab: siguiente   Esc: volver" :
		"Flechas: elegir   Intro: poner o quitar   Tab: siguiente   Esc: volver";
}

static void pinta_pantalla(ee_framebuffer *fb, const civs_geo *geo)
{
	char texto[200];
	int i, mal;

	(void)hud_texto(fb, geo->titulo_x, geo->titulo_y, geo->titulo_alto, 1, HUD_TEXTO, titulo());
	if (geo->lista[CIVS_CIVS].zona.w)
		pinta_civs(fb, geo);
	if (geo->lista[CIVS_DETALLE].zona.w)
		pinta_detalle(fb, geo);
	if (geo->lista[CIVS_CATEGORIAS].zona.w)
		pinta_categorias(fb, geo);
	if (geo->lista[CIVS_MEJORAS].zona.w)
		pinta_mejoras(fb, geo);
	if (geo->puntos.w)
		pinta_presupuesto(fb, geo);
	for (i = 0; i < geo->n; i++)
		pinta_control(fb, geo, &geo->control[i]);
	mal = nota(texto, sizeof texto);
	(void)hud_texto_corto(fb, geo->nota.x, geo->nota.y + u(geo, 4), menor(geo), 0,
		mal ? HUD_ROJO : HUD_SUAVE, texto, geo->nota.w);
}

void civs_pinta(ee_framebuffer *fb)
{
	civs_geo geo;
	int dialogo = est.dialogo;

	compone_pantalla(fb->width, fb->height, &geo);
	est.dialogo = CIVS_SIN_DIALOGO; /* primero la pantalla de debajo */
	pinta_pantalla(fb, &geo);
	est.dialogo = dialogo;
	if (dialogo) {
		civs_compone(fb->width, fb->height, &geo);
		hud_rect(fb, 0, 0, fb->width, fb->height, 0x080b10u, 150);
		hud_redondo(fb, geo.panel.x, geo.panel.y, geo.panel.w, geo.panel.h, u(&geo, 12),
			HUD_FONDO, 240);
		hud_contorno(fb, geo.panel.x, geo.panel.y, geo.panel.w, geo.panel.h, u(&geo, 12), 1,
			HUD_BORDE, 40);
		pinta_pantalla(fb, &geo);
	} else {
		(void)hud_texto(fb, geo.titulo_x, fb->height - u(&geo, 14) - menor(&geo), menor(&geo), 0,
			HUD_TENUE, pie());
	}
}

/* --------------------------------------------------------------- pruebas */

static int cabe(const char *texto, int alto, int negrita, int ancho, const char *que)
{
	int mide = hud_ancho_texto(texto, alto, negrita);

	if (mide <= ancho)
		return 0;
	ee_warn("civilizaciones: no cabe %s: '%s' mide %d y hay %d", que, texto, mide, ancho);
	return -1;
}

int civs_textos_caben(int w, int h)
{
	int lista[EE_CIV_CATEGORIAS_MAX + 1], i, n, rc = 0, alto, chico;
	char texto[200], puesto[40];
	const civs_lista *l;
	civs_geo geo;

	civs_compone(w, h, &geo);
	alto = cuerpo(&geo);
	chico = menor(&geo);
	for (i = 0; i < geo.n; i++) {
		const menu_control *c = &geo.control[i];

		if (c->tipo == MENU_BOTON)
			rc |= cabe(c->texto, alto, 1, c->zona.w - 2 * u(&geo, 8), "un boton");
		else if (c->tipo == MENU_SELECTOR)
			rc |= cabe(c->valor, alto, 1, c->zona.w - 2 * u(&geo, 24), "un selector");
	}
	(void)nota(texto, sizeof texto);
	rc |= cabe(texto, chico, 0, geo.nota.w, "la nota");
	rc |= cabe(titulo(), geo.titulo_alto, 1, geo.panel.w ? geo.panel.w - 2 * u(&geo, 22) :
		w - geo.titulo_x - (est.pantalla == CIVS_VISOR ? u(&geo, 260) : 0), "el titulo");
	rc |= cabe(pie(), chico, 0, w - 2 * u(&geo, 24), "el pie");
	l = &geo.lista[CIVS_CIVS];
	for (i = 0; l->zona.w && i < est.n_filas; i++)
		if (est.filas[i].tipo != FILA_PROPIA) /* las propias se cortan */
			rc |= cabe(est.filas[i].texto, est.filas[i].tipo == FILA_TITULO ? chico : alto,
				est.filas[i].tipo == FILA_TITULO, ancho_fila(&geo, l) - u(&geo, 26),
				"una civilizacion");
	l = &geo.lista[CIVS_DETALLE];
	if (l->zona.w) {
		fila_detalle *f = (fila_detalle *)ee_malloc(FILAS_DETALLE * sizeof *f);
		int ancho = ancho_fila(&geo, l) - u(&geo, 16);

		resumen(civ_elegida(), texto, sizeof texto);
		rc |= cabe(texto, chico, 0, ancho, "el resumen");
		n = filas_detalle(civ_elegida(), f, chico, ancho_fila(&geo, l) - u(&geo, 28));
		for (i = 0; i < n; i++)
			rc |= cabe(f[i].texto, f[i].tipo == DETALLE_TEXTO ? chico : alto,
				f[i].tipo == DETALLE_CATEGORIA, ancho - (f[i].tipo == DETALLE_TEXTO ? u(&geo, 12) :
				f[i].tipo == DETALLE_CATEGORIA ? u(&geo, 70) : u(&geo, 110)), "el detalle");
		free(f);
	}
	l = &geo.lista[CIVS_CATEGORIAS];
	n = l->zona.w ? categorias(lista) : 0;
	for (i = 0; i < n; i++) {
		(void)puesto_en(lista[i], puesto, sizeof puesto);
		nombre_categoria(lista[i], texto, sizeof texto);
		rc |= cabe(texto, alto, 0, ancho_fila(&geo, l) - u(&geo, 22) -
			hud_ancho_texto(puesto, chico, 0), "una categoria");
	}
	l = &geo.lista[CIVS_MEJORAS];
	if (l->zona.w) {
		int ancho = ancho_fila(&geo, l) - u(&geo, 18), categoria = categoria_elegida();

		aviso_categoria(categoria, texto, sizeof texto);
		rc |= cabe(texto, chico, 0, ancho, "el aviso de la categoria");
		for (i = 0; i < n_mejoras(categoria); i++) {
			if (categoria < 0)
				texto_poder(&actual()->db.poderes[i], texto, sizeof texto);
			else
				texto_atributo(atributo_de(categoria, i), texto, sizeof texto);
			rc |= cabe(texto, alto, 1, ancho - u(&geo, 24) - (categoria < 0 ? u(&geo, 80) :
				u(&geo, 124)), "una mejora");
		}
		texto_presupuesto(texto, sizeof texto);
		rc |= cabe(texto, alto, 1, geo.puntos.w, "los puntos");
	}
	return rc;
}

void civs_consulta(civs_estado *e)
{
	const fila_civ *f = fila_elegida();
	const ee_civ *c = est.pantalla == CIVS_EDITOR ? &est.borrador : civ_elegida();

	memset(e, 0, sizeof *e);
	e->pantalla = est.pantalla;
	e->dialogo = est.dialogo;
	e->foco = est.foco;
	e->juego = est.juego;
	e->n_juegos = est.n_juegos;
	e->n_propias = (int)est.n_propias;
	e->nombre = est.pantalla == CIVS_EDITOR ? est.borrador.nombre : f ? f->texto : "";
	e->error = est.error;
	e->propia = f && f->tipo == FILA_PROPIA;
	e->carpeta = est.carpeta;
	e->db = &actual()->db;
	e->gastado = c ? ee_civ_gastado(e->db, c) : 0;
}

int civs_salta_a(const play_menu *mn, const char *pantalla)
{
	static const char *const nombres[] = { "civilizaciones", "civilizacion-nueva",
		"civilizacion-copia" };
	int k;

	for (k = 0; k < CUANTOS(nombres) && strcmp(nombres[k], pantalla); k++)
		;
	if (k == CUANTOS(nombres) || civs_abre(mn) != 0)
		return -1;
	if (k)
		(void)activa(k == 1 ? CIVS_ID_NUEVA : CIVS_ID_COPIA);
	return 0;
}

/* ------------------------------------------------- "Jugadores y bandos" */

/* Deja elegido el juego del mapa. NULL si no hay civilizaciones. */
static const ee_civ_db *del_menu(const play_menu *mn)
{
	int i, juego = mn->n_juegos ? menu_juego_elegido(mn) : -1;

	if (!est.n_juegos && civs_abre(mn) != 0)
		return NULL;
	for (i = 0; i < est.n_juegos; i++)
		if (est.juegos[i].origen == juego) {
			if (i != est.juego) {
				est.juego = i;
				rehace_lista(NULL);
			}
			return &est.juegos[i].db;
		}
	return NULL;
}

static int jugable(size_t i)
{
	return est.propias[i].vale && ee_civ_jugable(&actual()->db, &est.propias[i].civ);
}

/* Las opciones: ninguna, al azar, las propias y las del juego. NULL si no se puede usar. */
static const char *opcion(const ee_civ_db *db, int k)
{
	if (k < 2)
		return k ? EE_PLAY_CIV_AZAR : "";
	k -= 2;
	if (k < (int)est.n_propias)
		return jugable((size_t)k) ? est.propias[k].civ.nombre : NULL;
	return db->civs[k - (int)est.n_propias].nombre;
}

static int cual_es(const ee_civ_db *db, const char *nombre)
{
	int k, n = db ? 2 + (int)(est.n_propias + db->n_civs) : 0;

	for (k = 0; k < n; k++)
		if (opcion(db, k) && !strcmp(opcion(db, k), nombre))
			return k;
	return 0;
}

static const ee_civ *la_de(const ee_civ_db *db, int k)
{
	return k < 2 ? NULL : k - 2 < (int)est.n_propias ? &est.propias[k - 2].civ :
		&db->civs[k - 2 - (int)est.n_propias];
}

void civs_gira(const play_menu *mn, char nombre[EE_CIV_NOMBRE_MAX + 1], int paso)
{
	const ee_civ_db *db = del_menu(mn);
	int k = cual_es(db, nombre), n = db ? 2 + (int)(est.n_propias + db->n_civs) : 0;

	if (!n)
		return;
	do
		k = (k + paso + n) % n;
	while (!opcion(db, k));
	snprintf(nombre, EE_CIV_NOMBRE_MAX + 1, "%s", opcion(db, k));
}

void civs_titulo(const play_menu *mn, const char *nombre, char *destino, size_t n)
{
	const ee_civ_db *db = del_menu(mn);
	int k = cual_es(db, nombre);

	if (k < 2)
		snprintf(destino, n, "%s", k ? "Civilizaci\xf3n al azar" : "Sin civilizaci\xf3n");
	else if (k - 2 < (int)est.n_propias)
		snprintf(destino, n, "%s", nombre);
	else
		texto_civ(la_de(db, k), destino, n);
}

void civs_poder(const play_menu *mn, const char *nombre, char *destino, size_t n)
{
	const ee_civ_db *db = del_menu(mn);
	const ee_civ *c = la_de(db, cual_es(db, nombre));
	char texto[160], poder[64];

	destino[0] = '\0';
	if (!c || !c->n_poderes)
		return;
	texto_poder(c->poder[0], poder, sizeof poder);
	if (c->n_poderes > 1) { /* las dos explicaciones no caben en una linea */
		texto_poder(c->poder[1], texto, sizeof texto);
		snprintf(destino, n, "Poderes: %s y %s", poder, texto);
		return;
	}
	texto_de(TEXTO_PODER + c->poder[0]->numero, "", texto, sizeof texto);
	snprintf(destino, n, "%s: %s", poder, ee_civ_poder_se_aplica(c->poder[0]->numero) ? texto :
		POR_HACER);
}

const char *civs_donde(const play_menu *mn)
{
	(void)del_menu(mn);
	return est.carpeta;
}

/* ------------------------------------------------------------ la partida */

void civs_carga(play_game *g)
{
	g->has_civs = g->assets_open && g->has_economy && ee_civ_load(&g->assets, &g->civs) == 0;
}

void civs_elige(play_game *g)
{
	int k;

	for (k = 0; k < EE_SK_TEAMS; k++) {
		const char *nombre = g->civ[k];

		g->con_civ[k] = 0;
		if (!g->has_civs || !nombre[0])
			continue;
		if (!strcmp(nombre, EE_PLAY_CIV_AZAR) && g->civs.n_civs)
			nombre = g->civs.civs[((g->civ_azar + 1u) * 2654435761u + (uint32_t)k * 40503u) %
				(uint32_t)g->civs.n_civs].nombre;
		g->con_civ[k] = ee_civ_obtener(&g->civs, g->civs_carpeta, nombre, &g->civ_de[k]) !=
			EE_CIV_FALTA;
		if (!g->con_civ[k])
			ee_warn("no hay ninguna civilizacion '%s' en estos datos", nombre);
	}
}

void civs_anuncia(play_game *g)
{
	char nombre[96];

	if (!g->con_civ[mi_equipo])
		return;
	texto_civ(&g->civ_de[mi_equipo], nombre, sizeof nombre);
	snprintf(g->aviso, sizeof g->aviso, "Civilizaci\xf3n: %.60s", nombre);
	g->aviso_error = 0;
	muestra_aviso(g);
}

void civs_suelta(play_game *g)
{
	if (g->has_civs)
		ee_civ_free(&g->civs);
	g->has_civs = 0;
	memset(g->con_civ, 0, sizeof g->con_civ);
}
