// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiBQ27441Core.h"

#include <SteamiTime.h>

bool SteamiBQ27441Core::beginChip() {
    // applyCapacity() and not powerOnChip(), which stays void as in the other drivers: a failure of
    // the first configuration reaches the caller.
    return isValidDevice() && applyCapacity();
}

void SteamiBQ27441Core::powerOnChip() {
    steamiSleepMs(10);
    setCapacity(_capacity_mAh);
}

void SteamiBQ27441Core::powerOffChip() {
    executeControlWord(BQ27441_CONTROL_SHUTDOWN_ENABLE);
    executeControlWord(BQ27441_CONTROL_SHUTDOWN);
}

bool SteamiBQ27441Core::isValidDevice() {
    // Checks if device id returned matches bq27441
    return deviceId() == BQ27441_DEVICE_ID;
}

bool SteamiBQ27441Core::applyCapacity() {
    return setCapacity(_capacity_mAh) != 0;
}

uint16_t SteamiBQ27441Core::setCapacity(uint16_t capacity) {
    // Nothing to write when the gauge has this capacity already: it keeps it as long as it has its
    // battery, and a write costs a soft reset. In a session of the caller, always write.
    if (!_user_config_control &&
        static_cast<uint16_t>(this->capacity(CapacityMeasureType::DESIGN)) == capacity) {
        return true;
    }

    // Write to STATE subclass(82) of BQ27441 extended memory.
    // Offset 0x0A(10)Design capacity is a 2 - byte piece of data - MSB first
    uint8_t cap_msb = capacity >> 8;
    uint8_t cap_lsb = capacity & 0x00FF;
    uint8_t capacity_data[2] = {cap_msb, cap_lsb};

    return writeExtendedData(BQ27441_ID_STATE, 10, capacity_data, 2);
}

int16_t SteamiBQ27441Core::currentAverage() {
    // Return average current
    int16_t result = current(CurrentMeasureType::AVG);
    return result;
}

uint16_t SteamiBQ27441Core::capacityFull() {
    // Return full capacity (mAh)
    return capacity(CapacityMeasureType::FULL);
}

uint16_t SteamiBQ27441Core::capacityRemaining() {
    return capacity(CapacityMeasureType::REMAIN);
}

uint8_t SteamiBQ27441Core::stateOfCharge() {
    // Return remaining charge %
    return soc(SocMeasureType::FILTERED);
}

uint8_t SteamiBQ27441Core::stateOfHealth() {
    // Return state of health %
    return soh(SohMeasureType::PERCENT);
}

uint16_t SteamiBQ27441Core::voltageMv() {
    // Return current voltage
    return readWord(BQ27441_COMMAND_VOLTAGE);
}

int16_t SteamiBQ27441Core::current(CurrentMeasureType current_measure_type) {
    int16_t result = 0;
    if (current_measure_type == CurrentMeasureType::AVG) {
        result = readWord(BQ27441_COMMAND_AVG_CURRENT);
    }
    if (current_measure_type == CurrentMeasureType::STBY) {
        result = readWord(BQ27441_COMMAND_STDBY_CURRENT);
    }
    if (current_measure_type == CurrentMeasureType::MAX) {
        result = readWord(BQ27441_COMMAND_MAX_CURRENT);
    }

    return result;
}

