/* SPDX-License-Identifier: GPL-3.0-only */
/* Lo que el panel de investigacion cuenta de cada tecnologia: como se llama, en que pestana
 * va, en que orden y que le falta. */
#include <stdio.h>
#include <string.h>

#include "ee-play.h"

#define TIPOS_VISTOS 4096u /* mas que objetos hay en los datos */

/* Los datos traen los nombres en ingles: estos son los de aqui. Las que cambian una unidad por
 * otra no estan: se llaman como la nueva. */
static const struct {
	uint32_t id;
	int grupo;
	const char *nombre;
} conocidas[] = {
	{ 2050u, TEC_ECONOMIA, "Herramientas con mango" },
	{ 3052u, TEC_ECONOMIA, "Regad\xedo" },
	{ 3061u, TEC_ECONOMIA, "Hacha de mano" },
	{ 3062u, TEC_ECONOMIA, "Herramientas afiladas" },
	{ 3064u, TEC_CIUDAD, "Hierbas medicinales" },
	{ 4008u, TEC_CIUDAD, "Juramento hipocr\xe1tico" },
	{ 4059u, TEC_CIUDAD, "Polea" },
	{ 4061u, TEC_CIUDAD, "Murallas y torres de bronce" },
	{ 4091u, TEC_ECONOMIA, "Fundici\xf3n de metales" },
	{ 4092u, TEC_ECONOMIA, "Cincel templado" },
	{ 5006u, TEC_CIUDAD, "Farmacia" },
	{ 5020u, TEC_ECONOMIA, "Cetrer\xed" "a" },
	{ 5021u, TEC_ECONOMIA, "Sierra de hierro" },
	{ 5087u, TEC_CIUDAD, "Anatom\xed" "a comparada" },
	{ 5088u, TEC_MAR, "Atagu\xed" "a" },
	{ 6050u, TEC_ECONOMIA, "Amalgama" },
	{ 6051u, TEC_CIUDAD, "Murallas y torres medievales" },
	{ 6070u, TEC_ECONOMIA, "Arado de ruedas" },
	{ 6093u, TEC_ECONOMIA, "Miner\xed" "a de pozo" },
	{ 7002u, TEC_CIUDAD, "Cuarentena" },
	{ 7064u, TEC_ECONOMIA, "Cabrestante" },
	{ 7086u, TEC_CIUDAD, "Anatom\xed" "a humana" },
	{ 8005u, TEC_CIUDAD, "Ortopedia" },
	{ 8011u, TEC_ECONOMIA, "Conservaci\xf3n de la tierra" },
	{ 8013u, TEC_CIUDAD, "Hormig\xf3n reforzado" },
	{ 8070u, TEC_CIUDAD, "Murallas y torres imperiales" },
	{ 8075u, TEC_ECONOMIA, "Silvicultura" },
	{ 8077u, TEC_MAR, "Dique seco" },
	{ 9000u, TEC_ECONOMIA, "M\xe1quina de vapor" },
	{ 9010u, TEC_CIUDAD, "Anestesia" },
	{ 9022u, TEC_ECONOMIA, "Cercado de tierras" },
	{ 9030u, TEC_ECONOMIA, "Explosivos de miner\xed" "a" },
	{ 9062u, TEC_CIUDAD, "Pasteurizaci\xf3n" },
	{ 10053u, TEC_CIUDAD, "Murallas y torres at\xf3micas" },
	{ 10061u, TEC_CIUDAD, "Vitaminas" },
	{ 10066u, TEC_ECONOMIA, "Perforadoras de percusi\xf3n" },
	{ 11024u, TEC_CIUDAD, "Investigaci\xf3n del ADN" },
	{ 11032u, TEC_ECONOMIA, "Legislaci\xf3n ambiental" },
	{ 11033u, TEC_ECONOMIA, "Tala mecanizada" },
	{ 11045u, TEC_MAR, "Reparaciones submarinas" },
	{ 12005u, TEC_CIUDAD, "Normas de construcci\xf3n" },
	{ 12012u, TEC_ECONOMIA, "Pesticidas" },
	{ 12051u, TEC_CIUDAD, "Resonancia magn\xe9tica" },
	{ 12058u, TEC_ECONOMIA, "Horno de ox\xedgeno" },
	{ 12059u, TEC_ECONOMIA, "Miner\xed" "a hidr\xe1ulica" },
	{ 13025u, TEC_ECONOMIA, "Autosuficiencia" },
	{ 13051u, TEC_CIUDAD, "Murallas y torres digitales" },
	{ 13071u, TEC_CIUDAD, "Ingenier\xed" "a gen\xe9tica" },
	{ 14000u, TEC_CIUDAD, "Cibern\xe9tica" },
	{ 14002u, TEC_ECONOMIA, "Hidropon\xed" "a" },
	{ 14028u, TEC_ECONOMIA, "Manipulaci\xf3n at\xf3mica" },
	{ 14029u, TEC_ECONOMIA, "Miner\xed" "a del n\xfa" "cleo" },
	{ 15011u, TEC_CIUDAD, "Murallas y torres espaciales" },
	{ 15036u, TEC_ECONOMIA, "Granjas rob\xf3ticas" },
};

const char *const tec_grupo_nombre[TEC_GRUPOS] = {
	"Todas", "Econom\xed" "a", "Ciudad", "Tierra", "Mar", "Aire"
};

static int cual_conocida(uint32_t tech_id)
{
	int i;

	for (i = 0; i < (int)(sizeof conocidas / sizeof conocidas[0]); i++)
		if (conocidas[i].id == tech_id)
			return i;
	return -1;
}

