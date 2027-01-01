/* SPDX-License-Identifier: GPL-3.0-only */
/* Lectura conservadora del arbol tecnologico (db/dbtechtree.dat). */
#include "ee/techtree.h"
#include "ee/aviones-b.h"

#include "ee/ee.h"

#include <stdlib.h>
#include <string.h>

/* Desplazamientos comunes a las dos disposiciones (base y AoC). */
#define EE_TECH_OFF_SEQ 100u
#define EE_TECH_OFF_ID 104u
#define EE_TECH_OFF_START 108u
#define EE_TECH_OFF_END 112u
#define EE_TECH_OFF_EVENT 116u
#define EE_TECH_OFF_WOOD 124u
#define EE_TECH_OFF_STONE 128u
#define EE_TECH_OFF_GOLD 136u
#define EE_TECH_OFF_IRON 144u
#define EE_TECH_OFF_FOOD 148u
#define EE_TECH_OFF_TIME 152u
#define EE_TECH_OFF_REQ_TECH 156u
#define EE_TECH_OFF_REQ_POWER 160u
#define EE_TECH_OFF_OBJECT 172u
#define EE_TECH_OFF_BUTTON 176u
#define EE_TECH_OFF_IS_OBJECT 180u
#define EE_TECH_OFF_LANGUAGE 184u
#define EE_TECH_OFF_TYPE 188u
#define EE_TECH_OFF_CALAMITY 204u
#define EE_TECH_OFF_HOTKEY 208u
#define EE_TECH_OFF_FACTORS 228u
#define EE_TECH_OFF_FLAGS 244u

#define EE_EVENT_COUNT_OFFSET 104u
#define EE_EVENT_HEADER 108u
#define EE_EFFECT_ROW_BASE 68u
#define EE_EFFECT_ROW_AOC 88u

typedef struct {
	size_t row_size;
	size_t off_epoch_number;
	size_t off_advance;
	size_t off_min_id;
	size_t off_last_builder;
	size_t off_n_builders;
} ee_tech_layout;

static const ee_tech_layout disposicion_base = {
	268u, 248u, 252u, 256u, 260u, 264u
};

static const ee_tech_layout disposicion_aoc = {
	272u, 252u, 256u, 260u, 264u, 268u
};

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

static uint32_t normaliza_nulo(uint32_t value)
{
	return value == 0xFFFFFFFFu ? 0u : value;
}

static int lee_entrada(ee_ssa *archive, const char *path, void **data, size_t *size)
{
	int index = ee_ssa_find(archive, path);

	if (index < 0)
		return -1;
	return ee_ssa_read(archive, (uint32_t)index, data, size);
}

typedef struct {
	size_t n_groups;
	size_t n_nodes;
	size_t n_builders;
} ee_tech_count;

/* Primera pasada: valida la disposicion y cuenta grupos, filas con nombre y
 * constructores. */
static int cuenta_tech(const unsigned char *bytes, size_t size,
		const ee_tech_layout *layout, ee_tech_count *cuenta)
{
	size_t offset = 0;
	size_t grupo = 0;

	cuenta->n_groups = 0;
	cuenta->n_nodes = 0;
	cuenta->n_builders = 0;
	while (offset < size) {
		uint32_t bruto, filas, i;

		if (size - offset < 4 || grupo >= EE_TECHTREE_MAX_EPOCHS)
			return -1;
		bruto = lee_u32(bytes + offset);
		if (bruto >= 20000)
			return -1;
		filas = bruto + 1;
		offset += 4;
		if ((size_t)filas > (size - offset) / layout->row_size)
			return -1;
		for (i = 0; i < filas; i++) {
			const unsigned char *row;
			uint32_t extras;

			if (size - offset < layout->row_size)
				return -1;
			row = bytes + offset;
			extras = lee_u32(row + layout->off_n_builders);
			if (extras > 10000 ||
					(size_t)extras > (size - offset - layout->row_size) / 4)
				return -1;
			if (i == 0) {
				/* la primera fila del grupo es la tecnologia de epoca */
				if (row[0] == '\0' ||
						lee_u32(row + EE_TECH_OFF_ID) != (uint32_t)grupo ||
						lee_u32(row + EE_TECH_OFF_TYPE) != EE_TECH_TYPE_EPOCH)
					return -1;
			}
			if (row[0] != '\0') {
				uint32_t inicio = lee_u32(row + EE_TECH_OFF_START);
				uint32_t fin = lee_u32(row + EE_TECH_OFF_END);

				if (inicio > EE_TECHTREE_MAX_EPOCHS ||
						fin > EE_TECHTREE_MAX_EPOCHS)
					return -1;
				cuenta->n_nodes++;
				cuenta->n_builders += extras;
			}
			offset += layout->row_size + (size_t)extras * 4;
		}
		grupo++;
	}
	if (offset != size || grupo == 0 || cuenta->n_nodes < grupo)
		return -1;
	cuenta->n_groups = grupo;
	return 0;
}

