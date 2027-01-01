/* SPDX-License-Identifier: GPL-3.0-only */
/* Lo que la escaramuza comparte entre sus ficheros (skirmish.c, skirmish-mar.c e ia-mar.c) y
 * nadie mas debe usar. Los nombres cortos se quedan dentro: fuera se ven como ee_ski_*. */
#ifndef EE_SKIRMISH_INTERNO_H
#define EE_SKIRMISH_INTERNO_H

#include "ee/paths.h"
#include "ee/calamidades.h"
#include "ee/conversion.h"
#include "ee/skirmish.h"
#include "ee/zonas.h"

#include <math.h>

#include "ee/skirmish-guion.h"

/* Como hypotf, que en cada biblioteca redondea a su manera; sqrt, en todas igual. */
static inline float largo_exacto(float x, float y)
{
	return (float)sqrt((double)x * x + (double)y * y);
}

#define acaba_marcha ee_ski_acaba_marcha
#define al_marco ee_ski_al_marco
#define busca_sitio ee_ski_busca_sitio
#define fuentes_al_dia ee_ski_fuentes_al_dia
#define fuentes_libera ee_ski_fuentes_libera
#define fuentes_medio ee_ski_fuentes_medio
#define fuentes_en ee_ski_fuentes_en
#define fuentes_sigue ee_ski_fuentes_sigue
#define ciudadano_para ee_ski_ciudadano_para
#define clase_apretada ee_ski_clase_apretada
#define clase_de ee_ski_clase_de
#define del_marco ee_ski_del_marco
#define derriba ee_ski_derriba
#define distancia ee_ski_distancia
#define evacua ee_ski_evacua
#define recarga_teletransportador ee_ski_recarga_teletransportador
#define sale_junto_a ee_ski_sale_junto_a
#define estado_sitio ee_ski_estado_sitio
#define lado_huella ee_ski_lado_huella
#define limita ee_ski_limita
#define llega_a_edificio ee_ski_llega_a_edificio
#define mueve ee_ski_mueve
#define va_a_edificio ee_ski_va_a_edificio
#define formacion ee_ski_formacion
#define quien_se_mueve ee_ski_quien_se_mueve
#define lleva_a_bordo ee_ski_lleva_a_bordo
#define hunde_pasajeros ee_ski_hunde_pasajeros
#define sube_a_bordo ee_ski_sube_a_bordo
#define desembarca ee_ski_desembarca
#define comercia ee_ski_comercia
#define celda_en ee_ski_celda_en
#define la_mas_cercana ee_ski_la_mas_cercana
#define ia_mar_mira ee_ski_ia_mar_mira
#define ia_muelle ee_ski_ia_muelle
#define ia_mar_actua ee_ski_ia_mar_actua
#define dana ee_ski_dana
#define pone_al_dia_la_vida ee_ski_pone_al_dia_la_vida
#define reglas_maravillas ee_ski_reglas_maravillas
#define maravillas_paso ee_ski_maravillas_paso
#define maravilla_poblacion ee_ski_maravilla_poblacion
#define maravilla_convierte ee_ski_maravilla_convierte
#define ia_maravillas ee_ski_ia_maravillas
#define ia_con_prisa ee_ski_ia_con_prisa
#define maravilla_a_punto ee_ski_maravilla_a_punto
#define los_de_alrededor ee_ski_los_de_alrededor
#define bono_vista ee_ski_bono_vista
#define bono_ataque ee_ski_bono_ataque
#define parte_mejorada ee_ski_parte_mejorada
#define calcula_ofertas ee_ski_calcula_ofertas
#define niebla_paso ee_ski_niebla_paso
#define niebla_libera ee_ski_niebla_libera
#define misiles_paso ee_ski_misiles_paso
#define lanza_a ee_ski_lanza_a
#define delata ee_ski_delata
#define pierde_de_vista ee_ski_pierde_de_vista
#define lo_conoce ee_ski_lo_conoce
#define por_explorar ee_ski_por_explorar
#define ia_explora ee_ski_ia_explora
#define por_explorar_en ee_ski_por_explorar_en
#define enfrente ee_ski_enfrente
#define por_buscar ee_ski_por_buscar
#define edificio_mejorado ee_ski_edificio_mejorado
#define es_granero ee_ski_es_granero
#define llega_a_fuente ee_ski_llega_a_fuente
#define tiene_capital ee_ski_tiene_capital
#define es_robot ee_ski_es_robot
#define cuarteles ee_ski_cuarteles
#define ia_piensa ee_ski_ia_piensa
#define a_la_vista ee_ski_a_la_vista
#define camina ee_ski_camina
#define cambia_de_dueno ee_ski_cambia_de_dueno
#define cuenta_para_la_epoca ee_ski_cuenta_para_la_epoca
#define celdas_a_tiro ee_ski_celdas_a_tiro
#define dana_sin_moral ee_ski_dana_sin_moral
#define es_religioso ee_ski_es_religioso
#define gira ee_ski_gira
#define ia_predica ee_ski_ia_predica
#define mejora_religiosa ee_ski_mejora_religiosa
#define poblacion_de ee_ski_poblacion_de
#define predica ee_ski_predica
#define es_cruzado ee_ski_es_cruzado
#define activa_cruzados ee_ski_activa_cruzados
#define predica_torre ee_ski_predica_torre
#define religion_empieza ee_ski_religion_empieza
#define religion_libera ee_ski_religion_libera
#define religion_paso ee_ski_religion_paso
#define sigue_la_marcha ee_ski_sigue_la_marcha
#define con_poder ee_ski_con_poder
#define ia_robots ee_ski_ia_robots
#define robot_aplica ee_ski_robot_aplica
#define robot_estado ee_ski_robot_estado
#define robots_estallan ee_ski_robots_estallan
#define robots_paso ee_ski_robots_paso
#define camuflaje_paso ee_ski_camuflaje_paso
#define apunta_estallido ee_ski_apunta_estallido
#define mira_blancos ee_ski_mira_blancos
#define de_apoyo ee_ski_de_apoyo
#define ia_robot_que_falta ee_ski_ia_robot_que_falta
#define cuenta_robot ee_ski_cuenta_robot
#define aplica_poder ee_ski_aplica_poder
#define ia_diplomacia ee_ski_ia_diplomacia
#define civ_abarata ee_ski_civ_abarata
#define civ_cae ee_ski_civ_cae
#define civ_cambia_metal ee_ski_civ_cambia_metal
#define civ_camufla ee_ski_civ_camufla
#define civ_cuesta_abajo ee_ski_civ_cuesta_abajo
#define civ_empieza ee_ski_civ_empieza
#define civ_libera ee_ski_civ_libera
#define civ_oculta ee_ski_civ_oculta
#define civ_paso ee_ski_civ_paso
#define civ_tarda ee_ski_civ_tarda
#define civ_vista ee_ski_civ_vista
#define mejora_edificio ee_ski_mejora_edificio
#define mejora_si_lleno ee_ski_mejora_si_lleno
#define poderes_empieza ee_ski_poderes_empieza
#define poderes_estado_inicial ee_ski_poderes_estado_inicial
#define poderes_paso ee_ski_poderes_paso
#define prende ee_ski_prende
#define adaptacion_convierte ee_ski_adaptacion_convierte
#define adaptacion_roba ee_ski_adaptacion_roba
#define aplica_tech ee_ski_aplica_tech
#define sabotea ee_ski_sabotea
#define dispara ee_ski_dispara
#define tipo_icbm ee_ski_tipo_icbm
#define derriba_misiles ee_ski_derriba_misiles
#define reglas_de_poderes ee_ski_reglas_de_poderes
#define puede_pagar ee_ski_puede_pagar
#define paga ee_ski_paga
#define enemigo_mas_cercano ee_ski_enemigo_mas_cercano
#define armas_paso ee_ski_armas_paso
#define marcha_sin_fin ee_ski_marcha_sin_fin
#define llega_sin_fin ee_ski_llega_sin_fin
#define escolta_parado ee_ski_escolta_parado
#define por_explorar_desde ee_ski_por_explorar_desde
#define cierra_cola ee_ski_cierra_cola
#define cambia_de_tipo ee_ski_cambia_de_tipo
#define sale_del_edificio ee_ski_sale_del_edificio
#define guion_paso ee_ski_guion_paso
#define guion_libera ee_ski_guion_libera
#define guion_ocupa ee_ski_guion_ocupa
#define guion_recoge ee_ski_guion_recoge
#define guion_tecnologia ee_ski_guion_tecnologia
#define guion_envia ee_ski_guion_envia
#define obedece ee_ski_obedece
#define bonifica_clase ee_ski_bonifica_clase
#define pon_en_su_sitio ee_ski_pon_en_su_sitio

