# WideMelon Winx L0 para Windows x64

Distribución de captura equivalente a la versión para Mac Apple Silicon.
Windows 10 de 64 bits (1809 o posterior) y Windows 11 de 64 bits.

## Usar

1. Extrae todo el ZIP en una carpeta donde puedas guardar archivos.
2. Abre `widemelon.exe`; el perfil ampliado L0 ya está activado, sin BAT.
3. Abre tu **ROM L0 captura v4**, la que ya tiene el pestañeo corregido.
4. Arranca el juego desde cero al cambiar de versión de ROM. Los estados
   rápidos antiguos restauran código y memoria de su versión anterior.

Puedes usar la misma ROM v4 y partida normal que en Mac. El ejecutable no
incluye la ROM ni modifica el archivo del juego. La corrección del pestañeo
pertenece a v4 y funciona en ambas plataformas con el emulador ampliado.

## Mejoras incluidas

- Memoria de recursos, polígonos y texturas ampliados para los seis modelos L0.
- Presupuesto ARM9/geometría de 8×, conservando los relojes de audio y vídeo.
- OpenGL clásico y vistas ampliadas con la interfaz 2D centrada.
- **View > Graphics Layers**: controles BG0–BG3 y OBJ por motor A/B,
  **Hide OBJ on both engines** y **Show all layers**.
- Grabación AVI original y MP4 con audio, de la pantalla superior, inferior o ambas.

Los controles de capas afectan también a las grabaciones.
El intérprete y el perfil L0 son los mismos que en la distribución Mac.

## Grabar MP4 con audio

1. Con la ROM en marcha, selecciona **File > Record MP4 (H.264 + audio, 50,000 kb/s)...**.
2. Elige superior, inferior o ambas pantallas y el archivo de destino.
3. Para terminar, selecciona **File > Stop recording** y espera a que cierre el archivo.

El resultado es **un solo MP4**, sin las divisiones de tamaño del AVI:

- H.264 High, con objetivo de **50.000 kb/s (50 Mb/s)**. El bitrate es variable
  y puede quedar por debajo del objetivo en escenas simples.
- AAC estéreo de 48 kHz y 192 kb/s, usando el codificador del sistema Windows.
- Todos los fotogramas emulados, con tiempos calculados desde el juego.
  Las pausas y el tiempo empleado en comprimir no alargan la película.
- Audio capturado independientemente de la cola de reproducción del ordenador.
- Tamaño y composición de las texturas internas, antes de la ventana y del OSD.

Se solicita aceleración de hardware y se permite el codificador de CPU cuando
el sistema no puede usarla. No necesitas FFmpeg ni descargar un códec adicional.
Si un tamaño de renderizado supera lo admitido por el codificador disponible,
aparecerá un error: reduce la escala interna. No se reduce la imagen en silencio.
Las ediciones Windows N necesitan el componente multimedia Media Feature Pack.

A 50 Mb/s, una grabación puede rondar los 375 MB por minuto más el audio;
el tamaño real depende de la escena. AVI sigue disponible como alternativa
sin compresión y solo vídeo, con su comportamiento original.

## Ajustes del perfil

El valor predeterminado es 8×. Para diagnóstico se puede iniciar desde CMD con
`set WIDEMELON_WINX_POWER=4` (también se admiten 1, 2, 8 y 16). Para desactivar
el perfil ampliado en otro juego: `set WIDEMELON_WINX_L0=0` antes de ejecutarlo.
Son ajustes de ese proceso; no es necesario establecerlos para usar Winx.

Se mantienen los assets originales L0 y todas las mejoras que ya estaban
implementadas en Mac. Los paquetes de texturas HD se instalan aparte; consulta
«Texturas HD» en `WINX_MACOS_ES.md`.

Las licencias y los componentes están en `doc/`. `SOURCE_WINDOWS.txt` identifica
el código exacto de esta compilación y sus dependencias.
