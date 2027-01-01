#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Verificacion completa del motor con los datos del juego del usuario.
#
#   tools/verifica.sh            (o make verifica)
#
# Compila desde cero en 64 y 32 bits en un directorio temporal, sin tocar build/
# ni build32/, y exige 0 avisos. Despues lanza cada comprobacion en los dos
# anchos: las dos tienen que terminar bien y dar la misma salida byte a byte. Las que
# acaban en «(solo 64 bits)» se lanzan una vez.
#
# Variables:
#   EE_BASE    directorio Data del juego base
#   EE_AOC     directorio Data de The Art of Conquest
#   TAREAS     comprobaciones simultaneas (por defecto, la mitad de los nucleos, max. 8)
#   CONSERVA=1 no borra el directorio temporal (registros en registros/)
#
# Los fallos ya conocidos estan en tools/verifica-conocidos.txt. Termina con 1
# si hay un fallo nuevo o si uno conocido ya no se reproduce tal como consta, y con
# 2 si faltan los datos.
set -u -o pipefail

RAIZ=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
CONOCIDOS=$RAIZ/tools/verifica-conocidos.txt
export LC_ALL=C.UTF-8

# Una comprobacion: NOMBRE HERRAMIENTA ARGUMENTOS... En los argumentos, @SALIDA@
# es un fichero propio de cada ancho, que tambien se compara.
if [ "${1:-}" = --una ]; then
	nombre=$2
	herramienta=$3
	shift 3
	id=$(printf '%s' "$nombre" | md5sum | cut -c1-16)
	reg=$EE_TMP/registros/$id
	codigos=
	anchos="64 32" bien=" 0 0"
	case $nombre in *"(solo 64 bits)") anchos=64 bien=" 0" ;; esac
	for ancho in $anchos; do
		dir=$EE_TMP/b
		[ $ancho = 32 ] && dir=$EE_TMP/b32
		mkdir -p "$reg.$ancho"
		# el directorio de trabajo es el de cada ancho: asi las rutas de
		# salida que se imprimen son iguales
		# y sin tocar los ajustes ni las partidas de quien lo lanza
		(cd "$reg.$ancho" && XDG_DATA_HOME="$EE_TMP/xdg/$id.$ancho" timeout 300 "$dir/$herramienta" "${@//@SALIDA@/salida.png}") \
			> "$reg.$ancho/texto" 2>&1
		codigos="$codigos $?"
	done
	estado=OK
	[ "$codigos" = "$bien" ] || estado="codigos de salida ($anchos bits):$codigos"
	[ "$anchos" = 64 ] || diff -rq "$reg.64" "$reg.32" > /dev/null || estado="salida distinta en 64 y 32 bits"
	esperado=
	[ -f "$CONOCIDOS" ] && esperado=$(awk -F'|' -v n="$nombre" '$1 == n { print $2; exit }' "$CONOCIDOS")
	if [ -n "$esperado" ]; then
		if [ "$estado" = "codigos de salida (64 32 bits): 1 1" ] && grep -qF -- "$esperado" "$reg.64/texto"; then
			estado=CONOCIDO
		else
			estado="el fallo conocido ya no se reproduce igual ($estado)"
		fi
	fi
	printf '%s|%s|%s\n' "$estado" "$nombre" "$reg" > "$reg.estado"
	exit 0
fi

DATOS=$RAIZ/input_share/EmpireEarth
export EE_BASE=${EE_BASE:-$DATOS/Empire Earth/Data}
export EE_AOC=${EE_AOC:-$DATOS/Empire Earth - The Art of Conquest/Data}
for f in "$EE_BASE/data.ssa" "$EE_AOC/data.ssa"; do
	if [ ! -f "$f" ]; then
		echo "faltan los datos del juego: $f (usa EE_BASE y EE_AOC)" >&2
		exit 2
	fi
done
nucleos=$(nproc)
TAREAS=${TAREAS:-$(( nucleos / 2 < 1 ? 1 : nucleos / 2 > 8 ? 8 : nucleos / 2 ))}
EE_TMP=$(mktemp -d "${TMPDIR:-/tmp}/ee-verifica.XXXXXX") || exit 2
export EE_TMP
mkdir "$EE_TMP/registros"
limpia() {
	if [ "${CONSERVA:-0}" = 1 ]; then
		echo "registros: $EE_TMP/registros"
	else
		rm -rf "$EE_TMP"
	fi
}
trap limpia EXIT

