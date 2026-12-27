# SPDX-License-Identifier: GPL-3.0-or-later
"""Rules of the code that depends on the target (lib/steami_platform).

SteamiTarget.h names the target: STEAMI_TARGET_STM32, STEAMI_TARGET_CODAL,
STEAMI_TARGET_HOST or STEAMI_TARGET_SIM. The other sources test these names, never the macros of a
core or of a test build: "UNIT_TEST and not STM32" leaves out the simulator.

ARDUINO is another question, "is this built as a sketch?", with the same
answer for the board and a simulator: the rules leave it alone.

A source that tests a name includes SteamiTarget.h itself, or a header of
lib/steami_platform that includes it, before: without
the header, the name is undefined and the guard is silently false.

The internal SPI bus is built in SteamiInternalSpi.h only: two SPIClass
objects on it do not share their state.

A driver core (*Core.h, *Core.cpp) is shared with CODAL: it includes the C and
C++ library, its constants, other cores, SteamiI2cDevice.h, SteamiInterrupt.h,
SteamiPin.h and SteamiTime.h, nothing of Arduino nor of CODAL. The filter and
the source of the microphone (SteamiPdmFilter, SteamiPdmSource) follow the
same rule.
"""

from __future__ import annotations

import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

DIRECTIVE = re.compile(r"^\s*#\s*(?:if|ifdef|ifndef|elif)\b(.*)")
RAW_MACRO = re.compile(
    r"\b(UNIT_TEST|PIO_UNIT_TESTING|ARDUINO_ARCH_STM32|STEAMI_SIM|STEAMI_CODAL)\b"
)
TARGET = re.compile(r"\bSTEAMI_TARGET_(?:STM32|CODAL|HOST|SIM)\b")
PLATFORM_INCLUDE = re.compile(
    r"^\s*#\s*include\s*[<\"]Steami(?:Target|Platform|I2cDevice|Interrupt|Lock|Pin)\.h[>\"]"
)
INTERNAL_SPI = re.compile(r"\bSPI_INT_(?:MOSI|SCK)\b")  # SPI_INT_MISO is the D/C pin of the display

CORE = re.compile(r"^lib/.*/Steami(?:\w+Core|PdmFilter|PdmSource)\.(?:h|cpp)$")
INCLUDE = re.compile(r"^\s*#\s*include\s*[<\"]([^>\"]+)[>\"]")
CORE_INCLUDES = re.compile(
    r"^(?:[a-z_]+|(?:arm_acle|assert|ctype|float|inttypes|limits|math|stdarg|stdbool|stddef|stdint"
    r"|stdio|stdlib|string|time)\.h|Steami\w+(?:_const|Core)\.h|Steami(?:I2cDevice|Interrupt|Pin|Target"
    r"|Time|PdmFilter|PdmSource)\.h)$"
)

TARGET_HEADER = "lib/steami_platform/src/SteamiTarget.h"
INTERNAL_SPI_HEADER = "lib/steami_platform/src/SteamiInternalSpi.h"

# Where a raw macro is right.
ALLOWED = {
    TARGET_HEADER: {"UNIT_TEST", "ARDUINO_ARCH_STM32", "STEAMI_SIM", "STEAMI_CODAL"},
    # A question of test, not of target: a board suite does not link the boot eyes by itself.
    "lib/steami_board/src/SteamiBoot.h": {"UNIT_TEST"},
}


def violations(name: str, text: str) -> list[str]:
    """Return the broken rules of one source, empty when it follows them."""
    found: list[str] = []
    included = name == TARGET_HEADER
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
        if CORE.search(name) and (match := INCLUDE.match(code)):
            header = match.group(1)
            if not CORE_INCLUDES.match(header):
                found.append(f"a driver core includes {header}")
        internal_spi = internal_spi or bool(INTERNAL_SPI.search(code))
    if internal_spi and name != INTERNAL_SPI_HEADER:
        found.append("builds the internal SPI bus: use SteamiInternalSpi.h")
    if late:
        found.append("tests a STEAMI_TARGET_ name without including SteamiTarget.h before")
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

    def test_a_core_includes_nothing_of_a_platform(self) -> None:
        core = "lib/a/src/SteamiACore.cpp"
        for header in (
            "Arduino.h",
            "Wire.h",
            "SPI.h",
            "SteamiPlatform.h",
            "SteamiA.h",
            "STM32I2C.h",
        ):
            with self.subTest(header=header):
                text = f"#include <{header}>\n"
                self.assertEqual(violations(core, text), [f"a driver core includes {header}"])
                self.assertEqual(violations("lib/a/src/SteamiA.cpp", text), [])
        for header in (
            "math.h",
            "algorithm",
            "SteamiI2cDevice.h",
            "SteamiInterrupt.h",
            "SteamiPdmSource.h",
            "SteamiPin.h",
            "SteamiTime.h",
            "SteamiA_const.h",
            "SteamiBCore.h",
        ):
            with self.subTest(header=header):
                self.assertEqual(violations(core, f'#include "{header}"\n'), [])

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
