// SPDX-License-Identifier: GPL-3.0-or-later
//
// BleBeacon — advertise the board name and a live temperature reading.
//
// The temperature is encoded as int16 x100 in the manufacturer-specific
// data field (company ID 0x0059). The beacon is visible from any BLE
// scanner app (nRF Connect, LightBlue, etc.).
//
// Works on every release: SteamiTemperature reads the BME280 on a V1c and
// the WSEN-HIDS (then the WSEN-PADS) on a V1a or V1b.
//
// Beacon name: BEACON_NAME below sets the advertised name.
//   - Keep "STeaMi-Beacon" for BleRssiProximity, which looks for that name.
//   - For the room mapping and trilateration sketches of arduino-steami-sample,
//     flash three boards, changing BEACON_NAME before each upload: "Beacon_M1"
//     on the first board, "Beacon_M2" on the second, "Beacon_M3" on the third.
//   - Keep any other name to 29 characters at most: STM32duinoBLE sends it
//     in the 31-byte scan response and cuts a longer name, which the
//     receivers would then no longer match.
//
// Wiring: no external hookup needed. Flash and open the serial monitor at
// 115200 baud.

#include <Arduino.h>
#include <STM32duinoBLE.h>
#include <STeaMi.h>
#include <SteamiTemperature.h>
#include <math.h>

// === Configuration ===
static const char* BEACON_NAME = "STeaMi-Beacon";

SteamiTemperature temperature;

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000)
        ;

    // Init sensor
    if (!temperature.begin()) {
        Serial.print("No temperature sensor: ");
        Serial.println(temperature.error());
        while (true)
            ;
    }
    Serial.print("Temperature sensor: ");
    Serial.println(temperature.chip());

    // Init BLE
    if (!BLE.begin()) {
        Serial.println("BLE init failed!");
        while (true)
            ;
    }

    BLE.setLocalName(BEACON_NAME);
    BLE.setDeviceName(BEACON_NAME);
    BLE.setAdvertisingInterval(160);  // 100 ms
    BLE.setConnectable(false);

    Serial.print("BLE Beacon ready: ");
    Serial.println(BEACON_NAME);
}

void loop() {
    // Read temperature and encode as int16 x100
    float temp = temperature.read();
    if (isnan(temp)) {
        Serial.println("Temperature read failed, advertising not updated.");
        BLE.poll();
        delay(1000);
        return;
    }
    int16_t tempRaw = (int16_t)(temp * 100);
    uint8_t data[2] = {
        (uint8_t)(tempRaw >> 8),    // MSB
        (uint8_t)(tempRaw & 0xFF),  // LSB
    };

    // Update manufacturer data and re-advertise
    BLE.stopAdvertise();
    BLE.setManufacturerData(0x0059, data, sizeof(data));
    BLE.advertise();

    Serial.print("Advertising — T = ");
    Serial.print(temp, 2);
    Serial.println(" C");

    BLE.poll();
    delay(1000);
}
