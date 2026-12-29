// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstdint>
#include <deque>
#include <vector>

#include "I2CDevice.h"
#include "SteamiTime.h"

// Model of the STeaMi DAPLink F103 I2C bridge, written after the firmware
// (steamicc/DAPLink, source/board/steami/steami_i2c.c and steami32.c):
//
// - a command runs only once all its argument bytes are received
//   (READ_SECTOR and READ_CONFIG take 2, WRITE_CONFIG always 31, the
//   others none);
// - WHO_AM_I, STATUS and ERROR_STATUS are answered at once; READ_SECTOR,
//   READ_CONFIG, WRITE_CONFIG and CLEAR_CONFIG are tasks that the F103
//   main loop runs on its next 30 ms tick. The bridge reports busy from
//   the command until the task is done; READ_SECTOR then waits one more
//   tick for the external flash;
// - a write transaction empties the TX buffer, a command or a task fills
//   it; every read transaction sends the TX buffer from its first byte,
//   and the master sees 0xFF past its end;
// - READ_CONFIG loads 256 bytes of the 1 KB zone from the given offset,
//   and fails when offset + 256 runs past the zone;
// - reading the error register returns it and clears it. Every other
//   command clears its "last command failed" bit (0x80), so a task
//   failure reported only through that bit is lost as soon as the host
//   sends anything else, a STATUS poll included.
//
// With `versionFirmware` set, it models the firmwares that answer
// GET_VERSION (0x02) at once with 12 bytes: `versionMark` ('STM1'), then
// `release` and `date` in little-endian, busy or not. STATUS then always
// has its bit 0 set. Other firmwares ignore 0x02 without touching the
// error register, and the read that follows finds an empty TX buffer.
// `getVersionCommands` counts every 0x02 frame written to the bus,
// whatever the firmware does with it; `statusCommands` the STATUS frames
// the firmware received.
//
// `muteAnswers` models a bridge that acknowledges every transaction but
// has nothing to send: every byte read is 0xFF (a STATUS of 0xFF).
//
// `stuckBusy` keeps BUSY set in STATUS, whatever the tasks: a bridge that
// stays busy longer than any wait of the library.
//
// With `legacyFirmware` set, it models the builds that predate the config
// zone (release_letssteam, 2024): config commands are unknown, READ_SECTOR
// rejects its 2-byte sector number, and an unknown command followed by
// argument bytes locks the F103 up (`hung`: every later transaction fails).
//
// The user file lives in `flash` (the external W25Q64, shortened): it runs
// from byte 0 to the first 0xFF. SET_FILENAME (11 bytes) and GET_FILENAME
// handle its 8.3 name, WRITE_DATA appends ([len | data | padding], always
// 31 argument bytes), CLEAR_FLASH erases it and READ_SECTOR returns 256
// bytes of it. These tasks keep the bridge busy one more tick while the
// flash finishes.
//
// `nackAfterReadSector` models the real bridge right after READ_SECTOR:
// it starts sending the 256-byte sector to whatever read comes next, and
// NACKs the following transactions until that transfer is over.
//
// `nackReadConfigFrom` NACKs every READ_CONFIG from that one on (0 is the
// first READ_CONFIG received): an I2C error in the middle of a readConfig().
//
// `failWrites` makes every write task fail, CLEAR_CONFIG included.
// `failConfigWrites` makes only WRITE_CONFIG fail, so CLEAR_CONFIG still
// erases the zone: a save() that loses the stored settings.
//
// Every read lasts until the next 30 ms tick: the chip holds SCL until its main
// loop sends the answer. WRITE_DATA fails or ends at step `writeDataSteps` of
// its task, one step per tick: the firmware counts the bytes of the file, then
// writes one or two flash pages. WRITE_CONFIG and CLEAR_CONFIG take
// `configTaskMs` from their tick, and only fail or end after it: the F103 erases
// a page of its own flash (20 to 40 ms), then writes it back.
//
// Faults of the line, off by default:
// - `errorAnswers` is the fate of the next reads of the error register, in order: ANSWERED, LOST
//   (the master gets no byte) or NOT_READY (0xFF). The register is cleared all the same;
// - the next `zeroStatuses` reads of STATUS give 0x00, whatever the bridge does;
// - `masterTimeoutMs` makes the master give up a read held for longer, as Wire does after 100 ms.
//   The bridge refuses every transaction for `stuckMs` afterwards;
// - `lateAnswers` makes each read give the answer of the read before.
class FakeDaplinkBridge : public I2CDevice {
   public:
    static constexpr uint8_t WHO_AM_I = 0x01;
    static constexpr uint8_t GET_VERSION = 0x02;
    static constexpr uint8_t SET_FILENAME = 0x03;
    static constexpr uint8_t GET_FILENAME = 0x04;
    static constexpr uint8_t CLEAR_FLASH = 0x10;
    static constexpr uint8_t WRITE_DATA = 0x11;
    static constexpr uint8_t READ_SECTOR = 0x20;
    static constexpr uint8_t WRITE_CONFIG = 0x30;
    static constexpr uint8_t READ_CONFIG = 0x31;
    static constexpr uint8_t CLEAR_CONFIG = 0x32;
    static constexpr uint8_t STATUS = 0x80;
    static constexpr uint8_t ERROR_STATUS = 0x81;

