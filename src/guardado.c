/* SPDX-License-Identifier: GPL-3.0-only */
/* Guardar y cargar partidas; ver ee/guardado.h y docs/GUARDADO.md.
 *
 * Cada estructura tiene su tabla de campos: con ella se escribe, se lee, se comprueba y se
 * compara. Un campo que falte en su tabla lo dicen las comprobaciones de tamano de mas abajo,
 * al compilar, y ee_guardado_campos, que ademas dice cual es. */
#define _POSIX_C_SOURCE 200809L
#include "guardado-interno.h"
#include "skirmish-interno.h"
#undef distancia /* aqui es un campo de ee_guardado_vista */
#include "ee/guardado.h"

#include "ee/ee.h"
#include "ee/escenario.h"
#include "ee/paths.h"

#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
# define WIN32_LEAN_AND_MEAN
# include <io.h>
# include <windows.h>
#else
# include <unistd.h>
#endif

#define FIRMA "EEGUARD\x1a"
#define VERSION 5u         /* 2: una cola de entrenamiento por edificio; 3: mejoras por puntos;
                            * 4: hasta ocho jugadores, con sus alianzas y su tipo;
                            * 5: hasta doce, y cada uno con la epoca del mapa */
#define REPARTO_ACTUAL 2u  /* el generador de mapas de hoy, en la cabecera (EE_MAPGEN_ACTUAL) */
#define VERSION_OCHO 4u    /* se lee: solo cambia que trae ocho equipos y no EE_SK_TEAMS */
#define CABEZA 32u         /* firma, version, secciones, tamano y huella */
#define CABEZA_SECCION 20u /* nombre, marcas, version y longitud */
#define OBLIGATORIA 1u     /* quien no la conozca no puede cargar la partida */
#define MAYOR_ESCLAVOS 10000000u
#define MAX_SECCIONES 64u
#define MAX_FUENTES 2000000u
#define MAX_TIPO 65535     /* identificadores de objeto y de tecnologia */
#define MARGEN 1000.0f     /* lo que puede salirse del mapa una posicion, en celdas */
#define MAYOR 1.0e9f       /* ningun numero de la partida pasa de aqui */

/* ------------------------------------------------------------ que se guarda */

enum { ENTERO, NATURAL, REAL, MEDIO /* natural de 16 bits; en el fichero, de 32 */ };

/* Hasta donde llega un campo. */
enum {
	FIJO,      /* de `menor` a `mayor` */
	ENTIDAD,   /* un indice de entidad, desde `menor` */
	ENTIDAD_1, /* un indice mas uno; 0 es ninguno */
	FUENTE,
	CELDA,     /* de la rejilla de caminos, o -1 */
	META,      /* ee_sk_entity.ruta_meta */
	CLASE,     /* EE_ANDA_*, que se escribe de forma que no cambie con los equipos */
	LIBRE,     /* float: que sea finito y no pase de MAYOR */
	POSITIVO,
	SITIO,     /* una coordenada del mapa, o poco fuera de el */
	UNO        /* de -1 a 1 y algo de redondeo */
};

typedef struct {
	const char *nombre;
	size_t donde, cuantos; /* en la estructura, y cuantos seguidos hay en cada registro */
	int tipo, limite;
	int64_t menor, mayor;
	uint32_t defecto; /* palabra que toma si el fichero es anterior a este campo */
} campo;

