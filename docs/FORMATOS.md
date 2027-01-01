# Formatos de Empire Earth verificados

Todo lo de este documento se ha comprobado con bytes reales de los archivos del juego (juego base y *The Art of
Conquest*). Lo que no está comprobado se marca como pendiente. Las estructuras están documentadas también en las
cabeceras de `include/ee/`.

## `.ssa` — contenedor

Un `.ssa` guarda todo el contenido del juego: modelos, texturas, sonidos, bases de datos, civilizaciones y scripts.

```
cabecera   16 bytes
  0x00  "rass"
  0x04  u32  versión mayor
  0x08  u32  versión menor
  0x0c  u32  desplazamiento del inicio de los datos
índice     entradas hasta el byte 16 + desplazamiento
  u32  longitud de la ruta
  ...  ruta (con '/' como separador)
  u32  inicio
  u32  fin
  u32  tamaño
metadatos  u32 número de atributos y, por atributo, clave y valor con longitud
datos      bloques contiguos, uno por entrada, en el orden del índice
```

Cada bloque puede ir comprimido con PKWARE DCL; se reconoce por el magic `PK01` en sus cuatro primeros bytes.
El juego base tiene 3.739 entradas: 2.095 `.sst`, 758 `.wav`, 730 `.cem`, 58 `.tai`, 39 `.dat`, 31 `.tga`,
21 `.civ`, 3 `.mp3`, 2 `.scc` y 2 `.log`.

## Compresión DCL (`PK01`)

PKWARE Data Compression Library, modo `implode` (el que usa el juego). El descompresor de `src/dcl.c` es propio y
está verificado contra los 4.414 bloques `PK01` del juego base: el resultado de cada bloque coincide en tamaño con
lo que declara el índice.

## `.sst` — textura

Cadena de fotogramas; cada uno con su cabecera y sus píxeles crudos, sin compresión.

```
primera cabecera (33 bytes)
  0   u8   0
  1   u8   indicadores (1 en casi todos; 3 y 7 en los que llevan mipmaps)
  2   u8   variante (1..4)
  3   u8   0
  4   u16  0
  6   u16  ancho
  8   u16  0
  10  u16  alto
  12  u32  0
  16  u16  0x0200
  18  u32  0
  22  u32  0
  26  u8   0
  27  u16  ancho (repetido)
  29  u16  alto (repetido)
  31  u8   bits por píxel (24 o 32)
  32  u8   bits de alfa (8 si son 32, 0 si son 24)
cabeceras siguientes (19 bytes)
  0   u32  2 en los archivos revisados
  4   u32  0
  8   u32  0
  12  u8   0
  13  u16  ancho
  15  u16  alto
  17  u8   bits por píxel
  18  u8   bits de alfa
píxeles   ancho * alto * (bits / 8) bytes, sin comprimir
```

Los canales llegan en orden BGR/BGRA (como en Windows) y el decodificador los convierte a RGBA8888. Las filas
están de arriba abajo: la fila 0 del archivo es la fila superior de la imagen.

## `.tga` — textura

Se soportan los tipos 2 (color real), 3 (escala de grises), 10 y 11 (los mismos con RLE), de 24 y 32 bits, con el
origen de filas del descriptor. En Art of Conquest la mayoría de las texturas son `.tga`.

## `.cem` — modelo (SSMF)

Un fichero `.cem` contiene uno o varios bloques `SSMF` concatenados. Cada bloque es un nodo con su malla. **Los datos
no están alineados a 4 bytes**: todas las lecturas se hacen por bytes. La gramática de la versión 2 es exacta: cuadra
en sus 1.198 nodos (1.006 del juego base y 192 de Art of Conquest) sin buscar ni saltar nada; 3 de ellos traen bytes
de más al final, que se ignoran. `str` es un u32 con la longitud (incluido el 0 final) y los caracteres.

```
cabecera
  0x00  "SSMF"
  0x04  u32  versión (2; la 3 = 0x00030001, más abajo)
  0x08  u32  A: triángulos del mayor nivel
  0x0c  u32  V: vértices del nodo
  0x10  u32  P: puntos de anclaje
  0x14  u32  M: materiales
  0x18  u32  X: fotogramas de animación
  0x1c  u32  número de nodos hijos
  0x20  u32  L: niveles de detalle (10 en casi todo el juego base, 1 en muchos de Art of Conquest)
  0x24  str  nombre del nodo

3 f32: centro de la caja envolvente

L niveles
  u32 n y n*3 índices u32, relativos al primer vértice de su material

M materiales
  str        nombre (puede estar vacío); "player color" es la parte que se tiñe
  u32        índice de material = número de imagen dentro del .sst
  L pares    u32 primer triángulo, u32 cuántos
  u32, u32   primer vértice y cuántos
  str        textura (puede estar vacía)

P nombres de puntos de anclaje (attack, impact_*, light_*, weapon_mount_*, …), str

X fotogramas
  f32        radio de la esfera envolvente
  V x 32     vértices: x y z  nx ny nz  u v
  P x 12     posición de cada punto de anclaje
  64         matriz 4x4 por filas: coloca el nodo respecto a su padre
  24         caja mínima/máxima
```

Detalles comprobados:

- Las normales pueden venir **sin normalizar** (por ejemplo en `models/crate.cem`, magnitud 0,0109); el lector las
  normaliza al cargar.
- **Materiales.** Los tramos de triángulos de los materiales cubren cada nivel entero y no se pisan; un material puede
  quedarse sin triángulos en los niveles bajos. La parte «player color» es un material más, con el mismo índice que el
  material del que se separó. Cómo mezcla el juego original el color con la textura está sin comprobar: el motor
  multiplica.
- **Fotograma de la textura.** El índice de material es el número de imagen dentro del `.sst`. Coincide con las letras
  A/B del nombre en 96 de los 98 materiales que las llevan; los otros dos son de `bld_capital_10.cem`, donde el índice
  da el resultado bueno (la cúpula y los muros) y la letra no. También arregla los que no llevan letra: Coliseo, Torre
  Eiffel, faro, casas, aeródromos. En `bld_thetempleofzeus_04.cem` los índices llegan a 2 y hay dos imágenes: el que
  se pasa usa la 0. Que el original haga lo mismo se deduce solo de que así el templo sale bien.
- El radio envuelve la malla del fotograma 0; en las piezas que giran es algo mayor que el medido (hasta un 14 %).
- `bld_market_10.cem` trae UV que no son números (NaN) en cuatro vértices: el lector las pone a 0.
- **Convención de la v**: `v = 1` es la fila superior de la textura y `v = 0` la inferior (como en OpenGL), con la
  imagen guardada de arriba abajo. Invertirla hace que los modelos con recorte se vean negros.
- **Jerarquía de nodos.** Los bloques van en preorden: detrás de cada nodo, sus hijos (`0x1c`) con toda su
  descendencia. El árbol cuadra exacto en los 855 ficheros de la versión 2. La matriz lleva cada nodo al espacio de su
  padre, y puede cambiar en cada fotograma; es la identidad en todos los nodos raíz y la última fila es siempre
  `0 0 0 1`. Casi todas son giro y traslación; `gun_tempest_13.cem` y `amb_daisies.cem` traen además escala. El lector
  la aplica al cargar: así quedan en su sitio aspas, hélices, ruedas, torretas y las hojas de las puertas. Los nombres
  (`orbital_cw_60_1`, `wheel`, `turret_1`, `gate`) indican el tipo de pieza; ver «Piezas que giran solas».
- **Orientación del modelo**: el frente es **+Y** y el eje vertical es **+Z**. Medido con cuatro vistas de
  `men_citizenone_01.cem` (desde −Y se ve la espalda y desde +Y la cara) y con los puntos de anclaje de la cola
  (`attack` queda en +Y). `ee-play` construye la matriz de giro que lleva +Y a la dirección de avance de la
  unidad.

### Fotogramas de animación

La cabecera dice cuántos fotogramas hay (`X`) y cada uno ocupa `4 + V*32 + P*12 + 88` bytes. Los índices y los
materiales no cambian, pero **las UV sí pueden cambiar** de un fotograma a otro (`men_clubman_01.cem`).

- En el ciudadano, los 59 bloques de vértices son el 95,2 % del fichero: la malla quieta es una fracción mínima.
- Los edificios (`bld_capital_02.cem`) tienen un solo bloque: no están animados.
- `ee-model info` imprime el número de fotogramas de cada nodo; `ee_cem_frame_count()` y `ee_cem_frame_verts()` los
  exponen, y el fotograma 0 es la malla.
- **Rangos de animación**: no vienen en el `.cem` sino en `dbgraphics.dat`, en las filas que empiezan en el +120 de la
  cola de cada registro. El detalle, con los efectos y proyectiles, está en [ANIMACIONES.md](ANIMACIONES.md).

### Versión 3

Once modelos del juego base usan la versión 3 (`0x00030001`): `air_balloon_09`, `amb_foundation1`, `amb_foundation2`,
`amb_foundation3`, `amb_streetlamp_12`, `amb_walrus_00`, `bld_towncenter_10`, `fx_debrisflat`, `gun_80mmaa_10`,
`men_priest_11` y `nav_dardocruiser_11`. En Art of Conquest no hay ninguno. La gramática cuadra al byte en sus 14 nodos:

```
cabecera
  0x00  "SSMF", versión
  0x08  u32  X: fotogramas
  0x0c  u32  M: materiales
  0x10  u32  A: posiciones
  0x14  u32  T: triángulos
  0x18  u32  G: grupos con nombre
  0x1c  u32  B: esquinas distintas
  0x20  u32  P: puntos de anclaje
  0x24  u32  número de nodos hijos
  0x28  str  nombre del nodo
3 f32: centro
1 byte (0 en todos) y A u32, sin identificar: parecen del nivel de detalle
T x 3 esquinas de 40 bytes: u32 esquina distinta, u, v, cinco 1.0 y dos f32 (0 y 0; 0,05; 0,08)
G grupos: str nombre, u32 n y n u32, los triángulos. "player color" es la parte que se tiñe; el sacerdote trae además "staff"
M materiales: u32 n y n u32, los triángulos; 1 byte: 1 si tiene textura y entonces str textura y u32 2
B pares: u32 posición y f32 (0 o 6,25)
P str: nombres de los puntos de anclaje
X fotogramas
  f32        radio
  A x 12     posiciones
  B x 2      normal de cada esquina, en dos bytes que no se sabe leer
  P x 12     posición de cada punto de anclaje
  64 + 24    matriz y caja, como en la versión 2
```

- Solo hay un nivel de detalle. Las normales se calculan de la malla, juntando los triángulos que comparten esquina.
- **Fotograma de la textura:** el orden del material. En `bld_towncenter_10`, el único con dos, la letra de los nombres va al revés, como en
  `bld_capital_10`.

### Piezas que giran solas

146 nodos de los dos juegos se llaman `orbital_cw_N_i` u `orbital_ccw_N_i`: hélices, rotores, radares, la rueda del molino, los nueve peces de cada
banco (`amb_fishies`), ratas y moscas. Giran sobre el eje Z de su matriz, que en todos es el eje de la pieza. `N` va de 1 a 700. Que
sean grados por segundo es una suposición: en vueltas por minuto, los peces darían dos vueltas cada tres segundos. A lo que vuela se le
multiplica por 3, porque a 200 un rotor parece parado. Los peces
(radio de 0,17 unidades y 40 grados por segundo) se dibujan mayores, más deprisa y con saltos: es un añadido del motor, no un dato.

### Ciudadano representativo de `ee-play`

En el archivo base, `models/men_citizenone_01.cem` se decodifica como un bloque SSMF v2 con malla, 225 vértices y
10 niveles de detalle; el nivel 0 tiene 214 triángulos, 171 principales y 43 del conjunto de color de jugador. La
textura `textures/men_citizen_01t.sst` se carga explícitamente porque el nombre de material del CEM no resuelve por
la convención automática. `ee-play --assets data.ssa` usa este CEM como representación visual de los actores sintéticos
aliados y rivales, tiñe sus triángulos de color de jugador y conserva los marcadores si no carga assets. En la
escaramuza, los actores se animan con los fotogramas del propio CEM (andar 0..7, pose de pie 20); no convierte estas
representaciones en entidades del escenario.

## Cómo se resuelve la textura de un nodo

1. Se prueban, en orden, todos los nombres del nodo contra `textures/NOMBRE.sst` y `textures/NOMBRE.tga`, sin
   distinguir mayúsculas.
2. Si ninguno es una textura, se prueba el nombre del fichero del modelo más `t`: `models/X.cem` → `textures/Xt.sst`
   (es la convención del juego).
3. Los modelos de Art of Conquest citan a veces texturas del juego base, así que el motor busca en los dos
   archivos, en orden.

Algunos nombres del nodo no son texturas sino materiales de 3D Studio («MULTI», «Material #1», «main texture»,
«anti-sub copy»). Mirando cada archivo por separado, en el juego base resuelven su textura 426 nodos por nombre y 361
por la convención del nombre del modelo (217 se quedan sin textura); en Art of Conquest, 31 y 72 (78 sin textura).
Añadiendo el juego base como archivo de respaldo, el barrido de `ee-view --check` encuentra textura para 78 de los
136 modelos de Art of Conquest.

## `.scn` — escenario (en curso)

Los escenarios van dentro de los `.ssa` de campaña (`Campaigns/*.ssa`, rutas `scenarios/*.scn`), comprimidos con
DCL. Lo comprobado hasta ahora, sobre `scenarios/een1ve1s_elementos básicos.scn` (77.298 bytes) y
`scenarios/een1ve4s_crecimiento.scn` (89.532 bytes):

```
0x00  u32  tamaño del resto del archivo (tamaño total - 4)
0x04  u32  longitud + cadena terminada en 0: nombre del escenario ("Tutorial1.scn")
      u32  longitud + cadena: descripción ("No game description provided.")
      u32  0
      u32  231
      u32  longitud + bloque de nombres separados por espacios:
           civilizaciones y jugadores ("Fenicios Cananeos Exploradores fenicios Ordenador …")
      u32  longitud + cadena: fecha ("Thu Nov 01 15:22:31 2001\n")
      …    registros de 32 bytes (jugadores) y bloques de texto (mensajes y objetivos, en latin-1)
```

El resto del archivo son **bloques `PK01` incrustados** (la misma compresión DCL que los `.ssa`), que el
descompresor del motor ya extrae. En ese escenario hay siete:

