# Herramientas y opciones de línea de órdenes

Referencia para quien desarrolla o investiga los formatos. Para jugar no hace falta: empieza por el [README](../README.md) o el [manual](MANUAL.md).

Se compilan todas con `make`, en `build/`. El motor no lleva ninguna ruta dentro: en los ejemplos, `RUTA` es la carpeta `Data` de tu copia del juego. Las opciones
de cada una salen al ejecutarla sin argumentos.

## Órdenes de cada herramienta

Las herramientas de archivos reciben la ruta de un `data.ssa`; `ee-scn` y `ee-play` tambien aceptan un `.scn`
suelto.

```sh
# Contenedor: listar, extraer y verificar
build/ee-inspect RUTA/data.ssa list
build/ee-inspect RUTA/data.ssa extract models/air_a10_10.cem salida.cem
build/ee-inspect RUTA/data.ssa verify

# Texturas: convertir a PNG y verificar
build/ee-tex RUTA/data.ssa textures/air_a10_10t.sst salida.png
build/ee-tex RUTA/data.ssa --verify

# Modelos: información, verificación y nombres de textura
build/ee-model RUTA/data.ssa info models/air_a10_10.cem
build/ee-model RUTA/data.ssa --verify
build/ee-model RUTA/data.ssa --texcheck

# Visor: ventana SDL2 o imagen PNG sin ventana
build/ee-view RUTA/data.ssa models/air_a10_10.cem
build/ee-view RUTA/data.ssa models/air_a10_10.cem --png avion.png
build/ee-view RUTA/data.ssa --check

# Escenarios: cabecera, bloques, rejillas, tipos de terreno y objetos reconocidos
build/ee-scn RUTA/Campaigns/EELearningCampaign.ssa "scenarios/een1ve1s_elementos básicos.scn" info
build/ee-scn escenario.scn alturas
build/ee-scn escenario.scn celdas
build/ee-scn escenario.scn tipos
build/ee-scn escenario.scn tiposv
build/ee-scn escenario.scn tipos --assets RUTA/Data/data.ssa
build/ee-scn escenario.scn tiposv --assets RUTA/Data/data.ssa
build/ee-scn escenario.scn mapa terreno-texturas.png tipos --assets RUTA/Data/data.ssa
build/ee-scn escenario.scn objetos
build/ee-scn escenario.scn unidades --assets RUTA/Data/data.ssa
build/ee-scn RUTA/Campaigns/EELearningCampaign.ssa "scenarios/een1ve1s_elementos básicos.scn" disparadores
build/ee-scn RUTA/Campaigns/EELearningCampaign.ssa "scenarios/een1ve1s_combate y defensa.scn" disparadores
build/ee-scn RUTA/Campaigns/EELearningCampaign.ssa "scenarios/een1ve1s_obtención de comida y economía.scn" \
    objetos --assets RUTA/Data/data.ssa
build/ee-scn "RUTA/Empire Earth - The Art of Conquest/Data/Campaigns/AOCAsian.ssa" \
    "scenarios/een1ve1s_a6 - el porvenir.scn" objetos \
    --assets "RUTA/Empire Earth - The Art of Conquest/Data/data.ssa"
build/ee-scn escenario.scn jugadores
build/ee-scn escenario.scn partida 8   # quién es cada uno en una partida de ocho
build/ee-scn escenario.scn arboles
build/ee-scn escenario.scn mapa terreno.png tipos

# Mapas aleatorios propios: tamanos, biomas y formas (sin argumentos, la lista), vista cenital y .scn para ee-play
build/ee-mapa --semilla 7 --tamano 3 --bioma 1 --forma 0 --png mapa.png --scn mapa.scn
build/ee-play mapa.scn --assets RUTA/Data/data.ssa --escaramuza
# El bioma 6 (Espacio) necesita los datos de The Art of Conquest
build/ee-mapa --tamano 3 --bioma 6 --forma 2 --scn espacio.scn
build/ee-play espacio.scn --assets "RUTA/Empire Earth - The Art of Conquest/Data/data.ssa" \
    --also "RUTA/Empire Earth/Data/data.ssa" --escaramuza
# Comprobacion del generador (caminos, inicios, recursos, orillas y repeticion exacta)
build/ee-mapa --check --assets RUTA/Data/data.ssa
# Con el reparto de arboles y peces de las partidas guardadas antiguas
build/ee-mapa --antiguo --semilla 7 --tamano 3 --png antes.png
# Con el generador de las versiones 18 a 24 de red (tambien con --check)
build/ee-mapa --anterior --semilla 7 --tamano 3 --png anterior.png

# Prototipo: pasar data.ssa para activar fuentes, tasas y desbloqueos reales
build/ee-play RUTA/Campaigns/EELearningCampaign.ssa "scenarios/een1ve1s_elementos básicos.scn" \
    --assets RUTA/Data/data.ssa
build/ee-play escenario.scn --assets RUTA/Data/data.ssa --terreno-plano
build/ee-play escenario.scn --assets RUTA/Data/data.ssa --epoch 1 --rate-scale 1000
build/ee-play escenario.scn --assets "RUTA/Empire Earth - The Art of Conquest/Data/data.ssa" \
    --also "RUTA/Empire Earth/Data/data.ssa"
build/ee-play --check escenario.scn --assets RUTA/Data/data.ssa
build/ee-play --economy-check RUTA/Data/data.ssa

# Menu: escaramuza, opciones y salir. CARPETA es la que contiene el juego (o las de los dos juegos) o su Data
build/ee-play --menu CARPETA
# Una pantalla del menu sin ventana (inicio, partida, opciones, juego, pausa, victoria o derrota)
build/ee-play --menu CARPETA --pantalla partida --captura menu.png --tamano 1280x720
# Con civilizaciones: una por jugador, por su nombre en los datos; vacia, ninguna; "?", al azar
build/ee-play --menu CARPETA --civs "Babylon,?"
# Ocho jugadores que pueden cambiar de aliados (F6)
build/ee-play --menu CARPETA --jugadores 8 --alianzas-libres
# Regla extra, que no es del juego original: portaaviones con armas (en el menu, «Reglas extra»)
build/ee-play --menu CARPETA --armas-portaaviones
# Lo que hacen las civilizaciones en una partida, contra los datos
build/ee-civ RUTA/Data/data.ssa --partida
# Comprobacion sin ventana del menu, con una partida abierta en cada mapa
build/ee-play --check --menu CARPETA

# Escaramuza propia: unidades reales, produccion, recoleccion, combate, epocas e IA rival
build/ee-play escenario.scn --assets RUTA/Data/data.ssa --escaramuza
# Comprobacion sin ventana de la escaramuza (reglas, raton y HUD)
build/ee-play --check escenario.scn --assets RUTA/Data/data.ssa --escaramuza
# Fotograma de la escaramuza sin ventana (tambien en el build de 32 bits)
build/ee-play escenario.scn --assets RUTA/Data/data.ssa --escaramuza --captura escaramuza.png --pasos 300
# Captura acercada a un punto del mapa, con y sin modelos
build/ee-play escenario.scn --assets RUTA/Data/data.ssa --escaramuza --captura cerca.png --pasos 300 \
    --centro 16,14 --distancia 14
build/ee-play escenario.scn --assets RUTA/Data/data.ssa --escaramuza --sin-modelos --captura marcadores.png
# Captura de la interfaz: tamano de ventana, raton sobre una casilla y teclas pulsadas (el punto pasa un segundo)
build/ee-play escenario.scn --assets RUTA/Data/data.ssa --escaramuza --captura hud.png --tamano 1920x1080 \
    --raton 900,960 --teclas "A11..."
# Proporcion de las unidades (la mitad de la escala del Capitolio por defecto)
build/ee-play escenario.scn --assets RUTA/Data/data.ssa --escaramuza --escala-unidad 0.5
# Sin sonido, y lo que sonaria en una captura, a un .wav
build/ee-play escenario.scn --assets RUTA/Data/data.ssa --escaramuza --sin-sonido
build/ee-play escenario.scn --assets RUTA/Data/data.ssa --escaramuza --captura x.png --pasos 3000 --sonido-wav x.wav
# Musica de fondo: una carpeta con .mp3 (con --menu, tambien la carpeta Musica del juego)
build/ee-play escenario.scn --assets RUTA/Data/data.ssa --escaramuza --musica CARPETA
build/ee-sonidos --mp3 tema.mp3 salida.wav
# Tablas de sonido: lista, sonidos de un objeto y comprobacion
build/ee-sonidos RUTA/Data/data.ssa --objeto 32
build/ee-sonidos RUTA/Data/data.ssa --prueba
```

