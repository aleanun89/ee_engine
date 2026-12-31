/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: granjas alrededor de un granero.
 *
 * Reglas sueltas, sin partida. Medido en los escenarios (docs/FORMATOS.md): las granjas,
 * de 2 x 2 celdas, van pegadas a un granero del mismo tamano, en los ocho huecos que lo
 * rodean. Cada una da trabajo a un solo ciudadano y no se agota, segun el manual; en los
 * datos tiene 300000 de comida, como las minas.
 *
 * Una granja es un edificio y, a la vez, una fuente de comida. El registro ee_granjas une
 * las dos cosas: al caer la granja su fuente queda vacia en su sitio, sin mover las demas,
 * y la aprovecha la siguiente que se plante. */
#ifndef EE_GRANJAS_H
#define EE_GRANJAS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EE_GRANJA_ID 42u
#define EE_GRANERO_ID 52u
#define EE_GRANERO_MEJORADO_ID 698u /* en lo que se convierte al llenarse */
#define EE_GRANJAS_POR_GRANERO 8

/* Recolectores que caben a la vez en una fuente de ese objeto. */
int ee_fuente_plazas(uint32_t object_id);

/* Hueco `k` (0..7) de un granero: lo que hay de su centro al de la granja, en celdas del
 * marco del juego. Primero los cuatro lados, que quedan mas cerca, y despues las esquinas. */
void ee_granja_hueco(int k, float *da, float *db);
/* El hueco que ocupa una granja a esa distancia del granero, o -1 si no esta en ninguno. */
int ee_granja_en_hueco(float da, float db);
/* El primero que no este en `ocupados` (un bit por hueco), o -1. Quien llama pone tambien
 * los que no valen por el terreno o por lo que tengan encima. */
int ee_granja_libre(unsigned ocupados);

/* Edificio en el que se convierte un granero con `dentro` ciudadanos de `caben`, o 0. */
uint32_t ee_granero_lleno(uint32_t object_id, int dentro, int caben);

typedef struct {
	int fuente;
	int granja; /* la entidad, o -1 si la fuente esta vacia */
} ee_granja_lazo;

typedef struct {
	ee_granja_lazo *lazos;
	size_t n, caben;
} ee_granjas;

void ee_granjas_libera(ee_granjas *g);
/* Fuente vacia que puede usar una granja nueva, o -1: entonces quien llama anade una. */
int ee_granjas_reutiliza(const ee_granjas *g);
/* Une una fuente con su granja. */
void ee_granjas_une(ee_granjas *g, int fuente, int granja);
/* La granja ha caido: devuelve su fuente, que quien llama tiene que dejar a cero, o -1. */
int ee_granjas_quita(ee_granjas *g, int granja);
int ee_granjas_fuente(const ee_granjas *g, int granja);
/* La granja de esa fuente, o -1 si es del mapa o esta vacia. */
int ee_granjas_granja(const ee_granjas *g, int fuente);

#ifdef __cplusplus
}
#endif

#endif /* EE_GRANJAS_H */
