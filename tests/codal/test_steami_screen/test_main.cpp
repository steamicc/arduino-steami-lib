// SPDX-License-Identifier: GPL-3.0-or-later

// The CODAL side of SteamiScreen: the two displays of the board, and scroll(), which lets the other
// fibers run. The widgets are tested in tests/native/test_steami_screen and its two neighbours.

#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiScreen.h>
#include <unity.h>

#include <memory>

#include "FakeFibers.h"

using codal::fakeTimer;

static std::unique_ptr<codal::STeaMi> steami;

static void quiet(const char*) {}

void setUp() {
    Steami.end();
    Steami.setLogger(&quiet);
    fakeTimer = codal::FakeTimer();
    steami.reset();  // first: its end forgets the default device
    steami = std::make_unique<codal::STeaMi>();
}
void tearDown() {}

static size_t bytesSentBy(void (*action)(SteamiScreen&), SteamiScreen& screen) {
    steami->spiInt.sent.clear();
    action(screen);
    return steami->spiInt.sent.size();
}

static void drawWidgets(SteamiScreen& screen) {
    SteamiHistory<4> history;
    history.add(20);
    history.add(24);
    static const char* const items[] = {"Light", "Distance"};
    screen.clear();
    screen.title("Temperature");
    screen.value(23.5f, "C");
    screen.subtitle("BME280");
    screen.bar(50);
    screen.gauge(50);
    screen.graph(history);
    screen.compass(90);
    screen.watch(10, 8, 30);
    screen.face(SteamiFace::HAPPY);
    TEST_ASSERT_EQUAL(1, screen.menu(items, 1));
}

static void show(SteamiScreen& screen) {
    screen.show();
}

void test_a_v1c_shows_the_widgets_in_color() {
    Steami.begin(SteamiRelease::V1C);
    SteamiScreen screen;
    TEST_ASSERT_TRUE(screen.begin());
    TEST_ASSERT_EQUAL(30, screen.maxChars());
    TEST_ASSERT_EQUAL(0, bytesSentBy(&drawWidgets, screen));  // nothing before show()
    TEST_ASSERT_TRUE(bytesSentBy(&show, screen) >= 240 * 240 * 2);
}

void test_a_v1b_shows_them_in_grey() {
    Steami.begin(SteamiRelease::V1B);
    SteamiScreen screen;
    TEST_ASSERT_TRUE(screen.begin());
    TEST_ASSERT_EQUAL(16, screen.maxChars());
    drawWidgets(screen);
    const size_t sent = bytesSentBy(&show, screen);
    TEST_ASSERT_TRUE(sent >= 128 * 128 / 2);
    TEST_ASSERT_TRUE(sent < 128 * 128);
}

// "Hi" on 240 px: (240 + 2 * 8) / 2 = 128 images of 16 rows, 10 ms apart.
void test_scroll_sends_its_rows_only() {
    Steami.begin(SteamiRelease::V1C);
    SteamiScreen screen;
    screen.begin();
    const auto start = fakeTimer.now;
    const size_t sent = bytesSentBy([](SteamiScreen& s) { s.scroll("Hi", 10); }, screen);
    TEST_ASSERT_EQUAL(127 * 10, fakeTimer.now - start);
    TEST_ASSERT_TRUE(sent >= 128 * 240 * 16 * 2);
    TEST_ASSERT_TRUE(sent < 128 * 240 * 17 * 2);
}

void test_the_other_fibers_run_during_scroll() {
    Steami.begin(SteamiRelease::V1C);
    SteamiScreen screen;
    screen.begin();
    bool scrolling = true;
    int turns = 0;
    FakeFibers::run({[&] {
                         screen.scroll("Hi", 10);
                         scrolling = false;
                     },
                     [&] {
                         while (scrolling) {
                             turns++;
                             steamiSleepMs(100);
                         }
                     }});
    TEST_ASSERT_TRUE(turns >= 12);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_a_v1c_shows_the_widgets_in_color);
    RUN_TEST(test_a_v1b_shows_them_in_grey);
    RUN_TEST(test_scroll_sends_its_rows_only);
    RUN_TEST(test_the_other_fibers_run_during_scroll);
    return UNITY_END();
}