/* Campos de `s`. Con `partes`, el primer indice de `c` es el equipo y va uno por registro. */
#define CAMPO(s, c, partes, tipo, limite, menor, mayor) \
	{ #c, offsetof(s, c), sizeof ((s *)0)->c / 4u / (partes), tipo, limite, menor, mayor, 0u }

#define DE_16(s, c) { #c, offsetof(s, c), sizeof ((s *)0)->c / 2u, MEDIO, FIJO, 0, 65535, 0u }

#define E(c, menor, mayor) CAMPO(ee_sk_entity, c, 1, ENTERO, FIJO, menor, mayor)
#define EI(c, limite, menor) CAMPO(ee_sk_entity, c, 1, ENTERO, limite, menor, 0)
#define EN(c, mayor) CAMPO(ee_sk_entity, c, 1, NATURAL, FIJO, 0, mayor)
#define ER(c, limite) CAMPO(ee_sk_entity, c, 1, REAL, limite, 0, 0)

static const campo campos_entidad[] = {
	EN(type_id, MAX_TIPO), E(team, 0, EE_SK_TEAMS - 1), E(alive, 0, 1), E(building, 0, 1),
	ER(x, SITIO), ER(y, SITIO), ER(goal_x, SITIO), ER(goal_y, SITIO),
	ER(hp, LIBRE), ER(max_hp, POSITIVO),
	E(state, 0, EE_SK_SABOTAGE), EI(target, ENTIDAD, -1), EI(source, FUENTE, -1),
	E(selected, 0, 1), EN(grupos, UINT32_MAX), E(moving, 0, 1),
	ER(dir_x, UNO), ER(dir_y, UNO),
	E(under_construction, 0, 1), ER(build_left, LIBRE), ER(build_total, POSITIVO),
	EI(build_site, ENTIDAD, -1),
	E(muro, 0, EE_SK_PUERTA), E(pieza, 0, EE_MURO_CONECTOR), E(puerta, 0, EE_PUERTA_CELDAS),
	EI(grupo, ENTIDAD_1, 0), ER(abertura, UNO), E(bloqueada, 0, 1),
	ER(ruta_x, SITIO), ER(ruta_y, SITIO),
	EI(ruta_meta, META, 0), EI(ruta_fin, CELDA, -1), EI(ruta_clase, CLASE, 0),
	E(ruta_vale, 0, 2), EI(ruta_corte, CELDA, -1), EN(ruta_version, UINT32_MAX),
	E(aire, 0, EE_AIR_HOVER), ER(altura, LIBRE), ER(altura_vuelo, LIBRE), ER(alabeo, UNO),
	E(se_aleja, 0, 1), ER(combustible, LIBRE),
	EI(base, ENTIDAD, EE_SK_BASE_PERDIDA), EI(pendiente, ENTIDAD, -1),
	E(puesto, 0, EE_SK_HANGAR - 1),
	ER(carga, LIBRE), EN(carga_tipo, EE_RESOURCE_IRON), E(de_vuelta, 0, 1),
	E(dentro, 0, 1000000),
	E(reunion, 0, 1), ER(reunion_x, SITIO), ER(reunion_y, SITIO), EI(reunion_fuente, FUENTE, -1),
	EI(a_bordo, ENTIDAD_1, 0),
	EI(puerto, ENTIDAD, -1), E(comercio_va, 0, 1), EN(comercio_trae, EE_RESOURCE_IRON),
	ER(largo, LIBRE), ER(reloj, LIBRE), ER(cura, LIBRE),
	E(modo, 0, EE_SK_MODO_ESCOLTA), E(ronda_va, 0, EE_SK_MAX_ENTITIES), ER(ronda, SITIO),
	ER(vuelta_x, SITIO), ER(vuelta_y, SITIO), ER(ancla_x, SITIO), ER(ancla_y, SITIO),
	ER(sin_perseguir, LIBRE),
	ER(pagado, LIBRE), EN(antes_tipo, MAX_TIPO), ER(antes_vida, LIBRE), ER(antes_total, LIBRE),
	ER(antes_left, LIBRE), ER(antes_pagado, LIBRE),
	ER(oculto.delatado, LIBRE), DE_16(ee_sk_entity, oculto.a_quien),
	DE_16(ee_sk_entity, oculto.cerca), ER(recarga, LIBRE),
	/* los de la religion faltan en las partidas de antes: valen 0 */
	ER(poder, POSITIVO), EI(predica_a, ENTIDAD_1, 0), ER(predica_va, UNO), E(propia, 0, 1),
	E(calamidad, 0, EE_CAL_TIPOS), ER(concentra, POSITIVO),
	/* y los de los robots */
	ER(escudo, POSITIVO), ER(escudo_resto, POSITIVO), ER(pulso, POSITIVO), ER(ausente, POSITIVO),
	ER(camuflado, POSITIVO),
	/* y el de las civilizaciones */
	ER(quieto, POSITIVO),
	/* poderes de civilizacion */
	ER(fanatico, POSITIVO), ER(fuego, POSITIVO), ER(fuego_golpe, POSITIVO),
	E(fuego_de, 0, EE_SK_TEAMS), E(fuego_ajeno, 0, 1),
	ER(bomba, POSITIVO), E(bomba_de, 0, EE_SK_TEAMS), ER(apagado, POSITIVO),
	E(misiles, 0, EE_SK_ICBM_MAX), E(inmediata, 0, 1),
	ER(tapa, POSITIVO), E(tapado, 0, 1),
	/* puntos de reunion de los aviones */
	EN(aire_reunion, (1 << EE_SK_AIRE_CLASES) - 1), ER(aire_x, SITIO), ER(aire_y, SITIO),
	E(vuelve_a_salir, 0, 1),
	E(actitud, 0, EE_SK_ACTITUDES - 1), E(fuera, 0, 1),
	/* y la pista de los aeropuertos */
	ER(pista, POSITIVO), ER(espera_pista, POSITIVO),
	/* y las armas de los portaaviones, que son una regla extra */
	E(arma, 0, EE_SK_ARMAS - 1), ER(arma_falta, POSITIVO), EI(arma_blanco, ENTIDAD_1, 0),
	/* escoltar y explorar */
	EI(escolta, ENTIDAD_1, 0), E(marcha_puesto, 0, EE_SK_MAX_ENTITIES),
	/* y lo que les ha hecho el guion de una mision */
	EN(marcas, 2 * EE_SK_MARCA_ADORNO - 1), E(ficha, 0, EE_SG_FICHAS_MAX),
	ER(sin_salto, POSITIVO),
	/* y las bombas de los aviones B */
	E(bombas, 0, EE_AVION_B_BOMBAS)
};

static const campo campos_fuente[] = {
	CAMPO(ee_sk_source, object_id, 1, NATURAL, FIJO, 0, MAX_TIPO),
	CAMPO(ee_sk_source, resource_type, 1, NATURAL, FIJO, EE_RESOURCE_FOOD, EE_RESOURCE_IRON),
	CAMPO(ee_sk_source, x, 1, REAL, SITIO, 0, 0),
	CAMPO(ee_sk_source, y, 1, REAL, SITIO, 0, 0),
	CAMPO(ee_sk_source, initial, 1, REAL, LIBRE, 0, 0),
	CAMPO(ee_sk_source, remaining, 1, REAL, LIBRE, 0, 0),
	CAMPO(ee_sk_source, dueno, 1, ENTERO, FIJO, -1, EE_SK_TEAMS - 1)
};

static const campo campos_lazo[] = {
	CAMPO(ee_granja_lazo, fuente, 1, ENTERO, FUENTE, 0, 0),
	CAMPO(ee_granja_lazo, granja, 1, ENTERO, ENTIDAD, -1, 0)
};

static const campo campos_avance[] = {
	CAMPO(ee_avance, en_curso, 1, ENTERO, FIJO, 0, 1),
	CAMPO(ee_avance, edificio, 1, ENTERO, ENTIDAD, -1, 0),
	CAMPO(ee_avance, total, 1, REAL, LIBRE, 0, 0),
	CAMPO(ee_avance, falta, 1, REAL, LIBRE, 0, 0),
	CAMPO(ee_avance, pagado, 1, REAL, LIBRE, 0, 0)
};

#define M(c, tipo, limite, menor, mayor) CAMPO(ee_misil, c, 1, tipo, limite, menor, mayor)

/* Los misiles que estan en el aire, en el orden en que salieron. */
static const campo campos_misil[] = {
	M(tipo.lanzador, NATURAL, FIJO, 0, MAX_TIPO), M(tipo.proyectil, NATURAL, FIJO, 0, MAX_TIPO),
	M(tipo.alcance_min, REAL, LIBRE, 0, 0), M(tipo.alcance, REAL, LIBRE, 0, 0),
	M(tipo.radio, REAL, SITIO, 0, 0), M(tipo.recarga, REAL, LIBRE, 0, 0),
	M(tipo.velocidad, REAL, LIBRE, 0, 0), M(tipo.golpe, REAL, LIBRE, 0, 0),
	M(lanzador, ENTERO, ENTIDAD, -1, 0), M(jugador, ENTERO, FIJO, 0, EE_SK_TEAMS - 1),
	M(x0, REAL, SITIO, 0, 0), M(y0, REAL, SITIO, 0, 0), M(x1, REAL, SITIO, 0, 0),
	M(y1, REAL, SITIO, 0, 0), M(total, REAL, LIBRE, 0, 0), M(queda, REAL, LIBRE, 0, 0),
	DE_16(ee_misil, avisados)
};

#define R(c, tipo, limite, menor, mayor) CAMPO(ee_recuerdo, c, 1, tipo, limite, menor, mayor)

/* Los recuerdos, tambien los huecos libres: se enlazan por su indice, que comprueba
 * revisa_recuerdos. */
static const campo campos_recuerdo[] = {
	R(foto.tipo, NATURAL, FIJO, 0, MAX_TIPO), R(foto.aspecto, NATURAL, FIJO, 0, UINT32_MAX),
	R(foto.dueno, ENTERO, FIJO, 0, EE_SK_TEAMS - 1), R(foto.x, REAL, SITIO, 0, 0),
	R(foto.y, REAL, SITIO, 0, 0), R(foto.dir_x, REAL, UNO, 0, 0), R(foto.dir_y, REAL, UNO, 0, 0),
	R(foto.medio, REAL, POSITIVO, 0, 0), R(foto.vida, REAL, LIBRE, 0, 0),
	R(foto.movil, ENTERO, FIJO, 0, 1), DE_16(ee_recuerdo, foto.la_ven),
	R(entidad, ENTERO, FIJO, 0, 2 * EE_SK_MAX_ENTITIES), DE_16(ee_recuerdo, quien),
	R(cuando, REAL, LIBRE, 0, 0), R(siguiente, ENTERO, FIJO, -1, INT_MAX)
};

#define T(c, menor, mayor) CAMPO(ee_sk_match, c, EE_SK_TEAMS, ENTERO, FIJO, menor, mayor)
#define TN(c, mayor) CAMPO(ee_sk_match, c, EE_SK_TEAMS, NATURAL, FIJO, 0, mayor)
#define TR(c, limite) CAMPO(ee_sk_match, c, EE_SK_TEAMS, REAL, limite, 0, 0)

/* Lo que ee_sk_match tiene por equipo. */
static const campo campos_equipo[] = {
	TR(stock, LIBRE), TN(epoch, EE_ECONOMY_EPOCHS - 1), T(avances, 0, EE_ECONOMY_EPOCHS),
	T(edificios_nuevos, INT_MIN, INT_MAX),
	CAMPO(ee_sk_match, capital, EE_SK_TEAMS, ENTERO, ENTIDAD, -1, 0),
	T(tuvo_capital, 0, 1), T(tuvo_unidades, 0, 1),
	TN(research_queue, MAX_TIPO), T(research_len, 0, EE_SK_RESEARCH_QUEUE),
	TR(research_left, LIBRE),
	TN(golpes, UINT32_MAX), TN(golpe_en, MAX_TIPO), TR(golpe_x, SITIO), TR(golpe_y, SITIO),
	TN(rutas_cortadas, UINT32_MAX), T(ruta_corte, 0, EE_SK_RUTA_CERCA),
	TN(creadas, UINT32_MAX), TN(perdidas, UINT32_MAX), TN(construidos, UINT32_MAX),
	TN(derribados, UINT32_MAX), TN(investigadas, UINT32_MAX), TR(recogido, POSITIVO),
	TN(historia, UINT32_MAX),
	TN(maravillas, (1 << EE_SK_MARAVILLAS) - 1), TR(maravillas_falta, POSITIVO),
	TN(maravillas_bando, (1 << EE_SK_TEAMS) - 1)
};

/* Las colas de entrenamiento, una por edificio que tiene algo encargado. */
static const campo campos_cola[] = {
	CAMPO(ee_sk_cola, edificio, 1, ENTERO, ENTIDAD, 0, 0),
	CAMPO(ee_sk_cola, equipo, 1, ENTERO, FIJO, 0, EE_SK_TEAMS - 1),
	CAMPO(ee_sk_cola, n, 1, ENTERO, FIJO, 1, EE_SK_QUEUE),
	CAMPO(ee_sk_cola, falta, 1, REAL, LIBRE, 0, 0),
	CAMPO(ee_sk_cola, tipo, 1, NATURAL, FIJO, 0, MAX_TIPO),
	CAMPO(ee_sk_cola, pagado, 1, REAL, LIBRE, 0, 0)
};

/* `cuantas` estadisticas seguidas de uno de los vectores de ee_mejora, desde `desde`. */
#define PUNTOS(c, desde, cuantas, mayor) \
	{ #c, offsetof(ee_mejora, c) + 4u * (desde), cuantas, ENTERO, FIJO, 0, mayor, 0u }

/* Los puntos de cada familia que ha pedido alguno. */
static const campo campos_mejora[] = {
	CAMPO(ee_mejora, familia, 1, NATURAL, FIJO, 1, MAX_TIPO),
	CAMPO(ee_mejora, equipo, 1, ENTERO, FIJO, 0, EE_SK_TEAMS - 1),
	PUNTOS(puntos, 0, EE_MEJORA_COMBUSTIBLE, EE_MEJORAS_POR_ESTADISTICA),
	PUNTOS(peso, 0, EE_MEJORA_COMBUSTIBLE, EE_MEJORAS_POR_ESTADISTICA * EE_MEJORAS_PESO),
	CAMPO(ee_mejora, en_marcha, 1, ENTERO, FIJO, 0, EE_MEJORA_CUANTAS),
	CAMPO(ee_mejora, falta, 1, REAL, LIBRE, 0, 0),
	CAMPO(ee_mejora, pagado, 1, REAL, POSITIVO, 0, 0),
	/* el combustible vino despues: va al final y falta en las partidas de antes */
	PUNTOS(puntos, EE_MEJORA_COMBUSTIBLE, 1, EE_MEJORAS_POR_ESTADISTICA),
	PUNTOS(peso, EE_MEJORA_COMBUSTIBLE, 1, EE_MEJORAS_POR_ESTADISTICA * EE_MEJORAS_PESO),
	/* y el blindaje, despues todavia */
	PUNTOS(puntos, EE_MEJORA_BLINDAJE, 1, EE_MEJORAS_POR_ESTADISTICA),
	PUNTOS(peso, EE_MEJORA_BLINDAJE, 1, EE_MEJORAS_POR_ESTADISTICA * EE_MEJORAS_PESO)
};

#define P(c, menor, mayor) CAMPO(ee_sk_match, c, 1, ENTERO, FIJO, menor, mayor)
#define PN(c, mayor) CAMPO(ee_sk_match, c, 1, NATURAL, FIJO, 0, mayor)
#define PR(c, limite) CAMPO(ee_sk_match, c, 1, REAL, limite, 0, 0)

#define PO(c, tipo, limite, menor, mayor) CAMPO(ee_sk_poderes_de, c, 1, tipo, limite, menor, mayor)

/* Lo de los poderes de civilizacion: un registro por jugador, solo si alguno tiene una. */
static const campo campos_poderes[] = {
	PO(precio, REAL, POSITIVO, 0, 0), PO(robados, NATURAL, FIJO, 0, (1 << 23) - 1),
	PO(robos, NATURAL, FIJO, 0, UINT32_MAX), PO(robo, NATURAL, FIJO, 0, UINT32_MAX)
};

/* Y lo que es de la partida entera. */
static const campo campos_partida[] = {
	PR(variante, POSITIVO), PR(width, POSITIVO), PR(height, POSITIVO), PN(source_mask, 127),
	PR(rate_scale, POSITIVO), P(unit_limit, 1, EE_SK_MAX_ENTITIES), PN(epoca_tope, EE_ECONOMY_EPOCHS),
	P(result, -1, 1),
	PR(time, POSITIVO),
	PR(cura_dt, LIBRE), P(ia_parada, 0, 1), P(muros_cambio, 0, 1), P(estorbos_cambio, 0, 1),
	P(busquedas, INT_MIN, INT_MAX), PN(caminos_version, UINT32_MAX),
	P(mejoras.modo, 0, EE_MEJORAS_MODOS - 1), P(n_jugadores, 2, EE_SK_TEAMS),
	P(historia_n, 0, EE_SK_HISTORIA), PR(historia_cada, POSITIVO),
	P(maravillas_meta, 0, EE_SK_MARAVILLAS_META), P(maravillas_gana, 0, EE_SK_TEAMS),
	PN(reglas_extra, EE_SK_REGLAS_EXTRA), P(maravillas_minutos, 0, EE_SK_MARAVILLAS_MINUTOS_MAX)
};

#define I(c, menor, mayor) CAMPO(ee_sk_ia, c, 1, ENTERO, FIJO, menor, mayor)
#define IR(c, limite) CAMPO(ee_sk_ia, c, 1, REAL, limite, 0, 0)

/* Los jugadores automaticos: un registro por sitio, juegue o no. */
static const campo campos_rival[] = {
	I(automatico, 0, 1), I(caracter, 0, EE_CARACTERES - 1), IR(timer, LIBRE),
	I(oleada, 0, 1000000), I(atacando, 0, INT_MAX), IR(ataque_hora, LIBRE),
	CAMPO(ee_sk_ia, ataque_epoca, 1, NATURAL, FIJO, 0, EE_ECONOMY_EPOCHS), IR(reserva, LIBRE),
	I(puerto_para, 0, INT_MAX), I(playa_mar, 0, INT_MAX),
	IR(puerto_x, SITIO), IR(puerto_y, SITIO), IR(puerto_hora, LIBRE),
	IR(playa_x, SITIO), IR(playa_y, SITIO), IR(playa_hora, LIBRE),
	CAMPO(ee_sk_ia, explorador, 1, ENTERO, ENTIDAD, -1, 0), IR(explorador_hora, LIBRE),
	IR(ayuda_hora, LIBRE), IR(propone_hora, LIBRE)
};

/* Lo de ee_sk_match que no esta en esas dos tablas: lo que tiene su propia seccion y lo que se
 * rehace al cargar o lo da quien carga. */
#define APARTE(c) { #c, offsetof(ee_sk_match, c), sizeof ((ee_sk_match *)0)->c }
static const struct {
	const char *nombre;
	size_t donde, bytes;
} aparte[] = {
	APARTE(entities), APARTE(n_entities), APARTE(sources), APARTE(n_sources), APARTE(avance),
	APARTE(fuentes),
	APARTE(ia),
	APARTE(colas), APARTE(n_colas), APARTE(max_colas),
	APARTE(granjas), APARTE(researched), APARTE(researched_n), APARTE(ticks), APARTE(caminos),
	/* seccion ALIA; el giro solo cuenta al empezar */
	APARTE(alianzas), APARTE(giro),
	/* de quien carga */
	APARTE(relieve), APARTE(relieve_datos), APARTE(suelo), APARTE(suelo_datos), APARTE(economy),
	APARTE(techtree),
	/* las rehace ee_sk_set_techtree; lo investigado va en la seccion BONO */
	APARTE(tablas), APARTE(research_offers), APARTE(n_research_offers),
	/* se llena en cada paso */
	APARTE(indice),
	/* secciones MISI, NIEB y RECU; el sigilo lo rehace ee_sk_set_stealth */
	APARTE(misiles), APARTE(niebla), APARTE(sigilo),
	/* seccion RELI */
	APARTE(religion),
	/* secciones CIVI y PODE */
	APARTE(civs),
	/* seccion GUIO */
	APARTE(guion),
	/* seccion MEJO; el modo va en la tabla */
	APARTE(mejoras.lista), APARTE(mejoras.n), APARTE(mejoras.caben),
	/* solo son dibujo: se empieza sin ninguno */
	APARTE(estallidos), APARTE(n_estallidos)
};

/* Si una de estas lineas no compila es que ha cambiado una estructura que se guarda. Hay que:
 *   1. apuntar el campo nuevo al FINAL de su tabla de aqui arriba, o en `aparte` si no se
 *      guarda, y decidir que valor toma en las partidas de antes (`defecto`);
 *   2. poner aqui el tamano nuevo, en 64 y en 32 bits (y en Windows, que tiene long de 32);
 *   3. ejecutar ee-guardado --campos, que dice si falta alguno y cual.
 * Con los detalles, en docs/GUARDADO.md. */
#define TAMANO(s, en_64, en_32, en_windows) \
	typedef char ha_cambiado_##s##_apunta_el_campo_en_guardado_c[ \
		sizeof(s) == (sizeof(void *) == 4 ? (en_32) : sizeof(long) == 4 ? (en_windows) : (en_64)) ? \
		1 : -1]
TAMANO(ee_sk_entity, 588, 588, 588);
TAMANO(ee_sk_source, 28, 28, 28);
TAMANO(ee_granja_lazo, 8, 8, 8);
TAMANO(ee_granjas, 24, 12, 24);
TAMANO(ee_avance, 44, 44, 44);
TAMANO(ee_sk_ia, 104, 104, 104);
/* Esta va en pon_alianzas y lee_alianzas. */
TAMANO(ee_alianzas, 4672, 4672, 4672);
TAMANO(ee_sk_cola, 1296, 1296, 1296);
TAMANO(ee_variante, 8, 8, 8);
TAMANO(ee_mejora, 132, 132, 132);
TAMANO(ee_misil, 68, 68, 68);
TAMANO(ee_misiles, 24, 12, 24);
TAMANO(ee_recuerdo, 60, 60, 60);
/* Estas tres no tienen tabla: van en pon_niebla y lee_niebla. */
typedef struct ee_sk_niebla niebla_entera;
TAMANO(ee_vision, 128, 100, 128);
TAMANO(ee_recuerdos, 64, 32, 64);
TAMANO(niebla_entera, 864, 784, 864);
TAMANO(ee_sk_match, 11728, 11564, 11728);
/* Esta, en pon_guion y lee_guion. */
TAMANO(ee_sg_ficha, 64, 64, 64);
/* Esta, en pon_civs y lee_civs. */
TAMANO(ee_sk_civ_de, 1088, 1068, 1088);
TAMANO(ee_sk_poderes_de, 40, 40, 40);
/* Y estas, en pon_religion y lee_religion. */
TAMANO(ee_calamidad, 36, 36, 36);
TAMANO(ee_cal_mal, 12, 12, 12);
/* Los tipos de celda y de camino que conoce la seccion PASO. */
typedef char han_cambiado_los_caminos_mira_guardado_c[EE_PASO_MURO == 6 &&
	EE_PASO_PUERTA == 7 && EE_PASO_EDIFICIO == 7 + EE_PATHS_TEAMS &&
	EE_PASO_TIPOS == 7 + 2 * EE_PATHS_TEAMS && EE_ANDA_ASALTO == 2 * EE_PATHS_TEAMS &&
	EE_ANDA_NADA == 2 * EE_PATHS_TEAMS + 3 && EE_ANDA_CLASES == 3 * EE_PATHS_TEAMS + 3 ? 1 : -1];

#define CUANTOS(t) (sizeof (t) / sizeof (t)[0])

enum { TABLA_PARTIDA, TABLA_EQUIPOS, TABLA_COLAS, TABLA_AVANCES, TABLA_RIVALES, TABLA_ENTIDADES, TABLA_FUENTES,
	TABLA_GRANJAS, TABLA_MISILES, TABLA_RECUERDOS, TABLA_MEJORAS,
	TABLAS_SIEMPRE, /* las demas no estan en todas las partidas */
	TABLA_PODERES = TABLAS_SIEMPRE, TABLAS };

static const struct {
	char seccion[5];
	const campo *campos;
	size_t n;
	size_t cada;    /* de un registro al siguiente, o 0 si van por equipo */
	size_t delante; /* bytes de la seccion antes de los registros */
} tablas[TABLAS] = {
	{ "PART", campos_partida, CUANTOS(campos_partida), sizeof(ee_sk_match), 8u },
	{ "EQUI", campos_equipo, CUANTOS(campos_equipo), 0u, 0u },
	{ "COLA", campos_cola, CUANTOS(campos_cola), sizeof(ee_sk_cola), 0u },
	{ "AVAN", campos_avance, CUANTOS(campos_avance), sizeof(ee_avance), 0u },
	{ "RIVA", campos_rival, CUANTOS(campos_rival), sizeof(ee_sk_ia), 0u },
	{ "ENTI", campos_entidad, CUANTOS(campos_entidad), sizeof(ee_sk_entity), 0u },
	{ "FUEN", campos_fuente, CUANTOS(campos_fuente), sizeof(ee_sk_source), 0u },
	{ "GRAN", campos_lazo, CUANTOS(campos_lazo), sizeof(ee_granja_lazo), 0u },
	{ "MISI", campos_misil, CUANTOS(campos_misil), sizeof(ee_misil), 0u },
	{ "RECU", campos_recuerdo, CUANTOS(campos_recuerdo), sizeof(ee_recuerdo), 0u },
	{ "MEJO", campos_mejora, CUANTOS(campos_mejora), sizeof(ee_mejora), 0u },
	{ "PODE", campos_poderes, CUANTOS(campos_poderes), sizeof(ee_sk_poderes_de), 0u }
};

static int falla(char *error, size_t n, const char *formato, ...)
{
	va_list ap;

	if (error && n) {
		va_start(ap, formato);
		vsnprintf(error, n, formato, ap);
		va_end(ap);
	}
	return -1;
}

/* Lo que mide en memoria cada numero del campo. */
static size_t ancho_de(const campo *c)
{
	return c->tipo == MEDIO ? 2u : 4u;
}

/* Bytes del campo que ocupa cada registro y donde empieza el del registro `i`. */
static size_t donde_esta(int tabla, const campo *c, size_t i)
{
	return c->donde + i * (tablas[tabla].cada ? tablas[tabla].cada : ancho_de(c) * c->cuantos);
}

static int revisa_campos(int tabla, const char *que, size_t bytes, int con_equipos, char *error,
		size_t n_error)
{
	unsigned char *visto = (unsigned char *)ee_calloc(bytes, 1);
	const char *antes = "el principio";
	int k, vuelta, rc = 0;
	size_t i, j, hueco = 0;

	for (vuelta = 0; vuelta <= con_equipos; vuelta++) {
		int t = vuelta ? TABLA_EQUIPOS : tabla;

		for (i = 0; i < tablas[t].n; i++)
			for (j = 0; j < ancho_de(&tablas[t].campos[i]) * tablas[t].campos[i].cuantos *
				(vuelta ? EE_SK_TEAMS : 1u); j++)
				visto[tablas[t].campos[i].donde + j]++;
	}
	for (i = 0; con_equipos && i < CUANTOS(aparte); i++)
		for (j = 0; j < aparte[i].bytes; j++)
			visto[aparte[i].donde + j]++;
	for (i = 0; i < bytes && !rc; i++) {
		if (visto[i] > 1)
			rc = falla(error, n_error, "%s: el byte %lu esta en dos campos", que, (unsigned long)i);
		/* solo ee_sk_match lleva punteros, y delante puede haber relleno; un campo son cuatro bytes, y en 32
		 * bits no hay relleno que lo esconda */
		hueco = visto[i] ? 0u : hueco + 1u;
		/* el relleno que sigue a un campo de 16 bits */
		if (!con_equipos && hueco && hueco <= 2u && (i + 1 - hueco) % 4u == 2u)
			continue;
		if (hueco && (!con_equipos || sizeof(void *) == 4 || hueco > 4u || (i + 1 - hueco) % 8u != 4u)) {
			for (vuelta = 0, j = 0; vuelta <= con_equipos; vuelta++) {
				int t = vuelta ? TABLA_EQUIPOS : tabla;

				for (k = 0; k < (int)tablas[t].n; k++)
					if (tablas[t].campos[k].donde < i + 1 - hueco && tablas[t].campos[k].donde >= j) {
						j = tablas[t].campos[k].donde;
						antes = tablas[t].campos[k].nombre;
					}
			}
			for (k = 0; con_equipos && k < (int)CUANTOS(aparte); k++)
				if (aparte[k].donde < i + 1 - hueco && aparte[k].donde >= j) {
					j = aparte[k].donde;
					antes = aparte[k].nombre;
				}
			rc = falla(error, n_error, "%s: no se guarda el campo del byte %lu, detras de `%s`. "
				"Hay que apuntarlo en su tabla de src/guardado.c: docs/GUARDADO.md", que,
				(unsigned long)(i + 1 - hueco), antes);
		}
	}
	free(visto);
	return rc;
}

int ee_guardado_campos(char *error, size_t n_error)
{
	return revisa_campos(TABLA_ENTIDADES, "ee_sk_entity", sizeof(ee_sk_entity), 0, error, n_error) ||
		revisa_campos(TABLA_FUENTES, "ee_sk_source", sizeof(ee_sk_source), 0, error, n_error) ||
		revisa_campos(TABLA_GRANJAS, "ee_granja_lazo", sizeof(ee_granja_lazo), 0, error, n_error) ||
		revisa_campos(TABLA_COLAS, "ee_sk_cola", sizeof(ee_sk_cola), 0, error, n_error) ||
		revisa_campos(TABLA_AVANCES, "ee_avance", sizeof(ee_avance), 0, error, n_error) ||
		revisa_campos(TABLA_RIVALES, "ee_sk_ia", sizeof(ee_sk_ia), 0, error, n_error) ||
		revisa_campos(TABLA_MISILES, "ee_misil", sizeof(ee_misil), 0, error, n_error) ||
		revisa_campos(TABLA_MEJORAS, "ee_mejora", sizeof(ee_mejora), 0, error, n_error) ||
		revisa_campos(TABLA_PODERES, "ee_sk_poderes_de", sizeof(ee_sk_poderes_de), 0, error, n_error) ||
		revisa_campos(TABLA_RECUERDOS, "ee_recuerdo", sizeof(ee_recuerdo), 0, error, n_error) ||
		revisa_campos(TABLA_PARTIDA, "ee_sk_match", sizeof(ee_sk_match), 1, error, n_error) ? -1 : 0;
}

/* ----------------------------------------------------------------- huellas */

static uint64_t junta(uint64_t h, uint64_t v)
{
	h = (h ^ v) * UINT64_C(0x9e3779b97f4a7c15);
	return h ^ h >> 29;
}

/* De ocho en ocho bytes: hay mapas de cientos de megas. */
static uint64_t huella_de(uint64_t h, const void *datos, size_t n)
{
	const unsigned char *d = (const unsigned char *)datos;
	uint64_t resto = 0;
	size_t i;

	h = junta(h, (uint64_t)n);
	for (i = 0; i + 8 <= n; i += 8)
		h = junta(h, (uint64_t)ee_u32(d + i) | (uint64_t)ee_u32(d + i + 4) << 32);
	for (; i < n; i++)
		resto = resto << 8 | d[i];
	return junta(h, resto);
}

uint64_t ee_guardado_huella_datos(ee_ssa *a)
{
	static const char *const ficheros[] = {
		"db/dbobjects.dat", "db/dbtechtree.dat", "db/dbfamily.dat", "db/dbareaeffect.dat",
		"db/dbunitset.dat", "db/dbevents.dat", "db/dbeffects.dat", "db/dbgamevariant.dat",
		"db/dbstartingresources.dat", "db/dbupgrade.dat"
	};
	uint64_t h = 1;
	size_t i;

	if (!a)
		return 0;
	for (i = 0; i < CUANTOS(ficheros); i++) {
		int cual = ee_ssa_find(a, ficheros[i]);
		void *datos = NULL;
		size_t n = 0;

		if (cual >= 0 && ee_ssa_read(a, (uint32_t)cual, &datos, &n) == 0)
			h = huella_de(h, datos, n);
		else
			h = junta(h, 0);
		free(datos);
	}
	return h ? h : 1;
}

uint64_t ee_guardado_huella_mapa(const ee_scn *mapa)
{
	uint64_t h = 1;
	int i;

	for (i = 0; i < mapa->n_blocks; i++)
		h = huella_de(h, mapa->block[i].data, mapa->block[i].data ? mapa->block[i].size : 0);
	return h ? h : 1;
}

/* ---------------------------------------------------------------- escribir */

void ee_guardado_libera(ee_guardado_bufer *b)
{
	free(b->datos);
	memset(b, 0, sizeof *b);
}

static unsigned char *hueco_para(ee_guardado_bufer *b, size_t n)
{
	if (b->caben - b->n < n) {
		b->caben = 2 * b->caben + n + 4096;
		b->datos = (unsigned char *)ee_realloc(b->datos, b->caben);
	}
	b->n += n;
	return b->datos + b->n - n;
}

static void en_u32(unsigned char *d, uint32_t v)
{
	d[0] = (unsigned char)v;
	d[1] = (unsigned char)(v >> 8);
	d[2] = (unsigned char)(v >> 16);
	d[3] = (unsigned char)(v >> 24);
}

static void en_u64(unsigned char *d, uint64_t v)
{
	en_u32(d, (uint32_t)v);
	en_u32(d + 4, (uint32_t)(v >> 32));
}

static void pon_u32(ee_guardado_bufer *b, uint32_t v)
{
	en_u32(hueco_para(b, 4), v);
}

static void pon_u64(ee_guardado_bufer *b, uint64_t v)
{
	en_u64(hueco_para(b, 8), v);
}

static void pon_float(ee_guardado_bufer *b, float v)
{
	uint32_t u;

	memcpy(&u, &v, 4);
	pon_u32(b, u);
}

static void pon_texto(ee_guardado_bufer *b, const char *s, size_t caben)
{
	const char *fin = (const char *)memchr(s, 0, caben);
	size_t n = fin ? (size_t)(fin - s) : caben - 1;

	pon_u32(b, (uint32_t)n);
	memcpy(hueco_para(b, n), s, n);
}

/* Abre una seccion y devuelve donde empieza, para cierra_seccion. */
static size_t abre_seccion(ee_guardado_bufer *b, const char *nombre)
{
	size_t donde = b->n;

	memcpy(hueco_para(b, 4), nombre, 4);
	pon_u32(b, OBLIGATORIA);
	pon_u32(b, 1); /* version de la seccion */
	pon_u64(b, 0);
	return donde;
}

static void cierra_seccion(ee_guardado_bufer *b, size_t donde)
{
	en_u64(b->datos + donde + 12, (uint64_t)(b->n - donde - CABEZA_SECCION));
	en_u32(b->datos + 12, ee_u32(b->datos + 12) + 1);
}

/* Una clase de camino por su nombre: el numero de EE_ANDA_* depende de cuantos equipos hay. */
static uint32_t codigo_clase(int clase)
{
	if (clase < EE_ANDA_APRETADO)
		return (uint32_t)clase;
	if (clase < EE_ANDA_ASALTO)
		return 32u + (uint32_t)(clase - EE_ANDA_APRETADO);
	if (clase >= EE_ANDA_NADA)
		return 96u + (uint32_t)(clase - EE_ANDA_NADA);
	return 64u + (uint32_t)(clase - EE_ANDA_ASALTO);
}

static int clase_de_codigo(uint32_t v)
{
	if (v < EE_PATHS_TEAMS)
		return EE_ANDA_TIERRA + (int)v;
	if (v >= 32u && v < 32u + EE_PATHS_TEAMS)
		return EE_ANDA_APRETADO + (int)(v - 32u);
	if (v >= 96u && v < 96u + EE_PATHS_TEAMS)
		return EE_ANDA_NADA + (int)(v - 96u);
	return v >= 64u && v <= 66u ? EE_ANDA_ASALTO + (int)(v - 64u) : -1;
}

/* Lo mismo con lo que hay puesto en una celda. 0 si es terreno. */
enum { PUESTO_CERRADO = 1, PUESTO_MURO, PUESTO_PUERTA, PUESTO_EDIFICIO };

static uint32_t codigo_paso(int tipo)
{
	if (tipo >= EE_PASO_EDIFICIO)
		return PUESTO_EDIFICIO | (uint32_t)(tipo - EE_PASO_EDIFICIO) << 8;
	if (tipo >= EE_PASO_PUERTA)
		return PUESTO_PUERTA | (uint32_t)(tipo - EE_PASO_PUERTA) << 8;
	return tipo == EE_PASO_MURO ? PUESTO_MURO : tipo == EE_PASO_CERRADO ? PUESTO_CERRADO : 0u;
}

static int paso_de_codigo(uint32_t v)
{
	uint32_t que = v & 255u, team = v >> 8;

	if (que == PUESTO_CERRADO || que == PUESTO_MURO)
		return team ? -1 : que == PUESTO_MURO ? EE_PASO_MURO : EE_PASO_CERRADO;
	if ((que != PUESTO_PUERTA && que != PUESTO_EDIFICIO) || team >= EE_PATHS_TEAMS)
		return -1;
	return (que == PUESTO_PUERTA ? EE_PASO_PUERTA : EE_PASO_EDIFICIO) + (int)team;
}

static size_t palabras_de(int tabla)
{
	size_t i, n = 0;

	for (i = 0; i < tablas[tabla].n; i++)
		n += tablas[tabla].campos[i].cuantos;
	return n;
}

static uint32_t saca_numero(const campo *c, const unsigned char *de, size_t j)
{
	uint32_t v;
	uint16_t medio;

	if (c->tipo != MEDIO) {
		memcpy(&v, de + 4u * j, 4);
		return v;
	}
	memcpy(&medio, de + 2u * j, 2);
	return medio;
}

/* Los `n` registros de una tabla: cuantos son, los bytes de cada uno y sus campos. */
static void pon_registros(ee_guardado_bufer *b, int tabla, const void *base, size_t n)
{
	size_t i, k, j, cada = 4u * palabras_de(tabla);
	unsigned char *d;

	pon_u32(b, (uint32_t)n);
	pon_u32(b, (uint32_t)cada);
	d = hueco_para(b, n * cada);
	for (i = 0; i < n; i++)
		for (k = 0; k < tablas[tabla].n; k++) {
			const campo *c = &tablas[tabla].campos[k];
			const unsigned char *de = (const unsigned char *)base + donde_esta(tabla, c, i);

			for (j = 0; j < c->cuantos; j++, d += 4) {
				uint32_t v = saca_numero(c, de, j);

				en_u32(d, c->limite == CLASE ? codigo_clase((int)v) : v);
			}
		}
}

/* Por donde se pasa. El terreno sale del mapa; aqui va lo que hay puesto encima, en tramos de
 * celdas seguidas. No se rehace desde las entidades porque puede ir por detras de ellas: una
 * orden dada entre dos pasos no lo cambia hasta el siguiente. */
static void pon_caminos(ee_guardado_bufer *b, const ee_sk_match *m)
{
	int lado = (int)(m->width + m->height) + 2, cx, cy;
	size_t cuenta;
	uint32_t tramos = 0;

	if (!m->caminos) {
		pon_u32(b, 0);
		pon_u32(b, 0);
		pon_u32(b, 0);
		return;
	}
	pon_u32(b, (uint32_t)lado);
	pon_u32(b, (uint32_t)ee_paths_cell(m->caminos, 0.5f, 1.5f)); /* celdas por fila */
	cuenta = b->n;
	pon_u32(b, 0);
	for (cy = 0; cy < lado; cy++) {
		int fila = ee_paths_cell(m->caminos, 0.5f, (float)cy + 0.5f), desde;

		for (cx = 0; cx < lado; cx = desde) {
			int tipo = ee_paths_type(m->caminos, fila + cx);

			for (desde = cx + 1; desde < lado && ee_paths_type(m->caminos, fila + desde) == tipo;)
				desde++;
			if (!codigo_paso(tipo))
				continue;
			pon_u32(b, (uint32_t)cy);
			pon_u32(b, (uint32_t)cx);
			pon_u32(b, (uint32_t)(desde - cx));
			pon_u32(b, codigo_paso(tipo));
			tramos++;
		}
	}
	en_u32(b->datos + cuenta, tramos);
}

/* Numeros seguidos, en tramos de los que son iguales: el valor en los 16 bits bajos y cuantos
 * van detras de el en los altos. */
static void pon_capa(ee_guardado_bufer *b, const ee_jugadores *capa, size_t n)
{
	size_t i, k;

	for (i = 0; i < n; i = k) {
		for (k = i + 1; k < n && k - i < 65536u && capa[k] == capa[i]; k++)
			;
		pon_u32(b, capa[i] | (uint32_t)(k - i - 1) << 16);
	}
}

/* Lo mismo con numeros de 32 bits que van de `salto` en `salto`: el valor y cuantos son. */
static void pon_tramos(ee_guardado_bufer *b, const uint32_t *v, size_t n, size_t salto)
{
	size_t i, k;

	for (i = 0; i < n; i = k) {
		for (k = i + 1; k < n && v[k * salto] == v[i * salto]; k++)
			;
		pon_u32(b, v[i * salto]);
		pon_u32(b, (uint32_t)(k - i));
	}
}

static size_t celdas_de(const ee_vision *v)
{
	return (size_t)v->columnas * (size_t)v->filas;
}

static size_t bloques_de(const ee_vision *v)
{
	return (size_t)v->columnas_bloque * (size_t)v->filas_bloque;
}

/* Lo que ve cada equipo, con la vuelta a medias, y el reparto de los recuerdos, que van en la
 * seccion RECU. No se rehace desde las entidades: es lo que se veia al acabar la ultima vuelta. */
static void pon_niebla(ee_guardado_bufer *b, const struct ee_sk_niebla *q)
{
	const ee_vision *v;
	int i, j;

	pon_u32(b, q ? (uint32_t)q->modo : EE_SK_MAPA_SIN_REGLAS);
	if (!q)
		return;
	v = &q->vision;
	for (i = 0; i < EE_SK_TEAMS; i++)
		for (j = 0; j < EE_SK_TEAMS; j++)
			pon_u32(b, q->epoca_vista[i][j]);
	pon_u32(b, (uint32_t)v->columnas);
	pon_u32(b, (uint32_t)v->filas);
	pon_u32(b, (uint32_t)v->cursor);
	pon_float(b, v->avance);
	pon_u32(b, v->vueltas);
	for (j = 0; j < EE_VISION_JUGADORES; j++)
		pon_u32(b, v->aliados[j]);
	pon_capa(b, v->explorado, celdas_de(v));
	pon_capa(b, v->visible, celdas_de(v));
	pon_capa(b, v->nuevo, celdas_de(v));
	pon_capa(b, v->sonar, celdas_de(v)); /* ee_sk_set_fog crea siempre las del sonar */
	pon_capa(b, v->sonar_nuevo, celdas_de(v));
	for (j = 0; j < EE_VISION_JUGADORES; j++)
		pon_tramos(b, v->visto + j, bloques_de(v), EE_VISION_JUGADORES);
	pon_u32(b, (uint32_t)q->recuerdos.libre);
	pon_u32(b, (uint32_t)q->recuerdos.cursor);
	pon_float(b, q->recuerdos.avance);
	pon_u32(b, (uint32_t)q->recuerdos.entidades);
	pon_tramos(b, (const uint32_t *)q->recuerdos.cabeza, q->recuerdos.entidades, 1);
}

/* Los avisos, que son para la pantalla, no se guardan; las mascaras se rehacen. */
static void pon_alianzas(ee_guardado_bufer *b, const ee_alianzas *a)
{
	int j, k;

	pon_u32(b, (uint32_t)a->fijas);
	pon_float(b, a->hora);
	for (j = 0; j < EE_ALIANZAS_MAX; j++) {
		pon_u32(b, a->estado[j]);
		pon_u32(b, (uint32_t)a->rotas[j]);
		for (k = 0; k < EE_ALIANZAS_MAX; k++) {
			pon_u32(b, a->relacion[j][k]);
			pon_float(b, a->guerra[j][k]);
			pon_u32(b, a->de_aliado[j][k]);
			pon_u32(b, a->propuesta[j][k]);
			pon_float(b, a->caduca[j][k]);
			pon_float(b, a->insiste[j][k]);
		}
	}
}

/* Las calamidades en marcha y los enfermos. Las zonas se rehacen y los sucesos son para la
 * pantalla. */
static void pon_religion(ee_guardado_bufer *b, const ee_calamidades *c)
{
	size_t i, cuenta;
	uint32_t enfermos = 0;
	int k;

	pon_u32(b, c->azar);
	pon_u32(b, c->numero);
	pon_u32(b, (uint32_t)c->resto_us);
	pon_u32(b, (uint32_t)c->n_activas);
	for (k = 0; k < c->n_activas; k++) {
		const ee_calamidad *a = &c->activa[k];

		pon_u32(b, (uint32_t)a->tipo);
		pon_u32(b, (uint32_t)a->equipo);
		pon_float(b, a->x);
		pon_float(b, a->y);
		pon_float(b, a->meta_x);
		pon_float(b, a->meta_y);
		pon_u32(b, (uint32_t)a->edad_ms);
		pon_u32(b, (uint32_t)a->dura_ms);
		pon_u32(b, a->numero);
	}
	cuenta = b->n;
	pon_u32(b, 0);
	for (i = 0; i < c->n_males; i++)
		for (k = 0; k < EE_CALAMIDADES_MALES; k++) {
			const ee_cal_mal *mal = &c->males[i * EE_CALAMIDADES_MALES + (size_t)k];

			if (mal->resto_ms <= 0)
				continue;
			pon_u32(b, (uint32_t)i);
			pon_u32(b, (uint32_t)k);
			pon_u32(b, (uint32_t)mal->resto_ms);
			pon_u32(b, (uint32_t)mal->golpe_ms);
			pon_u32(b, (uint32_t)mal->equipo);
			enfermos++;
		}
	en_u32(b->datos + cuenta, enfermos);
}

/* 1 si alguien juega con una civilizacion. */
static int hay_civs(const ee_sk_match *m)
{
	int k = 0;

	while (k < EE_SK_TEAMS && !ee_sk_civ(m, k))
		k++;
	return k < EE_SK_TEAMS;
}

/* La de cada uno como en su .civ, para que la partida siga igual aunque el jugador cambie o
 * borre la suya. Lo que suma se rehace. */
static void pon_civs(ee_guardado_bufer *b, const struct ee_sk_civs *c)
{
	unsigned char fichero[EE_CIV_FICHERO_MAX];
	int k;

	pon_u32(b, EE_SK_TEAMS);
	for (k = 0; k < EE_SK_TEAMS; k++) {
		size_t n = c->de[k].tiene ? ee_civ_escribir(c->db, &c->de[k].civ, fichero,
			sizeof fichero) : 0;

		pon_u32(b, (uint32_t)n);
		if (n)
			memcpy(hueco_para(b, n), fichero, n);
		pon_u32(b, c->de[k].caidos);
		pon_u32(b, c->de[k].esclavos);
	}
}

/* El guion de una mision: por donde va. Lo que dice se vuelve a leer de su escenario. */
static void pon_guion(ee_guardado_bufer *b, const ee_sk_guion *q)
{
	const ee_guion *g = q->g;
	size_t i, n;
	int k, r;

	pon_u32(b, 1); /* version */
	pon_u32(b, g->n_disparadores);
	pon_u32(b, g->n_efectos);
	pon_u32(b, g->n_objetos);
	pon_u32(b, g->n_zonas);
	pon_u32(b, q->n_epocas);
	for (k = 0; k <= EE_SCN_MAX_PLAYERS; k++)
		pon_u32(b, (uint32_t)q->equipo[k]);
	pon_u32(b, q->azar);
	pon_u32(b, q->reloj);
	pon_float(b, q->resto);
	pon_u32(b, q->segundo);
	pon_u32(b, q->numeradas);
	for (i = 0; i < g->n_disparadores; i++) {
		pon_u32(b, q->disparadores[i].encendido | (uint32_t)q->disparadores[i].disparado << 1);
		pon_u32(b, q->disparadores[i].cierta);
	}
	pon_u32(b, (uint32_t)q->n_esperas);
	for (i = 0; i < q->n_esperas; i++) {
		pon_u32(b, q->esperas[i].efecto);
		pon_u32(b, q->esperas[i].cuando);
		pon_u32(b, q->esperas[i].numero);
		pon_u32(b, q->esperas[i].de_cine);
	}
	pon_u32(b, (uint32_t)q->n_fichas);
	for (i = 0; i < q->n_fichas; i++) {
		const ee_sg_ficha *f = &q->fichas[i];

		pon_u32(b, f->usada);
		if (!f->usada)
			continue;
		pon_u32(b, f->ref);
		pon_u32(b, (uint32_t)f->entidad);
		pon_u32(b, f->tipo);
		pon_u32(b, (uint32_t)f->equipo);
		pon_float(b, f->x);
		pon_float(b, f->y);
		pon_float(b, f->antes_x);
		pon_float(b, f->antes_y);
		for (k = 0; k < EE_SG_VARIABLES_UNIDAD; k++)
			pon_u32(b, (uint32_t)f->variable[k]);
		pon_float(b, f->cadaver);
		pon_float(b, f->dura_mas);
		pon_float(b, f->escala);
		pon_float(b, f->comida);
	}
	pon_u32(b, (uint32_t)q->n_fuentes);
	for (i = 0; i < q->n_fuentes; i++) {
		pon_u32(b, q->fuentes[i].serie);
		pon_u32(b, (uint32_t)q->fuentes[i].fuente);
	}
	pon_u32(b, (uint32_t)q->n_fijas);
	for (i = 0; i < q->n_fijas; i++) {
		pon_u32(b, q->fijas[i].objeto);
		pon_u32(b, (uint32_t)q->fijas[i].miembro);
	}
	pon_u32(b, (uint32_t)q->n_nombres);
	for (i = 0; i < q->n_nombres; i++) {
		pon_u32(b, (uint32_t)q->nombres[i].equipo);
		pon_u32(b, q->nombres[i].tipo);
		pon_u32(b, q->nombres[i].efecto);
	}
	pon_u32(b, (uint32_t)q->n_textos);
	for (i = 0; i < q->n_textos; i++)
		pon_u32(b, q->textos[i]);
	pon_u32(b, (uint32_t)q->n_quietos);
	for (i = 0; i < q->n_quietos; i++)
		pon_u32(b, q->quietos[i]);
	/* de las tecnologias, solo las que ha tocado */
	n = q->n_tecnologias * EE_SK_TEAMS;
	pon_u32(b, (uint32_t)q->n_tecnologias);
	for (i = 0, k = 0; i < n; i++)
		k += q->tecnologias[i] != 0;
	pon_u32(b, (uint32_t)k);
	for (i = 0; i < n; i++)
		if (q->tecnologias[i]) {
			pon_u32(b, (uint32_t)i);
			pon_u32(b, q->tecnologias[i]);
		}
	for (k = 0; k < EE_SK_TEAMS; k++) {
		for (r = 0; r < EE_SG_VARIABLES; r++)
			pon_u32(b, (uint32_t)q->variable[k][r]);
		for (r = 0; r < EE_SG_RECURSOS; r++) {
			pon_float(b, q->recogido[k][r]);
			pon_float(b, q->enviado[k][r]);
			pon_float(b, q->recibido[k][r]);
		}
		pon_u32(b, (uint32_t)q->puntos_civ[k]);
		pon_u32(b, (uint32_t)q->tope[k]);
		pon_u32(b, (uint32_t)q->epoca_final[k]);
	}
	pon_u32(b, q->ve_todo);
	pon_u32(b, q->cine);
	pon_float(b, q->cine_velocidad);
	pon_float(b, q->hora);
	pon_float(b, q->ciclo);
	pon_u32(b, q->dificultad);
	pon_u32(b, q->sin_hacer);
	pon_u32(b, q->dudosas);
	pon_u32(b, q->hechos);
	pon_u32(b, q->disparos);
}

static void pon_estado(ee_guardado_bufer *b, const ee_sk_match *m)
{
	const void *base[TABLAS_SIEMPRE];
	size_t n[TABLAS_SIEMPRE], s, id, cuenta;
	uint32_t v[EE_SKI_BONO_PALABRAS], filas = 0;
	ee_sk_poderes_de poderes[EE_SK_TEAMS];
	int t, k;

	base[TABLA_PARTIDA] = base[TABLA_EQUIPOS] = m;
	n[TABLA_PARTIDA] = 1;
	n[TABLA_EQUIPOS] = n[TABLA_AVANCES] = n[TABLA_RIVALES] = EE_SK_TEAMS;
	base[TABLA_RIVALES] = m->ia;
	base[TABLA_COLAS] = m->colas;
	n[TABLA_COLAS] = m->n_colas;
	base[TABLA_AVANCES] = m->avance;
	base[TABLA_ENTIDADES] = m->entities;
	n[TABLA_ENTIDADES] = m->n_entities;
	base[TABLA_FUENTES] = m->sources;
	n[TABLA_FUENTES] = m->n_sources;
	base[TABLA_GRANJAS] = m->granjas.lazos;
	n[TABLA_GRANJAS] = m->granjas.n;
	base[TABLA_MISILES] = m->misiles.lista;
	n[TABLA_MISILES] = m->misiles.n;
	base[TABLA_RECUERDOS] = m->niebla ? m->niebla->recuerdos.lista : NULL;
	n[TABLA_RECUERDOS] = m->niebla ? m->niebla->recuerdos.n : 0;
	base[TABLA_MEJORAS] = m->mejoras.lista;
	n[TABLA_MEJORAS] = m->mejoras.n;
	for (t = 0; t < TABLAS_SIEMPRE; t++) {
		s = abre_seccion(b, tablas[t].seccion);
		if (t == TABLA_PARTIDA)
			pon_u64(b, (uint64_t)m->ticks); /* long: 32 o 64 bits */
		pon_registros(b, t, base[t], n[t]);
		cierra_seccion(b, s);
	}

	s = abre_seccion(b, "ALIA");
	pon_alianzas(b, &m->alianzas);
	cierra_seccion(b, s);

	s = abre_seccion(b, "INVE");
	pon_u32(b, EE_SK_TEAMS);
	pon_u32(b, (uint32_t)m->researched_n);
	if (m->researched)
		memcpy(hueco_para(b, m->researched_n * EE_SK_TEAMS), m->researched,
			m->researched_n * EE_SK_TEAMS);
	cierra_seccion(b, s);

	/* solo los objetos que han ganado algo */
	s = abre_seccion(b, "BONO");
	pon_u32(b, EE_SKI_BONO_PALABRAS);
	cuenta = b->n;
	pon_u32(b, 0);
	for (t = 0; t < EE_SK_TEAMS; t++)
		for (id = 0; ee_ski_bono((ee_sk_match *)m, t, id, v, 0); id++) {
			for (k = 0; k < EE_SKI_BONO_PALABRAS && !v[k]; k++)
				;
			if (k == EE_SKI_BONO_PALABRAS)
				continue;
			pon_u32(b, (uint32_t)t);
			pon_u32(b, (uint32_t)id);
			for (k = 0; k < EE_SKI_BONO_PALABRAS; k++)
				pon_u32(b, v[k]);
			filas++;
		}
	en_u32(b->datos + cuenta, filas);
	cierra_seccion(b, s);

	s = abre_seccion(b, "PASO");
	pon_caminos(b, m);
	cierra_seccion(b, s);

	s = abre_seccion(b, "NIEB");
	pon_niebla(b, m->niebla);
	cierra_seccion(b, s);

	if (m->religion) {
		s = abre_seccion(b, "RELI");
		pon_religion(b, &m->religion->cal);
		cierra_seccion(b, s);
	}
	if (hay_civs(m)) {
		s = abre_seccion(b, "CIVI");
		pon_civs(b, m->civs);
		cierra_seccion(b, s);
		s = abre_seccion(b, tablas[TABLA_PODERES].seccion);
		for (k = 0; k < EE_SK_TEAMS; k++)
			poderes[k] = m->civs->de[k].poderes;
		pon_registros(b, TABLA_PODERES, poderes, EE_SK_TEAMS);
		cierra_seccion(b, s);
	}
	if (m->guion) {
		s = abre_seccion(b, "GUIO");
		pon_guion(b, m->guion);
		cierra_seccion(b, s);
	}
}

/* La cabeza del fichero, con lo que se sabe al empezar. */
static void pon_cabeza(ee_guardado_bufer *b)
{
	memcpy(hueco_para(b, 8), FIRMA, 8);
	pon_u32(b, VERSION);
	pon_u32(b, 0);
	pon_u64(b, 0);
	pon_u64(b, 0);
}

uint64_t ee_guardado_huella(const ee_sk_match *m)
{
	ee_guardado_bufer b = { 0 };
	uint64_t h;

	pon_cabeza(&b);
	pon_estado(&b, m);
	h = huella_de(1, b.datos, b.n);
	ee_guardado_libera(&b);
	return h;
}

/* ------------------------------------------------------------------- leer */

typedef struct {
	const unsigned char *d;
	size_t n, i;
	int corto; /* 1 si se ha pedido mas de lo que hay */
	int equipos; /* los que trae el fichero; los demas se quedan como al empezar */
} lector;

static const unsigned char *toma(lector *l, size_t n)
{
	if (l->corto || l->n - l->i < n) {
		l->corto = 1;
		return NULL;
	}
	l->i += n;
	return l->d + l->i - n;
}

static uint32_t lee_u32(lector *l)
{
	const unsigned char *d = toma(l, 4);

	return d ? ee_u32(d) : 0u;
}

static uint64_t lee_u64(lector *l)
{
	uint32_t bajo = lee_u32(l);

	return bajo | (uint64_t)lee_u32(l) << 32;
}

static float lee_float(lector *l)
{
	uint32_t u = lee_u32(l);
	float v;

	memcpy(&v, &u, 4);
	return v;
}

/* 0 si no cabe o lleva caracteres de control. */
static int lee_texto(lector *l, char *s, size_t caben)
{
	size_t n = lee_u32(l), i;
	const unsigned char *d;

	if (n >= caben || !(d = toma(l, n)))
		return 0;
	for (i = 0; i < n; i++)
		if (d[i] < 32 || d[i] == 127)
			return 0;
	memcpy(s, d, n);
	s[n] = '\0';
	return 1;
}

typedef struct {
	char nombre[5];
	uint32_t marcas, version;
	lector dentro;
} seccion;

typedef struct {
	seccion s[MAX_SECCIONES];
	uint32_t n;
	int equipos; /* los que trae el fichero */
} indice;

static int lee_seccion(lector *l, seccion *s)
{
	const unsigned char *nombre = toma(l, 4);
	uint64_t largo;

	memset(s, 0, sizeof *s);
	if (nombre)
		memcpy(s->nombre, nombre, 4);
	s->marcas = lee_u32(l);
	s->version = lee_u32(l);
	largo = lee_u64(l);
	if (l->corto || largo > l->n - l->i)
		return 0;
	s->dentro.equipos = l->equipos;
	s->dentro.n = (size_t)largo;
	s->dentro.d = toma(l, s->dentro.n);
	return 1;
}

/* Los primeros bytes. Con `total`, el tamano que dice tener el fichero; 0 si no es una
 * partida que se pueda leer. */
static int lee_cabeza(lector *l, uint32_t *secciones, uint64_t *total, uint64_t *huella,
		char *error, size_t n_error)
{
	const unsigned char *firma = toma(l, 8);
	uint32_t version = lee_u32(l);

	*secciones = lee_u32(l);
	*total = lee_u64(l);
	*huella = lee_u64(l);
	if (l->corto || memcmp(firma, FIRMA, 8) != 0)
		return falla(error, n_error, "no es una partida guardada");
	l->equipos = version == VERSION_OCHO ? 8 : EE_SK_TEAMS;
	if (version != VERSION && version != VERSION_OCHO)
		return falla(error, n_error, "la partida se guardo con otra version del motor (formato %u; "
			"este lee el %u)", (unsigned)version, VERSION);
	return 0;
}

static int abre_indice(const void *datos, size_t n, indice *x, char *error, size_t n_error)
{
	lector l = { 0 };
	uint64_t total, huella;
	uint32_t i, j;

	l.d = (const unsigned char *)datos;
	l.n = n;
	if (lee_cabeza(&l, &x->n, &total, &huella, error, n_error) != 0)
		return -1;
	x->equipos = l.equipos;
	if (total != n)
		return falla(error, n_error, "la partida guardada esta cortada");
	if (huella != huella_de(1, l.d + CABEZA, n - CABEZA))
		return falla(error, n_error, "la partida guardada esta danada");
	if (x->n > MAX_SECCIONES)
		return falla(error, n_error, "la partida guardada tiene demasiadas secciones");
	for (i = 0; i < x->n; i++) {
		if (!lee_seccion(&l, &x->s[i]))
			return falla(error, n_error, "la seccion %u de la partida guardada no cabe", (unsigned)i);
		for (j = 0; j < i; j++)
			if (!memcmp(x->s[j].nombre, x->s[i].nombre, 4))
				return falla(error, n_error, "la partida guardada repite una seccion");
	}
	return l.i == n ? 0 : falla(error, n_error, "sobran datos en la partida guardada");
}

/* La seccion, que tiene que estar y ser de una version conocida, o NULL. */
static lector *busca_seccion(indice *x, const char *nombre, char *error, size_t n_error)
{
	uint32_t i;

	for (i = 0; i < x->n; i++)
		if (!memcmp(x->s[i].nombre, nombre, 4)) {
			if (x->s[i].version == 1u)
				return &x->s[i].dentro;
			(void)falla(error, n_error, "la seccion %s es de una version mas nueva del motor", nombre);
			return NULL;
		}
	(void)falla(error, n_error, "a la partida guardada le falta la seccion %s", nombre);
	return NULL;
}

static int se_ha_acabado(const lector *l, const char *nombre, char *error, size_t n_error)
{
	return !l->corto && l->i == l->n ? 0 :
		falla(error, n_error, "la seccion %s no tiene el tamano que dice", nombre);
}

static int real_vale(float v, int limite, float mapa)
{
	if (!isfinite(v) || v > MAYOR || v < -MAYOR)
		return 0;
	if (limite == POSITIVO)
		return v >= 0.0f;
	if (limite == SITIO)
		return v >= -MARGEN && v <= mapa + MARGEN;
	return limite != UNO || (v >= -1.01f && v <= 1.01f);
}

/* Lo que hace falta saber para comprobar un indice. */
typedef struct {
	size_t entidades, fuentes;
	int64_t celdas;
	float mapa; /* el mayor de sus lados */
} limites;

static int entero_vale(const campo *c, int64_t v, const limites *x)
{
	switch (c->limite) {
	case ENTIDAD:
		return v >= c->menor && v < (int64_t)x->entidades;
	case ENTIDAD_1:
		return v >= 0 && v <= (int64_t)x->entidades;
	case FUENTE:
		return v >= c->menor && v < (int64_t)x->fuentes;
	case CELDA:
		return v >= -1 && v < x->celdas;
	case META:
		return v != -1 && v >= -1 - (int64_t)x->entidades && v <= x->celdas;
	case CLASE:
		return v >= 0 && v < EE_ANDA_CLASES;
	default:
		return v >= c->menor && v <= c->mayor;
	}
}

static int revisa_tabla(int tabla, const void *base, size_t n, const limites *x, char *error,
		size_t n_error)
{
	size_t i, k, j;

	for (i = 0; i < n; i++)
		for (k = 0; k < tablas[tabla].n; k++) {
			const campo *c = &tablas[tabla].campos[k];
			const unsigned char *de = (const unsigned char *)base + donde_esta(tabla, c, i);

			for (j = 0; j < c->cuantos; j++) {
				uint32_t u = saca_numero(c, de, j);
				int32_t entero;
				float real;

				memcpy(&entero, &u, 4);
				memcpy(&real, &u, 4);
				if (c->tipo == REAL ? real_vale(real, c->limite, x->mapa) :
					entero_vale(c, c->tipo != ENTERO ? (int64_t)u : (int64_t)entero, x))
					continue;
				return c->tipo == REAL ?
					falla(error, n_error, "%s %lu: %s no vale (%g)", tablas[tabla].seccion,
						(unsigned long)i, c->nombre, (double)real) :
					falla(error, n_error, "%s %lu: %s no vale (%ld)", tablas[tabla].seccion,
						(unsigned long)i, c->nombre, (long)entero);
			}
		}
	return 0;
}

/* Cuantos registros trae la seccion, que tienen que caber en ella y no pasar de `tope`. */
static int abre_registros(lector *l, int tabla, size_t tope, size_t *n, size_t *cada, char *error,
		size_t n_error)
{
	size_t k, suma = 0;

	*n = lee_u32(l);
	*cada = lee_u32(l);
	if (l->corto || *n > tope)
		return falla(error, n_error, "la seccion %s tiene demasiados registros",
			tablas[tabla].seccion);
	/* un registro mas corto es de antes de anadir campos al final */
	for (k = 0; k < tablas[tabla].n && suma < *cada; k++)
		suma += 4u * tablas[tabla].campos[k].cuantos;
	if (!*cada || suma != *cada)
		return falla(error, n_error, "los registros de la seccion %s son de otra version del motor",
			tablas[tabla].seccion);
	if ((l->n - l->i) / *cada != *n || (l->n - l->i) % *cada)
		return falla(error, n_error, "la seccion %s no tiene el tamano que dice",
			tablas[tabla].seccion);
	return 0;
}

static int lee_registros(lector *l, int tabla, void *base, size_t n, size_t cada, char *error,
		size_t n_error)
{
	size_t i, k, j;

	for (i = 0; i < n; i++) {
		const unsigned char *d = toma(l, cada);
		size_t van = 0;

		for (k = 0; k < tablas[tabla].n; k++) {
			const campo *c = &tablas[tabla].campos[k];
			unsigned char *a = (unsigned char *)base + donde_esta(tabla, c, i);

			for (j = 0; j < c->cuantos; j++) {
				uint32_t v = c->defecto;

				if (van < cada) {
					v = ee_u32(d + van);
					van += 4;
					if (c->limite == CLASE) {
						if (clase_de_codigo(v) < 0)
							return falla(error, n_error, "%s %lu: %s no vale (%lu)",
								tablas[tabla].seccion, (unsigned long)i, c->nombre, (unsigned long)v);
						v = (uint32_t)clase_de_codigo(v);
					}
				}
				if (c->tipo == MEDIO) {
					uint16_t medio = (uint16_t)v;

					if (v > 65535u)
						return falla(error, n_error, "%s %lu: %s no vale (%lu)",
							tablas[tabla].seccion, (unsigned long)i, c->nombre, (unsigned long)v);
					memcpy(a + 2u * j, &medio, 2);
				} else {
					memcpy(a + 4u * j, &v, 4);
				}
			}
		}
	}
	return se_ha_acabado(l, tablas[tabla].seccion, error, n_error);
}

/* Una ruta que vale en cualquier equipo y no sale de la carpeta del juego. */
static int ruta_relativa(const char *s)
{
	size_t n;

	if (!*s || strpbrk(s, "\\:"))
		return 0;
	for (;; s += n + 1) {
		n = strcspn(s, "/");
		if (!n || (n == 1 && s[0] == '.') || (n == 2 && s[0] == '.' && s[1] == '.'))
			return 0;
		if (!s[n])
			return 1;
	}
}

static int revisa_cabecera(const ee_guardado_cabecera *c, char *error, size_t n_error)
{
	int k;

	if (c->origen == EE_GUARDADO_ARCHIVO) {
		if (!ruta_relativa(c->archivo))
			return falla(error, n_error, "la ruta del mapa no es de dentro de la carpeta del juego");
	} else if (c->origen != EE_GUARDADO_ALEATORIO || c->aleatorio.tamano < 0 ||
		c->aleatorio.tamano >= EE_MAPGEN_TAMANOS || c->aleatorio.bioma < 0 ||
		c->aleatorio.bioma >= EE_MAPGEN_BIOMAS || c->aleatorio.forma < 0 ||
		c->aleatorio.forma >= EE_MAPGEN_FORMAS || c->aleatorio.antiguo < 0 ||
		c->aleatorio.antiguo >= EE_MAPGEN_ANTIGUOS ||
		(c->aleatorio.antiguo && c->aleatorio.forma > EE_MAPGEN_LLANURAS)) {
		return falla(error, n_error, "la partida guardada no dice bien cual es su mapa");
	} else if (!ee_mapgen_lado(c->aleatorio.tamano)) {
		return falla(error, n_error, "un mapa tan grande solo se abre con la version de 64 bits");
	}
	if (c->epoca_partida == EE_ESCENARIO_EPOCA ? c->origen != EE_GUARDADO_ARCHIVO :
		c->epoca_partida < 0 || c->epoca_partida >= EE_ECONOMY_EPOCHS)
		return falla(error, n_error, "la epoca inicial de la partida guardada no vale");
	if (c->jugadores && (c->jugadores < 2 || c->jugadores > EE_SK_TEAMS ||
		(c->origen == EE_GUARDADO_ALEATORIO &&
		c->jugadores > ee_mapgen_caben(c->aleatorio.tamano, c->aleatorio.forma))))
		return falla(error, n_error, "el numero de jugadores de la partida guardada no vale");
	for (k = 0; k < EE_SK_TEAMS; k++)
		if (c->bando[k] < 0 || c->bando[k] > EE_SK_TEAMS || c->tipo[k] < 0 ||
			c->tipo[k] > EE_CARACTER_AZAR)
			return falla(error, n_error, "los jugadores de la partida guardada no valen");
	if (c->juego < 0 || c->juego > 1 || c->epoca_final < 0 ||
		c->epoca_final > EE_ECONOMY_EPOCHS || c->maravillas < 0 ||
		c->maravillas > EE_SK_MARAVILLAS_META || c->maravillas_minutos < 0 ||
		c->maravillas_minutos > EE_SK_MARAVILLAS_MINUTOS_MAX ||
		c->limite_unidades < 0 ||
		c->limite_unidades > EE_SK_UNIT_LIMIT_MAX || c->reservas_por < 0 || c->reservas_por > 1000 ||
		c->reservas_fila > MAX_TIPO || c->rival_inactivo < 0 || c->rival_inactivo > 1 ||
		!(c->rate_scale > 0.0f) || !real_vale(c->rate_scale, POSITIVO, 0.0f) ||
		!real_vale(c->hora, POSITIVO, 0.0f) || c->epoca < 0 || c->epoca >= EE_ECONOMY_EPOCHS ||
		c->resultado < -1 || c->resultado > 1 || c->exploracion < EE_SK_MAPA_SIN_REGLAS ||
		c->exploracion > EE_SK_MAPA_POR_EXPLORAR || !real_vale(c->ancho, POSITIVO, 0.0f) ||
		!real_vale(c->alto, POSITIVO, 0.0f))
		return falla(error, n_error, "las opciones de la partida guardada no valen");
	return 0;
}

static void pon_cabecera(ee_guardado_bufer *b, const ee_guardado_cabecera *c)
{
	size_t s = abre_seccion(b, "CABE");
	int k;

	pon_texto(b, c->nombre, sizeof c->nombre);
	pon_u64(b, (uint64_t)c->fecha);
	pon_u32(b, (uint32_t)c->origen);
	pon_u32(b, (uint32_t)c->juego);
	pon_texto(b, c->archivo, sizeof c->archivo);
	pon_texto(b, c->entrada, sizeof c->entrada);
	pon_texto(b, c->mapa, sizeof c->mapa);
	pon_u32(b, c->aleatorio.semilla);
	pon_u32(b, (uint32_t)ee_mapgen_codigo(c->aleatorio.tamano));
	pon_u32(b, (uint32_t)c->aleatorio.bioma);
	pon_u32(b, (uint32_t)c->aleatorio.forma);
	pon_u32(b, (uint32_t)c->epoca_final);
	pon_u32(b, (uint32_t)c->jugadores);
	for (k = 0; k < EE_SK_TEAMS; k++) {
		pon_u32(b, (uint32_t)c->bando[k]);
		pon_u32(b, (uint32_t)c->tipo[k]);
	}
	pon_u32(b, (uint32_t)c->epoca_partida);
	pon_u32(b, (uint32_t)c->limite_unidades);
	pon_u32(b, (uint32_t)c->reservas_por);
	pon_u32(b, (uint32_t)c->rival_inactivo);
	pon_u32(b, c->reservas_fila);
	pon_float(b, c->rate_scale);
	pon_u64(b, c->datos);
	pon_u64(b, c->otros_datos);
	pon_u64(b, c->mapa_huella);
	pon_float(b, c->hora);
	pon_u32(b, (uint32_t)c->epoca);
	pon_u32(b, (uint32_t)c->resultado);
	pon_u32(b, (uint32_t)c->exploracion);
	pon_float(b, c->ancho);
	pon_float(b, c->alto);
	pon_u32(b, (uint32_t)c->maravillas);
	pon_u32(b, (uint32_t)c->maravillas_minutos);
	/* en el fichero, 0 es el segundo reparto, que es el que habia cuando se empezo a escribir */
	pon_u32(b, c->aleatorio.antiguo == EE_MAPGEN_ACTUAL ? REPARTO_ACTUAL :
		c->aleatorio.antiguo == EE_MAPGEN_SEGUNDO ? 0u : 1u);
	if (c->campana) { /* las demas quedan como siempre */
		pon_u32(b, (uint32_t)c->campana);
		pon_u32(b, (uint32_t)c->dificultad);
	}
	cierra_seccion(b, s);
}

static int lee_cabecera(lector *l, ee_guardado_cabecera *c, char *error, size_t n_error)
{
	int textos, k;

	memset(c, 0, sizeof *c);
	textos = lee_texto(l, c->nombre, sizeof c->nombre);
	c->fecha = (int64_t)lee_u64(l);
	c->origen = (int)lee_u32(l);
	c->juego = (int)lee_u32(l);
	textos = textos && lee_texto(l, c->archivo, sizeof c->archivo) &&
		lee_texto(l, c->entrada, sizeof c->entrada) && lee_texto(l, c->mapa, sizeof c->mapa);
	if (!textos)
		return falla(error, n_error, "un texto de la partida guardada no vale");
	c->aleatorio.semilla = lee_u32(l);
	c->aleatorio.tamano = ee_mapgen_de_codigo((int)lee_u32(l));
	c->aleatorio.bioma = (int)lee_u32(l);
	c->aleatorio.forma = (int)lee_u32(l);
	c->epoca_final = (int)lee_u32(l);
	c->jugadores = (int)lee_u32(l);
	for (k = 0; k < l->equipos; k++) {
		c->bando[k] = (int)lee_u32(l);
		c->tipo[k] = (int)lee_u32(l);
	}
	if (c->origen == EE_GUARDADO_ALEATORIO) {
		c->aleatorio.jugadores = c->jugadores;
		memcpy(c->aleatorio.bando, c->bando, sizeof c->aleatorio.bando);
	}
	c->epoca_partida = (int)lee_u32(l);
	c->limite_unidades = (int)lee_u32(l);
	c->reservas_por = (int)lee_u32(l);
	c->rival_inactivo = (int)lee_u32(l);
	c->reservas_fila = lee_u32(l);
	c->rate_scale = lee_float(l);
	c->datos = lee_u64(l);
	c->otros_datos = lee_u64(l);
	c->mapa_huella = lee_u64(l);
	c->hora = lee_float(l);
	c->epoca = (int)lee_u32(l);
	c->resultado = (int)lee_u32(l);
	c->exploracion = (int)lee_u32(l);
	c->ancho = lee_float(l);
	c->alto = lee_float(l);
	/* vinieron despues: faltan en las partidas de antes */
	if (!l->corto && l->i < l->n)
		c->maravillas = (int)lee_u32(l);
	if (!l->corto && l->i < l->n)
		c->maravillas_minutos = (int)lee_u32(l);
	/* sin decirlo, el mapa aleatorio es de cuando tenian menos bosques y peces */
	c->aleatorio.antiguo = c->origen == EE_GUARDADO_ALEATORIO ? EE_MAPGEN_PRIMERO : EE_MAPGEN_ACTUAL;
	if (!l->corto && l->i < l->n)
	{
		uint32_t reparto = lee_u32(l);

		c->aleatorio.antiguo = reparto == REPARTO_ACTUAL ? EE_MAPGEN_ACTUAL :
			reparto == 0 ? EE_MAPGEN_SEGUNDO : reparto == 1 ? EE_MAPGEN_PRIMERO : -1;
	}
	if (!l->corto && l->i < l->n) {
		c->campana = (int)lee_u32(l);
		c->dificultad = (int)lee_u32(l);
		if (c->campana != 1 || c->dificultad < 0 || c->dificultad > 2)
			return falla(error, n_error, "no se entiende que mision es");
	}
	return se_ha_acabado(l, "CABE", error, n_error) != 0 || revisa_cabecera(c, error, n_error) != 0 ?
		-1 : 0;
}

int ee_guardado_lee_cabecera(const void *datos, size_t n, ee_guardado_cabecera *cabecera,
		char *error, size_t n_error)
{
	ee_guardado_cabecera c;
	lector l = { 0 };
	uint32_t secciones;
	uint64_t total, huella;
	seccion s;

	l.d = (const unsigned char *)datos;
	l.n = n;
	if (lee_cabeza(&l, &secciones, &total, &huella, error, n_error) != 0)
		return -1;
	if (!lee_seccion(&l, &s) || memcmp(s.nombre, "CABE", 4) != 0 || s.version != 1u)
		return falla(error, n_error, "no se entiende la cabecera de la partida guardada");
	if (lee_cabecera(&s.dentro, &c, error, n_error) != 0)
		return -1;
	*cabecera = c;
	return 0;
}

/* Lo investigado: un byte por equipo y tecnologia. */
static int lee_investigado(lector *l, ee_sk_match *m, const ee_techtree_db *arbol, char *error,
		size_t n_error)
{
	uint32_t equipos = lee_u32(l);
	size_t n = lee_u32(l), i, k;
	const unsigned char *d;

	if (l->corto || equipos != (uint32_t)l->equipos ||
		n != (arbol ? (size_t)ee_techtree_max_id(arbol) + 1 : 0u))
		return falla(error, n_error, "la partida guardada es de otro arbol de tecnologias");
	d = toma(l, n * equipos);
	if (se_ha_acabado(l, "INVE", error, n_error) != 0)
		return -1;
	for (i = 0; i < n * equipos; i++)
		if (d[i] > 3)
			return falla(error, n_error, "INVE %lu: no vale (%u)", (unsigned long)i, (unsigned)d[i]);
	for (i = 0; i < EE_SK_TEAMS; i++)
		for (k = 0; k < (size_t)m->research_len[i]; k++)
			if (m->research_queue[i][k] >= n)
				return falla(error, n_error, "EQUI %lu: no existe la tecnologia %lu", (unsigned long)i,
					(unsigned long)m->research_queue[i][k]);
	if (!n)
		return 0;
	if (!m->researched) { /* al comprobar lo que se escribe no se monta el arbol */
		m->researched = (unsigned char *)ee_calloc(n * EE_SK_TEAMS, 1);
		m->researched_n = n;
	}
	memcpy(m->researched, d, n * equipos);
	return 0;
}

static int lee_bonos(lector *l, ee_sk_match *m, int montar, char *error, size_t n_error)
{
	uint32_t palabras = lee_u32(l), filas = lee_u32(l), i, k;

	if (l->corto || (palabras != EE_SKI_BONO_PALABRAS && palabras != EE_SKI_BONO_SIN_RELIGION))
		return falla(error, n_error, "la seccion BONO es de otra version del motor");
	for (i = 0; i < filas && !l->corto; i++) {
		uint32_t team = lee_u32(l), id = lee_u32(l), v[EE_SKI_BONO_PALABRAS];

		for (k = 0; k < EE_SKI_BONO_PALABRAS; k++) {
			float real;

			v[k] = k < palabras ? lee_u32(l) : 0u;
			memcpy(&real, &v[k], 4);
			if (k != EE_SKI_BONO_AREA && !real_vale(real, LIBRE, 0.0f))
				return falla(error, n_error, "BONO %lu: no vale", (unsigned long)i);
		}
		if (l->corto || team >= EE_SK_TEAMS ||
			(montar && !ee_ski_bono(m, (int)team, id, v, 1)))
			return falla(error, n_error, "BONO %lu: no existe ese objeto", (unsigned long)i);
	}
	return se_ha_acabado(l, "BONO", error, n_error);
}

/* Lo que el paso por los caminos necesita del fichero antes de montarlos. */
typedef struct {
	int lado, ancho;
	uint32_t tramos;
	const unsigned char *d;
} caminos_leidos;

static int lee_caminos(lector *l, const ee_sk_match *m, caminos_leidos *c, char *error,
		size_t n_error)
{
	int lado = (int)(m->width + m->height) + 2;
	uint32_t i, antes_y = 0, antes_x = 0;

	c->lado = (int)lee_u32(l);
	c->ancho = (int)lee_u32(l);
	c->tramos = lee_u32(l);
	if (l->corto || (c->lado ? c->lado != lado || c->ancho < lado || c->ancho > lado + 4096 :
		c->ancho || c->tramos) || (l->n - l->i) / 16u != c->tramos || (l->n - l->i) % 16u)
		return falla(error, n_error, "la seccion PASO no corresponde a este mapa");
	c->d = toma(l, l->n - l->i);
	for (i = 0; i < c->tramos; i++) {
		const unsigned char *d = c->d + 16u * i;
		uint32_t cy = ee_u32(d), cx = ee_u32(d + 4), n = ee_u32(d + 8);

		/* van en orden y sin pisarse */
		if (cy >= (uint32_t)lado || cx >= (uint32_t)lado || !n || n > (uint32_t)lado - cx ||
			cy < antes_y || (cy == antes_y && cx < antes_x) || paso_de_codigo(ee_u32(d + 12)) < 0)
			return falla(error, n_error, "PASO %lu: no vale", (unsigned long)i);
		antes_y = cy;
		antes_x = cx + n;
	}
	return 0;
}

static int lee_capa(lector *l, ee_jugadores *capa, size_t n)
{
	size_t i = 0, k;

	while (i < n && !l->corto) {
		uint32_t v = lee_u32(l);

		k = (size_t)(v >> 16) + 1;
		if (k > n - i)
			return 0;
		while (k--)
			capa[i++] = (ee_jugadores)v;
	}
	return !l->corto;
}

/* `mayor`: hasta donde llegan los valores; con `menos_uno`, tambien vale -1. */
static int lee_tramos(lector *l, uint32_t *v, size_t n, size_t salto, uint32_t mayor, int menos_uno)
{
	size_t i = 0;

	while (i < n && !l->corto) {
		uint32_t valor = lee_u32(l), k = lee_u32(l);

		if (!k || k > n - i || (valor > mayor && !(menos_uno && valor == UINT32_MAX)))
			return 0;
		while (k--)
			v[salto * i++] = valor;
	}
	return !l->corto;
}

/* Que los apuntes esten enlazados como los deja recuerdo.c: cada uno, una sola vez, en la lista
 * de su entidad o en la de los huecos. */
static int revisa_recuerdos(const ee_recuerdos *r)
{
	unsigned char *visto = (unsigned char *)ee_calloc(r->n + 1, 1);
	size_t i, enlazados = 0;
	int k, bien = 1;

	for (i = 0; i <= r->entidades && bien; i++) {
		int libres = i == r->entidades;

		for (k = libres ? r->libre : r->cabeza[i]; k != -1 && bien; k = r->lista[k].siguiente) {
			if (k < 0 || (size_t)k >= r->n || visto[k] || (r->lista[k].quien == 0) != libres ||
				(!libres && (size_t)r->lista[k].entidad != i)) {
				bien = 0;
				break;
			}
			visto[k] = 1;
			enlazados++;
		}
	}
	for (i = 0; i < r->n; i++) { /* ver aspecto_de en skirmish-niebla.c */
		uint32_t a = r->lista[i].foto.aspecto;

		bien &= (a >> 5 & 3u) <= EE_SK_PUERTA && (a >> 7 & 15u) <= EE_MURO_CONECTOR &&
			(a >> 11 & 7u) <= EE_PUERTA_CELDAS;
	}
	free(visto);
	return bien && enlazados == r->n;
}

#define MAYOR_MS 10000000

/* En `m->religion` o, si no la hay, solo lo comprueba. */
static int lee_religion(lector *l, ee_sk_match *m, float mapa, char *error, size_t n_error)
{
	ee_calamidades *c = m->religion ? &m->religion->cal : NULL;
	uint32_t azar = lee_u32(l), numero = lee_u32(l), resto = lee_u32(l), activas = lee_u32(l);
	uint32_t enfermos, k;
	int bien = azar != 0 && resto < 1000000u && activas <= EE_CALAMIDADES_ACTIVAS;

	if (c && bien) {
		c->azar = azar;
		c->numero = numero;
		c->resto_us = (int32_t)resto;
		c->n_activas = (int)activas;
	}
	for (k = 0; bien && k < activas && !l->corto; k++) {
		ee_calamidad a;

		a.tipo = (int)lee_u32(l);
		a.equipo = (int)lee_u32(l);
		a.x = lee_float(l);
		a.y = lee_float(l);
		a.meta_x = lee_float(l);
		a.meta_y = lee_float(l);
		a.edad_ms = (int32_t)lee_u32(l);
		a.dura_ms = (int32_t)lee_u32(l);
		a.numero = lee_u32(l);
		bien = (a.tipo == EE_CAL_TERREMOTO || a.tipo == EE_CAL_HURACAN || a.tipo == EE_CAL_VOLCAN ||
			a.tipo == EE_CAL_TORMENTA) &&
			a.equipo >= 0 && a.equipo < m->n_jugadores && real_vale(a.x, SITIO, mapa) &&
			real_vale(a.y, SITIO, mapa) && real_vale(a.meta_x, SITIO, mapa) &&
			real_vale(a.meta_y, SITIO, mapa) && a.edad_ms >= 0 && a.edad_ms < a.dura_ms &&
			a.dura_ms <= MAYOR_MS;
		if (c)
			c->activa[k] = a;
	}
	enfermos = bien ? lee_u32(l) : 0u;
	for (k = 0; bien && k < enfermos && !l->corto; k++) {
		uint32_t quien = lee_u32(l), cual = lee_u32(l);
		ee_cal_mal mal;

		mal.resto_ms = (int32_t)lee_u32(l);
		mal.golpe_ms = (int32_t)lee_u32(l);
		mal.equipo = (int)lee_u32(l);
		bien = quien < m->n_entities && cual < EE_CALAMIDADES_MALES && mal.resto_ms > 0 &&
			mal.resto_ms <= MAYOR_MS && mal.golpe_ms >= 0 && mal.golpe_ms <= MAYOR_MS &&
			mal.equipo >= 0 && mal.equipo < m->n_jugadores;
		if (c && bien)
			ee_calamidades_repone(c, m->n_entities, (int)quien, (int)cual, &mal);
	}
	if (!bien || l->corto)
		return falla(error, n_error, "RELI: no valen las calamidades");
	return se_ha_acabado(l, "RELI", error, n_error);
}

/* En `m->civs` o, si no las hay, solo lo comprueba. */
static int lee_civs(lector *l, ee_sk_match *m, char *error, size_t n_error)
{
	uint32_t k, equipos = lee_u32(l);
	int bien = equipos == (uint32_t)l->equipos;

	for (k = 0; bien && k < equipos && !l->corto; k++) {
		uint32_t n = lee_u32(l), caidos, esclavos;
		const unsigned char *fichero;
		ee_civ civ;

		if (n > EE_CIV_FICHERO_MAX || (n && (int)k >= m->n_jugadores)) {
			bien = 0;
			break;
		}
		fichero = n ? toma(l, n) : NULL;
		caidos = lee_u32(l);
		esclavos = lee_u32(l);
		if (l->corto)
			break;
		/* cada paso se cobran todos los que se puede */
		bien = caidos <= EE_SK_MAX_ENTITIES && esclavos <= MAYOR_ESCLAVOS && (n || (!caidos && !esclavos));
		if (!bien || !n || !m->civs)
			continue;
		bien = ee_civ_leer(m->civs->db, fichero, n, &civ) == 0 && !civ.n_desconocidos &&
			ee_sk_set_civ(m, (int)k, &civ) == 0;
		m->civs->de[k].caidos = caidos;
		m->civs->de[k].esclavos = esclavos;
	}
	if (!bien || l->corto)
		return falla(error, n_error, "CIVI: no valen las civilizaciones");
	return se_ha_acabado(l, "CIVI", error, n_error);
}

/* Va detras de CIVI, que deja a cada uno como al empezar. */
static int lee_poderes(lector *l, ee_sk_match *m, const limites *lim, char *error, size_t n_error)
{
	ee_sk_poderes_de poderes[EE_SK_TEAMS];
	size_t n, cada;
	int k;

	if (abre_registros(l, TABLA_PODERES, EE_SK_TEAMS, &n, &cada, error, n_error) != 0)
		return -1;
	if (n != (size_t)l->equipos)
		return falla(error, n_error, "PODE: no son los jugadores que tienen que ser");
	if (lee_registros(l, TABLA_PODERES, poderes, n, cada, error, n_error) != 0 ||
		revisa_tabla(TABLA_PODERES, poderes, n, lim, error, n_error) != 0)
		return -1;
	for (k = 0; m->civs && k < l->equipos; k++)
		m->civs->de[k].poderes = poderes[k];
	if (m->civs)
		reglas_de_poderes(m); /* las de los poderes robados */
	return 0;
}

static int hay_seccion(const indice *x, const char *nombre)
{
	uint32_t i;

	for (i = 0; i < x->n && memcmp(x->s[i].nombre, nombre, 4) != 0; i++)
		;
	return i < x->n;
}

static int vuelta_vale(float avance)
{
	return avance >= 0.0f && avance < EE_VISION_PERIODO;
}

/* En `m->niebla`, que trae ya los recuerdos o es NULL si no hay niebla. */
static int lee_niebla(lector *l, ee_sk_match *m, int modo, char *error, size_t n_error)
{
	struct ee_sk_niebla *q = m->niebla;
	ee_vision *v = &q->vision;
	ee_recuerdos *r = &q->recuerdos;
	int i, j, bien = 1;

	q->modo = (int)lee_u32(l);
	if (l->corto || q->modo != modo)
		return falla(error, n_error, "la seccion NIEB no dice lo mismo que la cabecera");
	if (modo == EE_SK_MAPA_SIN_REGLAS) {
		if (r->n)
			return falla(error, n_error, "la partida guardada tiene recuerdos sin niebla");
		niebla_libera(m);
		return se_ha_acabado(l, "NIEB", error, n_error);
	}
	if (ee_vision_crea(v, m->width, m->height, 1) != 0)
		return falla(error, n_error, "el mapa no tiene un tamano valido");
	v->sin_niebla = modo == EE_SK_MAPA_VISIBLE;
	for (i = 0; i < l->equipos; i++)
		for (j = 0; j < l->equipos; j++) {
			q->epoca_vista[i][j] = lee_u32(l);
			bien &= q->epoca_vista[i][j] < (m->economy ? m->economy->n_epochs : EE_ECONOMY_EPOCHS);
		}
	bien &= lee_u32(l) == (uint32_t)v->columnas;
	bien &= lee_u32(l) == (uint32_t)v->filas;
	v->cursor = lee_u32(l);
	v->avance = lee_float(l);
	v->vueltas = lee_u32(l);
	bien &= v->cursor <= EE_SK_MAX_ENTITIES && vuelta_vale(v->avance);
	for (j = 0; j < EE_VISION_JUGADORES; j++) {
		uint32_t aliados = lee_u32(l);

		bien &= aliados <= 65535u && (aliados & EE_JUGADOR(j));
		v->aliados[j] = (ee_jugadores)aliados;
	}
	bien = bien && lee_capa(l, v->explorado, celdas_de(v)) &&
		lee_capa(l, v->visible, celdas_de(v)) && lee_capa(l, v->nuevo, celdas_de(v)) &&
		lee_capa(l, v->sonar, celdas_de(v)) && lee_capa(l, v->sonar_nuevo, celdas_de(v));
	for (j = 0; bien && j < EE_VISION_JUGADORES; j++)
		bien = lee_tramos(l, v->visto + j, bloques_de(v), EE_VISION_JUGADORES, v->vueltas, 0);
	if (!bien || l->corto)
		return falla(error, n_error, "NIEB: no vale lo que ve cada equipo");
	r->libre = (int)lee_u32(l);
	r->cursor = lee_u32(l);
	r->avance = lee_float(l);
	r->entidades = lee_u32(l);
	if (l->corto || r->entidades > 2u * EE_SK_MAX_ENTITIES || !vuelta_vale(r->avance) ||
		r->cursor > EE_SK_MAX_ENTITIES + r->n) {
		r->entidades = 0;
		return falla(error, n_error, "NIEB: no vale el reparto de los recuerdos");
	}
	r->cabeza = (int *)ee_malloc((r->entidades + 1) * sizeof *r->cabeza);
	if (!lee_tramos(l, (uint32_t *)r->cabeza, r->entidades, 1, (uint32_t)INT_MAX, 1) ||
		!revisa_recuerdos(r))
		return falla(error, n_error, "RECU: los recuerdos no estan bien enlazados");
	return se_ha_acabado(l, "NIEB", error, n_error);
}

static int espera_vale(float v)
{
	return v >= 0.0f && v <= 1000.0f;
}

static int lee_alianzas(lector *l, ee_sk_match *m, char *error, size_t n_error)
{
	ee_alianzas *a = &m->alianzas;
	uint32_t fijas = lee_u32(l);
	int j, k, bien = fijas <= 1u;

	memset(a, 0, sizeof *a);
	a->fijas = (int)fijas;
	a->hora = lee_float(l);
	bien &= real_vale(a->hora, POSITIVO, 0.0f);
	for (j = 0; j < EE_ALIANZAS_MAX; j++) {
		uint32_t estado = lee_u32(l), rotas = lee_u32(l);

		/* juegan los primeros, y nadie mas */
		bien &= estado <= EE_JUG_ELIMINADO && (estado != EE_JUG_VACIO) == (j < m->n_jugadores) &&
			rotas <= 1000000u;
		a->estado[j] = (unsigned char)estado;
		a->rotas[j] = (int)rotas;
		for (k = 0; k < EE_ALIANZAS_MAX; k++) {
			uint32_t relacion = lee_u32(l), de_aliado, propuesta;

			a->guerra[j][k] = lee_float(l);
			de_aliado = lee_u32(l);
			propuesta = lee_u32(l);
			a->caduca[j][k] = lee_float(l);
			a->insiste[j][k] = lee_float(l);
			bien &= relacion <= EE_REL_ALIADO && de_aliado <= 1u && propuesta <= EE_REL_ALIADO &&
				(j != k || relacion == EE_REL_ALIADO) && espera_vale(a->guerra[j][k]) &&
				espera_vale(a->caduca[j][k]) && espera_vale(a->insiste[j][k]);
			a->relacion[j][k] = (unsigned char)relacion;
			a->de_aliado[j][k] = (unsigned char)de_aliado;
			a->propuesta[j][k] = (unsigned char)propuesta;
		}
	}
	/* la relacion es la misma en los dos sentidos */
	for (j = 0; j < EE_ALIANZAS_MAX; j++)
		for (k = 0; k < j; k++)
			bien &= a->relacion[j][k] == a->relacion[k][j] && a->guerra[j][k] == a->guerra[k][j] &&
				a->de_aliado[j][k] == a->de_aliado[k][j];
	if (!bien || l->corto)
		return falla(error, n_error, "ALIA: no valen las alianzas");
	ee_alianzas_rehace(a);
	return se_ha_acabado(l, "ALIA", error, n_error);
}

/* 1 si todo lo que tiene dueno es de alguien que juega. */
static int duenos_valen(const ee_sk_match *m)
{
	int n = m->n_jugadores, bien = 1;
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		bien &= m->entities[i].team < n;
	for (i = 0; i < m->n_sources; i++)
		bien &= m->sources[i].dueno < n;
	for (i = 0; i < m->n_colas; i++)
		bien &= m->colas[i].equipo < n;
	for (i = 0; i < m->mejoras.n; i++)
		bien &= m->mejoras.lista[i].equipo < n;
	for (i = 0; i < m->misiles.n; i++)
		bien &= m->misiles.lista[i].jugador < n;
	for (i = 0; m->niebla && i < m->niebla->recuerdos.n; i++)
		bien &= m->niebla->recuerdos.lista[i].foto.dueno < n;
	return bien;
}

/* Lo que no se ve mirando los campos de uno en uno. */
static int revisa_partida(const ee_sk_match *m, const limites *x, char *error, size_t n_error)
{
	size_t i;

	if (!duenos_valen(m))
		return falla(error, n_error, "hay algo de un jugador que no existe");
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive)
			continue;
		if ((e->state == EE_SK_ABOARD) != (e->a_bordo > 0) || (e->a_bordo &&
			(e->a_bordo == (int)i + 1 || m->entities[e->a_bordo - 1].a_bordo || e->building)))
			return falla(error, n_error, "ENTI %lu: no va bien a bordo", (unsigned long)i);
		if (e->fuego > 0.0f ? !e->fuego_de || e->fuego_de > m->n_jugadores : e->fuego_de != 0)
			return falla(error, n_error, "ENTI %lu: no vale lo que arde", (unsigned long)i);
		if (e->bomba > 0.0f ? !e->bomba_de || e->bomba_de > m->n_jugadores : e->bomba_de != 0)
			return falla(error, n_error, "ENTI %lu: no vale su carga", (unsigned long)i);
		if ((e->state == EE_SK_CALAMITY && !e->calamidad) || e->predica_va < 0.0f)
			return falla(error, n_error, "ENTI %lu: no vale lo que predica", (unsigned long)i);
		/* en quien desembarca es una cuenta; en los demas, cual de los dos extremos */
		if (e->ronda_va > 1 && (e->modo == EE_SK_MODO_PATRULLA || e->aire == EE_AIR_PLANE))
			return falla(error, n_error, "ENTI %lu: ronda_va no vale", (unsigned long)i);
		if (!(e->max_hp > 0.0f))
			return falla(error, n_error, "ENTI %lu: no tiene vida", (unsigned long)i);
	}
	/* se buscan por el edificio; las de uno caido las cierra el paso siguiente */
	for (i = 1; i < m->n_colas; i++)
		if (m->colas[i].edificio <= m->colas[i - 1].edificio)
			return falla(error, n_error, "COLA %lu: no va por orden de edificio", (unsigned long)i);
	/* se buscan por equipo y familia, y los puntos han de pesar lo que les toca */
	for (i = 0; i < m->mejoras.n; i++) {
		const ee_mejora *f = &m->mejoras.lista[i];

		if (!ee_mejoras_vale(m->mejoras.modo, f) || (i && (f->equipo < f[-1].equipo ||
			(f->equipo == f[-1].equipo && f->familia <= f[-1].familia))))
			return falla(error, n_error, "MEJO %lu: no vale", (unsigned long)i);
	}
	for (i = 0; i < m->misiles.n; i++)
		if (!(m->misiles.lista[i].total > 0.0f) || !(m->misiles.lista[i].tipo.radio >= 0.0f))
			return falla(error, n_error, "MISI %lu: no vale", (unsigned long)i);
	return m->rate_scale > 0.0f && x->mapa > 0.0f ? 0 :
		falla(error, n_error, "las opciones de la partida guardada no valen");
}

