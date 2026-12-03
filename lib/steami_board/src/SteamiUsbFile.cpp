// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiUsbFile.h"

#include <SteamiDaplinkFlash.h>
#include <string.h>

SteamiUsbFile::SteamiUsbFile(SteamiBoard& board) : _board(&board) {}

bool SteamiUsbFile::begin() {
    return _board->daplinkBridge() != nullptr;
}

// The flash driver holds only the address of the bridge: one is built for each call, on the
// bridge of the board at that time (Steami.end() destroys it).

bool SteamiUsbFile::setName(const char* name, const char* ext) {
    SteamiDaplinkBridge* bridge = _board->daplinkBridge();
    if (bridge == nullptr) {
        return false;
    }
    SteamiDaplinkFlash flash(*bridge);
    return flash.setFilename(name, ext);
}

bool SteamiUsbFile::writeLine(const char* text) {
    if (text == nullptr) {
        return false;
    }
    SteamiDaplinkBridge* bridge = _board->daplinkBridge();
    if (bridge == nullptr) {
        return false;
    }
    SteamiDaplinkFlash flash(*bridge);
    return flash.writeLine(text) == strlen(text) + 1;
}

bool SteamiUsbFile::clear() {
    SteamiDaplinkBridge* bridge = _board->daplinkBridge();
    if (bridge == nullptr) {
        return false;
    }
    SteamiDaplinkFlash flash(*bridge);
    return flash.clearFlash();
}
