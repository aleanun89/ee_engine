/* SPDX-License-Identifier: GPL-3.0-only */
/* Lectura conservadora de los datos de economia del juego. */
#include "ee/economy.h"
#include "ee/aviones-b.h"
#include "ee/mejoras.h"
#include "ee/techtree.h"

#include "ee/ee.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EE_DB_OBJECTS_ROW_BASE 1948u
#define EE_DB_OBJECTS_ROW_AOC 1960u
#define EE_DB_OBJECTS_ID_OFFSET 116u
#define EE_DB_OBJECTS_SCALE_OFFSET 232u
#define EE_DB_OBJECTS_BUTTON_OFFSET 296u
#define EE_DB_OBJECTS_GRAPHIC_OFFSET 300u
#define EE_DB_OBJECTS_RATES_OFFSET 304u
#define EE_DB_OBJECTS_RESOURCE_OFFSET 408u
#define EE_DB_OBJECTS_POPULATION_OFFSET 428u
#define EE_DB_OBJECTS_SLOTS_OFFSET 432u
#define EE_DB_OBJECTS_SLOTS_MAX 100u
#define EE_DB_OBJECTS_FOOTPRINT_OFFSET 516u
#define EE_DB_OBJECTS_FAMILY_OFFSET 108u
#define EE_DB_OBJECTS_TURN_OFFSET 156u
#define EE_DB_OBJECTS_MODE_OFFSET 288u
#define EE_DB_OBJECTS_ALTITUDE_OFFSET 468u
#define EE_DB_OBJECTS_DEFENCE_OFFSET 104u
#define EE_DB_OBJECTS_HP_OFFSET 120u
#define EE_DB_OBJECTS_RANGE_OFFSET 132u
#define EE_DB_OBJECTS_SIGHT_OFFSET 136u
#define EE_DB_OBJECTS_PERIOD_OFFSET 140u
#define EE_DB_OBJECTS_VELOCITY_OFFSET 148u
#define EE_DB_OBJECTS_ATTACK_OFFSET 192u
#define EE_DB_OBJECTS_BLAST_OFFSET 144u
#define EE_DB_OBJECTS_DAMAGE_OFFSET 188u
#define EE_DB_OBJECTS_ARMOUR_OFFSET 196u
#define EE_DB_OBJECTS_GARRISON_OFFSET 824u
#define EE_DB_OBJECTS_GARRISON_START_OFFSET 828u
#define EE_DB_OBJECTS_GARRISON_BONUS_OFFSET 864u
#define EE_DB_OBJECTS_CLASS_OFFSET 224u
#define EE_DB_OBJECTS_FLIGHT_OFFSET 424u
#define EE_DB_OBJECTS_CAPACITY_OFFSET 780u
#define EE_DB_OBJECTS_UPGRADE_OFFSET 568u
#define EE_DB_OBJECTS_AREA_OFFSET 752u
#define EE_DB_AREA_ROW 188u
#define EE_DB_AREA_ID_OFFSET 104u
#define EE_DB_AREA_TYPE_OFFSET 108u
#define EE_DB_AREA_SET_OFFSET 120u
#define EE_DB_AREA_MAX_OFFSET 136u
#define EE_DB_AREA_RADIUS_OFFSET 156u
#define EE_DB_AREA_CITY_MORALE 5u
#define EE_DB_AREA_MORALE 2u
#define EE_DB_AREA_HERO_MORALE 6u
#define EE_DB_OBJECTS_WONDER_OFFSET 844u
#define EE_DB_AREA_RATE_OFFSET 140u
#define EE_DB_AREA_HEALING 1u
#define EE_DB_OBJECTS_HEAL_SET_OFFSET 848u
#define EE_DB_OBJECTS_HEAL_RANGE_OFFSET 920u
#define EE_DB_OBJECTS_HEAL_AMOUNT_OFFSET 924u
#define EE_DB_OBJECTS_HEAL_PERIOD_OFFSET 928u
#define EE_DB_OBJECTS_PROJECTILE_OFFSET 220u
#define EE_DB_OBJECTS_INDIRECT_OFFSET 539u /* un byte */
#define EE_DB_SET_SKIP_LINE 134u /* "SKIP LINE OF FIRE CHECK" */
#define EE_DB_SET_ROW 184u
#define EE_DB_SET_FAMILIES_OFFSET 108u
#define EE_DB_SET_OBJECTS_OFFSET 140u
#define EE_DB_SET_NEXT_OFFSET 172u
#define EE_DB_FAMILY_ROW 380u
#define EE_DB_FAMILY_ID_OFFSET 104u
#define EE_DB_FAMILY_VALUES_OFFSET 108u
#define EE_DB_OBJECTS_FOOTPRINT_MAX 16.0f /* el mayor medido es 6 */
#define EE_DB_TECH_ROW_BASE 268u
#define EE_DB_TECH_ROW_AOC 272u

