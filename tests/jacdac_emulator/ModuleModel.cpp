// SPDX-License-Identifier: GPL-3.0-or-later
// Behaviour of an emulated Jacdac kit module, ported from jacdac_model.py.

#include "ModuleModel.h"

#include <math.h>
#include <string.h>

namespace {

const uint32_t LED = 0x1609D4F0;
const uint32_t REFLECTED = 0x126C4CB2;
const uint32_t SERVO = 0x12FC9103;
const uint32_t RELAY = 0x183FE656;
const uint32_t STRIP = 0x126F00E0;
const uint16_t NUM_PIXELS = 0x081, RUN = 0x0081;                     // a register and a command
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

// The registers of a sensor that sleeps after a power-up. `asleep`: its reading then, empty if it
// does not answer.
std::map<RegKey, Bytes> sleeper(uint8_t index, const Bytes& asleep,
                                std::map<uint16_t, Bytes> extra = {}) {
    extra[INTENSITY] = {0x00};
    extra[STATUS] = SLEEPING;
    std::map<RegKey, Bytes> out = sensor(index, asleep, extra);
    if (asleep.empty())
        out.erase({index, READING});
    return out;
}

std::map<RegKey, Bytes> env() {
    std::map<RegKey, Bytes> out = sleeper(1, Bytes());
    for (const auto& r : sleeper(2, Bytes()))
        out.insert(r);
    return out;
}

// Only the product id was read: these are the defaults of the specification.
std::map<RegKey, Bytes> strip() {
    return {{{1, 0x001}, {15}},          // brightness, u0.8
            {{1, 0x007}, {200, 0}},      // max_power, mA
            {{1, NUM_PIXELS}, {15, 0}},  //
            {{1, 0x180}, {15}}};         // actual brightness
}

std::map<RegKey, Bytes> rotary(uint8_t encoder, uint8_t button) {
    // Encoder: 20 clicks per turn.
    std::map<RegKey, Bytes> out =
        sensor(encoder, {0, 0, 0, 0}, {{0x180, {20, 0}}, {0x181, {0x01}}});
    for (const auto& r : sensor(button, {0, 0}, {{0x180, {0x00}}}))
        out.insert(r);
    return out;
}

std::map<RegKey, Bytes> ring(uint8_t brightness) {
    return {{{1, 0x182}, {0x08, 0x00}}, {{1, 0x001}, {brightness}},  // u0.8
            {{1, 0x002}, Bytes(24, 0)}, {{1, 0x007}, {0x4B, 0x00}},  // max_power, 75 mA
            {{1, 0x107}, {0x02}},                                    // variant
            {{1, 0x180}, {brightness}}};                             // actual brightness
}

std::map<RegKey, Bytes> line() {
    std::map<RegKey, Bytes> out;
    for (uint8_t index : {1, 2, 3}) {
        for (const auto& r : sleeper(index, {0, 0}))
            out.insert(r);
    }
    return out;
}

// One service per output: not a sensor, it streams nothing.
std::map<RegKey, Bytes> servo(uint8_t outputs, uint16_t maxDegrees) {
    std::map<RegKey, Bytes> out;
    for (uint8_t index = 1; index <= outputs; index++) {
        out[{index, 0x001}] = {0x00};  // enabled
        out[{index, ANGLE}] = Bytes(4, 0);
        out[{index, MIN_ANGLE}] = Bytes(4, 0);
        out[{index, MAX_ANGLE}] = {0x00, 0x00, static_cast<uint8_t>(maxDegrees),
                                   static_cast<uint8_t>(maxDegrees >> 8)};
    }
    return out;
}

// The Breakout Board: three servo outputs that turn to 270 degrees, then the relay of its pump.
std::map<RegKey, Bytes> breakout() {
    std::map<RegKey, Bytes> out = servo(3, 270);
    out[{4, 0x001}] = {0x00};  // open
    return out;
}

int32_t getLe32(const Bytes& in) {
    return static_cast<int32_t>(in[0] | in[1] << 8 | in[2] << 16 |
                                static_cast<uint32_t>(in[3]) << 24);
}

// The values read on the kit A. The variant of the Light Sensor was not read: it has none here.
// 7 to 13 are the kit B, with the values, the sleep and the ms to wake read on the modules; one
// Power module is two devices, one per channel. 17 is its ultrasonic: product id of the catalogue,
// and a sleep assumed from the other sensors of the kit. moisture, solar, sonar, dial, touch,
// lights and line are the Climate Action Kit: services, sleep and first registers as read on the
// modules, but the 100 ms to wake are made up. The Sonar Sensor gives its range and its error as 4,
// without the scale of the service. breakout is the Breakout Board of that kit, also as read. ph is
// the pH Sensor of Forward Education, from the catalogue.
const std::vector<KindInfo>& kinds() {
    static const std::vector<KindInfo> table = {
        {"keycap", 1, {BUTTON}, 926152985, sensor(1, {0, 0}, {{0x180, {0x00}}})},
        {"rotary", 2, {ENCODER, BUTTON}, 984959466, rotary(1, 2)},
        {"slider", 3, {0x1F274746}, 1054684252, sensor(1, {0, 0}, {{0x107, {0x01}}})},
        {"light", 4, {0x17DC9A1C}, 1017391393, sensor(1, {0, 0})},
        {"magnet", 5, {0x12FE180F}, 1018441315, sensor(1, {0, 0}, {{0x107, {0x01}}})},
        {"ring", 6, {LED}, 924243657, ring(0x64)},
        {"env",
         7,
         {0x1421BAC7, 0x16C810B8},
         0x3B86B4D2,
         env(),
         climateReadings(22, 45),
         {{1, 175}, {2, 109}},
         true},
        {"accelerometer",
         8,
         {0x1F140409},
         0x3D771E1C,
         sleeper(1, Bytes(12, 0)),
         forceReadings(0, 0, -1),
         {{1, 77}}},
        {"relay", 9, {RELAY}, 0x317F1A95, {{{1, 0x001}, {0x00}}}},
        {"haptic", 10, {0x183FC4A2}, 0x31F09E86, {}},
        {"servo", 11, {SERVO, SERVO}, 0x36BE6512, servo(2, 180)},
        {"strip", 12, {STRIP}, 0x3D9D8AE4, strip()},
        {"power", 13, {0x1FA4C95A}, 0x3C8BAEF1, {{{1, POWER_STATUS}, {0x01}}}},
        {"moisture",
         14,
         {0x1D4AA3B3},
         870361737,
         sleeper(1, {0, 0}, {{0x107, {0x02}}}),
         ratioReadings({50}),
         {{1, 100}}},
        {"solar", 15, {0x17DC9A1C}, 1005257879, sensor(1, {0, 0}, {{0x107, {0x01}}})},
        {"sonar",
         16,
         {0x141A6B8A},
         926591985,
         sleeper(1, Bytes(), {{0x104, Bytes(4, 0)}, {0x105, {4, 0, 0, 0}}, {0x106, {4, 0, 0, 0}}}),
         distanceReading(50),
         {{1, 100}}},
        {"ultrasonic",
         17,
         {0x141A6B8A},
         983895657,
         sleeper(1, Bytes(4, 0)),
         distanceReading(50),
         {{1, 100}}},
        {"dial", 18, {ENCODER, BUTTON}, 932148851, rotary(1, 2)},
        {"touch", 19, {BUTTON}, 1064434129, sensor(1, {0, 0}, {{0x180, {0x00}}})},
        {"lights", 20, {LED}, 1054009247, ring(0x0F)},
        {"line",
         21,
         {REFLECTED, REFLECTED, REFLECTED},
         1000568338,
         line(),
         ratioReadings({100, 100, 100}),
         {{1, 100}, {2, 100}, {3, 100}}},
        {"ph", 22, {0x1E9778C5}, 931094303, sensor(1, {0, 0})},
        {"breakout", 23, {SERVO, SERVO, SERVO, RELAY}, 943529908, breakout()},
    };
    return table;
}

void putLe32(Bytes& out, uint32_t v) {
    for (int i = 0; i < 4; i++)
        out.push_back((v >> (8 * i)) & 0xFF);
}

}  // namespace

