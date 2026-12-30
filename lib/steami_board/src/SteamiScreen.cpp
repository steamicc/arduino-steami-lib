// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiScreen.h"

#include <SteamiTarget.h>
#include <SteamiTime.h>
#include <math.h>
#include <string.h>

#include <utility>

#include "SteamiFont.h"
#include "SteamiTrig.h"

namespace {

int32_t smaller(int32_t a, int32_t b) {
    return a < b ? a : b;
}

int32_t larger(int32_t a, int32_t b) {
    return a > b ? a : b;
}

/// isqrt of a value the caller has proven non-negative.
int32_t rootOf(int32_t v) {
    return static_cast<int32_t>(steamiIsqrt(static_cast<uint32_t>(v)));
}

bool isNarrow(uint8_t code) {
    return code == '.' || code == ':';
}

/// True when every glyph of s is a value glyph (the 15 of the value key); nullptr and "" are.
bool isValueText(const char* s) {
    for (uint8_t code = steamiNextCode(s); code != 0; code = steamiNextCode(s)) {
        if (steamiValueIndex(code) < 0) {
            return false;
        }
    }
    return true;
}

bool isSide(SteamiAt at) {
    return at == SteamiAt::W || at == SteamiAt::E;
}

bool isCorner(SteamiAt at) {
    return at == SteamiAt::NE || at == SteamiAt::NW || at == SteamiAt::SE || at == SteamiAt::SW;
}

/// The physical glyph factor of a widget at `scale`: max(scale, 1) times k, the scale capped at
/// 255 / k so that the factor always fits a uint8_t.
uint8_t glyphFactor(uint8_t scale, uint8_t k) {
    const int32_t s = smaller(larger(scale, 1), 255 / k);
    return static_cast<uint8_t>(s * k);
}

/// The filled columns of a bar w px wide: device.py's int(w * clamp(v, 0, maxV) / maxV) in float,
/// truncated. NAN v, or maxV not above 0 (NAN included), gives 0; v >= maxV (+INF included) gives
/// w and v <= 0 (-INF included) gives 0, so v is finite below and the result never NAN.
int32_t filledColumns(int32_t w, float v, float maxV) {
    if (isnan(v) || !(maxV > 0.0f) || v <= 0.0f) {
        return 0;
    }
    if (v >= maxV) {
        return w;
    }
    // 0 < v < maxV: the fill is below w. Only a v past FLT_MAX / w makes the product overflow,
    // and then the ratio is taken first.
    const float wide = static_cast<float>(w) * v;
    const float fill = isinf(wide) ? static_cast<float>(w) * (v / maxV) : wide / maxV;
    return smaller(static_cast<int32_t>(fill), w);
}

/// A compass heading in whole degrees, in [-360, 360]: fmodf first, so that lroundf never sees a
/// huge value, then rounded to nearest with halves away from zero. 0 for NAN or +-INF, which
/// point nowhere: the caller draws no needle then.
int32_t roundedHeading(float h) {
    if (isnan(h) || isinf(h)) {
        return 0;
    }
    return static_cast<int32_t>(lroundf(fmodf(h, 360.0f)));
}

/// The fill of gauge(), in degrees 0..270: lroundf(270 * ratio), ratio = (v - minV) / (maxV -
/// minV) clamped to [0, 1]. 0 when maxV == minV (tested before the division) or when the ratio is
/// NAN (NAN in any argument, INF - INF, INF / INF), so lroundf only sees a value in [0, 270].
int32_t gaugeSweep(float v, float minV, float maxV) {
    if (maxV == minV) {
        return 0;
    }
    const float ratio = (v - minV) / (maxV - minV);
    if (isnan(ratio) || ratio <= 0.0f) {
        return 0;
    }
    if (ratio >= 1.0f) {
        return STEAMI_GAUGE_SWEEP;
    }
    return static_cast<int32_t>(lroundf(static_cast<float>(STEAMI_GAUGE_SWEEP) * ratio));
}

/// The integer part of v, truncated toward zero as device.py's int() (-0.5 gives "0"), or "--"
/// when |v| >= 1e9 (NAN and INF included), which keeps the float-to-long cast defined: the labels
/// of gauge() and graph(), and graph()'s current value.
void integerText(float v, char* out, size_t size) {
    if (fabsf(v) < 1e9f) {
        SteamiValue(static_cast<long>(v)).format(out, size, 0);
    } else {
        SteamiValue(NAN).format(out, size, 0);  // "--"
    }
}

/// The most characters value() shows, and the buffer for them: an accented letter takes two bytes.
constexpr size_t kValueCharacters = 15;
constexpr size_t kValueSize = 2 * kValueCharacters + 1;

/// Ends text after its first kValueCharacters characters, counted in UTF-8.
void cutValueText(char* text) {
    size_t characters = 0;
    for (; *text != '\0'; text++) {
        if ((static_cast<uint8_t>(*text) & 0xC0) != 0x80 && characters++ == kValueCharacters) {
            *text = '\0';
            return;
        }
    }
}

/// The lowest and the highest set bit of a non-zero row mask: the first and the last inked row.
int32_t firstRow(uint32_t rows) {
    int32_t r = 0;
    while (((rows >> r) & 1U) == 0) {
        r++;
    }
    return r;
}

int32_t lastRow(uint32_t rows) {
    int32_t r = 31;
    while (((rows >> r) & 1U) == 0) {
        r--;
    }
    return r;
}

/// The row of v in graph()'s curve (D4), for a box h rows tall from row top: top + h -
/// ceilf(ratio * h), ratio = (v - minV) / span in float, span = maxV - minV with 0 replaced by 1
/// (device.py), so that the row is device.py's int(top + h - ratio * h) without its float
/// subtraction. False for a NAN ratio (a NAN value or bound, INF - INF, INF / INF): the point is
/// skipped. Otherwise the ratio is clamped to [0, 1], INF included, which keeps the row in the
/// box; minV > maxV inverts the curve.
bool curveRow(float v, float minV, float maxV, int32_t top, int32_t h, int32_t* row) {
    float span = maxV - minV;
    if (span == 0.0f) {
        span = 1.0f;
    }
    float ratio = (v - minV) / span;
    if (isnan(ratio)) {
        return false;
    }
    if (ratio < 0.0f) {
        ratio = 0.0f;
    } else if (ratio > 1.0f) {
        ratio = 1.0f;
    }
    *row = top + h - static_cast<int32_t>(ceilf(ratio * static_cast<float>(h)));
    return true;
}

}  // namespace

int32_t SteamiScreen::Region::width() const {
    return right < left ? 0 : right - left + 1;
}

uint8_t SteamiScreen::maxChars() {
    return static_cast<uint8_t>(width() / glyphAdvance(Ink::TEXT, k()));
}

void SteamiScreen::setDecimals(uint8_t d) {
    _decimals = d > STEAMI_VALUE_MAX_DECIMALS ? STEAMI_VALUE_MAX_DECIMALS : d;
}

int32_t SteamiScreen::u(int32_t v128) {
    return v128 * width() / 128;  // int32_t: any int16_t v128 times a 32767 px width fits
}

uint8_t SteamiScreen::k() {
    const int32_t v = (static_cast<int32_t>(width()) + 64) / 128;
    return static_cast<uint8_t>(v < 1 ? 1 : smaller(v, 255));  // 255 only past a 32k px panel
}

SteamiScreen::Region SteamiScreen::chord(int32_t top, int32_t bottom) {
    const int32_t r = radius();
    const int32_t cx = centerX();
    const int32_t cy = centerY();
    // Tested before any subtraction, so a row far off the panel never overflows.
    if (top < cy - r || top > cy + r || bottom < cy - r || bottom > cy + r) {
        return {0, -1};
    }
    const int32_t dt = top - cy;
    const int32_t db = bottom - cy;
    const int32_t half = smaller(rootOf(r * r - dt * dt), rootOf(r * r - db * db));
    return {cx - half, cx + half};
}