static void copia_nombre(char *dest, const unsigned char *row)
{
	size_t i;

	for (i = 0; i < EE_TECHTREE_NAME_MAX && row[i] != '\0'; i++)
		dest[i] = (char)row[i];
	dest[i] = '\0';
}

/* Segunda pasada: rellena las filas con nombre y sus listas de constructores. */
static int carga_disposicion(const unsigned char *bytes, size_t size,
		const ee_tech_layout *layout, int disposicion_aoc, ee_techtree_db *db)
{
	ee_tech_count cuenta;
	ee_tech_node *nodes;
	ee_tech_epoch *epochs;
	uint32_t *constructores = NULL;
	size_t offset = 0, grupo = 0, nodo = 0, cursor = 0;

	if (cuenta_tech(bytes, size, layout, &cuenta) != 0)
		return -1;
	nodes = (ee_tech_node *)ee_calloc(cuenta.n_nodes, sizeof *nodes);
	epochs = (ee_tech_epoch *)ee_calloc(cuenta.n_groups, sizeof *epochs);
	if (cuenta.n_builders > 0)
		constructores = (uint32_t *)ee_calloc(cuenta.n_builders,
				sizeof *constructores);

	while (offset < size) {
		uint32_t filas = lee_u32(bytes + offset) + 1;
		uint32_t i;

		offset += 4;
		for (i = 0; i < filas; i++) {
			const unsigned char *row = bytes + offset;
			uint32_t extras = lee_u32(row + layout->off_n_builders);

			if (row[0] != '\0') {
				ee_tech_node *n = &nodes[nodo];
				uint32_t k;

				copia_nombre(n->name, row);
				n->seq_number = lee_u32(row + EE_TECH_OFF_SEQ);
				n->tech_id = lee_u32(row + EE_TECH_OFF_ID);
				n->epoch = (unsigned)grupo;
				n->start_epoch = lee_u32(row + EE_TECH_OFF_START);
				n->end_epoch = lee_u32(row + EE_TECH_OFF_END);
				n->event_id = lee_u32(row + EE_TECH_OFF_EVENT);
				n->cost[EE_RESOURCE_WOOD] = lee_u32(row + EE_TECH_OFF_WOOD);
				n->cost[EE_RESOURCE_STONE] = lee_u32(row + EE_TECH_OFF_STONE);
				n->cost[EE_RESOURCE_GOLD] = lee_u32(row + EE_TECH_OFF_GOLD);
				n->cost[EE_RESOURCE_IRON] = lee_u32(row + EE_TECH_OFF_IRON);
				n->cost[EE_RESOURCE_FOOD] = lee_u32(row + EE_TECH_OFF_FOOD);
				n->build_time = lee_u32(row + EE_TECH_OFF_TIME);
				n->requires_tech = normaliza_nulo(lee_u32(row + EE_TECH_OFF_REQ_TECH));
				n->requires_power = normaliza_nulo(lee_u32(row + EE_TECH_OFF_REQ_POWER));
				n->object_id = normaliza_nulo(lee_u32(row + EE_TECH_OFF_OBJECT));
				n->button_id = lee_u32(row + EE_TECH_OFF_BUTTON);
				n->object_flags = lee_u32(row + EE_TECH_OFF_IS_OBJECT);
				n->is_object = n->object_flags & 1u;
				n->language_id = lee_u32(row + EE_TECH_OFF_LANGUAGE);
				n->tech_type = lee_u32(row + EE_TECH_OFF_TYPE);
				n->calamity_id = lee_u32(row + EE_TECH_OFF_CALAMITY);
				n->hotkey_id = lee_u32(row + EE_TECH_OFF_HOTKEY);
				for (k = 0; k < 4; k++)
					n->cost_factor[k] = lee_f32(row + EE_TECH_OFF_FACTORS + 4u * k);
				n->flags = lee_u32(row + EE_TECH_OFF_FLAGS);
				n->epoch_number = (unsigned)lee_u32(row + layout->off_epoch_number);
				n->advance_buildings = lee_u32(row + layout->off_advance);
				n->epoch_min_id = lee_u32(row + layout->off_min_id);
				n->n_builders = extras;
				if (extras > 0) {
					n->builders = &constructores[cursor];
					for (k = 0; k < extras; k++) {
						constructores[cursor + k] = lee_u32(
								bytes + offset + layout->row_size + 4u * k);
					}
					cursor += extras;
				}
				if (i == 0) {
					ee_tech_epoch *e = &epochs[grupo];

					e->tech_id = n->tech_id;
					memcpy(e->name, n->name, sizeof e->name);
					e->epoch_number = n->epoch_number;
					e->min_tech_id = n->epoch_min_id;
					e->advance_buildings = n->advance_buildings;
					e->node_index = nodo;
				}
				nodo++;
			}
			offset += layout->row_size + (size_t)extras * 4;
		}
		grupo++;
	}
	db->nodes = nodes;
	db->n_nodes = cuenta.n_nodes;
	db->epochs = epochs;
	db->n_epochs = cuenta.n_groups;
	db->builder_ids = constructores;
	db->n_builder_ids = cuenta.n_builders;
	db->aoc_layout = disposicion_aoc;
	return 0;
}

