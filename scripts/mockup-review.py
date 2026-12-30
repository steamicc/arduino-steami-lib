#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Measure how far the screens drawn by SteamiScreen are from their mockups.

Usage:

    mkdir -p /tmp/mockups
    STEAMI_PPM_DIR=/tmp/mockups pio test -e native -f native/test_steami_screen_mockups
    python3 scripts/mockup-review.py --ppm-dir /tmp/mockups --out /tmp/mockup-review \\
        [--refs DIR] [--record]

The mockups are those of steamicc/micropython-steami-lib (tests/mockups/ref),
fetched at a pinned commit without --refs. Each one is compared at 128 px (16
greys, V1a and V1b) and 240 px (colour, V1c): see mockup_compare.py.

The scores are compared with the accepted ones, in
tests/native/test_steami_screen_mockups/scores.json. A score that moved, closer
or further, fails the check: look at the page, then accept it with --record.

The script writes the mockup, the render and their difference for each screen,
`scores.md` and `index.html` into --out.

Exit codes: 0 done, 1 a score moved or an image is missing, 2 Pillow or NumPy
is missing.
"""

from __future__ import annotations

import argparse
import html
import io
import json
import sys
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCORES = ROOT / "tests" / "native" / "test_steami_screen_mockups" / "scores.json"
MOCKUPS_COMMIT = "8e7b24044f28ff37834064e06b667c275daba1c1"
MOCKUPS: tuple[str, ...] = (
    "01_temperature",
    "02_battery",
    "03_comfort_dual",
    "04_circular_gauge",
    "05_scrolling_graph",
    "06_dpad_menu",
    "07_compass",
    "08_smiley_happy",
    "08_smiley_sad",
    "08_smiley_surprised",
    "08_smiley_angry",
    "08_smiley_sleeping",
    "08_smiley_love",
    "08_smiley_reactive",
    "09_watch",
)
PANELS: tuple[tuple[int, str], ...] = ((128, "gray"), (240, "color"))
# Another version of Pillow may blur a little differently, in points of %.
TOLERANCE = 0.5

REF_URL = (
    "https://raw.githubusercontent.com/steamicc/micropython-steami-lib/"
    "{commit}/tests/mockups/ref/{name}.png"
)


class ReviewError(Exception):
    pass


def ref_url(name: str) -> str:
    return REF_URL.format(commit=MOCKUPS_COMMIT, name=name)


def ppm_name(name: str, size: int, mode: str) -> str:
    return f"steami-mockup-{name}-{size}-{mode}.ppm"


def _load_ref(name: str, refs_dir: Path | None) -> bytes:
    if refs_dir is not None:
        path = refs_dir / f"{name}.png"
        try:
            return path.read_bytes()
        except OSError as exc:
            raise ReviewError(f"cannot read the mockup {path}: {exc}") from exc
    url = ref_url(name)
    try:
        with urllib.request.urlopen(url, timeout=30) as response:
            return response.read()
    except OSError as exc:
        raise ReviewError(f"cannot fetch the mockup {url}: {exc}") from exc


def _open_render(path: Path, size: int):
    import numpy as np
    from PIL import Image

    try:
        with Image.open(path) as image:
            pixels = np.asarray(image.convert("RGB"), dtype=np.uint8)
    except (OSError, ValueError) as exc:
        raise ReviewError(f"cannot read {path}: {exc}") from exc
    if pixels.shape != (size, size, 3):
        raise ReviewError(f"{path} is {pixels.shape[1]}x{pixels.shape[0]}, not {size}x{size}")
    return pixels


def read_scores(path: Path) -> dict:
    """The accepted scores, as in the file: {name: {size: {similarity, ...}}}."""
    return json.loads(path.read_text(encoding="utf-8")) if path.exists() else {}


def verdict(score: dict, accepted: dict | None) -> str:
    """What a score says next to the accepted one."""
    if accepted is None:
        return "new"
    change = score["similarity"] - accepted["similarity"]
    if abs(change) <= TOLERANCE:
        return "same"
    return "closer" if change > 0 else "further"


def review(ppm_dir: Path, out_dir: Path, refs_dir: Path | None) -> dict:
    """Score every render and write the images of the page."""
    import numpy as np
    from mockup_compare import compare, load_mockup
    from PIL import Image

    out_dir.mkdir(parents=True, exist_ok=True)
    scores: dict = {}
    for name in MOCKUPS:
        ref = _load_ref(name, refs_dir)
        for size, mode in PANELS:
            render = _open_render(ppm_dir / ppm_name(name, size, mode), size)
            mockup = load_mockup(io.BytesIO(ref), size, grey=mode == "gray")
            gap = np.abs(mockup.astype(np.int16) - render.astype(np.int16)).astype(np.uint8)
            side = np.concatenate([mockup, render, gap], axis=1)
            Image.fromarray(side).save(out_dir / f"{name}-{size}.png")
            scores.setdefault(name, {})[str(size)] = compare(mockup, render)._asdict()
    return scores


def table(scores: dict, accepted: dict) -> str:
    """The scores as a Markdown table."""
    lines = [
        "| Mockup | Panel | Similarity | Accepted | Missing | Extra | |",
        "| --- | ---: | ---: | ---: | ---: | ---: | --- |",
    ]
    for name, sizes in scores.items():
        for size, score in sizes.items():
            before = accepted.get(name, {}).get(size)
            known = f"{before['similarity']:.1f} %" if before else "-"
            lines.append(
                f"| {name} | {size} px | {score['similarity']:.1f} % | {known} "
                f"| {score['missing']:.1f} % | {score['extra']:.1f} % "
                f"| {verdict(score, before)} |"
            )
    return "\n".join(lines) + "\n"


def _page(scores: dict, accepted: dict) -> str:
    body = []
    for name, sizes in scores.items():
        for size, score in sizes.items():
            word = verdict(score, accepted.get(name, {}).get(size))
            title = html.escape(f"{name} at {size} px")
            body.append(
                f"<tr><td>{title}</td>"
                f'<td><img src="{html.escape(name)}-{size}.png"'
                f' alt="{title}: mockup, render, difference"></td>'
                f"<td>{score['similarity']:.1f} %<br>{word}</td></tr>"
            )
    return (
        '<!doctype html>\n<html lang="en"><head><meta charset="utf-8">'
        "<title>SteamiScreen and its mockups</title>"
        "<style>body{font-family:sans-serif;margin:1em}td{padding:.4em;vertical-align:middle}"
        "img{image-rendering:pixelated;background:#000}</style></head><body>\n"
        "<h1>SteamiScreen and its mockups</h1>\n"
        "<p>Each image shows the mockup, the render and their difference.</p>\n"
        "<table><tr><th>Screen</th><th>Mockup, render, difference</th><th>Similarity</th></tr>\n"
        + "\n".join(body)
        + "\n</table></body></html>\n"
    )


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--ppm-dir", type=Path, required=True, help="folder of the render PPMs")
    parser.add_argument("--out", type=Path, required=True, help="folder for the review page")
    parser.add_argument("--refs", type=Path, help="folder of the mockup PNGs (default: fetch)")
    parser.add_argument("--scores", type=Path, default=SCORES, help="file of accepted scores")
    parser.add_argument("--record", action="store_true", help="accept the scores")
    args = parser.parse_args(argv)
    try:
        import numpy  # noqa: F401
        import PIL  # noqa: F401
    except ImportError as exc:
        print(f"mockup-review: Pillow and NumPy are required ({exc})", file=sys.stderr)
        return 2
    try:
        scores = review(args.ppm_dir, args.out, args.refs)
    except ReviewError as exc:
        print(f"mockup-review: {exc}", file=sys.stderr)
        return 1
    accepted = read_scores(args.scores)
    report = table(scores, accepted)
    (args.out / "scores.md").write_text(report, encoding="utf-8")
    (args.out / "index.html").write_text(_page(scores, accepted), encoding="utf-8")
    print(report)
    print(f"mockup-review: wrote {args.out / 'index.html'}")
    if args.record:
        args.scores.write_text(json.dumps(scores, indent=2) + "\n", encoding="utf-8")
        return 0
    moved = [
        f"{name} at {size} px"
        for name, sizes in scores.items()
        for size, score in sizes.items()
        if verdict(score, accepted.get(name, {}).get(size)) != "same"
    ]
    if moved:
        print(
            f"mockup-review: {', '.join(moved)}: the similarity moved. Look at the page, "
            "then accept it with --record.",
            file=sys.stderr,
        )
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
