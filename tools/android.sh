#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Genera los APK de Android en _tmp/android/. No llevan datos del juego. Ver docs/ANDROID.md.
#
# Uso: tools/android.sh [ABI...]     arm64-v8a (lo normal), x86_64 (emulador) y armeabi-v7a
#
# Por el entorno, si no estan donde siempre:
#   ANDROID_SDK   SDK con build-tools, platforms y ndk (~/.local/android-sdk)
#   ANDROID_NDK   NDK 28 o parecido (el ultimo de ANDROID_SDK/ndk)
#   JAVA_HOME     un JDK, de Java 8 o posterior: hace falta javac, no basta con java
#   SDL_FUENTES   SDL2-2.32.10.tar.gz oficial; si no hay ninguno, se descarga
#   EE_CLAVE      almacen de claves con el que se firma (~/.local/share/motor-ee/depuracion.keystore)
set -euo pipefail
raiz=$(cd "$(dirname "$0")/.." && pwd)
salida=$raiz/_tmp/android
falla() { echo "android: $*" >&2; exit 1; }

SDL_VERSION=2.32.10
SDL_SUMA=5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165
API=26
sdk=${ANDROID_SDK:-$HOME/.local/android-sdk}
ndk=${ANDROID_NDK:-$(ls -d "$sdk"/ndk/* 2>/dev/null | sort -V | tail -1)}
[ -d "$ndk/toolchains/llvm" ] || falla "no encuentro el NDK: pon su carpeta en ANDROID_NDK"
llvm=$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin
plataforma=$(ls -d "$sdk"/platforms/android-* 2>/dev/null | sort -V | tail -1)
[ -f "$plataforma/android.jar" ] || falla "falta una plataforma en $sdk/platforms"

# --- Java: con uno anterior al 11 hay que usar un d8 que todavia lo admita (build-tools 33) ---
jdk=${JAVA_HOME:-}
if [ ! -x "$jdk/bin/javac" ]; then
	javac=$(command -v javac || ls "$HOME"/.local/*/jdk*/bin/javac "$HOME"/.local/share/*/jdk*/bin/javac \
		/usr/lib/jvm/*/bin/javac 2>/dev/null | head -1 || true)
	[ -n "$javac" ] || falla "falta javac: pon un JDK en JAVA_HOME"
	jdk=$(cd "$(dirname "$(readlink -f "$javac")")/.." && pwd)
fi
export JAVA_HOME=$jdk PATH=$jdk/bin:$PATH
herramientas=
for h in $(ls -d "$sdk"/build-tools/* 2>/dev/null | sort -Vr); do
	if "$h/d8" --version >/dev/null 2>&1; then herramientas=$h; break; fi
done
[ -n "$herramientas" ] || falla "ningun d8 de $sdk/build-tools funciona con $jdk"

# --- SDL2, de su tar oficial y con la suma comprobada ---
mkdir -p "$salida"
sdl=$salida/SDL2-$SDL_VERSION
if [ ! -f "$sdl/.completo" ]; then
	tar=${SDL_FUENTES:-$sdk/descarga/sdl/SDL2-$SDL_VERSION.tar.gz}
	if [ ! -f "$tar" ]; then
		tar=$salida/SDL2-$SDL_VERSION.tar.gz
		[ -f "$tar" ] || curl -fL -o "$tar" \
			"https://github.com/libsdl-org/SDL/releases/download/release-$SDL_VERSION/SDL2-$SDL_VERSION.tar.gz"
	fi
	echo "$SDL_SUMA  $tar" | sha256sum -c --quiet - || falla "la suma de $tar no es la de SDL $SDL_VERSION"
	rm -rf "$sdl"
	tar xzf "$tar" -C "$salida"
	mkdir -p "$sdl/cabeceras"
	ln -sfn ../include "$sdl/cabeceras/SDL2"
	touch "$sdl/.completo"
fi

# --- Clave de depuracion, fuera del repositorio ---
clave=${EE_CLAVE:-$HOME/.local/share/motor-ee/depuracion.keystore}
if [ ! -f "$clave" ]; then
	mkdir -p "$(dirname "$clave")"
	(umask 077; keytool -genkeypair -keystore "$clave" -storepass android -keypass android -alias depuracion \
		-keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Motor EE depuracion" 2>/dev/null)
fi

# --- Parte de Java, comun a todos ---
java=$salida/java
rm -rf "$java"
mkdir -p "$java/clases" "$java/gen"
"$herramientas/aapt2" compile --dir "$raiz/android/res" -o "$java/res.zip"
"$herramientas/aapt2" link -o "$java/base.apk" -I "$plataforma/android.jar" \
	--manifest "$raiz/android/AndroidManifest.xml" --java "$java/gen" \
	--min-sdk-version $API --target-sdk-version 34 "$java/res.zip"
"$jdk/bin/javac" -nowarn -source 8 -target 8 -encoding UTF-8 -bootclasspath "$plataforma/android.jar:$herramientas/core-lambda-stubs.jar" \
	-d "$java/clases" $(find "$raiz/android/java" "$java/gen" "$sdl/android-project/app/src/main/java" \
	-name '*.java') 2>&1 | grep -v -E '^(warning|Note|[0-9]+ warning)' || true
[ -f "$java/clases/org/motoree/juego/Juego.class" ] || falla "no se ha podido compilar la parte de Java"
"$herramientas/d8" --release --min-api $API --lib "$plataforma/android.jar" --output "$java" \
	$(find "$java/clases" -name '*.class')

# --- Uno por procesador ---
[ $# -gt 0 ] || set -- arm64-v8a
for abi; do
	case $abi in
	arm64-v8a) cc=$llvm/aarch64-linux-android$API-clang ;;
	x86_64) cc=$llvm/x86_64-linux-android$API-clang ;;
	armeabi-v7a) cc=$llvm/armv7a-linux-androideabi$API-clang ;;
	*) falla "no conozco el procesador $abi" ;;
	esac
	obra=$salida/$abi
	if [ ! -f "$obra/sdl/libSDL2.so" ]; then
		# sin las rutas de este equipo dentro de la biblioteca
		cmake -S "$sdl" -B "$obra/sdl" -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
			-DANDROID_ABI="$abi" -DANDROID_PLATFORM=android-$API -DCMAKE_BUILD_TYPE=Release \
			-DCMAKE_C_FLAGS="-ffile-prefix-map=$salida=." -DCMAKE_CXX_FLAGS="-ffile-prefix-map=$salida=." \
			-DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST=OFF >"$obra-sdl.txt" 2>&1 &&
			cmake --build "$obra/sdl" -j"${HILOS:-8}" >>"$obra-sdl.txt" 2>&1 ||
			falla "no se ha podido compilar SDL: $obra-sdl.txt"
	fi
	make -C "$raiz" --no-print-directory -s -j"${HILOS:-8}" android-so ANDROID_CC="$cc" ANDROID_OBRA="$obra/motor" \
		ANDROID_SDL_CABECERAS="$sdl/cabeceras" ANDROID_SDL_LIB="$obra/sdl"
	rm -rf "$obra/apk"
	mkdir -p "$obra/apk/lib/$abi"
	cp "$java/base.apk" "$obra/sin-firma.apk"
	cp "$java/classes.dex" "$obra/apk/"
	mkdir -p "$obra/apk/assets"
	cp "$raiz/LICENSE" "$obra/apk/assets/LICENSE.txt"
	cp "$sdl/LICENSE.txt" "$obra/apk/assets/LICENSE-SDL2.txt"
	cp "$obra/motor/libmain.so" "$obra/sdl/libSDL2.so" "$obra/apk/lib/$abi/"
	"$llvm/llvm-strip" --strip-unneeded "$obra/apk/lib/$abi"/*.so
	(cd "$obra/apk" && zip -q -r -X "$obra/sin-firma.apk" classes.dex assets &&
		zip -q -r -X -0 "$obra/sin-firma.apk" lib) # sin comprimir: se cargan desde el propio APK
	apk=$salida/motor-ee-$abi.apk
	"$herramientas/zipalign" -f -p 4 "$obra/sin-firma.apk" "$obra/alineado.apk"
	"$herramientas/apksigner" sign --ks "$clave" --ks-pass pass:android --key-pass pass:android \
		--ks-key-alias depuracion --out "$apk" "$obra/alineado.apk"
	rm -f "$obra/sin-firma.apk" "$obra/alineado.apk" "$apk.idsig"
	# que no se cuele nada del juego
	if unzip -l "$apk" | grep -i -E '\.(ssa|scn|sst|cem|mp3|wav|dat)$'; then
		rm -f "$apk"
		falla "el APK llevaba datos del juego"
	fi
	echo "$apk ($(du -h "$apk" | cut -f1))"
done
