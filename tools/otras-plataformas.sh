#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# La misma partida, calculada como en un Mac o un movil: con clang, con las cuentas fundidas que ARM
# permite y con `char` sin signo. Todas tienen que dar la misma huella que la compilacion normal.
# Con el NDK en ANDROID_NDK y qemu-aarch64-static, tambien el codigo ARM de Android.
# Imita el procesador; no sustituye a probarlo en uno de verdad.
# Uso: tools/otras-plataformas.sh DATA.SSA [ee-red de referencia, build/ee-red]
[ $# -ge 1 ] || { echo "uso: $0 DATA.SSA [EE-RED]" >&2; exit 2; }
cd "$(dirname "$0")/.." || exit 2
datos=$1; normal=${2:-build/ee-red}
command -v clang >/dev/null || { echo "falta clang: no se comprueba"; exit 0; }
[ "$(uname -m)" = x86_64 ] && grep -qw fma /proc/cpuinfo || { echo "hace falta un x86 con FMA"; exit 0; }
t=$(mktemp -d) || exit 2
trap 'rm -rf "$t"' EXIT
avisos=$(sed -n 's/^CPPFLAGS += \(-ffp-contract.*\)/\1/p' Makefile)
fuentes=$(ls src/*.c | grep -v gles)
partida=(--simula --aleatorio 0 0 0 5 --jugadores 4 0000 --epoca 7 --minutos 5 --assets "$datos")
declare -A opciones=([clang]="" [fundidas]="-march=x86-64-v3" [char]="-funsigned-char -march=x86-64-v3")
for n in "${!opciones[@]}"; do
	(clang -std=c99 -O2 -w -Iinclude $avisos ${opciones[$n]} $fuentes tools/ee-red.c -lm -pthread -o "$t/$n" &&
		{ "$t/$n" --calculo; "$t/$n" "${partida[@]}"; } >"$t/$n.txt" 2>&1) &
done
arm=$(ls "$ANDROID_NDK"/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android26-clang 2>/dev/null)
if [ -n "$arm" ] && command -v qemu-aarch64-static >/dev/null; then
	opciones[android-arm64]=
	("$arm" -static -std=c99 -O3 -w -Iinclude $avisos $fuentes tools/ee-red.c -lm -o "$t/arm" &&
		{ qemu-aarch64-static "$t/arm" --calculo; qemu-aarch64-static "$t/arm" "${partida[@]}"; } \
		>"$t/android-arm64.txt" 2>&1) &
fi
{ "$normal" --calculo; "$normal" "${partida[@]}"; } >"$t/normal.txt" 2>&1 || { cat "$t/normal.txt"; exit 1; }
wait
mal=0
for n in "${!opciones[@]}"; do
	if cmp -s "$t/normal.txt" "$t/$n.txt"; then echo "bien: $n"; else echo "FALLO: $n"; diff "$t/normal.txt" "$t/$n.txt"; mal=1; fi
done
exit $mal
