/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: backend acelerado opcional (OpenGL ES 2.0). */
#include "ee/render_gles.h"

#include "ee/ee.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef EE_HAVE_GLES

#include <EGL/egl.h>
#include <GLES2/gl2.h>

/* de GL_EXT_texture_filter_anisotropic, por si gl2ext.h no esta */
#define EE_GL_TEXTURE_MAX_ANISOTROPY 0x84FE
#define EE_GL_MAX_TEXTURE_MAX_ANISOTROPY 0x84FF

#define EE_GLES_CUBOS 256
#define EE_GLES_SEPARACION 0.03f /* ver separacion_trasera() */

static EGLDisplay g_display = EGL_NO_DISPLAY;
static EGLSurface g_surface = EGL_NO_SURFACE;
static EGLContext g_context = EGL_NO_CONTEXT;
static int g_width, g_height;
static GLuint g_program;
static GLint g_loc_pos, g_loc_normal, g_loc_u, g_loc_v;
static GLint g_loc_mvp, g_loc_model, g_loc_light, g_loc_ambient, g_loc_diffuse;
static GLint g_loc_lejos, g_loc_uv_scale, g_loc_tex, g_loc_color, g_loc_use_tex, g_loc_alpha;
static GLint g_loc_alpha_test, g_loc_cobertura;
static char g_error[256];

static ee_gles_options g_pedidas; /* las del siguiente ee_gles_init() */
static ee_gles_options g_activas; /* las que concede la maquina */
static ee_gles_stats g_stats;

/* Extensiones de la maquina; en ES 2.0 basico ninguna esta garantizada. */
static int g_indices_32, g_npot, g_derivadas;
static GLint g_max_textura;

/* Recurso de la GPU: una malla (a = vertices, b = indices) o una textura (a). */
typedef struct recurso {
	const void *clave;
	int es_malla;
	int subido;
	GLuint a, b;
	GLenum tipo_indice; /* 0 = sin bufer de indices: se expande al dibujar */
	struct recurso *siguiente;
} recurso;

static recurso *g_cubos[EE_GLES_CUBOS];

/* La luz es la de src/render.c, por vertice y en coordenadas de mundo. La v de
 * las texturas del juego va como en OpenGL (1 = fila superior), asi que se
 * invierte. */
static const char *vertice_src =
	"attribute vec3 a_pos;\n"
	"attribute vec3 a_normal;\n"
	"attribute float a_u;\n"
	"attribute float a_v;\n"
	"uniform mat4 u_mvp;\n"
	"uniform mat4 u_model;\n"
	"uniform vec3 u_light;\n"
	"uniform float u_ambient;\n"
	"uniform float u_diffuse;\n"
	"uniform vec2 u_uv_scale;\n"
	"uniform vec3 u_lejos;\n"
	"varying float v_luz;\n"
	"varying vec2 v_uv;\n"
	"void main(void)\n"
	"{\n"
	"\tvec3 n = (u_model * vec4(a_normal, 0.0)).xyz;\n"
	"\tfloat l = length(n);\n"
	"\tn = l > 1.0e-6 ? n / l : vec3(0.0, 0.0, 1.0);\n"
	"\tv_luz = min(u_ambient + u_diffuse * max(dot(n, u_light), 0.0), 1.0);\n"
	"\tv_uv = vec2(a_u * u_uv_scale.x, 1.0 - a_v * u_uv_scale.y);\n"
	"\tgl_Position = u_mvp * vec4(a_pos, 1.0);\n"
	/* profundidad de un punto u_lejos.z mas alejado, sin mover la imagen */
	"\tif (u_lejos.z > 0.0 && gl_Position.w > 0.0)\n"
	"\t\tgl_Position.z = gl_Position.w *\n"
	"\t\t\t(u_lejos.y / (gl_Position.w + u_lejos.z) - u_lejos.x);\n"
	"}\n";

/* Las coordenadas de textura van en highp si la maquina lo tiene: en el terreno
 * se repiten muchas veces y con mediump se verian a saltos. Con u_cobertura el
 * borde del recorte por alfa sale como cobertura de MSAA, no como escalon. */
static const char *fragmento_src =
	"#ifdef EE_DERIVADAS\n"
	"#extension GL_OES_standard_derivatives : enable\n"
	"#endif\n"
	"#ifdef GL_FRAGMENT_PRECISION_HIGH\n"
	"precision highp float;\n"
	"#else\n"
	"precision mediump float;\n"
	"#endif\n"
	"uniform sampler2D u_tex;\n"
	"uniform vec3 u_color;\n"
	"uniform float u_use_tex;\n"
	"uniform float u_alpha;\n"
	"uniform float u_alpha_test;\n"
	"uniform float u_cobertura;\n"
	"varying float v_luz;\n"
	"varying vec2 v_uv;\n"
	"void main(void)\n"
	"{\n"
	"\tvec4 c = vec4(u_color * v_luz, 1.0);\n"
	"\tif (u_use_tex > 0.5) {\n"
	"\t\tvec4 t = texture2D(u_tex, v_uv);\n"
	"#ifdef EE_DERIVADAS\n"
	"\t\tfloat ancho = max(fwidth(t.a), 1.0e-4);\n"
	"\t\tif (u_cobertura > 0.5) {\n"
	"\t\t\tc.a = clamp((t.a - 0.5) / ancho + 0.5, 0.0, 1.0);\n"
	"\t\t\tif (c.a <= 0.0)\n"
	"\t\t\t\tdiscard;\n"
	"\t\t} else\n"
	"#endif\n"
	"\t\tif (u_alpha_test > 0.5 && t.a < 0.5)\n"
	"\t\t\tdiscard;\n"
	"\t\tc.rgb *= t.rgb;\n"
	"\t\tif (u_alpha > 0.5)\n"
	"\t\t\tc.a = t.a;\n"
	"\t}\n"
	"\tgl_FragColor = c;\n"
	"}\n";

