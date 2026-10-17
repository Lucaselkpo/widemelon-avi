<!-- Copyright (C) 2026 WideMelon contributors -->
<!-- SPDX-License-Identifier: GPL-3.0-or-later -->

# WideMelon Winx L0 + AVI + Layers para Apple Silicon

Aplicación nativa arm64 para Mac con M1 o posterior y macOS 13 o posterior.
Conserva el grabador AVI, los controles de capas BG0–BG3/OBJ y el soporte
de memoria, geometría y texturas L0 de la distribución de Windows.

## Instalar y abrir

1. Abre el archivo DMG y arrastra WideMelon a Aplicaciones.
2. Abre WideMelon desde Aplicaciones. L0 está activado en esta distribución;
   no necesitas un BAT, Terminal ni Rosetta.
3. Carga tu misma ROM con el parche L0 v3 que ya comprobaste en Windows.
   El emulador no aplica el parche al juego. Arranca desde cero, sin cargar
   estados de emulación anteriores; puedes usar el guardado normal del juego.
4. El perfil selecciona OpenGL clásico y el intérprete automáticamente.
   Ajusta el encuadre y la escala desde los controles habituales de WideMelon.

La aplicación está firmada localmente (ad hoc), sin notarización de Apple.
Si macOS bloquea la primera apertura, intenta abrirla una vez y después ve a
**Ajustes del Sistema > Privacidad y seguridad > Abrir igualmente**.
Consulta la guía de Apple: https://support.apple.com/es-es/102445

## Ocultar sprites OBJ

Usa **View > Graphics Layers > Hide OBJ on both engines**.
**Show all layers** restaura la imagen. También puedes alternar BG0–BG3 y OBJ
por separado en Engine A y Engine B. Los cambios de capas afectan a la imagen
capturada por AVI; ocultar OBJ también oculta los demás sprites de esa capa.

## Grabar todos los fotogramas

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
