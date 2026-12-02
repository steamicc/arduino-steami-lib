# SPDX-License-Identifier: GPL-3.0-or-later
"""Tests for scripts/compile-package-examples.sh, with a fake arduino-cli."""

from __future__ import annotations

import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
SCRIPT = ROOT / "scripts" / "compile-package-examples.sh"

# One JSON line per `compile` call in $FAKE_CALLS_LOG: the build path, the
# sketch folder and its files, whether the build path was empty, and the
# example compiled (read from the "// example COMPONENT/name" first line).
# The binary holds the sketch object, so a stale object shows in the .bin.
FAKE_ARDUINO_CLI = """\
#!/usr/bin/env python3
import json
import os
import sys
from pathlib import Path

args = sys.argv[1:]
if args[:3] == ["config", "get", "directories.user"]:
    print(os.environ["FAKE_USER_DIR"])
    sys.exit(0)
if not args or args[0] != "compile":
    sys.exit(1)

build = None
for prev, arg in zip(args, args[1:]):
    if prev == "--build-path":
        build = Path(arg)
sketch = Path(args[-1])
source = (sketch / f"{sketch.name}.ino").read_text(encoding="utf-8")
record = {
    "build_path": str(build) if build else None,
    "sketch": str(sketch),
    "files": sorted(p.name for p in sketch.iterdir()),
    "tree": sorted(p.relative_to(sketch).as_posix() for p in sketch.rglob("*") if p.is_file()),
    "build_empty": build is None or not build.exists() or not any(build.iterdir()),
    "example": source.split("\\n", 1)[0].removeprefix("// example "),
}
with open(os.environ["FAKE_CALLS_LOG"], "a", encoding="utf-8") as calls:
    calls.write(json.dumps(record) + "\\n")

if "FAIL" in source:
    print(f"{sketch}/{sketch.name}.ino:39:5: error: 'FAIL' was not declared", file=sys.stderr)
    sys.exit(1)
if build is None:
    sys.exit(0)
# Worst case of the timestamp check of arduino-cli: an existing sketch
# object is always reused.
obj = build / "sketch" / f"{sketch.name}.ino.cpp.o"
if not obj.exists():
    obj.parent.mkdir(parents=True, exist_ok=True)
    obj.write_text(source, encoding="utf-8")
if "NOBIN" not in source:
    (build / f"{sketch.name}.ino.bin").write_text(obj.read_text(encoding="utf-8"))
"""


class CompilePackageExamplesTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        self.user = self.tmp / "user"
        self.calls = self.tmp / "appels.log"
        self.calls.touch()

        bin_dir = self.tmp / "bin"
        bin_dir.mkdir()
        cli = bin_dir / "arduino-cli"
        cli.write_text(FAKE_ARDUINO_CLI, encoding="utf-8")
        cli.chmod(0o755)
        self.bin_dir = bin_dir

        self.pkg = self.tmp / "pkg"
        (self.pkg / "library.properties").parent.mkdir()
        (self.pkg / "library.properties").write_text("name=STeaMi\n", encoding="utf-8")
        (self.pkg / "src").mkdir()
        for header in ("Alpha.h", "Zeta.h"):
            (self.pkg / "src" / header).write_text("", encoding="utf-8")
        self.add_example("A", "x")
        self.add_example("WSEN-HIDS", "y")

    def add_example(self, component, example, body="", extra=()):
        sketch = self.pkg / "examples" / component / example
        sketch.mkdir(parents=True)
        (sketch / f"{example}.ino").write_text(self.source(component, example, body), "utf-8")
        for name in extra:
            (sketch / name).parent.mkdir(parents=True, exist_ok=True)
            (sketch / name).write_text("", encoding="utf-8")

    def set_body(self, component, example, body):
        sketch = self.pkg / "examples" / component / example
        (sketch / f"{example}.ino").write_text(self.source(component, example, body), "utf-8")

    @staticmethod
    def source(component, example, body=""):
        return f"// example {component}/{example}\nvoid setup() {{}}\n{body}"

    def env(self):
        env = dict(os.environ)
        env["PATH"] = f"{self.bin_dir}:{env['PATH']}"
        env["FAKE_USER_DIR"] = str(self.user)
        env["FAKE_CALLS_LOG"] = str(self.calls)
        return env

    def records(self):
        lines = self.calls.read_text(encoding="utf-8").splitlines()
        return [json.loads(line) for line in lines]

    def run_script(self, *args, only_lines=None):
        args = list(args)
        if only_lines is not None:
            only = self.tmp / "exemples.txt"
            only.write_text("\n".join(only_lines) + "\n", encoding="utf-8")
            args += ["--only", str(only)]
        result = subprocess.run(
            ["bash", str(SCRIPT), str(self.pkg), *args],
            capture_output=True,
            text=True,
            env=self.env(),
            check=False,
        )
        appels = [record["example"] for record in self.records()]
        return result, appels

    def test_only_compile_la_liste(self):
        result, appels = self.run_script(only_lines=["", "lib/wsen-hids/examples/y", ""])
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("Total: 1 | Passed: 1 | Failed: 0", result.stdout)
        self.assertEqual(appels, ["WSEN-HIDS/y"])

    def test_sans_only_compile_tout(self):
        # Sorted by the library headers included, then by name: A/x includes
        # a header of the package, WSEN-HIDS/y and B/z none.
        self.set_body("A", "x", "#include <Zeta.h>\n")
        self.add_example("B", "z")
        result, appels = self.run_script()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("Total: 3 | Passed: 3 | Failed: 0", result.stdout)
        self.assertEqual(appels, ["B/z", "WSEN-HIDS/y", "A/x"])

    def test_tri_par_suite_d_en_tetes(self):
        self.set_body("A", "x", "#include <Zeta.h>\n#include <Alpha.h>\n")
        self.set_body("WSEN-HIDS", "y", "#include <Zeta.h>\n")
        self.add_example("B", "z", "#include <Alpha.h>\n#include <Zeta.h>\n")
        self.add_example("C", "local", '#include "config.h"\n#include <Zeta.h>\n', ["config.h"])
        result, appels = self.run_script()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(appels, ["B/z", "C/local", "WSEN-HIDS/y", "A/x"])

    def test_bibliotheques_utilisateur_comptent(self):
        other = self.user / "libraries" / "Other" / "src"
        other.mkdir(parents=True)
        (other / "Other.h").write_text("", encoding="utf-8")
        legacy = self.user / "libraries" / "Legacy"
        legacy.mkdir(parents=True)
        (legacy / "Legacy.h").write_text("", encoding="utf-8")
        self.set_body("A", "x", "#include <Other.h>\n")
        self.add_example("B", "z", "#include <Legacy.h>\n")
        result, appels = self.run_script()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(appels, ["WSEN-HIDS/y", "B/z", "A/x"])

    def test_only_est_trie(self):
        self.add_example("B", "z")
        self.add_example("C", "a", "#include <Alpha.h>\n")
        result, appels = self.run_script(
            only_lines=["lib/c/examples/a", "lib/wsen-hids/examples/y", "lib/b/examples/z"]
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(appels, ["B/z", "WSEN-HIDS/y", "C/a"])

    def test_only_doublons_conserves(self):
        result, appels = self.run_script(
            only_lines=["lib/wsen-hids/examples/y", "lib/a/examples/x", "lib/wsen-hids/examples/y"]
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("Total: 3 | Passed: 3 | Failed: 0", result.stdout)
        self.assertEqual(appels, ["A/x", "WSEN-HIDS/y", "WSEN-HIDS/y"])

    def test_nom_avec_espace_et_accent(self):
        self.add_example("A", "mon exemple é", "#include <Alpha.h>\n")
        result, appels = self.run_script()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(appels, ["A/x", "WSEN-HIDS/y", "A/mon exemple é"])
        self.assertIn("PASS A/mon exemple é", result.stdout)

    def test_echec_du_tri_code_2(self):
        (self.pkg / "src" / "Alpha.h").unlink()
        (self.pkg / "src" / "Zeta.h").unlink()
        (self.pkg / "src").rmdir()
        result, appels = self.run_script()
        self.assertEqual(result.returncode, 2)
        self.assertIn("src", result.stderr)
        self.assertEqual(appels, [])

    def test_fichiers_non_compiles_non_copies(self):
        self.add_example(
            "A",
            "docs",
            extra=[
                "README.md",
                "notes.adoc",
                "data.json",
                "src/extra.cpp",
                "src/doc.md",
                "extra.h",
            ],
        )
        result, _ = self.run_script(only_lines=["lib/a/examples/docs"])
        self.assertEqual(result.returncode, 0, result.stderr)
        (record,) = self.records()
        self.assertEqual(record["tree"], ["extra.h", "sketch.ino", "src/extra.cpp"])

    def test_recapitulatif_echecs_trie(self):
        self.set_body("A", "x", "#include <Zeta.h>\nFAIL\n")
        self.set_body("WSEN-HIDS", "y", "FAIL\n")
        self.add_example("B", "ok")
        result, appels = self.run_script()
        self.assertEqual(result.returncode, 1)
        self.assertEqual(appels, ["B/ok", "WSEN-HIDS/y", "A/x"])
        self.assertIn("Total: 3 | Passed: 1 | Failed: 2", result.stdout)
        self.assertTrue(
            result.stdout.endswith("Failed examples:\n  A/x\n  WSEN-HIDS/y\n"), result.stdout
        )

    def test_only_refuse_un_exemple_absent(self):
        result, appels = self.run_script(only_lines=["lib/a/examples/absent"])
        self.assertEqual(result.returncode, 2)
        self.assertIn("lib/a/examples/absent", result.stderr)
        self.assertEqual(appels, [])

    def test_only_refuse_une_ligne_mal_formee(self):
        result, appels = self.run_script(only_lines=["lib/a/x"])
        self.assertEqual(result.returncode, 2)
        self.assertIn("lib/a/x", result.stderr)
        self.assertEqual(appels, [])

    def test_output_dir_et_only_ensemble(self):
        out = self.tmp / "bins"
        result, appels = self.run_script(
            "--output-dir", str(out), only_lines=["lib/wsen-hids/examples/y"]
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(appels, ["WSEN-HIDS/y"])
        self.assertTrue((out / "WSEN-HIDS" / "y.bin").is_file())
        self.assertFalse((out / "A").exists())

    def test_options_dans_n_importe_quel_ordre(self):
        out = self.tmp / "bins"
        only = self.tmp / "exemples.txt"
        only.write_text("lib/a/examples/x\n", encoding="utf-8")
        result = subprocess.run(
            ["bash", str(SCRIPT), str(self.pkg), "--only", str(only), "--output-dir", str(out)],
            capture_output=True,
            text=True,
            env=self.env(),
            check=False,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue((out / "A" / "x.bin").is_file())

    def test_ligne_build_host_en_tete(self):
        result, _ = self.run_script()
        self.assertEqual(result.returncode, 0, result.stderr)
        lines = result.stdout.splitlines()
        self.assertRegex(lines[0], r"^Build host: \S+ CPU, .+$")
        self.assertEqual(sum(line.startswith("Build host:") for line in lines), 1)

    def test_dossier_de_build_partage(self):
        result, appels = self.run_script()
        self.assertEqual(result.returncode, 0, result.stderr)
        records = self.records()
        self.assertEqual(appels, ["A/x", "WSEN-HIDS/y"])
        build_paths = {record["build_path"] for record in records}
        self.assertEqual(len(build_paths), 1)
        self.assertIsNotNone(build_paths.pop())
        for record in records:
            self.assertEqual(Path(record["sketch"]).name, "sketch")
            self.assertIn("sketch.ino", record["files"])

    def test_binaires_distincts_par_exemple(self):
        out = self.tmp / "bins"
        result, _ = self.run_script("--output-dir", str(out))
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual((out / "A" / "x.bin").read_text(), self.source("A", "x"))
        self.assertEqual((out / "WSEN-HIDS" / "y.bin").read_text(), self.source("WSEN-HIDS", "y"))

    def test_dossier_croquis_recree(self):
        (self.pkg / "examples" / "A" / "x" / "notes.h").write_text("", encoding="utf-8")
        result, appels = self.run_script()
        self.assertEqual(result.returncode, 0, result.stderr)
        first, second = self.records()
        self.assertEqual(first["sketch"], second["sketch"])
        self.assertEqual(first["files"], ["notes.h", "sketch.ino"])
        self.assertEqual(second["files"], ["sketch.ino"])

    def test_build_opt_isole(self):
        self.add_example("B", "opt", extra=["build_opt.h"])
        out = self.tmp / "bins"
        result, appels = self.run_script("--output-dir", str(out))
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(appels, ["A/x", "B/opt", "WSEN-HIDS/y"])
        x, opt, y = self.records()
        self.assertEqual(x["build_path"], y["build_path"])
        self.assertNotEqual(opt["build_path"], x["build_path"])
        self.assertTrue(opt["build_empty"])
        self.assertFalse(Path(opt["build_path"]).exists())
        self.assertEqual((out / "B" / "opt.bin").read_text(), self.source("B", "opt"))
        self.assertEqual((out / "WSEN-HIDS" / "y.bin").read_text(), self.source("WSEN-HIDS", "y"))

    def test_echec_sans_binaire_et_vrai_nom(self):
        (self.pkg / "examples" / "WSEN-HIDS" / "y" / "y.ino").write_text(
            self.source("WSEN-HIDS", "y", "FAIL\n"), encoding="utf-8"
        )
        out = self.tmp / "bins"
        result, appels = self.run_script("--output-dir", str(out))
        self.assertEqual(result.returncode, 1)
        self.assertEqual(appels, ["A/x", "WSEN-HIDS/y"])
        self.assertIn("PASS A/x", result.stdout)
        self.assertIn("FAIL WSEN-HIDS/y", result.stdout)
        self.assertRegex(result.stdout, r"(?m)^    examples/WSEN-HIDS/y/y\.ino:39:5: error")
        self.assertNotIn("sketch.ino", result.stdout)
        self.assertIn("Total: 2 | Passed: 1 | Failed: 1", result.stdout)
        self.assertTrue((out / "A" / "x.bin").is_file())
        self.assertFalse((out / "WSEN-HIDS" / "y.bin").exists())

    def test_pas_de_binaire_repris_du_precedent(self):
        # The compiler "succeeds" without writing a binary: the binary of A/x,
        # still in the shared build path, must not be taken for WSEN-HIDS/y.
        (self.pkg / "examples" / "WSEN-HIDS" / "y" / "y.ino").write_text(
            self.source("WSEN-HIDS", "y", "// NOBIN\n"), encoding="utf-8"
        )
        out = self.tmp / "bins"
        result, _ = self.run_script("--output-dir", str(out))
        self.assertEqual(result.returncode, 1)
        self.assertIn("FAIL WSEN-HIDS/y", result.stdout)
        self.assertFalse((out / "WSEN-HIDS" / "y.bin").exists())

    def test_binaire_d_un_run_precedent_supprime(self):
        out = self.tmp / "bins"
        (out / "WSEN-HIDS").mkdir(parents=True)
        (out / "WSEN-HIDS" / "y.bin").write_text("old", encoding="utf-8")
        (self.pkg / "examples" / "WSEN-HIDS" / "y" / "y.ino").write_text(
            self.source("WSEN-HIDS", "y", "FAIL\n"), encoding="utf-8"
        )
        result, _ = self.run_script("--output-dir", str(out))
        self.assertEqual(result.returncode, 1)
        self.assertFalse((out / "WSEN-HIDS" / "y.bin").exists())


if __name__ == "__main__":
    unittest.main()