static void pon_error(const char *msg)
{
	snprintf(g_error, sizeof g_error, "%s", msg);
}

/* Recoge los errores pendientes de GL. 0 si no hay ninguno. */
static int errores_gl(const char *donde)
{
	GLenum e, primero = GL_NO_ERROR;
	int i;

	/* con el contexto perdido glGetError podria no vaciarse nunca */
	for (i = 0; i < 16 && (e = glGetError()) != GL_NO_ERROR; i++)
		if (primero == GL_NO_ERROR)
			primero = e;
	if (primero == GL_NO_ERROR)
		return 0;
	snprintf(g_error, sizeof g_error, "error 0x%04x de GL en %s", (unsigned)primero, donde);
	return -1;
}

/* 1 si `nombre` es una palabra completa de la lista de extensiones. */
static int hay_extension(const char *nombre)
{
	const char *lista = (const char *)glGetString(GL_EXTENSIONS);
	size_t n = strlen(nombre);

	while (lista && (lista = strstr(lista, nombre)) != NULL) {
		if (lista[n] == ' ' || lista[n] == '\0')
			return 1;
		lista += n;
	}
	return 0;
}

static GLuint compila(GLenum tipo, const char *prefijo, const char *src)
{
	GLuint s = glCreateShader(tipo);
	const char *partes[2];
	GLint ok = 0;

	partes[0] = prefijo;
	partes[1] = src;
	glShaderSource(s, 2, partes, NULL);
	glCompileShader(s);
	glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		char log[192];

		log[0] = '\0';
		glGetShaderInfoLog(s, (GLsizei)sizeof log, NULL, log);
		snprintf(g_error, sizeof g_error, "sombreador: %.180s", log);
		glDeleteShader(s);
		return 0;
	}
	return s;
}

static int crea_programa(void)
{
	GLuint v = compila(GL_VERTEX_SHADER, "", vertice_src);
	GLuint f;
	GLint ok = 0;

	if (!v)
		return -1;
	f = compila(GL_FRAGMENT_SHADER, g_derivadas ? "#define EE_DERIVADAS 1\n" : "",
		fragmento_src);
	if (!f) {
		glDeleteShader(v);
		return -1;
	}
	g_program = glCreateProgram();
	glAttachShader(g_program, v);
	glAttachShader(g_program, f);
	glLinkProgram(g_program);
	glGetProgramiv(g_program, GL_LINK_STATUS, &ok);
	glDeleteShader(v);
	glDeleteShader(f);
	if (!ok) {
		pon_error("no se pudo enlazar el programa de sombreadores");
		return -1;
	}
	g_loc_pos = glGetAttribLocation(g_program, "a_pos");
	g_loc_normal = glGetAttribLocation(g_program, "a_normal");
	g_loc_u = glGetAttribLocation(g_program, "a_u");
	g_loc_v = glGetAttribLocation(g_program, "a_v");
	g_loc_mvp = glGetUniformLocation(g_program, "u_mvp");
	g_loc_model = glGetUniformLocation(g_program, "u_model");
	g_loc_light = glGetUniformLocation(g_program, "u_light");
	g_loc_ambient = glGetUniformLocation(g_program, "u_ambient");
	g_loc_diffuse = glGetUniformLocation(g_program, "u_diffuse");
	g_loc_lejos = glGetUniformLocation(g_program, "u_lejos");
	g_loc_uv_scale = glGetUniformLocation(g_program, "u_uv_scale");
	g_loc_tex = glGetUniformLocation(g_program, "u_tex");
	g_loc_color = glGetUniformLocation(g_program, "u_color");
	g_loc_use_tex = glGetUniformLocation(g_program, "u_use_tex");
	g_loc_alpha = glGetUniformLocation(g_program, "u_alpha");
	g_loc_alpha_test = glGetUniformLocation(g_program, "u_alpha_test");
	g_loc_cobertura = glGetUniformLocation(g_program, "u_cobertura");
	return 0;
}

/* Las matrices del motor van por filas; GL las quiere por columnas. */
static void transpone(const ee_mat4 *m, float out[16])
{
	int f, c;

	for (f = 0; f < 4; f++)
		for (c = 0; c < 4; c++)
			out[c * 4 + f] = m->m[f * 4 + c];
}

