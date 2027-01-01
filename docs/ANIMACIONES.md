# Animaciones, proyectiles y efectos

Qué se dibuja cuando una unidad trabaja, anda, ataca o muere, de qué bytes sale y qué es invento nuestro. Cada dato
lleva una marca:

- **COMPROBADO**: leído en los `.dat`/`.cem` de los dos juegos y mirado en capturas.
- **SUPOSICION**: elección nuestra o interpretación que encaja, sin prueba.
- **DESCONOCIDO**: no se sabe.

Todo es presentación. La simulación no se entera: el estado visual vive en `tools/ee-play-efectos.c`, avanza con el
tiempo de la partida (`tiempo_vista()`), no usa `rand()` ni trigonometría de biblioteca y `--check` compara una
partida mirada con la misma sin mirar. La lectura de las tablas está en `src/animaciones.c`.

## `dbgraphics.dat`: las filas de animación

Cada registro son 33 cadenas y una cola de 716 bytes. Las filas empiezan en el +120 de la cola y son de 40 bytes,
salvo muerte y resto, que son de 24.

| Desplazamiento | Campo | Estado |
|---|---|---|
| +4 | primer fotograma | COMPROBADO |
| +8 | último fotograma | COMPROBADO |
| +12 | milisegundos por fotograma | COMPROBADO: al andar, los pies retroceden lo que avanza la unidad (razón entre 0,5 y 1,1) |
| +20 | pausa entre una vez y la siguiente, en ms | SUPOSICION |
| +24 | fotograma clave (el golpe) | COMPROBADO en arcos y artillería, donde es el primero: la cuerda está tensa y después recargan |

| Fila | Acción | Pareja textura/modelo |
|---|---|---|
| 0 | ataque | 0 |
| 1 | andar | 13 |
| 2 | quieto | 7 |
| 3 | quieto, segunda | 8 |
| 4 | muerte | 4 |
| 5 | resto en el suelo | 5 |
| 6 | vacía en todos | ninguna |
| 7 | caza | 11 |
| 8 | mina | 9 |
| 9 | forraje | 10 |
| 10 | granja | 6 |
| 11 | tala | 3 |
| 12 | obra | 1 |
| 13 | andar cargado | 2 |

La pareja es el modelo propio de la fila (el ciudadano lleva pico, hacha, azada, martillo, lanza o cestas según el
`.cem`); si está vacía, vale el modelo base. COMPROBADO mirando las doce filas usadas del ciudadano.

La caza dura 1,2 s y descansa 4 s: entre lanzada y lanzada el ciudadano espera con la lanza en la mano.

## `dbobjects.dat`: qué efecto usa cada objeto

| Desplazamiento | Campo | Estado |
|---|---|---|
| +220 | objeto proyectil | COMPROBADO |
| +538 | el proyectil hace arco | COMPROBADO en flechas y piedras |
| +588 | efecto al morir o al impactar | COMPROBADO |
| +596 | fogonazo | COMPROBADO |
| +620, +624 | chispas y sangre | COMPROBADO que apuntan a esos efectos; cuándo salen es SUPOSICION |
| +628 | estela | COMPROBADO |
| +636 | bola que envuelve la explosión | SUPOSICION |
| +668 | trazadora, granada, láser o humo de boca | COMPROBADO que apunta a ellos |
| +804 | objeto de andamio | COMPROBADO: 56, 184 y 200 = Scaffolding 1x1, 2x2 y 3x3; el modelo de cada época sale de `dbeffects.dat` (tipo 6) |
| +808 | objeto de escombros | COMPROBADO: 361, 362 y 364 = Amb-Debris 1x, 2x y 3x |

## `dbgfxeffects.dat`

Filas de 232 bytes. +108 tipo, +116 gráfico, +120/+124 tamaño al nacer y al morir, +140 vida, +144 cada cuánto emite,
+152 cuántas, +156/+160/+164 hijos, +172 alfa, +180 subida, +188/+192 rapidez y variación, +216 radio.

