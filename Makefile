# SPDX-License-Identifier: GPL-3.0-only
# Motor libre para Empire Earth.
#
#   make            compila las herramientas en build/ (64 bits)
#   make check32    compila y enlaza las herramientas en build32/ (32 bits)
#   make verifica   comprueba el motor con los datos del juego (tools/verifica.sh)
#   make win64      compila ee-play.exe en build-win/ (ver tools/instala-mingw.sh)
#   make portable   monta portable/ con el motor y tu copia del juego (tools/portable.sh)
#   make android    genera el APK de Android (tools/android.sh; docs/ANDROID.md)
#   make GLES=1     ademas compila el backend opcional de OpenGL ES 2.0 (EGL)
#   make clean

CC ?= cc
CFLAGS ?= -std=c99 -O3 -Wall -Wextra -Wno-unused-parameter
CFLAGS32 ?= $(CFLAGS)
CPPFLAGS += -Iinclude -D_FILE_OFFSET_BITS=64
# Para que la partida salga igual en cualquier procesador y compilador (docs/LAN.md): sin fundir
# multiplicacion y suma, que es lo normal en ARM, y con las fmaxf y fminf de src/red-partida.c.
# Va aparte de CFLAGS a proposito: quien los cambie no tiene que perderlo.
CPPFLAGS += -ffp-contract=off -Dfmaxf=ee_fmaxf -Dfminf=ee_fminf
LDFLAGS ?=
# Hilos de dibujo (src/hilos.c); en Windows usan su API y no hace falta nada.
HILOS := -pthread

SDL_CFLAGS := $(shell sdl2-config --cflags 2>/dev/null)
SDL_LIBS := $(shell sdl2-config --libs 2>/dev/null)

# Backend acelerado opcional. Sin GLES=1 el backend se compila como aviso y
# las compilaciones de 64 y 32 bits no cambian; con GLES=1 hace falta EGL y
# GLES 2.0 (en 32 bits, sus versiones de 32 bits).
GLES ?= 0
GLES_LIBS :=
ifeq ($(GLES),1)
CPPFLAGS += -DEE_HAVE_GLES
GLES_LIBS := -lEGL -lGLESv2
endif