static int carga_techtree(const void *data, size_t size, ee_techtree_db *db)
{
	const unsigned char *bytes = (const unsigned char *)data;

	if (!bytes || size < 4)
		return -1;
	if (carga_disposicion(bytes, size, &disposicion_base, 0, db) == 0)
		return 0;
	return carga_disposicion(bytes, size, &disposicion_aoc, 1, db);
}

/* Posicion del evento `evento` en dbevents.dat y cuantos efectos tiene; -1 si no
 * existe. */
static int busca_evento(const unsigned char *ev, size_t n_ev, uint32_t evento, size_t *donde,
		uint32_t *cuantos)
{
	size_t p = 0;
	uint32_t i, n;

	for (i = 0; ; i++) {
		if (p > n_ev || n_ev - p < EE_EVENT_HEADER)
			return -1;
		n = lee_u32(ev + p + EE_EVENT_COUNT_OFFSET);
		if (n > (n_ev - p - EE_EVENT_HEADER) / 4u)
			return -1;
		if (i == evento)
			break;
		p += EE_EVENT_HEADER + (size_t)n * 4u;
	}
	*donde = p + EE_EVENT_HEADER;
	*cuantos = n;
	return 0;
}

static void lee_efecto(const unsigned char *f, ee_tech_effect *e)
{
	e->absolute = lee_f32(f + 12);
	e->relative = lee_f32(f + 16);
	e->object = normaliza_nulo(lee_u32(f + 20));
	e->target = normaliza_nulo(lee_u32(f + 24));
	e->set = normaliza_nulo(lee_u32(f + 28));
	e->type = lee_u32(f + 32);
	e->tech = normaliza_nulo(lee_u32(f + 40));
	e->attribute = normaliza_nulo(lee_u32(f + 44));
	e->area = normaliza_nulo(lee_u32(f + 56));
}

