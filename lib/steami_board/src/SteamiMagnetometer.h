// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "SteamiBoard.h"
#include "SteamiHandle.h"
#include "SteamiTypes.h"

/// Magnetic field in microtesla: LIS2MDL on every release, shared with SteamiCompass.
class SteamiMagnetometer {
   public:
    /// Stores the address of the board only; touches no hardware.
    explicit SteamiMagnetometer(SteamiBoard& board = Steami);

    /// False, with one message, when the magnetometer does not answer. Idempotent.
    bool begin() { return _handle.begin(); }
    bool isAvailable() const { return _handle.isAvailable(); }
    SteamiStatus status() const { return _handle.status(); }
    const char* error() const { return _handle.error(); }
    const char* chip() const { return _handle.chip(); }

    /// Field in microtesla; NAN on every axis when unavailable or when the I2C read fails. The
    /// hard-iron offsets are removed only after a calibration (`cm` in the board config, or
    /// calibrate()): before that the field includes the board's own and can be much larger.
    SteamiVector read();
    float x() { return read().x; }
    float y() { return read().y; }
    float z() { return read().z; }

    /// Norm of read() in microtesla, NAN when unavailable.
    float strength();

    /// Min/max calibration over `seconds` (50 samples per second): turn the board in every
    /// direction meanwhile. Updates the shared driver; does nothing when unavailable or for 0.
    /// With `save`, the calibration is then written to the board config (`cm`), so that it is
    /// applied again after a reset: see steamiSaveMagnetometerCalibration(). True when the
    /// calibration was measured with every axis turned enough (and, with `save`, saved). False
    /// when unavailable, for 0, when a read failed during the calibration (nothing changed), when
    /// an axis was not turned enough (SteamiConfig::unturnedMagnetometerAxis(); the measure stays
    /// in the driver and nothing is saved), or when the save was refused. With or without `save`.
    bool calibrate(uint16_t seconds = 12, bool save = false);

   private:
    SteamiHandle _handle;
};

/// Writes the calibration of the shared LIS2MDL (its hard iron and soft iron, in LSB) to the
/// board config as `cm`, then saves the config zone: Steami.calibrate() applies it after the next
/// reset. Modifies the board. save() erases and rewrites the whole zone, so the zone is read
/// again first and its other settings (revision, name, other calibrations) are kept. True when
/// the zone was written. False, with the zone unchanged, when the LIS2MDL does not answer, when an
/// axis was not turned enough (SteamiConfig::unturnedMagnetometerAxis()), without a config zone,
/// when the zone does not hold valid JSON or cannot be read, or when it reads empty although the
/// board found settings in it; false too when save() failed (saved again when the zone may have
/// been erased). Same checks as the calibrate_magnetometer example of steami_config. Used by
/// SteamiMagnetometer::calibrate() and SteamiCompass::calibrate() with `save`.
bool steamiSaveMagnetometerCalibration(SteamiBoard& board = Steami);