static uint32_t lee_u32(const unsigned char *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
		((uint32_t)p[3] << 24);
}

static float lee_f32(const unsigned char *p)
{
	uint32_t bits = lee_u32(p);
	float value;

	memcpy(&value, &bits, sizeof value);
	return value;
}

static int lee_entrada(ee_ssa *archive, const char *path, void **data, size_t *size)
{
	int index = ee_ssa_find(archive, path);

	if (index < 0)
		return -1;
	return ee_ssa_read(archive, (uint32_t)index, data, size);
}

/* Como vuela el objeto de esa fila. La altura +468 tambien la usan proyectiles,
 * submarinos, robots y naves: los que vuelan son moviles, de las familias 4
 * (cazas), 7 (bombarderos), 12 (helicopteros y globos) o 32 (espacio), y pasan
 * de 1 de altura. Los de ala fija tienen un 3 en +288. */
static int lee_vuelo(const unsigned char *row, float altura)
{
	uint32_t familia = lee_u32(row + EE_DB_OBJECTS_FAMILY_OFFSET);

	if (lee_u32(row + EE_DB_OBJECTS_POPULATION_OFFSET) == 0 || !(altura >= 1.0f && altura < 100.0f) ||
		(familia != 4 && familia != 7 && familia != 12 && familia != 32))
		return EE_AIR_NONE;
	return lee_u32(row + EE_DB_OBJECTS_MODE_OFFSET) == 3 ? EE_AIR_PLANE : EE_AIR_HOVER;
}

/* Un flotante de la fila, o 0 si no es un valor util entre 0 y `maximo`. */
static float lee_medida(const unsigned char *p, float maximo)
{
	float v = lee_f32(p);

	return v > 0.0f && v <= maximo ? v : 0.0f;
}

