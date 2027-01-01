/* SPDX-License-Identifier: GPL-3.0-only */
/* ee-play: prototipo interactivo de control sobre escenarios reales. */
#define _POSIX_C_SOURCE 200809L
#include "ee-play-efectos.h"
#include "ee-play-ejercito.h"
#include "ee-play-sonido.h"
#include "ee-play-musica.h"
#include "ee-play-escena.h"
#include "ee-play-niebla.h"
#include "ee-play-nuclear.h"
#include "ee-play-hud.h"
#include "ee-play-banco.h"
#include "ee-play-campana.h"
#include "ee-play-misiones.h"
#include "ee-play-gpu.h"
#include "ee/campana.h"
#include "ee/gpu.h"
#include "ee-play-poderes.h"
#include "ee-play-punteros.h"
#include "ee-play-religion.h"
#include "ee-play-maravillas.h"
#include "ee-play-menu.h"
#include "ee-play-civs.h"
#include "ee-play-partidas.h"
#include "ee-play-red.h"
#include "ee-play-tactil.h"
#include "ee-play-translucidos.h"
#include "ee/cem.h"
#include "ee/economy.h"
#include "ee/ee.h"
#include "ee/graphics.h"
#include "ee/hilos.h"
#include "ee/img.h"
#include "ee/render.h"
#include "ee/scn.h"
#include "ee/skirmish.h"
#include "ee/ssa.h"
#include "ee/sst.h"
#include "ee/techtree.h"
#include "ee/terrain.h"
#include "ee/tga.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <time.h>

static void usage(void)
{
	fprintf(stderr,
		"uso: ee-play [--check] ARCHIVO.ssa RUTA.scn [opciones]\n"
		"     ee-play [--check] RUTA.scn [opciones]\n"
		"     ee-play --economy-check data.ssa\n"
		"     ee-play [--check] --menu CARPETA [opciones] (menu; CARPETA contiene el juego o su Data)\n"
		"opciones tras la ruta: --assets data.ssa --also base-data.ssa, --epoch N (1..15, o mapa),\n"
		"                       --rate-scale K (ritmo de recoleccion; 1000 = el del juego),\n"
		"                       --epoca-final N (de ahi no pasa nadie),\n"
		"                       --maravillas N (1 a 6: tambien se gana con tantas en pie),\n"
		"                       --maravillas-minutos N (1 a 60: cuanto hay que aguantarlas; 10),\n"
		"                       --jugadores N (2 a 8), --bandos 1122 (0, por libre) y --tipos 0123 (uno por\n"
		"                       jugador), --giro N (la semilla del mapa: donde sale cada uno),\n"
		"                       --civs \"A,B\" (la civilizacion de cada jugador por su nombre en los\n"
		"                       datos; nada, sin ninguna; ?, al azar),\n"
		"                       --alianzas-libres (se pueden cambiar durante la partida; F6),\n"
		"                       --armas-portaaviones (regla extra: cuatro huecos por barco),\n"
		"                       --limite-unidades N (20 a 9000 en todo el mapa, a partes iguales; 500),\n"
		"                       --exploracion M (por-explorar: negro hasta que se ve y niebla\n"
		"                       despues; explorado: solo niebla; visible: sin niebla, con los\n"
		"                       submarinos ocultos; sin esta opcion se ve todo),\n"
		"                       --mejoras M (de las unidades; equilibradas: 20 puntos, precio que\n"
		"                       crece y 15 s; clasicas: 10, precio fijo y al momento),\n"
		"                       --sin-sombras y --sin-suavizado (en equipos lentos),\n"
		"                       --ventana normal, sin-bordes o completa (Alt+Intro la cambia),\n"
		"                       --fichas alt, siempre o nunca (cuando sale la descripcion),\n"
		"                       --bordes no, lento, normal o rapido (mover la camara con el raton),\n"
		"                       --terreno-plano, --sin-sonido,\n"
		"                       --gpu o --software (con que se dibuja; sin elegir, la GPU si la hay)\n"
		"                       --musica CARPETA (los .mp3 de fondo; con --menu, la carpeta Musica del juego),\n"
		"                       --sonido-wav F (con --captura: lo que sonaria, a un .wav),\n"
		"                       --frames N, --shot PNG, --escaramuza, --sin-modelos\n"
		"                       --centro X,Y --distancia K (camara inicial)\n"
		"                       --escaramuza --captura PNG [--pasos N] (fotograma sin ventana)\n"
		"                       --estallido N (con --captura: una bomba atomica en el centro, que cayo\n"
		"                       hace N decimas)\n"
		"                       --banco N [--banco-unidades N] (con --captura: mide N fotogramas,\n"
		"                       con tantos soldados peleando en el centro; docs/RENDIMIENTO.md)\n"
		"                       --seleccion N (deja seleccionada la entidad N del equipo 0 en la captura)\n"
		"                       --con ID,ID (objetos propios que se anaden junto a la capital)\n"
		"                       --teclas T (teclas que se pulsan antes de la captura; un punto\n"
		"                       deja pasar un segundo y : es la tecla del punto; @ y $ son un clic izquierdo y derecho, y\n"
		"                       # pone Ctrl a la que sigue),\n"
		"                       --raton X,Y (raton de la captura) y --arrastra X,Y (desde ahi,\n"
		"                       con el boton izquierdo apretado)\n"
		"                       --tamano ANCHOxALTO (de la ventana o la captura; 1100x760)\n"
		"                       --escala-unidad K (proporcion de las unidades; 0,5 por defecto)\n"
		"                       CAMPANA.ssa --mision N [--dificultad facil, media o dificil] (la mision N de\n"
		"                       esa campana, con su guion; en --teclas, & abre los objetivos)\n"
		"                       --menu CARPETA --pantalla P --captura PNG (P: inicio, partida, opciones,\n"
		"                       juego, pausa, guardar, cargar, victoria, derrota, civilizaciones,\n"
		"                       civilizacion-nueva o civilizacion-copia; en --teclas, ^ _ < > son las flechas,\n"
		"                       ! Intro, ~ Esc, | Tab, { F5, } F9, %% F4, & F1 y @ un clic en --raton)\n"
		"                       --menu CARPETA --partidas CARPETA (donde se guardan)\n"
		"                       --menu CARPETA --mapa TEXTO (deja elegido el escenario que lo lleve en el\n"
		"                       nombre)\n"
		"                       --menu CARPETA --red-nombre N --red-puerto P --red-puerto-busca P (para\n"
		"                       jugar en red local; --red-escucha IP y --red-busca-en IP limitan por donde;\n"
		"                       --red-crea y --red-entra IP:PUERTO juegan solos sin ventana: docs/LAN.md;\n"
		"                       --red-relay URL, para jugar por internet: docs/RELAY.md)\n"
		"controles: clic izquierdo selecciona (arrastrando, un recuadro; doble, todas las\n"
		"           del mismo tipo que se ven), A selecciona todos, clic derecho mueve/recolecta,\n"
		"           flechas desplazan, rueda acerca/aleja, RePag/AvPag cambia epoca, R reinicia\n"
		"           --assets data.ssa activa los datos y reglas de recursos\n"
		"           con --assets se dibujan con su modelo y textura los recursos, la vegetacion,\n"
		"           la decoracion, los edificios y las unidades (dbgraphics.dat); --sin-modelos\n"
		"           vuelve a los marcadores de color\n"
		"           con --assets el terreno lleva las texturas del juego y agua; --terreno-plano\n"
		"           lo deja en un color (--terrain-textures ademas suaviza las de los modelos)\n"
		"           --escaramuza juega una partida propia con unidades reales y rival automatico\n"
		"           en la escaramuza, cada edificio tiene su cola: sin ninguno seleccionado, la\n"
		"           tarjeta ensena los que entrenan (clic elige uno; doble clic, el siguiente)\n"
		"           y con uno, clic en la tarjeta le encarga una unidad, y tambien\n"
		"           las teclas 1-0 con un edificio que entrene seleccionado; Ctrl+cifra guarda\n"
		"           un grupo, y su cifra es entonces suya: lo selecciona y lleva alli la camara,\n"
		"           Z X C V B G J T N M S K F L O U , . ', la enie (o ;) y la cedilla (o \\) eligen edificio,\n"
		"           con un profeta, Z X C V B N eligen calamidad, Tab o RePag/AvPag pasan la\n"
		"           pagina de la tarjeta, E empieza a avanzar de epoca, I abre la investigacion,\n"
		"           D elige el siguiente ciudadano parado, Espacio va a lo seleccionado\n"
		"           y, sin nada, al ultimo ataque,\n"
		"           clic derecho en el minimapa manda alli lo seleccionado,\n"
		"           W y clic, o Ctrl y clic derecho, avanzan atacando, Y y clic patrullan,\n"
		"           S y clic en una unidad la escoltan, F explora,\n"
		"           Supr cancela la obra o lo ultimo de la cola y devuelve recursos,\n"
		"           en el mar: clic derecho en un transporte propio sube a los elegidos; con uno\n"
		"           cargado, clic derecho en tierra (o B, alli mismo) los desembarca; con un\n"
		"           mercante, clic derecho en otro puerto propio abre la ruta y Z X C V N eligen\n"
		"           comida, madera, piedra, oro o hierro; con un portaaviones, las cifras\n"
		"           encargan aviones y B pasa la seleccion a los suyos,\n"
		"           con un submarino nuclear o una base de misiles, L y clic lanzan uno,\n"
		"           los poderes de civilizacion: con un mercado, Z X C V compran y B N M , venden\n"
		"           comida, madera, piedra y hierro; F, fanatismo; S y clic, sabotear; con los\n"
		"           cruzados, C y clic convierten; la enie, fabricacion inmediata; F7, alistar\n"
		"           ciudadanos u ocultar la zona del Capitolio,\n"
		"           R reinicia la partida; clic o arrastre en el minimapa mueven la camara\n");
	exit(2);
}

int carga_economia(const char *path, ee_economy_db *db, char *error, size_t n_error)
{
	ee_ssa archive;
	int rc = 0;

	if (ee_ssa_open(&archive, path) != 0) {
		snprintf(error, n_error, "no se pudo abrir la base de datos '%s'", path);
		return -1;
	}
	if (ee_economy_load(&archive, db) != 0) {
		snprintf(error, n_error, "dbobjects.dat/dbtechtree.dat no reconocidos en '%s'", path);
		rc = -1;
	}
	ee_ssa_close(&archive);
	return rc;
}

/* Arbol tecnologico real (db/dbtechtree.dat). Si no se puede cargar, la
 * escaramuza se queda con los costes y tiempos provisionales. */
static void carga_arbol(const char *path, ee_techtree_db *db, int *ok)
{
	ee_ssa archive;

	*ok = 0;
	if (ee_ssa_open(&archive, path) != 0)
		return;
	if (ee_techtree_load(&archive, db) == 0)
		*ok = 1;
	ee_ssa_close(&archive);
}

/* Recorre las instancias del bloque mundo: las que son fuentes de recurso van
 * a `resources` (las usan las reglas) y todas, recursos o decoracion, van a
 * `objects` (las usa el dibujo). */
static int carga_fuentes(play_game *g)
{
	ee_scn_object_placement *placements = NULL;
	size_t n_placements = 0, i, capacity = 0, cap_objects = 0;
	int rc = -1;

	if (ee_scn_get_map_objects(&g->scenario, &placements, &n_placements) != 0)
		return -1;
	for (i = 0; i < n_placements; i++) {
		const ee_economy_object *object = ee_economy_get(&g->economy, placements[i].object_id);
		int es_recurso, indice = -1;
		float x, y, cantidad;

		if (!object)
			continue;
		/* de lo que no es de nadie, de momento solo los peces: los animales se mueven y lo
		 * demas es ambiente o marcas del editor */
		if (placements[i].owner_raw == EE_SCN_OWNER_NEUTRAL && object->id != EE_FISH_ID)
			continue;
		es_recurso = object->resource_type >= EE_RESOURCE_FOOD &&
			object->resource_type <= EE_RESOURCE_IRON && object->resource_amount > 0.0f &&
			placements[i].subtype_raw > 0;
		cantidad = g->mision ? (float)placements[i].subtype_raw : object->resource_amount;
		/* el objeto esta en el centro de su celda del rombo del juego */
		ee_scn_world_to_cell(&g->terrain, (float)placements[i].x_raw + 0.5f,
			(float)placements[i].y_raw + 0.5f, &x, &y);
		if (x < 0.0f || y < 0.0f || x >= (float)g->terrain.width ||
			y >= (float)g->terrain.height)
			continue;
		if (es_recurso) {
			play_resource *grown;

			if (g->n_resources == EE_PLAY_MAX_OBJECTS)
				goto done;
			if (g->n_resources == capacity) {
				size_t next = capacity ? capacity * 2 : 64;
				if (next > EE_PLAY_MAX_OBJECTS)
					next = EE_PLAY_MAX_OBJECTS;
				grown = (play_resource *)realloc(g->resources, next * sizeof *g->resources);
				if (!grown)
					goto done;
				g->resources = grown;
				capacity = next;
			}
			g->resources[g->n_resources].object_id = object->id;
			g->resources[g->n_resources].resource_type = object->resource_type;
			g->resources[g->n_resources].x = x;
			g->resources[g->n_resources].y = y;
			g->resources[g->n_resources].initial = cantidad;
			g->resources[g->n_resources].remaining = cantidad;
			indice = (int)g->n_resources;
			g->n_resources++;
		}
		if (g->n_objects == EE_PLAY_MAX_OBJECTS)
			continue;
		if (g->n_objects == cap_objects) {
			size_t next = cap_objects ? cap_objects * 2 : 256;
			play_object *grown;

			if (next > EE_PLAY_MAX_OBJECTS)
				next = EE_PLAY_MAX_OBJECTS;
			grown = (play_object *)realloc(g->objects, next * sizeof *g->objects);
			if (!grown)
				goto done;
			g->objects = grown;
			cap_objects = next;
		}
		g->objects[g->n_objects].object_id = object->id;
		g->objects[g->n_objects].x = x;
		g->objects[g->n_objects].y = y;
		g->objects[g->n_objects].resource = indice;
		g->n_objects++;
	}
	rc = 0;

done:
	free(placements);
	return rc;
}

/* ------------------------------------------------------------- escaramuza */

/* Crea en la partida las unidades y edificios reales del escenario, cada uno del jugador
 * que diga g->reparto. Escribe en `por_equipo` cuantos se han creado de cada equipo. */
static size_t carga_objetos_escenario(play_game *g, size_t por_equipo[EE_SK_TEAMS])
{
	ee_scn_player_object *objects = NULL;
	size_t n_objects = 0, i, creados = 0;

	if (!g->reparto.n || ee_scn_get_player_objects(&g->scenario, &objects, &n_objects) != 0)
		return 0;
	for (i = 0; i < n_objects; i++) {
		const ee_scn_player_object *o = &objects[i];
		const ee_economy_object *object = g->has_economy ?
			ee_economy_get(&g->economy, o->object_id) : NULL;
		int team = o->player <= EE_SCN_MAX_PLAYERS ? g->reparto.sitio[o->player] : -1;
		/* campo +428 de dbobjects.dat: 0 en los objetos estaticos */
		int estatico = object ? object->population == 0 : 0;
		float x, y;
		int indice;

		if (team < 0)
			continue;
		ee_scn_world_to_cell(&g->terrain, o->x, o->y, &x, &y);
		if (x < 0.0f || y < 0.0f || x > (float)g->terrain.width ||
			y > (float)g->terrain.height)
			continue;
		indice = ee_sk_spawn_object(&g->skirmish, o->object_id, team, x, y, estatico);
		if (indice < 0)
			continue;
		creados++;
		por_equipo[team]++;
		if (o->object_id == EE_SK_CAPITAL_ID)
			g->skirmish.capital[team] = indice;
		if (object && object->air) {
			/* los aviones posados en su aeropuerto traen la z del suelo */
			float z = o->z - altura_xy(&g->terrain, x, y);

			g->skirmish.entities[indice].altura = object->air == EE_AIR_HOVER ||
				z > 0.5f * object->altitude ? object->altitude : 0.0f;
		}
		{
			/* el frente del modelo es +Y: la direccion es la segunda columna de
			 * la rotacion, pasada del marco del juego a la rejilla */
			float dx = o->rot[1], dy = o->rot[4];
			float cx = (dx + dy) * 0.5f, cy = (dy - dx) * 0.5f;
			float norma = sqrtf(cx * cx + cy * cy);

			if (norma > 0.001f) {
				g->skirmish.entities[indice].dir_x = cx / norma;
				g->skirmish.entities[indice].dir_y = cy / norma;
			}
		}
	}
	free(objects);
	return creados;
}

float relieve(const void *datos, float x, float y)
{
	return ee_scn_height_at((const ee_scn_terrain *)datos, x, y);
}

/* Agua, espacio o tierra en ese punto, para los caminos. */
int suelo_del_mapa(const void *datos, float x, float y)
{
	const ee_scn_terrain *t = datos;
	int ok = 0;

	if (ee_scn_type_id(ee_scn_type_at(t, x, y, &ok)) == EE_PLAY_TIPO_ESPACIO && ok)
		return EE_SK_SUELO_ESPACIO;
	if (relieve(datos, x, y) < -EE_PLAY_ORILLA)
		return EE_SK_SUELO_AGUA;
	return ee_scn_type_at(t, x, y, &ok) & EE_SCN_CORTA ? EE_SK_SUELO_RISCO : EE_SK_SUELO_TIERRA;
}

int jugadores_del_mapa(const play_game *g)
{
	/* las partidas guardadas antes de repartirlos tienen dos, traiga los que traiga el mapa */
	return g->reparto.con_bandos && g->reparto.n == g->skirmish.n_jugadores;
}

void nombre_de_jugador(const play_game *g, int team, char *destino, size_t n)
{
	const ee_escenario_reparto *r = &g->reparto;
	int k, iguales = 0;

	if (g->en_red && team >= 0 && team < EE_SK_TEAMS && g->nombre_red[team][0]) {
		snprintf(destino, n, "%s", g->nombre_red[team]);
		return;
	}
	if (!jugadores_del_mapa(g) || team < 0 || team >= r->n || !r->nombre[team][0]) {
		snprintf(destino, n, "Jugador %d", team + 1);
		return;
	}
	for (k = 0; k < r->n; k++)
		iguales += !strcmp(r->nombre[k], r->nombre[team]);
	if (iguales > 1) /* seis "Fuerzas rebeldes" en el mismo mapa */
		snprintf(destino, n, "%s (%d)", r->nombre[team], team + 1);
	else
		snprintf(destino, n, "%s", r->nombre[team]);
}

uint32_t color_de_equipo(const play_game *g, int team)
{
	if ((g->skirmish.n_jugadores <= 2 && !jugadores_del_mapa(g) && !g->en_red) || team < 0 ||
		team >= EE_COLORES_JUGADORES)
		return team == 0 ? 0x4a9bf5u : 0xe8503fu;
	return g->colores.color[team];
}

int mi_equipo;

/* La partida vacia, con el terreno y las tablas del juego. */
static void inicia_partida(play_game *g)
{
	g->resto_ms = 0;
	ee_sk_free(&g->skirmish);
	ee_sk_init(&g->skirmish, g->has_economy ? &g->economy : NULL,
		(float)g->terrain.width, (float)g->terrain.height, g->rate_scale);
	if (g->limite_unidades > 0)
		g->skirmish.unit_limit = g->limite_unidades;
	g->skirmish.relieve = relieve;
	g->skirmish.relieve_datos = &g->terrain;
	ee_sk_set_ground(&g->skirmish, suelo_del_mapa, &g->terrain);
	if (g->assets_open)
		(void)ee_sk_set_stealth(&g->skirmish, &g->assets);
	if (g->has_religion)
		(void)ee_sk_set_religion(&g->skirmish, &g->religion);
	if (g->has_techtree)
		ee_sk_set_techtree(&g->skirmish, &g->techtree);
	if (g->assets_open)
		(void)ee_variante_carga(&g->assets, EE_VARIANTE_NORMAL, &g->skirmish.variante);
}

/* Lo ultimo, con la partida ya puesta: la pantalla no recuerda nada de la anterior. */
static void estrena_partida(play_game *g)
{
	niebla_prepara(g);
	hud_olvida_minimapa();
	g->recuadro = EE_PLAY_RECUADRO_NO;
	g->clic_en = -1;
	g->recurso_en = g->ajeno_en = -1;
	g->parado_en = -1;
	g->edificio_en = -1;
	g->golpes = 0;
	g->rutas_cortadas = 0;
	g->ataque_ms = g->alarma_ms = g->maravilla_ms = 0;
	translucidos_libera(); /* el desvanecido de la partida anterior */
	religion_olvida(g);
	poderes_olvida(g);
}

/* Lo que trae el escenario de una mision, tal cual, y su guion. */
static void prepara_mision(play_game *g)
{
	ee_colores paleta;

	inicia_partida(g);
	if (campana_reparte(g) != 0 || campana_pon(g) != 0)
		ee_warn("no se ha podido poner la mision como la trae el escenario");
	ee_colores_propios(&g->colores);
	if (g->assets_open)
		(void)ee_colores_carga(&g->assets, &g->colores);
	paleta = g->colores;
	ee_escenario_colores(&g->reparto, &paleta, &g->colores);
	if (ee_sk_mundo(&g->skirmish) >= 0)
		g->colores.color[ee_sk_mundo(&g->skirmish)] = 0x9a9a92u;
	modelos_colores(g);
	niebla_elige(EE_SK_MAPA_POR_EXPLORAR);
	estrena_partida(g);
	campana_empieza(g);
}

/* Prepara la partida propia: fuentes reales del escenario y, si `con_escenario`,
 * las unidades y edificios reales de cada jugador, que son los que trae el mapa con sus
 * alianzas; los equipos que el escenario no trae empiezan con la capital y los ciudadanos provisionales. */
void prepara_escaramuza(play_game *g, int con_escenario)
{
	size_t i, por_equipo[EE_SK_TEAMS] = { 0 };
	const int *bando = g->bando;
	int team, jugadores = g->jugadores;

	if (g->campana) {
		prepara_mision(g);
		return;
	}
	if (!con_escenario || ee_escenario_reparte(&g->scenario, EE_SK_TEAMS, &g->reparto) != 0)
		memset(&g->reparto, 0, sizeof g->reparto);
	if (g->reparto.n) {
		if (g->has_techtree && g->has_economy)
			ee_escenario_epocas(&g->scenario, &g->techtree, &g->economy, &g->reparto);
		jugadores = g->reparto.n;
		if (!g->bandos_a_mano)
			bando = NULL;
	}
	inicia_partida(g);
	g->skirmish.epoca_tope = g->epoca_final;
	g->skirmish.maravillas_meta = g->maravillas;
	g->skirmish.maravillas_minutos = g->maravillas_minutos;
	if (g->has_civs)
		(void)ee_sk_set_civs(&g->skirmish, &g->civs);
	for (team = 0; team < EE_SK_TEAMS; team++)
		if (g->con_civ[team] && team < (jugadores > 2 ? jugadores : 2))
			(void)ee_sk_set_civ(&g->skirmish, team, &g->civ_de[team]);
	if (jugadores > 2 &&
		ee_sk_set_players(&g->skirmish, jugadores, bando, g->giro) != 0)
		ee_warn("no se admiten %d jugadores: se queda con dos", jugadores);
	if (g->reparto.n > 2 && !bando) {
		ee_escenario_alianzas(&g->reparto, &g->skirmish.alianzas);
		ee_sk_relaciones(&g->skirmish);
	}
	ee_sk_set_diplomacy(&g->skirmish, g->alianzas_libres);
	for (team = 0; team < g->skirmish.n_jugadores; team++)
		g->skirmish.ia[team].caracter = ee_caracter_elige(g->tipo[team], g->giro, team);
	ee_colores_propios(&g->colores);
	if (g->assets_open)
		(void)ee_colores_carga(&g->assets, &g->colores);
	if (g->reparto.n && !g->en_red) {
		ee_colores paleta = g->colores;

		ee_escenario_colores(&g->reparto, &paleta, &g->colores);
	}
	if (g->en_red)
		red_colores(g);
	else
		modelos_colores(g);
	for (team = 0; team < g->skirmish.n_jugadores; team++)
		g->skirmish.epoch[team] = ee_escenario_epoca(&g->reparto, team, g->epoca_partida,
			g->epoca_final);
	for (i = 0; i < g->n_resources; i++) {
		const play_resource *r = &g->resources[i];

		(void)ee_sk_add_source(&g->skirmish, r->object_id, r->resource_type,
			r->x, r->y, r->initial);
	}
	if (con_escenario)
		(void)carga_objetos_escenario(g, por_equipo);
	for (team = 0; team < g->skirmish.n_jugadores; team++)
		if (!por_equipo[team])
			ee_sk_start_team(&g->skirmish, team);
	ee_sk_reset(&g->skirmish);
	if (g->reservas_por > 1)
		for (team = 0; team < g->skirmish.n_jugadores; team++)
			for (i = 0; i < 7; i++)
				g->skirmish.stock[team][i] *= (float)g->reservas_por;
	if (g->reservas_fila && g->assets_open) {
		float reservas[EE_TECHTREE_RESOURCES];

		if (ee_reservas_carga(&g->assets, g->reservas_fila, reservas) == 0)
			for (team = 0; team < g->skirmish.n_jugadores; team++)
				memcpy(g->skirmish.stock[team], reservas, sizeof reservas);
		else
			ee_warn("no estan las reservas %u del juego: se queda con las normales",
				(unsigned)g->reservas_fila);
	}
	g->skirmish.ia_parada = g->rival_inactivo;
	g->skirmish.mejoras.modo = g->mejoras_modo;
	g->skirmish.reglas_extra = g->reglas_extra;
	estrena_partida(g);
}

static int carga_archivo(const char *path, void **data, size_t *size, char *error, size_t n_error)
{
	FILE *f = fopen(path, "rb");
	off_t n = -1;

	if (!f) {
		snprintf(error, n_error, "no se pudo abrir '%s'", path);
		return -1;
	}
	/* fseeko/ftello: en 32 bits `long` no llega a ficheros de mas de 2 GB */
	if (fseeko(f, 0, SEEK_END) != 0 || (n = ftello(f)) <= 0 || fseeko(f, 0, SEEK_SET) != 0) {
		fclose(f);
		snprintf(error, n_error, "no se pudo medir '%s'", path);
		return -1;
	}
	if ((uintmax_t)n > (uintmax_t)SIZE_MAX) {
		fclose(f);
		snprintf(error, n_error, "'%s' no cabe en memoria", path);
		return -1;
	}
	*data = ee_malloc((size_t)n);
	if (fread(*data, 1, (size_t)n, f) != (size_t)n) {
		fclose(f);
		free(*data);
		*data = NULL;
		snprintf(error, n_error, "lectura incompleta de '%s'", path);
		return -1;
	}
	fclose(f);
	*size = (size_t)n;
	return 0;
}

int lee_escenario(const char *a, const char *b, ee_scn *escenario, char *error, size_t n_error)
{
	void *data = NULL;
	size_t size = 0;
	int rc = 0;

	memset(escenario, 0, sizeof *escenario);
	if (!b) {
		if (carga_archivo(a, &data, &size, error, n_error) != 0)
			return -1;
	} else {
		ee_ssa archive;
		int index;

		if (ee_ssa_open(&archive, a) != 0) {
			snprintf(error, n_error, "no se pudo abrir '%s'", a);
			return -1;
		}
		index = ee_ssa_find(&archive, b);
		if (index < 0 || ee_ssa_read(&archive, (uint32_t)index, &data, &size) != 0) {
			snprintf(error, n_error, "no se pudo leer '%s' desde '%s'", b, a);
			rc = -1;
		}
		ee_ssa_close(&archive);
		if (rc != 0)
			return -1;
	}
	if (ee_scn_load(data, size, escenario) != 0) {
		snprintf(error, n_error, "'%s' no contiene un terreno .scn compatible", b ? b : a);
		rc = -1;
	}
	free(data);
	return rc;
}

float altura_xy(const ee_scn_terrain *t, float x, float y)
{
	float z = ee_scn_height_at(t, x, y);

	return z < 0.0f ? 0.0f : z; /* sobre el agua, su superficie */
}

void reinicia(play_game *g)
{
	int i;
	float left = (float)g->terrain.width * 0.25f;
	float right = (float)g->terrain.width * 0.75f;
	float mid = (float)g->terrain.height * 0.5f;

	for (i = 0; i < EE_PLAY_UNITS; i++) {
		play_unit *u = &g->units[i];
		float row = (float)(i % EE_PLAY_TEAM) - 1.5f;

		u->team = i < EE_PLAY_TEAM ? 0 : 1;
		u->x = (u->team == 0 ? left : right) + (i % 2 ? 0.7f : -0.7f);
		u->y = mid + row * 1.25f;
		u->goal_x = u->x;
		u->goal_y = u->y;
		u->hp = 100.0f;
		u->selected = 0;
		u->object_id = 32;
		u->gather_target = -1;
	}
	g->result = 0;
	g->epoch = g->initial_epoch;
	memset(g->stock, 0, sizeof g->stock);
	for (i = 0; i < (int)g->n_resources; i++)
		g->resources[i].remaining = g->resources[i].initial;
}

static void camara(const play_game *g, ee_camera *cam)
{
	float dx, dy;

	if (campana_camara(g, cam))
		return;
	cam->target[0] = g->center_x;
	cam->target[1] = g->center_y;
	cam->target[2] = 0.0f;
	cam->eye[0] = g->center_x;
	cam->eye[1] = g->center_y - g->distance * 0.70710678f;
	cam->eye[2] = g->distance * 0.70710678f;
	cam->up[0] = 0.0f;
	cam->up[1] = 0.0f;
	cam->up[2] = 1.0f;
	cam->fov_deg = EE_PLAY_FOV;
	cam->near_plane = 0.1f;
	cam->far_plane = g->distance * 4.0f;
	nuclear_tiembla(g, &dx, &dy);
	cam->target[0] += dx;
	cam->eye[0] += dx;
	cam->target[1] += dy;
	cam->eye[1] += dy;
}

/* Donde empieza mirando la camara: la capital propia, la unidad propia mas cercana
 * al centro de todas (el centro mismo puede caer en medio de la nada) o, si no hay
 * nada propio, el centro del mapa. */
static void centro_inicial(const play_game *g, float *x, float *y)
{
	const ee_sk_match *m = &g->skirmish;
	float sx = 0.0f, sy = 0.0f, mejor = 0.0f;
	int n = 0, elegida = -1, capital = m->capital[mi_equipo];
	size_t i;

	*x = (float)g->terrain.width * 0.5f;
	*y = (float)g->terrain.height * 0.5f;
	if (!g->escaramuza) {
		/* los aliados del modo de prueba salen aqui: vease reinicia */
		*x *= 0.5f;
		return;
	}
	if (capital >= 0 && (size_t)capital < m->n_entities && m->entities[capital].alive &&
		m->entities[capital].team == mi_equipo) {
		*x = m->entities[capital].x;
		*y = m->entities[capital].y;
		return;
	}
	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].team == mi_equipo &&
			!(m->entities[i].marcas & EE_SK_MARCA_FUERA)) {
			sx += m->entities[i].x;
			sy += m->entities[i].y;
			n++;
		}
	if (!n)
		return;
	sx /= (float)n;
	sy /= (float)n;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		float d = (e->x - sx) * (e->x - sx) + (e->y - sy) * (e->y - sy);

		if (e->alive && e->team == mi_equipo && !(e->marcas & EE_SK_MARCA_FUERA) &&
			(elegida < 0 || d < mejor)) {
			elegida = (int)i;
			mejor = d;
		}
	}
	*x = m->entities[elegida].x;
	*y = m->entities[elegida].y;
}

void camara_inicial(play_game *g)
{
	if (g->centro_fijo) {
		g->center_x = g->centro_pedido_x;
		g->center_y = g->centro_pedido_y;
	} else {
		centro_inicial(g, &g->center_x, &g->center_y);
	}
	g->distance = g->distancia_fija ? g->distancia_pedida : EE_PLAY_DISTANCIA_INICIO;
}

