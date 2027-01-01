/* SPDX-License-Identifier: GPL-3.0-only */
/* Lectura de tasas de recoleccion y epocas desde las bases .dat. */
#ifndef EE_ECONOMY_H
#define EE_ECONOMY_H

#include <stddef.h>
#include <stdint.h>

#include "ee/ssa.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EE_ECONOMY_EPOCHS 16
#define EE_ECONOMY_NAME_MAX 100
#define EE_FAMILY_CLASSES 68
#define EE_ARMOURS 5

enum {
	EE_RESOURCE_NONE = 0,
	EE_RESOURCE_ALL = 1,
	EE_RESOURCE_FOOD = 2,
	EE_RESOURCE_WOOD = 3,
	EE_RESOURCE_STONE = 4,
	EE_RESOURCE_GOLD = 5,
	EE_RESOURCE_IRON = 6
};

typedef struct {
	uint32_t id;
	uint32_t graphic_id;
	uint32_t button_id; /* +296: fila de dbbuttons.dat, con su retrato */
	char name[EE_ECONOMY_NAME_MAX + 1];
	uint32_t resource_type;
	float resource_amount;
	/* Milisegundos que tarda en sacar una unidad de cada recurso; 0 = no puede. */
	float gather_iron;
	float gather_farm;
	float gather_gold;
	float gather_stone;
	float gather_wood;
	float gather_hunt;
	float gather_forage;
	uint32_t epoch_mask;
	/* Campo +428 de la fila: cuanto cuenta para la poblacion. 1 en casi todas
	 * las unidades, 2 en la caballeria y las maquinas, 5 en el Profeta y 0 en lo
	 * que no se mueve (edificios, recursos y decoraciones; 427 filas del juego
	 * base): sirve tambien para saber si un objeto es estatico. */
	uint32_t population;
	/* Huella: lado en celdas del marco del juego del cuadrado que ocupa el
	 * objeto. Es la parte entera del flotante +516, con un minimo de 1: con
	 * ese lado se reproduce la celda A/B de los registros de jugador. */
	uint32_t footprint;
	/* Campo +232: escala del modelo, en unidades del marco del juego por
	 * unidad del .cem. 0 si el valor no es utilizable. */
	float model_scale;
	/* Campos +108 (familia), +468 y +156. Altura de vuelo sobre el suelo, en
	 * unidades del terreno, y giro en radianes por segundo; los dos a 0 en lo
	 * que no vuela. `air` dice como vuela: EE_AIR_*. */
	int air;
	float altitude;
	float turn_rate;
	/* Estadisticas de combate, contrastadas con las impresas en la guia del
	 * juego: vida (+120), dano por golpe (+192), alcance (+132), segundos entre
	 * golpes (+140), linea de vision (+136), velocidad (+148; la impresa entre
	 * 20) y tiempo de vuelo de los aviones (+424, 0 en lo demas). Distancias en
	 * celdas del marco del juego. */
	float hit_points;
	float attack;
	float attack_range;
	float attack_period;
	float sight;
	float velocity;
	float flight_time;
	uint32_t family;       /* +104: fila de dbfamily.dat al defenderse */
	uint32_t attack_class; /* +224: columna de dbfamily.dat al atacar */
	/* +188: que armadura para sus golpes (choque, flecha, punzante, bala o laser);
	 * EE_ARMOURS o mas, ninguna. +196...: las suyas, en el mismo orden. +144: radio
	 * del area de efecto, en celdas del marco del juego. */
	uint32_t damage_type;
	float armour[EE_ARMOURS];
	float blast_radius;
	/* Ciudadanos que caben dentro (+824; 0 si no se puebla), con cuantos empieza
	 * (+828) y lo que suma cada uno a lo que se descarga alli (+864). */
	uint32_t garrison_max;
	uint32_t garrison_start;
	float garrison_bonus;
	float capacity;        /* +780: lo que carga un recolector */
	/* Moral de ciudad (dbareaeffect.dat, tipo 5, citado en +752): lo mas que da
	 * un centro de ciudad (2) o un capitolio (4), hasta que distancia en celdas
	 * del marco del juego, y 1 en las unidades que la reciben. */
	uint32_t morale_max;
	float morale_radius;
	int morale_target;
	/* Moral que da a los suyos una unidad o un edificio (la fila de dbareaeffect.dat citada en
	 * +752 si es de tipo 6, la de los heroes, o 2): cuanta, a que distancia en celdas del marco
	 * del juego, negativa si es a todo el mapa, y a que conjunto. */
	uint32_t aura_morale, aura_set;
	float aura_radius;
	/* Poder de una maravilla (+844): 1 Babilonia, 2 Ishtar, 3 Faro, 4 Coliseo, 5 Biblioteca y
	 * 6 Zeus; 0 en lo demas. Y a quien (+848). */
	uint32_t wonder, wonder_set;
	/* Curacion. Un edificio cura con un efecto de area (la fila de dbareaeffect.dat
	 * citada en +752 si es de tipo 1); una unidad, como los medicos, atiende a los del
	 * conjunto de +848. Que +920 sea la distancia, +924 los puntos y +928 los segundos es
	 * una suposicion: +924 crece con la epoca en los heroes que curan. */
	uint32_t heal_area;
	uint32_t heal_set;
	float heal_range; /* celdas del marco del juego */
	float heal_rate;  /* puntos por segundo */
	uint32_t projectile; /* +220: objeto que lanza al atacar; 0 si ninguno */
	/* 1 si dispara por encima de lo que haya en medio: el byte +539 o el conjunto 134 de
	 * dbunitset.dat. Lo que significa el byte es una suposicion (docs/FORMATOS.md). */
	int indirect_fire;
	uint32_t slots; /* +432: las unidades que caben en un transporte */
	/* +568: su fila de dbupgrade.dat, o 0, y la parte que sube cada estadistica con un
	 * punto, por EE_MEJORA_* (ee/mejoras.h); 0 en las que no se mejoran. */
	uint32_t upgrade_row;
	float upgrade[4 + EE_ARMOURS + 2];
	/* Blindaje de los portaaviones, que es propio: la parte de cualquier golpe que no les hace
	 * nada, de 0 a 1. Lo pone ee_mejoras_carga. */
	float plating;
} ee_economy_object;