Tipos reconocidos: 3 estela, 6 chispa, 7 sangre, 9 fogonazo, 18 onda, 20 humo de boca, 24 modelo 3D, 30 humo de caída,
33 rayo, 38 granada, 40 nuclear, 46 partícula, 57 trozo, 58 emisor, 59 grupo. Los números y a qué apuntan están
COMPROBADOS; las unidades de tamaño y rapidez son SUPOSICION.

## Qué se dibuja

- **Oficios**: tala, mina, forraje, caza, granja, obra y andar cargado.
- **Paso**: los fotogramas van con la velocidad real de la unidad, hasta tres veces el ritmo de los datos.
- **Ataque**: el gesto se repite cada `attack_period`; si no cabe, se acelera. El disparo sale en el fotograma clave.
- **Proyectiles**: el modelo de los datos, con arco si lo pide, estela, impacto y explosión.
- **Muerte**: el gesto de caer, 8 s de cuerpo y 1,5 s hundiéndose. Los tanques quedan quemados, los aviones estallan y
  los barcos se hunden.
- **Obra**: el edificio entero con los andamios de su época alrededor.
- **Derrumbe**: 1,6 s con humo, y los escombros se quedan.

## El hongo nuclear

`tools/ee-play-nuclear.c`. COMPROBADO: los proyectiles de los tres bombarderos atómicos piden el efecto 64, de tipo 40, que en los datos es una sola
imagen (`sfx_nukeblast`, de 3,5 a 25 celdas en 6 s). El archivo trae además `sfx_nuke_base.cem`, `sfx_nuke_top.cem` y `sfx_mushroomsmoke.sst`, que
`dbgraphics.dat` no cita: cómo los usa el juego no se sabe y aquí no se dibujan.

El hongo es PROPIO: bocanadas del humo y el fuego del juego (gráficos 482 y 857), con formas, colores y tiempos a ojo. Destello de 1,3 s, bola de
fuego, onda de polvo, tronco y copa que rueda hasta los 17 s, y suelo quemado hasta los 75. Sobre el agua es vapor y no quema. El tamaño sale del
radio de daño. Los misiles usan el mismo, más pequeño, y suenan como la bomba; las Furias, no.

`--estallido N`, con `--captura`, enseña uno a las N décimas de caer. El humo por software se reparte entre hilos por franjas, sin cambiar la imagen.

## Suposiciones

- Tiempos de cuerpo, hundimiento y derrumbe. En los datos los escombros duran 999 999 ms; aquí se quedan hasta que hay
  más de 256.
- Velocidades: proyectil 3, granada 12 y rayo 25; gravedad 3. Tamaño de los efectos 1,4 y del fuego
  0,75 celdas del juego.
- Un proyectil nunca se dibuja con menos de 10 píxeles (hasta 5 veces su tamaño) y las flechas llevan una línea oscura
  de un píxel: a la distancia de cámara normal no se verían.
- 118 objetos atacan sin fila de ataque (vehículos, barcos y aviones). Se les da un pequeño retroceso, además del
  fogonazo.
- La imagen de la sangre es blanca en los datos y se tiñe de rojo.
- La vista deduce los disparos del blanco, el alcance y el periodo; el proyectil no lleva el daño, así que la vida
  puede bajar un poco antes o después del impacto.
- Topes: 512 proyectiles, 1024 partículas, 256 caídos, 256 escombros y 48 partículas por impacto.

## Comparación con el vídeo del juego original

- **Coincide**: andamios de madera o de metal según la época, alrededor del edificio completo; montones de escombros
  marrones que se quedan; bola de fuego naranja menor que un avión; sombras de los aviones.
- **No coincide**: en el bombardeo del original unas nubes de humo gris claro tapan media pantalla; las nuestras son
  mucho menores. No se sabe qué arma las produce.
- **Sin comparar**: el vídeo no enseña de cerca infantería atacando, flechas ni oficios.

## Desconocido o sin hacer

- El resto de los campos de cada fila (+0, +16 y +28 en adelante).
- Los modelos con giro de torreta, ruedas u orugas: no se mueven por separado. Las hélices, los radares y los peces sí
  ([FORMATOS.md](FORMATOS.md), «Piezas que giran solas»).
- Los animales del mapa hacen su gesto de reposo, pero no andan.
- La lanza del cazador no sale volando: el gesto acaba con la mano vacía.
