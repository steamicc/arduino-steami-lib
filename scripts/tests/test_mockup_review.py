# SPDX-License-Identifier: GPL-3.0-or-later
"""Unit tests for scripts/mockup-review.py."""

from __future__ import annotations

import importlib.util
import io
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
SCRIPT = ROOT / "scripts" / "mockup-review.py"

try:
    import numpy as np
    from PIL import Image

    HAVE_NUMPY_PIL = True
except ImportError:
    HAVE_NUMPY_PIL = False


def load_script():
    spec = importlib.util.spec_from_file_location("mockup_review", SCRIPT)
    assert spec is not None and spec.loader is not None
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    spec.loader.exec_module(module)
    return module


sys.path.insert(0, str(ROOT / "scripts"))
mr = load_script()


def make_inputs(root: Path, skip: tuple[str, ...] = ()) -> tuple[Path, Path]:
    """Synthetic refs and PPMs, unrelated to each other."""
    refs = root / "refs"
    ppms = root / "ppm"
    refs.mkdir()
    ppms.mkdir()
    rng = np.random.default_rng(1)
    for name in mr.MOCKUPS:
        pixels = rng.integers(0, 256, (384, 384, 3), dtype=np.uint8)
        Image.fromarray(pixels).save(refs / f"{name}.png")
        for size, mode in mr.PANELS:
            file = ppms / mr.ppm_name(name, size, mode)
            if file.name in skip:
                continue
            pixels = rng.integers(0, 256, (size, size, 3), dtype=np.uint8)
            Image.fromarray(pixels).save(file, format="PPM")
    return refs, ppms


class MockupReviewTest(unittest.TestCase):
    def run_main(self, root: Path, refs: Path, ppms: Path, *more: str) -> int:
        args = ["--ppm-dir", str(ppms), "--out", str(root / "out"), "--refs", str(refs)]
        args += ["--scores", str(root / "scores.json"), *more]
        with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
            return mr.main(args)

    def test_ref_url_is_pinned(self) -> None:
        self.assertRegex(mr.MOCKUPS_COMMIT, "^[0-9a-f]{40}$")
        self.assertEqual(
            mr.ref_url("01_temperature"),
            "https://raw.githubusercontent.com/steamicc/micropython-steami-lib/"
            f"{mr.MOCKUPS_COMMIT}/tests/mockups/ref/01_temperature.png",
        )

    def test_ppm_name(self) -> None:
        self.assertEqual(
            mr.ppm_name("02_battery", 240, "color"), "steami-mockup-02_battery-240-color.ppm"
        )

    def test_every_mockup_has_accepted_scores(self) -> None:
        accepted = mr.read_scores(mr.SCORES)
        self.assertEqual(set(accepted), set(mr.MOCKUPS))
        for sizes in accepted.values():
            self.assertEqual(set(sizes), {str(size) for size, _ in mr.PANELS})

    def test_verdict(self) -> None:
        accepted = {"similarity": 80.0}
        self.assertEqual(mr.verdict({"similarity": 80.4}, accepted), "same")
        self.assertEqual(mr.verdict({"similarity": 81.0}, accepted), "closer")
        self.assertEqual(mr.verdict({"similarity": 79.0}, accepted), "further")
        self.assertEqual(mr.verdict({"similarity": 80.0}, None), "new")

    @unittest.skipUnless(HAVE_NUMPY_PIL, "Pillow and NumPy")
    def test_compare(self) -> None:
        from mockup_compare import compare

        black = np.zeros((128, 128, 3), dtype=np.uint8)
        bar, lower = black.copy(), black.copy()
        bar[40:50, 30:98] = 255
        lower[48:58, 30:98] = 255
        self.assertEqual(compare(bar, bar), (100.0, 0.0, 0.0))
        self.assertEqual(compare(bar, black), (0.0, 100.0, 0.0))
        self.assertEqual(compare(black, bar), (0.0, 0.0, 100.0))
        self.assertLess(compare(bar, lower).similarity, 60)

    @unittest.skipUnless(HAVE_NUMPY_PIL, "Pillow and NumPy")
    def test_a_score_that_moved_fails_until_it_is_recorded(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            refs, ppms = make_inputs(root)
            self.assertEqual(self.run_main(root, refs, ppms), 1)
            self.assertEqual(self.run_main(root, refs, ppms, "--record"), 0)
            self.assertEqual(self.run_main(root, refs, ppms), 0)
            self.assertTrue((root / "out" / "index.html").is_file())
            self.assertEqual(len(list((root / "out").glob("*.png"))), 2 * len(mr.MOCKUPS))
            black = Image.new("RGB", (240, 240))
            black.save(ppms / mr.ppm_name("02_battery", 240, "color"), format="PPM")
            self.assertEqual(self.run_main(root, refs, ppms), 1)
            self.assertIn("further", (root / "out" / "scores.md").read_text())

    @unittest.skipUnless(HAVE_NUMPY_PIL, "Pillow and NumPy")
    def test_missing_ppm_fails(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            refs, ppms = make_inputs(root, skip=(mr.ppm_name("02_battery", 128, "gray"),))
            self.assertEqual(self.run_main(root, refs, ppms, "--record"), 1)
            self.assertFalse((root / "scores.json").exists())


if __name__ == "__main__":
    unittest.main()
