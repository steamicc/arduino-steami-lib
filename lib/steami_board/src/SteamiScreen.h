// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <SteamiTarget.h>
#include <stddef.h>
#include <stdint.h>

#include "SteamiDisplay.h"
#include "SteamiHistory.h"
#include "SteamiScreenConst.h"
#include "SteamiValue.h"

#ifndef STEAMI_TARGET_CODAL
#include <WString.h>
#endif

/// Where a widget sits on the round screen: the eight compass points and the centre.
enum class SteamiAt : uint8_t { N, NE, E, SE, S, SW, W, NW, CENTER };

/// The faces and the signs of face(): LOVE has heart eyes, HEART is a heart, YES a check mark, NO a
/// cross.
enum class SteamiFace : uint8_t {
    HAPPY,
    SAD,
    SURPRISED,
    SLEEPING,
    ANGRY,
    LOVE,
    SKULL,
    NEUTRAL,
    WINK,
    JOY,
    SILLY,
    CONFUSED,
    COOL,
    YES,
    NO,
    HEART
};

/// The layout layer over SteamiDisplay: every widget computes its place from width() in
/// integers, the same rules on the 128 px grey panel and the 240 px colour panel, and draws
/// through the inherited API only. Nothing a widget draws leaves the visible circle.
class SteamiScreen : public SteamiDisplay {
   public:
    /// Stores the address of the board only; touches no hardware.
    explicit constexpr SteamiScreen(SteamiBoard& board = Steami) noexcept
        : SteamiDisplay(board, "SteamiScreen") {}

    /// How many characters of text() at scale 1 fit across the panel: 16 on the 128 px screen, 30
    /// on the 240 px one; 0 without a screen.
    uint8_t maxChars();

    /// A length in 128-px units on this panel: v * width() / 128, truncated toward zero (u(10) is
    /// 10 on the 128 px screen, 18 on the 240 px one). The twin of MicroPython's `screen.u()`.
    int32_t u(int32_t v128);

    /// Digits after the '.' of float values, 1 by default, at most STEAMI_VALUE_MAX_DECIMALS.
    void setDecimals(uint8_t d);

    /// A title at the top of the screen, GRAY by default. A long title moves down until it fits,
    /// never lower than the row of 13 characters, and is cut there.
    void title(const char* text, SteamiRgb c = STEAMI_GRAY);

    /// One to three centred lines at the bottom of the screen, DARK by default; the list ends at
    /// the first nullptr and "" keeps its place. The block rises until every line fits, then a
    /// line that still does not fit is cut.
    void subtitle(const char* l1, const char* l2 = nullptr, const char* l3 = nullptr,
                  SteamiRgb c = STEAMI_DARK);
    void subtitle(const char* l1, SteamiRgb c);
    void subtitle(const char* l1, const char* l2, SteamiRgb c);

    /// s at a compass point or at the centre, in the glyphs of text(s, x, y, c, scale); cut to the
    /// longest part that fits inside the circle. text(s, x, y, ...) below draws in pixels and is
    /// never cut.
    void text(const char* s, SteamiAt at = SteamiAt::CENTER, SteamiRgb c = STEAMI_WHITE,
              uint8_t scale = 1);
    using SteamiDisplay::text;

    /// One line of text scrolling from right to left across the middle of the screen, like the
    /// micro:bit's display.scroll(). It blocks until the last character has left the screen. The
    /// text is drawn like text(s, x, y) at scale 1, 8 px per glyph (8x8 font on the 128 px
    /// screen, Spleen 8x16 on the 240 px one), on the rows of the vertical middle: y 60, 8 rows
    /// on 128 px, y 112, 16 rows on 240 px. It moves 2 px per frame, so a text of n glyphs takes
    /// ceil((width() + 8 n) / 2) frames, each followed by a pause of delayMs ms, except the last.
    /// c is WHITE by default, the colour of text(). The band of the line is cleared to BLACK at
    /// each frame and left BLACK on return, the rest of the screen is kept: meant for a black
    /// background. Each frame sends only the rows of the band to the panel. nullptr and "" draw
    /// nothing and return at once. The twin of MicroPython's `screen.scroll()`.
    void scroll(const char* s, uint16_t delayMs = 80, SteamiRgb c = STEAMI_WHITE);
    void scroll(const char* s, SteamiRgb c);
#ifndef STEAMI_TARGET_CODAL
    void scroll(const String& s, uint16_t delayMs = 80, SteamiRgb c = STEAMI_WHITE);
    void scroll(const String& s, SteamiRgb c);
#endif