Religión (zonas, conversiones y calamidades; sin argumento pasa las pruebas de reglas, y no abre ventana):

```
build/ee-religion RUTA/Data/data.ssa
build/ee-religion RUTA/Data/data.ssa tablas
build/ee-religion RUTA/Data/data.ssa partida
build/ee-religion RUTA/Data/data.ssa robots
```

`ee-scn ... objetos --assets data.ssa` resuelve los IDs reconocidos en `dbobjects.dat`, muestra sus nombres, gráficos
y cantidades, y el modelo y la textura de cada tipo desde `dbgraphics.dat`, y comprueba cuántos caen dentro del
terreno colocándolos en el centro de su celda del rombo (el marco del juego, ver `FORMATOS.md`). Además imprime
en qué posición está el ID de cada elemento (+17, +21, +25, …) y cuántas cabeceras de grupo hay con su tamaño
máximo. Funciona igual con los escenarios del
juego base (subtipos 300 y 400) y con los de la expansión (subtipo 500). Si el escenario no trae un bloque de
terreno reconocible, el inventario se sigue listando y solo se omite la comprobación del marco, con un aviso por
stderr.

`ee-scn ... unidades --assets data.ssa` lista los jugadores del bloque mundo con su nombre y su cola, el inventario
de unidades y edificios de cada uno (nombre y clase estático/móvil) y el listado con celda, posición en el marco
del juego, posición en la rejilla y altura del terreno; al final dice cuántos registros tienen la `z` del terreno.

