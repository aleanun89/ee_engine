/* SPDX-License-Identifier: GPL-3.0-only */
/* Escaramuza propia: entidades, produccion, recoleccion, combate e IA rival.
 *
 * Los IDs de objeto y su disponibilidad por epoca salen de dbobjects.dat y
 * dbtechtree.dat reales. Si se le pasa el arbol tecnologico (`ee_techtree_db`),
 * los costes, los tiempos de entrenamiento y de obra, el coste de avanzar de
 * epoca y los edificios que entrenan cada unidad son los reales del juego; sin
 * arbol se usan los PROVISIONALES de la tabla de reglas. La vida, el ataque, el
 * alcance, la cadencia y los multiplicadores salen de dbobjects.dat y
 * dbfamily.dat; la escala de la velocidad es provisional.
 *
 * Con arbol tambien hay investigacion: cada equipo encola tecnologias en un
 * edificio que las ofrezca, paga su coste y espera su tiempo; al terminar, los
 * objetos que las piden como prerrequisito pasan a estar disponibles, los que
 * sustituyen dejan de ofrecerse y las unidades que hubiera cambian de tipo. Tambien
 * se ofrecen las que solo suben la vida, el ataque, la velocidad o el ritmo de
 * recoleccion de un grupo de objetos o el alcance de la cura del hospital.
 */
#ifndef EE_SKIRMISH_H
#define EE_SKIRMISH_H

#include <stddef.h>
#include <stdint.h>

#include "ee/alianzas.h"
#include "ee/aviones-b.h"
#include "ee/caracter-ia.h"
#include "ee/comercio.h"
#include "ee/economy.h"
#include "ee/granjas.h"
#include "ee/mejoras.h"
#include "ee/misil.h"
#include "ee/recuerdo.h"
#include "ee/reglas-epoca.h"
#include "ee/calamidades.h"
#include "ee/conversion.h"
#include "ee/religion.h"
#include "ee/civ.h"
#include "ee/sigilo.h"
#include "ee/techtree.h"
#include "ee/vision.h"
#include "ee/walls.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EE_SK_TEAMS 12 /* sitio para jugadores; los que juegan, ee_sk_match.n_jugadores */
#define EE_SK_MAX_ENTITIES 16384
#define EE_SK_QUEUE 40 /* encargos por edificio */
#define EE_SK_HISTORIA 64 /* medidas de cada jugador para la grafica del final */
#define EE_SK_RESEARCH_QUEUE 4 /* tecnologias en cola por equipo */
#define EE_SK_START_CITIZENS 4
#define EE_SK_CAPITAL_ID 41u /* Capitol */
#define EE_SK_CITIZEN_ID 32u /* Citizen */
#define EE_SK_BARRACKS_ID 34u /* Barracks */
#define EE_SK_HOUSE_ID 37u /* House */
#define EE_SK_WALL_ID 467u /* Wall - Copper: la muralla del primer nivel */
#define EE_SK_GATE_ID 473u /* Gate - Copper */
#define EE_SK_AIRPORT_ID 66u /* Airport */
#define EE_SK_AA_ID 145u /* AA10 Gun 88mm: solo dispara a lo que vuela */
/* La pista del aeropuerto: tres tramos de 2 x 2 celdas del juego delante del
 * hangar, como en los escenarios. */
#define EE_SK_PISTA 6
#define EE_SK_DESNIVEL_PISTA 0.25f /* lo que puede subir o bajar su suelo */
#define EE_SK_HUECOS 4 /* armas por portaaviones, con la regla extra */
#define EE_SK_HANGAR 15 /* aviones por aeropuerto o portaaviones */
#define EE_SK_CUBIERTA 3 /* los que salen en fila de la cubierta de un portaaviones */
/* Las maravillas: el poder de cada una (+844 de sus datos; la estacion, por su moral). */
enum {
	EE_SK_MARAVILLA_BABILONIA = 1, /* los sacerdotes convierten a varios a la vez */
	EE_SK_MARAVILLA_ISHTAR,        /* murallas, puertas y torres mas duras */
	EE_SK_MARAVILLA_FARO,          /* se ve toda el agua de los alrededores */
	EE_SK_MARAVILLA_COLISEO,       /* mas poblacion propia y menos de los enemigos */
	EE_SK_MARAVILLA_BIBLIOTECA,    /* se ven los edificios enemigos */
	EE_SK_MARAVILLA_ZEUS,          /* las unidades se curan solas */
	EE_SK_MARAVILLA_ESTACION,      /* moral a todas las naves (The Art of Conquest) */
	EE_SK_MARAVILLAS
};
#define EE_SK_MARAVILLAS_META 6 /* las que se pueden pedir para ganar, como mucho */
/* Minutos que hay que tenerlas en pie para ganar si no se elige otra cosa (valor propio), y los que
 * se pueden elegir como mucho. */
#define EE_SK_MARAVILLAS_MINUTOS 10
#define EE_SK_MARAVILLAS_MINUTOS_MAX 60
#define EE_SK_MARAVILLAS_ESPERA (60.0f * EE_SK_MARAVILLAS_MINUTOS)
/* Valores propios de los poderes: lo que ganan de vida los muros y torres con Ishtar; celdas del
 * juego a las que llega el Faro; parte del tope de poblacion de cada enemigo que pasa al dueno
 * del Coliseo; y puntos por segundo con Zeus. */
#define EE_SK_ISHTAR_VIDA 0.5f
#define EE_SK_FARO_ALCANCE 40.0f
#define EE_SK_COLISEO_PARTE 0.1f
#define EE_SK_ZEUS_CURA 1.0f
/* Los heroes: uno de cada clase a la vez (suposicion; el juego tiene un tope). */
enum { EE_SK_ESTRATEGA = 1, EE_SK_GUERRERO };
#define EE_SK_HEROES_TOPE 1
/* Clases de avion, que salen del hangar y se reunen por separado. */
enum {
	EE_SK_AIRE_CAZA = 0,   /* cazas y cazabombarderos (familia 5) */
	EE_SK_AIRE_BOMBARDERO, /* bombarderos (20) */
	EE_SK_AIRE_NUCLEAR,    /* bombarderos atomicos (42) */
	EE_SK_AIRE_CLASES
};
#define EE_SK_BASE_PERDIDA (-2)
#define EE_SK_INVISIBLE_ID 719u     /* corta el paso sin verse, en los escenarios */
#define EE_SK_INVISIBLE_AOC_ID 877u /* el mismo en The Art of Conquest */
#define EE_SK_WALL_CELLS 256 /* tramos de una orden de muralla, como mucho */
/* Lo que se aparta de su camino quien avanza atacando, y desde donde ve un medico parado
 * a un herido, en celdas. Provisionales. */
#define EE_SK_CORREA 12.0f
#define EE_SK_MEDICO_VE 10.0f
#define EE_SK_AGGRO 8.0f     /* celdas: distancia a la que se busca enemigo */
#define EE_SK_GATHER_REACH 0.9f
/* Recolectores que caben a la vez en una fuente del mapa (ee_fuente_plazas), y distancia a la pared de un
 * deposito desde la que se descarga. */
#define EE_SK_POR_FUENTE 6
#define EE_SK_DESCARGA 0.6f
/* Si el puesto junto a la fuente cae en el agua o en un edificio, se trabaja desde la
 * celda libre mas cercana, hasta esta distancia. */
#define EE_SK_GATHER_LEJOS 1.9f
#define EE_SK_SETTLEMENT_ID 43u
#define EE_SK_TOWN_CENTER_ID 35u
#define EE_SK_TOWER_ID 47u /* Guard Tower - Paleo: la torre del primer nivel */
#define EE_SK_HOSPITAL_ID 62u
#define EE_SK_FORTRESS_ID 672u
#define EE_SK_TELEPORTER_ID 787u /* The Art of Conquest */
#define EE_SK_DOCK_ID 36u
#define EE_SK_SHIPYARD_ID 65u /* Navy Yard */
/* Portaaviones y su mejora: barcos que son la base de sus aviones. */
#define EE_SK_CARRIER_ID 126u
#define EE_SK_CARRIER_2_ID 127u
/* El espacio, solo en The Art of Conquest: el muelle, que va en el borde del vacio como un
 * puerto; el portaaviones, que fabrica sus cazas; y la torreta. */
#define EE_SK_SPACE_DOCK_ID 728u
#define EE_SK_SPACE_CARRIER_ID 755u
#define EE_SK_SPACE_TRANSPORT_ID 756u
#define EE_SK_SPACE_FIGHTER_ID 758u
#define EE_SK_SPACE_TURRET_ID 770u
/* Bombarderos atomicos. */
#define EE_SK_B29_ID 70u
#define EE_SK_B52_ID 217u
#define EE_SK_TITAN_ID 87u
#define EE_SK_ZEUS_ID 245u
#define EE_SK_MERCHANT_ID EE_MERCHANT_ID /* el barco del comercio, que es propio */
#define EE_SK_TRANSPORT_ID 313u /* el transporte del primer nivel */
/* Desde cuanto de un transporte se sube y hasta donde deja a los que bajan, en celdas del
 * juego: +932 y +936 de sus datos. */
#define EE_SK_SUBIR_REACH 3.0f
#define EE_SK_BAJAR_REACH 4
/* Solo en la expansion y con su poder */
#define EE_SK_MERCADO_ID 801u
#define EE_SK_SAS_ID 771u
#define EE_SK_NINJA_ID 748u
/* El avion de los paracaidistas: sale en cuanto su aeropuerto tiene punto de reunion, o a donde
 * se le mande, los suelta alli y se va. Ocupa la poblacion de los que lleva. */
#define EE_SK_PARACAIDISTAS_ID 737u
#define EE_SK_PARACAIDISTAS 8
#define EE_SK_BASE_MISILES_ID 749u
#define EE_SK_ICBM_ID 750u /* no llega a ser una unidad: se queda en la base */
#define EE_SK_ICBM_MAX 5   /* los que guarda cada una */
#define EE_SK_GRANARY_ID EE_GRANERO_ID
#define EE_SK_FARM_ID EE_GRANJA_ID
/* The Art of Conquest: una mejora del granero cambia las granjas por estas, que dan comida
 * solas; la torre y la muralla de madera; y la puerta que se abre en ella */
#define EE_SK_ROBOT_FARM_ID 826u
#define EE_SK_WOOD_TOWER_ID 786u
#define EE_SK_WOOD_WALL_ID 736u
#define EE_SK_WOOD_GATE_ID 785u
/* Racion provisional de la capital, por segundo y solo de los recursos que el
 * mapa no trae: evita el bloqueo en los mapas que no tienen minas (los de
 * tutorial solo traen madera). No esta medida en el juego y la recoleccion real
 * sigue siendo mucho mas rentable. */
#define EE_SK_SUPPLY_FOOD 2.0f
#define EE_SK_SUPPLY_OTHER 1.0f
/* El tiempo del arbol tecnologico son milisegundos: la guia da 30 s para el granero y
 * la granja, 35 para la casa y 110 para el hospital, que es el valor bruto entre 1000. */
#define EE_SK_TECH_TIME_MS 1000.0f

enum {
	EE_SK_IDLE = 0,
	EE_SK_MOVE,
	EE_SK_GATHER,
	EE_SK_ATTACK,
	EE_SK_BUILD,
	EE_SK_LAND, /* avion de vuelta al aeropuerto */
	EE_SK_POPULATE, /* ciudadano que va a quedarse en un edificio */
	EE_SK_REPAIR,   /* ciudadano que repara un edificio, el de build_site */
	EE_SK_BOARD,    /* va a subir al transporte `target` */
	EE_SK_ABOARD,   /* esta dentro de un transporte: ver a_bordo */
	EE_SK_UNLOAD,   /* transporte que va a dejar a los suyos en tierra */
	EE_SK_TRADE,    /* mercante en su ruta */
	EE_SK_CONVERT,  /* sacerdote que convierte a `target` */
	EE_SK_CALAMITY, /* profeta que va a invocar una sobre `target` o en su destino */
	EE_SK_SABOTAGE  /* va a sabotear el edificio `target`: ee_sk_order_sabotage */
};

/* Como se hace una marcha. */
enum {
	EE_SK_MODO_DERECHO = 0, /* sin pararse */
	EE_SK_MODO_ATACA,       /* atacando lo que se encuentre, y sigue */
	EE_SK_MODO_PATRULLA,    /* lo mismo, yendo y viniendo entre dos puntos */
	EE_SK_MODO_CURA,        /* medico que va hacia un herido */
	EE_SK_MODO_EXPLORA,     /* a lo que no se ha visto, un sitio tras otro */
	EE_SK_MODO_ESCOLTA      /* con otra unidad, y ataca a quien se le acerque */
};

