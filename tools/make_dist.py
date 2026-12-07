#!/usr/bin/env python3
"""Empacota o executável e o README em um zip portátil."""
import pathlib
import zipfile

root = pathlib.Path(__file__).resolve().parent.parent
version = (root / "version.txt").read_text(encoding="utf-8").strip()
exe = root / "output" / "GraphicEQ.exe"
readme = root / "README.md"
out = root / "output" / f"GraphicEQ-{version}-win64-portable.zip"

if not exe.exists():
    raise SystemExit(f"erro: {exe} não existe; rode 'make release' antes")

with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    z.write(exe, "GraphicEQ.exe")
    z.write(readme, "README.md")
print(out)
