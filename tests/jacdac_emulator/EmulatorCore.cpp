// SPDX-License-Identifier: GPL-3.0-or-later

#include "EmulatorCore.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>

std::vector<std::string> LineReader::feed(const char* data, size_t n) {
    std::vector<std::string> lines;
    for (size_t i = 0; i < n; i++) {
        char c = data[i];
        if (c == '\x03')
            continue;
        if (c == '\n') {
            if (skipping_) {
                skipping_ = false;  // the end of an overlong line gets no answer
            } else {
                while (!rest_.empty() && rest_.back() == '\r')
                    rest_.pop_back();
                lines.push_back(rest_);
            }
            rest_.clear();
        } else if (!skipping_) {
            rest_ += c;
            if (rest_.size() > MAX_LINE) {
                rest_.clear();
                skipping_ = true;
            }
        }
    }
    return lines;
}

std::string Output::piece() {
    const std::string next = rest_.substr(0, OUTPUT_PIECE);
    rest_.erase(0, next.size());
    return next;
}

const Emulator::Command Emulator::COMMANDS[] = {
    {"hello", &Emulator::cmdHello},       {"reset", &Emulator::cmdReset},
    {"plug", &Emulator::cmdPlug},         {"unplug", &Emulator::cmdUnplug},
    {"replug", &Emulator::cmdReplug},     {"state", &Emulator::cmdState},
    {"stats", &Emulator::cmdStats},       {"restart", &Emulator::cmdRestart},
    {"press", &Emulator::cmdPress},       {"release", &Emulator::cmdRelease},
    {"click", &Emulator::cmdClick},       {"turn", &Emulator::cmdTurn},
    {"level", &Emulator::cmdLevel},       {"magnet", &Emulator::cmdMagnet},
    {"mute", &Emulator::cmdMute},         {"after", &Emulator::cmdAfter},
    {"physical", &Emulator::cmdPhysical}, {"distance", &Emulator::cmdDistance},
    {"line", &Emulator::cmdLine},         {"ph", &Emulator::cmdPh},
    {"climate", &Emulator::cmdClimate},   {"force", &Emulator::cmdForce},
    {"gesture", &Emulator::cmdGesture},   {"power", &Emulator::cmdPower},
};

Emulator::Emulator(const char* impl) : impl_(impl) {}

void Emulator::resetStats() {
    frames_ = gets_ = sets_ = commands_ = badCrcs_ = 0;
}

// Line interface

std::string Emulator::execute(const std::string& line, uint32_t nowMs) {
    Words words;
    std::string word;
    for (char c : line) {
        if (isspace(static_cast<unsigned char>(c))) {
            if (!word.empty())
                words.push_back(word);
            word.clear();
        } else {
            word += c;
        }
    }
    if (!word.empty())
        words.push_back(word);
    if (words.empty())
        return "ERR empty command";
    for (const Command& command : COMMANDS) {
        if (words[0] != command.name)
            continue;
        Words args(words.begin() + 1, words.end());
        Json out;
        std::string err;
        if (!(this->*command.handler)(args, nowMs, out, err))
            return "ERR " + err;
        return "OK " + out.text();
    }
    return "ERR unknown command " + words[0];
}

// Packets (Task 3)

static bool reached(uint32_t now, uint32_t when) {
    return static_cast<int32_t>(now - when) >= 0;
}

void Emulator::receive(uint8_t flags, const uint8_t* deviceId,
                       const std::vector<JacdacPacket>& packets, uint16_t crc, uint32_t nowMs) {
    if (flags & 0x01)  // not the emulator's own echo, nor another module's frame
        frames_++;
    for (const JacdacPacket& packet : packets) {
        if (flags & 0x01) {
            uint16_t type = packet.command & 0xF000;
            if (type == 0x1000)
                gets_++;
            else if (type == 0x2000)
                sets_++;
            else
                commands_++;
        }
        for (auto& entry : slots) {
            Slot& slot = entry.second;
            bool addressed = (flags & 0x01) && memcmp(entry.first.data(), deviceId, 8) == 0 &&
                             !slot.model.silent;
            if (addressed)
                settle(slot, nowMs);
            if (addressed && (packet.command & 0xF000) == 0x1000)
                slot.gets++;
            for (OutPacket& answer :
                 slot.model.handle(flags, deviceId, packet.serviceIndex, packet.command,
                                   packet.payload, packet.len, crc))
                answers_.push_back({entry.first, answer.index, answer.command, answer.payload});
            if (addressed && packet.command == (0x2000 | STREAMING_SAMPLES))
                stream(slot, packet.serviceIndex, nowMs);
            if (addressed && slot.model.trueReadings.count(packet.serviceIndex))
                sleepOrWake(slot, packet.serviceIndex, packet.command,
                            Bytes(packet.payload, packet.payload + packet.len), nowMs);
        }
    }
    for (auto& entry : slots)
        trim(entry.second);
}

