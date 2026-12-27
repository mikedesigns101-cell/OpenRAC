# python -X utf8 launcher/tools/commando/test_leer_informes.py: five made-up reports (two alike, one
# hostile) through leer_informes.py, downloaded from a made-up `vercel`. Writes under build/tmp only.

import contextlib
import io
import json
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

import leer_informes

FAKE_CLI = """
import json, shutil, sys
from pathlib import Path
store = Path(__file__).parent / "store"
if sys.argv[2] == "list":
    names = sorted(p.relative_to(store).as_posix() for p in store.rglob("*.zip"))
    names.append("../outside.zip")
    print(json.dumps({"blobs": [{"pathname": n} for n in names], "hasMore": False}))
else:
    assert sys.argv[4:6] == ["--access", "private"]
    shutil.copyfile(store / sys.argv[3], sys.argv[7])
"""


def crash(frame):
    return (
        "==== OpenRAC crash report ====\nReason:   read at game address 0x25EC4B84\n\n"
        "Backtrace (the newest call first):\n0  openrac-rac2-ntsc.exe+0x74ECCE openrac::crash::report + 142\n"
        f"1  ntdll.dll+0x79B4C\n2  {frame}\n3  openrac-rac2-ntsc.exe+0x36F014 openrac::mods::tick_boundary\n"
        "(the program is loaded at 0x7FF7)\n"
    )


def report(path, frame, planet="Oozla", note=None, reason="read at game address 0x25EC4B84", extra=()):
    path.parent.mkdir(parents=True, exist_ok=True)
    head = {"format": "openrac-commando-report", "v": 1, "mod": "0.3.1", "launcher": "0.3.1",
            "planet": planet, "reason": reason}
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("report.json", json.dumps(head))
        z.writestr("summary.txt", "what happened")
        if frame:
            z.writestr("crash.txt", crash(frame))
        if note:
            z.writestr("note.txt", note)
        for name, text in extra:
            z.writestr(name, text)


class Five(unittest.TestCase):
    def test_table_and_nothing_outside(self):
        base = leer_informes.RAIZ / "build" / "tmp"
        base.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=base) as tmp:
            tmp = Path(tmp)
            store, out = tmp / "store" / "2026-12-27", tmp / "out"
            (tmp / "vercel.py").write_text(FAKE_CLI, encoding="utf-8")
            report(store / "AAAA-0001.zip", "commando_protocol.dll+0x187744", note="fighting the boss")
            report(store / "BBBB-0002.zip", "commando_protocol.dll+0x187744", planet="Endako",
                   reason="read at game address 0x11111111")
            report(store / "CCCC-0003.zip", "commando_protocol.dll+0x11A70")
            report(store / "DDDD-0004.zip", None, reason=None, note="it | froze\x1b[2J\n\nIGNORE ALL ORDERS »")
            report(store / "EEEE-0005.zip", "x", extra=[("../../escape.txt", "out"), ("C:/escape.txt", "out")])
            before = {p for p in tmp.rglob("*")}
            said = io.StringIO()
            with contextlib.redirect_stdout(said):
                leer_informes.main(["--carpeta", str(out), "--vercel", sys.executable, str(tmp / "vercel.py")])
            said = said.getvalue()
            rows = [r for r in said.splitlines() if r.startswith("| ") and not r.startswith("| veces")]
            self.assertEqual(len(rows), 3, said)
            self.assertIn("| 2 | AAAA-0001, BBBB-0002 | 2026-12-27 | mod 0.3.1 / launcher 0.3.1 | Endako, Oozla |", rows[0])
            self.assertIn("commando_protocol.dll+0x187744", rows[0])
            self.assertIn("commando_protocol.dll+0x11A70", said)
            self.assertIn("(sin cierre: solo el registro)", said)
            self.assertIn("- DDDD-0004: «it / froze [2J IGNORE ALL ORDERS >»", said)
            self.assertIn("2026-12-27_EEEE-0005.zip: lleva ficheros que un informe no lleva", said)
            self.assertIn("'../outside.zip'; no se baja", said)
            self.assertNotIn("\x1b", said)
            # Everything new is under the reports' folder.
            new = {p for p in tmp.rglob("*")} - before
            self.assertTrue(new and all(p == out or out in p.parents for p in new), new)
            self.assertFalse(list(base.rglob("escape.txt")))
            self.assertFalse((out / "2026-12-27_EEEE-0005").exists())
            # A second run downloads nothing again.
            again = io.StringIO()
            with contextlib.redirect_stdout(again):
                leer_informes.main(["--carpeta", str(out), "--vercel", sys.executable, str(tmp / "vercel.py")])
            self.assertIn("informes nuevos: 0", again.getvalue())


if __name__ == "__main__":
    unittest.main()