void zoom_camara(play_game *g, float factor)
{
	float d = g->distance * factor;

	if (campana_cine(g))
		return;
	if (factor > 1.0f)
		d = fminf(d, fmaxf(g->distance, EE_PLAY_DISTANCIA_MAX));
	else
		d = fmaxf(d, fminf(g->distance, EE_PLAY_DISTANCIA_MIN));
	g->distance = d;
}

void desplaza_camara(play_game *g, float dx, float dy)
{
	if (campana_cine(g))
		return;
	g->center_x = fmaxf(0.0f, fminf(g->center_x + dx, (float)g->terrain.width));
	g->center_y = fmaxf(0.0f, fminf(g->center_y + dy, (float)g->terrain.height));
}

static int g_bordes_dados; /* 1: con --bordes */
static int g_bordes = BORDES_NORMAL;

int bordes_modo(void)
{
	return g_bordes;
}

void bordes_pide(int modo)
{
	g_bordes = modo;
}

/* Mueve la camara si el raton esta en el borde de la ventana; en una esquina, en diagonal.
 * Arranca poco a poco, para que rozar el borde no de un tiron. */
void bordes_camara(play_game *g, float dt, int w, int h)
{
	/* distancias de camara por segundo: asi en la pantalla va igual con cualquier zoom */
	static const float velocidad[BORDES_MODOS] = { 0.0f, 0.6f, 1.1f, 1.9f };
	int borde = h / 200 > 3 ? h / 200 : 3, esquina = h / 16, dx, dy;
	float paso;

	dx = g->raton_x < borde ? -1 : g->raton_x >= w - borde;
	dy = g->raton_y < borde ? 1 : g->raton_y >= h - borde ? -1 : 0;
	/* cerca de la esquina basta con tocar uno de los dos lados */
	if (dx && !dy)
		dy = g->raton_y < esquina ? 1 : g->raton_y >= h - esquina ? -1 : 0;
	else if (dy && !dx)
		dx = g->raton_x < esquina ? -1 : g->raton_x >= w - esquina;
	/* el recuadro se mide en la pantalla y el minimapa ya lleva la camara */
	if (!velocidad[g_bordes] || !g->raton_dentro || (!dx && !dy) || g->arrastra_minimapa ||
		g->recuadro) {
		g->borde_s = 0.0f;
		return;
	}
	g->borde_s += dt;
	paso = velocidad[g_bordes] * g->distance * dt * fminf(1.0f, g->borde_s / 0.25f);
	if (dx && dy)
		paso *= 0.7071f;
	desplaza_camara(g, paso * (float)dx, paso * (float)dy);
}

/* Con ventana, al ir a un borde el raton se sale casi siempre: si no se ha alejado, sigue
 * contando como si estuviera en el. */
void bordes_fuera(play_game *g, float dt, int mx, int my, int w, int h)
{
	int x = g->raton_x, y = g->raton_y, margen = h / 12;

	if (g->raton_dentro || mx < -margen || my < -margen || mx >= w + margen || my >= h + margen) {
		bordes_camara(g, dt, w, h);
		return;
	}
	g->raton_x = mx < 0 ? 0 : mx >= w ? w - 1 : mx;
	g->raton_y = my < 0 ? 0 : my >= h ? h - 1 : my;
	g->raton_dentro = 1;
	bordes_camara(g, dt, w, h);
	g->raton_dentro = 0;
	g->raton_x = x;
	g->raton_y = y;
}

int carga_partida(play_game *g, ee_scn *escenario, const char *nombre, char *error, size_t n_error)
{
	g->scenario = *escenario;
	memset(escenario, 0, sizeof *escenario);
	if (ee_scn_get_terrain(&g->scenario, &g->terrain) != 0) {
		snprintf(error, n_error, "'%s' no contiene un terreno .scn compatible", nombre);
		return -1;
	}
	if (construye_terreno(g) != 0) {
		snprintf(error, n_error, "terreno demasiado grande para el rasterizador");
		return -1;
	}
	if (g->assets_path) {
		if (carga_economia(g->assets_path, &g->economy, error, n_error) != 0)
			return -1;
		g->has_economy = 1;
		carga_arbol(g->assets_path, &g->techtree, &g->has_techtree);
		if (ee_ssa_open(&g->assets, g->assets_path) != 0) {
			snprintf(error, n_error, "no se pudo abrir '%s'", g->assets_path);
			return -1;
		}
		g->assets_open = 1;
		if (g->also_path && ee_ssa_open(&g->also, g->also_path) == 0)
			g->also_open = 1;
		religion_carga(g);
		civs_carga(g);
		if (g->en_red)
			red_civs(g);
		else
			civs_elige(g);
		if (g->epoch >= g->economy.n_epochs ||
			(g->epoca_partida >= g->economy.n_epochs && g->epoca_partida != EE_ESCENARIO_EPOCA)) {
			snprintf(error, n_error, "epoca %u no existe en los datos cargados",
				(g->epoch > g->epoca_partida || g->epoca_partida == EE_ESCENARIO_EPOCA ? g->epoch : g->epoca_partida) + 1);
			return -1;
		}
		if (carga_fuentes(g) != 0) {
			snprintf(error, n_error,
				"no se pudieron cargar las fuentes de recursos del escenario");
			return -1;
		}
		zonas_prepara(g);
		prepara_miniaturas(g);
		if (g->use_models && prepara_modelos(g) != 0) {
			ee_warn("no se pudieron cargar los modelos del mapa; se usaran marcadores");
			g->use_models = 0;
		}
		if (g->use_models) {
			g->objeto_dibujado = (unsigned char *)ee_calloc(g->n_objects + 1, 1);
			g->entidad_dibujada = (unsigned char *)ee_calloc(EE_SK_MAX_ENTITIES, 1);
			if (!g->con_menu)
				printf("modelos del mapa: dbgraphics.dat con %u registros; %lu instancias "
					"en el escenario; escala del Capitolio %.3f celdas por unidad\n",
					g->graphics.count, (unsigned long)g->n_objects, g->model_scale);
		}
		if (!g->suelo.plano && prepara_terreno_texturas(g) != 0)
			ee_warn("no se pudieron cargar las texturas del terreno; se usara un color plano");
	}
	if (g->escaramuza) {
		if (!g->has_economy) {
			snprintf(error, n_error,
				"--escaramuza requiere --assets para usar epocas y tasas reales");
			return -1;
		}
		if (g->mision && campana_abre(g, g->mision_archivo, error, n_error) != 0)
			return -1;
		prepara_escaramuza(g, 1);
	}
	camara_inicial(g);
	reinicia(g);
	return 0;
}

void cierra_partida(play_game *g)
{
	campana_cierra(g);
	ee_cem_free(&g->ground);
	libera_modelos(g);
	libera_miniaturas(g);
	escena_libera();
	niebla_libera();
	hud_libera();
	hud_olvida_minimapa();
	ee_graphics_free(&g->graphics);
	if (g->assets_open)
		ee_ssa_close(&g->assets);
	if (g->also_open)
		ee_ssa_close(&g->also);
	ee_scn_free(&g->scenario);
	free(g->resources);
	zonas_libera(g);
	free(g->objects);
	free(g->objeto_dibujado);
	free(g->entidad_dibujada);
	ee_sk_free(&g->skirmish);
	libera_terreno_texturas(g);
	religion_suelta(g);
	civs_suelta(g);
	ee_economy_free(&g->economy);
	ee_techtree_free(&g->techtree);
}

/* Matrices de una camara concreta, para proyectar una sola vez por objeto. */
void vista_de_camara(const ee_camera *cam, play_view *v, int w, int h)
{
	v->cam = *cam;
	ee_view_matrix(cam, &v->view);
	ee_proj_matrix(cam, (float)w / (float)h, &v->proj);
	v->w = w;
	v->h = h;
	v->focal_px = 0.5f * (float)h / tanf(EE_PLAY_FOV * EE_PLAY_PI / 360.0f);
}

void prepara_vista(const play_game *g, play_view *v, int w, int h)
{
	ee_camera cam;

	camara(g, &cam);
	vista_de_camara(&cam, v, w, h);
}

void proyecta_xy(const play_game *g, float x, float y, float z, int w, int h,
		int *sx, int *sy)
{
	ee_camera cam;
	ee_mat4 view, proj;
	float vx, vy, vz, cx, cy, cw;

	camara(g, &cam);
	ee_view_matrix(&cam, &view);
	ee_proj_matrix(&cam, (float)w / (float)h, &proj);
	vx = view.m[0] * x + view.m[1] * y + view.m[2] * z + view.m[3];
	vy = view.m[4] * x + view.m[5] * y + view.m[6] * z + view.m[7];
	vz = view.m[8] * x + view.m[9] * y + view.m[10] * z + view.m[11];
	cx = proj.m[0] * vx;
	cy = proj.m[5] * vy + proj.m[6] * vz;
	cw = -vz;
	if (cw <= 1.0e-6f) {
		*sx = *sy = -100000;
		return;
	}
	*sx = (int)((cx / cw * 0.5f + 0.5f) * (float)w);
	*sy = (int)((1.0f - (cy / cw * 0.5f + 0.5f)) * (float)h);
}

void proyecta(const play_game *g, const play_unit *u, int w, int h, int *sx, int *sy)
{
	proyecta_xy(g, u->x, u->y, altura_xy(&g->terrain, u->x, u->y) + 0.05f,
		w, h, sx, sy);
}

/* El recurso cuyo dibujo cae bajo el raton, de la base a lo alto; el de mas cerca de la
 * camara si se tapan varios. -1 si no hay ninguno. */
static int recurso_bajo_el_raton(const play_game *g, int mx, int my, int w, int h)
{
	int best = -1, best_y = -1;
	size_t i;

	for (i = 0; i < g->n_resources; i++) {
		const play_resource *r = &g->resources[i];
		float z = altura_xy(&g->terrain, r->x, r->y);
		int sx, sy, arriba_x, arriba_y, ancho;

		if (recurso_agotado(g, (int)i) || !niebla_explorado(g, r->x, r->y))
			continue;
		proyecta_xy(g, r->x, r->y, z, w, h, &sx, &sy);
		if (sx < -w || sx > 2 * w || sy < 0 || sy > 2 * h || sy <= best_y)
			continue;
		proyecta_xy(g, r->x, r->y, z + EE_PLAY_RECURSO_ALTO, w, h, &arriba_x, &arriba_y);
		/* el alto en pantalla se acorta con la inclinacion: el ancho sale de el, por lo bajo */
		ancho = (int)((float)(sy - arriba_y) * EE_PLAY_RECURSO_ANCHO / EE_PLAY_RECURSO_ALTO);
		if (my < arriba_y || my > sy + ancho / 2 || abs(mx - sx) > ancho)
			continue;
		best_y = sy;
		best = (int)i;
	}
	return best;
}

int recurso_cercano(const play_game *g, int mx, int my, int w, int h)
{
	int best = -1, best_d2 = EE_PLAY_RESOURCE_RADIUS * EE_PLAY_RESOURCE_RADIUS;
	size_t i;

	for (i = 0; i < g->n_resources; i++) {
		int sx, sy, dx, dy, d2;
		const play_resource *r = &g->resources[i];
		if (recurso_agotado(g, (int)i) || !niebla_explorado(g, r->x, r->y))
			continue;
		proyecta_xy(g, r->x, r->y, altura_xy(&g->terrain, r->x, r->y) + 0.04f,
			w, h, &sx, &sy);
		if (sx < -EE_PLAY_RESOURCE_RADIUS || sy < -EE_PLAY_RESOURCE_RADIUS ||
			sx >= w + EE_PLAY_RESOURCE_RADIUS || sy >= h + EE_PLAY_RESOURCE_RADIUS)
			continue;
		dx = sx - mx;
		dy = sy - my;
		d2 = dx * dx + dy * dy;
		if (d2 < best_d2) {
			best_d2 = d2;
			best = (int)i;
		}
	}
	return best >= 0 ? best : recurso_bajo_el_raton(g, mx, my, w, h);
}

/* Rayo que sale de la camara por el pixel (mx, my). -1 si no baja al suelo. */
static int rayo_camara(const play_game *g, int mx, int my, int w, int h, float eye[3],
		float ray[3])
{
	ee_camera cam;
	float forward[3], right[3], up[3];
	float focal = 1.0f / tanf(EE_PLAY_FOV * EE_PLAY_PI / 360.0f);
	float aspect = (float)w / (float)h;
	float nx = 2.0f * (float)mx / (float)w - 1.0f;
	float ny = 1.0f - 2.0f * (float)my / (float)h;
	float length;
	int i;

	camara(g, &cam);
	forward[0] = cam.target[0] - cam.eye[0];
	forward[1] = cam.target[1] - cam.eye[1];
	forward[2] = cam.target[2] - cam.eye[2];
	length = sqrtf(forward[0] * forward[0] + forward[1] * forward[1] +
		forward[2] * forward[2]);
	for (i = 0; i < 3; i++)
		forward[i] /= length;
	right[0] = forward[1] * cam.up[2] - forward[2] * cam.up[1];
	right[1] = forward[2] * cam.up[0] - forward[0] * cam.up[2];
	right[2] = forward[0] * cam.up[1] - forward[1] * cam.up[0];
	length = sqrtf(right[0] * right[0] + right[1] * right[1] + right[2] * right[2]);
	for (i = 0; i < 3; i++)
		right[i] /= length;
	up[0] = right[1] * forward[2] - right[2] * forward[1];
	up[1] = right[2] * forward[0] - right[0] * forward[2];
	up[2] = right[0] * forward[1] - right[1] * forward[0];
	for (i = 0; i < 3; i++) {
		ray[i] = forward[i] + right[i] * nx * aspect / focal + up[i] * ny / focal;
		eye[i] = cam.eye[i];
	}
	return ray[2] >= -1.0e-6f ? -1 : 0;
}

/* Punto del plano z = 0 bajo el pixel, aunque caiga fuera del mapa: con las
 * esquinas de la ventana da lo que abarca la camara. */
int punto_en_plano(const play_game *g, int mx, int my, int w, int h, float *x, float *y)
{
	float eye[3], ray[3], t;

	if (rayo_camara(g, mx, my, w, h, eye, ray) != 0)
		return -1;
	t = -eye[2] / ray[2];
	*x = eye[0] + ray[0] * t;
	*y = eye[1] + ray[1] * t;
	return 0;
}

int desproyecta_terreno(const play_game *g, int mx, int my, int w, int h,
		float *x, float *y)
{
	float eye[3], ray[3];
	float start, end, step, previous_t = 0.0f;
	float previous_delta = 0.0f;
	int i, previous_valid = 0;

	if (rayo_camara(g, mx, my, w, h, eye, ray) != 0)
		return -1;
	start = (g->terrain_max_z - eye[2]) / ray[2];
	/* un poco por debajo del minimo: justo en el minimo, el redondeo puede dejar
	 * el rayo por encima del suelo y el clic se perderia en el terreno mas bajo */
	end = (g->terrain_min_z - 0.05f - eye[2]) / ray[2];
	if (start < 0.0f)
		start = 0.0f;
	step = (end - start) / 512.0f;
	for (i = 0; i <= 512; i++) {
		float t = start + step * (float)i;
		float px = eye[0] + ray[0] * t;
		float py = eye[1] + ray[1] * t;
		float delta;

		if (px < 0.0f || py < 0.0f || px > (float)g->terrain.width ||
			py > (float)g->terrain.height) {
			previous_valid = 0;
			continue;
		}
		delta = eye[2] + ray[2] * t - altura_xy(&g->terrain, px, py);
		if (delta <= 0.0f) {
			if (previous_valid && previous_delta > 0.0f) {
				float low = previous_t, high = t;
				int j;
				for (j = 0; j < 16; j++) {
					float middle = (low + high) * 0.5f;
					float mxw = eye[0] + ray[0] * middle;
					float myw = eye[1] + ray[1] * middle;
					float mz = eye[2] + ray[2] * middle;
					if (mz > altura_xy(&g->terrain, mxw, myw))
						low = middle;
					else
						high = middle;
				}
				t = high;
				px = eye[0] + ray[0] * t;
				py = eye[1] + ray[1] * t;
			}
			*x = px;
			*y = py;
			return 0;
		}
		previous_valid = 1;
		previous_t = t;
		previous_delta = delta;
	}
	return -1;
}

void ordena_movimiento(play_game *g, int mx, int my, int w, int h)
{
	float x, y;
	int selected[EE_PLAY_TEAM], n_selected = 0, i;
	int target_resource = g->has_economy ? recurso_cercano(g, mx, my, w, h) : -1;

	if (target_resource >= 0) {
		play_resource *r = &g->resources[target_resource];
		const ee_economy_object *source = ee_economy_get(&g->economy, r->object_id);
		for (i = 0; i < EE_PLAY_UNITS; i++)
			if (g->units[i].team == 0 && g->units[i].hp > 0.0f && g->units[i].selected)
				selected[n_selected++] = i;
		if (n_selected == 0)
			return;
		{
			int columns = n_selected > 2 ? 2 : n_selected;
			int rows = (n_selected + columns - 1) / columns;
			for (i = 0; i < n_selected; i++) {
				play_unit *u = &g->units[selected[i]];
				const ee_economy_object *gatherer = ee_economy_get(&g->economy, u->object_id);
				if (ee_economy_can_gather(gatherer, source, g->epoch)) {
					float col = (float)(i % columns) - (float)(columns - 1) * 0.5f;
					float row = (float)(i / columns) - (float)(rows - 1) * 0.5f;

					u->gather_target = target_resource;
					u->goal_x = r->x + col * 0.8f;
					u->goal_y = r->y + row * 0.8f;
				} else {
					u->gather_target = -1;
					ee_warn("%s no puede recolectar %s en epoca %s", gatherer ? gatherer->name : "unidad",
						source ? source->name : "recurso", ee_economy_epoch_name(g->epoch));
				}
			}
		}
		return;
	}
	if (desproyecta_terreno(g, mx, my, w, h, &x, &y) != 0)
		return;

	if (x < 0.0f) x = 0.0f;
	if (y < 0.0f) y = 0.0f;
	if (x > (float)g->terrain.width) x = (float)g->terrain.width;
	if (y > (float)g->terrain.height) y = (float)g->terrain.height;
	for (i = 0; i < EE_PLAY_UNITS; i++)
		if (g->units[i].team == 0 && g->units[i].hp > 0.0f && g->units[i].selected)
			selected[n_selected++] = i;
	if (!n_selected)
		return;
	{
		int columns = n_selected > 2 ? 2 : n_selected;
		int rows = (n_selected + columns - 1) / columns;
		for (i = 0; i < n_selected; i++) {
			play_unit *u = &g->units[selected[i]];
			float col = (float)(i % columns) - (float)(columns - 1) * 0.5f;
			float row = (float)(i / columns) - (float)(rows - 1) * 0.5f;

			u->gather_target = -1;
			u->goal_x = x + col * 0.8f;
			u->goal_y = y + row * 0.8f;
			if (u->goal_x < 0.0f) u->goal_x = 0.0f;
			if (u->goal_y < 0.0f) u->goal_y = 0.0f;
			if (u->goal_x > (float)g->terrain.width) u->goal_x = (float)g->terrain.width;
			if (u->goal_y > (float)g->terrain.height) u->goal_y = (float)g->terrain.height;
		}
	}
}

int selecciona(play_game *g, int mx, int my, int w, int h, int aditivo)
{
	int best = -1, best_d2 = 20 * 20, i;

	if (!aditivo)
		for (i = 0; i < EE_PLAY_UNITS; i++)
			g->units[i].selected = 0;
	for (i = 0; i < EE_PLAY_UNITS; i++) {
		int sx, sy, dx, dy, d2;
		play_unit *u = &g->units[i];

		if (u->team != 0 || u->hp <= 0.0f)
			continue;
		proyecta(g, u, w, h, &sx, &sy);
		if (sx < -20 || sy < -20 || sx >= w + 20 || sy >= h + 20)
			continue;
		dx = sx - mx;
		dy = sy - my;
		d2 = dx * dx + dy * dy;
		if (d2 < best_d2) {
			best_d2 = d2;
			best = i;
		}
	}
	if (best >= 0)
		g->units[best].selected = 1;
	return best;
}

static void mueve(play_unit *u, float tx, float ty, float speed, float dt)
{
	float dx = tx - u->x, dy = ty - u->y;
	float d = sqrtf(dx * dx + dy * dy);
	float step = speed * dt;

	if (d <= step || d < 0.001f) {
		u->x = tx;
		u->y = ty;
	} else {
		u->x += dx * step / d;
		u->y += dy * step / d;
	}
}

void recolecta(play_game *g, play_unit *u, float dt)
{
	play_resource *r;
	const ee_economy_object *gatherer, *source;
	float dx, dy, distance, rate, amount;

	if (!g->has_economy || u->gather_target < 0 ||
		(size_t)u->gather_target >= g->n_resources)
		return;
	r = &g->resources[u->gather_target];
	if (r->remaining <= 0.0f) {
		u->gather_target = -1;
		return;
	}
	gatherer = ee_economy_get(&g->economy, u->object_id);
	source = ee_economy_get(&g->economy, r->object_id);
	if (!ee_economy_can_gather(gatherer, source, g->epoch)) {
		u->gather_target = -1;
		return;
	}
	dx = r->x - u->x;
	dy = r->y - u->y;
	distance = sqrtf(dx * dx + dy * dy);
	if (distance > 0.8f) {
		mueve(u, u->goal_x, u->goal_y, 3.6f, dt);
		return;
	}
	rate = ee_economy_gather_rate(gatherer, source) * g->rate_scale / 1000.0f;
	amount = rate * dt;
	if (amount > r->remaining)
		amount = r->remaining;
	r->remaining -= amount;
	g->stock[r->resource_type] += amount;
}

void actualiza(play_game *g, float dt)
{
	int i, j, vivos[2] = { 0, 0 };
	if (dt > 0.1f)
		dt = 0.1f;
	for (i = 0; i < EE_PLAY_UNITS; i++) {
		play_unit *u = &g->units[i];
		int target = -1;
		float nearest = 1.6f;

		if (u->hp <= 0.0f)
			continue;
		vivos[u->team]++;
		for (j = 0; j < EE_PLAY_UNITS; j++) {
			float dx, dy, d;
			if (g->units[j].team == u->team || g->units[j].hp <= 0.0f)
				continue;
			dx = g->units[j].x - u->x;
			dy = g->units[j].y - u->y;
			d = sqrtf(dx * dx + dy * dy);
			if (d < nearest) {
				nearest = d;
				target = j;
			}
		}
		if (target >= 0) {
			if (nearest <= 1.2f)
				g->units[target].hp -= 24.0f * dt;
			else if (u->team == 1)
				mueve(u, g->units[target].x, g->units[target].y, 2.4f, dt);
			else if (u->gather_target >= 0)
				recolecta(g, u, dt);
			else
				mueve(u, u->goal_x, u->goal_y, 3.6f, dt);
		} else if (u->team == 0) {
			if (u->gather_target >= 0)
				recolecta(g, u, dt);
			else
				mueve(u, u->goal_x, u->goal_y, 3.6f, dt);
		}
	}
	for (i = 0; i < EE_PLAY_UNITS; i++)
		if (g->units[i].hp < 0.0f)
			g->units[i].hp = 0.0f;
	if (!vivos[0])
		g->result = -1;
	else if (!vivos[1])
		g->result = 1;
}

void pixel(ee_framebuffer *fb, int x, int y, unsigned char r, unsigned char g, unsigned char b)
{
	unsigned char *p;
	if (x < 0 || y < 0 || x >= fb->width || y >= fb->height)
		return;
	p = fb->color + ((size_t)y * (size_t)fb->width + (size_t)x) * 4;
	p[0] = r;
	p[1] = g;
	p[2] = b;
	p[3] = 255;
}

void disco(ee_framebuffer *fb, int cx, int cy, int radius,
		unsigned char r, unsigned char g, unsigned char b)
{
	int x, y, rr = radius * radius;
	for (y = -radius; y <= radius; y++)
		for (x = -radius; x <= radius; x++)
			if (x * x + y * y <= rr)
				pixel(fb, cx + x, cy + y, r, g, b);
}

/* Marcadores de las fuentes de recurso que no llegaron a dibujarse con su
 * modelo (sin modelo, fuera de pantalla o sin presupuesto). */
static void pinta_recursos(play_game *g, ee_framebuffer *fb, const play_view *v)
{
	size_t i;

	if (!g->has_economy)
		return;
	zonas_marca(g, v, NULL, 0.1f);
	for (i = zonas_sigue(g, 0); i < g->n_objects; i = zonas_sigue(g, i + 1)) {
		const play_object *o = &g->objects[i];
		const play_resource *r;
		unsigned char cr, cg, cb;
		float radio_px, z;
		int x, y;

		if (o->resource < 0 || (g->objeto_dibujado && g->objeto_dibujado[i]))
			continue;
		if (recurso_agotado(g, o->resource))
			continue;
		r = &g->resources[o->resource];
		switch (r->resource_type) {
		case EE_RESOURCE_FOOD: cr = 225; cg = 174; cb = 58; break;
		case EE_RESOURCE_WOOD: cr = 61; cg = 165; cb = 92; break;
		case EE_RESOURCE_STONE: cr = 171; cg = 177; cb = 179; break;
		case EE_RESOURCE_GOLD: cr = 238; cg = 198; cb = 57; break;
		case EE_RESOURCE_IRON: cr = 108; cg = 154; cb = 186; break;
		default: continue;
		}
		z = altura_xy(&g->terrain, o->x, o->y);
		if (!encuadra(v, o->x, o->y, z, 0.1f, &radio_px))
			continue;
		proyecta_xy(g, o->x, o->y, z + 0.03f, fb->width, fb->height, &x, &y);
		disco(fb, x, y, 6, 16, 22, 18);
		disco(fb, x, y, 4, cr, cg, cb);
	}
}

/* Dibujo del modo antiguo: solo lo usa su ventana. */
#ifdef EE_HAVE_SDL
static void aro(ee_framebuffer *fb, int cx, int cy, int radius,
		unsigned char r, unsigned char g, unsigned char b)
{
	int x, y, outer = radius * radius, inner = (radius - 2) * (radius - 2);
	for (y = -radius; y <= radius; y++)
		for (x = -radius; x <= radius; x++) {
			int d = x * x + y * y;
			if (d <= outer && d >= inner)
				pixel(fb, cx + x, cy + y, r, g, b);
		}
}

static void pinta_unidades(play_game *g, ee_framebuffer *fb)
{
	int i;
	for (i = 0; i < EE_PLAY_UNITS; i++) {
		play_unit *u = &g->units[i];
		int x, y, k, bar;
		int con_modelo = modelo_de(g, u->object_id) != NULL;
		unsigned char r = u->team == 0 ? 56 : 205;
		unsigned char gg = u->team == 0 ? 150 : 70;
		unsigned char b = u->team == 0 ? 240 : 62;
		if (u->hp <= 0.0f)
			continue;
		proyecta(g, u, fb->width, fb->height, &x, &y);
		if (u->selected)
			aro(fb, x, y, 15, 255, 221, 84);
		if (!con_modelo) {
			disco(fb, x, y, 10, 15, 20, 22);
			disco(fb, x, y, 7, r, gg, b);
			for (k = -5; k <= 5; k++)
				pixel(fb, x + k, y - 1, 235, 240, 242);
			for (k = -5; k <= 1; k++)
				pixel(fb, x, y + k, 235, 240, 242);
		}
		bar = (int)(18.0f * u->hp / 100.0f);
		for (k = -9; k <= 9; k++)
			pixel(fb, x + k, y - (con_modelo ? 25 : 17), 12, 18, 14);
		for (k = -9; k < -9 + bar; k++)
			pixel(fb, x + k, y - (con_modelo ? 25 : 17), 80, 220, 86);
	}
}

static void pinta_modelos_unidades(play_game *g, ee_framebuffer *fb, const play_view *v)
{
	int i;

	for (i = 0; i < EE_PLAY_UNITS; i++)
		if (g->units[i].hp > 0.0f)
			(void)dibuja_modelo_unidad(g, fb, v, &g->units[i]);
}
#endif

int escribe_png(const ee_framebuffer *fb, const char *path)
{
	ee_image img;
	img.width = fb->width;
	img.height = fb->height;
	img.px = fb->color;
	return ee_image_write_png(&img, path);
}

void proyecta_entidad(const play_game *g, const ee_sk_entity *e, int w, int h,
		int *sx, int *sy)
{
	proyecta_xy(g, e->x, e->y, altura_xy(&g->terrain, e->x, e->y) + 0.05f + e->altura,
		w, h, sx, sy);
}

/* El radio, agrandado si en pantalla no llega a `min_px` pixeles. */
static float radio_visible(const play_game *g, const ee_framebuffer *fb, float x, float y,
		float radio, int min_px)
{
	int x0, y0, x1, y1;
	float z = altura_xy(&g->terrain, x, y);

	if (min_px <= 0)
		return radio;
	proyecta_xy(g, x - radio, y, z, fb->width * 16, fb->height * 16, &x0, &y0);
	proyecta_xy(g, x + radio, y, z, fb->width * 16, fb->height * 16, &x1, &y1);
	return x1 > x0 && x1 - x0 < min_px * 32 ?
		radio * (float)(min_px * 32) / (float)(x1 - x0) : radio;
}

/* Anillo sobre el relieve. Con `min_px`, crece lo necesario para que de lejos
 * se siga viendo. */
void aro_terreno(const play_game *g, ee_framebuffer *fb, float x, float y, float radio,
		int min_px, int grosor, uint32_t color, int alfa)
{
	int i, sx[16], sy[16];

	radio = radio_visible(g, fb, x, y, radio, min_px);
	for (i = 0; i < 16; i++) {
		float px = x + hud_anillo[i][0] * radio;
		float py = y + hud_anillo[i][1] * radio;

		/* en dieciseisavos de pixel, para que el anillo salga redondo */
		proyecta_xy(g, px, py, altura_xy(&g->terrain, px, py) + 0.03f, fb->width * 16,
			fb->height * 16, &sx[i], &sy[i]);
	}
	/* una sombra fina debajo lo separa del terreno claro */
	hud_aro(fb, sx, sy, grosor + 96, 0x0f141cu, alfa * 90 / 255);
	hud_aro(fb, sx, sy, grosor, color, alfa);
}

/* Encola la investigacion de la fila y deja en `aviso` lo que paso o el motivo
 * por el que no se pudo. */
void accion_investigacion(play_game *g, uint32_t tech_id, char *aviso, size_t n_aviso)
{
	const ee_sk_match *m = &g->skirmish;
	int estado = ee_sk_research_state(m, mi_equipo, tech_id);
	ee_orden o = { .que = EE_ORD_INVESTIGA, .a = (int)tech_id };
	char nombre[128];

	g->aviso_error = 1;
	if (estado != EE_SK_TECH_OK || !manda_orden(g, &o, NULL)) {
		tec_falta(g, tech_id, estado, nombre, sizeof nombre);
		snprintf(aviso, n_aviso, "No se puede investigar: %s", nombre);
		return;
	}
	g->aviso_error = 0;
	tec_nombre(m, tech_id, nombre, sizeof nombre);
	snprintf(aviso, n_aviso, "Investigando: %s", nombre);
}

void avisa_devuelto(play_game *g, const char *que, const float *devuelto)
{
	size_t usado;
	int r, alguno = 0;

	usado = (size_t)snprintf(g->aviso, sizeof g->aviso, "Cancelado: %s", que);
	for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON && usado < sizeof g->aviso; r++) {
		if (!(devuelto[r] >= 0.5f))
			continue;
		usado += (size_t)snprintf(g->aviso + usado, sizeof g->aviso - usado, "%s+%.0f %s",
			alguno ? ", " : " (", devuelto[r], hud_recurso[r]);
		alguno = 1;
	}
	if (alguno && usado + 1 < sizeof g->aviso)
		snprintf(g->aviso + usado, sizeof g->aviso - usado, ")");
	g->aviso_error = 0;
	g->aviso_ms = EE_PLAY_AVISO_MS;
}