size_t SteamiScreen::glyphCount(const char* s) {
    return steamiGlyphCount(s);
}

SteamiScreen::FaceId SteamiScreen::faceFor(const char* s, Ink ink, uint8_t f) {
    if (!spleenPanel()) {
        return ink == Ink::LABEL ? FaceId::F5X7 : FaceId::F8X8;
    }
    if (ink == Ink::LABEL) {
        return FaceId::F6X12;
    }
    // The VALUE ladder, judged on the whole text: 16x32 x f/4, else 12x24 x f/3. Every other
    // run, and a value with another glyph, takes the TEXT ladder: 8x16 x f/2 at an even f.
    if (ink == Ink::VALUE && isValueText(s)) {
        if (f % 4 == 0) {
            return FaceId::F16X32;
        }
        if (f % 3 == 0) {
            return FaceId::F12X24;
        }
    }
    return f % 2 == 0 ? FaceId::F8X16 : FaceId::NONE;
}

uint8_t SteamiScreen::replication(FaceId face, uint8_t f) {
    switch (face) {
        case FaceId::F8X8:
        case FaceId::F5X7:
            return f;
        case FaceId::F6X12:
        case FaceId::F8X16:
            return static_cast<uint8_t>(f / 2);
        case FaceId::F12X24:
            return static_cast<uint8_t>(f / 3);
        case FaceId::F16X32:
            return static_cast<uint8_t>(f / 4);
        default:
            return 1;
    }
}

int32_t SteamiScreen::cellHeight(FaceId face, uint8_t f) {
    const int32_t ff = f;
    if (face == FaceId::F5X7) {
        return 7 * ff;
    }
    if (face == FaceId::F6X12) {
        return 12 * (ff / 2);
    }
    return STEAMI_CELL_HEIGHT * ff;
}

int32_t SteamiScreen::glyphAdvance(Ink ink, uint8_t f) {
    const int32_t ff = f;
    const bool spleen = spleenPanel();
    if (ink == Ink::LABEL) {
        return spleen ? 6 * (ff / 2) : 6 * ff;
    }
    return spleen ? 4 * ff : 8 * ff;  // the cell width of every TEXT and VALUE face
}

const SteamiFontFace* SteamiScreen::spleenFace(FaceId id) {
    switch (id) {
        case FaceId::F6X12:
            return &STEAMI_SPLEEN_6X12;
        case FaceId::F8X16:
            return &STEAMI_SPLEEN_8X16;
        case FaceId::F12X24:
            return &STEAMI_SPLEEN_12X24;
        case FaceId::F16X32:
            return &STEAMI_SPLEEN_16X32;
        default:
            return nullptr;
    }
}

uint32_t SteamiScreen::inkRows(const char* s, size_t glyphs, Ink ink, FaceId face) {
    uint32_t mask = 0;
    if (face == FaceId::NONE) {
        return mask;
    }
    const SteamiFontFace* spleen = spleenFace(face);
    size_t n = 0;
    if (spleen != nullptr) {
        // A Spleen glyph is its cell: rows top to bottom, (w + 7) / 8 bytes each, the bits past
        // column w - 1 left 0 by the generator.
        const size_t perRow = (spleen->w + 7U) / 8U;
        for (uint8_t code = steamiNextCode(s); code != 0 && n < glyphs;
             code = steamiNextCode(s), n++) {
            const uint8_t* bits = steamiFaceGlyph(*spleen, code);
            if (bits == nullptr) {
                continue;  // a value set has no glyph outside the value key
            }
            for (uint8_t row = 0; row < spleen->h; row++) {
                for (size_t b = 0; b < perRow; b++) {
                    if (bits[row * perRow + b] != 0) {
                        mask |= uint32_t{1} << row;
                    }
                }
            }
        }
        return mask;
    }
    for (uint8_t code = steamiNextGlyph(s); code != 0 && n < glyphs;
         code = steamiNextGlyph(s), n++) {
        if (face == FaceId::F5X7) {
            const uint8_t* g = steamiGlyph5x7(code);
            for (uint8_t c = 0; c < 5; c++) {
                mask |= g[c];
            }
            continue;
        }
        const uint8_t* g = steamiGlyph8x8(code);
        const bool window = ink == Ink::VALUE && isNarrow(code);
        const uint8_t end = window ? 6 : 8;
        for (uint8_t c = window ? 2 : 0; c < end; c++) {
            mask |= g[c];
        }
    }
    return face == FaceId::F5X7 ? mask & 0x7FU : mask;
}

SteamiScreen::Region SteamiScreen::rowsChord(uint32_t rows, const Run& t) {
    if (rows == 0) {
        return {0, static_cast<int32_t>(width()) - 1};
    }
    const int32_t n = replication(t.face, t.f);
    return chord(t.y + firstRow(rows) * n, t.y + (lastRow(rows) + 1) * n - 1);
}

SteamiScreen::Region SteamiScreen::inkChord(const Run& t) {
    return rowsChord(inkRows(t.s, t.glyphs, t.ink, t.face), t);
}

int32_t SteamiScreen::advanceWidth(const char* s, size_t glyphs, Ink ink, int32_t advance) {
    int32_t w = 0;
    size_t n = 0;
    for (uint8_t code = steamiNextGlyph(s); code != 0 && n < glyphs;
         code = steamiNextGlyph(s), n++) {
        w += ink == Ink::VALUE && isNarrow(code) ? advance / 2 : advance;
    }
    return w;
}

int32_t SteamiScreen::cellWidth(const Run& t, size_t glyphs) {
    return advanceWidth(t.s, glyphs, t.ink, glyphAdvance(t.ink, t.f));
}

int32_t SteamiScreen::valueWidth(const char* s, uint8_t f) {
    return advanceWidth(s, glyphCount(s), Ink::VALUE, glyphAdvance(Ink::VALUE, f));
}

size_t SteamiScreen::fitGlyphs(const Run& t, Region* room, int32_t pad) {
    const int32_t shrink = t.shrink;
    const Region limit = room != nullptr ? *room : Region{0, static_cast<int32_t>(width()) - 1};
    size_t n = t.glyphs;
    Region c{};
    for (; n > 0; n--) {
        const uint32_t rows = inkRows(t.s, n, t.ink, t.face);
        c = rowsChord(rows, t);
        if (rows == 0) {
            break;  // no ink always fits
        }
        if (c.width() == 0) {
            continue;
        }
        const int32_t left = larger(c.left + shrink, limit.left);
        const int32_t right = smaller(c.right - shrink, limit.right);
        if (cellWidth(t, n) + pad <= right - left + 1) {
            break;
        }
    }
    if (n == 0) {
        c = rowsChord(0, t);  // nothing kept: no ink, the whole panel
    }
    if (room != nullptr) {
        *room = {larger(c.left + shrink, limit.left), smaller(c.right - shrink, limit.right)};
    }
    return n;
}

int32_t SteamiScreen::marginNs(int32_t tw, uint8_t f) {
    const int32_t r = radius();
    const int32_t kk = k();
    const int32_t w = width();
    // The safe margin of a 13-cell text in the TEXT face (104 px on 128 and on 240, where the cap
    // falls below the floor); r + 2 when the panel is narrower than 13 cells.
    const int32_t half13 = STEAMI_TITLE_CAP_CELLS * glyphAdvance(Ink::TEXT, k()) / 2;
    const int32_t cap = r - rootOf(larger(0, r * r - half13 * half13)) + 2;
    const int32_t t = larger(tw, 0);
    // t < 2r below, so (t / 2)^2 < r^2: the argument of the root is positive.
    const int32_t m = t >= 2 * r ? cap : r - rootOf(r * r - (t / 2) * (t / 2)) + 2;
    const int32_t lowest = (2 * STEAMI_CELL_HEIGHT * f + STEAMI_SCREEN_PAD * kk) * w / (128 * kk);
    return larger(lowest, smaller(m, cap));
}

