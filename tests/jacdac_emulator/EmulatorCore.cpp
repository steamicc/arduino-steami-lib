// SPDX-License-Identifier: GPL-3.0-or-later

#include "EmulatorCore.h"

#include <ctype.h>
#include <stdio.h>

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

const Emulator::Command Emulator::COMMANDS[] = {
    {"hello", &Emulator::cmdHello},   {"reset", &Emulator::cmdReset},
    {"plug", &Emulator::cmdPlug},     {"unplug", &Emulator::cmdUnplug},
    {"replug", &Emulator::cmdReplug}, {"state", &Emulator::cmdState},
    {"stats", &Emulator::cmdStats},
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

void Emulator::receive(uint8_t, const uint8_t*, const std::vector<JacdacPacket>&, uint16_t,
                       uint32_t) {}

const std::vector<DuePacket>& Emulator::due(uint32_t) {
    static const std::vector<DuePacket> nothing;
    return nothing;
}

// Helpers

bool Emulator::argumentCount(const Words& args, size_t low, size_t high, std::string& err) {
    if (args.size() < low || args.size() > high) {
        err = "wrong number of arguments";
        return false;
    }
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
    out.beginObject().key("protocol").integer(1).key("impl").str(impl_).endObject();
    return true;
}

bool Emulator::cmdReset(const Words&, uint32_t, Json& out, std::string&) {
    slots.clear();
    order_.clear();
    out.beginObject().endObject();
    return true;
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
    if (!argumentCount(args, 1, 1, err))
        return false;
    Slot* slot = findSlot(args[0], err);
    if (slot == nullptr)
        return false;
    slot->announcing = true;
    slot->nextAnnounce = nowMs;
    slot->model.silent = false;
    out.beginObject().endObject();
    return true;
}

bool Emulator::cmdState(const Words& args, uint32_t, Json& out, std::string& err) {
    if (!argumentCount(args, 1, 1, err))
        return false;
    Slot* slot = findSlot(args[0], err);
    if (slot == nullptr)
        return false;
    ModuleModel& model = slot->model;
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
