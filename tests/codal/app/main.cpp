// SPDX-License-Identifier: GPL-3.0-or-later

// The first program of `make codal-build`: the sensors of the board, by events, on the serial port.
// The climate comes from the BME280 on a V1c, from the WSEN-HIDS and the WSEN-PADS on a V1a/V1b.
// The display of the board shows a test card.

#include <CodalHeapAllocator.h>
#include <MessageBus.h>
#include <STeaMi.h>
#include <SteamiAPDS9960.h>
#include <SteamiBME280.h>
#include <SteamiBQ27441.h>
#include <SteamiConfig.h>
#include <SteamiDaplinkFlash.h>
#include <SteamiEvents.h>
#include <SteamiGC9A01.h>
#include <SteamiIMP34DT05.h>
#include <SteamiISM330DL.h>
#include <SteamiLIS2MDL.h>
#include <SteamiMCP23009E.h>
#include <SteamiSSD1327.h>
#include <SteamiVL53L1X.h>
#include <SteamiWsenHids.h>
#include <SteamiWsenPads.h>
#include <Timer.h>

#include <cstdio>
#include <string>

codal::STeaMi steami;
SteamiBME280 bme280(steami.i2cInt);
SteamiWsenHids hids(steami.i2cInt);
SteamiWsenPads pads(steami.i2cInt);
SteamiAPDS9960 light(steami.i2cInt);
SteamiVL53L1X distance(steami.i2cInt);
SteamiISM330DL imu(steami.i2cInt);
SteamiLIS2MDL magnetometer(steami.i2cInt);
SteamiBQ27441 battery(steami.i2cInt);
SteamiDaplinkBridge bridge(steami.i2cInt);
SteamiDaplinkFlash flash(bridge);
SteamiConfig config(bridge);
SteamiMCP23009E expander(steami.i2cInt, steami.io.resetExpander);
SteamiIMP34DT05 microphone;
SteamiGC9A01 colorDisplay(steami.spiInt, steami.io.misoDisplay, steami.io.resetDisplay,
                          steami.io.csDisplay);

static bool isV1c = false;

// Turns of the main fiber: about 10 between two measures when the measures let it run.
static unsigned turns = 0;

// Sleeps that gave back another value of S16: 0, or the switch of fiber loses the floating point
// registers.
static unsigned lost = 0;

// The value goes through integer registers only: the compiler could keep a float to compare with in
// S17, which would be lost together with S16.
static void sleepWith(uint32_t bits, uint32_t ms) {
    uint32_t after;
    asm volatile("vmov s16, %0" : : "r"(bits) : "s16");
    steami.sleep(ms);
    asm volatile("vmov %0, s16" : "=r"(after) : : "s16");
    if (after != bits) {
        lost++;
    }
}

static void onMeasure(codal::Event) {
    if (isV1c) {
        const auto& r = bme280.last();
        printf("BME280 %.2f C  %.1f %%  %.2f hPa", r.temperature, r.humidity, r.pressure);
    } else {
        const auto& h = hids.last();
        const auto& p = pads.last();
        printf("WSEN %.2f C  %.1f %%  %.2f hPa (%.2f C)", h.temperature, h.humidity, p.pressure,
               p.temperature);
    }
    printf("  %u turns  %u lost\r\n", turns, lost);
    turns = 0;
    sleepWith(0x40200000, 150);
}

static void onDistance(codal::Event) {
    const auto& m = distance.last();
    printf("DISTANCE %u mm  status %u\r\n", m.distanceMm, m.rangeStatus);
}

static void onLight(codal::Event) {
    const auto& m = light.last();
    printf("LIGHT %u  r %u  g %u  b %u\r\n", m.ambient, m.red, m.green, m.blue);
}

// 50 measures a second, and one line for 50.
static void onMotion(codal::Event) {
    static unsigned count = 0;
    if (++count % 50 != 0) {
        return;
    }
    const auto& m = imu.last();
    printf("IMU %.2f %.2f %.2f g  %.1f %.1f %.1f dps\r\n", m.accelerationG.x, m.accelerationG.y,
           m.accelerationG.z, m.gyroscopeDps.x, m.gyroscopeDps.y, m.gyroscopeDps.z);
}

// 10 measures a second, and one line for 10. The heading is not calibrated.
static void onField(codal::Event) {
    static unsigned count = 0;
    if (++count % 10 != 0) {
        return;
    }
    const auto& m = magnetometer.last();
    const auto& g = imu.last().accelerationG;
    printf("MAG %.1f %.1f %.1f uT  %.0f deg\r\n", m.ut.x, m.ut.y, m.ut.z,
           magnetometer.headingFromVectorsTilt(m.raw.x, m.raw.y, m.raw.z, g.x, g.y, g.z));
}

