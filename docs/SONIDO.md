# Sonido: tablas, ficheros y qué suena

Las tablas y los `.wav` los leen `src/sonidos.c` (`include/ee/sonidos.h`) y la
herramienta `tools/ee-sonidos.c`. Los desplazamientos son en bytes; los enteros, de 32 bits; `f32` es un flotante.

Cada dato lleva su grado de certeza:

- **COMPROBADO**: se cumple en todas las filas de los dos juegos, o los nombres de los datos lo dicen sin ambigüedad.
- **SUPOSICIÓN**: encaja con los valores, pero ningún dato lo confirma.
- **DESCONOCIDO**: solo se sabe que está ahí.

## Resumen

- **Un sonido se cita por su número de fila en `dbsounds.dat`, no por su identificador** (COMPROBADO). Las 2.910 citas del
  juego base y las 3.472 de la expansión caen en filas con sonido; leídas como identificador, fallan entre un 26 % y un
  75 % en las columnas de `dbobjects.dat`. 0 y −1 son «sin sonido».
- `dbobjects.dat` da las voces: creado, orden, selección y muerte.
- `dbgraphics.dat` da los sonidos de las animaciones: ataque, movimiento y trabajos, **con el fotograma en que suenan**.
- Los 880 `.wav` son PCM. No hace falta ningún descompresor para los efectos.

## `dbsounds.dat`

Recuento `u32` y filas de longitud variable: 965 en la base (753 con sonido) y 1.087 en la expansión (872). Las 753 de la base
son iguales en la expansión, que solo añade 119. Las filas ocupan el fichero exacto.

| Desplazamiento | Campo | Certeza |
|---|---|---|
| 0 | longitud de la ruta (`u32`) y la ruta, `sounds\x.wav`, sin NUL | COMPROBADO |
| ruta + 0 | nombre, 100 bytes | COMPROBADO |
| ruta + 100 | identificador propio; ninguna tabla cita por él | COMPROBADO |
| ruta + 104 | número de fila; −1 en las vacías | COMPROBADO |
| ruta + 108 | 1 a 4: copias que pueden sonar a la vez. 4 en fusiles, flechas y misiles; 1 en ambiente y avisos | SUPOSICIÓN |
| ruta + 112 | categoría, de 1 a 6 (tabla de abajo). Que además ordene la prioridad es | SUPOSICIÓN |
| ruta + 116 | 20, 30, 40 o 50. 20 en avisos y creaciones, 30 en casi todo, 40 en movimiento y ambiente, 50 en la noche. No sigue al volumen | DESCONOCIDO |
| ruta + 120 | bucle: 1 en motores, hélices, lluvia, «Looping Wind» y «Sub move - Looping». En las filas vacías de la expansión hay basura a partir del segundo byte | COMPROBADO |
| ruta + 124 | volumen, de 0 a 100. Los seis pasos a pie («Walk1»…) lo tienen a 0 | SUPOSICIÓN |
| ruta + 128 | siempre 0 | DESCONOCIDO |

No hay ningún campo de distancia ni de variaciones: las variaciones son columnas distintas en las tablas que citan.

| Categoría | Base | Expansión | Qué hay |
|---|---:|---:|---|
| 1 | 12 | 14 | ambiente: viento, noche, selva, gallo |
| 2 | 9 | 11 | trabajos y pasos: talar, minar, construir, granja |
| 3 | 641 | 748 | voces, creación, interfaz |
| 4 | 36 | 41 | movimiento: motores, cascos, remos |
| 5 | 9 | 11 | explosiones y bombas |
| 6 | 46 | 47 | armas |

### Ficheros

| | Base | Expansión |
|---|---:|---:|
| Filas con ruta | 753 | 872 |
| Ficheros distintos citados | 746 | 863 |
| Filas cuyo fichero está en su `data.ssa` | 753 | 116 |
| Filas cuyo fichero está solo en el del juego base | — | 753 |
| Filas sin fichero en ninguno | 0 | 3 |
| Ficheros de `sounds/` sin fila | 15 | 14 |