/* Lee el estado en `m`, recien puesto a cero con ee_sk_init. Con `montar`, `m` tiene ya su
 * arbol y se le ponen los bonos. */
/* Cuantos registros de `cada` palabras hay, si caben en lo que queda. */
static int cuantos_caben(lector *l, size_t cada, size_t *n)
{
	*n = lee_u32(l);
	return !l->corto && *n <= (l->n - l->i) / (4u * cada);
}

static int lee_guion(lector *l, ee_sk_match *m, const ee_guion *g, float mapa, char *error,
		size_t n_error)
{
	int equipo[EE_SCN_MAX_PLAYERS + 1], k, r, bien;
	uint32_t epocas, i32;
	ee_sk_guion *q;
	size_t i, n, tocadas;

	if (!g)
		return falla(error, n_error, "la partida guardada es de una mision y falta su guion");
	if (lee_u32(l) != 1u || lee_u32(l) != g->n_disparadores || lee_u32(l) != g->n_efectos ||
		lee_u32(l) != g->n_objetos || lee_u32(l) != g->n_zonas)
		return falla(error, n_error, "el guion de la mision no es el mismo");
	epocas = lee_u32(l);
	for (k = 0; k <= EE_SCN_MAX_PLAYERS; k++) {
		equipo[k] = (int)lee_u32(l);
		if (equipo[k] < -1 || equipo[k] >= m->n_jugadores)
			return falla(error, n_error, "GUIO: jugador que no existe");
	}
	/* las fichas de las entidades son las del fichero */
	n = m->n_entities;
	m->n_entities = 0;
	k = ee_sk_guion_pon(m, g, equipo, epocas, 1);
	m->n_entities = n;
	if (k != 0)
		return falla(error, n_error, "GUIO: no vale");
	q = m->guion;
	q->azar = lee_u32(l);
	q->reloj = lee_u32(l);
	q->resto = lee_float(l);
	q->segundo = lee_u32(l);
	q->numeradas = lee_u32(l);
	bien = real_vale(q->resto, POSITIVO, mapa) && q->segundo <= q->reloj / 1000u + 1u;
	for (i = 0; i < g->n_disparadores; i++) {
		i32 = lee_u32(l);
		bien &= i32 <= 3u;
		q->disparadores[i].encendido = i32 & 1u;
		q->disparadores[i].disparado = (unsigned char)((i32 >> 1) & 1u);
		q->disparadores[i].cierta = lee_u32(l);
	}
	if (!bien || !cuantos_caben(l, 4, &n))
		return falla(error, n_error, "GUIO: no valen sus disparadores");
	q->esperas = (ee_sg_espera *)ee_calloc(n + 1, sizeof *q->esperas);
	q->n_esperas = q->caben_esperas = n;
	for (i = 0; i < n; i++) {
		q->esperas[i].efecto = lee_u32(l);
		q->esperas[i].cuando = lee_u32(l);
		q->esperas[i].numero = lee_u32(l);
		q->esperas[i].de_cine = lee_u32(l);
		bien &= q->esperas[i].efecto && q->esperas[i].efecto <= g->n_efectos &&
			q->esperas[i].de_cine <= (EE_SG_SE_PIERDE | EE_SG_NO_PARA);
	}
	if (!bien || !cuantos_caben(l, 1, &n) || n > EE_SG_FICHAS_MAX)
		return falla(error, n_error, "GUIO: no valen sus efectos");
	free(q->fichas);
	q->fichas = (ee_sg_ficha *)ee_calloc(n + 1, sizeof *q->fichas);
	q->n_fichas = q->caben_fichas = n;
	q->libre = n;
	for (i = 0; i < n && bien; i++) {
		ee_sg_ficha *f = &q->fichas[i];

		f->usada = lee_u32(l);
		bien &= f->usada <= 1u;
		if (!f->usada) {
			if (i < q->libre)
				q->libre = i;
			continue;
		}
		f->ref = lee_u32(l);
		f->entidad = (int32_t)lee_u32(l);
		f->tipo = lee_u32(l);
		f->equipo = (int32_t)lee_u32(l);
		f->x = lee_float(l);
		f->y = lee_float(l);
		f->antes_x = lee_float(l);
		f->antes_y = lee_float(l);
		for (k = 0; k < EE_SG_VARIABLES_UNIDAD; k++)
			f->variable[k] = (int32_t)lee_u32(l);
		f->cadaver = lee_float(l);
		f->dura_mas = lee_float(l);
		f->escala = lee_float(l);
		f->comida = lee_float(l);
		bien &= f->entidad >= -1 && f->entidad < (int32_t)m->n_entities && f->tipo <= MAX_TIPO &&
			f->equipo >= 0 && f->equipo < m->n_jugadores && real_vale(f->x, SITIO, mapa) &&
			real_vale(f->y, SITIO, mapa) && real_vale(f->antes_x, SITIO, mapa) &&
			real_vale(f->antes_y, SITIO, mapa) && real_vale(f->cadaver, POSITIVO, mapa) &&
			real_vale(f->dura_mas, LIBRE, mapa) && real_vale(f->escala, POSITIVO, mapa) &&
			real_vale(f->comida, LIBRE, mapa);
	}
	for (i = 0; i < m->n_entities && bien; i++)
		bien = (size_t)m->entities[i].ficha <= n;
	if (l->corto || !bien || !cuantos_caben(l, 2, &n))
		return falla(error, n_error, "GUIO: no valen sus unidades");
	q->fuentes = (ee_sg_fuente *)ee_calloc(n + 1, sizeof *q->fuentes);
	q->n_fuentes = n;
	for (i = 0; i < n; i++) {
		q->fuentes[i].serie = lee_u32(l);
		q->fuentes[i].fuente = (int32_t)lee_u32(l);
		bien &= q->fuentes[i].fuente >= 0 && (size_t)q->fuentes[i].fuente < m->n_sources &&
			(!i || q->fuentes[i].serie >= q->fuentes[i - 1].serie);
	}
	if (!bien || !cuantos_caben(l, 2, &n))
		return falla(error, n_error, "GUIO: no valen sus fuentes");
	q->fijas = (ee_sg_fija *)ee_calloc(n + 1, sizeof *q->fijas);
	q->n_fijas = q->caben_fijas = n;
	for (i = 0; i < n; i++) {
		int32_t v;

		q->fijas[i].objeto = lee_u32(l);
		v = q->fijas[i].miembro = (int32_t)lee_u32(l);
		bien &= q->fijas[i].objeto && q->fijas[i].objeto <= g->n_objetos &&
			(v < 0 ? (size_t)~v < m->n_sources : (size_t)v < q->n_fichas);
	}
	if (!bien || !cuantos_caben(l, 3, &n))
		return falla(error, n_error, "GUIO: no valen sus objetos");
	q->nombres = (ee_sg_nombre *)ee_calloc(n + 1, sizeof *q->nombres);
	q->n_nombres = q->caben_nombres = n;
	for (i = 0; i < n; i++) {
		q->nombres[i].equipo = (int32_t)lee_u32(l);
		q->nombres[i].tipo = lee_u32(l);
		q->nombres[i].efecto = lee_u32(l);
		bien &= q->nombres[i].efecto && q->nombres[i].efecto <= g->n_efectos;
	}
	if (!bien || !cuantos_caben(l, 1, &n))
		return falla(error, n_error, "GUIO: no valen sus nombres");
	q->textos = (uint32_t *)ee_calloc(n + 1, sizeof *q->textos);
	q->n_textos = q->caben_textos = n;
	for (i = 0; i < n; i++) {
		q->textos[i] = lee_u32(l);
		bien &= q->textos[i] && q->textos[i] <= g->n_efectos;
	}
	if (!bien || !cuantos_caben(l, 1, &n))
		return falla(error, n_error, "GUIO: no valen sus textos");
	q->quietos = (uint32_t *)ee_calloc(n + 1, sizeof *q->quietos);
	q->n_quietos = q->caben_quietos = n;
	for (i = 0; i < n; i++)
		q->quietos[i] = lee_u32(l);
	n = lee_u32(l);
	if (n > MAX_TIPO + 1u || !cuantos_caben(l, 2, &tocadas))
		return falla(error, n_error, "GUIO: no valen sus tecnologias");
	free(q->tecnologias);
	q->tecnologias = (unsigned char *)ee_calloc(n * EE_SK_TEAMS, 1);
	q->n_tecnologias = n;
	for (i = 0; i < tocadas; i++) {
		size_t cual = lee_u32(l);

		i32 = lee_u32(l);
		if (cual >= n * EE_SK_TEAMS || !i32 || i32 > EE_SG_TEC_DADA)
			return falla(error, n_error, "GUIO: no valen sus tecnologias");
		q->tecnologias[cual] = (unsigned char)i32;
	}
	for (k = 0; k < EE_SK_TEAMS; k++) {
		for (r = 0; r < EE_SG_VARIABLES; r++)
			q->variable[k][r] = (int32_t)lee_u32(l);
		for (r = 0; r < EE_SG_RECURSOS; r++) {
			q->recogido[k][r] = lee_float(l);
			q->enviado[k][r] = lee_float(l);
			q->recibido[k][r] = lee_float(l);
			bien &= real_vale(q->recogido[k][r], POSITIVO, mapa) &&
				real_vale(q->enviado[k][r], POSITIVO, mapa) &&
				real_vale(q->recibido[k][r], POSITIVO, mapa);
		}
		q->puntos_civ[k] = (int32_t)lee_u32(l);
		q->tope[k] = (int32_t)lee_u32(l);
		q->epoca_final[k] = (int32_t)lee_u32(l);
	}
	q->ve_todo = lee_u32(l);
	q->cine = lee_u32(l);
	q->cine_velocidad = lee_float(l);
	q->hora = lee_float(l);
	q->ciclo = lee_float(l);
	q->dificultad = lee_u32(l);
	q->sin_hacer = lee_u32(l);
	q->dudosas = lee_u32(l);
	q->hechos = lee_u32(l);
	q->disparos = lee_u32(l);
	bien &= q->cine <= 1u && real_vale(q->cine_velocidad, POSITIVO, mapa) &&
		real_vale(q->hora, POSITIVO, mapa) && real_vale(q->ciclo, POSITIVO, mapa) && q->dificultad <= 2u;
	return !bien ? falla(error, n_error, "GUIO: no vale") : se_ha_acabado(l, "GUIO", error, n_error);
}

