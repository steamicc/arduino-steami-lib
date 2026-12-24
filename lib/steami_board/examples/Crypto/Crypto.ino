// SPDX-License-Identifier: GPL-3.0-or-later
//
// STeaMi Board - the Caesar and RSA blocks of the kit's block editor, as
// functions (115200 baud).
//
// Works on every release (V1a, V1b and V1c); it needs no radio. The sketch
// encrypts a sentence with a Caesar shift of 3 and decrypts it, generates an
// 8-bit RSA key pair, encrypts "saucisse" with the public key and decrypts it
// with the private one. Everything is printed on the serial monitor, and the
// screen shows it page by page: press A to go to the next page. The lines are
// packed to fit the panel of the board (V1a/V1b 128 px, V1c 240 px), so a long
// cipher takes several pages.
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

SteamiScreen screen;
SteamiButtons buttons;

// The screen is laid out at run time: a page is a title and three lines at most, and a line
// holds at most `budget` characters, a little more than half the width of the panel, which is
// what the bottom lines of the round screen allow (9 on the 128 px screen, 16 on the 240 px
// one). A text is cut into words, or into numbers for a cipher, and the words are packed into
// the lines: nothing is cut by the screen, whatever the release.
const int LINES = 3;
const int MAX_PAGES = 12;

struct Page {
    String title;
    String line[LINES];
    int lines = 0;
};

Page pages[MAX_PAGES];
int pageCount = 0;
int page = 0;
uint8_t budget = 9;
bool ok = false;

// Adds the words of text, packed in lines of `budget` characters at most, on as many pages as it
// takes, all under `title`. A word longer than the budget (which does not happen with the texts
// of this sketch) is reported on the serial monitor.
void addText(const char* title, const String& text) {
    String current;
    Page* p = nullptr;
    int start = 0;
    while (start <= static_cast<int>(text.length())) {
        int end = text.indexOf(' ', start);
        if (end < 0) {
            end = text.length();
        }
        String word = text.substring(start, end);
        start = end + 1;
        if (word.length() == 0) {
            continue;
        }
        if (word.length() > budget) {
            Serial.print("A line is too long for the screen: ");
            Serial.println(word);
        }
        if (current.length() > 0 && current.length() + 1 + word.length() <= budget) {
            current += " " + word;
            continue;
        }
        if (current.length() > 0) {
            p->line[p->lines++] = current;
        }
        if (p == nullptr || p->lines == LINES) {
            if (pageCount == MAX_PAGES) {
                Serial.println("Too many pages: the end is on the serial monitor only.");
                return;
            }
            p = &pages[pageCount++];
            p->title = title;
        }
        current = word;
    }
    if (current.length() > 0 && p != nullptr) {
        p->line[p->lines++] = current;
    }
}

String keyLine(const char* name, uint64_t number) {
    return String(name) + " = " + String(static_cast<unsigned long>(number));
}

void draw() {
    screen.clear();
    if (!ok) {
        screen.title("Crypto");
        screen.subtitle("Failed", "see the serial");
    } else {
        const Page& p = pages[page];
        screen.title(p.title.c_str());
        screen.subtitle(p.line[0].c_str(), p.lines > 1 ? p.line[1].c_str() : nullptr,
                        p.lines > 2 ? p.line[2].c_str() : nullptr);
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
    // The widest line is a little more than half the panel; never more than the panel itself.
    budget = static_cast<uint8_t>(screen.maxChars() * 9 / 16);
    if (budget == 0) {
        budget = 9;  // no screen: the pages are laid out all the same, for the serial monitor
    }

    String caesarCipher = steamiCaesar(SENTENCE, SHIFT, true);
    String caesarClear = steamiCaesar(caesarCipher, SHIFT, false);
    Serial.print("Caesar, shift ");
    Serial.print(SHIFT);
    Serial.print(": ");
    Serial.print(SENTENCE);
    Serial.print(" -> ");
    Serial.print(caesarCipher);
    Serial.print(" -> ");
    Serial.println(caesarClear);
    addText("Caesar clear", SENTENCE);
    addText("Caesar +3", caesarCipher);
    addText("Caesar back", caesarClear);

    uint64_t pub[2];
    uint64_t priv[2];
    if (!steamiRsaGenerateKeys(KEY_BITS, pub, priv)) {
        Serial.println("No RSA keys");
        draw();
        return;
    }
    Serial.print("RSA public key (n, e): (");
    Serial.print(static_cast<unsigned long>(pub[0]));
    Serial.print(", ");
    Serial.print(static_cast<unsigned long>(pub[1]));
    Serial.println(")");
    Serial.print("RSA private key (n, d): (");
    Serial.print(static_cast<unsigned long>(priv[0]));
    Serial.print(", ");
    Serial.print(static_cast<unsigned long>(priv[1]));
    Serial.println(")");

    // One line per number of the keys (n = 12345): a key has 5 digits at most with 8-bit primes.
    pages[pageCount].title = "RSA keys";
    pages[pageCount].line[0] = keyLine("n", pub[0]);
    pages[pageCount].line[1] = keyLine("e", pub[1]);
    pages[pageCount].line[2] = keyLine("d", priv[1]);
    pages[pageCount].lines = LINES;
    for (int i = 0; i < LINES; i++) {
        if (pages[pageCount].line[i].length() > budget) {
            Serial.print("A line is too long for the screen: ");
            Serial.println(pages[pageCount].line[i]);
        }
    }
    pageCount++;

    String rsaCipher = steamiRsaCipher(WORD, pub);
    String rsaClear = steamiRsaDecipher(rsaCipher, priv);
    Serial.print(WORD);
    Serial.print(" -> ");
    Serial.print(rsaCipher);
    Serial.print(" -> ");
    Serial.println(rsaClear);
    addText("RSA clear", WORD);
    addText("RSA cipher", rsaCipher);
    addText("RSA back", rsaClear);

    // An empty String means an error: the key does not fit the message.
    ok = caesarClear == SENTENCE && rsaClear == WORD;
    Serial.println(ok ? "Both round trips are exact." : "A round trip failed.");
    draw();
}

void loop() {
    if (ok && buttons.wasPressed(SteamiButton::A)) {
        page = (page + 1) % pageCount;
        draw();
    }
    delay(20);
}