`ee-scn ... disparadores` escribe el guion entero: textos de la misión, disparadores con sus condiciones y efectos,
objetos y zonas; con `--assets data.ssa`, también el nombre de cada clase. `ee-scn ... inicio` da la época, los recursos y
las tecnologías con que empieza cada jugador.

`ee-guion censo CAMPAÑA.ssa…` lee los guiones de campañas enteras, en el orden de sus misiones, y cuenta qué condiciones y
efectos usan. Falla si algún escenario no se lee exacto. Tiene otras tres órdenes, con `data.ssa` delante:

- `ee-guion corre DATOS.ssa CAMPAÑA.ssa [--mision N] [--segundos N] [--traza] [--objeto N]` juega cada misión sin que nadie mande. A la mitad la guarda,
  la carga y sigue con las dos partidas, que han de acabar iguales. Escribe una huella que ha de ser la misma en 64 y 32 bits.
- `ee-guion juega DATOS.ssa CAMPAÑA.ssa ÓRDENES.txt [--mapa] [--traza] [--dificultad 0..2]` juega una misión con las órdenes de un fichero de
  `tools/misiones/` y dice si se gana. `--mapa` enseña, al parar, dónde está cada cosa.
- `ee-guion pruebas DATOS.ssa` comprueba las condiciones y los efectos, uno a uno.

**El terreno es un rombo girado 45°.** El bloque de terreno del `.scn` no guarda «celdas y vértices de la rejilla»
sino la semirrejilla del rombo: un registro de alturas y un valor de 16 bits (tipo y agua) por vértice del rombo. `ee-scn alturas` y `ee-scn celdas` imprimen las rejillas de `ancho × alto` derivadas de él (la
altura de un vértice o del centro de una celda es la media de los cuatro vértices del rombo que lo rodean) y
`ee-play` usa la interpolación bilineal del rombo como superficie. Los objetos del escenario se colocan con el marco
del juego (`X = x − y + alto + 0,5`, `Y = x + y + 0,5`), en el centro de su celda. Los detalles están en
`FORMATOS.md`.

`ee-scn ... tipos --assets data.ssa` resuelve los IDs de la rejilla contra `dbterrain.dat` e imprime la ruta y el
nombre de textura.

**Texturas del terreno y agua.** Con `--assets`, `ee-play` dibuja el suelo con las texturas del juego: el mosaico
entero de cada tipo, transiciones entre tipos vecinos, agua semitransparente y animada donde la altura es menor que 0,
relieve sombreado y una variación de tono suave. Solo se dibujan los bloques que ve la cámara y, de lejos, el suelo se
simplifica. `--terreno-plano` vuelve al color plano. `--terrain-textures` ya no hace falta para el terreno: solo activa
el filtro bilineal de las texturas de los modelos. En la expansión, `--also` permite tomar del archivo base las texturas
que falten. `ee-scn RUTA.scn mapa SALIDA.png tipos --assets data.ssa [--also base-data.ssa]` dibuja el mapa entero con
el mismo suelo; sin `--assets` conserva los colores de diagnóstico.

En `ee-play`, clic izquierdo selecciona, `Shift`+clic añade a la selección y clic derecho mueve o recolecta si se
pulsa sobre un nodo de recurso. `A` selecciona todas las unidades propias; las flechas desplazan la cámara, la rueda
acerca/aleja, `RePag`/`AvPag` cambia la época de prueba y `R` reinicia. El título muestra las reservas `F/W/S/G/I`.
La recolección requiere `--assets data.ssa`; se usan tipos, cantidades, tasas y épocas de las tablas del juego. La
granja solo se puede cosechar desde Cobre (III); para pescar se requiere una embarcación desbloqueada en su época.
La época se puede elegir manualmente para probar los bloqueos; todavía no hay investigación ni entrenamiento de
barcos. Con `--assets`, los cuatro aliados y cuatro rivales se dibujan con el modelo CEM del ciudadano y su textura
(la textura sale de `dbgraphics.dat`); sin assets se mantienen los marcadores. Las ocho unidades siguen siendo actores
de prueba, no entidades
cargadas del escenario, y empiezan en posiciones sintéticas (las unidades y edificios reales del escenario solo se
crean en `--escaramuza`). La cámara oblicua permite ver el volumen del terreno;
el clic derecho proyecta sobre sus alturas.

