/* SPDX-License-Identifier: GPL-3.0-only */
/* Dibujo de la partida con la GPU: OpenGL ES 2.0 u OpenGL 2.1. */
#include "ee/gpu.h"
#include "ee/ee.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- OpenGL */

/* Lo poco que se usa, declarado aqui para no depender de las cabeceras del sistema. */
#ifdef _WIN32
#define LLAMADA __stdcall
#else
#define LLAMADA
#endif

enum {
	GL_TRIANGLES = 0x0004, GL_SRC_ALPHA = 0x0302, GL_ONE = 1, GL_ONE_MINUS_SRC_ALPHA = 0x0303,
	GL_LESS = 0x0201, GL_LEQUAL = 0x0203, GL_BACK = 0x0405, GL_CULL_FACE = 0x0B44,
	GL_DEPTH_TEST = 0x0B71, GL_DITHER = 0x0BD0, GL_BLEND = 0x0BE2, GL_SCISSOR_TEST = 0x0C11,
	GL_UNPACK_ALIGNMENT = 0x0CF5, GL_PACK_ALIGNMENT = 0x0D05, GL_TEXTURE_2D = 0x0DE1,
	GL_BYTE = 0x1400, GL_UNSIGNED_BYTE = 0x1401, GL_UNSIGNED_SHORT = 0x1403, GL_FLOAT = 0x1406,
	GL_LUMINANCE = 0x1909, GL_RGBA = 0x1908, GL_RENDERER = 0x1F01, GL_VERSION = 0x1F02,
	GL_EXTENSIONS = 0x1F03, GL_NEAREST = 0x2600, GL_LINEAR = 0x2601,
	GL_LINEAR_MIPMAP_LINEAR = 0x2703, GL_TEXTURE_MAG_FILTER = 0x2800,
	GL_TEXTURE_MIN_FILTER = 0x2801, GL_TEXTURE_WRAP_S = 0x2802, GL_TEXTURE_WRAP_T = 0x2803,
	GL_REPEAT = 0x2901, GL_CLAMP_TO_EDGE = 0x812F, GL_DEPTH_COMPONENT16 = 0x81A5,
	GL_TEXTURE0 = 0x84C0, GL_TEXTURE_MAX_ANISOTROPY = 0x84FE, GL_MAX_ANISOTROPY = 0x84FF,
	GL_MULTISAMPLE = 0x809D, GL_SAMPLE_ALPHA_TO_COVERAGE = 0x809E, GL_SAMPLES = 0x80A9,
	GL_MAX_TEXTURE_IMAGE_UNITS = 0x8872, GL_ARRAY_BUFFER = 0x8892,
	GL_ELEMENT_ARRAY_BUFFER = 0x8893, GL_STREAM_DRAW = 0x88E0, GL_STATIC_DRAW = 0x88E4,
	GL_FRAGMENT_SHADER = 0x8B30, GL_VERTEX_SHADER = 0x8B31, GL_COMPILE_STATUS = 0x8B81,
	GL_LINK_STATUS = 0x8B82, GL_FRAMEBUFFER_COMPLETE = 0x8CD5, GL_COLOR_ATTACHMENT0 = 0x8CE0,
	GL_DEPTH_ATTACHMENT = 0x8D00, GL_FRAMEBUFFER = 0x8D40, GL_RENDERBUFFER = 0x8D41,
	GL_COLOR_BUFFER_BIT = 0x4000, GL_DEPTH_BUFFER_BIT = 0x0100
};

/* tipo de vuelta, nombre sin "gl" y argumentos */
#define FUNCIONES \
	F(void, ActiveTexture, (unsigned)) \
	F(void, AttachShader, (unsigned, unsigned)) \
	F(void, BindAttribLocation, (unsigned, unsigned, const char *)) \
	F(void, BindBuffer, (unsigned, unsigned)) \
	F(void, BindFramebuffer, (unsigned, unsigned)) \
	F(void, BindRenderbuffer, (unsigned, unsigned)) \
	F(void, BindTexture, (unsigned, unsigned)) \
	F(void, BlendFunc, (unsigned, unsigned)) \
	F(void, BufferData, (unsigned, ptrdiff_t, const void *, unsigned)) \
	F(unsigned, CheckFramebufferStatus, (unsigned)) \
	F(void, Clear, (unsigned)) \
	F(void, ClearColor, (float, float, float, float)) \
	F(void, ColorMask, (unsigned char, unsigned char, unsigned char, unsigned char)) \
	F(void, CompileShader, (unsigned)) \
	F(unsigned, CreateProgram, (void)) \
	F(unsigned, CreateShader, (unsigned)) \
	F(void, CullFace, (unsigned)) \
	F(void, DeleteBuffers, (int, const unsigned *)) \
	F(void, DeleteFramebuffers, (int, const unsigned *)) \
	F(void, DeleteProgram, (unsigned)) \
	F(void, DeleteRenderbuffers, (int, const unsigned *)) \
	F(void, DeleteShader, (unsigned)) \
	F(void, DeleteTextures, (int, const unsigned *)) \
	F(void, DepthFunc, (unsigned)) \
	F(void, DepthMask, (unsigned char)) \
	F(void, Disable, (unsigned)) \
	F(void, DisableVertexAttribArray, (unsigned)) \
	F(void, DrawArrays, (unsigned, int, int)) \
	F(void, DrawElements, (unsigned, int, unsigned, const void *)) \
	F(void, Enable, (unsigned)) \
	F(void, EnableVertexAttribArray, (unsigned)) \
	F(void, Finish, (void)) \
	F(void, FramebufferRenderbuffer, (unsigned, unsigned, unsigned, unsigned)) \
	F(void, FramebufferTexture2D, (unsigned, unsigned, unsigned, unsigned, int)) \
	F(void, GenBuffers, (int, unsigned *)) \
	F(void, GenFramebuffers, (int, unsigned *)) \
	F(void, GenRenderbuffers, (int, unsigned *)) \
	F(void, GenTextures, (int, unsigned *)) \
	F(unsigned, GetError, (void)) \
	F(void, GetFloatv, (unsigned, float *)) \
	F(void, GetIntegerv, (unsigned, int *)) \
	F(void, GetProgramInfoLog, (unsigned, int, int *, char *)) \
	F(void, GetProgramiv, (unsigned, unsigned, int *)) \
	F(void, GetShaderInfoLog, (unsigned, int, int *, char *)) \
	F(void, GetShaderiv, (unsigned, unsigned, int *)) \
	F(const unsigned char *, GetString, (unsigned)) \
	F(int, GetUniformLocation, (unsigned, const char *)) \
	F(void, LinkProgram, (unsigned)) \
	F(void, PixelStorei, (unsigned, int)) \
	F(void, ReadPixels, (int, int, int, int, unsigned, unsigned, void *)) \
	F(void, RenderbufferStorage, (unsigned, unsigned, int, int)) \
	F(void, ShaderSource, (unsigned, int, const char *const *, const int *)) \
	F(void, TexImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *)) \
	F(void, TexParameterf, (unsigned, unsigned, float)) \
	F(void, TexParameteri, (unsigned, unsigned, int)) \
	F(void, TexSubImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *)) \
	F(void, Uniform1f, (int, float)) \
	F(void, Uniform1fv, (int, int, const float *)) \
	F(void, Uniform1i, (int, int)) \
	F(void, Uniform1iv, (int, int, const int *)) \
	F(void, Uniform2f, (int, float, float)) \
	F(void, Uniform3fv, (int, int, const float *)) \
	F(void, Uniform4f, (int, float, float, float, float)) \
	F(void, UniformMatrix4fv, (int, int, unsigned char, const float *)) \
	F(void, UseProgram, (unsigned)) \
	F(void, VertexAttrib4fv, (unsigned, const float *)) \
	F(void, VertexAttribPointer, (unsigned, int, unsigned, unsigned char, int, const void *)) \
	F(void, Viewport, (int, int, int, int))

static struct {
#define F(vuelta, nombre, argumentos) vuelta (LLAMADA *nombre) argumentos;
	FUNCIONES
#undef F
	/* extensiones */
	void (LLAMADA *VertexAttribDivisor)(unsigned, unsigned);
	void (LLAMADA *DrawElementsInstanced)(unsigned, int, unsigned, const void *, int);
} gl;

/* C99 no deja convertir un puntero a datos en uno a funcion. */
static int pon_funcion(void *donde, ee_gpu_busca busca, const char *nombre, const char *sufijo)
{
	char completo[64];
	void *f;

	snprintf(completo, sizeof completo, "gl%s%s", nombre, sufijo);
	f = busca(completo);
	memcpy(donde, &f, sizeof f);
	return f != NULL;
}

/* ----------------------------------------------------------------- shaders */

/* Lo que comparten todos: la camara, el velo y la luz. En ES las cuentas de posicion van en
 * highp tambien en el fragmento; sin el, ee_gpu_abre da error al compilar. */
static const char *const comun_src =
	"uniform mat4 u_vista;\n"
	"uniform vec3 u_ojo;\n";

static const char *const niebla_src =
	"uniform sampler2D u_velo;\n"
	"uniform vec2 u_velo_escala;\n"
	"float velo(vec2 p) { return texture2D(u_velo, p * u_velo_escala).r; }\n";

static const char *const suelo_vs =
	"attribute vec3 a_pos;\n"
	"attribute vec2 a_luz;\n"
	"attribute vec4 a_peso0;\n"
	"attribute vec4 a_peso1;\n"
	"uniform vec2 u_origen;\n" /* multiplo de 16 celdas, para no perder precision */
	"varying vec3 v_pos;\n"
	"varying vec2 v_uv;\n"
	"varying float v_luz;\n"
	"varying vec4 v_peso0;\n"
	"varying vec2 v_peso1;\n"
	"void main() {\n"
	"	vec2 q = a_pos.xy - u_origen;\n"
	"	v_pos = a_pos;\n"
	"	v_uv = vec2(q.x - q.y + 0.5, 0.5 - q.x - q.y);\n"
	"	v_luz = a_luz.x * 2.0;\n"
	"	v_peso0 = a_peso0;\n"
	"	v_peso1 = a_peso1.xy;\n"
	"	gl_Position = u_vista * vec4(a_pos, 1.0);\n"
	"}\n";

/* Las mismas cuentas que src/suelo.c, src/sombras.c y tools/ee-play-niebla.c. CAPAS es 0 en la
 * vista lejana. */
