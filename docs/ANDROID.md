# Android

El motor en un móvil o una tableta, con Android 8 o posterior. El APK **no lleva datos del juego**: los pone cada uno de su copia.

## Instalarlo

1. Copia `motor-ee-arm64-v8a.apk`, de [Releases](../../../releases), al móvil y ábrelo, o `adb install -r motor-ee-arm64-v8a.apk`. Va firmado con una clave de depuración: Android pide permiso para instalar
   aplicaciones de origen desconocido.
2. Copia al móvil tu carpeta `Empire Earth`, por ejemplo a Descargas. Con The Art of Conquest, mete las dos en otra carpeta: `Descargas/EE/Empire Earth` y
   `Descargas/EE/Empire Earth - The Art of Conquest`. También vale la carpeta `juego` de la copia portable.
3. Abre **Motor EE**. Si faltan los datos lo dice: pulsa **Elegir la carpeta** y señala `EE`. Copia solo lo necesario (unos 460 MB) y empieza. Después puedes borrar la de Descargas.

Lo que se copia, y lo que hay que poner si se hace a mano en `Android/data/org.motoree.juego/files/juego`: de cada juego, `Data/data.ssa` y, si se quieren sus mapas,
`Data/Campaigns/*.ssa` y `Data/Scenarios/*.scn`. En `Musica`, los `.mp3` de fondo. Con `data.ssa` del juego base basta para los mapas aleatorios. Muchos móviles no dejan
entrar en `Android/data` con su gestor de archivos; por cable o con `adb push` sí se suele poder.

La aplicación no pide permisos sobre los archivos. Todo lo suyo está en `Android/data/org.motoree.juego/files`:

| Qué | Dónde |
|---|---|
| Datos del juego | `juego/` |
| Partidas guardadas y civilizaciones propias | `motor-ee/partidas/` |
| Lo que en un ordenador sale por la consola | `motor.txt` |
| Opciones de `ee-play`, una por línea, para hacer pruebas | `argumentos.txt` (no existe si no se crea) |

Los ajustes de pantalla y sonido van en su carpeta privada. **Al desinstalar se borra todo, también las partidas.**

## Gestos

| Gesto | Qué hace |
|---|---|
| Tocar | Clic. En el mundo elige lo tuyo; dos toques seguidos, todas las iguales que se ven |
| Tocar con tropas elegidas | Con **Orden** encendido, lo que no es tuyo recibe la orden: ir, atacar, recolectar |
| Mantener y soltar | La orden, siempre: también sobre lo tuyo (reparar, construir, embarcar) y el punto de reunión de un edificio |
| Mantener y arrastrar | Recuadro de selección. O el botón **Recuadro** y arrastrar |
| Arrastrar con un dedo | Mueve el mapa; en una lista, la pasa |
| Dos dedos | Acercar, alejar y mover |
| Minimapa | Tocar o arrastrar lleva la cámara; mantener y soltar manda allí a los elegidos |
| Paneles | Al apoyar el dedo sale una lupa; se puede corregir deslizando y cuenta el botón en el que se suelta. Manteniendo sale la descripción y no se pulsa |
| Construir | Se elige el edificio, se apoya el dedo en el mapa, se lleva a su sitio y se suelta. Una muralla va de donde se toca a donde se suelta |
| Atrás | Esc |

Botones de la derecha: **Menú** (pausa), **Orden** (si se apaga, tocar es solo un clic izquierdo), **Recuadro**, **Parado** (siguiente ciudadano sin trabajo) y **Quitar**
(cancela lo que se iba a construir o mandar y, si no había nada, deja de tener algo elegido).

El teclado sale al tocar un campo de texto. Sin teclado físico no hay forma de crear grupos con cifras ni de abrir la charla en mitad de una partida en red.

## Jugar con otros

Por wifi, como en un ordenador ([LAN.md](LAN.md)). Por internet hace falta un relay propio con `http://` ([RELAY.md](RELAY.md)): en Android el juego aún no puede cifrar, así que el de
Cloudflare no sirve. La dirección se escribe en **Multijugador**, en **Dirección o relay**, y se pulsa **Entrar**; se queda guardada. Si se pasa de wifi a datos, se sale de la partida.

## Segundo plano

Al salir de la aplicación la partida se pone en pausa, se guarda como automática y el sonido calla. En red no se para: se sigue calculando sin dibujar mientras Android lo
permita, que puede ser poco tiempo con la pantalla apagada o con ahorro de batería.

## Compilarlo

```
tools/android.sh                      # arm64-v8a
tools/android.sh arm64-v8a x86_64     # y para el emulador
make android ABI=arm64-v8a            # lo mismo
```

Deja `_tmp/android/motor-ee-ABI.apk`. Usa el SDK y el NDK que haya (`ANDROID_SDK`, `ANDROID_NDK`), un JDK (`JAVA_HOME`: hace falta `javac`) y las fuentes de SDL 2.32.10, que comprueba con su
suma y, si no están, descarga de su GitHub. No usa Gradle. Con Java 8 se elige solo el `d8` de build-tools 33, porque el de la 34 pide Java 11. La clave se crea la primera vez en
`~/.local/share/motor-ee/depuracion.keystore`, fuera del repositorio: con otra clave, Android obliga a desinstalar antes de actualizar.

Se ha elegido SDL2 y no una `NativeActivity` propia porque `ee-play` ya abre la ventana, el sonido, el teclado y OpenGL con SDL: solo cambia la entrada y el ciclo de vida.

| Fichero | Qué |
|---|---|
| `android/java/…/Arranque.java`, `Datos.java` | la pantalla que pide los datos y su copia |
| `android/java/…/Juego.java` | la ventana de SDL: rutas, registro y opciones |
| `tools/ee-play-tactil.c` | gestos, botones, lupa, tamaño de la interfaz y segundo plano |
| `tools/android.sh`, `make android-so` | el APK y `libmain.so` |

`libmain.so` se compila con los mismos `CPPFLAGS` que lo demás (`-ffp-contract=off` y las `fmaxf` y `fminf` propias): sin ellos la partida en red se separa ([LAN.md](LAN.md)).

## Comprobado y pendiente

En el emulador x86_64 con Android 14: arranque sin datos, copia, menús, partida, todos los gestos de la tabla menos el trazado de murallas, teclado, segundo plano y vuelta, giro,
pérdida simulada del contexto de OpenGL y red contra el PC, con la misma huella tras 10 minutos de partida. El código arm64 y el de `armeabi-v7a`, con `ee-red` en qemu: las mismas huellas que el PC en 5 minutos de partida.

Sin probar: un móvil de verdad (rendimiento, tacto, sonido, batería), la aplicación entera en `armeabi-v7a` y encontrar partidas solas por wifi.