static void lee_combate(const unsigned char *row, ee_economy_object *o)
{
	uint32_t vida = lee_u32(row + EE_DB_OBJECTS_HP_OFFSET);
	uint32_t ataque = lee_u32(row + EE_DB_OBJECTS_ATTACK_OFFSET);
	int k;

	o->hit_points = vida <= 1000000u ? (float)vida : 0.0f;
	o->attack = ataque <= 1000000u ? (float)ataque : 0.0f;
	o->attack_range = lee_medida(row + EE_DB_OBJECTS_RANGE_OFFSET, 1000.0f);
	o->attack_period = lee_medida(row + EE_DB_OBJECTS_PERIOD_OFFSET, 1000.0f);
	o->sight = lee_medida(row + EE_DB_OBJECTS_SIGHT_OFFSET, 1000.0f);
	o->velocity = lee_medida(row + EE_DB_OBJECTS_VELOCITY_OFFSET, 100.0f);
	o->flight_time = o->air == EE_AIR_PLANE ?
		lee_medida(row + EE_DB_OBJECTS_FLIGHT_OFFSET, 100000.0f) : 0.0f;
	o->family = lee_u32(row + EE_DB_OBJECTS_DEFENCE_OFFSET);
	o->attack_class = lee_u32(row + EE_DB_OBJECTS_CLASS_OFFSET);
	o->damage_type = lee_u32(row + EE_DB_OBJECTS_DAMAGE_OFFSET);
	for (k = 0; k < EE_ARMOURS; k++) {
		uint32_t armadura = lee_u32(row + EE_DB_OBJECTS_ARMOUR_OFFSET + (size_t)k * 4);

		o->armour[k] = armadura <= 10000u ? (float)armadura : 0.0f;
	}
	o->projectile = lee_u32(row + EE_DB_OBJECTS_PROJECTILE_OFFSET);
	if (o->projectile == UINT32_MAX)
		o->projectile = 0;
	o->indirect_fire = row[EE_DB_OBJECTS_INDIRECT_OFFSET] != 0;
	o->blast_radius = lee_medida(row + EE_DB_OBJECTS_BLAST_OFFSET, 100.0f);
	o->garrison_max = lee_u32(row + EE_DB_OBJECTS_GARRISON_OFFSET);
	if (o->garrison_max > 1000u)
		o->garrison_max = 0;
	o->garrison_start = lee_u32(row + EE_DB_OBJECTS_GARRISON_START_OFFSET);
	if (o->garrison_start > o->garrison_max)
		o->garrison_start = 0;
	o->garrison_bonus = lee_medida(row + EE_DB_OBJECTS_GARRISON_BONUS_OFFSET, 10.0f);
	o->capacity = lee_medida(row + EE_DB_OBJECTS_CAPACITY_OFFSET, 1000.0f);
	o->upgrade_row = lee_u32(row + EE_DB_OBJECTS_UPGRADE_OFFSET);
}

/* dbfamily.dat: contador y filas de 380 bytes (nombre, indice y un porcentaje
 * por clase de ataque). */
static int carga_familias(const void *data, size_t size, ee_economy_db *db)
{
	const unsigned char *bytes = (const unsigned char *)data;
	uint32_t n, i, k;

	if (size < 4)
		return -1;
	n = lee_u32(bytes);
	if (n == 0 || n > 1000 || size != 4 + (size_t)n * EE_DB_FAMILY_ROW)
		return -1;
	db->multipliers = (uint16_t *)ee_calloc((size_t)n * EE_FAMILY_CLASSES,
		sizeof *db->multipliers);
	db->n_families = n;
	for (i = 0; i < n; i++) {
		const unsigned char *row = bytes + 4 + (size_t)i * EE_DB_FAMILY_ROW;

		if (lee_u32(row + EE_DB_FAMILY_ID_OFFSET) != i)
			return -1;
		for (k = 0; k < EE_FAMILY_CLASSES; k++) {
			uint32_t v = lee_u32(row + EE_DB_FAMILY_VALUES_OFFSET + (size_t)k * 4);

			if (v > 65535u)
				return -1;
			db->multipliers[(size_t)i * EE_FAMILY_CLASSES + k] = (uint16_t)v;
		}
	}
	return 0;
}

/* Lo que cura una unidad por si misma. */
static void lee_curacion(const unsigned char *row, ee_economy_object *o)
{
	float periodo = lee_medida(row + EE_DB_OBJECTS_HEAL_PERIOD_OFFSET, 100.0f);
	float puntos = lee_medida(row + EE_DB_OBJECTS_HEAL_AMOUNT_OFFSET, 1000.0f);

	if (!(periodo > 0.0f) || !(puntos > 0.0f))
		return;
	o->heal_set = lee_u32(row + EE_DB_OBJECTS_HEAL_SET_OFFSET);
	if (!o->heal_set)
		return;
	o->heal_range = lee_medida(row + EE_DB_OBJECTS_HEAL_RANGE_OFFSET, 100.0f);
	o->heal_rate = puntos / periodo;
}