static int lee_estado(indice *x, ee_sk_match *m, const ee_techtree_db *arbol, const ee_guion *guion,
		int montar, int exploracion, caminos_leidos *paso, char *error, size_t n_error)
{
	static const size_t tope[TABLAS_SIEMPRE] = { 1, EE_SK_TEAMS, EE_SK_MAX_ENTITIES, EE_SK_TEAMS, EE_SK_TEAMS,
		EE_SK_MAX_ENTITIES, MAX_FUENTES, MAX_FUENTES, EE_SK_MAX_ENTITIES,
		(size_t)EE_VISION_JUGADORES * EE_SK_MAX_ENTITIES, EE_SK_TEAMS * MAX_TIPO };
	float ancho = m->width, alto = m->height;
	void *base[TABLAS_SIEMPRE];
	size_t n[TABLAS_SIEMPRE], cada;
	limites lim;
	lector *l;
	int t;

	base[TABLA_PARTIDA] = base[TABLA_EQUIPOS] = m;
	base[TABLA_AVANCES] = m->avance;
	base[TABLA_RIVALES] = m->ia;
	for (t = 0; t < TABLAS_SIEMPRE; t++) {
		l = busca_seccion(x, tablas[t].seccion, error, n_error);
		if (!l)
			return -1;
		if (t == TABLA_PARTIDA) {
			uint64_t pasos = lee_u64(l);

			/* un unsigned long de 32 bits tiene que poder con ellos */
			if (pasos > UINT32_MAX)
				return falla(error, n_error, "la partida guardada dura demasiado");
			m->ticks = (unsigned long)pasos;
		}
		if (abre_registros(l, t, tope[t], &n[t], &cada, error, n_error) != 0)
			return -1;
		if (t <= TABLA_RIVALES && t != TABLA_COLAS && t != TABLA_PARTIDA && n[t] != (size_t)l->equipos)
			return falla(error, n_error, "la partida guardada es de %lu equipos",
				(unsigned long)n[t]);
		/* de lo que falta por reservar ya se sabe que cabe en el fichero */
		if (t == TABLA_COLAS) {
			m->colas = (ee_sk_cola *)ee_calloc(n[t], sizeof *m->colas);
			m->n_colas = m->max_colas = n[t];
			base[t] = m->colas;
		} else if (t == TABLA_ENTIDADES) {
			m->entities = (ee_sk_entity *)ee_calloc(n[t], sizeof *m->entities);
			m->n_entities = n[t];
			base[t] = m->entities;
		} else if (t == TABLA_FUENTES) {
			m->sources = (ee_sk_source *)ee_calloc(n[t], sizeof *m->sources);
			m->n_sources = n[t];
			base[t] = m->sources;
		} else if (t == TABLA_GRANJAS) {
			m->granjas.lazos = (ee_granja_lazo *)ee_calloc(n[t], sizeof *m->granjas.lazos);
			m->granjas.n = m->granjas.caben = n[t];
			base[t] = m->granjas.lazos;
		} else if (t == TABLA_MISILES) {
			m->misiles.lista = (ee_misil *)ee_calloc(n[t], sizeof *m->misiles.lista);
			m->misiles.n = m->misiles.caben = n[t];
			base[t] = m->misiles.lista;
		} else if (t == TABLA_RECUERDOS) {
			/* la suelta ee_sk_free si algo falla */
			m->niebla = (struct ee_sk_niebla *)ee_calloc(1, sizeof *m->niebla);
			m->niebla->recuerdos.lista = (ee_recuerdo *)ee_calloc(n[t], sizeof(ee_recuerdo));
			m->niebla->recuerdos.n = m->niebla->recuerdos.caben = n[t];
			base[t] = m->niebla->recuerdos.lista;
		} else if (t == TABLA_MEJORAS) {
			m->mejoras.lista = (ee_mejora *)ee_calloc(n[t], sizeof *m->mejoras.lista);
			m->mejoras.n = m->mejoras.caben = n[t];
			base[t] = m->mejoras.lista;
		}
		if (lee_registros(l, t, base[t], n[t], cada, error, n_error) != 0)
			return -1;
	}
	/* los sitios que el fichero no trae no juegan: se quedan como los deja ee_sk_reset */
	for (t = x->equipos; t < EE_SK_TEAMS; t++) {
		m->capital[t] = -1;
		m->ia[t].explorador = -1;
		m->ia[t].timer = 0.12f * (float)(t - 1);
	}
	if (m->width != ancho || m->height != alto)
		return falla(error, n_error, "la partida guardada es de un mapa de otro tamano");
	l = busca_seccion(x, "PASO", error, n_error);
	if (!l || lee_caminos(l, m, paso, error, n_error) != 0)
		return -1;
	lim.entidades = m->n_entities;
	lim.fuentes = m->n_sources;
	lim.celdas = paso->lado ? (int64_t)paso->ancho * paso->ancho : 1;
	lim.mapa = ancho > alto ? ancho : alto;
	for (t = 0; t < TABLAS_SIEMPRE; t++)
		if (revisa_tabla(t, base[t], n[t], &lim, error, n_error) != 0)
			return -1;
	if (revisa_partida(m, &lim, error, n_error) != 0)
		return -1;
	l = busca_seccion(x, "ALIA", error, n_error);
	if (!l || lee_alianzas(l, m, error, n_error) != 0)
		return -1;
	l = busca_seccion(x, "NIEB", error, n_error);
	if (!l || lee_niebla(l, m, exploracion, error, n_error) != 0)
		return -1;
	/* las partidas de antes no la tienen: siguen sin ninguna calamidad */
	if (hay_seccion(x, "RELI")) {
		if (montar && !m->religion)
			return falla(error, n_error, "la partida guardada tiene religion y faltan sus datos");
		l = busca_seccion(x, "RELI", error, n_error);
		if (!l || lee_religion(l, m, lim.mapa, error, n_error) != 0)
			return -1;
	}
	if (hay_seccion(x, "CIVI")) {
		if (montar && !m->civs)
			return falla(error, n_error,
				"la partida guardada tiene civilizaciones y faltan sus datos");
		l = busca_seccion(x, "CIVI", error, n_error);
		if (!l || lee_civs(l, m, error, n_error) != 0)
			return -1;
		/* las de antes no la tienen */
		if (hay_seccion(x, "PODE")) {
			l = busca_seccion(x, "PODE", error, n_error);
			if (!l || lee_poderes(l, m, &lim, error, n_error) != 0)
				return -1;
		}
	}
	if (hay_seccion(x, "GUIO")) {
		l = busca_seccion(x, "GUIO", error, n_error);
		if (!l || lee_guion(l, m, guion, lim.mapa, error, n_error) != 0)
			return -1;
	}
	l = busca_seccion(x, "INVE", error, n_error);
	if (!l || lee_investigado(l, m, arbol, error, n_error) != 0)
		return -1;
	l = busca_seccion(x, "BONO", error, n_error);
	return l ? lee_bonos(l, m, montar, error, n_error) : -1;
}