/* Lo que hace una unidad parada, o que acaba con su objetivo, con los enemigos que ve. */
enum {
	EE_SK_AGRESIVO = 0, /* va a por ellos */
	EE_SK_DEFIENDE,     /* solo a por los que se acercan a su puesto, y vuelve a el */
	EE_SK_MANTIENE,     /* no se mueve: ataca a los que tiene a tiro */
	EE_SK_ACTITUDES
};

/* Motivo por el que una tecnologia no se puede encolar (0 = se puede). */
enum {
	EE_SK_TECH_OK = 0,
	EE_SK_TECH_SIN_ARBOL,      /* la partida no tiene arbol tecnologico */
	EE_SK_TECH_NO_EXISTE,      /* el ID no esta en el arbol */
	EE_SK_TECH_NO_INVESTIGABLE,/* la fila no es una tecnologia de investigacion */
	EE_SK_TECH_SIN_EDIFICIO,   /* ningun edificio del equipo la ofrece */
	EE_SK_TECH_EPOCA,          /* no esta disponible en la epoca del equipo */
	EE_SK_TECH_REQUISITO,      /* falta investigar la tecnologia requisito */
	EE_SK_TECH_YA_INVESTIGADA,
	EE_SK_TECH_EN_COLA,
	EE_SK_TECH_COLA_LLENA,
	EE_SK_TECH_FALTAN_RECURSOS
};

/* Tope de poblacion: el de la capital mas el de cada casa terminada. */
#define EE_SK_TRAINS_MAX 6
#define EE_SK_ROSTER_MAX 160 /* sitio de sobra para cualquier lista de ee_sk_roster */
/* Parte del coste de un edificio que cuesta repararlo del todo. Provisional. */
#define EE_SK_REPARAR_COSTE 0.5f
#define EE_SK_BUILD_REACH 0.9f /* hasta la pared de la obra */
/* Lado de una celda del marco del juego medido en la rejilla del mapa, que esta
 * girada 45 grados respecto a el: 1/raiz(2). */
#define EE_SK_CELDA_JUEGO 0.70710678f
/* Segundos que vuela de mas un avion por cada epoca desde los primeros. Propio: en los datos
 * todos vuelan 30. */
#define EE_SK_VUELO_POR_EPOCA 4.0f
#define EE_SK_EPOCA_AVIONES 9 /* la primera con aviones, desde 0 */
/* Unidades en todo el mapa. El juego deja elegir 100, 250, 500 u 800; cual trae
 * puesto no se sabe. */
#define EE_SK_UNIT_LIMIT_MAX 9000
#define EE_SK_UNIT_LIMIT 500
/* Lo que aguanta de mas una unidad por cada punto de moral. */
#define EE_SK_MORAL_AGUANTE 0.1f
/* Hacia donde mira un edificio sin girar (el +Y del marco del juego), en la
 * rejilla del mapa: (EE_SK_FRENTE, EE_SK_FRENTE). */
#define EE_SK_FRENTE 0.70710678f

/* Motivo por el que un edificio no se puede levantar (0 = se puede). */
enum {
	EE_SK_OBRA_OK = 0,
	EE_SK_OBRA_NO_CONSTRUIBLE, /* no es un edificio que se levante */
	EE_SK_OBRA_NO_DISPONIBLE,  /* falta la epoca o la tecnologia */
	EE_SK_OBRA_FALTAN_RECURSOS,
	EE_SK_OBRA_FUERA_DEL_MAPA, /* la huella se sale del mapa */
	EE_SK_OBRA_SOBRE_EDIFICIO, /* pisa un edificio o una obra, de quien sea */
	EE_SK_OBRA_SOBRE_RECURSO,  /* pisa una mina, un arbol... sin agotar */
	EE_SK_OBRA_SOBRE_AGUA,
	EE_SK_OBRA_EN_CUESTA,      /* la pista pide terreno llano */
	EE_SK_OBRA_YA_HAY_MURO,    /* tramo de muralla propia ya puesto */
	EE_SK_OBRA_SIN_MURALLA,    /* la puerta pide cinco tramos en linea */
	EE_SK_OBRA_SOBRE_ESPACIO,
	EE_SK_OBRA_SIN_ORILLA,     /* el puerto va en el agua, pegado a tierra */
	EE_SK_OBRA_SIN_EXPLORAR,   /* el equipo no ha visto nunca ese sitio */
	EE_SK_OBRA_NO_SE_VE,       /* lo ocupa algo que el equipo no ve */
	EE_SK_OBRA_SIN_BORDE,      /* el muelle y la torreta van en el espacio, pegados a tierra */
	EE_SK_OBRA_SOBRE_RISCO
};

/* Que hay en un punto del mapa, para saber quien pasa. */
enum {
	EE_SK_SUELO_TIERRA = 0,
	EE_SK_SUELO_AGUA,
	EE_SK_SUELO_ESPACIO,
	EE_SK_SUELO_RISCO /* tierra tan empinada que no se sube ni se construye */
};

enum {
	EE_SK_MURALLA = 1,
	EE_SK_PUERTA
};

/* Huella: rectangulo sobre la rejilla del mapa, que puede estar girado. */
typedef struct {
	float x, y;             /* centro */
	float eje_x, eje_y;     /* direccion unitaria del lado a */
	float medio_a, medio_b; /* semilados, en celdas de la rejilla */
} ee_sk_footprint;

/* Estadisticas efectivas de un objeto. */
typedef struct {
	float hp;
	float golpe;         /* dano de cada golpe, sin multiplicador */
	float attack;        /* dano por segundo */
	float range;         /* celdas de la rejilla */
	float alcance_juego; /* el mismo, en celdas del marco del juego */
	float speed;         /* celdas de la rejilla por segundo */
	float tiempo_vuelo;  /* segundos en el aire de un avion, o 0 */
} ee_sk_stats;

/* Regla provisional de una unidad o edificio. `cost` va por tipo de recurso
 * (indice EE_RESOURCE_*). */
typedef struct {
	uint32_t object_id; /* ID real en dbobjects.dat */
	float cost[7];
	float train_time; /* segundos */
	float hp;
	float attack; /* dano por segundo */
	float range;  /* celdas */
	float speed;  /* celdas por segundo */
	int building;
	const char *label; /* nombre corto para el HUD */
	float build_time;  /* segundos de obra (edificios) */
	uint32_t trains[EE_SK_TRAINS_MAX]; /* unidades que entrena (edificios) */
	int n_trains;
	int aire;        /* 1: unidad aerea; ee_sk_roster no la lista */
	int mar;         /* 1: barco; tampoco */
	int muro;   /* EE_SK_MURALLA, EE_SK_PUERTA o 0 */
	int espacio; /* 1: solo si el arbol la trae (The Art of Conquest) */
	int heroe;     /* EE_SK_ESTRATEGA, EE_SK_GUERRERO o 0 */
	int maravilla; /* EE_SK_MARAVILLA_* o 0 */
	int mejora; /* 1: no se ofrece aparte, sustituye al nivel anterior; 2: solo la
	             * ponen los escenarios */
} ee_sk_rule;

/* Lo que el guion de una mision ha hecho con una entidad. Sin guion, ninguna. */
enum {
	EE_SK_MARCA_CONGELADA = 1, /* ni obedece, ni se mueve, ni recibe dano */
	EE_SK_MARCA_FUERA = 2,     /* esta fuera del mapa: tambien `ausente` */
	EE_SK_MARCA_HOSTIL = 4,    /* animal que ataca, y al que se ataca sin mandarlo */
	EE_SK_MARCA_QUIETA = 8,    /* no hace nada por su cuenta */
	EE_SK_MARCA_DEL_GUION = 16, /* los jugadores automaticos no le dan ordenes */
	EE_SK_MARCA_ADORNO = 32    /* bandera, bengala o marcador: ni se elige ni se ataca */
};

typedef struct {
	uint32_t type_id;
	int team;
	int alive;
	int building;
	float x, y, goal_x, goal_y;
	float hp, max_hp;
	int state;  /* EE_SK_* */
	int target; /* indice de entidad atacada, o -1 */
	int source; /* indice de fuente recolectada, o la de la propia granja; -1 si no hay */
	int selected;
	unsigned grupos; /* un bit por grupo de control en el que esta (interfaz) */
	int moving; /* 1 si se desplazo en el ultimo paso (para la animacion) */
	/* Hacia donde mira la unidad: vector unitario en el plano XY. El frente
	 * del modelo es +Y, asi que el dibujo lo gira para llevar +Y a (dir_x,
	 * dir_y). Un edificio no cambia de direccion; por defecto mira a
	 * (EE_SK_FRENTE, EE_SK_FRENTE), que es estar sin girar en el juego. */
	float dir_x, dir_y;
	/* Obra: sitio en construccion y obrero. */
	int under_construction; /* 1 si es una obra sin terminar */
	float build_left;       /* segundos de obra que faltan */
	float build_total;      /* segundos de obra totales */
	int build_site;         /* indice de la obra que levanta, o -1 */
	/* Murallas y puertas. La pieza y la direccion salen de las vecinas y las
	 * recalcula ee_sk_walls_refresh. */
	int muro;   /* EE_SK_MURALLA, EE_SK_PUERTA o 0 */
	int pieza;  /* EE_MURO_* */
	int puerta; /* posicion 1..5 en su puerta (solo se ven la 1 y la 5), o 0 */
	int grupo;  /* comun a las cinco celdas de una puerta, o 0 */
	float abertura; /* puertas: de 0, cerrada, a 1, abierta */
	int bloqueada;  /* puertas: 1 si su dueno la ha cerrado; ver ee_sk_lock_gate */
	/* Camino: a donde se pidio ir (la celda mas 1, o -2 menos el indice de un edificio;
	 * 0 = ninguno), la celda a la que lleva de verdad o -1 si no se llega, por que clase
	 * de celdas y con que obstaculos se calculo. ruta_vale: 0 si hay que buscar el
	 * siguiente punto, 1 si es (ruta_x, ruta_y) y 2 si se va derecho al destino. Quien se
	 * abre paso deja en ruta_corte la celda que lo ha parado. */
	float ruta_x, ruta_y;
	int ruta_meta, ruta_fin, ruta_clase, ruta_vale, ruta_corte;
	unsigned ruta_version;
	/* Unidades aereas */
	int aire;           /* EE_AIR_* */
	float altura;       /* sobre el suelo; 0 posada */
	float altura_vuelo; /* la suya de crucero */
	float alabeo;       /* inclinacion en los giros, de -1 a 1 (a la derecha) */
	int se_aleja;       /* 1: avion que coge sitio para volver sobre su destino */
	float combustible;  /* segundos de vuelo que le quedan a un avion */
	int base;           /* su aeropuerto, -1 si nunca ha tenido o EE_SK_BASE_PERDIDA */
	int pendiente;      /* objetivo al que vuelve despues de repostar, o -1 */
	int puesto;         /* 0..EE_SK_HANGAR-1 en su base */
	int bombas;         /* las que le quedan a un avion B (ee/aviones-b.h) */
	/* Recolectores: lo que llevan encima, de que recurso, y si van al deposito */
	float carga;
	uint32_t carga_tipo;
	int de_vuelta;
	int dentro; /* ciudadanos que pueblan el edificio, o los que lleva el transporte */
	/* Punto de reunion de un edificio que entrena: 1 si lo tiene, donde, y la fuente que
	 * hay alli para los que recolectan, o -1 */
	int reunion;
	float reunion_x, reunion_y;
	int reunion_fuente;
	int a_bordo; /* el transporte en el que va, mas 1; 0 si no va en ninguno */
	/* Mercante: su puerto y el otro (-1 si no tiene), a cual va, que recurso trae a partir
	 * de la siguiente carga y las celdas de agua que hay entre los dos. */
	int puerto[2], comercio_va;
	uint32_t comercio_trae;
	float largo;
	float reloj; /* segundos que le quedan en el puerto, entre uno y otro que baja, o esperando */
	float cura; /* puntos por segundo que le devuelve ahora quien lo cura, o 0 */
	/* Marcha: EE_SK_MODO_*, los dos extremos de la patrulla (el primero es el destino de
	 * quien avanza atacando) y a cual va. Al perseguir a alguien, desde donde salio y
	 * cuanto le queda sin perseguir a nadie. */
	int modo, ronda_va;
	float ronda[2][2];
	float vuelta_x, vuelta_y; /* donde dio la ultima vuelta */
	float ancla_x, ancla_y, sin_perseguir;
	/* Obra: lo que se pago por ella, para devolverlo si se cancela. */
	float pagado[7];
	/* Puerta en obras: la muralla que habia en esa celda. antes_tipo es 0 si no la
	 * habia, antes_vida la parte de su vida que le quedaba y lo demas, su propia obra. */
	uint32_t antes_tipo;
	float antes_vida, antes_total, antes_left, antes_pagado[7];
	ee_oculto oculto; /* quien descubre a los submarinos y demas ocultos */
	float recarga;    /* segundos hasta su siguiente misil */
	/* Religiosos: el poder que tienen; a quien estan convirtiendo, mas 1, y cuanto llevan, de
	 * 0 a 1; si lo han decidido ellos; y la calamidad que van a lanzar, mas 1, con los segundos
	 * que llevan concentrados. */
	float poder;
	int predica_a;
	float predica_va;
	int propia;
	int calamidad;
	float concentra;
	/* Lo que le han hecho los robots (docs/ROBOTS.md), en segundos que le quedan: con escudo, y
	 * los puntos que aun para; ionizada, que recibe mas dano; fuera del mundo; y camuflada. */
	float escudo, escudo_resto, pulso, ausente, camuflado;
	float quieto; /* segundos sin hacer nada, para el poder del camuflaje */
	float fanatico; /* segundos que le quedan pegando mas (ee_sk_order_fanatic) */
	/* Edificio o barco que arde: lo que le queda y lo que falta para el siguiente golpe, en
	 * segundos; quien lo prendio, mas 1; y si se lo contagio otro, que quema mas. */
	float fuego, fuego_golpe;
	int fuego_de, fuego_ajeno;
	/* Explosivos puestos en el edificio: los segundos que faltan y de quien son, mas 1 */
	float bomba;
	int bomba_de;
	float apagado; /* segundos que le quedan al edificio sin funcionar: ee_sk_disabled */
	int misiles;   /* los que tiene listos una base de misiles */
	int inmediata; /* 1: lo que se le encarga sale ya, con recargo (ee_sk_set_instant) */
	/* Ocultacion del Capitolio: los segundos que le quedan al que la ha lanzado y, en todos, 1 si
	 * estan dentro de alguna de su equipo o de un aliado */
	float tapa;
	int tapado;
	/* Punto de reunion de los aviones de una base, por clase: un bit por EE_SK_AIRE_* que lo
	 * tiene, y donde */
	unsigned aire_reunion;
	float aire_x[EE_SK_AIRE_CLASES], aire_y[EE_SK_AIRE_CLASES];
	/* 1 si el avion, repostado y reparado, sale otra vez a su punto de reunion, si lo hay: el que
	 * ha vuelto por su cuenta y al que se le acaba de poner. Al que se manda volver, no. */
	int vuelve_a_salir;
	/* EE_SK_AGRESIVO... y, en quien defiende, 1 si se ha apartado de su puesto, que es su ancla */
	int actitud, fuera;
	/* La pista es para uno cada vez. En la base, los segundos que le quedan ocupada; en el avion
	 * que vuelve, 1 si ya puede bajar y lo que lleva esperando a que le toque. */
	float pista, espera_pista;
	/* Reglas extra: las armas que lleva, EE_SK_ARMA_*; los segundos que falta para acabar de
	 * montar cada una; y a quien dispara ahora, mas 1 */
	int arma[EE_SK_HUECOS];
	float arma_falta[EE_SK_HUECOS];
	int arma_blanco[EE_SK_HUECOS];
	int escolta;       /* con EE_SK_MODO_ESCOLTA, a quien, mas 1 */
	int marcha_puesto; /* y su numero entre los que escoltan o exploran con el */
	/* Con guion (ee/skirmish-guion.h): EE_SK_MARCA_*, y su ficha, mas 1 */
	unsigned marcas;
	int ficha;
	float sin_salto; /* segundos que no se le puede mandar a otra epoca (docs/ROBOTS.md) */
} ee_sk_entity;

