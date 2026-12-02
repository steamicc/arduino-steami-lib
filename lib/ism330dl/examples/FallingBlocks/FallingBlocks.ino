// SPDX-License-Identifier: GPL-3.0-or-later
//
// ISM330DL - Falling Blocks, a generic falling-block puzzle played by tilting the board.
//
// Pieces made of four squares fall into a grid of COLS x ROWS cells. Tilt the board left or right
// to move the piece, shake it (or press B) to turn it, press A to drop it at once. A complete row
// is cleared and adds to the score; every 10 rows the level goes up and the pieces fall faster.
// A dim copy of the piece shows where it will land, and the panel on the right gives the score
// (SCR), the level (LVL), the cleared rows (LNS) and the next piece (NXT). When a new piece has no
// room at the top, the game is over: B starts a new one.
//
// The same sketch runs on every release: V1a/V1b have a 128 px screen with 16 grey levels, V1c a
// 240 px colour screen. The layout is given in 128 px units and scaled with screen.u(), as the
// MicroPython twin falling_blocks.py does. The acceleration comes from the SteamiISM330DL driver,
// the drawing from SteamiScreen, the buttons from digitalRead(A_BUTTON) and digitalRead(B_BUTTON).
//
// Axes: with the screen up, the accelerometer reads y > 0 when the right edge goes down (the
// convention of SteamiISM330DL::orientation()); the piece moves towards the lower edge.
//
// screen.begin() comes first in setup(): the V1c frame buffer is 115 200 bytes in one block, and
// it is easiest to get while the heap is still empty.
//
// If the ISM330DL does not answer, the screen says so and the sketch stops.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiISM330DL.h>
#include <SteamiScreen.h>

// --- Settings -------------------------------------------------------------------------------

constexpr int8_t COLS = 10;
constexpr int8_t ROWS = 20;
constexpr int32_t CELL_128 = 5;              // cell size in 128 px units: 5 px on 128, 9 px on 240
constexpr int32_t GRID_X_128 = 25;           // top-left corner of the grid, in 128 px units
constexpr int32_t GRID_Y_128 = 14;           // (centred for the round screen)
constexpr float TILT_THRESHOLD_G = 0.35F;    // tilt needed to move the piece, in g
constexpr float SHAKE_THRESHOLD_G = 1.8F;    // acceleration of a shake, in g
constexpr uint32_t MOVE_DELAY_MS = 180;      // time between two side moves
constexpr uint32_t SHAKE_COOLDOWN_MS = 400;  // time between two turns
constexpr uint32_t FALL_START_MS = 600;      // time between two steps down at level 1
constexpr uint32_t FALL_STEP_MS = 50;        // the step gets this much shorter at each level
constexpr uint32_t FALL_MIN_MS = 100;        // the shortest step
constexpr uint32_t LOOP_MS = 30;             // pause between two frames

// --------------------------------------------------------------------------------------------

// Colours (RGB, shown as grey levels on the 128 px screen).
constexpr SteamiRgb COL_BG = STEAMI_BLACK;
constexpr SteamiRgb COL_BORDER = STEAMI_GRAY;
constexpr SteamiRgb COL_TEXT = STEAMI_WHITE;
constexpr SteamiRgb COL_VALUE = STEAMI_LIGHT;
constexpr SteamiRgb COL_GHOST = STEAMI_GRID_DARK;  // grey level 3 of 15

// Piece colours, in PIECES order (bar, square, bump, right step, left step, left hook, right hook),
// after an unused 0 (an empty cell). They are all entries of the 16-colour V1c palette, so the
// MicroPython twin shows the same colours; on the 128 px screen they are the grey levels 10, 12,
// 14, 8, 6, 15 and 9.
constexpr SteamiRgb ORANGE(255, 165, 0);
constexpr SteamiRgb MAGENTA(255, 85, 255);
const SteamiRgb PIECE_COLORS[] = {STEAMI_BLACK, ORANGE,      STEAMI_GREEN, STEAMI_YELLOW,
                                  STEAMI_RED,   STEAMI_BLUE, STEAMI_WHITE, MAGENTA};

