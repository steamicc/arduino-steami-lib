// SPDX-License-Identifier: GPL-3.0-or-later
//
// BQ27441 — a battery Tamagotchi: a creature that ages with the real
// battery charge and asks, now and then, to be fed or played with.
//
// Each round, the creature idles for a second, then says what it needs
// ("I'm bored" or "I'm hungry") with a sad or hungry sprite and a sound.
// Pick the answer in the menu with the D-PAD within 5 seconds: the right
// one ("play" when bored, "food" when hungry) shows a happy sprite and
// plays the success sound; a wrong or missed answer shows an angry sprite
// and plays the fail sound.
//
// The creature has three growth stages, and grows as the battery drains:
// 70 % or more, from 40 % to under 70 %, under 40 %. At the start of a
// round, the evolution melody plays each time the stage changes, also when
// it goes back down because the battery charges. When the battery drops
// below 10 %, the evolution melody plays one last time and the game is
// over.
//
// Controls:
//     UP / DOWN  -> move in the action menu
//     LEFT       -> confirm the selection
//
// The same sketch runs on every release: V1a/V1b have a 128 px screen with
// 16 grey levels, V1c a 240 px colour screen. The layout is given in
// 128 px units and scaled to the panel by units(); each sprite pixel is a
// square of scale * pixelFactor() px (1 on 128 px, 2 on 240 px).
//
// screen.begin() comes first in setup(): the V1c frame buffer is 115 200
// bytes in one block, and it is easiest to get while the heap is still
// empty. The BQ27441 and the MCP23009E (D-PAD) sit on the STeaMi internal
// I2C bus; both drivers use the board's bus, Steami.wire().
//
// If the BQ27441 does not answer, the screen and the serial monitor
// (115200 baud) say so and the sketch stops.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBQ27441.h>
#include <SteamiBoard.h>
#include <SteamiMCP23009E.h>
#include <SteamiScreen.h>
#include <string.h>

SteamiScreen screen;
SteamiBQ27441 fuelGauge(Steami.wire());  // the board's internal I2C bus
// No interrupt pin: INT_EXPANDER (PB0) shares EXTI line 0 with MENU_BUTTON (PA0).
SteamiMCP23009E expander(Steami.wire(), RST_EXPANDER, MCP23009_I2C_ADDR);

// SPEAKER is exported by the STeaMi variant.
constexpr int BUZZER_PIN = SPEAKER;

// --- Game settings ---

constexpr uint32_t IDLE_DISPLAY_MS = 1000;
constexpr uint32_t RESPONSE_TIMEOUT_MS = 5000;
constexpr uint32_t RESULT_DISPLAY_MS = 1000;
constexpr uint8_t GAME_OVER_PERCENT = 10;

// Rows, in 128 px units (scaled with units())
constexpr int16_t CHARGE_Y = 10;
constexpr int16_t NEED_Y = 20;
constexpr int16_t SPRITE_Y = 64;  // centre of the creature
constexpr int16_t ITEM_Y = 100;
constexpr int16_t ITEM_SPACING = 14;

// --- D-PAD ---

enum class Button { NONE, UP, DOWN, LEFT, RIGHT };

struct DpadButton {
    uint8_t pin;
    Button button;
};

constexpr DpadButton BUTTONS[] = {
    {MCP23009_BTN_UP, Button::UP},
    {MCP23009_BTN_DOWN, Button::DOWN},
    {MCP23009_BTN_LEFT, Button::LEFT},
    {MCP23009_BTN_RIGHT, Button::RIGHT},
};

// --- Menu and needs ---

enum Action { FOOD, PLAY, ACTION_COUNT };
const char* const ACTION_LABELS[ACTION_COUNT] = {"food", "play"};

enum Need { BORED, HUNGRY, NEED_COUNT };
const char* const NEED_TEXTS[NEED_COUNT] = {"I'm bored", "I'm hungry"};

// --- Sprites: one string per row, '#' for a lit pixel ---

constexpr size_t SPRITE_ROWS = 15;

// One row per line, so that the sprites read as pictures: formatting is off
// until the end of the sprites.
// clang-format off

const char* const SPRITE_BASE[SPRITE_ROWS] = {
    "..##.....##..",
    ".####...####.",
    ".###########.",
    ".##.......##.",
    ".#..#...#..#.",
    "#....###....#",
    "#...........#",
    ".#.........#.",
    "#..#.....#.#.",
    ".##......###.",
    ".#.........#.",
    "..#.......#..",
    "...#.###.#...",
    "...#.#.#.#...",
    "....#...#....",
};

const char* const SPRITE_HUNGRY[SPRITE_ROWS] = {
    "..##.....##..",
    ".####...####.",
    ".###########.",
    ".##.......##.",
    ".#..#...#..#.",
    "#....###....#",
    "#....###....#",
    ".#...###...#.",
    "#..#.....#.#.",
    ".##......###.",
    ".#.........#.",
    "..#.......#..",
    "...#.###.#...",
    "...#.#.#.#...",
    "....#...#....",
};

