// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiISM330DL.h"

#include <CodalComponent.h>

#include "SteamiEvents.h"

using codal::Event;

void SteamiISM330DL::measure() {
    Measure result;
    if (!accelerationG(result.accelerationG) || !gyroscopeDps(result.gyroscopeDps) || !started()) {
        return;
    }
    _last = result;
    Event(DEVICE_ID_ACCELEROMETER, STEAMI_EVT_DATA_UPDATE);
    Event(DEVICE_ID_GYROSCOPE, STEAMI_EVT_DATA_UPDATE);
}
