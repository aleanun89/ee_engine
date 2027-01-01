# Partidas por internet con un relay

La red local (`docs/LAN.md`) no cambia. Por internet, el anfitrión y los invitados se conectan hacia fuera a un **relay**, que puede estar en dos sitios:

- [en una cuenta de Cloudflare](#ponerlo-en-marcha): va cifrado y nadie abre puertos;
- [en un equipo propio](#en-un-equipo-propio), con el puerto que se quiera abierto en el router. Sin cuotas ni cuentas de nadie.

Para quien juega es igual: solo cambia la dirección. El relay solo lleva bytes: el protocolo del juego es el mismo y la partida la sigue
llevando el anfitrión. No hay ninguna dirección puesta de fábrica.

**Estado: no se ha desplegado nunca en Cloudflare**, ni se ha jugado entre dos casas. Todo está probado en un mismo equipo. Ver
[Qué se ha probado](#qué-se-ha-probado).

## Cómo se juega

1. Todos ponen la misma dirección del relay. Lo más fácil es escribirla una vez, con `https://` o `http://` delante, en **Multijugador**, en el campo de la
   dirección, y pulsar **Entrar**: se queda guardada. También vale una línea en `relay.txt`, en la carpeta de los ajustes (donde está `pantalla.txt`), o
   `ee-play --menu CARPETA --red-relay https://ee-relay.TU-SUBDOMINIO.workers.dev`.
2. El anfitrión, en **Multijugador**, pulsa **Crear por internet** y crea la sala. En ella sale un código como `J7KP-4Q`.
3. Los demás lo escriben en **Dirección o código** y pulsan **Entrar**. Da igual con mayúsculas o sin ellas, y con guion o sin él.

El código vale 15 minutos. Si caduca con la sala abierta, sale otro solo; al empezar la partida deja de valer. Sin relay configurado no sale
**Crear por internet**.

Sin ventana:

```
ee-red --anfitrion --relay URL --aleatorio 0 0 0 5 --assets data.ssa --personas 2 --minutos 5 --ms 100
ee-red --entra J7KP-4Q --relay URL --aleatorio 0 0 0 5 --assets data.ssa --personas 2 --minutos 5
ee-play --menu CARPETA --red-relay URL --red-sin-busca --red-crea          # juega sola y dice el código
ee-play --menu CARPETA --red-relay URL --red-sin-busca --red-entra J7KP-4Q
```

## Ponerlo en marcha

Hace falta una cuenta de Cloudflare (la gratuita sirve) y Node.js. Lo hace el dueño de la cuenta:

```
cd relay
npx wrangler@latest login                       # abre el navegador
npx wrangler@latest deploy                      # la primera vez pregunta el subdominio de workers.dev
openssl rand -base64 48                         # una llave al azar: copiarla
npx wrangler@latest secret put LLAVE_TOKENS     # pegarla aquí, y en ningún otro sitio
curl -i https://ee-relay.TU-SUBDOMINIO.workers.dev/
```

Lo último tiene que contestar `404` y `no hay nada`. Si contesta `500` y `falta LLAVE_TOKENS`, falta la llave o tiene menos de 32 letras.

- `wrangler.toml` declara los objetos con `exports`, la forma que ahora recomienda Cloudflare, siempre con SQLite: es lo único que admite el plan
  gratuito. Si tu `wrangler` no la conoce, actualízalo. La forma anterior (`[[migrations]]` con `new_sqlite_classes`) también vale, pero no se pueden mezclar y no se
  vuelve de la nueva a la vieja. [Migraciones](https://developers.cloudflare.com/durable-objects/reference/durable-objects-migrations/)
- Cambiar la llave: otra vez `secret put`. Los tokens sin usar dejan de valer; quien ya está conectado sigue.
- Quitarlo: `npx wrangler@latest delete`.
- En `[vars]` se cambian las salas a la vez (10), lo que valen el código (900 s) y el token (120 s) y lo que dura una sala (12 h).

## En un equipo propio

El mismo relay, en un programa. Hace falta un equipo encendido mientras se juega (puede ser el del anfitrión) con Node.js 20 o posterior, y la carpeta `relay/`:

```
node relay/propio/servidor.mjs --puerto 47812
```

1. Al arrancar dice qué dirección poner en `relay.txt`. Se para con Ctrl+C, y con él las salas que haya.
2. En el router, abrir **ese puerto TCP** hacia la IP de ese equipo (y permitirlo en su cortafuegos). Es el único: los jugadores no abren nada.
3. Los de fuera ponen en `relay.txt` la IP pública o el nombre: `http://mi-casa.example:47812`. Los de dentro de la casa, si el router no deja volver por
   la dirección pública, la de la red local: `http://192.168.1.50:47812`. El código de la sala es el mismo para todos.

El puerto de fuera y el de dentro pueden ser distintos: en `relay.txt` va el de fuera. Si la operadora comparte la IP pública entre varios clientes (CG-NAT), abrir el puerto
no sirve; queda el de Cloudflare.

| Opción | Qué hace |
|---|---|
| `--puerto N` | puerto TCP; si no se dice, 47812 |
| `--escucha IP` | solo por esa dirección de este equipo; si no, por todas |
| `--salas N` | cuántas a la vez; si no se dice, 10 |
| `--cert FICHERO --llave FICHERO` | cifrado, con un certificado de verdad para ese nombre. Hay que arrancarlo de nuevo cuando se renueve |

**Sin certificado va sin cifrar.** Quien esté en medio (una wifi pública, la operadora) puede ver las órdenes y los mensajes, y también el código, y entrar o meterse en la partida. No lleva
contraseñas ni datos de las cuentas. El juego solo va sin cifrar si en `relay.txt` pone `http://`, y entonces la sala lo dice. Con certificado se pone `https://`; Mac y Android aún no pueden
usarlo así, pero sí con `http://`.

Los códigos, los tokens y los topes son los de Cloudflare. No guarda nada en el disco ni apunta quién entra, y no hace falta darle ninguna llave: se la inventa al arrancar. Al ser un puerto abierto a internet,
conviene no ejecutarlo como administrador y pararlo cuando no se use.

## Cómo funciona

| Pieza | Qué hace |
|---|---|
| Worker (`relay/src/index.js`) | crea salas, canjea códigos, comprueba tokens; lo que no trae uno bueno no pasa de aquí |
| Objeto `Registro` (uno) | qué salas hay, sus códigos y los intentos de cada dirección |
| Objeto `Sala` (uno por sala) | los WebSocket, con [hibernación](https://developers.cloudflare.com/durable-objects/best-practices/websockets/) |

1. `POST /salas` → `201` y `token …`. Es el token del anfitrión.
2. `GET /ws` con `Upgrade: websocket` y `Authorization: Bearer …`. Al anfitrión le llega el código por el WebSocket.
3. `POST /canje` con el código en el cuerpo → `200` y `token …`, con un número de invitado que no se repite.
4. El invitado se conecta igual que en el 2.

Errores: `404` el código no vale o la sala ya no está, `401` token malo, `409` token usado, `429` demasiados intentos, `503` no caben más
salas o jugadores.

### Mensajes del WebSocket

Binarios. Lo de un invitado es una tira de bytes, la misma que iría por TCP, partida por donde sea (hasta 2048 por mensaje; el relay admite 4096).
Lo del anfitrión, en los dos sentidos, va en trozos, varios por mensaje (hasta 65535 bytes): canal (1), largo (2, *little endian*) y contenido.

| Canal | Contenido |
|---|---|
| 1 a 200 | bytes de ese invitado, o para él |
| 255 | del anfitrión, lo mismo para varios: cuántos (1), sus números (1 cada uno) y los bytes, que el relay copia a cada uno |
| 0 | avisos: 1 *n*, entra; 2 *n*, sale (del anfitrión: que lo eche); 3 *segundos* (2) *código*; 4, pide otro código; 5, que no entre nadie más |

El único texto es `ee?`, cada 30 s; contesta `ee!` el propio sistema de Cloudflare
([respuesta automática](https://developers.cloudflare.com/durable-objects/api/state/#setwebsocketautoresponse)), sin despertar a la sala. Con eso se sabe quién sigue vivo.

Cada programa manda como mucho un mensaje cada 50 ms, con todo lo que tenga para todos. Lo que es igual para varios lo detecta solo
`src/red-relay.c`; el juego no sabe nada de esto.

## Seguridad

- **Código**: seis letras de 31, sin `0 O 1 I L` (887 millones), con el azar criptográfico del sistema. Diez fallos por dirección cada 10 minutos y 300 entre todas;
  pasado eso no se canjea ninguno. Con diez salas abiertas, acertar una a ciegas en esos 300 intentos es de 1 entre 300 000.
- **Token**: `versión.sala.papel.caducidad.firma`, con HMAC-SHA-256 y la llave secreta. La sala son 128 bits al azar. Vale para una sala, un papel y una conexión, y caduca a
  los 2 minutos.
- **Dónde viaja**: en la cabecera `Authorization`, nunca en la dirección, que es lo que acaba en los registros. Los de Cloudflare
  [tapan las cabeceras con `auth` en el nombre](https://developers.cloudflare.com/workers/observability/logs/workers-logs/), y además el `wrangler.toml` los deja apagados. El juego no lo escribe
  en ningún sitio.
- **Suplantar**: un invitado solo habla con el anfitrión, y el número que ve el anfitrión lo pone la sala según el token.
- **Topes**: 11 invitados, 30 mensajes por segundo por conexión, 64 KiB/s un invitado y 1 MiB/s el anfitrión, y diez salas nuevas y 60 canjes por
  dirección cada 10 minutos. Quien se pasa se queda fuera.
- **Limpieza**: la sala acaba cuando se va el anfitrión, a las 12 horas o cuando el anfitrión lleva 5 minutos sin señales (se mira cada 5). Poco después no queda nada guardado de ella.
- De las direcciones IP solo se guarda una huella con llave, 10 minutos. Las peticiones con `Origin`, que son las de una página web, no se admiten.

Lo que **no** evita:

- Quien tenga la dirección del relay puede crear salas y gastar la cuota de su dueño, o tener ocupadas las diez. No la publiques.
- El cifrado es hasta Cloudflare, no de jugador a jugador: el dueño del relay podría ver las órdenes y los mensajes de la partida.
- El invitado se fía del relay para hablar con el anfitrión que dice ser.

## Cifrado en cada sistema

El motor no trae TLS ni lo hace a mano: usa el del sistema, que comprueba el certificado y el nombre. No hay opción para no comprobarlo. Con `http://` o `ws://`
no se cifra nada: es para un [relay propio](#en-un-equipo-propio). Una dirección sin nada delante es `https://`.

| Sistema | Con qué | Estado |
|---|---|---|
| Windows | Schannel (`src/red-cifrado-windows.c`) | probado en Windows contra servidores públicos; TLS 1.2 |
| Linux | el programa `openssl`, versión 3 (`src/red-cifrado-openssl.c`) | probado; si no está, no hay partidas por internet |
| Mac, Android y otros | — (`src/red-cifrado-falta.c`) | **sin hacer**: dice que no puede cifrar; van la red local y un relay propio con `http://` |

En Windows se usa Schannel y no WinHTTP: WinHTTP trae su propio WebSocket y necesita hilos, y habría dos caminos distintos que mantener. Así lo único que
cambia de un sistema a otro son cuatro operaciones con bytes. En Windows y en 64 bits lo que se enlaza de más es `secur32`, que es del sistema. Buscar el nombre del relay puede parar el
juego un momento al conectar. Windows solo se conecta por IPv4.

### Para añadir Mac o Android

Un fichero con las funciones de `src/red-cifrado.h`, y compilar con `-DEE_CIFRADO_PROPIO`. Lo demás (HTTP, WebSocket, salas) sirve tal cual: lee y escribe los
números byte a byte, así que no depende de x86. Lo natural es Network.framework (`NWConnection`) en Mac y `SSLSocket` de Java, por JNI, en Android. Tiene que cumplir:

1. **Abrir** no espera: empieza a conectar y vuelve. Con IPv6 si lo hay: muchas redes móviles solo tienen eso.
2. **Comprobar** el certificado con los del sistema **y el nombre** antes de mandar nada. En Android, `SSLSocket` no mira el nombre por sí solo: hay que pedírselo
   (`setEndpointIdentificationAlgorithm("HTTPS")`). TLS 1.2 o posterior, con SNI, y sin anunciar HTTP/2: aquí se habla HTTP/1.1.
3. **Mandar y recibir** nunca esperan: bytes, `0` si ahora no se puede y `-1` si se ha acabado. Si por debajo hay hilos o avisos del sistema, una cola con su cerrojo.
4. El orden se respeta, los bytes pasan sin tocar y lo que llegó antes de un corte se entrega antes del `-1`.
5. **Cerrar** no espera, pero lo ya cogido sale.
6. El motivo distingue si no se llega, si el certificado no vale o si no hay con qué cifrar.

En Android hace falta además el permiso `INTERNET`. Se prueba con `relay/pruebas/extremo.mjs`, y contra servidores con el certificado caducado, de otro nombre y sin firmar.

Que todos jueguen juntos depende también de que calculen igual en ARM y en x86. Eso es del juego y no del relay: `ee-red --calculo` y `--simula` tienen que dar lo mismo
en todos.

### Si se corta un momento

**Un corte, aunque dure un segundo, saca al jugador.** Pasar de wifi a datos cambia la dirección y rompe la conexión, y con ella se va el sitio:

- Si es un invitado, el ordenador coge su civilización y los demás siguen; no puede volver a entrar en esa partida.
- Si es el anfitrión, se acaba para todos, y cada uno puede seguir contra el ordenador. En un grupo con móviles conviene que el anfitrión sea un equipo fijo.
- Si la red se queda muda sin romperse, se le espera hasta 30 s. Perder algo de cobertura sin cambiar de red solo da un tirón.
- En Android, una aplicación en segundo plano deja de atender la red y a los 30 s está fuera.

Es igual en la red local. Para poder volver haría falta numerar lo que se manda, guardar lo último en los dos lados, un token para reanudar y que el juego espere al que falta en
vez de darlo por ido. No está hecho.

## Cuotas del plan gratuito

De la documentación de Cloudflare, mirada el 31 de diciembre de 2026 ([precios](https://developers.cloudflare.com/durable-objects/platform/pricing/),
[límites](https://developers.cloudflare.com/durable-objects/platform/limits/), [Workers](https://developers.cloudflare.com/workers/platform/limits/)):

- 100 000 peticiones al día a los objetos, y otras 100 000 al Worker. **Cada 20 mensajes que entran por WebSocket cuentan como una petición**; los que salen no cuentan.
- 13 000 GB-s al día. Un objeto cuenta 128 MB, así que son 104 000 s: 28,9 horas de sala. Mientras espera, si puede hibernar, no cuenta.
- 100 000 filas escritas al día. Cada sala escribe unas 10 o 20 en total.
- Al pasarse, los objetos dejan de funcionar hasta las 00:00 UTC. No se cobra.

Medido con `ee-red` a velocidad normal, dando órdenes al azar sin parar, 40 s de partida: **5 mensajes por segundo por cada persona**, el anfitrión incluido (sale un turno cada 0,2 s).
Los rivales del ordenador no mandan nada: 2 personas y 5 de la CPU gastan como 2 personas.

| Personas | Mensajes/s que cuentan | Peticiones por hora | Horas al día | Un mensaje por invitado | Sube el anfitrión, con copia y sin ella |
|---:|---:|---:|---:|---:|---:|
| 2 | 10 | 1 800 | 55 (28,9) | 55 h | 0,2 / 0,2 KiB/s |
| 4 | 20 | 3 600 | 27,8 | 18,5 h | 0,2 / 0,7 KiB/s |
| 8 | 40 | 7 200 | 13,9 | 7,9 h | 0,5 / 3,3 KiB/s |
| 12 | 60 (calculado) | 10 800 | 9,3 | 5,1 h | — |

- Las horas son la suma de todas las salas del día: 100 000 × 20 ÷ (5 × personas × 3600). Entre paréntesis, el tope si la espera entre mensajes contara como tiempo, que según Cloudflare no cuenta.
- «Un mensaje por invitado» es lo que daría mandar el turno a cada uno por separado, 10 × (personas − 1) mensajes por segundo (calculado).
- **Lo que ahorra cuota es juntar**: el turno para todos sale en un solo mensaje, lo copie el relay o vayan las copias dentro. La copia en el relay no quita más mensajes; quita subida
  al anfitrión, que es lo que se nota en un móvil.
- En la sala, antes de empezar, es mucho menos: un latido cada 8 s.
- La página de precios da el 20 a 1 «a efectos de facturación». Que el tope diario gratuito se cuente igual se supone, no se ha visto: si contara cada mensaje, serían 20 veces menos horas
  (2,8 h con 2 personas). Se sabe mirando el panel de Cloudflare tras la primera partida; sus gráficas cuentan mensajes sin dividir.

## Qué se ha probado

```
node --test relay/pruebas/relay.test.mjs                                  # el relay
node relay/pruebas/extremo.mjs data.ssa build/ee-red build32/ee-red       # con el juego
MIDE=4 node relay/pruebas/extremo.mjs data.ssa build/ee-red               # la tabla de arriba
```

Los dos primeros van también en `make verifica` si hay `node` 20 o posterior (con `NODE=ruta` se elige cuál); si no, avisa y se los salta. `relay/propio/entorno.mjs` hace las piezas de Cloudflare que se usan, para el relay propio y para
`relay/pruebas/simulador.mjs`; con `--hiberna` olvida la memoria de los objetos antes de
cada mensaje, y con `--trocea` parte los mensajes por donde sea.

- Partidas de 3 personas con equipos de 64 y 32 bits mezclados y la misma huella: normal, a trozos y cifrada. También `ee-play` de 64 bits con el de 32.
- Una partida con dos `ee-red.exe` en Windows y uno en Linux, sin cifrar por `localhost`: la misma huella.
- El relay propio, con tres jugadores por la dirección de red del equipo.
- Código caducado o que no existe, token ajeno, cambiado, repetido o caducado, topes, cortes y basura en los dos sentidos, y servidores que contestan cualquier cosa.
- Certificados sin firmar, caducados y de otro nombre: no se conecta, ni en Linux ni en Windows.

**Sin probar**: Cloudflare de verdad (ni `wrangler`), dos casas distintas y sus retrasos, el WebSocket cifrado completo desde Windows (sí sus dos mitades por separado), `ee-play.exe` por el relay,
partidas de más de 8 personas y de horas, y todo en Mac y Android.
