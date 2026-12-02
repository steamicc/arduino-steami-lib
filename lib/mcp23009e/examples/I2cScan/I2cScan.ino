// SPDX-License-Identifier: GPL-3.0-or-later
//
// I2cScan — scan the two I2C buses of the STeaMi board to find the
// MCP23009E and the other chips that answer.
//
// The sketch first resets the expander (RST_EXPANDER held LOW for one
// second), then probes every 7-bit address from 0x08 to 0x77 on:
//   - the internal bus, Steami.wire() (SDA PB9, SCL PB8), where the
//     MCP23009E and the other on-board chips sit;
//   - the external bus, Wire (SDA PC1, SCL PC0), the I2C pins of the edge
//     connector.
// Each address that answers is printed in hexadecimal and decimal. 0x20,
// MCP23009_I2C_ADDR, is marked as the MCP23009E default address, and the
// rest of 0x20-0x27 as a possible MCP23xxx.
//
// Port of the MicroPython example lib/mcp23009e/examples/i2c_scan.py, with
// two fixes: the MicroPython script gives 0x40 as the MCP23009E default
// address (it is 0x20) and scans I2C(0) and I2C(1), while the board buses
// are I2C1 (internal) and I2C3 (external).
//
// Wiring: no external hookup needed. Open the serial monitor at 115200 baud.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiMCP23009E.h>
#include <Wire.h>

struct I2cBus {
    const char* name;
    const char* pins;
    TwoWire* wire;
};

void printRule() {
    for (uint8_t i = 0; i < 60; i++) {
        Serial.print('=');
    }
    Serial.println();
}

void printHex(uint8_t value) {
    Serial.print("0x");
    if (value < 0x10) {
        Serial.print('0');
    }
    Serial.print(value, HEX);
}

void scanBus(const I2cBus& bus) {
    Serial.print("Scanning the ");
    Serial.print(bus.name);
    Serial.println(" I2C bus...");
    Serial.print("  Configuration: ");
    Serial.println(bus.pins);

    uint8_t found[0x78];
    uint8_t count = 0;
    for (uint8_t address = 0x08; address <= 0x77; address++) {
        bus.wire->beginTransmission(address);
        if (bus.wire->endTransmission() == 0) {
            found[count++] = address;
        }
    }

    if (count == 0) {
        Serial.print("  ✗ No device found on the ");
        Serial.print(bus.name);
        Serial.println(" bus");
        Serial.println();
        return;
    }

    Serial.print("  ✓ ");
    Serial.print(count);
    Serial.println(" device(s) found:");
    for (uint8_t i = 0; i < count; i++) {
        uint8_t address = found[i];
        Serial.print("    - ");
        printHex(address);
        Serial.print(" (decimal: ");
        Serial.print(address);
        Serial.println(")");

        if (address == MCP23009_I2C_ADDR) {
            Serial.println("      → Could be the MCP23009E (default address)");
        } else if (address >= 0x20 && address <= 0x27) {
            Serial.println("      → Could be an MCP23xxx");
        }
    }
    Serial.println();
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
    }

    // Hold the expander in reset for one second, then release it.
    pinMode(RST_EXPANDER, OUTPUT);
    digitalWrite(RST_EXPANDER, LOW);
    delay(1000);
    digitalWrite(RST_EXPANDER, HIGH);

    printRule();
    Serial.println("I2C scanner - looking for devices");
    printRule();
    Serial.println();

    Wire.begin();
    const I2cBus buses[] = {
        {"internal", "SDA=PB9 SCL=PB8", &Steami.wire()},
        {"external", "SDA=PC1 SCL=PC0", &Wire},
    };
    for (const auto& bus : buses) {
        scanBus(bus);
    }

    printRule();
    Serial.println("Scan complete!");
    Serial.println();
    Serial.println("Notes:");
    Serial.println("  - The MCP23009E default address is 0x20 (decimal 32)");
    Serial.println("  - Standard MCP23xxx chips use 0x20-0x27");
    Serial.println("  - Check your board schematic to confirm the address");
    printRule();
}

void loop() {}
