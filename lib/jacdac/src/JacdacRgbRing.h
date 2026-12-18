// SPDX-License-Identifier: GPL-3.0-or-later
// RGB Ring of the Jacdac kit. fill() and clear() light the ring at once; setPixel() changes a
// buffer that show() sends. Colours are three numbers from 0 to 255; a call with a NAN or
// infinite value is ignored. The LED current cap is shared between the bound rings.
#pragma once

#include "JacdacModule.h"

constexpr uint8_t JACDAC_RING_BRIGHTNESS = 26;  // u0.8, about 10 %: blinding at close range
constexpr uint16_t JACDAC_LED_BUDGET_MA = 60;  // all the rings together: the connector gives 100 mA
constexpr uint8_t JACDAC_RING_MAX_PIXELS = 64;  // a ring announcing more uses the first 64

class JacdacLedService : public JacdacService {
   public:
    JacdacLedService() : JacdacService(0x1609D4F0) {}
    bool setPixels(const uint8_t* data, uint8_t len);
    bool setBrightness(uint8_t value);
    bool setMaxPower(uint16_t milliamps);
    /// Number of pixels, 0 without an answer.
    int numPixels();
};

class JacdacRgbRing : public JacdacModule {
   public:
    explicit JacdacRgbRing(int number = 0)
        : JacdacModule("RGB ring", "JacdacRgbRing", _list, 1, nullptr, 0, number) {}
    ~JacdacRgbRing() override;

    void fill(float red, float green, float blue);
    void clear();
    void setPixel(float i, float red, float green, float blue);
    void show();
    void setBrightness(float percent);
    int numPixels();

    /// Bound to a ring that is still on the bus (for the shared current cap).
    bool isOnBus() const;

   protected:
    bool configure() override;
    void unbound() override;

   private:
    bool ready();
    void applyShare();

    JacdacLedService _led;
    JacdacService* _list[1] = {&_led};
    uint8_t _brightness = JACDAC_RING_BRIGHTNESS;
    uint8_t _count = 0;
    uint8_t _buffer[3 * JACDAC_RING_MAX_PIXELS] = {};
    int32_t _share = -1;  // max_power last acknowledged, -1 before
};
