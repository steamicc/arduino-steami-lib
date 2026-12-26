# SPDX-License-Identifier: GPL-3.0-or-later
"""Rules of the code that depends on the target (lib/steami_platform).

SteamiPlatform.h names the target: STEAMI_TARGET_STM32, STEAMI_TARGET_HOST or
STEAMI_TARGET_SIM. The other sources test these names, never the macros of a
core or of a test build: "UNIT_TEST and not STM32" leaves out the simulator.

ARDUINO is another question, "is this built as a sketch?", with the same
answer for the board and a simulator: the rules leave it alone.

A source that tests a name includes SteamiPlatform.h itself, before: without
the header, the name is undefined and the guard is silently false.

The internal SPI bus is built in SteamiInternalSpi.h only: two SPIClass
objects on it do not share their state.
"""

from __future__ import annotations

import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

DIRECTIVE = re.compile(r"^\s*#\s*(?:if|ifdef|ifndef|elif)\b(.*)")
RAW_MACRO = re.compile(r"\b(UNIT_TEST|PIO_UNIT_TESTING|ARDUINO_ARCH_STM32|STEAMI_SIM)\b")
TARGET = re.compile(r"\bSTEAMI_TARGET_(?:STM32|HOST|SIM)\b")
PLATFORM_INCLUDE = re.compile(r"^\s*#\s*include\s*[<\"]SteamiPlatform\.h[>\"]")
INTERNAL_SPI = re.compile(r"\bSPI_INT_(?:MOSI|SCK)\b")  # SPI_INT_MISO is the D/C pin of the display

PLATFORM = "lib/steami_platform/src/SteamiPlatform.h"
INTERNAL_SPI_HEADER = "lib/steami_platform/src/SteamiInternalSpi.h"

# Where a raw macro is right.
ALLOWED = {
    PLATFORM: {"UNIT_TEST", "ARDUINO_ARCH_STM32", "STEAMI_SIM"},
    # A question of test, not of target: a board suite does not link the boot eyes by itself.
    "lib/steami_board/src/SteamiBoot.h": {"UNIT_TEST"},
}


def violations(name: str, text: str) -> list[str]:
    """Return the broken rules of one source, empty when it follows them."""
    found: list[str] = []
    included = name == PLATFORM
    late = False
    internal_spi = False
    joined = text.replace("\\\n", " ")  # a condition may span several lines
    for line in joined.splitlines():
        code = line.split("//", 1)[0]
        if match := DIRECTIVE.match(code):
            raw = set(RAW_MACRO.findall(match.group(1))) - ALLOWED.get(name, set())
            found += [f"tests {macro}, not a STEAMI_TARGET_ name" for macro in sorted(raw)]
            late = late or (not included and bool(TARGET.search(match.group(1))))
        included = included or bool(PLATFORM_INCLUDE.match(code))
        internal_spi = internal_spi or bool(INTERNAL_SPI.search(code))
    if internal_spi and name != INTERNAL_SPI_HEADER:
        found.append("builds the internal SPI bus: use SteamiInternalSpi.h")
    if late:
        found.append("tests a STEAMI_TARGET_ name without including SteamiPlatform.h before")
    return found


def sources() -> list[Path]:
    folders = [*(ROOT / "lib").glob("*/src"), ROOT / "tests" / "jacdac_emulator"]
    return sorted(
        p for folder in folders for p in folder.rglob("*") if p.suffix in (".cpp", ".h", ".ino")
    )


GOOD = """#include <SteamiPlatform.h>
#if defined(STEAMI_TARGET_STM32) && defined(SAI1)
#endif
"""


class TargetGuardRulesTest(unittest.TestCase):
    def test_good_fixture_passes(self) -> None:
        self.assertEqual(violations("lib/a/src/A.cpp", GOOD), [])
        self.assertEqual(violations("lib/a/src/A.cpp", "// UNIT_TEST\nint a;\n"), [])

    def test_raw_macro_fails(self) -> None:
        for line in (
            "#ifdef UNIT_TEST",
            "#ifndef UNIT_TEST",
            "#if defined(ARDUINO_ARCH_STM32)",
            "#elif defined(STEAMI_SIM)",
            "#ifdef PIO_UNIT_TESTING",
            "#if defined(SAI1) && \\\n    !defined(UNIT_TEST)",
        ):
            with self.subTest(line=line):
                self.assertEqual(len(violations("lib/a/src/A.cpp", line + "\n#endif\n")), 1)

    def test_a_file_is_allowed_its_own_macros_only(self) -> None:
        boot = "lib/steami_board/src/SteamiBoot.h"
        self.assertEqual(violations(boot, "#ifdef UNIT_TEST\n"), [])
        self.assertEqual(len(violations(boot, "#ifdef ARDUINO_ARCH_STM32\n")), 1)

    def test_target_name_without_the_header_fails(self) -> None:
        text = GOOD.replace("#include <SteamiPlatform.h>\n", "")
        self.assertIn("without including", " ".join(violations("lib/a/src/A.cpp", text)))

    def test_target_name_before_the_header_fails(self) -> None:
        text = "#ifdef STEAMI_TARGET_STM32\n#include <SteamiPlatform.h>\n#endif\n"
        self.assertIn("without including", " ".join(violations("lib/a/src/A.cpp", text)))

    def test_second_internal_spi_bus_fails(self) -> None:
        for text in (
            "static SPIClass spi(SPI_INT_MOSI, SPI_INT_MISO, SPI_INT_SCK);\n",
            "A::A() : _spi(SPI_INT_MOSI, SPI_INT_MISO, SPI_INT_SCK) {}\n",
            "auto* spi = new SPIClass(\n    SPI_INT_MOSI, SPI_INT_MISO, SPI_INT_SCK);\n",
        ):
            with self.subTest(text=text):
                self.assertEqual(len(violations("lib/a/src/A.cpp", text)), 1)
                self.assertEqual(violations(INTERNAL_SPI_HEADER, text), [])

    def test_internal_miso_is_the_dc_pin(self) -> None:
        self.assertEqual(violations("lib/a/src/A.cpp", "begin(SPI_INT_MISO, CS_DISPLAY);\n"), [])

    def test_every_source_follows_the_rules(self) -> None:
        files = sources()
        self.assertTrue(files, "no source found")
        names = {str(p.relative_to(ROOT)) for p in files}
        self.assertLessEqual(set(ALLOWED) | {INTERNAL_SPI_HEADER}, names, "a listed file is gone")
        offenders = {
            name: found
            for p in files
            if (
                found := violations(
                    name := str(p.relative_to(ROOT)),
                    p.read_text(encoding="utf-8", errors="replace"),
                )
            )
        }
        self.assertEqual(offenders, {})


if __name__ == "__main__":
    unittest.main()
