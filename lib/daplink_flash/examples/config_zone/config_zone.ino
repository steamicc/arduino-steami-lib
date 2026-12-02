// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * Config zone: test suite for the config zone of the DAPLink chip.
 *
 * WARNING: this sketch is destructive, and it runs again at every
 * start-up. It erases the config zone, where SteamiConfig keeps the board
 * information and the sensor calibration, and leaves test data in it
 * ("STRESS9" at offset 0). Test 5 also erases the user file of the STeaMi
 * USB drive. Save both first if they matter.
 *
 * The config zone is a 1 KB area in the STM32F103 internal flash (gap
 * between bootloader and interface firmware at 0x0800BC00). It survives
 * interface firmware updates and clear flash operations, making it
 * suitable for factory data like board revision and sensor calibration.
 *
 * Commands:
 *   - WRITE_CONFIG (0x30): offset(2) + len(1) + data(N)
 *   - READ_CONFIG  (0x31): offset(2) -> 256 bytes
 *   - CLEAR_CONFIG (0x32): erase the entire 1 KB zone
 *
 * The ten tests send the raw bridge commands (sendCommand(),
 * readResponse()), not clearConfig()/writeConfig()/readConfig(): they
 * test the firmware itself. Each check prints PASS or FAIL, then a summary
 * follows. The suite stops if the bridge stays busy for more than 2 s or
 * an I2C transfer fails; erasing a large user file in test 5 can take
 * longer than that.
 */

#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiDaplinkBridge.h>
#include <SteamiDaplinkFlash.h>

// How long to wait for the bridge: 200 polls, 10 ms apart.
static constexpr uint32_t BUSY_TIMEOUT_MS = 2000;
// READ_CONFIG and READ_SECTOR both answer a 256-byte block.
static constexpr size_t BLOCK_LEN = 256;

SteamiDaplinkBridge bridge(Steami.wire());  // the board's internal I2C bus

static uint8_t block[BLOCK_LEN];
static int passed = 0;
static int failed = 0;
static bool stopped = false;

// Stops the suite: the helpers and checks below do nothing afterwards.
void stop(const char* reason) {
    if (!stopped) {
        Serial.print("Stopped: ");
        Serial.println(reason);
    }
    stopped = true;
}

bool waitBusy() {
    if (stopped) {
        return false;
    }
    if (!bridge.waitReady(BUSY_TIMEOUT_MS)) {
        stop("busy timeout");
        return false;
    }
    return true;
}

bool send(uint8_t cmd, const uint8_t* args = nullptr, size_t argLen = 0) {
    if (!bridge.sendCommand(cmd, args, argLen)) {
        stop("I2C write failed");
        return false;
    }
    return true;
}

uint8_t readError() {
    uint8_t error = 0;
    if (!stopped && !bridge.readError(error)) {
        stop("I2C read failed");
    }
    return error;
}

void check(const char* name, bool condition) {
    if (stopped) {
        return;
    }
    if (condition) {
        passed++;
        Serial.print("  PASS: ");
    } else {
        failed++;
        Serial.print("  FAIL: ");
    }
    Serial.println(name);
}

// Loads the 256 bytes of the zone from `offset` into `block`.
void readConfig(uint16_t offset = 0) {
    memset(block, 0, sizeof(block));
    if (!waitBusy()) {
        return;
    }
    const uint8_t args[2] = {static_cast<uint8_t>(offset >> 8),
                             static_cast<uint8_t>(offset & 0xFF)};
    if (!send(DAPLINK_BRIDGE_CMD_READ_CONFIG, args, sizeof(args))) {
        return;
    }
    delay(100);
    if (bridge.readResponse(block, BLOCK_LEN) != BLOCK_LEN) {
        stop("I2C read failed");
    }
}

void writeConfig(uint16_t offset, const uint8_t* data, size_t length) {
    if (stopped) {
        return;
    }
    if (length > DAPLINK_BRIDGE_MAX_WRITE_CHUNK) {
        stop("data too long (max 28 bytes per frame)");
        return;
    }
    if (!waitBusy()) {
        return;
    }
    // offset(2) + len(1) + data, padded with zeros to a 32-byte frame.
    uint8_t args[DAPLINK_BRIDGE_MAX_ARGS] = {};
    args[0] = static_cast<uint8_t>(offset >> 8);
    args[1] = static_cast<uint8_t>(offset & 0xFF);
    args[2] = static_cast<uint8_t>(length);
    memcpy(&args[3], data, length);
    if (!send(DAPLINK_BRIDGE_CMD_WRITE_CONFIG, args, sizeof(args))) {
        return;
    }
    delay(100);
    waitBusy();
}

void writeConfig(uint16_t offset, const char* text) {
    writeConfig(offset, reinterpret_cast<const uint8_t*>(text), strlen(text));
}

void clearConfig() {
    if (!waitBusy() || !send(DAPLINK_BRIDGE_CMD_CLEAR_CONFIG)) {
        return;
    }
    delay(100);
    waitBusy();
}

void clearFlash() {
    if (!waitBusy() || !send(DAPLINK_FLASH_CMD_CLEAR_FLASH)) {
        return;
    }
    delay(1000);
    waitBusy();
}

// True when block[from, to) holds only 0xFF.
bool allErased(size_t from, size_t to) {
    for (size_t i = from; i < to; ++i) {
        if (block[i] != 0xFF) {
            return false;
        }
    }
    return true;
}

// True when `text` (without its '\0') sits at block[offset].
bool holds(size_t offset, const char* text) {
    return memcmp(&block[offset], text, strlen(text)) == 0;
}