La expansión **necesita el `data.ssa` del juego base**. Le faltan `sv2standingby2.wav` (fila 1012), `sbv1cohortforward.wav`
(1027) e `insurance-8.wav` (1049).

Sin fila, en la base: `booted`, `frameoff`, `frameon`, `garrison`, `inferno-8`, `outofsynch`, `overtimeperftest`, `perftest`,
`remove me`, `resending`, `searthquake`, `svolcano-8` y los tres `.mp3` (`arthurian`, `eeintro`, `siege`). En la expansión:
`cashreg-8`, `cloak_16`, `hovercraft-8`, `meteor_storm_1`, `pv2primedandprepped`, `sasv2imexplosive`, `sbv1cohort` y los siete
`.mp3` (`airraid`, `hurricane`, `jungle`, `radar`, `sinking`, `timer`, `waves`).

## Quién cita los sonidos

### `dbobjects.dat`: voces

Mismos desplazamientos en la base (filas de 1.948 bytes) y en la expansión (1.960).

| Desplazamiento | Suceso | Evidencia | Certeza |
|---|---|---|---|
| +336 | creado | `unitcreate2-8`, `planecreate-8`, `tankcreate-8`, `boatbell-8`; `Archery-8`, `Airport1`, `Stable-8` en sus edificios | COMPROBADO |
| +340, +344 | orden aceptada, dos voces | «Swordsmen forward», «Ready the cannons», «Affirmative»; en los edificios que entrenan, `rally` (punto de reunión) | COMPROBADO |
| +348, +352 | selección, dos voces | «Yes sir», «Awaiting orders», «Who can I kill»; en los edificios, el mismo que al crearse | COMPROBADO |
| +356 | muerte o destrucción | `dscream1`, `Sshipsink-8`, `Splanecrash`, `buildingblow3-8` | COMPROBADO |
| +332, +360 | no son sonidos: dos ciudadanos con 5000,0 y unos pocos objetos con un 1 | valores | COMPROBADO |

- «Comprobado» se refiere a que la columna cita sonidos de esa clase en todas las filas. Cómo elige el juego entre las dos
  voces (al azar o por turno) es DESCONOCIDO.
- **El impacto de un disparo es la «muerte» del proyectil** (SUPOSICIÓN fuerte). `+220` cita el proyectil y el `+356` de este
  da `rock-8`, `rockhit-8`, `explosion2-8`, `explosion4-8`, `explosion5-8` o `nukebomb-8`. De los 122 objetos de la base que
  atacan con proyectil, 93 tienen impacto; la flecha, no.
- El golpe cuerpo a cuerpo no tiene sonido aparte: es el del ataque.

### `dbgraphics.dat`: animaciones

El formato se lee entero y sin búsquedas: recuento y, por registro, **33 cadenas con prefijo de longitud**, el nombre en 100
bytes, tres enteros (el segundo, el identificador, igual al número de registro) y una **cola fija de 604 bytes**. Los 858
registros de la base y los 991 de la expansión consumen el fichero exacto. Es más preciso que la descripción de
[`FORMATOS.md`](FORMATOS.md), que buscaba el nombre y no leía la cola.

La cola lleva las animaciones desde +12, en bloques de 40 bytes; el de la muerte mide 48.

| En el bloque | Campo | Certeza |
|---|---|---|
| +0, +4 | primer y último fotograma del `.cem` | COMPROBADO con los rangos del ciudadano medidos a mano |
| +8 | milisegundos; por fotograma, si el paso del ciudadano (16 × 44 ms) dura 0,7 s | SUPOSICIÓN |
| +12 | casi siempre 1 | DESCONOCIDO |
| +16 | 50000 en ataques; de 400 a 13000 en las de estar quieto | DESCONOCIDO |
| +20, +24 | fotograma en que arranca cada sonido. En 400 de 401 casos de la base cae dentro del rango; en la expansión, en 439 de 440 | COMPROBADO |
| +28, +32 | sonido 1 y sonido 2 | COMPROBADO |
| +36 | cuatro bytes de marcas | DESCONOCIDO |