/* Celdas libres en las que se busca un sitio cuando el pedido no vale. */
#define EE_SK_RADIO_LIBRE 32
/* Robots, valores propios: lo que mas dano recibe quien esta ionizado y la parte de cada golpe
 * que para un escudo. */
#define EE_SK_PULSO_DANO 1.25f
#define EE_SK_ESCUDO_PARTE 0.5f
/* Segundos que tarda en verse quien deja de estar camuflado. */
#define EE_SK_CAMUFLAJE_DURA 0.5f
/* Hasta donde del borde del deposito cuenta la bonificacion, en celdas del juego: dos
 * casas, segun la guia. */
#define EE_SK_BONO_CERCA 4.0f
/* Hueco entre las unidades de una formacion, en celdas. */
#define EE_SK_FORMACION 0.9f

/* Celdas por segundo de una unidad con velocidad 1 en los datos, si vuela o navega. */
#define EE_SK_VELOCIDAD 6.0f

/* Lo que ha dado de si un paso. */
enum {
	EE_SK_PASO_NO,    /* no hay por donde seguir */
	EE_SK_PASO_SIGUE,
	EE_SK_PASO_LLEGA  /* esta todo lo cerca que se puede */
};

#define EE_SK_CUARTELES 7

/* skirmish.c */
extern const uint32_t cuarteles[EE_SK_CUARTELES];
uint32_t edificio_mejorado(uint32_t type_id);
int es_granero(uint32_t type_id);
int llega_a_fuente(const ee_sk_match *m, const ee_sk_entity *e, const ee_sk_source *s);
int tiene_capital(const ee_sk_match *m, int team);
int es_robot(const ee_sk_match *m, uint32_t type_id);
void acaba_marcha(ee_sk_entity *e);
void al_marco(const ee_sk_match *m, float x, float y, float *a, float *b);
void del_marco(const ee_sk_match *m, float a, float b, float *x, float *y);
int busca_sitio(const ee_sk_match *m, uint32_t type_id, int margen, int radio,
		const ee_sk_entity *quien, float *x, float *y);
