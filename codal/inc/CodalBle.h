// SPDX-License-Identifier: GPL-3.0-or-later

// The object BLE of STM32duinoBLE for CODAL: only what SteamiRadio uses, on the radio driver of
// codal-stm32 (HCI_SharedMemory). It advertises without connection and scans, and nothing else.
// Internal to the library: a program uses SteamiRadio.
//
// The names are those of STM32duinoBLE, in a namespace: codal-stm32 has another class BLEDevice.

#pragma once

#include <SteamiString.h>
#include <stdint.h>

namespace steami_ble {

enum BLEDeviceEvent : uint8_t { BLEDiscovered };

/// A device heard: its advertisement, followed by its scan response when it has one.
class BLEDevice {
   public:
    static constexpr int DATA_MAX = 2 * 31;

    BLEDevice(const uint8_t address[6], int rssi) : _rssi(rssi) {
        for (int i = 0; i < 6; i++) {
            _address[i] = address[i];
        }
    }

    /// Adds data at the end, cut to the room left.
    void append(const uint8_t* data, int length);

    SteamiString address() const;  ///< "c0:01:02:03:04:05"
    int rssi() const { return _rssi; }
    /// Copies the data, cut to `length` bytes. Returns the bytes copied.
    int advertisementData(uint8_t value[], int length) const;

   private:
    uint8_t _address[6];  // as on the air: the last byte first
    int _rssi;
    uint8_t _data[DATA_MAX] = {};
    int _length = 0;
};

typedef void (*BLEDeviceEventHandler)(BLEDevice device);

/// Keeps the address of the data, not a copy.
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

class BLELocalDevice {
   public:
    /// Starts the radio, with a random address. 1 when it runs, 0 without the BLE wireless stack.
    int begin();
    SteamiString address() const;
    void setEventHandler(BLEDeviceEvent event, BLEDeviceEventHandler handler);

    void setConnectable(bool connectable) { _connectable = connectable; }
    void setAdvertisingInterval(uint16_t units) { _interval = units; }  ///< steps of 0.625 ms
    void setAdvertisingData(BLEAdvertisingData& data) { _advertising = data; }
    /// 1 when the radio advertises, 0 when it refuses (during a scan).
    int advertise();
    void stopAdvertise();

    /// Scans all the time, with the scan responses. 1 when it runs, 0 when the radio refuses
    /// (during an advertisement).
    int scan(bool withDuplicates);
    int stopScan();

    /// Gives what the radio heard to the handler. No other method calls it.
    void poll();

   private:
    // An advertisement that waits for its scan response.
    struct Waiting {
        bool used;
        uint8_t address[6];
        uint8_t length;
        uint8_t data[31];
    };
    static constexpr uint8_t WAITING = 8;

    void heard(const uint8_t* event, uint8_t size);
    void give(const BLEDevice& device);
    Waiting* waitingFor(const uint8_t* address);

    uint8_t _address[6] = {};
    BLEDeviceEventHandler _handler = nullptr;
    BLEAdvertisingData _advertising;
    uint16_t _interval = 160;  // 100 ms
    bool _connectable = true;
    bool _isAdvertising = false;
    bool _isScanning = false;
    Waiting _waiting[WAITING] = {};
    uint8_t _nextWaiting = 0;
};

extern BLELocalDevice BLE;

}  // namespace steami_ble
