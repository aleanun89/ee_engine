# Rendimiento: cómo medirlo y dónde se va el tiempo

Cómo se mide y qué cuesta cada parte. Para ir a 60 imágenes por segundo, cada una tiene que estar hecha en menos de **16,7 ms**.

## Medir

```
EE_BASE="RUTA/Empire Earth/Data" bash tools/banco.sh            # las cinco escenas, unos 10 s
EE_BASE="RUTA/Empire Earth/Data" bash tools/banco.sh ocho 2000  # solo esas
EE_HILOS=4 TAMANO=1366x768 EE_BASE=… bash tools/banco.sh        # como en un equipo más modesto
```

- Las escenas son siempre las mismas: los mapas salen de una semilla fija y la partida es determinista.
- Se da la mediana de 30 fotogramas. Dos pasadas seguidas se parecen en un 1–3 %, si el equipo no hace otra cosa.
- Para una escena propia: `ee-play … --escaramuza --captura F.png --pasos N --banco 30 [--banco-unidades N]`.
- Con ventana, `--frames N` dice al acabar cuántas imágenes por segundo ha dado, contando lo que cuesta mostrarlas.
  `EE_SOLAPA=0` obliga a dibujar y mostrar seguido; `EE_SOLAPA=1`, a la vez.

| Parte | Qué es |
| --- | --- |
| suelo | borrar la imagen, terreno y agua |
| sombras | mapa de sombras y oscurecer lo que cubren |
| preparar | elegir y colocar los modelos |
| relleno | rasterizar y suavizar los modelos |
| luces | translúcidos, disparos y explosiones |
| marcadores | fuentes, barras de vida, selección y rutas |
| niebla | velo de lo no explorado o no visible |
| panel | interfaz y minimapa |

Con la tarjeta gráfica las partes son otras: **sombras** y **preparar** son lo mismo; **GPU** es mandarle la escena, **capa** subir la
interfaz y ponerla encima, y **esperar**, lo que le falta para acabar. Se mide con `DIBUJO=--gpu bash tools/banco.sh`; en WSL, con
`GALLIUM_DRIVER=llvmpipe` delante se mide el procesador: el juego pide solo `d3d12`, que es como se llega a la tarjeta.

## Medidas con la tarjeta gráfica

Radeon RX 9070 XT desde WSL, donde OpenGL pasa por Direct3D 12; el resto, como en la tabla siguiente. En ms:

| Escena | Software | Tarjeta | Sombras | Preparar | GPU | Panel | Capa | Esperar |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Partida normal | 10,9 | **3,7** | 0,3 | 0,2 | 0,3 | 1,0 | 0,9 | 0,6 |
| Ocho jugadores con niebla | 13,6 | **6,1** | 1,1 | 0,9 | 0,6 | 1,1 | 0,8 | 0,6 |
| 500 unidades | 17,0 | **4,3** | 0,3 | 0,3 | 0,8 | 1,0 | 0,8 | 0,6 |
| 2000 unidades | 30,5 | **6,1** | 0,5 | 0,7 | 1,4 | 1,3 | 0,9 | 0,6 |
| 8800 unidades | 55,6 | **10,0** | 1,2 | 1,7 | 1,8 | 2,2 | 0,8 | 0,6 |

Con 4 hilos: 3,6 / 6,4 / 4,3 / 6,0 / 10,5. Con 8800 unidades hay que sumar unos 4 ms de cada paso de la partida, así que cabe en los 16,7. El
primer fotograma de una escena tarda de 15 a 30 ms, por lo que hay que subir.

## Medidas por software

Ryzen 9 5900X con WSL, 1920×1080, 12 hilos. En ms:

| Escena | Total | Suelo | Sombras | Preparar | Relleno | Niebla | Panel |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Partida normal | **10,9** | 4,7 | 2,3 | 0,5 | 2,1 | — | 1,1 |
| Ocho jugadores con niebla | **13,6** | 4,1 | 2,8 | 1,3 | 1,4 | 1,7 | 1,2 |
| 500 unidades | **17,0** | 4,7 | 2,9 | 1,6 | 5,9 | — | 1,2 |
| 2000 unidades | **30,5** | 4,5 | 4,2 | 4,6 | 14,6 | — | 1,4 |
| 8800 unidades | **55,6** | 4,4 | 8,8 | 9,1 | 28,1 | — | 2,5 |

