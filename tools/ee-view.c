/* SPDX-License-Identifier: GPL-3.0-only */
/* ee-view: visor de modelos .cem con el rasterizador por software.
 *
 *   ee-view ARCHIVO.ssa RUTA.cem --png salida.png
 *   ee-view ARCHIVO.ssa RUTA.cem            (ventana SDL2)
 *   ee-view --file RUTA.cem [ARCHIVO.ssa ...] --png salida.png
 *
 * El rasterizado no usa OpenGL: src/render.c dibuja en un bufer RGBA8888 y
 * SDL2 solo presenta ese bufer. Sin SDL2 el programa se compila igual y
 * funciona unicamente el modo --png.
 */
#include "ee/cem.h"
#include "ee/ee.h"
#include "ee/img.h"
#include "ee/render.h"
#include "ee/ssa.h"
#include "ee/sst.h"
#include "ee/tga.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__has_include) && !defined(EE_NO_SDL)
# if __has_include(<SDL2/SDL.h>)
#  define EE_HAVE_SDL 1
# endif
#endif
#ifdef EE_HAVE_SDL
# include <SDL2/SDL.h>
#endif

#define MAX_SSA 8
#define MAX_NODES 64
#define DEG (3.14159265f / 180.0f)

typedef struct {
	ee_ssa arch[MAX_SSA];
	int n_arch;
} archives;

typedef struct {
	void *data;
	size_t size;
	char path[512]; /* ruta del modelo, para el respaldo de textura */
	ee_cem node[MAX_NODES];
	int n_nodes;   /* nodos con malla */
	int n_chunks;  /* bloques SSMF del fichero */
	/* una textura por nodo y material; los nodos sin bloques de material
	 * legibles usan solo la primera */
	ee_image tex[MAX_NODES][EE_CEM_MAX_MATERIALS];
	int has_tex[MAX_NODES][EE_CEM_MAX_MATERIALS];
	char tex_name[MAX_NODES][EE_CEM_MAX_MATERIALS][160];
	int n_with_tex;
	/* malla cerrada por nodo, con el nivel para el que se calculo */
	int closed[MAX_NODES];
	int closed_lod[MAX_NODES];
	/* peor fraccion de caras traseras visibles, con su nivel */
	float backfrac[MAX_NODES];
	int backfrac_lod[MAX_NODES];
} model;

typedef struct {
	const char *spec; /* ruta del modelo dentro del .ssa */
	const char *file; /* o fichero .cem suelto */
	const char *png;
	const char *tex;
	const char *shot;
	const char *also[MAX_SSA];
	int n_also;
	int no_tex;
	int no_alpha_test;
	int blend;
	int bilinear;
	int cull;
	float cull_umbral; /* fraccion maxima de caras traseras visibles en auto */
	int info;
	int check;
	int lod;
	int node;
	int frames;
	int width;
	int height;
	float yaw;
	float pitch;
	float dist;
	unsigned char tint[4];
} opts;

typedef struct {
	float yaw, pitch, dist; /* dist: factor sobre la distancia que encaja */
	int lod;
	int node;      /* -1 = todos */
	int textures;  /* 1 = con textura */
	int alpha_test;
	int blend;
	int cull;
	float cull_umbral;
	unsigned char tint[4];
} view_state;

static void model_bounds(const model *m, float center[3], float *radius);
static void setup_camera(const view_state *v, const float center[3], float radius,
		ee_camera *cam);
static int draw_model(ee_framebuffer *fb, model *m, const view_state *v,
		const ee_camera *cam);
static int node_closed(model *m, int i, int lod);
static float node_backfrac(model *m, int i, int lod);

static void usage(void)
{
	fprintf(stderr,
		"uso: ee-view ARCHIVO.ssa RUTA.cem [opciones]\n"
		"     ee-view --file RUTA.cem [ARCHIVO.ssa ...] [opciones]\n"
		"opciones:\n"
		"  --png SALIDA.png    dibuja un fotograma y lo escribe como PNG\n"
		"  --size WxH          tamano de la imagen (por defecto 800x600)\n"
		"  --lod N             nivel de detalle (0 = el mas detallado)\n"
		"  --node N            dibuja solo ese nodo (por defecto, todos)\n"
		"  --tex RUTA          textura explicita del .ssa (sst o tga)\n"
		"  --no-tex            dibuja con color plano\n"
		"  --no-alpha-test     no descarta los texeles transparentes\n"
		"  --blend MODO        opaco (por defecto), alfa o aditivo\n"
		"  --filter MODO       punto (por defecto) o bilineal\n"
		"  --cull MODO         descarte de caras: auto (por defecto), no, atras\n"
		"                      o delante. En auto se descartan las caras traseras\n"
		"                      salvo en las mallas donde la sonda pierde mas del\n"
		"                      umbral de cobertura\n"
		"  --cull-umbral F     fraccion maxima de cobertura perdida para\n"
		"                      descartar (por defecto 0.02)\n"
		"  --yaw GRADOS        giro horizontal de la camara (por defecto 40)\n"
		"  --pitch GRADOS      inclinacion de la camara (por defecto 25)\n"
		"  --dist K            distancia = K * la que encaja el modelo (1)\n"
		"  --tint R,G,B        color de jugador (por defecto 60,110,220)\n"
		"  --also ARCHIVO.ssa  archivo extra para buscar texturas (repetible)\n"
		"  --frames N          en modo ventana, sale tras N fotogramas\n"
		"  --shot SALIDA.png   en modo ventana, escribe el ultimo fotograma\n"
		"  --info              imprime los nodos del modelo y sus texturas\n"
		"  --check             dibuja todos los modelos del archivo y comprueba\n"
		"                      que cada uno pinta pixeles (no abre ventana; no\n"
		"                      descarta los texeles transparentes; con descarte\n"
		"                      de caras prueba tambien el lado contrario)\n");
	exit(2);
}

