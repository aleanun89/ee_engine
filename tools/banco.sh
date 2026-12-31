#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Mide el rendimiento en unas escenas fijas (docs/RENDIMIENTO.md).
#
#   EE_BASE=".../Empire Earth/Data" bash tools/banco.sh [escena...]
#
# Escenas: normal, ocho, 500, 2000 y 8800 (todas si no se dice ninguna).
# BIN    carpeta de los programas (build)
# TAMANO ventana (1920x1080)
# CUADROS fotogramas por escena (30)
# DIBUJO --software (de fabrica) o --gpu; en WSL, GALLIUM_DRIVER=d3d12 llega a la tarjeta
# EE_HILOS hilos de dibujo (los del procesador)
#
# Va de una en una a proposito: dos medidas a la vez se estorban. Con el equipo ocupado
# en otra cosa, los tiempos no valen.
set -u
cd "$(dirname "$0")/.." || exit 2
BIN=${BIN:-build} TAMANO=${TAMANO:-1920x1080} CUADROS=${CUADROS:-30} DIBUJO=${DIBUJO:---software}
if [ ! -f "${EE_BASE:-}/data.ssa" ]; then
	echo "falta EE_BASE: la carpeta Data del juego" >&2
	exit 2
fi
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT
"$BIN/ee-mapa" --semilla 7 --tamano 3 --jugadores 2 --scn "$T/dos.scn" > "$T/mapa.txt" 2>&1 &&
	"$BIN/ee-mapa" --semilla 7 --tamano 5 --jugadores 8 --scn "$T/ocho.scn" >> "$T/mapa.txt" 2>&1 ||
	{ cat "$T/mapa.txt" >&2; exit 1; }

# mide ESCENA MAPA PASOS DISTANCIA [opciones]
mide() {
	local escena=$1 mapa=$2 pasos=$3 distancia=$4
	shift 4
	echo "== $escena"
	"$BIN/ee-play" "$T/$mapa.scn" --assets "$EE_BASE/data.ssa" --escaramuza --epoch 10 \
		--limite-unidades 9000 --tamano "$TAMANO" --distancia "$distancia" --pasos "$pasos" \
		--banco "$CUADROS" "$DIBUJO" --captura "$T/$escena.png" "$@" > "$T/$escena.txt" 2>&1 ||
		{ tail -5 "$T/$escena.txt"; fallos=1; return; }
	grep -E '^(banco|GPU|dibujo|paso)' "$T/$escena.txt"
}

fallos=0
[ $# -gt 0 ] || set -- normal ocho 500 2000 8800
for e in "$@"; do
	case $e in
	normal) mide normal dos 600 28 ;;
	ocho) mide ocho ocho 3000 28 --jugadores 8 --exploracion explorado ;;
	500|2000|8800) mide "$e" dos 100 28 --banco-unidades "$e" ;;
	*) echo "escena desconocida: $e" >&2; exit 2 ;;
	esac
done
exit $fallos
