// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// SteamiRadio drives the radio through STM32duinoBLE: including this header brings that library
// into the sketch. STeaMi.h does not include it, so the sketches without the radio do not link
// STM32duinoBLE (about 40 KB of flash and 2 KB of RAM, even unused).
#include <Arduino.h>
#include <STM32duinoBLE.h>  // Library Manager: STM32duinoBLE
#include <math.h>
#include <stdint.h>

#include <cmath>
#include <type_traits>

#include "SteamiBoard.h"
#include "SteamiTypes.h"

/// BLE advertising between boards, on every release: send a name and a value, read the others'.
/// The twin of steami.Radio of micropython-steami-lib.
///
/// advertise() puts the name and a value (int8, int16 or text) in a non-connectable advertisement,
/// the frame of the BLE scenarios of arduino-steami-sample and micropython-steami-sample. listen()
/// keeps the latest frame of each board heard, which rssi(), value(), text(), received() and
/// devices() read.
///
/// The BLE HCI Layer stack of the STM32WB55 cannot advertise and scan at once. When the sketch
/// both advertises and listens, SteamiRadio alternates: it advertises for max(300 ms, interval),
/// then listens for 300 ms plus 0 to 127 ms (so that two boards started together drift apart),
/// about 0.6 s per cycle: a value takes up to a cycle to reach another board. The switches and the
/// frames heard run in update(), which advertise(), listen(), scan(), devices(), heard(), rssi(),
/// hasValue(), value(), hasText(), text() and received() call first: call update() in loop() too,
/// at least every few milliseconds, and avoid long delay() calls, during which the radio neither
/// switches nor hears. No method blocks, except scan().
///
/// Creating it touches no hardware; begin(), or the first method that needs the radio, starts
/// STM32duinoBLE. Without the BLE HCI Layer wireless stack (E10), the methods do nothing.
/// SteamiRadio takes the BLEDiscovered handler and drives advertising and scanning: a sketch uses
/// SteamiRadio or the BLE object, not both, and one SteamiRadio object.
class SteamiRadio {
   public:
    static constexpr uint8_t MAX_DEVICES =
        16;  ///< devices kept: an unnamed one leaves first, else the oldest
    static constexpr uint8_t NAME_SIZE = 30;      ///< longest name (29 bytes) and its NUL
    static constexpr uint8_t FRAME_MAX = 31;      ///< legacy advertising payload
    static constexpr uint16_t INTERVAL_MS = 100;  ///< default time between two advertisements
    static constexpr uint16_t INTERVAL_MIN_MS = 20;
    static constexpr uint16_t INTERVAL_MAX_MS = 10240;
    static constexpr uint32_t MAX_AGE_MS = 3000;  ///< default age of a silent board forgotten

    /// Stores the address of the board only (for the messages); touches no hardware.
    explicit SteamiRadio(SteamiBoard& board = Steami) : _board(&board) {}

    /// Starts the radio. True when it runs. Idempotent: after a failure (E10, the BLE HCI Layer
    /// wireless stack is missing), returns false without trying again.
    bool begin();
    bool isAvailable() const { return _status == SteamiStatus::OK; }
    SteamiStatus status() const { return _status; }
    /// "" when OK, "not started" or "no answer".
    const char* error() const;
    /// "STM32WB55" when the radio runs, "" otherwise.
    const char* chip() const { return isAvailable() ? "STM32WB55" : ""; }

    /// Default name: "STeaMi-" and two bytes of the MAC address MicroPython derives from the
    /// 96-bit unique ID of the chip ("STeaMi-2C72"), "" without radio. Stable from one start to the
    /// next, and equal to steami.Radio.name() of MicroPython on the same board. The Bluetooth
    /// address on the air is not that one: STM32duinoBLE draws a random static address at each
    /// start (it only serves to ignore the board's own frames and to list unnamed devices).
    String name();

    // --- Sending ---

    /// Advertises the name alone (name() when none is given), until stopAdvertising().
    bool advertise() { return advertiseFrame(nullptr, Kind::NONE, 0, 0, nullptr); }
    bool advertise(const char* name) { return advertiseFrame(name, Kind::NONE, 0, 0, nullptr); }
    bool advertise(const String& name) { return advertise(name.c_str()); }

