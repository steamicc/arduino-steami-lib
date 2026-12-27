// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiRadioMsg.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace steami_radio_msg {

namespace {

// ----------------------------------------------------------------------------
// Text
// ----------------------------------------------------------------------------

// The UTF-8 Python's str(b, "utf-8") accepts: no overlong form, no surrogate, nothing above
// U+10FFFF. NUL is a character like another.
bool validUtf8(const uint8_t* s, size_t n) {
    size_t i = 0;
    while (i < n) {
        const uint8_t c = s[i];
        size_t extra;
        uint32_t cp;
        uint32_t least;
        if (c < 0x80) {
            i++;
            continue;
        }
        if ((c & 0xE0) == 0xC0) {
            extra = 1;
            cp = c & 0x1F;
            least = 0x80;
        } else if ((c & 0xF0) == 0xE0) {
            extra = 2;
            cp = c & 0x0F;
            least = 0x800;
        } else if ((c & 0xF8) == 0xF0) {
            extra = 3;
            cp = c & 0x07;
            least = 0x10000;
        } else {
            return false;
        }
        if (i + extra >= n) {
            return false;
        }
        for (size_t k = 1; k <= extra; k++) {
            if ((s[i + k] & 0xC0) != 0x80) {
                return false;
            }
            cp = (cp << 6) | (s[i + k] & 0x3F);
        }
        if (cp < least || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
            return false;
        }
        i += 1 + extra;
    }
    return true;
}

// Writes the decimal of v into out (at least 21 bytes) and returns its length.
size_t formatInt(long long v, char* out) {
    unsigned long long magnitude = static_cast<unsigned long long>(v);
    size_t n = 0;
    if (v < 0) {
        out[n++] = '-';
        magnitude = 0ULL - magnitude;  // |v| without overflow, LLONG_MIN included
    }
    char digits[20];
    size_t count = 0;
    do {
        digits[count++] = static_cast<char>('0' + magnitude % 10);
        magnitude /= 10;
    } while (magnitude != 0);
    while (count > 0) {
        out[n++] = digits[--count];
    }
    out[n] = '\0';
    return n;
}

// 10^n for n >= 0, as a product of exact powers up to 10^22.
double pow10Exact(int n) {
    static const double table[23] = {1e0,  1e1,  1e2,  1e3,  1e4,  1e5,  1e6,  1e7,
                                     1e8,  1e9,  1e10, 1e11, 1e12, 1e13, 1e14, 1e15,
                                     1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};
    double r = 1.0;
    while (n > 22) {
        r *= table[22];
        n -= 22;
    }
    return r * table[n];
}

// a * 10^n rounded to an integer, half to even, as printf rounds the exact binary value. For
// |n| up to 22 the power is exact and the one rounding of the product or the quotient is undone
// on a tie by the sign of its exact error (fma); beyond, the scaling itself is approximate.
double scaleAndRound(double a, int n) {
    if (n > 22 || n < -22) {
        const int half = n / 2;
        const double s = n > 0 ? a * pow10Exact(half) * pow10Exact(n - half)
                               : a / pow10Exact(-half) / pow10Exact(-(n - half));
        return nearbyint(s);
    }
    const double p = pow10Exact(n < 0 ? -n : n);
    const double s = n >= 0 ? a * p : a / p;
    const double low = floor(s);
    if (s - low != 0.5) {
        return nearbyint(s);
    }
    const double error = n >= 0 ? fma(a, p, -s) : fma(-s, p, a);  // true minus s, in sign
    if (error > 0) {
        return low + 1;
    }
    if (error < 0) {
        return low;
    }
    return nearbyint(s);  // a true tie: half to even
}

// Integer parsing the way int() reads a decimal: a sign, digits, nothing else.
bool parseInt(const uint8_t* s, size_t n, long long& out) {
    size_t i = 0;
    bool negative = false;
    if (n > 0 && (s[0] == '-' || s[0] == '+')) {
        negative = s[0] == '-';
        i = 1;
    }
    if (i == n) {
        return false;
    }
    unsigned long long magnitude = 0;
    for (; i < n; i++) {
        if (s[i] < '0' || s[i] > '9') {
            return false;
        }
        const unsigned digit = s[i] - '0';
        if (magnitude > (0xFFFFFFFFFFFFFFFFULL - digit) / 10) {
            return false;
        }
        magnitude = magnitude * 10 + digit;
    }
    const unsigned long long limit = negative ? 0x8000000000000000ULL : 0x7FFFFFFFFFFFFFFFULL;
    if (magnitude > limit) {
        return false;
    }
    out = negative ? static_cast<long long>(0ULL - magnitude) : static_cast<long long>(magnitude);
    return true;
}

bool equalsIgnoreCase(const char* s, size_t n, const char* word) {
    if (strlen(word) != n) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
        if (c != word[i]) {
            return false;
        }
    }
    return true;
}

