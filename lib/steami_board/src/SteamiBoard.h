// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <SteamiAPDS9960.h>
#include <SteamiBME280.h>
#include <SteamiBQ27441.h>
#include <SteamiConfig.h>
#include <SteamiDaplinkBridge.h>
#include <SteamiI2cDevice.h>
#include <SteamiISM330DL.h>
#include <SteamiLIS2MDL.h>
#include <SteamiLock.h>
#include <SteamiMCP23009E.h>
#include <SteamiPin.h>
#include <SteamiTarget.h>
#include <SteamiVL53L1X.h>
#include <SteamiWsenHids.h>
#include <SteamiWsenPads.h>
#include <stddef.h>
#include <stdint.h>

#include "SteamiDisplayBackend.h"
#include "SteamiGc9a01Backend.h"
#include "SteamiLazy.h"
#include "SteamiSsd1327Backend.h"
#include "SteamiTypes.h"

#ifndef STEAMI_TARGET_CODAL
#include <Print.h>
#include <SPI.h>
#include <Wire.h>
#endif

// The board layer is the same on Arduino and CODAL. SteamiBoardArduino.cpp and
// codal/source/SteamiBoardCodal.cpp hold what depends on the platform.

#if defined(ARDUINO) || defined(STEAMI_TARGET_CODAL)
/// Default logger on a real board: prints on the serial port, once a host has opened it (Arduino)
/// or once the program has called steami.serial.init() (CODAL).
void steamiSerialLog(const char* line);
/// False while steamiSerialLog() would lose the line.
bool steamiSerialLogOpen();
#define STEAMI_DEFAULT_LOGGER (&steamiSerialLog)
#else
#define STEAMI_DEFAULT_LOGGER (nullptr)
#endif

/// A pin of the board: its number on Arduino, the object of steami.io on CODAL.
#ifdef STEAMI_TARGET_CODAL
using SteamiBoardPin = codal::STM32Pin*;
#else
using SteamiBoardPin = uint32_t;
#endif

/// Pins used by the board layer.
struct SteamiBoardPins {
    SteamiBoardPin sda;
    SteamiBoardPin scl;
    SteamiBoardPin expanderReset;
    SteamiBoardPin expanderIrq;  // not attached: it shares EXTI line 0 with buttonMenu
    SteamiBoardPin buttonA;
    SteamiBoardPin buttonB;
    SteamiBoardPin buttonMenu;

    /// The pins of the STeaMi board.
    static SteamiBoardPins steami();
};

/// Board layer: release detection, shared drivers and coded messages.
/// Not copyable and not movable: the lazy slots copy raw bytes.
///
/// On CODAL, call it from fibers, after steami.init(). Several fibers may ask for a driver: one
/// begins it, the others wait. The logger must not call the board: the board waits for its return.
class SteamiBoard {
   public:
    /// The internal bus is resolved on first use, so a global stays constant-initialised.
    constexpr SteamiBoard() noexcept : _log(STEAMI_DEFAULT_LOGGER) {}

    /// Stores references and values only; touches no hardware.
    SteamiBoard(SteamiI2cBus& wire, const SteamiBoardPins& pins)
        : _wire(&wire), _pins(pins), _pinsReady(true), _log(STEAMI_DEFAULT_LOGGER) {}

    SteamiBoard(const SteamiBoard&) = delete;
    SteamiBoard& operator=(const SteamiBoard&) = delete;
    SteamiBoard(SteamiBoard&&) = delete;
    SteamiBoard& operator=(SteamiBoard&&) = delete;

    /// Detects the release once: forced value, then the board config, then the sensors.
    /// True unless the release stays UNKNOWN. Later calls make no I2C traffic.
    bool begin();

    /// Forces the release (highest precedence), without I2C traffic. UNKNOWN is the same as
    /// begin().
    bool begin(SteamiRelease forced);

    /// The release; detects it on the first call.
    SteamiRelease release();

    bool isV1c();

    /// True for V1A, V1B and V1AB.
    bool isV1ab();

    /// Where the release comes from (NONE when UNKNOWN); detects the release first.
    SteamiOrigin origin();