    /// v at `at`, formatted with setDecimals() ("--" for NAN), in c; its unit below in LIGHT and
    /// its label above in small GRAY letters. By default the digits are 16 px wide on the 128 px
    /// screen and 24 px on the 240 px one. The glyphs shrink from `scale` until the value
    /// fits the circle, then a value still too wide is cut. At W and E every value no wider than
    /// "88.8" keeps the same size, so two values side by side match. yOffset moves a CENTER, W or
    /// E value down (up when negative), in pixels of the 128 px screen.
    void value(SteamiValue v, const char* unit = nullptr, SteamiAt at = SteamiAt::CENTER,
               const char* label = nullptr, SteamiRgb c = STEAMI_WHITE, uint8_t scale = 2,
               int16_t yOffset = 0);
    void value(SteamiValue v, const char* unit, SteamiRgb c);

    /// A horizontal bar below the centre: a GRID_DARK track, filled in c from the left in
    /// proportion to v / maxV (v is clamped to [0, maxV]). NAN, or a maxV not above 0, leaves it
    /// empty. yOffset moves it down (up when negative), in pixels of the 128 px screen; any part
    /// outside the circle is cut off.
    void bar(float v, float maxV = 100, int16_t yOffset = 0, SteamiRgb c = STEAMI_LIGHT);
    void bar(float v, float maxV, SteamiRgb c);

    /// A face in c, centred, in the style of the idle eyes. A compact face is 8/11 of the size and
    /// sits a little higher. The holes of SKULL are black: draw it on a black background. A value
    /// of f past HEART draws nothing.
    /// c is by default the yellow of the idle eyes (0xFFE0, as steamiShowIdleEyes()).
    void face(SteamiFace f, bool compact = false, SteamiRgb c = SteamiRgb(255, 255, 0));
    void face(SteamiFace f, SteamiRgb c);
    /// Your own 8x8 bitmap, drawn as filled squares of 11 px on the 128 px screen (8 px when
    /// compact): rows top to bottom, the most significant bit on the left. nullptr draws nothing.
    void face(const uint8_t bitmap[8], bool compact = false, SteamiRgb c = SteamiRgb(255, 255, 0));

    /// An analog watch at h:m:s: a DARK dial with 12 ticks, the numbers 12, 3, 6 and 9 in WHITE,
    /// the hour and minute hands in c, a GRAY second hand and pivot. The hour hand moves with the
    /// minutes and the minute hand with the seconds, in whole degrees. A time past its range is
    /// drawn as the angles it gives: watch(25, 0, 0) shows 1 o'clock.
    void watch(uint8_t h, uint8_t m, uint8_t s = 0, SteamiRgb c = STEAMI_LIGHT);

    /// A compass rose turned so that its N points to real north: headingDeg is the direction the
    /// top of the screen points to, in degrees clockwise from north (0 = north), rounded to a whole
    /// degree. Two DARK circles, 8 ticks, the letters N (WHITE), E, S and W (GRAY), upright; a
    /// needle whose north half in c points to N, its south half DARK; a GRAY pivot. At heading 90
    /// the N is on the left. NAN (no sensor) or an infinite heading draws the rose at 0 and the
    /// pivot, with no needle.
    void compass(float headingDeg, SteamiRgb c = STEAMI_LIGHT);

    /// A round gauge near the edge: a DARK ring of 270 degrees with its gap at the bottom, filled
    /// in c clockwise from the lower left in proportion to (v - minV) / (maxV - minV), clamped to
    /// [0, 1]: with minV above maxV, the fill grows as v falls. The integer parts of minV and maxV
    /// ("--" from 1e9) are written in small GRAY letters inside the two ends. NAN, or minV equal
    /// to maxV, leaves it empty. arcWidth is the ring's width in pixels of this panel, 0 for the
    /// default. No value and no unit: draw them with value().
    void gauge(float v, float minV = 0, float maxV = 100, SteamiRgb c = STEAMI_LIGHT,
               uint8_t arcWidth = 0);