| Bloque | Animación | Sonidos (base) | Certeza |
|---:|---|---|---|
| 0 | ataque | 321: `Sarrow`, `Smissile1`, `Cannon5-8`, `Sword2-8`… | COMPROBADO |
| 1 | movimiento | 248: `Snewhorse-8`, `Spaddleboat`, `Stankmove2b`… | COMPROBADO |
| 2 | quieto | 12: rotores de helicóptero | COMPROBADO |
| 3 | quieto 2; en arqueros repite el ataque y en sacerdotes convierte | 34 | SUPOSICIÓN |
| 4 | muerte: solo fotogramas, sin campos de sonido | — | COMPROBADO |
| 5 | sin usar | 0 | DESCONOCIDO |
| 6 | especial: caza en ciudadanos, grito de guerra en héroes | 37 | SUPOSICIÓN |
| 7 | minería; en los sacerdotes, conversión | 16: `Smining3`, `mining2-8`, `priestcreate-8` | COMPROBADO |
| 8 | forraje | 9: `forage2-8` | COMPROBADO |
| 9 | granja | 9: `Sfarm` | COMPROBADO |
| 10 | tala | 11: `Schop2`, `woodchop-8` | COMPROBADO |
| 11 | obra | 11: `Sbuild2a`, `build-8` | COMPROBADO |
| 12 | otro paso del ciudadano, cargado o huyendo | 16: `Swalk1`…`Swalk6`, a volumen 0 | SUPOSICIÓN |
| 13 | tiene otro contenido: números bajos que no son sonidos | — | DESCONOCIDO |

**Esto es también la tabla de animaciones.** El ciudadano paleolítico (gráfico
54): andar 0–15, quieto 16–30, muerte 42–58, minar 16–29, forraje 31–41, construir 30–36. Lo medido a mano era andar 0–7
repetido en 8–15, quieto 20, arrodillado 31–41 y caída 42–58. Las cadenas 3 a 31 de cada registro llevan los modelos y texturas de
los trabajos (`men_citizenbuild_01T`, `men_citizenchop_01T`…); a qué bloque corresponde cada una queda DESCONOCIDO.

El gráfico cambia con la época, y con él los sonidos: hay que llamar a `ee_sonidos_resuelve_grafico()` con el gráfico vigente.

### `dbeffects.dat`: voces que cambian con la época

70 filas en la base y 93 en la expansión citan un sonido en +48 para el objeto de +20. El tipo de efecto (+32) dice la voz: 15 y
20, orden; 18 y 21, selección; 17, muerte. COMPROBADO por sus frases y porque las citan los eventos de época; cuál de cada pareja
es la primera voz es SUPOSICIÓN.

| Época que lo activa | Objetos |
|---|---|
| Piedra | ciudadanos 32 y 480 |
| Bronce | 1 (sacerdote), 32, 172, 216 (profeta) y 480 |
| Edad Media | 32, 172 y 480 |
| Renacimiento | 1 y 216 |
| Atómica I | 32, 172, 216 y 480 |
| Digital | 1 |
| Nano (solo expansión) | 32 y 480 |

En la expansión, el objeto 724 cambia a la vez que el 1.

### `dbcalamity.dat`

Filas de 236 bytes: +212, sonido de la calamidad (terremoto, huracán, peste, volcán, grito de guerra…); +216, segundo sonido, solo
en las dos de teletransporte. COMPROBADO.

### `dbambientsounds.dat`

Filas de 152 bytes: 23 en la base y 28 en la expansión, que añade cinco del espacio. La fila 0 está vacía.

| Desplazamiento | Campo | Certeza |
|---|---|---|
| 0 | nombre: «Day Town», «Ocean», «Forest», «Night Time», «Wolf», «Jungle Forest»… | COMPROBADO |
| +100, +104 | identificador y fila | COMPROBADO |
| +108 | sonido | COMPROBADO |
| +112, +116 | volumen mayor y menor, de 0 a 1 | SUPOSICIÓN |
| +120, +124 | tono mayor y menor: 1,15 y 0,85 | SUPOSICIÓN |
| +128 | 1 en los continuos y de 0,025 a 0,33 en animales sueltos: probabilidad o frecuencia | SUPOSICIÓN |
| +144 | 0 en los continuos y de 9 a 40 en animales sueltos: segundos entre repeticiones | SUPOSICIÓN |

