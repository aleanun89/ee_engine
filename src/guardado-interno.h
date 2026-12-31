/* SPDX-License-Identifier: GPL-3.0-only */
/* Lo unico de dentro de src/skirmish.c que necesita src/guardado.c. */
#ifndef EE_GUARDADO_INTERNO_H
#define EE_GUARDADO_INTERNO_H

#include <stddef.h>
#include <stdint.h>

#include "ee/skirmish.h"

/* Palabras de 32 bits de lo que suma lo investigado a un objeto: todas son float, salvo el
 * area, que es un numero de fila, y la ultima, que son bits. Las tres ultimas, de la religion,
 * faltan en las partidas guardadas antes. */
#define EE_SKI_BONO_PALABRAS 16
#define EE_SKI_BONO_SIN_RELIGION 13
#define EE_SKI_BONO_AREA 4

/* Lee en `v` lo que ha ganado el objeto `id` del equipo con lo investigado o, con `pon`, lo
 * pone. Son sumas de float y dependen del orden en que se investigo, que no se apunta en
 * ningun sitio: rehacerlas desde `researched` puede dar otro ultimo bit. 0 si la partida no
 * tiene arbol o no conoce ese objeto. */
int ee_ski_bono(ee_sk_match *m, int team, size_t id, uint32_t v[EE_SKI_BONO_PALABRAS], int pon);

#endif /* EE_GUARDADO_INTERNO_H */
