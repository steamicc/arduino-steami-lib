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

// The numbers of the MicroPython emulator. 1: the kit A, 2: the kit B, 3: three sensors of the
// Climate Action Kit, 4: its other modules, 5: the pH Sensor, 6: `restart <id> <ms>` and a
// restart taken as soon as the module has announced once.
static const int PROTOCOL = 6;
static const size_t MAX_LINE = 256;  // a longer command line is dropped without an answer
static const size_t MAX_LOG = 32;
static const size_t OUTPUT_PIECE = 32;    // characters written in one turn of the loop
static const uint32_t ANNOUNCE_MS = 523;  // the kit modules: 522 to 524
// Between two readings sent by a module, whatever streaming_interval says.
static const uint32_t STREAM_MS = 102;
static const uint32_t COPY_MS[] = {0, 20, 120};  // when the copies of an event leave (kit)
static const uint8_t HOLD = 0x81;
static const uint32_t CLICK_DOWN_MS = 50;
static const uint32_t CLICK_PERIOD_MS = 100;
static const uint32_t HOLD_MS = 500;
// Bounds: the board cannot recover from heap exhaustion (no exceptions), see the design.
static const int64_t MAX_CLICKS = 100;
static const size_t MAX_DELAYED = 256;
static const uint16_t BUTTON_PRESSURE = 0x101;
static const char NOT_VISIBLE[] = "restart not visible yet";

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

// The answers to print, handed out in small pieces: printing them must not stop the loop, which
// also answers the Jacdac line. A line is finished before the next one starts.
class Output {
   public:
    void put(const std::string& line) { rest_ += line + "\r\n"; }
    bool waiting() const { return !rest_.empty(); }
    // The next characters to write, at most OUTPUT_PIECE; empty when nothing waits.
    std::string piece();

   private:
    std::string rest_;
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
    bool held = false;  // the button is down since pressedAt
    uint32_t pressedAt = 0, nextHold = 0;
    std::map<uint8_t, uint32_t> streams;  // service index -> when its next reading is due
    std::map<uint8_t, uint32_t> waking;   // service index -> when a sensor that wakes is ready
};

struct DuePacket {
    std::array<uint8_t, 8> id;
    uint8_t index;
    uint16_t command;
    Bytes payload;
};

// What the emulator needs of the physical check (PhysicalCheck.h): the core links without it, so
// that a core with no check attached answers `physical` like an unknown command.
class PhysicalHook {
   public:
    virtual ~PhysicalHook() = default;
    virtual bool command(const std::vector<std::string>& args, Json& out, std::string& err) = 0;
    virtual void reset(uint32_t nowMs) = 0;
};

class Emulator {
   public:
    explicit Emulator(const char* impl = "arduino");

    // "OK {...}" or "ERR ...".
    std::string execute(const std::string& line, uint32_t nowMs);
    void receive(uint8_t flags, const uint8_t* deviceId, const std::vector<JacdacPacket>& packets,
                 uint16_t crc, uint32_t nowMs);
    // The packets to send now: answers, then announces, events and readings due. Idle: a shared
    // empty vector, nothing allocated. The result is valid until the next call.
    const std::vector<DuePacket>& due(uint32_t nowMs);
    size_t delayedCount() const { return delayed_.size(); }
    void badCrc(uint32_t n = 1) { badCrcs_ += n; }
    // With a check attached, `hello` has the capability, `physical` is its command and `reset`
    // turns it off. Not owned.
    void attachPhysical(PhysicalHook* p) { physical_ = p; }

    // Sorted by id, where the Python emulator keeps insertion order. No visible effect: an
    // answer comes only from the addressed slot and the library sorts devices by id (R5).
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
    bool cmdRestart(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdPress(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdRelease(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdClick(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdTurn(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdLevel(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdDistance(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdPh(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdLine(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdClimate(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdForce(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdGesture(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdPower(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdMagnet(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdMute(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdPhysical(const Words& args, uint32_t nowMs, Json& out, std::string& err);
    bool cmdAfter(const Words& args, uint32_t nowMs, Json& out, std::string& err);

    // Helpers; false with `err` set on a refusal.
    static bool argumentCount(const Words& args, size_t low, size_t high, std::string& err);
    static bool parseId(const std::string& text, std::array<uint8_t, 8>& id, std::string& err);
    Slot* findSlot(const std::string& text, std::string& err);
    Slot* findSlotOfKind(const std::string& text, const char* kind, std::string& err);
    static void trim(Slot& slot);
    // The module starts again, with its registers and counters as new.
    void powerUp(Slot& slot, uint32_t nowMs);
    // Ends the waking of the services whose time has come.
    static void settle(Slot& slot, uint32_t nowMs);
    // What a packet does to a sensor that sleeps: called once it has been answered.
    void sleepOrWake(Slot& slot, uint8_t index, uint16_t command, const Bytes& payload,
                     uint32_t nowMs);
    static void setReadings(Slot& slot, const std::map<uint8_t, Bytes>& readings, uint32_t nowMs);
    void resetStats();
    void runDelayed(uint32_t nowMs);
    void sendHolds(uint32_t nowMs);
    void planHolds();
    void stream(Slot& slot, uint8_t index, uint32_t nowMs);
    void sendReadings(uint32_t nowMs);
    void planStreams();
    void wake(uint32_t when);
    // `ms`: the time a hold or up event carries, -1 for none.
    void sendEvent(Slot& slot, uint8_t index, uint8_t code, uint32_t nowMs, int64_t ms = -1,
                   const Bytes& payload = Bytes());
    // Drops the copies of a module still to send: all of them, or only the last of an event.
    void dropCopies(const std::array<uint8_t, 8>& id, bool all, uint32_t nowMs);
    static bool buttonIndex(const Slot& slot, uint8_t& index, std::string& err);
    bool press(Slot& slot, bool down, uint32_t nowMs, std::string& err);
    void later(uint32_t when, const std::string& line, uint32_t nowMs);
    static bool parseInt(const std::string& text, int64_t& value, std::string& err);
    // Milliseconds from 0 to INT32_MAX.
    static bool parseDelay(const std::string& text, int64_t& value, std::string& err);
    static bool parseDecimal(const std::string& text, double& value, std::string& err);
    static bool parseBetween(const std::string& text, double low, double high, double& value,
                             std::string& err);
    static bool parsePercent(const std::string& text, double low, double& value, std::string& err);

    struct Event {
        uint32_t due;
        std::array<uint8_t, 8> id;
        uint8_t index;
        uint16_t command;
        Bytes payload;
        bool last;  // the last copy of its event
    };
    struct Delayed {
        uint32_t due;
        std::string line;
    };

    std::string impl_;
    PhysicalHook* physical_ = nullptr;
    std::map<std::string, int> order_;  // kind -> modules plugged since the last reset
    std::vector<DuePacket> answers_, out_;
    std::vector<Event> events_;
    std::vector<Delayed> delayed_;
    bool hasNext_ = false;  // an announce is due at nextAnnounce_
    uint32_t nextAnnounce_ = 0;
    bool hasHold_ = false;  // a hold event is due at nextHold_
    uint32_t nextHold_ = 0;
    bool hasStream_ = false;  // a reading is due at nextStream_
    uint32_t nextStream_ = 0;
    uint32_t resets_ = 0;  // counts `reset`, so that a delayed one is noticed by runDelayed()
    uint32_t frames_ = 0, gets_ = 0, sets_ = 0, commands_ = 0, badCrcs_ = 0;
};
