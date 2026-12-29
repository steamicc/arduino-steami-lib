// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "SteamiBoard.h"
#include "SteamiHandle.h"
#include "SteamiTypes.h"

/// The file of the STeaMi USB drive: the DAPLink chip keeps it in its 8 MB external flash and
/// shows it under its 8.3 name. Works on every release, through the DAPLink bridge the board
/// shares (Steami.daplinkBridge()).
///
/// setName(), writeLine() and clear() write to the external flash of the board: the file stays
/// after a reset and a new sketch. The config zone (board name, calibrations) is elsewhere and is
/// not touched. The USB drive lists the file as it was when the DAPLink chip started: unplug the
/// USB cable and the battery, then plug the board back in, to see what the sketch wrote.
/// Appending is slow: about 6 ms per byte.
class SteamiUsbFile {
   public:
    /// Stores the address of the board only; touches no hardware.
    explicit SteamiUsbFile(SteamiBoard& board = Steami);

    /// False, with one message (E10), when the DAPLink bridge does not answer. Idempotent; the
    /// other methods call it on first use, and after a failure they return false without any bus
    /// traffic.
    bool begin() { return _handle.begin(); }
    bool isAvailable() const { return _handle.isAvailable(); }
    SteamiStatus status() const { return _handle.status(); }
    const char* error() const { return _handle.error(); }
    const char* chip() const { return _handle.chip(); }

    /// Renames the file (the content stays): `name` 1 to 8 characters, `ext` 0 to 3, lower case
    /// turned into upper case. Writes the name to the external flash and reads it back. False for
    /// a name the drive refuses (a space first, "*+,./:;<=>?[\]| or a control character), or when
    /// unavailable.
    bool setName(const char* name, const char* ext = "CSV");

    /// Appends `text` and a newline to the file. False when not all of it was written: the file
    /// is full, `text` holds a 0xFF byte, or unavailable.
    bool writeLine(const char* text);

    /// True when the file holds nothing, for example to write a header only once. False when it
    /// holds something, when its start cannot be read, or when unavailable.
    bool isEmpty();

    /// Erases the content of the file (the name stays) and checks that it is empty: about 0.4 s
    /// for a small file, up to 20 s for a full one. False when unavailable.
    bool clear();

   private:
    /// The bridge of the board, nullptr when unavailable.
    SteamiDaplinkBridge* bridge();

    SteamiHandle _handle;
};