/* ------------------------------------------------------- recursos de la GPU */

static unsigned cubo_de(const void *clave)
{
	size_t v = (size_t)clave;

	return (unsigned)((v >> 4) ^ (v >> 12)) % EE_GLES_CUBOS;
}

static recurso *busca_recurso(const void *clave, int es_malla)
{
	recurso *r;

	for (r = g_cubos[cubo_de(clave)]; r; r = r->siguiente)
		if (r->clave == clave && r->es_malla == es_malla)
			return r;
	return NULL;
}

/* Borra lo que el recurso tenga en la GPU; el registro se conserva. */
static void vacia_recurso(recurso *r)
{
	if (r->subido && g_context != EGL_NO_CONTEXT) {
		if (r->es_malla) {
			glDeleteBuffers(1, &r->a);
			glDeleteBuffers(1, &r->b);
		} else {
			glDeleteTextures(1, &r->a);
		}
	}
	r->subido = 0;
	r->a = r->b = 0;
	r->tipo_indice = 0;
}

static int registra(const void *clave, int es_malla)
{
	recurso *r;
	unsigned c;

	if (!clave)
		return -1;
	if (busca_recurso(clave, es_malla))
		return 0;
	c = cubo_de(clave);
	r = ee_calloc(1, sizeof *r);
	r->clave = clave;
	r->es_malla = es_malla;
	r->siguiente = g_cubos[c];
	g_cubos[c] = r;
	return 0;
}

static void suelta(const void *clave, int es_malla)
{
	recurso **p;

	for (p = &g_cubos[cubo_de(clave)]; *p; p = &(*p)->siguiente)
		if ((*p)->clave == clave && (*p)->es_malla == es_malla) {
			recurso *r = *p;

			*p = r->siguiente;
			vacia_recurso(r);
			free(r);
			return;
		}
}

int ee_gles_retain_mesh(const ee_cem *mesh)
{
	return registra(mesh, 1);
}

int ee_gles_retain_texture(const ee_image *tex)
{
	return registra(tex, 0);
}

void ee_gles_release_mesh(const ee_cem *mesh)
{
	suelta(mesh, 1);
}

void ee_gles_release_texture(const ee_image *tex)
{
	suelta(tex, 0);
}

void ee_gles_release_all(void)
{
	int i;

	for (i = 0; i < EE_GLES_CUBOS; i++)
		while (g_cubos[i]) {
			recurso *r = g_cubos[i];

			g_cubos[i] = r->siguiente;
			vacia_recurso(r);
			free(r);
		}
}

/* Sube vertices e indices. Con 65536 vertices o menos los indices van en 16
 * bits, que es lo que garantiza ES 2.0 y ocupa la mitad. */
static int sube_malla(recurso *r, const ee_cem_vertex *verts, size_t n_total,
		uint32_t n_verts, const uint32_t *idx, size_t n_idx, GLenum uso)
{
	size_t i, bytes_v = n_total * sizeof *verts, bytes_i = 0;

	for (i = 0; i < n_idx; i++)
		if (idx[i] >= n_verts) {
			pon_error("la malla tiene indices fuera de rango");
			return -1;
		}
	r->tipo_indice = n_verts <= 65536u ? GL_UNSIGNED_SHORT :
		(g_indices_32 ? GL_UNSIGNED_INT : 0);
	glGenBuffers(1, &r->a);
	glGenBuffers(1, &r->b);
	r->subido = 1;
	if (r->tipo_indice) {
		glBindBuffer(GL_ARRAY_BUFFER, r->a);
		glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)bytes_v, verts, uso);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, r->b);
		if (r->tipo_indice == GL_UNSIGNED_SHORT) {
			GLushort *cortos = ee_malloc((n_idx ? n_idx : 1) * sizeof *cortos);

			for (i = 0; i < n_idx; i++)
				cortos[i] = (GLushort)idx[i];
			bytes_i = n_idx * sizeof *cortos;
			glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)bytes_i, cortos, uso);
			free(cortos);
		} else {
			bytes_i = n_idx * sizeof *idx;
			glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)bytes_i, idx, uso);
		}
		g_stats.mesh_uploads++;
		g_stats.bytes += bytes_v + bytes_i;
	}
	if (errores_gl("la subida de una malla") != 0) {
		vacia_recurso(r);
		return -1;
	}
	return 0;
}

static int es_potencia_2(int n)
{
	return n > 0 && (n & (n - 1)) == 0;
}