static const char *const suelo_fs =
	"varying vec3 v_pos;\n"
	"varying vec2 v_uv;\n"
	"varying float v_luz;\n"
	"varying vec4 v_peso0;\n"
	"varying vec2 v_peso1;\n"
	"uniform sampler2D u_agua;\n"
	"uniform float u_hay_agua;\n"
	"uniform sampler2D u_sombra;\n"
	"uniform vec4 u_sombra_mapa;\n"  /* x0, y0, 1 / texel, y si hay */
	"uniform vec4 u_sombra_corre;\n" /* corre_x, corre_y, 1 / ancho, 1 / alto */
	"uniform vec2 u_sombra_lado;\n"
	"#if CAPAS > 0\n"
	"uniform sampler2D u_capa[CAPAS];\n"
	"uniform float u_celdas[CAPAS];\n"
	"uniform float u_brillo[CAPAS];\n"
	"vec4 capa(sampler2D t, float celdas, float brillo, float peso) {\n"
	"	vec3 c = texture2D(t, v_uv / celdas).rgb;\n"
	"	float br = clamp(dot(c, vec3(76.7, 149.4, 28.9)) - brillo, -90.0, 90.0);\n"
	"	return vec4(c, peso > 0.002 ? peso * (1.0 + 0.007 * br) : 0.0);\n"
	"}\n"
	"#endif\n"
	"float alto(vec2 q) {\n"
	"	return dot(texture2D(u_sombra, (q + 0.5) * u_sombra_corre.zw).rgb,\n"
	"		vec3(1.0, 1.0 / 255.0, 1.0 / 65025.0));\n"
	"}\n"
	"float tapado(vec2 p, float z) {\n"
	"	vec2 u = (p - z * u_sombra_corre.xy - u_sombra_mapa.xy) * u_sombra_mapa.z, q, f;\n"
	"	vec3 px, py;\n"
	"	float h = (z + 0.02 + 32.0) / 256.0;\n"
	"	if (u.x < 2.0 || u.y < 2.0 || u.x >= u_sombra_lado.x || u.y >= u_sombra_lado.y)\n"
	"		return 0.0;\n"
	"	q = floor(u);\n"
	"	f = u - 0.5 - q;\n"
	"	px = vec3(0.5 - f.x, 1.0, 0.5 + f.x);\n"
	"	py = vec3(0.5 - f.y, 1.0, 0.5 + f.y);\n"
	"	return 0.25 * (\n"
	"		py.x * dot(px, vec3(step(h, alto(q + vec2(-1.0, -1.0))),\n"
	"			step(h, alto(q + vec2(0.0, -1.0))), step(h, alto(q + vec2(1.0, -1.0))))) +\n"
	"		dot(px, vec3(step(h, alto(q + vec2(-1.0, 0.0))), step(h, alto(q)),\n"
	"			step(h, alto(q + vec2(1.0, 0.0))))) +\n"
	"		py.z * dot(px, vec3(step(h, alto(q + vec2(-1.0, 1.0))),\n"
	"			step(h, alto(q + vec2(0.0, 1.0))), step(h, alto(q + vec2(1.0, 1.0))))));\n"
	"}\n"
	"void main() {\n"
	"	vec3 c;\n"
	"	vec2 p = v_pos.xy, corre = vec2(0.0);\n"
	"	float fondo = -v_pos.z;\n"
	"#if CAPAS == 0\n"
	"	c = v_peso0.rgb;\n"
	"#elif CAPAS == 1\n"
	"	c = texture2D(u_capa[0], v_uv / u_celdas[0]).rgb * v_luz;\n"
	"#else\n"
	"	vec4 t0 = capa(u_capa[0], u_celdas[0], u_brillo[0], v_peso0.x);\n"
	"	vec4 t1 = capa(u_capa[1], u_celdas[1], u_brillo[1], v_peso0.y);\n"
	"	float mayor = max(t0.a, t1.a), suma;\n"
	"#if CAPAS > 2\n"
	"	vec4 t2 = capa(u_capa[2], u_celdas[2], u_brillo[2], v_peso0.z);\n"
	"	mayor = max(mayor, t2.a);\n"
	"#endif\n"
	"#if CAPAS > 3\n"
	"	vec4 t3 = capa(u_capa[3], u_celdas[3], u_brillo[3], v_peso0.w);\n"
	"	vec4 t4 = capa(u_capa[4], u_celdas[4], u_brillo[4], v_peso1.x);\n"
	"	vec4 t5 = capa(u_capa[5], u_celdas[5], u_brillo[5], v_peso1.y);\n"
	"	mayor = max(mayor, max(t3.a, max(t4.a, t5.a)));\n"
	"#endif\n"
	"	mayor *= 0.45;\n"
	"	t0.a = max(t0.a - mayor, 0.0);\n"
	"	t1.a = max(t1.a - mayor, 0.0);\n"
	"	c = t0.rgb * t0.a + t1.rgb * t1.a;\n"
	"	suma = t0.a + t1.a;\n"
	"#if CAPAS > 2\n"
	"	t2.a = max(t2.a - mayor, 0.0);\n"
	"	c += t2.rgb * t2.a;\n"
	"	suma += t2.a;\n"
	"#endif\n"
	"#if CAPAS > 3\n"
	"	t3.a = max(t3.a - mayor, 0.0);\n"
	"	t4.a = max(t4.a - mayor, 0.0);\n"
	"	t5.a = max(t5.a - mayor, 0.0);\n"
	"	c += t3.rgb * t3.a + t4.rgb * t4.a + t5.rgb * t5.a;\n"
	"	suma += t3.a + t4.a + t5.a;\n"
	"#endif\n"
	"	c *= v_luz / max(suma, 0.0001);\n"
	"#endif\n"
	"	c = min(c, 1.0);\n"
	/* el punto en que la mirada cruza la superficie camino del fondo */
	"	if (fondo > 0.0 && u_ojo.z > 0.0) {\n"
	"		corre = (u_ojo.xy - p) * (fondo / (u_ojo.z + fondo));\n"
	"		p += corre;\n"
	"	}\n"
	"#if CAPAS > 0\n"
	"	float onda = texture2D(u_agua, (v_uv + vec2(corre.x - corre.y, -corre.x - corre.y)) / 8.0).r;\n"
	"	onda = u_hay_agua > 0.5 ? onda * 255.0 - 128.0 : 0.0;\n"
	"#else\n"
	"	float onda = 0.0;\n"
	"#endif\n"
	"	if (fondo > 0.0) {\n"
	"		float a = min(fondo / 1.6, 1.0), orilla = min(fondo / 0.05, 1.0), esp;\n"
	"		a *= 2.0 - a;\n"
	"		vec3 agua = mix(vec3(78.0, 148.0, 158.0), vec3(26.0, 72.0, 118.0), a);\n"
	"		agua = max(agua + onda, 0.0) / 255.0;\n"
	"		esp = max(1.0 - fondo / 0.16, 0.0) * orilla * 150.0;\n"
	"		esp = clamp(esp + esp * onda / 32.0, 0.0, 200.0) / 256.0;\n"
	"		c = mix(c, agua, (0.34 + 0.56 * a) * orilla);\n"
	"		c = mix(c, vec3(0.886), esp);\n"
	"	}\n"
	"	if (u_sombra_mapa.w > 0.5) {\n"
	"		float t = tapado(p, max(v_pos.z, 0.0));\n"
	"		vec3 resto = mix(vec3(0.50, 0.53, 0.61), vec3(0.72, 0.75, 0.80), clamp(fondo / 0.15, 0.0, 1.0));\n"
	"		c *= 1.0 - t * (1.0 - resto);\n"
	"	}\n"
	"	gl_FragColor = vec4(c * velo(p), 1.0);\n"
	"}\n";

/* La matriz del modelo llega por filas, en tres atributos que valen para una instancia entera
 * o para toda la llamada. */
static const char *const modelo_vs =
	"attribute vec3 a_pos;\n"
	"attribute vec3 a_normal;\n"
	"attribute vec2 a_uv;\n"
	"attribute vec4 a_fila0;\n"
	"attribute vec4 a_fila1;\n"
	"attribute vec4 a_fila2;\n"
	"attribute vec4 a_color;\n"
	"uniform vec3 u_sol_de;\n"
	"uniform vec3 u_cielo;\n"
	"uniform vec3 u_rebote;\n"
	"uniform vec3 u_sol;\n"
	"varying vec2 v_uv;\n"
	"varying vec2 v_mundo;\n"
	"varying vec3 v_luz;\n"
	"varying vec4 v_color;\n"
	"void main() {\n"
	"	vec4 p = vec4(a_pos, 1.0);\n"
	"	vec3 m = vec3(dot(a_fila0, p), dot(a_fila1, p), dot(a_fila2, p));\n"
	"	vec3 n = vec3(dot(a_fila0.xyz, a_normal), dot(a_fila1.xyz, a_normal), dot(a_fila2.xyz, a_normal));\n"
	"	float l = length(n);\n"
	"	n = l > 0.000001 ? n / l : vec3(0.0, 0.0, 1.0);\n"
	"	v_luz = mix(u_rebote, u_cielo, 0.5 + 0.5 * n.z) + u_sol * max(dot(n, u_sol_de), 0.0);\n"
	"	v_uv = vec2(a_uv.x, 1.0 - a_uv.y);\n"
	"	v_mundo = m.xy;\n"
	"	v_color = a_color;\n"
	"	gl_Position = u_vista * vec4(m, 1.0);\n"
	"}\n";

static const char *const modelo_fs =
	"uniform sampler2D u_tex;\n"
	"uniform vec4 u_modo;\n" /* recorte, cobertura, mezcla, suma */
	"uniform float u_tope;\n"
	"varying vec2 v_uv;\n"
	"varying vec2 v_mundo;\n"
	"varying vec3 v_luz;\n"
	"varying vec4 v_color;\n"
	"void main() {\n"
	"	vec4 t = texture2D(u_tex, v_uv);\n"
	"	vec3 c = min(t.rgb * v_color.rgb * min(v_luz, u_tope), 1.0) * velo(v_mundo);\n"
	"	float a = v_color.a;\n"
	"	if (u_modo.x > 0.5) {\n"
	"#ifdef CON_FWIDTH\n"
	"		if (u_modo.y > 0.5) {\n"
	"			a = clamp((t.a - 0.5) / max(fwidth(t.a), 0.0001) + 0.5, 0.0, 1.0);\n"
	"			if (a <= 0.0) discard;\n"
	"		} else\n"
	"#endif\n"
	"		if (t.a < 0.5) discard;\n"
	"	}\n"
	"	a *= mix(1.0, t.a, u_modo.z);\n"
	/* con cobertura el alfa no multiplica: lo hacen las muestras */
	"	gl_FragColor = vec4(c * (u_modo.y > 0.5 ? 1.0 : a), a * (1.0 - u_modo.w));\n"
	"}\n";

/* Altura de cada punto en el plano z = 0 siguiendo al sol; la prueba de profundidad deja la
 * mayor. */
static const char *const sombra_vs =
	"attribute vec3 a_pos;\n"
	"attribute vec2 a_uv;\n"
	"attribute vec4 a_fila0;\n"
	"attribute vec4 a_fila1;\n"
	"attribute vec4 a_fila2;\n"
	"uniform vec4 u_mapa;\n" /* x0, y0, 2 / ancho y 2 / alto, en celdas */
	"uniform vec2 u_corre;\n"
	"varying float v_alto;\n"
	"varying vec2 v_uv;\n"
	"void main() {\n"
	"	vec4 p = vec4(a_pos, 1.0);\n"
	"	vec3 m = vec3(dot(a_fila0, p), dot(a_fila1, p), dot(a_fila2, p));\n"
	"	v_alto = (m.z + 32.0) / 256.0;\n"
	"	v_uv = vec2(a_uv.x, 1.0 - a_uv.y);\n"
	"	gl_Position = vec4((m.xy - m.z * u_corre - u_mapa.xy) * u_mapa.zw - 1.0, 1.0 - 2.0 * v_alto, 1.0);\n"
	"}\n";

static const char *const sombra_fs =
	"uniform sampler2D u_tex;\n"
	"uniform float u_recorte;\n"
	"varying float v_alto;\n"
	"varying vec2 v_uv;\n"
	"void main() {\n"
	"	if (u_recorte > 0.5 && texture2D(u_tex, v_uv).a < 0.5) discard;\n"
	"	vec3 h = fract(clamp(v_alto, 0.0, 0.999) * vec3(1.0, 255.0, 65025.0));\n"
	"	gl_FragColor = vec4(h - vec3(h.yz / 255.0, 0.0), 1.0);\n"
	"}\n";

/* Imagenes, trazos y manchas, ya proyectados. */
static const char *const imagen_vs =
	"attribute vec4 a_sitio;\n"
	"attribute vec2 a_uv;\n"
	"attribute vec4 a_color;\n"
	"attribute vec3 a_mundo;\n"
	"varying vec2 v_uv;\n"
	"varying vec4 v_color;\n"
	"varying vec3 v_mundo;\n"
	"void main() {\n"
	"	v_uv = a_uv;\n"
	"	v_color = a_color;\n"
	"	v_mundo = a_mundo;\n"
	"	gl_Position = a_sitio;\n"
	"}\n";

static const char *const imagen_fs =
	"uniform sampler2D u_tex;\n"
	"varying vec2 v_uv;\n"
	"varying vec4 v_color;\n"
	"varying vec3 v_mundo;\n" /* x, y y si suma */
	"void main() {\n"
	"	vec4 t = texture2D(u_tex, v_uv);\n"
	"	float a = v_color.a * (v_mundo.z > 0.5 ? 1.0 : t.a);\n"
	"	gl_FragColor = vec4(t.rgb * v_color.rgb * a * velo(v_mundo.xy), v_mundo.z > 0.5 ? 0.0 : a);\n"
	"}\n";

static const char *const capa_vs =
	"attribute vec4 a_sitio;\n"
	"varying vec2 v_uv;\n"
	"void main() {\n"
	"	v_uv = vec2(a_sitio.x * 0.5 + 0.5, 0.5 - a_sitio.y * 0.5);\n"
	"	gl_Position = vec4(a_sitio.xy, 0.0, 1.0);\n"
	"}\n";