    /// A box with the curve of the values from the oldest (left) to the newest (right), the
    /// integer part of the newest above it, minV and maxV written inside the box; a NAN leaves a
    /// gap; values outside [minV, maxV] stay on the edge. The axes and the labels are DARK, the
    /// newest value WHITE ("--" when there is none or it is NAN), the curve in c.
    template <size_t N>
    void graph(const SteamiHistory<N>& h, float minV = 0, float maxV = 100,
               SteamiRgb c = STEAMI_LIGHT) {
        graphSeries(Series{h._data, N, h.first(), h._count}, minV, maxV, c);
    }
    /// The same with the n values of an array, data[0] the oldest; nullptr draws no curve.
    void graph(const float* data, size_t n, float minV = 0, float maxV = 100,
               SteamiRgb c = STEAMI_LIGHT);

    /// A list of items, one per row, centred; the selected one in c with a "> " marker on a DARK
    /// bar whose ends follow the circle, the others GRAY; an item too wide is cut. 5 rows show on
    /// the 128 px screen and 6 on the 240 px one, scrolling with the selection. The index wraps
    /// (-1 is the last item, the number of items is the first) and is returned:
    /// `selected = screen.menu(ITEMS, selected);`. Keep the index in an int: another integer type
    /// may call the second form below. An empty list draws nothing and returns 0.
    template <size_t N>
    int menu(const char* const (&items)[N], int selected = 0, SteamiRgb c = STEAMI_WHITE) {
        return menu(items, N, selected, c);
    }
    /// The same with the n items of an array; nullptr draws nothing and still returns the index.
    int menu(const char* const* items, size_t n, int selected = 0, SteamiRgb c = STEAMI_WHITE);

   protected:  // the layout kernel of the widgets, not for the student
    /// A run of columns [left, right], inclusive; empty when right < left.
    struct Region {
        int32_t left;
        int32_t right;
        int32_t width() const;
    };

    struct Point {
        int32_t x;
        int32_t y;
    };

    /// What a string is: text (titles, units, text(s, at)), a small label, or value text, whose
    /// '.' and ':' are drawn from the middle half of their cell and advance half a cell.
    enum class Ink : uint8_t { TEXT, LABEL, VALUE };

    /// The bitmap font a run is drawn in: 8x8 and 5x7 off a Spleen panel, the Spleen faces on one.
    /// NONE inks and draws nothing.
    enum class FaceId : uint8_t { NONE, F8X8, F5X7, F6X12, F8X16, F12X24, F16X32 };

    /// The first `glyphs` glyphs of s, drawn with `ink` at factor f in `face`, the top of their
    /// cells on row y; fitGlyphs() keeps `shrink` columns free at each end of the ink chord. A
    /// widget keeps its string in one Run and hands it to the kernel by reference, which keeps the
    /// kernel calls' stack arguments few and each widget frame within 64 B (80 B for value()). The
    /// code that sets a run's text and f sets its face with faceFor().
    struct Run {
        const char* s;
        size_t glyphs;
        int32_t y;
        Ink ink;
        uint8_t f;
        uint8_t shrink = 0;
        FaceId face = FaceId::NONE;
        uint8_t edge = 0;  ///< value() only: the largest factor its margins are taken at
    };

    /// The face of the text s drawn with `ink` at factor f on this panel. Off a Spleen panel 5x7
    /// for LABEL, else 8x8. On one 6x12 for LABEL and 8x16 for TEXT at an even f (NONE at an odd
    /// f). A VALUE text made only of value glyphs (nullptr and "" included) takes 16x32 when 4
    /// divides f, else 12x24 when 3 does, else 8x16 at an even f, else NONE; any other VALUE text
    /// takes the TEXT rule. The whole of s decides, never a prefix.
    FaceId faceFor(const char* s, Ink ink, uint8_t f);

    /// How many times each font pixel of `face` is drawn at factor f: f for 8x8 and 5x7, f / 2 for
    /// 6x12 and 8x16, f / 3 for 12x24, f / 4 for 16x32, 1 for NONE.
    static uint8_t replication(FaceId face, uint8_t f);

    /// The cell height of `face` at factor f: 7f for 5x7, 12 (f / 2) for 6x12, else 8f.
    static int32_t cellHeight(FaceId face, uint8_t f);

    /// The advance of one glyph drawn with `ink` at factor f on this panel, the cell width of its
    /// face: off a Spleen panel 8f (6f for LABEL); on one 4f for TEXT and VALUE, 6 (f / 2) for
    /// LABEL. A VALUE '.' or ':' advances half of it.
    int32_t glyphAdvance(Ink ink, uint8_t f);

    /// Glyph factor and stroke width of the panel: (width() + 64) / 128, at least 1.
    uint8_t k();

