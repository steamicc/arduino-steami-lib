// SPDX-License-Identifier: GPL-3.0-or-later

/*
 * Interactive integration tests for SteamiMicrophone on a STeaMi V1c: the hardware protocol of
 * the microphone (spec 11.4, plus the stored dB SPL offset of D4).
 *
 * **REQUIRES A HUMAN.** Each step prints a prompt to Serial @115200 and shows it, in French, on
 * the screen: a 3-2-1 countdown, then "À vous !". No LED is lit. The whole run takes about two
 * minutes, in a quiet room. These tests fail unattended: they live under tests/integration/ so
 * that `make ci` leaves them out. Run them with `make test-integration/steami_microphone` and the
 * serial monitor open. One step alone (its number is on the screen): build with
 * STEAMI_MICROPHONE_STEP set, as in
 * `PLATFORMIO_BUILD_FLAGS=-DSTEAMI_MICROPHONE_STEP=4 make test-integration/steami_microphone`.
 *
 * The steps keep the numbers of the protocol. Under Arduino the driver runs on DMA1_Channel1 at
 * NVIC priority 15, has no dropped() counter and takes no heap, so two steps do not exist here:
 * 6 (no file is written while capturing: there is no filesystem write path) and 10 (no heap
 * figure: the pull request quotes the RAM line of the compile output instead).
 *
 * 1. begin() is true, the slot is 0 or 1, begin() lasts less than 60 ms, and the DMA interrupt
 *    sits at NVIC priority 15 (IMP34DT05_DMA_IRQ_PRIORITY).
 * 2. Silence for 5 s: every read() between 30 and 50 dB SPL, no NAN, overruns() unchanged, no
 *    DMA block lost.
 * 3. Loud voice or claps for 5 s: the loudest peak() is more than 20 dB above the peaks of the
 *    silence, and levelReady() is seen for every window.
 * 4. The buzzer at 2 000, 3 000 and 4 000 Hz: frequency() within 2 % (HSI clock).
 * 5. conversionStats(): the conversion takes at most 30 % of the CPU on average.
 * 7. BLE advertising, the screen redrawn at every turn of the loop and presses on A for 10 s: no
 *    NAN, overruns() unchanged, no DMA block lost, and every press on A counted.
 * 8. powerOff() through steamiImp34dt05(): read() is NAN and does not restart the driver.
 * 9. Steami.end(), then begin() on the same object is true again and read() a number.
 * 11. The stored offset (D4): "mi": {"o": 3.0} in the config zone, Steami.end(), a new object:
 *    the mean of read() in silence moves by 3 +/- 0.5 dB. The zone is written back as it was.
 *
 * overruns() counts the samples lost because the sample buffer (64 ms) was full. A loop that
 * reads only the level never empties it, so every loop below calls clear() at each turn, as a
 * program that also records would read the samples: overruns() unchanged then means that no
 * turn of the loop left the buffer full. It says nothing about the DMA blocks themselves, so
 * steps 2, 3 and 7 also count the samples delivered to onReceive() and check them against the
 * time elapsed: 16 per millisecond, within 3 blocks (48 samples) for the two millis() readings
 * and a block still in flight. The PDM clock and millis() come from the same PLL input, so the
 * count does not drift with the HSI. A lost block shows there, an ISR late but in time does not.
 */

#include <Arduino.h>
#include <STM32duinoBLE.h>
#include <SteamiBoard.h>
#include <SteamiButtons.h>
#include <SteamiConfig.h>
#include <SteamiDaplinkBridge.h>
#include <SteamiIMP34DT05.h>
#include <SteamiMicrophone.h>
#include <SteamiScreen.h>
#include <math.h>
#include <unity.h>

#include "config_zone_backup.h"

static constexpr uint32_t BEGIN_LIMIT_US = 60000;
static constexpr uint32_t SILENCE_MS = 5000;
static constexpr uint32_t LOUD_MS = 5000;
static constexpr uint32_t SILENCE_REF_MS = 2000;  // step 3 alone: a short silence first
static constexpr float SILENCE_MIN_DB = 30.0f;
static constexpr float SILENCE_MAX_DB = 50.0f;
static constexpr float LOUD_MARGIN_DB = 20.0f;
static constexpr uint16_t kTones[3] = {2000, 3000, 4000};
static constexpr float TONE_TOLERANCE = 0.02f;
static constexpr uint32_t LOAD_MS = 500;
static constexpr uint32_t MAX_LOAD_PERMILLE = 300;  // 30 %
static constexpr uint32_t COEXIST_MS = 10000;
static constexpr uint32_t PLAIN_MS = 200;  // a turn of the step 7 loop without a screen
static constexpr uint32_t OFFSET_MEASURE_MS = 3000;
static constexpr float STORED_OFFSET_DB = 3.0f;
static constexpr float OFFSET_TOLERANCE_DB = 0.5f;
static constexpr uint32_t RESULT_MS = 2000;
static constexpr float FLOOR_DB = -120.0f;

