// SPDX-License-Identifier: GPL-3.0-or-later

// The Caesar and RSA functions of SteamiCrypto.h against the Python helpers of the kit's blocks:
// the vectors of crypto_vectors.h, written by scripts/crypto_vectors.py, which runs those helpers.

#include <stdint.h>
#include <string.h>
#include <unity.h>

#include "SteamiCrypto.h"
#include "crypto_vectors.h"

using namespace crypto_vectors;

namespace {

/// A message for a failed assertion: the name of the case.
void expectText(const char* expected, const String& got, const char* name) {
    // An expected nullptr is a case where the helper raises: the C++ functions give "".
    TEST_ASSERT_EQUAL_STRING_MESSAGE(expected != nullptr ? expected : "", got.c_str(), name);
}

}  // namespace

// ---- Caesar ----

void test_caesar_vectors(void) {
    for (size_t i = 0; i < CAESAR_CASE_COUNT; i++) {
        const CaesarCase& c = CAESAR_CASES[i];
        expectText(c.expected, steamiCaesar(c.text, c.shift, c.encrypt), c.name);
    }
}

void test_caesar_known_values(void) {
    TEST_ASSERT_EQUAL_STRING("Khoor, Zruog!", steamiCaesar("Hello, World!", 3, true).c_str());
    TEST_ASSERT_EQUAL_STRING("Hello, World!", steamiCaesar("Khoor, Zruog!", 3, false).c_str());
    TEST_ASSERT_EQUAL_STRING("xyz", steamiCaesar("abc", -3, true).c_str());
    TEST_ASSERT_EQUAL_STRING("def", steamiCaesar("abc", 29, true).c_str());
    TEST_ASSERT_EQUAL_STRING("a1 !b-Z", steamiCaesar("a1 !b-Z", 0, true).c_str());
}

void test_caesar_decrypt_undoes_encrypt(void) {
    const String text = "The Quick Brown Fox, 12 jumps! \303\251";
    for (int shift = -60; shift <= 60; shift++) {
        const String once = steamiCaesar(text, shift, true);
        TEST_ASSERT_EQUAL_STRING(text.c_str(), steamiCaesar(once, shift, false).c_str());
    }
}

void test_caesar_extreme_shifts(void) {
    // INT_MIN and INT_MAX: Python gives -2147483648 % 26 = 2 and 2147483647 % 26 = 23.
    TEST_ASSERT_EQUAL_STRING("c", steamiCaesar("a", INT32_MIN, true).c_str());
    TEST_ASSERT_EQUAL_STRING("x", steamiCaesar("a", INT32_MAX, true).c_str());
}

// ---- the decimal formatter (the board's printf has no %llu) ----

void test_format_u64_edges(void) {
    char out[steami_crypto::U64_TEXT_MAX];
    const struct {
        uint64_t value;
        const char* text;
    } cases[] = {{0, "0"},
                 {9, "9"},
                 {10, "10"},
                 {99, "99"},
                 {100, "100"},
                 {4294967295ULL, "4294967295"},
                 {4294967296ULL, "4294967296"},
                 {10000000000000000000ULL, "10000000000000000000"},
                 {18446744073709551615ULL, "18446744073709551615"}};
    for (const auto& c : cases) {
        TEST_ASSERT_EQUAL_size_t(strlen(c.text), steami_crypto::formatU64(c.value, out));
        TEST_ASSERT_EQUAL_STRING(c.text, out);
    }
}

// ---- RSA with fixed keys ----

void test_rsa_keys_are_consistent(void) {
    TEST_ASSERT_EQUAL_size_t(3, RSA_KEY_COUNT);
    for (size_t i = 0; i < RSA_KEY_COUNT; i++) {
        const RsaKeyCase& k = RSA_KEYS[i];
        TEST_ASSERT_EQUAL_UINT64(k.p * k.q, k.n);
        const unsigned __int128 phi = static_cast<unsigned __int128>(k.p - 1) * (k.q - 1);
        TEST_ASSERT_EQUAL_UINT64(
            1, static_cast<uint64_t>((static_cast<unsigned __int128>(k.e) * k.d) % phi));
    }
}

