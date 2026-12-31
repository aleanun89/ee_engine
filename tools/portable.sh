#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Monta una carpeta portable: compila el motor y copia, de la copia del juego
# que ya tiene el usuario, solo los ficheros que el motor lee.
# La carpeta lleva datos del juego: es para uso propio y nunca va al repositorio.
# Este guion no borra nada: al repetirlo actualiza lo que haya cambiado.
set -euo pipefail

uso() {
	cat <<'FIN'
uso: tools/portable.sh [--juego CARPETA] [--salida CARPETA] [--musica CARPETA]
                         [--sin-campanas]
  --juego CARPETA    copia de Empire Earth: la carpeta que contiene el juego base
                     y la expansion, la del juego base o su Data. Vale una ruta
                     de Windows entre comillas simples ('C:\Juegos\Empire Earth').
                     Sin ella se busca en input_share/ y, si no, se pregunta.
  --salida CARPETA   donde se monta (por defecto, portable/ en el repositorio)
  --musica CARPETA   temas .mp3 de fondo, que se copian a juego/Musica. Sin ella se
                     busca una carpeta backsound o Musica dentro de la del juego o
                     a su lado; si no hay, se juega sin musica
  --sin-campanas     no copia los mapas de las campanas; quedan los aleatorios
tambien: make portable [JUEGO="CARPETA"] [SALIDA="CARPETA"] [MUSICA="CARPETA"]
FIN
}

falla() {
	echo "portable: $*" >&2
	exit 1
}

raiz=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
juego=
musica=
salida=$raiz/portable
campanas=1

while [ $# -gt 0 ]; do
	case $1 in
	--juego | --salida | --musica)
		if [ $# -lt 2 ] || [ -z "$2" ]; then
			uso >&2
			exit 2
		fi
		case $1 in
		--juego) juego=$2 ;;
		--salida) salida=$2 ;;
		--musica) musica=$2 ;;
		esac
		shift 2 ;;
	--sin-campanas) campanas=0; shift ;;
	-h | --help) uso; exit 0 ;;
	*) uso >&2; exit 2 ;;
	esac
done

# C:\... y D:/... se traducen dentro de WSL
ruta_local() {
	if [[ $1 =~ ^[A-Za-z]:[\\/] ]] && command -v wslpath >/dev/null; then
		wslpath -u "$1"
	else
		printf '%s\n' "$1"
	fi
}

# --- 1. Programas necesarios (se avisa; no se instala nada) ---
faltan=
for programa in "${CC:-cc}" make sdl2-config ldd; do
	command -v "$programa" >/dev/null || faltan="$faltan $programa"
done
[ -z "$faltan" ] || falla "falta:$faltan
En Ubuntu o Debian se instalan con: sudo apt install gcc make libsdl2-dev"

# --- 2. La copia del juego ---
if [ -z "$juego" ]; then
	if [ -n "$(find -L "$raiz/input_share" -maxdepth 5 -iname data.ssa -print -quit 2>/dev/null)" ]; then
		juego=$raiz/input_share
	elif [ -t 0 ]; then
		read -r -p "Carpeta de tu copia de Empire Earth: " juego
	fi
	[ -n "$juego" ] || falla "indica tu copia del juego con --juego CARPETA"
fi
juego=$(ruta_local "$juego")
[ -d "$juego" ] || falla "no existe la carpeta '$juego'"
juego=$(cd "$juego" && pwd)

# la musica es opcional: solo es un error si se pide una carpeta que no esta
if [ -n "$musica" ]; then
	musica=$(ruta_local "$musica")
	[ -d "$musica" ] || falla "no existe la carpeta de musica '$musica'"
	musica=$(cd "$musica" && pwd)
else
	for donde in "$juego" "$(dirname "$juego")"; do
		musica=$(find -L "$donde" -mindepth 1 -maxdepth 1 -type d \( -iname backsound -o -iname musica \) \
			-print -quit 2>/dev/null) || true
		[ -z "$musica" ] || break
	done
fi

