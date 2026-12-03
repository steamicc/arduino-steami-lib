// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiCompass.h"

#include <math.h>

namespace {

constexpr SteamiFunctionInfo kInfo = {SteamiFunction::COMPASS, "SteamiCompass", "compass",
                                      "Check the board or try another one.",
                                      "heading() will return NAN."};

}  // namespace

SteamiCompass::SteamiCompass(SteamiBoard& board) : _handle(board, kInfo), _accel(board) {}

bool SteamiCompass::begin() {
    if (!_handle.begin()) {
        return false;
    }
    if (_hasDeclination) {
        SteamiLIS2MDL* mag = driver();
        if (mag != nullptr) {
            mag->setDeclination(_declination);
        }
    }
    return true;
}

SteamiLIS2MDL* SteamiCompass::driver() {
    if (_handle.chipId() != SteamiChip::LIS2MDL) {
        return nullptr;
    }
    return _handle.board().lis2mdl();
}

float SteamiCompass::heading() {
    if (_handle.status() == SteamiStatus::NOT_STARTED) {
        begin();
    }
    if (!_handle.isAvailable()) {
        return NAN;
    }
    SteamiLIS2MDL* mag = driver();
    return mag == nullptr ? NAN : mag->headingFlatOnly();
}

float SteamiCompass::headingTiltCompensated() {
    if (_handle.status() == SteamiStatus::NOT_STARTED) {
        begin();
    }
    SteamiLIS2MDL* mag = _handle.isAvailable() ? driver() : nullptr;
    if (mag == nullptr) {
        return NAN;
    }
    // NAN on every axis when the accelerometer is unavailable or its read fails: the driver
    // then returns NAN too.
    const SteamiVector a = _accel.read();
    return mag->headingWithTiltCompensation(Vec3f{a.x, a.y, a.z});
}

const char* SteamiCompass::direction() {
    const float angle = heading();
    if (isnan(angle)) {
        return "";
    }
    SteamiLIS2MDL* mag = driver();
    return mag == nullptr ? "" : mag->directionLabel(angle);
}

bool SteamiCompass::calibrate(uint16_t seconds, bool save) {
    if (seconds == 0) {
        return false;  // no sample: min/max would wipe the offsets and scales
    }
    if (_handle.status() == SteamiStatus::NOT_STARTED) {
        begin();
    }
    SteamiLIS2MDL* mag = _handle.isAvailable() ? driver() : nullptr;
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

void SteamiCompass::setDeclination(float deg) {
    _declination = deg;
    _hasDeclination = true;
    if (_handle.isAvailable()) {
        SteamiLIS2MDL* mag = driver();
        if (mag != nullptr) {
            mag->setDeclination(deg);
        }
    }
}
