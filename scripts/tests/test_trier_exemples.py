# SPDX-License-Identifier: GPL-3.0-or-later
"""Unit tests for scripts/trier_exemples.py (order of the package examples)."""

from __future__ import annotations

import importlib.util
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
SCRIPT = ROOT / "scripts" / "trier_exemples.py"


def load():
    spec = importlib.util.spec_from_file_location("trier_exemples", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


trier = load()


class TrierExemplesTest(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        self.examples = self.tmp / "examples"
        self.src = self.tmp / "src"
        self.src.mkdir()

    def sketch(self, name: str, ino: str, others: dict[str, str] | None = None) -> Path:
        """Create examples/<name>/<example>.ino and the other files given."""
        sketch = self.examples / name
        sketch.mkdir(parents=True)
        (sketch / f"{name.split('/')[-1]}.ino").write_text(ino, encoding="utf-8")
        for relative, text in (others or {}).items():
            path = sketch / relative
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding="utf-8")
        return sketch

    def headers(self, *names: str) -> set[str]:
        for name in names:
            (self.src / name).write_text("", encoding="utf-8")
        return trier.library_headers([self.src])

    def run_cli(self, stdin: str, *args: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, "-I", str(SCRIPT), *args],
            input=stdin,
            capture_output=True,
            text=True,
            encoding="utf-8",
            check=False,
        )

    def test_en_tetes_recursifs(self):
        (self.src / "sub").mkdir()
        (self.src / "sub" / "B.hpp").write_text("", encoding="utf-8")
        (self.src / "A.h").write_text("", encoding="utf-8")
        (self.src / "A.cpp").write_text("", encoding="utf-8")
        self.assertEqual(trier.library_headers([self.src]), {"A.h", "B.hpp"})

    def test_cle_suit_l_ordre_du_ino(self):
        headers = self.headers("SteamiGC9A01.h", "SteamiBoard.h")
        sketch = self.sketch(
            "GC9A01/x",
            "#include <Arduino.h>\n#include <SteamiGC9A01.h>\n#include  < SteamiBoard.h >\n",
        )
        self.assertEqual(trier.include_key(sketch, headers), ("SteamiGC9A01.h", "SteamiBoard.h"))

    def test_cle_ignore_en_tete_local(self):
        headers = self.headers("A.h")
        sketch = self.sketch(
            "A/x", '#include "config.h"\n#include <A.h>\n', {"config.h": "#pragma once\n"}
        )
        self.assertEqual(trier.include_key(sketch, headers), ("A.h",))

    def test_cle_ignore_les_commentaires(self):
        headers = self.headers("A.h", "B.h")
        sketch = self.sketch("A/x", "// #include <B.h>\n#include <A.h> // not <B.h>\n")
        self.assertEqual(trier.include_key(sketch, headers), ("A.h",))

    def test_cle_sans_doublon_et_sources_annexes(self):
        # C.h is a library header: only skipping notes.md keeps it out of the key.
        headers = self.headers("A.h", "B.h", "C.h")
        sketch = self.sketch(
            "A/x",
            "#include <A.h>\n",
            {"src/x.cpp": '#include <A.h>\n#include "B.h"\n', "notes.md": "#include <C.h>\n"},
        )
        self.assertEqual(trier.include_key(sketch, headers), ("A.h", "B.h"))

    def test_cle_vide(self):
        headers = self.headers("A.h")
        empty = self.sketch("Z/vide", "#include <Arduino.h>\nvoid setup() {}\n")
        self.sketch("A/x", "#include <A.h>\n")
        self.assertEqual(trier.include_key(empty, headers), ())
        examples = [(n, self.examples / n) for n in ("A/x", "Z/vide")]
        self.assertEqual(trier.sort_examples(examples, headers), ["Z/vide", "A/x"])

    def test_tri_deterministe(self):
        headers = self.headers("A.h", "B.h")
        for name in ("a/x", "B/x", "C/y"):
            self.sketch(name, "#include <A.h>\n")
        self.sketch("A/b", "#include <B.h>\n")
        expected = ["B/x", "C/y", "a/x", "A/b"]
        for order in (["a/x", "B/x", "C/y", "A/b"], ["A/b", "C/y", "a/x", "B/x"]):
            examples = [(n, self.examples / n) for n in order]
            self.assertEqual(trier.sort_examples(examples, headers), expected)

    def test_cli_lit_stdin_et_ecrit_stdout(self):
        self.headers("A.h", "B.h")
        self.sketch("X/b", "#include <B.h>\n")
        self.sketch("X/a", "#include <A.h>\n")
        self.sketch("Y/vide", "void setup() {}\n")
        result = self.run_cli(
            "X/b\nX/a\nY/vide\n",
            "--examples-dir",
            str(self.examples),
            "--src-dir",
            str(self.src),
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, "Y/vide\nX/a\nX/b\n")

    def test_cli_plusieurs_src_dir(self):
        other = self.tmp / "other"
        other.mkdir()
        (other / "B.h").write_text("", encoding="utf-8")
        self.headers("A.h")
        self.sketch("X/a", "#include <B.h>\n")
        self.sketch("X/b", "#include <A.h>\n")
        result = self.run_cli(
            "X/a\nX/b\n",
            "--examples-dir",
            str(self.examples),
            "--src-dir",
            str(self.src),
            "--src-dir",
            str(other),
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, "X/b\nX/a\n")

    def test_cli_dossier_absent_code_2(self):
        self.sketch("X/a", "void setup() {}\n")
        result = self.run_cli(
            "X/a\n",
            "--examples-dir",
            str(self.examples),
            "--src-dir",
            str(self.tmp / "absent"),
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("absent", result.stderr)
        self.assertEqual(result.stdout, "")

    def test_cli_exemple_absent_code_2(self):
        self.examples.mkdir()
        result = self.run_cli(
            "X/absent\n", "--examples-dir", str(self.examples), "--src-dir", str(self.src)
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("X/absent", result.stderr)

    def test_nom_avec_espace_et_accent(self):
        self.headers("A.h")
        self.sketch("É T/mon exemple", "#include <A.h>\n")
        self.sketch("A/b", "void setup() {}\n")
        result = self.run_cli(
            "É T/mon exemple\nA/b\n",
            "--examples-dir",
            str(self.examples),
            "--src-dir",
            str(self.src),
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, "A/b\nÉ T/mon exemple\n")


if __name__ == "__main__":
    unittest.main()