    static constexpr uint8_t STATUS_BUSY = 0x80;
    static constexpr uint8_t STATUS_VERSION = 0x01;
    static constexpr uint8_t ERROR_BAD_PARAM = 0x01;
    static constexpr uint8_t ERROR_BAD_FILENAME = 0x02;
    static constexpr uint8_t ERROR_FILE_FULL = 0x04;
    static constexpr uint8_t ERROR_CMD_FAILED = 0x80;

    static constexpr size_t ZONE_SIZE = 1024;
    static constexpr size_t READ_CONFIG_LEN = 256;
    static constexpr size_t WRITE_CONFIG_ARGS = 31;
    static constexpr size_t WRITE_DATA_ARGS = 31;
    static constexpr size_t FILENAME_ARGS = 11;
    static constexpr size_t SECTOR_SIZE = 256;
    static constexpr size_t FLASH_SIZE = 4096;
    static constexpr uint32_t TICK_MS = 30;

    enum class Answer : uint8_t { ANSWERED, LOST, NOT_READY };

    FakeDaplinkBridge() : zone(ZONE_SIZE, 0xFF), flash(FLASH_SIZE, 0xFF), filename(11, 0xFF) {}

    uint8_t onWrite(const std::vector<uint8_t>& frame) override {
        if (!frame.empty() && frame[0] == GET_VERSION) {
            getVersionCommands++;
        }
        if (muteAnswers) {
            return 0;
        }
        if (hung || steamiMillis() < stuckUntil) {
            return 2;  // NACK: the F103 no longer answers
        }
        runDueTasks();
        if (nackPending > 0) {
            nackPending--;
            silent = true;
            return 3;  // NACK on data: still busy sending the last block
        }
        silent = false;
        tx.clear();
        if (frame.empty()) {
            return 0;  // address probe
        }
        const uint8_t cmd = frame[0];
        lastCommand = cmd;
        const std::vector<uint8_t> args(frame.begin() + 1, frame.end());

        if (legacyFirmware && (cmd == WRITE_CONFIG || cmd == READ_CONFIG || cmd == CLEAR_CONFIG)) {
            configCommandsOnLegacy++;
            if (!args.empty()) {
                hung = true;
            }
            return 0;
        }

        switch (cmd) {
            case WHO_AM_I:
                tx = {0x4C};
                break;
            case GET_VERSION:
                if (!versionFirmware) {
                    return 0;  // unknown command: ignored, error left as is
                }
                tx = versionReply();
                break;
            case STATUS:
                statusCommands++;
                tx = {static_cast<uint8_t>((busy() ? STATUS_BUSY : 0x00) |
                                           (versionFirmware ? STATUS_VERSION : 0x00))};
                break;
            case ERROR_STATUS:
                tx = {error};
                error = 0;
                return 0;  // already cleared, nothing left to reset
            case READ_SECTOR:
                if (args.size() < 2) {
                    ignoredFrames++;  // firmware keeps waiting for the sector
                    break;
                }
                readSectorCommands++;
                schedule(cmd, args);
                nackPending = nackAfterReadSector;
                break;
            case READ_CONFIG:
                if (args.size() < 2) {
                    ignoredFrames++;  // firmware keeps waiting for the offset
                    break;
                }
                if (readConfigFrames++ >= nackReadConfigFrom) {
                    return 2;  // NACK on address: models an I2C error
                }
                schedule(cmd, args);
                break;
            case WRITE_CONFIG:
                writeFrameLengths.push_back(frame.size());
                if (args.size() < WRITE_CONFIG_ARGS) {
                    ignoredFrames++;  // firmware keeps waiting for 31 bytes
                    break;
                }
                schedule(cmd, args);
                break;
            case CLEAR_CONFIG:
            case GET_FILENAME:
            case CLEAR_FLASH:
                schedule(cmd, args);
                break;
            case SET_FILENAME:
                if (args.size() < FILENAME_ARGS) {
                    ignoredFrames++;  // firmware keeps waiting for 11 bytes
                    break;
                }
                schedule(cmd, args);
                break;
            case WRITE_DATA:
                writeFrameLengths.push_back(frame.size());
                if (args.size() < WRITE_DATA_ARGS) {
                    ignoredFrames++;  // firmware keeps waiting for 31 bytes
                    break;
                }
                schedule(cmd, args);
                break;
            default:
                break;
        }
        // on_I2C_receive_command() ends every command this way.
        error &= static_cast<uint8_t>(~ERROR_CMD_FAILED);
        return 0;
    }

