// SPDX-License-Identifier: GPL-3.0-or-later
// A small JSON writer (objects, arrays, strings, integers, booleans, null). Its output is read by
// json.loads on the host. No Arduino header: it builds in the native env.

#pragma once

#include <stdint.h>

#include <string>
#include <vector>

class Json {
   public:
    Json& beginObject();
    Json& endObject();
    Json& beginArray();
    Json& endArray();
    Json& key(const char* name);  // inside an object, before its value
    Json& str(const std::string& value);
    Json& integer(int64_t value);
    Json& boolean(bool value);
    Json& centi(int64_t hundredths);  // a number with exactly two decimals: 2425 -> 24.25
    Json& null();
    Json& hex(const std::vector<uint8_t>& bytes);  // a string of lowercase hex digits

    const std::string& text() const { return out_; }

   private:
    void before();  // comma handling before a value or a key
    std::string out_;
    std::vector<bool> first_;  // one entry per open container: nothing written in it yet
    bool afterKey_ = false;
};