/* ------------------------------------------------------------- opciones */

static int parse_size(const char *s, int *w, int *h)
{
	int a, b;

	if (sscanf(s, "%dx%d", &a, &b) != 2 || a < 8 || b < 8 || a > 4096 || b > 4096)
		return -1;
	*w = a;
	*h = b;
	return 0;
}

static int parse_tint(const char *s, unsigned char out[4])
{
	int r, g, b;

	if (sscanf(s, "%d,%d,%d", &r, &g, &b) != 3)
		return -1;
	if (r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255)
		return -1;
	out[0] = (unsigned char)r;
	out[1] = (unsigned char)g;
	out[2] = (unsigned char)b;
	out[3] = 255;
	return 0;
}

static void parse_args(int argc, char **argv, opts *o, const char **pos, int *n_pos)
{
	int i;

	memset(o, 0, sizeof *o);
	o->lod = 0;
	o->node = -1;
	o->width = 800;
	o->height = 600;
	o->yaw = 40.0f;
	o->pitch = 25.0f;
	o->dist = 1.0f;
	o->cull = -1; /* auto */
	o->cull_umbral = 0.02f;
	o->tint[0] = 60;
	o->tint[1] = 110;
	o->tint[2] = 220;
	o->tint[3] = 255;

	for (i = 1; i < argc; i++) {
		const char *a = argv[i];

		if (!strcmp(a, "--png") && i + 1 < argc) {
			o->png = argv[++i];
		} else if (!strcmp(a, "--size") && i + 1 < argc) {
			if (parse_size(argv[++i], &o->width, &o->height) != 0)
				ee_fatal("tamano no valido: %s", argv[i]);
		} else if (!strcmp(a, "--lod") && i + 1 < argc) {
			o->lod = atoi(argv[++i]);
		} else if (!strcmp(a, "--node") && i + 1 < argc) {
			o->node = atoi(argv[++i]);
		} else if (!strcmp(a, "--tex") && i + 1 < argc) {
			o->tex = argv[++i];
		} else if (!strcmp(a, "--no-tex")) {
			o->no_tex = 1;
		} else if (!strcmp(a, "--no-alpha-test")) {
			o->no_alpha_test = 1;
		} else if (!strcmp(a, "--blend") && i + 1 < argc) {
			const char *b = argv[++i];

			if (!strcmp(b, "opaco"))
				o->blend = EE_BLEND_OPAQUE;
			else if (!strcmp(b, "alfa"))
				o->blend = EE_BLEND_ALPHA;
			else if (!strcmp(b, "aditivo"))
				o->blend = EE_BLEND_ADD;
			else
				ee_fatal("mezcla no valida: %s (opaco, alfa o aditivo)", b);
		} else if (!strcmp(a, "--filter") && i + 1 < argc) {
			const char *f = argv[++i];

			if (!strcmp(f, "punto"))
				o->bilinear = 0;
			else if (!strcmp(f, "bilineal"))
				o->bilinear = 1;
			else
				ee_fatal("filtro no valido: %s (punto o bilineal)", f);
		} else if (!strcmp(a, "--cull") && i + 1 < argc) {
			const char *c = argv[++i];

			if (!strcmp(c, "auto"))
				o->cull = -1;
			else if (!strcmp(c, "no"))
				o->cull = EE_CULL_NONE;
			else if (!strcmp(c, "atras"))
				o->cull = EE_CULL_BACK;
			else if (!strcmp(c, "delante"))
				o->cull = EE_CULL_FRONT;
			else
				ee_fatal("descarte no valido: %s (auto, no, atras o delante)", c);
		} else if (!strcmp(a, "--cull-umbral") && i + 1 < argc) {
			o->cull_umbral = (float)atof(argv[++i]);
			if (o->cull_umbral < 0.0f || o->cull_umbral > 1.0f)
				ee_fatal("umbral no valido: %s (entre 0 y 1)", argv[i]);
		} else if (!strcmp(a, "--yaw") && i + 1 < argc) {
			o->yaw = (float)atof(argv[++i]);
		} else if (!strcmp(a, "--pitch") && i + 1 < argc) {
			o->pitch = (float)atof(argv[++i]);
		} else if (!strcmp(a, "--dist") && i + 1 < argc) {
			o->dist = (float)atof(argv[++i]);
		} else if (!strcmp(a, "--tint") && i + 1 < argc) {
			if (parse_tint(argv[++i], o->tint) != 0)
				ee_fatal("tinte no valido: %s", argv[i]);
		} else if (!strcmp(a, "--also") && i + 1 < argc) {
			if (o->n_also >= MAX_SSA)
				ee_fatal("demasiados archivos extra");
			o->also[o->n_also++] = argv[++i];
		} else if (!strcmp(a, "--frames") && i + 1 < argc) {
			o->frames = atoi(argv[++i]);
		} else if (!strcmp(a, "--shot") && i + 1 < argc) {
			o->shot = argv[++i];
		} else if (!strcmp(a, "--file") && i + 1 < argc) {
			o->file = argv[++i];
		} else if (!strcmp(a, "--info")) {
			o->info = 1;
		} else if (!strcmp(a, "--check")) {
			o->check = 1;
		} else if (!strcmp(a, "--help") || !strcmp(a, "-h")) {
			usage();
		} else if (a[0] == '-' && a[1]) {
			ee_fatal("opcion desconocida: %s", a);
		} else {
			if (*n_pos >= MAX_SSA + 1)
				ee_fatal("demasiados argumentos");
			pos[(*n_pos)++] = a;
		}
	}
}