void test_rsa_cipher_vectors(void) {
    for (size_t i = 0; i < RSA_CIPHER_CASE_COUNT; i++) {
        const RsaCipherCase& c = RSA_CIPHER_CASES[i];
        const uint64_t key[2] = {RSA_KEYS[c.key].n, RSA_KEYS[c.key].e};
        expectText(c.expected, steamiRsaCipher(c.message, key), c.name);
    }
}

void test_rsa_decipher_vectors(void) {
    for (size_t i = 0; i < RSA_DECIPHER_CASE_COUNT; i++) {
        const RsaDecipherCase& c = RSA_DECIPHER_CASES[i];
        const uint64_t key[2] = {RSA_KEYS[c.key].n, RSA_KEYS[c.key].d};
        expectText(c.expected, steamiRsaDecipher(c.cipher, key), c.name);
    }
}

void test_rsa_vectors_cover_three_sizes_and_errors(void) {
    bool sizes[3] = {false, false, false};
    size_t errors = 0;
    for (size_t i = 0; i < RSA_CIPHER_CASE_COUNT; i++) {
        sizes[RSA_CIPHER_CASES[i].key] = true;
        errors += RSA_CIPHER_CASES[i].expected == nullptr ? 1 : 0;
    }
    TEST_ASSERT_TRUE(sizes[0] && sizes[1] && sizes[2]);
    TEST_ASSERT_TRUE(errors >= 1);
    size_t decipherErrors = 0;
    for (size_t i = 0; i < RSA_DECIPHER_CASE_COUNT; i++) {
        decipherErrors += RSA_DECIPHER_CASES[i].expected == nullptr ? 1 : 0;
    }
    TEST_ASSERT_TRUE(decipherErrors >= 3);
}

void test_rsa_degenerate_keys(void) {
    const uint64_t zero[2] = {0, 5};
    const uint64_t one[2] = {1, 5};
    TEST_ASSERT_EQUAL_UINT32(0, steamiRsaCipher("a", zero).length());
    TEST_ASSERT_EQUAL_UINT32(0, steamiRsaCipher("a", one).length());
    TEST_ASSERT_EQUAL_UINT32(0, steamiRsaDecipher("5", zero).length());
    TEST_ASSERT_EQUAL_UINT32(0, steamiRsaDecipher("5", one).length());
    TEST_ASSERT_EQUAL_UINT32(0, steamiRsaCipher("a", nullptr).length());
    TEST_ASSERT_EQUAL_UINT32(0, steamiRsaDecipher("5", nullptr).length());
}

void test_rsa_invalid_utf8_and_nul(void) {
    const uint64_t pub[2] = {RSA_KEYS[1].n, RSA_KEYS[1].e};
    TEST_ASSERT_EQUAL_UINT32(0, steamiRsaCipher("\377", pub).length());          // never in UTF-8
    TEST_ASSERT_EQUAL_UINT32(0, steamiRsaCipher("\303", pub).length());          // cut short
    TEST_ASSERT_EQUAL_UINT32(0, steamiRsaCipher("\300\200", pub).length());      // overlong NUL
    TEST_ASSERT_EQUAL_UINT32(0, steamiRsaCipher("\355\240\200", pub).length());  // a surrogate
    // A deciphered number whose clear value is 0 gives "" (a String ends at the NUL).
    const uint64_t priv[2] = {RSA_KEYS[1].n, RSA_KEYS[1].d};
    TEST_ASSERT_EQUAL_UINT32(0, steamiRsaDecipher("0", priv).length());
}