**Qué activa cada ambiente es DESCONOCIDO.** No hay ninguna columna que lo cite en `dbterrain.dat` ni en `dbterraintype.dat`, ni en
los campos de `dbobjects.dat` de los árboles. Los nombres sugieren que lo decide el programa mirando lo que se ve (mar, bosque,
ciudad, noche).

### Sonidos que ninguna tabla cita

30 filas en la base y 46 en la expansión. Por el nombre las usa el programa directamente, y se pueden pedir por su fila
(SUPOSICIÓN): 134 guarnición, 349, 356, 459, 519 y 520 botones, 387 a 389 carga y descarga, 397 «Under Attack», 439 trompetas, 440
lluvia, 441 y 442 tormenta, 481 puerta, 936 reloj, 942 mensaje, 957 ataque del ordenador, 958 reloj de maravilla y 962 alarma.
No se ha encontrado de dónde salen los sonidos de los botones, tampoco en `dbuicontrols.dat`.

## `.wav`

| Codificación | Base | Expansión |
|---|---:|---:|
| PCM, 8 bits, mono, 22.050 Hz | 758 | 110 |
| PCM, 16 bits, mono, 44.100 Hz | 0 | 12 |
| **Total** | **758** | **122** |

Ninguno es ADPCM ni otra cosa. `sp_cit_shot-8.wav`, de la expansión, tiene un número impar de muestras sin el byte de relleno: lo
que sigue a los datos queda desalineado y no se debe leer. Los `.mp3` son MPEG audio sin cabecera RIFF y necesitarían un
decodificador; ninguna tabla los cita.

## Música

`dbmusic.dat`: 9 filas de 196 bytes, la primera vacía, iguales en los dos juegos.

| Desplazamiento | Campo | Certeza |
|---|---|---|
| +0, +4 | identificador y fila | COMPROBADO |
| +8 | título, 100 bytes | COMPROBADO |
| +108 | segmento, sin `.sgt`: «Shadows» usa `Shadow2.sgt`, y los otros siete coinciden con el título | COMPROBADO |
| +164, +168, +172 | 0,15–0,45, −7 a −9 y 1600–2800: relación de agudos, mezcla en dB y milisegundos de una reverberación | SUPOSICIÓN |
| +180 | 16 bytes: 0, catorce unos y 0. Con 14 épocas en la base, podrían ser las épocas en que suena | SUPOSICIÓN |

Los ocho temas valen para todas las épocas, y no hay más música en la expansión: su carpeta `Music` está vacía en la copia medida.

Los ficheros de `Data/Music` son DirectMusic (RIFF), 47 MB:

| Fichero | Forma | Qué lleva |
|---|---|---|
| `.sgt` (3 a 4 KB) | `DMSG` | cabecera, seis pistas (`DMTK`): acordes, tempo, estilo, órdenes, compás (`tims`) e instrumentos |
| `.sty` (240 a 550 KB) | `DMST` | compás y tempo, 53 a 78 patrones (`pttn`) y de 296 a 733 partes con notas y curvas |
| `.dls` (4 a 7 MB) | `DLS ` | 9 a 13 instrumentos y 29 a 43 muestras |

**Todas las muestras son PCM de 16 bits mono**: casi todas a 44.100 Hz, algunas a 22.050 y una a 48.000. Descomprimir no es el
problema. La partitura no está escrita de principio a fin: el segmento dice qué estilo suena y el reproductor elige los patrones y sus
variaciones. Para reproducirla haría falta:

1. leer segmento, estilo y patrones, con las variaciones y los acordes;
2. el selector de patrones según el nivel que piden las órdenes de la pista;
3. un sintetizador DLS: regiones, bucles, envolventes y curvas de volumen y tono;
4. opcionalmente, la reverberación.