const std::vector<DuePacket>& Emulator::due(uint32_t nowMs) {
    static const std::vector<DuePacket> nothing;
    if (!(!answers_.empty() || !events_.empty() || !delayed_.empty() ||
          (hasNext_ && reached(nowMs, nextAnnounce_)) || (hasHold_ && reached(nowMs, nextHold_)) ||
          (hasStream_ && reached(nowMs, nextStream_))))
        return nothing;
    if (!delayed_.empty())
        runDelayed(nowMs);
    if (hasHold_ && reached(nowMs, nextHold_))
        sendHolds(nowMs);
    out_.clear();
    out_.swap(answers_);
    bool upcoming = false;
    uint32_t soonest = 0;
    for (auto& entry : slots) {
        Slot& slot = entry.second;
        if (!slot.announcing)
            continue;
        if (reached(nowMs, slot.nextAnnounce)) {
            slot.announced = slot.model.restarts;
            out_.push_back({entry.first, 0, 0x0000, slot.model.announcePayload()});
            slot.model.climb();
            slot.nextAnnounce += ANNOUNCE_MS;
            if (reached(nowMs, slot.nextAnnounce))
                slot.nextAnnounce = nowMs + ANNOUNCE_MS;
        }
        if (!upcoming || static_cast<int32_t>(slot.nextAnnounce - soonest) < 0) {
            upcoming = true;
            soonest = slot.nextAnnounce;
        }
    }
    hasNext_ = upcoming;
    nextAnnounce_ = soonest;
    if (!events_.empty()) {
        size_t kept = 0;
        for (size_t i = 0; i < events_.size(); i++) {
            Event& item = events_[i];
            if (reached(nowMs, item.due)) {
                auto found = slots.find(item.id);
                if (found != slots.end() && !found->second.model.silent)
                    out_.push_back({item.id, item.index, item.command, std::move(item.payload)});
            } else {
                if (kept != i)
                    events_[kept] = std::move(item);
                kept++;
            }
        }
        events_.resize(kept);
    }
    if (hasStream_ && reached(nowMs, nextStream_))
        sendReadings(nowMs);
    return out_.empty() ? nothing : out_;
}

// A delayed command may add actions (click) or clear them (reset): take the list first; the
// actions not yet due are put back unless a reset ran.
void Emulator::runDelayed(uint32_t nowMs) {
    std::vector<Delayed> pending;
    pending.swap(delayed_);
    uint32_t resets = resets_;
    std::vector<Delayed> later;
    for (Delayed& item : pending) {
        if (resets_ != resets)
            return;  // a reset ran: the older actions are gone
        if (reached(nowMs, item.due))
            execute(item.line, nowMs);
        else
            later.push_back(std::move(item));
    }
    if (resets_ == resets && !later.empty()) {
        later.insert(later.end(), std::make_move_iterator(delayed_.begin()),
                     std::make_move_iterator(delayed_.end()));
        delayed_.swap(later);
    }
}

void Emulator::sendHolds(uint32_t nowMs) {
    for (auto& entry : slots) {
        Slot& slot = entry.second;
        uint8_t index;
        std::string err;
        if (!slot.held || !reached(nowMs, slot.nextHold) || !buttonIndex(slot, index, err))
            continue;
        sendEvent(slot, index, HOLD, nowMs, slot.nextHold - slot.pressedAt);
        slot.nextHold += HOLD_MS;
    }
    planHolds();
}

// Keep the earliest hold due, so that an idle due() has one time to compare.
void Emulator::planHolds() {
    hasHold_ = false;
    for (const auto& entry : slots) {
        const Slot& slot = entry.second;
        if (slot.held && (!hasHold_ || static_cast<int32_t>(slot.nextHold - nextHold_) < 0)) {
            hasHold_ = true;
            nextHold_ = slot.nextHold;
        }
    }
}

// The board wrote streaming_samples: readings start one period later, 0 stops them.
void Emulator::stream(Slot& slot, uint8_t index, uint32_t nowMs) {
    auto left = slot.model.registers.find({index, STREAMING_SAMPLES});
    if (left == slot.model.registers.end())
        return;  // not a sensor service
    if (!left->second.empty() && left->second[0] != 0)
        slot.streams[index] = nowMs + STREAM_MS;
    else
        slot.streams.erase(index);
    planStreams();
}

void Emulator::settle(Slot& slot, uint32_t nowMs) {
    for (auto it = slot.waking.begin(); it != slot.waking.end();) {
        if (reached(nowMs, it->second)) {
            slot.model.wake(it->first);
            it = slot.waking.erase(it);
        } else {
            ++it;
        }
    }
}