void test_rsa_empty_and_blanks(void) {
    const uint64_t pub[2] = {RSA_KEYS[0].n, RSA_KEYS[0].e};
    const uint64_t priv[2] = {RSA_KEYS[0].n, RSA_KEYS[0].d};
    TEST_ASSERT_EQUAL_UINT32(0, steamiRsaCipher("", pub).length());
    TEST_ASSERT_EQUAL_UINT32(0, steamiRsaDecipher("", priv).length());
    TEST_ASSERT_EQUAL_UINT32(0, steamiRsaDecipher(" \t\n ", priv).length());
}

void test_rsa_number_too_big_for_64_bits(void) {
    const uint64_t priv[2] = {RSA_KEYS[2].n, RSA_KEYS[2].d};
    TEST_ASSERT_EQUAL_UINT32(0, steamiRsaDecipher("18446744073709551616", priv).length());  // 2^64
    TEST_ASSERT_EQUAL_UINT32(0, steamiRsaDecipher("99999999999999999999999", priv).length());
}

// ---- generated keys ----

void test_generated_key_of_8_bits(void) {
    for (int round = 0; round < 200; round++) {
        uint64_t pub[2] = {0, 0}, priv[2] = {0, 0};
        TEST_ASSERT_TRUE(steamiRsaGenerateKeys(8, pub, priv));
        TEST_ASSERT_TRUE(pub[0] >= 16384 && pub[0] <= 65025);
        TEST_ASSERT_EQUAL_UINT64(pub[0], priv[0]);
        const String cipher = steamiRsaCipher("saucisse", pub);
        TEST_ASSERT_TRUE(cipher.length() > 0);
        TEST_ASSERT_EQUAL_STRING("saucisse", steamiRsaDecipher(cipher, priv).c_str());
    }
}

void test_rsa_cipher_of_saucisse_8_bits_is_digits(void) {
    const uint64_t pub[2] = {60491, 65537};
    TEST_ASSERT_EQUAL_STRING("26143 49563 52113 50893 43116 26143 26143 59747",
                             steamiRsaCipher("saucisse", pub).c_str());
}

void test_generated_keys_of_every_size_round_trip(void) {
    for (uint8_t bits = 8; bits <= 32; bits++) {
        uint64_t pub[2] = {0, 0}, priv[2] = {0, 0};
        TEST_ASSERT_TRUE(steamiRsaGenerateKeys(bits, pub, priv));
        // n is the product of two numbers of `bits` bits: between 2^(2 bits - 2) and 2^(2 bits).
        TEST_ASSERT_TRUE(pub[0] >= (1ULL << (2 * bits - 2)));
        TEST_ASSERT_TRUE(bits == 32 || pub[0] < (1ULL << (2 * bits)));
        const String text = "Az 09!, \303\251\342\202\254";
        const String cipher = steamiRsaCipher(text, pub);
        TEST_ASSERT_EQUAL_STRING(text.c_str(), steamiRsaDecipher(cipher, priv).c_str());
    }
}

void test_generate_keys_refuses_other_sizes(void) {
    uint64_t pub[2] = {11, 22}, priv[2] = {33, 44};
    for (uint8_t bits : {static_cast<uint8_t>(0), static_cast<uint8_t>(7), static_cast<uint8_t>(33),
                         static_cast<uint8_t>(255)}) {
        TEST_ASSERT_FALSE(steamiRsaGenerateKeys(bits, pub, priv));
    }
    TEST_ASSERT_EQUAL_UINT64(11, pub[0]);
    TEST_ASSERT_EQUAL_UINT64(22, pub[1]);
    TEST_ASSERT_EQUAL_UINT64(33, priv[0]);
    TEST_ASSERT_EQUAL_UINT64(44, priv[1]);
    TEST_ASSERT_FALSE(steamiRsaGenerateKeys(8, nullptr, priv));
    TEST_ASSERT_FALSE(steamiRsaGenerateKeys(8, pub, nullptr));
}