static const char *const capa_fs =
	"uniform sampler2D u_tex;\n"
	"varying vec2 v_uv;\n"
	"void main() { gl_FragColor = texture2D(u_tex, v_uv); }\n";

/* Sitio de cada atributo, el mismo en todos los programas. El 0 siempre lleva un bufer. */
enum { A_POS = 0, A_NORMAL, A_UV, A_FILA0, A_FILA1, A_FILA2, A_COLOR, A_PESO1, ATRIBUTOS };

/* Unidades de textura: de 0 a 5, las capas del suelo; la 0, la de lo demas. */
enum { T_TEX = 0, T_AGUA = 6, T_SOMBRA, T_VELO, TEXTURAS };

typedef struct {
	unsigned id;
	int vista, ojo, velo_escala, tex;
	int origen, hay_agua, sombra_mapa, sombra_corre, sombra_lado, celdas, brillo;
	int sol_de, cielo, rebote, sol, modo, tope;
	int mapa, corre, recorte;
} programa;

/* ----------------------------------------------------------------- recursos */

/* Tramos de un material: los triangulos con otro igual del reves van aparte, porque de cada
 * pareja solo se ve el que mira a la camara. */
enum { TRAMO_SOLO = 0, TRAMO_PAREJA, TRAMO_EXTRA_SOLO, TRAMO_EXTRA_PAREJA, TRAMOS };

typedef struct {
	uint32_t primero, cuantos; /* indices */
} tramo;

typedef struct recurso {
	const void *clave;
	struct recurso *siguiente;
	int es_malla;
	unsigned a, b; /* textura, o vertices e indices */
	/* textura */
	int calada; /* algun texel no se ve */
	/* malla */
	uint32_t n_verts;
	int n_mat;
	tramo *tramos; /* [nivel][material][TRAMOS] */
} recurso;

#define CUBOS 4096u

/* Vertice de un modelo en la GPU. */
typedef struct {
	float x, y, z;
	signed char normal[4];
	float u, v;
} vertice;

typedef struct {
	float fila[12];
	float color[4];
} instancia;

/* Lo que se dibuja de una vez: el mismo tramo con la misma textura. */
typedef struct {
	const recurso *malla, *tex;
	uint32_t primero, cuantos;
	int frame;
	unsigned char recorte, gemelas;
	unsigned n, empieza;
	unsigned siguiente; /* en su cubo, mas uno */
} lote;

typedef struct {
	lote *lotes;
	unsigned n_lotes, caben_lotes;
	unsigned cubo[1024];
	instancia *datos; /* en el orden en que llegan */
	unsigned *de;     /* a que lote va cada una */
	unsigned n, caben;
} grupo;

enum { G_SOMBRA = 0, G_OPACO, G_VELADO, GRUPOS };

/* Vertice de imagenes, trazos y manchas. */
typedef struct {
	float sitio[4], uv[2], mundo[3];
	unsigned char color[4];
} punto;

/* Lo que se mezcla con lo de detras, en el orden en que llega. */
typedef struct {
	const recurso *malla, *tex; /* sin malla, imagenes */
	unsigned primero, cuantos;
	int frame, mezcla;
	unsigned empieza; /* su instancia en el bufer del fotograma */
	instancia inst;
} transparente;

typedef struct {
	unsigned v, i;
	ee_suelo_grupo *grupos;
	unsigned n_grupos;
	unsigned visto; /* ultimo fotograma en que se dibujo */
	int hecho;
} bloque;

#define MALLAS_SUELO_MAX 1500u

static struct {
	int abierta, es, instancias, muestras;
	float anisotropia;
	char nombre[160];
	programa suelo[4], modelo, sombra, imagen, capa;
	recurso *cubo[CUBOS];
	unsigned blanca, negra; /* texturas de un pixel */
	unsigned bufer_inst, bufer_puntos, bufer_capa;
	unsigned tex_capa, tex_velo, tex_sombra, fbo_sombra, prof_sombra;
	int pintada; /* hay una escena sin su capa */
	int sin_suavizar;
	int capa_w, capa_h, sombra_lado, velo_w, velo_h;

	/* suelo subido */
	const void *suelo_de;
	unsigned *tex_suelo, n_tex_suelo, tex_agua[EE_SUELO_MAX_FOTOGRAMAS], n_agua;
	bloque *cerca, *lejos[EE_SUELO_LEJOS];
	unsigned lejos_x, lejos_y, n_cerca_subidos;

	/* el fotograma */
	unsigned vuelta;
	int ancho, alto;
	uint32_t fondo;
	ee_camera cam;
	float aspecto;
	ee_mat4 vista, proy, todo;
	float columnas[16];
	const ee_suelo *mapa;
	float tiempo;
	int hay_velo, hay_sombra;
	float velo_escala[2];
	ee_sombras encuadre;
	grupo g[GRUPOS];
	punto *puntos, *manchas;
	unsigned n_puntos, caben_puntos, n_manchas, caben_manchas;
	instancia *inst; /* las del fotograma, por lotes, y luego las de lo que se mezcla */
	unsigned caben_inst;
	transparente *trans;
	unsigned n_trans, caben_trans;
	ee_gpu_medida medida;
} gp;

static unsigned revuelve(const void *p)
{
	uintptr_t v = (uintptr_t)p;

	return (unsigned)((v >> 4) * 2654435761u >> 7);
}

static recurso *busca_recurso(const void *clave)
{
	recurso *r = gp.cubo[revuelve(clave) % CUBOS];

	while (r && r->clave != clave)
		r = r->siguiente;
	return r;
}

static recurso *nuevo_recurso(const void *clave)
{
	unsigned c = revuelve(clave) % CUBOS;
	recurso *r = (recurso *)ee_calloc(1, sizeof *r);

	r->clave = clave;
	r->siguiente = gp.cubo[c];
	gp.cubo[c] = r;
	return r;
}

static int potencia(int n)
{
	return n > 0 && !(n & (n - 1));
}

static void filtra(int con_niveles, int repite)
{
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, con_niveles ? GL_LINEAR_MIPMAP_LINEAR :
		GL_LINEAR);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repite ? GL_REPEAT : GL_CLAMP_TO_EDGE);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repite ? GL_REPEAT : GL_CLAMP_TO_EDGE);
	if (con_niveles && gp.anisotropia > 1.0f)
		gl.TexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, gp.anisotropia);
}

/* Sube los niveles de `img`. */
static unsigned sube_imagen(const ee_image *img)
{
	/* ES 2.0 solo repite y reduce las de lado potencia de dos */
	int libre = !gp.es || (potencia(img->width) && potencia(img->height)), k, w, h;
	int niveles = libre && img->mips ? img->n_mips : 0;
	unsigned t;

	gl.GenTextures(1, &t);
	gl.ActiveTexture(GL_TEXTURE0);
	gl.BindTexture(GL_TEXTURE_2D, t);
	for (k = 0; k <= niveles; k++) {
		const unsigned char *px = ee_image_level(img, k, &w, &h);

		gl.TexImage2D(GL_TEXTURE_2D, k, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
	}
	filtra(niveles > 0, libre);
	return t;
}

static const recurso *textura_de(const ee_image *img)
{
	recurso *r;
	size_t k, n;

	if (!img || !img->px || img->width <= 0 || img->height <= 0)
		return NULL;
	r = busca_recurso(img->px);
	if (r)
		return r;
	r = nuevo_recurso(img->px);
	r->a = sube_imagen(img);
	n = (size_t)img->width * (size_t)img->height;
	for (k = 0; k < n && !r->calada; k++)
		r->calada = img->px[k * 4 + 3] < 128;
	return r;
}

/* Las tres esquinas de un triangulo, sin que importe por cual empieza ni hacia donde gira. */
typedef struct {
	float n[3], d;     /* su plano; n nula si no tiene area */
	const float *v[3];
} cara;

static void mide_cara(cara *c, const ee_cem *m, const uint32_t *idx)
{
	float a[3], b[3], l;
	int k;

	for (k = 0; k < 3; k++)
		c->v[k] = m->verts[idx[k] < m->n_verts ? idx[k] : 0].f;
	for (k = 0; k < 3; k++) {
		a[k] = c->v[1][k] - c->v[0][k];
		b[k] = c->v[2][k] - c->v[0][k];
	}
	c->n[0] = a[1] * b[2] - a[2] * b[1];
	c->n[1] = a[2] * b[0] - a[0] * b[2];
	c->n[2] = a[0] * b[1] - a[1] * b[0];
	l = sqrtf(c->n[0] * c->n[0] + c->n[1] * c->n[1] + c->n[2] * c->n[2]);
	for (k = 0; k < 3; k++)
		c->n[k] = l > 1.0e-9f ? c->n[k] / l : 0.0f;
	c->d = c->n[0] * c->v[0][0] + c->n[1] * c->v[0][1] + c->n[2] * c->v[0][2];
}

/* 1 si `p`, que esta en el plano de `c`, cae dentro. */
static int en_cara(const cara *c, const float p[3])
{
	int k;

	for (k = 0; k < 3; k++) {
		const float *a = c->v[k], *b = c->v[(k + 1) % 3];
		float x = b[0] - a[0], y = b[1] - a[1], z = b[2] - a[2];
		float u = p[0] - a[0], v = p[1] - a[1], w = p[2] - a[2];

		if ((y * w - z * v) * c->n[0] + (z * u - x * w) * c->n[1] + (x * v - y * u) * c->n[2] < 0.0f)
			return 0;
	}
	return 1;
}

/* Marca en `pareja` los triangulos de un nivel tapados por detras: otros del mismo plano que miran
 * al reves los cubren. Suelen ser las dos caras de un ala o de una hoja, a veces partidas por
 * diagonales distintas. Se mira en el centro y cerca de cada esquina. */
static void busca_parejas(const ee_cem *m, const uint32_t *idx, uint32_t n, unsigned char *pareja)
{
	cara *c = (cara *)ee_malloc((n ? n : 1) * sizeof *c);
	uint32_t i, j;
	int k, q;

	for (i = 0; i < n; i++)
		mide_cara(&c[i], m, idx + i * 3);
	for (i = 0; i < n; i++) {
		int faltan = 15; /* un bit por punto */
		float p[4][3];

		for (q = 0; q < 4; q++)
			for (k = 0; k < 3; k++)
				p[q][k] = q == 3 ? (c[i].v[0][k] + c[i].v[1][k] + c[i].v[2][k]) / 3.0f :
					0.9f * c[i].v[q][k] + 0.05f * (c[i].v[(q + 1) % 3][k] + c[i].v[(q + 2) % 3][k]);
		for (j = 0; j < n && faltan; j++) {
			if (c[i].n[0] * c[j].n[0] + c[i].n[1] * c[j].n[1] + c[i].n[2] * c[j].n[2] > -0.999f ||
				fabsf(c[i].d + c[j].d) > 1.0f / 256.0f)
				continue;
			for (q = 0; q < 4; q++)
				if (faltan >> q & 1 && en_cara(&c[j], p[q]))
					faltan &= ~(1 << q);
		}
		pareja[i] = !faltan;
	}
	free(c);
}

static signed char a_byte(float v)
{
	v = v < -1.0f ? -1.0f : v > 1.0f ? 1.0f : v;
	return (signed char)(v * 127.0f);
}

static const recurso *malla_de(const ee_cem *m)
{
	recurso *r;
	vertice *v;
	unsigned short *idx;
	unsigned char *pareja;
	uint32_t n = 0, k, caben = 0, l;
	size_t total;
	int frames, f, mat, q;

	if (!m || !m->has_mesh || !m->verts || !m->indices || !m->n_lods || m->n_verts > 65535u)
		return NULL;
	r = busca_recurso(m->verts);
	if (r)
		return r->a ? r : NULL;
	r = nuevo_recurso(m->verts);
	r->es_malla = 1;
	r->n_verts = m->n_verts;
	r->n_mat = m->n_materials > 0 ? m->n_materials : 1;
	frames = m->n_frames > 0 && m->frames ? m->n_frames : 1;
	total = (size_t)frames * m->n_verts;
	v = (vertice *)ee_malloc(total * sizeof *v);
	for (f = 0; f < frames; f++) {
		const ee_cem_vertex *de = ee_cem_frame_verts(m, f);

		de = de ? de : m->verts;
		for (k = 0; k < m->n_verts; k++) {
			vertice *a = &v[(size_t)f * m->n_verts + k];

			a->x = de[k].f[0];
			a->y = de[k].f[1];
			a->z = de[k].f[2];
			a->normal[0] = a_byte(de[k].f[3]);
			a->normal[1] = a_byte(de[k].f[4]);
			a->normal[2] = a_byte(de[k].f[5]);
			a->normal[3] = 0;
			a->u = de[k].f[6];
			a->v = de[k].f[7];
		}
	}
	gl.GenBuffers(1, &r->a);
	gl.BindBuffer(GL_ARRAY_BUFFER, r->a);
	gl.BufferData(GL_ARRAY_BUFFER, (ptrdiff_t)(total * sizeof *v), v, GL_STATIC_DRAW);
	free(v);

	for (l = 0; l < m->n_lods; l++)
		for (mat = 0; mat < r->n_mat; mat++) {
			uint32_t todos = 0;

			if (m->n_materials > 0 ? ee_cem_lod_material(m, (int)l, mat, NULL, &todos) != NULL :
				ee_cem_lod(m, (int)l, NULL, &todos) != NULL)
				caben += todos * 3;
		}
	idx = (unsigned short *)ee_malloc((caben ? caben : 1) * sizeof *idx);
	pareja = (unsigned char *)ee_malloc(caben ? caben : 1);
	r->tramos = (tramo *)ee_calloc((size_t)m->n_lods * (size_t)r->n_mat * TRAMOS, sizeof *r->tramos);
	for (l = 0; l < m->n_lods; l++) {
		uint32_t *nivel = (uint32_t *)ee_malloc((caben ? caben : 1) * sizeof *nivel), van = 0, de = 0;

		/* las parejas se buscan entre todos los materiales del nivel */
		for (mat = 0; mat < r->n_mat; mat++) {
			uint32_t todos = 0;
			const uint32_t *p = m->n_materials > 0 ? ee_cem_lod_material(m, (int)l, mat, NULL,
				&todos) : ee_cem_lod(m, (int)l, NULL, &todos);

			if (p) {
				memcpy(nivel + (size_t)van * 3, p, (size_t)todos * 3 * sizeof *p);
				van += todos;
			}
		}
		busca_parejas(m, nivel, van, pareja);
		for (mat = 0; mat < r->n_mat; mat++) {
			uint32_t todos = 0, propios = 0;
			const uint32_t *p = m->n_materials > 0 ? ee_cem_lod_material(m, (int)l, mat, &propios,
				&todos) : ee_cem_lod(m, (int)l, &propios, &todos);

			for (q = 0; p && q < TRAMOS; q++) {
				tramo *t = &r->tramos[((size_t)l * (size_t)r->n_mat + (size_t)mat) * TRAMOS + (size_t)q];

				t->primero = n;
				for (k = q < TRAMO_EXTRA_SOLO ? 0 : propios; k < (q < TRAMO_EXTRA_SOLO ? propios : todos);
					k++) {
					if (pareja[de + k] != (q & 1) || p[k * 3] >= m->n_verts ||
						p[k * 3 + 1] >= m->n_verts || p[k * 3 + 2] >= m->n_verts)
						continue;
					idx[n++] = (unsigned short)p[k * 3];
					idx[n++] = (unsigned short)p[k * 3 + 1];
					idx[n++] = (unsigned short)p[k * 3 + 2];
				}
				t->cuantos = n - t->primero;
			}
			de += p ? todos : 0;
		}
		free(nivel);
	}
	gl.GenBuffers(1, &r->b);
	gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, r->b);
	gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, (ptrdiff_t)(n * sizeof *idx), idx, GL_STATIC_DRAW);
	free(idx);
	free(pareja);
	return r;
}

