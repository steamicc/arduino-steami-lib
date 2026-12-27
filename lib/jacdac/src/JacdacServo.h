// SPDX-License-Identifier: GPL-3.0-or-later
// Servo module of the KittenBot Jacdac kit B. It drives two servos, one Jacdac service each: one
// object per output. The object keeps the angle it set: the same module, restarted, gets it again
// at the next call, before its output is switched on. Another module in its place is left alone.
#pragma once

#include "JacdacModule.h"

class JacdacServoService : public JacdacService {
   public:
    JacdacServoService() : JacdacService(0x12FC9103) {}
    bool setAngle(float degrees);
    bool setEnabled(bool enabled);
};

class JacdacServo : public JacdacModule {
   public:
    /// `output` is 1 or 2, as written on the module.
    explicit JacdacServo(int number = 0, int output = 1)
        : JacdacModule("Servo", "JacdacServo", _list, 1, nullptr, 0, number), _output(output) {}

    /// Turns the servo to `degrees`; the module applies its own limits.
    void setAngle(float degrees);

   protected:
    bool configure() override;
    bool needsPower() const override { return true; }

   private:
    JacdacServoService _servo;
    JacdacService* _list[1] = {&_servo};
    int _output;
    bool _found = false;     // the module has this output
    bool _enabled = false;   // the output is switched on
    bool _hasAngle = false;  // `_angle` was set on the module `_angleId`
    bool _setting = false;   // setAngle() is running: its angle replaces the one set
    float _angle = 0;
    uint8_t _angleId[JACDAC_ID_SIZE] = {};
};