/* Quita el encargo `k` de ese edificio. */
static int cancela_encargo(play_game *g, int edificio, int k)
{
	ee_sk_match *m = &g->skirmish;
	const ee_sk_cola *c = ee_sk_queue_of(m, edificio);
	uint32_t id = c && k >= 0 && k < c->n ? c->tipo[k] : 0;
	ee_orden o = { .que = EE_ORD_QUITA_ENCARGO, .a = edificio, .b = k, .c = (int)id };
	ee_orden_resultado r;

	if (!manda_orden(g, &o, &r))
		return -1;
	if (!g->red) /* en red se avisa al hacerse: orden_hecha */
		avisa_devuelto(g, hud_nombre_objeto(m, id), r.devuelto);
	return 0;
}

/* Quita del edificio seleccionado el ultimo encargo de ese tipo, o el ultimo de todos si es 0.
 * Con varios seleccionados, del que mas trabajo tenga. */
static int cancela_unidad(play_game *g, uint32_t id)
{
	int edificio = hud_quien_cancela(g, id), k;
	const ee_sk_cola *c = ee_sk_queue_of(&g->skirmish, edificio);

	if (!c)
		return -1;
	for (k = c->n - 1; id && c->tipo[k] != id; k--)
		;
	return cancela_encargo(g, edificio, k);
}

static int cancela_investigacion(play_game *g, uint32_t tech_id)
{
	ee_sk_match *m = &g->skirmish;
	ee_orden o = { .que = EE_ORD_QUITA_INVESTIGA };
	ee_orden_resultado r;
	char nombre[96];

	if (!tech_id && m->research_len[mi_equipo] > 0)
		tech_id = m->research_queue[mi_equipo][m->research_len[mi_equipo] - 1];
	o.a = (int)tech_id;
	if (!tech_id || !manda_orden(g, &o, &r))
		return -1;
	if (!g->red) {
		tec_nombre(m, tech_id, nombre, sizeof nombre);
		avisa_devuelto(g, nombre, r.devuelto);
	}
	return 0;
}

/* Deja de avanzar de epoca. */
static int cancela_epoca(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	const ee_orden o = { .que = EE_ORD_QUITA_EPOCA };
	ee_orden_resultado r;
	char que[80];

	if (!manda_orden(g, &o, &r))
		return -1;
	if (g->red)
		return 0;
	snprintf(que, sizeof que, "avanzar a %s",
		hud_etiqueta(ee_economy_epoch_name(m->epoch[mi_equipo] + 1)));
	avisa_devuelto(g, que, r.devuelto);
	return 0;
}

/* 1 si esta seleccionado el edificio donde se avanza de epoca. */
static int elegido_el_de_epoca(const ee_sk_match *m)
{
	const ee_avance *a = &m->avance[mi_equipo];

	return a->en_curso && a->edificio >= 0 && (size_t)a->edificio < m->n_entities &&
		m->entities[a->edificio].selected;
}

/* Cancela las obras seleccionadas. Devuelve cuantas. */
static int cancela_obras(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	float devuelto[7] = { 0 };
	char que[80] = "";
	ee_orden o = { .que = EE_ORD_QUITA_OBRA };
	ee_orden_resultado r;
	int n = 0, k;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		uint32_t id = e->type_id;

		o.a = (int)i;
		if (!e->alive || e->team != mi_equipo || !e->selected || !manda_orden(g, &o, &r))
			continue;
		for (k = 0; k < 7; k++)
			devuelto[k] += r.devuelto[k];
		if (!n++)
			snprintf(que, sizeof que, "%s", hud_nombre_objeto(m, id));
	}
	if (n > 1)
		snprintf(que, sizeof que, "%d obras", n);
	if (n && !g->red)
		avisa_devuelto(g, que, devuelto);
	return n;
}

/* Supr: con el panel de investigacion abierto, la ultima investigacion; si no, las obras
 * seleccionadas; con un edificio que entrena, la ultima unidad de su cola y, si no queda
 * ninguna y es donde se avanza de epoca, el avance. */
static void cancela_algo(play_game *g)
{
	if (g->modo_investigacion ? cancela_investigacion(g, 0) == 0 :
		cancela_obras(g) > 0 || (hud_entrena(g) && cancela_unidad(g, 0) == 0) ||
		(elegido_el_de_epoca(&g->skirmish) && cancela_epoca(g) == 0))
		return;
	snprintf(g->aviso, sizeof g->aviso, "%s", g->modo_investigacion ?
		"No hay ninguna investigaci\xf3n en marcha" :
		"Nada que cancelar: elige una obra o un edificio con cola");
	g->aviso_error = 1;
	g->aviso_ms = EE_PLAY_AVISO_MS;
}

/* Epoca a partir de la cual esta disponible el objeto, o -1. */
static int epoca_desde(const ee_sk_match *m, uint32_t object_id)
{
	const ee_economy_object *o = m->economy ? ee_economy_get(m->economy, object_id) : NULL;
	unsigned e;

	for (e = 0; o && e < m->economy->n_epochs; e++)
		if (ee_economy_available(o, e))
			return (int)e;
	return -1;
}

/* Recursos que faltan para pagar `coste`: "Faltan 20 de comida, 30 de oro".
 * 0 si se puede pagar. */
static int recursos_que_faltan(const ee_sk_match *m, const float *coste, char *buf, size_t n)
{
	size_t usado = 0;
	float hay[7];
	int r, faltan = 0;

	ee_sk_stock_for(m, mi_equipo, coste, hay);

	for (r = EE_RESOURCE_FOOD; r <= EE_RESOURCE_IRON; r++) {
		int escrito;

		if (!(hay[r] < coste[r]))
			continue;
		escrito = snprintf(buf + usado, n - usado, "%s%.0f de %s", faltan ? ", " : "Faltan ",
			ceilf(coste[r] - hay[r]), hud_recurso[r]);
		faltan = 1;
		if (escrito < 0 || (size_t)escrito >= n - usado)
			break;
		usado += (size_t)escrito;
	}
	return faltan;
}

/* Por que el objeto no esta disponible: otra epoca o una tecnologia. */
static void motivo_no_disponible(const ee_sk_match *m, uint32_t id, char *buf, size_t n)
{
	const ee_tech_node *node = m->techtree ? ee_techtree_for_object(m->techtree, id) : NULL;
	uint32_t nueva = ee_sk_current(m, mi_equipo, id);
	int desde;

	if (nueva != id) {
		snprintf(buf, n, "Sustituida por %s", hud_nombre_objeto(m, nueva));
		return;
	}
	if (node && node->start_epoch <= m->epoch[mi_equipo] && m->epoch[mi_equipo] > node->end_epoch) {
		snprintf(buf, n, "Superada en esta \xe9poca");
		return;
	}
	if (node && node->start_epoch <= m->epoch[mi_equipo]) {
		const ee_tech_node *requisito = ee_techtree_get(m->techtree, node->requires_tech);

		snprintf(buf, n, "Requiere investigar %s", requisito ? requisito->name : "?");
		return;
	}
	desde = node ? (int)node->start_epoch : epoca_desde(m, id);
	if (desde >= 0)
		snprintf(buf, n, "Disponible desde %s",
			hud_etiqueta(ee_economy_epoch_name((unsigned)desde)));
	else
		snprintf(buf, n, "No disponible");
}

/* Lo mismo para la casilla de epoca. */
static int estado_epoca(const ee_sk_match *m, char *motivo, size_t n)
{
	const char *siguiente = hud_etiqueta(ee_economy_epoch_name(m->epoch[mi_equipo] + 1));
	float coste[7] = { 0 };
	int faltan;

	switch (ee_sk_epoch_state(m, mi_equipo)) {
	case EE_EPOCA_OK:
		return EE_PLAY_ORDEN_LISTA;
	case EE_EPOCA_EN_CURSO:
		snprintf(motivo, n, "Avanzando a %s: faltan %d s", siguiente,
			(int)ceilf(m->avance[mi_equipo].falta));
		return EE_PLAY_ORDEN_ESPERA;
	case EE_EPOCA_SIN_CENTRO:
		snprintf(motivo, n, "Hace falta un centro de ciudad o un capitolio terminado");
		return EE_PLAY_ORDEN_BLOQUEADA;
	case EE_EPOCA_FALTAN_EDIFICIOS:
		faltan = ee_sk_epoch_buildings(m, mi_equipo) - m->edificios_nuevos[mi_equipo];
		snprintf(motivo, n, faltan == 1 ? "Construye %d edificio m\xe1s en esta \xe9poca" :
			"Construye %d edificios m\xe1s en esta \xe9poca", faltan);
		return EE_PLAY_ORDEN_BLOQUEADA;
	case EE_EPOCA_FALTAN_RECURSOS:
		(void)ee_sk_epoch_costs(m, mi_equipo, coste);
		(void)recursos_que_faltan(m, coste, motivo, n);
		return EE_PLAY_ORDEN_SIN_RECURSOS;
	default:
		snprintf(motivo, n, m->epoca_tope && m->epoch[mi_equipo] + 1 >= m->epoca_tope ?
			"Es la \xe9poca final de esta partida" : "Ya est\xe1s en la \xfaltima \xe9poca");
		return EE_PLAY_ORDEN_BLOQUEADA;
	}
}

/* Si la orden de la casilla se puede dar ahora (EE_PLAY_ORDEN_*) y, si no, el
 * motivo. Es la unica fuente: la usan la tarjeta, la ficha y los avisos. */
int estado_casilla(const play_game *g, int casilla, char *motivo, size_t n)
{
	const ee_sk_match *m = &g->skirmish;
	uint32_t ids[EE_SK_ROSTER_MAX], id;
	size_t total;
	float coste[7];
	int k = casilla;

	if (n)
		motivo[0] = '\0';
	if (casilla == EE_PLAY_CASILLA_INVESTIGA || casilla == EE_PLAY_CASILLA_PAGINA ||
		casilla == EE_PLAY_CASILLA_SIGUIENTE ||
		(casilla <= EE_PLAY_CASILLA_ELIGE && casilla > EE_PLAY_CASILLA_EDIFICIO))
		return EE_PLAY_ORDEN_LISTA;
	if (tecla_de_orden(casilla))
		return estado_orden(g, casilla, motivo, n);
	if (casilla == EE_PLAY_CASILLA_EPOCA)
		return estado_epoca(m, motivo, n);
	if (casilla <= EE_PLAY_CASILLA_EDIFICIO) {
		k = EE_PLAY_CASILLA_EDIFICIO - casilla;
		total = hud_lista_edificios(g, ids);
	} else {
		total = hud_unidades_pagina(g, ids);
	}
	if (k < 0 || (size_t)k >= total || ee_sk_team_cost(m, mi_equipo, ids[k], coste) != 0) {
		snprintf(motivo, n, casilla >= 0 && !total ? "Selecciona antes el edificio que la entrena" :
			"Esa orden no existe");
		return EE_PLAY_ORDEN_BLOQUEADA;
	}
	id = ids[k];
	if (casilla >= 0) /* con el recargo de la fabricacion inmediata */
		(void)ee_sk_queue_cost(m, mi_equipo, hud_quien_entrena(g, id), id, coste);
	if (!ee_sk_available(m, mi_equipo, id)) {
		motivo_no_disponible(m, id, motivo, n);
		return EE_PLAY_ORDEN_BLOQUEADA;
	}
	if (casilla < 0 && !hud_construye(g)) {
		snprintf(motivo, n, "Selecciona antes un ciudadano: son los que construyen");
		return EE_PLAY_ORDEN_ESPERA;
	}
	if (recursos_que_faltan(m, coste, motivo, n))
		return EE_PLAY_ORDEN_SIN_RECURSOS;
	if (casilla >= 0 && ee_sk_population(m, mi_equipo) + ee_sk_queue_population(m, mi_equipo) >= ee_sk_pop_cap(m, mi_equipo)) {
		snprintf(motivo, n, "Poblaci\xf3n al l\xedmite");
		return EE_PLAY_ORDEN_ESPERA;
	}
	if (casilla >= 0 && ee_sk_hero_kind(m, id) &&
		ee_sk_heroes(m, mi_equipo, ee_sk_hero_kind(m, id)) >= EE_SK_HEROES_TOPE) {
		snprintf(motivo, n, "Ya tienes un h\xe9roe %s", ee_sk_hero_kind(m, id) == EE_SK_GUERRERO ?
			"guerrero" : "estratega");
		return EE_PLAY_ORDEN_ESPERA;
	}
	if (casilla >= 0 && hud_quien_entrena(g, id) < 0) {
		/* ninguno de los seleccionados puede con otro */
		if (!ee_sk_hangar_room(m, hud_edificio(g), id))
			snprintf(motivo, n, "%s lleno: caben %d aviones",
				ee_sk_is_naval_plane(m, id) ? "Portaaviones" : "Aeropuerto", EE_SK_HANGAR);
		else
			snprintf(motivo, n, "La cola est\xe1 llena: caben %d", EE_SK_QUEUE);
		return EE_PLAY_ORDEN_ESPERA;
	}
	return EE_PLAY_ORDEN_LISTA;
}

/* Pasa la pagina de la tarjeta de ordenes; despues de la ultima, la primera. */
static void pasa_pagina(play_game *g, int cuantas)
{
	uint32_t ids[EE_SK_ROSTER_MAX];
	size_t n = hud_construye(g) ? hud_lista_edificios(g, ids) :
		hud_lista_unidades(g, ids, EE_SK_ROSTER_MAX);
	int paginas;

	if (!n)
		n = hud_lista_elige(g, ids, EE_SK_ROSTER_MAX);
	paginas = (int)((n + EE_PLAY_POR_PAGINA - 1) / EE_PLAY_POR_PAGINA);

	if (paginas < 1)
		paginas = 1;
	if (g->tarjeta_pagina >= paginas)
		g->tarjeta_pagina = paginas - 1;
	g->tarjeta_pagina = (g->tarjeta_pagina + cuantas + paginas) % paginas;
}

/* Selecciona el siguiente edificio propio de ese tipo y lleva alli la camara. */
static void siguiente_edificio(play_game *g, uint32_t id, char *aviso, size_t n_aviso)
{
	ee_sk_match *m = &g->skirmish;
	int total = (int)m->n_entities, k, cual = -1, puesto = 0, hay = 0;
	int desde = g->edificio_en >= 0 && g->edificio_en < total &&
		m->entities[g->edificio_en].type_id == id ? g->edificio_en : -1;

	for (k = 1; k <= total && cual < 0; k++) {
		const ee_sk_entity *e = &m->entities[(desde + k) % total];

		if (e->type_id == id && e->team == mi_equipo && ee_sk_produces(e))
			cual = (desde + k) % total;
	}
	if (cual < 0)
		return;
	for (k = 0; k < total; k++) {
		m->entities[k].selected = k == cual;
		if (m->entities[k].type_id == id && m->entities[k].team == mi_equipo &&
			ee_sk_produces(&m->entities[k])) {
			hay++;
			if (k == cual)
				puesto = hay;
		}
	}
	g->edificio_en = cual;
	g->edificio_ms = g->reloj_ms;
	g->tarjeta_pagina = 0;
	g->center_x = m->entities[cual].x;
	g->center_y = m->entities[cual].y;
	if (hay > 1)
		snprintf(aviso, n_aviso, "%s %d de %d", hud_nombre_objeto(m, id), puesto, hay);
	else
		snprintf(aviso, n_aviso, "%s", hud_nombre_objeto(m, id));
}

/* Encola la unidad de la casilla, empieza a avanzar de epoca, abre la investigacion o
 * entra en modo de construccion, y deja en `aviso` lo que paso o el motivo por
 * el que no se pudo. 0 si se hizo. */
int accion_casilla(play_game *g, int casilla, char *aviso, size_t n_aviso)
{
	ee_sk_match *m = &g->skirmish;
	uint32_t ids[EE_SK_ROSTER_MAX];
	char motivo[160];

	sonido_clic();
	g->aviso_error = 0;
	if (casilla == EE_PLAY_CASILLA_INVESTIGA) {
		g->modo_investigacion = !g->modo_investigacion;
		g->modo_ejercito = 0;
		g->investigacion_pagina = 0;
		aviso[0] = '\0'; /* el panel ya se ve */
		return 0;
	}
	if (casilla == EE_PLAY_CASILLA_PAGINA) {
		pasa_pagina(g, 1);
		aviso[0] = '\0';
		return 0;
	}
	if (casilla == EE_PLAY_CASILLA_SIGUIENTE ||
		(casilla <= EE_PLAY_CASILLA_ELIGE && casilla > EE_PLAY_CASILLA_EDIFICIO)) {
		int elegido = hud_edificio(g);
		uint32_t id = casilla != EE_PLAY_CASILLA_SIGUIENTE ?
			hud_tipo_elige(g, EE_PLAY_CASILLA_ELIGE - casilla) :
			elegido >= 0 ? m->entities[elegido].type_id : 0;

		aviso[0] = '\0';
		if (!id)
			return -1;
		if (casilla == EE_PLAY_CASILLA_SIGUIENTE)
			g->edificio_en = elegido;
		siguiente_edificio(g, id, aviso, n_aviso);
		return 0;
	}
	if (estado_casilla(g, casilla, motivo, sizeof motivo) != EE_PLAY_ORDEN_LISTA) {
		g->aviso_error = 1;
		snprintf(aviso, n_aviso, "%s", motivo);
		return -1;
	}
	if (tecla_de_orden(casilla)) {
		if (accion_orden(g, casilla, aviso, n_aviso) == 0)
			return 0;
	} else if (casilla == EE_PLAY_CASILLA_EPOCA) {
		float tarda = ee_sk_epoch_time(m, mi_equipo);

		if (manda_orden(g, &(ee_orden){ .que = EE_ORD_EPOCA }, NULL)) {
			snprintf(aviso, n_aviso, "Avanzando a %s: %d s",
				hud_etiqueta(ee_economy_epoch_name(m->epoch[mi_equipo] + 1)),
				(int)ceilf(tarda));
			return 0;
		}
	} else if (casilla <= EE_PLAY_CASILLA_EDIFICIO) {
		(void)hud_lista_edificios(g, ids);
		g->modo_construccion = ids[EE_PLAY_CASILLA_EDIFICIO - casilla];
		g->traza_muro = 0;
		aviso[0] = '\0'; /* la franja de avisos explica el modo mientras dura */
		return 0;
	} else {
		(void)hud_unidades_pagina(g, ids);
		if (manda_orden(g, &(ee_orden){ .que = EE_ORD_ENTRENA, .a = hud_quien_entrena(g, ids[casilla]),
			.b = (int)ids[casilla] }, NULL)) {
			snprintf(aviso, n_aviso, "En cola: %s", hud_nombre_objeto(m, ids[casilla]));
			return 0;
		}
	}
	g->aviso_error = 1;
	snprintf(aviso, n_aviso, "Ahora no se puede");
	return -1;
}

/* Escribe por que no se puede levantar `id`: `estado` y `estorbo` son los de
 * ee_sk_build_state. */
static void motivo_obra(const play_game *g, uint32_t id, int estado, int estorbo, char *buf,
		size_t n)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_economy_object *o;
	float coste[7];

	snprintf(buf, n, "Ah\xed no se puede construir");
	switch (estado) {
	case EE_SK_OBRA_NO_DISPONIBLE:
		motivo_no_disponible(m, id, buf, n);
		break;
	case EE_SK_OBRA_FALTAN_RECURSOS:
		if (ee_sk_team_cost(m, mi_equipo, id, coste) == 0)
			(void)recursos_que_faltan(m, coste, buf, n);
		break;
	case EE_SK_OBRA_FUERA_DEL_MAPA:
		snprintf(buf, n, "El edificio quedar\xed" "a fuera del mapa");
		break;
	case EE_SK_OBRA_SOBRE_EDIFICIO:
		snprintf(buf, n, "Encima de otro edificio: %s",
			hud_nombre_objeto(m, m->entities[estorbo].type_id));
		break;
	case EE_SK_OBRA_SOBRE_RECURSO:
		o = m->economy ? ee_economy_get(m->economy, m->sources[estorbo].object_id) : NULL;
		snprintf(buf, n, o && o->resource_type == EE_RESOURCE_WOOD ?
			"Encima de un \xe1rbol" : "Encima de un recurso");
		break;
	case EE_SK_OBRA_SOBRE_AGUA:
		snprintf(buf, n, "Encima del agua");
		break;
	case EE_SK_OBRA_SIN_ORILLA:
		snprintf(buf, n, "Aqu\xed no hay orilla: el puerto va en el agua, pegado a tierra");
		break;
	case EE_SK_OBRA_SIN_BORDE:
		snprintf(buf, n, "Va en el espacio, pegado a tierra: aqu\xed no hay borde");
		break;
	case EE_SK_OBRA_SIN_EXPLORAR:
		snprintf(buf, n, "Ah\xed no se ha explorado");
		break;
	case EE_SK_OBRA_NO_SE_VE:
		snprintf(buf, n, "Lo impide algo que ahora no se ve");
		break;
	case EE_SK_OBRA_SOBRE_ESPACIO:
		snprintf(buf, n, "En el espacio no hay d\xf3nde construir");
		break;
	case EE_SK_OBRA_SOBRE_RISCO:
		snprintf(buf, n, "En un risco no se puede construir");
		break;
	case EE_SK_OBRA_EN_CUESTA:
		snprintf(buf, n, "La pista necesita terreno llano");
		break;
	case EE_SK_OBRA_YA_HAY_MURO:
		snprintf(buf, n, "Ah\xed ya hay una muralla");
		break;
	case EE_SK_OBRA_SIN_MURALLA:
		snprintf(buf, n, "La puerta se abre en cinco tramos seguidos de muralla propia");
		break;
	default:
		break;
	}
}

/* EE_SK_MURALLA o EE_SK_PUERTA si es lo que se esta colocando, o 0. */
static int modo_muro(const play_game *g)
{
	const ee_sk_rule *rule = g->modo_construccion ? ee_sk_rule_of(&g->skirmish, g->modo_construccion) : NULL;

	return rule ? rule->muro : 0;
}

/* 1 si la muralla que se coloca es la empalizada. */
static int de_madera(const play_game *g)
{
	return g->modo_construccion == EE_SK_WOOD_WALL_ID;
}

static uint32_t muralla_elegida(const play_game *g)
{
	return de_madera(g) ? EE_SK_WOOD_WALL_ID : ee_sk_wall_type(&g->skirmish, mi_equipo, EE_SK_MURALLA);
}

/* Tramos de la muralla que se traza hasta el raton (o solo el de debajo, si aun
 * no se arrastra). Cuantos hay, y en `libres` los que se colocarian. */
static size_t plan_muralla(const play_game *g, int w, int h, ee_sk_wall_cell *tramos,
		size_t *libres)
{
	float x, y;
	size_t n, i;

	*libres = 0;
	if (modo_muro(g) != EE_SK_MURALLA || !g->raton_dentro ||
		(!g->traza_muro && hud_bloquea_raton(g, g->raton_x, g->raton_y, w, h)) ||
		desproyecta_terreno(g, g->raton_x, g->raton_y, w, h, &x, &y) != 0)
		return 0;
	n = ee_sk_wall_plan_of(&g->skirmish, mi_equipo, de_madera(g), g->traza_muro ? g->muro_x : x,
		g->traza_muro ? g->muro_y : y, x, y, tramos, EE_SK_WALL_CELLS);
	for (i = 0; i < n; i++)
		*libres += tramos[i].estado == EE_SK_OBRA_OK;
	return n;
}

/* Lo que se coloca o como se hace, mientras dura el modo de muralla o puerta.
 * 0 si no toca decir nada. */
int texto_muralla(const play_game *g, int w, int h, char *buf, size_t n)
{
	ee_sk_wall_cell tramos[EE_SK_WALL_CELLS];
	size_t total, libres;
	float coste[7];

	if (!modo_muro(g) || (g->aviso_ms > 0 && g->aviso_error))
		return 0;
	if (modo_muro(g) == EE_SK_PUERTA) {
		snprintf(buf, n, "Puerta: clic en una muralla, derecho o Esc termina");
		return 1;
	}
	total = plan_muralla(g, w, h, tramos, &libres);
	if (!g->traza_muro || !total) {
		snprintf(buf, n, "Muralla: arrastra para trazarla, derecho o Esc termina");
		return 1;
	}
	if (ee_sk_team_cost(&g->skirmish, mi_equipo, muralla_elegida(g), coste) != 0)
		return 0;
	snprintf(buf, n, "Muralla: %lu de %lu tramos, %.0f de %s", (unsigned long)libres,
		(unsigned long)total, (double)(coste[de_madera(g) ? EE_RESOURCE_WOOD : EE_RESOURCE_STONE] *
		(float)libres), de_madera(g) ? "madera" : "piedra");
	return 1;
}

/* Encaja la obra en las celdas; una granja junto a un granero propio, en el hueco libre que
 * tenga mas cerca. */
static void encaja_obra(const ee_sk_match *m, uint32_t id, float *x, float *y)
{
	if (!ee_sk_is_farm(id) || !ee_sk_farm_site(m, mi_equipo, x, y))
		ee_sk_snap_site(m, id, x, y);
}

/* Edificio elegido y sitio, ya encajado en las celdas, que tendria la obra con
 * el raton donde esta. 0 si el raton apunta al terreno. */
static int sitio_bajo_raton(const play_game *g, int w, int h, float *x, float *y)
{
	if (!g->modo_construccion || !g->raton_dentro ||
		hud_bloquea_raton(g, g->raton_x, g->raton_y, w, h) ||
		desproyecta_terreno(g, g->raton_x, g->raton_y, w, h, x, y) != 0)
		return -1;
	encaja_obra(&g->skirmish, g->modo_construccion, x, y);
	return 0;
}

/* Por que no se coloca ese tramo de muralla. */
static void motivo_tramo(const play_game *g, const ee_sk_wall_cell *t, char *buf, size_t n)
{
	uint32_t tipo = muralla_elegida(g);
	ee_sk_footprint h;
	int estorbo = -1;

	ee_sk_footprint_at(&g->skirmish, tipo, t->x, t->y, 0.0f, 0.0f, &h);
	if (t->estado == EE_SK_OBRA_SOBRE_EDIFICIO || t->estado == EE_SK_OBRA_SOBRE_RECURSO)
		(void)ee_sk_site_state(&g->skirmish, &h, &estorbo);
	motivo_obra(g, tipo, t->estado, estorbo, buf, n);
}

/* 1 si se esta eligiendo sitio y el que hay bajo el raton no vale; escribe el
 * motivo. */
int motivo_sitio(const play_game *g, int w, int h, char *buf, size_t n)
{
	float x, y;
	int estado, estorbo;

	if (g->traza_muro) {
		/* un trazo vale mientras deje algun tramo; si no, lo que diga el ultimo */
		ee_sk_wall_cell tramos[EE_SK_WALL_CELLS];
		size_t libres, total = plan_muralla(g, w, h, tramos, &libres);

		if (!total || libres)
			return 0;
		motivo_tramo(g, &tramos[total - 1], buf, n);
		return 1;
	}
	if (sitio_bajo_raton(g, w, h, &x, &y) != 0)
		return 0;
	if (modo_muro(g) == EE_SK_PUERTA) {
		float celdas[EE_PUERTA_CELDAS][2];

		estado = ee_sk_gate_plan(&g->skirmish, mi_equipo, x, y, celdas);
		if (estado == EE_SK_OBRA_OK)
			return 0;
		motivo_obra(g, ee_sk_wall_type(&g->skirmish, mi_equipo, EE_SK_PUERTA), estado, -1, buf, n);
		return 1;
	}
	estado = ee_sk_build_state(&g->skirmish, mi_equipo, g->modo_construccion, x, y, &estorbo);
	if (estado == EE_SK_OBRA_OK)
		return 0;
	motivo_obra(g, g->modo_construccion, estado, estorbo, buf, n);
	return 1;
}

/* Quien levanta una obra: la seleccion o, si no hay, el primer ciudadano en
 * reposo. Devuelve cuantos son. */
static size_t obreros(const play_game *g, int *sel)
{
	const ee_sk_match *m = &g->skirmish;
	size_t n = 0, i;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].team == mi_equipo && m->entities[i].selected &&
			ee_sk_is_builder(m, &m->entities[i]))
			sel[n++] = (int)i;
	if (!n) {
		/* sin seleccion: el primer ciudadano en reposo */
		for (i = 0; i < m->n_entities; i++)
			if (m->entities[i].team == mi_equipo && ee_sk_is_builder(m, &m->entities[i]) &&
				m->entities[i].state == EE_SK_IDLE) {
				sel[n++] = (int)i;
				break;
			}
	}
	return n;
}

/* Coloca la obra del edificio elegido en (x, y). */
void coloca_obra(play_game *g, float x, float y, char *aviso, size_t n_aviso)
{
	ee_sk_match *m = &g->skirmish;
	int sel[EE_SK_MAX_ENTITIES];
	size_t n = obreros(g, sel);
	int estado, estorbo;

	g->aviso_error = 1;
	/* una mejora puede acabar con la obra elegida y sin colocar */
	g->modo_construccion = ee_sk_current(m, mi_equipo, g->modo_construccion);
	if (!n) {
		snprintf(aviso, n_aviso, "No hay ning\xfan ciudadano libre para construir");
		return;
	}
	if (modo_muro(g) == EE_SK_PUERTA) {
		float celdas[EE_PUERTA_CELDAS][2];

		estado = ee_sk_gate_plan(m, mi_equipo, x, y, celdas);
		if (estado != EE_SK_OBRA_OK) {
			motivo_obra(g, ee_sk_wall_type(m, mi_equipo, EE_SK_PUERTA), estado, -1, aviso, n_aviso);
			return;
		}
		(void)manda_orden(g, &(ee_orden){ .que = EE_ORD_PUERTA, .x = x, .y = y, .sel = sel, .n = n }, NULL);
		g->aviso_error = 0;
		snprintf(aviso, n_aviso, "Puerta en marcha");
		return;
	}
	encaja_obra(m, g->modo_construccion, &x, &y);
	estado = ee_sk_build_state(m, mi_equipo, g->modo_construccion, x, y, &estorbo);
	if (estado != EE_SK_OBRA_OK) {
		motivo_obra(g, g->modo_construccion, estado, estorbo, aviso, n_aviso);
		return;
	}
	if (!manda_orden(g, &(ee_orden){ .que = EE_ORD_CONSTRUYE, .a = (int)g->modo_construccion, .x = x,
		.y = y, .sel = sel, .n = n }, NULL)) {
		snprintf(aviso, n_aviso, "No caben m\xe1s edificios en la partida");
		return;
	}
	g->aviso_error = 0;
	snprintf(aviso, n_aviso, "Obra en marcha");
}

/* Coloca la muralla trazada de (x0, y0) a (x1, y1). */
void coloca_muralla(play_game *g, float x0, float y0, float x1, float y1, char *aviso,
		size_t n_aviso)
{
	ee_sk_match *m = &g->skirmish;
	ee_sk_wall_cell tramos[EE_SK_WALL_CELLS];
	int sel[EE_SK_MAX_ENTITIES], puestos;
	size_t n = obreros(g, sel), total;
	ee_orden_resultado r;

	g->aviso_error = 1;
	if (!n) {
		snprintf(aviso, n_aviso, "No hay ning\xfan ciudadano libre para construir");
		return;
	}
	total = ee_sk_wall_plan_of(m, mi_equipo, de_madera(g), x0, y0, x1, y1, tramos, EE_SK_WALL_CELLS);
	(void)manda_orden(g, &(ee_orden){ .que = EE_ORD_MURALLA, .a = de_madera(g), .x = x0, .y = y0, .x2 = x1, .y2 = y1,
		.sel = sel, .n = n }, &r);
	puestos = r.valor;
	if (puestos <= 0) {
		snprintf(aviso, n_aviso, "No caben m\xe1s edificios en la partida");
		if (total && tramos[total - 1].estado != EE_SK_OBRA_OK)
			motivo_tramo(g, &tramos[total - 1], aviso, n_aviso);
		return;
	}
	g->aviso_error = 0;
	snprintf(aviso, n_aviso, puestos == 1 ? "Muralla en marcha: 1 tramo" :
		"Muralla en marcha: %d tramos", puestos);
}