// 0 runs every step; n runs step n only (the number shown on the screen).
#ifndef STEAMI_MICROPHONE_STEP
#define STEAMI_MICROPHONE_STEP 0
#endif
#define RUN_STEP(n, fn)                                                     \
    do {                                                                    \
        if (STEAMI_MICROPHONE_STEP == 0 || STEAMI_MICROPHONE_STEP == (n)) { \
            RUN_TEST(fn);                                                   \
        }                                                                   \
    } while (0)

// The DAPLink config zone, for step 11, on the board's internal I2C bus.
SteamiDaplinkBridge bridge(Steami.wire());
ConfigZoneBackup backup;
static bool gRestorePending = false;  // step 11 wrote the zone: tearDown() writes it back

void setUp(void) {}

void tearDown(void) {
    if (gRestorePending) {
        gRestorePending = false;
        Steami.wire();  // after a Steami.end() in the step: the bus is begun again
        if (!backup.restore(bridge)) {
            TEST_MESSAGE("The config zone could not be written back: check it with steami_config.");
        }
    }
    Steami.end();
}

// --- Numbers on Serial: the core's printf has no float support ---

// `v` with one decimal, or "nan".
static const char* fmt1(char* out, size_t size, float v) {
    if (isnan(v) || isinf(v)) {
        snprintf(out, size, "nan");
        return out;
    }
    const long tenths = lroundf(v * 10.0f);
    const long magnitude = labs(tenths);
    snprintf(out, size, "%s%ld.%ld", tenths < 0 ? "-" : "", magnitude / 10, magnitude % 10);
    return out;
}

// The peak of a window in dB below full scale, never below -120.
static float peakDb(uint16_t peak) {
    if (peak == 0) {
        return FLOOR_DB;
    }
    const float db = 20.0f * log10f(static_cast<float>(peak) / 32768.0f);
    return db < FLOOR_DB ? FLOOR_DB : db;
}

// --- Screen: the French instructions ---

static int gStep = 0;
static constexpr int kSteps = 11;

static void stepTitle(char* head, size_t size) {
    snprintf(head, size, "Épreuve %d/%d", gStep, kSteps);
}

// A still screen: the step, a word in the centre, two lines below.
static void showOnScreen(const char* word, const char* l1, const char* l2, SteamiRgb c) {
    SteamiScreen screen;
    if (!screen.begin()) {
        return;
    }
    char head[24];
    stepTitle(head, sizeof(head));
    screen.clear();
    screen.title(head);
    screen.text(word, SteamiAt::CENTER, c, 2);
    screen.subtitle(l1, l2, STEAMI_WHITE);
    screen.show();
}

// The prompt on Serial, then on the screen a 3-2-1 countdown and "À vous !".
static void prompt(const char* text, const char* l1, const char* l2) {
    TEST_MESSAGE(text);
    SteamiScreen screen;
    if (screen.begin()) {
        char head[24];
        stepTitle(head, sizeof(head));
        for (int n = 3; n >= 1; n--) {
            const uint32_t t0 = millis();
            screen.clear();
            screen.title(head);
            screen.value(n, nullptr, SteamiAt::CENTER, nullptr, STEAMI_YELLOW, 3);
            screen.subtitle(l1, l2, STEAMI_LIGHT);
            screen.show();
            while (millis() - t0 < 1000) {
                delay(10);
            }
        }
    }
    showOnScreen("À vous !", l1, l2, STEAMI_GREEN);
}

// The verdict of a step on the screen, for RESULT_MS.
static void showResult(bool good, const char* l1, const char* l2) {
    showOnScreen(good ? "OK" : "Écart", l1, l2, good ? STEAMI_GREEN : STEAMI_RED);
    delay(RESULT_MS);
}

// --- The samples delivered by the DMA interrupt ---

static volatile uint32_t gSamples = 0;

static void countSamples(const int16_t* /* samples */, size_t count) {
    gSamples = gSamples + count;
}

// The two millis() readings around a count (1 block each) and a block still in flight.
static constexpr uint32_t DELIVERY_MARGIN = 3 * IMP34DT05_SAMPLES_PER_BLOCK;

// The samples the DMA delivers in `elapsedMs`: 16 per millisecond.
static uint32_t expectedSamples(uint32_t elapsedMs) {
    return elapsedMs * (IMP34DT05_SAMPLE_RATE_16K / 1000);
}

// The samples missing from `samples` beyond the margin, 0 when no block was lost.
static uint32_t missingSamples(uint32_t samples, uint32_t elapsedMs) {
    const uint32_t expected = expectedSamples(elapsedMs);
    return samples + DELIVERY_MARGIN < expected ? expected - samples : 0;
}

// The count matches the time elapsed, within the margin both ways.
static bool deliveredAll(uint32_t samples, uint32_t elapsedMs) {
    const uint32_t expected = expectedSamples(elapsedMs);
    const uint32_t gap = samples > expected ? samples - expected : expected - samples;
    return gap <= DELIVERY_MARGIN;
}

