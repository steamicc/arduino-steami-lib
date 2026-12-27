// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiBQ27441.h"

bool SteamiBQ27441::begin() {
    // A gauge in shutdown does not answer until GPOUT wakes it.
    if (_gpout_pin != -1) {
        pulseWakeUp();
        delay(10);
    }
    if (!isValidDevice()) {
        return false;
    }
    // An input again, for the interrupts of the sketch (SOC1 or BAT_LOW). After the first answer,
    // so that the wake-up pulse is over.
    releaseGpout();
    return applyCapacity();
}

void SteamiBQ27441::powerOn() {
    pulseWakeUp();
    powerOnChip();
}

void SteamiBQ27441::powerOff() {
    releaseGpout();
    powerOffChip();
}

void SteamiBQ27441::releaseGpout() {
    if (_gpout_pin != -1) {
        pinMode(_gpout_pin, INPUT_PULLUP);
    }
}

void SteamiBQ27441::pulseWakeUp() {
    if (_gpout_pin != -1) {
        pinMode(_gpout_pin, OUTPUT);
        digitalWrite(_gpout_pin, LOW);
        delay(10);
        digitalWrite(_gpout_pin, HIGH);
        delay(10);
    }
}
