# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare the image of a screen with its mockup.

The same code is in steamicc/micropython-steami-lib (`tests/mockups/compare.py`),
so the figures of the two libraries can be compared: change both.

A pixel by pixel measure, SSIM included, does not work here: the bitmap font of
the board never matches the font of the drawing, and moving a text can raise
the score. Both images are blurred first, by about the width of a stroke, so
that what counts is where things are, their size and their colour.
"""

from typing import NamedTuple

import numpy as np
from PIL import Image, ImageFilter

# The bezel drawn on the mockups is the edge of the panel, not a widget.
MASK_RATIO = 0.94
# Radius of the blur, as a part of the width of the screen.
BLUR = 0.02


class Score(NamedTuple):
    """What a screen and its mockup have in common, in %."""

    # Light that the two images share: 100 is the same image, 0 nothing in common.
    similarity: float
    # Part of the mockup that is not on the screen.
    missing: float
    # Part of the screen that is not on the mockup.
    extra: float


def in_disc(pixels):
    """Black out what is not on the round screen."""
    size = len(pixels)
    y, x = np.ogrid[:size, :size]
    radius = MASK_RATIO * size / 2
    middle = (size - 1) / 2
    keep = (x - middle) ** 2 + (y - middle) ** 2 <= radius * radius
    return np.where(keep[..., None], pixels, 0).astype(np.uint8)


def load_mockup(path, size, grey):
    """A mockup at the size of a panel, in 16 greys for the panel of V1a and V1b."""
    with Image.open(path) as image:
        resized = image.convert("RGB").resize((size, size), Image.Resampling.LANCZOS)
    pixels = np.asarray(resized, dtype=np.uint8)
    if grey:
        luma = (pixels.astype(np.int32) @ np.array([77, 150, 29])) >> 8
        pixels = np.repeat((luma[..., None] >> 4) * 17, 3, axis=-1).astype(np.uint8)
    return in_disc(pixels)


def _light(pixels):
    """The light of each pixel and channel of an image, blurred."""
    blur = ImageFilter.GaussianBlur(len(pixels) * BLUR)
    return np.asarray(Image.fromarray(in_disc(pixels)).filter(blur), dtype=np.float64)


def compare(mockup, screen):
    """Score of a screen against its mockup, two RGB arrays of the same size."""
    if mockup.shape != screen.shape:
        raise ValueError(f"mockup {mockup.shape} and screen {screen.shape} differ in size")
    a, b = _light(mockup), _light(screen)
    drawn, shown = a.sum(), b.sum()
    if not drawn or not shown:
        same = 100.0 * (drawn == shown)
        return Score(same, 100.0 * (drawn > 0), 100.0 * (shown > 0))
    common = np.minimum(a, b).sum()
    return Score(
        round(200 * common / (drawn + shown), 1),
        round(100 * (1 - common / drawn), 1),
        round(100 * (1 - common / shown), 1),
    )
