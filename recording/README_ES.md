# WideMelon 1.0.4 con grabación AVI sin compresión (experimental)

Esta rama incorpora un parche para exportar fotogramas de la emulación a AVI **RGB24 sin compresión** (sin audio).

## Funciones

- Menú **File → Record uncompressed AVI...** y **Stop AVI recording**.
- Selección de **pantalla superior**, **pantalla inferior** o **ambas** (apiladas verticalmente).
- Captura de las capas de la textura OpenGL, sin grabar el escritorio ni el HUD de Windows.
- El AVI se divide automáticamente en partes para evitar superar el límite de tamaño del formato AVI clásico.

## Compilar para Windows

Abre **Actions → WideMelon AVI - Windows x64**, elige la rama `feature/avi-recorder` y pulsa **Run workflow**. Si la compilación termina correctamente, el ejecutable estará disponible en **Artifacts** de esa ejecución.

Durante el workflow, `python recording/apply_avi_patch.py` reconstruye y comprueba el parche (SHA-256) y lo aplica al código fuente antes de compilar. El archivo comprimido es una distribución íntegra del parche previamente preparado; se utiliza para conservarlo en esta rama sin modificar la rama principal.

## Advertencias

La prueba local anterior solo verificó que el escritor genera un AVI válido. **La integración completa con el renderizado y la sincronización por fotograma aún requiere pruebas dentro del emulador ejecutándose en Windows.** Esta primera versión no graba audio. Recomendamos mantener una copia del WideMelon original y comprobar que el archivo AVI contiene todos los fotogramas al reproducir Winx Club: Rockstars.

Por el tamaño sin compresión, una grabación 16:9 de alta resolución ocupará varios gigabytes rápidamente.
