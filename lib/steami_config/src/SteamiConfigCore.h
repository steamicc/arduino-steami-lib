// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

#include <string>

#include "SteamiConfig_const.h"

class SteamiDaplinkBridgeCore;

struct TemperatureCalibration {
    float gain = 1.0f;
    float offset = 0.0f;
};

struct MagnetometerCalibration {
    float hardIronX = 0.0f;
    float hardIronY = 0.0f;
    float hardIronZ = 0.0f;
    float softIronX = 1.0f;
    float softIronY = 1.0f;
    float softIronZ = 1.0f;
};

struct AccelerometerCalibration {
    float offsetX = 0.0f;
    float offsetY = 0.0f;
    float offsetZ = 0.0f;
};

struct MicrophoneCalibration {
    float offset = 0.0f;  // dB, added to the dB SPL level of the IMP34DT05
};

// This is the portable part: the settings, their JSON text and the config zone. The class of a
// sketch is SteamiConfig, on top of it.
//
// save() erases the zone, then writes it, and load() uses a static buffer: call them from one
// fiber.
class SteamiConfigCore {
   public:
    /// Why the last save() failed. The config zone is flash: save() has to erase it before it
    /// writes it, so a write that fails after the erase leaves the zone empty or partial. The
    /// settings stay in memory: call save() again.
    enum class SaveError : uint8_t {
        NONE,            // the last save() succeeded, or save() was never called
        NO_CONFIG_ZONE,  // no bridge, or a DAPLink firmware without the zone: zone not touched
        TOO_LARGE,       // the JSON does not fit in the zone: zone not touched
        INVALID_VALUE,   // a calibration is NaN, infinite or 2^31 and more: zone not touched
        ERASE_FAILED,    // the erase failed: the zone may be partly erased
        WRITE_FAILED,    // the zone was erased, then the write failed: it is empty or partial
    };

    explicit SteamiConfigCore(SteamiDaplinkBridgeCore& bridge);

    // --- Lifecycle / persistence ---
    bool begin();
    bool load();
    /// Erase the zone, then write the current JSON. Every check that can fail without touching
    /// the zone (bridge, values, size, config zone) runs before the erase. On false,
    /// lastSaveError() says why.
    bool save();
    SaveError lastSaveError() const;
    /// A short English sentence for `error`, e.g. to print it.
    static const char* saveErrorText(SaveError error);
    /// True for the errors after which the stored settings may be lost (ERASE_FAILED,
    /// WRITE_FAILED): save() again before the board is reset.
    static bool saveErrorMayHaveEmptiedZone(SaveError error);
    void clear();
    /// True when no value is set: what load() gives for an empty zone, but also when the
    /// first read of the zone failed. Check it before save() replaces a zone.
    bool isEmpty() const;

    // --- Board info ---
    void setBoardRevision(int32_t revision);
    bool boardRevision(int32_t& revision) const;
    void clearBoardRevision();

    void setBoardName(const char* name);
    bool boardName(std::string& name) const;
    void clearBoardName();

    // --- Temperature calibration ---
    bool setTemperatureCalibration(const char* sensor, float gain = 1.0f, float offset = 0.0f);
    bool getTemperatureCalibration(const char* sensor, TemperatureCalibration& calibration) const;
    bool clearTemperatureCalibration(const char* sensor);

    template <typename Sensor>
    bool applyTemperatureCalibration(const char* sensor, Sensor& instance) const {
        TemperatureCalibration calibration;
        if (!getTemperatureCalibration(sensor, calibration)) {
            return false;
        }

        // Project temperature drivers expose a two-point linear calibration hook.
        // Choosing measured points 0 and 1 reproduces:
        // corrected = measured * gain + offset.
        instance.calibrateTemperature(calibration.offset, 0.0f,
                                      calibration.gain + calibration.offset, 1.0f);
        return true;
    }

