// SPDX-License-Identifier: GPL-3.0-or-later
// Accelerometer of the KittenBot Jacdac kit B. Not the accelerometer of the board, which is
// SteamiAccelerometer. The module tells the gestures; they are decoded in the background, so a
// shake made during delay() is not missed.
//
// The chip is turned a quarter turn and upside down on the module: its axes and its gestures
// are corrected here, for a module held with its text readable, as on the micro:bit (flat,
// components up: z = -1, FACE_UP; left edge down: x = -1, TILT_LEFT; bottom edge down: y = 1,
// TILT_UP).
#pragma once

#include "JacdacSensorModule.h"

/// Forces on the three axes, in g.
struct JacdacForces {
    float x;
    float y;
    float z;
};

/// The gestures, in the order of the event codes, which name the first six otherwise.
enum class JacdacGesture : uint8_t {
    TILT_LEFT,
    TILT_RIGHT,
    TILT_DOWN,
    TILT_UP,
    FACE_DOWN,
    FACE_UP,
    FREEFALL,
    FORCE_3G,
    FORCE_6G,
    FORCE_8G,
    SHAKE,
    FORCE_2G,
};

class JacdacAccelerometerService : public JacdacSensorService {
   public:
    JacdacAccelerometerService() : JacdacSensorService(0x1F140409) {}
    /// Forces in g, NAN on the three axes without an answer.
    JacdacForces forces();
};

class JacdacAccelerometer : public JacdacSensorModule {
   public:
    explicit JacdacAccelerometer(int number = 0)
        : JacdacSensorModule("Accelerometer module", "JacdacAccelerometer", _list, 1, number) {}
    ~JacdacAccelerometer() override;

    /// Forces in g, NAN on the three axes without the module or while it sleeps.
    JacdacForces read();
    float x() { return read().x; }
    float y() { return read().y; }
    float z() { return read().z; }
    /// Strength of the whole force in g (1 at rest), NAN without the module.
    float strength();
    /// True once if the gesture was made since the last call.
    bool wasGesture(JacdacGesture gesture);

   protected:
    bool configure() override;
    void keepListening() override;
    void unbound() override;

   private:
    static void onEvent(void* ctx, uint8_t code, const uint8_t* payload, uint8_t len);
    void stopListening();

    JacdacAccelerometerService _accelerometer;
    JacdacService* _list[1] = {&_accelerometer};
    bool _listening = false;
    uint8_t _heardId[JACDAC_ID_SIZE] = {};
    uint8_t _heardIndex = 0;
    volatile uint16_t _seen = 0;  // one bit per gesture
    bool _wokenAhead = false;     // by a read, before the announce of its restart
};