// Prints the samples delivered over `elapsedMs` against the 16 per millisecond expected.
static void printDelivered(uint32_t samples, uint32_t elapsedMs) {
    char text[112];
    snprintf(text, sizeof(text), "%lu samples delivered in %lu ms (%lu expected, margin %lu)",
             static_cast<unsigned long>(samples), static_cast<unsigned long>(elapsedMs),
             static_cast<unsigned long>(expectedSamples(elapsedMs)),
             static_cast<unsigned long>(DELIVERY_MARGIN));
    TEST_MESSAGE(text);
}

// Fails the step when DMA blocks were lost (or samples came from nowhere).
static void assertDelivered(uint32_t samples, uint32_t elapsedMs) {
    TEST_ASSERT_UINT32_WITHIN_MESSAGE(DELIVERY_MARGIN, expectedSamples(elapsedMs), samples,
                                      "samples delivered to onReceive() against the time "
                                      "elapsed: DMA blocks lost");
}

// --- Every window of the level for a while ---

struct LevelRun {
    uint32_t windows = 0;  // windows seen through levelReady()
    uint32_t nans = 0;     // read() that gave NAN
    uint32_t numbers = 0;  // read() that gave a number
    float minDb = INFINITY;
    float maxDb = -INFINITY;
    float sumDb = 0.0f;
    float sumPeakDb = 0.0f;
    float maxPeakDb = FLOOR_DB;
    uint32_t overruns = 0;  // samples lost meanwhile
    uint32_t samples = 0;   // samples delivered meanwhile
    uint32_t elapsedMs = 0;

    float meanDb() const { return numbers > 0 ? sumDb / static_cast<float>(numbers) : NAN; }
    float meanPeakDb() const { return windows > 0 ? sumPeakDb / static_cast<float>(windows) : NAN; }
};

// Reads read() and peak() of every window completed in `ms`, emptying the sample buffer at each
// turn of the loop.
static void runLevels(SteamiMicrophone& mic, SteamiIMP34DT05& driver, uint32_t ms, LevelRun& r) {
    driver.clear();
    const uint32_t overruns0 = driver.overruns();
    gSamples = 0;
    driver.onReceive(countSamples);
    const uint32_t start = millis();
    while (millis() - start < ms) {
        driver.clear();
        if (!mic.levelReady()) {
            delay(1);
            continue;
        }
        const float db = mic.read();
        const float pdb = peakDb(mic.peak());
        r.windows++;
        r.sumPeakDb += pdb;
        r.maxPeakDb = pdb > r.maxPeakDb ? pdb : r.maxPeakDb;
        if (isnan(db)) {
            r.nans++;
            continue;
        }
        r.numbers++;
        r.sumDb += db;
        r.minDb = db < r.minDb ? db : r.minDb;
        r.maxDb = db > r.maxDb ? db : r.maxDb;
    }
    r.elapsedMs = millis() - start;
    driver.onReceive(nullptr);
    r.samples = gSamples;
    r.overruns = driver.overruns() - overruns0;
}

static void printLevels(const char* what, const LevelRun& r) {
    char a[16];
    char b[16];
    char c[16];
    char d[16];
    char e[16];
    char text[192];
    snprintf(text, sizeof(text),
             "%s: %lu windows, %lu NAN, read() min %s max %s mean %s dB SPL, peak mean %s max %s "
             "dBFS, %lu samples lost",
             what, static_cast<unsigned long>(r.windows), static_cast<unsigned long>(r.nans),
             fmt1(a, sizeof(a), r.minDb), fmt1(b, sizeof(b), r.maxDb),
             fmt1(c, sizeof(c), r.meanDb()), fmt1(d, sizeof(d), r.meanPeakDb()),
             fmt1(e, sizeof(e), r.maxPeakDb), static_cast<unsigned long>(r.overruns));
    TEST_MESSAGE(text);
    printDelivered(r.samples, r.elapsedMs);
}

// The driver of a microphone that begin() started; fails the step when either is missing.
static SteamiIMP34DT05& startMicrophone(SteamiMicrophone& mic) {
    TEST_ASSERT_TRUE_MESSAGE(mic.begin(), mic.error());
    SteamiIMP34DT05* driver = steamiImp34dt05();
    TEST_ASSERT_NOT_NULL_MESSAGE(driver, "steamiImp34dt05() gave no driver");
    return *driver;
}

// The peaks of the silence, measured by step 2, for step 3.
static bool gSilenceKnown = false;
static float gSilencePeakDb = NAN;

// --- 1. Start ---

