// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiDistance.h"

#include <math.h>

namespace {

constexpr SteamiFunctionInfo kInfo = {SteamiFunction::DISTANCE, "SteamiDistance", "distance sensor",
                                      "Check the board or try another one.",
                                      "read() will return -1."};

}  // namespace

SteamiDistance::SteamiDistance(SteamiBoard& board) : _handle(board, kInfo) {}

int steamiReadDistanceMm(SteamiHandle& handle) {
    if (!handle.ready() || handle.chipId() != SteamiChip::VL53L1X) {
        return -1;
    }
    SteamiVL53L1X* sensor = handle.board().vl53l1x();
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
