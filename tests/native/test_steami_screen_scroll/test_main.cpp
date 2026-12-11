// SPDX-License-Identifier: GPL-3.0-or-later
//
// SteamiScreen::scroll(): the twin of MicroPython's Screen.scroll(). Same frame count, same step
// (2 px), same band, same pauses, on the 128 px grey and the 240 px colour panel.

#include <Arduino.h>
#include <WString.h>
#include <Wire.h>
#include <stdint.h>
#include <string.h>
#include <unity.h>

#include <string>
#include <vector>

#include "SteamiBoard.h"
#include "SteamiMemoryBackend.h"
#include "SteamiRgb.h"
#include "SteamiScreen.h"

static SteamiBoard board(Wire, SteamiBoardPins::steami());

void setUp(void) {
    Wire = TwoWire();
    board.end();
    board.setLogger(nullptr);
}
void tearDown(void) {
    board.end();
}

namespace {

struct Panel {
    int16_t size;
    bool color;
    int16_t bandY;  // the rows of the vertical middle
    int16_t bandH;
};

const Panel kGrey128{128, false, 60, 8};
const Panel kColor240{240, true, 112, 16};

/// Frames of a scroll of n characters on a panel `w` px wide: ceil((w + 8 n) / 2).
int frameCount(int w, int n) {
    return (w + 8 * n + 1) / 2;
}

/// Runs check on a fresh board with a cleared memory panel and its counters at zero.
template <typename Check>
void onPanel(const Panel& p, Check check) {
    board.end();
    SteamiMemoryBackend mem(p.size, p.size, p.color);
    board.setDisplayBackend(mem);
    SteamiScreen s(board);
    s.clear();
    mem.clearCounters();
    millisClock() = 1000;
    check(mem, s);
    TEST_ASSERT_EQUAL_UINT32(0, mem.outOfBounds());
    TEST_ASSERT_EQUAL_UINT32(0, mem.outsideCircle());
    board.end();
}

/// The rows of the band, row by row.
std::vector<uint16_t> bandOf(const SteamiMemoryBackend& mem, const Panel& p) {
    std::vector<uint16_t> out;
    for (int16_t y = p.bandY; y < p.bandY + p.bandH; y++) {
        for (int16_t x = 0; x < p.size; x++) {
            out.push_back(mem.at(x, y));
        }
    }
    return out;
}

size_t inkIn(const std::vector<uint16_t>& band) {
    size_t n = 0;
    for (uint16_t v : band) {
        n += (v != 0) ? 1 : 0;
    }
    return n;
}

}  // namespace

static void test_frames_and_step_on_both_panels(void) {
    for (const Panel& p : {kGrey128, kColor240}) {
        for (const char* text : {"A", "Hi", "STeaMi!", "Hello STeaMi, this text scrolls"}) {
            onPanel(p, [&](SteamiMemoryBackend& mem, SteamiScreen& s) {
                std::vector<std::vector<uint16_t>> frames;
                mem.onFlush = [&]() { frames.push_back(bandOf(mem, p)); };
                s.scroll(text);
                const int n = static_cast<int>(strlen(text));
                TEST_ASSERT_EQUAL_size_t(static_cast<size_t>(frameCount(p.size, n)), frames.size());
                // 2 px per frame: column x of a frame is column x + 2 of the previous one
                for (size_t i = 1; i < frames.size(); i++) {
                    for (int16_t row = 0; row < p.bandH; row++) {
                        for (int16_t x = 0; x + 2 < p.size; x++) {
                            const size_t at = static_cast<size_t>(row) * p.size + x;
                            TEST_ASSERT_EQUAL_UINT16(frames[i - 1][at + 2], frames[i][at]);
                        }
                    }
                }
                // the right edge is where the text comes in: frame 1 has nothing left of w - 2
                for (int16_t row = 0; row < p.bandH; row++) {
                    for (int16_t x = 0; x < p.size - 2; x++) {
                        TEST_ASSERT_EQUAL_UINT16(0,
                                                 frames[0][static_cast<size_t>(row) * p.size + x]);
                    }
                }
            });
        }
    }
}