/* Efecto de area que cura (dbareaeffect.dat, tipo 1). */
typedef struct {
	uint32_t id;   /* su fila (+104) */
	uint32_t set;  /* a quien (+120) */
	float rate;    /* +140, por segundo (suposicion) */
	float radius;  /* +156, celdas del marco del juego */
} ee_economy_healing;

enum {
	EE_AIR_NONE = 0,
	EE_AIR_PLANE, /* avion: no se para en el aire y se posa */
	EE_AIR_HOVER  /* helicoptero, globo: se queda quieto en el aire */
};

typedef struct {
	ee_economy_object *objects;
	uint32_t n_objects;
	unsigned n_epochs;
	/* Multiplicadores de dbfamily.dat en tantos por ciento, EE_FAMILY_CLASSES
	 * por familia que se defiende; NULL si el archivo no los trae. */
	uint16_t *multipliers;
	uint32_t n_families;
	ee_economy_healing *healing;
	uint32_t n_healing;
	/* El mercante es propio: no esta en los datos. Va con un identificador que ningun
	 * escenario puede llevar (el lector no pasa de 4095). */
	ee_economy_object merchant;
	unsigned char *sets; /* dbunitset.dat tal cual, o NULL */
	uint32_t n_sets;
} ee_economy_db;

/* Barco mercante: los datos de un transporte sin plazas (EE_MERCHANT_BASE_ID). Se ve como
 * uno de dos barcos del juego que no se entrenan en la escaramuza: el primero, hasta que el
 * equipo investiga el transporte imperial (ee_sk_merchant_look). */
#define EE_MERCHANT_ID 4096u
#define EE_MERCHANT_BASE_ID 110u
#define EE_MERCHANT_LOOK_OLD_ID 251u
#define EE_MERCHANT_LOOK_NEW_ID 611u
#define EE_FISH_ID 315u

/* 1 si ese objeto es un barco pesquero. */
int ee_economy_fishes(uint32_t object_id);

/* Carga dbobjects.dat, dbtechtree.dat y, si estan, dbfamily.dat, dbareaeffect.dat,
 * dbunitset.dat y dbupgrade.dat del SSA. */
int ee_economy_load(ee_ssa *archive, ee_economy_db *out);
void ee_economy_free(ee_economy_db *db);

/* Devuelve NULL si el ID no existe o es una fila vacia. */
const ee_economy_object *ee_economy_get(const ee_economy_db *db, uint32_t id);
int ee_economy_available(const ee_economy_object *object, unsigned epoch);
/* 1 si el objeto esta en el conjunto de dbunitset.dat. */
int ee_economy_in_set(const ee_economy_db *db, uint32_t set, const ee_economy_object *object);
/* Efecto de area que cura con ese numero de fila, o NULL. */
const ee_economy_healing *ee_economy_healing_get(const ee_economy_db *db, uint32_t id);

/* Por cuanto se multiplica el dano de `attacker` contra `target`: 0 si no lo
 * puede atacar, y 1 si faltan los datos. */
float ee_economy_multiplier(const ee_economy_db *db, const ee_economy_object *attacker,
		const ee_economy_object *target);

/* Unidades por segundo que saca de la fuente, segun su recurso; 0 si no puede. */
float ee_economy_gather_rate(const ee_economy_object *gatherer,
		const ee_economy_object *source);
/* EE_ATTRIBUTE_GATHER_* (ee/techtree.h) que mejora lo que se saca de esa fuente; 0 si
 * ninguno. */
uint32_t ee_economy_gather_attribute(const ee_economy_object *source);
/* El mismo ritmo con las mejoras investigadas: `mejoras` es la suma de sus partes, negativa
 * (-0,15 - 0,12...), que se quita del tiempo inicial. */
float ee_economy_gather_rate_with(const ee_economy_object *gatherer,
		const ee_economy_object *source, float mejoras);
int ee_economy_can_gather(const ee_economy_object *gatherer,
		const ee_economy_object *source, unsigned epoch);

const char *ee_economy_epoch_name(unsigned epoch);
const char *ee_economy_resource_name(unsigned resource_type);

#ifdef __cplusplus
}
#endif

#endif /* EE_ECONOMY_H */
