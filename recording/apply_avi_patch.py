#!/usr/bin/env python3
"""Restaurar y aplicar el parche AVI al arbol original de WideMelon."""
import base64
import hashlib
import lzma
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parent.parent
archive = root / "recording" / "avi_patch.lzma.b64"
patch_bytes = lzma.decompress(base64.b64decode(archive.read_text().strip()), format=lzma.FORMAT_ALONE)
expected = "c85c8633270acf14cfe59236e1e8c5d602496418548bdf5203dc407ada733ecb"
actual = hashlib.sha256(patch_bytes).hexdigest()
if actual != expected:
    raise SystemExit(f"Parche corrupto: SHA256 {actual}, esperado {expected}")
patch = root / "recording" / "avi_patch.generated.patch"
patch.write_bytes(patch_bytes)
subprocess.run(["git", "apply", "--check", str(patch)], cwd=root, check=True)
subprocess.run(["git", "apply", str(patch)], cwd=root, check=True)
print("Parche AVI aplicado correctamente; cambios sin confirmar en git.")