static int lee_vista(lector *l, float mapa, ee_guardado_vista *v, char *error, size_t n_error)
{
	v->centro_x = lee_float(l);
	v->centro_y = lee_float(l);
	v->distancia = lee_float(l);
	v->resto_ms = (int)lee_u32(l);
	if (se_ha_acabado(l, "VIST", error, n_error) != 0)
		return -1;
	return real_vale(v->centro_x, SITIO, mapa) && real_vale(v->centro_y, SITIO, mapa) &&
		real_vale(v->distancia, POSITIVO, 0.0f) && v->distancia > 0.0f && v->resto_ms >= 0 &&
		v->resto_ms <= 1000 ? 0 : falla(error, n_error, "la camara de la partida guardada no vale");
}

/* Todo menos los caminos. */
static int interpreta(const void *datos, size_t n, const ee_guardado_entorno *w, ee_sk_match *m,
		int montar, ee_guardado_cabecera *c, ee_guardado_vista *v, caminos_leidos *paso, char *error,
		size_t n_error)
{
	static const char conocidas[][5] = { "CABE", "ALIA", "INVE", "BONO", "PASO", "NIEB",
		"RELI", "CIVI", "VIST", "GUIO" };
	indice x;
	lector *l;
	uint32_t i;
	size_t k;

	if (abre_indice(datos, n, &x, error, n_error) != 0)
		return -1;
	/* una seccion desconocida se puede saltar solo si ella misma lo dice */
	for (i = 0; i < x.n; i++) {
		int conocida = !(x.s[i].marcas & OBLIGATORIA);

		for (k = 0; k < CUANTOS(conocidas); k++)
			conocida |= !memcmp(x.s[i].nombre, conocidas[k], 4);
		for (k = 0; k < TABLAS; k++)
			conocida |= !memcmp(x.s[i].nombre, tablas[k].seccion, 4);
		if (!conocida)
			return falla(error, n_error, "la partida se guardo con una version mas nueva del motor");
	}
	if (!x.n || memcmp(x.s[0].nombre, "CABE", 4) != 0)
		return falla(error, n_error, "la partida guardada no empieza por su cabecera");
	l = busca_seccion(&x, "CABE", error, n_error);
	if (!l || lee_cabecera(l, c, error, n_error) != 0)
		return -1;
	if (c->datos != w->datos || c->otros_datos != w->otros_datos)
		return falla(error, n_error, "la partida se guardo con otros datos del juego");
	if (c->mapa_huella != w->mapa_huella || c->ancho != w->ancho || c->alto != w->alto)
		return falla(error, n_error, "el mapa no es el mismo con el que se guardo la partida");
	if (lee_estado(&x, m, w->techtree, w->guion, montar, c->exploracion, paso, error, n_error) != 0)
		return -1;
	for (i = 0; w->economy && i < EE_SK_TEAMS; i++)
		if (m->epoch[i] >= w->economy->n_epochs)
			return falla(error, n_error, "la partida guardada esta en una epoca que no existe");
	l = busca_seccion(&x, "VIST", error, n_error);
	return l ? lee_vista(l, w->ancho > w->alto ? w->ancho : w->alto, v, error, n_error) : -1;
}