/* ------------------------------------------------------------------- suelo */

static void suelta_bloque(bloque *b)
{
	if (b->v)
		gl.DeleteBuffers(1, &b->v);
	if (b->i)
		gl.DeleteBuffers(1, &b->i);
	free(b->grupos);
	memset(b, 0, sizeof *b);
}

static void suelta_suelo(const ee_suelo *s)
{
	size_t n, k;
	int l;

	(void)s;
	n = (size_t)gp.lejos_x * gp.lejos_y;
	for (l = 0; l < EE_SUELO_LEJOS; l++) {
		for (k = 0; gp.lejos[l] && k < n; k++)
			suelta_bloque(&gp.lejos[l][k]);
		free(gp.lejos[l]);
		gp.lejos[l] = NULL;
	}
	n *= (EE_SUELO_CELDAS_LEJOS / EE_SUELO_CELDAS_BLOQUE) * (EE_SUELO_CELDAS_LEJOS /
		EE_SUELO_CELDAS_BLOQUE);
	for (k = 0; gp.cerca && k < n; k++)
		suelta_bloque(&gp.cerca[k]);
	free(gp.cerca);
	gp.cerca = NULL;
	if (gp.n_tex_suelo)
		gl.DeleteTextures((int)gp.n_tex_suelo, gp.tex_suelo);
	free(gp.tex_suelo);
	gp.tex_suelo = NULL;
	if (gp.n_agua)
		gl.DeleteTextures((int)gp.n_agua, gp.tex_agua);
	gp.n_tex_suelo = gp.n_agua = gp.n_cerca_subidos = 0;
	gp.lejos_x = gp.lejos_y = 0;
	gp.suelo_de = NULL;
}

/* Bytes de un fotograma del agua con sus niveles, que van seguidos. */
#define BYTES_AGUA 87381u

static void sube_suelo(const ee_suelo *s)
{
	const unsigned por = EE_SUELO_CELDAS_LEJOS / EE_SUELO_CELDAS_BLOQUE;
	size_t n;
	unsigned k;
	int l;

	suelta_suelo(NULL);
	gp.suelo_de = s->z;
	gp.lejos_x = (s->bloques_x + por - 1) / por;
	gp.lejos_y = (s->bloques_y + por - 1) / por;
	n = (size_t)gp.lejos_x * gp.lejos_y;
	for (l = 0; l < EE_SUELO_LEJOS; l++)
		gp.lejos[l] = (bloque *)ee_calloc(n, sizeof *gp.lejos[l]);
	gp.cerca = (bloque *)ee_calloc(n * por * por, sizeof *gp.cerca);
	gp.n_tex_suelo = s->n_capas;
	gp.tex_suelo = (unsigned *)ee_calloc(s->n_capas ? s->n_capas : 1, sizeof *gp.tex_suelo);
	gl.ActiveTexture(GL_TEXTURE0);
	for (k = 0; k < s->n_capas; k++) {
		const ee_suelo_capa *c = &s->capas[k];

		if (c->n_niveles > 0 && c->imagen.px) {
			gp.tex_suelo[k] = sube_imagen(&c->imagen);
			continue;
		}
		gl.GenTextures(1, &gp.tex_suelo[k]);
		gl.BindTexture(GL_TEXTURE_2D, gp.tex_suelo[k]);
		{
			unsigned char lisa[4];

			memcpy(lisa, c->media, 3);
			lisa[3] = 255;
			gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, lisa);
		}
		filtra(0, 1);
	}
	gp.n_agua = s->n_agua < EE_SUELO_MAX_FOTOGRAMAS ? s->n_agua : EE_SUELO_MAX_FOTOGRAMAS;
	if (gp.n_agua)
		gl.GenTextures((int)gp.n_agua, gp.tex_agua);
	for (k = 0; k < gp.n_agua; k++) {
		const unsigned char *px = s->agua + (size_t)BYTES_AGUA * k;
		int lado = EE_SUELO_AGUA_LADO, nivel = 0;

		gl.BindTexture(GL_TEXTURE_2D, gp.tex_agua[k]);
		for (; lado >= 1; px += lado * lado, lado /= 2)
			gl.TexImage2D(GL_TEXTURE_2D, nivel++, GL_LUMINANCE, lado, lado, 0, GL_LUMINANCE,
				GL_UNSIGNED_BYTE, px);
		filtra(1, 1);
	}
}

static void sube_bloque(bloque *b, ee_suelo_malla *m)
{
	b->hecho = 1;
	if (m->n_indices) {
		gl.GenBuffers(1, &b->v);
		gl.BindBuffer(GL_ARRAY_BUFFER, b->v);
		gl.BufferData(GL_ARRAY_BUFFER, (ptrdiff_t)(m->n_vertices * sizeof *m->vertices), m->vertices,
			GL_STATIC_DRAW);
		gl.GenBuffers(1, &b->i);
		gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, b->i);
		gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, (ptrdiff_t)(m->n_indices * sizeof *m->indices),
			m->indices, GL_STATIC_DRAW);
		b->grupos = m->grupos;
		b->n_grupos = m->n_grupos;
		m->grupos = NULL;
	}
	ee_suelo_malla_libera(m);
}

/* 1 si la caja queda entera fuera de la camara. `cerca` recibe su menor distancia. */
static int fuera(float x0, float y0, float x1, float y1, float z0, float z1, float *cerca)
{
	const float *m = gp.vista.m, *p = gp.proy.m;
	int n[5] = { 0, 0, 0, 0, 0 }, k;

	*cerca = 1.0e30f;
	for (k = 0; k < 8; k++) {
		float x = k & 1 ? x1 : x0, y = k & 2 ? y1 : y0, z = k & 4 ? z1 : z0;
		float vx = p[0] * (m[0] * x + m[1] * y + m[2] * z + m[3]);
		float vy = p[5] * (m[4] * x + m[5] * y + m[6] * z + m[7]);
		float w = -(m[8] * x + m[9] * y + m[10] * z + m[11]);

		n[0] += w < gp.cam.near_plane;
		n[1] += vx < -w;
		n[2] += vx > w;
		n[3] += vy < -w;
		n[4] += vy > w;
		*cerca = w < *cerca ? w : *cerca;
	}
	return n[0] == 8 || n[1] == 8 || n[2] == 8 || n[3] == 8 || n[4] == 8;
}

static void apunta(unsigned sitio, int n, unsigned tipo, int normaliza, size_t paso, size_t donde)
{
	gl.EnableVertexAttribArray(sitio);
	gl.VertexAttribPointer(sitio, n, tipo, (unsigned char)normaliza, (int)paso,
		(const char *)NULL + donde);
}

static void suelta_atributos(void)
{
	unsigned k;

	for (k = 1; k < ATRIBUTOS; k++)
		gl.DisableVertexAttribArray(k);
}

static void dibuja(uint32_t primero, uint32_t cuantos)
{
	gl.DrawElements(GL_TRIANGLES, (int)cuantos, GL_UNSIGNED_SHORT, (const char *)NULL +
		primero * sizeof(unsigned short));
	gp.medida.llamadas++;
	gp.medida.triangulos += cuantos / 3;
}

/* Deja puesto un programa con lo comun a todos. */
static void usa(const programa *p)
{
	gl.UseProgram(p->id);
	if (p->vista >= 0)
		gl.UniformMatrix4fv(p->vista, 1, 0, gp.columnas);
	if (p->ojo >= 0)
		gl.Uniform3fv(p->ojo, 1, gp.cam.eye);
	if (p->velo_escala >= 0)
		gl.Uniform2f(p->velo_escala, gp.velo_escala[0], gp.velo_escala[1]);
}

static void pon_textura(int unidad, unsigned t)
{
	gl.ActiveTexture(GL_TEXTURE0 + (unsigned)unidad);
	gl.BindTexture(GL_TEXTURE_2D, t);
}

static const programa *programa_suelo(int n_capas, int *puesto)
{
	int cual = n_capas > 3 ? 3 : n_capas > 1 ? 2 : n_capas;
	const programa *p = &gp.suelo[cual];
	const ee_sombras *s = &gp.encuadre;

	if (*puesto == cual)
		return p;
	*puesto = cual;
	usa(p);
	gl.Uniform1f(p->hay_agua, gp.n_agua ? 1.0f : 0.0f);
	gl.Uniform4f(p->sombra_mapa, s->x0, s->y0, gp.hay_sombra ? 1.0f / s->texel : 0.0f,
		gp.hay_sombra ? 1.0f : 0.0f);
	gl.Uniform4f(p->sombra_corre, s->corre_x, s->corre_y, gp.sombra_lado ? 1.0f /
		(float)gp.sombra_lado : 1.0f, gp.sombra_lado ? 1.0f / (float)gp.sombra_lado : 1.0f);
	gl.Uniform2f(p->sombra_lado, (float)(s->ancho - 2), (float)(s->alto - 2));
	return p;
}

