// SPDX-License-Identifier: GPL-3.0-or-later
// Servo module of the KittenBot Jacdac kit B. It drives two servos, and the Breakout Board of the
// Climate Action Kit three, one Jacdac service each: one object per output. The object keeps the
// angle it set: the same module, restarted, gets it again at the next call, before its output is
// switched on. Another module in its place is left alone. Once the module acknowledged both, the
// bus is given the same two writes (JacdacBus::keepState()) and sends them again by itself, in the
// background, to that same module when it restarts or is plugged back.
#pragma once

#include "JacdacModule.h"

class JacdacServoService : public JacdacService {
   public:
    JacdacServoService() : JacdacService(0x12FC9103) {}
    /// Writes the angle as the module takes it: `payload`, sent by setAngle().
    static void packAngle(float degrees, uint8_t payload[4]);
    bool setAngle(const uint8_t payload[4]);
    bool setEnabled(bool enabled);
};

class JacdacServo : public JacdacModule {
   public:
    /// `output` is 1 or 2, as written on the module, or 1 to 3 on the Breakout Board (L, M, R).
    explicit JacdacServo(int number = 0, int output = 1)
        : JacdacModule("Servo", "JacdacServo", _list, 1, nullptr, 0, number), _output(output) {}

    /// Turns the servo to `degrees`; the module applies its own limits.
    void setAngle(float degrees);

   protected:
    bool configure() override;
    void forgetWrites() override;
    bool needsPower() const override { return true; }

   private:
    void forgetAngle();
    void keepState();

    JacdacServoService _servo;
    JacdacService* _list[1] = {&_servo};
    int _output;
    bool _found = false;     // the module has this output
    bool _enabled = false;   // the output is switched on
    bool _hasAngle = false;  // `_angle` was set on the module `_angleId`
    uint8_t _angle[4] = {};  // as written to the module
    uint8_t _angleId[JACDAC_ID_SIZE] = {};
    // What the bus writes again in the background: the angle, then the output switched on.
    JacdacWrite _writes[2] = {};
    JacdacState _state;
};
