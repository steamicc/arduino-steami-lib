// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// SteamiRadio drives the radio through STM32duinoBLE: including this header brings that library
// into the sketch. STeaMi.h does not include it, so the sketches without the radio do not link
// STM32duinoBLE (about 40 KB of flash and 2 KB of RAM, even unused).
//
// Under CODAL, codal/inc/CodalBle.h takes the place of STM32duinoBLE.
#include <SteamiLock.h>
#include <SteamiPlatform.h>
#include <SteamiString.h>
#ifdef STEAMI_TARGET_CODAL
#include <CodalBle.h>
#else
#include <Arduino.h>
#include <STM32duinoBLE.h>  // Library Manager: STM32duinoBLE
#endif
#include <math.h>
#include <stdint.h>

#include <cmath>
#include <type_traits>

#include "SteamiBoard.h"
#include "SteamiRadioMsg.h"
#include "SteamiScreen.h"
#include "SteamiTypes.h"

/// A message of the kit, as receive() gives it. kind is 0 for a text (name is "" and value the
/// text), 1 for an integer, 2 for a float, 3 for a text with a name: value is then the text of the
/// body, "42", "3.5" or "ok". sender is "XXXX", the end of name() of the sender board.
struct SteamiRadioMessage {
    uint8_t kind = 0;
    SteamiString name;
    SteamiString value;
    SteamiString sender;
};

/// A raw frame of a kit message, as receiveFrame() gives it in sniff mode. data[0..length-1] is
/// the manufacturer data (starting with 0x03, up to 29 bytes); rssi is the signal strength in dBm.
struct SteamiRadioFrame {
    uint8_t data[steami_radio_msg::FRAME_MAX] = {};
    uint8_t length = 0;
    int8_t rssi = 0;
};

/// BLE advertising between boards, on every release: send a name and a value, read the others'.
/// The twin of steami.Radio of micropython-steami-lib.
///
/// advertise() puts the name and a value (int8, int16 or text) in a non-connectable advertisement,
/// the frame of the BLE scenarios of arduino-steami-sample and micropython-steami-sample. listen()
/// keeps the latest frame of each board heard, which rssi(), value(), text(), received() and
/// devices() read.
///
/// The BLE HCI Layer stack of the STM32WB55 cannot advertise and scan at once. When the sketch
/// both advertises and listens, SteamiRadio alternates: it advertises for a random
/// 100 to 355 ms (one interval at least), then listens for another random 100 to 355 ms: 0.2 to
/// 0.7 s per cycle, and a value takes a few cycles at most to reach another board. Both turns are
/// drawn at random: with turns of nearly the same length, two boards stay in step and miss each
/// other for seconds. Listening alone chains scans of 300 to 427 ms. The switches and the
/// frames heard run in update(), which advertise(), listen(), scan(), devices(), heard(), rssi(),
/// hasValue(), value(), hasText(), text() and received() call first: call update() in loop() too,
/// at least every few milliseconds, and avoid long delay() calls, during which the radio neither
/// switches nor hears. No method blocks, except scan(), send() and sendValue().
///
/// The kit's messages (a text, or a name with a value) go over the same radio: send() and
/// sendValue() block for about 0.6 s per 22 bytes of message, plus about 0.1 s in all with the icon
/// of showActivity() (the radio listens to nothing while it sends, then advertising and listening
/// resume as before), after waiting, at most 3 s, until no other board has sent a message for
/// 300 ms. The messages heard of the group (setGroup()) wait in a queue of 8 for receive().
/// setGroup(), send(), sendValue() and receive() start listening when the radio does not listen,
/// unless the sketch called listen(false). Message frames never reach devices(), value() or
/// received(), and state frames never reach receive().
///
/// Creating it touches no hardware; begin(), or the first method that needs the radio, starts
/// STM32duinoBLE. Without the BLE HCI Layer wireless stack (E10), the methods do nothing.
/// SteamiRadio takes the BLEDiscovered handler and drives advertising and scanning: a sketch uses
/// SteamiRadio or the BLE object, not both, and one SteamiRadio object.
class SteamiRadio {
   public:
    static constexpr uint8_t MAX_DEVICES =
        16;  ///< devices kept: an unnamed one leaves first, else the oldest
    static constexpr uint8_t NAME_SIZE = 30;     ///< longest name (29 bytes) and its NUL
    static constexpr uint8_t FRAME_MAX = 31;     ///< legacy advertising payload
    static constexpr uint16_t INTERVAL_MS = 30;  ///< default time between two advertisements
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
    SteamiString name();

    // --- Sending ---