static void dibuja_bloque(const bloque *b, float x0, float y0, int *puesto)
{
	unsigned k;
	int c;

	if (!b->n_grupos)
		return;
	gl.BindBuffer(GL_ARRAY_BUFFER, b->v);
	gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, b->i);
	apunta(A_POS, 3, GL_FLOAT, 0, sizeof(ee_suelo_vertice), offsetof(ee_suelo_vertice, x));
	apunta(A_UV, 2, GL_UNSIGNED_SHORT, 1, sizeof(ee_suelo_vertice), offsetof(ee_suelo_vertice, luz));
	apunta(A_COLOR, 4, GL_UNSIGNED_BYTE, 1, sizeof(ee_suelo_vertice), offsetof(ee_suelo_vertice, peso));
	apunta(A_PESO1, 4, GL_UNSIGNED_BYTE, 1, sizeof(ee_suelo_vertice), offsetof(ee_suelo_vertice, peso) +
		4);
	for (k = 0; k < b->n_grupos; k++) {
		const ee_suelo_grupo *g = &b->grupos[k];
		const programa *p = programa_suelo(g->n_capas, puesto);
		float celdas[EE_SUELO_CAPAS_GRUPO], brillo[EE_SUELO_CAPAS_GRUPO];
		int n = g->n_capas > 3 ? 6 : g->n_capas > 1 ? 3 : g->n_capas;

		for (c = 0; c < n; c++) {
			/* las que faltan repiten la primera, con peso cero */
			int de = g->capa[c < g->n_capas ? c : 0];

			celdas[c] = (float)gp.mapa->capas[de].celdas;
			brillo[c] = (float)gp.mapa->capas[de].brillo;
			pon_textura(c, gp.tex_suelo[de]);
		}
		if (n) {
			gl.Uniform1fv(p->celdas, n, celdas);
			gl.Uniform1fv(p->brillo, n, brillo);
		}
		gl.Uniform2f(p->origen, x0, y0);
		dibuja(g->primero, g->cuantos);
	}
}

#define PIXELES_LEJOS 5.0f

static void pinta_suelo(void)
{
	const ee_suelo *s = gp.mapa;
	const unsigned por = EE_SUELO_CELDAS_LEJOS / EE_SUELO_CELDAS_BLOQUE;
	float focal = 0.5f * (float)gp.alto * gp.proy.m[5], cercania = 1.0e30f, px, d;
	int nivel = -1, puesto = -1, pasada;
	unsigned bx, by, i, j;

	if (gp.suelo_de != s->z)
		sube_suelo(s);
	pon_textura(T_SOMBRA, gp.hay_sombra ? gp.tex_sombra : gp.negra);
	pon_textura(T_VELO, gp.hay_velo ? gp.tex_velo : gp.blanca);
	pon_textura(T_AGUA, gp.n_agua ? gp.tex_agua[(unsigned)(gp.tiempo > 0.0f && gp.tiempo < 1.0e6f ?
		gp.tiempo * 8.0f : 0.0f) % gp.n_agua] : gp.negra);
	/* en la primera pasada solo se mira a que distancia esta lo mas cercano */
	for (pasada = 0; pasada < 2; pasada++) {
		for (by = 0; by < gp.lejos_y; by++)
			for (bx = 0; bx < gp.lejos_x; bx++) {
				float x0 = (float)(bx * EE_SUELO_CELDAS_LEJOS), y0 = (float)(by * EE_SUELO_CELDAS_LEJOS);
				float zmin = 1.0e30f, zmax = -1.0e30f, lado = (float)EE_SUELO_CELDAS_BLOQUE;

				for (j = by * por; j < (by + 1) * por && j < s->bloques_y; j++)
					for (i = bx * por; i < (bx + 1) * por && i < s->bloques_x; i++) {
						const ee_suelo_bloque *bl = &s->bloques[(size_t)j * s->bloques_x + i];

						zmin = bl->zmin < zmin ? bl->zmin : zmin;
						zmax = bl->zmax > zmax ? bl->zmax : zmax;
					}
				if (zmin > zmax || fuera(x0 - 0.5f, y0 - 0.5f, x0 + (float)EE_SUELO_CELDAS_LEJOS,
						y0 + (float)EE_SUELO_CELDAS_LEJOS, zmin, zmax, &d))
					continue;
				if (nivel >= 0) {
					bloque *b = &gp.lejos[nivel][(size_t)by * gp.lejos_x + bx];

					if (!b->hecho) {
						ee_suelo_malla m;

						ee_suelo_malla_lejos(s, bx, by, nivel, &m);
						sube_bloque(b, &m);
					}
					dibuja_bloque(b, x0, y0, &puesto);
					continue;
				}
				for (j = by * por; j < (by + 1) * por && j < s->bloques_y; j++)
					for (i = bx * por; i < (bx + 1) * por && i < s->bloques_x; i++) {
						const ee_suelo_bloque *bl = &s->bloques[(size_t)j * s->bloques_x + i];
						bloque *b = &gp.cerca[(size_t)j * gp.lejos_x * por + i];

						x0 = (float)i * lado;
						y0 = (float)j * lado;
						if (bl->zmin > bl->zmax || fuera(x0 - 0.5f, y0 - 0.5f, x0 + lado, y0 + lado,
								bl->zmin, bl->zmax, &d))
							continue;
						if (!pasada) {
							cercania = d < cercania ? d : cercania;
							continue;
						}
						if (!b->hecho) {
							ee_suelo_malla m;

							ee_suelo_malla_cerca(s, i, j, &m);
							sube_bloque(b, &m);
							gp.n_cerca_subidos++;
						}
						b->visto = gp.vuelta;
						dibuja_bloque(b, x0, y0, &puesto);
					}
			}
		px = focal / (cercania > gp.cam.near_plane ? cercania : gp.cam.near_plane);
		if (!pasada && px < PIXELES_LEJOS)
			nivel = px < PIXELES_LEJOS * 0.25f ? 2 : px < PIXELES_LEJOS * 0.5f ? 1 : 0;
	}
	suelta_atributos();
	if (gp.n_cerca_subidos > MALLAS_SUELO_MAX)
		for (i = 0; i < gp.lejos_x * por * gp.lejos_y * por; i++)
			if (gp.cerca[i].hecho && gp.cerca[i].visto != gp.vuelta) {
				suelta_bloque(&gp.cerca[i]);
				gp.n_cerca_subidos--;
			}
}

/* ----------------------------------------------------------------- modelos */

static void apunta_lote(grupo *g, const recurso *malla, const recurso *tex, const tramo *t,
		int frame, int recorte, int gemelas, const instancia *inst)
{
	unsigned c = (revuelve(malla) ^ revuelve(tex) * 31u ^ (unsigned)frame * 7919u ^ t->primero * 13u) %
		(unsigned)(sizeof g->cubo / sizeof *g->cubo), k;
	lote *l;

	if (!t->cuantos)
		return;
	for (k = g->cubo[c]; k; k = l->siguiente) {
		l = &g->lotes[k - 1];
		if (l->malla == malla && l->tex == tex && l->primero == t->primero && l->frame == frame &&
			l->cuantos == t->cuantos && l->recorte == recorte)
			break;
	}
	if (!k) {
		if (g->n_lotes == g->caben_lotes) {
			g->caben_lotes = g->caben_lotes ? g->caben_lotes * 2 : 256;
			g->lotes = (lote *)ee_realloc(g->lotes, g->caben_lotes * sizeof *g->lotes);
		}
		l = &g->lotes[g->n_lotes++];
		memset(l, 0, sizeof *l);
		l->malla = malla;
		l->tex = tex;
		l->primero = t->primero;
		l->cuantos = t->cuantos;
		l->frame = frame;
		l->recorte = (unsigned char)recorte;
		l->gemelas = (unsigned char)gemelas;
		l->siguiente = g->cubo[c];
		k = g->cubo[c] = g->n_lotes;
	}
	if (g->n == g->caben) {
		g->caben = g->caben ? g->caben * 2 : 1024;
		g->datos = (instancia *)ee_realloc(g->datos, g->caben * sizeof *g->datos);
		g->de = (unsigned *)ee_realloc(g->de, g->caben * sizeof *g->de);
	}
	g->lotes[k - 1].n++;
	g->de[g->n] = k - 1;
	g->datos[g->n++] = *inst;
}

/* Lo que hace falta de un ee_draw. 0 si no hay nada que dibujar. */
static int mira_encargo(const ee_draw *d, const recurso **malla, const tramo **t, int *desde,
		int *hasta, instancia *inst)
{
	int lod;

	*malla = malla_de(d->mesh);
	if (!*malla)
		return 0;
	lod = d->lod < 0 || (uint32_t)d->lod >= d->mesh->n_lods ? 0 : d->lod;
	*t = (*malla)->tramos + (size_t)lod * (size_t)(*malla)->n_mat * TRAMOS;
	*desde = 0;
	*hasta = (*malla)->n_mat;
	if (d->material >= 0 && d->material < (*malla)->n_mat) {
		*desde = d->material;
		*hasta = *desde + 1;
	}
	memcpy(inst->fila, d->model.m, sizeof inst->fila);
	return 1;
}

static int fotograma_de(const ee_draw *d)
{
	return d->frame > 0 && d->frame < d->mesh->n_frames ? d->frame : 0;
}

void ee_gpu_sombra_modelo(const ee_draw *d)
{
	const recurso *malla, *tex = d->alpha_test ? textura_de(d->tex) : NULL;
	const tramo *t;
	int m, hasta;
	instancia inst;

	if (!mira_encargo(d, &malla, &t, &m, &hasta, &inst))
		return;
	if (tex && !tex->calada)
		tex = NULL;
	memset(inst.color, 0, sizeof inst.color);
	for (; m < hasta; m++) {
		/* los cuatro tramos de un material van seguidos */
		const tramo *p = t + (size_t)m * TRAMOS;
		tramo entero;

		entero.primero = p[0].primero;
		entero.cuantos = p[0].cuantos + p[1].cuantos + p[2].cuantos + p[3].cuantos;
		apunta_lote(&gp.g[G_SOMBRA], malla, tex, &entero, fotograma_de(d), tex != NULL, 0, &inst);
	}
}

static transparente *nuevo_transparente(void)
{
	if (gp.n_trans == gp.caben_trans) {
		gp.caben_trans = gp.caben_trans ? gp.caben_trans * 2 : 64;
		gp.trans = (transparente *)ee_realloc(gp.trans, gp.caben_trans * sizeof *gp.trans);
	}
	memset(&gp.trans[gp.n_trans], 0, sizeof *gp.trans);
	return &gp.trans[gp.n_trans++];
}

int ee_gpu_modelo(const ee_draw *d, float alfa)
{
	const recurso *malla, *tex = textura_de(d->tex);
	const tramo *t;
	int m, hasta, k, q, n = 0;
	instancia inst;

	if (!mira_encargo(d, &malla, &t, &m, &hasta, &inst))
		return 0;
	gp.medida.modelos++;
	inst.color[3] = alfa;
	for (; m < hasta; m++) {
		int tinta = d->tint_extra && (d->mesh->n_materials <= 0 || d->mesh->materials[m].player_color);

		for (q = 0; q < TRAMOS; q++) {
			const tramo *p = t + (size_t)m * TRAMOS + q;
			int extra = q >= TRAMO_EXTRA_SOLO && tinta;

			if (!p->cuantos)
				continue;
			n += (int)(p->cuantos / 3);
			for (k = 0; k < 3; k++)
				inst.color[k] = extra ? (float)d->tint[k] / 255.0f : tex ? 1.0f :
					(float)d->color[k] / 255.0f;
			if (d->blend != EE_BLEND_OPAQUE) {
				transparente *x = nuevo_transparente();

				x->malla = malla;
				x->tex = tex;
				x->primero = p->primero;
				x->cuantos = p->cuantos;
				x->frame = fotograma_de(d);
				x->mezcla = d->blend;
				x->inst = inst;
				continue;
			}
			apunta_lote(&gp.g[alfa < 1.0f ? G_VELADO : G_OPACO], malla, tex, p, fotograma_de(d),
				d->alpha_test && tex && tex->calada, q & 1, &inst);
		}
	}
	return n;
}

/* Junta las instancias de los tres grupos, ordenadas por lotes, y las de lo que se mezcla en el
 * bufer del fotograma. */
