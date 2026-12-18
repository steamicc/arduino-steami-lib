// SPDX-License-Identifier: GPL-3.0-or-later
// Slider, ported from test_jacdac_slider_mock.py (micropython-steami-lib).

#include <math.h>
#include <unity.h>

#include "JacdacSlider.h"
#include "jacdac_test_bus.h"

constexpr uint32_t POTENTIOMETER = 0x1F274746;

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

static void test_position_percent() {
    const struct {
        Bytes raw;
        float percent;
    } cases[] = {{{0x00, 0x00}, 0.0f},
                 {{0xFF, 0xFF}, 100.0f},
                 {{0x00, 0x80}, 50.0f},
                 {{0x00, 0xFF}, 99.61f}};
    for (const auto& c : cases) {
        FakeJacdacLine line;
        jacdacFresh(line);
        FakeJacdacDevice fake("c0a4dacde50f2392", {POTENTIOMETER});
        fake.reg(0x101, c.raw);
        line.plug(fake);
        TEST_ASSERT_FLOAT_WITHIN(0.01f, c.percent, JacdacSlider().position());
    }
}

static void test_missing_slider() {
    FakeJacdacLine line;
    jacdacFresh(line);
    TEST_ASSERT_TRUE(isnan(JacdacSlider().position()));
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Slider: not on the Jacdac bus (J01)\n",
                             jacdacLogged().c_str());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_position_percent);
    RUN_TEST(test_missing_slider);
    return UNITY_END();
}