/* A quien se apunta con el raton, ademas de un jugador. */
#define EQUIPO_ENEMIGOS (-1) /* los de mi_equipo */
#define EQUIPO_AJENOS (-2)   /* todos menos mi_equipo */

static int es_de(const ee_sk_match *m, const ee_sk_entity *e, int team)
{
	return team == EQUIPO_ENEMIGOS ? ee_sk_enemigos(m, mi_equipo, e->team) :
		team == EQUIPO_AJENOS ? e->team != mi_equipo : e->team == team;
}

/* Edificio del equipo que se ve bajo el raton: el pixel cae en su huella, o en lo que se
 * levanta sobre ella. El de mas cerca de la camara si se tapan. -1 si no hay. */
static int edificio_bajo_el_raton(const play_game *g, int mx, int my, int w, int h, int team)
{
	const ee_sk_match *m = &g->skirmish;
	int mejor = -1, mejor_y = 0, k, sx, sy, arriba;
	float x, y;
	size_t i;

	if (desproyecta_terreno(g, mx, my, w, h, &x, &y) != 0)
		return -1;
	/* una celda de alto en pantalla, ahi mismo */
	proyecta_xy(g, x, y, altura_xy(&g->terrain, x, y) + 1.0f, w, h, &sx, &arriba);
	arriba = my - arriba;
	for (k = 0; k < 4 && mejor < 0; k++) {
		if (k && desproyecta_terreno(g, mx, my + k * arriba / 4, w, h, &x, &y) != 0)
			break;
		for (i = 0; i < m->n_entities; i++) {
			const ee_sk_entity *e = &m->entities[i];
			ee_sk_footprint f;
			float a, b;

			if (!e->alive || !e->building || e->muro || !es_de(m, e, team) ||
				(m->guion && ee_sk_es_marcador(e->type_id)) ||
				fabsf(e->x - x) > 12.0f || fabsf(e->y - y) > 12.0f ||
				(team != mi_equipo && !ee_sk_can_see(m, mi_equipo, e)))
				continue;
			ee_sk_footprint_of(m, e, &f);
			a = (x - f.x) * f.eje_x + (y - f.y) * f.eje_y;
			b = (y - f.y) * f.eje_x - (x - f.x) * f.eje_y;
			if (fabsf(a) > f.medio_a || fabsf(b) > f.medio_b)
				continue;
			proyecta_entidad(g, e, w, h, &sx, &sy);
			if (mejor < 0 || sy > mejor_y) {
				mejor = (int)i;
				mejor_y = sy;
			}
		}
	}
	return mejor;
}

/* Entidad del equipo a la que apunta el pixel, o -1. */
static int entidad_cercana_de(const play_game *g, int mx, int my, int w, int h, int team,
		int transportes)
{
	int mejor = -1, mejor_d2 = 0;
	size_t i;

	for (i = 0; i < g->skirmish.n_entities; i++) {
		const ee_sk_entity *e = &g->skirmish.entities[i];
		int sx, sy, dx, dy, d2, radio;

		if (!e->alive || !es_de(&g->skirmish, e, team) ||
			(g->skirmish.guion && ee_sk_es_marcador(e->type_id)) ||
			ee_sk_hidden(&g->skirmish, e) || (team != mi_equipo &&
			!ee_sk_can_see(&g->skirmish, mi_equipo, e)) ||
			(transportes && !ee_sk_transport_slots(&g->skirmish, e)))
			continue;
		proyecta_entidad(g, e, w, h, &sx, &sy);
		dx = sx - mx;
		dy = sy - my;
		/* radio de captura en pixeles: menor para las unidades, que se
		 * dibujan mas pequenas que los edificios; un barco es grande */
		radio = e->building || ee_sk_is_vessel(&g->skirmish, e) ? 26 : 16;
		/* lo que queda detras de la camara se proyecta lejisimos: su distancia al
		 * cuadrado no cabe en un entero */
		if (abs(dx) > radio || abs(dy) > radio)
			continue;
		d2 = dx * dx + dy * dy;
		if (d2 > radio * radio)
			continue;
		if (mejor < 0 || d2 < mejor_d2) {
			mejor_d2 = d2;
			mejor = (int)i;
		}
	}
	if (mejor < 0 && !transportes)
		mejor = edificio_bajo_el_raton(g, mx, my, w, h, team);
	/* una puerta se maneja por su celda central */
	if (mejor >= 0 && g->skirmish.entities[mejor].grupo) {
		const ee_sk_entity *e = &g->skirmish.entities[mejor];

		for (i = 0; i < g->skirmish.n_entities; i++) {
			const ee_sk_entity *o = &g->skirmish.entities[i];

			if (o->alive && o->team == e->team && o->grupo == e->grupo &&
				o->puerta == EE_PUERTA_CELDAS / 2 + 1)
				return (int)i;
		}
	}
	return mejor;
}

/* Lo que hay del equipo bajo el raton, o -1. Del rival, solo lo que el jugador ve. */
static int entidad_cercana(const play_game *g, int mx, int my, int w, int h, int team)
{
	return entidad_cercana_de(g, mx, my, w, h, team, 0);
}

static void pinta_huella(const play_game *g, ee_framebuffer *fb, const ee_sk_footprint *h,
		int grosor, uint32_t color, int relleno);

/* Entidad que recibiria el clic en la posicion del raton, o -1: una propia se
 * selecciona y una rival se ataca. */
int entidad_bajo_raton(const play_game *g, int w, int h)
{
	int i;

	if (!g->raton_dentro || g->modo_construccion || g->arrastra_minimapa ||
		g->recuadro == EE_PLAY_RECUADRO_ABIERTO ||
		hud_bloquea_raton(g, g->raton_x, g->raton_y, w, h))
		return -1;
	i = entidad_cercana(g, g->raton_x, g->raton_y, w, h, mi_equipo);
	return i >= 0 ? i : entidad_cercana(g, g->raton_x, g->raton_y, w, h, EQUIPO_AJENOS);
}

/* Fuente del mapa bajo el raton si no hay encima ninguna entidad, o -1. */
int recurso_bajo_raton(const play_game *g, int w, int h)
{
	if (!g->raton_dentro || g->modo_construccion || g->arrastra_minimapa ||
		g->recuadro == EE_PLAY_RECUADRO_ABIERTO ||
		hud_bloquea_raton(g, g->raton_x, g->raton_y, w, h) || entidad_bajo_raton(g, w, h) >= 0)
		return -1;
	return recurso_cercano(g, g->raton_x, g->raton_y, w, h);
}

static int algo_propio_elegido(const ee_sk_match *m)
{
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].team == mi_equipo && m->entities[i].selected)
			return 1;
	return 0;
}

/* Fuente elegida con un clic, o -1: se olvida al agotarse o al elegir algo propio. */
int recurso_elegido(const play_game *g)
{
	const ee_sk_match *m = &g->skirmish;

	if (!g->escaramuza || g->recurso_en < 0 || (size_t)g->recurso_en >= m->n_sources ||
		recurso_agotado(g, g->recurso_en) || algo_propio_elegido(m))
		return -1;
	return g->recurso_en;
}

/* Unidad o edificio de otro jugador elegido con un clic, o -1: se olvida al caer, al dejar de
 * verse, al cambiar de tipo o de bando a este y al elegir algo propio. */
int ajeno_elegido(const play_game *g)
{
	const ee_sk_match *m = &g->skirmish;
	const ee_sk_entity *e;

	if (!g->escaramuza || g->ajeno_en < 0 || (size_t)g->ajeno_en >= m->n_entities)
		return -1;
	e = &m->entities[g->ajeno_en];
	return e->alive && e->team != mi_equipo && e->type_id == g->ajeno_tipo && !ee_sk_hidden(m, e) &&
		ee_sk_can_see(m, mi_equipo, e) && !algo_propio_elegido(m) ? g->ajeno_en : -1;
}

/* Area en la que las casas de la capital suman moral: al elegir donde va una casa
 * o con la capital seleccionada. Y hasta donde llega la de los heroes guerreros elegidos. */
static void pinta_areas_moral(const play_game *g, ee_framebuffer *fb)
{
	const ee_sk_match *m = &g->skirmish;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		float radio = e->alive && e->team == mi_equipo && !e->under_construction ?
			ee_sk_morale_radius(m, e->type_id) : 0.0f;

		if (radio > 0.0f && (e->selected || g->modo_construccion == EE_SK_HOUSE_ID))
			aro_terreno(g, fb, e->x, e->y, radio, 0, 104, HUD_ACENTO, 230);
		if (e->alive && e->team == mi_equipo && e->selected && !e->building && !ee_sk_aboard(e) &&
			ee_sk_aura(m, e->type_id, &radio) && radio > 0.0f)
			aro_terreno(g, fb, e->x, e->y, radio, 0, 104, HUD_ACENTO, 230);
	}
}

/* Hasta donde curan los hospitales y los medicos: los seleccionados y, al elegir sitio
 * para un hospital, todos los que hay y el que se va a poner. */
static void pinta_areas_cura(const play_game *g, ee_framebuffer *fb)
{
	const ee_sk_match *m = &g->skirmish;
	float nuevo = g->modo_construccion ?
		ee_sk_heal_radius(m, mi_equipo, g->modo_construccion, 1) : 0.0f, x, y;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];
		float radio;

		if (!e->alive || e->team != mi_equipo || e->under_construction ||
			!(e->selected || (nuevo > 0.0f && e->building)))
			continue;
		radio = ee_sk_heal_radius(m, mi_equipo, e->type_id, e->building);
		if (radio > 0.0f)
			aro_terreno(g, fb, e->x, e->y, radio, 0, e->selected ? 104 : 56, 0x6fe09bu, 230);
	}
	if (nuevo > 0.0f && sitio_bajo_raton(g, fb->width, fb->height, &x, &y) == 0)
		aro_terreno(g, fb, x, y, nuevo, 0, 104, 0x6fe09bu, 230);
}

/* Las zonas de templos y universidades y donde caeria la calamidad que se esta apuntando. */
static void pinta_religion(const play_game *g, ee_framebuffer *fb, int encima)
{
	float x = 0.0f, y = 0.0f;
	int hay;

	hay = g->modo_construccion ? sitio_bajo_raton(g, fb->width, fb->height, &x, &y) == 0 :
		religion_modo(g->modo_marcha) && g->raton_dentro &&
		!hud_bloquea_raton(g, g->raton_x, g->raton_y, fb->width, fb->height) &&
		desproyecta_terreno(g, g->raton_x, g->raton_y, fb->width, fb->height, &x, &y) == 0;
	religion_pinta_zonas(g, fb, hay, x, y);
	religion_pinta_apunte(g, fb, encima, hay, x, y);
}

/* Los puntos de moral de una unidad, repartidos por su anillo. */
static void pinta_puntos_moral(const play_game *g, ee_framebuffer *fb, const ee_sk_entity *e,
		int moral, float radio)
{
	int i, x, y;

	if (moral <= 0)
		return;
	radio = radio_visible(g, fb, e->x, e->y, 1.25f * radio, 16);
	for (i = 0; i < moral && i < 4; i++) {
		float px = e->x + hud_anillo[i * 4 + 2][0] * radio;
		float py = e->y + hud_anillo[i * 4 + 2][1] * radio;

		proyecta_xy(g, px, py, altura_xy(&g->terrain, px, py) + 0.03f, fb->width, fb->height,
			&x, &y);
		disco(fb, x, y, 3, 15, 20, 28);
		disco(fb, x, y, 2, 255, 214, 92);
	}
}

/* Marcas de las entidades. Solo hay anillo en lo seleccionado y bajo el raton,
 * y barra en lo que ademas esta herido o en obras: con una barra fija en cada
 * entidad, las murallas y la decoracion vistas de lejos eran una mancha. */
static void pinta_entidades_marcadores(play_game *g, ee_framebuffer *fb, const play_view *v)
{
	int encima = entidad_bajo_raton(g, fb->width, fb->height), n_sel = 0;
	int fuente = recurso_elegido(g), ajeno = ajeno_elegido(g);
	size_t i;

	if (fuente >= 0)
		aro_terreno(g, fb, g->skirmish.sources[fuente].x, g->skirmish.sources[fuente].y, 0.45f, 9,
			112, HUD_ACENTO, 255);

	pinta_areas_moral(g, fb);
	pinta_areas_cura(g, fb);
	pinta_religion(g, fb, encima);
	for (i = 0; i < g->skirmish.n_entities; i++)
		n_sel += g->skirmish.entities[i].alive && g->skirmish.entities[i].selected;
	for (i = 0; i < g->skirmish.n_entities; i++) {
		const ee_sk_entity *e = &g->skirmish.entities[i];
		int con_modelo = g->entidad_dibujada && i < EE_SK_MAX_ENTITIES &&
			g->entidad_dibujada[i];
		uint32_t equipo = color_de_equipo(g, e->team);
		play_model *pm;
		float radio, alto, radio_px, z, poder;
		int x, y, w, senalada = (int)i == encima || (int)i == ajeno;

		if (!e->alive || !escena_se_dibuja(&g->skirmish, e))
			continue;
		proyecta_entidad(g, e, fb->width, fb->height, &x, &y);
		if (x < -400 || y < -400 || x > fb->width + 400 || y > fb->height + 400)
			continue;
		if (tramo_sin_empezar(e)) {
			ee_sk_footprint sitio;

			ee_sk_footprint_of(&g->skirmish, e, &sitio);
			pinta_huella(g, fb, &sitio, 48, equipo, 60);
			if (!e->selected && !senalada)
				continue;
		} else if (e->puerta && e->puerta != EE_PUERTA_CELDAS / 2 + 1) {
			continue; /* el estado de la puerta va en su centro */
		} else if (!con_modelo) {
			if (e->building) {
				hud_rect(fb, x - 8, y - 8, 16, 16, 0x0f141cu, 255);
				hud_rect(fb, x - 6, y - 6, 12, 12, equipo, 255);
			} else {
				disco(fb, x, y, 6, 15, 20, 28);
				disco(fb, x, y, 4, (unsigned char)(equipo >> 16),
					(unsigned char)(equipo >> 8), (unsigned char)equipo);
			}
		}
		if (!e->selected && !senalada && !e->under_construction && !(e->hp < e->max_hp))
			continue;
		/* tamano del modelo sobre el suelo y altura de su cima */
		radio = e->building ? 0.8f : 0.14f;
		alto = e->building ? 0.7f : 0.27f;
		pm = con_modelo ? modelo_entidad(g, e) : NULL;
		if (pm) {
			float k = escala_modelo(g, e->type_id, e->building);

			radio = 0.55f * k * fmaxf(pm->max[0] - pm->min[0], pm->max[1] - pm->min[1]);
			alto = k * pm->max[2];
		}
		if (e->puerta)
			radio = 0.5f * EE_PUERTA_CELDAS * EE_SK_CELDA_JUEGO;
		if (e->selected)
			aro_terreno(g, fb, e->x, e->y, radio, 7, 112, HUD_ACENTO, 255);
		else if (senalada)
			aro_terreno(g, fb, e->x, e->y, radio, 7, (int)i == ajeno ? 112 : 80, equipo,
				(int)i == ajeno ? 255 : 200);
		if (e->selected || senalada)
			pinta_puntos_moral(g, fb, e, ee_sk_morale(&g->skirmish, (int)i), radio);
		/* en un grupo, la barra solo dice algo de quien esta herido */
		poder = fmaxf(ee_sk_power_max(&g->skirmish, e->type_id),
			ee_sk_civ_power_max(&g->skirmish, e->team, e->type_id));
		if (n_sel > 1 && !senalada && !e->under_construction && !(e->hp < e->max_hp) && !(poder > 0.0f))
			continue;
		z = altura_xy(&g->terrain, e->x, e->y) + e->altura;
		if (!encuadra(v, e->x, e->y, z, radio, &radio_px))
			continue;
		proyecta_xy(g, e->x, e->y, z + alto, fb->width, fb->height, &x, &y);
		w = radio_px < 9.0f ? 18 : (radio_px > 28.0f ? 56 : (int)(radio_px * 2.0f));
		hud_barra_mundo(fb, x, y - 8, w, e->hp, e->max_hp, 0);
		if (e->under_construction && e->build_total > 0.0f)
			hud_barra_mundo(fb, x, y - 13, w, e->build_total - e->build_left,
				e->build_total, 1);
		/* el poder de los religiosos y el que da la civilizacion, y lo que llevan de una
		 * conversion o de concentrarse */
		if (e->team == mi_equipo && poder > 0.0f)
			hud_barra_color(fb, x, y - 13, w, e->poder, poder, 0xc79bffu);
		if (e->team == mi_equipo && ee_sk_preaching(e) > 0.0f)
			hud_barra_mundo(fb, x, y - 18, w, ee_sk_preaching(e), 1.0f, 1);
	}
}

/* Punto de la huella con a y b de -1 a 1, en dieciseisavos de pixel. */
static void proyecta_huella(const play_game *g, const ee_framebuffer *fb,
		const ee_sk_footprint *h, float a, float b, int *sx, int *sy)
{
	float x = h->x + a * h->medio_a * h->eje_x - b * h->medio_b * h->eje_y;
	float y = h->y + a * h->medio_a * h->eje_y + b * h->medio_b * h->eje_x;

	proyecta_xy(g, x, y, altura_xy(&g->terrain, x, y) + 0.03f, fb->width * 16,
		fb->height * 16, sx, sy);
}

/* Huella sobre el relieve: el borde y, con `relleno`, el interior. */
static void pinta_huella(const play_game *g, ee_framebuffer *fb, const ee_sk_footprint *h,
		int grosor, uint32_t color, int relleno)
{
	static const float esquina[5][2] = {
		{ -1.0f, -1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f }, { -1.0f, 1.0f }, { -1.0f, -1.0f }
	};
	int sx[16], sy[16], i, j, k;

	for (i = 0; relleno && i < 4; i++)
		for (j = 0; j < 4; j++) {
			for (k = 0; k < 4; k++)
				proyecta_huella(g, fb, h, -0.75f + 0.5f * (float)i + 0.25f * esquina[k][0],
					-0.75f + 0.5f * (float)j + 0.25f * esquina[k][1], &sx[k], &sy[k]);
			rellena_cuadrilatero(fb, sx, sy, color, relleno);
		}
	for (i = 0; i < 16; i++) {
		const float *p = esquina[i / 4], *q = esquina[i / 4 + 1];
		float t = 0.25f * (float)(i % 4);

		proyecta_huella(g, fb, h, p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t,
			&sx[i], &sy[i]);
	}
	hud_aro(fb, sx, sy, grosor + 96, 0x0f141cu, 90);
	hud_aro(fb, sx, sy, grosor, color, 255);
}

/* Verde si el tramo se coloca, claro si ya hay muralla y rojo si no se puede. */
static uint32_t color_tramo(int estado)
{
	return estado == EE_SK_OBRA_OK ? 0x5fcf8eu :
		estado == EE_SK_OBRA_YA_HAY_MURO ? 0xbcdcffu : 0xf0705fu;
}

/* Vista previa de la obra: su huella en el terreno bajo el raton mientras se
 * elige donde colocar el edificio. Verde si ahi se puede construir y rojo si no;
 * en ese caso se marca tambien la huella de lo que estorba. El motivo lo dice la
 * franja de avisos. */
static void pinta_vista_previa(play_game *g, ee_framebuffer *fb)
{
	const ee_sk_match *m = &g->skirmish;
	ee_sk_footprint h, otra;
	float x, y, dir_x, dir_y;
	int estado, estorbo;

	if (modo_muro(g) == EE_SK_MURALLA) {
		ee_sk_wall_cell tramos[EE_SK_WALL_CELLS];
		size_t libres, n = plan_muralla(g, fb->width, fb->height, tramos, &libres), i;

		for (i = 0; i < n; i++) {
			ee_sk_footprint_at(m, g->modo_construccion, tramos[i].x, tramos[i].y, 0.0f,
				0.0f, &h);
			pinta_huella(g, fb, &h, 72, color_tramo(tramos[i].estado), 110);
		}
		return;
	}
	if (sitio_bajo_raton(g, fb->width, fb->height, &x, &y) != 0)
		return;
	if (modo_muro(g) == EE_SK_PUERTA) {
		float celdas[EE_PUERTA_CELDAS][2];
		int i;

		estado = ee_sk_gate_plan(m, mi_equipo, x, y, celdas);
		for (i = 0; estado == EE_SK_OBRA_OK && i < EE_PUERTA_CELDAS; i++) {
			ee_sk_footprint_at(m, g->modo_construccion, celdas[i][0], celdas[i][1], 0.0f,
				0.0f, &h);
			pinta_huella(g, fb, &h, 72, color_tramo(estado), 110);
		}
		if (estado != EE_SK_OBRA_OK) {
			ee_sk_footprint_at(m, g->modo_construccion, x, y, 0.0f, 0.0f, &h);
			pinta_huella(g, fb, &h, 72, color_tramo(estado), 110);
		}
		return;
	}
	estado = ee_sk_build_state(m, mi_equipo, g->modo_construccion, x, y, &estorbo);
	if (estado == EE_SK_OBRA_SOBRE_EDIFICIO) {
		ee_sk_footprint_of(m, &m->entities[estorbo], &otra);
		pinta_huella(g, fb, &otra, 80, HUD_ACENTO, 0);
	} else if (estado == EE_SK_OBRA_SOBRE_RECURSO) {
		ee_sk_footprint_at(m, m->sources[estorbo].object_id, m->sources[estorbo].x,
			m->sources[estorbo].y, 0.0f, 0.0f, &otra);
		pinta_huella(g, fb, &otra, 80, HUD_ACENTO, 0);
	}
	ee_sk_site_dir(m, g->modo_construccion, x, y, &dir_x, &dir_y);
	ee_sk_footprint_at(m, g->modo_construccion, x, y, dir_x, dir_y, &h);
	pinta_huella(g, fb, &h, 112, estado == EE_SK_OBRA_OK ? 0x5fcf8eu : 0xf0705fu, 90);
}

/* Recuadro de seleccion, por debajo de los paneles. */
static void pinta_recuadro(const play_game *g, ee_framebuffer *fb)
{
	int x0 = g->recuadro_x, y0 = g->recuadro_y, x1 = g->raton_x, y1 = g->raton_y, k;

	if (g->recuadro != EE_PLAY_RECUADRO_ABIERTO)
		return;
	if (x0 > x1) {
		k = x0;
		x0 = x1;
		x1 = k;
	}
	if (y0 > y1) {
		k = y0;
		y0 = y1;
		y1 = k;
	}
	hud_rect(fb, x0, y0, x1 - x0, y1 - y0, HUD_ACENTO, 34);
	for (k = 0; k < 2; k++) {
		/* una linea oscura por fuera para que se vea tambien sobre la nieve */
		uint32_t color = k ? HUD_ACENTO : 0x0f141cu;
		int d = k ? 0 : 1, alfa = k ? 255 : 130;

		hud_rect(fb, x0 - d, y0 - d, x1 - x0 + 2 * d + 1, 1, color, alfa);
		hud_rect(fb, x0 - d, y1 + d, x1 - x0 + 2 * d + 1, 1, color, alfa);
		hud_rect(fb, x0 - d, y0 - d + 1, 1, y1 - y0 + 2 * d - 1, color, alfa);
		hud_rect(fb, x1 + d, y0 - d + 1, 1, y1 - y0 + 2 * d - 1, color, alfa);
	}
}

/* Un aro en el suelo y una bandera. */
static void pinta_bandera(const play_game *g, ee_framebuffer *fb, float x, float y, uint32_t color)
{
	float z = altura_xy(&g->terrain, x, y);
	int x0, y0, x1, y1, vx[4], vy[4], grueso, alto;

	aro_terreno(g, fb, x, y, 0.3f, 7, 176, color, 230);
	proyecta_xy(g, x, y, z, fb->width, fb->height, &x0, &y0);
	proyecta_xy(g, x, y, z + 0.9f, fb->width, fb->height, &x1, &y1);
	if (x0 < 0 || y0 < 0 || x0 >= fb->width || y1 >= fb->height)
		return;
	alto = y0 - y1 > 22 ? y0 - y1 : 22;
	y1 = y0 - alto;
	/* el relleno va en dieciseisavos de pixel */
	x0 *= 16;
	y0 *= 16;
	y1 *= 16;
	alto *= 16;
	grueso = alto / 28 + 8;
	vx[0] = vx[3] = x0 - grueso;
	vx[1] = vx[2] = x0 + grueso;
	vy[0] = vy[1] = y1;
	vy[2] = vy[3] = y0;
	rellena_cuadrilatero(fb, vx, vy, 0xe8edf2u, 255);
	vx[0] = vx[3] = x0 + grueso;
	vx[1] = vx[2] = x0 + grueso + alto / 2;
	vy[0] = y1;
	vy[1] = y1 + alto / 8;
	vy[2] = y1 + alto / 4;
	vy[3] = y1 + 3 * alto / 8;
	rellena_cuadrilatero(fb, vx, vy, color, 255);
}

/* Los puntos de reunion de lo seleccionado: el del edificio y, en las bases aereas, los de cada
 * clase de avion que no coincidan con el. */
static void pinta_reuniones(const play_game *g, ee_framebuffer *fb)
{
	const ee_sk_match *m = &g->skirmish;
	size_t i;
	int k;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive || e->team != mi_equipo || !e->selected)
			continue;
		for (k = 0; k < EE_SK_AIRE_CLASES; k++)
			if ((e->aire_reunion >> k & 1u) && !(e->reunion && e->aire_x[k] == e->reunion_x &&
				e->aire_y[k] == e->reunion_y))
				pinta_bandera(g, fb, e->aire_x[k], e->aire_y[k], hangar_color[k]);
		if (e->reunion)
			pinta_bandera(g, fb, e->reunion_x, e->reunion_y, 0x5ad27au);
	}
}

/* Dibuja un fotograma completo de la escaramuza en `fb`. */
void render_escaramuza(play_game *g, ee_framebuffer *fb)
{
	play_view v;

	banco_marca(NULL);
	prepara_vista(g, &v, fb->width, fb->height);
	g->n_model_draws = 0;
	g->n_model_tris = 0;
	efectos_avanza(g); /* mira la partida entera; lo que no se ve lo calla al dibujar */
	ee_sk_view_begin(&g->skirmish, mi_equipo); /* desde aqui solo existe lo que sabe el jugador */
	banco_marca("efectos");
	pinta_escena(g, fb, &v);
	nuclear_pinta_destello(g, fb);
	if (campana_cine(g)) { /* sin marcas ni paneles */
		niebla_pinta(g, fb, &v);
		campana_pinta(g, fb);
		ee_sk_view_end(&g->skirmish);
		return;
	}
	pinta_recursos(g, fb, &v);
	banco_marca("marcadores");
	niebla_pinta(g, fb, &v);
	banco_marca("niebla");
	poderes_pinta_zonas(g, fb);
	religion_pinta_ausentes(g, fb);
	pinta_entidades_marcadores(g, fb, &v);
	pinta_reuniones(g, fb);
	misil_pinta(g, fb);
	pinta_vista_previa(g, fb);
	pinta_recuadro(g, fb);
	banco_marca("marcadores");
	hud_escaramuza(g, fb);
	poderes_pinta(g, fb);
	campana_pinta(g, fb);
	banco_marca("panel");
	ee_sk_view_end(&g->skirmish);
}

/* Lo mismo, con lo que se haya elegido para dibujar. */
void pinta_fotograma(play_game *g, ee_framebuffer *fb)
{
	if (!gpu_dibuja()) {
		render_escaramuza(g, fb);
		return;
	}
	gpu_empieza(fb, fb->width, fb->height);
	render_escaramuza(g, fb);
	gpu_termina(fb);
}

/* Objetos propios de --con: los edificios, en el sitio libre mas cercano a la
 * capital; las unidades, en filas delante de ella, y los barcos, en la orilla. */
static void pon_para_la_captura(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	const char *p = g->con_captura;
	float bx = 0.5f * m->width, by = 0.5f * m->height;
	float px, py;
	int unidades = 0, flota[64], barcos = 0;

	if (m->capital[mi_equipo] >= 0) {
		bx = m->entities[m->capital[mi_equipo]].x;
		by = m->entities[m->capital[mi_equipo]].y;
	}
	px = bx;
	py = by;
	(void)ee_sk_find_site(m, EE_SK_DOCK_ID, 1, 80, &px, &py);
	while (p && *p) {
		char *fin;
		uint32_t id = (uint32_t)strtoul(p, &fin, 10);
		const ee_sk_rule *rule = ee_sk_rule_of(m, id);
		float x = bx, y = by;

		if (fin == p || (*fin && *fin != ',') || !rule)
			ee_fatal("--con: objeto no valido en '%s'", p);
		if (rule->building) {
			(void)ee_sk_find_site(m, id, 1, 60, &x, &y);
		} else {
			x += 1.2f * (float)(unidades % 6) - 3.0f;
			y += 3.0f + 1.2f * (float)(unidades / 6);
			unidades++;
		}
		if (rule->mar) { /* salen al agua donde iria un puerto */
			x = px;
			y = py;
			if (barcos < 64)
				flota[barcos++] = (int)m->n_entities;
		}
		(void)ee_sk_spawn(m, id, 0, x, y);
		if (id == EE_SK_DOCK_ID || id == EE_SK_SHIPYARD_ID || id == EE_SK_SPACE_DOCK_ID) {
			px = x;
			py = y;
		}
		p = *fin ? fin + 1 : fin;
	}
	if (barcos)
		ee_sk_order_move(m, mi_equipo, flota, (size_t)barcos, m->entities[flota[0]].x,
			m->entities[flota[0]].y);
}

/* Fotograma sin ventana: sirve para comprobar el HUD y la paridad 32/64. */
static int captura_escaramuza(play_game *g, const char *path, unsigned long pasos)
{
	ee_framebuffer fb;
	unsigned long i;

	if (ee_fb_init(&fb, g->width, g->height) != 0)
		return -1;
	ee_render_set_filter(g->use_terrain_textures);
	pon_para_la_captura(g);
	if (g->banco_unidades)
		banco_pon_unidades(g, g->banco_unidades);
	for (i = 0; i < pasos; i++) {
		if (g->banco)
			banco_paso(g, 0.1f);
		else
			ee_sk_update(&g->skirmish, 0.1f);
		efectos_avanza(g);
		sonido_avanza(g);
		if (g->estallido_captura && i + (unsigned long)g->estallido_captura == pasos)
			nuclear_estalla(g, g->skirmish.time, g->center_x, g->center_y, 3.5f * EE_SK_CELDA_JUEGO, 7u);
		campana_avanza(g, 0.1f); /* sin ella no se levanta el fundido del comienzo */
	}
	if (g->seleccion_captura >= 0) {
		/* para las capturas: deja seleccionada la entidad pedida del equipo 0 y,
		 * si no se fijo la camara con --centro, la centra en ella */
		int n = 0;
		size_t k;

		for (k = 0; k < g->skirmish.n_entities; k++) {
			ee_sk_entity *e = &g->skirmish.entities[k];

			e->selected = 0;
			if (e->alive && e->team == mi_equipo && n++ == g->seleccion_captura) {
				e->selected = 1;
				if (!g->centro_fijo) {
					g->center_x = e->x;
					g->center_y = e->y;
				}
			}
		}
	}
	for (i = 0; g->teclas_captura && g->teclas_captura[i]; i++) {
		int c = (unsigned char)g->teclas_captura[i], k;

		if (c == '.') /* un segundo de partida */
			for (k = 0; k < 10; k++)
				avanza_escaramuza(g, 0.1f);
		else if (c == '@' || c == '$') { /* clic izquierdo o derecho en --raton */
			int boton = c == '@' ? EE_PLAY_BOTON_IZQUIERDO : EE_PLAY_BOTON_DERECHO;

			raton_pulsa(g, boton, g->raton_x, g->raton_y, g->width, g->height, 0);
			raton_suelta(g, boton, g->raton_x, g->raton_y, g->width, g->height);
		} else if (c == '#' && g->teclas_captura[i + 1]) /* la siguiente, con Ctrl */
			(void)pulsa_tecla(g, EE_PLAY_CON_CTRL + (unsigned char)g->teclas_captura[++i]);
		else
			(void)pulsa_tecla(g, c >= 'A' && c <= 'Z' ? c - 'A' + 'a' :
				c == '|' ? EE_PLAY_TECLA_TAB : c == ':' ? '.' : c == '%' ? EE_PLAY_TECLA_F4 :
				c == '&' ? EE_PLAY_TECLA_F1 : c == '~' ? EE_PLAY_TECLA_ESC :
				c == '!' ? EE_PLAY_TECLA_INTRO : c);
	}
	if (g->arrastra_captura) { /* de --raton a --arrastra, sin soltar */
		raton_pulsa(g, EE_PLAY_BOTON_IZQUIERDO, g->raton_x, g->raton_y, g->width, g->height, 0);
		raton_mueve(g, g->arrastra_x, g->arrastra_y, g->width, g->height);
	}
	if (g->banco)
		banco_mide(g, &fb, g->banco);
	else
		pinta_fotograma(g, &fb);
	if (gpu_dibuja())
		gpu_copia(&fb);
	if (g->raton_dentro && !g->banco)
		puntero_pinta(g, &fb, puntero_que_toca(g, fb.width, fb.height), g->raton_x, g->raton_y);
	printf("modelos en el fotograma: %lu (%lu triangulos); graficos con modelo %u, "
		"sin modelo %u; instancias del mapa %lu\n",
		g->n_model_draws, g->n_model_tris, g->n_models_ready, g->n_models_missing,
		(unsigned long)g->n_objects);
	i = (unsigned long)escribe_png(&fb, path);
	ee_fb_free(&fb);
	return i == 0 ? 0 : -1;
}

