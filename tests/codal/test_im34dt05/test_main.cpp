// SPDX-License-Identifier: GPL-3.0-or-later

// The CODAL side of the microphone: the time, the events and the memory of the frequency. The
// driver itself is tested in tests/native/test_im34dt05, and what every sensor shares
// (SteamiSampler) in test_bme280.

#include <SteamiEvents.h>
#include <SteamiIMP34DT05.h>
#include <SteamiPdmSai.h>
#include <math.h>
#include <unity.h>

#include <memory>

#include "FakePdmSource.h"

using codal::EventModel;
using codal::fakeTimer;

static EventModel bus;
static std::unique_ptr<SteamiIMP34DT05> mic;

// A tone as the microphone gives it, in slot 0: a sigma-delta modulator of the second order. One
// block each millisecond, as the interrupt of the DMA.
struct Tone {
    double amplitude = 0.1;  // of the full scale
    double frequency = 1000;
    bool flat = false;    // a data line that nothing drives
    bool silent = false;  // the DMA does not send anything

    void onMillisecond(codal::Event) {
        uint8_t block[IMP34DT05_SAI_BYTES_PER_BLOCK] = {};
        for (int i = 0; !flat && i < IMP34DT05_PDM_BYTES_PER_BLOCK * 8; i++) {
            const double x = amplitude * sin(2 * M_PI * frequency * bit++ / IMP34DT05_PDM_CLOCK_HZ);
            first += x - feedback;
            second += first - feedback;
            feedback = second >= 0 ? 1 : -1;
            if (second >= 0) {
                block[i / 8 * IMP34DT05_SAI_SLOTS] |= static_cast<uint8_t>(0x80 >> (i % 8));
            }
        }
        if (!silent) {
            fakePdmSource().feed(block, sizeof(block));
        }
    }

   private:
    double first = 0, second = 0, feedback = 0;
    uint32_t bit = 0;
};
static Tone tone;

void setUp() {
    mic.reset();
    fakeTimer = codal::FakeTimer();
    bus = EventModel();
    EventModel::defaultEventBus = &bus;
    fakePdmSource() = FakePdmSource();
    fakePdmSource().present = true;
    tone = Tone();
    bus.listen(1000, 1, &tone, &Tone::onMillisecond, 0);
    codal::system_timer_event_every(1, 1000, 1);
    mic = std::make_unique<SteamiIMP34DT05>();
}
void tearDown() {
    mic.reset();
}

// Level of a sine: 20 log10(amplitude), plus the gain of the volume.
static float expectedDbfs(double amplitude) {
    return static_cast<float>(20 * log10(amplitude * 2 * IMP34DT05_VOLUME_DEFAULT));
}

void test_the_level_follows_the_sound() {
    tone.amplitude = 0.05;
    TEST_ASSERT_TRUE(mic->begin());
    TEST_ASSERT_TRUE(mic->isRunning());
    codal::fiber_sleep(210);
    TEST_ASSERT_FLOAT_WITHIN(0.5f, expectedDbfs(0.05), mic->levelDbfs());
    tone.amplitude = 0.005;
    codal::fiber_sleep(210);
    TEST_ASSERT_FLOAT_WITHIN(0.5f, expectedDbfs(0.005), mic->levelDbfs());
}

void test_without_a_source() {
    fakePdmSource().present = false;
    TEST_ASSERT_FALSE(mic->begin());
    TEST_ASSERT_FALSE(mic->isRunning());
}

void test_a_flat_line_releases_the_source() {
    tone.flat = true;
    TEST_ASSERT_FALSE(mic->begin());
    TEST_ASSERT_FALSE(fakePdmSource().begun());
}

void test_no_block_ends_in_a_timeout() {
    tone.silent = true;
    TEST_ASSERT_FALSE(mic->begin());
    TEST_ASSERT_FALSE(fakePdmSource().begun());
    TEST_ASSERT_UINT32_WITHIN(5, IMP34DT05_START_TIMEOUT_MS, static_cast<uint32_t>(fakeTimer.now));
}

void test_reads_the_samples() {
    int16_t samples[IMP34DT05_SAMPLES_PER_BLOCK * 10];
    TEST_ASSERT_TRUE(mic->begin());
    mic->clear();
    codal::fiber_sleep(10);
    TEST_ASSERT_EQUAL(160, mic->available());
    TEST_ASSERT_EQUAL(160, mic->read(samples, 160));
    TEST_ASSERT_EQUAL(0, mic->overruns());
    codal::fiber_sleep(74);  // 10 ms more than the buffer
    TEST_ASSERT_EQUAL(160, mic->overruns());
}