| Posición | Tamaño descomprimido | Contenido observado |
|---|---|---|
| 0x0bbf | 158.226 | Terreno (ver abajo) |
| 0x22b5 | 34.510 | Disparadores: nombres como «Center on start» y «Opening instructions» |
| 0x439c | 61 | Flotantes 71,0 y 62,0 (¿tamaño o cámara?) |
| 0x43e1 | 56 | Flotantes 1,0 repetidos (¿escala o color?) |
| 0x441e | 867.220 | Mundo y jugadores (ver abajo) |
| 0x12d24 | 161 | Pares (identificador, 1) |
| 0x12d89 | 140 | Flotantes y enteros pequeños |

Comparado con `scenarios/een1ve4s_crecimiento.scn` (89.532 bytes, seis bloques: 582.941, 51.348, 56, 899.024, 165 y
140), el primer bloque y el mayor cambian de tamaño y el resto se mantiene casi igual.

### Bloque 1 — el terreno

```
0x00  u32  ancho  (60 en «elementos básicos», 75 en «crecimiento»)
0x04  u32  alto   (25 y 75)
0x08  u32  17     versión
0x0c  …    array de registros de 44 bytes (11 campos de 4 bytes)
```

El array se lee por bytes (los datos no están alineados) y de cada registro solo se usa el **campo 0**, que es
un flotante: la altura.

**El mapa es un rombo girado 45° respecto a la rejilla `ancho × alto` del `.scn`.** Las dos capas del bloque no
son «celdas y vértices de la rejilla», sino las dos mitades de la semirrejilla del rombo: la rejilla duplicada
`(i, j)` con `0 ≤ i ≤ 2·ancho` y `0 ≤ j ≤ 2·alto`, donde `(2x, 2y)` es un vértice de la rejilla, `(2x+1, 2y+1)`
el centro de una celda y `(2x+1, 2y)` / `(2x, 2y+1)` los puntos medios de sus aristas.

| Capa | Tamaño | Qué guarda |
|---|---|---|
| 1 (alturas) | `(ancho+1)(alto+1) + ancho·alto − 1` registros de 44 bytes | un valor por **vértice del rombo**: los puntos con `i + j` impar (los puntos medios de arista de la rejilla) |
| 2 (tipos) | los mismos, de 16 bits | un valor por **vértice del rombo**, en el mismo orden que las alturas (ver «La segunda capa») |

Recuentos medidos: 3.085 en «elementos básicos» (60×25), 10.950 en «héroes y técnicas de combate» (60×90), 12.960
en los mapas de 80×80 y 20.200 en los de 100×100. La cabecera de la
segunda capa es el registro siguiente a la capa 1 (repite el ancho y el alto) y el array de tipos empieza en el
byte `12 + capa1 · 44 + 8`; el lector solo acepta la segunda capa si esa cabecera está justo en ese registro.
El lector exige que el bloque traiga la capa 1 completa: si faltan registros, el terreno no se reconoce en lugar
de leer fuera del bloque.

Ambas capas van en **orden de filas del rombo**: `Y` ascendente y, dentro de cada fila, `X` ascendente, que en
la semirrejilla es `D = i + j` ascendente y, dentro de cada diagonal, `i` ascendente. El índice del primer punto
de la diagonal `D` (con `a = min(ancho, alto)`, `b = max(ancho, alto)`, `suma = ancho + alto` y `p` = paridad de
la capa: 1 en las dos; 0 daría las celdas) es:

```
cabeza  (D < 2a):      n(n + p)                                  con n = (D − p) / 2
meseta (2a ≤ D ≤ 2b):  a(a + p) + j(2a + 1)                       con j = (D − 2a − p) / 2
cola    (D > 2b):      inicio_cola + m(2·suma − d0 + 1) − m(m−1)  con d0 = 2b + 2 − p, m = (D − d0) / 2
                       e inicio_cola = a(a + p) + (b − a − p + 1)(2a + 1)
```

y dentro de la diagonal el punto `(i, j)` está en `inicio + (i − i0)`, con `i0 = D − 2·alto` si `D > 2·alto` y 0
en caso contrario. La fórmula se verificó con 0 fallos frente a la asignación secuencial en 9 tamaños de mapa.

**Descartada la lectura anterior.** Leer la capa 1 como «W×H celdas y luego (W+1)(H+1) − 1 vértices, en orden de
filas» —lo que hacía el motor antes— da un terreno anisótropo (6×) y no cuadra con la `z` de las unidades del
escenario; el modelo del rombo sí cuadra (ver «El marco del juego y la superficie»). `ee-scn RUTA.scn alturas` y
`ee-scn RUTA.scn celdas` siguen imprimiendo las rejillas de `ancho × alto`, pero ahora **derivadas** del rombo: la
altura de un vértice o del centro de una celda es la media de los cuatro vértices del rombo que lo rodean.

En «elementos básicos» las alturas van de −2,449 a 0,816 y los valores son múltiplos de 0,2041.

#### La segunda capa: tipos de terreno y agua

Es un array de `2·ancho·alto + ancho + alto` valores de 16 bits, leídos por bytes, que empieza en el byte
`12 + capa1 · 44 + 8`: **tantos como alturas y en el mismo orden**, uno por vértice del rombo (3.085 en «elementos
básicos»). El byte bajo es el **tipo de terreno de una celda** y el alto el **estado del agua del vértice**.

**Corrección.** Antes se leía como un valor por celda del rombo (`i + j` par), con uno más: el último «tipo» eran ya
los dos primeros bytes de la capa siguiente, y el resto quedaba desplazado hasta media diagonal respecto a las
alturas. Medido en los 26 mapas del juego base de hasta 1,3 MB de bloque:

| Tipo | Con altura negativa, lectura anterior | Con altura negativa, por vértice |
|---|---|---|
| 26 `Underwater` (69.986 valores) | 60,6 % | 100,0 % |
| 3, 52, 56 y 64 (hierbas y arena agrietada) | 31,9 % | 0,8 % |

**La celda del tipo.** El valor del vértice `(i, j)` es el tipo de la celda que lo tiene en su esquina de menor `X` e
`Y`, la de centro `(i + 1, j)`: en el tipo 26, las cuatro esquinas de esa celda tienen altura negativa en el
99,97 – 99,99 % de los casos, y los demás vértices vecinos en el 99,3 – 99,8 %. Las medias celdas del borde izquierdo
(`i = 0`) no tienen valor propio; el motor les da el de la celda de al lado.

**El byte alto.** Medido en los 55 escenarios distintos de las campañas de los dos juegos:

- **Bit 0: el vértice está bajo el agua**, es decir, su altura es menor que 0. Coincide en 2.088.189 de 2.088.228
  vértices (63 escenarios, contando los repetidos en los dos juegos).
- **Bits 1 a 4: orilla.** Solo con el bit 0; cada uno dice que una de las cuatro celdas que tocan el vértice tiene
  alguna esquina en tierra (altura ≥ 0). Las celdas son, por orden, las de centro `(i − 1, j)`, `(i, j + 1)`,
  `(i + 1, j)` e `(i, j − 1)`. La regla da el valor exacto en 973.549 de 974.037 vértices; en 465 de
  los otros 488 el archivo trae los cuatro bits a 0.
- **Bit 7: el vértice es espacio** (tipo 79, `Space`, de la expansión). Con él, los bits 1 a 4 marcan el borde del
  espacio con la misma regla que la orilla (ver «El espacio»).

El byte alto no elige variantes de textura: no depende de la paridad de `X` ni de `Y`.

**Nivel del agua: z = 0.** Además del bit 0, los 514 barcos de superficie de los registros de jugador que están sobre
terreno hundido tienen `z` exactamente 0; de los 170 submarinos y minas, 156 van a 0 y 10 en el fondo.

**Detrás de los tipos** hay `2·ancho·alto + 3·(ancho + alto) + 4` registros de 5 bytes (altura `f32` y un índice de
color) y un byte más; el tamaño cuadra en los 55 escenarios. El color cae en los rangos de `dbterraintype.dat` (dos
`u32` por tipo: 40–47 `Grass`, 8–15 `Beach`, 168–175 `Ocean Water`…), así que parece la imagen del minimapa. En el
97,9 % de los registros el color es de agua si y solo si su altura es negativa, y el tono es
`168 + profundidad / 0,245` (tope 175) en el 95,8 %. La posición de cada registro no está cerrada.

`ee-scn RUTA.scn tipos` y `tiposv` imprimen los tipos de las celdas del rombo con centro en `(2x+1, 2y+1)` y
`(2x, 2y)`, y `info` compara el bit del agua con las alturas.

El byte bajo se verificó contra el campo ID de `dbterrain.dat`
en base y AoC: por ejemplo, el tipo 3 enlaza a `Grass` / `textures\BaseGrass_1`, 17 a `Grass - Tufts` /
`textures\GrassTufts_1`, 31 a `Beach` / `textures\SandyBeach_1`, 52 a `Sand - Cracked` /
`textures\TCrackedMud_1` y 71 a `Stonework - Mossy Stones` / `textures\Paleostones_1`. `ee-scn ... tipos --assets
data.ssa` imprime estas asociaciones para los IDs presentes; las rutas AoC pueden incluir la extensión `.sst`.
`dbterraintype.dat` (54 tipos base) y `dbterraingraytextures.dat` (45 entradas base) aportan categorías/grises, pero
no sustituyen el ID enlazado en `dbterrain.dat`.

`dbterrain.dat` declara 79 entradas en base y 93 en AoC. Las entradas medidas con textura guardan un tamaño `u32`,
la ruta de esa longitud, un campo de nombre fijo de 100 bytes y, a continuación, los campos de secuencia e ID. El
lector `src/terrain.c` busca conservadoramente esas entradas y las indexa por ID; no interpreta los enlaces de gris. Las rutas verificadas en base omiten la extensión, mientras que algunas
rutas de AoC la incluyen.

Medido con el mismo recorrido del lector: en la base hay 63 filas candidatas con 63 IDs distintos y en AoC 77 con 77,
es decir, ningún ID repetido en los datos reales. Si alguna vez apareciera uno repetido, el lector conserva la primera
entrada y sigue cargando el resto en lugar de abortar.

**`TilesX`, `TilesY` y las variantes `_1`, `_2`…** Cada tipo tiene `TilesX × TilesY` ficheros: 4 de 128×128 si es
2×2 y 16 de 64×64 si es 4×4, es decir, siempre una imagen de 256×256 cortada en trozos. Van **por filas, de izquierda
a derecha y de arriba abajo**: comparando los bordes de los ficheros de los 42 tipos del juego base, con ese orden
las juntas quedan tan suaves como el interior de la textura en 38. Los otros cuatro no contradicen el orden: el
ladrillo y `Grass_6` se repiten igual en cada trozo, `White_2` es liso y `Water_Ocean` (16×1) no es un mosaico sino 16
fotogramas de 64×64. No son, por tanto, variantes al azar.

Provisional: que cada trozo cubra una celda del rombo (lo sugieren el nombre del campo y el corte), la fase y el giro
del mosaico en el mapa, y que el tipo 46 sea la animación de la superficie del agua a 8 fotogramas por segundo.

En la medición inicial, el PNG texturizado de `elementos básicos` difería entre 64 bits y el build i386 con x87 en
12.890/960.000 píxeles (diferencia media 1,013, máxima 97; solo 2 píxeles superaban 8). El x87 conservaba precisión
intermedia extendida, a diferencia de SSE en 64 bits. Al compilar el objetivo i386 con `-msse2 -mfpmath=sse`, el PNG
texturizado coincide byte a byte. El mismo resultado se midió en el modelo `air_a10_10.cem`. `make check32` aplica
estos flags y requiere CPU SSE2; los formatos y datos leídos no cambian.

`ee-scn RUTA.scn mapa SALIDA.png [alturas|tipos]` dibuja el terreno en perspectiva con el rasterizador propio:
con `alturas` en color plano y con `tipos` con un color de depuración por tipo (no son las texturas del juego).

#### El espacio (The Art of Conquest)

Tres escenarios de la campaña asiática tienen zonas de espacio: `a4` «el ojo de dios» (125×76), `a5` (175×78) y `a6`
«el porvenir» (200×250). `a3` «mirando las estrellas» no tiene ninguna. Medido en sus 89.856 vértices de tipo 79:

| | Mar | Espacio |
|---|---|---|
| Byte bajo (tipo) | 26 `Underwater` y otros | 79 `Space`, `textures\space_1` (2×2; solo en el `data.ssa` de la expansión) |
| Altura | menor que 0 | exactamente 0 (89.851 vértices) |
| Bit 0 del byte alto | 1 | 0 |
| Bit 7 del byte alto | 0 | 1; coincide con el tipo 79 en el propio vértice en 89.856 de 89.858 |
| Bits 1 a 4 | celda vecina con alguna esquina en tierra | celda vecina con alguna esquina que no es espacio (89.839 exactos; en el borde, 1.240 de 1.257) |

**Para saber si un punto es espacio** basta con el bit 7 (o el tipo 79) de los vértices de su celda; no sirven ni la
altura ni el bit del agua. Es el dato con el que limitar el Muelle espacial (objeto 728) a esas zonas.

- El suelo que toca el espacio está casi siempre también a z = 0; a veces, entre 0,2 y 0,8.
- Sobre el espacio están las naves (730, 755, 756, 757 y 758), la torreta (770), el Muelle espacial (728) y el satélite
  (735), casi todos con z ≈ 0. No hay ningún objeto `0x301`.
- Alrededor, los suelos son los tipos 82, 83, 84, 87, 88, 89 y 90, y la madera sale de las rocas de carbono 763, 774
  y 775.

#### Mapas aleatorios

`src/mapgen.c` no copia nada de los mapas del juego: monta los bloques de terreno y de mundo descritos aquí, con ruido
propio. Lo que sí sale de medir los escenarios de los dos juegos (37 y 18 `.scn`) es qué va con qué:

- **Tamaños**: de 25×50 a 250×203, más uno de 400×400. Los del motor, de 80 a 3072 de lado, son propios.
- **Alturas**: de −4,9 a 8,2. Los suelos normales no pasan de 0,61 de desnivel por celda; por encima hay riscos
  (tipos 50 y 51).
