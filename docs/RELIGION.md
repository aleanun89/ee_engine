# Religión: zonas, sacerdotes y profetas

Medido en `data.ssa` del juego base y de The Art of Conquest. `ee-religion data.ssa tablas` imprime lo principal y sin
`tablas` pasa las pruebas. **Comprobado** es lo que está en los bytes o cuadra con un texto de `Language.dll`; **manual**, lo que dice
`Manual.pdf`; **suposición**, lo deducido al comparar filas; **propio**, un valor elegido para este motor.

## Zonas protegidas (`src/zonas.c`)

`dbareaeffect.dat`: tipo (+108) **3 = templo** y **4 = universidad**; radio en +156; conjunto 81 («All Units») en los dos. Los edificios
las citan en `+752` de `dbobjects.dat`: el templo (39), la mezquita (502) y la iglesia ortodoxa (528), la fila 8; la universidad (60), la 9.

- **De qué protege cada una**: el tipo solo dice «templo» o «universidad», pero el templo lleva el efecto gráfico 140, «Temple Immunity», y
  los gráficos de sus círculos se llaman «Calamity Protection» (548) y «Conversion Protection» (547). El manual y la guía dicen
  lo mismo: **templo, calamidades; universidad, conversiones**. Es también la regla elegida por el usuario. Está en una sola
  tabla, `ee_zonas_reparto`.
- **Crecen al investigar, una mejora por época** (atributo 40 de `dbeffects.dat`, que cambia la fila del área). No crecen solas al
  avanzar. Los textos dicen «+1 Temple Range» y «+1 University Range». La base y la expansión coinciden.

| Radio | Templo | Universidad |
|---:|---|---|
| 8 | al construirlo (I) | al construirla (III) |
| 9 | 2051 Ancestor Worship (II) | 4006 Philosophy (IV) |
| 10 | 4060 Monotheism (IV) | 6002 Law Schools (VI) |
| 11 | 6061 Crusades (VI) | 8012 Scientific Method (VIII) |
| 12 | 9060 Sunday School (IX) | 10000 Civil Liberty (X) |
| 13 | — | 13005 Digital Library (XIII) |

- El radio se cuenta desde la pared, como en el hospital (suposición), en celdas del marco del juego. El borde está dentro y de cada
  uno cuenta su centro (propio).
- El templo protege el sitio **sea de quien sea** (manual): dentro no se puede lanzar ninguna calamidad y las de fuera no tocan a
  quien está dentro. La universidad protege a los suyos (manual) y a sus aliados (propio).
- Desde dentro de una zona se puede lanzar y convertir hacia fuera: cuenta dónde está la víctima (propio).

## Poder

En `dbobjects.dat`, `+904` es el poder máximo, `+908` lo que se recupera por segundo y `+916`, los milisegundos que tarda en convertir.

- `+908`: Mind Control suma 1 a los 4 del sacerdote (atributo 41) y su texto dice «+20 % Priest Recharge Rate» (de hecho es un 25 %).
  Con 4 por segundo, 100 de poder son 25 s, que es el `+140` del sacerdote.
- `+916` solo es distinto de 0 en los que convierten, y por eso se toma como tiempo de conversión (suposición).

| Objeto | Poder | Recarga | `+916` | Alcance |
|---|---:|---:|---:|---:|
| Sacerdote (1), emisario (724, expansión) | 100 | 4 | 4000 | 4 |
| Torre de sacerdotes (752, expansión) | 100 | 6 | 1500 | 5 |
| Cruzados (742 a 745, expansión) | 100 | 3 | 6000 | 4 (+924) |
| Poseidón (298): convierte robots | 100 | 4 | 4000; 3000 en la expansión | 8 |
| Profeta (216) | 100 | 1 | 0 | 6 |
| Papa (221) y Dürer (475), héroes que lanzan calamidades | 100 | 5 | 0 | 6 |

Costes: templo 225 madera y 50 piedra, 100 s; sacerdote 50 comida y 125 oro, 45 s; profeta 200 comida y 200 oro, 50 s, y cuenta 5
para la población; torre de sacerdotes 100 madera y 60 oro, 50 s, y pide el poder de civilización 1050.

## Mejoras del templo

Todas tardan 15 s. Atributos: 3 alcance, 6 vida, 9 velocidad, 36 y 37 a quién se convierte, 41 recarga.

