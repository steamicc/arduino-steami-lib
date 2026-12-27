// SPDX-License-Identifier: GPL-3.0-or-later

#include <CodalBle.h>
#include <HCI_SharedMemory.h>
#include <SteamiPlatform.h>
#include <stdio.h>
#include <string.h>

namespace {

constexpr uint8_t EVENT_LE_META = 0x3E;
constexpr uint8_t LE_ADVERTISING_REPORT = 0x02;

// The types of an advertising report.
constexpr uint8_t ADV_IND = 0x00;
constexpr uint8_t ADV_SCAN_IND = 0x02;
constexpr uint8_t ADV_NONCONN_IND = 0x03;
constexpr uint8_t SCAN_RESPONSE = 0x04;

constexpr float UNIT_MS = 0.625f;
constexpr float SCAN_MS = 20.0f;  // interval and window: the radio listens all the time

// The driver keeps the events as they came, without the lists of HCI::poll().
class Radio : public HCI_SharedMemory {
   public:
    /// Reads the next event, false when there is none.
    bool nextEvent(uint8_t& code, uint8_t payload[255], uint8_t& size) {
        if (available() < 3) {
            return false;
        }
        uint8_t header[3];
        readBytes(header, sizeof(header));
        code = header[1];
        size = header[2];
        if (size > 0) {
            readBytes(payload, size);
        }
        return true;
    }
};

// Made at the first use: a program without the radio starts nothing.
Radio& radio() {
    static Radio instance;
    return instance;
}

SteamiString toText(const uint8_t address[6]) {
    char text[18];
    snprintf(text, sizeof(text), "%02x:%02x:%02x:%02x:%02x:%02x", address[5], address[4],
             address[3], address[2], address[1], address[0]);
    return SteamiString(text);
}

}  // namespace

namespace steami_ble {

BLELocalDevice BLE;

void BLEDevice::append(const uint8_t* data, int length) {
    const int room = DATA_MAX - _length;
    const int n = length < room ? length : room;
    if (n > 0) {
        memcpy(_data + _length, data, static_cast<size_t>(n));
        _length += n;
    }
}

SteamiString BLEDevice::address() const {
    return toText(_address);
}

int BLEDevice::advertisementData(uint8_t value[], int length) const {
    const int n = length < _length ? length : _length;
    if (n > 0) {
        memcpy(value, _data, static_cast<size_t>(n));
    }
    return n;
}

int BLELocalDevice::begin() {
    if (!radio().init() || !radio().resetSoftware()) {
        return 0;
    }
    _isAdvertising = false;
    _isScanning = false;

    // A random static address. The unique ID of the chip makes it differ from one board to another
    // even if the radio gives no random number.
    const auto random = radio().leRand();
    uint8_t uid[STEAMI_UNIQUE_ID_SIZE];
    steamiUniqueId(uid);
    for (int i = 0; i < 6; i++) {
        const uint32_t word = random[i / 4];
        _address[i] = static_cast<uint8_t>((word >> (8 * (i % 4))) ^ uid[i] ^ uid[i + 6]);
    }
    _address[5] |= 0xC0;  // the two high bits say "static"

    const bool ok = radio().leSetRandomAddress(_address) &&
                    radio().setEventMask(0x3FFFFFFF, 0xFFFFFFFF) &&
                    radio().leSetEventMask(0x00000000, 0x000001B3);
    return ok ? 1 : 0;
}

SteamiString BLELocalDevice::address() const {
    return toText(_address);
}

void BLELocalDevice::setEventHandler(BLEDeviceEvent event, BLEDeviceEventHandler handler) {
    if (event == BLEDiscovered) {
        _handler = handler;
    }
}

int BLELocalDevice::advertise() {
    stopAdvertise();  // the radio refuses new parameters while it advertises
    const float interval = static_cast<float>(_interval) * UNIT_MS;
    uint8_t data[31] = {};
    const uint8_t length = static_cast<uint8_t>(_advertising.rawDataLength());
    if (length > 0) {
        memcpy(data, _advertising.rawData(), length);
    }
    const AdvertisingType type =
        _connectable ? AdvertisingType::ADV_IND : AdvertisingType::ADV_NONCONN_IND;
    _isAdvertising =
        radio().leSetAdvertisingParameters(interval, interval, type, OwnAddressType::RANDOM) &&
        radio().leSetAdvertisingData(length, data) && radio().leSetAdvertisingEnable(true);
    return _isAdvertising ? 1 : 0;
}

void BLELocalDevice::stopAdvertise() {
    if (_isAdvertising) {
        _isAdvertising = !radio().leSetAdvertisingEnable(false);
    }
}

int BLELocalDevice::scan(bool withDuplicates) {
    _isScanning =
        radio().leSetScanParameters(ScanType::ACTIVE, SCAN_MS, SCAN_MS, OwnAddressType::RANDOM) &&
        radio().leSetScanEnable(true, !withDuplicates);
    return _isScanning ? 1 : 0;
}

int BLELocalDevice::stopScan() {
    const bool stopped = radio().leSetScanEnable(false);
    _isScanning = false;
    poll();  // forgets what came meanwhile
    for (Waiting& w : _waiting) {
        w.used = false;
    }
    return stopped ? 1 : 0;
}

void BLELocalDevice::poll() {
    uint8_t code;
    uint8_t size;
    uint8_t event[255];
    while (radio().nextEvent(code, event, size)) {
        if (_isScanning && code == EVENT_LE_META) {
            heard(event, size);
        }
    }
}

void BLELocalDevice::heard(const uint8_t* event, uint8_t size) {
    // Subevent, number of reports (always 1 here), type, address type, address, length, data, RSSI.
    if (size < 12 || event[0] != LE_ADVERTISING_REPORT || event[1] != 1) {
        return;
    }
    const uint8_t type = event[2];
    const uint8_t* address = event + 4;
    const uint8_t length = event[10];
    const uint8_t* data = event + 11;
    if (length > 31 || size < 12 + length) {
        return;
    }
    const int rssi = static_cast<int8_t>(data[length]);

    if (type == ADV_NONCONN_IND) {
        BLEDevice device(address, rssi);
        device.append(data, length);
        give(device);
    } else if (type == ADV_IND || type == ADV_SCAN_IND) {
        // Its scan response follows: as STM32duinoBLE, the device is given once, with both.
        Waiting* w = waitingFor(address);
        if (w == nullptr) {
            w = &_waiting[_nextWaiting];  // the oldest one makes room
            _nextWaiting = static_cast<uint8_t>((_nextWaiting + 1) % WAITING);
        }
        w->used = true;
        memcpy(w->address, address, sizeof(w->address));
        w->length = length;
        memcpy(w->data, data, length);
    } else if (type == SCAN_RESPONSE) {
        Waiting* w = waitingFor(address);
        if (w != nullptr) {
            w->used = false;
            BLEDevice device(address, rssi);
            device.append(w->data, w->length);
            device.append(data, length);
            give(device);
        }
    }
}

void BLELocalDevice::give(const BLEDevice& device) {
    if (_handler != nullptr) {
        _handler(device);
    }
}

BLELocalDevice::Waiting* BLELocalDevice::waitingFor(const uint8_t* address) {
    for (Waiting& w : _waiting) {
        if (w.used && memcmp(w.address, address, sizeof(w.address)) == 0) {
            return &w;
        }
    }
    return nullptr;
}

}  // namespace steami_ble
