// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <SteamiI2cDevice.h>
#include <stdint.h>

#include "SteamiBQ27441_const.h"

namespace bq27441_detail {
template <typename T>
inline T clamp(T x, T a, T b) {
    if (x < a) {
        return a;
    }
    if (x > b) {
        return b;
    }
    return x;
}

// Extended data flash is paginated in 32-byte blocks: writeExtendedData()
// selects the page once via `offset / 32`, then indexes inside it via
// `(offset % 32) + i`. A write must therefore fit in the page that holds
// its first byte. One that crosses the boundary (e.g. offset = 31,
// length = 2) would index past the BLOCKDATA window into the checksum /
// extended command region and silently corrupt unrelated state.
//
// Kept as a pure function so the native tests can lock the rule without
// reaching into the private writeExtendedData().
inline bool isExtendedDataWriteInRange(uint16_t offset, uint16_t length) {
    constexpr uint16_t kBlockSize = 32;
    if (length > kBlockSize) {
        return false;
    }
    return static_cast<uint16_t>(offset % kBlockSize) + length <= kBlockSize;
}
}  // namespace bq27441_detail

// BQ27441 — Texas Instruments battery fuel gauge, I2C.
//
// This is the portable part: registers, configuration mode and state. The class of a sketch is
// SteamiBQ27441, on top of it, which adds the GPOUT pin.
class SteamiBQ27441Core : private SteamiI2cDevice {
   public:
    // Parameters for the current() function, to specify which current to read
    // current_measure types
    enum class CurrentMeasureType : uint8_t {
        AVG = 0,   // Average Current (DEFAULT)
        STBY = 1,  // Standby Current
        MAX = 2    // Max Current
    };

    // Parameters for the capacity() function, to specify which capacity to read
    enum class CapacityMeasureType : uint8_t {
        REMAIN = 0,      // Remaining Capacity (DEFAULT)
        FULL = 1,        // Full Capacity
        AVAIL = 2,       // Available Capacity
        AVAIL_FULL = 3,  // Full Available Capacity
        REMAIN_F = 4,    // Remaining Capacity Filtered
        REMAIN_UF = 5,   // Remaining Capacity Unfiltered
        FULL_F = 6,      // Full Capacity Filtered
        FULL_UF = 7,     // Full Capacity Unfiltered
        DESIGN = 8       // Design Capacity
    };

    // Parameters for the soc() function
    enum class SocMeasureType : uint8_t {
        FILTERED = 0,   // State of Charge Filtered (DEFAULT)
        UNFILTERED = 1  // State of Charge Unfiltered
    };

    // Parameters for the soh() function
    enum class SohMeasureType : uint8_t {
        PERCENT = 0,  // State of Health Percentage (DEFAULT)
        SOH_STAT = 1  // State of Health Status Bits
    };

    // Parameters for the temperature() function
    enum class TempMeasureType : uint8_t {
        BATTERY = 0,       // Battery Temperature (DEFAULT)
        INTERNAL_TEMP = 1  // Internal IC Temperature
    };

    explicit SteamiBQ27441Core(SteamiI2cBus& bus, uint16_t capacity_mAh = LIPO_BATTERY_CAPACITY,
                               uint8_t address = BQ27441_I2C_ADDRESS)
        : SteamiI2cDevice(bus, address), _capacity_mAh(capacity_mAh) {}

    int16_t currentAverage();
    uint8_t stateOfCharge();
    uint8_t stateOfHealth();
    uint16_t voltageMv();
    float temperature(TempMeasureType temp_measure_type = TempMeasureType::BATTERY);
    uint16_t capacityFull();
    uint16_t capacityRemaining();
    int16_t power();
    float temperatureK(TempMeasureType temp_measure_type = TempMeasureType::BATTERY);
    uint16_t temperatureDk(TempMeasureType temp_measure_type = TempMeasureType::BATTERY);

    uint16_t setCapacity(uint16_t capacity);
    bool setGpoutPolarity(bool active_high);

    uint16_t gpoutPolarity();
    uint16_t gpoutFunction();

    uint16_t deviceId();
    bool dataReady();

    bool sealed();

    // --- Detailed readings (same names as the MicroPython driver) ---
    int16_t current(CurrentMeasureType current_measure_type = CurrentMeasureType::AVG);
    int16_t capacity(CapacityMeasureType capacity_measure_type = CapacityMeasureType::REMAIN);
    uint16_t soc(SocMeasureType soc_measure_type = SocMeasureType::FILTERED);
    uint16_t soh(SohMeasureType soh_measure_type = SohMeasureType::PERCENT);
    // Raw Flags() word (BQ27441_FLAG_* bits).
    uint16_t flags();

    // --- State-of-charge alerts on GPOUT ---
    // SOC1 and SOCF thresholds, in percent (0..100). The setters clamp to
    // 0..100 and return false when the gauge refuses the write.
    uint16_t soc1SetThreshold();
    uint16_t soc1ClearThreshold();
    bool setSoc1Thresholds(int set_soc, int clear_soc);
    uint16_t socfSetThreshold();
    uint16_t socfClearThreshold();
    bool setSocfThresholds(int set_socf, int clear_socf);
    bool socFlag();
    bool socfFlag();
    // SOC_INT step, in percent, between two GPOUT pulses.
    uint16_t sociDelta();
    bool setSociDelta(int delta);
    bool pulseGpout();
    // true selects BAT_LOW on GPOUT, false SOC_INT.
    bool setGpoutFunction(bool gpout_function);

    // --- Configuration and control ---
    // enterConfig(true) opens a user session when it returns true: the
    // setters then write without entering or leaving the configuration
    // mode themselves, until exitConfig() ends the session. A failed
    // enterConfig(true) opens no session.
    bool enterConfig(bool user_control);
    bool exitConfig(bool resim = true);
    bool seal();
    bool unseal();
    bool reset();
    bool softReset();

   protected:
    // begin(), powerOn() and powerOff() without the GPOUT pin: each platform makes its own of them.
    // Nothing here ends a powerOffChip().
    bool beginChip();
    void powerOnChip();
    void powerOffChip();

    // The two steps of beginChip().
    bool isValidDevice();
    bool applyCapacity();

   private:
    uint16_t _capacity_mAh;
    bool _user_config_control = false;
    bool _seal_flag = false;

    uint16_t readTemperatureDk(TempMeasureType temp_measure_type = TempMeasureType::BATTERY);
    uint16_t controlStatus();
    bool waitInitialised();
    bool openSeal();
    uint16_t opConfig();
    bool readOpConfig(uint16_t& value);
    uint16_t writeOpConfig(uint16_t value);
    int16_t readWord(uint8_t sub_address);
    uint16_t readControlWord(uint16_t function);
    bool sendControlWord(uint16_t function);
    uint16_t executeControlWord(uint16_t function);
    uint16_t blockDataControl();
    uint16_t blockDataClass(uint16_t id);
    bool blockDataOffset(uint16_t offset);
    bool blockDataChecksum(uint8_t& out);
    uint16_t readBlockData(uint16_t offset);
    uint16_t writeBlockData(uint16_t offset, uint16_t data);
    uint16_t writeBlockChecksum(uint8_t csum);
    bool computeBlockChecksum(uint8_t& out);
    uint16_t readExtendedData(uint16_t class_id, uint16_t offset);
    uint16_t writeExtendedData(uint16_t class_id, uint16_t offset, const uint8_t* data,
                               uint16_t length);
    bool readReg(uint8_t sub_address, uint8_t* buf, uint16_t count);
    bool writeReg(uint8_t sub_address, const uint8_t* buf, uint16_t count);
    uint16_t status();
};