int ciudadano_para(const ee_sk_match *m, int team, float x, float y);
int clase_de(const ee_sk_match *m, const ee_sk_entity *e);
int clase_apretada(int clase);
void derriba(ee_sk_entity *e);
float distancia(const ee_sk_match *m, const ee_sk_entity *e, int indice);
int estado_sitio(const ee_sk_match *m, uint32_t type_id, const ee_sk_footprint *h, int *estorbo);
uint32_t lado_huella(const ee_sk_match *m, uint32_t type_id);
float limita(float v, float maximo);
int llega_a_edificio(const ee_sk_match *m, const ee_sk_entity *e, int indice);
int mueve(ee_sk_match *m, ee_sk_entity *e, float tx, float ty, float speed, float dt);
int va_a_edificio(ee_sk_match *m, ee_sk_entity *e, int edificio, float speed, float dt);
void formacion(float x, float y, size_t i, size_t n, float hueco, float *gx, float *gy);
ee_sk_entity *quien_se_mueve(ee_sk_match *m, int team, const int *sel, size_t i);

size_t los_de_alrededor(ee_sk_match *m, int team, float x, float y, float radio, int **lista);
void dana(ee_sk_match *m, int indice, float cantidad);
/* `e`, que puede no ser de la partida, tira a `objetivo` con `attack` de dano por segundo. */
void dispara(ee_sk_match *m, ee_sk_entity *e, int objetivo, float attack, float dt);
float bono_vista(const ee_sk_match *m, int team, uint32_t type_id);
/* Lo investigado mas lo que suben sus puntos, por golpe. */
float bono_ataque(const ee_sk_match *m, int team, uint32_t type_id);
/* Lo que suben los puntos de su familia esa estadistica (EE_MEJORA_*), como parte de la de
 * los datos. */
