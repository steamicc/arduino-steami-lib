#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Sum up the output of `pio test` on a few lines.

Usage:
    pio test -e steami 2>&1 | python3 scripts/unity-summary.py

Prints the counters, then each failed test with its `path:line`, then the
output of each suite that did not build, upload or finish:

    PASS: 3  FAIL: 1  (1.2s)
      FAIL tests/hardware/test_wsen_hids/test_main.cpp:42 test_who_am_i
           Expected 0xBC Was 0x00

The name of each suite goes to stderr as it starts: a run on the board takes
minutes. Reads the lines PlatformIO rewrites (`path:42: name<TAB>[PASSED]`) and
the ones of Unity (`path:42:name:PASS`).

Exit code: 0 when every test passed or was ignored, 1 when a test failed, a
suite stopped on an error, or no test ran.
"""

from __future__ import annotations

import re
import sys
from collections.abc import Iterable
from dataclasses import dataclass, field

ANSI_RE = re.compile(r"\x1b\[[0-9;]*m")
CASE_RES = (
    re.compile(
        r"^(?P<path>[^:\t]+):(?P<line>\d+): (?P<name>\S+?)(?:: (?P<reason>.*?))?"
        r"\t\[(?P<status>PASSED|FAILED|SKIPPED|IGNORED)\]$"
    ),
    re.compile(
        r"^(?P<path>[^:\t]+):(?P<line>\d+):(?P<name>\S+?):"
        r"(?P<status>PASS|FAIL|IGNORE)(?:ED)?(?::\s*(?P<reason>.*))?$"
    ),
)
SUITE_START_RE = re.compile(r"^Processing (?P<suite>\S+) in (?P<env>\S+) environment$")
SUITE_END_RE = re.compile(r"^-+ \S+ \[(?P<status>[A-Z]+)\] Took [\d.]+ seconds -+$")
REPORT_RE = re.compile(r"^=+ SUMMARY =+$")
TOTAL_RE = re.compile(r"^=+ \d+ test cases: .* in (\d+):(\d+):(\d+(?:\.\d+)?) =+$")
NO_BOARD_RE = re.compile(r"^STeaMi not detected\b")


@dataclass
class Case:
    path: str
    line: str
    name: str
    status: str
    reason: str


@dataclass
class Summary:
    cases: list[Case] = field(default_factory=list)
    # (suite, its output) for each suite that did not build, upload or finish.
    errors: list[tuple[str, list[str]]] = field(default_factory=list)
    seconds: float | None = None
    no_board: str | None = None

    def count(self, status: str) -> int:
        return sum(case.status == status for case in self.cases)

    def failed(self) -> bool:
        if self.no_board is not None:
            return False
        return bool(self.errors) or self.count("FAIL") > 0 or not self.cases


def parse_case(line: str) -> Case | None:
    for regex in CASE_RES:
        found = regex.match(line)
        if found:
            status = {"P": "PASS", "F": "FAIL"}.get(found["status"][0], "IGNORE")
            reason = (found["reason"] or "").strip()
            return Case(found["path"], found["line"], found["name"], status, reason)
    return None


def summarise(lines: Iterable[str], progress=None) -> Summary:
    summary = Summary()
    suite = None  # the suite running, None between two suites
    output: list[str] = []  # its lines, or those outside any suite
    in_report = False  # the final report repeats the failed cases

    for raw in lines:
        line = ANSI_RE.sub("", raw).rstrip()
        if NO_BOARD_RE.match(line):
            summary.no_board = line
            continue
        if REPORT_RE.match(line):
            in_report = True
        if in_report:
            total = TOTAL_RE.match(line)
            if total:
                hours, minutes, seconds = total.groups()
                summary.seconds = int(hours) * 3600 + int(minutes) * 60 + float(seconds)
            continue
        start = SUITE_START_RE.match(line)
        if start:
            suite, output = start["suite"], []
            if progress is not None:
                print(f"{suite}...", file=progress, flush=True)
            continue
        end = SUITE_END_RE.match(line)
        if end:
            if end["status"] == "ERRORED":
                summary.errors.append((suite or "pio test", output))
            suite, output = None, []
            continue
        case = parse_case(line)
        if case:
            summary.cases.append(case)
        elif line and not line.startswith("-----"):
            output.append(line)

    # A suite without its closing line (pio killed), or no suite at all (pio
    # refused to start): the output says why.
    if suite is not None or not (summary.cases or summary.errors):
        summary.errors.append((suite or "pio test", output))
    return summary


def render(summary: Summary) -> str:
    if summary.no_board is not None:
        return summary.no_board
    counters = [f"PASS: {summary.count('PASS')}", f"FAIL: {summary.count('FAIL')}"]
    if summary.count("IGNORE"):
        counters.append(f"IGNORED: {summary.count('IGNORE')}")
    if summary.errors:
        counters.append(f"ERROR: {len(summary.errors)}")
    if summary.seconds is not None:
        counters.append(f"({summary.seconds:.1f}s)")
    lines = ["  ".join(counters)]
    for case in summary.cases:
        if case.status == "FAIL":
            lines.append(f"  FAIL {case.path}:{case.line} {case.name}")
            if case.reason:
                lines.append(f"       {case.reason}")
    for suite, output in summary.errors:
        lines.append(f"  ERROR {suite}")
        lines += [f"       {line}" for line in output or ["no output"]]
    return "\n".join(lines)


def main() -> int:
    # The board may send bytes that are not UTF-8 while it resets.
    sys.stdin.reconfigure(errors="replace")
    try:
        summary = summarise(sys.stdin, progress=sys.stderr)
    except KeyboardInterrupt:
        return 130
    print(render(summary))
    return 1 if summary.failed() else 0


if __name__ == "__main__":
    sys.exit(main())
