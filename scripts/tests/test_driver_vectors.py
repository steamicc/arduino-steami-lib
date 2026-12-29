# SPDX-License-Identifier: GPL-3.0-or-later
"""Unit tests for scripts/driver_vectors.py (C++ headers of the shared driver cases)."""

from __future__ import annotations

import importlib.util
import json
import shutil
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
SCRIPT = ROOT / "scripts" / "driver_vectors.py"

spec = importlib.util.spec_from_file_location("driver_vectors", SCRIPT)
gen = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gen)


class DriverVectorsTest(unittest.TestCase):
    def test_registers(self) -> None:
        self.assertEqual(gen.blocks({"0x20": "04 0A"}), "{{0x20, {0x04, 0x0A}}}")

    def test_steps(self) -> None:
        self.assertEqual(
            gen.step({"call": "f", "args": {"a": True}, "expect": -1.5}),
            '{"f", {{"a", 1.0}}, Expect::VALUES, {{"", -1.5}}, {}}',
        )
        self.assertEqual(
            gen.step({"call": "f", "expect": False}),
            '{"f", {}, Expect::VALUES, {{"", 0.0}}, {}}',
        )
        self.assertEqual(
            gen.step({"call": "f", "expect": "error"}), '{"f", {}, Expect::ERROR, {}, {}}'
        )
        self.assertEqual(
            gen.step({"registers": {"0x10": "00"}}),
            "{nullptr, {}, Expect::SUCCESS, {}, {{0x10, {0x00}}}}",
        )

    def test_texts(self) -> None:
        self.assertEqual(
            gen.step({"call": "f", "args": {"mode": "idle"}, "expect": "NE"}),
            '{"f", {{"mode", NAN, "idle"}}, Expect::TEXT, {}, {}, "NE"}',
        )

    def test_a_text_among_the_values(self) -> None:
        self.assertEqual(
            gen.step({"call": "f", "expect": {"type": "STABLE", "value": 0}}),
            '{"f", {}, Expect::VALUES, {{"value", 0.0}}, {}, "STABLE"}',
        )
        with self.assertRaises(ValueError):
            gen.step({"call": "f", "expect": {"a": "x", "b": "y"}})

    def test_the_end_of_a_single_measure(self) -> None:
        item = {"register": "0x60", "mask": "03", "value": "01"}
        self.assertEqual(gen.one_shot({"one_shot": item}), "{0x60, 0x03, 0x01, 0x00}")
        item["then"] = "03"
        self.assertEqual(gen.one_shot({"one_shot": item}), "{0x60, 0x03, 0x01, 0x03}")

    def test_a_name_has_no_space(self) -> None:
        self.assertEqual(gen.test_name("limited to 100 %, at 12.5 Hz"), "limited_to_100_at_12_5_Hz")

    def test_an_unknown_key_is_an_error(self) -> None:
        with self.assertRaises(ValueError):
            gen.step({"call": "f", "expects": 1})

    def test_write_then_check(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            tmp = Path(folder)
            for name in gen.DRIVERS:
                shutil.copy(gen.SOURCES / f"{name}.json", tmp)
            args = ["--sources", folder, "--targets", folder]
            self.assertEqual(gen.main([*args, "--check"]), 1)
            self.assertEqual(gen.main(args), 0)
            self.assertEqual(gen.main([*args, "--check"]), 0)
            source = tmp / "wsen_hids.json"
            data = json.loads(source.read_text(encoding="utf-8"))
            data["cases"].pop()
            source.write_text(json.dumps(data), encoding="utf-8")
            self.assertEqual(gen.main([*args, "--check"]), 1)

    def test_committed_headers_are_up_to_date(self) -> None:
        self.assertEqual(gen.main(["--check"]), 0)


if __name__ == "__main__":
    unittest.main()
