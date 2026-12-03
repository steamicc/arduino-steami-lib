// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiBattery.h"

#include <math.h>

namespace {

constexpr SteamiFunctionInfo kInfo = {SteamiFunction::BATTERY, "SteamiBattery", "battery gauge",
                                      "Plug in a battery, then reset the board.",
                                      "percent() will return 0."};

}  // namespace

SteamiBattery::SteamiBattery(SteamiBoard& board) : _handle(board, kInfo) {}

uint8_t SteamiBattery::percent() {
    if (!_handle.ready() || _handle.chipId() != SteamiChip::BQ27441) {
        return 0;
    }
    SteamiBQ27441* gauge = _handle.board().bq27441();
    return gauge == nullptr ? 0 : static_cast<uint8_t>(gauge->stateOfCharge());
}

float SteamiBattery::voltage() {
    if (!_handle.ready() || _handle.chipId() != SteamiChip::BQ27441) {
        return NAN;
    }
    SteamiBQ27441* gauge = _handle.board().bq27441();
    if (gauge == nullptr) {
        return NAN;
    }
    const uint16_t mv = gauge->voltageMv();
    return mv == 0 ? NAN : static_cast<float>(mv) / 1000.0f;
}

int16_t SteamiBattery::current() {
    if (!_handle.ready() || _handle.chipId() != SteamiChip::BQ27441) {
        return 0;
    }
    SteamiBQ27441* gauge = _handle.board().bq27441();
    return gauge == nullptr ? 0 : static_cast<int16_t>(gauge->currentAverage());
}

bool SteamiBattery::isCharging() {
    return current() > 0;
}

uint16_t SteamiBattery::capacity() {
    if (!_handle.ready() || _handle.chipId() != SteamiChip::BQ27441) {
        return 0;
    }
    SteamiBQ27441* gauge = _handle.board().bq27441();
    return gauge == nullptr ? 0 : gauge->capacityRemaining();
}

uint8_t SteamiBattery::health() {
    if (!_handle.ready() || _handle.chipId() != SteamiChip::BQ27441) {
        return 0;
    }
    SteamiBQ27441* gauge = _handle.board().bq27441();
    return gauge == nullptr ? 0 : gauge->stateOfHealth();
}

float SteamiBattery::temperature() {
    if (!_handle.ready() || _handle.chipId() != SteamiChip::BQ27441) {
        return NAN;
    }
    SteamiBQ27441* gauge = _handle.board().bq27441();
    if (gauge == nullptr) {
        return NAN;
    }
    const uint16_t decikelvin = gauge->temperatureDk();
    return decikelvin == 0 ? NAN : static_cast<float>(decikelvin) / 10.0f - 273.15f;
}

int16_t SteamiBattery::minutesLeft() {
    if (!_handle.ready() || _handle.chipId() != SteamiChip::BQ27441) {
        return -1;
    }
    SteamiBQ27441* gauge = _handle.board().bq27441();
    if (gauge == nullptr) {
        return -1;
    }
    const int16_t ma = static_cast<int16_t>(gauge->currentAverage());
    if (ma >= 0) {
        return -1;  // charging, full, or no current drawn
    }
    const uint32_t minutes = static_cast<uint32_t>(gauge->capacityRemaining()) * 60U /
                             static_cast<uint32_t>(-static_cast<int32_t>(ma));
    return minutes > 32767U ? static_cast<int16_t>(32767) : static_cast<int16_t>(minutes);
}

uint16_t SteamiBattery::fullCapacity() {
    if (!_handle.ready() || _handle.chipId() != SteamiChip::BQ27441) {
        return 0;
    }
    SteamiBQ27441* gauge = _handle.board().bq27441();
    return gauge == nullptr ? 0 : gauge->capacityFull();
}