echo "== compilacion limpia (64 y 32 bits)"
if ! make -C "$RAIZ" BUILD="$EE_TMP/b" -j"$TAREAS" all check32 > "$EE_TMP/make.txt" 2>&1; then
	tail -40 "$EE_TMP/make.txt"
	echo "FALLO: no compila"
	exit 1
fi
# los avisos de reloj son de make con discos de Windows, no del compilador
if grep -vE 'Clock skew|modification time' "$EE_TMP/make.txt" | grep -E 'warning:|warning \['; then
	echo "FALLO: hay avisos de compilacion"
	exit 1
fi

# Cada comprobacion es una lista de campos acabados en NUL; al final se anade una
# linea vacia como separador y se lanzan en paralelo.
n=0
encola() {
	printf '%s\0' "$@" > "$EE_TMP/tarea.$n"
	n=$((n + 1))
}
encola "economia" ee-play --economy-check "$EE_BASE/data.ssa"
encola "inspect base" ee-inspect "$EE_BASE/data.ssa" verify
encola "inspect aoc" ee-inspect "$EE_AOC/data.ssa" verify
encola "tex base" ee-tex "$EE_BASE/data.ssa" --verify
encola "tex aoc" ee-tex "$EE_AOC/data.ssa" --verify
encola "model base" ee-model "$EE_BASE/data.ssa" --verify
encola "model aoc" ee-model "$EE_AOC/data.ssa" --verify
# las reglas sueltas: epocas, granjas, tiros contra murallas y plan del rival
encola "reglas base" ee-reglas "$EE_BASE/data.ssa"
encola "reglas aoc" ee-reglas "$EE_AOC/data.ssa"
# alianzas, victoria, envios, colores, salidas y tipos de jugador automatico
encola "alianzas base" ee-alianzas "$EE_BASE/data.ssa"
encola "alianzas aoc" ee-alianzas "$EE_AOC/data.ssa"
# civilizaciones: valores, .civ de ida y vuelta, presupuesto y ficheros rotos
encola "civilizaciones base" ee-civ "$EE_BASE/data.ssa" --prueba
encola "civilizaciones aoc" ee-civ "$EE_AOC/data.ssa" --prueba
encola "civilizaciones partida base" ee-civ "$EE_BASE/data.ssa" --partida
encola "civilizaciones partida aoc" ee-civ "$EE_AOC/data.ssa" --partida
encola "religion base" ee-religion "$EE_BASE/data.ssa"
encola "religion aoc" ee-religion "$EE_AOC/data.ssa"
encola "religion partida base" ee-religion "$EE_BASE/data.ssa" partida
encola "religion partida aoc" ee-religion "$EE_AOC/data.ssa" partida
encola "robots partida base" ee-religion "$EE_BASE/data.ssa" robots
encola "robots partida aoc" ee-religion "$EE_AOC/data.ssa" robots
# guardar en el minuto 3, cargar y seguir hasta el 6: igual que sin parar, y el mismo fichero
# en los dos anchos
encola "guardado tierra" ee-guardado --check --aleatorio 1 0 0 5 --assets "$EE_BASE/data.ssa" \
	--minutos 3 6 --epoca 6 --niebla 3 --danos 200 --salida @SALIDA@
encola "guardado mar" ee-guardado --check --aleatorio 1 0 2 7 --assets "$EE_AOC/data.ssa" \
	--also "$EE_BASE/data.ssa" --minutos 3 6 --epoca 11 --niebla 2 --danos 200 --salida @SALIDA@
encola "guardado cuatro jugadores" ee-guardado --check --aleatorio 2 0 2 5 --assets "$EE_BASE/data.ssa" \
	--jugadores 4 1122 0444 --epoca-final 8 --minutos 3 6 --epoca 6 --niebla 3 --danos 200 --salida @SALIDA@
encola "guardado ocho jugadores" ee-guardado --check --aleatorio 3 0 4 8 --assets "$EE_BASE/data.ssa" \
	--jugadores 8 00000000 01234012 --minutos 3 6 --epoca 3 --niebla 3 --danos 100 --salida @SALIDA@
