#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Assemble the per-driver libraries into one STeaMi Arduino library.

The output follows the Arduino Library Manager layout: a root
library.properties, a flat src/ and examples grouped by component.

The umbrella header STeaMi.h includes every driver header, except the *Core.h
and those of OUTSIDE_UMBRELLA (SteamiRadio.h, which brings STM32duinoBLE in, and
the internal ones of lib/steami_platform). Its text is generated from the driver
headers, and a copy is versioned in lib/steami/src/STeaMi.h so that PlatformIO
finds it in the repository. The build fails when that copy differs from the
generated text; the write mode
(`make umbrella`) regenerates it.

Usage:

    python3 scripts/build-arduino-package.py --version 1.2.3 --out build/arduino-package
    python3 scripts/build-arduino-package.py --write-umbrella
"""

from __future__ import annotations

import argparse
import re
import shutil
import sys
from pathlib import Path

DEFAULT_ROOT = Path(__file__).resolve().parent.parent

EXCLUDED_DRIVERS = frozenset()

# Directory holding examples but no driver sources.
EXAMPLES_ONLY = ("ble",)

UMBRELLA = "STeaMi.h"

# Headers the umbrella header leaves out. Those of lib/steami_platform are
# internal: the drivers include them, not the sketches. SteamiRadio.h includes a third-party
# library that would be linked into every sketch including STeaMi.h:
# STM32duinoBLE (about 40 KB of flash and 2 KB of RAM, even unused). A sketch
# with the radio includes it by name.
OUTSIDE_UMBRELLA = frozenset(
    {
        "SteamiI2cDevice.h",
        "SteamiInternalSpi.h",
        "SteamiInterrupt.h",
        "SteamiLock.h",
        "SteamiPlatform.h",
        "SteamiRadio.h",
        "SteamiString.h",
        "SteamiTarget.h",
        "SteamiPin.h",
        "SteamiTime.h",
    }
)

# The portable part of a driver: the header of the driver includes it.
CORE_SUFFIX = "Core.h"

# Directory holding only the versioned umbrella header (src/STeaMi.h): it is
# neither a driver of the package nor included by the umbrella header.
UMBRELLA_DIR = "steami"

SEMVER = re.compile(r"^\d+\.\d+\.\d+$")

LIBRARY_PROPERTIES = """\
name=STeaMi
version={version}
author=STeaMi contributors
maintainer=STeaMi contributors
sentence=Drivers for the sensors, buttons, battery gauge and display of the STeaMi board.
paragraph=Accelerometer and gyroscope (ISM330DL), magnetometer (LIS2MDL), distance (VL53L1X), \
D-PAD (MCP23009E), battery gauge (BQ27441), pressure, humidity and light sensors and OLED display \
of the V1a/V1b boards, the PDM microphone (IMP34DT05) of every board, and the BME280 pressure, \
humidity and temperature sensor and round colour display (GC9A01) of the V1c board. Detects the \
board release (V1a, V1b or V1c) and shares the sensor drivers (STeaMi Board). Select the "STeaMi \
Board" in the STM32 MCU based boards package.
category=Sensors
url=https://github.com/steamicc/arduino-steami-lib
architectures=stm32
depends=STM32duinoBLE (>=1.5.0)
includes=STeaMi.h
"""


class PackageError(Exception):
    """The package cannot be built from the current sources."""


def _sources(driver: Path) -> list[Path]:
    src = driver / "src"
    if not src.is_dir():
        return []
    return sorted(p for p in src.iterdir() if p.is_file() and p.suffix in (".h", ".cpp"))


def _drivers(lib_root: Path, exclude: frozenset[str]) -> list[Path]:
    return [
        d
        for d in sorted(lib_root.iterdir())
        if d.is_dir() and d.name != UMBRELLA_DIR and d.name not in exclude and _sources(d)
    ]


def _driver_sources(drivers: list[Path]) -> list[Path]:
    """The sources of ``drivers``; fails on a name collision (case ignored)."""
    origin: dict[str, Path] = {}
    for driver in drivers:
        for source in _sources(driver):
            key = source.name.lower()
            if key == UMBRELLA.lower():
                raise PackageError(
                    f"{source.name} in {driver.name} collides with the generated"
                    f" umbrella header {UMBRELLA} (file names are compared ignoring"
                    f" case; only lib/{UMBRELLA_DIR}/src may hold it)"
                )
            if key in origin:
                raise PackageError(
                    f"{source.name} exists in both {origin[key].parent.parent.name}"
                    f" and {driver.name} (file names are compared ignoring case)"
                )
            origin[key] = source
    return list(origin.values())


def _copy_sources(sources: list[Path], out_dir: Path) -> None:
    src_out = out_dir / "src"
    src_out.mkdir(parents=True)
    for source in sources:
        shutil.copy2(source, src_out / source.name)


def umbrella_text(file_names: list[str]) -> str:
    """The text of STeaMi.h: one #include per driver header.

    The *_const.h and *Core.h headers and those of OUTSIDE_UMBRELLA are left out.
    """
    headers = sorted(
        n
        for n in file_names
        if n.endswith(".h")
        and not n.endswith(("_const.h", CORE_SUFFIX))
        and n not in OUTSIDE_UMBRELLA
    )
    lines = [
        "// SPDX-License-Identifier: GPL-3.0-or-later",
        "#pragma once",
        "",
        "// Umbrella header: includes every STeaMi driver.",
        *(f'#include "{h}"' for h in headers),
        "",
    ]
    return "\n".join(lines)


def umbrella_path(repo_root: Path) -> Path:
    """The versioned copy of the umbrella header."""
    return repo_root / "lib" / UMBRELLA_DIR / "src" / UMBRELLA


def generate_umbrella(repo_root: Path, exclude: frozenset[str] = EXCLUDED_DRIVERS) -> str:
    """The umbrella header text for the drivers of ``repo_root``."""
    sources = _driver_sources(_drivers(repo_root / "lib", exclude))
    return umbrella_text([p.name for p in sources])


def write_umbrella(repo_root: Path, exclude: frozenset[str] = EXCLUDED_DRIVERS) -> Path:
    """Regenerate the versioned umbrella header and return its path."""
    text = generate_umbrella(repo_root, exclude)
    path = umbrella_path(repo_root)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")
    return path


def _check_umbrella(repo_root: Path, text: str) -> None:
    """Fail unless lib/steami holds only src/STeaMi.h, equal to ``text``."""
    path = umbrella_path(repo_root)
    shown = path.relative_to(repo_root).as_posix()
    fix = "run `make umbrella` (scripts/build-arduino-package.py --write-umbrella)"
    if not path.is_file():
        raise PackageError(f"{shown} is missing: {fix} and commit it")
    if path.read_text(encoding="utf-8") != text:
        raise PackageError(
            f"{shown} differs from the header generated from the driver headers:"
            f" {fix} and commit it"
        )
    folder = repo_root / "lib" / UMBRELLA_DIR
    stray = sorted(
        p.relative_to(folder).as_posix() for p in folder.rglob("*") if p.is_file() and p != path
    )
    if stray:
        raise PackageError(
            f"lib/{UMBRELLA_DIR} must hold only src/{UMBRELLA}, found: {', '.join(stray)}"
        )


def _copy_examples(example_sources: list[Path], out_dir: Path) -> None:
    for driver in example_sources:
        examples = driver / "examples"
        if not examples.is_dir():
            continue
        component = driver.name.upper()
        for example in sorted(p for p in examples.iterdir() if p.is_dir()):
            if not (example / f"{example.name}.ino").is_file():
                raise PackageError(
                    f"{driver.name}: example folder {example.name} must contain {example.name}.ino"
                )
            shutil.copytree(example, out_dir / "examples" / component / example.name)


def _write_keywords(drivers: list[Path], out_dir: Path) -> None:
    parts = [
        (d / "keywords.txt").read_text(encoding="utf-8").rstrip("\n")
        for d in drivers
        if (d / "keywords.txt").is_file()
    ]
    (out_dir / "keywords.txt").write_text("\n".join(parts) + "\n", encoding="utf-8")


def build_package(
    repo_root: Path,
    out_dir: Path,
    version: str,
    exclude: frozenset[str] = EXCLUDED_DRIVERS,
) -> None:
    """Build the STeaMi package for ``version`` into ``out_dir`` (rebuilt)."""
    if not SEMVER.match(version):
        raise PackageError(f"version must look like X.Y.Z, got {version!r}")

    lib_root = repo_root / "lib"
    drivers = _drivers(lib_root, exclude)
    sources = _driver_sources(drivers)
    umbrella = umbrella_text([p.name for p in sources])
    _check_umbrella(repo_root, umbrella)

    if out_dir.exists():
        shutil.rmtree(out_dir)
    out_dir.mkdir(parents=True)

    _copy_sources(sources, out_dir)
    (out_dir / "src" / UMBRELLA).write_text(umbrella, encoding="utf-8")

    example_sources = list(drivers)
    for name in EXAMPLES_ONLY:
        extra = lib_root / name
        if extra.is_dir() and extra not in example_sources:
            example_sources.append(extra)
    _copy_examples(sorted(example_sources), out_dir)

    _write_keywords(drivers, out_dir)
    (out_dir / "library.properties").write_text(
        LIBRARY_PROPERTIES.format(version=version), encoding="utf-8"
    )
    for name in ("LICENSE", "LICENSE-EXCEPTION.md"):
        shutil.copy2(repo_root / name, out_dir / name)
    readme = (repo_root / "scripts" / "arduino-package" / "README.md").read_text(encoding="utf-8")
    (out_dir / "README.md").write_text(readme.format(version=version), encoding="utf-8")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--version", help="package version X.Y.Z")
    parser.add_argument("--out", type=Path, help="output directory")
    parser.add_argument(
        "--write-umbrella",
        action="store_true",
        help=f"regenerate lib/{UMBRELLA_DIR}/src/{UMBRELLA} instead of building the package",
    )
    parser.add_argument("--root", type=Path, default=DEFAULT_ROOT, help="repository root")
    args = parser.parse_args(argv)
    given = args.version is not None or args.out is not None
    if args.write_umbrella and given:
        parser.error("--write-umbrella takes neither --version nor --out")
    if not args.write_umbrella and (args.version is None or args.out is None):
        parser.error("--version and --out are required to build the package")

    try:
        if args.write_umbrella:
            print(write_umbrella(args.root))
        else:
            build_package(args.root, args.out, args.version)
    except PackageError as err:
        print(f"error: {err}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