const char* const SPRITE_SAD[SPRITE_ROWS] = {
    "..##.....##..",
    ".####...####.",
    ".###########.",
    ".##.......##.",
    ".#.##...##.#.",
    "#.....#.....#",
    "#....#.#....#",
    ".#.........#.",
    "#..#.....#.#.",
    ".##......###.",
    ".#.........#.",
    "..#.......#..",
    "...#.###.#...",
    "...#.#.#.#...",
    "....#...#....",
};

const char* const SPRITE_HAPPY[SPRITE_ROWS] = {
    "..##.....##..",
    ".####...####.",
    ".###########.",
    ".##.......##.",
    ".#..#...#..#.",
    "#..#.#.#.#..#",
    "#...........#",
    ".#...###...#.",
    "#..#.....#.#.",
    ".##......###.",
    ".#.........#.",
    "..#.......#..",
    "...#.###.#...",
    "...#.#.#.#...",
    "....#...#....",
};

const char* const SPRITE_ANGRY[SPRITE_ROWS] = {
    "..##.....##..",
    ".####...####.",
    ".###########.",
    ".##.......##.",
    ".#.#.....#.#.",
    "#...#...#...#",
    "#.....#.....#",
    ".#...#.#...#.",
    "#..#.....#.#.",
    ".##......###.",
    ".#.........#.",
    "..#.......#..",
    "...#.###.#...",
    "...#.#.#.#...",
    "....#...#....",
};

const char* const SPRITE_DEAD[SPRITE_ROWS] = {
    "......######.....",
    "....##......##...",
    "...#..........#..",
    "..#............#.",
    "..#........#.#.#.",
    ".#..##.....#.#..#",
    ".#.#..#.........#",
    ".#.#......#.#.#.#",
    "#...#.....#####.#",
    "#.........#####.#",
    "#........#####.#.",
    ".#.......#.#.#.#.",
    "..###.........#..",
    ".....##....###...",
    ".......####......",
};
// clang-format on

// --- Sounds: frequency (Hz) and duration (ms) of each note ---

struct Note {
    uint16_t frequencyHz;
    uint16_t durationMs;
};

constexpr Note SOUND_START[] = {{523, 120}, {659, 120}, {784, 120}, {1047, 400}};
constexpr Note SOUND_HUNGRY[] = {{400, 150}, {350, 150}, {300, 300}};
constexpr Note SOUND_BORED[] = {{500, 120}, {650, 120}, {800, 200}};
constexpr Note SOUND_SUCCESS[] = {{600, 100}, {800, 100}, {1000, 200}};
constexpr Note SOUND_EVOLUTION[] = {{600, 120}, {750, 120}, {900, 120}, {1100, 150}, {1300, 300}};
constexpr Note SOUND_FAIL[] = {{500, 150}, {400, 150}, {300, 400}};

constexpr uint32_t NOTE_GAP_MS = 30;

// --- Game state ---

uint8_t previousStage = 0;

// --- Helpers ---

// A length in 128 px units on this panel: v * width() / 128.
int16_t units(int16_t v128) {
    return (int32_t)v128 * screen.width() / 128;
}

// The size of one screen pixel of the 128 px layout: 1 on 128 px, 2 on 240 px.
int16_t pixelFactor() {
    const int16_t factor = (screen.width() + 64) / 128;
    return factor < 1 ? 1 : factor;
}

// Configure all D-PAD buttons as inputs with pull-ups.
void setupButtons() {
    for (const DpadButton& b : BUTTONS) {
        expander.setup(b.pin, MCP23009_DIR_INPUT, MCP23009_PULLUP);
    }
}

// Poll the D-PAD once: the pressed button, returned once released, or
// Button::NONE when no button is down.
Button pollButton() {
    for (const DpadButton& b : BUTTONS) {
        if (expander.getLevel(b.pin) == MCP23009_LOGIC_LOW) {
            while (expander.getLevel(b.pin) == MCP23009_LOGIC_LOW) {
                delay(20);
            }
            return b.button;
        }
    }
    return Button::NONE;
}

// Draw a pixel-art sprite centred on the screen, its centre at row cy (in
// pixels). Each sprite pixel is a square of scale * pixelFactor() px.
void drawCharacter(int16_t cy, uint8_t scale, const char* const sprite[SPRITE_ROWS]) {
    const int16_t block = scale * pixelFactor();
    const int16_t columns = strlen(sprite[0]);
    const int16_t x0 = screen.width() / 2 - columns * block / 2;
    const int16_t y0 = cy - (int16_t)SPRITE_ROWS * block / 2;
    for (size_t y = 0; y < SPRITE_ROWS; y++) {
        for (int16_t x = 0; x < columns; x++) {
            if (sprite[y][x] == '#') {
                screen.rect(x0 + x * block, y0 + y * block, block, block, STEAMI_WHITE, true);
            }
        }
    }
}

// Draw text centred horizontally, its top at row y (128 px units).
void textCentered(const char* text, int16_t y) {
    screen.text(text, screen.width() / 2 - screen.textWidth(text) / 2, units(y));
}