    std::vector<uint8_t> onRead(size_t quantity) override {
        if (muteAnswers) {
            return std::vector<uint8_t>(quantity, 0xFF);
        }
        if (hung || silent || steamiMillis() < stuckUntil) {
            return {};  // the master gets no byte at all
        }
        runDueTasks();
        largestRead = std::max(largestRead, quantity);
        std::vector<uint8_t> answer = tx;
        if (lateAnswers) {
            std::swap(answer, lastAnswer);
        }
        if (lastCommand == STATUS && zeroStatuses > 0) {
            zeroStatuses--;
            return std::vector<uint8_t>(quantity, 0x00);
        }
        if (lastCommand == ERROR_STATUS && !errorAnswers.empty()) {
            const Answer fate = errorAnswers.front();
            errorAnswers.pop_front();
            if (fate == Answer::LOST) {
                return {};
            }
            if (fate == Answer::NOT_READY) {
                answer.clear();
            }
        }
        std::vector<uint8_t> out(quantity, 0xFF);
        std::copy_n(answer.begin(), std::min(quantity, answer.size()), out.begin());
        // The answer leaves at the next tick, before the step of the task.
        // During a task, the main loop answers nothing: the read lasts until its end.
        const bool blocked = taskPending && steamiMillis() >= taskStart;
        const uint32_t held = nextTick(blocked ? taskDue : steamiMillis()) - steamiMillis();
        if (held > masterTimeoutMs) {
            steamiSleepMs(masterTimeoutMs);
            stuckUntil = steamiMillis() + stuckMs;
            return {};
        }
        steamiSleepMs(held);
        return out;
    }

    // Current user file: the flash content up to its first 0xFF.
    std::vector<uint8_t> file() const {
        auto end = std::find(flash.begin(), flash.end(), 0xFF);
        return std::vector<uint8_t>(flash.begin(), end);
    }

    void storeFile(const char* text) {
        for (size_t i = 0; text[i] != '\0' && i < FLASH_SIZE; ++i) {
            flash[i] = static_cast<uint8_t>(text[i]);
        }
    }

