/* SPDX-License-Identifier: GPL-3.0-only */
/* Escaramuza propia: entidades, produccion, recoleccion, combate e IA rival. */
#include "guardado-interno.h"
#include "skirmish-guion-interno.h"
#include "ee/misil.h"
#include "ee/salidas.h"
#include "ee/tiro.h"

#include "ee/ee.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Reglas PROVISIONALES. Los IDs son reales (dbobjects.dat del juego base) y la
 * disponibilidad por epoca se consulta en dbtechtree.dat; costes, vida, ataque,
 * alcance, velocidad, tiempos de entrenamiento y de obra solo se usan si faltan
 * los datos del juego (ee_sk_stats_of, coste_regla y tiempo_regla). `trains` dice que
 * unidades entrena cada edificio si no hay arbol tecnologico; con el, las unidades de
 * tierra salen de sus filas (prepara_tablas) y de aqui solo se usa el nombre corto. */
static const ee_sk_rule reglas[] = {
	/* unidades */
	{ .object_id = 32, .cost = { 0, 0, 50, 0, 0, 0, 0 }, .train_time = 8.0f,
	  .hp = 40.0f, .attack = 4.0f, .range = 1.2f, .speed = 3.6f, .label = "Ciudadano" },
	{ .object_id = 20, .cost = { 0, 0, 60, 20, 0, 0, 0 }, .train_time = 10.0f,
	  .hp = 70.0f, .attack = 8.0f, .range = 1.2f, .speed = 3.2f, .label = "Clubman" },
	{ .object_id = 24, .cost = { 0, 0, 60, 40, 0, 0, 0 }, .train_time = 12.0f,
	  .hp = 90.0f, .attack = 10.0f, .range = 1.5f, .speed = 3.0f, .label = "Lancero" },
	{ .object_id = 207, .cost = { 0, 0, 50, 0, 30, 0, 0 }, .train_time = 12.0f,
	  .hp = 55.0f, .attack = 9.0f, .range = 6.0f, .speed = 3.2f, .label = "Hondero" },
	{ .object_id = 10, .cost = { 0, 0, 60, 50, 0, 0, 0 }, .train_time = 14.0f,
	  .hp = 60.0f, .attack = 11.0f, .range = 7.0f, .speed = 3.0f, .label = "Arquero" },
	{ .object_id = 22, .cost = { 0, 0, 80, 0, 0, 30, 0 }, .train_time = 14.0f,
	  .hp = 110.0f, .attack = 13.0f, .range = 1.3f, .speed = 3.0f, .label = "Espada corta" },
	{ .object_id = 296, .cost = { 0, 0, 70, 40, 0, 0, 0 }, .train_time = 13.0f,
	  .hp = 80.0f, .attack = 12.0f, .range = 4.5f, .speed = 3.1f, .label = "Jabalina" },
	{ .object_id = 15, .cost = { 0, 0, 70, 70, 0, 20, 0 }, .train_time = 16.0f,
	  .hp = 70.0f, .attack = 14.0f, .range = 8.0f, .speed = 3.0f, .label = "Arco compuesto" },
	{ .object_id = 23, .cost = { 0, 0, 100, 0, 0, 60, 0 }, .train_time = 18.0f,
	  .hp = 150.0f, .attack = 17.0f, .range = 1.4f, .speed = 2.9f, .label = "Espada larga" },
	{ .object_id = 137, .cost = { 0, 0, 120, 0, 0, 80, 0 }, .train_time = 20.0f,
	  .hp = 180.0f, .attack = 18.0f, .range = 1.5f, .speed = 4.6f, .label = "Caballeria" },
	/* aereas: vuelan a la altura de sus datos; el resto es provisional */
	{ .object_id = 511, .cost = { 0, 0, 0, 100, 0, 100, 0 }, .train_time = 45.0f,
	  .hp = 120.0f, .range = 1.0f, .speed = 3.0f, .label = "Globo", .aire = 1 },
	{ .object_id = 72, .cost = { 0, 0, 0, 0, 0, 100, 100 }, .train_time = 50.0f,
	  .hp = 120.0f, .attack = 45.0f, .range = 5.0f, .speed = 6.5f, .label = "Sopwith Camel",
	  .aire = 1 },
	{ .object_id = 71, .cost = { 0, 0, 0, 0, 0, 100, 100 }, .train_time = 50.0f,
	  .hp = 130.0f, .attack = 50.0f, .range = 4.0f, .speed = 6.0f, .label = "Fokker Dr.I",
	  .aire = 1 },
	{ .object_id = 379, .cost = { 0, 0, 0, 0, 0, 200, 200 }, .train_time = 90.0f,
	  .hp = 220.0f, .attack = 220.0f, .range = 2.0f, .speed = 4.5f, .label = "Gotha",
	  .aire = 1 },
	{ .object_id = 77, .cost = { 0, 0, 0, 0, 0, 100, 100 }, .train_time = 50.0f,
	  .hp = 170.0f, .attack = 65.0f, .range = 5.0f, .speed = 7.5f, .label = "P-51",
	  .aire = 1 },
	{ .object_id = 79, .cost = { 0, 0, 0, 0, 0, 200, 200 }, .train_time = 90.0f,
	  .hp = 320.0f, .attack = 320.0f, .range = 2.0f, .speed = 5.5f, .label = "B-17",
	  .aire = 1 },
	{ .object_id = 8, .cost = { 0, 0, 0, 0, 0, 100, 100 }, .train_time = 50.0f,
	  .hp = 240.0f, .attack = 90.0f, .range = 6.0f, .speed = 9.0f, .label = "F-15",
	  .aire = 1 },
	{ .object_id = 9, .cost = { 0, 0, 0, 0, 0, 200, 200 }, .train_time = 90.0f,
	  .hp = 380.0f, .attack = 450.0f, .range = 2.0f, .speed = 7.0f, .label = "B-2",
	  .aire = 1 },
	/* bombarderos atomicos */
	{ .object_id = 70, .cost = { 0, 0, 0, 0, 0, 700, 700 }, .train_time = 150.0f,
	  .hp = 320.0f, .attack = 900.0f, .range = 2.0f, .speed = 5.5f, .label = "B-29",
	  .aire = 1 },
	{ .object_id = 217, .cost = { 0, 0, 0, 0, 0, 700, 700 }, .train_time = 150.0f,
	  .hp = 380.0f, .attack = 1100.0f, .range = 2.0f, .speed = 6.5f, .label = "B-52",
	  .aire = 1 },
	{ .object_id = 87, .cost = { 0, 0, 0, 0, 0, 700, 700 }, .train_time = 150.0f,
	  .hp = 420.0f, .attack = 1300.0f, .range = 2.0f, .speed = 7.0f, .label = "Titan",
	  .aire = 1 },
	{ .object_id = 305, .cost = { 0, 0, 0, 0, 0, 100, 100 }, .train_time = 65.0f,
	  .hp = 200.0f, .attack = 30.0f, .range = 4.5f, .speed = 5.0f, .label = "Helicoptero",
	  .aire = 1 },
	{ .object_id = 6, .cost = { 0, 0, 0, 0, 0, 200, 200 }, .train_time = 65.0f,
	  .hp = 260.0f, .attack = 42.0f, .range = 5.5f, .speed = 5.0f, .label = "Apache",
	  .aire = 1 },
	{ .object_id = 290, .cost = { 0, 0, 0, 0, 0, 100, 100 }, .train_time = 60.0f,
	  .hp = 315.0f, .attack = 40.0f, .range = 1.0f, .speed = 5.0f, .label = "Sea King",
	  .aire = 1 },
	{ .object_id = 51, .cost = { 0, 0, 0, 0, 0, 100, 100 }, .train_time = 60.0f,
	  .hp = 450.0f, .attack = 47.0f, .range = 2.0f, .speed = 5.0f, .label = "Sea King II",
	  .aire = 1 },
	/* de transporte, sin armas */
	{ .object_id = 376, .cost = { 0, 0, 0, 0, 0, 75, 75 }, .train_time = 65.0f,
	  .hp = 550.0f, .speed = 4.0f, .label = "Chinook", .aire = 1 },
	{ .object_id = 3, .cost = { 0, 0, 0, 0, 0, 75, 75 }, .train_time = 65.0f,
	  .hp = 660.0f, .speed = 5.0f, .label = "Pegasus", .aire = 1 },
	/* las del portaaviones */
	{ .object_id = 85, .cost = { 0, 0, 0, 0, 0, 60, 60 }, .train_time = 25.0f,
	  .hp = 170.0f, .attack = 60.0f, .range = 5.0f, .speed = 7.5f, .label = "Corsair",
	  .aire = 1 },
	{ .object_id = 80, .cost = { 0, 0, 0, 0, 0, 60, 60 }, .train_time = 25.0f,
	  .hp = 240.0f, .attack = 90.0f, .range = 6.0f, .speed = 9.0f, .label = "F-14",
	  .aire = 1 },
	{ .object_id = 680, .cost = { 0, 0, 0, 0, 0, 60, 60 }, .train_time = 25.0f,
	  .hp = 260.0f, .attack = 100.0f, .range = 6.0f, .speed = 9.0f, .label = "Avenger",
	  .aire = 1 },
	/* y las mismas con bombas: solo existen con datos */
	{ .object_id = EE_CORSAIR_B_ID, .cost = { 0, 0, 0, 0, 0, 66, 66 }, .train_time = 25.0f,
	  .hp = 170.0f, .attack = 120.0f, .range = 5.0f, .speed = 7.5f, .label = "Corsair-B",
	  .aire = 1 },
	{ .object_id = EE_F14_B_ID, .cost = { 0, 0, 0, 0, 0, 66, 66 }, .train_time = 25.0f,
	  .hp = 240.0f, .attack = 170.0f, .range = 5.0f, .speed = 9.0f, .label = "F-14B",
	  .aire = 1 },
	{ .object_id = EE_AVENGER_B_ID, .cost = { 0, 0, 0, 0, 0, 66, 66 }, .train_time = 25.0f,
	  .hp = 260.0f, .attack = 220.0f, .range = 5.0f, .speed = 9.0f, .label = "Avenger-B",
	  .aire = 1 },
	/* edificios */
	{ .object_id = 41, .cost = { 0 }, .train_time = 0.0f, .hp = 2000.0f, .attack = 8.0f,
	  .range = 5.0f, .speed = 0.0f, .building = 1, .label = "Capital",
	  .build_time = 0.0f, .trains = { 32 }, .n_trains = 1 },
	{ .object_id = 37, .cost = { 0, 0, 0, 100, 0, 0, 0 }, .train_time = 0.0f,
	  .hp = 500.0f, .attack = 0.0f, .range = 0.0f, .speed = 0.0f, .building = 1,
	  .label = "Casa", .build_time = 20.0f },
	{ .object_id = 34, .cost = { 0, 0, 0, 150, 0, 0, 0 }, .train_time = 0.0f,
	  .hp = 1200.0f, .attack = 0.0f, .range = 0.0f, .speed = 0.0f, .building = 1,
	  .label = "Cuartel", .build_time = 30.0f,
	  .trains = { 20, 24, 22, 296, 23 }, .n_trains = 5 },
	{ .object_id = EE_SK_TOWER_ID, .cost = { 0, 0, 0, 120, 80, 0, 0 }, .train_time = 0.0f,
	  .hp = 800.0f, .attack = 12.0f, .range = 7.0f, .speed = 0.0f, .building = 1,
	  .label = "Torre", .build_time = 25.0f },
	{ .object_id = 54, .cost = { 0, 0, 0, 150, 0, 0, 0 }, .train_time = 0.0f,
	  .hp = 1000.0f, .attack = 0.0f, .range = 0.0f, .speed = 0.0f, .building = 1,
	  .label = "Galeria de tiro", .build_time = 30.0f,
	  .trains = { 207, 10, 15 }, .n_trains = 3 },
	{ .object_id = 64, .cost = { 0, 0, 50, 180, 0, 0, 0 }, .train_time = 0.0f,
	  .hp = 1100.0f, .attack = 0.0f, .range = 0.0f, .speed = 0.0f, .building = 1,
	  .label = "Establo", .build_time = 35.0f, .trains = { 137 }, .n_trains = 1 },
	{ .object_id = 66, .cost = { 0, 0, 0, 250, 0, 0, 0 }, .train_time = 0.0f,
	  .hp = 1200.0f, .building = 1, .label = "Aeropuerto", .build_time = 40.0f,
	  .trains = { 72, 71, 379, 77, 79, 8 }, .n_trains = 6 },
	{ .object_id = EE_SK_AA_ID, .cost = { 0, 0, 0, 80, 0, 80, 0 }, .train_time = 0.0f,
	  .hp = 600.0f, .attack = 25.0f, .range = 7.0f, .building = 1,
	  .label = "Antiaereo", .build_time = 40.0f },
	{ .object_id = EE_SK_SETTLEMENT_ID, .cost = { 0, 0, 0, 100, 0, 0, 0 }, .hp = 2000.0f,
	  .building = 1, .label = "Asentamiento", .build_time = 45.0f },
	/* murallas y puertas, de menor a mayor nivel; el coste, el tiempo y las
	 * tecnologias que las mejoran salen del arbol, la vida es provisional */
	{ .object_id = 467, .cost = { 0, 0, 0, 0, 10, 0, 0 }, .hp = 800.0f,
	  .building = 1, .label = "Muralla", .build_time = 15.0f, .muro = EE_SK_MURALLA },
	{ .object_id = 473, .cost = { 0 }, .hp = 800.0f, .building = 1,
	  .label = "Puerta", .build_time = 10.0f, .muro = EE_SK_PUERTA },
	{ .object_id = 468, .cost = { 0, 0, 0, 0, 10, 0, 0 }, .hp = 800.0f,
	  .building = 1, .label = "Muralla", .build_time = 15.0f, .muro = EE_SK_MURALLA, .mejora = 1 },
	{ .object_id = 454, .cost = { 0 }, .hp = 800.0f, .building = 1,
	  .label = "Puerta", .build_time = 10.0f, .muro = EE_SK_PUERTA, .mejora = 1 },
	{ .object_id = 469, .cost = { 0, 0, 0, 0, 10, 0, 0 }, .hp = 800.0f,
	  .building = 1, .label = "Muralla", .build_time = 15.0f, .muro = EE_SK_MURALLA, .mejora = 1 },
	{ .object_id = 444, .cost = { 0 }, .hp = 800.0f, .building = 1,
	  .label = "Puerta", .build_time = 10.0f, .muro = EE_SK_PUERTA, .mejora = 1 },
	{ .object_id = 470, .cost = { 0, 0, 0, 0, 10, 0, 0 }, .hp = 800.0f,
	  .building = 1, .label = "Muralla", .build_time = 15.0f, .muro = EE_SK_MURALLA, .mejora = 1 },
	{ .object_id = 443, .cost = { 0 }, .hp = 800.0f, .building = 1,
	  .label = "Puerta", .build_time = 10.0f, .muro = EE_SK_PUERTA, .mejora = 1 },
	{ .object_id = 471, .cost = { 0, 0, 0, 0, 10, 0, 0 }, .hp = 800.0f,
	  .building = 1, .label = "Muralla", .build_time = 15.0f, .muro = EE_SK_MURALLA, .mejora = 1 },
	{ .object_id = 442, .cost = { 0 }, .hp = 800.0f, .building = 1,
	  .label = "Puerta", .build_time = 10.0f, .muro = EE_SK_PUERTA, .mejora = 1 },
	{ .object_id = 472, .cost = { 0, 0, 0, 0, 10, 0, 0 }, .hp = 800.0f,
	  .building = 1, .label = "Muralla", .build_time = 15.0f, .muro = EE_SK_MURALLA, .mejora = 1 },
	{ .object_id = 294, .cost = { 0 }, .hp = 800.0f, .building = 1,
	  .label = "Puerta", .build_time = 10.0f, .muro = EE_SK_PUERTA, .mejora = 1 },
	{ .object_id = 766, .cost = { 0, 0, 0, 0, 10, 0, 0 }, .hp = 800.0f,
	  .building = 1, .label = "Muralla", .build_time = 15.0f, .muro = EE_SK_MURALLA, .mejora = 1 },
	{ .object_id = 767, .cost = { 0 }, .hp = 800.0f, .building = 1,
	  .label = "Puerta", .build_time = 10.0f, .muro = EE_SK_PUERTA, .mejora = 1 },
	/* niveles de la torre y del antiaereo: los sustituye la misma mejora que a la
	 * muralla, y ee_sk_current dice cual toca */
	{ .object_id = 461, .cost = { 0, 0, 0, 0, 175, 0, 0 }, .hp = 800.0f, .attack = 12.0f,
	  .range = 7.0f, .building = 1, .label = "Torre", .build_time = 25.0f, .mejora = 1 },
	{ .object_id = 462, .cost = { 0, 0, 0, 0, 175, 0, 0 }, .hp = 800.0f, .attack = 12.0f,
	  .range = 7.0f, .building = 1, .label = "Torre", .build_time = 25.0f, .mejora = 1 },
	{ .object_id = 463, .cost = { 0, 0, 0, 0, 175, 0, 0 }, .hp = 800.0f, .attack = 12.0f,
	  .range = 7.0f, .building = 1, .label = "Torre", .build_time = 25.0f, .mejora = 1 },
	{ .object_id = 464, .cost = { 0, 0, 0, 0, 175, 0, 0 }, .hp = 800.0f, .attack = 12.0f,
	  .range = 7.0f, .building = 1, .label = "Torre", .build_time = 25.0f, .mejora = 1 },
	{ .object_id = 465, .cost = { 0, 0, 0, 0, 175, 0, 0 }, .hp = 800.0f, .attack = 12.0f,
	  .range = 7.0f, .building = 1, .label = "Torre", .build_time = 25.0f, .mejora = 1 },
	{ .object_id = 466, .cost = { 0, 0, 0, 0, 175, 0, 0 }, .hp = 800.0f, .attack = 12.0f,
	  .range = 7.0f, .building = 1, .label = "Torre", .build_time = 25.0f, .mejora = 1 },
	{ .object_id = 765, .cost = { 0, 0, 0, 0, 175, 0, 0 }, .hp = 800.0f, .attack = 12.0f,
	  .range = 7.0f, .building = 1, .label = "Torre", .build_time = 25.0f, .mejora = 1 },
	{ .object_id = 147, .cost = { 0, 0, 0, 80, 0, 80, 0 }, .hp = 600.0f, .attack = 25.0f,
	  .range = 7.0f, .building = 1, .label = "Torre de misiles", .build_time = 40.0f,
	  .mejora = 1 },
	{ .object_id = 768, .cost = { 0, 0, 0, 80, 0, 80, 0 }, .hp = 600.0f, .attack = 25.0f,
	  .range = 7.0f, .building = 1, .label = "Torre de misiles", .build_time = 40.0f,
	  .mejora = 1 },
	/* produccion de tierra desde la Edad de Cobre; sus unidades salen del arbol */
	{ .object_id = 63, .cost = { 0, 0, 0, 275, 0, 0, 0 }, .hp = 1200.0f, .building = 1,
	  .label = "Taller de asedio", .build_time = 55.0f },
	{ .object_id = 68, .cost = { 0, 0, 0, 375, 0, 0, 0 }, .hp = 1200.0f, .building = 1,
	  .label = "Fabrica de tanques", .build_time = 70.0f },
	{ .object_id = 69, .cost = { 0, 0, 0, 475, 0, 0, 0 }, .hp = 1200.0f, .building = 1,
	  .label = "Fabrica cibernetica", .build_time = 70.0f },
	{ .object_id = 586, .cost = { 0, 0, 0, 475, 0, 0, 0 }, .hp = 1200.0f, .building = 1,
	  .label = "Laboratorio cibernetico", .build_time = 70.0f },
	{ .object_id = EE_SK_HOSPITAL_ID, .cost = { 0, 0, 0, 250, 100, 0, 0 }, .hp = 1000.0f,
	  .building = 1, .label = "Hospital", .build_time = 110.0f },
	{ .object_id = 60, .cost = { 0, 0, 0, 175, 50, 0, 0 }, .hp = 1000.0f, .building = 1,
	  .label = "Universidad", .build_time = 55.0f },
	{ .object_id = EE_SK_FARM_ID, .cost = { 0, 0, 0, 50, 0, 0, 0 }, .hp = 100.0f,
	  .building = 1, .label = "Granja", .build_time = 30.0f },
	{ .object_id = EE_SK_GRANARY_ID, .cost = { 0, 0, 0, 125, 0, 0, 0 }, .hp = 2000.0f,
	  .building = 1, .label = "Granero", .build_time = 30.0f },
	/* en la orilla; sus barcos salen del arbol */
	{ .object_id = EE_SK_DOCK_ID, .cost = { 0, 0, 0, 175, 0, 0, 0 }, .hp = 2000.0f,
	  .building = 1, .label = "Puerto", .build_time = 45.0f,
	  .trains = { EE_SK_MERCHANT_ID }, .n_trains = 1 },
	{ .object_id = EE_SK_SHIPYARD_ID, .cost = { 0, 0, 0, 225, 0, 0, 0 }, .hp = 2000.0f,
	  .building = 1, .label = "Astillero", .build_time = 45.0f },
	/* en el borde del espacio (The Art of Conquest); las naves salen del arbol */
	{ .object_id = EE_SK_SPACE_DOCK_ID, .cost = { 0, 0, 0, 500, 0, 0, 0 }, .hp = 6000.0f,
	  .building = 1, .label = "Muelle espacial", .build_time = 50.0f, .espacio = 1 },
	{ .object_id = EE_SK_SPACE_TURRET_ID, .cost = { 0, 0, 0, 0, 0, 100, 200 }, .hp = 8500.0f,
	  .attack = 425.0f, .range = 9.0f, .building = 1, .label = "Torreta espacial",
	  .build_time = 75.0f, .espacio = 1 },
	{ .object_id = EE_SK_SPACE_FIGHTER_ID, .cost = { 0, 0, 0, 0, 0, 175, 175 },
	  .train_time = 25.0f, .hp = 1400.0f, .attack = 175.0f, .range = 5.0f, .speed = 9.0f,
	  .label = "Caza espacial", .aire = 1, .espacio = 1 },
	/* guardan unidades */
	{ .object_id = EE_SK_FORTRESS_ID, .cost = { 0, 0, 0, 350, 0, 0, 0 }, .hp = 2000.0f,
	  .building = 1, .label = "Fortaleza", .build_time = 45.0f, .espacio = 1 },
	{ .object_id = EE_SK_TELEPORTER_ID, .cost = { 0, 0, 0, 1000, 500, 250, 125 }, .hp = 2000.0f,
	  .building = 1, .label = "Teletransportador", .build_time = 55.0f, .espacio = 1 },
	{ .object_id = EE_SK_WOOD_TOWER_ID, .cost = { 0, 0, 0, 175, 0, 0, 0 }, .hp = 1000.0f,
	  .attack = 12.0f, .range = 7.0f, .building = 1, .label = "Torre de empalizada",
	  .build_time = 150.0f, .espacio = 1 },
	{ .object_id = EE_SK_ROBOT_FARM_ID, .cost = { 0, 0, 0, 50, 0, 0, 0 }, .hp = 100.0f,
	  .building = 1, .label = "Granja robotica", .build_time = 30.0f, .mejora = 1, .espacio = 1 },
	/* el barco del comercio no esta en los datos: el coste y el tiempo son propios, y la vida
	 * es la del transporte del equipo (ee_sk_stats_team) */
	{ .object_id = EE_SK_MERCHANT_ID, .cost = { 0, 0, 0, 150, 0, 0, 0 }, .train_time = 45.0f,
	  .hp = 120.0f, .speed = 4.2f, .label = "Mercante", .mar = 1 },
	/* empalizada y bambu (The Art of Conquest): no son un nivel de la muralla; la de bambu, solo
	 * la que trae el escenario */
	{ .object_id = 736, .cost = { 0, 0, 0, 10, 0, 0, 0 }, .hp = 800.0f,
	  .building = 1, .label = "Empalizada", .build_time = 15.0f, .muro = EE_SK_MURALLA, .mejora = 2 },
	{ .object_id = 785, .cost = { 0 }, .hp = 800.0f, .building = 1,
	  .label = "Puerta", .build_time = 10.0f, .muro = EE_SK_PUERTA, .mejora = 2 },
	{ .object_id = 803, .cost = { 0, 0, 0, 8, 0, 0, 0 }, .hp = 800.0f,
	  .building = 1, .label = "Muralla", .build_time = 12.0f, .muro = EE_SK_MURALLA, .mejora = 2 },
	{ .object_id = 804, .cost = { 0 }, .hp = 800.0f, .building = 1,
	  .label = "Puerta", .build_time = 10.0f, .muro = EE_SK_PUERTA, .mejora = 2 }
};

/* Lado de las casillas de la rejilla de entidades, en celdas. */
#define EE_SK_CASILLA 4.0f
/* sin murallas; murallas; dan moral de ciudad; dan moral a los de alrededor */
enum { LISTA_EDIFICIOS, LISTA_MUROS, LISTA_CENTROS, LISTA_AURAS, LISTAS };

typedef struct ee_sk_indice {
	int activo;
	int columnas, filas;
	int *cabeza[EE_SK_TEAMS];                /* primera entidad de cada casilla, o -1 */
	int *siguiente, *anterior, *casilla;     /* por entidad */
	int *lista[LISTAS];
	size_t n_lista[LISTAS];
	int *cerca;                              /* resultado de los_de_alrededor */
	size_t caben;
	float mayor_medio;                       /* media diagonal del edificio mas grande */
} ee_sk_indice;

static size_t cuantos(const ee_sk_match *m, int lista);
static size_t cual(const ee_sk_match *m, int lista, size_t k);
static void libera_indice(ee_sk_indice *x);

#define EE_SK_REGLAS (sizeof reglas / sizeof reglas[0])

/* Por debajo de que hueco se apartan las vecinas, en celdas, cuanto de una vez y cuantas se
 * miran. Provisionales. */
#define EE_SK_SEPARA 0.5f
#define EE_SK_EMPUJON 0.05f
/* Los barcos se apartan segun lo que miden: el hueco entre dos es la media de sus esloras por
 * EE_SK_HUECO_MAR, y en formacion, la mayor por EE_SK_FORMACION_MAR. El que esta parado se
 * mueve despacio y el que anda rodea al que tiene delante. Provisionales. */
#define EE_SK_FORMACION_MAR 1.3f
#define EE_SK_FORMACION_MAR_MIN 1.8f
#define EE_SK_HUECO_MAR 1.15f
#define EE_SK_EMPUJON_MAR 0.08f
#define EE_SK_RODEO_MAR 0.2f
/* Cuanto mas lejos que un ciudadano se pone un pesquero de lo que pesca: a 1,2 celdas, que
 * entre seis deja 1,2 de uno a otro. */
#define EE_SK_PESCA_LEJOS 1.75f
#define EE_SK_VECINAS 48
/* Segundos entre dos medidas para la grafica del final, mientras quepan. */
#define EE_SK_HISTORIA_CADA 5.0f

/* Cada cuantos pasos mira alrededor quien avanza atacando, y los segundos que pasa sin
 * perseguir a nadie despues de que se le escape uno. Provisionales. */
#define EE_SK_CADA_BUSCA 5
#define EE_SK_DESCANSO 3.0f

#define EE_SK_GOLPE_MINIMO 1.0f /* lo que pasa siempre de cada golpe; provisional */
/* A que distancia de su centro se abre una puerta, en celdas de la rejilla, y cuanto
 * se abre por segundo. Provisionales. */
#define EE_SK_PUERTA_CERCA 2.5f
#define EE_SK_PUERTA_RITMO 2.0f
/* Hasta donde se aparta la capital inicial de lo que ya hay en el mapa, en celdas del marco
 * del juego. */
#define EE_SK_RADIO_CAPITAL 24

/* Reservas iniciales provisionales; dbstartingresources.dat sigue sin leer. */
static const float reservas_iniciales[7] = { 0, 0, 300.0f, 300.0f, 150.0f, 150.0f, 0.0f };

/* Edificios cuyas unidades de tierra se sacan del arbol, en el orden de la lista. */
const uint32_t cuarteles[EE_SK_CUARTELES] = { EE_SK_BARRACKS_ID, 54, 64, 63, 68, 69, 586 };

/* Nombres cortos. Lo que no este aqui lleva el de los datos, sin su prefijo. */
static const struct {
	uint32_t id;
	const char *nombre;
} nombres[] = {
	{ 170, "Lanzapiedras" }, { 262, "Sanson" }, { 21, "Macero" }, { 25, "Falange" },
	{ 677, "Vikingo" }, { 678, "Barbaro" }, { 26, "Piquero" }, { 28, "Arcabucero" },
	{ 29, "Mosquetero" }, { 368, "Alabardero" }, { 676, "Canon de mano" },
	{ 673, "Tirador" }, { 512, "Guardia de elite" }, { 30, "Granadero" },
	{ 679, "Partisano" }, { 152, "Mortero" }, { 657, "Lanzagranadas" },
	{ 121, "Ametralladora" }, { 204, "Infante" }, { 674, "Francotirador" },
	{ 31, "Marine" }, { 149, "Lanzallamas" }, { 92, "Bazuca" }, { 219, "Mortero pesado" },
	{ 19, "Stinger" }, { 150, "Centinela" }, { 151, "Guardian" }, { 788, "Vigilante" },
	{ 277, "Elefante arquero" }, { 12, "Carro de arqueros" }, { 96, "Pilum" },
	{ 16, "Ballesta" }, { 17, "Arco largo" }, { 11, "Arquero a caballo" },
	{ 136, "Jinete" }, { 13, "Elefante de guerra" }, { 138, "Catafracto" },
	{ 513, "Caballeria persa" }, { 139, "Caballero" }, { 236, "Coracero real" },
	{ 311, "Carabinero" }, { 312, "Coracero imperial" }, { 2, "Dragon" },
	{ 104, "Catapulta" }, { 14, "Lanzarrocas" }, { 102, "Ariete" }, { 105, "Trabuquete" },
	{ 287, "Ariete pesado" }, { 144, "Balista" }, { 141, "Basilisco" }, { 106, "Culebrina" },
	{ 187, "Bombarda" }, { 142, "Canon de bronce" }, { 107, "Serpentina" },
	{ 91, "Canon anticarro" }, { 143, "Artilleria" }, { 602, "Obus" },
	{ 18, "Anticarro de 120" }, { 603, "Paladin" }, { 248, "Thor" }, { 101, "Coloso" },
	{ 174, "Hercules" }, { 388, "A7V" }, { 153, "Mark V" }, { 146, "Tanque antiaereo" },
	{ 154, "Panzer" }, { 385, "Sherman" }, { 155, "M1" }, { 392, "Leopard" },
	{ 157, "Gladiator" }, { 626, "Skywatcher" }, { 663, "Centurion" },
	{ 741, "Antimisiles" }, { 738, "Escorpion" },
	{ 161, "Minotauro" }, { 269, "Hiperion" }, { 265, "Pandora" }, { 168, "Ares" },
	{ 276, "Zeus" }, { 600, "Ares II" }, { 538, "Pandora II" }, { 534, "Minotauro II" },
	{ 537, "Hiperion II" }, { 259, "Furia" }, { 267, "Tempestad" }, { 230, "Apolo" },
	{ 665, "Medico" }, { 407, "Medico" }, { 668, "Medico" },
	/* barcos del puerto */
	{ 108, "Canoa de pesca" }, { 109, "Barca de pesca" }, { 365, "Pesquero a vapor" },
	{ 211, "Pesquero" }, { 332, "Pesquero digital" },
	{ 313, "Transporte" }, { 110, "Transporte de cobre" }, { 111, "Transporte de bronce" },
	{ 112, "Transporte imperial" }, { 113, "Transporte atomico" }, { 114, "Transporte Gargantua" },
	{ 242, "Balsa de guerra" }, { 253, "Fragata de cobre" }, { 252, "Fragata de bronce" },
	{ 324, "Fragata bizantina" }, { 255, "Fragata medieval" }, { 205, "Fragata renacentista" },
	{ 249, "Fragata imperial" }, { 258, "Fragata real" },
	{ 97, "Galera de cobre" }, { 198, "Galera de bronce" }, { 241, "Galera bizantina" },
	{ 185, "Galera medieval" }, { 116, "Galeon" }, { 57, "Galeon imperial" },
	{ 309, "Galeon real" },
	{ 115, "Galera pesada" }, { 257, "Pentecontera" }, { 123, "Septirreme" },
	{ 254, "Decerreme" }, { 122, "Navio de linea" }, { 117, "Acorazado imperial" },
	{ 118, "Acorazado real" }, { 399, "Dreadnought" },
	{ 44, "Canonero" }, { 163, "Crucero" }, { 381, "Crucero Sagitario" },
	/* y del astillero */
	{ 250, "Submarino" }, { 131, "Submarino Nautilus" }, { 132, "Submarino Hammerhead" },
	{ 133, "Submarino Trident" }, { 134, "Submarino Triton" },
	{ EE_SK_CARRIER_ID, "Portaaviones" }, { EE_SK_CARRIER_2_ID, "Portaaviones Nexus" },
	/* del muelle espacial y su portaaviones */
	{ 730, "Nave capital" }, { EE_SK_SPACE_CARRIER_ID, "Portaaviones espacial" },
	{ EE_SK_SPACE_TRANSPORT_ID, "Transporte espacial" }, { 757, "Corbeta espacial" },
	{ EE_SK_SPACE_FIGHTER_ID, "Caza espacial" },
	/* heroes: estrategas y guerreros */
	{ 159, "Sargon" }, { 173, "Alejandro Magno" }, { 167, "Carlomagno" },
	{ 177, "Guillermo" }, { 186, "Isabel de Castilla" }, { 192, "Isabel I" },
	{ 197, "Bismarck" }, { 201, "DeVerran" }, { 203, "Rommel" }, { 684, "Bresden" },
	{ 218, "Septimus" }, { 232, "Molly Ryan" }, { 817, "Khan Sun Do" },
	{ 160, "Gilgamesh" }, { 165, "Anibal" }, { 171, "Julio Cesar" },
	{ 179, "Ricardo" }, { 183, "Enrique V" }, { 191, "Cromwell" }, { 195, "Napoleon" },
	{ 682, "Richthofen" }, { 685, "Shackelford" }, { 683, "St. Albans" },
	{ 233, "Molotov" }, { 220, "Molotov cibernetico" }, { 818, "Hu Kwan Do" }
};

/* Lo que se saca del arbol al empezar la partida. */
typedef struct {
	uint32_t tech;   /* mejora investigada */
	uint32_t retira; /* fila que deja de ofrecerse, o 0 */
	uint32_t de, a;  /* los objetos que hay pasan de un tipo a otro */
} cambio_tech;

/* Lo que suma lo investigado a los datos de un objeto. */
typedef struct {
	float vida;      /* parte de la suya */
	float ataque;    /* por golpe */
	float velocidad; /* en la unidad de los datos */
	float vista;     /* en celdas del juego */
	uint32_t area;   /* fila de dbareaeffect.dat que sustituye a la suya, o 0 */
	/* parte del tiempo por unidad recolectada, por EE_ATTRIBUTE_GATHER_* */
	float recolecta[EE_ATTRIBUTE_GATHER_FARM - EE_ATTRIBUTE_GATHER_WOOD + 1];
	/* solo con religion: en celdas del juego, en poder por segundo y EE_SK_CONVIERTE_* */
	float alcance, recarga;
	uint32_t convierte;
} bono_objeto;
#define EE_SK_CONVIERTE_RELIGIOSOS 1u
#define EE_SK_CONVIERTE_EDIFICIOS 2u

typedef struct ee_sk_tablas {
	ee_sk_rule *reglas;
	size_t n_reglas;
	size_t n_fijas; /* las primeras; detras van las de reglas_de_poderes */
	int *regla, *nodo; /* por ID de objeto, o -1 */
	uint32_t *familia; /* por ID de objeto: el primero de su cadena de mejoras */
	size_t n_objetos;
	cambio_tech *cambios;
	size_t n_cambios, n_cambios_fijos; /* detras de los fijos, los de los cruzados */
	/* lo que ha ganado cada equipo con lo que ha investigado */
	bono_objeto *bono[EE_SK_TEAMS]; /* por ID de objeto */
} ee_sk_tablas;

#define INVESTIGADA 1u
#define RETIRADA 2u

static const ee_sk_rule *tabla_reglas(const ee_sk_match *m, size_t *n)
{
	if (m && m->tablas) {
		*n = m->tablas->n_reglas;
		return m->tablas->reglas;
	}
	*n = EE_SK_REGLAS;
	return reglas;
}

const ee_sk_rule *ee_sk_rule_of(const ee_sk_match *m, uint32_t object_id)
{
	size_t i;

	if (m && m->tablas)
		return object_id < m->tablas->n_objetos && m->tablas->regla[object_id] >= 0 ?
			&m->tablas->reglas[m->tablas->regla[object_id]] : NULL;
	for (i = 0; i < EE_SK_REGLAS; i++)
		if (reglas[i].object_id == object_id)
			return &reglas[i];
	return NULL;
}

size_t ee_sk_roster(const ee_sk_match *m, uint32_t *ids, size_t max)
{
	size_t i, n = 0, total;
	const ee_sk_rule *r = tabla_reglas(m, &total);

	for (i = 0; i < total && n < max; i++)
		if (!r[i].building && !r[i].aire && !r[i].mar)
			ids[n++] = r[i].object_id;
	return n;
}

size_t ee_sk_roster_air(const ee_sk_match *m, uint32_t *ids, size_t max)
{
	size_t i, n = 0, total;
	const ee_sk_rule *r = tabla_reglas(m, &total);

	for (i = 0; i < total && n < max; i++)
		if (r[i].aire)
			ids[n++] = r[i].object_id;
	return n;
}

size_t ee_sk_roster_sea(const ee_sk_match *m, uint32_t *ids, size_t max)
{
	size_t i, n = 0, total;
	const ee_sk_rule *r = tabla_reglas(m, &total);

	for (i = 0; i < total && n < max; i++)
		if (r[i].mar)
			ids[n++] = r[i].object_id;
	return n;
}

static const ee_tech_node *nodo_tech(const ee_sk_match *m, uint32_t object_id);

size_t ee_sk_roster_buildings(const ee_sk_match *m, uint32_t *ids, size_t max)
{
	size_t i, n = 0, total;
	const ee_sk_rule *r = tabla_reglas(m, &total);

	/* solo los que se pueden levantar: la capital no se construye */
	for (i = 0; i < total && n < max; i++)
		if (r[i].building && r[i].build_time > 0.0f && (!r[i].mejora ||
			(r[i].object_id == EE_SK_WOOD_WALL_ID && m && m->economy && nodo_tech(m, EE_SK_WOOD_WALL_ID))))
			ids[n++] = r[i].object_id;
	return n;
}

/* Fila del arbol tecnologico del objeto, o NULL si no hay arbol o el objeto no
 * esta en el. */
static const ee_tech_node *nodo_tech(const ee_sk_match *m, uint32_t object_id)
{
	if (!m || !m->techtree)
		return NULL;
	if (!m->tablas)
		return ee_techtree_for_object(m->techtree, object_id);
	return object_id < m->tablas->n_objetos && m->tablas->nodo[object_id] >= 0 ?
		&m->techtree->nodes[m->tablas->nodo[object_id]] : NULL;
}

/* Cuantos requisitos seguidos se siguen, por si alguna fila se pidiera a si misma. La cadena mas
 * larga es la de los heroes, que tienen una mejora por epoca. */
#define REQUISITOS 24

/* 1 si la fila se puede llegar a usar en una partida normal: no es de las que solo
 * valen en los escenarios, no pide un poder de civilizacion (The Art of Conquest) y
 * alguien construye o investiga lo que pide. */
static int fila_util(const ee_techtree_db *db, const ee_tech_node *n, int profundidad)
{
	if (!n || (n->flags & 0x100u) || n->requires_power || !n->n_builders || profundidad <= 0)
		return 0;
	return !n->requires_tech ||
		fila_util(db, ee_techtree_get(db, n->requires_tech), profundidad - 1);
}

/* Nombre corto de una unidad: el nuestro o el de los datos sin "Inf10 - ". */
static const char *nombre_corto(const ee_sk_match *m, uint32_t object_id)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, object_id) : NULL;
	const char *guion;
	size_t i;

	for (i = 0; i < sizeof nombres / sizeof nombres[0]; i++)
		if (nombres[i].id == object_id)
			return nombres[i].nombre;
	if (!o || !o->name[0])
		return "Unidad";
	guion = strstr(o->name, " - ");
	return guion ? guion + 3 : o->name;
}

static void libera_tablas(ee_sk_tablas *t)
{
	int k;

	if (!t)
		return;
	free(t->reglas);
	free(t->regla);
	free(t->nodo);
	free(t->familia);
	free(t->cambios);
	for (k = 0; k < EE_SK_TEAMS; k++)
		free(t->bono[k]);
	free(t);
}

static void anade_regla(ee_sk_tablas *t, const ee_sk_rule *regla)
{
	t->regla[regla->object_id] = (int)t->n_reglas;
	t->reglas[t->n_reglas++] = *regla;
}

/* 1 si es un barco que se sabe usar: pesqueros, transportes, los de guerra, submarinos y
 * portaaviones. Los nucleares, solo si se sabe que misil lanzan (ee_sk_set_stealth). */
static int barco_util(const ee_sk_match *m, const ee_economy_object *o)
{
	return o && !o->air && o->population > 0 && (o->family == 9 || o->family == 21 ||
		o->family == 47 || o->family == 50 || o->family == EE_FAMILIA_NAVE ||
		o->family == EE_FAMILIA_CORBETA || (o->family == EE_FAMILIA_SUBMARINO &&
		(m->sigilo.n || (o->id != 133 && o->id != 134))));
}

/* 1 si es una unidad de tierra que sirve de algo en la partida: que ataque, que cure o, si
 * hay religion, que tenga habilidades. Quedan fuera las torres de asalto. */
static int unidad_util(const ee_sk_match *m, uint32_t object_id)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, object_id) : NULL;

	return o && !o->air && o->population > 0 && (o->attack > 0.0f || o->heal_rate > 0.0f ||
		con_poder(m, object_id));
}

/* El templo, solo si hay religion: entonces entrena a los dos y nadie mas. */
static const ee_sk_rule regla_templo = { .object_id = EE_TEMPLO_ID,
	.cost = { 0, 0, 0, 225, 50, 0, 0 }, .hp = 1000.0f, .building = 1, .label = "Templo",
	.build_time = 100.0f };

/* Las unidades que da el edificio `quien`, en el orden del arbol, que es el de sus
 * epocas; con `mar`, sus barcos. */
static void anade_unidades(ee_sk_match *m, uint32_t quien, int mar)
{
	ee_sk_tablas *t = m->tablas;
	const ee_techtree_db *db = m->techtree;
	size_t i, k;

	for (i = 0; i < db->n_nodes; i++) {
		const ee_tech_node *n = &db->nodes[i];
		ee_sk_rule regla;

		if (n->tech_type != EE_TECH_TYPE_OBJECT || n->object_id >= t->n_objetos ||
			t->regla[n->object_id] >= 0 || !ee_tech_node_can_be_offered(n, quien) ||
			!fila_util(db, n, REQUISITOS) || !(mar ?
			barco_util(m, ee_economy_get(m->economy, n->object_id)) : unidad_util(m, n->object_id)))
			continue;
		memset(&regla, 0, sizeof regla);
		regla.object_id = n->object_id;
		regla.label = nombre_corto(m, n->object_id);
		for (k = 0; k < EE_SK_REGLAS; k++)
			if (reglas[k].object_id == n->object_id)
				regla = reglas[k];
		regla.mar = mar;
		anade_regla(t, &regla);
	}
}

/* Los heroes de la capital: los que curan son estrategas y los que dan moral, guerreros. */
#define FAMILIA_HEROE 8u
static void anade_heroes(ee_sk_match *m)
{
	ee_sk_tablas *t = m->tablas;
	const ee_techtree_db *db = m->techtree;
	size_t i;

	for (i = 0; i < db->n_nodes; i++) {
		const ee_tech_node *n = &db->nodes[i];
		const ee_economy_object *o = n->object_id < t->n_objetos ?
			ee_economy_get(m->economy, n->object_id) : NULL;
		ee_sk_rule regla;

		if (n->tech_type != EE_TECH_TYPE_OBJECT || !o || o->family != FAMILIA_HEROE ||
			t->regla[n->object_id] >= 0 || !ee_tech_node_can_be_offered(n, EE_SK_CAPITAL_ID) ||
			!fila_util(db, n, REQUISITOS) || !(o->heal_rate > 0.0f || o->aura_morale > 0))
			continue;
		memset(&regla, 0, sizeof regla);
		regla.object_id = n->object_id;
		regla.label = nombre_corto(m, n->object_id);
		regla.heroe = o->aura_morale > 0 ? EE_SK_GUERRERO : EE_SK_ESTRATEGA;
		anade_regla(t, &regla);
	}
}

static void anade_maravillas(ee_sk_match *m)
{
	ee_sk_tablas *t = m->tablas;
	size_t i, n;
	const ee_sk_rule *r = reglas_maravillas(&n);

	for (i = 0; i < n; i++)
		if (r[i].object_id < t->n_objetos && t->regla[r[i].object_id] < 0 &&
			fila_util(m->techtree, nodo_tech(m, r[i].object_id), REQUISITOS) &&
			ee_economy_get(m->economy, r[i].object_id))
			anade_regla(t, &r[i]);
}

/* Mejoras que sustituyen un objeto por otro. El arbol lo dice con dos efectos del
 * evento de la mejora: uno retira la fila del objeto viejo y otro convierte los que
 * hay. Solo cuentan si el nuevo se sabe usar. */
static void anade_cambios_de(ee_sk_match *m, const ee_tech_node *n)
{
	ee_sk_tablas *t = m->tablas;
	const ee_techtree_db *db = m->techtree;
	uint32_t j, k;

	for (k = 0; k < n->n_effects; k++) {
		const ee_tech_effect *e = &n->effects[k];
		cambio_tech *c = &t->cambios[t->n_cambios];

		if (e->type != EE_EFFECT_CONVERT || !e->object ||
			!ee_sk_rule_of(m, e->target))
			continue;
		c->tech = n->tech_id;
		c->de = e->object;
		c->a = e->target;
		c->retira = 0;
		for (j = 0; j < n->n_effects; j++) {
			const ee_tech_node *vieja = n->effects[j].type == EE_EFFECT_RETIRE ?
				ee_techtree_get(db, n->effects[j].tech) : NULL;

			if (vieja && vieja->object_id == e->object)
				c->retira = vieja->tech_id;
		}
		/* la mejora no retira la granja, pero no tiene sentido seguir levantandolas */
		if (c->a == EE_SK_ROBOT_FARM_ID && nodo_tech(m, c->de))
			c->retira = nodo_tech(m, c->de)->tech_id;
		t->n_cambios++;
		/* las versiones B van con las suyas */
		if (nodo_tech(m, ee_avion_b_de(c->de)) && ee_sk_rule_of(m, ee_avion_b_de(c->a))) {
			cambio_tech *b = &t->cambios[t->n_cambios++];

			b->tech = c->tech;
			b->de = ee_avion_b_de(c->de);
			b->a = ee_avion_b_de(c->a);
			b->retira = c->retira ? nodo_tech(m, b->de)->tech_id : 0;
		}
	}
}

static void anade_cambios(ee_sk_match *m)
{
	ee_sk_tablas *t = m->tablas;
	const ee_techtree_db *db = m->techtree;
	size_t i;

	t->cambios = (cambio_tech *)ee_calloc(2 * db->n_effects + 1, sizeof *t->cambios);
	for (i = 0; i < db->n_nodes; i++)
		if (db->nodes[i].n_effects && ee_tech_node_is_research(&db->nodes[i]) &&
			fila_util(db, &db->nodes[i], REQUISITOS))
			anade_cambios_de(m, &db->nodes[i]);
	t->n_cambios_fijos = t->n_cambios;
}

/* La familia de cada objeto: remontando las mejoras que sustituyen uno por otro. */
static void anade_familias(ee_sk_tablas *t)
{
	size_t i, k, pasos;

	free(t->familia);
	t->familia = (uint32_t *)ee_calloc(t->n_objetos, sizeof *t->familia);
	for (i = 0; i < t->n_objetos; i++) {
		uint32_t id = (uint32_t)i;

		for (pasos = 0; pasos < t->n_cambios; pasos++) {
			for (k = 0; k < t->n_cambios && t->cambios[k].a != id; k++)
				;
			if (k == t->n_cambios)
				break;
			id = t->cambios[k].de;
		}
		t->familia[i] = id;
	}
}

/* Reglas de la partida segun el arbol: los edificios, los ciudadanos y lo que vuela
 * de la tabla de arriba y, de los cuarteles, todo lo que diga el arbol. */
static void prepara_tablas(ee_sk_match *m)
{
	const ee_techtree_db *db = m->techtree;
	ee_sk_tablas *t = m->tablas = (ee_sk_tablas *)ee_calloc(1, sizeof *t);
	size_t i, k;

	t->n_objetos = 1;
	for (i = 0; i < db->n_nodes; i++)
		if (db->nodes[i].object_id < 65536u && db->nodes[i].object_id >= t->n_objetos)
			t->n_objetos = (size_t)db->nodes[i].object_id + 1;
	for (i = 0; i < EE_SK_REGLAS; i++)
		if (reglas[i].object_id >= t->n_objetos)
			t->n_objetos = (size_t)reglas[i].object_id + 1;
	t->reglas = (ee_sk_rule *)ee_calloc(EE_SK_REGLAS + t->n_objetos, sizeof *t->reglas);
	t->regla = (int *)ee_calloc(t->n_objetos, sizeof *t->regla);
	t->nodo = (int *)ee_calloc(t->n_objetos, sizeof *t->nodo);
	for (k = 0; k < EE_SK_TEAMS; k++)
		t->bono[k] = (bono_objeto *)ee_calloc(t->n_objetos, sizeof **t->bono);
	for (i = 0; i < t->n_objetos; i++)
		t->regla[i] = t->nodo[i] = -1;
	for (i = 0; i < db->n_nodes; i++) {
		uint32_t id = db->nodes[i].object_id;

		if (id != 0 && id < t->n_objetos && t->nodo[id] < 0)
			t->nodo[id] = (int)i;
	}
	for (i = 0; i < EE_SK_REGLAS; i++) {
		/* sin sus datos no se sabe que hace una unidad: vale la de la tabla */
		int suelta = reglas[i].building || reglas[i].aire || !m->economy ||
			reglas[i].object_id == EE_SK_CITIZEN_ID;

		if (ee_avion_b_normal(reglas[i].object_id) && !nodo_tech(m, reglas[i].object_id))
			continue; /* sin su fila no los haria nadie */
		if (suelta && (!reglas[i].espacio || (nodo_tech(m, reglas[i].object_id) &&
			(!m->economy || ee_economy_get(m->economy, reglas[i].object_id)))))
			anade_regla(t, &reglas[i]);
	}
	for (k = 0; m->economy && k < sizeof cuarteles / sizeof cuarteles[0]; k++)
		anade_unidades(m, cuarteles[k], 0);
	if (m->economy)
		anade_unidades(m, EE_SK_DOCK_ID, 1);
	if (m->economy)
		anade_unidades(m, EE_SK_SHIPYARD_ID, 1);
	if (m->economy)
		anade_unidades(m, EE_SK_SPACE_DOCK_ID, 1);
	if (m->economy && m->religion) {
		static const uint32_t suyos[] = { EE_SACERDOTE_ID, EE_PROFETA_ID };

		anade_regla(t, &regla_templo);
		for (k = 0; k < sizeof suyos / sizeof suyos[0]; k++) {
			ee_sk_rule regla;

			if (!ee_economy_get(m->economy, suyos[k]) || !nodo_tech(m, suyos[k]) ||
				t->regla[suyos[k]] >= 0)
				continue;
			memset(&regla, 0, sizeof regla);
			regla.object_id = suyos[k];
			regla.label = suyos[k] == EE_SACERDOTE_ID ? "Sacerdote" : "Profeta";
			anade_regla(t, &regla);
		}
	}
	for (i = 0; m->economy && i < EE_SK_REGLAS; i++) /* el ultimo de los barcos */
		if (reglas[i].object_id == EE_SK_MERCHANT_ID && ee_economy_get(m->economy, EE_SK_MERCHANT_ID))
			anade_regla(t, &reglas[i]);
	if (m->economy) {
		anade_heroes(m);
		anade_maravillas(m);
	}
	anade_cambios(m);
	anade_familias(t);
	t->n_fijas = t->n_reglas;
	reglas_de_poderes(m);
}

/* Lo que solo se puede tener con un poder de civilizacion. El arbol pone el resto: quien lo
 * hace, lo que cuesta y sus epocas. */
static const struct {
	uint32_t poder;
	ee_sk_rule regla;
} de_poderes[] = {
	{ EE_CIV_PODER_TORRE, { .object_id = EE_TORRE_SACERDOTES_ID, .hp = 1050.0f, .building = 1,
	  .label = "Torre de sacerdotes", .build_time = 50.0f } },
	{ EE_CIV_PODER_CRUZADOS, { .object_id = 742u, .hp = 215.0f, .train_time = 32.0f,
	  .label = "Cruzado de espada corta" } },
	{ EE_CIV_PODER_CRUZADOS, { .object_id = 743u, .hp = 400.0f, .train_time = 32.0f,
	  .label = "Cruzado de espada larga" } },
	{ EE_CIV_PODER_CRUZADOS, { .object_id = 744u, .hp = 290.0f, .train_time = 43.0f,
	  .label = "Cruzado a caballo" } },
	{ EE_CIV_PODER_CRUZADOS, { .object_id = 745u, .hp = 400.0f, .train_time = 43.0f,
	  .label = "Caballero cruzado" } },
	{ EE_CIV_PODER_MERCADO, { .object_id = EE_SK_MERCADO_ID, .hp = 1000.0f, .building = 1,
	  .label = "Mercado", .build_time = 45.0f } },
	{ EE_CIV_PODER_SAS, { .object_id = EE_SK_SAS_ID, .hp = 650.0f, .train_time = 40.0f,
	  .label = "Comando SAS" } },
	{ EE_CIV_PODER_NINJA, { .object_id = EE_SK_NINJA_ID, .hp = 1800.0f, .train_time = 30.0f,
	  .label = "Ciberninja" } },
	{ EE_CIV_PODER_PARACAIDISTAS, { .object_id = EE_SK_PARACAIDISTAS_ID, .hp = 1000.0f,
	  .train_time = 80.0f, .label = "Paracaidistas", .aire = 1 } },
	{ EE_CIV_PODER_MISILES, { .object_id = EE_SK_BASE_MISILES_ID, .hp = 6000.0f, .building = 1,
	  .label = "Base de misiles", .build_time = 50.0f } },
	{ EE_CIV_PODER_MISILES, { .object_id = EE_SK_ICBM_ID, .train_time = 25.0f, .label = "Misil nuclear" } }
};
#define DE_PODERES (sizeof de_poderes / sizeof de_poderes[0])

uint32_t ee_sk_power_of(uint32_t object_id)
{
	size_t i;

	for (i = 0; i < DE_PODERES; i++)
		if (de_poderes[i].regla.object_id == object_id)
			return de_poderes[i].poder;
	return 0;
}

/* Los cruzados no solo son cuatro unidades mas: ocupan el sitio de las normales. La fila de su
 * poder las retira a ellas y a sus mejoras, y pone en su lugar otras que valen lo mismo. */
#define TEC_CRUZADOS 1049u
static const struct {
	uint32_t normal, cruzada;
} mejoras_cruzadas[] = { { 4081, 4080 }, { 6081, 6079 }, { 6087, 6094 } };
#define MEJORAS_CRUZADAS (sizeof mejoras_cruzadas / sizeof mejoras_cruzadas[0])

static void cambios_de_cruzados(ee_sk_match *m)
{
	ee_sk_tablas *t = m->tablas;
	const ee_tech_node *n = ee_techtree_get(m->techtree, TEC_CRUZADOS);
	size_t i, antes = t->n_cambios;

	t->n_cambios = t->n_cambios_fijos;
	if (n && ee_sk_rule_of(m, 742u)) {
		anade_cambios_de(m, n);
		for (i = 0; i < MEJORAS_CRUZADAS; i++)
			if ((n = ee_techtree_get(m->techtree, mejoras_cruzadas[i].cruzada)) != NULL)
				anade_cambios_de(m, n);
	}
	if (t->n_cambios != antes)
		anade_familias(t);
}

static void retira_fila(ee_sk_match *m, int team, uint32_t tech_id)
{
	if (m->researched && (size_t)tech_id < m->researched_n)
		m->researched[(size_t)team * m->researched_n + (size_t)tech_id] |= RETIRADA;
}

void activa_cruzados(ee_sk_match *m, int team, int convertir)
{
	size_t i;

	if (!m->researched || !m->tablas || ee_sk_research_done(m, team, TEC_CRUZADOS))
		return;
	aplica_tech(m, team, TEC_CRUZADOS, convertir);
	for (i = 0; i < MEJORAS_CRUZADAS; i++) {
		int cola = 0;

		/* la que se este investigando se devuelve: la suya cuesta lo mismo */
		while (cola < m->research_len[team] && m->research_queue[team][cola] != mejoras_cruzadas[i].normal)
			cola++;
		if (cola < m->research_len[team])
			(void)ee_sk_cancel_research(m, team, mejoras_cruzadas[i].normal, NULL);
		retira_fila(m, team, mejoras_cruzadas[i].normal);
		if (ee_sk_research_done(m, team, mejoras_cruzadas[i].normal))
			aplica_tech(m, team, mejoras_cruzadas[i].cruzada, convertir);
	}
}

void reglas_de_poderes(ee_sk_match *m)
{
	ee_sk_tablas *t = m->tablas;
	size_t i, antes;
	int k;

	if (!t || !m->economy)
		return;
	antes = t->n_reglas;
	for (i = t->n_fijas; i < t->n_reglas; i++)
		t->regla[t->reglas[i].object_id] = -1;
	t->n_reglas = t->n_fijas;
	for (i = 0; i < DE_PODERES; i++) {
		uint32_t id = de_poderes[i].regla.object_id;

		if (id == EE_TORRE_SACERDOTES_ID && !m->religion)
			continue; /* no haria nada */
		for (k = 0; k < EE_SK_TEAMS && !ee_sk_civ_power(m, k, de_poderes[i].poder); k++)
			;
		if (k < EE_SK_TEAMS && id < t->n_objetos && t->regla[id] < 0 && nodo_tech(m, id) &&
			ee_economy_get(m->economy, id))
			anade_regla(t, &de_poderes[i].regla);
	}
	cambios_de_cruzados(m);
	/* hay tecnologias que solo se ofrecen si mejoran algo que tiene regla */
	if (t->n_reglas != t->n_fijas || antes != t->n_fijas)
		calcula_ofertas(m, m->techtree);
}

/* Coste del objeto: el real del arbol tecnologico si esta cargado, si no el
 * provisional de la tabla de reglas. */
static void coste_regla(const ee_sk_match *m, const ee_sk_rule *rule, float *cost)
{
	const ee_tech_node *node = nodo_tech(m, rule->object_id);
	int i;

	for (i = 0; i < 7; i++)
		cost[i] = node ? (float)node->cost[i] : rule->cost[i];
}

/* Tiempo de entrenamiento u obra en segundos: el real del arbol (valor bruto
 * entre EE_SK_TECH_TIME_MS, provisional) o el provisional de la regla. */
static float tiempo_regla(const ee_sk_match *m, const ee_sk_rule *rule)
{
	const ee_tech_node *node = nodo_tech(m, rule->object_id);

	if (node && node->build_time > 0)
		return (float)node->build_time / EE_SK_TECH_TIME_MS;
	return rule->building ? rule->build_time : rule->train_time;
}

/* Los mismos, con los descuentos de la civilizacion del equipo. */
static void coste_equipo(const ee_sk_match *m, int team, const ee_sk_rule *rule, float *cost)
{
	coste_regla(m, rule, cost);
	civ_abarata(m, team, rule->object_id, cost);
}

static float tiempo_equipo(const ee_sk_match *m, int team, const ee_sk_rule *rule)
{
	return civ_tarda(m, team, rule->object_id, tiempo_regla(m, rule));
}

/* 1 si el equipo ya ha investigado la tecnologia. */
int ee_sk_research_done(const ee_sk_match *m, int team, uint32_t tech_id)
{
	if (!m || !m->researched || team < 0 || team >= m->n_jugadores ||
		(size_t)tech_id >= m->researched_n)
		return 0;
	return m->researched[(size_t)team * m->researched_n + (size_t)tech_id] & INVESTIGADA;
}

int ee_sk_trains(const ee_sk_match *m, uint32_t building_id, uint32_t unit_id)
{
	const ee_tech_node *node = nodo_tech(m, unit_id);
	const ee_sk_rule *rule = ee_sk_rule_of(m, building_id);
	int k;

	if (!m)
		return 0;
	/* con arbol no hace falta regla: el centro de ciudad no se construye pero entrena */
	if (node && node->n_builders > 0)
		return ee_tech_node_can_be_offered(node, building_id) != 0;
	for (k = 0; rule && k < rule->n_trains; k++)
		if (rule->trains[k] == unit_id)
			return 1;
	return 0;
}

int ee_sk_is_carrier(const ee_sk_entity *e)
{
	return !e->building && (e->type_id == EE_SK_CARRIER_ID || e->type_id == EE_SK_CARRIER_2_ID);
}

int ee_sk_is_factory_ship(const ee_sk_entity *e)
{
	return ee_sk_is_carrier(e) || (!e->building && e->type_id == EE_SK_SPACE_CARRIER_ID);
}

int ee_sk_produces(const ee_sk_entity *e)
{
	return e->alive && (e->building ? !e->under_construction : ee_sk_is_factory_ship(e));
}

int ee_sk_is_naval_plane(const ee_sk_match *m, uint32_t type_id)
{
	return ee_sk_trains(m, EE_SK_CARRIER_ID, type_id);
}

/* Edificio terminado del equipo, o portaaviones, que entrena `type_id`, o -1. Con arbol
 * tecnologico manda la lista real de constructores de la fila del objeto; sin
 * el, la lista provisional de la regla. */
static int entrena_ya(const ee_sk_match *m, int i, int team, uint32_t type_id)
{
	const ee_sk_entity *e = &m->entities[i];

	return ee_sk_produces(e) && e->team == team && ee_sk_trains(m, e->type_id, type_id);
}

static int edificio_que_entrena(const ee_sk_match *m, int team, uint32_t type_id)
{
	size_t i;

	if (!m)
		return -1;
	for (i = 0; i < m->n_entities; i++)
		if (entrena_ya(m, (int)i, team, type_id))
			return (int)i;
	return -1;
}

int ee_sk_can_train(const ee_sk_match *m, int team, uint32_t type_id)
{
	return edificio_que_entrena(m, team, type_id) >= 0;
}

/* Edificio terminado del equipo que ofrece la tecnologia, o -1. */
static int edificio_que_investiga(const ee_sk_match *m, int team,
		const ee_tech_node *node)
{
	size_t i;
	uint32_t k;
	int parado = -1; /* solo si no hay otro */

	if (!m || !node)
		return -1;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (e->team != team || !ee_sk_produces(e))
			continue;
		for (k = 0; k < node->n_builders; k++)
			if (node->builders[k] == e->type_id) {
				if (!ee_sk_disabled(e))
					return (int)i;
				parado = parado < 0 ? (int)i : parado;
			}
	}
	return parado;
}

/* 1 si la tecnologia desbloquea un objeto de la tabla de reglas, directamente
 * o a traves de otras tecnologias (con tope de profundidad para no recorrer
 * cadenas largas). */
static int tech_desbloquea_objeto(const ee_sk_match *m, uint32_t tech_id, int profundidad)
{
	const ee_techtree_db *db = m->techtree;
	const ee_tech_node *desbloqueadas[32];
	size_t n, i;

	if (!db || profundidad <= 0)
		return 0;
	n = ee_techtree_unlocked_by(db, tech_id, desbloqueadas, 32);
	for (i = 0; i < n; i++) {
		const ee_tech_node *d = desbloqueadas[i];

		if (d->object_id != 0 && ee_sk_rule_of(m, d->object_id))
			return 1;
		if (ee_tech_node_is_research(d) &&
			tech_desbloquea_objeto(m, d->tech_id, profundidad - 1))
			return 1;
	}
	return 0;
}

/* 1 si es una de las de los cruzados y alguien los tiene. */
static int mejora_de_cruzados(const ee_sk_match *m, uint32_t tech_id)
{
	size_t i;

	for (i = 0; m->tablas->n_cambios > m->tablas->n_cambios_fijos && i < MEJORAS_CRUZADAS; i++)
		if (mejoras_cruzadas[i].cruzada == tech_id)
			return 1;
	return 0;
}

/* 1 si la fila es una tecnologia de investigacion que ofrece algun edificio
 * de la tabla de reglas. */
static int es_oferta(const ee_sk_match *m, const ee_tech_node *node)
{
	uint32_t k;

	if (!ee_tech_node_is_research(node) || (!fila_util(m->techtree, node, REQUISITOS) &&
		!mejora_de_cruzados(m, node->tech_id)))
		return 0;
	for (k = 0; k < node->n_builders; k++) {
		const ee_sk_rule *rule = ee_sk_rule_of(m, node->builders[k]);

		if (rule && rule->building)
			return 1;
	}
	return 0;
}

int ee_sk_effect_on(const ee_sk_match *m, const ee_tech_effect *e, uint32_t object_id)
{
	const ee_economy_object *o = m && m->economy ? ee_economy_get(m->economy, object_id) : NULL;

	if (!o || !e || e->type != EE_EFFECT_ATTRIBUTE)
		return 0;
	return e->object ? e->object == object_id : ee_economy_in_set(m->economy, e->set, o);
}

/* 1 si es de los EE_ATTRIBUTE_GATHER_*. */
static int es_de_recolectar(uint32_t atributo)
{
	return atributo == EE_ATTRIBUTE_GATHER_WOOD || atributo == EE_ATTRIBUTE_GATHER_STONE ||
		atributo == EE_ATTRIBUTE_GATHER_GOLD || atributo == EE_ATTRIBUTE_GATHER_IRON ||
		atributo == EE_ATTRIBUTE_GATHER_HUNT || atributo == EE_ATTRIBUTE_GATHER_FORAGE ||
		atributo == EE_ATTRIBUTE_GATHER_FARM;
}

/* 1 si se sabe aplicar todo lo que hace la tecnologia y cambia algo de la partida. Con
 * un solo efecto sin identificar no se ofrece: se pagaria por menos de lo que da. */
static int efectos_conocidos(const ee_sk_match *m, const ee_tech_node *node)
{
	size_t total, i;
	const ee_sk_rule *r = tabla_reglas(m, &total);
	uint32_t k;
	int cambia = 0;

	for (k = 0; k < node->n_effects; k++) {
		const ee_tech_effect *e = &node->effects[k];

		if (e->type == EE_EFFECT_ENABLE)
			continue; /* ofrece otra, que ya la pide como requisito */
		if (e->type == EE_EFFECT_ATTRIBUTE && e->attribute == EE_ATTRIBUTE_COMISION) {
			cambia |= m->n_jugadores > 2; /* entre dos no hay a quien mandar */
			continue;
		}
		if (e->type != EE_EFFECT_ATTRIBUTE || (!e->object && !e->set))
			return 0;
		if (e->attribute == EE_ATTRIBUTE_AREA) {
			if (!ee_economy_healing_get(m->economy, e->area) &&
				!(m->religion && ee_religion_area(m->religion->db, e->area)))
				return 0;
		} else if (m->religion && (e->attribute == EE_ATRIBUTO_ALCANCE ||
			e->attribute == EE_ATRIBUTO_RECARGA || e->attribute == EE_ATRIBUTO_CONVIERTE_SACERDOTES ||
			e->attribute == EE_ATRIBUTO_CONVIERTE_EDIFICIOS)) {
			; /* de los sacerdotes y los profetas */
		} else if (es_de_recolectar(e->attribute)) {
			if (e->absolute != 0.0f) /* solo se sabe quitar una parte del tiempo */
				return 0;
		} else if (e->attribute == EE_ATTRIBUTE_SIGHT) {
			if (!ee_sk_has_fog(m)) /* viendolo todo no sirve de nada */
				return 0;
		} else if (e->attribute != EE_ATTRIBUTE_HIT_POINTS &&
			e->attribute != EE_ATTRIBUTE_ATTACK && e->attribute != EE_ATTRIBUTE_VELOCITY) {
			return 0;
		}
		for (i = 0; i < total && !cambia; i++)
			cambia = ee_sk_effect_on(m, e, r[i].object_id);
	}
	return cambia;
}

/* 1 si cambia las granjas por las roboticas, a las que ninguna fila pide como requisito. */
static int hace_robots_las_granjas(const ee_sk_match *m, const ee_tech_node *node)
{
	uint32_t k;

	for (k = 0; k < node->n_effects; k++)
		if (node->effects[k].type == EE_EFFECT_CONVERT &&
			node->effects[k].target == EE_SK_ROBOT_FARM_ID)
			return ee_sk_rule_of(m, EE_SK_ROBOT_FARM_ID) != NULL;
	return 0;
}

/* Lista de tecnologias que el motor sabe aplicar: las que desbloquean un objeto de la
 * tabla de reglas, directamente o como requisito de otra, y las que solo cambian
 * atributos conocidos. Se calcula una vez por partida, al cargar el arbol. */
static int se_ofrece(const ee_sk_match *m, const ee_tech_node *node)
{
	return es_oferta(m, node) && (hace_robots_las_granjas(m, node) || tech_desbloquea_objeto(m, node->tech_id, 6) ||
		efectos_conocidos(m, node));
}

void calcula_ofertas(ee_sk_match *m, const ee_techtree_db *db)
{
	size_t i, n = 0;

	free(m->research_offers);
	m->research_offers = NULL;
	m->n_research_offers = 0;
	if (!db || !db->nodes)
		return;
	for (i = 0; i < db->n_nodes; i++)
		if (se_ofrece(m, &db->nodes[i]))
			n++;
	if (n == 0)
		return;
	m->research_offers = (uint32_t *)ee_calloc(n, sizeof *m->research_offers);
	for (i = 0; i < db->n_nodes; i++)
		if (se_ofrece(m, &db->nodes[i]))
			m->research_offers[m->n_research_offers++] = db->nodes[i].tech_id;
}

/* Lo que cuenta una unidad para la poblacion. */
int poblacion_de(const ee_sk_match *m, uint32_t type_id)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, type_id) : NULL;

	if (type_id == EE_SK_PARACAIDISTAS_ID && m->civs)
		return EE_SK_PARACAIDISTAS;
	return o && o->population > 0 && o->population <= 100 ? (int)o->population : 1;
}

int ee_sk_population(const ee_sk_match *m, int team)
{
	size_t i;
	int n = 0;

	if (!m || team < 0 || team >= m->n_jugadores)
		return 0;
	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].team == team &&
			!m->entities[i].building && !(m->entities[i].marcas & EE_SK_MARCA_ADORNO) &&
			!(m->entities[i].a_bordo > 0 &&
			m->entities[m->entities[i].a_bordo - 1].type_id == EE_SK_FORTRESS_ID))
			n += poblacion_de(m, m->entities[i].type_id);
	return n;
}

int ee_sk_queue_population(const ee_sk_match *m, int team)
{
	size_t i;
	int k, n = 0;

	if (!m || team < 0 || team >= m->n_jugadores)
		return 0;
	for (i = 0; i < m->n_colas; i++)
		for (k = 0; m->colas[i].equipo == team && k < m->colas[i].n; k++)
			n += poblacion_de(m, m->colas[i].tipo[k]);
	return n;
}

int ee_sk_pop_cap(const ee_sk_match *m, int team)
{
	int tope = m && team >= 0 && team < m->n_jugadores ? (m->guion ? m->guion->tope[team] :
		m->unit_limit / m->n_jugadores) : 0;
	float mas = tope ? ee_sk_civ_part(m, team, 0, EE_CIV_POBLACION) : 0.0f;

	return maravilla_poblacion(m, team, mas > 0.0f ? (int)((float)tope * (1.0f + mas) + 0.5f) : tope);
}

float ee_sk_morale_radius(const ee_sk_match *m, uint32_t type_id)
{
	const ee_economy_object *o = m && m->economy ? ee_economy_get(m->economy, type_id) : NULL;

	return o && o->morale_max > 0 ? o->morale_radius * EE_SK_CELDA_JUEGO : 0.0f;
}

int ee_sk_town_morale(const ee_sk_match *m, int index)
{
	const ee_sk_entity *e;
	float radio;
	size_t i;
	int n = 0, maximo, k;

	if (!m || index < 0 || (size_t)index >= m->n_entities)
		return 0;
	e = &m->entities[index];
	radio = ee_sk_morale_radius(m, e->type_id);
	if (!e->alive || e->under_construction || !(radio > 0.0f))
		return 0;
	maximo = (int)ee_economy_get(m->economy, e->type_id)->morale_max;
	for (i = 0; i < cuantos(m, LISTA_EDIFICIOS) && n < maximo; i++) {
		const ee_sk_entity *casa = &m->entities[cual(m, LISTA_EDIFICIOS, i)];
		ee_sk_footprint huella;
		float esquinas[4][2];

		if (!casa->alive || casa->team != e->team || casa->type_id != EE_SK_HOUSE_ID ||
			casa->under_construction)
			continue;
		ee_sk_footprint_of(m, casa, &huella);
		ee_sk_footprint_corners(&huella, esquinas);
		for (k = 0; k < 4; k++) {
			float dx = esquinas[k][0] - e->x, dy = esquinas[k][1] - e->y;

			if (dx * dx + dy * dy > radio * radio)
				break;
		}
		n += k == 4;
	}
	return n;
}

int ee_sk_aura(const ee_sk_match *m, uint32_t type_id, float *radio)
{
	const ee_economy_object *o = m && m->economy ? ee_economy_get(m->economy, type_id) : NULL;

	if (!o || !o->aura_morale || o->aura_radius == 0.0f)
		return 0;
	if (radio)
		*radio = o->aura_radius < 0.0f ? -1.0f : o->aura_radius * EE_SK_CELDA_JUEGO;
	return (int)o->aura_morale;
}

/* La mayor de las que le dan los heroes y la estacion espacial. Nadie se la da a si mismo. */
static int moral_de_auras(const ee_sk_match *m, int index, const ee_economy_object *o)
{
	const ee_sk_entity *e = &m->entities[index];
	int moral = 0;
	size_t i;

	for (i = 0; i < cuantos(m, LISTA_AURAS); i++) {
		size_t quien = cual(m, LISTA_AURAS, i);
		const ee_sk_entity *h = &m->entities[quien];
		float radio = 0.0f, dx = h->x - e->x, dy = h->y - e->y;
		int suya;

		if ((int)quien == index || !h->alive || h->team != e->team || h->under_construction ||
			ee_sk_aboard(h) || h->ausente > 0.0f)
			continue;
		suya = ee_sk_aura(m, h->type_id, &radio);
		if (suya > moral && (radio < 0.0f || dx * dx + dy * dy <= radio * radio) &&
			ee_economy_in_set(m->economy, ee_economy_get(m->economy, h->type_id)->aura_set, o))
			moral = suya;
	}
	return moral;
}

int ee_sk_morale(const ee_sk_match *m, int index)
{
	const ee_sk_entity *e;
	const ee_economy_object *o;
	size_t i;
	int moral = 0;

	if (!m || !m->economy || index < 0 || (size_t)index >= m->n_entities)
		return 0;
	e = &m->entities[index];
	o = ee_economy_get(m->economy, e->type_id);
	if (!e->alive || e->building || !o)
		return 0;
	moral = moral_de_auras(m, index, o);
	if (!o->morale_target)
		return moral;
	for (i = 0; i < cuantos(m, LISTA_CENTROS); i++) {
		size_t quien = cual(m, LISTA_CENTROS, i);
		const ee_sk_entity *centro = &m->entities[quien];
		float radio, dx = centro->x - e->x, dy = centro->y - e->y;
		int suya;

		if (!centro->alive || centro->team != e->team || !centro->building)
			continue;
		radio = ee_sk_morale_radius(m, centro->type_id);
		if (!(radio > 0.0f) || dx * dx + dy * dy > radio * radio)
			continue;
		suya = ee_sk_town_morale(m, (int)quien);
		if (suya > moral)
			moral = suya;
	}
	return moral;
}

/* 1 si una mejora ya investigada ha retirado esa fila. */
static int retirada(const ee_sk_match *m, int team, uint32_t tech_id)
{
	return m->researched && (size_t)tech_id < m->researched_n &&
		(m->researched[(size_t)team * m->researched_n + (size_t)tech_id] & RETIRADA) != 0;
}

int ee_sk_research_open(const ee_sk_match *m, int team, uint32_t tech_id)
{
	const ee_tech_node *n = m ? ee_techtree_get(m->techtree, tech_id) : NULL;

	if (guion_tecnologia(m, team, tech_id))
		return n && guion_tecnologia(m, team, tech_id) == EE_SG_TEC_DADA;
	return n && !retirada(m, team, tech_id) && (!n->requires_power ||
		ee_sk_research_done(m, team, n->requires_power)) && (n->requires_tech != TEC_CRUZADOS ||
		ee_sk_research_done(m, team, TEC_CRUZADOS));
}

int ee_sk_offers(const ee_sk_match *m, int team, uint32_t object_id)
{
	const ee_tech_node *node = nodo_tech(m, object_id), *pide;
	uint32_t poder = ee_sk_power_of(object_id);

	if (poder && !ee_sk_civ_power(m, team, poder))
		return 0;
	if (!node || !node->requires_tech || ee_sk_available(m, team, object_id))
		return !node || ee_sk_available(m, team, object_id);
	if (!ee_tech_available_in_epoch(node, m->epoch[team]) || retirada(m, team, node->tech_id))
		return 0;
	pide = ee_techtree_get(m->techtree, node->requires_tech);
	return pide && ee_tech_available_in_epoch(pide, m->epoch[team]) &&
		(!pide->requires_tech || ee_sk_research_done(m, team, pide->requires_tech));
}

uint32_t ee_sk_current(const ee_sk_match *m, int team, uint32_t object_id)
{
	size_t i;

	for (i = 0; m && m->tablas && i < m->tablas->n_cambios; i++) {
		const cambio_tech *c = &m->tablas->cambios[i];

		/* los cambios van por epocas: basta con una pasada */
		if (c->de == object_id && c->retira && retirada(m, team, c->retira) &&
			(m->tablas->n_cambios == m->tablas->n_cambios_fijos ||
			ee_sk_research_done(m, team, c->tech)))
			object_id = c->a;
	}
	return object_id;
}

int ee_sk_available(const ee_sk_match *m, int team, uint32_t object_id)
{
	const ee_tech_node *node = nodo_tech(m, object_id);
	const ee_economy_object *object;

	if (!m || team < 0 || team >= m->n_jugadores)
		return 0;
	if (node) {
		if (guion_tecnologia(m, team, node->tech_id))
			return guion_tecnologia(m, team, node->tech_id) == EE_SG_TEC_DADA;
		if (!ee_tech_available_in_epoch(node, m->epoch[team]) || retirada(m, team, node->tech_id))
			return 0;
		/* la fila puede pedir una tecnologia investigada antes */
		if (node->requires_tech != 0 &&
			!ee_sk_research_done(m, team, node->requires_tech))
			return 0;
		return 1;
	}
	if (!m->economy)
		return 0;
	object = ee_economy_get(m->economy, object_id);
	if (!object)
		return 0;
	return ee_economy_available(object, m->epoch[team]);
}

void ee_sk_set_techtree(ee_sk_match *m, const ee_techtree_db *db)
{
	uint32_t maximo;

	if (!m)
		return;
	free(m->researched);
	m->researched = NULL;
	m->researched_n = 0;
	ee_mejoras_libera(&m->mejoras);
	libera_tablas(m->tablas);
	m->tablas = NULL;
	m->techtree = db;
	if (!db)
		return;
	maximo = ee_techtree_max_id(db);
	m->researched_n = (size_t)maximo + 1;
	m->researched = (unsigned char *)ee_calloc(m->researched_n * EE_SK_TEAMS, 1);
	prepara_tablas(m);
	calcula_ofertas(m, db);
}

int ee_sk_object_cost(const ee_sk_match *m, uint32_t object_id, float *cost)
{
	const ee_sk_rule *rule = ee_sk_rule_of(m, object_id);

	if (!rule || !cost)
		return -1;
	coste_regla(m, rule, cost);
	return 0;
}

int ee_sk_team_cost(const ee_sk_match *m, int team, uint32_t object_id, float *cost)
{
	if (ee_sk_object_cost(m, object_id, cost) != 0)
		return -1;
	civ_abarata(m, team, object_id, cost);
	ee_mejoras_encarece(ee_sk_upgrades(m, team, object_id), cost);
	return 0;
}

float ee_sk_object_time(const ee_sk_match *m, uint32_t object_id)
{
	const ee_sk_rule *rule = ee_sk_rule_of(m, object_id);

	return rule ? tiempo_regla(m, rule) : -1.0f;
}

float ee_sk_team_time(const ee_sk_match *m, int team, uint32_t object_id)
{
	const ee_sk_rule *rule = ee_sk_rule_of(m, object_id);

	return rule ? tiempo_equipo(m, team, rule) : -1.0f;
}

/* Edificios y segundos que pide avanzar si no hay arbol: los de la segunda epoca. */
#define EE_SK_EPOCA_EDIFICIOS 2u
#define EE_SK_EPOCA_TIEMPO 125000u

/* La fila de la epoca siguiente, o NULL si no la hay; sin arbol, una provisional que se
 * escribe en `hueco`, con un coste que crece con la epoca. */
static const ee_tech_node *fila_epoca(const ee_sk_match *m, int team, ee_tech_node *hueco)
{
	const ee_tech_node *fila;
	unsigned next;

	if (!m || team < 0 || team >= m->n_jugadores)
		return NULL;
	next = m->epoch[team] + 1;
	if (m->guion && ((int)next > m->guion->epoca_final[team] ||
		guion_tecnologia(m, team, next) == EE_SG_TEC_QUITADA) &&
		guion_tecnologia(m, team, next) != EE_SG_TEC_DADA)
		return NULL;
	if (next >= EE_ECONOMY_EPOCHS || (m->epoca_tope && next >= m->epoca_tope) || (m->economy && next >= m->economy->n_epochs) ||
		(m->techtree && next >= m->techtree->n_epochs))
		return NULL;
	fila = m->techtree ? ee_techtree_epoch_node(m->techtree, next) : NULL;
	if (fila)
		return fila;
	memset(hueco, 0, sizeof *hueco);
	hueco->cost[EE_RESOURCE_FOOD] = 200u + 100u * next;
	hueco->cost[EE_RESOURCE_GOLD] = 100u + 50u * next;
	hueco->advance_buildings = EE_SK_EPOCA_EDIFICIOS;
	hueco->build_time = EE_SK_EPOCA_TIEMPO;
	return hueco;
}

int ee_sk_epoch_costs(const ee_sk_match *m, int team, float *cost)
{
	ee_tech_node hueco;
	const ee_tech_node *fila = fila_epoca(m, team, &hueco);

	if (!fila || !cost)
		return -1;
	ee_epoca_coste(fila, &m->variante, m->avances[team], cost);
	return 0;
}

int ee_sk_epoch_buildings(const ee_sk_match *m, int team)
{
	ee_tech_node hueco;
	const ee_tech_node *fila = fila_epoca(m, team, &hueco);

	return fila ? (int)fila->advance_buildings : 0;
}

float ee_sk_epoch_time(const ee_sk_match *m, int team)
{
	ee_tech_node hueco;
	const ee_tech_node *fila = fila_epoca(m, team, &hueco);

	return fila ? (float)fila->build_time / EE_SK_TECH_TIME_MS : 0.0f;
}

float ee_sk_epoch_cost(const ee_sk_match *m, int team, float *gold)
{
	float cost[7];

	if (ee_sk_epoch_costs(m, team, cost) != 0)
		return -1.0f;
	if (gold)
		*gold = cost[EE_RESOURCE_GOLD];
	return cost[EE_RESOURCE_FOOD];
}

int ee_sk_set_players(ee_sk_match *m, int n, const int *bando, unsigned giro)
{
	int k;

	if (!m || n < 2 || n > EE_SK_TEAMS)
		return -1;
	m->n_jugadores = n;
	m->giro = giro;
	ee_alianzas_init(&m->alianzas, n);
	if (bando)
		ee_alianzas_bandos(&m->alianzas, bando, n);
	m->alianzas.fijas = 1;
	for (k = 0; k < EE_SK_TEAMS; k++) {
		m->capital[k] = -1;
		m->tuvo_capital[k] = 0;
		m->ia[k].automatico = k > 0 && k < n;
		m->ia[k].caracter = EE_CARACTER_ESTANDAR;
	}
	if (m->techtree)
		calcula_ofertas(m, m->techtree); /* la de los envios depende de cuantos son */
	return 0;
}

int ee_sk_enemigos(const ee_sk_match *m, int a, int b)
{
	return ee_alianzas_enemigos(&m->alianzas, a, b);
}

int ee_sk_aliados(const ee_sk_match *m, int a, int b)
{
	return ee_alianzas_aliados(&m->alianzas, a, b);
}

int ee_sk_eliminado(const ee_sk_match *m, int team)
{
	/* con la partida acabada todo sigue moviendose, como siempre */
	return !m->result && team >= 0 && team < m->n_jugadores &&
		m->alianzas.estado[team] == EE_JUG_ELIMINADO;
}

int es_rival(const ee_sk_match *m, int a, int b)
{
	/* lo que no es de nadie, animales y ruinas, no es rival de nadie */
	if (m->guion && (a == m->guion->mundo || b == m->guion->mundo))
		return 0;
	return ee_sk_enemigos(m, a, b) && !ee_sk_eliminado(m, b);
}

void ee_sk_relaciones(ee_sk_match *m)
{
	if (m->niebla)
		comparte_vista(m, &m->niebla->vision);
	m->estorbos_cambio = 1; /* las puertas */
}

void ee_sk_init(ee_sk_match *m, const ee_economy_db *db, float width, float height,
		float rate_scale)
{
	if (!m)
		return;
	memset(m, 0, sizeof *m);
	m->economy = db;
	m->width = width;
	m->height = height;
	m->rate_scale = rate_scale > 0.0f ? rate_scale : 1.0f;
	m->unit_limit = EE_SK_UNIT_LIMIT;
	(void)ee_sk_set_players(m, 2, NULL, 0);
	/* los avances, a su precio: quien empieza la partida puede poner otra */
	m->variante.avance[0] = m->variante.avance[1] = 1.0f;
}

void ee_sk_free(ee_sk_match *m)
{
	int k;

	if (!m)
		return;
	free(m->entities);
	free(m->colas);
	free(m->sources);
	free(m->researched);
	free(m->research_offers);
	ee_mejoras_libera(&m->mejoras);
	libera_tablas(m->tablas);
	ee_paths_free(m->caminos);
	libera_indice(m->indice);
	fuentes_libera(m);
	ee_granjas_libera(&m->granjas);
	niebla_libera(m);
	religion_libera(m);
	guion_libera(m);
	civ_libera(m);
	ee_sigilo_libera(&m->sigilo);
	ee_misiles_libera(&m->misiles);
	memset(m, 0, sizeof *m);
	for (k = 0; k < EE_SK_TEAMS; k++)
		m->capital[k] = -1;
}

int ee_sk_add_source(ee_sk_match *m, uint32_t object_id, uint32_t resource_type,
		float x, float y, float amount)
{
	ee_sk_source *grown;

	if (!m || resource_type < EE_RESOURCE_FOOD || resource_type > EE_RESOURCE_IRON)
		return -1;
	grown = (ee_sk_source *)ee_realloc(m->sources, (m->n_sources + 1) * sizeof *grown);
	m->sources = grown;
	m->sources[m->n_sources].object_id = object_id;
	m->sources[m->n_sources].resource_type = resource_type;
	m->sources[m->n_sources].x = x;
	m->sources[m->n_sources].y = y;
	m->sources[m->n_sources].initial = amount;
	m->sources[m->n_sources].remaining = amount;
	m->sources[m->n_sources].dueno = -1;
	m->n_sources++;
	/* el mapa trae este recurso: la capital no tendra que racionarlo. Los peces no cuentan:
	 * sin puerto no se pescan */
	if (amount > 0.0f && object_id != EE_FISH_ID)
		m->source_mask |= 1u << resource_type;
	return (int)(m->n_sources - 1);
}

/* Rejilla de casillas cuadradas con las entidades vivas de cada equipo y listas de los
 * edificios, para no recorrerlo todo por cada unidad. Solo vale mientras se mueven las
 * entidades en ee_sk_update, donde no nace nadie; quien muere sigue en ella. */
static size_t cuantos(const ee_sk_match *m, int lista)
{
	return m->indice && m->indice->activo ? m->indice->n_lista[lista] : m->n_entities;
}

static size_t cual(const ee_sk_match *m, int lista, size_t k)
{
	return m->indice && m->indice->activo ? (size_t)m->indice->lista[lista][k] : k;
}

static int casilla_de(float v, int n)
{
	float c = v / EE_SK_CASILLA;

	return !(c > 0.0f) ? 0 : c >= (float)n ? n - 1 : (int)c;
}

static int columna(const ee_sk_indice *x, float v)
{
	return casilla_de(v, x->columnas);
}

static int fila(const ee_sk_indice *x, float v)
{
	return casilla_de(v, x->filas);
}

static void libera_indice(ee_sk_indice *x)
{
	int k;

	if (!x)
		return;
	for (k = 0; k < EE_SK_TEAMS; k++)
		free(x->cabeza[k]);
	for (k = 0; k < LISTAS; k++)
		free(x->lista[k]);
	free(x->siguiente);
	free(x->anterior);
	free(x->casilla);
	free(x->cerca);
	free(x);
}

static void enlaza(ee_sk_indice *x, int team, int i, int casilla)
{
	int *cabeza = &x->cabeza[team][casilla];

	x->casilla[i] = casilla;
	x->anterior[i] = -1;
	x->siguiente[i] = *cabeza;
	if (*cabeza >= 0)
		x->anterior[*cabeza] = i;
	*cabeza = i;
}

static void prepara_indice(ee_sk_match *m)
{
	ee_sk_indice *x = m->indice;
	size_t i, casillas;
	int k;

	if (!x) {
		x = m->indice = (ee_sk_indice *)ee_calloc(1, sizeof *x);
		x->columnas = (int)(m->width / EE_SK_CASILLA) + 1;
		x->filas = (int)(m->height / EE_SK_CASILLA) + 1;
		casillas = (size_t)x->columnas * (size_t)x->filas;
		for (k = 0; k < m->n_jugadores; k++)
			x->cabeza[k] = (int *)ee_calloc(casillas, sizeof(int));
	}
	if (m->n_entities > x->caben) {
		x->caben = m->n_entities + 256;
		for (k = 0; k < LISTAS; k++)
			x->lista[k] = (int *)ee_realloc(x->lista[k], x->caben * sizeof(int));
		x->siguiente = (int *)ee_realloc(x->siguiente, x->caben * sizeof(int));
		x->anterior = (int *)ee_realloc(x->anterior, x->caben * sizeof(int));
		x->casilla = (int *)ee_realloc(x->casilla, x->caben * sizeof(int));
		x->cerca = (int *)ee_realloc(x->cerca, x->caben * sizeof(int));
	}
	casillas = (size_t)x->columnas * (size_t)x->filas;
	for (k = 0; k < m->n_jugadores; k++)
		memset(x->cabeza[k], 0xff, casillas * sizeof(int)); /* -1 */
	memset(x->n_lista, 0, sizeof x->n_lista);
	x->mayor_medio = 0.0f;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		float medio;

		x->casilla[i] = -1; /* a quien va en un transporte no se le encuentra */
		if (!e->alive || ee_sk_aboard(e))
			continue;
		if (ee_sk_aura(m, e->type_id, NULL))
			x->lista[LISTA_AURAS][x->n_lista[LISTA_AURAS]++] = (int)i;
		enlaza(x, e->team, (int)i, fila(x, e->y) * x->columnas + columna(x, e->x));
		if (!e->building)
			continue;
		/* hasta la esquina: es lo mas que acorta la distancia al centro */
		medio = 0.5f * (float)lado_huella(m, e->type_id);
		if (medio > x->mayor_medio)
			x->mayor_medio = medio;
		if (e->muro) {
			x->lista[LISTA_MUROS][x->n_lista[LISTA_MUROS]++] = (int)i;
		} else {
			x->lista[LISTA_EDIFICIOS][x->n_lista[LISTA_EDIFICIOS]++] = (int)i;
			if (ee_sk_morale_radius(m, e->type_id) > 0.0f)
				x->lista[LISTA_CENTROS][x->n_lista[LISTA_CENTROS]++] = (int)i;
		}
	}
	x->activo = 1;
}

/* La entidad `i` se ha podido mover: pasa a su casilla. */
static void recoloca(ee_sk_match *m, int i)
{
	ee_sk_indice *x = m->indice;
	const ee_sk_entity *e = &m->entities[i];
	int casilla = ee_sk_aboard(e) ? -1 : fila(x, e->y) * x->columnas + columna(x, e->x);

	if (casilla == x->casilla[i])
		return;
	if (x->casilla[i] >= 0) {
		if (x->anterior[i] >= 0)
			x->siguiente[x->anterior[i]] = x->siguiente[i];
		else
			x->cabeza[e->team][x->casilla[i]] = x->siguiente[i];
		if (x->siguiente[i] >= 0)
			x->anterior[x->siguiente[i]] = x->anterior[i];
	}
	x->casilla[i] = casilla;
	if (casilla >= 0)
		enlaza(x, e->team, i, casilla);
}

static int compara_indices(const void *a, const void *b)
{
	int i = *(const int *)a, j = *(const int *)b;

	return (i > j) - (i < j);
}

/* Entidades del equipo que pueden estar a menos de `radio` de (x, y), de menor a mayor
 * indice. La lista vale hasta la siguiente llamada. */
size_t los_de_alrededor(ee_sk_match *m, int team, float x, float y, float radio,
		int **lista)
{
	ee_sk_indice *q = m->indice;
	int i0 = columna(q, x - radio), i1 = columna(q, x + radio), i, j, k;
	int j0 = fila(q, y - radio), j1 = fila(q, y + radio);
	size_t n = 0;

	for (j = j0; j <= j1; j++)
		for (i = i0; i <= i1; i++)
			for (k = q->cabeza[team][j * q->columnas + i]; k >= 0; k = q->siguiente[k]) {
				float dx = m->entities[k].x - x, dy = m->entities[k].y - y;

				if (m->entities[k].alive && dx * dx + dy * dy <= radio * radio)
					q->cerca[n++] = k;
			}
	if (n > 1)
		qsort(q->cerca, n, sizeof *q->cerca, compara_indices);
	*lista = q->cerca;
	return n;
}


/* El hueco de una entidad muerta se va a reciclar: quien la tuviera por objetivo, por
 * obra o por base no debe pasar a tener la nueva, ni esta heredar sus encargos. */
static void olvida(ee_sk_match *m, int hueco)
{
	size_t i;

	cierra_cola(m, hueco);
	if (m->religion)
		ee_calamidades_olvida(&m->religion->cal, hueco);
	for (i = 0; i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];

		if (e->predica_a == hueco + 1)
			e->predica_a = 0;

		if (e->target == hueco)
			e->target = -1;
		if (e->pendiente == hueco)
			e->pendiente = -1;
		if (e->escolta == hueco + 1)
			e->escolta = 0;
		if (e->build_site == hueco)
			e->build_site = -1;
		if (e->base == hueco)
			e->base = EE_SK_BASE_PERDIDA;
		if (e->puerto[0] == hueco)
			e->puerto[0] = -1;
		if (e->puerto[1] == hueco)
			e->puerto[1] = -1;
		if (e->alive && e->a_bordo == hueco + 1)
			derriba(e); /* se hundio con el transporte */
	}
}

/* Entidad libre del partido, o una nueva si no hay; NULL si no cabe. */
static ee_sk_entity *entidad_libre(ee_sk_match *m)
{
	ee_sk_entity *grown;
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		if (!m->entities[i].alive) {
			olvida(m, (int)i);
			return &m->entities[i];
		}
	if (m->n_entities >= EE_SK_MAX_ENTITIES)
		return NULL;
	grown = (ee_sk_entity *)ee_realloc(m->entities, (m->n_entities + 1) * sizeof *grown);
	m->entities = grown;
	return &m->entities[m->n_entities++];
}

/* Celdas por segundo de una unidad con velocidad 1 en los datos (20 en la
 * guia). Provisional: no esta medida en el juego. Las de tierra van a la mitad,
 * como su tamano: un ciudadano corre unas tres veces su altura por segundo. */
#define EE_SK_VELOCIDAD_TIERRA 3.0f

static float escala_velocidad(const ee_sk_match *m, uint32_t type_id, const ee_economy_object *o)
{
	const ee_sk_rule *rule = ee_sk_rule_of(m, type_id);

	return (o && o->air) || (rule && rule->mar) ? EE_SK_VELOCIDAD : EE_SK_VELOCIDAD_TIERRA;
}

/* El cuerpo a cuerpo del juego (0,5) queda por debajo de lo que se acercan aqui
 * las unidades. */
#define EE_SK_CUERPO_A_CUERPO 1.2f

/* Lo que vuela un avion sin repostar: mas cuanto mas moderno. */
static float vuelo_de(const ee_economy_object *o)
{
	int epoca = 0;

	if (o->air != EE_AIR_PLANE || !(o->flight_time > 0.0f))
		return 0.0f;
	while (epoca < 31 && !(o->epoch_mask >> epoca & 1u))
		epoca++;
	return o->flight_time + (epoca > EE_SK_EPOCA_AVIONES && epoca < 31 ? EE_SK_VUELO_POR_EPOCA *
		(float)(epoca - EE_SK_EPOCA_AVIONES) : 0.0f);
}

void ee_sk_stats_of(const ee_sk_match *m, uint32_t type_id, int building, ee_sk_stats *out)
{
	const ee_economy_object *o = m && m->economy ? ee_economy_get(m->economy, type_id) : NULL;
	const ee_sk_rule *rule = NULL;

	memset(out, 0, sizeof *out);
	if (o && o->hit_points > 0.0f) {
		out->hp = o->hit_points;
		out->alcance_juego = o->attack_range;
		out->range = o->attack_range * EE_SK_CELDA_JUEGO;
		out->speed = o->velocity * escala_velocidad(m, type_id, o);
		out->tiempo_vuelo = vuelo_de(o);
		if (o->attack_period > 0.0f) {
			out->golpe = o->attack;
			out->attack = o->attack / o->attack_period;
		}
	} else {
		rule = ee_sk_rule_of(m, type_id);
		out->hp = rule ? rule->hp : (building ? 300.0f : 60.0f);
		out->golpe = out->attack = rule ? rule->attack : 0.0f;
		out->range = rule ? rule->range : 0.0f;
		out->alcance_juego = out->range / EE_SK_CELDA_JUEGO;
		out->speed = rule ? rule->speed : 3.0f;
	}
	if (out->range < EE_SK_CUERPO_A_CUERPO)
		out->range = EE_SK_CUERPO_A_CUERPO;
}

static void devuelve(ee_sk_match *m, int team, const float *pagado, float parte, float *devuelto);

static const bono_objeto *bono_de(const ee_sk_match *m, int team, uint32_t type_id)
{
	return m && m->tablas && type_id < m->tablas->n_objetos ?
		&m->tablas->bono[team][type_id] : NULL;
}

/* Para guardar la partida: src/guardado-interno.h. */
typedef char bono_objeto_ha_cambiado_ver_guardado_interno_h[
	sizeof(bono_objeto) == EE_SKI_BONO_PALABRAS * sizeof(uint32_t) &&
	offsetof(bono_objeto, area) == EE_SKI_BONO_AREA * sizeof(uint32_t) ? 1 : -1];

void mejora_religiosa(const ee_sk_match *m, int team, uint32_t type_id, ee_religion_mejora *out)
{
	const bono_objeto *b = bono_de(m, team, type_id);

	memset(out, 0, sizeof *out);
	if (!b)
		return;
	out->alcance = b->alcance;
	out->recarga = b->recarga;
	out->area = b->area;
	out->religiosos = (b->convierte & EE_SK_CONVIERTE_RELIGIOSOS) != 0;
	out->edificios = (b->convierte & EE_SK_CONVIERTE_EDIFICIOS) != 0;
}

int ee_ski_bono(ee_sk_match *m, int team, size_t id, uint32_t v[EE_SKI_BONO_PALABRAS], int pon)
{
	bono_objeto *b;

	if (!m->tablas || team < 0 || team >= m->n_jugadores || id >= m->tablas->n_objetos)
		return 0;
	b = &m->tablas->bono[team][id];
	if (pon)
		memcpy(b, v, sizeof *b);
	else
		memcpy(v, b, sizeof *b);
	return 1;
}

uint32_t ee_sk_family(const ee_sk_match *m, uint32_t type_id)
{
	const ee_economy_object *o = m && m->economy ? ee_economy_get(m->economy, type_id) : NULL;
	const ee_sk_rule *rule = o && o->upgrade_row ? ee_sk_rule_of(m, type_id) : NULL;

	if (!rule || rule->building)
		return 0;
	return m->tablas && type_id < m->tablas->n_objetos ? m->tablas->familia[type_id] : type_id;
}

const ee_mejora *ee_sk_upgrades(const ee_sk_match *m, int team, uint32_t type_id)
{
	return m && m->mejoras.n && team >= 0 && team < m->n_jugadores ?
		ee_mejoras_de(&m->mejoras, team, ee_sk_family(m, type_id)) : NULL;
}

float parte_mejorada(const ee_sk_match *m, int team, uint32_t type_id, int stat)
{
	const ee_mejora *f = ee_sk_upgrades(m, team, type_id);

	return f && f->peso[stat] ?
		ee_mejoras_parte(f, stat, ee_economy_get(m->economy, type_id)->upgrade[stat]) : 0.0f;
}

/* Lo que dicen los datos de esa estadistica, si se puede mejorar; si no, 0. */
static float base_mejorable(const ee_sk_match *m, uint32_t type_id, int stat)
{
	const ee_economy_object *o = ee_sk_family(m, type_id) ? ee_economy_get(m->economy, type_id) :
		NULL;
	float base;

	if (!o || stat < 0 || stat >= EE_MEJORA_CUANTAS || !(o->upgrade[stat] > 0.0f))
		return 0.0f;
	base = stat == EE_MEJORA_ATAQUE ? (o->attack_period > 0.0f ? o->attack : 0.0f) :
		stat == EE_MEJORA_VIDA ? o->hit_points : stat == EE_MEJORA_VELOCIDAD ? o->velocity :
		stat == EE_MEJORA_ALCANCE ? o->attack_range :
		stat == EE_MEJORA_COMBUSTIBLE ? vuelo_de(o) :
		stat == EE_MEJORA_BLINDAJE ? 100.0f * o->plating :
		o->armour[stat - EE_MEJORA_ARMADURA];
	/* cuerpo a cuerpo no se llega mas lejos, por muchos puntos que se le pongan */
	if (stat == EE_MEJORA_ALCANCE && base * EE_SK_CELDA_JUEGO < EE_SK_CUERPO_A_CUERPO)
		return 0.0f;
	return base;
}

/* Lo que sube la civilizacion el alcance; cuerpo a cuerpo no se llega mas lejos. */
static float civ_alcance(const ee_sk_match *m, int team, uint32_t type_id, float alcance)
{
	return alcance * EE_SK_CELDA_JUEGO < EE_SK_CUERPO_A_CUERPO ? 0.0f :
		ee_sk_civ_part(m, team, type_id, EE_CIV_ALCANCE);
}

void ee_sk_stat(const ee_sk_match *m, int team, uint32_t type_id, int stat, float *base,
		float *mas, float *otro)
{
	const ee_economy_object *o = m && m->economy ? ee_economy_get(m->economy, type_id) : NULL;
	const bono_objeto *b = bono_de(m, team, type_id);
	float suma = base_mejorable(m, type_id, stat);

	*base = *mas = *otro = 0.0f;
	if (!o || stat < 0 || stat >= EE_MEJORA_CUANTAS)
		return;
	if (stat == EE_MEJORA_ATAQUE)
		*base = o->attack_period > 0.0f && o->attack > 0.0f ?
			o->attack + (b ? b->ataque : 0.0f) : 0.0f;
	else if (stat == EE_MEJORA_VIDA)
		*base = o->hit_points * (1.0f + (b ? b->vida : 0.0f));
	else if (stat == EE_MEJORA_VELOCIDAD)
		*base = o->velocity + (b ? b->velocidad : 0.0f);
	else if (stat == EE_MEJORA_ALCANCE)
		*base = o->attack > 0.0f ? o->attack_range : 0.0f;
	else if (stat == EE_MEJORA_COMBUSTIBLE)
		*base = vuelo_de(o);
	else if (stat == EE_MEJORA_BLINDAJE)
		*base = 100.0f * o->plating;
	else
		*base = o->armour[stat - EE_MEJORA_ARMADURA];
	if (m->civs && *base > 0.0f && stat != EE_MEJORA_ALCANCE)
		*base += (stat == EE_MEJORA_ATAQUE ? o->attack : stat == EE_MEJORA_VIDA ? o->hit_points :
			stat == EE_MEJORA_VELOCIDAD ? o->velocity : *base) * ee_sk_civ_part(m, team, type_id,
			stat == EE_MEJORA_ATAQUE ? EE_CIV_ATAQUE : stat == EE_MEJORA_VIDA ? EE_CIV_VIDA :
			stat == EE_MEJORA_VELOCIDAD ? EE_CIV_VELOCIDAD :
			stat == EE_MEJORA_COMBUSTIBLE ? EE_CIV_TIEMPO_VUELO : EE_CIV_ARMADURA);
	else if (m->civs && stat == EE_MEJORA_ALCANCE)
		*base += *base * civ_alcance(m, team, type_id, *base);
	if (!(suma > 0.0f))
		return;
	*mas = suma * parte_mejorada(m, team, type_id, stat);
	*otro = suma * o->upgrade[stat] * (float)ee_mejoras_peso(
		ee_mejoras_puntos(ee_sk_upgrades(m, team, type_id)) + 1) / (float)EE_MEJORAS_PESO;
}

int ee_sk_upgrade_cost(const ee_sk_match *m, int team, uint32_t type_id, int stat, float *cost)
{
	float coste[7];

	if (!m || !cost || !(base_mejorable(m, type_id, stat) > 0.0f) ||
		ee_sk_object_cost(m, type_id, coste) != 0)
		return -1;
	ee_mejoras_precio(m->mejoras.modo, ee_sk_upgrades(m, team, type_id), stat, coste, cost);
	return 0;
}

int ee_sk_upgrade_state(const ee_sk_match *m, int team, uint32_t type_id, int stat)
{
	const ee_mejora *f = ee_sk_upgrades(m, team, type_id);
	float coste[7];

	if (team < 0 || team >= m->n_jugadores || ee_sk_upgrade_cost(m, team, type_id, stat, coste) != 0)
		return EE_SK_MEJORA_NO_HAY;
	if (f && f->en_marcha)
		return EE_SK_MEJORA_EN_MARCHA;
	if (ee_mejoras_puntos(f) >= ee_mejoras_tope(m->mejoras.modo))
		return EE_SK_MEJORA_SIN_PUNTOS;
	if (f && f->puntos[stat] >= EE_MEJORAS_POR_ESTADISTICA)
		return EE_SK_MEJORA_TOPE;
	return puede_pagar(m, team, coste) ? EE_SK_MEJORA_OK : EE_SK_MEJORA_RECURSOS;
}

int ee_sk_upgrade(ee_sk_match *m, int team, uint32_t type_id, int stat)
{
	int estado = ee_sk_upgrade_state(m, team, type_id, stat);
	float coste[7];

	if (estado != EE_SK_MEJORA_OK)
		return estado;
	(void)ee_sk_upgrade_cost(m, team, type_id, stat, coste);
	paga(m, team, coste);
	if (ee_mejoras_empieza(&m->mejoras, team, ee_sk_family(m, type_id), stat, coste))
		pone_al_dia_la_vida(m, team);
	return EE_SK_MEJORA_OK;
}

int ee_sk_cancel_upgrade(ee_sk_match *m, int team, uint32_t type_id, float devuelto[7])
{
	float pagado[7];

	if (!m || ee_mejoras_cancela(&m->mejoras, team, ee_sk_family(m, type_id), pagado) != 0)
		return -1;
	devuelve(m, team, pagado, 1.0f, devuelto);
	return 0;
}

float bono_vista(const ee_sk_match *m, int team, uint32_t type_id)
{
	const bono_objeto *b = bono_de(m, team, type_id);

	return (b ? b->vista : 0.0f) + civ_vista(m, team, type_id);
}

float bono_ataque(const ee_sk_match *m, int team, uint32_t type_id)
{
	const bono_objeto *b = bono_de(m, team, type_id);
	float parte = parte_mejorada(m, team, type_id, EE_MEJORA_ATAQUE);
	const ee_economy_object *o;

	parte += ee_sk_civ_part(m, team, type_id, EE_CIV_ATAQUE);
	o = parte > 0.0f ? ee_economy_get(m->economy, type_id) : NULL;
	return (b ? b->ataque : 0.0f) + (o ? o->attack * parte : 0.0f);
}

/* La bonificacion de civilizacion que toca al recolectar. */
static unsigned civ_de_recurso(uint32_t type_id, uint32_t atributo)
{
	switch (atributo) {
	case EE_ATTRIBUTE_GATHER_WOOD: return EE_CIV_MADERA;
	case EE_ATTRIBUTE_GATHER_STONE: return EE_CIV_PIEDRA;
	case EE_ATTRIBUTE_GATHER_GOLD: return EE_CIV_ORO;
	case EE_ATTRIBUTE_GATHER_IRON: return EE_CIV_HIERRO;
	case EE_ATTRIBUTE_GATHER_FARM: return EE_CIV_GRANJA;
	case EE_ATTRIBUTE_GATHER_HUNT:
		return ee_economy_fishes(type_id) ? EE_CIV_PESCA : EE_CIV_CAZA_FORRAJE;
	case EE_ATTRIBUTE_GATHER_FORAGE: return EE_CIV_CAZA_FORRAJE;
	default: return 0;
	}
}

float ee_sk_gather_rate(const ee_sk_match *m, int team, uint32_t type_id, uint32_t source_id)
{
	const ee_economy_object *quien, *fuente;
	const bono_objeto *b = bono_de(m, team, type_id);
	uint32_t atributo;
	float ritmo;

	if (!m || !m->economy)
		return 0.0f;
	quien = ee_economy_get(m->economy, type_id);
	fuente = ee_economy_get(m->economy, source_id);
	atributo = ee_economy_gather_attribute(fuente);
	ritmo = ee_economy_gather_rate_with(quien, fuente, b && atributo ?
		b->recolecta[atributo - EE_ATTRIBUTE_GATHER_WOOD] : 0.0f) * m->rate_scale / 1000.0f;
	return m->civs ? ritmo * (1.0f + ee_sk_civ_part(m, team, type_id,
		civ_de_recurso(type_id, atributo))) : ritmo;
}

/* Lo que ganan con Ishtar las murallas, las puertas y las torres. */
#define FAMILIA_TORRE 37u
static float maravilla_vida(const ee_sk_match *m, int team, uint32_t type_id)
{
	const ee_sk_rule *r;
	const ee_economy_object *o;

	if (!ee_sk_wonder(m, team, EE_SK_MARAVILLA_ISHTAR))
		return 0.0f;
	r = ee_sk_rule_of(m, type_id);
	o = m->economy ? ee_economy_get(m->economy, type_id) : NULL;
	return (r && r->muro) || (o && o->family == FAMILIA_TORRE) ? EE_SK_ISHTAR_VIDA : 0.0f;
}

void ee_sk_stats_team(const ee_sk_match *m, int team, uint32_t type_id, int building,
		ee_sk_stats *out)
{
	const bono_objeto *b = bono_de(m, team, type_id);
	const ee_economy_object *o;
	float ataque, mas;

	ee_sk_stats_of(m, type_id, building, out);
	if (type_id == EE_SK_MERCHANT_ID && m) {
		/* el mercante aguanta lo que el transporte del equipo, y siempre anda igual */
		ee_sk_stats casco;

		ee_sk_stats_team(m, team, ee_sk_current(m, team, EE_SK_TRANSPORT_ID), 0, &casco);
		out->hp = casco.hp;
		return;
	}
	/* los puntos se suman a lo investigado, tambien sobre los datos (suposicion) */
	out->hp *= 1.0f + (b ? b->vida : 0.0f) + parte_mejorada(m, team, type_id, EE_MEJORA_VIDA) +
		ee_sk_civ_part(m, team, type_id, EE_CIV_VIDA) + maravilla_vida(m, team, type_id);
	if (m && m->guion && out->hp < 1.0f)
		out->hp = 1.0f; /* un guion la puede dejar en nada */
	o = ee_sk_civ(m, team) ? ee_economy_get(m->economy, type_id) : NULL;
	if (o) {
		out->speed += o->velocity * ee_sk_civ_part(m, team, type_id, EE_CIV_VELOCIDAD) *
			escala_velocidad(m, type_id, o);
		mas = o->attack_range * civ_alcance(m, team, type_id, o->attack_range);
		out->alcance_juego += mas;
		out->range += mas * EE_SK_CELDA_JUEGO;
		out->tiempo_vuelo *= 1.0f + ee_sk_civ_part(m, team, type_id, EE_CIV_TIEMPO_VUELO) +
			parte_mejorada(m, team, type_id, EE_MEJORA_COMBUSTIBLE);
		out->attack *= 1.0f + ee_sk_civ_part(m, team, type_id, EE_CIV_CADENCIA);
	}
	if (ee_sk_upgrades(m, team, type_id)) {
		if (!o) /* con civilizacion ya va sumada arriba */
			out->tiempo_vuelo *= 1.0f + parte_mejorada(m, team, type_id, EE_MEJORA_COMBUSTIBLE);
		o = ee_economy_get(m->economy, type_id);
		out->speed += o->velocity * parte_mejorada(m, team, type_id, EE_MEJORA_VELOCIDAD) *
			escala_velocidad(m, type_id, o);
		mas = base_mejorable(m, type_id, EE_MEJORA_ALCANCE) *
			parte_mejorada(m, team, type_id, EE_MEJORA_ALCANCE);
		out->alcance_juego += mas;
		out->range += mas * EE_SK_CELDA_JUEGO;
	}
	if (b && b->velocidad != 0.0f)
		out->speed += b->velocidad * escala_velocidad(m, type_id,
			m->economy ? ee_economy_get(m->economy, type_id) : NULL);
	if (m && m->guion && out->speed < 0.0f)
		out->speed = 0.0f;
	if (b && b->alcance != 0.0f) {
		out->alcance_juego += b->alcance;
		out->range = out->alcance_juego * EE_SK_CELDA_JUEGO;
	}
	ataque = bono_ataque(m, team, type_id);
	if (out->golpe > 0.0f && ataque < 0.0f) { /* solo lo baja un guion */
		ataque = out->golpe + ataque > 0.0f ? ataque : -out->golpe;
		out->attack *= (out->golpe + ataque) / out->golpe;
		out->golpe += ataque;
	}
	if (out->golpe > 0.0f && ataque > 0.0f) {
		out->attack *= (out->golpe + ataque) / out->golpe;
		out->golpe += ataque;
	}
}

int ee_sk_heals(const ee_sk_match *m, int team, uint32_t type_id, ee_sk_heal *out)
{
	const ee_economy_object *o = m && m->economy ? ee_economy_get(m->economy, type_id) : NULL;
	const bono_objeto *b = bono_de(m, team, type_id);
	const ee_economy_healing *area;

	if (!o)
		return 0;
	if (o->heal_rate > 0.0f) {
		out->ritmo = o->heal_rate;
		out->radio = o->heal_range;
		out->conjunto = o->heal_set;
		out->de_uno_en_uno = 1;
		return 1;
	}
	if (type_id != EE_SK_HOSPITAL_ID && type_id != EE_SK_DOCK_ID && type_id != EE_SK_SPACE_DOCK_ID)
		return 0; /* el templo no esta en la partida */
	area = ee_economy_healing_get(m->economy, b && b->area ? b->area : o->heal_area);
	if (!area)
		return 0;
	out->ritmo = area->rate;
	out->radio = area->radius;
	out->conjunto = area->set;
	out->de_uno_en_uno = 0;
	return 1;
}

static int crea_entidad(ee_sk_match *m, uint32_t type_id, int team, float x, float y,
		int building)
{
	const ee_sk_rule *rule = ee_sk_rule_of(m, type_id);
	const ee_economy_object *object = m && m->economy ? ee_economy_get(m->economy, type_id) : NULL;
	ee_sk_stats stats;
	ee_sk_entity *e;

	if (!m || team < 0 || team >= m->n_jugadores)
		return -1;
	e = entidad_libre(m);
	if (!e)
		return -1;
	memset(e, 0, sizeof *e);
	e->type_id = type_id;
	e->team = team;
	e->alive = 1;
	e->building = building;
	e->x = x;
	e->y = y;
	e->goal_x = x;
	e->goal_y = y;
	ee_sk_stats_team(m, team, type_id, building, &stats);
	e->hp = e->max_hp = stats.hp;
	e->base = -1;
	e->pendiente = -1;
	e->puerto[0] = e->puerto[1] = -1;
	e->comercio_trae = EE_RESOURCE_GOLD;
	e->state = EE_SK_IDLE;
	e->target = -1;
	e->source = -1;
	e->moving = 0;
	e->under_construction = 0;
	e->build_left = 0.0f;
	e->build_total = 0.0f;
	e->build_site = -1;
	e->reunion_fuente = -1;
	/* de inicio una unidad mira hacia el campo enemigo */
	e->dir_x = building ? EE_SK_FRENTE : (team == 0 ? 1.0f : -1.0f);
	e->dir_y = building ? EE_SK_FRENTE : 0.0f;
	if (m->n_jugadores > 2 && !building) { /* hacia el centro del mapa */
		float dx = 0.5f * m->width - x, dy = 0.5f * m->height - y, d = sqrtf(dx * dx + dy * dy);

		if (d > 0.01f) {
			e->dir_x = dx / d;
			e->dir_y = dy / d;
		}
	}
	if (object && object->air) {
		e->aire = object->air;
		e->altura_vuelo = object->altitude;
		e->combustible = stats.tiempo_vuelo;
		e->bombas = ee_avion_b_normal(type_id) ? EE_AVION_B_BOMBAS : 0;
	}
	e->dentro = object && building ? (int)object->garrison_start : 0;
	e->muro = rule ? rule->muro : 0;
	if (e->muro)
		m->muros_cambio = 1;
	if (building)
		m->estorbos_cambio = 1;
	else
		m->creadas[team]++;
	return (int)(e - m->entities);
}

int ee_sk_spawn(ee_sk_match *m, uint32_t type_id, int team, float x, float y)
{
	const ee_sk_rule *rule = ee_sk_rule_of(m, type_id);

	if (!rule)
		return -1;
	return crea_entidad(m, type_id, team, x, y, rule->building);
}

int ee_sk_spawn_object(ee_sk_match *m, uint32_t type_id, int team, float x, float y,
		int building)
{
	return crea_entidad(m, type_id, team, x, y, building);
}

void bonifica_clase(ee_sk_match *m, int team, uint32_t type_id, float vida, float ataque,
		float velocidad, float vista, float alcance)
{
	bono_objeto *b = m->tablas && type_id < m->tablas->n_objetos ?
		&m->tablas->bono[team][type_id] : NULL;

	if (!b)
		return;
	b->vida += vida;
	b->ataque += ataque;
	b->velocidad += velocidad;
	b->vista += vista;
	b->alcance += alcance;
	if (vida == 0.0f)
		return;
	if (b->vida <= -1.0f) { /* no les queda ninguna */
		size_t i;

		for (i = 0; i < m->n_entities; i++)
			if (m->entities[i].alive && m->entities[i].team == team &&
				m->entities[i].type_id == type_id)
				retira_entidad(m, (int)i, 1);
	}
	pone_al_dia_la_vida(m, team);
}

/* Los tipos y la vida de lo que hay en el campo siguen a la mejora, con el dano que
 * tuvieran en proporcion (suposicion). */
void cambia_de_tipo(ee_sk_match *m, int indice, uint32_t type_id)
{
	ee_sk_entity *e = &m->entities[indice];
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, type_id) : NULL;
	float parte = e->max_hp > 0.0f ? e->hp / e->max_hp : 1.0f;
	ee_sk_stats stats;

	ee_sk_stats_team(m, e->team, type_id, e->building, &stats);
	e->type_id = type_id;
	e->max_hp = stats.hp;
	e->hp = parte * stats.hp;
	if (e->aire && o) {
		e->altura_vuelo = o->altitude;
		if (e->combustible > stats.tiempo_vuelo)
			e->combustible = stats.tiempo_vuelo;
	}
	if (e->muro)
		m->muros_cambio = 1;
	if (e->building)
		m->estorbos_cambio = 1;
}

/* A los que ya estan les cambia la vida maxima, con el dano que tuvieran en proporcion. */
void pone_al_dia_la_vida(ee_sk_match *m, int team)
{
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];
		ee_sk_stats stats;

		if (!e->alive || e->team != team)
			continue;
		ee_sk_stats_team(m, team, e->type_id, e->building, &stats);
		if (stats.hp == e->max_hp || !(e->max_hp > 0.0f))
			continue;
		e->hp *= stats.hp / e->max_hp;
		e->max_hp = stats.hp;
	}
}

/* Suma lo que da la tecnologia a los objetos del equipo. Las partes se suman sobre la
 * vida de los datos, no unas sobre otras (suposicion). */
static void aplica_atributos(ee_sk_match *m, int team, const ee_tech_node *node)
{
	bono_objeto *bono = m->tablas ? m->tablas->bono[team] : NULL;
	uint32_t k, id;
	int cambia = 0;

	for (k = 0; bono && node && k < node->n_effects; k++) {
		const ee_tech_effect *e = &node->effects[k];

		if (e->type != EE_EFFECT_ATTRIBUTE)
			continue;
		for (id = 1; id < m->tablas->n_objetos; id++) {
			if (!ee_sk_effect_on(m, e, id))
				continue;
			cambia = 1;
			if (e->attribute == EE_ATTRIBUTE_HIT_POINTS)
				bono[id].vida += e->relative;
			else if (e->attribute == EE_ATTRIBUTE_ATTACK)
				bono[id].ataque += e->absolute;
			else if (e->attribute == EE_ATTRIBUTE_VELOCITY)
				bono[id].velocidad += e->absolute;
			else if (e->attribute == EE_ATTRIBUTE_SIGHT)
				bono[id].vista += e->absolute;
			else if (e->attribute == EE_ATTRIBUTE_AREA)
				bono[id].area = e->area;
			else if (m->religion && e->attribute == EE_ATRIBUTO_ALCANCE)
				bono[id].alcance += e->absolute;
			else if (m->religion && e->attribute == EE_ATRIBUTO_RECARGA)
				bono[id].recarga += e->absolute;
			else if (m->religion && e->attribute == EE_ATRIBUTO_CONVIERTE_SACERDOTES)
				bono[id].convierte |= EE_SK_CONVIERTE_RELIGIOSOS;
			else if (m->religion && e->attribute == EE_ATRIBUTO_CONVIERTE_EDIFICIOS)
				bono[id].convierte |= EE_SK_CONVIERTE_EDIFICIOS;
			else if (es_de_recolectar(e->attribute))
				bono[id].recolecta[e->attribute - EE_ATTRIBUTE_GATHER_WOOD] += e->relative;
		}
	}
	if (cambia)
		pone_al_dia_la_vida(m, team);
}

/* La tecnologia queda investigada. Con `convertir`, lo que ya existe o esta en la cola
 * cambia de tipo; al empezar la partida no, para respetar lo que trae el escenario. */
void aplica_tech(ee_sk_match *m, int team, uint32_t tech_id, int convertir)
{
	unsigned char *suyas = m->researched + (size_t)team * m->researched_n;
	size_t i, k;

	if ((size_t)tech_id >= m->researched_n)
		return;
	suyas[tech_id] |= INVESTIGADA;
	aplica_atributos(m, team, ee_techtree_get(m->techtree, tech_id));
	for (i = 0; m->tablas && i < m->tablas->n_cambios; i++) {
		const cambio_tech *c = &m->tablas->cambios[i];

		if (c->tech != tech_id)
			continue;
		if (c->retira && (size_t)c->retira < m->researched_n)
			suyas[c->retira] |= RETIRADA;
		for (k = 0; convertir && k < m->n_entities; k++)
			if (m->entities[k].alive && m->entities[k].team == team &&
				m->entities[k].type_id == c->de)
				cambia_de_tipo(m, (int)k, c->a);
		/* y la muralla a la que volveria una puerta en obras */
		for (k = 0; convertir && k < m->n_entities; k++)
			if (m->entities[k].alive && m->entities[k].team == team &&
				m->entities[k].antes_tipo == c->de)
				m->entities[k].antes_tipo = c->a;
		for (k = 0; convertir && k < m->n_colas; k++) {
			int j;

			for (j = 0; m->colas[k].equipo == team && j < m->colas[k].n; j++)
				if (m->colas[k].tipo[j] == c->de)
					m->colas[k].tipo[j] = c->a;
		}
	}
	/* con un transporte mejor, los mercantes tambien son mas duros */
	for (k = 0; convertir && k < m->n_entities; k++)
		if (m->entities[k].alive && m->entities[k].team == team &&
			ee_sk_is_merchant(&m->entities[k]))
			cambia_de_tipo(m, (int)k, EE_SK_MERCHANT_ID);
}

void aplica_poder(ee_sk_match *m, int team, uint32_t tech_id)
{
	if (tech_id && m->researched)
		aplica_tech(m, team, tech_id, 0);
}

/* Quien empieza en una epoca trae hechas las mejoras que sustituyen unidades y
 * murallas hasta ella, incluida la suya: si no, saldria con garrotes en la epoca
 * digital. Las demas tecnologias hay que pagarlas. Suposicion. */
static void mejoras_de_partida(ee_sk_match *m, int team)
{
	size_t i;

	for (i = 0; m->researched && i < m->techtree->n_nodes; i++) {
		const ee_tech_node *n = &m->techtree->nodes[i];

		if (n->tech_type == EE_TECH_TYPE_UPGRADE && n->start_epoch <= m->epoch[team] &&
			fila_util(m->techtree, n, REQUISITOS))
			aplica_tech(m, team, n->tech_id, 0);
	}
}

void ee_sk_reset(ee_sk_match *m)
{
	int team, i;

	if (!m)
		return;
	for (team = 0; team < m->n_jugadores; team++) {
		for (i = 0; i < 7; i++)
			m->stock[team][i] = reservas_iniciales[i];
		/* la partida empieza sin tecnologias investigadas */
		m->research_len[team] = 0;
		m->research_left[team] = 0.0f;
		memset(&m->avance[team], 0, sizeof m->avance[team]);
		m->avances[team] = m->edificios_nuevos[team] = 0;
		/* el historial de capital se vuelve a medir desde el primer paso */
		m->tuvo_capital[team] = 0;
		m->tuvo_unidades[team] = 0;
	}
	/* el resumen del final cuenta desde aqui, con las unidades que ya hay */
	memset(m->creadas, 0, sizeof m->creadas);
	memset(m->perdidas, 0, sizeof m->perdidas);
	memset(m->construidos, 0, sizeof m->construidos);
	memset(m->derribados, 0, sizeof m->derribados);
	memset(m->investigadas, 0, sizeof m->investigadas);
	memset(m->recogido, 0, sizeof m->recogido);
	memset(m->historia, 0, sizeof m->historia);
	m->historia_n = 0;
	m->historia_cada = 0.0f;
	for (i = 0; i < (int)m->n_entities; i++)
		if (m->entities[i].alive && !m->entities[i].building)
			m->creadas[m->entities[i].team]++;
	m->n_colas = 0;
	ee_mejoras_libera(&m->mejoras);
	m->result = 0;
	m->ticks = 0;
	m->time = 0.0f;
	m->misiles.n = 0;
	m->n_estallidos = 0;
	religion_empieza(m);
	for (team = 0; team < EE_SK_TEAMS; team++) {
		ee_sk_ia *ia = &m->ia[team];
		int automatico = ia->automatico, caracter = ia->caracter;

		memset(ia, 0, sizeof *ia);
		ia->automatico = automatico;
		ia->caracter = caracter;
		ia->explorador = -1;
		/* que no piensen todos en el mismo paso */
		ia->timer = team > 1 ? 0.12f * (float)(team - 1) : 0.0f;
	}
	/* quien haya caido en la partida anterior vuelve a contar */
	for (team = 0; team < m->n_jugadores; team++)
		ee_alianzas_ocupa(&m->alianzas, team, 1);
	m->alianzas.hora = 0.0f;
	m->alianzas.n_avisos = 0;
	if (m->researched)
		memset(m->researched, 0, m->researched_n * EE_SK_TEAMS);
	for (team = 0; m->tablas && team < m->n_jugadores; team++)
		memset(m->tablas->bono[team], 0, m->tablas->n_objetos * sizeof **m->tablas->bono);
	m->cura_dt = 0.0f;
	for (team = 0; team < m->n_jugadores; team++)
		mejoras_de_partida(m, team);
	civ_empieza(m);
	ee_sk_walls_refresh(m);
}

/* 1 si el equipo podria construir ahora un edificio que entrena la unidad. */
static int hay_donde(const ee_sk_match *m, int team, uint32_t unidad)
{
	size_t i, n;
	const ee_sk_rule *r = tabla_reglas(m, &n);

	for (i = 0; i < n; i++)
		if (r[i].building && r[i].build_time > 0.0f && !r[i].muro &&
			ee_sk_trains(m, r[i].object_id, unidad) && ee_sk_available(m, team, r[i].object_id))
			return 1;
	return 0;
}

unsigned ee_sk_epochs_with_troops(const ee_economy_db *economy, const ee_techtree_db *tree)
{
	uint32_t ids[EE_SK_ROSTER_MAX];
	ee_sk_match m;
	unsigned e, con_tropas = 0;
	size_t i, n;

	ee_sk_init(&m, economy, 1.0f, 1.0f, 1.0f);
	if (tree)
		ee_sk_set_techtree(&m, tree);
	n = ee_sk_roster(&m, ids, EE_SK_ROSTER_MAX);
	for (e = 0; economy && e < economy->n_epochs; e++) {
		m.epoch[0] = e;
		ee_sk_reset(&m);
		for (i = 0; i < n && !(con_tropas & (1u << e)); i++) {
			ee_sk_stats stats;

			ee_sk_stats_of(&m, ids[i], 0, &stats);
			if (ids[i] != EE_SK_CITIZEN_ID && stats.attack > 0.0f &&
				ee_sk_available(&m, 0, ids[i]) && hay_donde(&m, 0, ids[i]))
				con_tropas |= 1u << e;
		}
	}
	ee_sk_free(&m);
	return con_tropas;
}

void ee_sk_start(ee_sk_match *m)
{
	int team;

	if (!m)
		return;
	for (team = 0; team < m->n_jugadores; team++)
		ee_sk_start_team(m, team);
	ee_sk_reset(m);
}

/* ------------------------------------------------------------------ ordenes */

/* 1 si el equipo tiene su capital viva. El hueco de una capital muerta se
 * recicla, asi que no basta con mirar que la entidad este viva. */
int tiene_capital(const ee_sk_match *m, int team)
{
	const ee_sk_entity *c;

	if (!m || team < 0 || team >= m->n_jugadores || m->capital[team] < 0 ||
		(size_t)m->capital[team] >= m->n_entities)
		return 0;
	c = &m->entities[m->capital[team]];
	return c->alive && c->building && c->team == team;
}

float limita(float v, float maximo)
{
	if (v < 0.0f)
		return 0.0f;
	if (v > maximo)
		return maximo;
	return v;
}

/* De la rejilla del mapa al marco del juego, en celdas. */
void al_marco(const ee_sk_match *m, float x, float y, float *a, float *b)
{
	*a = x - y + m->height + 0.5f;
	*b = x + y + 0.5f;
}

void del_marco(const ee_sk_match *m, float a, float b, float *x, float *y)
{
	*x = limita((a + b - m->height - 1.0f) * 0.5f, m->width);
	*y = limita((b - a + m->height) * 0.5f, m->height);
}

/* --------------------------------------------------------------- por donde */

/* Busquedas de camino por paso: quien no llega a tiempo espera al siguiente. */
#define EE_SK_BUSQUEDAS 1500
#define EE_SK_BUSQUEDA_CARA 10

/* Clase de camino EE_ANDA_* de la unidad, o -1 si vuela. */
int clase_de(const ee_sk_match *m, const ee_sk_entity *e)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, e->type_id) : NULL;

	if (e->aire)
		return -1;
	if (e->type_id == EE_SK_SAS_ID && ee_sk_civ_power(m, e->team, EE_CIV_PODER_SAS))
		return EE_ANDA_NADA + e->team;
	switch (o ? o->family : 0) {
	/* submarinos, fragatas y transportes, acorazados, galeras y portaaviones */
	case 7: case 9: case 21: case 47: case 50:
		return EE_ANDA_MAR;
	case EE_FAMILIA_NAVE: case EE_FAMILIA_CORBETA:
		return EE_ANDA_ESPACIO;
	default:
		return EE_ANDA_TIERRA + e->team;
	}
}

int ee_sk_is_ship(const ee_sk_match *m, const ee_sk_entity *e)
{
	return m && !e->building && clase_de(m, e) == EE_ANDA_MAR;
}

int ee_sk_is_spaceship(const ee_sk_match *m, const ee_sk_entity *e)
{
	return m && !e->building && clase_de(m, e) == EE_ANDA_ESPACIO;
}

int ee_sk_is_vessel(const ee_sk_match *m, const ee_sk_entity *e)
{
	int clase = !m || e->building ? EE_ANDA_NADA : clase_de(m, e);

	return clase == EE_ANDA_MAR || clase == EE_ANDA_ESPACIO;
}

/* Lo que mide de largo un barco, en celdas: medido en los modelos del juego base y de la
 * expansion con la escala de unidades de fabrica. Los que no estan miden 1,1 o menos. */
static float eslora(uint32_t type_id)
{
	switch (type_id) {
	case 126: /* portaaviones */
		return 3.5f;
	case 127: /* portaaviones Nexus */
		return 2.35f;
	case 198: case 241: /* galeras de bronce y bizantina */
		return 2.25f;
	case 57: case 309: case 381: /* galeones imperial y real, crucero Sagitario */
		return 1.25f;
	default:
		return 1.1f;
	}
}

/* La misma, pudiendo pasar entre los edificios propios. */
int clase_apretada(int clase)
{
	return clase < EE_ANDA_APRETADO ? clase - EE_ANDA_TIERRA + EE_ANDA_APRETADO : clase;
}

/* La de quien va a atacar: pasa por lo que se puede echar abajo. */
static int clase_asalto(int clase)
{
	return clase < EE_ANDA_APRETADO ? EE_ANDA_ASALTO : clase;
}

int ee_sk_is_farm(uint32_t type_id)
{
	return type_id == EE_SK_FARM_ID || type_id == EE_SK_ROBOT_FARM_ID;
}

float ee_sk_robot_farm_rate(const ee_sk_match *m, int team)
{
	return m->economy ? ee_sk_gather_rate(m, team, EE_SK_CITIZEN_ID, EE_SK_FARM_ID) : 0.0f;
}

/* 1 si el edificio terminado corta el paso, por su familia en dbfamily.dat. Las
 * granjas, las pistas, las minas, las banderas y los objetos invisibles que los
 * escenarios usan de marca no estorban; el 719 (877 en la expansion) es uno invisible
 * que justamente sirve para cortar el paso. */
static int estorba(const ee_sk_match *m, const ee_sk_entity *e)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, e->type_id) : NULL;

	if (ee_sk_is_farm(e->type_id))
		return 0; /* es de la misma familia, pero no echa a quien tenga encima */
	if (!o)
		return 1;
	return o->family == 3 || o->family == 37 || o->family == 44 || o->family == 46 ||
		o->family == 59 || e->type_id == EE_SK_INVISIBLE_ID || e->type_id == EE_SK_INVISIBLE_AOC_ID;
}

/* Primera y ultima celda de la huella de `lado` celdas centrada en (x, y). */
static void celdas_huella(const ee_sk_match *m, float x, float y, int lado, int desde[2],
		int hasta[2])
{
	float a, b;

	al_marco(m, x, y, &a, &b);
	desde[0] = (int)floorf(a - 0.5f * (float)lado + 0.5f);
	desde[1] = (int)floorf(b - 0.5f * (float)lado + 0.5f);
	hasta[0] = desde[0] + lado - 1;
	hasta[1] = desde[1] + lado - 1;
}

/* Comida de una granja si los datos no la dicen: como la de una mina. */
#define EE_SK_GRANJA_COMIDA 300000.0f

/* Pone al dia las fuentes de las granjas: cada una terminada tiene la suya, y la de la que ya
 * no esta se queda vacia para la siguiente. */
static void repasa_granjas(ee_sk_match *m)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, EE_SK_FARM_ID) : NULL;
	size_t i;

	for (i = 0; i < m->granjas.n; i++) {
		const ee_granja_lazo *lazo = &m->granjas.lazos[i];
		const ee_sk_entity *e = lazo->granja >= 0 ? &m->entities[lazo->granja] : NULL;

		if (!e || (e->alive && e->type_id == EE_SK_FARM_ID && !e->under_construction &&
			e->source == lazo->fuente))
			continue;
		m->sources[lazo->fuente].remaining = 0.0f;
		(void)ee_granjas_quita(&m->granjas, lazo->granja);
	}
	for (i = 0; i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];
		float comida = o && o->resource_amount > 0.0f ? o->resource_amount : EE_SK_GRANJA_COMIDA;
		unsigned trae = m->source_mask;
		int fuente;

		if (e->alive && e->type_id == EE_SK_ROBOT_FARM_ID)
			e->source = -1; /* nadie la trabaja */
		if (!e->alive || e->type_id != EE_SK_FARM_ID || e->under_construction || e->source >= 0)
			continue;
		fuente = ee_granjas_reutiliza(&m->granjas);
		if (fuente >= 0 && ee_sk_source_workers(m, fuente) > 0)
			fuente = -1; /* alguien vuelve a ella con lo ultimo que saco */
		if (fuente < 0)
			fuente = ee_sk_add_source(m, EE_SK_FARM_ID, EE_RESOURCE_FOOD, e->x, e->y, comida);
		m->source_mask = trae; /* no la trae el mapa: la capital sigue dando su racion */
		if (fuente < 0)
			continue;
		m->sources[fuente].x = e->x;
		m->sources[fuente].y = e->y;
		m->sources[fuente].initial = m->sources[fuente].remaining = comida;
		m->sources[fuente].dueno = e->team;
		ee_granjas_une(&m->granjas, fuente, (int)i);
		e->source = fuente;
	}
}

/* Rehace por donde se puede pasar. Una obra sin terminar no corta el paso y de una
 * puerta solo se cruzan las tres celdas de en medio; los postes son muralla. */
static void rehace_caminos(ee_sk_match *m)
{
	int lado = (int)(m->width + m->height) + 2, cx, cy;
	unsigned nadan = 0;
	size_t i;

	m->estorbos_cambio = 0;
	repasa_granjas(m);
	if (!m->caminos) {
		m->caminos = ee_paths_new(lado);
		for (cy = 0; cy < lado; cy++)
			for (cx = 0; cx < lado; cx++) {
				float x = ((float)cx + (float)cy - m->height) * 0.5f;
				float y = ((float)cy - (float)cx + m->height) * 0.5f;
				int suelo;

				if (x < 0.0f || y < 0.0f || x > m->width || y > m->height)
					continue;
				suelo = m->suelo ? m->suelo(m->suelo_datos, x, y) : EE_SK_SUELO_TIERRA;
				ee_paths_ground(m->caminos, cx, cy, suelo == EE_SK_SUELO_AGUA ? EE_PASO_AGUA :
					suelo == EE_SK_SUELO_ESPACIO ? EE_PASO_ESPACIO :
					suelo == EE_SK_SUELO_RISCO ? EE_PASO_RISCO : EE_PASO_TIERRA);
			}
	}
	ee_paths_players(m->caminos, m->n_jugadores);
	for (cx = 0; cx < m->n_jugadores; cx++)
		nadan |= ee_sk_civ_power(m, cx, EE_CIV_PODER_SAS) ? 1u << cx : 0u;
	ee_paths_swim(m->caminos, nadan);
	for (cx = 0; cx < m->n_jugadores; cx++)
		ee_paths_pass(m->caminos, cx, m->alianzas.pasan[cx]);
	ee_paths_clear(m->caminos);
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		int desde[2], hasta[2], paso;

		if (!e->alive || !e->building || e->under_construction || e->ausente > 0.0f ||
			(!e->muro && !estorba(m, e)))
			continue;
		celdas_huella(m, e->x, e->y, (int)lado_huella(m, e->type_id), desde, hasta);
		if (e->muro)
			paso = e->muro == EE_SK_PUERTA && e->puerta != 1 && e->puerta != EE_PUERTA_CELDAS &&
				!e->bloqueada ?
				EE_PASO_PUERTA + e->team : EE_PASO_MURO;
		else
			paso = e->type_id == EE_SK_INVISIBLE_ID || e->type_id == EE_SK_INVISIBLE_AOC_ID ?
				EE_PASO_CERRADO : EE_PASO_EDIFICIO + e->team;
		/* lo que se levanta en el agua o en el espacio no los cambia */
		for (cy = desde[1]; cy <= hasta[1]; cy++)
			for (cx = desde[0]; cx <= hasta[0]; cx++) {
				int celda = ee_paths_cell(m->caminos, (float)cx + 0.5f, (float)cy + 0.5f);

				if (celda >= 0 && ee_paths_type(m->caminos, celda) >= EE_PASO_TIERRA &&
					ee_paths_type(m->caminos, celda) != EE_PASO_AGUA &&
					ee_paths_type(m->caminos, celda) != EE_PASO_ESPACIO)
					ee_paths_set(m->caminos, cx, cy, paso);
			}
	}
	if (ee_paths_ready(m->caminos))
		m->caminos_version++;
}

void ee_sk_set_ground(ee_sk_match *m, int (*suelo)(const void *datos, float x, float y),
		const void *datos)
{
	if (!m)
		return;
	m->suelo = suelo;
	m->suelo_datos = datos;
	ee_paths_free(m->caminos);
	m->caminos = NULL;
	m->estorbos_cambio = 1;
	m->caminos_version++;
}

/* Celda libre pegada a la huella de `lado` celdas centrada en (hx, hy), de esa zona y
 * la mas cercana a (a, b) del marco del juego; -1 si no hay. */
static int junto_a_huella(const ee_sk_match *m, int clase, int zona, int lado, float hx, float hy,
		float a, float b)
{
	int desde[2], hasta[2], cx, cy, mejor = -1;
	float mejor_d = 0.0f;

	celdas_huella(m, hx, hy, lado, desde, hasta);
	for (cy = desde[1] - 1; cy <= hasta[1] + 1; cy++)
		for (cx = desde[0] - 1; cx <= hasta[0] + 1;
			cx += cy < desde[1] || cy > hasta[1] || cx > hasta[0] ? 1 : lado + 1) {
			float x = (float)cx + 0.5f, y = (float)cy + 0.5f;
			float d = (x - a) * (x - a) + (y - b) * (y - b);
			int celda;

			if (mejor >= 0 && d >= mejor_d)
				continue;
			celda = ee_paths_cell(m->caminos, x, y);
			if (celda < 0 || ee_paths_zone(m->caminos, clase, celda) != zona)
				continue;
			mejor = celda;
			mejor_d = d;
		}
	return mejor;
}

static int junto_a(const ee_sk_match *m, int clase, int zona, int indice, float a, float b)
{
	const ee_sk_entity *o = &m->entities[indice];

	return junto_a_huella(m, clase, zona, (int)lado_huella(m, o->type_id), o->x, o->y, a, b);
}

/* 1 si `e` puede ir andando hasta (x, y), o hasta `cerca` celdas de alli. */
static int llega_a(const ee_sk_match *m, const ee_sk_entity *e, int clase, float x, float y,
		int cerca)
{
	float a, b;
	int zona;

	if (!m->caminos)
		return 1;
	al_marco(m, e->x, e->y, &a, &b);
	zona = ee_paths_zone(m->caminos, clase, ee_paths_cell(m->caminos, a, b));
	if (!zona)
		return 1; /* esta donde no se puede estar: primero tendra que salir */
	al_marco(m, x, y, &a, &b);
	return ee_paths_zone(m->caminos, clase, ee_paths_cell(m->caminos, a, b)) == zona ||
		(cerca > 0 && ee_paths_near(m->caminos, clase, zona, cerca, a, b) >= 0);
}

/* Celdas de radio en las que queda a tiro de un sitio quien alcanza `range`. */
int celdas_a_tiro(float range)
{
	int n = (int)(range / EE_SK_CELDA_JUEGO - 0.75f);

	return n > 0 ? n : 0;
}

/* 1 si `e` puede ponerse al lado de su edificio `indice`. */
int llega_a_edificio(const ee_sk_match *m, const ee_sk_entity *e, int indice)
{
	int clase = clase_de(m, e), zona;
	float a, b;

	if (clase < 0 || !m->caminos)
		return 1;
	clase = clase_apretada(clase);
	al_marco(m, e->x, e->y, &a, &b);
	zona = ee_paths_zone(m->caminos, clase, ee_paths_cell(m->caminos, a, b));
	return !zona || junto_a(m, clase, zona, indice, a, b) >= 0;
}

/* 1 si `e` puede trabajar en esa fuente. */
int llega_a_fuente(const ee_sk_match *m, const ee_sk_entity *e, const ee_sk_source *s)
{
	int clase = clase_de(m, e);

	return clase < 0 || llega_a(m, e, clase_apretada(clase), s->x, s->y, 2);
}

int ee_sk_reaches(const ee_sk_match *m, const ee_sk_entity *e, int indice)
{
	const ee_sk_entity *o = &m->entities[indice];
	int clase = clase_de(m, e), cerca;
	ee_sk_stats stats;

	if (clase < 0 || !m->caminos)
		return 1;
	if (llega_a(m, e, clase_asalto(clase), o->x, o->y, 0))
		return 1;
	ee_sk_stats_team(m, e->team, e->type_id, 0, &stats);
	cerca = celdas_a_tiro(stats.range);
	if (o->building) {
		float a, b;
		int zona;

		/* un puerto esta en el agua: basta con llegar a su lado */
		al_marco(m, e->x, e->y, &a, &b);
		zona = ee_paths_zone(m->caminos, clase_asalto(clase), ee_paths_cell(m->caminos, a, b));
		if (zona && junto_a(m, clase_asalto(clase), zona, indice, a, b) >= 0)
			return 1;
		cerca += (int)lado_huella(m, o->type_id) / 2;
	}
	return llega_a(m, e, clase_asalto(clase), o->x, o->y, cerca);
}


/* A donde se puede ir de verdad para llegar a la celda `meta` o al lado del edificio
 * `edificio` (o -1): deja en `e` la celda y la clase con la que se va. `radio` son las
 * celdas de alrededor que tambien valen. Con `asalto`, si no hay otra manera se va
 * derecho, a echar abajo lo que se encuentre. */
static void busca_destino(const ee_sk_match *m, ee_sk_entity *e, int clase, int salida, int meta,
		int edificio, int radio, int asalto)
{
	const ee_paths *p = m->caminos;
	int apretada = clase_apretada(clase), elegida = clase, fin = -1;
	int zona = ee_paths_zone(p, clase, salida), zona_apretada = ee_paths_zone(p, apretada, salida);
	float a, b, ma, mb;

	al_marco(m, e->x, e->y, &a, &b);
	ee_paths_center(p, meta, &ma, &mb);
	if (edificio >= 0) {
		if (zona)
			fin = junto_a(m, clase, zona, edificio, a, b);
		if (fin < 0) {
			elegida = apretada;
			fin = junto_a(m, apretada, zona_apretada, edificio, a, b);
		}
		if (radio > 0)
			radio += (int)lado_huella(m, m->entities[edificio].type_id) / 2;
	} else if (zona && ee_paths_zone(p, clase, meta) == zona) {
		fin = meta;
	} else if (ee_paths_zone(p, clase, meta) &&
		ee_paths_zone(p, apretada, meta) == zona_apretada) {
		elegida = apretada;
		fin = meta;
	}
	if (fin < 0 && zona) {
		elegida = clase;
		fin = ee_paths_near(p, clase, zona, radio, ma, mb);
	}
	if (fin < 0) {
		elegida = apretada;
		fin = ee_paths_near(p, apretada, zona_apretada, radio, ma, mb);
	}
	if (fin < 0 && asalto && clase < EE_ANDA_APRETADO &&
		ee_paths_zone(p, EE_ANDA_ASALTO, meta) == ee_paths_zone(p, EE_ANDA_ASALTO, salida)) {
		elegida = EE_ANDA_ASALTO;
		fin = meta;
	}
	e->ruta_fin = fin;
	e->ruta_clase = elegida;
	e->ruta_vale = 0;
}

/* Avanza `paso` hacia (x, y) sin mirar si algo lo corta. 1 si ha llegado. */
static int avanza(ee_sk_match *m, ee_sk_entity *e, float x, float y, float paso)
{
	float dx = x - e->x, dy = y - e->y, d = sqrtf(dx * dx + dy * dy);
	float x0 = e->x, y0 = e->y;
	int llega = d <= paso || d < 0.001f;

	if (llega) {
		e->x = x;
		e->y = y;
	} else {
		e->x = limita(e->x + dx * paso / d, (float)m->width);
		e->y = limita(e->y + dy * paso / d, (float)m->height);
	}
	/* anda si ha cambiado de sitio en este paso */
	if (e->x != x0 || e->y != y0) {
		e->moving = 1;
		gira(e, dx, dy);
	}
	return llega;
}

/* Un paso por el camino hacia (x, y) o, si `edificio` no es -1, hacia la pared de ese
 * edificio. `radio` y `asalto` son los de busca_destino. Quien esta donde no se puede
 * estar (le han hecho un edificio encima, o lo ha puesto ahi el escenario) sale antes a
 * la celda libre mas cercana. */
int camina(ee_sk_match *m, ee_sk_entity *e, float x, float y, int edificio, int radio,
		int asalto, float paso)
{
	int clase = clase_de(m, e), salida, clave, meta, zona, exacta, pisa, celda;
	float a0, b0, a1, b1, fx, fy, tx, ty, x0 = e->x, y0 = e->y, dx, dy;

	if (edificio >= 0) {
		x = m->entities[edificio].x;
		y = m->entities[edificio].y;
	}
	if (clase < 0 || !m->caminos)
		return avanza(m, e, x, y, paso) ? EE_SK_PASO_LLEGA : EE_SK_PASO_SIGUE;
	al_marco(m, e->x, e->y, &a0, &b0);
	al_marco(m, x, y, &a1, &b1);
	salida = ee_paths_cell(m->caminos, a0, b0);
	meta = ee_paths_cell(m->caminos, a1, b1);
	if (salida < 0 || meta < 0)
		return EE_SK_PASO_NO;
	if (!ee_paths_zone(m->caminos, clase_apretada(clase), salida)) {
		celda = ee_paths_near(m->caminos, clase, 0, EE_SK_RADIO_LIBRE, a0, b0);
		if (celda < 0)
			return EE_SK_PASO_NO;
		ee_paths_center(m->caminos, celda, &a1, &b1);
		del_marco(m, a1, b1, &tx, &ty);
		(void)avanza(m, e, tx, ty, paso);
		e->ruta_meta = 0;
		return EE_SK_PASO_SIGUE;
	}
	clave = edificio >= 0 ? -2 - edificio : meta + 1;
	if (e->ruta_meta != clave || e->ruta_version != m->caminos_version) {
		if (m->busquedas > 0) {
			m->busquedas--;
			busca_destino(m, e, clase, salida, meta, edificio, radio, asalto);
			e->ruta_meta = clave;
			e->ruta_version = m->caminos_version;
		} else if (e->ruta_meta != clave) {
			return EE_SK_PASO_SIGUE;
		}
	}
	if (e->ruta_fin < 0)
		return EE_SK_PASO_NO;
	exacta = edificio < 0 && e->ruta_fin == meta;
	fx = x;
	fy = y;
	if (!exacta) {
		ee_paths_center(m->caminos, e->ruta_fin, &a1, &b1);
		del_marco(m, a1, b1, &fx, &fy);
	}
	dx = fx - e->x;
	dy = fy - e->y;
	if (dx * dx + dy * dy < 1.0e-6f)
		return EE_SK_PASO_LLEGA;
	dx = e->ruta_x - e->x;
	dy = e->ruta_y - e->y;
	if (e->ruta_vale == 1 && dx * dx + dy * dy < 1.0e-6f)
		e->ruta_vale = 0;
	zona = ee_paths_zone(m->caminos, clase, salida);
	if (!e->ruta_vale) {
		if (m->busquedas <= 0)
			return EE_SK_PASO_SIGUE;
		/* ya ha salido de entre sus edificios */
		if (zona && e->ruta_clase != EE_ANDA_ASALTO &&
			zona == ee_paths_zone(m->caminos, clase, e->ruta_fin))
			e->ruta_clase = clase;
		if (ee_paths_line(m->caminos, clase, a0, b0, a1, b1, NULL)) {
			m->busquedas--;
			e->ruta_vale = 2;
		} else {
			float a, b;

			m->busquedas -= EE_SK_BUSQUEDA_CARA;
			if (!ee_paths_next(m->caminos, e->ruta_clase, clase, a0, b0, a1, b1, &a, &b)) {
				e->ruta_fin = -1;
				return EE_SK_PASO_NO;
			}
			del_marco(m, a, b, &e->ruta_x, &e->ruta_y);
			e->ruta_vale = 1;
		}
	}
	tx = e->ruta_vale == 2 ? fx : e->ruta_x;
	ty = e->ruta_vale == 2 ? fy : e->ruta_y;
	(void)avanza(m, e, tx, ty, paso);
	al_marco(m, e->x, e->y, &a1, &b1);
	celda = ee_paths_cell(m->caminos, a1, b1);
	pisa = e->ruta_clase == EE_ANDA_ASALTO ? clase_apretada(clase) : e->ruta_clase;
	if (celda == salida || ee_paths_step(m->caminos, pisa, a0, b0, a1, b1, &celda))
		return EE_SK_PASO_SIGUE;
	e->x = x0;
	e->y = y0;
	e->moving = 0;
	if (e->ruta_clase == EE_ANDA_ASALTO) {
		e->ruta_corte = celda;
		return EE_SK_PASO_NO;
	}
	/* el redondeo, o un empujon, roza una esquina: se aparta hacia el centro de su
	 * celda y vuelve a mirar */
	ee_paths_center(m->caminos, salida, &a1, &b1);
	del_marco(m, a1, b1, &tx, &ty);
	(void)avanza(m, e, tx, ty, paso);
	e->ruta_vale = 0;
	return EE_SK_PASO_SIGUE;
}

/* Una unidad nueva no puede salir dentro de un edificio ni en el agua: va a la celda
 * libre mas cercana, de esa zona si no es 0. */
static void sale_a_terreno_libre(const ee_sk_match *m, ee_sk_entity *e, int zona)
{
	int clase = clase_de(m, e), celda;
	float a, b;

	if (clase < 0 || !m->caminos)
		return;
	al_marco(m, e->x, e->y, &a, &b);
	celda = ee_paths_zone(m->caminos, clase, ee_paths_cell(m->caminos, a, b));
	if (celda && (!zona || celda == zona))
		return;
	celda = ee_paths_near(m->caminos, clase, zona, EE_SK_RADIO_LIBRE, a, b);
	if (celda < 0)
		return;
	ee_paths_center(m->caminos, celda, &a, &b);
	del_marco(m, a, b, &e->x, &e->y);
	e->goal_x = e->x;
	e->goal_y = e->y;
}

void ee_sk_salida(const ee_sk_match *m, int team, float *x, float *y)
{
	float salida[EE_SK_TEAMS][2];
	int bando[EE_SK_TEAMS], j, k;

	*x = m->width * (team == 0 ? 0.25f : 0.75f);
	*y = m->height * 0.5f;
	if (m->n_jugadores <= 2)
		return;
	/* el bando de cada uno, por su primer aliado */
	for (j = 0; j < m->n_jugadores; j++) {
		for (k = 0; k < j && !ee_sk_aliados(m, j, k); k++)
			;
		bando[j] = k + 1;
	}
	if (ee_salidas(m->width, m->height, bando, m->n_jugadores, m->giro, salida) == 0) {
		*x = salida[team][0];
		*y = salida[team][1];
	}
}

void ee_sk_start_team(ee_sk_match *m, int team)
{
	float base_x, base_y, a, b;
	int i, zona, clase = EE_ANDA_TIERRA + team;

	if (!m || team < 0 || team >= m->n_jugadores)
		return;
	ee_sk_salida(m, team, &base_x, &base_y);
	/* la capital tampoco se monta en lo que ya haya ni sale en el mar: si cerca
	 * no hay sitio se busca en todo el mapa y, si tampoco, se queda donde estaba */
	if (ee_sk_find_site(m, EE_SK_CAPITAL_ID, 0, EE_SK_RADIO_CAPITAL, &base_x, &base_y) != 0 &&
		ee_sk_find_site(m, EE_SK_CAPITAL_ID, 0, m->width + m->height, &base_x, &base_y) != 0)
		ee_sk_snap_site(m, EE_SK_CAPITAL_ID, &base_x, &base_y);
	i = ee_sk_spawn(m, EE_SK_CAPITAL_ID, team, base_x, base_y);
	if (i >= 0)
		m->capital[team] = i;
	/* los ciudadanos empiezan en la tierra firme de la capital */
	rehace_caminos(m);
	al_marco(m, base_x, base_y, &a, &b);
	zona = ee_paths_zone(m->caminos, clase, ee_paths_near(m->caminos, clase, 0,
		EE_SK_RADIO_LIBRE, a, b));
	for (i = 0; i < EE_SK_START_CITIZENS; i++) {
		float dx = (float)(i % 2 ? 1 : -1) * (1.5f + 0.8f * (float)(i / 2));
		float dy = (float)(i / 2) * 1.6f - 0.8f;
		int quien = ee_sk_spawn(m, EE_SK_CITIZEN_ID, team, base_x + dx, base_y + dy);

		if (quien >= 0)
			sale_a_terreno_libre(m, &m->entities[quien], zona);
	}
}

/* El camino normal: si no se puede llegar, hasta la celda libre mas cercana. */
int mueve(ee_sk_match *m, ee_sk_entity *e, float tx, float ty, float speed, float dt)
{
	return camina(m, e, tx, ty, -1, EE_SK_RADIO_LIBRE, 0, speed * dt);
}

/* Hasta la pared de un edificio propio. */
int va_a_edificio(ee_sk_match *m, ee_sk_entity *e, int edificio, float speed, float dt)
{
	return camina(m, e, 0.0f, 0.0f, edificio, 0, 0, speed * dt);
}

/* Sitio de la unidad `i` de `n` alrededor de (x, y): filas y columnas casi iguales, con
 * la ultima fila centrada y `hueco` celdas entre una y otra. */
void formacion(float x, float y, size_t i, size_t n, float hueco, float *gx, float *gy)
{
	size_t columnas = 1, filas, en_esta;

	while (columnas * columnas < n)
		columnas++;
	filas = (n + columnas - 1) / columnas;
	en_esta = i / columnas + 1 < filas ? columnas : n - (filas - 1) * columnas;
	*gx = x + ((float)(i % columnas) - (float)(en_esta - 1) * 0.5f) * hueco;
	*gy = y + ((float)(i / columnas) - (float)(filas - 1) * 0.5f) * hueco;
}

/* 1 si el avion vuelve a repostar: no obedece hasta que se pose. */
static int sin_combustible(const ee_sk_entity *e)
{
	return e->aire == EE_AIR_PLANE && e->altura > 0.0f && e->base != -1 &&
		e->combustible <= 0.0f;
}

/* La unidad `i` de la orden si puede moverse, o NULL. */
ee_sk_entity *quien_se_mueve(ee_sk_match *m, int team, const int *sel, size_t i)
{
	ee_sk_entity *e;

	if (sel[i] < 0 || (size_t)sel[i] >= m->n_entities)
		return NULL;
	e = &m->entities[sel[i]];
	return e->alive && e->team == team && !e->building && !ee_sk_aboard(e) &&
		!sin_combustible(e) && obedece(m, e) ? e : NULL;
}

static void marcha(ee_sk_match *m, int team, const int *sel, size_t n, float x, float y, int modo)
{
	size_t i, van = 0, puesto = 0;
	float hueco = EE_SK_FORMACION;

	if (!m || !sel)
		return;
	for (i = 0; i < n; i++) {
		const ee_sk_entity *e = quien_se_mueve(m, team, sel, i);

		van += e != NULL;
		if (e && ee_sk_is_vessel(m, e)) {
			float largo = eslora(e->type_id) * EE_SK_FORMACION_MAR;

			hueco = fmaxf(hueco, fmaxf(largo, EE_SK_FORMACION_MAR_MIN));
		}
	}
	for (i = 0; i < n; i++) {
		ee_sk_entity *e = quien_se_mueve(m, team, sel, i);
		float gx, gy;

		if (!e)
			continue;
		formacion(x, y, puesto++, van, hueco, &gx, &gy);
		e->pendiente = -1;
		e->state = EE_SK_MOVE;
		e->target = -1;
		e->source = -1;
		e->goal_x = limita(gx, (float)m->width);
		e->goal_y = limita(gy, (float)m->height);
		e->modo = modo;
		e->ronda_va = 0;
		e->ronda[0][0] = e->goal_x;
		e->ronda[0][1] = e->goal_y;
		e->ronda[1][0] = e->x;
		e->ronda[1][1] = e->y;
		e->sin_perseguir = 0.0f;
	}
}

void ee_sk_order_move(ee_sk_match *m, int team, const int *sel, size_t n, float x, float y)
{
	marcha(m, team, sel, n, x, y, EE_SK_MODO_DERECHO);
}

void ee_sk_order_attack_move(ee_sk_match *m, int team, const int *sel, size_t n, float x,
		float y)
{
	marcha(m, team, sel, n, x, y, EE_SK_MODO_ATACA);
}

void ee_sk_order_patrol(ee_sk_match *m, int team, const int *sel, size_t n, float x, float y)
{
	marcha(m, team, sel, n, x, y, EE_SK_MODO_PATRULLA);
}

/* Va, o vuelve, al extremo de la marcha que le toca. */
void sigue_la_marcha(ee_sk_entity *e)
{
	e->state = EE_SK_MOVE;
	e->target = -1;
	e->goal_x = e->ronda[e->ronda_va][0];
	e->goal_y = e->ronda[e->ronda_va][1];
}

/* Ha llegado a su destino, o todo lo cerca que se puede: el que patrulla da la vuelta,
 * salvo si los dos extremos resultan ser el mismo sitio, y los demas se paran. */
void acaba_marcha(ee_sk_entity *e)
{
	float dx = e->x - e->vuelta_x, dy = e->y - e->vuelta_y;

	if (e->modo == EE_SK_MODO_PATRULLA && (e->ronda_va == 0 || dx * dx + dy * dy > 0.25f)) {
		e->vuelta_x = e->x;
		e->vuelta_y = e->y;
		e->ronda_va = !e->ronda_va;
		sigue_la_marcha(e);
		return;
	}
	e->modo = EE_SK_MODO_DERECHO;
	e->state = EE_SK_IDLE;
	e->target = -1;
}

int ee_sk_source_workers(const ee_sk_match *m, int source)
{
	size_t i;
	int n = 0;

	for (i = 0; i < m->n_entities; i++)
		n += m->entities[i].alive && m->entities[i].state == EE_SK_GATHER &&
			m->entities[i].source == source;
	return n;
}

int es_granero(uint32_t type_id)
{
	return type_id == EE_SK_GRANARY_ID || type_id == EE_GRANERO_MEJORADO_ID;
}

int ee_sk_deposit_near(const ee_sk_match *m, const ee_sk_entity *e, uint32_t resource_type,
		float x, float y)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, e->type_id) : NULL;
	/* los barcos solo tienen ritmo de pesca y descargan en un muelle */
	int barco = o && !(o->gather_wood > 0.0f) && o->gather_hunt > 0.0f, mejor = -1;
	float mejor_d = 0.0f;
	size_t i;

	for (i = 0; i < cuantos(m, LISTA_EDIFICIOS); i++) {
		size_t quien = cual(m, LISTA_EDIFICIOS, i);
		const ee_sk_entity *d = &m->entities[quien];
		float dx = d->x - x, dy = d->y - y, d2 = dx * dx + dy * dy;
		int vale;

		if (!d->alive || d->team != e->team || !d->building || d->under_construction)
			continue;
		if (barco)
			vale = d->type_id == EE_SK_DOCK_ID;
		else
			vale = d->type_id == EE_SK_SETTLEMENT_ID || d->type_id == EE_SK_TOWN_CENTER_ID ||
				d->type_id == EE_SK_CAPITAL_ID ||
				(es_granero(d->type_id) && resource_type == EE_RESOURCE_FOOD);
		if (vale && (mejor < 0 || d2 < mejor_d) && llega_a_edificio(m, e, (int)quien)) {
			mejor = (int)quien;
			mejor_d = d2;
		}
	}
	return mejor;
}

/* Hasta donde busca otra fuente el que se queda sin la suya, en celdas. Los bancos de peces
 * estan mucho mas separados que los arboles. */
#define EE_SK_RADIO_OTRA 12.0f
#define EE_SK_RADIO_PESCA 40.0f

/* 1 si el equipo puede sacar algo de la fuente y queda sitio para otro. */
static int fuente_con_sitio(const ee_sk_match *m, int team, int source)
{
	const ee_sk_source *s = &m->sources[source];

	return (s->dueno < 0 || s->dueno == team) &&
		ee_sk_seen(m, team, s->x, s->y) != EE_SIN_EXPLORAR &&
		ee_sk_source_workers(m, source) < ee_sk_source_slots(m, team, source);
}

/* Fuente de ese recurso, o de cualquiera si es EE_RESOURCE_ALL, con sitio para `e` y la mas
 * cercana a (x, y); o -1. */
static int otra_fuente(const ee_sk_match *m, const ee_sk_entity *e, uint32_t resource_type,
		float x, float y)
{
	const ee_economy_object *o = ee_economy_get(m->economy, e->type_id);
	float radio = clase_de(m, e) == EE_ANDA_MAR ? EE_SK_RADIO_PESCA : EE_SK_RADIO_OTRA;
	float mejor_d = radio * radio;
	int mejor = -1, i;
	fuentes_zona cerca = fuentes_en(m, x - radio, y - radio, x + radio, y + radio);

	while ((i = fuentes_sigue(&cerca)) >= 0) {
		const ee_sk_source *s = &m->sources[i];
		float dx = s->x - x, dy = s->y - y, d2 = dx * dx + dy * dy;

		if (d2 > mejor_d || (d2 == mejor_d && (mejor < 0 || i > mejor)) ||
			(resource_type != EE_RESOURCE_ALL && s->resource_type != resource_type) ||
			!(s->remaining > 0.0f) || !ee_economy_can_gather(o, ee_economy_get(m->economy, s->object_id),
				m->epoch[e->team]) || !llega_a_fuente(m, e, s) ||
			!fuente_con_sitio(m, e->team, i))
			continue;
		mejor = i;
		mejor_d = d2;
	}
	return mejor;
}

/* Lo que carga un recolector: el dato del juego o, si falta, el del ciudadano. */
static float capacidad(const ee_sk_match *m, const ee_sk_entity *e)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, e->type_id) : NULL;

	return o && o->capacity > 0.0f ? o->capacity : 15.0f;
}

/* Puesto de `puestos` en el que no hay otro barco pescando de `source`, sea de quien sea, o
 * `si_no` si estan todos cogidos. */
static int puesto_de_pesca(const ee_sk_match *m, const ee_sk_entity *e, int source,
		const float (*puestos)[2], int si_no)
{
	const ee_sk_source *s = &m->sources[source];
	unsigned cogidos = 0;
	size_t i;
	int k;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *o = &m->entities[i];

		if (o == e || !o->alive || o->state != EE_SK_GATHER || o->source != source)
			continue;
		for (k = 0; k < EE_SK_POR_FUENTE; k++)
			if (fabsf(o->goal_x - s->x - EE_SK_PESCA_LEJOS * puestos[k][0]) < 0.05f &&
				fabsf(o->goal_y - s->y - EE_SK_PESCA_LEJOS * puestos[k][1]) < 0.05f)
				cogidos |= 1u << k;
	}
	for (k = 0; k < EE_SK_POR_FUENTE; k++)
		if (!(cogidos & 1u << k))
			return k;
	return si_no;
}

/* Pone a `e` a recolectar de `source`, en uno de los seis puestos que la rodean; los de mas,
 * con mineria avanzada, se ponen entre ellos.
 * Con la carga llena, o de otro recurso, pasa antes por el deposito. */
static void asigna_fuente(ee_sk_match *m, ee_sk_entity *e, int source)
{
	static const float puestos[EE_CIV_CUANTOS_MAX][2] = {
		{ 0.7f, 0.0f }, { -0.7f, 0.0f }, { 0.35f, 0.606f }, { -0.35f, -0.606f },
		{ -0.35f, 0.606f }, { 0.35f, -0.606f }, { 0.0f, 0.7f }, { 0.0f, -0.7f }
	};
	const ee_sk_source *s = &m->sources[source];
	int plazas = ee_sk_source_slots(m, e->team, source);
	int k = ee_sk_source_workers(m, source) %
		(plazas > EE_SK_POR_FUENTE ? plazas : EE_SK_POR_FUENTE);
	/* en su granja cabe uno solo, y trabaja dentro */
	float cerca = s->dueno < 0 ? 1.0f : 0.4f;
	float gx, gy;

	if (ee_sk_is_vessel(m, e)) {
		/* los barcos, mas lejos y cada uno en un puesto que no tenga otro */
		cerca = EE_SK_PESCA_LEJOS;
		k = puesto_de_pesca(m, e, source, puestos, k);
	}
	gx = s->x + cerca * puestos[k][0];
	gy = s->y + cerca * puestos[k][1];
	e->state = EE_SK_GATHER;
	e->modo = EE_SK_MODO_DERECHO;
	e->target = -1;
	e->source = source;
	e->goal_x = limita(gx, (float)m->width);
	e->goal_y = limita(gy, (float)m->height);
	e->de_vuelta = e->carga > 0.0f &&
		(e->carga_tipo != s->resource_type || e->carga >= capacidad(m, e));
}

void ee_sk_order_gather(ee_sk_match *m, int team, const int *sel, size_t n, int source)
{
	size_t i;

	if (!m || !sel || source < 0 || (size_t)source >= m->n_sources)
		return;
	/* los que ya estaban en ella dejan sitio: se vuelve a repartir */
	for (i = 0; i < n; i++)
		if (sel[i] >= 0 && (size_t)sel[i] < m->n_entities &&
			m->entities[sel[i]].team == team && m->entities[sel[i]].state == EE_SK_GATHER)
			m->entities[sel[i]].source = -1;
	for (i = 0; i < n; i++) {
		ee_sk_entity *e;
		int cual = source;

		if (sel[i] < 0 || (size_t)sel[i] >= m->n_entities)
			continue;
		e = &m->entities[sel[i]];
		if (!e->alive || e->team != team || e->building || e->aire || ee_sk_aboard(e) || !obedece(m, e))
			continue;
		/* los que no caben van a otra igual que haya cerca */
		if (m->economy && !fuente_con_sitio(m, team, source))
			cual = otra_fuente(m, e, m->sources[source].resource_type,
				m->sources[source].x, m->sources[source].y);
		if (cual < 0) {
			e->state = EE_SK_IDLE;
			e->source = -1;
			continue;
		}
		asigna_fuente(m, e, cual);
	}
}

void ee_sk_order_attack(ee_sk_match *m, int team, const int *sel, size_t n, int target)
{
	size_t i;

	if (!m || !sel || target < 0 || (size_t)target >= m->n_entities)
		return;
	if (!m->entities[target].alive || !ee_sk_enemigos(m, team, m->entities[target].team))
		return;
	(void)ee_sk_order_convert(m, team, sel, n, target);
	for (i = 0; i < n; i++) {
		ee_sk_entity *e;

		if (sel[i] < 0 || (size_t)sel[i] >= m->n_entities)
			continue;
		e = &m->entities[sel[i]];
		if (!e->alive || e->team != team || e->building || sin_combustible(e) || !obedece(m, e) ||
			es_religioso(m, e->type_id) ||
			(ee_sk_is_priest(m, e->type_id) && !es_cruzado(m, e->type_id)) ||
			!ee_sk_can_hit(m, e, &m->entities[target]))
			continue;
		e->pendiente = -1;
		e->se_aleja = 0;
		e->state = EE_SK_ATTACK;
		e->modo = EE_SK_MODO_DERECHO;
		e->source = -1;
		e->target = target;
		e->goal_x = m->entities[target].x;
		e->goal_y = m->entities[target].y;
	}
}

/* Aviones de un aeropuerto o portaaviones, posados o en vuelo, sin contar a `e`. En `puestos`,
 * si no es NULL, un bit por puesto ocupado. */
static int aviones_de(const ee_sk_match *m, int base, const ee_sk_entity *e,
		unsigned *puestos)
{
	size_t i;
	int n = 0;

	if (puestos)
		*puestos = 0;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *a = &m->entities[i];

		if (!a->alive || a == e || a->aire != EE_AIR_PLANE || a->base != base)
			continue;
		n++;
		if (puestos)
			*puestos |= 1u << a->puesto;
	}
	return n;
}

int ee_sk_planes_aboard(const ee_sk_match *m, int base, int *vuelan)
{
	size_t i;
	int n = 0, aire = 0;

	for (i = 0; m && i < m->n_entities; i++) {
		const ee_sk_entity *a = &m->entities[i];

		if (!a->alive || a->aire != EE_AIR_PLANE || a->base != base)
			continue;
		*(a->altura > 0.0f ? &aire : &n) += 1;
	}
	if (vuelan)
		*vuelan = aire;
	return n;
}

int ee_sk_on_deck(const ee_sk_match *m, const ee_sk_entity *e)
{
	return e->aire == EE_AIR_PLANE && e->altura <= 0.0f && e->base >= 0 &&
		ee_sk_is_carrier(&m->entities[e->base]);
}

int ee_sk_hidden(const ee_sk_match *m, const ee_sk_entity *e)
{
	(void)m;
	return ee_sk_aboard(e) || (e->aire == EE_AIR_PLANE && e->altura <= 0.0f && e->base >= 0);
}

/* 1 si es una base aerea del equipo: un aeropuerto o un portaaviones. */
static int es_base(const ee_sk_match *m, int i, int team)
{
	return i >= 0 && (size_t)i < m->n_entities && m->entities[i].team == team &&
		ee_sk_produces(&m->entities[i]) && (m->entities[i].type_id == EE_SK_AIRPORT_ID ||
		ee_sk_is_carrier(&m->entities[i]));
}

int ee_sk_is_air_base(const ee_sk_match *m, int index)
{
	return m && index >= 0 && (size_t)index < m->n_entities &&
		es_base(m, index, m->entities[index].team);
}

/* 1 si el avion de ese tipo puede usar esa base: los datos dicen cual lo construye. */
static int le_sirve(const ee_sk_match *m, int base, uint32_t avion)
{
	return ee_sk_is_carrier(&m->entities[base]) == ee_sk_is_naval_plane(m, avion);
}

/* Base del equipo para ese avion, con sitio y la mas cercana a (x, y), a `radio` celdas
 * como mucho, o -1. */
static int base_cercana(const ee_sk_match *m, const ee_sk_entity *e, int team, float x,
		float y, float radio)
{
	float mejor_d = radio * radio;
	int mejor = -1;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		float dx = m->entities[i].x - x, dy = m->entities[i].y - y, d = dx * dx + dy * dy;

		if (d >= mejor_d || !es_base(m, (int)i, team) ||
			!le_sirve(m, (int)i, e->type_id) || aviones_de(m, (int)i, e, NULL) >= EE_SK_HANGAR)
			continue;
		mejor = (int)i;
		mejor_d = d;
	}
	return mejor;
}

/* Le da al avion un puesto libre de esa base, si le queda alguno. */
static int asigna_base(ee_sk_match *m, ee_sk_entity *e, int base)
{
	unsigned ocupados;
	int k = 0;

	if (e->base == base)
		return 1;
	if (!le_sirve(m, base, e->type_id) || aviones_de(m, base, e, &ocupados) >= EE_SK_HANGAR)
		return 0;
	while (ocupados >> k & 1u)
		k++;
	e->base = base;
	e->puesto = k;
	return 1;
}

/* En la cubierta caben tres en fila, que son los que se ven; los demas esperan debajo y
 * salen un poco a los lados. En celdas. */
#define CUBIERTA_LARGO 1.15f
#define CUBIERTA_ANCHO 0.2f

/* Puesto del avion, {a lo largo, a lo ancho}: a los dos lados de la pista del aeropuerto o
 * en la cubierta del portaaviones. */
static void sitio_puesto(const ee_sk_match *m, const ee_sk_entity *e, float *x, float *y)
{
	static const float puestos[EE_SK_HANGAR][2] = {
		{ 1.2f, 1.35f }, { 1.2f, -1.35f }, { 2.2f, 1.35f }, { 2.2f, -1.35f },
		{ 3.2f, 1.35f }, { 3.2f, -1.35f }, { 4.2f, 1.35f }, { 4.2f, -1.35f },
		{ 1.2f, 2.4f }, { 1.2f, -2.4f }, { 2.2f, 2.4f }, { 2.2f, -2.4f },
		{ 3.2f, 2.4f }, { 3.2f, -2.4f }, { 4.2f, 2.4f }
	};
	const ee_sk_entity *a = &m->entities[e->base];
	float largo = puestos[e->puesto][0], ancho = puestos[e->puesto][1];

	if (ee_sk_is_carrier(a)) {
		int hilera = e->puesto / EE_SK_CUBIERTA;

		largo = CUBIERTA_LARGO * (float)(e->puesto % EE_SK_CUBIERTA - 1);
		ancho = CUBIERTA_ANCHO * (float)(hilera % 2 ? (hilera + 1) / 2 : -hilera / 2);
	}

	*x = limita(a->x + largo * a->dir_x - ancho * a->dir_y, (float)m->width);
	*y = limita(a->y + largo * a->dir_y + ancho * a->dir_x, (float)m->height);
}

/* Manda el avion a su base o, si ya no lo tiene, al mas cercano con
 * sitio. 0 si no hay ninguno. */
static int manda_a_base(ee_sk_match *m, ee_sk_entity *e, int base)
{
	if (base < 0)
		base = es_base(m, e->base, e->team) ? e->base :
			base_cercana(m, e, e->team, e->x, e->y, 1.0e9f);
	if (base < 0 || !asigna_base(m, e, base))
		return 0;
	e->state = EE_SK_LAND;
	e->target = -1;
	e->source = -1;
	e->se_aleja = 0;
	e->pista = e->espera_pista = 0.0f;
	sitio_puesto(m, e, &e->goal_x, &e->goal_y);
	return 1;
}

/* Desde ahora da vueltas en el destino de su marcha, atacando lo que vea, mientras le quede
 * combustible. */
static void se_queda_vigilando(ee_sk_entity *e)
{
	e->ronda_va = 1;
	e->ronda[1][0] = e->ronda[0][0];
	e->ronda[1][1] = e->ronda[0][1];
}

/* 1 si es un avion que ya llego a donde avanzaba atacando y da vueltas alli. */
static int vigila(const ee_sk_entity *e)
{
	return e->aire == EE_AIR_PLANE && e->modo == EE_SK_MODO_ATACA && e->ronda_va;
}

/* El que vuelve sin que se lo manden: luego saldra otra vez. */
static int vuelve_solo(ee_sk_match *m, ee_sk_entity *e)
{
	if (vigila(e))
		e->modo = EE_SK_MODO_DERECHO; /* cumplido: volvera alli si es su punto de reunion */
	e->vuelve_a_salir = manda_a_base(m, e, -1);
	return e->vuelve_a_salir;
}

int ee_sk_order_land(ee_sk_match *m, int team, const int *sel, size_t n, int base)
{
	size_t i;
	int van = 0;

	if (!m || !sel || (base >= 0 && !es_base(m, base, team)))
		return 0;
	for (i = 0; i < n; i++)
		if (sel[i] >= 0 && (size_t)sel[i] < m->n_entities && m->entities[sel[i]].alive &&
			m->entities[sel[i]].team == team &&
			m->entities[sel[i]].aire == EE_AIR_PLANE) {
			van += manda_a_base(m, &m->entities[sel[i]], base);
			m->entities[sel[i]].pendiente = -1;
			m->entities[sel[i]].vuelve_a_salir = 0;
			m->entities[sel[i]].modo = EE_SK_MODO_DERECHO;
		}
	return van;
}

/* ------------------------------------------------------------ hangares */

int ee_sk_has_stance(const ee_sk_match *m, const ee_sk_entity *e)
{
	return e->alive && !e->building && e->aire != EE_AIR_PLANE && !ee_sk_is_builder(m, e) &&
		!ee_sk_is_merchant(e) && !ee_economy_fishes(e->type_id);
}

int ee_sk_order_stance(ee_sk_match *m, int team, const int *sel, size_t n, int actitud)
{
	int van = 0;
	size_t i;

	if (!m || !sel || actitud < 0 || actitud >= EE_SK_ACTITUDES)
		return 0;
	for (i = 0; i < n; i++) {
		ee_sk_entity *e;

		if (sel[i] < 0 || (size_t)sel[i] >= m->n_entities)
			continue;
		e = &m->entities[sel[i]];
		if (e->team != team || !ee_sk_has_stance(m, e))
			continue;
		e->actitud = actitud;
		e->fuera = 0; /* su puesto es donde esta */
		van++;
	}
	return van;
}

/* Lo que se aleja de su base el que sale sin punto de reunion, en celdas. */
#define EE_SK_SALIDA 6.0f

int ee_sk_plane_class(const ee_sk_match *m, uint32_t type_id)
{
	const ee_economy_object *o = m && m->economy ? ee_economy_get(m->economy, type_id) : NULL;

	if (!o || o->air != EE_AIR_PLANE)
		return -1;
	return o->family == 42 ? EE_SK_AIRE_NUCLEAR :
		o->family == 20 || ee_avion_b_normal(type_id) ? EE_SK_AIRE_BOMBARDERO :
		EE_SK_AIRE_CAZA;
}

int ee_sk_planes_of(const ee_sk_match *m, int base, int clase, int *vuelan, uint32_t *tipo)
{
	size_t i;
	int n = 0, aire = 0;

	if (tipo)
		*tipo = 0;
	for (i = 0; m && i < m->n_entities; i++) {
		const ee_sk_entity *a = &m->entities[i];

		if (!a->alive || a->aire != EE_AIR_PLANE || a->base != base ||
			ee_sk_plane_class(m, a->type_id) != clase)
			continue;
		*(a->altura > 0.0f ? &aire : &n) += 1;
		if (tipo && !*tipo)
			*tipo = a->type_id;
	}
	if (vuelan)
		*vuelan = aire;
	return n;
}

/* El punto de reunion del avion en `base`: el suyo, si es un caza y lo tiene, o el de su clase.
 * 0 si no hay ninguno. */
static int su_reunion(const ee_sk_match *m, const ee_sk_entity *e, int base, float *x, float *y)
{
	const ee_sk_entity *b = &m->entities[base];
	int clase = ee_sk_plane_class(m, e->type_id);

	if (clase < 0 || e->type_id == EE_SK_PARACAIDISTAS_ID ||
		(!e->reunion && !(b->aire_reunion >> clase & 1u)))
		return 0;
	*x = e->reunion ? e->reunion_x : b->aire_x[clase];
	*y = e->reunion ? e->reunion_y : b->aire_y[clase];
	return 1;
}

/* Es una orden que se repite: va, ataca lo que vea, vuelve a repostar y sale otra vez. */
static int va_a_su_reunion(ee_sk_match *m, int avion, int base)
{
	float x, y;

	if (!su_reunion(m, &m->entities[avion], base, &x, &y))
		return 0;
	ee_sk_order_attack_move(m, m->entities[avion].team, &avion, 1, x, y);
	return 1;
}

int ee_sk_order_launch(ee_sk_match *m, int team, const int *sel, size_t n, int clase, int cuantos)
{
	int van = 0, k;
	size_t i, j;

	if (!m || !sel || clase < 0 || clase >= EE_SK_AIRE_CLASES)
		return 0;
	for (i = 0; i < n; i++) {
		const ee_sk_entity *b;
		int salen = 0, base = sel[i], solo = -1;

		/* un avion en lugar de su base: sale ese */
		if (base >= 0 && (size_t)base < m->n_entities && m->entities[base].aire == EE_AIR_PLANE &&
			m->entities[base].team == team) {
			solo = base;
			base = m->entities[solo].base;
		}
		if (!es_base(m, base, team))
			continue;
		b = &m->entities[base];
		for (j = 0; j < m->n_entities && (cuantos <= 0 || salen < cuantos); j++) {
			const ee_sk_entity *e = &m->entities[j];

			/* los que ya tienen orden de salir no cuentan */
			if ((solo >= 0 && (int)j != solo) || !e->alive || e->aire != EE_AIR_PLANE || e->base != base || e->altura > 0.0f ||
				e->state != EE_SK_IDLE || e->type_id == EE_SK_PARACAIDISTAS_ID ||
				ee_sk_plane_class(m, e->type_id) != clase)
				continue;
			k = (int)j;
			if (!va_a_su_reunion(m, k, base)) {
				/* da vueltas buscando enemigos y, al volver, se queda dentro */
				ee_sk_order_attack_move(m, team, &k, 1, b->x + EE_SK_SALIDA * b->dir_x,
					b->y + EE_SK_SALIDA * b->dir_y);
				se_queda_vigilando(&m->entities[k]);
			}
			salen++;
		}
		van += salen;
	}
	return van;
}

/* Le han cambiado o quitado el punto de reunion, que era (x, y) si `tenia`. El que iba o estaba
 * alli va al nuevo o, si ya no hay, vuelve; y el que esta en el hangar sin nada que hacer, sale. */
static void cambia_su_reunion(ee_sk_match *m, int avion, int tenia, float x, float y)
{
	ee_sk_entity *e = &m->entities[avion];
	int cumplia = tenia && e->modo == EE_SK_MODO_ATACA && e->ronda[0][0] == x && e->ronda[0][1] == y;
	int hay = su_reunion(m, e, e->base, &x, &y);

	if (!cumplia) {
		if (hay && e->altura <= 0.0f && e->state == EE_SK_IDLE && e->modo == EE_SK_MODO_DERECHO)
			e->vuelve_a_salir = 1;
		return;
	}
	if (e->altura > 0.0f && e->state != EE_SK_LAND && !sin_combustible(e) && hay) {
		(void)va_a_su_reunion(m, avion, e->base);
		return;
	}
	e->modo = EE_SK_MODO_DERECHO;
	e->pendiente = -1;
	if (e->altura <= 0.0f)
		e->state = EE_SK_IDLE;
	else if (e->state != EE_SK_LAND)
		(void)manda_a_base(m, e, e->base);
	e->vuelve_a_salir = hay;
}

static void pone_reunion_aire(ee_sk_match *m, ee_sk_entity *b, int clase, float x, float y,
		int quita)
{
	int base = (int)(b - m->entities), tenia = b->aire_reunion >> clase & 1u;
	float antes_x = b->aire_x[clase], antes_y = b->aire_y[clase];
	size_t i;

	b->aire_reunion = quita ? b->aire_reunion & ~(1u << clase) : b->aire_reunion | 1u << clase;
	b->aire_x[clase] = quita ? 0.0f : limita(x, (float)m->width);
	b->aire_y[clase] = quita ? 0.0f : limita(y, (float)m->height);
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (e->alive && e->aire == EE_AIR_PLANE && e->base == base && !e->reunion &&
			ee_sk_plane_class(m, e->type_id) == clase)
			cambia_su_reunion(m, (int)i, tenia, antes_x, antes_y);
	}
}

/* El punto de reunion de un solo caza, que vale mas que el de su aeropuerto. */
static int pone_reunion_caza(ee_sk_match *m, int avion, float x, float y, int quita)
{
	ee_sk_entity *e = &m->entities[avion];
	int tenia = e->reunion;
	float antes_x = e->reunion_x, antes_y = e->reunion_y;

	if (e->type_id == EE_SK_PARACAIDISTAS_ID || !es_base(m, e->base, e->team) ||
		ee_sk_plane_class(m, e->type_id) != EE_SK_AIRE_CAZA)
		return 0;
	e->reunion = !quita;
	e->reunion_x = quita ? 0.0f : limita(x, (float)m->width);
	e->reunion_y = quita ? 0.0f : limita(y, (float)m->height);
	e->reunion_fuente = -1;
	if (!quita && e->altura > 0.0f && !sin_combustible(e))
		(void)va_a_su_reunion(m, avion, e->base); /* en vuelo, va ya */
	else
		cambia_su_reunion(m, avion, tenia, antes_x, antes_y);
	return 1;
}

int ee_sk_order_air_rally(ee_sk_match *m, int team, const int *sel, size_t n, int clase, float x,
		float y, int quita)
{
	int van = 0;
	size_t i;

	if (!m || !sel || clase < 0 || clase >= EE_SK_AIRE_CLASES)
		return 0;
	for (i = 0; i < n; i++)
		if (es_base(m, sel[i], team)) {
			pone_reunion_aire(m, &m->entities[sel[i]], clase, x, y, quita);
			van++;
		}
	return van;
}

/* Desde que alcance se llega a lo que vuela, si faltan los datos. */
#define EE_SK_ALCANCE_AEREO 4.0f

/* Por cuanto se multiplica el dano de `e` contra `o`; 0 si no puede atacarlo. */
float ee_sk_attack_factor(const ee_economy_db *db, const ee_economy_object *a,
		const ee_economy_object *b)
{
	float veces = ee_economy_multiplier(db, a, b);

	return a && a->id == EE_SK_TEMPESTAD_ID ? fminf(veces, EE_SK_TEMPESTAD_VECES) : veces;
}

static float multiplicador(const ee_sk_match *m, const ee_sk_entity *e, const ee_sk_entity *o)
{
	const ee_economy_db *db = m->economy;
	const ee_economy_object *a = db ? ee_economy_get(db, e->type_id) : NULL;
	const ee_economy_object *b = db ? ee_economy_get(db, o->type_id) : NULL;
	const ee_sk_rule *rule;

	if (ee_sk_aboard(e) || ee_sk_aboard(o))
		return 0.0f;
	if (o->aire == EE_AIR_PLANE && o->altura <= 0.0f)
		return o->base >= 0 ? 0.0f : 1.0f; /* en el hangar no se le alcanza */
	if (db && db->multipliers && a && b)
		return ee_sk_attack_factor(db, a, b);
	if (o->altura < 0.5f)
		return 1.0f;
	rule = ee_sk_rule_of(m, e->type_id);
	return rule && rule->range >= EE_SK_ALCANCE_AEREO ? 1.0f : 0.0f;
}

int ee_sk_can_hit(const ee_sk_match *m, const ee_sk_entity *e, const ee_sk_entity *o)
{
	if (m && (o->marcas & (EE_SK_MARCA_CONGELADA | EE_SK_MARCA_ADORNO)))
		return 0;
	return m && lo_conoce(m, e->team, o) && multiplicador(m, e, o) > 0.0f;
}

unsigned ee_sk_targets(const ee_sk_match *m, uint32_t type_id)
{
	/* las familias de dbfamily.dat que representan a cada grupo */
	static const struct {
		unsigned grupo;
		uint32_t familia;
	} grupos[] = {
		{ EE_SK_A_TIERRA, 23 }, { EE_SK_A_TIERRA, 12 }, { EE_SK_A_TIERRA, 2 },
		{ EE_SK_A_TIERRA, 15 }, { EE_SK_A_EDIFICIOS, 3 },
		{ EE_SK_A_BARCOS, 9 }, { EE_SK_A_BARCOS, 21 }, { EE_SK_A_BARCOS, 47 },
		{ EE_SK_A_SUBMARINOS, 7 }, { EE_SK_A_AVIONES, 5 }, { EE_SK_A_AVIONES, 20 },
		{ EE_SK_A_HELICOPTEROS, 16 }
	};
	const ee_economy_object *a = m && m->economy ? ee_economy_get(m->economy, type_id) : NULL;
	ee_economy_object blanco;
	unsigned si = 0;
	size_t i;

	if (!a || !(a->attack > 0.0f) || !m->economy->multipliers)
		return 0;
	memset(&blanco, 0, sizeof blanco);
	for (i = 0; i < sizeof grupos / sizeof grupos[0]; i++) {
		blanco.family = grupos[i].familia;
		if (ee_economy_multiplier(m->economy, a, &blanco) > 0.0f)
			si |= grupos[i].grupo;
	}
	return si;
}

static int es_avion(const ee_sk_match *m, uint32_t type_id)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, type_id) : NULL;

	return o && o->air == EE_AIR_PLANE;
}

int ee_sk_hangar_room(const ee_sk_match *m, int base, uint32_t type_id)
{
	const ee_sk_cola *c;
	int libres, k;

	if (!es_avion(m, type_id))
		return 1;
	if (base < 0 || (size_t)base >= m->n_entities ||
		!es_base(m, base, m->entities[base].team) || !le_sirve(m, base, type_id))
		return 0;
	libres = EE_SK_HANGAR - aviones_de(m, base, NULL, NULL);
	c = ee_sk_queue_of(m, base);
	for (k = 0; c && k < c->n; k++)
		libres -= es_avion(m, c->tipo[k]);
	return libres > 0;
}

int ee_sk_hangar_ok(const ee_sk_match *m, int team, uint32_t type_id)
{
	size_t i;

	if (!m || team < 0 || team >= m->n_jugadores)
		return 0;
	if (!es_avion(m, type_id))
		return 1;
	for (i = 0; i < m->n_entities; i++)
		if (es_base(m, (int)i, team) && ee_sk_hangar_room(m, (int)i, type_id))
			return 1;
	return 0;
}

/* --------------------------------------------------------------- economia */

int puede_pagar(const ee_sk_match *m, int team, const float *cost)
{
	float hay[7];
	int i;

	ee_sk_stock_for(m, team, cost, hay);
	for (i = 0; i < 7; i++)
		if (hay[i] < cost[i])
			return 0;
	return 1;
}

void paga(ee_sk_match *m, int team, const float *cost)
{
	int i;

	for (i = 0; i < 7; i++)
		m->stock[team][i] -= cost[i];
	civ_cambia_metal(m, team);
}

/* ------------------------------------------------------------ investigacion */

int ee_sk_research_cost(const ee_sk_match *m, uint32_t tech_id, float *cost)
{
	const ee_tech_node *node;
	int i;

	if (!m || !m->techtree || !cost)
		return -1;
	node = ee_techtree_get(m->techtree, tech_id);
	if (!node)
		return -1;
	for (i = 0; i < 7; i++)
		cost[i] = (float)node->cost[i];
	return 0;
}

float ee_sk_research_time(const ee_sk_match *m, uint32_t tech_id)
{
	const ee_tech_node *node;

	if (!m || !m->techtree)
		return -1.0f;
	node = ee_techtree_get(m->techtree, tech_id);
	if (!node)
		return -1.0f;
	return node->build_time > 0 ?
		(float)node->build_time / EE_SK_TECH_TIME_MS : 0.0f;
}

int ee_sk_research_state(const ee_sk_match *m, int team, uint32_t tech_id)
{
	const ee_tech_node *node;
	float cost[7];
	int i;

	if (!m || team < 0 || team >= m->n_jugadores || !m->techtree)
		return EE_SK_TECH_SIN_ARBOL;
	node = ee_techtree_get(m->techtree, tech_id);
	if (!node)
		return EE_SK_TECH_NO_EXISTE;
	if (!ee_tech_node_is_research(node))
		return EE_SK_TECH_NO_INVESTIGABLE;
	if (ee_sk_research_done(m, team, tech_id))
		return EE_SK_TECH_YA_INVESTIGADA;
	for (i = 0; i < m->research_len[team]; i++)
		if (m->research_queue[team][i] == tech_id)
			return EE_SK_TECH_EN_COLA;
	if (edificio_que_investiga(m, team, node) < 0)
		return EE_SK_TECH_SIN_EDIFICIO;
	if (!ee_tech_available_in_epoch(node, m->epoch[team]) &&
		guion_tecnologia(m, team, tech_id) != EE_SG_TEC_DADA)
		return EE_SK_TECH_EPOCA;
	if (!ee_sk_research_open(m, team, tech_id) || (node->requires_tech != 0 &&
		guion_tecnologia(m, team, tech_id) != EE_SG_TEC_DADA &&
		!ee_sk_research_done(m, team, node->requires_tech)))
		return EE_SK_TECH_REQUISITO;
	if (m->research_len[team] >= EE_SK_RESEARCH_QUEUE)
		return EE_SK_TECH_COLA_LLENA;
	for (i = 0; i < 7; i++)
		cost[i] = (float)node->cost[i];
	if (!puede_pagar(m, team, cost))
		return EE_SK_TECH_FALTAN_RECURSOS;
	return EE_SK_TECH_OK;
}

int ee_sk_queue_research(ee_sk_match *m, int team, uint32_t tech_id)
{
	const ee_tech_node *node;
	float cost[7];
	int i;

	if (ee_sk_research_state(m, team, tech_id) != EE_SK_TECH_OK)
		return -1;
	node = ee_techtree_get(m->techtree, tech_id);
	for (i = 0; i < 7; i++)
		cost[i] = (float)node->cost[i];
	paga(m, team, cost);
	if (m->research_len[team] == 0)
		m->research_left[team] = ee_sk_research_time(m, tech_id);
	m->research_queue[team][m->research_len[team]++] = tech_id;
	return 0;
}

size_t ee_sk_research_queue(const ee_sk_match *m, int team, uint32_t *ids, size_t max)
{
	size_t i, n = 0;

	if (!m || !ids || team < 0 || team >= m->n_jugadores)
		return 0;
	for (i = 0; i < (size_t)m->research_len[team] && n < max; i++)
		ids[n++] = m->research_queue[team][i];
	return n;
}

float ee_sk_research_left(const ee_sk_match *m, int team)
{
	if (!m || team < 0 || team >= m->n_jugadores || m->research_len[team] <= 0)
		return 0.0f;
	return m->research_left[team];
}

size_t ee_sk_research_offers(const ee_sk_match *m, uint32_t *ids, size_t max)
{
	size_t i, n = 0;

	if (!m || !ids)
		return 0;
	for (i = 0; i < m->n_research_offers && n < max; i++)
		ids[n++] = m->research_offers[i];
	return n;
}

/* ---------------------------------------------------------- entrenamiento */

/* Donde esta en `colas` la de ese edificio o, si no tiene, donde iria. */
static size_t lugar_cola(const ee_sk_match *m, int edificio)
{
	size_t a = 0, b = m->n_colas;

	while (a < b) {
		size_t medio = (a + b) / 2;

		if (m->colas[medio].edificio < edificio)
			a = medio + 1;
		else
			b = medio;
	}
	return a;
}

static ee_sk_cola *cola_de(const ee_sk_match *m, int edificio)
{
	size_t i = lugar_cola(m, edificio);

	return i < m->n_colas && m->colas[i].edificio == edificio ? &m->colas[i] : NULL;
}

const ee_sk_cola *ee_sk_queue_of(const ee_sk_match *m, int edificio)
{
	return m ? cola_de(m, edificio) : NULL;
}

static float tiempo_encargo(const ee_sk_match *m, int team, uint32_t type_id)
{
	const ee_sk_rule *rule = ee_sk_rule_of(m, type_id);

	return rule ? tiempo_equipo(m, team, rule) : 1.0f;
}

float ee_sk_queue_work(const ee_sk_match *m, int edificio)
{
	const ee_sk_cola *c = ee_sk_queue_of(m, edificio);
	float total = 0.0f;
	int k;

	if (!c)
		return 0.0f;
	total = c->falta > 0.0f ? c->falta : 0.0f;
	for (k = 1; k < c->n; k++)
		total += tiempo_encargo(m, c->equipo, c->tipo[k]);
	return total;
}

int ee_sk_queue_count(const ee_sk_match *m, int team)
{
	size_t i;
	int n = 0;

	for (i = 0; m && i < m->n_colas; i++)
		n += m->colas[i].equipo == team ? m->colas[i].n : 0;
	return n;
}

int ee_sk_least_busy(const ee_sk_match *m, int team, uint32_t type_id, const int *sel, size_t n)
{
	float menos = 0.0f;
	int mejor = -1;
	size_t i, total;

	if (!m)
		return -1;
	total = sel ? n : m->n_entities;
	for (i = 0; i < total; i++) {
		int cual = sel ? sel[i] : (int)i;
		const ee_sk_cola *c;
		float trabajo;

		if (cual < 0 || (size_t)cual >= m->n_entities || !entrena_ya(m, cual, team, type_id))
			continue;
		c = cola_de(m, cual);
		trabajo = ee_sk_queue_work(m, cual);
		if ((c && c->n >= EE_SK_QUEUE) || (mejor >= 0 && (trabajo > menos ||
			(trabajo >= menos && cual > mejor))) || !ee_sk_hangar_room(m, cual, type_id))
			continue;
		mejor = cual;
		menos = trabajo;
	}
	return mejor;
}

/* Hace sitio para la cola de un edificio que no la tiene. */
static ee_sk_cola *abre_cola(ee_sk_match *m, int edificio)
{
	size_t i = lugar_cola(m, edificio);

	if (m->n_colas == m->max_colas) {
		m->max_colas = m->max_colas ? 2 * m->max_colas : 8;
		m->colas = (ee_sk_cola *)ee_realloc(m->colas, m->max_colas * sizeof *m->colas);
	}
	memmove(m->colas + i + 1, m->colas + i, (m->n_colas - i) * sizeof *m->colas);
	m->n_colas++;
	memset(&m->colas[i], 0, sizeof m->colas[i]);
	m->colas[i].edificio = edificio;
	m->colas[i].equipo = m->entities[edificio].team;
	return &m->colas[i];
}

static void quita_cola(ee_sk_match *m, size_t i)
{
	m->n_colas--;
	memmove(m->colas + i, m->colas + i + 1, (m->n_colas - i) * sizeof *m->colas);
}

int ee_sk_queue_cost(const ee_sk_match *m, int team, int edificio, uint32_t type_id, float cost[7])
{
	const ee_sk_rule *rule = ee_sk_rule_of(m, type_id);
	int i;

	if (!m || !rule || team < 0 || team >= m->n_jugadores)
		return -1;
	coste_equipo(m, team, rule, cost);
	ee_mejoras_encarece(ee_sk_upgrades(m, team, type_id), cost);
	for (i = 0; edificio >= 0 && m->entities[edificio].inmediata && i < 7; i++)
		cost[i] = floorf(cost[i] * EE_SK_INMEDIATA_RECARGO + 0.5f);
	return 0;
}

int ee_sk_queue_at(ee_sk_match *m, int team, int edificio, uint32_t type_id)
{
	const ee_sk_rule *rule = ee_sk_rule_of(m, type_id);
	ee_sk_cola *c;
	float cost[7];

	if (!m || team < 0 || team >= m->n_jugadores || !rule || rule->building || edificio < 0 ||
		(size_t)edificio >= m->n_entities || !entrena_ya(m, edificio, team, type_id))
		return -1;
	c = cola_de(m, edificio);
	if (c && c->n >= EE_SK_QUEUE)
		return -1;
	/* tope de poblacion: basta con no haber llegado, la ultima se puede pasar */
	if (ee_sk_population(m, team) + ee_sk_queue_population(m, team) >= ee_sk_pop_cap(m, team))
		return -1;
	if (!ee_sk_available(m, team, type_id) ||
		(rule->heroe && ee_sk_heroes(m, team, rule->heroe) >= EE_SK_HEROES_TOPE))
		return -1;
	/* cada avion necesita su puesto en la base de la que sale, tambien los encargados; y cada
	 * misil, su silo */
	if (!ee_sk_hangar_room(m, edificio, type_id) ||
		(type_id == EE_SK_ICBM_ID && m->entities[edificio].misiles + (c ? c->n : 0) >= EE_SK_ICBM_MAX))
		return -1;
	if (m->entities[edificio].inmediata && ee_sk_disabled(&m->entities[edificio]))
		return -1;
	(void)ee_sk_queue_cost(m, team, edificio, type_id, cost);
	if (!puede_pagar(m, team, cost))
		return -1;
	if (m->entities[edificio].inmediata) {
		if (!sale_del_edificio(m, edificio, type_id))
			return -1;
		paga(m, team, cost);
		return 0;
	}
	paga(m, team, cost);
	if (!c) {
		c = abre_cola(m, edificio);
		c->falta = tiempo_equipo(m, team, rule);
	}
	memcpy(c->pagado[c->n], cost, sizeof cost);
	c->tipo[c->n++] = type_id;
	return 0;
}

int ee_sk_queue(ee_sk_match *m, int team, uint32_t type_id)
{
	return ee_sk_queue_at(m, team, ee_sk_least_busy(m, team, type_id, NULL, 0), type_id);
}

/* Saca de la cola `c` el encargo `k`, y la quita si era el ultimo. */
static void quita_de_la_cola(ee_sk_match *m, ee_sk_cola *c, int k)
{
	int quedan = c->n - k - 1;

	memmove(c->tipo + k, c->tipo + k + 1, (size_t)quedan * sizeof *c->tipo);
	memmove(c->pagado + k, c->pagado + k + 1, (size_t)quedan * sizeof *c->pagado);
	c->n--;
	if (!c->n)
		quita_cola(m, (size_t)(c - m->colas));
	else if (k == 0)
		c->falta = tiempo_encargo(m, c->equipo, c->tipo[0]);
}

static void quita_de_la_investigacion(ee_sk_match *m, int team, int k)
{
	int i;

	for (i = k; i + 1 < m->research_len[team]; i++)
		m->research_queue[team][i] = m->research_queue[team][i + 1];
	m->research_len[team]--;
	if (k == 0 && m->research_len[team] > 0)
		m->research_left[team] = ee_sk_research_time(m, m->research_queue[team][0]);
}

/* Devuelve `parte` de lo pagado. */
static void devuelve(ee_sk_match *m, int team, const float *pagado, float parte, float *devuelto)
{
	int i;

	for (i = 0; i < 7; i++) {
		m->stock[team][i] += pagado[i] * parte;
		if (devuelto)
			devuelto[i] += pagado[i] * parte;
	}
}

int ee_sk_cancel_order(ee_sk_match *m, int team, int edificio, int k, float devuelto[7])
{
	ee_sk_cola *c = m ? cola_de(m, edificio) : NULL;

	if (!c || c->equipo != team || k < 0 || k >= c->n)
		return -1;
	devuelve(m, team, c->pagado[k], 1.0f, devuelto);
	quita_de_la_cola(m, c, k);
	return 0;
}

int ee_sk_cancel_training(ee_sk_match *m, int team, int edificio, uint32_t type_id,
		float devuelto[7])
{
	const ee_sk_cola *c = ee_sk_queue_of(m, edificio);
	int k = c ? c->n - 1 : -1;

	while (k >= 0 && type_id && c->tipo[k] != type_id)
		k--;
	return ee_sk_cancel_order(m, team, edificio, k, devuelto);
}

/* Devuelve al que los pago todos los encargos de ese edificio, si tiene. */
void cierra_cola(ee_sk_match *m, int edificio)
{
	size_t i = lugar_cola(m, edificio);
	int k;

	if (i == m->n_colas || m->colas[i].edificio != edificio)
		return;
	for (k = 0; k < m->colas[i].n; k++)
		devuelve(m, m->colas[i].equipo, m->colas[i].pagado[k], 1.0f, NULL);
	quita_cola(m, i);
}

/* Cierra las colas de los edificios que han caido o han cambiado de dueno. */
static void revisa_colas(ee_sk_match *m)
{
	size_t i = 0;

	while (i < m->n_colas) {
		const ee_sk_cola *c = &m->colas[i];

		if (m->entities[c->edificio].team == c->equipo &&
			ee_sk_produces(&m->entities[c->edificio]))
			i++;
		else
			cierra_cola(m, c->edificio);
	}
}

int ee_sk_cancel_research(ee_sk_match *m, int team, uint32_t tech_id, float devuelto[7])
{
	const ee_tech_node *node;
	float cost[7];
	int k, i;

	if (!m || team < 0 || team >= m->n_jugadores || !m->techtree)
		return -1;
	for (k = m->research_len[team] - 1; k >= 0; k--)
		if (!tech_id || m->research_queue[team][k] == tech_id)
			break;
	node = k < 0 ? NULL : ee_techtree_get(m->techtree, m->research_queue[team][k]);
	if (!node)
		return -1;
	for (i = 0; i < 7; i++)
		cost[i] = (float)node->cost[i];
	devuelve(m, team, cost, 1.0f, devuelto);
	quita_de_la_investigacion(m, team, k);
	return 0;
}

/* 1 si en ese edificio terminado del equipo se puede avanzar a la epoca de `fila`. */
static int es_centro(const ee_sk_match *m, const ee_tech_node *fila, int team, int indice)
{
	const ee_sk_entity *e;
	uint32_t k;

	if (indice < 0 || (size_t)indice >= m->n_entities)
		return 0;
	e = &m->entities[indice];
	if (!e->alive || e->team != team || !e->building || e->under_construction)
		return 0;
	for (k = 0; k < fila->n_builders; k++)
		if (fila->builders[k] == e->type_id)
			return 1;
	return !fila->n_builders &&
		(e->type_id == EE_SK_CAPITAL_ID || e->type_id == EE_SK_TOWN_CENTER_ID);
}

/* Donde avanzaria el equipo: su capital o, si no la tiene, un centro de ciudad. -1 si nada. */
static int busca_centro(const ee_sk_match *m, const ee_tech_node *fila, int team)
{
	size_t i;

	if (es_centro(m, fila, team, m->capital[team]))
		return m->capital[team];
	for (i = 0; i < m->n_entities; i++)
		if (es_centro(m, fila, team, (int)i))
			return (int)i;
	return -1;
}

/* 1 si al equipo sin centro de ciudad le quedan ciudadanos para poblar un asentamiento y
 * convertirlo en uno. */
static int puede_hacer_centro(const ee_sk_match *m, int team)
{
	const ee_economy_object *o = m->economy ?
		ee_economy_get(m->economy, EE_SK_SETTLEMENT_ID) : NULL;
	int hacen_falta = o ? (int)o->garrison_max : 5, dentro = 0, gente = 0;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive || e->team != team)
			continue;
		if (e->type_id == EE_SK_SETTLEMENT_ID && e->dentro > dentro)
			dentro = e->dentro;
		gente += ee_sk_is_builder(m, e);
	}
	return gente + dentro >= hacen_falta;
}

/* El estado y, en `centro`, el edificio que lo haria (-1 si se avanza sin ninguno). */
static int estado_epoca(const ee_sk_match *m, int team, int *centro)
{
	ee_tech_node hueco;
	const ee_tech_node *fila = fila_epoca(m, team, &hueco);
	float cost[7] = { 0 };
	int nuevos, sin_remedio;

	if (!m || team < 0 || team >= m->n_jugadores)
		return EE_EPOCA_ULTIMA;
	nuevos = m->edificios_nuevos[team];
	*centro = fila ? busca_centro(m, fila, team) : -1;
	sin_remedio = fila && *centro < 0 && !puede_hacer_centro(m, team);
	if (sin_remedio)
		nuevos = (int)fila->advance_buildings;
	(void)ee_sk_epoch_costs(m, team, cost);
	return ee_epoca_estado(fila, m->avance[team].en_curso, *centro >= 0 || sin_remedio, nuevos,
		cost, m->stock[team]);
}

int ee_sk_epoch_state(const ee_sk_match *m, int team)
{
	int centro;

	return estado_epoca(m, team, &centro);
}

int ee_sk_advance_epoch(ee_sk_match *m, int team)
{
	float cost[7];
	int centro;

	if (estado_epoca(m, team, &centro) != EE_EPOCA_OK || ee_sk_epoch_costs(m, team, cost) != 0)
		return -1;
	paga(m, team, cost);
	ee_avance_empieza(&m->avance[team], centro, ee_sk_epoch_time(m, team), cost);
	return 0;
}

int ee_sk_cancel_epoch(ee_sk_match *m, int team, float devuelto[7])
{
	if (!m || team < 0 || team >= m->n_jugadores || !ee_avance_anula(&m->avance[team]))
		return -1;
	devuelve(m, team, m->avance[team].pagado, 1.0f, devuelto);
	return 0;
}

/* Lleva adelante el avance del equipo: al terminar cambia de epoca, y si cae el edificio se
 * anula y se devuelve lo pagado. */
static void avanza_epoca(ee_sk_match *m, int team, float dt)
{
	ee_avance *a = &m->avance[team];
	ee_tech_node hueco;
	const ee_tech_node *fila = a->en_curso ? fila_epoca(m, team, &hueco) : NULL;

	switch (ee_avance_paso(a, dt, fila && (a->edificio < 0 ||
		es_centro(m, fila, team, a->edificio)))) {
	case EE_AVANCE_COMPLETO:
		m->epoch[team]++;
		m->avances[team]++;
		m->edificios_nuevos[team] = 0;
		break;
	case EE_AVANCE_ANULADO:
		devuelve(m, team, a->pagado, 1.0f, NULL);
		break;
	default:
		break;
	}
}

/* ----------------------------------------------------------------- huellas */

/* Holgura de los contactos, en celdas: absorbe el redondeo de los semilados. */
#define EE_SK_HOLGURA 0.001f
/* Lado provisional de los edificios si no hay datos del juego. */
#define EE_SK_HUELLA_SIN_DATOS 2u

/* Lado de la huella, en celdas del marco del juego. */
uint32_t lado_huella(const ee_sk_match *m, uint32_t type_id)
{
	const ee_economy_object *o = m && m->economy ? ee_economy_get(m->economy, type_id) : NULL;
	const ee_sk_rule *rule = ee_sk_rule_of(m, type_id);

	if (o)
		return o->footprint;
	return rule && rule->building ? EE_SK_HUELLA_SIN_DATOS : 1u;
}

void ee_sk_footprint_at(const ee_sk_match *m, uint32_t type_id, float x, float y,
		float dir_x, float dir_y, ee_sk_footprint *out)
{
	float norma = sqrtf(dir_x * dir_x + dir_y * dir_y);

	out->x = x;
	out->y = y;
	out->eje_x = norma > 1.0e-6f ? dir_x / norma : EE_SK_FRENTE;
	out->eje_y = norma > 1.0e-6f ? dir_y / norma : EE_SK_FRENTE;
	out->medio_a = out->medio_b = 0.5f * (float)lado_huella(m, type_id) * EE_SK_CELDA_JUEGO;
	if (type_id == EE_SK_AIRPORT_ID) {
		float media_pista = 0.5f * (float)EE_SK_PISTA * EE_SK_CELDA_JUEGO;

		out->medio_a += media_pista;
		out->x += media_pista * out->eje_x;
		out->y += media_pista * out->eje_y;
	}
}

void ee_sk_footprint_of(const ee_sk_match *m, const ee_sk_entity *e, ee_sk_footprint *out)
{
	if (e->type_id == EE_SK_AIRPORT_ID)
		ee_sk_footprint_at(m, e->type_id, e->x, e->y, e->dir_x, e->dir_y, out);
	else
		ee_sk_footprint_at(m, e->type_id, e->x, e->y, 0.0f, 0.0f, out);
}

void ee_sk_footprint_corners(const ee_sk_footprint *h, float esquinas[4][2])
{
	static const float signos[4][2] = {
		{ 1.0f, 1.0f }, { -1.0f, 1.0f }, { -1.0f, -1.0f }, { 1.0f, -1.0f }
	};
	int i;

	for (i = 0; i < 4; i++) {
		float a = signos[i][0] * h->medio_a, b = signos[i][1] * h->medio_b;

		esquinas[i][0] = h->x + a * h->eje_x - b * h->eje_y;
		esquinas[i][1] = h->y + a * h->eje_y + b * h->eje_x;
	}
}

/* 1 si algun lado de `a` separa las dos huellas. */
static int separa(const ee_sk_footprint *a, const ee_sk_footprint *b)
{
	float dx = b->x - a->x, dy = b->y - a->y;
	float coseno = fabsf(a->eje_x * b->eje_x + a->eje_y * b->eje_y);
	float seno = fabsf(a->eje_x * b->eje_y - a->eje_y * b->eje_x);
	/* lo que ocupa `b` proyectada sobre cada eje de `a` */
	float b_en_a = b->medio_a * coseno + b->medio_b * seno;
	float b_en_b = b->medio_a * seno + b->medio_b * coseno;

	return fabsf(dx * a->eje_x + dy * a->eje_y) > a->medio_a + b_en_a - EE_SK_HOLGURA ||
		fabsf(dy * a->eje_x - dx * a->eje_y) > a->medio_b + b_en_b - EE_SK_HOLGURA;
}

int ee_sk_footprint_overlap(const ee_sk_footprint *a, const ee_sk_footprint *b)
{
	float dx = b->x - a->x, dy = b->y - a->y;
	float alcance = a->medio_a + a->medio_b + b->medio_a + b->medio_b;

	/* descarte rapido de lo que queda lejos */
	if (dx * dx + dy * dy > alcance * alcance)
		return 0;
	return !separa(a, b) && !separa(b, a);
}

int ee_sk_footprint_inside(const ee_sk_match *m, const ee_sk_footprint *h)
{
	float e[4][2];
	int i;

	ee_sk_footprint_corners(h, e);
	for (i = 0; i < 4; i++)
		if (!(e[i][0] >= -EE_SK_HOLGURA && e[i][0] <= m->width + EE_SK_HOLGURA &&
			e[i][1] >= -EE_SK_HOLGURA && e[i][1] <= m->height + EE_SK_HOLGURA))
			return 0;
	return 1;
}

void ee_sk_snap_site(const ee_sk_match *m, uint32_t type_id, float *x, float *y)
{
	/* marco del juego: X = x - y + alto + 0,5, Y = x + y + 0,5. Las huellas
	 * de lado par se centran en un vertice y las de lado impar, en una celda */
	float a = *x - *y + m->height + 0.5f, b = *x + *y + 0.5f;

	if (lado_huella(m, type_id) % 2) {
		a = floorf(a) + 0.5f;
		b = floorf(b) + 0.5f;
	} else {
		a = floorf(a + 0.5f);
		b = floorf(b + 0.5f);
	}
	*x = (a + b - m->height - 1.0f) * 0.5f;
	*y = (b - a + m->height) * 0.5f;
}

/* Hasta donde encaja una granja en un granero, en celdas del juego a cada lado: lo que
 * abarcan sus ocho huecos. */
#define EE_SK_GRANERO_ALCANCE 3.0f

int ee_sk_farm_site(const ee_sk_match *m, int team, float *x, float *y)
{
	float a, b, lejos = 0.0f, px = *x, py = *y;
	int k, granero = -1, hay = 0;
	size_t i;

	al_marco(m, *x, *y, &a, &b);
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		float ga, gb, d;

		if (!e->alive || e->team != team || !es_granero(e->type_id))
			continue;
		al_marco(m, e->x, e->y, &ga, &gb);
		d = fmaxf(fabsf(ga - a), fabsf(gb - b));
		if (d <= EE_SK_GRANERO_ALCANCE && (granero < 0 || d < lejos)) {
			granero = (int)i;
			lejos = d;
		}
	}
	for (k = 0; granero >= 0 && k < EE_GRANJAS_POR_GRANERO; k++) {
		const ee_sk_entity *e = &m->entities[granero];
		float da, db, hx, hy, d;
		ee_sk_footprint h;

		ee_granja_hueco(k, &da, &db);
		hx = e->x + 0.5f * (da + db);
		hy = e->y + 0.5f * (db - da);
		ee_sk_footprint_at(m, EE_SK_FARM_ID, hx, hy, 0.0f, 0.0f, &h);
		if (ee_sk_site_state(m, &h, NULL) != EE_SK_OBRA_OK)
			continue;
		d = (hx - *x) * (hx - *x) + (hy - *y) * (hy - *y);
		if (!hay || d < lejos) {
			hay = 1;
			lejos = d;
			px = hx;
			py = hy;
		}
	}
	*x = px;
	*y = py;
	return hay;
}

/* Menor y mayor altura del terreno bajo la huella, cada media celda del juego. */
static void alturas_huella(const ee_sk_match *m, const ee_sk_footprint *h, float *baja,
		float *alta)
{
	int na = (int)(4.0f * h->medio_a / EE_SK_CELDA_JUEGO + 0.5f);
	int nb = (int)(4.0f * h->medio_b / EE_SK_CELDA_JUEGO + 0.5f), i, j;

	*baja = 1.0e9f;
	*alta = -1.0e9f;
	for (i = 0; i <= na; i++)
		for (j = 0; j <= nb; j++) {
			float a = h->medio_a * (2.0f * (float)i / (float)na - 1.0f);
			float b = h->medio_b * (2.0f * (float)j / (float)nb - 1.0f);
			float z = m->relieve(m->relieve_datos,
				limita(h->x + a * h->eje_x - b * h->eje_y, m->width),
				limita(h->y + a * h->eje_y + b * h->eje_x, m->height));

			if (z < *baja)
				*baja = z;
			if (z > *alta)
				*alta = z;
		}
}

/* 1 si el centro de alguna celda de la huella esta bajo el agua. El borde si
 * puede tocar la orilla, como en los escenarios. */
#define EE_SK_ORILLA (-0.01f)

static int pisa_agua(const ee_sk_match *m, const ee_sk_footprint *h)
{
	int na = (int)(2.0f * h->medio_a / EE_SK_CELDA_JUEGO + 0.5f);
	int nb = (int)(2.0f * h->medio_b / EE_SK_CELDA_JUEGO + 0.5f), i, j;

	for (i = 0; i < na; i++)
		for (j = 0; j < nb; j++) {
			float a = h->medio_a * ((2.0f * (float)i + 1.0f) / (float)na - 1.0f);
			float b = h->medio_b * ((2.0f * (float)j + 1.0f) / (float)nb - 1.0f);

			if (m->relieve(m->relieve_datos,
				limita(h->x + a * h->eje_x - b * h->eje_y, m->width),
				limita(h->y + a * h->eje_y + b * h->eje_x, m->height)) < EE_SK_ORILLA)
				return 1;
		}
	return 0;
}

/* 1 si el centro de alguna celda de la huella cae en ese suelo. */
static int pisa_suelo(const ee_sk_match *m, const ee_sk_footprint *h, int cual)
{
	int na = (int)(2.0f * h->medio_a / EE_SK_CELDA_JUEGO + 0.5f);
	int nb = (int)(2.0f * h->medio_b / EE_SK_CELDA_JUEGO + 0.5f), i, j;

	for (i = 0; i < na; i++)
		for (j = 0; j < nb; j++) {
			float a = h->medio_a * ((2.0f * (float)i + 1.0f) / (float)na - 1.0f);
			float b = h->medio_b * ((2.0f * (float)j + 1.0f) / (float)nb - 1.0f);

			if (m->suelo(m->suelo_datos, limita(h->x + a * h->eje_x - b * h->eje_y, m->width),
				limita(h->y + a * h->eje_y + b * h->eje_x, m->height)) == cual)
				return 1;
		}
	return 0;
}

static int hay_agua(const ee_sk_match *m, float x, float y)
{
	return m->suelo ? m->suelo(m->suelo_datos, x, y) == EE_SK_SUELO_AGUA :
		m->relieve(m->relieve_datos, x, y) < EE_SK_ORILLA;
}

int ee_sk_goes_in_space(uint32_t type_id)
{
	return type_id == EE_SK_SPACE_DOCK_ID || type_id == EE_SK_SPACE_TURRET_ID;
}

int ee_sk_has_space(const ee_sk_match *m)
{
	return m && ee_paths_has(m->caminos, EE_PASO_ESPACIO);
}

/* EE_SK_OBRA_OK si un puerto o un astillero cabe ahi: como en los escenarios, con el centro de todas sus
 * celdas en el agua y tierra firme en alguna de las que lo rodean, para levantarlo y
 * alcanzarlo (228 y 230 de los 234 medidos lo cumplen). El muelle y la torreta espaciales, lo
 * mismo con el vacio: de 5 muelles, 1 lo cumple entero, 2 tienen una celda en tierra y 2
 * estan en tierra, al lado; las torretas medidas flotan casi todas, pero hay que poder levantarlas. */
static int estado_orilla(const ee_sk_match *m, uint32_t type_id, const ee_sk_footprint *h)
{
	int desde[2], hasta[2], cx, cy, tierra = 0, vacio = ee_sk_goes_in_space(type_id);

	if (!m->suelo && (vacio || !m->relieve))
		return vacio ? EE_SK_OBRA_SIN_BORDE : EE_SK_OBRA_OK;
	celdas_huella(m, h->x, h->y, (int)lado_huella(m, type_id), desde, hasta);
	for (cy = desde[1] - 1; cy <= hasta[1] + 1; cy++)
		for (cx = desde[0] - 1; cx <= hasta[0] + 1; cx++) {
			int suya = cx >= desde[0] && cx <= hasta[0] && cy >= desde[1] && cy <= hasta[1];
			float x = ((float)cx + (float)cy - m->height) * 0.5f;
			float y = ((float)cy - (float)cx + m->height) * 0.5f;
			int espacio;

			if (x < 0.0f || y < 0.0f || x > m->width || y > m->height)
				continue;
			espacio = m->suelo && m->suelo(m->suelo_datos, x, y) == EE_SK_SUELO_ESPACIO;
			if (suya && vacio && !espacio)
				return EE_SK_OBRA_SIN_BORDE;
			if (suya && !vacio && (espacio || !hay_agua(m, x, y)))
				return espacio ? EE_SK_OBRA_SOBRE_ESPACIO : EE_SK_OBRA_SIN_ORILLA;
			tierra |= !suya && !espacio && !hay_agua(m, x, y) &&
				(!m->suelo || m->suelo(m->suelo_datos, x, y) != EE_SK_SUELO_RISCO);
		}
	return tierra ? EE_SK_OBRA_OK : vacio ? EE_SK_OBRA_SIN_BORDE : EE_SK_OBRA_SIN_ORILLA;
}

int ee_sk_site_state(const ee_sk_match *m, const ee_sk_footprint *h, int *estorbo)
{
	return estado_sitio(m, 0, h, estorbo);
}

/* El mismo para `type_id`: el puerto y el astillero van en el agua y lo demas, en tierra. */
/* Lo que puede estorbar alrededor de un sitio, para no repasar el mapa entero con cada uno de
 * los que se prueban: en los mapas grandes hay decenas de miles de arboles. */
typedef struct {
	size_t *edificios, *fuentes;
	size_t n_edificios, n_fuentes, caben;
} cerca_de;

/* Lo mismo que descarta ee_sk_footprint_overlap por estar lejos, con `mas` celdas de sobra. */
static int al_alcance(const ee_sk_footprint *a, const ee_sk_footprint *b, float mas)
{
	float dx = b->x - a->x, dy = b->y - a->y;

	mas += a->medio_a + a->medio_b + b->medio_a + b->medio_b;
	return dx * dx + dy * dy <= mas * mas;
}

static void mira_alrededor(const ee_sk_match *m, const ee_sk_footprint *h, float mas, cerca_de *c)
{
	float lejos = mas + h->medio_a + h->medio_b + fuentes_medio(m);
	fuentes_zona zona = fuentes_en(m, h->x - lejos, h->y - lejos, h->x + lejos, h->y + lejos);
	ee_sk_footprint otra;
	size_t i;
	int k;

	c->n_edificios = c->n_fuentes = c->caben = 0;
	c->fuentes = NULL;
	c->edificios = (size_t *)ee_malloc((m->n_entities + 1) * sizeof *c->edificios);
	for (i = 0; i < m->n_entities; i++) {
		if (!m->entities[i].alive || !m->entities[i].building || m->entities[i].ausente > 0.0f)
			continue;
		ee_sk_footprint_of(m, &m->entities[i], &otra);
		if (al_alcance(h, &otra, mas))
			c->edificios[c->n_edificios++] = i;
	}
	while ((k = fuentes_sigue(&zona)) >= 0) {
		if (!(m->sources[k].remaining > 0.0f))
			continue;
		ee_sk_footprint_at(m, m->sources[k].object_id, m->sources[k].x, m->sources[k].y,
			0.0f, 0.0f, &otra);
		if (!al_alcance(h, &otra, mas))
			continue;
		if (c->n_fuentes == c->caben) {
			c->caben = c->caben ? 2 * c->caben : 256;
			c->fuentes = (size_t *)ee_realloc(c->fuentes, c->caben * sizeof *c->fuentes);
		}
		c->fuentes[c->n_fuentes++] = (size_t)k;
	}
}

/* `cerca` NULL: todo el mapa. */
static int estado_entre(const ee_sk_match *m, uint32_t type_id, const ee_sk_footprint *h,
		const cerca_de *cerca, int *estorbo)
{
	size_t n_entidades = cerca ? cerca->n_edificios : m->n_entities, i, k;
	float lejos = h->medio_a + h->medio_b + fuentes_medio(m);
	int tapa = -1, f;
	fuentes_zona zona;
	ee_sk_footprint otra;

	if (estorbo)
		*estorbo = -1;
	if (!ee_sk_footprint_inside(m, h))
		return EE_SK_OBRA_FUERA_DEL_MAPA;
	if (type_id == EE_SK_DOCK_ID || type_id == EE_SK_SHIPYARD_ID || ee_sk_goes_in_space(type_id)) {
		int estado = estado_orilla(m, type_id, h);

		if (estado != EE_SK_OBRA_OK)
			return estado;
	} else {
		if (m->relieve && pisa_agua(m, h))
			return EE_SK_OBRA_SOBRE_AGUA;
		if (m->suelo && pisa_suelo(m, h, EE_SK_SUELO_ESPACIO))
			return EE_SK_OBRA_SOBRE_ESPACIO;
		if (m->suelo && pisa_suelo(m, h, EE_SK_SUELO_RISCO))
			return EE_SK_OBRA_SOBRE_RISCO;
	}
	for (k = 0; k < n_entidades; k++) {
		i = cerca ? cerca->edificios[k] : k;
		if (!m->entities[i].alive || !m->entities[i].building)
			continue;
		ee_sk_footprint_of(m, &m->entities[i], &otra);
		if (ee_sk_footprint_overlap(h, &otra)) {
			if (estorbo)
				*estorbo = (int)i;
			return EE_SK_OBRA_SOBRE_EDIFICIO;
		}
	}
	if (!cerca)
		zona = fuentes_en(m, h->x - lejos, h->y - lejos, h->x + lejos, h->y + lejos);
	for (k = 0;; k++) {
		f = !cerca ? fuentes_sigue(&zona) : k < cerca->n_fuentes ? (int)cerca->fuentes[k] : -1;
		if (f < 0)
			break;
		if (!(m->sources[f].remaining > 0.0f) || (tapa >= 0 && f > tapa))
			continue;
		ee_sk_footprint_at(m, m->sources[f].object_id, m->sources[f].x, m->sources[f].y,
			0.0f, 0.0f, &otra);
		if (!ee_sk_footprint_overlap(h, &otra))
			continue;
		tapa = f; /* de las que estorban, la primera del mapa */
		if (!estorbo)
			break;
		*estorbo = f;
	}
	return tapa >= 0 ? EE_SK_OBRA_SOBRE_RECURSO : EE_SK_OBRA_OK;
}

int estado_sitio(const ee_sk_match *m, uint32_t type_id, const ee_sk_footprint *h, int *estorbo)
{
	return estado_entre(m, type_id, h, NULL, estorbo);
}

/* El sitio de ee_sk_find_site al que, ademas, puede llegar `quien` (o NULL). */
int busca_sitio(const ee_sk_match *m, uint32_t type_id, int margen, int radio,
		const ee_sk_entity *quien, float *x, float *y)
{
	float cx = *x, cy = *y, a = 0.0f, b = 0.0f;
	int r, i, j, clase = 0, zona = 0, hecho = -1;
	ee_sk_footprint h;
	cerca_de cerca;

	if (quien && m->caminos) {
		clase = clase_apretada(clase_de(m, quien));
		al_marco(m, quien->x, quien->y, &a, &b);
		zona = ee_paths_zone(m->caminos, clase, ee_paths_cell(m->caminos, a, b));
	}
	ee_sk_snap_site(m, type_id, &cx, &cy);
	/* ningun sitio de los que se prueban se aleja mas de `radio` celdas */
	ee_sk_footprint_at(m, type_id, cx, cy, 0.0f, 0.0f, &h);
	mira_alrededor(m, &h, (float)radio + 2.0f * (float)margen * EE_SK_CELDA_JUEGO + 1.0f, &cerca);
	/* anillos cuadrados de celdas del marco del juego, de dentro a fuera */
	for (r = 0; r <= radio && hecho; r++)
		for (i = -r; i <= r && hecho; i++)
			for (j = -r; j <= r && hecho; j += (i == -r || i == r || r == 0) ? 1 : 2 * r) {
				float px = cx + 0.5f * (float)(i + j), py = cy + 0.5f * (float)(j - i);

				ee_sk_footprint_at(m, type_id, px, py, 0.0f, 0.0f, &h);
				h.medio_a += (float)margen * EE_SK_CELDA_JUEGO;
				h.medio_b += (float)margen * EE_SK_CELDA_JUEGO;
				if (estado_entre(m, type_id, &h, &cerca, NULL) != EE_SK_OBRA_OK)
					continue;
				if (zona && junto_a_huella(m, clase, zona, (int)lado_huella(m, type_id), px, py,
					a, b) < 0)
					continue;
				*x = px;
				*y = py;
				hecho = 0;
			}
	free(cerca.edificios);
	free(cerca.fuentes);
	return hecho;
}

int ee_sk_find_site(const ee_sk_match *m, uint32_t type_id, int margen, int radio,
		float *x, float *y)
{
	return busca_sitio(m, type_id, margen, radio, NULL, x, y);
}

/* Estado del sitio con el edificio mirando a (dir_x, dir_y). */
static int estado_mirando(const ee_sk_match *m, uint32_t type_id, float x, float y,
		float dir_x, float dir_y, int *estorbo)
{
	ee_sk_footprint h;
	int estado;

	ee_sk_footprint_at(m, type_id, x, y, dir_x, dir_y, &h);
	estado = estado_sitio(m, type_id, &h, estorbo);
	if (estado == EE_SK_OBRA_OK && type_id == EE_SK_AIRPORT_ID && m->relieve) {
		float baja, alta;

		alturas_huella(m, &h, &baja, &alta);
		if (alta - baja > EE_SK_DESNIVEL_PISTA)
			return EE_SK_OBRA_EN_CUESTA;
	}
	return estado;
}

void ee_sk_site_dir(const ee_sk_match *m, uint32_t type_id, float x, float y,
		float *dir_x, float *dir_y)
{
	static const float rumbos[4][2] = {
		{ EE_SK_FRENTE, EE_SK_FRENTE }, { EE_SK_FRENTE, -EE_SK_FRENTE },
		{ -EE_SK_FRENTE, -EE_SK_FRENTE }, { -EE_SK_FRENTE, EE_SK_FRENTE }
	};
	int i, k = 0;

	for (i = 0; type_id == EE_SK_AIRPORT_ID && i < 4; i++)
		if (estado_mirando(m, type_id, x, y, rumbos[i][0], rumbos[i][1], NULL) ==
			EE_SK_OBRA_OK) {
			k = i;
			break;
		}
	*dir_x = rumbos[k][0];
	*dir_y = rumbos[k][1];
}

/* El manual dice que el centro de ciudad no se levanta desde cero, pero dos misiones de la campana
 * de aprendizaje mandan levantar un capitolio: son las que no traen ninguno y no tienen retirada su
 * fila del arbol. Que solo se pueda sin capitolio ni centro de ciudad es una suposicion. */
int ee_sk_can_found(const ee_sk_match *m, int team)
{
	size_t i;

	if (!m || !m->guion || !nodo_tech(m, EE_SK_CAPITAL_ID) ||
		!ee_sk_available(m, team, EE_SK_CAPITAL_ID))
		return 0;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (e->alive && e->team == team && (e->type_id == EE_SK_CAPITAL_ID ||
			e->type_id == EE_SK_TOWN_CENTER_ID))
			return 0;
	}
	return 1;
}

int ee_sk_build_state(const ee_sk_match *m, int team, uint32_t type_id, float x, float y,
		int *estorbo)
{
	const ee_sk_rule *rule = ee_sk_rule_of(m, type_id);
	float cost[7], dir_x, dir_y;
	int estado, quien = -1;

	if (estorbo)
		*estorbo = -1;
	if (!m || team < 0 || team >= m->n_jugadores || !rule || !rule->building ||
		(rule->build_time <= 0.0f && !(type_id == EE_SK_CAPITAL_ID && ee_sk_can_found(m, team))))
		return EE_SK_OBRA_NO_CONSTRUIBLE;
	if (!ee_sk_available(m, team, type_id))
		return EE_SK_OBRA_NO_DISPONIBLE;
	/* las puertas se abren en una muralla: ee_sk_gate_plan */
	if (rule->muro == EE_SK_PUERTA)
		return EE_SK_OBRA_SIN_MURALLA;
	coste_equipo(m, team, rule, cost);
	if (!puede_pagar(m, team, cost))
		return EE_SK_OBRA_FALTAN_RECURSOS;
	if (ee_sk_seen(m, team, x, y) == EE_SIN_EXPLORAR)
		return EE_SK_OBRA_SIN_EXPLORAR;
	ee_sk_site_dir(m, type_id, x, y, &dir_x, &dir_y);
	estado = estado_mirando(m, type_id, x, y, dir_x, dir_y, &quien);
	if (estado == EE_SK_OBRA_SOBRE_EDIFICIO && !lo_conoce(m, team, &m->entities[quien]))
		return EE_SK_OBRA_NO_SE_VE;
	if (estorbo)
		*estorbo = quien;
	return estado;
}

int ee_sk_can_build(const ee_sk_match *m, int team, uint32_t type_id, float x, float y)
{
	return ee_sk_build_state(m, team, type_id, x, y, NULL) == EE_SK_OBRA_OK;
}

/* Manda a un obrero a la obra `sitio`. `puesto` reparte a los de una misma orden
 * alrededor: ocho direcciones fijas (constantes, sin trigonometria de la
 * libreria) y un radio que sale de la huella, para no pisarla, y crece con la
 * tanda. */
static void manda_obrero(ee_sk_match *m, int indice, int sitio, size_t puesto)
{
	static const float puestos[8][2] = {
		{ 1.0f, 0.0f }, { 0.7071f, 0.7071f }, { 0.0f, 1.0f }, { -0.7071f, 0.7071f },
		{ -1.0f, 0.0f }, { -0.7071f, -0.7071f }, { 0.0f, -1.0f }, { 0.7071f, -0.7071f }
	};
	ee_sk_entity *e = &m->entities[indice];
	ee_sk_footprint huella;
	size_t k = puesto % 8;
	float radio;

	/* del aeropuerto, solo el hangar */
	huella.x = m->entities[sitio].x;
	huella.y = m->entities[sitio].y;
	huella.medio_a = 0.5f * (float)lado_huella(m, m->entities[sitio].type_id) *
		EE_SK_CELDA_JUEGO;
	/* los puestos pares dan a una esquina de la huella y los impares, a un lado */
	radio = huella.medio_a * (k % 2 ? 1.0f : 1.4142136f) + 0.3f +
		0.2f * (float)(puesto / 8 < 3 ? puesto / 8 : 3);
	e->state = EE_SK_BUILD;
	e->modo = EE_SK_MODO_DERECHO;
	e->target = -1;
	e->source = -1;
	e->build_site = sitio;
	e->goal_x = limita(huella.x + puestos[k][0] * radio, (float)m->width);
	e->goal_y = limita(huella.y + puestos[k][1] * radio, (float)m->height);
}

/* 1 si `indice` es una unidad viva del equipo. */
static int es_unidad_de(const ee_sk_match *m, int team, int indice)
{
	return indice >= 0 && (size_t)indice < m->n_entities && m->entities[indice].alive &&
		m->entities[indice].team == team && !m->entities[indice].building &&
		!m->entities[indice].aire && !ee_sk_aboard(&m->entities[indice]);
}

/* Deja la entidad como una obra sin empezar: poca vida, que gana con la obra. */
static void empieza_obra(ee_sk_entity *e, float obra, const float *pagado)
{
	int i;

	for (i = 0; i < 7; i++)
		e->pagado[i] = pagado ? pagado[i] : 0.0f;
	e->under_construction = 1;
	e->build_total = obra;
	e->build_left = obra;
	e->hp = e->max_hp * 0.1f;
}

int ee_sk_is_builder(const ee_sk_match *m, const ee_sk_entity *e)
{
	const ee_economy_object *o, *ciudadano;

	if (!e->alive || e->building || ee_sk_aboard(e))
		return 0;
	if (e->type_id == EE_SK_CITIZEN_ID)
		return 1;
	o = m->economy ? ee_economy_get(m->economy, e->type_id) : NULL;
	ciudadano = m->economy ? ee_economy_get(m->economy, EE_SK_CITIZEN_ID) : NULL;
	return o && ciudadano && o->population > 0 && o->family == ciudadano->family;
}

int ee_sk_order_work(ee_sk_match *m, int team, const int *sel, size_t n, int sitio)
{
	size_t i;
	int van = 0;

	if (!m || !sel || sitio < 0 || (size_t)sitio >= m->n_entities ||
		!m->entities[sitio].alive || m->entities[sitio].team != team ||
		!m->entities[sitio].under_construction)
		return 0;
	for (i = 0; i < n; i++)
		if (es_unidad_de(m, team, sel[i]) && ee_sk_is_builder(m, &m->entities[sel[i]])) {
			manda_obrero(m, sel[i], sitio, i);
			van++;
		}
	return van;
}

int ee_sk_order_build(ee_sk_match *m, int team, const int *sel, size_t n,
		uint32_t type_id, float x, float y)
{
	const ee_sk_rule *rule = ee_sk_rule_of(m, type_id);
	float cost[7], dir_x, dir_y;
	int sitio;

	if (!m || !sel || !ee_sk_can_build(m, team, type_id, x, y))
		return -1;
	ee_sk_site_dir(m, type_id, x, y, &dir_x, &dir_y);
	sitio = ee_sk_spawn(m, type_id, team, x, y);
	if (sitio < 0)
		return -1;
	m->entities[sitio].dir_x = dir_x;
	m->entities[sitio].dir_y = dir_y;
	coste_equipo(m, team, rule, cost);
	paga(m, team, cost);
	empieza_obra(&m->entities[sitio], tiempo_equipo(m, team, rule), cost);
	if (m->muros_cambio)
		ee_sk_walls_refresh(m);
	(void)ee_sk_order_work(m, team, sel, n, sitio);
	return sitio;
}

/* ---------------------------------------------------------------- murallas */

/* Hasta donde busca un obrero el siguiente tramo, en celdas de la rejilla. */
#define EE_SK_RADIO_TRAMO 12.0f

/* Murallas del mapa en el marco del juego: indice de entidad + 1 por celda. */
typedef struct {
	const ee_sk_match *m;
	uint16_t *celda;
	int lado;
	int team;
	int muro; /* lo que se busca: EE_SK_MURALLA, EE_SK_PUERTA o 0 (las dos) */
} rejilla_muros;

static void celda_de(const ee_sk_match *m, float x, float y, int *cx, int *cy)
{
	float a, b;

	al_marco(m, x, y, &a, &b);
	*cx = (int)floorf(a);
	*cy = (int)floorf(b);
}

static void centro_de_celda(const ee_sk_match *m, int cx, int cy, float *x, float *y)
{
	*x = ((float)cx + (float)cy - m->height) * 0.5f;
	*y = ((float)cy - (float)cx + m->height) * 0.5f;
}

static void llena_rejilla(const ee_sk_match *m, int team, rejilla_muros *r)
{
	size_t i;

	r->m = m;
	r->team = team;
	r->muro = 0;
	r->lado = (int)(m->width + m->height) + 2;
	r->celda = (uint16_t *)ee_calloc((size_t)r->lado * (size_t)r->lado, sizeof *r->celda);
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		int cx, cy;

		if (!e->alive || !e->muro || e->team != team)
			continue;
		celda_de(m, e->x, e->y, &cx, &cy);
		if (cx >= 0 && cy >= 0 && cx < r->lado && cy < r->lado)
			r->celda[(size_t)cy * (size_t)r->lado + (size_t)cx] = (uint16_t)(i + 1);
	}
}

/* Entidad de la muralla en esa celda, o -1. */
static int muro_en(const rejilla_muros *r, int cx, int cy)
{
	int i;

	if (cx < 0 || cy < 0 || cx >= r->lado || cy >= r->lado)
		return -1;
	i = r->celda[(size_t)cy * (size_t)r->lado + (size_t)cx] - 1;
	return i >= 0 && (!r->muro || r->m->entities[i].muro == r->muro) ? i : -1;
}

static int hay_muro(void *datos, int cx, int cy)
{
	return muro_en((const rejilla_muros *)datos, cx, cy) >= 0;
}

/* Puerta a la que pertenece la celda: la fila de celdas de puerta mas larga que
 * pasa por ella, de cinco en cinco. */
static void coloca_puerta(rejilla_muros *r, ee_sk_entity *e, int cx, int cy)
{
	int d, dir = 0, largo = 0, pos = 0;

	r->muro = EE_SK_PUERTA;
	for (d = 0; d < 4; d++) {
		int dx = ee_muro_dir[d][0], dy = ee_muro_dir[d][1], antes = 0, despues = 0;

		while (hay_muro(r, cx - (antes + 1) * dx, cy - (antes + 1) * dy))
			antes++;
		while (hay_muro(r, cx + (despues + 1) * dx, cy + (despues + 1) * dy))
			despues++;
		if (antes + despues + 1 > largo) {
			largo = antes + despues + 1;
			pos = antes;
			dir = d;
		}
	}
	e->puerta = e->grupo = 0;
	e->pieza = EE_MURO_RECTO;
	if (pos - pos % EE_PUERTA_CELDAS + EE_PUERTA_CELDAS > largo)
		return; /* puerta incompleta: se queda como la puso el escenario */
	pos %= EE_PUERTA_CELDAS;
	e->puerta = pos + 1;
	e->grupo = 1 + muro_en(r, cx - pos * ee_muro_dir[dir][0], cy - pos * ee_muro_dir[dir][1]);
	e->pieza = dir % 2 ? EE_MURO_DIAGONAL : EE_MURO_RECTO;
	/* los postes de las dos puntas miran hacia dentro */
	ee_muro_dir_rejilla(pos == EE_PUERTA_CELDAS - 1 ? dir + 4 : dir, &e->dir_x, &e->dir_y);
}

void ee_sk_walls_refresh(ee_sk_match *m)
{
	size_t i;
	int team;

	if (!m)
		return;
	m->muros_cambio = 0;
	for (team = 0; team < m->n_jugadores; team++) {
		rejilla_muros r;

		for (i = 0; i < m->n_entities; i++)
			if (m->entities[i].alive && m->entities[i].muro && m->entities[i].team == team)
				break;
		if (i == m->n_entities)
			continue;
		llena_rejilla(m, team, &r);
		for (; i < m->n_entities; i++) {
			ee_sk_entity *e = &m->entities[i];
			int cx, cy, dir;

			if (!e->alive || !e->muro || e->team != team)
				continue;
			celda_de(m, e->x, e->y, &cx, &cy);
			if (e->muro == EE_SK_PUERTA) {
				coloca_puerta(&r, e, cx, cy);
				continue;
			}
			r.muro = 0;
			e->pieza = ee_muro_pieza(ee_muro_enlaces(hay_muro, &r, cx, cy), &dir);
			ee_muro_dir_rejilla(dir, &e->dir_x, &e->dir_y);
		}
		free(r.celda);
	}
	rehace_caminos(m);
}

/* 1 si `e` es una de las celdas de la puerta `grupo`. */
static int de_la_puerta(const ee_sk_entity *e, int team, int grupo)
{
	return e->alive && e->grupo == grupo && e->team == team;
}

uint32_t ee_sk_wall_type(const ee_sk_match *m, int team, int muro)
{
	uint32_t mejor = 0;
	size_t i, n;
	const ee_sk_rule *r = tabla_reglas(m, &n);

	for (i = 0; i < n; i++) {
		if (r[i].muro != muro || r[i].mejora == 2)
			continue;
		if (!mejor || ee_sk_available(m, team, r[i].object_id))
			mejor = r[i].object_id;
	}
	return mejor;
}

/* La muralla que se levanta: la empalizada, que no sube de nivel, o la de piedra. */
static uint32_t tipo_muralla(const ee_sk_match *m, int team, int madera)
{
	return madera && nodo_tech(m, EE_SK_WOOD_WALL_ID) && ee_sk_rule_of(m, EE_SK_WOOD_WALL_ID) ?
		EE_SK_WOOD_WALL_ID : ee_sk_wall_type(m, team, EE_SK_MURALLA);
}

size_t ee_sk_wall_plan(const ee_sk_match *m, int team, float x0, float y0, float x1,
		float y1, ee_sk_wall_cell *tramos, size_t max)
{
	return ee_sk_wall_plan_of(m, team, 0, x0, y0, x1, y1, tramos, max);
}

int ee_sk_order_wall(ee_sk_match *m, int team, const int *sel, size_t n, float x0,
		float y0, float x1, float y1)
{
	return ee_sk_order_wall_of(m, team, sel, n, 0, x0, y0, x1, y1);
}

size_t ee_sk_wall_plan_of(const ee_sk_match *m, int team, int madera, float x0, float y0, float x1,
		float y1, ee_sk_wall_cell *tramos, size_t max)
{
	int celdas[EE_SK_WALL_CELLS][2], cx0, cy0, cx1, cy1, disponible;
	float cost[7], gasto[7] = { 0 };
	uint32_t tipo;
	size_t n, i;
	int k;

	if (!m || !tramos || team < 0 || team >= m->n_jugadores)
		return 0;
	tipo = tipo_muralla(m, team, madera);
	disponible = ee_sk_available(m, team, tipo);
	coste_equipo(m, team, ee_sk_rule_of(m, tipo), cost);
	celda_de(m, x0, y0, &cx0, &cy0);
	celda_de(m, x1, y1, &cx1, &cy1);
	n = ee_muro_linea(cx0, cy0, cx1, cy1, celdas, max < EE_SK_WALL_CELLS ? max :
		EE_SK_WALL_CELLS);
	for (i = 0; i < n; i++) {
		ee_sk_wall_cell *t = &tramos[i];
		ee_sk_footprint h;
		int estorbo, pagable = 1;

		centro_de_celda(m, celdas[i][0], celdas[i][1], &t->x, &t->y);
		if (!disponible) {
			t->estado = EE_SK_OBRA_NO_DISPONIBLE;
			continue;
		}
		if (ee_sk_seen(m, team, t->x, t->y) == EE_SIN_EXPLORAR) {
			t->estado = EE_SK_OBRA_SIN_EXPLORAR;
			continue;
		}
		ee_sk_footprint_at(m, tipo, t->x, t->y, 0.0f, 0.0f, &h);
		t->estado = ee_sk_site_state(m, &h, &estorbo);
		if (t->estado == EE_SK_OBRA_SOBRE_EDIFICIO && m->entities[estorbo].muro &&
			m->entities[estorbo].team == team)
			t->estado = EE_SK_OBRA_YA_HAY_MURO;
		else if (t->estado == EE_SK_OBRA_SOBRE_EDIFICIO &&
			!lo_conoce(m, team, &m->entities[estorbo]))
			t->estado = EE_SK_OBRA_NO_SE_VE;
		if (t->estado != EE_SK_OBRA_OK)
			continue;
		for (k = 0; k < 7; k++)
			if (gasto[k] + cost[k] > m->stock[team][k])
				pagable = 0;
		if (!pagable) {
			t->estado = EE_SK_OBRA_FALTAN_RECURSOS;
			continue;
		}
		for (k = 0; k < 7; k++)
			gasto[k] += cost[k];
	}
	return n;
}

/* Tramo de muralla propia sin terminar mas cercano al obrero, mejor uno en el
 * que no trabaje nadie; de `lista` si se da y, si no, de los que haya cerca. -1
 * si no hay. */
static int tramo_pendiente(const ee_sk_match *m, const ee_sk_entity *e, const int *lista,
		size_t n)
{
	size_t total = lista ? n : m->n_entities, i, j;
	float mejor_d = 0.0f;
	int mejor = -1, mejor_ocupado = 0;

	for (i = 0; i < total; i++) {
		int indice = lista ? lista[i] : (int)i, ocupado = 0;
		const ee_sk_entity *s = &m->entities[indice];
		float dx = s->x - e->x, dy = s->y - e->y, d = dx * dx + dy * dy;

		if (!s->alive || !s->muro || !s->under_construction || s->team != e->team)
			continue;
		if (!lista && d > EE_SK_RADIO_TRAMO * EE_SK_RADIO_TRAMO)
			continue;
		if (mejor >= 0 && !mejor_ocupado && d >= mejor_d)
			continue;
		for (j = 0; j < m->n_entities && !ocupado; j++)
			ocupado = &m->entities[j] != e && m->entities[j].alive &&
				m->entities[j].state == EE_SK_BUILD && m->entities[j].build_site == indice;
		if (mejor < 0 || ocupado < mejor_ocupado || (ocupado == mejor_ocupado && d < mejor_d)) {
			mejor = indice;
			mejor_d = d;
			mejor_ocupado = ocupado;
		}
	}
	return mejor;
}

int ee_sk_order_wall_of(ee_sk_match *m, int team, const int *sel, size_t n, int madera, float x0,
		float y0, float x1, float y1)
{
	ee_sk_wall_cell tramos[EE_SK_WALL_CELLS];
	int nuevos[EE_SK_WALL_CELLS];
	const ee_sk_rule *rule;
	size_t total, i, puestos = 0;
	float cost[7];

	if (!m || !sel)
		return 0;
	total = ee_sk_wall_plan_of(m, team, madera, x0, y0, x1, y1, tramos, EE_SK_WALL_CELLS);
	if (!total)
		return 0;
	rule = ee_sk_rule_of(m, tipo_muralla(m, team, madera));
	coste_equipo(m, team, rule, cost);
	for (i = 0; i < total; i++) {
		int sitio;

		if (tramos[i].estado != EE_SK_OBRA_OK)
			continue;
		sitio = ee_sk_spawn(m, rule->object_id, team, tramos[i].x, tramos[i].y);
		if (sitio < 0)
			break; /* no caben mas entidades */
		paga(m, team, cost);
		empieza_obra(&m->entities[sitio], tiempo_equipo(m, team, rule), cost);
		nuevos[puestos++] = sitio;
	}
	ee_sk_walls_refresh(m);
	/* los obreros se reparten entre los tramos */
	for (i = 0; puestos && i < n; i++)
		if (es_unidad_de(m, team, sel[i]) && ee_sk_is_builder(m, &m->entities[sel[i]])) {
			m->entities[sel[i]].state = EE_SK_IDLE;
			manda_obrero(m, sel[i], tramo_pendiente(m, &m->entities[sel[i]], nuevos,
				puestos), i);
		}
	return (int)puestos;
}

/* La puerta que toca en esa muralla: en una empalizada, la suya. */
static uint32_t tipo_puerta(const ee_sk_match *m, int team, int tramo)
{
	return m->entities[tramo].type_id == EE_SK_WOOD_WALL_ID && nodo_tech(m, EE_SK_WOOD_GATE_ID) ?
		EE_SK_WOOD_GATE_ID : ee_sk_wall_type(m, team, EE_SK_PUERTA);
}

/* Celdas de la puerta que se abriria en la muralla que pasa por (x, y), con los
 * indices de sus tramos. */
static int plan_puerta(const ee_sk_match *m, int team, float x, float y,
		float centros[EE_PUERTA_CELDAS][2], int tramos[EE_PUERTA_CELDAS])
{
	const ee_sk_rule *rule;
	rejilla_muros r;
	int celdas[EE_PUERTA_CELDAS][2], cx, cy, dir, i, vale;
	float cost[7];

	if (!m || team < 0 || team >= m->n_jugadores)
		return EE_SK_OBRA_NO_CONSTRUIBLE;
	rule = ee_sk_rule_of(m, ee_sk_wall_type(m, team, EE_SK_PUERTA));
	if (!ee_sk_available(m, team, rule->object_id))
		return EE_SK_OBRA_NO_DISPONIBLE;
	celda_de(m, x, y, &cx, &cy);
	llena_rejilla(m, team, &r);
	/* junto a otra puerta, sus celdas no cuentan para esta, pero en las puntas
	 * solo puede haber muralla en la misma linea */
	r.muro = EE_SK_MURALLA;
	dir = ee_muro_sitio_puerta(hay_muro, &r, cx, cy, celdas);
	vale = dir >= 0;
	r.muro = 0;
	for (i = 0; vale && i < EE_PUERTA_CELDAS; i++) {
		if (ee_muro_enlaces(hay_muro, &r, celdas[i][0], celdas[i][1]) & ~(0x11u << dir))
			vale = 0;
		tramos[i] = muro_en(&r, celdas[i][0], celdas[i][1]);
		centro_de_celda(m, celdas[i][0], celdas[i][1], &centros[i][0], &centros[i][1]);
	}
	free(r.celda);
	if (!vale)
		return EE_SK_OBRA_SIN_MURALLA;
	rule = ee_sk_rule_of(m, tipo_puerta(m, team, tramos[EE_PUERTA_CELDAS / 2]));
	coste_equipo(m, team, rule, cost);
	return puede_pagar(m, team, cost) ? EE_SK_OBRA_OK : EE_SK_OBRA_FALTAN_RECURSOS;
}

int ee_sk_gate_plan(const ee_sk_match *m, int team, float x, float y,
		float celdas[EE_PUERTA_CELDAS][2])
{
	int tramos[EE_PUERTA_CELDAS];

	return plan_puerta(m, team, x, y, celdas, tramos);
}

int ee_sk_order_gate(ee_sk_match *m, int team, const int *sel, size_t n, float x, float y)
{
	float centros[EE_PUERTA_CELDAS][2], cost[7];
	int tramos[EE_PUERTA_CELDAS], i;
	const ee_sk_rule *rule;
	ee_sk_stats stats;

	if (!m || !sel || plan_puerta(m, team, x, y, centros, tramos) != EE_SK_OBRA_OK)
		return -1;
	rule = ee_sk_rule_of(m, tipo_puerta(m, team, tramos[EE_PUERTA_CELDAS / 2]));
	coste_equipo(m, team, rule, cost);
	paga(m, team, cost);
	for (i = 0; i < EE_PUERTA_CELDAS; i++) {
		ee_sk_entity *e = &m->entities[tramos[i]];

		/* la muralla que era, por si se cancela */
		e->antes_tipo = e->type_id;
		e->antes_vida = e->max_hp > 0.0f ? e->hp / e->max_hp : 1.0f;
		e->antes_total = e->build_total;
		e->antes_left = e->under_construction ? e->build_left : 0.0f;
		memcpy(e->antes_pagado, e->pagado, sizeof e->pagado);
		e->type_id = rule->object_id;
		e->muro = EE_SK_PUERTA;
		ee_sk_stats_team(m, team, e->type_id, 1, &stats);
		e->max_hp = stats.hp;
		e->selected = 0;
		/* el precio de la puerta lo lleva su celda central */
		empieza_obra(e, tiempo_equipo(m, team, rule), i == EE_PUERTA_CELDAS / 2 ? cost : NULL);
	}
	ee_sk_walls_refresh(m);
	(void)ee_sk_order_work(m, team, sel, n, tramos[EE_PUERTA_CELDAS / 2]);
	return tramos[EE_PUERTA_CELDAS / 2];
}

int ee_sk_lock_gate(ee_sk_match *m, int team, int indice, int bloqueada)
{
	int grupo;
	size_t i;

	if (!m || indice < 0 || (size_t)indice >= m->n_entities)
		return -1;
	grupo = m->entities[indice].grupo;
	if (!m->entities[indice].alive || m->entities[indice].team != team || !grupo ||
		m->entities[indice].under_construction)
		return -1;
	for (i = 0; i < m->n_entities; i++)
		if (de_la_puerta(&m->entities[i], team, grupo))
			m->entities[i].bloqueada = bloqueada != 0;
	rehace_caminos(m);
	return 0;
}

/* Vida que tendria la obra a estas alturas si nadie la hubiera tocado. */
static float vida_de_obra(const ee_sk_entity *s)
{
	return s->max_hp * (0.1f + 0.9f * (1.0f - s->build_left / s->build_total));
}

/* La celda de una puerta en obras vuelve a ser la muralla que era; los golpes que se ha
 * llevado mientras tanto le cuentan. */
static void vuelve_a_muralla(ee_sk_match *m, ee_sk_entity *e)
{
	float entera = e->build_total > 0.0f ? vida_de_obra(e) : e->max_hp, queda = 1.0f;
	ee_sk_stats stats;

	if (entera > 0.0f && e->hp < entera)
		queda = e->hp / entera;
	ee_sk_stats_team(m, e->team, e->antes_tipo, 1, &stats);
	e->type_id = e->antes_tipo;
	e->muro = EE_SK_MURALLA;
	e->grupo = 0;
	e->puerta = 0;
	e->abertura = 0.0f;
	e->bloqueada = 0;
	e->max_hp = stats.hp;
	e->hp = stats.hp * e->antes_vida * queda;
	e->build_total = e->antes_total;
	e->build_left = e->antes_left;
	e->under_construction = e->antes_left > 0.0f;
	memcpy(e->pagado, e->antes_pagado, sizeof e->pagado);
	e->antes_tipo = 0;
	e->selected = 0;
}

int ee_sk_cancel_work(ee_sk_match *m, int team, int sitio, float devuelto[7])
{
	ee_sk_entity *s;
	int grupo;
	size_t i;

	if (!m || sitio < 0 || (size_t)sitio >= m->n_entities)
		return -1;
	s = &m->entities[sitio];
	if (!s->alive || s->team != team || !s->building || !s->under_construction)
		return -1;
	grupo = s->grupo;
	for (i = grupo ? 0 : (size_t)sitio; i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];

		if (grupo ? !de_la_puerta(e, team, grupo) : i != (size_t)sitio)
			continue;
		if (e->build_total > 0.0f)
			devuelve(m, team, e->pagado, e->build_left / e->build_total, devuelto);
		if (e->antes_tipo)
			vuelve_a_muralla(m, e);
		else
			derriba(e);
		if (e->muro)
			m->muros_cambio = 1;
		m->estorbos_cambio = 1;
		if (!grupo)
			break;
	}
	if (m->muros_cambio)
		ee_sk_walls_refresh(m);
	return 0;
}

/* La regla con el precio del edificio. Un centro de ciudad no se levanta: vale lo que el
 * asentamiento del que sale, y un granero lleno, lo que el vacio. */
static const ee_sk_rule *regla_de_reparar(const ee_sk_match *m, uint32_t type_id)
{
	const ee_sk_rule *rule = ee_sk_rule_of(m, type_id);

	if (!rule && type_id == EE_SK_TOWN_CENTER_ID)
		rule = ee_sk_rule_of(m, EE_SK_SETTLEMENT_ID);
	if (!rule && type_id == EE_GRANERO_MEJORADO_ID)
		rule = ee_sk_rule_of(m, EE_SK_GRANARY_ID);
	return rule;
}

int ee_sk_can_repair(const ee_sk_match *m, int team, int edificio)
{
	const ee_sk_entity *e;

	if (!m || edificio < 0 || (size_t)edificio >= m->n_entities)
		return 0;
	e = &m->entities[edificio];
	return e->alive && e->building && e->team == team && !e->under_construction &&
		e->hp < e->max_hp && regla_de_reparar(m, e->type_id) != NULL;
}

int ee_sk_order_repair(ee_sk_match *m, int team, const int *sel, size_t n, int edificio)
{
	size_t i;
	int van = 0;

	if (!sel || !ee_sk_can_repair(m, team, edificio))
		return 0;
	for (i = 0; i < n; i++)
		if (es_unidad_de(m, team, sel[i]) && ee_sk_is_builder(m, &m->entities[sel[i]])) {
			manda_obrero(m, sel[i], edificio, i);
			m->entities[sel[i]].state = EE_SK_REPAIR;
			van++;
		}
	return van;
}

/* ----------------------------------------------------------------- combate */

float distancia(const ee_sk_match *m, const ee_sk_entity *e, int indice)
{
	float dx = m->entities[indice].x - e->x;
	float dy = m->entities[indice].y - e->y;

	/* a un edificio se le alcanza desde sus paredes, que van a 45 grados en la
	 * rejilla, y no desde el centro */
	if (m->entities[indice].building) {
		float medio = 0.5f * (float)lado_huella(m, m->entities[indice].type_id);
		float a = fabsf(dx - dy) - medio, b = fabsf(dx + dy) - medio;

		dx = a > 0.0f ? a * EE_SK_CELDA_JUEGO : 0.0f;
		dy = b > 0.0f ? b * EE_SK_CELDA_JUEGO : 0.0f;
	}
	return sqrtf(dx * dx + dy * dy);
}

/* 1 si uno de los dos es un animal al que el guion ha mandado atacar, y el otro no es del mundo. */
static int fiera(const ee_sk_match *m, const ee_sk_entity *e, const ee_sk_entity *o)
{
	return m->guion && (e->team == m->guion->mundo) != (o->team == m->guion->mundo) &&
		((e->marcas | o->marcas) & EE_SK_MARCA_HOSTIL) && ee_sk_enemigos(m, e->team, o->team);
}

/* Se queda con el enemigo `i` si esta mas cerca; a igualdad, el de menor indice. Los que
 * estan a mas de `libre` solo valen si puede llegar hasta ellos. */
static void mira_enemigo(const ee_sk_match *m, const ee_sk_entity *e, int i, int con_murallas,
		float libre, int *mejor, float *mejor_d)
{
	const ee_sk_entity *o = &m->entities[i];
	float d;

	if (!o->alive || (!es_rival(m, e->team, o->team) && !fiera(m, e, o)) || (o->muro && !con_murallas))
		return;
	d = distancia(m, e, i);
	if ((d < *mejor_d || (d == *mejor_d && i < *mejor)) && ee_sk_can_hit(m, e, o) &&
		(d <= libre || ee_sk_reaches(m, e, i))) {
		*mejor_d = d;
		*mejor = i;
	}
}

static void mira_casilla(const ee_sk_match *m, const ee_sk_entity *e, int i, int con_murallas,
		float libre, int *mejor, float *mejor_d)
{
	for (; i >= 0; i = m->indice->siguiente[i])
		mira_enemigo(m, e, i, con_murallas, libre, mejor, mejor_d);
}

int enemigo_mas_cercano(const ee_sk_match *m, const ee_sk_entity *e, float alcance,
		float libre, int con_murallas, float *dist)
{
	int mejor = -1;
	float mejor_d = alcance;

	if (m->indice && m->indice->activo) {
		const ee_sk_indice *x = m->indice;
		int cx = columna(x, e->x), cy = fila(x, e->y), r, i, j, k;

		/* anillos de casillas de dentro a fuera, hasta que ninguno pueda mejorar */
		for (r = 0; r < x->columnas || r < x->filas; r++) {
			if ((float)(r - 1) * EE_SK_CASILLA - x->mayor_medio > mejor_d + 0.01f)
				break;
			for (j = cy - r; j <= cy + r; j++) {
				int salto = j == cy - r || j == cy + r || !r ? 1 : 2 * r;

				if (j < 0 || j >= x->filas)
					continue;
				for (i = cx - r; i <= cx + r; i += salto)
					for (k = 0; i >= 0 && i < x->columnas && k < m->n_jugadores; k++)
						if (es_rival(m, e->team, k) || (m->guion && k != e->team))
							mira_casilla(m, e, x->cabeza[k][j * x->columnas + i],
								con_murallas, libre, &mejor, &mejor_d);
			}
		}
	} else {
		size_t i;

		for (i = 0; i < m->n_entities; i++)
			mira_enemigo(m, e, (int)i, con_murallas, libre, &mejor, &mejor_d);
	}
	*dist = mejor_d;
	return mejor;
}

void derriba(ee_sk_entity *e)
{
	e->hp = 0.0f;
	e->alive = 0;
	e->selected = 0;
	e->state = EE_SK_IDLE;
	e->target = -1;
	e->source = -1;
}

/* Los aviones posados caen con su base; los que vuelan se quedan sin
 * base y buscaran otra. */
static void pierde_base(ee_sk_match *m, int base)
{
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		ee_sk_entity *a = &m->entities[i];

		if (!a->alive || a->aire != EE_AIR_PLANE || a->base != base)
			continue;
		if (a->altura <= 0.0f) {
			m->perdidas[a->team]++;
			derriba(a);
		}
		a->base = EE_SK_BASE_PERDIDA;
	}
}

/* Otro capitolio terminado del equipo, o -1. */
/* Lo que hace de capital cuando cae: otro capitolio; si no hay, un centro de ciudad; y si
 * tampoco, un puerto o un astillero. -1 si no queda nada de eso terminado. */
static int otra_capital(const ee_sk_match *m, int team)
{
	static const uint32_t valen[] = {
		EE_SK_CAPITAL_ID, EE_SK_TOWN_CENTER_ID, EE_SK_DOCK_ID, EE_SK_SHIPYARD_ID
	};
	size_t i, k, mejor = sizeof valen / sizeof valen[0];
	int cual = -1;

	for (i = 0; i < m->n_entities && mejor; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive || !e->building || e->team != team || e->under_construction)
			continue;
		for (k = 0; k < mejor; k++)
			if (e->type_id == valen[k]) {
				mejor = k;
				cual = (int)i;
			}
	}
	return cual;
}

/* Un capitolio nuevo es la capital si el equipo no tenia, o si hacia de ella otro edificio. */
static void estrena_capitolio(ee_sk_match *m, int indice)
{
	int *capital = &m->capital[m->entities[indice].team];

	if (*capital < 0 || m->entities[*capital].type_id != EE_SK_CAPITAL_ID)
		*capital = indice;
}

static void dana_entidad(ee_sk_match *m, int indice, float cantidad)
{
	ee_sk_entity *o = &m->entities[indice];

	o->hp -= cantidad;
	if (o->hp <= 0.0f) {
		if (!o->building)
			m->perdidas[o->team]++;
		else if (!o->muro && !o->under_construction)
			m->derribados[o->team]++;
		derriba(o);
		civ_cae(m, o);
		if (m->religion && o->type_id == EE_SK_FURIA_ID)
			apunta_estallido(m, o);
		if (o->muro)
			m->muros_cambio = 1;
		if (o->building)
			m->estorbos_cambio = 1;
		/* si era la capital de su equipo, el equipo se queda sin ella: el
		 * hueco se reciclara y no debe seguir produciendo desde ahi */
		if (indice == m->capital[o->team])
			m->capital[o->team] = otra_capital(m, o->team);
		if (o->type_id == EE_SK_AIRPORT_ID || ee_sk_is_carrier(o))
			pierde_base(m, indice);
		if (o->dentro > 0 && !o->building)
			hunde_pasajeros(m, indice);
		else if (o->dentro > 0 && ee_sk_is_shelter(o))
			(void)evacua(m, indice, 1);
	}
}

/* La parte de un golpe que para el blindaje de un portaaviones. */
float ee_sk_plating(const ee_sk_match *m, int team, uint32_t type_id)
{
	const ee_economy_object *o = m && m->economy ? ee_economy_get(m->economy, type_id) : NULL;

	return !o || !(o->plating > 0.0f) ? 0.0f : fminf(o->plating * (1.0f +
		parte_mejorada(m, team, type_id, EE_MEJORA_BLINDAJE) +
		ee_sk_civ_part(m, team, type_id, EE_CIV_ARMADURA)), EE_BLINDAJE_TOPE);
}

/* Con `aguanta`, la moral y el blindaje le quitan parte. */
static void dana_con(ee_sk_match *m, int indice, float cantidad, int aguanta)
{
	ee_sk_entity *o;

	if (indice < 0 || (size_t)indice >= m->n_entities)
		return;
	o = &m->entities[indice];
	if (!o->alive || o->ausente > 0.0f || (m->guion && (m->guion->cine ||
		(o->marcas & (EE_SK_MARCA_CONGELADA | EE_SK_MARCA_ADORNO)))))
		return;
	m->golpes[o->team]++;
	m->golpe_en[o->team] = o->type_id;
	m->golpe_x[o->team] = o->x;
	m->golpe_y[o->team] = o->y;
	if (o->grupo) {
		/* las celdas de una puerta reciben el dano a la vez y caen juntas */
		int equipo = o->team, grupo = o->grupo;
		size_t i;

		for (i = 0; i < cuantos(m, LISTA_MUROS); i++)
			if (de_la_puerta(&m->entities[cual(m, LISTA_MUROS, i)], equipo, grupo))
				dana_entidad(m, (int)cual(m, LISTA_MUROS, i), cantidad);
		return;
	}
	if (aguanta && o->pulso > 0.0f)
		cantidad *= EE_SK_PULSO_DANO;
	if (aguanta && o->escudo > 0.0f) {
		float para = cantidad * EE_SK_ESCUDO_PARTE;

		if (para >= o->escudo_resto) {
			para = o->escudo_resto;
			o->escudo = 0.0f;
		}
		o->escudo_resto -= para;
		cantidad -= para;
	}
	if (aguanta)
		cantidad *= 1.0f - ee_sk_plating(m, o->team, o->type_id);
	/* la moral es aguante: con cuatro puntos hace falta un 40 % mas de dano */
	dana_entidad(m, indice, aguanta ? cantidad / (1.0f + EE_SK_MORAL_AGUANTE *
		(float)ee_sk_morale(m, indice)) : cantidad);
}

void dana(ee_sk_match *m, int indice, float cantidad)
{
	dana_con(m, indice, cantidad, 1);
}

void dana_sin_moral(ee_sk_match *m, int indice, float cantidad)
{
	dana_con(m, indice, cantidad, 0);
}

/* Pasa en la rejilla de unos a otros. */
static void cambia_en_el_indice(ee_sk_indice *x, int i, int antes, int team)
{
	int casilla = x->casilla[i];

	if (casilla < 0)
		return;
	if (x->anterior[i] >= 0)
		x->siguiente[x->anterior[i]] = x->siguiente[i];
	else
		x->cabeza[antes][casilla] = x->siguiente[i];
	if (x->siguiente[i] >= 0)
		x->anterior[x->siguiente[i]] = x->anterior[i];
	enlaza(x, team, i, casilla);
}

void cambia_de_dueno(ee_sk_match *m, int indice, int team)
{
	ee_sk_entity *e = &m->entities[indice];
	struct ee_sk_religion *r = m->religion;
	int antes = e->team;
	size_t i;

	if (antes == team)
		return;
	cierra_cola(m, indice);
	if (ee_sk_is_shelter(e))
		(void)evacua(m, indice, 1);
	/* los pasajeros van con su transporte */
	for (i = 0; !e->building && e->dentro > 0 && i < m->n_entities; i++) {
		ee_sk_entity *a = &m->entities[i];
		int puesto = a->ronda_va;

		if (!a->alive || a->a_bordo != indice + 1)
			continue;
		cambia_de_dueno(m, (int)i, team);
		a->state = EE_SK_ABOARD;
		a->ronda_va = puesto;
	}
	/* los aviones posados van con su base; los que vuelan, se quedan sin ella */
	for (i = 0; e->building && i < m->n_entities; i++) {
		ee_sk_entity *a = &m->entities[i];

		if (!a->alive || a->aire != EE_AIR_PLANE || a->base != indice)
			continue;
		if (a->altura <= 0.0f)
			cambia_de_dueno(m, (int)i, team);
		else
			a->base = EE_SK_BASE_PERDIDA;
	}
	if (e->type_id == EE_SK_FARM_ID && e->source >= 0) {
		m->sources[e->source].dueno = team;
		for (i = 0; i < m->n_entities; i++)
			if (m->entities[i].alive && m->entities[i].team == antes && !m->entities[i].building &&
				m->entities[i].source == e->source) {
				m->entities[i].source = -1;
				if (m->entities[i].state == EE_SK_GATHER)
					m->entities[i].state = EE_SK_IDLE;
			}
	} else {
		e->source = -1;
	}
	if (m->indice && m->indice->activo)
		cambia_en_el_indice(m->indice, indice, antes, team);
	e->team = team;
	e->state = EE_SK_IDLE;
	e->modo = EE_SK_MODO_DERECHO;
	e->target = e->pendiente = e->build_site = e->reunion_fuente = -1;
	e->selected = 0;
	e->grupos = 0;
	e->ronda_va = 0;
	e->carga = 0.0f; /* lo que llevara se pierde */
	e->de_vuelta = 0;
	e->reunion = 0;
	e->aire_reunion = 0;
	e->vuelve_a_salir = 0;
	e->actitud = EE_SK_AGRESIVO;
	e->fuera = 0;
	e->ruta_meta = 0;
	e->goal_x = e->x;
	e->goal_y = e->y;
	e->poder = 0.0f;
	e->predica_a = e->propia = e->calamidad = 0;
	e->predica_va = e->concentra = 0.0f;
	e->escudo = e->escudo_resto = e->pulso = e->camuflado = e->quieto = e->sin_salto = 0.0f;
	e->fanatico = 0.0f;
	e->fuego = e->fuego_golpe = 0.0f;
	e->fuego_de = e->fuego_ajeno = 0;
	e->bomba = 0.0f;
	e->bomba_de = 0;
	e->apagado = 0.0f;
	e->inmediata = 0;
	e->tapa = 0.0f;
	e->tapado = 0;
	cambia_de_tipo(m, indice, e->type_id);
	if (indice == m->capital[antes])
		m->capital[antes] = otra_capital(m, antes);
	if (m->civs)
		adaptacion_roba(m, indice, antes);
	/* a quien lo pierde se le avisa como de un ataque */
	m->golpes[antes]++;
	m->golpe_en[antes] = e->type_id;
	m->golpe_x[antes] = e->x;
	m->golpe_y[antes] = e->y;
	if (r) {
		ee_sk_convertido *c = &r->convertidos[r->n_convertidos++ % EE_SK_CONVERTIDOS];

		c->tipo = e->type_id;
		c->de = antes;
		c->a = team;
		c->x = e->x;
		c->y = e->y;
	}
}

/* Que parte de su ataque le hace `e` a `o`: el multiplicador de su clase menos la
 * armadura que para ese tipo de golpe, que se resta de cada uno. Que sea una resta y
 * que siempre pase algo son suposiciones. */
static float efecto_golpe(const ee_sk_match *m, const ee_sk_entity *e, const ee_sk_entity *o)
{
	const ee_economy_object *a = m->economy ? ee_economy_get(m->economy, e->type_id) : NULL;
	const ee_economy_object *b = m->economy ? ee_economy_get(m->economy, o->type_id) : NULL;
	float factor = multiplicador(m, e, o), ataque, golpe, armadura;

	if (!a || !b || a->damage_type >= EE_ARMOURS || !(a->attack > 0.0f) || !(factor > 0.0f))
		return factor;
	ataque = a->attack + bono_ataque(m, e->team, e->type_id);
	armadura = b->armour[a->damage_type] * (1.0f + parte_mejorada(m, o->team, o->type_id,
		EE_MEJORA_ARMADURA + (int)a->damage_type) + ee_sk_civ_part(m, o->team, o->type_id,
		EE_CIV_ARMADURA));
	golpe = ataque * factor - armadura;
	if (golpe < EE_SK_GOLPE_MINIMO)
		golpe = EE_SK_GOLPE_MINIMO < ataque * factor ? EE_SK_GOLPE_MINIMO : ataque * factor;
	return golpe / ataque;
}

/* Muralla terminada del equipo en esa celda del marco del juego, o -1. */
static int muralla_en(ee_sk_match *m, int team, int cx, int cy)
{
	int *lista;
	float x, y;
	size_t i, n;

	centro_de_celda(m, cx, cy, &x, &y);
	n = los_de_alrededor(m, team, x, y, EE_SK_CELDA_JUEGO, &lista);
	for (i = 0; i < n; i++) {
		const ee_sk_entity *o = &m->entities[lista[i]];
		int ox, oy;

		if (!o->muro || o->under_construction)
			continue;
		celda_de(m, o->x, o->y, &ox, &oy);
		if (ox == cx && oy == cy)
			return lista[i];
	}
	return -1;
}

typedef struct {
	ee_sk_match *m;
	int team;     /* el que dispara */
	int contra;   /* y a quien */
	int objetivo; /* al que se dispara: ese no se para a si mismo */
	int muro;     /* la que lo ha parado */
} tiro;

/* 1 si las murallas de `team` paran lo que tira t->team: las de sus enemigos. */
static int le_para(const tiro *t, int team)
{
	return team != t->team && (team == t->contra || ee_sk_enemigos(t->m, t->team, team));
}

static int para_el_tiro(void *datos, int cx, int cy)
{
	tiro *t = (tiro *)datos;
	int k, tipo, celda = ee_paths_cell(t->m->caminos, (float)cx + 0.5f, (float)cy + 0.5f);

	if (celda < 0)
		return 0;
	tipo = ee_paths_type(t->m->caminos, celda);
	if (tipo < EE_PASO_MURO || tipo >= EE_PASO_EDIFICIO)
		return 0;
	/* una muralla no dice en el mapa de quien es; una puerta, si */
	for (k = 0; k < t->m->n_jugadores && t->muro < 0; k++)
		if (le_para(t, k) && (tipo == EE_PASO_MURO || tipo == EE_PASO_PUERTA + k))
			t->muro = muralla_en(t->m, k, cx, cy);
	if (t->muro >= 0 && (t->muro == t->objetivo || (tipo != EE_PASO_MURO &&
		t->m->entities[t->muro].abertura > 0.5f)))
		t->muro = -1;
	return t->muro >= 0;
}

/* Muralla enemiga que hay entre `e` y `objetivo`, o -1. Las propias y las de los aliados no
 * estorban: se tira desde detras de ellas. Una puerta abierta deja pasar por el hueco. */
static int muralla_entre(ee_sk_match *m, const ee_sk_entity *e, int objetivo)
{
	const ee_sk_entity *o = &m->entities[objetivo];
	float a0, b0, a1, b1;
	int cx, cy;
	tiro t;

	if (!m->economy || !m->caminos || !m->indice || !cuantos(m, LISTA_MUROS) || o->muro)
		return -1;
	t.m = m;
	t.team = e->team;
	t.contra = o->team;
	t.objetivo = objetivo;
	t.muro = -1;
	al_marco(m, e->x, e->y, &a0, &b0);
	al_marco(m, o->x, o->y, &a1, &b1);
	return ee_tiro_cortado(a0, b0, a1, b1, para_el_tiro, &t, &cx, &cy) ? t.muro : -1;
}

/* La que para su tiro, si va recto; o -1. */
static int muralla_por_medio(ee_sk_match *m, const ee_sk_entity *e, int objetivo)
{
	return m->economy && ee_tiro_rasante(ee_economy_get(m->economy, e->type_id),
		ee_economy_get(m->economy, m->entities[objetivo].type_id)) ? muralla_entre(m, e, objetivo) : -1;
}

/* El alcance de `e` contra `objetivo`, que esta a `d`: a quien tira por encima de una muralla
 * enemiga le llega EE_TIRO_ENCIMA menos. De mas lejos solo se mira con orden de atacar, para
 * acercarse a la muralla. */
static float alcance_contra(ee_sk_match *m, const ee_sk_entity *e, int objetivo, float range, float d)
{
	float menos = range - EE_TIRO_ENCIMA * EE_SK_CELDA_JUEGO;

	return (d <= range || e->state == EE_SK_ATTACK) && d > menos && m->economy &&
		ee_tiro_por_encima(ee_economy_get(m->economy, e->type_id),
			ee_economy_get(m->economy, m->entities[objetivo].type_id)) &&
		muralla_entre(m, e, objetivo) >= 0 ? menos : range;
}

/* Con una muralla enemiga por medio, da un paso derecho hacia donde ya llega a tirar por
 * encima de ella. 0 si algo se lo impide: entonces hay que rodear. */
static int acerca_a_muralla(ee_sk_match *m, ee_sk_entity *e, int objetivo, float falta, float paso)
{
	float dx = m->entities[objetivo].x - e->x, dy = m->entities[objetivo].y - e->y;
	float d = sqrtf(dx * dx + dy * dy), a0, b0, a1, b1, x, y;
	int clase = clase_de(m, e);

	falta += 0.05f; /* que no se quede en el borde */
	if (clase < 0 || !m->caminos || !(d > falta))
		return 0;
	x = e->x + dx * falta / d;
	y = e->y + dy * falta / d;
	al_marco(m, e->x, e->y, &a0, &b0);
	al_marco(m, x, y, &a1, &b1);
	if (!ee_paths_line(m->caminos, clase, a0, b0, a1, b1, NULL))
		return 0;
	e->ruta_vale = 0;
	(void)avanza(m, e, x, y, paso);
	return 1;
}

int ee_sk_wall_between(ee_sk_match *m, int quien, int objetivo)
{
	if (!m || quien < 0 || objetivo < 0 || (size_t)quien >= m->n_entities ||
		(size_t)objetivo >= m->n_entities)
		return -1;
	return muralla_por_medio(m, &m->entities[quien], objetivo);
}

/* 1 si lo que tira es una bomba atomica, que no distingue de bandos. */
static int es_atomico(uint32_t type_id)
{
	return type_id == EE_SK_B29_ID || type_id == EE_SK_B52_ID || type_id == EE_SK_TITAN_ID;
}

int ee_sk_area(const ee_sk_match *m, int team, uint32_t type_id, ee_sk_zona *out)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, type_id) : NULL;

	out->entero = out->borde = 0.0f;
	if (!o || !(o->blast_radius > 0.0f))
		return 0;
	out->entero = out->borde = o->blast_radius *
		(1.0f + ee_sk_civ_part(m, team, type_id, EE_CIV_DANO_AREA));
	if (o->blast_radius >= EE_SK_ZONA_RADIO && o->attack_range >= EE_SK_ZONA_ALCANCE &&
		o->attack_range <= EE_SK_ZONA_SILO && o->air != EE_AIR_HOVER && !es_atomico(type_id) &&
		!es_robot(m, type_id))
		out->borde *= EE_SK_ZONA_BORDE;
	return 1;
}

/* De un punto a las paredes de un edificio, 0 dentro, o al centro de lo demas. */
static float hasta_el_cuerpo(const ee_sk_match *m, const ee_sk_entity *o, float x, float y)
{
	ee_sk_footprint h;

	if (!o->building)
		return sqrtf((o->x - x) * (o->x - x) + (o->y - y) * (o->y - y));
	ee_sk_footprint_of(m, o, &h);
	return ee_misil_a_la_huella(x, y, h.x, h.y, h.eje_x, h.eje_y, h.medio_a, h.medio_b);
}

static float entre(float v, float tope)
{
	return v < -tope ? -tope : v > tope ? tope : v;
}

/* Donde estalla lo que tira `e` contra `o`: en su sitio o, si es un edificio, en lo mas
 * cercano de sus paredes, que es donde estan los que lo defienden. */
static void punto_de_impacto(const ee_sk_match *m, const ee_sk_entity *e, const ee_sk_entity *o,
		float *x, float *y)
{
	ee_sk_footprint h;
	float dx, dy, a, b;

	*x = o->x;
	*y = o->y;
	if (!o->building)
		return;
	ee_sk_footprint_of(m, o, &h);
	dx = e->x - h.x;
	dy = e->y - h.y;
	a = entre(dx * h.eje_x + dy * h.eje_y, h.medio_a);
	b = entre(dy * h.eje_x - dx * h.eje_y, h.medio_b);
	*x = h.x + a * h.eje_x - b * h.eje_y;
	*y = h.y + a * h.eje_y + b * h.eje_x;
}

/* Por encima del medio lado de cualquier edificio. */
#define ZONA_EDIFICIOS 8.0f

/* `e` dispara durante `dt` con `attack` de dano por segundo. Si hay una muralla por medio,
 * el golpe se lo lleva ella. */
void dispara(ee_sk_match *m, ee_sk_entity *e, int objetivo, float attack, float dt)
{
	ee_sk_zona zona;
	float radio, borde, x, y;
	int puerta = m->entities[objetivo].grupo, equipo = m->entities[objetivo].team;
	int en_vuelo = m->entities[objetivo].altura >= 0.5f;
	int atomica = es_atomico(e->type_id), estalla = ee_sk_area(m, e->team, e->type_id, &zona), k;
	size_t i, n;
	int *lista;

	radio = zona.entero * EE_SK_CELDA_JUEGO;
	borde = zona.borde * EE_SK_CELDA_JUEGO;
	punto_de_impacto(m, e, &m->entities[objetivo], &x, &y);
	attack *= civ_cuesta_abajo(m, e, &m->entities[objetivo]);
	if (e->fanatico > 0.0f)
		attack *= 1.0f + EE_SK_FANATICO_DANO;
	delata(m, e, equipo);
	prende(m, e, objetivo);
	dana(m, objetivo, attack * efecto_golpe(m, e, &m->entities[objetivo]) * dt);
	if (!estalla)
		return;
	/* la explosion alcanza a los demas enemigos de alrededor, tambien a los edificios desde sus
	 * paredes, y si es atomica, a todos */
	for (k = 0; k < m->n_jugadores; k++) {
		if (!atomica && !ee_sk_enemigos(m, e->team, k))
			continue;
		n = los_de_alrededor(m, k, x, y, borde + ZONA_EDIFICIOS, &lista);
		for (i = 0; i < n; i++) {
			int quien = lista[i];
			const ee_sk_entity *o = &m->entities[quien];
			float d;

			if (!o->alive || quien == objetivo || o == e)
				continue;
			/* lo que estalla en tierra no llega a los que vuelan, ni al reves */
			if ((o->altura >= 0.5f) != en_vuelo)
				continue;
			/* una puerta se dana entera con un solo golpe */
			if (o->grupo && ((o->grupo == puerta && o->team == equipo) ||
				o->puerta != EE_PUERTA_CELDAS / 2 + 1))
				continue;
			d = hasta_el_cuerpo(m, o, x, y);
			if (d > radio && d >= borde)
				continue;
			dana(m, quien, attack * efecto_golpe(m, e, o) * dt *
				(d > radio ? (borde - d) / (borde - radio) : 1.0f));
		}
	}
}

/* Giro de una unidad hacia la direccion (dx, dy). El paso es fijo (0,35 rad)
 * y se aplica una vez por actualizacion. No se usa la trigonometria de la
 * libreria, solo constantes, para que 32 y 64 bits den el mismo resultado. */
#define EE_SK_GIRO_COS 0.9393727f /* cos(0,35 rad) */
#define EE_SK_GIRO_SIN 0.3428978f /* sin(0,35 rad) */

void gira(ee_sk_entity *e, float dx, float dy)
{
	float d = sqrtf(dx * dx + dy * dy);
	float producto, cruz, nx, ny;

	if (d < 1.0e-6f)
		return;
	dx /= d;
	dy /= d;
	producto = e->dir_x * dx + e->dir_y * dy;
	if (producto > 0.99999f) {
		e->dir_x = dx;
		e->dir_y = dy;
		return;
	}
	cruz = e->dir_x * dy - e->dir_y * dx;
	if (cruz >= 0.0f) {
		nx = e->dir_x * EE_SK_GIRO_COS - e->dir_y * EE_SK_GIRO_SIN;
		ny = e->dir_x * EE_SK_GIRO_SIN + e->dir_y * EE_SK_GIRO_COS;
	} else {
		nx = e->dir_x * EE_SK_GIRO_COS + e->dir_y * EE_SK_GIRO_SIN;
		ny = e->dir_y * EE_SK_GIRO_COS - e->dir_x * EE_SK_GIRO_SIN;
	}
	/* si el paso se pasa del objetivo, se queda en el objetivo */
	if (nx * dx + ny * dy < producto) {
		nx = dx;
		ny = dy;
	}
	e->dir_x = nx;
	e->dir_y = ny;
}

/* 1 si entre `e` y la entidad `indice` no hay murallas, agua ni espacio: en reposo no
 * se rodean para ir a por alguien, y un edificio suelto si. */
int a_la_vista(const ee_sk_match *m, const ee_sk_entity *e, int indice)
{
	const ee_sk_entity *o = &m->entities[indice];
	int clase = clase_de(m, e), corte, tipo;
	float a0, b0, a1, b1;

	if (!m->caminos || clase < 0)
		return 1;
	al_marco(m, e->x, e->y, &a0, &b0);
	al_marco(m, o->x, o->y, &a1, &b1);
	if (ee_paths_line(m->caminos, clase, a0, b0, a1, b1, &corte))
		return 1;
	tipo = ee_paths_type(m->caminos, corte);
	return tipo >= EE_PASO_EDIFICIO;
}

/* Edificio, muralla o puerta enemiga que ocupa la celda y que `e` puede atacar, o -1. */
static int estorbo_en(const ee_sk_match *m, const ee_sk_entity *e, int celda)
{
	int lista;
	float a, b;
	size_t i;

	ee_paths_center(m->caminos, celda, &a, &b);
	for (lista = LISTA_EDIFICIOS; lista <= LISTA_MUROS; lista++)
		for (i = 0; i < cuantos(m, lista); i++) {
			size_t quien = cual(m, lista, i);
			const ee_sk_entity *o = &m->entities[quien];
			int desde[2], hasta[2];

			/* sin la rejilla espacial las listas son todas las entidades */
			if (!o->alive || !o->building || o->under_construction ||
				!ee_sk_enemigos(m, e->team, o->team))
				continue;
			celdas_huella(m, o->x, o->y, (int)lado_huella(m, o->type_id), desde, hasta);
			if ((int)a >= desde[0] && (int)a <= hasta[0] && (int)b >= desde[1] &&
				(int)b <= hasta[1])
				return ee_sk_can_hit(m, e, o) ? (int)quien : -1;
		}
	return -1;
}

/* En que se convierte un edificio al llenarse de ciudadanos, o 0. */
uint32_t edificio_mejorado(uint32_t type_id)
{
	return type_id == EE_SK_SETTLEMENT_ID ? EE_SK_TOWN_CENTER_ID :
		type_id == EE_SK_TOWN_CENTER_ID ? EE_SK_CAPITAL_ID :
		type_id == EE_SK_GRANARY_ID ? EE_GRANERO_MEJORADO_ID : 0u;
}

int ee_sk_populate_room(const ee_sk_match *m, int index)
{
	const ee_sk_entity *e;
	const ee_economy_object *o;

	if (!m || !m->economy || index < 0 || (size_t)index >= m->n_entities)
		return 0;
	e = &m->entities[index];
	o = ee_economy_get(m->economy, e->type_id);
	if (!e->alive || !e->building || e->under_construction || !o ||
		(int)o->garrison_max <= e->dentro)
		return 0;
	return (int)o->garrison_max - e->dentro;
}

int ee_sk_order_populate(ee_sk_match *m, int team, const int *sel, size_t n, int edificio)
{
	int caben = ee_sk_populate_room(m, edificio), van = 0;
	size_t i;

	if (!sel || caben <= 0 || m->entities[edificio].team != team)
		return 0;
	for (i = 0; i < n && van < caben; i++) {
		ee_sk_entity *e;

		if (!es_unidad_de(m, team, sel[i]) || !ee_sk_is_builder(m, &m->entities[sel[i]]))
			continue;
		e = &m->entities[sel[i]];
		e->state = EE_SK_POPULATE;
		e->modo = EE_SK_MODO_DERECHO;
		e->target = -1;
		e->source = -1;
		e->build_site = edificio;
		e->goal_x = m->entities[edificio].x;
		e->goal_y = m->entities[edificio].y;
		van++;
	}
	return van;
}

/* La bonificacion de cada edificio es la de sus ciudadanos, pero al mejorar no se
 * pierde la que daba lleno el anterior: con los datos del juego, 25 % al pasar a centro
 * de ciudad y 37,5 % al pasar a capitolio. Como se combinan es una suposicion. */
float ee_sk_deposit_bonus(const ee_sk_match *m, int index)
{
	static const uint32_t niveles[] = {
		EE_SK_SETTLEMENT_ID, EE_SK_TOWN_CENTER_ID, EE_SK_CAPITAL_ID
	};
	const ee_sk_entity *e;
	const ee_economy_object *o;
	float bono;
	size_t i;

	if (!m || !m->economy || index < 0 || (size_t)index >= m->n_entities)
		return 0.0f;
	e = &m->entities[index];
	o = ee_economy_get(m->economy, e->type_id);
	if (!o || !e->alive || !e->building || !o->garrison_max)
		return 0.0f;
	bono = (float)e->dentro * o->garrison_bonus;
	for (i = 0; i < sizeof niveles / sizeof niveles[0] && edificio_mejorado(niveles[i]); i++) {
		const ee_economy_object *antes = ee_economy_get(m->economy, niveles[i]);

		if (e->type_id == niveles[i])
			break;
		if (e->type_id != EE_SK_TOWN_CENTER_ID && e->type_id != EE_SK_CAPITAL_ID)
			break;
		if (antes && (float)antes->garrison_max * antes->garrison_bonus > bono)
			bono = (float)antes->garrison_max * antes->garrison_bonus;
	}
	return bono;
}

/* La bonificacion solo cuenta con la fuente pegada al deposito. */
static float bono_descarga(const ee_sk_match *m, const ee_sk_entity *e, int deposito)
{
	const ee_sk_entity *d = &m->entities[deposito];
	const ee_sk_source *s;
	float dx, dy, lejos;

	if (e->source < 0 || (size_t)e->source >= m->n_sources)
		return 0.0f;
	if (es_granero(d->type_id) ? e->carga_tipo != EE_RESOURCE_FOOD :
		e->carga_tipo != EE_RESOURCE_STONE && e->carga_tipo != EE_RESOURCE_GOLD &&
		e->carga_tipo != EE_RESOURCE_IRON)
		return 0.0f;
	s = &m->sources[e->source];
	dx = s->x - d->x;
	dy = s->y - d->y;
	lejos = (0.5f * (float)lado_huella(m, d->type_id) + EE_SK_BONO_CERCA) * EE_SK_CELDA_JUEGO;
	return dx * dx + dy * dy <= lejos * lejos ? ee_sk_deposit_bonus(m, deposito) : 0.0f;
}

/* Un asentamiento, un centro de ciudad o un granero lleno pasa al siguiente, con el dano que tenga. */
void mejora_edificio(ee_sk_match *m, int indice, uint32_t type_id)
{
	ee_sk_entity *e = &m->entities[indice];
	ee_sk_stats stats;

	ee_sk_stats_team(m, e->team, type_id, 1, &stats);
	e->type_id = type_id;
	e->hp += stats.hp - e->max_hp;
	e->max_hp = stats.hp;
	m->estorbos_cambio = 1;
	if (type_id == EE_SK_CAPITAL_ID)
		estrena_capitolio(m, indice);
}

/* Pasa al siguiente si ya no cabe nadie mas y el guion no se lo tiene quitado al jugador. */
void mejora_si_lleno(ee_sk_match *m, int indice)
{
	const ee_sk_entity *e = &m->entities[indice];
	uint32_t siguiente = edificio_mejorado(e->type_id);
	const ee_tech_node *fila = siguiente ? nodo_tech(m, siguiente) : NULL;

	if (siguiente && !e->under_construction && !ee_sk_populate_room(m, indice) &&
		!(fila && guion_tecnologia(m, e->team, fila->tech_id) == EE_SG_TEC_QUITADA))
		mejora_edificio(m, indice, siguiente);
}

/* Un ciudadano camino del edificio que va a poblar: al llegar, entra y desaparece. */
static void puebla(ee_sk_match *m, ee_sk_entity *e, float speed, float dt)
{
	int edificio = e->build_site;

	if (ee_sk_populate_room(m, edificio) <= 0 || m->entities[edificio].team != e->team) {
		e->state = EE_SK_IDLE;
		e->build_site = -1;
		return;
	}
	if (distancia(m, e, edificio) > EE_SK_DESCARGA) {
		int paso = va_a_edificio(m, e, edificio, speed, dt);

		if (paso == EE_SK_PASO_NO) {
			e->state = EE_SK_IDLE;
			e->build_site = -1;
		}
		if (paso != EE_SK_PASO_LLEGA)
			return;
	}
	if (e->carga > 0.0f && e->carga_tipo < 7)
		m->stock[e->team][e->carga_tipo] += e->carga;
	derriba(e);
	m->entities[edificio].dentro++;
	mejora_si_lleno(m, edificio);
}

/* Lleva la carga al deposito mas cercano y, al dejarla, vuelve a la fuente. Sin
 * ningun deposito espera donde esta. */
static void lleva_carga(ee_sk_match *m, ee_sk_entity *e, float speed, float dt)
{
	int deposito = ee_sk_deposit_near(m, e, e->carga_tipo, e->x, e->y);

	if (deposito < 0)
		return;
	if (distancia(m, e, deposito) > EE_SK_DESCARGA &&
		va_a_edificio(m, e, deposito, speed, dt) != EE_SK_PASO_LLEGA)
		return;
	if (e->carga_tipo < 7) {
		float da = e->carga * (1.0f + bono_descarga(m, e, deposito));

		m->stock[e->team][e->carga_tipo] += da;
		m->recogido[e->team] += da;
		guion_recoge(m, e->team, e->carga_tipo, da);
	}
	e->carga = 0.0f;
	e->de_vuelta = 0;
}

static void recolecta(ee_sk_match *m, ee_sk_entity *e, float dt)
{
	ee_sk_stats stats;
	const ee_economy_object *gatherer, *source_object;
	ee_sk_source *s;
	float dx, dy, d, amount, hueco;

	if (e->source < 0 || (size_t)e->source >= m->n_sources || !m->economy) {
		e->state = EE_SK_IDLE;
		e->source = -1;
		return;
	}
	ee_sk_stats_team(m, e->team, e->type_id, 0, &stats);
	if (e->de_vuelta) {
		lleva_carga(m, e, stats.speed, dt);
		return;
	}
	s = &m->sources[e->source];
	gatherer = ee_economy_get(m->economy, e->type_id);
	source_object = ee_economy_get(m->economy, s->object_id);
	if (s->remaining <= 0.0f || !ee_economy_can_gather(gatherer, source_object, m->epoch[e->team])) {
		int otra = otra_fuente(m, e, s->resource_type, s->x, s->y);

		if (otra >= 0) {
			asigna_fuente(m, e, otra);
		} else if (e->carga > 0.0f && ee_sk_deposit_near(m, e, e->carga_tipo, e->x, e->y) >= 0) {
			/* se acabo: deja lo que lleva y se para alli */
			e->de_vuelta = 1;
		} else {
			e->state = EE_SK_IDLE;
			e->source = -1;
		}
		return;
	}
	dx = s->x - e->x;
	dy = s->y - e->y;
	d = sqrtf(dx * dx + dy * dy);
	/* los barcos van siempre a su puesto, para no pescar uno encima de otro */
	if (d > EE_SK_GATHER_REACH || (ee_sk_is_vessel(m, e) &&
		fabsf(e->goal_x - e->x) + fabsf(e->goal_y - e->y) > 0.1f)) {
		if (mueve(m, e, e->goal_x, e->goal_y, stats.speed, dt) == EE_SK_PASO_SIGUE)
			return;
		if (d > EE_SK_GATHER_LEJOS) {
			/* su puesto no valia y ha quedado lejos: a otra o a esperar */
			int otra = llega_a_fuente(m, e, s) ? -1 :
				otra_fuente(m, e, s->resource_type, s->x, s->y);

			if (otra >= 0) {
				asigna_fuente(m, e, otra);
			} else {
				e->state = EE_SK_IDLE;
				e->source = -1;
			}
			return;
		}
	}
	/* ya esta en la fuente: mira hacia ella */
	gira(e, dx, dy);
	if (e->carga > 0.0f && e->carga_tipo != s->resource_type) {
		e->de_vuelta = 1;
		return;
	}
	amount = ee_sk_gather_rate(m, e->team, e->type_id, s->object_id) * dt;
	hueco = capacidad(m, e) - e->carga;
	if (amount > hueco)
		amount = hueco;
	if (amount > s->remaining)
		amount = s->remaining;
	s->remaining -= amount;
	e->carga += amount;
	e->carga_tipo = s->resource_type;
	if (e->carga >= capacidad(m, e))
		e->de_vuelta = 1;
}

/* Avanza la obra `s` un paso de `dt` segundos de trabajo. */
static void avanza_obra(ee_sk_match *m, ee_sk_entity *s, float dt)
{
	float esperado;

	if (!s->alive || !s->under_construction || s->build_total <= 0.0f)
		return;
	s->build_left -= dt;
	if (s->build_left <= 0.0f) {
		s->build_left = 0.0f;
		s->under_construction = 0;
		s->antes_tipo = 0;
		if (!s->muro)
			m->construidos[s->team]++;
		if (s->hp < s->max_hp)
			s->hp = s->max_hp;
		if (s->type_id == EE_SK_CAPITAL_ID)
			estrena_capitolio(m, (int)(s - m->entities));
		return;
	}
	esperado = vida_de_obra(s);
	if (s->hp < esperado)
		s->hp = esperado;
}

void cuenta_para_la_epoca(ee_sk_match *m, const ee_sk_entity *e)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, e->type_id) : NULL;

	if (e->building && !e->under_construction && !e->muro && ee_epoca_cuenta(e->type_id, o ? o->family : 0))
		m->edificios_nuevos[e->team]++;
}

/* Trabajo de un obrero en el sitio `sitio`: una puerta avanza entera. */
static void construye(ee_sk_match *m, int sitio, float dt)
{
	size_t i;
	int equipo = m->entities[sitio].team, grupo = m->entities[sitio].grupo;

	if (!grupo)
		avanza_obra(m, &m->entities[sitio], dt);
	for (i = 0; grupo && i < cuantos(m, LISTA_MUROS); i++)
		if (de_la_puerta(&m->entities[cual(m, LISTA_MUROS, i)], equipo, grupo))
			avanza_obra(m, &m->entities[cual(m, LISTA_MUROS, i)], dt);
	/* lo terminado empieza a cortar el paso */
	if (!m->entities[sitio].under_construction) {
		cuenta_para_la_epoca(m, &m->entities[sitio]);
		m->estorbos_cambio = 1;
		if (m->entities[sitio].muro)
			m->muros_cambio = 1;
		if (m->entities[sitio].type_id == EE_SK_FARM_ID)
			repasa_granjas(m); /* quien la levanta se queda ya a trabajarla */
	}
}

/* El obrero acaba con su obra. Si era una muralla sigue con el tramo pendiente
 * mas cercano, si era una granja se queda a trabajarla, si era un asentamiento recoge lo que
 * tenga mas cerca, y si no, esta libre. */
static void acaba_obra(ee_sk_match *m, ee_sk_entity *e)
{
	int hecha = e->build_site, sigue = -1;

	e->state = EE_SK_IDLE;
	e->build_site = -1;
	if (hecha >= 0 && (size_t)hecha < m->n_entities && m->entities[hecha].muro &&
		m->entities[hecha].team == e->team)
		sigue = tramo_pendiente(m, e, NULL, 0);
	if (sigue >= 0)
		manda_obrero(m, (int)(e - m->entities), sigue, 0);
	else if (hecha >= 0 && (size_t)hecha < m->n_entities &&
		m->entities[hecha].type_id == EE_SK_FARM_ID && m->entities[hecha].team == e->team &&
		m->entities[hecha].source >= 0 && m->economy &&
		ee_economy_can_gather(ee_economy_get(m->economy, e->type_id),
			ee_economy_get(m->economy, EE_SK_FARM_ID), m->epoch[e->team]) &&
		fuente_con_sitio(m, e->team, m->entities[hecha].source))
		asigna_fuente(m, e, m->entities[hecha].source);
	else if (hecha >= 0 && (size_t)hecha < m->n_entities &&
		m->entities[hecha].type_id == EE_SK_SETTLEMENT_ID && m->entities[hecha].team == e->team &&
		m->economy) {
		sigue = otra_fuente(m, e, EE_RESOURCE_ALL, m->entities[hecha].x, m->entities[hecha].y);
		if (sigue >= 0)
			asigna_fuente(m, e, sigue);
	}
}

/* ------------------------------------------------------------------ vuelo */

/* Lo que sube o baja una aeronave por segundo y desde donde empieza a bajar un
 * avion. Provisionales. */
#define EE_SK_SUBIDA 1.2f
#define EE_SK_DESCENSO 6.0f
/* Segundos para dejar como nuevo un avion o un helicoptero averiado y para
 * llenar el deposito. Provisionales. */
#define EE_SK_REPARACION 20.0f
#define EE_SK_REPOSTAJE 5.0f
/* Segundos que ocupa la pista cada avion que baja o que sale, y a cuanto de su sitio, ademas de
 * dos vueltas de espera, pide permiso para bajar. Provisionales. */
#define EE_SK_TURNO_PISTA 1.5f
#define EE_SK_PIDE_PISTA 6.0f
/* A que distancia repara un aeropuerto a los helicopteros, en celdas. */
#define EE_SK_TALLER 4.0f

static void acerca(float *v, float destino, float paso)
{
	if (*v < destino)
		*v = *v + paso < destino ? *v + paso : destino;
	else
		*v = *v - paso > destino ? *v - paso : destino;
}

/* Cuanto mas cerrado vira un avion de lo que dicen sus datos, y cuanto al atacar, que va mas
 * recto. Propios: con los datos, un bombardero necesita 17 celdas para dar la vuelta. */
#define EE_SK_VIRAJE 2.6f
#define EE_SK_VIRAJE_ATAQUE 2.2f
/* La parte de su velocidad que pierde del todo inclinado: asi vira aun mas cerrado. */
#define EE_SK_FRENA_AL_VIRAR 0.2f
/* Hasta cuantos segundos por delante apunta a otro que vuela. */
#define EE_SK_ADELANTA 1.5f

/* Lo que gira por segundo, en radianes, volando a `speed`: con mejoras de velocidad vira mas
 * deprisa, para que la vuelta no se abra. */
static float giro_de(const ee_sk_match *m, const ee_sk_entity *e, float speed)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, e->type_id) : NULL;
	float suya = o ? o->velocity * EE_SK_VELOCIDAD : 0.0f;

	return (o && o->turn_rate > 0.0f ? o->turn_rate : 0.8f) *
		(suya > 0.0f && speed > suya ? speed / suya : 1.0f);
}

/* Avanza un paso y gira hacia la direccion unitaria (dx, dy), como mucho `paso` radianes. */
static void vira(ee_sk_match *m, ee_sk_entity *e, float dx, float dy, float paso, float speed,
		float dt)
{
	float frente = e->dir_x * dx + e->dir_y * dy, lado = e->dir_x * dy - e->dir_y * dx;
	float alabeo = 0.0f;

	if (frente > 0.0f && fabsf(lado) <= paso) {
		e->dir_x = dx;
		e->dir_y = dy;
		alabeo = -lado / paso; /* se inclina lo que gira */
	} else {
		/* angulo pequeno: se suma el giro y se normaliza */
		float s = lado >= 0.0f ? paso : -paso;
		float nx = e->dir_x - s * e->dir_y, ny = e->dir_y + s * e->dir_x;
		float norma = sqrtf(nx * nx + ny * ny);

		e->dir_x = nx / norma;
		e->dir_y = ny / norma;
		alabeo = lado >= 0.0f ? -1.0f : 1.0f;
	}
	acerca(&e->alabeo, alabeo, 2.0f * dt);
	speed *= 1.0f - EE_SK_FRENA_AL_VIRAR * fabsf(e->alabeo);
	e->x = limita(e->x + e->dir_x * speed * dt, (float)m->width);
	e->y = limita(e->y + e->dir_y * speed * dt, (float)m->height);
	e->moving = 1;
}

/* Radio del circulo en el que espera un avion sobre su destino. Los de una base, en circulos
 * distintos segun su puesto, para que no vayan unos encima de otros. */
static float radio_de_espera(const ee_sk_match *m, const ee_sk_entity *e, float speed)
{
	return 1.1f * speed / (EE_SK_VIRAJE * giro_de(m, e, speed)) * (1.0f + 0.15f * (float)(e->puesto % 4));
}

/* Un paso hacia su destino: de lejos va derecho y, a menos de dos radios, se va poniendo de lado
 * hasta dar vueltas a su alrededor. Nunca se aleja para volver. El que patrulla pasa por encima.
 * 1 si ya ha llegado. */
static int vuela_en_espera(ee_sk_match *m, ee_sk_entity *e, float speed, float dt)
{
	float radio = radio_de_espera(m, e, speed), cx = e->goal_x, cy = e->goal_y, dx, dy, d, p, q;

	int patrulla = e->modo == EE_SK_MODO_PATRULLA;

	/* que el circulo quepa en el mapa */
	if (!patrulla && 2.0f * radio < (float)m->width)
		cx = fminf(fmaxf(cx, radio), (float)m->width - radio);
	if (!patrulla && 2.0f * radio < (float)m->height)
		cy = fminf(fmaxf(cy, radio), (float)m->height - radio);
	e->se_aleja = 0;
	dx = cx - e->x;
	dy = cy - e->y;
	d = sqrtf(dx * dx + dy * dy);
	if (d > 1.0e-4f) {
		dx /= d;
		dy /= d;
		if (patrulla && d < 2.0f * radio && e->dir_x * dx + e->dir_y * dy <= 0.0f)
			d = 0.0f; /* lo acaba de pasar */
		p = patrulla ? 1.0f : fminf(fmaxf((d - radio) / radio, -1.0f), 1.0f);
		q = sqrtf(1.0f - p * p);
		if (e->dir_x * dy - e->dir_y * dx < 0.0f)
			q = -q; /* por el lado al que ya lo tiene */
		vira(m, e, p * dx + q * dy, p * dy - q * dx, EE_SK_VIRAJE * giro_de(m, e, speed) * dt, speed,
			dt);
	} else {
		vira(m, e, e->dir_x, e->dir_y, 1.0f, speed, dt);
	}
	return d < (patrulla ? 1.0f : 1.5f * radio);
}

/* Un paso de avion hacia (tx, ty): siempre avanza y gira como mucho lo que dicen
 * sus datos. Si el destino cae dentro de su circulo de giro no podria llegar, asi
 * que se aleja recto hasta tener sitio de sobra (si volviera en cuanto cabe, se
 * quedaria orbitando en ese limite); de ahi salen las pasadas al atacar. */
static void vuela(ee_sk_match *m, ee_sk_entity *e, float tx, float ty, float speed, float viraje,
		float dt)
{
	float giro = viraje * giro_de(m, e, speed);
	float dx = tx - e->x, dy = ty - e->y, d = sqrtf(dx * dx + dy * dy);
	float radio = speed / giro;
	int en_el_borde = e->x <= 0.0f || e->y <= 0.0f || e->x >= m->width || e->y >= m->height;

	if (d > 1.0e-4f) {
		float frente = (e->dir_x * dx + e->dir_y * dy) / d;
		float lado = (e->dir_x * dy - e->dir_y * dx) / d;

		if (en_el_borde || d > 2.4f * radio)
			e->se_aleja = 0;
		else if (d < 1.8f * radio * fabsf(lado) || (frente < 0.0f && d < radio))
			e->se_aleja = 1;
		if (!e->se_aleja) {
			vira(m, e, dx / d, dy / d, giro * dt, speed, dt);
			return;
		}
	}
	vira(m, e, e->dir_x, e->dir_y, 1.0f, speed, dt); /* recto */
}

static void repara(ee_sk_entity *e, float dt)
{
	e->hp += e->max_hp * dt / EE_SK_REPARACION;
	if (e->hp > e->max_hp)
		e->hp = e->max_hp;
}

/* En tierra o a bordo: reposta y se repara en su base. 1 si puede despegar. */
static int listo_en_tierra(ee_sk_match *m, ee_sk_entity *e, float deposito, float dt)
{
	if (e->base == -1 && e->state == EE_SK_IDLE && deposito > 0.0f) {
		/* posado junto a una base (los escenarios): es la suya */
		int base = base_cercana(m, e, e->team, e->x, e->y, EE_SK_TALLER);

		if (base >= 0)
			(void)asigna_base(m, e, base);
	}
	if (e->base < 0)
		return 1;
	repara(e, dt);
	e->combustible += deposito * dt / EE_SK_REPOSTAJE;
	if (e->combustible < deposito)
		return 0;
	e->combustible = deposito;
	if (ee_avion_b_normal(e->type_id))
		e->bombas = EE_AVION_B_BOMBAS;
	return e->hp >= e->max_hp;
}

/* 1 si el avion puede usar ya la pista de su base, y entonces la ocupa: baja antes el que mas
 * lleva esperando y, a igualdad, el primero; y para salir no tiene que esperar nadie a bajar. */
static int toma_la_pista(ee_sk_match *m, const ee_sk_entity *e, int baja)
{
	size_t i, yo = (size_t)(e - m->entities);

	if (!es_base(m, e->base, e->team))
		return 1;
	if (m->entities[e->base].pista > 0.0f)
		return 0;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *o = &m->entities[i];

		if (i == yo || !o->alive || o->aire != EE_AIR_PLANE || o->base != e->base ||
			o->state != EE_SK_LAND || o->altura <= 0.0f || o->pista > 0.0f ||
			!(o->espera_pista > 0.0f))
			continue;
		if (!baja || o->espera_pista > e->espera_pista ||
			(o->espera_pista == e->espera_pista && i < yo))
			return 0;
	}
	m->entities[e->base].pista = EE_SK_TURNO_PISTA;
	return 1;
}

/* Un avion con bombas de verdad las suelta de una en una; los demas disparan sin parar. */
static void dispara_avion(ee_sk_match *m, ee_sk_entity *e, int objetivo, float attack, float dt)
{
	const ee_economy_object *o;

	if (!ee_avion_b_normal(e->type_id)) {
		dispara(m, e, objetivo, attack, dt);
		return;
	}
	o = ee_economy_get(m->economy, e->type_id);
	if (e->bombas <= 0 || e->recarga > 0.0f || !o)
		return;
	e->bombas--;
	e->recarga = o->attack_period;
	dispara(m, e, objetivo, attack, o->attack_period); /* el golpe entero */
}

/* A donde apunta para atacar: a otro que vuela, un poco por delante. */
static void punto_de_mira(const ee_sk_match *m, const ee_sk_entity *e, int objetivo, float speed,
		float d, float *x, float *y)
{
	const ee_sk_entity *o = &m->entities[objetivo];
	const ee_economy_object *b = m->economy ? ee_economy_get(m->economy, o->type_id) : NULL;
	float antes;

	*x = o->x;
	*y = o->y;
	if (!b || !o->moving || o->altura < 0.5f || !(speed > 0.0f))
		return;
	antes = fminf(d / speed, EE_SK_ADELANTA) * b->velocity * EE_SK_VELOCIDAD;
	*x = limita(*x + o->dir_x * antes, (float)m->width);
	*y = limita(*y + o->dir_y * antes, (float)m->height);
}

/* Un avion solo esta parado cuando esta posado: en el aire ataca a pasadas, da
 * vueltas en su destino y, cuando se le acaba el combustible, vuelve a su
 * aeropuerto. Si se lo han destruido y no hay otro con sitio, se estrella; el que
 * nunca ha tenido (los hay en los escenarios) sigue volando. */
static void actualiza_avion(ee_sk_match *m, ee_sk_entity *e, float speed, float attack,
		float range, float deposito, float dt)
{
	float dx, dy, d = 0.0f;
	int objetivo = -1, de_bombas = ee_avion_b_normal(e->type_id) != 0;

	if (de_bombas && e->recarga > 0.0f)
		e->recarga = e->recarga > dt ? e->recarga - dt : 0.0f;
	if (e->state != EE_SK_LAND || e->altura <= 0.0f)
		e->pista = e->espera_pista = 0.0f;
	if (e->altura <= 0.0f) {
		int listo = listo_en_tierra(m, e, deposito, dt);

		if (ee_sk_on_deck(m, e)) { /* va con su barco */
			sitio_puesto(m, e, &e->x, &e->y);
			e->dir_x = m->entities[e->base].dir_x;
			e->dir_y = m->entities[e->base].dir_y;
		}

		if (listo && e->state == EE_SK_IDLE && e->pendiente >= 0) {
			/* sigue con el ataque que dejo a medias */
			const ee_sk_entity *o = &m->entities[e->pendiente];

			if (o->alive && ee_sk_enemigos(m, e->team, o->team) && ee_sk_can_hit(m, e, o)) {
				e->state = EE_SK_ATTACK;
				e->target = e->pendiente;
			}
			e->pendiente = -1;
		}
		if (listo && e->state == EE_SK_IDLE && e->modo != EE_SK_MODO_DERECHO &&
			!escolta_parado(m, e))
			sigue_la_marcha(e); /* repostado, vuelve a lo suyo */
		if (listo && e->state == EE_SK_IDLE && e->vuelve_a_salir) {
			e->vuelve_a_salir = 0; /* sin punto de reunion se queda dentro */
			if (es_base(m, e->base, e->team))
				(void)va_a_su_reunion(m, (int)(e - m->entities), e->base);
		}

		if (e->state == EE_SK_IDLE || e->state == EE_SK_LAND || !listo) {
			if (e->state == EE_SK_LAND)
				e->state = EE_SK_IDLE;
			acerca(&e->alabeo, 0.0f, 2.0f * dt);
			return;
		}
		if (!toma_la_pista(m, e, 0))
			return; /* con la orden dada, a que quede libre */
	} else if (deposito > 0.0f && e->base != -1) {
		e->combustible -= dt;
		if (e->combustible <= 0.0f) {
			/* el que vigilaba un sitio no tiene nada a medias */
			int objetivo_ataque = vigila(e) ? -1 : e->state == EE_SK_ATTACK ? e->target :
				e->pendiente;

			e->combustible = 0.0f;
			if ((e->state != EE_SK_LAND || e->base < 0) && !vuelve_solo(m, e)) {
				m->perdidas[e->team]++;
				derriba(e);
				return;
			}
			e->pendiente = objetivo_ataque;
		}
	}
	if (de_bombas && e->bombas <= 0 && e->base != -1 && e->state != EE_SK_LAND &&
		(e->state != EE_SK_MOVE || e->modo != EE_SK_MODO_DERECHO)) {
		/* sin bombas vuelve a por mas y luego sigue con lo suyo */
		int sigue = e->state == EE_SK_ATTACK && !vigila(e) ? e->target : e->pendiente;

		if (vuelve_solo(m, e))
			e->pendiente = sigue;
	}
	if (e->state == EE_SK_IDLE) {
		/* se quedo sin orden en el aire */
		if (e->modo != EE_SK_MODO_DERECHO) {
			sigue_la_marcha(e);
		} else if (!vuelve_solo(m, e)) {
			e->state = EE_SK_MOVE;
			e->goal_x = e->x;
			e->goal_y = e->y;
		}
	}
	if (e->state == EE_SK_LAND) {
		if (es_base(m, e->base, e->team)) {
			sitio_puesto(m, e, &e->goal_x, &e->goal_y); /* el barco se mueve */
		} else if (!manda_a_base(m, e, -1)) {
			/* ha perdido su base y no hay otra: da vueltas hasta acabar el combustible */
			e->state = EE_SK_MOVE;
			e->goal_x = e->x;
			e->goal_y = e->y;
			(void)vuela_en_espera(m, e, speed, dt);
			return;
		}
		dx = e->goal_x - e->x;
		dy = e->goal_y - e->y;
		d = sqrtf(dx * dx + dy * dy);
		if (!(e->pista > 0.0f)) {
			/* da vueltas sobre su base hasta que le toque bajar */
			if (d < 2.0f * radio_de_espera(m, e, speed) + EE_SK_PIDE_PISTA) {
				e->espera_pista += dt;
				if (toma_la_pista(m, e, 1))
					e->pista = 1.0f;
			}
			if (!(e->pista > 0.0f)) {
				acerca(&e->altura, e->altura_vuelo, EE_SK_SUBIDA * dt);
				(void)vuela_en_espera(m, e, speed, dt);
				return;
			}
		}
		if (d <= speed * dt + 0.3f) {
			e->x = e->goal_x;
			e->y = e->goal_y;
			e->altura = 0.0f;
			e->pista = e->espera_pista = 0.0f;
			e->state = EE_SK_IDLE;
			return;
		}
		if (d < EE_SK_DESCENSO)
			acerca(&e->altura, e->altura_vuelo * d / EE_SK_DESCENSO, 2.0f * EE_SK_SUBIDA * dt);
		else
			acerca(&e->altura, e->altura_vuelo, EE_SK_SUBIDA * dt);
		vuela(m, e, e->goal_x, e->goal_y, speed, EE_SK_VIRAJE, dt);
		return;
	}
	acerca(&e->altura, e->altura_vuelo, EE_SK_SUBIDA * dt);
	if (e->state == EE_SK_ATTACK) {
		if (e->target >= 0 && (size_t)e->target < m->n_entities &&
			m->entities[e->target].alive && ee_sk_enemigos(m, e->team, m->entities[e->target].team) &&
			ee_sk_can_hit(m, e, &m->entities[e->target])) {
			objetivo = e->target;
			d = distancia(m, e, objetivo);
		} else {
			objetivo = enemigo_mas_cercano(m, e, EE_SK_AGGRO * 2.0f, 1.0e30f, 0, &d);
			e->target = objetivo;
		}
		if (objetivo < 0 || attack <= 0.0f) {
			e->state = EE_SK_IDLE;
			return;
		}
		if (d <= range)
			dispara_avion(m, e, objetivo, attack, dt);
		punto_de_mira(m, e, objetivo, speed, d, &dx, &dy);
		vuela(m, e, dx, dy, speed, EE_SK_VIRAJE_ATAQUE, dt);
		return;
	}
	if (attack > 0.0f && e->modo != EE_SK_MODO_DERECHO && e->modo != EE_SK_MODO_EXPLORA &&
		(m->ticks + (unsigned long)(e - m->entities)) % EE_SK_CADA_BUSCA == 0) {
		/* avanza atacando o patrulla: va a por lo que vea */
		objetivo = enemigo_mas_cercano(m, e, EE_SK_AGGRO, 1.0e30f, 0, &d);
		if (objetivo < 0 && e->modo == EE_SK_MODO_ATACA && largo_exacto(e->goal_x - e->x,
			e->goal_y - e->y) < 2.0f * EE_SK_AGGRO) {
			/* al acercarse mira tambien alli: un bombardero gira tan abierto que si espera a
			 * tener el blanco al lado ya no le acierta */
			ee_sk_entity alli = *e;

			alli.x = e->goal_x;
			alli.y = e->goal_y;
			objetivo = enemigo_mas_cercano(m, &alli, EE_SK_AGGRO, 1.0e30f, 0, &d);
		}
		if (objetivo >= 0) {
			e->state = EE_SK_ATTACK;
			e->target = objetivo;
			return;
		}
	}
	if (e->type_id == EE_SK_PARACAIDISTAS_ID) {
		/* suelta a la gente al pasar justo por encima */
		vuela(m, e, e->goal_x, e->goal_y, speed, EE_SK_VIRAJE, dt);
	} else if (vuela_en_espera(m, e, speed, dt) && e->modo != EE_SK_MODO_DERECHO &&
		!llega_sin_fin(m, e)) {
		/* al final de su marcha se queda dando vueltas, como con cualquier otra */
		if (e->modo == EE_SK_MODO_PATRULLA)
			e->ronda_va = !e->ronda_va;
		else
			se_queda_vigilando(e);
		sigue_la_marcha(e);
	}
	/* de camino o de patrulla: dispara a lo que le quede a tiro */
	if (attack > 0.0f && (!de_bombas || e->modo != EE_SK_MODO_DERECHO)) {
		objetivo = enemigo_mas_cercano(m, e, range, range, 0, &d);
		if (objetivo >= 0)
			dispara_avion(m, e, objetivo, attack, dt);
	}
}

static int taller_cerca(const ee_sk_match *m, const ee_sk_entity *e)
{
	size_t i;

	for (i = 0; i < cuantos(m, LISTA_EDIFICIOS); i++) {
		size_t quien = cual(m, LISTA_EDIFICIOS, i);
		float dx = m->entities[quien].x - e->x, dy = m->entities[quien].y - e->y;

		if ((m->entities[quien].team == e->team || ee_sk_aliados(m, m->entities[quien].team, e->team)) &&
			es_base(m, (int)quien, m->entities[quien].team) &&
			dx * dx + dy * dy <= EE_SK_TALLER * EE_SK_TALLER)
			return 1;
	}
	return 0;
}

/* Segundos entre dos rondas de curas. */
#define EE_SK_RONDA 0.5f

/* 1 si `e` tiene algo que curar y es de los que atiende. */
static int es_paciente(const ee_sk_match *m, const ee_sk_entity *e, uint32_t conjunto)
{
	return e->alive && !e->building && !ee_sk_aboard(e) && e->hp < e->max_hp &&
		ee_economy_in_set(m->economy, conjunto, ee_economy_get(m->economy, e->type_id));
}

float ee_sk_heal_radius(const ee_sk_match *m, int team, uint32_t type_id, int building)
{
	ee_sk_heal c;

	if (type_id == EE_SK_CITIZEN_ID || !ee_sk_heals(m, team, type_id, &c))
		return 0.0f;
	return (building ? 0.5f * (float)lado_huella(m, type_id) * EE_SK_CELDA_JUEGO : 0.0f) +
		c.radio * EE_SK_CELDA_JUEGO;
}

/* Un medico parado va solo hacia el herido mas cercano de los que ve y se para cuando lo
 * tiene a su alcance: `atiende` es a quien esta curando, o -1. */
static void va_al_herido(ee_sk_match *m, ee_sk_entity *e, const ee_sk_heal *c, int atiende)
{
	int yendo = e->state == EE_SK_MOVE && e->modo == EE_SK_MODO_CURA, *lista, mejor = -1;
	float mejor_d = EE_SK_MEDICO_VE * EE_SK_MEDICO_VE;
	size_t k, n;

	if (e->building || e->aire || (!yendo && (e->state != EE_SK_IDLE || e->actitud == EE_SK_MANTIENE)))
		return;
	n = atiende >= 0 ? 0 : los_de_alrededor(m, e->team, e->x, e->y, EE_SK_MEDICO_VE, &lista);
	for (k = 0; k < n; k++) {
		const ee_sk_entity *o = &m->entities[lista[k]];
		float dx = o->x - e->x, dy = o->y - e->y, d = dx * dx + dy * dy;

		if (o == e || o->aire || d >= mejor_d || !es_paciente(m, o, c->conjunto) ||
			!llega_a(m, e, clase_apretada(clase_de(m, e)), o->x, o->y, 2))
			continue;
		mejor = lista[k];
		mejor_d = d;
	}
	if (mejor >= 0) {
		e->state = EE_SK_MOVE;
		e->modo = EE_SK_MODO_CURA;
		e->target = -1;
		e->goal_x = m->entities[mejor].x;
		e->goal_y = m->entities[mejor].y;
	} else if (yendo) {
		acaba_marcha(e);
	}
}

/* Un edificio que cura atiende a todos los suyos que tiene alrededor y a los de sus aliados
 * (regla propia). */
static void cura_alrededor(ee_sk_match *m, const ee_sk_entity *e, const ee_sk_heal *c, float radio)
{
	int team, *lista;
	size_t k, n;

	for (team = 0; team < m->n_jugadores; team++) {
		if (team != e->team && !ee_sk_aliados(m, e->team, team))
			continue;
		n = los_de_alrededor(m, team, e->x, e->y, radio, &lista);
		for (k = 0; k < n; k++) {
			ee_sk_entity *o = &m->entities[lista[k]];

			if (o != e && es_paciente(m, o, c->conjunto) && c->ritmo > o->cura)
				o->cura = c->ritmo;
		}
	}
}

/* Los hospitales curan a todos los que tienen alrededor y los medicos, al herido suyo mas
 * cercano. Si a uno lo atienden varios cuenta el que mas cura (suposicion). */
static void cura(ee_sk_match *m, float dt)
{
	size_t i, k, n;
	int heridos[EE_SK_TEAMS] = { 0 };
	const ee_economy_object *templo = ee_economy_get(m->economy, EE_SK_ZEUS_ID);
	uint32_t zeus = templo ? templo->wonder_set : 0u;

	for (i = 0; i < m->n_entities; i++) {
		m->entities[i].cura = 0.0f;
		heridos[m->entities[i].team] += m->entities[i].alive && !m->entities[i].building &&
			m->entities[i].hp < m->entities[i].max_hp;
	}
	for (i = 0; i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];
		float radio, mejor_d = 0.0f;
		int *lista, mejor = -1;
		ee_sk_heal c;

		if (!e->alive || e->under_construction || ee_sk_aboard(e))
			continue;
		radio = ee_sk_heal_radius(m, e->team, e->type_id, e->building);
		if (!(radio > 0.0f) || !ee_sk_heals(m, e->team, e->type_id, &c))
			continue;
		if (!c.de_uno_en_uno) {
			cura_alrededor(m, e, &c, radio);
			continue;
		}
		n = los_de_alrededor(m, e->team, e->x, e->y, radio, &lista);
		for (k = 0; k < n; k++) {
			ee_sk_entity *o = &m->entities[lista[k]];
			float dx = o->x - e->x, dy = o->y - e->y, d = dx * dx + dy * dy;

			if (o == e || !es_paciente(m, o, c.conjunto))
				continue;
			if (mejor < 0 || d < mejor_d) {
				mejor = lista[k];
				mejor_d = d;
			}
		}
		if (mejor >= 0 && c.ritmo > m->entities[mejor].cura)
			m->entities[mejor].cura = c.ritmo;
		if (heridos[e->team])
			va_al_herido(m, e, &c, mejor);
		else if (e->state == EE_SK_MOVE && e->modo == EE_SK_MODO_CURA)
			acaba_marcha(e);
	}
	for (i = 0; i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];

		if (e->cura < EE_SK_ZEUS_CURA && ee_sk_wonder(m, e->team, EE_SK_MARAVILLA_ZEUS) &&
			es_paciente(m, e, zeus))
			e->cura = EE_SK_ZEUS_CURA;
		if (!(e->cura > 0.0f))
			continue;
		e->hp += e->cura * dt;
		if (e->hp > e->max_hp)
			e->hp = e->max_hp;
	}
}

/* A quien ataca el que avanza atacando o patrulla, o -1 para seguir su camino. */
static int objetivo_en_marcha(ee_sk_match *m, ee_sk_entity *e, float range, float dt, float *d)
{
	float dx = e->x - e->ancla_x, dy = e->y - e->ancla_y;
	int o = e->target;

	if (e->sin_perseguir > 0.0f)
		e->sin_perseguir -= dt;
	if (o >= 0 && (size_t)o < m->n_entities && m->entities[o].alive &&
		ee_sk_enemigos(m, e->team, m->entities[o].team) && ee_sk_can_hit(m, e, &m->entities[o])) {
		*d = distancia(m, e, o);
		if (*d <= range || (dx * dx + dy * dy < EE_SK_CORREA * EE_SK_CORREA &&
			*d < 1.5f * EE_SK_AGGRO))
			return o;
		e->sin_perseguir = EE_SK_DESCANSO; /* se le ha escapado */
	} else if (o < 0 && (m->ticks + (unsigned long)(e - m->entities)) % EE_SK_CADA_BUSCA) {
		return -1;
	}
	o = enemigo_mas_cercano(m, e, e->sin_perseguir > 0.0f || e->actitud == EE_SK_MANTIENE ? range :
		EE_SK_AGGRO, range, 0, d);
	if (o >= 0 && *d > range && !a_la_vista(m, e, o))
		o = -1;
	e->target = o;
	if (o >= 0) {
		e->ancla_x = e->x;
		e->ancla_y = e->y;
	}
	return o;
}

/* 1 si le han terminado un edificio o una muralla encima: aunque este parado, sale. */
static int bajo_un_edificio(const ee_sk_match *m, const ee_sk_entity *e)
{
	int clase = clase_de(m, e), celda;
	float a, b;

	if (clase < 0 || (clase >= EE_ANDA_APRETADO && clase < EE_ANDA_NADA) || !m->caminos)
		return 0;
	al_marco(m, e->x, e->y, &a, &b);
	celda = ee_paths_cell(m->caminos, a, b);
	return celda >= 0 && ee_paths_type(m->caminos, celda) >= EE_PASO_MURO &&
		!ee_paths_zone(m->caminos, clase, celda);
}

/* Lleva al obrero a su obra, o al edificio que repara. 1 si ya esta y mira hacia ella. */
static int en_su_obra(ee_sk_match *m, ee_sk_entity *e, float speed, float dt)
{
	const ee_sk_entity *sitio = &m->entities[e->build_site];

	if (distancia(m, e, e->build_site) > EE_SK_BUILD_REACH) {
		int llega = mueve(m, e, e->goal_x, e->goal_y, speed, dt);

		if (llega != EE_SK_PASO_SIGUE) {
			/* su puesto cae en el agua, en otro edificio o fuera del mapa: a
			 * cualquier otro lado de la obra */
			llega = va_a_edificio(m, e, e->build_site, 0.0f, dt);
			if (llega == EE_SK_PASO_NO) {
				e->state = EE_SK_IDLE;
				e->build_site = -1;
			} else if (llega != EE_SK_PASO_LLEGA && e->ruta_clase >= EE_ANDA_APRETADO &&
				e->ruta_clase != EE_ANDA_ASALTO) {
				/* su puesto esta entre edificios propios, donde mueve() no lleva: va
				 * derecho, y su meta es donde este */
				llega = va_a_edificio(m, e, e->build_site, speed, dt);
				e->goal_x = e->x;
				e->goal_y = e->y;
			} else if (llega != EE_SK_PASO_LLEGA && e->ruta_fin >= 0) {
				float a, b;

				ee_paths_center(m->caminos, e->ruta_fin, &a, &b);
				del_marco(m, a, b, &e->goal_x, &e->goal_y);
			}
		}
		if (llega != EE_SK_PASO_LLEGA)
			return 0;
	}
	gira(e, sitio->x - e->x, sitio->y - e->y);
	return 1;
}

/* Trabajo de un obrero que repara: tarda lo que costo levantarlo y se paga segun avanza.
 * Una puerta se repara entera. 0 si no hay con que pagar. */
static int repara_edificio(ee_sk_match *m, int edificio, float dt)
{
	const ee_sk_entity *o = &m->entities[edificio];
	const ee_sk_rule *rule = regla_de_reparar(m, o->type_id);
	float tiempo = tiempo_equipo(m, o->team, rule), parte, cost[7];
	int equipo = o->team, grupo = o->grupo, i;
	size_t k;

	parte = dt / (tiempo > 1.0f ? tiempo : 1.0f);
	if (parte > 1.0f - o->hp / o->max_hp)
		parte = 1.0f - o->hp / o->max_hp;
	coste_equipo(m, equipo, rule, cost);
	for (i = 0; i < 7; i++)
		cost[i] *= EE_SK_REPARAR_COSTE * parte;
	if (!puede_pagar(m, equipo, cost))
		return 0;
	paga(m, equipo, cost);
	for (k = 0; k < (grupo ? cuantos(m, LISTA_MUROS) : 1); k++) {
		ee_sk_entity *p = &m->entities[grupo ? cual(m, LISTA_MUROS, k) : (size_t)edificio];

		if (grupo && !de_la_puerta(p, equipo, grupo))
			continue;
		p->hp += p->max_hp * parte;
		/* lo que falta por redondeo no se queda a medias para siempre */
		if (p->hp > p->max_hp * 0.99999f)
			p->hp = p->max_hp;
	}
	return 1;
}

/* A quien ataca una unidad parada, segun su actitud, o -1. */
static int objetivo_en_reposo(ee_sk_match *m, ee_sk_entity *e, float range, float *d)
{
	/* en las misiones hay vecinos de otros bandos entre los que se pasa: los ciudadanos no empiezan
	 * una pelea si no se les manda */
	int o = e->marcas & EE_SK_MARCA_QUIETA || (m->guion && ee_sk_is_builder(m, e)) ? -1 :
		enemigo_mas_cercano(m, e, e->actitud == EE_SK_MANTIENE ? range : EE_SK_AGGRO, range, 0, d);

	if (o < 0)
		return -1;
	if (e->actitud == EE_SK_MANTIENE)
		return *d <= range ? o : -1;
	/* no se rodea una muralla para ir a por ellos */
	if (*d > range && !a_la_vista(m, e, o))
		return -1;
	if (e->actitud == EE_SK_DEFIENDE) {
		float dx, dy, lejos = EE_SK_AGGRO + range;

		if (!e->fuera && *d > range) {
			e->fuera = 1;
			e->ancla_x = e->x;
			e->ancla_y = e->y;
		}
		dx = m->entities[o].x - e->ancla_x;
		dy = m->entities[o].y - e->ancla_y;
		if (e->fuera && dx * dx + dy * dy > lejos * lejos)
			return -1; /* ya no amenaza su puesto */
	}
	return o;
}

/* Quien se ha apartado para defender su puesto y no tiene a quien atacar, vuelve a el. */
static void vuelve_a_su_puesto(ee_sk_match *m, ee_sk_entity *e, float speed, float dt)
{
	float dx = e->ancla_x - e->x, dy = e->ancla_y - e->y;

	if (e->actitud != EE_SK_DEFIENDE || dx * dx + dy * dy < 0.0025f ||
		mueve(m, e, e->ancla_x, e->ancla_y, speed, dt) != EE_SK_PASO_SIGUE)
		e->fuera = 0;
}

static void actualiza_entidad(ee_sk_match *m, ee_sk_entity *e, float dt)
{
	ee_sk_stats stats;
	float speed, attack, range, d = 0.0f, busca;
	int objetivo = -1, lanzador;

	if (m->guion && guion_ocupa(m, e))
		return;
	if (ee_sk_aboard(e)) {
		e->moving = 0;
		if (e->a_bordo > 0)
			lleva_a_bordo(m, e);
		return;
	}
	ee_sk_stats_team(m, e->team, e->type_id, e->building, &stats);
	speed = stats.speed;
	attack = stats.attack;
	range = stats.range;
	/* en una mision nadie cruza el mapa a buscar al siguiente */
	busca = m->guion ? fmaxf(EE_SK_AGGRO, range) : 1.0e30f;
	e->moving = 0;
	if (e->modo == EE_SK_MODO_ESCOLTA || e->modo == EE_SK_MODO_EXPLORA)
		marcha_sin_fin(m, e);

	if (e->pista > 0.0f && e->aire != EE_AIR_PLANE)
		e->pista = e->pista > dt ? e->pista - dt : 0.0f;
	if (e->aire == EE_AIR_PLANE) {
		actualiza_avion(m, e, speed, attack, range, stats.tiempo_vuelo, dt);
		return;
	}
	if (e->aire == EE_AIR_HOVER) {
		acerca(&e->altura, e->altura_vuelo, EE_SK_SUBIDA * dt);
		/* los helicopteros se reparan solos cerca de un aeropuerto */
		if (e->hp < e->max_hp && taller_cerca(m, e))
			repara(e, dt);
	}
	if (e->building) {
		/* una obra sin terminar no dispara */
		if (attack > 0.0f && !e->under_construction && !ee_sk_disabled(e)) {
			objetivo = enemigo_mas_cercano(m, e, range, range, 0, &d);
			if (objetivo >= 0 && d <= alcance_contra(m, e, objetivo, range, d)) {
				int muro = muralla_por_medio(m, e, objetivo);

				dispara(m, e, muro >= 0 ? muro : objetivo, attack, dt);
			}
		}
		if (e->type_id == EE_SK_ROBOT_FARM_ID && !e->under_construction && !ee_sk_disabled(e)) {
			float da = ee_sk_robot_farm_rate(m, e->team) * dt;

			m->stock[e->team][EE_RESOURCE_FOOD] += da;
			m->recogido[e->team] += da;
			guion_recoge(m, e->team, EE_RESOURCE_FOOD, da);
		}
		if (e->type_id == EE_SK_TELEPORTER_ID && !e->under_construction && !ee_sk_disabled(e))
			recarga_teletransportador(e, dt);
		if (m->civs && !e->under_construction && !ee_sk_disabled(e))
			predica_torre(m, e, range, dt);
		return;
	}
	if (e->state != EE_SK_IDLE && e->state != EE_SK_CONVERT)
		e->fuera = 0; /* una orden: su puesto sera donde acabe */
	if (e->state == EE_SK_IDLE && bajo_un_edificio(m, e)) {
		(void)camina(m, e, e->x, e->y, -1, EE_SK_RADIO_LIBRE, 0, speed * dt);
		return;
	}
	if (e->state == EE_SK_GATHER) {
		recolecta(m, e, dt);
		return;
	}
	if (e->state == EE_SK_POPULATE) {
		puebla(m, e, speed, dt);
		return;
	}
	if (e->state == EE_SK_BOARD) {
		sube_a_bordo(m, e, speed, dt);
		return;
	}
	if (e->state == EE_SK_UNLOAD) {
		desembarca(m, e, speed, dt);
		return;
	}
	if (e->state == EE_SK_TRADE) {
		comercia(m, e, speed, dt);
		return;
	}
	if (e->state == EE_SK_REPAIR) {
		if (!ee_sk_can_repair(m, e->team, e->build_site)) {
			e->state = EE_SK_IDLE; /* esta como nuevo, o ya no existe */
			e->build_site = -1;
		} else if (en_su_obra(m, e, speed, dt) && !repara_edificio(m, e->build_site, dt)) {
			e->state = EE_SK_IDLE; /* no queda con que pagar */
			e->build_site = -1;
		}
		return;
	}
	if (e->state == EE_SK_BUILD) {
		if (e->build_site < 0 || (size_t)e->build_site >= m->n_entities ||
			!m->entities[e->build_site].alive ||
			!m->entities[e->build_site].under_construction) {
			/* la obra ya no existe o ya esta terminada */
			acaba_obra(m, e);
			return;
		}
		if (!en_su_obra(m, e, speed, dt))
			return;
		construye(m, e->build_site, dt);
		if (!m->entities[e->build_site].under_construction) {
			acaba_obra(m, e);
		}
		return;
	}
	if (e->state == EE_SK_SABOTAGE) {
		sabotea(m, e, speed, dt);
		return;
	}
	if (m->religion && predica(m, e, speed, range, dt))
		return;
	lanzador = ee_sk_is_launcher(m, e, NULL);
	if (attack > 0.0f && (!lanzador || e->state == EE_SK_ATTACK)) {
		if (e->state == EE_SK_ATTACK) {
			if (e->target >= 0 && (size_t)e->target < m->n_entities &&
				m->entities[e->target].alive && ee_sk_enemigos(m, e->team, m->entities[e->target].team) &&
				ee_sk_can_hit(m, e, &m->entities[e->target])) {
				objetivo = e->target;
				d = distancia(m, e, objetivo);
				if (m->niebla) { /* donde lo ha visto por ultima vez */
					e->goal_x = m->entities[objetivo].x;
					e->goal_y = m->entities[objetivo].y;
				}
			} else if (lanzador) {
				acaba_marcha(e); /* el siguiente objetivo se lo dicen */
				return;
			} else if (e->target >= 0 && pierde_de_vista(m, e)) {
				return;
			} else {
				/* un ataque con el objetivo muerto sigue: con el que tenia
				 * antes de abrirse paso por una muralla o, si no, con el enemigo
				 * mas cercano de todo el mapa; las murallas, lo ultimo. Quien defiende o
				 * mantiene se queda donde esta */
				objetivo = e->pendiente;
				e->pendiente = -1;
				if (objetivo >= 0 && (size_t)objetivo < m->n_entities &&
					m->entities[objetivo].alive &&
					ee_sk_enemigos(m, e->team, m->entities[objetivo].team) &&
					ee_sk_can_hit(m, e, &m->entities[objetivo]))
					d = distancia(m, e, objetivo);
				else
					objetivo = e->actitud != EE_SK_AGRESIVO ? -1 :
						enemigo_mas_cercano(m, e, busca, range, 0, &d);
				if (objetivo < 0 && e->actitud == EE_SK_AGRESIVO)
					objetivo = enemigo_mas_cercano(m, e, busca, range, 1, &d);
				e->target = objetivo;
				if (objetivo < 0)
					e->state = EE_SK_IDLE;
			}
		} else if (e->state == EE_SK_MOVE && (e->modo == EE_SK_MODO_ATACA ||
			e->modo == EE_SK_MODO_PATRULLA || e->modo == EE_SK_MODO_ESCOLTA)) {
			objetivo = objetivo_en_marcha(m, e, range, dt, &d);
		} else if (e->state == EE_SK_IDLE) {
			/* en reposo solo se ataca a los enemigos que estan a tiro */
			objetivo = objetivo_en_reposo(m, e, range, &d);
			e->target = objetivo;
		}
		/* con una orden de movimiento la orden manda: no se busca enemigo, y
		 * antes de este cambio la orden se cancelaba si no habia ninguno a tiro */
		if (objetivo >= 0 && !lanzador) {
			float llega = alcance_contra(m, e, objetivo, range, d);

			if (llega < range && d > llega && e->state == EE_SK_IDLE) {
				/* no le llega por encima de la muralla, y en reposo no se va a rodearla */
				e->target = -1;
				return;
			}
			if (llega < range && d > llega && e->state == EE_SK_ATTACK &&
				acerca_a_muralla(m, e, objetivo, d - llega, speed * dt))
				return;
			range = llega;
		}
		if (objetivo >= 0) {
			int muro = d <= range && !lanzador ? muralla_por_medio(m, e, objetivo) : -1;

			/* con una muralla por medio y orden de atacar, busca por donde tirar; los
			 * demas tiran contra ella */
			if (d <= range && (muro < 0 || e->state != EE_SK_ATTACK)) {
				gira(e, m->entities[objetivo].x - e->x, m->entities[objetivo].y - e->y);
				if (lanzador) {
					(void)lanza_a(m, e, m->entities[objetivo].x, m->entities[objetivo].y,
						ee_sk_can_see(m, e->team, &m->entities[objetivo]));
					return;
				}
				dispara(m, e, muro >= 0 ? muro : objetivo, attack, dt);
				return;
			}
			int paso = camina(m, e, m->entities[objetivo].x, m->entities[objetivo].y,
				m->entities[objetivo].building ? objetivo : -1,
				muro >= 0 ? 0 : celdas_a_tiro(range), e->state == EE_SK_ATTACK, speed * dt);

			if (muro >= 0 && (paso != EE_SK_PASO_SIGUE || e->ruta_clase == EE_ANDA_ASALTO) &&
				ee_sk_can_hit(m, e, &m->entities[muro])) {
				/* no hay por donde rodearla, o ya esta en el sitio mas cercano al que se
				 * puede ir y sigue por medio: la echa abajo desde donde esta */
				e->pendiente = objetivo;
				e->target = muro;
				return;
			}
			if (paso != EE_SK_PASO_NO)
				return;
			if (e->state == EE_SK_MOVE) {
				e->target = -1; /* no hay por donde: que siga su camino */
				e->sin_perseguir = EE_SK_DESCANSO;
			} else if (e->state == EE_SK_ATTACK) {
				/* sin otro camino, se abre paso por lo que lo corta */
				muro = e->ruta_fin >= 0 && e->ruta_clase == EE_ANDA_ASALTO ?
					estorbo_en(m, e, e->ruta_corte) : -1;

				if (muro >= 0 && muro != objetivo) {
					e->pendiente = m->entities[objetivo].muro ? -1 : objetivo;
					e->target = muro;
				} else {
					e->state = EE_SK_IDLE; /* no hay manera de llegar */
					e->target = -1;
				}
			}
			return;
		}
	}
	if (e->state == EE_SK_IDLE && e->fuera) {
		vuelve_a_su_puesto(m, e, speed, dt);
		return;
	}
	if (e->state == EE_SK_MOVE || e->state == EE_SK_ATTACK) {
		float dx = e->goal_x - e->x, dy = e->goal_y - e->y;

		if ((dx * dx + dy * dy < 0.0025f ||
			mueve(m, e, e->goal_x, e->goal_y, speed, dt) != EE_SK_PASO_SIGUE) &&
			(e->state != EE_SK_MOVE || !llega_sin_fin(m, e)))
			acaba_marcha(e); /* ha llegado hasta donde se puede */
	}
}

/* Las puertas se abren solas cuando se acerca alguien de su equipo. Es lo que se
 * ve: el paso lo deciden los caminos. */
static void mueve_puertas(ee_sk_match *m, float dt)
{
	size_t i, k;

	for (i = 0; i < cuantos(m, LISTA_MUROS); i++) {
		const ee_sk_entity *centro = &m->entities[cual(m, LISTA_MUROS, i)];
		float antes, abertura = centro->abertura;
		int alguien = 0, *lista, team;
		size_t n;

		if (!centro->alive || centro->puerta != EE_PUERTA_CELDAS / 2 + 1 ||
			centro->under_construction)
			continue;
		for (team = 0; team < m->n_jugadores && !centro->bloqueada && !alguien; team++) {
			if (!ee_alianzas_cruza(&m->alianzas, team, centro->team))
				continue;
			n = los_de_alrededor(m, team, centro->x, centro->y, EE_SK_PUERTA_CERCA, &lista);
			for (k = 0; k < n && !alguien; k++) {
				const ee_sk_entity *e = &m->entities[lista[k]];
				float dx = e->x - centro->x, dy = e->y - centro->y;

				alguien = e->alive && !e->building && !e->aire &&
					dx * dx + dy * dy < EE_SK_PUERTA_CERCA * EE_SK_PUERTA_CERCA;
			}
		}
		antes = abertura;
		acerca(&abertura, alguien ? 1.0f : 0.0f, EE_SK_PUERTA_RITMO * dt);
		for (k = 0; abertura != antes && k < cuantos(m, LISTA_MUROS); k++)
			if (de_la_puerta(&m->entities[cual(m, LISTA_MUROS, k)], centro->team, centro->grupo))
				m->entities[cual(m, LISTA_MUROS, k)].abertura = abertura;
	}
}

/* Zona en la que sale una unidad de ese edificio: un barco o una nave, en el agua o el vacio
 * del suyo, que puede no ser lo mas cercano; 0, cualquiera. */
static int zona_de_salida(const ee_sk_match *m, const ee_sk_entity *e, int edificio)
{
	float a, b;

	if (!m->caminos || !ee_sk_is_vessel(m, e))
		return 0;
	al_marco(m, m->entities[edificio].x, m->entities[edificio].y, &a, &b);
	return ee_paths_zone(m->caminos, clase_de(m, e), ee_paths_cell(m->caminos, a, b));
}

int ee_sk_trains_any(const ee_sk_match *m, uint32_t building_id)
{
	size_t i, n;
	const ee_sk_rule *r = tabla_reglas(m, &n);

	for (i = 0; i < n; i++)
		if (!r[i].building && ee_sk_trains(m, building_id, r[i].object_id))
			return 1;
	return 0;
}

int ee_sk_order_rally(ee_sk_match *m, int team, const int *sel, size_t n, float x, float y,
		int source, int quita)
{
	size_t i;
	int van = 0, k;

	if (!m || !sel || source >= (int)m->n_sources)
		return 0;
	for (i = 0; i < n; i++) {
		ee_sk_entity *e;

		if (sel[i] < 0 || (size_t)sel[i] >= m->n_entities)
			continue;
		e = &m->entities[sel[i]];
		if (e->alive && e->team == team && !e->building) {
			van += pone_reunion_caza(m, sel[i], x, y, quita);
			continue;
		}
		if (!e->alive || e->team != team || !e->building ||
			(!ee_sk_trains_any(m, e->type_id) && !ee_sk_is_shelter(e)))
			continue;
		e->reunion = !quita;
		e->reunion_x = limita(x, (float)m->width);
		e->reunion_y = limita(y, (float)m->height);
		e->reunion_fuente = source;
		for (k = 0; e->type_id == EE_SK_AIRPORT_ID && k < EE_SK_AIRE_CLASES; k++)
			pone_reunion_aire(m, e, k, x, y, quita);
		van++;
	}
	return van;
}

/* Manda a la recien entrenada al punto de reunion del edificio del que sale, si lo tiene. */
static void va_a_la_reunion(ee_sk_match *m, int nueva, int sitio)
{
	const ee_sk_entity *e = &m->entities[nueva], *s = &m->entities[sitio];

	if (e->aire == EE_AIR_PLANE) {
		if (e->base >= 0)
			(void)va_a_su_reunion(m, nueva, sitio);
		return;
	}
	if (!s->reunion)
		return;
	if (s->reunion_fuente >= 0 && m->economy && ee_economy_can_gather(
		ee_economy_get(m->economy, e->type_id),
		ee_economy_get(m->economy, m->sources[s->reunion_fuente].object_id),
		m->epoch[e->team])) {
		ee_sk_order_gather(m, e->team, &nueva, 1, s->reunion_fuente);
		if (e->state == EE_SK_GATHER)
			return;
	}
	ee_sk_order_move(m, e->team, &nueva, 1, s->reunion_x, s->reunion_y);
}

/* Una unidad que estaba dentro del edificio aparece a su lado, la `puesto` de `n`, y va al
 * punto de reunion si lo tiene. */
void sale_junto_a(ee_sk_match *m, int unidad, int sitio, int puesto, int n)
{
	ee_sk_entity *e = &m->entities[unidad];

	sale_a_terreno_libre(m, e, 0);
	formacion(e->x, e->y, (size_t)puesto, (size_t)n, EE_SK_FORMACION, &e->x, &e->y);
	e->x = limita(e->x, m->width);
	e->y = limita(e->y, m->height);
	sale_a_terreno_libre(m, e, 0);
	e->goal_x = e->x;
	e->goal_y = e->y;
	if (m->entities[sitio].alive)
		va_a_la_reunion(m, unidad, sitio);
}

int sale_del_edificio(ee_sk_match *m, int sitio, uint32_t type_id)
{
	int team = m->entities[sitio].team;
	float x = m->entities[sitio].x, y = m->entities[sitio].y;
	int slot;
	ee_sk_entity *e;

	if (type_id == EE_SK_ICBM_ID) {
		m->entities[sitio].misiles++;
		return 1;
	}
	slot = ee_sk_spawn(m, type_id, team, x + 2.0f, y + 2.0f);
	if (slot < 0)
		return 0;
	e = &m->entities[slot];
	sale_a_terreno_libre(m, e, zona_de_salida(m, e, sitio));
	if (e->aire == EE_AIR_PLANE) {
		/* sale del hangar de su base o, si se ha llenado mientras tanto, de otra */
		int base = asigna_base(m, e, sitio) ? sitio : base_cercana(m, e, team, x, y, 1.0e9f);

		if (base >= 0 && asigna_base(m, e, base)) {
			sitio_puesto(m, e, &e->x, &e->y);
			e->goal_x = e->x;
			e->goal_y = e->y;
		}
	}
	if (ee_sk_is_merchant(e))
		e->puerto[0] = sitio;
	va_a_la_reunion(m, slot, sitio);
	return 1;
}

/* Cada edificio avanza lo suyo. */
static void produce(ee_sk_match *m, int team, float dt)
{
	size_t i = 0;

	while (i < m->n_colas) {
		ee_sk_cola *c = &m->colas[i];
		int edificio = c->edificio;

		if (c->equipo == team && !ee_sk_disabled(&m->entities[edificio])) {
			c->falta -= dt;
			if (!(c->falta > 0.0f)) {
				if (!ee_sk_trains(m, m->entities[edificio].type_id, c->tipo[0]))
					/* el edificio ha cambiado y ya no la entrena */
					(void)ee_sk_cancel_order(m, team, edificio, 0, NULL);
				else if (sale_del_edificio(m, edificio, c->tipo[0]))
					quita_de_la_cola(m, cola_de(m, edificio), 0);
				else
					c->falta = 0.0f; /* espera, ya pagada, a que haya hueco */
			}
		}
		/* si era el ultimo encargo, la cola ya no esta y en su sitio hay otra */
		i += i < m->n_colas && m->colas[i].edificio == edificio;
	}
}

/* Avanza la investigacion del equipo. Al terminar, la tecnologia queda
 * investigada y los objetos que la pedian como prerrequisito se desbloquean
 * (lo consulta ee_sk_available). Si el edificio que la ofrecia ya no esta, se
 * devuelve el coste y se saca de la cola, igual que con las unidades. */
static void investiga(ee_sk_match *m, int team, float dt)
{
	const ee_tech_node *node;
	int i;

	if (m->research_len[team] <= 0)
		return;
	node = m->techtree ?
		ee_techtree_get(m->techtree, m->research_queue[team][0]) : NULL;
	i = m->civs ? edificio_que_investiga(m, team, node) : -1;
	if (i >= 0 && ee_sk_disabled(&m->entities[i]))
		return; /* todos los que la ofrecen estan parados */
	m->research_left[team] -= dt;
	if (m->research_left[team] > 0.0f)
		return;
	if (!node || edificio_que_investiga(m, team, node) < 0) {
		if (node)
			for (i = 0; i < 7; i++)
				m->stock[team][i] += (float)node->cost[i];
	} else if (m->researched) {
		aplica_tech(m, team, node->tech_id, 1);
		m->investigadas[team]++;
	}
	quita_de_la_investigacion(m, team, 0);
}

/* ------------------------------------------------------------------ bucle */

/* 1 si al equipo le queda algun edificio terminado que entrene unidades. */
static int puede_producir(const ee_sk_match *m, int team)
{
	size_t i, k, n;
	const ee_sk_rule *r = tabla_reglas(m, &n);

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive || e->team != team || !e->building || e->under_construction ||
			e->muro || e->type_id == EE_SK_HOUSE_ID)
			continue;
		for (k = 0; k < n; k++)
			if (!r[k].building && ee_sk_trains(m, e->type_id, r[k].object_id))
				return 1;
	}
	return 0;
}

/* 1 si a la unidad la apartan sus vecinas: ni las que vuelan ni las que trabajan. */
static int se_aparta(const ee_sk_entity *e)
{
	return e->alive && !e->building && !e->aire && (e->state == EE_SK_IDLE ||
		e->state == EE_SK_MOVE || e->state == EE_SK_ATTACK || e->state == EE_SK_CONVERT ||
		(e->state == EE_SK_TRADE && e->moving));
}

/* Hacia donde se aparta `i` de `k` si estan justo encima: cada una hacia un lado. */
static void se_reparten(int i, int k, float *x, float *y)
{
	static const float hacia[8][2] = {
		{ 1.0f, 0.0f }, { 0.7f, 0.7f }, { 0.0f, 1.0f }, { -0.7f, 0.7f },
		{ -1.0f, 0.0f }, { -0.7f, -0.7f }, { 0.0f, -1.0f }, { 0.7f, -0.7f }
	};

	*x = hacia[(i + k) & 7][0] * (i < k ? 1.0f : -1.0f);
	*y = hacia[(i + k) & 7][1] * (i < k ? 1.0f : -1.0f);
}

/* Mueve a `e` la mitad de (px, py), y como mucho `tope`, sin salirse de por donde puede
 * andar. */
static void empuja(ee_sk_match *m, ee_sk_entity *e, float px, float py, float tope)
{
	float d = sqrtf(px * px + py * py), x, y;

	if (d < 0.05f)
		return;
	d = (0.5f * d < tope ? 0.5f : tope / d);
	x = limita(e->x + px * d, m->width);
	y = limita(e->y + py * d, m->height);
	if (m->caminos) {
		int clase = clase_de(m, e);
		float a0, b0, a1, b1;

		al_marco(m, e->x, e->y, &a0, &b0);
		al_marco(m, x, y, &a1, &b1);
		if (!ee_paths_line(m->caminos, clase, a0, b0, a1, b1, NULL) ||
			!ee_paths_zone(m->caminos, clase, ee_paths_cell(m->caminos, a1, b1)))
			return;
	}
	e->x = x;
	e->y = y;
}

/* 1 si el barco se aparta de los demas: tambien cuando va o viene con la pesca. */
static int barco_se_aparta(const ee_sk_entity *e)
{
	return se_aparta(e) || (e->alive && !e->building && !e->aire && e->state == EE_SK_GATHER &&
		e->moving);
}

/* Aparta un barco de los que tiene encima, sean de quien sean. El que esta parado se retira
 * de cualquier otro parado; el que anda se echa a un lado y sigue, sin perder camino. */
static void aparta_barco(ee_sk_match *m, int i)
{
	ee_sk_entity *e = &m->entities[i];
	const ee_sk_indice *q = m->indice;
	float mia = eslora(e->type_id), alcance = 0.5f * EE_SK_HUECO_MAR * (mia + 3.5f);
	float px = 0.0f, py = 0.0f, x, y, d;
	int c0, c1, f0, f1, c, f, k, team, miradas = 0;

	if (!barco_se_aparta(e))
		return;
	x = e->goal_x - e->x;
	y = e->goal_y - e->y;
	/* ya casi esta en su sitio: que llegue */
	if ((e->state == EE_SK_MOVE || e->state == EE_SK_GATHER) && x * x + y * y < 1.0f)
		return;
	c0 = columna(q, e->x - alcance);
	c1 = columna(q, e->x + alcance);
	f0 = fila(q, e->y - alcance);
	f1 = fila(q, e->y + alcance);
	for (team = 0; team < m->n_jugadores; team++)
		for (f = f0; f <= f1; f++)
			for (c = c0; c <= c1; c++)
				for (k = q->cabeza[team] ? q->cabeza[team][f * q->columnas + c] : -1;
					k >= 0 && miradas < EE_SK_VECINAS; k = q->siguiente[k]) {
					const ee_sk_entity *o = &m->entities[k];
					float separa;

					if (k == i || !o->alive || o->building || o->aire || ee_sk_aboard(o) ||
						(!e->moving && o->moving) || !ee_sk_is_vessel(m, o))
						continue;
					miradas++;
					x = e->x - o->x;
					y = e->y - o->y;
					d = sqrtf(x * x + y * y);
					separa = 0.5f * EE_SK_HUECO_MAR * (mia + eslora(o->type_id));
					if (d >= separa)
						continue;
					if (d < 0.01f) {
						se_reparten(i, k, &x, &y);
					} else {
						x /= d;
						y /= d;
					}
					if (e->moving) {
						/* solo de lado, y nada si ya lo deja atras; de frente, cada
						 * uno por su derecha */
						float lado = e->dir_x * y - e->dir_y * x;

						if (e->dir_x * x + e->dir_y * y > 0.3f)
							continue;
						lado = lado > 0.1f ? 1.0f : -1.0f;
						x = -e->dir_y * lado;
						y = e->dir_x * lado;
					}
					px += x * (separa - d);
					py += y * (separa - d);
				}
	empuja(m, e, px, py, e->moving ? EE_SK_RODEO_MAR : EE_SK_EMPUJON_MAR);
}

/* Aparta un poco a la unidad de las suyas que tiene encima, para que no se vean varias
 * como una. Las paradas se apartan entre si y las que andan, tambien. Se miran como mucho
 * EE_SK_VECINAS, y cada una un paso si y otro no. Los barcos van aparte. */
static void aparta_de_las_suyas(ee_sk_match *m, int i)
{
	ee_sk_entity *e = &m->entities[i];
	const ee_sk_indice *q = m->indice;
	int c0, c1, f0, f1, c, f, k, miradas = 0;
	float px = 0.0f, py = 0.0f, d, x, y;

	if (((unsigned long)i + m->ticks) & 1ul)
		return;
	if (ee_sk_is_vessel(m, e)) {
		aparta_barco(m, i);
		return;
	}
	if (!se_aparta(e))
		return;
	/* ya casi esta en su sitio: que llegue */
	x = e->goal_x - e->x;
	y = e->goal_y - e->y;
	if (e->state == EE_SK_MOVE && x * x + y * y < 1.0f)
		return;
	c0 = columna(q, e->x - EE_SK_SEPARA);
	c1 = columna(q, e->x + EE_SK_SEPARA);
	f0 = fila(q, e->y - EE_SK_SEPARA);
	f1 = fila(q, e->y + EE_SK_SEPARA);
	for (f = f0; f <= f1; f++)
		for (c = c0; c <= c1; c++)
			for (k = q->cabeza[e->team][f * q->columnas + c]; k >= 0 && miradas < EE_SK_VECINAS;
				k = q->siguiente[k]) {
				const ee_sk_entity *o = &m->entities[k];

				miradas++;
				if (k == i || o->moving != e->moving || !se_aparta(o))
					continue;
				x = e->x - o->x;
				y = e->y - o->y;
				d = x * x + y * y;
				if (d >= EE_SK_SEPARA * EE_SK_SEPARA)
					continue;
				d = sqrtf(d);
				if (d < 0.01f) {
					se_reparten(i, k, &x, &y);
				} else {
					x /= d;
					y /= d;
				}
				px += x * (EE_SK_SEPARA - d);
				py += y * (EE_SK_SEPARA - d);
			}
	empuja(m, e, px, py, EE_SK_EMPUJON);
}

/* Una medida mas para la grafica del final, si ya toca. */
static void apunta_historia(ee_sk_match *m)
{
	uint32_t hay[EE_SK_TEAMS] = { 0 };
	size_t i;
	int k, j, toca;

	if (m->historia_cada <= 0.0f)
		m->historia_cada = EE_SK_HISTORIA_CADA;
	if (m->time < (float)m->historia_n * m->historia_cada)
		return;
	while (m->time >= (float)EE_SK_HISTORIA * m->historia_cada) {
		for (k = 0; k < EE_SK_TEAMS; k++)
			for (j = 0; 2 * j < m->historia_n; j++)
				m->historia[k][j] = m->historia[k][2 * j];
		m->historia_n = (m->historia_n + 1) / 2;
		m->historia_cada *= 2.0f;
	}
	if (m->time < (float)m->historia_n * m->historia_cada)
		return;
	toca = (int)(m->time / m->historia_cada);
	if (toca >= EE_SK_HISTORIA)
		toca = EE_SK_HISTORIA - 1;
	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && !m->entities[i].building)
			hay[m->entities[i].team]++;
	/* lo que falte por detras es de una partida guardada antes de que se apuntara */
	for (k = 0; k < EE_SK_TEAMS; k++)
		for (j = m->historia_n; j <= toca; j++)
			m->historia[k][j] = hay[k];
	m->historia_n = toca + 1;
}

void ee_sk_update(ee_sk_match *m, float dt)
{
	size_t i;
	int team;
	int vivos[EE_SK_TEAMS] = { 0 }, en_pie[EE_SK_TEAMS] = { 0 };
	unsigned caidos = 0, ganan = 0;

	if (!m || dt <= 0.0f)
		return;
	if (dt > 0.1f)
		dt = 0.1f;
	m->time += dt;
	m->ticks++;
	m->busquedas = EE_SK_BUSQUEDAS;
	if (m->muros_cambio)
		ee_sk_walls_refresh(m);
	else if (m->estorbos_cambio || !m->caminos)
		rehace_caminos(m);
	fuentes_al_dia(m);
	/* el historial de capital se mide antes de mover nada: asi un equipo que
	 * la tiene al empezar la cuenta como suya aunque caiga en este paso */
	for (team = 0; team < m->n_jugadores; team++)
		if (tiene_capital(m, team))
			m->tuvo_capital[team] = 1;
	maravillas_paso(m, dt);
	if (m->mejoras.n) {
		unsigned cambian = ee_mejoras_paso(&m->mejoras, dt);

		for (team = 0; team < m->n_jugadores; team++)
			if (cambian & (1u << team))
				pone_al_dia_la_vida(m, team);
	}
	revisa_colas(m);
	if (ee_alianzas_paso(&m->alianzas, dt))
		ee_sk_relaciones(m);
	for (team = 0; team < m->n_jugadores && !m->result && !m->ia_parada; team++)
		if (m->ia[team].automatico && !ee_sk_eliminado(m, team)) {
			if (m->guion)
				m->guion->piensa = 1;
			ia_piensa(m, team, dt);
			if (m->guion)
				m->guion->piensa = 0;
		}
	for (team = 0; team < m->n_jugadores; team++) {
		int r;

		if (ee_sk_eliminado(m, team))
			continue;
		produce(m, team, dt);
		investiga(m, team, dt);
		avanza_epoca(m, team, dt);
		/* racion provisional de la capital, solo de los recursos que el mapa no
		 * trae (ver EE_SK_SUPPLY_*): en los mapas de tutorial, que solo tienen
		 * madera, evita que la partida se bloquee */
		if (!m->guion && tiene_capital(m, team))
			for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++)
				if (!(m->source_mask & (1u << r)))
					m->stock[team][r] +=
						(r == EE_RESOURCE_FOOD ? EE_SK_SUPPLY_FOOD : EE_SK_SUPPLY_OTHER) * dt;
	}
	civ_paso(m);
	poderes_paso(m, dt);
	prepara_indice(m);
	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && !ee_sk_eliminado(m, m->entities[i].team)) {
			actualiza_entidad(m, &m->entities[i], dt);
			aparta_de_las_suyas(m, (int)i);
			recoloca(m, (int)i);
		}
	armas_paso(m, dt);
	m->cura_dt += dt;
	if (m->economy && m->cura_dt >= EE_SK_RONDA) {
		cura(m, m->cura_dt);
		m->cura_dt = 0.0f;
	}
	if (m->muros_cambio)
		ee_sk_walls_refresh(m);
	else if (m->estorbos_cambio)
		rehace_caminos(m);
	mueve_puertas(m, dt);
	misiles_paso(m, dt);
	religion_paso(m, dt);
	revisa_colas(m); /* las de lo que ha caido en este paso */
	niebla_paso(m, dt);
	m->indice->activo = 0;
	apunta_historia(m);
	if (m->guion) { /* quien gana y quien pierde lo dice el */
		guion_paso(m, dt);
		return;
	}
	if (m->result)
		return;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive)
			continue;
		en_pie[e->team] = 1;
		vivos[e->team] += !e->building;
	}
	for (team = 0; team < m->n_jugadores; team++) {
		if (!vivos[team])
			vivos[team] = puede_producir(m, team);
		if (vivos[team])
			m->tuvo_unidades[team] = 1;
		else if (!m->tuvo_unidades[team])
			vivos[team] = en_pie[team];
	}
	/* un jugador cae cuando se queda sin unidades y sin donde entrenarlas, o cuando pierde la
	 * capital que llego a tener y no le queda ni centro de ciudad ni puerto; el que el escenario deja sin capital aguanta mientras
	 * le queden unidades */
	for (team = 0; team < m->n_jugadores; team++)
		if (m->tuvo_capital[team] && !tiene_capital(m, team))
			m->capital[team] = otra_capital(m, team);
	for (team = 0; team < m->n_jugadores; team++)
		if (m->alianzas.estado[team] == EE_JUG_EN_JUEGO &&
			(!vivos[team] || (m->tuvo_capital[team] && !tiene_capital(m, team))))
			caidos |= 1u << team;
	if (caidos)
		ee_alianzas_elimina(&m->alianzas, caidos);
	/* gana quien se queda sin nadie en contra. El jugador 0, si cae, solo sigue pendiente
	 * mientras le quede un aliado; y si caen todos a la vez, pierde */
	if (ee_alianzas_fin(&m->alianzas, &ganan) != EE_FIN_EN_CURSO)
		m->result = ganan & 1u ? 1 : -1;
	else if (m->alianzas.estado[0] == EE_JUG_ELIMINADO &&
		!(m->alianzas.aliados[0] & m->alianzas.en_juego))
		m->result = -1;
}

void pon_en_su_sitio(ee_sk_match *m, int indice)
{
	if (!m->caminos || m->estorbos_cambio)
		rehace_caminos(m);
	sale_a_terreno_libre(m, &m->entities[indice], 0);
}

void retira_entidad(ee_sk_match *m, int indice, int muere)
{
	ee_sk_entity *e = &m->entities[indice];
	int team = e->team, a_bordo = e->a_bordo;
	uint32_t perdidas = m->perdidas[team], derribados = m->derribados[team];
	size_t i;

	if (!e->alive)
		return;
	if (e->grupo) { /* las celdas de una puerta, juntas */
		int grupo = e->grupo;

		for (i = 0; i < m->n_entities; i++)
			if (de_la_puerta(&m->entities[i], team, grupo))
				dana_entidad(m, (int)i, m->entities[i].hp + 1.0f);
	} else {
		dana_entidad(m, indice, e->hp + 1.0f);
	}
	if (a_bordo > 0) {
		ee_sk_entity *t = &m->entities[a_bordo - 1];

		t->dentro -= poblacion_de(m, e->type_id);
		if (t->dentro < 0)
			t->dentro = 0;
		e->a_bordo = 0;
	}
	if (!muere) {
		m->perdidas[team] = perdidas;
		m->derribados[team] = derribados;
	}
}

int mete_en(ee_sk_match *m, int indice, int donde)
{
	ee_sk_entity *e = &m->entities[indice], *t = &m->entities[donde];

	if (indice == donde || !e->alive || !t->alive || e->team != t->team || e->building)
		return 0;
	if (e->aire == EE_AIR_PLANE) {
		if (!es_base(m, donde, e->team) || !asigna_base(m, e, donde))
			return 0;
		e->altura = 0.0f;
		sitio_puesto(m, e, &e->x, &e->y);
		e->goal_x = e->x;
		e->goal_y = e->y;
		return 1;
	}
	if (t->a_bordo > 0 || ee_sk_transport_slots(m, t) < t->dentro + poblacion_de(m, e->type_id))
		return 0;
	e->a_bordo = donde + 1;
	e->state = EE_SK_ABOARD;
	e->ronda_va = ++t->dentro; /* salen en el orden contrario */
	t->dentro += poblacion_de(m, e->type_id) - 1;
	e->x = e->goal_x = t->x;
	e->y = e->goal_y = t->y;
	return 1;
}

void olvida_tecnologias(ee_sk_match *m, int team)
{
	if (m->researched)
		memset(m->researched + (size_t)team * m->researched_n, 0, m->researched_n);
	if (m->tablas)
		memset(m->tablas->bono[team], 0, m->tablas->n_objetos * sizeof **m->tablas->bono);
}