// Pieces of four squares. Each rotation lists the (row, col) of its four squares; a piece has 1,
// 2 or 4 rotations.
constexpr uint8_t PIECE_COUNT = 7;
constexpr uint8_t MAX_ROTATIONS = 4;
constexpr uint8_t ROTATIONS[PIECE_COUNT] = {2, 1, 4, 2, 2, 4, 4};
constexpr int8_t PIECES[PIECE_COUNT][MAX_ROTATIONS][4][2] = {
    // Bar: four squares in a line.
    {{{0, 0}, {0, 1}, {0, 2}, {0, 3}}, {{0, 0}, {1, 0}, {2, 0}, {3, 0}}},
    // Square: two by two.
    {{{0, 0}, {0, 1}, {1, 0}, {1, 1}}},
    // Bump: three in a line, one on the middle.
    {{{0, 1}, {1, 0}, {1, 1}, {1, 2}},
     {{0, 0}, {1, 0}, {2, 0}, {1, 1}},
     {{1, 0}, {1, 1}, {1, 2}, {0, 1}},
     {{0, 1}, {1, 1}, {2, 1}, {1, 0}}},
    // Right step: two and two, the top pair shifted right.
    {{{0, 1}, {0, 2}, {1, 0}, {1, 1}}, {{0, 0}, {1, 0}, {1, 1}, {2, 1}}},
    // Left step: two and two, the top pair shifted left.
    {{{0, 0}, {0, 1}, {1, 1}, {1, 2}}, {{0, 1}, {1, 0}, {1, 1}, {2, 0}}},
    // Left hook: three in a line, one above the left end.
    {{{0, 0}, {1, 0}, {1, 1}, {1, 2}},
     {{0, 0}, {0, 1}, {1, 0}, {2, 0}},
     {{1, 0}, {1, 1}, {1, 2}, {0, 2}},
     {{0, 1}, {1, 1}, {2, 0}, {2, 1}}},
    // Right hook: three in a line, one above the right end.
    {{{0, 2}, {1, 0}, {1, 1}, {1, 2}},
     {{0, 0}, {1, 0}, {2, 0}, {2, 1}},
     {{1, 0}, {1, 1}, {1, 2}, {0, 0}},
     {{0, 0}, {0, 1}, {1, 1}, {2, 1}}},
};

// Points for 0 to 4 rows cleared at once, multiplied by the level.
constexpr uint16_t ROW_POINTS[5] = {0, 100, 300, 500, 800};

SteamiScreen screen;
SteamiISM330DL imu(Steami.wire());  // the board's internal I2C bus

// Layout in real pixels, from layout().
int16_t cellPx = 0;
int16_t gridX = 0;
int16_t gridY = 0;

// --- Game state -----------------------------------------------------------------------------

uint8_t grid[ROWS][COLS];  // 0: empty, else the index of the colour in PIECE_COLORS
uint32_t score = 0;
uint32_t level = 1;
uint32_t linesCleared = 0;
bool gameOver = false;

uint8_t pieceType = 0;
uint8_t pieceRot = 0;
int8_t pieceRow = 0;
int8_t pieceCol = 0;
uint8_t nextType = 0;

uint32_t lastFallMs = 0;
uint32_t lastMoveMs = 0;
uint32_t lastShakeMs = 0;
uint32_t fallIntervalMs = FALL_START_MS;

// --- Pieces ---------------------------------------------------------------------------------

// The square i (0 to 3) of piece `type` in rotation `rot`, at (row, col) of the grid.
int8_t cellRow(uint8_t type, uint8_t rot, uint8_t i, int8_t row) {
    return row + PIECES[type][rot % ROTATIONS[type]][i][0];
}

int8_t cellCol(uint8_t type, uint8_t rot, uint8_t i, int8_t col) {
    return col + PIECES[type][rot % ROTATIONS[type]][i][1];
}

bool inGrid(int8_t r, int8_t c) {
    return r >= 0 && r < ROWS && c >= 0 && c < COLS;
}

// True when the current piece fits at (row, col) in rotation rot: inside the grid, on empty cells.
bool validPos(int8_t row, int8_t col, uint8_t rot) {
    for (uint8_t i = 0; i < 4; i++) {
        const int8_t r = cellRow(pieceType, rot, i, row);
        const int8_t c = cellCol(pieceType, rot, i, col);
        if (!inGrid(r, c) || grid[r][c] != 0) {
            return false;
        }
    }
    return true;
}

void newPiece() {
    pieceType = nextType;
    nextType = random(PIECE_COUNT);
    pieceRot = 0;
    pieceRow = 0;
    pieceCol = COLS / 2 - 2;
    if (!validPos(pieceRow, pieceCol, pieceRot)) {
        gameOver = true;
    }
}