void test_begin_slot_duration_and_priority(void) {
    gStep = 1;
    showOnScreen("Attendez", "Démarrage du micro", nullptr, STEAMI_LIGHT);
    TEST_ASSERT_TRUE(Steami.begin());  // board detection and config zone, out of the timing
    SteamiMicrophone mic;
    const uint32_t t0 = micros();
    const bool ok = mic.begin();
    const uint32_t us = micros() - t0;
    TEST_ASSERT_TRUE_MESSAGE(ok, mic.error());
    SteamiIMP34DT05* driver = steamiImp34dt05();
    TEST_ASSERT_NOT_NULL(driver);
    // CMSIS returns the priority unshifted (0 to 15).
    const uint32_t priority = NVIC_GetPriority(DMA1_Channel1_IRQn);
    const uint8_t slot = driver->slot();
    char text[112];
    snprintf(text, sizeof(text), "begin() took %lu us, slot %u, DMA1_Channel1 NVIC priority %lu",
             static_cast<unsigned long>(us), static_cast<unsigned>(slot),
             static_cast<unsigned long>(priority));
    TEST_MESSAGE(text);
    char l1[24];
    char l2[24];
    snprintf(l1, sizeof(l1), "%lu ms, emplacement %u", static_cast<unsigned long>(us / 1000),
             static_cast<unsigned>(slot));
    snprintf(l2, sizeof(l2), "priorité %lu", static_cast<unsigned long>(priority));
    const bool good = slot < 2 && us < BEGIN_LIMIT_US && priority == IMP34DT05_DMA_IRQ_PRIORITY;
    showResult(good, l1, l2);
    TEST_ASSERT_TRUE_MESSAGE(slot < 2, "slot neither 0 nor 1");
    TEST_ASSERT_LESS_THAN_UINT32_MESSAGE(BEGIN_LIMIT_US, us, "begin() took 60 ms or more");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(IMP34DT05_DMA_IRQ_PRIORITY, priority,
                                     "DMA1_Channel1 NVIC priority");
}

// --- 2. Silence ---

void test_silence(void) {
    gStep = 2;
    SteamiMicrophone mic;
    SteamiIMP34DT05& driver = startMicrophone(mic);
    prompt("Silence for 5 s: do not speak and do not touch the board.", "Silence", "pendant 5 s");
    LevelRun r;
    runLevels(mic, driver, SILENCE_MS, r);
    printLevels("Silence", r);
    gSilencePeakDb = r.meanPeakDb();
    gSilenceKnown = r.windows > 0;
    char a[16];
    char b[16];
    char l1[24];
    char l2[24];
    snprintf(l1, sizeof(l1), "%s à %s dB SPL", fmt1(a, sizeof(a), r.minDb),
             fmt1(b, sizeof(b), r.maxDb));
    // Lost: the samples overruns() counted and those the DMA did not deliver.
    snprintf(l2, sizeof(l2), "%lu NAN, %lu perdus", static_cast<unsigned long>(r.nans),
             static_cast<unsigned long>(r.overruns + missingSamples(r.samples, r.elapsedMs)));
    const bool good = r.windows > 0 && r.nans == 0 && r.overruns == 0 &&
                      deliveredAll(r.samples, r.elapsedMs) && r.minDb >= SILENCE_MIN_DB &&
                      r.maxDb <= SILENCE_MAX_DB;
    showResult(good, l1, l2);
    TEST_ASSERT_TRUE_MESSAGE(r.windows > 0, "no window in 5 s");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, r.nans, "read() gave NAN");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, r.overruns, "samples lost (overruns())");
    assertDelivered(r.samples, r.elapsedMs);
    TEST_ASSERT_TRUE_MESSAGE(r.minDb >= SILENCE_MIN_DB, "read() below 30 dB SPL in silence");
    TEST_ASSERT_TRUE_MESSAGE(r.maxDb <= SILENCE_MAX_DB, "read() above 50 dB SPL in silence");
}

// --- 3. Loud ---

void test_loud_voice_or_claps(void) {
    gStep = 3;
    SteamiMicrophone mic;
    SteamiIMP34DT05& driver = startMicrophone(mic);
    if (!gSilenceKnown) {
        // Step 3 alone: the peaks of a short silence first.
        prompt("Silence for 2 s first.", "Silence", "pendant 2 s");
        LevelRun quiet;
        runLevels(mic, driver, SILENCE_REF_MS, quiet);
        printLevels("Silence", quiet);
        gSilencePeakDb = quiet.meanPeakDb();
        gSilenceKnown = quiet.windows > 0;
    }
    TEST_ASSERT_TRUE_MESSAGE(gSilenceKnown, "no window in the silence");
    prompt("For 5 s, speak loudly or clap your hands close to the board.", "Parlez fort",
           "ou tapez dans les mains");
    LevelRun r;
    runLevels(mic, driver, LOUD_MS, r);
    printLevels("Loud", r);
    // The windows the driver completed meanwhile, from the samples it delivered: one more or
    // one less at the edges.
    const uint32_t windowSamples =
        static_cast<uint32_t>(mic.window()) * (IMP34DT05_SAMPLE_RATE_16K / 1000);
    const uint32_t completed = r.samples / windowSamples;
    char a[16];
    char b[16];
    char text[128];
    snprintf(text, sizeof(text),
             "loudest peak %s dBFS, silence peaks %s dBFS; %lu windows seen, about %lu completed",
             fmt1(a, sizeof(a), r.maxPeakDb), fmt1(b, sizeof(b), gSilencePeakDb),
             static_cast<unsigned long>(r.windows), static_cast<unsigned long>(completed));
    TEST_MESSAGE(text);
    char l1[24];
    char l2[24];
    snprintf(l1, sizeof(l1), "pic +%s dB", fmt1(a, sizeof(a), r.maxPeakDb - gSilencePeakDb));
    snprintf(l2, sizeof(l2), "%lu fenêtres vues", static_cast<unsigned long>(r.windows));
    const bool loud = r.maxPeakDb > gSilencePeakDb + LOUD_MARGIN_DB;
    const bool every = r.windows > 0 && r.windows + 1 >= completed;
    const bool delivered = deliveredAll(r.samples, r.elapsedMs);
    showResult(loud && every && delivered, l1, l2);
    TEST_ASSERT_TRUE_MESSAGE(loud, "loudest peak not 20 dB above the silence");
    TEST_ASSERT_TRUE_MESSAGE(every, "levelReady() missed windows");
    assertDelivered(r.samples, r.elapsedMs);
}