int32_t SteamiScreen::marginEw(uint8_t f) {
    const int32_t kk = k();
    // One cell of height 8f, not the advance: device.py's ch + 4.
    return (STEAMI_CELL_HEIGHT * f + STEAMI_SCREEN_PAD * kk) * width() / (128 * kk);
}

int32_t SteamiScreen::resolveX(SteamiAt at, int32_t tw, uint8_t f) {
    switch (at) {
        case SteamiAt::W:
        case SteamiAt::NW:
        case SteamiAt::SW:
            return marginEw(f);
        case SteamiAt::E:
        case SteamiAt::NE:
        case SteamiAt::SE:
            return width() - marginEw(f) - tw;
        default:
            return centerX() - tw / 2;
    }
}

int32_t SteamiScreen::resolveY(SteamiAt at, int32_t tw, uint8_t f, uint8_t edge) {
    switch (at) {
        case SteamiAt::N:
        case SteamiAt::NE:
        case SteamiAt::NW:
            return marginNs(tw, edge);
        case SteamiAt::S:
        case SteamiAt::SE:
        case SteamiAt::SW:
            return height() - marginNs(tw, edge) - STEAMI_CELL_HEIGHT * f;
        default:
            return u(64 - 4 * (f / k()));  // rule 3 row of CENTER, W and E (text only)
    }
}

void SteamiScreen::drawGlyphs(const Run& t, int32_t x, SteamiRgb c) {
    if (t.face == FaceId::NONE) {
        return;
    }
    const char* s = t.s;
    const SteamiFontFace* spleen = spleenFace(t.face);
    const uint8_t n = replication(t.face, t.f);
    const int32_t advance = glyphAdvance(t.ink, t.f);
    // Values in 12x24 and 16x32 are bold: each glyph struck again one font column to the right.
    const bool bold = t.ink == Ink::VALUE && (t.face == FaceId::F12X24 || t.face == FaceId::F16X32);
    size_t i = 0;
    // Spleen faces draw the extended codes (accents); 8x8 and 5x7 fold them.
    for (uint8_t code = steamiNextCode(s); code != 0 && i < t.glyphs;
         code = steamiNextCode(s), i++) {
        if (spleen != nullptr) {
            // A VALUE '.' or ':' is the window [w/4, w/4 + w/2) of its cell, half an advance.
            const bool narrow = t.ink == Ink::VALUE && isNarrow(code);
            const uint8_t w = spleen->w;
            faceGlyph(*spleen, steamiFaceGlyph(*spleen, code), narrow ? w / 4 : 0,
                      narrow ? w / 2 : w, x, t.y, c, n, bold);
            x += narrow ? advance / 2 : advance;
            continue;
        }
        const uint8_t folded = steamiFoldCode(code);
        if (t.face == FaceId::F5X7) {
            glyph(steamiGlyph5x7(folded), 0, 5, 7, x, t.y, c, n);
            x += advance;
        } else if (t.ink == Ink::VALUE && isNarrow(folded)) {
            glyph(steamiGlyph8x8(folded), 2, 4, 8, x, t.y, c, n);
            x += advance / 2;
        } else {
            glyph(steamiGlyph8x8(folded), 0, 8, 8, x, t.y, c, n);
            x += advance;
        }
    }
}

SteamiRgb SteamiScreen::lifted(SteamiRgb fg, SteamiRgb bg) {
    if (isColor()) {
        return fg;
    }
    const int32_t level = smaller(bg.gray4() + STEAMI_MIN_CONTRAST, 15);
    return fg.gray4() < level ? SteamiRgb::gray(static_cast<uint8_t>(level)) : fg;
}

bool SteamiScreen::widgetCanDraw() {
    if (status() == SteamiStatus::NOT_STARTED) {
        begin();
    }
    return isAvailable() && width() > 0;
}

void SteamiScreen::text(const char* s, SteamiAt at, SteamiRgb c, uint8_t scale) {
    if (!widgetCanDraw() || s == nullptr) {
        return;
    }
    Run t{s, glyphCount(s), 0, Ink::TEXT, glyphFactor(scale, k())};
    t.face = faceFor(s, Ink::TEXT, t.f);
    const int32_t tw = cellWidth(t, t.glyphs);
    t.y = resolveY(at, tw, t.f);
    const int32_t ax = resolveX(at, tw, t.f);
    // W runs from the anchor to the chord's right edge - k, E is its mirror image, and a corner
    // takes the chord shrunk by k at each end; N, S and CENTER take the whole chord.
    Region room{at == SteamiAt::W ? ax : 0,
                at == SteamiAt::E ? ax + tw - 1 : static_cast<int32_t>(width()) - 1};
    const bool centred = at == SteamiAt::N || at == SteamiAt::S || at == SteamiAt::CENTER;
    t.shrink = centred ? 0 : k();
    t.glyphs = fitGlyphs(t, &room);
    const int32_t w = cellWidth(t, t.glyphs);
    // resolve()'s x for the kept width: centred at N, S and CENTER, where the kept prefix fits
    // the chord, so centring keeps it inside; margin_ew on the west side; on the east side the
    // kept prefix stays right-aligned at the anchor. Elsewhere it is clamped into the room of the
    // kept prefix, which fitGlyphs() found w px wide or more; a prefix without ink draws nothing
    // wherever it is.
    int32_t x = resolveX(at, w, t.f);
    if (t.shrink != 0) {  // not centred: k() is at least 1
        x = larger(room.left, smaller(x, room.right - w + 1));
    }
    drawGlyphs(t, x, c);
}

void SteamiScreen::scroll(const char* s, uint16_t delayMs, SteamiRgb c) {
    if (s == nullptr || *s == '\0' || !widgetCanDraw()) {
        return;
    }
    SteamiDisplayBackend* b = backend();
    const int32_t w = width();
    const int32_t adv = textWidth("M");  // 8 px a glyph on both panels
    const int32_t th = textHeight();
    const int32_t y = height() / 2 - th / 2;
    const int32_t step = 2;
    const int32_t count = static_cast<int32_t>(steamiGlyphCount(s));
    const int32_t frames = (w + count * adv + step - 1) / step;
    // At most w / adv + 2 glyphs are on screen, 4 bytes each at most.
    char visible[4 * 32 + 1];
    for (int32_t i = 1; i <= frames; i++) {
        const int32_t x = w - i * step;
        rect(0, static_cast<int16_t>(y), static_cast<int16_t>(w), static_cast<int16_t>(th),
             STEAMI_BLACK, true);
        const int32_t first = x < 0 ? -x / adv : 0;
        const int32_t last = smaller(count, (w - x + adv - 1) / adv);
        if (first < last) {
            // only the glyphs [first, last) are drawn: cut that run out of s
            const char* from = s;
            for (int32_t g = 0; g < first; g++) {
                steamiNextGlyph(from);
            }
            const char* to = from;
            for (int32_t g = first; g < last; g++) {
                steamiNextGlyph(to);
            }
            size_t n = static_cast<size_t>(to - from);
            if (n > sizeof visible - 1) {
                n = sizeof visible - 1;
            }
            memcpy(visible, from, n);
            visible[n] = '\0';
            SteamiDisplay::text(visible, static_cast<int16_t>(x + first * adv),
                                static_cast<int16_t>(y), c, 1);
        }
        b->showRows(static_cast<int16_t>(y), static_cast<int16_t>(th));
        if (i < frames) {
            steamiSleepMs(delayMs);
        }
    }
}

