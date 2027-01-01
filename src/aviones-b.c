/* SPDX-License-Identifier: GPL-3.0-only */
/* Versiones B de los aviones de los portaaviones: ver ee/aviones-b.h. */
#include "ee/aviones-b.h"

#include <stdio.h>
#include <string.h>

#include "ee/ee.h"

/* El bombardero de los datos del que toman la bomba y a que ataca. */
#define BOMBARDERO 79u

static const struct {
	uint32_t id, normal;
	uint32_t tech; /* su fila del arbol, que no usa ninguno de los dos juegos */
	float bomba;   /* lo que quita cada una */
	const char *nombre;
} versiones[] = {
	{ EE_CORSAIR_B_ID, 85u, 11990u, 120.0f, "Corsair-B" },
	{ EE_F14_B_ID, 80u, 12990u, 170.0f, "F-14B" },
	{ EE_AVENGER_B_ID, 680u, 13990u, 220.0f, "Avenger-B" }
};
#define VERSIONES (sizeof versiones / sizeof versiones[0])

/* Segundos entre dos bombas, para no soltar las tres en la misma pasada de un avion rapido. */
#define ENTRE_BOMBAS 1.5f

uint32_t ee_avion_b_normal(uint32_t id)
{
	return id >= EE_CORSAIR_B_ID && id - EE_CORSAIR_B_ID < VERSIONES ?
		versiones[id - EE_CORSAIR_B_ID].normal : 0;
}

uint32_t ee_avion_b_de(uint32_t normal)
{
	size_t i;

	for (i = 0; i < VERSIONES; i++)
		if (versiones[i].normal == normal)
			return versiones[i].id;
	return 0;
}

const char *ee_avion_b_nombre(uint32_t id)
{
	return ee_avion_b_normal(id) ? versiones[id - EE_CORSAIR_B_ID].nombre : NULL;
}

void ee_aviones_b_objetos(ee_economy_db *db)
{
	const uint32_t total = EE_CORSAIR_B_ID + (uint32_t)VERSIONES;
	const ee_economy_object *b = ee_economy_get(db, BOMBARDERO);
	ee_economy_object bombardero;
	size_t i;

	if (!b || db->n_objects > EE_CORSAIR_B_ID || !ee_economy_get(db, versiones[0].normal))
		return;
	bombardero = *b;
	db->objects = (ee_economy_object *)ee_realloc(db->objects, total * sizeof *db->objects);
	memset(db->objects + db->n_objects, 0, (total - db->n_objects) * sizeof *db->objects);
	db->n_objects = total;
	for (i = 0; i < VERSIONES; i++) {
		const ee_economy_object *normal = ee_economy_get(db, versiones[i].normal);
		ee_economy_object *o = &db->objects[versiones[i].id];

		if (!normal || normal->air != EE_AIR_PLANE)
			continue;
		*o = *normal;
		o->id = versiones[i].id;
		snprintf(o->name, sizeof o->name, "%s", versiones[i].nombre);
		o->attack = versiones[i].bomba;
		o->attack_period = ENTRE_BOMBAS;
		o->attack_range = bombardero.attack_range;
		o->attack_class = bombardero.attack_class;
		o->damage_type = bombardero.damage_type;
		o->blast_radius = bombardero.blast_radius;
		o->projectile = bombardero.projectile;
		o->indirect_fire = bombardero.indirect_fire;
		o->upgrade[3] = 0.0f; /* como los bombarderos, no mejoran el alcance */
	}
}

void ee_aviones_b_tecnologias(ee_techtree_db *db)
{
	size_t i, k;

	if (ee_techtree_max_id(db) <= versiones[VERSIONES - 1].tech)
		return; /* un arbol recortado: los suyos no pueden ser los mayores */
	db->nodes = (ee_tech_node *)ee_realloc(db->nodes, (db->n_nodes + VERSIONES) *
		sizeof *db->nodes);
	for (i = 0; i < VERSIONES; i++) {
		const ee_tech_node *normal = ee_techtree_for_object(db, versiones[i].normal);
		ee_tech_node *n = &db->nodes[db->n_nodes];

		if (!normal || ee_techtree_get(db, versiones[i].tech) ||
			ee_techtree_for_object(db, versiones[i].id))
			continue;
		*n = *normal;
		n->tech_id = versiones[i].tech;
		n->object_id = versiones[i].id;
		snprintf(n->name, sizeof n->name, "%s", versiones[i].nombre);
		for (k = 0; k < EE_TECHTREE_RESOURCES; k++)
			n->cost[k] = (n->cost[k] * EE_AVION_B_PRECIO + 50u) / 100u;
		db->n_nodes++;
	}
}
