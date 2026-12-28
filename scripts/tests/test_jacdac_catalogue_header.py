# SPDX-License-Identifier: GPL-3.0-or-later
"""Unit tests for scripts/jacdac_catalogue_header.py, and the Jacdac sources against the excerpt.

The native suite tests/native/test_jacdac_catalogue drives the classes of the library from the
catalogue. Here is what it cannot see from outside: that every service class and every product
identifier written in lib/jacdac/src is one of the excerpt, and the other way round.
"""

from __future__ import annotations

import importlib.util
import json
import re
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
SCRIPT = ROOT / "scripts" / "jacdac_catalogue_header.py"
SOURCES = ROOT / "lib" / "jacdac" / "src"
CONTROL = 0
# The word where a web page reads the address of the exchange buffer, common to every firmware.
BRIDGE_ADDRESS_WORD = 0x200327FC


def load():
    spec = importlib.util.spec_from_file_location("jacdac_catalogue_header", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


gen = load()

SAMPLE = {
    "source": {"repository": "https://example.org/catalogue", "commit": "0" * 40},
    "services": [
        {
            "classIdentifier": 0x1FA4C95A,
            "shortId": "power",
            "enums": {"PowerStatus": {"members": {"Disallowed": 0, "Overload": 2}}},
            "packets": [
                {
                    "kind": "ro",
                    "name": "power_status",
                    "identifier": 385,
                    "packFormat": "u8",
                    "fields": [{"name": "_", "type": "PowerStatus"}],
                },
                {"kind": "command", "name": "shutdown", "identifier": 128, "fields": []},
            ],
        }
    ],
    "devices": [
        {"name": "Light Sensor", "productIdentifiers": [1, 2], "services": [0x17DC9A1C]},
        {"name": "Line Sensor", "productIdentifiers": [3], "services": [7, 7, 7]},
    ],
}


class JacdacCatalogueHeaderTest(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        self.source = self.tmp / "jacdac_catalogue.json"
        self.target = self.tmp / "out" / "jacdac_catalogue.h"
        self.source.write_text(json.dumps(SAMPLE), encoding="utf-8")

    def test_render(self) -> None:
        text = gen.render(SAMPLE)
        self.assertIn("constexpr size_t MAX_SERVICES = 3;", text)
        self.assertIn('{0x1FA4C95A, "power"},', text)
        self.assertIn('{0x1FA4C95A, "ro", 0x181, "power_status", "u8", "PowerStatus"},', text)
        self.assertIn('{0x1FA4C95A, "command", 0x80, "shutdown", "", ""},', text)
        self.assertIn('{0x1FA4C95A, "PowerStatus", "Overload", 2},', text)
        self.assertIn('{"Light Sensor", 1, 1, {0x17DC9A1C}},', text)
        self.assertIn('{"Light Sensor", 2, 1, {0x17DC9A1C}},', text)
        self.assertIn("// " + "0" * 40 + ".", text)

    def test_a_text_that_is_not_plain_is_an_error(self) -> None:
        bad = json.loads(json.dumps(SAMPLE))
        bad["devices"][0]["name"] = "Capteur de lumi\u00e8re"
        with self.assertRaises(ValueError):
            gen.render(bad)

    def test_write_then_check(self) -> None:
        args = ["--source", str(self.source), "--target", str(self.target)]
        self.assertEqual(gen.main(args + ["--check"]), 1)  # no header yet
        self.assertEqual(gen.main(args), 0)
        self.assertEqual(gen.main(args + ["--check"]), 0)
        self.target.write_text("stale", encoding="utf-8")
        self.assertEqual(gen.main(args + ["--check"]), 1)

    def test_committed_header_is_up_to_date(self) -> None:
        self.assertEqual(gen.main(["--check"]), 0)


class JacdacSourcesTest(unittest.TestCase):
    """What lib/jacdac/src names, against the excerpt."""

    def setUp(self) -> None:
        self.catalogue = json.loads(gen.SOURCE.read_text(encoding="utf-8"))

    def test_excerpt_names_its_source(self) -> None:
        source = self.catalogue["source"]
        self.assertEqual(source["repository"], "https://github.com/microsoft/jacdac")
        self.assertRegex(source["commit"], r"^[0-9a-f]{40}$")
        self.assertEqual(set(source["sha256"]), {"dist/services.json", "dist/devices.json"})

    def test_service_classes(self) -> None:
        # Besides the word of the exchange buffer, a service class is the only number of eight
        # hexadecimal digits of these sources.
        written = set()
        for path in sorted(SOURCES.iterdir()):
            text = path.read_text(encoding="utf-8")
            written.update(int(v, 16) for v in re.findall(r"\b0x([0-9A-Fa-f]{8})\b", text))
        pinned = {service["classIdentifier"] for service in self.catalogue["services"]}
        self.assertEqual(written, (pinned - {CONTROL}) | {BRIDGE_ADDRESS_WORD})

    def test_product_identifiers(self) -> None:
        text = (SOURCES / "JacdacDevices.cpp").read_text(encoding="utf-8")
        table = text[text.index("NAMES[] = {") : text.index("};", text.index("NAMES[] = {"))]
        written = {int(number) for number, _ in re.findall(r'\{(\d+), "([^"]+)"\}', table)}
        self.assertGreater(len(written), 20)  # the table is still read
        pinned = {
            product
            for device in self.catalogue["devices"]
            for product in device["productIdentifiers"]
        }
        self.assertEqual(written, pinned)


if __name__ == "__main__":
    unittest.main()