/* Alguien que ha cambiado de dueno. */
#define EE_SK_CONVERTIDOS 16
typedef struct {
	uint32_t tipo;
	int de, a; /* equipos */
	float x, y;
} ee_sk_convertido;

/* Tramo de una muralla que se esta trazando. */
typedef struct {
	float x, y;
	int estado; /* EE_SK_OBRA_* */
} ee_sk_wall_cell;

typedef struct {
	uint32_t object_id;
	uint32_t resource_type;
	float x, y;
	float initial, remaining;
	int dueno; /* el equipo de la granja, el unico que saca algo de ella; -1 en las del mapa */
} ee_sk_source;

/* Donde y cuando ha caido un misil o se ha inmolado una Furia, que se conoce por su radio. */
#define EE_SK_ESTALLIDOS 8
#define EE_SK_FURIA_RADIO (3.0f * EE_SK_CELDA_JUEGO) /* propio; a los edificios tambien les llega */
typedef struct {
	float x, y, radio, cuando;
	int equipo; /* de quien era */
} ee_sk_estallido;

/* Encargos de un edificio que entrena (o de un portaaviones). Solo tienen cola los que estan
 * entrenando algo: no hay ninguna vacia ni dos del mismo edificio. */
typedef struct {
	int edificio; /* su entidad */
	int equipo;   /* de quien es, para devolverle lo pagado si lo pierde */
	int n;
	float falta;  /* segundos hasta que salga el primero */
	uint32_t tipo[EE_SK_QUEUE];
	float pagado[EE_SK_QUEUE][7]; /* lo que costo cada uno */
} ee_sk_cola;

/* Lo que recuerda cada jugador automatico de una decision a la siguiente. */
typedef struct {
	int automatico;       /* 1: lo lleva la maquina */
	int caracter;         /* EE_CARACTER_*, ya elegido: nunca al azar */
	float timer;          /* desde la ultima vez que penso, en segundos */
	int oleada;           /* cuantas han salido */
	int atacando;
	float ataque_hora;    /* cuando salio la ultima, en segundos de partida */
	unsigned ataque_epoca; /* la epoca de su ultimo ataque, desde 1; 0 si ninguno */
	float reserva[7];     /* lo que junta para la obra o la epoca que viene */
	/* Donde quiere su siguiente puerto (x negativa: no hay sitio), cual es y cuando vuelve a
	 * buscarlo; y lo mismo con la playa de sus desembarcos, y a que mar da. */
	int puerto_para, playa_mar;
	float puerto_x, puerto_y, puerto_hora;
	float playa_x, playa_y, playa_hora;
	int explorador;       /* con niebla, a quien ha mandado a explorar, o -1 */
	float explorador_hora; /* y cuando puede mandar a otro */
	float ayuda_hora;     /* cuando mira otra vez si manda algo a un aliado */
	float propone_hora;   /* y cuando puede proponer otra alianza; 0, aun no ha mirado */
} ee_sk_ia;

typedef struct {
	/* Jugadores: del 0, el de la pantalla, al n_jugadores - 1. `team` es siempre un jugador;
	 * de que lado esta cada uno lo dicen las alianzas. */
	int n_jugadores;
	unsigned giro; /* de las salidas, solo al empezar; ver ee/salidas.h */
	ee_alianzas alianzas;
	ee_sk_ia ia[EE_SK_TEAMS];
	ee_sk_entity *entities;
	size_t n_entities;
	ee_sk_source *sources;
	size_t n_sources;
	float stock[EE_SK_TEAMS][7];
	unsigned epoch[EE_SK_TEAMS];
	/* Avance de epoca en marcha, cuantos ha hecho ya el equipo, los edificios que cuentan
	 * para el siguiente (los terminados desde que llego a su epoca) y la parte del coste
	 * que se paga en los dos primeros: ee/reglas-epoca.h. */
	ee_avance avance[EE_SK_TEAMS];
	int avances[EE_SK_TEAMS];
	int edificios_nuevos[EE_SK_TEAMS];
	ee_variante variante;
	/* Lo que se esta entrenando, por orden del indice del edificio; caben max_colas. */
	ee_sk_cola *colas;
	size_t n_colas, max_colas;
	/* Su capitolio o, si lo ha perdido, el centro de ciudad, el puerto o el astillero que
	 * hace de el; -1 si nada. */
	int capital[EE_SK_TEAMS];
	/* 1 si el equipo ha llegado a tener capital. Un equipo que el escenario
	 * deja sin capital (el jugador 1 de algunos mapas de tutorial) solo pierde
	 * cuando se queda sin unidades; el que la tuvo pierde cuando no le queda ninguna. */
	int tuvo_capital[EE_SK_TEAMS];
	/* 1 si ha tenido unidades o donde entrenarlas: sin ellas pierde. El que en el
	 * escenario solo tiene edificios pierde cuando no le queda ninguno. */
	int tuvo_unidades[EE_SK_TEAMS];
	float width, height;
	/* Altura del terreno en (x, y), negativa bajo el agua, o NULL si no se sabe:
	 * entonces no se miran ni el agua ni las cuestas al construir. */
	float (*relieve)(const void *datos, float x, float y);
	const void *relieve_datos;
	/* EE_SK_SUELO_* en (x, y), o NULL si todo es tierra; con ee_sk_set_ground. */
	int (*suelo)(const void *datos, float x, float y);
	const void *suelo_datos;
	const ee_economy_db *economy;
	const ee_techtree_db *techtree; /* arbol tecnologico real, o NULL */
	ee_granjas granjas; /* que fuentes son de granjas; van detras de las del mapa */
	unsigned source_mask; /* un bit por tipo de recurso con fuente en el mapa */
	/* Investigacion: cola por equipo y un byte por ID de tecnologia (por
	 * equipo) que el equipo ya ha investigado. */
	uint32_t research_queue[EE_SK_TEAMS][EE_SK_RESEARCH_QUEUE];
	int research_len[EE_SK_TEAMS];
	float research_left[EE_SK_TEAMS];
	unsigned char *researched; /* EE_SK_TEAMS * researched_n bytes, o NULL */
	size_t researched_n;
	struct ee_sk_tablas *tablas; /* reglas y mejoras sacadas del arbol, o NULL */
	uint32_t *research_offers; /* tecnologias que el motor sabe aplicar */
	size_t n_research_offers;
	float rate_scale;
	int unit_limit; /* unidades en todo el mapa, a partes iguales entre los que juegan */
	unsigned epoca_tope; /* cuantas epocas hay en esta partida: nadie avanza mas; 0, todas */
	int result; /* 0 en curso, 1 gana el jugador 0, solo o con sus aliados, -1 pierde */
	unsigned long ticks;
	float time;
	float cura_dt; /* desde la ultima ronda de curas */
	/* Golpes que ha recibido cada equipo, y sobre que y donde fue el ultimo */
	unsigned golpes[EE_SK_TEAMS];
	uint32_t golpe_en[EE_SK_TEAMS];
	float golpe_x[EE_SK_TEAMS], golpe_y[EE_SK_TEAMS];
	/* Rutas que han perdido un puerto, y que paso con la ultima: EE_SK_RUTA_* */
	unsigned rutas_cortadas[EE_SK_TEAMS];
	int ruta_corte[EE_SK_TEAMS];
	int ia_parada; /* 1: ningun rival toma decisiones (comprobaciones) */
	int muros_cambio;     /* 1 si hay que recalcular las murallas */
	int estorbos_cambio;  /* 1 si hay edificios nuevos o caidos */
	int busquedas;        /* las de camino que quedan en este paso */
	struct ee_paths *caminos; /* por donde se pasa; NULL si aun no se ha mirado */
	unsigned caminos_version;
	struct ee_sk_indice *indice; /* quien hay cerca, durante ee_sk_update */
	struct ee_sk_fuentes *fuentes; /* los recursos por zonas (src/fuentes.c) */
	ee_sigilo_db sigilo;         /* quien se oculta y que misil lanza cada uno */
	struct ee_sk_niebla *niebla; /* lo que ve cada equipo, o NULL si se ve todo */
	ee_misiles misiles;          /* los que estan en el aire */
	ee_sk_estallido estallidos[EE_SK_ESTALLIDOS]; /* los ultimos, en rueda */
	unsigned n_estallidos;       /* cuantos ha habido */
	ee_mejoras mejoras;          /* los puntos gastados en cada familia de unidades */
	struct ee_sk_religion *religion; /* calamidades y zonas; NULL sin ee_sk_set_religion */
	struct ee_sk_civs *civs;     /* la civilizacion de cada uno; NULL sin ee_sk_set_civs */
	/* Para el resumen del final: unidades que ha tenido y las que le han destruido, edificios
	 * que ha acabado y los que le han echado abajo (sin las murallas), tecnologias y
	 * recursos llevados al deposito. */
	uint32_t creadas[EE_SK_TEAMS], perdidas[EE_SK_TEAMS];
	uint32_t construidos[EE_SK_TEAMS], derribados[EE_SK_TEAMS];
	uint32_t investigadas[EE_SK_TEAMS];
	float recogido[EE_SK_TEAMS];
	/* Unidades en pie cada `historia_cada` segundos. Al llenarse se queda una de cada dos. */
	uint32_t historia[EE_SK_TEAMS][EE_SK_HISTORIA];
	int historia_n;
	float historia_cada;
	/* Maravillas: cuantas hay que tener para ganar, o 0 si no se gana asi; un bit por poder de
	 * las que tiene cada uno en pie, 1 << EE_SK_MARAVILLA_*; los segundos que le faltan a su
	 * bando para ganar, o 0, y quienes eran ese bando; y quien ha ganado asi, mas 1. */
	int maravillas_meta;
	unsigned maravillas[EE_SK_TEAMS];
	float maravillas_falta[EE_SK_TEAMS];
	unsigned maravillas_bando[EE_SK_TEAMS];
	int maravillas_gana;
	unsigned reglas_extra; /* un bit por EE_SK_REGLA_*; 0, las del juego */
	int maravillas_minutos; /* cuanto dura la cuenta; 0, EE_SK_MARAVILLAS_MINUTOS */
	struct ee_sk_guion *guion; /* el de una mision de campana, o NULL: ee/skirmish-guion.h */
} ee_sk_match;

