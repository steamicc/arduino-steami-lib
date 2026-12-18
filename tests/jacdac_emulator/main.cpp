// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac module emulator for a bench board: plugs fake Jacdac modules on the line of this
// board, driven by text commands on the serial port (115200 baud). See README.md.

#include <Arduino.h>
#include <SteamiJacdac.h>

#include <string>

#include "EmulatorCore.h"
#include "EmulatorPort.h"
#include "FrameScanner.h"

namespace {

constexpr uint32_t QUIET_MS = 2;  // no answer, announce or event goes out sooner after a byte
constexpr size_t READ_MAX = 256;  // characters read from Serial in one turn
constexpr size_t PORT_CHUNK = 64;

EmulatorPort port;
Emulator emulator;
FrameScanner scanner;
LineReader reader;
uint32_t lastRx = 0;

// The line busy wait of the library (JacdacBus::write) and of the MicroPython emulator, before
// EACH frame: a few tries to let a frame being received end, draining the port into the scanner.
// Safe while due() is iterated: receive() only appends to the answers, never to the vector that
// due() returned.
void waitLineFree() {
    for (uint8_t k = 0; k < JACDAC_BUSY_TRIES; k++) {
        uint8_t chunk[PORT_CHUNK];
        size_t n;
        while ((n = port.read(chunk, sizeof(chunk))) > 0) {
            scanner.feed(chunk, n, emulator, millis());
            lastRx = millis();
        }
        if (!port.receiving()) {
            break;
        }
        delayMicroseconds(JACDAC_BUSY_WAIT_US);
    }
}

void sendDue(uint32_t now) {
    uint8_t frame[256];  // 12 byte header (CRC included), 240 byte payload at most: 252 bytes
    for (const DuePacket& p : emulator.due(now)) {
        const size_t n =
            jacdacPackFrame(frame, sizeof(frame), p.id.data(), 0x00, p.index, p.command,
                            p.payload.data(), static_cast<uint8_t>(p.payload.size()));
        if (n > 0) {
            waitLineFree();
            port.send(frame, n);
        }
    }
}

}  // namespace

void setup() {
    Serial.begin(115200);
    port.begin();  // the library bus is never started: its DMA handler returns at once
    Serial.println("READY {\"protocol\": 1}");
    lastRx = millis();
}

void loop() {
    // The line first: bytes that arrive are scanned, and the time of the last one is kept.
    uint8_t chunk[PORT_CHUNK];
    size_t n;
    while ((n = port.read(chunk, sizeof(chunk))) > 0) {
        scanner.feed(chunk, n, emulator, millis());
        lastRx = millis();
    }
    const uint32_t now = millis();
    if (!port.receiving() && static_cast<int32_t>(now - lastRx - QUIET_MS) >= 0) {
        sendDue(now);
    }

    char text[READ_MAX];
    size_t count = 0;
    while (count < READ_MAX && Serial.available() > 0) {
        const int c = Serial.read();
        if (c < 0) {
            break;
        }
        text[count++] = (c < 0x80) ? static_cast<char>(c) : '?';
    }
    if (count > 0) {
        for (const std::string& line : reader.feed(text, count)) {
            Serial.println(emulator.execute(line, millis()).c_str());
        }
    }
}