- **Árbol y suelo**: abetos y arces sobre el tipo 56 (~75 %), palmeras sobre el 52 (~70 %, base) y el 64 (~43 %,
  expansión), abetos nevados sobre el 27 (~68 %) y el 67. Las minas están sobre 3, 39, 52, 67 y 69; el forraje, sobre
  3, 56 y 67.

- **Bosque y pesca**: los generadores del juego (`Random Map Scripts/*.rmv`) ponen bosque en el 10–20 % de la tierra y de 45
  a 110 peces por mapa; sus escenarios llevan de 150 a 300 árboles por cada mil celdas de tierra.

Las proporciones y la distribución son propias:

- **Árboles** por cada mil celdas de tierra: templado 210, desierto 100, nieve 180, tropical 250, sabana 100, bosque seco 230 y
  espacio 80. Van en bosques amplios, con árbol en el 72 % de sus celdas, y cada inicio tiene dos arboledas de 30. La densidad es la misma en todos los
  tamaños, con un tope de 1.200.000 árboles que solo se nota en 3072 y 3840 (y en 2048 en los biomas con más bosque).
- **Peces** en bancos de 4 a 6: dos bancos en el mar más cercano a cada inicio, si lo tiene a menos de 110 celdas, y uno más por cada 1600 celdas
  de agua, siempre donde hay mar alrededor y no en estanques.
- **Reparto por jugador**: minas y comida, la misma cuenta para lo que cada uno tiene más cerca que nadie. Si uno se queda con menos
  de tres quintos que otro, se prueba otra variante de la semilla. La madera se iguala con un corte del ruido por jugador.
- **Riscos que cortan el paso**: el bit 5 del byte alto del tipo (`EE_SCN_CORTA`, 0x2000) en las celdas en seco con un desnivel de
  0,605 o más, y en los altos sin subida ni orilla, que se cierran enteros. Es propio: en los escenarios medidos solo aparecen los
  bits 0 a 4 y 7, y sus riscos no cortan.
- `ee_mapgen_config.antiguo` rehace el mapa de las partidas guardadas: `EE_MAPGEN_PRIMERO` (menos árboles, peces sueltos y topes de
  72.000 árboles y 700 peces) y `EE_MAPGEN_SEGUNDO` (red 18 a 24). En el fichero de la partida son 1 y 0; el generador actual es 2.

Los mapas llevan solo lo que lee este motor: sin los registros de 5
bytes que siguen a los tipos, sin disparadores y con a 0 los campos sin identificar de cada vértice. **No se ha probado
a abrirlos con el juego original** y no es de esperar que los admita.

#### El marco del juego y la superficie

El juego coloca las cosas en un **marco girado 45°** respecto a la rejilla del `.scn`:

```
X = x − y + alto + 0,5        x = (X + Y − alto − 1) / 2
Y = x + y + 0,5               y = (Y − X + alto) / 2
```

Un objeto guardado en la celda `(X, Y)` del rombo está en su centro, es decir en `(X + 0,5, Y + 0,5)` del marco
del juego. La superficie es la **interpolación bilineal de la rejilla del rombo**: en `(u, v) = (x + y, x − y)`
las muestras caen en los puntos semienteros y la celda del rombo es el cuadrado unidad que los rodea.

Confirmación con bytes reales: la `z` de los registros de jugador (ver «Registros de jugador») coincide con la
altura del terreno en 334 de 356 registros de «héroes y técnicas de combate», 590 de 604 de «sacerdotes y
profetas», 222 de 245 de «edificios especializados», 208 de 210 de «combate y defensa» y 16 de 21 de «elementos
básicos»; los que no cuadran son barcos con `z = 0`, el nivel del agua, sobre terreno hundido. Colocando los objetos `0x301` en el centro de su celda del rombo caen dentro del terreno
1.680 de 1.680, 1.844 de 1.844, 1.728 de 1.728 y 555 de 555 en esos cuatro mapas.

### Bloque mayor — mundo y jugadores

```
0x00  u32  17            versión
0x04  u32  4 / 3         (distinto en cada escenario)
0x08  u32  1
0x38  u32  574           número de registros
0x3c  u32  16
0x40  574 registros de 77 bytes:
        u32  identificador (1..723; faltan 149, p. ej. el 4)
        u32  1
        u8   0
        17 × u32  (idénticos en todos: dieciséis unos y un cero)
      u16  0
      u32  número de elementos (1.312 y 1.061)
      u32  0, u32  0
      f32  1,0 × 3
      u32  6 + "World\0"
      u32  × 5  (560, 5, 356, 55, 36 / 778, 7, 357, 62, 61)
      lista de elementos con flotantes (1,0) e identificadores (300, 353…358)
      …  nombres de jugadores al final ("Fenicios", "Human", "Phoenicians", "Cananeos", "Computer",
         "Ordenador", "Exploradores fenicios")
      cierre de 96 bytes, idéntico en los dos escenarios:
        900000, 1800000, 1500000, 1200000, 90, 150, 900000, 1200000, 1500000,
        6, 8, 10, 2, 3, 4, 3, 0,3 (f32), 10, 268, 72, 0, 120, 120, 120
```

Las unidades y los edificios ya están identificados (ver «Registros de jugador») y el guion los cita por su número de
serie (ver «Unidades citadas por el guion»); quedan pendientes otros registros del bloque. Ningún
bloque contiene nombres de modelo: el bloque 1 y el mayor son numéricos. El lector
`src/scn.c` y la herramienta `tools/ee-scn` cubren la cabecera, la extracción de los bloques, la estructura del
terreno y los registros de jugador; las subsecciones siguientes detallan los objetos y las unidades ya
contrastados con las bases `.dat`.

#### Registros de jugador: unidades y edificios

Las unidades y los edificios de cada jugador están en la **cola de su bloque de jugador**. Cada bloque de jugador
empieza con una copia de la tabla de objetos del bloque (cabecera `(n, 16)` y `n` filas de 77 bytes) y sigue con
la cola, hasta el bloque del jugador siguiente o el final del bloque mundo. El nombre del jugador está al
principio de la cola (`u32` de longitud en `+0x16`, cadena en `+0x1a`).

Cada unidad o edificio es un registro con esta forma medida:

```
offset  campo
+0x00   u32  contador
+0x04   u32  ID de objeto de dbobjects.dat
+0x08   u16  0x0101 (marcador)
+0x0a   u32  celda A de la huella (marco del juego): la de menor X
+0x0e   u32  celda B de la huella: la de menor Y
+0x12   u32  número de serie (los 24 bits bajos)
+0x15   u8   índice del jugador (1..16)
+0x45   12 × f32  matriz de transformación: rotación 3×3 por filas y traslación;
                 la posición es f[3], f[7], f[11]
```

La separación mínima medida entre dos registros consecutivos es de 561 bytes, así que el barrido avanza `0x75`
bytes tras cada registro reconocido y busca el siguiente. Un registro se acepta solo si se cumplen a la vez: el
marcador `0x0101` en `+0x08`, que el ID esté en la tabla de objetos del bloque, que el byte `+0x15` sea el índice
del jugador y que la matriz sea ortonormal (filas 0 y 1 de norma 1 y producto escalar nulo) con la traslación
dentro de un rango razonable. El único caso distinto medido era un falso positivo.

El lector expone `ee_scn_get_players()` (nombre y cola de cada jugador) y `ee_scn_get_player_objects()` (registros
con ID, jugador, celdas de la huella, serie, posición y rotación). `ee-scn RUTA.scn unidades --assets data.ssa`
imprime el inventario por jugador y por objeto y el listado con celda, posición, rejilla y altura del terreno.

Medido en «elementos básicos» (16 jugadores, 21 registros): 3 del jugador 1 (ciudadanos), 17 del jugador 2
(Capitolio, muelle, templo, tres casas, cuatro ciudadanos, dos niños, dos ciudadanas, dos barcos pesqueros y un
sacerdote) y 1 del jugador 3 (una bandera). El campo `+428` de `dbobjects.dat` vale 0 en los 427 objetos
estáticos (edificios, recursos y decoraciones) y 1, 2 o 5 en las unidades móviles: es lo que cada una cuenta para la
población (2 la caballería, como dice el manual, y las máquinas; 5 el Profeta) y sirve de criterio de «estático / móvil». El campo `+416` no sirve como «edificio» (Farm, muros, puertas y torres
valen 0).

**Nombre, color y alianzas.** La cola empieza con un byte a 1, otro a 0 o 1, un `u32`, el número de jugador (`u32` en `+0x06`), su color (3 × `f32`
de 0 a 1 en `+0x0a`, el de una fila de `dbcolortable.dat`) y su nombre (`u32` de longitud en `+0x16`, latin-1). Más adelante hay 17 registros de 5
bytes, uno por jugador empezando por el mundo: relación (`u32`; 0 aliado, 1 enemigo) y un byte a 1. La relación es la misma en los dos sentidos en todos
los mapas medidos. La lee `ee_scn_get_bandos()`. En los 55 escenarios distintos, 51 tienen más de dos jugadores con objetos; tres pasan
de ocho (12, 11 y 9).

**Época de los rivales.** La cola acaba con el plan de entrenamiento de su IA: parejas de objeto y época (`u32`, `u32`), tres por época en el juego base
y cuatro en la expansión. Detrás va un `u32` a 3 y constantes: 177 bytes en total en el juego base y 205 en la expansión. Así acaba la cola de los 234 rivales
con tres objetos o más de los 63 escenarios (158 y 76); el jugador 1 no lleva plan. La última época, contando desde 0, cuadra con la del mapa: 2 en «El ascenso de
Atenas», 5 en los británicos medievales, 8 en Waterloo, 9 en «El barón rojo» y de 11 a 14 en los del futuro. Comparada con la mayor época de inicio de sus
unidades móviles, en el juego base se queda a una de distancia o coincide en 96 de 104 rivales y en la expansión en 49 de 65. Las que más se
alejan son dos de los mapas del Pacífico (2 en vez de 10) y varios de Roma. **Es una suposición** que sea la época en la que empieza y no hasta la que entrena.

El motor (`ee_escenario_epocas`, **regla propia**) usa la mayor de dos: la del plan y la más alta a la que llega una de cada diez de sus unidades. Sin
plan ni unidades con época, la de sus edificios o la que más se repite entre los demás.

**La huella de un objeto** es un cuadrado de celdas del marco del juego cuyo lado es la parte entera del flotante
`+516` de su fila de `dbobjects.dat`, con un mínimo de 1. Medido en los 63 escenarios de campaña (20.887 objetos
estáticos del juego base y de la expansión):

- **Celda A/B** = `suelo(posición − lado / 2)`, eje a eje. Se cumple en 20.832 de 20.887; de los 55 que fallan, 32 son
  minas navales y el resto, sobre todo maravillas y piezas sueltas fuera de su sitio.
- **Centros**: los objetos de lado par están en un vértice (coordenadas enteras) y los de lado impar, en el centro de
  una celda (`,5`): 20.770 de 20.887.
- **Separación mínima entre vecinos** (el mayor de |ΔX| y |ΔY|): casa-casa 1,0 (691 parejas de «House» en el juego
  base y ninguna más cerca), casa-cuartel 1,5, cuartel-cuartel 2,0, muralla-muralla 1,0. Es justo la semisuma de los lados: los
  edificios se tocan por el borde y no se pisan. En total solo 90 parejas se solapan; 27 son granjas y 21, minas
  navales.
- **No gira con el objeto**: 1.683 de las 1.716 piezas a 45° (murallas y alambradas, sobre todo) cumplen la misma cuenta con el
  cuadrado recto, y sus vecinas están en diagonal, a (±1, ±1).
- **Los recursos también ocupan**: ninguna de las 531 minas y arbustos y solo 7 de los 142.714 árboles caen dentro de
  la huella de un objeto estático.

| Lado | Objetos |
|---:|---|
| 1 | casa, torre, muralla, puerta, bandera, estatua, mina, árbol |
| 2 | Capitolio, Town Center, cuartel, galería de tiro, establo, granja, templo, muelle, aeropuerto |
| 3 | Torre Eiffel, faro («Lighthouse»), Time Machine |
| 4 | maravillas (Coliseo, Templo de Zeus, Babilonia…) |
| 5 | pirámide («Pyramid») |
| 6 | Buckingham |

**El aeropuerto son cuatro objetos.** El 66 es solo el hangar, de 2 × 2; la pista son tres «Airport Runway» (240), también
de 2 × 2, en línea por delante de él (el +Y del modelo). Medido en los 114 aeropuertos de los escenarios: 110 tienen los tres
tramos y en los 110 están en su frente. El mayor desnivel del terreno bajo el conjunto es 0,612. El modelo
`bld_airfield_10/12` ya trae la pista dibujada, con el origen en el hangar.

**Edificios y agua.** En 15.302 edificios de los escenarios, ningún cuartel, casa ni granja está del todo bajo el agua; que el
borde toque la orilla es corriente. Los muelles siempre la pisan.

Los flotantes `+500` y `+512` tienen valores parecidos (1,9 y 2,3 en el Capitolio) pero no reproducen las celdas igual
de bien; su uso no se conoce.

**Murallas y puertas.** Medido en las 6.206 piezas de los 63 escenarios (coordenadas del marco del juego):

- Una pieza por celda, con el centro en `,5` y el giro múltiplo de 45°. Giro 0: sus vecinas están en ±Y; 90: en ±X; 45: en
  (±1, ∓1); 135: en (±1, ±1).
- **La pieza sale de las vecinas**: con dos enlaces opuestos va un tramo recto en esa dirección; en esquinas, cruces y
  extremos, un poste. La regla acierta el giro guardado en 3.594 de los 3.680 tramos rectos (97,7 %). Los postes guardan
  giro 0.
- **Una puerta son cinco celdas en línea** (172 grupos, casi sin excepción): cuatro con el mismo giro y una punta girada
  180°, de modo que el +Y del modelo mira hacia dentro en las dos puntas. Solo tiene sentido dibujar esas dos, cada una con
  su torre y su hoja; las tres centrales son el paso.
- **Modelos**: `bld_wall_XX` (recto), `bld_wall_diag_XX` (diagonal), `bld_connector_XX` (poste), `bld_gates_XX` y
  `bld_gates_diag_XX`. Comparten la textura del gráfico de la muralla o la puerta y encajan por el origen del modelo, no por
  el centro de su caja. `bld_wall_angle_XX` parece ser para las cuestas y el motor no lo usa.
