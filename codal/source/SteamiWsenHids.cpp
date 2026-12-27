// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiWsenHids.h"

#include <CodalComponent.h>

#include "SteamiEvents.h"

using codal::Event;

void SteamiWsenHids::measure() {
    const ReadResult result = read();
    if (!started() || isnan(result.temperature)) {
        return;
    }
    _last = result;
    Event(DEVICE_ID_THERMOMETER, STEAMI_EVT_DATA_UPDATE);
    Event(DEVICE_ID_HUMIDITY, STEAMI_EVT_DATA_UPDATE);
}