/* ---- Reglas extra: no son del juego original y van apagadas (src/skirmish-armas.c) ---- */

enum { EE_SK_REGLA_ARMAS = 1 }; /* los portaaviones del mar llevan armas */
#define EE_SK_REGLAS_EXTRA 1u   /* todas */

enum {
	EE_SK_ARMA_NADA = 0,
	EE_SK_ARMA_CANON,     /* tierra, edificios y barcos */
	EE_SK_ARMA_ANTIAEREO, /* lo que vuela */
	EE_SK_ARMA_TORPEDOS,  /* barcos y submarinos descubiertos */
	EE_SK_ARMAS
};

typedef struct {
	uint32_t objeto; /* el barco de los datos como el que dispara */
	float coste[7], tiempo;
	float ataque;    /* dano por segundo, antes de la armadura */
	float alcance;   /* celdas de la rejilla */
	float cadencia;  /* segundos entre disparos: solo es dibujo y sonido */
} ee_sk_arma;

enum { EE_SK_ARMA_OK = 0, EE_SK_ARMA_NO = -1, EE_SK_ARMA_OCUPADO = -2, EE_SK_ARMA_RECURSOS = -3 };

/* Lo que es cada arma, o NULL. */
const ee_sk_arma *ee_sk_weapon(int arma);
/* 1 si ese barco puede llevar armas en esta partida. */
int ee_sk_can_arm(const ee_sk_match *m, int indice);
/* Si se puede montar `arma` en ese hueco, o quitar la que tenga con EE_SK_ARMA_NADA. */
int ee_sk_weapon_state(const ee_sk_match *m, int team, int indice, int hueco, int arma);
/* La monta, cobrandola, o la quita: a medio montar devuelve lo pagado. EE_SK_ARMA_OK... */
int ee_sk_order_weapon(ee_sk_match *m, int team, int indice, int hueco, int arma);

/* Estadisticas de un objeto: las de los datos del juego o, si faltan, las
 * provisionales de su regla. `building` solo cuenta si tampoco hay regla. */
void ee_sk_stats_of(const ee_sk_match *m, uint32_t type_id, int building, ee_sk_stats *out);
/* Unidades por segundo que ese tipo saca de esa fuente, con lo que ha investigado su equipo. */
float ee_sk_gather_rate(const ee_sk_match *m, int team, uint32_t type_id, uint32_t source_id);
/* Las estadisticas con lo que ha investigado y mejorado el equipo. */
void ee_sk_stats_team(const ee_sk_match *m, int team, uint32_t type_id, int building,
		ee_sk_stats *out);
/* Lo que alcanza el estallido de un arma, en celdas del marco del juego: el golpe entero hasta
 * `entero` y, de ahi a `borde`, cada vez menos. Los dos radios son iguales si no es un arma de
 * bombardeo. */
typedef struct {
	float entero, borde;
} ee_sk_zona;
/* El radio sale de los datos, y las armas de bombardeo llegan hasta estas veces mas. */
#define EE_SK_ZONA_BORDE 1.5f
/* Las de bombardeo: las que estallan con al menos este radio y tiran desde al menos esta
 * distancia, menos los helicopteros, los robots y las atomicas. */
#define EE_SK_ZONA_RADIO 0.5f
#define EE_SK_ZONA_ALCANCE 4.0f
#define EE_SK_ZONA_SILO 50.0f /* de mas lejos solo tiran las bases de misiles, que son atomicas */
/* 1 si da en zona. Con lo que suma la civilizacion del equipo. */
int ee_sk_area(const ee_sk_match *m, int team, uint32_t type_id, ee_sk_zona *out);
/* 1 si el objeto cura a los suyos: cuantos puntos por segundo, hasta que distancia (de
 * su borde si es un edificio, en celdas del marco del juego), a que conjunto de
 * dbunitset.dat y si atiende a uno solo cada vez. */
typedef struct {
	float ritmo, radio;
	uint32_t conjunto;
	int de_uno_en_uno;
} ee_sk_heal;
int ee_sk_heals(const ee_sk_match *m, int team, uint32_t type_id, ee_sk_heal *out);
/* Hasta donde cura, desde su centro y en celdas de la rejilla, o 0 si no cura. */
float ee_sk_heal_radius(const ee_sk_match *m, int team, uint32_t type_id, int building);
/* 1 si un EE_EFFECT_ATTRIBUTE cambia ese objeto. */
int ee_sk_effect_on(const ee_sk_match *m, const ee_tech_effect *e, uint32_t object_id);
/* Regla del objeto, o NULL si la partida no lo usa. Con arbol tecnologico hay una por
 * cada unidad de tierra que ofrecen los cuarteles; sin el (o con `m` NULL), solo las
 * provisionales. El puntero vale mientras no se cambie el arbol. */
const ee_sk_rule *ee_sk_rule_of(const ee_sk_match *m, uint32_t object_id);
/* Escribe en `ids` los IDs de las unidades de tierra entrenables en alguna epoca, por
 * edificio y epoca, y devuelve cuantos hay. */
size_t ee_sk_roster(const ee_sk_match *m, uint32_t *ids, size_t max);
/* Lo mismo, con las unidades aereas. */
size_t ee_sk_roster_air(const ee_sk_match *m, uint32_t *ids, size_t max);
/* Lo mismo, con los barcos. */
size_t ee_sk_roster_sea(const ee_sk_match *m, uint32_t *ids, size_t max);
/* Lo mismo, con los edificios que se pueden levantar. */
size_t ee_sk_roster_buildings(const ee_sk_match *m, uint32_t *ids, size_t max);
/* 1 si es un ciudadano (de cualquier clase): los unicos que levantan edificios. */
int ee_sk_is_builder(const ee_sk_match *m, const ee_sk_entity *e);
/* 1 si es un barco, de guerra o no. */
int ee_sk_is_ship(const ee_sk_match *m, const ee_sk_entity *e);
/* 1 si es una nave espacial: va por el vacio como un barco por el agua. */
int ee_sk_is_spaceship(const ee_sk_match *m, const ee_sk_entity *e);
/* 1 si es un barco o una nave espacial. */
int ee_sk_is_vessel(const ee_sk_match *m, const ee_sk_entity *e);
/* 1 si va dentro de un transporte: ni se ve, ni se elige, ni se le puede atacar. */
int ee_sk_aboard(const ee_sk_entity *e);
/* Plazas para unidades de tierra de ese transporte (barco, nave o helicoptero) o de ese edificio
 * que guarda unidades, o 0 si no lleva a nadie. Cada una ocupa lo mismo que en la poblacion; las
 * plazas ocupadas, en `dentro`. */
int ee_sk_transport_slots(const ee_sk_match *m, const ee_sk_entity *e);
/* Manda a los seleccionados a subir al transporte propio, que sale a buscarlos si no esta en
 * la orilla. Devuelve cuantos van: los que no caben no se mueven. */
int ee_sk_order_board(ee_sk_match *m, int team, const int *sel, size_t n, int transporte);
/* Los transportes seleccionados con alguien dentro van a la orilla mas cercana a (x, y) y los
 * dejan alli; ellos siguen hasta (x, y). Con `aqui`, donde esten. Devuelve cuantos van. */
int ee_sk_order_unload(ee_sk_match *m, int team, const int *sel, size_t n, int aqui, float x,
		float y);
/* 1 si es una granja, robotica o no. */
int ee_sk_is_farm(uint32_t type_id);
/* Comida por segundo que da sola una granja robotica del equipo: lo que sacaria un ciudadano de una
 * granja (suposicion: los datos no lo dicen). */
float ee_sk_robot_farm_rate(const ee_sk_match *m, int team);
/* 1 si es una fortaleza o un teletransportador: guarda unidades, que suben y salen con las mismas
 * ordenes que en un transporte. Las de una fortaleza no cuentan para la poblacion, y solo salen
 * las que quepan en ella. */
int ee_sk_is_shelter(const ee_sk_entity *e);
/* Poder que gasta el teletransportador en cada envio y lo que recupera por segundo: son los de
 * sus datos (+904 y +908); que gaste todo de una vez es una suposicion. */
#define EE_SK_TELE_PODER 100.0f
#define EE_SK_TELE_RECARGA 2.0f
enum {
	EE_SK_TELE_OK = 0,
	EE_SK_TELE_NO,        /* no es suyo, no es un teletransportador o no funciona */
	EE_SK_TELE_VACIO,
	EE_SK_TELE_SIN_PODER,
	EE_SK_TELE_SUELO      /* sin explorar, o no es tierra */
};
/* EE_SK_TELE_*: si ese edificio puede mandar a (x, y) a los que tiene dentro. */
int ee_sk_teleport_state(const ee_sk_match *m, int team, int indice, float x, float y);
/* 1 si en el mapa hay espacio: donde no lo hay no se ofrecen ni el muelle ni la torreta. */
int ee_sk_has_space(const ee_sk_match *m);
/* 1 si ese edificio va en el espacio, pegado a tierra. */
int ee_sk_goes_in_space(uint32_t type_id);
/* 1 si en (x, y) hay tierra que se pueda pisar. */
int ee_sk_is_land(const ee_sk_match *m, float x, float y);

/* Comercio (ee/comercio.h). Por que no se puede hacer una ruta, o que ha sido de ella al caer
 * uno de sus puertos. */
enum {
	EE_SK_RUTA_OK = 0,
	EE_SK_RUTA_SIN_PUERTO,  /* no hay otro puerto con el que hacerla */
	EE_SK_RUTA_NO_DEJA,     /* con ese puerto no se puede comerciar */
	EE_SK_RUTA_SIN_AGUA,    /* no se llega por agua */
	EE_SK_RUTA_CERCA        /* hay menos de EE_COMERCIO_MINIMO celdas */
};
int ee_sk_is_merchant(const ee_sk_entity *e);
/* El unico sitio que decide si el equipo puede comerciar con un puerto de `dueno`: con los
 * suyos y con los de sus aliados que sigan en juego. */
int ee_sk_trade_allowed(const ee_sk_match *m, int team, int dueno);
/* El unico que decide que parte de la ganancia se lleva el dueno del barco, que es lo que
 * devuelve, y cual se queda ademas el del puerto lejano, en `para_el_puerto`: 1 y 0 entre los
 * propios, y lo que diga ee/alianzas.h en el de un aliado. */
float ee_sk_trade_multiplier(const ee_sk_match *m, int team, int dueno, float *para_el_puerto);
/* Manda a los mercantes seleccionados a hacer la ruta entre su puerto y `puerto`. Si `puerto`
 * es el suyo, entre el y el que tenian o el mas cercano que valga. Devuelve cuantos van y, si
 * ninguno, el motivo en `motivo` (puede ser NULL). */
int ee_sk_order_trade(ee_sk_match *m, int team, const int *sel, size_t n, int puerto, int *motivo);
/* Que recurso traen desde su siguiente carga. Devuelve a cuantos les cambia. */
int ee_sk_order_trade_resource(ee_sk_match *m, int team, const int *sel, size_t n,
		uint32_t recurso);
/* Lo que da ahora la ruta del mercante, con los barcos que hay en ella. 0 si no tiene. */
typedef struct {
	float celdas;     /* de agua entre los dos puertos */
	float viaje;      /* de su recurso, en cada viaje completo */
	float por_minuto;
	int barcos;       /* del equipo, en la misma ruta */
} ee_sk_ruta;
int ee_sk_trade_route(const ee_sk_match *m, const ee_sk_entity *e, ee_sk_ruta *out);
/* De que barco lleva el modelo el mercante del equipo: cambia al investigar el transporte
 * imperial, nunca por avanzar de epoca. */