int16_t SteamiBQ27441Core::capacity(CapacityMeasureType capacity_measure_type) {
    int16_t result = 0;
    if (capacity_measure_type == CapacityMeasureType::REMAIN) {
        return readWord(BQ27441_COMMAND_REM_CAPACITY);
    }
    if (capacity_measure_type == CapacityMeasureType::FULL) {
        return readWord(BQ27441_COMMAND_FULL_CAPACITY);
    }
    if (capacity_measure_type == CapacityMeasureType::AVAIL) {
        result = readWord(BQ27441_COMMAND_NOM_CAPACITY);
    }
    if (capacity_measure_type == CapacityMeasureType::AVAIL_FULL) {
        result = readWord(BQ27441_COMMAND_AVAIL_CAPACITY);
    }
    if (capacity_measure_type == CapacityMeasureType::REMAIN_F) {
        result = readWord(BQ27441_COMMAND_REM_CAP_FIL);
    }
    if (capacity_measure_type == CapacityMeasureType::REMAIN_UF) {
        result = readWord(BQ27441_COMMAND_REM_CAP_UNFL);
    }
    if (capacity_measure_type == CapacityMeasureType::FULL_F) {
        result = readWord(BQ27441_COMMAND_FULL_CAP_FIL);
    }
    if (capacity_measure_type == CapacityMeasureType::FULL_UF) {
        result = readWord(BQ27441_COMMAND_FULL_CAP_UNFL);
    }
    if (capacity_measure_type == CapacityMeasureType::DESIGN) {
        result = readWord(BQ27441_EXTENDED_CAPACITY);
    }

    return result;
}

int16_t SteamiBQ27441Core::power() {
    return readWord(BQ27441_COMMAND_AVG_POWER);
}

uint16_t SteamiBQ27441Core::soc(SocMeasureType soc_measure_type) {
    uint16_t soc_ret = 0;
    if (soc_measure_type == SocMeasureType::FILTERED) {
        soc_ret = readWord(BQ27441_COMMAND_SOC);
    } else if (soc_measure_type == SocMeasureType::UNFILTERED) {
        soc_ret = readWord(BQ27441_COMMAND_SOC_UNFL);
    }

    return soc_ret;
}

uint16_t SteamiBQ27441Core::soh(SohMeasureType soh_measure_type) {
    uint16_t soh_raw = readWord(BQ27441_COMMAND_SOH);
    uint16_t soh_status = soh_raw >> 8;
    uint16_t soh_percent = soh_raw & 0x00FF;

    if (soh_measure_type == SohMeasureType::PERCENT) {
        return soh_percent;
    }
    return soh_status;
}

uint16_t SteamiBQ27441Core::readTemperatureDk(TempMeasureType temp_measure_type) {
    if (temp_measure_type == TempMeasureType::BATTERY) {
        return readWord(BQ27441_COMMAND_TEMP);
    }
    if (temp_measure_type == TempMeasureType::INTERNAL_TEMP) {
        return readWord(BQ27441_COMMAND_INT_TEMP);
    }
    return 0;
}

float SteamiBQ27441Core::temperature(TempMeasureType temp_measure_type) {
    return readTemperatureDk(temp_measure_type) / 10.0 - 273.15;
}

float SteamiBQ27441Core::temperatureK(TempMeasureType temp_measure_type) {
    return readTemperatureDk(temp_measure_type) / 10.0;
}

uint16_t SteamiBQ27441Core::temperatureDk(TempMeasureType temp_measure_type) {
    return readTemperatureDk(temp_measure_type);
}

uint16_t SteamiBQ27441Core::gpoutPolarity() {
    uint16_t op_config_register = opConfig();
    return op_config_register & BQ27441_OPCONFIG_GPIOPOL;
}

bool SteamiBQ27441Core::setGpoutPolarity(bool active_high) {
    uint16_t old_op_config = 0;
    if (!readOpConfig(old_op_config)) {
        return false;
    }

    if ((active_high && (old_op_config & BQ27441_OPCONFIG_GPIOPOL)) ||
        (!active_high && !(old_op_config & BQ27441_OPCONFIG_GPIOPOL)))
        return true;
    uint16_t new_op_config = old_op_config;
    if (active_high) {
        new_op_config |= BQ27441_OPCONFIG_GPIOPOL;
    } else {
        new_op_config &= ~(BQ27441_OPCONFIG_GPIOPOL);
    }

    return writeOpConfig(new_op_config);
}

uint16_t SteamiBQ27441Core::gpoutFunction() {
    uint16_t op_config_register = opConfig();
    return op_config_register & BQ27441_OPCONFIG_BATLOWEN;
}

