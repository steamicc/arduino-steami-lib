// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiCrypto.h"

#include <Arduino.h>
#include <string.h>

#if defined(UNIT_TEST) && !defined(ARDUINO_ARCH_STM32)
uint32_t (*steamiCryptoRandomForTests)() = nullptr;
#endif

namespace steami_crypto {

size_t formatU64(uint64_t value, char out[U64_TEXT_MAX]) {
    // By hand: the printf of newlib-nano on the board has no %llu.
    char reversed[U64_TEXT_MAX];
    size_t count = 0;
    do {
        reversed[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    } while (value != 0);
    for (size_t i = 0; i < count; i++) {
        out[i] = reversed[count - 1 - i];
    }
    out[count] = '\0';
    return count;
}

}  // namespace steami_crypto

namespace {

constexpr uint32_t MAX_CODE_POINT = 0x10FFFF;
constexpr uint64_t DEFAULT_E = 65537;

// ---- 64-bit arithmetic without overflow ----

// (a + b) mod n for a and b below n.
uint64_t addMod(uint64_t a, uint64_t b, uint64_t n) {
    return a >= n - b ? a - (n - b) : a + b;
}

// (a - b) mod n for a and b below n.
uint64_t subMod(uint64_t a, uint64_t b, uint64_t n) {
    return a >= b ? a - b : a + (n - b);
}

// (a * b) mod n: one multiplication when the product fits in 64 bits, else by doubling (the ARM
// compiler has no 128-bit integer).
uint64_t mulMod(uint64_t a, uint64_t b, uint64_t n) {
    a %= n;
    b %= n;
    if (n <= 0xFFFFFFFFULL) {
        return (a * b) % n;
    }
    uint64_t result = 0;
    while (b != 0) {
        if ((b & 1) != 0) {
            result = addMod(result, a, n);
        }
        a = addMod(a, a, n);
        b >>= 1;
    }
    return result;
}

// math_mod_pow of the blocks: base^exp mod n, n at least 1.
uint64_t powMod(uint64_t base, uint64_t exp, uint64_t n) {
    base %= n;
    uint64_t result = 1 % n;
    while (exp != 0) {
        if ((exp & 1) != 0) {
            result = mulMod(result, base, n);
        }
        exp >>= 1;
        base = mulMod(base, base, n);
    }
    return result;
}

uint64_t gcd(uint64_t a, uint64_t b) {
    while (b != 0) {
        const uint64_t t = a % b;
        a = b;
        b = t;
    }
    return a;
}

// The inverse of e modulo phi (phi above 1, e coprime with it): u % phi of math_gcde(e, phi), the
// coefficients being kept modulo phi.
uint64_t inverseMod(uint64_t e, uint64_t phi) {
    uint64_t r = phi, newR = e;
    uint64_t t = 0, newT = 1;
    while (newR != 0) {
        const uint64_t q = r / newR;
        const uint64_t nextT = subMod(t, mulMod(q % phi, newT, phi), phi);
        t = newT;
        newT = nextT;
        const uint64_t nextR = r - q * newR;
        r = newR;
        newR = nextR;
    }
    return t;
}

// math_isPrime of the blocks, for the integers of the generator: on 32 bits, which the Cortex-M4
// divides in hardware.
bool isPrime(uint32_t n) {
    if (n == 2 || n == 3) {
        return true;
    }
    if (n <= 1 || n % 2 == 0 || n % 3 == 0) {
        return false;
    }
    // Above 65535 the square passes 32 bits, and no n has its smallest factor there.
    for (uint32_t x = 5; x <= 65535 && x * x <= n; x += 6) {
        if (n % x == 0 || n % (x + 2) == 0) {
            return false;
        }
    }
    return true;
}

// ---- random numbers ----

uint64_t rngState = 0;

uint64_t splitMix(uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

// Mixes what changes from one call to the next into the state, once at each call of the
// generator of keys; the first time, the unique ID of the chip too (it differs between boards).
void stirRandom() {
    uint64_t seed = rngState;
    if (seed == 0) {
#if defined(UNIT_TEST) && !defined(ARDUINO_ARCH_STM32)
        seed = 0x5EA7ULL;
#else
        uint32_t uid[3];
        memcpy(uid, reinterpret_cast<const void*>(UID_BASE), sizeof(uid));
        for (uint32_t word : uid) {
            seed = splitMix(seed ^ word);
        }
#endif
    }
    seed = splitMix(seed ^ millis());
#if defined(ARDUINO_ARCH_STM32)
    seed = splitMix(seed ^ micros());
#endif
    rngState = seed != 0 ? seed : 0x5EA7ULL;
}

// xorshift64*: the 32 high bits of the product.
uint32_t random32() {
#if defined(UNIT_TEST) && !defined(ARDUINO_ARCH_STM32)
    if (steamiCryptoRandomForTests != nullptr) {
        return steamiCryptoRandomForTests();
    }
#endif
    if (rngState == 0) {
        stirRandom();
    }
    rngState ^= rngState >> 12;
    rngState ^= rngState << 25;
    rngState ^= rngState >> 27;
    return static_cast<uint32_t>((rngState * 0x2545F4914F6CDD1DULL) >> 32);
}

// math_generate_prime of the blocks: a random prime in [2^(bits-1), 2^bits - 1].
uint32_t generatePrime(uint8_t bits) {
    const uint32_t low = 1UL << (bits - 1);
    const uint32_t range = low;  // high - low + 1 = 2^(bits-1)
    for (;;) {
        uint32_t n = low + random32() % range;
        if (n % 2 == 0) {
            n++;
        }
        if (isPrime(n)) {
            return n;
        }
    }
}

// ---- text ----

bool isBlank(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
}

bool isDigit(char c) {
    return c >= '0' && c <= '9';
}

// The decimal digits s[0..len) as a number; false when there is none, when one is not a digit,
// or when the number does not fit in 64 bits.
bool parseDecimal(const char* s, size_t len, uint64_t& out) {
    if (len == 0) {
        return false;
    }
    uint64_t v = 0;
    for (size_t i = 0; i < len; i++) {
        if (!isDigit(s[i])) {
            return false;
        }
        const uint64_t digit = static_cast<uint64_t>(s[i] - '0');
        if (v > (UINT64_MAX - digit) / 10) {
            return false;
        }
        v = v * 10 + digit;
    }
    out = v;
    return true;
}

// The next character of the UTF-8 text at s (NUL-terminated): its code point, and the pointer
// moved past it. False for text that is not valid UTF-8 (a stray byte, a short or overlong
// sequence, a surrogate, above 0x10FFFF), as the decoding of a Python str would be.
bool nextCodePoint(const char*& s, uint32_t& cp) {
    const uint8_t lead = static_cast<uint8_t>(*s);
    size_t extra;
    uint32_t minimum;
    if (lead < 0x80) {
        cp = lead;
        s++;
        return true;
    }
    if (lead >= 0xC2 && lead <= 0xDF) {
        extra = 1;
        cp = lead & 0x1F;
        minimum = 0x80;
    } else if (lead >= 0xE0 && lead <= 0xEF) {
        extra = 2;
        cp = lead & 0x0F;
        minimum = 0x800;
    } else if (lead >= 0xF0 && lead <= 0xF4) {
        extra = 3;
        cp = lead & 0x07;
        minimum = 0x10000;
    } else {
        return false;
    }
    for (size_t i = 1; i <= extra; i++) {
        const uint8_t next = static_cast<uint8_t>(s[i]);  // NUL ends the loop: it is no 10xxxxxx
        if ((next & 0xC0) != 0x80) {
            return false;
        }
        cp = (cp << 6) | (next & 0x3F);
    }
    if (cp < minimum || cp > MAX_CODE_POINT || (cp >= 0xD800 && cp <= 0xDFFF)) {
        return false;
    }
    s += extra + 1;
    return true;
}

// Appends the UTF-8 of cp (below 0x110000; a surrogate gives its three bytes).
void appendUtf8(String& out, uint32_t cp) {
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

}  // namespace

String steamiCaesar(const String& text, int shift, bool encrypt) {
    // Python's shift % 26 is never negative; the opposite shift of the DECODE mode too.
    int places = shift % 26;
    if (places < 0) {
        places += 26;
    }
    if (!encrypt) {
        places = (26 - places) % 26;
    }
    String out;
    for (const char* s = text.c_str(); *s != '\0'; s++) {
        const char c = *s;
        if (c >= 'A' && c <= 'Z') {
            out += static_cast<char>('A' + (c - 'A' + places) % 26);
        } else if (c >= 'a' && c <= 'z') {
            out += static_cast<char>('a' + (c - 'a' + places) % 26);
        } else {
            out += c;
        }
    }
    return out;
}

bool steamiRsaGenerateKeys(uint8_t bits, uint64_t pub[2], uint64_t priv[2]) {
    if (bits < 8 || bits > 32 || pub == nullptr || priv == nullptr) {
        return false;
    }
    stirRandom();
    const uint64_t p = generatePrime(bits);
    uint64_t q = generatePrime(bits);
    while (p == q) {
        q = generatePrime(bits);
    }
    const uint64_t n = p * q;
    const uint64_t phi = (p - 1) * (q - 1);
    uint64_t e = DEFAULT_E;
    if (gcd(e, phi) != 1) {
        // 3 + a random number in [0, phi - 3): the block's random.randint(3, phi - 1).
        do {
            const uint64_t high = random32();
            const uint64_t low = random32();
            e = 3 + ((high << 32) | low) % (phi - 3);
        } while (gcd(e, phi) != 1);
    }
    pub[0] = n;
    pub[1] = e;
    priv[0] = n;
    priv[1] = inverseMod(e, phi);
    return true;
}

String steamiRsaCipher(const String& message, const uint64_t key[2]) {
    if (key == nullptr || key[0] < 2) {
        return String();
    }
    const uint64_t n = key[0];
    String out;
    bool first = true;
    for (const char* s = message.c_str(); *s != '\0';) {
        uint32_t cp;
        if (!nextCodePoint(s, cp) || cp >= n) {
            return String();
        }
        char number[steami_crypto::U64_TEXT_MAX];
        steami_crypto::formatU64(powMod(cp, key[1], n), number);
        if (!first) {
            out += ' ';
        }
        out += number;
        first = false;
    }
    return out;
}

String steamiRsaDecipher(const String& cipher, const uint64_t key[2]) {
    if (key == nullptr || key[0] < 2) {
        return String();
    }
    const uint64_t n = key[0];
    String out;
    const char* s = cipher.c_str();
    for (;;) {
        while (isBlank(*s)) {
            s++;
        }
        if (*s == '\0') {
            return out;
        }
        const char* end = s;
        while (*end != '\0' && !isBlank(*end)) {
            end++;
        }
        uint64_t c;
        if (!parseDecimal(s, static_cast<size_t>(end - s), c)) {
            return String();
        }
        const uint64_t m = powMod(c, key[1], n);
        if (m == 0 || m > MAX_CODE_POINT) {
            return String();
        }
        appendUtf8(out, static_cast<uint32_t>(m));
        s = end;
    }
}

bool steamiKeyFromText(const String& text, uint64_t key[2]) {
    if (key == nullptr) {
        return false;
    }
    const char* begin = text.c_str();
    const char* end = begin + strlen(begin);
    while (begin < end && isBlank(*begin)) {
        begin++;
    }
    while (end > begin && isBlank(end[-1])) {
        end--;
    }
    if (end - begin >= 2 &&
        ((*begin == '(' && end[-1] == ')') || (*begin == '[' && end[-1] == ']'))) {
        begin++;
        end--;
    }
    // Two words, the commas counting as blanks.
    uint64_t values[2];
    size_t count = 0;
    const char* s = begin;
    for (;;) {
        while (s < end && (isBlank(*s) || *s == ',')) {
            s++;
        }
        if (s == end) {
            break;
        }
        const char* word = s;
        while (s < end && !isBlank(*s) && *s != ',') {
            s++;
        }
        if (count == 2 || !parseDecimal(word, static_cast<size_t>(s - word), values[count])) {
            return false;
        }
        count++;
    }
    if (count != 2) {
        return false;
    }
    key[0] = values[0];
    key[1] = values[1];
    return true;
}