BUILD ?= build
CORE_SRC := $(wildcard src/*.c)
CORE_OBJ := $(patsubst src/%.c,$(BUILD)/%.o,$(CORE_SRC))
HEADERS := $(wildcard include/ee/*.h) $(wildcard src/*.h) $(wildcard tools/*.h)
TOOLS := ee-inspect ee-tex ee-model ee-view ee-scn ee-play ee-gles ee-mapa ee-reglas ee-alianzas ee-guardado \
	ee-sonidos ee-civ ee-religion ee-red ee-guion
# ee-play esta repartido en varios ficheros (interfaz comun en tools/ee-play.h).
PLAY_SRC := ee-play ee-play-modelos ee-play-hud ee-play-terreno ee-play-escena \
	ee-play-miniaturas ee-play-menu ee-play-pruebas ee-play-mar ee-play-pruebas-mar \
	ee-play-pruebas-colas ee-play-pruebas-mejoras \
	ee-play-efectos ee-play-pruebas-animaciones \
	ee-play-niebla ee-play-pruebas-niebla ee-play-sonido ee-play-musica ee-play-partidas ee-play-translucidos \
	ee-play-civs ee-play-zonas ee-play-pruebas-civs ee-play-diplomacia ee-play-red ee-play-pruebas-red \
	ee-play-poderes ee-play-pruebas-poderes ee-play-tecnologias ee-play-banco ee-play-gpu \
	ee-play-religion ee-play-pruebas-religion ee-play-navega ee-play-pruebas-espacio ee-play-maravillas \
	ee-play-pruebas-maravillas ee-play-tactil ee-play-ejercito ee-play-pruebas-ejercito \
	ee-play-campana ee-play-misiones ee-play-pruebas-campana ee-play-nuclear ee-play-trucos ee-play-punteros
PLAY_OBJ := $(patsubst %,$(BUILD)/%.o,$(PLAY_SRC))
PLAY_OBJ32 := $(patsubst %,$(BUILD)32/%.o,$(PLAY_SRC))
BINS := $(addprefix $(BUILD)/,$(TOOLS))

all: $(BINS)

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/%.o: src/%.c $(HEADERS) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

$(BUILD)/%.o: tools/%.c $(HEADERS) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(SDL_CFLAGS) -c -o $@ $<

$(BUILD)/ee-inspect: $(BUILD)/ee-inspect.o $(CORE_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)/ee-tex: $(BUILD)/ee-tex.o $(CORE_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)/ee-model: $(BUILD)/ee-model.o $(CORE_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)/ee-scn: $(BUILD)/ee-scn.o $(CORE_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)/ee-mapa: $(BUILD)/ee-mapa.o $(CORE_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)/ee-reglas: $(BUILD)/ee-reglas.o $(CORE_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)/ee-alianzas: $(BUILD)/ee-alianzas.o $(CORE_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)/ee-sonidos: $(BUILD)/ee-sonidos.o $(CORE_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)/ee-guardado: $(BUILD)/ee-guardado.o $(CORE_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ -lm $(GLES_LIBS)

$(BUILD)/ee-civ: $(BUILD)/ee-civ.o $(CORE_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)/ee-religion: $(BUILD)/ee-religion.o $(CORE_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)/ee-red: $(BUILD)/ee-red.o $(CORE_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)/ee-guion: $(BUILD)/ee-guion.o $(BUILD)/ee-guion-juega.o $(BUILD)/ee-guion-pruebas.o $(CORE_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)/ee-play: $(PLAY_OBJ) $(CORE_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS) $(SDL_LIBS)

# Comprobacion funcional del backend de OpenGL ES; sin GLES=1 solo dice que no
# esta compilado.
$(BUILD)/ee-gles: $(BUILD)/ee-gles.o $(CORE_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

# El visor usa SDL2 solo para abrir la ventana y presentar el bufer; el
# rasterizado es propio (src/render.c). Sin SDL2 se compila solo el modo de
# salida a PNG, que no necesita ventana.
$(BUILD)/ee-view: $(BUILD)/ee-view.o $(CORE_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS) $(SDL_LIBS)

# Objetivo de 32 bits: se compilan y enlazan las herramientas en build32/.
# Necesita las bibliotecas de 32 bits (gcc-multilib). El visor se compila sin
# SDL2 porque no hay SDL2 de 32 bits instalado: queda solo el modo --png.
CORE_OBJ32 := $(patsubst src/%.c,$(BUILD)32/%.o,$(CORE_SRC))

$(BUILD)32:
	mkdir -p $(BUILD)32

# SSE2 evita diferencias por precision intermedia x87 frente al objetivo de 64 bits.
$(BUILD)32/%.o: src/%.c $(HEADERS) | $(BUILD)32
	$(CC) -m32 $(CPPFLAGS) $(CFLAGS32) -msse2 -mfpmath=sse -c -o $@ $<

$(BUILD)32/%.o: tools/%.c $(HEADERS) | $(BUILD)32
	$(CC) -m32 $(CPPFLAGS) $(CFLAGS32) -msse2 -mfpmath=sse -DEE_NO_SDL -c -o $@ $<

$(BUILD)32/ee-inspect: $(BUILD)32/ee-inspect.o $(CORE_OBJ32)
	$(CC) -m32 $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)32/ee-tex: $(BUILD)32/ee-tex.o $(CORE_OBJ32)
	$(CC) -m32 $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)32/ee-model: $(BUILD)32/ee-model.o $(CORE_OBJ32)
	$(CC) -m32 $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)32/ee-scn: $(BUILD)32/ee-scn.o $(CORE_OBJ32)
	$(CC) -m32 $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)32/ee-mapa: $(BUILD)32/ee-mapa.o $(CORE_OBJ32)
	$(CC) -m32 $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)32/ee-reglas: $(BUILD)32/ee-reglas.o $(CORE_OBJ32)
	$(CC) -m32 $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)32/ee-alianzas: $(BUILD)32/ee-alianzas.o $(CORE_OBJ32)
	$(CC) -m32 $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)32/ee-sonidos: $(BUILD)32/ee-sonidos.o $(CORE_OBJ32)
	$(CC) -m32 $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)32/ee-guardado: $(BUILD)32/ee-guardado.o $(CORE_OBJ32)
	$(CC) -m32 $(LDFLAGS) -o $@ $^ -lm $(GLES_LIBS)

$(BUILD)32/ee-civ: $(BUILD)32/ee-civ.o $(CORE_OBJ32)
	$(CC) -m32 $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)32/ee-religion: $(BUILD)32/ee-religion.o $(CORE_OBJ32)
	$(CC) -m32 $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)32/ee-red: $(BUILD)32/ee-red.o $(CORE_OBJ32)
	$(CC) -m32 $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)32/ee-guion: $(BUILD)32/ee-guion.o $(BUILD)32/ee-guion-juega.o $(BUILD)32/ee-guion-pruebas.o $(CORE_OBJ32)
	$(CC) -m32 $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)32/ee-play: $(PLAY_OBJ32) $(CORE_OBJ32)
	$(CC) -m32 $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)32/ee-gles: $(BUILD)32/ee-gles.o $(CORE_OBJ32)
	$(CC) -m32 $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

$(BUILD)32/ee-view: $(BUILD)32/ee-view.o $(CORE_OBJ32)
	$(CC) -m32 $(LDFLAGS) -o $@ $^ -lm $(HILOS) $(GLES_LIBS)

check32: $(addprefix $(BUILD)32/,$(TOOLS))
	file $(BUILD)32/ee-inspect $(BUILD)32/ee-view

verifica:
	bash tools/verifica.sh

# Ejecutable de Windows de 64 bits, con MinGW-w64 y SDL2 para MinGW. Se buscan en
# el PATH y en la carpeta que prepara tools/instala-mingw.sh.
MINGW_DIR ?= $(HOME)/.local/opt/mingw-ee
MINGW ?= $(firstword $(shell command -v x86_64-w64-mingw32-gcc) \
	$(wildcard $(MINGW_DIR)/usr/bin/x86_64-w64-mingw32-gcc-win32))
WINDRES ?= $(firstword $(shell command -v x86_64-w64-mingw32-windres) \
	$(wildcard $(MINGW_DIR)/usr/bin/x86_64-w64-mingw32-windres))
SDL_WIN ?= $(lastword $(wildcard $(MINGW_DIR)/sdl/SDL2-*/x86_64-w64-mingw32))
WIN := build-win
WIN_OBJ := $(patsubst %,$(WIN)/%.o,$(PLAY_SRC)) $(patsubst src/%.c,$(WIN)/%.o,$(CORE_SRC))

