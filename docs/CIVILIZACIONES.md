# Civilizaciones en la partida

Qué hace en la escaramuza la civilización de cada jugador: sus mejoras y su poder. Lo marcado **[d]** se ha leído en los datos del juego, **[g]** sale del
manual o de la guía oficial de *The Art of Conquest* y **[p]** es propio. El formato de los ficheros está en [FORMATOS.md](FORMATOS.md); el visor y el
constructor, en el [punto 20 del manual](MANUAL.md#20-civilizaciones).

## Elegirla

En **Jugadores y bandos**, una por jugador: ninguna, al azar, las creadas por el usuario y las del juego. Sin civilización la partida es la de siempre, al
bit. Desde la línea de órdenes: `ee-play --menu CARPETA --civs "Babylon,,?"`, una por jugador y separadas por comas; vacía, ninguna; `?`, al azar.

## Las mejoras

Cada una es un porcentaje **[d]** para los objetos del conjunto de su categoría **[d]**. Se calcula sobre el dato del objeto y se suma a lo investigado y a los
puntos de mejora **[p]**.

| Mejora | Cómo se aplica |
|---|---|
| Vida, ataque, velocidad, alcance, armadura, tiempo de vuelo | Sobre el valor del objeto. El alcance no cambia a quien pelea cuerpo a cuerpo **[p]** |
| Cadencia | Más golpes por segundo, con el mismo daño en cada uno |
| Menos coste | Cada recurso, redondeado a la unidad **[p]** |
| Menos tiempo | Entrenar y construir |
| Área | Agranda el radio de la explosión **[g]** |
| Recolección | Más ritmo con ese recurso; la pesca, a los barcos de pesca |
| Población | Sobre la parte del límite que toca al jugador |
| Combate en montaña | Más daño al atacar cuesta abajo **[g]**, con 0,5 de desnivel o más **[p]**. Ni lo que vuela ni contra lo que vuela **[p]** |
| Resistencia a la conversión | Convertir a sus unidades cuesta más **[g]**: el tiempo se alarga en ese porcentaje **[p]** |

Quien cambia de dueño pasa a tener las del nuevo **[p]**. El rival las usa sin saberlo: paga lo que le cuesta y pelea con lo que tiene, pero no cambia de
planes según su civilización.

## Los poderes

Solo existen en *The Art of Conquest*. De los 23 se aplican veintidós. Las del juego tienen uno; las creadas por el usuario, dos como mucho **[p]**.

| Poder | Civilización | En el motor |
|---|---|---|
| Flechas ardientes (38) | Antigua Grecia | Los arqueros simple, compuesto y largo reúnen 4 de poder por segundo, hasta 100, y con 50 incendian el edificio o el barco (conjunto 83) al que tiren: pierde de 5 a 10 de vida cada 4 s durante 70 s, y en cada golpe hay un 5 % de contagiar a otro a 4,3 celdas, que pierde de 10 a 30 cada 2 s durante 35 s (filas 23 y 24 de `dbcalamity.dat`) **[d]**. Lo hacen solos en cuanto pueden, no lo que ya arde, y el fuego no pasa a lo de quien lo prendió ni a sus aliados **[p]**. No cambian de tipo: su versión ardiente (726, 729 y 733) tiene los mismos números **[d]** |
| Esclavitud (39) | Imperio asirio | Al morir ciudadanos enemigos, a manos de quien sea, sale un ciudadano del Capitolio si queda población **[g]**. Los cinco primeros, por una muerte cada uno; los cinco siguientes, por dos; y así **[p]** |
| Torre de sacerdotes (40) | Babilonia | Desde la época I los ciudadanos levantan la torre (objeto 752) por 100 de madera y 60 de oro, en 50 s **[d]**. Convierte ella sola a los enemigos que tiene a su alcance, de uno en uno, o al que se le mande **[g]**: 5 celdas de alcance, 1,5 s por persona (el tiempo se multiplica como el de un sacerdote), 100 de poder por conversión y 6 por segundo **[d]**. No puede con quien ampara una universidad **[g]** ni, sin la imprenta y los misioneros, con religiosos y edificios **[d]**; a los edificios, solo si se le manda **[p]**. Cada mejora de las torres le da un 20 % de vida y las de la época III, VI, VIII, X y XV, una celda más **[d]** |
| Cruzados (41) | Francos | De la época IV a la VII **[g]**, las espadas cortas y largas, la caballería de bronce y los caballeros salen en su versión cruzada (objetos 742 a 745), con los mismos números y precios, y sus mejoras son las tecnologías 4080, 6079 y 6094 en vez de las normales **[d]**. Además convierten: 4 celdas de alcance, 6 s por persona, 100 de poder por conversión y 3 por segundo **[d]**, y el resto como un sacerdote. Solo lo hacen si se les manda; si no, pelean **[p]**. No pueden con religiosos ni edificios: la imprenta y los misioneros no los nombran **[d]** |
| Fanatismo (42) | Corea | La infantería elegida pierde algo de vida y pega más durante un rato **[g]**. Los datos no traen ninguna cifra: son el 20 % de su vida máxima, un 25 % más de daño y 30 s **[p]**. Vale para los del conjunto 157 **[d]** que tienen ataque, sin ciudadanos ni religiosos; no se suma y no mata a quien lo pide **[p]** |
| Emisarios (43) | Reino de Israel | Los sacerdotes van ocultos **[g]** y se les descubre como a las demás unidades con sigilo **[p]** |
| Exploración (44) | Inglaterra | 50 celdas más de vista **[d]** en capitolios y centros de ciudad. La guía la da de la época VI a la X; los datos no traen ese límite y no se aplica |
| Seguro (45) | Roma bizantina | Al perder una unidad o un edificio vuelve el 10 % de su coste **[d]**. Lo que está en obras no cuenta **[p]** |
| Metalurgia (46) | Reino de Italia | Si falta oro se paga con hierro, y al revés **[g]** |
| Minería avanzada (47) | Rusia | Caben siete ciudadanos **[d]** en cada fuente de piedra, oro, hierro y forraje **[g]**; en las demás, los seis de siempre. Cuentan los de todos los jugadores que trabajen en ella |
| Camuflaje (49) | Francia | Las unidades del conjunto 162 **[d]** se ocultan tras 10 s quietas **[g]** y se ven al moverse o atacar |
| Bundeswehr (50) | Alemania | De la época IX a la XII, los ciudadanos elegidos pasan a ser partisanos al momento, por 40 de hierro cada uno (tecnología 9094) **[d]**. Conservan el daño en proporción y pierden lo que lleven encima **[p]** |
| Comandos SAS (51) | Gran Bretaña | Desde la época X los entrena el cuartel, por 40 de oro y 40 de hierro, en 40 s (objeto 771) **[d]**. Con 50 de poder (4 por segundo, hasta 100) van hasta un edificio enemigo del conjunto 101 y le ponen una carga que estalla sola: 1500 de daño en 2 celdas (fila 29 de `dbcalamity.dat` y objeto 773) **[d]**. Que tarde los 1,5 s de esa fila, y que quepa una carga a la vez en cada edificio, es suposición **[p]**. Cruzan el agua a nado **[g]**, igual de deprisa que andando **[p]** |
| Paracaidistas (52) | Italia | Desde la época XI el aeropuerto hace el avión (objeto 737) por 320 de comida, 100 de oro y 320 de hierro, en 80 s, con ocho plazas y 30 s de vuelo **[d]**. Sale en cuanto el aeropuerto tiene punto de reunión, suelta allí ocho soldados y, si lo derriban, se pierden; si se queda sin combustible, los suelta donde esté **[g]**. También va a donde se le mande, los soldados son marines o la mejora que se tenga, el avión solo sirve una vez y ocupa la población de los ocho **[p]** |
| Mercado (53) | Estados Unidos | Desde la época X, por 500 de madera y 250 de piedra **[d]**, los ciudadanos levantan el mercado (objeto 801). Con uno terminado se cambian comida, madera, piedra y hierro por oro, y comprar mucho de algo lo encarece **[g]**. Lotes de 100, a 110 de oro al comprar y 90 al vender; cada lote mueve el precio base 4, entre 20 y 500, y vuelve a 100 a razón de 0,1 por segundo **[p]** |
| Ciberninja (54) | Japón | Desde la época XV los entrena el cuartel, por 50 de comida, 100 de oro y 100 de hierro, en 30 s (objeto 748), y van ocultos como los francotiradores **[d]**. Con 75 de poder lanza a 7 celdas una bomba lógica que deja parado 150 s un edificio enemigo del conjunto 101 (fila 28) **[d]**: ni dispara, ni entrena, ni investiga, y lo que tuviera a medias espera **[p]**. Las murallas y las obras no valen, ni lo que ya está parado **[p]** |
| Base de misiles (55) | Novaya Russia | Desde la época XIII, por 2000 de madera, los ciudadanos levantan la base (objeto 749), que hace misiles de 1000 de oro y 1000 de hierro en 25 s y guarda hasta cinco **[d]**. Cada uno hace 20 000 de daño en 3,5 celdas, a 99 celdas de distancia **[d]**, y a los propios también **[p]**. Entre uno y otro pasan 30 s **[g]**. Solo los derriba la batería antimisiles (741): es la única con un multiplicador contra la familia 55 **[d]**; acierta siempre, uno cada 3 s, dentro de su alcance **[p]**. Se lanzan como los de los submarinos |
| Ocultación (56) | Fuerzas Rebeldes | Con 75 de poder, un Capitolio tapa durante 45 s lo suyo y lo de los aliados que tenga a 10 celdas de sus paredes: unidades, edificios y defensas. Reúne 3 de poder por segundo (filas 31 de `dbcalamity.dat` y 46 de `dbareaeffect.dat`, conjunto 81, que es todo; tecnología 1087) **[d]**. Lo tapado pelea y no se le puede apuntar; si comparten zona varios Capitolios, la lanzan también los que tengan poder bastante **[g]**. Ni de cerca ni al atacar se descubre; lo que estalla al lado sí le da; el poder máximo es 100, no se reúne mientras tapa, y un Capitolio parado por el ciberninja deja de tapar **[p]**. Quien guardaba recuerdo de un edificio y no ve el sitio lo sigue recordando **[p]**. Sin reglas de mapa no se nota, como los demás camuflajes |
| Adaptación (57) | Austria | Al convertir un asentamiento o un centro de ciudad se le roba algo a su dueño, que no lo pierde: primero sus poderes y después un avance al azar que falte; el centro vuelve a ser un asentamiento **[g]**. El avance tiene que ser de una época a la que se haya llegado y con lo que pide ya investigado **[p]**. Para estos dos edificios basta con la época III, sin investigar la conversión de edificios **[g]** |
| Expansionismo (58) | Imperio otomano | El asentamiento terminado ya es un centro de ciudad **[g]** |
| Conquistadores (59) | España | 10 celdas más de vista para la caballería de la tecnología 1039 **[d]**. Falta el aumento temporal |
| Fabricación inmediata (60) | China | Un edificio de los que entrenan, y solo uno a la vez, puede entregar al momento lo que se le pide, con recargo; al activarlo se vacía su cola, y no se puede en los cinco primeros minutos **[g]**. El recargo es de la mitad del precio y lo que había en cola se devuelve **[p]** |

El otro **todavía no hace nada**; el visor lo avisa.

| Poder | Qué falta |
|---|---|
| Senderos (48) | Nada que cruzar: en este motor ni los árboles ni los acantilados cortan el paso a nadie. Tendría efecto si algún día lo cortaran; la tecnología 1046 lo da al conjunto 157 **[d]** |

## En el motor

- `src/skirmish-civ.c`: `ee_sk_set_civs()` da los datos y `ee_sk_set_civ()` la de cada jugador, antes de `ee_sk_reset()`. `ee_sk_civ_part()` dice cuánto
  mejora un objeto y `ee_sk_civ_power()` si el jugador tiene un poder.
- `ee_sk_team_cost()` y `ee_sk_team_time()` dan el coste y el tiempo de cada jugador; `ee_sk_object_cost()` y `ee_sk_object_time()`, los del juego.
- `ee_sk_source_slots()` da las plazas de una fuente para un jugador; la IA también cuenta con ella.
- `src/skirmish-poderes.c`: los poderes con órdenes propias (`ee_sk_market_*`, `ee_sk_set_instant`,
  `ee_sk_order_enlist`, `ee_sk_order_fanatic`,
  `ee_sk_order_sabotage`; los misiles, con `ee_sk_order_missile`; lo robado, `ee_sk_stolen`). Lo que solo da un poder tiene su regla en `de_poderes`
  (`src/skirmish.c`), que se añade detrás de las demás si alguien lo lleva: `ee_sk_power_of()` dice de cuál es un objeto.
- El panel de `ee-play` dice si un edificio está parado o arde, los misiles de una base, el poder de comandos, ninjas, arqueros, torres de sacerdotes y Capitolios, lo que
  le queda a la ocultación y el fanatismo. Vender en el mercado, la fabricación inmediata, alistar, el fanatismo, el sabotaje y la ocultación (`ee_sk_order_cloak`) tienen su función, pero **todavía no tienen tecla ni botón**.
- `EE_ANDA_NADA` (`src/paths.c`): la clase de camino de los que nadan; solo se calcula para quien los tiene.
- `ee_civ_poder_se_aplica()` dice qué poderes funcionan.
- Guardado: la sección `CIVI` ([GUARDADO.md](GUARDADO.md)) lleva la civilización entera, así que borrar o cambiar una propia no estropea sus partidas.
  La `PODE`, que va detrás, lleva lo de cada jugador que cambia durante la partida (los precios del mercado y lo robado); sin ella se empieza de cero.

**Pruebas.** `ee-civ DATA.ssa --partida` comprueba cada mejora y cada poder contra los datos; «guardado civilizaciones», en `make verifica`, guarda y carga
una partida de cuatro; y `ee-play --check --menu` las elige, juega y reinicia.

## Sin comprobar con una partida original

Si los porcentajes se suman a lo investigado o se multiplican, el redondeo de los costes, el desnivel del combate en montaña, cuánto alarga la conversión la
resistencia, el escalón de la esclavitud y si la exploración caduca con la época.
