# WideMelon: captura experimental Winx L0

Esta compilación conserva el grabador AVI y añade un perfil específico para
probar la ROM modificada de Winx Club Rockstars con los cargadores detallados.
No incluye ninguna ROM ni recursos del juego.

## Uso

1. Extrae el paquete en una carpeta independiente.
2. Abre **Iniciar_Winx_L0.bat**.
3. Carga la ROM **Winx_Rockstars_Todos_L0_EXPERIMENTAL.nds**, creada con el
   parche L0 que se entrega por separado. El parche anterior que solo elimina
   L2 no activa los modelos detallados.
4. Inicia el juego desde cero. No cargues estados de emulación anteriores.
   Puedes copiar tu guardado normal con el nombre base de la nueva ROM.
5. Conserva la resolución y el encuadre que usabas. El perfil emplea OpenGL
   clásico y el intérprete automáticamente para esta prueba.
6. Graba desde **File > Record uncompressed AVI...** y detén la grabación desde
   el mismo menú. El grabador escribe un fotograma por paso de la emulación;
   una ejecución lenta alarga el tiempo de trabajo y no cambia la tasa nominal
   del AVI (~59,8261 fotogramas por segundo).

Los AVI son RGB24 sin compresión y solo contienen video. Las capturas largas
se dividen automáticamente en partes de hasta aproximadamente 1 GiB. Conserva
todas las partes y su orden. La lectura de GPU y la escritura son síncronas,
de modo que el almacenamiento puede ralentizar la emulación.

## Alcance técnico

El perfil se activa únicamente con `WIDEMELON_WINX_L0=1`, establecido por el
archivo BAT. Sin ese valor se conservan los límites nativos de la DS.

- Añade una ventana de RAM de 6 MiB en `0x02800000..0x02DFFFFF` para el heap de
  recursos del parche. Mantiene el mapeo de los espejos originales, ARM7 y DTCM.
- Conserva las texturas comprimidas y las paletas originales en un banco del
  emulador. La ROM lo registra mediante `0x040006F0`; las paletas disponen de
  128 KiB de direcciones. No reduce la resolución de los recursos.
- Permite hasta 16384 polígonos y 49152 vértices por banco de geometría.
- Amplía las estructuras de OpenGL y usa índices de 32 bits, evitando el
  desbordamiento de índices cuando la escena supera 65535 vértices dibujados.
- Desactiva JIT y selecciona OpenGL clásico durante este perfil. El renderer
  Compute conserva su presupuesto nativo y no se selecciona en este modo.
- No adapta automáticamente otras ROM ni mejora modelos inexistentes.

Esta compilación cambia el tamaño de las estructuras de geometría guardadas:
los estados de emulación no están soportados en este perfil. Arranca siempre
la ROM desde cero y utiliza el guardado normal del juego.

## Verificación

Se comprueban por separado el mapeo de memoria, los límites de buffers y el
generador AVI. La compilación de Windows se ejecuta mediante el flujo CI de esta rama.
La prueba local usa el núcleo compilado con renderizadores software y OpenGL. Las pruebas automáticas no demuestran que todas las canciones,
transformaciones o combinaciones de personajes funcionen correctamente.

El código fuente de esta variante se conserva en la rama
`feature/winx-l0-capture` del repositorio del proyecto:
https://github.com/Lucaselkpo/widemelon-avi/tree/feature/winx-l0-capture

La aplicación y sus modificaciones se distribuyen bajo GPL-3.0-or-later.
Consulta `LICENSE.txt`, `THIRD_PARTY.md`, `SOURCE.md` y `BUILD.md` en el código
fuente para las licencias y las instrucciones completas de reconstrucción.