- **Niveles** (muralla/puerta, con la tecnología que piden): Cobre 467/473 (ninguna), Bronce 468/454 (4061), Media 469/444
  (6051), Imperial 470/443 (8070), 1.ª Guerra Mundial 471/442 (10053), Digital 472/294 (13051) y, en la expansión, Espacio
  766/767 (15011). La expansión añade empalizada 736/785 y bambú 803/804. Un tramo cuesta 10 de piedra y tarda 15000 en
  bruto; la puerta no cuesta nada y tarda 10000. Las mejoras se investigan en Town Center (35) o Capitolio (41).

Los objetos estáticos que no son edificios (banderas, estatuas, «IMPASSABLE TILE OBJECT», «INVISIBLE Capital») se
tratan como edificios: no hay ningún campo medido que los distinga.

#### Los objetos del mapa: el registro completo

El registro se entendió primero al revés, con la firma `0x301` **delante**; lo que sigue a este apartado describe aquella lectura, que las escaramuzas
aún usan. En realidad cada objeto del mundo es:

```
+0   u32  ID de dbobjects.dat
+4   u16  dueño: 1 el mundo; 0x0101 marca los registros largos, de unidades y edificios
+6   u32  X y, en +10, u32 Y: celda del marco del juego
+14  u32  número de serie
+18  u16  0
+20  la marca del recurso, solo si el objeto lo da:
     u8 1, u8 clase (0 ninguna, 2 comida, 3 madera, 4 piedra, 5 oro, 6 hierro), u16 0, u32 0,
     f32 1, u32 cantidad, u32 0 y, si abre un grupo, su tamaño
```

Así, `0x301` es «madera», y los 300, 400 o 500 del «subtipo» son las unidades de madera del árbol **anterior**. Por eso esa firma deja fuera las minas
(300.000 unidades), el forraje (2.000 o 2.500), los peces (350, 450 o 10.000) y muchos adornos. `ee_scn_get_map_objects()` los lee todos y es la
función que usan las misiones. Lo que `World` da como «declarados» no es una cuenta: es el siguiente número de serie.

#### Registros reconocidos de objetos

En la cola del bloque `World`, tras la cabecera de mundo y los parámetros iniciales de jugador, aparecen registros
con esta firma medida en ocho escenarios:

```
offset  campo
0       u32  0x301
4       u32  0x80000000 (float -0)
8       u8   0x3f
9       u32  subtipo: 300 o 400 (juego base) / 500 (Art of Conquest)
13 … k-4 u32  prefijo: todos a cero salvo el último, que es el tamaño del grupo
                    que abre el elemento (0 cuando el elemento no abre grupo)
k       u32  ID de objeto de dbobjects.dat
k+4     u16  candidato a propietario/jugador (valor bruto)
k+6     u32  coordenada X en bruto
k+10    u32  coordenada Y en bruto
k+14    u32  campo auxiliar en bruto
k+18    u16  0
```

`k` vale 17, 21, 25, … y el elemento completo mide `k + 20` bytes: el siguiente elemento con cabecera común empieza
exactamente en `o + k + 20`. El paso ya no alterna entre 37 y 41 bytes, sino que depende de `k`. En los 63 mapas
medidos (37 del juego base y 26 de la expansión) la posición del ID se reparte así: +17 en la gran mayoría, +21 en
el resto y, en `avances y mejoras`, un elemento en cada una de +25, +29, +33, +49, +65 y +77 (elementos de 45, 49, 53,
69, 85 y 97 bytes). El campo de subtipo en +9 toma 300 y 400 en el juego base y 500 en la expansión, con la misma
forma de registro; el lector acepta los tres valores. En `obtención de comida y economía` (juego base) aparecen
además 16 instancias con subtipo 500.

Las lecturas son por bytes: los campos no están alineados. El lector (`ee_scn_get_object_placements()`) exige la
cabecera común, el subtipo conocido, el prefijo de ceros con el último campo no nulo cuando `k > 17`, la cola de 20
bytes con el `u16` final a cero y que el siguiente elemento con cabecera común empiece justo detrás. Con esa regla
no se pierde ninguna instancia en los 63 mapas: la salida del motor en 64 bits, en 32 bits y la de una sonda
independiente que respeta la longitud real del elemento coinciden en los 63 mapas.

El último campo del prefijo es el **tamaño del grupo**: el número de elementos del grupo, cabecera incluida. En
`elementos básicos` hay 125 cabeceras de grupo con tamaño máximo 6; en `EETheBritish_15`, 95 cabeceras con tamaño
máximo 98. El motor expone `id_offset` (posición del ID) y `group_size` (0 si el elemento no abre grupo) en
`ee_scn_object_placement`; no usa `group_size` para avanzar, solo lo informa.

El bloque mundo se reconoce por la forma de su tabla de objetos (IDs estrictamente crecientes, `u32` en +4 igual a 1
y byte +8 nulo) y por la cola de 60 bytes que contiene la firma `World`, no por un número fijo de registros: el juego
base declara 574 registros con IDs hasta 723 y la expansión 700 con IDs hasta 847. Los diecisiete campos `u32` de
cada fila **no** se comprueban: en 5 de los 37 escenarios de campaña del juego base hay 1 a 3 filas con contadores
distintos de 1/0 (por ejemplo `Res - Goat` 326, `Res - Wolf` 370, `x Camera Object` 359, `Res - Gold Mine` 50 y
`Res - Forage Bush` 55), y con la regla relajada sigue habiendo exactamente un bloque mundo válido por mapa en los 37.
Los seis escenarios de `AOCAsian.ssa`, los seis de `AOCPacific.ssa` y los seis de `AOCRoman.ssa` se cargan con esa
validación.

Los IDs 353–358 se contrastaron con `dbobjects.dat` real y nombran las seis palmeras; sus enlaces gráficos son
455/456/457/624/26/25, que en `dbgraphics.dat` apuntan a `amb_palm01`, `amb_palm02`, `amb_palm03`, `amb_palm04`,
`amb_palm06` y `amb_palm05` respectivamente (las dos últimas van en orden inverso: el ID 26 es `amb_palm06` y el 25
es `amb_palm05`). El subtipo 400 de `edificios
especializados` también apunta a esas mismas palmeras, no a edificios. En los ocho mapas de `EELearningCampaign.ssa`
se resolvieron vegetación, recursos y decoración; entre ellos hay abetos 337–342, minas 38/50, forraje 55 y varias
plantas ambientales. No se identificaron unidades ni edificios por estos dos subtipos.

`ee_scn_get_object_placements()` reconoce las instancias encontradas con firma `0x301`, subtipo 300, 400 o 500, cuyo ID
está en el rango de las bases observadas y cuyos campos candidatos de propietario/coordenadas son plausibles.
`ee-scn objetos` resume
esos IDs, la posición del ID de cada elemento y las cabeceras de grupo; con `--assets data.ssa` también resuelve
nombres, gráficos, tipo y cantidad desde `dbobjects.dat`, y el modelo y la textura de cada tipo desde
`dbgraphics.dat`. En los
escenarios medidos se identificaron seis palmeras (353–358), seis abetos (337–342), minas de piedra (38), minas de
oro (50), arbustos forrajeros (55), fuentes termales (383), helechos (550, 556) y flores (580, 581, 584, 585). Las
decoraciones tienen `ResourceType=0` y cantidad cero; los árboles tienen madera (3) y 500 unidades en la base
observada. En `elementos básicos` hay 555 instancias con firma 0x301; en `crecimiento`, 685. Es un subconjunto, no
una explicación de todos los elementos declarados por `World`. Los IDs
337–342 son abetos según los nombres reales de `dbobjects.dat`, no unidades.

En los 63 mapas medidos las instancias con firma `0x301` son **solo vegetación, ambiente y recursos** (minas de
piedra 38, de oro 50, hierro 224, forraje 55, «amb - Cattails 2» 208, árboles 337–358, helechos, flores y fuentes
termales) y el campo de propietario vale siempre 1. **No hay unidades ni edificios** en la lista de elementos
`0x301`, tampoco en los mapas de campaña reales. Elementos de otras firmas (0x001 y 0x201 de 421 y 434 bytes, 0x042
y 0x043 de 374 bytes) «decodifican» de forma espuria con propietario, coordenadas y auxiliar a cero, y el 0x500 de
`héroes y técnicas de combate` (k = 29, ID 115) sigue siendo un falso positivo conocido. Cada mapa trae además un
elemento de unos 45–47 KB con firma `0x301` que **no** es una instancia.

En la expansión, con `dbobjects.dat` de AoC, los dieciocho escenarios medidos dan estos resultados:

| Campaña | Escenario | Terreno | Objetos 0x301 (todos +9=500) | Declarados en `World` |
|---|---|---:|---:|---:|
| Asian | a1 — una nueva dinastía | 150×100 | 4.932 | 40.834 |
| Asian | a2 — el punto de inflexión | 150×100 | 3.958 | 15.296 |
| Asian | a3 — mirando las estrellas | 225×225 | 3.609 | 4.677 |
| Asian | a4 — el ojo de dios | 125×76 | 16 | 1.629 |
| Asian | a5 — insurrección en la nave fantasma | 175×78 | 949 | 6.925 |
| Asian | a6 — el porvenir | 200×250 | 825 | 1.966 |
| Pacific | p1 — ataque al portaaviones | 400×400 | 26 | 1.177 |
| Pacific | p2 — operación atalaya | 150×183 | 8.230 | 18.682 |
| Pacific | p3 — lucha encarnizada | 200×150 | 1.077 | 4.496 |
| Pacific | p4 — merodeadores de Merrill | 80×100 | 5.297 | 42.371 |
| Pacific | p5 — el retorno | 175×204 | 5.218 | 19.410 |
| Pacific | p6 — la picadora de carne | 100×100 | 27 | 737 |
| Roman | r1 — soldados de Roma | 125×125 | 4.382 | 8.843 |
| Roman | r2 — restauración de la república | 100×108 | 758 | 1.331 |
| Roman | r3 — un conquistador aprende su oficio | 140×100 | 1.759 | 2.107 |
| Roman | r4 — la guerra de las Galias | 160×150 | 2.476 | 3.868 |
| Roman | r5 — cruzar el Rubicón | 250×203 | 13.741 | 14.307 |
| Roman | r6 — faraón de Roma | 125×156 | 628 | 3.453 |

Los IDs resueltos en AoC son también vegetación, recursos y decoración: minas de piedra (38), oro (50), hierro (224),
forraje (55), abetos (337–342) y las rocas «Carbon - Rock 1/2/3» (763, 774, 775), específicas de la expansión. El
campo de propietario vale 1 en todas las instancias aceptadas, así que su significado sigue siendo una hipótesis. Sigue
siendo un subconjunto de lo declarado por `World`: en `p4` se aceptan 5.297 de 42.371 elementos declarados.

**La escala espacial está resuelta: es el marco del juego, con escala 1.** Los objetos `0x301` guardan su
posición en la celda `(X, Y)` del rombo y hay que colocarlos en su centro, `(X + 0,5, Y + 0,5)`. Con esa regla
caen dentro del terreno 1.680 de 1.680 en «héroes y técnicas de combate», 1.844 de 1.844 en «sacerdotes y
profetas», 1.728 de 1.728 en «edificios especializados» y 555 de 555 en «elementos básicos», y cubren el mapa
entero. Las escalas 2 y 4 quedan descartadas: dejaban objetos fuera del terreno en los mapas rectangulares o los
encogían a un cuadrante.

| Mapa | Terreno | Objetos 0x301 | +9=300 | +9=400 | +9=500 | Dentro con el marco del juego |
|---|---:|---:|---:|---:|---:|---:|
| elementos básicos | 60×25 | 555 | 555 | 0 | 0 | 555 |
| avances y mejoras | 25×50 | 119 | 119 | 0 | 0 | sin medir |
| combate y defensa | 80×80 | 3.976 | 622 | 3.354 | 0 | sin medir |
| crecimiento | 75×75 | 685 | 685 | 0 | 0 | sin medir |
| obtención de comida y economía | 75×75 | 362 | 346 | 0 | 16 | sin medir |
| sacerdotes y profetas | 80×80 | 1.844 | 49 | 1.795 | 0 | 1.844 |
| edificios especializados | 100×100 | 1.728 | 0 | 1.728 | 0 | 1.728 |
| héroes y técnicas de combate | 60×90 | 1.680 | 45 | 1.635 | 0 | 1.680 |

Las medidas anteriores (divisores uniformes 2 y 4, escala por eje y la búsqueda de transformaciones afines con
penalización por compresión, unas 50 candidatas) se hicieron con la lectura del terreno que hoy está descartada:
por eso ninguna transformación afín parecía alinear los objetos con la rejilla de tipos ni los recursos con la
tierra firme, y por eso el máximo en bruto de los mapas cuadrados (`2 · (lado − 1)`) se interpretaba como una
escala de 2 por celda. En el marco del juego las coordenadas brutas son directamente celdas del rombo y no hay
nada que buscar.

`ee-play --assets data.ssa` usa las ubicaciones reconocidas para crear las fuentes si el objeto tiene tipo y
cantidad en `dbobjects.dat`, y las coloca con `ee_scn_world_to_cell()` en el centro de su celda del rombo (la
opción `--world-scale` ya no existe). Clic derecho sobre una fuente da orden de recolectar; los stocks se
muestran en el título.

### Bloque 2 — el guion

El segundo bloque comprimido guarda los disparadores, los objetos y las zonas que citan, y los textos de la misión. Está
**leído entero**: `src/guion.c` consume el bloque exacto, sin un byte de más ni de menos, en los 63 escenarios de campaña
(55 distintos; los ocho de aprendizaje están repetidos en la expansión). `ee-scn FICHERO "scenarios/X.scn" disparadores
--assets data.ssa` lo escribe en texto y `ee-guion censo CAMPANA.ssa…` cuenta qué se usa. Los nombres de cada valor salen
del orden de las cadenas de `Language.dll` (29000 en adelante) y del manual del editor del juego, contrastados con los
nombres que los autores dieron a sus disparadores. Qué hace el motor con cada uno está en [CAMPANAS.md](CAMPANAS.md).

Todo va sin alinear y en little-endian. Una cadena es un `u32` con su longitud, incluido el cero final, y sus bytes en
latin-1. Las condiciones, los efectos y los objetos se citan desde 1 (0: ninguno); los disparadores, desde 0; las zonas,
con dos delante: 0 es «fuera del mapa», 1 «la posición anterior» y la primera del escenario es la 2.

