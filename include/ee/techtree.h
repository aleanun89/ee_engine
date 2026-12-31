/* SPDX-License-Identifier: GPL-3.0-only */
/* Arbol tecnologico del juego: lectura de db/dbtechtree.dat.
 *
 * Formato medido con bytes reales (juego base y The Art of Conquest) y
 * contrastado con el esquema del DB Editor:
 *
 * El fichero tiene un bloque por epoca (14 en el juego base, 15 en AoC).
 * Cada bloque empieza con un u32 (numero de filas - 1), le sigue la fila de
 * la epoca (la primera del bloque) y despues las filas de tecnologia de esa
 * epoca. Cada fila mide 268 bytes en el juego base y 272 en AoC:
 *
 *   0..99   nombre (latin-1, terminado en 0 si cabe)
 *   100     u32  numero de secuencia
 *   104     u32  ID de tecnologia (en las filas de epoca es el indice 0..n-1)
 *   108     u32  epoca inicial
 *   112     u32  ultima epoca disponible (inclusiva; el numero de epocas es "siempre")
 *   116     u32  evento (indice en dbevents.dat; -1 si no hay)
 *   120     s32  desconocido (0, o -1 en muchos edificios)
 *   124     u32  coste en madera
 *   128     u32  coste en piedra
 *   132     u32  desconocido (solo vale 100000 en dos filas especiales)
 *   136     u32  coste en oro
 *   140     u32  sin usar (siempre 0)
 *   144     u32  coste en hierro
 *   148     u32  coste en comida
 *   152     u32  tiempo de construccion/investigacion (valor bruto)
 *   156     u32  tecnologia prerequisito (ID de +104; 0 o -1 si no hay)
 *   160     u32  poder prerequisito (AoC; 0 o -1 si no hay)
 *   164     u32  desconocido (0 en el juego base; -1 en Epoch Space de AoC)
 *   168     u32  desconocido (0 en el juego base; -1 en Epoch Space de AoC)
 *   172     u32  ID de objeto en dbobjects.dat (-1 o 0 si no hay)
 *   176     u32  indice de boton en dbbuttons.dat
 *   180     u32  banderas de objeto; el bit 0 es "es objeto"
 *   184     u32  ID de texto/idioma
 *   188     u32  tipo de tecnologia (EE_TECH_TYPE_*)
 *   192     u32  4 en las filas de epoca, 0 en el resto
 *   196     u32  sin usar (0)
 *   200     u32  sin usar (0)
 *   204     u32  calamidad (indice en dbcalamity.dat; 0 si no hay)
 *   208     u32  atajo (indice en dbuihotkey.dat; -1 si no hay)
 *   212..224    enteros sin interpretar (0 salvo dos filas con valores raros)
 *   228..240    4 flotantes (1.0 por defecto; factores de coste sin interpretar)
 *   244..247    4 bytes de banderas: bit 0 = investigable en disparadores del
 *               editor; bit 1 = solo en escenarios; bits 2..3 sin interpretar
 *   a partir de 248, desplazado 4 bytes en AoC (272 bytes de fila):
 *     numero de epoca (1..n, solo filas de epoca)     base +248 / AoC +252
 *     edificios para avanzar de epoca (2 en las de epoca) base +252 / AoC +256;
 *                    cuales cuentan, en ee/reglas-epoca.h
 *     ID inicial del rango de la epoca (1000*k)       base +256 / AoC +260
 *     ultimo constructor (copia del ultimo de la lista) base +260 / AoC +264
 *     numero de constructores                         base +264 / AoC +268
 *     lista de IDs de objeto que construyen/investigan  base +268 / AoC +272
 *
 * Las filas con nombre vacio son huecos de numeracion y se descartan.
 *
 * La epoca final cuenta: de las filas del juego base hay diez (el canon de bronce,
 * el dragon, el Leopard y sus mejoras) que empiezan y acaban en la misma epoca, y
 * sin contarla no se podrian usar nunca.
 *
 * Efectos: el evento de la fila (+116) es la posicion de un registro de
 * db/dbevents.dat (nombre de 100 bytes, numero, cuantos efectos y sus indices) y
 * cada efecto es una fila de db/dbeffects.dat (68 bytes; 88 en AoC): +12 valor que
 * se suma, +16 parte que se suma, +20 objeto, +24 objeto de destino, +28 conjunto
 * de dbunitset.dat, +32 tipo, +40 tecnologia, +44 atributo y +56 fila de
 * dbareaeffect.dat.
 * La lista de constructores ("parents") da los edificios que ofrecen la
 * tecnologia: por ejemplo, las epocas se avanzan en Town Center (35) o
 * Capitol (41) y Farm la construyen Citizen (32) y Female Citizen (480).
 */
#ifndef EE_TECHTREE_H
#define EE_TECHTREE_H

#include <stddef.h>
#include <stdint.h>

#include "ee/economy.h"
#include "ee/ssa.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EE_TECHTREE_MAX_EPOCHS 16
#define EE_TECHTREE_NAME_MAX 100
#define EE_TECHTREE_RESOURCES 7