/* Rehace los caminos con el terreno del mapa y lo que habia puesto encima. */
static int monta_caminos(ee_sk_match *m, const caminos_leidos *c, char *error, size_t n_error)
{
	ee_sk_match entera = *m;
	struct ee_paths *p;
	uint32_t i;
	int k;

	if (!c->lado)
		return 0;
	/* sin nada en el mapa, la partida monta solo el terreno */
	m->entities = NULL;
	m->sources = NULL;
	m->n_entities = m->n_sources = 0;
	memset(&m->granjas, 0, sizeof m->granjas);
	m->niebla = NULL;
	ee_sk_walls_refresh(m);
	p = m->caminos;
	*m = entera;
	m->caminos = p;
	if (!p || ee_paths_cell(p, 0.5f, 1.5f) != c->ancho)
		return falla(error, n_error, "los caminos de la partida son de otra version del motor");
	for (i = 0; i < c->tramos; i++) {
		const unsigned char *d = c->d + 16u * i;
		int cy = (int)ee_u32(d), cx = (int)ee_u32(d + 4), n = (int)ee_u32(d + 8);
		int fila = ee_paths_cell(p, 0.5f, (float)cy + 0.5f), paso = paso_de_codigo(ee_u32(d + 12));

		for (k = cx; k < cx + n; k++) {
			if (ee_paths_type(p, fila + k) != EE_PASO_TIERRA)
				return falla(error, n_error, "PASO %lu: ahi no hay tierra", (unsigned long)i);
			ee_paths_set(p, k, cy, paso);
		}
	}
	(void)ee_paths_ready(p);
	return 0;
}