    /// Advertises name() (or `name`) and an integer: size 2 is an int16 (-32768 to 32767), size 1
    /// an int8 (-128 to 127); a float is rounded half to even, as round() of MicroPython. False,
    /// and nothing changes on the air, when the value does not fit, the size is not 1 or 2, or the
    /// frame passes 31 bytes (a name of 25 bytes at most). Does not block. The same frame again
    /// changes nothing.
    template <typename T, typename std::enable_if<std::is_arithmetic<T>::value, int>::type = 0>
    bool advertise(T value, uint8_t size = 2) {
        return advertise(static_cast<const char*>(nullptr), value, size);
    }
    template <typename T, typename std::enable_if<std::is_arithmetic<T>::value, int>::type = 0>
    bool advertise(const char* name, T value, uint8_t size = 2) {
        long long v = 0;
        if (!toInteger(value, v)) {
            return false;
        }
        return advertiseFrame(name, Kind::INTEGER, v, size, nullptr);
    }
    template <typename T, typename std::enable_if<std::is_arithmetic<T>::value, int>::type = 0>
    bool advertise(const String& name, T value, uint8_t size = 2) {
        return advertise(name.c_str(), value, size);
    }

    /// Advertises `name` and a text: 26 bytes of UTF-8 minus the length of the name (15 with
    /// name()). False when it does not fit. For name() and a text: advertise(radio.name(), text).
    bool advertise(const char* name, const char* text) {
        return advertiseFrame(name, Kind::TEXT, 0, 0, text);
    }
    bool advertise(const String& name, const String& text) {
        return advertise(name.c_str(), text.c_str());
    }

    /// Time between two advertisements, 20 to 10240 ms (default 100 ms). False out of range.
    bool setInterval(uint32_t ms = INTERVAL_MS);

    /// Stops advertising; listening goes on.
    void stopAdvertising();

    // --- Receiving ---

    /// Listens in the background (on = true), or stops at the end of the running listening phase.
    void listen(bool on = true);

    /// Listens for `durationMs`, blocking; returns the number of devices heard. Empties the table
    /// first, pauses advertising and listening, then resumes them. The devices heard count as
    /// heard at the end of the scan for setMaxAge(). 0 when durationMs is 0 or without radio.
    int scan(uint32_t durationMs);

    /// Writes to out[0..max-1] the names heard within setMaxAge() that start with `prefix`,
    /// strongest signal first, and returns how many it wrote. A device without a name is listed by
    /// its address ("c0:01:02:03:04:05"). The board itself is never listed. One snapshot: pass an
    /// array of MAX_DEVICES Strings to get them all.
    int devices(String* out, int max, const char* prefix = "");

    /// True when `name` (or an address) was heard within setMaxAge(): rssi() is then meaningful.
    bool heard(const char* name);
    bool heard(const String& name) { return heard(name.c_str()); }

    /// Signal strength (dBm) of the last frame of `name`, 0 when silent for setMaxAge().
    int rssi(const char* name);
    int rssi(const String& name) { return rssi(name.c_str()); }

    /// True when the last frame of `name` carries an integer (int8 or int16): value() reads it.
    bool hasValue(const char* name);
    bool hasValue(const String& name) { return hasValue(name.c_str()); }

    /// Integer of the last frame of `name`, 0 when it carries none (see hasValue()), when it
    /// carries a text, or when the board is silent.
    int value(const char* name);
    int value(const String& name) { return value(name.c_str()); }

    /// True when the last frame of `name` carries a text: text() reads it.
    bool hasText(const char* name);
    bool hasText(const String& name) { return hasText(name.c_str()); }

    /// Text of the last frame of `name`, "" when it carries none.
    String text(const char* name);
    String text(const String& name) { return text(name.c_str()); }

    /// True when a frame of `name` came since the previous call, as SteamiButtons::wasPressed().
    bool received(const char* name);
    bool received(const String& name) { return received(name.c_str()); }

    /// Age after which a silent board is forgotten by heard(), rssi(), value() and devices().
    void setMaxAge(uint32_t ms = MAX_AGE_MS) { _maxAge = ms; }

    /// Stops advertising and listening and forgets the devices heard. The radio stays started:
    /// begin() takes it again.
    void end();

