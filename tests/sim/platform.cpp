// SPDX-License-Identifier: GPL-3.0-or-later

// What a simulator provides: the serial port, the functions of SteamiPlatform.h and the source of
// the microphone, which replace the weak ones of the library.

#include <Arduino.h>
#include <SteamiPdmSource.h>
#include <SteamiPlatform.h>
#include <stdio.h>
#include <string.h>

SimSerial Serial;

size_t SimSerial::write(uint8_t c) {
    return fputc(c, stdout) == EOF ? 0 : 1;
}

void steamiUniqueId(uint8_t id[STEAMI_UNIQUE_ID_SIZE]) {
    static const uint8_t SIM_ID[] = "STeaMi-SIM-0";
    static_assert(sizeof(SIM_ID) > STEAMI_UNIQUE_ID_SIZE, "12 characters");
    memcpy(id, SIM_ID, STEAMI_UNIQUE_ID_SIZE);
}

uint32_t steamiEntropy() {
    static uint32_t draws = 0;
    return ++draws;
}

uint32_t steamiCycleCounter() {
    return micros() * 64;  // 64 MHz
}

namespace {

// One block a millisecond, holding one period of a 1 kHz square wave: three bits out of four set,
// then one out of four.
class SimPdmSource final : public SteamiPdmSource {
   public:
    bool begin(SteamiPdmBlockHandler handler) override {
        for (size_t i = 0; i < IMP34DT05_PDM_BYTES_PER_BLOCK; i++) {
            _block[i * IMP34DT05_SAI_SLOTS] = i < IMP34DT05_PDM_BYTES_PER_BLOCK / 2 ? 0xEE : 0x88;
        }
        _handler = handler;
        return true;
    }
    bool start() override {
        clockHook() = [this] { _handler(_block, sizeof(_block)); };
        return true;
    }
    void stop() override { clockHook() = nullptr; }
    void end() override { stop(); }

   private:
    SteamiPdmBlockHandler _handler = nullptr;
    uint8_t _block[IMP34DT05_SAI_BYTES_PER_BLOCK] = {};
};

}  // namespace

SteamiPdmSource* steamiPdmDefaultSource() {
    static SimPdmSource source;
    return &source;
}