float parte_mejorada(const ee_sk_match *m, int team, uint32_t type_id, int stat);
void calcula_ofertas(ee_sk_match *m, const ee_techtree_db *db);
int a_la_vista(const ee_sk_match *m, const ee_sk_entity *e, int indice);
int camina(ee_sk_match *m, ee_sk_entity *e, float x, float y, int edificio, int radio, int asalto,
		float paso);
int celdas_a_tiro(float range);
void gira(ee_sk_entity *e, float dx, float dy);
int poblacion_de(const ee_sk_match *m, uint32_t type_id);
void sigue_la_marcha(ee_sk_entity *e);
/* El golpe de una calamidad: no lo para nada. */
void dana_sin_moral(ee_sk_match *m, int indice, float cantidad);
/* La entidad pasa a ser de `team`, con la vida que tuviera en proporcion. */
void cambia_de_dueno(ee_sk_match *m, int indice, int team);
/* Si es un edificio terminado de los que cuentan para avanzar de epoca, uno mas para su dueno. */
void cuenta_para_la_epoca(ee_sk_match *m, const ee_sk_entity *e);
/* Lo que lo investigado suma a un religioso, a un templo o a una universidad. */
void mejora_religiosa(const ee_sk_match *m, int team, uint32_t type_id, ee_religion_mejora *out);

/* Pone en marcha la fila del arbol de un poder de civilizacion. */
void aplica_poder(ee_sk_match *m, int team, uint32_t tech_id);
/* Da por investigada esa tecnologia; con `convertir`, tambien cambia lo que ya hay. */
void aplica_tech(ee_sk_match *m, int team, uint32_t tech_id, int convertir);
/* Cambia las espadas y la caballeria del equipo por las de los cruzados, y sus mejoras; con
 * `convertir`, tambien las que ya tiene. */
void activa_cruzados(ee_sk_match *m, int team, int convertir);
void mejora_edificio(ee_sk_match *m, int indice, uint32_t type_id);
void mejora_si_lleno(ee_sk_match *m, int indice);
int puede_pagar(const ee_sk_match *m, int team, const float *cost);
void paga(ee_sk_match *m, int team, const float *cost);
/* El enemigo mas cercano al que puede dar, o -1. A mas de `libre` tiene que poder llegar. */
int enemigo_mas_cercano(const ee_sk_match *m, const ee_sk_entity *e, float alcance, float libre,
		int con_murallas, float *dist);
void armas_paso(ee_sk_match *m, float dt); /* skirmish-armas.c */
/* Escoltar y explorar (skirmish-escolta.c): el destino que le toca ahora; que hace al llegar a
 * el, 1 si era de esas; y si es un avion que escolta a otro que esta posado. */
void marcha_sin_fin(ee_sk_match *m, ee_sk_entity *e);
int llega_sin_fin(ee_sk_match *m, ee_sk_entity *e);
int escolta_parado(const ee_sk_match *m, const ee_sk_entity *e);
/* Devuelve todo lo encargado en ese edificio. */
void cierra_cola(ee_sk_match *m, int edificio);
/* Pasa a ser de otro tipo, con el dano que tuviera en proporcion. */
void cambia_de_tipo(ee_sk_match *m, int indice, uint32_t type_id);
/* Pone las reglas de lo que solo da un poder de civilizacion, si alguien lo tiene, y quita las
 * que ya no hacen falta. Hay que llamarla cuando cambian los poderes de alguien. */
void reglas_de_poderes(ee_sk_match *m);
/* Sale una unidad de ese edificio. 0 si no cabe nadie mas en la partida. */
int sale_del_edificio(ee_sk_match *m, int sitio, uint32_t type_id);
void sale_junto_a(ee_sk_match *m, int unidad, int sitio, int puesto, int n);
int evacua(ee_sk_match *m, int edificio, int se_pierde);
void recarga_teletransportador(ee_sk_entity *e, float dt);

