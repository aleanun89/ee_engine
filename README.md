# Motor libre para Empire Earth

**Español** · [English](README_EN.md)

Un motor de código abierto, escrito desde cero en C, para jugar a **Empire Earth** y a su expansión, **The Art of Conquest**, en sistemas actuales. Lee los datos de tu propia copia
del juego y no los modifica.

> **No incluye el juego.** Hace falta una copia legítima de Empire Earth. Aquí no hay modelos, texturas, sonidos, mapas ni ningún otro fichero suyo.

![Menú de inicio, con Escaramuza, Multijugador, Cargar partida, Opciones y Civilizaciones](docs/img/menu-inicio.png)

## En qué punto está

**Se pueden jugar partidas de escaramuza completas**, contra la máquina o con otras personas. **Las campañas ya se abren** con sus objetivos, diálogos y voces, pero de
sus 55 misiones solo 11 se han ganado enteras; en las demás puede haber algún paso que no se complete. Es un proyecto en desarrollo. Algunas reglas y cifras son aproximadas y habrá fallos.

| Sistema | Estado |
|---|---|
| Linux, 64 bits | Jugable. Es donde se desarrolla |
| Windows 10 (1903) o posterior, 64 bits | Jugable. El `.exe` se compila desde Linux o WSL |
| macOS | Se compila desde el código. Solo se ha probado en un Mac con chip Apple, en partidas de un jugador |
| Android 8 o posterior | Primera versión, con control táctil. Solo se ha probado en un emulador |

El juego y los manuales están en español; aún no hay otros idiomas.

## Qué se puede hacer

