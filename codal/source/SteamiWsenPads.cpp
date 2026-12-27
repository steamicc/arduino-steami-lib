// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiWsenPads.h"

#include <CodalComponent.h>

#include "SteamiEvents.h"

using codal::Event;

void SteamiWsenPads::measure() {
    const ReadResult result = read();
    if (!started() || isnan(result.pressure)) {
        return;
    }
    _last = result;
    Event(DEVICE_ID_PRESSURE, STEAMI_EVT_DATA_UPDATE);
}
