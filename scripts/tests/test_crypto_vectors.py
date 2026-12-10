# SPDX-License-Identifier: GPL-3.0-or-later
"""Unit tests for scripts/crypto_vectors.py (C++ header of the Caesar and RSA vectors)."""

from __future__ import annotations

import importlib.util
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
SCRIPT = ROOT / "scripts" / "crypto_vectors.py"


def load():
    spec = importlib.util.spec_from_file_location("crypto_vectors", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


gen = load()


class CryptoVectorsTest(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.target = Path(tmp.name) / "out" / "crypto_vectors.h"

    def test_origin_names_the_files_and_the_branch(self) -> None:
        source = SCRIPT.read_text(encoding="utf-8")
        self.assertIn("feat/steami-functional-blocks", source)
        for path in ("generators/python/basic/text.js", "generators/python/basic/math.js"):
            self.assertIn(path, source)
        self.assertIn("constants/generators/functions.js", source)

    def test_caesar_known_values(self) -> None:
        ns = gen.load_helpers()
        self.assertEqual(ns["caesar_cipher"]("Hello, World!", 3, "ENCODE"), "Khoor, Zruog!")
        self.assertEqual(ns["caesar_cipher"]("Khoor", 3, "DECODE"), "Hello")
        self.assertEqual(ns["caesar_cipher"]("abc", -3, "ENCODE"), "xyz")
        self.assertEqual(ns["caesar_cipher"]("abc", 29, "ENCODE"), "def")

    def test_caesar_leaves_non_ascii_letters_alone(self) -> None:
        # MicroPython's str.isalpha() is ASCII only; CPython's would rewrite the accent.
        ns = gen.load_helpers()
        self.assertEqual(ns["caesar_cipher"]("é", 3, "ENCODE"), "é")

    def test_rsa_fixed_keys_are_valid(self) -> None:
        ns = gen.load_helpers()
        for key in gen.fixed_keys(ns):
            self.assertTrue(ns["math_isPrime"](key["p"]) and ns["math_isPrime"](key["q"]))
            self.assertTrue(
                key["p"] >> (key["bits"] - 1) == 1 and key["q"] >> (key["bits"] - 1) == 1
            )
            cipher = ns["math_RSA_cipher_message"]("saucisse", (key["n"], key["e"]))
            self.assertEqual(
                ns["math_RSA_decipher_message"](cipher, (key["n"], key["d"])), "saucisse"
            )

    def test_render_has_every_family(self) -> None:
        text = gen.render(gen.build())
        for name in ("CAESAR_CASES", "RSA_KEYS", "RSA_CIPHER_CASES", "RSA_DECIPHER_CASES"):
            self.assertIn(name, text)
        self.assertIn("scripts/crypto_vectors.py", text)

    def test_cases_cover_the_brief(self) -> None:
        data = gen.build()
        shifts = {c["shift"] for c in data["caesar"]}
        self.assertTrue({-3, 0, 3, 29} <= shifts)
        self.assertEqual({c["encrypt"] for c in data["caesar"]}, {True, False})
        self.assertEqual({k["bits"] for k in data["keys"]}, {8, 16, 32})
        self.assertTrue(any(c["expected"] is None for c in data["cipher"]))
        self.assertTrue(any(c["expected"] is None for c in data["decipher"]))

    def test_write_then_check(self) -> None:
        args = ["--target", str(self.target)]
        self.assertEqual(gen.main(args + ["--check"]), 1)  # no header yet
        self.assertEqual(gen.main(args), 0)
        self.assertEqual(gen.main(args + ["--check"]), 0)
        self.target.write_text("stale", encoding="utf-8")
        self.assertEqual(gen.main(args + ["--check"]), 1)

    def test_committed_header_is_up_to_date(self) -> None:
        self.assertEqual(gen.main(["--check"]), 0)


if __name__ == "__main__":
    unittest.main()
