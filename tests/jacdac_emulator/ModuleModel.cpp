// SPDX-License-Identifier: GPL-3.0-or-later
// Behaviour of an emulated Jacdac kit module, ported from jacdac_model.py.

#include "ModuleModel.h"

#include <string.h>

namespace {

const uint32_t LED = 0x1609D4F0;
const uint32_t REFLECTED = 0x126C4CB2;
const uint32_t SERVO = 0x12FC9103;
const uint16_t ANGLE = 0x002, MIN_ANGLE = 0x110, MAX_ANGLE = 0x111;  // i16.16 degrees
// Read on the kit: status light 0x10, acks 0x100 and broadcast 0x200 supported.
const uint16_t ANNOUNCE_FLAGS = 0x0310;

// The registers a sensor service of the kit answers, reading included.
std::map<RegKey, Bytes> sensor(uint8_t index, const Bytes& reading,
                               const std::map<uint16_t, Bytes>& extra = {}) {
    std::map<RegKey, Bytes> out = {{{index, STREAMING_SAMPLES}, {0x00}},
                                   {{index, 0x004}, {100, 0, 0, 0}},  // streaming_interval, ms
                                   {{index, READING}, reading}};
    for (const auto& e : extra)
        out[{index, e.first}] = e.second;
    return out;
}

std::map<RegKey, Bytes> rotary(uint8_t encoder, uint8_t button) {
    // Encoder: 20 clicks per turn.
    std::map<RegKey, Bytes> out =
        sensor(encoder, {0, 0, 0, 0}, {{0x180, {20, 0}}, {0x181, {0x01}}});
    for (const auto& r : sensor(button, {0, 0}, {{0x180, {0x00}}}))
        out.insert(r);
    return out;
}

std::map<RegKey, Bytes> ring() {
    return {{{1, 0x182}, {0x08, 0x00}}, {{1, 0x001}, {0x64}},        // brightness, u0.8
            {{1, 0x002}, Bytes(24, 0)}, {{1, 0x007}, {0x4B, 0x00}},  // max_power, 75 mA
            {{1, 0x107}, {0x02}},                                    // variant
            {{1, 0x180}, {0x64}}};                                   // actual brightness
}

std::map<RegKey, Bytes> line() {
    std::map<RegKey, Bytes> out;
    for (uint8_t index : {1, 2, 3}) {
        for (const auto& r : sensor(index, {0, 0}))
            out.insert(r);
    }
    return out;
}

// One service per output: not a sensor, it streams nothing.
std::map<RegKey, Bytes> servo() {
    std::map<RegKey, Bytes> out;
    for (uint8_t index : {1, 2}) {
        out[{index, 0x001}] = {0x00};  // enabled
        out[{index, ANGLE}] = Bytes(4, 0);
        out[{index, MIN_ANGLE}] = Bytes(4, 0);
        out[{index, MAX_ANGLE}] = {0x00, 0x00, 0xB4, 0x00};  // 180 degrees
    }
    return out;
}

int32_t getLe32(const Bytes& in) {
    return static_cast<int32_t>(in[0] | in[1] << 8 | in[2] << 16 |
                                static_cast<uint32_t>(in[3]) << 24);
}

// The values read on the kit A. The variant of the Light Sensor was not read: it has none here.
// moisture, solar and sonar (Climate Action Kit): the services and product ids of the catalogue of
// microsoft/jacdac, and the registers the specification requires. No module was read. 7 to 13 are
// the kit B of the MicroPython emulator, 17 its ultrasonic: only the servo is played here, with the
// product id and the limits read on the module. dial, touch, lights and line are of the
// Climate Action Kit too; the first three have the registers of the kit A, and lights the eight
// LEDs its MakeCode extension names. ph is the pH Sensor of Forward Education, from the catalogue.
const std::vector<KindInfo>& kinds() {
    static const std::vector<KindInfo> table = {
        {"keycap", 1, {BUTTON}, 926152985, sensor(1, {0, 0}, {{0x180, {0x00}}})},
        {"rotary", 2, {ENCODER, BUTTON}, 984959466, rotary(1, 2)},
        {"slider", 3, {0x1F274746}, 1054684252, sensor(1, {0, 0}, {{0x107, {0x01}}})},
        {"light", 4, {0x17DC9A1C}, 1017391393, sensor(1, {0, 0})},
        {"magnet", 5, {0x12FE180F}, 1018441315, sensor(1, {0, 0}, {{0x107, {0x01}}})},
        {"ring", 6, {LED}, 924243657, ring()},
        {"servo", 11, {SERVO, SERVO}, 0x36BE6512, servo()},
        {"moisture", 14, {0x1D4AA3B3}, 870361737, sensor(1, {0, 0})},
        {"solar", 15, {0x17DC9A1C}, 1005257879, sensor(1, {0, 0})},
        {"sonar", 16, {0x141A6B8A}, 926591985, sensor(1, {0, 0, 0, 0})},
        {"dial", 18, {BUTTON, ENCODER}, 932148851, rotary(2, 1)},
        {"touch", 19, {BUTTON}, 1064434129, sensor(1, {0, 0}, {{0x180, {0x00}}})},
        {"lights", 20, {LED}, 1054009247, ring()},
        {"line", 21, {REFLECTED, REFLECTED, REFLECTED}, 1000568338, line()},
        {"ph", 22, {0x1E9778C5}, 931094303, sensor(1, {0, 0})},
    };
    return table;
}

void putLe32(Bytes& out, uint32_t v) {
    for (int i = 0; i < 4; i++)
        out.push_back((v >> (8 * i)) & 0xFF);
}

}  // namespace

