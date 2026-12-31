/* SPDX-License-Identifier: GPL-3.0-only */
/* ee-gles: dibuja modelos .cem con el backend acelerado opcional (OpenGL ES 2.0)
 * en un contexto fuera de pantalla.
 *
 * Ademas de escribir un PNG, compara el resultado con el rasterizador por
 * software (--compara), recorre todos los modelos de un archivo (--check), pasa
 * una autoprueba sin datos del juego (--autoprueba) y mide cuanto se gana con
 * los recursos residentes en la GPU (--repite).
 */
#define _POSIX_C_SOURCE 200809L
#include "ee/cem.h"
#include "ee/ee.h"
#include "ee/img.h"
#include "ee/render.h"
#include "ee/render_gles.h"
#include "ee/ssa.h"
#include "ee/sst.h"
#include "ee/tga.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_ARCHIVOS 4
#define MAX_NODOS 32
#define PI 3.14159265f

/* Limites de la comparacion con el rasterizador por software. Un pixel es
 * distinto si ninguno de sus vecinos inmediatos en la otra imagen se le parece:
 * asi no cuentan las reglas de relleno, que mueven los bordes un pixel. */
#define TOLERANCIA_COLOR 24
#define MAX_DISTINTOS 0.02f
/* En --check se admite que un modelo de cada veinte pase de ese limite: quedan
 * los de rejas y hojas finas, donde a baja resolucion todo es borde. */
#define UN_MODELO_DE_CADA 20

static const unsigned char fondo[3] = { 24, 28, 36 };

typedef struct {
	ee_ssa a[MAX_ARCHIVOS];
	int n;
} archivos;

typedef struct {
	ee_cem nodo[MAX_NODOS];
	int n_nodos;
	int cull[MAX_NODOS];
	ee_image tex[MAX_NODOS][EE_CEM_MAX_MATERIALS];
	int hay_tex[MAX_NODOS][EE_CEM_MAX_MATERIALS];
	float minimo[3], maximo[3];
} modelo;

typedef struct {
	int lod, cull, frame, sin_textura;
	float yaw;
} vista;

static void usage(void)
{
	fprintf(stderr,
		"uso: ee-gles ARCHIVO.ssa RUTA.cem [opciones]\n"
		"     ee-gles ARCHIVO.ssa --check [opciones]   compara todos los modelos\n"
		"     ee-gles --autoprueba                     prueba sin datos del juego\n"
		"opciones:\n"
		"  --png SALIDA.png    escribe el fotograma como PNG\n"
		"  --size WxH          tamano de la imagen (por defecto 800x600)\n"
		"  --also ARCHIVO.ssa  otro archivo donde buscar texturas\n"
		"  --lod N             nivel de detalle (0 = el mas detallado)\n"
		"  --frame N           fotograma de animacion\n"
		"  --cull MODO         descarte de caras: auto (por defecto), no, atras\n"
		"                      o delante\n"
		"  --yaw GRADOS        giro horizontal de la camara (por defecto 40)\n"
		"  --distancia K       aleja la camara K veces (por defecto 1)\n"
		"  --sin-textura       dibuja en color plano\n"
		"  --msaa N            muestras por pixel (por defecto 4; 0 = no)\n"
		"  --anisotropia N     filtro anisotropico maximo (por defecto 8; 0 = no)\n"
		"  --sin-mipmaps       no usa mipmaps\n"
		"  --fiel              sin mejoras: el aspecto del rasterizador por software\n"
		"  --basico            no usa extensiones de OpenGL ES\n"
		"  --compara           compara con el rasterizador por software (como --fiel)\n"
		"  --png-software F    con --compara, escribe el del rasterizador propio\n"
		"  --repite N          mide N fotogramas con y sin recursos residentes\n");
	exit(2);
}

/* Decodifica la entrada `idx` del archivo como textura; `frame` es el fotograma
 * del .sst. */
static int carga_textura(ee_ssa *a, int idx, int frame, ee_image *img)
{
	void *data = NULL;
	size_t size = 0;
	const char *ext = ee_ssa_ext(a->entries[idx].path);
	int rc = -1;

	if (ee_ssa_read(a, (uint32_t)idx, &data, &size) != 0)
		return -1;
	ee_image_init(img);
	if (!strcmp(ext, ".sst")) {
		ee_sst_info info;

		if (ee_sst_parse(data, size, &info) >= 0 && info.n_frames > 0)
			rc = ee_sst_decode(data, size, &info,
				frame >= 0 && frame < info.n_frames ? frame : 0, img);
	} else if (!strcmp(ext, ".tga")) {
		rc = ee_tga_decode(data, size, img);
	}
	free(data);
	if (rc != 0)
		ee_image_free(img);
	return rc;
}

