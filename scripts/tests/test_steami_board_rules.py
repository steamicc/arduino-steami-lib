# SPDX-License-Identifier: GPL-3.0-or-later
"""Rules of the STEAMI_BOARD_ compile-time override (lib/steami_board)."""

from __future__ import annotations

import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

# A preprocessor use of the board macros: #ifdef / #ifndef / defined(...).
MACRO_USE = re.compile(r"(#\s*if(n)?def\s+|defined\s*\(?\s*)STEAMI_BOARD_")
BOOT_EYES_MACRO_USE = re.compile(r"(#\s*if(n)?def\s+|defined\s*\(?\s*)STEAMI_NO_BOOT_EYES\b")


# A conversion newlib-nano, the C library of the board, does not write: a 64-bit integer (%llu
# prints "lu") or a float (nothing, unless the sketch links the float printf).
NANO_PRINTF = re.compile(r"%[-+ #0]*[0-9*]*(\.[0-9*]+)?(ll[diuxX]|[fFeEgGaA])")


class SteamiBoardRulesTest(unittest.TestCase):
    def test_no_printf_conversion_the_board_cannot_write(self) -> None:
        self.assertTrue(NANO_PRINTF.search('"%llu"'), "matcher is blind")
        self.assertTrue(NANO_PRINTF.search('"%5.2f"'), "matcher is blind")
        self.assertFalse(NANO_PRINTF.search('"%s 0x%02X %lu"'), "matcher is too wide")
        sources = sorted(p for p in (ROOT / "lib").glob("*/src/*") if p.suffix in (".cpp", ".h"))
        self.assertTrue(sources, "no library sources found")
        offenders = []
        for path in sources:
            for number, line in enumerate(
                path.read_text(encoding="utf-8", errors="replace").splitlines(), 1
            ):
                code = line.split("//", 1)[0]
                if any(NANO_PRINTF.search(s) for s in re.findall(r'"(?:[^"\\]|\\.)*"', code)):
                    offenders.append(f"{path.relative_to(ROOT)}:{number}")
        self.assertEqual(offenders, [])

    def test_two_macros_in_one_unit_fail_to_compile(self) -> None:
        compiler = shutil.which("c++")
        if compiler is None:
            self.skipTest("no c++ compiler on PATH")
        tests = ROOT / "tests"
        includes = ["-I", str(tests / "native" / "helpers"), "-I", str(tests / "shared")]
        for src in sorted((ROOT / "lib").glob("*/src")):
            includes += ["-I", str(src)]
        with tempfile.TemporaryDirectory() as tmp:
            unit = Path(tmp) / "two_macros.cpp"
            unit.write_text(
                "#define STEAMI_BOARD_V1B\n"
                "#define STEAMI_BOARD_V1C\n"
                '#include "SteamiBoard.h"\n',
                encoding="utf-8",
            )
            result = subprocess.run(
                [compiler, "-std=c++17", "-fsyntax-only", *includes, str(unit)],
                capture_output=True,
                text=True,
                cwd=ROOT,
                check=False,
            )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Define only one of STEAMI_BOARD_V1A", result.stderr)

    def test_no_board_macro_in_library_sources(self) -> None:
        self.assertTrue(MACRO_USE.search("#ifdef STEAMI_BOARD_V1C"), "matcher is blind")
        self.assertTrue(MACRO_USE.search("#if defined(STEAMI_BOARD_V1B)"), "matcher is blind")
        sources = sorted((ROOT / "lib").glob("*/src/*.cpp"))
        self.assertTrue(sources, "no library sources found")
        offenders = [
            str(p.relative_to(ROOT))
            for p in sources
            if MACRO_USE.search(p.read_text(encoding="utf-8", errors="replace"))
        ]
        self.assertEqual(offenders, [])

    def test_no_boot_eyes_macro_in_library_sources(self) -> None:
        self.assertTrue(
            BOOT_EYES_MACRO_USE.search("#ifdef STEAMI_NO_BOOT_EYES"), "matcher is blind"
        )
        self.assertTrue(
            BOOT_EYES_MACRO_USE.search("#if defined(STEAMI_NO_BOOT_EYES)"), "matcher is blind"
        )
        sources = sorted((ROOT / "lib").glob("*/src/*.cpp"))
        self.assertTrue(sources, "no library sources found")
        offenders = [
            str(p.relative_to(ROOT))
            for p in sources
            if BOOT_EYES_MACRO_USE.search(p.read_text(encoding="utf-8", errors="replace"))
        ]
        self.assertEqual(offenders, [])


if __name__ == "__main__":
    unittest.main()
