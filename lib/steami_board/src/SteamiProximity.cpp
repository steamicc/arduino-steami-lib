// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiProximity.h"

namespace {

constexpr SteamiFunctionInfo kInfo = {SteamiFunction::PROXIMITY, "SteamiProximity",
                                      "proximity sensor", "Check the board or try another one.",
                                      "read() will return 0."};

}  // namespace

SteamiProximity::SteamiProximity(SteamiBoard& board) : _handle(board, kInfo) {}

bool SteamiProximity::begin() {
    const bool wasStarted = _handle.status() != SteamiStatus::NOT_STARTED;
    if (!_handle.begin()) {
        return false;
    }
    if (!wasStarted) {
        SteamiAPDS9960* apds = _handle.board().apds9960();
        if (apds != nullptr) {
            // Only the PON and PEN bits: the other engines and the interrupt settings stay.
            apds->powerOn();
            apds->setMode(SteamiAPDS9960::Mode::PROXIMITY, true);
        }
    }
    return true;
}

uint8_t SteamiProximity::read() {
    if (_handle.status() == SteamiStatus::NOT_STARTED) {
        begin();
    }
    if (!_handle.isAvailable()) {
        return 0;
    }
    SteamiAPDS9960* apds = _handle.board().apds9960();
    if (apds == nullptr) {
        return 0;
    }
    uint8_t value = 0;
    return apds->proximity(value) ? value : 0;
}