Es una tarea grande, y el resultado no se puede comparar con exactitud porque el original varía. Alternativa barata: que el usuario
grabe los ocho temas de su copia y el motor reproduzca esos ficheros, que es lo que hace ahora.

### Música en `.mp3`

Es opcional y la pone el usuario: la carpeta `Musica` dentro de la del juego que se abre con `--menu`, o `--musica CARPETA`.

- **Decodificador propio** (`src/mp3.c`): MPEG-1 y MPEG-2, capa III, con frecuencia de bits fija o variable. Quita el relleno que
  anota la cabecera Xing/LAME. No lee MPEG-2.5 ni la frecuencia de bits libre.
- **Reproductor** (`tools/ee-play-musica.c`): el hilo del audio decodifica con unos tres segundos de adelanto y el mezclador recoge de una cola sin
  cerrojos. Dos platos permiten cruzar un tema con otro. Lleva su propio azar y no escribe nada en la partida.

| Momento | Qué suena (el nombre, sin el número ni «(alternative)») |
|---|---|
| Menús | `Main Theme` |
| Partida | todos los demás, al azar y sin repetir hasta agotarlos, con 3 a 7 s de silencio entre ellos |
| Combate | `Battle`, `Siege`, `Emnity`, `Guillotine` |
| Victoria y derrota | `Honor` y `The Fallen`, que también entran en la lista normal |

- **Combate:** entra con unos segundos de pelea seguida, a la vista o contra lo propio. Vuelve tras 20 s sin pelea y al menos
  40 s de combate, y no reentra hasta 20 s después.
- **Silencio final:** 15 de los 18 temas medidos acaban en silencio, hasta tres minutos. Tras 5 s callado, el tema se da por acabado.
- **Volumen:** «Música» en Opciones, al 50 % de partida. Los tres volúmenes se guardan en `sonido.txt`: en la carpeta portable, si se
  juega desde ella, o donde las partidas.

## Hilos

| Hilo | Qué hace |
|---|---|
| Del juego | Decide qué suena, con qué volumen y por qué lado, y lo deja en una cola de 256 encargos. No lee ficheros ni espera |
| Del audio (`bucle()` en `tools/ee-play-sonido.c`) | Lee y descodifica cada `.wav` la primera vez que hace falta, decodifica la música y lanza las voces |
| Del dispositivo (lo crea SDL) | Mezcla lo que está sonando |

- Un efecto del mapa que lleva más de 0,4 s esperando se tira: ya no pegaría con lo que se ve. Las voces y los avisos suenan siempre.
- El del juego solo espera al del audio al abrir otro juego y al leer la tabla de voces por época, antes de empezar a jugar.
- Si no se puede crear el hilo, y siempre con `--sonido-wav`, lo hace todo el del juego, en orden: por eso el `.wav` se puede repetir exacto.
- Medido con el `data.ssa` ya en la memoria del sistema: 40 sonidos nuevos a la vez, que antes paraban el juego 9,4 ms de media, ahora le cuestan
  0,02. Uno suelto pasa de 0,27 ms la primera vez a 0,02 siempre, que es lo que cuesta despertar al hilo.

## Qué suena en `ee-play`

La mezcla está en `src/mezclador.c` (sin SDL) y la salida y los sucesos, en `tools/ee-play-sonido.c`. La interfaz mira la partida
desde fuera, como los efectos: antes de cada paso, qué ha ordenado el jugador; después, qué ha pasado. No cambia la partida ni gasta
su azar. Sin dispositivo, sin SDL, con `--sin-sonido`, `--check` o `--captura`, no hace nada.