static int carga_objetos(const void *data, size_t size, ee_economy_db *db)
{
	const unsigned char *bytes = (const unsigned char *)data;
	uint32_t count, i;
	size_t stride;

	if (!bytes || size < 4)
		return -1;
	count = lee_u32(bytes);
	if (count < 2 || count > 2048 || (size - 4) % count != 0)
		return -1;
	stride = (size - 4) / count;
	if (stride != EE_DB_OBJECTS_ROW_BASE && stride != EE_DB_OBJECTS_ROW_AOC)
		return -1;
	db->objects = (ee_economy_object *)ee_calloc(count, sizeof *db->objects);
	db->n_objects = count;
	for (i = 0; i < count; i++) {
		const unsigned char *row = bytes + 4 + (size_t)i * stride;
		uint32_t id = lee_u32(row + EE_DB_OBJECTS_ID_OFFSET);
		ee_economy_object *object = &db->objects[i];
		float *rates[7] = { &object->gather_iron, &object->gather_farm,
			&object->gather_gold, &object->gather_stone, &object->gather_wood,
			&object->gather_hunt, &object->gather_forage };
		float lado, escala;
		int k;

		if (id == UINT32_MAX) {
			continue;
		}
		if (id != i)
			return -1;
		object->id = id;
		object->graphic_id = lee_u32(row + EE_DB_OBJECTS_GRAPHIC_OFFSET);
		object->button_id = lee_u32(row + EE_DB_OBJECTS_BUTTON_OFFSET);
		memcpy(object->name, row, EE_ECONOMY_NAME_MAX);
		object->name[EE_ECONOMY_NAME_MAX] = '\0';
		object->resource_type = lee_u32(row + EE_DB_OBJECTS_RESOURCE_OFFSET);
		object->resource_amount = lee_f32(row + EE_DB_OBJECTS_RESOURCE_OFFSET + 4);
		object->population = lee_u32(row + EE_DB_OBJECTS_POPULATION_OFFSET);
		object->slots = lee_u32(row + EE_DB_OBJECTS_SLOTS_OFFSET);
		if (object->slots > EE_DB_OBJECTS_SLOTS_MAX)
			object->slots = 0;
		/* de momento, el numero del efecto: carga_areas pone el valor */
		object->morale_max = lee_u32(row + EE_DB_OBJECTS_AREA_OFFSET);
		lado = lee_f32(row + EE_DB_OBJECTS_FOOTPRINT_OFFSET);
		object->footprint = lado >= 1.0f && lado <= EE_DB_OBJECTS_FOOTPRINT_MAX ?
			(uint32_t)lado : 1u;
		escala = lee_f32(row + EE_DB_OBJECTS_SCALE_OFFSET);
		object->model_scale = isfinite(escala) && escala > 0.0f ? escala : 0.0f;
		object->altitude = lee_f32(row + EE_DB_OBJECTS_ALTITUDE_OFFSET);
		object->turn_rate = lee_f32(row + EE_DB_OBJECTS_TURN_OFFSET);
		object->air = lee_vuelo(row, object->altitude);
		if (!object->air || !(object->turn_rate > 0.0f && object->turn_rate < 100.0f))
			object->turn_rate = 0.0f;
		if (!object->air)
			object->altitude = 0.0f;
		lee_combate(row, object);
		lee_curacion(row, object);
		object->wonder = lee_u32(row + EE_DB_OBJECTS_WONDER_OFFSET);
		if (object->wonder > 6u)
			object->wonder = 0;
		if (object->wonder)
			object->wonder_set = lee_u32(row + EE_DB_OBJECTS_HEAL_SET_OFFSET);
		for (k = 0; k < 7; k++) {
			float rate = lee_f32(row + EE_DB_OBJECTS_RATES_OFFSET + (size_t)(k + 1) * 4);
			*rates[k] = isfinite(rate) && rate > 0.0f ? rate : 0.0f;
		}
	}
	return 0;
}

/* Contador y filas de tamano fijo que ocupan el archivo exacto; 0 si no cuadra. */
static uint32_t cuenta_filas(const unsigned char *bytes, size_t size, size_t fila)
{
	uint32_t n = bytes && size >= 4 ? lee_u32(bytes) : 0;

	return n <= 10000 && size == 4 + (size_t)n * fila ? n : 0;
}