// float() of Python without the spaces and the underscores: digits, '.', an exponent, a sign,
// or inf, infinity, nan.
bool parseFloat(const uint8_t* s, size_t n, double& out) {
    if (n == 0 || n > MAX_BODY) {
        return false;
    }
    char text[MAX_BODY + 1];
    bool special = false;
    size_t start = (s[0] == '-' || s[0] == '+') ? 1 : 0;
    if (equalsIgnoreCase(reinterpret_cast<const char*>(s) + start, n - start, "inf") ||
        equalsIgnoreCase(reinterpret_cast<const char*>(s) + start, n - start, "infinity") ||
        equalsIgnoreCase(reinterpret_cast<const char*>(s) + start, n - start, "nan")) {
        special = true;
    }
    for (size_t i = 0; i < n; i++) {
        const uint8_t c = s[i];
        const bool plain =
            (c >= '0' && c <= '9') || c == '.' || c == 'e' || c == 'E' || c == '+' || c == '-';
        if (!plain && !special) {
            return false;
        }
        text[i] = static_cast<char>(c);
    }
    text[n] = '\0';
    char* end = nullptr;
    out = strtod(text, &end);
    // nan and the infinities (also "1e999") are not values: the body is malformed.
    return end == text + n && isfinite(out);
}

}  // namespace

size_t formatG(double v, char* out, size_t size) {
    if (out == nullptr || size == 0) {
        return 0;
    }
    char buffer[16];  // the longest is "-1.23457e+308": 13 characters
    size_t n = 0;
    if (isnan(v)) {
        for (const char* c = "nan"; *c != '\0'; c++) {
            buffer[n++] = *c;
        }
    } else {
        if (signbit(v)) {
            buffer[n++] = '-';
        }
        const double a = fabs(v);
        if (isinf(a)) {
            for (const char* c = "inf"; *c != '\0'; c++) {
                buffer[n++] = *c;
            }
        } else if (a == 0.0) {
            buffer[n++] = '0';
        } else {
            // 6 significant digits: d is a * 10^(5 - x) rounded to an integer in [100000, 999999].
            int x = static_cast<int>(floor(log10(a)));
            double scaled = 0.0;
            for (int attempt = 0; attempt < 3; attempt++) {
                scaled = scaleAndRound(a, 5 - x);
                if (scaled < 100000.0) {
                    x--;
                } else if (scaled >= 1000000.0) {
                    x++;
                } else {
                    break;
                }
            }
            if (scaled < 100000.0) {
                scaled = 100000.0;
            } else if (scaled > 999999.0) {
                scaled = 999999.0;
            }
            uint32_t d = static_cast<uint32_t>(scaled);
            char digits[6];
            for (int i = 5; i >= 0; i--) {
                digits[i] = static_cast<char>('0' + d % 10);
                d /= 10;
            }
            size_t used = 6;  // significant digits left once the trailing zeros are gone
            while (used > 1 && digits[used - 1] == '0') {
                used--;
            }
            if (x < -4 || x >= 6) {
                buffer[n++] = digits[0];
                if (used > 1) {
                    buffer[n++] = '.';
                    for (size_t i = 1; i < used; i++) {
                        buffer[n++] = digits[i];
                    }
                }
                buffer[n++] = 'e';
                buffer[n++] = x < 0 ? '-' : '+';
                const int e = x < 0 ? -x : x;
                if (e >= 100) {
                    buffer[n++] = static_cast<char>('0' + e / 100);
                }
                buffer[n++] = static_cast<char>('0' + e / 10 % 10);
                buffer[n++] = static_cast<char>('0' + e % 10);
            } else if (x >= 0) {
                for (int i = 0; i <= x; i++) {
                    buffer[n++] = i < 6 ? digits[i] : '0';
                }
                if (used > static_cast<size_t>(x) + 1) {
                    buffer[n++] = '.';
                    for (size_t i = static_cast<size_t>(x) + 1; i < used; i++) {
                        buffer[n++] = digits[i];
                    }
                }
            } else {
                buffer[n++] = '0';
                buffer[n++] = '.';
                for (int i = 0; i < -x - 1; i++) {
                    buffer[n++] = '0';
                }
                for (size_t i = 0; i < used; i++) {
                    buffer[n++] = digits[i];
                }
            }
        }
    }
    const size_t length = n < size - 1 ? n : size - 1;
    memcpy(out, buffer, length);
    out[length] = '\0';
    return length;
}

