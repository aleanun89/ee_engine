/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: datos de la religion.
 *
 * Lee de los archivos del juego (base y The Art of Conquest) lo que usan las zonas
 * protegidas (ee/zonas.h), las conversiones (ee/conversion.h) y las calamidades de los
 * profetas (ee/calamidades.h). Donde esta cada campo y como se ha comprobado:
 * docs/RELIGION.md. Distancias en celdas del marco del juego.
 */
#ifndef EE_RELIGION_H
#define EE_RELIGION_H

#include <stddef.h>
#include <stdint.h>

#include "ee/economy.h"
#include "ee/ssa.h"
#include "ee/techtree.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EE_SACERDOTE_ID 1u
#define EE_PROFETA_ID 216u
#define EE_TEMPLO_ID 39u
#define EE_UNIVERSIDAD_ID 60u
#define EE_TORRE_SACERDOTES_ID 752u /* solo en la expansion */

/* Tipo de una fila de dbareaeffect.dat (+108). */
#define EE_AREA_TEMPLO 3u
#define EE_AREA_UNIVERSIDAD 4u

/* Atributos de dbeffects.dat (+44) de la religion; el 40 es EE_ATTRIBUTE_AREA. Cuadran con
 * los textos de sus tecnologias en Language.dll. */
enum {
	EE_ATRIBUTO_ALCANCE = 3,
	EE_ATRIBUTO_CONVIERTE_SACERDOTES = 36,
	EE_ATRIBUTO_CONVIERTE_EDIFICIOS = 37,
	EE_ATRIBUTO_RECARGA = 41
};

/* Las seis calamidades de los profetas y, detras, las habilidades de los robots, que van en
 * la misma tabla del juego (docs/ROBOTS.md). La lluvia de meteoritos de la expansion solo da a
 * las naves espaciales, que la partida no tiene. */
enum {
	EE_CAL_TERREMOTO = 0,
	EE_CAL_HURACAN,
	EE_CAL_PESTE,
	EE_CAL_MALARIA,
	EE_CAL_VOLCAN,
	EE_CAL_FUEGO,
	EE_CAL_DE_PROFETA, /* cuantas son */
	EE_CAL_ESCUDO = EE_CAL_DE_PROFETA, /* Apolo */
	EE_CAL_PULSO,
	EE_CAL_SALTO,                      /* Hades */
	EE_CAL_TELETRANSPORTE,
	EE_CAL_RESONADOR,                  /* Tempestad */
	EE_CAL_TORMENTA,
	EE_CAL_VIRUS,                      /* Hades */
	EE_CAL_DE_ROBOT, /* hasta aqui */
	/* el grito de guerra de los estrategas, que llega mas lejos con los de epocas mas tardias */
	EE_CAL_GRITO_7 = EE_CAL_DE_ROBOT,
	EE_CAL_GRITO_8,
	EE_CAL_GRITO_9,
	EE_CAL_TIPOS
};

/* Como se apunta (+136): 2 en las que piden un sitio y 3 en las que piden una victima. */
enum { EE_CAL_APUNTA_SITIO = 2, EE_CAL_APUNTA_BLANCO = 3 };

/* Fila de dbcalamity.dat. De `param` y `factor` no se sabe el significado con seguridad. */
typedef struct {
	uint32_t fila;
	char nombre[101];
	float alcance;        /* +120; 0 en las de los profetas, que usan el suyo */
	uint32_t apunta;      /* +136 */
	uint32_t duracion_ms; /* +140 */
	uint32_t objeto;      /* +176: lo que crea en el mapa, o 0 */
	uint32_t param[6];    /* +180..+200 */
	float factor[4];      /* +100..+112 */
	uint32_t coste;       /* +220: poder que gasta */
	uint32_t conjunto;    /* +224: a quien, de dbunitset.dat */
	uint32_t texto;       /* +228: su nombre en Language.dll */
} ee_calamidad_fila;

