// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <vector>

#include "I2CDevice.h"

class TwoWire {
   public:
    TwoWire() = default;
    // Pin constructor of the STM32duino core; the pins are not modelled.
    TwoWire(uint32_t /* sda */, uint32_t /* scl */) {}

    // As on the board, begin() goes back to 100 kHz.
    void begin() {
        clock_ = 100000;
        begins_++;
        blocked_ = false;  // begin() frees the lines and starts the peripheral again
    }
    void setClock(uint32_t hz) { clock_ = hz; }

    void beginTransmission(uint8_t address) {
        currentAddress_ = address;
        txBuffer_.clear();
    }

    size_t write(uint8_t value) {
        txBuffer_.push_back(value);
        return 1;
    }

    size_t write(const uint8_t* buf, size_t len) {
        for (size_t i = 0; i < len; i++)
            write(buf[i]);
        return len;
    }

    uint8_t endTransmission(bool stop = true) {
        countTransaction(currentAddress_);
        frames_.push_back({currentAddress_, txBuffer_, stop});
        if (absent_.count(currentAddress_) != 0) {
            txBuffer_.clear();
            return 2;  // NACK on address
        }
        if (blocked_) {
            txBuffer_.clear();
            return 4;
        }
        // Tests that want to exercise the I2C error path opt-in via
        // setEndTransmissionResult(non-zero). Default = success.
        if (endTransmissionResult_ != 0) {
            txBuffer_.clear();
            return endTransmissionResult_;
        }
        auto device = devices_.find(currentAddress_);
        if (device != devices_.end()) {
            return device->second->onWrite(txBuffer_);
        }
        if (txBuffer_.size() >= 2) {
            // [reg, val0, val1, ...] — I2C auto-increment: each value lands at
            // reg + offset, one WriteOp per byte so tests can assert the full
            // write sequence.
            uint8_t reg = txBuffer_[0];

            bool is16bit = (currentAddress_ == 0x29) && (txBuffer_.size() >= 2);

            if (is16bit && txBuffer_.size() == 2) {
                uint16_t regAddr = (static_cast<uint16_t>(txBuffer_[0]) << 8) | txBuffer_[1];
                currentRegisterByAddr_[currentAddress_] = regAddr;
            } else if (is16bit) {
                uint16_t regAddr = (static_cast<uint16_t>(txBuffer_[0]) << 8) | txBuffer_[1];
                for (size_t i = 2; i < txBuffer_.size(); ++i) {
                    uint16_t targetReg = static_cast<uint16_t>(regAddr + (i - 2));
                    uint8_t val = txBuffer_[i];
                    registers_[makeKey(currentAddress_, targetReg)] = val;
                    writes_.push_back({currentAddress_, targetReg, val});
                }
                currentRegisterByAddr_[currentAddress_] = regAddr;
            } else {
                for (size_t i = 1; i < txBuffer_.size(); ++i) {
                    uint16_t targetReg = static_cast<uint16_t>(reg + (i - 1));
                    uint8_t val = txBuffer_[i];
                    registers_[makeKey(currentAddress_, targetReg)] = val;
                    writes_.push_back({currentAddress_, targetReg, val});
                }
                currentRegisterByAddr_[currentAddress_] = reg;
            }
        } else if (txBuffer_.size() == 1) {
            currentRegisterByAddr_[currentAddress_] = txBuffer_[0];
        }
        return 0;
    }

    // Force endTransmission() to fail with the given Arduino I2C error
    // code (1 = data too long, 2 = NACK on addr, 3 = NACK on data, 4 = other).
    void setEndTransmissionResult(uint8_t result) { endTransmissionResult_ = result; }

    // Same signature as STM32duino 3.x: reads of 256 bytes and more.
    size_t requestFrom(uint8_t address, size_t quantity) {
        rxBuffer_.clear();
        rxIndex_ = 0;
        countTransaction(address);
        if (blocked_ || absent_.count(address) != 0) {
            return 0;
        }
        if (requestsBeforeFailure_ >= 0) {
            requestsBeforeFailure_--;
            if (requestsBeforeFailure_ < 0) {
                return 0;
            }
        }
        auto device = devices_.find(address);
        if (device != devices_.end()) {
            rxBuffer_ = device->second->onRead(quantity);
            return rxBuffer_.size();
        }
        uint16_t reg = currentRegisterByAddr_[address];

        if (reg == 0 && quantity == 2) {
            uint16_t subcommand = (static_cast<uint16_t>(registers_[makeKey(address, 1)]) << 8) |
                                  registers_[makeKey(address, 0)];
            for (const auto& resp : controlResponses_) {
                if (resp.subcommand == subcommand) {
                    rxBuffer_.push_back(resp.response & 0xFF);
                    rxBuffer_.push_back((resp.response >> 8) & 0xFF);
                    rxIndex_ = 0;
                    return quantity;
                }
            }
        }

        for (size_t i = 0; i < quantity; ++i) {
            rxBuffer_.push_back(registers_[makeKey(address, static_cast<uint16_t>(reg + i))]);
        }
        rxIndex_ = 0;
        return quantity;
    }

