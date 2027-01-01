#!/usr/bin/env python3
"""One command for a release of OpenRAC: Commando: from a commit of the mod project and a whole game build,
the beta download, the launcher's copy and the signed installer, checked. Nothing is published.

    python -X utf8 launcher/tools/commando/release_commando.py --clave <updater private key>

Run it from the port's checkout of the launcher (this file's own); run it again after the mod changes.

What it takes on its own (each has its option):
- --mod-ref      the mod project's branch or commit to release (default sub/union);
- --exe-dir      the game build (openrac-rac2-ntsc.exe, openrac-shaders.dll, COMMIT.txt whose first word is its
                 commit). Default: the newest <project>/build/commando-port/entero-<commit>/ whose engine
                 sources are the ones of this checkout;
- --port-repo    a checkout of the port that has the game build's commit (default: this one);
- --salida       default <project>/build/launcher-commando/<version of tauri.conf.json>.

Steps (each stops the run if it fails):
0. Before building anything: the three versions agree (tauri.conf.json, modVersion in src/lib/commando.ts,
   the mod's openrac-mod.json), the version is higher than the published one, this version's release notes are
   written (no "TO FILL" left and no block "pending" in beta/github/bloques.json: copiar_notas.py), this checkout has no uncommitted change, and the game build's engine sources
   are this checkout's. --ensayo lets a rehearsal through the notes and the uncommitted changes.
1. The mod project at --mod-ref in a worktree of its own (<project>/.worktrees/release-<commit>, detached) and
   the port's SDK of the game build's commit.
2. The mod compiled there against that SDK (tools/compilar_mod.bat): build/mod.
3. Its beta download (tools/beta/armar_descarga.py --sin-zip).
4. The launcher's copy of OpenRAC (preparar_copia.py) with that game build, that mod and that model builder.
5. The release notes copied into the launcher (copiar_notas.py), then the signed installer, its .sig and
   latest.json (compilar.py) in --salida.
6. The installer taken apart (7-Zip) and looked into: the game build byte for byte, as many model recipes as
   --mod-ref has, nothing from any disc (tools/beta/revisar_descarga.py and the builder's revisar.py), no user
   name or project path in it, in the program or in --salida.
Then the release worktree goes away (--conservar keeps it). --salida gets RELEASE.txt and notes-github.md (the
release's notes with the installer's SHA-256), release-v<version>.es.md (the Spanish page its link points to)
and README.md (the public one): the last two go to the public repository before the release is made.
"""
import argparse
import hashlib
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import urllib.request
from pathlib import Path

import copiar_notas

FORK = Path(__file__).resolve().parents[3]
LAUNCHER = FORK / "launcher"
REPO = "mikedesigns101-cell/OpenRAC-Commando"
# What the game build is made from, in the port: a change here means the build is not this checkout's.
ENGINE = ("port", "sdk", "extractor", "games", "cmake", "CMakeLists.txt", "CMakePresets.json",
          "tools/extractor.py", "tools/openrac_common")
SIETE = Path(os.environ.get("ProgramFiles", r"C:\Program Files")) / "7-Zip" / "7z.exe"


def proyecto_de(start: Path) -> Path:
    """The mod project: the nearest folder above this checkout with build/commando-port."""
    for p in (start, *start.parents):
        if (p / "build" / "commando-port").is_dir():
            return p
    return start.parent


def run(cmd, **kw):
    print("$", " ".join(str(c) for c in cmd), flush=True)
    r = subprocess.run([str(c) for c in cmd], **kw)
    if r.returncode:
        sys.exit(f"failed ({r.returncode}): {cmd[0]}")
    return r


def git(repo, *args, check=True):
    r = subprocess.run(["git", "-C", str(repo), *args], capture_output=True)
    if check and r.returncode:
        sys.exit(f"git {' '.join(args)} failed in {repo}: {r.stderr.decode(errors='replace')}")
    return r.stdout.decode("utf-8", errors="replace").strip()


def commit_of(exe_dir: Path) -> str:
    """The commit of a game build, the first word of its COMMIT.txt (a BOM does not count)."""
    words = (exe_dir / "COMMIT.txt").read_text(encoding="utf-8-sig", errors="replace").split()
    if not words:
        sys.exit(f"{exe_dir / 'COMMIT.txt'} is empty")
    return words[0]