const KindInfo* findKind(const std::string& name) {
    for (const KindInfo& k : kinds()) {
        if (name == k.name)
            return &k;
    }
    return nullptr;
}

uint8_t serviceIndex(const KindInfo& kind, uint32_t serviceClass) {
    for (size_t i = 0; i < kind.services.size(); i++) {
        if (kind.services[i] == serviceClass)
            return static_cast<uint8_t>(i + 1);
    }
    return 0;
}

ModuleModel::ModuleModel(const std::array<uint8_t, 8>& id, const KindInfo& kind)
    : id(id), kind(&kind) {
    resetRegisters();
}

void ModuleModel::resetRegisters() {
    registers.clear();
    for (const auto& r : kind->registers)
        registers[r.first] = r.second;
    Bytes product;
    putLe32(product, kind->product);
    registers[{0, 0x181}] = product;
}

Bytes ModuleModel::announcePayload() const {
    const uint16_t flags = ANNOUNCE_FLAGS | (restarts & 0x0F);
    Bytes out = {static_cast<uint8_t>(flags), static_cast<uint8_t>(flags >> 8), 0, 0};
    for (uint32_t s : kind->services)
        putLe32(out, s);
    return out;
}

void ModuleModel::climb() {
    if (restarts < 15)
        restarts++;
}

std::vector<OutPacket> ModuleModel::handle(uint8_t flags, const uint8_t* deviceId, uint8_t index,
                                           uint16_t command, const uint8_t* payload, uint8_t len,
                                           uint16_t crc) {
    std::vector<OutPacket> out;
    if (!(flags & 0x01))
        return out;
    if (flags & 0x04)
        return out;  // broadcast: dropped without the aa mark, ignored with it
    if (memcmp(deviceId, id.data(), 8) != 0 || silent)
        return out;
    Bytes data(payload, payload + len);
    uint16_t type = command & 0xF000, reg = command & 0x0FFF;
    auto it = registers.find({index, reg});
    if (type == 0x1000 && it != registers.end()) {
        if (answersGets)
            out.push_back({index, command, it->second});
    } else if (type == 0x2000) {
        writes.push_back({index, reg, data});
        if (it != registers.end()) {  // else acked and dropped, as the kit does
            if (kind->services[0] == SERVO && reg == ANGLE && data.size() == 4)
                data = withinLimits(index, data);
            it->second = data;
            if (reg == 0x001 && kind->services[0] == LED)
                registers[{1, 0x180}] = data;  // the power cap is not modelled
        }
        if ((flags & 0x02) && acks)
            out.push_back({0x3F, crc, Bytes()});
    } else {
        commands.push_back({index, command, data});
        if (type == 0 && (flags & 0x02) && acks)  // any frame can ask for it
            out.push_back({0x3F, crc, Bytes()});
    }
    return out;
}

// The angle a servo keeps: the one asked, or its nearest limit.
Bytes ModuleModel::withinLimits(uint8_t index, const Bytes& angle) const {
    const Bytes& low = registers.at({index, MIN_ANGLE});
    const Bytes& high = registers.at({index, MAX_ANGLE});
    if (low.size() != 4 || high.size() != 4)  // a SET of another length can resize any register
        return angle;
    if (getLe32(angle) < getLe32(low))
        return low;
    return getLe32(angle) > getLe32(high) ? high : angle;
}

OutPacket ModuleModel::event(uint8_t index, uint8_t code, const Bytes& payload) {
    counter = counter % 127 + 1;
    return {index, static_cast<uint16_t>(0x8000 | counter << 8 | code), payload};
}