int ee_guardado_lee(const void *datos, size_t n, const ee_guardado_entorno *entorno,
		ee_sk_match *m, ee_guardado_cabecera *cabecera, ee_guardado_vista *vista, char *error,
		size_t n_error)
{
	ee_guardado_cabecera c;
	ee_guardado_vista v;
	caminos_leidos paso;
	struct ee_sk_niebla *niebla;
	ee_sk_match nueva;

	if (!(entorno->ancho > 0.0f) || !(entorno->alto > 0.0f) || entorno->ancho > 16384.0f ||
		entorno->alto > 16384.0f)
		return falla(error, n_error, "el mapa no tiene un tamano valido");
	ee_sk_init(&nueva, entorno->economy, entorno->ancho, entorno->alto, 1.0f);
	nueva.relieve = entorno->relieve;
	nueva.relieve_datos = entorno->relieve_datos;
	ee_sk_set_ground(&nueva, entorno->suelo, entorno->suelo_datos);
	if (entorno->sigilo)
		(void)ee_sk_set_stealth(&nueva, entorno->sigilo);
	if (entorno->religion)
		(void)ee_sk_set_religion(&nueva, entorno->religion);
	if (entorno->civs)
		(void)ee_sk_set_civs(&nueva, entorno->civs);
	ee_sk_set_techtree(&nueva, entorno->techtree);
	if (interpreta(datos, n, entorno, &nueva, 1, &c, &v, &paso, error, n_error) != 0 ||
		monta_caminos(&nueva, &paso, error, n_error) != 0) {
		ee_sk_free(&nueva);
		return -1;
	}
	/* ee_sk_set_fog deja listo lo que depende de que haya niebla; lo que se ve es lo guardado */
	niebla = nueva.niebla;
	nueva.niebla = NULL;
	ee_sk_set_fog(&nueva, c.exploracion);
	niebla_libera(&nueva);
	nueva.niebla = niebla;
	*m = nueva;
	if (cabecera)
		*cabecera = c;
	if (vista)
		*vista = v;
	return 0;
}