encola "guardado civilizaciones" ee-guardado --check --aleatorio 2 0 2 5 --assets "$EE_AOC/data.ssa" \
	--also "$EE_BASE/data.ssa" --jugadores 4 0000 0444 --minutos 2 4 --epoca 8 --niebla 3 --danos 200 \
	--civs "Assyrian Empire,Byzantine Rome,France,Ottoman Empire" --salida @SALIDA@
encola "guardado poderes tardios" ee-guardado --check --aleatorio 2 0 2 5 --assets "$EE_AOC/data.ssa" \
	--also "$EE_BASE/data.ssa" --jugadores 4 0000 0444 --minutos 2 4 --epoca 12 --niebla 3 --danos 200 \
	--civs "Great Britain,Japan,Italy,Novaya Russia" --salida @SALIDA@
encola "guardado poderes tempranos" ee-guardado --check --aleatorio 2 0 2 5 --assets "$EE_AOC/data.ssa" \
	--also "$EE_BASE/data.ssa" --jugadores 4 0000 0444 --minutos 2 4 --epoca 4 --niebla 3 --danos 200 \
	--civs "Austria,Classical Greece,Korea,China" --salida @SALIDA@
encola "guardado ocultacion y mercado" ee-guardado --check --aleatorio 2 0 2 5 --assets "$EE_AOC/data.ssa" \
	--also "$EE_BASE/data.ssa" --jugadores 4 0000 0444 --minutos 2 4 --epoca 12 --niebla 3 --danos 200 \
	--civs "Babylon,Franks,Rebel Forces,United States" --salida @SALIDA@
encola "guardado torre y cruzados" ee-guardado --check --aleatorio 2 0 2 5 --assets "$EE_AOC/data.ssa" \
	--also "$EE_BASE/data.ssa" --jugadores 4 0000 0444 --minutos 2 4 --epoca 4 --niebla 3 --danos 200 \
	--civs "Babylon,Franks,Rebel Forces,Classical Greece" --salida @SALIDA@
encola "guardado misiles de la IA" ee-guardado --check --aleatorio 2 0 2 5 --assets "$EE_AOC/data.ssa" \
	--also "$EE_BASE/data.ssa" --jugadores 4 0000 0444 --minutos 2 4 --epoca 13 --niebla 3 --danos 200 \
	--civs "Novaya Russia,United States,Rebel Forces,Novaya Russia" --salida @SALIDA@
encola "guardado maravillas" ee-guardado --check --aleatorio 2 0 2 5 --assets "$EE_BASE/data.ssa" \
	--jugadores 4 1122 0444 --maravillas 2 --maravillas-minutos 3 --minutos 2 4 --epoca 7 --niebla 3 --danos 100 --salida @SALIDA@
# partidas en red dentro de un proceso: cada jugador simula la suya y todas tienen que dar la misma huella
encola "red calculo" ee-red --calculo
encola "red cuatro" ee-red --check --aleatorio 0 0 0 5 --jugadores 4 0000 --assets "$EE_BASE/data.ssa" --minutos 1 --libres
encola "red poderes" ee-red --check --aleatorio 2 0 2 5 --jugadores 6 112200 --personas 3 --assets "$EE_AOC/data.ssa" \
	--also "$EE_BASE/data.ssa" --epoca 13 --niebla 3 --minutos 2 --libres \
	--civs "Novaya Russia,Rebel Forces,Japan,China,United States,Korea"
encola "red armas" ee-red --check --aleatorio 0 0 0 5 --jugadores 2 00 --assets "$EE_AOC/data.ssa" \
	--also "$EE_BASE/data.ssa" --epoca 12 --armas --minutos 1
encola "guardado armas" ee-guardado --check --aleatorio 0 0 0 5 --assets "$EE_AOC/data.ssa" \
	--also "$EE_BASE/data.ssa" --jugadores 2 00 04 --epoca 12 --armas --minutos 1 2 --niebla 3 --danos 100 --salida @SALIDA@
encola "red maravillas" ee-red --check --aleatorio 1 0 0 5 --jugadores 4 0000 --assets "$EE_AOC/data.ssa" \
	--also "$EE_BASE/data.ssa" --epoca 7 --maravillas 1 --minutos 1
encola "red escenario" ee-red --check --mapa "$EE_BASE/Campaigns/EETheGreeks.ssa" \
	"scenarios/een1ve1s_la guerra de troya.scn" --assets "$EE_BASE/data.ssa" --minutos 1
