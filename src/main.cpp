// SPDX-License-Identifier: GPL-3.0-or-later
//
// Build smoke-test sketch: validates the board definition, the STM32duino
// variant, and driver linkage for every driver of the collection. As a
// side effect, every driver's .cpp file ends up in `compile_commands.json`
// (the native env follows the includes here), which gives `make tidy`
// proper compile flags for each driver.
//
// On the board, setup() runs once and prints on Serial (115200 baud):
//   - the release detected by Steami.begin() and the list of
//     Steami.printInfo();
//   - for each I2C chip, whether begin() succeeds, then its identifier
//     and a first reading: BME280, WSEN-HIDS, WSEN-PADS, ISM330DL,
//     LIS2MDL, APDS9960, VL53L1X, BQ27441 (identifier, voltage and state
//     of charge), MCP23009E (no identifier register: a GPIO snapshot);
//   - the DAPLink bridge (WHO_AM_I), then, when it answers, the DAPLink
//     flash (sector 0 of the user file and its file name);
//   - the IMP34DT05 microphone (SAI1, not I2C): its SAI slot and a level;
//   - the screen of the release, GC9A01 on V1c or SSD1327 on V1a/V1b. It
//     is write-only on SPI and cannot answer: begin() then a "Smoke test"
//     text drawn on it, to check by eye. No screen on an unknown release.
//   - the Jacdac connector (USART1): a Light Sensor of the KittenBot kit A
//     if one is plugged, found by its service and named by its device id.
//   - the BLE radio of the STM32WB55 (SteamiRadio, through STM32duinoBLE):
//     begin() and the name it would advertise; nothing is sent.
// Each line says whether the component answered.
//
// When a new driver lands, add its `#include`, instantiate it on the
// right bus, and add a `begin()` + identity probe section below. The
// loop stays a simple LED blink — this file is not an example, see
// lib/<component>/examples/ for driver usage.

#include <Arduino.h>
#include <SteamiAPDS9960.h>
#include <SteamiBME280.h>
#include <SteamiBQ27441.h>
#include <SteamiBoard.h>
#include <SteamiDaplinkBridge.h>
#include <SteamiDaplinkFlash.h>
#include <SteamiGC9A01.h>
#include <SteamiIMP34DT05.h>
#include <SteamiISM330DL.h>
#include <SteamiJacdac.h>
#include <SteamiLIS2MDL.h>
#include <SteamiMCP23009E.h>
#include <SteamiRadio.h>
#include <SteamiSSD1327.h>
#include <SteamiVL53L1X.h>
#include <SteamiWsenHids.h>
#include <SteamiWsenPads.h>

// Every on-board driver sits on the board's internal I2C bus, which
// Steami.wire() returns (and starts on first use).
SteamiBME280 bme280(Steami.wire());
SteamiWsenHids wsen_hids(Steami.wire());
SteamiWsenPads wsen_pads(Steami.wire());
SteamiISM330DL ism330dl(Steami.wire());
SteamiLIS2MDL lis2mdl(Steami.wire());
SteamiAPDS9960 apds9960(Steami.wire());
SteamiVL53L1X vl53l1x(Steami.wire());
// No GPOUT wake pin on the STeaMi: the default capacity and gpout_pin = -1.
SteamiBQ27441 bq27441(Steami.wire());
// RST_EXPANDER comes from the STeaMi variant. No interrupt pin: INT_EXPANDER
// shares EXTI line 0 with MENU_BUTTON, as in the board layer.
SteamiMCP23009E mcp23009e(Steami.wire(), static_cast<uint8_t>(RST_EXPANDER));
SteamiDaplinkBridge daplink_bridge(Steami.wire());
SteamiDaplinkFlash daplink_flash(daplink_bridge);

// The microphone is not on I2C: SAI1 clocks it on MIC_CLK and reads MIC_IN.
SteamiIMP34DT05 microphone;

// The Jacdac connector is not on I2C: USART1 at 1 Mbaud on one wire (Jacdac bus).
JacdacLightSensor jacdac_light;

// The radio is in the MCU: begin() starts STM32duinoBLE (the BLE HCI Layer wireless stack).
SteamiRadio radio;

static void printHex2(uint8_t value) {
    if (value < 0x10) {
        Serial.print('0');
    }
    Serial.print(value, HEX);
}

