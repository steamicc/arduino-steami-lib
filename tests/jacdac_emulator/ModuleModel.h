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

static const uint16_t STREAMING_SAMPLES = 0x003;
static const uint16_t READING = 0x101;

static const uint32_t BUTTON = 0x1473A263;
static const uint32_t ENCODER = 0x10FA29C9;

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
};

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

    Bytes announcePayload() const;
    void climb();
    void resetRegisters();  // back to the kind's defaults
    std::vector<OutPacket> handle(uint8_t flags, const uint8_t* deviceId, uint8_t index,
                                  uint16_t command, const uint8_t* payload, uint8_t len,
                                  uint16_t crc);
    OutPacket event(uint8_t index, uint8_t code, const Bytes& payload = Bytes());

   private:
    Bytes withinLimits(uint8_t index, const Bytes& angle) const;
};