int ee_guardado_escribe(const ee_sk_match *m, const ee_guardado_cabecera *cabecera,
		const ee_guardado_vista *vista, ee_guardado_bufer *salida, char *error, size_t n_error)
{
	ee_guardado_cabecera c = *cabecera, leida;
	ee_guardado_entorno w;
	ee_guardado_vista v;
	caminos_leidos paso;
	ee_sk_match prueba;
	size_t s;
	int rc;

	if (ee_sk_in_view(m)) {
		salida->n = 0;
		return falla(error, n_error, "no se puede guardar mientras se dibuja");
	}
	c.hora = m->time;
	c.epoca = (int)m->epoch[0];
	c.resultado = m->result;
	c.exploracion = ee_sk_fog(m);
	c.ancho = m->width;
	c.alto = m->height;
	salida->n = 0;
	pon_cabeza(salida);
	pon_cabecera(salida, &c);
	pon_estado(salida, m);
	s = abre_seccion(salida, "VIST");
	pon_float(salida, vista->centro_x);
	pon_float(salida, vista->centro_y);
	pon_float(salida, vista->distancia);
	pon_u32(salida, (uint32_t)vista->resto_ms);
	cierra_seccion(salida, s);
	en_u64(salida->datos + 16, (uint64_t)salida->n);
	en_u64(salida->datos + 24, huella_de(1, salida->datos + CABEZA, salida->n - CABEZA));

	memset(&w, 0, sizeof w);
	w.economy = m->economy;
	w.techtree = m->techtree;
	w.ancho = m->width;
	w.alto = m->height;
	w.datos = c.datos;
	w.otros_datos = c.otros_datos;
	w.mapa_huella = c.mapa_huella;
	w.guion = m->guion ? m->guion->g : NULL;
	ee_sk_init(&prueba, m->economy, m->width, m->height, 1.0f);
	rc = salida->n > EE_GUARDADO_MAYOR ? falla(error, n_error, "la partida es demasiado grande") :
		interpreta(salida->datos, salida->n, &w, &prueba, 0, &leida, &v, &paso, error, n_error);
	ee_sk_free(&prueba);
	if (rc != 0)
		salida->n = 0;
	return rc;
}

/* ---------------------------------------------------------------- ficheros */

int ee_guardado_a_fichero(const char *ruta, const ee_guardado_bufer *b, char *error,
		size_t n_error)
{
	size_t n = strlen(ruta) + 5;
	char *temporal = (char *)ee_malloc(n);
	FILE *f;
	int bien;

	snprintf(temporal, n, "%s.tmp", ruta);
	f = fopen(temporal, "wb");
	if (!f) {
		free(temporal);
		return falla(error, n_error, "no se puede escribir en la carpeta de partidas");
	}
	bien = b->n > 0 && fwrite(b->datos, 1, b->n, f) == b->n && fflush(f) == 0;
	/* que este en el disco antes de quitar la anterior */
#ifdef _WIN32
	bien = bien && _commit(_fileno(f)) == 0;
	bien = fclose(f) == 0 && bien;
	bien = bien && MoveFileExA(temporal, ruta, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
#else
	bien = bien && fsync(fileno(f)) == 0;
	bien = fclose(f) == 0 && bien;
	bien = bien && rename(temporal, ruta) == 0;
#endif
	if (!bien)
		(void)remove(temporal);
	free(temporal);
	return bien ? 0 : falla(error, n_error, "no se ha podido escribir la partida; la anterior "
		"sigue como estaba");
}

static FILE *abre_fichero(const char *ruta, long *tamano, char *error, size_t n_error)
{
	FILE *f = fopen(ruta, "rb");

	if (!f) {
		(void)falla(error, n_error, "no se puede abrir la partida guardada");
		return NULL;
	}
	if (fseek(f, 0, SEEK_END) != 0 || (*tamano = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0 ||
		*tamano > (long)EE_GUARDADO_MAYOR) {
		fclose(f);
		(void)falla(error, n_error, "no es una partida guardada");
		return NULL;
	}
	return f;
}

int ee_guardado_de_fichero(const char *ruta, ee_guardado_bufer *b, char *error, size_t n_error)
{
	long tamano;
	FILE *f = abre_fichero(ruta, &tamano, error, n_error);
	size_t leidos;

	b->n = 0;
	if (!f)
		return -1;
	leidos = fread(hueco_para(b, (size_t)tamano), 1, (size_t)tamano, f);
	fclose(f);
	return leidos == (size_t)tamano ? 0 :
		falla(error, n_error, "no se ha podido leer la partida guardada");
}

int ee_guardado_cabecera_de_fichero(const char *ruta, ee_guardado_cabecera *cabecera,
		char *error, size_t n_error)
{
	unsigned char d[EE_GUARDADO_PRINCIPIO];
	ee_guardado_cabecera c;
	long tamano;
	FILE *f = abre_fichero(ruta, &tamano, error, n_error);
	size_t n;

	if (!f)
		return -1;
	n = fread(d, 1, sizeof d, f);
	fclose(f);
	if (ee_guardado_lee_cabecera(d, n, &c, error, n_error) != 0)
		return -1;
	if (((uint64_t)ee_u32(d + 20) << 32 | ee_u32(d + 16)) != (uint64_t)tamano)
		return falla(error, n_error, "la partida guardada esta cortada");
	*cabecera = c;
	return 0;
}

int ee_guardado_ruta(const char *datos, const char *fichero, char *relativa, size_t n)
{
	size_t i, k = 0;

	for (i = 0; datos[i]; i++) {
		int a = datos[i] == '\\' ? '/' : datos[i], b = fichero[i] == '\\' ? '/' : fichero[i];

		if (a != b)
			return -1;
	}
	if (i && datos[i - 1] != '/' && datos[i - 1] != '\\' && fichero[i] != '/' && fichero[i] != '\\')
		return -1;
	while (fichero[i] == '/' || fichero[i] == '\\')
		i++;
	for (; fichero[i] && k + 1 < n; i++)
		relativa[k++] = (char)(fichero[i] == '\\' ? '/' : fichero[i]);
	if (!n || fichero[i])
		return -1;
	relativa[k] = '\0';
	return ruta_relativa(relativa) ? 0 : -1;
}

/* -------------------------------------------------------------- diferencias */

int ee_guardado_diferencia(const ee_guardado_bufer *a, const ee_guardado_bufer *b, char *texto,
		size_t n)
{
	indice x, y;
	uint32_t i;
	size_t k, j;
	int t;

	if (a->n == b->n && !memcmp(a->datos, b->datos, a->n))
		return 0;
	if (abre_indice(a->datos, a->n, &x, texto, n) != 0 || abre_indice(b->datos, b->n, &y, texto, n) != 0)
		return -1;
	for (i = 0; i < x.n && i < y.n; i++) {
		const lector *p = &x.s[i].dentro, *q = &y.s[i].dentro;
		size_t registro, resto, delante;

		if (memcmp(x.s[i].nombre, y.s[i].nombre, 4) != 0)
			break;
		for (k = 0; k < p->n && k < q->n && p->d[k] == q->d[k]; k++)
			;
		if (k == p->n && k == q->n)
			continue;
		for (t = 0; t < TABLAS && memcmp(tablas[t].seccion, x.s[i].nombre, 4) != 0; t++)
			;
		if (t == TABLAS || p->n != q->n || k < tablas[t].delante + 8u)
			return falla(texto, n, "%s: byte %lu (miden %lu y %lu)", x.s[i].nombre, (unsigned long)k,
				(unsigned long)p->n, (unsigned long)q->n);
		delante = tablas[t].delante + 8u;
		registro = (k - delante) / (4u * palabras_de(t));
		resto = (k - delante) % (4u * palabras_de(t)) / 4u;
		for (j = 0; resto >= tablas[t].campos[j].cuantos; j++)
			resto -= tablas[t].campos[j].cuantos;
		k -= (k - delante) % 4u;
		if (tablas[t].campos[j].tipo == REAL) {
			lector u = *p, v = *q;

			u.i = v.i = k;
			return falla(texto, n, "%s %lu %s[%lu]: %.9g y %.9g", x.s[i].nombre,
				(unsigned long)registro, tablas[t].campos[j].nombre, (unsigned long)resto,
				(double)lee_float(&u), (double)lee_float(&v));
		}
		return falla(texto, n, "%s %lu %s[%lu]: %ld y %ld", x.s[i].nombre, (unsigned long)registro,
			tablas[t].campos[j].nombre, (unsigned long)resto, (long)(int32_t)ee_u32(p->d + k),
			(long)(int32_t)ee_u32(q->d + k));
	}
	return falla(texto, n, "no tienen las mismas secciones");
}
