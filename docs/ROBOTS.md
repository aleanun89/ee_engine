# Habilidades de los robots

Escudo, pulso iónico, salto temporal, teletransporte, resonador, tormenta de antimateria, nanovirus, Poseidón y Furia. Van con la
religión: comparten el poder y la tabla `dbcalamity.dat` ([RELIGION.md](RELIGION.md)). Lo marcado **[d]** se ha leído en los datos del juego, igual en
el juego base y en la expansión salvo que se diga; **[p]** es propio.

## Quién y cuánto **[d]**

| Fila | Habilidad | Robot | Poder | Dura | Alcance | Se apunta a | A quién le afecta | Botón |
|---:|---|---|---:|---:|---:|---|---|---:|
| 13 | Escudo | Apolo (230) | 50 | 45 s | 6 | una unidad | todas las unidades | 994 |
| 14 | Pulso iónico | Apolo | 100 | 90 s | 8 | un sitio | todas las unidades | 995 |
| 15 | Salto temporal | Hades (303) | 60 (datos: 35) | 20 s (datos: 90) | 8 | una unidad | todas menos animales y peces | 996 |
| 16 | Teletransporte | Hades | 25 | — | 10000 | un sitio | al propio Hades | 997 |
| 17 | Resonador | Tempestad (267) | 75 | — | 8 | un sitio | todas las unidades | 1009 |
| 18 | Tormenta de antimateria | Tempestad | 100 | 80 s | 6 | un sitio | lo que vuela | 1010 |
| 19 | Nanovirus | Hades | 80 | 45 s (datos: 90) | 8 | una unidad | robots | 1011 |

Quién lanza cada una sale de las filas de tipo 5 de `dbtechtree.dat`. El alcance está en `+120` de la fila; en las de los profetas es 0 y vale el
de la unidad. Los conjuntos de `dbunitset.dat` traen también recursos y adornos: aquí se piden unidades con población.

| Robot | Poder máximo | Recarga |
|---|---:|---:|
| Apolo | 150 | 3 |
| Tempestad, Hades | 100 | 3 |
| Poseidón (298) | 100 | 2 (datos: 4) |

El Hades (tecnología 14003) y el Poseidón (14031) se entrenan en el Laboratorio cibernético (586).

## El grito de guerra de los héroes **[d]**

Las filas 20, 21 y 22 de `dbcalamity.dat` son del mismo tipo que el pulso iónico (+132 = 17), con alcance 7, 8 y 9, poder 75 y 90 s. Las lanzan los
héroes estrategas, que tienen 150 de poder. Aquí hacen lo mismo que el pulso; el radio de 4 celdas es propio.

## Qué hace cada una

- **Escudo**: 45 s y 2000 puntos **[d]**. Para la mitad de cada golpe hasta gastarlos **[p]**. Solo a unidades propias o aliadas **[p]**.
- **Pulso iónico**: quien lo recibe sufre más daño (manual). Un 25 % más, a los enemigos a 4 celdas **[p]**.
- **Salto temporal**: la unidad deja de estar en el mundo y vuelve al mismo sitio, o al más cercano libre, a los 20 s **[p]**. Al volver
  descansa 45 s: en ese tiempo nadie puede volver a mandarla, ni el rival la elige **[p]**. Un aro con los segundos que faltan enseña a su dueño
  dónde volverá **[p]**. No vale para quien
  lleva a otros dentro ni para un avión posado **[p]**.
- **Teletransporte**: llega con 0,5 de la vida que tenía **[d]**, a tierra que el jugador ya conozca **[p]**. Van todos los Hades elegidos **[p]**.
- **Resonador**: 7 veces el ataque de cada uno, entre 1 y 700 **[d]**, pero nunca más de la mitad de la vida entera de cada uno **[p]**, a los enemigos a 3 celdas **[p]**. La moral no lo para **[p]**.
- **Tormenta**: los números de la fila son los del huracán **[d]**: 100 de daño por segundo, radio 5. Se mueve igual, por tierra y agua. No daña a
  los aviones posados **[p]**.
