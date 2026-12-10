# SPDX-License-Identifier: GPL-3.0-or-later
"""Unit tests for scripts/radio_msg_vectors.py (C++ header of the radio message vectors)."""

from __future__ import annotations

import importlib.util
import json
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
SCRIPT = ROOT / "scripts" / "radio_msg_vectors.py"


def load():
    spec = importlib.util.spec_from_file_location("radio_msg_vectors", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


gen = load()

SAMPLE = {
    "cases": [
        {
            "name": "one frame",
            "group": 5,
            "sender": 19630,
            "msgid": 7,
            "kind": 0,
            "body_hex": "6869",
            "frames_hex": ["0305ae4c0701006869"],
        }
    ],
    "bodies": [
        {"kind": 0, "name": None, "value": "hé", "body_hex": "68c3a9"},
        {"kind": 1, "name": "n", "value": -7, "body_hex": "6e002d37"},
        {"kind": 2, "name": "x", "value": 1e-05, "body_hex": "7800312e65"},
        {"kind": 3, "name": 'q"\\?', "value": "", "body_hex": "00"},
    ],
}


class RadioMsgVectorsTest(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        self.source = self.tmp / "radio_msg.json"
        self.target = self.tmp / "out" / "radio_msg_vectors.h"
        self.source.write_text(json.dumps(SAMPLE), encoding="utf-8")

    def test_render_frames_and_bodies(self) -> None:
        text = gen.render(SAMPLE)
        self.assertIn(
            '{"one frame", 5, 19630, 7, 0, "6869", 1, {"0305ae4c0701006869"}},',
            text,
        )
        self.assertIn('{0, nullptr, 0LL, 0.0, "h\\303\\251", "68c3a9"},', text)
        self.assertIn('{1, "n", -7LL, 0.0, nullptr, "6e002d37"},', text)
        self.assertIn('{2, "x", 0LL, 1e-05, nullptr, "7800312e65"},', text)

    def test_text_escapes_cannot_swallow_the_next_character(self) -> None:
        self.assertEqual(gen.c_string("éa"), '"\\303\\251a"')
        self.assertEqual(gen.c_string('q"\\?'), '"q\\"\\\\\\077"')

    def test_too_many_frames_is_an_error(self) -> None:
        bad = json.loads(json.dumps(SAMPLE))
        bad["cases"][0]["frames_hex"] = ["00"] * 7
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


if __name__ == "__main__":
    unittest.main()