static void test_frame_count_is_ceil_of_width_plus_8n_over_2(void) {
    onPanel(kGrey128, [](SteamiMemoryBackend& mem, SteamiScreen& s) {
        s.scroll("Hi");
        TEST_ASSERT_EQUAL_size_t(72, mem.rowFlushes().size());  // (128 + 16) / 2
    });
    onPanel(kColor240, [](SteamiMemoryBackend& mem, SteamiScreen& s) {
        s.scroll("Hello");
        TEST_ASSERT_EQUAL_size_t(140, mem.rowFlushes().size());  // (240 + 40) / 2
    });
    onPanel(kGrey128, [](SteamiMemoryBackend& mem, SteamiScreen& s) {
        s.scroll("abc");  // (128 + 24) / 2 = 76
        TEST_ASSERT_EQUAL_size_t(76, mem.rowFlushes().size());
    });
}

static void test_only_the_band_rows_are_sent(void) {
    for (const Panel& p : {kGrey128, kColor240}) {
        onPanel(p, [&](SteamiMemoryBackend& mem, SteamiScreen& s) {
            s.scroll("Hi");
            TEST_ASSERT_EQUAL_UINT32(0, mem.showCalls());
            TEST_ASSERT_TRUE(mem.rowFlushes().size() > 0);
            for (const auto& f : mem.rowFlushes()) {
                TEST_ASSERT_EQUAL_INT16(p.bandY, f.first);
                TEST_ASSERT_EQUAL_INT16(p.bandH, f.second);
            }
        });
    }
}

static void test_without_partial_flush_the_whole_frame_is_sent(void) {
    for (const Panel& p : {kGrey128, kColor240}) {
        onPanel(p, [&](SteamiMemoryBackend& mem, SteamiScreen& s) {
            mem.setPartialFlush(false);
            s.scroll("Hi");
            TEST_ASSERT_EQUAL_size_t(0, mem.rowFlushes().size());
            TEST_ASSERT_EQUAL_UINT32(static_cast<uint32_t>(frameCount(p.size, 2)), mem.showCalls());
        });
    }
}

static void test_the_rest_of_the_screen_is_kept_and_the_band_ends_black(void) {
    for (const Panel& p : {kGrey128, kColor240}) {
        onPanel(p, [&](SteamiMemoryBackend& mem, SteamiScreen& s) {
            // marks above and below the band, a mark inside the band that must be erased
            s.rect(50, p.bandY - 6, 20, 3, STEAMI_WHITE, true);
            s.rect(50, p.bandY + p.bandH + 3, 20, 3, STEAMI_WHITE, true);
            s.rect(60, p.bandY + 1, 4, 2, STEAMI_WHITE, true);
            const std::vector<uint16_t> before = mem.pixels();
            s.scroll("Hello");
            const std::vector<uint16_t>& after = mem.pixels();
            for (int16_t y = 0; y < p.size; y++) {
                const bool inBand = y >= p.bandY && y < p.bandY + p.bandH;
                for (int16_t x = 0; x < p.size; x++) {
                    const size_t i = static_cast<size_t>(y) * p.size + x;
                    if (inBand) {
                        TEST_ASSERT_EQUAL_UINT16(0, after[i]);
                    } else {
                        TEST_ASSERT_EQUAL_UINT16(before[i], after[i]);
                    }
                }
            }
        });
    }
}

static void test_band_is_cleared_at_each_frame_and_text_stays_in_band(void) {
    for (const Panel& p : {kGrey128, kColor240}) {
        onPanel(p, [&](SteamiMemoryBackend& mem, SteamiScreen& s) {
            s.rect(0, p.bandY, p.size, p.bandH, STEAMI_WHITE, true);  // all white to begin with
            mem.onFlush = [&]() {
                // a white block left over from before would show in the first frame
                size_t ink = inkIn(bandOf(mem, p));
                TEST_ASSERT_TRUE(ink < static_cast<size_t>(p.size) * p.bandH / 2);
            };
            s.scroll("I");
        });
    }
}

// Reference of a frame: the whole text drawn at x with text() on a cleared band.
static std::vector<uint16_t> referenceFrame(SteamiMemoryBackend& mem, SteamiScreen& s,
                                            const Panel& p, const char* text, int x) {
    s.rect(0, p.bandY, p.size, p.bandH, STEAMI_BLACK, true);
    s.text(text, static_cast<int16_t>(x), p.bandY, STEAMI_WHITE, 1);
    return bandOf(mem, p);
}