/* Cambia el tamano con filtro bilineal que da la vuelta en los bordes. */
static unsigned char *redimensiona(const unsigned char *px, int w, int h, int nw, int nh)
{
	unsigned char *out = ee_malloc((size_t)nw * nh * 4);
	int x, y, k;

	for (y = 0; y < nh; y++) {
		float fy = ((float)y + 0.5f) * (float)h / (float)nh - 0.5f;
		int y0 = (int)floorf(fy);
		float wy = fy - (float)y0;
		const unsigned char *f0 = px + (size_t)((y0 + h) % h) * w * 4;
		const unsigned char *f1 = px + (size_t)((y0 + 1) % h) * w * 4;

		for (x = 0; x < nw; x++) {
			float fx = ((float)x + 0.5f) * (float)w / (float)nw - 0.5f;
			int x0 = (int)floorf(fx);
			float wx = fx - (float)x0;
			int xa = (x0 + w) % w, xb = (x0 + 1) % w;

			for (k = 0; k < 4; k++) {
				float a = f0[xa * 4 + k] + (f0[xb * 4 + k] - f0[xa * 4 + k]) * wx;
				float b = f1[xa * 4 + k] + (f1[xb * 4 + k] - f1[xa * 4 + k]) * wx;

				out[((size_t)y * nw + x) * 4 + k] =
					(unsigned char)(a + (b - a) * wy + 0.5f);
			}
		}
	}
	return out;
}