void test_alive_while_the_blocks_come() {
    TEST_ASSERT_TRUE(mic->begin());
    codal::fiber_sleep(100);
    TEST_ASSERT_TRUE(mic->isAlive());
    tone.silent = true;
    codal::fiber_sleep(60);
    TEST_ASSERT_FALSE(mic->isAlive());
}

void test_sends_an_event_per_period() {
    tone.amplitude = 0.05;
    TEST_ASSERT_TRUE(mic->begin());
    TEST_ASSERT_EQUAL(DEVICE_OK, mic->startEvents(200));
    TEST_ASSERT_FLOAT_IS_NAN(mic->last().dbfs);
    codal::fiber_sleep(650);
    TEST_ASSERT_EQUAL(3, bus.count(DEVICE_ID_SYSTEM_MICROPHONE));
    TEST_ASSERT_FLOAT_WITHIN(0.5f, expectedDbfs(0.05), mic->last().dbfs);
    TEST_ASSERT_GREATER_THAN(0, mic->last().peak);
    TEST_ASSERT_TRUE(mic->levelReady());  // the events do not take the window of the program
}

void test_no_event_before_the_first_window() {
    TEST_ASSERT_TRUE(mic->begin());
    mic->setLevelWindowMs(500);
    mic->startEvents(200);
    codal::fiber_sleep(450);
    TEST_ASSERT_EQUAL(0, bus.count(DEVICE_ID_SYSTEM_MICROPHONE));
    codal::fiber_sleep(200);
    TEST_ASSERT_EQUAL(1, bus.count(DEVICE_ID_SYSTEM_MICROPHONE));
}

void test_a_stopped_microphone_sends_nothing_and_keeps_the_last_level() {
    TEST_ASSERT_TRUE(mic->begin());
    mic->startEvents(200);
    codal::fiber_sleep(250);
    const float level = mic->last().dbfs;
    mic->powerOff();
    codal::fiber_sleep(1000);
    TEST_ASSERT_EQUAL(1, bus.count(DEVICE_ID_SYSTEM_MICROPHONE));
    TEST_ASSERT_EQUAL_FLOAT(level, mic->last().dbfs);
    mic->powerOn();
    codal::fiber_sleep(500);
    TEST_ASSERT_GREATER_THAN(1, bus.count(DEVICE_ID_SYSTEM_MICROPHONE));
}

void test_the_frequency() {
    tone.frequency = 2500;
    TEST_ASSERT_TRUE(mic->begin());
    TEST_ASSERT_FLOAT_WITHIN(3, 2500, mic->dominantFrequencyHz());
    mic->powerOff();
    TEST_ASSERT_FLOAT_IS_NAN(mic->dominantFrequencyHz());
}

void test_the_frequency_of_given_samples() {
    int16_t samples[256];
    for (int i = 0; i < 256; i++) {
        samples[i] = static_cast<int16_t>(8000 * sin(2 * M_PI * 440 * i / 16000));
    }
    TEST_ASSERT_FLOAT_WITHIN(3, 440,
                             SteamiIMP34DT05::computeDominantFrequency(samples, 256, 16000));
    TEST_ASSERT_FLOAT_IS_NAN(SteamiIMP34DT05::computeDominantFrequency(samples, 100, 16000));
}

// The capture has nothing to drive on the computer.
void test_no_sai_off_the_board() {
    TEST_ASSERT_FALSE(SteamiPdmSai::supported());
    TEST_ASSERT_FALSE(SteamiPdmSai::begin([](const uint8_t*, size_t) {}));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_the_level_follows_the_sound);
    RUN_TEST(test_without_a_source);
    RUN_TEST(test_a_flat_line_releases_the_source);
    RUN_TEST(test_no_block_ends_in_a_timeout);
    RUN_TEST(test_reads_the_samples);
    RUN_TEST(test_alive_while_the_blocks_come);
    RUN_TEST(test_sends_an_event_per_period);
    RUN_TEST(test_no_event_before_the_first_window);
    RUN_TEST(test_a_stopped_microphone_sends_nothing_and_keeps_the_last_level);
    RUN_TEST(test_the_frequency);
    RUN_TEST(test_the_frequency_of_given_samples);
    RUN_TEST(test_no_sai_off_the_board);
    return UNITY_END();
}