/* Seleccion y ordenes con raton: las usan la ventana y la autocomprobacion. */
int selecciona_escaramuza(play_game *g, int mx, int my, int w, int h, int aditivo)
{
	size_t i;
	int mejor = entidad_cercana(g, mx, my, w, h, mi_equipo);

	g->tarjeta_pagina = 0; /* otra seleccion, otra tarjeta */
	if (!aditivo)
		for (i = 0; i < g->skirmish.n_entities; i++)
			g->skirmish.entities[i].selected = 0;
	if (mejor >= 0)
		g->skirmish.entities[mejor].selected = 1;
	/* sin nada propio debajo, lo de otro jugador o la fuente del mapa: el panel dice de quien
	 * es y como esta, o lo que le queda */
	g->ajeno_en = mejor < 0 && !aditivo ? entidad_cercana(g, mx, my, w, h, EQUIPO_AJENOS) : -1;
	if (g->ajeno_en >= 0)
		g->ajeno_tipo = g->skirmish.entities[g->ajeno_en].type_id;
	g->recurso_en = mejor < 0 && !aditivo && g->ajeno_en < 0 ? recurso_cercano(g, mx, my, w, h) : -1;
	return mejor;
}

int selecciona_recuadro(play_game *g, int x0, int y0, int x1, int y1, int w, int h, int aditivo)
{
	ee_sk_match *m = &g->skirmish;
	int dentro[EE_SK_MAX_ENTITIES], n = 0, soldados = 0, van = 0, k;
	size_t i;

	g->tarjeta_pagina = 0;
	for (i = 0; i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];
		int x, y;

		if (!aditivo)
			e->selected = 0;
		if (!e->alive || e->team != mi_equipo || e->building || ee_sk_hidden(m, e))
			continue;
		proyecta_entidad(g, e, w, h, &x, &y);
		if (x < (x0 < x1 ? x0 : x1) || x > (x0 < x1 ? x1 : x0) ||
			y < (y0 < y1 ? y0 : y1) || y > (y0 < y1 ? y1 : y0))
			continue;
		dentro[n++] = (int)i;
		soldados += !ee_sk_is_builder(m, e);
	}
	for (k = 0; k < n; k++) {
		ee_sk_entity *e = &m->entities[dentro[k]];

		if (soldados && ee_sk_is_builder(m, e))
			continue;
		e->selected = 1;
		van++;
	}
	return van;
}

int selecciona_iguales(play_game *g, int cual, int w, int h)
{
	ee_sk_match *m = &g->skirmish;
	const ee_sk_entity *modelo = &m->entities[cual];
	int obrero = ee_sk_is_builder(m, modelo), n = 0;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];
		int x, y;

		/* los ciudadanos cuentan como un solo tipo */
		if (!e->alive || ee_sk_hidden(m, e) || e->team != modelo->team || e->building != modelo->building ||
			(e->type_id != modelo->type_id && !(obrero && ee_sk_is_builder(m, e))))
			continue;
		proyecta_entidad(g, e, w, h, &x, &y);
		if (x < 0 || y < 0 || x >= w || y >= h || hud_bloquea_raton(g, x, y, w, h))
			continue;
		e->selected = 1;
		n++;
	}
	return n;
}

/* Clic en el mundo: selecciona lo que hay debajo; el segundo seguido sobre lo mismo,
 * todas las de su tipo. Si no se suelta, puede empezar un recuadro. */
static void clic_en_mundo(play_game *g, int mx, int my, int w, int h, int aditivo)
{
	int cual = selecciona_escaramuza(g, mx, my, w, h, aditivo);

	g->recuadro = EE_PLAY_RECUADRO_APRETADO;
	g->recuadro_x = mx;
	g->recuadro_y = my;
	g->recuadro_suma = aditivo;
	if (cual >= 0 && cual == g->clic_en &&
		g->reloj_ms - g->clic_ms <= EE_PLAY_DOBLE_CLIC_MS) {
		(void)selecciona_iguales(g, cual, w, h);
		cual = -1; /* un tercer clic empieza de nuevo */
	}
	g->clic_en = cual;
	g->clic_ms = g->reloj_ms;
}

/* Deja en pantalla el aviso que acaba de escribirse en `g->aviso`. */
void muestra_aviso(play_game *g)
{
	g->aviso_ms = g->aviso[0] ? EE_PLAY_AVISO_MS : 0;
}

/* Unidades propias seleccionadas. */
static size_t unidades_elegidas(const play_game *g, int *sel)
{
	const ee_sk_match *m = &g->skirmish;
	size_t n = 0, i;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].team == mi_equipo && m->entities[i].selected &&
			!m->entities[i].building)
			sel[n++] = (int)i;
	return n;
}

/* Manda a lo seleccionado hasta (x, y), con EE_SK_MODO_*. Los transportes cargados a los que
 * se senala tierra van a dejar alli a los suyos. */
static void ordena_marcha(play_game *g, int *sel, size_t n, float x, float y, int modo)
{
	n = desembarcan_los_cargados(g, sel, n, x, y, modo);
	(void)manda_orden(g, &(ee_orden){ .que = modo == EE_SK_MODO_ATACA ? EE_ORD_AVANZA :
		modo == EE_SK_MODO_PATRULLA ? EE_ORD_PATRULLA : EE_ORD_MUEVE, .x = x, .y = y, .sel = sel,
		.n = n }, NULL);
}

/* Si hay un enemigo bajo el raton, o un edificio suyo que se recuerda, lo ataca y devuelve 1. */
static int ataca_bajo_el_raton(play_game *g, const int *sel, size_t n, int mx, int my, int w,
		int h)
{
	ee_sk_match *m = &g->skirmish;
	int enemigo, recuerdo;

	ee_sk_view_begin(m, mi_equipo);
	enemigo = entidad_cercana(g, mx, my, w, h, EQUIPO_ENEMIGOS);
	recuerdo = ee_sk_view_memory(m, enemigo);
	ee_sk_view_end(m);
	if (enemigo < 0)
		return 0;
	(void)manda_orden(g, &(ee_orden){ .que = recuerdo >= 0 ? EE_ORD_ATACA_RECUERDO : EE_ORD_ATACA,
		.a = recuerdo >= 0 ? recuerdo : enemigo, .sel = sel, .n = n }, NULL);
	if (recuerdo < 0 && !poderes_hay_cruzados(m, sel, n)) /* esos atacan */
		religion_avisa_conversion(g, sel, n, enemigo);
	return 1;
}

/* Lo que hay bajo el raton, de quien sea, para una calamidad que pide a alguien; o -1. De un
 * edificio que solo se recuerda no se sabe si sigue ahi. */
static int blanco_bajo_el_raton(play_game *g, int mx, int my, int w, int h)
{
	int cual;

	ee_sk_view_begin(&g->skirmish, mi_equipo);
	cual = entidad_cercana(g, mx, my, w, h, EQUIPO_AJENOS);
	if (cual < 0)
		cual = entidad_cercana(g, mx, my, w, h, mi_equipo);
	if (ee_sk_view_memory(&g->skirmish, cual) >= 0)
		cual = -1;
	ee_sk_view_end(&g->skirmish);
	return cual;
}

static void avisa(play_game *g, const char *texto);

/* A quien se va a escoltar: una unidad propia o, si no la hay bajo el raton, de un aliado. */
static void escolta_al_del_raton(play_game *g, const int *sel, size_t n, int mx, int my, int w,
		int h)
{
	int quien = entidad_cercana(g, mx, my, w, h, mi_equipo);
	ee_orden_resultado r = { 0 };

	if (!ee_sk_can_escort(&g->skirmish, mi_equipo, quien))
		quien = entidad_cercana(g, mx, my, w, h, EQUIPO_AJENOS);
	if (ee_sk_can_escort(&g->skirmish, mi_equipo, quien))
		(void)manda_orden(g, &(ee_orden){ .que = EE_ORD_ESCOLTA, .a = quien, .sel = sel, .n = n },
			&r);
	if (r.hecha)
		snprintf(g->aviso, sizeof g->aviso, "Escoltan: %s",
			hud_nombre_objeto(&g->skirmish, g->skirmish.entities[quien].type_id));
	else
		snprintf(g->aviso, sizeof g->aviso, "Escoltar: haz clic en otra unidad tuya o de un aliado");
	g->aviso_error = !r.hecha;
	muestra_aviso(g);
}

static void pon_reunion(play_game *g, float x, float y, int fuente, int encima);

/* El clic que dice hasta donde se avanza atacando o se patrulla; sobre un enemigo, se
 * ataca a ese. */
static void marcha_hasta(play_game *g, int mx, int my, int w, int h, int modo)
{
	int sel[EE_SK_MAX_ENTITIES];
	size_t n = unidades_elegidas(g, sel);
	float x = 0.0f, y = 0.0f;

	if (modo == EE_PLAY_MODO_MISIL) {
		if (desproyecta_terreno(g, mx, my, w, h, &x, &y) == 0)
			misil_lanza(g, x, y);
		return;
	}
	if (hangar_modo(modo)) {
		if (desproyecta_terreno(g, mx, my, w, h, &x, &y) == 0)
			hangar_reune(g, modo, x, y, entidad_cercana(g, mx, my, w, h, mi_equipo));
		return;
	}
	if (religion_modo(modo)) {
		int blanco = blanco_bajo_el_raton(g, mx, my, w, h);

		if (desproyecta_terreno(g, mx, my, w, h, &x, &y) == 0 || blanco >= 0)
			religion_apunta(g, modo, blanco, x, y);
		return;
	}
	if (modo == EE_PLAY_MODO_REUNION) {
		if (desproyecta_terreno(g, mx, my, w, h, &x, &y) == 0)
			pon_reunion(g, x, y, g->has_economy ? recurso_cercano(g, mx, my, w, h) : -1,
				entidad_cercana(g, mx, my, w, h, mi_equipo));
		return;
	}
	if (modo == EE_SK_MODO_ESCOLTA) {
		escolta_al_del_raton(g, sel, n, mx, my, w, h);
		return;
	}
	if (!ataca_bajo_el_raton(g, sel, n, mx, my, w, h) &&
		desproyecta_terreno(g, mx, my, w, h, &x, &y) == 0)
		ordena_marcha(g, sel, n, x, y, modo);
}

static void avisa(play_game *g, const char *texto);

/* Clic derecho con edificios seleccionados: alli se reuniran las unidades que entrenen; sobre
 * un recurso, los ciudadanos iran a recogerlo, y sobre el propio edificio se quita. */
static void pon_reunion(play_game *g, float x, float y, int fuente, int encima)
{
	ee_sk_match *m = &g->skirmish;
	int sel[EE_SK_MAX_ENTITIES], n = 0;
	int quita = encima >= 0 && m->entities[encima].selected;
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].team == mi_equipo && m->entities[i].selected &&
			m->entities[i].building)
			sel[n++] = (int)i;
	if (fuente >= (int)m->n_sources) /* las comprobaciones montan partidas sin fuentes */
		fuente = -1;
	if (fuente >= 0) {
		x = m->sources[fuente].x;
		y = m->sources[fuente].y;
	}
	if (manda_orden(g, &(ee_orden){ .que = EE_ORD_REUNION, .a = fuente, .b = quita, .x = x, .y = y,
		.sel = sel, .n = (size_t)n }, NULL))
		avisa(g, quita ? "Sin punto de reuni\xf3n" : fuente >= 0 ?
			"Punto de reuni\xf3n: los ciudadanos ir\xe1n a recolectar" : "Punto de reuni\xf3n");
}

void reunion_quita(play_game *g)
{
	size_t i;

	for (i = 0; i < g->skirmish.n_entities; i++) {
		const ee_sk_entity *e = &g->skirmish.entities[i];

		if (e->alive && e->selected && e->building && e->team == mi_equipo) {
			pon_reunion(g, e->x, e->y, -1, (int)i);
			return;
		}
	}
}

void ordena_escaramuza(play_game *g, int mx, int my, int w, int h)
{
	ee_sk_match *m = &g->skirmish;
	int sel[EE_SK_MAX_ENTITIES];
	size_t n = unidades_elegidas(g, sel);
	int fuente, obra, barco;
	float x, y;

	if (!n) {
		if (poderes_torres(g, blanco_bajo_el_raton(g, mx, my, w, h)))
			return;
		if (desproyecta_terreno(g, mx, my, w, h, &x, &y) == 0 && !clic_teletransporte(g, x, y))
			pon_reunion(g, x, y, g->has_economy ? recurso_cercano(g, mx, my, w, h) : -1,
				entidad_cercana(g, mx, my, w, h, mi_equipo));
		return;
	}
	if (ataca_bajo_el_raton(g, sel, n, mx, my, w, h))
		return;
	/* una obra propia a medias: se sigue con ella */
	obra = entidad_cercana(g, mx, my, w, h, mi_equipo);
	if (obra >= 0 && manda_a(g, EE_ORD_OBRA, sel, n, obra))
		return;
	/* un edificio propio danado: se repara */
	if (obra >= 0 && manda_a(g, EE_ORD_REPARA, sel, n, obra))
		return;
	/* los aviones vuelven a su aeropuerto */
	if (obra >= 0 && manda_a(g, EE_ORD_POSA, sel, n, obra))
		return;
	/* a un transporte se sube aunque haya gente delante; y las rutas entre puertos */
	barco = entidad_cercana_de(g, mx, my, w, h, mi_equipo, 1);
	if ((barco >= 0 && clic_en_barcos(g, sel, n, barco)) ||
		(obra >= 0 && clic_en_barcos(g, sel, n, obra))) {
		muestra_aviso(g);
		return;
	}
	/* una granja propia: se trabaja; los que no caben van a otra */
	fuente = obra >= 0 && m->entities[obra].type_id == EE_SK_FARM_ID ?
		m->entities[obra].source : -1;
	if (fuente < 0 && g->has_economy)
		fuente = recurso_cercano(g, mx, my, w, h);
	if (fuente >= 0) {
		int resto[EE_SK_MAX_ENTITIES];
		size_t i, van = 0, n_resto = 0;

		/* los que no recogen nada van al sitio, como a cualquier otro */
		for (i = 0; i < n; i++) {
			const ee_sk_entity *e = &m->entities[sel[i]];

			if (ee_sk_is_builder(m, e) || ee_economy_fishes(e->type_id) || e->dentro > 0)
				sel[van++] = sel[i];
			else
				resto[n_resto++] = sel[i];
		}
		if (n_resto && desproyecta_terreno(g, mx, my, w, h, &x, &y) == 0)
			ordena_marcha(g, resto, n_resto, x, y, EE_SK_MODO_DERECHO);
		if (!van)
			return;
		n = van;
		n = desembarcan_los_cargados(g, sel, n, m->sources[fuente].x, m->sources[fuente].y,
			EE_SK_MODO_DERECHO);
		(void)manda_a(g, EE_ORD_RECOLECTA, sel, n, fuente);
		return;
	}
	if (desproyecta_terreno(g, mx, my, w, h, &x, &y) != 0)
		return;
	ordena_marcha(g, sel, n, x, y, EE_SK_MODO_DERECHO);
}

/* Lo mismo que ordena_escaramuza con unidades elegidas, sin mandarlo. */
static int puntero_de_orden(play_game *g, const int *sel, size_t n, int mx, int my, int w, int h)
{
	ee_sk_match *m = &g->skirmish;
	const ee_economy_object *que;
	int enemigo, cual = PUNTERO_NORMAL, obrero = -1, recoge = -1, avion = 0, tierra = 0, barcos = 0;
	int mio, barco, fuente;
	size_t i;

	ee_sk_view_begin(m, mi_equipo);
	enemigo = entidad_cercana(g, mx, my, w, h, EQUIPO_ENEMIGOS);
	if (enemigo >= 0) {
		int recuerdo = ee_sk_view_memory(m, enemigo) >= 0;

		cual = PUNTERO_NO;
		for (i = 0; i < n && cual != PUNTERO_ATACA; i++) {
			const ee_sk_entity *e = &m->entities[sel[i]];

			if (ee_sk_is_priest(m, e->type_id)) {
				if (!recuerdo && ee_sk_convert_state(m, sel[i], enemigo) == EE_CONV_SE_PUEDE)
					cual = PUNTERO_CONVIERTE;
			} else if (ee_sk_can_hit(m, e, &m->entities[enemigo])) {
				cual = PUNTERO_ATACA;
			}
		}
	}
	ee_sk_view_end(m);
	if (enemigo >= 0)
		return cual;
	for (i = 0; i < n; i++) {
		const ee_sk_entity *e = &m->entities[sel[i]];

		if (ee_sk_is_builder(m, e))
			obrero = recoge = sel[i];
		else if (ee_economy_fishes(e->type_id))
			recoge = sel[i];
		avion |= e->aire == EE_AIR_PLANE;
		tierra |= !e->aire && !ee_sk_is_vessel(m, e);
		barcos |= ee_sk_is_merchant(e);
	}
	mio = entidad_cercana(g, mx, my, w, h, mi_equipo);
	if (mio >= 0) {
		const ee_sk_entity *o = &m->entities[mio];

		if (obrero >= 0 && ((o->building && o->under_construction) || ee_sk_can_repair(m, mi_equipo, mio)))
			return PUNTERO_CONSTRUYE;
		if (avion && !o->under_construction && (o->type_id == EE_SK_AIRPORT_ID || ee_sk_is_carrier(o)))
			return PUNTERO_ENTRA;
	}
	barco = entidad_cercana_de(g, mx, my, w, h, mi_equipo, 1);
	for (i = 0; i < 2; i++, barco = mio)
		if (tierra && barco >= 0 && ee_sk_transport_slots(m, &m->entities[barco]) &&
			!m->entities[barco].under_construction)
			return ee_sk_transport_slots(m, &m->entities[barco]) > m->entities[barco].dentro ?
				PUNTERO_ENTRA : PUNTERO_NO;
	if (barcos && mio >= 0 && m->entities[mio].type_id == EE_SK_DOCK_ID)
		return PUNTERO_ENTRA;
	if (recoge < 0 || !g->has_economy)
		return PUNTERO_NORMAL;
	fuente = mio >= 0 && m->entities[mio].type_id == EE_SK_FARM_ID ? m->entities[mio].source : -1;
	if (fuente < 0)
		fuente = recurso_cercano(g, mx, my, w, h);
	if (fuente < 0 || (size_t)fuente >= m->n_sources)
		return PUNTERO_NORMAL;
	que = ee_economy_get(&g->economy, m->sources[fuente].object_id);
	for (i = 0; i < n; i++)
		if (ee_economy_can_gather(ee_economy_get(&g->economy, m->entities[sel[i]].type_id), que,
			m->epoch[mi_equipo]))
			return PUNTERO_RECOGE;
	return PUNTERO_NO;
}

int puntero_que_toca(play_game *g, int w, int h)
{
	ee_sk_match *m = &g->skirmish;
	int sel[EE_SK_MAX_ENTITIES], mx = g->raton_x, my = g->raton_y, modo = g->modo_marcha, cual;
	float x, y;
	size_t n, i;

	if (!g->raton_dentro || resultado_local(g) || campana_cine(g) || campana_parada(g) ||
		g->arrastra_minimapa || g->recuadro == EE_PLAY_RECUADRO_ABIERTO)
		return PUNTERO_NORMAL;
	/* sobre los paneles no hay mas orden que la que se da en el minimapa */
	if (hud_bloquea_raton(g, mx, my, w, h) && !(modo && hud_punto_minimapa(g, mx, my, w, h, &x, &y)))
		return PUNTERO_NORMAL;
	n = unidades_elegidas(g, sel);
	if (modo) {
		if (religion_modo(modo))
			return PUNTERO_CALAMIDAD;
		if (hangar_modo(modo) || modo == EE_PLAY_MODO_REUNION)
			return PUNTERO_REUNION;
		if (modo == EE_SK_MODO_ESCOLTA) {
			cual = entidad_cercana(g, mx, my, w, h, mi_equipo);
			if (!ee_sk_can_escort(m, mi_equipo, cual))
				cual = entidad_cercana(g, mx, my, w, h, EQUIPO_AJENOS);
			return ee_sk_can_escort(m, mi_equipo, cual) ? PUNTERO_ENTRA : PUNTERO_NO;
		}
		return modo == EE_SK_MODO_PATRULLA ? PUNTERO_PATRULLA : PUNTERO_ATACA_SUELO;
	}
	if (g->modo_poblar) {
		cual = entidad_cercana(g, mx, my, w, h, mi_equipo);
		return cual >= 0 && ee_sk_populate_room(m, cual) > 0 ? PUNTERO_ENTRA : PUNTERO_NO;
	}
	if (g->modo_construccion)
		return PUNTERO_CONSTRUYE;
	if (n)
		return puntero_de_orden(g, sel, n, mx, my, w, h);
	/* con un edificio que entrena, el clic en un recurso manda alli a los que salgan */
	for (i = 0; i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].team == mi_equipo && m->entities[i].selected &&
			ee_sk_produces(&m->entities[i]))
			return g->has_economy && entidad_cercana(g, mx, my, w, h, EQUIPO_AJENOS) < 0 &&
				entidad_cercana(g, mx, my, w, h, mi_equipo) < 0 &&
				recurso_cercano(g, mx, my, w, h) >= 0 ? PUNTERO_REUNION : PUNTERO_NORMAL;
	return PUNTERO_NORMAL;
}

static void avisa(play_game *g, const char *texto)
{
	snprintf(g->aviso, sizeof g->aviso, "%s", texto);
	g->aviso_error = 0;
	muestra_aviso(g);
}

/* Los ciudadanos seleccionados pueblan el edificio propio que hay bajo el raton. */
static void manda_a_poblar(play_game *g, int mx, int my, int w, int h)
{
	int sel[EE_SK_MAX_ENTITIES], edificio = entidad_cercana(g, mx, my, w, h, mi_equipo), van;
	size_t n = obreros(g, sel);

	g->modo_poblar = 0;
	van = manda_a(g, EE_ORD_PUEBLA, sel, n, edificio);
	if (van > 0)
		snprintf(g->aviso, sizeof g->aviso, "%d %s a poblar: %s", van, van == 1 ? "va" : "van",
			hud_nombre_objeto(&g->skirmish, g->skirmish.entities[edificio].type_id));
	else
		snprintf(g->aviso, sizeof g->aviso,
			"Solo se pueblan los asentamientos, centros, capitolios y graneros con sitio");
	g->aviso_error = van <= 0;
	muestra_aviso(g);
}

int cambia_actitud(play_game *g, int paso)
{
	int sel[EE_SK_MAX_ENTITIES], actitud = hud_actitud(g);
	size_t n = unidades_elegidas(g, sel);

	if (actitud < 0)
		return 0;
	/* con varias distintas, todas agresivas */
	actitud = actitud == EE_SK_ACTITUDES ? EE_SK_AGRESIVO :
		(actitud + paso + EE_SK_ACTITUDES) % EE_SK_ACTITUDES;
	if (manda_orden(g, &(ee_orden){ .que = EE_ORD_ACTITUD, .a = actitud, .sel = sel, .n = n }, NULL))
		avisa(g, actitud == EE_SK_AGRESIVO ? "Agresivo: van a por el enemigo que vean" :
			actitud == EE_SK_DEFIENDE ? "Defiende: solo cerca de su puesto, y vuelven a \xe9l" :
			"Mantiene: no se mueven, atacan lo que tengan a tiro");
	return 1;
}

/* Deja de elegir sitio. Una muralla o una puerta se dan por terminadas. */
static void sale_construccion(play_game *g)
{
	int terminado = modo_muro(g) && !g->traza_muro;

	g->modo_construccion = 0;
	g->traza_muro = 0;
	avisa(g, terminado ? "" : "Construcci\xf3n cancelada");
}

/* Lleva la camara al punto del minimapa bajo el raton. */
static int centra_desde_minimapa(play_game *g, int mx, int my, int w, int h)
{
	float x, y;
	int dentro = hud_punto_minimapa(g, mx, my, w, h, &x, &y);

	if (dentro || g->arrastra_minimapa) {
		g->center_x = x;
		g->center_y = y;
	}
	return dentro;
}

/* Clic derecho en el minimapa: manda alli a lo seleccionado. 1 si el punto era suyo. */
static int ordena_desde_minimapa(play_game *g, int mx, int my, int w, int h, int modo)
{
	int sel[EE_SK_MAX_ENTITIES];
	size_t n = unidades_elegidas(g, sel);
	float x, y;

	if (g->modo_construccion || g->modo_poblar || !hud_punto_minimapa(g, mx, my, w, h, &x, &y))
		return 0;
	if (modo == EE_PLAY_MODO_MISIL)
		misil_lanza(g, x, y);
	else if (hangar_modo(modo))
		hangar_reune(g, modo, x, y, -1);
	else if (religion_modo(modo))
		religion_apunta(g, modo, -1, x, y);
	else if (modo == EE_PLAY_MODO_REUNION)
		pon_reunion(g, x, y, -1, -1);
	else if (modo == EE_SK_MODO_ESCOLTA)
		avisa(g, "Escoltar: haz clic en la unidad, no en el minimapa");
	else if (n)
		ordena_marcha(g, sel, n, x, y, modo);
	else
		pon_reunion(g, x, y, -1, -1);
	return 1;
}

/* Adelante o atras una pagina del panel de investigacion. */
static void pasa_investigacion(play_game *g, int paso)
{
	int ultima = hud_investigacion_paginas(g) - 1, p = g->investigacion_pagina;

	p = (p > ultima ? ultima : p) + paso;
	g->investigacion_pagina = p < 0 ? 0 : p > ultima ? ultima : p;
}

static void cambia_investigacion(play_game *g, int grupo)
{
	g->investigacion_grupo = grupo;
	g->investigacion_pagina = 0;
}

/* Lo que no son filas del panel de investigacion: pestanas, cola y paginas. 1 si era eso. */
static int pulsa_investigacion(play_game *g, int boton, int mx, int my, int w, int h)
{
	int cual, pieza = hud_pieza_investigacion(g, mx, my, w, h, &cual);

	if (pieza == INV_COLA && cual < g->skirmish.research_len[mi_equipo])
		(void)cancela_investigacion(g, g->skirmish.research_queue[mi_equipo][cual]);
	else if (pieza == INV_GRUPO && boton == EE_PLAY_BOTON_IZQUIERDO)
		cambia_investigacion(g, cual);
	else if (pieza == INV_PAGINA && boton == EE_PLAY_BOTON_IZQUIERDO)
		pasa_investigacion(g, cual);
	else
		return pieza == INV_COLA;
	sonido_clic();
	return 1;
}

/* Boton del raton apretado en la escaramuza. Primero se lo ofrece a la
 * interfaz; al mundo solo llega lo que no cae en un panel. */
