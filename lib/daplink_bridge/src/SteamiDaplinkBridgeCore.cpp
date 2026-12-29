// SPDX-License-Identifier: GPL-3.0-or-later
#include "SteamiDaplinkBridgeCore.h"

#include <SteamiTime.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>

namespace {

uint32_t readU32Le(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

}  // namespace

SteamiDaplinkBridgeCore::Exchange::Exchange(SteamiDaplinkBridgeCore& bridge) : _bridge(bridge) {
    // Fibers only switch while one sleeps: nobody comes between the test and the write.
    while (bridge._held) {
        steamiSleepMs(1);
    }
    bridge._held = true;
}

// ---------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------

bool SteamiDaplinkBridgeCore::begin() {
    Exchange exchange(*this);
    return i2cSend(nullptr, 0) && readId() == DAPLINK_BRIDGE_WHO_AM_I;
}

uint8_t SteamiDaplinkBridgeCore::deviceId() {
    Exchange exchange(*this);
    return readId();
}

uint8_t SteamiDaplinkBridgeCore::readId() {
    uint8_t id = 0;
    return readReg(DAPLINK_BRIDGE_CMD_WHO_AM_I, id) ? id : 0;
}

// ---------------------------------------------------------------------
// Status
// ---------------------------------------------------------------------

bool SteamiDaplinkBridgeCore::busy() {
    Exchange exchange(*this);
    return isBusy();
}

bool SteamiDaplinkBridgeCore::isBusy() {
    // A bridge that does not answer is not idle: treating a failed read as
    // "not busy" would let the next command race the current one.
    uint8_t status = 0;
    if (!readReg(DAPLINK_BRIDGE_REG_STATUS, status)) {
        return true;
    }
    // Nor is one whose STATUS lacks the bit its firmware always sets: this byte is not its status.
    // The bridge drops a command received while it is busy, without any error bit.
    if (_versionSupport == VersionSupport::Present &&
        (status & DAPLINK_BRIDGE_STATUS_VERSION) == 0) {
        return true;
    }
    return (status & DAPLINK_BRIDGE_STATUS_BUSY) != 0;
}

// ---------------------------------------------------------------------
// Firmware version
// ---------------------------------------------------------------------

bool SteamiDaplinkBridgeCore::firmwareVersion(SteamiDaplinkVersion& out) {
    Exchange exchange(*this);
    if (_versionSupport == VersionSupport::Unknown) {
        _versionSupport = probeVersion();
    }
    if (_versionSupport != VersionSupport::Present) {
        return false;
    }
    if (!readVersion(out)) {
        // Check STATUS again before the next GET_VERSION.
        _versionSupport = VersionSupport::Unknown;
        return false;
    }
    return true;
}

bool SteamiDaplinkBridgeCore::firmwareReleaseName(char* buf, size_t len) {
    if (buf == nullptr || len == 0) {
        return false;
    }
    buf[0] = '\0';  // never leave a stale or truncated name behind
    SteamiDaplinkVersion version = {0, 0};
    if (!firmwareVersion(version)) {
        return false;
    }
    int written = 0;
    if (version.release == 0) {
        written = snprintf(buf, len, "dev");
    } else {
        written = snprintf(buf, len, "%04lu-%02lu-%02lu.%lu",
                           static_cast<unsigned long>(version.date / 10000),
                           static_cast<unsigned long>((version.date / 100) % 100),
                           static_cast<unsigned long>(version.date % 100),
                           static_cast<unsigned long>(version.release));
    }
    if (written < 0 || static_cast<size_t>(written) >= len) {
        buf[0] = '\0';
        return false;
    }
    return true;
}

SteamiDaplinkBridgeCore::VersionSupport SteamiDaplinkBridgeCore::probeVersion() {
    // Older firmwares ignore GET_VERSION, then hold SCL low for up to
    // 500 ms on the read that follows: ask only a firmware that sets the
    // version bit of STATUS. A bridge that does not answer reads 0xFF,
    // BUSY included, so the bit only counts on an idle bridge. Wait for
    // a busy bridge to settle, as the config zone probe does; a bus error
    // or a bridge still busy after the timeout leaves the answer unknown.
    const uint32_t start = steamiMillis();
    uint8_t status = 0;
    while (true) {
        if (!readReg(DAPLINK_BRIDGE_REG_STATUS, status)) {
            return VersionSupport::Unknown;
        }
        if ((status & DAPLINK_BRIDGE_STATUS_BUSY) == 0) {
            break;
        }
        if ((steamiMillis() - start) > DAPLINK_BRIDGE_PROBE_TIMEOUT_MS) {
            return VersionSupport::Unknown;
        }
        steamiSleepMs(2);
    }
    return (status & DAPLINK_BRIDGE_STATUS_VERSION) != 0 ? VersionSupport::Present
                                                         : VersionSupport::Absent;
}

bool SteamiDaplinkBridgeCore::readVersion(SteamiDaplinkVersion& out) {
    // The firmware prepares the answer as soon as it gets the command,
    // busy or not.
    uint8_t reply[DAPLINK_BRIDGE_VERSION_LEN];
    if (!readRegs(DAPLINK_BRIDGE_CMD_GET_VERSION, reply, sizeof(reply)) ||
        memcmp(reply, "STM1", 4) != 0) {
        return false;
    }
    out.release = readU32Le(&reply[4]);
    out.date = readU32Le(&reply[8]);
    return true;
}

// ---------------------------------------------------------------------
// Config zone
// ---------------------------------------------------------------------

bool SteamiDaplinkBridgeCore::hasConfigZone() {
    Exchange exchange(*this);
    return supportsConfigZone();
}

bool SteamiDaplinkBridgeCore::supportsConfigZone() {
    if (_configZone == ConfigZoneSupport::Unknown) {
        // Every firmware that announces GET_VERSION has the config zone:
        // the probe is only needed for the older ones.
        if (_versionSupport == VersionSupport::Unknown) {
            _versionSupport = probeVersion();
        }
        _configZone = _versionSupport == VersionSupport::Present ? ConfigZoneSupport::Present
                                                                 : probeConfigZone();
    }
    return _configZone == ConfigZoneSupport::Present;
}

SteamiDaplinkBridgeCore::ConfigZoneSupport SteamiDaplinkBridgeCore::probeConfigZone() {
    // Ask for flash sector 0, a harmless read that every firmware accepts
    // with its 2-byte sector number. Firmwares without the config zone
    // only handle a 1-byte sector number and flag the request as failed;
    // newer ones read the sector without error. Reading the error
    // register clears it, so start from a clean state.
    //
    // Anything but a clean "no error" must keep the config commands away:
    // the firmwares without the zone lock up on them.
    uint8_t stale = 0;
    if (!waitNotBusy(DAPLINK_BRIDGE_PROBE_TIMEOUT_MS) ||
        !readReg(DAPLINK_BRIDGE_REG_ERROR, stale)) {
        return ConfigZoneSupport::Unknown;
    }

    const uint8_t frame[3] = {DAPLINK_BRIDGE_CMD_READ_SECTOR, 0x00, 0x00};
    if (!writeFrame(frame, sizeof(frame))) {
        return ConfigZoneSupport::Unknown;
    }
    switch (commandResult(DAPLINK_BRIDGE_PROBE_SETTLE_MS, DAPLINK_BRIDGE_PROBE_TIMEOUT_MS)) {
        case CommandResult::Ok:
            return ConfigZoneSupport::Present;
        case CommandResult::Failed:
            return ConfigZoneSupport::Absent;
        default:
            return ConfigZoneSupport::Unknown;
    }
}

bool SteamiDaplinkBridgeCore::clearConfig() {
    Exchange exchange(*this);
    if (!supportsConfigZone()) {
        return false;
    }
    if (!forgetErrors(DAPLINK_BRIDGE_CLEAR_TIMEOUT_MS)) {
        return false;
    }

    const uint8_t cmd = DAPLINK_BRIDGE_CMD_CLEAR_CONFIG;
    if (!writeFrame(&cmd, 1)) {
        return false;
    }
    steamiSleepMs(DAPLINK_BRIDGE_CLEAR_CONFIG_DELAY_MS);
    return commandDone(DAPLINK_BRIDGE_CONFIG_ERROR_READS, DAPLINK_BRIDGE_CLEAR_TIMEOUT_MS);
}

bool SteamiDaplinkBridgeCore::writeConfig(const uint8_t* data, size_t length, uint16_t offset) {
    if (length == 0) {
        return true;
    }
    constexpr size_t kSize = DAPLINK_BRIDGE_CONFIG_SIZE;
    if (offset >= kSize || length > kSize - offset) {
        return false;
    }
    Exchange exchange(*this);
    if (!supportsConfigZone()) {
        return false;
    }
    if (!forgetErrors(DAPLINK_BRIDGE_WRITE_TIMEOUT_MS)) {
        return false;
    }

    // Frame layout: [CMD | offsetHi | offsetLo | chunkLen | payload...]
    constexpr size_t kHeaderLen = 4;
    uint8_t buf[kHeaderLen + DAPLINK_BRIDGE_MAX_WRITE_CHUNK];

    size_t pos = 0;

    while (pos < length) {
        const size_t remaining = length - pos;

        const uint8_t chunkLen =
            static_cast<uint8_t>(std::min<size_t>(DAPLINK_BRIDGE_MAX_WRITE_CHUNK, remaining));

        const uint16_t curOffset = static_cast<uint16_t>(offset + pos);

        // The firmware waits for a full 32-byte frame before running the
        // command: pad the unused payload bytes with zeros.
        memset(buf, 0, sizeof(buf));

        buf[0] = DAPLINK_BRIDGE_CMD_WRITE_CONFIG;
        buf[1] = static_cast<uint8_t>((curOffset >> 8) & 0xFF);
        buf[2] = static_cast<uint8_t>(curOffset & 0xFF);
        buf[3] = chunkLen;

        memcpy(&buf[kHeaderLen], &data[pos], chunkLen);

        // Check every chunk: a failure is only visible until the next
        // command reaches the bridge.
        if (!writeFrame(buf, sizeof(buf))) {
            return false;
        }
        steamiSleepMs(DAPLINK_BRIDGE_WRITE_CONFIG_DELAY_MS);
        if (!commandDone(DAPLINK_BRIDGE_CONFIG_ERROR_READS, DAPLINK_BRIDGE_WRITE_TIMEOUT_MS)) {
            return false;
        }

        pos += chunkLen;
    }
    return true;
}

bool SteamiDaplinkBridgeCore::writeConfig(const char* str, uint16_t offset) {
    if (str == nullptr) {
        return false;
    }
    return writeConfig(reinterpret_cast<const uint8_t*>(str), strlen(str), offset);
}

size_t SteamiDaplinkBridgeCore::readConfig(uint8_t* result, size_t maxLen) {
    if (result == nullptr || maxLen == 0) {
        return 0;
    }
    Exchange exchange(*this);
    if (!supportsConfigZone()) {
        return 0;
    }

    // Each READ_CONFIG loads 256 bytes from `offset` into the bridge TX
    // buffer, and each I2C read returns that buffer from its first byte.
    // Reads are capped at 255 bytes, so walk the zone with one READ_CONFIG
    // per read. The offset may not pass CONFIG_SIZE - 256: near the end,
    // ask for the last block and skip the bytes already returned. That
    // reaches every byte but the very last one of the zone.
    constexpr uint16_t kLastOffset = DAPLINK_BRIDGE_CONFIG_SIZE - DAPLINK_BRIDGE_READ_CONFIG_LEN;
    const size_t limit = std::min<size_t>(maxLen, DAPLINK_BRIDGE_CONFIG_SIZE);
    uint8_t chunk[DAPLINK_BRIDGE_MAX_READ_LEN];

    size_t produced = 0;
    while (produced < limit) {
        const uint16_t offset = static_cast<uint16_t>(std::min<size_t>(produced, kLastOffset));
        const size_t skip = produced - offset;
        if (skip >= DAPLINK_BRIDGE_MAX_READ_LEN) {
            break;
        }
        const size_t want = std::min<size_t>(limit - produced, DAPLINK_BRIDGE_MAX_READ_LEN - skip);
        const uint8_t length = static_cast<uint8_t>(skip + want);

        if (!waitNotBusy(DAPLINK_BRIDGE_READ_TIMEOUT_MS)) {
            break;
        }

        const uint8_t frame[3] = {DAPLINK_BRIDGE_CMD_READ_CONFIG,
                                  static_cast<uint8_t>((offset >> 8) & 0xFF),
                                  static_cast<uint8_t>(offset & 0xFF)};
        if (!writeFrame(frame, sizeof(frame))) {
            break;
        }
        steamiSleepMs(DAPLINK_BRIDGE_READ_CONFIG_DELAY_MS);

        if (i2cReceive(chunk, length) != length) {
            break;
        }

        for (size_t i = skip; i < length; ++i) {
            // 0xFF marks the first unused byte of the zone.
            if (chunk[i] == 0xFF) {
                return produced;
            }
            result[produced++] = chunk[i];
        }
    }
    return produced;
}

// ---------------------------------------------------------------------
// Raw protocol
// ---------------------------------------------------------------------

bool SteamiDaplinkBridgeCore::waitReady(uint32_t timeoutMs) {
    return waitNotBusy(timeoutMs);
}

bool SteamiDaplinkBridgeCore::sendCommand(uint8_t cmd, const uint8_t* args, size_t argLen) {
    if (argLen > DAPLINK_BRIDGE_MAX_ARGS || (argLen > 0 && args == nullptr)) {
        return false;
    }
    uint8_t frame[1 + DAPLINK_BRIDGE_MAX_ARGS];
    frame[0] = cmd;
    if (argLen > 0) {
        memcpy(&frame[1], args, argLen);
    }
    return writeFrame(frame, 1 + argLen);
}

bool SteamiDaplinkBridgeCore::commandSucceeded(uint32_t settleMs, uint32_t timeoutMs) {
    return commandResult(settleMs, timeoutMs) == CommandResult::Ok;
}

bool SteamiDaplinkBridgeCore::commandDone(uint8_t errorReads, uint32_t timeoutMs) {
    // Not waitReady() first: the firmware forgets a failed write as soon as it gets another
    // command, STATUS included. It answers each read from its main loop, once the step in progress
    // is over: with enough answers, one of them comes after the end of the command.
    uint8_t errors = 0;
    return collectErrors(errorReads, timeoutMs, errors) && waitNotBusy(timeoutMs) && errors == 0;
}

bool SteamiDaplinkBridgeCore::forgetErrors(uint32_t timeoutMs) {
    uint8_t stale = 0;
    return waitNotBusy(timeoutMs) && collectErrors(1, timeoutMs, stale);
}

bool SteamiDaplinkBridgeCore::collectErrors(uint8_t count, uint32_t timeoutMs, uint8_t& errors) {
    const uint32_t start = steamiMillis();
    uint8_t answers = 0;
    while (answers < count) {
        uint8_t err = 0;
        // 0xFF: the firmware had no answer ready.
        if (readError(err) && err != 0xFF) {
            errors |= err;
            answers++;
        } else if ((steamiMillis() - start) > timeoutMs) {
            return false;
        } else {
            steamiSleepMs(2);
        }
    }
    return true;
}

bool SteamiDaplinkBridgeCore::readError(uint8_t& error) {
    return readReg(DAPLINK_BRIDGE_REG_ERROR, error);
}

size_t SteamiDaplinkBridgeCore::readResponse(uint8_t* buf, size_t length) {
    if (buf == nullptr || length == 0) {
        return 0;
    }
    return i2cReceive(buf, length);
}

// ---------------------------------------------------------------------
// I2C helpers
// ---------------------------------------------------------------------

bool SteamiDaplinkBridgeCore::readReg(uint8_t reg, uint8_t& value) {
    return readRegs(reg, &value, 1);
}

bool SteamiDaplinkBridgeCore::readRegs(uint8_t reg, uint8_t* buf, uint8_t len) {
    memset(buf, 0, len);
    // Retry while the bridge refuses the request: the F103 answers reads
    // from its main loop and NACKs for a while after sending a block.
    // Once the bridge took the request, reading the error register has
    // cleared it: a retry would only read the cleared value.
    const bool retryRead = reg != DAPLINK_BRIDGE_REG_ERROR;
    const uint32_t start = steamiMillis();
    while (true) {
        if (i2cSend(&reg, 1, false)) {
            if (i2cReceive(buf, len) == len) {
                return true;
            }
            if (!retryRead) {
                return false;
            }
        }
        if ((steamiMillis() - start) > DAPLINK_BRIDGE_REG_TIMEOUT_MS) {
            return false;
        }
        steamiSleepMs(2);
    }
}

bool SteamiDaplinkBridgeCore::writeFrame(const uint8_t* data, size_t len) {
    return i2cSend(data, len);
}

// ---------------------------------------------------------------------
// Status / error
// ---------------------------------------------------------------------

SteamiDaplinkBridgeCore::CommandResult SteamiDaplinkBridgeCore::commandResult(uint32_t settleMs,
                                                                              uint32_t timeoutMs) {
    // The firmware reports some failures only through the "last command
    // failed" bit of the error register, and clears that bit when it
    // receives the next command, a STATUS poll included. So send nothing
    // until the command has run: wait, read the error register first, and
    // only then check that the bridge is idle. Every command reports busy
    // until it has run, so an idle bridge proves the error register was
    // read after the command finished.
    steamiSleepMs(settleMs);
    uint8_t err = 0;
    if (!readReg(DAPLINK_BRIDGE_REG_ERROR, err)) {
        return CommandResult::Unknown;
    }
    uint8_t status = 0;
    if (!readReg(DAPLINK_BRIDGE_REG_STATUS, status)) {
        return CommandResult::Unknown;
    }
    if ((status & DAPLINK_BRIDGE_STATUS_BUSY) != 0) {
        // Still running: its outcome can no longer be read.
        waitNotBusy(timeoutMs);
        return CommandResult::Unknown;
    }
    return err == 0 ? CommandResult::Ok : CommandResult::Failed;
}

bool SteamiDaplinkBridgeCore::waitNotBusy(uint32_t timeoutMs) {
    const uint32_t start = steamiMillis();
    while (isBusy()) {
        if ((steamiMillis() - start) > timeoutMs) {
            return false;
        }
        steamiSleepMs(2);
    }
    return true;
}
