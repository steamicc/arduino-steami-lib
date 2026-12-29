// SPDX-License-Identifier: GPL-3.0-or-later
// The methods shared by the RGB Ring and the RGB Strip. fill() and clear() light the pixels at
// once; setPixel() changes a buffer that show() sends. Colours are three numbers from 0 to 255; a
// call with a NAN or infinite value is ignored. The LED current cap is shared between all the
// rings and strips on the bus that got an object, even once that object is destroyed.
// The object keeps a copy of the image shown: a module that restarted, or one with as many LEDs
// that replaced it, gets it again at the next call, after its brightness and its current cap.
// The bus is given the same writes (JacdacBus::keepState()) and sends them again by itself, in
// the background, to the same module when it restarts or is plugged back, or when the module did
// not acknowledge one of them. Not to a module that was away while the budget was shared again.
#pragma once

#include "JacdacModule.h"

constexpr uint8_t JACDAC_RING_BRIGHTNESS = 26;  // u0.8, about 10 %: blinding at close range
constexpr uint16_t JACDAC_LED_BUDGET_MA = 60;   // all together: the connector gives 100 mA
// What the payload showing an image may hold besides three bytes per pixel (the light program of
// a strip).
constexpr uint8_t JACDAC_PIXELS_PAYLOAD_EXTRA = 5;

class JacdacPixelService : public JacdacService {
   public:
    using JacdacService::JacdacService;
    virtual ~JacdacPixelService() = default;
    /// Writes in `out` the payload that shows `len / 3` pixels, three bytes each, and returns
    /// its length: `len` + JACDAC_PIXELS_PAYLOAD_EXTRA at most.
    virtual uint8_t packPixels(const uint8_t* data, uint8_t len, uint8_t* out) const = 0;
    /// The command word that takes that payload: a register to set, or a command.
    virtual uint16_t pixelsCommand() const = 0;
    /// Sends a payload of packPixels(). True once acknowledged.
    bool showPacked(const uint8_t* payload, uint8_t len);
    /// Number of pixels, 0 without an answer.
    virtual int numPixels() = 0;
    bool setBrightness(uint8_t value);
};

class JacdacPixels : public JacdacModule {
   public:
    void fill(float red, float green, float blue);
    void clear();
    void setPixel(float i, float red, float green, float blue);
    void show();
    void setBrightness(float percent);
    int numPixels();

   protected:
    /// `buffer` holds three bytes for each of the `maxPixels` pixels, the image being drawn,
    /// then as many and JACDAC_PIXELS_PAYLOAD_EXTRA more: the payload of the image shown.
    JacdacPixels(const char* name, const char* className, JacdacService* const* services,
                 int number, JacdacPixelService& leds, uint8_t* buffer, uint8_t maxPixels)
        : JacdacModule(name, className, services, 1, nullptr, 0, number),
          _leds(leds),
          _buffer(buffer),
          _maxPixels(maxPixels) {}

    bool configure() override;
    void forgetWrites() override;
    /// What configure() writes before the settings (the length of a strip). False: it was not
    /// acknowledged, the rest is not written.
    virtual bool configureFirst() { return true; }
    /// A write the background sends before the brightness (the length of a strip). Forgotten
    /// when the object goes to another module.
    void setFirstWrite(const JacdacWrite& write) { _writes[0] = write; }
    /// Gives the writes to the bus, for the module bound. `written`: this call wrote them all and
    /// got their acknowledgements; false, the bus writes them in the background. `whole` false:
    /// the image is still to write in this call (see JacdacBus::keepState()).
    void keepState(bool written, bool whole = true);
    /// True while the bus keeps the writes for the module bound: false before the first
    /// configure() that got its number of LEDs, and once the bus dropped them.
    bool kept() const { return _state.keptFor(boundId()); }

   private:
    bool ready();
    void send();
    void leaveOldModule();
    uint8_t* shown() const { return _buffer + 3 * static_cast<size_t>(_maxPixels); }

    JacdacPixelService& _leds;
    uint8_t* _buffer;
    uint8_t _maxPixels;
    uint8_t _brightness = JACDAC_RING_BRIGHTNESS;
    uint8_t _count = 0;
    uint8_t _shown = 0;     // pixels of the image shown, sent again after a restart; 0: none
    uint8_t _shownLen = 0;  // length of its payload
    bool _drawing = false;  // in fill() or show(): an image follows what configure() writes
    // What the bus writes again in the background: a first write (none for a ring), the
    // brightness, the current cap, the image.
    JacdacWrite _writes[4] = {};
    JacdacState _state;
};
