// SPDX-License-Identifier: GPL-3.0-or-later

// The radio driver of codal-stm32, for the tests on the computer: what CodalBle.cpp uses of it,
// over a radio with the rules of the BLE HCI Layer stack. That one refuses to advertise during a
// scan, to scan during an advertisement, and to change the parameters of what runs.

#pragma once

#include <stdint.h>

#include <array>
#include <deque>
#include <vector>

enum class AdvertisingType : uint8_t { ADV_IND = 0, ADV_NONCONN_IND = 3 };
enum class OwnAddressType : uint8_t { PUBLIC = 0, RANDOM = 1 };
enum class ScanType : uint8_t { PASSIVE = 0, ACTIVE = 1 };

struct FakeRadio {
    bool installed = true;  // the wireless stack answers
    bool ready = false;
    std::array<uint32_t, 2> random = {0x11223344, 0x55667788};
    std::array<uint8_t, 6> address = {};
    bool advertising = false;
    bool scanning = false;
    AdvertisingType type = AdvertisingType::ADV_IND;
    float interval = 0;
    float window = 0;
    bool active = false;
    bool filtersDuplicates = false;
    bool ownRandomAddress = false;
    std::vector<uint8_t> data;
    std::vector<std::vector<uint8_t>> sent;  // each advertisement started
    int refused = 0;
    std::deque<uint8_t> bytes;  // the events, as on a serial link

    bool allow(bool condition) {
        refused += condition ? 0 : 1;
        return condition;
    }

    void event(uint8_t code, const std::vector<uint8_t>& payload) {
        bytes.push_back(0x04);
        bytes.push_back(code);
        bytes.push_back(static_cast<uint8_t>(payload.size()));
        bytes.insert(bytes.end(), payload.begin(), payload.end());
    }

    /// An advertisement on the air. `last` is the last byte of the address c0:01:02:03:04:XX.
    void hear(uint8_t type, uint8_t last, const std::vector<uint8_t>& data, int8_t rssi = -60) {
        if (!scanning) {
            return;
        }
        std::vector<uint8_t> p = {0x02,
                                  1,
                                  type,
                                  0x01,
                                  last,
                                  0x04,
                                  0x03,
                                  0x02,
                                  0x01,
                                  0xC0,
                                  static_cast<uint8_t>(data.size())};
        p.insert(p.end(), data.begin(), data.end());
        p.push_back(static_cast<uint8_t>(rssi));
        event(0x3E, p);
    }
};

inline FakeRadio fakeRadio;

class HCI_SharedMemory {
   public:
    bool init() { return fakeRadio.installed; }
    bool resetSoftware() {
        fakeRadio.ready = fakeRadio.installed;
        fakeRadio.advertising = false;
        fakeRadio.scanning = false;
        return fakeRadio.ready;
    }
    std::array<uint32_t, 2> leRand() { return fakeRadio.random; }
    bool setEventMask(uint32_t, uint32_t) { return true; }
    bool leSetEventMask(uint32_t, uint32_t) { return true; }
    bool leSetRandomAddress(uint8_t* address) {
        for (size_t i = 0; i < 6; i++) {
            fakeRadio.address[i] = address[i];
        }
        return fakeRadio.allow(!fakeRadio.advertising && !fakeRadio.scanning);
    }
    bool leSetAdvertisingParameters(float min, float, AdvertisingType type, OwnAddressType own) {
        fakeRadio.interval = min;
        fakeRadio.type = type;
        fakeRadio.ownRandomAddress = own == OwnAddressType::RANDOM;
        return fakeRadio.allow(!fakeRadio.advertising);
    }
    bool leSetAdvertisingData(uint8_t size, uint8_t* data) {
        fakeRadio.data.assign(data, data + size);
        return true;
    }
    bool leSetAdvertisingEnable(bool enable) {
        if (!fakeRadio.allow(!enable || !fakeRadio.scanning)) {
            return false;
        }
        fakeRadio.advertising = enable;
        if (enable) {
            fakeRadio.sent.push_back(fakeRadio.data);
        }
        return true;
    }
    bool leSetScanParameters(ScanType type, float interval, float window, OwnAddressType) {
        fakeRadio.active = type == ScanType::ACTIVE;
        fakeRadio.window = window / interval;
        return fakeRadio.allow(!fakeRadio.scanning);
    }
    bool leSetScanEnable(bool enable, bool filterDuplicate = false) {
        if (!fakeRadio.allow(!enable || !fakeRadio.advertising)) {
            return false;
        }
        fakeRadio.scanning = enable;
        fakeRadio.filtersDuplicates = filterDuplicate;
        return true;
    }

   protected:
    uint8_t available() {
        return static_cast<uint8_t>(fakeRadio.bytes.size() > 255 ? 255 : fakeRadio.bytes.size());
    }
    void readBytes(uint8_t* data, uint8_t size) {
        for (uint8_t i = 0; i < size; i++) {
            data[i] = fakeRadio.bytes.front();
            fakeRadio.bytes.pop_front();
        }
    }
};