    void store(const char* text, size_t offset = 0) {
        for (size_t i = 0; text[i] != '\0' && offset + i < ZONE_SIZE; ++i) {
            zone[offset + i] = static_cast<uint8_t>(text[i]);
        }
    }

    std::vector<uint8_t> zone;
    std::vector<uint8_t> flash;
    std::vector<uint8_t> filename;
    uint8_t error = 0;
    size_t clearFlashCommands = 0;
    bool legacyFirmware = false;
    bool versionFirmware = false;
    uint8_t versionMark[4] = {'S', 'T', 'M', '1'};
    uint32_t release = 0;
    uint32_t date = 0;
    size_t getVersionCommands = 0;
    size_t statusCommands = 0;
    bool muteAnswers = false;
    bool stuckBusy = false;
    bool failWrites = false;
    bool failConfigWrites = false;
    uint32_t writeDataSteps = 1;
    uint32_t configTaskMs = 0;
    std::deque<Answer> errorAnswers;
    size_t zeroStatuses = 0;
    uint32_t masterTimeoutMs = UINT32_MAX;
    uint32_t stuckMs = 0;
    bool lateAnswers = false;
    size_t droppedCommands = 0;  // commands received while busy
    bool hung = false;
    size_t nackAfterReadSector = 0;
    size_t readSectorCommands = 0;
    size_t configCommandsOnLegacy = 0;
    size_t readConfigCommands = 0;
    size_t readConfigFrames = 0;
    size_t nackReadConfigFrom = SIZE_MAX;
    size_t largestRead = 0;
    size_t ignoredFrames = 0;
    std::vector<size_t> writeFrameLengths;

   private:
    // board_vendor_version() of the firmware.
    std::vector<uint8_t> versionReply() const {
        std::vector<uint8_t> reply(versionMark, versionMark + 4);
        for (uint32_t value : {release, date}) {
            for (int shift = 0; shift < 32; shift += 8) {
                reply.push_back(static_cast<uint8_t>(value >> shift));
            }
        }
        return reply;
    }

    // Next 30 ms tick of the F103 main loop strictly after `t`.
    static uint32_t nextTick(uint32_t t) { return (t / TICK_MS + 1) * TICK_MS; }

    bool busy() const { return taskPending || waitPending || stuckBusy; }

    void schedule(uint8_t cmd, const std::vector<uint8_t>& args) {
        if (busy()) {
            droppedCommands++;
            return;  // "ERROR I2C busy.": the firmware drops the command
        }
        taskPending = true;
        taskCmd = cmd;
        taskArgs = args;
        taskDue = nextTick(steamiMillis());
        if (cmd == WRITE_DATA) {
            taskDue += (writeDataSteps - 1) * TICK_MS;
        }
        taskStart = taskDue;
        if (cmd == WRITE_CONFIG || cmd == CLEAR_CONFIG) {
            taskDue += configTaskMs;
        }
    }

    void runDueTasks() {
        const uint32_t now = steamiMillis();
        if (taskPending && now >= taskDue) {
            taskPending = false;
            runTask();
        }
        if (waitPending && now >= waitDue) {
            waitPending = false;
        }
    }