/* skirmish-guion.c */
void guion_paso(ee_sk_match *m, float dt);
void guion_libera(ee_sk_match *m);
/* 1 si la entidad no puede hacer nada en este paso: congelada o de adorno. */
int guion_ocupa(ee_sk_match *m, ee_sk_entity *e);
/* El equipo ha llevado a su deposito esa cantidad de un recurso. */
void guion_recoge(ee_sk_match *m, int team, uint32_t recurso, float cuanto);
/* Y le ha mandado a otro esto. */
void guion_envia(ee_sk_match *m, int de, int para, int recurso, float cuanto);
/* EE_SG_TEC_* de esa tecnologia para el equipo, o 0. */
unsigned guion_tecnologia(const ee_sk_match *m, int team, uint32_t tech_id);
/* 1 si se le pueden dar ordenes: no esta congelada, ni es del guion cuando piensa la maquina. */
int obedece(const ee_sk_match *m, const ee_sk_entity *e);
/* Suma a los datos de esa clase, para un equipo: la vida, en partes de la suya; el ataque, por
 * golpe; la velocidad, en la unidad de los datos; vista y alcance, en celdas del juego. */
void bonifica_clase(ee_sk_match *m, int team, uint32_t type_id, float vida, float ataque,
		float velocidad, float vista, float alcance);
/* Deja a la unidad en una celda por la que pueda andar, cerca de donde esta. */
void pon_en_su_sitio(ee_sk_match *m, int indice);

/* skirmish-ia.c: hay que llamarla en cada paso; piensa una vez por segundo. */
void ia_piensa(ee_sk_match *m, int team, float dt);

/* Lo que llevan los poderes de cada jugador (src/skirmish-poderes.c). Se guarda entero. */
typedef struct {
	float precio[7]; /* mercado: oro por cien unidades de cada recurso */
	/* Adaptacion: un bit por poder robado, EE_SK_BIT_PODER; cuantas cosas ha
	 * robado y cual fue la ultima */
	uint32_t robados, robos, robo;
} ee_sk_poderes_de;

/* skirmish-maravillas.c */
/* Las reglas de las maravillas; `n` recibe cuantas son. */
const ee_sk_rule *reglas_maravillas(size_t *n);
/* Mira cuales estan en pie y el reloj de la victoria. */
void maravillas_paso(ee_sk_match *m, float dt);
/* Lo que cambian los Coliseos el tope de poblacion `tope` del equipo. */
int maravilla_poblacion(const ee_sk_match *m, int team, int tope);
/* Un sacerdote de `team` acaba de convertir a alguien en (x, y): con la de Babilonia, tambien a
 * los de su lado. `puede` dice si se puede convertir a esa entidad. */
void maravilla_convierte(ee_sk_match *m, const ee_sk_entity *e, float x, float y,
		int (*puede)(const ee_sk_match *m, const ee_sk_entity *e, int victima));
/* La maravilla de un enemigo que esta a punto de ganar con ellas. */
int maravilla_a_punto(const ee_sk_match *m, int team, const ee_sk_entity *o);
/* ia-maravillas.c: encarga los heroes y levanta las maravillas del rival. */
void ia_maravillas(ee_sk_match *m, int team, int soldados, int en_obras, int defensa);
/* 1 si a algun rival le corre el reloj de la victoria. */
int ia_con_prisa(const ee_sk_match *m, int team);
void pone_al_dia_la_vida(ee_sk_match *m, int team);

/* skirmish-civ.c. Sin civilizacion no cambian nada. */
typedef struct {
	int tiene;
	ee_civ civ;
	ee_civ_suma jugador, *objeto; /* `objeto`, por ID */
	size_t n;
	uint32_t caidos, esclavos; /* ciudadanos enemigos sin cobrar, y los que han dado */
	ee_sk_poderes_de poderes;
} ee_sk_civ_de;
struct ee_sk_civs {
	const ee_civ_db *db;
	ee_sk_civ_de de[EE_SK_TEAMS];
};
/* Una vez por segundo y jugador automatico: rompe o propone lo que le convenga. */
void ia_diplomacia(ee_sk_match *m, int team, const ee_caracter *c);
void civ_libera(ee_sk_match *m);
void civ_empieza(ee_sk_match *m);
void civ_paso(ee_sk_match *m);
void civ_abarata(const ee_sk_match *m, int team, uint32_t type_id, float cost[7]);
float civ_tarda(const ee_sk_match *m, int team, uint32_t type_id, float segundos);
/* Despues de pagar: lo que falta de oro o de hierro sale del otro. */
void civ_cambia_metal(ee_sk_match *m, int team);
/* Por cuanto se multiplica el golpe de `e` a `o` por estar mas alto. */
float civ_cuesta_abajo(const ee_sk_match *m, const ee_sk_entity *e, const ee_sk_entity *o);
/* Han matado o derribado a `e`. */
void civ_cae(ee_sk_match *m, const ee_sk_entity *e);
/* Celdas del juego que ve de mas. */
float civ_vista(const ee_sk_match *m, int team, uint32_t type_id);
int civ_oculta(const ee_sk_match *m, const ee_sk_entity *e);
void civ_camufla(ee_sk_match *m, float dt);