/* Un conjunto de dbunitset.dat son ocho familias, ocho objetos y el conjunto que sigue
 * la lista. */
int ee_economy_in_set(const ee_economy_db *db, uint32_t set, const ee_economy_object *object)
{
	uint32_t vueltas, k;

	if (!db || !db->sets || !object)
		return 0;
	for (vueltas = 0; vueltas < db->n_sets && set > 0 && set < db->n_sets; vueltas++) {
		const unsigned char *row = db->sets + 4 + (size_t)set * EE_DB_SET_ROW;

		for (k = 0; k < 8; k++) {
			uint32_t familia = lee_u32(row + EE_DB_SET_FAMILIES_OFFSET + (size_t)k * 4);
			uint32_t objeto = lee_u32(row + EE_DB_SET_OBJECTS_OFFSET + (size_t)k * 4);

			if ((familia > 0 && object->family == familia) || (objeto > 0 && (object->id == objeto ||
				ee_avion_b_normal(object->id) == objeto)))
				return 1;
		}
		set = lee_u32(row + EE_DB_SET_NEXT_OFFSET);
	}
	return 0;
}

const ee_economy_healing *ee_economy_healing_get(const ee_economy_db *db, uint32_t id)
{
	uint32_t i;

	for (i = 0; db && i < db->n_healing; i++)
		if (db->healing[i].id == id)
			return &db->healing[i];
	return NULL;
}

/* dbareaeffect.dat: de los efectos de area se usan la moral de ciudad y los que curan.
 * Sin los dos archivos, o si no cuadran, no hay ninguno. */
static void carga_areas(const unsigned char *areas, size_t areas_size, ee_economy_db *db)
{
	uint32_t n_areas = cuenta_filas(areas, areas_size, EE_DB_AREA_ROW), i, k;
	uint32_t n_sets = db->n_sets;

	db->healing = (ee_economy_healing *)ee_calloc((size_t)n_areas + 1, sizeof *db->healing);
	for (k = 0; k < n_areas && n_sets > 0; k++) {
		const unsigned char *row = areas + 4 + (size_t)k * EE_DB_AREA_ROW;
		ee_economy_healing *h = &db->healing[db->n_healing];
		uint32_t ritmo = lee_u32(row + EE_DB_AREA_RATE_OFFSET);

		if (lee_u32(row + EE_DB_AREA_TYPE_OFFSET) != EE_DB_AREA_HEALING || ritmo > 1000)
			continue;
		h->id = lee_u32(row + EE_DB_AREA_ID_OFFSET);
		h->set = lee_u32(row + EE_DB_AREA_SET_OFFSET);
		h->rate = (float)ritmo;
		h->radius = lee_medida(row + EE_DB_AREA_RADIUS_OFFSET, 100.0f);
		db->n_healing++;
	}
	for (i = 0; i < db->n_objects; i++) {
		ee_economy_object *o = &db->objects[i];
		uint32_t efecto = o->morale_max;

		o->morale_max = 0;
		o->heal_area = ee_economy_healing_get(db, efecto) ? efecto : 0;
		for (k = 0; k < n_areas && efecto > 0 && n_sets > 0; k++) {
			const unsigned char *row = areas + 4 + (size_t)k * EE_DB_AREA_ROW;
			uint32_t maximo = lee_u32(row + EE_DB_AREA_MAX_OFFSET);
			uint32_t conjunto = lee_u32(row + EE_DB_AREA_SET_OFFSET), j;
			uint32_t tipo = lee_u32(row + EE_DB_AREA_TYPE_OFFSET);

			if (lee_u32(row + EE_DB_AREA_ID_OFFSET) != efecto)
				continue;
			if (tipo == EE_DB_AREA_MORALE || tipo == EE_DB_AREA_HERO_MORALE) {
				float radio;

				memcpy(&radio, row + EE_DB_AREA_RADIUS_OFFSET, sizeof radio);
				o->aura_morale = maximo <= 100 ? maximo : 0;
				o->aura_set = conjunto;
				o->aura_radius = radio < 0.0f ? -1.0f :
					lee_medida(row + EE_DB_AREA_RADIUS_OFFSET, 100.0f);
				break;
			}
			if (tipo != EE_DB_AREA_CITY_MORALE)
				continue;
			o->morale_max = maximo <= 100 ? maximo : 0;
			o->morale_radius = lee_medida(row + EE_DB_AREA_RADIUS_OFFSET, 100.0f);
			for (j = 0; j < db->n_objects; j++)
				if (db->objects[j].population > 0 &&
					ee_economy_in_set(db, conjunto, &db->objects[j]))
					db->objects[j].morale_target = 1;
			break;
		}
	}
}