static void test_each_frame_matches_the_whole_text_drawn_at_its_x(void) {
    const std::string longText =
        "Hello STeaMi, this text scrolls across the screen: it is long enough to leave most of "
        "its characters off the panel at any time, and it ends with accents: \xC3\xA9\xC3\xA8 end";
    for (const Panel& p : {kGrey128, kColor240}) {
        for (const std::string& text : {std::string("Hi"), std::string("STeaMi!"), longText}) {
            onPanel(p, [&](SteamiMemoryBackend& mem, SteamiScreen& s) {
                std::vector<std::vector<uint16_t>> frames;
                mem.onFlush = [&]() { frames.push_back(bandOf(mem, p)); };
                s.scroll(text.c_str());
                mem.onFlush = nullptr;
                // glyphs, not bytes: the accents are one cell each
                size_t glyphs = 0;
                for (unsigned char c : text) {
                    glyphs += ((c & 0xC0) != 0x80) ? 1 : 0;
                }
                TEST_ASSERT_EQUAL_size_t(static_cast<size_t>(frameCount(p.size, glyphs)),
                                         frames.size());
                const size_t stride = text.size() > 100 ? 5 : 1;
                for (size_t i = 0; i < frames.size(); i += stride) {
                    const int x = p.size - static_cast<int>(i + 1) * 2;
                    const std::vector<uint16_t> ref = referenceFrame(mem, s, p, text.c_str(), x);
                    TEST_ASSERT_TRUE_MESSAGE(ref == frames[i], "frame differs from text() at x");
                }
            });
        }
    }
}

static void test_the_last_frame_is_empty_and_the_first_starts_at_the_right_edge(void) {
    for (const Panel& p : {kGrey128, kColor240}) {
        onPanel(p, [&](SteamiMemoryBackend& mem, SteamiScreen& s) {
            std::vector<size_t> inks;
            mem.onFlush = [&]() { inks.push_back(inkIn(bandOf(mem, p))); };
            s.scroll("Hi");
            TEST_ASSERT_EQUAL_size_t(0, inks.back());
            TEST_ASSERT_TRUE(inks[inks.size() - 2] > 0 || inks.size() > 2);
            TEST_ASSERT_EQUAL_size_t(0, inkIn(bandOf(mem, p)));
        });
    }
}

static void test_empty_text_returns_at_once_and_draws_nothing(void) {
    for (const Panel& p : {kGrey128, kColor240}) {
        onPanel(p, [&](SteamiMemoryBackend& mem, SteamiScreen& s) {
            s.rect(10, p.bandY, 30, p.bandH, STEAMI_WHITE, true);
            const std::vector<uint16_t> before = mem.pixels();
            mem.clearCounters();
            s.scroll("");
            s.scroll(static_cast<const char*>(nullptr));
            s.scroll(String(""));
            TEST_ASSERT_EQUAL_UINT32(1000, millis());
            TEST_ASSERT_EQUAL_UINT32(0, mem.showCalls());
            TEST_ASSERT_EQUAL_size_t(0, mem.rowFlushes().size());
            TEST_ASSERT_EQUAL_UINT32(0, mem.fillRectCalls());
            TEST_ASSERT_TRUE(before == mem.pixels());
        });
    }
}

static void test_default_delay_is_80_ms_between_frames_and_none_after_the_last(void) {
    onPanel(kGrey128, [](SteamiMemoryBackend& mem, SteamiScreen& s) {
        std::vector<uint32_t> at;
        mem.onFlush = [&]() { at.push_back(millis()); };
        s.scroll("Hi");
        TEST_ASSERT_EQUAL_size_t(72, at.size());
        for (size_t i = 1; i < at.size(); i++) {
            TEST_ASSERT_EQUAL_UINT32(80, at[i] - at[i - 1]);
        }
        // no pause after the last frame: the call returns at the time of its last flush
        TEST_ASSERT_EQUAL_UINT32(at.back(), millis());
        TEST_ASSERT_EQUAL_UINT32(1000 + 71 * 80, millis());
    });
}

static void test_delay_argument_is_honoured(void) {
    for (uint16_t d : {0, 1, 30, 500}) {
        onPanel(kColor240, [d](SteamiMemoryBackend& mem, SteamiScreen& s) {
            std::vector<uint32_t> at;
            mem.onFlush = [&]() { at.push_back(millis()); };
            s.scroll("Hello", d);
            TEST_ASSERT_EQUAL_size_t(140, at.size());
            for (size_t i = 1; i < at.size(); i++) {
                TEST_ASSERT_EQUAL_UINT32(d, at[i] - at[i - 1]);
            }
            TEST_ASSERT_EQUAL_UINT32(1000u + 139u * d, millis());
        });
    }
}