    /// The columns inside the circle on every row from top to bottom: the narrower of the chords
    /// of the two end rows. Empty when either row is outside the circle.
    Region chord(int32_t top, int32_t bottom);

    /// The font rows (bit r = row r of the cell) inked by the first `glyphs` glyphs of s in `face`;
    /// 0 for NONE.
    static uint32_t inkRows(const char* s, size_t glyphs, Ink ink, FaceId face);

    /// chord() over the rows the run inks; {0, width() - 1} when it inks no row (callers treat
    /// no ink as fitting).
    Region inkChord(const Run& t);

    /// The first `glyphs` glyphs of s at `advance` each; with VALUE ink a '.' or ':' counts half.
    static int32_t advanceWidth(const char* s, size_t glyphs, Ink ink, int32_t advance);

    /// The advance of the first `glyphs` glyphs of the run: advanceWidth() at glyphAdvance().
    int32_t cellWidth(const Run& t, size_t glyphs);

    /// The advance of the whole value text s at factor f.
    int32_t valueWidth(const char* s, uint8_t f);

    /// The longest prefix of the run, in glyphs (at most t.glyphs), whose cell width plus pad fits
    /// inside its ink chord shrunk by t.shrink at each end and intersected with *room (the whole
    /// panel when room is nullptr); 0 when none fits. On return *room holds the columns of the
    /// kept prefix: its ink chord shrunk by t.shrink, intersected with the room it was given
    /// ({0, width() - 1} stands for the chord of a prefix without ink).
    size_t fitGlyphs(const Run& t, Region* room = nullptr, int32_t pad = 0);

    /// The N/S row margin for a text tw px wide at factor f: the safe margin of the circle, at
    /// least the floor of two cells plus the pad, at most the cap of 13 TEXT-face cells.
    int32_t marginNs(int32_t tw, uint8_t f);

    /// The E/W column margin at factor f: one cell plus the pad.
    int32_t marginEw(uint8_t f);

    /// The left column and the top row of a cell tw px wide and 8f high at the anchor. Two
    /// scalars, so that a widget's anchor never goes through memory. The margins are those of
    /// factor f, or of `edge` when it is given.
    int32_t resolveX(SteamiAt at, int32_t tw, uint8_t f);
    int32_t resolveY(SteamiAt at, int32_t tw, uint8_t f) { return resolveY(at, tw, f, f); }
    int32_t resolveY(SteamiAt at, int32_t tw, uint8_t f, uint8_t edge);

    /// The top-left corner of that cell: {resolveX(), resolveY()}.
    Point resolve(SteamiAt at, int32_t tw, uint8_t f) {
        return {resolveX(at, tw, f), resolveY(at, tw, f)};
    }

    /// Draws the run in its face (fewer glyphs if s ends first), its first cell's left column at
    /// x; a run whose face is NONE draws nothing. With VALUE ink a '.' or ':' is drawn from the
    /// middle half of its cell, and a 12x24 or 16x32 glyph is bold (struck again one font column
    /// to the right, inside its cell).
    void drawGlyphs(const Run& t, int32_t x, SteamiRgb c);

    /// Height of the block that value() centres at factor f: 8f, and off a Spleen panel 8f/3 + 8k
    /// more with a unit (on one the digits alone are centred, so a unit never moves them). A unit
    /// is a non-empty string, as device.py's `if unit:`.
    int32_t blockHeight(uint8_t f, bool hasUnit);

    /// The columns a value run may take at its factor and row, from the chord at its cell rows (so
    /// they do not depend on the digits; empty when those rows leave the circle): at W and E its
    /// half region, [left edge + k, centerX() - u(3)) and its mirror image; at NE, NW, SE and SW
    /// the corner region, that chord shrunk by k at each end; elsewhere the whole panel.
    Region valueRegion(const Run& value, SteamiAt at);

    /// Draws a value run whose f and top row value() chose: its label (in the LABEL face at k,
    /// GRAY, its top u(4) plus one LABEL cell above the value's), the value in c as fitValue()
    /// cuts and places it, and its unit (in the TEXT face at k, LIGHT, its top 8f below the
    /// value's, 7f on a Spleen panel). Label and unit are cut to the chord at their own inked rows:
    /// at W and E also to the half region taken at those rows, and centred in what remains; at a
    /// corner shrunk by k, centred on the value's centre, then clamped into it; elsewhere centred
    /// on centerX().
    void drawValueParts(Run& value, SteamiRgb c, const char* unit, const char* label, SteamiAt at);