// The level follows the sound: about 40 dB between a quiet room and a loudspeaker nearby.
static void onSound(codal::Event) {
    const auto& m = microphone.last();
    const auto stats = microphone.conversionStats();
    printf("SOUND %.1f dBFS  peak %u  %.0f Hz  %lu cycles (max %lu)\r\n", m.dbfs, m.peak,
           microphone.dominantFrequencyHz(), static_cast<unsigned long>(stats.averageCycles),
           static_cast<unsigned long>(stats.maxCycles));
}

// The buttons of the D-PAD pull their pin low.
static bool beginDpad() {
    static const struct {
        uint8_t pin;
        const char* name;
    } buttons[] = {{MCP23009_BTN_UP, "UP"},
                   {MCP23009_BTN_DOWN, "DOWN"},
                   {MCP23009_BTN_LEFT, "LEFT"},
                   {MCP23009_BTN_RIGHT, "RIGHT"}};
    if (!expander.begin()) {
        return false;
    }
    bool ok = true;
    for (const auto& button : buttons) {
        expander.setup(button.pin, MCP23009_DIR_INPUT, MCP23009_PULLUP);
        ok = expander.interruptOnChange(button.pin, [&button](uint8_t level) {
            printf("DPAD %s %s\r\n", button.name, level == 0 ? "pressed" : "released");
        }) && ok;
    }
    return ok;
}

// What the DAPLink chip keeps. It only reads: the config zone holds the calibration of the board.
static void showDaplink() {
    if (!bridge.begin()) {
        printf("No DAPLink bridge\r\n");
        return;
    }
    char release[24];
    if (!bridge.firmwareReleaseName(release, sizeof(release))) {
        snprintf(release, sizeof(release), "unknown");
    }
    static uint8_t zoneBytes[DAPLINK_BRIDGE_CONFIG_SIZE];
    const bool zone = bridge.hasConfigZone();
    printf("DAPLINK %s  config zone %s, %u bytes\r\n", release, zone ? "yes" : "no",
           static_cast<unsigned>(bridge.readConfig(zoneBytes, sizeof(zoneBytes))));

    int32_t revision = -1;
    std::string name;
    MagnetometerCalibration m;
    const bool loaded = config.begin() && config.load();
    config.boardRevision(revision);
    config.boardName(name);
    printf("CONFIG %s  revision %d  name \"%s\"", loaded ? "loaded" : "error",
           static_cast<int>(revision), name.c_str());
    if (config.getMagnetometerCalibration(m)) {
        printf("  hard iron %.2f %.2f %.2f", m.hardIronX, m.hardIronY, m.hardIronZ);
    }
    printf("\r\n");

    SteamiDaplinkFlash::Filename file;
    if (flash.getFilename(file)) {
        printf("FILE %s.%s\r\n", file.name, file.ext);
    } else {
        printf("FILE none\r\n");
    }
}

// The free bytes of the heap: its blocks, one after the other, each with its length in words.
static unsigned freeHeap() {
    const auto* block = reinterpret_cast<const PROCESSOR_WORD_TYPE*>(codal_heap_start);
    const auto* end = block + device_heap_size(0) / DEVICE_HEAP_BLOCK_SIZE;
    unsigned words = 0;
    while (block < end) {
        const PROCESSOR_WORD_TYPE length = *block & ~DEVICE_HEAP_BLOCK_FREE;
        words += (*block & DEVICE_HEAP_BLOCK_FREE) ? length : 0;
        block += length;
    }
    return words * DEVICE_HEAP_BLOCK_SIZE;
}

// Eight bars, a frame at the edge of the panel, and a text to see that the image is not mirrored.
static void drawColorCard(SteamiGC9A01& display) {
    static const uint16_t bars[] = {GC9A01_WHITE, GC9A01_YELLOW,  GC9A01_CYAN, GC9A01_GREEN,
                                    GC9A01_RED,   GC9A01_MAGENTA, GC9A01_BLUE, GC9A01_GREY};
    for (int16_t i = 0; i < 8; i++) {
        display.fillRect(i * 30, 0, 30, 160, bars[i]);
    }
    display.fillRect(0, 160, 240, 80, GC9A01_BLACK);
    display.line(119, 160, 119, 239, GC9A01_WHITE);
    display.text("STeaMi CODAL", 84, 180, GC9A01_WHITE);
}

// The same for the 16 grey levels of a V1a/V1b.
static void drawGreyCard(SteamiSSD1327& display) {
    for (uint8_t i = 0; i < 16; i++) {
        display.fillRect(i * 8, 0, 8, 80, i);
    }
    display.line(63, 80, 63, 127, 15);
    display.text("STeaMi CODAL", 28, 96, 15);
}