/* Textura de un material (o del nodo si no tiene), en el primer archivo que la
 * tenga. */
static int busca_textura(archivos *ar, const ee_cem *m, int mat, const char *ruta,
		ee_image *img)
{
	int i;

	for (i = 0; i < ar->n; i++) {
		int frame = 0;
		int idx = ee_cem_material_count(m) > 0 ?
			ee_cem_find_material_texture(&ar->a[i], m, mat, ruta, &frame, NULL) :
			ee_cem_find_texture(&ar->a[i], m, ruta, NULL);

		if (idx >= 0)
			return carga_textura(&ar->a[i], idx, frame, img);
	}
	return -1;
}

static void libera_modelo(modelo *m)
{
	int i, j;

	for (i = 0; i < m->n_nodos; i++) {
		/* antes de liberar la memoria: el backend los identifica por direccion */
		ee_gles_release_mesh(&m->nodo[i]);
		for (j = 0; j < EE_CEM_MAX_MATERIALS; j++) {
			ee_gles_release_texture(&m->tex[i][j]);
			if (m->hay_tex[i][j])
				ee_image_free(&m->tex[i][j]);
		}
		ee_cem_free(&m->nodo[i]);
	}
	m->n_nodos = 0;
}

/* Carga los nodos con malla y sus texturas. 0 si hay algo que dibujar, -1 si el
 * modelo no tiene malla legible. */
static int carga_modelo(archivos *ar, int entrada, const vista *v, modelo *m)
{
	const char *ruta = ar->a[0].entries[entrada].path;
	void *data = NULL;
	size_t size = 0;
	int i, j, n;

	memset(m, 0, sizeof *m);
	if (ee_ssa_read(&ar->a[0], (uint32_t)entrada, &data, &size) != 0)
		ee_fatal("no se pudo leer '%s'", ruta);
	n = ee_cem_count(data, size);
	for (i = 0; i < n && m->n_nodos < MAX_NODOS; i++) {
		ee_cem *c = &m->nodo[m->n_nodos];
		float mn[3], mx[3], peor = 0.0f;
		int n_mat, k = m->n_nodos;

		if (ee_cem_load_chunk(data, size, i, c) != 0)
			continue;
		if (!c->has_mesh || ee_mesh_bounds(c, mn, mx) != 0) {
			ee_cem_free(c);
			continue;
		}
		for (j = 0; j < 3; j++) {
			if (k == 0 || mn[j] < m->minimo[j])
				m->minimo[j] = mn[j];
			if (k == 0 || mx[j] > m->maximo[j])
				m->maximo[j] = mx[j];
		}
		/* auto: se descartan las caras traseras salvo que se pierda cobertura */
		m->cull[k] = v->cull;
		if (v->cull < 0)
			m->cull[k] = ee_render_cull_loss(c, v->lod, &peor, NULL) == 0 &&
				peor <= 0.02f ? EE_CULL_BACK : EE_CULL_NONE;
		n_mat = ee_cem_material_count(c);
		if (n_mat < 1)
			n_mat = 1;
		for (j = 0; j < n_mat && !v->sin_textura; j++)
			m->hay_tex[k][j] = busca_textura(ar, c, j, ruta, &m->tex[k][j]) == 0;
		m->n_nodos++;
	}
	free(data);
	return m->n_nodos > 0 ? 0 : -1;
}

static void prepara_camara(const modelo *m, float yaw, float distancia, ee_camera *cam)
{
	float centro[3], radio = 0.0f, d, cp, sp;
	int i;

	for (i = 0; i < 3; i++) {
		centro[i] = 0.5f * (m->minimo[i] + m->maximo[i]);
		radio += (m->maximo[i] - m->minimo[i]) * (m->maximo[i] - m->minimo[i]);
	}
	radio = 0.5f * sqrtf(radio);
	if (radio < 1.0e-3f)
		radio = 1.0e-3f;
	d = radio / sinf(40.0f * PI / 360.0f) * 1.15f * distancia;
	cp = cosf(25.0f * PI / 180.0f);
	sp = sinf(25.0f * PI / 180.0f);
	memcpy(cam->target, centro, sizeof centro);
	cam->eye[0] = centro[0] + d * cp * cosf(yaw * PI / 180.0f);
	cam->eye[1] = centro[1] + d * cp * sinf(yaw * PI / 180.0f);
	cam->eye[2] = centro[2] + d * sp;
	cam->up[0] = 0.0f;
	cam->up[1] = 0.0f;
	cam->up[2] = 1.0f;
	cam->fov_deg = 40.0f;
	cam->near_plane = d * 0.02f;
	if (cam->near_plane < 1.0e-3f)
		cam->near_plane = 1.0e-3f;
	cam->far_plane = d + radio * 4.0f + 1.0f;
}