    /// fg, or on the grey panel a grey STEAMI_MIN_CONTRAST levels above bg when fg is darker.
    SteamiRgb lifted(SteamiRgb fg, SteamiRgb bg);

    /// Glyphs (not bytes) of s; 0 for nullptr.
    static size_t glyphCount(const char* s);

    /// The point at distance d from the centre and angle deg (integer degrees, 0 = noon,
    /// clockwise): (centerX() + rnd(d sin deg), centerY() - rnd(d cos deg)), rnd rounding Q14 to
    /// nearest with halves away from zero (spec 5.6). Two scalars, so that a widget's point never
    /// goes through memory. |d| <= 32767.
    int32_t polarX(int32_t d, int32_t deg);
    int32_t polarY(int32_t d, int32_t deg);

    /// The values graph() draws, read in place: `count` values from index `first` of `data`, which
    /// holds `capacity` slots in a ring (a SteamiHistory) or in order (an array, first 0).
    struct Series {
        const float* data;
        size_t capacity;
        size_t first;
        size_t count;
        /// The i-th value, 0 the oldest: data[(first + i) % capacity]; i < count.
        float at(size_t i) const;
    };

   private:
    /// The entry of every widget: begins the display on first use; false when it draws nothing.
    bool widgetCanDraw();

    /// chord() over the font rows set in `rows` (bit r = row r) of the run's glyphs, each font row
    /// replication(t.face, t.f) physical rows from row t.y on; {0, width() - 1} when rows is 0.
    Region rowsChord(uint32_t rows, const Run& t);

    /// The Spleen table of a face; nullptr for NONE, F8X8 and F5X7.
    static const SteamiFontFace* spleenFace(FaceId id);

    /// True when every inked line of the block, its first line's top at row y and the next ones
    /// u(STEAMI_SUBTITLE_PITCH) lower, fits whole.
    bool linesFit(const char* const* lines, int32_t count, int32_t y);

    /// Puts the value run's block at its f: sets its face (false at once when it is NONE, value.y
    /// untouched), counts the glyphs of value.s, then sets value.y to the block's top, on
    /// resolve()'s row at N, S and the corners, elsewhere centred on centerY() + value.y (value.y
    /// holds u(yOffset) on entry; blockHeight() with a non-empty unit). Returns true when the
    /// value fits there or f is k (f = k always has a face); otherwise false, value.y back to
    /// u(yOffset). It fits when, at W and E, max(its width, the width of "88.8") fits
    /// valueRegion(); at a corner when resolve()'s cell lies inside valueRegion(); elsewhere when
    /// its width plus u(4) fits the chord at the rows it inks (a value without ink always fits).
    bool placeValue(Run& value, SteamiAt at, const char* unit);

    /// Cuts the value run placed by placeValue() to the longest prefix that fits valueRegion()
    /// (less u(4) at CENTER, N and S), whole whenever it fit there (a value is cut at f = k only),
    /// and returns the left column of what it keeps: centred in the region at W and E; at a
    /// corner resolve()'s x for the kept width, clamped into the region; elsewhere centred on
    /// centerX(). Cutting a cut run again keeps it unchanged.
    int32_t fitValue(Run& value, SteamiAt at);

    /// Cuts a label (LABEL ink, drawn GRAY) or unit (TEXT ink, drawn LIGHT) run of the value run
    /// and draws it as drawValueParts() says.
    void drawValuePart(Run& part, Run& value, SteamiAt at);

    struct FacePoint {
        int16_t x;
        int16_t y;
    };
    /// One half of a slanted bar of a face, filled with the rounding of MicroPython.
    void faceTriangle(FacePoint a, FacePoint b, FacePoint d, SteamiRgb c);
    /// One shape of STEAMI_FACE_SHAPES: a ring sector or a thick bar.
    void faceShape(const uint8_t shape[6], bool compact, SteamiRgb c);

    /// A stroke k() px wide on the ray at deg, from distance `from` to distance `to`: a tick, the
    /// second hand.
    void ray(int32_t deg, int32_t from, int32_t to, SteamiRgb c);

    /// A filled triangle in c: its tip at distance `length` on deg, its base from halfWidth on
    /// deg + 90 to halfWidth on deg - 90 (mirror images about the centre): a hand, a needle half.
    void pointer(int32_t deg, int32_t length, int32_t halfWidth, SteamiRgb c);

