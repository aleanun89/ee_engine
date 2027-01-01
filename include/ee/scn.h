/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: escenarios .scn.
 *
 * Un .scn es un archivo con una cabecera de texto y, incrustados, varios
 * bloques comprimidos con PKWARE DCL (los mismos "PK01" que usa el .ssa), que
 * el descompresor propio extrae sin problema.
 *
 * Cabecera comprobada con los escenarios de la campana de aprendizaje:
 *
 *   0x00  u32  tamano del resto del archivo (tamano total - 4)
 *         u32  longitud + nombre del escenario, terminado en 0
 *         u32  longitud + descripcion, terminada en 0
 *         u32  0
 *         u32  231
 *         u32  longitud + bloque de nombres (civilizaciones y jugadores)
 *         ...  fecha, registros de jugador y textos (sin interpretar)
 *
 * Bloques (segun su posicion en el archivo):
 *
 *   1  terreno: cabecera de 12 bytes (ancho, alto, version 17), la capa de
 *      alturas y la capa de tipos de terreno (vease ee_scn_terrain)
 *   2  disparadores, en texto
 *   3.. pequenos, sin identificar
 *   el mayor: mundo y jugadores (574 registros de 77 bytes, la cadena
 *      "World", la lista de elementos y, despues, un bloque por jugador con la
 *      misma tabla de objetos y la cola de sus unidades y edificios)
 *
 * Todo lo demas esta sin identificar; vease docs/FORMATOS.md.
 */
#ifndef EE_SCN_H
#define EE_SCN_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EE_SCN_MAX_BLOCKS 16
#define EE_SCN_MAX_OBJETOS 1400000 /* del mapa: arboles, minas, adornos... */
#define EE_SCN_TEXT_MAX 512
#define EE_SCN_NAMES_MAX 2048
#define EE_SCN_MAX_PLAYERS 16
#define EE_SCN_PLAYER_NAME_MAX 64

/* Tamano de un registro del bloque del terreno. */
#define EE_SCN_RECORD 44u
/* Campos de 4 bytes de un registro del terreno. */
#define EE_SCN_RECORD_FIELDS 11u
/* Bytes que ocupa un registro de objeto de una cola de jugador desde su
 * inicio hasta el final de la matriz de transformacion. */
#define EE_SCN_OBJECT_MIN 0x75u

typedef struct {
	size_t offset; /* posicion del bloque PK01 dentro del .scn */
	void *data;    /* contenido descomprimido; NULL si no se pudo */
	size_t size;   /* bytes descomprimidos */
} ee_scn_block;

typedef struct {
	uint32_t declared_size; /* tamano total del archivo - 4 */
	char name[EE_SCN_TEXT_MAX];
	char description[EE_SCN_TEXT_MAX];
	uint32_t marker;                   /* 231 en los escenarios revisados */
	char names[EE_SCN_NAMES_MAX];      /* civilizaciones y jugadores */
	size_t header_size;                /* bytes de cabecera leidos */

	ee_scn_block block[EE_SCN_MAX_BLOCKS];
	int n_blocks; /* bloques PK01 descomprimidos */
	int n_failed; /* bloques PK01 que no se pudieron descomprimir */
} ee_scn;

/* Lee la cabecera y extrae los bloques incrustados. 0 si va bien. */
int ee_scn_load(const void *data, size_t size, ee_scn *out);

void ee_scn_free(ee_scn *s);

/* Terreno: el primer bloque del escenario.
 *
 * El mapa del juego es un rombo en su propio marco (X, Y), y la rejilla de
 * ancho x alto del bloque es el rectangulo que lo envuelve, girado 45 grados:
 *
 *     X = x - y + alto + 0,5        Y = x + y + 0,5
 *     x = (X + Y - alto - 1) / 2    y = (Y - X + alto) / 2
 *
 * Las dos capas del bloque se guardan en orden de filas del rombo: Y
 * ascendente y, dentro de cada fila, X ascendente. En la semirrejilla de la
 * rejilla (puntos (i, j) con 0 <= i <= 2*ancho y 0 <= j <= 2*alto, donde el
 * punto (i, j) esta en (i/2, j/2) de la rejilla):
 *
 *   - la capa 1 guarda la altura del terreno en los vertices del rombo, que
 *     son los puntos con i + j impar (los puntos medios de las aristas de la
 *     rejilla): (ancho+1)*(alto+1) + ancho*alto - 1 registros de 44 bytes, con
 *     la altura en el campo 0;
 *   - la capa 2 guarda el tipo de terreno, un valor de 16 bits por vertice del
 *     rombo y en el mismo orden que las alturas (docs/FORMATOS.md).
 *
 * La superficie del juego es la interpolacion bilineal de la rejilla del
 * rombo: en el marco (u, v) = (x + y, x - y) las muestras caen en los puntos
 * (u, v) semienteros y cada celda del rombo es el cuadrado unidad que los
 * rodea. Comprobado con la z de los registros de jugador de seis escenarios. */
