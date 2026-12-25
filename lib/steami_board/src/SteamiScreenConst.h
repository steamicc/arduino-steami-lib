// SPDX-License-Identifier: GPL-3.0-or-later
//
// Layout constants of SteamiScreen, in 128-px units (u() scales them to the panel) unless
// stated. Internal: the student never names them.

#pragma once

#include <stdint.h>

// The +4 of the N/S floor (2 cells + 4) and of the E/W margin (1 cell + 4), times k.
constexpr int16_t STEAMI_SCREEN_PAD = 4;

// TEXT-face cells that a title row is lowered for at most: the N/S row cap.
constexpr int16_t STEAMI_TITLE_CAP_CELLS = 13;

// The cell height of a TEXT or VALUE glyph at factor f is this times f on every panel (8x8 x f,
// and 8x16 x f / 2 on the 240 px panel): the unit of the vertical layout rules. Not scaled.
constexpr int16_t STEAMI_CELL_HEIGHT = 8;

// subtitle(): one line starts this far below the S row; several lines are this pitch apart.
constexpr int16_t STEAMI_SUBTITLE_DROP = 8;
constexpr int16_t STEAMI_SUBTITLE_PITCH = 11;

// value(): gap between the label and the value; what CENTER, N and S keep off the available
// width; gap between a W/E half region and centerX().
constexpr int16_t STEAMI_VALUE_LABEL_GAP = 4;
constexpr int16_t STEAMI_VALUE_FIT_MARGIN = 4;
constexpr int16_t STEAMI_VALUE_SIDE_GAP = 3;

// The widest value that keeps the same glyph factor at W and E (B6).
constexpr const char STEAMI_VALUE_REFERENCE[] = "88.8";

// bar(): width W - u(40), height u(8), top u(20) below centerY().
constexpr int16_t STEAMI_BAR_SIDE = 40;
constexpr int16_t STEAMI_BAR_HEIGHT = 8;
constexpr int16_t STEAMI_BAR_DROP = 20;

// Grey levels (0..15) between a foreground and its background on the grey panel.
constexpr uint8_t STEAMI_MIN_CONTRAST = 4;

// face(): the shapes of the faces, in the pixels of the 240 px screen (centre 120, 120), the same
// data as const.py's FACES (micropython-steami-lib). A shape is 6 bytes, drawn in order:
// - a ring sector: cx, cy, outer radius, inner radius (0: a disc or a pie), start / 2, sweep / 2,
//   in degrees from 3 o'clock, clockwise. With the two radii swapped, it is drawn in black;
// - a thick bar: x0, y0, x1, y1, width, STEAMI_FACE_BAR.
// The eyes are those of the boot screen (SteamiBoot.cpp).
constexpr uint8_t STEAMI_FACE_BAR = 255;
constexpr int32_t STEAMI_FACE_CENTER = 120;
// A length l is drawn l * width() / 240 px long, or l * width() / 330 when compact (8 / 11).
constexpr int32_t STEAMI_FACE_WIDTH = 240;
constexpr int32_t STEAMI_FACE_COMPACT_WIDTH = 330;
inline constexpr uint8_t STEAMI_FACE_SHAPES[60][6] = {
    // HAPPY
    {61, 127, 46, 32, 97, 76},
    {179, 127, 46, 32, 97, 76},
    {120, 132, 62, 48, 19, 52},
    // SAD
    {61, 127, 46, 32, 97, 48},
    {179, 127, 46, 32, 125, 48},
    {120, 232, 62, 48, 116, 38},
    // SURPRISED
    {61, 112, 34, 20, 0, 180},
    {179, 112, 34, 20, 0, 180},
    {120, 186, 22, 8, 0, 180},
    // SLEEPING
    {61, 92, 46, 32, 15, 60},
    {179, 92, 46, 32, 15, 60},
    {120, 182, 10, 0, 0, 180},
    // ANGRY
    {61, 127, 46, 32, 131, 42},
    {179, 127, 46, 32, 97, 42},
    {80, 140, 11, 0, 0, 180},
    {160, 140, 11, 0, 0, 180},
    {120, 232, 62, 48, 116, 38},
    // LOVE
    {45, 106, 18, 0, 0, 180},
    {77, 106, 18, 0, 0, 180},
    {61, 148, 41, 0, 113, 44},
    {163, 106, 18, 0, 0, 180},
    {195, 106, 18, 0, 0, 180},
    {179, 148, 41, 0, 113, 44},
    {120, 132, 62, 48, 19, 52},
    // SKULL
    {120, 102, 66, 0, 0, 180},
    {120, 152, 42, 0, 0, 180},
    {93, 106, 0, 20, 0, 180},
    {147, 106, 0, 20, 0, 180},
    {120, 124, 0, 20, 31, 28},
    {120, 102, 70, 94, 36, 2},
    {120, 102, 70, 94, 44, 2},
    {120, 102, 70, 94, 52, 2},
    // NEUTRAL
    {61, 127, 46, 32, 97, 76},
    {179, 127, 46, 32, 97, 76},
    {84, 177, 156, 177, 14, 255},
    // WINK
    {61, 127, 46, 32, 97, 76},
    {179, 74, 46, 32, 15, 60},
    {120, 132, 62, 48, 19, 52},
    // JOY
    {61, 127, 46, 32, 97, 76},
    {179, 127, 46, 32, 97, 76},
    {120, 150, 46, 0, 0, 90},
    // SILLY
    {61, 127, 46, 32, 97, 76},
    {179, 127, 46, 32, 97, 76},
    {78, 165, 162, 165, 14, 255},
    {138, 171, 23, 0, 0, 90},
    // CONFUSED
    {61, 127, 46, 32, 97, 76},
    {179, 127, 46, 32, 97, 76},
    {86, 188, 154, 166, 14, 255},
    // COOL
    {18, 100, 222, 100, 14, 255},
    {61, 104, 40, 0, 0, 90},
    {179, 104, 40, 0, 0, 90},
    {120, 132, 62, 48, 25, 40},
    // YES
    {70, 124, 104, 158, 20, 255},
    {104, 158, 176, 82, 20, 255},
    {104, 158, 10, 0, 0, 180},
    // NO
    {78, 78, 162, 162, 20, 255},
    {162, 78, 78, 162, 20, 255},
    // HEART
    {90, 100, 34, 0, 0, 180},
    {150, 100, 34, 0, 0, 180},
    {120, 188, 87, 0, 115, 40},
};
// How many shapes each SteamiFace has, in its order.
inline constexpr uint8_t STEAMI_FACE_SIZES[16] = {3, 3, 3, 3, 5, 7, 8, 3, 3, 3, 4, 3, 4, 3, 2, 3};