void raton_pulsa(play_game *g, int boton, int mx, int my, int w, int h, int aditivo)
{
	uint32_t tech_id = 0;
	int cerrar = 0, casilla, encargo, edificio;
	hud_geo geo;
	hud_zona z;
	float x, y;

	g->raton_x = mx;
	g->raton_y = my;
	g->raton_dentro = 1;
	if (campana_raton(g, boton, mx, my, w, h))
		return;
	if (boton == EE_PLAY_BOTON_IZQUIERDO)
		g->raton_pulsado = 1;
	g->recuadro = EE_PLAY_RECUADRO_NO;
	if (ejercito_pulsa(g, boton, mx, my, w, h, aditivo))
		return;
	if (g->modo_investigacion && pulsa_investigacion(g, boton, mx, my, w, h))
		return;
	if (hud_punto_investigacion(g, mx, my, w, h, &tech_id, &cerrar)) {
		/* clic derecho en una que esta en cola: la cancela */
		if (boton == EE_PLAY_BOTON_DERECHO && tech_id && cancela_investigacion(g, tech_id) == 0)
			return;
		if (boton == EE_PLAY_BOTON_DERECHO || (boton == EE_PLAY_BOTON_IZQUIERDO && cerrar)) {
			g->modo_investigacion = 0;
		} else if (boton == EE_PLAY_BOTON_IZQUIERDO && tech_id) {
			accion_investigacion(g, tech_id, g->aviso, sizeof g->aviso);
			muestra_aviso(g);
		}
		return;
	}
	if (g->modo_marcha && boton == EE_PLAY_BOTON_DERECHO) {
		g->modo_marcha = 0;
		return;
	}
	if (!g->modo_construccion && poderes_pulsa(g, boton, mx, my, w, h))
		return;
	if (hud_bloquea_raton(g, mx, my, w, h)) {
		if (hud_pulsa_mejora(g, boton != EE_PLAY_BOTON_IZQUIERDO, mx, my, w, h)) {
			muestra_aviso(g);
			return;
		}
		if (paneles_pulsa(g, mx, my, w, h))
			return;
		if (hangar_pulsa(g, boton != EE_PLAY_BOTON_IZQUIERDO, mx, my, w, h))
			return;
		if (armas_pulsa(g, boton != EE_PLAY_BOTON_IZQUIERDO, mx, my, w, h)) {
			muestra_aviso(g);
			return;
		}
		if (boton == EE_PLAY_BOTON_IZQUIERDO && (tropa_pulsa(g, mx, my, w, h) ||
			reunion_pulsa(g, mx, my, w, h)))
			return;
		if (hud_zona_actitud(g, w, h, &z) && hud_dentro(&z, mx, my)) {
			(void)cambia_actitud(g, boton == EE_PLAY_BOTON_IZQUIERDO ? 1 : -1);
			sonido_clic();
			return;
		}
		casilla = hud_hangar(g, mx, my, w, h, &edificio);
		if (casilla >= 0) {
			g->modo_marcha = 0;
			if (boton == EE_PLAY_BOTON_IZQUIERDO)
				hangar_saca(g, edificio, casilla, aditivo & EE_PLAY_RATON_MAYUS);
			else if (boton == EE_PLAY_BOTON_DERECHO)
				hangar_pide_reunion(g, casilla);
			sonido_clic();
			return;
		}
		if (boton == EE_PLAY_BOTON_IZQUIERDO) {
			if (g->modo_marcha && ordena_desde_minimapa(g, mx, my, w, h, g->modo_marcha)) {
				g->modo_marcha = 0;
				return;
			}
			if (centra_desde_minimapa(g, mx, my, w, h)) {
				g->arrastra_minimapa = 1;
				return;
			}
			encargo = hud_encargo(g, mx, my, w, h, &edificio);
			if (encargo >= 0) {
				(void)cancela_encargo(g, edificio, encargo);
				return;
			}
			casilla = hud_casilla_orden(g, mx, my, w, h);
			/* el segundo clic en un edificio de la tarjeta pasa al siguiente: que no
			 * encargue por error lo que ha salido debajo */
			if (casilla >= -1 && g->edificio_en >= 0 && hud_edificio(g) == g->edificio_en &&
				g->reloj_ms - g->edificio_ms <= EE_PLAY_DOBLE_CLIC_MS &&
				hud_geometria(g, w, h, &geo) && hud_dentro(&geo.tarjeta, mx, my))
				casilla = EE_PLAY_CASILLA_SIGUIENTE;
			if (casilla != -1) {
				g->modo_poblar = 0;
				g->modo_marcha = 0;
				(void)accion_casilla(g, casilla, g->aviso, sizeof g->aviso);
				muestra_aviso(g);
			}
		} else if (boton == EE_PLAY_BOTON_DERECHO) {
			encargo = hud_encargo(g, mx, my, w, h, &edificio);
			if (encargo >= 0) {
				(void)cancela_encargo(g, edificio, encargo);
				return;
			}
			casilla = hud_casilla_orden(g, mx, my, w, h);
			if (casilla >= 0) { /* la de una unidad: quita la ultima encargada */
				uint32_t ids[EE_SK_ROSTER_MAX];

				(void)hud_unidades_pagina(g, ids);
				(void)cancela_unidad(g, ids[casilla]);
				return;
			}
			if (casilla == EE_PLAY_CASILLA_EPOCA) {
				(void)cancela_epoca(g);
				return;
			}
			(void)ordena_desde_minimapa(g, mx, my, w, h, aditivo & EE_PLAY_RATON_CTRL ?
				EE_SK_MODO_ATACA : EE_SK_MODO_DERECHO);
		}
		return;
	}
	if (g->modo_marcha) {
		marcha_hasta(g, mx, my, w, h, g->modo_marcha);
		g->modo_marcha = 0;
		return;
	}
	if (g->modo_poblar) {
		manda_a_poblar(g, mx, my, w, h);
		return;
	}
	if (g->modo_construccion) {
		/* el siguiente clic coloca la obra o la cancela */
		if (boton == EE_PLAY_BOTON_DERECHO) {
			sale_construccion(g);
		} else if (boton == EE_PLAY_BOTON_IZQUIERDO) {
			if (desproyecta_terreno(g, mx, my, w, h, &x, &y) == 0) {
				if (modo_muro(g) == EE_SK_MURALLA) {
					/* la muralla se coloca al soltar el boton */
					g->traza_muro = 1;
					g->muro_x = x;
					g->muro_y = y;
					g->aviso_ms = 0;
					return;
				}
				coloca_obra(g, x, y, g->aviso, sizeof g->aviso);
			} else {
				g->aviso_error = 1;
				snprintf(g->aviso, sizeof g->aviso, "Ah\xed no se puede construir");
			}
			/* las puertas se pueden seguir poniendo */
			if (!modo_muro(g))
				g->modo_construccion = 0;
			muestra_aviso(g);
		}
		return;
	}
	if (boton == EE_PLAY_BOTON_IZQUIERDO)
	{
		if (desproyecta_terreno(g, mx, my, w, h, &x, &y) == 0 && religion_coge_huracan(g, x, y))
			return;
		clic_en_mundo(g, mx, my, w, h, aditivo & EE_PLAY_RATON_MAYUS);
	}
	else if (boton == EE_PLAY_BOTON_DERECHO && (aditivo & EE_PLAY_RATON_CTRL))
		marcha_hasta(g, mx, my, w, h, EE_SK_MODO_ATACA);
	else if (boton == EE_PLAY_BOTON_DERECHO)
		ordena_escaramuza(g, mx, my, w, h);
}

/* Abre el recuadro si el raton ya se ha movido bastante con el boton apretado. */
static void abre_recuadro(play_game *g, int mx, int my)
{
	if (g->recuadro == EE_PLAY_RECUADRO_APRETADO &&
		(abs(mx - g->recuadro_x) > EE_PLAY_ARRASTRE || abs(my - g->recuadro_y) > EE_PLAY_ARRASTRE))
		g->recuadro = EE_PLAY_RECUADRO_ABIERTO;
}

void raton_mueve(play_game *g, int mx, int my, int w, int h)
{
	if (mx != g->raton_x || my != g->raton_y)
		g->raton_ms = g->reloj_ms;
	g->raton_x = mx;
	g->raton_y = my;
	g->raton_dentro = 1;
	if (g->arrastra_minimapa)
		(void)centra_desde_minimapa(g, mx, my, w, h);
	abre_recuadro(g, mx, my);
}

void raton_suelta(play_game *g, int boton, int mx, int my, int w, int h)
{
	float x, y;

	if (boton != EE_PLAY_BOTON_IZQUIERDO)
		return;
	if (g->traza_muro && modo_muro(g) == EE_SK_MURALLA) {
		if (desproyecta_terreno(g, mx, my, w, h, &x, &y) == 0) {
			coloca_muralla(g, g->muro_x, g->muro_y, x, y, g->aviso, sizeof g->aviso);
		} else {
			g->aviso_error = 1;
			snprintf(g->aviso, sizeof g->aviso, "Ah\xed no se puede construir");
		}
		muestra_aviso(g);
	}
	abre_recuadro(g, mx, my);
	/* las teclas pueden haber cambiado de modo con el recuadro abierto */
	if (g->recuadro == EE_PLAY_RECUADRO_ABIERTO && !g->modo_construccion && !g->modo_poblar) {
		(void)selecciona_recuadro(g, g->recuadro_x, g->recuadro_y, mx, my, w, h,
			g->recuadro_suma);
		g->clic_en = g->recurso_en = g->ajeno_en = -1;
	}
	g->recuadro = EE_PLAY_RECUADRO_NO;
	g->traza_muro = 0;
	g->raton_pulsado = 0;
	g->arrastra_minimapa = 0;
}

/* Guarda lo seleccionado como grupo, en lugar de lo que tuviera. */
static void guarda_grupo(play_game *g, int grupo)
{
	ee_sk_match *m = &g->skirmish;
	unsigned bit = 1u << grupo;
	int n = 0;
	size_t i;

	for (i = 0; i < m->n_entities; i++)
		n += m->entities[i].alive && m->entities[i].team == mi_equipo && m->entities[i].selected;
	if (!n) {
		avisa(g, "Selecciona antes lo que va a formar el grupo");
		g->aviso_error = 1;
		return;
	}
	for (i = 0; i < m->n_entities; i++) {
		ee_sk_entity *e = &m->entities[i];

		e->grupos &= ~bit;
		if (e->alive && e->team == mi_equipo && e->selected)
			e->grupos |= bit;
	}
	snprintf(g->aviso, sizeof g->aviso, "Grupo %d: %d %s (%d lleva a \xe9l)", grupo, n,
		n == 1 ? "miembro" : "miembros", grupo);
	g->aviso_error = 0;
	muestra_aviso(g);
}

/* Lo propio a la vista: lo de los grupos de `bits` o, con 0, lo seleccionado. Devuelve cuantos
 * son y, si hay alguno y `x` no es NULL, su centro. */
static int centro_de(const play_game *g, unsigned bits, float *x, float *y)
{
	const ee_sk_match *m = &g->skirmish;
	float sx = 0.0f, sy = 0.0f;
	int n = 0;
	size_t i;

	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive || e->team != mi_equipo || ee_sk_aboard(e) ||
			!(bits ? (e->grupos & bits) != 0 : e->selected))
			continue;
		sx += e->x;
		sy += e->y;
		n++;
	}
	if (n && x) {
		*x = sx / (float)n;
		*y = sy / (float)n;
	}
	return n;
}

int cuantos_del_grupo(const play_game *g, int grupo, float *x, float *y)
{
	return centro_de(g, 1u << grupo, x, y);
}

/* Selecciona el grupo y lleva alli la camara. */
static void recupera_grupo(play_game *g, int grupo)
{
	ee_sk_match *m = &g->skirmish;
	unsigned bit = 1u << grupo;
	size_t i;

	if (!cuantos_del_grupo(g, grupo, &g->center_x, &g->center_y)) {
		snprintf(g->aviso, sizeof g->aviso, "El grupo %d est\xe1 vac\xedo: Ctrl+%d lo crea",
			grupo, grupo);
		g->aviso_error = 1;
		muestra_aviso(g);
		return;
	}
	g->tarjeta_pagina = 0;
	for (i = 0; i < m->n_entities; i++)
		m->entities[i].selected = m->entities[i].alive && m->entities[i].team == mi_equipo &&
			!ee_sk_aboard(&m->entities[i]) && (m->entities[i].grupos & bit) != 0;
}

/* Selecciona el siguiente ciudadano sin ordenes y lleva alli la camara. */
static void siguiente_parado(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	int total = (int)m->n_entities, k, cual;

	for (k = 1; k <= total; k++) {
		const ee_sk_entity *e = &m->entities[cual = (g->parado_en + k) % total];

		if (e->alive && e->team == mi_equipo && e->state == EE_SK_IDLE && ee_sk_is_builder(m, e))
			break;
	}
	if (k > total) {
		avisa(g, "Ning\xfan ciudadano est\xe1 parado");
		return;
	}
	g->parado_en = cual;
	g->tarjeta_pagina = 0;
	for (k = 0; k < total; k++)
		m->entities[k].selected = k == cual;
	g->center_x = m->entities[cual].x;
	g->center_y = m->entities[cual].y;
}

/* Mira si han pegado a algo propio: lo marca en el minimapa y, si no se ve en
 * pantalla, avisa de vez en cuando. */
static void vigila_ataques(play_game *g, int ms)
{
	const ee_sk_match *m = &g->skirmish;
	int w = g->width, h = g->height, x, y;

	g->ataque_ms = g->ataque_ms > ms ? g->ataque_ms - ms : 0;
	g->maravilla_ms = g->maravilla_ms > ms ? g->maravilla_ms - ms : 0;
	g->alarma_ms = g->alarma_ms > ms ? g->alarma_ms - ms : 0;
	if (m->golpes[mi_equipo] == g->golpes)
		return;
	g->golpes = m->golpes[mi_equipo];
	g->ataque_ms = EE_PLAY_ATAQUE_MS;
	if (g->alarma_ms > 0)
		return;
	proyecta_xy(g, m->golpe_x[mi_equipo], m->golpe_y[mi_equipo],
		altura_xy(&g->terrain, m->golpe_x[mi_equipo], m->golpe_y[mi_equipo]), w, h, &x, &y);
	if (x >= 0 && y >= 0 && x < w && y < h && !hud_bloquea_raton(g, x, y, w, h))
		return;
	snprintf(g->aviso, sizeof g->aviso, centro_de(g, 0, NULL, NULL) ? "Atacan: %s" :
		"Atacan: %s (Espacio para ir)",
		hud_nombre_objeto(m, m->golpe_en[mi_equipo]));
	g->aviso_error = 1;
	muestra_aviso(g);
	g->alarma_ms = EE_PLAY_ALARMA_MS;
}

/* Bloquea las puertas seleccionadas o, si ya lo estan todas, las desbloquea. 0 si no hay
 * ninguna o hay ciudadanos, que con esa tecla las construyen. */
static int alterna_puertas(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	int n = 0, abiertas = 0;
	size_t i;

	if (hud_construye(g))
		return 0;
	for (i = 0; i < m->n_entities; i++) {
		const ee_sk_entity *e = &m->entities[i];

		if (!e->alive || e->team != mi_equipo || !e->selected || !e->grupo || e->under_construction)
			continue;
		n++;
		abiertas += !e->bloqueada;
	}
	for (i = 0; n && i < m->n_entities; i++)
		if (m->entities[i].alive && m->entities[i].team == mi_equipo && m->entities[i].selected)
			(void)manda_orden(g, &(ee_orden){ .que = EE_ORD_BLOQUEA, .a = (int)i, .b = abiertas > 0 },
				NULL);
	if (n)
		avisa(g, abiertas ? "Puerta bloqueada: no pasa nadie" : "Puerta desbloqueada");
	return n;
}

void tropa_manda(play_game *g, int cual)
{
	static const int modos[TROPA_BOTONES] = { EE_SK_MODO_ATACA, EE_SK_MODO_PATRULLA,
		EE_SK_MODO_ESCOLTA, 0 };
	int sel[EE_SK_MAX_ENTITIES];
	size_t n = unidades_elegidas(g, sel);
	ee_orden_resultado r;

	if (!n) {
		avisa(g, "Selecciona antes las unidades que van a marchar");
		g->aviso_error = 1;
		return;
	}
	if (g->modo_construccion)
		sale_construccion(g);
	g->modo_poblar = 0;
	g->modo_marcha = modos[cual];
	if (cual != TROPA_EXPLORA)
		return;
	(void)manda_orden(g, &(ee_orden){ .que = EE_ORD_EXPLORA, .sel = sel, .n = n }, &r);
	avisa(g, r.hecha ? "A explorar: van a lo que falta por ver" : ee_sk_has_fog(&g->skirmish) ?
		"No queda nada por explorar a su alcance" : "El mapa entero est\xe1 a la vista");
	g->aviso_error = !r.hecha;
}

/* Tecla de la escaramuza (letra minuscula, cifra o EE_PLAY_TECLA_*). Las de la
 * camara las lleva la ventana. 1 si hay que salir. */
int pulsa_tecla(play_game *g, int tecla)
{
	ee_sk_match *m = &g->skirmish;
	int casilla = -1;
	size_t i;

	if (campana_tecla(g, tecla))
		return 0;
	if (tecla >= EE_PLAY_CON_CTRL) {
		tecla -= EE_PLAY_CON_CTRL;
		if (tecla >= '0' && tecla <= '9')
			guarda_grupo(g, tecla - '0');
		return 0;
	}
	if (ejercito_tecla(g, tecla))
		return 0;
	/* con el panel de investigacion abierto, las cifras, RePag/AvPag y Esc son
	 * suyas y no llegan a las ordenes de unidad */
	if (g->modo_investigacion) {
		if (tecla == EE_PLAY_TECLA_ESC) {
			g->modo_investigacion = 0;
			return 0;
		}
		if (tecla == EE_PLAY_TECLA_REPAG) {
			pasa_investigacion(g, -1);
			return 0;
		}
		if (tecla == EE_PLAY_TECLA_AVPAG) {
			pasa_investigacion(g, 1);
			return 0;
		}
		if (tecla == EE_PLAY_TECLA_TAB) {
			cambia_investigacion(g, (g->investigacion_grupo + 1) % TEC_GRUPOS);
			return 0;
		}
		if (tecla >= '1' && tecla <= '9') {
			uint32_t tech_id = hud_fila_investigacion(g, tecla - '1');

			if (tech_id) {
				accion_investigacion(g, tech_id, g->aviso, sizeof g->aviso);
				muestra_aviso(g);
			}
			return 0;
		}
	}
	if (tecla >= '0' && tecla <= '9' && (!hud_entrena(g) ||
		cuantos_del_grupo(g, tecla - '0', NULL, NULL))) {
		recupera_grupo(g, tecla - '0');
		return 0;
	}
	if (tecla == 'm' && alterna_puertas(g))
		return 0;
	if (tecla == 'l' && !hud_construye(g) && misil_elegido(g, NULL)) {
		if (g->modo_construccion)
			sale_construccion(g);
		g->modo_poblar = 0;
		g->modo_marcha = EE_PLAY_MODO_MISIL;
		return 0;
	}
	if (tecla == 'b' && !hud_construye(g)) {
		int aviones = elige_aviones_de_a_bordo(g);

		if (!aviones) {
			avisa(g, "No tiene aviones: enc\xe1rgalos con las cifras");
			g->aviso_error = 1;
		}
		if (aviones >= 0 || cazas_piden_reunion(g))
			return 0;
	}
	if (tecla == 'o' && !hud_construye(g) && cambia_actitud(g, 1))
		return 0;
	if (poderes_pulsa_tecla(g, tecla))
		return 0;
	casilla = orden_de_tecla(g, tecla);
	if (casilla == -1 && (tecla == 's' || tecla == 'f') && !hud_construye(g)) {
		tropa_manda(g, tecla == 's' ? TROPA_ESCOLTA : TROPA_EXPLORA);
		return 0;
	}
	if (casilla != -1) {
		(void)accion_casilla(g, casilla, g->aviso, sizeof g->aviso);
		muestra_aviso(g);
		return 0;
	}
	switch (tecla) {
	case EE_PLAY_TECLA_SUPR:
		cancela_algo(g);
		return 0;
	case 'w':
	case 'y':
		tropa_manda(g, tecla == 'w' ? TROPA_AVANZA : TROPA_PATRULLA);
		return 0;
	case EE_PLAY_TECLA_ESC:
		if (g->modo_marcha) {
			g->modo_marcha = 0;
			return 0;
		}
		if (g->modo_poblar) {
			g->modo_poblar = 0;
			avisa(g, "");
			return 0;
		}
		if (!g->modo_construccion)
			return 1;
		sale_construccion(g);
		return 0;
	case 'q':
		return 1;
	case 'r':
		if (g->en_red)
			return 0; /* no se reinicia por los demas */
		prepara_escaramuza(g, 1);
		camara_inicial(g);
		g->tarjeta_pagina = 0;
		g->modo_construccion = 0;
		g->modo_poblar = 0;
		g->modo_marcha = 0;
		g->traza_muro = 0;
		g->modo_investigacion = 0;
		ejercito_cierra(g);
		avisa(g, "Partida reiniciada");
		return 0;
	case 'a':
		g->tarjeta_pagina = 0;
		for (i = 0; i < m->n_entities; i++)
			m->entities[i].selected = m->entities[i].alive &&
				m->entities[i].team == mi_equipo && !m->entities[i].building &&
				!ee_sk_hidden(m, &m->entities[i]);
		return 0;
	case 'd':
		siguiente_parado(g);
		return 0;
	case ' ':
		if (centro_de(g, 0, &g->center_x, &g->center_y))
			return 0;
		if (m->golpes[mi_equipo]) {
			g->center_x = m->golpe_x[mi_equipo];
			g->center_y = m->golpe_y[mi_equipo];
		} else {
			avisa(g, "Selecciona algo para ir all\xed: a\xfan no te han atacado");
		}
		return 0;
	case 'h':
		g->modo_poblar = 0;
		if (!hud_construye(g)) {
			avisa(g, "Selecciona antes los ciudadanos que van a poblar un edificio");
			g->aviso_error = 1;
			return 0;
		}
		g->modo_construccion = 0;
		g->modo_marcha = 0;
		g->traza_muro = 0;
		g->modo_poblar = 1;
		return 0;
	case EE_PLAY_TECLA_TAB:
	case EE_PLAY_TECLA_AVPAG:
		pasa_pagina(g, 1);
		return 0;
	case EE_PLAY_TECLA_REPAG:
		pasa_pagina(g, -1);
		return 0;
	case 'e':
		casilla = EE_PLAY_CASILLA_EPOCA;
		break;
	case 'i':
		casilla = EE_PLAY_CASILLA_INVESTIGA;
		break;
	case '0':
		casilla = 9; /* la decima unidad */
		break;
	default:
		if (tecla >= '1' && tecla <= '9')
			casilla = tecla - '1';
		for (i = 0; hud_tecla_edificio[i]; i++)
			if (tecla == hud_tecla_en_minuscula(hud_tecla_edificio[i]))
				casilla = EE_PLAY_CASILLA_EDIFICIO - (int)i;
	}
	if (casilla != -1) {
		g->modo_poblar = 0;
		g->modo_marcha = 0;
		(void)accion_casilla(g, casilla, g->aviso, sizeof g->aviso);
		muestra_aviso(g);
	}
	return 0;
}

int tecla_camara(play_game *g, int tecla)
{
	float pan = g->distance * 0.06f;

	switch (tecla) {
	case EE_PLAY_TECLA_IZQUIERDA: desplaza_camara(g, -pan, 0.0f); break;
	case EE_PLAY_TECLA_DERECHA: desplaza_camara(g, pan, 0.0f); break;
	case EE_PLAY_TECLA_ARRIBA: desplaza_camara(g, 0.0f, pan); break;
	case EE_PLAY_TECLA_ABAJO: desplaza_camara(g, 0.0f, -pan); break;
	case '=': case '+': zoom_camara(g, 0.9f); break;
	case '-': zoom_camara(g, 1.1f); break;
	default: return 0;
	}
	return 1;
}

void rueda_camara(play_game *g, int acerca)
{
	int cual;

	if (campana_rueda(g, acerca) || ejercito_rueda(g, acerca))
		return;
	/* sobre el panel de investigacion, pasa sus paginas */
	if (g->raton_dentro && hud_pieza_investigacion(g, g->raton_x, g->raton_y, g->width, g->height,
		&cual) != INV_NADA) {
		pasa_investigacion(g, acerca ? -1 : 1);
		return;
	}
	zoom_camara(g, acerca ? 0.88f : 1.14f);
}

/* Donde estaba cada entidad antes del ultimo paso, para dibujarla entre los dos. */
typedef struct {
	float x, y, altura, dir_x, dir_y;
	uint32_t type_id;
	int vivo;
} posicion_vista;

static posicion_vista *antes, *reales;
static size_t n_antes, caben_antes;

static void copia_posicion(posicion_vista *p, const ee_sk_entity *e)
{
	p->x = e->x;
	p->y = e->y;
	p->altura = e->altura;
	p->dir_x = e->dir_x;
	p->dir_y = e->dir_y;
	p->type_id = e->type_id;
	p->vivo = e->alive;
}

static void guarda_posiciones(const play_game *g)
{
	const ee_sk_match *m = &g->skirmish;
	size_t i;

	if (m->n_entities > caben_antes) {
		caben_antes = m->n_entities + 256;
		antes = (posicion_vista *)ee_realloc(antes, caben_antes * sizeof *antes);
		reales = (posicion_vista *)ee_realloc(reales, caben_antes * sizeof *reales);
	}
	for (i = 0; i < m->n_entities; i++)
		copia_posicion(&antes[i], &m->entities[i]);
	n_antes = m->n_entities;
}

#define ANCHO_VENTANA 1100
#define ALTO_VENTANA 760

static int g_pantalla_dada; /* 1: con --ventana */
static int g_pantalla = PANTALLA_VENTANA; /* la pedida; la ventana la pone cuando la mira */

int pantalla_modo(void)
{
	return g_pantalla;
}

void pantalla_pide(int modo)
{
	g_pantalla = modo;
}

static int g_fichas_dadas; /* 1: con --fichas */
static int g_dibujo_dado;  /* 1: con --gpu o --software */
static int g_fichas = FICHAS_CON_ALT;

int fichas_modo(void)
{
	return g_fichas;
}

void fichas_pide(int modo)
{
	g_fichas = modo;
}

int fichas_visibles(const play_game *g)
{
	return g_fichas == FICHAS_SIEMPRE || (g_fichas == FICHAS_CON_ALT && g->tecla_ficha);
}

void olvida_posiciones(void)
{
	n_antes = 0;
}

#ifdef EE_HAVE_SDL
static size_t n_reales;

/* Mientras se dibuja, cada unidad esta entre su sitio de antes y el de ahora. */
static void pon_interpoladas(play_game *g)
{
	ee_sk_match *m = &g->skirmish;
	float k = (float)g->resto_ms / (float)EE_PLAY_PASO_MS;
	size_t i;

	n_reales = n_antes < m->n_entities ? n_antes : m->n_entities;
	for (i = 0; i < n_reales; i++) {
		ee_sk_entity *e = &m->entities[i];
		const posicion_vista *a = &antes[i];
		float dx = e->x - a->x, dy = e->y - a->y, norma, gx, gy;

		copia_posicion(&reales[i], e);
		/* otra entidad en el mismo hueco, o un salto: donde esta */
		if (!a->vivo || !e->alive || e->building || a->type_id != e->type_id || dx * dx + dy * dy > 4.0f)
			continue;
		e->x = a->x + k * dx;
		e->y = a->y + k * dy;
		e->altura = a->altura + k * (e->altura - a->altura);
		gx = a->dir_x + k * (e->dir_x - a->dir_x);
		gy = a->dir_y + k * (e->dir_y - a->dir_y);
		norma = sqrtf(gx * gx + gy * gy);
		if (norma > 0.1f) {
			e->dir_x = gx / norma;
			e->dir_y = gy / norma;
		}
	}
}

static void quita_interpoladas(play_game *g)
{
	size_t i;

	for (i = 0; i < n_reales && i < g->skirmish.n_entities; i++) {
		ee_sk_entity *e = &g->skirmish.entities[i];

		e->x = reales[i].x;
		e->y = reales[i].y;
		e->altura = reales[i].altura;
		e->dir_x = reales[i].dir_x;
		e->dir_y = reales[i].dir_y;
	}
	n_reales = 0;
}
#endif

void avanza_escaramuza(play_game *g, float dt)
{
	const ee_sk_match *m = &g->skirmish;
	int ms = (int)(dt * 1000.0f + 0.5f), avanzaba = m->avance[mi_equipo].en_curso;
	unsigned epoca = m->epoch[mi_equipo];

	g->reloj_ms += (unsigned)ms;
	if (campana_parada(g)) /* se leen los objetivos */
		return;
	sonido_entrada(g);
	campana_entrada(g);
	g->recurso_en = recurso_elegido(g);
	g->ajeno_en = ajeno_elegido(g);
	g->aviso_ms -= ms;
	if (g->aviso_ms < 0)
		g->aviso_ms = 0;
	g->resto_ms += campana_cine(g) ? (int)((float)ms * campana_ritmo(g) + 0.5f) : ms;
	if (g->red) /* al ritmo de los demas */
		g->resto_ms += ms * (ee_red_ritmo(g->red) - 100) / 100;
	while (g->resto_ms >= EE_PLAY_PASO_MS) {
		if (g->red && ee_red_pasos(g->red) <= 0) {
			g->resto_ms = EE_PLAY_PASO_MS; /* se espera a alguien: todo quieto donde esta */
			break;
		}
		guarda_posiciones(g);
		if (g->red) {
			(void)ee_red_paso(g->red, &g->skirmish, orden_hecha, g);
			if (g->huella_turno && !g->huella_red && ee_red_turno(g->red) == g->huella_turno)
				g->huella_red = ee_red_huella(&g->skirmish);
		} else if (g->en_red)
			ee_red_un_paso(&g->skirmish);
		else
			ee_sk_update(&g->skirmish, 0.001f * (float)EE_PLAY_PASO_MS);
		g->resto_ms -= EE_PLAY_PASO_MS;
		efectos_avanza(g);
		sonido_avanza(g);
	}
	campana_avanza(g, dt);
	vigila_ataques(g, ms);
	(void)misil_vigila(g);
	(void)religion_vigila(g);
	(void)poderes_vigila(g);
	(void)maravillas_vigila(g);
	if (vigila_rutas(g))
		muestra_aviso(g);
	if (m->epoch[mi_equipo] != epoca) {
		snprintf(g->aviso, sizeof g->aviso, "Nueva \xe9poca: %s",
			hud_etiqueta(ee_economy_epoch_name(m->epoch[mi_equipo])));
		g->aviso_error = 0;
		muestra_aviso(g);
	} else if (avanzaba && !m->avance[mi_equipo].en_curso) {
		snprintf(g->aviso, sizeof g->aviso,
			"Avance de \xe9poca anulado: has perdido el edificio. Se devuelve el coste");
		g->aviso_error = 1;
		muestra_aviso(g);
	}
}

#ifdef EE_HAVE_SDL
static int ventana(play_game *g)
{
	SDL_Window *win = NULL;
	SDL_Renderer *ren = NULL;
	SDL_Texture *tex = NULL;
	ee_framebuffer fb;
	Uint32 last, title_tick;
	int running = 1, w = 1100, h = 760, resized = 1, frames = 0;
	int vivos0, vivos1;

	memset(&fb, 0, sizeof fb);
	if (SDL_Init(SDL_INIT_VIDEO) != 0) {
		fprintf(stderr, "no se pudo iniciar SDL: %s\n", SDL_GetError());
		return 1;
	}
	win = SDL_CreateWindow("ee-play | Escenarios de Empire Earth",
		SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, SDL_WINDOW_RESIZABLE);
	if (!win)
		goto error;
	ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
	if (!ren)
		goto error;
	ee_render_set_filter(g->use_terrain_textures);
	last = title_tick = SDL_GetTicks();
	while (running) {
		SDL_Event e;
		Uint32 now = SDL_GetTicks();
		float dt = (float)(now - last) / 1000.0f;
		last = now;
		while (SDL_PollEvent(&e)) {
			if (e.type == SDL_QUIT)
				running = 0;
			else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
				/* un tamano nulo (ventana minimizada) no se aplica */
				if (e.window.data1 > 0 && e.window.data2 > 0) {
					w = e.window.data1;
					h = e.window.data2;
					resized = 1;
				}
			} else if (e.type == SDL_MOUSEBUTTONDOWN) {
				if (e.button.button == SDL_BUTTON_LEFT)
					(void)selecciona(g, e.button.x, e.button.y, w, h,
						(SDL_GetModState() & KMOD_SHIFT) != 0);
				else if (e.button.button == SDL_BUTTON_RIGHT)
					ordena_movimiento(g, e.button.x, e.button.y, w, h);
			} else if (e.type == SDL_MOUSEWHEEL) {
				rueda_camara(g, e.wheel.y > 0);
			} else if (e.type == SDL_KEYDOWN) {
				float pan = g->distance * 0.06f;
				switch (e.key.keysym.sym) {
				case SDLK_ESCAPE: case SDLK_q: running = 0; break;
				case SDLK_LEFT: desplaza_camara(g, -pan, 0.0f); break;
				case SDLK_RIGHT: case SDLK_d: desplaza_camara(g, pan, 0.0f); break;
				case SDLK_UP: case SDLK_w: desplaza_camara(g, 0.0f, pan); break;
				case SDLK_DOWN: case SDLK_s: desplaza_camara(g, 0.0f, -pan); break;
				case SDLK_EQUALS: case SDLK_PLUS: zoom_camara(g, 0.9f); break;
				case SDLK_MINUS: zoom_camara(g, 1.1f); break;
				case SDLK_r: reinicia(g); break;
				case SDLK_PAGEUP:
					if (g->has_economy && g->epoch + 1 < g->economy.n_epochs)
						g->epoch++;
					break;
				case SDLK_PAGEDOWN:
					if (g->has_economy && g->epoch > 0)
						g->epoch--;
					break;
				case SDLK_a: {
					int j;
					for (j = 0; j < EE_PLAY_UNITS; j++)
						g->units[j].selected = g->units[j].team == 0 && g->units[j].hp > 0.0f;
					break;
				}
				default: break;
				}
			}
		}
		actualiza(g, dt);
		if (resized) {
			if (tex) {
				SDL_DestroyTexture(tex);
				tex = NULL; /* si el nuevo bufer falla, no se destruye dos veces */
			}
			ee_fb_free(&fb);
			if (ee_fb_init(&fb, w, h) != 0)
				break;
			tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888,
				SDL_TEXTUREACCESS_STREAMING, w, h);
			resized = 0;
		}
		ee_fb_clear(&fb, 20, 26, 30);
		{
			play_view v;

			prepara_vista(g, &v, fb.width, fb.height);
			g->n_model_draws = 0;
			g->n_model_tris = 0;
			pinta_terreno(g, &fb, &v.cam);
			pinta_objetos_modelos(g, &fb, &v);
			pinta_modelos_unidades(g, &fb, &v);
			pinta_recursos(g, &fb, &v);
		}
		pinta_unidades(g, &fb);
		if (tex) {
			SDL_UpdateTexture(tex, NULL, fb.color, fb.width * 4);
			SDL_RenderClear(ren);
			SDL_RenderCopy(ren, tex, NULL, NULL);
			SDL_RenderPresent(ren);
		}
		if (now - title_tick >= 250) {
			int i, selected = 0;
			vivos0 = vivos1 = 0;
			for (i = 0; i < EE_PLAY_UNITS; i++) {
				if (g->units[i].hp <= 0.0f) continue;
				if (g->units[i].team == 0) vivos0++; else vivos1++;
				if (g->units[i].team == 0 && g->units[i].selected) selected++;
			}
			if (g->result)
				SDL_SetWindowTitle(win, g->result > 0 ? "ee-play | Victoria | R reinicia" :
					"ee-play | Derrota | R reinicia");
			else {
				char title[256];
				if (g->has_economy)
					snprintf(title, sizeof title,
						"ee-play | Epoca %s | F %.0f W %.0f S %.0f G %.0f I %.0f | Aliados %d/%d",
						ee_economy_epoch_name(g->epoch), g->stock[EE_RESOURCE_FOOD],
						g->stock[EE_RESOURCE_WOOD], g->stock[EE_RESOURCE_STONE],
						g->stock[EE_RESOURCE_GOLD], g->stock[EE_RESOURCE_IRON], vivos0, vivos1);
				else
					snprintf(title, sizeof title, "ee-play | Aliados %d | Rivales %d | Seleccionados %d",
						vivos0, vivos1, selected);
				SDL_SetWindowTitle(win, title);
			}
			title_tick = now;
		}
		frames++;
		if (g->frame_limit > 0 && frames >= g->frame_limit)
			running = 0;
		SDL_Delay(16);
	}
	if (g->shot && fb.color && escribe_png(&fb, g->shot) != 0)
		ee_warn("no se pudo escribir '%s'", g->shot);
	ee_fb_free(&fb);
	if (tex) SDL_DestroyTexture(tex);
	if (ren) SDL_DestroyRenderer(ren);
	if (win) SDL_DestroyWindow(win);
	SDL_Quit();
	return 0;