#define EE_SK_BIT_PODER(numero) (1u << ((numero) - 38u))
/* skirmish-poderes.c. Sin el poder no cambian nada. */
/* 1 si los sacerdotes de `team` convierten un edificio asi sin la tecnologia que hace falta. */
int adaptacion_convierte(const ee_sk_match *m, int team, uint32_t type_id);
/* `indice` acaba de pasar a otro dueno; antes era de `antes`. */
void adaptacion_roba(ee_sk_match *m, int indice, int antes);
void poderes_estado_inicial(ee_sk_poderes_de *p);
void poderes_empieza(ee_sk_match *m);
void poderes_paso(ee_sk_match *m, float dt);
/* `e` tira a `objetivo`: si es de los de las flechas ardientes, lo incendia. */
void prende(ee_sk_match *m, ee_sk_entity *e, int objetivo);
/* Un paso de quien esta en EE_SK_SABOTAGE. */
void sabotea(ee_sk_match *m, ee_sk_entity *e, float speed, float dt);
/* 1 si esa base tiene un misil listo, y como es en `t`, que puede ser NULL. */
int tipo_icbm(const ee_sk_match *m, const ee_sk_entity *e, ee_misil_tipo *t);
/* Las baterias antimisiles tiran a los enemigos que pasan a su alcance. */
void derriba_misiles(ee_sk_match *m);

/* skirmish-religion.c */
struct ee_sk_religion {
	const ee_religion_db *db;
	ee_calamidades cal;
	ee_zonas zonas;        /* todas; las de este paso si de_paso es m->ticks */
	unsigned long de_paso;
	ee_zonas vistas;       /* las que conoce quien pregunta */
	ee_cal_blanco *blancos;
	size_t caben_blancos;
	ee_sk_convertido convertidos[EE_SK_CONVERTIDOS];
	unsigned n_convertidos;
	/* Furias que han caido en este paso y aun no han estallado */
	struct {
		int team;
		float x, y;
	} *estallan;
	size_t n_estallan, caben_estallan;
};
/* Es de los que acumulan poder: religiosos y robots con habilidades. */
int con_poder(const ee_sk_match *m, uint32_t type_id);
const ee_cal_blanco *mira_blancos(const ee_sk_match *m);
int es_religioso(const ee_sk_match *m, uint32_t type_id);
/* Un soldado que convierte: pelea como los demas y solo predica si se le manda. */
int es_cruzado(const ee_sk_match *m, uint32_t type_id);
/* Vuelve a empezar sin ninguna calamidad. */
void religion_empieza(ee_sk_match *m);
void religion_libera(ee_sk_match *m);
/* Lo que hace un sacerdote o un profeta. 1 si ya esta todo hecho en este paso. */
int predica(ee_sk_match *m, ee_sk_entity *e, float speed, float range, float dt);
/* Lo mismo para una torre de sacerdotes, que no se mueve: a uno cada vez, y a su alcance. */
void predica_torre(ee_sk_match *m, ee_sk_entity *e, float range, float dt);
/* Recarga el poder y pasa el tiempo de las calamidades. */
void religion_paso(ee_sk_match *m, float dt);

/* skirmish-robots.c */
/* Lo que ee_calamidades_puede no sabe mirar: `estado` si se puede, o por que no. */
int robot_estado(const ee_sk_match *m, const ee_sk_entity *e, int tipo, int blanco, float x,
		float y, int estado);
