# Los jugadores automáticos

Qué hace cada pieza, en qué fichero está y qué números son nuestros. Todo lo de aquí es decisión propia: no sale del
juego original ni de su descompilación. El plan de economía está en `include/ee/plan-ia.h`; los tipos de jugador, en
`include/ee/caracter-ia.h`.

Reglas que cumplen todas las piezas:

- Corren una vez por segundo de partida y por jugador, dentro de `ia_piensa()` (`src/skirmish-ia.c`).
- No guardan nada propio: deciden con lo que hay en el mapa y con el reloj de la partida. Por eso guardar y cargar no
  cambia lo que hacen.
- No tienen azar propio ni miran lo que su niebla no deja ver.
- Pagan y esperan lo mismo que el jugador: dan las órdenes por las mismas funciones.

## Dónde recolecta (`src/skirmish-ia.c`)

- Mira los recursos a 48 celdas de la capital y a 16 de cada depósito. Si de alguno quedan menos de 60 plazas libres, sigue buscándolo: la madera,
  doblando la distancia hasta que la encuentra; lo demás, por todo el mapa.
- Los recursos están ordenados por casillas de 16×16 (`src/fuentes.c`), que también usan el leñador que busca otro árbol, los pesqueros y la
  búsqueda de sitio para construir.

## Murallas (`src/ia-murallas.c`)

Solo las levanta quien las lleva en su tipo (`murallas`): la Defensiva.

- El cinturón es un rectángulo de celdas del marco del juego alrededor de la capital. Cada lado va entre 12 y 20
  celdas de ella, deja dentro sus edificios con 2 celdas de pasillo y escoge la línea en la que hay menos que levantar
  y menos sitios en los que no cabe (un árbol pesa como 4 celdas). El agua, los acantilados y los edificios cuentan
  como cerrados.
- Con 3 celdas de muralla propia en una línea, esa línea ya está elegida. Es lo que hace de memoria.
- Primero las puertas, una por lado, y luego los tramos, de 5 en 5 celdas. No empieza otro trozo hasta acabar el
  anterior, y así la piedra se gasta poco a poco. Empieza por el lado del enemigo que conoce.
- Una puerta necesita 2 celdas despejadas a cada lado, y ninguna obra posterior se pone delante.
- Si con el cinturón cerrado alguien que recolecta fuera tiene que dar un rodeo de más de 9 celdas, abre otra puerta,
  hasta 8.
- Trabajan 3 ciudadanos como mucho, y nadie con enemigos armados a la vista a menos de 10 celdas.
- En el plan va detrás de dos torres y delante de la época, con media economía hecha y la mitad de su defensa.
- Lo que cae se vuelve a levantar solo: es una celda libre más.

## Reparar y rematar (todos los tipos)

Cada 3 segundos:

- Repara lo que baja del 70 % de su vida: la capital, lo primero; las murallas, lo último. Un obrero a la vez, dos
  la Defensiva.
- Manda a un ciudadano a cada obra que se ha quedado sin obreros. Antes, si moría el que construía, la obra se
  quedaba a medias para siempre.

## Calamidades (`src/ia-calamidades.c`)

Cada profeta con poder para un terremoto mira, cada 2 segundos, los 8 edificios enemigos conocidos y las 8 unidades
enemigas a la vista más cercanos. Los edificios, hasta 40 celdas, o sin límite si hay una oleada en marcha; las
unidades, hasta 20. Para cada uno calcula cuánto perderían los enemigos ahí, en recursos, con cada una de las seis
calamidades.

| Calamidad | Alcance | Lo suyo, a más de | Quita de media | Sobre |
|---|---|---|---|---|
| Terremoto | 6 | 9 | 800 en el centro, un cuarto en el borde | edificios |
| Huracán | 5 | 9 | 1500 | barcos |
| Peste | 2 | 8 | 300; a los vecinos, un 40 % | gente |
| Malaria | 3 | 5 | no mata: cuenta un 20 %, y un 50 % con soldados suyos peleando cerca | gente |
| Volcán | 9 | 13 | 130, un 40 % como mucho | todo |
| Fuego | 4,3 | 9 | 1000; a los vecinos, un 40 % | edificios y barcos |

Las distancias son en celdas del juego. Las cifras de daño salen de las reglas de `src/calamidades.c`, simplificadas.

- Si a esa distancia hay algo suyo, de un aliado o de alguien en paz a lo que le haga daño, no la lanza.
- Lo que protege un templo conocido no cuenta, ni quien ya tiene ese mal, y no repite donde ya hay una igual.
- Gana la que más quita por punto de poder, con al menos 0,2 recursos por punto. A 40 celdas vale la mitad.
- Si la mejor aún no la puede pagar y es 1,5 veces mejor que la que sí, espera a tener poder.
- Tras un volcán, el profeta se aparta a 13 celdas. Los huracanes propios siguen al barco enemigo más cercano que ve
  y se apartan de los suyos.
