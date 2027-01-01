# Multijugador en red local

De dos a ocho jugadores en mapas aleatorios y hasta doce en los escenarios que los traen, entre personas y rivales automáticos, por la red local. El protocolo es propio: no es
el del juego original ni se entiende con él. Sin partida en red no se abre ningún puerto ni se manda nada, y la escaramuza de un jugador es la misma
de siempre.

## Cómo se juega

1. En el menú principal, **Multijugador**. Se escribe el nombre con el que te verán los demás; si se deja vacío es «Jugador». El programa no usa
   nunca el nombre de tu cuenta ni el del equipo.
2. **Crear una partida**: se eligen mapa, sitios, época y reglas igual que en una escaramuza, y **Crear la sala**. En la sala se ven las
   direcciones de este equipo, para dárselas a los demás.
3. **Entrar**: los demás eligen la partida en la lista, que se busca sola, o escriben la dirección (`192.168.1.20`, o `192.168.1.20:47810` si el
   puerto no es el de siempre).
4. En la **sala** cada uno elige color, civilización y bando, puede cambiarse a un sitio libre y pulsa **Estoy listo**. El anfitrión, además, pone
   rivales automáticos con su carácter, cambia las opciones y puede echar a alguien. Al empezar, los sitios libres pasan a ser rivales automáticos. Si
   alguien no puede jugar (no tiene el mapa, o sus datos son otros), la sala dice por qué.
5. En la partida, **Intro** abre un mensaje para todos. El menú (**P** o **Esc**) no detiene a los demás; **Parar la partida** sí, y cualquiera puede
   pararla y reanudarla. No se puede guardar, cargar ni reiniciar.

Todos necesitan su propia copia del juego (o de la expansión, si la partida es de la expansión), con los mismos datos, y la misma versión del
motor. Por la red no viaja ningún fichero del juego: de un escenario se manda la ruta dentro de la carpeta y una huella, y cada uno lo busca en su copia.
Las civilizaciones propias sí viajan (son del jugador).

### Si alguien se va

- **Un invitado**: el ordenador lleva su civilización desde ese mismo momento y los demás siguen. No puede volver a entrar.
- **El anfitrión**: la red se acaba. Cada uno puede **Seguir contra el ordenador** desde donde estaba.
- **Uno que va lento**: se le espera, y sale un aviso con su nombre. Si no avanza en un minuto, se queda fuera.

## Puertos y cortafuegos

| Puerto | Para qué | Quién lo abre |
|---|---|---|
| TCP 47810 | la partida | el anfitrión, solo mientras tiene la sala o la partida abierta |
| UDP 47811 | contestar a quien busca partidas | el anfitrión, igual |

Quien se une no abre ninguno fijo. El programa **no toca el cortafuegos**: si los demás no pueden entrar, hay que permitir esos dos puertos en el equipo
del anfitrión, solo para la red local. Windows suele preguntarlo la primera vez; basta con las redes privadas. Si solo está cerrado el UDP, la partida
no sale en la lista pero se entra escribiendo la dirección. En WSL 2 con la red por defecto, la máquina virtual tiene otra dirección que Windows y los demás
equipos no llegan a ella.

Es para una red de confianza: no hay contraseña ni cifrado, y no conviene abrir los puertos a Internet. Para jugar por internet,
[`RELAY.md`](RELAY.md).

## Diseño

### Turnos

En todos los equipos se calcula la partida entera y por la red solo van las órdenes. El tiempo se parte en **turnos de dos pasos** de 0,1 s. Cada
orden va al anfitrión, que la mete en el siguiente turno y manda el turno a todos: las aplican en el mismo paso y en el mismo orden. Nadie pasa al
turno siguiente sin tenerlo. Quien da una orden la ve cumplirse, por tanto, al cabo de unas décimas; la pantalla comprueba antes si se puede y avisa en el momento.

- El anfitrión no se adelanta más de **10 turnos** al más lento. Quien va atrasado acelera un poco para alcanzarlo.
- Cada jugador mete como mucho 64 órdenes por turno; las demás esperan al siguiente.
- La salida de un jugador es una cosa más del turno: el ordenador coge su sitio en el mismo paso en todos.
- Los rivales automáticos no mandan nada: los calcula cada equipo, igual en todos.
- Todo va en el hilo del programa, sin esperar nunca a la red.