void test1() {
    Serial.println();
    Serial.println("--- Test 1: Clear config ---");
    clearConfig();
    check("no error", readError() == 0);
    readConfig();
    check("all 0xFF", allErased(0, BLOCK_LEN));
}

void test2() {
    Serial.println();
    Serial.println("--- Test 2: Write and read back ---");
    const char config[] = "{\"rev\":3,\"name\":\"STeaMi-01\"}";
    writeConfig(0, config);
    check("no error", readError() == 0);
    readConfig();
    size_t end = BLOCK_LEN;
    for (size_t i = 0; i < BLOCK_LEN; ++i) {
        if (block[i] == 0xFF) {
            end = i;
            break;
        }
    }
    check("content matches", end == strlen(config) && holds(0, config));
}

void test3() {
    Serial.println();
    Serial.println("--- Test 3: Write at offset ---");
    clearConfig();
    writeConfig(100, "HELLO");
    readConfig();
    check("offset 0-99 is 0xFF", allErased(0, 100));
    check("offset 100-104 is HELLO", holds(100, "HELLO"));
    check("offset 105 is 0xFF", block[105] == 0xFF);
}

void test4() {
    Serial.println();
    Serial.println("--- Test 4: Write preserves existing data ---");
    clearConfig();
    writeConfig(0, "FIRST");
    writeConfig(10, "SECOND");
    readConfig();
    check("FIRST preserved", holds(0, "FIRST"));
    check("SECOND written", holds(10, "SECOND"));
    check("gap is 0xFF", allErased(5, 10));
}

void test5() {
    Serial.println();
    Serial.println("--- Test 5: Clear flash preserves config ---");
    clearConfig();
    writeConfig(0, "PERSIST");
    clearFlash();
    readConfig();
    check("config survived clear_flash", holds(0, "PERSIST"));
}

void test6() {
    Serial.println();
    Serial.println("--- Test 6: Read second page ---");
    clearConfig();
    writeConfig(256, "PAGE2");
    readConfig(0);
    check("page 1 empty", allErased(0, BLOCK_LEN));
    readConfig(256);
    check("page 2 has data", holds(0, "PAGE2"));
}

void test7() {
    Serial.println();
    Serial.println("--- Test 7: Large write ---");
    clearConfig();
    char big[DAPLINK_BRIDGE_MAX_WRITE_CHUNK + 1];
    memset(big, 'A', DAPLINK_BRIDGE_MAX_WRITE_CHUNK);
    big[DAPLINK_BRIDGE_MAX_WRITE_CHUNK] = '\0';
    writeConfig(0, big);
    readConfig();
    check("28 bytes written", holds(0, big));
    check("byte 29 is 0xFF", block[28] == 0xFF);
}

void test8() {
    Serial.println();
    Serial.println("--- Test 8: Multiple sequential writes ---");
    clearConfig();
    for (uint8_t i = 0; i < 5; ++i) {
        char chunk[11];
        memset(chunk, 'A' + i, 10);
        chunk[10] = '\0';
        writeConfig(i * 20, chunk);
    }
    readConfig();
    check("chunk 0 = AAAAAAAAAA", holds(0, "AAAAAAAAAA"));
    check("chunk 2 = CCCCCCCCCC", holds(40, "CCCCCCCCCC"));
    check("chunk 4 = EEEEEEEEEE", holds(80, "EEEEEEEEEE"));
}

void test9() {
    Serial.println();
    Serial.println("--- Test 9: Flash operations still work ---");
    if (!waitBusy()) {
        return;
    }
    const uint8_t sector0[2] = {0x00, 0x00};
    if (!send(DAPLINK_FLASH_CMD_READ_SECTOR, sector0, sizeof(sector0))) {
        return;
    }
    delay(200);
    const size_t got = bridge.readResponse(block, BLOCK_LEN);
    check("read_sector OK", got == BLOCK_LEN);
    check("who_am_i OK", bridge.deviceId() == DAPLINK_BRIDGE_WHO_AM_I);
}

void test10() {
    Serial.println();
    Serial.println("--- Test 10: USB stability ---");
    for (int i = 0; i < 10; ++i) {
        char text[8];
        snprintf(text, sizeof(text), "STRESS%c", '0' + i);
        writeConfig(0, text);
        readConfig();
        if (stopped) {
            return;
        }
        if (!holds(0, text)) {
            char name[24];
            snprintf(name, sizeof(name), "stress iteration %d", i);
            check(name, false);
            return;
        }
    }
    check("10 write/read cycles OK", true);
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for the host USB CDC to enumerate so the
        // diagnostics below aren't silently dropped.
    }

    if (!bridge.begin()) {
        Serial.println("DAPLink bridge not found.");
        return;
    }
    // Firmwares without the config zone lock up on its commands.
    if (!bridge.hasConfigZone()) {
        Serial.println("This DAPLink firmware has no config zone: nothing was run.");
        return;
    }
    Serial.print("WHO_AM_I: 0x");
    Serial.println(bridge.deviceId(), HEX);

    void (*const tests[])() = {test1, test2, test3, test4, test5,
                               test6, test7, test8, test9, test10};
    for (auto test : tests) {
        if (stopped) {
            return;
        }
        test();
    }
    if (stopped) {
        return;
    }

    // --- Summary ---
    Serial.println();
    Serial.println("========================================");
    Serial.print("Results: ");
    Serial.print(passed);
    Serial.print(" passed, ");
    Serial.print(failed);
    Serial.println(" failed");
    Serial.println(failed == 0 ? "ALL TESTS PASSED" : "SOME TESTS FAILED");
}

void loop() {}
