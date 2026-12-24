// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// The Caesar and RSA blocks of the kit's block editor, as functions: they give exactly the text
// the Python helpers of the blocks give (text_caesar_cipher, math_RSA_generate_keys,
// math_RSA_cipher_message and math_RSA_decipher_message, in interfaces, branch
// feat/steami-functional-blocks), so that a board running this code and a board running the code
// of the blocks read each other's messages. scripts/crypto_vectors.py runs those helpers to write
// the vectors tests/native/test_steami_crypto checks.
//
// Caesar. Only the 26 ASCII letters move, the case is kept, and everything else (digits,
// punctuation, spaces, accents and any other UTF-8 byte) stays as it is: the board of the blocks
// runs MicroPython, whose str.isalpha() is true for the ASCII letters only. The shift is taken
// modulo 26 (a negative shift or one above 26 is fine), and decrypting is the opposite shift.
//
// RSA. A key is two numbers, {n, exponent}: the public key is {n, e}, the private one {n, d}.
// A message is ciphered character by character: the code point of each character (UTF-8 is
// decoded, as Python's ord does) to the power of the exponent modulo n, written in decimal, the
// numbers separated by one space. Deciphering splits on blanks and turns each number back into a
// character, which is written in UTF-8. The calculation is done on 64 bits without overflow (a
// modular multiplication by doubling: the ARM compiler has no 128-bit integer), so n can go up
// to 2^64 - 1, which is the product of two primes of 32 bits.
//
// Where a Python helper raises ValueError, the C++ function gives an empty String (and
// steamiRsaGenerateKeys gives false), because the code of a sketch has no exception:
//   - cipher: a character whose code is at least n ("Character code too large for key size"),
//     a text that is not valid UTF-8, a key whose n is below 2;
//   - decipher: a number that is not made of decimal digits only (a sign, a point, an
//     underscore: Python's int() would read some of them), that does not fit in 64 bits, or
//     whose clear value is not a character (above 0x10FFFF), a key whose n is below 2;
//   - both: a result character of code 0 (a String ends at the NUL).
// An empty message gives an empty cipher and the reverse, as in Python. A deciphered number
// above n is reduced modulo n, as Python's math_mod_pow does. A value in the range of the
// surrogates (0xD800 to 0xDFFF) is written as the three bytes MicroPython's chr() gives it.

#include <WString.h>
#include <stddef.h>
#include <stdint.h>

namespace steami_crypto {

constexpr size_t U64_TEXT_MAX = 21;  // 20 digits of 2^64 - 1 and the NUL

/// The decimal text of value in out, NUL-terminated; returns its length. Written by hand: the
/// printf of the board (newlib-nano) has no %llu and prints "lu".
size_t formatU64(uint64_t value, char out[U64_TEXT_MAX]);

}  // namespace steami_crypto

/// The text of the Caesar block: each ASCII letter of text moved by shift places in the
/// alphabet (encrypt = true, "ENCODE") or by -shift places (encrypt = false, "DECODE").
String steamiCaesar(const String& text, int shift, bool encrypt);

/// The RSA key pair of the block math_RSA_generate_keys(bits), bits being the length of each of
/// the two primes (8 to 32): pub = {n, e} and priv = {n, d}. The primes are drawn in
/// [2^(bits-1), 2^bits - 1], different from each other; e is 65537 or, when it is not coprime
/// with (p - 1)(q - 1), a random coprime number; d is the inverse of e modulo (p - 1)(q - 1).
/// Returns false, leaving pub and priv as they were, when bits is not 8 to 32.
///
/// The random numbers come from a xorshift generator seeded at the first call with the unique ID
/// of the chip, the clock and the micros of the call, and mixed with the clock again at each
/// call. It is a toy generator, as the Python random of the blocks: not a secure one.
bool steamiRsaGenerateKeys(uint8_t bits, uint64_t pub[2], uint64_t priv[2]);

/// The cipher of message with key = {n, exponent}: the numbers of the characters, in decimal,
/// separated by a space. An empty String where the block raises (see above).
String steamiRsaCipher(const String& message, const uint64_t key[2]);

/// The message of a cipher made by steamiRsaCipher or by the block, with key = {n, exponent}.
/// An empty String where the block raises (see above).
String steamiRsaDecipher(const String& cipher, const uint64_t key[2]);

/// Reads a key from the text the kit prints, "(n, e)": also "(n,e)", "[n, e]", "n e" and "n,e"
/// (blanks around are free), the same as key_from_text of micropython-steami-lib. The commas count
/// as blanks, as there: "(1,,2)" is read too. A blank is an ASCII one: space, tab, newline, return,
/// vertical tab, form feed (Python's split() also takes the Unicode spaces). Each number is
/// decimal digits only and fits in 64 bits. Returns false, leaving key as it was, for anything
/// else: other text, other than two numbers, a sign, a decimal point, unbalanced brackets.
bool steamiKeyFromText(const String& text, uint64_t key[2]);

#if defined(UNIT_TEST) && !defined(ARDUINO_ARCH_STM32)
/// Host tests only: when set, the 32-bit numbers of the generator come from this function.
extern uint32_t (*steamiCryptoRandomForTests)();
#endif