### Huellas

Cada **25 turnos** (5 s) cada equipo manda una huella de 64 bits de toda la partida, sin lo que es de cada pantalla (selección y grupos). Si la de
alguien no es la del anfitrión, ese equipo se queda fuera con «Tu partida ha dejado de ser igual que la del anfitrión
y se ha cortado», y los demás siguen. También
se compara la huella del mapa y la de la partida recién cargada, antes del primer turno.

### Windows y Linux, 32 y 64 bits

La partida usa números de coma flotante, y basta un bit distinto para que dos equipos se separen. Lo que se sabe:

- La simulación y los mapas solo usan `floorf`, `ceilf`, `sqrtf`, `fmaxf` y `fminf`, que tienen un único resultado correcto. No hay senos,
  potencias ni logaritmos. Las tres versiones usan SSE2, que no funde multiplicaciones y sumas.
- `fmaxf` y `fminf` sí diferían en un caso, `+0` con `-0`. `src/red-partida.c` lleva unas propias que dan lo mismo en los tres.
- Al saludar se manda el resultado de una batería de 20000 cuentas (`ee-red --calculo` lo dice). Si no es el mismo, no se entra: «Tu equipo y el
  del anfitrión no calculan igual: no pueden jugar juntos».
- El código compilado para Windows se ha ejecutado cargando sus secciones en Linux: la batería da `b03b17abec7d3a56`, lo mismo que en 32 y 64 bits, y
  las cinco funciones no difieren en 42 millones de valores.

**Una partida entera en Windows no se ha probado.** Por eso el emparejamiento se permite solo si coincide la batería, y las huellas lo cortan si algo
se separa.

### Mac y Android (procesadores ARM)

En ARM, el compilador puede fundir una multiplicación y una suma en una sola cuenta, con otro último decimal. Imitado en un x86 con clang y FMA,
una partida se separaba antes del minuto 5, lo mismo que con el código ARM de Android; y con clang la batería daba otro número aunque no se fundiera nada, así que no habría dejado entrar.

- El `Makefile` compila siempre con `-ffp-contract=off -Dfmaxf=ee_fmaxf -Dfminf=ee_fminf`. **Quien compile sin él (Xcode, Android Studio, CMake)
  tiene que poner esas tres opciones**, y nunca `-ffast-math`.
- En vez de `hypotf`, que cada biblioteca redondea a su manera, se usa `largo_exacto`.
- `ee-red --calculo` tiene que dar `b03b17abec7d3a56` en todas partes. Es lo primero que hay que mirar en un equipo nuevo.
- `tools/otras-plataformas.sh DATA.SSA` compara la compilación normal con clang, con las cuentas fundidas permitidas y con `char` sin signo. Con el NDK (`ANDROID_NDK`) y
  `qemu-aarch64-static`, también con el código ARM de 64 bits de Android.

El código ARM de Android, ejecutado con qemu, da las mismas huellas que el PC en una partida de 5 minutos. **Sin probar en un procesador ARM
de verdad**, ni en un Mac, ni en ARM de 32 bits.

### Protocolo (versión 26)