    void runTask() {
        switch (taskCmd) {
            case READ_SECTOR: {
                const size_t sector = (static_cast<size_t>(taskArgs[0]) << 8) | taskArgs[1];
                if (legacyFirmware || sector >= FLASH_SIZE / SECTOR_SIZE) {
                    // Legacy builds expect a 1-byte sector number.
                    error |= ERROR_CMD_FAILED;
                } else {
                    tx.assign(flash.begin() + sector * SECTOR_SIZE,
                              flash.begin() + (sector + 1) * SECTOR_SIZE);
                }
                waitFlash();
                break;
            }
            case SET_FILENAME:
                if (!filenameValid(taskArgs)) {
                    error |= ERROR_BAD_FILENAME;
                    break;
                }
                if (failWrites) {
                    error |= ERROR_CMD_FAILED;
                    break;
                }
                filename.assign(taskArgs.begin(), taskArgs.begin() + FILENAME_ARGS);
                waitFlash();
                break;
            case GET_FILENAME:
                tx = filename;
                waitFlash();
                break;
            case CLEAR_FLASH: {
                clearFlashCommands++;
                const size_t size = file().size();
                std::fill(flash.begin(), flash.begin() + size, 0xFF);
                error &= static_cast<uint8_t>(~ERROR_FILE_FULL);
                waitFlash();
                break;
            }
            case WRITE_DATA:
                appendData(taskArgs);
                waitFlash();
                break;
            case READ_CONFIG:
                readConfig((static_cast<uint16_t>(taskArgs[0]) << 8) | taskArgs[1]);
                break;
            case WRITE_CONFIG:
                writeConfig(taskArgs);
                break;
            case CLEAR_CONFIG:
                if (failWrites) {
                    error |= ERROR_CMD_FAILED;
                    break;
                }
                std::fill(zone.begin(), zone.end(), 0xFF);
                break;
            default:
                break;
        }
    }

    // TASK_WAIT_FLASH_BUSY: idle again on the following tick.
    void waitFlash() {
        waitPending = true;
        waitDue = taskDue + TICK_MS;
    }

    // DAPLink filename_valid(): no lower case, no control character, none
    // of "*+,./:;<=>?[\]|, and no space first.
    static bool filenameValid(const std::vector<uint8_t>& name) {
        static const char kInvalid[] = "\"*+,./:;<=>?[\\]|";
        if (name[0] == ' ' || name[0] == 0x00 || name[0] == 0xE5) {
            return false;
        }
        for (size_t i = 0; i < FILENAME_ARGS; ++i) {
            const uint8_t c = name[i];
            if ((c >= 'a' && c <= 'z') || c < 0x20) {
                return false;
            }
            for (const char* p = kInvalid; *p != '\0'; ++p) {
                if (c == static_cast<uint8_t>(*p)) {
                    return false;
                }
            }
        }
        return true;
    }

    void appendData(const std::vector<uint8_t>& args) {
        if (failWrites) {
            error |= ERROR_CMD_FAILED;
            return;
        }
        size_t size = file().size();
        if (size == FLASH_SIZE) {
            error |= ERROR_FILE_FULL;
            return;
        }
        const size_t length = std::min<size_t>(args[0], args.size() - 1);
        for (size_t i = 0; i < length && size < FLASH_SIZE; ++i) {
            flash[size++] = args[1 + i];
        }
    }

    void readConfig(uint16_t offset) {
        readConfigCommands++;
        if (offset + READ_CONFIG_LEN > ZONE_SIZE) {
            error |= ERROR_CMD_FAILED;
            return;
        }
        tx.assign(zone.begin() + offset, zone.begin() + offset + READ_CONFIG_LEN);
    }

    void writeConfig(const std::vector<uint8_t>& args) {
        const uint16_t offset = (static_cast<uint16_t>(args[0]) << 8) | args[1];
        const uint8_t length = args[2];
        if (length > args.size() - 3) {
            error |= ERROR_BAD_PARAM;
            return;
        }
        if (failWrites || failConfigWrites || offset + length > ZONE_SIZE) {
            error |= ERROR_CMD_FAILED;
            return;
        }
        std::copy_n(args.begin() + 3, length, zone.begin() + offset);
    }

    std::vector<uint8_t> tx;
    std::vector<uint8_t> lastAnswer;
    uint8_t lastCommand = 0;
    uint32_t stuckUntil = 0;
    size_t nackPending = 0;
    bool silent = false;
    bool taskPending = false;
    uint8_t taskCmd = 0;
    std::vector<uint8_t> taskArgs;
    uint32_t taskStart = 0;
    uint32_t taskDue = 0;
    bool waitPending = false;
    uint32_t waitDue = 0;
};
