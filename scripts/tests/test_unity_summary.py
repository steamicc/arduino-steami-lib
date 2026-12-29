# SPDX-License-Identifier: GPL-3.0-or-later
"""Unit tests for scripts/unity-summary.py."""

from __future__ import annotations

import importlib.util
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
SCRIPT = ROOT / "scripts" / "unity-summary.py"
HIDS = "tests/hardware/test_wsen_hids/test_main.cpp"


def bar(text: str) -> str:
    """A labelled bar of PlatformIO (written out, the commit hook takes it for a conflict)."""
    return f" {text} ".center(80, "=")


# Output of PlatformIO 6.1.19, with the paths of this repository.
HEAD = """\
Verbosity level can be increased via `-v, -vv, or -vvv` option
Collected 1 tests

Processing hardware/test_wsen_hids in steami environment
--------------------------------------------------------------------------------
Building & Uploading...
Testing...
"""
PASSING = (
    HEAD
    + f"""\
{HIDS}:3: test_begin\t[PASSED]
{HIDS}:2: test_humidity: no WSEN-HIDS on V1c\t[SKIPPED]
-------- steami:hardware/test_wsen_hids [PASSED] Took 61.72 seconds --------

{bar("SUMMARY")}
Environment    Test                     Status    Duration
-------------  -----------------------  --------  ------------
steami         hardware/test_wsen_hids  PASSED    00:01:01.717

{bar("2 test cases: 1 skipped, 1 succeeded in 00:01:01.717")}
"""
)
FAILING = (
    HEAD
    + f"""\
{HIDS}:42: test_who_am_i: Expected 0xBC Was 0x00\t[FAILED]
{HIDS}:50: test_plain\t[FAILED]
{HIDS}:3: test_begin\t[PASSED]
-------- steami:hardware/test_wsen_hids [FAILED] Took 1.20 seconds --------

{bar("SUMMARY")}
Environment    Test                     Status    Duration
-------------  -----------------------  --------  ------------
steami         hardware/test_wsen_hids  FAILED    00:00:01.200

____________________ steami:hardware/test_wsen_hids ____________________
{HIDS}:42:test_who_am_i:FAIL: Expected 0xBC Was 0x00

{HIDS}:50:test_plain:FAIL

{bar("3 test cases: 2 failed, 1 succeeded in 00:00:01.200")}
"""
)
BUILD_ERROR = (
    HEAD.replace("Testing...\n", "")
    + f"""\
{HIDS}:1:20: error: 'x' was not declared in this scope
*** [.pio/build/steami/test/test_main.o] Error 1
Building stage has failed, see errors above.
-------- steami:hardware/test_wsen_hids [ERRORED] Took 2.78 seconds --------

{bar("SUMMARY")}
{bar("1 test cases: 0 succeeded in 00:00:02.778")}
"""
)
RAW_UNITY = f"""\
{HIDS}:3:test_begin:PASS
{HIDS}:4:test_begin:INFO: hello
{HIDS}:42:test_who_am_i:FAIL: Expected 0xBC Was 0x00
{HIDS}:2:test_humidity:IGNORE: no WSEN-HIDS on V1c
"""


def load_module():
    spec = importlib.util.spec_from_file_location("unity_summary", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    spec.loader.exec_module(module)
    return module


class UnitySummaryTest(unittest.TestCase):
    def setUp(self) -> None:
        self.module = load_module()

    def run_on(self, stream: str) -> tuple[str, bool]:
        summary = self.module.summarise(stream.splitlines(keepends=True))
        return self.module.render(summary), summary.failed()

    def test_passing_stream_gives_the_counters_only(self) -> None:
        self.assertEqual(self.run_on(PASSING), ("PASS: 1  FAIL: 0  IGNORED: 1  (61.7s)", False))

    def test_failed_cases_are_listed_once(self) -> None:
        text, failed = self.run_on(FAILING)
        self.assertTrue(failed)
        self.assertEqual(
            text,
            "PASS: 1  FAIL: 2  (1.2s)\n"
            f"  FAIL {HIDS}:42 test_who_am_i\n"
            "       Expected 0xBC Was 0x00\n"
            f"  FAIL {HIDS}:50 test_plain",
        )

    def test_build_error_shows_the_compiler_output(self) -> None:
        text, failed = self.run_on(BUILD_ERROR)
        self.assertTrue(failed)
        self.assertIn("PASS: 0  FAIL: 0  ERROR: 1", text)
        self.assertIn("ERROR hardware/test_wsen_hids", text)
        self.assertIn("'x' was not declared in this scope", text)

    def test_error_in_one_suite_keeps_the_results_of_the_other(self) -> None:
        errored = BUILD_ERROR.split("\n====")[0]
        text, failed = self.run_on(errored + "\n" + PASSING)
        self.assertTrue(failed)
        self.assertIn("PASS: 1  FAIL: 0  IGNORED: 1  ERROR: 1", text)

    def test_suite_cut_short_is_an_error(self) -> None:
        text, failed = self.run_on(PASSING.split("--------", 2)[0] + f"{HIDS}:3: a\t[PASSED]\n")
        self.assertTrue(failed)
        self.assertIn("ERROR hardware/test_wsen_hids", text)

    def test_empty_stream_fails(self) -> None:
        text, failed = self.run_on("")
        self.assertTrue(failed)
        self.assertIn("no output", text)

    def test_pio_refusing_to_start_shows_its_message(self) -> None:
        text, failed = self.run_on("Error: Unknown environment names 'steam'\n")
        self.assertTrue(failed)
        self.assertIn("Unknown environment names 'steam'", text)

    def test_raw_unity_stream(self) -> None:
        text, failed = self.run_on(RAW_UNITY)
        self.assertTrue(failed)
        self.assertIn("PASS: 1  FAIL: 1  IGNORED: 1", text)

    def test_colours_and_cr_are_ignored(self) -> None:
        text, _ = self.run_on(f"{HIDS}:3: test_begin\t[\x1b[32mPASSED\x1b[0m]\r\n")
        self.assertEqual(text, "PASS: 1  FAIL: 0")

    def test_no_board_message_is_forwarded(self) -> None:
        message = "STeaMi not detected — skipping hardware tests."
        self.assertEqual(self.run_on(message + "\n"), (message, False))

    def test_exit_codes_and_progress(self) -> None:
        for stream, code in ((PASSING, 0), (FAILING, 1), (BUILD_ERROR, 1), ("", 1)):
            done = subprocess.run(
                [sys.executable, str(SCRIPT)],
                input=stream.encode(),
                capture_output=True,
                check=False,
            )
            self.assertEqual(done.returncode, code)
            self.assertEqual(b"hardware/test_wsen_hids..." in done.stderr, bool(stream))


if __name__ == "__main__":
    unittest.main()
