/* SPDX-License-Identifier: GPL-3.0-only */
/* Paleta y primitivas del HUD de ee-play que tambien usa el menu. */
#ifndef EE_PLAY_HUD_H
#define EE_PLAY_HUD_H

#include "ee-play.h"

#define HUD_FONDO 0x0f141cu
#define HUD_FONDO_ALFA 214
#define HUD_RELLENO 0x2a3444u   /* casillas y fondos de barra */
#define HUD_RELLENO_ALTO 0x3c4a60u /* con el raton encima */
#define HUD_APAGADO 0x171d28u
#define HUD_BORDE 0xffffffu
#define HUD_TEXTO 0xeef2f7u
#define HUD_SUAVE 0xa3afc0u
#define HUD_TENUE 0x66748au
#define HUD_VERDE 0x5fcf8eu
#define HUD_ROJO 0xf0705fu
#define HUD_PROPIO 0x4a9bf5u
#define HUD_RIVAL 0xe8503fu

/* Rectangulo de esquinas redondas, su borde y el fondo de un panel. */
void hud_redondo(ee_framebuffer *fb, int x, int y, int w, int h, int r, uint32_t color, int alfa);
void hud_contorno(ee_framebuffer *fb, int x, int y, int w, int h, int r, int grosor,
		uint32_t color, int alfa);
void hud_panel(ee_framebuffer *fb, const hud_zona *z, int r);
/* Textos en latin-1. `alto` es el de la mayuscula e `y`, su cima. */
int hud_ancho_texto(const char *texto, int alto, int negrita);
int hud_texto(ee_framebuffer *fb, int x, int y, int alto, int negrita, uint32_t color,
		const char *texto);
/* Texto que no pasa de `max` pixeles: lo que sobra se cambia por dos puntos. */
int hud_texto_corto(ee_framebuffer *fb, int x, int y, int alto, int negrita, uint32_t color,
		const char *texto, int max);
int hud_dentro(const hud_zona *z, int x, int y);
/* Una medida de 800x600 en pixeles de esta ventana, y los tres cuerpos de letra. */
int hud_u(const hud_geo *geo, int v);
int hud_menor(const hud_geo *geo);
int hud_cuerpo(const hud_geo *geo);
int hud_titulo(const hud_geo *geo);
/* El retrato de una unidad, o un icono si no tiene. */
/* 1 si el raton lleva un momento quieto en la barra de recursos: su ficha sale sin Alt. */
int hud_ficha_sin_alt(const play_game *g, int w, int h);
/* Ciudadanos y pesqueros propios que estan en ese recurso (EE_RESOURCE_*). */
void hud_recogen(const play_game *g, int recurso, int *gente, int *barcos);
void hud_retrato(const play_game *g, ee_framebuffer *fb, uint32_t id, int x, int y, int lado, int r);
/* El retrato de un objeto. 1 si lo tiene. */
int hud_miniatura(const play_game *g, ee_framebuffer *fb, uint32_t id, int x, int y,
		int w, int h, int r, int apagado);
void hud_barra(ee_framebuffer *fb, int x, int y, int w, int h, int parte, int total,
		uint32_t color);
/* 1 si el raton esta encima. */
int hud_encima(const play_game *g, const hud_zona *z);
/* Terreno visto desde arriba, con los colores del minimapa. Con `suelo` (o NULL), los
 * de sus texturas. */
void hud_terreno(ee_framebuffer *fb, const hud_zona *z, const ee_scn_terrain *t,
		const ee_suelo *suelo, float min_z, float max_z);

/* El fondo del minimapa se guarda pintado: lo suelta, al empezar otra partida y al salir. */
void hud_olvida_minimapa(void);

#endif /* EE_PLAY_HUD_H */