win64: comprueba-mingw $(WIN)/ee-play.exe $(WIN)/SDL2.dll

comprueba-mingw:
	@test -n "$(MINGW)" -a -n "$(WINDRES)" -a -n "$(SDL_WIN)" || \
		{ echo "falta MinGW o su SDL2: bash tools/instala-mingw.sh" >&2; exit 1; }

$(WIN):
	mkdir -p $(WIN)

$(WIN)/%.o: src/%.c $(HEADERS) | $(WIN)
	$(MINGW) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

$(WIN)/%.o: tools/%.c $(HEADERS) | $(WIN)
	$(MINGW) $(CPPFLAGS) $(CFLAGS) -I$(SDL_WIN)/include -I$(SDL_WIN)/include/SDL2 -c -o $@ $<

$(WIN)/recursos.o: tools/ee-play.rc tools/ee-play.manifest | $(WIN)
	$(WINDRES) -I tools $< $@

$(WIN)/ee-play.exe: $(WIN_OBJ) $(WIN)/recursos.o
	$(MINGW) $(LDFLAGS) -o $@ $^ -L$(SDL_WIN)/lib -static-libgcc -lmingw32 -lSDL2main -lSDL2 -lm -lws2_32 -lsecur32

$(WIN)/SDL2.dll: | $(WIN)
	cp $(SDL_WIN)/bin/SDL2.dll $@

# Android (tools/android.sh, que da las rutas): el motor entero como biblioteca, que es como la
# carga SDL. Lleva los mismos CPPFLAGS que lo demas; sin ellos la partida en red se separa.
ANDROID_OBRA ?= _tmp/android/motor
# Avisos que solo da clang, sobre cosas que estan asi a proposito.
ANDROID_AVISOS := -Wno-invalid-source-encoding -Wno-string-concatenation -Wno-gnu-null-pointer-arithmetic
ANDROID_OBJ := $(patsubst %,$(ANDROID_OBRA)/%.o,$(PLAY_SRC)) $(patsubst src/%.c,$(ANDROID_OBRA)/%.o,$(CORE_SRC))

android:
	@bash tools/android.sh $(ABI)

android-so: $(ANDROID_OBRA)/libmain.so

$(ANDROID_OBRA):
	mkdir -p $(ANDROID_OBRA)

$(ANDROID_OBRA)/%.o: src/%.c $(HEADERS) | $(ANDROID_OBRA)
	$(ANDROID_CC) $(CPPFLAGS) $(CFLAGS) $(ANDROID_AVISOS) -fPIC -c -o $@ $<

$(ANDROID_OBRA)/%.o: tools/%.c $(HEADERS) | $(ANDROID_OBRA)
	$(ANDROID_CC) $(CPPFLAGS) $(CFLAGS) $(ANDROID_AVISOS) -fPIC -I$(ANDROID_SDL_CABECERAS) -c -o $@ $<

$(ANDROID_OBRA)/libmain.so: $(ANDROID_OBJ)
	$(ANDROID_CC) $(LDFLAGS) -shared -Wl,-soname,libmain.so -Wl,-z,defs -Wl,-z,max-page-size=16384 \
		-o $@ $^ -L$(ANDROID_SDL_LIB) -lSDL2 -lm

# JUEGO y SALIDA llegan por el entorno: admiten espacios y barras de Windows.
portable: export EE_PORTABLE_JUEGO = $(value JUEGO)
portable: export EE_PORTABLE_SALIDA = $(value SALIDA)
portable: export EE_PORTABLE_MUSICA = $(value MUSICA)
portable:
	@bash tools/portable.sh $${EE_PORTABLE_JUEGO:+--juego "$$EE_PORTABLE_JUEGO"} \
		$${EE_PORTABLE_SALIDA:+--salida "$$EE_PORTABLE_SALIDA"} \
		$${EE_PORTABLE_MUSICA:+--musica "$$EE_PORTABLE_MUSICA"}

clean:
	rm -rf $(BUILD) $(BUILD)32

.PHONY: all check32 verifica win64 comprueba-mingw portable android android-so clean
