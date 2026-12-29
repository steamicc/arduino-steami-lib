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

/// Internal, for the drivers of this library. One write of a state: the whole command word
/// (JACDAC_SET | register, or a command) and its payload, which stays where the driver keeps
/// it. No length: nothing to send.
struct JacdacWrite {
    const uint8_t* payload;
    uint16_t command;
    uint8_t len;
};

class JacdacBus;

/// Internal, for the drivers of this library: not an API for sketches, it may change. What a
/// driver wrote to one service of a module, given to the bus with JacdacBus::keepState(): the
/// bus sends it again, without the driver, when that module restarts or is plugged back. The bus
/// keeps these writes, not the driver object. Destroyed, it is forgotten by the bus.
class JacdacState {
   public:
    JacdacState() = default;
    ~JacdacState();
    JacdacState(const JacdacState&) = delete;
    JacdacState& operator=(const JacdacState&) = delete;

    /// True when the state of another object took its place (the same service of the same
    /// module), until it is kept again: what this one holds is not what the module was told last.
    bool displaced() const { return _displaced; }
    /// True when it was last kept for a service of the device `id`, even if dropped since.
    bool wasFor(const uint8_t id[JACDAC_ID_SIZE]) const;
    /// True while the bus keeps it for a service of the device `id`: kept, and not dropped since
    /// (by its driver, or by the bus when the device was gone or changed at the time of a replay).
    bool keptFor(const uint8_t id[JACDAC_ID_SIZE]) const;

   private:
    friend class JacdacBus;
    JacdacBus* _bus = nullptr;
    JacdacState* _next = nullptr;  // nullptr too when it is not listed
    const JacdacWrite* _writes = nullptr;
    uint32_t _class = 0;
    uint32_t _notBefore = 0;  // millis() from which the replay wanted may start
    uint32_t _lastAt = 0;     // millis() of its last frame replayed after a restart (see _spaced)
    uint8_t _id[JACDAC_ID_SIZE] = {};
    uint8_t _index = 0;  // 0: never kept
    uint8_t _count = 0;
    uint8_t _left = 0;        // writes of the replay going on still to send
    uint8_t _replays = 0;     // replays in a row, without a write of the sketch in between
    bool _listed = false;     // in the list of its bus
    bool _wanted = false;     // a whole replay is to start, at _notBefore
    bool _spaced = false;     // _lastAt is set: the replay of a restart waits for 2 s after it
    bool _restart = false;    // the replay wanted or going on follows a restart: it sets _lastAt
    bool _resent = false;     // its last frame was sent twice: its start gap was stretched
    bool _displaced = false;  // see displaced()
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

    /// Internal, for the port. The background tick, from the lowest priority interrupt:
    /// pollFromIsr(), then one frame at most, the client announce if it is due, else the next
    /// write of a replay. Does nothing while a public method holds the bus.
    void tickFromIsr();

    /// Internal, for the port. True when the bus has to look at its replays: one is wanted or
    /// going on, and its next frame may leave.
    bool replayDue() const {
        return _replaying && static_cast<int32_t>(millis() - _replayNext) >= 0;
    }

    /// Internal, for the drivers of this library. Keeps the `count` writes of `state`, in the
    /// order to send them, for the service `index` (of class `serviceClass`) of the device `id`.
    /// The bus sends them again by itself, one frame per JACDAC_REPLAY_STEP_MS and without
    /// acknowledgement, when that device announces a restart or comes back:
    /// - always the whole list from its first write, never the end of it alone: a restart seen
    ///   during a replay stops it, and the whole list is sent later;
    /// - the first frame JACDAC_REPLAY_STEP_MS after the announce was read at the earliest, and
    ///   JACDAC_REPLAY_APART_MS after the last frame replayed to that service: a restart seen
    ///   before waits for that moment, it is not lost;
    /// - JACDAC_REPLAY_ROW times in a row at most: after that the bus waits for a keepState()
    ///   with `written` (a module that restarts because of what it is written must not be
    ///   written to for ever);
    /// - before each frame the device must be on the bus and announce the same class at that
    ///   index: otherwise the state is dropped, as by dropState().
    /// One state per service: a state kept for the same device and index is taken out of the
    /// list (displaced()), and this one takes over its count and its time of last replay.
    /// `written` true: the driver has just written all of it itself, with the acknowledgements.
    /// A replay wanted or going on is given up, and the count of replays in a row starts again.
    /// Unless `whole` is false: the driver writes the end of the list right after (the image,
    /// after the settings) and keeps the state again with the outcome. The count goes on, so
    /// that settings acknowledged before an image that never is do not start it again.
    /// `written` false: something was not acknowledged. The bus sends the whole list in the
    /// background JACDAC_REPLAY_STEP_MS later, whatever it replayed before. It is one of the
    /// JACDAC_REPLAY_ROW times, but the replay of a restart seen after it does not wait
    /// JACDAC_REPLAY_APART_MS for these frames. If the replay of a restart was waiting or going
    /// on, it stays one, and one that waits keeps its time.
    /// `writes` and the payloads must live as long as the state is kept, and change only while
    /// a Guard is held.
    void keepState(JacdacState& state, const uint8_t id[JACDAC_ID_SIZE], uint8_t index,
                   uint32_t serviceClass, const JacdacWrite* writes, uint8_t count,
                   bool written = true, bool whole = true);
    /// Internal, for the drivers. For a driver that changed a payload of the state kept for that
    /// service without holding it (a setting shared by two objects of one module). False: no
    /// state is kept for it. `written` false: the change was not acknowledged, the bus sends
    /// the whole list as keepState() does. True: nothing else changes.
    bool touchState(const uint8_t id[JACDAC_ID_SIZE], uint8_t index, bool written);
    /// Internal, for the drivers. Forgets `state`: nothing of it is sent any more.
    void dropState(JacdacState& state);
    /// Internal, for the drivers. Forgets the state kept for that service, whose ever it is.
    void dropState(const uint8_t id[JACDAC_ID_SIZE], uint8_t index);

    /// Internal, for the drivers. Takes the state kept for that service out as a state kept
    /// after it would: nothing of it is sent any more, and its object sees it displaced().
    /// `id` nullptr: the state kept for a service of class `serviceClass` of a module that is no
    /// longer on the bus, if there is only one.
    void displaceState(const uint8_t* id, uint8_t index, uint32_t serviceClass);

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
    void replayOne();
    void queueReplays(const uint8_t id[JACDAC_ID_SIZE]);
    void wantReplay(JacdacState& state, uint32_t now, bool restart, bool spaced);
    void unlist(JacdacState& state);
    void settleReplays();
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
    uint32_t _readAt = 0;              // millis() of the last read that emptied the port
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

    // What the drivers want written again after a restart (keepState()).
    JacdacState* _states = nullptr;
    volatile uint32_t _replayNext = 0;  // millis() before which there is nothing to send
    uint32_t _replayedAt = 0;           // millis() of the last frame replayed
    volatile bool _replaying = false;   // a state has a replay wanted or going on
    bool _replayed = false;             // _replayedAt is set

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