Bytes le32(uint32_t v) {
    Bytes out;
    putLe32(out, v);
    return out;
}

std::map<uint8_t, Bytes> climateReadings(double celsius, double percent) {
    const int32_t temperature = static_cast<int32_t>(nearbyint(celsius * 1024));  // i22.10
    return {{1, le32(static_cast<uint32_t>(temperature))},
            {2, le32(static_cast<uint32_t>(nearbyint(percent * 1024)))}};  // u22.10
}

std::map<uint8_t, Bytes> ratioReadings(const std::vector<double>& percents) {
    std::map<uint8_t, Bytes> out;
    for (double percent : percents) {
        const uint32_t raw = static_cast<uint32_t>(nearbyint(percent * 65535 / 100));  // u0.16
        out[static_cast<uint8_t>(out.size() + 1)] = {static_cast<uint8_t>(raw & 0xFF),
                                                     static_cast<uint8_t>(raw >> 8)};
    }
    return out;
}

std::map<uint8_t, Bytes> distanceReading(double cm) {
    return {{1, le32(static_cast<uint32_t>(nearbyint(cm * 65536 / 100)))}};  // u16.16 metres
}

// The chip is turned on the module. Read on the kit: flat, components up: raw z = 1; left edge
// down: raw y = 1; bottom edge down: raw x = 1 (z = -1, x = -1 and y = 1 in the library).
std::map<uint8_t, Bytes> forceReadings(double x, double y, double z) {
    Bytes raw;
    for (double g : {y, -x, -z})
        putLe32(raw, static_cast<uint32_t>(static_cast<int32_t>(nearbyint(g * 1048576))));
    return {{1, raw}};
}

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
    : id(id), kind(&kind), trueReadings(kind.readings) {
    resetRegisters();
}

