// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "SteamiBoard.h"

/// The file of the STeaMi USB drive: the DAPLink chip keeps it in its 8 MB external flash and
/// shows it under its 8.3 name. Works on every release, through the DAPLink bridge the board
/// shares (Steami.daplinkBridge()).
///
/// Every method but begin() writes to the external flash of the board: the file stays after a
/// reset and a new sketch. The config zone (board name, calibrations) is elsewhere and is not
/// touched. The USB drive lists the file as it was when the DAPLink chip started: unplug and
/// replug the board to see what the sketch wrote. Appending is slow: about 6 ms per byte.
class SteamiUsbFile {
   public:
    /// Stores the address of the board only; touches no hardware.
    explicit SteamiUsbFile(SteamiBoard& board = Steami);

    /// True when the DAPLink bridge answers. The other methods check it too: calling begin() is
    /// optional.
    bool begin();

    /// Renames the file (the content stays): `name` 1 to 8 characters, `ext` 0 to 3, lower case
    /// turned into upper case. Writes the name to the external flash and reads it back. False for
    /// a name the drive refuses (a space first, "*+,./:;<=>?[\]| or a control character), or when
    /// the bridge does not answer.
    bool setName(const char* name, const char* ext = "CSV");

    /// Appends `text` and a newline to the file. False when not all of it was written: the file
    /// is full, `text` holds a 0xFF byte, or the bridge does not answer.
    bool writeLine(const char* text);

    /// Erases the content of the file (the name stays) and checks that it is empty: about 0.4 s
    /// for a small file, up to 20 s for a full one. False when the bridge does not answer.
    bool clear();

   private:
    SteamiBoard* _board;
};
