/* SPDX-License-Identifier: GPL-3.0-only */
/* Datos del terreno de ee-play. */
#ifndef EE_PLAY_TERRENO_H
#define EE_PLAY_TERRENO_H

#include "ee/suelo.h"

typedef struct {
	int plano;           /* 1 = color plano pedido con --terreno-plano */
	int listo;           /* 1 = `mapa` esta preparado */
	ee_suelo mapa;       /* malla, texturas y agua (src/suelo.c) */
	unsigned n_texturas; /* texturas del juego cargadas */
	ee_suelo_medida medida; /* del ultimo fotograma */
} play_terreno;

#endif /* EE_PLAY_TERRENO_H */
