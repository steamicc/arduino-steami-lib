// SPDX-License-Identifier: GPL-3.0-or-later

// Throwaway cross test of the radio messages between this sketch and tests/manual/
// radio_messages_board.py of micropython-steami-lib (the MicroPython twin). Run it on a board
// next to one running the MicroPython side: it checks that the frames of SteamiRadioMsg.h go on
// the air and come back, byte for byte, with the timing the kit needs. Not run by `make ci`: it
// needs two boards, and it is a sketch, not a Unity suite.
//
// Build and flash (from the repository root, board on PORT):
//   PLATFORMIO_SRC_DIR=tests/integration/radio_msg_cross .venv/bin/pio run -e steami -t upload \
//       --upload-port PORT
// then open the serial monitor at 115200.
//
// Serial commands (one letter, no Enter needed with most monitors):
//   A  client: 10 trials, each sends a 60-byte value message (kind 3, name "REQnn") and waits up
//      to 20 s for the answer "RSPnn" of the other board; prints each round trip in ms, then
//      "RESULTAT A ok/10 median M max X".
//   S  the same client, but the request is a string (kind 0, text "REQnn-xxx...", 60 bytes).
//   (nothing)  server: answers each request "REQnn" (a string starting with REQnn, or a value
//      named REQnn) with a 60-byte message of the same kind named or starting "RSPnn", at once
//      after 300 ms without any frame of a message heard (the sender repeats its frames for
//      about 1.8 s, and listens to nothing while it sends).
//
// On the air, as in steami.Radio: the listening stops while sending, each frame is held 200 ms,
// the series goes round 3 times, with a 30 ms advertising interval, one AD structure of
// manufacturer data (no company ID, no name, no flags), non-connectable.

#include <Arduino.h>
#include <STM32duinoBLE.h>

#include "SteamiRadioMsg.h"

using namespace steami_radio_msg;

