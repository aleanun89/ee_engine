# Reglas del juego y qué cumple el motor

Resumen propio, sacado de leer los manuales de Empire Earth y de The Art of Conquest y la guía oficial de estrategia (no están
en el repositorio). Las cifras que usa el motor no se copian de ahí: se leen de los
`.dat` del juego, y los manuales sirvieron para saber qué significa cada campo.

Estado: **sí** (el motor lo hace), **parte** (falta lo que se dice) o **no**.

## Economía y ciudad

| Regla | Motor |
|---|---|
| Cinco recursos: comida, madera, piedra, oro y hierro | sí |
| El ciudadano carga lo que puede y lo lleva al asentamiento, centro de ciudad o capitolio más cercano | sí; carga 15, del campo `+780` |
| Seis mineros como mucho por mina; las minas casi no se agotan | sí, en todas las fuentes |
| Granjas alrededor de un granero, con un ciudadano por campo | sí: se colocan solas en los ocho huecos, y también valen sueltas; las trabaja solo su dueño, y poblar el granero sube la cosecha |
| Pesca con barcos y muelle | sí: el puerto se levanta en la orilla y los pesqueros descargan en él; el banco da lo que dicen los datos |
| Mejorar la recolección investigando | sí: las 27 técnicas; cada una resta su parte del tiempo inicial (suposición) |
| Avanzar de época pide un centro de ciudad o capitolio, dos edificios nuevos, recursos y tiempo, y se puede cancelar | sí; qué edificios cuentan es una suposición. Quien no tiene centro ni forma de levantarlo está exento |
| Los dos primeros avances de la partida cuestan menos | sí, la mitad y el 80 %, de los datos; igual para el rival |
| Al agotarse un árbol, el leñador sigue con otro cercano | sí, y lo mismo en las demás fuentes |
| Más ciudadanos en una obra la acaban antes | sí |
| Los ciudadanos reparan edificios gastando recursos | sí; arreglarlo del todo cuesta la mitad que levantarlo y tarda lo mismo (suposición) |
| Anular unos cimientos sin empezar devuelve todo; con la obra empezada, una parte | sí: devuelve la parte sin hacer (la proporción es una suposición). Lo que está en cola, unidades e investigación, se devuelve entero |
| Cada edificio entrena sus unidades, de una en una, y salen de él | sí: cada edificio (y cada portaaviones) lleva su cola de hasta 40 encargos y su punto de reunión. Con varios seleccionados, cada encargo va al de menos trabajo pendiente; si el edificio cae o cambia de dueño, se devuelve entera. Los topes de población y de puestos de avión cuentan lo encargado. El rival sigue las mismas reglas |
| Asentamiento → centro de ciudad (5 dentro) → capitolio (15 en total), poblándolos con ciudadanos, que ya no salen ni cuentan como población | sí, con `H`; el rival lo hace cuando le compensa |
| Cada ciudadano de dentro mejora lo que se descarga allí de piedra, oro y hierro, con la mina pegada al depósito | sí; cómo se combinan los porcentajes es una suposición |
| El límite de población se reparte entre los jugadores; **las casas no lo suben, suben la moral** | sí (500 unidades en el mapa; se elige de 100 a 9000 en el menú o con `--limite-unidades`) |
| La moral de casas y centros de ciudad hace que las tropas aguanten más | sí: un 10 % por punto, hasta 4 en el Capitolio y 2 en el centro de ciudad |
| La caballería cuenta como dos de población | sí |
| Hospital, muelle y aeropuerto curan lo suyo en su zona; templo y universidad protegen de calamidades y conversiones | sí: el aeropuerto, el puerto (a 6 celdas) y el hospital, que mejora al investigar; puntos por segundo y radio, por contrastar. También curan a los aliados (regla propia). El templo protege solo de las calamidades y a cualquiera; la universidad, solo de las conversiones y a su bando |
| Elegir la época en la que empieza la partida | parte: se elige en el menú, o cada pueblo del escenario en la suya, con las mejoras de unidades y torres anteriores ya dadas (suposición); las demás se investigan |
| Elegir las reservas iniciales y la dificultad del rival | parte: normales, por 3 o por 10 (cantidades propias) o cuatro de las originales, y rival activo o que solo se defiende |
| Los edificios cambian de aspecto al avanzar de época | sí, con los datos de cada época |
| La vida de los edificios y del ciudadano crece con mejoras que se investigan | parte: universidad (edificios) y hospital (gente); las mejoras de visión y otras sin interpretar no se ofrecen |