- **Nanovirus**: 60 cada 3 s **[d]**. Se contagia como la peste, con 1,25 y 0,1 en los mismos campos **[d]**.
- **Poseidón**: convierte robots y nada más, sin investigar nada; los que tienen un multiplicador mayor que 0 contra su clase **[d]**. Tarda 4 s, 3 en la
  expansión **[d]**. Oculta a los suyos y a sus aliados de tierra y mar dentro de su vista, pero no a sí mismo ni a otro Poseidón. Se les descubre a 4
  celdas **[p]**, que es la distancia de otras unidades con sigilo **[d]**.
- **Furia** (259): estalla por orden o al morir, con su ataque a los enemigos a 3 celdas, edificios incluidos **[p]**. Los datos no traen radio.

Los templos no protegen de nada de esto **[p]**. Tampoco se concentran antes de lanzar, como los profetas **[p]**. El escudo y el pulso no cambian el daño de las
calamidades **[p]**.

## En el motor

- `src/calamidades.c` valida el sitio, el alcance y el poder de todas, y lleva la tormenta y el virus, que duran. Las demás son `instante`: anota el
  suceso y la partida aplica el efecto en `src/skirmish-robots.c`.
- Los tiempos van en `ee_sk_entity`: `escudo`, `escudo_resto`, `pulso`, `ausente` y `camuflado`. Una unidad `ausente` cuenta como si fuera a bordo: nadie la
  ve, la toca ni la encuentra.
- Una Furia que cae se apunta y estalla al final del paso; si tira a otra, esta estalla detrás.
- Sin religión no hay habilidades, ni Hades, ni Poseidón, y la partida es la de siempre, al bit.

**Dibujo.** Los gráficos son los que citan las filas y sus efectos: 791 (escudo), 785 y 789 (pulso), 788 y 802 (salto), 813 (resonador), 795
(tormenta) y 793 (virus). El teletransporte usa la luz 652, porque su gráfico (759) no tiene textura. Tamaños y ritmos, a ojo.

**Rival** **[p]**. Entrena un Apolo, un Hades y un Poseidón, y uno más de cada por cada 12 soldados. Van detrás de las oleadas. Escudan a los heridos,
lanzan el pulso y el resonador a grupos de tres o más, el virus a robots, la tormenta si hay algo volando y el salto al enemigo con más vida. No se
teletransporta ni hace estallar a las Furias.

**Pruebas.** `ee-religion DATA.ssa robots` y la regla «religion» de `ee-play --check --escaramuza`.

## Lo que se aparta de los datos **[p]**

Con los números de los ficheros, unas pocas habilidades decidían la partida. Medido y cambiado:

| Qué | Con los datos | Ahora |
|---|---|---|
| Salto temporal | Un Hades recarga 35 de poder en 12 s y cada salto duraba 90: tenía siempre 7 u 8 unidades fuera | 60 de poder, 20 s y 45 de descanso |
| Resonador | Mataba de un golpe a tanques y robots enteros, cada 25 s | Como mucho, media vida por golpe |
| Tempestad contra infantería | 12 veces su ataque: ocho acababan con 16 Guardianes en 5 s | 3 veces (`EE_SK_TEMPESTAD_VECES`); ningún otro robot pasa de 2,2 |
| Nanovirus | 1.800 de daño a cada robot contagiado | 900 |
| Poseidón | Un robot convertido cada 25 s | Uno cada 50 s |

El resto de daños, vidas y precios de los robots se compensan entre sí y siguen siendo los de los datos.

## Sin comprobar con una partida original

Cuánto para el escudo, cuánto más daño hace el pulso, los radios del pulso, del resonador y de la Furia, si alguna afecta a los propios y a qué distancia se
descubre a los camuflados. En la expansión, la bomba lógica (28), el camuflaje del Capitolio (31) y el control mental (26) son poderes de
civilización y no están hechos ([CIVILIZACIONES.md](CIVILIZACIONES.md)).