/* Dibuja el modelo con el backend GLES o, si `fb` no es NULL, con el
 * rasterizador por software. */
static int dibuja_modelo(const modelo *m, const vista *v, const ee_camera *cam,
		ee_framebuffer *fb)
{
	int i, j, total = 0;

	for (i = 0; i < m->n_nodos; i++) {
		int n_mat = ee_cem_material_count(&m->nodo[i]);

		for (j = 0; j < (n_mat > 0 ? n_mat : 1); j++) {
			ee_draw d;

			memset(&d, 0, sizeof d);
			d.mesh = &m->nodo[i];
			d.lod = v->lod;
			d.frame = v->frame;
			ee_mat4_identity(&d.model);
			d.color[0] = d.color[1] = d.color[2] = 200;
			d.color[3] = 255;
			d.tint[0] = 220;
			d.tint[1] = 60;
			d.tint[2] = 60;
			d.tint[3] = 255;
			d.tint_extra = 1;
			d.alpha_test = 1;
			d.blend = EE_BLEND_OPAQUE;
			d.tex = m->hay_tex[i][j] ? &m->tex[i][j] : NULL;
			d.uv_a = 6;
			d.uv_b = 7;
			d.material = n_mat > 0 ? j : -1;
			d.cull = m->cull[i];
			total += fb ? ee_render_draw(fb, &d, cam) : ee_gles_draw(&d, cam);
		}
	}
	return total;
}

static void retiene_modelo(const modelo *m)
{
	int i, j;

	for (i = 0; i < m->n_nodos; i++) {
		(void)ee_gles_retain_mesh(&m->nodo[i]);
		for (j = 0; j < EE_CEM_MAX_MATERIALS; j++)
			if (m->hay_tex[i][j])
				(void)ee_gles_retain_texture(&m->tex[i][j]);
	}
}

/* ------------------------------------------------------------- comparacion */

static int es_fondo(const unsigned char *p)
{
	return p[0] == fondo[0] && p[1] == fondo[1] && p[2] == fondo[2];
}

/* 1 si algun vecino inmediato de (x, y) en `img` se parece a `p`. */
static int hay_parecido(const unsigned char *img, int w, int h, int x, int y,
		const unsigned char *p)
{
	int dx, dy, k;

	for (dy = -1; dy <= 1; dy++)
		for (dx = -1; dx <= 1; dx++) {
			const unsigned char *q;
			int peor = 0;

			if (x + dx < 0 || y + dy < 0 || x + dx >= w || y + dy >= h)
				continue;
			q = img + ((size_t)(y + dy) * w + (x + dx)) * 4;
			for (k = 0; k < 3; k++)
				if (abs(p[k] - q[k]) > peor)
					peor = abs(p[k] - q[k]);
			if (peor <= TOLERANCIA_COLOR && es_fondo(p) == es_fondo(q))
				return 1;
		}
	return 0;
}

typedef struct {
	size_t cubiertos;  /* pixeles pintados en alguna de las dos */
	size_t distintos;  /* sin nada parecido alrededor en la otra */
	float media;       /* diferencia media por canal donde pintan las dos */
} diferencia;

static void compara(const unsigned char *a, const unsigned char *b, int w, int h,
		diferencia *r)
{
	size_t comunes = 0;
	double suma = 0.0;
	int x, y, k;

	memset(r, 0, sizeof *r);
	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++) {
			const unsigned char *p = a + ((size_t)y * w + x) * 4;
			const unsigned char *q = b + ((size_t)y * w + x) * 4;

			if (es_fondo(p) && es_fondo(q))
				continue;
			r->cubiertos++;
			if (!es_fondo(p) && !es_fondo(q)) {
				comunes++;
				for (k = 0; k < 3; k++)
					suma += abs(p[k] - q[k]);
			}
			if (!hay_parecido(b, w, h, x, y, p) || !hay_parecido(a, w, h, x, y, q))
				r->distintos++;
		}
	r->media = comunes ? (float)(suma / (3.0 * (double)comunes)) : 0.0f;
}

static float fraccion(const diferencia *r)
{
	return r->cubiertos ? (float)r->distintos / (float)r->cubiertos : 0.0f;
}

/* Dibuja con los dos y compara. -1 si falla GL. */
static int dibuja_y_compara(const modelo *m, const vista *v, const ee_camera *cam,
		ee_framebuffer *fb, unsigned char *pixeles, diferencia *r)
{
	ee_fb_clear(fb, fondo[0], fondo[1], fondo[2]);
	(void)dibuja_modelo(m, v, cam, fb);
	ee_gles_clear(fondo[0], fondo[1], fondo[2]);
	(void)dibuja_modelo(m, v, cam, NULL);
	if (ee_gles_read(pixeles) != 0)
		return -1;
	compara(fb->color, pixeles, fb->width, fb->height, r);
	return 0;
}