static void sube_instancias(void)
{
	unsigned n = 0, k;
	int q;

	for (q = 0; q < GRUPOS; q++)
		n += gp.g[q].n;
	if (n + gp.n_trans > gp.caben_inst) {
		gp.caben_inst = n + n / 2 + gp.n_trans * 2;
		gp.inst = (instancia *)ee_realloc(gp.inst, gp.caben_inst * sizeof *gp.inst);
	}
	n = 0;
	for (q = 0; q < GRUPOS; q++) {
		grupo *g = &gp.g[q];

		for (k = 0; k < g->n_lotes; k++) {
			g->lotes[k].empieza = n;
			n += g->lotes[k].n;
			g->lotes[k].n = 0;
		}
		for (k = 0; k < g->n; k++) {
			lote *l = &g->lotes[g->de[k]];

			gp.inst[l->empieza + l->n++] = g->datos[k];
		}
	}
	for (k = 0; k < gp.n_trans; k++) {
		gp.trans[k].empieza = n;
		gp.inst[n++] = gp.trans[k].inst;
	}
	if (gp.instancias && n) { /* si no, cada una se da al dibujarla */
		gl.BindBuffer(GL_ARRAY_BUFFER, gp.bufer_inst);
		gl.BufferData(GL_ARRAY_BUFFER, (ptrdiff_t)(n * sizeof *gp.inst), gp.inst, GL_STREAM_DRAW);
	}
}

static void apunta_malla(const recurso *m, int frame, int con_normal)
{
	size_t de = (size_t)frame * m->n_verts * sizeof(vertice);

	gl.BindBuffer(GL_ARRAY_BUFFER, m->a);
	gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, m->b);
	apunta(A_POS, 3, GL_FLOAT, 0, sizeof(vertice), de + offsetof(vertice, x));
	if (con_normal) {
		/* con los cuatro: tres bytes no es un formato de Direct3D, y donde OpenGL va por encima de
		 * el, cada llamada rehace los vertices en la CPU */
		apunta(A_NORMAL, 4, GL_BYTE, 1, sizeof(vertice), de + offsetof(vertice, normal));
	}
	apunta(A_UV, 2, GL_FLOAT, 0, sizeof(vertice), de + offsetof(vertice, u));
}

static void da_instancia(const instancia *i)
{
	gl.VertexAttrib4fv(A_FILA0, i->fila);
	gl.VertexAttrib4fv(A_FILA1, i->fila + 4);
	gl.VertexAttrib4fv(A_FILA2, i->fila + 8);
	gl.VertexAttrib4fv(A_COLOR, i->color);
}

/* `n` instancias seguidas del mismo tramo. */
static void lanza(uint32_t primero, uint32_t cuantos, unsigned empieza, unsigned n)
{
	unsigned k;

	if (!gp.instancias) {
		for (k = 0; k < n; k++) {
			da_instancia(&gp.inst[empieza + k]);
			dibuja(primero, cuantos);
		}
		return;
	}
	gl.BindBuffer(GL_ARRAY_BUFFER, gp.bufer_inst);
	for (k = 0; k < 4; k++)
		apunta(A_FILA0 + k, 4, GL_FLOAT, 0, sizeof(instancia), empieza * sizeof(instancia) +
			k * 4 * sizeof(float));
	gl.DrawElementsInstanced(GL_TRIANGLES, (int)cuantos, GL_UNSIGNED_SHORT, (const char *)NULL +
		primero * sizeof(unsigned short), (int)n);
	gp.medida.llamadas++;
	gp.medida.triangulos += (unsigned long)(cuantos / 3) * n;
}

/* Las instancias avanzan de una en una mientras se dibujan modelos. */
static void reparte_instancias(int si)
{
	unsigned k;

	for (k = 0; gp.instancias && k < 4; k++)
		gl.VertexAttribDivisor(A_FILA0 + k, si ? 1u : 0u);
}

static void prepara_modelos(const programa *p)
{
	static const float uno[3] = { 1.0f, 1.0f, 1.0f };
	float luz[3], ambiente, difusa, cielo[3], rebote[3], sol[3];
	int k, con_cielo = ee_render_get_sky(cielo, rebote, sol);

	usa(p);
	ee_render_get_light(luz, &ambiente, &difusa);
	if (!con_cielo)
		for (k = 0; k < 3; k++) {
			cielo[k] = rebote[k] = ambiente;
			sol[k] = difusa * uno[k];
		}
	gl.Uniform3fv(p->sol_de, 1, luz);
	gl.Uniform3fv(p->cielo, 1, cielo);
	gl.Uniform3fv(p->rebote, 1, rebote);
	gl.Uniform3fv(p->sol, 1, sol);
	gl.Uniform1f(p->tope, con_cielo ? EE_LUZ_TOPE : 1.0f);
	pon_textura(T_VELO, gp.hay_velo ? gp.tex_velo : gp.blanca);
}

static void pinta_lotes(const grupo *g, const programa *p, int velado)
{
	int modo = -1, caras = 0, cobertura = 0;
	unsigned k, tex = 0;

	for (k = 0; k < g->n_lotes; k++) {
		const lote *l = &g->lotes[k];
		unsigned t = l->tex ? l->tex->a : gp.blanca;
		int cubre = l->recorte && gp.muestras > 1 && !gp.sin_suavizar && !velado;

		if (modo != l->recorte) {
			modo = l->recorte;
			gl.Uniform4f(p->modo, modo ? 1.0f : 0.0f, cubre ? 1.0f : 0.0f, 0.0f, 0.0f);
		}
		if (cubre != cobertura) {
			cobertura = cubre;
			(cubre ? gl.Enable : gl.Disable)(GL_SAMPLE_ALPHA_TO_COVERAGE);
		}
		if (l->gemelas != caras) {
			caras = l->gemelas;
			(caras ? gl.Enable : gl.Disable)(GL_CULL_FACE);
		}
		if (t != tex)
			pon_textura(T_TEX, tex = t);
		apunta_malla(l->malla, l->frame, 1);
		lanza(l->primero, l->cuantos, l->empieza, l->n);
	}
	if (cobertura)
		gl.Disable(GL_SAMPLE_ALPHA_TO_COVERAGE);
	if (caras)
		gl.Disable(GL_CULL_FACE);
}

/* ----------------------------------------------------------------- sombras */

static int prepara_mapa(int lado)
{
	if (gp.sombra_lado >= lado)
		return 1;
	if (!gp.fbo_sombra) {
		gl.GenFramebuffers(1, &gp.fbo_sombra);
		gl.GenRenderbuffers(1, &gp.prof_sombra);
		gl.GenTextures(1, &gp.tex_sombra);
	}
	pon_textura(T_TEX, gp.tex_sombra);
	gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, lado, lado, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
	filtra(0, 0);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	gl.BindRenderbuffer(GL_RENDERBUFFER, gp.prof_sombra);
	gl.RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, lado, lado);
	gl.BindFramebuffer(GL_FRAMEBUFFER, gp.fbo_sombra);
	gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gp.tex_sombra, 0);
	gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, gp.prof_sombra);
	gp.sombra_lado = gl.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE ? lado : 0;
	gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
	return gp.sombra_lado != 0;
}

static void pinta_mapa_sombras(void)
{
	const grupo *g = &gp.g[G_SOMBRA];
	const ee_sombras *s = &gp.encuadre;
	int lado = s->ancho > s->alto ? s->ancho : s->alto, recorte = -1;
	unsigned k;

	/* de sobra, para no rehacerlo con cada movimiento */
	if (!prepara_mapa(lado <= 1024 ? 1024 : lado <= 2048 ? 2048 : lado)) {
		gp.hay_sombra = 0;
		return;
	}
	gl.BindFramebuffer(GL_FRAMEBUFFER, gp.fbo_sombra);
	gl.Viewport(0, 0, gp.sombra_lado, gp.sombra_lado);
	gl.ClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	usa(&gp.sombra);
	gl.Uniform4f(gp.sombra.mapa, s->x0, s->y0, 2.0f / (s->texel * (float)gp.sombra_lado),
		2.0f / (s->texel * (float)gp.sombra_lado));
	gl.Uniform2f(gp.sombra.corre, s->corre_x, s->corre_y);
	reparte_instancias(1);
	for (k = 0; k < g->n_lotes; k++) {
		const lote *l = &g->lotes[k];

		if (l->recorte != recorte) {
			recorte = l->recorte;
			gl.Uniform1f(gp.sombra.recorte, recorte ? 1.0f : 0.0f);
		}
		pon_textura(T_TEX, l->tex ? l->tex->a : gp.blanca);
		apunta_malla(l->malla, l->frame, 0);
		lanza(l->primero, l->cuantos, l->empieza, l->n);
	}
	reparte_instancias(0);
	suelta_atributos();
	gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
}

/* ---------------------------------------------------------- imagenes sueltas */

static punto *pide_puntos(punto **lista, unsigned *n, unsigned *caben, unsigned cuantos)
{
	punto *p;

	if (*n + cuantos > *caben) {
		*caben = (*n + cuantos) * 2;
		*lista = (punto *)ee_realloc(*lista, *caben * sizeof **lista);
	}
	p = *lista + *n;
	*n += cuantos;
	memset(p, 0, cuantos * sizeof *p);
	return p;
}

static void pon_color(punto *p, unsigned color, float alfa)
{
	p->color[0] = (unsigned char)(color >> 16);
	p->color[1] = (unsigned char)(color >> 8);
	p->color[2] = (unsigned char)color;
	p->color[3] = (unsigned char)((alfa < 0.0f ? 0.0f : alfa > 1.0f ? 1.0f : alfa) * 255.0f + 0.5f);
}

/* Punto del mundo en coordenadas de recorte. */
static void recorta(const float p[3], float o[4])
{
	const float *m = gp.todo.m;
	int k;

	for (k = 0; k < 4; k++)
		o[k] = m[k * 4] * p[0] + m[k * 4 + 1] * p[1] + m[k * 4 + 2] * p[2] + m[k * 4 + 3];
}

/* Sigue el ultimo monton de imagenes si lleva la misma textura. */
static void apunta_puntos(const recurso *tex, unsigned cuantos)
{
	transparente *x = gp.n_trans ? &gp.trans[gp.n_trans - 1] : NULL;

	if (!x || x->malla || x->tex != tex) {
		x = nuevo_transparente();
		x->tex = tex;
		x->primero = gp.n_puntos - cuantos;
	}
	x->cuantos += cuantos;
}

static const int dos_triangulos[6] = { 0, 1, 2, 0, 2, 3 };

void ee_gpu_imagen(const ee_image *img, int suma, const unsigned char *tinte, const float pos[3],
		float lado, float alfa, unsigned semilla)
{
	const recurso *tex;
	float c[4], w, cerca, z;
	unsigned color = tinte ? (unsigned)tinte[0] << 16 | (unsigned)tinte[1] << 8 | tinte[2] : 0xffffffu;
	punto *p;
	int k;

	recorta(pos, c);
	w = c[3];
	if (w < 0.2f || alfa <= 0.0f || !(tex = textura_de(img)))
		return;
	/* un poco hacia la camara, para que el suelo no la corte por la mitad */
	cerca = w - 0.35f * lado;
	cerca = cerca < 0.15f ? 0.15f : cerca;
	z = (-gp.proy.m[10] * cerca + gp.proy.m[11]) / cerca * w;
	p = pide_puntos(&gp.puntos, &gp.n_puntos, &gp.caben_puntos, 6);
	for (k = 0; k < 6; k++, p++) {
		int e = dos_triangulos[k], der = e == 1 || e == 2, aba = e >= 2;

		p->sitio[0] = c[0] + (der ? 0.5f : -0.5f) * lado * gp.proy.m[0];
		p->sitio[1] = c[1] + (aba ? -0.5f : 0.5f) * lado * gp.proy.m[5];
		p->sitio[2] = z;
		p->sitio[3] = w;
		p->uv[0] = der != (int)(semilla & 1u) ? 1.0f : 0.0f;
		p->uv[1] = aba != (int)(semilla >> 1 & 1u) ? 1.0f : 0.0f;
		p->mundo[0] = pos[0];
		p->mundo[1] = pos[1];
		p->mundo[2] = suma ? 1.0f : 0.0f;
		pon_color(p, color, alfa);
	}
	apunta_puntos(tex, 6);
}