static void sube_nivel(int nivel, int w, int h, const unsigned char *px)
{
	glTexImage2D(GL_TEXTURE_2D, nivel, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
	g_stats.bytes += (unsigned long long)w * (unsigned)h * 4u;
}

/* Mipmaps calculados por el motor (src/mips.c) y no con glGenerateMipmap, que
 * no conserva la cobertura de las texturas de recorte. */
static void sube_mipmaps(const unsigned char *px, int w, int h)
{
	ee_image img;
	int i;

	ee_image_init(&img);
	img.px = (unsigned char *)px; /* prestado: solo se lee */
	img.width = w;
	img.height = h;
	ee_image_build_mips(&img);
	for (i = 1; i <= img.n_mips; i++) {
		int nw, nh;
		const unsigned char *nivel = ee_image_level(&img, i, &nw, &nh);

		sube_nivel(i, nw, nh, nivel);
	}
	free(img.mips);
}

/* Sube una textura. ES 2.0 basico no repite las que no son potencia de 2, asi
 * que sin la extension se llevan a la potencia superior. */
static int sube_textura(recurso *r, const ee_image *img)
{
	const unsigned char *px = img->px;
	unsigned char *propia = NULL;
	int w = img->width, h = img->height, nw = w, nh = h;

	if (!px || w <= 0 || h <= 0) {
		pon_error("textura vacia");
		return -1;
	}
	if (!g_npot && (!es_potencia_2(w) || !es_potencia_2(h))) {
		for (nw = 1; nw < w; nw *= 2)
			;
		for (nh = 1; nh < h; nh *= 2)
			;
	}
	while (nw > g_max_textura)
		nw /= 2;
	while (nh > g_max_textura)
		nh /= 2;
	if (nw != w || nh != h) {
		propia = redimensiona(px, w, h, nw, nh);
		px = propia;
	}
	glGenTextures(1, &r->a);
	r->subido = 1;
	glBindTexture(GL_TEXTURE_2D, r->a);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
	if (g_activas.anisotropy > 1)
		glTexParameterf(GL_TEXTURE_2D, EE_GL_TEXTURE_MAX_ANISOTROPY,
			(GLfloat)g_activas.anisotropy);
	sube_nivel(0, nw, nh, px);
	if (g_activas.mipmaps)
		sube_mipmaps(px, nw, nh);
	free(propia);
	g_stats.texture_uploads++;
	if (errores_gl("la subida de una textura") != 0) {
		vacia_recurso(r);
		return -1;
	}
	return 0;
}

/* ---------------------------------------------------------------- contexto */

int ee_gles_available(void)
{
	return 1;
}

const char *ee_gles_error(void)
{
	return g_error;
}

void ee_gles_set_options(const ee_gles_options *o)
{
	if (o)
		g_pedidas = *o;
	else
		memset(&g_pedidas, 0, sizeof g_pedidas);
}

void ee_gles_get_options(ee_gles_options *o)
{
	if (o)
		*o = g_activas;
}

void ee_gles_get_stats(ee_gles_stats *s)
{
	if (s)
		*s = g_stats;
}

void ee_gles_reset_stats(void)
{
	memset(&g_stats, 0, sizeof g_stats);
}

/* Configuracion con 8 bits por canal y, por orden de preferencia, las muestras
 * pedidas (o menos) y 24 bits de profundidad (o 16). */
static int elige_config(EGLConfig *cfg, int muestras)
{
	static const int profundidades[2] = { 24, 16 };
	int p;

	for (; ; muestras /= 2) {
		if (muestras < 2)
			muestras = 0;
		for (p = 0; p < 2; p++) {
			EGLint attr[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE,
				EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
				EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE,
				profundidades[p], EGL_SAMPLE_BUFFERS, muestras ? 1 : 0,
				EGL_SAMPLES, muestras, EGL_NONE };
			EGLint n = 0;

			if (eglChooseConfig(g_display, attr, cfg, 1, &n) && n > 0)
				return 0;
		}
		if (!muestras)
			return -1;
	}
}

int ee_gles_init(int width, int height)
{
	EGLint maj = 0, min = 0, muestras = 0, ancho = 0, alto = 0;
	EGLConfig cfg;
	EGLint pb_attr[] = { EGL_WIDTH, width, EGL_HEIGHT, height, EGL_NONE };
	EGLint ctx_attr[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };

	if (width <= 0 || height <= 0) {
		pon_error("tamano de imagen no valido");
		return -1;
	}
	ee_gles_shutdown();
	g_error[0] = '\0';

	g_display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
	if (g_display == EGL_NO_DISPLAY) {
		pon_error("EGL no ofrece display");
		return -1;
	}
	if (!eglInitialize(g_display, &maj, &min)) {
		pon_error("no se pudo iniciar EGL");
		g_display = EGL_NO_DISPLAY;
		return -1;
	}
	if (!eglBindAPI(EGL_OPENGL_ES_API)) {
		pon_error("no se pudo activar la API de OpenGL ES");
		ee_gles_shutdown();
		return -1;
	}
	if (elige_config(&cfg, g_pedidas.samples) != 0) {
		pon_error("no hay configuracion con pbuffer y OpenGL ES 2.0");
		ee_gles_shutdown();
		return -1;
	}
	g_surface = eglCreatePbufferSurface(g_display, cfg, pb_attr);
	if (g_surface == EGL_NO_SURFACE) {
		pon_error("no se pudo crear la superficie pbuffer");
		ee_gles_shutdown();
		return -1;
	}
	g_context = eglCreateContext(g_display, cfg, EGL_NO_CONTEXT, ctx_attr);
	if (g_context == EGL_NO_CONTEXT) {
		pon_error("no se pudo crear el contexto de OpenGL ES 2.0");
		ee_gles_shutdown();
		return -1;
	}
	if (!eglMakeCurrent(g_display, g_surface, g_surface, g_context)) {
		pon_error("no se pudo activar el contexto");
		ee_gles_shutdown();
		return -1;
	}
	eglQuerySurface(g_display, g_surface, EGL_WIDTH, &ancho);
	eglQuerySurface(g_display, g_surface, EGL_HEIGHT, &alto);
	if (ancho != width || alto != height) {
		pon_error("la superficie no tiene el tamano pedido");
		ee_gles_shutdown();
		return -1;
	}
	g_width = width;
	g_height = height;

	/* lo que ofrece la maquina */
	g_max_textura = 64;
	glGetIntegerv(GL_MAX_TEXTURE_SIZE, &g_max_textura);
	g_indices_32 = !g_pedidas.solo_basico && hay_extension("GL_OES_element_index_uint");
	g_npot = !g_pedidas.solo_basico && hay_extension("GL_OES_texture_npot");
	g_derivadas = !g_pedidas.solo_basico && hay_extension("GL_OES_standard_derivatives");
	g_activas = g_pedidas;
	eglGetConfigAttrib(g_display, cfg, EGL_SAMPLES, &muestras);
	g_activas.samples = muestras;
	if (g_activas.anisotropy > 1 && !g_pedidas.solo_basico &&
		hay_extension("GL_EXT_texture_filter_anisotropic")) {
		GLfloat maximo = 1.0f;

		glGetFloatv(EE_GL_MAX_TEXTURE_MAX_ANISOTROPY, &maximo);
		if ((float)g_activas.anisotropy > maximo)
			g_activas.anisotropy = (int)maximo;
	} else {
		g_activas.anisotropy = 0;
	}

	if (crea_programa() != 0) {
		ee_gles_shutdown();
		return -1;
	}
	ee_gles_reset_stats();
	glViewport(0, 0, width, height);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
	glDisable(GL_DITHER);
	if (errores_gl("el arranque") != 0) {
		ee_gles_shutdown();
		return -1;
	}
	return 0;
}

void ee_gles_shutdown(void)
{
	if (g_context != EGL_NO_CONTEXT) {
		int i;
		recurso *r;

		/* los registros se conservan: se vuelven a subir en otro contexto */
		for (i = 0; i < EE_GLES_CUBOS; i++)
			for (r = g_cubos[i]; r; r = r->siguiente)
				vacia_recurso(r);
		if (g_program)
			glDeleteProgram(g_program);
		g_program = 0;
		eglMakeCurrent(g_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
		eglDestroyContext(g_display, g_context);
		g_context = EGL_NO_CONTEXT;
	}
	if (g_surface != EGL_NO_SURFACE) {
		eglDestroySurface(g_display, g_surface);
		g_surface = EGL_NO_SURFACE;
	}
	if (g_display != EGL_NO_DISPLAY) {
		eglTerminate(g_display);
		g_display = EGL_NO_DISPLAY;
	}
	g_width = g_height = 0;
	memset(&g_activas, 0, sizeof g_activas);
}

int ee_gles_width(void)
{
	return g_width;
}

int ee_gles_height(void)
{
	return g_height;
}

void ee_gles_clear(unsigned char r, unsigned char g, unsigned char b)
{
	if (g_context == EGL_NO_CONTEXT)
		return;
	glDepthMask(GL_TRUE);
	glClearColor(r / 255.0f, g / 255.0f, b / 255.0f, 1.0f);
	glClearDepthf(1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

/* ------------------------------------------------------------------ dibujo */

static void pon_estado(const ee_draw *d, int con_textura)
{
	int cobertura_msaa = con_textura && d->alpha_test && d->blend == EE_BLEND_OPAQUE &&
		g_activas.samples > 0 && g_derivadas;

	glEnable(GL_DEPTH_TEST);
	glDepthFunc(GL_LESS);
	switch (d->cull) {
	case EE_CULL_BACK:
		glEnable(GL_CULL_FACE);
		glCullFace(GL_BACK);
		break;
	case EE_CULL_FRONT:
		glEnable(GL_CULL_FACE);
		glCullFace(GL_FRONT);
		break;
	default:
		glDisable(GL_CULL_FACE);
		break;
	}
	switch (d->blend) {
	case EE_BLEND_ALPHA:
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		break;
	case EE_BLEND_ADD:
		glEnable(GL_BLEND);
		glBlendFunc(GL_ONE, GL_ONE);
		break;
	default:
		glDisable(GL_BLEND);
		break;
	}
	if (cobertura_msaa)
		glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
	else
		glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
	glUniform1f(g_loc_cobertura, cobertura_msaa ? 1.0f : 0.0f);
	glUniform1f(g_loc_use_tex, con_textura ? 1.0f : 0.0f);
	glUniform1f(g_loc_alpha, d->blend == EE_BLEND_ALPHA ? 1.0f : 0.0f);
	glUniform1f(g_loc_alpha_test, d->alpha_test ? 1.0f : 0.0f);
}

/* Atributos del bufer de vertices enlazado, a partir del vertice `primero`. */
static void pon_atributos(const ee_draw *d, size_t primero, int con_textura)
{
	const GLsizei paso = (GLsizei)sizeof(ee_cem_vertex);
	size_t base = primero * sizeof(ee_cem_vertex);

	glVertexAttribPointer((GLuint)g_loc_pos, 3, GL_FLOAT, GL_FALSE, paso,
		(const void *)base);
	glVertexAttribPointer((GLuint)g_loc_normal, 3, GL_FLOAT, GL_FALSE, paso,
		(const void *)(base + 3 * sizeof(float)));
	glVertexAttribPointer((GLuint)g_loc_u, 1, GL_FLOAT, GL_FALSE, paso,
		(const void *)(base + (size_t)(con_textura ? d->uv_a : 0) * sizeof(float)));
	glVertexAttribPointer((GLuint)g_loc_v, 1, GL_FLOAT, GL_FALSE, paso,
		(const void *)(base + (size_t)(con_textura ? d->uv_b : 0) * sizeof(float)));
}

static void lanza_triangulos(const recurso *malla, size_t primer_indice, uint32_t n_tris)
{
	if (malla->tipo_indice)
		glDrawElements(GL_TRIANGLES, (GLsizei)(n_tris * 3), malla->tipo_indice,
			(const void *)(primer_indice *
				(malla->tipo_indice == GL_UNSIGNED_SHORT ? 2u : 4u)));
	else
		glDrawArrays(GL_TRIANGLES, (GLint)primer_indice, (GLsizei)(n_tris * 3));
	g_stats.draws++;
}

static void pon_color(const unsigned char *color, int blanco)
{
	if (blanco)
		glUniform3f(g_loc_color, 1.0f, 1.0f, 1.0f);
	else
		glUniform3f(g_loc_color, color[0] / 255.0f, color[1] / 255.0f, color[2] / 255.0f);
}

/* Los `n_main` primeros con el color base y el resto con el de jugador. */
static void dibuja_partes(const ee_draw *d, const recurso *malla, size_t primero,
		uint32_t n_main, uint32_t n_all, int con_textura)
{
	if (n_main) {
		pon_color(d->color, con_textura);
		lanza_triangulos(malla, primero, n_main);
	}
	if (n_all > n_main) {
		pon_color(d->tint, 0);
		lanza_triangulos(malla, primero + (size_t)n_main * 3, n_all - n_main);
	}
}

/* Cuanto se alejan las caras traseras, en unidades de mundo: una fraccion del
 * tamano de la malla. Las dos caras de una vela no siempre estan trianguladas
 * igual, y la trasera puede sobresalir un poco por delante de la otra. */
static float separacion_trasera(const ee_draw *d)
{
	const float *m = d->model.m;

	return EE_GLES_SEPARACION * d->mesh->radius *
		sqrtf(m[0] * m[0] + m[4] * m[4] + m[8] * m[8]);
}

/* Dibuja un tramo de triangulos: los `n_main` primeros con el color base y el
 * resto con el de jugador si `tint_extra` (igual que en render.c). */
static int dibuja_tramo(const ee_draw *d, const recurso *fija, const ee_cem_vertex *verts,
		const uint32_t *idx, uint32_t n_main, uint32_t n_all, int tint_extra,
		int con_textura, const ee_mat4 *proj)
{
	const ee_cem *mesh = d->mesh;
	recurso temporal;
	const recurso *malla = fija;
	size_t primero = 0;

	if (n_main > n_all)
		n_main = n_all;
	memset(&temporal, 0, sizeof temporal);
	temporal.es_malla = 1;
	if (!fija) {
		/* de usar y tirar: solo este fotograma y estos triangulos */
		if (sube_malla(&temporal, verts, mesh->n_verts, mesh->n_verts, idx,
			(size_t)n_all * 3, GL_STREAM_DRAW) != 0)
			return 0;
		malla = &temporal;
	} else {
		primero = (size_t)(idx - mesh->indices);
	}
	if (malla->tipo_indice) {
		glBindBuffer(GL_ARRAY_BUFFER, malla->a);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, malla->b);
		pon_atributos(d, fija && mesh->frames ? (size_t)(verts - mesh->frames) : 0,
			con_textura);
	} else {
		/* mas vertices de los que caben en 16 bits y sin indices de 32: se
		 * expanden los triangulos de este tramo */
		size_t n = (size_t)n_all * 3, k;
		ee_cem_vertex *sueltos = ee_malloc(n * sizeof *sueltos);

		for (k = 0; k < n; k++)
			sueltos[k] = verts[idx[k]];
		glBindBuffer(GL_ARRAY_BUFFER, malla->a);
		glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(n * sizeof *sueltos), sueltos,
			GL_STREAM_DRAW);
		g_stats.mesh_uploads++;
		g_stats.bytes += n * sizeof *sueltos;
		free(sueltos);
		pon_atributos(d, 0, con_textura);
		primero = 0;
	}
	if (!tint_extra)
		n_main = n_all;
	if (g_activas.caras_frontales && d->cull == EE_CULL_NONE &&
		d->blend == EE_BLEND_OPAQUE) {
		glEnable(GL_CULL_FACE);
		glCullFace(GL_BACK);
		dibuja_partes(d, malla, primero, n_main, n_all, con_textura);
		glCullFace(GL_FRONT);
		glUniform3f(g_loc_lejos, proj->m[10], proj->m[11], separacion_trasera(d));
		dibuja_partes(d, malla, primero, n_main, n_all, con_textura);
		glUniform3f(g_loc_lejos, 0.0f, 0.0f, 0.0f);
		glDisable(GL_CULL_FACE);
	} else {
		dibuja_partes(d, malla, primero, n_main, n_all, con_textura);
	}
	g_stats.triangles += n_all;
	vacia_recurso(&temporal);
	return (int)n_all;
}

int ee_gles_draw(const ee_draw *d, const ee_camera *cam)
{
	const ee_cem *mesh;
	const uint32_t *idx;
	const ee_cem_vertex *verts;
	recurso *malla, *textura = NULL;
	recurso tex_temporal;
	uint32_t n_main = 0, n_all = 0;
	int lod, con_textura, dibujados = 0;
	float light[3], ambient = 0.0f, diffuse = 0.0f, matriz[16];
	ee_mat4 view, proj, mv, mvp;

	if (g_context == EGL_NO_CONTEXT || !d || !d->mesh || !cam)
		return 0;
	mesh = d->mesh;
	if (!mesh->has_mesh || !mesh->verts || !mesh->indices || mesh->n_lods == 0)
		return 0;
	lod = d->lod < 0 ? 0 : d->lod;
	if ((uint32_t)lod >= mesh->n_lods)
		lod = 0;
	verts = ee_cem_frame_verts(mesh, d->frame);
	if (!verts)
		verts = mesh->verts;

	malla = busca_recurso(mesh, 1);
	if (malla && !malla->subido) {
		size_t bloques = mesh->frames && mesh->n_frames > 0 ? (size_t)mesh->n_frames : 1;

		if (sube_malla(malla, mesh->frames ? mesh->frames : mesh->verts,
			bloques * mesh->n_verts, mesh->n_verts, mesh->indices, mesh->n_indices,
			GL_STATIC_DRAW) != 0)
			return 0;
	}

	con_textura = d->tex && d->tex->px && d->uv_a >= 0 && d->uv_b >= 0 &&
		d->uv_a < EE_CEM_FLOATS && d->uv_b < EE_CEM_FLOATS;
	memset(&tex_temporal, 0, sizeof tex_temporal);
	if (con_textura) {
		int bilineal = ee_render_get_filter();

		textura = busca_recurso(d->tex, 0);
		if (!textura)
			textura = &tex_temporal;
		glActiveTexture(GL_TEXTURE0);
		if (!textura->subido && sube_textura(textura, d->tex) != 0)
			return 0;
		glBindTexture(GL_TEXTURE_2D, textura->a);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, g_activas.mipmaps ?
			GL_LINEAR_MIPMAP_LINEAR : (bilineal ? GL_LINEAR : GL_NEAREST));
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
			bilineal ? GL_LINEAR : GL_NEAREST);
	}

	ee_view_matrix(cam, &view);
	ee_proj_matrix(cam, (float)g_width / (float)g_height, &proj);
	ee_mat4_mul(&mv, &view, &d->model);
	ee_mat4_mul(&mvp, &proj, &mv);
	glUseProgram(g_program);
	transpone(&mvp, matriz);
	glUniformMatrix4fv(g_loc_mvp, 1, GL_FALSE, matriz);
	transpone(&d->model, matriz);
	glUniformMatrix4fv(g_loc_model, 1, GL_FALSE, matriz);
	ee_render_get_light(light, &ambient, &diffuse);
	glUniform3f(g_loc_light, light[0], light[1], light[2]);
	glUniform1f(g_loc_ambient, ambient);
	glUniform1f(g_loc_diffuse, diffuse);
	glUniform2f(g_loc_uv_scale, d->uv_scale_x > 0.0f ? d->uv_scale_x : 1.0f,
		d->uv_scale_y > 0.0f ? d->uv_scale_y : 1.0f);
	glUniform1i(g_loc_tex, 0);
	glUniform3f(g_loc_lejos, 0.0f, 0.0f, 0.0f);
	pon_estado(d, con_textura);

	glEnableVertexAttribArray((GLuint)g_loc_pos);
	glEnableVertexAttribArray((GLuint)g_loc_normal);
	glEnableVertexAttribArray((GLuint)g_loc_u);
	glEnableVertexAttribArray((GLuint)g_loc_v);
	if (mesh->n_materials > 0) {
		/* un material, o todos si el indice no senala ninguno */
		int i, desde = 0, hasta = mesh->n_materials;

		if (d->material >= 0 && d->material < mesh->n_materials) {
			desde = d->material;
			hasta = desde + 1;
		}
		for (i = desde; i < hasta; i++) {
			idx = ee_cem_lod_material(mesh, lod, i, &n_main, &n_all);
			if (idx && n_all)
				dibujados += dibuja_tramo(d, malla, verts, idx, n_main, n_all,
					d->tint_extra && mesh->materials[i].player_color, con_textura,
					&proj);
		}
	} else {
		idx = ee_cem_lod(mesh, lod, &n_main, &n_all);
		if (idx && n_all)
			dibujados = dibuja_tramo(d, malla, verts, idx, n_main, n_all,
				d->tint_extra, con_textura, &proj);
	}
	vacia_recurso(&tex_temporal);
	return dibujados;
}