def engine_changes(port: Path, exe_commit: str) -> list[str] | None:
    """The engine's source files (not its tests) that differ between EXE_COMMIT and this checkout's HEAD;
    None when the port does not have that commit."""
    head = git(FORK, "rev-parse", "HEAD")
    if subprocess.run(["git", "-C", str(port), "cat-file", "-e", f"{exe_commit}^{{commit}}"],
                      capture_output=True).returncode:
        return None
    changed = git(port, "diff", "--name-only", exe_commit, head, "--", *ENGINE).splitlines()
    return [f for f in changed if "/tests/" not in f and not f.rsplit("/", 1)[-1].startswith("test_")]


def choose_build(proyecto: Path, port: Path, given: Path | None) -> Path:
    base = proyecto / "build" / "commando-port"
    found = [given] if given else sorted(
        (d for d in base.glob("entero-*") if (d / "openrac-rac2-ntsc.exe").is_file()),
        key=lambda d: (d / "openrac-rac2-ntsc.exe").stat().st_mtime, reverse=True)
    if not found:
        sys.exit(f"no game build in {base}\\entero-<commit>: build the port whole, or name one with --exe-dir")
    why = []
    for d in found:
        for name in ("openrac-rac2-ntsc.exe", "openrac-shaders.dll", "COMMIT.txt"):
            if not (d / name).is_file():
                sys.exit(f"missing: {d / name}")
        changed = engine_changes(port, commit_of(d))
        if changed == []:
            return d.resolve()
        why.append(f"{d.name}: " + ("the port does not have its commit" if changed is None else
                                    f"{len(changed)} engine files differ from this checkout ({changed[0]}...): "
                                    f"merge {commit_of(d)} into this branch, or build the port from this one"))
    sys.exit("no game build is this checkout's:\n  " + "\n  ".join(why))


def newer(a: str, b: str) -> bool:
    return tuple(int(x) for x in a.split(".")) > tuple(int(x) for x in b.split("."))


def published_version() -> str:
    url = f"https://github.com/{REPO}/releases/latest/download/latest.json"
    with urllib.request.urlopen(url, timeout=30) as r:
        return json.load(r)["version"]


def reparse_points(folder: Path) -> list[Path]:
    """The junctions and links under FOLDER: removing a worktree that has one could remove what it points at."""
    found = []
    for root, dirs, files in os.walk(folder):
        for name in list(dirs) + files:
            p = Path(root) / name
            if os.lstat(p).st_file_attributes & 0x400:
                found.append(p)
                if name in dirs:
                    dirs.remove(name)
    return found


def remove_worktree(proyecto: Path, wt: Path):
    """Takes away a release worktree (this script made it), unless it holds links to somewhere else."""
    if not wt.exists():
        return  # no prune: the project keeps the records of other worktrees whose folder is away
    links = reparse_points(wt)
    if links:
        sys.exit(f"{wt} has links to other folders ({links[0]}): take them out by hand before it is removed")
    run(["git", "-C", proyecto, "worktree", "remove", "--force", wt])


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


# The compiled game keeps the paths of its source files (every build published so far does): said, not refused.
ENGINE_BINARIES = ("openrac-rac2-ntsc.exe", "openrac-shaders.dll")


def needles_of(words) -> list[bytes]:
    out = []
    for p in words:
        if len(p) > 2:
            for v in {p, p.lower()}:
                out += [v.encode("utf-8"), v.encode("utf-16-le")]
    return out


def clean(paths, proyecto: Path) -> bool:
    user = os.environ.get("USERNAME", "")
    personal = needles_of({user, "C:\\Users\\" + user, "C:/Users/" + user})
    project = needles_of({proyecto.name})
    found, engine, n = [], [], 0
    for root in paths:
        files = [root] if root.is_file() else [f for f in root.rglob("*") if f.is_file()]
        for f in files:
            n += 1
            data = f.read_bytes()
            hit = next((b for b in personal if b in data), None)
            if not hit:
                hit = next((b for b in project if b in data), None)
                if hit and f.name in ENGINE_BINARIES:
                    engine.append(f.name)
                    continue
            if hit:
                found.append(f"{f} ({hit.replace(bytes(1), b'').decode('utf-8', 'replace')!r})")
    if engine:
        print(f"6. note: {', '.join(engine)} carry the project folder's path (the game build's own source paths)")
    print(f"6. {n} files checked for the user's name and paths: {'clean' if not found else found[:5]}")
    return not found