void SteamiScreen::scroll(const char* s, SteamiRgb c) {
    scroll(s, 80, c);
}

#ifndef STEAMI_TARGET_CODAL
void SteamiScreen::scroll(const String& s, uint16_t delayMs, SteamiRgb c) {
    scroll(s.c_str(), delayMs, c);
}

void SteamiScreen::scroll(const String& s, SteamiRgb c) {
    scroll(s.c_str(), 80, c);
}
#endif

void SteamiScreen::title(const char* s, SteamiRgb c) {
    text(s, SteamiAt::N, c, 1);
}

bool SteamiScreen::linesFit(const char* const* lines, int32_t count, int32_t y) {
    Run t{nullptr, 0, y, Ink::TEXT, k()};
    for (int32_t i = 0; i < count; i++, t.y += u(STEAMI_SUBTITLE_PITCH)) {
        t.s = lines[i];
        t.glyphs = glyphCount(t.s);
        t.face = faceFor(t.s, Ink::TEXT, t.f);
        if (inkRows(t.s, t.glyphs, Ink::TEXT, t.face) != 0 && fitGlyphs(t) != t.glyphs) {
            return false;
        }
    }
    return true;
}

void SteamiScreen::subtitle(const char* l1, const char* l2, const char* l3, SteamiRgb c) {
    if (!widgetCanDraw() || l1 == nullptr) {
        return;
    }
    const char* const lines[3] = {l1, l2, l3};
    int32_t count = 1;  // the list ends at the first nullptr
    while (count < 3 && lines[count] != nullptr) {
        count++;
    }
    int32_t widest = 0;
    for (int32_t i = 0; i < count; i++) {
        widest = larger(widest, advanceWidth(lines[i], glyphCount(lines[i]), Ink::TEXT,
                                             glyphAdvance(Ink::TEXT, k())));
    }
    const int32_t rowS = resolveY(SteamiAt::S, widest, k());
    const int32_t pitch = u(STEAMI_SUBTITLE_PITCH);
    // device.py's place, then the block rises a row at a time (B7) until every line fits, never
    // higher than its last line's top on the S row.
    const int32_t highest = rowS - (count - 1) * pitch;
    int32_t y = count == 1 ? rowS + u(STEAMI_SUBTITLE_DROP) : rowS - pitch * (count - 1) / 2;
    while (y > highest && !linesFit(lines, count, y)) {
        y--;
    }
    // Each line is cut to the longest prefix that fits and centred on centerX(), which is
    // resolve()'s x at S for the kept width.
    Run t{nullptr, 0, y, Ink::TEXT, k()};
    for (int32_t i = 0; i < count; i++, t.y += pitch) {
        t.s = lines[i];
        t.glyphs = glyphCount(t.s);
        t.face = faceFor(t.s, Ink::TEXT, t.f);
        t.glyphs = fitGlyphs(t);
        drawGlyphs(t, resolveX(SteamiAt::S, cellWidth(t, t.glyphs), t.f), c);
    }
}

void SteamiScreen::subtitle(const char* l1, SteamiRgb c) {
    subtitle(l1, nullptr, nullptr, c);
}

void SteamiScreen::subtitle(const char* l1, const char* l2, SteamiRgb c) {
    subtitle(l1, l2, nullptr, c);
}

int32_t SteamiScreen::blockHeight(uint8_t f, bool hasUnit) {
    const int32_t cell = STEAMI_CELL_HEIGHT * f;
    return hasUnit && !spleenPanel() ? cell + cell / 3 + STEAMI_CELL_HEIGHT * k() : cell;
}

void SteamiScreen::value(SteamiValue v, const char* unit, SteamiAt at, const char* label,
                         SteamiRgb c, uint8_t scale, int16_t yOffset) {
    // Formatting touches no hardware, so it comes before the auto-begin. The frame holds the
    // buffer and the run only: placeValue() counts the glyphs and puts the block,
    // drawValueParts() cuts, places and draws.
    char text[kValueSize];
    Run t{text, 0, 0, Ink::VALUE, 1};
    v.format(text, sizeof text, _decimals);
    cutValueText(text);
    if (!widgetCanDraw()) {
        return;
    }
    // From the largest f down to k (the decision "Scale"; k is 1 on 128), placeValue() refusing
    // every f with no face. A Spleen digit advances 4f, half a cell, so on a V1c the largest f is
    // half as much again: 24 px digits by default, as on the mockups. u(yOffset) is int32_t, so no
    // int16_t wraps (Review Focus 4).
    t.y = u(yOffset);
    t.edge = glyphFactor(scale, k());
    t.f = spleenPanel() ? static_cast<uint8_t>(smaller(t.edge * 3 / 2, 255)) : t.edge;
    while (!placeValue(t, at, unit)) {
        t.f--;
    }
    drawValueParts(t, c, unit, label, at);
}

void SteamiScreen::value(SteamiValue v, const char* unit, SteamiRgb c) {
    value(v, unit, SteamiAt::CENTER, nullptr, c);
}

SteamiScreen::Region SteamiScreen::valueRegion(const Run& value, SteamiAt at) {
    if (!isSide(at) && !isCorner(at)) {
        return {0, static_cast<int32_t>(width()) - 1};
    }
    // B2: the chord at the value's cell rows, so the region does not depend on the digits.
    const Region c = chord(value.y, value.y + STEAMI_CELL_HEIGHT * value.f - 1);
    if (c.width() == 0) {
        return c;
    }
    if (isCorner(at)) {
        return {c.left + k(), c.right - k()};  // B9: the corner region
    }
    const int32_t gap = u(STEAMI_VALUE_SIDE_GAP);
    return at == SteamiAt::W ? Region{c.left + k(), centerX() - gap - 1}
                             : Region{centerX() + gap + 1, c.right - k()};
}

bool SteamiScreen::placeValue(Run& value, SteamiAt at, const char* unit) {
    value.face = faceFor(value.s, Ink::VALUE, value.f);
    if (value.face == FaceId::NONE) {
        return false;  // no face at this f: value() tries the next one down, value.y untouched
    }
    const int32_t offset = value.y;
    value.glyphs = glyphCount(value.s);
    const int32_t vw = cellWidth(value, value.glyphs);
    // N, S and the corners take resolve()'s row; CENTER, W and E centre the block on centerY() +
    // u(yOffset). The margins grow with f up to the factor of a TEXT of the same scale only.
    const uint8_t edge = static_cast<uint8_t>(smaller(value.f, value.edge));
    if (at == SteamiAt::N || at == SteamiAt::S || isCorner(at)) {
        value.y = resolveY(at, vw, value.f, edge);
    } else {
        const bool hasUnit = unit != nullptr && unit[0] != '\0';
        value.y = centerY() + offset - blockHeight(value.f, hasUnit) / 2;
    }
    bool fits = false;
    if (isSide(at)) {
        // B6: "88.8" sets the f of every narrower value, so two values side by side match.
        const int32_t widest = larger(vw, valueWidth(STEAMI_VALUE_REFERENCE, value.f));
        fits = widest <= valueRegion(value, at).width();
    } else if (isCorner(at)) {
        // 5.9 "Corner anchors": resolve()'s cell [x, x + vw) at this f lies inside the region.
        const Region room = valueRegion(value, at);
        const int32_t x = resolveX(at, vw, edge);
        fits = room.width() > 0 && room.left <= x && x + vw - 1 <= room.right;
    } else {
        // The chord at the rows the value inks, less u(4); a value without ink always fits.
        fits = inkRows(value.s, value.glyphs, Ink::VALUE, value.face) == 0 ||
               vw + u(STEAMI_VALUE_FIT_MARGIN) <= inkChord(value).width();
    }
    if (fits || value.f == k()) {
        return true;
    }
    value.y = offset;
    return false;
}

