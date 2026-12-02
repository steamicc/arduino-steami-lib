# SPDX-License-Identifier: GPL-3.0-or-later
"""Rules of #include <STeaMi.h> in the examples.

Every example that includes a driver header (<Steami...h>) includes the
umbrella header STeaMi.h just before the first of them, so that all the
examples share one precompiled set of headers. The driver includes stay: the
next line names the driver the example shows. clang-format (SortIncludes)
keeps STeaMi.h after Arduino.h, at this exact place.

An example without any driver header (the BLE-only ones) does not include
STeaMi.h: it would pull every driver into its binary.

SteamiBoard.h reads STEAMI_BOARD_V1A/B/C under #pragma once, so a #define of
one of them placed after #include <STeaMi.h> is ignored without a message.
None may follow the include, even commented out (BoardInfo tells the user to
uncomment it).
"""

from __future__ import annotations

import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

UMBRELLA = "STeaMi.h"
INCLUDE = re.compile(r"^\s*#\s*include\s*[<\"]([^>\"]+)[>\"]")
BOARD_DEFINE = re.compile(r"#\s*define\s+STEAMI_BOARD_")


def is_driver_header(name: str) -> bool:
    """A driver header of the library: Steami<Something>.h (not STeaMi.h)."""
    return name.startswith("Steami") and name.endswith(".h")


def violations(text: str) -> list[str]:
    """Return the broken rules of one example, empty when it follows them."""
    lines = text.splitlines()
    includes = [(i, m.group(1)) for i, line in enumerate(lines) if (m := INCLUDE.match(line))]
    names = [name for _, name in includes]
    driver_positions = [k for k, name in enumerate(names) if is_driver_header(name)]
    found: list[str] = []
    if not driver_positions:
        if UMBRELLA in names:
            found.append(f"<{UMBRELLA}> without any <Steami...h> header")
        return found
    first = driver_positions[0]
    if first == 0 or names[first - 1] != UMBRELLA:
        found.append(f"the include before <{names[first]}> is not <{UMBRELLA}>")
    umbrella_lines = [i for i, name in includes if name == UMBRELLA]
    if umbrella_lines:
        after = [
            i + 1 for i in range(umbrella_lines[0] + 1, len(lines)) if BOARD_DEFINE.search(lines[i])
        ]
        if after:
            found.append(f"#define STEAMI_BOARD_ after <{UMBRELLA}> (line {after[0]})")
    return found


def examples() -> list[Path]:
    return sorted((ROOT / "lib").glob("*/examples/**/*.ino"))


GOOD = """// SPDX-License-Identifier: GPL-3.0-or-later
// #define STEAMI_BOARD_V1C
#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <math.h>
"""

BLE_ONLY = """// SPDX-License-Identifier: GPL-3.0-or-later
#include <Arduino.h>
#include <STM32duinoBLE.h>
"""


class UmbrellaIncludeRulesTest(unittest.TestCase):
    def test_good_fixtures_pass(self) -> None:
        self.assertEqual(violations(GOOD), [])
        self.assertEqual(violations(BLE_ONLY), [])
        ble_with_driver = BLE_ONLY + "#include <STeaMi.h>\n#include <SteamiTemperature.h>\n"
        self.assertEqual(violations(ble_with_driver), [])

    def test_missing_umbrella_fails(self) -> None:
        text = GOOD.replace("#include <STeaMi.h>\n", "")
        self.assertEqual(len(violations(text)), 1)
        self.assertIn("is not <STeaMi.h>", violations(text)[0])

    def test_umbrella_after_the_first_driver_header_fails(self) -> None:
        text = GOOD.replace(
            "#include <STeaMi.h>\n#include <SteamiBoard.h>\n",
            "#include <SteamiBoard.h>\n#include <STeaMi.h>\n",
        )
        self.assertIn("is not <STeaMi.h>", " ".join(violations(text)))

    def test_umbrella_not_right_before_the_first_driver_header_fails(self) -> None:
        text = GOOD.replace(
            "#include <STeaMi.h>\n#include <SteamiBoard.h>\n",
            "#include <STeaMi.h>\n#include <string.h>\n#include <SteamiBoard.h>\n",
        )
        self.assertIn("is not <STeaMi.h>", " ".join(violations(text)))

    def test_umbrella_without_driver_header_fails(self) -> None:
        text = BLE_ONLY + "#include <STeaMi.h>\n"
        self.assertEqual(violations(text), ["<STeaMi.h> without any <Steami...h> header"])

    def test_board_define_after_the_umbrella_fails(self) -> None:
        for define in ("#define STEAMI_BOARD_V1C", "// #define STEAMI_BOARD_V1B"):
            with self.subTest(define=define):
                text = GOOD.replace("#include <math.h>\n", f"#include <math.h>\n{define}\n")
                self.assertEqual(
                    violations(text), ["#define STEAMI_BOARD_ after <STeaMi.h> (line 7)"]
                )

    def test_every_example_follows_the_rules(self) -> None:
        sketches = examples()
        self.assertTrue(sketches, "no example found")
        offenders = {
            str(p.relative_to(ROOT)): found
            for p in sketches
            if (found := violations(p.read_text(encoding="utf-8", errors="replace")))
        }
        self.assertEqual(offenders, {})

    def test_board_info_keeps_its_define_before_the_umbrella(self) -> None:
        board_info = ROOT / "lib" / "steami_board" / "examples" / "BoardInfo" / "BoardInfo.ino"
        text = board_info.read_text(encoding="utf-8")
        self.assertIn("// #define STEAMI_BOARD_V1C", text, "BoardInfo lost its define")
        self.assertIn("#include <STeaMi.h>", text)
        self.assertLess(
            text.index("// #define STEAMI_BOARD_V1C"), text.index("#include <STeaMi.h>")
        )


if __name__ == "__main__":
    unittest.main()
