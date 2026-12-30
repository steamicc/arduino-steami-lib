// SPDX-License-Identifier: GPL-3.0-or-later
// Service and Module bases. A module class has one service object per Jacdac service of the
// module; every public method starts with bind(), the single place where discovery, unplugging,
// replacement and restarts are handled.
#pragma once

#include <Arduino.h>
#include <stdint.h>

#include "JacdacBus.h"

/// One service of a device: its class, and where it is once its module is bound.
class JacdacService {
   public:
    explicit JacdacService(uint32_t serviceClass) : _class(serviceClass) {}

    uint32_t serviceClass() const { return _class; }
    const uint8_t* deviceId() const { return _id; }
    uint8_t index() const { return _index; }

   protected:
    /// Reads a register: `len` is the capacity of `out` on entry, the length read on return.
    bool get(uint16_t reg, uint8_t* out, uint8_t& len);
    bool set(uint16_t reg, const uint8_t* payload, uint8_t len);
    void command(uint16_t command, const uint8_t* payload = nullptr, uint8_t len = 0);
    /// A command acknowledged as a set is: sent again when lost.
    bool ackedCommand(uint16_t command, const uint8_t* payload, uint8_t len);

   private:
    friend class JacdacModule;
    uint32_t _class;
    uint8_t _id[JACDAC_ID_SIZE] = {};
    uint8_t _index = 0;
};

class JacdacModule {
   public:
    /// `name` names the module in the messages ("RGB ring"), `className` the class
    /// ("JacdacRgbRing"). `services` lists the service objects of the derived class; a device
    /// with one of the `excludes` classes is not one of this kind. Touches no hardware.
    JacdacModule(const char* name, const char* className, JacdacService* const* services,
                 uint8_t count, const uint32_t* excludes, uint8_t excludeCount, int number);
    /// Frees its module for the other objects (a local object, a new choose()), unless another
    /// object of the same number still uses it.
    virtual ~JacdacModule();
    JacdacModule(const JacdacModule&) = delete;
    JacdacModule& operator=(const JacdacModule&) = delete;

    /// True when the module is on the bus (binds to it if needed).
    bool isConnected();
    /// The device id of the module, 16 hexadecimal digits, or an empty String without it.
    String deviceId();
    /// Asks the module to blink its status LED.
    void identify();

   protected:
    /// Finds the module, binds the services, configures it. False if it is missing.
    bool bind();
    /// True once configure() succeeded.
    bool isConfigured() const { return _configured; }
    /// configure() runs again at the next bind().
    void reconfigure() { _configured = false; }
    /// Writes the settings of the module. False: tried again at the next call.
    virtual bool configure() { return true; }
    /// Run at each bind(), after configure(). For the modules that hear events: a service takes
    /// JACDAC_MAX_LISTENERS objects, so one more takes the first place left free.
    virtual void keepListening() {}
    /// The module is gone and no other one of the kind is free.
    virtual void unbound() {}
    /// The object gives its module back for good (a new choose()): what it kept to write to it
    /// again is forgotten, and the bus forgets it too (JacdacBus::dropState()).
    virtual void forgetWrites() {}
    /// True for a module that needs more current than the connector gives (J05): its chain has a
    /// Power module, that the J01 line names when no module at all is heard.
    virtual bool needsPower() const { return false; }
    /// Says which module is used when others of the kind are free (J02).
    virtual void tellIgnored();
    /// Moves a service object to another index of its device (several services of one class).
    static void moveService(JacdacService& service, uint8_t index) { service._index = index; }

    bool matches(const JacdacDevice& d) const;
    int number() const { return _number; }
    const char* name() const { return _name; }
    const char* kind() const { return _className; }
    /// Waits for a gesture on a free module of the kind (a press, a click, a 10 % move), prints
    /// `text` first, and binds to it for good. `timeoutMs` 0: no time limit, it waits as long
    /// as it takes (in MicroPython, `timeout_ms=0` gives up after one look at the bus). False
    /// when it timed out: the object then stays missing until the next choose().
    bool chooseByGesture(const char* text, uint32_t timeoutMs);

    /// True once bound, and the id of the device bound to (kept while it is unplugged).
    bool bound() const { return _bound; }
    const uint8_t* boundId() const { return _id; }

   private:
    friend class JacdacBus;
    bool isKey(const char* kind, int number) const;
    void tellMissingPower();
    /// Says that the module is not on the bus, and when no module at all is heard (J01).
    void tellMissing();

    const char* _name;
    const char* _className;
    JacdacService* const* _services;
    uint8_t _count;
    const uint32_t* _excludes;
    uint8_t _excludeCount;
    int _number;
    bool _bound = false;
    bool _holding = false;  // counted in the holder of its module, kept while it is unplugged
    uint8_t _id[JACDAC_ID_SIZE] = {};
    uint16_t _generation = 0;
    bool _configured = false;
    bool _boundOnce = false;
    bool _missingSaid = false;
    bool _unmatchable = false;  // choose() timed out
};