## Combate

| Regla | Motor |
|---|---|
| Cada unidad tiene vida, ataque, cadencia, alcance, visión y velocidad propios | sí, de `dbobjects.dat`; la escala de velocidad es provisional |
| Unas unidades hacen más o menos daño a otras según su clase, y algunas no pueden atacarse | sí, de `dbfamily.dat` |
| Cinco armaduras: choque, punzante, flecha, bala y láser | sí; la fórmula (resta por golpe, mínimo 1) es una suposición |
| Mejorar atributos de una unidad, hasta diez pasos | sí: clic en la casilla de la estadística, para toda la familia. Los porcentajes son los de `dbupgrade.dat`. Cada mejora gasta un punto (el manual dice que dos, menos la armadura; no se ha encontrado en los datos). El precio, la mitad de la unidad o entera para la vida, es propio |
| Mejoras «Equilibradas», por defecto (regla propia) | 20 puntos, 15 s, precio que crece al repetir y, del 11 al 20, menos subida y unidades nuevas hasta un 20 % más caras. «Clásicas»: 10 puntos, al momento y a precio fijo |
| Al investigar una mejora de clase, la unidad nueva sustituye a la vieja y las que ya hay se convierten | sí; conservan la proporción de vida (suposición) |
| Torres que mejoran con la época y antiaéreo que pasa a torre de misiles | sí, con las mejoras de la capital |
| Taller de asedio, fábrica de tanques, fábrica y laboratorio cibernéticos | sí; sin torres de asedio |
| Los médicos curan a la gente, y el Apolo a los robots | sí; en reposo van solos al herido que tengan a 10 celdas (distancia propia) |
| Área de efecto de bombas y artillería | sí, con daño completo en todo el radio (sin comprobar si se atenúa) |
| Atacar en movimiento con Ctrl, patrullar, explorar, formaciones y comportamiento | parte: atacar en movimiento, patrullar, explorar, comportamiento y una formación casi cuadrada; escoltar es propio. No se puede elegir formación |
| Aviso de ataque y salto a él con la barra espaciadora | sí; avisa solo de lo que no se ve en pantalla |
| Las murallas paran proyectiles; la puerta se abre a los propios y se cierra ante el enemigo, y se puede bloquear | sí: el tiro recto se lo lleva la muralla de cualquier enemigo que haya por medio, y ahí va también la flecha que se ve; el parabólico y las flechas pasan por encima con 1 de alcance menos (regla propia). Las propias y las de los aliados no estorban (suposición). La puerta se bloquea con `M` |
| La puerta se hace eligiendo la muralla, sin ciudadanos | parte: aquí la levantan ciudadanos |
| Los sacerdotes convierten y los profetas lanzan calamidades, gastando poder | sí, las seis del juego base; el tiempo de conversión y parte del daño son propios ([RELIGION.md](RELIGION.md)) |
| Los robots gastan poder en sus habilidades: escudo, pulso, salto en el tiempo, teletransporte, resonador, tormenta y virus | sí; parte de las cifras son propias ([ROBOTS.md](ROBOTS.md)) |
| El Poseidón convierte robots y oculta a los suyos; la Furia estalla | sí; los radios son propios |
| Cambiar de aliados durante la partida, si no se bloquean los equipos | sí, con la opción «Alianzas: Libres». En el original cada uno decide solo por su lado; aquí aliarse pide el acuerdo de los dos y romper da un minuto de tregua |
| Mandar recursos a cualquiera, con una comisión que baja la Ley comercial | sí: un 50 % aparte de lo que se manda, y un 25 % con la Ley comercial. La cifra se deduce de los datos: la ley resta 0,25 y su texto dice «-50 %» |
| Cada civilización tiene sus mejoras | sí, todas; cómo se suman a lo investigado es propio ([CIVILIZACIONES.md](CIVILIZACIONES.md)) |
| Poderes de civilización de la expansión | parte: ocho de 23 |
| Héroes: los guerreros dan moral a los de alrededor; los estrategas curan y tienen el grito de guerra | sí; uno de cada clase a la vez (propio: el juego tiene un tope, pero no se ha leído cuál) |
| Las maravillas dan un poder a su dueño, que se pierde al caer | sí, las siete ([detalle](#héroes-y-maravillas)) |
| Se puede ganar teniendo en pie un número de maravillas durante un tiempo; los aliados las comparten | sí, si se elige al preparar la partida |

### Héroes y maravillas

Lo que hace cada maravilla sale del manual y de los datos; las cifras marcadas con * son propias, porque no se han encontrado en los datos.

| Maravilla | Poder | Cifra |
|---|---|---|
| Torre de Babilonia | los sacerdotes convierten a varios a la vez | hasta 4 más*, a 4 celdas* del primero |
| Puertas de Ishtar | más vida a murallas, puertas y torres | +50 %*; dos no suman |
| Faro de Alejandría | revela el agua y lo que haya en ella, también lo sumergido | 40 celdas* |
| Coliseo | más población propia y menos de cada enemigo | 10 %* de la parte de cada uno; nadie baja de la mitad* |
| Biblioteca de Alejandría | se ven todos los edificios enemigos | |
| Templo de Zeus | las unidades se curan solas | 1 punto por segundo* |
| Estación orbital (expansión) | moral a todas las naves | +3, de los datos |

- **Coste**: 500 de madera y 500 de piedra, más 500 de oro (Coliseo, Babilonia y Biblioteca) o 500 de hierro (Ishtar, Faro y Zeus). La estación, 2000 de madera, 2000 de oro y 1000 de hierro. 900 s de obra para un ciudadano. Todo, de los datos. El manual dice que sube en épocas posteriores; no se ha
  localizado en los datos y no se aplica.
- **Victoria**: 10 minutos* seguidos, o los que se elijan al preparar la partida (de 2 a 60), con las que se hayan pedido. Si cae una o cambian los aliados, la cuenta vuelve a empezar. Valen repetidas.
- **Marcadas en el minimapa** (propio): todas, de cualquiera y desde que se empiezan, con aviso de quién y en qué parte del mapa.
- **Mientras corre la cuenta**, todos ven dónde están esas maravillas aunque haya niebla (propio).
- **Moral de los guerreros**: +2 a 7 celdas, de los datos. No se suma a la de la ciudad: vale la mayor.
- **Grito de guerra**: 75 de poder; los enemigos de alrededor reciben un 25 % más de daño durante 90 s, el mismo efecto que el pulso iónico según los datos.

## Movimiento

| Regla | Motor |
|---|---|
| Las unidades de tierra no cruzan el agua ni el espacio; los barcos van solo por agua y las naves espaciales, por el espacio | sí. Es agua lo que queda por debajo de cota 0, y espacio, el terreno de tipo 79 |
| Los edificios terminados cortan el paso | sí; granjas, pistas, minas y banderas, no |
| Las aeronaves pasan por encima de todo | sí |

Cómo lo resuelve el motor. Son decisiones propias, sin contrastar con el juego:

- **Encerrado**: a quien le terminan un edificio encima sale solo. Entre edificios propios sin hueco, se pasa. Entre los del
  rival, solo se sale echándolos abajo, con una orden de ataque.
- **Destino inalcanzable**: la unidad va a la celda libre más cercana y se para. Si se le manda atacar algo a lo que no puede
  llegar ni disparar, se queda parada.
- **Islas**: el rival solo ataca lo que puede alcanzar. Con las capitales en tierras separadas manda sus oleadas en barco; si
  no hay costa donde desembarcar, se queda en casa y sigue creciendo.
- **Formación**: tantas columnas como la raíz del número de unidades, a 0,9 celdas, con la última fila centrada. Las unidades
  propias que se pisan se separan poco a poco.
- **Comportamientos**: agresivo, defiende y mantiene. Los nombres son los del original; las distancias, propias (8 celdas más su alcance
  desde su puesto).
- **Avanzar atacando y patrullar**: atacan a quien se encuentran, lo persiguen hasta 12 celdas y vuelven a su camino. La
  patrulla va y viene entre el punto elegido y donde estaba cada unidad; los aviones repostan y siguen.
- **Tiros y murallas**: con orden de atacar, quien tira recto busca por dónde rodear la muralla y, si no lo hay, la echa abajo. En
  reposo tira contra ella. Una puerta abierta deja pasar los tiros por el hueco.
- **Cancelar**: ninguna secuencia de encargar y cancelar gana recursos. Una puerta en obras cancelada vuelve a ser muralla, con
  la vida que tenía.

## El mar

| Regla | Motor |
|---|---|
| El puerto va en el agua, pegado a tierra | sí; en los escenarios, 228 de 234 tienen toda la huella en el agua y 230 tocan tierra |
| Pesqueros, transportes y barcos de guerra salen del puerto y se mejoran investigando en él | sí; avanzar de época no cambia un barco, investigar su mejora sí, también lo que está pescando, navegando o cargado |
| Los transportes llevan tropas y se hunden con ellas | sí; las plazas son las de los datos (10, 10, 12 y 14). Cada unidad ocupa las de su población (`+428`): un jinete, dos |
| Subir y desembarcar | sí; se sube a 3 celdas y se baja a 4 de la orilla, de uno en uno cada 0,3 s (cifras propias) |
| Cada clase de barco pega más o menos según a quién | sí, con las familias de los datos: las galeras, contra edificios (395 %), y las fragatas, contra barcos |
| Astillero en la orilla (Atómica I), con submarinos, portaaviones y helicópteros Sea King | sí |
| Submarinos ocultos bajo el agua | sí: solo los descubre quien puede atacarlos (fragatas, submarinos de ataque, torres, Sea King). Quedan a la vista 5 s al atacar (cifra propia). Desde la línea de órdenes, sin `--exploracion`, se ven siempre |
| Submarinos nucleares (133 y 134) con su misil | sí, con las cifras de los datos; se lanza a mano (`L` y clic). Daña también a los propios (`EE_MISIL_DANA_PROPIOS`), igual que las bombas de los bombarderos atómicos (70, 217 y 87); a lo que vuela, no. La IA no los construye |

## El espacio (The Art of Conquest)

| Regla | Motor |
|---|---|
| El Muelle espacial se construye en el borde entre la tierra y el espacio | sí: toda la huella en el espacio y tierra firme al lado. De los 5 de los escenarios, 1 lo cumple entero, 2 tienen una celda en tierra y 2 están en tierra, junto al borde |
| La Torreta espacial, también | sí. En los escenarios casi todas flotan en el espacio, muchas lejos de tierra; aquí se exige el borde para que el ciudadano llegue |
| El muelle hace naves capitales, corbetas, transportes y portaaviones, y las repara | sí, con los costes, vidas y ataques de los datos; repara 30 por segundo a 9 celdas |
| Las naves solo van por el espacio | sí; los cazas, como los helicópteros, por todas partes |
| El portaaviones fabrica cazas espaciales | sí; no tienen tiempo de vuelo en los datos, así que ni gastan combustible ni usan hangar. No se aplica ningún máximo por portaaviones (en `+432` lleva 15) |
| El transporte lleva unidades de tierra entre planetas | sí: 30 plazas |
| Los meteoritos dañan las naves | no |

### Niebla de guerra

| Regla | En el motor |
| --- | --- |
| Cada unidad y edificio ve hasta su línea de visión | sí, la de los datos (`+136`) y sus tecnologías (3055, 6003 y 9012); un edificio mira desde sus paredes y el relieve no tapa (suposiciones). Los portaaviones y los aviones ven más que en los datos: ×4 los del mar, ×2 el espacial y ×1,6 los aviones (valores propios) |
| Exploración al empezar: por explorar, explorado o todo visible | sí, en el menú y con `--exploracion`; en «Por explorar» se conocen 16 celdas alrededor de cada centro (cifra propia) |
| Los edificios enemigos se recuerdan como se vieron | sí, y se pueden atacar; no se sabe si han caído hasta volver a verlos |
| Lo que no se ve no se ataca ni se persigue | sí; quien pierde a su enemigo va hasta donde lo vio por última vez |
| Se construye solo en lo explorado | sí (regla propia) |
| El rival juega con la misma niebla | sí: explora, busca primero enfrente de su capital y ataca lo que ha visto |

### Comercio entre puertos (regla propia)

En los datos del juego no hay ni mercantes ni rutas: todo lo de este apartado lo decide el motor.

- **El mercante** sale del puerto por 150 de madera y 45 segundos. Va al puerto lejano, carga 4 segundos el recurso elegido, vuelve
  y lo entrega. No gasta otro recurso: comerciar crea mercancía, no la cambia.
- **Qué trae**: comida, madera, piedra, oro o hierro. Se cambia en marcha y vale desde la siguiente carga.
- **Cuánto**: con D celdas de agua entre los puertos, 0,10 · D · (1 + D/400) de oro o hierro por viaje; de comida, un 30 % más; de madera,
  un 35 % más, y de piedra, un 40 % menos. Por debajo de 20 celdas no hay ruta y desde 200 ya no crece.
- **Tres barcos por ruta**: con más se reparten lo mismo.
- **Riesgo**: si cae uno de los puertos, el barco busca otro propio que sirva y, si no hay, se para y avisa. Hundido, pierde la carga.
- **Evolución**: su vida es la del transporte que tenga investigado el equipo y su aspecto cambia con el transporte imperial.
- **Aliados**: `ee_sk_trade_allowed()` y `ee_sk_trade_multiplier()` deciden con quién se comercia y cuánto se lleva cada uno: entre
  puertos propios, todo; en el de un aliado, el dueño del barco gana 1,5 veces lo normal y el del puerto recibe 0,25.

Lo que da **un** mercante por minuto, a 4,2 celdas por segundo, frente a un ciudadano con el depósito a 5 celdas:

| Recurso | 20 celdas | 40 | 60 | 100 | 150 | 200 | Un ciudadano |
|---|---|---|---|---|---|---|---|
| Comida | 9,3 | 12,7 | 14,7 | 17,5 | 20,3 | 22,7 | 12,4 (granja) |
| Madera | 9,7 | 13,2 | 15,3 | 18,2 | 21,0 | 23,5 | 13,0 |
| Piedra | 4,3 | 5,9 | 6,8 | 8,1 | 9,3 | 10,5 | 5,6 |
| Oro o hierro | 7,2 | 9,8 | 11,3 | 13,5 | 15,6 | 17,4 | 9,6 |

Un pesquero a 10 celdas del puerto saca de 17,4 a 29,4 de comida según su mejora. Comerciar compensa sobre todo para lo que no hay en
tu tierra, o cuando ya no caben más en las minas.

### El rival en el mar

Decisiones propias, en `src/ia-mar.c`:

- Levanta un puerto si a la capital enemiga no se llega andando o si le falta un recurso que el mapa sí trae; con uno terminado y algo
  que comprar, un segundo a unas 45 celdas, y hasta tres si le faltan dos recursos o más.
- Pesca si hay bancos a menos de 40 celdas y tiene menos de 1500 de comida, con cinco barcos como mucho.
- Con la oleada reunida embarca, cruza y desembarca en la costa más cercana a tu capital que no esté a tiro de tus torres, o en la más
  lejana si todas lo están. Hasta cuatro barcos de guerra acompañan.

## Aeronaves

| Regla | Motor |
|---|---|
| Cazas: solo atacan a lo que vuela. Cazabombarderos: también a tierra, peor en el aire | sí |
| Bombarderos: solo tierra y mar, sobre todo edificios | sí |
| Cañón antiaéreo de los ciudadanos, que solo dispara a lo que vuela | sí (tecla `J`) |
| Tiempo de vuelo limitado: al acabarse, el avión vuelve sin aceptar órdenes | sí; se toman los 30 del dato como segundos |
| En el aeropuerto reposta, se rearma y se repara antes de volver a salir | sí; duraciones provisionales |
| Si su aeropuerto cae en pleno vuelo busca otro con sitio; si no hay, se estrella | sí |
| El aeropuerto necesita sitio llano y libre para el hangar y la pista | sí; el desnivel admitido es propio |
| Quince aviones por aeropuerto; los guardados caen con él | sí |
| Despegan y aterrizan de uno en uno, y bajan por orden de llegada | sí; que la pista quede ocupada 1,5 segundos es propio, y que bajar vaya antes que salir, también |
| Helicópteros: no repostan y se reparan cerca de un aeropuerto | sí |
| Los aviones guardados no se ven, ni en el aeropuerto ni en el portaaviones; se sacan desde su panel | sí, por clases; sin punto de reunión dan vueltas junto a su base buscando enemigos y, sin combustible, vuelven y esperan órdenes |
| Punto de reunión distinto para cazas y cazabombarderos, bombarderos y bombarderos nucleares | sí, en aeropuertos y portaaviones |
| El combustible se mejora por puntos | sí: un 15 % del tiempo de vuelo por punto, de los datos |
| Órdenes permanentes del aeropuerto por clase de avión («puntos de ofensiva») | sí: es el punto de reunión de cada clase. Salen, atacan lo que vean allí, vuelven a repostar y repiten hasta que se quita. Falta fijarlo a un blanco que se mueva: se guarda el sitio, no la unidad |
| Un caza puede tener su propio punto de reunión, que vale más que el de su aeropuerto | sí (`B` con el caza elegido) |
| Teclas para elegir el avión sin órdenes más cercano (`A`, `B`, `D`, `F`) | no |
| Portaaviones con aviones propios | sí: es la base de los suyos, que salen, repostan y se reparan a bordo y vuelven a él aunque se mueva. Quince, como el aeropuerto |
| Los aviones embarcados solo usan portaaviones y los demás, solo aeropuertos | sí; es lo que dicen los constructores de los datos. Las versiones B y el blindaje de los portaaviones son propios, no del original |
| Si se hunde el portaaviones, se pierden los de a bordo; los que vuelan buscan otro con sitio o se estrellan | sí |
| Helicópteros de transporte | sí: 10 plazas, sin armas. Si los derriban, mueren los de dentro |
| La fortaleza guarda unidades que no cuentan para la población y solo las suelta si caben | sí: 40 plazas, sale primero el último que entró; destruida, escapan los que caben |
| Los enfermos de peste no entran en transportes ni en la fortaleza | sí |
| Teletransportador | sí, con sus plazas (15), su poder (100) y su recarga (2 por segundo). Que gaste todo el poder y que baste con haber explorado el destino son cifras y reglas propias: los manuales no lo explican |
| Empalizada, su puerta y su torre | sí, con los datos de la expansión |
| Granjas robóticas, que dan comida sin ciudadanos | sí; que den lo mismo que con un ciudadano es una suposición |
| Teclas para elegir el avión inactivo más cercano | no |

## Qué mejoraría más la fidelidad

1. Hecho: recursos llevados al depósito, seis por mina, granjas y avance de época con edificios y tiempo.
2. Hecho: moral de las casas y límite de población repartido, en lugar del tope por casa.
3. Hecho: las murallas cortan el paso y los tiros, y las puertas se abren solas o se bloquean.
4. Hecho: armaduras y área de efecto.
5. Hecho: puerto, pesca, transportes y comercio, también para el rival.
