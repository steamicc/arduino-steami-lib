// SPDX-License-Identifier: GPL-3.0-or-later
//
// SteamiConfig — count the starts of the board: each time the board starts,
// the sketch adds one to the boot counter ("bc" key) and saves it in the
// DAPLink config zone. Output on the serial monitor (115200 baud).
//
// THIS SKETCH WRITES THE CONFIG ZONE, AT EVERY START. save() erases the
// whole zone, then writes it again: the other settings (board name and
// revision, calibrations) are read first and written back with the counter.
// The flash of the STM32F103 only stands a limited number of erases: do not
// leave the sketch on the board, flash another one once done.
//
// Same steps and message as boot_counter.py in the MicroPython steami_config
// library, with the checks of the calibrate_* examples before the write:
// - a zone that does not hold valid JSON is refused (MicroPython load() reads
//   it as empty and save() writes over it): nothing changed, erase the zone
//   first with the erase_config example;
// - an empty read is tried again, and refused when the board found settings
//   in the zone at startup, since a failed read looks like an empty zone;
// - a failed save() is retried, then explained.
//
// Press the reset button to start the board again and see the count grow;
// show_config prints it too.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiConfig.h>
#include <SteamiDaplinkBridge.h>

SteamiDaplinkBridge bridge(Steami.wire());  // the board's internal I2C bus
SteamiConfig storedConfig(bridge);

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

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for the host USB CDC to enumerate so the
        // diagnostics below aren't silently dropped.
    }

    Steami.begin();  // reads the config zone; the counter does not depend on the release
    SteamiConfig* config = openConfig();
    if (config == nullptr) {
        return;
    }

    // --- Boot counter logic ---
    config->incrementBootCount();

    // Save updated value
    if (!saveConfig(*config)) {
        return;
    }

    // Read and display
    uint32_t count = 0;
    config->bootCount(count);
    Serial.print("Boot count: ");
    Serial.println(count);
}

void loop() {}