/* Tipo de tecnologia (campo TechType de +188). */
enum {
	EE_TECH_TYPE_IMPROVEMENT = 0,      /* mejora de civilizacion */
	EE_TECH_TYPE_OBJECT = 1,           /* permite crear/construir un objeto */
	EE_TECH_TYPE_EPOCH = 2,            /* permite avanzar de epoca */
	EE_TECH_TYPE_REPLACE = 3,          /* sustituye un objeto por otro */
	EE_TECH_TYPE_WONDER = 4,           /* permite construir una maravilla */
	EE_TECH_TYPE_CALAMITY = 5,         /* permite lanzar una calamidad */
	EE_TECH_TYPE_WALL = 6,             /* permite construir murallas */
	EE_TECH_TYPE_UPGRADE = 7,          /* mejora una clase de objetos */
	EE_TECH_TYPE_UNKNOWN = 8,          /* desconocido */
	EE_TECH_TYPE_GARRISON_UPGRADE = 9  /* mejora un objeto concreto */
};

/* Tipo de efecto (+32 de dbeffects.dat); los demas no cambian las reglas o no estan
 * identificados. */
enum {
	EE_EFFECT_ATTRIBUTE = 2, /* cambia un atributo de un objeto o de un conjunto */
	EE_EFFECT_GRAPHIC = 6,
	EE_EFFECT_ENABLE = 8,    /* ofrece otra fila: coincide con su prerequisito */
	EE_EFFECT_RETIRE = 9,    /* deja de ofrecer otra fila */
	EE_EFFECT_CONVERT = 19   /* los objetos de un tipo pasan a ser de otro */
};

/* Atributo que cambia un EE_EFFECT_ATTRIBUTE (+44). El 6, el 9 y el 40 cuadran con el
 * nombre de sus tecnologias; que el 1 es el ataque es una suposicion. */
enum {
	EE_ATTRIBUTE_ATTACK = 1,
	EE_ATTRIBUTE_SIGHT = 4,
	EE_ATTRIBUTE_HIT_POINTS = 6,
	EE_ATTRIBUTE_VELOCITY = 9,
	/* Milisegundos por unidad recolectada: todas restan una parte del valor inicial. Cada
	 * numero cuadra con el nombre de sus tecnologias; el 31 y el 32 van siempre juntos, en
	 * las de caza y forraje, y cual es cual no se sabe. */
	EE_ATTRIBUTE_GATHER_WOOD = 26,
	EE_ATTRIBUTE_GATHER_STONE = 27,
	EE_ATTRIBUTE_GATHER_GOLD = 28,
	EE_ATTRIBUTE_GATHER_IRON = 29,
	EE_ATTRIBUTE_GATHER_HUNT = 31,
	EE_ATTRIBUTE_GATHER_FORAGE = 32,
	EE_ATTRIBUTE_GATHER_FARM = 33,
	/* Rebaja de la comision de los envios, en tanto por uno. Solo lo cambia la Ley comercial,
	 * que resta 0,25 y dice "-50 %": de ahi sale que sin ella es del 50 %. */
	EE_ATTRIBUTE_COMISION = 38,
	EE_ATTRIBUTE_AREA = 40
};

typedef struct {
	uint32_t type;      /* EE_EFFECT_* u otro */
	uint32_t object;    /* 0 si no hay */
	uint32_t target;    /* objeto en el que se convierte; 0 si no hay */
	uint32_t set;       /* conjunto de dbunitset.dat; 0 si no hay */
	uint32_t tech;      /* tecnologia que ofrece o retira; 0 si no hay */
	uint32_t attribute; /* EE_ATTRIBUTE_* u otro */
	uint32_t area;      /* fila de dbareaeffect.dat del EE_ATTRIBUTE_AREA */
	float absolute, relative;
} ee_tech_effect;

typedef struct {
	uint32_t tech_id;         /* ID de tecnologia (+104) */
	uint32_t seq_number;      /* numero de secuencia (+100) */
	char name[EE_TECHTREE_NAME_MAX + 1];
	unsigned epoch;           /* grupo/epoca del fichero (0..n_epochs-1) */
	unsigned start_epoch;     /* primera epoca disponible (+108) */
	unsigned end_epoch;       /* ultima epoca disponible (+112) */
	uint32_t tech_type;       /* EE_TECH_TYPE_* (+188) */
	/* Coste por indice EE_RESOURCE_*: comida, madera, piedra, oro e hierro.
	 * Los indices EE_RESOURCE_NONE y EE_RESOURCE_ALL quedan a cero. */
	uint32_t cost[EE_TECHTREE_RESOURCES];
	uint32_t build_time;      /* valor bruto de +152; sin calibrar en ms */
	uint32_t requires_tech;   /* ID de tecnologia prerequisito (+156); 0 si no hay */
	uint32_t requires_power;  /* poder prerequisito (+160); 0 si no hay */
	uint32_t object_id;       /* objeto de dbobjects.dat (+172); 0 si no hay */
	uint32_t button_id;       /* indice de boton en dbbuttons.dat (+176) */
	uint32_t is_object;       /* bit 0 de +180: la fila crea un objeto */
	uint32_t object_flags;    /* valor bruto de +180 */
	uint32_t language_id;     /* ID de texto/idioma (+184) */
	uint32_t event_id;        /* indice de dbevents.dat (+116); -1 si no hay */
	uint32_t calamity_id;     /* indice de dbcalamity.dat (+204); 0 si no hay */
	uint32_t hotkey_id;       /* indice de dbuihotkey.dat (+208); -1 si no hay */
	float cost_factor[4];     /* factores de +228..+240; 1.0 por defecto */
	uint32_t flags;           /* 4 bytes de banderas de +244 */
	unsigned epoch_number;    /* numero de epoca 1..n (solo filas de epoca) */
	uint32_t epoch_min_id;    /* ID inicial del rango de la epoca (solo epocas) */
	uint32_t advance_buildings; /* edificios para avanzar (solo filas de epoca) */
	const uint32_t *builders; /* IDs de objeto que construyen/investigan la fila */
	uint32_t n_builders;
	const ee_tech_effect *effects; /* los de su evento; NULL si no hay */
	uint32_t n_effects;
} ee_tech_node;

