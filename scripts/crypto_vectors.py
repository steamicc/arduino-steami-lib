#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Write the C++ header of the Caesar and RSA vectors, from the code the blocks generate.

The Caesar and RSA blocks of the kit generate Python helper functions. The C++ functions of
SteamiCrypto.h must give the same text, so the expected values are computed here by those very
helpers, copied below, run with fixed keys and fixed texts. The native test suite includes the
header made from them:

    python3 scripts/crypto_vectors.py            # rewrite the header
    python3 scripts/crypto_vectors.py --check    # exit 1 if it is stale

The header holds the Caesar cases (text, shift, mode, result), the fixed RSA keys (8, 16 and 32
bits per prime), and the cipher and decipher cases. A case whose helper raises has no expected
text (nullptr in the header): the C++ functions give an empty String for it.
"""

from __future__ import annotations

import argparse
import math
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TARGET = ROOT / "tests" / "native" / "test_steami_crypto" / "crypto_vectors.h"

# ---------------------------------------------------------------------------------------------
# The helpers, copied from the repository "interfaces", branch feat/steami-functional-blocks:
#   openInterface/interfaces/assets/js/constants/generators/functions.js
#     DEF_TEXT_CAESAR_CIPHER, DEF_MATH_IS_PRIME, DEF_MATH_GCD, DEF_MATH_GCDE, DEF_MATH_MOD_POW,
#     DEF_MATH_RSA_CIPHER_MESSAGE, DEF_MATH_RSA_DECIPHER_MESSAGE
# which the generators of the blocks text_caesar_cipher and math_RSA_cipher_message and
# math_RSA_decipher_message add to the program:
#   openInterface/interfaces/assets/js/blocks/generators/python/basic/text.js
#   openInterface/interfaces/assets/js/blocks/generators/python/basic/math.js
# (the keys also use DEF_MATH_RSA_GENERATE_KEYS of the same file, whose d = u % phi is repeated
# in fixed_keys). The Python source below is byte for byte the template string of each helper
# (one line of the Caesar helper is patched before it runs: see MICROPYTHON_ISALPHA).
# ---------------------------------------------------------------------------------------------
HELPERS = """
def caesar_cipher(text, shift, mode):
  result = ""
  for c in text:
    if c.isalpha():
      decalage = shift % 26
      if mode == "DECODE":
          decalage = -decalage
      base = ord('A') if c.isupper() else ord('a')
      result += chr((ord(c) - base + decalage) % 26 + base)
    else:
      result += c
  return result

def math_isPrime(n):
  if not isinstance(n, int or float):
    try:
      n = float(n)
    except:
      return False
  if n == 2 or n == 3:
    return True
  if n <= 1 or n % 1 != 0 or n % 2 == 0 or n % 3 == 0:
    return False
  for x in range(6, int(math.sqrt(n)) + 2, 6):
    if n % (x - 1) == 0 or n % (x + 1) == 0:
      return False
  return True

def math_gcd(a, b):
  while b:
    a, b = b, a % b
  return abs(a)

def math_gcde(a, b):
    r, rp = a, b
    u, up = 1, 0
    v, vp = 0, 1
    while rp != 0:
        q = r // rp
        r, rp = rp, r - q * rp
        u, up = up, u - q * up
        v, vp = vp, v - q * vp
    return [r, u, v]

def math_mod_pow(base, exp, mod):
    base %= mod
    result = 1
    while exp > 0:
        if exp & 1:
            result = (result * base) % mod
        exp >>= 1
        base = (base * base) % mod
    return result

def math_RSA_cipher_message(message, key):
    n, exp = key
    cipher_numbers = []
    for ch in message:
        m = ord(ch)
        if m >= n:
            raise ValueError("Character code too large for key size.")
        c = math_mod_pow(m, exp, n)
        cipher_numbers.append(str(c))
    return " ".join(cipher_numbers)

def math_RSA_decipher_message(cipher_text, key):
    n, exp = key
    cipher_numbers = cipher_text.strip().split()
    message_chars = []
    for c_str in cipher_numbers:
        c = int(c_str)
        m = math_mod_pow(c, exp, n)
        message_chars.append(chr(m))
    return "".join(message_chars)
