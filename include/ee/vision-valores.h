/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: valores PROPIOS de la vision, la ocultacion y el misil.
 *
 * Nada de esta tabla sale de los datos del juego: son decisiones del motor, juntas aqui para
 * poder cambiarlas. Lo medido se lee de dbobjects.dat y dbfamily.dat (docs/FORMATOS.md y
 * ee/sigilo.h). Las distancias van en celdas de la rejilla del mapa y los tiempos en
 * segundos de partida. */
#ifndef EE_VISION_VALORES_H
#define EE_VISION_VALORES_H

/* --- vision --- */
/* Cada cuanto se rehace lo que ve cada jugador. */
#define EE_VISION_PERIODO 0.5f
/* Celdas de vision por lado, como mucho: en un mapa mayor, cada una cubre 2 x 2 o mas de la
 * rejilla. Fija la memoria (16 MB, 25 con el sonar). */
#define EE_VISION_LADO_MAX 1536
/* Lado, en celdas de vision, de los bloques que recuerdan cuando se vieron (explorador). */
#define EE_VISION_BLOQUE 8

/* Lo que ve lo que no trae su vision en los datos (el mercante, que es propio), en celdas
 * del juego. */
#define EE_VISION_SIN_DATO 4.0f
/* Lo que se conoce al empezar alrededor de cada capital, centro o asentamiento, en celdas del
 * juego: para que se vean los primeros recursos. */
#define EE_VISION_INICIO 16.0f

/* --- recuerdos --- */
/* Lo que dura el recuerdo de una unidad que se perdio de vista. El de un edificio no caduca. */
#define EE_RECUERDO_MOVIL 60.0f

/* --- ocultacion --- */
/* Lo que sigue a la vista un oculto despues de cada ataque. */
#define EE_DELATADO 5.0f
/* 1: a un submarino solo lo descubre quien puede atacarlo segun dbfamily.dat. 0: cualquiera
 * que lo tenga a la vista, que es lo que darian los datos si +816 fuese una distancia. */
#define EE_SOLO_DETECTORES 1

/* --- misil del submarino nuclear --- */
/* Altura a la que sube antes de ir hacia el punto; alarga el vuelo. */
#define EE_MISIL_ALTURA 8.0f
/* 1: la explosion tambien dana a quien lo lanza y a sus aliados, como las bombas de los
 * bombarderos atomicos; las demas bombas y la artilleria no. Decidido por el usuario. */
#define EE_MISIL_DANA_PROPIOS 1
/* Se avisa a quien tenga algo a esta distancia del punto de caida. */
#define EE_MISIL_AVISO 4.0f

#endif /* EE_VISION_VALORES_H */