/* Hace lo que hacen las habilidades que ocurren de golpe. */
void robot_aplica(ee_sk_match *m, ee_sk_entity *e, int tipo, int blanco, float x, float y);
/* Pasa el tiempo de escudos, pulsos y saltos. */
void robots_paso(ee_sk_match *m, float dt);
/* Una Furia ha caido: estallara al final del paso. */
void apunta_estallido(ee_sk_match *m, const ee_sk_entity *e);
void robots_estallan(ee_sk_match *m);
/* Quien esta cerca de un Poseidon suyo. Solo hace falta si hay niebla u ocultos. */
void camuflaje_paso(ee_sk_match *m, float dt);
void ia_robots(ee_sk_match *m, int team);
/* 1 si no pelea: los religiosos y los robots sin ataque. Al rival no le cuentan como soldados
 * y van detras de ellos. */
int de_apoyo(const ee_sk_match *m, uint32_t type_id);
/* Apolo, Hades y Poseidon: cuantos quiere el rival y el siguiente que le falta, o 0. */
#define EE_SK_ROBOTS_APOYO 3
#define EE_SK_SOLDADOS_POR_ROBOT 12
void cuenta_robot(uint32_t type_id, int *hay);
uint32_t ia_robot_que_falta(const ee_sk_match *m, int team, const int *hay, int soldados);
/* Manda a los religiosos y a los robots de apoyo del rival. */
void ia_predica(ee_sk_match *m, int team);

/* skirmish-niebla.c */
struct ee_sk_niebla {
	ee_vision vision;
	ee_recuerdos recuerdos;
	int modo;
	/* la epoca que cada equipo le ha visto a cada otro: la de sus edificios */
	unsigned epoca_vista[EE_SK_TEAMS][EE_SK_TEAMS];
	/* ee_sk_view_begin: las entidades de verdad y la copia que se ensena */
	int en_vista;
	ee_sk_entity *reales, *copia;
	size_t n_reales, caben;
	int *recuerdo_de;
	unsigned epocas[EE_SK_TEAMS];
};
/* 1 si `b` es un enemigo de `a` que cuenta: a lo que deja un eliminado solo se le ataca
 * cuando se ordena. */
int es_rival(const ee_sk_match *m, int a, int b);
/* Los aliados ven lo mismo. */
void comparte_vista(const ee_sk_match *m, ee_vision *v);
void niebla_paso(ee_sk_match *m, float dt);
void niebla_libera(ee_sk_match *m);
void misiles_paso(ee_sk_match *m, float dt);
/* `e` lanza contra (x, y) si puede; devuelve EE_MISIL_*. */
int lanza_a(ee_sk_match *m, ee_sk_entity *e, float x, float y, int a_objetivo);
/* `e` ha atacado a `atacado` (un equipo, o -1): si estaba oculto, se le ve un rato. */
void delata(ee_sk_match *m, ee_sk_entity *e, int atacado);
/* El que atacaba ha dejado de ver a su objetivo: va hasta donde estaba. 0 si ya esta alli. */
int pierde_de_vista(ee_sk_match *m, ee_sk_entity *e);
/* 1 si el equipo sabe que `o` esta ahi: lo ve o es un edificio que recuerda. */
int lo_conoce(const ee_sk_match *m, int team, const ee_sk_entity *o);
/* A donde mandar a explorar a `e`; devuelve lo que ee_vision_por_explorar. */
int por_explorar(const ee_sk_match *m, const ee_sk_entity *e, float *x, float *y);
/* Lo mismo, lo mas cercano a (x0, y0). */
int por_explorar_desde(const ee_sk_match *m, const ee_sk_entity *e, float x0, float y0, float *x,
		float *y);
/* Lo mismo desde (x0, y0) y por donde pase esa clase: en esa zona o, con `otra`, en las demas. */
int por_explorar_en(const ee_sk_match *m, int team, int clase, int zona, int otra, float x0,
		float y0, float *x, float *y);
/* El punto del mapa opuesto a su capital: por ahi se empieza a buscar al enemigo, como haria
 * cualquiera. */
