// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiVL53L1X.h"

#include <CodalComponent.h>

#include "SteamiEvents.h"

using codal::Event;

void SteamiVL53L1X::measure() {
    const uint16_t distance = distanceMm();
    if (rangeStatus() == RANGE_STATUS_UNKNOWN || !started()) {
        return;
    }
    _last = {distance, rangeStatus()};
    Event(DEVICE_ID_DISTANCE, STEAMI_EVT_DATA_UPDATE);
}