Cinco listas seguidas, cada una con su cuenta (`u32`) delante:

**Disparadores**: nombre, descripción, cuatro `u8` (encendido, en bucle, ya disparado, funciona en cinemática), `u32`
segundos que la condición ha de llevar cierta, `u32` tiempo acumulado, `u32` id; `u32` nº de condiciones y, por cada una,
`u8` NO, `u32` unión con la siguiente (0 última, 1 Y, 2 O) y `u32` condición (0: siempre cierta); `u32` nº de efectos y,
por cada uno, `u32` retardo en segundos, `u32` unión (2: se elige uno al azar) y `u32` efecto.

**Condiciones**: nombre, descripción, texto de charla y 70 bytes:

| Posición | Campo |
| --- | --- |
| 0 | tipo: 1 objeto existe, 2 atributo de jugador, 3 tecnología, 4 disparador, 5 diplomacia, 6 partida, 7 charla |
| 4 | objeto |
| 8, 12, 16, 20 | jugador, atributo, comparación (`<`, `<=`, `=`, `>=`, `>`) y cantidad |
| 24, 28 | segundo jugador y su atributo; se usan si el `u8` de 42 vale 1 (*probable*) |
| 32 | tecnología; hasta 15, una época |
| 36 | disparador, desde 0 |
| 40, 41 | `u8`: 1 en 40, «está encendido»; 1 en 41, «ha disparado» |
| 43, 47 | tiempo máximo y mínimo, en segundos |
| 51 | hora del día |
| 56, 57 | `u8`: es tiempo de partida / es hora |
| 62 | 0 aliado, 1 enemigo |
| 66 | id |

**Efectos**: nombre, descripción, `u32` duración en segundos, seis cadenas (mensaje, dos siempre vacías, nombre de clase,
sonido y texto), 180 bytes fijos, `u32` cuenta y otros tantos objetos (solo los grupos de la IA) y 20 bytes. De los
fijos, en `u32` por posición: 0 atributo de jugador, 4 diplomacia, 8 jugador destino, 12 nuevo dueño, 16 y 20 jugadores,
24, 32, 36, 44 y 72 acción de media, jugador, disparador, objeto y partida, 40 **clase** (1 objeto, 2 jugador, 3 disparador,
4 media, 5 partida, 6 IA), 48 tecnología, 52 gráfico o calamidad, 56 y 60 su zona y su objeto, 64 hora (y, al empezar una
cinemática, la velocidad de la partida: décimas, desde 0,1), 68 segundos del ciclo del día, 76 añadir o borrar texto, 80
atributo de unidad, 96 y 100 modo (sumar, restar, poner) y valor, 104 objeto, 108 postura, 112 tarea, 116 y 120 zona y
objeto de destino, 124 qué texto (pistas, instrucciones o historia) o puntos de civilización, 128 y 132 modo (poner, sumar,
restar) y cantidad de los de jugador, 136 y 140 zona y objeto de la cámara, 144 disparador. En `u8`: 150 la cámara va a la
zona, 151 en tanto por ciento (al orientar, de golpe), 152 la tecnología se da (0: se quita), 153 el gráfico va en la zona,
154 la cámara sigue al objeto. Desde 155: `u32` acción de la IA y dos valores más, `u8` interruptor, `f32` valor,
`i32` velocidad de la cámara (0: de golpe; −1 en un diálogo: no se mueve) y `u32` acercamiento (51: el que haya, *muy
probable*).

**Objetos** (qué unidades son): nombre, `u32` cuenta y sus unidades (24 bits de número de serie y el jugador en el byte
alto), y 91 bytes: `u8` elegidos en el mapa; `u32` dueño, familia, clase (fila de `dbobjects.dat`), otro objeto al que
restringen, mínimo y máximo; `u8` dinámico; seis `u32` con lo que se exige (0 igual, 1 sí, 2 no): en una zona, cerca de
otro, con un atributo, visible, en un estado y elegido; `u32` zona, cercanía (a la vista, al alcance, al lado), objeto
cercano, atributo, mínimo, máximo, quién lo ve, estado, quién lo elige; `u8` tanto por ciento y `u32` id. La **familia** es
una época si no pasa de 14 (15 en la expansión, *sin confirmar*) y, desde 15, la fila `v − 15` de `dbfamily.dat`.

**Zonas**: nombre, descripción y 38 bytes: `f32` x, y del punto y x0, y0, x1, y1 del rectángulo, en el marco del juego;
`u8` rectángulo, `u8` casilla, `u32` tipo (1 continente, 2 ciudad), `u32` 0 y `u32` id. El tipo **manda** sobre las dos marcas: 14 de las 85 zonas de
continente o ciudad guardan además un rectángulo que ya no vale. Son 75 de continente y 10 de ciudad, 2.044 rectángulos y 38
zonas sin nada, que los autores usan de separador.

**Atributos de un objeto** (los que no son evidentes): 8 carga, en unidades a bordo; 16 construido; 20 a 39 los «+…», que dan el total; 42 a 47
armaduras; 48 recarga; 49 ataque; 50 trabajo; 51 tiempo de vuelo; 52 mando; 53 plazas; 54 reparar; 55 vida; 56 acarreo; 57 cura; 58 alcance; 59 vista;
60 velocidad (20 veces la de `dbobjects.dat`); 61 poder; 64 y 65 peso de transporte y peso; 66 tamaño; 67 altura de crucero; 68 alcance mínimo; 69 a 71
transporte aéreo, terrestre y naval.

**Estados** (`u32`): 1002 rueda por la pista, 1008 da vueltas, 1012 aterriza, 2001 y 2021 ataca, 2017 lanza un poder, 4002 construye o repara, 4004
recolecta, 5000 parado, 6001 muriendo, 6002 muerto; 1006 y 15001, sin aclarar.

**Marcas en un edificio nuevo** (tecnologías): 1025 centro de ciudad, 1028 asentamiento, 1053 Capitolio.

**Cámara**: va a la zona (136) o al objeto (140), y mira al objeto de `cola + 4` o a la zona de 159 (`cola[12]` elige). Un marcador (objeto 359) da la
cámara entera, con su posición y su giro. Acercamiento: 0, el que haya; de 1 a 101, de −50 a 50: 51, a ras de suelo; 101, plano general.

**Grupos de la IA**: destino en 159 (zona) o en `cola + 4` (objeto), según `cola[12]`; `cola[13]` añade al grupo, `cola[14..17]` su id, `cola[18]` ataca y
`cola[19]` lo rellena. **Posturas**: 0 explorar, 2 bloqueada, 3 desbloqueada, 4 patrulla de ciudad, 5 explorador, 6 mantener, 7 guardia, 8 hostigar,
9 prudente, 10 agresiva. **Tareas**: 0 normal, 1 patrulla, 2 avanzar atacando, 3 subir, 4 bajar, 5 guarnecer.

**Vista compartida**: el manual del editor describe una casilla por jugador, «Shared LOS». No se ha encontrado en el fichero: las filas de 31 bytes por
jugador de la cabecera (tipo, nombre, puesto, civilización…) y el byte que sigue a cada alianza valen lo mismo en los 63 escenarios.

**Cierre**: 8 bytes, cinco `u32` con los últimos ids, 8 bytes, siete cadenas (una suelta, pistas, historia, película,
sonido de la presentación, instrucciones e imagen), 14 bytes a cero, el nombre de un `.lcl` y una cadena vacía.

Selección de jugador: 0 el mundo, 1 algún humano, 2 alguna máquina, 3 todos los humanos, 4 todas las máquinas, 5
cualquiera, 6 cualquiera menos el mundo y, desde el 7, el jugador `v − 6`.

**Orden de las misiones**: `campaigns/…_scenariolist.txt`, dentro del `.ssa` de cada campaña, es una lista de cadenas como
las del guion hasta el final del fichero.

### Unidades citadas por el guion y estado inicial

El número de serie de una unidad es el `u32` de `+0x12` de su registro, con el jugador en el byte alto. El del mundo
(jugador 0) usa la misma cabecera: así aparecen animales, cofres, monumentos y los marcadores de cámara; en los árboles y
recursos es el campo auxiliar del registro `0x301`. `ee_scn_get_units` los lee todos, también los que
`ee_scn_get_player_objects` se salta: delante de la matriz puede haber una lista de unidades **a bordo** (`+0x31`: `u32`
cuenta y sus referencias) y otra de puntos de un camino (`u32` cuenta y 20 bytes por punto), y las unidades **fuera del
mapa** llevan −10000 en la celda y en la posición. De las 22.843 citas a unidades de jugadores en los 55 escenarios se
encuentran 21.355 y de las 3.196 del mundo, 2.542; las demás son, sobre todo, unidades que el autor borró.

En la cola de cada jugador hay una tabla con su **estado inicial**, reconocida en un único sitio en las 880 colas de los 55
escenarios: `u8` 1, `u32` épocas (14, o 15 en la expansión), `u32` 1 o 2, `u32` cuenta y `cuenta − 1` filas de 7 bytes: `u32`
tecnología y tres `u8`. El primero a 1 es «la tiene» (en `elementos básicos`, solo los dos ciudadanos), el tercero «el escenario
se la quita» (allí, casi todos los edificios) y el segundo no está identificado. Detrás, `u32` época actual, tres bytes, `u32`
época actual, inicial y final (desde 0), un `u32` por época, `i32` ajuste del tope de población (*sin confirmar*), 12 bytes y los
recursos: comida, madera, piedra, oro y hierro. `ee-scn … inicio` lo muestra.

### Bases de recursos y épocas (`.dat`)

`dbobjects.dat` tiene un contador `u32` seguido de filas fijas: 724 filas de 1.948 bytes en la base y 848 de 1.960
bytes en AoC. En las filas medidas, el nombre ocupa 100 bytes; el ID está en `+116`, el gráfico en `+300`, las tasas
de recolección en `+308..+332`, `ResourceType` en `+408` y la cantidad (`f32`) en `+412`. Las tasas son, en orden,
hierro, granja, oro, piedra, madera, caza y forraje. Tipos de recurso medidos: 2 comida, 3 madera, 4 piedra, 5 oro y
6 hierro. En `+516` está el lado de la huella (`f32`, ver «Registros de jugador») y en `+232`, la **escala del modelo**
(`f32`): unidades del marco del juego por unidad del `.cem`. Con ella cada modelo llena su huella: muralla 1,04 para 1
celda, casa 0,92 para 1, granja 2,00 para 2, cuartel 2,03 para 2, Capitolio 2,22 para 2, Torre Eiffel 3,0 para 3 y
Buckingham 6,06 para 6. El ciudadano tiene 0,42 (0,41 unidades de alto). Una unidad del marco mide 1/√2 en la rejilla. Estos offsets se contrastaron con bytes reales y con el esquema GPL-3.0 del DB Editor.

**Estadísticas de combate.** Comprobadas contra las impresas en la guía oficial, sin discrepancias en ocho aeronaves y
en una veintena larga de unidades y edificios (los edificios y el ciudadano, en su primera época):

| Desplazamiento | Campo |
|---|---|
| +104 | familia al defenderse (`u32`, fila de `dbfamily.dat`) |
| +108 | clase general (4 cazas, 7 bombarderos, 12 helicópteros y globos, 16 submarinos, 27 proyectiles, 32 espacio…) |
| +120 | vida (`u32`) |
| +132 | alcance (`f32`); 0,5 el cuerpo a cuerpo |
| +136 | línea de visión (`f32`) |
| +140 | segundos entre ataques (`f32`) |
| +144 | área de efecto (`f32`); 1,5 los bombarderos y 3,5 los atómicos |
| +148 | velocidad (`f32`): la impresa entre 20 |
| +156 | giro en rad/s (`f32`): cazas 0,70–0,96, bombarderos 0,35, helicópteros 1,05 |
| +188 | tipo de golpe (`u32`), en el orden de las armaduras: 0 choque, 1 flecha, 2 punzante, 3 bala, 4 láser; 5 en lo que ninguna para (aviones, torres, barcos, ciudadanos) |
| +192 | ataque por golpe (`u32`) |
| +196…+212 | armaduras (`u32`): choque, flecha, punzante, bala y láser. Contrastadas en diez unidades |
| +224 | clase al atacar (`u32`, columna de `dbfamily.dat`) |
| +288 | forma de moverse: 3 ala fija, 7 y 17 suspendidos, 10 submarino |
| +424 | en los aviones, tiempo de vuelo (`f32`): 30 en todos los medidos; 0 en helicópteros y globos. En lo demás vale 2, 7, 10 o 40 y no se sabe qué es |
| +468 | altura de vuelo (`f32`): cazas 2,3, bombarderos 2,5, helicópteros 2,0, globos 3,0 |

La altura se confirmó en los escenarios: los globos están a z = 3 o a 3 sobre el suelo, los helicópteros a 2 y los
aviones posados, a ras de suelo. También la usan proyectiles, robots y naves. Sin comprobar: la unidad del tiempo de
vuelo (el motor usa segundos), la de la velocidad y cómo cuenta la armadura (el motor la resta de cada golpe, con un mínimo de 1).

**`dbfamily.dat`** son los multiplicadores de daño: contador `u32` y filas de 380 bytes, 55 en la base y 60 en AoC.
Cada fila es una familia que se defiende: nombre (100 bytes), un `u32` sin identificar, su índice en `+104` y, desde
`+108`, 68 porcentajes `u32`, uno por clase de ataque. **0 significa que no puede atacarla.** Coincide con la tabla de la
guía, que redondea: caza contra edificio 0, contra avión 125; bombardero contra edificio 300 y muralla 250; arquero contra
edificio 20; ciudadano contra ciudadano 300; antiaéreo contra todo lo que no vuela, 0.

**Efectos y eventos (`dbeffects.dat`, `dbevents.dat`, `dbunitset.dat`).** Lo que hace una tecnología al investigarse, o una
época al alcanzarse, va en tres pasos: la fila de `dbtechtree.dat` cita un evento (+116), el evento lista efectos y cada
efecto cambia una cosa.

- `dbevents.dat` no tiene cabecera ni filas fijas: nombre (100 bytes), número de secuencia (+100), cuántos efectos (+104) y
  sus números de fila (+108…). **Un evento se cita por su posición**, no por +100. Son 1.500 y ocupan el archivo exacto.