"""

# The board runs MicroPython, whose str.isalpha() is true for the ASCII letters only, where
# CPython's is true for the accented ones too (and would then rewrite "é" into an ASCII letter).
# The vectors follow the board: the accent stays, so the helper is run with this one change.
CPYTHON_ISALPHA = "if c.isalpha():"
MICROPYTHON_ISALPHA = 'if c < "\\x80" and c.isalpha():'

# Primes of 8, 16 and 32 bits (2^(bits-1) <= p < 2^bits), two per key.
KEY_PRIMES = ((8, 251, 241), (16, 65521, 65519), (32, 4294967291, 4294967279))
E_DEFAULT = 65537

CAESAR_TEXTS = (
    ("upper", "HELLO"),
    ("lower", "hello"),
    ("mixed with digits and punctuation", "Hello, World! 123 - (ok)?"),
    ("wraps past z", "xyz XYZ"),
    ("accents stay", "Été à Noël, ça va ? ß 日本"),
    ("empty", ""),
)
CAESAR_SHIFTS = (-3, 0, 3, 29, -29, 26, -26, 52, 1000)

RSA_MESSAGES = (
    ("saucisse", "saucisse"),
    ("sentence", "Hello, World! 123"),
    ("accents", "Été à Noël €"),
    ("one char", "A"),
    ("empty", ""),
)


def load_helpers() -> dict:
    """The helpers as functions, in their own namespace (the Caesar one in its MicroPython form)."""
    if CPYTHON_ISALPHA not in HELPERS:
        raise ValueError("caesar_cipher no longer has the line to adapt")
    namespace = {"math": math}
    exec(HELPERS.replace(CPYTHON_ISALPHA, MICROPYTHON_ISALPHA), namespace)  # noqa: S102
    return namespace


def fixed_keys(ns: dict) -> list[dict]:
    """The fixed keys, d as math_RSA_generate_keys finds it: u % phi, from math_gcde(e, phi)."""
    keys = []
    for bits, p, q in KEY_PRIMES:
        n, phi = p * q, (p - 1) * (q - 1)
        if ns["math_gcd"](E_DEFAULT, phi) != 1:
            raise ValueError(f"{bits} bits: e is not coprime with phi")
        _r, u, _v = ns["math_gcde"](E_DEFAULT, phi)
        keys.append({"bits": bits, "p": p, "q": q, "n": n, "e": E_DEFAULT, "d": u % phi})
    return keys


def attempt(function, *args):
    """What the helper returns, or None when it raises ValueError (the case of an error)."""
    try:
        return function(*args)
    except ValueError:
        return None


def build() -> dict:
    ns = load_helpers()
    keys = fixed_keys(ns)
    caesar = []
    for name, text in CAESAR_TEXTS:
        for shift in CAESAR_SHIFTS:
            for encrypt in (True, False):
                mode = "ENCODE" if encrypt else "DECODE"
                caesar.append(
                    {
                        "name": f"{name}, shift {shift}, {mode.lower()}",
                        "text": text,
                        "shift": shift,
                        "encrypt": encrypt,
                        "expected": ns["caesar_cipher"](text, shift, mode),
                    }
                )
    cipher, decipher = [], []
    for index, key in enumerate(keys):
        label = f"{key['bits']} bits"
        for name, message in RSA_MESSAGES:
            expected = attempt(ns["math_RSA_cipher_message"], message, (key["n"], key["e"]))
            cipher.append(
                {"name": f"{label}, {name}", "key": index, "message": message, "expected": expected}
            )
            if expected is not None:
                text = attempt(ns["math_RSA_decipher_message"], expected, (key["n"], key["d"]))
                decipher.append(
                    {"name": f"{label}, {name}", "key": index, "cipher": expected, "expected": text}
                )
        # A character code at or above n: the helper raises.
        cipher.append(
            {
                "name": f"{label}, code above n",
                "key": index,
                "message": chr(0x1F600),
                "expected": attempt(
                    ns["math_RSA_cipher_message"], chr(0x1F600), (key["n"], key["e"])
                ),
            }
        )
        sample = ns["math_RSA_cipher_message"]("saucisse", (key["n"], key["e"]))
        for name, text in (
            ("blanks around and between", "  " + sample.replace(" ", " \t ") + "\n"),
            ("not a number", sample + " abc"),
            ("decimal point", "1.5"),
            ("number near n", str(key["n"] - 2)),
        ):
            decipher.append(
                {
                    "name": f"{label}, {name}",
                    "key": index,
                    "cipher": text,
                    "expected": attempt(
                        ns["math_RSA_decipher_message"], text, (key["n"], key["d"])
                    ),
                }
            )
    return {"caesar": caesar, "keys": keys, "cipher": cipher, "decipher": decipher}


def c_string(text: str | None) -> str:
    """A C string literal of text, in UTF-8, with octal escapes (None gives nullptr)."""
    if text is None:
        return "nullptr"
    out = []
    for byte in text.encode("utf-8"):
        char = chr(byte)
        if char == '"' or char == "\\":
            out.append("\\" + char)
        elif 0x20 <= byte < 0x7F and char != "?":
            out.append(char)
        else:
            out.append(f"\\{byte:03o}")
    return '"' + "".join(out) + '"'


def render(data: dict) -> str:
    lines = [
        "// SPDX-License-Identifier: GPL-3.0-or-later",
        "//",
        "// Generated by scripts/crypto_vectors.py from the Python helpers of the Caesar and RSA",
        "// blocks (interfaces, branch feat/steami-functional-blocks): do not edit.",
        "//",
        "// An expected text of nullptr is a case where the helper raises ValueError.",
        "",
        "#pragma once",
        "",
        "#include <stddef.h>",
        "#include <stdint.h>",
        "",
        "namespace crypto_vectors {",
        "",
        "struct CaesarCase {",
        "    const char* name;",
        "    const char* text;",
        "    int shift;",
        "    bool encrypt;",
        "    const char* expected;",
        "};",
        "",
        "struct RsaKeyCase {",
        "    uint8_t bits;",
        "    uint64_t p;",
        "    uint64_t q;",
        "    uint64_t n;",
        "    uint64_t e;",
        "    uint64_t d;",
        "};",
        "",
        "struct RsaCipherCase {",
        "    const char* name;",
        "    size_t key;",
        "    const char* message;",
        "    const char* expected;",
        "};",
        "",
        "struct RsaDecipherCase {",
        "    const char* name;",
        "    size_t key;",
        "    const char* cipher;",
        "    const char* expected;",
        "};",
        "",
        "// clang-format off",
        "const CaesarCase CAESAR_CASES[] = {",
    ]
    for c in data["caesar"]:
        lines.append(
            f"    {{{c_string(c['name'])}, {c_string(c['text'])}, {c['shift']}, "
            f"{'true' if c['encrypt'] else 'false'}, {c_string(c['expected'])}}},"
        )
    lines += ["};", "", "const RsaKeyCase RSA_KEYS[] = {"]
    for k in data["keys"]:
        lines.append(
            f"    {{{k['bits']}, {k['p']}ULL, {k['q']}ULL, {k['n']}ULL, {k['e']}ULL, {k['d']}ULL}},"
        )
    lines += ["};", "", "const RsaCipherCase RSA_CIPHER_CASES[] = {"]
    for c in data["cipher"]:
        lines.append(
            f"    {{{c_string(c['name'])}, {c['key']}, {c_string(c['message'])}, "
            f"{c_string(c['expected'])}}},"
        )
    lines += ["};", "", "const RsaDecipherCase RSA_DECIPHER_CASES[] = {"]
    for c in data["decipher"]:
        lines.append(
            f"    {{{c_string(c['name'])}, {c['key']}, {c_string(c['cipher'])}, "
            f"{c_string(c['expected'])}}},"
        )
    lines += [
        "};",
        "// clang-format on",
        "",
        "constexpr size_t CAESAR_CASE_COUNT = sizeof(CAESAR_CASES) / sizeof(CAESAR_CASES[0]);",
        "constexpr size_t RSA_KEY_COUNT = sizeof(RSA_KEYS) / sizeof(RSA_KEYS[0]);",
        "constexpr size_t RSA_CIPHER_CASE_COUNT = "
        "sizeof(RSA_CIPHER_CASES) / sizeof(RSA_CIPHER_CASES[0]);",
        "constexpr size_t RSA_DECIPHER_CASE_COUNT =",
        "    sizeof(RSA_DECIPHER_CASES) / sizeof(RSA_DECIPHER_CASES[0]);",
        "",
        "}  // namespace crypto_vectors",
        "",
    ]
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--check", action="store_true", help="exit 1 if the header is stale")
    parser.add_argument("--target", type=Path, default=TARGET)
    args = parser.parse_args(argv)
    text = render(build())
    if args.check:
        if not args.target.is_file() or args.target.read_text(encoding="utf-8") != text:
            print(f"{args.target} is stale: run scripts/crypto_vectors.py", file=sys.stderr)
            return 1
        return 0
    args.target.parent.mkdir(parents=True, exist_ok=True)
    args.target.write_text(text, encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