/* ------------------------------------------------------------- archivos */

static void open_archive(archives *ar, const char *path)
{
	if (ar->n_arch >= MAX_SSA)
		ee_fatal("demasiados archivos .ssa");
	if (ee_ssa_open(&ar->arch[ar->n_arch], path) != 0)
		ee_fatal("no se pudo abrir '%s'", path);
	ar->n_arch++;
}

static void close_archives(archives *ar)
{
	int i;

	for (i = 0; i < ar->n_arch; i++)
		ee_ssa_close(&ar->arch[i]);
	ar->n_arch = 0;
}

/* Decodifica la entrada `idx` de `a` como textura. `frame` es el fotograma
 * del .sst (0 si no tiene). */
static int load_texture_entry(ee_ssa *a, int idx, int frame, ee_image *img)
{
	void *data = NULL;
	size_t size = 0;
	const char *path = a->entries[idx].path;
	const char *ext = ee_ssa_ext(path);
	int rc = -1;

	if (ee_ssa_read(a, (uint32_t)idx, &data, &size) != 0)
		return -1;
	ee_image_init(img);
	if (!strcmp(ext, ".sst")) {
		ee_sst_info info;

		if (ee_sst_parse(data, size, &info) >= 0 && info.n_frames > 0) {
			if (frame < 0 || frame >= info.n_frames)
				frame = 0;
			rc = ee_sst_decode(data, size, &info, frame, img);
		}
	} else if (!strcmp(ext, ".tga")) {
		rc = ee_tga_decode(data, size, img);
	}
	free(data);
	if (rc != 0)
		ee_image_free(img);
	else
		ee_image_build_mips(img);
	return rc;
}

/* Textura de un nodo: se prueba en cada archivo, en orden. */
static int find_texture(archives *ar, const ee_cem *m, const char *model_path, int *arch_out)
{
	int i;

	for (i = 0; i < ar->n_arch; i++) {
		int idx = ee_cem_find_texture(&ar->arch[i], m, model_path, NULL);

		if (idx >= 0) {
			*arch_out = i;
			return idx;
		}
	}
	return -1;
}

/* Textura de un material: se prueba en cada archivo, en orden. `frame` recibe
 * el fotograma que le corresponde. */
static int find_material_texture(archives *ar, const ee_cem *m, int mat,
		const char *model_path, int *arch_out, int *frame)
{
	int i;

	*frame = 0;
	for (i = 0; i < ar->n_arch; i++) {
		int idx = ee_cem_find_material_texture(&ar->arch[i], m, mat, model_path, frame,
			NULL);

		if (idx >= 0) {
			*arch_out = i;
			return idx;
		}
	}
	return -1;
}

static int load_model(archives *ar, const char *spec, const char *file, model *m)
{
	int i;

	memset(m, 0, sizeof *m);
	for (i = 0; i < MAX_NODES; i++) {
		m->closed_lod[i] = -1;    /* sin calcular */
		m->backfrac_lod[i] = -1;
	}
	if (file) {
		FILE *f = fopen(file, "rb");
		long n;
		size_t got;

		if (!f)
			return -1;
		fseek(f, 0, SEEK_END);
		n = ftell(f);
		fseek(f, 0, SEEK_SET);
		if (n <= 0) {
			fclose(f);
			return -1;
		}
		m->data = ee_malloc((size_t)n);
		got = fread(m->data, 1, (size_t)n, f);
		fclose(f);
		if (got != (size_t)n) {
			free(m->data);
			m->data = NULL;
			return -1;
		}
		m->size = (size_t)n;
		snprintf(m->path, sizeof m->path, "%s", file);
	} else {
		ee_ssa *a = &ar->arch[0];
		int idx = ee_ssa_find(a, spec);

		if (idx < 0)
			return -1;
		if (ee_ssa_read(a, (uint32_t)idx, &m->data, &m->size) != 0)
			return -1;
		snprintf(m->path, sizeof m->path, "%s", a->entries[idx].path);
	}

	m->n_chunks = ee_cem_count(m->data, m->size);
	if (m->n_chunks <= 0)
		return -1;
	for (i = 0; i < m->n_chunks && m->n_nodes < MAX_NODES; i++) {
		ee_cem c;

		if (ee_cem_load_chunk(m->data, m->size, i, &c) != 0)
			continue;
		if (!c.has_mesh) {
			ee_cem_free(&c);
			continue;
		}
		m->node[m->n_nodes++] = c;
	}
	return m->n_nodes > 0 ? 0 : -1;
}