/* Efectos de cada fila. Si faltan los archivos o no cuadran, el arbol se queda sin
 * ellos. */
static void carga_efectos(const unsigned char *ev, size_t n_ev, const unsigned char *ef,
		size_t n_ef, ee_techtree_db *db)
{
	size_t fila = db->aoc_layout ? EE_EFFECT_ROW_AOC : EE_EFFECT_ROW_BASE, i, total = 0, donde;
	uint32_t cuantos, k;

	if (!ev || !ef || n_ef % fila != 0)
		return;
	for (i = 0; i < db->n_nodes; i++)
		if (normaliza_nulo(db->nodes[i].event_id) &&
			busca_evento(ev, n_ev, db->nodes[i].event_id, &donde, &cuantos) == 0)
			total += cuantos;
	if (!total)
		return;
	db->effects = (ee_tech_effect *)ee_calloc(total, sizeof *db->effects);
	for (i = 0; i < db->n_nodes; i++) {
		ee_tech_node *n = &db->nodes[i];

		if (!normaliza_nulo(n->event_id) ||
			busca_evento(ev, n_ev, n->event_id, &donde, &cuantos) != 0)
			continue;
		n->effects = &db->effects[db->n_effects];
		for (k = 0; k < cuantos; k++) {
			uint32_t indice = lee_u32(ev + donde + (size_t)k * 4u);

			if (indice >= n_ef / fila)
				continue;
			lee_efecto(ef + (size_t)indice * fila, &db->effects[db->n_effects++]);
			n->n_effects++;
		}
	}
}

int ee_techtree_load(ee_ssa *archive, ee_techtree_db *out)
{
	void *data = NULL;
	size_t size = 0;
	int rc = -1;

	if (!archive || !out)
		return -1;
	memset(out, 0, sizeof *out);
	if (lee_entrada(archive, "db/dbtechtree.dat", &data, &size) == 0 &&
			carga_techtree(data, size, out) == 0)
		rc = 0;
	free(data);
	if (rc == 0) {
		void *eventos = NULL, *efectos = NULL;
		size_t n_eventos = 0, n_efectos = 0;

		if (lee_entrada(archive, "db/dbevents.dat", &eventos, &n_eventos) == 0 &&
			lee_entrada(archive, "db/dbeffects.dat", &efectos, &n_efectos) == 0)
			carga_efectos((const unsigned char *)eventos, n_eventos,
				(const unsigned char *)efectos, n_efectos, out);
		free(eventos);
		free(efectos);
		ee_aviones_b_tecnologias(out);
	}
	if (rc != 0)
		ee_techtree_free(out);
	return rc;
}

void ee_techtree_free(ee_techtree_db *db)
{
	if (!db)
		return;
	free(db->nodes);
	free(db->epochs);
	free(db->builder_ids);
	free(db->effects);
	memset(db, 0, sizeof *db);
}

const ee_tech_node *ee_techtree_get(const ee_techtree_db *db, uint32_t tech_id)
{
	size_t i;

	if (!db || !db->nodes)
		return NULL;
	for (i = 0; i < db->n_nodes; i++)
		if (db->nodes[i].tech_id == tech_id)
			return &db->nodes[i];
	return NULL;
}

uint32_t ee_techtree_max_id(const ee_techtree_db *db)
{
	uint32_t maximo = 0;
	size_t i;

	if (!db || !db->nodes)
		return 0;
	for (i = 0; i < db->n_nodes; i++)
		if (db->nodes[i].tech_id > maximo)
			maximo = db->nodes[i].tech_id;
	return maximo;
}

const ee_tech_node *ee_techtree_for_object(const ee_techtree_db *db,
		uint32_t object_id)
{
	size_t i;

	if (!db || !db->nodes || object_id == 0)
		return NULL;
	for (i = 0; i < db->n_nodes; i++)
		if (db->nodes[i].object_id == object_id)
			return &db->nodes[i];
	return NULL;
}