bool SteamiBQ27441Core::setGpoutFunction(bool gpout_function) {
    uint16_t old_op_config = 0;
    if (!readOpConfig(old_op_config)) {
        return false;
    }
    if ((gpout_function && (old_op_config & BQ27441_OPCONFIG_BATLOWEN)) ||
        (!gpout_function && !(old_op_config & BQ27441_OPCONFIG_BATLOWEN))) {
        return true;
    }
    uint16_t new_op_config = old_op_config;
    if (gpout_function) {
        new_op_config |= BQ27441_OPCONFIG_BATLOWEN;
    } else {
        new_op_config &= ~(BQ27441_OPCONFIG_BATLOWEN);
    }
    return writeOpConfig(new_op_config) != 0;
}

uint16_t SteamiBQ27441Core::soc1SetThreshold() {
    return readExtendedData(BQ27441_ID_DISCHARGE, 0);
}

uint16_t SteamiBQ27441Core::soc1ClearThreshold() {
    return readExtendedData(BQ27441_ID_DISCHARGE, 1);
}

// Clamp to 0..100 before narrowing, so 300 % writes 100 % (not 44 %) and
// -5 % writes 0 %, like constrain(x, 0, 100) in MicroPython.
static uint8_t percent(int value) {
    return static_cast<uint8_t>(bq27441_detail::clamp<int>(value, 0, 100));
}

bool SteamiBQ27441Core::setSoc1Thresholds(int set_soc, int clear_soc) {
    uint8_t thresholds[2] = {percent(set_soc), percent(clear_soc)};
    return writeExtendedData(BQ27441_ID_DISCHARGE, 0, thresholds, 2) != 0;
}

uint16_t SteamiBQ27441Core::socfSetThreshold() {
    return readExtendedData(BQ27441_ID_DISCHARGE, 2);
}

uint16_t SteamiBQ27441Core::socfClearThreshold() {
    return readExtendedData(BQ27441_ID_DISCHARGE, 3);
}

bool SteamiBQ27441Core::setSocfThresholds(int set_socf, int clear_socf) {
    uint8_t thresholds[2] = {percent(set_socf), percent(clear_socf)};
    return writeExtendedData(BQ27441_ID_DISCHARGE, 2, thresholds, 2) != 0;
}

bool SteamiBQ27441Core::socFlag() {
    return (flags() & BQ27441_FLAG_SOC1) != 0;
}

bool SteamiBQ27441Core::socfFlag() {
    return (flags() & BQ27441_FLAG_SOCF) != 0;
}

uint16_t SteamiBQ27441Core::sociDelta() {
    return readExtendedData(BQ27441_ID_STATE, 26);
}

bool SteamiBQ27441Core::setSociDelta(int delta) {
    uint8_t soci = percent(delta);
    return writeExtendedData(BQ27441_ID_STATE, 26, &soci, 1) != 0;
}

bool SteamiBQ27441Core::pulseGpout() {
    return executeControlWord(BQ27441_CONTROL_PULSE_SOC_INT) != 0;
}

uint16_t SteamiBQ27441Core::deviceId() {
    return readControlWord(BQ27441_CONTROL_DEVICE_TYPE);
}

bool SteamiBQ27441Core::enterConfig(bool user_control) {
    // Read the seal again on every call: someone may have unsealed the chip meanwhile, and
    // exitConfig() must not seal it again against their intent.
    _seal_flag = false;
    if (!waitInitialised()) {
        return false;
    }
    if (sealed()) {
        _seal_flag = true;
        if (!openSeal()) {
            return false;
        }
    }

    if (executeControlWord(BQ27441_CONTROL_SET_CFGUPDATE)) {
        uint32_t start_ms = steamiMillis();
        do {
            if (flags() & BQ27441_FLAG_CFGUPMODE) {
                // A user session exists only once the gauge is really in
                // config-update mode: after a failure the setters keep
                // entering and leaving the mode themselves.
                if (user_control) {
                    _user_config_control = true;
                }
                return true;
            }
            steamiSleepMs(1);
        } while (steamiMillis() - start_ms <= BQ27441_I2C_TIMEOUT);
    }
    return false;
}