| Suceso | Sonido | Cuándo |
|---|---|---|
| Ataque y disparo | bloque 0 del gráfico de su época; si no lo tiene, el 7 (conversión) | en su fotograma; las torres, al tirar |
| Impacto y explosión | «muerte» del proyectil | al llegar, con la misma velocidad que se dibuja |
| Muerte y derrumbe | +356 del objeto | al caer. Una obra cancelada o quien puebla un edificio, no |
| Talar, minar, forrajear, granja, cazar y construir | bloques 10, 7, 8, 9, 6 y 11 | en su fotograma, en cada vuelta |
| Selección y orden | +348/+352 y +340/+344, por turno, con el cambio de voz de su época | una voz cada vez: la nueva corta la anterior |
| Unidad lista y obra terminada | +336 del objeto | las propias, se vean o no |
| Avance de época, aviso de ataque y botones | filas 439, 397 y 519 | el aviso, cuando sale en pantalla |

- **Cuánto se oye** lo decide solo `se_oye()`: entero cerca del centro de la vista, 44 % en el borde y nada a dos vistas, más bajo
  cuanto más lejos está la cámara, y con panorama horizontal. La curva es propia. Las voces y los avisos no pasan por ella. **Con
  niebla de guerra, ahí hay que devolver 0 para lo ajeno que no se ve.**
- **Topes:** 32 voces y, por sonido, el de ruta + 108. Si no cabe, se quita la de menor categoría y más floja. Dos iguales en menos de
  45 ms suenan una vez.
- **Sin recortes ni chasquidos:** un limitador mira 64 cuadros por delante y baja el conjunto antes de que se pase; las voces entran en
  1 ms, acaban en 3 y se cortan en 8.
- **Volumen** general, de efectos (lo del mapa) y de música en Opciones; F8 calla y vuelve a sonar.
- **Narración** de una misión: trae su propia música, así que la del menú se apaga en 0,6 s y vuelve en 1,5 s (`hace_sitio`).
- Los `.wav` salen de `data.ssa` y se decodifican la primera vez que suenan. La carpeta portable no necesita nada más.

Las calamidades y las habilidades de los robots suenan con lo que cita su fila de `dbcalamity.dat`, repetido cada 4 s mientras duran (ritmo propio); el rayo del huracán es el 374,
la bola del volcán el 371 y la conversión el 483. El fuego no trae sonido en los datos y usa el del rayo.

Falta: movimiento y motores en bucle, ambiente y puertas. La época de cada cambio de voz sale de
`dbevents.dat` (`ee_sonidos_fecha_cambios`). A quién tira una torre no lo dice la partida: se supone el enemigo más cercano a tiro,
como en `ee-play-efectos.c`, y las dos copias de esa regla tienen que ir a la par.

## Cómo se comprobó

```
ee-sonidos data.ssa --prueba
ee-sonidos "…/The Art of Conquest/Data/data.ssa" --base "…/Empire Earth/Data/data.ssa" --prueba
```

La mezcla se puede oír y medir sin tarjeta de sonido, al ritmo del reloj de la partida:

```
ee-play mapa.scn --assets data.ssa --escaramuza --captura x.png --pasos 6000 --epoch 10 --sonido-wav batalla.wav
```

Al acabar dice cuántas veces ha sonado cada suceso, las voces a la vez y el pico. El `.wav` es idéntico en 64 y 32 bits.

La prueba de `ee-sonidos` valida las siete tablas y sus citas, decodifica todos los `.wav`, lee 700 tablas cortadas y 420 con bytes cambiados, y
comprueba los topes, los saltos y el pico del mezclador.
Misma salida en 64 y 32 bits con los dos juegos, y limpia con `-fsanitize=address,undefined`.

La música, con 18 temas `.mp3` y `ffmpeg` como referencia: misma duración y una unidad de 32768 de diferencia máxima; salida idéntica en
64 y 32 bits; cerca de 2 ms de cálculo por segundo de música. Los ficheros cortados o con bytes cambiados, limpios con
`-fsanitize=address,undefined`. Sin comprobar por falta de muestras: el estéreo de intensidad.

```
ee-sonidos --mp3 tema.mp3 [salida.wav]
```

De la DLL y el ejecutable solo se miraron las cadenas de texto visibles, sin desensamblar. Sus nombres de funciones hablan de
«MaxInstances», «Category», «CategoryPriority» y «Reverb», y apoyan esas suposiciones, pero no las comprueban. Tampoco se ha
contrastado nada con el sonido de una partida original.
