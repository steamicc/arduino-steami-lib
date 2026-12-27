// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiLIS2MDL.h"

#include <CodalComponent.h>

#include "SteamiEvents.h"

using codal::Event;

void SteamiLIS2MDL::measure() {
    MagneticField raw;
    if (!magneticField(raw) || !started()) {
        return;
    }
    _last = {raw, toUt(raw)};
    Event(DEVICE_ID_COMPASS, STEAMI_EVT_DATA_UPDATE);
}