- `dbeffects.dat` tampoco tiene cabecera: 2.000 filas de 68 bytes en la base y 88 en la expansión. +4 número de fila, +8,
  +12 y +16 tres flotantes, +20 objeto, +24 objeto de destino, +28 conjunto de objetos, +32 tipo de efecto, +36 gráfico,
  +40 tecnología, +44 atributo, +56 fila de `dbareaeffect.dat`.
- **Tipo 6: el objeto pasa a usar el gráfico de +36.** Así cambian de aspecto los edificios: 119 cambios en las 14 épocas de
  la base y 127 en las 15 de la expansión. Por ejemplo, la casa (37) pasa del 174 al 396 (Piedra), 170 (Cobre), 51, 171, 90,
  175, 418, 172, 397, 173 (Digital) y 417 (Nano).
- **Tipo 2: suma al atributo** lo que dice +12 (absoluto) o +16 (en tanto por uno), al objeto de +20 o al conjunto de +28.
  Atributos que cuadran con el nombre de sus eventos: 1 ataque, 3 alcance, 4 visión, 6 vida, 9 velocidad (+0,05), 26 a 33
  ritmos de recolección y 40 cambio de efecto de área (el nuevo, en +56).
- **El 38 es la rebaja de la comisión de los envíos**, sin objeto ni conjunto: solo lo usa la Ley comercial (`5051`), con 0,25, y su texto dice
  «-50% Tribute Cost». De ahí se deduce que la comisión de partida es 0,5. **El 23 suma población**: 5 en cuatro mejoras del hospital (`5086`,
  `8006`, `11062` y `14001`), y el texto de la última dice «+5 Pop Cap». El motor todavía no aplica el 23.
- **Ritmos de recolección, uno a uno** (conjunto 92, ciudadanos): 26 madera, 27 piedra, 28 oro, 29 hierro, 33 granja, y 31 y 32
  caza y forraje, siempre juntos (cuál es cuál no se sabe). Las cinco mejoras de cada recurso llevan «+15 %» en el nombre y restan
  0,15, 0,12, 0,09 a 0,10, 0,06 a 0,07 y 0,05 del tiempo. **Suposición: todas se restan del valor inicial.** Así las tres primeras
  suben el ritmo entre un 15 y un 18 % cada una, lo que dice el nombre; aplicadas una sobre otra, la tercera daría un 11 %. Las de granja (3052, 6070, 9022, 12012 y 14002) las ofrece el granero (52 y 698).
- Otros atributos vistos, sin comprobar: 36 (convertir sacerdotes) y 37 (convertir edificios), sobre el conjunto 95, y 41 (recarga
  del sacerdote).
- **Tipo 8: habilita** la tecnología de +40. **Tipo 9: la retira. Tipo 19: convierte** el objeto de +20 en el de +24. Una mejora
  de clase (tipo 7 del árbol) hace las tres cosas: pone la unidad nueva, quita la vieja y convierte las que ya existen.
- **Tipo 22: convierte el edificio que se ha llenado.** Solo lo usan los eventos de `1307` (43 → 35), `1308` (35 → 41) y `1309`
  (granero, 52 → 698).
- **Torres**: las mejoras de la capital que cambian la muralla cambian también la torre: 3051 (Cobre, 47 → 461), 4061
  (461 → 462), 6051 (→ 463), 8070 (→ 464), 10053 (→ 465), 13051 (→ 466 y, además, el antiaéreo 145 → torre de misiles
  147) y, en la expansión, 15011 (466 → 765 y 147 → 768).
- `dbunitset.dat`: recuento de 4 bytes y filas de 184 con el nombre, ocho familias (`dbfamily.dat`) desde +108, ocho
  objetos desde +140 y, en +172, el conjunto que continúa la lista.

**Botones y retratos (`dbbuttons.dat`).** Recuento de 4 bytes y filas de 224 (1.309 en la base, 1.549 en la expansión):
nombre, textura (+100, `textures\nombre`, en la expansión a veces con `.sst`), +200 sin interpretar y número de fila
(+204). El campo `+296` de `dbobjects.dat` dice cuál es el botón de un objeto. Los retratos son `.sst` de 64 × 64 a 24 bits
con la fila de abajo primero.

**Efectos de área (`dbareaeffect.dat`).** Recuento de 4 bytes y filas de 188 (45 en la base, 50 en la expansión): nombre,
identificador (+100), número de fila (+104), tipo (+108; 5 = moral de ciudad, 6 = moral de héroe), conjunto de
`dbunitset.dat` al que alcanza (+120), máximo (+136) y radio en celdas del juego (+156). El campo `+752` de
`dbobjects.dat` dice qué efecto tiene un objeto: cita el número de fila (+104). +140 es la cantidad (`u32`).

- Moral de ciudad: el centro de ciudad (35) cita el efecto 4, con máximo **2**, y el Capitolio (41) el 14, con máximo
  **4**; los dos con radio **10**.
- Alcanza al conjunto «People Morale» (1 → 2 → 3 → 140 → 92): infantería, caballería, sacerdotes, ciudadanos, cañones,
  asedio y tanques. Quedan fuera barcos, submarinos, aviones, helicópteros, robots y héroes.
- **Curación (tipo 1).** El hospital (62) cita la fila 1: cantidad 2, radio 2, conjunto 54. Sus mejoras la cambian por las filas
  26 (3 y radio 3), 27 (4 y 5), 28 (5 y 7) y 29 (7 y 9). Suposición: la cantidad son puntos de vida por segundo.
- Sin interpretar: el resto de campos, el efecto «Tower Morale» (tipo 2, valor 5, sobre las torres) y las filas 10 y 11
  («Mech/Medic Healing»), que no cita ningún objeto.

**Unidades que curan.** En `dbobjects.dat`, `+848` es el conjunto al que curan: 74 («Medic Healing 1») en los médicos (665, 407,
668 y 829) y los héroes llamados «(heal)», y 56 («Cybers») en el Apolo (230). `+920`, `+924` y `+928` se toman como distancia, puntos y
segundos: 2, 2 y 1 en el médico; 2, 5 y 1 en el Apolo. Es una suposición; los puntos suben de 4 a 6 con la época del héroe.

**Proyectiles y tiro por encima.** `+220` es el objeto que se lanza al atacar: 98 la flecha, 378 la roca, 710 la bola de cañón…; 0 o
−1 en los fusiles y en el cuerpo a cuerpo. El alcance (`+132`) separa las dos cosas: el cuerpo a cuerpo llega como mucho a 1,3 y el
tiro más corto es de 2.

- El byte `+539` vale 1 en el sacerdote, la catapulta, el Coloso, la bombarda, la artillería, los morteros, el cañón de mano, el
  antiaéreo de 88 y alguna calamidad; en la expansión, también en la torre de sacerdotes. **Suposición: tira sin necesitar línea
  de tiro.** La apoyan el manual, que dice que las murallas paran los disparos y que muchas unidades tiran por encima, y la guía,
  que dice que el cañón de mano tira sobre los muros. El conjunto 134 («SKIP LINE OF FIRE CHECK», submarinos 133 y 134) hace lo mismo.
- Con esa regla y sin contar los aviones, contra un ciudadano tiran recto 156 objetos de la base y por encima 14; en la expansión, 189 y 16.
- `+538` parece marcar el proyectil que hace un arco y `+537` está en arqueros, jabalinas y asedio. Que un arco pase por encima de
  una muralla no consta en ningún sitio. `+943` (bombarderos, culebrina, balista) está sin interpretar.

**Variantes de partida (`dbgamevariant.dat`).** Recuento de 4 bytes y 3 filas de 276: identificador en +100 (5 «Scenarios», 2
«Tournament», 1 «Standard») y texto en +204. **`+208` y `+212` son la parte del coste que se paga en el primer y en el segundo
avance de época** (`f32`): 0,5 y 0,8 en Standard, 0,2 y 0,5 en Tournament, 1 y 1 en Scenarios. Son los descuentos que imprime la
guía. La base y la expansión coinciden. Tournament lleva además pares de conjunto y valor negativo (141 torres −0,5, 144 murallas
−0,7, 143 edificios −0,4), que parecen quitar vida. `+192`, `+196`, `+200`, `+216`, `+220` y `+224` están sin interpretar.

**Reservas iniciales (`dbstartingresources.dat`).** Recuento de 4 bytes y 6 filas de 132: identificador en +100, orden en +104, texto
en +108 y cinco cantidades (`u32`) desde +112. Que sean comida, madera, piedra, oro y hierro es el orden de los tipos de recurso;
lo apoya que la fila de defensa solo cambie la tercera, la piedra de las torres.

| +100 | Nombre | Comida | Madera | Piedra | Oro | Hierro |
|---|---|---|---|---|---|---|
| 1 | Standard Low | 500 | 400 | 630 | 0 | 0 |
| 2 | Standard High | 800 | 750 | 800 | 100 | 100 |
| 3 | Tournament Low | 200 | 175 | 210 | 0 | 0 |
| 7 | Tournament Defensive | 200 | 175 | 500 | 0 | 0 |
| 4 | Deathmatch | 15000 | 15000 | 5000 | 10000 | 10000 |

**Comportamiento del rival (`dbcpbehavior.dat`).** 124 filas de 56 bytes; el número de fila (+4) más 28000 es el identificador del
texto de `Language.dll` que la nombra. Filas legibles: 1, primer ataque entre los minutos 20 y 40; 3, ciudadanos, el 45 % de la
población; 6, un ataque cada 14 a 17 minutos; **28, una época cada 50 a 70 minutos**; 29, eso mismo al 150 % en fácil y al 75 % en
difícil; 41, un granero por cada 5 unidades y 16 como mucho; 99, de asentamiento a centro, 5 minutos; 100, de centro a capitolio,
60 minutos. El motor solo toma de aquí el 45 %, en `src/plan-ia.c`.

**Maravillas.** En `dbobjects.dat`, **+844** es el poder: 1 Babilonia, 2 Ishtar, 3 Faro, 4 Coliseo, 5 Biblioteca y 6 Zeus; **+848**, el conjunto de
`dbunitset.dat` al que afecta (Zeus 54, Ishtar 101). La estación orbital (799) no lo usa: da moral con la fila 48 de `dbareaeffect.dat` (+3, radio −1, que se toma
como todo el mapa, conjunto 154, las naves). Las que se construyen son 58, 59, 245, 266, 275, 658 y 799, con filas de tipo 4 en el árbol; 270 y 764 son
solo de escenario (byte +245 del árbol a 1). Vida 3500.

**Héroes** (familia 8), una cadena de una mejora por época desde el Cobre (en la 12 no cambian: su mejora es de la 13). Los guerreros citan en `+752` la fila 6 de `dbareaeffect.dat` (tipo 6: +2, radio 7, conjunto 1). Los estrategas curan
(`+920`, `+924`, `+928`) y lanzan las filas 20 a 22 de `dbcalamity.dat`.

**Sacerdote (1), sin implementar.** 50 comida + 125 oro, 45000. `+132` vale 4, `+140` 25, `+224` 47, `+904` 100, `+908` 4 y `+916` 4000.
No se ha encontrado cuánto tarda en convertir ni con qué probabilidad, y sin eso no hay regla que escribir.

El límite de unidades del mapa se elige al crear la partida entre 100, 250, 500 y 800
(`WONLobby Resources/_LobbyResource.cfg`); no se ha localizado cuál viene puesto.

La vida de los edificios sube así un 50 % de la inicial con cada una de tres mejoras de la universidad (60): «Pully» (época
IV), «Concrete» (VIII) y «Building Codes» (XII); la del ciudadano, un 70 % con cuatro mejoras del hospital (62) y un 100 % con
otras dos. Reproduce los valores impresos en la guía (edificios × 1,5, × 2 y × 2,5; ciudadano 65, 110, 155…, con redondeo).

`dbtechtree.dat` contiene un bloque por época (14 en el juego base, 15 en la expansión). Cada bloque empieza con un
`u32` (número de filas − 1), le sigue la fila de la época (la primera del bloque) y después las filas de tecnología de
esa época. Cada fila mide **268 bytes en el juego base y 272 en la expansión**; las filas con nombre vacío son huecos
de numeración y se descartan. Se leen 666 nodos en 14 grupos con el juego base y 793 en 15 con la expansión. Los
índices de época coinciden con los de `dbobjects.dat`: 0 Prehistoria (Paleo), 1 Piedra, 2 Cobre, 3 Bronce, 4 Alta Edad
Media, 5 Edad Media, 6 Renacimiento, 7 Imperial, 8 Industrial, 9 Atómica I, 10 Atómica II, 11 Atómica Moderna,
12 Digital y 13 Nano; la expansión añade 14 Espacial.

Disposición medida de la fila (desplazamiento en bytes; todo son enteros de 32 bits salvo donde se indica):

| Desplazamiento | Campo |
|---|---|
| 0..99 | nombre (latin-1, terminado en 0 si cabe) |
| 100 | número de secuencia |
| 104 | ID de tecnología (en las filas de época, el índice 0..n−1; el resto empieza en 1000) |
| 108 / 112 | época inicial / época final, **las dos incluidas** (ver debajo de la tabla) |
| 116 | evento (índice en `dbevents.dat`; −1 si no hay) |
| 120 | desconocido (0, o −1 en muchos edificios) |
| 124 / 128 / 136 / 144 / 148 | coste en madera, piedra, oro, hierro y comida (+132 y +140 sin usar) |
| 152 | tiempo de construcción o investigación (valor bruto) |
| 156 / 160 | tecnología y poder prerequisito (0 o −1 si no hay) |
| 172 | ID de objeto en `dbobjects.dat` (−1 o 0 si no hay) |
| 176 | índice de botón en `dbbuttons.dat` |
| 180 | banderas de objeto (bit 0 = «es objeto») |
| 184 | ID de texto/idioma |
| 188 | tipo de tecnología: 0 mejora, 1 objeto, 2 época, 3 reemplazo, 4 maravilla, 5 calamidad, 6 muralla, 7 mejora de clase, 9 mejora de objeto |
| 192 | 4 en las filas de época, 0 en el resto |
| 204 | calamidad (índice en `dbcalamity.dat`; 0 si no hay) |
| 208 | atajo (índice en `dbuihotkey.dat`; −1 si no hay) |
| 228..240 | cuatro flotantes (1,0 por defecto; factores de coste sin interpretar) |
| 244 | cuatro bytes de banderas (bit 0 investigable en los disparadores del editor, bit 1 solo en escenarios) |

A partir de aquí la expansión desplaza todo 4 bytes (fila de 272):

