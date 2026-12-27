// SPDX-License-Identifier: GPL-3.0-or-later

// The program of `make codal-build`: the BME280 of a STeaMi V1c, by events, on the serial port.

#include <MessageBus.h>
#include <STeaMi.h>
#include <SteamiBME280.h>
#include <SteamiEvents.h>

#include <cstdio>

codal::STeaMi steami;
SteamiBME280 sensor(steami.i2cInt);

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
    const auto& r = sensor.last();
    printf("%.2f C  %.1f %%  %.2f hPa  %u turns  %u lost\r\n", r.temperature, r.humidity,
           r.pressure, turns, lost);
    turns = 0;
    sleepWith(0x40200000, 150);
}

int main() {
    steami.init();
    steami.serial.init(115200);

    while (!sensor.begin()) {
        printf("No BME280: is this a STeaMi V1c?\r\n");
        steami.sleep(2000);
    }

    // The pressure is the last event of a measure.
    codal::EventModel::defaultEventBus->listen(DEVICE_ID_PRESSURE, STEAMI_EVT_DATA_UPDATE,
                                               onMeasure);
    const int result = sensor.startEvents(1000);
    printf("startEvents: %d\r\n", result);

    while (true) {
        turns++;
        sleepWith(0x3FC00000, 100);
    }
}