static void test_default_colour_is_white_like_text(void) {
    for (const Panel& p : {kGrey128, kColor240}) {
        onPanel(p, [&](SteamiMemoryBackend& mem, SteamiScreen& s) {
            bool seen = false;
            mem.onFlush = [&]() {
                for (uint16_t v : bandOf(mem, p)) {
                    if (v != 0) {
                        seen = true;
                        TEST_ASSERT_EQUAL_UINT16(mem.stored(STEAMI_WHITE), v);
                    }
                }
            };
            s.scroll("Hello");
            TEST_ASSERT_TRUE(seen);
        });
    }
}

static void test_colour_overloads(void) {
    const SteamiRgb green(0, 255, 0);
    onPanel(kColor240, [&](SteamiMemoryBackend& mem, SteamiScreen& s) {
        bool seen = false;
        std::vector<uint32_t> at;
        mem.onFlush = [&]() {
            at.push_back(millis());
            for (uint16_t v : bandOf(mem, kColor240)) {
                if (v != 0) {
                    seen = true;
                    TEST_ASSERT_EQUAL_UINT16(green.rgb565(), v);
                }
            }
        };
        s.scroll("Hello", 30, green);
        TEST_ASSERT_TRUE(seen);
        TEST_ASSERT_EQUAL_UINT32(30, at[1] - at[0]);

        at.clear();
        seen = false;
        s.scroll("Hello", green);  // the colour alone keeps the default delay
        TEST_ASSERT_TRUE(seen);
        TEST_ASSERT_EQUAL_UINT32(80, at[1] - at[0]);

        at.clear();
        seen = false;
        s.scroll(String("Hello"), green);
        TEST_ASSERT_TRUE(seen);
        TEST_ASSERT_EQUAL_UINT32(80, at[1] - at[0]);

        at.clear();
        seen = false;
        s.scroll(String("Hello"), 10, green);
        TEST_ASSERT_TRUE(seen);
        TEST_ASSERT_EQUAL_UINT32(10, at[1] - at[0]);
    });
}

static void test_string_overload_scrolls_like_the_c_string(void) {
    onPanel(kGrey128, [](SteamiMemoryBackend& mem, SteamiScreen& s) {
        s.scroll(String("Hi"));
        TEST_ASSERT_EQUAL_size_t(72, mem.rowFlushes().size());
        s.scroll(String("Hi"), 5);
        TEST_ASSERT_EQUAL_size_t(144, mem.rowFlushes().size());
    });
}

static void test_without_a_screen_it_returns_at_once(void) {
    board.end();
    SteamiMemoryBackend mem(240, 240, true, false);  // begin() fails: no memory
    board.setDisplayBackend(mem);
    SteamiScreen s(board);
    millisClock() = 1000;
    s.scroll("Hello");
    TEST_ASSERT_EQUAL_UINT32(1000, millis());
    TEST_ASSERT_EQUAL_size_t(0, mem.rowFlushes().size());
    TEST_ASSERT_EQUAL_UINT32(0, mem.showCalls());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_frames_and_step_on_both_panels);
    RUN_TEST(test_frame_count_is_ceil_of_width_plus_8n_over_2);
    RUN_TEST(test_only_the_band_rows_are_sent);
    RUN_TEST(test_without_partial_flush_the_whole_frame_is_sent);
    RUN_TEST(test_the_rest_of_the_screen_is_kept_and_the_band_ends_black);
    RUN_TEST(test_band_is_cleared_at_each_frame_and_text_stays_in_band);
    RUN_TEST(test_each_frame_matches_the_whole_text_drawn_at_its_x);
    RUN_TEST(test_the_last_frame_is_empty_and_the_first_starts_at_the_right_edge);
    RUN_TEST(test_empty_text_returns_at_once_and_draws_nothing);
    RUN_TEST(test_default_delay_is_80_ms_between_frames_and_none_after_the_last);
    RUN_TEST(test_delay_argument_is_honoured);
    RUN_TEST(test_default_colour_is_white_like_text);
    RUN_TEST(test_colour_overloads);
    RUN_TEST(test_string_overload_scrolls_like_the_c_string);
    RUN_TEST(test_without_a_screen_it_returns_at_once);
    return UNITY_END();
}