| Campo | Base | Expansión |
|---|---|---|
| número de época (1..n, solo filas de época) | +248 | +252 |
| edificios para avanzar de época (2 en las de época) | +252 | +256 |
| ID inicial del rango de la época (1000·k) | +256 | +260 |
| copia del último constructor | +260 | +264 |
| número de constructores | +264 | +268 |
| lista de IDs de objeto que construyen o investigan la fila | +268 | +272 |

**La época final cuenta.** Hay filas con la misma época inicial y final (el cañón de bronce 142, el coracero imperial 312, el
dragón 2 con sus mejoras o el Leopard 392): si la final no contase, nunca existirían. En contra solo hay una fila de relleno
(11014, «PLACEHOLDER», 10 a 9). No está contrastado con una partida original.

La lista de constructores es la que dice qué edificio ofrece cada cosa: las épocas se avanzan en Town Center (35) o
Capitol (41), la granja la construyen Citizen (32) y Female Citizen (480), y el clubman (20) sale de Barracks (34).
Cada fila se comprueba antes de leerla (la fila completa y su lista de constructores tienen que caber en el
archivo): un `dbtechtree.dat` mal formado se rechaza sin leer fuera del búfer. Hay dos lectores: `src/economy.c` usa
los intervalos de época para la disponibilidad, y `src/techtree.c` (`include/ee/techtree.h`) lee la fila completa
(costes, tiempo, tipo, prerequisitos, constructores) para la escaramuza. Comprobaciones reales:

- Citizen (ID 32) está habilitado de I a XIV; Female Citizen (ID 480) tiene las mismas tasas base.
- Farm (ID 42, comida) empieza en Cobre, época III.
- Barcos pesqueros: ID 108 desde Piedra (II), 109 desde Bronce (IV), 365 desde Imperial (VIII), 211 desde Atómica
  WWII (XI) y 332 desde Digital (XIII).
- Engineer (ID 27) tiene tasas de hierro y granja entre las épocas X y XI.
- Fish (ID 315) contiene comida; el prototipo solo permite recolectarlo con los IDs de barco pesquero anteriores.

`ee_economy_can_gather()` exige que el recolector esté habilitado en la época actual, que tenga tasa para el método
de recolección y que la fuente tenga cantidad y tipo válidos. Los campos `farm`, `forage` y `hunt` se seleccionan
según la fuente: farm ID 42, forage bush ID 55, Fish ID 315 y animales terrestres. Citizen ID32 no pesca; los barcos
con tasa `hunt` (IDs y épocas anteriores) pueden recolectar Fish. En `ee-play` la época se cambia manualmente con
RePag/AvPag; todavía no se investigan tecnologías ni se cobran recursos por avanzar. Los mensajes del motor usan
ASCII, así que las épocas IX, X y XI se imprimen como «Atomica I», «Atomica II» y «Atomica Moderna». Las cuatro unidades azules
usan tasas de Citizen; aún no se cargan reservas iniciales ni se entrena a los otros recolectores.

**Los ritmos de recolección son milisegundos por unidad**, no unidades por segundo: menos es mejor. Medido por dos vías
independientes: los efectos «Hand Axe Researched (+15% Wood)», «Metal Working Researched (+15% Gold)» y parecidos restan un
15 % al ritmo del ciudadano, y la guía dice que la caza rinde un 30 % más que la granja, que es 4600 / 3500. Los barcos
pesqueros van de 3200 (Piedra) a 1830 (Digital). Un ciudadano saca, por tanto, una unidad de oro o hierro cada 6 s, de
piedra cada 10,5, de madera cada 4,4, de granja cada 4,6, de forraje cada 5,2 y de caza cada 3,5. Orden de los campos
desde `+308`: hierro, granja, oro, piedra, madera, caza o pesca y forraje; `+304` (1000 en el ciudadano) no se conoce.

**Poblar edificios (`+824`, `+828`, `+832` y `+864`).** Cuántos ciudadanos caben (`u32`), con cuántos empieza (`u32`), la
mejora del árbol que lanza al llenarse y lo que suma cada uno a lo que se descarga (flotante). Asentamiento 5, 0, `1307` y
0,05; centro de ciudad 15, 5, `1308` y 0,025; capitolio 50, 15, ninguna y 0,015; granero 8, 0, `1309` y 0,03. Cuadra con la
regla: con 5 dentro el asentamiento pasa a centro de ciudad y con 15 en total, a capitolio. Suposición: que `+864` se
multiplique por los de dentro y que al mejorar no se pierda lo que daba lleno el edificio anterior. En el granero, 8 × 0,03 da
un 24 %, y la guía dice 20 %.

**Granjas y graneros.** La granja (42) es a la vez un edificio y una fuente de comida: 300000, huella 2, 100 de vida, 50 madera, 30000
de tiempo, épocas 2 a 14. El granero (52) mide 2, cuesta 125 madera y tarda 30000; lleno pasa al 698, que ya empieza con sus 8
ciudadanos. En la expansión, la «Robotic Farm» (826) no tiene recurso y la 42 sigue sirviendo.

- **Dónde van.** En 55 escenarios hay 169 graneros y 901 granjas. 687 de ellas están justo en uno de los ocho huecos que rodean un
  granero, a (±2, 0), (0, ±2) o (±2, ±2) celdas del marco del juego, repartidas por igual (de 77 a 99 en cada uno). Lo más
  frecuente es que un granero tenga las ocho. 64 son de jugadores sin granero: no es obligatorio tenerlo.
- **Un ciudadano por granja, ocho parcelas por granero y que no se agoten** lo dice el manual; ningún campo de los datos lo dice.
- El conjunto 76 se llama «Units that aren't evicted» y son los objetos 366, 42 y 359: la granja no echa a las unidades de
  encima, así que se puede pisar. Su familia (3) es la de los demás edificios y no la distingue: el motor lo decide por el objeto.

**Capacidad (`+780`, flotante).** 15 en el ciudadano, 20 en los barcos pesqueros, 15 en el aeropuerto y los portaaviones (los
quince aviones que caben) y 0 en casi todo lo demás. Se usa como la carga del recolector; no hay una medición del
juego en marcha que lo confirme.

**Puerto y barcos.** El puerto (36) mide 2 celdas de lado. En los 63 escenarios hay 234: 228 tienen todas sus celdas en el agua y 230,
tierra en alguna de las que los rodean. Los bancos de peces (315) son objetos de escenario con 450 de comida y propietario neutral;
hay 330. Las plazas de los transportes: 313 y 110, 10; 111, 12; 112, 113 y 114, 14. Sus mejoras son `3081`, `4109`, `8081`, `10027` y
`13096`. Familias: fragatas 9, acorazados 21 y galeras 47. No hay ningún objeto mercante ni nada que hable de rutas: el del motor
reutiliza el transporte 110 sin plazas y los modelos de dos barcos de escenario, el 251 y el 611.

También tienen plazas en `+432` los helicópteros 376 (Chinook, `12004`) y 3 (Pegasus, `13203`), 10 cada uno; la fortaleza 672 (`3072`), 40;
el teletransportador 787 (`15026`, solo en la expansión), 15; y las torres de asedio 103 y 308, 8 y 12 (sin hacer). El teletransportador lleva
100 en `+904` y 2 en `+908`, los campos del poder y su recarga. El evento 662 de la mejora `15036` (granero) convierte la granja 42 en la 826 con
un efecto de tipo 19 y no retira la fila de la 42.

**Astillero y portaaviones.** Astillero (65): 225 de madera, 45 s, desde la Atómica I, huella 2, y lo levantan 32 y 480. Submarinos (familia
7): 250, 131 y 132, de 190 de madera y 190 de hierro y 80 s; los nucleares, 133 y 134, de 600 de oro y 600 de hierro. Portaaviones
(familia 50): 126 y 127, de 300 de madera y 300 de oro, población 2 y 6000 y 8000 de vida; la mejora `13055` cambia uno por otro. Sus
aviones, 85, 80 y 680, de 60 de oro y 60 de hierro y 25 s, solo los construyen ellos, igual que las mejoras `12025` y `13016`. En `+432`
el portaaviones y el aeropuerto llevan 15, lo mismo que en `+780`: ahí son aviones, no pasajeros. Los Sea King (290 y 51) los dan el
astillero y el aeropuerto.

**Muelle espacial y naves.** Solo en la expansión, todo en la época Espacial. Muelle (728): 500 de madera, 50 s, huella 2, 6000 de vida, lo
levantan 32 y 480 y cura con la fila 45 (30 por segundo a 9 celdas). Construye la nave capital (730, 500 de oro y 500 de hierro, 60 s), el
portaaviones (755, 45 s), el transporte (756, 40 s) y la corbeta (757, 35 s), los tres de 200 de oro y 200 de hierro. El portaaviones construye
el caza (758, 175 y 175, 25 s), que vuela como los helicópteros (sin tiempo de vuelo). Plazas en `+432`: 30 el transporte y 15 el portaaviones.
Familias: 56 las naves, 58 la corbeta, 57 el caza (y el satélite 735) y 59 la torreta (770: 100 de oro y 200 de hierro, 75 s, 425 de
ataque a 9 celdas). El 828 (`Capital Ship Yamato`) no lo construye nadie.

**Misil de los nucleares.** 133: 800 de ataque; 134: 1000. Alcance 24 celdas, radio 1, un disparo cada 15 s, proyectil 231, 120 s de
construcción. La tecnología `12017` da el 133 y la `14041` lo cambia por el 134. Los multiplicadores de familia dan el 100 % en tierra,
el 50 % contra murallas y 0 contra barcos, submarinos y aviones. `+816` se usa como distancia a la que se descubre a quien se oculta, y
`+436` como permiso para atacar un punto: las dos lecturas son **suposiciones**. No se ha encontrado coste por disparo.

`--rate-scale K` acelera o frena la recolección: 1000 es el ritmo del juego y 2000, el doble. El tipo de recurso
0 (por ejemplo, `Res - Oil`) no está implementado como recurso recolectable.

La escaramuza de `ee-play` (`--escaramuza`) usa IDs reales de `dbobjects.dat` —ciudadano 32, capital 41 y las unidades de
tierra que el árbol da a cada edificio— y, cuando el árbol tecnológico se carga, los datos reales de
`dbtechtree.dat`: coste de cada unidad y edificio, tiempo de entrenamiento y de obra, coste de avanzar de época,
disponibilidad por época y lista de constructores (qué edificio entrena cada unidad o levanta cada edificio). Sin
árbol, la partida se queda con los valores provisionales de la tabla de reglas. El tiempo bruto se convierte a
segundos dividiendo por 1000 (`EE_SK_TECH_TIME_MS`): son milisegundos, porque la guía imprime 30 s para el granero y la granja, 35
para la casa y 110 para el hospital, que es el valor bruto entre 1000. Los prerrequisitos de investigación (`requires_tech`) **sí** se aplican: hay investigación jugable
(ver el apartado siguiente). La vida, el ataque, la cadencia, el alcance y los
multiplicadores también son los de los datos. Sigue siendo provisional y no procede de los archivos del juego: la escala
de la velocidad (6 celdas por segundo para el valor 1), el límite de unidades por defecto, las reservas iniciales y la ración de la
capital. `dbstartingresources.dat` lo lee `ee_reservas_carga()`: en el menú se puede empezar con cuatro de sus filas.

Filas medidas de los objetos que usa la escaramuza (juego base; la expansión coincide en estos objetos):

| Objeto | ID de tecnología | Coste | Tiempo bruto | Épocas | Constructores |
|---|---|---|---|---|---|
| Citizen (32) | 1074 | 50 comida | 28000 | 0..14 | 35, 41, 721 |
| Clubman (20) | 1073 | 30 comida + 30 hierro | 32000 | 0..6 | 34, 530 |
| Spearman (24) | 2024 | 30 comida + 30 hierro | 32000 | 1..8 | 34, 530 |
| Slinger (207) | 2009 | 30 madera + 30 oro | 38000 | 1..6 | 54 |
| Simple Bowman (10) | 3018 | 40 madera + 30 oro | 38000 | 2..6 | 54 |
| Short Sword (22) | 4023 | 30 comida + 30 hierro | 32000 | 3..6 | 34, 530 |
| Javelin (296) | 4002 | 40 madera + 30 oro | 38000 | 3..5 | 54 |
| Composite Bow (15) | 5031 | 40 madera + 30 oro | 38000 | 4..6 | 54 |
| LongSword (23) | 6016 | 30 comida + 30 hierro | 32000 | 5..6 | 34, 530 |
| Bronze Cavalry (137) | 4036 | 60 comida + 60 oro | 43000 | 3..6 | 64 |
| Capitol (41) | 1053 | 100 madera | 45000 | 0..14 | 32, 480 |
| House (37) | 1069 | 50 madera + 40 piedra | 35000 | 0..14 | 32, 480 |
| Barracks (34) | 1071 | 225 madera | 45000 | 0..14 | 32, 480 |
| Tower - Stone (47) | 1007 | 175 piedra | 150000 | 0..14 | 32, 480 |
| Archery Range (54) | 2054 | 225 madera | 45000 | 1..6 | 32, 480 |
| Stable (64) | 3014 | 225 madera | 45000 | 2..8 | 32, 480 |
| Farm (42) | 3016 | 50 madera | 30000 | 2..14 | 32, 480 |

Coste de avanzar a cada época (fila de la época de destino): Piedra 850 comida; Cobre 750 comida + 400 oro + 400
hierro; Bronce 1000 + 500 + 500; Alta Edad Media 1200 + 625 + 625; Edad Media 1450 + 725 + 725; Renacimiento 1650 +
825 + 825; Imperial 1750 + 850 + 850; Industrial 1800 + 900 + 900; Atómica I 2200 + 1100 + 1100; Atómica II 2250 +
1150 + 1150; Atómica Moderna 2350 + 1175 + 1175; Digital 2675 + 1350 + 1350; Nano 2700 + 1375 + 1375. Los tiempos
brutos van de 125000 (Piedra) a 185000 (Nano), 5000 más en cada una; en la expansión, el Espacio pide 3000 + 1500 + 1500 y 190000.

**Qué más pide avanzar.** Las filas de época de los dos juegos (13 que se pueden alcanzar en la base y 14 en la expansión) tienen los
constructores 35 y 41 y **2 en «edificios para avanzar»**.

