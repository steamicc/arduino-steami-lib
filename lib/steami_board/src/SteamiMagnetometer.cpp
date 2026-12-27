// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiMagnetometer.h"

#include <SteamiTime.h>
#include <math.h>

namespace {

constexpr SteamiFunctionInfo kInfo = {SteamiFunction::MAGNETOMETER, "SteamiMagnetometer",
                                      "magnetometer", "Check the board or try another one.",
                                      "read() will return NAN."};

constexpr float kMicroteslaPerLsb = 0.15f;
// Attempts at reading the zone before saving it, and at saving it: as the calibrate_* examples
// of steami_config.
constexpr uint8_t kAttempts = 3;
constexpr uint32_t kRetryMs = 200;

}  // namespace

SteamiMagnetometer::SteamiMagnetometer(SteamiBoard& board) : _handle(board, kInfo) {}

SteamiVector SteamiMagnetometer::read() {
    SteamiVector out = {NAN, NAN, NAN};
    if (!_handle.ready() || _handle.chipId() != SteamiChip::LIS2MDL) {
        return out;
    }
    SteamiLIS2MDL* mag = _handle.board().lis2mdl();
    if (mag == nullptr) {
        return out;
    }
    MagneticField raw;
    if (!mag->magneticField(raw)) {
        return out;  // bus error or data-ready timeout
    }
    out = {(static_cast<float>(raw.x) - mag->xOff) * kMicroteslaPerLsb,
           (static_cast<float>(raw.y) - mag->yOff) * kMicroteslaPerLsb,
           (static_cast<float>(raw.z) - mag->zOff) * kMicroteslaPerLsb};
    return out;
}

float SteamiMagnetometer::strength() {
    const SteamiVector v = read();
    return sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
}

bool SteamiMagnetometer::calibrate(uint16_t seconds, bool save) {
    if (seconds == 0) {
        return false;  // no sample: min/max would wipe the offsets and scales
    }
    if (!_handle.ready() || _handle.chipId() != SteamiChip::LIS2MDL) {
        return false;
    }
    SteamiLIS2MDL* mag = _handle.board().lis2mdl();
    if (mag == nullptr) {
        return false;
    }
    uint32_t samples = static_cast<uint32_t>(seconds) * 50U;
    if (samples > 65535U) {
        samples = 65535U;
    }
    if (!mag->calibrateMinmax3d(static_cast<uint16_t>(samples), 20)) {
        return false;
    }
    // Kept in the driver, but not a success when an axis was not turned enough: the same check
    // as before a save.
    if (SteamiConfig::unturnedMagnetometerAxis(mag->xScale, mag->yScale, mag->zScale) != '\0') {
        return false;
    }
    return !save || steamiSaveMagnetometerCalibration(_handle.board());
}

bool steamiSaveMagnetometerCalibration(SteamiBoard& board) {
    SteamiLIS2MDL* mag = board.lis2mdl();
    if (mag == nullptr ||
        SteamiConfig::unturnedMagnetometerAxis(mag->xScale, mag->yScale, mag->zScale) != '\0') {
        return false;
    }
    SteamiConfig* boardConfig = board.config();
    SteamiDaplinkBridge* bridge = board.daplinkBridge();
    if (boardConfig == nullptr || bridge == nullptr) {
        return false;
    }
    // save() rewrites the whole zone: read it again, into a config of its own, so that the
    // settings written since the board read it are kept. An empty read is tried again (a failed
    // read looks empty), and refused when the board found settings in the zone.
    SteamiConfig stored(*bridge);
    for (uint8_t attempt = 0; attempt < kAttempts; attempt++) {
        if (attempt > 0) {
            steamiSleepMs(kRetryMs);
        }
        if (!stored.load()) {
            return false;  // not valid JSON, or no answer: the zone is left as it is
        }
        if (!stored.isEmpty()) {
            break;
        }
    }
    if (stored.isEmpty() && !boardConfig->isEmpty()) {
        return false;
    }
    stored.setMagnetometerCalibration(mag->xOff, mag->yOff, mag->zOff, mag->xScale, mag->yScale,
                                      mag->zScale);
    for (uint8_t attempt = 0; attempt < kAttempts; attempt++) {
        if (attempt > 0) {
            steamiSleepMs(kRetryMs);
        }
        if (stored.save()) {
            boardConfig->setMagnetometerCalibration(mag->xOff, mag->yOff, mag->zOff, mag->xScale,
                                                    mag->yScale, mag->zScale);
            return true;
        }
        if (!SteamiConfig::saveErrorMayHaveEmptiedZone(stored.lastSaveError())) {
            return false;  // the zone was not touched
        }
    }
    return false;
}
