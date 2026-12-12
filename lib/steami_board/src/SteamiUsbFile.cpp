// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiUsbFile.h"

#include <SteamiDaplinkFlash.h>
#include <string.h>

namespace {

bool probeBridge(SteamiBoard& board) {
    return board.daplinkBridge() != nullptr;
}

constexpr SteamiFunctionInfo kInfo = {SteamiFunction::USB_FILE,
                                      "SteamiUsbFile",
                                      "bridge",
                                      "Check the board or update its DAPLink firmware.",
                                      "writeLine() will return false.",
                                      &probeBridge};

}  // namespace

SteamiUsbFile::SteamiUsbFile(SteamiBoard& board) : _handle(board, kInfo) {}

// The flash driver holds only the address of the bridge: one is built for each call, on the
// bridge of the board at that time (Steami.end() destroys it).
SteamiDaplinkBridge* SteamiUsbFile::bridge() {
    if (!_handle.ready()) {
        return nullptr;
    }
    return _handle.board().daplinkBridge();
}

bool SteamiUsbFile::setName(const char* name, const char* ext) {
    SteamiDaplinkBridge* b = bridge();
    if (b == nullptr) {
        return false;
    }
    SteamiDaplinkFlash flash(*b);
    return flash.setFilename(name, ext);
}

bool SteamiUsbFile::writeLine(const char* text) {
    if (text == nullptr) {
        return false;
    }
    SteamiDaplinkBridge* b = bridge();
    if (b == nullptr) {
        return false;
    }
    SteamiDaplinkFlash flash(*b);
    return flash.writeLine(text) == strlen(text) + 1;
}

bool SteamiUsbFile::isEmpty() {
    SteamiDaplinkBridge* b = bridge();
    if (b == nullptr) {
        return false;
    }
    SteamiDaplinkFlash flash(*b);
    uint8_t sector[DAPLINK_FLASH_SECTOR_SIZE];
    return flash.readSector(0, sector) && sector[0] == 0xFF;
}

bool SteamiUsbFile::clear() {
    SteamiDaplinkBridge* b = bridge();
    if (b == nullptr) {
        return false;
    }
    SteamiDaplinkFlash flash(*b);
    return flash.clearFlash();
}
