// SPDX-License-Identifier: GPL-3.0-or-later

// The program of `make codal-build`: the BME280 of a STeaMi V1c, by events, on the serial port.

#include <MessageBus.h>
#include <STeaMi.h>
#include <SteamiBME280.h>
#include <SteamiEvents.h>

#include <cstdio>

codal::STeaMi steami;
SteamiBME280 sensor(steami.i2cInt);

static void onMeasure(codal::Event) {
    const auto& r = sensor.last();
    printf("%.2f C  %.1f %%  %.2f hPa\r\n", r.temperature, r.humidity, r.pressure);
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

    // The green LED blinks as long as the other fibers run.
    bool on = false;
    while (true) {
        on = !on;
        steami.io.ledGreen.setDigitalValue(on ? 1 : 0);
        steami.sleep(500);
    }
}