def build_as_a_player(a, copy: Path, work: Path) -> bool:
    """The mod's models built by the installer's OWN Python and builder, with nothing else of this PC in
    reach, from a player's set-up game: every one must come out. 0.3.3 went out with a recipe that needed
    scipy, which this PC's Python has and the one players get does not, and the game started for nobody."""
    data = a.datos_jugador
    mod = work / "mod"
    (work / "builder_log").mkdir(parents=True, exist_ok=True)
    shutil.copytree(copy / "mods" / "commando-protocol", mod, dirs_exist_ok=True)
    root = os.environ["SYSTEMROOT"]
    env = {"SYSTEMROOT": root, "PATH": os.pathsep.join([str(Path(root) / "System32"), root]), "TEMP": str(work),
           "TMP": str(work)}
    with open(work / "salida.txt", "w", encoding="utf-8") as said:
        r = subprocess.run([str(copy / "python" / "python.exe"), "-X", "utf8", "-B", str(copy / "builder" / "construir.py"),
                            "--datos", str(data / "port" / "ntsc"), "--extractor", str(copy / "extractor"),
                            "--mod", str(mod), "--registro", str(work / "builder_log"),
                            "--datos-rac3", str(data / "port" / "rac3" / "ntsc"),
                            "--datos-dl", str(data / "port" / "dl" / "ntsc"), "--iso-dl", str(a.iso_dl)],
                           cwd=copy, env=env, stdout=said, stderr=subprocess.STDOUT)
    lines = (work / "salida.txt").read_text(encoding="utf-8").splitlines()
    print("7. as a player:", next((x for x in reversed(lines) if x.startswith("built ")), lines[-1:]), flush=True)
    if r.returncode:
        print(f"7. BAD: the installer's own builder ends with {r.returncode}: {work / 'salida.txt'}")
    return r.returncode == 0