**Modelos reales del mapa.** Con `--assets`, `ee-play` lee `db/dbgraphics.dat`, que enlaza cada objeto de
`dbobjects.dat` con su modelo `.cem` y su textura, y dibuja con ellos los recursos, la vegetación y la decoración del
bloque mundo, los edificios y las unidades de la escaramuza (cada tipo con su modelo). Lo que no tiene modelo, queda
fuera de pantalla o supera el tope de triángulos del fotograma se sigue marcando con los discos y cuadrados de antes.
`--sin-modelos` desactiva los modelos y vuelve a los marcadores; `--centro X,Y` y `--distancia K` fijan la cámara
inicial (útil con `--captura`). `--also` sirve también para los modelos: los datos de la expansión no incluyen los
modelos del juego base. Los edificios, los recursos y la decoración se dibujan con la escala de cada objeto en
`dbobjects.dat`, con la que cada modelo llena su huella. Las unidades de la escaramuza se
animan con los fotogramas de su propio `.cem` (andar mientras se mueven, pose de pie en reposo) y giran hacia
donde caminan, hacia el objetivo cuando atacan a tiro y hacia la fuente cuando recolectan; los edificios y los
objetos del mapa, que no traen fotogramas, se dibujan estáticos. Las unidades van a la mitad de la escala del
Capitolio (`--escala-unidad K` lo cambia): un ciudadano mide 0,52 celdas de alto y el Capitolio, 1,6 de ancho.
`ee-scn ... objetos --assets` muestra el modelo y la textura de cada tipo de objeto.

La época se puede fijar con `--epoch N` o cambiar durante la prueba; esto **no** simula investigación ni sus costes.
Los depósitos se detectan en los escenarios y se colocan en el centro de su celda del rombo, con el marco del juego
medido (la escala provisional `--world-scale` ya no existe). El ritmo de recolección es el de los datos del juego;
`--rate-scale` lo cambia (1000 por defecto; 2000 es el doble de rápido). Sin `--assets`, el prototipo no permite recolectar ni muestra las fuentes.

**Menú (`--menu CARPETA`).** Busca solo los datos: `CARPETA` puede ser la que contiene el juego base y la expansión,
la de uno de ellos o su `Data`. Si solo se indica la expansión, `--also base-data.ssa` le da los modelos que no trae.
*Escaramuza* abre la configuración de la partida: mapa (los escenarios de `Campaigns` y los `.scn` sueltos de
`Scenarios`), época inicial, máximo de unidades en el mapa (de 100 a 9000), ritmo de recolección, reservas iniciales (las del motor o cuatro de las originales) y
rival activo o que solo se defiende. Ahí los mapas de campaña van sin su guion; con él se juegan en
*Campañas*. Si el motor lleva
el generador de mapas (`ee/mapgen.h`), se puede elegir además un mapa aleatorio con su tamaño, bioma, forma y semilla.
Se maneja con el ratón (la rueda desplaza la lista) o con flechas, `Tab`, `Intro` y `Esc`; en la lista también valen
`RePág`/`AvPág` e `Inicio`/`Fin`, y la flecha derecha pasa a las reglas. Durante la partida, `Esc` cancela lo que haya a
medias y, si no hay nada, abre la pausa, igual que `P` y `Q`; la simulación se detiene mientras el menú está abierto.
`R` reinicia. Reiniciar, abandonar y salir en mitad de una partida piden confirmación. Se puede guardar y cargar desde la pausa o con `F5` y `F9`
(`{` y `}` en `--teclas`), y se guarda sola; `--mapa TEXTO` deja elegido un escenario por su nombre, para las capturas; `--partidas CARPETA` dice dónde ([GUARDADO.md](GUARDADO.md)). Las opciones (sombras, bordes
suaves, pantalla y tamaño de la ventana) se recuerdan entre sesiones. En las capturas, `--teclas` admite `^`,
`_`, `<` y `>` como flechas, `!` como `Intro`, `~` como `Esc`, `|` como `Tab`, `%` como `F4` (la vista del ejército, en la partida), `&` como `F1` (los objetivos de una misión), `@` y `$` como un clic izquierdo y derecho en
`--raton`, y `#` pone `Ctrl` a la tecla que sigue. Sin
`--menu` todo sigue como antes: `Esc` cierra la ventana y `R` reinicia sin preguntar.

**Misiones.** `ee-play CAMPAÑA.ssa --assets data.ssa --mision N [--dificultad facil|media|dificil]` abre la misión N de esa campaña, con su guion. Para las
capturas, `--pantalla campanas` y `--pantalla mision` abren esas dos pantallas del menú. Cómo funciona por dentro, en [CAMPANAS.md](CAMPANAS.md).

**Cámara.** Empieza sobre la capital propia, o sobre las unidades propias si no hay capital, y no se aleja más de 28
celdas ni se acerca a menos de 4, sea cual sea el tamaño del mapa; tampoco sale de sus límites. `--centro` y
`--distancia` admiten cualquier valor: una vista general se consigue, por ejemplo, con `--distancia 130`.