bool SteamiBQ27441Core::waitInitialised() {
    // After a reset, the one of exitConfig() included, the gauge starts again: one to three
    // seconds.
    const uint32_t start_ms = steamiMillis();
    while (!dataReady()) {
        if (!executeControlWord(BQ27441_CONTROL_STATUS) ||
            steamiMillis() - start_ms > BQ27441_INIT_TIMEOUT) {
            return false;
        }
        steamiSleepMs(10);
    }
    return true;
}

bool SteamiBQ27441Core::openSeal() {
    unseal();
    steamiSleepMs(BQ27441_UNSEAL_DELAY);
    if (!sealed()) {
        return true;
    }
    // A soft reset seals the gauge, and it then refuses the keys for about 4 s. A refused key
    // starts this time again: send nothing meanwhile.
    steamiSleepMs(BQ27441_UNSEAL_RETRY_DELAY);
    unseal();
    steamiSleepMs(BQ27441_UNSEAL_DELAY);
    return !sealed();
}

bool SteamiBQ27441Core::exitConfig(bool resim) {
    // Ends a user session opened by enterConfig(true): the setters manage
    // the configuration mode themselves again.
    _user_config_control = false;
    if (resim) {
        if (softReset()) {
            uint32_t start_ms = steamiMillis();
            bool timeout = false;

            // After softReset, CFGUPMODE clears as the gauge leaves
            // config-update mode. enterConfig() waits for it to go high;
            // exitConfig() must wait for it to go low.
            while (flags() & BQ27441_FLAG_CFGUPMODE) {
                steamiSleepMs(1);
                uint32_t elapsed_ms = steamiMillis() - start_ms;
                if (elapsed_ms > BQ27441_I2C_TIMEOUT) {
                    timeout = true;
                    break;
                }
            }

            if (!timeout) {
                if (_seal_flag) {
                    seal();
                }
                return true;
            }
        }
        return false;
    }
    return executeControlWord(BQ27441_CONTROL_EXIT_CFGUPDATE);
}

uint16_t SteamiBQ27441Core::flags() {
    return readWord(BQ27441_COMMAND_FLAGS);
}

uint16_t SteamiBQ27441Core::controlStatus() {
    return readControlWord(BQ27441_CONTROL_STATUS);
}

bool SteamiBQ27441Core::sealed() {
    uint16_t stat = controlStatus();
    return stat & BQ27441_STATUS_SS;
}

bool SteamiBQ27441Core::seal() {
    // SEALED is a write-only control command — the chip doesn't return
    // a meaningful data word in response, so using readControlWord
    // would always treat the 0 reply as failure. executeControlWord
    // returns the success of the I2C frame itself, which is the right
    // signal here.
    return executeControlWord(BQ27441_CONTROL_SEALED) != 0;
}

bool SteamiBQ27441Core::unseal() {
    // The TI BQ27441 expects the unseal key sent twice in succession.
    // The previous implementation used readControlWord and skipped the
    // second send if the first reply was 0 (legal — the chip doesn't
    // return data here), leaving the gauge sealed. Both keys must
    // always be issued via executeControlWord; the I2C ACK on each
    // frame is what we care about.
    bool ok = executeControlWord(BQ27441_UNSEAL_KEY) != 0;
    ok = (executeControlWord(BQ27441_UNSEAL_KEY) != 0) && ok;
    return ok;
}

uint16_t SteamiBQ27441Core::opConfig() {
    return readWord(BQ27441_EXTENDED_OPCONFIG);
}

bool SteamiBQ27441Core::readOpConfig(uint16_t& value) {
    // opConfig() gives 0 on a bus error: written back, it would clear every setting.
    uint8_t data[2];
    if (!readReg(BQ27441_EXTENDED_OPCONFIG, data, sizeof(data))) {
        return false;
    }
    value = static_cast<uint16_t>(data[0] | (data[1] << 8));
    return true;
}

uint16_t SteamiBQ27441Core::writeOpConfig(uint16_t value) {
    uint8_t op_config_msb = value >> 8;
    uint8_t op_config_lsb = value & 0x00FF;
    uint8_t op_config_data[2] = {op_config_msb, op_config_lsb};

    return writeExtendedData(BQ27441_ID_REGISTERS, 0, op_config_data, 2);
}