def look_inside(a, wt: Path, setup: Path, exe_dir: Path, main_commit: str, proyecto: Path, out: Path) -> bool:
    """The installer taken apart: what a player gets."""
    if not SIETE.is_file():
        sys.exit(f"6. no 7-Zip at {SIETE}: the installer cannot be looked into")
    ext = wt / "build" / "instalador-extraido"
    run([SIETE, "x", "-y", f"-o{ext}", setup], stdout=subprocess.DEVNULL)
    copy = ext / "openrac"
    ok = True
    for name in ("openrac-rac2-ntsc.exe", "openrac-shaders.dll"):
        if sha256(copy / "port" / "build" / "release" / name) != sha256(exe_dir / name):
            print(f"6. BAD: the installer's {name} is not the game build's")
            ok = False
    listed = git(proyecto, "ls-tree", "-r", "--name-only", main_commit, "--",
                 "tools/beta/constructor/recetas").splitlines()
    wanted = sorted(n.rsplit("/", 1)[-1] for n in listed if n.endswith(".json"))
    carried = sorted(f.name for f in (copy / "builder" / "recetas").glob("*.json"))
    print(f"6. model recipes: {len(carried)} in the installer, {len(wanted)} in {main_commit}")
    if carried != wanted:
        print(f"6. BAD: missing {sorted(set(wanted) - set(carried))[:5]}, extra {sorted(set(carried) - set(wanted))[:5]}")
        ok = False
    r = subprocess.run([str(a.python), "-X", "utf8", "-B", str(wt / "tools" / "beta" / "revisar_descarga.py"),
                        str(copy), "--listado", str(out / "installer-files.txt")])
    ok &= r.returncode == 0
    data = proyecto / "build" / "jugar" / "datos" / "port" / "ntsc"
    if data.is_dir():
        r = subprocess.run([str(a.python), "-X", "utf8", "-B", str(copy / "builder" / "revisar.py"),
                            str(copy / "builder"), "--datos", str(data)], cwd=wt / "tools" / "beta")
        ok &= r.returncode == 0
    else:
        print(f"6. BAD: no level data at {data}: the recipes cannot be checked against the disc's models")
        ok = False
    return clean([LAUNCHER / "target" / "release" / "openrac-commando.exe" if "CARGO_TARGET_DIR" not in os.environ
                  else Path(os.environ["CARGO_TARGET_DIR"]) / "release" / "openrac-commando.exe", ext, out],
                 proyecto) and ok


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--mod-ref", "--main", dest="mod_ref", default="sub/union",
                    help="the mod project's branch or commit to release")
    ap.add_argument("--clave", type=Path, required=True, help="the updater's private key (never copied anywhere)")
    ap.add_argument("--proyecto", type=Path, default=proyecto_de(FORK))
    ap.add_argument("--exe-dir", type=Path)
    ap.add_argument("--port-repo", type=Path, default=FORK)
    ap.add_argument("--python", type=Path,
                    default=Path(os.environ.get("LOCALAPPDATA", "")) / "Python" / "pythoncore-3.14-64" / "python.exe",
                    help="a Windows Python with Pillow (the mod's effects) and numpy 2.5.4 / Pillow 12.3.0")
    ap.add_argument("--salida", type=Path)
    ap.add_argument("--datos-jugador", type=Path, required=True,
                    help="a set-up game's data folder (<game folder>/active/rac2/data; only read): the installer's "
                         "own builder is run on it")
    ap.add_argument("--iso-dl", type=Path, required=True, help="the Deadlocked image that builder reads")
    ap.add_argument("--obra-jugador", type=Path, required=True,
                    help="where it builds; kept between releases, so only what changed is built again")
    ap.add_argument("--notas", default="", help="latest.json's notes (default: the notes' 'New in this build')")
    ap.add_argument("--ensayo", action="store_true",
                    help="a rehearsal: unfilled notes and uncommitted changes pass, and RELEASE.txt says so")
    ap.add_argument("--sin-red", action="store_true", help="do not ask GitHub for the published version")
    ap.add_argument("--conservar", action="store_true", help="keep the release worktree")
    a = ap.parse_args()

    proyecto = a.proyecto.resolve()
    port = a.port_repo.resolve()
    main_commit = git(proyecto, "rev-parse", "--short=8", f"{a.mod_ref}^{{commit}}")
    version = json.loads((LAUNCHER / "src-tauri" / "tauri.conf.json").read_text(encoding="utf-8"))["version"]
    commando_ts = (LAUNCHER / "src" / "lib" / "commando.ts").read_text(encoding="utf-8")
    mod_version = re.search(r'modVersion:\s*"([^"]+)"', commando_ts).group(1)
    salida = (a.salida or proyecto / "build" / "launcher-commando" / version).resolve()

    # 0. What can be told before building.
    problems, warnings = [], []
    manifest = json.loads(git(proyecto, "show", f"{main_commit}:mod/commando-protocol/openrac-mod.json"))
    if manifest["version"] != mod_version:
        problems.append(f"{a.mod_ref}'s mod is {manifest['version']}, the launcher's modVersion {mod_version}")
    if not a.sin_red:
        published = published_version()
        print(f"0. published: {published}")
        if not newer(version, published):
            problems.append(f"version {version} is not higher than the published {published}: no launcher would "
                            "be offered it")
    notes = git(proyecto, "show", f"{main_commit}:beta/github/release-v{version}.md", check=False)
    if not notes:
        problems.append(f"{a.mod_ref} has no beta/github/release-v{version}.md")
    # Every text a player reads: the notes in both languages, the update window's and the public README.
    bloques = copiar_notas.leer_bloques(git(proyecto, "show", f"{main_commit}:beta/github/bloques.json", check=False))
    textos = {f"beta/github/{n}": git(proyecto, "show", f"{main_commit}:beta/github/{n}", check=False)
              for n in copiar_notas.textos_de(version)}
    (warnings if a.ensayo else problems).extend(copiar_notas.por_escribir(textos, bloques))
    dirty = git(FORK, "status", "--porcelain", "--untracked-files=no")
    if dirty:
        (warnings if a.ensayo else problems).append(f"uncommitted changes in {FORK}:\n{dirty}")
    for p in (a.datos_jugador / "port" / "ntsc", a.datos_jugador / "port" / "rac3" / "ntsc",
              a.datos_jugador / "port" / "dl" / "ntsc", a.iso_dl):
        if not p.exists():
            problems.append(f"the installer could not be tried as a player has it: no {p}")
    if not a.clave.is_file():
        problems.append(f"no key at {a.clave}")
    for w in warnings:
        print("0. warning (rehearsal):", w)
    if problems:
        sys.exit("0. not releasing:\n  " + "\n  ".join(problems))
    exe_dir = choose_build(proyecto, port, a.exe_dir)
    exe_commit = git(port, "rev-parse", "--short=9", commit_of(exe_dir))
    launcher_commit = git(FORK, "rev-parse", "--short=9", "HEAD")
    print(f"launcher {version} ({launcher_commit}), mod {mod_version} ({a.mod_ref} {main_commit}), "
          f"game {exe_commit} from {exe_dir}", flush=True)

    # 1. The project at the mod's commit, and the SDK of the game's commit.
    wt = proyecto / ".worktrees" / f"release-{main_commit}"
    remove_worktree(proyecto, wt)
    run(["git", "-C", proyecto, "worktree", "add", "-f", "--detach", wt, main_commit])
    sdk = wt / "build" / f"sdk-{exe_commit}"
    sdk.mkdir(parents=True, exist_ok=True)
    tar = subprocess.run(["git", "-C", str(port), "archive", exe_commit, "sdk"], check=True, capture_output=True).stdout
    tarfile.open(fileobj=io.BytesIO(tar)).extractall(sdk)
    print("1. project", wt, "SDK", sdk / "sdk", flush=True)

    # 2. The mod against that SDK, with no more than 6 compilers at once.
    os.environ.setdefault("CMAKE_BUILD_PARALLEL_LEVEL", "6")
    os.environ.setdefault("CARGO_BUILD_JOBS", "6")
    env = dict(os.environ, SDK_MOD=str(sdk / "sdk").replace("\\", "/"), PY_MOD=str(a.python).replace("\\", "/"),
               PYTHON_MOD=str(a.python).replace("\\", "/"))
    run(["cmd", "/c", str(wt / "tools" / "compilar_mod.bat")], cwd=wt, env=env)
    mod = wt / "build" / "mod" / "package" / "commando_protocol"
    print("2. mod", mod, flush=True)

    # 3. The beta download.
    beta = wt / "build" / "beta-release" / "OpenRAC Commando"
    cmd = [a.python, "-X", "utf8", wt / "tools" / "beta" / "armar_descarga.py", "--sin-zip", "--salida", beta,
           "--commit", exe_commit, "--exe-dir", exe_dir, "--fork", port, "--mod", mod, "--python", a.python.parent,
           "--constructor", main_commit]
    if (exe_dir / "licenses").is_dir():
        cmd += ["--licencias-port", exe_dir / "licenses"]
    run(cmd)
    print("3. beta", beta, flush=True)

    # 4. The launcher's copy, with the model builder of the SAME commit as the mod.
    run([a.python, "-X", "utf8", LAUNCHER / "tools" / "commando" / "preparar_copia.py", "--proyecto", wt,
         "--trabajo", wt / "build" / "launcher-trabajo", "--exe-dir", exe_dir,
         "--mod", beta / "mod" / "commando-protocol", "--licencias-port", beta / "licenses" / "openrac" / "licenses",
         "--python-origen", a.python.parent, "--constructor", main_commit])

    # 5. The release notes the launcher carries ("What's new") and the installer. Without --notas,
    #    latest.json gets update-v<version>.md, a short text (an older launcher's update window shows it when
    #    it cannot reach GitHub), or without one the notes' "New in this build" part.
    origen = wt / "beta" / "github"
    own = copiar_notas.copiar(origen, version, a.ensayo)
    corto = origen / f"update-v{version}.md"
    notas = a.notas or (copiar_notas.con_bloques(corto.read_text(encoding="utf-8-sig"), bloques).strip()
                        if corto.is_file() else copiar_notas.novedades(own.read_text(encoding="utf-8")))
    run([a.python, "-X", "utf8", LAUNCHER / "tools" / "commando" / "compilar.py", "--clave", a.clave,
         "--salida", salida, "--notas", notas])

    # 6. What a player gets.
    setup = next(salida.glob(f"*_{version}_x64-setup.exe"))
    digest = sha256(setup)
    text = copiar_notas.con_bloques((origen / f"release-v{version}.md").read_text(encoding="utf-8-sig"), bloques)
    text = re.sub(r"(?im)^SHA-?256.*\n?", "", text).rstrip()
    (salida / "notes-github.md").write_text(f"{text}\n\nSHA-256 (setup.exe): {digest}\n", encoding="utf-8")
    for name in (f"release-v{version}.es.md", "README.md"):
        if (origen / name).is_file():
            (salida / name).write_text(copiar_notas.con_bloques((origen / name).read_text(encoding="utf-8-sig"), bloques),
                                       encoding="utf-8", newline="\n")
    (salida / "RELEASE.txt").write_text(
        f"OpenRAC: Commando {version}{' (REHEARSAL, do not publish)' if a.ensayo else ''}\n"
        f"launcher and port source: {launcher_commit}\n"
        f"mod project {a.mod_ref} {main_commit} (Commando Protocol {mod_version})\n"
        f"game {exe_commit} ({exe_dir.name})\nsetup: {setup.name} {setup.stat().st_size} bytes, sha256 {digest}\n",
        encoding="utf-8")
    ok = look_inside(a, wt, setup, exe_dir, main_commit, proyecto, salida)
    ok &= build_as_a_player(a, wt / "build" / "instalador-extraido" / "openrac", a.obra_jugador.resolve())
    if not a.conservar:
        remove_worktree(proyecto, wt)
    print("done:" if ok else "NOT CLEAN, do not publish:", salida, flush=True)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
