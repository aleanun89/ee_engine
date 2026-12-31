/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: lo que cada jugador recuerda de los demas.
 *
 * Mientras un jugador ve algo ajeno se apunta como esta. Al perderlo de vista queda el
 * ultimo apunte: el edificio se sigue dibujando como se vio, aunque haya crecido o caido,
 * hasta que se vuelve a ver el sitio. Las unidades tambien se apuntan, para que la IA decida
 * con lo que sabe; su recuerdo caduca (EE_RECUERDO_MOVIL).
 *
 * Quienes han visto lo mismo comparten apunte, con un bit por jugador. */
#ifndef EE_RECUERDO_H
#define EE_RECUERDO_H

#include "ee/vision.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Como se ve una entidad ahora mismo. */
typedef struct {
	uint32_t tipo;
	uint32_t aspecto;    /* lo que el dibujo necesite: grafico, pieza de muro, obra... */
	int dueno;
	float x, y, dir_x, dir_y;
	float medio;         /* medio lado de la huella */
	float vida;          /* parte de la vida, de 0 a 1 */
	int movil;
	ee_jugadores la_ven; /* ee_oculto_quien_ve: cuenta la vision y la ocultacion */
} ee_foto;

/* Fotografia la entidad `i`; 0 si no existe o no se recuerda. */
typedef int (*ee_foto_de)(const void *datos, size_t i, ee_foto *foto);

typedef struct {
	ee_foto foto;
	int entidad;
	ee_jugadores quien; /* los que lo recuerdan asi; 0, hueco libre */
	float cuando;       /* hora de la partida en que se vio por ultima vez */
	int siguiente;      /* otro apunte de la misma entidad, o -1 */
} ee_recuerdo;

typedef struct {
	ee_recuerdo *lista;
	size_t n, caben;
	int libre;          /* primer hueco, o -1 */
	int *cabeza;        /* primer apunte de cada entidad, o -1 */
	size_t entidades;
	size_t cursor;
	float avance;
} ee_recuerdos;

void ee_recuerdos_crea(ee_recuerdos *r);
void ee_recuerdos_libera(ee_recuerdos *r);
size_t ee_recuerdos_memoria(const ee_recuerdos *r);

/* Repasa las entidades y los apuntes, repartidos en EE_VISION_PERIODO. `ahora` es la hora de
 * la partida. Despues de ee_vision_paso. */
void ee_recuerdos_paso(ee_recuerdos *r, const ee_vision *v, ee_foto_de foto, const void *datos,
		size_t n, float ahora, float dt);
void ee_recuerdos_completa(ee_recuerdos *r, const ee_vision *v, ee_foto_de foto,
		const void *datos, size_t n, float ahora);

/* El apunte `i` si lo recuerda ese jugador, o NULL. Para recorrerlos, de 0 a r->n - 1. Quien
 * dibuja se salta los de las entidades que ahora mismo ve (ee_oculto_ve). */
const ee_recuerdo *ee_recuerdos_de(const ee_recuerdos *r, size_t i, int jugador);
/* Lo que el jugador recuerda de una entidad, o NULL. */
const ee_recuerdo *ee_recuerdos_busca(const ee_recuerdos *r, size_t entidad, int jugador);

#ifdef __cplusplus
}
#endif

#endif /* EE_RECUERDO_H */