uint32_t ee_sk_merchant_look(const ee_sk_match *m, int team);

/* 1 si ese edificio entrena esa unidad. */
int ee_sk_trains(const ee_sk_match *m, uint32_t building_id, uint32_t unit_id);

/* 1 si es un portaaviones de los del mar, con su hangar. */
int ee_sk_is_carrier(const ee_sk_entity *e);
/* La parte de cada golpe que para el blindaje de un portaaviones del equipo, de 0 a
 * EE_BLINDAJE_TOPE; 0 en lo demas. */
float ee_sk_plating(const ee_sk_match *m, int team, uint32_t type_id);
/* 1 si es una unidad que fabrica otras: un portaaviones, tambien el espacial, que no tiene
 * hangar porque sus cazas se quedan en el aire. */
int ee_sk_is_factory_ship(const ee_sk_entity *e);
/* 1 si puede entrenar e investigar lo suyo: un edificio terminado o un portaaviones. */
int ee_sk_produces(const ee_sk_entity *e);
/* 1 si ese avion es de los que solo usan portaaviones; los demas, solo aeropuertos. */
int ee_sk_is_naval_plane(const ee_sk_match *m, uint32_t type_id);
/* Aviones posados en el aeropuerto o portaaviones `base` y, en `vuelan` (o NULL), los
 * suyos que estan en el aire. */
int ee_sk_planes_aboard(const ee_sk_match *m, int base, int *vuelan);
/* 1 si es un avion posado en un portaaviones. */
int ee_sk_on_deck(const ee_sk_match *m, const ee_sk_entity *e);
/* 1 si va dentro de un transporte o es un avion guardado en su base, aeropuerto o
 * portaaviones: ni se dibuja ni se elige con el raton. */
int ee_sk_hidden(const ee_sk_match *m, const ee_sk_entity *e);
/* 1 si el equipo tiene un edificio terminado que entrene esa unidad. */
int ee_sk_can_train(const ee_sk_match *m, int team, uint32_t type_id);
/* Edificio terminado del equipo de `e` mas cercano a (x, y) donde puede dejar ese
 * recurso, o -1: asentamiento, centro de ciudad o capitolio; los barcos, en un
 * muelle, y lo de las granjas, tambien en un granero. */
int ee_sk_deposit_near(const ee_sk_match *m, const ee_sk_entity *e, uint32_t resource_type,
		float x, float y);
/* Cuantos recolectan de la fuente, de ida o de vuelta. */
/* Recolectores de `team` que caben en ella: ee_fuente_plazas, o mas si su civilizacion tiene
 * mineria avanzada y la fuente es de piedra, oro, hierro o forraje. */
int ee_sk_source_slots(const ee_sk_match *m, int team, int source);
int ee_sk_source_workers(const ee_sk_match *m, int source);
/* Poblacion viva del equipo (la caballeria y las maquinas cuentan 2) y su tope: el
 * limite de unidades del mapa entre los equipos. Las casas no lo suben. */
int ee_sk_population(const ee_sk_match *m, int team);
int ee_sk_pop_cap(const ee_sk_match *m, int team);
/* Lo que cuenta para la poblacion lo que hay encargado en todas las colas del equipo. */
int ee_sk_queue_population(const ee_sk_match *m, int team);
/* Moral que da un centro de ciudad o un capitolio terminado: sus casas terminadas
 * que caben enteras en su area, hasta su maximo. 0 en lo demas. */
int ee_sk_town_morale(const ee_sk_match *m, int index);
/* Radio de esa area en celdas de la rejilla, o 0. */
float ee_sk_morale_radius(const ee_sk_match *m, uint32_t type_id);
/* Lo que da un heroe guerrero o la estacion a los suyos de alrededor, y hasta donde en celdas de
 * la rejilla (negativo: a todo el mapa); 0 si no da. */
int ee_sk_aura(const ee_sk_match *m, uint32_t type_id, float *radio);
/* EE_SK_ESTRATEGA, EE_SK_GUERRERO o 0. */
int ee_sk_hero_kind(const ee_sk_match *m, uint32_t type_id);
/* Los de esa clase que tiene el equipo, con los encargados. */
int ee_sk_heroes(const ee_sk_match *m, int team, int clase);
/* EE_SK_MARAVILLA_* o 0. */
int ee_sk_wonder_kind(const ee_sk_match *m, uint32_t type_id);
/* 1 si el equipo tiene en pie y terminada la de ese poder. */
int ee_sk_wonder(const ee_sk_match *m, int team, int poder);
/* Las terminadas del equipo y, con `bando`, tambien las de sus aliados. */
int ee_sk_wonder_count(const ee_sk_match *m, int team, int bando);
int ee_sk_wonder_minutes(const ee_sk_match *m); /* lo que dura la cuenta atras */
/* Moral de una unidad: la mayor de las areas propias en las que esta, sin sumar. */
int ee_sk_morale(const ee_sk_match *m, int index);
/* 1 si el objeto existe en los datos cargados, esta habilitado en la epoca
 * del equipo (dato real de dbtechtree.dat) y, si la fila pide una tecnologia
 * prerrequisito, el equipo ya la ha investigado. */
int ee_sk_available(const ee_sk_match *m, int team, uint32_t object_id);
/* 1 si tiene sentido ensenarselo al equipo: esta disponible o solo le falta una mejora
 * que ya se puede investigar. Lo superado y lo de otras epocas, no. */
int ee_sk_offers(const ee_sk_match *m, int team, uint32_t object_id);
/* En que han convertido al objeto las mejoras del equipo; si ninguna, el mismo. */
uint32_t ee_sk_current(const ee_sk_match *m, int team, uint32_t object_id);
/* Arbol tecnologico real que usa la partida, o NULL para quedarse con los
 * costes, tiempos y edificios provisionales de la tabla de reglas. */
void ee_sk_set_techtree(ee_sk_match *m, const ee_techtree_db *db);
/* Un bit por epoca en la que quien empiece en ella puede construir algun cuartel y
 * entrenar en el alguna unidad de tierra que ataque. */
unsigned ee_sk_epochs_with_troops(const ee_economy_db *economy, const ee_techtree_db *tree);
/* Coste efectivo de un objeto (el real del arbol si esta cargado; indices
 * EE_RESOURCE_*) y su tiempo de entrenamiento u obra en segundos. -1 si el
 * objeto no esta en la tabla de reglas. */
int ee_sk_object_cost(const ee_sk_match *m, uint32_t object_id, float *cost);
/* Lo que le cuesta al equipo entrenar uno ahora: mas si su familia pasa de EE_MEJORAS_BASE
 * puntos. */
int ee_sk_team_cost(const ee_sk_match *m, int team, uint32_t object_id, float *cost);
float ee_sk_object_time(const ee_sk_match *m, uint32_t object_id);
/* Lo que tarda ese equipo, con su civilizacion. */
float ee_sk_team_time(const ee_sk_match *m, int team, uint32_t object_id);

/* Mejoras de unidades por puntos (ee/mejoras.h). Los puntos son de la familia: el objeto del
 * que sale, por investigacion, `type_id`; o el mismo. 0 si no es una unidad que se mejore. */
uint32_t ee_sk_family(const ee_sk_match *m, uint32_t type_id);
/* Las de la familia de `type_id`, o NULL si aun no tiene ninguna. */
const ee_mejora *ee_sk_upgrades(const ee_sk_match *m, int team, uint32_t type_id);
enum {
	EE_SK_MEJORA_OK = 0,
	EE_SK_MEJORA_NO_HAY,      /* esa unidad no mejora en eso */
	EE_SK_MEJORA_TOPE,        /* la estadistica ya tiene todos sus puntos */
	EE_SK_MEJORA_SIN_PUNTOS,  /* o la familia */
	EE_SK_MEJORA_EN_MARCHA,   /* se esta mejorando otra cosa de la familia */
	EE_SK_MEJORA_RECURSOS
};
/* Si `team` puede mejorar ya esa estadistica (EE_MEJORA_*), y por que no. */
int ee_sk_upgrade_state(const ee_sk_match *m, int team, uint32_t type_id, int stat);
/* Lo que cuesta, a partir del coste de esa unidad sin encarecer. -1 si no se mejora. */
int ee_sk_upgrade_cost(const ee_sk_match *m, int team, uint32_t type_id, int stat, float *cost);
/* La paga y la empieza. Devuelve EE_SK_MEJORA_*. */
int ee_sk_upgrade(ee_sk_match *m, int team, uint32_t type_id, int stat);
/* Deja la que esta en marcha y devuelve todo lo pagado; -1 si no hay ninguna. */
int ee_sk_cancel_upgrade(ee_sk_match *m, int team, uint32_t type_id, float devuelto[7]);
/* Esa estadistica en la unidad de los datos: `base`, lo que tiene sin puntos, con lo
 * investigado; `mas`, lo que suman los puntos; `otro`, lo que sumaria el siguiente. */
void ee_sk_stat(const ee_sk_match *m, int team, uint32_t type_id, int stat, float *base,
		float *mas, float *otro);
/* Coste de avanzar a la epoca siguiente en `cost`, con la rebaja de los dos primeros
 * avances: 0 si la hay, -1 si no hay epoca siguiente. */
int ee_sk_epoch_costs(const ee_sk_match *m, int team, float *cost);
/* EE_EPOCA_OK si se puede empezar a avanzar o el motivo por el que no. Al equipo que no
 * tiene centro de ciudad ni ciudadanos para hacer uno, como pasa en algun escenario, solo se
 * le piden los recursos: es una regla propia, para que no se quede sin poder avanzar. */
int ee_sk_epoch_state(const ee_sk_match *m, int team);
/* Los edificios que pide la epoca siguiente, o 0. Los que lleva, en edificios_nuevos. */
int ee_sk_epoch_buildings(const ee_sk_match *m, int team);
/* Lo que tarda en segundos, o 0 si no hay epoca siguiente. */
float ee_sk_epoch_time(const ee_sk_match *m, int team);
/* Coste en comida de avanzar a la epoca siguiente (y el de oro en `gold`), o
 * -1 si no se puede. */
float ee_sk_epoch_cost(const ee_sk_match *m, int team, float *gold);

/* Investigacion (solo con arbol tecnologico cargado). El estado dice por que
 * una tecnologia no se puede encolar: EE_SK_TECH_OK si se puede. */
int ee_sk_research_state(const ee_sk_match *m, int team, uint32_t tech_id);
/* Encola la tecnologia en el equipo, cobra su coste y devuelve 0; -1 si no se
 * pudo (mirar el estado para saber por que). */
int ee_sk_queue_research(ee_sk_match *m, int team, uint32_t tech_id);
/* 1 si el equipo ya la ha investigado. */
int ee_sk_research_done(const ee_sk_match *m, int team, uint32_t tech_id);
/* Cola de investigacion del equipo: escribe hasta `max` IDs y devuelve cuantos
 * hay en la cola; `ee_sk_research_left()` da los segundos que faltan para la
 * primera. */
size_t ee_sk_research_queue(const ee_sk_match *m, int team, uint32_t *ids, size_t max);
float ee_sk_research_left(const ee_sk_match *m, int team);
/* Coste (indices EE_RESOURCE_*) y tiempo en segundos de una tecnologia; -1 si
 * no esta en el arbol. */
int ee_sk_research_cost(const ee_sk_match *m, uint32_t tech_id, float *cost);
float ee_sk_research_time(const ee_sk_match *m, uint32_t tech_id);
/* Tecnologias que el motor sabe aplicar (las que desbloquean un objeto de la
 * tabla de reglas, directamente o como requisito de otra): escribe hasta `max`
 * IDs en orden de arbol y devuelve cuantas hay. */
/* 0 si a ese equipo no se le ofrece: pide un poder de civilizacion que no tiene, o el suyo la ha
 * cambiado por otra. */
int ee_sk_research_open(const ee_sk_match *m, int team, uint32_t tech_id);
size_t ee_sk_research_offers(const ee_sk_match *m, uint32_t *ids, size_t max);

void ee_sk_init(ee_sk_match *m, const ee_economy_db *db, float width, float height,
		float rate_scale);
void ee_sk_free(ee_sk_match *m);
int ee_sk_add_source(ee_sk_match *m, uint32_t object_id, uint32_t resource_type,
		float x, float y, float amount);
/* Que hay en cada punto del mapa: el agua y el espacio cortan el paso a las unidades de
 * tierra, y los barcos y las naves no salen de ellos. Se mira una vez por celda. */
void ee_sk_set_ground(ee_sk_match *m, int (*suelo)(const void *datos, float x, float y),
		const void *datos);