typedef struct {
	uint32_t width;
	uint32_t height;
	uint32_t version;
	const unsigned char *records; /* primer registro de la capa 1 */
	size_t n_records;             /* registros completos de 44 bytes */
	size_t n_cells;               /* width * height */
	size_t n_samples;             /* vertices del rombo (capa 1) */
	size_t layer2;                /* registro donde empieza la segunda capa */
	size_t n_layer2;              /* registros de la segunda capa */

	/* Segunda capa: un valor de 16 bits por vertice del rombo. El byte bajo
	 * es el tipo de terreno; en el alto, el bit 0 es "bajo el agua" y los bits
	 * 1 a 4 marcan la orilla. `types` es NULL si la capa no cabe en el bloque. */
	const unsigned char *types;
	size_t n_types; /* celdas del rombo (capa 2) */
} ee_scn_terrain;

#define EE_SCN_OWNER_NEUTRAL 0x0101u /* peces, animales y objetos de ambiente */

/* Instancia de un objeto colocado reconocida en el bloque mundo. Las
 * coordenadas y el campo auxiliar se conservan en sus unidades binarias. */
typedef struct {
	uint32_t object_id; /* indice en dbobjects.dat */
	uint32_t subtype_raw; /* campo u32 en +9: 300 o 400 (base), 500 (expansion) */
	uint16_t owner_raw; /* campo candidato a propietario/jugador; EE_SCN_OWNER_NEUTRAL */
	uint32_t x_raw; /* X del marco del juego */
	uint32_t y_raw; /* Y del marco del juego */
	uint32_t auxiliary_raw;
	uint16_t id_offset; /* posicion del ID dentro del registro: 17, 21, 25, ... */
	uint32_t group_size; /* elementos del grupo que abre el registro; 0 si no abre grupo */
	size_t offset; /* posicion del registro dentro del bloque mundo */
} ee_scn_object_placement;

typedef ee_scn_object_placement ee_scn_palm_tree;

/* Unidad o edificio de un jugador, leido de su cola del bloque mundo. */
typedef struct {
	uint32_t object_id; /* indice en dbobjects.dat */
	uint32_t player;    /* 1..EE_SCN_MAX_PLAYERS */
	uint32_t counter;   /* campo u32 en +0x00 */
	uint32_t cell_a;    /* celda de la huella en el marco del juego */
	uint32_t cell_b;
	uint32_t serial;    /* numero de serie de la unidad */
	float x, y, z;      /* posicion en el marco del juego */
	float rot[9];       /* matriz de rotacion 3x3 por filas */
	size_t offset;      /* posicion del registro dentro de la cola del jugador */
} ee_scn_player_object;

/* Jugador del bloque mundo: nombre y cola de objetos. */
typedef struct {
	uint32_t player; /* 1..EE_SCN_MAX_PLAYERS */
	char name[EE_SCN_PLAYER_NAME_MAX];
	size_t queue_offset; /* inicio de la cola dentro del bloque mundo */
	size_t queue_size;
	uint32_t n_objects; /* registros de objeto reconocidos en la cola */
} ee_scn_player;

/* 0 si el escenario tiene bloque de terreno con la disposicion esperada. */
int ee_scn_get_terrain(const ee_scn *s, ee_scn_terrain *t);

/* Campo `campo` (0..10) de un registro del terreno, leido por bytes porque los
 * datos no estan alineados. */
uint32_t ee_scn_u32(const unsigned char *rec, size_t campo);
float ee_scn_f32(const unsigned char *rec, size_t campo);

/* Altura del vertice del rombo en el punto (i, j) de la semirrejilla (i + j
 * impar) y tipo de terreno de la celda del rombo en el punto (i, j) (i + j
 * par). Escriben 1 en *ok si el punto esta en el bloque y 0 si no. */
float ee_scn_sample_height(const ee_scn_terrain *t, size_t i, size_t j, int *ok);
uint16_t ee_scn_sample_type(const ee_scn_terrain *t, size_t i, size_t j, int *ok);

