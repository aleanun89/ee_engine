/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: zonas protegidas de los templos y las universidades.
 *
 * No conoce la partida: recibe edificios terminados y contesta por puntos del mapa. Las
 * distancias son las de quien llama (en la partida, celdas de la rejilla).
 *
 * - De que protege cada edificio lo dice UNA tabla, `ee_zonas_reparto`: el templo, de las
 *   calamidades; la universidad, de las conversiones. Es lo que dicen la guia y el manual,
 *   lo que apoyan los nombres de los datos y lo que ha decidido el usuario.
 * - La zona es un circulo y el borde esta dentro. De una unidad o de un edificio cuenta su
 *   centro.
 * - La universidad protege a los suyos y a sus aliados, no a los enemigos que se acerquen.
 * - El templo protege el SITIO, sea de quien sea: dentro no se puede invocar ninguna
 *   calamidad, y las que vienen de fuera no tocan a nadie que este dentro. Lo dice el
 *   manual. Tambien esta en la tabla.
 * - Lanzar o convertir DESDE dentro si se puede: cuenta donde esta la victima.
 */
#ifndef EE_ZONAS_H
#define EE_ZONAS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
	EE_PROTEGE_CONVERSION = 1,
	EE_PROTEGE_CALAMIDAD = 2
};

/* Lo que da cada edificio. `a_todos`: de esas protecciones, las que valen para cualquiera
 * que este dentro y no solo para los suyos. */
typedef struct {
	uint32_t area; /* EE_AREA_TEMPLO o EE_AREA_UNIVERSIDAD (ee/religion.h) */
	unsigned protege, a_todos;
} ee_zonas_regla;

#define EE_ZONAS_REGLAS 2
extern const ee_zonas_regla ee_zonas_reparto[EE_ZONAS_REGLAS];

typedef struct {
	float x, y, radio;
	int equipo;         /* 0..15 */
	uint32_t area;      /* que edificio la da */
	unsigned protege, a_todos;
} ee_zona;

typedef struct {
	ee_zona *zonas;
	size_t n, caben;
	/* que zonas tocan cada casilla del mapa: indices en `lista` desde inicio[casilla] */
	int ancho, alto;
	int *inicio, *lista;
	size_t caben_lista;
} ee_zonas;

/* Hay que ponerlo todo a cero antes de usarlo por primera vez. */
void ee_zonas_free(ee_zonas *z);
/* Quita todas las zonas, sin soltar la memoria. */
void ee_zonas_vacia(ee_zonas *z);
/* Anade la de un edificio. `reglas` son las EE_ZONAS_REGLAS, o NULL para las del juego. */
void ee_zonas_pon(ee_zonas *z, const ee_zonas_regla *reglas, uint32_t area, int equipo, float x,
		float y, float radio);
/* Despues de anadirlas y antes de preguntar. */
void ee_zonas_prepara(ee_zonas *z, float ancho, float alto);

/* La primera zona que impide convertir a quien esta en ese punto, o -1. `bandos` tiene un
 * bit por jugador que lo ampara: el y sus aliados. */
int ee_zonas_conversion(const ee_zonas *z, float x, float y, unsigned bandos);
/* La primera que libra de las calamidades lo que hay en ese punto, o -1. */
int ee_zonas_calamidad(const ee_zonas *z, float x, float y, unsigned bandos);

/* De que protege un edificio con esa area: EE_PROTEGE_*, o 0. */
unsigned ee_zonas_protege(const ee_zonas_regla *reglas, uint32_t area);
/* Radio desde el centro del edificio: el de los datos se cuenta desde su pared, como en el
 * hospital (suposicion). Todo en celdas del marco del juego. */
float ee_zonas_radio(float radio_area, uint32_t lado_huella);

#ifdef __cplusplus
}
#endif

#endif /* EE_ZONAS_H */
