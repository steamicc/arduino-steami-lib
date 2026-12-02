#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Order the examples of the Arduino package so arduino-cli keeps its cache.

scripts/compile-package-examples.sh compiles every example one after the
other in one shared build path. arduino-cli 1.6.0 reuses that build path only
partly from one example to the next:

- when the ORDERED list of the detected libraries changes, it recompiles every
  library ("The list of included libraries has been changed");
- the trace of the library detection (includes.cache) is replayed only up to
  the first include that differs from the previous sketch: from there, every
  source goes through the preprocessor again.

Both depend on the library headers the sketch includes, in their order. So
the examples are sorted by their include key, the ordered library headers
their sources include (the .ino first, then the other sources by path), and
then by name: consecutive examples that include the same headers in the same
order share the library objects and the detection trace. The comparison is
by code point, the order of `LC_ALL=C sort` on UTF-8 names.

A library header is a header (*.h, *.hpp, ...) found under one of the source
folders given (the src/ of the package and of the other installed
libraries); `#include <X>` and `#include "X"` both count, X compared by its
base name, so a local header of the sketch ("config.h") does not.

Usage:

    python3 scripts/trier_exemples.py --examples-dir DIR --src-dir D [--src-dir D2 ...]

reads one example name (COMPONENT/example, the sketch DIR/COMPONENT/example)
per line on stdin and writes them sorted on stdout, one per line. Exit code 2,
with a message on stderr, when a folder or an example is missing.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

# The source and header files of a sketch (the same list as the copy filter of
# compile-package-examples.sh; arduino-cli 1.6.0 itself ignores .hxx and .s).
SOURCE_SUFFIXES = frozenset(
    {".ino", ".pde", ".h", ".hh", ".hpp", ".hxx", ".c", ".cc", ".cpp", ".cxx", ".S", ".s"}
    | {".tpp", ".ipp"}
)
HEADER_SUFFIXES = frozenset({".h", ".hh", ".hpp", ".hxx"})

INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]\s*([^>"]+?)\s*[>"]')


def library_headers(src_dirs: list[Path]) -> set[str]:
    """The base names of the headers found under these folders, recursively."""
    return {
        path.name
        for src_dir in src_dirs
        for path in src_dir.rglob("*")
        if path.suffix in HEADER_SUFFIXES and path.is_file()
    }


def _includes(path: Path) -> list[str]:
    """The base names of the files included by one source, in order."""
    names = []
    text = path.read_text(encoding="utf-8", errors="replace")
    for line in text.splitlines():
        match = INCLUDE.match(line.split("//", 1)[0])
        if match:
            names.append(Path(match.group(1)).name)
    return names


def include_key(sketch_dir: Path, headers: set[str]) -> tuple[str, ...]:
    """The library headers the sketch includes, in order, without repeats.

    The main .ino comes first, then the other sources of the sketch sorted by
    their relative path.
    """
    main = sketch_dir / f"{sketch_dir.name}.ino"
    others = sorted(
        (
            path
            for path in sketch_dir.rglob("*")
            if path.suffix in SOURCE_SUFFIXES and path.is_file() and path != main
        ),
        key=lambda path: path.relative_to(sketch_dir).as_posix(),
    )
    key: dict[str, None] = {}
    for source in [main, *others]:
        if not source.is_file():
            continue
        for name in _includes(source):
            if name in headers:
                key.setdefault(name)
    return tuple(key)


def sort_examples(examples: list[tuple[str, Path]], headers: set[str]) -> list[str]:
    """The example names sorted by (include key, name)."""
    keyed = [(include_key(sketch, headers), name) for name, sketch in examples]
    return [name for _, name in sorted(keyed)]


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--examples-dir", type=Path, required=True)
    parser.add_argument("--src-dir", type=Path, action="append", required=True)
    args = parser.parse_args(argv)

    for folder in [args.examples_dir, *args.src_dir]:
        if not folder.is_dir():
            print(f"error: {folder}: no such folder", file=sys.stderr)
            return 2

    # One name per line, kept byte for byte (surrogateescape) whatever the locale.
    stdin = sys.stdin.buffer.read().decode("utf-8", errors="surrogateescape")
    names = [line for line in stdin.split("\n") if line]
    examples = []
    for name in names:
        sketch = args.examples_dir / name
        if not sketch.is_dir():
            print(f"error: {name}: no example {sketch}", file=sys.stderr)
            return 2
        examples.append((name, sketch))

    ordered = sort_examples(examples, library_headers(args.src_dir))
    out = "".join(f"{name}\n" for name in ordered)
    sys.stdout.buffer.write(out.encode("utf-8", errors="surrogateescape"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
