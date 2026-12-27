// SPDX-License-Identifier: GPL-3.0-or-later

#include <STM32Pin.h>
#include <SteamiPin.h>

void steamiPinWrite(SteamiPin pin, bool high) {
    pin->setDigitalValue(high ? 1 : 0);
}