static void load_textures(archives *ar, const opts *o, model *m)
{
	int i, j;

	for (i = 0; i < m->n_nodes; i++) {
		const ee_cem *c = &m->node[i];
		int n_mat = ee_cem_material_count(c);

		if (n_mat < 1)
			n_mat = 1; /* disposicion antigua: una sola textura */
		for (j = 0; j < EE_CEM_MAX_MATERIALS; j++) {
			m->has_tex[i][j] = 0;
			m->tex_name[i][j][0] = '\0';
		}
		if (o->no_tex || ar->n_arch == 0)
			continue;
		for (j = 0; j < n_mat; j++) {
			int arch = 0, idx = -1, frame = 0;

			if (o->tex) {
				int k;

				for (k = 0; k < ar->n_arch && idx < 0; k++) {
					idx = ee_ssa_find(&ar->arch[k], o->tex);
					if (idx < 0)
						idx = ee_ssa_find_texture(&ar->arch[k], o->tex);
					if (idx >= 0)
						arch = k;
				}
				if (idx < 0)
					ee_fatal("no se encontro la textura '%s'", o->tex);
				/* con textura explicita se respeta el fotograma del material */
				if (ee_cem_material_count(c) > 0) {
					int f = ee_cem_material_frame(c, j);

					frame = f < 0 ? 0 : f;
				}
			} else if (ee_cem_material_count(c) > 0) {
				idx = find_material_texture(ar, c, j, m->path, &arch, &frame);
			} else {
				idx = find_texture(ar, c, m->path, &arch);
			}
			if (idx < 0)
				continue;
			if (load_texture_entry(&ar->arch[arch], idx, frame, &m->tex[i][j]) != 0)
				continue;
			m->has_tex[i][j] = 1;
			m->n_with_tex++;
			snprintf(m->tex_name[i][j], sizeof m->tex_name[i][j], "%s",
				ar->arch[arch].entries[idx].path);
		}
	}
}

static void free_model(model *m)
{
	int i, j;

	for (i = 0; i < m->n_nodes; i++) {
		for (j = 0; j < EE_CEM_MAX_MATERIALS; j++)
			if (m->has_tex[i][j])
				ee_image_free(&m->tex[i][j]);
		ee_cem_free(&m->node[i]);
	}
	free(m->data);
	memset(m, 0, sizeof *m);
}

/* Cuenta los pixeles del bufer que no son del color de fondo. */
static long contar_pintados(const ee_framebuffer *fb)
{
	long n = 0;
	int i;

	for (i = 0; i < fb->width * fb->height; i++) {
		const unsigned char *p = fb->color + (size_t)i * 4;

		if (p[0] != 28 || p[1] != 30 || p[2] != 36)
			n++;
	}
	return n;
}

/* Compara dos renders del mismo modelo. `huecos` cuenta los pixeles en los que
 * el segundo muestra algo y el primero no (cobertura perdida), y `cambios` los
 * que muestran algo distinto en los dos: eso pasa cuando hay dos caras
 * coincidentes y el descarte se queda con la delantera. */
static void comparar_renders(const ee_framebuffer *a, const ee_framebuffer *b,
		long *huecos, long *cambios)
{
	int i;

	*huecos = 0;
	*cambios = 0;
	for (i = 0; i < a->width * a->height; i++) {
		const unsigned char *pa = a->color + (size_t)i * 4;
		const unsigned char *pb = b->color + (size_t)i * 4;
		int fa = (pa[0] != 28 || pa[1] != 30 || pa[2] != 36);
		int fb = (pb[0] != 28 || pb[1] != 30 || pb[2] != 36);

		if (!fb)
			continue;
		if (!fa)
			(*huecos)++;
		else if (pa[0] != pb[0] || pa[1] != pb[1] || pa[2] != pb[2])
			(*cambios)++;
	}
}

/* Barrido: dibuja todos los modelos .cem del primer archivo y comprueba que
 * cada uno pinta algo. Sirve como prueba del cargador, del resolvedor de
 * texturas y del rasterizador a la vez. */