int ee_sk_spawn(ee_sk_match *m, uint32_t type_id, int team, float x, float y);
/* Crea una entidad de un objeto del escenario, que puede no estar en la tabla
 * de reglas: `building` dice si el objeto es estatico (edificio, recurso o
 * decoracion, campo +428 de dbobjects.dat a 0) y las estadisticas que no
 * vienen de una regla son provisionales. Devuelve el indice de la entidad, o
 * -1 si no se pudo. */
int ee_sk_spawn_object(ee_sk_match *m, uint32_t type_id, int team, float x, float y,
		int building);
/* Cuantos juegan, de 2 a EE_SK_TEAMS, y de que lado esta cada uno: los que tengan el mismo
 * `bando` (> 0) empiezan aliados y con 0, o con `bando` NULL, cada uno va por libre. Las
 * alianzas quedan fijas. El 0 es el de la pantalla y los demas, automaticos con el caracter
 * estandar: `m->ia` se puede cambiar despues. `giro` mueve las salidas (ee/salidas.h). Va
 * detras de ee_sk_init y antes de poner nada; sin llamarla son dos enemigos.
 * 0 si va bien, -1 si `n` no vale. */
int ee_sk_set_players(ee_sk_match *m, int n, const int *bando, unsigned giro);
/* 1 si `a` puede atacar a `b`. Uno mismo, un aliado o un neutral no son enemigos. */
int ee_sk_enemigos(const ee_sk_match *m, int a, int b);
int ee_sk_aliados(const ee_sk_match *m, int a, int b);
/* 1 si el jugador ha perdido y la partida sigue: lo suyo se queda quieto. */
int ee_sk_eliminado(const ee_sk_match *m, int team);
/* Hay que llamarla despues de cambiar `m->alianzas` a mano: vista y puertas. */
void ee_sk_relaciones(ee_sk_match *m);
/* Diplomacia: con `libre` las alianzas se pueden cambiar durante la partida. Va detras de
 * ee_sk_set_players; entre dos jugadores no hace nada. */
void ee_sk_set_diplomacy(ee_sk_match *m, int libre);
/* Las cuatro devuelven EE_ALI_*. Un jugador automatico contesta en el acto: `respuesta`, si
 * no es NULL, recibe EE_RESP_*, o -1 si el otro es una persona y aun no ha contestado. */
int ee_sk_propose(ee_sk_match *m, int de, int para, int relacion, int *respuesta);
int ee_sk_answer(ee_sk_match *m, int quien, int de, int acepta);
int ee_sk_break(ee_sk_match *m, int quien, int con);
/* Tanto por ciento que paga de mas el equipo por lo que manda: 50, o 25 con la Ley comercial. */
int ee_sk_commission(const ee_sk_match *m, int team);
/* `recurso`, de EE_RESOURCE_FOOD a EE_RESOURCE_IRON. A cualquiera, aliado o no. */
int ee_sk_send(ee_sk_match *m, int de, int para, int recurso, int cantidad);
/* Donde empieza el jugador, antes de buscarle sitio libre. */
void ee_sk_salida(const ee_sk_match *m, int team, float *x, float *y);
/* Reservas iniciales provisionales, temporizadores a cero y, de tecnologias, solo las
 * mejoras que sustituyen unidades y murallas hasta la epoca en la que esta cada
 * equipo. */
void ee_sk_reset(ee_sk_match *m);
/* Capital y ciudadanos iniciales de un equipo. */
void ee_sk_start_team(ee_sk_match *m, int team);
/* Capitales, ciudadanos iniciales y reservas provisionales de cada equipo. */
void ee_sk_start(ee_sk_match *m);

void ee_sk_order_move(ee_sk_match *m, int team, const int *sel, size_t n, float x, float y);
/* Va hasta alli atacando lo que se encuentre de camino; lo que se aleja no se persigue
 * mas de EE_SK_CORREA celdas. */
void ee_sk_order_attack_move(ee_sk_match *m, int team, const int *sel, size_t n, float x,
		float y);
/* Lo mismo, yendo y viniendo entre (x, y) y donde esta ahora, hasta otra orden. */
void ee_sk_order_patrol(ee_sk_match *m, int team, const int *sel, size_t n, float x, float y);
/* Van con `quien`, propio o aliado, y lo defienden hasta otra orden o hasta que muera. Cuantos. */
int ee_sk_order_escort(ee_sk_match *m, int team, const int *sel, size_t n, int quien);
int ee_sk_can_escort(const ee_sk_match *m, int team, int quien); /* 1 si se le puede escoltar */
/* Recorren lo que falta por ver del mapa. Cuantos: 0 si no hay niebla o no queda nada. */
int ee_sk_order_explore(ee_sk_match *m, int team, const int *sel, size_t n);
void ee_sk_order_gather(ee_sk_match *m, int team, const int *sel, size_t n, int source);
/* Punto de reunion de los edificios de `sel` que entrenan unidades: lo que salga de ellos va
 * a (x, y) y, si `source` no es -1, los que puedan recolectan alli. Con `quita`, lo borra.
 * En un aeropuerto es tambien el de todas las clases de avion.
 * Devuelve a cuantos edificios se lo ha puesto. */
int ee_sk_order_rally(ee_sk_match *m, int team, const int *sel, size_t n, float x, float y,
		int source, int quita);
void ee_sk_order_attack(ee_sk_match *m, int team, const int *sel, size_t n, int target);

/* Ciudadanos que aun caben en el edificio `index`, terminado, o 0. */
int ee_sk_populate_room(const ee_sk_match *m, int index);

/* 1 si el equipo puede levantar ahora un capitolio con sus ciudadanos. Solo pasa en las misiones
 * de campana: si el guion no se lo ha quitado y no tiene ni capitolio ni centro de ciudad. */
int ee_sk_can_found(const ee_sk_match *m, int team);
/* Manda a los ciudadanos seleccionados a poblar un edificio propio: se quedan dentro
 * para siempre y dejan de contar como poblacion. Lleno, un asentamiento pasa a centro
 * de ciudad y un centro de ciudad, a capitolio. Devuelve cuantos van. */
int ee_sk_order_populate(ee_sk_match *m, int team, const int *sel, size_t n, int edificio);
/* Parte que se suma a la piedra, el oro o el hierro que se descarga en ese edificio (y
 * a la comida en un granero) por los ciudadanos de dentro. 0,25 es un 25 %. */
float ee_sk_deposit_bonus(const ee_sk_match *m, int index);

/* Manda a los aviones seleccionados a posarse junto al aeropuerto propio
 * `aeropuerto` (o al mas cercano, con -1). Devuelve cuantos van. */
int ee_sk_order_land(ee_sk_match *m, int team, const int *sel, size_t n, int aeropuerto);
/* EE_SK_AIRE_* de ese avion; -1 si no es un avion. */
int ee_sk_plane_class(const ee_sk_match *m, uint32_t type_id);
/* 1 si es una base aerea terminada: un aeropuerto o un portaaviones. */
int ee_sk_is_air_base(const ee_sk_match *m, int index);
/* Aviones de esa clase en la base `base`: los del hangar y, en `vuelan` (o NULL), los que estan
 * en el aire. En `tipo` (o NULL), el del primero, o 0. */
int ee_sk_planes_of(const ee_sk_match *m, int base, int clase, int *vuelan, uint32_t *tipo);
/* Saca del hangar de las bases de `sel` los aviones de esa clase, `cuantos` de cada base como
 * mucho o todos con 0: van al punto de reunion de su clase o, sin el, dan vueltas delante de su
 * base. Los que estan repostando salen al acabar. El de paracaidistas no: va solo a la reunion
 * de su aeropuerto. Devuelve los que salen. */
/* En `sel` tambien puede ir un avion de esa clase en lugar de su base: sale solo el. */
int ee_sk_order_launch(ee_sk_match *m, int team, const int *sel, size_t n, int clase, int cuantos);
/* 1 si a esa unidad se le puede decir como comportarse: las de combate, los religiosos y los
 * medicos; los aviones no, que nunca estan parados en el aire. */
int ee_sk_has_stance(const ee_sk_match *m, const ee_sk_entity *e);
/* Como se comportan las unidades de `sel`, EE_SK_AGRESIVO... Devuelve a cuantas. */
int ee_sk_order_stance(ee_sk_match *m, int team, const int *sel, size_t n, int actitud);
/* Punto de reunion de los aviones de esa clase en las bases de `sel`: alli van los recien
 * entrenados y los que se saquen. Con `quita`, lo borra. Devuelve a cuantas bases. */
int ee_sk_order_air_rally(ee_sk_match *m, int team, const int *sel, size_t n, int clase, float x,
		float y, int quita);
/* 0 si `type_id` es un avion y no queda puesto en ningun aeropuerto del equipo,
 * contando los que ya estan encargados. */
int ee_sk_hangar_ok(const ee_sk_match *m, int team, uint32_t type_id);
/* Lo mismo en una sola base, que es a la que van los que se encargan en ella. */
int ee_sk_hangar_room(const ee_sk_match *m, int base, uint32_t type_id);
/* 1 si el equipo ve ahora mismo esa entidad. Todo lo que busca un objetivo, por su cuenta o
 * por orden del jugador, pasa por aqui. Sin niebla se ve siempre. */
int ee_sk_can_see(const ee_sk_match *m, int team, const ee_sk_entity *o);
/* 1 si es un edificio ajeno que sigue donde el equipo lo recuerda. */
int ee_sk_remembers(const ee_sk_match *m, int team, const ee_sk_entity *o);
/* 1 si `e` puede atacar a `o`: lo ve (ee_sk_can_see) o es un edificio que recuerda, y su
 * multiplicador en dbfamily.dat no es 0. A un avion guardado en su aeropuerto no se le puede
 * atacar. */
int ee_sk_can_hit(const ee_sk_match *m, const ee_sk_entity *e, const ee_sk_entity *o);
/* Por cuanto multiplica `a` su golpe contra `b`: lo de los datos, con el tope de la Tempestad. */
float ee_sk_attack_factor(const ee_economy_db *db, const ee_economy_object *a,
		const ee_economy_object *b);
/* La muralla enemiga que se lleva el tiro recto de `quien` contra `objetivo`, o -1 si le llega.
 * No cambia la partida; `m` no es const porque usa su lista de trabajo. */
int ee_sk_wall_between(ee_sk_match *m, int quien, int objetivo);
/* A que puede atacar un objeto de ese tipo, segun dbfamily.dat. 0 si no ataca. */
enum {
	EE_SK_A_TIERRA = 1,
	EE_SK_A_EDIFICIOS = 2,
	EE_SK_A_BARCOS = 4,
	EE_SK_A_SUBMARINOS = 8,
	EE_SK_A_AVIONES = 16,
	EE_SK_A_HELICOPTEROS = 32
};
unsigned ee_sk_targets(const ee_sk_match *m, uint32_t type_id);

/* Civilizaciones (skirmish-civ.c, docs/CIVILIZACIONES.md). Quien no la tiene juega con lo que
 * dicen los datos. `db` tiene que durar lo que la partida; -1 si no trae ninguna categoria. */
int ee_sk_set_civs(ee_sk_match *m, const ee_civ_db *db);
/* La de un jugador, que se copia, o NULL para quitarsela. Despues de ee_sk_set_civs y antes
 * de poner nada en el mapa y de ee_sk_reset, que pone en marcha su poder. */
int ee_sk_set_civ(ee_sk_match *m, int team, const ee_civ *civ);
const ee_civ *ee_sk_civ(const ee_sk_match *m, int team);
/* Lo que suma a ese objeto en EE_CIV_* (en tanto por uno), con las de todo el jugador. */
float ee_sk_civ_part(const ee_sk_match *m, int team, uint32_t type_id, unsigned atributo);
/* El poder EE_CIV_PODER_* si es el de su civilizacion, o NULL. */
const ee_civ_poder *ee_sk_civ_power(const ee_sk_match *m, int team, uint32_t numero);
/* Ciudadanos que le ha dado la esclavitud. */
unsigned ee_sk_civ_slaves(const ee_sk_match *m, int team);

/* ---- Poderes de civilizacion con ordenes (docs/CIVILIZACIONES.md) ---- */

/* El poder EE_CIV_PODER_* sin el que no se puede tener ese objeto, o 0. */
uint32_t ee_sk_power_of(uint32_t object_id);

/* Adaptacion: lo robado al convertir asentamientos y centros de ciudad. Cuantas cosas, y en `que`
 * (puede ser NULL) la ultima: un EE_CIV_PODER_*, o el ID de una tecnologia, desde 1000. */
unsigned ee_sk_stolen(const ee_sk_match *m, int team, uint32_t *que);

