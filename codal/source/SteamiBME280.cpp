// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiBME280.h"

#include <CodalComponent.h>

#include "SteamiEvents.h"

using codal::Event;

void SteamiBME280::measure() {
    const ReadResult result = read();
    if (!started() || isnan(result.temperature)) {
        return;
    }
    _last = result;
    Event(DEVICE_ID_THERMOMETER, STEAMI_EVT_DATA_UPDATE);
    Event(DEVICE_ID_HUMIDITY, STEAMI_EVT_DATA_UPDATE);
    Event(DEVICE_ID_PRESSURE, STEAMI_EVT_DATA_UPDATE);
}