// --- 4. Buzzer ---

// The median of three values.
static float median3(float a, float b, float c) {
    if (a > b) {
        const float t = a;
        a = b;
        b = t;
    }
    if (b > c) {
        b = c;
    }
    return a > b ? a : b;
}

void test_buzzer_frequencies(void) {
    gStep = 4;
    SteamiMicrophone mic;
    startMicrophone(mic);
    showOnScreen("Écoutez", "Le buzzer joue", "2, 3 puis 4 kHz", STEAMI_LIGHT);
    float heard[3];
    bool good = true;
    for (size_t i = 0; i < 3; i++) {
        tone(SPEAKER, kTones[i]);
        delay(100);  // let the sound and the filters settle
        const float f1 = mic.frequency();
        const float f2 = mic.frequency();
        const float f3 = mic.frequency();
        noTone(SPEAKER);
        delay(50);
        heard[i] = median3(f1, f2, f3);
        char a[16];
        char text[64];
        snprintf(text, sizeof(text), "played %u Hz, heard %s Hz", static_cast<unsigned>(kTones[i]),
                 fmt1(a, sizeof(a), heard[i]));
        TEST_MESSAGE(text);
        good = good && !isnan(heard[i]) &&
               fabsf(heard[i] - kTones[i]) <= TONE_TOLERANCE * static_cast<float>(kTones[i]);
    }
    char a[16];
    char b[16];
    char c[16];
    char l1[32];
    char l2[24];
    snprintf(l1, sizeof(l1), "%s / %s Hz", fmt1(a, sizeof(a), heard[0]),
             fmt1(b, sizeof(b), heard[1]));
    snprintf(l2, sizeof(l2), "%s Hz", fmt1(c, sizeof(c), heard[2]));
    showResult(good, l1, l2);
    for (size_t i = 0; i < 3; i++) {
        TEST_ASSERT_FALSE_MESSAGE(isnan(heard[i]), "no frequency heard");
        TEST_ASSERT_FLOAT_WITHIN_MESSAGE(TONE_TOLERANCE * static_cast<float>(kTones[i]),
                                         static_cast<float>(kTones[i]), heard[i],
                                         "frequency() more than 2 % off the tone");
    }
}

// --- 5. Conversion load ---

// Share of the CPU, in per mille, that `cycles` per millisecond take.
static uint32_t cyclesToPermille(uint32_t cycles) {
    const uint32_t cyclesPerMs = SystemCoreClock / 1000;
    return static_cast<uint32_t>((static_cast<uint64_t>(cycles) * 1000) / cyclesPerMs);
}

void test_conversion_load(void) {
    gStep = 5;
    SteamiMicrophone mic;
    SteamiIMP34DT05& driver = startMicrophone(mic);
    showOnScreen("Attendez", "Charge du processeur", nullptr, STEAMI_LIGHT);
    driver.resetConversionStats();
    delay(LOAD_MS);
    const SteamiIMP34DT05::ConversionStats stats = driver.conversionStats();
    const uint32_t average = cyclesToPermille(stats.averageCycles);
    const uint32_t longest = cyclesToPermille(stats.maxCycles);
    char text[144];
    snprintf(text, sizeof(text),
             "conversion at %lu MHz: %lu cycles per 1 ms block (%lu.%lu %%), longest %lu.%lu %%, "
             "%lu blocks",
             static_cast<unsigned long>(SystemCoreClock / 1000000),
             static_cast<unsigned long>(stats.averageCycles),
             static_cast<unsigned long>(average / 10), static_cast<unsigned long>(average % 10),
             static_cast<unsigned long>(longest / 10), static_cast<unsigned long>(longest % 10),
             static_cast<unsigned long>(stats.blocks));
    TEST_MESSAGE(text);
    char l1[24];
    snprintf(l1, sizeof(l1), "charge %lu.%lu %%", static_cast<unsigned long>(average / 10),
             static_cast<unsigned long>(average % 10));
    const bool good = stats.blocks > 0 && average <= MAX_LOAD_PERMILLE;
    showResult(good, l1, "au plus 30 %");
    TEST_ASSERT_TRUE_MESSAGE(stats.blocks > 0, "no block measured");
    TEST_ASSERT_LESS_OR_EQUAL_UINT32_MESSAGE(MAX_LOAD_PERMILLE, average,
                                             "conversion above 30 % of the CPU");
}