- **Mapas:** los escenarios de los dos juegos y mapas aleatorios, de pequeños a gigantescos, con siete biomas.
- **Jugadores:** hasta ocho en mapas aleatorios y doce en escenarios, con distintos tipos de rival, bandos y diplomacia.
- **Las quince épocas:** recolección, construcción e investigación, con los costes y los tiempos que traen los datos del juego.
- **Combate:** por tierra, mar y aire y en mapas espaciales, con murallas, religión y calamidades, robots, héroes y maravillas.
- **Civilizaciones:** las del juego y las que crees tú.
- **Campañas:** las de los dos juegos, con dificultad y progreso guardado. [Hasta dónde se ha probado cada misión](docs/CAMPANAS.md#escenarios).
- **Multijugador:** en red local, o por internet con un código de sala. Para internet, alguien del grupo pone en marcha un pequeño servidor, gratuito o en su propio equipo.
- **Comodidades:** partidas guardadas, niebla de guerra opcional, puntos de reunión, grupos de unidades, patrullas y escoltas, pantalla completa y dibujo con la tarjeta gráfica.

**Falta**, sobre todo: acabar y repasar las campañas, el sonido de ambiente y los temas musicales originales (la música se pone con tus `.mp3`), y que el rival use todo lo de la expansión. El detalle está
en el [manual](docs/MANUAL.md#17-qué-falta-respecto-al-juego-original).

| | |
|---|---|
| ![Preparación de la escaramuza: mapa, tamaño, bioma, forma y épocas](docs/img/menu-escaramuza.png) | ![Lista de jugadores con su tipo, su civilización y su bando](docs/img/menu-jugadores.png) |
| Preparar una partida | Jugadores, civilizaciones y bandos |

Solo se enseñan los menús, que son del motor: las imágenes de una partida contienen modelos y texturas del juego.

## Jugar

### Lo que necesitas de tu copia

Las carpetas `Data` del juego base y, si la tienes, de la expansión. El motor busca esto:

```
Tu copia/
  Empire Earth/Data/data.ssa                             imprescindible
  Empire Earth/Data/Campaigns/                           opcional: mapas de las campañas
  Empire Earth - The Art of Conquest/Data/data.ssa       opcional: la expansión
```

Se ha probado con una copia en español. Con otras ediciones puede haber diferencias: si algo no funciona, cuéntalo.

### Con un paquete ya compilado (Windows y Linux)

1. Descarga el ZIP más reciente de [Releases](../../releases) y descomprímelo. Puede ir por detrás de lo que se describe aquí.
2. Crea una carpeta `juego` junto a `LEEME.txt` y copia dentro la de tu juego.
3. Abre `Jugar.bat` en Windows o `./jugar.sh` en Linux.

### Desde el código (Linux o WSL)

```sh
sudo apt install git gcc make libsdl2-dev      # Ubuntu o Debian
git clone https://github.com/aleanun89/ee_engine.git
cd ee_engine
make
build/ee-play --menu "/ruta/a/tu/copia"
```

Para tener una carpeta que se pueda mover y abrir con un doble clic, con el motor y solo los datos que necesita:

```sh
bash tools/instala-mingw.sh                    # solo para incluir el .exe de Windows; una vez, sin administrador
make portable JUEGO="/ruta/a/tu/copia"         # en WSL también vale 'D:\Juegos\Empire Earth'
```

Queda en `portable/`. **Lleva datos de tu juego: es para ti, no la publiques.**

### macOS

Con las herramientas de Xcode y [Homebrew](https://brew.sh):

```sh
xcode-select --install
brew install sdl2
make build/ee-play
build/ee-play --menu "/ruta/a/tu/copia"
```

`make portable` aún no funciona en macOS.

### Android

Instala el APK de [Releases](../../releases). No lleva datos del juego: la primera vez que se abre, pide la carpeta con tu copia. También puedes generarlo con `tools/android.sh`. Los requisitos y los gestos están en [docs/ANDROID.md](docs/ANDROID.md).

## Primeros pasos

Pulsa **Escaramuza**, elige un mapa aleatorio y empieza. El clic izquierdo selecciona y el derecho ordena: moverse, recolectar, construir o atacar. `P` abre el menú de pausa, y `Alt` sobre algo
enseña su descripción.

El [manual del jugador](docs/MANUAL.md) trae una [primera partida paso a paso](docs/MANUAL.md#15-primera-partida-paso-a-paso), todos los controles y los
[problemas frecuentes](docs/MANUAL.md#18-problemas-frecuentes).

**Para jugar con otras personas**, todos necesitan su copia del juego, con los mismos datos, y la misma versión del motor. [docs/LAN.md](docs/LAN.md) explica la red local y
[docs/RELAY.md](docs/RELAY.md), internet. Falta probarlo a fondo entre ordenadores distintos.

## Cómo está hecho

C99 y una sola biblioteca externa, SDL2, para la ventana, el sonido y el teclado. El dibujo por software es propio; si hay tarjeta gráfica, usa OpenGL. Una partida da el mismo resultado en todos
los sistemas compatibles, y por eso en red basta con mandar las órdenes.

| Dónde | Qué hay |
|---|---|
| `src/`, `include/ee/` | El motor: formatos, reglas, rivales, red y dibujo |
| `tools/` | `ee-play` (el juego) y las herramientas para examinar los datos |
| `relay/` | El servidor para jugar por internet |
| `android/` | La parte propia de Android |
| [`docs/FORMATOS.md`](docs/FORMATOS.md) | Los formatos de los ficheros de Empire Earth, descritos a partir de los propios ficheros |
| [`docs/HERRAMIENTAS.md`](docs/HERRAMIENTAS.md) | Todas las herramientas y opciones de línea de órdenes |
| [`docs/RIVALES.md`](docs/RIVALES.md) | Cómo deciden los jugadores de la máquina |
| [`docs/REGLAS-DEL-JUEGO.md`](docs/REGLAS-DEL-JUEGO.md) | Las reglas del juego y cuáles cumple ya el motor |

## Colaborar

Se agradece cualquier ayuda, y no hace falta programar: probar en otro equipo o con otra edición del juego, comparar una regla con el original o traducir ya sirve de mucho.

- **Si encuentras un fallo**, abre una [incidencia](../../issues) con tu sistema, la versión del motor, el mapa y los pasos. No adjuntes ficheros del juego.
- **Si tienes una idea**, cuéntala en [Discussions](../../discussions).
- **Si quieres programar**, parte de `main` en una rama nueva. Antes de proponer el cambio, `make` y `make check32` (necesita `gcc-multilib`) tienen que terminar sin avisos, y
  `make verifica` sin fallos nuevos:

  ```sh
  EE_BASE="/ruta/Empire Earth/Data" EE_AOC="/ruta/Empire Earth - The Art of Conquest/Data" make verifica
  ```

**Dos normas sin excepciones:** no se aceptan ficheros del juego ni imágenes sacadas de él, ni código copiado o traducido del original o de su descompilación.

## Licencia y avisos

El código está bajo la [GPL, versión 3](LICENSE) (`GPL-3.0-only`): puedes usarlo, estudiarlo, modificarlo y compartirlo con esa misma licencia.

Es un proyecto de aficionados, sin relación con los autores ni los propietarios de Empire Earth, ni aprobado por ellos. Empire Earth y The Art of Conquest son marcas de sus
respectivos propietarios, y los datos del juego tienen sus propios derechos: la licencia de este proyecto no los cubre.