void enfrente(const ee_sk_match *m, int team, float *x, float *y);
/* A donde mandar a `e` a buscar al enemigo: primero enfrente y luego lo que tenga cerca. */
int por_buscar(const ee_sk_match *m, const ee_sk_entity *e, float *x, float *y);
/* Manda al explorador del rival. */
void ia_explora(ee_sk_match *m, int team, int aislado);

/* skirmish-mar.c */
void lleva_a_bordo(ee_sk_match *m, ee_sk_entity *e);
void hunde_pasajeros(ee_sk_match *m, int transporte);
void sube_a_bordo(ee_sk_match *m, ee_sk_entity *e, float speed, float dt);
void desembarca(ee_sk_match *m, ee_sk_entity *e, float speed, float dt);
void comercia(ee_sk_match *m, ee_sk_entity *e, float speed, float dt);
int celda_en(const ee_sk_match *m, float x, float y);
int la_mas_cercana(const ee_sk_match *m, int clase, int zona, int radio, float x, float y,
		float *cx, float *cy);

/* ia-mar.c */
typedef struct {
	int aislado;       /* 1 si a la capital enemiga solo se llega por mar */
	int busca;         /* 1 si no sabe de nadie y lo busca al otro lado */
	float hacia_x, hacia_y; /* `objetivo` o, si se le busca, donde podria estar */
	int objetivo;      /* a por que edificio se va, o -1 */
	int primero;       /* su primer puerto terminado, o -1 */
	int terminados;    /* puertos */
	int aliados;       /* puertos de aliados con los que puede comerciar */
	int pesca;         /* bancos cerca del primero */
	int mercantes, transportes, pesqueros, guerra, en_cola; /* con los de la cola */
	int fuera;         /* soldados al otro lado o a bordo, si esta aislado */
	int cruza;         /* 1 si hay playa donde desembarcar */
	int varados, tierra; /* soldados que ya no tienen a quien atacar en esa otra tierra */
	int quiere_puerto; /* 1 si quiere otro, en (x, y) */
	float x, y;
	uint32_t barco;    /* el siguiente que quiere, o 0 */
	int de_guerra;     /* 1 si ese es para pelear */
} marina_ia;
/* Que quiere: `falta` son los recursos del mapa de los que no tiene de donde sacar, y `guia`
 * un ciudadano para saber a donde llegan. */
/* El edificio de los barcos del rival: el puerto o, en el espacio, su muelle. */
uint32_t ia_muelle(const ee_sk_match *m);
void ia_mar_mira(ee_sk_match *m, int team, const int *falta, int oleada, int guia, marina_ia *v);
/* Da las ordenes a los barcos y embarca a los soldados cuando hay una oleada. */
void ia_mar_actua(ee_sk_match *m, int team, const marina_ia *v, const int *falta, int en_casa,
		int oleada);

/* Los recursos del mapa por zonas (src/fuentes.c). Las listas van de menor a mayor. */
typedef struct ee_sk_fuentes {
	size_t n;                 /* las que habia al montarlo; las demas, a la cola */
	uint32_t ancho_mapa, alto_mapa;
	int ancho, alto;          /* en casillas */
	float medio;              /* lo que mas ocupa una: la suma de sus dos medios lados */
	uint32_t *desde;          /* donde empieza cada casilla en `ids` */
	int *ids;
	int *peces, *otros;       /* los bancos; lo que no es pesca ni madera */
	int *sueltas;             /* las granjas, que cambian de sitio */
	size_t n_peces, n_otros, n_sueltas;
} ee_sk_fuentes;
/* Repaso de las que puede haber entre dos esquinas, sin orden y con alguna de fuera. */
typedef struct {
	const ee_sk_match *m;
	size_t k, fin, suelta;
	int x0, x1, y, y1, con_casillas, con_sueltas;
} fuentes_zona;
void fuentes_al_dia(ee_sk_match *m);
void fuentes_libera(ee_sk_match *m);
float fuentes_medio(const ee_sk_match *m);
fuentes_zona fuentes_en(const ee_sk_match *m, float x0, float y0, float x1, float y1);
/* La siguiente, o -1 si no quedan. */
int fuentes_sigue(fuentes_zona *z);

#endif /* EE_SKIRMISH_INTERNO_H */
