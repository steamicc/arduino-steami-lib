// SPDX-License-Identifier: GPL-3.0-or-later
// Behaviour of an emulated Jacdac kit module, ported from jacdac_model.py.

#include "ModuleModel.h"

#include <string.h>

namespace {

const uint32_t BUTTON = 0x1473A263;

const std::vector<KindInfo>& kinds() {
    static const std::vector<KindInfo> table = {
        {"keycap", 1, {BUTTON}, 926152985, {{{1, 0x101}, {0x00, 0x00}}}},
        {"rotary",
         2,
         {0x10FA29C9, BUTTON},
         984959466,
         {{{1, 0x101}, {0, 0, 0, 0}}, {{2, 0x101}, {0, 0}}}},
        {"slider", 3, {0x1F274746}, 1054684252, {{{1, 0x101}, {0x00, 0x00}}}},
        {"light", 4, {0x17DC9A1C}, 973683863, {{{1, 0x101}, {0x00, 0x00}}}},
        {"magnet", 5, {0x12FE180F}, 881631743, {{{1, 0x101}, {0x00, 0x00}}}},
        {"ring",
         6,
         {0x1609D4F0},
         924243657,
         {{{1, 0x182}, {0x08, 0x00}},
          {{1, 0x001}, {0x00, 0x00}},
          {{1, 0x002}, Bytes(24, 0)},
          {{1, 0x007}, {0xC8, 0x00}}}},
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
    Bytes out = {static_cast<uint8_t>(restarts & 0x0F), 0, 0, 0};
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
        registers[{index, reg}] = data;
        if ((flags & 0x02) && acks)
            out.push_back({0x3F, crc, Bytes()});
    } else {
        commands.push_back({index, command, data});
    }
    return out;
}

OutPacket ModuleModel::event(uint8_t index, uint8_t code) {
    counter = counter % 127 + 1;
    return {index, static_cast<uint16_t>(0x8000 | counter << 8 | code), Bytes()};
}
