// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiMagnetometer.h"

#include <Arduino.h>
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
    return !save || steamiSaveMagnetometerCalibration(_handle.board());
}

bool steamiSaveMagnetometerCalibration(SteamiBoard& board) {
    SteamiLIS2MDL* mag = board.lis2mdl();
    if (mag == nullptr ||
        SteamiConfig::unturnedMagnetometerAxis(mag->xScale, mag->yScale, mag->zScale) != '\0') {
        return false;
    }
    SteamiConfig* config = board.config();
    if (config == nullptr) {
        return false;
    }
    // save() rewrites the whole zone: read it again so that the settings written since the board
    // read it are kept. An empty read is tried again (a failed read looks empty). After a save()
    // that may have erased the zone, memory holds the only copy of the settings: no read then.
    const bool zoneMayBeEmpty = SteamiConfig::saveErrorMayHaveEmptiedZone(config->lastSaveError());
    for (uint8_t attempt = 0; !zoneMayBeEmpty && attempt < kAttempts; attempt++) {
        if (attempt > 0) {
            delay(kRetryMs);
        }
        if (!config->load()) {
            return false;  // not valid JSON, or no answer: the zone is left as it is
        }
        if (!config->isEmpty()) {
            break;
        }
    }
    config->setMagnetometerCalibration(mag->xOff, mag->yOff, mag->zOff, mag->xScale, mag->yScale,
                                       mag->zScale);
    for (uint8_t attempt = 0; attempt < kAttempts; attempt++) {
        if (attempt > 0) {
            delay(kRetryMs);
        }
        if (config->save()) {
            return true;
        }
        if (!SteamiConfig::saveErrorMayHaveEmptiedZone(config->lastSaveError())) {
            return false;  // the zone was not touched
        }
    }
    return false;
}