static int cmd_check(archives *ar, const opts *o)
{
	ee_ssa *a = &ar->arch[0];
	ee_framebuffer fb, fb2;
	view_state v;
	uint32_t e;
	long total = 0, sin_malla = 0, dibujados = 0, vacios = 0, con_tex = 0, tris = 0;
	long por_detras = 0, nodos = 0, cerradas = 0, descartados = 0;
	long con_huecos = 0, huecos_total = 0, con_cambios = 0, cambios_total = 0;
	int compara = (o->cull != EE_CULL_NONE); /* se compara con dibujar las dos caras */

	if (ee_fb_init(&fb, 256, 192) != 0)
		return 1;
	if (compara && ee_fb_init(&fb2, 256, 192) != 0) {
		ee_fb_free(&fb);
		return 1;
	}
	v.yaw = o->yaw;
	v.pitch = o->pitch;
	v.dist = o->dist;
	v.lod = o->lod;
	v.node = -1;
	v.textures = !o->no_tex;
	/* en el barrido se desactiva el recorte por alfa: lo que se comprueba es
	 * que la geometria, las texturas y el rasterizador funcionan, no el
	 * aspecto final de los efectos */
	v.alpha_test = 0;
	v.blend = EE_BLEND_OPAQUE;
	v.cull = o->cull;
	v.cull_umbral = o->cull_umbral;
	memcpy(v.tint, o->tint, sizeof v.tint);

	for (e = 0; e < a->n_entries; e++) {
		model m;
		float center[3], radius;
		ee_camera cam;
		long pintados = 0;
		int n, k;

		if (strcmp(ee_ssa_ext(a->entries[e].path), ".cem") != 0)
			continue;
		total++;
		if (load_model(ar, a->entries[e].path, NULL, &m) != 0) {
			sin_malla++;
			free_model(&m);
			continue;
		}
		load_textures(ar, o, &m);
		for (k = 0; k < m.n_nodes; k++) {
			float f;

			nodos++;
			if (node_closed(&m, k, v.lod))
				cerradas++;
			f = node_backfrac(&m, k, v.lod);
			if (f >= 0.0f && f <= v.cull_umbral)
				descartados++;
		}
		if (m.n_with_tex > 0)
			con_tex++;
		model_bounds(&m, center, &radius);
		ee_fb_clear(&fb, 28, 30, 36);
		setup_camera(&v, center, radius, &cam);
		n = draw_model(&fb, &m, &v, &cam);
		tris += n;
		pintados = contar_pintados(&fb);
		if (pintados == 0 && v.cull != EE_CULL_NONE) {
			/* con descarte de caras, un modelo de una sola cara puede
			 * verse por detras: se prueba desde el lado contrario */
			view_state v2 = v;

			v2.yaw = v.yaw + 180.0f;
			ee_fb_clear(&fb, 28, 30, 36);
			setup_camera(&v2, center, radius, &cam);
			n = draw_model(&fb, &m, &v2, &cam);
			pintados = contar_pintados(&fb);
			if (pintados > 0)
				por_detras++;
		}
		if (compara && pintados > 0) {
			/* el mismo modelo dibujando las dos caras: los huecos son caras
			 * que el descarte ha quitado de la vista */
			view_state v2 = v;
			long huecos = 0, cambios = 0;

			v2.cull = EE_CULL_NONE;
			ee_fb_clear(&fb2, 28, 30, 36);
			draw_model(&fb2, &m, &v2, &cam);
			comparar_renders(&fb, &fb2, &huecos, &cambios);
			huecos_total += huecos;
			cambios_total += cambios;
			if (huecos > 0) {
				con_huecos++;
				if (huecos * 50 > pintados) /* mas del 2 % de lo pintado */
					printf("  huecos al descartar: %s (%ld de %ld pixeles)\n", m.path,
						huecos, pintados);
			}
			if (cambios > 0)
				con_cambios++;
		}
		if (pintados > 0) {
			dibujados++;
		} else {
			vacios++;
			printf("  sin pixeles: %s (%d triangulos)\n", m.path, n);
		}
		free_model(&m);
	}
	ee_fb_free(&fb);
	if (compara)
		ee_fb_free(&fb2);
	printf("modelos .cem: %ld  dibujados: %ld  sin malla: %ld  sin pixeles: %ld\n",
		total, dibujados, sin_malla, vacios);
	printf("con textura: %ld  triangulos dibujados: %ld\n", con_tex, tris);
	printf("nodos con malla cerrada: %ld de %ld\n", cerradas, nodos);
	if (v.cull < 0)
		printf("nodos con descarte de caras: %ld de %ld (umbral %.3f)\n", descartados,
			nodos, v.cull_umbral);
	if (compara)
		printf("modelos con huecos al descartar: %ld (%ld pixeles); con cambio de color: %ld (%ld)\n",
			con_huecos, huecos_total, con_cambios, cambios_total);
	if (v.cull != EE_CULL_NONE)
		printf("vistos solo por la cara trasera: %ld\n", por_detras);
	return vacios > 0 ? 1 : 0;
}

/* ------------------------------------------------------------- dibujo */

static void model_bounds(const model *m, float center[3], float *radius)
{
	float mn[3], mx[3];
	int i, k, first = 1;

	for (i = 0; i < m->n_nodes; i++) {
		float a[3], b[3];

		if (ee_mesh_bounds(&m->node[i], a, b) != 0)
			continue;
		for (k = 0; k < 3; k++) {
			if (first) {
				mn[k] = a[k];
				mx[k] = b[k];
			} else {
				if (a[k] < mn[k])
					mn[k] = a[k];
				if (b[k] > mx[k])
					mx[k] = b[k];
			}
		}
		first = 0;
	}
	if (first) {
		center[0] = center[1] = center[2] = 0.0f;
		*radius = 1.0f;
		return;
	}
	{
		float dx = mx[0] - mn[0], dy = mx[1] - mn[1], dz = mx[2] - mn[2];

		*radius = 0.5f * sqrtf(dx * dx + dy * dy + dz * dz);
		if (*radius < 1.0e-4f)
			*radius = 1.0e-4f;
	}
	for (k = 0; k < 3; k++)
		center[k] = 0.5f * (mn[k] + mx[k]);
}

