// SPDX-License-Identifier: GPL-3.0-or-later
// Magnet Sensor of the KittenBot Jacdac kit A. The module tells when a magnet comes and goes;
// the events are decoded in the background, so a magnet shown during delay() is not missed.
#pragma once

#include "JacdacModule.h"

constexpr float JACDAC_DETECTED = 20;  // percent, before any event: "active" at 19-20 % (bench)

class JacdacMagneticFieldLevelService : public JacdacService {
   public:
    JacdacMagneticFieldLevelService() : JacdacService(0x12FE180F) {}
    /// Strength in percent (0 to 100, either pole), NAN without an answer.
    float strength();
};

class JacdacMagnetSensor : public JacdacModule {
   public:
    explicit JacdacMagnetSensor(int number = 0)
        : JacdacModule("Magnet sensor", "JacdacMagnetSensor", _list, 1, nullptr, 0, number) {}
    ~JacdacMagnetSensor() override;

    /// Strength in percent (0 to 100), NAN without the module.
    float strength();
    bool isDetected();
    bool wasDetected();

   protected:
    bool configure() override;
    void unbound() override;

   private:
    static void onEvent(void* ctx, uint8_t code, const uint8_t* payload, uint8_t len);
    void stopListening();

    JacdacMagneticFieldLevelService _field;
    JacdacService* _list[1] = {&_field};
    bool _listening = false;
    uint8_t _heardId[JACDAC_ID_SIZE] = {};
    uint8_t _heardIndex = 0;
    volatile int8_t _state = -1;  // last event: 1 active, 0 inactive, -1 before any
    volatile bool _came = false;
};