    /// The revision code read from the board config, valid or not; -1 when none was read (no
    /// config zone, no revision in it, release forced before any detection). Detects the
    /// release first.
    int32_t revision();

    /// True when the revision is valid and its schematic index is 0; detects the release first.
    bool isPrototype();

    /// Units digit of a valid revision (0 = prototype), 0xFF when there is no valid revision;
    /// detects the release first.
    uint8_t schematicIndex();

    /// "V1a", "V1b", "V1a/V1b", "V1c" or "unknown"; detects the release on the first call.
    const char* releaseName();

    /// True when a chip on this release serves the function; detects the release first.
    bool has(SteamiFunction f);

    /// The board config, loaded on the first call (the result is kept until end()), the same
    /// pointer afterwards; detection may already have loaded it. Works after a forced release
    /// too. nullptr when there is no config zone (older DAPLink firmware, no bridge, unreadable
    /// zone); no config command is sent to a firmware that predates it. Twin of MicroPython
    /// `Steami.config()`.
    SteamiConfig* config();

    /// The DAPLink bridge the board shares (the one config() reads through), built on the first
    /// call; nullptr when it does not answer, checked at each call. It is destroyed by end():
    /// call this again rather than keeping the pointer. SteamiUsbFile writes the file of the USB
    /// drive through it.
    SteamiDaplinkBridge* daplinkBridge();

    /// Builds the driver of a chip on the first call and begins it once; the result is cached.
    /// OK or NOT_RESPONDING for the nine I2C chips, NOT_STARTED for the displays and NONE.
    /// Detects the release first when that has not happened.
    SteamiStatus claim(SteamiChip c);

    /// Applies the config calibration of a chip once: claims the chip, loads the board config on
    /// demand and applies the temperature calibration (`tc`) of BME280, WSEN-HIDS and WSEN-PADS,
    /// the accelerometer offsets (`ca`) of ISM330DL, the hard and soft iron (`cm`) of LIS2MDL and
    /// the dB SPL offset (`mi`) of IMP34DT05. The microphone is not claimed: its calibration
    /// waits for its probe (SteamiMicrophone::begin() or steamiImp34dt05()), which calls this
    /// again, and a call before the probe is not counted as an attempt. True when a calibration
    /// was applied, now or on an earlier call; false for the other chips, a chip that does not
    /// answer, and a config without calibration for it.
    bool calibrate(SteamiChip c);

    /// True when a calibration was applied to the chip.
    bool calibrated(SteamiChip c) const;

    /// True when the slot of the chip is constructed, the two display panels included.
    bool built(SteamiChip c) const;

    /// The shared driver of a chip, nullptr unless claim() gives OK.
    SteamiBME280* bme280() { return claimed(SteamiChip::BME280, _bme280); }
    SteamiWsenHids* wsenHids() { return claimed(SteamiChip::WSEN_HIDS, _wsenHids); }
    SteamiWsenPads* wsenPads() { return claimed(SteamiChip::WSEN_PADS, _wsenPads); }
    SteamiAPDS9960* apds9960() { return claimed(SteamiChip::APDS9960, _apds9960); }
    SteamiISM330DL* ism330dl() { return claimed(SteamiChip::ISM330DL, _ism330dl); }
    SteamiLIS2MDL* lis2mdl() { return claimed(SteamiChip::LIS2MDL, _lis2mdl); }
    SteamiVL53L1X* vl53l1x() { return claimed(SteamiChip::VL53L1X, _vl53l1x); }
    SteamiBQ27441* bq27441() { return claimed(SteamiChip::BQ27441, _bq27441); }
    SteamiMCP23009E* mcp23009e() { return claimed(SteamiChip::MCP23009E, _mcp23009e); }

#ifndef STEAMI_TARGET_CODAL
    /// Prints the banner, the I2C chips of the release, the screen line "<chip> screen <state>"
    /// and the last message to `out`. The banner is always printed; the screen line unless the
    /// release is UNKNOWN and no backend was injected; the last message only when the logger did
    /// not deliver it. The screen line reads the cached display status and builds no slot.
    void printInfo(Print& out);
#endif

    /// Same list through the logger, without repeating the banner or the last message when the
    /// logger already delivered them.
    void printInfo();

