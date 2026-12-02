// SPDX-License-Identifier: GPL-3.0-or-later
//
// SteamiConfig — calibrate the dB SPL level of the IMP34DT05 microphone
// against a reference sound level meter, and save the offset in the DAPLink
// config zone. Output on the serial monitor (115200 baud).
//
// The level of SteamiMicrophone::read() is estimated from the datasheet
// sensitivity and can be a few dB off. This sketch measures a steady sound
// for 5 s, compares the average with the level shown by a reference meter
// held next to the board, and stores the difference under the "mi" key that
// both the Arduino and the MicroPython libraries read. The board applies it
// to every SteamiMicrophone (and to steamiImp34dt05()) from then on. Same
// steps as calibrate_microphone.py in the MicroPython steami_config library.
//
// With a phone sound level meter (often in dB(A)), play from a speaker a noise
// filtered to one third of an octave around 1 kHz: the A weighting changes it
// by less than 1 dB. Avoid a pure tone: room reflections change its level by
// several dB a few centimetres away (a 1 kHz tone gave an offset 9 dB off). A
// wide band noise (pink noise) is right only on an unweighted (Z) meter. Make
// the sound at least 15 dB louder than the room, and hold the phone right
// next to the microphone of the board. An online noise generator can make
// this noise, or ffmpeg:
//
//   f="bandpass=f=1000:width_type=o:w=0.33"
//   ffmpeg -f lavfi -i "anoisesrc=color=white:duration=60" -af "$f,$f" noise_1khz.wav
//
// Read the level on the reference meter, write it in REFERENCE_DB_SPL below,
// then run the sketch without changing the sound.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiConfig.h>
#include <SteamiDaplinkBridge.h>
#include <SteamiMicrophone.h>

// The level shown by the reference sound level meter, in dB SPL: edit it.
const float REFERENCE_DB_SPL = 70.0f;

const uint16_t WINDOW_MS = 200;    // one level every 200 ms, as a sound level meter
const uint32_t MEASURE_MS = 5000;  // average over 5 s

SteamiDaplinkBridge bridge(Steami.wire());  // the board's internal I2C bus
SteamiConfig storedConfig(bridge);
SteamiMicrophone microphone;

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

// The average of read() over MEASURE_MS, NAN when no level came.
float averageLevel() {
    float sum = 0.0f;
    uint32_t count = 0;
    const uint32_t start = millis();
    while (millis() - start < MEASURE_MS) {
        if (!microphone.levelReady()) {
            delay(1);
            continue;
        }
        const float db = microphone.read();
        if (!isnan(db)) {
            sum += db;
            count++;
        }
    }
    return count > 0 ? sum / static_cast<float>(count) : NAN;
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for the host USB CDC to enumerate so the
        // diagnostics below aren't silently dropped.
    }

    Steami.begin();  // reads the config zone; the microphone is on every release
    SteamiConfig* config = openConfig();
    if (config == nullptr) {
        return;
    }

    microphone.setWindow(WINDOW_MS);
    if (!microphone.begin()) {
        Serial.print("No microphone: ");
        Serial.println(microphone.error());
        return;
    }
    // begin() applied the offset stored by an earlier run: measure without it.
    SteamiIMP34DT05* driver = steamiImp34dt05();
    if (driver == nullptr) {
        Serial.println("The microphone stopped.");
        return;
    }
    config->clearMicrophoneCalibration();
    driver->setLevelOffset(0.0f);

    Serial.print("Reference: ");
    Serial.print(REFERENCE_DB_SPL, 1);
    Serial.println(" dB SPL. Measuring for 5 s, keep the sound steady...");
    const float before = averageLevel();
    if (isnan(before)) {
        Serial.println("No level measured: nothing saved.");
        return;
    }
    const float offset = REFERENCE_DB_SPL - before;
    Serial.print("  before: ");
    Serial.print(before, 1);
    Serial.print(" dB SPL -> offset ");
    if (offset >= 0.0f) {
        Serial.print('+');
    }
    Serial.print(offset, 1);
    Serial.println(" dB");

    config->setMicrophoneCalibration(offset);
    if (!saveConfig(*config)) {
        return;
    }
    Serial.println("\nCalibration saved.");

    // Verify: read the config zone back and apply it.
    if (!config->load()) {
        Serial.println("The config zone could not be read back.");
        return;
    }
    if (!config->applyMicrophoneCalibration(*driver)) {
        Serial.println("The config zone read back holds no microphone calibration.");
        return;
    }
    Serial.println("\nVerification (after reload), measuring for 5 s...");
    const float after = averageLevel();
    Serial.print("  after: ");
    if (isnan(after)) {
        Serial.println("no level measured");
    } else {
        Serial.print(after, 1);
        Serial.println(" dB SPL");
    }
}

void loop() {}