| Efecto | Sacerdote | Profeta |
|---|---|---|
| +1 alcance | 3071 (III), 5061 (V), 8060 (VIII), 11061 (XI) | 2053 (II), 5013 (V), 7061 (VII) |
| Velocidad | 3070 (III), 6060 (VI), 10060 (X), 13060 (XIII) | 1079 (I), 4011 (IV), 7060 (VII) |
| Vida | 2052 (II), 6018 (VI), 9061 (IX), 12060 (XII), 15022 (XV) | 1078 (I), 5060 (V), 8061 (VIII), 15023 (XV) |
| +1 recarga | 14050 Mind Control (XIV) | 15023 Quantum Theology (XV) |
| Convierte sacerdotes | 7083 Printing Press (VII) | |
| Convierte edificios | 8085 Missionaries (VIII) | |

## A quién se convierte (`src/conversion.c`)

La clase de ataque del sacerdote es la 47. En `dbfamily.dat` su columna solo tiene 0 y 100: **0** contra aviones, helicópteros, submarinos,
robots, animales, murallas y naves espaciales; **100** contra lo demás, también barcos, héroes, edificios y torres.

- Barcos: los datos los dejan, el manual dice que no. No se convierten.
- Héroes, maravillas y capitolio: los datos los dejan; aquí no (propio). Al profeta se le exige lo mismo que a un sacerdote, la imprenta
  (propio: por familia es una persona más).
- No hay azar: el manual dice que cualquiera acaba convencido si se le da tiempo y que hay que descansar tras cada éxito. Los
  multiplicadores del tiempo y lo que se gasta son propios y están en `ee_conversion_normal`: 4 s una persona, 8 la caballería, las
  máquinas y los religiosos, 20 un edificio.

## Calamidades (`src/calamidades.c`)

`dbcalamity.dat`: recuento y filas de 236 bytes, 23 en la base y 36 en la expansión. +0 nombre, +128 número de fila, **+140 duración en
ms**, **+220 poder que gasta**, **+224 conjunto al que afecta**, +228 texto, +176 objeto que crea, +148 a +172 efectos gráficos y
+136 cómo se apunta (2 un sitio, 3 una víctima, 1 ninguno; cuadra con el manual). +100 a +112 (`f32`) y +180 a +200 son parámetros de cada una. Las
filas sin usar traen el conjunto 101, así que ahí no dice nada. La fila de `dbtechtree.dat` (tipo 5, +204) permite lanzarla: las seis,
desde la época I y sin coste en recursos.

| Fila | Calamidad | Poder | Dura | Se lanza sobre | Afecta a | Parámetros (+100… y +180…) |
|---:|---|---:|---:|---|---|---|
| 3 | Terremoto | 50 | 60 s | tierra | edificios, murallas y torres | 0, 0,2, 0,05, 0,3 · 5, 30, 7, 20, 700, 6 |
| 4 | Huracán | 100 | 80 s | agua | barcos | 5, 2 · 100, 1000, 300, 3, 7, 5 |
| 7 | Peste | 100 | 300 s | una unidad | gente, animales, vehículos y héroes; robots no | 0,9, 0,1 · 6, 3000 |
| 8 | Malaria («Leprosy») | 100 | 7 s | una unidad | lo mismo | 1, 2 · 2, 250, 2000 |
| 9 | Volcán | 60 | 12 s | tierra o agua | todo lo que no vuela (propio) | 1, 1 · 10, 10, 300, 2, 9 |
| 10 | Tormenta de fuego | 75 | 70 s | un edificio o un barco | edificios y barcos; la piedra no | 4,3, 0,1 · 1, 50, 65, 4000 |
| 32 | Meteoritos (expansión, XV) | 75 | 30 s | espacio | naves espaciales | sin implementar: no hay naves |

`+176` del conjunto (`dbunitset.dat`) es otro conjunto que se **excluye**, y un conjunto sin miembros son todos: así «Fire» quita las murallas
(9 en la base; 165 en la expansión, murallas, torres y puertas de piedra; el bambú y la empalizada sí arden).

Cómo se aplica. Los números salen de los parámetros salvo donde se indica; su significado es una suposición:

- **Terremoto**: radio 6, un temblor cada 700 ms de 5 a 30 puntos. Propio: acierta 6 de cada 10 y en el borde hace la cuarta parte.
  Unos 870 puntos de media en el centro (de 650 a 1150 en 40 semillas; un cuartel tiene 1500 y una casa 500).