static void setup_camera(const view_state *v, const float center[3], float radius,
		ee_camera *cam)
{
	float fit = radius / sinf(40.0f * DEG * 0.5f) * 1.1f;
	float d = fit * v->dist;
	float cp = cosf(v->pitch * DEG), sp = sinf(v->pitch * DEG);

	cam->target[0] = center[0];
	cam->target[1] = center[1];
	cam->target[2] = center[2];
	cam->eye[0] = center[0] + d * cp * cosf(v->yaw * DEG);
	cam->eye[1] = center[1] + d * cp * sinf(v->yaw * DEG);
	cam->eye[2] = center[2] + d * sp;
	cam->up[0] = 0.0f;
	cam->up[1] = 0.0f;
	cam->up[2] = 1.0f;
	cam->fov_deg = 40.0f;
	cam->near_plane = d * 0.02f;
	if (cam->near_plane < 1.0e-3f)
		cam->near_plane = 1.0e-3f;
	cam->far_plane = d + radius * 4.0f + 1.0f;
}

/* Nivel de detalle efectivo de un nodo: el mismo recorte que hace el
 * rasterizador (fuera de rango se vuelve al nivel 0). */
static int node_lod(const model *m, int i, int lod)
{
	const ee_cem *c = &m->node[i];

	if (lod < 0 || (uint32_t)lod >= c->n_lods)
		return 0;
	return lod;
}

/* 1 si la malla del nodo es cerrada en ese nivel. Se calcula una sola vez por
 * nodo y nivel: ordenar todas las aristas no es barato. */
static int node_closed(model *m, int i, int lod)
{
	lod = node_lod(m, i, lod);
	if (m->closed_lod[i] != lod) {
		m->closed[i] = ee_cem_is_closed(&m->node[i], lod, NULL, NULL);
		m->closed_lod[i] = lod;
	}
	return m->closed[i];
}

/* Peor fraccion de pixeles que se quedan sin nada al descartar las caras
 * traseras de ese nodo, medida con la sonda del rasterizador. Se calcula una
 * sola vez por nodo y nivel. -1 si la sonda no pudo medir (malla degenerada). */
static float node_backfrac(model *m, int i, int lod)
{
	lod = node_lod(m, i, lod);
	if (m->backfrac_lod[i] != lod) {
		float mx = 0.0f;

		m->backfrac[i] = ee_render_cull_loss(&m->node[i], lod, &mx, NULL) == 0 ?
			mx : -1.0f;
		m->backfrac_lod[i] = lod;
	}
	return m->backfrac[i];
}

static int draw_model(ee_framebuffer *fb, model *m, const view_state *v,
		const ee_camera *cam)
{
	int i, total = 0;

	for (i = 0; i < m->n_nodes; i++) {
		const ee_cem *c = &m->node[i];
		int n_mat = ee_cem_material_count(c);
		int j, n_draw;

		if (v->node >= 0 && v->node != i)
			continue;
		n_draw = n_mat > 0 ? n_mat : 1;
		for (j = 0; j < n_draw; j++) {
			ee_draw d;

			memset(&d, 0, sizeof d);
			d.mesh = c;
			d.lod = v->lod;
			ee_mat4_identity(&d.model);
			d.tex = (v->textures && m->has_tex[i][j]) ? &m->tex[i][j] : NULL;
			d.uv_a = 6;
			d.uv_b = 7;
			d.color[0] = d.color[1] = d.color[2] = 200;
			d.color[3] = 255;
			d.tint_extra = 1;
			d.tint[0] = v->tint[0];
			d.tint[1] = v->tint[1];
			d.tint[2] = v->tint[2];
			d.tint[3] = 255;
			d.alpha_test = v->alpha_test;
			d.blend = v->blend;
			d.material = n_mat > 0 ? j : -1;
			if (v->cull < 0) {
				/* auto: se descartan las caras traseras salvo que la sonda vea
				 * que se pierde cobertura, que es lo que pasa en las mallas de
				 * una sola cara (banderas, hojas, vallas) */
				float f = node_backfrac(m, i, v->lod);

				d.cull = (f >= 0.0f && f <= v->cull_umbral) ? EE_CULL_BACK :
					EE_CULL_NONE;
			} else {
				d.cull = v->cull;
			}
			total += ee_render_draw(fb, &d, cam);
		}
	}
	return total;
}

static int write_frame_png(const ee_framebuffer *fb, const char *path)
{
	ee_image img;

	img.width = fb->width;
	img.height = fb->height;
	img.px = fb->color; /* prestado: no se libera */
	return ee_image_write_png(&img, path);
}