// face(bitmap): the cell of a full face (88 px of 128) and of a compact one (64 px of 128).
constexpr int16_t STEAMI_FACE_CELL = 11;
constexpr int16_t STEAMI_FACE_COMPACT_CELL = 8;

// The pivot of the watch and the compass: its radius, which is also the half width of the hour
// hand and of the compass needle.
constexpr int16_t STEAMI_PIVOT = 3;

// watch(): the dial at radius() - u(8); the ticks at 3, 6, 9 and 12 start u(8) inside the dial,
// the others u(5); the numbers sit u(15) inside it. The minute hand is u(2) wide on each side.
constexpr int16_t STEAMI_WATCH_INSET = 8;
constexpr int16_t STEAMI_WATCH_MAJOR_TICK = 8;
constexpr int16_t STEAMI_WATCH_MINOR_TICK = 5;
constexpr int16_t STEAMI_WATCH_NUMBERS = 15;
constexpr int16_t STEAMI_MINUTE_HALF_WIDTH = 2;

// compass(): the rose at radius() - u(12); its eight ticks run u(6) inward from the rose; the
// letters N, E, S and W are centred u(5) outside it.
constexpr int16_t STEAMI_COMPASS_INSET = 12;
constexpr int16_t STEAMI_COMPASS_TICK = 6;
constexpr int16_t STEAMI_COMPASS_LETTERS = 5;

// gauge(): the ring's outer radius radius() - u(4); its labels sit u(10) inside the ring.
constexpr int16_t STEAMI_GAUGE_INSET = 4;
constexpr int16_t STEAMI_GAUGE_LABEL_GAP = 10;

// gauge(), in degrees (0 = noon, clockwise), not scaled: the ring starts at 225 and sweeps 270,
// leaving the gap at the bottom; the min label sits at 233, the max label at 127.
constexpr int16_t STEAMI_GAUGE_START = 225;
constexpr int16_t STEAMI_GAUGE_SWEEP = 270;
constexpr int16_t STEAMI_GAUGE_MIN_ANGLE = 233;
constexpr int16_t STEAMI_GAUGE_MAX_ANGLE = 127;

// gauge(), in physical pixels: the default ring width is max(5, radius() / 9), 7 on 128, 13 on 240.
constexpr int16_t STEAMI_GAUGE_MIN_WIDTH = 5;
constexpr int16_t STEAMI_GAUGE_WIDTH_DIVISOR = 9;

// graph() (MicroPython's names): the box from x u(MARGIN + X_OFFSET) = u(21) and y u(38), w W -
// u(MARGIN) - u(21), h u(52); the current value's top row u(31); the dashed middle line, dashes of
// u(3) every u(3) + u(3); the axis labels u(2) inside the box.
constexpr int16_t STEAMI_GRAPH_MARGIN = 15;
constexpr int16_t STEAMI_GRAPH_X_OFFSET = 6;
constexpr int16_t STEAMI_GRAPH_Y = 38;
constexpr int16_t STEAMI_GRAPH_HEIGHT = 52;
constexpr int16_t STEAMI_GRAPH_VALUE_Y = 31;
constexpr int16_t STEAMI_GRAPH_DASH = 3;
constexpr int16_t STEAMI_GRAPH_GAP = 3;
constexpr int16_t STEAMI_GRAPH_LABEL_INSET = 2;

// menu() (MicroPython's names): window row i has its top at u(TOP + PITCH * i), never u(TOP) +
// i * u(PITCH); the bar of a row rises u(BAR_RISE) above it and is u(PITCH) high. A row is shown
// while the chord at its full TEXT cell holds ROW_CELLS TEXT cells (the marker plus 10 cells; not
// scaled). The marker starts u(MARKER_INSET) right of the chord's left edge; every item keeps
// u(ITEM_PAD) free in its available width.
constexpr int16_t STEAMI_MENU_TOP = 35;
constexpr int16_t STEAMI_MENU_PITCH = 14;
constexpr int16_t STEAMI_MENU_BAR_RISE = 2;
constexpr int16_t STEAMI_MENU_ROW_CELLS = 12;
constexpr int16_t STEAMI_MENU_MARKER_INSET = 2;
constexpr int16_t STEAMI_MENU_ITEM_PAD = 2;

// menu(): the marker drawn before the selected item.
constexpr const char STEAMI_MENU_MARKER[] = "> ";