Las campañas no la cambian: no se juegan en red, y sin guion la simulación hace lo mismo que antes. La 26 añade las versiones B de los aviones embarcados y el blindaje de los portaaviones, y cambia cómo viran los aviones, cuánto ven y las armas de los portaaviones. La 25 solo cambia los mapas aleatorios: formas nuevas y riscos que cortan el paso. La 24 solo cambia qué hacen los ciudadanos al acabar un asentamiento. La 23 solo cambia el daño en zona. La 22 solo cambia cuándo se pierde: sin Capitolio se sigue con un centro de ciudad, un puerto o un astillero. La 21 solo cambia reglas y mapas: el salto temporal, el resonador, la Tempestad, el nanovirus y el Poseidón ([ROBOTS.md](ROBOTS.md)), el tiempo de vuelo según la época, el asedio contra recintos cerrados y los recursos de los mapas de campaña. La 18 solo cambia los mapas aleatorios, con más bosque y peces, y dónde busca recursos el rival. La 17 añade a las opciones de la sala cuántos minutos dura la cuenta atrás de las maravillas. La 9 solo cambia cómo juega el rival en el mar. La 8 solo cambia reglas: la pista de los aviones es para uno cada vez, y su punto de reunión es una orden que se repite y que también puede tener un caza. La 7 añade a las opciones de la sala con cuántas maravillas se gana, y las reglas de héroes y maravillas. La 5 añade la orden del comportamiento. La 4 solo cambia reglas: los aviones repostados vuelven a salir hacia su punto de reunión y vuelan en círculo sobre su destino. La 3 añade dos órdenes, sacar aviones del hangar y su punto de reunión por clase, y la mejora del combustible. La 2 solo cambió reglas de la
partida (cómo se apartan los barcos y dónde pescan). Los mensajes son los de la 1.

Todo en orden de menor a mayor peso (*little endian*). Por TCP, cada mensaje es: longitud (4 bytes, incluye el tipo), tipo (1 byte) y cuerpo.

| Tipo | Mensaje | De quién | Cuerpo |
|---:|---|---|---|
| 1 | hola | invitado | `EERL`, versión (2), batería de cuentas (8), nombre |
| 2 | pide | invitado | qué (nombre, color, bando, civilización, listo o sitio) y su valor |
| 3 | comprueba | invitado | revisión de las opciones y si puede jugar con ellas |
| 4 | cargada | invitado | si ha podido, huella inicial y huella del mapa |
| 5 | orden | invitado | una orden (`ee_orden_escribe`) |
| 6 | voy | invitado | turno hecho y, cuando toca, su huella |
| 7 | adiós | invitado | — |
| 8 | latido | ambos | —; cada 2 s si no hay otra cosa |
| 9 | charla | ambos | texto; del anfitrión, con quién delante |
| 10 | pausa | ambos | 1 o 0; del anfitrión, con quién delante |
| 20 | sala | anfitrión | el sitio de quien la recibe y la sala entera |
| 21 | aviso | anfitrión | entra o sale alguien |
| 22 | carga | anfitrión | a cargar; pasos por turno, turnos por huella y milisegundos por paso |
| 23 | inicio | anfitrión | han cargado todos |
| 24 | turno | anfitrión | número, cuántas cosas y las cosas (jugador y orden, o quién sale y por qué) |
| 25 | espera | anfitrión | máscara de los jugadores a los que se espera |
| 26 | fuera | anfitrión | motivo |

La búsqueda va por UDP. Quien busca pregunta cada segundo por difusión en cada una de sus redes, con un paquete de 256 bytes (`EERL`, versión, 1 y una
señal), y el anfitrión le contesta solo a él: puerto, personas, sitios, si ha empezado, título y mapa. La respuesta es siempre más corta que la
pregunta, para que no sirva para inundar a un tercero. Sin preguntas, el anfitrión no dice nada.

`EERL` y la versión no cambian nunca de sitio, para que dos versiones distintas puedan decir que lo son. `EE_RED_VERSION` (`include/ee/red.h`) sube si cambia un
mensaje, el número de una orden **o una regla de la partida**.

### Lo que llega de fuera

Cada tipo tiene una longitud máxima y solo vale en su momento; lo que no se entiende corta la conexión de quien lo manda, no la partida. Los textos se
limpian, las rutas de mapa no pueden salir de la carpeta del juego, las órdenes se comprueban (números finitos, índices que existen) y se
aplican siempre a nombre del jugador de esa conexión: nadie puede dar órdenes con lo de otro. Hay topes de charla (8 mensajes cada 10 s), de órdenes en cola
y de datos sin mandar, y 10 s para saludar.

Lo que **no** evita: un programa modificado puede enseñar lo que tapa la niebla, porque todos los equipos calculan la partida entera.

## Ficheros