**Escaramuza propia (`--escaramuza`).** Es una partida propia jugable sobre un mapa real. Las reglas viven en un módulo
de núcleo sin SDL ni render (`src/skirmish.c`, `include/ee/skirmish.h`) y `ee-play` aporta dibujo, entrada y HUD. Cada
equipo empieza con su capital y cuatro ciudadanos, salvo que el escenario traiga sus propias unidades y edificios
(ver más abajo); cada edificio entrena las suyas en su propia cola, se recolecta en
las fuentes reales del escenario, se combate, se avanza de época y la IA rival ataca por oleadas hasta que se destruye
una capital. Los IDs de unidad y edificio salen de `dbobjects.dat`, y hay tropas de tierra en las quince épocas. Con `--assets`, el módulo del árbol tecnológico (`src/techtree.c`,
`include/ee/techtree.h`) lee `db/dbtechtree.dat` y la escaramuza usa sus datos **reales**: coste de cada unidad y
edificio, tiempo de entrenamiento y de obra, coste de avanzar de época, disponibilidad por época y qué edificio
entrena o levanta cada cosa (por ejemplo, la jabalina sale de la galería de tiro y no del cuartel). Si el árbol no
se puede cargar, la partida se queda con los valores provisionales de la tabla de reglas. La vida, el ataque, la
cadencia, el alcance y los multiplicadores de unas clases contra otras son también los de los datos. La escala de la
velocidad, el límite de unidades por defecto, las reservas iniciales y la ración de la capital siguen siendo **provisionales**. El tiempo del árbol se convierte a segundos
dividiendo por 1000 (se asume que el valor bruto está en milisegundos; sin calibrar contra una partida original).
Los prerrequisitos de investigación (`requires_tech`) se aplican: hay investigación jugable (tecla `I`), que
desbloquea o sustituye unidades, mejora torres y murallas, da vida y curación y acelera la recolección. Cada
edificio declara además qué entrena: sin un cuartel no hay soldados. El límite de unidades del mapa se reparte entre los
jugadores (`--limite-unidades N`, 500 por defecto: 250 para cada uno) y la caballería y las máquinas cuentan dos. Las
casas no lo suben: dan **moral**. Cada una que cabe entera en el área de la capital suma un punto, hasta cuatro, y las
tropas de tierra que están dentro aguantan un 10 % más por punto. El área se ve al seleccionar la capital o al colocar una
casa, y los puntos, en el anillo de la unidad. Controles: clic izquierdo selecciona (`Shift` añade), clic derecho mueve, recolecta, repara o ataca según lo
que haya bajo el cursor, `1`-`9` y `0` encolan una unidad si hay un edificio que entrena seleccionado o, si ese número tiene un grupo, van a él, `Z` `X` `C` `V` `B` `G` `J` `T` `N` `M` y `S` `K` `F` `L` `O` `U` `,` `.` eligen un edificio para construir
(también pulsando su casilla). Si no cabe todo, la tarjeta tiene páginas: `Tab`, `RePag`/`AvPag` o su botón. La tarjeta depende de la selección: con ciudadanos salen los edificios, que solo levantan
ellos, y con un edificio, las unidades que entrena, con el retrato que trae el juego. Sin ninguno de los dos salen los edificios que
entrenan y cuántos hay: un clic selecciona uno y lleva allí la cámara, y otro seguido pasa al siguiente. `E` empieza a avanzar de época, `I` abre y cierra el panel de investigación, `A` selecciona todo
el ejército, flechas y rueda mueven la cámara, un clic o un arrastre en el minimapa la llevan a ese punto, `R`
reinicia la partida y `Esc` sale (o cancela la construcción). Con
un edificio elegido, su huella sobre el terreno sigue al ratón —verde si ahí se puede construir, roja si no, con el
motivo arriba—; no puede pisar otro edificio, una fuente sin agotar ni el borde del mapa. El clic
izquierdo coloca la obra y el clic derecho o `Esc` cancelan. Un clic derecho sobre una obra propia a medias manda a los
seleccionados a terminarla.

**Manejar el ejército.** Arrastrar con el botón izquierdo selecciona con un recuadro (si hay soldados dentro, los ciudadanos
no entran) y el doble clic, todas las del mismo tipo que se ven. `Ctrl`+cifra guarda un grupo; la cifra lo selecciona
y lleva allí la cámara. El clic derecho en el minimapa manda allí la selección. `W` y clic, o `Ctrl`+clic derecho,
avanza atacando; `Y` y clic, patrulla; `S` y clic en una unidad, la escolta; `F`, explora. `D` pasa al siguiente ciudadano parado y la barra espaciadora va a lo seleccionado o, sin nada, al último ataque.