void Emulator::sleepOrWake(Slot& slot, uint8_t index, uint16_t command, const Bytes& payload,
                           uint32_t nowMs) {
    const bool any = std::any_of(payload.begin(), payload.end(), [](uint8_t b) { return b != 0; });
    const bool setsIntensity = command == (0x2000 | INTENSITY);
    const bool asksReading = command == (0x1000 | READING);
    Bytes& status = slot.model.registers[{index, STATUS}];
    if (setsIntensity && !any) {
        slot.waking.erase(index);
        slot.model.sleep(index);
        slot.model.registers[{index, STREAMING_SAMPLES}] = {0x00};
        stream(slot, index, nowMs);
    } else if (status == SLEEPING &&
               (setsIntensity || asksReading || (command == (0x2000 | STREAMING_SAMPLES) && any))) {
        status = INITIALIZING;
        slot.waking[index] = nowMs + slot.model.kind->wakeMs.at(index);
    } else if (asksReading && slot.waking.count(index) == 0) {
        status = READY;
    }
}

void Emulator::setReadings(Slot& slot, const std::map<uint8_t, Bytes>& readings, uint32_t nowMs) {
    settle(slot, nowMs);
    ModuleModel& model = slot.model;
    model.trueReadings = readings;
    for (const auto& entry : readings) {
        if (model.registers[{entry.first, STATUS}] != SLEEPING &&
            slot.waking.count(entry.first) == 0)
            model.registers[{entry.first, READING}] = entry.second;
    }
}

void Emulator::sendReadings(uint32_t nowMs) {
    for (auto& entry : slots) {
        Slot& slot = entry.second;
        settle(slot, nowMs);
        for (auto it = slot.streams.begin(); it != slot.streams.end();) {
            if (!reached(nowMs, it->second)) {
                ++it;
                continue;
            }
            const uint8_t index = it->first;
            const auto reading = slot.model.registers.find({index, READING});
            // An Env Sensor has no reading before it is awake.
            if (reading != slot.model.registers.end() && !slot.model.silent) {
                out_.push_back(
                    {entry.first, index, static_cast<uint16_t>(0x1000 | READING), reading->second});
                if (slot.model.trueReadings.count(index) && slot.waking.count(index) == 0)
                    slot.model.registers[{index, STATUS}] = READY;
            }
            Bytes& samples = slot.model.registers[{index, STREAMING_SAMPLES}];
            const uint8_t left = samples[0] - 1;
            samples = {left};
            if (left != 0) {
                it->second += STREAM_MS;
                ++it;
            } else {
                it = slot.streams.erase(it);
            }
        }
    }
    planStreams();
}

void Emulator::planStreams() {
    hasStream_ = false;
    for (const auto& entry : slots) {
        for (const auto& stream : entry.second.streams) {
            if (!hasStream_ || static_cast<int32_t>(stream.second - nextStream_) < 0) {
                hasStream_ = true;
                nextStream_ = stream.second;
            }
        }
    }
}

// An announce is due at `when`: due() must not skip it.
void Emulator::wake(uint32_t when) {
    if (!hasNext_ || static_cast<int32_t>(when - nextAnnounce_) < 0) {
        hasNext_ = true;
        nextAnnounce_ = when;
    }
}

void Emulator::sendEvent(Slot& slot, uint8_t index, uint8_t code, uint32_t nowMs, int64_t ms,
                         const Bytes& payload) {
    // A new event replaces the last copy of the module's previous one, as on the kit.
    dropCopies(slot.model.id, false, nowMs);
    OutPacket packet = slot.model.event(index, code, payload);
    for (uint32_t delay : COPY_MS) {
        Bytes carried = packet.payload;
        if (ms >= 0)  // each copy of a hold gives the time at which it leaves
            carried = le32(static_cast<uint32_t>(ms) + (code == HOLD ? delay : 0));
        events_.push_back({nowMs + delay, slot.model.id, packet.index, packet.command, carried,
                           delay == COPY_MS[2]});
    }
}

void Emulator::dropCopies(const std::array<uint8_t, 8>& id, bool all, uint32_t nowMs) {
    events_.erase(std::remove_if(events_.begin(), events_.end(),
                                 [&](const Event& e) {
                                     return e.id == id &&
                                            (all || (e.last && !reached(nowMs, e.due)));
                                 }),
                  events_.end());
}

bool Emulator::buttonIndex(const Slot& slot, uint8_t& index, std::string& err) {
    index = serviceIndex(*slot.model.kind, BUTTON);
    if (index == 0) {
        err = std::string(slot.model.kind->name) + " has no button";
        return false;
    }
    return true;
}