- **Huracán**: un rayo de 100 por segundo a un barco al azar en un radio de 5. Su dueño lo mueve por el agua (manual); la velocidad es propia.
- **Peste**: 6 puntos cada 3 s y un 10 % de contagio en cada golpe a los que estén a menos de 0,9 celdas. Son 2 por segundo, lo que cura un
  hospital sin mejorar. Propio: el contagiado hereda el tiempo que le queda al que se la pega, y así el brote acaba a los 5 minutos.
- **Malaria**: no mata (manual). Propio casi todo: el grupo en un radio de 3 pierde un 5 % de su vida cada 2 s hasta quedarse en la
  cuarta parte. Los 7 s de los datos no se entienden.
- **Volcán**: una bola cada 300 ms (40 en total) a entre 2 y 9 celdas, que son también los alcances mínimo y máximo del objeto 366 que
  crea. Propio: 250 de daño. El objeto trae 1001, que mataría a cualquiera.
- **Fuego**: de 50 a 65 cada 4 s, casi 1000 en total. Propio: en cada golpe, un 10 % de que pase a **uno** de los que estén a menos de 4,3 celdas.
- Dañan también a los propios y a los aliados (manual). No restan armadura ni moral (propio).
- El profeta se concentra 3 s, quieto (propio; el manual dice que hace falta tiempo y concentración, sin decir cuánto).

## En la partida (`src/skirmish-religion.c`)

Va con `ee_sk_set_religion()`, antes de `ee_sk_set_techtree()`. Sin ella no hay templo ni religiosos y la partida es la de siempre, al bit. En
`ee-play` está siempre, si los datos cargan. Todo lo de este apartado es **propio**:

- El sacerdote quieto, o avanzando atacando, con el poder lleno convierte solo a personas y máquinas a 8 celdas o menos, y no
  persigue a más de 12. Los edificios, solo por orden.
- La torre de sacerdotes y los cruzados convierten con las mismas cuentas sin ser religiosos (`EE_RASGO_CONVIERTE`): la torre, sola; los cruzados, solo si se les manda.
  Son poderes de civilización ([CIVILIZACIONES.md](CIVILIZACIONES.md)).
- A un edificio, la calamidad se mide desde su pared.
- Al convertir se pierden la carga y el poder del convertido, los encargos se devuelven a su dueño y los aviones posados se van con el aeropuerto.
- Si el sitio está protegido por un templo que el jugador no conoce (niebla), no se le avisa.

## Dibujo y sonido (`tools/ee-play-religion.c`)

- Los gráficos son los que citan las filas de `dbcalamity.dat` y sus efectos. Los botones, las filas 625, 626, 616, 619, 627 y 620 de `dbbuttons.dat`.
- Tamaños y ritmos, a ojo: la grieta se abre en 6 s y se cierra en 5, y la bola llega 0,6 s después del daño. El color del volcán es
  una suposición: su textura es gris.
- El huracán tiene 14 nodos, y por eso `EE_PLAY_MAX_NODES` pasa de 8 a 16. Trae cada cara por los dos lados: en los translúcidos se
  dibuja solo la de delante, o sale una trama.
- El sonido, en [SONIDO.md](SONIDO.md).

## Rival

Cuántos tiene cada tipo (propio): Religiosa, 2 templos, 1 universidad, 8 sacerdotes y 2 profetas; Estándar, 1, 1, 2 y 1; Bélica, 1, 0, 1 y 1;
Pacífica y Comerciante, 1, 1, 1 y 0; Defensiva, 1, 1, 2 y 0. Los sacerdotes van detrás de las oleadas. Los profetas solo lanzan terremotos, y
lejos de sus propios edificios. La Religiosa ataca más tarde que la Estándar y con diez soldados como mucho.


`dbcpbehavior.dat`, según los textos 28538, 28539, 28549 y 28550 de `Language.dll`: filas 38 y 39, universidades y templos (una cada tantas
unidades, y un máximo); 49 y 50, sacerdotes y profetas (cuántos por grupo de ataque, probabilidad de incluirlos y parte de la población). En +12, +16, +24, +28 y +48
hay 500, 25, 0, 0 y 6 en las dos primeras; 500, 3, 100, 15 y 0,02 en la 49; y 500, 1, 100, 15 y 0,2 en la 50. Qué campo es cada valor no está comprobado.

## Sin comprobar con una partida original

Tiempo de conversión y si hay azar, daño de cada calamidad, contagio, si el radio se cuenta desde la pared o desde el centro y
con cuánto poder nace un religioso (aquí, con ninguno).
