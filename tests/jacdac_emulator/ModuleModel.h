// SPDX-License-Identifier: GPL-3.0-or-later
// Behaviour of an emulated Jacdac kit module, ported from jacdac_model.py
// (micropython-steami-lib). No Arduino header: it builds in the native env.

#pragma once

#include <stdint.h>

#include <array>
#include <map>
#include <string>
#include <utility>
#include <vector>

using Bytes = std::vector<uint8_t>;
using RegKey = std::pair<uint8_t, uint16_t>;  // (service index, register)

static const uint16_t INTENSITY = 0x001;
static const uint16_t STREAMING_SAMPLES = 0x003;
static const uint16_t READING = 0x101;
static const uint16_t STATUS = 0x103;
static const uint16_t POWER_STATUS = 0x181;

static const uint32_t BUTTON = 0x1473A263;
static const uint32_t ENCODER = 0x10FA29C9;

// The values of STATUS.
static const Bytes READY = {0, 0, 0, 0}, INITIALIZING = {1, 0, 0, 0}, SLEEPING = {3, 0, 0, 0};

// A strip draws no more than this, whatever num_pixels says: the board cannot recover from heap
// exhaustion. The library drives 75 LEDs at most.
static const size_t MAX_STRIP_PIXELS = 255;

struct OutPacket {
    uint8_t index;
    uint16_t command;
    Bytes payload;
};

struct Logged {
    uint8_t index;
    uint16_t code;  // writes: the register
    Bytes payload;
};

struct KindInfo {
    const char* name;
    uint8_t number;
    std::vector<uint32_t> services;
    uint32_t product;
    std::map<RegKey, Bytes> registers;
    // A sensor that sleeps after a power-up, by service index: its reading once awake, and the ms
    // it takes to wake. Empty: the module does not sleep.
    std::map<uint8_t, Bytes> readings = {};
    std::map<uint8_t, uint32_t> wakeMs = {};
    // Awake, it still tells "initializing" until a reading is asked or streamed.
    bool readyOnceAsked = false;
};

Bytes le32(uint32_t v);
// The readings of an Env Sensor, by service index.
std::map<uint8_t, Bytes> climateReadings(double celsius, double percent);
// The readings of a Moisture or a Line Sensor, one per service.
std::map<uint8_t, Bytes> ratioReadings(const std::vector<double>& percents);
// The reading of a Sonar or an Ultrasonic Sensor.
std::map<uint8_t, Bytes> distanceReading(double cm);
// The reading of an Accelerometer, for g in the axes of the library.
std::map<uint8_t, Bytes> forceReadings(double x, double y, double z);

// nullptr if the kind is unknown.
const KindInfo* findKind(const std::string& name);

// Index of the first service of this class, from 1; 0 if the kind has none.
uint8_t serviceIndex(const KindInfo& kind, uint32_t serviceClass);

class ModuleModel {
   public:
    ModuleModel(const std::array<uint8_t, 8>& id, const KindInfo& kind);

    std::array<uint8_t, 8> id;
    const KindInfo* kind;
    std::map<RegKey, Bytes> registers;  // defaults + (0, 0x181) product
    uint8_t restarts = 1, counter = 0;
    bool answersGets = true, acks = true, silent = false;
    std::vector<Logged> writes, commands;
    std::map<uint8_t, Bytes> trueReadings;  // what a sensor that sleeps gives once awake
    Bytes pixels;                           // what a strip shows
    uint32_t shows = 0;                     // how many times it was drawn

    Bytes announcePayload() const;
    void climb();
    void resetRegisters();  // back to the kind's defaults, true readings kept
    void sleep(uint8_t index);
    void wake(uint8_t index);  // the service has finished waking
    std::vector<OutPacket> handle(uint8_t flags, const uint8_t* deviceId, uint8_t index,
                                  uint16_t command, const uint8_t* payload, uint8_t len,
                                  uint16_t crc);
    OutPacket event(uint8_t index, uint8_t code, const Bytes& payload = Bytes());

   private:
    bool draw(const Bytes& program);
    Bytes withinLimits(uint8_t index, const Bytes& angle) const;
};
