// SPDX-License-Identifier: GPL-3.0-or-later
// Command core of the Jacdac module emulator, ported from emulator_core.py
// (micropython-steami-lib). Command lines come in, "OK <json>" or "ERR <message>" go out.
// The core never reads a clock: every call gets `nowMs`. No Arduino header: it builds in the
// native env.

#pragma once

#include <stdint.h>

#include <array>
#include <map>
#include <string>
#include <vector>

#include "JacdacFrame.h"
#include "Json.h"
#include "ModuleModel.h"

static const size_t MAX_LINE = 256;  // a longer command line is dropped without an answer
static const size_t MAX_LOG = 32;

// Assembles pieces of text into complete lines (without the line end). Ctrl-C (0x03) is
// dropped. A line over MAX_LINE characters is dropped whole, without an answer; the lines
// after it are read normally.
class LineReader {
   public:
    std::vector<std::string> feed(const char* data, size_t n);

   private:
    std::string rest_;
    bool skipping_ = false;  // the end of an overlong line is still to come
};

// A plugged module and what the emulator tracks around its model.
struct Slot {
    Slot(const std::array<uint8_t, 8>& id, const KindInfo& kind, uint32_t nowMs)
        : model(id, kind), nextAnnounce(nowMs) {}

    ModuleModel model;
    bool announcing = true;
    uint32_t nextAnnounce;
    uint8_t announced = 0;  // restart counter of the last announce sent
    uint32_t gets = 0, dropped = 0;
};

struct DuePacket {
    std::array<uint8_t, 8> id;
    uint8_t index;
    uint16_t command;
    Bytes payload;
};

class Emulator {
   public:
    explicit Emulator(const char* impl = "arduino");

    // "OK {...}" or "ERR ...".
    std::string execute(const std::string& line, uint32_t nowMs);
    void receive(uint8_t flags, const uint8_t* deviceId, const std::vector<JacdacPacket>& packets,
                 uint16_t crc, uint32_t nowMs);
    const std::vector<DuePacket>& due(uint32_t nowMs);
    void badCrc(uint32_t n = 1) { badCrcs_ += n; }

    std::map<std::array<uint8_t, 8>, Slot> slots;  // plugged modules by device id

   private:
    using Words = std::vector<std::string>;
    // A command writes its answer into `out` (an object) or sets `err` and returns false.
    using Handler = bool (Emulator::*)(const Words& args, uint32_t nowMs, Json& out,
                                       std::string& err);
    struct Command {
        const char* name;
        Handler handler;
    };
    static const Command COMMANDS[];

    bool cmdHello(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdReset(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdPlug(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdUnplug(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdReplug(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdState(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdStats(const Words& args, uint32_t nowMs, Json& out, std::string& err);

    // Helpers; false with `err` set on a refusal.
    static bool argumentCount(const Words& args, size_t low, size_t high, std::string& err);
    static bool parseId(const std::string& text, std::array<uint8_t, 8>& id, std::string& err);
    Slot* findSlot(const std::string& text, std::string& err);
    static void trim(Slot& slot);
    void resetStats();

    std::string impl_;
    std::map<std::string, int> order_;  // kind -> modules plugged since the last reset
    uint32_t frames_ = 0, gets_ = 0, sets_ = 0, commands_ = 0, badCrcs_ = 0;
};