typedef struct {
	uint32_t fila;     /* +104 */
	uint32_t tipo;     /* EE_AREA_TEMPLO o EE_AREA_UNIVERSIDAD */
	uint32_t conjunto; /* +120 */
	float radio;       /* +156 */
} ee_area_sagrada;

/* Que es un objeto para la religion. */
enum {
	EE_RASGO_CONVERTIBLE = 1, /* su familia no tiene un 0 contra los sacerdotes */
	EE_RASGO_RELIGIOSO = 2,   /* sacerdote o profeta */
	EE_RASGO_HEROE = 4,
	EE_RASGO_BARCO = 8,
	EE_RASGO_EDIFICIO = 16,   /* conjunto 101, con torres y murallas */
	EE_RASGO_MARAVILLA = 32,
	EE_RASGO_PROFETA = 64,    /* lanza calamidades */
	EE_RASGO_ROBOT = 128,     /* tiene alguna habilidad de los robots */
	EE_RASGO_ASIMILA = 256,   /* Poseidon: convierte robots */
	EE_RASGO_ASIMILABLE = 512, /* y a estos */
	/* convierte sin ser de los religiosos: la torre de sacerdotes y los cruzados */
	EE_RASGO_CONVIERTE = 1024
};

typedef struct {
	unsigned rasgos;      /* EE_RASGO_* */
	unsigned afecta;      /* un bit por EE_CAL_* que le hace algo */
	unsigned lanza;       /* y por cada una que puede lanzar, segun el arbol */
	uint32_t area;        /* +752 si es una zona sagrada, o 0 */
	float poder, recarga; /* +904, lo mas que acumula, y +908, lo que gana por segundo */
	float convierte;      /* +916 en segundos: lo que tarda en convertir; 0 si no puede */
	float alcance;        /* +924, en los que convierten sin ser religiosos: hasta donde */
} ee_religion_objeto;

typedef struct {
	ee_religion_objeto *objetos; /* por ID */
	uint32_t n_objetos;
	ee_area_sagrada *areas;
	uint32_t n_areas;
	ee_calamidad_fila calamidad[EE_CAL_TIPOS];
} ee_religion_db;

/* 0 si estan los datos y tienen la forma medida. Aqui `eco` ya esta cargada. */
int ee_religion_load(ee_ssa *archivo, const ee_economy_db *eco, const ee_techtree_db *arbol,
		ee_religion_db *out);
void ee_religion_free(ee_religion_db *db);

/* Nunca NULL: lo que no existe no tiene ningun rasgo. */
const ee_religion_objeto *ee_religion_get(const ee_religion_db *db, uint32_t objeto);
const ee_area_sagrada *ee_religion_area(const ee_religion_db *db, uint32_t fila);

/* Lo que suman las tecnologias investigadas a un objeto. */
typedef struct {
	float alcance, recarga;
	uint32_t area;   /* la fila que sustituye a la suya, o 0 */
	int religiosos;  /* puede convertir sacerdotes y profetas */
	int edificios;   /* puede convertir edificios */
} ee_religion_mejora;

/* Suma un efecto que ya se sabe que cambia al objeto. 1 si es de los de aqui. */
int ee_religion_suma(ee_religion_mejora *m, const ee_tech_effect *e);
/* Todas las del objeto. `investigadas` tiene un byte por ID de tecnologia, con el bit 0 en
 * las que ya tiene, como `researched` en la partida. */
void ee_religion_mejoras(const ee_economy_db *eco, const ee_techtree_db *arbol,
		const unsigned char *investigadas, size_t n, uint32_t objeto, ee_religion_mejora *out);

/* El poder que tiene tras `dt` segundos. Se empieza sin nada (valor propio). */
float ee_religion_recarga(const ee_religion_objeto *o, const ee_religion_mejora *m, float poder,
		float dt);

#ifdef __cplusplus
}
#endif

#endif /* EE_RELIGION_H */