static int lee_tech_layout(const unsigned char *data, size_t size, ee_economy_db *db,
		size_t row_size, size_t extra_offset, uint32_t *masks, unsigned *n_epochs)
{
	size_t offset = 0;
	unsigned groups = 0;
	unsigned max_epoch = 0;

	/* cada fila se lee hasta +extra_offset+4 y el objeto esta en +172 */
	if (row_size < 176 || row_size < extra_offset + 4)
		return -1;

	while (offset < size) {
		uint32_t rows, i;
		if (size - offset < 4)
			return -1;
		rows = lee_u32(data + offset);
		if (rows >= 20000)
			return -1;
		rows++;
		offset += 4;
		if ((size_t)rows > (size - offset) / row_size)
			return -1;
		for (i = 0; i < rows; i++) {
			const unsigned char *row;
			uint32_t object_id, start, end, extras;

			/* los extras de las filas anteriores pueden haber agotado el bloque */
			if (size - offset < row_size)
				return -1;
			row = data + offset;
			object_id = lee_u32(row + 172);
			start = lee_u32(row + 108);
			end = lee_u32(row + 112);
			extras = lee_u32(row + extra_offset);

			if (extras > 10000 || (size_t)extras > (size - offset - row_size) / 4)
				return -1;
			/* la epoca final cuenta: ver ee/techtree.h */
			if (start <= end && end <= EE_ECONOMY_EPOCHS) {
				uint32_t epoch;
				if (end > max_epoch)
					max_epoch = end;
				if (object_id < db->n_objects)
					for (epoch = start; epoch <= end && epoch < EE_ECONOMY_EPOCHS; epoch++)
						masks[object_id] |= (uint32_t)1u << epoch;
			}
			offset += row_size + (size_t)extras * 4;
		}
		groups++;
	}
	*n_epochs = max_epoch;
	return groups ? 0 : -1;
}

static int carga_epocas(const void *data, size_t size, ee_economy_db *db)
{
	const unsigned char *bytes = (const unsigned char *)data;
	uint32_t *masks = (uint32_t *)ee_calloc(db->n_objects, sizeof *masks);
	unsigned n_epochs = 0;
	int rc_base, rc_aoc;

	rc_base = lee_tech_layout(bytes, size, db, EE_DB_TECH_ROW_BASE, 264, masks, &n_epochs);
	if (rc_base == 0) {
		uint32_t i;
		for (i = 0; i < db->n_objects; i++)
			db->objects[i].epoch_mask = masks[i];
		db->n_epochs = n_epochs;
		free(masks);
		return 0;
	}
	memset(masks, 0, db->n_objects * sizeof *masks);
	rc_aoc = lee_tech_layout(bytes, size, db, EE_DB_TECH_ROW_AOC, 268, masks, &n_epochs);
	if (rc_aoc == 0) {
		uint32_t i;
		for (i = 0; i < db->n_objects; i++)
			db->objects[i].epoch_mask = masks[i];
		db->n_epochs = n_epochs;
		free(masks);
		return 0;
	}
	free(masks);
	return -1;
}

/* El mercante sale de los datos de un transporte: ni plazas ni armas, y disponible desde que
 * hay barcos. */