    /// Reads the frames heard and switches between advertising and listening. advertise(),
    /// listen(), scan(), devices(), heard(), rssi(), hasValue(), value(), hasText(), text() and
    /// received() call it first; call it in loop() too, at least every few milliseconds.
    void update();

#if defined(UNIT_TEST) && !defined(ARDUINO_ARCH_STM32)
    /// Host tests only: the extra milliseconds of each listening phase (0 to 127 on the board).
    static uint8_t (*jitterForTests)();
    /// Host tests only: forgets that STM32duinoBLE was started, as after a reset of the board.
    static void resetForTests();
    /// Host tests only: the 12 bytes of the unique ID that name() reads at UID_BASE on the board.
    static uint8_t uidForTests[12];
#endif

   private:
    enum class Kind : uint8_t { NONE, INTEGER, TEXT };
    enum class Phase : uint8_t { IDLE, ADVERTISING, LISTENING };

    struct Device {
        bool used;
        bool named;
        bool hasData;
        bool fresh;  // a frame came since the last received()
        int8_t rssi;
        uint8_t dataLength;
        uint32_t ticks;  // millis() of the last frame
        uint32_t order;  // first heard: order of the devices with the same signal
        char address[18];
        char name[NAME_SIZE];
        uint8_t data[FRAME_MAX];
    };

    template <typename T>
    static bool toInteger(T value, long long& out) {
        if (std::is_floating_point<T>::value) {
            const double d = static_cast<double>(value);
            if (!std::isfinite(d) || d <= -1e9 || d >= 1e9) {
                return false;  // NaN, infinite or far out of range
            }
            out = llrint(d);  // half to even (default rounding mode), as round() in Python
        } else {
            out = static_cast<long long>(value);
        }
        return true;
    }

    bool advertiseFrame(const char* name, Kind kind, long long value, uint8_t size,
                        const char* text);
    const Device* find(const char* name);
    bool send();
    void quiet();
    void start();
    void listenPhase();
    void arm(uint32_t ms);
    void halt();
    void heardFrame(const char* address, int rssi, const uint8_t* adv, int length);
    void forgetOne(uint32_t now);
    void clearTable();
    static void onDiscovered(BLEDevice device);
    static uint8_t jitter();

    SteamiBoard* _board;
    SteamiStatus _status = SteamiStatus::NOT_STARTED;
    Phase _phase = Phase::IDLE;
    bool _listening = false;
    bool _armed = false;
    bool _hold = false;  // scan() or end() runs: the background waits
    uint32_t _due = 0;   // millis() when the armed phase ends
    uint16_t _intervalMs = INTERVAL_MS;
    uint32_t _maxAge = MAX_AGE_MS;
    uint32_t _order = 0;
    uint8_t _frame[FRAME_MAX] = {};
    uint8_t _frameLength = 0;  // 0: nothing to advertise
    char _address[18] = {};    // own address, lower case: its frames are ignored
    char _name[12] = {};       // name(): "STeaMi-" and the last two bytes of the address
    BLEAdvertisingData _advertisingData;
    Device _table[MAX_DEVICES] = {};
};

namespace steami_radio {

/// The frame of name and a value: complete name (0x09), then the manufacturer data (0xFF) without
/// a company ID. kind 0: name alone; 1: integer of `size` bytes (1 or 2); 2: text. Returns its
/// length, 0 when it does not fit in 31 bytes or the value is out of range.
int buildFrame(uint8_t* out, const char* name, int kind, long long value, uint8_t size,
               const char* text);

/// The first name (0x08 or 0x09) and the first manufacturer data (0xFF) of an advertisement.
/// name is "" (and false returned in hasName) when absent; dataLength -1 when there is no data.
void parseFields(const uint8_t* adv, int length, char* name, size_t nameSize, bool& hasName,
                 const uint8_t*& data, int& dataLength);

/// Integer of a manufacturer data: int8 (1 byte) or int16 (2 bytes). False otherwise.
bool decodeInteger(const uint8_t* data, int length, int& value);

/// Text of a manufacturer data: 0x02, then UTF-8 padded with NUL, 3 bytes at least. False when it
/// is not a text or not valid UTF-8.
bool decodeText(const uint8_t* data, int length, char* text, size_t textSize);

/// name() of a board from the 12 bytes of its unique ID (UID_BASE): "STeaMi-" and bytes 4 and 5
/// of mp_hal_generate_laa_mac() of MicroPython (ports/stm32/mphalport.c, MP_HAL_MAC_BDADDR),
/// u[2] and ((u[0] << 2) | 2) & 0xFF, in upper-case hex. `out` holds 12 bytes at least.
void nameFromUid(const uint8_t* uid, char* out, size_t size);

}  // namespace steami_radio
