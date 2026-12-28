// SPDX-License-Identifier: GPL-3.0-or-later
// The Jacdac bus: one shared instance, `Jacdac`. It sends frames, decodes what it receives,
// keeps the table of the devices seen in announces, answers gets and acked sets, and hands
// events to the objects subscribed to them.
#pragma once

#include <Arduino.h>
#include <Print.h>
#include <stddef.h>
#include <stdint.h>

#include <initializer_list>

#include "JacdacPort.h"
#include "SteamiJacdac_const.h"

constexpr uint8_t JACDAC_MAX_DEVICES = 16;
constexpr uint8_t JACDAC_MAX_SERVICES = 8;
constexpr uint8_t JACDAC_MAX_SUBSCRIPTIONS = 16;
constexpr uint8_t JACDAC_MAX_LISTENERS = 4;  // objects hearing the events of one service
constexpr uint8_t JACDAC_MAX_HOLDERS = 16;

class JacdacModule;

/// False if one of the values is NAN or infinite: the call that got it is ignored.
bool jacdacAllFinite(std::initializer_list<float> values);

/// Writes the 16 hexadecimal digits of a device id and a final NUL.
void jacdacHexId(const uint8_t id[JACDAC_ID_SIZE], char out[2 * JACDAC_ID_SIZE + 1]);

/// The default logger: prints the line on Serial (nothing in the native tests).
void jacdacSerialLog(const char* line);

/// One device seen in announces.
struct JacdacDevice {
    uint8_t id[JACDAC_ID_SIZE];
    uint32_t services[JACDAC_MAX_SERVICES];
    uint8_t serviceCount;
    uint8_t restarts;     // climbs to 15 after a reset, then stays
    uint32_t seen;        // millis() of the last announce
    uint16_t generation;  // changes when the device restarted (a new entry)
    bool mute;            // a get or set got no answer since the last announce

    /// Service index (1-based, as in the announce) of the class, or -1.
    int index(uint32_t serviceClass) const;
};

/// Called with the event code and its payload. `ctx` is the subscriber.
using JacdacHandler = void (*)(void* ctx, uint8_t code, const uint8_t* payload, uint8_t len);

class JacdacBus {
   public:
    JacdacBus() = default;
    JacdacBus(const JacdacBus&) = delete;
    JacdacBus& operator=(const JacdacBus&) = delete;

    /// Uses `port` and forgets everything known so far.
    void attach(JacdacPort& port);
    /// Changes at each attach(): what was noted about the devices of the bus before is void.
    uint8_t attachCount() const { return _attaches; }

    bool started() const { return _started; }

    /// Starts the port, asks every module to announce and listens for 600 ms.
    void start();

    /// Drains the port, decodes the frames, forgets the devices gone.
    void poll();

    /// poll() from an interrupt: does nothing while a public method holds the bus.
    void pollFromIsr();

    /// True when the client announce of the board is due (every 500 ms once started). Modules
    /// that hear none for 2 s act as if no brain were connected: slow status LED, restarts.
    bool announceDue() const { return _started && millis() - _announced >= JACDAC_ANNOUNCE_MS; }

    /// Sends the client announce if it is due, from the lowest priority interrupt. Does nothing
    /// while a public method holds the bus, while a frame is arriving or less than 1 ms after
    /// the end of a frame of the board: the next call will do.
    void announceFromIsr();

    /// Sends the client announce if it is due, from the program. For a method that holds the
    /// bus for long without sending a frame (choose() waiting for a press): announceFromIsr()
    /// stays out meanwhile. Waits as any frame does: line free, 1 ms after the previous one.
    void keepAnnouncing();

    /// Held by every public method of the modules: keeps pollFromIsr() out.
    class Guard {
       public:
        explicit Guard(JacdacBus& bus) : _bus(bus) { _bus._busy = _bus._busy + 1; }
        ~Guard() { _bus._busy = _bus._busy - 1; }
        Guard(const Guard&) = delete;
        Guard& operator=(const Guard&) = delete;

       private:
        JacdacBus& _bus;
    };