/* Todos los modelos del archivo contra el rasterizador por software. Por defecto
 * sin caras traseras: donde un modelo tiene dos caras en el mismo plano, cual
 * gana en cada pixel es ruido de redondeo y no dice nada del backend. */
static int comprueba_archivo(archivos *ar, const vista *v, int w, int h)
{
	unsigned char *pixeles = ee_malloc((size_t)w * h * 4);
	modelo *m = ee_malloc(sizeof *m);
	ee_framebuffer fb;
	uint32_t i;
	int n = 0, sin_malla = 0, malos = 0;
	double suma = 0.0;

	if (ee_fb_init(&fb, w, h) != 0)
		ee_fatal("tamano no valido");
	for (i = 0; i < ar->a[0].n_entries; i++) {
		const char *ruta = ar->a[0].entries[i].path;
		ee_camera cam;
		diferencia r;

		if (strcmp(ee_ssa_ext(ruta), ".cem"))
			continue;
		if (carga_modelo(ar, (int)i, v, m) != 0) {
			sin_malla++;
			continue;
		}
		prepara_camara(m, v->yaw, 1.0f, &cam);
		if (dibuja_y_compara(m, v, &cam, &fb, pixeles, &r) != 0)
			ee_fatal("%s: %s", ruta, ee_gles_error());
		n++;
		suma += r.media;
		if (fraccion(&r) > MAX_DISTINTOS) {
			malos++;
			printf("  distinto: %s: %.2f %% de %lu pixeles, media %.2f\n", ruta,
				100.0f * fraccion(&r), (unsigned long)r.cubiertos, r.media);
		}
		libera_modelo(m);
	}
	printf("modelos comparados: %d; sin malla: %d; con mas del %.0f %% de pixeles "
		"distintos: %d; diferencia media %.2f de 255\n", n, sin_malla,
		100.0f * MAX_DISTINTOS, malos, n ? suma / n : 0.0);
	ee_fb_free(&fb);
	free(m);
	free(pixeles);
	return malos * UN_MODELO_DE_CADA > n || n == 0 ? 1 : 0;
}

/* --------------------------------------------------------------- autoprueba */

/* Rejilla ondulada de lado x lado celdas con la textura repetida. */
static void crea_rejilla(ee_cem *c, uint32_t lado)
{
	uint32_t x, y, k = 0;

	memset(c, 0, sizeof *c);
	c->n_verts = (lado + 1) * (lado + 1);
	c->n_tris = lado * lado * 2;
	c->n_indices = c->n_tris * 3;
	c->n_lods = 1;
	c->lod_tris[0] = c->lod_main[0] = c->n_tris;
	c->lod_index = ee_calloc(1, sizeof *c->lod_index);
	c->indices = ee_malloc((size_t)c->n_indices * sizeof *c->indices);
	c->frames = ee_calloc(c->n_verts, sizeof *c->frames);
	c->verts = c->frames;
	c->n_frames = 1;
	c->has_mesh = 1;
	c->radius = 1.5f;
	for (y = 0; y <= lado; y++)
		for (x = 0; x <= lado; x++) {
			float *f = c->verts[y * (lado + 1) + x].f;

			f[0] = (float)x / (float)lado * 2.0f - 1.0f;
			f[1] = (float)y / (float)lado * 2.0f - 1.0f;
			f[2] = 0.1f * f[0] * f[1];
			f[3] = -0.1f * f[1];
			f[4] = -0.1f * f[0];
			f[5] = 1.0f;
			f[6] = 3.0f * (float)x / (float)lado;
			f[7] = 3.0f * (float)y / (float)lado;
		}
	for (y = 0; y < lado; y++)
		for (x = 0; x < lado; x++) {
			uint32_t v0 = y * (lado + 1) + x, v1 = v0 + 1;
			uint32_t v2 = v0 + lado + 1, v3 = v2 + 1;

			c->indices[k++] = v0;
			c->indices[k++] = v1;
			c->indices[k++] = v3;
			c->indices[k++] = v0;
			c->indices[k++] = v3;
			c->indices[k++] = v2;
		}
}

/* Textura de prueba: degradado con cuadros y, si `rejas`, barrotes finos con
 * huecos transparentes. */
static void crea_textura(ee_image *img, int w, int h, int rejas)
{
	int x, y;

	if (ee_image_alloc(img, w, h) != 0)
		ee_fatal("sin memoria");
	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++) {
			unsigned char *p = img->px + ((size_t)y * w + x) * 4;

			p[0] = (unsigned char)(60 + 160 * x / w);
			p[1] = (unsigned char)(60 + 160 * y / h);
			p[2] = (unsigned char)((x * 4 / w + y * 4 / h) % 2 ? 200 : 90);
			p[3] = (unsigned char)(rejas && x % 8 >= 3 ? 0 : 255);
		}
}