- A un barco solo lo intenta si hay orilla a su alcance.

## Aviones y antiaéreos (`src/ia-aire.c`)

| Tipo | Aeropuertos | De ataque | Cazas | Antiaéreos |
|---|---|---|---|---|
| Estándar | 1 | 4 | 3 | 2 |
| Bélica | 1 | 8 | 2 | 1 |
| Pacífica | 1 | 2 | 4 | 4 |
| Defensiva | 1 | 3 | 5 | 6 |
| Comerciante | 1 | 4 | 3 | 2 |
| Religiosa | 1 | 2 | 2 | 2 |

Los aviones crecen con la escala del límite de unidades, como los soldados.

- El aeropuerto entra en el plan con la mitad de la defensa hecha y no más de dos obras a medias, y va delante entre
  los edificios que pide la época siguiente. Los tres primeros aviones de ataque van antes que la época; los demás,
  con lo que sobre.
- De cada tres aviones de ataque, uno es cazabombardero. No entrena aviones atómicos, porque dañan también a los
  suyos, ni helicópteros.
- Los cazas solo se piden si ve algo enemigo volando o conoce un aeropuerto o un portaaviones enemigo. Sin saberlo
  levanta uno de cada tres antiaéreos por si acaso; sabiéndolo, todos: junto a la capital y luego junto a lo suyo
  que no tenga otro a 9 celdas.
- Los bombarderos salen juntos, tres o los que tenga quien quiere menos, llenos y reparados. Van a por lo que más
  valga de lo que puedan destruir en cuatro pasadas, a no más del 70 % de su combustible. Los aeropuertos y lo que
  derriba aviones valen el doble; los barcos a menos de 60 celdas de su capital, el triple; con una defensa antiaérea
  a 10 celdas del blanco vale dos tercios, y con dos, la mitad.
- Los cazas interceptan lo que ve volar a menos de 60 celdas de su capital, dos por enemigo. Los cazabombarderos van
  a por los soldados que se acercan a 25; si no hay, acompañan a los bombarderos.
- Mejora la familia de la que más tiene, y la de sus aviones (desde tres) cuando lleva menos de la mitad de puntos que esa. En los aviones
  reparte también en el combustible, detrás del ataque.
- Quien todavía no ataca (la Pacífica sin motivo, la Defensiva antes de su hora) no bombardea, pero se defiende.

## Astillero, submarinos y portaaviones (`src/ia-flota.c`)

| Tipo | Submarinos | Portaaviones | Médicos |
|---|---|---|---|
| Estándar | 3 | 1 | 1 |
| Bélica | 4 | 1 | 2 |
| Pacífica | 2 | 0 | 2 |
| Defensiva | 3 | 0 | 2 |
| Comerciante | 5 | 1 | 1 |
| Religiosa | 1 | 0 | 1 |

- Quiere un astillero si ya tiene puerto y en ese mar ve barcos enemigos, conoce un puerto enemigo o tiene que
  cruzarlo. Lo pone a 16 celdas como mucho de su primer puerto.
- El astillero va detrás de la época y con toda su defensa hecha. Con más prioridad las partidas entre islas salían peor: la
  madera hace falta antes para puertos y transportes.
- Los dos primeros submarinos y el portaaviones van delante de la época en cuanto tiene la mitad de la defensa. Si hay que cruzar el
  mar y ya ha salido una oleada, van con los transportes. Los demás submarinos esperan a que le sobre.
- Si quiere un barco de guerra del puerto y ya tiene más que submarinos, el turno es del astillero.
- Sin barcos enemigos a la vista hace dos submarinos; con ellos, los de la tabla. Atacan al barco que vean a menos de
  60 celdas; si no hay, de dos en dos acechan a 9 celdas del puerto enemigo que conozcan. Con menos del 40 % de vida
  vuelven a su puerto.
- El sitio del astillero lo busca cada 10 segundos.
- El portaaviones se queda en casa y lleva cuatro aviones, que atacan como los cazabombarderos y salen por su cuenta
  si hay tres listos. La mitad son versiones B, que solo están listas con sus tres bombas. Mejora su blindaje si le sobra cuatro veces lo que cuesta.
- No construye submarinos nucleares: su misil daña también a lo propio.

## Embarcar y recoger a la tropa (`src/ia-mar.c`)