/* Tipo de terreno de la celda del rombo que contiene el punto (x, y) de la rejilla. Las
 * coordenadas se recortan al rectangulo del mapa. */
uint16_t ee_scn_type_at(const ee_scn_terrain *t, float x, float y, int *ok);

/* Altura de un vertice (0..(width+1)*(height+1)-1) o del centro de una celda
 * (0..width*height-1) de la rejilla: la media de los vertices del rombo que lo
 * rodean, que es la superficie del juego en ese punto. */
float ee_scn_cell_height(const ee_scn_terrain *t, size_t celda);
float ee_scn_vertex_height(const ee_scn_terrain *t, size_t vertice);

/* Altura del terreno en el punto (x, y) de la rejilla, interpolando la rejilla
 * del rombo. Las coordenadas se recortan al rectangulo del mapa. */
float ee_scn_height_at(const ee_scn_terrain *t, float x, float y);

/* Tipo de terreno de una celda o de un vertice de la rejilla: el valor de 16
 * bits entero, su byte bajo (identificador) o su byte alto (valor secundario).
 * Devuelven 0 si la segunda capa no esta disponible. */
uint16_t ee_scn_cell_type(const ee_scn_terrain *t, size_t celda);
uint16_t ee_scn_vertex_type(const ee_scn_terrain *t, size_t vertice);
unsigned ee_scn_type_id(uint16_t tipo);
/* Lo pone src/mapgen.c en las celdas de risco que cortan el paso. Los escenarios no traen
 * nunca ese bit: en ellos los riscos se suben, como hasta ahora. */
#define EE_SCN_CORTA 0x2000u
unsigned ee_scn_type_var(uint16_t tipo);

/* Marco del juego (X, Y) y rejilla del .scn (x, y). Un objeto guardado en la
 * celda (X, Y) del rombo esta en el centro de esa celda, es decir en
 * (X + 0,5, Y + 0,5) del marco del juego. */
void ee_scn_world_to_cell(const ee_scn_terrain *t, float mundo_x, float mundo_y, float *x,
		float *y);
void ee_scn_cell_to_world(const ee_scn_terrain *t, float x, float y, float *mundo_x,
		float *mundo_y);

/* Extrae registros de palmeras reconocidos en el bloque mundo. La memoria de
 * `trees` pertenece al llamante. Devuelve tambien el contador global declarado
 * por el bloque (que incluye elementos aun no interpretados). */
int ee_scn_get_palm_trees(const ee_scn *s, ee_scn_palm_tree **trees, size_t *n_trees,
		uint32_t *n_world_elements);
/* Extrae del bloque mundo las instancias con firma 0x301 y subtipo conocido
 * (300 y 400 en el juego base, 500 en la expansion). El bloque se reconoce por
 * la forma de su tabla de objetos y por la cola "World", no por un numero fijo
 * de registros. La memoria de `objects` pertenece al llamante. Devuelve tambien
 * el contador global declarado por el bloque (que incluye elementos aun no
 * interpretados). */
int ee_scn_get_object_placements(const ee_scn *s, ee_scn_object_placement **objects,
		size_t *n_objects, uint32_t *n_world_elements);

/* Todos los objetos del bloque mundo, tambien los que ee_scn_get_object_placements se deja. Esa
 * toma la marca de recurso por la cabecera del elemento, pero va DETRAS del ID y es del mismo
 * objeto: 1 y la clase de recurso (2 comida ... 6 hierro; 0, ninguno), 1.0f y la cantidad. Como
 * solo reconoce la de madera, pierde lo que va detras de algo que no es un arbol, sobre todo minas
 * y adornos. Aqui `subtype_raw` es la cantidad que queda, `id_offset` 0 y `offset`, el del ID.
 * Los de EE_SCN_OWNER_NEUTRAL son unidades del mundo (ee_scn_get_units), salvo los peces. La usan
 * las misiones y las escaramuzas. */
int ee_scn_get_map_objects(const ee_scn *s, ee_scn_object_placement **objects, size_t *n_objects);
const char *ee_scn_palm_tree_name(uint32_t object_id);

/* Jugadores del bloque mundo (hasta `max_players`). Devuelve 0 si el bloque se
 * reconoce; *n_players es el numero de jugadores encontrados. */
int ee_scn_get_players(const ee_scn *s, ee_scn_player *players, int max_players, int *n_players);