// --- 7. BLE, screen and buttons together ---

// Reference: the taps on A seen by a 1 kHz timer on its pin, as in test_steami_buttons. A 10 ms
// stable level changes the state; a change to pressed counts a tap. Independent of
// SteamiButtons and of the EXTI.
static HardwareTimer* gRefTimer = nullptr;
static volatile uint32_t gRefTaps = 0;
static uint8_t gRefStable = 0;  // samples at the same level
static bool gRefRaw = false;
static bool gRefDown = false;

static void refSample() {
    const bool down = digitalRead(A_BUTTON) == LOW;
    if (down != gRefRaw) {
        gRefRaw = down;
        gRefStable = 0;
        return;
    }
    if (gRefStable < 10) {
        gRefStable++;
        return;
    }
    if (down != gRefDown) {
        gRefDown = down;
        if (down) {
            gRefTaps = gRefTaps + 1;
        }
    }
}

static void startReference() {
    if (gRefTimer == nullptr) {
        gRefTimer = new HardwareTimer(TIM2);  // tone() takes TIM16 on the STeaMi
        gRefTimer->setOverflow(1000, HERTZ_FORMAT);
        gRefTimer->attachInterrupt(refSample);
    }
    gRefTimer->pause();
    gRefRaw = digitalRead(A_BUTTON) == LOW;
    gRefDown = gRefRaw;
    gRefStable = 10;
    gRefTaps = 0;
    gRefTimer->resume();
}

static uint32_t stopReference() {
    gRefTimer->pause();
    return gRefTaps;
}

static void drawCoexist(SteamiScreen& screen, float db, uint32_t presses, uint32_t leftS) {
    char head[24];
    stepTitle(head, sizeof(head));
    char l1[24];
    char l2[24];
    snprintf(l1, sizeof(l1), "A : %lu appuis", static_cast<unsigned long>(presses));
    snprintf(l2, sizeof(l2), "reste %lu s", static_cast<unsigned long>(leftS));
    screen.clear();
    screen.title(head);
    screen.value(db, "dB", STEAMI_WHITE);
    screen.subtitle(l1, l2, STEAMI_LIGHT);
    screen.show();
}