- **Isla vacía.** Si tiene tres soldados o más parados en otra tierra donde no conoce a ningún enemigo y no queda nada por explorar, manda
  a por ellos los transportes vacíos. Si no tiene puerto o transporte, los hace. Con otra costa enemiga conocida siguen hacia ella; si no
  la hay, vuelven a casa.
- **Población llena.** Si necesita un transporte y no tiene ninguno, deja de encargar soldados y ciudadanos cuando ya no cabrían ellos y el
  transporte. Antes podía llenarse de tropa y no salir nunca de la isla.
- **Cuándo no ataca.** En algunos escenarios el jugador empieza por encima de su tope de población («león marino», «nuestra hermandad»), y no
  puede hacer nada hasta perder unidades. En otros no hay en su tierra comida o madera a su alcance («el arrepentimiento», «la guerra
  relámpago»).

Medido con todos los jugadores automáticos y niebla «por explorar», antes y después:

| | Islas generadas, 45 min, épocas 10 y 12 | Escenarios con agua, época 10 (47 jugadores en islas) |
|---|---|---|
| Jugadores con submarinos | 0 → 10 | 5 → 15 |
| Jugadores con portaaviones | 0 → 3 | 2 → 3 |
| Oleadas | 81 → 79 | 165 → 220 |
| Jugadores que atacan | todos (26 y 25) | 33 → 35 |

En las islas generadas la tropa pasa un 11 % menos de tiempo en tierra enemiga: parte de lo gastado va ahora a la flota.

## El espacio (`src/ia-mar.c`)

En los mapas sin agua y con espacio, su «mar» es el vacío y su puerto, el Muelle espacial. Lo levanta en la época Espacial y solo si a pie no
llega a nadie: hace transportes, busca «playa» en el borde y desembarca como entre islas, con hasta cuatro naves de guerra. No hay pesca ni
comercio, y no usa torretas ni portaaviones espaciales. En la prueba, con 40 celdas de vacío por medio, desembarca a los 151 segundos.

## Médicos (`src/ia-flota.c`)

Con su defensa hecha entrena los de la tabla. Van a 3 celdas por detrás de los que atacan y vuelven a casa cuando no
hay ataque; al herido van solos. No cuentan como soldados. Entre islas no los entrena, porque no embarcan.

## Héroes y maravillas (`src/ia-maravillas.c`)

- **Héroes.** Con 8 soldados encarga los que le falten, de uno en uno y solo si la capital tiene como mucho un encargo, para no parar los ciudadanos.
- **Maravilla.** De una en una, con 6 ciudadanos, cerca de la capital y con su defensa hecha. Si dan la victoria, en cuanto puede pagarla; si no,
  solo una, que le sirva y con el doble de su precio. Nunca elige el Faro por su poder: no mira el agua para decidir nada.
- **La del rival.** Si a un enemigo le corre la cuenta atrás, sale con 5 soldados en casa sin dejar guardia y va primero a por la maravilla.
- **Grito de guerra.** Lo lanza donde haya varios enemigos juntos.

## Mercado y base de misiles (`src/ia-poderes.c`)

Solo los usa quien tiene ese poder de civilización, suyo o robado.

- **Obra.** Levanta uno de cada con su defensa hecha, sin otras obras a medias y con lo que no aparta para otra cosa.
- **Mercado.** Un cambio por segundo como mucho. Compra lo que más le falta para lo que está juntando, mientras el lote no pase de 200 de oro. Si
  no le llega el oro, vende lo que más le sobre: a partir de 300 por encima de lo apartado y del lote, y a 40 de oro o más. Sin prisa, solo a
  partir de 1500, y a 80 o más. Con mercado puede esperar también a lo que no hay en el mapa.
- **Blanco del misil.** Mira cada 3 segundos, solo si ya le toca atacar. Va contra el edificio enemigo que conoce donde más se pierda, contando lo
  que hay a 3,5 celdas: al menos 400 recursos (una capital cuenta 2000). Tras lanzar encarga el siguiente, hasta dos entre listos y en cola.
- **A quién no.** No lanza si a esa distancia y 5 celdas más hay una unidad suya, de un aliado o de alguien en paz a quien ve (con los edificios,
  1 más), si una unidad suya va hacia allí, o si ya va otro. Si hay alguien en paz, además tiene que estar viendo el sitio entero: lo de quien está en paz
  solo lo sabe si lo ve. Aun así puede pasarle a quien vaya oculto o llegue mientras vuela el misil.
- **Baterías.** No tira donde alcance una batería antimisiles que esté viendo.

La IA no usa la ocultación del Capitolio, los cruzados para convertir ni los demás poderes que piden una orden.