bool Emulator::press(Slot& slot, bool down, uint32_t nowMs, std::string& err) {
    uint8_t index;
    if (!buttonIndex(slot, index, err))
        return false;
    uint16_t pressure = down ? 65535 : 0;
    slot.model.registers[{index, BUTTON_PRESSURE}] = {static_cast<uint8_t>(pressure & 0xFF),
                                                      static_cast<uint8_t>(pressure >> 8)};
    if (down) {
        slot.pressedAt = nowMs;
        slot.nextHold = nowMs + HOLD_MS;
        sendEvent(slot, index, 0x01, nowMs);
    } else {
        sendEvent(slot, index, 0x02, nowMs, slot.held ? nowMs - slot.pressedAt : 0);
    }
    slot.held = down;
    planHolds();
    return true;
}

void Emulator::later(uint32_t when, const std::string& line, uint32_t nowMs) {
    if (when == nowMs)
        execute(line, nowMs);
    else
        delayed_.push_back({when, line});
}

// Helpers

bool Emulator::argumentCount(const Words& args, size_t low, size_t high, std::string& err) {
    if (args.size() < low || args.size() > high) {
        err = "wrong number of arguments";
        return false;
    }
    return true;
}

bool Emulator::parseInt(const std::string& text, int64_t& value, std::string& err) {
    char* end = nullptr;
    errno = 0;
    long long parsed = strtoll(text.c_str(), &end, 10);
    if (text.empty() || *end != '\0' || errno == ERANGE) {
        err = "invalid number " + text;
        return false;
    }
    value = parsed;
    return true;
}

bool Emulator::parseDelay(const std::string& text, int64_t& value, std::string& err) {
    if (!parseInt(text, value, err))
        return false;
    if (value < 0) {
        err = "delay must not be negative";
        return false;
    }
    if (value > INT32_MAX) {
        err = "delay too large";
        return false;
    }
    return true;
}

bool Emulator::parseDecimal(const std::string& text, double& value, std::string& err) {
    char* end = nullptr;
    double parsed = strtod(text.c_str(), &end);
    // Decimal only: strtod would also take hex floats, "nan" and "infinity".
    bool plain = text.find_first_not_of("+-.0123456789eE") == std::string::npos;
    if (text.empty() || !plain || *end != '\0' || !std::isfinite(parsed)) {
        err = "invalid number " + text;
        return false;
    }
    value = parsed;
    return true;
}

// The range is refused with the text of the MicroPython emulator.
bool Emulator::parseBetween(const std::string& text, double low, double high, double& value,
                            std::string& err) {
    double parsed;
    if (!parseDecimal(text, parsed, err))
        return false;
    if (parsed < low || parsed > high) {
        char range[48];
        snprintf(range, sizeof(range), " is not between %d and %d", static_cast<int>(low),
                 static_cast<int>(high));
        err = text + range;
        return false;
    }
    value = parsed;
    return true;
}

bool Emulator::parsePercent(const std::string& text, double low, double& value, std::string& err) {
    double parsed;
    if (!parseDecimal(text, parsed, err))
        return false;
    if (parsed < low || parsed > 100) {
        err = "percent out of range";
        return false;
    }
    value = parsed;
    return true;
}

