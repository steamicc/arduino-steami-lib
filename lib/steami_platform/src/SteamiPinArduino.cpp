// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiPin.h"
#include "SteamiTarget.h"

#ifndef STEAMI_TARGET_CODAL

#include <Arduino.h>

void steamiPinWrite(SteamiPin pin, bool high) {
    digitalWrite(pin, high ? HIGH : LOW);
}

#endif