# --- 3. El destino ---
salida=$(realpath -m -- "$(ruta_local "$salida")")
marca=$salida/motor/.portable-motor-ee
case $juego/ in
"$salida"/*) falla "la copia del juego no puede estar dentro de la salida" ;;
esac
if [ -e "$salida" ] && [ ! -f "$marca" ] && [ -n "$(ls -A "$salida")" ]; then
	falla "'$salida' ya existe y no es una carpeta portable de este motor; elige otra"
fi
# dentro de un repositorio, solo en una carpeta que git ignore
padre=$salida
while [ ! -d "$padre" ]; do padre=$(dirname "$padre"); done
if git -C "$padre" rev-parse --is-inside-work-tree >/dev/null 2>&1 &&
	! git -C "$padre" check-ignore -q "$salida/juego/data.ssa"; then
	falla "'$salida' esta en un repositorio git que no la ignora: los datos del juego podrian subirse"
fi

# --- 4. Compilar ---
echo "== Compilando el motor"
make -s -C "$raiz" -j"$(nproc)" BUILD=build build/ee-play build/ee-inspect
# el ejecutable de Windows es opcional: solo si esta su compilador
windows=0
if make -s -C "$raiz" comprueba-mingw 2>/dev/null; then
	echo "== Compilando el ejecutable de Windows"
	make -s -C "$raiz" -j"$(nproc)" win64
	windows=1
else
	echo "aviso: sin compilador para Windows, Jugar.bat usara WSL (se prepara con: bash tools/instala-mingw.sh)"
fi

# --- 5. Localizar los dos juegos ---
base=
expansion=
while IFS= read -r -d '' datos; do
	case $datos in "$salida"/*) continue ;; esac
	# la expansion no repite los modelos del juego base
	if ! lista=$("$raiz/build/ee-inspect" "$datos" list 2>/dev/null); then
		echo "aviso: '$datos' no se puede leer; se omite" >&2
	elif grep -qi 'models/men_citizenone_01\.cem' <<<"$lista"; then
		[ -n "$base" ] || base=$(dirname "$datos")
	elif grep -qi 'db/dbobjects\.dat' <<<"$lista"; then
		[ -n "$expansion" ] || expansion=$(dirname "$datos")
	fi
done < <(find -L "$juego" -maxdepth 5 -type f -iname data.ssa -print0 | sort -z)
[ -n "$base" ] || falla "no encuentro el data.ssa del juego base en '$juego'"
[ -n "$expansion" ] || echo "aviso: no esta The Art of Conquest; se monta solo el juego base"

# --- 6. Motor y bibliotecas ---
echo "== Montando $salida"
mkdir -p "$salida/motor/lib" "$salida/juego"
: >"$marca"
cp --remove-destination "$raiz/build/ee-play" "$salida/motor/ee-play"
chmod +x "$salida/motor/ee-play"
if [ "$windows" = 1 ]; then
	cp --remove-destination "$raiz/build-win/ee-play.exe" "$raiz/build-win/SDL2.dll" "$salida/motor/"
fi
# Bibliotecas de reserva: solo se usan si al equipo le faltan. No se copian las
# de C ni las que dependen de los controladores graficos y del servidor X.
ldd "$raiz/build/ee-play" | awk '$2 == "=>" && $3 ~ /^\// { print $1, $3 }' |
while read -r nombre ruta; do
	case $nombre in
	libc.so* | libm.so* | libdl.so* | libpthread.so* | librt.so* | libX11* | libxcb.so* | \
	libdrm* | libgbm* | libGL* | libEGL* | libwayland-client* | libasound*) ;;
	*) cp -L --remove-destination "$ruta" "$salida/motor/lib/$nombre" ;;
	esac
done
cp "$raiz/LICENSE" "$salida/LICENSE"
cp "$raiz/docs/MANUAL.md" "$salida/MANUAL.md"
# las capturas que ensena el manual
mkdir -p "$salida/img"
cp "$raiz"/docs/img/*.png "$salida/img/"

# --- 7. Datos: solo lo que lee el motor ---
# copia ORIGEN DESTINO: si ya esta igual no se repite
copia() {
	if [ -f "$2" ] && cmp -s "$1" "$2"; then return 0; fi
	cp -L "$1" "$2"
	chmod u+w "$2"
}

# copia_juego DATA NOMBRE
copia_juego() {
	local destino=$salida/juego/$2/Data f nombre
	echo "   $2"
	mkdir -p "$destino/Campaigns" "$destino/Scenarios"
	copia "$(find -L "$1" -maxdepth 1 -type f -iname data.ssa -print -quit)" "$destino/data.ssa"
	while IFS= read -r -d '' f; do
		copia "$f" "$destino/Scenarios/$(basename "$f")"
	done < <(find -L "$1" -mindepth 2 -maxdepth 2 -type f -ipath '*/Scenarios/*.scn' -print0)
	[ "$campanas" = 1 ] || return 0
	while IFS= read -r -d '' f; do
		nombre=$(basename "$f")
		# la expansion repite la campana de aprendizaje
		if [ "$1" != "$base" ] && cmp -s "$f" "$salida/juego/Empire Earth/Data/Campaigns/$nombre"; then
			continue
		fi
		copia "$f" "$destino/Campaigns/$nombre"
	done < <(find -L "$1" -mindepth 2 -maxdepth 2 -type f -ipath '*/Campaigns/*.ssa' -print0)
}

echo "== Copiando los datos necesarios"
copia_juego "$base" "Empire Earth"
[ -z "$expansion" ] || copia_juego "$expansion" "Empire Earth - The Art of Conquest"

if [ -n "$musica" ] && [ "$musica" != "$salida/juego/Musica" ]; then
	echo "   Musica (de $musica)"
	mkdir -p "$salida/juego/Musica"
	while IFS= read -r -d '' tema; do
		copia "$tema" "$salida/juego/Musica/$(basename "$tema")"
	done < <(find -L "$musica" -mindepth 1 -maxdepth 1 -type f -iname '*.mp3' -print0)
fi

# --- 8. Lanzadores ---
cat >"$salida/jugar.sh" <<'FIN'
#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Abre el menu del motor con los datos de esta carpeta, este donde este.
cd "$(dirname "$(readlink -f "$0")")" || exit 1
if LC_ALL=C ldd motor/ee-play 2>&1 | grep -q 'not found'; then
	export LD_LIBRARY_PATH="$PWD/motor/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
	if LC_ALL=C ldd motor/ee-play 2>&1 | grep 'not found' >&2; then
		echo "A este Linux le falta lo anterior. Vuelve a generar la carpeta en este equipo." >&2
		exit 1
	fi
fi
exec motor/ee-play --menu juego "$@"
FIN
chmod +x "$salida/jugar.sh"
printf '%s\r\n' '@echo off' \
	'rem SPDX-License-Identifier: GPL-3.0-only' \
	'rem Usa el ejecutable de Windows; si la carpeta no lo trae, el de Linux con WSL.' \
	'rem pushd y no cd: la carpeta puede estar en una ruta de red o de WSL (\\wsl...)' \
	'pushd "%~dp0"' \
	'if not exist motor\ee-play.exe goto con_wsl' \
	'motor\ee-play.exe --menu juego %*' \
	'goto fin' \
	':con_wsl' \
	'wsl.exe --cd "%~dp0." bash ./jugar.sh %*' \
	':fin' \
	'if errorlevel 1 pause' \
	'popd' >"$salida/Jugar.bat"
printf '%s\r\n' 'MOTOR LIBRE PARA EMPIRE EARTH - CARPETA PORTABLE' '' \
	'El motor es de 64 bits, en Linux y en Windows.' '' \
	'Linux:    ./jugar.sh' \
	'Windows:  doble clic en Jugar.bat (Windows 10 1903 o posterior, 64 bits;' \
	'          si falta motor/ee-play.exe, necesita WSL con ventanas de Linux)' '' \
	'La carpeta se puede mover o copiar entera a otro disco o equipo.' \
	'Para anadir mapas, deja los .scn en juego/Empire Earth/Data/Scenarios.' \
	'La musica de fondo son los .mp3 de juego/Musica: se pueden anadir y quitar.' \
	'Los controles y las reglas estan en MANUAL.md.' '' \
	'El motor es GPL-3.0-only (LICENSE). La carpeta juego/ son datos de tu copia de' \
	'Empire Earth, con derechos de autor: es para tu uso, no la publiques.' >"$salida/LEEME.txt"

# --- 9. Comprobar que arranca con lo copiado ---
if ! prueba=$("$salida/jugar.sh" --pantalla partida --captura /dev/null 2>&1); then
	falla "la carpeta se ha montado, pero el menu no arranca:
$prueba"
fi

echo "== Listo (64 bits): $(du -sh "$salida" | cut -f1) en $salida"
echo "   Linux: ./jugar.sh   Windows: Jugar.bat"
