#!/usr/bin/env python3
"""Copies OpenRAC: Commando's release notes into the launcher, for the installer to carry ("What's new").

    python -X utf8 launcher/tools/commando/copiar_notas.py --origen <mod project>/beta/github [--version 0.2.5]

Every release-v*.md of --origen (and release-v*.es.md, a Spanish text, when there is one) goes to
launcher/src/assets/commando-notes/ (ignored by git: it is made again for each build), the old ones there
removed first. The page reads them when it is built (src/lib/releaseNotes.svelte.ts), so run this before
`yarn tauri build`. With --version, the notes of that version have to be there, or nothing is copied.
"""
import argparse
import re
import shutil
import sys
from pathlib import Path

LAUNCHER = Path(__file__).resolve().parents[2]
DESTINO = LAUNCHER / "src" / "assets" / "commando-notes"
NOMBRE = re.compile(r"^release-v[0-9][\w.-]*?(\.es)?\.md$")


def copiar(origen: Path, version: str | None = None) -> Path | None:
    """Copies the notes; the path of VERSION's English notes in DESTINO (None without VERSION)."""
    notas = sorted(f for f in origen.glob("release-v*.md") if NOMBRE.match(f.name))
    if not notas:
        sys.exit(f"no release-v*.md in {origen}")
    propia = origen / f"release-v{version}.md" if version else None
    if propia and not propia.is_file():
        sys.exit(f"no notes for {version}: write {propia} first")
    DESTINO.mkdir(parents=True, exist_ok=True)
    for viejo in DESTINO.glob("release-v*.md"):
        viejo.unlink()
    for f in notas:
        shutil.copy2(f, DESTINO / f.name)
    print(f"notes: {len(notas)} files from {origen} to {DESTINO}", flush=True)
    return DESTINO / propia.name if propia else None


def novedades(texto: str) -> str:
    """The part of a release's notes that says what is new (its "## New in ..." / "## In this build" part),
    for latest.json's notes; the whole text when it has none."""
    partes = re.split(r"(?m)^## ", texto)
    for p in partes[1:]:
        titulo = p.split("\n", 1)[0]
        if re.search(r"new in|in this build|what'?s new", titulo, re.I):
            return p.split("\n", 1)[1].strip() if "\n" in p else ""
    return texto.strip()


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--origen", type=Path, required=True, help="the folder of release-v*.md (beta/github)")
    ap.add_argument("--version", help="a version whose notes must be there")
    a = ap.parse_args()
    copiar(a.origen.resolve(), a.version)
    return 0


if __name__ == "__main__":
    sys.exit(main())
