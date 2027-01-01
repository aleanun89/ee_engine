# Partidas guardadas

Interfaz: [`include/ee/guardado.h`](../include/ee/guardado.h). Código: `src/guardado.c`. Pruebas: `tools/ee-guardado.c`.

Se guarda todo lo que influye en la simulación, y la partida cargada sigue paso a paso como si no se hubiera parado. La
**fase 1** (formato, núcleo y herramienta) está hecha; la **fase 2** (menú, teclas y carpeta), también.

## Formato

Enteros en orden *little-endian* y de tamaño fijo; los `float`, por sus 32 bits. Lo mismo da los mismos bytes en 32 y 64 bits.

| Byte | Tipo | Qué es |
|---|---|---|
| 0 | 8 bytes | Firma `EEGUARD\x1a` |
| 8 | u32 | Versión del formato: 3 |
| 12 | u32 | Número de secciones |
| 16 | u64 | Tamaño total del fichero |
| 24 | u64 | Huella desde el byte 32 hasta el final |
| 32 | | Las secciones, una detrás de otra |

La huella parte de `h = 1`. Primero junta el número de bytes; después, cada grupo de ocho como u64; al final, los que sobran
(`resto = resto << 8 | byte`, 0 si no sobra ninguno). Juntar `v` es `h = (h ^ v) · 0x9e3779b97f4a7c15; h ^= h >> 29`. Detecta
daños, no manipulaciones: por eso se comprueba además todo el contenido.

Cada sección lleva 20 bytes delante: nombre (4 letras), marcas (u32; el bit 0 es «obligatoria»), versión (u32) y longitud (u64).

| Sección | Contenido |
|---|---|
| `CABE` | Va la primera. Nombre, fecha, mapa, opciones, huellas de los datos y del mapa, minuto y época |
| `PART` | Pasos dados (u64) y los campos sueltos de `ee_sk_match` |
| `EQUI` | Lo que hay por equipo, menos las colas |
| `COLA` | Colas de entrenamiento con lo pagado: una por edificio con encargos, por orden de su índice |
| `AVAN` | Avance de época de cada equipo |
| `ENTI` | Entidades, también los huecos de las muertas: los índices apuntan a ellos |
| `FUEN`, `GRAN` | Fuentes de recursos y a qué granja pertenece cada una |
| `INVE` | Un byte por equipo y tecnología |
| `BONO` | Lo que suma lo investigado a cada objeto |
| `PASO` | Lo que hay puesto encima del terreno para los caminos, en tramos |
| `MISI` | Misiles en el aire |
| `NIEB` | Modo de exploración y, con él, lo que ve y ha explorado cada equipo, con la vuelta a medias |
| `RECU` | Recuerdos de cada equipo, también los huecos: se enlazan por su índice |
| `MEJO` | Puntos de las mejoras: una fila por equipo y familia que ha pedido alguna, en ese orden, con lo que está en marcha y lo pagado |
| `VIST` | Cámara y resto de paso |
| `GUIO` | Solo en las misiones de campaña: por dónde va su guion ([CAMPANAS.md](CAMPANAS.md)) |

`PART`, `EQUI`, `COLA`, `AVAN`, `ENTI`, `FUEN`, `GRAN`, `MISI`, `RECU` y `MEJO` son registros: cuántos hay (u32), bytes de cada uno (u32) y los campos en
el orden de su tabla en `src/guardado.c`.

**Tres cosas que no se rehacen al cargar**, aunque lo parezca:

- `BONO`: son sumas de `float` y dependen del orden en que se investigó, que no se apunta en ningún sitio. Se leen y se ponen
  con `ee_ski_bono()`, el único cambio en `src/skirmish.c`.
- `PASO`: entre una orden y el paso siguiente, los caminos van por detrás de las entidades. Con ellos se guarda
  `caminos_version`; si no, al cargar todas las unidades buscarían camino otra vez.

- `NIEB`: lo que se ve es lo de la última vuelta de medio segundo, no lo de ahora. Las capas van en tramos de celdas iguales.
  `ee_sk_set_fog()` prepara lo que depende del modo y encima se pone lo guardado. No se puede guardar entre `ee_sk_view_begin()`
  y `ee_sk_view_end()`: da error.

