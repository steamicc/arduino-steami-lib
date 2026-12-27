// SPDX-License-Identifier: GPL-3.0-or-later

// SteamiMicrophone on CODAL: the shared driver, the calibration of the board, the time of CODAL and
// several fibers. The class itself is tested in tests/native/test_steami_microphone.

#include <EventModel.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiMicrophone.h>
#include <math.h>
#include <unity.h>

#include <memory>

#include "FakeCodal.h"
#include "FakeDaplinkBridge.h"
#include "FakeFibers.h"
#include "FakeTone.h"
#include "steami_fake_chips.h"

using codal::EventModel;
using codal::fakeTimer;

static std::unique_ptr<codal::STeaMi> steami;
static FakeDaplinkBridge firmware;
static EventModel bus;
static Tone tone;

void setUp() {
    Steami.end();
    Steami.setLogger([](const char*) {});
    fakeTimer = codal::FakeTimer();
    firmware = FakeDaplinkBridge();
    if (!steami) {
        steami = std::make_unique<codal::STeaMi>();
    }
    steami->i2cInt = codal::STM32I2C();
    steami->i2cInt.attachDevice(DAPLINK_BRIDGE_DEFAULT_ADDR, &firmware);
    firmware.store(R"({"rev":131})");
    bus = EventModel();
    EventModel::defaultEventBus = &bus;
    fakePdmSource() = FakePdmSource();
    fakePdmSource().present = true;
    tone = Tone();
    bus.listen(1000, 1, &tone, &Tone::onMillisecond, 0);
    codal::system_timer_event_every(1, 1000, 1);
}
void tearDown() {}

void test_the_first_reading_waits_for_a_window() {
    SteamiMicrophone microphone;
    const float level = microphone.read();
    TEST_ASSERT_FALSE(isnan(level));
    TEST_ASSERT_TRUE(microphone.isAvailable());
    TEST_ASSERT_EQUAL_STRING("IMP34DT05", microphone.chip());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, steamiImp34dt05()->levelDbSpl(), level);
}

void test_the_calibration_of_the_board() {
    SteamiMicrophone microphone;
    const float before = microphone.read();
    Steami.end();
    firmware.store(R"({"rev":131,"mi":{"o":4.0}})");
    SteamiMicrophone calibrated;
    TEST_ASSERT_FLOAT_WITHIN(0.5f, before + 4, calibrated.read());
    TEST_ASSERT_TRUE(Steami.calibrated(SteamiChip::IMP34DT05));
}

void test_the_frequency() {
    SteamiMicrophone microphone;
    for (const double hertz : {440.0, 1000.0, 2500.0}) {
        tone.frequency = hertz;
        TEST_ASSERT_FLOAT_WITHIN(3, static_cast<float>(hertz), microphone.frequency());
    }
}

void test_no_frequency_below_the_threshold() {
    SteamiMicrophone microphone;
    const float level = microphone.read();
    TEST_ASSERT_FALSE(isnan(microphone.frequency(level - 2)));
    TEST_ASSERT_TRUE(isnan(microphone.frequency(level + 2)));
    // The offset of the object counts, as in read().
    microphone.setOffset(4);
    TEST_ASSERT_FALSE(isnan(microphone.frequency(level + 2)));
}

void test_reads_the_samples() {
    static int16_t samples[1600];
    SteamiMicrophone microphone;
    TEST_ASSERT_EQUAL(1600, microphone.readInto(samples, 1600));  // more than the buffer holds
    TEST_ASSERT_FLOAT_WITHIN(
        0.5f, static_cast<float>(20 * log10(0.1 * 2 * 5)),
        SteamiIMP34DT05::rmsToDbfs(SteamiIMP34DT05::computeRms(samples, 1600)));
    TEST_ASSERT_EQUAL(0, steamiImp34dt05()->overruns());
}

void test_without_a_microphone() {
    fakePdmSource().present = false;
    SteamiMicrophone microphone;
    TEST_ASSERT_TRUE(isnan(microphone.read()));
    TEST_ASSERT_TRUE(isnan(microphone.frequency()));
    TEST_ASSERT_EQUAL_STRING("no answer", microphone.error());
    fakePdmSource().present = true;
    TEST_ASSERT_TRUE(microphone.begin());
}

// The first fiber sleeps while the microphone starts: the second one must not start it again.
void test_two_fibers_start_it_once() {
    bool begun[2] = {};
    float levels[2] = {NAN, NAN};
    auto body = [&](int i) {
        SteamiMicrophone microphone;
        begun[i] = microphone.begin();
        levels[i] = microphone.read();
    };
    FakeFibers::run({[&] { body(0); }, [&] { body(1); }});
    TEST_ASSERT_TRUE(begun[0]);
    TEST_ASSERT_TRUE(begun[1]);
    TEST_ASSERT_FALSE(isnan(levels[0]));
    TEST_ASSERT_FALSE(isnan(levels[1]));
    TEST_ASSERT_EQUAL(1, fakePdmSource().begins);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_the_first_reading_waits_for_a_window);
    RUN_TEST(test_the_calibration_of_the_board);
    RUN_TEST(test_the_frequency);
    RUN_TEST(test_no_frequency_below_the_threshold);
    RUN_TEST(test_reads_the_samples);
    RUN_TEST(test_without_a_microphone);
    RUN_TEST(test_two_fibers_start_it_once);
    return UNITY_END();
}
