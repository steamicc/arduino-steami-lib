# SPDX-License-Identifier: GPL-3.0-or-later
"""Unit tests for scripts/jacdac_services.py (generated parts of the Jacdac drivers).

What the generated methods give is checked by tests/native/test_jacdac_catalogue.
"""

from __future__ import annotations

import copy
import importlib.util
import shutil
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
SCRIPT = ROOT / "scripts" / "jacdac_services.py"


def load():
    spec = importlib.util.spec_from_file_location("jacdac_services", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


gen = load()


def catalogue(pack_format: str, unit: str | None = None, services: int = 1) -> dict:
    field = {"name": "_"} | ({"unit": unit} if unit else {})
    packet = {
        "kind": "ro",
        "name": "sound_level",
        "identifier": 0x101,
        "packFormat": pack_format,
        "fields": [field],
    }
    return {
        "services": [
            {
                "name": "Sound level",
                "shortId": "soundlevel",
                "classIdentifier": 0x12345678,
                "packets": [packet],
            }
        ],
        "devices": [
            {
                "name": "Noise Sensor",
                "company": "Maker",
                "productIdentifiers": [42],
                "services": [0x12345678] * services,
            }
        ],
    }


READING = {
    "service": "soundlevel",
    "register": "sound_level",
    "class": "JacdacSoundLevelService",
    "file": "JacdacNoiseSensor",
    "doc": "Sound level",
}
EMPTY = {"readings": [], "products": {"7": None}}


class JacdacServicesTest(unittest.TestCase):
    def test_drivers_are_up_to_date(self) -> None:
        self.assertEqual(gen.main(["--check"]), 0)

    def test_an_edited_block_is_stale(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        sources = Path(tmp.name) / "src"
        shutil.copytree(gen.SOURCES, sources)
        slider = sources / "JacdacSlider.h"
        good = slider.read_text(encoding="utf-8")
        slider.write_text(good.replace("0x1F274746", "0x1F274747"), encoding="utf-8")
        self.assertEqual(gen.stale(*gen.load(), sources), {slider: good})

    def test_a_block_the_table_does_not_name(self) -> None:
        excerpt, table = copy.deepcopy(gen.load())
        table["readings"] = [r for r in table["readings"] if r["service"] != "potentiometer"]
        with self.assertRaisesRegex(ValueError, "JacdacSlider"):
            gen.stale(excerpt, table)

    def test_markers_are_needed(self) -> None:
        for text in ("", gen.BEGIN, f"{gen.END}\n{gen.BEGIN}"):
            with self.subTest(text=text), self.assertRaisesRegex(ValueError, "markers"):
                gen.replaced(text, "")

    def test_formats(self) -> None:
        value = "return static_cast<float>(value)"
        cases = [
            ("u0.16", "/", {"scale": 100}, "uint16_t value;", f"{value} * 100.0f / 65535.0f;"),
            ("i1.15", "/", {}, " int16_t value;", f"{value} / 32767.0f;"),
            ("i22.10", None, {}, " int32_t value;", f"{value} / 1024.0f;"),
            ("u16.16", "m", {"scale": 100}, "uint32_t value;", f"{value} * 100.0f / 65536.0f;"),
            ("i32", "#", {}, "value;  // sound_level, i32\n", f"{value};"),
            ("u8", None, {}, "uint8_t value;", f"{value};"),
            ("i16", None, {"absolute": True}, " int16_t", "return fabsf(static_cast<float>(value"),
        ]
        for pack_format, unit, choices, declared, returned in cases:
            with self.subTest(pack_format=pack_format):
                text = gen.definition(catalogue(pack_format, unit), {**READING, **choices})
                self.assertIn(declared, text)
                self.assertIn(returned, text)

    def test_other_formats_are_refused(self) -> None:
        for pack_format in ("b", "u16 u16", "u64", "r: u8"):
            with self.subTest(pack_format=pack_format), self.assertRaises(ValueError):
                gen.definition(catalogue(pack_format), READING)

    def test_a_long_line_is_refused(self) -> None:
        with self.assertRaisesRegex(ValueError, "100 columns"):
            gen.declaration(catalogue("u8"), {**READING, "doc": "x" * 90})

    def test_table_is_written_back_the_same(self) -> None:
        self.assertEqual(gen.dump_table(gen.load()[1]), gen.TABLE.read_text(encoding="utf-8"))

    def test_new_sensor(self) -> None:
        excerpt = catalogue("u0.16", "/")
        device, reading = gen.new_reading("NoiseSensor", 42, excerpt, EMPTY)
        expected = {**READING, "sensor": True, "scale": 100, "doc": "Sound level in percent"}
        self.assertEqual(reading, expected)
        files = gen.skeleton(device, reading)
        blocks = gen.blocks(excerpt, {"readings": [reading], "products": {}})
        header = gen.replaced(files["JacdacNoiseSensor.h"], blocks["JacdacNoiseSensor.h"])
        self.assertIn("JacdacSoundLevelService() : JacdacSensorService(0x12345678) {}", header)
        self.assertIn('"Noise sensor", "JacdacNoiseSensor"', header)
        source = gen.replaced(files["JacdacNoiseSensor.cpp"], blocks["JacdacNoiseSensor.cpp"])
        self.assertIn("float JacdacSoundLevelService::soundLevel() {", source)
        self.assertIn("return bind() ? _service.soundLevel() : NAN;", source)

    def test_new_sensor_that_is_not_simple(self) -> None:
        simple = catalogue("u0.16", "/")
        known = {"readings": [READING], "products": {}}
        cases = [
            (42, catalogue("u8", services=2), EMPTY, "several services"),
            (42, catalogue("u16 u16"), EMPTY, "single-value"),
            (7, simple, EMPTY, "already named"),
            (43, simple, EMPTY, "not in the excerpt"),
            (42, simple, known, "include it"),
        ]
        for product, excerpt, table, message in cases:
            with self.subTest(message=message), self.assertRaisesRegex(ValueError, message):
                gen.new_reading("NoiseSensor", product, excerpt, table)


if __name__ == "__main__":
    unittest.main()