static void print_model(model *m, int lod)
{
	float center[3], radius;
	int i, j;

	model_bounds(m, center, &radius);
	printf("%s: %lu bytes, %d bloques SSMF, %d nodos con malla, %d con textura\n",
		m->path, (unsigned long)m->size, m->n_chunks, m->n_nodes, m->n_with_tex);
	printf("  caja envolvente: centro %.4f %.4f %.4f  radio %.4f\n",
		center[0], center[1], center[2], radius);
	for (i = 0; i < m->n_nodes; i++) {
		const ee_cem *c = &m->node[i];
		int n_mat = ee_cem_material_count(c);

		printf("  nodo %d \"%s\": %u vertices, %u niveles, nivel 0 = %u triangulos\n",
			i, c->name, c->n_verts, c->n_lods, c->lod_tris[0]);
		if (n_mat < 1)
			printf("    textura: %s\n", m->has_tex[i][0] ? m->tex_name[i][0] :
				"(ninguna)");
		for (j = 0; j < n_mat; j++) {
			const ee_cem_material *mt = ee_cem_get_material(c, j);

			printf("    material %d \"%s\": textura %s%s, vertices %u..%u y %u..%u, "
				"nivel 0 = %u+%u triangulos%s\n", j, mt->name,
				m->has_tex[i][j] ? m->tex_name[i][j] : "(ninguna)",
				mt->tex[0] ? "" : " (sin nombre)",
				mt->main_base, mt->main_base + mt->main_verts,
				mt->extra_base, mt->extra_base + mt->extra_verts,
				mt->lod_main[0], mt->lod_extra[0],
				mt->player_color ? ", color de jugador" : "");
		}
		printf("    malla %s en el nivel %d; cobertura perdida al descartar: %.2f %%\n",
			node_closed(m, i, lod) ? "cerrada" : "abierta", node_lod(m, i, lod),
			100.0f * node_backfrac(m, i, lod));
	}
}

/* ------------------------------------------------------------- ventana */

#ifdef EE_HAVE_SDL
static int run_window(model *m, view_state *v, const float center[3], float radius,
		opts *o)
{
	SDL_Window *win;
	SDL_Renderer *ren;
	SDL_Texture *tex = NULL;
	ee_framebuffer fb;
	ee_camera cam;
	int w = o->width, h = o->height, frames = 0, running = 1, drag = 0, resized = 1;
	int tris = 0;

	if (SDL_Init(SDL_INIT_VIDEO) != 0) {
		fprintf(stderr, "no se pudo iniciar SDL: %s\n", SDL_GetError());
		return 1;
	}
	win = SDL_CreateWindow("ee-view", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
		w, h, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
	if (!win) {
		fprintf(stderr, "no se pudo crear la ventana: %s\n", SDL_GetError());
		SDL_Quit();
		return 1;
	}
	ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
	if (!ren) {
		fprintf(stderr, "no se pudo crear el renderizador: %s\n", SDL_GetError());
		SDL_DestroyWindow(win);
		SDL_Quit();
		return 1;
	}
	ee_fb_init(&fb, w, h);

	printf("controles: arrastrar = girar, rueda = zoom, flechas = girar, +/- = zoom\n");
	printf("           L = nivel de detalle, T = texturas, N = nodo, R = reiniciar,\n");
	printf("           S = guardar PNG, Esc = salir\n");

	while (running) {
		SDL_Event e;

		while (SDL_PollEvent(&e)) {
			switch (e.type) {
			case SDL_QUIT:
				running = 0;
				break;
			case SDL_WINDOWEVENT:
				if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
					w = e.window.data1;
					h = e.window.data2;
					resized = 1;
				}
				break;
			case SDL_MOUSEBUTTONDOWN:
				if (e.button.button == SDL_BUTTON_LEFT)
					drag = 1;
				break;
			case SDL_MOUSEBUTTONUP:
				if (e.button.button == SDL_BUTTON_LEFT)
					drag = 0;
				break;
			case SDL_MOUSEMOTION:
				if (drag) {
					v->yaw += (float)e.motion.xrel * 0.5f;
					v->pitch -= (float)e.motion.yrel * 0.5f;
					if (v->pitch > 85.0f)
						v->pitch = 85.0f;
					if (v->pitch < -85.0f)
						v->pitch = -85.0f;
				}
				break;
			case SDL_MOUSEWHEEL:
				v->dist *= (e.wheel.y > 0) ? 0.9f : 1.1f;
				if (v->dist < 0.05f)
					v->dist = 0.05f;
				break;
			case SDL_KEYDOWN:
				switch (e.key.keysym.sym) {
				case SDLK_ESCAPE:
				case SDLK_q:
					running = 0;
					break;
				case SDLK_LEFT:
					v->yaw -= 5.0f;
					break;
				case SDLK_RIGHT:
					v->yaw += 5.0f;
					break;
				case SDLK_UP:
					v->pitch += 5.0f;
					if (v->pitch > 85.0f)
						v->pitch = 85.0f;
					break;
				case SDLK_DOWN:
					v->pitch -= 5.0f;
					if (v->pitch < -85.0f)
						v->pitch = -85.0f;
					break;
				case SDLK_PLUS:
				case SDLK_KP_PLUS:
					v->dist *= 0.9f;
					break;
				case SDLK_MINUS:
				case SDLK_KP_MINUS:
					v->dist *= 1.1f;
					break;
				case SDLK_l:
					v->lod = (v->lod + 1) % (int)m->node[0].n_lods;
					printf("nivel de detalle %d\n", v->lod);
					break;
				case SDLK_t:
					v->textures = !v->textures;
					printf("texturas %s\n", v->textures ? "si" : "no");
					break;
				case SDLK_a:
					v->alpha_test = !v->alpha_test;
					printf("recorte por alfa %s\n", v->alpha_test ? "si" : "no");
					break;
				case SDLK_b:
					v->blend = (v->blend + 1) % 3;
					printf("mezcla %s\n", v->blend == EE_BLEND_OPAQUE ? "opaca" :
						(v->blend == EE_BLEND_ALPHA ? "alfa" : "aditiva"));
					break;
				case SDLK_f:
					ee_render_set_filter(!o->bilinear);
					o->bilinear = !o->bilinear;
					printf("filtro %s\n", o->bilinear ? "bilineal" : "punto");
					break;
				case SDLK_n:
					v->node = (v->node + 2 > m->n_nodes) ? -1 : v->node + 1;
					printf("nodo %d\n", v->node);
					break;
				case SDLK_r:
					v->yaw = o->yaw;
					v->pitch = o->pitch;
					v->dist = o->dist;
					break;
				case SDLK_s:
					if (write_frame_png(&fb, "ee-view.png") == 0)
						printf("escrito ee-view.png\n");
					break;
				default:
					break;
				}
				break;
			default:
				break;
			}
		}

		if (resized) {
			if (tex)
				SDL_DestroyTexture(tex);
			ee_fb_free(&fb);
			if (ee_fb_init(&fb, w, h) != 0)
				break;
			tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888,
				SDL_TEXTUREACCESS_STREAMING, w, h);
			resized = 0;
		}

		ee_fb_clear(&fb, 28, 30, 36);
		setup_camera(v, center, radius, &cam);
		tris = draw_model(&fb, m, v, &cam);
		(void)tris;
		if (tex) {
			SDL_UpdateTexture(tex, NULL, fb.color, fb.width * 4);
			SDL_RenderClear(ren);
			SDL_RenderCopy(ren, tex, NULL, NULL);
			SDL_RenderPresent(ren);
		}
		frames++;
		if (o->frames > 0 && frames >= o->frames)
			running = 0;
		SDL_Delay(16);
	}

	if (o->shot && write_frame_png(&fb, o->shot) == 0)
		printf("escrito %s (%d triangulos en el ultimo fotograma)\n", o->shot, tris);
	if (tex)
		SDL_DestroyTexture(tex);
	ee_fb_free(&fb);
	SDL_DestroyRenderer(ren);
	SDL_DestroyWindow(win);
	SDL_Quit();
	return 0;
}
#endif /* EE_HAVE_SDL */

