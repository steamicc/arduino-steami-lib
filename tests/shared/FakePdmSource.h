// SPDX-License-Identifier: GPL-3.0-or-later
// A PDM source fed by the test, in place of the SAI1 of the board. Include it from the test file
// only: it defines steamiPdmDefaultSource(), which replaces the weak one of the library.
#pragma once

#include <SteamiPdmSource.h>

class FakePdmSource final : public SteamiPdmSource {
   public:
    /// False: the board has no source, steamiPdmDefaultSource() returns nullptr.
    bool present = false;
    /// What begin() and start() answer.
    bool beginResult = true;
    bool startResult = true;
    /// How many times begin() was called.
    int begins = 0;

    bool begin(SteamiPdmBlockHandler handler) override {
        begins++;
        if (!beginResult) {
            return false;
        }
        _handler = handler;
        return true;
    }
    bool start() override {
        _started = startResult && _handler != nullptr;
        return _started;
    }
    void stop() override { _started = false; }
    void end() override {
        _started = false;
        _handler = nullptr;
    }

    /// Hands one block to the driver, as the DMA interrupt does, between start() and stop().
    void feed(const uint8_t* data, size_t length) {
        if (_started) {
            _handler(data, length);
        }
    }

    /// True between begin() and end().
    bool begun() const { return _handler != nullptr; }

   private:
    SteamiPdmBlockHandler _handler = nullptr;
    bool _started = false;
};

inline FakePdmSource& fakePdmSource() {
    static FakePdmSource source;
    return source;
}

SteamiPdmSource* steamiPdmDefaultSource() {
    return fakePdmSource().present ? &fakePdmSource() : nullptr;
}