const ee_tech_epoch *ee_techtree_epoch(const ee_techtree_db *db, unsigned epoch)
{
	if (!db || !db->epochs || epoch >= db->n_epochs)
		return NULL;
	return &db->epochs[epoch];
}

const ee_tech_node *ee_techtree_epoch_node(const ee_techtree_db *db, unsigned epoch)
{
	const ee_tech_epoch *e = ee_techtree_epoch(db, epoch);

	return e ? &db->nodes[e->node_index] : NULL;
}

int ee_tech_available_in_epoch(const ee_tech_node *node, unsigned epoch)
{
	if (!node || epoch >= EE_TECHTREE_MAX_EPOCHS)
		return 0;
	return epoch >= node->start_epoch && epoch <= node->end_epoch;
}

int ee_tech_type_is_research(uint32_t tech_type)
{
	return tech_type == EE_TECH_TYPE_IMPROVEMENT ||
		tech_type == EE_TECH_TYPE_REPLACE ||
		tech_type == EE_TECH_TYPE_UPGRADE ||
		tech_type == EE_TECH_TYPE_GARRISON_UPGRADE;
}

int ee_tech_node_is_research(const ee_tech_node *node)
{
	return node && ee_tech_type_is_research(node->tech_type);
}

int ee_tech_node_can_be_offered(const ee_tech_node *node,
		uint32_t builder_object_id)
{
	uint32_t i;

	if (!node || builder_object_id == 0)
		return 0;
	for (i = 0; i < node->n_builders; i++)
		if (node->builders[i] == builder_object_id)
			return 1;
	return 0;
}

int ee_tech_node_affordable(const ee_tech_node *node,
		const float stock[EE_TECHTREE_RESOURCES])
{
	unsigned r;

	if (!node || !stock)
		return 0;
	for (r = 0; r < EE_TECHTREE_RESOURCES; r++)
		if ((float)node->cost[r] > stock[r])
			return 0;
	return 1;
}

size_t ee_techtree_nodes_of_builder(const ee_techtree_db *db,
		uint32_t builder_object_id, const ee_tech_node **out, size_t max)
{
	size_t i, escrita = 0;

	if (!db || !db->nodes || !out || max == 0)
		return 0;
	for (i = 0; i < db->n_nodes && escrita < max; i++) {
		if (ee_tech_node_can_be_offered(&db->nodes[i], builder_object_id))
			out[escrita++] = &db->nodes[i];
	}
	return escrita;
}

size_t ee_techtree_unlocked_by(const ee_techtree_db *db, uint32_t tech_id,
		const ee_tech_node **out, size_t max)
{
	size_t i, escrita = 0;

	if (!db || !db->nodes || !out || max == 0 || tech_id == 0)
		return 0;
	for (i = 0; i < db->n_nodes && escrita < max; i++) {
		if (db->nodes[i].requires_tech == tech_id)
			out[escrita++] = &db->nodes[i];
	}
	return escrita;
}

const char *ee_techtree_type_name(uint32_t tech_type)
{
	switch (tech_type) {
	case EE_TECH_TYPE_IMPROVEMENT: return "mejora";
	case EE_TECH_TYPE_OBJECT: return "objeto";
	case EE_TECH_TYPE_EPOCH: return "epoca";
	case EE_TECH_TYPE_REPLACE: return "reemplazo";
	case EE_TECH_TYPE_WONDER: return "maravilla";
	case EE_TECH_TYPE_CALAMITY: return "calamidad";
	case EE_TECH_TYPE_WALL: return "muralla";
	case EE_TECH_TYPE_UPGRADE: return "mejora de clase";
	case EE_TECH_TYPE_GARRISON_UPGRADE: return "mejora de guarnicion";
	case EE_TECH_TYPE_UNKNOWN: return "desconocido";
	default: return "desconocido";
	}
}