namespace {

const uint32_t* scripted = nullptr;
size_t scriptedCount = 0;
size_t scriptedUsed = 0;

uint32_t scriptedRandom() {
    TEST_ASSERT_TRUE_MESSAGE(scriptedUsed < scriptedCount, "the generator drew more than scripted");
    return scripted[scriptedUsed++];
}

}  // namespace

// The draws, one per candidate prime of 20 bits (low = 524288, candidate = low + draw % 524288),
// then two per candidate e (3 + (hi << 32 | lo) % (phi - 3)). 917519 = 14 * 65537 + 1 is prime,
// so 65537 divides phi and e is drawn: 4 (not coprime, phi is even) then 5.
void test_generate_keys_draws_again_for_p_equal_q_and_for_e(void) {
    const uint32_t draws[] = {917519 - 524288,
                              917519 - 524288,  // p, then q = p: drawn again
                              786433 - 524288,  // q
                              0,
                              1,  // e = 4: not coprime with phi
                              0,
                              2};  // e = 5
    scripted = draws;
    scriptedCount = sizeof(draws) / sizeof(draws[0]);
    scriptedUsed = 0;
    steamiCryptoRandomForTests = scriptedRandom;
    uint64_t pub[2] = {0, 0}, priv[2] = {0, 0};
    const bool ok = steamiRsaGenerateKeys(20, pub, priv);
    steamiCryptoRandomForTests = nullptr;
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_size_t(scriptedCount, scriptedUsed);
    TEST_ASSERT_EQUAL_UINT64(917519ULL * 786433ULL, pub[0]);
    TEST_ASSERT_EQUAL_UINT64(5, pub[1]);
    TEST_ASSERT_EQUAL_UINT64(pub[0], priv[0]);
    const unsigned __int128 phi = static_cast<unsigned __int128>(917518) * 786432;
    TEST_ASSERT_EQUAL_UINT64(
        1, static_cast<uint64_t>((static_cast<unsigned __int128>(5) * priv[1]) % phi));
    TEST_ASSERT_EQUAL_STRING("Hi!", steamiRsaDecipher(steamiRsaCipher("Hi!", pub), priv).c_str());
}

void test_generate_keys_makes_an_even_candidate_odd(void) {
    // 20 bits: low + 20 = 524308 is even, so 524309 (prime) is tried, as the block does.
    const uint32_t draws[] = {20, 786433 - 524288};
    scripted = draws;
    scriptedCount = 2;
    scriptedUsed = 0;
    steamiCryptoRandomForTests = scriptedRandom;
    uint64_t pub[2] = {0, 0}, priv[2] = {0, 0};
    const bool ok = steamiRsaGenerateKeys(20, pub, priv);
    steamiCryptoRandomForTests = nullptr;
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT64(524309ULL * 786433ULL, pub[0]);
    TEST_ASSERT_EQUAL_UINT64(65537, pub[1]);
}

// ---- keyFromText: the cases of tests/test_steami_keys_mock.py of micropython-steami-lib ----

void test_key_from_text_accepted(void) {
    const char* const accepted[] = {"(3233, 17)", "(3233,17)",       "[3233, 17]",
                                    "3233 17",    "  (3233 ,  17) ", "3233,17"};
    for (const char* text : accepted) {
        uint64_t key[2] = {0, 0};
        TEST_ASSERT_TRUE_MESSAGE(steamiKeyFromText(text, key), text);
        TEST_ASSERT_EQUAL_UINT64_MESSAGE(3233, key[0], text);
        TEST_ASSERT_EQUAL_UINT64_MESSAGE(17, key[1], text);
    }
}

