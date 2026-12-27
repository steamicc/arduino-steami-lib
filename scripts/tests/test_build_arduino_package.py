# SPDX-License-Identifier: GPL-3.0-or-later
"""Unit tests for scripts/build-arduino-package.py."""

from __future__ import annotations

import contextlib
import importlib.util
import io
import sys
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parent.parent / "build-arduino-package.py"
FONTS_SCRIPT = SCRIPT.with_name("gen-spleen-fonts.py")
OUTILS_SCRIPT = SCRIPT.with_name("outils.py")
REAL_ROOT = SCRIPT.parent.parent


def load_module():
    spec = importlib.util.spec_from_file_location("build_arduino_package", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def load_fonts_module():
    spec = importlib.util.spec_from_file_location("gen_spleen_fonts", FONTS_SCRIPT)
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    spec.loader.exec_module(module)
    return module


def load_outils():
    spec = importlib.util.spec_from_file_location("outils", OUTILS_SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def write(path: Path, content: str = "") -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(content, encoding="utf-8")


class BuildPackageTest(unittest.TestCase):
    def setUp(self) -> None:
        self.mod = load_module()
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.root = Path(self._tmp.name) / "repo"
        self.out = Path(self._tmp.name) / "out"
        self.lib = self.root / "lib"
        write(self.root / "LICENSE", "GPL fixture\n")
        write(self.root / "LICENSE-EXCEPTION.md", "Exception fixture\n")
        write(self.root / "scripts" / "arduino-package" / "README.md", "Version v{version}\n")
        write(self.lib / "aaa" / "src" / "AAA.h")
        write(self.lib / "aaa" / "src" / "AAA.cpp")
        write(self.lib / "aaa" / "src" / "AAA_const.h")
        write(self.lib / "bbb" / "src" / "BBB.h")

    def build(self, version: str = "1.2.3", **kwargs) -> None:
        # The versioned umbrella header is regenerated first, as `make
        # umbrella` does; the freshness tests call build_package directly.
        self.mod.write_umbrella(self.root, **kwargs)
        self.mod.build_package(self.root, self.out, version, **kwargs)

    def test_flattens_driver_sources(self) -> None:
        self.build()
        for name in ("AAA.h", "AAA.cpp", "AAA_const.h", "BBB.h"):
            self.assertTrue((self.out / "src" / name).is_file(), name)
        self.assertEqual(
            sorted(p.name for p in (self.out / "src").iterdir()),
            ["AAA.cpp", "AAA.h", "AAA_const.h", "BBB.h", "STeaMi.h"],
        )

    def test_placeholder_driver_skipped(self) -> None:
        write(self.lib / "ccc" / "src" / ".gitkeep")
        self.build()
        self.assertEqual(list((self.out / "src").glob("CCC*")), [])
        self.assertFalse((self.out / "examples" / "CCC").exists())
        self.assertNotIn("ccc", (self.out / "src" / "STeaMi.h").read_text().lower())

    def test_excluded_driver_skipped(self) -> None:
        self.build(exclude=frozenset({"bbb"}))
        self.assertTrue((self.out / "src" / "AAA.h").is_file())
        self.assertFalse((self.out / "src" / "BBB.h").exists())

    def test_umbrella_header(self) -> None:
        self.build()
        lines = (self.out / "src" / "STeaMi.h").read_text().splitlines()
        includes = [line for line in lines if line.startswith("#include")]
        self.assertEqual(includes, ['#include "AAA.h"', '#include "BBB.h"'])
        self.assertIn("#pragma once", lines)

    def test_library_properties(self) -> None:
        self.build()
        props = {}
        for line in (self.out / "library.properties").read_text().splitlines():
            key, _, value = line.partition("=")
            props[key] = value
        self.assertEqual(props["name"], "STeaMi")
        self.assertEqual(props["version"], "1.2.3")
        self.assertEqual(props["architectures"], "stm32")
        ble = load_outils().charger()["STM32duinoBLE"]
        self.assertEqual(props["depends"], f"STM32duinoBLE (>={ble})")
        self.assertEqual(props["includes"], "STeaMi.h")
        self.assertEqual(props["category"], "Sensors")
        self.assertEqual(props["url"], "https://github.com/steamicc/arduino-steami-lib")

    def test_examples_grouped_by_component(self) -> None:
        write(self.lib / "wsen-pads" / "src" / "SteamiWsenPads.h")
        write(self.lib / "wsen-pads" / "examples" / "altitude" / "altitude.ino", "// a\n")
        write(self.lib / "ble" / "examples" / "BleBeacon" / "BleBeacon.ino", "// b\n")
        self.build()
        self.assertTrue((self.out / "examples/WSEN-PADS/altitude/altitude.ino").is_file())
        self.assertTrue((self.out / "examples/BLE/BleBeacon/BleBeacon.ino").is_file())

    def test_example_extra_files_copied(self) -> None:
        write(self.lib / "ble" / "examples" / "BleIndoorMap" / "BleIndoorMap.ino")
        write(self.lib / "ble" / "examples" / "BleIndoorMap" / "BleIndoorMap.md", "doc\n")
        self.build()
        self.assertTrue((self.out / "examples/BLE/BleIndoorMap/BleIndoorMap.md").is_file())

    def test_stray_file_in_examples_ignored(self) -> None:
        write(self.lib / "aaa" / "examples" / ".gitkeep")
        self.build()
        self.assertFalse((self.out / "examples" / "AAA" / ".gitkeep").exists())

    def test_example_name_mismatch_rejected(self) -> None:
        write(self.lib / "aaa" / "examples" / "Foo" / "foo.ino")
        with self.assertRaises(self.mod.PackageError) as ctx:
            self.build()
        self.assertIn("Foo", str(ctx.exception))

    def test_source_collision_rejected(self) -> None:
        write(self.lib / "aaa" / "src" / "X.h")
        write(self.lib / "bbb" / "src" / "X.h")
        with self.assertRaises(self.mod.PackageError) as ctx:
            self.build()
        self.assertIn("X.h", str(ctx.exception))

    def test_case_insensitive_duplicate_is_rejected(self) -> None:
        write(self.lib / "a" / "src" / "Foo.h")
        write(self.lib / "b" / "src" / "foo.h")
        with self.assertRaises(self.mod.PackageError):
            self.build()

    def test_umbrella_includes_function_classes(self) -> None:
        real_root = Path(__file__).resolve().parent.parent.parent
        self.mod.build_package(real_root, self.out, "1.2.3")
        umbrella = (self.out / "src" / "STeaMi.h").read_text()
        for header in (
            "SteamiTemperature.h",
            "SteamiHumidity.h",
            "SteamiPressure.h",
            "SteamiDistance.h",
            "SteamiBattery.h",
            "SteamiHandle.h",
        ):
            self.assertIn(f'#include "{header}"', umbrella)

    def test_umbrella_leaves_the_radio_out(self) -> None:
        # SteamiRadio.h includes STM32duinoBLE: through STeaMi.h, every sketch
        # would link it (about 40 KB of flash). The header is still packaged.
        self.mod.build_package(REAL_ROOT, self.out, "1.2.3")
        umbrella = (self.out / "src" / "STeaMi.h").read_text()
        self.assertNotIn("SteamiRadio.h", umbrella)
        # These are internal to the library.
        for internal in (
            "SteamiPlatform.h",
            "SteamiTarget.h",
            "SteamiI2cDevice.h",
            "SteamiInterrupt.h",
            "SteamiPin.h",
            "SteamiTime.h",
        ):
            self.assertNotIn(internal, umbrella)
        self.assertNotIn("Core.h", umbrella)
        self.assertNotIn("SteamiInternalSpi.h", umbrella)
        self.assertIn("SteamiBoard.h", umbrella)
        self.assertTrue((self.out / "src" / "SteamiRadio.h").is_file())
        self.assertTrue((self.out / "src" / "SteamiRadio.cpp").is_file())

    def test_umbrella_text_leaves_out_the_listed_headers(self) -> None:
        text = self.mod.umbrella_text(["A.h", "SteamiRadio.h", "SteamiRadio.cpp"])
        self.assertIn('#include "A.h"', text)
        self.assertNotIn("SteamiRadio", text)

    def test_real_tree_package_builds(self) -> None:
        # Fail-closed guard for the CI selection: whatever the PR changes, the
        # package of the real tree must build (example folders hold <e>.ino,
        # no duplicate header...), or the release fails after its tag.
        self.mod.build_package(REAL_ROOT, self.out, "1.2.3")
        self.assertTrue((self.out / "library.properties").is_file())
        self.assertTrue((self.out / "src" / "STeaMi.h").is_file())
        self.assertTrue(any((self.out / "examples").iterdir()))

    def test_umbrella_name_is_reserved(self) -> None:
        # Only lib/steami/src may hold the umbrella header, whatever the case.
        self.mod.write_umbrella(self.root)
        write(self.lib / "aaa" / "src" / "Steami.h")
        with self.assertRaises(self.mod.PackageError) as ctx:
            self.mod.build_package(self.root, self.out, "1.2.3")
        self.assertIn("STeaMi.h", str(ctx.exception))
        self.assertIn("aaa", str(ctx.exception))

    def test_versioned_umbrella_is_the_package_header(self) -> None:
        self.build()
        versioned = self.lib / "steami" / "src" / "STeaMi.h"
        self.assertEqual(self.mod.umbrella_path(self.root), versioned)
        packaged = (self.out / "src" / "STeaMi.h").read_text(encoding="utf-8")
        self.assertEqual(packaged, versioned.read_text(encoding="utf-8"))
        # lib/steami is not a driver: it is neither copied nor included.
        self.assertNotIn("STeaMi.h", [x for x in packaged.splitlines() if "#include" in x])
        self.assertFalse((self.out / "examples" / "STEAMI").exists())

    def test_umbrella_text_lists_the_headers(self) -> None:
        text = self.mod.umbrella_text(["B.h", "A.cpp", "A.h", "A_const.h"])
        self.assertEqual(
            text,
            "// SPDX-License-Identifier: GPL-3.0-or-later\n"
            "#pragma once\n"
            "\n"
            "// Umbrella header: includes every STeaMi driver.\n"
            '#include "A.h"\n'
            '#include "B.h"\n',
        )

    def test_stale_umbrella_rejected(self) -> None:
        self.mod.write_umbrella(self.root)
        write(self.lib / "ccc" / "src" / "CCC.h")
        with self.assertRaises(self.mod.PackageError) as ctx:
            self.mod.build_package(self.root, self.out, "1.2.3")
        self.assertIn("lib/steami/src/STeaMi.h differs", str(ctx.exception))
        self.assertIn("make umbrella", str(ctx.exception))
        self.assertFalse(self.out.exists())

    def test_missing_umbrella_rejected(self) -> None:
        with self.assertRaises(self.mod.PackageError) as ctx:
            self.mod.build_package(self.root, self.out, "1.2.3")
        self.assertIn("lib/steami/src/STeaMi.h is missing", str(ctx.exception))

    def test_stray_file_next_to_umbrella_rejected(self) -> None:
        # A source put in lib/steami would be silently left out of the package.
        self.mod.write_umbrella(self.root)
        write(self.lib / "steami" / "src" / "Extra.h")
        with self.assertRaises(self.mod.PackageError) as ctx:
            self.mod.build_package(self.root, self.out, "1.2.3")
        self.assertIn("src/Extra.h", str(ctx.exception))

    def test_write_mode_regenerates_the_umbrella(self) -> None:
        write(self.lib / "steami" / "src" / "STeaMi.h", "stale\n")
        with contextlib.redirect_stdout(io.StringIO()) as out:
            code = self.mod.main(["--write-umbrella", "--root", str(self.root)])
        self.assertEqual(code, 0)
        self.assertIn("STeaMi.h", out.getvalue())
        self.assertEqual(
            (self.lib / "steami" / "src" / "STeaMi.h").read_text(encoding="utf-8"),
            self.mod.generate_umbrella(self.root),
        )
        self.mod.build_package(self.root, self.out, "1.2.3")

    def test_write_mode_takes_no_package_option(self) -> None:
        for argv in (
            ["--write-umbrella", "--version", "1.2.3"],
            ["--write-umbrella", "--out", str(self.out)],
            ["--version", "1.2.3"],
            [],
        ):
            with (
                self.subTest(argv=argv),
                self.assertRaises(SystemExit) as ctx,
                contextlib.redirect_stderr(io.StringIO()),
            ):
                self.mod.main([*argv, "--root", str(self.root)])
            self.assertEqual(ctx.exception.code, 2)

    def test_real_tree_umbrella_is_up_to_date(self) -> None:
        # The versioned header PlatformIO compiles in this repository is the
        # one the package ships: after a driver header change, run `make umbrella`.
        self.assertEqual(
            self.mod.umbrella_path(REAL_ROOT).read_text(encoding="utf-8"),
            self.mod.generate_umbrella(REAL_ROOT),
            "lib/steami/src/STeaMi.h is out of date: run `make umbrella`",
        )

    def test_umbrella_includes_display_headers(self) -> None:
        real_root = Path(__file__).resolve().parent.parent.parent
        self.mod.build_package(real_root, self.out, "1.2.3")
        umbrella = (self.out / "src" / "STeaMi.h").read_text()
        for header in (
            "SteamiDisplay.h",
            "SteamiDisplayBackend.h",
            "SteamiRgb.h",
            "SteamiFont.h",
            "SteamiTrig.h",
            "SteamiSsd1327Backend.h",
            "SteamiGc9a01Backend.h",
            "SteamiSSD1327.h",
            "SteamiGC9A01.h",
            "SteamiScreen.h",
            "SteamiHistory.h",
            "SteamiValue.h",
            "SteamiScreenConst.h",
        ):
            self.assertIn(f'#include "{header}"', umbrella)

    def test_keywords_concatenated(self) -> None:
        write(self.lib / "aaa" / "keywords.txt", "AAA\tKEYWORD1\n")
        write(self.lib / "bbb" / "keywords.txt", "BBB\tKEYWORD1\n")
        self.build()
        text = (self.out / "keywords.txt").read_text()
        self.assertIn("AAA\tKEYWORD1", text)
        self.assertIn("BBB\tKEYWORD1", text)

    def test_license_and_readme(self) -> None:
        self.build()
        self.assertEqual((self.out / "LICENSE").read_text(), "GPL fixture\n")
        self.assertEqual(
            (self.out / "LICENSE-EXCEPTION.md").read_text(), "Exception fixture\n"
        )
        self.assertIn("1.2.3", (self.out / "README.md").read_text())

    def test_package_readme_carries_the_font_notices(self) -> None:
        template = REAL_ROOT / "scripts" / "arduino-package" / "README.md"
        readme = template.read_text(encoding="utf-8").format(version="1.2.3")
        source = REAL_ROOT / "lib" / "steami_board" / "src" / "SteamiFont.cpp"
        lines = source.read_text(encoding="utf-8").splitlines()[6:29]
        mit = "\n".join(line[3:] if line.startswith("// ") else "" for line in lines) + "\n"
        self.assertTrue(mit.startswith("This file is part of the MicroPython project"), mit)
        self.assertTrue(mit.endswith("THE SOFTWARE.\n"), mit)
        self.assertIn(mit, readme)
        self.assertIn(load_fonts_module().NOTICE, readme)
        self.assertIn("v1.2.3", readme)

    def test_package_readme_uses_the_board_bus(self) -> None:
        # The board has one internal I2C bus, Steami.wire(): a sketch that
        # builds its own TwoWire on I2C_INT_SDA/SCL breaks the library's.
        template = REAL_ROOT / "scripts" / "arduino-package" / "README.md"
        readme = template.read_text(encoding="utf-8").format(version="1.2.3")
        self.assertIn("SteamiBME280 sensor(Steami.wire());", readme)
        self.assertIn("void setup() {\n", readme)
        self.assertNotRegex(readme, r"TwoWire\s+\w+\s*\(\s*I2C_INT_SDA")

    def test_out_dir_rebuilt(self) -> None:
        write(self.out / "stale.txt", "old")
        self.build()
        self.assertFalse((self.out / "stale.txt").exists())

    def test_version_must_be_semver(self) -> None:
        for bad in ("v1.2.3", "", "1.2"):
            with self.subTest(version=bad), self.assertRaises(self.mod.PackageError):
                self.build(bad)


if __name__ == "__main__":
    unittest.main()