static size_t cuenta_pintados(const unsigned char *px, size_t n)
{
	size_t i, c = 0;

	for (i = 0; i < n; i++)
		if (!es_fondo(px + i * 4))
			c++;
	return c;
}

static int resultado(const char *nombre, int bien)
{
	printf("  %-52s %s\n", nombre, bien ? "ok" : "FALLO");
	return bien ? 0 : 1;
}

static int autoprueba(void)
{
	const int w = 320, h = 240;
	modelo *m = ee_malloc(sizeof *m);
	unsigned char *pixeles = ee_malloc((size_t)w * h * 4);
	vista v = { 0, EE_CULL_BACK, 0, 0, 40.0f };
	ee_framebuffer fb;
	ee_camera cam;
	diferencia r;
	ee_gles_stats s1, s2;
	int basico, fallos = 0, i;
	char nombre[96];

	if (ee_fb_init(&fb, w, h) != 0)
		ee_fatal("sin memoria");
	ee_render_set_filter(1);
	for (basico = 0; basico < 2; basico++) {
		static const uint32_t lados[2] = { 40, 300 }; /* indices de 16 y de 32 bits */
		ee_gles_options o;
		int t;

		memset(&o, 0, sizeof o);
		o.solo_basico = basico;
		ee_gles_set_options(&o);
		if (ee_gles_init(w, h) != 0)
			ee_fatal("no se pudo iniciar el backend GLES: %s", ee_gles_error());
		printf("%s\n", basico ? "sin extensiones:" : "con extensiones:");
		for (t = 0; t < 2; t++) {
			int residente;

			memset(m, 0, sizeof *m);
			crea_rejilla(&m->nodo[0], lados[t]);
			m->n_nodos = 1;
			m->cull[0] = EE_CULL_BACK;
			m->minimo[0] = m->minimo[1] = m->minimo[2] = -1.0f;
			m->maximo[0] = m->maximo[1] = m->maximo[2] = 1.0f;
			crea_textura(&m->tex[0][0], 100, 60, 0); /* no es potencia de 2 */
			m->hay_tex[0][0] = 1;
			prepara_camara(m, v.yaw, 1.0f, &cam);
			for (residente = 0; residente < 2; residente++) {
				if (residente)
					retiene_modelo(m);
				i = dibuja_y_compara(m, &v, &cam, &fb, pixeles, &r);
				snprintf(nombre, sizeof nombre, "rejilla de %u vertices, %s",
					(unsigned)m->nodo[0].n_verts,
					residente ? "residente" : "de usar y tirar");
				fallos += resultado(nombre, i == 0 && r.cubiertos > 1000 &&
					fraccion(&r) <= MAX_DISTINTOS);
			}
			/* residente: otro fotograma no vuelve a subir nada (salvo la malla
			 * grande sin indices de 32 bits, que se expande en cada dibujo) */
			ee_gles_get_stats(&s1);
			(void)dibuja_modelo(m, &v, &cam, NULL);
			ee_gles_get_stats(&s2);
			fallos += resultado("un segundo dibujo no vuelve a subir los recursos",
				s2.draws > s1.draws && s1.texture_uploads == s2.texture_uploads &&
				(s1.bytes == s2.bytes || (basico && t == 1)));
			/* al recrear el contexto lo registrado se sube solo */
			if (ee_gles_init(w, h) != 0)
				ee_fatal("no se pudo recrear el contexto: %s", ee_gles_error());
			i = dibuja_y_compara(m, &v, &cam, &fb, pixeles, &r);
			fallos += resultado("los recursos sobreviven a un contexto nuevo",
				i == 0 && fraccion(&r) <= MAX_DISTINTOS);
			/* un indice fuera de rango se rechaza en vez de llegar a GL */
			if (t == 0) {
				uint32_t bueno = m->nodo[0].indices[5];

				ee_gles_release_mesh(&m->nodo[0]);
				m->nodo[0].indices[5] = m->nodo[0].n_verts;
				fallos += resultado("rechaza indices fuera de rango",
					dibuja_modelo(m, &v, &cam, NULL) == 0);
				m->nodo[0].indices[5] = bueno;
			}
			libera_modelo(m);
		}
	}

	/* dos caras opuestas en el mismo plano, la trasera antes en la malla: se
	 * tiene que ver entera la que mira a la camara */
	{
		ee_gles_options o;
		ee_cem *c = &m->nodo[0];
		size_t k, n = (size_t)w * h, mal = 0, bien = 0;

		memset(&o, 0, sizeof o);
		o.caras_frontales = 1;
		ee_gles_set_options(&o);
		if (ee_gles_init(w, h) != 0)
			ee_fatal("no se pudo iniciar el backend GLES: %s", ee_gles_error());
		memset(m, 0, sizeof *m);
		crea_rejilla(c, 8);
		m->n_nodos = 1;
		m->cull[0] = EE_CULL_NONE;
		m->minimo[0] = m->minimo[1] = m->minimo[2] = -1.0f;
		m->maximo[0] = m->maximo[1] = m->maximo[2] = 1.0f;
		c->indices = ee_realloc(c->indices, (size_t)c->n_indices * 2 * sizeof *c->indices);
		/* el tramo principal queda del reves; el extra (rojo), del derecho y con
		 * otra diagonal, para que la profundidad no coincida bit a bit */
		memcpy(c->indices + c->n_indices, c->indices, c->n_indices * sizeof *c->indices);
		for (k = 0; k < c->n_indices; k += 3) {
			uint32_t t = c->indices[k + 1];

			c->indices[k + 1] = c->indices[k + 2];
			c->indices[k + 2] = t;
		}
		for (k = c->n_indices; k < (size_t)c->n_indices * 2; k += 6) {
			uint32_t *q = c->indices + k, v2 = q[5];

			q[2] = v2;
			q[3] = q[1];
		}
		c->n_indices *= 2;
		c->n_tris *= 2;
		c->lod_tris[0] = c->n_tris;
		prepara_camara(m, v.yaw, 1.0f, &cam);
		ee_gles_clear(fondo[0], fondo[1], fondo[2]);
		(void)dibuja_modelo(m, &v, &cam, NULL);
		if (ee_gles_read(pixeles) != 0)
			ee_fatal("%s", ee_gles_error());
		for (k = 0; k < n; k++) {
			const unsigned char *p = pixeles + k * 4;

			if (es_fondo(p))
				continue;
			if (p[0] > 2 * p[1])
				bien++;
			else
				mal++;
		}
		libera_modelo(m);
		printf("caras frontales primero:\n");
		snprintf(nombre, sizeof nombre, "sin mezcla de caras coincidentes (%lu, %lu)",
			(unsigned long)bien, (unsigned long)mal);
		fallos += resultado(nombre, bien > 1000 && mal * 200 < bien);
	}

	/* recorte por alfa de lejos: los barrotes no pueden desaparecer */
	{
		size_t pintados[2], n = (size_t)w * h;

		for (i = 0; i < 2; i++) {
			ee_gles_options o;

			memset(&o, 0, sizeof o);
			o.mipmaps = i;
			o.samples = i ? 4 : 0;
			ee_gles_set_options(&o);
			if (ee_gles_init(w, h) != 0)
				ee_fatal("no se pudo iniciar el backend GLES: %s", ee_gles_error());
			memset(m, 0, sizeof *m);
			crea_rejilla(&m->nodo[0], 8);
			m->n_nodos = 1;
			m->minimo[0] = m->minimo[1] = m->minimo[2] = -1.0f;
			m->maximo[0] = m->maximo[1] = m->maximo[2] = 1.0f;
			crea_textura(&m->tex[0][0], 256, 256, 1);
			m->hay_tex[0][0] = 1;
			prepara_camara(m, v.yaw, 4.0f, &cam);
			ee_gles_clear(fondo[0], fondo[1], fondo[2]);
			(void)dibuja_modelo(m, &v, &cam, NULL);
			if (ee_gles_read(pixeles) != 0)
				ee_fatal("%s", ee_gles_error());
			pintados[i] = cuenta_pintados(pixeles, n);
			libera_modelo(m);
		}
		printf("con mipmaps y MSAA:\n");
		snprintf(nombre, sizeof nombre, "el recorte lejano conserva cobertura (%lu, %lu)",
			(unsigned long)pintados[0], (unsigned long)pintados[1]);
		fallos += resultado(nombre, pintados[0] > 0 && pintados[1] * 10 >= pintados[0] * 8);
	}
	ee_gles_shutdown();
	ee_fb_free(&fb);
	free(m);
	free(pixeles);
	printf("autoprueba del backend GLES: %s\n", fallos ? "FALLO" : "ok");
	return fallos ? 1 : 0;
}

