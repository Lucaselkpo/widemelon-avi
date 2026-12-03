<!-- Copyright (C) 2026 WideMelon contributors -->
<!-- SPDX-License-Identifier: GPL-3.0-or-later -->

# WideMelon Winx L0 + AVI + Layers para Apple Silicon

Aplicación nativa arm64 para Mac con M1 o posterior y macOS 13 o posterior.
Esta revisión añade un presupuesto de cálculo virtual de 8× para L0.
Conserva el grabador AVI, los controles de capas BG0–BG3/OBJ y el soporte
de memoria, geometría y texturas L0 de la distribución de Windows.

## Instalar y abrir

1. Abre el archivo DMG y arrastra WideMelon a Aplicaciones.
   Cierra la versión anterior antes de reemplazarla y abre la copia nueva.
2. Abre WideMelon desde Aplicaciones. L0 está activado en esta distribución;
   no necesitas un BAT, Terminal ni Rosetta.
3. Carga tu misma ROM con el parche L0 v3 que ya comprobaste en Windows.
   El emulador no aplica el parche al juego. Arranca desde cero, sin cargar
   estados de emulación anteriores; puedes usar el guardado normal del juego.
4. El perfil selecciona OpenGL clásico y el intérprete automáticamente.
   Ajusta el encuadre y la escala desde los controles habituales de WideMelon.

## Corrección de la lentitud de las animaciones

La revisión anterior ampliaba memoria y capacidad de geometría, pero mantenía
la velocidad de cálculo de la DS. Con todos los L0, el juego podía tardar dos
fotogramas de vídeo en actualizar las animaciones, aunque la música avanzase.
El AVI conservaba esos fotogramas repetidos.

Esta revisión permite ocho veces más trabajo de ARM9, acceso a memoria de CPU
y geometría por unidad de tiempo emulado. ARM7, sonido, temporizadores y
barrido de vídeo mantienen su reloj. No cambia la velocidad física del Mac.
El resultado se verifica comparando avance de animación, repetición de imagen
3D, ciclos de vídeo y muestras de audio con la ROM original y la v3.
En un tramo de 1800 fotogramas de la escena inicial, la revisión anterior
repitió 766 imágenes 3D; con 8× fueron cero. El número de muestras de audio
fue idéntico en ambas pruebas y en la ROM original. Esta comprobación no
abarca todas las canciones ni todas las transformaciones.

Abre la misma ROM v3 desde cero en la nueva aplicación. La corrección está
activada por defecto. El Mac puede tardar más en producir cada fotograma;
la grabación sigue conservando todos. No cargues estados de la revisión anterior.

Para diagnóstico desde Terminal, `WIDEMELON_WINX_POWER` admite `1`, `2`, `4`,
`8` y `16`. El valor `1` restaura el presupuesto anterior; sin variable se
usa `8`. Los valores no válidos vuelven al presupuesto nativo. Este ajuste
solo actúa con L0 activado en modo DS; no altera el reloj de DSi.

La aplicación está firmada localmente (ad hoc), sin notarización de Apple.
Si macOS bloquea la primera apertura, intenta abrirla una vez y después ve a
**Ajustes del Sistema > Privacidad y seguridad > Abrir igualmente**.
Consulta la guía de Apple: https://support.apple.com/es-es/102445

## Texturas HD (reemplazo de texturas)

Esta versión puede reemplazar las texturas 3D del juego por imágenes PNG más
grandes, por ejemplo el pack de 373 texturas de Winx Club Rockstars escaladas 4×.

1. Abre la ROM y entra a **Config > Video settings**.
2. Pulsa **Open texture folder**: se abre la carpeta del juego (`textures/BW3P`).
3. Copia ahí los PNG del pack, sin cambiarles el nombre.
4. Activa **Replace textures (HD packs)**. El cambio se ve al instante.