void SteamiScreen::drawValueParts(Run& value, SteamiRgb c, const char* unit, const char* label,
                                  SteamiAt at) {
    // Label, value, unit: the drawing order of the decision "Label and unit of value()". A corner
    // label is centred on the value, so drawValuePart() asks fitValue() where the value goes. The
    // label's cell is one LABEL cell high (7k in 5x7, 12 in 6x12), u(4) above the value.
    Run part{label,
             glyphCount(label),
             value.y - u(STEAMI_VALUE_LABEL_GAP),
             Ink::LABEL,
             k(),
             0,
             faceFor(label, Ink::LABEL, k())};
    part.y -= cellHeight(part.face, part.f);
    drawValuePart(part, value, at);
    drawGlyphs(value, fitValue(value, at), c);
    // The last 2f rows of a Spleen value cell are empty: the unit takes f of them.
    part = {unit,
            glyphCount(unit),
            value.y + (spleenPanel() ? STEAMI_CELL_HEIGHT - 1 : STEAMI_CELL_HEIGHT) * value.f,
            Ink::TEXT,
            k(),
            0,
            faceFor(unit, Ink::TEXT, k())};
    drawValuePart(part, value, at);
}

int32_t SteamiScreen::fitValue(Run& value, SteamiAt at) {
    // Whole when it fits; at f = k cut to the longest prefix that fits the same region. A W/E or
    // corner region lies inside the ink chord of any prefix (the chord at the cell rows is never
    // wider), so fitGlyphs() keeps the longest prefix no wider than the region and hands the
    // region back unchanged.
    const bool centred = !isSide(at) && !isCorner(at);
    Region room = valueRegion(value, at);
    value.glyphs = fitGlyphs(value, &room, centred ? u(STEAMI_VALUE_FIT_MARGIN) : 0);
    const int32_t w = cellWidth(value, value.glyphs);
    if (isSide(at)) {
        return room.left + (room.width() - w) / 2;
    }
    if (isCorner(at)) {
        // Only x follows the kept prefix: the row and the region stay those of the whole text. A
        // value that fits at its f is already inside the region, so the clamp keeps it.
        const uint8_t edge = static_cast<uint8_t>(smaller(value.f, value.edge));
        return larger(room.left, smaller(resolveX(at, w, edge), room.right - w + 1));
    }
    return centerX() - w / 2;
}

void SteamiScreen::drawValuePart(Run& part, Run& value, SteamiAt at) {
    const int32_t cx = centerX();
    const int32_t gap = u(STEAMI_VALUE_SIDE_GAP);
    // At W and E the half region at the part's own inked rows: its ink chord shrunk by k, on its
    // side of centerX(); at a corner that ink chord shrunk by k; elsewhere the whole chord.
    Region room{at == SteamiAt::E ? cx + gap + 1 : 0,
                at == SteamiAt::W ? cx - gap - 1 : static_cast<int32_t>(width()) - 1};
    part.shrink = isSide(at) || isCorner(at) ? k() : 0;
    part.glyphs = fitGlyphs(part, &room);
    const int32_t w = cellWidth(part, part.glyphs);
    int32_t x = cx - w / 2;
    if (isSide(at)) {
        x = room.left + (room.width() - w) / 2;
    } else if (isCorner(at)) {
        // Centred on the value's centre, then clamped into the room of the kept prefix.
        const int32_t left = fitValue(value, at);
        const int32_t centre = left + cellWidth(value, value.glyphs) / 2;
        x = larger(room.left, smaller(centre - w / 2, room.right - w + 1));
    }
    drawGlyphs(part, x, part.ink == Ink::LABEL ? STEAMI_GRAY : STEAMI_LIGHT);
}

void SteamiScreen::bar(float v, float maxV, int16_t yOffset, SteamiRgb c) {
    if (!widgetCanDraw()) {
        return;
    }
    // W - u(40) wide, centred, its top u(20) + u(yOffset) below centerY(). int32_t rows: no
    // int16_t wrap draws the bar elsewhere (Review Focus 4).
    const int32_t w = width() - u(STEAMI_BAR_SIDE);
    const int32_t x = centerX() - w / 2;
    const int32_t top = centerY() + u(STEAMI_BAR_DROP) + u(yOffset);
    barRows(x, x + w - 1, top, STEAMI_GRID_DARK);
    // The fill over the track, lifted on the grey panel so that it stands out (spec 5.10).
    barRows(x, x + filledColumns(w, v, maxV) - 1, top, lifted(c, STEAMI_GRID_DARK));
}

void SteamiScreen::bar(float v, float maxV, SteamiRgb c) {
    bar(v, maxV, 0, c);
}

void SteamiScreen::barRows(int32_t left, int32_t right, int32_t top, SteamiRgb c) {
    const int32_t from = larger(top, 0);
    const int32_t to = smaller(top + u(STEAMI_BAR_HEIGHT), height()) - 1;
    for (int32_t y = from; y <= to; y++) {
        // The chord of a row is {0, -1} outside the disc; on the centre row it reaches column
        // width(), one past the panel.
        const Region inside = chord(y, y);
        const int32_t x0 = larger(left, inside.left);
        const int32_t x1 = smaller(right, smaller(inside.right, width() - 1));
        if (x1 >= x0) {
            rect(static_cast<int16_t>(x0), static_cast<int16_t>(y),
                 static_cast<int16_t>(x1 - x0 + 1), 1, c, true);
        }
    }
}

void SteamiScreen::face(SteamiFace f, bool compact, SteamiRgb c) {
    const size_t face = static_cast<size_t>(f);
    // An f past HEART (a cast) draws nothing, as device.py's FACES.get.
    if (!widgetCanDraw() || face >= sizeof(STEAMI_FACE_SIZES)) {
        return;
    }
    size_t first = 0;
    for (size_t i = 0; i < face; i++) {
        first += STEAMI_FACE_SIZES[i];
    }
    for (size_t i = 0; i < STEAMI_FACE_SIZES[face]; i++) {
        faceShape(STEAMI_FACE_SHAPES[first + i], compact, c);
    }
}

// device.py's _fill_triangle(): the edges are rounded down, where triangle() rounds them to the
// nearest pixel, so that the slanted bars of a face light the same pixels as in MicroPython.
void SteamiScreen::faceTriangle(FacePoint a, FacePoint b, FacePoint d, SteamiRgb c) {
    if (b.y < a.y) {
        std::swap(a, b);
    }
    if (d.y < b.y) {
        std::swap(b, d);
    }
    if (b.y < a.y) {
        std::swap(a, b);
    }
    const auto edge = [](const FacePoint& p, const FacePoint& q, int32_t y) -> int32_t {
        const int32_t dy = q.y - p.y;
        if (dy == 0) {
            return p.x;
        }
        const int32_t n = (q.x - p.x) * (y - p.y);
        return p.x + (n >= 0 ? n / dy : -((dy - 1 - n) / dy));
    };
    for (int32_t y = a.y; y <= d.y; y++) {
        const int32_t p = edge(a, d, y);
        const int32_t q = y < b.y ? edge(a, b, y) : edge(b, d, y);
        const int32_t left = p < q ? p : q;
        rect(static_cast<int16_t>(left), static_cast<int16_t>(y),
             static_cast<int16_t>((p < q ? q : p) - left + 1), 1, c, true);
    }
}

