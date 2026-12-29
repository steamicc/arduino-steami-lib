// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Host-side stand-in for STM32duinoBLE: the part SteamiRadio uses. Like the BLE HCI Layer stack
// of the STM32WB55, it refuses to advertise during a scan and to scan during an advertisement
// (the call returns 0 and is counted in refused). Frames heard with hear() reach the
// BLEDiscovered handler at the next poll(), while scanning.

#include <cstdint>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

#include "Arduino.h"
#include "WString.h"

enum BLEDeviceEvent : uint8_t { BLEConnected = 0, BLEDisconnected = 1, BLEDiscovered = 2 };

class BLEDevice {
   public:
    BLEDevice() = default;
    BLEDevice(const std::string& address, int rssi, const uint8_t* data, int length)
        : _address(address), _rssi(rssi), _length(length) {
        if (length > 0) {  // memcpy() takes no null pointer, even for 0 bytes
            std::memcpy(_data, data, static_cast<size_t>(length));
        }
    }

    String address() const { return String(_address); }
    int rssi() { return _rssi; }
    int advertisementData(uint8_t value[], int length) const {
        const int n = length < _length ? length : _length;
        std::memcpy(value, _data, static_cast<size_t>(n));
        return n;
    }

   private:
    std::string _address;
    int _rssi = 127;
    uint8_t _data[62] = {};
    int _length = 0;
};

typedef void (*BLEDeviceEventHandler)(BLEDevice device);

class BLEAdvertisingData {
   public:
    bool setRawData(const uint8_t* data, int length) {
        if (length > 31) {
            return false;
        }
        _data = data;
        _length = length;
        return true;
    }
    const uint8_t* rawData() const { return _data; }
    int rawDataLength() const { return _length; }

   private:
    const uint8_t* _data = nullptr;
    int _length = 0;
};

/// One call to the radio, for the tests: "advertise", "stopAdvertise", "scan" or "stopScan".
struct FakeBleCall {
    std::string what;
    std::vector<uint8_t> frame;  // advertise: the frame sent
    uint32_t at = 0;             // millis() of the call
    uint16_t units = 0;          // advertise: the interval set, in 0.625 ms steps
    bool connectable = true;     // advertise: the connectable flag set
    bool accepted = true;        // advertise: the stack took it
};

class FakeBLELocalDevice {
   public:
    // --- API of BLELocalDevice ---

    int begin() {
        beginCalls++;
        if (failBegin) {
            return 0;
        }
        started = true;
        return 1;
    }
    String address() const { return String(mac); }
    void setConnectable(bool on) { connectable = on; }
    void setAdvertisingInterval(uint16_t units) { intervalUnits = units; }
    void setAdvertisingData(BLEAdvertisingData& data) { _pending = data; }
    int advertise() {
        std::vector<uint8_t> f(_pending.rawData(), _pending.rawData() + _pending.rawDataLength());
        calls.push_back({"advertise", f, millis(), intervalUnits, connectable, true});
        if (scanning || failNext) {
            failNext = false;
            refused++;
            calls.back().accepted = false;
            return 0;
        }
        advertising = true;
        frame = f;
        advertisedConnectable = connectable;
        advertisedUnits = intervalUnits;
        return 1;
    }
    void stopAdvertise() {
        calls.push_back({"stopAdvertise", {}, millis(), 0, true, true});
        advertising = false;
    }
    int scan(bool withDuplicates) {
        calls.push_back({"scan", {}, millis(), 0, true, true});
        duplicates = withDuplicates;
        if (advertising || failNext) {
            failNext = false;
            refused++;
            scanning = true;  // as GAP: marked running before the stack answers
            return 0;
        }
        scanning = true;
        return 1;
    }
    int stopScan() {
        calls.push_back({"stopScan", {}, millis(), 0, true, true});
        scanning = false;
        _queue.clear();
        return 1;
    }
    void poll() {
        while (scanning && !_queue.empty()) {
            BLEDevice d = _queue.front();
            _queue.pop_front();
            if (handler != nullptr) {
                handler(d);
            }
        }
    }
    void setEventHandler(BLEDeviceEvent event, BLEDeviceEventHandler h) {
        if (event == BLEDiscovered) {
            handler = h;
        }
    }

    // --- Test side ---

    /// A frame on the air from `address`: delivered at the next poll() while scanning. Returns
    /// whether the radio scans.
    bool hear(const std::string& address, int rssi, const std::vector<uint8_t>& data) {
        if (!scanning) {
            return false;
        }
        _queue.emplace_back(address, rssi, data.data(), static_cast<int>(data.size()));
        return true;
    }

    /// Back to a radio never started, as at power on.
    void reset() { *this = FakeBLELocalDevice(); }

    /// Calls named `what`.
    int count(const std::string& what) const {
        int n = 0;
        for (const FakeBleCall& c : calls) {
            n += c.what == what ? 1 : 0;
        }
        return n;
    }

    std::string mac = "c0:ff:ee:00:37:de";
    bool failBegin = false;
    bool failNext = false;  // the next advertise() or scan() is refused once
    bool started = false;
    bool connectable = true;
    bool advertising = false;
    bool advertisedConnectable = true;
    bool scanning = false;
    bool duplicates = false;
    uint16_t intervalUnits = 0;
    uint16_t advertisedUnits = 0;
    int beginCalls = 0;
    int refused = 0;
    std::vector<uint8_t> frame;  // on the air while advertising
    std::vector<FakeBleCall> calls;
    BLEDeviceEventHandler handler = nullptr;

   private:
    BLEAdvertisingData _pending;
    std::deque<BLEDevice> _queue;
};

inline FakeBLELocalDevice
    BLE;  // NOLINT(bugprone-throwing-static-initialization): global in the library