void setup() {
    Serial.begin(115200);
    delay(2000);

    Serial.println("STeaMi smoke test");

    Steami.begin();
    Steami.printInfo();

    pinMode(LED_RED, OUTPUT);
    pinMode(LED_GREEN, OUTPUT);
    pinMode(LED_BLUE, OUTPUT);

    // --- BME280 (pressure + humidity + temperature, V1c only) ---
    if (bme280.begin()) {
        Serial.print("BME280 detected, chip ID = 0x");
        Serial.println(bme280.deviceId(), HEX);

        auto r = bme280.read();
        Serial.print("BME280 first read: T = ");
        Serial.print(r.temperature, 2);
        Serial.print(" C, H = ");
        Serial.print(r.humidity, 1);
        Serial.print(" %, P = ");
        Serial.print(r.pressure, 2);
        Serial.println(" hPa");
    } else {
        Serial.println("BME280 not detected");
    }

    // --- WSEN-HIDS (humidity + temperature) ---
    if (wsen_hids.begin()) {
        Serial.print("WSEN-HIDS detected, WHO_AM_I = 0x");
        Serial.println(wsen_hids.deviceId(), HEX);

        wsen_hids.setContinuous(WSEN_HIDS_ODR_1_HZ);
        delay(1200);

        auto r = wsen_hids.read();
        Serial.print("WSEN-HIDS first read: T = ");
        Serial.print(r.temperature, 2);
        Serial.print(" C, H = ");
        Serial.print(r.humidity, 1);
        Serial.println(" %");
    } else {
        Serial.println("WSEN-HIDS not detected");
    }

    // --- WSEN-PADS (pressure + temperature) ---
    if (wsen_pads.begin()) {
        Serial.print("WSEN-PADS detected, DEVICE_ID = 0x");
        Serial.println(wsen_pads.deviceId(), HEX);

        auto r = wsen_pads.read();
        Serial.print("WSEN-PADS first read: P = ");
        Serial.print(r.pressure, 2);
        Serial.print(" hPa, T = ");
        Serial.print(r.temperature, 2);
        Serial.println(" C");
    } else {
        Serial.println("WSEN-PADS not detected");
    }

    // --- ISM330DL (accelerometer + gyroscope) ---
    if (ism330dl.begin()) {
        Serial.print("ISM330DL detected, WHO_AM_I = 0x");
        Serial.println(ism330dl.deviceId(), HEX);

        delay(20);  // begin() starts both at 104 Hz: one sample is about 10 ms
        SteamiISM330DL::Vector3 a{};
        if (ism330dl.accelerationG(a)) {
            Serial.print("ISM330DL first read: a = (");
            Serial.print(a.x, 2);
            Serial.print(", ");
            Serial.print(a.y, 2);
            Serial.print(", ");
            Serial.print(a.z, 2);
            Serial.println(") g");
        } else {
            Serial.println("ISM330DL first read failed");
        }
    } else {
        Serial.println("ISM330DL not detected");
    }

    // --- LIS2MDL (magnetometer) ---
    if (lis2mdl.begin()) {
        Serial.print("LIS2MDL detected, WHO_AM_I = 0x");
        Serial.println(lis2mdl.deviceId(), HEX);

        MagneticField raw{};
        if (lis2mdl.magneticField(raw)) {
            Serial.print("LIS2MDL first read (raw): (");
            Serial.print(raw.x);
            Serial.print(", ");
            Serial.print(raw.y);
            Serial.print(", ");
            Serial.print(raw.z);
            Serial.println(")");
        } else {
            Serial.println("LIS2MDL first read failed");
        }
    } else {
        Serial.println("LIS2MDL not detected");
    }

    // --- APDS9960 (ambient light, proximity, gesture) ---
    if (apds9960.begin()) {
        Serial.print("APDS9960 detected, ID = 0x");
        Serial.println(apds9960.deviceId(), HEX);

        apds9960.enableLightSensor();
        delay(150);  // one ALS integration (ATIME = 219) is about 103 ms
        uint16_t clear = 0;
        if (apds9960.ambientLight(clear)) {
            Serial.print("APDS9960 first read: clear = ");
            Serial.println(clear);
        } else {
            Serial.println("APDS9960 first read failed");
        }
        apds9960.disableLightSensor();
    } else {
        Serial.println("APDS9960 not detected");
    }

    // --- VL53L1X (time-of-flight distance) ---
    if (vl53l1x.begin()) {
        Serial.print("VL53L1X detected, model ID = 0x");
        Serial.println(vl53l1x.deviceId(), HEX);

        // distanceMm() starts ranging and waits up to 1 s; it returns 0 when
        // no data came in that time (and an empty I2C read also gives 0), so
        // 0 is reported as a failed read.
        const uint16_t distance = vl53l1x.distanceMm();
        if (distance != 0) {
            Serial.print("VL53L1X first read: d = ");
            Serial.print(distance);
            Serial.println(" mm");
        } else {
            Serial.println("VL53L1X first read failed (no data in 1 s or empty read)");
        }
        vl53l1x.stopRanging();
    } else {
        Serial.println("VL53L1X not detected");
    }

    // --- BQ27441 (Li-Po fuel gauge) ---
    // begin() also fails when the gauge answers but setting the capacity does
    // not: the else branch reads DEVICE_ID again to tell the two cases apart.
    if (bq27441.begin()) {
        Serial.print("BQ27441 detected, DEVICE_ID = 0x");
        Serial.println(bq27441.deviceId(), HEX);

        Serial.print("BQ27441 first read: V = ");
        Serial.print(bq27441.voltageMv());
        Serial.print(" mV, SOC = ");
        Serial.print(bq27441.stateOfCharge());
        Serial.println(" %");
    } else if (bq27441.deviceId() == BQ27441_DEVICE_ID) {
        Serial.println("BQ27441 answered but setting the capacity failed");
    } else {
        Serial.println("BQ27441 not detected");
    }

    // --- MCP23009E (8-bit I2C GPIO expander, D-PAD) ---
    // The chip has no identifier register: begin() resets it and checks that
    // it acknowledges its address, then the GPIO register is read once.
    if (mcp23009e.begin()) {
        Serial.print("MCP23009E detected at 0x");
        Serial.println(MCP23009_I2C_ADDR, HEX);

        uint8_t gpio = 0;
        if (mcp23009e.gpio(gpio)) {
            Serial.print("MCP23009E GPIO snapshot = 0x");
            printHex2(gpio);
            Serial.println();
        } else {
            Serial.println("MCP23009E GPIO read failed");
        }
    } else {
        Serial.println("MCP23009E not detected");
    }

    // --- DAPLink bridge (I2C-to-flash protocol on the on-board F103) ---
    if (daplink_bridge.begin()) {
        Serial.print("DAPLink bridge detected, WHO_AM_I = 0x");
        Serial.println(daplink_bridge.deviceId(), HEX);

        // --- DAPLink flash (user file in the external flash, read only) ---
        static uint8_t sector[DAPLINK_FLASH_SECTOR_SIZE];
        if (daplink_flash.begin() && daplink_flash.readSector(0, sector)) {
            Serial.print("DAPLink flash answered, sector 0 starts with 0x");
            printHex2(sector[0]);
            Serial.println(sector[0] == 0xFF ? " (erased)" : "");

            // getFilename() is false both when no name was ever set and when
            // the bridge times out or answers short: the line says both.
            SteamiDaplinkFlash::Filename name{};
            if (daplink_flash.getFilename(name)) {
                Serial.print("DAPLink flash file name: ");
                Serial.print(name.name);
                Serial.print('.');
                Serial.println(name.ext);
            } else {
                Serial.println("DAPLink flash: no file name (none set or read failed)");
            }
        } else {
            Serial.println("DAPLink flash not responding");
        }
    } else {
        Serial.println("DAPLink bridge not detected");
        Serial.println("DAPLink flash not probed (no bridge)");
    }

    // --- IMP34DT05 (PDM microphone on SAI1) ---
    if (microphone.begin()) {
        Serial.print("IMP34DT05 detected on SAI slot ");
        Serial.println(microphone.slot());

        delay(150);  // one 100 ms level window
        Serial.print("IMP34DT05 first level: ");
        Serial.print(microphone.levelDbfs(), 1);
        Serial.println(" dBFS");
        microphone.end();
    } else {
        Serial.println("IMP34DT05 not detected");
    }

    // --- Screen (write-only SPI panel: GC9A01 on V1c, SSD1327 on V1a/V1b) ---
    // Only the panel of the release is begun, and its driver is built here so
    // that the other one allocates no frame buffer.
    if (Steami.isV1c()) {
        static SteamiGC9A01 gc9a01;
        if (gc9a01.begin()) {
            gc9a01.text("Smoke test", 90, 116, GC9A01_WHITE);
            gc9a01.show();
            Serial.println("GC9A01 begun (cannot answer): check \"Smoke test\" on the screen");
        } else {
            Serial.println("GC9A01 not begun: frame buffer allocation failed");
        }
    } else if (Steami.isV1ab()) {
        static SteamiSSD1327 ssd1327;
        ssd1327.begin();
        ssd1327.text("Smoke test", 34, 60, 15);
        ssd1327.show();
        Serial.println("SSD1327 begun (cannot answer): check \"Smoke test\" on the screen");
    } else {
        Serial.println("Screen not probed: unknown release");
    }

    // --- Jacdac connector (a module of the kit A, plugged by the user) ---
    if (jacdac_light.isConnected()) {
        Serial.print("Jacdac Light Sensor found, id ");
        Serial.println(jacdac_light.deviceId());
    } else {
        Serial.println("Jacdac Light Sensor not found (nothing plugged?)");
    }

    // --- BLE radio (STM32WB55, after the screen and its frame buffer) ---
    if (radio.begin()) {
        Serial.print("BLE radio started, name ");
        Serial.println(radio.name());
        radio.end();
    } else {
        Serial.println("BLE radio not started: install the BLE HCI Layer wireless stack");
    }

    Serial.println("STeaMi smoke test done");
}

void loop() {
    Serial.println("Blink");

    digitalWrite(LED_RED, HIGH);
    digitalWrite(LED_GREEN, HIGH);
    digitalWrite(LED_BLUE, HIGH);
    delay(500);

    digitalWrite(LED_RED, LOW);
    digitalWrite(LED_GREEN, LOW);
    digitalWrite(LED_BLUE, LOW);
    delay(500);
}