    /// Advertises the name alone (name() when none is given), until stopAdvertising().
    bool advertise() { return advertiseFrame(nullptr, Kind::NONE, 0, 0, nullptr); }
    bool advertise(const char* name) { return advertiseFrame(name, Kind::NONE, 0, 0, nullptr); }
    bool advertise(const SteamiString& name) { return advertise(name.c_str()); }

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
    bool advertise(const SteamiString& name, T value, uint8_t size = 2) {
        return advertise(name.c_str(), value, size);
    }

    /// Advertises `name` and a text: 26 bytes of UTF-8 minus the length of the name (15 with
    /// name()). False when it does not fit. For name() and a text: advertise(radio.name(), text).
    bool advertise(const char* name, const char* text) {
        return advertiseFrame(name, Kind::TEXT, 0, 0, text);
    }
    bool advertise(const SteamiString& name, const SteamiString& text) {
        return advertise(name.c_str(), text.c_str());
    }

    /// Time between two advertisements, 20 to 10240 ms (default 30 ms). False out of range.
    bool setInterval(uint32_t ms = INTERVAL_MS);

    /// Stops advertising; listening goes on.
    void stopAdvertising();

    // --- The kit's messages ---

    /// Group of the messages sent and received, 0 to 255 (default 0). Only the messages of the
    /// group reach receive().
    /// Starts listening when the radio is not listening (see receive()).
    void setGroup(uint8_t group) {
        _group = group;
        autoListen();
    }

    /// Sends a text of 128 bytes of UTF-8 at most, blocking until it is out (up to 3 s more when
    /// the air is busy). Starts listening when the radio is not listening, so that it waits for a
    /// quiet air. False, and nothing is sent, when it is too long or not UTF-8, or without radio.
    bool send(const char* text) { return post(steami_radio_msg::KIND_STRING, nullptr, text); }
    bool send(const SteamiString& text) { return send(text.c_str()); }

    /// Sends a name and a value (integer, float or text), blocking, as send(): the name, a NUL
    /// byte and the value as text must fit in 128 bytes. A float travels as "%g" (6 significant
    /// digits: 3.14159265 arrives as 3.14159), a bool as the integer 0 or 1; nan and the
    /// infinities are refused (false), as an unsigned integer above 9223372036854775807 (2^63 - 1).
    template <typename T, typename std::enable_if<std::is_arithmetic<T>::value, int>::type = 0>
    bool sendValue(const char* name, T value) {
        if (std::is_floating_point<T>::value) {
            return post(steami_radio_msg::KIND_FLOAT, name,
                        steami_radio_msg::Value::ofFloat(static_cast<double>(value)));
        }
        if (!fitsLongLong(value)) {
            return false;
        }
        return post(steami_radio_msg::KIND_INT, name,
                    steami_radio_msg::Value::ofInt(static_cast<long long>(value)));
    }
    bool sendValue(const char* name, const char* text) {
        return post(steami_radio_msg::KIND_TEXT, name, text);
    }
    bool sendValue(const char* name, const SteamiString& text) {
        return sendValue(name, text.c_str());
    }
    template <typename T, typename std::enable_if<std::is_arithmetic<T>::value, int>::type = 0>
    bool sendValue(const SteamiString& name, T value) {
        return sendValue(name.c_str(), value);
    }
    bool sendValue(const SteamiString& name, const char* text) {
        return sendValue(name.c_str(), text);
    }
    bool sendValue(const SteamiString& name, const SteamiString& text) {
        return sendValue(name.c_str(), text.c_str());
    }

    /// Takes the oldest message heard into `m` and returns true, or returns false when there is
    /// none. The first call starts listening, unless listen(false) was called: the messages calls
    /// (setGroup(), send(), sendValue(), receive()) listen by themselves, and listen(false) keeps
    /// the radio deaf until listen() is called again (end() forgets it).
    bool receive(SteamiRadioMessage& m);

    /// Sniff mode (on = true): listens continuously for raw kit frames of every group (marker
    /// 0x03), without emitting anything (advertise(), send() and sendValue() do nothing and return
    /// false); read them with receiveFrame(). on = false returns to normal mode.
    void sniff(bool on = true);

    /// Takes the oldest raw kit frame heard in sniff mode into `frame` and returns true, or
    /// returns false when there is none. Calls update() first. Frames from every group are kept,
    /// without deduplication: up to 16, the oldest is lost beyond.
    bool receiveFrame(SteamiRadioFrame& frame);

