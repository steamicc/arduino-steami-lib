// SPDX-License-Identifier: GPL-3.0-or-later

#include "Json.h"

#include <stdio.h>

void Json::before() {
    if (afterKey_) {
        afterKey_ = false;
        return;
    }
    if (!first_.empty()) {
        if (!first_.back())
            out_ += ", ";
        first_.back() = false;
    }
}

Json& Json::beginObject() {
    before();
    out_ += '{';
    first_.push_back(true);
    return *this;
}

Json& Json::endObject() {
    out_ += '}';
    first_.pop_back();
    return *this;
}

Json& Json::beginArray() {
    before();
    out_ += '[';
    first_.push_back(true);
    return *this;
}

Json& Json::endArray() {
    out_ += ']';
    first_.pop_back();
    return *this;
}

Json& Json::key(const char* name) {
    before();
    afterKey_ = true;  // str() must not write a second comma
    str(name);
    out_ += ": ";
    afterKey_ = true;
    return *this;
}

Json& Json::str(const std::string& value) {
    before();
    out_ += '"';
    for (char c : value) {
        unsigned char u = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') {
            out_ += '\\';
            out_ += c;
        } else if (u < 0x20 || u >= 0x7F) {
            char buf[8];
            snprintf(buf, sizeof buf, "\\u%04x", u);
            out_ += buf;
        } else {
            out_ += c;
        }
    }
    out_ += '"';
    return *this;
}

Json& Json::integer(int64_t value) {
    before();
    out_ += std::to_string(static_cast<long long>(value));
    return *this;
}

Json& Json::boolean(bool value) {
    before();
    out_ += value ? "true" : "false";
    return *this;
}

Json& Json::centi(int64_t hundredths) {
    before();
    const bool negative = hundredths < 0;
    const uint64_t magnitude =
        negative ? 0 - static_cast<uint64_t>(hundredths) : static_cast<uint64_t>(hundredths);
    char buf[32];
    snprintf(buf, sizeof buf, "%s%llu.%02u", negative ? "-" : "",
             static_cast<unsigned long long>(magnitude / 100),
             static_cast<unsigned>(magnitude % 100));
    out_ += buf;
    return *this;
}

Json& Json::null() {
    before();
    out_ += "null";
    return *this;
}

Json& Json::hex(const std::vector<uint8_t>& bytes) {
    static const char digits[] = "0123456789abcdef";
    std::string s;
    for (uint8_t b : bytes) {
        s += digits[b >> 4];
        s += digits[b & 15];
    }
    return str(s);
}
