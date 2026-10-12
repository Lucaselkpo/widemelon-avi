#!/usr/bin/env python3
"""Restaurar y aplicar el parche AVI al arbol original de WideMelon."""
import base64
import hashlib
import lzma
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parent.parent
if (root / "src/frontend/qt_sdl/AviWriter.cpp").exists():
    if not (root / "src/frontend/qt_sdl/FrameRecorder.cpp").exists():
        raise SystemExit("Se encontro solo una parte de los archivos del grabador")
    print("El grabador AVI ya esta integrado en el arbol de codigo")
    raise SystemExit(0)
archive = root / "recording" / "avi_patch.lzma.b64"
patch_bytes = lzma.decompress(base64.b64decode(archive.read_text().strip()), format=lzma.FORMAT_ALONE)
expected = "c85c8633270acf14cfe59236e1e8c5d602496418548bdf5203dc407ada733ecb"
actual = hashlib.sha256(patch_bytes).hexdigest()
if actual != expected:
    raise SystemExit(f"Parche corrupto: SHA256 {actual}, esperado {expected}")
# El workflow esta versionado directamente en el repositorio; no se debe
# volver a crear cuando se aplica el parche completo.
marker = b"--- a/.github/workflows/build-avi-windows.yml"
if patch_bytes.count(marker) != 1:
    raise SystemExit("No se encuentra el bloque del workflow duplicado")
patch_bytes = patch_bytes.split(marker, 1)[0]
patch = root / "recording" / "avi_patch.generated.patch"
patch.write_bytes(patch_bytes)
subprocess.run(["git", "apply", "--check", str(patch)], cwd=root, check=True)
subprocess.run(["git", "apply", str(patch)], cwd=root, check=True)

# La API EmuThread::isRenderingNewFrame() no existe en WideMelon 1.0.4.
# EmuInstance::drawScreen se invoca despues de cada RunFrame de la emulacion.
screen = root / "src" / "frontend" / "qt_sdl" / "Screen.cpp"
source = screen.read_text(encoding="utf-8")
wrong_api = "emuThread->isRenderingNewFrame()"
assert source.count(wrong_api) == 1, "No se encontro el punto de captura AVI esperado"
screen.write_text(source.replace(wrong_api, "emuThread->emuIsRunning()"), encoding="utf-8")
print("Parche AVI aplicado correctamente; cambios sin confirmar en git.")