error:
	fprintf(stderr, "no se pudo crear la ventana SDL: %s\n", SDL_GetError());
	if (ren) SDL_DestroyRenderer(ren);
	if (win) SDL_DestroyWindow(win);
	SDL_Quit();
	return 1;
}

/* Codigo EE_PLAY_TECLA_* de una tecla de SDL, o 0 si el juego no la usa. */
static int tecla_de_sdl(SDL_Keycode sym)
{
	switch (sym) {
	case SDLK_LEFT: return EE_PLAY_TECLA_IZQUIERDA;
	case SDLK_RIGHT: return EE_PLAY_TECLA_DERECHA;
	case SDLK_UP: return EE_PLAY_TECLA_ARRIBA;
	case SDLK_DOWN: return EE_PLAY_TECLA_ABAJO;
	case SDLK_PAGEUP: return EE_PLAY_TECLA_REPAG;
	case SDLK_PAGEDOWN: return EE_PLAY_TECLA_AVPAG;
	case SDLK_HOME: return EE_PLAY_TECLA_INICIO;
	case SDLK_END: return EE_PLAY_TECLA_FIN;
	case SDLK_KP_ENTER: return EE_PLAY_TECLA_INTRO;
	case SDLK_F1: return EE_PLAY_TECLA_F1;
	case SDLK_F4: return EE_PLAY_TECLA_F4;
	case SDLK_F5: return EE_PLAY_TECLA_F5;
	case SDLK_F6: return EE_PLAY_TECLA_F6;
	case SDLK_F7: return EE_PLAY_TECLA_F7;
	case SDLK_F9: return EE_PLAY_TECLA_F9;
	default: break;
	}
	if (sym == ';') /* donde no hay enie, su tecla */
		return 0xf1;
	if (sym == '\\') /* y donde no hay cedilla, la suya */
		return 0xe7;
	if (sym == '`') /* la de la derecha de la P, segun el teclado */
		return '[';
	if (sym == ']') /* y la siguiente, donde no hay tecla de '<' */
		return '<';
	/* las demas teclas de SDL valen su codigo ASCII; la enie y la cedilla, el suyo de latin-1 */
	return (sym > 0 && sym < 128) || sym == 0xf1 || sym == 0xe7 ? (int)sym : 0;
}

/* Texto en UTF-8, tal como sale del teclado; lo que no este en latin-1 no se escribe. */
static void escribe_en_el_menu(play_menu *menu, const char *utf8, int w, int h)
{
	char texto[64];
	const char *s;

	menu_a_latin1(utf8, texto, sizeof texto);
	for (s = texto; *s; s++)
		if ((unsigned char)*s >= 32)
			menu_tecla(menu, (unsigned char)*s, w, h);
}

/* Lo que se dibuja y lo que mide la ventana: por encima de PIXELES_DIBUJO se dibuja a la mitad
 * (o menos) y se amplia, que el dibujo es por software. */
#define PIXELES_DIBUJO (2560 * 1600)

static int reduccion_de(int w, int h)
{
	int r = 1;

	while ((w / r) * (h / r) > PIXELES_DIBUJO)
		r++;
	return r;
}

/* Tamano con el que se dibuja en una ventana de vw x vh, y cuantos pixeles suyos hace cada uno. */
static void mide_dibujo(int vw, int vh, int *w, int *h, float *reduce)
{
	int r = reduccion_de(vw, vh);

	if (tactil_tamano(vw, vh, w, h)) {
		*reduce = (float)vh / (float)*h;
		return;
	}
	*reduce = (float)r;
	*w = vw / r;
	*h = vh / r;
}

/* Lo que se recuerda de Opciones entre sesiones, en pantalla.txt. */
enum { AJUSTE_PANTALLA, AJUSTE_ANCHO, AJUSTE_ALTO, AJUSTE_SOMBRAS, AJUSTE_SUAVIZADO, AJUSTE_FICHAS,
	AJUSTE_DIBUJO, AJUSTE_BORDES, AJUSTES };
static const char *const nombre_ajuste[AJUSTES] = { "pantalla", "ancho", "alto", "sombras",
	"suavizado", "fichas", "dibujo", "bordes" };
static int ajuste[AJUSTES];

/* Lo que se da en la linea de ordenes manda sobre lo guardado. */
static void lee_pantalla(play_game *g)
{
	FILE *f = ajustes_abre("pantalla.txt", "r");
	char linea[64], nombre[16];
	int leido[AJUSTES] = { 0, g->width, g->height, 1, 1, FICHAS_CON_ALT, DIBUJO_AUTO, BORDES_NORMAL }, v, k;

	while (f && fgets(linea, sizeof linea, f))
		for (k = 0; k < AJUSTES; k++)
			if (sscanf(linea, "%15s %d", nombre, &v) == 2 && !strcmp(nombre, nombre_ajuste[k]))
				leido[k] = v;
	if (f)
		fclose(f);
	if (!g_pantalla_dada && leido[AJUSTE_PANTALLA] >= 0 && leido[AJUSTE_PANTALLA] < PANTALLAS)
		pantalla_pide(leido[AJUSTE_PANTALLA]);
	if (!g_fichas_dadas && leido[AJUSTE_FICHAS] >= 0 && leido[AJUSTE_FICHAS] < FICHAS_MODOS)
		fichas_pide(leido[AJUSTE_FICHAS]);
	if (!g_dibujo_dado && leido[AJUSTE_DIBUJO] >= 0 && leido[AJUSTE_DIBUJO] < DIBUJOS)
		dibujo_pide(leido[AJUSTE_DIBUJO]);
	if (!g_bordes_dados && leido[AJUSTE_BORDES] >= 0 && leido[AJUSTE_BORDES] < BORDES_MODOS)
		bordes_pide(leido[AJUSTE_BORDES]);
	if (g->width == ANCHO_VENTANA && g->height == ALTO_VENTANA &&
		leido[AJUSTE_ANCHO] >= EE_HUD_MIN_ANCHO && leido[AJUSTE_ANCHO] <= 16384 &&
		leido[AJUSTE_ALTO] >= EE_HUD_MIN_ALTO && leido[AJUSTE_ALTO] <= 16384) {
		g->width = leido[AJUSTE_ANCHO];
		g->height = leido[AJUSTE_ALTO];
	}
	g->con_sombras = g->con_sombras && leido[AJUSTE_SOMBRAS];
	g->con_suavizado = g->con_suavizado && leido[AJUSTE_SUAVIZADO];
	escena_opciones(g->con_sombras, g->con_suavizado);
	ajuste[AJUSTE_PANTALLA] = pantalla_modo();
	ajuste[AJUSTE_ANCHO] = g->width;
	ajuste[AJUSTE_ALTO] = g->height;
	ajuste[AJUSTE_SOMBRAS] = g->con_sombras;
	ajuste[AJUSTE_SUAVIZADO] = g->con_suavizado;
	ajuste[AJUSTE_FICHAS] = fichas_modo();
	ajuste[AJUSTE_DIBUJO] = dibujo_pedido();
	ajuste[AJUSTE_BORDES] = bordes_modo();
}

/* Solo escribe si algo ha cambiado en la sesion. */
static void guarda_pantalla(const play_menu *mn, const SDL_Rect *sitio)
{
	int ahora[AJUSTES], k;
	FILE *f;

	ahora[AJUSTE_PANTALLA] = pantalla_modo();
	ahora[AJUSTE_ANCHO] = sitio->w;
	ahora[AJUSTE_ALTO] = sitio->h;
	ahora[AJUSTE_SOMBRAS] = mn->plantilla.con_sombras;
	ahora[AJUSTE_SUAVIZADO] = mn->plantilla.con_suavizado;
	ahora[AJUSTE_FICHAS] = fichas_modo();
	ahora[AJUSTE_DIBUJO] = dibujo_pedido();
	ahora[AJUSTE_BORDES] = bordes_modo();
	if (!memcmp(ahora, ajuste, sizeof ahora))
		return;
	f = ajustes_abre("pantalla.txt", "w");
	for (k = 0; f && k < AJUSTES; k++)
		fprintf(f, "%s %d\n", nombre_ajuste[k], ahora[k]);
	if (f)
		fclose(f);
}

/* Pone la ventana como pide `modo`; `sitio` guarda la posicion y el tamano con marco. */
static void aplica_pantalla(SDL_Window *win, int antes, int modo, SDL_Rect *sitio)
{
	SDL_Rect r;

	if (antes == PANTALLA_VENTANA) {
		SDL_GetWindowPosition(win, &sitio->x, &sitio->y);
		SDL_GetWindowSize(win, &sitio->w, &sitio->h);
	}
	if (antes == PANTALLA_COMPLETA)
		SDL_SetWindowFullscreen(win, 0);
	SDL_SetWindowGrab(win, SDL_FALSE);
	if (modo == PANTALLA_COMPLETA) {
		if (SDL_SetWindowFullscreen(win, SDL_WINDOW_FULLSCREEN_DESKTOP) != 0) {
			ee_warn("sin pantalla completa: %s", SDL_GetError());
			pantalla_pide(PANTALLA_VENTANA);
			modo = PANTALLA_VENTANA;
		} else {
			SDL_SetWindowGrab(win, SDL_TRUE);
			return;
		}
	}
	SDL_SetWindowBordered(win, modo == PANTALLA_VENTANA);
	if (modo == PANTALLA_VENTANA ||
		SDL_GetDisplayBounds(SDL_GetWindowDisplayIndex(win), &r) != 0)
		r = *sitio;
	SDL_SetWindowSize(win, r.w, r.h);
	SDL_SetWindowPosition(win, r.x, r.y);
}

/* Un fotograma: la partida, el sonido y el dibujo. No toca la ventana, asi que puede ir en otro
 * hilo mientras el principal, el unico que puede con las llamadas de SDL, manda el anterior. */
typedef struct {
	play_game *g;
	play_menu *menu;
	ee_framebuffer fb;
	float dt;
	double ms; /* lo que costo */
	ee_hilo *hilo;
	SDL_sem *hay, *hecho;
	int ocupado; /* solo lo mira el hilo principal */
	int acaba;
	int ventana_w, ventana_h; /* para la GPU */
} pintor;

static double ms_desde(Uint64 t)
{
	return (double)(SDL_GetPerformanceCounter() - t) * 1000.0 / (double)SDL_GetPerformanceFrequency();
}

static void hace_fotograma(pintor *p)
{
	Uint64 t = SDL_GetPerformanceCounter();
	play_game *g = p->g;

	if (p->menu)
		menu_avanza(p->menu, p->dt);
	else
		avanza_escaramuza(g, p->dt);
	sonido_fotograma(g, !p->menu || p->menu->hay_partida, p->dt);
	pon_interpoladas(g);
	if (gpu_dibuja())
		gpu_empieza(&p->fb, p->ventana_w, p->ventana_h);
	if (p->menu)
		menu_pinta(p->menu, &p->fb);
	else
		render_escaramuza(g, &p->fb);
	tactil_pinta(p->menu, &p->fb);
	if (gpu_dibuja())
		gpu_termina(&p->fb);
	quita_interpoladas(g);
	p->ms = ms_desde(t);
}

static void bucle_pintor(void *datos)
{
	pintor *p = (pintor *)datos;

	for (;;) {
		SDL_SemWait(p->hay);
		if (p->acaba)
			return;
		hace_fotograma(p);
		SDL_SemPost(p->hecho);
	}
}

/* Sin hilo tambien se juega: cada fotograma se hace y se presenta seguido. */
static void pintor_abre(pintor *p)
{
	p->hay = SDL_CreateSemaphore(0);
	p->hecho = SDL_CreateSemaphore(0);
	if (p->hay && p->hecho)
		p->hilo = ee_hilo_crea(bucle_pintor, p);
}

/* 1 si habia un fotograma en marcha: ya esta en `fb`. */
static int pintor_espera(pintor *p)
{
	if (!p->ocupado)
		return 0;
	SDL_SemWait(p->hecho);
	p->ocupado = 0;
	return 1;
}

static void pintor_empieza(pintor *p)
{
	p->ocupado = 1;
	SDL_SemPost(p->hay);
}

static void pintor_cierra(pintor *p)
{
	(void)pintor_espera(p);
	if (p->hilo) {
		p->acaba = 1;
		SDL_SemPost(p->hay);
		ee_hilo_espera(p->hilo);
	}
	if (p->hay)
		SDL_DestroySemaphore(p->hay);
	if (p->hecho)
		SDL_DestroySemaphore(p->hecho);
}

/* Devuelve los ms que ha costado. Con la GPU, `color` NULL es que ya esta dibujado. */
static double presenta(SDL_Window *win, SDL_Renderer *ren, SDL_Texture *tex,
		const unsigned char *color, int ancho, int alto)
{
	Uint64 t = SDL_GetPerformanceCounter();

	if (gpu_hay()) {
		gpu_presenta(win, color, ancho, alto);
	} else if (tex && color) {
		SDL_UpdateTexture(tex, NULL, color, ancho * 4);
		SDL_RenderClear(ren);
		SDL_RenderCopy(ren, tex, NULL, NULL);
		SDL_RenderPresent(ren);
	}
	return ms_desde(t);
}

/* Dibujar uno mientras se manda otro solo compensa si las dos cosas seguidas no caben en 1/60 s:
 * si caben, cada fotograma se ve en cuanto esta hecho. Los dos limites evitan ir y venir. */
#define SOLAPA_DESDE_MS 16.0
#define SOLAPA_HASTA_MS 12.0

/* Ventana de la escaramuza: camara, seleccion, ordenes, cola de produccion y
 * avance de epoca sobre el modulo de reglas. Con `menu`, la entrada, la
 * simulacion y el dibujo pasan por el, que abre y cierra las partidas. */
/* La direccion del relay que se ha escrito en el menu, para la proxima vez. */
static void guarda_relay(play_menu *mn)
{
	FILE *f = mn->red.relay_nuevo ? ajustes_abre("relay.txt", "w") : NULL;

	mn->red.relay_nuevo = 0;
	if (f) {
		fprintf(f, "%s\n", mn->red.relay);
		fclose(f);
	}
}

static int ventana_escaramuza(play_game *g, play_menu *menu)
{
	SDL_Window *win = NULL;
	SDL_Renderer *ren = NULL;
	SDL_Texture *tex = NULL;
	pintor p;
	unsigned char *otro = NULL; /* donde no se esta dibujando */
	const char *forzado = getenv("EE_SOLAPA"); /* 0 nunca, 1 siempre */
	double ms_presenta = 0.0, media = 0.0; /* de lo que cuesta un fotograma entero */
	int solapa = 0, solapados = 0;
	Uint32 last, title_tick, primero, minimo, dura, visto = 0;
	int running = 1, w = g->width, h = g->height, resized = 1, frames = 0, apartada = 0;
	int modo = PANTALLA_VENTANA;
	float reduce = 1.0f;
	FILE *informe;
	SDL_Rect sitio = { 0, 0, 0, 0 };

	memset(&p, 0, sizeof p);
	p.g = g;
	p.menu = menu;
	tactil_abre();
	if (SDL_Init(SDL_INIT_VIDEO) != 0) {
		fprintf(stderr, "no se pudo iniciar SDL: %s\n", SDL_GetError());
		return 1;
	}
	win = gpu_ventana_nueva("ee-play | Escaramuza de Empire Earth", w, h, SDL_WINDOW_RESIZABLE |
		(tactil_hay() ? SDL_WINDOW_FULLSCREEN : 0));
	if (!win)
		goto error;
	/* por debajo de este tamano el HUD no cabe */
	SDL_SetWindowMinimumSize(win, EE_HUD_MIN_ANCHO, EE_HUD_MIN_ALTO);
	if (!gpu_hay() && !(ren = SDL_CreateRenderer(win, -1, tactil_hay() ? 0 : SDL_RENDERER_SOFTWARE)))
		goto error;
	printf("dibujo: %s\n", gpu_dibuja() ? gpu_nombre() : "por software");
	if (!gpu_hay() && dibujo_pedido() != DIBUJO_SOFTWARE)
		printf("no se usa la GPU: %s\n", gpu_nombre());
	if ((informe = ajustes_abre("dibujo.txt", "w")) != NULL) {
		gpu_informe(informe);
		fclose(informe);
	}
	fflush(stdout);
	if (tactil_hay()) { /* la ventana es toda la pantalla, se pida lo que se pida */
		SDL_GetWindowSize(win, &p.ventana_w, &p.ventana_h);
		mide_dibujo(p.ventana_w, p.ventana_h, &w, &h, &reduce);
	} else {
		p.ventana_w = w;
		p.ventana_h = h;
	}
	ee_render_set_filter(g->use_terrain_textures);
	sonido_abre(menu ? menu->n_juegos ? menu->juegos[0].datos : NULL : g->assets_path);
	pintor_abre(&p);
	last = title_tick = primero = SDL_GetTicks();
	while (running) {
		SDL_Event e;
		int pendiente = pintor_espera(&p); /* desde aqui la partida es de este hilo */
		Uint32 now = SDL_GetTicks();
		float dt = (float)(now - last) / 1000.0f;

		last = now;
		if (dt > 0.25f)
			dt = 0.25f; /* ventana detenida: no se simula de golpe */
		while (SDL_PollEvent(&e)) {
			if (tactil_evento(menu, &e, w, h))
				continue;
			if (e.type == SDL_QUIT)
				running = 0;
			else if (e.type == SDL_RENDER_DEVICE_RESET) { /* al volver a primer plano, en Android */
				gpu_recupera();
				if (ren) {
					if (tex)
						SDL_DestroyTexture(tex);
					tex = NULL;
					SDL_DestroyRenderer(ren);
					ren = SDL_CreateRenderer(win, -1, 0);
				}
				resized = 1;
			} else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
				/* un tamano nulo (ventana minimizada) no se aplica */
				if (e.window.data1 > 0 && e.window.data2 > 0) {
					p.ventana_w = e.window.data1;
					p.ventana_h = e.window.data2;
					mide_dibujo(p.ventana_w, p.ventana_h, &w, &h, &reduce);
					resized = 1;
				}
			} else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_LEAVE) {
				g->raton_dentro = 0;
			} else if (e.type == SDL_MOUSEBUTTONDOWN) {
				int aditivo = (SDL_GetModState() & KMOD_SHIFT ? EE_PLAY_RATON_MAYUS : 0) |
					(SDL_GetModState() & KMOD_CTRL ? EE_PLAY_RATON_CTRL : 0);

				if (menu)
					menu_raton_pulsa(menu, e.button.button, (int)(e.button.x / reduce),
						(int)(e.button.y / reduce), w, h, aditivo);
				else
					raton_pulsa(g, e.button.button, (int)(e.button.x / reduce), (int)(e.button.y / reduce),
						w, h, aditivo);
			} else if (e.type == SDL_MOUSEBUTTONUP) {
				if (menu)
					menu_raton_suelta(menu, e.button.button, (int)(e.button.x / reduce),
						(int)(e.button.y / reduce), w, h);
				else
					raton_suelta(g, e.button.button, (int)(e.button.x / reduce), (int)(e.button.y / reduce),
						w, h);
			} else if (e.type == SDL_MOUSEMOTION) {
				if (menu)
					menu_raton_mueve(menu, (int)(e.motion.x / reduce), (int)(e.motion.y / reduce), w, h);
				else
					raton_mueve(g, (int)(e.motion.x / reduce), (int)(e.motion.y / reduce), w, h);
			} else if (e.type == SDL_MOUSEWHEEL) {
				if (menu)
					menu_rueda(menu, e.wheel.y > 0, w, h);
				else
					rueda_camara(g, e.wheel.y > 0);
			} else if (e.type == SDL_TEXTINPUT) {
				if (menu && menu_escribe(menu))
					escribe_en_el_menu(menu, e.text.text, w, h);
			} else if (e.type == SDL_KEYDOWN) {
				int tecla = tecla_de_sdl(e.key.keysym.sym);

				if (e.key.keysym.sym == SDLK_F11 || (tecla == EE_PLAY_TECLA_INTRO &&
					(e.key.keysym.mod & KMOD_ALT))) {
					if (!e.key.repeat)
						pantalla_pide(modo == PANTALLA_VENTANA ? PANTALLA_COMPLETA : PANTALLA_VENTANA);
					continue;
				}
				/* mantenida, empezaria una partida y abriria la charla */
				if (tecla == EE_PLAY_TECLA_INTRO && e.key.repeat)
					continue;
				if (e.key.keysym.sym == SDLK_F8 && !e.key.repeat)
					sonido_silencia(g);
				/* solo las cifras se distinguen con Ctrl */
				if (tecla >= '0' && tecla <= '9' && (e.key.keysym.mod & KMOD_CTRL))
					tecla += EE_PLAY_CON_CTRL;

				if (menu && menu_escribe(menu) && e.key.keysym.sym >= 32 &&
					e.key.keysym.sym < 256 && e.key.keysym.sym != SDLK_DELETE)
					continue; /* llega como texto, con sus mayusculas y acentos */
				if (menu)
					menu_tecla(menu, tecla, w, h);
				else if (tecla && !tecla_camara(g, tecla) && pulsa_tecla(g, tecla))
					running = 0;
			}
		}
		if (menu && running && tactil_fondo()) {
			if (!apartada) { /* puede que ya no se vuelva */
				SDL_GetWindowSize(win, &sitio.w, &sitio.h);
				guarda_pantalla(menu, &sitio);
				sonido_guarda();
			}
			apartada = 1;
			tactil_espera(menu, dt);
			continue;
		}
		apartada = 0;
		/* con el tamano de ahora: los avisos dependen de lo que se ve */
		g->width = w;
		g->height = h;
		if (pantalla_modo() != modo && !tactil_hay()) {
			aplica_pantalla(win, modo, pantalla_modo(), &sitio);
			modo = pantalla_modo();
		}
		if (menu) {
			if (menu->salir)
				running = 0;
			guarda_relay(menu);
			if (menu->pide_ancho > 0) {
				if (!tactil_hay()) {
					SDL_SetWindowSize(win, menu->pide_ancho, menu->pide_alto);
					SDL_SetWindowPosition(win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
				}
				menu->pide_ancho = 0;
			}
		}
		if (resized) {
			if (tex) {
				SDL_DestroyTexture(tex);
				tex = NULL; /* si el nuevo bufer falla, no se destruye dos veces */
			}
			ee_fb_free(&p.fb);
			if (ee_fb_init(&p.fb, w, h) != 0)
				break;
			otro = (unsigned char *)ee_realloc(otro, (size_t)w * (size_t)h * 4);
			pendiente = 0; /* era del tamano de antes */
			if (ren)
				tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888,
					SDL_TEXTUREACCESS_STREAMING, w, h);
			resized = 0;
		}
		if (now - title_tick >= 250) {
			const ee_sk_match *m = &g->skirmish;
			char title[256];

			if (menu && menu->pantalla != MENU_JUEGO) {
				snprintf(title, sizeof title, "ee-play | Motor libre para Empire Earth");
			} else if (resultado_local(g) > 0) {
				snprintf(title, sizeof title, "ee-play | Victoria | R reinicia");
			} else if (resultado_local(g) < 0) {
				snprintf(title, sizeof title, "ee-play | Derrota | R reinicia");
			} else if (ee_sk_has_fog(m)) { /* de la oleada rival no se sabe nada */
				snprintf(title, sizeof title,
					"ee-play | Epoca %u %s | %.0f s | unidades %lu | soldados %lu",
					m->epoch[mi_equipo] + 1, ee_economy_epoch_name(m->epoch[mi_equipo]), m->time,
					(unsigned long)cuenta_equipo(m, mi_equipo, -1),
					(unsigned long)cuenta_equipo(m, mi_equipo, 1));
			} else {
				snprintf(title, sizeof title,
					"ee-play | Epoca %u %s | %.0f s | unidades %lu | soldados %lu | oleada rival %d",
					m->epoch[mi_equipo] + 1, ee_economy_epoch_name(m->epoch[mi_equipo]), m->time,
					(unsigned long)cuenta_equipo(m, mi_equipo, -1),
					(unsigned long)cuenta_equipo(m, mi_equipo, 1), m->ia[1].oleada);
			}
			SDL_SetWindowTitle(win, title);
			title_tick = now;
		}
		g->tecla_ficha = (SDL_GetModState() & KMOD_ALT) != 0 || tactil_ficha();
		if ((!menu || menu->pantalla == MENU_JUEGO) && !tactil_hay() &&
			(SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS)) {
			const char *sistema = SDL_GetCurrentVideoDriver();
			int vx, vy, mx, my;

			/* con un boton pulsado puede estar moviendo la ventana; y en Wayland no se sabe
			 * donde esta el raton si no esta dentro */
			if (!g->raton_dentro && sistema && strcmp(sistema, "wayland") != 0 && !SDL_GetGlobalMouseState(&mx, &my)) {
				SDL_GetWindowPosition(win, &vx, &vy);
				bordes_fuera(g, dt, (int)floor((mx - vx) / reduce), (int)floor((my - vy) / reduce),
					w, h);
			} else {
				bordes_camara(g, dt, w, h);
			}
		}
		if (!tactil_hay() && now - visto >= 40) { /* mirar lo que hay debajo no es gratis */
			const char *rutas[2 + MENU_JUEGOS];
			int k, cuantas = 0;

			rutas[cuantas++] = g->assets_path;
			rutas[cuantas++] = g->also_path;
			for (k = 0; menu && k < menu->n_juegos; k++)
				rutas[cuantas++] = menu->juegos[k].datos;
			puntero_pon(menu && menu->pantalla != MENU_JUEGO ? PUNTERO_NORMAL :
				puntero_que_toca(g, w, h), p.ventana_h, rutas, cuantas);
			visto = now;
		}
		p.dt = dt;
		media += (p.ms + ms_presenta - media) * 0.2;
		/* con la GPU no hace falta, y OpenGL es solo de este hilo */
		solapa = p.hilo && !gpu_dibuja() && (forzado ? atoi(forzado) != 0 :
			media > (solapa ? SOLAPA_HASTA_MS : SOLAPA_DESDE_MS));
		if (solapa) {
			unsigned char *hecho = p.fb.color;

			p.fb.color = otro;
			otro = hecho;
			pintor_empieza(&p);
			if (pendiente)
				ms_presenta = presenta(win, ren, tex, otro, w, h);
			solapados++;
		} else {
			hace_fotograma(&p);
			ms_presenta = presenta(win, ren, tex, gpu_dibuja() ? NULL : p.fb.color, w, h);
		}
		frames++;
		if (g->frame_limit > 0 && frames >= g->frame_limit)
			running = 0;
		/* solo lo que falte: si se tarda mas, no se espera */
		now = SDL_GetTicks() - now;
		gpu_ritmo(win, &minimo, &dura);
		if (now < minimo)
			SDL_Delay(dura - now);
	}
	pintor_cierra(&p);
	puntero_cierra();
	if (g->shot && gpu_dibuja()) { /* en `fb` solo esta lo de encima: se repite y se lee */
		p.dt = 0.0f;
		hace_fotograma(&p);
		gpu_copia(&p.fb);
	}
	if (g->frame_limit > 0) {
		Uint32 total = SDL_GetTicks() - primero;

		printf("ventana: %d fotogramas en %.2f s (%.1f por segundo), %d mientras se mandaba el anterior\n",
			frames, total / 1000.0, total ? frames * 1000.0 / total : 0.0, solapados);
	}
	if (g->shot && p.fb.color && escribe_png(&p.fb, g->shot) != 0)
		ee_warn("no se pudo escribir '%s'", g->shot);
	if (menu) {
		if (modo == PANTALLA_VENTANA)
			SDL_GetWindowSize(win, &sitio.w, &sitio.h);
		guarda_pantalla(menu, &sitio);
	}
	sonido_cierra();
	ee_fb_free(&p.fb);
	free(otro);
	gpu_cierra();
	if (tex) SDL_DestroyTexture(tex);
	if (ren) SDL_DestroyRenderer(ren);
	if (win) SDL_DestroyWindow(win);
	SDL_Quit();
	return 0;

error:
	fprintf(stderr, "no se pudo crear la ventana SDL: %s\n", SDL_GetError());
	if (ren) SDL_DestroyRenderer(ren);
	if (win) SDL_DestroyWindow(win);
	SDL_Quit();
	return 1;
}
#endif

/* Las opciones --red-*. */
typedef struct {
	const char *nombre, *escucha, *busca, *relay;
	int puerto, puerto_busca, sin_busca, juega, epoca, jugadores;
	red_prueba prueba;
} red_linea;

/* 1 si la opcion era de la red; deja `i` en la siguiente. */
static int opcion_de_red(red_linea *red, char **argv, int argc, int *i)
{
	const char *o = argv[*i], *v = *i + 1 < argc ? argv[*i + 1] : NULL;
	char *fin;
	long n;

	if (strncmp(o, "--red-", 6) != 0)
		return 0;
	o += 6;
	if (!strcmp(o, "crea") || !strcmp(o, "quieto") || !strcmp(o, "sigue") || !strcmp(o, "sin-busca")) {
		if (!strcmp(o, "crea"))
			red->juega = red->prueba.crea = 1;
		else if (!strcmp(o, "quieto"))
			red->prueba.quieto = 1;
		else if (!strcmp(o, "sigue"))
			red->prueba.sigue = 1;
		else
			red->sin_busca = 1;
		(*i)++;
		return 1;
	}
	if (!v)
		return 0;
	*i += 2;
	if (!strcmp(o, "entra")) {
		red->prueba.entra = v;
		red->juega = 1;
	} else if (!strcmp(o, "nombre")) {
		red->nombre = v;
	} else if (!strcmp(o, "escucha")) {
		red->escucha = v;
	} else if (!strcmp(o, "relay")) {
		red->relay = v;
	} else if (!strcmp(o, "busca-en")) {
		red->busca = v;
	} else if (!strcmp(o, "captura")) {
		red->prueba.captura = v;
	} else if (!strcmp(o, "captura-sala")) {
		red->prueba.captura_sala = v;
	} else {
		n = strtol(v, &fin, 10);
		if (*fin || fin == v || n < 0 || n > 65535)
			ee_fatal("--red-%s: numero no valido: %s", o, v);
		if (!strcmp(o, "puerto"))
			red->puerto = (int)n;
		else if (!strcmp(o, "puerto-busca"))
			red->puerto_busca = (int)n;
		else if (!strcmp(o, "personas"))
			red->prueba.personas = (int)n;
		else if (!strcmp(o, "jugadores"))
			red->jugadores = (int)n;
		else if (!strcmp(o, "epoca"))
			red->epoca = (int)n;
		else if (!strcmp(o, "minutos"))
			red->prueba.minutos = (float)n;
		else if (!strcmp(o, "azar"))
			red->prueba.azar = (uint32_t)n;
		else
			usage();
	}
	return 1;
}