bool SteamiBQ27441Core::reset() {
    return executeControlWord(BQ27441_CONTROL_RESET) != 0;
}

bool SteamiBQ27441Core::softReset() {
    return executeControlWord(BQ27441_CONTROL_SOFT_RESET) != 0;
}

int16_t SteamiBQ27441Core::readWord(uint8_t sub_address) {
    uint8_t data[2];
    if (!readReg(sub_address, data, 2)) {
        return 0;
    }
    return (int16_t)(data[0] | (data[1] << 8));
}

bool SteamiBQ27441Core::sendControlWord(uint16_t function) {
    // One byte per write: over 100 kHz, the gauge takes no more (datasheet, 9.5.4.3). It runs the
    // command at the second one.
    const uint8_t lsb = static_cast<uint8_t>(function & 0xFF);
    const uint8_t msb = static_cast<uint8_t>(function >> 8);
    return writeReg(BQ27441_COMMAND_CONTROL, &lsb, 1) &&
           writeReg(BQ27441_COMMAND_CONTROL + 1, &msb, 1);
}

uint16_t SteamiBQ27441Core::readControlWord(uint16_t function) {
    sendControlWord(function);
    uint8_t data[2];
    if (readReg(0, data, 2)) {
        return (data[1] << 8) | data[0];
    }
    return 0;
}

uint16_t SteamiBQ27441Core::executeControlWord(uint16_t function) {
    return sendControlWord(function);
}

uint16_t SteamiBQ27441Core::blockDataControl() {
    uint8_t enable_byte = 0x00;
    return writeReg(BQ27441_EXTENDED_CONTROL, &enable_byte, 1);
}

uint16_t SteamiBQ27441Core::blockDataClass(uint16_t id) {
    uint8_t id_buf[1] = {(uint8_t)id};
    return writeReg(BQ27441_EXTENDED_DATACLASS, id_buf, 1);
}

bool SteamiBQ27441Core::blockDataOffset(uint16_t offset) {
    uint8_t id_buf[1] = {(uint8_t)offset};
    return writeReg(BQ27441_EXTENDED_DATABLOCK, id_buf, 1);
}

bool SteamiBQ27441Core::blockDataChecksum(uint8_t& out) {
    return readReg(BQ27441_EXTENDED_CHECKSUM, &out, 1);
}

uint16_t SteamiBQ27441Core::readBlockData(uint16_t offset) {
    uint16_t address = offset + BQ27441_EXTENDED_BLOCKDATA;
    uint8_t ret[1];
    if (!readReg(address, ret, 1)) {
        return 0;
    }
    return ret[0];
}

uint16_t SteamiBQ27441Core::writeBlockData(uint16_t offset, uint16_t data) {
    uint16_t address = offset + BQ27441_EXTENDED_BLOCKDATA;
    uint8_t buf[1] = {(uint8_t)data};
    return writeReg(address, buf, 1);
}

uint16_t SteamiBQ27441Core::writeBlockChecksum(uint8_t csum) {
    return writeReg(BQ27441_EXTENDED_CHECKSUM, &csum, 1);
}

bool SteamiBQ27441Core::computeBlockChecksum(uint8_t& out) {
    uint8_t data[32];
    if (!readReg(BQ27441_EXTENDED_BLOCKDATA, data, 32)) {
        return false;
    }
    uint16_t csum = 0;
    for (int i = 0; i < 32; i++) {
        csum += data[i];
    }
    out = static_cast<uint8_t>((255 - (csum & 0xFF)) & 0xFF);
    return true;
}