El sigilo se rehace con `ee_sk_set_stealth()`, antes del árbol, y los estallidos, que son dibujo, empiezan vacíos.

El índice de vecinas se llena en cada paso y no se guarda. En `src/` no hay ningún `static` que cambie la simulación.

## Al cargar

Un fichero guardado no es de fiar. Se rechaza si no coinciden la firma, la versión, el tamaño, la huella, los datos del juego
(base y expansión) o el mapa, y si algún recuento, índice, enumerado o `float` está fuera de sus límites. Se reserva memoria solo
después de comprobar que lo que se anuncia cabe en el fichero. La partida en curso no se toca hasta el final.

La huella de los datos es la de los diez `.dat` que usa la simulación, no la de todo `data.ssa`. Las rutas del mapa son relativas
a la carpeta `Data`: ni al guardar ni al cargar se admiten rutas absolutas, `..`, `\` ni `:`.

Al guardar se relee lo escrito con las mismas comprobaciones, así que un fallo se ve entonces y no otro día.

## Si cambia una estructura

`src/guardado.c` **deja de compilar** cuando cambia el tamaño de `ee_sk_entity`, `ee_sk_source`, `ee_sk_match`, `ee_sk_cola`, `ee_avance`,
`ee_granjas`, `ee_granja_lazo`, `ee_variante`, `ee_misil`, `ee_mejora`, `ee_recuerdo`, `ee_vision`, `ee_recuerdos` o `ee_sk_niebla`. El error nombra la estructura (`ha_cambiado_ee_sk_entity_…`). Hay que:

1. Apuntar el campo **al final** de su tabla, con sus límites. Si no se guarda, en `aparte`.
2. Elegir en `defecto` lo que vale en las partidas de antes. Los registros más cortos se admiten y el campo que falta toma ese valor.
3. Poner el tamaño nuevo en `TAMANO`, para 64 bits, 32 bits y Windows.
4. Ejecutar `ee-guardado --campos` en los dos anchos: dice si falta algún campo y detrás de cuál va.

En 64 bits, un campo nuevo de `ee_sk_match` puede caer en un relleno y no cambiar el tamaño; en 32 bits siempre se nota, así que
`make check32` es obligatorio. **No se detecta** un campo de 16 bits puesto en el relleno que sigue a otro (`DE_16`), ni un estado nuevo en un enumerado (`EE_SK_*`): hay que subir su límite, y si se
olvida, guardar falla y dice el campo.

**Sección nueva.** Se escribe en `pon_estado()`, se lee en `lee_estado()` y se añade a `conocidas`. Un motor anterior rechaza una
sección obligatoria que no conoce y se salta las que no lo son. Para cargar partidas que no la traigan hay que tratar su ausencia
aparte: `busca_seccion()` la da por error.

**Versión 2: colas por edificio.** `COLA` tenía un registro por equipo y ahora tiene uno por edificio con encargos. Las partidas
de la versión 1 no se cargan: el motor dice que son de otra versión.

**Versión 3: mejoras por puntos.** Se añade `MEJO`, el modo va al final de `PART` y `dbupgrade.dat` entra en la huella de los
datos, así que las partidas de la versión 2 tampoco se cargan. De cada familia se guardan puntos y pesos enteros, no lo que suben:
el valor se calcula desde los datos. Al cargar se comprueba que los pesos son los que tocan a esos puntos.

**Versión 4: hasta ocho jugadores.** Los campos por equipo tienen ocho sitios y `PART` lleva cuántos juegan
(`n_jugadores`) y la época final (`epoca_tope`). Lo que era del único rival pasa a `RIVA`, un registro por jugador, y
`ALIA` guarda `ee_alianzas` entera. `CABE` añade con cuántas maravillas se gana (al final; las partidas de antes no lo traen y valen), la época final, el número de jugadores y el bando y el tipo de cada
uno: con ellos se rehace el mapa aleatorio y se reinicia la partida. El tamaño del mapa va con su código fijo
(`ee_mapgen_codigo`), no con su puesto en el menú. Las de la versión 3 no se cargan.

**Misiones de campaña.** El guion no se guarda: se vuelve a leer del escenario, y quien carga lo da en `ee_guardado_entorno.guion`. `GUIO` lleva
los disparadores (encendido, disparado y segundos seguidos que llevan ciertos), los efectos que esperan su hora, lo que el guion recuerda de cada
unidad, las selecciones ya hechas, variables, textos cambiados y contadores; si el número de disparadores, efectos, objetos o zonas no es el del
escenario, no se carga. `CABE` añade al final, solo en las misiones, un `1` y la dificultad. Las demás partidas no cambian ni un byte por ellas,
salvo dos campos nuevos al final de `ENTI`, `marcas` y `ficha`, que sin guion valen 0; las de antes no los traen y valen.

**Reparto del mapa aleatorio.** `aleatorio.antiguo` va al final de `CABE`. Si no viene, la partida es de antes de que hubiera más bosques y
bancos de peces, y vale 1: su mapa se rehace como era. Sin él, el mapa no coincidiría y la partida no se cargaría.

**Cuenta atrás de las maravillas.** `maravillas_minutos` va al final de `PART` y de `CABE`. Las partidas de antes no lo traen y valen: 0 son los
10 minutos de siempre.

**Escenarios.** Si se juega con las alianzas del mapa, el primer bando de `CABE` vale 8 (`EE_ESCENARIO_BANDOS`); si no, son los puestos a
mano. Los nombres y los colores no se guardan: salen del mapa. Las partidas de un escenario guardadas cuando los jugadores 2 a 16 iban
juntos se siguen cargando, con dos jugadores; al reiniciarlas ya juegan todos.

**Religión.** La sección `RELI` solo se escribe si la partida tiene religión: el azar de las calamidades, las que están activas (tipo,
dueño, sitio, adónde va y cuánto le queda) y los enfermos. El poder y las conversiones a medias van con cada entidad. No cambia la
versión: las partidas de la 4 sin `RELI` se cargan con las calamidades en blanco.

**Robots.** Cinco campos más al final de cada entidad (escudo, lo que le queda, pulso, ausencia y camuflaje). Las partidas de la 4 que no
los traen se cargan con ellos a cero.

**Hangares y combustible.** Cada entidad lleva al final los puntos de reunión de las tres clases de avión. En `MEJO`, los puntos del combustible y lo
que pesan van detrás de los demás campos, no junto a los de las otras nueve estadísticas, para que las partidas de antes se sigan leyendo: comprobado
con una guardada por la versión anterior.

**Bombas y blindaje.** Las bombas que le quedan a cada avión B van al final de la entidad (588 bytes en memoria), y los puntos y el peso del blindaje,
al final de `MEJO` (132).

**Pista de los aviones.** Dos campos más al final de cada entidad: lo que le queda ocupada a la base (o el permiso para bajar del avión) y lo que
lleva esperando. A cero en las partidas que no los traen. El punto propio de un caza usa los campos del punto de reunión de los edificios.

**Diplomacia.** Las relaciones, treguas y propuestas ya iban en `ALIA`. Cada jugador automático lleva además `propone_hora`, a cero en las partidas que no
la traen. Los avisos no se guardan.

**Civilizaciones.** La sección `CIVI` solo se escribe si algún jugador lleva una: el `.civ` entero de cada uno, los ciudadanos enemigos caídos y los
esclavos que ya ha dado. Cada entidad lleva además `quieto`, los segundos que lleva parada para el camuflaje. No cambia la versión: las partidas de la 4
que no lo traen se cargan sin civilizaciones.

**Poderes.** Con civilizaciones se escribe además `PODE`, un registro por jugador: el precio de cada recurso en el mercado y lo que ha robado con
la Adaptación. Cada entidad lleva también lo de sus poderes (fuego, sabotaje, fanatismo, fabricación inmediata), a cero en las partidas que no lo traen; también lo que le queda a un Capitolio
ocultando (`tapa`) y si algo está tapado (`tapado`).

**Versión 5: hasta doce jugadores.** Los campos por equipo tienen doce sitios (`EE_SK_TEAMS`) y la época inicial de `CABE` puede valer 100
(`EE_ESCENARIO_EPOCA`: cada uno en la del mapa); la de cada jugador ya iba en `EQUI`. Las partidas de la versión 4 se siguen cargando: traen ocho equipos y
los otros cuatro, que no juegan, quedan como al empezar. Comprobado con una guardada por la versión anterior: sigue dos minutos más con la misma
huella que la partida entera. Los tipos de camino van por clase y equipo, no por su número, y no han cambiado.

## En el juego

Código: `tools/ee-play-partidas.c` (carpeta, lista, guardar y cargar) y `tools/ee-play-menu.c` (pantallas). Solo con el menú: con
`--escaramuza` desde la línea de órdenes no se puede guardar.

**Carpeta.** Del usuario, nunca la del juego:

| Caso | Carpeta |
|---|---|
| `--partidas CARPETA` | Esa |
| Carpeta portable: hay un `.portable-motor-ee` junto al ejecutable | `partidas/` al lado de `motor/` |
| Linux | `$XDG_DATA_HOME/motor-ee/partidas`, o `~/.local/share/motor-ee/partidas` |
| Windows | `%APPDATA%\motor-ee\partidas` |

La marca la pone `tools/portable.sh`, que no borra nada al repetirse, así que conserva las partidas. Se busca por la ruta del
ejecutable (`SDL_GetBasePath()`). Si no se puede escribir en la portable, se usa la del usuario; si tampoco, los botones salen
apagados. `--check` y `--captura` no guardan nada, salvo con `--partidas`.

**Ficheros.** `partida-AAAAMMDD-HHMMSS.eeg`, con el nombre que escribe el jugador dentro; `rapida.eeg`, y `auto-1.eeg` a
`auto-3.eeg`: se escribe en la más vieja.

**Cargar.** Si los datos y el mapa son los que ya están abiertos, se lee en un `ee_sk_match` aparte y se cambia por el de la partida
(`pon_partida`). Si no, `comprueba_guardada` lee antes la partida entera con su mapa y sus datos; solo si va bien se cierra la que
había y se abre el mapa. Después se vacían los efectos, el velo de la niebla y las posiciones que se interpolan, y las opciones del
menú quedan como las de la partida cargada, para poder reiniciarla.

**Automático.** Cada cinco minutos de partida, al volver al menú y al cerrar el programa; no cuando `result` no es 0.

## Comprobar

```
B="input_share/EmpireEarth/Empire Earth/Data"
build/ee-guardado --check --aleatorio 1 0 2 7 --epoca 11 --assets "$B/data.ssa" --minutos 10 20 --danos 1000
build/ee-guardado --escribe p.eeg --aleatorio 1 0 0 5 --assets "$B/data.ssa"
build32/ee-guardado --sigue p.eeg --aleatorio 1 0 0 5 --assets "$B/data.ssa"
build/ee-guardado --mide --aleatorio 4 0 0 5 --unidades 8800 --minutos 0 0 --assets "$B/data.ssa"
build/ee-guardado --info p.eeg
build/ee-play --check --menu input_share/EmpireEarth --partidas CARPETA_VACIA
```

`--check` da órdenes al azar a un equipo, compara cada medio minuto el estado entero, byte a byte, de tres partidas (sin parar,
cargada una vez y cargada cada 37 pasos) y prueba ficheros cortados y alterados. `make verifica` incluye dos de estas pruebas.

**Hecho:** del minuto 10 al 20 en un mapa de tierra, uno de islas y un escenario de campaña, en 64 y 32 bits y cruzados. Daños con
ASan y UBSan en cinco mapas, en una pasada corta.

**Pendiente:** más mapas, la medida con 8800 unidades, y pasadas largas de daños.

**Partidas de una versión anterior (`defecto`):** probado a mano con los contadores del resumen del final: una partida guardada sin ellos carga
y da la misma huella un minuto después en 64 y 32 bits. La gráfica se rellena hasta ese momento con lo que hay al cargar.