encola "red doce jugadores" ee-red --check --mapa "$EE_BASE/Campaigns/EETheBritish.ssa" \
	"scenarios/een1ve1s_la batalla de waterloo.scn" --epoca mapa --assets "$EE_BASE/data.ssa" --minutos 1
encola "guardado doce jugadores" ee-guardado --check --mapa "$EE_BASE/Campaigns/EETheBritish.ssa" \
	"scenarios/een1ve1s_la batalla de waterloo.scn" --epoca mapa --assets "$EE_BASE/data.ssa" \
	--minutos 1 2 --niebla 3 --danos 100 --salida @SALIDA@
encola "guardado diplomacia" ee-guardado --check --aleatorio 2 0 2 5 --assets "$EE_BASE/data.ssa" \
	--jugadores 6 000000 023424 --libres --minutos 5 9 --epoca 5 --niebla 3 --danos 100 --salida @SALIDA@
encola "guardado robots" ee-guardado --check --aleatorio 1 0 0 5 --assets "$EE_AOC/data.ssa" \
	--also "$EE_BASE/data.ssa" --minutos 1 2 --epoca 14 --niebla 3 --danos 200 --salida @SALIDA@
# campanas: las reglas del guion una a una; cada mision, diez minutos sin que nadie mande, con una
# copia guardada y cargada a la mitad; las que se ganan o se pierden con ordenes escritas; y el menu
encola "guion reglas" ee-guion pruebas "$EE_BASE/data.ssa"
for dir in "$EE_BASE" "$EE_AOC"; do
	for ssa in "$dir"/Campaigns/*.ssa; do
		encola "campana $(basename "$(dirname "$dir")")/$(basename "$ssa" .ssa)" ee-guion corre "$dir/data.ssa" \
			"$ssa" --segundos 600
	done
done
for ordenes in "$RAIZ"/tools/misiones/*.txt; do
	mision=$(basename "$ordenes" .txt)
	dir=$EE_BASE
	case $mision in AOC*) dir=$EE_AOC ;; esac
	encola "mision $mision" ee-guion juega "$dir/data.ssa" "$dir/Campaigns/${mision%%-*}.ssa" "$ordenes"
done
encola "menu de campanas" ee-play --check --menu "$EE_BASE/../.." --partidas partidas
# mapas aleatorios: las sumas que imprime tienen que ser iguales en los dos anchos
for parte in 1 2 3 4; do
	encola "mapas aleatorios base, parte $parte" ee-mapa --check --parte $parte --assets "$EE_BASE/data.ssa"
done
for parte in 1 2 3 4; do
	encola "mapas aleatorios aoc, parte $parte" ee-mapa --check --parte $parte --semillas 1 --assets "$EE_AOC/data.ssa"
done
# los de 2048 en adelante no existen en 32 bits
encola "mapas aleatorios base, los mayores (solo 64 bits)" ee-mapa --check --parte 5 --assets "$EE_BASE/data.ssa"
encola "mapas aleatorios aoc, los mayores (solo 64 bits)" ee-mapa --check --parte 5 --semillas 1 --assets "$EE_AOC/data.ssa"
encola "vista previa de mapa" ee-mapa --tamano 3 --bioma 3 --forma 2 --semilla 9 --png @SALIDA@
encola "view base" ee-view "$EE_BASE/data.ssa" --check
encola "view aoc" ee-view "$EE_AOC/data.ssa" --check --also "$EE_BASE/data.ssa"
for juego in base aoc; do
	if [ $juego = base ]; then
		dir=$EE_BASE
		datos=(--assets "$EE_BASE/data.ssa")
	else
		dir=$EE_AOC
		datos=(--assets "$EE_AOC/data.ssa" --also "$EE_BASE/data.ssa")
	fi
	for ssa in "$dir"/Campaigns/*.ssa; do
		campana=$(basename "$ssa" .ssa)
		primero=1
		while IFS= read -r ruta; do
			mapa="$juego/$campana/$(basename "$ruta" .scn)"
			for comando in info alturas celdas unidades jugadores partida disparadores; do
				encola "scn $comando $mapa" ee-scn "$ssa" "$ruta" $comando
			done
			encola "play $mapa" ee-play --check "$ssa" "$ruta" "${datos[@]}"
			encola "escaramuza $mapa" ee-play --check "$ssa" "$ruta" "${datos[@]}" --escaramuza
			# un fotograma por campana: la captura tiene que ser identica
			if [ $primero = 1 ]; then
				encola "captura $mapa" ee-play "$ssa" "$ruta" "${datos[@]}" \
					--escaramuza --captura @SALIDA@ --pasos 300
				encola "captura con hongo nuclear $mapa" ee-play "$ssa" "$ruta" "${datos[@]}" \
					--escaramuza --captura @SALIDA@ --pasos 60 --estallido 20 --exploracion visible
				encola "captura con niebla $mapa" ee-play "$ssa" "$ruta" "${datos[@]}" \
					--escaramuza --captura @SALIDA@ --pasos 300 --exploracion explorado --tamano 1283x721
				primero=0
			fi
		done < <("$EE_TMP/b/ee-inspect" "$ssa" list | grep -i '\.scn$' |
			sed -E 's/^ *[0-9]+ +[0-9]+ +[^ ]+ +//')
	done
done
if [ $n -lt 10 ]; then
	echo "FALLO: no se encontro ningun escenario"
	exit 1
fi

echo "== $n comprobaciones en 64 y 32 bits, $TAREAS a la vez"
export RAIZ
seq 0 $((n - 1)) | xargs -P "$TAREAS" -I{} \
	bash -c 'mapfile -d "" -t campos < "$EE_TMP/tarea.$1"; bash "$RAIZ/tools/verifica.sh" --una "${campos[@]}"' _ {}

cat "$EE_TMP"/registros/*.estado | sort -t'|' -k2 > "$EE_TMP/resumen.txt"
hechas=$(wc -l < "$EE_TMP/resumen.txt")
bien=$(grep -c '^OK|' "$EE_TMP/resumen.txt")
conocidas=$(grep -c '^CONOCIDO|' "$EE_TMP/resumen.txt")
malas=$((n - bien - conocidas))
# una linea de la lista que no corresponde a ninguna comprobacion esta mal escrita
if [ -f "$CONOCIDOS" ]; then
	# sin tuberia: con pipefail, grep -q puede cortar a cut y dar un falso fallo
	cut -d'|' -f2 "$EE_TMP/resumen.txt" > "$EE_TMP/nombres.txt"
	while IFS='|' read -r nombre _; do
		case $nombre in '' | '#'*) continue ;; esac
		if ! grep -qxF -- "$nombre" "$EE_TMP/nombres.txt"; then
			echo "FALLO: '$nombre' esta en verifica-conocidos.txt pero no existe"
			malas=$((malas + 1))
		fi
	done < "$CONOCIDOS"
fi
[ "$hechas" -eq "$n" ] || echo "FALLO: solo terminaron $hechas de $n comprobaciones"
grep -vE '^(OK|CONOCIDO)\|' "$EE_TMP/resumen.txt" | while IFS='|' read -r estado nombre reg; do
	echo "FALLO: $nombre: $estado"
	tail -3 "$reg.64/texto" | cut -c1-200 | sed 's/^/    /'
done
# el relay de las partidas por internet, contra un simulador en este equipo: no sale a la red
# (pide node 20 o posterior; con NODE=ruta se elige otro)
node="${NODE:-node}"
version_node=$("$node" -p 'parseInt(process.versions.node)' 2> /dev/null) || version_node=0
if [ "${version_node:-0}" -ge 20 ]; then
	if ! ("$node" --test "$RAIZ/relay/pruebas/relay.test.mjs" &&
		"$node" "$RAIZ/relay/pruebas/extremo.mjs" "$EE_BASE/data.ssa" "$EE_TMP/b/ee-red" "$EE_TMP/b32/ee-red") \
		> "$EE_TMP/relay.txt" 2>&1; then
		echo "FALLO: relay"
		grep -aE 'MAL|^not ok|✖' "$EE_TMP/relay.txt" | head -10 | cut -c1-200 | sed 's/^/    /'
		malas=$((malas + 1))
	fi
else
	echo "== sin node 20 o posterior: el relay no se comprueba"
fi
echo "== $bien bien, $conocidas fallos conocidos, $malas fallos nuevos"
[ "$malas" -eq 0 ] && [ "$hechas" -eq "$n" ]
