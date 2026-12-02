// SPDX-License-Identifier: GPL-3.0-or-later
//
// SteamiConfig — fill the DAPLink config zone with demo values, for tests
// and demonstrations. Output on the serial monitor (115200 baud).
//
// THIS SKETCH OVERWRITES THE WHOLE CONFIG ZONE with fictitious values: the
// board name and revision, every calibration (temperature, magnetometer,
// accelerometer, microphone) and the boot counter are lost. The board then
// applies the demo calibrations to its sensors, and reads its revision from
// the zone: 131 (V1c), so a V1a or a V1b is taken for a V1c until the zone is
// erased (erase_config example) or a right revision is written. Only use it
// on a test board; run show_config first and note what it prints, to write
// the values back afterwards.
//
// Same values and message as populate_demo_config.py in the MicroPython
// steami_config library, with the checks of the calibrate_* and erase_config
// examples before the write:
// - the zone is read first: a zone that does not hold valid JSON is refused
//   (erase it first with the erase_config example), and an empty read is
//   tried again, then refused when the board found settings in the zone at
//   startup, since a failed read looks like an empty zone;
// - the sketch says what it is going to do, then waits 10 s for a press: A
//   writes the demo values, B (or any other button, or no press at all)
//   cancels, and nothing is written (the MicroPython example does the same);
// - a failed save() is retried, then explained.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiButtons.h>
#include <SteamiConfig.h>
#include <SteamiDaplinkBridge.h>

SteamiDaplinkBridge bridge(Steami.wire());  // the board's internal I2C bus
SteamiConfig storedConfig(bridge);
SteamiButtons buttons;

const uint32_t CONFIRM_TIMEOUT_MS = 10000;

// Loads the config zone; nullptr, after a message, when it cannot be used.
SteamiConfig* openConfig() {
    if (!bridge.begin()) {
        Serial.println("DAPLink bridge not detected.");
        return nullptr;
    }
    if (!storedConfig.begin()) {
        Serial.println("No config zone: update the DAPLink firmware of the board.");
        return nullptr;
    }
    // A failed first read of the zone looks like an empty zone, and save() would then erase
    // the other settings: read an empty zone again before trusting it.
    for (uint8_t attempt = 0; attempt < 3; attempt++) {
        if (attempt > 0) {
            delay(200);
        }
        if (!storedConfig.load()) {
            Serial.println("The config zone does not hold valid JSON: nothing changed.");
            return nullptr;
        }
        if (!storedConfig.isEmpty()) {
            return &storedConfig;
        }
    }
    // Still empty: refuse when the board config (read at startup or now, on demand) holds settings.
    const SteamiConfig* boardConfig = Steami.config();
    if (boardConfig != nullptr && !boardConfig->isEmpty()) {
        Serial.println(
            "The config zone reads empty, but the board read it at startup: "
            "nothing changed, reset the board and try again.");
        return nullptr;
    }
    Serial.println("The config zone is empty: a new one is written.");
    return &storedConfig;
}

// save() erases the config zone, then writes it: when the write fails after the erase, the
// zone is left empty or partial, and the settings it held are lost unless they are saved again.
// They are still in memory, so save again before giving up. True once saved.
bool saveConfig(SteamiConfig& config) {
    for (uint8_t attempt = 0; attempt < 3; attempt++) {
        if (attempt > 0) {
            delay(200);
            Serial.println("Saving again...");
        }
        if (config.save()) {
            return true;
        }
        const SteamiConfig::SaveError error = config.lastSaveError();
        Serial.print("\nSave failed: ");
        Serial.print(SteamiConfig::saveErrorText(error));
        Serial.println(".");
        if (!SteamiConfig::saveErrorMayHaveEmptiedZone(error)) {
            Serial.println("The config zone was not changed: nothing saved.");
            return false;
        }
    }
    Serial.println(
        "The config zone may now be empty: the settings it held (board name, revision, "
        "calibrations) are lost and must be saved again. Run this sketch again; if it reports "
        "that the zone does not hold valid JSON, erase the zone first "
        "with the erase_config example.");
    return false;
}

// Replaces every setting in memory with the demo values of populate_demo_config.py.
void setDemoValues(SteamiConfig& config) {
    config.clear();  // every other setting (the microphone offset too) is dropped

    // Board info
    config.setBoardRevision(131);  // series V1c (schematic index C1)
    config.setBoardName("STeaMi Demo Board");

    // Temperature calibration (example values)
    config.setTemperatureCalibration(STEAMI_CONFIG_SENSOR_BME280, 1.01f, -0.5f);
    config.setTemperatureCalibration(STEAMI_CONFIG_SENSOR_LIS2MDL, 0.99f, +0.2f);
    config.setTemperatureCalibration(STEAMI_CONFIG_SENSOR_ISM330DL, 1.00f, 0.0f);
    config.setTemperatureCalibration(STEAMI_CONFIG_SENSOR_WSEN_HIDS, 1.02f, -0.3f);
    config.setTemperatureCalibration(STEAMI_CONFIG_SENSOR_WSEN_PADS, 0.98f, +0.4f);

    // Magnetometer calibration: hard iron x, y, z, then soft iron x, y, z
    config.setMagnetometerCalibration(+10.5f, -3.2f, +1.7f, 1.02f, 0.97f, 1.05f);

    // Accelerometer calibration
    config.setAccelerometerCalibration(+0.01f, -0.02f, +0.03f);

    // Boot counter
    config.setBootCount(42);
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for the host USB CDC to enumerate so the
        // diagnostics below aren't silently dropped.
    }

    Steami.begin();  // reads the config zone; the demo values do not depend on the release
    SteamiConfig* config = openConfig();
    if (config == nullptr) {
        return;
    }
    buttons.begin();  // A, B and MENU work even when the D-pad does not answer

    Serial.println("=== Populate the config zone with demo values ===\n");
    Serial.println(
        "This replaces the whole DAPLink config zone with fictitious values: the board name "
        "and revision, the calibrations and the boot counter are lost.");
    Serial.println(
        "The board then applies the demo calibrations to its sensors and reads revision 131 "
        "(V1c) from the zone.");
    Serial.println("Press A within 10 s to write them; B (or no press) cancels.");

    const SteamiButton pressed = buttons.waitForPress(CONFIRM_TIMEOUT_MS);
    if (pressed == SteamiButton::NONE) {
        Serial.println("No press for 10 s: nothing written.");
        return;
    }
    if (pressed != SteamiButton::A) {
        Serial.println("Cancelled: nothing written.");
        return;
    }

    // Save everything
    setDemoValues(*config);
    if (!saveConfig(*config)) {
        return;
    }

    Serial.println("Demo config written. Run show_config to verify.");
}

void loop() {}