- El manual dice que no cuentan casas, graneros, murallas ni torres. En los datos no hay ningún byte que separe esos edificios.
- No pueden ser «edificios que empiezan en esa época»: en las épocas 4, 6, 8 y 11 no empieza ninguno que se use en la partida.
- **Suposición: dos nuevos en cada época.** La partida guiada pide «otros dos» para la siguiente. También es suposición que las
  granjas no cuenten y que, si cae el edificio a medio avance, se devuelva todo lo pagado.
- El manual dice que el avance va en la cola del centro o el capitolio, por delante de lo demás, y que se puede cancelar.

Estas reglas, las de granjas, tiros y el plan del rival están en `src/reglas-epoca.c`, `src/granjas.c`, `src/tiro.c` y
`src/plan-ia.c`. La partida las usa (`src/skirmish.c`) y `build/ee-reglas data.ssa` las comprueba sueltas, sin ventana. Mientras
avanza, el edificio sigue entrenando: aquí el avance no ocupa la cola, que es común a todo el equipo.

#### Investigación

Las filas de tipo 0 (mejora de civilización), 3 (reemplazo), 7 (mejora de clase) y 9 (mejora de guarnición) son
tecnologías de investigación. En el juego base hay 96 de tipo 0, 145 de tipo 7 y 3 de tipo 9 (ninguna de tipo 3); los
efectos de cada una están en `dbevents.dat` y `dbeffects.dat`, a los que lleva el campo de evento de la fila (+116); el motor
los lee y aplica los de vida, ataque, velocidad, conversión y área de curación. Además está el **desbloqueo**: una fila de objeto cuyo campo de tecnología
prerrequisito (+156) apunta a una tecnología investigada deja de estar bloqueada. La escaramuza encola tecnologías,
cobra su coste, espera su tiempo y desbloquea lo que dependa de ellas.

Solo se ofrecen las tecnologías que el motor sabe aplicar: las que desbloquean un objeto de su tabla de reglas,
directamente o como requisito de otra (cadena de hasta 6 niveles), las que sustituyen una unidad o una torre por la
siguiente, las de vida y curación del hospital y la universidad y las 27 de recolección. Las de las primeras épocas:

| Tecnología | ID | Coste | Tiempo bruto | Épocas | Edificio que la ofrece | Prerrequisito | Desbloquea |
|---|---|---|---|---|---|---|---|
| Simple Bowman Research | 3060 | 25 madera + 25 oro | 50000 | 2..6 | 54 (Archery Range) | — | Arquero (10) |
| Maceman Upgrade | 3080 | 40 comida + 40 hierro | 40000 | 2..6 | 34 (Barracks), 530 | — | ninguna de la lista (requisito de 4081) |
| ShortSword Upgrade | 4081 | 55 comida + 55 hierro | 40000 | 3..6 | 34, 530 | 3080 | Espada corta (22) |
| Composite Bow Upgrade | 5080 | 65 madera + 65 oro | 50000 | 4..6 | 54 | 3060 | Arco compuesto (15) |
| LongSword Upgrade | 6081 | 80 comida + 80 hierro | 40000 | 5..6 | 34, 530 | 4081 | Espada larga (23) |

El edificio 530 también aparece en la lista de constructores de la infantería, pero no está en la tabla de reglas de la
escaramuza. La tecnología 3080 se ofrece aunque no desbloquee nada de la lista: sin ella no se puede investigar la 4081.
La regla es que un objeto está disponible si su época está en el intervalo de la fila **y** su prerrequisito ya está
investigado; sin investigar, el arquero, la espada corta, el arco compuesto y la espada larga no se pueden encolar
aunque haya edificio y recursos. Si el edificio que ofrece una tecnología desaparece mientras se investiga, se
devuelve el coste y se saca de la cola, igual que con las unidades.

### Mejoras por puntos (`dbupgrade.dat`)

Contador `u32` y filas de 240 bytes: 69 en el juego base y 76 en la expansión, que añade las de las clases nuevas y
conserva las demás. La lee `src/mejoras.c`.

| Posición | Tipo | Significado | Cómo se sabe |
|---|---|---|---|
| +0 | texto, 100 bytes | Nombre de la clase («Swordsman»…) | Leído |
| +100, +104, +108, +112 | `float` | Parte que sube cada mejora de ataque, vida, velocidad y alcance | Por correlación: todos los objetos con parte de vida, velocidad o alcance tienen esa estadística; no se ha comprobado contra el juego original |
| +116 a +132 | 5 `float` | Lo mismo para la armadura de choque, flecha, punzante, bala y láser | Suposición por el orden, que es el de `dbobjects.dat` |
| +140 | `float` | Lo mismo para el combustible: el tiempo de vuelo | Por correlación: vale 0,15 en todos los aviones con tiempo de vuelo que se mejoran, 33 en la base y 37 en la expansión, sin excepciones. También lo tienen dos helicópteros, los robots y las naves espaciales, que no tienen tiempo de vuelo; ahí no se usa. No se ha comprobado contra el juego original |
| +136, +148 | `float` | Sin identificar. +148 sale casi solo en objetos con área de explosión | — |
| +144 | `float` | 0 en todas las filas | Medido |
| +156 a +188 | 9 `float` | Uno por cada estadística, 56 bytes después; de 0,25 a 2,5, más bajo en las armaduras | Que sea el factor del precio es una suposición; no se usa |
| +216 | `u32` | 2 en casi todas, 1 en las torres y 0 en los edificios. Sin identificar | — |
| +224 | `u32` | Número de la propia fila | Coincide en todas, en los dos juegos |
| +232 | `u32` | De 1 a 15: parece la época | Suposición |

En `dbobjects.dat`, **+568** (`u32`) es la fila de cada objeto, o 0 si no se mejora: ciudadanos, médicos, héroes y animales.

Casi todas las partes valen 0,15 y la velocidad, 0,10. Excepciones: contra flecha, 0,40 en los espadachines y 0,25 en la caballería
de espada; contra bala, 0,40 en esa caballería y 0,30 en los lanceros a caballo; 0,08 contra bala y láser en los tanques.

El manual dice que la armadura gasta un punto y lo demás, dos. **No hay ninguna columna con esos números**: queda sin
confirmar. Hay armaduras con parte y sin valor en el objeto; el motor no deja mejorarlas, porque no subirían nada.

### Civilizaciones (`.civ`, `dbcivilization.dat`, `dbcivpowers.dat`, `dbpremadecivs.dat`)

La disposición completa está en la cabecera de `include/ee/civ.h`. Medido en los dos juegos:

- **`.civ`**: longitud del nombre, nombre, cuántas bonificaciones y un `u32` por cada una (`fila * 64 + columna`). Los 21 del juego
  base y los 23 de la expansión, leídos y vueltos a escribir, dan los mismos bytes. No van ordenados: el poder suele ser el último,
  pero no en Inglaterra ni en España.
- **+112 de `dbcivilization.dat`** (`u32`): lo que se encarecen, en puntos, las demás bonificaciones de la categoría por cada una que
  ya se tiene. Vale 0 en la general, 6 en economía y de 2 a 5 en las demás. Coincide con la guía oficial de *The Art of Conquest*
  (páginas 164 a 174), igual que los costes de partida.
- **Coste total**: 100 puntos es el presupuesto que da la guía. Con el encarecimiento, las del juego base suman entre 92 y 112. En la
  expansión van de 92 a 132 sin contar el poder y de 108 a 137 con él: las del juego no se ciñen al presupuesto. El
  constructor da 135 puntos y dos poderes: es una regla propia. Un `.civ` con dos lleva dos códigos de esa fila; sin comprobar en el original.
- **Coste de los poderes** (+108 de `dbcivpowers.dat`): de 5 a 30 puntos. Varios no coinciden con los de la guía (Flechas ardientes: 25
  en los datos y 15 en la guía). El motor usa los datos.
- **Qué cita cada poder** en `dbcivpowers.dat`: +112, un conjunto de `dbunitset.dat` (camuflaje, 162; seguro, 81, que está vacío; flechas, 83); +116, la fila de
  `dbtechtree.dat` que lo pone en marcha, o `0xffffffff`; +132 (`float`), su cifra: 50 en exploración y 0,1 en seguro, 0 en los demás. Lo que
  hace el motor con ellos está en [CIVILIZACIONES.md](CIVILIZACIONES.md).
- **Textos de `Language.dll`** (recursos `RT_STRING`, los lee `src/textos.c`): nombre y épocas de cada civilización, `29716 + columna`
  para las bonificaciones y `32912 + número` para explicar cada poder. La copia medida está en inglés.

**Sin comprobar:** la guía da a los poderes un encarecimiento de 15, lo que apunta a que el original deja elegir varios. No hay ninguna
columna con ese número y ninguna civilización del juego trae dos. Tampoco se ha comparado el constructor con el juego en marcha.

### Base de gráficos (`dbgraphics.dat`)

`db/dbgraphics.dat` enlaza cada gráfico con su modelo y sus texturas. Mide 803.195 bytes y declara 858 registros en
el juego base; 936.188 bytes y 991 registros en Art of Conquest. **No son filas de tamaño fijo**: los registros son de
longitud variable y van en orden de ID creciente (858 × 936 es solo la media, y el índice de fila no es el ID).

Disposición medida de cada registro:

- `<u32> nombre` — cadena con prefijo de longitud (bytes imprimibles, sin NUL).
- Hueco opcional de ceros, de hasta 256 bytes.
- **Área** de cadenas de modelo y textura: uno o varios pares, en cualquier orden. Las de sombra empiezan por
  `textures\sha_`. Las rutas llevan barras invertidas y **los modelos nunca llevan extensión** (752 cadenas medidas
  en la base y 889 en AoC); en AoC las texturas sí llevan `.sst`.
- **Región** de ceros y entradas de modelo o textura con prefijo: texturas de muerte y, si no estaba en el área, la
  de sombra. Mide 116 bytes más la suma de las longitudes de las cadenas de muerte.
- **Campo de 100 bytes** que empieza por el nombre y un NUL.
- Bloque numérico `u32 A`, `u32 ID`, `u32 X`, con X ∈ {0, 1}. El ID está en +4 del bloque y es el que usa
  `dbobjects.dat` en su campo de gráfico (+300).

El lector (`src/graphics.c`, `ee_graphics_load()`) aplica esa regla: ancla el barrido en el nombre, valida la región
como solo ceros y entradas `models\`/`textures\`, exige que el campo de 100 bytes empiece por el nombre, que el ID sea
menor que el recuento y estrictamente creciente, y que X ≤ 1. Se conservan el primer modelo y la primera textura no
de sombra del área; la textura de sombra se lee pero no se usa. Resultado con los archivos reales:

| Archivo | Recuento declarado | Registros leídos | Con modelo | Con textura | Con sombra |
|---|---:|---:|---:|---:|---:|
| Juego base | 858 | 825 | 729 | 762 | 732 |
| Art of Conquest | 991 | 945 | 844 | 883 | 832 |

Cobertura frente a los `graphic_id` de `dbobjects.dat`: 557 de 561 con modelo en la base y 657 de 663 en AoC. Sin
registro en la base: 704 (`x Roads- Modern`) y 849 (`Anti Matter Storm`); sin modelo: 207 (`x Fortress ME`) y 776
(`x Axeman ME`); en AoC se añaden 902 y 944.

IDs de las palmeras medidos en la base: 25 → `amb_palm05`, 26 → `amb_palm06`, 455 → `amb_palm01`, 456 → `amb_palm02`,
457 → `amb_palm03`, 624 → `amb_palm04`, 631 → «Tree 28 (Palm)» (`amb_palm05`, textura `amb_palm05T`) y 636 →
«Tree 29 (Palm)» (`amb_palm06`, textura `amb_palm06T`).

**Texturas fuera del área.** El gráfico 592 («Programmer  Farm», el de la granja) no trae textura junto al modelo `fx_dummy_farm`, sino en los huecos
siguientes: `textures\Farm01` (ocho surcos vistos desde arriba, con transparencia) y `textures\Stalk01` (trigo de pie).

**La textura que cita `dbgraphics.dat` manda sobre el nombre del nodo del `.cem`.** Medido: el nodo del Capitolio
(`bld_capital_02.cem`) cita `bld_towncenter_02AT`, que no existe en el archivo, mientras que el gráfico cita
`textures\bld_towncenter_02T`, que sí existe. Solo se usa el nombre del nodo cuando el gráfico no trae textura.

**Los modelos vienen normalizados a una unidad de modelo.** Medido: el ciudadano mide 0,98 de alto (radio 0,586), el
Capitolio 1,5 × 1,5 × 0,68 y una palmera 0,93 de alto; todos traen 10 niveles de detalle ordenados de más a menos
triángulos (el ciudadano pasa de 214 a 20) y algunos tienen varios nodos con malla (por ejemplo `amb_fishies.cem`,
con 10 bloques). `ee-play` aplica a todos el mismo factor de mundo, el que lleva al ciudadano a 1,8 celdas de alto
(1,839 celdas por unidad de modelo). La proporción real entre edificios y unidades no está medida: el juego podría
aplicar una escala por objeto que aquí no se lee, así que el Capitolio se ve del tamaño de un ciudadano y medio.

Sin hacer: sombras con las texturas `sha_` (muchas son genéricas; se calculan de la malla en `src/sombras.c`), escala por objeto y mipmaps.

### Bases de sonido

`dbsounds.dat`, `dbambientsounds.dat`, `dbmusic.dat`, las columnas de sonido de `dbobjects.dat`, `dbgraphics.dat`,
`dbeffects.dat` y `dbcalamity.dat`, y los `.wav`: medidos en [SONIDO.md](SONIDO.md).

## Pendiente de analizar

- `.scn` (escenarios: bloques distintos del terreno y del mundo), `.dat` (bases de datos),
  `.tai` y `.scc`.
- Del bloque mundo: dónde están los ajustes de la IA, las casillas «victoria permitida» y «compartir la vista» y la cámara
  inicial; y la segunda marca de cada tecnología del estado inicial.
- Del guion: el identificador de cada variable de la IA, dos estados de los objetos (1006 y 15001) y parte de los 20
  bytes finales de cada efecto. Los efectos gráficos son filas de `dbgfxeffects.dat`.
- Del bloque de terreno: la posición de los registros de 5 bytes que siguen a
  los tipos y qué transiciones entre tipos dibuja el juego.
- El uso de `db/dbterraingraytextures.dat`.
- La mezcla exacta del color de jugador con la textura.