typedef struct {
	uint32_t tech_id;         /* ID de la fila de epoca (0..n_epochs-1) */
	char name[EE_TECHTREE_NAME_MAX + 1];
	unsigned epoch_number;    /* 1..n */
	uint32_t min_tech_id;     /* ID inicial del rango de la epoca */
	uint32_t advance_buildings;
	size_t node_index;        /* indice en db->nodes de la fila de epoca */
} ee_tech_epoch;

typedef struct {
	ee_tech_node *nodes;
	size_t n_nodes;
	ee_tech_epoch *epochs;
	size_t n_epochs;
	uint32_t *builder_ids;
	size_t n_builder_ids;
	ee_tech_effect *effects;
	size_t n_effects;
	int aoc_layout; /* 1 si el fichero tenia la disposicion de AoC */
} ee_techtree_db;

/* Carga db/dbtechtree.dat del archivo SSA (juego base o AoC) y, si estan, los efectos
 * de sus eventos. */
int ee_techtree_load(ee_ssa *archive, ee_techtree_db *out);
void ee_techtree_free(ee_techtree_db *db);

/* Busca una fila por su ID de tecnologia (+104). Las filas de epoca usan
 * los IDs 0..n_epochs-1; el resto empiezan en 1000. */
const ee_tech_node *ee_techtree_get(const ee_techtree_db *db, uint32_t tech_id);

/* ID de tecnologia mas alto del arbol; 0 si no hay nodos. Sirve para
 * dimensionar tablas por ID (por ejemplo, las tecnologias investigadas). */
uint32_t ee_techtree_max_id(const ee_techtree_db *db);

/* Busca la fila ligada a un objeto de dbobjects.dat (+172). */
const ee_tech_node *ee_techtree_for_object(const ee_techtree_db *db,
		uint32_t object_id);

/* Datos de una epoca (indice 0..n_epochs-1) y su fila de tecnologia. */
const ee_tech_epoch *ee_techtree_epoch(const ee_techtree_db *db, unsigned epoch);
const ee_tech_node *ee_techtree_epoch_node(const ee_techtree_db *db,
		unsigned epoch);

/* 1 si la fila esta disponible en la epoca (start <= epoch <= end). */
int ee_tech_available_in_epoch(const ee_tech_node *node, unsigned epoch);

/* Tipos que el motor puede ofrecer como investigacion: mejora (0), reemplazo
 * (3), mejora de clase (7) y mejora de objeto (9). Las epocas (2) se tratan
 * aparte. */
int ee_tech_type_is_research(uint32_t tech_type);
int ee_tech_node_is_research(const ee_tech_node *node);

/* 1 si el objeto `builder_object_id` aparece en la lista de constructores. */
int ee_tech_node_can_be_offered(const ee_tech_node *node,
		uint32_t builder_object_id);

/* 1 si `stock` (indices EE_RESOURCE_*, como las reservas de skirmish) cubre
 * todos los costes de la fila. */
int ee_tech_node_affordable(const ee_tech_node *node,
		const float stock[EE_TECHTREE_RESOURCES]);

/* Escribe hasta `max` punteros a las filas que ofrece el objeto indicado y
 * devuelve cuantas ha escrito. */
size_t ee_techtree_nodes_of_builder(const ee_techtree_db *db,
		uint32_t builder_object_id, const ee_tech_node **out, size_t max);

/* Escribe hasta `max` punteros a las filas cuyo prerequisito (+156) es
 * `tech_id` (objetos y mejoras que desbloquea) y devuelve cuantas ha escrito. */
size_t ee_techtree_unlocked_by(const ee_techtree_db *db, uint32_t tech_id,
		const ee_tech_node **out, size_t max);

const char *ee_techtree_type_name(uint32_t tech_type);

#ifdef __cplusplus
}
#endif

#endif /* EE_TECHTREE_H */
