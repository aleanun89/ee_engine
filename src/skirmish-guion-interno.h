/* SPDX-License-Identifier: GPL-3.0-only */
/* Lo que comparten skirmish-guion.c, que mira el guion, y skirmish-guion-efectos.c, que lo hace. */
#ifndef EE_SKIRMISH_GUION_INTERNO_H
#define EE_SKIRMISH_GUION_INTERNO_H

#include "skirmish-interno.h"

/* Mas que lo que dura cualquier partida, y menos que lo que admite una guardada. */
#define EE_SG_SIEMPRE 1.0e8f
/* Objetos que solo sirven para marcar un sitio. */
#define EE_SG_BANDERA 237u
#define EE_SG_BANDERA_2 244u
#define EE_SG_CAMARA_ID 359u
#define EE_SG_BENGALA_ID 476u
#define EE_SG_BENGALA_2 477u
#define EE_SG_INVISIBLE 721u
#define EE_SG_FAMILIA_ANIMAL 17u

/* Unidades y fuentes que ha encontrado una busqueda: la ficha, o ~fuente. */
typedef struct {
	int32_t *v;
	size_t n, caben;
} ee_sg_lista;

#define lista_pon ee_ski_guion_lista_pon
#define busca_objeto ee_ski_guion_busca_objeto
#define equipos_de ee_ski_guion_equipos_de
#define guion_azar ee_ski_guion_azar
#define guion_cumple ee_ski_guion_cumple
#define guion_haz ee_ski_guion_haz
#define guion_dudosa ee_ski_guion_dudosa
#define guion_suceso ee_ski_guion_suceso
#define ficha_de ee_ski_guion_ficha_de
#define ficha_de_ref ee_ski_guion_ficha_de_ref
#define fuente_de_ref ee_ski_guion_fuente_de_ref
#define sitio_de ee_ski_guion_sitio_de
#define en_la_zona ee_ski_guion_en_la_zona
#define es_de_familia ee_ski_guion_es_de_familia
#define fija_objeto ee_ski_guion_fija_objeto
#define zona_centro ee_ski_guion_zona_centro
#define distancia_celdas ee_ski_guion_distancia_celdas
#define alcance_de ee_ski_guion_alcance_de
#define acaba_cine ee_ski_guion_acaba_cine
#define pon_marcas ee_ski_guion_pon_marcas

void lista_pon(ee_sg_lista *l, int32_t v);
/* Las unidades del objeto `objeto` (desde 1). 1 si hay las que pide. */
int busca_objeto(ee_sk_match *m, uint32_t objeto, ee_sg_lista *l);
/* Un bit por equipo de esa seleccion de jugador. `todos` (o NULL) dice si se pide que lo cumplan
 * todos y no alguno. */
unsigned equipos_de(const ee_sk_guion *q, const ee_sk_match *m, uint32_t seleccion, int *todos);
/* Del 0 al `n` - 1. */
uint32_t guion_azar(ee_sk_guion *q, uint32_t n);
int guion_cumple(ee_sk_match *m, const ee_guion_condicion *c);
void guion_haz(ee_sk_match *m, uint32_t efecto);
void guion_dudosa(ee_sk_guion *q, const char *que);
void guion_suceso(ee_sk_guion *q, int que, uint32_t efecto, int entidad, float x, float y);
/* La ficha de una entidad, que se crea si no la tiene. */
int ficha_de(ee_sk_match *m, int entidad);
int ficha_de_ref(ee_sk_guion *q, uint32_t ref);
int fuente_de_ref(const ee_sk_guion *q, uint32_t ref);
/* Donde esta un miembro, en la rejilla. 0 si esta fuera del mapa o ya no hay nada. */
int sitio_de(const ee_sk_match *m, int32_t miembro, float *x, float *y);
/* 1 si (x, y), de la rejilla, esta en esa zona del escenario (con las dos especiales delante). */
int en_la_zona(ee_sk_match *m, uint32_t zona, float x, float y);
void zona_centro(const ee_sk_match *m, const ee_guion_zona *z, float *x, float *y);
int es_de_familia(const ee_sk_match *m, uint32_t familia, uint32_t tipo);
void fija_objeto(ee_sk_guion *q, uint32_t objeto, const ee_sg_lista *l);
/* Celdas del juego entre los bordes de dos miembros. */
float distancia_celdas(const ee_sk_match *m, int32_t a, int32_t b);
/* Celdas del juego a las que ve o alcanza un miembro. */
float alcance_de(const ee_sk_match *m, int32_t miembro, int vista);
void acaba_cine(ee_sk_match *m);
/* Las marcas de una entidad recien puesta o citada por el guion. */
void pon_marcas(ee_sk_match *m, int entidad);

/* skirmish-religion.c: esa fila de dbcalamity.dat, sobre la entidad o en el sitio. 0 si no se puede;
 * que la pare un templo no cuenta. */
#define guion_calamidad ee_ski_guion_calamidad
int guion_calamidad(ee_sk_match *m, int team, uint32_t fila, int blanco, float x, float y);

/* skirmish-niebla.c: 1 si el equipo ve ese sitio, sin contar lo que le ensena el guion. */
#define punto_a_la_vista ee_ski_punto_a_la_vista
int punto_a_la_vista(const ee_sk_match *m, int team, float x, float y);

/* skirmish.c: la mata o, sin `muere`, la quita sin que cuente como perdida. */
#define retira_entidad ee_ski_retira_entidad
void retira_entidad(ee_sk_match *m, int indice, int muere);
/* skirmish.c: la mete en un transporte, un refugio o, si es un avion, en su base. 0 si no puede. */
#define mete_en ee_ski_mete_en
int mete_en(ee_sk_match *m, int indice, int donde);
/* skirmish.c: el equipo se queda sin ninguna tecnologia ni lo que le daban. */
#define olvida_tecnologias ee_ski_olvida_tecnologias
void olvida_tecnologias(ee_sk_match *m, int team);

#endif /* EE_SKIRMISH_GUION_INTERNO_H */