    /// Reads register `reg` of a service. On success `len` holds the payload length (it is
    /// the capacity of `out` on entry). Without an answer after JACDAC_TIMEOUT_MS the frame is
    /// sent again: JACDAC_RETRIES + 1 tries, a single one for a mute module. A frame whose start
    /// gap was stretched by an interrupt (JacdacPort::stretched()) is not counted, up to
    /// JACDAC_EXTRA_TRIES times per call: five frames and 150 ms at most.
    bool get(const JacdacDevice& d, uint8_t index, uint16_t reg, uint8_t* out, uint8_t& len);

    /// Writes register `reg` and waits for the acknowledgement, with the same tries as get().
    /// `kind` 0: the command `reg`, acknowledged in the same way, with JACDAC_RETRIES + 1 tries
    /// (a single one for a mute module) and none in more for a stretched start gap.
    bool set(const JacdacDevice& d, uint8_t index, uint16_t reg, const uint8_t* payload,
             uint8_t len, uint16_t kind = JACDAC_SET);

    /// Sends a command, without acknowledgement: once, whatever its start gap.
    void command(const JacdacDevice& d, uint8_t index, uint16_t command,
                 const uint8_t* payload = nullptr, uint8_t len = 0);

    /// Sends a command to every service of a class.
    void broadcast(uint32_t serviceClass, uint16_t command);

    /// Hands the events of a service to `handler`, called with `ctx`. Several subscribers may
    /// hear the same service (JACDAC_MAX_LISTENERS at most): each one gets each event once. The
    /// same `ctx` again replaces its handler. False when there is no room left.
    bool subscribe(const uint8_t id[JACDAC_ID_SIZE], uint8_t index, JacdacHandler handler,
                   void* ctx);
    /// Takes the subscriber `ctx` away. The service stays heard by the others; with the last
    /// one gone its event counter is forgotten.
    void unsubscribe(const uint8_t id[JACDAC_ID_SIZE], uint8_t index, const void* ctx);

    const JacdacDevice* find(const uint8_t id[JACDAC_ID_SIZE]) const;

    /// The devices on the bus, sorted by device id.
    size_t deviceCount() const { return _count; }
    const JacdacDevice& device(size_t i) const { return _devices[_order[i]]; }

    /// The device `module` is bound to, a free one of its kind, or nullptr.
    const JacdacDevice* claim(JacdacModule& module);
    /// Gives back the device `module` holds, plugged or not. It stays held while another object
    /// of the same number uses it. Also frees what hold() kept for an object that took nothing.
    void release(JacdacModule& module);
    /// How many devices of the kind of `module` no object holds.
    size_t ignored(const JacdacModule& module) const;

    /// Where the coded messages go: a line without its end. nullptr: nowhere.
    void setLogger(void (*log)(const char* line)) {
        _log = log;
        _silent = log == nullptr;
    }
    /// Sends "[STeaMi] <who>: <detail> (<code>)" to the logger.
    void say(const char* who, const char* detail, const char* code);

    /// Sends a plain line to the logger (the sentence of choose()).
    void log(const char* line) {
        if (!_silent) {
            (_log != nullptr ? _log : &jacdacSerialLog)(line);
        }
    }

    /// For choose(): the last event counter heard on a subscription, and setting it.
    bool counter(const uint8_t id[JACDAC_ID_SIZE], uint8_t index, uint8_t& value);
    void setCounter(const uint8_t id[JACDAC_ID_SIZE], uint8_t index, uint8_t value);
    /// For choose(): whether an object holds the device, and holding it for one. hold() only
    /// keeps the device for the object: its bind() then counts it as a user.
    bool held(const uint8_t id[JACDAC_ID_SIZE]) const;
    bool hold(const uint8_t id[JACDAC_ID_SIZE], const char* kind, int number);
    /// Number of event subscriptions (diagnostics).
    size_t subscriptionCount() const;

    /// Prints one line per module on the bus: its device id and its name. Returns how many.
    size_t printDevices(Print& out);

   private:
    struct Holder {
        uint8_t id[JACDAC_ID_SIZE];
        const char* kind;
        int number;
        uint8_t users;  // objects of that kind and number: the last one frees the module
        bool used;
        const JacdacModule* user;  // one of them if known: tells whether the module is of the kind
    };