**Cancelar y reparar.** `Supr` cancela la obra seleccionada o lo último de la cola del edificio seleccionado, y con el panel de investigación abierto, la
última investigación. También vale el clic derecho en la casilla o en la fila, y un clic en cualquier encargo del panel del edificio. Lo que está en cola se devuelve entero, y una
obra, la parte sin hacer. Un clic derecho con ciudadanos sobre un edificio propio dañado lo repara, pagando según avanza.

**Avanzar de época.** Pide un centro de ciudad o un capitolio, dos edificios nuevos desde el avance anterior (no cuentan casas,
graneros, granjas, murallas ni torres), el coste y un tiempo, los de los datos. El primer avance de la partida cuesta la mitad y el
segundo, el 80 %. Si no se puede, la casilla dice por qué. Se cancela con el clic derecho en ella, o con `Supr` y el edificio
seleccionado si no hay nada en la cola, y se devuelve todo.

**Granjas (desde Cobre).** `.` levanta un granero y `,` una granja, que se ajusta sola a uno de los ocho huecos de alrededor de un
granero cercano. Quien la levanta se queda a trabajarla; caben uno por granja, no se agota y no corta el paso. Otro ciudadano la coge con
un clic derecho. El granero se puebla con `H`, como el asentamiento.

**Paso.** El agua, el espacio y los edificios terminados cortan el paso a las unidades de tierra; las aeronaves pasan por encima.
Con las dos capitales en islas separadas, el rival no ataca por tierra.

`--exploracion por-explorar|explorado|visible` pone la niebla de guerra; sin la opción se ve todo.

**Mejoras de unidades.** Con una unidad seleccionada, un clic en la casilla de una estadística la mejora para toda su familia, y un
clic derecho cancela. `--mejoras equilibradas|clasicas` elige las reglas; por defecto, equilibradas (`MANUAL.md`, punto 19).

Los modelos dan sombra y llevan los bordes suavizados; en equipos lentos, `--sin-suavizado` y `--sin-sombras` lo quitan.
La ventana dibuja la escena con la tarjeta gráfica si el equipo tiene una (OpenGL 2.1 u OpenGL ES 2.0; `src/gpu.c`), y si no, con el
procesador. `--gpu` y `--software` lo eligen, igual que **Dibujo** en Opciones. Las capturas y las pruebas van siempre por software,
salvo con `--gpu`, para que salgan iguales en cualquier equipo.
El dibujo se reparte entre los procesadores que haya, hasta 12, con la misma imagen; `EE_HILOS=N` fija otro número.
`tools/banco.sh` mide cuánto tarda cada parte ([`RENDIMIENTO.md`](RENDIMIENTO.md)).

**Murallas y puertas (desde la época de Cobre).** Con `N`, aprieta donde empieza la muralla, arrastra y suelta: los tramos
en verde se colocan, los rojos están ocupados o no se pueden pagar, y arriba se ve la piedra que cuesta. Las esquinas,
diagonales y extremos se resuelven solos y se puede seguir trazando hasta el clic derecho o `Esc`. Con `M`, un clic en una
muralla propia cambia cinco tramos rectos seguidos por una puerta. Las unidades rodean las murallas; una puerta solo
deja pasar a los de su equipo y se abre sola; con ella seleccionada, `M` la bloquea o la desbloquea. Las murallas enemigas paran los
tiros rectos, no los de catapultas y artillería. Los niveles siguientes se investigan en la capital.

**Unidades y edificios reales del escenario.** En `--escaramuza`, `ee-play` lee los registros de jugador del bloque
mundo y crea las unidades y los edificios reales de cada jugador en su sitio, con su modelo y su orientación: el
jugador 1 es el de la pantalla y los demás, hasta siete, son rivales o aliados con su nombre, su color y las alianzas del
mapa (`ee-scn … partida` enseña el reparto). Los objetos estáticos que no son edificios (banderas, estatuas) se tratan como edificios,
porque no hay ningún campo medido que los distinga. Un equipo que el escenario deja sin capital no pierde por eso:
solo pierde cuando se queda sin unidades o cuando pierde la capital que llegó a tener. Un equipo que el escenario
deja sin objetos empieza con la capital y los ciudadanos provisionales de siempre. `ee-scn ... unidades` lista lo
que se va a crear.

**Aeronaves (desde la época Atómica I).** `G` levanta un aeropuerto y `J`, un cañón antiaéreo. El aeropuerto necesita
terreno llano y libre para el hangar y la pista, y se orienta solo hacia donde cabe. Con un aeropuerto
seleccionado, la tarjeta de unidades ofrece aeronaves (`1`-`9` y `0`). Los aviones no se paran en el aire: atacan a
pasadas y, cuando se les acaba el combustible, vuelven solos a repostar y repararse y siguen con el ataque que tenían;
un clic derecho en un aeropuerto propio los hace volver antes. Los cazas solo atacan a lo que vuela, los bombarderos solo
a tierra y los cazabombarderos a todo. Caben quince aviones por aeropuerto y, si cae, se pierden los que estén dentro. Los
guardados no se ven: en el panel de su base se sacan por clases (clic) y se les pone punto de reunión (clic derecho y clic en el mapa). Los
helicópteros y globos se quedan quietos en el aire y no repostan. Qué reglas del juego cumple el motor y cuáles no, en
`REGLAS-DEL-JUEGO.md`.