/* El primer cambio de una unidad por otra que trae la tecnologia, o NULL. */
static const ee_tech_effect *cambio_de(const ee_tech_node *node)
{
	uint32_t k;

	for (k = 0; node && k < node->n_effects; k++)
		if (node->effects[k].type == EE_EFFECT_CONVERT && node->effects[k].target)
			return &node->effects[k];
	return NULL;
}

void tec_nombre(const ee_sk_match *m, uint32_t tech_id, char *buf, size_t n)
{
	const ee_tech_node *node = m->techtree ? ee_techtree_get(m->techtree, tech_id) : NULL;
	const ee_tech_effect *cambio = cambio_de(node);
	int i = cual_conocida(tech_id);

	snprintf(buf, n, "%s", i >= 0 ? conocidas[i].nombre : cambio ?
		hud_nombre_objeto(m, cambio->target) : node ? node->name : "?");
}

int tec_texto_cambio(const ee_sk_match *m, uint32_t tech_id, char *buf, size_t n)
{
	const ee_tech_node *node = m->techtree ? ee_techtree_get(m->techtree, tech_id) : NULL;
	const ee_tech_effect *cambio = cambio_de(node);

	if (!cambio)
		return 0;
	if (cual_conocida(tech_id) >= 0)
		snprintf(buf, n, "Refuerza las murallas, las puertas y las torres");
	else
		snprintf(buf, n, "Sustituye a: %s", hud_nombre_objeto(m, cambio->object));
	return 1;
}

static int grupo_de(const ee_sk_match *m, const ee_tech_node *node)
{
	const ee_tech_effect *cambio = cambio_de(node);
	int i = cual_conocida(node->tech_id);
	const ee_economy_object *o;
	ee_sk_entity e;

	if (i >= 0)
		return conocidas[i].grupo;
	if (!cambio)
		return TEC_CIUDAD;
	o = m->economy ? ee_economy_get(m->economy, cambio->target) : NULL;
	if (o && o->air)
		return TEC_AIRE;
	memset(&e, 0, sizeof e);
	e.type_id = cambio->target;
	e.alive = 1;
	return ee_sk_is_vessel(m, &e) ? TEC_MAR : TEC_TIERRA;
}

/* Las que se pueden pedir ya, aunque falten recursos; las que esperan a otra; las que no tienen
 * donde; y las de otra epoca. Que falten recursos no cuenta: la lista bailaria. */
static int puesto_de(const ee_sk_match *m, const ee_tech_node *node, const unsigned char *tengo)
{
	uint32_t k;

	if (node->start_epoch > m->epoch[mi_equipo])
		return 3;
	for (k = 0; k < node->n_builders; k++)
		if (node->builders[k] < TIPOS_VISTOS && tengo[node->builders[k]])
			break;
	if (k == node->n_builders)
		return 2;
	return node->requires_tech && !ee_sk_research_done(m, mi_equipo, node->requires_tech);
}

size_t tec_lista(const play_game *g, int grupo, uint32_t *ids, size_t max, int *listas)
{
	const ee_sk_match *m = &g->skirmish;
	uint32_t todas[EE_HUD_OFERTAS];
	unsigned char tengo[TIPOS_VISTOS] = { 0 }, puesto[EE_HUD_OFERTAS], de[EE_HUD_OFERTAS];
	size_t total = ee_sk_research_offers(m, todas, EE_HUD_OFERTAS), i, n = 0;
	int p;

	if (listas)
		memset(listas, 0, TEC_GRUPOS * sizeof *listas);
	if (!total)
		return 0;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (e->team == mi_equipo && e->type_id < TIPOS_VISTOS && ee_sk_produces(e))
			tengo[e->type_id] = 1;
	}
	for (i = 0; i < total; i++) {
		const ee_tech_node *node = ee_techtree_get(m->techtree, todas[i]);

		puesto[i] = 255;
		if (!node || ee_sk_research_done(m, mi_equipo, todas[i]) ||
			!ee_sk_research_open(m, mi_equipo, todas[i]) ||
			node->end_epoch < m->epoch[mi_equipo])
			continue;
		puesto[i] = (unsigned char)puesto_de(m, node, tengo);
		de[i] = (unsigned char)grupo_de(m, node);
		if (listas && !puesto[i]) {
			listas[TEC_TODAS]++;
			listas[de[i]]++;
		}
	}
	for (p = 0; p < 4; p++)
		for (i = 0; i < total && n < max; i++)
			if (puesto[i] == p && (grupo == TEC_TODAS || de[i] == grupo))
				ids[n++] = todas[i];
	return n;
}

void tec_falta(const play_game *g, uint32_t tech_id, int estado, char *buf, size_t n)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_tech_node *node = m->techtree ? ee_techtree_get(m->techtree, tech_id) : NULL;
	char otra[96];

	if (node && node->start_epoch > m->epoch[mi_equipo]) {
		snprintf(buf, n, "Desde: %s", hud_etiqueta(ee_economy_epoch_name(node->start_epoch)));
	} else if (node && estado == EE_SK_TECH_SIN_EDIFICIO && node->n_builders) {
		snprintf(buf, n, "Necesita %s", hud_nombre_objeto(m, node->builders[0]));
	} else if (node && estado == EE_SK_TECH_REQUISITO && node->requires_tech) {
		tec_nombre(m, node->requires_tech, otra, sizeof otra);
		snprintf(buf, n, "Antes: %s", otra);
	} else {
		snprintf(buf, n, "%s", texto_estado_tech(estado));
	}
}
