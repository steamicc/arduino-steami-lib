// SPDX-License-Identifier: GPL-3.0-or-later
//
// STeaMi Board - the Caesar and RSA blocks of the kit's block editor, as
// functions (115200 baud).
//
// Works on every release (V1a, V1b and V1c); it needs no radio. The sketch
// encrypts a sentence with a Caesar shift of 3 and decrypts it, generates an
// 8-bit RSA key pair, encrypts "saucisse" with the public key and decrypts it
// with the private one. Everything is printed on the serial monitor, and the
// screen shows it page by page: press A to go to the next page.
//
// The functions give exactly what the Python helpers of the blocks give, so a
// board running this code and a board running the blocks read each other's
// messages. The RSA keys are toy keys (two primes of 8 bits): this is for
// learning how it works, not for keeping a secret.
//
// screen.begin() comes first in setup(): the V1c frame buffer is 115 200 bytes
// in one block, and it is easiest to get while the heap is still empty.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiButtons.h>
#include <SteamiScreen.h>

const int SHIFT = 3;
const char* SENTENCE = "Hello STeaMi";
const char* WORD = "saucisse";
const uint8_t KEY_BITS = 8;
const int PAGES = 3;

SteamiScreen screen;
SteamiButtons buttons;
String caesarCipher;
String caesarClear;
String rsaCipher;
String rsaClear;
String publicKey;
String privateKey;
bool ok = false;
int page = 0;

String keyText(const uint64_t key[2]) {
    return "(" + String(static_cast<unsigned long>(key[0])) + ", " +
           String(static_cast<unsigned long>(key[1])) + ")";
}

void draw() {
    screen.clear();
    if (!ok) {
        screen.title("Crypto");
        screen.subtitle("Failed", "see the serial");
    } else if (page == 0) {
        screen.title("Caesar +3");
        screen.subtitle(SENTENCE, caesarCipher.c_str(), caesarClear.c_str());
    } else if (page == 1) {
        screen.title("RSA 8 bits");
        screen.subtitle(("public " + publicKey).c_str(), ("private " + privateKey).c_str());
    } else {
        screen.title(WORD);
        screen.subtitle(rsaCipher.c_str(), rsaClear.c_str());
    }
    screen.show();
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Serial is ready as soon as Serial.begin() returns on the STeaMi.
    }

    screen.begin();
    buttons.begin();

    caesarCipher = steamiCaesar(SENTENCE, SHIFT, true);
    caesarClear = steamiCaesar(caesarCipher, SHIFT, false);
    Serial.print("Caesar, shift ");
    Serial.print(SHIFT);
    Serial.print(": ");
    Serial.print(SENTENCE);
    Serial.print(" -> ");
    Serial.print(caesarCipher);
    Serial.print(" -> ");
    Serial.println(caesarClear);

    uint64_t pub[2];
    uint64_t priv[2];
    if (!steamiRsaGenerateKeys(KEY_BITS, pub, priv)) {
        Serial.println("No RSA keys");
        draw();
        return;
    }
    publicKey = keyText(pub);
    privateKey = keyText(priv);
    Serial.print("RSA public key (n, e): ");
    Serial.println(publicKey);
    Serial.print("RSA private key (n, d): ");
    Serial.println(privateKey);

    rsaCipher = steamiRsaCipher(WORD, pub);
    rsaClear = steamiRsaDecipher(rsaCipher, priv);
    Serial.print(WORD);
    Serial.print(" -> ");
    Serial.print(rsaCipher);
    Serial.print(" -> ");
    Serial.println(rsaClear);

    // An empty String means an error: the key does not fit the message.
    ok = caesarClear == SENTENCE && rsaClear == WORD;
    Serial.println(ok ? "Both round trips are exact." : "A round trip failed.");
    draw();
}

void loop() {
    if (buttons.wasPressed(SteamiButton::A)) {
        page = (page + 1) % PAGES;
        draw();
    }
    delay(20);
}