    // --- Magnetometer calibration ---
    void setMagnetometerCalibration(float hardIronX = 0.0f, float hardIronY = 0.0f,
                                    float hardIronZ = 0.0f, float softIronX = 1.0f,
                                    float softIronY = 1.0f, float softIronZ = 1.0f);
    bool getMagnetometerCalibration(MagnetometerCalibration& calibration) const;
    void clearMagnetometerCalibration();
    /// Smallest plausible range (max - min, i.e. 2 x soft iron scale) of one LIS2MDL axis
    /// after a min/max calibration: about 30 uT at 1.5 mG/LSB. Turning the board in every
    /// direction spans about 2 x 300 LSB per axis for the Earth field; an unturned board only
    /// spans the noise, a few LSB.
    static constexpr float MIN_MAGNETOMETER_RANGE_LSB = 200.0f;
    /// The first axis ('X', 'Y' or 'Z') whose range (2 x soft iron scale, in LSB) is under
    /// MIN_MAGNETOMETER_RANGE_LSB, or NaN (refused too): the board was not turned enough on it and
    /// the calibration must not be saved. '\0' when the three axes are plausible.
    static char unturnedMagnetometerAxis(float softIronX, float softIronY, float softIronZ);

    // --- Accelerometer calibration ---
    void setAccelerometerCalibration(float offsetX = 0.0f, float offsetY = 0.0f,
                                     float offsetZ = 0.0f);
    bool getAccelerometerCalibration(AccelerometerCalibration& calibration) const;
    void clearAccelerometerCalibration();

    template <typename Sensor>
    bool applyAccelerometerCalibration(Sensor& instance) const {
        AccelerometerCalibration calibration;
        if (!getAccelerometerCalibration(calibration)) {
            return false;
        }

        instance.setAccelOffset(calibration.offsetX, calibration.offsetY, calibration.offsetZ);
        return true;
    }

    // --- Microphone calibration ---
    /// Store the dB SPL offset of the IMP34DT05 microphone ("mi" key, `{"o": offset}`).
    void setMicrophoneCalibration(float offset = 0.0f);
    /// False when nothing is stored, or when the stored "mi" entry has no numeric "o".
    bool getMicrophoneCalibration(MicrophoneCalibration& calibration) const;
    void clearMicrophoneCalibration();

    template <typename Sensor>
    bool applyMicrophoneCalibration(Sensor& instance) const {
        MicrophoneCalibration calibration;
        if (!getMicrophoneCalibration(calibration)) {
            return false;
        }

        instance.setLevelOffset(calibration.offset);
        return true;
    }

    // --- Boot counter ---
    void setBootCount(uint32_t count);
    bool bootCount(uint32_t& count) const;
    uint32_t incrementBootCount();

   private:
    struct TemperatureEntry {
        bool present = false;
        TemperatureCalibration calibration;
    };

    SteamiDaplinkBridgeCore* _bridge;
    SaveError _lastSaveError = SaveError::NONE;

    // The flags are together: no padding between them, SteamiBoard has a size budget.
    bool _hasBoardRevision = false;
    bool _hasBoardName = false;
    bool _hasMagnetometerCalibration = false;
    bool _hasAccelerometerCalibration = false;
    bool _hasMicrophoneCalibration = false;
    bool _hasBootCount = false;

    int32_t _boardRevision = 0;
    std::string _boardName;
    TemperatureEntry _temperature[STEAMI_CONFIG_SENSOR_COUNT];
    MagnetometerCalibration _magnetometerCalibration;
    AccelerometerCalibration _accelerometerCalibration;
    MicrophoneCalibration _microphoneCalibration;
    uint32_t _bootCount = 0;

    int8_t sensorIndex(const char* sensor) const;
    const char* sensorShortKey(uint8_t index) const;

    bool parseJson(const char* json);
    bool hasOnlyStorableValues() const;
    bool serializeJson(std::string& json) const;

    static const char* skipWhitespace(const char* cursor);
    static const char* findValue(const char* json, const char* key);
    static bool extractObject(const char* json, const char* key, std::string& object);
    static bool parseFloatValue(const char* json, const char* key, float& value);
    static bool parseIntValue(const char* json, const char* key, int32_t& value);
    static bool parseUintValue(const char* json, const char* key, uint32_t& value);
    static bool parseStringValue(const char* json, const char* key, std::string& value);
    static void appendEscapedString(std::string& json, const std::string& value);
};