void test_ble_screen_and_buttons(void) {
    gStep = 7;
    SteamiMicrophone mic;
    SteamiIMP34DT05& driver = startMicrophone(mic);
    SteamiButtons buttons;
    TEST_ASSERT_TRUE(buttons.begin());
    TEST_ASSERT_TRUE_MESSAGE(BLE.begin(), "BLE.begin() failed");
    BLE.setLocalName("STeaMi-Micro");
    BLE.setDeviceName("STeaMi-Micro");
    BLE.setAdvertisingInterval(160);  // 100 ms
    BLE.setConnectable(false);
    const bool advertising = BLE.advertise() != 0;
    prompt(
        "For 10 s, press A about once per second; the board advertises over BLE and redraws "
        "the screen at every turn of the loop.",
        "A : un appui par seconde", "pendant 10 s");
    buttons.getPresses(SteamiButton::A);  // what was pressed during the countdown does not count
    startReference();
    SteamiScreen live;
    const bool liveOk = live.begin();
    driver.clear();
    const uint32_t overruns0 = driver.overruns();
    gSamples = 0;
    driver.onReceive(countSamples);
    uint32_t presses = 0;
    uint32_t windows = 0;
    uint32_t nans = 0;
    uint32_t longestTurn = 0;
    float last = NAN;
    const uint32_t start = millis();
    while (millis() - start < COEXIST_MS) {
        const uint32_t turn = millis();
        driver.clear();
        if (mic.levelReady()) {
            last = mic.read();
            windows++;
            nans += isnan(last) ? 1 : 0;
        }
        presses += buttons.getPresses(SteamiButton::A);
        BLE.poll();
        driver.clear();
        if (liveOk) {
            const uint32_t elapsed = millis() - start;
            const uint32_t left = elapsed < COEXIST_MS ? (COEXIST_MS - elapsed + 999) / 1000 : 0;
            drawCoexist(live, last, presses, left);
        }
        const uint32_t spent = millis() - turn;
        longestTurn = spent > longestTurn ? spent : longestTurn;
        if (!liveOk && spent < PLAIN_MS) {
            delay(PLAIN_MS - spent);
        }
    }
    presses += buttons.getPresses(SteamiButton::A);
    const uint32_t elapsedMs = millis() - start;
    driver.onReceive(nullptr);
    const uint32_t samples = gSamples;
    const uint32_t lost = driver.overruns() - overruns0;
    const bool delivered = deliveredAll(samples, elapsedMs);
    const uint32_t finger = stopReference();
    BLE.stopAdvertise();
    BLE.end();
    char text[176];
    snprintf(text, sizeof(text),
             "BLE advertising %d, screen %d, %lu windows, %lu NAN, %lu samples lost, longest turn "
             "%lu ms; A: %lu presses, %lu taps seen by the 1 kHz reference",
             advertising ? 1 : 0, liveOk ? 1 : 0, static_cast<unsigned long>(windows),
             static_cast<unsigned long>(nans), static_cast<unsigned long>(lost),
             static_cast<unsigned long>(longestTurn), static_cast<unsigned long>(presses),
             static_cast<unsigned long>(finger));
    TEST_MESSAGE(text);
    printDelivered(samples, elapsedMs);
    char l1[32];
    char l2[24];
    snprintf(l1, sizeof(l1), "A : %lu / %lu au doigt", static_cast<unsigned long>(presses),
             static_cast<unsigned long>(finger));
    // Lost: the samples overruns() counted and those the DMA did not deliver.
    snprintf(l2, sizeof(l2), "%lu NAN, %lu perdus", static_cast<unsigned long>(nans),
             static_cast<unsigned long>(lost + missingSamples(samples, elapsedMs)));
    const bool good = advertising && liveOk && windows > 0 && nans == 0 && lost == 0 && delivered &&
                      finger > 0 && presses == finger;
    showResult(good, l1, l2);
    TEST_ASSERT_TRUE_MESSAGE(advertising, "BLE.advertise() failed");
    TEST_ASSERT_TRUE_MESSAGE(liveOk, "no screen to redraw");
    TEST_ASSERT_TRUE_MESSAGE(windows > 0, "no window in 10 s");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, nans, "read() gave NAN");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, lost, "samples lost (overruns())");
    assertDelivered(samples, elapsedMs);
    TEST_ASSERT_TRUE_MESSAGE(finger > 0, "A was not pressed");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(finger, presses, "presses on A missed");
}

// --- 8. powerOff() through the accessor ---

void test_power_off_through_the_accessor(void) {
    gStep = 8;
    showOnScreen("Attendez", "Arrêt du micro", nullptr, STEAMI_LIGHT);
    SteamiMicrophone mic;
    SteamiIMP34DT05& driver = startMicrophone(mic);
    const float before = mic.read();
    driver.powerOff();
    delay(100);
    const float first = mic.read();
    const bool offAfterFirst = !driver.isRunning();
    delay(200);
    const float second = mic.read();
    const bool off = offAfterFirst && !driver.isRunning();
    char a[16];
    char b[16];
    char c[16];
    char text[112];
    snprintf(text, sizeof(text), "read() %s dB SPL, then %s and %s after powerOff(); restarted %d",
             fmt1(a, sizeof(a), before), fmt1(b, sizeof(b), first), fmt1(c, sizeof(c), second),
             off ? 0 : 1);
    TEST_MESSAGE(text);
    const bool good = !isnan(before) && isnan(first) && isnan(second) && off;
    showResult(good, off ? "reste arrêté" : "relancé",
               isnan(first) && isnan(second) ? "read() : NAN" : "read() : nombre");
    TEST_ASSERT_FALSE_MESSAGE(isnan(before), "read() gave NAN before powerOff()");
    TEST_ASSERT_TRUE_MESSAGE(isnan(first), "read() gave a number after powerOff()");
    TEST_ASSERT_TRUE_MESSAGE(isnan(second), "read() gave a number after powerOff()");
    TEST_ASSERT_TRUE_MESSAGE(off, "read() restarted the driver after powerOff()");
}

// --- 9. Steami.end() then begin() again ---

void test_begin_again_after_board_end(void) {
    gStep = 9;
    showOnScreen("Attendez", "Redémarrage du micro", nullptr, STEAMI_LIGHT);
    SteamiMicrophone mic;
    SteamiIMP34DT05& driver = startMicrophone(mic);
    TEST_ASSERT_FALSE_MESSAGE(isnan(mic.read()), "read() gave NAN before Steami.end()");
    Steami.end();
    const bool stopped = !driver.isRunning();
    const bool again = mic.begin();
    const float db = mic.read();
    char a[16];
    char text[96];
    snprintf(text, sizeof(text), "stopped by Steami.end(): %d, begin() again: %d, read() %s",
             stopped ? 1 : 0, again ? 1 : 0, fmt1(a, sizeof(a), db));
    TEST_MESSAGE(text);
    char l1[24];
    snprintf(l1, sizeof(l1), "%s dB SPL", fmt1(a, sizeof(a), db));
    showResult(stopped && again && !isnan(db), again ? "relancé" : "begin() faux", l1);
    TEST_ASSERT_TRUE_MESSAGE(stopped, "Steami.end() left the driver running");
    TEST_ASSERT_TRUE_MESSAGE(again, mic.error());
    TEST_ASSERT_FALSE_MESSAGE(isnan(db), "read() gave NAN after begin() again");
    TEST_ASSERT_TRUE(driver.isRunning());
}