/* Mercado: con uno terminado se cambian lotes de comida, madera, piedra o hierro por oro. */
#define EE_SK_LOTE 100
enum {
	EE_SK_MERCADO_OK = 0,
	EE_SK_MERCADO_NO_HAY,  /* no tiene ninguno terminado */
	EE_SK_MERCADO_RECURSO, /* eso no se cambia */
	EE_SK_MERCADO_FALTA    /* no tiene el lote, o el oro que cuesta */
};
/* El mercado terminado del equipo de menor indice, o -1. */
int ee_sk_market(const ee_sk_match *m, int team);
/* Oro que se da por un lote al comprar, o que se recibe al vender. */
float ee_sk_market_price(const ee_sk_match *m, int team, int recurso, int vende);
/* EE_SK_MERCADO_*: si se puede, y hacerlo. */
int ee_sk_market_state(const ee_sk_match *m, int team, int recurso, int vende);
int ee_sk_market_trade(ee_sk_match *m, int team, int recurso, int vende);

/* Fabricacion inmediata: con el poder, un edificio de los que entrenan puede dar al momento lo
 * que se le pide, pagando EE_SK_INMEDIATA_RECARGO veces su precio. Solo uno a la vez, y no
 * antes de EE_SK_INMEDIATA_DESDE segundos de partida. */
#define EE_SK_INMEDIATA_DESDE 300.0f
#define EE_SK_INMEDIATA_RECARGO 1.5f
enum {
	EE_SK_INMEDIATA_OK = 0,
	EE_SK_INMEDIATA_NO,    /* sin el poder, o ese edificio no entrena nada */
	EE_SK_INMEDIATA_PRONTO /* aun no ha pasado el tiempo */
};
int ee_sk_instant_state(const ee_sk_match *m, int team, int edificio);
/* La pone (1) o la quita (0) y devuelve EE_SK_INMEDIATA_*. Al ponerla se vacia su cola, se
 * devuelve lo pagado y se quita de donde estuviera. Quitarla se puede siempre. */
int ee_sk_set_instant(ee_sk_match *m, int team, int edificio, int pone);
/* Lo que cuesta encargarle una unidad a ese edificio, con el recargo si lo tiene puesto; con
 * `edificio` -1, sin el. */
int ee_sk_queue_cost(const ee_sk_match *m, int team, int edificio, uint32_t type_id, float cost[7]);

/* Ocultacion: con el poder, un Capitolio con EE_SK_TAPA_COSTE de poder tapa durante EE_SK_TAPA_DURA
 * segundos lo propio y lo de los aliados que tenga alrededor. Lo tapado solo lo ven ellos, ni de
 * cerca ni al atacar, y no se le puede apuntar. Sin `niebla` en la partida no se nota. */
#define EE_SK_TAPA_COSTE 75.0f
#define EE_SK_TAPA_DURA 45.0f
enum {
	EE_SK_TAPA_OK = 0,
	EE_SK_TAPA_NO,       /* sin el poder, no es un Capitolio suyo, o esta en obras o parado */
	EE_SK_TAPA_YA,       /* ya esta tapando */
	EE_SK_TAPA_SIN_PODER /* aun no tiene bastante */
};
int ee_sk_cloak_state(const ee_sk_match *m, int team, int edificio);
/* La lanza y devuelve EE_SK_TAPA_*. Tambien la lanzan los demas Capitolios del equipo que puedan y
 * cuya zona toque la de uno que la haya lanzado. */
int ee_sk_order_cloak(ee_sk_match *m, int team, int edificio);
/* Hasta donde llega, desde el centro del edificio, o 0 si ese objeto no tapa. */
float ee_sk_cloak_radius(const ee_sk_match *m, uint32_t type_id);

/* Bundeswehr: los ciudadanos seleccionados pasan a ser partisanos, pagando `cost` por cada uno.
 * EE_SK_ALISTA_*: si puede hacerlo ahora el equipo, y `cost` si no es NULL. */
enum {
	EE_SK_ALISTA_OK = 0,
	EE_SK_ALISTA_NO,    /* sin el poder */
	EE_SK_ALISTA_EPOCA, /* fuera de las epocas IX a XII */
	EE_SK_ALISTA_FALTA  /* no hay para uno */
};
int ee_sk_enlist_state(const ee_sk_match *m, int team, float cost[7]);
/* Hasta donde llegue el dinero; pierden lo que lleven encima. Devuelve cuantos. */
int ee_sk_order_enlist(ee_sk_match *m, int team, const int *sel, size_t n);

/* Fanatismo: la infanteria pierde EE_SK_FANATICO_VIDA de su vida maxima y durante
 * EE_SK_FANATICO_DURA segundos hace EE_SK_FANATICO_DANO mas de dano. */
#define EE_SK_FANATICO_VIDA 0.2f
#define EE_SK_FANATICO_DANO 0.25f
#define EE_SK_FANATICO_DURA 30.0f
/* 1 si puede ahora: es infanteria de quien tiene el poder, no lo esta ya y sobreviviria. */
int ee_sk_can_fanatic(const ee_sk_match *m, const ee_sk_entity *e);
/* Devuelve cuantos de los seleccionados lo hacen. */
int ee_sk_order_fanatic(ee_sk_match *m, int team, const int *sel, size_t n);

/* 1 si una bomba logica tiene parado ese edificio: ni dispara, ni entrena, ni investiga. Lo que
 * tuviera a medias espera. */
int ee_sk_disabled(const ee_sk_entity *e);

/* Los comandos SAS van hasta un edificio enemigo y le ponen una carga que estalla sola; los
 * ciberninjas le lanzan de lejos una bomba logica, que lo deja parado un rato.
 * EE_SK_SABOTEA_*: si `e` puede con ese edificio; con `blanco` -1, si puede con alguno. */
enum {
	EE_SK_SABOTEA_OK = 0,
	EE_SK_SABOTEA_NO,       /* no es de los que sabotean */
	EE_SK_SABOTEA_BLANCO,   /* no es un edificio enemigo, o ya esta parado */
	EE_SK_SABOTEA_SIN_PODER /* aun no ha reunido el que cuesta */
};
int ee_sk_sabotage_state(const ee_sk_match *m, const ee_sk_entity *e, int blanco);
/* Devuelve cuantos van. */
int ee_sk_order_sabotage(ee_sk_match *m, int team, const int *sel, size_t n, int blanco);

/* Lo mas que acumulan de poder los que lo gastan en lo que les da una civilizacion (los
 * arqueros de las flechas ardientes, los comandos y los ciberninjas), o 0. El que tienen esta en `poder`. */
float ee_sk_civ_power_max(const ee_sk_match *m, int team, uint32_t type_id);

/* Lo que tiene para pagar `cost`: sus reservas, salvo que pueda usar oro por hierro. */
void ee_sk_stock_for(const ee_sk_match *m, int team, const float *cost, float hay[7]);

/* Religion (skirmish-religion.c). Sin ella no hay templos, sacerdotes ni profetas, y la
 * universidad no protege a nadie. `db` tiene que durar lo que la partida. Antes de
 * ee_sk_set_techtree. */
int ee_sk_set_religion(ee_sk_match *m, const ee_religion_db *db);
/* 1 si convierte: tambien la torre de sacerdotes, que es un edificio y solo alcanza a los que
 * tiene cerca, y los cruzados, que solo lo hacen si se les manda con ee_sk_order_convert. */
int ee_sk_is_priest(const ee_sk_match *m, uint32_t type_id);
int ee_sk_is_prophet(const ee_sk_match *m, uint32_t type_id); /* 1 si lanza calamidades */
/* Un bit por EE_CAL_* que puede lanzar, sea profeta o robot. */
unsigned ee_sk_casts(const ee_sk_match *m, uint32_t type_id);
/* Robots (docs/ROBOTS.md). Con la religion, que lleva el poder y la tabla de calamidades: sin
 * ella no hay Hades ni Poseidon, y los demas no tienen habilidades. */
/* Lo mas que multiplica su golpe la Tempestad. Propio: en los datos pega doce veces a la
 * infanteria, y ningun otro robot pasa de 2,2. Y la parte de su ritmo a la que se recarga el
 * Poseidon, que convierte robots. */
#define EE_SK_TEMPESTAD_VECES 3.0f
#define EE_SK_POSEIDON_RECARGA 0.5f
#define EE_SK_APOLO_ID 230u
#define EE_SK_TEMPESTAD_ID 267u
#define EE_SK_POSEIDON_ID 298u
#define EE_SK_HADES_ID 303u
#define EE_SK_FURIA_ID 259u
/* Hace estallar a las Furias elegidas. Devuelve cuantas. */
int ee_sk_order_blow_up(ee_sk_match *m, int team, const int *sel, size_t n);
/* Lo mas que acumula; 0 si no gasta poder. */
float ee_sk_power_max(const ee_sk_match *m, uint32_t type_id);
/* De 0 a 1, lo que lleva de la conversion o de concentrarse. */
float ee_sk_preaching(const ee_sk_entity *e);
/* Celdas a las que protege desde su centro un templo o una universidad de ese equipo, o 0, y
 * de que: EE_PROTEGE_* (ee/zonas.h). */
float ee_sk_sacred_radius(const ee_sk_match *m, int team, uint32_t type_id);
unsigned ee_sk_protects(const ee_sk_match *m, uint32_t type_id);
/* Por que el sacerdote `quien` no puede convertir a `victima`: EE_CONV_* (ee/conversion.h). */
int ee_sk_convert_state(const ee_sk_match *m, int quien, int victima);
/* Cuantos de los elegidos van a convertirla. ee_sk_order_attack ya se lo manda. */
int ee_sk_order_convert(ee_sk_match *m, int team, const int *sel, size_t n, int victima);
/* Como se apunta la calamidad EE_CAL_*: EE_CAL_APUNTA_SITIO o _BLANCO. */
int ee_sk_calamity_aims(const ee_sk_match *m, int tipo);
/* EE_LANZA_* (ee/calamidades.h): si el profeta `quien` puede lanzarla sobre `blanco` o en
 * (x, y). Cuenta solo con los templos que conoce su equipo. */
int ee_sk_calamity_state(const ee_sk_match *m, int quien, int tipo, int blanco, float x, float y);
/* Se la manda al que mejor puede de los elegidos. EE_LANZA_OK si va alguno; si no, por que. */
int ee_sk_order_calamity(ee_sk_match *m, int team, const int *sel, size_t n, int tipo, int blanco,
		float x, float y);
/* Lleva a otro sitio un huracan suyo, por su numero. 0 si se puede. */
int ee_sk_move_calamity(ee_sk_match *m, int team, uint32_t numero, float x, float y);
/* Las que hay en marcha y sus sucesos, o NULL. */
const ee_calamidades *ee_sk_calamities(const ee_sk_match *m);
/* Un bit por EE_CAL_* que lleva encima esa entidad. */
unsigned ee_sk_ills(const ee_sk_match *m, int indice);
/* Los ultimos cambios de dueno, en rueda: el numero k esta en k % EE_SK_CONVERTIDOS. `n` es
 * cuantos ha habido desde que empezo o se cargo la partida. */
const ee_sk_convertido *ee_sk_conversions(const ee_sk_match *m, unsigned *n);

/* Niebla de guerra (skirmish-niebla.c). */
enum {
	EE_SK_MAPA_SIN_REGLAS = 0, /* se ve todo, tambien los submarinos: ni niebla ni ocultacion */
	EE_SK_MAPA_VISIBLE,        /* sin niebla; los submarinos se ocultan */
	EE_SK_MAPA_EXPLORADO,      /* el terreno se conoce desde el principio; hay niebla */
	EE_SK_MAPA_POR_EXPLORAR    /* negro hasta que se ve, y niebla despues */
};
/* Lee de los datos del juego lo que hace falta para la ocultacion y los misiles. Antes de
 * ee_sk_set_techtree: sin ello no se ofrecen los submarinos nucleares. */
int ee_sk_set_stealth(ee_sk_match *m, ee_ssa *datos);
/* Elige EE_SK_MAPA_*. Al empezar, con las entidades ya puestas y despues de ee_sk_reset. */
void ee_sk_set_fog(ee_sk_match *m, int modo);
int ee_sk_fog(const ee_sk_match *m);
/* Da por explorado todo el mapa a ese equipo. */
void ee_sk_reveal(ee_sk_match *m, int team);
/* 1 si hay zonas que no se ven: EE_SK_MAPA_EXPLORADO o _POR_EXPLORAR. */
int ee_sk_has_fog(const ee_sk_match *m);
/* La rejilla de lo que se ve, o NULL, y los recuerdos, o NULL. */
const ee_vision *ee_sk_vision(const ee_sk_match *m);
const ee_recuerdos *ee_sk_memories(const ee_sk_match *m);
/* EE_SIN_EXPLORAR, EE_EXPLORADO o EE_A_LA_VISTA. */
int ee_sk_seen(const ee_sk_match *m, int team, float x, float y);
/* Hasta donde ve, desde su centro y en celdas de la rejilla, con lo que ha investigado. */
float ee_sk_sight(const ee_sk_match *m, int team, uint32_t type_id, int building);
/* Lo mismo sin lo que se les ha ampliado a aviones y portaaviones: con ello cuentan los guiones de
 * las misiones. */