**Puerto, barcos y comercio.** El puerto se levanta en el agua, pegado a la orilla, con un ciudadano. De él salen pesqueros,
transportes, barcos de guerra y mercantes, y en él se investigan sus mejoras. Con tropas elegidas, clic derecho en un transporte
propio las sube; con el transporte elegido, clic derecho en tierra las desembarca allí (`Ctrl` o `W`, atacando) y `B`, en la orilla
que tenga al lado. Con un mercante, clic derecho en otro puerto propio, a 20 celdas de agua o más, abre la ruta, y `Z`, `X`, `C`, `V` y
`N` eligen si trae comida, madera, piedra, oro o hierro. El panel dice cuánto trae por viaje y por minuto. El rival también usa el
mar. Desde la Atómica I, el astillero (`'`) da submarinos y, desde la Atómica II, portaaviones: con uno elegido, las cifras encargan
sus aviones y `B` pasa la selección a ellos; un clic derecho en el barco los hace volver. Las cuentas del comercio, que es una regla propia, están en `REGLAS-DEL-JUEGO.md`.

**Tropas y edificios de tierra.** El cuartel tiene unidades en todas las épocas; la galería de tiro, de Piedra a Renacimiento, y el
establo, de Cobre a Industrial. `S` levanta el taller de asedio (desde Bronce), `K` la fábrica de tanques (Atómica I), `F` la
fábrica cibernética y `L` el laboratorio cibernético (Digital). La torre (`C`) y el antiaéreo (`J`) suben de nivel con las mejoras
de la capital. El hospital (`O`) cura a la gente cercana y, con la universidad (`U`), investiga mejoras de vida. Una unidad
sustituida por su mejora sale de la tarjeta y las que hay se convierten. El rival construye y entrena lo de su época y no
avanza a una en la que se quede sin tropas.

**Recolección.** Los ciudadanos cargan hasta 15 unidades y las llevan al depósito más cercano: capital, centro de ciudad o
asentamiento. `T` levanta un asentamiento; conviene uno junto a cada mina lejana. En cada fuente caben seis; los demás van
a otra del mismo recurso que haya cerca, igual que cuando una se agota.

**Aspecto por época.** Al avanzar de época, los edificios del equipo cambian al modelo que les toca en los datos del juego.

**Investigación (tecla `I`).** El panel lista las tecnologías que el motor sabe aplicar, con su dibujo, su coste, su tiempo, lo que
hacen y qué les falta, en seis pestañas (`Tab`); `1`-`9` o un clic encolan una, `RePag`/`AvPag` o la rueda cambian de página y `Esc`
o el clic derecho lo cierran. Cada tecnología se investiga en un edificio que la ofrezca, en la
época en la que está disponible y con su prerrequisito ya investigado; al terminar, las unidades que la pedían
pasan a poder encolarse. Las mejoras cuyo efecto no se ha identificado (visión y otras) no se ofrecen. Al empezar en una
época avanzada, las mejoras de unidades y torres anteriores ya están dadas. La IA rival también investiga cuando tiene edificio, época y
recursos.

**Interfaz.** Paneles oscuros semitransparentes sobre el mapa, con tipografía e iconos propios dibujados en el código:
arriba, las reservas y la población a la izquierda y la época y el reloj a la derecha, con el botón de investigación;
abajo, la selección (nombre, vida, lo que está haciendo y la cola con su avance, o un resumen por tipo si hay varias
entidades), la tarjeta de órdenes y el minimapa. Cada casilla lleva su tecla y su icono, un candado si está bloqueada
(época, tecnología o edificio), una raya roja si no se puede pagar y cuántas hay en cola; al pasar el ratón sale una
ficha con el coste, el tiempo y el motivo si no se puede. Los avisos salen en una pastilla bajo la barra de arriba. Los
clics sobre los paneles no llegan al mundo, pero entre ellos sí se puede pulsar el mapa. Las medidas crecen con la
ventana y no se pisan desde 640x480, el mínimo. En el mundo solo llevan anillo lo seleccionado y lo que está bajo el
ratón, y barra de vida además lo herido y lo que está en obras. `--captura PNG [--pasos N]`
escribe un fotograma sin ventana (también en el build de 32 bits, que no tiene SDL2), `--seleccion N` deja
seleccionada la entidad N del equipo 0 y centra la cámara en ella, `--con ID,ID` añade objetos propios junto a la capital,
`--epoch N` (1 a 15) fija la época en la que empieza la partida (`--epoch mapa`, cada jugador del escenario en la suya), `--tamano`, `--raton`, `--arrastra` y `--teclas` preparan la
interfaz de la captura, y `--check --escaramuza` comprueba reglas,
selección, órdenes, paso, giro, construcción, investigación, dibujo y la interfaz (que los paneles no se pisen en cinco
tamaños de ventana, la ficha de ayuda y el minimapa). El modo antiguo de ocho unidades sintéticas sigue intacto sin
`--escaramuza`.