| Fichero | Qué |
|---|---|
| `include/ee/ordenes.h`, `src/ordenes.c` | los 43 tipos de orden: aplicarlas, escribirlas y leerlas |
| `include/ee/red.h`, `src/red.c` | la partida en red: sala, turnos, esperas y salidas |
| `src/red-interno.h` | mensajes y lo que comparten los `red-*.c` |
| `src/red-enlace.c` | conexiones y bytes, en Linux y en Windows |
| `src/red-busca.c` | encontrar partidas |
| `src/red-sala.c` | la sala: cómo se manda y qué se admite |
| `src/red-partida.c` | huella, batería de cuentas y motivos |
| `tools/ee-play-red.c` | la red en `ee-play`: sala, órdenes y avisos |
| `tools/ee-red.c` | partidas y pruebas sin pantalla |

En `ee-play` toda orden del jugador pasa por `manda_orden`: sin red se aplica en el acto; con red se manda. `mi_equipo` es el jugador de la pantalla, 0
salvo en red.

## Pruebas

`ee-red` juega sola, dando órdenes al azar de todos los tipos:

```
ee-red --calculo                                        # batería de cuentas
ee-red --busca [IP] [PUERTO]                            # partidas abiertas
ee-red --check --aleatorio 0 0 0 5 --jugadores 4 0000 --assets data.ssa --minutos 1 --libres
ee-red --anfitrion --aleatorio 0 0 0 5 --assets data.ssa --personas 2 --minutos 5 --puerto 50001
ee-red --entra 127.0.0.1:50001 --aleatorio 0 0 0 5 --assets data.ssa --personas 2 --minutos 5
ee-red --simula --aleatorio 0 0 0 5 --assets data.ssa   # la misma en dos equipos sin conectar: comparar huellas
```

`--check` prueba en un proceso, por 127.0.0.1, las órdenes como bytes, la búsqueda, la sala, partidas con retraso y mensajes partidos, pausas, esperas,
cortes, silencios, la marcha del anfitrión, una separación provocada y basura antes y durante la partida. Por defecto `ee-red` solo usa 127.0.0.1 (`--ip`)
y un puerto que elige el sistema. `--ms N` son los milisegundos por paso (0, sin esperar), `--pierde N` altera la partida en el minuto N para ver que se
nota, y `--sale N` se va en ese minuto. Las demás opciones salen al ejecutarla sin argumentos.

`ee-play` también puede jugar sola y sin ventana, con el ratón y el teclado simulados:

```
ee-play --menu CARPETA --red-crea --red-escucha 127.0.0.1 --red-puerto 50002 --red-sin-busca --red-minutos 2 --red-captura a.png
ee-play --menu CARPETA --red-entra 127.0.0.1:50002 --red-sin-busca --red-minutos 2 --red-captura b.png
```

| Opción | Qué |
|---|---|
| `--red-nombre N` | nombre del jugador |
| `--red-puerto P`, `--red-puerto-busca P` | otros puertos |
| `--red-escucha IP`, `--red-busca-en IP` | por qué dirección se escucha y dónde se busca |
| `--red-sin-busca` | ni buscar ni contestar |
| `--red-crea`, `--red-entra IP:PUERTO` | juega sola (lo que sigue es solo para esto) |
| `--red-personas N`, `--red-jugadores N`, `--red-epoca N` | a cuántos se espera, sitios y época |
| `--red-minutos N`, `--red-azar N`, `--red-quieto` | cuánto se juega, semilla de los clics y no dar órdenes |
| `--red-sigue` | si se corta, seguir contra el ordenador |
| `--red-captura F`, `--red-captura-sala F` | capturas del final y de la sala |

Las cinco primeras filas sirven también para jugar de verdad.

## Límites

- Sin comprobar: dos ordenadores de verdad, `ee-play.exe` en Windows, la difusión en una red real y los avisos del cortafuegos.
- Solo IPv4, y direcciones en número, no nombres.
- No se vuelve a entrar en una partida empezada, no se guarda y no hay espectadores.
- El anfitrión no se puede cambiar: si se va, se acaba la red.
- El anfitrión es la referencia: si es su equipo el que se separa, se quedan fuera los demás.