// Writes the current piece into the grid, clears the full rows and updates the score.
void lockPiece() {
    for (uint8_t i = 0; i < 4; i++) {
        const int8_t r = cellRow(pieceType, pieceRot, i, pieceRow);
        const int8_t c = cellCol(pieceType, pieceRot, i, pieceCol);
        if (inGrid(r, c)) {
            grid[r][c] = pieceType + 1;
        }
    }

    // Clear the full rows: the rows above each one move down by one.
    uint8_t cleared = 0;
    for (int8_t r = 0; r < ROWS; r++) {
        bool full = true;
        for (int8_t c = 0; c < COLS && full; c++) {
            full = grid[r][c] != 0;
        }
        if (!full) {
            continue;
        }
        for (int8_t above = r; above > 0; above--) {
            memcpy(grid[above], grid[above - 1], COLS);
        }
        memset(grid[0], 0, COLS);
        cleared++;
    }

    linesCleared += cleared;
    score += static_cast<uint32_t>(ROW_POINTS[cleared]) * level;
    level = linesCleared / 10 + 1;
    const uint32_t faster = (level - 1) * FALL_STEP_MS;
    fallIntervalMs = faster + FALL_MIN_MS < FALL_START_MS ? FALL_START_MS - faster : FALL_MIN_MS;
}

// The row where the current piece would land if dropped now.
int8_t ghostRow() {
    int8_t r = pieceRow;
    while (validPos(r + 1, pieceCol, pieceRot)) {
        r++;
    }
    return r;
}

void rotatePiece() {
    const uint8_t newRot = (pieceRot + 1) % ROTATIONS[pieceType];
    if (validPos(pieceRow, pieceCol, newRot)) {
        pieceRot = newRot;
    }
}

// --- Drawing --------------------------------------------------------------------------------

void layout() {
    cellPx = screen.u(CELL_128);
    gridX = screen.u(GRID_X_128);
    gridY = screen.u(GRID_Y_128);
}

void drawCell(int8_t row, int8_t col, SteamiRgb c) {
    screen.rect(gridX + col * cellPx, gridY + row * cellPx, cellPx - 1, cellPx - 1, c, true);
}

// The squares of the current piece at `row`, in c.
void drawPiece(int8_t row, SteamiRgb c) {
    for (uint8_t i = 0; i < 4; i++) {
        const int8_t r = cellRow(pieceType, pieceRot, i, row);
        const int8_t cc = cellCol(pieceType, pieceRot, i, pieceCol);
        if (inGrid(r, cc)) {
            drawCell(r, cc, c);
        }
    }
}

// s centred across the screen, its top at y128 in 128 px units.
void drawTextCentered(const char* s, int32_t y128, SteamiRgb c) {
    int16_t x = screen.width() / 2 - screen.textWidth(s) / 2;
    if (x < 0) {
        x = 0;
    }
    screen.text(s, x, screen.u(y128), c);
}

// A label, and its value 10 units below, at off128 units under y. Each position is scaled once
// from its total in 128 px units, as in the MicroPython twin (u(25) + u(10) can differ from u(35)).
void drawLabelValue(const char* label, uint32_t value, int16_t x, int16_t y, int32_t off128) {
    char text[12];
    snprintf(text, sizeof(text), "%lu", static_cast<unsigned long>(value));
    text[5] = '\0';  // at most 5 digits fit beside the grid
    screen.text(label, x, y + screen.u(off128), COL_TEXT);
    screen.text(text, x, y + screen.u(off128 + 10), COL_VALUE);
}

void drawGame() {
    screen.clear(COL_BG);

    // Grid border.
    screen.rect(gridX - 1, gridY - 1, COLS * cellPx + 2, ROWS * cellPx + 2, COL_BORDER);

    // Locked cells.
    for (int8_t r = 0; r < ROWS; r++) {
        for (int8_t c = 0; c < COLS; c++) {
            if (grid[r][c] != 0) {
                drawCell(r, c, PIECE_COLORS[grid[r][c]]);
            }
        }
    }

    // Where the piece will land, then the piece.
    const int8_t landing = ghostRow();
    if (landing != pieceRow) {
        drawPiece(landing, COL_GHOST);
    }
    drawPiece(pieceRow, PIECE_COLORS[pieceType + 1]);

    // Info panel on the right (offsets in 128 px units).
    const int16_t px = gridX + COLS * cellPx + screen.u(4);
    const int16_t py = gridY;
    drawLabelValue("SCR", score, px, py, 0);
    drawLabelValue("LVL", level, px, py, 25);
    drawLabelValue("LNS", linesCleared, px, py, 50);

    // Next piece, with smaller squares.
    screen.text("NXT", px, py + screen.u(75), COL_TEXT);
    for (uint8_t i = 0; i < 4; i++) {
        const int16_t nx = px + cellCol(nextType, 0, i, 0) * (cellPx - 1);
        const int16_t ny = py + screen.u(85) + cellRow(nextType, 0, i, 0) * (cellPx - 1);
        screen.rect(nx, ny, cellPx - 2, cellPx - 2, PIECE_COLORS[nextType + 1], true);
    }

    screen.show();  // one frame at a time: no flicker
}