// The creature's growth stage for a battery charge: 1, 2 or 3. The stage
// is also the sprite scale: the creature grows as the battery drains.
uint8_t stageScale(uint8_t charge) {
    if (charge >= 70) {
        return 1;
    }
    if (charge >= 40) {
        return 2;
    }
    return 3;
}

// Render one game frame: sprite, need text, charge and action menu.
void createScreen(int selectedIndex, const char* need, const char* const sprite[SPRITE_ROWS],
                  uint8_t charge) {
    screen.clear();
    textCentered(need, NEED_Y);
    char chargeText[4];
    snprintf(chargeText, sizeof(chargeText), "%u", (unsigned)charge);
    textCentered(chargeText, CHARGE_Y);

    drawCharacter(units(SPRITE_Y), stageScale(charge), sprite);

    for (int index = 0; index < ACTION_COUNT; index++) {
        char item[8];
        snprintf(item, sizeof(item), "%c%s", index == selectedIndex ? '>' : ' ',
                 ACTION_LABELS[index]);
        textCentered(item, ITEM_Y + index * ITEM_SPACING);
    }

    screen.show();
}

// Display the game-over screen.
void createGameOverScreen() {
    screen.clear();
    textCentered("Game Over", NEED_Y);
    drawCharacter(units(SPRITE_Y), 3, SPRITE_DEAD);
    screen.show();
}

// Check if the selected action matches the current need.
bool actionCheck(int selectedIndex, Need need) {
    return (need == BORED && selectedIndex == PLAY) || (need == HUNGRY && selectedIndex == FOOD);
}

// Play a short melody, with a short silence after each note.
template <size_t N>
void soundEffect(const Note (&melody)[N]) {
    for (const Note& note : melody) {
        tone(BUZZER_PIN, note.frequencyHz);
        delay(note.durationMs);
        noTone(BUZZER_PIN);
        delay(NOTE_GAP_MS);
    }
}

// --- Main game ---

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for the host USB CDC to enumerate so the
        // "not detected" diagnostic below isn't silently dropped.
    }
    screen.begin();

    if (!fuelGauge.begin()) {
        Serial.println("BQ27441 not detected — check wiring.");
        screen.clear();
        screen.title("Tamagotchi");
        screen.text("No gauge", SteamiAt::CENTER, STEAMI_RED);
        screen.show();
        while (true) {
            delay(1000);
        }
    }

    expander.begin();
    setupButtons();
    pinMode(BUZZER_PIN, OUTPUT);
    randomSeed(analogRead(0));

    Serial.println("Tamagotchi — UP/DOWN to choose, LEFT to confirm.");
    soundEffect(SOUND_START);
    previousStage = stageScale(fuelGauge.stateOfCharge());
}

// One round of the game.
void loop() {
    int selectedIndex = 0;
    const uint8_t charge = fuelGauge.stateOfCharge();

    // Evolution: the growth stage changed (up as the battery drains, down
    // if it charges)
    const uint8_t stage = stageScale(charge);
    if (stage != previousStage) {
        soundEffect(SOUND_EVOLUTION);
        previousStage = stage;
    }

    // Idle phase
    createScreen(selectedIndex, " ", SPRITE_BASE, charge);
    delay(IDLE_DISPLAY_MS);

    // Need phase
    const Need need = (Need)random(NEED_COUNT);
    const char* const* sprite;
    if (need == BORED) {
        sprite = SPRITE_SAD;
        soundEffect(SOUND_BORED);
    } else {
        sprite = SPRITE_HUNGRY;
        soundEffect(SOUND_HUNGRY);
    }

    createScreen(selectedIndex, NEED_TEXTS[need], sprite, charge);

    // Response phase
    const uint32_t start = millis();
    bool win = false;

    while (millis() - start < RESPONSE_TIMEOUT_MS) {
        const Button button = pollButton();
        if (button == Button::UP) {
            selectedIndex = (selectedIndex + ACTION_COUNT - 1) % ACTION_COUNT;
            createScreen(selectedIndex, NEED_TEXTS[need], sprite, charge);
        } else if (button == Button::DOWN) {
            selectedIndex = (selectedIndex + 1) % ACTION_COUNT;
            createScreen(selectedIndex, NEED_TEXTS[need], sprite, charge);
        } else if (button == Button::LEFT) {
            win = actionCheck(selectedIndex, need);
            break;
        }
        delay(20);
    }

    // Result phase
    if (win) {
        createScreen(selectedIndex, NEED_TEXTS[need], SPRITE_HAPPY, charge);
        soundEffect(SOUND_SUCCESS);
    } else {
        createScreen(selectedIndex, NEED_TEXTS[need], SPRITE_ANGRY, charge);
        soundEffect(SOUND_FAIL);
    }
    delay(RESULT_DISPLAY_MS);

    if (charge < GAME_OVER_PERCENT) {
        soundEffect(SOUND_EVOLUTION);
        createGameOverScreen();
        Serial.print("Game over: the battery is below ");
        Serial.print(GAME_OVER_PERCENT);
        Serial.println(" %.");
        while (true) {
            delay(1000);
        }
    }
}
