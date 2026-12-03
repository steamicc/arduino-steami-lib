// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiProximity.h"

#include "SteamiDistance.h"

namespace {

constexpr SteamiFunctionInfo kInfo = {SteamiFunction::PROXIMITY, "SteamiProximity",
                                      "proximity sensor", "Check the board or try another one.",
                                      "read() will return 0."};

constexpr int kMaxValue = 255;

}  // namespace

SteamiProximity::SteamiProximity(SteamiBoard& board) : _handle(board, kInfo) {}

uint8_t SteamiProximity::read() {
    const int mm = steamiReadDistanceMm(_handle);
    if (mm < 0 || mm >= kMaxValue) {
        return 0;
    }
    return static_cast<uint8_t>(kMaxValue - mm);
}

bool SteamiProximity::isNear(uint16_t thresholdMm) {
    const int mm = steamiReadDistanceMm(_handle);
    return mm >= 0 && mm < static_cast<int>(thresholdMm);
}
