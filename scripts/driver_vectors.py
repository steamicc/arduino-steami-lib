#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Write the C++ headers of the test cases shared with micropython-steami-lib.

tests/vectors/<driver>.json is a copy of the file of the same name in
micropython-steami-lib, whose tests/vectors/README.md describes the format. The
native and CODAL suites include a header made from it:

    python3 scripts/driver_vectors.py            # rewrite the headers
    python3 scripts/driver_vectors.py --check    # exit 1 if one is stale
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCES = ROOT / "tests" / "vectors"
TARGETS = ROOT / "tests" / "shared"
DRIVERS = (
    "apds9960",
    "bme280",
    "bq27441",
    "ism330dl",
    "lis2mdl",
    "mcp23009e",
    "vl53l1x",
    "wsen_hids",
    "wsen_pads",
)

DATA_KEYS = {
    "about",
    "driver",
    "address",
    "address_mask",
    "address_size",
    "auto_increment_bit",
    "one_shot",
    "control",
    "fifo",
    "writes_to",
    "tolerance",
    "registers",
    "cases",
}
CASE_KEYS = {"name", "registers", "steps", "after", "differs", "effects", "fifo"}
ONE_SHOT_KEYS = {"register", "mask", "value", "then"}
CONTROL_KEYS = {"register", "answers", "effects"}
FIFO_KEYS = {"register", "width", "level", "status"}
STEP_KEYS = {"call", "args", "expect", "registers"}


def text(value: str) -> str:
    return json.dumps(value)


def test_name(name: str) -> str:
    """The name of a case without spaces nor signs: PlatformIO does not see the others."""
    return re.sub(r"[^0-9A-Za-z]+", "_", name).strip("_")


def number(value: float) -> str:
    return repr(float(value))


def check_keys(item: dict, known: set[str]) -> None:
    unknown = item.keys() - known
    if unknown:
        raise ValueError(f"unknown keys {sorted(unknown)} in {item}")


def blocks(registers: dict) -> str:
    items = []
    for start, values in registers.items():
        data = ", ".join(f"0x{byte:02X}" for byte in bytes.fromhex(values))
        items.append(f"{{{start}, {{{data}}}}}")
    return "{" + ", ".join(items) + "}"


def argument(name: str, value: float | str) -> str:
    if isinstance(value, str):
        return f"{{{text(name)}, NAN, {text(value)}}}"
    return f"{{{text(name)}, {number(value)}}}"


def step(item: dict) -> str:
    check_keys(item, STEP_KEYS)
    if "call" not in item:
        return f"{{nullptr, {{}}, Expect::SUCCESS, {{}}, {blocks(item['registers'])}}}"
    args = ", ".join(argument(k, v) for k, v in item.get("args", {}).items())
    expected = item.get("expect")
    kind, values, tail = "VALUES", "", ""
    if expected is None:
        kind = "SUCCESS"
    elif expected == "error":
        kind = "ERROR"
    elif isinstance(expected, str):
        kind, tail = "TEXT", f", {text(expected)}"
    elif isinstance(expected, dict):
        numbers = {k: v for k, v in expected.items() if not isinstance(v, str)}
        texts = [v for v in expected.values() if isinstance(v, str)]
        if len(texts) > 1:
            raise ValueError(f"more than one text in {item}")
        values = ", ".join(f"{{{text(k)}, {number(v)}}}" for k, v in numbers.items())
        tail = f", {text(texts[0])}" if texts else ""
    else:
        values = f'{{"", {number(expected)}}}'
    return f"{{{text(item['call'])}, {{{args}}}, Expect::{kind}, {{{values}}}, {{}}{tail}}}"


def one_shot(data: dict) -> str:
    item = data.get("one_shot", {"register": "0x00", "mask": "00", "value": "00"})
    check_keys(item, ONE_SHOT_KEYS)
    then = item.get("then", "00")
    return f"{{{item['register']}, 0x{item['mask']}, 0x{item['value']}, 0x{then}}}"


def effects(items: dict) -> str:
    return "{" + ", ".join(f"{{0x{k}, {blocks(v)}}}" for k, v in items.items()) + "}"


