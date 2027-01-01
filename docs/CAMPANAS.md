# Las campañas

Cómo juega el motor las misiones de Empire Earth y The Art of Conquest: qué hace cada disparador, qué falta y cómo se comprueba. Para jugarlas, mira
el [manual](MANUAL.md#26-campañas). El formato del guion, byte a byte, está en [FORMATOS.md](FORMATOS.md#bloque-2--el-guion).

Todo sale de medir los escenarios, del manual del editor del juego y de sus textos. Lo que no se ha podido confirmar va marcado como
**suposición**. Lo que un guion pide y el motor no sabe hacer no se imita: se avisa una vez por consola y se cuenta (`sin_hacer`).

## Estado

- Se leen enteros los guiones de los 63 escenarios (55 distintos: los ocho de aprendizaje están repetidos en la expansión).
- Las 55 misiones empiezan como las deja su escenario y corren diez minutos con el mismo resultado en 64 y 32 bits.
- **Once se han ganado de principio a fin**, solo con órdenes que puede dar un jugador: las ocho de aprendizaje, las dos primeras griegas y la
  primera inglesa. Se repiten en cada verificación.
- Las otras 44 **no se han terminado**. Pueden tener un paso que el motor no deje completar.

## Las piezas

| Pieza | Dónde |
|---|---|
| Lector del guion y su volcado | `src/guion.c`, `src/guion-volcado.c`, `include/ee/guion.h` |
| Estado inicial de la misión | `src/mision.c`, `include/ee/mision.h` |
| Reloj, objetos, zonas y condiciones | `src/skirmish-guion.c`, `include/ee/skirmish-guion.h` |
| Efectos | `src/skirmish-guion-efectos.c` |
| Pantalla: cámara, diálogos, voces, objetivos | `tools/ee-play-campana.c` |
| Menú y progreso | `tools/ee-play-misiones.c` |
| Censo, partidas de prueba y reglas | `tools/ee-guion*.c`, `tools/misiones/` |

El guion corre dentro de `ee_sk_update`, así que es determinista y se guarda con la partida ([GUARDADO.md](GUARDADO.md)). Lo que es solo de pantalla sale como
*sucesos* que recoge `ee-play`. Sin guion, `m->guion` es `NULL` y la partida va como siempre. Las campañas no se juegan en red.

## Reglas de los disparadores

- Se miran una vez por segundo de partida, en su orden. Uno puede encender a otro posterior en la misma vuelta.
- `Y` ata más que `O`. Un disparador sin condiciones se cumple.
- «Cierta N segundos»: la condición ha de llevar ese rato seguido; si falla, vuelve a empezar.
- Sin bucle, dispara una vez y se apaga. Si otro lo enciende de nuevo, puede volver a disparar.
- Efectos separados por `O`: se hace uno de los grupos, al azar, con el generador de la partida.
- Los retardos se cuentan desde que dispara. En una cinemática van en tiempo real, aunque la partida vaya más despacio.
- En una cinemática solo se miran los disparadores marcados para ella, nadie recibe daño y no se pueden dar órdenes. `Esc` la salta y anula lo
  que quedaba pendiente dentro de ella.
- Los de una misma vuelta se miran como estaba la partida al empezarla. Así, dos con las mismas condiciones, uno que abre la cinemática y otro que
  cambia la partida, disparan a la vez. Lo que hace el segundo espera a que acabe la cinemática, y sus retardos se cuentan desde ahí. No lo dice el
  manual: se deduce de «El Cocodrilo», que sin ello se queda en la puerta de Voronezh, y de las parejas «victoria» y «cinemática de victoria» de Roma.
- Gana y pierde quien diga el guion. Perder el Capitolio o quedarse sin tropas no acaba la misión, y acabar con todos los rivales tampoco: el juego
  trae esa opción apagada y no se ha encontrado dónde la guarda el escenario.

## Condiciones

Veces que se usan en los 63 escenarios.

| Condición | Usos | Estado |
|---|---:|---|
| Siempre | 947 | Hecha |
| Objeto existe | 3208 | Hecha, con lo de la tabla siguiente |
| Atributo de jugador | 391 | Hecha |
| Tecnología o época | 9 | Hecha |
| Disparador encendido o disparado | 977 | Hecha |
| Diplomacia | 132 | Hecha |
| Partida: tiempo u hora del día | 23 | Hecha |
| Charla: el jugador ha escrito algo | 3 | Hecha. Son atajos de los autores |

**Lo que se le puede pedir a un objeto:**

| Filtro | Estado |
|---|---|
| Dueño, clase, familia, época, elegidos en el mapa u otro objeto | Hecho |
| Mínimo y máximo | Hecho. Dentro de otro objeto no se aplica el máximo |
| En una zona | Hecho: rectángulo, casilla, continente y ciudad (esta, *suposición*). Quien va en un transporte está «fuera del mapa» |
| Cerca de otro | Hecho: a su vista, a su alcance o al lado (1,5 celdas, *valor propio*) |
| Visible para un jugador, elegido por un jugador | Hecho. Vale elegir con un clic algo de otro jugador |
| Con un atributo | Hecho, salvo «tiempo de pudrirse» |
| En un estado | Parado, recolecta, construye o repara, ataca, muriendo, muerto, rueda, da vueltas y aterriza. Los demás se dan por falsos |

Los atributos «+…» (20 a 39) dan el total, no lo sumado. Es lo que piden los nombres de sus objetos en cinco misiones («Any Unit >0 Att»); en Aprendizaje 8
parecen pedir lo sumado, y allí la lección sigue sin esperar a que compres la mejora.

## Efectos

| Efecto | Usos | Estado |
|---|---:|---|
| **Objeto** | | |
| Crear | 1374 | Hecho |
| Congelar, descongelar | 260 | Hechos. Un avión congelado en vuelo se queda quieto en el aire |
| Matar, quitar | 712 | Hechos |
| Mandar a un objeto o a una zona | 1792 | Hechos: normal, patrulla, avanzar atacando, subir, bajar y guarnecer. Falta guarnecerse en una zona |
| Postura | 189 | Hecha con las cuatro del motor; «explorar» no |
| Atributo de unidad | 384 | Hecho lo usado |
| Atributo de clase | 271 | Vida, ataque, velocidad, vista, alcance e IA de los animales. Faltan armaduras, tiempo de vuelo, mando, cura y cámara |
| Cambiar de dueño | 351 | Hecho, con lo que lleve dentro |
| Cambiar el nombre | 470 | Hecho |
| Orientar | 127 | Hecho |
| **Jugador** | | |
| Victoria, derrota | 193 | Hechas |
| Cámara | 1002 | Hecha. El tiempo que tarda es *propio* |
| Diplomacia | 370 | Hecha |
| Atributo de jugador | 499 | Hecho |
| Árbol tecnológico: dar y quitar | 448 | Hecho |
| Puntos de civilización | 131 | Hecho: se muestran |
| Fundidos de entrada y salida | 151 | Hechos, de 3 s |
| Mapa visible o no visible | 348 | Hechos. Al volver a «no visible» no se recuerda lo que se había explorado |
| Bengala | 140 | Hecha |
| **Disparador**: encender, apagar, poner como disparado | 2056 | Hechos |
| **Media** | | |
| Diálogo, charla, sonido | 2326 | Hechos, con las voces de la campaña |
| Cambiar los textos | 719 | Hecho: pistas, objetivos e historia |
| **Partida** | | |
| Hora y ciclo del día | 84 | Hechos para las condiciones. La luz no cambia |
| Calamidad | 50 | Hechas las que tiene el motor |
| Efecto gráfico | 384 | Hechos los más usados. Sin dibujar: 8, 33, 36, 42, 44, 47, 61, 62 y 69 |
| Empezar y acabar cinemática | 518 | Hechos |
| Clima | 11 | **Sin hacer** |
| **IA** | | |
| Encender o apagar | 70 | Hecho |
| Mandar un grupo | 43 | Hecho: va atacando a quien se cruce |
| Variables | 152 | **Sin hacer**: no se sabe qué significa cada una |
| Objetivo militar | 103 | **Sin hacer** |
| Unidades favoritas, mantener, construir | 33 | **Sin hacer** |

## Cómo empieza una misión

- **Jugadores**: todos los que tienen algo o cita el guion, hasta once más el mundo (animales, cofres y marcadores). En Waterloo no caben
  todos y se juntan los más parecidos.
- **Época, recursos y tecnologías**: los que trae el escenario para cada uno, con lo que tenga hecho o quitado, y su época final.
- **Alianzas**: las del mapa. La pantalla de diplomacia no se abre (*suposición*): las relaciones las lleva el guion.
- **Vista**: cada uno ve lo suyo. El editor tiene una casilla para compartirla con los aliados, que no se ha encontrado en el fichero; hay guiones
  que esperan a que encuentres una aldea aliada (Hastings) o un camión aliado (El Cocodrilo).
- **Vehículos con plazas**: camiones, coches, torres de asedio y el caballo de Troya llevan gente. En las escaramuzas, no.
- **Límite de unidades**: el del escenario, repartido entre los jugadores.
- **Avanzar de época**: cuentan los edificios con los que empiezas y los que da el guion. Sin eso, Aprendizaje 2 y 8 no se pueden acabar.
- **Rivales**: juega solo quien tiene plan de IA, recursos y con qué producir; los demás hacen lo que mande el guion.
- **Dificultad**: solo cambia lo que mira el guion, que es donde la usa el juego.
- **Ciudadanos**: no se meten en peleas por su cuenta. La caza deja su comida en el suelo y quien la mató la recoge.

## Escenarios

«Se gana» y «se pierde» quieren decir que se ha jugado entera y acaba así. «Corre 10 min», que va sin errores y sale igual en 64 y 32 bits con nadie
al mando; las quietas que se pierden antes, como Griegos 5 y Pacífico 2, lo hacen porque lo dice su guion. La última columna cuenta los efectos del
guion que el motor no hace. Los de la IA no impiden jugar: el rival será distinto al del original.

| Misión | Nombre | Disparadores | Comprobado | Sin hacer |
|---|---|---:|---|---|
| Aprendizaje 1 | Elementos básicos | 16 | **Se gana** | — |
| Aprendizaje 2 | Avances y mejoras | 18 | **Se gana** | — |
| Aprendizaje 3 | Obtención de comida y economía | 22 | **Se gana** | — |
| Aprendizaje 4 | Crecimiento | 16 | **Se gana** y se pierde | — |
| Aprendizaje 5 | Combate y defensa | 64 | **Se gana** | — |
| Aprendizaje 6 | Sacerdotes y profetas | 18 | **Se gana** | — |
| Aprendizaje 7 | Edificios especializados | 37 | **Se gana** | — |
| Aprendizaje 8 | Héroes y técnicas de combate | 59 | **Se gana** y se pierde | — |
| Griegos 1 | Los primeros pueblos de la Hélide | 70 | **Se gana** | variables de la IA 5; objetivo militar 5; mantener tropas 3 |
| Griegos 2 | Guerreros del mar | 51 | **Se gana** | variables de la IA 8 |
| Griegos 3 | La guerra de Troya | 73 | Corre 10 min | variables de la IA 7; objetivo militar 3; unidades favoritas 1; mantener tropas 1 |
| Griegos 4 | El ascenso de Atenas | 75 | Corre 10 min | variables de la IA 19; objetivo militar 5; unidades favoritas 3; mantener tropas 3 |
| Griegos 5 | Las guerras del Peloponeso | 96 | Corre 10 min | variables de la IA 5; clima 1 |
| Griegos 6 | El joven Alejandro | 70 | Corre 10 min | variables de la IA 6 |
| Griegos 7 | Ha nacido un conquistador | 39 | Corre 10 min | variables de la IA 4; objetivo militar 3; clima 1 |
| Griegos 8 | El llanto de Alejandro | 42 | Corre 10 min | variables de la IA 7; atributos de clase 1 |
| Ingleses 1 | El retorno del joven Guillermo | 50 | **Se gana** | atributos de clase 2 |
| Ingleses 2 | Guillermo Duque de Normandía | 100 | Corre 10 min | atributos de clase 5 |
| Ingleses 3 | La batalla de Hastings | 82 | Corre 10 min | atributos de clase 1 |
| Ingleses 4 | Comienza la guerra de los Cien Años | 63 | Corre 10 min | variables de la IA 13; objetivo militar 6; atributos de clase 1 |
| Ingleses 5 | El príncipe Negro | 66 | Corre 10 min | atributos de clase 2 |
| Ingleses 6 | Nuestra hermandad | 78 | Corre 10 min | variables de la IA 13; objetivo militar 1; atributos de clase 2 |
| Ingleses 7 | La guerra contra Napoleón | 52 | Corre 10 min | clima 1 |
| Ingleses 8 | La batalla de Waterloo | 67 | Corre 10 min | — |
| Alemanes 1 | La caballería del aire | 62 | Corre 10 min | atributos de clase 3 |
| Alemanes 2 | Oferta y demanda | 88 | Corre 10 min | variables de la IA 3; objetivo militar 6; unidades favoritas 1; atributos de clase 1 |
| Alemanes 3 | El Barón Rojo | 54 | Corre 10 min | variables de la IA 4; objetivo militar 6; unidades favoritas 2; atributos de clase 4 |
| Alemanes 4 | El Somme | 50 | Corre 10 min | variables de la IA 1 |
| Alemanes 5 | La guerra relámpago | 56 | Corre 10 min | objetivo militar 3 |
| Alemanes 6 | Preparativos para la invasión | 102 | Corre 10 min | variables de la IA 1; objetivo militar 3; unidades favoritas 2; atributos de clase 1 |
| Alemanes 7 | Operación León marino | 80 | Corre 10 min | variables de la IA 9; objetivo militar 1; unidades favoritas 3; construir 6; atributos de clase 2 |
| Rusos (el futuro) 1 | El Cocodrilo | 58 | Se pierde. La huida de Voronezh, hasta Volgogrado, se hace entera | variables de la IA 6 |
| Rusos (el futuro) 2 | Rusia Novaya | 48 | Corre 10 min | variables de la IA 11; objetivo militar 6 |
| Rusos (el futuro) 3 | Cambio de la guardia | 57 | Corre 10 min | objetivo militar 4; atributos de clase 1 |
| Rusos (el futuro) 4 | La joya de Oriente | 52 | Corre 10 min | variables de la IA 11; clima 1; atributos de clase 1 |
| Rusos (el futuro) 5 | El arrepentimiento | 88 | Corre 10 min | variables de la IA 12; objetivo militar 2; unidades favoritas 2; clima 1 |
| Rusos (el futuro) 6 | Un caso grave de Déjà Vu | 76 | Corre 10 min | variables de la IA 7; objetivo militar 6; atributos de clase 1 |
| Roma 1 | R1 - Soldados de Roma | 71 | Corre 10 min | — |
| Roma 2 | R2 - Restauración de la república | 47 | Corre 10 min | — |
| Roma 3 | R3 - Un conquistador aprende su oficio | 60 | Corre 10 min | — |
| Roma 4 | R4 - La guerra de las Galias | 57 | Corre 10 min | — |
| Roma 5 | R5 - Cruzar el Rubicón | 103 | Corre 10 min | — |
| Roma 6 | R6 - Faraón de Roma | 85 | Corre 10 min | objetivo militar 30 |
| Pacífico 1 | P1 - Ataque al portaaviones | 113 | Corre 10 min | unidades favoritas 1; clima 2; atributos de clase 4 |
| Pacífico 2 | P2 - Operación Atalaya | 110 | Corre 10 min | unidades favoritas 1; atributos de clase 1 |
| Pacífico 3 | P3 - Lucha encarnizada | 177 | Corre 10 min | atributos de clase 4 |
| Pacífico 4 | P4 - Merodeadores de Merrill | 108 | Se pierde | — |
| Pacífico 5 | P5 - El retorno | 83 | Corre 10 min | atributos de clase 1 |
| Pacífico 6 | P6 - La picadora de carne | 76 | Corre 10 min | atributos de clase 1 |
| Asia 1 | A1 - Una nueva dinastía | 50 | Corre 10 min | clima 1 |
| Asia 2 | A2 - El punto de inflexión | 117 | Corre 10 min | objetivo militar 1; unidades favoritas 1; clima 1 |
| Asia 3 | A3 - Mirando las estrellas | 47 | Corre 10 min | objetivo militar 4; clima 2 |
| Asia 4 | A4 - El ojo de Dios | 136 | Corre 10 min | objetivo militar 2; unidades favoritas 3 |
| Asia 5 | A5 - Insurrección en la nave fantasma | 80 | Corre 10 min | objetivo militar 6 |
| Asia 6 | A6 - El porvenir | 87 | Corre 10 min | — |

## Cómo se comprueba

`make verifica` incluye, en 64 y 32 bits y con la misma salida:

- **Las reglas** (`ee-guion pruebas`): 124 comprobaciones de condiciones y efectos en una partida mínima. Se alteraron 23 reglas del código, una a
  una, y todas hicieron fallar alguna.
- **Las 63 misiones** (`ee-guion corre --segundos 600`): a la mitad se guarda, se carga y se sigue con las dos partidas, que han de acabar iguales.
- **Las misiones jugadas** (`ee-guion juega`): cada fichero de `tools/misiones/` trae las órdenes y ha de acabar como dice. Pasan por las mismas
  funciones que las del ratón.
- **El menú**: elegir misión, empezar, guardar, cargar, perder, ganar, apuntar el progreso y pasar a la siguiente.

Para escribir otra partida, `ee-guion juega … --mapa --segundos N` dice dónde está cada cosa en ese momento, y `--traza`, qué va haciendo el guion. Las
órdenes están explicadas al principio de `tools/ee-guion-juega.c`.

## Qué falta

- Acabar las otras 44 misiones.
- La IA que piden los guiones: objetivos, variables, favoritas, construir y mantener.
- Clima, luz según la hora, los efectos gráficos de la lista y las imágenes `.jpg` de la presentación.
- Tipos de los guiones sin regla en el motor. Usan sus datos y se les puede mandar, pero no se entrenan ni mejoran: 27, 73, 74, 83, 90, 172, 215, 270, 369, 480, 524, 528, 615, 625, 627, 628 y 688;
  en la expansión, además, 67, 78, 103, 178, 384, 414, 732, 734, 738, 739, 746–748, 754, 769, 797, 800, 802, 815, 843, 844 y 846.
- El historial de mensajes no se guarda con la partida.
- La letra del motor no tiene «¡» ni «¿».
- Probarlas a mano con ventana, ratón y sonido, y en una pantalla táctil.