Con 4 hilos en el mismo procesador: 17,0 / 19,1 / 27,5 / 50,0 / 91,8.

En ventana, con ocho jugadores y niebla, hay que sumar de 5 a 6 ms de mostrar cada imagen: seguido da 50 imágenes por segundo, y a la
vez, 60, que es el tope. Con 4 hilos, de 39 a 47.

## Cómo reparte el trabajo el dibujo por software

- **Niebla**: por bandas entre los hilos y de cuatro en cuatro píxeles con SSE2. Donde las cuatro celdas se ven, no se toca nada.
- **Panel**: las cajas se mezclan por filas con SSE2, y el terreno y los recursos del minimapa se pintan una vez y se guardan hasta que cambia el
  mapa, el tamaño o se agota una fuente.
- **Recursos por zonas**: la partida (`src/fuentes.c`) y el dibujo (`tools/ee-play-zonas.c`) solo miran los árboles de alrededor o los que pueden
  verse. En un mapa de 1024 con ocho jugadores y 72.000 árboles, el paso de partida baja de 4,7 a 0,55 ms. Con 460.000 árboles (1280) son 0,6 ms de paso y
  15 de dibujo por software; con 1,2 millones (3840), 4 y 11.
- Con más de 60.000 fuentes, el minimapa mira cada 64 fotogramas si se ha agotado alguna.
- **Mostrar aparte**: mientras el hilo principal manda una imagen a la ventana, otro avanza la partida y dibuja la siguiente. Solo si
  dibujar y mostrar no caben en 16 ms; si caben, cada imagen se muestra en cuanto está hecha y el ratón responde antes.

La imagen es la misma, píxel a píxel, con cualquier número de hilos, con o sin SSE2 y en 32 y 64 bits.

## Cómo dibuja la tarjeta gráfica

- `src/gpu.c` recibe los mismos encargos que el dibujo por software (`ee_draw`, el suelo, el velo de la niebla, el encuadre de las sombras)
  y los dibuja con lo que comparten OpenGL ES 2.0 y OpenGL 2.1. No enlaza con OpenGL: pide sus funciones al arrancar.
- `tools/ee-play-gpu.c` crea el contexto: primero OpenGL 2.1, que es lo que siempre traen los controladores de un ordenador, y luego ES 2.0.
  Si no hay, o si es OpenGL por software, la ventana es la de antes.
- Las mallas, con todos sus fotogramas de animación, y las texturas se suben la primera vez que se ven. Los modelos iguales y en el mismo
  fotograma van en una sola llamada, si el controlador admite instancias.
- La interfaz se sigue haciendo por software sobre una imagen transparente, que se pone encima.
- Las miniaturas, las capturas y la verificación van por software, así que son iguales en cualquier equipo.
- La imagen no es idéntica, ni lo pretende: el suavizado es otro y las sombras tienen más detalle.

Para probar: `EE_GPU_ES=1` pide ES 2.0, `EE_GPU_MUESTRAS=0` quita el suavizado y `EE_GPU_SIN_INSTANCIAS=1`, las instancias.

## Reglas para quien toque el dibujo

- Lo que se añada a la escena tiene que ir por los dos caminos: donde se escribe en `fb`, mirar `gpu_en(fb)` y dar a la tarjeta lo mismo.
- Antes de liberar un modelo, una textura o un suelo hay que llamar a `gpu_olvida`: la tarjeta los recuerda por su dirección.
- OpenGL es solo del hilo principal. Con la tarjeta, cada fotograma se hace y se muestra seguido.
- Los atributos de los vértices, de cuatro en cuatro bytes. Con las normales en tres bytes, Direct3D no tiene ese formato y el controlador rehace los
  vértices en cada llamada.
- En la ventana, la partida y el dibujo van en un hilo y las llamadas de SDL a la ventana, solo en el principal. El principal únicamente
  mira la partida entre `pintor_espera` y `pintor_empieza`.
- `ee_hilos_reparte` admite un reparto cada vez, venga del hilo que venga.
- Si algo cambia el terreno durante la partida, hay que llamar a `hud_olvida_minimapa`.

## Sin comprobar

- En Windows solo se ha compilado: falta medir la ventana, con la tarjeta y sin ella.
- Con la tarjeta solo se ha probado una Radeon, desde WSL: faltan NVIDIA, Intel y gráficos integrados.
- Un equipo modesto de verdad; los 4 hilos se han probado limitando el procesador grande.