    /// Sets where messages go; nullptr keeps the library silent. A logger set here counts as
    /// delivering every line; the default one only while Serial is started.
    void setLogger(void (*log)(const char* line));

    /// The last message reported, "" when nothing was reported.
    const char* lastError() const { return _lastError; }

    /// Stores "[STeaMi] <who>: <detail> (E<code>)" in lastError() and sends it to the logger the
    /// first time a (who, code) pair is seen. `who` must be a string that outlives the board
    /// (a literal).
    void report(const char* who, SteamiStatus s, const char* detail, uint8_t code);

    /// The pins this board uses.
    const SteamiBoardPins& pins();

    /// The I2C bus; begins it the first time.
    SteamiI2cBus& wire();

#ifndef STEAMI_TARGET_CODAL
    /// The internal SPI bus, the one of the display. Not begun: the driver of the display does it,
    /// and beginning it again would take back the D/C pin of the display. The bus of the edge
    /// connector is SPI.
    SPIClass& spi();
#endif

    /// The injected display backend, without detecting the release; otherwise the panel slot of
    /// the release (GC9A01 on V1c, SSD1327 on V1a/V1b), built but not begun; nullptr on an
    /// UNKNOWN release. Before beginDisplay(), the slot of the other panel is destroyed first;
    /// once it ran, the slot it began, even after a release forced since, until end().
    SteamiDisplayBackend* display();

    /// Injects a display backend (tests, an external panel) and destroys the panel slots, which
    /// nobody began yet. Ignored once beginDisplay() ran, until end().
    void setDisplayBackend(SteamiDisplayBackend& b);

    /// Begins display() once and caches the result: OK, NO_MEMORY (the backend did not begin) or
    /// UNKNOWN_BOARD (no backend). Reports nothing: the caller does, under its own name.
    SteamiStatus beginDisplay();

    /// Registers the microphone hooks (called by its probe once the driver runs): end() calls
    /// `stop`, and the calibration sets the dB offset of the driver through `setOffset`. Through
    /// pointers, so that the board does not link the microphone driver into sketches that do not
    /// use it.
    void attachMicrophone(void (*stop)(), void (*setOffset)(float));

    /// Stops the microphone when its probe registered a hook (and sets its dB offset back to 0
    /// when calibrate() set it), then destroys the slots, the panel slots included (their
    /// drivers free the frame buffer, the panel is not powered off), and forgets reported pairs
    /// and delivered lines, the injected display backend, the cached display status and the
    /// microphone hooks. The logger is kept.
    void end();

   private:
    static constexpr size_t MAX_REPORTED = 24;
    static constexpr size_t ERROR_SIZE = 256;  // the longest E11 line is about 220 bytes
    static constexpr size_t LINE_SIZE = 96;

    struct Reported {
        const char* who;
        uint8_t code;
    };

    // These run inside the lock: they never call a public method that takes it.
    void ensureDetected();
    void detect();
    SteamiStatus claimChip(SteamiChip c);
    bool beginExpander();
    SteamiDisplayBackend* displayBackend();
    bool detectFromConfig();
    bool ensureConfig();
    bool calibrateMicrophone();
    bool detectByProbe();
    bool readId(uint8_t address, uint8_t reg, uint8_t& id);
    void formatBanner(char* line, size_t size) const;
    void logBanner();

    bool deliver(const char* line);
    void printInfoTo(bool (*emit)(void* ctx, const char* line), void* ctx, bool toLogger);

    enum class ChipState : uint8_t { NOT_TRIED, OK, NOT_RESPONDING };
    static constexpr size_t I2C_CHIPS = 9;  // BME280 .. MCP23009E

    ChipState& stateOf(SteamiChip c);
    ChipState stateOf(SteamiChip c) const;

    template <typename T>
    T* claimed(SteamiChip c, SteamiLazy<T>& slot) {
        return claim(c) == SteamiStatus::OK ? slot.get() : nullptr;
    }

    SteamiI2cBus* _wire = nullptr;
    SteamiBoardPins _pins = {};
    bool _pinsReady = false;
    bool _begun = false;
    SteamiLock _lock;
    void (*_log)(const char* line);
    char _lastError[ERROR_SIZE] = {};
    bool _bannerDelivered = false;  // the logger delivered the current banner
    bool _errorDelivered = false;   // the logger delivered the current last error
    Reported _reported[MAX_REPORTED] = {};
    size_t _reportedCount = 0;