float ee_sk_sight_data(const ee_sk_match *m, int team, uint32_t type_id, int building);
/* Hasta donde descubre a los sumergidos, o 0. */
float ee_sk_sonar(const ee_sk_match *m, int team, uint32_t type_id);

/* Cambia las entidades de la partida por lo que sabe ese equipo: las que no ve no estan, y los
 * edificios que recuerda, como los vio. Para dibujar y para buscar que hay bajo el raton; entre
 * medias no se puede dar ordenes ni avanzar. Los indices de lo que se ve son los mismos. */
void ee_sk_view_begin(ee_sk_match *m, int team);
void ee_sk_view_end(ee_sk_match *m);
/* 1 entre ee_sk_view_begin y ee_sk_view_end. */
int ee_sk_in_view(const ee_sk_match *m);
/* Dentro de una vista, el recuerdo del que sale la entidad `i`, o -1 si se esta viendo. */
int ee_sk_view_memory(const ee_sk_match *m, int i);
/* Ataca el edificio de ese recuerdo. Si ya no esta, van igual hasta alli. */
void ee_sk_order_attack_memory(ee_sk_match *m, int team, const int *sel, size_t n, int recuerdo);

/* 1 si lanza misiles: solo ataca cuando se le manda. En `t`, lo que lanza, o NULL. */
int ee_sk_is_launcher(const ee_sk_match *m, const ee_sk_entity *e, ee_misil_tipo *t);
/* Lanza un misil a (x, y) desde el seleccionado mas cercano que pueda. Devuelve EE_MISIL_OK o
 * por que no, y en `falta`, si no es NULL, los segundos para el siguiente. -1 si ninguno lanza
 * misiles. */
int ee_sk_order_missile(ee_sk_match *m, int team, const int *sel, size_t n, float x, float y,
		float *falta);

/* Huellas. El tamano sale de dbobjects.dat (cuadrados de 1 a 6 celdas del marco
 * del juego); sin datos se usa un lado provisional de 2 para los edificios. */

/* Huella de `type_id` colocado en (x, y) (la del aeropuerto incluye la pista, que
 * sale hacia el frente) con el frente hacia (dir_x, dir_y),
 * que no hace falta normalizar; (0, 0) es sin girar. */
void ee_sk_footprint_at(const ee_sk_match *m, uint32_t type_id, float x, float y,
		float dir_x, float dir_y, ee_sk_footprint *out);
/* Huella que ocupa una entidad. Solo la del aeropuerto gira con el modelo: en los
 * escenarios, las murallas y puertas a 45 grados ocupan su celda recta. */
void ee_sk_footprint_of(const ee_sk_match *m, const ee_sk_entity *e, ee_sk_footprint *out);
/* 1 si las dos huellas se pisan. Tocarse por un borde o una esquina no cuenta. */
int ee_sk_footprint_overlap(const ee_sk_footprint *a, const ee_sk_footprint *b);
/* 1 si la huella entera esta dentro del mapa (puede tocar el borde). */
int ee_sk_footprint_inside(const ee_sk_match *m, const ee_sk_footprint *h);
/* Esquinas de la huella, en orden de giro. */
void ee_sk_footprint_corners(const ee_sk_footprint *h, float esquinas[4][2]);

/* Lleva (x, y) al centro mas cercano que encaja la huella en las celdas del
 * marco del juego, como hacen los edificios de los escenarios: asi dos edificios
 * vecinos quedan pegados sin pisarse. */
/* Encaja una granja en el hueco libre mas cercano de los que rodean al granero propio que
 * haya junto a (x, y), aunque este en obras. 1 si lo hay; si no, deja el sitio como esta. */
int ee_sk_farm_site(const ee_sk_match *m, int team, float *x, float *y);
void ee_sk_snap_site(const ee_sk_match *m, uint32_t type_id, float *x, float *y);
/* Si el sitio esta libre para la huella: EE_SK_OBRA_OK, _FUERA_DEL_MAPA,
 * _SOBRE_AGUA, _SOBRE_ESPACIO, _SOBRE_RISCO, _SOBRE_EDIFICIO o _SOBRE_RECURSO. No mira epoca ni recursos. `estorbo`, si no
 * es NULL, recibe la entidad o la fuente que lo impide, o -1. */
int ee_sk_site_state(const ee_sk_match *m, const ee_sk_footprint *h, int *estorbo);
/* Busca, desde (x, y) hacia fuera, el sitio libre mas cercano para `type_id`
 * que deje `margen` celdas del juego alrededor, a `radio` celdas como mucho.
 * Lo deja en (x, y) y devuelve 0; -1 si no hay y (x, y) no cambia. */
int ee_sk_find_site(const ee_sk_match *m, uint32_t type_id, int margen, int radio,
		float *x, float *y);

/* Hacia donde mirara `type_id` si se levanta en (x, y): sin girar, salvo el
 * aeropuerto, que toma la primera de las cuatro direcciones en la que cabe la
 * pista. */
void ee_sk_site_dir(const ee_sk_match *m, uint32_t type_id, float x, float y,
		float *dir_x, float *dir_y);
/* Motivo EE_SK_OBRA_* por el que el equipo no puede levantar `type_id` en
 * (x, y), o EE_SK_OBRA_OK. `estorbo` es el de ee_sk_site_state. */
int ee_sk_build_state(const ee_sk_match *m, int team, uint32_t type_id, float x, float y,
		int *estorbo);
/* 1 si ee_sk_build_state es EE_SK_OBRA_OK. */
int ee_sk_can_build(const ee_sk_match *m, int team, uint32_t type_id, float x, float y);
/* Coloca una obra de `type_id` en (x, y) y manda a los seleccionados a
 * levantarla. Devuelve el indice del sitio, o -1 si no se pudo (sin regla de
 * edificio, epoca, recursos o sitio invalido). */
int ee_sk_order_build(ee_sk_match *m, int team, const int *sel, size_t n,
		uint32_t type_id, float x, float y);
/* Manda a los seleccionados a una obra propia ya colocada. Devuelve cuantos van. */
int ee_sk_order_work(ee_sk_match *m, int team, const int *sel, size_t n, int sitio);
/* 1 si el edificio propio esta terminado, danado y tiene precio: se puede reparar. */
int ee_sk_can_repair(const ee_sk_match *m, int team, int edificio);
/* Manda a los obreros seleccionados a repararlo. Se paga segun avanza: la mitad del
 * coste por dejarlo como nuevo desde cero. Devuelve cuantos van. */
int ee_sk_order_repair(ee_sk_match *m, int team, const int *sel, size_t n, int edificio);
/* Cancelan y devuelven, sumado en `devuelto` si no es NULL, lo que se pago: entero lo que
 * espera en una cola (la ultima de ese tipo, o de cualquiera si es 0) y, de una obra, la
 * parte sin hacer. Una puerta vuelve a ser la muralla que era. 0 si se cancelo. */
int ee_sk_cancel_training(ee_sk_match *m, int team, int edificio, uint32_t type_id,
		float devuelto[7]);
/* El encargo que ocupa el puesto `k` en la cola de ese edificio; el 0 es el que se entrena. */
int ee_sk_cancel_order(ee_sk_match *m, int team, int edificio, int k, float devuelto[7]);
int ee_sk_cancel_research(ee_sk_match *m, int team, uint32_t tech_id, float devuelto[7]);
int ee_sk_cancel_work(ee_sk_match *m, int team, int sitio, float devuelto[7]);
int ee_sk_cancel_epoch(ee_sk_match *m, int team, float devuelto[7]);

/* Murallas. Van una por celda del marco del juego; cada tramo se une a los
 * vecinos de su equipo y de ahi salen su pieza y su giro. */

/* 1 si `e` puede llegar hasta la entidad `indice`, o a tiro de ella, aunque tenga que
 * echar abajo murallas y edificios. Siempre 1 para lo que vuela. */
int ee_sk_reaches(const ee_sk_match *m, const ee_sk_entity *e, int indice);
/* Recalcula piezas, giros y puertas. Lo hacen solas las ordenes, ee_sk_reset y
 * ee_sk_update; solo hace falta tras crear entidades a mano. */
void ee_sk_walls_refresh(ee_sk_match *m);
/* Bloquea (1) o desbloquea (0) una puerta terminada: bloqueada no se abre y no pasa nadie,
 * tampoco los suyos. `indice` es cualquiera de sus celdas. -1 si no es una puerta suya. */
int ee_sk_lock_gate(ee_sk_match *m, int team, int indice, int bloqueada);
/* Mejor nivel de muralla (EE_SK_MURALLA) o puerta (EE_SK_PUERTA) disponible para
 * el equipo, o el primero si no tiene ninguno. */
uint32_t ee_sk_wall_type(const ee_sk_match *m, int team, int muro);
/* Tramos de una muralla de (x0, y0) a (x1, y1), con lo que pasaria en cada uno.
 * Escribe hasta `max` y devuelve cuantos. */
/* `madera`: con la empalizada, y no con la muralla de piedra. */
size_t ee_sk_wall_plan_of(const ee_sk_match *m, int team, int madera, float x0, float y0, float x1,
		float y1, ee_sk_wall_cell *tramos, size_t max);
int ee_sk_order_wall_of(ee_sk_match *m, int team, const int *sel, size_t n, int madera, float x0,
		float y0, float x1, float y1);
size_t ee_sk_wall_plan(const ee_sk_match *m, int team, float x0, float y0, float x1,
		float y1, ee_sk_wall_cell *tramos, size_t max);
/* Coloca y cobra los tramos libres de esa muralla y manda a los seleccionados;
 * al acabar uno siguen con el mas cercano. Devuelve cuantos se colocaron. */
int ee_sk_order_wall(ee_sk_match *m, int team, const int *sel, size_t n, float x0,
		float y0, float x1, float y1);
/* Motivo EE_SK_OBRA_* por el que no cabe una puerta en la muralla que pasa por
 * (x, y), o EE_SK_OBRA_OK y, en `celdas`, los centros de sus cinco celdas. */
int ee_sk_gate_plan(const ee_sk_match *m, int team, float x, float y,
		float celdas[EE_PUERTA_CELDAS][2]);
/* Convierte esos cinco tramos en la obra de una puerta. Devuelve el indice de su
 * celda central, o -1. */
int ee_sk_order_gate(ee_sk_match *m, int team, const int *sel, size_t n, float x, float y);
/* Encarga una unidad en ese edificio, o portaaviones: la cobra, se pone a la cola y sale de
 * el. 0 si se encargo, -1 si no se pudo (no la entrena, epoca, cola llena, poblacion, puesto
 * de avion o recursos). */
int ee_sk_queue_at(ee_sk_match *m, int team, int edificio, uint32_t type_id);
/* Lo mismo en el edificio del equipo que diga ee_sk_least_busy. */
int ee_sk_queue(ee_sk_match *m, int team, uint32_t type_id);
/* De los `n` edificios de `sel`, o de todos los del equipo si es NULL, el que entrena esa
 * unidad con menos trabajo pendiente y sitio en la cola y, si es un avion, en el hangar. A
 * igualdad, el de menor indice. -1 si no hay ninguno. */
int ee_sk_least_busy(const ee_sk_match *m, int team, uint32_t type_id, const int *sel, size_t n);
/* La cola de ese edificio, o NULL si no entrena nada. Vale hasta el siguiente cambio. */
const ee_sk_cola *ee_sk_queue_of(const ee_sk_match *m, int edificio);
/* Segundos que le quedan para acabar todo lo que tiene encargado. */
float ee_sk_queue_work(const ee_sk_match *m, int edificio);
/* Encargos del equipo, en todos sus edificios. */
int ee_sk_queue_count(const ee_sk_match *m, int team);
/* 1 si ese tipo de edificio entrena alguna unidad. */
int ee_sk_trains_any(const ee_sk_match *m, uint32_t building_id);
/* Empieza a avanzar de epoca: cobra y ocupa un centro de ciudad o un capitolio hasta que
 * termine. Si ese edificio cae, se anula y se devuelve todo. 0 si ha empezado; si no, el
 * motivo lo da ee_sk_epoch_state. */
int ee_sk_advance_epoch(ee_sk_match *m, int team);
void ee_sk_update(ee_sk_match *m, float dt);

#ifdef __cplusplus
}
#endif

#endif /* EE_SKIRMISH_H */