    struct ControlWordResponse {
        uint16_t subcommand;
        uint16_t response;
    };

    std::vector<ControlWordResponse> controlResponses_;

    int available() { return static_cast<int>(rxBuffer_.size() - rxIndex_); }

    int read() {
        if (rxIndex_ < rxBuffer_.size()) {
            return rxBuffer_[rxIndex_++];
        }
        return -1;
    }

    // Host-side helpers — not part of the real Arduino TwoWire API.

    // The speed of the bus, 0 before begin().
    uint32_t clock() const { return clock_; }

    // From now on the address NACKs: endTransmission() returns 2 and
    // requestFrom() returns 0.
    void setAbsent(uint8_t address) { absent_.insert(address); }

    // From now on every transfer fails, until begin(): a chip or the peripheral holds a line.
    void block() { blocked_ = true; }
    bool blocked() const { return blocked_; }
    size_t begins() const { return begins_; }

    // One requestFrom() fails, after `count` good ones; the next ones work again.
    void failRequestAfter(int count) { requestsBeforeFailure_ = count; }
    // False once that failure has happened.
    bool requestFailurePending() const { return requestsBeforeFailure_ >= 0; }

    // One per endTransmission() and one per requestFrom(), per address.
    size_t transactions(uint8_t address) const {
        auto it = transactions_.find(address);
        return (it != transactions_.end()) ? it->second : 0;
    }
    size_t totalTransactions() const { return totalTransactions_; }

    void attachDevice(uint8_t address, I2CDevice* device) { devices_[address] = device; }

    void setRegister(uint8_t address, uint16_t reg, uint8_t value) {
        registers_[makeKey(address, reg)] = value;
    }
    uint8_t getRegister(uint8_t address, uint16_t reg) const {
        auto it = registers_.find(makeKey(address, reg));
        return (it != registers_.end()) ? it->second : 0x00;
    }

    struct WriteOp {
        uint8_t address;
        uint16_t reg;
        uint8_t value;
    };

    // Every endTransmission(), accepted or not, as it went on the bus.
    struct Frame {
        uint8_t address;
        std::vector<uint8_t> bytes;
        bool stop;
    };

    const std::vector<Frame>& getFrames() const { return frames_; }

    const std::vector<WriteOp>& getWrites() const { return writes_; }

    void clearWrites() { writes_.clear(); }

    void setControlResponse(uint16_t subcommand, uint16_t response) {
        for (auto& resp : controlResponses_) {
            if (resp.subcommand == subcommand) {
                resp.response = response;
                return;
            }
        }
        controlResponses_.push_back({subcommand, response});
    }

   private:
    void countTransaction(uint8_t address) {
        transactions_[address]++;
        totalTransactions_++;
    }

    static uint32_t makeKey(uint8_t addr, uint16_t reg) {
        return (static_cast<uint32_t>(addr) << 16) | reg;
    }

    uint32_t clock_ = 0;
    bool blocked_ = false;
    size_t begins_ = 0;
    uint8_t currentAddress_ = 0;
    std::map<uint8_t, uint16_t> currentRegisterByAddr_;
    std::vector<uint8_t> txBuffer_;
    std::vector<uint8_t> rxBuffer_;
    size_t rxIndex_ = 0;
    std::map<uint32_t, uint8_t> registers_;
    std::vector<WriteOp> writes_;
    std::vector<Frame> frames_;
    uint8_t endTransmissionResult_ = 0;
    int requestsBeforeFailure_ = -1;
    std::map<uint8_t, I2CDevice*> devices_;
    std::set<uint8_t> absent_;
    std::map<uint8_t, size_t> transactions_;
    size_t totalTransactions_ = 0;
};

inline TwoWire Wire;
