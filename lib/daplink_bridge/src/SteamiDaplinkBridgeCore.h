// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <SteamiI2cDevice.h>
#include <stddef.h>
#include <stdint.h>

#include "SteamiDaplinkBridge_const.h"

// DAPLink firmware version: release N of the release "YYYY-MM-DD.N" and the
// build date YYYYMMDD (20261125). A local build has release 0 and date 0.
struct SteamiDaplinkVersion {
    uint32_t release;
    uint32_t date;
};

// I2C bridge of the DAPLink chip (STM32F103): its version, the config zone and, for
// SteamiDaplinkFlash, the user file.
//
// This is the portable part: protocol and state. The class of a sketch is SteamiDaplinkBridge, on
// top of it.
//
// The bridge runs one command at a time and keeps one answer. A command and its answer make an
// Exchange: on a platform with several fibers, the others wait for its end to use the bridge, and
// run meanwhile.
class SteamiDaplinkBridgeCore : private SteamiI2cDevice {
   public:
    explicit SteamiDaplinkBridgeCore(SteamiI2cBus& bus,
                                     uint8_t address = DAPLINK_BRIDGE_DEFAULT_ADDR)
        : SteamiI2cDevice(bus, address) {}

    // --- Lifecycle ---
    bool begin();
    uint8_t deviceId();

    // --- Status ---
    // True while the bridge runs a command, or when it does not answer.
    bool busy();

    // --- Firmware version ---
    // Only the DAPLink firmwares that announce it in STATUS answer the
    // version: the driver never asks the others, which would hold the I2C
    // bus for up to 500 ms. False for those firmwares, and when the bridge
    // does not answer, stays busy for more than 500 ms or sends an answer
    // without the 'STM1' mark.
    // Whether the firmware announces it is checked once, when STATUS reads
    // cleanly; the version itself is read at each call.
    bool firmwareVersion(SteamiDaplinkVersion& out);
    // "2026-11-29.5", or "dev" for a local build (release 0). False, with
    // an empty `buf`, when the version is unknown or `buf` cannot hold the
    // name and its '\0'. 24 bytes hold any name.
    bool firmwareReleaseName(char* buf, size_t len);

    // --- Config zone (1 KB persistent storage in F103 internal flash) ---
    // DAPLink firmwares older than the config zone (e.g. the 2024
    // release_letssteam builds) lock up when they receive a config command
    // with arguments. Every config method checks hasConfigZone() first and
    // fails without sending anything when the firmware lacks the zone.
    bool hasConfigZone();
    bool clearConfig();
    bool writeConfig(const uint8_t* data, size_t length, uint16_t offset = 0);
    bool writeConfig(const char* str, uint16_t offset = 0);
    size_t readConfig(uint8_t* result, size_t maxLen);

    // --- Raw protocol, for drivers built on the bridge (daplink_flash) ---
    // Holds the bridge for its lifetime. While one exists, call only the
    // methods below: the ones above open their own, and would wait forever.
    class Exchange {
       public:
        explicit Exchange(SteamiDaplinkBridgeCore& bridge);
        ~Exchange() { _bridge._held = false; }
        Exchange(const Exchange&) = delete;
        Exchange& operator=(const Exchange&) = delete;

       private:
        SteamiDaplinkBridgeCore& _bridge;
    };
    // hasConfigZone(), inside an Exchange.
    bool supportsConfigZone();
    // Wait until the bridge is idle. False after `timeoutMs`.
    bool waitReady(uint32_t timeoutMs);
    // Send [cmd | args...]. The firmware runs a command once it has
    // received all its argument bytes: pass exactly the count it expects
    // (at most DAPLINK_BRIDGE_MAX_ARGS).
    bool sendCommand(uint8_t cmd, const uint8_t* args = nullptr, size_t argLen = 0);
    // Wait `settleMs` for the command just sent to run, then report
    // whether it is known to have succeeded. Send nothing in between: the
    // firmware forgets some failures as soon as it gets another command.
    bool commandSucceeded(uint32_t settleMs, uint32_t timeoutMs);
    // For the commands that erase or write a flash memory, right after they were sent and their
    // settle delay: read the error register until `errorReads` answers came, then wait until the
    // bridge is idle. True if no answer had an error bit. A read that fails, or gives 0xFF (no
    // answer ready), is done again until `timeoutMs`.
    bool commandDone(uint8_t errorReads, uint32_t timeoutMs);
    // Wait until the bridge is idle, then clear its error register: the errors of earlier commands
    // would pass for those of the next one.
    bool forgetErrors(uint32_t timeoutMs);
    // Read the error register, which clears it. False if the bridge did
    // not answer.
    bool readError(uint8_t& error);
    // Read `length` bytes of the answer the last command left in the
    // bridge TX buffer, from its first byte. Returns the count read.
    // Reading STATUS or ERROR replaces that answer: wait with a delay
    // rather than waitReady() before calling this.
    size_t readResponse(uint8_t* buf, size_t length);

   private:
    enum class ConfigZoneSupport : uint8_t { Unknown, Present, Absent };
    enum class VersionSupport : uint8_t { Unknown, Present, Absent };
    enum class CommandResult : uint8_t { Ok, Failed, Unknown };

    bool _held = false;  // an Exchange exists
    ConfigZoneSupport _configZone = ConfigZoneSupport::Unknown;
    // The version itself is not kept: 8 more bytes per bridge would push
    // sizeof(SteamiBoard) past its budget.
    VersionSupport _versionSupport = VersionSupport::Unknown;

    ConfigZoneSupport probeConfigZone();
    VersionSupport probeVersion();
    bool readVersion(SteamiDaplinkVersion& out);

    // I2C helpers
    uint8_t readId();
    bool isBusy();
    bool readReg(uint8_t reg, uint8_t& value);
    bool readRegs(uint8_t reg, uint8_t* buf, uint8_t len);
    bool writeFrame(const uint8_t* data, size_t len);

    // Status / error
    CommandResult commandResult(uint32_t settleMs, uint32_t timeoutMs);
    // Add up the error bits of `count` answers. False when they did not come before `timeoutMs`.
    bool collectErrors(uint8_t count, uint32_t timeoutMs, uint8_t& errors);
    bool waitNotBusy(uint32_t timeoutMs);
};
