// SPDX-License-Identifier: GPL-3.0-or-later
// The methods shared by the RGB Ring and the RGB Strip. fill() and clear() light the pixels at
// once; setPixel() changes a buffer that show() sends. Colours are three numbers from 0 to 255; a
// call with a NAN or infinite value is ignored. The LED current cap is shared between all the
// bound rings and strips.
#pragma once

#include "JacdacModule.h"

constexpr uint8_t JACDAC_RING_BRIGHTNESS = 26;  // u0.8, about 10 %: blinding at close range
constexpr uint16_t JACDAC_LED_BUDGET_MA = 60;   // all together: the connector gives 100 mA

class JacdacPixelService : public JacdacService {
   public:
    using JacdacService::JacdacService;
    virtual ~JacdacPixelService() = default;
    /// Shows `len / 3` pixels, three bytes each.
    virtual void setPixels(const uint8_t* data, uint8_t len) = 0;
    /// Number of pixels, 0 without an answer.
    virtual int numPixels() = 0;
    bool setBrightness(uint8_t value);
    bool setMaxPower(uint16_t milliamps);
};

class JacdacPixels : public JacdacModule {
   public:
    ~JacdacPixels() override;

    void fill(float red, float green, float blue);
    void clear();
    void setPixel(float i, float red, float green, float blue);
    void show();
    void setBrightness(float percent);
    int numPixels();

    /// Bound to a module that is still on the bus (for the shared current cap).
    bool isOnBus() const;

   protected:
    /// `buffer` holds three bytes for each of the `maxPixels` pixels.
    JacdacPixels(const char* name, const char* className, JacdacService* const* services,
                 int number, JacdacPixelService& leds, uint8_t* buffer, uint8_t maxPixels)
        : JacdacModule(name, className, services, 1, nullptr, 0, number),
          _leds(leds),
          _buffer(buffer),
          _maxPixels(maxPixels) {}

    bool configure() override;
    void unbound() override;

   private:
    bool ready();
    void applyShare();

    JacdacPixelService& _leds;
    uint8_t* _buffer;
    uint8_t _maxPixels;
    uint8_t _brightness = JACDAC_RING_BRIGHTNESS;
    uint8_t _count = 0;
    int32_t _share = -1;  // max_power last acknowledged, -1 before
};
