/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: mapas aleatorios propios.
 *
 * El resultado es un ee_scn normal, con el bloque del terreno y el bloque mundo
 * montados en memoria con la disposicion de docs/FORMATOS.md: el resto del motor
 * lo lee con las mismas funciones que un .scn cargado del disco.
 *
 * Todo mapa trae un sitio de inicio por jugador donde ee_sk_start_team pone las
 * capitales (con dos, en 0,25 y 0,75 del ancho y a media altura; con mas, donde diga
 * ee_salidas con la semilla como giro), llanos, secos y con los mismos recursos a las
 * mismas distancias. No trae unidades ni edificios: los jugadores del bloque mundo
 * tienen la cola vacia.
 *
 * Entre los inicios hay siempre camino por tierra, MENOS EN LAS ISLAS Y EL ARCHIPIELAGO
 * (ee_mapgen_separa): ahi el mar separa a los rivales y solo se llega por agua o
 * por aire; con mas de dos, los del mismo bando pueden compartir isla.
 *
 * En el bioma del espacio, plataformas de roca, el vacio hace el papel del mar: esta
 * a altura 0, no hundido, y se reconoce por el bit 7 de la capa de tipos. El motor
 * aun no corta el paso por el (docs/FORMATOS.md, "El espacio").
 *
 * Los riscos cortan el paso (EE_SCN_CORTA), salvo en los mapas de antes. No dejan a nadie
 * encerrado: lo alto que se queda sin subida se cierra entero.
 *
 * El relieve usa solo enteros, asi que la misma configuracion da los mismos bytes en 32 y
 * 64 bits. */
#ifndef EE_MAPGEN_H
#define EE_MAPGEN_H

#include <stdint.h>

#include "ee/scn.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
	EE_MAPGEN_TEMPLADO = 0,
	EE_MAPGEN_DESIERTO,
	EE_MAPGEN_NIEVE,
	EE_MAPGEN_TROPICAL,
	EE_MAPGEN_SABANA,
	EE_MAPGEN_BOSQUE_SECO,
	EE_MAPGEN_ESPACIO, /* solo con los datos de The Art of Conquest */
	EE_MAPGEN_BIOMAS
};

enum {
	EE_MAPGEN_CONTINENTE = 0,
	EE_MAPGEN_TIERRAS_ALTAS,
	EE_MAPGEN_ISLAS,
	EE_MAPGEN_MAR_INTERIOR,
	EE_MAPGEN_LLANURAS,
	/* desde aqui no las hay con `antiguo` */
	EE_MAPGEN_RIOS,
	EE_MAPGEN_LAGOS,
	EE_MAPGEN_COSTA,
	EE_MAPGEN_ARCHIPIELAGO,
	EE_MAPGEN_CORDILLERAS,
	EE_MAPGEN_FORMAS
};

/* De 80 x 80 (0) a 3840 x 3840 (11), por orden de lado. Los de 2048 en adelante solo existen
 * en 64 bits: en 32 no hay memoria para jugarlos con holgura. */
#define EE_MAPGEN_TAMANOS 12
/* Los que caben en un mapa aleatorio. Los escenarios admiten mas: EE_SK_TEAMS. */
#define EE_MAPGEN_JUGADORES 8

typedef struct {
	uint32_t semilla;
	int tamano; /* 0..EE_MAPGEN_TAMANOS - 1 */
	int bioma;  /* EE_MAPGEN_TEMPLADO... */
	int forma;  /* EE_MAPGEN_CONTINENTE... */
	int jugadores; /* 0 son 2; con 2 el mapa no depende de los bandos */
	int bando[EE_MAPGEN_JUGADORES]; /* 0, por libre; los iguales salen juntos */
	int antiguo; /* 0, el generador de ahora; los otros, para las partidas de entonces: */
} ee_mapgen_config;

enum {
	EE_MAPGEN_ACTUAL = 0,
	EE_MAPGEN_PRIMERO,  /* pocos bosques y peces, hasta la version 17 de red */
	EE_MAPGEN_SEGUNDO,  /* mas bosques y peces, con las costas de antes: de la 18 a la 24 */
	EE_MAPGEN_ANTIGUOS
};

/* 0 si va bien; se libera con ee_scn_free. -1 si la configuracion no es valida. */
int ee_mapgen_crea(const ee_mapgen_config *config, ee_scn *salida);

/* Nombres para mostrar, sin acentos; NULL al pasarse del final. */
const char *ee_mapgen_nombre_tamano(int i);
const char *ee_mapgen_nombre_bioma(int i);
const char *ee_mapgen_nombre_forma(int i);

/* Cuantos jugadores caben, de 2 a EE_MAPGEN_JUGADORES; 0 si no existe el tamano. */
int ee_mapgen_caben(int tamano, int forma);

/* 1 si en esa forma el mar separa a los rivales. */
int ee_mapgen_separa(int forma);

/* 1 si el bioma usa terrenos y objetos que solo trae The Art of Conquest. */
int ee_mapgen_bioma_expansion(int i);

/* Lado del mapa en celdas de la rejilla (son cuadrados); 0 si no existe en esta compilacion. */
int ee_mapgen_lado(int tamano);

/* Numero que no cambia aunque se anadan tamanos: va en las partidas guardadas y en la semilla.
 * -1 si no existe en ninguna compilacion. */
int ee_mapgen_codigo(int tamano);
int ee_mapgen_de_codigo(int codigo);

/* 1 si el objeto va en el agua: peces, nenufares y hielo flotante. */
int ee_mapgen_es_marino(uint32_t object_id);

#ifdef __cplusplus
}
#endif

#endif /* EE_MAPGEN_H */