static void pon_red(play_menu *mn, const red_linea *red)
{
	if (red->nombre)
		menu_a_latin1(red->nombre, mn->red.nombre, sizeof mn->red.nombre);
	if (red->escucha)
		snprintf(mn->red.escucha_ip, sizeof mn->red.escucha_ip, "%s", red->escucha);
	if (red->busca)
		snprintf(mn->red.busca_ip, sizeof mn->red.busca_ip, "%s", red->busca);
	if (red->puerto)
		mn->red.puerto = red->puerto;
	if (red->puerto_busca)
		mn->red.puerto_busca = red->puerto_busca;
	mn->red.sin_busca = red->sin_busca;
	if (red->relay) {
		char error[160];

		if (ee_red_relay_vale(red->relay, error, sizeof error) != 0)
			ee_fatal("%s", error);
		snprintf(mn->red.relay, sizeof mn->red.relay, "%s", red->relay);
		mn->red.solo_internet = red->prueba.crea;
	}
	if (red->juega) {
		mn->red.ms_paso = 0; /* tan deprisa como se pueda */
		if (red->epoca) {
			mn->eleccion.epoca = (unsigned)red->epoca - 1u;
			mn->eleccion.epocas_mapa = 0;
		}
		if (red->jugadores >= 2 && red->jugadores <= EE_MAPGEN_JUGADORES)
			mn->eleccion.jugadores = red->jugadores;
	}
}

#ifdef EE_HAVE_SDL
/* La direccion del relay es la primera linea de relay.txt, junto a los otros ajustes. */
static void lee_relay(play_menu *mn)
{
	FILE *f = ajustes_abre("relay.txt", "r");
	char linea[sizeof mn->red.relay], error[160];

	while (f && fgets(linea, sizeof linea, f)) {
		linea[strcspn(linea, " \t\r\n")] = '\0';
		if (!linea[0] || linea[0] == '#')
			continue;
		if (ee_red_relay_vale(linea, error, sizeof error) == 0)
			snprintf(mn->red.relay, sizeof mn->red.relay, "%s", linea);
		else
			fprintf(stderr, "relay.txt: %s\n", error);
		break;
	}
	if (f)
		fclose(f);
}
#endif

/* Arranque con --menu: ventana, captura de una pantalla o comprobacion. */
static int arranca_menu(play_game *g, const char *ruta, const char *pantalla,
		const char *partidas, const char *mapa, int check, const red_linea *red)
{
	play_menu menu;
	char error[512];
	int rc = 0;

#ifdef EE_HAVE_SDL
	if (!check && !g->capture)
		lee_pantalla(g);
#endif
	if (menu_abre(&menu, g, ruta, error, sizeof error) != 0)
		ee_fatal("%s", error);
	musica_busca(ruta);
	printf("menu: %d mapas en %s\n", menu.n_mapas, ruta);
	if (mapa && menu_busca_mapa(&menu, mapa) != 0)
		ee_fatal("ningun escenario se llama '%s'", mapa);
#ifdef EE_HAVE_SDL
	if (!check && !g->capture && !red->juega)
		lee_relay(&menu);
#endif
	pon_red(&menu, red);
	if (red->juega) {
		if (!mapa && menu_hay_generador())
			menu.eleccion.aleatorio = 1;
		rc = red_juega(&menu, &red->prueba);
		menu_cierra(&menu);
		escena_libera();
		niebla_libera();
		hud_libera();
		hud_olvida_minimapa();
		return rc;
	}
	if (partidas || (!check && !g->capture))
		partidas_abre(&menu, partidas);
	if (check) {
		if (partidas ? comprueba_partidas(&menu) != 0 || comprueba_civs(&menu) != 0 ||
			comprueba_misiones(&menu) != 0 : comprueba_lista_menu(&menu) != 0)
			ee_fatal("fallo la autocomprobacion del menu");
	} else {
		if (pantalla && menu_salta_a(&menu, pantalla, g->capture_steps) != 0)
			ee_fatal("pantalla no valida: %s (inicio, partida, opciones, juego, pausa, victoria "
				"o derrota)", pantalla);
		if (g->capture) {
			if (menu_captura(&menu, g->capture) != 0)
				ee_fatal("no se pudo escribir la captura '%s'", g->capture);
			printf("captura del menu: %s\n", g->capture);
		} else {
#ifdef EE_HAVE_SDL
			printf("flechas y raton eligen; Intro acepta; Esc vuelve. En la partida, Esc o P abren "
				"la pausa y R reinicia\n");
			/* cada vez que se abre, otro mapa aleatorio */
			menu.eleccion.semilla = (uint32_t)time(NULL) % 1000000u;
			rc = ventana_escaramuza(g, &menu);
			partidas_automatica(&menu); /* si se cierra a medias */
#else
			fprintf(stderr, "compilado sin SDL2; usa --check o --captura para validar el menu\n");
			rc = 1;
#endif
		}
	}
	menu_cierra(&menu);
	escena_libera();
	niebla_libera();
	hud_libera();
	hud_olvida_minimapa();
	return rc;
}

int main(int argc, char **argv)
{
	play_game game;
	ee_scn escenario;
	const char *a = NULL, *b = NULL, *ruta_menu = NULL, *pantalla = NULL;
	const char *partidas = NULL, *mapa = NULL;
	char error[512];
	int check = 0, i = 1, rc = 0, epoch_set = 0;
	red_linea red;
	ee_campana campana;

	memset(&campana, 0, sizeof campana);
	memset(&red, 0, sizeof red);
	red.prueba.personas = 2;
	red.prueba.minutos = 3.0f;
	red.prueba.azar = 1;

	memset(&game, 0, sizeof game);
	game.rate_scale = EE_PLAY_RATE_SCALE;
	game.use_models = 1;
	game.escala_unidad = EE_PLAY_ESCALA_UNIDAD;
	game.seleccion_captura = -1;
	game.width = ANCHO_VENTANA;
	game.height = ALTO_VENTANA;
	game.con_sombras = game.con_suavizado = 1;
	game.dificultad = 1;
	if (argc == 3 && !strcmp(argv[1], "--economy-check")) {
		ee_economy_db economy;
		memset(&economy, 0, sizeof economy);
		if (carga_economia(argv[2], &economy, error, sizeof error) != 0)
			ee_fatal("%s", error);
		if (comprueba_economia(&economy) != 0 ||
			comprueba_recoleccion(&economy, EE_PLAY_RATE_SCALE) != 0)
			ee_fatal("fallo la autocomprobacion de tasas y desbloqueos");
		imprime_reglas_economia(&economy);
		printf("autocomprobacion de ciudadano, granja, pesca, ingeniero y recoleccion: ok\n");
		ee_economy_free(&economy);
		return 0;
	}
	if (i < argc && !strcmp(argv[i], "--check")) {
		check = 1;
		i++;
	}
	if (i >= argc)
		usage();
	if (!strcmp(argv[i], "--menu") && i + 1 < argc) {
		ruta_menu = argv[i + 1];
		i += 2;
	} else {
		a = argv[i++];
		if (i < argc && argv[i][0] != '-')
			b = argv[i++];
	}
	while (i < argc) {
		if (!strcmp(argv[i], "--assets") && i + 1 < argc) {
			game.assets_path = argv[i + 1];
			i += 2;
		} else if (!strcmp(argv[i], "--also") && i + 1 < argc) {
			game.also_path = argv[i + 1];
			i += 2;
		} else if (!strcmp(argv[i], "--terrain-textures")) {
			game.use_terrain_textures = 1;
			i++;
		} else if (!strcmp(argv[i], "--terreno-plano")) {
			game.suelo.plano = 1;
			i++;
		} else if (!strcmp(argv[i], "--sin-modelos")) {
			game.use_models = 0;
			i++;
		} else if (!strcmp(argv[i], "--distancia") && i + 1 < argc) {
			char *end;
			float d = strtof(argv[i + 1], &end);
			if (*end || !isfinite(d) || d < 1.0f || d > 100000.0f)
				ee_fatal("distancia no valida: %s", argv[i + 1]);
			game.distancia_pedida = d;
			game.distancia_fija = 1;
			i += 2;
		} else if (!strcmp(argv[i], "--centro") && i + 1 < argc) {
			char *end, *end2;
			float x = strtof(argv[i + 1], &end);
			float y = *end == ',' ? strtof(end + 1, &end2) : 0.0f;

			if (*end != ',' || *end2 || !isfinite(x) || !isfinite(y))
				ee_fatal("centro no valido: %s (formato X,Y)", argv[i + 1]);
			game.centro_pedido_x = x;
			game.centro_pedido_y = y;
			game.centro_fijo = 1;
			i += 2;
		} else if (!strcmp(argv[i], "--escaramuza")) {
			game.escaramuza = 1;
			i++;
		} else if (!strcmp(argv[i], "--mision") && i + 1 < argc) {
			char *end;
			long n = strtol(argv[i + 1], &end, 10);

			if (*end || n < 1 || n > 1000)
				ee_fatal("mision no valida: %s (desde 1)", argv[i + 1]);
			game.escaramuza = 1;
			game.mision = (int)n;
			i += 2;
		} else if (!strcmp(argv[i], "--dificultad") && i + 1 < argc) {
			static const char *const modos[3] = { "facil", "media", "dificil" };

			for (game.dificultad = 0; game.dificultad < 3 &&
				strcmp(argv[i + 1], modos[game.dificultad]) != 0; game.dificultad++)
				;
			if (game.dificultad == 3)
				ee_fatal("dificultad no valida: %s (facil, media o dificil)", argv[i + 1]);
			i += 2;
		} else if (!strcmp(argv[i], "--escala-unidad") && i + 1 < argc) {
			char *end;
			float k = strtof(argv[i + 1], &end);

			if (*end || !isfinite(k) || k <= 0.0f || k > 10.0f)
				ee_fatal("escala de unidad no valida: %s", argv[i + 1]);
			game.escala_unidad = k;
			i += 2;
		} else if (!strcmp(argv[i], "--captura") && i + 1 < argc) {
			game.capture = argv[i + 1];
			i += 2;
		} else if (!strcmp(argv[i], "--banco") && i + 1 < argc) {
			char *end;
			long n = strtol(argv[i + 1], &end, 10);
			if (*end || n < 1 || n > 10000L)
				ee_fatal("numero de fotogramas no valido: %s (1..10000)", argv[i + 1]);
			game.banco = (int)n;
			i += 2;
		} else if (!strcmp(argv[i], "--banco-unidades") && i + 1 < argc) {
			char *end;
			long n = strtol(argv[i + 1], &end, 10);
			if (*end || n < 1 || n > EE_SK_UNIT_LIMIT_MAX)
				ee_fatal("numero de unidades no valido: %s (1..%d)", argv[i + 1], EE_SK_UNIT_LIMIT_MAX);
			game.banco_unidades = (int)n;
			i += 2;
		} else if (!strcmp(argv[i], "--pasos") && i + 1 < argc) {
			char *end;
			long pasos = strtol(argv[i + 1], &end, 10);
			if (*end || pasos < 0 || pasos > 100000000L)
				ee_fatal("numero de pasos no valido: %s", argv[i + 1]);
			game.capture_steps = (unsigned long)pasos;
			i += 2;
		} else if (!strcmp(argv[i], "--estallido") && i + 1 < argc) {
			char *end;
			long n = strtol(argv[i + 1], &end, 10);
			if (*end || n < 1 || n > 10000L)
				ee_fatal("estallido no valido: %s (1..10000 decimas)", argv[i + 1]);
			game.estallido_captura = (int)n;
			i += 2;
		} else if (!strcmp(argv[i], "--seleccion") && i + 1 < argc) {
			char *end;
			long n = strtol(argv[i + 1], &end, 10);
			if (*end || n < 0 || n > 100000L)
				ee_fatal("seleccion no valida: %s", argv[i + 1]);
			game.seleccion_captura = (int)n;
			i += 2;
		} else if (!strcmp(argv[i], "--ventana") && i + 1 < argc) {
			static const char *const modos[PANTALLAS] = { "normal", "sin-bordes", "completa" };
			int k;

			for (k = 0; k < PANTALLAS && strcmp(argv[i + 1], modos[k]) != 0; k++)
				;
			if (k == PANTALLAS)
				ee_fatal("ventana no valida: %s", argv[i + 1]);
			pantalla_pide(k);
			g_pantalla_dada = 1;
			i += 2;
		} else if (!strcmp(argv[i], "--fichas") && i + 1 < argc) {
			static const char *const modos[FICHAS_MODOS] = { "alt", "siempre", "nunca" };
			int k;

			for (k = 0; k < FICHAS_MODOS && strcmp(argv[i + 1], modos[k]) != 0; k++)
				;
			if (k == FICHAS_MODOS)
				ee_fatal("fichas no validas: %s (alt, siempre o nunca)", argv[i + 1]);
			fichas_pide(k);
			g_fichas_dadas = 1;
			i += 2;
		} else if (!strcmp(argv[i], "--bordes") && i + 1 < argc) {
			static const char *const modos[BORDES_MODOS] = { "no", "lento", "normal", "rapido" };
			int k;

			for (k = 0; k < BORDES_MODOS && strcmp(argv[i + 1], modos[k]) != 0; k++)
				;
			if (k == BORDES_MODOS)
				ee_fatal("bordes no validos: %s (no, lento, normal o rapido)", argv[i + 1]);
			bordes_pide(k);
			g_bordes_dados = 1;
			i += 2;
		} else if (!strcmp(argv[i], "--tamano") && i + 1 < argc) {
			char *end, *end2 = NULL;
			long tw = strtol(argv[i + 1], &end, 10);
			long th = *end == 'x' ? strtol(end + 1, &end2, 10) : 0;

			if (*end != 'x' || *end2 || tw < 320 || th < 240 || tw > 7680 || th > 4320)
				ee_fatal("tamano no valido: %s (formato ANCHOxALTO)", argv[i + 1]);
			game.width = (int)tw;
			game.height = (int)th;
			i += 2;
		} else if ((!strcmp(argv[i], "--raton") || !strcmp(argv[i], "--arrastra")) &&
			i + 1 < argc) {
			char *end, *end2 = NULL;
			long rx = strtol(argv[i + 1], &end, 10);
			long ry = *end == ',' ? strtol(end + 1, &end2, 10) : 0;

			if (*end != ',' || *end2 || rx < 0 || ry < 0 || rx > 7680 || ry > 4320)
				ee_fatal("posicion del raton no valida: %s (formato X,Y)", argv[i + 1]);
			if (argv[i][2] == 'a') {
				game.arrastra_captura = 1;
				game.arrastra_x = (int)rx;
				game.arrastra_y = (int)ry;
			} else {
				game.raton_x = (int)rx;
				game.raton_y = (int)ry;
				game.raton_dentro = 1;
			}
			i += 2;
		} else if (!strcmp(argv[i], "--con") && i + 1 < argc) {
			game.con_captura = argv[i + 1];
			i += 2;
		} else if (!strcmp(argv[i], "--teclas") && i + 1 < argc) {
			game.teclas_captura = argv[i + 1];
			i += 2;
		} else if (!strcmp(argv[i], "--epoch") && i + 1 < argc && !strcmp(argv[i + 1], "mapa")) {
			game.epoca_partida = EE_ESCENARIO_EPOCA;
			i += 2;
		} else if (!strcmp(argv[i], "--epoch") && i + 1 < argc) {
			char *end;
			long epoch = strtol(argv[i + 1], &end, 10);
			if (*end || epoch < 1 || epoch >= EE_ECONOMY_EPOCHS)
				ee_fatal("epoca no valida: %s (1..15)", argv[i + 1]);
			game.epoch = (unsigned)(epoch - 1);
			game.initial_epoch = game.epoch;
			game.epoca_partida = game.epoch;
			epoch_set = 1;
			i += 2;
		} else if (!strcmp(argv[i], "--epoca-final") && i + 1 < argc) {
			char *end;
			long epoca = strtol(argv[i + 1], &end, 10);

			if (*end || epoca < 1 || epoca >= EE_ECONOMY_EPOCHS)
				ee_fatal("epoca final no valida: %s (1..15)", argv[i + 1]);
			game.epoca_final = (unsigned)epoca;
			i += 2;
		} else if (!strcmp(argv[i], "--maravillas-minutos") && i + 1 < argc) {
			char *end;
			long minutos = strtol(argv[i + 1], &end, 10);

			if (*end || minutos < 1 || minutos > EE_SK_MARAVILLAS_MINUTOS_MAX)
				ee_fatal("minutos no validos: %s (1..%d)", argv[i + 1], EE_SK_MARAVILLAS_MINUTOS_MAX);
			game.maravillas_minutos = (int)minutos;
			i += 2;
		} else if (!strcmp(argv[i], "--maravillas") && i + 1 < argc) {
			const char *n = argv[i + 1];

			if (n[0] < '1' || n[0] > '0' + EE_SK_MARAVILLAS_META || n[1])
				ee_fatal("maravillas no validas: %s (1..%d)", n, EE_SK_MARAVILLAS_META);
			game.maravillas = n[0] - '0';
			i += 2;
		} else if (!strcmp(argv[i], "--jugadores") && i + 1 < argc) {
			/* los de los mapas aleatorios; en un escenario juegan los que trae */
			const char *n = argv[i + 1];

			if (n[0] < '2' || n[0] > '0' + EE_MAPGEN_JUGADORES || n[1])
				ee_fatal("jugadores no validos: %s (2..%d)", n, EE_MAPGEN_JUGADORES);
			game.jugadores = n[0] - '0';
			i += 2;
		} else if ((!strcmp(argv[i], "--bandos") || !strcmp(argv[i], "--tipos")) && i + 1 < argc) {
			int bandos = !strcmp(argv[i], "--bandos"), k;

			for (k = 0; argv[i + 1][k]; k++) {
				int v = argv[i + 1][k] - '0';

				if (k == EE_SK_TEAMS || v < 0 || v > (bandos ? 4 : EE_CARACTER_AZAR))
					ee_fatal("%s no vale: %s", argv[i], argv[i + 1]);
				(bandos ? game.bando : game.tipo)[k] = v;
			}
			game.bandos_a_mano |= bandos;
			i += 2;
		} else if (!strcmp(argv[i], "--alianzas-libres")) {
			game.alianzas_libres = 1;
			i++;
		} else if (!strcmp(argv[i], "--armas-portaaviones")) {
			game.reglas_extra |= EE_SK_REGLA_ARMAS;
			i++;
		} else if (!strcmp(argv[i], "--civs") && i + 1 < argc) {
			const char *s = argv[i + 1];
			int k;

			/* nombres separados por comas: el tuyo y el de cada rival; "" ninguna, "?" al azar */
			for (k = 0; k < EE_SK_TEAMS; k++) {
				size_t largo = strcspn(s, ",");

				if (largo > EE_CIV_NOMBRE_MAX)
					ee_fatal("civilizacion no valida: %s", s);
				memcpy(game.civ[k], s, largo);
				game.civ[k][largo] = '\0';
				if (!s[largo])
					break;
				s += largo + 1;
			}
			i += 2;
		} else if (!strcmp(argv[i], "--giro") && i + 1 < argc) {
			game.giro = (uint32_t)strtoul(argv[i + 1], NULL, 10);
			i += 2;
		} else if (!strcmp(argv[i], "--rate-scale") && i + 1 < argc) {
			char *end;
			float scale = strtof(argv[i + 1], &end);
			if (*end || !isfinite(scale) || scale <= 0.0f || scale > 1000000000.0f)
				ee_fatal("escala de tasa no valida: %s", argv[i + 1]);
			game.rate_scale = scale;
			i += 2;
		} else if (!strcmp(argv[i], "--sin-sombras") || !strcmp(argv[i], "--sin-suavizado")) {
			if (!strcmp(argv[i], "--sin-sombras"))
				game.con_sombras = 0;
			else
				game.con_suavizado = 0;
			escena_opciones(game.con_sombras, game.con_suavizado);
			i++;
		} else if (!strcmp(argv[i], "--gpu") || !strcmp(argv[i], "--software")) {
			dibujo_pide(!strcmp(argv[i], "--gpu") ? DIBUJO_GPU : DIBUJO_SOFTWARE);
			g_dibujo_dado = 1;
			i++;
		} else if (!strcmp(argv[i], "--sin-sonido")) {
			sonido_desactiva();
			i++;
		} else if (!strcmp(argv[i], "--musica") && i + 1 < argc) {
			musica_carpeta(argv[i + 1]);
			i += 2;
		} else if (!strcmp(argv[i], "--sonido-wav") && i + 1 < argc) {
			if (sonido_a_fichero(argv[i + 1]) != 0)
				ee_fatal("no se pudo crear '%s'", argv[i + 1]);
			i += 2;
		} else if (!strcmp(argv[i], "--limite-unidades") && i + 1 < argc) {
			char *end;
			long limite = strtol(argv[i + 1], &end, 10);
			if (*end || limite < 20 || limite > EE_SK_UNIT_LIMIT_MAX)
				ee_fatal("limite de unidades no valido: %s (20..%d)", argv[i + 1],
					EE_SK_UNIT_LIMIT_MAX);
			game.limite_unidades = (int)limite;
			i += 2;
		} else if (!strcmp(argv[i], "--mejoras") && i + 1 < argc) {
			if (!strcmp(argv[i + 1], "clasicas"))
				game.mejoras_modo = EE_MEJORAS_CLASICAS;
			else if (strcmp(argv[i + 1], "equilibradas"))
				ee_fatal("mejoras no validas: %s (equilibradas o clasicas)", argv[i + 1]);
			i += 2;
		} else if (!strcmp(argv[i], "--exploracion") && i + 1 < argc) {
			if (!strcmp(argv[i + 1], "por-explorar"))
				niebla_elige(EE_SK_MAPA_POR_EXPLORAR);
			else if (!strcmp(argv[i + 1], "explorado"))
				niebla_elige(EE_SK_MAPA_EXPLORADO);
			else if (!strcmp(argv[i + 1], "visible"))
				niebla_elige(EE_SK_MAPA_VISIBLE);
			else
				ee_fatal("exploracion no valida: %s (por-explorar, explorado o visible)",
					argv[i + 1]);
			i += 2;
		} else if (ruta_menu && !strcmp(argv[i], "--pantalla") && i + 1 < argc) {
			pantalla = argv[i + 1];
			i += 2;
		} else if (ruta_menu && !strcmp(argv[i], "--mapa") && i + 1 < argc) {
			mapa = argv[i + 1];
			i += 2;
		} else if (ruta_menu && opcion_de_red(&red, argv, argc, &i)) {
			continue;
		} else if (ruta_menu && !strcmp(argv[i], "--partidas") && i + 1 < argc) {
			partidas = argv[i + 1];
			i += 2;
		} else if (!strcmp(argv[i], "--frames") && i + 1 < argc) {
			game.frame_limit = atoi(argv[i + 1]);
			i += 2;
		} else if (!strcmp(argv[i], "--shot") && i + 1 < argc) {
			game.shot = argv[i + 1];
			i += 2;
		} else {
			usage();
		}
	}
	if (ruta_menu) {
		if (game.assets_path || game.escaramuza || epoch_set || game.limite_unidades ||
			game.rate_scale != EE_PLAY_RATE_SCALE || niebla_elegida() != EE_SK_MAPA_SIN_REGLAS ||
			game.mejoras_modo)
			ee_fatal("con --menu, los datos los busca el programa y la partida se elige en el "
				"menu: sobran --assets, --escaramuza, --epoch, --limite-unidades, --rate-scale, "
				"--exploracion y --mejoras");
		return arranca_menu(&game, ruta_menu, pantalla, partidas, mapa, check, &red);
	}
	if (game.also_path && game.suelo.plano && !game.use_models)
		ee_fatal("--also requiere el terreno con texturas o modelos del mapa");
	if (game.mision) { /* `a` es una campana, y se juega esa mision de su lista */
		if (b || ee_campana_abre(a, &campana) != 0 || game.mision > campana.n_misiones)
			ee_fatal("--mision: '%s' no es una campana con %d misiones", a, game.mision);
		b = campana.misiones[game.mision - 1].ruta;
		game.mision_archivo = a;
	}
	if (lee_escenario(a, b, &escenario, error, sizeof error) != 0)
		ee_fatal("%s", error);
	if (epoch_set && !game.assets_path)
		ee_fatal("--epoch requiere --assets para consultar los desbloqueos reales");
	if (!game.assets_path && (game.use_terrain_textures || game.also_path))
		ee_fatal("--terrain-textures y --also requieren --assets");
	if (carga_partida(&game, &escenario, b ? b : a, error, sizeof error) != 0)
		ee_fatal("%s", error);
	if (check)
		camara_general(&game);
	if ((game.banco || game.banco_unidades) && !game.capture)
		ee_fatal("--banco y --banco-unidades requieren --captura");
	if (game.capture) {
		if (!game.escaramuza)
			ee_fatal("--captura requiere --escaramuza");
		/* sin pedirla no se usa: las capturas tienen que ser iguales en cualquier equipo */
		if (dibujo_pedido() == DIBUJO_GPU) {
			if (gpu_abre_oculta(game.width, game.height) != 0)
				ee_fatal("no se puede dibujar con la GPU: %s", gpu_nombre());
			printf("GPU: %s\n", gpu_nombre());
		}
		if (captura_escaramuza(&game, game.capture, game.capture_steps) != 0)
			ee_fatal("no se pudo escribir la captura '%s'", game.capture);
		printf("captura de la escaramuza tras %lu pasos: %s (%d x %d)\n",
			game.capture_steps, game.capture, game.width, game.height);
	} else if (check && game.escaramuza) {
		if (simula_partida(&game, 3000) != 0)
			ee_fatal("la IA rival no produjo unidades en la partida simulada");
		printf("escaramuza: %lu entidades, %lu fuentes, epoca %u, resultado %d, "
			"comida %.2f madera %.2f piedra %.2f oro %.2f hierro %.2f\n",
			(unsigned long)game.skirmish.n_entities,
			(unsigned long)game.skirmish.n_sources,
			game.skirmish.epoch[mi_equipo] + 1, game.skirmish.result,
			game.skirmish.stock[mi_equipo][EE_RESOURCE_FOOD],
			game.skirmish.stock[mi_equipo][EE_RESOURCE_WOOD],
			game.skirmish.stock[mi_equipo][EE_RESOURCE_STONE],
			game.skirmish.stock[mi_equipo][EE_RESOURCE_GOLD],
			game.skirmish.stock[mi_equipo][EE_RESOURCE_IRON]);
		/* lo que sigue da por visto todo el mapa; la niebla tiene sus pruebas aparte */
		niebla_elige(EE_SK_MAPA_SIN_REGLAS);
		if (comprueba_escaramuza(&game) != 0)
			ee_fatal("fallo la autocomprobacion de la escaramuza");
		if (comprueba_raton_escaramuza(&game) != 0)
			ee_fatal("fallo la autocomprobacion de seleccion y ordenes con raton");
		if (comprueba_interfaz(&game) != 0)
			ee_fatal("fallo la autocomprobacion de la interfaz (rejilla, minimapa o ficha)");
		if (comprueba_controles(&game) != 0)
			ee_fatal("fallo la autocomprobacion de los controles de la escaramuza");
		if (comprueba_dibujo_escaramuza(&game) != 0)
			ee_fatal("fallo la autocomprobacion del dibujo y el HUD de la escaramuza");
		if (comprueba_objetos_escenario(&game) != 0)
			ee_fatal("fallo la autocomprobacion de las unidades y edificios del escenario");
		if (comprueba_aspecto_epocas(&game) != 0)
			ee_fatal("fallo la autocomprobacion del aspecto de los edificios por epoca");
		if (comprueba_modelos_mundo(&game) != 0)
			ee_fatal("hay modelos del mapa en el archivo que no se pudieron cargar");
		if (comprueba_menu(&game, a, b) != 0)
			ee_fatal("fallo la autocomprobacion del menu");
		printf("  raton y HUD: seleccion, recolectar, atacar, mover y fotograma sin ventana ok\n");
		if (game.use_models)
			printf("  modelos del mapa: %u graficos cargados, %u sin modelo; "
				"%lu instancias en el escenario\n", game.n_models_ready,
				game.n_models_missing, (unsigned long)game.n_objects);
	} else if (check) {
		if (comprueba_simulacion(&game) != 0)
			ee_fatal("fallo la autocomprobacion de movimiento o combate");
		if (game.use_models && modelo_de(&game, EE_SK_CITIZEN_ID) &&
			comprueba_modelo_ciudadano(&game) != 0)
			ee_fatal("fallo la autocomprobacion del modelo original de ciudadano");
		if (comprueba_modelos_mundo(&game) != 0)
			ee_fatal("hay modelos del mapa en el archivo que no se pudieron cargar");
		if (game.has_economy && (comprueba_economia(&game.economy) != 0 ||
			comprueba_recoleccion(&game.economy, game.rate_scale) != 0))
			ee_fatal("fallo la autocomprobacion de economia/recoleccion");
		printf("%s: mapa %u x %u; %u triangulos; seleccion, formacion, movimiento y combate ok; "
			"%d aliados y %d rivales (provisionales)%s\n",
			b ? b : a, game.terrain.width, game.terrain.height,
			game.ground.lod_tris[0], EE_PLAY_TEAM, EE_PLAY_TEAM,
			game.use_models && modelo_de(&game, EE_SK_CITIZEN_ID) ?
				"; modelo CEM original del ciudadano: ok" : "");
		if (game.has_economy)
			printf("tasas, epocas y recoleccion: ok; fuentes visibles %lu; escala de tasa %.3g\n",
				(unsigned long)game.n_resources, game.rate_scale);
		if (game.suelo.listo)
			printf("texturas de terreno: %u cargadas, con transiciones y agua\n",
				game.suelo.n_texturas);
		if (game.use_models)
			printf("modelos del mapa activos: %u graficos cargados, %u sin modelo; "
				"%lu instancias en el escenario\n", game.n_models_ready,
				game.n_models_missing, (unsigned long)game.n_objects);
	} else {
#ifdef EE_HAVE_SDL
		printf("escenario: %s (%u x %u)\n", game.scenario.name,
			game.terrain.width, game.terrain.height);
		if (game.escaramuza) {
			printf("escaramuza propia: %lu fuentes de recursos; capitales y ciudadanos iniciales;\n"
				"reglas provisionales de coste, vida, ataque y tiempo (IDs y epocas reales)\n",
				(unsigned long)game.skirmish.n_sources);
			printf("clic izquierdo selecciona (Mayus anade); clic derecho mueve, recolecta o ataca;\n"
				"1-0 encola una unidad; Z X C V B G J T N M S K F L O U construye; Tab pasa de pagina;\n"
				"E empieza a avanzar de epoca; I investiga;\n"
				"A selecciona todos; clic o arrastre en el minimapa mueven la camara;\n"
				"flechas desplazan; rueda acerca/aleja; R reinicia la partida; Esc sale\n");
			rc = ventana_escaramuza(&game, NULL);
		} else {
			printf("clic izquierdo selecciona; clic derecho mueve o recolecta; A selecciona todos;\n"
				"flechas desplazan; rueda acerca; RePag/AvPag cambia la epoca de prueba; R reinicia; Esc sale\n");
			if (game.has_economy)
				printf("reglas .dat activas; fuentes de recursos detectadas: %lu\n",
					(unsigned long)game.n_resources);
			else
				printf("sin --assets: recoleccion desactivada; pasa data.ssa para cargar reglas reales\n");
			if (game.suelo.listo)
				printf("texturas de terreno: %u cargadas, con transiciones y agua\n",
					game.suelo.n_texturas);
			rc = ventana(&game);
		}
#else
		fprintf(stderr, "compilado sin SDL2; usa --check o --captura para validar el escenario\n");
		rc = 1;
#endif
	}
	cierra_partida(&game);
	ee_campana_libera(&campana);
	return rc;
}