Con el perfil L0, las texturas comprimidas de los modelos se leen del banco de
texturas virtual, igual que en el renderizado normal, así que los nombres del
pack coinciden con los del juego. **Dump textures** guarda en `BW3P/dump` cada
textura que usa el juego con el nombre que necesita su reemplazo. Funciona con
OpenGL clásico, que es el que usa este perfil; no cambia las capas 2D ni la
interfaz. Las grabaciones MP4/AVI incluyen las texturas HD.

## Ocultar sprites OBJ

Usa **View > Graphics Layers > Hide OBJ on both engines**.
**Show all layers** restaura la imagen. También puedes alternar BG0–BG3 y OBJ
por separado en Engine A y Engine B. Los cambios de capas afectan a la imagen
capturada por AVI; ocultar OBJ también oculta los demás sprites de esa capa.

## MP4 H.264 con audio en un solo archivo

Usa **File > Record MP4 (H.264 + audio, 50,000 kb/s)...**. Elige pantalla
superior, inferior o ambas y guarda el archivo `.mp4`. Detén la grabación con
**File > Stop recording** y espera a que termine de cerrar el archivo.

El vídeo H.264 tiene un bitrate objetivo de **50.000 kb/s (50 Mb/s)**; el
bitrate efectivo puede variar con la imagen. El audio del juego es AAC
estéreo a 48 kHz y 256 kb/s. Se usa el codificador nativo de macOS, con
aceleración de hardware cuando está disponible. No requiere instalar FFmpeg.

El vídeo usa un contador de fotogramas emulados y el audio un remuestreador
independiente de los altavoces. Si el codificador necesita tiempo, la emulación
espera: no se descartan imágenes para alcanzar la velocidad de reproducción.
Pausar el juego no añade tiempo al archivo. El MP4 se mantiene en **un único
archivo**, sin los cortes de 1 GiB del AVI. Espera unos 375 MB/minuto de vídeo
al bitrate solicitado, más el audio; las escenas simples pueden ocupar menos.

La imagen se captura a la resolución interna elegida, incluyendo los controles
de capas OBJ/BG. Si el codificador H.264 del Mac no admite una resolución,
reduce la escala de renderizado. Las pruebas comprueban códecs, número y orden
de fotogramas, orientación, audio, duración y selección de las dos pantallas.

## AVI sin compresión

Usa **File > Record uncompressed AVI...** y detén la grabación desde el mismo
menú. Se escribe un fotograma por paso emulado, aunque el juego vaya lento.
El AVI conserva su tasa nominal de aproximadamente 59,8261 fps.

El vídeo es RGB24 sin compresión y sin audio. Las grabaciones largas se
dividen en partes de aproximadamente 1 GiB; conserva su orden. Guarda en una
carpeta con suficiente espacio y permiso de escritura, como Películas.

## Código y reconstrucción

Variante basada en `feature/winx-l0-capture`, commit
`ca47796a5352c332b33c78ca2e05f248e0a645c0`, que ya incluye AVI y controles OBJ.
El código de esta distribución está en:
https://github.com/Lucaselkpo/widemelon-avi/tree/feature/winx-l0-macos-arm64

Sigue BUILD.md con el preset `release-mac-arm64` y añade
`-DWIDEMELON_WINX_L0_DEFAULT=ON -DENABLE_JIT=OFF`.
La variable `WIDEMELON_WINX_L0=0` permite desactivar el perfil al iniciar el
ejecutable desde Terminal. Las compilaciones normales siguen con L0 apagado
por defecto. El flujo `build-winx-macos.yml` genera el DMG, las pruebas y los
archivos de código de la aplicación y sus dependencias fijadas.

Distribución GPL-3.0-or-later. Se incluyen licencias y atribuciones dentro de
WideMelon.app/Contents/Resources/doc. No contiene ROM, BIOS comercial ni
recursos del juego. La compilación y las pruebas automáticas en macOS no
sustituyen la prueba de la canción y la grabación en tu M1.
