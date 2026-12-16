// SPDX-License-Identifier: GPL-3.0-or-later
// Keycap Button and Rotary Button of the KittenBot Jacdac kit A. Presses are counted from the
// button's events, decoded in the background, so a press made during delay() is not lost.
#pragma once

#include "JacdacModule.h"

constexpr float JACDAC_PRESSED = 0.5f;  // pressure from which the button counts as held
constexpr uint8_t JACDAC_MAX_PRESSES = 255;

class JacdacButtonService : public JacdacService {
   public:
    JacdacButtonService() : JacdacService(0x1473A263) {}
    /// Pressure from 0 to 1 (0 or 1 on the kit buttons), NAN without an answer.
    float pressure();
};

class JacdacRotaryEncoderService : public JacdacService {
   public:
    JacdacRotaryEncoderService() : JacdacService(0x10FA29C9) {}
    /// Position in clicks (20 per turn, up clockwise), NAN without an answer.
    float position();
};

/// The button methods, shared by the Keycap Button and the Rotary Button.
class JacdacPresses : public JacdacModule {
   public:
    ~JacdacPresses() override;

    bool isPressed();
    bool wasPressed();
    bool wasReleased();
    int getPresses();
    /// Prints `text`, waits until a free module of the kind is pressed, turned or moved, and
    /// binds to it. 0: no timeout. False when it timed out.
    bool choose(const char* text, uint32_t timeoutMs = 0) {
        return chooseByGesture(text, timeoutMs);
    }

   protected:
    JacdacPresses(const char* name, const char* className, JacdacService* const* services,
                  uint8_t count, const uint32_t* excludes, uint8_t excludeCount, int number,
                  JacdacButtonService& button)
        : JacdacModule(name, className, services, count, excludes, excludeCount, number),
          _button(button) {}

    bool configure() override;
    void unbound() override;

   private:
    static void onEvent(void* ctx, uint8_t code, const uint8_t* payload, uint8_t len);
    void stopListening();

    JacdacButtonService& _button;
    bool _listening = false;
    uint8_t _heardId[JACDAC_ID_SIZE] = {};
    uint8_t _heardIndex = 0;
    volatile bool _pressed = false;
    volatile bool _released = false;
    volatile uint8_t _presses = 0;
};

constexpr uint32_t JACDAC_KEYCAP_EXCLUDES[] = {0x10FA29C9};  // a Rotary Button has a button too

class JacdacKeycapButton : public JacdacPresses {
   public:
    explicit JacdacKeycapButton(int number = 0)
        : JacdacPresses("Keycap button", "JacdacKeycapButton", _list, 1, JACDAC_KEYCAP_EXCLUDES, 1,
                        number, _button) {}

   private:
    JacdacButtonService _button;
    JacdacService* _list[1] = {&_button};
};

class JacdacRotaryButton : public JacdacPresses {
   public:
    explicit JacdacRotaryButton(int number = 0)
        : JacdacPresses("Rotary button", "JacdacRotaryButton", _list, 2, nullptr, 0, number,
                        _button) {}

    /// Position in clicks (20 per turn, up clockwise), NAN without the module.
    float position();

   private:
    JacdacRotaryEncoderService _encoder;
    JacdacButtonService _button;
    JacdacService* _list[2] = {&_encoder, &_button};
};
