# Open-source engine for Empire Earth

[Español](README.md) · **English**

An open-source engine, written from scratch in C, for playing **Empire Earth** and its expansion, **The Art of Conquest**, on modern systems. It reads the data from your own copy of
the game and never modifies it.

> **The game is not included.** You need a legitimate copy of Empire Earth. There are no models, textures, sounds, maps or any other game files here.

![Main menu, in Spanish: Skirmish, Multiplayer, Load game, Options and Civilizations](docs/img/menu-inicio.png)

## Where it stands

**You can play full skirmish games**, against the computer or with other people. **Campaigns now open**, with their objectives, dialogue and voices, but only
11 of the 55 missions have been won from start to finish; the others may have a step that cannot be completed. The project is under development, so some rules and numbers are approximations, and you will run into bugs.

| System | Status |
|---|---|
| Linux, 64-bit | Playable. This is where development happens |
| Windows 10 (1903) or later, 64-bit | Playable. The `.exe` is built from Linux or WSL |
| macOS | Builds from source. Only tried on one Apple silicon Mac, in single-player games |
| Android 8 or later | First version, with touch controls. Only tested in an emulator |

**The interface is only in Spanish for now**, and so are the manual and the rest of the documentation. Translations are very welcome.

## What you can do

- **Maps:** the scenarios from both games, plus random maps from small to gigantic, in seven biomes.
- **Players:** up to eight on random maps and twelve in scenarios, with several computer personalities, teams and diplomacy.
- **All fifteen epochs:** gathering, building and research, with the costs and times found in the game data.
- **Combat:** on land, at sea, in the air and on space maps, with walls, religion and calamities, robots, heroes and wonders.
- **Civilizations:** the ones in the game and the ones you create.
- **Campaigns:** those of both games, with difficulty levels and saved progress. [How far each mission has been tested](docs/CAMPANAS.md#escenarios) (in Spanish).
- **Multiplayer:** over a local network, or over the internet with a room code. For internet play, someone in the group runs a small server, either free in the cloud or on their own machine.
- **Conveniences:** saved games, optional fog of war, rally points, unit groups, patrols and escorts, full screen, and graphics card rendering.

**Still missing**, above all: finishing and checking the campaigns, ambient sound and the original music (you can add your own `.mp3` files), and computer players that use everything in the expansion. The full
list is in the [manual](docs/MANUAL.md#17-qué-falta-respecto-al-juego-original), in Spanish.

| | |
|---|---|
| ![Skirmish setup: map, size, biome, shape and epochs](docs/img/menu-escaramuza.png) | ![Player list with type, civilization and team](docs/img/menu-jugadores.png) |
| Setting up a game | Players, civilizations and teams |

Only the menus are shown because the engine draws those itself; in-game images contain models and textures from the game.

## Playing

### What you need from your copy

The `Data` folders of the base game and, if you own it, the expansion. The engine looks for this:

```
Your copy/
  Empire Earth/Data/data.ssa                             required
  Empire Earth/Data/Campaigns/                           optional: campaign maps
  Empire Earth - The Art of Conquest/Data/data.ssa       optional: the expansion
```

It has been tested with a Spanish copy. Other editions may behave differently, so please report anything that does not work.

### With a prebuilt package (Windows and Linux)

1. Download the latest ZIP from [Releases](../../releases) and unpack it. It may lag behind what is described here.
2. Create a folder named `juego` ("game") next to `LEEME.txt` and copy your game folder into it.
3. Run `Jugar.bat` on Windows or `./jugar.sh` on Linux.

### From source (Linux or WSL)

```sh
sudo apt install git gcc make libsdl2-dev      # Ubuntu or Debian
git clone https://github.com/aleanun89/ee_engine.git
cd ee_engine
make
build/ee-play --menu "/path/to/your/copy"
```

To get a folder you can move around and open with a double click, containing the engine and only the data it needs:

```sh
bash tools/instala-mingw.sh                    # only to include the Windows .exe; once, no admin rights needed
make portable JUEGO="/path/to/your/copy"       # on WSL, 'D:\Games\Empire Earth' works too
```

The result is in `portable/`. **It contains data from your game: keep it to yourself and do not publish it.**

### macOS

With the Xcode command line tools and [Homebrew](https://brew.sh):

```sh
xcode-select --install
brew install sdl2
make build/ee-play
build/ee-play --menu "/path/to/your/copy"
```

`make portable` does not work on macOS yet.

### Android

Install the APK from [Releases](../../releases). It contains no game data: the first time you open the app, it asks for the folder with your copy. You can also build it with
`tools/android.sh`. Requirements and gestures are described in
[docs/ANDROID.md](docs/ANDROID.md) (in Spanish).

## First steps

Click **Escaramuza** (Skirmish), choose a random map and press **Empezar** (Start). Left click selects, and right click gives orders: move, gather, build or attack. `P` opens the pause menu, and
holding `Alt` over something shows its description.

These are the words you will see most often:

| In the menu | Meaning |
|---|---|
| Escaramuza | Skirmish |
| Multijugador | Multiplayer |
| Cargar partida | Load game |
| Opciones | Options |
| Civilizaciones | Civilizations |
| Empezar / Volver / Salir | Start / Back / Quit |

The [player's manual](docs/MANUAL.md) (in Spanish) covers a first game step by step, every control and common problems.

**To play with other people**, everyone needs their own copy of the game, with the same data, and the same version of the engine. See [docs/LAN.md](docs/LAN.md) for local networks and
[docs/RELAY.md](docs/RELAY.md) for the internet, both in Spanish. It still needs thorough testing between different computers.

## How it is built

C99 and a single external library, SDL2, for the window, sound and keyboard. The software renderer is our own; if there is a graphics card, the engine uses OpenGL. A game produces the same result on
every supported system, which is why network play only needs to send the players' orders.

Code, comments and file names are in Spanish.

| Where | What is there |
|---|---|
| `src/`, `include/ee/` | The engine: file formats, rules, computer players, networking and rendering |
| `tools/` | `ee-play` (the game) and tools for examining the data |
| `relay/` | The server for internet play |
| `android/` | The Android-specific part |
| [`docs/FORMATOS.md`](docs/FORMATOS.md) | Empire Earth's file formats, worked out from the files themselves |
| [`docs/HERRAMIENTAS.md`](docs/HERRAMIENTAS.md) | Every tool and command-line option |
| [`docs/RIVALES.md`](docs/RIVALES.md) | How the computer players make decisions |
| [`docs/REGLAS-DEL-JUEGO.md`](docs/REGLAS-DEL-JUEGO.md) | The rules of the game, and which ones the engine already follows |

## Contributing

All help is appreciated, and you do not need to program: trying it on another computer or with another edition of the game, comparing a rule with the original, or translating are all very useful.

- **Found a bug?** Open an [issue](../../issues) with your system, the engine version, the map and the steps to reproduce it. Do not attach game files.
- **Have an idea?** Share it in [Discussions](../../discussions). English is fine.
- **Want to write code?** Start a new branch from `main`. Before proposing the change, `make` and `make check32` (needs `gcc-multilib`) must finish without warnings, and
  `make verifica` without new failures:

  ```sh
  EE_BASE="/path/Empire Earth/Data" EE_AOC="/path/Empire Earth - The Art of Conquest/Data" make verifica
  ```

**Two rules with no exceptions:** we do not accept game files or images taken from them, nor code copied or translated from the original game or its decompilation.

## License and notices

The code is licensed under the [GNU GPL, version 3](LICENSE) (`GPL-3.0-only`): you may use, study, modify and share it under that same license.

This is a fan project. It is not affiliated with or endorsed by the authors or owners of Empire Earth. Empire Earth and The Art of Conquest are trademarks of their respective
owners, and the game data has its own copyright, which this project's license does not cover.