/* Unidades y edificios de los jugadores del bloque mundo. Un registro se
 * reconoce por el marcador u16 0x0101 en +0x08, un ID de objeto presente en la
 * tabla del bloque en +0x04, el byte de jugador en +0x15 y una matriz de
 * transformacion ortonormal en +0x45. La memoria de `objects` pertenece al
 * llamante. */
int ee_scn_get_player_objects(const ee_scn *s, ee_scn_player_object **objects,
		size_t *n_objects);

/* Relacion inicial de un jugador con otro, tal como la guarda el escenario. En los 63 de
 * campana medidos no hay mas valores, y siempre es la misma en los dos sentidos. */
#define EE_SCN_ALIADO 0u
#define EE_SCN_ENEMIGO 1u

/* Lo que el escenario dice del bando de un jugador. */
typedef struct {
	uint32_t player; /* 1..EE_SCN_MAX_PLAYERS */
	char name[EE_SCN_PLAYER_NAME_MAX]; /* entero y en latin-1, a diferencia de ee_scn_player */
	float color[3];  /* rojo, verde y azul, de 0 a 1: el de una fila de dbcolortable.dat */
	/* con cada jugador, por su numero; el 0 es el mundo. Consigo mismo, EE_SCN_ALIADO */
	unsigned char relacion[EE_SCN_MAX_PLAYERS + 1];
	uint32_t n_objects; /* unidades y edificios suyos en el mapa */
	int epoca_plan; /* la ultima del plan de su IA, desde 0; -1 sin plan, como el jugador 1 */
} ee_scn_bando;

/* Nombre, color y alianzas de los jugadores. Devuelve 0 si se han reconocido los de todos y
 * las relaciones cuadran en los dos sentidos; si no, -1 y *n_bandos queda a 0. Los mapas
 * aleatorios propios no los traen. */
int ee_scn_get_bandos(const ee_scn *s, ee_scn_bando *bandos, int max_bandos, int *n_bandos);

#define EE_SCN_DENTRO_MAX 24

/* Entidad de un jugador o del mundo (jugador 0: animales, cofres, monumentos y marcadores de
 * camara), incluidos los transportes con carga y los que empiezan fuera del mapa. */
typedef struct {
	ee_scn_player_object o; /* fuera del mapa, con la posicion a cero */
	int fuera;
	uint32_t n_dentro; /* las que lleva, y sus referencias: serie y jugador en el byte alto */
	uint32_t dentro[EE_SCN_DENTRO_MAX];
} ee_scn_unidad;

/* Todas las entidades del escenario. Los arboles y los recursos van en
 * ee_scn_get_object_placements, que da su numero de serie en `auxiliary_raw`. La memoria es
 * del llamante. */
int ee_scn_get_units(const ee_scn *s, ee_scn_unidad **unidades, size_t *n_unidades);

#define EE_SCN_TECNOLOGIAS_MAX 1200

/* Marcas de una tecnologia en el estado inicial (docs/FORMATOS.md). */
#define EE_SCN_TEC_HECHA 1u     /* ya investigada */
#define EE_SCN_TEC_B 2u         /* sin identificar */
#define EE_SCN_TEC_RETIRADA 4u  /* el escenario no la deja */

/* Con que empieza un jugador: epocas (desde 0), recursos en el orden comida, madera, piedra,
 * oro y hierro, y las tecnologias. */
typedef struct {
	uint32_t player; /* 1..EE_SCN_MAX_PLAYERS */
	uint32_t n_epocas; /* 14 en el juego base y 15 en la expansion */
	uint32_t epoca, epoca_inicial, epoca_final;
	int32_t ajuste_poblacion; /* sumado al tope de poblacion; sin confirmar */
	uint32_t recursos[5];
	uint32_t n_tecnologias;
	struct {
		uint32_t id;
		unsigned char marcas;
	} tecnologias[EE_SCN_TECNOLOGIAS_MAX];
} ee_scn_inicio;

/* Estado inicial de cada jugador. Devuelve 0 solo si se reconoce el de todos y en un unico
 * sitio de su cola. */
int ee_scn_get_inicio(const ee_scn *s, ee_scn_inicio *inicio, int max_inicio, int *n_inicio);

/* Limite de unidades de toda la partida, del bloque de opciones que va detras del mundo; 0 si no
 * se reconoce. */
uint32_t ee_scn_get_limite(const ee_scn *s);

#ifdef __cplusplus
}
#endif

#endif /* EE_SCN_H */