// --- 11. The stored offset (D4) ---

// The mean of read() in silence over `ms`, NAN when no level came.
static float silenceMean(SteamiMicrophone& mic, SteamiIMP34DT05& driver, uint32_t ms) {
    LevelRun r;
    runLevels(mic, driver, ms, r);
    printLevels("Silence", r);
    return r.meanDb();
}

void test_stored_offset_moves_the_level(void) {
    gStep = 11;
    Steami.wire();
    TEST_ASSERT_TRUE_MESSAGE(bridge.begin(), "DAPLink bridge not detected");
    // Older DAPLink firmwares lock up on config commands: none before this check.
    TEST_ASSERT_TRUE_MESSAGE(bridge.hasConfigZone(),
                             "DAPLink firmware without config zone: update it to run this step.");
    prompt("Silence for about 10 s: two measures of 3 s, the config zone is written in between.",
           "Silence", "pendant 10 s");

    // Without offset: the one the board stored, if any, is taken off the driver.
    float baseline = NAN;
    {
        SteamiMicrophone mic;
        SteamiIMP34DT05& driver = startMicrophone(mic);
        driver.setLevelOffset(0.0f);
        baseline = silenceMean(mic, driver, OFFSET_MEASURE_MS);
    }
    TEST_ASSERT_FALSE_MESSAGE(isnan(baseline), "no level without offset");

    // "mi": {"o": 3.0} in the zone, the rest of it kept.
    backup.take(bridge);
    SteamiConfig config(bridge);
    TEST_ASSERT_TRUE(config.begin());
    TEST_ASSERT_TRUE_MESSAGE(config.load(), "the config zone does not hold valid JSON");
    config.setMicrophoneCalibration(STORED_OFFSET_DB);
    gRestorePending = true;
    TEST_ASSERT_TRUE_MESSAGE(config.save(), SteamiConfig::saveErrorText(config.lastSaveError()));

    // A new board session and a new object read it back.
    Steami.end();
    float shifted = NAN;
    bool calibrated = false;
    {
        SteamiMicrophone mic;
        SteamiIMP34DT05& driver = startMicrophone(mic);
        calibrated = Steami.calibrated(SteamiChip::IMP34DT05);
        shifted = silenceMean(mic, driver, OFFSET_MEASURE_MS);
    }
    const float shift = shifted - baseline;
    char a[16];
    char b[16];
    char c[16];
    char text[128];
    snprintf(text, sizeof(text),
             "silence mean %s dB SPL without offset, %s with mi.o = 3.0: shift %s dB (calibrated "
             "%d)",
             fmt1(a, sizeof(a), baseline), fmt1(b, sizeof(b), shifted), fmt1(c, sizeof(c), shift),
             calibrated ? 1 : 0);
    TEST_MESSAGE(text);
    char l1[24];
    snprintf(l1, sizeof(l1), "décalage %s dB", fmt1(a, sizeof(a), shift));
    const bool good =
        calibrated && !isnan(shift) && fabsf(shift - STORED_OFFSET_DB) <= OFFSET_TOLERANCE_DB;
    showResult(good, l1, "attendu : 3.0 dB");
    TEST_ASSERT_TRUE_MESSAGE(calibrated, "the stored offset was not applied");
    TEST_ASSERT_FALSE_MESSAGE(isnan(shifted), "no level with the stored offset");
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(OFFSET_TOLERANCE_DB, STORED_OFFSET_DB, shift,
                                     "silence mean not moved by the stored offset");
    // tearDown() writes the zone back as it was.
}

void setup() {
    delay(2000);

    UNITY_BEGIN();
    RUN_STEP(1, test_begin_slot_duration_and_priority);
    RUN_STEP(2, test_silence);
    RUN_STEP(3, test_loud_voice_or_claps);
    RUN_STEP(4, test_buzzer_frequencies);
    RUN_STEP(5, test_conversion_load);
    RUN_STEP(7, test_ble_screen_and_buttons);
    RUN_STEP(8, test_power_off_through_the_accessor);
    RUN_STEP(9, test_begin_again_after_board_end);
    RUN_STEP(11, test_stored_offset_moves_the_level);
    gStep = kSteps;
    char l1[24];
    snprintf(l1, sizeof(l1), "%u échec(s)", static_cast<unsigned>(Unity.TestFailures));
    showOnScreen("Fini", "Test terminé", l1, Unity.TestFailures == 0 ? STEAMI_GREEN : STEAMI_RED);
    UNITY_END();
}

void loop() {}