    /// Shows the radio activity in a band at the top of `screen` (off by default): the full width
    /// and the tenth of the height. While a message goes out, an icon of waves to the right is
    /// drawn and the band is cleared at the end; when a message is queued, an icon of waves to the
    /// left and a dot is drawn (by update(), not by the radio callback) and cleared 500 ms later.
    /// Nothing else of the screen is touched. on = false forgets the screen, and an icon still
    /// shown is cleared (as when the screen is replaced, or by end()). The screen must outlive its
    /// use here. A screen that fails never breaks the radio.
    void showActivity(SteamiScreen& screen, bool on = true) {
        // Through pointers to the inline drawing below: the radio does not link the display
        // layer into sketches that never show the activity.
        setActivity(on ? &screen : nullptr, &drawIcon, &clearBand);
    }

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
    int devices(SteamiString* out, int max, const char* prefix = "");

    /// True when `name` (or an address) was heard within setMaxAge(): rssi() is then meaningful.
    bool heard(const char* name);
    bool heard(const SteamiString& name) { return heard(name.c_str()); }

    /// Signal strength (dBm) of the last frame of `name`, 0 when silent for setMaxAge().
    int rssi(const char* name);
    int rssi(const SteamiString& name) { return rssi(name.c_str()); }

    /// True when the last frame of `name` carries an integer (int8 or int16): value() reads it.
    bool hasValue(const char* name);
    bool hasValue(const SteamiString& name) { return hasValue(name.c_str()); }

    /// Integer of the last frame of `name`, 0 when it carries none (see hasValue()), when it
    /// carries a text, or when the board is silent.
    int value(const char* name);
    int value(const SteamiString& name) { return value(name.c_str()); }

    /// True when the last frame of `name` carries a text: text() reads it.
    bool hasText(const char* name);
    bool hasText(const SteamiString& name) { return hasText(name.c_str()); }

    /// Text of the last frame of `name`, "" when it carries none.
    SteamiString text(const char* name);
    SteamiString text(const SteamiString& name) { return text(name.c_str()); }

    /// True when a frame of `name` came since the previous call, as SteamiButtons::wasPressed().
    bool received(const char* name);
    bool received(const SteamiString& name) { return received(name.c_str()); }

    /// Age after which a silent board is forgotten by heard(), rssi(), value() and devices().
    void setMaxAge(uint32_t ms = MAX_AGE_MS) { _maxAge = ms; }

    /// Stops advertising and listening and forgets the devices heard. The radio stays started:
    /// begin() takes it again.
    void end();

    /// Reads the frames heard and switches between advertising and listening. advertise(),
    /// listen(), scan(), devices(), heard(), rssi(), hasValue(), value(), hasText(), text() and
    /// received() call it first; call it in loop() too, at least every few milliseconds.
    void update();

   private:
#ifdef STEAMI_TARGET_CODAL
    using BLEDevice = steami_ble::BLEDevice;
    using BLEAdvertisingData = steami_ble::BLEAdvertisingData;
#endif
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
            if (!fitsLongLong(value)) {
                return false;
            }
            out = static_cast<long long>(value);
        }
        return true;
    }

    /// False for an unsigned integer above LLONG_MAX, which would become a negative one.
    template <typename T>
    static bool fitsLongLong(T value) {
        return std::is_signed<T>::value ||
               static_cast<unsigned long long>(value) <= 0x7FFFFFFFFFFFFFFFULL;
    }

    bool advertiseFrame(const char* name, Kind kind, long long value, uint8_t size,
                        const char* text);
    const Device* find(const char* name);
    static void drawIcon(void* screen, bool out) {
        // Waves to the right (out), or to the left with a dot, in the band: three, or the two that
        // fit on 128 px.
        SteamiDisplay& d = *static_cast<SteamiDisplay*>(screen);
        const int16_t h = static_cast<int16_t>(d.height() / BAND_DIV);
        // Closer than 3 pixels, the waves make a blot.
        const int16_t unit = static_cast<int16_t>((h - 2) / 6 > 3 ? (h - 2) / 6 : 3);
        const int16_t cy = static_cast<int16_t>(h / 2);
        const int16_t cx = static_cast<int16_t>(d.width() / 2 + (out ? -unit : unit));
        if (!out) {
            d.circle(cx, cy, static_cast<int16_t>(unit / 2), STEAMI_WHITE, true);
        }
        for (int16_t k = 1; k <= 3 && k * unit <= cy; k++) {
            d.arc(cx, cy, static_cast<int16_t>(k * unit), out ? 45 : 225, 90, STEAMI_WHITE, 1);
        }
        d.show();
    }
    static void clearBand(void* screen) {
        SteamiDisplay& d = *static_cast<SteamiDisplay*>(screen);
        d.rect(0, 0, d.width(), static_cast<int16_t>(d.height() / BAND_DIV), STEAMI_BLACK, true);
        d.show();
    }
    void setActivity(SteamiDisplay* screen, void (*draw)(void*, bool), void (*clear)(void*));
    bool advertiseNow();
    bool post(uint8_t kind, const char* name, const steami_radio_msg::Value& value);
    bool post(uint8_t kind, const char* name, const char* text) {
        return post(kind, name, steami_radio_msg::Value::ofText(text));
    }
    void waitQuiet();
    bool transmit(uint8_t count, uint8_t frames[][steami_radio_msg::FRAME_MAX],
                  const uint8_t* lens);
    void heardMessage(const uint8_t* data, int length, uint32_t now);
    void serveActivity();
    void rxClearNow();
    void quiet();
    void start();
    bool hearing() const;  // another board sends a message: keep listening
    void listenPhase();
    void autoListen();  // listen() unless it is on, or was turned off on purpose
    void arm(uint32_t ms);
    void halt();
    void heardFrame(const char* address, int rssi, const uint8_t* adv, int length);
    void forgetOne(uint32_t now);
    void clearTable();
    static void onDiscovered(BLEDevice device);
    uint32_t advertiseMs() const;

    // What the radio draws at random. A constant on the board and in a simulator, which the
    // compiler sees through; the native tests put their own draws in it.
    struct Draws {
        uint8_t (*jitter)();  // extra milliseconds of each scan when only listening
        uint32_t (*turn)();   // milliseconds of each turn when advertising and listening
        uint8_t (*msgid)();   // first message number of a start
    };