    // One subscriber. No handler: a free place.
    struct Listener {
        JacdacHandler handler;
        void* ctx;
    };

    // One service heard: the event counter is kept once, for all its listeners.
    struct Subscription {
        uint8_t id[JACDAC_ID_SIZE];
        uint8_t index;
        Listener listeners[JACDAC_MAX_LISTENERS];
        bool used;
        bool counterKnown;
        uint8_t counter;
        bool heard;  // the three fields below describe the last event taken
        uint8_t code;
        uint32_t heardAt;
    };

    // A reply kept by get(). Generation 0: a free slot.
    struct Kept {
        uint32_t at;          // millis() of the reply
        uint16_t generation;  // of the device: a restarted one never finds its old replies
        uint16_t reg;
        uint8_t index;
        uint8_t len;
        uint8_t device;  // rank in _devices: after the wrap, two devices may share a generation
        uint8_t data[JACDAC_KEPT_SIZE];
    };

    void write(const uint8_t* frame, size_t n);
    void transmit(const uint8_t* frame, size_t n);
    void announceIfDue();
    size_t packClientAnnounce(uint8_t* frame, size_t cap);
    void scan();
    void packet(uint8_t flags, const uint8_t* id, uint8_t index, uint16_t command,
                const uint8_t* payload, uint8_t len);
    void announce(const uint8_t* id, const uint8_t* payload, uint8_t len);
    void forget(uint32_t now);
    void sortDevices();
    bool wait(uint32_t timeoutMs, const volatile bool& done);
    JacdacDevice* findMutable(const uint8_t id[JACDAC_ID_SIZE]);
    Subscription* findSubscription(const uint8_t id[JACDAC_ID_SIZE], uint8_t index);
    uint8_t rank(const uint8_t id[JACDAC_ID_SIZE]) const;
    Kept* kept(uint8_t device, uint16_t generation, uint8_t index, uint16_t reg);
    void keep(uint8_t device, uint16_t generation, uint8_t index, uint16_t reg);
    Holder* holderOf(const uint8_t id[JACDAC_ID_SIZE]);
    const Holder* holderOf(const uint8_t id[JACDAC_ID_SIZE]) const;
    Holder* holderFor(const JacdacModule& module);
    bool otherKind(const Holder& h) const;

    JacdacPort* _port = nullptr;
    bool _started = false;
    volatile uint8_t _busy = 0;

    uint8_t _rx[JACDAC_RX_SIZE] = {};
    size_t _rxLen = 0;

    JacdacDevice _devices[JACDAC_MAX_DEVICES] = {};
    bool _used[JACDAC_MAX_DEVICES] = {};
    uint8_t _order[JACDAC_MAX_DEVICES] = {};
    size_t _count = 0;
    uint16_t _generation = 0;
    uint32_t _checked = 0;
    volatile uint32_t _announced = 0;  // millis() of the last client announce
    volatile uint32_t _ended = 0;      // micros() at the end of the last frame sent
    uint8_t _restarts = 0;
    uint8_t _attaches = 0;

    Subscription _subscriptions[JACDAC_MAX_SUBSCRIPTIONS] = {};
    Holder _holders[JACDAC_MAX_HOLDERS] = {};
    // Zero in every field at first: the object takes no flash (the default logger is chosen in
    // log()).
    void (*_log)(const char* line) = nullptr;
    bool _silent = false;

    // The replies get() reuses for JACDAC_KEEP_MS.
    Kept _kept[JACDAC_MAX_KEPT] = {};

    // The pending get.
    bool _wanted = false;
    uint8_t _wantedId[JACDAC_ID_SIZE] = {};
    uint8_t _wantedIndex = 0;
    uint16_t _wantedCommand = 0;
    volatile bool _replied = false;
    uint8_t _reply[JACDAC_MAX_SIZE] = {};
    uint8_t _replyLen = 0;

    // The pending acked set.
    bool _ackPending = false;
    uint8_t _ackId[JACDAC_ID_SIZE] = {};
    uint16_t _ackCrc = 0;
    volatile bool _acked = false;
};

/// The bus of the Jacdac connector.
extern JacdacBus Jacdac;