void test_key_from_text_refused(void) {
    const char* const refused[] = {
        "(1,2,3)", "__import__('os')", "",  "(a, b)", "(1, 2.5)", "(-1, 2)", "(1, 2", "1, 2)",
        "(1, 2]",  "((1, 2))",         "1", "()",     "(+1, 2)",  "(1 2) 3", "1;2"};
    for (const char* text : refused) {
        uint64_t key[2] = {7, 8};
        TEST_ASSERT_FALSE_MESSAGE(steamiKeyFromText(text, key), text);
        TEST_ASSERT_EQUAL_UINT64_MESSAGE(7, key[0], text);
        TEST_ASSERT_EQUAL_UINT64_MESSAGE(8, key[1], text);
    }
    uint64_t key[2] = {7, 8};
    TEST_ASSERT_FALSE(steamiKeyFromText(String("3233 17"), nullptr));
    (void)key;
}

void test_key_from_text_extremes(void) {
    uint64_t key[2] = {0, 0};
    TEST_ASSERT_TRUE(steamiKeyFromText("(18446744073709551615, 0065537)", key));
    TEST_ASSERT_EQUAL_UINT64(UINT64_MAX, key[0]);
    TEST_ASSERT_EQUAL_UINT64(65537, key[1]);
    // 2^64 does not fit: Python would read it, a uint64_t cannot.
    TEST_ASSERT_FALSE(steamiKeyFromText("(18446744073709551616, 3)", key));
    TEST_ASSERT_TRUE(steamiKeyFromText("(1,,2)", key));  // the commas become blanks, as in Python
    TEST_ASSERT_EQUAL_UINT64(2, key[1]);
}

void test_key_round_trips_through_its_text(void) {
    uint64_t pub[2] = {0, 0}, priv[2] = {0, 0};
    TEST_ASSERT_TRUE(steamiRsaGenerateKeys(16, pub, priv));
    char n[steami_crypto::U64_TEXT_MAX], e[steami_crypto::U64_TEXT_MAX];
    steami_crypto::formatU64(pub[0], n);
    steami_crypto::formatU64(pub[1], e);
    String text = "(";
    text += n;
    text += ", ";
    text += e;
    text += ")";
    uint64_t back[2] = {0, 0};
    TEST_ASSERT_TRUE(steamiKeyFromText(text, back));
    TEST_ASSERT_EQUAL_UINT64(pub[0], back[0]);
    TEST_ASSERT_EQUAL_UINT64(pub[1], back[1]);
}

void setUp() {}
void tearDown() {
    steamiCryptoRandomForTests = nullptr;  // a failed test must not leave its script behind
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_caesar_vectors);
    RUN_TEST(test_caesar_known_values);
    RUN_TEST(test_caesar_decrypt_undoes_encrypt);
    RUN_TEST(test_caesar_extreme_shifts);
    RUN_TEST(test_format_u64_edges);
    RUN_TEST(test_rsa_keys_are_consistent);
    RUN_TEST(test_rsa_cipher_vectors);
    RUN_TEST(test_rsa_decipher_vectors);
    RUN_TEST(test_rsa_vectors_cover_three_sizes_and_errors);
    RUN_TEST(test_rsa_degenerate_keys);
    RUN_TEST(test_rsa_invalid_utf8_and_nul);
    RUN_TEST(test_rsa_empty_and_blanks);
    RUN_TEST(test_rsa_number_too_big_for_64_bits);
    RUN_TEST(test_rsa_cipher_of_saucisse_8_bits_is_digits);
    RUN_TEST(test_generated_key_of_8_bits);
    RUN_TEST(test_generated_keys_of_every_size_round_trip);
    RUN_TEST(test_generate_keys_refuses_other_sizes);
    RUN_TEST(test_generate_keys_draws_again_for_p_equal_q_and_for_e);
    RUN_TEST(test_generate_keys_makes_an_even_candidate_odd);
    RUN_TEST(test_key_from_text_accepted);
    RUN_TEST(test_key_from_text_refused);
    RUN_TEST(test_key_from_text_extremes);
    RUN_TEST(test_key_round_trips_through_its_text);
    return UNITY_END();
}