// Prints the time of show(), and of a part of the image.
template <class Display>
static void showCard(const char* name, Display& display, void (*draw)(Display&)) {
    const unsigned before = freeHeap();
    if (!display.begin()) {
        printf("DISPLAY %s error\r\n", name);
        return;
    }
    const unsigned after = freeHeap();
    draw(display);
    const auto start = codal::system_timer_current_time();
    display.show();
    const auto whole = codal::system_timer_current_time();
    display.showRows(0, 16);
    const auto rows = codal::system_timer_current_time();
    printf("DISPLAY %s show %u ms  16 rows %u ms  heap %u then %u bytes\r\n", name,
           static_cast<unsigned>(whole - start), static_cast<unsigned>(rows - whole), before,
           after);
}

int main() {
    steami.init();
    steami.serial.init(115200);

    while (!(isV1c = bme280.begin()) && !(hids.begin() && pads.begin())) {
        printf("No BME280 and no WSEN pair\r\n");
        steami.sleep(2000);
    }

    if (isV1c) {
        showCard("GC9A01", colorDisplay, drawColorCard);
    } else {
        static SteamiSSD1327 greyDisplay(steami.spiInt, steami.io.misoDisplay,
                                         steami.io.resetDisplay, steami.io.csDisplay);
        showCard("SSD1327", greyDisplay, drawGreyCard);
    }

    // On a V1c, the pressure is the last event of a measure. On a V1a/V1b, it comes from the
    // WSEN-PADS alone, and the line shows the last values of the two chips.
    codal::EventModel::defaultEventBus->listen(DEVICE_ID_PRESSURE, STEAMI_EVT_DATA_UPDATE,
                                               onMeasure);
    if (isV1c) {
        printf("startEvents: %d\r\n", bme280.startEvents(1000));
    } else {
        const int first = hids.startEvents(1000);
        const int second = pads.startEvents(1000);
        printf("startEvents: %d %d\r\n", first, second);

        if (light.begin()) {
            codal::EventModel::defaultEventBus->listen(DEVICE_ID_LIGHT_SENSOR,
                                                       STEAMI_EVT_DATA_UPDATE, onLight);
            printf("LIGHT startEvents: %d\r\n", light.startEvents(1000));
        } else {
            printf("No APDS-9960\r\n");
        }
    }

    if (distance.begin()) {
        codal::EventModel::defaultEventBus->listen(DEVICE_ID_DISTANCE, STEAMI_EVT_DATA_UPDATE,
                                                   onDistance);
        printf("DISTANCE startEvents: %d\r\n", distance.startEvents(1000));
    } else {
        printf("No VL53L1X\r\n");
    }

    if (imu.begin()) {
        codal::EventModel::defaultEventBus->listen(DEVICE_ID_GYROSCOPE, STEAMI_EVT_DATA_UPDATE,
                                                   onMotion);
        printf("IMU startEvents: %d\r\n", imu.startEvents(20));
    } else {
        printf("No ISM330DL\r\n");
    }

    if (magnetometer.begin()) {
        codal::EventModel::defaultEventBus->listen(DEVICE_ID_COMPASS, STEAMI_EVT_DATA_UPDATE,
                                                   onField);
        const auto q = magnetometer.calibrateQuality(50, 10);
        printf("MAG quality: radius %.0f +- %.1f LSB\r\n", q.rMeanXY, q.rStdXY);
        printf("MAG startEvents: %d\r\n", magnetometer.startEvents(100));
    } else {
        printf("No LIS2MDL\r\n");
    }

    showDaplink();

    if (microphone.begin()) {
        codal::EventModel::defaultEventBus->listen(DEVICE_ID_SYSTEM_MICROPHONE,
                                                   STEAMI_EVT_DATA_UPDATE, onSound);
        microphone.setLevelWindowMs(200);
        printf("SOUND slot %u  startEvents: %d\r\n", microphone.slot(),
               microphone.startEvents(1000));
    } else {
        printf("No microphone\r\n");
    }

    const bool hasBattery = battery.begin();
    if (!hasBattery) {
        printf("No BQ27441\r\n");
    }

    printf("DPAD %s\r\n", beginDpad() ? "ready" : "error");

    for (unsigned turn = 0;; turn++) {
        expander.poll();
        if (hasBattery && turn % 50 == 0) {
            printf("BATTERY %u mV  %d mA  %u %%  %u/%u mAh  %.1f C\r\n", battery.voltageMv(),
                   battery.currentAverage(), battery.stateOfCharge(), battery.capacityRemaining(),
                   battery.capacityFull(), battery.temperature());
        }
        turns++;
        sleepWith(0x3FC00000, 100);
    }
}
