// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiDistance.h"

#include <math.h>

namespace {

constexpr SteamiFunctionInfo kInfo = {SteamiFunction::DISTANCE, "SteamiDistance", "distance sensor",
                                      "Check the board or try another one.",
                                      "read() will return -1."};

// The driver of the board, begun on first use; nullptr when unavailable.
SteamiVL53L1X* sensorOf(SteamiHandle& handle) {
    if (!handle.ready() || handle.chipId() != SteamiChip::VL53L1X) {
        return nullptr;
    }
    return handle.board().vl53l1x();
}

}  // namespace

SteamiDistance::SteamiDistance(SteamiBoard& board) : _handle(board, kInfo) {}

int steamiReadDistanceMm(SteamiHandle& handle) {
    SteamiVL53L1X* sensor = sensorOf(handle);
    if (sensor == nullptr) {
        return -1;
    }
    const uint16_t mm = sensor->read();
    return mm == 0 ? -1 : static_cast<int>(mm);
}

int SteamiDistance::read() {
    return steamiReadDistanceMm(_handle);
}

float SteamiDistance::cm() {
    const int mm = read();
    return mm < 0 ? NAN : static_cast<float>(mm) / 10.0f;
}

bool SteamiDistance::setFast() {
    SteamiVL53L1X* sensor = sensorOf(_handle);
    return sensor != nullptr && sensor->setFast();
}
