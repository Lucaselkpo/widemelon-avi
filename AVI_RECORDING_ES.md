# Grabación AVI sin compresión — WideMelon (modificación experimental)

Esta versión del código fuente sustituye la captura PNG preliminar por una grabación **AVI RGB24 sin compresión**, generada dentro del emulador. Se han añadido dos acciones en **File / Archivo**:

- **Record uncompressed AVI...** → escoger **Top screen (widescreen)**, **Bottom screen (4:3)** o **Both screens (vertical)**; elegir destino `.avi`.
- **Stop AVI recording** → terminar y finalizar el índice AVI.

El 3D panorámico se conserva a la resolución interna configurada en WideMelon, sin estirar la imagen. La pantalla inferior se recorta al centro nativo 256×192; en modo ambas aparece debajo de la superior, centrada horizontalmente.

El capturador lee cada fotograma desde la textura OpenGL que crea WideMelon tras ejecutar el frame. Escribe **sincrónicamente**, antes del siguiente fotograma emulado; la grabación puede ir a velocidad reducida y no depende de FPS de escritorio. El AVI tiene el FPS nominal de DS de 59.8261. Si se supera ~1 GiB, continúa automáticamente en `_part002.avi`, `_part003.avi`, etc. Los AVI individuales son vídeos independientes sin compresión.

**Limitaciones:** primera implementación experimental, **sin audio**, grabación desde el modo de vídeo OpenGL; los menús 2D permanecen a proporción original. No se ha verificado aún el ejecutable en Windows ni la captura en el juego, y puede ser necesario ajustar la orientación en el reproductor si hay diferencias entre controladores OpenGL. Las capturas son enormes (varios cientos de MB por minuto incluso a resolución moderada). Es recomendable elegir una carpeta con mucho espacio libre.

## Compilar

La raíz del ZIP es el proyecto WideMelon íntegro, con las modificaciones en `src/frontend/qt_sdl/{AviWriter,FrameRecorder,Window,Screen,CMakeLists}`. Seguir las instrucciones originales `BUILD.md` para Windows. El archivo de video creado no necesita FFmpeg para verse en reproductores compatibles con AVI RGB sin comprimir; algunos reproductores modernos pueden necesitar convertirlo con FFmpeg después.

No incluye ROMs, BIOS ni materiales del juego.

## Prueba automatizada del contenedor AVI (sin emulador)

En Linux con g++ y FFmpeg instalados:

```bash
g++ -std=c++17 -O2 tests/avi_writer_smoke.cpp src/frontend/qt_sdl/AviWriter.cpp -o avi_smoke
./avi_smoke prueba.avi
ffprobe -v error -show_entries stream=codec_name,pix_fmt,width,height,nb_frames -of default=nw=1 prueba.avi
```

Resultado esperado: `rawvideo`, `bgr24`, `321x181`, `45` fotogramas. Esta prueba verifica el archivo AVI pero NO la captura real OpenGL, que necesita una compilación funcional de WideMelon y una ROM.

## Obtener `.exe` de Windows con GitHub Actions (sin instalar compiladores locales)

He incluido `.github/workflows/build-avi-windows.yml`. En un repositorio GitHub que contenga **este código modificado** en la rama predeterminada:

1. Abre el repositorio → **Actions** → **Build WideMelon AVI (Windows)** → **Run workflow**.
2. Si la compilación termina correctamente, descarga el artefacto `WideMelon-AVI-Windows-x86_64`.
3. Contiene un `.exe` para Windows. **Esta compilación aún no ha sido verificada**, porque el entorno actual no tiene Qt ni el conjunto completo de dependencias.

El workflow puede tardar y requiere poder descargar dependencias en GitHub Actions. No es un `.exe` previamente generado.