void ModuleModel::resetRegisters() {
    registers.clear();
    for (const auto& r : kind->registers)
        registers[r.first] = r.second;
    Bytes product;
    putLe32(product, kind->product);
    registers[{0, 0x181}] = product;
    pixels.clear();
}

void ModuleModel::sleep(uint8_t index) {
    registers[{index, STATUS}] = SLEEPING;
    const auto asleep = kind->registers.find({index, READING});
    if (asleep == kind->registers.end())
        registers.erase({index, READING});
    else
        registers[{index, READING}] = asleep->second;
}

void ModuleModel::wake(uint8_t index) {
    if (!kind->readyOnceAsked)
        registers[{index, STATUS}] = READY;
    registers[{index, READING}] = trueReadings.at(index);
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
            if (reg == 0x001 && (kind->services[0] == LED || kind->services[0] == STRIP))
                registers[{1, 0x180}] = data;  // the power cap is not modelled
        }
        if ((flags & 0x02) && acks)
            out.push_back({0x3F, crc, Bytes()});
    } else {
        if (kind->services[0] != STRIP || command != RUN || !draw(data))
            commands.push_back({index, command, data});
        if (type == 0 && (flags & 0x02) && acks)  // any frame can ask for it
            out.push_back({0x3F, crc, Bytes()});
    }
    return out;
}

// Runs a light program made of one setall and one show; false for any other.
bool ModuleModel::draw(const Bytes& program) {
    const size_t size = program.size() > 2 ? 3 * program[2] : 0;
    // setall, then show and its duration: nothing else
    if (size == 0 || program.size() != size + 5 || program[0] != 0xD0 || program[1] != 0xC0 ||
        program[3 + size] != 0xD5)
        return false;
    size_t count = 0;
    const Bytes& length = registers.at({1, NUM_PIXELS});  // a SET can give it any size
    for (size_t i = length.size() < 2 ? length.size() : 2; i > 0; i--)
        count = count << 8 | length[i - 1];
    pixels.resize(3 * (count < MAX_STRIP_PIXELS ? count : MAX_STRIP_PIXELS));
    for (size_t i = 0; i < pixels.size(); i++)
        pixels[i] = program[3 + i % size];
    shows++;
    return true;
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