void drawStart() {
    screen.clear();
    drawTextCentered("FALLING BLOCKS", 22, STEAMI_WHITE);
    drawTextCentered("Tilt=move", 45, STEAMI_LIGHT);
    drawTextCentered("Shake=rot", 57, STEAMI_LIGHT);
    drawTextCentered("B=rot", 69, STEAMI_LIGHT);
    drawTextCentered("A=drop", 81, STEAMI_LIGHT);
    drawTextCentered("A to start", 102, STEAMI_DARK);
    screen.show();
}

void drawGameOver() {
    char line[16];
    snprintf(line, sizeof(line), "SCR:%lu", static_cast<unsigned long>(score));

    screen.clear();
    drawTextCentered("GAME", 45, STEAMI_WHITE);
    drawTextCentered("OVER", 57, STEAMI_WHITE);
    drawTextCentered(line, 75, STEAMI_LIGHT);
    drawTextCentered("B=restart", 95, STEAMI_DARK);
    screen.show();
}

void stopWithError(const char* message) {
    Serial.println(message);
    screen.clear();
    screen.title("Falling Blocks");
    screen.subtitle("ISM330DL", "not detected", STEAMI_RED);
    screen.show();
    while (true) {
        delay(1000);
    }
}

// --- Game -----------------------------------------------------------------------------------

bool pressed(uint8_t pin) {
    return digitalRead(pin) == LOW;
}

// Waits until the button is pressed, then a little more so the press does not count twice.
void waitForPress(uint8_t pin) {
    while (!pressed(pin)) {
        delay(50);
    }
    delay(200);
}

void resetGame() {
    memset(grid, 0, sizeof(grid));
    score = 0;
    level = 1;
    linesCleared = 0;
    gameOver = false;
    fallIntervalMs = FALL_START_MS;
    nextType = random(PIECE_COUNT);
    newPiece();
    lastFallMs = millis();
    lastMoveMs = millis();
    lastShakeMs = millis();
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for a connected monitor — on the STeaMi USB CDC
        // !Serial stays true until the host enumerates.
    }

    screen.begin();  // first: see the frame buffer note above
    layout();

    pinMode(A_BUTTON, INPUT_PULLUP);
    pinMode(B_BUTTON, INPUT_PULLUP);

    if (!imu.begin()) {
        stopWithError("ISM330DL not detected.");
    }

    drawStart();
    waitForPress(A_BUTTON);
    randomSeed(micros());  // the moment of the press differs at each game: other pieces

    resetGame();
}

void loop() {
    const uint32_t now = millis();

    if (gameOver) {
        drawGameOver();
        waitForPress(B_BUTTON);
        resetGame();
        return;
    }

    SteamiISM330DL::Vector3 a{};
    if (imu.accelerationG(a)) {
        // Shake: turn the piece.
        const float magnitude = sqrtf(a.x * a.x + a.y * a.y + a.z * a.z);
        if (magnitude > SHAKE_THRESHOLD_G && now - lastShakeMs > SHAKE_COOLDOWN_MS) {
            rotatePiece();
            lastShakeMs = now;
        }

        // Tilt: move the piece towards the lower edge.
        if (now - lastMoveMs > MOVE_DELAY_MS) {
            if (a.y > TILT_THRESHOLD_G) {
                if (validPos(pieceRow, pieceCol + 1, pieceRot)) {
                    pieceCol++;
                }
                lastMoveMs = now;
            } else if (a.y < -TILT_THRESHOLD_G) {
                if (validPos(pieceRow, pieceCol - 1, pieceRot)) {
                    pieceCol--;
                }
                lastMoveMs = now;
            }
        }
    }

    // A: drop the piece at once.
    if (pressed(A_BUTTON)) {
        pieceRow = ghostRow();
        lockPiece();
        newPiece();
        lastFallMs = now;
        delay(150);
    }

    // B: turn the piece.
    if (pressed(B_BUTTON) && now - lastShakeMs > SHAKE_COOLDOWN_MS) {
        rotatePiece();
        lastShakeMs = now;
        delay(150);
    }

    // The piece falls by one row, or locks when it cannot.
    if (now - lastFallMs > fallIntervalMs) {
        if (validPos(pieceRow + 1, pieceCol, pieceRot)) {
            pieceRow++;
        } else {
            lockPiece();
            newPiece();
        }
        lastFallMs = now;
    }

    drawGame();
    delay(LOOP_MS);
}
