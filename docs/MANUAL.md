# Manual del jugador: escaramuza con `ee-play`

Guía para jugar tu primera partida de escaramuza en el motor libre de Empire Earth. No hace falta saber programar:
todo se hace con el ratón y el teclado, y los comandos de esta guía se copian cambiando la ruta de tu copia del juego.

![Menú de inicio](img/menu-inicio.png)

**¿Tienes prisa?** Abre el [menú](#2-arrancar-una-escaramuza), elige un mapa aleatorio y sigue la
[primera partida paso a paso](#15-primera-partida-paso-a-paso).

## Índice

1. [Qué es y qué necesitas](#1-qué-es-y-qué-necesitas)
2. [Arrancar una escaramuza](#2-arrancar-una-escaramuza)
3. [La pantalla](#3-la-pantalla)
4. [Controles](#4-controles)
5. [Recursos y depósitos](#5-recursos-y-depósitos)
6. [Ciudadanos y construcción](#6-ciudadanos-y-construcción)
7. [Entrenar unidades](#7-entrenar-unidades)
8. [Épocas](#8-épocas)
9. [Investigación](#9-investigación)
10. [Población y límite de unidades](#10-población-y-límite-de-unidades)
11. [Moral de la ciudad](#11-moral-de-la-ciudad)
12. [Murallas y puertas](#12-murallas-y-puertas)
13. [Aeronaves y barcos](#13-aeronaves-y-barcos)
14. [Combate](#14-combate)
15. [Primera partida paso a paso](#15-primera-partida-paso-a-paso)
16. [Consejos](#16-consejos)
17. [Qué falta respecto al juego original](#17-qué-falta-respecto-al-juego-original)
18. [Problemas frecuentes](#18-problemas-frecuentes)
19. [Mejorar las unidades](#19-mejorar-las-unidades)
20. [Civilizaciones](#20-civilizaciones)
21. [Religión](#21-religión)
22. [Habilidades de los robots](#22-habilidades-de-los-robots)
23. [Diplomacia](#23-diplomacia)
24. [Multijugador en red local](#24-multijugador-en-red-local)
25. [Héroes y maravillas](#25-héroes-y-maravillas)
26. [Campañas](#26-campañas)

---

## 1. Qué es y qué necesitas

`ee-play` es el programa de prueba del motor libre de Empire Earth. El motor es un proyecto de código abierto: lee
los datos de **tu propia copia** del juego (el juego base o The Art of Conquest) y no los modifica. El repositorio
no incluye ningún dato del juego.

Necesitas:

- Una copia legítima de Empire Earth, con su carpeta `Data` (el juego base y, si lo tienes, The Art of Conquest).
- Para montar la carpeta portable (ver el [punto 2](#2-arrancar-una-escaramuza)): Linux o WSL, con `gcc`, `make` y SDL2. En
  Ubuntu o Debian: `sudo apt install gcc make libsdl2-dev`. El montaje avisa si falta algo y no instala nada por su cuenta.
- Para jugar: Linux o Windows.

**Camino recomendado: la carpeta portable.** Es una carpeta con el motor y solo los datos del juego que el motor lee de
tu copia. Se monta una vez y después se abre sin compilar nada ni escribir rutas.

> **Aviso.** La carpeta `portable/` lleva datos de tu copia de Empire Earth, con derechos de autor. Es para tu uso: no la
> subas ni la publiques. El repositorio no incluye ningún dato del juego, y `portable/` está ignorada por git.

**Windows.** En Windows se abre con `Jugar.bat`. Si al montar la carpeta estaba instalado el compilador para Windows, el juego
funciona sin WSL (Windows 10 versión 1903 o posterior, 64 bits). Si no, `Jugar.bat` abre el juego con WSL. Montar la carpeta
necesita Linux o WSL en cualquier caso.

Para que la carpeta lleve el ejecutable de Windows, prepara el compilador una sola vez, desde Ubuntu o Debian (WSL), sin
administrador:

```sh
bash tools/instala-mingw.sh
```

Descarga MinGW-w64 y SDL2 para Windows en `~/.local/opt/mingw-ee`. Después, `make portable` lo detecta solo. La carpeta
con el `.exe` se puede llevar a otro PC con Windows sin instalar nada.

> **Estado.** La escaramuza es una partida de prueba jugable, no una reproducción fiel del juego. Las reglas que
> faltan o son provisionales están marcadas en las secciones correspondientes y resumidas en el [punto 17](#17-qué-falta-respecto-al-juego-original).

## 2. Arrancar una escaramuza

**Carpeta portable: montarla.** Desde la carpeta del repositorio, en Linux o WSL, indica tu copia del juego (la carpeta
que contiene el juego base y la expansión, o la del juego base, o su `Data`):

```sh
make portable JUEGO="/ruta/a/tu/copia"
```

En Windows, la ruta puede ser de Windows y va entre comillas simples:

```sh
make portable JUEGO='D:\Juegos\Empire Earth'
```

Sin `JUEGO`, el montaje busca en `input_share/` y, si no hay nada, pregunta la carpeta. Monta `portable/` dentro del
repositorio. Ocupa unos **494 MB** con los dos juegos y la música. Para una carpeta más pequeña, sin los mapas de las campañas
(unos **169 MB** con el juego base), usa `bash tools/portable.sh --juego "/ruta/a/tu/copia" --sin-campanas`: quedan los mapas aleatorios.

**Abrirla.**

- **Linux o WSL:** entra en la carpeta `portable` y ejecuta `./jugar.sh`. Se abre el menú.
- **Windows:** entra en la carpeta `portable` y haz doble clic en `Jugar.bat`. Ver [el punto 1](#1-qué-es-y-qué-necesitas) para
  cuándo hace falta WSL.

**Moverla.** Puedes copiar o mover la carpeta entera a otro disco, a otra ruta (también con espacios y acentos) o a otro
equipo. No hace falta volver a montarla. En otro Linux, la biblioteca de C debe ser igual de reciente o más que la del
equipo donde se montó; si no, ver el [punto 18](#18-problemas-frecuentes).

**Mapas propios.** Pon tus `.scn` en `juego/Empire Earth/Data/Scenarios`. El menú los lista en **Mapa**, junto a los de
las campañas. Al volver a montar la carpeta, los `.scn` que hayas añadido se conservan.

**Actualizarla.** Tras actualizar el motor (con `git pull`), repite la misma orden `make portable JUEGO=...`. Actualiza lo
que haya cambiado y no borra nada.

**Otras formas de arrancar.** Sin la carpeta portable, desde el repositorio ya compilado con `make`, el menú se abre así
(indica la carpeta donde está tu copia del juego):

```sh
build/ee-play --menu "/ruta/a/tu/copia"
```

En la carpeta portable, el menú es `./jugar.sh` (Linux) o `Jugar.bat` (Windows), y para jugar no hacen falta los
comandos de más abajo. Esos comandos son del repositorio (`build/ee-play`) y necesitan la ruta de tu copia del juego.

![Preparar una escaramuza](img/menu-escaramuza.png)

**El menú.** En **Escaramuza** eliges el mapa, la época inicial, la época final (de ahí no pasa nadie; al principio, «Sin límite»),
las maravillas con las que se gana ([punto 25](#25-héroes-y-maravillas)), el máximo de unidades («Máx. unidades», de 100 a 9000),
el ritmo de recolección («Recolección»: «Lento (x0.5)», «Normal», «Rápido (x2)» o «Muy rápido (x4)»), las reservas y si el rival
ataca o solo se defiende («Rival»). En **Opciones** eliges si dibuja la tarjeta gráfica o el procesador, quitas las sombras y los
bordes suaves y cambias el tamaño de la ventana. Las opciones se recuerdan entre sesiones. Hay tropas de tierra en todas las épocas,
así que puedes empezar en cualquiera.

**Reservas.** «Normales», «Altas (x3)» y «Muy altas (x10)» son cantidades propias del motor. Las cuatro «Originales» (bajas, altas, torneo y combate)
salen de los datos del juego: «Originales bajas»
trae más comida, madera y piedra que las normales, pero nada de oro, y «Originales combate» trae recursos de sobra.

![Opciones](img/menu-opciones.png)

**Pantalla.** En **Opciones**, **Pantalla** elige entre **Ventana**, **Sin bordes** (ocupa todo el monitor y el ratón puede salir
a otro) y **Completa** (el ratón no sale). Para arrancar así, añade `--ventana sin-bordes` o `--ventana completa`. En
monitores muy grandes, como un 4K, el juego se dibuja a menos resolución y se amplía, para que vaya fluido.

**Mover el mapa con el ratón.** Lleva el ratón a un borde o a una esquina y la cámara va hacia allí. En **Opciones**, **Ratón al borde** elige
la velocidad (**Lento**, **Normal** o **Rápido**) o **Nada** para apagarlo. En modo **Ventana** sigue
moviéndose aunque el ratón se salga un poco, y se para si se aleja.

**Descripciones.** En **Opciones**, **Descripciones** elige cuándo salen: **Con Alt** (mientras la mantienes pulsada, lo normal), **Siempre**
(al dejar el ratón encima) o **Nunca**. Al arrancar se puede elegir con `--fichas alt`, `siempre` o `nunca`.

**Sonido.** En **Opciones** hay tres controles: **Volumen**, para todo; **Efectos**, para lo que pasa en el mapa, y **Música**. Los
efectos bajan al alejarse de lo que miras, y lo que tapa la niebla no se oye. Las voces de tus unidades y los avisos se oyen
siempre. `F8` silencia todo, también la música. La del menú calla
mientras se oye la narración de una misión y vuelve al acabar o al callarla. El sonido corre en su propio hilo, así que el juego no se detiene por él.

**Música.** Es opcional. Pon tus `.mp3` en una carpeta `Musica` dentro de la del juego, o usa `--musica CARPETA`. Lo que suena
depende del nombre del fichero; el número que lleve da igual:

| Tema | Cuándo suena |
|---|---|
| `Main Theme` | En el menú |
| `Battle`, `Siege`, `Emnity` y `Guillotine` | En combate |
| `Honor` | Al ganar, y de vez en cuando durante la partida |
| `The Fallen` | Al perder, y de vez en cuando durante la partida |
| Cualquier otro | Durante la partida, al azar y sin repetir hasta que suenan todos |

En la carpeta portable están en `juego/Musica`: puedes añadir o quitar temas. Al montarla se copian solos si hay una carpeta
`backsound` o `Musica` dentro del juego o a su lado; con `make portable MUSICA="carpeta"` eliges otra.

**Mapas aleatorios.** En la primera casilla, **Mapa**, cambia «Escenario» por «Aleatorio». Aparecen estas opciones:

- **Tamaño:** doce, de 80 × 80 a 3840 × 3840 celdas. Los mayores tardan más en generarse. «Inabarcable» (3840) ocupa
  unos 3,5 GB de memoria al jugar. En todos hay bosques amplios y, donde hay mar, bancos de peces repartidos y cerca de tu base. Son proporcionales a la superficie, así que un mapa
  grande tiene muchos más; solo en los dos mayores hay algo menos de bosque por celda. «Descomunal» (2048), «Monumental» (3072) e «Inabarcable» solo están en la versión de
  64 bits, que es la de la carpeta portable; una partida guardada en ellos no se abre en la de 32.
- **Jugadores:** el botón «2 jugadores» abre **Jugadores y bandos**: hasta ocho, según quepan en el mapa (en los escenarios, los que traigan), con el
  tipo de
  cada rival (Estándar, Bélica, Pacífica, Defensiva, Comerciante, Religiosa o Al azar), la
  [civilización](#20-civilizaciones) de cada uno y su bando. Los del mismo bando son
  aliados: salen juntos, comparten vista y puertas, y ganan o pierden juntos. En el puerto de un aliado el mercante gana
  la mitad más, y el aliado se lleva un cuarto. Con «Ninguno» va cada uno por
  su cuenta.
- **Alianzas:** con tres jugadores o más, en esa misma pantalla. **Fijas**, los bandos no cambian; **Libres**, se pueden hacer y romper alianzas
  durante la partida ([punto 23](#23-diplomacia)).
- **Reglas extra:** el botón de abajo abre las reglas que no son del juego original. Todas empiezan apagadas y valen para
  todos los jugadores, también para el rival y en red. De momento hay una, **Portaaviones con armas** ([punto 13](#13-aeronaves-y-barcos)).

  ![Jugadores y bandos](img/menu-jugadores.png)

- **Bioma:** templado, desierto, nieve, tropical, sabana, bosque seco y espacio. El espacio necesita The Art of Conquest.
- **Forma:** diez, y en todas las costas y los bosques salen con formas naturales:

  | Forma | Cómo es |
  |---|---|
  | Continente | Una gran tierra rodeada de mar, con algún islote y trechos de acantilado |
  | Tierras altas | Mesetas con riscos: se sube por las cuestas |
  | Islas | Una isla por jugador; los aliados pueden compartirla |
  | Mar interior | Un mar en el centro |
  | Llanuras | Casi todo tierra abierta |
  | Ríos | Ríos entre los jugadores, con vados para cruzar |
  | Lagos | Tierra con grandes lagos, buenos para pescar |
  | Costa | El mar entra por un lado del mapa |
  | Archipiélago | Islas más pequeñas y muchas sin dueño, con recursos |
  | Cordilleras | Sierras entre los jugadores, con pasos fáciles de defender |

- **Riscos:** en los mapas aleatorios cortan el paso a las unidades de tierra y encima no se construye. Se reconocen por la roca en
  pendiente. Los aviones y helicópteros los cruzan. Siempre hay camino hasta los demás jugadores, salvo en Islas y Archipiélago, donde
  separa el mar. En los escenarios del juego se siguen subiendo.
- **Reparto:** cada jugador tiene más o menos las mismas minas, comida y madera cerca de su base.
- **Semilla:** el mismo número, con las mismas opciones, da siempre el mismo mapa. **Otra semilla** elige uno nuevo.

**Jugadores de un escenario.** Juega cada pueblo del mapa, hasta doce, con su nombre, su color, sus recursos y su propia IA. Tú eres
siempre el primero. En **Jugadores y bandos** eliges el tipo y la civilización de cada uno, y en **Bandos**:

- **Los del mapa:** cada uno empieza con las alianzas que trae el escenario. La lista dice quién es aliado tuyo y quién enemigo.
- **A mano:** pones tú los bandos, como en un mapa aleatorio.

Con las alianzas **Libres** se pueden cambiar durante la partida ([punto 23](#23-diplomacia)). En cuatro mapas todos son aliados tuyos, porque
la guerra la empezaba el guion de la campaña, que en una escaramuza no se ejecuta: en ellos van todos contra ti. Con su historia y sus
objetivos se juegan en **Campañas** ([punto 26](#26-campañas)).

En **Época inicial**, «La de cada uno» viene puesta: cada pueblo empieza en la época que le corresponde en el mapa, y no todos en la misma. En
Waterloo, por ejemplo, los ejércitos empiezan en la Industrial y varios pueblos belgas en el Renacimiento. Si eliges una época, empiezan todos en
ella.
Con una **Época final** más baja, nadie empieza por encima. En algunos mapas empiezas solo con un héroe o unos pocos soldados: son los que trae la
campaña.

**Guardar y cargar.** En la pausa, **Guardar** pide un nombre y **Cargar** enseña las partidas guardadas, de la más nueva a la más
vieja; **Cargar partida** también está en el menú de inicio. `F5` guarda al momento y `F9` carga esa partida sin preguntar. Además
se guarda sola cada cinco minutos de partida, al volver al menú y al cerrar el programa, en tres huecos que se van turnando. En la carpeta
portable, las partidas están en `partidas/`; si no, en `~/.local/share/motor-ee/partidas` (Linux) o `%APPDATA%\motor-ee\partidas`
(Windows). Una partida solo se puede cargar con los mismos datos del juego y el mismo mapa.

**Exploración.** Una casilla del menú decide cuánto ves:

- **Por explorar:** el mapa está en negro hasta que lo recorres. Lo que dejas de ver queda oscurecido.
- **Explorado:** conoces el terreno desde el principio, pero no lo que hace el enemigo fuera de tu vista.
- **Todo visible:** sin niebla. Los submarinos siguen ocultos.

Los edificios enemigos que descubres se quedan dibujados como los viste, aunque hayan cambiado o caído, y puedes mandar
atacarlos. Solo se construye en terreno explorado. El rival juega con las mismas reglas: también tiene que buscarte.

En un mapa aleatorio, todos los jugadores empiezan con un Capitolio, cuatro ciudadanos y recursos cerca. Para una partida igualada, es mejor que un
escenario de campaña. En las formas
«Islas» y «Archipiélago» necesitarás un puerto y transportes para llegar hasta el rival, que también los usa. Ver
[punto 13](#13-aeronaves-y-barcos).

El resto de este punto explica cómo arrancar un mapa concreto sin pasar por el menú.

Define primero dos rutas, cambiando la primera por la carpeta `Data` de tu copia:

```sh
BASE="/ruta/a/Empire Earth/Data"
CAMP="$BASE/Campaigns/EETheFuture.ssa"
```

**Paso 1: comprobar sin ventana.** Juega una simulación rápida y termina con `ok` si todo funciona:

```sh
build/ee-play --check "$CAMP" "scenarios/een1ve1s_rusia novaya.scn" --assets "$BASE/data.ssa" --escaramuza
```

**Paso 2: abrir la ventana.**

```sh
build/ee-play "$CAMP" "scenarios/een1ve1s_rusia novaya.scn" --assets "$BASE/data.ssa" --escaramuza
```

`--escaramuza` activa el modo partida. Hace falta también `--assets` (datos del juego: costes, tiempos y épocas
reales): sin él, el programa se niega a arrancar la escaramuza.

**El escenario decide la partida.** El último argumento es el mapa. El del ejemplo es buen sitio para empezar: traes
Capitolio, siete ciudadanos, algunas tropas y recursos cerca. El rival tiene bastante más que tú, porque todos los
mapas vienen de las campañas y ninguno está pensado como partida igualada.

En estos otros los dos bandos también empiezan con Capitolio:

| Archivo de campaña | Escenario |
|---|---|
| `EETheGreeks.ssa` | `een1ve1s_la guerra de troya.scn`, `een1ve1s_el llanto de alejandro.scn` |
| `EETheBritish.ssa` | `een1ve1s_la batalla de hastings.scn` |
| `EETheGermans.ssa` | `een1ve1s_la guerra relámpago.scn`, `een1ve1s_preparativos para la invasión.scn` |

Las lecciones de `EELearningCampaign.ssa` no sirven para una partida completa: en las probadas no tienes Capitolio y no
puedes entrenar ciudadanos. Si un mapa no trae nada para un bando, el motor le da un Capitolio y cuatro ciudadanos.

**Captura sin ventana** (un fotograma tras 300 pasos, en un PNG):

```sh
build/ee-play "$CAMP" "scenarios/een1ve1s_rusia novaya.scn" --assets "$BASE/data.ssa" --escaramuza --captura partida.png --pasos 300
```

Opciones útiles (todas opcionales):

| Opción | Para qué sirve |
|---|---|
| `--tamano ANCHOxALTO` | Tamaño de la ventana o de la captura (por defecto `1100x760`). El mínimo que cabe el panel es `640x480`. |
| `--limite-unidades N` | Límite de unidades del mapa, de 20 a 9000 (por defecto 500). Ver [punto 10](#10-población-y-límite-de-unidades). |
| `--exploracion M` | `por-explorar`, `explorado` o `visible`: la niebla de guerra. Sin ella se ve todo. |
| `--epoca-final N` | Época final, por número (de 1 a 15). Sin ella, sin límite. |
| `--maravillas N` | También se gana con N maravillas en pie, de 1 a 6 ([punto 25](#25-héroes-y-maravillas)). |
| `--maravillas-minutos N` | Minutos de la cuenta atrás de la victoria por maravillas, de 1 a 60 (10 por defecto). Solo cuenta si las maravillas dan la victoria. |
| `--jugadores N` | Número de jugadores de un mapa aleatorio, de 2 a 8. En un escenario juegan los que trae. |
| `--bandos DÍGITOS` | Bando de cada jugador, en orden. `0` va por libre; los que llevan el mismo número son aliados. |
| `--civs "A,B"` | Civilización de cada jugador, por su nombre, separadas por comas y empezando por la tuya. Vacío: ninguna. `?`: al azar. |
| `--tipos DÍGITOS` | Tipo de cada rival, en orden: 0 Estándar, 1 Bélica, 2 Pacífica, 3 Defensiva, 4 Comerciante, 5 Religiosa, 6 Al azar. |
| `--alianzas-libres` | Las alianzas se pueden cambiar durante la partida ([punto 23](#23-diplomacia)). |
| `--armas-portaaviones` | Regla extra: los portaaviones pueden llevar armas. |
| `--bordes M` | `no`, `lento`, `normal` o `rapido`: mover la cámara con el ratón en el borde. |
| `--fichas M` | `alt`, `siempre` o `nunca`: cuándo sale la descripción de una unidad o botón. |
| `--mejoras M` | `equilibradas` (por defecto) o `clasicas`. Ver [punto 19](#19-mejorar-las-unidades). |
| `--sin-sonido` | Arranca sin sonido. |
| `--musica CARPETA` | Carpeta con los temas de fondo, en `.mp3`. |
| `--ventana M` | `normal`, `sin-bordes` o `completa`. |
| `--sin-sombras` | Quita las sombras de los modelos (equipos lentos). |
| `--gpu` / `--software` | Dibuja con la tarjeta gráfica o con el procesador. Sin elegir, con la tarjeta si la hay. |
| `--sin-suavizado` | Quita el suavizado de bordes (equipos lentos). |
| `--epoch N` | Época inicial, por número (1 es la Prehistoria; 10, Atómica I). Con `mapa`, cada pueblo de un escenario en la suya. |
| `--escala-unidad K` | Tamaño con el que se dibujan las unidades, respecto al Capitolio (0,5 por defecto). No cambia las reglas. |

## 3. La pantalla

- **Arriba a la izquierda:** las reservas de comida, madera, piedra, oro y hierro, y la población (junto al icono de persona, las unidades que tienes
  y tu máximo: `4/250`). Deja el ratón quieto sobre un recurso para ver cuántos ciudadanos lo recogen; en la comida, también cuántos barcos de pesca.
- **Arriba a la derecha:** la época actual, el reloj y el botón de investigación.
- **Abajo:** la selección (nombre, vida, lo que está haciendo y la cola de producción con su avance; si hay varias
  unidades, un resumen por tipo), la **tarjeta de órdenes** con las casillas de edificios y unidades, y el minimapa. Cada casilla tiene su
  tecla y su icono. Un candado indica que está bloqueada (por época, por tecnología o por edificio). Una raya roja
  indica que no se puede pagar. Un número indica cuántas hay en cola. Con `Alt` pulsada y el ratón encima sale su descripción, con el motivo.
- **Minimapa:** un clic o un arrastre en él lleva la cámara a ese punto. Las maravillas salen en él con una estrella del color
  de su dueño. Un recuadro amarillo parpadea donde otro jugador empieza o termina una maravilla. El sitio de un ataque
  que no ves también parpadea
  ([punto 14](#14-combate), [punto 25](#25-héroes-y-maravillas)).
- **En el mundo:** el mapa, las unidades y los edificios. Lo seleccionado lleva un anillo; lo herido o en obras, una barra de vida.
- **Descripción de una unidad:** mantén pulsada `Alt` con el ratón sobre una unidad, tuya o enemiga. Salen su nombre, su tipo, la vida,
  el ataque, el alcance, contra qué es buena o floja y unos iconos con lo que puede atacar: tierra, edificios, barcos, submarinos, aviones y
  helicópteros. El partisano, por ejemplo, ataca a tierra y a aire. Los mismos iconos salen en la casilla de entrenarla.
- **Edificios translúcidos:** un edificio o una muralla que tapa una unidad se vuelve translúcido mientras la tapa, sea tuyo o del rival. Si el
  rival está donde no ves, no lo delata.
- **Barra de título de la ventana:** época, segundos de partida, unidades propias y soldados. Si no hay niebla, sale también
  la oleada del primer rival.
- **Avisos:** una pastilla bajo la barra superior (por ejemplo, «Ahí no se puede construir» o «Partida reiniciada»).

Al ganar o perder sale la pantalla de **Victoria** o **Derrota**, con la duración, una gráfica de las unidades de cada jugador a lo largo de
la partida y una tabla con su época, sus unidades creadas y perdidas, sus edificios hechos y perdidos, sus tecnologías y sus recursos recogidos. Las
murallas
no cuentan como edificios. En una partida guardada con una versión anterior, la cuenta empieza al cargarla. Si arrancas sin menú,
sale solo un cartel con la nota `R: jugar otra partida`.

## 4. Controles

### Teclado

| Tecla | Qué hace |
|---|---|
| Flechas | Mueven la cámara. |
| Ratón en un borde o una esquina de la pantalla | Mueve la cámara hacia ese lado; en la esquina, en diagonal. |
| `+` / `-` | Acercan / alejan la cámara. |
| Rueda del ratón | Acerca / aleja la cámara. |
| `A` | Selecciona todas tus unidades (no los edificios). |
| `Shift` + clic | Añade unidades a la selección. |
| `1` a `9` y `0` | Con un edificio que entrena seleccionado, encolan la unidad de esa casilla (la décima es `0`). Si ese número tiene un grupo guardado, seleccionan el grupo y la cámara va a él, aunque haya un edificio elegido; la unidad de esa casilla se encarga entonces con un clic. |
| `Ctrl` + `0` a `9` | Guarda la selección como grupo. |
| `F4` | Abre o cierra la **vista del ejército**. Ver [Organizar el ejército](#organizar-el-ejército). |
| `D` | Selecciona el siguiente ciudadano parado. Sin nada seleccionado, el panel dice cuántos hay. |
| Espacio | Lleva la cámara a la unidad o el edificio seleccionado; con varios, a su centro. Sin nada seleccionado, al último ataque que has sufrido. |
| `W` + clic | Avanzar atacando: van al punto y pelean con lo que encuentran. Vale en el mapa y en el minimapa. |
| `O` | Cambia el comportamiento de las unidades: agresivo, defiende o mantiene. Con ciudadanos en la selección, usa la casilla del panel. |
| `Y` + clic | Patrullar entre ese punto y donde está cada unidad. Vale en el mapa y en el minimapa. |
| `S` + clic en una unidad | Escoltar: van con esa unidad, tuya o de un aliado, y la defienden. Con ciudadanos en la selección, usa el botón. |
| `F` | Explorar: recorren solas lo que falta por ver. Con ciudadanos en la selección, usa el botón. |
| `Supr` | Cancela, en este orden: la última investigación si el panel está abierto; si no, las obras seleccionadas; si no, la última unidad de la cola del edificio seleccionado; si no, el avance de época si el edificio seleccionado lo está haciendo. Ver [punto 7](#7-entrenar-unidades). |
| `Z` `X` `C` `V` `B` `G` `J` `T` `N` `M` | Eligen un edificio para construir: Casa, Cuartel, Torre, Galería de tiro, Establo, Aeropuerto, Antiaéreo, Asentamiento, Muralla y Puerta, en ese orden. Ver [punto 6](#6-ciudadanos-y-construcción). |
| `S` `K` `F` `L` `O` `U` | Eligen los edificios de la segunda página: Taller de asedio, Fábrica de tanques, Fábrica cibernética, Laboratorio cibernético, Hospital y Universidad. Valen desde cualquier página. |
| `.` y `,` | Granero y Granja, también en la segunda página (desde Cobre). |
| `Ñ` (o `;`) y `'` | Puerto y Astillero (el astillero, desde Atómica I). |
| `Ç` (o `\`) | Templo, en la tercera página. |
| `<` (o `]`) y `[` (en el teclado español, la del acento grave) | Muelle espacial y Torreta espacial en los mapas con espacio ([punto 13](#13-aeronaves-y-barcos)). En los demás, el primero que toque de la última página, empezando por la Fortaleza: la tecla sale en cada casilla. |
| `Z` `X` `C` `V` `B` `N` (con un profeta) | Eligen una calamidad: terremoto, huracán, peste, malaria, volcán y lluvia de fuego. Ver [punto 21](#21-religión). |
| `Z` `X` `C` `V` `B` `N` `G` `K` (con robots) | Sus habilidades, según el robot. Ver [punto 22](#22-habilidades-de-los-robots). |
| `Tab` | Pasa a la página siguiente de la tarjeta (también con el botón `Tab 1/3`). |
| `E` | Empieza a avanzar de época, si cumples lo que pide. Ver [punto 8](#8-épocas). |
| `I` | Abre o cierra el panel de investigación. |
| `1` a `9` (con el panel abierto) | Investiga la tecnología de esa fila. |
| `RePág` / `AvPág` | Cambian de página en la tarjeta o, si está abierto, en el panel de investigación. |
| `N` (muralla) | Muralla: aprieta donde empieza, arrastra y suelta. Ver [punto 12](#12-murallas-y-puertas). |
| `M` (sobre una muralla propia) | Convierte cinco tramos rectos seguidos en una puerta. |
| `M` (con una puerta propia seleccionada) | La bloquea o la desbloquea. |
| `H` | Puebla: con ciudadanos seleccionados, el siguiente clic elige el edificio. Ver [punto 6](#6-ciudadanos-y-construcción). |
| `L` | Con un submarino nuclear o una base de misiles seleccionados, lanza un misil: pulsa `L` y haz clic en el punto. Ver [punto 13](#13-aeronaves-y-barcos) y [punto 20](#20-civilizaciones). |
| `B` | Con un transporte seleccionado, lo desembarca en la orilla de al lado; con un helicóptero de transporte, los baja allí mismo; con una fortaleza o un teletransportador, saca a los de dentro; con un aeropuerto o un portaaviones, pasa la selección a sus aviones; con cazas, les pone su propio punto de reunión. Ver [punto 13](#13-aeronaves-y-barcos). |
| `P` | Pausa (solo si entraste por el menú). |
| `R` | Reinicia la partida. Desde el menú, pide confirmación. |
| `F1` | En una misión de campaña, abre los objetivos. Ver [punto 26](#26-campañas). |
| `F5` / `F9` | Guarda la partida rápida / la carga (solo si entraste por el menú). |
| `F6` | Abre la diplomacia, con tres jugadores o más. Ver [punto 23](#23-diplomacia). |
| `F7` | Oculta la zona del Capitolio o alista partisanos, con esos poderes. Ver [punto 20](#20-civilizaciones). |
| `F8` | Silencia el sonido o lo vuelve a activar. |
| `Intro` | Abre la conversación; `Intro` otra vez envía el mensaje y `Esc` lo cancela (solo si entraste por el menú). Jugando a solas, ahí se escriben los [trucos](#trucos). |
| `Alt` (mantenida) | Enseña la descripción de la unidad o el botón que hay bajo el ratón. |
| `Alt+Intro` o `F11` | Pasa de ventana a pantalla completa y al revés. |
| `Esc` | Cancela la construcción; si no hay nada abierto, sale del programa o, si entraste por el menú, abre la pausa. Con el panel de investigación abierto, lo cierra. |
| `Q` | Sale del programa; desde el menú, abre la pausa. |

### Trucos

Son frases del juego original. Pulsa `Intro`, escribe la frase y vuelve a pulsar `Intro`; da igual usar mayúsculas. Valen en escaramuzas y campañas
contra la máquina. **En una partida en red no hacen nada**: la frase sale como un mensaje más.

| Frase | Qué hace |
|---|---|
| `display cheats` | Enseña la lista |
| `atm` | +1.000 de oro |
| `you said wood` | +1.000 de madera |
| `rock&roll` | +1.000 de piedra |
| `creatine` | +1.000 de hierro |
| `boston food sucks` | +1.000 de comida |
| `all your base are belong to us` | +100.000 de cada recurso |
| `my name is methos` | +100.000 de cada recurso y descubre el mapa |
| `asus drivers` | Descubre el mapa: ves el terreno, pero no lo que hay en la niebla |
| `coffee train` | Cura a todas tus unidades |
| `i have the power` | Llena el poder de tus profetas, sacerdotes y robots |
| `friendly skies` | Llena el depósito de tus aviones |
| `win` o `somebody set up us the bomb` | Ganas |
| `ahhhcool` | Pierdes |
| `the big dig` | Te quedas sin ningún recurso |
| `boston rent`, `uh, smoke?`, `slimfast` | Te quedas sin oro, sin madera o sin comida |
| `mine your own business` | Te quedas sin piedra, oro ni hierro |

### Ratón

El puntero dice qué hará el clic derecho con lo que tienes elegido. Son los del juego original, que el motor lee de tu copia:

| Puntero | Qué anuncia |
|---|---|
| Lanza dorada | Elegir, o ir hasta ahí |
| Espada | Atacar. La grande, avanzar atacando o lanzar un misil |
| Pala y cesta | Recoger ese recurso |
| Martillo | Construir, seguir una obra o reparar |
| Mano | Subir a un transporte, entrar en un edificio, poblar, escoltar o volver al aeropuerto |
| Manos juntas | Convertir |
| Rayo | Lanzar una calamidad o la habilidad de un robot |
| Estandarte | Poner el punto de reunión |
| Aspa roja | Con eso no se puede |


| Acción | Qué hace |
|---|---|
| Clic izquierdo | Selecciona una unidad o edificio. Sobre algo de otro jugador, enseña [de quién es y sus estadísticas](#ver-lo-de-otros-jugadores). Sobre un recurso, cuánto le queda. Sobre la tarjeta, elige la casilla. |
| Arrastrar con el izquierdo | Selecciona lo que quede en el recuadro. Si hay soldados, los ciudadanos no entran. Con `Shift` se suma a lo que tenías. |
| Doble clic | Selecciona todas las unidades (o edificios) de ese tipo que se ven. |
| Clic derecho | Da órdenes a las unidades seleccionadas: mover, recolectar (los que no recolectan van a ese sitio), atacar, terminar una obra propia o reparar un edificio propio dañado. Con sacerdotes, sobre un enemigo, convertirlo. |
| `Ctrl` + clic derecho | Avanzar atacando, igual que `W` + clic. |
| Clic derecho en el minimapa | Manda allí la selección. |
| Clic derecho en la casilla de una unidad | Quita de la cola la última de ese tipo. |
| Clic derecho en una investigación en cola | La cancela. En el resto del panel, lo cierra. |
| Clic izquierdo en el minimapa (o arrastrar) | Lleva la cámara a ese punto. |
| Clic izquierdo en tu huracán, y luego en el agua | Lo lleva a ese sitio. |
| Clic izquierdo al construir | Coloca el edificio. |
| Clic derecho al construir | Cancela la construcción. |

> Al colocar un edificio, la huella sigue al ratón: verde si se puede levantar ahí, roja si no (el motivo aparece arriba).

### Ver lo de otros jugadores

Haz clic izquierdo en una unidad o un edificio de otro jugador que se vea. Queda marcado con un aro de su color y el panel dice:

- **De quién es:** el jugador, en su color, y si es enemigo, aliado o neutral.
- **Su vida**, y en las unidades el ataque, el alcance, la velocidad y las cinco protecciones. En verde, lo que le suman sus mejoras. Deja el ratón
  sobre una casilla para ver qué es.
- **En los edificios**, el ataque si tienen armas, las protecciones y cuánto llevan construido si están en obras.

No dice lo que hace, lo que está entrenando ni lo que lleva dentro. El panel se cierra si deja de verse, si cae o si seleccionas algo tuyo.

### Organizar el ejército

**Los grupos, a la vista.** A la izquierda, bajo los recursos, hay una ficha por cada grupo que tengas: su número (en rojo si está peleando), la
unidad que más abunda, cuántas son y la vida que les queda. El punto de la esquina avisa de que alguna está parada.

| En la ficha de un grupo | Qué hace |
|---|---|
| Clic | Lo selecciona sin mover la cámara. |
| Doble clic | Lo selecciona y lleva la cámara. |
| `Shift` + clic | Lo añade a lo que ya tenías seleccionado. |
| `Ctrl` + clic | Mete en el grupo lo que tengas seleccionado, sin sacar a los que ya están. |
| Clic derecho | Abre la vista del ejército por ese grupo. |

**La vista del ejército.** Se abre con `F4` o con el botón **Ejército**. La partida sigue mientras tanto, y puedes dar órdenes en el mapa sin cerrarla.

- **A la izquierda**, todas tus unidades, las que no tienen grupo y los diez grupos. Un clic enseña lo que hay dentro; un doble clic, además, lo
  selecciona y lleva la cámara. El **+** de cada grupo mete en él lo que tengas seleccionado.
- **Arriba**, las clases: Tierra, Mar, Aire y Trabajo (ciudadanos, pesqueros y mercantes). `Tab` pasa de una a otra.
- **En el centro**, una tarjeta por tipo de unidad: cuántas hay, su vida, y cuántas luchan, están paradas o están heridas. Un clic selecciona todas las de ese
  tipo y `Shift` + clic las suma. Si no caben todas, usa la rueda o `RePág` y `AvPág`.
- **Abajo**, lo que se hace con lo que ves en ese momento:
  - **Elegir**, **Parados** y **Heridos** seleccionan a todas, a las que no tienen órdenes o a las que están por debajo del 60 % de su vida.
  - **Ir allí** lleva la cámara hasta ellas.
  - **Repartir** pone en grupos el ejército que no tiene ninguno: infantería, caballería, blindados, artillería, apoyo, flota y aviación, cada clase en
    el suyo. No toca los grupos que hayas hecho tú. Púlsalo otra vez cuando lleguen refuerzos y se unirán a los de su clase.
  - **Disolver** deshace el grupo elegido. Las unidades se quedan.

Las unidades que van en un transporte o están guardadas en su base se cuentan («dentro»), pero no se pueden seleccionar desde aquí.

## 5. Recursos y depósitos

- **Recursos:** comida, madera, piedra, oro y hierro.
- **Fuentes:** los recursos del mapa (árboles, minas y similares). Una fuente se agota.
- **Cuánto le queda:** haz clic izquierdo en un recurso. El panel dice lo que queda, lo que tenía al empezar y cuántos de tus ciudadanos
  trabajan en él. Con `Alt` pulsada y el ratón encima también sale la cantidad. Si ahora no ves ese sitio, no dice la cantidad.
- **Recolectar:** selecciona ciudadanos y haz clic derecho sobre una fuente. Un ciudadano carga hasta **15 unidades** y
  las lleva al depósito más cercano: la capital, un centro de ciudad o un asentamiento.
- **Seis recolectores por fuente.** Si una fuente ya tiene seis, los demás van a otra del mismo recurso que esté cerca.
  Cuando una fuente se agota, siguen con otra cercana.
- **Asentamiento (`T`):** es un depósito. Conviene uno junto a cada mina lejana, lejos de tus otros depósitos.
- **Granjas (desde Cobre):** levanta primero un **Granero** (`.`) y coloca las **Granjas** (`,`) a su lado: se ajustan solas a los ocho
  huecos que tiene alrededor. En cada granja trabaja **un ciudadano**, y quien la levanta se queda en ella. A efectos prácticos no se
  agotan. Si la granja queda libre, manda a otro con clic derecho.
- **Pesca:** los pesqueros de un puerto cogen comida de los bancos de peces ([punto 13](#13-aeronaves-y-barcos)).
- **Reservas iniciales:** las de por defecto son provisionales; en el menú puedes elegir las originales del juego.
- **Ayuda de la capital:** la capital recibe una pequeña ración de comida y de los recursos que el mapa no trae.
  Es provisional y no la cuentes como economía: sirve para que la partida no se bloquee en mapas sin minas.

## 6. Ciudadanos y construcción

**Solo los ciudadanos construyen.** Los edificios se levantan con ciudadanos, no con unidades de combate.

1. Selecciona uno o varios ciudadanos. La tarjeta muestra los **edificios** que pueden levantar.
2. Pulsa la tecla del edificio (o haz clic en su casilla). Aparece la huella siguiendo al ratón.
3. Clic izquierdo para colocarlo. El clic derecho o `Esc` cancelan.
4. Los ciudadanos van a la obra y la levantan. **Más ciudadanos en la misma obra la acaban antes.** Con dos tarda la mitad
   y con cuatro, algo más de la cuarta parte. Para sumar más, selecciónalos y haz clic derecho en la obra; su panel dice cuántos trabajan
5. Para terminar una obra a medias, haz clic derecho sobre ella con los ciudadanos seleccionados.

**Reparar.** Con ciudadanos seleccionados, haz clic derecho sobre un edificio tuyo dañado. Arreglarlo del todo cuesta la mitad que
levantarlo y se paga poco a poco; si te quedas sin recursos, la reparación se para.

**Cancelar una obra.** Selecciónala y pulsa `Supr`: recuperas la parte que falta por hacer. Una puerta a medias vuelve a ser muralla.

**Lo que no se puede construir:**

- Sobre un edificio, una obra, una fuente sin agotar, agua, espacio o fuera del mapa.
- El Puerto y el Astillero van al revés: en el agua, pegados a la orilla. El Muelle espacial y la Torreta espacial, en el espacio, pegados a tierra.
- El Aeropuerto necesita terreno llano y libre para el hangar y la pista.
- Los edificios que no tienen su época o su tecnología aparecen bloqueados en la tarjeta. La ficha de la casilla dice qué falta.

**Edificios que puedes levantar** (las teclas, en orden):

| Tecla | Edificio | Para qué sirve |
|---|---|---|
| `Z` | Casa | Da moral a la ciudad (no sube el límite de unidades). |
| `X` | Cuartel | Entrena soldados de infantería. |
| `C` | Torre | Defensa fija. Mejora con la investigación de la capital. |
| `V` | Galería de tiro | Entrena arqueros, honderos y jabalinistas (de Piedra a Renacimiento). |
| `B` | Establo | Entrena caballería (de Cobre a Industrial). |
| `G` | Aeropuerto | Entrena aviones (desde la época Atómica I). |
| `J` | Antiaéreo | Dispara solo a los aviones. Pasa a Torre de misiles con la investigación de la época Digital. |
| `T` | Asentamiento | Depósito de recursos. |
| `N` | Muralla | Corta el paso. Ver [punto 12](#12-murallas-y-puertas). |
| `M` | Puerta | Se abre sola a tus unidades. Ver [punto 12](#12-murallas-y-puertas). |
| `S` | Taller de asedio | Entrena catapultas, arietes, cañones y artillería (desde Bronce). |
| `K` | Fábrica de tanques | Entrena tanques y antiaéreos móviles (desde Atómica I). |
| `F` | Fábrica cibernética | Entrena robots de combate (desde Digital). |
| `L` | Laboratorio cibernético | Entrena los robots Furia, Apolo y Tempestad (desde Digital), Hades y Poseidón (desde Nano). |
| `O` | Hospital | Cura a tu gente cuando está cerca e investiga mejoras de vida y curación (desde Cobre). |
| `.` | Granero | Depósito de comida, con sitio para ocho granjas alrededor (desde Cobre). Cuesta 125 de madera. |
| `,` | Granja | Da comida; trabaja en ella un ciudadano (desde Cobre). Cuesta 50 de madera. |
| `U` | Universidad | Investiga más vida para los edificios y protege de las conversiones a los tuyos que tenga cerca (desde Cobre). |
| `Ñ` o `;` | Puerto | Entrena pesqueros, transportes, mercantes y barcos de guerra, y repara los que tiene cerca. Cuesta 175 de madera. |
| `'` | Astillero | Entrena submarinos y portaaviones (desde Atómica I). Cuesta 225 de madera. |
| `Ç` o `\` | Templo | Entrena sacerdotes y profetas y protege de las calamidades lo que tenga cerca. Cuesta 225 de madera y 50 de piedra. Ver [punto 21](#21-religión). |
| `<` o `]` | Muelle espacial | Hace naves y repara las que tiene cerca (época Espacial, mapas con espacio). Cuesta 500 de madera. |
| `[` | Torreta espacial | Defensa fija contra naves (época Espacial, mapas con espacio). Cuesta 100 de oro y 200 de hierro. |

Al final de la última página están los edificios que guardan unidades y, en *The Art of Conquest*, los de madera:

| Edificio | Desde | Coste | Qué hace |
|---|---|---|---|
| Fortaleza | Cobre | 350 de madera | Guarda 40 plazas de ciudadanos y tropas de tierra, que **no cuentan para la población**. |
| Teletransportador | Espacial | 1.000 de madera, 500 de piedra, 250 de oro y 125 de hierro | Envía hasta 15 plazas a cualquier tierra que ya conozcas. |
| Torre de empalizada | Cobre | 175 de madera | Una torre sin piedra, más débil que la normal y que no sube de nivel. |
| Empalizada | Cobre | 10 de madera por tramo | Una muralla con la mitad de vida que la de piedra. La puerta se abre igual. |

- **Entrar:** con tropas seleccionadas, clic derecho en el edificio. Si está dañado, los ciudadanos lo reparan primero.
- **Salir de la fortaleza:** `B` o la casilla del panel. Solo salen los que quepan en la población, empezando por el último que entró. Si
  tiene punto de reunión, van allí.
- **Si destruyen o convierten la fortaleza,** escapan los que quepan en la población y los demás mueren.
- **Teletransportar:** con el teletransportador seleccionado y gente dentro, clic derecho en el destino. Gasta sus 100 puntos de poder,
  que tardan 50 segundos en volver. También se puede salir con `B` sin gastar nada.

En *The Art of Conquest*, el granero investiga las **granjas robóticas** en la época Espacial: tus granjas dan comida solas, tanta como
con un ciudadano, y los que las trabajaban quedan libres.

La letra de cada casilla es la que vale: con edificios de un poder de civilización, las del espacio cambian.

El Capitolio no se construye: ya lo tienes al empezar o se consigue **poblando**.

**Al acabar un asentamiento**, los ciudadanos que lo han levantado se ponen a recoger lo más cercano, si hay algo a 12 celdas o menos.

**Poblar un asentamiento.** Selecciona ciudadanos, pulsa `H` y haz clic en el edificio:

| Ciudadanos dentro | El edificio pasa a ser |
|---|---|
| 5 | Centro de ciudad |
| 15 en total | Capitolio (caben hasta 50) |

El **Granero** también se puebla: con ocho dentro, sus granjas rinden un 24 % más.

- Quien entra **se queda para siempre** y deja de contar en tu población.
- **Rinde más lo que se descarga en él** de piedra, oro y hierro, si la mina está pegada. Es lo que se gana con la gente de dentro:

| Edificio | Dentro | Se descarga de más |
|---|---|---|
| Asentamiento | 1 a 5 | 5 % por ciudadano; con cinco ya es centro de ciudad |
| Centro de ciudad | 5 a 15 | 25 % al empezar y 37,5 % al llenarse, cuando pasa a Capitolio |
| Capitolio | 15 a 50 | 37,5 % hasta los 25 ciudadanos; desde ahí sube un 1,5 % con cada uno, hasta el 75 % |
| Granero | 1 a 8 | 3 % por ciudadano en la comida de sus granjas |

- Su panel dice cuántos hay dentro y cuánto suma.
- **Poblar no da moral por sí mismo**: la dan las casas. Pero solo la tienen el centro de ciudad y el Capitolio, así que poblar un
  asentamiento es lo que le abre la puerta ([punto 11](#11-moral-de-la-ciudad)).
- Un segundo Capitolio o un centro de ciudad también te protegen: no pierdes la partida mientras te quede uno.

Los edificios de la época nueva cambian de aspecto al avanzar.

## 7. Entrenar unidades

1. Selecciona un **edificio** que entrene (haz clic sobre él). La tarjeta cambia y muestra las unidades que puede sacar.
2. Pulsa la tecla de la unidad (`1` a `9`, o `0` para la décima) o haz clic en su casilla.
3. El coste se paga al encargarla. Cada edificio admite **40** encargos y los entrena de uno en uno.
4. Si no hay edificio que la entrene, la casilla queda bloqueada y la ficha dice cuál falta.

**Cada edificio tiene su propia cola:**

- Dos establos entrenan dos unidades a la vez. Cada unidad sale del edificio que la entrenó y va a su punto de reunión.
- Si seleccionas varios edificios del mismo tipo, los encargos se reparten entre ellos.
- Sin ningún edificio seleccionado, la tarjeta enseña los que tienes. Un clic te lleva a uno; el doble clic o `1/2 >`, al siguiente.
- Clic en un encargo del panel: lo cancela y devuelve todo su coste. `Supr` o clic derecho en la casilla quitan el último.
- Si el edificio cae, recuperas lo pagado por lo que quedaba en su cola.
- Los aviones se encargan en la base donde van a estar, con un máximo de 15 por base.

**Qué entrena cada edificio** (con los datos del juego):

| Edificio | Unidades |
|---|---|
| Capitolio (capital) | Ciudadano |
| Cuartel | Infantería de todas las épocas: del Lanzapiedras y el Clubman al Mosquetero, el Marine y el Guardián; el Médico, desde Imperial |
| Galería de tiro | Hondero, Arquero, Jabalina, Ballesta, Arco largo, arqueros montados |
| Establo | Jinete, Caballería, Caballero, Coracero, Dragón |
| Taller de asedio | Catapulta, Ariete, Trabuquete, Bombarda, Obús, Artillería, Coloso |
| Fábrica de tanques | Mark V, Sherman, Panzer, M1, Leopard, Gladiator, Centurión, antiaéreos |
| Fábrica cibernética | Minotauro, Pandora, Ares, Hiperión, Zeus |
| Laboratorio cibernético | Furia, Apolo (repara robots), Tempestad, Hades y Poseidón (ver [punto 22](#22-habilidades-de-los-robots)) |
| Aeropuerto | Aviones de varias clases (ver [punto 13](#13-aeronaves-y-barcos)) |
| Puerto | Pesqueros, transportes, mercantes y barcos de guerra |
| Astillero | Submarinos de ataque y portaaviones |
| Portaaviones | Aviones embarcados |
| Muelle espacial | Nave capital, portaaviones, transporte y corbeta espaciales |
| Portaaviones espacial | Cazas espaciales |
| Templo | Sacerdote y Profeta |

Las unidades también dependen de la época: algunas aparecen solo al avanzar, y la tarjeta muestra la época que hace
falta. Los nombres de esta tabla son los que usa el motor; manda el que sale en la tarjeta.

- **Unidades sustituidas:** al investigar una mejora de clase, la unidad vieja desaparece de la tarjeta y las que ya tenías se
  convierten en la nueva. Las de épocas pasadas tampoco salen.
- **Desde Imperial no hay galería de tiro** y desde Atómica I no hay establo: la infantería y los vehículos ocupan su lugar.
- **Curación:** el Hospital cura a tu gente y a la de tus aliados dentro de su radio, que se dibuja al seleccionarlo o al colocarlo. El Médico cura a las personas y el
  Apolo a los robots; en reposo van solos al herido que tengan a diez celdas o menos. Dos curaciones a la vez no se suman. El puerto, el muelle
  espacial y el aeropuerto también atienden a los barcos, naves y helicópteros aliados; los médicos, solo a los tuyos.

**Punto de reunión.** En la ficha del edificio, pulsa «Punto de reunión» y luego el sitio en el mapa o en el minimapa; «Quitar» lo borra. La
bandera del botón está verde si ya tiene uno. También vale sin botones: selecciona un edificio que entrene unidades y haz clic derecho en el suelo o
en el minimapa: una
bandera marca el sitio y las unidades nuevas irán allí. Si haces clic derecho en un recurso, los ciudadanos nuevos se
pondrán a recogerlo; con un puerto, los pesqueros nuevos irán al banco de peces que elijas. Para quitarlo, haz clic derecho sobre el propio edificio.
En un aeropuerto
vale para todos sus aviones, y además puedes poner uno distinto a cada clase ([punto 13](#13-aeronaves-y-barcos)).

## 8. Épocas

Hay quince épocas, de la **Prehistoria** a la **Espacial**. Tu partida empieza en la **Prehistoria**, salvo que elijas otra
en el menú.

Prehistoria · Piedra · Cobre · Bronce · Alta Edad Media · Edad Media · Renacimiento · Imperial · Industrial ·
Atómica I · Atómica II · Atómica Moderna · Digital · Nano · Espacial.

Para avanzar necesitas:

1. Un **centro de ciudad o un Capitolio** terminado.
2. **Dos edificios nuevos**, levantados desde el avance anterior. No cuentan casas, granjas, graneros, murallas ni torres; sí
   un cuartel, un asentamiento o un antiaéreo, por ejemplo.
3. Los **recursos** que cuesta. El primer avance de la partida cuesta la mitad y el segundo, el 80 %.

Pulsa `E` o haz clic en la casilla de época. Si falta algo, su ficha lo dice.

- **Tarda:** 125 segundos el paso a Piedra y algo más cada uno de los siguientes. La casilla enseña cuánto lleva, y el edificio sigue
  entrenando mientras tanto.
- **Cancelar:** clic derecho en la casilla de época. Se devuelve todo, y también si el edificio que avanza cae.
- Si no tienes centro de ciudad ni forma de conseguirlo, no se te piden ni el centro ni los edificios.
- Al avanzar se desbloquean unidades y edificios, y tus edificios cambian de aspecto.
- El rival cumple las mismas reglas y ahorra para avanzar.
- Las murallas aparecen desde Cobre.
- **La Espacial** solo existe en *The Art of Conquest*. Se llega desde Nano con 3.000 de comida, 1.500 de oro y 1.500 de hierro, y tarda 190
  segundos; o eligiéndola al configurar la partida. Trae el Muelle espacial y sus naves ([punto 13](#13-aeronaves-y-barcos)).
- El tiempo de cada coste de época aún no está calibrado contra una partida original.

## 9. Investigación

La investigación mejora la partida desbloqueando cosas. Pulsa `I` (o el botón de arriba a la derecha) para abrir el panel.

- El panel lista las tecnologías que el motor sabe aplicar, con su dibujo, su coste, su tiempo y lo que hacen. Primero salen las que
  puedes pedir ya; detrás, las demás en gris y con lo que les falta: otra tecnología, un edificio o una época.
- Arriba hay seis **pestañas** (Todas, Economía, Ciudad, Tierra, Mar y Aire) con el número de tecnologías que puedes pedir en cada una.
  Cambia con un clic o con `Tab`.
- Pasa de página con la rueda del ratón sobre el panel, con las flechas de abajo o con `RePág` y `AvPág`.
- Junto al título ves lo que se investiga, con su barra, y las cuatro casillas de la cola. Un clic en una casilla la cancela.
- Pulsa `1` a `9`, o haz clic en una fila, para encolarla. Hasta **4** tecnologías en cola.
- Cada tecnología se investiga en un edificio que la ofrezca (los de entrenar tropas, la capital, el Hospital, la Universidad o el Templo), en
  la época que le toca y con su requisito ya investigado.
- Hay cinco clases: las que **desbloquean o sustituyen unidades**, las que **mejoran torres y murallas** (en la capital), las
  de **vida y curación** (Hospital y Universidad), las de **recolección** (en la capital, el centro de ciudad y el Granero) y las de
  **religión** (Templo y Universidad). La fila dice lo que hace cada una.
- Si empiezas en una época avanzada, las mejoras de unidades y torres de las épocas anteriores ya están dadas.
- Las mejoras cuyo efecto no se entiende todavía no se ofrecen. Los nombres en español son del motor: los datos los traen en inglés.
- `Supr`, o el clic derecho sobre una fila en cola, cancela la investigación y devuelve su coste.
- `Esc`, o el clic derecho en otra parte del panel, lo cierra.
- La IA rival también investiga.

## 10. Población y límite de unidades

- El mapa tiene un **límite total de 500 unidades** (por defecto), repartido a partes iguales: **250 para cada bando**.
  Cámbialo con `--limite-unidades N` (de 20 a 9000) o en el menú.
- La población de la barra superior es `X/Y`, donde Y es tu parte del límite.
- Cada unidad cuenta lo que dice su ficha de datos. La **caballería cuenta como dos**.
- **Las casas no suben el límite.** Dan moral (punto 11).
- Si estás en el límite, no se pueden encolar más unidades hasta que pierdas algunas.
- Algunas civilizaciones suben ese límite con sus mejoras de población ([punto 20](#20-civilizaciones)).

## 11. Moral de la ciudad

La moral es un bonus de defensa que da tu ciudad. Un asentamiento no tiene; un **centro de ciudad** llega a 2 puntos y un
**Capitolio**, a 4.

- La suben las **casas**, un punto cada una, si ya están terminadas y caben **enteras** dentro del área. Con dos casas llenas un centro
  de ciudad y con cuatro, un Capitolio; las demás no suman.
- Cada punto de moral hace que las tropas de tierra dentro del área **aguanten un 10 % más** de daño: un 40 % más con los cuatro.
- Fuera del área se pierde. Si una tropa está en dos áreas tuyas, vale la mayor; no se suman.
- No protege de las calamidades ni del pulso iónico.
- El área se ve al seleccionar la capital o al colocar una casa. Los puntos aparecen en el anillo de cada unidad.
- Para defender un sitio avanzado: levanta un asentamiento, puéblalo con cinco ciudadanos y pon dos casas al lado.

## 12. Murallas y puertas

Disponibles desde la época **Cobre**. Cuestan piedra (el coste aparece arriba mientras trazas).

**Muralla (`N`):**

1. Pulsa `N`, aprieta donde empieza la muralla, arrastra y suelta.
2. Los tramos verdes se colocan; los rojos están ocupados o no se pueden pagar.
3. Las esquinas, diagonales y extremos se resuelven solos. Puedes seguir trazando hasta el clic derecho o `Esc`.

**Puerta (`M`):**

1. Pulsa `M`.
2. Haz clic sobre una muralla propia: cinco tramos rectos seguidos se convierten en una puerta.

**Qué hacen:**

- Las murallas **cortan el paso**: las unidades las rodean, y no pueden atravesarlas.
- Las puertas **se abren solas** a tus unidades cuando se acercan. A los enemigos no les dejan pasar.
- **Bloquear una puerta:** selecciónala, sin ciudadanos, y pulsa `M`. Bloqueada no deja pasar a nadie, tampoco a los tuyos. Solo se nota
  en su panel.
- **Las murallas paran los tiros rectos** del enemigo y reciben el daño. Los arqueros y lo que tira por encima, como la
  catapulta o la artillería, pasan, pero con 1 de alcance menos. Si no llegan y les mandas atacar, se acercan; en reposo no se mueven.
  Las tuyas y las de tus aliados no estorban a tus tiradores.
- De los rivales, solo el de tipo **Defensiva** se rodea de murallas.
- Los niveles siguientes (mejores murallas y puertas) salen en el árbol de investigación. Al terminar la investigación, las murallas, puertas y torres
  que ya
  tienes pasan también al nivel nuevo y conservan el daño que llevaran.

## 13. Aeronaves y barcos

**Aeronaves (desde la época Atómica I):**

- `G` levanta un **Aeropuerto** y `J` un **Antiaéreo**. El aeropuerto necesita terreno llano y libre.
- Con un aeropuerto seleccionado, la tarjeta ofrece aviones (`1` a `9`, `0`).
- Al mandarlos a un punto viran hacia él y, al llegar, dan vueltas a su alrededor. Los bombarderos hacen círculos más grandes.
  Para dar la vuelta frenan un poco y giran cerrados, y apuntan por delante de lo que se mueve. Las mejoras de velocidad también los hacen virar antes.
- Los aviones atacan **a pasadas**. Cuando se les acaba el combustible vuelven solos a repostar y repararse y siguen con su objetivo.
  Un clic derecho sobre tu aeropuerto los hace volver antes.
- **Cazas:** atacan solo a lo que vuela. **Cazabombarderos:** atacan también a tierra. **Bombarderos:** atacan a tierra y mar, sobre todo edificios.
- **Bombarderos atómicos:** el B-29 (Atómica II), el B-52 y el Titan. Al estallar, su bomba ciega un instante, levanta un hongo y deja el suelo quemado. Cuestan 700 de oro y 700 de hierro. Su bomba alcanza mucho más
  terreno y **daña también a los tuyos**, pero no a lo que vuela.
- **Antiaéreo:** dispara solo a lo que vuela.
- Caben **15 aviones por aeropuerto**. Si el aeropuerto cae, se pierden los que estén dentro.
- **El hangar.** Los aviones guardados no se ven en el mapa. Al seleccionar su aeropuerto (o portaaviones) hay tres casillas, una para
  **cazas y cazabombarderos**, otra para **bombarderos** y otra para **bombarderos nucleares**. Cada una dice cuántos hay dentro y, con un
  `+`, cuántos están en el aire.
  - **Uno a uno:** el icono del avión, a la derecha de la vida, enseña u oculta el hangar (`14/15`: aviones dentro y plazas). Hay una miniatura por
    avión, con su vida (verde) y su combustible (amarillo). Clic en una: sale solo ese. Clic derecho: lo
    eliges sin que salga, para mandarlo adonde quieras. Los que están en el aire salen apagados, y un clic los elige.
  - **Clic:** salen todos los de esa clase. Con `Mayús`, solo uno. Los que estén repostando o reparándose salen al acabar.
  - **Clic derecho** en la casilla y luego un clic en el mapa: les pone su **punto de reunión**, con una bandera de su color. Si el segundo
    clic es sobre la propia base, se quita.
  - **El punto de reunión es una orden que se repite.** En cuanto lo pones despegan todos los de esa clase: van allí, atacan lo que vean,
    vuelven a repostar y repararse y salen otra vez, hasta que lo quites. Pon el de los bombarderos junto a la base enemiga y el de los
    cazas sobre tu ciudad, por ejemplo. Si lo cambias, los que estén en vuelo van al nuevo; si lo quitas, vuelven.
  - Ojo con los **nucleares**: también atacan solos lo que vean en su punto, y su bomba daña a los tuyos.
  - Sin punto de reunión, los nuevos se quedan dentro y los que saques dan vueltas delante de la base, atacan lo que se acerque y, al
    acabarse el combustible, se guardan.
  - **Un punto para un solo caza:** selecciona el caza (o varios), pulsa `B` y haz clic en el mapa. Vale más que el de su aeropuerto. Sobre
    una base tuya, se quita.
  - Clic derecho en el mapa, sin tocar las casillas: el mismo punto para las tres clases (solo en el aeropuerto).
  - `B` selecciona todos sus aviones, los de dentro y los que vuelan.
  - Para guardarlos aunque haya punto de reunión, selecciónalos y haz clic derecho en la base: esos se quedan dentro.
- **Combustible.** Los aviones más modernos vuelan más tiempo. Además, se puede mejorar cada familia ([punto 19](#19-mejorar-las-unidades)): cada
  punto suma un 15 %. Los helicópteros y las naves espaciales no gastan combustible.

  | Época del avión | Vuela | Cada punto suma |
  |---|---:|---:|
  | Atómica I (Sopwith, Fokker, Gotha) | 30 s | 4,5 s |
  | Atómica II (P-51, Spitfire, B-17, B-29) | 34 s | 5,1 s |
  | Moderna (F-15, A-10, B-2, B-52) | 38 s | 5,7 s |
  | Digital (Jackal, Talon, Wyvern, Titan) | 42 s | 6,3 s |
  | Nano (Nebula, Phoenix) | 46 s | 6,9 s |

- Helicópteros y globos se quedan quietos en el aire y no repostan.
- **La pista es para uno cada vez.** Despegan y aterrizan de uno en uno, con un segundo y medio entre uno y otro. Los que vuelven dan vueltas
  sobre la base hasta que les toca, por orden de llegada, y bajar va antes que salir. Quien espera sin combustible no se estrella. Con
  muchos aviones conviene tener más de un aeropuerto.

**Los barcos no se montan unos en otros.** Cada uno deja sitio según lo que mide, también a los de otros jugadores, y los pesqueros se reparten
alrededor del banco. Al cruzarse pueden solaparse un momento.

**Al navegar** dejan una estela de espuma que se borra en unos segundos, se balancean y viran poco a poco. Es solo aspecto: no cambia su
velocidad ni el combate. La estela de los submarinos es más tenue, y la de los que no has descubierto no se ve.

**Barcos.** Levanta un **Puerto** (`Ñ` o `;`) en la orilla y selecciónalo para entrenar:

- **Pesquero:** clic derecho en un banco de peces: los verás nadar en círculos y saltar de vez en cuando. Lleva la comida al puerto más cercano.
- **Helicópteros de transporte:** el Chinook (Atómica Moderna) y el Pegasus (Digital) salen del aeropuerto por 75 de oro y 75 de hierro. Llevan 10
  plazas, no tienen armas y se cargan y descargan como el transporte del mar, pero en cualquier tierra. Si los derriban, caen con todos.
- **Transporte:** tiene 10, 12 o 14 plazas, según su mejora. Cada unidad ocupa las mismas que en la población: un soldado una, un jinete dos.
  - Con tropas seleccionadas, clic derecho en el transporte las sube.
  - Con el transporte seleccionado, clic derecho en tierra las desembarca. Con `Ctrl`, o con `W` y clic, desembarcan atacando.
  - `B` las baja en la orilla que tenga al lado.
  - Si se hunde, se pierde todo lo que lleve.
- **Barcos de guerra:** cada clase tiene ventaja sobre otras. Para tener los modelos nuevos hay que investigar su mejora en
  el puerto; avanzar de época no basta.
- **Submarino de ataque** (190 de madera y 190 de hierro): sale del astillero. Va oculto: solo lo descubren las
  fragatas, otros submarinos de ataque, las torres y el helicóptero Sea King, o él mismo durante 5 segundos al atacar.
- **Submarino nuclear** (600 de oro y 600 de hierro): sale del astillero y también va oculto.
  - Selecciónalo, pulsa `L` y haz clic en un punto explorado, a 24 celdas del juego como mucho.
  - El misil daña a unidades de tierra y edificios, **también a los tuyos**, la mitad a las murallas y nada a barcos ni aviones.
  - Recarga en 15 segundos y nunca dispara por su cuenta. Si te lanzan uno, sale un aviso y un círculo rojo donde va a caer.
- **Portaaviones** (300 de madera y 300 de oro, ocupa 2 de población): sale del astillero y lleva hasta 15 aviones.
  - Con él seleccionado, las cifras encargan aviones (60 de oro y 60 de hierro cada uno) y `B` pasa la selección a ellos.
  - **Versiones B**: Corsair-B, F-14B y, con la expansión, Avenger-B. Cuestan un 10 % más y, en lugar de disparar, sueltan **tres bombas**
    con daño en zona sobre tierra, edificios y barcos. Al gastarlas vuelven solos a cargar otras tres y siguen con su blanco. No atacan a lo que
    vuela. Llevan una «B» en el retrato, y su ficha dice cuántas bombas les quedan. Van en la casilla de bombarderos del hangar.
  - **Blindaje**: quita una parte de cada golpe, sea del arma que sea. El Enterprise empieza con un 15 %, el Nexus con un 25 % y el espacial
    con un 15 %. Se mejora en su propia casilla del panel de mejoras.
  - Ve cuatro veces más lejos que en los datos del juego, y el espacial, el doble. Los aviones ven un 60 % más; los helicópteros, igual que antes.
  - Tiene las mismas casillas de hangar que el aeropuerto, y se les pone punto de reunión igual.
  - Vuelven solos a repostar y repararse, aunque el barco se mueva. Clic derecho en el barco los hace volver antes.
  - Si se hunde, caen los que lleve a bordo. Los que estén en el aire buscan otro portaaviones con sitio o se estrellan.
  - **Armas** (solo con la regla extra «Portaaviones con armas»): el icono de la diana de su ficha, a la derecha de la vida, enseña u oculta sus
    cuatro huecos (cerrado al empezar, como el hangar). Haz clic en uno libre y
    elige qué montar; se puede repetir. Solo sirven a ese barco y las conserva al mejorarlo.

    | Arma | Coste | Montaje | Alcance | Ataca a |
    |---|---|---|---|---|
    | Cañón | 25 de oro y 75 de hierro | 15 s | 14 | Tierra, edificios y barcos |
    | Cañón antiaéreo | 50 de oro y 50 de hierro | 15 s | 12 | Aviones y helicópteros |
    | Lanzatorpedos | 50 de oro y 75 de hierro | 20 s | 13 | Barcos y submarinos descubiertos |

    Disparan solas, también en marcha. El cañón y el antiaéreo son para defenderse; los torpedos hacen mucho daño. Clic derecho en un hueco lo vacía: a medio montar devuelve
    el
    coste; ya montada, no.

**Naves espaciales.** Solo en *The Art of Conquest*, en la época Espacial y en mapas con espacio (el bioma «Espacio»). El vacío es como un
mar: las naves van por él y no pisan tierra, y a pie no se cruza.

1. Con ciudadanos, elige el **Muelle espacial** (`<`) y ponlo en el vacío, tocando el borde de la tierra.
2. Selecciónalo y encarga naves con las cifras. Las que estén a 9 celdas o menos se reparan solas.

| Nave | Coste | Vida | Para qué sirve |
|---|---|---|---|
| Nave capital | 500 de oro y 500 de hierro | 8.000 | La más fuerte: 200 de ataque cada 2 segundos, alcance 8 |
| Corbeta espacial | 200 de oro y 200 de hierro | 2.500 | Combate más barato: 150 de ataque cada 2,5 segundos |
| Transporte espacial | 200 de oro y 200 de hierro | 1.800 | Lleva 30 unidades de tierra; se carga y descarga como el del mar |
| Portaaviones espacial | 200 de oro y 200 de hierro | 8.000 | No dispara: fabrica cazas |
| Caza espacial | 175 de oro y 175 de hierro | 1.400 | Vuela por todas partes, se queda quieto en el aire y no gasta combustible |

La **Torreta espacial** (`[`) se pone igual que el muelle y dispara sola a las naves enemigas. En los mapas sin agua, el rival también
levanta un muelle, cruza el vacío y desembarca si no puede llegar a pie.

**Comercio entre puertos.** Necesitas dos puertos tuyos, a 20 celdas de agua o más, y un **mercante** (150 de madera):

1. Selecciona el mercante y haz clic derecho en el otro puerto.
2. Elige qué trae: `Z` comida, `X` madera, `C` piedra, `V` oro o `N` hierro. Puedes cambiarlo en marcha; vale desde la
   siguiente carga.

- Cuanto más lejos estén los puertos, más rinde. A unas 40 celdas, un mercante trae más o menos lo que recoge un ciudadano; a
  200, casi el doble. Más allá de 200 celdas ya no rinde más.
- Más de tres mercantes en la misma ruta no traen más.
- Si hunden al mercante, se pierde la carga. Si cae uno de los puertos, busca otro tuyo o se para y te avisa.

## 14. Combate

**Por dónde se puede pasar:**

- Las unidades de tierra **no cruzan el agua, el espacio ni los edificios terminados**: los rodean. Las aeronaves van por todas partes.
- Si mandas a alguien a un sitio al que no se llega, va a lo más cerca que puede y se para.
- Quien queda bajo un edificio nuevo sale solo. Entre edificios tuyos muy juntos se puede pasar; entre los del rival, no.
- Un grupo llega en formación casi cuadrada, sin amontonarse.

**Cómo se lucha:**

- Las unidades **se defienden solas**: si un enemigo se acerca a una unidad quieta, la unidad lo ataca.
- Para atacar a un enemigo concreto, selecciona tus unidades y haz clic derecho sobre él.
- Cada unidad tiene vida, ataque, alcance y velocidad. Los datos del juego dan estos valores, y algunas clases
  hacen más o menos daño a otras. Algunas unidades no pueden atacar a ciertos tipos.
- **Armaduras:** cada unidad tiene armadura contra choque, flecha,
  punzante, bala y láser. La armadura se resta de cada golpe del tipo que corresponde, y siempre pasa al menos 1 punto.
  La fórmula es una suposición del proyecto, no confirmada con el juego original.
- **Daño en zona:** las armas que estallan dañan a todos los enemigos de alrededor, nunca a los propios. La excepción son las nucleares, que dañan
  a todos. Cada arma tiene su radio y sale en la ficha: «Zona 1,7 a 2,6» es el golpe entero hasta 1,7 celdas y cada vez menos hasta 2,6.
  - **Bombardeo** (catapultas, cañones, artillería, morteros, bombarderos y barcos de guerra): son las que llevan ese anillo de fuera.
  - **Torres, elefantes, lanzallamas, helicópteros y robots:** solo el primer número. Las nucleares, también, pero es el mayor: 3,5.
  - **Edificios:** les cuenta la pared más cercana, no el centro. Un tiro contra un edificio estalla en la pared que da a quien dispara, así que
    también alcanza a quien esté pegado a ella y a los edificios vecinos.
- **Comportamiento (`O`):** dice qué hacen tus unidades cuando están paradas y ven a un enemigo. Cámbialo con `O` o con la casilla de arriba a la
  derecha del panel (clic, la siguiente; clic derecho, la anterior). Al empezar son agresivas.
  - **Agresivo:** van a por él.
  - **Defiende:** van solo si se acerca a su puesto, y luego vuelven a él.
  - **Mantiene:** no se mueven; atacan a lo que tengan a tiro. Los médicos curan sin ir a buscar heridos.
  - Una orden tuya manda siempre. Los ciudadanos, los barcos de trabajo y los aviones no lo tienen.
- **Avanzar atacando (`W`) y patrullar (`Y`):** las unidades persiguen al enemigo un trecho corto y vuelven a su camino. Con la orden
  normal de mover no se paran a pelear.
- **Escoltar (`S`):** las unidades rodean a otra y van con ella. Atacan a quien se acerque, no lo persiguen lejos y vuelven a su lado, hasta que les
  des
  otra orden o muera a quien escoltan. Vale también con barcos, helicópteros y aviones: un caza que escolta a un bombardero espera en tierra y sale
  con él.
- **Explorar (`F`):** van solas a lo más cercano que no has visto y, al verlo, a otro sitio; si mandas a varias, se reparten. No se paran a pelear, y
  se quedan
  donde acaben cuando no queda nada a su alcance. No hace nada si se juega con todo el mapa a la vista.
- **Botones:** las cuatro órdenes (Avanzar atacando, Patrullar, Escoltar y Explorar) van en una franja arriba de la ficha de
  la unidad, en la misma pieza. La que están cumpliendo sale en amarillo. En la ficha de un edificio que entrena, esa franja trae
  «Punto de reunión» y «Quitar» ([punto 7](#7-entrenar-unidades)).
- **Aviso de ataque:** si atacan algo tuyo que no estás viendo, sale un aviso y el sitio parpadea en el minimapa. Espacio te lleva allí si no tienes
  nada seleccionado.
- **Panel:** al seleccionar una unidad ves su vida, ataque, alcance, velocidad y las cinco protecciones. Con el ratón encima de una
  sale su explicación, y con un clic [se mejora](#19-mejorar-las-unidades).
- **Quién gana:** pierde el bando que se queda **sin unidades y sin edificios donde entrenarlas**, o el que tuvo Capitolio
  y **se queda sin ninguno y sin nada que lo sustituya**: un centro de ciudad, un puerto o un astillero terminados bastan para seguir jugando, y
  vale igual para el rival. Con un centro de ciudad puedes volver a tener Capitolio poblándolo
  ([punto 6](#6-ciudadanos-y-construcción)). Si el escenario no te da Capitolio, no pierdes por eso. Si la partida se gana con maravillas,
  gana quien las tiene en pie al acabar la cuenta atrás ([punto 25](#25-héroes-y-maravillas)).

## 15. Primera partida paso a paso

Las órdenes están en el [punto 4](#4-controles).

1. Abre el menú (`./jugar.sh` en la carpeta portable, o `build/ee-play --menu "/ruta/a/tu/copia"` desde el repositorio) y entra en **Escaramuza**. En
   **Mapa** elige «Aleatorio»,
   deja lo demás como está y pulsa **Empezar**. Para practicar sin prisa, pon el rival en «Solo se defiende». Empiezas con
   la capital, cuatro ciudadanos y recursos alrededor.
2. **Recolecta:** haz clic izquierdo sobre un ciudadano y clic derecho sobre un árbol o una mina cercanos.
3. **Construye una casa:** con un ciudadano seleccionado, pulsa `Z`, luego clic para colocarla. La casa da moral a la
   capital, así que colócala dentro de su área.
4. **Entrena ciudadanos:** haz clic sobre el Capitolio y pulsa `1`. Con más ciudadanos recolectas antes.
5. **Levanta un Cuartel:** con un ciudadano seleccionado, pulsa `X` y coloca el edificio. El Cuartel entrena soldados.
   Espera a que termine la obra; si tiene pocos ciudadanos, tarda más.
6. **Entrena soldados:** haz clic sobre el Cuartel y pulsa la tecla de la unidad que quieras. Si no tienes recursos, la casilla
   te lo dice.
7. **Avanza de época** con `E`. Te hacen falta dos edificios, como el Cuartel del paso 5 y un asentamiento (`T`).
8. **Investiga** con `I`, luego `1`, cuando aparezca una tecnología útil.
9. **Defiende:** arrastra un recuadro sobre tus soldados y haz clic derecho sobre el enemigo que se acerque. Guárdalos con `Ctrl` + `1`
   para recuperarlos luego con `1`.
10. **Gana:** destruye las unidades y la capital del rival. Sale el cartel de **Victoria**. Pulsa `R` para jugar otra vez.

Recuerda que el rival **ataca por oleadas**: levanta defensas antes de crecer demasiado.

## 16. Consejos

- Mantén a los ciudadanos recolectando: es lo que paga todo.
- Pon un asentamiento junto a cada mina lejana para no caminar hasta el depósito más cercano.
- Casas cerca de la capital dan moral, y la moral mantiene vivas a tus tropas de tierra.
- Usa murallas para encauzar al enemigo. Las puertas te dejan pasar a ti.
- Si una casilla está bloqueada, mira su ficha: dice si falta época, tecnología, edificio o recursos.
- Para equipos lentos: `--sin-sombras --sin-suavizado`.
- Para probar sin ventana, usa `--check` o `--captura`.

## 17. Qué falta respecto al juego original

Lo que **ya funciona**: recolección con depósitos y límite de seis por fuente, construcción con ciudadanos, colas de
entrenamiento, épocas, investigación de un grupo de tecnologías, población y moral, murallas y puertas, aviones con
combustible y aeropuerto, animaciones de cada oficio y de ataque, proyectiles, explosiones, andamios y escombros, niebla de guerra, puertos con pesca,
transportes, barcos de guerra, portaaviones y comercio, templos con sacerdotes, profetas y calamidades, habilidades de los robots, diplomacia,
multijugador en red local, civilizaciones, campañas con sus objetivos, diálogos y voces, escenarios con todos sus jugadores, partidas guardadas, combate con las clases, armaduras y explosiones del
juego, y victoria y derrota.

Lo que **todavía no se puede jugar** en esta versión:

- **Sonido de ambiente** y los temas originales del juego, que están en otro formato. La música de fondo se pone con ficheros `.mp3`.
- **Senderos**, un poder de civilización: aquí los árboles no cortan el paso y no tendría efecto. Los otros 22 funcionan ([punto
  20](#20-civilizaciones)).
- De las campañas, 44 de las 55 misiones no se han jugado hasta el final: alguna podría tener un paso que no se pueda completar ([punto
  26](#26-campañas)).
- En el espacio faltan los meteoritos y las tecnologías que mejoran las naves, y el rival no pone torretas ni portaaviones espaciales.
- El rival no usa la fortaleza, el teletransportador, la empalizada ni los helicópteros de transporte.
- Mejorar varias unidades a la vez, y cambiar de sitio los puntos ya gastados ([punto 19](#19-mejorar-las-unidades)).
- Repetir sola la producción de un edificio, y teclas para elegir el avión sin órdenes o inactivo más cercano.
- Guardar una partida en red y volver a entrar en ella ([punto 24](#24-multijugador-en-red-local)).

Lo que **falta o es provisional**:

- Las reservas iniciales por defecto, la ayuda de la capital y la escala de velocidad son provisionales.
- Qué edificios cuentan para avanzar de época es, en parte, una suposición.
- El coste de reparar, y la cantidad y el radio de la curación, son suposiciones.
- El rival no construye helicópteros, aviones atómicos ni submarinos nucleares. De los poderes de civilización que se activan a mano, solo usa el
  mercado y la base de misiles.
- El tiempo de conversión, parte del daño de las calamidades y parte de lo que hacen los robots son cifras propias.
- Las maravillas no suben de precio en las épocas tardías: ese dato no se ha encontrado en los datos del juego.
- La fórmula de las armaduras y el daño completo en todo el radio de una explosión son suposiciones.
- Si el agua separa las dos capitales, el rival construye puertos y desembarca, pero en algunos escenarios no llega a atacar, porque empieza con la
  población llena o sin comida o madera a su alcance.
- Los árboles no cortan el paso.
- El final cuenta las unidades que has perdido, pero no las que has destruido al rival.

## 18. Problemas frecuentes

Al montar la carpeta portable (`make portable`), los avisos empiezan por `portable:`.

| Mensaje o síntoma | Causa y solución |
|---|---|
| `portable: falta: ...` (con `gcc`, `make`, `sdl2-config` o `ldd`) | Faltan programas. En Ubuntu o Debian: `sudo apt install gcc make libsdl2-dev`. |
| `indica tu copia del juego con --juego CARPETA` | No se encontró tu copia y no se pudo preguntar. Repite la orden con `JUEGO="..."`. |
| `no existe la carpeta '...'` | La ruta de `JUEGO` no es correcta. En Windows, escríbela entre comillas simples tal como aparece en el Explorador. |
| `no encuentro el data.ssa del juego base en '...'` | La carpeta indicada no contiene el juego base. Indica la que tiene `Empire Earth/Data` (o su `Data`). |
| `... esta en un repositorio git que no la ignora` | Los datos del juego podrían subirse con el código. Usa la salida por defecto (`portable/`) o una carpeta fuera del repositorio con `SALIDA="..."`. |
| `... ya existe y no es una carpeta portable de este motor` | La carpeta de salida ya tiene otras cosas. Elige otra con `SALIDA="..."`. El montaje no borra nada. |
| `la copia del juego no puede estar dentro de la salida` | La carpeta con tu copia está dentro de la carpeta portable. Muévela fuera. |
| `aviso: no esta The Art of Conquest` | No está la expansión en la carpeta indicada: se monta solo el juego base. Es normal si no la tienes. |
| `la carpeta se ha montado, pero el menu no arranca` | El montaje ha terminado, pero el motor no arranca. Mira el texto que sale debajo del aviso. |
| `A este Linux le falta ...` (al abrir `./jugar.sh`) | La carpeta se montó en otro Linux con una biblioteca más reciente. Vuelve a montarla en este equipo. |
| `Jugar.bat` no abre nada, o dice que no reconoce `wsl.exe` | Falta WSL en esa copia de Windows. Instala WSL con Ubuntu, o monta la carpeta con el compilador de Windows (ver el [punto 1](#1-qué-es-y-qué-necesitas)). |
| `--escaramuza requiere --assets para usar epocas y tasas reales` | Falta `--assets "$BASE/data.ssa"`. Añádelo (solo con `build/ee-play`; la carpeta portable ya lo hace). |
| `--captura requiere --escaramuza` | La captura solo funciona con `--escaramuza`. |
| `no se pudo crear la ventana SDL` | No hay pantalla gráfica. En WSL hace falta un servidor gráfico (WSLg). |
| Ventana mínima | No bajes de `640x480`: el panel no cabe. |
| **Dibujo** dice «Tarjeta no disponible» | No se ha podido abrir OpenGL 2.1 y dibuja el procesador: se juega igual, más lento. El motivo sale debajo, en **Opciones**, y entero en `dibujo.txt`, junto a `pantalla.txt`. Suele ser el controlador: instala el del fabricante de la tarjeta, no el que pone Windows. También pasa en un escritorio remoto o en una máquina virtual. Si pone `llvmpipe` y `Mesa … ubuntu`, lo que se ha abierto es la versión de Linux, no la de Windows: vuelve a montar la carpeta, que las de antes del 30 de diciembre de 2026 saltaban a ella si estaban dentro de WSL (`\\wsl…`). |
| No se ve bien o no abre desde que dibuja la tarjeta gráfica | Elige **Procesador** en **Opciones**, **Dibujo**, o arranca con `--software`. Actualizar el controlador de la tarjeta suele arreglarlo. |
| La partida va lenta | Mira en **Opciones** que **Dibujo** diga «Tarjeta gráfica». Quita las sombras y los bordes suaves en **Opciones** (o `--sin-sombras --sin-suavizado`), o usa una ventana más pequeña con `--tamano`. El dibujo ya reparte el trabajo entre los núcleos del procesador. |
| El build de 32 bits no abre ventana | Sin SDL2 de 32 bits, `ee-play` de 32 bits solo hace capturas con `--captura`. |
| Una casilla no hace nada | Mira su ficha: suele faltar la época, la tecnología, el edificio o los recursos. |
| Un edificio no se puede colocar | La ficha de la huella dice el motivo (sobre otro edificio, un recurso, el agua o fuera del mapa). |
| Mi bando no tiene Capitolio ni puede entrenar ciudadanos | Es lo que trae el escenario. Elige otro (ver el [punto 2](#2-arrancar-una-escaramuza)). |
| No se oye nada | Pulsa `F8` por si está silenciado y mira **Volumen** en **Opciones**. Sin tarjeta de sonido se juega en silencio. |

## 19. Mejorar las unidades

Selecciona **una sola unidad** y haz clic en la casilla de lo que quieras mejorar. Mejora **toda su familia**: las que ya tienes,
sin pagar nada más, las que entrenes y también las que salen de ella al investigar. Garrote, maza, espada corta y espada larga
son una misma familia, así que al evolucionar no pierdes los puntos.

- La casilla enseña el valor y lo que has sumado: `12 +3`. En el retrato están los puntos gastados: `7/20`.
- Las casillas con borde azul se pueden pagar ahora. Las apagadas no se mejoran en esa unidad.
- El ratón encima dice cuánto subirá, lo que cuesta, lo que tarda y por qué no se puede, si es el caso.
- **Clic derecho** en la que está en marcha la cancela y devuelve todo lo pagado.

Cada mejora gasta un punto y sube un 15 % en casi todo y un 10 % la velocidad, siempre sobre el valor original. Los
aviones tienen una casilla más, la del reloj: el **combustible**, que alarga su tiempo de vuelo. Cuesta la mitad de
lo que cuesta la unidad seleccionada; la vida, el precio entero. Los portaaviones tienen la del **blindaje**, en tanto por ciento: cada punto
lo sube un 10 % de lo que traía.

| | Equilibradas | Clásicas |
|---|---|---|
| Puntos por familia | 20, y 10 como mucho en cada estadística | 10 |
| Tiempo | 15 segundos, una a la vez por familia | Al momento |
| Repetir la misma | La segunda, por 1,5; desde la tercera, por 2 | Siempre al mismo precio |
| Del punto 11 al 20 | Suben cada vez menos (del 80 % al 20 % de una normal) y cuestan más (de 1,2 a 2 veces) | No hay |
| Unidades nuevas | Del 11 al 20, cada punto las encarece un 2 %; con 20 puntos, un 20 % | Sin recargo |

El modo se elige en «Mejoras» al configurar la partida. El rival también mejora sus unidades, cuando le sobran recursos.

No se mejoran ciudadanos, médicos, edificios ni mercantes. Quien pelea cuerpo a cuerpo no gana alcance. Los puntos gastados no se
pueden cambiar de sitio.

## 20. Civilizaciones

En el menú principal, **Civilizaciones** enseña las del juego y deja crear las tuyas.

**Jugar con una.** En la configuración de la partida, abre **Jugadores y bandos** (el botón «2 jugadores») y elígela para ti y para cada rival:
ninguna, al
azar, una tuya o una del juego. Debajo se lee qué hace su poder. Al empezar, un aviso dice con cuál juegas. Sus mejoras cambian precios, tiempos,
vida, ataque y lo demás, y los paneles ya enseñan los números con ellas.

De los 23 poderes funcionan 22. Estos trabajan solos o con las órdenes de siempre:

| Poder | Qué hace |
|---|---|
| Esclavitud | Al morir ciudadanos enemigos sale uno tuyo del Capitolio, si te queda población. Cada vez hacen falta más. |
| Emisarios | Tus sacerdotes van ocultos. |
| Exploración | Tus capitolios y centros de ciudad ven mucho más lejos. |
| Seguro | Recuperas el 10 % de lo que costó cada unidad o edificio que pierdes. |
| Metalurgia | Si te falta oro pagas con hierro, y al revés. |
| Camuflaje | Arqueros, infantería a distancia, tanques y artillería se ocultan tras diez segundos quietos. |
| Expansionismo | Tus asentamientos ya son centros de ciudad al terminarlos. |
| Conquistadores | Tu caballería con armas de fuego ve más lejos. |
| Flechas ardientes | Tus arqueros incendian solos edificios y barcos, y el fuego puede pasar a los de al lado. |
| Minería avanzada | Caben siete ciudadanos, y no seis, en cada mina y en cada fuente de forraje. |
| Adaptación | Al convertir un asentamiento o un centro de ciudad con un sacerdote, desde la época III, le robas a su dueño un poder o un avance. |
| Torre de sacerdotes | Un edificio que convierte solo a los enemigos que se le acercan. |
| Ciberninja | Desde la época XV, el cuartel entrena ninjas ocultos que paran un edificio enemigo durante 150 segundos. |
| Paracaidistas | Desde la época XI, el aeropuerto hace un avión que suelta ocho soldados en su punto de reunión. |
| Base de misiles | Desde la época XIII, guarda hasta cinco misiles, que se lanzan como los de los submarinos: `L` y clic. Entre un disparo y el siguiente pasan 30 segundos. |

Y estos tienen botón y tecla:

| Poder | Con qué elegido | Tecla | Qué hace |
|---|---|---|---|
| Mercado | El mercado | `Z` `X` `C` `V` compran; `B` `N` `M` `,` venden | Cambia comida, madera, piedra y hierro por oro, de 100 en 100. Comprar mucho de algo lo encarece. |
| Fanatismo | Infantería | `F` | 25 % más de daño durante 30 segundos, a cambio de un 20 % de vida. |
| Comandos SAS | Los SAS | `S` y clic en un edificio enemigo | Ponen una carga que estalla sola. Los ciberninjas usan la misma tecla. |
| Fabricación inmediata | Un edificio que entrene | `Ñ` o `;` | Desde el minuto 5, entrega al momento lo que pidas por un 50 % más. |
| Bundeswehr | Ciudadanos | `F7` | Los convierte en partisanos por 40 de hierro cada uno, de la época IX a la XII. |
| Ocultación | Un Capitolio | `F7` | Oculta 45 segundos lo que tiene alrededor. Gasta 75 de poder. |
| Cruzados | Los cruzados | `C` y clic | Convierten a un enemigo. El clic derecho ataca. |

Con la torre de sacerdotes elegida, el clic derecho sobre un enemigo le dice a quién convertir. Senderos se puede elegir, pero no hace nada.

**Verlas.** A la izquierda están las tuyas y las del juego, por épocas; a la derecha, su poder (solo en *The Art of Conquest*) y sus
mejoras por grupos, con el porcentaje y los puntos que cuestan. Arriba a la derecha se cambia entre el juego base y la expansión.

**Crear una.** Pulsa **Nueva**, o **Copiar** para partir de la elegida. Escribe el nombre, elige un grupo a la izquierda y marca
sus mejoras a la derecha.

- Hay **135 puntos**. No se puede marcar lo que no cabe.
- Cada mejora que marcas **encarece las demás de su grupo**, y al quitarla se abaratan. Lo que sube lo dice cada grupo.
- Puedes tener **dos poderes** como mucho, y también gastan puntos.
- Alguna del juego pasa de 135. Al copiar una así, quita algo antes de guardar.
- En el juego original son 100 puntos y un poder. No hemos comprobado si admite una civilización que se pase de eso.

**Modificar** y **Borrar** solo valen para las tuyas; borrar pide confirmación. El nombre no puede ser el de una del juego ni repetirse.

| Tecla | En la lista | Al crear |
|---|---|---|
| Flechas | Elegir; izquierda y derecha cambian de lado | Igual |
| `Intro` o espacio | Modificar la tuya o copiar la del juego | Marcar o quitar |
| `N`, `C`, `M`, `Supr`, `J` | Nueva, copiar, modificar, borrar, cambiar de juego | — |
| `Tab` | Siguiente control | Siguiente control |
| `Esc` | Volver al menú | Cancelar; pregunta si hay cambios |

Se guardan como ficheros `.civ`, el formato del juego, en la carpeta `civilizaciones`, junto a la de `partidas`: en Linux,
`~/.local/share/motor-ee/civilizaciones`; en Windows, `%APPDATA%\motor-ee\civilizaciones`; en la carpeta portable, dentro de ella. Con
`--menu CARPETA --partidas CARPETA` quedan en `CARPETA/civilizaciones`. La copia del juego no se toca.

## 21. Religión

El **Templo** (`Ç`, o `\` donde no hay cedilla) entrena sacerdotes y profetas. Los dos gastan **poder**: es la barra violeta que
llevan encima, y el panel dice cuánto tienen de 100. Nacen sin poder y lo recuperan solos con el tiempo.

**Sacerdotes** (50 de comida y 125 de oro). Hacen tuyas las unidades del enemigo.

1. Selecciona uno o varios y haz clic derecho sobre un enemigo. Necesitan el poder lleno, que tarda unos 25 segundos.
2. Se acercan hasta 4 celdas y lo convierten: 4 segundos una persona; 8, la caballería, las máquinas o un religioso; 20, un edificio.
3. Al acabar gastan el poder y vuelven a empezar.

- Quietos y con el poder lleno, convierten solos a los enemigos que se acerquen. A los edificios, solo si se lo mandas.
- No se convierten aviones, helicópteros, barcos, submarinos, robots, animales, murallas ni el Capitolio. A los robots los convierte el
  Poseidón.
- Para convertir a otros religiosos hay que investigar Printing Press (Renacimiento), y para los edificios, Missionaries (Imperial).
- Lo convertido pierde lo que llevara. Si es un edificio, su dueño recupera lo pagado por los encargos en cola.

**Profetas** (200 de comida y 200 de oro; ocupan 5 de población). Lanzan calamidades. Selecciona uno, elige la calamidad y haz clic
donde la quieras. El círculo naranja enseña a cuánto llega; si sale rojo, ahí no se puede.

| Tecla | Calamidad | Poder | Se apunta a | Qué hace |
|---|---|---:|---|---|
| `Z` | Terremoto | 50 | tierra | Derriba edificios y murallas durante un minuto. |
| `X` | Huracán | 100 | agua | Lanza rayos a los barcos. Para moverlo, haz clic en él y luego en el agua. |
| `C` | Peste | 100 | una unidad | Mata poco a poco y se contagia a quien esté cerca. |
| `V` | Malaria | 100 | una unidad | Deja a un grupo casi sin vida, pero no mata. |
| `B` | Volcán | 60 | tierra o agua | Tira bolas de fuego a todo lo que tiene alrededor. |
| `N` | Lluvia de fuego | 75 | un edificio o un barco | Lo quema y puede pasar a los de al lado. |

**Las calamidades dañan también a los tuyos y a tus aliados.** El profeta se queda quieto 3 segundos antes de lanzarla.

**Cómo protegerse.** Al seleccionar o colocar estos edificios se ve hasta dónde llegan:

- **Templo** (círculo violeta): dentro no se puede lanzar ninguna calamidad y las de fuera no hacen daño. Vale para cualquiera que esté dentro,
  también para el enemigo.
- **Universidad** (círculo azul): dentro no pueden convertir a los tuyos ni a tus aliados.
- Los dos círculos crecen con sus investigaciones, una cada pocas épocas.
- Contra la peste, aparta a los enfermos de los demás; un hospital les cura lo que les va quitando.

**El rival** también levanta templos, manda sacerdotes detrás de sus oleadas y lanza la calamidad que más daño te haga. El tipo **Religiosa** lo hace
mucho más que los
demás, con menos soldados: se elige en **Jugadores y bandos**.

## 22. Habilidades de los robots

Cuatro robots de las últimas épocas gastan **poder**, como los sacerdotes: es la barra violeta que llevan encima y se rellena sola. Selecciona uno,
elige la habilidad y haz clic donde la quieras; si están lejos, se acercan. El círculo naranja enseña a cuánto llega; si sale rojo, ahí no se puede.

| Tecla | Habilidad | Robot | Poder | Se apunta a | Qué hace |
|---|---|---|---:|---|---|
| `Z` | Escudo | Apolo | 50 | uno de los tuyos | Para la mitad de cada golpe durante 45 segundos, hasta 2000 puntos. |
| `X` | Pulso iónico | Apolo | 100 | un sitio | Los enemigos que haya reciben un 25 % más de daño durante 90 segundos. |
| `C` | Salto temporal | Hades | 60 | una unidad | Desaparece y vuelve al mismo sitio a los 20 segundos. Después, durante 45 segundos nadie puede volver a mandarla. |
| `V` | Teletransporte | Hades | 25 | tierra que ya conozcas | El Hades viaja en un instante, pero pierde la mitad de su vida. |
| `G` | Nanovirus | Hades | 80 | un robot | Le quita vida durante 45 segundos y se contagia a los de al lado. |
| `B` | Resonador | Tempestad | 75 | un sitio | Daña a los enemigos que haya, más a los que más fuerte atacan. Nunca les quita más de media vida. |
| `N` | Tormenta de antimateria | Tempestad | 100 | un sitio | Daña a lo que vuela. Para moverla, haz clic en ella y luego donde quieras. |
| `K` | Estallar | Furia | — | — | Estalla y daña a los enemigos y edificios de alrededor. También estalla cuando la destruyen. |

**Si un Hades enemigo se lleva a una de tus unidades,** no la has perdido. Un aro azul marca dónde volverá, con los segundos que faltan.

**El nanovirus y la tormenta dañan también a los tuyos y a tus aliados.** Los templos no protegen de ninguna de estas habilidades.

**Poseidón.** No lanza nada. Hace tuyos los robots del enemigo: clic derecho sobre uno, con el poder lleno, y en 4 segundos cambia de bando (3 en la
expansión). Tarda 50 segundos en recuperar el poder. Además oculta a los tuyos que tenga cerca, menos los que vuelan: el enemigo solo los ve a 4 celdas o menos. A él sí se le ve.

**El rival** también los entrena y usa sus habilidades cuando sus oleadas encuentran enemigos.

## 23. Diplomacia

Con tres jugadores o más, `F6` abre la **Diplomacia**; también está en la pausa. La partida se para mientras la miras. Hay una fila por jugador, con
su
color y cómo estáis, y dos botones que cambian según el caso:

| Estáis | Puedes |
|---|---|
| Enemigos | Pedir alianza o pedir la paz |
| En paz: no os atacáis ni compartís nada | Pedir alianza o declarar la guerra (20 segundos de espera) |
| Aliados: compartís vista y puertas, y ganáis o perdéis juntos | Romper (un minuto de tregua) |
| En tregua | Pedir la paz o la alianza para anularla |
| Te pide algo | Aceptar o rechazar |

- **Los rivales contestan al momento.** Los pacíficos y los comerciantes aceptan con facilidad; los bélicos, casi nunca. Ayuda tener un enemigo común
  o que ellos
  vayan perdiendo. Nadie acepta si se queda sin enemigos, y quien ha roto varias alianzas deja de ser de fiar. Tras un no, hay que esperar un minuto.
- **También proponen ellos.** Un aviso lo dice y la propuesta dura un minuto: `F6` lleva a ella. Los bélicos pueden romper contigo si te ven débil.
- **Mandar recursos:** elige abajo qué y cuánto, y pulsa **Enviar** en la fila de quien quieras, aliado o enemigo. Pagas además una comisión del 50 %:
  para que
  lleguen 100 gastas 150. La **Ley comercial** (Universidad, desde la Alta Edad Media) la baja al 25 %. Funciona también con las alianzas fijas.
- **Ganar:** la partida acaba cuando todos los que quedan son aliados.

Si en **Jugadores y bandos** las alianzas están fijas, que es lo normal, solo se pueden mandar recursos.

## 24. Multijugador en red local

De dos a ocho jugadores en mapas aleatorios y hasta doce en los escenarios que los traen, entre personas y máquina. Todos necesitan su copia del juego
y la misma versión del
motor. **Todavía no se ha probado entre dos ordenadores**: si algo falla, cuéntalo.

En el menú principal, pulsa **Multijugador** y escribe tu nombre.

![Multijugador en red local](img/menu-red.png)

- **Crear una partida:** elige mapa, sitios y reglas, y pulsa **Crear la sala**. Ahí sale la dirección que tienes que dar a los demás.
- **Entrar:** elige una partida de la lista o escribe su dirección, por ejemplo `192.168.1.20`.
- **En la sala**, cada uno elige color, civilización y bando y pulsa **Estoy listo**. Quien la creó pone los rivales automáticos y pulsa **Empezar**.
  Los sitios
  libres los lleva el ordenador.
- **En la partida**, `Intro` escribe un mensaje a todos y `P` abre el menú, que no detiene a los demás. **Parar la partida** sí, y puede hacerlo
  cualquiera.
- En red no se puede guardar, cargar ni reiniciar.
- **Si alguien se va**, el ordenador sigue con su civilización, y no puede volver a entrar. Si lo echa quien la creó, puede volver a entrar mientras
  haya sitio. Si se va quien la creó, cada uno puede seguir contra el ordenador.
- **Si alguien va lento**, se le espera y sale un aviso con su nombre. Se queda fuera si no carga el mapa en tres minutos, o si no avanza durante un
  minuto.

**Si no podéis entrar**, permite en el cortafuegos del equipo que creó la partida los puertos TCP 47810 y UDP 47811, solo en la red privada. No hay
contraseña ni cifrado: juega solo en una red de confianza y no abras esos puertos a Internet. Más detalles, en [LAN.md](LAN.md).

**En Android** se juega con los dedos: instalación y gestos, en [ANDROID.md](ANDROID.md).

**Por internet** hace falta un relay, un programa que pasa los mensajes entre los jugadores. Alguien del grupo lo pone en su cuenta de Cloudflare o en un equipo
suyo, con el puerto que quiera; [RELAY.md](RELAY.md) explica las dos formas. Después:

1. Cada uno escribe la dirección del relay, con `http://` o `https://` delante, en **Dirección o relay** y pulsa **Entrar**. Se queda guardada.
2. Quien crea la partida pulsa **Crear por internet** y da a los demás el código que sale, como `J7KP-4Q`.
3. Los demás lo escriben en **Dirección o código** y pulsan **Entrar**.

## 25. Héroes y maravillas

**Héroes.** Se hacen en la capital o en el centro de ciudad, y hay dos clases. Solo puedes tener uno de cada clase a la vez; si
muere, puedes hacer otro.
Cada época trae los suyos: se investiga su mejora y el que tienes pasa a ser el nuevo.

- **Guerreros** (Julio César, Napoleón…): dan 2 de moral a los tuyos que estén a menos de 7 celdas. Al elegirlo se ve hasta dónde llega. No se
  suma a la de la ciudad: vale la mayor.
- **Estrategas** (Alejandro Magno, Isabel I…): curan a los de alrededor y tienen el **grito de guerra** (`U`). Cuesta 75 de poder y hace que los
  enemigos a los que alcanza reciban un 25 % más de daño durante 90 segundos.

**Maravillas.** Las levantan los ciudadanos desde la Edad del Cobre y están en la última página de edificios (`Tab`). Tardan mucho: manda a varios.
Su poder dura mientras estén en pie.

| Maravilla | Qué hace |
|---|---|
| Coliseo | Más población para ti y menos para cada enemigo |
| Puertas de Ishtar | Murallas, puertas y torres con un 50 % más de vida |
| Faro de Alejandría | Se ve el agua de los alrededores, también los submarinos |
| Torre de Babilonia | Tus sacerdotes convierten a varios enemigos a la vez |
| Biblioteca de Alejandría | Ves todos los edificios enemigos |
| Templo de Zeus | Tus unidades se curan solas, despacio |
| Estación orbital (expansión) | Moral para todas tus naves |

**Ganar con maravillas.** Al preparar la partida, en «Maravillas», eliges con cuántas se gana, de 1 a 6; por defecto no dan la
victoria. Solo en ese caso se puede cambiar la **Cuenta atrás**: 2, 5, 10, 15, 20, 30, 45 o 60 minutos (10 por defecto). Quien tenga esas
maravillas en pie, entre él y sus aliados, empieza la cuenta, y todos la ven bajo las reservas, arriba a la izquierda. Si cae
alguna, o si cambian sus aliados, vuelve a empezar. Mientras corre, todos saben dónde están esas maravillas, y los rivales irán
a por ellas. En la línea de órdenes, `--maravillas-minutos N` (de 1 a 60) elige la cuenta.

**Verlas en el mapa.** Todas las maravillas, de cualquier jugador y aunque haya niebla, se marcan en el minimapa con una estrella
del color de su dueño, que parpadea mientras está en obras. Cuando otro jugador empieza o termina una, sale un aviso que dice
quién, cuál y en qué parte del mapa («al noreste», «en el centro»…), y un recuadro amarillo parpadea en ese punto del minimapa.

## 26. Campañas

En el menú, **Campañas**. Eliges arriba la campaña (la de aprendizaje, griegos, ingleses, alemanes y rusos; con la expansión, Roma, el Pacífico y Asia)
y, en la lista, la misión. Están todas abiertas: no hace falta superar una para jugar la siguiente.

1. **Ver la misión** enseña su historia y sus instrucciones. **Escuchar** pone la voz que las lee.
2. Elige la **dificultad**: fácil, media o difícil. Solo cambia lo que el guion de la misión tenga previsto; en muchas no se nota.
3. **Empezar.**

**Durante la misión:**

| Tecla o clic | Qué hace |
|---|---|
| `F1` | Los objetivos, las pistas, la historia y los mensajes. La partida se detiene mientras los lees. También con el botón **Objetivos**, junto al de **Ejército** |
| `Esc` | Salta la escena |
| `Intro` | Escribe un mensaje, que usan muy pocas misiones, o un [truco](#trucos) |
| Clic en algo de otro jugador | Lo elige. Así se habla con algunos personajes y se compra en algunos talleres |
| `F5` / `F9` | Guarda / carga, como en cualquier partida |

- **Ganar y perder** lo decide la misión. Perder el Capitolio, o destruir a todos los enemigos, no siempre la acaba: mira los objetivos.
- **Lo que no ves no existe para la misión.** Muchos pasos esperan a que encuentres un sitio o una unidad, y tus aliados no te enseñan lo que ven.
- **Vehículos**: los camiones, los coches y las torres de asedio con plazas llevan gente. Se sube con clic derecho, como en un barco. Quien va dentro no
  se ve.
- **Edificios y tecnologías**: solo tienes los que la misión te da. Pueden llegar más según avanzas.
- La diplomacia y los tributos los lleva la misión: ahí no se abre su pantalla.

**Al ganar**, la misión queda marcada como superada, con su dificultad, y puedes pasar a la siguiente. Se apunta en `campanas.txt`, en la carpeta de las
partidas guardadas.

**Sin menú**, `ee-play CAMPAÑA.ssa --assets data.ssa --mision N --dificultad facil|media|dificil` abre la misión N.

**Hasta dónde se ha probado.** Se han ganado enteras once: las ocho de aprendizaje, las dos primeras griegas y la primera inglesa. Las demás empiezan y
corren sin errores, pero no se han terminado. El rival no hace todo lo que le pide el guion, no hay lluvia ni nieve en las que cambia el tiempo, y faltan
algunos efectos. La lista, misión a misión, está en [CAMPANAS.md](CAMPANAS.md#escenarios).
