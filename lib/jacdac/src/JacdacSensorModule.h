// SPDX-License-Identifier: GPL-3.0-or-later
// Base of the sensors of the KittenBot Jacdac kit B and of the Climate Action Kit. Those of the
// kit B sleep after a power-up: asleep, a sensor answers zeros or nothing, and tells no event. It
// is woken before its first use, and again after a restart. A sensor that never sleeps only has to
// acknowledge the request. Once woken by a call, a sensor that restarts is also woken by the bus
// itself, in the background (JacdacBus::keepState()): its events are heard before the next call.
#pragma once

#include <math.h>

#include "JacdacModule.h"

constexpr uint32_t JACDAC_WAKE_MS = 500;    // 175 ms at most seen on the kit
constexpr uint32_t JACDAC_SETTLE_MS = 200;  // the first forces are too small, and ready may be
                                            // told too early

/// A service with a sleep mode.
class JacdacSensorService : public JacdacService {
   public:
    using JacdacService::JacdacService;
    /// Asks the sensor to measure. False without an acknowledgement.
    bool wakeUp();
    /// True once it measures, and for a sensor that does not tell its status.
    bool ready();
    /// The status told: 0 when it measures, -1 without an answer.
    int status();

   protected:
    /// get() of the reading. False too while the sensor tells that it is not ready: what it
    /// answers then (a 0 with the reference firmware) is not a measure.
    bool reading(uint8_t* out, uint8_t& len);

   private:
    friend class JacdacSensorModule;
    /// Asks for a reading without waiting for it: some sensors are never ready before.
    void askFirstReading();
    bool _ready = true;  // as told at the last wake-up
    bool _told = false;  // it told its status then
    JacdacState _state;  // the wake-up, which the bus writes again in the background
};

class JacdacSensorModule : public JacdacModule {
   protected:
    /// As JacdacModule, for a class whose services are all JacdacSensorService. A sensor not
    /// ready after JACDAC_WAKE_MS is connected, but gives no reading yet.
    JacdacSensorModule(const char* name, const char* className, JacdacService* const* services,
                       uint8_t count, int number)
        : JacdacModule(name, className, services, count, nullptr, 0, number),
          _sensors(services),
          _sensorCount(count) {}

    bool configure() override;
    void forgetWrites() override;

    /// What a reading of 0 of a service is worth, from the status of the sensor: a sensor that
    /// restarted answers 0 until it is woken, and its announce may be still to come.
    enum class Zero : uint8_t {
        MEASURED,  // the sensor measures
        WOKEN,     // it slept, and was woken: read again
        NONE,      // no measure: it still sleeps, or did not tell its status
    };
    Zero zeroOf(JacdacSensorService& service);

    /// What the method `read` of the service gives, NAN without the module or while it sleeps.
    /// A sensor that does not tell its status is believed.
    template <typename Service>
    float measure(Service& service, float (Service::*read)()) {
        JacdacBus::Guard guard(Jacdac);
        if (!bind()) {
            return NAN;
        }
        const float value = (service.*read)();
        if (value != 0 || !told(service)) {
            return value;
        }
        const Zero zero = zeroOf(service);
        return zero == Zero::MEASURED ? value : zero == Zero::WOKEN ? (service.*read)() : NAN;
    }

   private:
    static bool told(const JacdacSensorService& service) { return service._told; }
    JacdacSensorService& sensor(uint8_t i) const {
        return *static_cast<JacdacSensorService*>(_sensors[i]);
    }

    JacdacService* const* _sensors;
    uint8_t _sensorCount;
    // Woken by a reading, before the announce of its restart.
    bool _wokenAhead = false;
    uint8_t _wokenId[JACDAC_ID_SIZE] = {};
};