uint8_t encode(uint8_t group, uint16_t sender, uint8_t msgid, uint8_t kind, const uint8_t* body,
               size_t len, uint8_t frames[MAX_FRAMES][FRAME_MAX], uint8_t lens[MAX_FRAMES]) {
    if (kind > KIND_TEXT || len > MAX_BODY || (body == nullptr && len != 0)) {
        return 0;
    }
    const uint8_t total = len == 0 ? 1 : static_cast<uint8_t>((len + CHUNK - 1) / CHUNK);
    for (uint8_t i = 0; i < total; i++) {
        uint8_t* f = frames[i];
        f[0] = MARKER;
        f[1] = group;
        f[2] = static_cast<uint8_t>(sender & 0xFF);
        f[3] = static_cast<uint8_t>(sender >> 8);
        f[4] = msgid;
        f[5] = static_cast<uint8_t>((i << 4) | total);
        f[6] = kind;
        const size_t from = static_cast<size_t>(i) * CHUNK;
        const size_t chunk = len - from < CHUNK ? len - from : CHUNK;
        if (chunk > 0) {
            memcpy(f + HEADER, body + from, chunk);
        }
        lens[i] = static_cast<uint8_t>(HEADER + chunk);
    }
    return total;
}

bool bodyOf(uint8_t kind, const char* name, const Value& value, uint8_t out[MAX_BODY],
            size_t& len) {
    len = 0;
    if (kind > KIND_TEXT) {
        return false;
    }
    char number[32];
    const char* text = value.text;
    size_t textLength = 0;
    if (kind == KIND_INT) {
        textLength = formatInt(value.intValue, number);
        text = number;
    } else if (kind == KIND_FLOAT) {
        if (!isfinite(value.floatValue)) {
            return false;  // nan and the infinities would not be read back
        }
        textLength = formatG(value.floatValue, number, sizeof(number));
        text = number;
    } else {
        if (text == nullptr) {
            return false;
        }
        textLength = strlen(text);
    }
    if (!validUtf8(reinterpret_cast<const uint8_t*>(text), textLength)) {
        return false;
    }
    size_t nameLength = 0;
    if (kind != KIND_STRING) {
        if (name == nullptr) {
            return false;
        }
        nameLength = strlen(name);
        if (!validUtf8(reinterpret_cast<const uint8_t*>(name), nameLength)) {
            return false;
        }
    }
    const size_t total = (kind == KIND_STRING ? 0 : nameLength + 1) + textLength;
    if (total > MAX_BODY) {
        return false;
    }
    size_t n = 0;
    if (kind != KIND_STRING) {
        memcpy(out, name, nameLength);
        n = nameLength;
        out[n++] = 0;
    }
    memcpy(out + n, text, textLength);
    len = total;
    return true;
}

