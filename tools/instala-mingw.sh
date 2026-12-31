#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Prepara lo que necesita `make win64` en Ubuntu o Debian, sin administrador:
# el compilador MinGW-w64 de los paquetes de la distribucion y SDL2 para MinGW
# de su pagina oficial. Queda todo en una carpeta del usuario; el sistema no cambia.
set -euo pipefail

destino=${MINGW_DIR:-$HOME/.local/opt/mingw-ee}
version=2.32.10
suma=83a5d74012311edc3c0d40ea6faecbe57ad692aa033fa5dc273cc937e3938ff2
fichero=SDL2-devel-$version-mingw.tar.gz

for programa in apt-get dpkg-deb curl sha256sum tar; do
	command -v "$programa" >/dev/null || { echo "instala-mingw: falta $programa" >&2; exit 1; }
done
mkdir -p "$destino/paquetes" "$destino/sdl"

if [ ! -x "$destino/usr/bin/x86_64-w64-mingw32-gcc-win32" ]; then
	echo "== Compilador MinGW-w64"
	cd "$destino/paquetes"
	apt-get download binutils-mingw-w64-x86-64 mingw-w64-common mingw-w64-x86-64-dev \
		gcc-mingw-w64-base gcc-mingw-w64-x86-64-win32-runtime gcc-mingw-w64-x86-64-win32
	for paquete in *.deb; do
		dpkg-deb -x "$paquete" "$destino"
	done
fi

if [ ! -f "$destino/sdl/SDL2-$version/x86_64-w64-mingw32/bin/SDL2.dll" ]; then
	echo "== SDL2 $version"
	cd "$destino/sdl"
	curl -fL -o "$fichero" "https://github.com/libsdl-org/SDL/releases/download/release-$version/$fichero"
	echo "$suma  $fichero" | sha256sum -c -
	tar xzf "$fichero"
fi
echo "== Listo en $destino: ya se puede usar make win64 y make portable"