static void prepara_mercante(ee_economy_db *db)
{
	const ee_economy_object *base = ee_economy_get(db, EE_MERCHANT_BASE_ID);
	const ee_economy_object *primero = ee_economy_get(db, 313u);

	if (!base)
		return;
	db->merchant = *base;
	db->merchant.id = EE_MERCHANT_ID;
	snprintf(db->merchant.name, sizeof db->merchant.name, "Mercante");
	db->merchant.slots = 0;
	db->merchant.attack = 0.0f;
	if (primero)
		db->merchant.epoch_mask |= primero->epoch_mask;
}

int ee_economy_load(ee_ssa *archive, ee_economy_db *out)
{
	void *objects_data = NULL, *tech_data = NULL, *family_data = NULL;
	void *area_data = NULL, *set_data = NULL;
	size_t objects_size = 0, tech_size = 0, family_size = 0, area_size = 0, set_size = 0;
	uint32_t i;
	int rc = -1;

	if (!archive || !out)
		return -1;
	memset(out, 0, sizeof *out);
	if (lee_entrada(archive, "db/dbobjects.dat", &objects_data, &objects_size) != 0 ||
		carga_objetos(objects_data, objects_size, out) != 0)
		goto done;
	if (lee_entrada(archive, "db/dbtechtree.dat", &tech_data, &tech_size) != 0 ||
		carga_epocas(tech_data, tech_size, out) != 0)
		goto done;
	if (lee_entrada(archive, "db/dbfamily.dat", &family_data, &family_size) == 0 &&
		carga_familias(family_data, family_size, out) != 0)
		goto done;
	(void)lee_entrada(archive, "db/dbareaeffect.dat", &area_data, &area_size);
	(void)lee_entrada(archive, "db/dbunitset.dat", &set_data, &set_size);
	out->n_sets = cuenta_filas((const unsigned char *)set_data, set_size, EE_DB_SET_ROW);
	if (out->n_sets > 0) {
		out->sets = (unsigned char *)set_data;
		set_data = NULL;
	}
	carga_areas((const unsigned char *)area_data, area_size, out);
	for (i = 0; i < out->n_objects; i++)
		if (ee_economy_in_set(out, EE_DB_SET_SKIP_LINE, &out->objects[i]))
			out->objects[i].indirect_fire = 1;
	prepara_mercante(out);
	(void)ee_mejoras_carga(archive, out); /* detras: el mercante no se mejora */
	ee_aviones_b_objetos(out); /* y estos si, como los suyos */
	rc = 0;

done:
	free(objects_data);
	free(tech_data);
	free(family_data);
	free(area_data);
	free(set_data);
	if (rc != 0)
		ee_economy_free(out);
	return rc;
}

void ee_economy_free(ee_economy_db *db)
{
	if (!db)
		return;
	free(db->objects);
	free(db->multipliers);
	free(db->healing);
	free(db->sets);
	memset(db, 0, sizeof *db);
}

const ee_economy_object *ee_economy_get(const ee_economy_db *db, uint32_t id)
{
	if (db && id == EE_MERCHANT_ID)
		return db->merchant.id ? &db->merchant : NULL;
	if (!db || !db->objects || id == 0 || id >= db->n_objects || db->objects[id].id != id)
		return NULL;
	return &db->objects[id];
}

int ee_economy_available(const ee_economy_object *object, unsigned epoch)
{
	return object && epoch < EE_ECONOMY_EPOCHS &&
		(object->epoch_mask & ((uint32_t)1u << epoch)) != 0;
}

float ee_economy_multiplier(const ee_economy_db *db, const ee_economy_object *attacker,
		const ee_economy_object *target)
{
	if (!db || !db->multipliers || !attacker || !target ||
		attacker->attack_class >= EE_FAMILY_CLASSES || target->family >= db->n_families)
		return 1.0f;
	return (float)db->multipliers[(size_t)target->family * EE_FAMILY_CLASSES +
		attacker->attack_class] / 100.0f;
}