int main(int argc, char **argv)
{
	archives ar;
	model m;
	opts o;
	view_state v;
	const char *pos[MAX_SSA + 1];
	int n_pos = 0, i, tris = 0;
	float center[3], radius;
	ee_framebuffer fb;
	ee_camera cam;

	parse_args(argc, argv, &o, pos, &n_pos);
	if (!o.file && !o.check && n_pos < 2)
		usage();
	if (o.check && n_pos < 1)
		usage();

	memset(&ar, 0, sizeof ar);
	if (o.file) {
		for (i = 0; i < n_pos; i++)
			open_archive(&ar, pos[i]);
	} else {
		open_archive(&ar, pos[0]);
		o.spec = n_pos > 1 ? pos[1] : NULL;
	}
	for (i = 0; i < o.n_also; i++)
		open_archive(&ar, o.also[i]);

	if (o.check) {
		int rc;

		ee_render_set_filter(o.bilinear);
		rc = cmd_check(&ar, &o);
		close_archives(&ar);
		return rc;
	}

	if (load_model(&ar, o.spec, o.file, &m) != 0)
		ee_fatal("no se pudo cargar '%s'", o.file ? o.file : o.spec);
	load_textures(&ar, &o, &m);
	if (o.info)
		print_model(&m, o.lod);
	else
		printf("%s: %d nodos con malla, %d con textura\n", m.path, m.n_nodes, m.n_with_tex);

	model_bounds(&m, center, &radius);
	ee_render_set_filter(o.bilinear);
	v.yaw = o.yaw;
	v.pitch = o.pitch;
	v.dist = o.dist;
	v.lod = o.lod;
	v.node = o.node;
	v.textures = !o.no_tex;
	v.alpha_test = !o.no_alpha_test;
	v.blend = o.blend;
	v.cull = o.cull;
	v.cull_umbral = o.cull_umbral;
	memcpy(v.tint, o.tint, sizeof v.tint);

	if (o.png) {
		long pintados;

		if (ee_fb_init(&fb, o.width, o.height) != 0)
			ee_fatal("no se pudo reservar el bufer de %dx%d", o.width, o.height);
		ee_fb_clear(&fb, 28, 30, 36);
		setup_camera(&v, center, radius, &cam);
		tris = draw_model(&fb, &m, &v, &cam);
		pintados = contar_pintados(&fb);
		if (write_frame_png(&fb, o.png) != 0)
			ee_fatal("no se pudo escribir '%s'", o.png);
		printf("escrito %s (%dx%d, %d triangulos, %ld pixeles pintados)\n", o.png,
			o.width, o.height, tris, pintados);
		ee_fb_free(&fb);
	} else {
#ifdef EE_HAVE_SDL
		run_window(&m, &v, center, radius, &o);
#else
		fprintf(stderr, "compilado sin SDL2: solo esta disponible el modo --png\n");
		free_model(&m);
		close_archives(&ar);
		return 1;
#endif
	}

	free_model(&m);
	close_archives(&ar);
	return 0;
}
