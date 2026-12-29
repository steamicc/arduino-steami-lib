// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "SteamiDaplinkBridgeCore.h"
#include "SteamiDaplinkFlash_const.h"

// User file stored by the DAPLink chip in the 8 MB external flash, and
// shown on the STeaMi USB drive under its 8.3 name.
//
// This is the portable part. The class of a program is SteamiDaplinkFlash.
//
// Each method below keeps the bridge until it returns: a line is never mixed
// with the one of another fiber. read() gives it back between two sectors.
class SteamiDaplinkFlashCore {
   public:
    struct Filename {
        char name[DAPLINK_FLASH_FILENAME_LEN + 1];
        char ext[DAPLINK_FLASH_EXT_LEN + 1];
    };

    explicit SteamiDaplinkFlashCore(SteamiDaplinkBridgeCore& bridge);

    bool begin();

    // Filename management
    bool setFilename(const char* name, const char* ext);
    bool getFilename(Filename& filename);

    // Flash operations
    bool clearFlash(uint32_t timeoutMs = DAPLINK_FLASH_CLEAR_TIMEOUT_MS);
    size_t write(const uint8_t* data, size_t length);
    size_t write(const char* text);
    size_t writeLine(const char* text);

    // Read operations
    bool readSector(uint16_t sector, uint8_t* buf);
    size_t read(uint8_t* buf, size_t maxLen);

   private:
    using Exchange = SteamiDaplinkBridgeCore::Exchange;

    // Inside an Exchange.
    bool readFilename(Filename& filename);
    bool loadSector(uint16_t sector, uint8_t* buf);
    size_t append(const uint8_t* data, size_t length);
    // Clears the errors of past commands. False if the bridge does not answer.
    bool forgetErrors();
    // Waits for the end of the WRITE_DATA just sent. False if it failed.
    bool writeDone();

    SteamiDaplinkBridgeCore* _bridge;
};