    /// s in text() at scale 1 (the TEXT face at k: 8x8 on 128 px, 8x16 on 240 px), its cell
    /// centred on the point at distance d and angle deg, never cut: the callers keep every cell
    /// inside the circle.
    void glyphsAt(const char* s, int32_t deg, int32_t d, SteamiRgb c);

    /// The ring of gauge(): arc() of outer radius `outer` and width w from STEAMI_GAUGE_START,
    /// `sweep` degrees long (nothing for 0); the track and the fill.
    void gaugeArc(int32_t outer, int32_t sweep, SteamiRgb c, uint8_t w);

    /// One label of gauge(): v's integer part, truncated toward zero ("--" when |v| >= 1e9, NAN
    /// included), in the LABEL face at k, its top row on the point at distance d and angle deg.
    void gaugeLabel(float v, int16_t deg, int32_t d);

    /// Draws the label run of gaugeLabel() in GRAY, centred on column px by its cell width, then
    /// cut to the longest prefix that fits the chord at its inked rows shrunk by t.shrink, and
    /// slid into that chord (the corner rule).
    void drawGaugeLabel(Run& t, int32_t px);

    /// Fills columns [left, right] of the u(STEAMI_BAR_HEIGHT) rows from row top in c, each row
    /// cut to the panel and to the chord at that row; a row with nothing left draws nothing.
    void barRows(int32_t left, int32_t right, int32_t top, SteamiRgb c);

    /// The widget behind both graph() overloads: the newest value, the max and min labels, the
    /// frame, then the curve (the spec's order: the curve paints over the labels).
    void graphSeries(const Series& s, float minV, float maxV, SteamiRgb c);

    /// The newest value's integer part ("--" for NAN or |v| >= 1e9) in text() at scale 1, WHITE,
    /// centred on centerX() at row u(31), never cut.
    void graphValue(float v);

    /// One axis label: v's integer part ("--" for NAN or |v| >= 1e9) in the LABEL face at k, the
    /// max label when top, else the min label.
    void graphLabel(float v, bool top);

    /// Draws the label run of graphLabel() in DARK inside the box: the max label's first inked row
    /// u(2) below the box top, the min label's last inked row k + u(2) above the bottom axis; its
    /// left column x = max(the chord's left edge at its inked rows, box left + k) + u(2); cut to
    /// the longest prefix that fits [x, that chord's right edge - k].
    void drawGraphLabel(Run& t, bool top);

    /// The dashed GRID_DARK middle line, dashes k rows thick, and the left and bottom axes in DARK
    /// strokes of width k.
    void graphFrame();

    /// The curve of the series in c, stroke k, from the oldest point (box left) to the newest
    /// (box left + width), the values clamped to [minV, maxV]; a NAN point is skipped, leaving a
    /// gap, and fewer than 2 points draw nothing.
    void graphCurve(const Series& s, float minV, float maxV, SteamiRgb c);

    /// The rows menu() shows of n items (D7): rows counted from the first while the chord at the
    /// row's full TEXT cell (top .. top + 8k - 1) holds STEAMI_MENU_ROW_CELLS TEXT cells, at most
    /// n. 5 on 128 px, 6 on 240 px, 0 on 96 px.
    int32_t menuRows(size_t n);

    /// One menu row, its cell top at row top, in TEXT ink at k: when marked, the bar, the marker
    /// (menuMarker()) and the item cut with a pad of u(2) to the columns after the marker, centred
    /// unless that overlaps the marker; otherwise only the item, cut with a pad of u(2) to the
    /// panel and centred. Marker and item in c.
    void menuRow(const char* item, int32_t top, bool marked, SteamiRgb c);

    /// The DARK bar of the item row top: u(14) rows from top - u(2), each scanline y filled from
    /// chord(y, y).left + k to min(chord(y, y).right - k, width() - 1), so its ends follow the
    /// circle; a scanline with nothing left draws nothing.
    void menuBar(int32_t top);

    /// Draws the marker "> " of the selected row in c, on the item run's row, u(2) right of the
    /// chord's left edge at the item's inked rows (at the marker's own when the item inks none, so
    /// that it is always placed), and returns the first column after it. Kept out of menuRow() so
    /// that each frame stays within 64 B.
    int32_t menuMarker(const Run& item, SteamiRgb c);

    uint8_t _decimals = 1;
};
