// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * Sensor log: writes 200 rows of simulated sensor data (temperature,
 * humidity, pressure) to SENSORS.CSV, then reads the file back and prints
 * the min, average and max of each column.
 *
 * WARNING: the content of the user file is lost at every start-up. Copy
 * the file from the STeaMi USB drive first if it matters.
 *
 * The values come from a simple pseudo-random generator (linear
 * congruential), so every run writes the same rows, separated by ';'.
 * Appending is slow (about 0.2 s per row, more as the file grows): the 200
 * rows take a minute or so. Unplug and replug the board to see SENSORS.CSV
 * on the STeaMi USB drive.
 */

#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiDaplinkBridge.h>
#include <SteamiDaplinkFlash.h>

// --- Configuration ---
static constexpr int NUM_ROWS = 200;
static const char FILENAME[] = "SENSORS";
static const char EXT[] = "CSV";

SteamiDaplinkBridge bridge(Steami.wire());  // the board's internal I2C bus
SteamiDaplinkFlash flash(bridge);

// The whole file: a 34-byte header and 200 rows of at most 21 bytes.
static uint8_t content[5120];

// Simple pseudo-random generator (linear congruential), on 31 bits.
static uint32_t seed = 12345;

uint32_t nextSeed() {
    seed = (seed * 1103515245UL + 12345UL) & 0x7FFFFFFFUL;
    return seed;
}

// Splits "row;temperature;humidity;pressure" in place. False unless the
// line has exactly 4 fields.
bool parseRow(char* line, float& temp, float& hum, float& pres) {
    char* parts[4];
    size_t count = 0;
    char* field = line;
    while (true) {
        if (count == 4) {
            return false;
        }
        parts[count++] = field;
        char* sep = strchr(field, ';');
        if (sep == nullptr) {
            break;
        }
        *sep = '\0';
        field = sep + 1;
    }
    if (count != 4) {
        return false;
    }
    temp = strtof(parts[1], nullptr);
    hum = strtof(parts[2], nullptr);
    pres = strtof(parts[3], nullptr);
    return true;
}

// With the default C library (Newlib Nano), snprintf() does not print
// floats: dtostrf() formats them.
void printStatLine(const char* label, float minValue, float average, float maxValue) {
    char minText[12];
    char avgText[12];
    char maxText[12];
    dtostrf(minValue, 7, 1, minText);
    dtostrf(average, 7, 1, avgText);
    dtostrf(maxValue, 7, 1, maxText);
    Serial.print(label);
    Serial.print(minText);
    Serial.print("  ");
    Serial.print(avgText);
    Serial.print("  ");
    Serial.println(maxText);
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for the host USB CDC to enumerate so the
        // diagnostics below aren't silently dropped.
    }

    // --- Init ---
    if (!flash.begin()) {
        Serial.println("DAPLink bridge not found.");
        return;
    }
    Serial.print("DAPLink Flash WHO_AM_I: 0x");
    Serial.println(bridge.deviceId(), HEX);

    // --- Generate and write data ---
    Serial.print("Writing ");
    Serial.print(NUM_ROWS);
    Serial.print(" rows to ");
    Serial.print(FILENAME);
    Serial.print('.');
    Serial.print(EXT);
    Serial.println(" ...");
    if (!flash.setFilename(FILENAME, EXT)) {
        Serial.println("Could not name the file.");
        return;
    }
    if (!flash.clearFlash()) {
        Serial.println("Erase failed: the file does not read empty.");
        return;
    }

    const char header[] = "row;temperature;humidity;pressure";
    if (flash.writeLine(header) != strlen(header) + 1) {
        Serial.println("Write failed (flash full?).");
        return;
    }

    for (int row = 0; row < NUM_ROWS; ++row) {
        const float temp = 20.0f + static_cast<float>(nextSeed() % 1000) / 100.0f;
        const float hum = 30.0f + static_cast<float>(nextSeed() % 4000) / 100.0f;
        const float pres = 990.0f + static_cast<float>(nextSeed() % 5000) / 100.0f;

        char tempText[12];
        char humText[12];
        char presText[12];
        dtostrf(temp, 1, 1, tempText);
        dtostrf(hum, 1, 1, humText);
        dtostrf(pres, 1, 1, presText);

        // One write() for the row and its newline: one bridge command.
        char line[40];
        snprintf(line, sizeof(line), "%d;%s;%s;%s\n", row, tempText, humText, presText);
        if (flash.write(line) != strlen(line)) {
            Serial.println("Write failed (flash full?).");
            return;
        }
    }
    Serial.println("Write complete.");

    // --- Read back and compute statistics ---
    Serial.println("Reading back...");
    const size_t length = flash.read(content, sizeof(content) - 1);
    content[length] = '\0';

    float tempSum = 0.0f;
    float humSum = 0.0f;
    float presSum = 0.0f;
    float tempMin = 999.0f;
    float tempMax = -999.0f;
    float humMin = 999.0f;
    float humMax = -999.0f;
    float presMin = 9999.0f;
    float presMax = -9999.0f;
    int dataRows = 0;
    int count = 0;

    // Skip the header and empty lines.
    char* line = reinterpret_cast<char*>(content);
    bool headerLine = true;
    while (line != nullptr) {
        char* newline = strchr(line, '\n');
        if (newline != nullptr) {
            *newline = '\0';
        }
        if (!headerLine && line[0] != '\0') {
            dataRows++;
            float t = 0.0f;
            float h = 0.0f;
            float p = 0.0f;
            if (parseRow(line, t, h, p)) {
                tempSum += t;
                humSum += h;
                presSum += p;

                tempMin = min(tempMin, t);
                tempMax = max(tempMax, t);
                humMin = min(humMin, h);
                humMax = max(humMax, h);
                presMin = min(presMin, p);
                presMax = max(presMax, p);

                count++;
            }
        }
        headerLine = false;
        line = newline != nullptr ? newline + 1 : nullptr;
    }
    Serial.print("Read ");
    Serial.print(dataRows);
    Serial.println(" data rows.");

    if (count == 0) {
        Serial.println("No data row to compute statistics on.");
        return;
    }

    Serial.println();
    Serial.print("=== Statistics (");
    Serial.print(count);
    Serial.println(" rows) ===");
    Serial.println("              Min      Avg      Max");
    printStatLine("Temp (C):  ", tempMin, tempSum / count, tempMax);
    printStatLine("Hum (%):   ", humMin, humSum / count, humMax);
    printStatLine("Pres (hPa):", presMin, presSum / count, presMax);
    Serial.println();
    Serial.print("File size: ");
    Serial.print(length);
    Serial.println(" bytes");
}

void loop() {}