void ee_gpu_trazo(const float a[3], const float b[3], unsigned color, float alfa)
{
	float p[4], q[4], dx, dy, l;
	punto *o;
	int k;

	recorta(a, p);
	recorta(b, q);
	if (p[3] < 0.2f || q[3] < 0.2f)
		return;
	/* perpendicular al trazo, de medio pixel */
	dx = (q[0] / q[3] - p[0] / p[3]) * (float)gp.ancho;
	dy = (q[1] / q[3] - p[1] / p[3]) * (float)gp.alto;
	l = sqrtf(dx * dx + dy * dy);
	if (!(l > 0.0f))
		return;
	dx /= l;
	dy /= l;
	o = pide_puntos(&gp.puntos, &gp.n_puntos, &gp.caben_puntos, 6);
	for (k = 0; k < 6; k++, o++) {
		int e = dos_triangulos[k];
		const float *c = e == 0 || e == 3 ? p : q, *m = e == 0 || e == 3 ? a : b;
		float lado = e < 2 ? 1.0f : -1.0f;

		o->sitio[0] = c[0] - lado * dy / (float)gp.ancho * c[3];
		o->sitio[1] = c[1] + lado * dx / (float)gp.alto * c[3];
		o->sitio[2] = c[2];
		o->sitio[3] = c[3];
		o->mundo[0] = m[0];
		o->mundo[1] = m[1];
		pon_color(o, color, alfa);
	}
	apunta_puntos(NULL, 6);
}

void ee_gpu_mancha(const float p[4][3], unsigned color, float alfa)
{
	const float igual[4] = { alfa, alfa, alfa, alfa };

	ee_gpu_mancha_degradada(p, color, igual);
}

void ee_gpu_mancha_degradada(const float p[4][3], unsigned color, const float alfa[4])
{
	punto *o = pide_puntos(&gp.manchas, &gp.n_manchas, &gp.caben_manchas, 6);
	int k;

	for (k = 0; k < 6; k++, o++) {
		const float *m = p[dos_triangulos[k]];

		recorta(m, o->sitio);
		o->mundo[0] = m[0];
		o->mundo[1] = m[1];
		pon_color(o, color, alfa[dos_triangulos[k]]);
	}
}

static void sube_puntos(const punto *p, unsigned n)
{
	gl.BindBuffer(GL_ARRAY_BUFFER, gp.bufer_puntos);
	gl.BufferData(GL_ARRAY_BUFFER, (ptrdiff_t)(n * sizeof *p), p, GL_STREAM_DRAW);
}

static void apunta_imagenes(void)
{
	usa(&gp.imagen);
	pon_textura(T_VELO, gp.hay_velo ? gp.tex_velo : gp.blanca);
	gl.BindBuffer(GL_ARRAY_BUFFER, gp.bufer_puntos);
	apunta(A_POS, 4, GL_FLOAT, 0, sizeof(punto), offsetof(punto, sitio));
	apunta(A_UV, 2, GL_FLOAT, 0, sizeof(punto), offsetof(punto, uv));
	apunta(A_COLOR, 4, GL_UNSIGNED_BYTE, 1, sizeof(punto), offsetof(punto, color));
	apunta(A_NORMAL, 3, GL_FLOAT, 0, sizeof(punto), offsetof(punto, mundo));
}

static void pinta_puntos(unsigned primero, unsigned n)
{
	gl.DrawArrays(GL_TRIANGLES, (int)primero, (int)n);
	gp.medida.llamadas++;
	gp.medida.triangulos += n / 3;
}

static void pinta_transparentes(void)
{
	unsigned k;
	int que = -1; /* 0, imagenes; 1, modelos */

	if (!gp.n_trans)
		return;
	if (gp.n_puntos)
		sube_puntos(gp.puntos, gp.n_puntos);
	gl.Enable(GL_BLEND);
	gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	gl.DepthMask(0);
	for (k = 0; k < gp.n_trans; k++) {
		const transparente *x = &gp.trans[k];
		int modelo = x->malla != NULL;

		if (que != modelo) {
			que = modelo;
			suelta_atributos();
			reparte_instancias(modelo);
			if (modelo)
				prepara_modelos(&gp.modelo);
			else
				apunta_imagenes();
		}
		pon_textura(T_TEX, x->tex ? x->tex->a : gp.blanca);
		if (!modelo) {
			pinta_puntos(x->primero, x->cuantos);
			continue;
		}
		gl.Uniform4f(gp.modelo.modo, 0.0f, 0.0f, x->mezcla == EE_BLEND_ALPHA ? 1.0f : 0.0f,
			x->mezcla == EE_BLEND_ADD ? 1.0f : 0.0f);
		(x->mezcla == EE_BLEND_ALPHA ? gl.Enable : gl.Disable)(GL_CULL_FACE);
		apunta_malla(x->malla, x->frame, 1);
		lanza(x->primero, x->cuantos, x->empieza, 1);
	}
	reparte_instancias(0);
	gl.Disable(GL_CULL_FACE);
	gl.DepthMask(1);
	gl.Disable(GL_BLEND);
	suelta_atributos();
}

/* --------------------------------------------------------------- fotograma */

void ee_gpu_empieza(int ancho, int alto, const ee_camera *cam, float aspecto)
{
	int k;

	gp.vuelta++;
	gp.ancho = ancho;
	gp.alto = alto;
	gp.cam = *cam;
	gp.aspecto = aspecto;
	ee_view_matrix(cam, &gp.vista);
	ee_proj_matrix(cam, aspecto, &gp.proy);
	ee_mat4_mul(&gp.todo, &gp.proy, &gp.vista);
	for (k = 0; k < 16; k++)
		gp.columnas[k] = gp.todo.m[(k & 3) * 4 + (k >> 2)];
	gp.mapa = NULL;
	gp.hay_velo = gp.hay_sombra = 0;
	gp.velo_escala[0] = gp.velo_escala[1] = 1.0f;
	memset(&gp.encuadre, 0, sizeof gp.encuadre);
	for (k = 0; k < GRUPOS; k++) {
		gp.g[k].n = gp.g[k].n_lotes = 0;
		memset(gp.g[k].cubo, 0, sizeof gp.g[k].cubo);
	}
	gp.n_puntos = gp.n_manchas = gp.n_trans = 0;
	memset(&gp.medida, 0, sizeof gp.medida);
	gp.medida.instancias = gp.instancias;
	gp.fondo = 0x141a1eu;
}

void ee_gpu_fondo(uint32_t color)
{
	gp.fondo = color;
}

void ee_gpu_suelo(const ee_suelo *s, float tiempo)
{
	gp.mapa = s && s->z ? s : NULL;
	gp.tiempo = tiempo;
}

void ee_gpu_niebla(const unsigned char *velo, int columnas, int filas, float celda)
{
	if (!velo || columnas <= 0 || filas <= 0)
		return;
	pon_textura(T_VELO, gp.tex_velo);
	if (gp.velo_w != columnas || gp.velo_h != filas) {
		gl.TexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, columnas, filas, 0, GL_LUMINANCE,
			GL_UNSIGNED_BYTE, velo);
		filtra(0, 0);
		gp.velo_w = columnas;
		gp.velo_h = filas;
	} else {
		gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, columnas, filas, GL_LUMINANCE, GL_UNSIGNED_BYTE, velo);
	}
	gp.velo_escala[0] = 1.0f / (celda * (float)columnas);
	gp.velo_escala[1] = 1.0f / (celda * (float)filas);
	gp.hay_velo = 1;
}

void ee_gpu_sombras(const ee_sombras *encuadre)
{
	gp.encuadre = *encuadre;
	gp.hay_sombra = encuadre->ancho > 0;
}

void ee_gpu_suaviza(int si)
{
	gp.sin_suavizar = !si;
}

void ee_gpu_pinta(void)
{
	gp.pintada = 1;
	if (!gp.es && gp.muestras > 1)
		(gp.sin_suavizar ? gl.Disable : gl.Enable)(GL_MULTISAMPLE);
	gl.Disable(GL_BLEND);
	gl.Enable(GL_DEPTH_TEST);
	gl.DepthFunc(GL_LESS);
	gl.DepthMask(1);
	gl.ColorMask(1, 1, 1, 1);
	gl.CullFace(GL_BACK);
	sube_instancias();
	if (gp.hay_sombra)
		pinta_mapa_sombras();
	gl.Viewport(0, 0, gp.ancho, gp.alto);
	gl.ClearColor((float)(gp.fondo >> 16 & 255u) / 255.0f, (float)(gp.fondo >> 8 & 255u) / 255.0f,
		(float)(gp.fondo & 255u) / 255.0f, 1.0f);
	gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	if (gp.mapa)
		pinta_suelo();
	if (gp.n_manchas) {
		sube_puntos(gp.manchas, gp.n_manchas);
		apunta_imagenes();
		pon_textura(T_TEX, gp.blanca);
		gl.Enable(GL_BLEND);
		gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		gl.Disable(GL_DEPTH_TEST);
		pinta_puntos(0, gp.n_manchas);
		gl.Enable(GL_DEPTH_TEST);
		gl.Disable(GL_BLEND);
		suelta_atributos();
	}
	if (gp.g[G_OPACO].n || gp.g[G_VELADO].n) {
		prepara_modelos(&gp.modelo);
		reparte_instancias(1);
		pinta_lotes(&gp.g[G_OPACO], &gp.modelo, 0);
		if (gp.g[G_VELADO].n) {
			/* primero solo la profundidad: de cada uno se ve lo de delante */
			gl.ColorMask(0, 0, 0, 0);
			pinta_lotes(&gp.g[G_VELADO], &gp.modelo, 1);
			gl.ColorMask(1, 1, 1, 1);
			gl.DepthFunc(GL_LEQUAL);
			gl.Enable(GL_BLEND);
			gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
			pinta_lotes(&gp.g[G_VELADO], &gp.modelo, 1);
			gl.Disable(GL_BLEND);
			gl.DepthFunc(GL_LESS);
		}
		reparte_instancias(0);
		suelta_atributos();
	}
	pinta_transparentes();
}

void ee_gpu_capa(const unsigned char *rgba, int ancho, int alto, int ventana_w, int ventana_h)
{
	gl.Viewport(0, 0, ventana_w, ventana_h);
	if (!gp.pintada) { /* sin escena debajo */
		gl.ClearColor(0.0f, 0.0f, 0.0f, 1.0f);
		gl.Clear(GL_COLOR_BUFFER_BIT);
	}
	gp.pintada = 0;
	pon_textura(T_TEX, gp.tex_capa);
	if (gp.capa_w != ancho || gp.capa_h != alto) {
		gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, ancho, alto, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
		filtra(0, 0);
		gp.capa_w = ancho;
		gp.capa_h = alto;
	} else {
		gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, ancho, alto, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
	}
	gl.Disable(GL_DEPTH_TEST);
	gl.Enable(GL_BLEND);
	gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	usa(&gp.capa);
	gl.BindBuffer(GL_ARRAY_BUFFER, gp.bufer_capa);
	apunta(A_POS, 2, GL_FLOAT, 0, 0, 0);
	gl.DrawArrays(GL_TRIANGLES, 0, 3);
	gl.Disable(GL_BLEND);
	gl.Enable(GL_DEPTH_TEST);
}