/* -------------------------------------------------------------- rendimiento */

static double ahora_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec * 1000.0 + (double)t.tv_nsec / 1.0e6;
}

/* Fotogramas completos, con lectura al final para que GL termine. */
static void mide(const modelo *m, const vista *v, const ee_camera *cam, int n,
		unsigned char *pixeles)
{
	int residente, i;

	for (residente = 0; residente < 2; residente++) {
		ee_gles_stats s;
		double t;

		if (residente) {
			retiene_modelo(m);
			(void)dibuja_modelo(m, v, cam, NULL); /* la subida no se mide */
			(void)ee_gles_read(pixeles);
		}
		ee_gles_reset_stats();
		t = ahora_ms();
		for (i = 0; i < n; i++) {
			ee_gles_clear(fondo[0], fondo[1], fondo[2]);
			(void)dibuja_modelo(m, v, cam, NULL);
		}
		(void)ee_gles_read(pixeles);
		t = ahora_ms() - t;
		ee_gles_get_stats(&s);
		printf("%s: %.3f ms por fotograma, %.1f KiB subidos por fotograma\n",
			residente ? "recursos residentes" : "de usar y tirar    ", t / n,
			(double)s.bytes / 1024.0 / n);
	}
}

static int entero(const char *texto, int minimo, int maximo, const char *que)
{
	char *fin;
	long n = strtol(texto, &fin, 10);

	if (!*texto || *fin || n < minimo || n > maximo)
		ee_fatal("%s no valido: %s", que, texto);
	return (int)n;
}