def last_members(values: list[str]) -> list[str]:
    """The values without the empty ones of the end, which have a default in C++."""
    while values and values[-1] == "{}":
        values = values[:-1]
    return values


def control(data: dict) -> str:
    item = data.get("control")
    if item is None:
        return "{}"
    check_keys(item, CONTROL_KEYS)
    answers = ", ".join(f"{{0x{k}, {v}}}" for k, v in item.get("answers", {}).items())
    return f"{{{item['register']}, {{{answers}}}, {effects(item.get('effects', {}))}}}"


def writes_to(data: dict) -> str:
    return "{" + ", ".join(f"{{{k}, {v}}}" for k, v in data.get("writes_to", {}).items()) + "}"


def fifo(data: dict) -> str:
    item = data.get("fifo")
    if item is None:
        return "{}"
    check_keys(item, FIFO_KEYS)
    return f"{{{item['register']}, {item['width']}, {item['level']}, {item['status']}}}"


def batches(items: list[str]) -> str:
    sets = ("{" + ", ".join(f"0x{b:02X}" for b in bytes.fromhex(item)) + "}" for item in items)
    return "{" + ", ".join(sets) + "}"


def render(data: dict) -> str:
    check_keys(data, DATA_KEYS)
    name = data["driver"]
    address_size = data.get("address_size", 1)
    lines = [
        "// SPDX-License-Identifier: GPL-3.0-or-later",
        "//",
        f"// Generated by scripts/driver_vectors.py from tests/vectors/{name}.json: do not edit.",
        "",
        "#pragma once",
        "",
        '#include "driver_vectors.h"',
        "",
        f"namespace {name}_vectors {{",
        "",
        "using driver_vectors::Expect;",
        "",
        "// clang-format off",
        "// One function per case: a single list of them all takes minutes to compile.",
    ]
    for index, case in enumerate(data["cases"]):
        check_keys(case, CASE_KEYS)
        issue = case.get("differs", {}).get("cpp")
        ends = last_members([effects(case.get("effects", {})), batches(case.get("fifo", []))])
        end = "".join(f", {value}" for value in ends)
        lines.append(f"inline driver_vectors::Case case{index}() {{")
        lines.append(f"    return {{{text(test_name(case['name']))},")
        lines.append(f"        {blocks(case.get('registers', {}))},")
        lines.append("        {")
        lines += [f"            {step(item)}," for item in case["steps"]]
        lines.append("        },")
        lines.append(f"        {blocks(case.get('after', {}))},")
        lines.append(f"        {'nullptr' if issue is None else text(issue)}{end}}};")
        lines.append("}")
    lines += [
        "",
        "inline const driver_vectors::Driver DRIVER = {",
        f"    {data['address']}, {data.get('auto_increment_bit', '0')}, "
        f"0x{data.get('address_mask', 'FF' * address_size)},",
        f"    {one_shot(data)},",
        f"    {number(data['tolerance'])},",
        f"    {blocks(data['registers'])},",
        "    {",
    ]
    lines += [f"        case{index}()," for index in range(len(data["cases"]))]
    size = "{}" if address_size == 1 else f"{{{address_size}}}"
    ends = last_members([control(data), writes_to(data), fifo(data), size])
    lines += ["    },"] + [f"    {value}," for value in ends]
    lines += ["};", "// clang-format on", "", f"}}  // namespace {name}_vectors", ""]
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--check", action="store_true", help="exit 1 if a header is stale")
    parser.add_argument("--sources", type=Path, default=SOURCES)
    parser.add_argument("--targets", type=Path, default=TARGETS)
    args = parser.parse_args(argv)
    stale = False
    for name in DRIVERS:
        source = args.sources / f"{name}.json"
        header = render(json.loads(source.read_text(encoding="utf-8")))
        target = args.targets / f"{name}_vectors.h"
        if not args.check:
            target.write_text(header, encoding="utf-8")
        elif not target.is_file() or target.read_text(encoding="utf-8") != header:
            print(f"{target} is stale: run scripts/driver_vectors.py", file=sys.stderr)
            stale = True
    return 1 if stale else 0


if __name__ == "__main__":
    sys.exit(main())
