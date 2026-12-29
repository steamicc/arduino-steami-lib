// SPDX-License-Identifier: GPL-3.0-or-later
#include "SteamiDaplinkFlashCore.h"

#include <SteamiTime.h>
#include <ctype.h>
#include <string.h>

#include <algorithm>

namespace {

// DAPLink filename_valid(), restricted to ASCII: no lower case, no control
// character and none of "*+,./:;<=>?[\]|.
bool filenameCharValid(uint8_t c) {
    if (c < 0x20 || c >= 0x7F || (c >= 'a' && c <= 'z')) {
        return false;
    }
    return strchr("\"*+,./:;<=>?[\\]|", c) == nullptr;
}

// Copy `src` upper-cased into a `width`-byte field padded with spaces.
bool packField(const char* src, uint8_t* dst, size_t width) {
    const size_t len = strlen(src);
    if (len > width) {
        return false;
    }
    for (size_t i = 0; i < width; ++i) {
        const uint8_t c =
            i < len ? static_cast<uint8_t>(toupper(static_cast<unsigned char>(src[i]))) : ' ';
        if (!filenameCharValid(c)) {
            return false;
        }
        dst[i] = c;
    }
    return true;
}

// Copy a space-padded field into a NUL-terminated string without the padding.
void unpackField(const uint8_t* src, char* dst, size_t width) {
    size_t len = width;
    while (len > 0 && src[len - 1] == ' ') {
        len--;
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
}

}  // namespace

SteamiDaplinkFlashCore::SteamiDaplinkFlashCore(SteamiDaplinkBridgeCore& bridge)
    : _bridge(&bridge) {}

bool SteamiDaplinkFlashCore::begin() {
    return _bridge->begin();
}

// --------------------------------------------------
// Filename management
// --------------------------------------------------

bool SteamiDaplinkFlashCore::setFilename(const char* name, const char* ext) {
    if (name == nullptr || ext == nullptr || name[0] == '\0') {
        return false;
    }
    uint8_t packed[DAPLINK_FLASH_FILENAME_LEN + DAPLINK_FLASH_EXT_LEN];
    if (!packField(name, packed, DAPLINK_FLASH_FILENAME_LEN) ||
        !packField(ext, packed + DAPLINK_FLASH_FILENAME_LEN, DAPLINK_FLASH_EXT_LEN)) {
        return false;
    }

    Exchange exchange(*_bridge);
    if (!forgetErrors() ||
        !_bridge->sendCommand(DAPLINK_FLASH_CMD_SET_FILENAME, packed, sizeof(packed)) ||
        !_bridge->waitReady(DAPLINK_FLASH_TIMEOUT_MS)) {
        return false;
    }
    uint8_t err = 0;
    if (!_bridge->readError(err) || err != 0) {
        return false;
    }

    // A flash failure is reported through an error bit that the STATUS
    // polls above already cleared: read the name back instead.
    Filename expected;
    Filename stored;
    unpackField(packed, expected.name, DAPLINK_FLASH_FILENAME_LEN);
    unpackField(packed + DAPLINK_FLASH_FILENAME_LEN, expected.ext, DAPLINK_FLASH_EXT_LEN);
    return readFilename(stored) && strcmp(stored.name, expected.name) == 0 &&
           strcmp(stored.ext, expected.ext) == 0;
}

bool SteamiDaplinkFlashCore::getFilename(Filename& filename) {
    Exchange exchange(*_bridge);
    return readFilename(filename);
}

bool SteamiDaplinkFlashCore::readFilename(Filename& filename) {
    filename.name[0] = '\0';
    filename.ext[0] = '\0';

    if (!_bridge->waitReady(DAPLINK_FLASH_TIMEOUT_MS) ||
        !_bridge->sendCommand(DAPLINK_FLASH_CMD_GET_FILENAME)) {
        return false;
    }
    steamiSleepMs(DAPLINK_FLASH_RESPONSE_DELAY_MS);

    uint8_t raw[DAPLINK_FLASH_FILENAME_LEN + DAPLINK_FLASH_EXT_LEN];
    if (_bridge->readResponse(raw, sizeof(raw)) != sizeof(raw)) {
        return false;
    }
    // An erased filename sector reads 0xFF: no name was ever set.
    if (raw[0] == 0xFF) {
        return false;
    }
    unpackField(raw, filename.name, DAPLINK_FLASH_FILENAME_LEN);
    unpackField(raw + DAPLINK_FLASH_FILENAME_LEN, filename.ext, DAPLINK_FLASH_EXT_LEN);
    return true;
}

// --------------------------------------------------
// Flash operations
// --------------------------------------------------

bool SteamiDaplinkFlashCore::clearFlash(uint32_t timeoutMs) {
    Exchange exchange(*_bridge);
    if (!_bridge->waitReady(DAPLINK_FLASH_TIMEOUT_MS) ||
        !_bridge->sendCommand(DAPLINK_FLASH_CMD_CLEAR_FLASH)) {
        return false;
    }
    // The F103 does nothing else until the erase is over: it answers the
    // STATUS polls once it is done.
    if (!_bridge->waitReady(timeoutMs)) {
        return false;
    }
    // CLEAR_FLASH reports no error: check that the file is now empty.
    uint8_t sector[DAPLINK_FLASH_SECTOR_SIZE];
    return loadSector(0, sector) && sector[0] == 0xFF;
}

size_t SteamiDaplinkFlashCore::write(const uint8_t* data, size_t length) {
    if (data == nullptr) {
        return 0;
    }
    Exchange exchange(*_bridge);
    return forgetErrors() ? append(data, length) : 0;
}

bool SteamiDaplinkFlashCore::forgetErrors() {
    // Reading the error register clears it.
    uint8_t stale = 0;
    return _bridge->waitReady(DAPLINK_FLASH_TIMEOUT_MS) && _bridge->readError(stale);
}

bool SteamiDaplinkFlashCore::writeDone() {
    // Not waitReady() first: the firmware forgets a failed flash write as soon as it gets another
    // command, STATUS included. It answers each read at its next 30 ms tick and runs one step of
    // the write per tick, so a fixed count of answers covers every step, however slow the chip is.
    const uint32_t start = steamiMillis();
    uint8_t errors = 0;
    uint8_t answers = 0;
    while (answers < DAPLINK_FLASH_WRITE_ERROR_READS) {
        uint8_t err = 0;
        // 0xFF: the firmware had no answer ready.
        if (_bridge->readError(err) && err != 0xFF) {
            errors |= err;
            answers++;
        } else if ((steamiMillis() - start) > DAPLINK_FLASH_TIMEOUT_MS) {
            return false;
        } else {
            steamiSleepMs(2);
        }
    }
    return _bridge->waitReady(DAPLINK_FLASH_TIMEOUT_MS) && errors == 0;
}

size_t SteamiDaplinkFlashCore::append(const uint8_t* data, size_t length) {
    uint8_t args[DAPLINK_FLASH_WRITE_ARGS];
    size_t written = 0;

    while (written < length) {
        size_t chunk = std::min<size_t>(DAPLINK_FLASH_MAX_WRITE_CHUNK, length - written);
        // 0xFF marks the end of the file and cannot be stored: stop there.
        const void* end = memchr(data + written, 0xFF, chunk);
        if (end != nullptr) {
            chunk = static_cast<const uint8_t*>(end) - (data + written);
        }
        if (chunk == 0) {
            break;
        }

        // The firmware runs WRITE_DATA once it has all 31 argument bytes.
        memset(args, 0, sizeof(args));
        args[0] = static_cast<uint8_t>(chunk);
        memcpy(&args[1], data + written, chunk);

        if (!_bridge->waitReady(DAPLINK_FLASH_TIMEOUT_MS) ||
            !_bridge->sendCommand(DAPLINK_FLASH_CMD_WRITE_DATA, args, sizeof(args)) ||
            !writeDone()) {
            break;
        }
        written += chunk;
    }
    return written;
}

size_t SteamiDaplinkFlashCore::write(const char* text) {
    if (text == nullptr) {
        return 0;
    }
    return write(reinterpret_cast<const uint8_t*>(text), strlen(text));
}

size_t SteamiDaplinkFlashCore::writeLine(const char* text) {
    if (text == nullptr) {
        return 0;
    }
    const size_t len = strlen(text);
    const uint8_t* line = reinterpret_cast<const uint8_t*>(text);
    const uint8_t newline = '\n';
    Exchange exchange(*_bridge);
    if (!forgetErrors()) {
        return 0;
    }
    const size_t written = append(line, len);
    if (written != len) {
        return written;
    }
    return written + append(&newline, 1);
}

// --------------------------------------------------
// Read operations
// --------------------------------------------------

bool SteamiDaplinkFlashCore::readSector(uint16_t sector, uint8_t* buf) {
    if (buf == nullptr || sector >= DAPLINK_FLASH_MAX_SECTORS) {
        return false;
    }
    Exchange exchange(*_bridge);
    return loadSector(sector, buf);
}

bool SteamiDaplinkFlashCore::loadSector(uint16_t sector, uint8_t* buf) {
    const uint8_t args[2] = {static_cast<uint8_t>(sector >> 8),
                             static_cast<uint8_t>(sector & 0xFF)};
    // Firmwares without the config zone refuse 2-byte sector numbers and
    // prepare no answer: reading 256 bytes then could leave the bus stuck,
    // so such a request is never sent.
    if (!_bridge->waitReady(DAPLINK_FLASH_TIMEOUT_MS) || !_bridge->supportsConfigZone() ||
        !_bridge->sendCommand(DAPLINK_FLASH_CMD_READ_SECTOR, args, sizeof(args))) {
        return false;
    }
    steamiSleepMs(DAPLINK_FLASH_RESPONSE_DELAY_MS);

    if (_bridge->readResponse(buf, DAPLINK_FLASH_SECTOR_SIZE) != DAPLINK_FLASH_SECTOR_SIZE) {
        return false;
    }
    // A failed READ_SECTOR leaves no answer to read but sets an error bit.
    uint8_t err = 0;
    return _bridge->readError(err) && err == 0;
}

size_t SteamiDaplinkFlashCore::read(uint8_t* buf, size_t maxLen) {
    if (buf == nullptr) {
        return 0;
    }
    uint8_t sector[DAPLINK_FLASH_SECTOR_SIZE];
    size_t produced = 0;

    for (uint16_t s = 0; s < DAPLINK_FLASH_MAX_SECTORS && produced < maxLen; ++s) {
        if (!readSector(s, sector)) {
            break;
        }
        for (size_t i = 0; i < DAPLINK_FLASH_SECTOR_SIZE; ++i) {
            // The file ends at the first 0xFF.
            if (sector[i] == 0xFF || produced >= maxLen) {
                return produced;
            }
            buf[produced++] = sector[i];
        }
    }
    return produced;
}