static void escribe_png(unsigned char *px, int w, int h, const char *ruta)
{
	ee_image img;

	img.width = w;
	img.height = h;
	img.px = px; /* prestado: no se libera */
	if (ee_image_write_png(&img, ruta) != 0)
		ee_fatal("no se pudo escribir '%s'", ruta);
	printf("escrito %s\n", ruta);
}

int main(int argc, char **argv)
{
	const char *ssa_path = NULL, *model_path = NULL, *png = NULL, *png_soft = NULL;
	const char *also[MAX_ARCHIVOS];
	int width = 800, height = 600, tamano_fijo = 0, n_also = 0, repite = 0;
	int comparar = 0, comprobar = 0, probar = 0, fiel = 0, i, total, entrada, rc = 0;
	float distancia = 1.0f;
	vista v = { 0, -1, 0, 0, 40.0f };
	ee_gles_options o = { 4, 1, 8, 1, 0 };
	archivos ar;
	modelo *m;
	ee_camera cam;
	unsigned char *pixeles;

	memset(&ar, 0, sizeof ar);
	for (i = 1; i < argc; i++) {
		const char *a = argv[i];

		if (!strcmp(a, "--png") && i + 1 < argc) {
			png = argv[++i];
		} else if (!strcmp(a, "--png-software") && i + 1 < argc) {
			png_soft = argv[++i];
		} else if (!strcmp(a, "--size") && i + 1 < argc) {
			if (sscanf(argv[++i], "%dx%d", &width, &height) != 2 || width <= 0 ||
				height <= 0 || width > 8192 || height > 8192)
				ee_fatal("tamano no valido: %s", argv[i]);
			tamano_fijo = 1;
		} else if (!strcmp(a, "--also") && i + 1 < argc) {
			if (n_also >= MAX_ARCHIVOS - 1)
				ee_fatal("demasiados archivos extra");
			also[n_also++] = argv[++i];
		} else if (!strcmp(a, "--lod") && i + 1 < argc) {
			v.lod = entero(argv[++i], 0, EE_CEM_MAX_LODS - 1, "nivel");
		} else if (!strcmp(a, "--frame") && i + 1 < argc) {
			v.frame = entero(argv[++i], 0, EE_CEM_MAX_FRAMES, "fotograma");
		} else if (!strcmp(a, "--yaw") && i + 1 < argc) {
			v.yaw = (float)atof(argv[++i]);
		} else if (!strcmp(a, "--distancia") && i + 1 < argc) {
			distancia = (float)atof(argv[++i]);
			if (!(distancia > 0.0f) || distancia > 1000.0f)
				ee_fatal("distancia no valida: %s", argv[i]);
		} else if (!strcmp(a, "--sin-textura")) {
			v.sin_textura = 1;
		} else if (!strcmp(a, "--msaa") && i + 1 < argc) {
			o.samples = entero(argv[++i], 0, 16, "numero de muestras");
		} else if (!strcmp(a, "--anisotropia") && i + 1 < argc) {
			o.anisotropy = entero(argv[++i], 0, 16, "valor de anisotropia");
		} else if (!strcmp(a, "--sin-mipmaps")) {
			o.mipmaps = 0;
		} else if (!strcmp(a, "--fiel")) {
			fiel = 1;
		} else if (!strcmp(a, "--basico")) {
			o.solo_basico = 1;
		} else if (!strcmp(a, "--compara")) {
			comparar = 1;
		} else if (!strcmp(a, "--check")) {
			comprobar = 1;
		} else if (!strcmp(a, "--autoprueba")) {
			probar = 1;
		} else if (!strcmp(a, "--repite") && i + 1 < argc) {
			repite = entero(argv[++i], 1, 1000000, "numero de fotogramas");
		} else if (!strcmp(a, "--cull") && i + 1 < argc) {
			const char *c = argv[++i];

			if (!strcmp(c, "auto"))
				v.cull = -1; /* se decide por nodo con la sonda */
			else if (!strcmp(c, "no"))
				v.cull = EE_CULL_NONE;
			else if (!strcmp(c, "atras"))
				v.cull = EE_CULL_BACK;
			else if (!strcmp(c, "delante"))
				v.cull = EE_CULL_FRONT;
			else
				ee_fatal("descarte no valido: %s (auto, no, atras o delante)", c);
		} else if (!strcmp(a, "--help") || !strcmp(a, "-h")) {
			usage();
		} else if (a[0] == '-' && a[1]) {
			ee_fatal("opcion desconocida: %s", a);
		} else if (!ssa_path) {
			ssa_path = a;
		} else if (!model_path) {
			model_path = a;
		} else {
			ee_fatal("demasiados argumentos");
		}
	}
	if (!probar && (!ssa_path || (!model_path && !comprobar)))
		usage();
	if (!ee_gles_available()) {
		printf("backend GLES no compilado: recompila con make GLES=1\n");
		return 1;
	}
	if (probar)
		return autoprueba();

	if (ee_ssa_open(&ar.a[ar.n], ssa_path) != 0)
		ee_fatal("no se pudo abrir '%s'", ssa_path);
	ar.n++;
	for (i = 0; i < n_also; i++) {
		if (ee_ssa_open(&ar.a[ar.n], also[i]) != 0)
			ee_fatal("no se pudo abrir '%s'", also[i]);
		ar.n++;
	}
	if (fiel || comparar || comprobar) {
		/* para comparar, los dos con el mismo muestreo y sin mejoras */
		o.samples = o.mipmaps = o.anisotropy = o.caras_frontales = 0;
	} else {
		ee_render_set_filter(1);
	}
	if (comprobar && v.cull < 0)
		v.cull = EE_CULL_BACK;
	if (comprobar && !tamano_fijo) {
		width = 256;
		height = 192;
	}
	ee_gles_set_options(&o);
	if (ee_gles_init(width, height) != 0)
		ee_fatal("no se pudo iniciar el backend GLES: %s", ee_gles_error());
	ee_gles_get_options(&o);
	printf("GL: %s; MSAA %d, mipmaps %s, anisotropia %d, "
		"caras frontales primero %s\n", ee_gles_renderer(), o.samples,
		o.mipmaps ? "si" : "no", o.anisotropy, o.caras_frontales ? "si" : "no");

	if (comprobar) {
		rc = comprueba_archivo(&ar, &v, width, height);
	} else {
		entrada = ee_ssa_find(&ar.a[0], model_path);
		if (entrada < 0)
			ee_fatal("no se encontro '%s' en '%s'", model_path, ssa_path);
		m = ee_malloc(sizeof *m);
		if (carga_modelo(&ar, entrada, &v, m) != 0)
			ee_fatal("'%s' no tiene ninguna malla", model_path);
		prepara_camara(m, v.yaw, distancia, &cam);
		pixeles = ee_malloc((size_t)width * height * 4);
		if (comparar) {
			ee_framebuffer fb;
			diferencia r;

			if (ee_fb_init(&fb, width, height) != 0)
				ee_fatal("tamano no valido");
			if (dibuja_y_compara(m, &v, &cam, &fb, pixeles, &r) != 0)
				ee_fatal("%s", ee_gles_error());
			printf("comparacion con el rasterizador por software: %.2f %% de %lu pixeles "
				"distintos, diferencia media %.2f de 255\n", 100.0f * fraccion(&r),
				(unsigned long)r.cubiertos, r.media);
			rc = fraccion(&r) > MAX_DISTINTOS;
			if (png_soft)
				escribe_png(fb.color, width, height, png_soft);
			ee_fb_free(&fb);
		}
		if (repite)
			mide(m, &v, &cam, repite, pixeles);
		ee_gles_clear(fondo[0], fondo[1], fondo[2]);
		total = dibuja_modelo(m, &v, &cam, NULL);
		if (ee_gles_read(pixeles) != 0)
			ee_fatal("no se pudo leer el fotograma: %s", ee_gles_error());
		printf("%s: %d nodos dibujados, %d triangulos, %lu pixeles pintados de %d\n",
			model_path, m->n_nodos, total,
			(unsigned long)cuenta_pintados(pixeles, (size_t)width * height),
			width * height);
		if (png)
			escribe_png(pixeles, width, height, png);
		free(pixeles);
		libera_modelo(m);
		free(m);
	}
	ee_gles_shutdown();
	for (i = 0; i < ar.n; i++)
		ee_ssa_close(&ar.a[i]);
	return rc;
}