    bool _detected = false;
    SteamiRelease _release = SteamiRelease::UNKNOWN;
    SteamiOrigin _origin = SteamiOrigin::NONE;
    int32_t _revision = -1;
    bool _configWithoutRevision = false;  // a config zone was read, with no "rev"
    SteamiChip _probedChip = SteamiChip::NONE;
    SteamiLazy<SteamiDaplinkBridge> _bridge;
    SteamiLazy<SteamiConfig> _config;
    bool _configTried = false;         // ensureConfig() ran since begin()/end()
    uint16_t _calibrationTried = 0;    // bit per chip, set before the config is read
    uint16_t _calibrationApplied = 0;  // bit per chip
    static_assert(static_cast<unsigned>(SteamiChip::COUNT) <= 16,
                  "the calibration masks hold one bit per chip: widen them past 16 chips");
    ChipState _chipState[I2C_CHIPS] = {};
    SteamiLazy<SteamiBME280> _bme280;
    SteamiLazy<SteamiWsenHids> _wsenHids;
    SteamiLazy<SteamiWsenPads> _wsenPads;
    SteamiLazy<SteamiAPDS9960> _apds9960;
    SteamiLazy<SteamiISM330DL> _ism330dl;
    SteamiLazy<SteamiLIS2MDL> _lis2mdl;
    SteamiLazy<SteamiVL53L1X> _vl53l1x;
    SteamiLazy<SteamiBQ27441> _bq27441;
    SteamiLazy<SteamiMCP23009E> _mcp23009e;
    SteamiDisplayBackend* _displayInjected = nullptr;
    SteamiLazy<SteamiSsd1327Backend> _ssd1327;
    SteamiLazy<SteamiGc9a01Backend> _gc9a01;
    SteamiStatus _displayStatus = SteamiStatus::NOT_STARTED;
    void (*_microphoneStop)() = nullptr;
    void (*_microphoneSetOffset)(float) = nullptr;
};

extern SteamiBoard Steami;

/// Called by the registrar below; a second, different value makes begin() report E03.
void steamiForceRelease(SteamiRelease r);

/// Release forced via STEAMI_BOARD_V1A/V1B/V1C, or SteamiRelease::UNKNOWN when none.
SteamiRelease steamiForcedRelease();

#if (defined(STEAMI_BOARD_V1A) + defined(STEAMI_BOARD_V1B) + defined(STEAMI_BOARD_V1C)) > 1
#error "Define only one of STEAMI_BOARD_V1A, STEAMI_BOARD_V1B, STEAMI_BOARD_V1C."
#endif
#if defined(STEAMI_BOARD_V1C)
#define STEAMI_FORCED_RELEASE_ SteamiRelease::V1C
#elif defined(STEAMI_BOARD_V1B)
#define STEAMI_FORCED_RELEASE_ SteamiRelease::V1B
#elif defined(STEAMI_BOARD_V1A)
#define STEAMI_FORCED_RELEASE_ SteamiRelease::V1A
#endif
#ifdef STEAMI_FORCED_RELEASE_
namespace {
struct SteamiForcedReleaseRegistrar {
    SteamiForcedReleaseRegistrar() { steamiForceRelease(STEAMI_FORCED_RELEASE_); }
};
const SteamiForcedReleaseRegistrar steamiForcedReleaseRegistrar_;
}  // namespace
#endif

#if defined(STEAMI_NO_BOOT_EYES) && !defined(STEAMI_TARGET_CODAL)
#ifndef STEAMI_NO_BOOT_EYES_REGISTERED_
#define STEAMI_NO_BOOT_EYES_REGISTERED_
void steamiDisableBootEyes();
namespace {
struct SteamiNoBootEyesBoardRegistrar {
    SteamiNoBootEyesBoardRegistrar() { steamiDisableBootEyes(); }
};
const SteamiNoBootEyesBoardRegistrar steamiNoBootEyesBoardRegistrar_;
}  // namespace
#endif
#endif