uint16_t SteamiBQ27441Core::readExtendedData(uint16_t class_id, uint16_t offset) {
    bool entered_config = false;
    if (!_user_config_control) {
        if (!enterConfig(false)) {
            return 0;
        }
        entered_config = true;
    }

    // We own the config-mode lifecycle from this point. Any failure
    // below has to call exitConfig() before returning, otherwise the
    // gauge stays in CFGUPDATE (and possibly unsealed) and the next
    // public read/write sees an inconsistent state machine.
    auto bail = [&](uint16_t result) -> uint16_t {
        if (entered_config) {
            exitConfig();
        }
        return result;
    };

    if (!blockDataControl()) {
        return bail(0);
    }
    if (!blockDataClass(class_id)) {
        return bail(0);
    }

    if (!blockDataOffset(offset / 32)) {
        return bail(0);
    }

    // The gauge requires the staging buffer to be primed (via a read of
    // the 32-byte block) and the on-chip checksum to be fetched before
    // it will honour subsequent BLOCKDATA reads. We don't compare the
    // computed and stored checksums here — that's a write-side concern
    // — but a partial I2C transaction would leave the gauge in a
    // half-prepared state, so propagate the failure as 0.
    uint8_t computed_csum = 0;
    if (!computeBlockChecksum(computed_csum)) {
        return bail(0);
    }
    uint8_t stored_csum = 0;
    if (!blockDataChecksum(stored_csum)) {
        return bail(0);
    }

    uint16_t ret_data = readBlockData(offset % 32);

    if (entered_config) {
        exitConfig();
    }

    return ret_data;
}

uint16_t SteamiBQ27441Core::writeExtendedData(uint16_t class_id, uint16_t offset,
                                              const uint8_t* data, uint16_t length) {
    // Reject a write that does not fit in one 32-byte block rather than
    // chunking it: callers are expected to issue one writeExtendedData
    // per page. See bq27441_detail::isExtendedDataWriteInRange().
    if (!bq27441_detail::isExtendedDataWriteInRange(offset, length)) {
        return false;
    }

    bool entered_config = false;
    if (!_user_config_control) {
        if (!enterConfig(false)) {
            return false;
        }
        entered_config = true;
    }

    // See readExtendedData() — any failure past enterConfig() has to
    // run exitConfig() before returning so we don't leave the gauge
    // stuck in CFGUPDATE.
    auto bail = [&](uint16_t result) -> uint16_t {
        if (entered_config) {
            exitConfig();
        }
        return result;
    };

    if (!blockDataControl()) {
        return bail(false);
    }

    if (!blockDataClass(class_id)) {
        return bail(false);
    }

    if (!blockDataOffset(offset / 32)) {
        return bail(false);
    }

    // Prime the staging buffer and pull the gauge-side checksum so the
    // block is in a known-good state before we start patching it. We
    // discard both values, but a partial I2C frame here would leave
    // the gauge with a stale staging buffer that would silently corrupt
    // the eventual writeBlockChecksum() below.
    uint8_t primed_csum = 0;
    if (!computeBlockChecksum(primed_csum)) {
        return bail(false);
    }
    uint8_t old_csum = 0;
    if (!blockDataChecksum(old_csum)) {
        return bail(false);
    }

    for (int i = 0; i < length; i++) {
        if (!writeBlockData((offset % 32) + i, data[i])) {
            return bail(false);
        }
    }

    uint8_t new_csum = 0;
    if (!computeBlockChecksum(new_csum)) {
        return bail(false);
    }
    if (!writeBlockChecksum(new_csum)) {
        return bail(false);
    }

    if (entered_config) {
        exitConfig();
    }

    return true;
}

bool SteamiBQ27441Core::readReg(uint8_t sub_address, uint8_t* buf, uint16_t count) {
    const bool ok = i2cRead(sub_address, buf, count);
    steamiWaitUs(BQ27441_BUS_FREE_TIME);
    return ok;
}

bool SteamiBQ27441Core::writeReg(uint8_t sub_address, const uint8_t* buf, uint16_t count) {
    const bool ok = i2cWrite(sub_address, buf, count);
    steamiWaitUs(BQ27441_BUS_FREE_TIME);
    return ok;
}

uint16_t SteamiBQ27441Core::status() {
    return controlStatus();
}

bool SteamiBQ27441Core::dataReady() {
    return (status() & BQ27441_STATUS_INITCOMP) != 0;
}