void SteamiScreen::faceShape(const uint8_t shape[6], bool compact, SteamiRgb c) {
    const int32_t unit = compact ? STEAMI_FACE_COMPACT_WIDTH : STEAMI_FACE_WIDTH;
    const int32_t cx = centerX();
    const int32_t cy = centerY() - (compact ? width() / 32 : 0);
    if (shape[5] == STEAMI_FACE_BAR) {
        const float m = static_cast<float>(width()) / static_cast<float>(unit);
        const float x0 =
            static_cast<float>(cx) + static_cast<float>(shape[0] - STEAMI_FACE_CENTER) * m;
        const float y0 =
            static_cast<float>(cy) + static_cast<float>(shape[1] - STEAMI_FACE_CENTER) * m;
        const float x1 =
            static_cast<float>(cx) + static_cast<float>(shape[2] - STEAMI_FACE_CENTER) * m;
        const float y1 =
            static_cast<float>(cy) + static_cast<float>(shape[3] - STEAMI_FACE_CENTER) * m;
        // (nx, ny) is the half width, across the bar: two triangles on the diagonal A B.
        const float w = static_cast<float>(shape[4]) * m / 2.0f /
                        sqrtf((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
        const float nx = (y0 - y1) * w;
        const float ny = (x1 - x0) * w;
        const auto px = [](float v) { return static_cast<int16_t>(lroundf(v)); };
        const FacePoint a{px(x0 + nx), px(y0 + ny)};
        const FacePoint b{px(x1 - nx), px(y1 - ny)};
        faceTriangle(a, b, {px(x0 - nx), px(y0 - ny)}, c);
        faceTriangle(a, b, {px(x1 + nx), px(y1 + ny)}, c);
        return;
    }
    // l * width() / unit to the nearest pixel.
    const int32_t w = width();
    const auto scaled = [w, unit](int32_t l) {
        const int32_t n = 2 * l * w;
        return (n < 0 ? n - unit : n + unit) / (2 * unit);
    };
    const bool hole = shape[2] < shape[3];
    const int32_t outer = scaled(hole ? shape[3] : shape[2]);
    const int32_t inner = scaled(hole ? shape[2] : shape[3]);
    arc(static_cast<int16_t>(cx + scaled(shape[0] - STEAMI_FACE_CENTER)),
        static_cast<int16_t>(cy + scaled(shape[1] - STEAMI_FACE_CENTER)),
        static_cast<int16_t>(outer), static_cast<int16_t>(shape[4] * 2 + 90),  // arc(): 0 is noon
        static_cast<int16_t>(shape[5] * 2), hole ? STEAMI_BLACK : c,
        static_cast<uint8_t>(outer - inner + 1));
}

void SteamiScreen::face(SteamiFace f, SteamiRgb c) {
    face(f, false, c);
}

void SteamiScreen::face(const uint8_t bitmap[8], bool compact, SteamiRgb c) {
    if (!widgetCanDraw() || bitmap == nullptr) {
        return;
    }
    // Cells of u(11), or u(8) when compact: device.py's W * 11 / 128 and W / 16 exactly. The grid
    // is centred, a compact one raised by half a cell (spec 5.9).
    const int32_t cell = u(compact ? STEAMI_FACE_COMPACT_CELL : STEAMI_FACE_CELL);
    const int32_t ox = centerX() - 4 * cell;
    const int32_t oy = centerY() - 4 * cell - (compact ? cell / 2 : 0);
    // One flat loop over the 64 bits, row i / 8 and column i % 8 (MSB = left): a nested row and
    // column loop around rect() takes more than the 64 B of stack of a widget.
    for (int32_t i = 0; i < 64; i++) {
        if ((bitmap[i / 8] & (0x80 >> (i % 8))) != 0) {
            rect(static_cast<int16_t>(ox + (i % 8) * cell),
                 static_cast<int16_t>(oy + (i / 8) * cell), static_cast<int16_t>(cell),
                 static_cast<int16_t>(cell), c, true);
        }
    }
}

int32_t SteamiScreen::polarX(int32_t d, int32_t deg) {
    return centerX() + steamiRoundQ14(d * steamiSinQ14(deg));  // |d| <= 32767: fits int32_t
}

int32_t SteamiScreen::polarY(int32_t d, int32_t deg) {
    return centerY() - steamiRoundQ14(d * steamiCosQ14(deg));
}

void SteamiScreen::ray(int32_t deg, int32_t from, int32_t to, SteamiRgb c) {
    strokeLine(static_cast<int16_t>(polarX(from, deg)), static_cast<int16_t>(polarY(from, deg)),
               static_cast<int16_t>(polarX(to, deg)), static_cast<int16_t>(polarY(to, deg)), k(),
               c);
}

void SteamiScreen::pointer(int32_t deg, int32_t length, int32_t halfWidth, SteamiRgb c) {
    // rnd is odd-symmetric, so the two base ends are mirror images about the centre.
    triangle(static_cast<int16_t>(polarX(length, deg)), static_cast<int16_t>(polarY(length, deg)),
             static_cast<int16_t>(polarX(halfWidth, deg + 90)),
             static_cast<int16_t>(polarY(halfWidth, deg + 90)),
             static_cast<int16_t>(polarX(halfWidth, deg - 90)),
             static_cast<int16_t>(polarY(halfWidth, deg - 90)), c, true);
}

void SteamiScreen::glyphsAt(const char* s, int32_t deg, int32_t d, SteamiRgb c) {
    // device.py's lx - tw // 2, ly - CHAR_H // 2: text() at scale 1, the panel's font (F16).
    SteamiDisplay::text(s, static_cast<int16_t>(polarX(d, deg) - textWidth(s) / 2),
                        static_cast<int16_t>(polarY(d, deg) - textHeight() / 2), c, 1);
}

void SteamiScreen::watch(uint8_t h, uint8_t m, uint8_t s, SteamiRgb c) {
    if (!widgetCanDraw()) {
        return;
    }
    // device.py's drawing order: dial, ticks, numbers, hour hand, minute hand, second hand, pivot.
    const int32_t r = radius() - u(STEAMI_WATCH_INSET);
    strokeCircle(centerX(), centerY(), static_cast<int16_t>(r), k(), STEAMI_DARK);
    for (int32_t i = 0; i < 12; i++) {
        const bool major = i % 3 == 0;  // 12, 3, 6 and 9
        ray(30 * i, r - u(major ? STEAMI_WATCH_MAJOR_TICK : STEAMI_WATCH_MINOR_TICK), r,
            major ? STEAMI_LIGHT : STEAMI_GRAY);
    }
    const int32_t numbers = r - u(STEAMI_WATCH_NUMBERS);
    glyphsAt("12", 0, numbers, STEAMI_WHITE);
    glyphsAt("3", 90, numbers, STEAMI_WHITE);
    glyphsAt("6", 180, numbers, STEAMI_WHITE);
    glyphsAt("9", 270, numbers, STEAMI_WHITE);
    // Integer angles, no clamping (spec 5.9): an out-of-range time still gives a whole degree,
    // which the trigonometry normalises. The hand lengths R / 2, 3R / 4 and R * 85 / 100 of spec
    // 5.9's watch row truncate, as device.py's int().
    pointer((h % 12) * 30 + m / 2, r / 2, u(STEAMI_PIVOT), c);
    pointer(m * 6 + s / 10, 3 * r / 4, u(STEAMI_MINUTE_HALF_WIDTH), c);
    ray(s * 6, 0, r * 85 / 100, STEAMI_GRAY);
    circle(centerX(), centerY(), static_cast<int16_t>(u(STEAMI_PIVOT)), STEAMI_GRAY, true);
}

void SteamiScreen::compass(float headingDeg, SteamiRgb c) {
    if (!widgetCanDraw()) {
        return;
    }
    // A real rose (decision 2): every element at angle a is drawn at a - h. Drawing order of spec
    // 5.9's compass row: circles, ticks, letters, north half, south half, pivot. The inner circle
    // R * 7 / 10 and the needle R * 85 / 100 of that row truncate, as device.py's int().
    const int32_t h = roundedHeading(headingDeg);
    const int32_t r = radius() - u(STEAMI_COMPASS_INSET);
    strokeCircle(centerX(), centerY(), static_cast<int16_t>(r), k(), STEAMI_DARK);
    strokeCircle(centerX(), centerY(), static_cast<int16_t>(r * 7 / 10), k(), STEAMI_DARK);
    for (int32_t i = 0; i < 8; i++) {
        ray(45 * i - h, r - u(STEAMI_COMPASS_TICK), r, i % 2 == 0 ? STEAMI_LIGHT : STEAMI_DARK);
    }
    const int32_t letters = r + u(STEAMI_COMPASS_LETTERS);
    glyphsAt("N", -h, letters, STEAMI_WHITE);
    glyphsAt("E", 90 - h, letters, STEAMI_GRAY);
    glyphsAt("S", 180 - h, letters, STEAMI_GRAY);
    glyphsAt("W", 270 - h, letters, STEAMI_GRAY);
    if (!isnan(headingDeg) && !isinf(headingDeg)) {  // a heading that points nowhere: no needle
        pointer(-h, r * 85 / 100, u(STEAMI_PIVOT), c);
        pointer(180 - h, r * 85 / 100, u(STEAMI_PIVOT), STEAMI_DARK);
    }
    circle(centerX(), centerY(), static_cast<int16_t>(u(STEAMI_PIVOT)), STEAMI_GRAY, true);
}

void SteamiScreen::gauge(float v, float minV, float maxV, SteamiRgb c, uint8_t arcWidth) {
    if (!widgetCanDraw()) {
        return;
    }
    // Spec 5.9's gauge row: outer radius radius() - u(4); the width arcWidth in physical pixels,
    // or max(5, radius() / 9). Track, fill, min label, max label: device.py's drawing order.
    const int32_t outer = radius() - u(STEAMI_GAUGE_INSET);
    const uint8_t w =
        arcWidth != 0
            ? arcWidth
            : static_cast<uint8_t>(smaller(
                  larger(STEAMI_GAUGE_MIN_WIDTH, radius() / STEAMI_GAUGE_WIDTH_DIVISOR), 255));
    gaugeArc(outer, STEAMI_GAUGE_SWEEP, STEAMI_DARK, w);
    // The fill over the track, of the same width, lifted on the grey panel (spec 5.10).
    gaugeArc(outer, gaugeSweep(v, minV, maxV), lifted(c, STEAMI_DARK), w);
    const int32_t d = larger(0, outer - w - u(STEAMI_GAUGE_LABEL_GAP));
    gaugeLabel(minV, STEAMI_GAUGE_MIN_ANGLE, d);
    gaugeLabel(maxV, STEAMI_GAUGE_MAX_ANGLE, d);
}

void SteamiScreen::gaugeArc(int32_t outer, int32_t sweep, SteamiRgb c, uint8_t w) {
    arc(centerX(), centerY(), static_cast<int16_t>(outer), STEAMI_GAUGE_START,
        static_cast<int16_t>(sweep), c, w);
}

void SteamiScreen::gaugeLabel(float v, int16_t deg, int32_t d) {
    // The frame holds the 16 B buffer and the run only: drawGaugeLabel() fits, places and draws.
    char text[16];
    integerText(v, text, sizeof text);
    Run t{text,
          glyphCount(text),
          polarY(d, deg),
          Ink::LABEL,
          k(),
          k(),
          faceFor(text, Ink::LABEL, k())};
    drawGaugeLabel(t, polarX(d, deg));
}

void SteamiScreen::drawGaugeLabel(Run& t, int32_t px) {
    // Centred on px by its cell width, then the 4a corner rule (B10): the longest prefix that fits
    // the chord at its inked rows shrunk by k (every label of at most 10 glyphs fits whole), slid
    // into that chord.
    Region room{0, static_cast<int32_t>(width()) - 1};
    t.glyphs = fitGlyphs(t, &room);
    const int32_t w = cellWidth(t, t.glyphs);
    drawGlyphs(t, larger(room.left, smaller(px - w / 2, room.right - w + 1)), STEAMI_GRAY);
}

float SteamiScreen::Series::at(size_t i) const {
    return data[(first + i) % capacity];
}

void SteamiScreen::graph(const float* data, size_t n, float minV, float maxV, SteamiRgb c) {
    // An array is a series in order; nullptr holds no value.
    graphSeries(Series{data, n, 0, data == nullptr ? 0 : n}, minV, maxV, c);
}

void SteamiScreen::graphSeries(const Series& s, float minV, float maxV, SteamiRgb c) {
    if (!widgetCanDraw()) {
        return;
    }
    // D3's order: value, labels, dashes, axes, curve. An empty series shows "--" (spec 5.9).
    graphValue(s.count == 0 ? static_cast<float>(NAN) : s.at(s.count - 1));
    graphLabel(maxV, true);
    graphLabel(minV, false);
    graphFrame();
    graphCurve(s, minV, maxV, c);
}

void SteamiScreen::graphValue(float v) {
    // text() at scale 1 as glyphsAt() draws it: at most 10 glyphs, 80 px, inside the chord at the
    // value rows on 128 and 240.
    char text[16];
    integerText(v, text, sizeof text);
    SteamiDisplay::text(text, static_cast<int16_t>(centerX() - textWidth(text) / 2),
                        static_cast<int16_t>(u(STEAMI_GRAPH_VALUE_Y)), STEAMI_WHITE, 1);
}

void SteamiScreen::graphLabel(float v, bool top) {
    // The frame holds the 16 B buffer and the run only: drawGraphLabel() places, cuts and draws.
    // The run shrinks by k at each end of its chord: the cut of D6.
    char text[16];
    integerText(v, text, sizeof text);
    Run t{text, glyphCount(text), 0, Ink::LABEL, k(), k(), faceFor(text, Ink::LABEL, k())};
    drawGraphLabel(t, top);
}

void SteamiScreen::drawGraphLabel(Run& t, bool top) {
    const uint32_t rows = inkRows(t.s, t.glyphs, t.ink, t.face);
    if (rows == 0) {
        return;  // no ink: nothing to place
    }
    // B1 by ink edges (font design 5.3): the max label's first inked row u(2) below the box top,
    // the min label's last inked row k + u(2) above the bottom axis.
    const int32_t n = replication(t.face, t.f);
    const int32_t gy = u(STEAMI_GRAPH_Y);
    const int32_t inset = u(STEAMI_GRAPH_LABEL_INSET);
    t.y = top ? gy + inset - firstRow(rows) * n
              : gy + u(STEAMI_GRAPH_HEIGHT) - k() - inset - (lastRow(rows) + 1) * n + 1;
    // x = max(chord left at the inked rows, box left + k) + u(2); the room runs to the chord's
    // right edge less k (t.shrink), so fitGlyphs() keeps the longest prefix that fits [x, right].
    Region room = rowsChord(rows, t);
    room = {larger(room.left, u(STEAMI_GRAPH_MARGIN + STEAMI_GRAPH_X_OFFSET) + k()) + inset,
            static_cast<int32_t>(width()) - 1};
    const int32_t x = room.left;
    t.glyphs = fitGlyphs(t, &room);
    drawGlyphs(t, x, STEAMI_DARK);
}

void SteamiScreen::graphFrame() {
    // The box of D3: x u(21) (not u(15) + u(6)), y u(38), w W - u(15) - u(21), h u(52).
    const int32_t gx = u(STEAMI_GRAPH_MARGIN + STEAMI_GRAPH_X_OFFSET);
    const int32_t gy = u(STEAMI_GRAPH_Y);
    const int32_t right = width() - u(STEAMI_GRAPH_MARGIN) - 1;  // gx + gw - 1
    const int32_t bottom = gy + u(STEAMI_GRAPH_HEIGHT);
    // The middle line (device.py v0.30.2): dashes of u(3) from gx + k every u(3) + u(3), the last
    // one cut at gx + gw - 1, each a k-row rect() (rule 2; strokeLine()'s brush would widen it).
    const int32_t row = gy + u(STEAMI_GRAPH_HEIGHT) / 2;
    const int32_t dash = u(STEAMI_GRAPH_DASH);
    const int32_t step = dash + u(STEAMI_GRAPH_GAP);
    for (int32_t x = gx + k(); dash > 0 && x <= right; x += step) {
        rect(static_cast<int16_t>(x), static_cast<int16_t>(row),
             static_cast<int16_t>(smaller(dash, right - x + 1)), k(), STEAMI_GRID_DARK, true);
    }
    // The axes, device.py's _sline lines: left, then bottom.
    strokeLine(static_cast<int16_t>(gx), static_cast<int16_t>(gy), static_cast<int16_t>(gx),
               static_cast<int16_t>(bottom), k(), STEAMI_DARK);
    strokeLine(static_cast<int16_t>(gx), static_cast<int16_t>(bottom), static_cast<int16_t>(right),
               static_cast<int16_t>(bottom), k(), STEAMI_DARK);
}

void SteamiScreen::graphCurve(const Series& s, float minV, float maxV, SteamiRgb c) {
    if (s.count < 2) {
        return;  // 0 or 1 point: the frame and the value only
    }
    // D4: n = count, so a partial series stretches across the box. Point i at x = gx + i * gw /
    // (n - 1) in uint64_t (the last one at gx + gw, as device.py and the mockup) and the row of
    // curveRow(); a segment joins two consecutive valid points only, so a NAN leaves a gap.
    const int32_t gx = u(STEAMI_GRAPH_MARGIN + STEAMI_GRAPH_X_OFFSET);
    const uint64_t gw = static_cast<uint64_t>(larger(0, width() - u(STEAMI_GRAPH_MARGIN) - gx));
    const uint64_t last = s.count - 1;
    int32_t px = 0;
    int32_t py = 0;
    bool previous = false;
    for (size_t i = 0; i < s.count; i++) {
        int32_t y = 0;
        const bool valid =
            curveRow(s.at(i), minV, maxV, u(STEAMI_GRAPH_Y), u(STEAMI_GRAPH_HEIGHT), &y);
        const int32_t x = gx + static_cast<int32_t>(static_cast<uint64_t>(i) * gw / last);
        if (valid && previous) {
            strokeLine(static_cast<int16_t>(px), static_cast<int16_t>(py), static_cast<int16_t>(x),
                       static_cast<int16_t>(y), k(), c);
        }
        px = x;
        py = y;
        previous = valid;
    }
}

int SteamiScreen::menu(const char* const* items, size_t n, int selected, SteamiRgb c) {
    // D7: the index wraps in int32_t (n above INT32_MAX counts as INT32_MAX) before the panel is
    // asked, so a sketch's navigation never depends on the screen (E30, E31, nullptr).
    const int32_t count = n > static_cast<size_t>(INT32_MAX) ? INT32_MAX : static_cast<int32_t>(n);
    int32_t s = count == 0 ? 0 : selected % count;
    if (s < 0) {
        s += count;
    }
    if (!widgetCanDraw() || items == nullptr || count == 0) {
        return static_cast<int>(s);
    }
    // The window keeps the selection in its middle row, clamped to the list: clamp(s - visible /
    // 2, 0, n - visible). Row i's top is u(35 + 14 i), never u(35) + i u(14).
    const int32_t visible = menuRows(n);
    const int32_t start = larger(0, smaller(s - visible / 2, count - visible));
    for (int32_t row = 0; row < visible; row++) {
        const int32_t i = start + row;
        // The selected line over the DARK bar is lifted on the grey panel (spec 5.10).
        menuRow(items[static_cast<size_t>(i)], u(STEAMI_MENU_TOP + STEAMI_MENU_PITCH * row), i == s,
                i == s ? lifted(c, STEAMI_DARK) : STEAMI_GRAY);
    }
    return static_cast<int>(s);
}

int32_t SteamiScreen::menuRows(size_t n) {
    // B3: the marker plus 10 cells, 12 TEXT cells (96 px on 128 and on 240), at the full cell rows.
    const int32_t need = STEAMI_MENU_ROW_CELLS * glyphAdvance(Ink::TEXT, k());
    int32_t rows = 0;
    for (; static_cast<size_t>(rows) < n; rows++) {
        const int32_t top = u(STEAMI_MENU_TOP + STEAMI_MENU_PITCH * rows);
        if (chord(top, top + STEAMI_CELL_HEIGHT * k() - 1).width() < need) {
            break;  // an empty chord below the circle stops it too
        }
    }
    return rows;
}

void SteamiScreen::menuRow(const char* item, int32_t top, bool marked, SteamiRgb c) {
    Run t{item, glyphCount(item), top, Ink::TEXT, k(), 0, faceFor(item, Ink::TEXT, k())};
    Region room{0, static_cast<int32_t>(width()) - 1};
    if (marked) {
        menuBar(top);
        room.left = menuMarker(t, c);  // the selected item starts after the marker
    }
    // D10: the longest prefix whose width plus u(2) fits the room at its inked rows, centred, or
    // after the marker when centring would overlap it.
    t.glyphs = fitGlyphs(t, &room, u(STEAMI_MENU_ITEM_PAD));
    const int32_t w = cellWidth(t, t.glyphs);
    drawGlyphs(t, larger(centerX() - w / 2, room.left), c);
}

void SteamiScreen::menuBar(int32_t top) {
    // D8: u(14) rows from top - u(2), each cut to its own chord shrunk by k at each end (spec 5.9:
    // "its ends follow the circle"); the chord of the centre row reaches column width().
    const int32_t first = top - u(STEAMI_MENU_BAR_RISE);
    const int32_t to = smaller(first + u(STEAMI_MENU_PITCH), height()) - 1;
    for (int32_t y = larger(first, 0); y <= to; y++) {
        const Region inside = chord(y, y);
        const int32_t x0 = inside.left + k();
        const int32_t x1 = smaller(inside.right - k(), width() - 1);
        if (x1 >= x0) {
            rect(static_cast<int16_t>(x0), static_cast<int16_t>(y),
                 static_cast<int16_t>(x1 - x0 + 1), 1, STEAMI_DARK, true);
        }
    }
}

int32_t SteamiScreen::menuMarker(const Run& item, SteamiRgb c) {
    // A TEXT run's face does not depend on its text, so the marker takes the item's (D9); "> " is
    // ASCII, one glyph a byte.
    const Run m{STEAMI_MENU_MARKER, sizeof(STEAMI_MENU_MARKER) - 1, item.y, Ink::TEXT, item.f, 0,
                item.face};
    // u(2) right of the chord's left edge at the item's inked rows, or at the marker's own when
    // the item inks none (nullptr, "").
    uint32_t rows = inkRows(item.s, item.glyphs, Ink::TEXT, item.face);
    if (rows == 0) {
        rows = inkRows(m.s, m.glyphs, Ink::TEXT, m.face);
    }
    const int32_t x = rowsChord(rows, m).left + u(STEAMI_MENU_MARKER_INSET);
    drawGlyphs(m, x, c);
    return x + cellWidth(m, m.glyphs);
}