void ee_gpu_lee(unsigned char *rgba, int ancho, int alto)
{
	unsigned char *fila = (unsigned char *)ee_malloc((size_t)ancho * 4);
	size_t paso = (size_t)ancho * 4, k;
	int y;

	gl.PixelStorei(GL_PACK_ALIGNMENT, 1);
	gl.ReadPixels(0, 0, ancho, alto, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
	for (y = 0; y < alto / 2; y++) {
		unsigned char *a = rgba + (size_t)y * paso, *b = rgba + (size_t)(alto - 1 - y) * paso;

		memcpy(fila, a, paso);
		memcpy(a, b, paso);
		memcpy(b, fila, paso);
	}
	for (k = 3; k < paso * (size_t)alto; k += 4)
		rgba[k] = 255;
	free(fila);
}

void ee_gpu_espera(void)
{
	gl.Finish();
}

void ee_gpu_mide(ee_gpu_medida *m)
{
	*m = gp.medida;
}

/* ------------------------------------------------------------- abrir y cerrar */

static unsigned compila(unsigned tipo, const char *const *partes, int n, char *error, size_t n_error)
{
	unsigned s = gl.CreateShader(tipo);
	int bien = 0;

	gl.ShaderSource(s, n, partes, NULL);
	gl.CompileShader(s);
	gl.GetShaderiv(s, GL_COMPILE_STATUS, &bien);
	if (!bien) {
		char log[400] = "";

		gl.GetShaderInfoLog(s, (int)sizeof log - 1, NULL, log);
		snprintf(error, n_error, "shader: %.300s", log);
		gl.DeleteShader(s);
		return 0;
	}
	return s;
}

static int crea_programa(programa *p, const char *cabecera, const char *vs, const char *fs,
		int con_velo, char *error, size_t n_error)
{
	static const struct {
		const char *nombre;
		unsigned sitio;
	} sitios[] = {
		{ "a_pos", A_POS }, { "a_sitio", A_POS }, { "a_normal", A_NORMAL }, { "a_mundo", A_NORMAL },
		{ "a_uv", A_UV }, { "a_luz", A_UV }, { "a_fila0", A_FILA0 }, { "a_fila1", A_FILA1 },
		{ "a_fila2", A_FILA2 }, { "a_color", A_COLOR }, { "a_peso0", A_COLOR }, { "a_peso1", A_PESO1 }
	};
	const char *version = gp.es ? "#version 100\n" : "#version 120\n";
	const char *precision = gp.es ? "precision highp float;\n" : "";
	const char *v[] = { version, cabecera, precision, comun_src, vs };
	const char *f[] = { version, cabecera, precision, comun_src, con_velo ? niebla_src : "", fs };
	static const int unidades[EE_SUELO_CAPAS_GRUPO] = { 0, 1, 2, 3, 4, 5 };
	unsigned a, b;
	size_t k;
	int bien = 0, capas;

	a = compila(GL_VERTEX_SHADER, v, 5, error, n_error);
	b = a ? compila(GL_FRAGMENT_SHADER, f, 6, error, n_error) : 0;
	if (!a || !b)
		return -1;
	p->id = gl.CreateProgram();
	gl.AttachShader(p->id, a);
	gl.AttachShader(p->id, b);
	for (k = 0; k < sizeof sitios / sizeof *sitios; k++)
		if (strstr(vs, sitios[k].nombre))
			gl.BindAttribLocation(p->id, sitios[k].sitio, sitios[k].nombre);
	gl.LinkProgram(p->id);
	gl.DeleteShader(a);
	gl.DeleteShader(b);
	gl.GetProgramiv(p->id, GL_LINK_STATUS, &bien);
	if (!bien) {
		char log[400] = "";

		gl.GetProgramInfoLog(p->id, (int)sizeof log - 1, NULL, log);
		snprintf(error, n_error, "programa: %.300s", log);
		return -1;
	}
	gl.UseProgram(p->id);
#define U(campo) p->campo = gl.GetUniformLocation(p->id, "u_" #campo)
	U(vista); U(ojo); U(velo_escala); U(tex); U(origen); U(hay_agua); U(sombra_mapa);
	U(sombra_corre); U(sombra_lado); U(celdas); U(brillo); U(sol_de); U(cielo); U(rebote); U(sol);
	U(modo); U(tope); U(mapa); U(corre); U(recorte);
#undef U
	if (p->tex >= 0)
		gl.Uniform1i(p->tex, T_TEX);
	gl.Uniform1i(gl.GetUniformLocation(p->id, "u_velo"), T_VELO);
	gl.Uniform1i(gl.GetUniformLocation(p->id, "u_agua"), T_AGUA);
	gl.Uniform1i(gl.GetUniformLocation(p->id, "u_sombra"), T_SOMBRA);
	capas = gl.GetUniformLocation(p->id, "u_capa");
	if (capas >= 0 && strstr(cabecera, "CAPAS"))
		gl.Uniform1iv(capas, atoi(strstr(cabecera, "CAPAS") + 5), unidades);
	return 0;
}

static unsigned textura_lisa(const unsigned char color[4])
{
	unsigned t;

	gl.GenTextures(1, &t);
	pon_textura(T_TEX, t);
	gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, color);
	filtra(0, 1);
	return t;
}

static int hay_extension(const char *lista, const char *nombre)
{
	size_t n = strlen(nombre);

	while (lista && (lista = strstr(lista, nombre)) != NULL) {
		if (lista[n] == ' ' || lista[n] == '\0')
			return 1;
		lista += n;
	}
	return 0;
}

static int busca_funciones(ee_gpu_busca busca, char *error, size_t n_error)
{
#define F(vuelta, nombre, argumentos) \
	if (!pon_funcion(&gl.nombre, busca, #nombre, "") && !pon_funcion(&gl.nombre, busca, #nombre, "EXT")) { \
		snprintf(error, n_error, "falta gl%s", #nombre); \
		return -1; \
	}
	FUNCIONES
#undef F
	return 0;
}

int ee_gpu_abre(ee_gpu_busca busca, char *error, size_t n_error)
{
	static const unsigned char blanco[4] = { 255, 255, 255, 255 }, negro[4] = { 0, 0, 0, 0 };
	static const float triangulo[6] = { -1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f };
	static const char *const sufijo[] = { "", "ARB", "EXT", "ANGLE" };
	static const int capas[4] = { 0, 1, 3, 6 };
	const char *version, *extensiones, *quien, *numero;
	char cabecera[128];
	int unidades = 0, k, con_fwidth;

	memset(&gl, 0, sizeof gl);
	memset(&gp, 0, sizeof gp);
	if (busca_funciones(busca, error, n_error) != 0)
		return -1;
	version = (const char *)gl.GetString(GL_VERSION);
	quien = (const char *)gl.GetString(GL_RENDERER);
	extensiones = (const char *)gl.GetString(GL_EXTENSIONS);
	if (!version) {
		snprintf(error, n_error, "no hay contexto de OpenGL");
		return -1;
	}
	/* los errores que haya dejado quien ha abierto la ventana no son nuestros */
	for (k = 0; k < 16 && gl.GetError(); k++)
		;
	gp.es = !strncmp(version, "OpenGL ES", 9);
	numero = gp.es ? version + 9 : version;
	while (*numero && !(*numero >= '0' && *numero <= '9'))
		numero++;
	gl.GetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &unidades);
	snprintf(gp.nombre, sizeof gp.nombre, "%.90s, %.60s", quien ? quien : "?", version);
	if (atoi(numero) < 2 || unidades < TEXTURAS) {
		snprintf(error, n_error, "%.150s: hace falta OpenGL 2.1 u OpenGL ES 2.0 y %d texturas a la vez",
			gp.nombre, (int)TEXTURAS);
		return -1;
	}
	for (k = 0; k < 4 && !gp.instancias; k++)
		gp.instancias = pon_funcion(&gl.VertexAttribDivisor, busca, "VertexAttribDivisor", sufijo[k]) &&
			pon_funcion(&gl.DrawElementsInstanced, busca, "DrawElementsInstanced", sufijo[k]);
	/* que la funcion aparezca no quiere decir que se pueda usar */
	if (atoi(numero) < 3 && !hay_extension(extensiones, "GL_ARB_instanced_arrays") &&
		!hay_extension(extensiones, "GL_EXT_instanced_arrays") &&
		!hay_extension(extensiones, "GL_ANGLE_instanced_arrays"))
		gp.instancias = 0;
	if (getenv("EE_GPU_SIN_INSTANCIAS"))
		gp.instancias = 0;
	if (hay_extension(extensiones, "GL_EXT_texture_filter_anisotropic")) {
		gl.GetFloatv(GL_MAX_ANISOTROPY, &gp.anisotropia);
		gp.anisotropia = gp.anisotropia < 4.0f ? gp.anisotropia : 4.0f;
	}
	gl.GetIntegerv(GL_SAMPLES, &gp.muestras);
	con_fwidth = !gp.es || hay_extension(extensiones, "GL_OES_standard_derivatives");
	if (!con_fwidth)
		gp.muestras = 0;

	gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
	gl.Disable(GL_DITHER);
	for (k = 0; k < 4; k++) {
		snprintf(cabecera, sizeof cabecera, "#define CAPAS %d\n", capas[k]);
		if (crea_programa(&gp.suelo[k], cabecera, suelo_vs, suelo_fs, 1, error, n_error) != 0)
			goto mal;
	}
	if (crea_programa(&gp.modelo, !con_fwidth ? "" : gp.es ?
			"#extension GL_OES_standard_derivatives : enable\n#define CON_FWIDTH\n" :
			"#define CON_FWIDTH\n", modelo_vs, modelo_fs, 1, error, n_error) != 0 ||
		crea_programa(&gp.sombra, "", sombra_vs, sombra_fs, 0, error, n_error) != 0 ||
		crea_programa(&gp.imagen, "", imagen_vs, imagen_fs, 1, error, n_error) != 0 ||
		crea_programa(&gp.capa, "", capa_vs, capa_fs, 0, error, n_error) != 0)
		goto mal;
	gp.blanca = textura_lisa(blanco);
	gp.negra = textura_lisa(negro);
	gl.GenTextures(1, &gp.tex_capa);
	gl.GenTextures(1, &gp.tex_velo);
	gl.GenBuffers(1, &gp.bufer_inst);
	gl.GenBuffers(1, &gp.bufer_puntos);
	gl.GenBuffers(1, &gp.bufer_capa);
	gl.BindBuffer(GL_ARRAY_BUFFER, gp.bufer_capa);
	gl.BufferData(GL_ARRAY_BUFFER, sizeof triangulo, triangulo, GL_STATIC_DRAW);
	gp.abierta = 1;
	k = (int)gl.GetError();
	if (k) {
		snprintf(error, n_error, "%.150s: error %#x al preparar", gp.nombre, (unsigned)k);
		goto mal;
	}
	return 0;
mal:
	ee_gpu_cierra();
	return -1;
}

const char *ee_gpu_nombre(void)
{
	return gp.nombre;
}

int ee_gpu_es_software(void)
{
	static const char *const nombres[] = { "llvmpipe", "softpipe", "SwiftShader", "Software", "GDI Generic",
		"Basic Render" };
	size_t k;

	for (k = 0; k < sizeof nombres / sizeof *nombres; k++)
		if (strstr(gp.nombre, nombres[k]))
			return 1;
	return 0;
}

void ee_gpu_olvida(void)
{
	unsigned k;

	if (!gp.abierta)
		return;
	suelta_suelo(NULL);
	for (k = 0; k < CUBOS; k++)
		while (gp.cubo[k]) {
			recurso *r = gp.cubo[k];

			gp.cubo[k] = r->siguiente;
			if (r->es_malla) {
				gl.DeleteBuffers(1, &r->a);
				gl.DeleteBuffers(1, &r->b);
				free(r->tramos);
			} else {
				gl.DeleteTextures(1, &r->a);
			}
			free(r);
		}
}

void ee_gpu_cierra(void)
{
	programa *p[8];
	int k;

	ee_gpu_olvida();
	for (k = 0; k < 4; k++)
		p[k] = &gp.suelo[k];
	p[4] = &gp.modelo;
	p[5] = &gp.sombra;
	p[6] = &gp.imagen;
	p[7] = &gp.capa;
	for (k = 0; k < 8; k++)
		if (p[k]->id)
			gl.DeleteProgram(p[k]->id);
	if (gp.abierta) {
		gl.DeleteTextures(1, &gp.blanca);
		gl.DeleteTextures(1, &gp.negra);
		gl.DeleteTextures(1, &gp.tex_capa);
		gl.DeleteTextures(1, &gp.tex_velo);
		gl.DeleteBuffers(1, &gp.bufer_inst);
		gl.DeleteBuffers(1, &gp.bufer_puntos);
		gl.DeleteBuffers(1, &gp.bufer_capa);
	}
	if (gp.fbo_sombra) {
		gl.DeleteFramebuffers(1, &gp.fbo_sombra);
		gl.DeleteRenderbuffers(1, &gp.prof_sombra);
		gl.DeleteTextures(1, &gp.tex_sombra);
	}
	for (k = 0; k < GRUPOS; k++) {
		free(gp.g[k].lotes);
		free(gp.g[k].datos);
		free(gp.g[k].de);
	}
	free(gp.puntos);
	free(gp.manchas);
	free(gp.trans);
	free(gp.inst);
	memset(&gp, 0, sizeof gp);
}