int ee_gles_read(unsigned char *rgba)
{
	size_t fila;
	unsigned char *tmp;
	int y;

	if (!rgba || g_context == EGL_NO_CONTEXT)
		return -1;
	fila = (size_t)g_width * 4;
	tmp = ee_malloc(fila * (size_t)g_height);
	glPixelStorei(GL_PACK_ALIGNMENT, 4);
	glReadPixels(0, 0, g_width, g_height, GL_RGBA, GL_UNSIGNED_BYTE, tmp);
	if (errores_gl("el dibujo o la lectura") != 0) {
		free(tmp);
		return -1;
	}
	/* GL devuelve la fila inferior primero; la imagen del motor va de arriba abajo */
	for (y = 0; y < g_height; y++)
		memcpy(rgba + (size_t)y * fila, tmp + (size_t)(g_height - 1 - y) * fila, fila);
	free(tmp);
	for (y = 0; y < g_width * g_height; y++)
		rgba[(size_t)y * 4 + 3] = 255;
	return 0;
}

const char *ee_gles_renderer(void)
{
	const char *r;

	if (g_context == EGL_NO_CONTEXT)
		return "";
	r = (const char *)glGetString(GL_RENDERER);
	return r ? r : "";
}

#else /* sin EE_HAVE_GLES: el backend no se compila */

