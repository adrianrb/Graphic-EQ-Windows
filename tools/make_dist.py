#!/usr/bin/env python3
"""Empacota o executável e o README em zips portáteis (en-US e pt-BR)."""
import pathlib
import zipfile

root = pathlib.Path(__file__).resolve().parent.parent
version = (root / "version.txt").read_text(encoding="utf-8").strip()
exe = root / "output" / "GraphicEQ.exe"

variants = [
    ("README.md", f"GraphicEQ-{version}-win64-portable.zip"),
    ("README.pt-BR.md", f"GraphicEQ-{version}-win64-portable-pt_BR.zip"),
]

if not exe.exists():
    raise SystemExit(f"erro: {exe} não existe; rode 'make release' antes")

for readme_name, zip_name in variants:
    readme = root / readme_name
    out = root / "output" / zip_name
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        z.write(exe, "GraphicEQ.exe")
        z.write(readme, "README.md")
    print(out)