bool parseBody(uint8_t kind, const uint8_t* body, size_t len, ParsedBody& out) {
    out = ParsedBody();
    if (kind > KIND_TEXT || len > MAX_BODY || (body == nullptr && len != 0)) {
        return false;
    }
    if (kind == KIND_STRING) {
        if (!validUtf8(body, len)) {
            return false;
        }
        out.text = body;
        out.textLen = len;
        return true;
    }
    const void* separator = len > 0 ? memchr(body, 0, len) : nullptr;
    if (separator == nullptr) {
        return false;
    }
    const size_t nameLen = static_cast<size_t>(static_cast<const uint8_t*>(separator) - body);
    const uint8_t* text = body + nameLen + 1;
    const size_t textLen = len - nameLen - 1;
    if (!validUtf8(body, nameLen) || !validUtf8(text, textLen)) {
        return false;
    }
    ParsedBody parsed;
    parsed.name = reinterpret_cast<const char*>(body);
    parsed.nameLen = nameLen;
    if (kind == KIND_INT) {
        if (!parseInt(text, textLen, parsed.intValue)) {
            return false;
        }
    } else if (kind == KIND_FLOAT) {
        if (!parseFloat(text, textLen, parsed.floatValue)) {
            return false;
        }
    } else {
        parsed.text = text;
        parsed.textLen = textLen;
    }
    out = parsed;
    return true;
}

void Reassembler::reset() {
    for (Open& o : _open) {
        o.used = false;
    }
    for (Done& d : _done) {
        d.used = false;
    }
}

bool Reassembler::feed(const uint8_t* data, size_t len, uint32_t nowMs, Message& out) {
    for (Open& o : _open) {
        if (o.used && nowMs - o.start > _maxAge) {
            o.used = false;
        }
    }
    for (Done& d : _done) {
        if (d.used && nowMs - d.at > _maxAge) {
            d.used = false;
        }
    }
    if (data == nullptr || len < HEADER || data[0] != MARKER) {
        return false;
    }
    const uint8_t total = data[5] & 0x0F;
    const uint8_t index = data[5] >> 4;
    const uint8_t kind = data[6];
    const size_t chunk = len - HEADER;
    if (total == 0 || index >= total || kind > KIND_TEXT || total > BODY_FRAMES || chunk > CHUNK) {
        return false;
    }
    const uint16_t sender = static_cast<uint16_t>(data[2] | (data[3] << 8));
    const uint8_t msgid = data[4];
    for (const Done& d : _done) {
        if (d.used && d.sender == sender && d.msgid == msgid) {
            return false;
        }
    }
    Open* open = nullptr;
    Open* spare = nullptr;
    Open* oldest = nullptr;
    for (Open& o : _open) {
        if (!o.used) {
            spare = &o;
        } else if (o.sender == sender && o.msgid == msgid) {
            open = &o;
            break;
        } else if (oldest == nullptr || nowMs - o.start > nowMs - oldest->start) {
            oldest = &o;
        }
    }
    if (open == nullptr) {
        open = spare != nullptr ? spare : oldest;
        open->used = true;
        open->start = nowMs;
        open->sender = sender;
        open->msgid = msgid;
        open->group = data[1];
        open->kind = kind;
        open->total = total;
        open->count = 0;
        open->have = 0;
    } else if (open->kind != kind || open->total != total || open->group != data[1]) {
        return false;
    }
    if (open->have & (1u << index)) {
        return false;
    }
    open->have = static_cast<uint8_t>(open->have | (1u << index));
    open->lens[index] = static_cast<uint8_t>(chunk);
    if (chunk > 0) {
        memcpy(open->chunks[index], data + HEADER, chunk);
    }
    open->count++;
    if (open->count < open->total) {
        return false;
    }
    open->used = false;
    Done* slot = nullptr;
    for (Done& d : _done) {
        if (!d.used) {
            slot = &d;
            break;
        }
        if (slot == nullptr || nowMs - d.at > nowMs - slot->at) {
            slot = &d;
        }
    }
    slot->used = true;
    slot->at = nowMs;
    slot->sender = sender;
    slot->msgid = msgid;
    size_t bodyLength = 0;
    for (uint8_t i = 0; i < open->total; i++) {
        bodyLength += open->lens[i];
    }
    if (bodyLength > MAX_BODY) {
        // 6 frames of 22 bytes hold 132: not a message of the kit. It is remembered as done, so
        // that its repetitions take no place.
        return false;
    }
    out.group = open->group;
    out.sender = sender;
    out.msgid = msgid;
    out.kind = kind;
    size_t at = 0;
    for (uint8_t i = 0; i < open->total; i++) {
        memcpy(out.body + at, open->chunks[i], open->lens[i]);
        at += open->lens[i];
    }
    out.len = bodyLength;
    return true;
}

}  // namespace steami_radio_msg