Controles del visor: arrastrar para girar, rueda o `+`/`-` para el zoom, flechas para girar, `L` nivel de
detalle, `T` texturas, `A` recorte por alfa, `B` mezcla, `F` filtro, `N` nodo, `R` reiniciar, `S` guardar PNG,
`Esc` salir.

El descarte de caras va en `auto`: se descartan las caras traseras de cada nodo salvo que la sonda del
rasterizador mida que se pierde cobertura (mallas de una sola cara: banderas, hojas, vallas). `--cull
no|atras|delante` lo fija a mano y `--cull-umbral F` cambia el límite (0,02 por defecto). En `--check`, el
barrido compara cada modelo con el render de dos caras y cuenta los huecos.

Un nodo puede tener **varios materiales**, y cada uno aporta a cada nivel un tramo principal y un tramo extra
(color de jugador cuando el material lo declara). El visor y `ee-play` dibujan cada material con su textura y con
el fotograma que le corresponde (`AT` → 0, `BT` → 1); `ee-model info` y `ee-view --info` los listan. Los nodos
cuyos bloques de material no validan se siguen dibujando con la disposición antigua.

Un nodo animado trae, detrás del bloque de vértices de la malla, **un bloque de vértices por fotograma** (mismas UV,
mismos índices): `models/men_citizenone_01.cem` tiene 59 y el 95,2 % del fichero es animación; los edificios tienen
uno solo. `ee-model info` imprime cuántos fotogramas tiene cada nodo. Los rangos de cada acción
vienen en `dbgraphics.dat`; ver `ANIMACIONES.md`.

Los modelos de Art of Conquest citan a veces texturas del juego base; para que las encuentren hay que pasar el
archivo del base con `--also`:

```sh
build/ee-view "RUTA/Empire Earth - The Art of Conquest/Data/data.ssa" models/crate.cem \
    --also "RUTA/Empire Earth/Data/data.ssa" --png caja.png
```

## Verificación

`make verifica` (o `tools/verifica.sh`) compila desde cero en 64 y 32 bits en un directorio temporal, exige 0 avisos y
lanza las herramientas sobre los datos de los dos juegos y todos sus escenarios de campaña. Cada comprobación tiene que
terminar bien y dar la misma salida en los dos anchos. Los datos se buscan en `input_share/`; `EE_BASE` y `EE_AOC`
indican otros directorios `Data`, `TAREAS=N` limita las comprobaciones simultáneas y `CONSERVA=1` guarda los registros.
Incluye las reglas del guion, las 63 misiones durante diez minutos y las que se juegan enteras (`tools/misiones/`).
Los fallos ya conocidos, con su causa, están en `tools/verifica-conocidos.txt`: si aparece uno nuevo o uno conocido
cambia, termina con error.

## Backend acelerado opcional (OpenGL ES 2.0)

`make GLES=1` compila además `src/render_gles.c`, un backend que dibuja las mismas mallas en un contexto
OpenGL ES 2.0 fuera de pantalla (EGL con superficie pbuffer), sin ventana ni SDL2. Las compilaciones por defecto
no cambian.

```sh
make GLES=1 BUILD=build-gles     # hacen falta libegl-dev y libgles2-dev
build-gles/ee-gles RUTA/data.ssa models/men_prophet_10.cem --png salida.png
```

Las mallas y texturas registradas con `ee_gles_retain_*()` se suben una vez y se quedan en la GPU; la luz se calcula en
el sombreador. `ee-gles` activa por defecto MSAA 4x, mipmaps que conservan el recorte de hojas y vallas, filtro
anisotrópico y las caras frontales primero (evita el parpadeo de las velas y escudos con dos caras en el mismo plano);
`--fiel` los quita y `--basico` prescinde de todas las extensiones.

```sh
build-gles/ee-gles --autoprueba                          # sin datos del juego
build-gles/ee-gles RUTA/data.ssa --check                 # todos los modelos contra el rasterizador por software
build-gles/ee-gles RUTA/data.ssa models/X.cem --compara --png gl.png --png-software propio.png
build-gles/ee-gles RUTA/data.ssa models/X.cem --repite 200   # ms y KiB por fotograma, con y sin recursos residentes
```

La comparación no es píxel a píxel: tolera un píxel de desplazamiento en los bordes. Con
`llvmpipe`, el renderizador por software de Mesa, los tiempos no valen para una GPU real. En 32 bits hacen falta EGL y GLES 2.0 de 32 bits.