namespace {

constexpr uint8_t GROUP = 1;
constexpr uint16_t HOLD_MS = 200;
constexpr uint8_t ROUNDS = 3;
constexpr uint16_t INTERVAL_UNITS = 48;  // 30 ms in steps of 0.625 ms
constexpr uint32_t QUIET_MS = 300;
constexpr uint32_t TIMEOUT_MS = 20000;
constexpr uint8_t TRIALS = 10;
constexpr size_t SIZE = 60;  // bytes of body of a request or an answer

uint16_t sender = 0;
uint8_t msgid = 0;
Reassembler reassembler;
uint32_t lastFrameMs = 0;  // millis() of the last frame of a message heard
bool listening = false;

// Completed messages wait here for loop(): the handler runs inside BLE.poll().
constexpr size_t QUEUE = 4;
Message queue[QUEUE];
size_t queueHead = 0;
size_t queueCount = 0;

// BLEAdvertisingData keeps the address of the raw data, not a copy: it stays here.
uint8_t airFrame[2 + FRAME_MAX];
BLEAdvertisingData advertisingData;

void onDiscovered(BLEDevice device) {
    // The raw manufacturer data (what follows the AD type 0xFF, no company ID parsing).
    const int length = device.manufacturerDataLength();
    if (length < HEADER || length > FRAME_MAX) {
        return;
    }
    uint8_t data[FRAME_MAX];
    device.manufacturerData(data, length);
    if (data[0] != MARKER) {
        return;
    }
    lastFrameMs = millis();
    Message message;
    if (!reassembler.feed(data, static_cast<size_t>(length), millis(), message) ||
        message.group != GROUP || queueCount == QUEUE) {
        return;
    }
    queue[(queueHead + queueCount) % QUEUE] = message;
    queueCount++;
}

void startListening() {
    if (listening) {
        return;
    }
    // withDuplicates = true: the frames repeat, each one counts (the reassembler dedupes).
    if (BLE.scan(true) == 1) {
        listening = true;
    } else {
        BLE.stopScan();  // GAP marks the scan as running before the stack answers
    }
}

void stopListening() {
    BLE.stopScan();
    BLE.poll();
    listening = false;
}

// Sends a message the way steami.Radio does, and goes back to listening.
bool send(uint8_t kind, const uint8_t* body, size_t len) {
    uint8_t frames[MAX_FRAMES][FRAME_MAX];
    uint8_t lens[MAX_FRAMES];
    const uint8_t count = encode(GROUP, sender, msgid, kind, body, len, frames, lens);
    msgid++;
    if (count == 0) {
        return false;
    }
    stopListening();
    BLE.setConnectable(false);
    BLE.setAdvertisingInterval(INTERVAL_UNITS);
    bool ok = true;
    for (uint8_t round = 0; round < ROUNDS; round++) {
        for (uint8_t i = 0; i < count; i++) {
            airFrame[0] = static_cast<uint8_t>(lens[i] + 1);  // AD length: type + data
            airFrame[1] = 0xFF;                               // manufacturer specific data
            memcpy(airFrame + 2, frames[i], lens[i]);
            advertisingData.setRawData(airFrame, lens[i] + 2);
            BLE.setAdvertisingData(advertisingData);
            if (BLE.advertise() != 1) {
                ok = false;
            }
            const uint32_t held = millis();
            while (millis() - held < HOLD_MS) {
                BLE.poll();
            }
        }
    }
    BLE.stopAdvertise();
    startListening();
    return ok;
}

// The request or answer number nn of a message, or -1: kind 0 text starts with `prefix` and two
// digits, a value is named prefix and two digits.
int numberOf(const Message& m, const char* prefix) {
    ParsedBody p;
    if (!parseBody(m.kind, m.body, m.len, p)) {
        return -1;
    }
    const char* s = m.kind == KIND_STRING ? reinterpret_cast<const char*>(p.text) : p.name;
    const size_t n = m.kind == KIND_STRING ? p.textLen : p.nameLen;
    if (n < 5 || strncmp(s, prefix, 3) != 0 || s[3] < '0' || s[3] > '9' || s[4] < '0' ||
        s[4] > '9') {
        return -1;
    }
    return (s[3] - '0') * 10 + (s[4] - '0');
}

// A 60-byte body: a string "<prefix>nn-xxx...", or a value named "<prefix>nn" with a text.
size_t makeBody(uint8_t kind, const char* prefix, int number, uint8_t out[MAX_BODY]) {
    char name[8];
    snprintf(name, sizeof(name), "%s%02d", prefix, number);
    char filler[SIZE + 1];
    memset(filler, 'x', sizeof(filler));
    filler[SIZE] = '\0';
    size_t len = 0;
    if (kind == KIND_STRING) {
        filler[SIZE - 6] = '\0';  // "REQnn-" then the filler
        char text[SIZE + 1];
        snprintf(text, sizeof(text), "%s-%s", name, filler);
        bodyOf(KIND_STRING, nullptr, Value::ofText(text), out, len);
    } else {
        filler[SIZE - 6] = '\0';  // name (5), NUL (1), then the filler: 60 bytes
        bodyOf(KIND_TEXT, name, Value::ofText(filler), out, len);
    }
    return len;
}

void runClient(uint8_t kind) {
    uint32_t times[TRIALS];
    uint8_t ok = 0;
    for (uint8_t trial = 0; trial < TRIALS; trial++) {
        uint8_t body[MAX_BODY];
        const size_t len = makeBody(kind, "REQ", trial, body);
        const uint32_t started = millis();
        if (!send(kind == KIND_STRING ? KIND_STRING : KIND_TEXT, body, len)) {
            Serial.println("send refused by the stack");
        }
        bool answered = false;
        while (!answered && millis() - started < TIMEOUT_MS) {
            BLE.poll();
            while (queueCount > 0) {
                const Message m = queue[queueHead];
                queueHead = (queueHead + 1) % QUEUE;
                queueCount--;
                if (numberOf(m, "RSP") == trial) {
                    answered = true;
                } else {
                    Serial.print("other message of ");
                    Serial.print(m.len);
                    Serial.println(" bytes");
                }
            }
        }
        Serial.print("trial ");
        Serial.print(trial);
        Serial.print(" round trip ms ");
        if (answered) {
            times[ok++] = millis() - started;
            Serial.println(times[ok - 1]);
        } else {
            Serial.println("none");
        }
        delay(500);
    }
    // Median and max of the answered trials.
    for (uint8_t i = 1; i < ok; i++) {
        for (uint8_t j = i; j > 0 && times[j - 1] > times[j]; j--) {
            const uint32_t t = times[j];
            times[j] = times[j - 1];
            times[j - 1] = t;
        }
    }
    Serial.print("RESULTAT A ");
    Serial.print(ok);
    Serial.print("/");
    Serial.print(TRIALS);
    Serial.print(" median ");
    Serial.print(ok ? times[ok / 2] : 0);
    Serial.print(" max ");
    Serial.println(ok ? times[ok - 1] : 0);
}

void serveOne() {
    if (queueCount == 0 || millis() - lastFrameMs < QUIET_MS) {
        return;
    }
    const Message m = queue[queueHead];
    queueHead = (queueHead + 1) % QUEUE;
    queueCount--;
    const int number = numberOf(m, "REQ");
    Serial.print("heard kind ");
    Serial.print(m.kind);
    Serial.print(" of ");
    Serial.print(m.len);
    Serial.print(" bytes, sender ");
    Serial.print(m.sender, HEX);
    Serial.print(", request ");
    Serial.println(number);
    if (number < 0) {
        return;
    }
    uint8_t body[MAX_BODY];
    const size_t len =
        makeBody(m.kind == KIND_STRING ? KIND_STRING : KIND_TEXT, "RSP", number, body);
    send(m.kind == KIND_STRING ? KIND_STRING : KIND_TEXT, body, len);
    Serial.print("answered ");
    Serial.println(number);
}

}  // namespace

void setup() {
    Serial.begin(115200);
    if (BLE.begin() == 0) {
        Serial.println("BLE did not start: install the BLE HCI Layer wireless stack");
        while (true) {
            delay(1000);
        }
    }
    // The last two bytes of the address, like the name STeaMi-XXXX.
    const String address = BLE.address();  // "aa:bb:cc:dd:ee:ff"
    const long high = strtol(address.c_str() + 12, nullptr, 16);
    const long low = strtol(address.c_str() + 15, nullptr, 16);
    sender = static_cast<uint16_t>((high << 8) | low);
    msgid = static_cast<uint8_t>(micros() ^ (micros() >> 8));
    BLE.setEventHandler(BLEDiscovered, onDiscovered);
    Serial.print("radio_msg_cross: sender ");
    Serial.print(sender, HEX);
    Serial.println(", group 1. Server; send A (value) or S (string) to run the client.");
    startListening();
}

void loop() {
    BLE.poll();
    if (Serial.available() > 0) {
        const int c = Serial.read();
        if (c == 'A' || c == 'S') {
            runClient(c == 'A' ? KIND_TEXT : KIND_STRING);
            Serial.println("server again");
        }
    }
    serveOne();
}