static int hexValue(char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

bool Emulator::parseId(const std::string& text, std::array<uint8_t, 8>& id, std::string& err) {
    if (text.size() != 16) {
        err = "an id is 16 hex digits";
        return false;
    }
    for (size_t i = 0; i < 8; i++) {
        int high = hexValue(text[2 * i]), low = hexValue(text[2 * i + 1]);
        if (high < 0 || low < 0) {
            err = "Non-hexadecimal digit found";
            return false;
        }
        id[i] = static_cast<uint8_t>(high << 4 | low);
    }
    return true;
}

Slot* Emulator::findSlot(const std::string& text, std::string& err) {
    std::array<uint8_t, 8> id;
    if (!parseId(text, id, err))
        return nullptr;
    auto it = slots.find(id);
    if (it == slots.end()) {
        err = "unknown module " + text;
        return nullptr;
    }
    return &it->second;
}

Slot* Emulator::findSlotOfKind(const std::string& text, const char* kind, std::string& err) {
    Slot* slot = findSlot(text, err);
    if (slot != nullptr && strcmp(slot->model.kind->name, kind) != 0) {
        err = std::string("this command needs a module of kind ") + kind;
        return nullptr;
    }
    return slot;
}

void Emulator::trim(Slot& slot) {
    std::vector<Logged>* logs[] = {&slot.model.writes, &slot.model.commands};
    for (std::vector<Logged>* log : logs) {
        if (log->size() > MAX_LOG) {
            size_t excess = log->size() - MAX_LOG;
            log->erase(log->begin(), log->begin() + excess);
            slot.dropped += excess;
        }
    }
}

// Commands

bool Emulator::cmdHello(const Words&, uint32_t, Json& out, std::string&) {
    out.beginObject().key("protocol").integer(PROTOCOL).key("impl").str(impl_);
    if (physical_ != nullptr)
        out.key("physical").boolean(true);
    out.endObject();
    return true;
}

bool Emulator::cmdReset(const Words&, uint32_t nowMs, Json& out, std::string&) {
    if (physical_ != nullptr)
        physical_->reset(nowMs);
    slots.clear();
    order_.clear();
    answers_.clear();
    events_.clear();
    delayed_.clear();
    hasNext_ = false;
    hasHold_ = false;
    hasStream_ = false;
    resets_++;
    out.beginObject().endObject();
    return true;
}

bool Emulator::cmdPhysical(const Words& args, uint32_t, Json& out, std::string& err) {
    if (physical_ == nullptr) {
        err = "unknown command physical";
        return false;
    }
    return physical_->command(args, out, err);
}

bool Emulator::cmdPlug(const Words& args, uint32_t nowMs, Json& out, std::string& err) {
    if (!argumentCount(args, 1, 2, err))
        return false;
    const KindInfo* kind = findKind(args[0]);
    if (kind == nullptr) {
        err = "unknown kind " + args[0];
        return false;
    }
    auto found = order_.find(args[0]);
    int order = (found == order_.end() ? 0 : found->second) + 1;
    std::array<uint8_t, 8> id{};
    if (args.size() == 2) {
        if (!parseId(args[1], id, err))
            return false;
    } else {
        id[0] = 0xEE;
        id[1] = kind->number;
        id[7] = static_cast<uint8_t>(order);
    }
    if (slots.count(id)) {
        err = "id already plugged";
        return false;
    }
    order_[args[0]] = order;
    slots.emplace(id, Slot(id, *kind, nowMs));
    wake(nowMs);
    out.beginObject().key("id").hex(Bytes(id.begin(), id.end())).endObject();
    return true;
}

bool Emulator::cmdUnplug(const Words& args, uint32_t, Json& out, std::string& err) {
    if (!argumentCount(args, 1, 1, err))
        return false;
    Slot* slot = findSlot(args[0], err);
    if (slot == nullptr)
        return false;
    slot->announcing = false;
    slot->model.silent = true;
    out.beginObject().endObject();
    return true;
}

bool Emulator::cmdReplug(const Words& args, uint32_t nowMs, Json& out, std::string& err) {
    if (!argumentCount(args, 1, 2, err))
        return false;
    Slot* slot = findSlot(args[0], err);
    if (slot == nullptr)
        return false;
    if (args.size() == 2 && args[1] != "cold") {
        err = "replug takes cold or nothing";
        return false;
    }
    slot->announcing = true;
    slot->nextAnnounce = nowMs;
    slot->model.silent = false;
    if (args.size() == 2)  // the cable also cut its supply
        powerUp(*slot, nowMs);
    wake(nowMs);
    out.beginObject().endObject();
    return true;
}

bool Emulator::cmdState(const Words& args, uint32_t nowMs, Json& out, std::string& err) {
    if (!argumentCount(args, 1, 1, err))
        return false;
    Slot* slot = findSlot(args[0], err);
    if (slot == nullptr)
        return false;
    ModuleModel& model = slot->model;
    settle(*slot, nowMs);
    trim(*slot);
    out.beginObject();
    out.key("kind").str(model.kind->name);
    out.key("plugged").boolean(slot->announcing && !model.silent);
    out.key("restarts").integer(slot->announced);  // the last counter announced
    out.key("registers").beginObject();
    for (const auto& entry : model.registers) {
        char name[16];
        snprintf(name, sizeof name, "%d:%03x", entry.first.first, entry.first.second);
        out.key(name).hex(entry.second);
    }
    out.endObject();
    const std::vector<Logged>* logs[] = {&model.writes, &model.commands};
    const char* names[] = {"writes", "commands"};
    for (int i = 0; i < 2; i++) {
        out.key(names[i]).beginArray();
        for (const Logged& entry : *logs[i])
            out.beginArray().integer(entry.index).integer(entry.code).hex(entry.payload).endArray();
        out.endArray();
    }
    out.key("dropped").integer(slot->dropped);
    out.key("gets").integer(slot->gets);
    if (strcmp(model.kind->name, "strip") == 0) {
        out.key("pixels").hex(model.pixels);
        out.key("shows").integer(model.shows);
    }
    out.endObject();
    model.writes.clear();
    model.commands.clear();
    slot->dropped = 0;
    return true;
}

bool Emulator::cmdStats(const Words&, uint32_t, Json& out, std::string&) {
    out.beginObject()
        .key("frames")
        .integer(frames_)
        .key("gets")
        .integer(gets_)
        .key("sets")
        .integer(sets_)
        .key("commands")
        .integer(commands_)
        .key("bad_crc")
        .integer(badCrcs_)
        .endObject();
    resetStats();
    return true;
}

// `restart <id> <ms>`: the first announce leaves `ms` later, as on a real module. Meanwhile the
// module answers, asleep if it is a sensor, and tells its events, counted from 1 again.
bool Emulator::cmdRestart(const Words& args, uint32_t nowMs, Json& out, std::string& err) {
    if (!argumentCount(args, 1, 2, err))
        return false;
    Slot* slot = findSlot(args[0], err);
    if (slot == nullptr)
        return false;
    int64_t delay = 0;
    if (args.size() == 2 && !parseDelay(args[1], delay, err))
        return false;
    // Two starts with no announce in between are one start for the board.
    if (slot->announced == 0) {
        err = NOT_VISIBLE;
        return false;
    }
    if (!slot->announcing) {
        err = "module is unplugged";
        return false;
    }
    powerUp(*slot, nowMs);
    slot->nextAnnounce = nowMs + static_cast<uint32_t>(delay);
    out.beginObject().endObject();
    return true;
}

void Emulator::powerUp(Slot& slot, uint32_t nowMs) {
    slot.model.restarts = 1;
    slot.model.counter = 0;
    slot.model.resetRegisters();
    slot.waking.clear();
    slot.held = false;
    planHolds();
    // After the restart announce, the library would take an older copy for a new event.
    dropCopies(slot.model.id, true, nowMs);
    slot.streams.clear();
    planStreams();
    slot.announced = 0;
    slot.nextAnnounce = nowMs;
    wake(nowMs);
}

bool Emulator::cmdPress(const Words& args, uint32_t nowMs, Json& out, std::string& err) {
    if (!argumentCount(args, 1, 1, err))
        return false;
    Slot* slot = findSlot(args[0], err);
    if (slot == nullptr || !press(*slot, true, nowMs, err))
        return false;
    out.beginObject().endObject();
    return true;
}

bool Emulator::cmdRelease(const Words& args, uint32_t nowMs, Json& out, std::string& err) {
    if (!argumentCount(args, 1, 1, err))
        return false;
    Slot* slot = findSlot(args[0], err);
    if (slot == nullptr || !press(*slot, false, nowMs, err))
        return false;
    out.beginObject().endObject();
    return true;
}

bool Emulator::cmdClick(const Words& args, uint32_t nowMs, Json& out, std::string& err) {
    if (!argumentCount(args, 1, 2, err))
        return false;
    Slot* slot = findSlot(args[0], err);
    if (slot == nullptr)
        return false;
    uint8_t index;
    if (!buttonIndex(*slot, index, err))
        return false;
    int64_t count = 1;
    if (args.size() == 2 && !parseInt(args[1], count, err))
        return false;
    if (count < 1) {
        err = "count must be at least 1";
        return false;
    }
    if (count > MAX_CLICKS) {
        err = "count too large";
        return false;
    }
    // Each click adds two entries at most; a click that would pass the cap adds nothing.
    if (delayed_.size() + 2 * static_cast<size_t>(count) > MAX_DELAYED) {
        err = "too many delayed actions";
        return false;
    }
    for (int64_t n = 0; n < count; n++) {
        uint32_t start = nowMs + static_cast<uint32_t>(n) * CLICK_PERIOD_MS;
        later(start, "press " + args[0], nowMs);
        later(start + CLICK_DOWN_MS, "release " + args[0], nowMs);
    }
    out.beginObject().endObject();
    return true;
}

bool Emulator::cmdTurn(const Words& args, uint32_t, Json& out, std::string& err) {
    if (!argumentCount(args, 2, 2, err))
        return false;
    Slot* slot = findSlot(args[0], err);
    if (slot == nullptr)
        return false;
    const uint8_t index = serviceIndex(*slot->model.kind, ENCODER);
    if (index == 0) {
        err = "turn needs a rotary or a dial";
        return false;
    }
    int64_t clicks;
    if (!parseInt(args[1], clicks, err))
        return false;
    Bytes& value = slot->model.registers[{index, READING}];  // the position is the reading
    if (value.size() != 4) {  // a SET of another length can resize any register
        err = "position register is not 4 bytes";
        return false;
    }
    uint32_t raw =
        value[0] | value[1] << 8 | value[2] << 16 | static_cast<uint32_t>(value[3]) << 24;
    // Modulo 2^32, like the Python wrap into the int32 range.
    raw += static_cast<uint32_t>(static_cast<uint64_t>(clicks));
    for (int i = 0; i < 4; i++)
        value[i] = (raw >> (8 * i)) & 0xFF;
    out.beginObject().key("position").integer(static_cast<int32_t>(raw)).endObject();
    return true;
}

bool Emulator::cmdLevel(const Words& args, uint32_t, Json& out, std::string& err) {
    if (!argumentCount(args, 2, 2, err))
        return false;
    Slot* slot = findSlot(args[0], err);
    if (slot == nullptr)
        return false;
    std::string kind = slot->model.kind->name;
    double percent;
    int32_t raw;  // the 16-bit register value, read as unsigned or signed by the kind
    if (kind == "light" || kind == "moisture" || kind == "solar") {
        if (!parsePercent(args[1], 0, percent, err))
            return false;
        raw = static_cast<int32_t>(std::nearbyint(percent * 65535 / 100));
    } else if (kind == "slider") {
        if (!parsePercent(args[1], 0, percent, err))
            return false;
        raw = static_cast<int32_t>(std::nearbyint(percent * 255 / 100)) << 8;
    } else if (kind == "magnet") {
        if (!parsePercent(args[1], -100, percent, err))
            return false;
        raw = static_cast<int32_t>(std::nearbyint(percent * 32767 / 100));
    } else {
        err = kind + " has no level";
        return false;
    }
    slot->model.registers[{1, BUTTON_PRESSURE}] = {static_cast<uint8_t>(raw & 0xFF),
                                                   static_cast<uint8_t>((raw >> 8) & 0xFF)};
    out.beginObject().endObject();
    return true;
}

bool Emulator::cmdDistance(const Words& args, uint32_t nowMs, Json& out, std::string& err) {
    if (!argumentCount(args, 2, 2, err))
        return false;
    Slot* slot = findSlot(args[0], err);
    if (slot == nullptr)
        return false;
    std::string kind = slot->model.kind->name;
    if (kind != "sonar" && kind != "ultrasonic") {
        err = kind + " has no distance";
        return false;
    }
    double cm;
    if (!parseDecimal(args[1], cm, err))
        return false;
    if (cm < 0 || cm > 1000) {
        err = "distance out of range";
        return false;
    }
    const std::map<uint8_t, Bytes> reading = distanceReading(cm);
    if (slot->model.kind->readings.empty())
        slot->model.registers[{1, READING}] = reading.at(1);  // the sonar measures at once here
    else
        setReadings(*slot, reading, nowMs);
    out.beginObject().endObject();
    return true;
}

bool Emulator::cmdPh(const Words& args, uint32_t, Json& out, std::string& err) {
    if (!argumentCount(args, 2, 2, err))
        return false;
    Slot* slot = findSlot(args[0], err);
    if (slot == nullptr)
        return false;
    std::string kind = slot->model.kind->name;
    if (kind != "ph") {
        err = kind + " has no pH";
        return false;
    }
    double ph;
    if (!parseDecimal(args[1], ph, err))
        return false;
    if (ph < 0 || ph > 14) {
        err = "pH out of range";
        return false;
    }
    const uint32_t raw = static_cast<uint32_t>(std::nearbyint(ph * 4096));  // u4.12
    slot->model.registers[{1, READING}] = {static_cast<uint8_t>(raw & 0xFF),
                                           static_cast<uint8_t>(raw >> 8)};
    out.beginObject().endObject();
    return true;
}

bool Emulator::cmdLine(const Words& args, uint32_t, Json& out, std::string& err) {
    if (!argumentCount(args, 4, 4, err))
        return false;
    Slot* slot = findSlot(args[0], err);
    if (slot == nullptr)
        return false;
    std::string kind = slot->model.kind->name;
    if (kind != "line") {
        err = kind + " has no line";
        return false;
    }
    double percents[3];
    for (int i = 0; i < 3; i++) {
        if (!parsePercent(args[i + 1], 0, percents[i], err))
            return false;
    }
    for (uint8_t i = 0; i < 3; i++) {
        const uint32_t raw = static_cast<uint32_t>(std::nearbyint(percents[i] * 65535 / 100));
        slot->model.registers[{static_cast<uint8_t>(i + 1), READING}] = {
            static_cast<uint8_t>(raw & 0xFF), static_cast<uint8_t>(raw >> 8)};
    }
    out.beginObject().endObject();
    return true;
}

bool Emulator::cmdClimate(const Words& args, uint32_t nowMs, Json& out, std::string& err) {
    double celsius, percent;
    if (!argumentCount(args, 3, 3, err))
        return false;
    Slot* slot = findSlotOfKind(args[0], "env", err);
    if (slot == nullptr || !parseBetween(args[1], -40, 125, celsius, err) ||
        !parseBetween(args[2], 0, 100, percent, err))
        return false;
    setReadings(*slot, climateReadings(celsius, percent), nowMs);
    out.beginObject().endObject();
    return true;
}

bool Emulator::cmdForce(const Words& args, uint32_t nowMs, Json& out, std::string& err) {
    if (!argumentCount(args, 4, 4, err))
        return false;
    Slot* slot = findSlotOfKind(args[0], "accelerometer", err);
    if (slot == nullptr)
        return false;
    double g[3];
    for (int i = 0; i < 3; i++) {
        if (!parseBetween(args[i + 1], -16, 16, g[i], err))
            return false;
    }
    setReadings(*slot, forceReadings(g[0], g[1], g[2]), nowMs);
    out.beginObject().endObject();
    return true;
}

bool Emulator::cmdGesture(const Words& args, uint32_t nowMs, Json& out, std::string& err) {
    // In the order of their event codes, from 0x81, named as the library does.
    static const char* const GESTURES[] = {"tilt_left", "tilt_right", "tilt_down", "tilt_up",
                                           "face_down", "face_up",    "freefall",  "3g",
                                           "6g",        "8g",         "shake",     "2g"};
    if (!argumentCount(args, 2, 2, err))
        return false;
    Slot* slot = findSlotOfKind(args[0], "accelerometer", err);
    if (slot == nullptr)
        return false;
    uint8_t code = 0x81;
    for (const char* name : GESTURES) {
        if (args[1] == name) {
            settle(*slot, nowMs);
            // Asleep, the module tells nothing.
            const bool told = slot->model.registers[{1, STATUS}] == READY;
            if (told)
                sendEvent(*slot, 1, code, nowMs);
            out.beginObject().key("told").boolean(told).endObject();
            return true;
        }
        code++;
    }
    err = "unknown gesture " + args[1];
    return false;
}

bool Emulator::cmdPower(const Words& args, uint32_t nowMs, Json& out, std::string& err) {
    static const char* const NAMES[] = {"disallowed", "powering", "overload", "overprovision"};
    if (!argumentCount(args, 2, 2, err))
        return false;
    Slot* slot = findSlotOfKind(args[0], "power", err);
    if (slot == nullptr)
        return false;
    for (uint8_t i = 0; i < 4; i++) {
        if (args[1] != NAMES[i])
            continue;
        const Bytes status = {i};
        if (slot->model.registers[{1, POWER_STATUS}] != status) {
            slot->model.registers[{1, POWER_STATUS}] = status;
            sendEvent(*slot, 1, 0x03, nowMs, -1, status);  // power_status_changed
        }
        out.beginObject().endObject();
        return true;
    }
    err = "power takes disallowed, powering, overload, overprovision";
    return false;
}

bool Emulator::cmdMagnet(const Words& args, uint32_t nowMs, Json& out, std::string& err) {
    if (!argumentCount(args, 2, 2, err))
        return false;
    Slot* slot = findSlot(args[0], err);
    if (slot == nullptr)
        return false;
    if (strcmp(slot->model.kind->name, "magnet") != 0) {
        err = "magnet needs a magnet module";
        return false;
    }
    if (args[1] == "in") {
        int16_t near = static_cast<int16_t>(std::nearbyint(50.0 * 32767 / 100));
        slot->model.registers[{1, BUTTON_PRESSURE}] = {static_cast<uint8_t>(near & 0xFF),
                                                       static_cast<uint8_t>((near >> 8) & 0xFF)};
        sendEvent(*slot, 1, 0x01, nowMs);
    } else if (args[1] == "out") {
        slot->model.registers[{1, BUTTON_PRESSURE}] = {0, 0};
        sendEvent(*slot, 1, 0x02, nowMs);
    } else {
        err = "magnet takes in or out";
        return false;
    }
    out.beginObject().endObject();
    return true;
}

bool Emulator::cmdMute(const Words& args, uint32_t, Json& out, std::string& err) {
    if (!argumentCount(args, 2, 2, err))
        return false;
    Slot* slot = findSlot(args[0], err);
    if (slot == nullptr)
        return false;
    const std::string& what = args[1];
    if (what != "get" && what != "ack" && what != "none") {
        err = "mute takes get, ack or none";
        return false;
    }
    slot->model.answersGets = what != "get";
    slot->model.acks = what != "ack";
    out.beginObject().endObject();
    return true;
}

bool Emulator::cmdAfter(const Words& args, uint32_t nowMs, Json& out, std::string& err) {
    if (args.size() < 2) {
        err = "after takes a delay and a command";
        return false;
    }
    int64_t delay;
    if (!parseDelay(args[0], delay, err))
        return false;
    if (delayed_.size() >= MAX_DELAYED) {
        err = "too many delayed actions";
        return false;
    }
    std::string line = args[1];
    for (size_t i = 2; i < args.size(); i++)
        line += " " + args[i];
    delayed_.push_back({nowMs + static_cast<uint32_t>(delay), line});
    out.beginObject().endObject();
    return true;
}
