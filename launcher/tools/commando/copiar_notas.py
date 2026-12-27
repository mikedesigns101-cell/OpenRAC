#!/usr/bin/env python3
"""Copies OpenRAC: Commando's release notes into the launcher, for the installer to carry ("What's new").

    python -X utf8 launcher/tools/commando/copiar_notas.py --origen <mod project>/beta/github [--version 0.2.5]

Every release-v*.md of --origen goes to launcher/src/assets/commando-notes/ (ignored by git: it is made again
for each build), the old ones there removed first: English only, the app's language. The Spanish texts
(release-v*.es.md) are the download page's, and a version that was never published (NO_PUBLICADAS) is left out.

A part of a text that may or may not go in the version stands between "<!-- block: name -->" and
"<!-- /block -->"; bloques.json beside the notes says, for each name, "yes" (it stays, without its marks),
"no" (it is taken out) or "pending" (not decided yet).

Notes of --version with a gap still to write ("TO FILL") or a block still "pending" are refused, unless
--ensayo (a rehearsal, where a pending block is left out): a player would read it. The copies leave out the
installer's "SHA-256" line (the installer cannot carry its own hash, so it would show an earlier build's).
The page reads them when it is built (src/lib/releaseNotes.svelte.ts), so run this before `yarn tauri build`.
With --version, the notes of that version have to be there, or nothing is copied.
"""
import argparse
import json
import re
import sys
from pathlib import Path

LAUNCHER = Path(__file__).resolve().parents[2]
DESTINO = LAUNCHER / "src" / "assets" / "commando-notes"
NOMBRE = re.compile(r"^release-v([0-9][\w.-]*?)(\.es)?\.md$")
# Built and tested, never published: not a version a player knows of.
NO_PUBLICADAS = {"0.2.17"}
# A line that starts with "SHA-256" (after any list, bold or code marks), with its line break.
HUECO = "TO FILL"
LINEA_SHA = re.compile(rb"(?im)^[ \t>*_`-]*SHA-?256\b[^\n]*(?:\n|\Z)")


def sin_sha(texto: bytes) -> bytes:
    """A release's notes without their SHA-256 line (GitHub's published notes keep it)."""
    return LINEA_SHA.sub(b"", texto)


BLOQUE = re.compile(r"(?ms)^<!-- block: ([\w-]+) -->[ \t]*\n(.*?)^<!-- /block -->[ \t]*(?:\n|\Z)")
ESTADOS = ("yes", "no", "pending")


def textos_de(version: str) -> tuple[str, ...]:
    """The texts a player reads of VERSION: its notes in both languages, its update window's and the README."""
    return (f"release-v{version}.md", f"release-v{version}.es.md", f"update-v{version}.md", "README.md")


def leer_bloques(texto: str | None) -> dict[str, str]:
    """bloques.json's text (None or empty: no blocks)."""
    bloques = json.loads(texto) if texto else {}
    if mal := {k: v for k, v in bloques.items() if v not in ESTADOS}:
        sys.exit(f"bloques.json: {mal}: each block is one of {', '.join(ESTADOS)}")
    return bloques


def con_bloques(texto: str, bloques: dict[str, str]) -> str:
    """TEXTO as it goes out: the blocks that are "yes" without their marks, the others gone."""
    texto = texto.replace("\r\n", "\n")

    def uno(m: re.Match) -> str:
        if m[1] not in bloques:
            sys.exit(f"the block '{m[1]}' is not in bloques.json")
        return m[2] if bloques[m[1]] == "yes" else ""

    out = BLOQUE.sub(uno, texto)
    if "<!-- block" in out or "<!-- /block" in out:
        sys.exit("a block mark without its other half")
    return out


def por_escribir(textos: dict[str, str], bloques: dict[str, str]) -> list[str]:
    """What keeps TEXTOS (name -> text) from being published: gaps to write and blocks not decided."""
    faltan = [f"{n} still has '{HUECO}' gaps" for n, t in textos.items() if HUECO in con_bloques(t, bloques)]
    for n, t in textos.items():
        if pendientes := sorted({m[1] for m in BLOQUE.finditer(t.replace("\r\n", "\n")) if bloques.get(m[1]) == "pending"}):
            faltan.append(f"{n} has blocks still pending in bloques.json: {', '.join(pendientes)}")
    return faltan


def bloques_de(origen: Path) -> dict[str, str]:
    f = origen / "bloques.json"
    return leer_bloques(f.read_text(encoding="utf-8") if f.is_file() else None)


def copiar(origen: Path, version: str | None = None, ensayo: bool = False) -> Path | None:
    """Copies the notes; the path of VERSION's notes in DESTINO (None without VERSION)."""
    notas = sorted(f for f in origen.glob("release-v*.md")
                   if (m := NOMBRE.match(f.name)) and not m[2] and m[1] not in NO_PUBLICADAS)
    if not notas:
        sys.exit(f"no release-v*.md in {origen}")
    propia = origen / f"release-v{version}.md" if version else None
    if propia and propia not in notas:
        sys.exit(f"no notes for {version}: write {propia} first")
    bloques = bloques_de(origen)
    if version:
        textos = {n: (origen / n).read_text(encoding="utf-8") for n in textos_de(version) if (origen / n).is_file()}
        if faltan := por_escribir(textos, bloques):
            if not ensayo:
                sys.exit("notes still to write:\n  " + "\n  ".join(faltan))
            print("notes: warning (rehearsal):", "; ".join(faltan), flush=True)
    DESTINO.mkdir(parents=True, exist_ok=True)
    for viejo in DESTINO.glob("release-v*.md"):
        viejo.unlink()
    for f in notas:
        texto = con_bloques(f.read_bytes().decode("utf-8-sig"), bloques)
        (DESTINO / f.name).write_bytes(sin_sha(texto.encode("utf-8")))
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
    ap.add_argument("--ensayo", action="store_true", help="a rehearsal, never published: gaps in the notes are let through")
    a = ap.parse_args()
    copiar(a.origen.resolve(), a.version, a.ensayo)
    return 0


if __name__ == "__main__":
    sys.exit(main())