#ifdef STEAMI_TARGET_HOST
    friend class SteamiRadioTestAccess;  // tests/native/helpers
    using StoredDraws = Draws;
#else
    using StoredDraws = const Draws;
#endif
    static StoredDraws _draws;
    static uint8_t drawJitter();
    static uint32_t drawTurn();
    static uint8_t drawMsgid();
    static uint32_t draw();

    // Every STeaMi has a single radio: the BLEDiscovered handler reaches the object through this.
    static SteamiRadio* _active;
    // The BLE object of STM32duinoBLE is started once per program: end() keeps it.
    static bool _bleStarted;
    static uint32_t _seed;  // of draw(), from the address and the clock

    SteamiBoard* _board;
    SteamiLock _busy;  // send() and scan() of several fibers go one after the other
    SteamiStatus _status = SteamiStatus::NOT_STARTED;
    Phase _phase = Phase::IDLE;
    bool _listening = false;
    bool _listenOff = false;  // the sketch called listen(false): no automatic listening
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

    // The kit's messages.
    static constexpr uint8_t QUEUE_SIZE = 8;         // messages kept for receive()
    static constexpr uint8_t FRAME_QUEUE_SIZE = 16;  // raw frames kept for receiveFrame()
    static constexpr int16_t BAND_DIV = 10;          // the band is the tenth of the screen height
    uint8_t _group = 0;
    uint16_t _sender = 0;  // the four hex digits of name()
    uint8_t _msgid = 0;
    bool _msgidReady = false;
    bool _haveLastMessage = false;
    bool _listenSinceSet = false;  // a message call has just started listening
    uint32_t _listenSince = 0;     // millis() of that start: listen for MSG_QUIET_MS at least
    uint32_t _lastMessage = 0;     // millis() of the last message frame of another board
    uint32_t _turnSince = 0;       // millis() when the last advertising turn ended
    // The frame on the air: AD length, 0xFF, data. BLEAdvertisingData keeps its address.
    uint8_t _messageFrame[2 + steami_radio_msg::FRAME_MAX] = {};
    steami_radio_msg::Reassembler _reassembler;
    SteamiRadioMessage _queue[QUEUE_SIZE];
    uint8_t _queueHead = 0;
    uint8_t _queueCount = 0;
    bool _sniffing = false;
    SteamiRadioFrame _frameQueue[FRAME_QUEUE_SIZE] = {};
    uint8_t _frameHead = 0;
    uint8_t _frameCount = 0;

    // The activity icons.
    SteamiDisplay* _screen = nullptr;
    void (*_draw)(void*, bool) = nullptr;  // drawIcon(), when showActivity() ran
    void (*_clear)(void*) = nullptr;       // clearBand()
    bool _rxPending = false;               // a message came: draw its icon at the next update()
    bool _rxShown = false;                 // the received icon is on the screen
    bool _rxClearing = false;
    uint32_t _rxClearAt = 0;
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
