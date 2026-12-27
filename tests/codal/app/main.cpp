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

// Sleeps that gave back another floating point value: 0, or the switch of fiber loses S16.
static unsigned lost = 0;

static void sleepWith(float value, uint32_t ms) {
    float after;
    asm volatile("vmov s16, %0" : : "t"(value) : "s16");
    steami.sleep(ms);
    asm volatile("vmov %0, s16" : "=t"(after) : : "s16");
    if (after != value) {
        lost++;
    }
}

static void onMeasure(codal::Event) {
    const auto& r = sensor.last();
    printf("%.2f C  %.1f %%  %.2f hPa  %u turns  %u lost\r\n", r.temperature, r.humidity,
           r.pressure, turns, lost);
    turns = 0;
    sleepWith(2.5F, 150);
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
        sleepWith(1.5F, 100);
    }
}