int ee_gles_available(void)
{
	return 0;
}

const char *ee_gles_error(void)
{
	return "backend GLES no compilado (usa make GLES=1)";
}

void ee_gles_set_options(const ee_gles_options *o)
{
	(void)o;
}

void ee_gles_get_options(ee_gles_options *o)
{
	if (o)
		memset(o, 0, sizeof *o);
}

int ee_gles_retain_mesh(const ee_cem *mesh)
{
	(void)mesh;
	return -1;
}

int ee_gles_retain_texture(const ee_image *tex)
{
	(void)tex;
	return -1;
}

void ee_gles_release_mesh(const ee_cem *mesh)
{
	(void)mesh;
}

void ee_gles_release_texture(const ee_image *tex)
{
	(void)tex;
}

void ee_gles_release_all(void)
{
}

void ee_gles_get_stats(ee_gles_stats *s)
{
	if (s)
		memset(s, 0, sizeof *s);
}

void ee_gles_reset_stats(void)
{
}

int ee_gles_init(int width, int height)
{
	(void)width;
	(void)height;
	return -1;
}

void ee_gles_shutdown(void)
{
}

int ee_gles_width(void)
{
	return 0;
}

int ee_gles_height(void)
{
	return 0;
}

void ee_gles_clear(unsigned char r, unsigned char g, unsigned char b)
{
	(void)r;
	(void)g;
	(void)b;
}

int ee_gles_draw(const ee_draw *d, const ee_camera *cam)
{
	(void)d;
	(void)cam;
	return 0;
}

int ee_gles_read(unsigned char *rgba)
{
	(void)rgba;
	return -1;
}

const char *ee_gles_renderer(void)
{
	return "";
}

#endif /* EE_HAVE_GLES */