static float ms_por_unidad(const ee_economy_object *gatherer,
		const ee_economy_object *source)
{
	if (!gatherer || !source)
		return 0.0f;
	switch (source->resource_type) {
	case EE_RESOURCE_FOOD:
		if (source->id == 42)
			return gatherer->gather_farm;
		if (source->id == 55)
			return gatherer->gather_forage;
		return gatherer->gather_hunt;
	case EE_RESOURCE_WOOD: return gatherer->gather_wood;
	case EE_RESOURCE_STONE: return gatherer->gather_stone;
	case EE_RESOURCE_GOLD: return gatherer->gather_gold;
	case EE_RESOURCE_IRON: return gatherer->gather_iron;
	default: return 0.0f;
	}
}

float ee_economy_gather_rate(const ee_economy_object *gatherer,
		const ee_economy_object *source)
{
	float ms = ms_por_unidad(gatherer, source);

	return ms > 0.0f ? 1000.0f / ms : 0.0f;
}

uint32_t ee_economy_gather_attribute(const ee_economy_object *source)
{
	if (!source)
		return 0;
	switch (source->resource_type) {
	case EE_RESOURCE_FOOD:
		return source->id == 42 ? EE_ATTRIBUTE_GATHER_FARM :
			source->id == 55 ? EE_ATTRIBUTE_GATHER_FORAGE : EE_ATTRIBUTE_GATHER_HUNT;
	case EE_RESOURCE_WOOD: return EE_ATTRIBUTE_GATHER_WOOD;
	case EE_RESOURCE_STONE: return EE_ATTRIBUTE_GATHER_STONE;
	case EE_RESOURCE_GOLD: return EE_ATTRIBUTE_GATHER_GOLD;
	case EE_RESOURCE_IRON: return EE_ATTRIBUTE_GATHER_IRON;
	default: return 0;
	}
}

float ee_economy_gather_rate_with(const ee_economy_object *gatherer,
		const ee_economy_object *source, float mejoras)
{
	float parte = 1.0f + mejoras;

	/* las cinco de los datos dejan el tiempo en algo mas de la mitad */
	if (!(parte > 0.1f))
		parte = 0.1f;
	return ee_economy_gather_rate(gatherer, source) / parte;
}

int ee_economy_fishes(uint32_t object_id)
{
	return object_id == 108 || object_id == 109 || object_id == 211 || object_id == 332 ||
		object_id == 365;
}

int ee_economy_can_gather(const ee_economy_object *gatherer,
		const ee_economy_object *source, unsigned epoch)
{
	if (!ee_economy_available(gatherer, epoch) || !source ||
		source->resource_type < EE_RESOURCE_FOOD || source->resource_type > EE_RESOURCE_IRON ||
		source->resource_amount <= 0.0f || !(ee_economy_gather_rate(gatherer, source) > 0.0f))
		return 0;
	if ((source->id == EE_FISH_ID) != ee_economy_fishes(gatherer->id))
		return 0;
	return source->epoch_mask == 0 || ee_economy_available(source, epoch);
}

const char *ee_economy_epoch_name(unsigned epoch)
{
	static const char *const names[EE_ECONOMY_EPOCHS] = {
		"Prehistoria", "Piedra", "Cobre", "Bronce", "Alta Edad Media", "Edad Media",
		"Renacimiento", "Imperial", "Industrial", "Atomica I", "Atomica II",
		"Atomica Moderna", "Digital", "Nano", "Espacial", "desconocida"
	};
	return epoch < EE_ECONOMY_EPOCHS ? names[epoch] : "desconocida";
}

const char *ee_economy_resource_name(unsigned resource_type)
{
	switch (resource_type) {
	case EE_RESOURCE_FOOD: return "comida";
	case EE_RESOURCE_WOOD: return "madera";
	case EE_RESOURCE_STONE: return "piedra";
	case EE_RESOURCE_GOLD: return "oro";
	case EE_RESOURCE_IRON: return "hierro";
	default: return "desconocido";
	}
}
