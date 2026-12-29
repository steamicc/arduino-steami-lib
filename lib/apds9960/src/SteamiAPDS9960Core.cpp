// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiAPDS9960Core.h"

#include <SteamiTime.h>
#include <stdlib.h>
#include <string.h>

// 1 or -1 once the delta of an axis reaches the threshold, 0 below it.
static int8_t gestureSign(int16_t delta) {
    if (delta >= APDS9960_GESTURE_SENSITIVITY_1) {
        return 1;
    }
    return delta <= -APDS9960_GESTURE_SENSITIVITY_1 ? -1 : 0;
}

bool SteamiAPDS9960Core::begin() {
    uint8_t id = deviceId();
    if (!validDeviceId(id)) {
        return false;
    }

    setMode(Mode::ALL, false);

    writeReg(APDS9960_REG_ATIME, APDS9960_DEFAULT_ATIME);
    writeReg(APDS9960_REG_WTIME, APDS9960_DEFAULT_WTIME);
    writeReg(APDS9960_REG_PPULSE, APDS9960_DEFAULT_PROX_PPULSE);
    writeReg(APDS9960_REG_POFFSET_UR, APDS9960_DEFAULT_POFFSET_UR);
    writeReg(APDS9960_REG_POFFSET_DL, APDS9960_DEFAULT_POFFSET_DL);
    writeReg(APDS9960_REG_CONFIG1, APDS9960_DEFAULT_CONFIG1);

    setLedDrive(LedDrive::MA_100);
    setProximityGain(ProximityGain::X4);
    setAmbientLightGain(AmbientLightGain::X4);
    setProximityInterruptLowThreshold(APDS9960_DEFAULT_PILT);
    setProximityInterruptHighThreshold(APDS9960_DEFAULT_PIHT);
    setLightInterruptLowThreshold(APDS9960_DEFAULT_AILT);
    setLightInterruptHighThreshold(APDS9960_DEFAULT_AIHT);

    writeReg(APDS9960_REG_PERS, APDS9960_DEFAULT_PERS);
    writeReg(APDS9960_REG_CONFIG2, APDS9960_DEFAULT_CONFIG2);
    writeReg(APDS9960_REG_CONFIG3, APDS9960_DEFAULT_CONFIG3);

    setGestureEnterThreshold(APDS9960_DEFAULT_GPENTH);
    setGestureExitThreshold(APDS9960_DEFAULT_GEXTH);
    writeReg(APDS9960_REG_GCONF1, APDS9960_DEFAULT_GCONF1);
    setGestureGain(GestureGain::X4);
    setGestureLedDrive(LedDrive::MA_100);
    setGestureWaitTime(GestureWaitTime::MS_2_8);
    writeReg(APDS9960_REG_GOFFSET_U, APDS9960_DEFAULT_GOFFSET);
    writeReg(APDS9960_REG_GOFFSET_D, APDS9960_DEFAULT_GOFFSET);
    writeReg(APDS9960_REG_GOFFSET_L, APDS9960_DEFAULT_GOFFSET);
    writeReg(APDS9960_REG_GOFFSET_R, APDS9960_DEFAULT_GOFFSET);
    writeReg(APDS9960_REG_GPULSE, APDS9960_DEFAULT_GPULSE);
    writeReg(APDS9960_REG_GCONF3, APDS9960_DEFAULT_GCONF3);
    setGestureInterrupt(false);

    resetGestureParameters();
    return true;
}

uint8_t SteamiAPDS9960Core::deviceId() {
    uint8_t value = 0;
    readReg(APDS9960_REG_ID, value);
    return value;
}

uint8_t SteamiAPDS9960Core::status() {
    uint8_t value = 0;
    readReg(APDS9960_REG_STATUS, value);
    return value;
}

uint8_t SteamiAPDS9960Core::mode() {
    uint8_t value = 0;
    readReg(APDS9960_REG_ENABLE, value);
    return value;
}

bool SteamiAPDS9960Core::setMode(Mode selectedMode, bool enable) {
    uint8_t rawMode = static_cast<uint8_t>(selectedMode);
    if (rawMode > static_cast<uint8_t>(Mode::ALL)) {
        return false;
    }

    if (selectedMode == Mode::ALL) {
        return writeReg(APDS9960_REG_ENABLE, enable ? 0x7F : 0x00);
    }

    // Not mode(), which gives 0 on a bus error: written back, it would clear the other modes.
    uint8_t value = 0;
    if (!readReg(APDS9960_REG_ENABLE, value)) {
        return false;
    }
    if (enable) {
        value |= static_cast<uint8_t>(1U << rawMode);
    } else {
        value &= static_cast<uint8_t>(~(1U << rawMode));
    }

    return writeReg(APDS9960_REG_ENABLE, value);
}

void SteamiAPDS9960Core::powerOn() {
    setMode(Mode::POWER, true);
}

void SteamiAPDS9960Core::powerOff() {
    setMode(Mode::POWER, false);
}

bool SteamiAPDS9960Core::dataReady() {
    uint8_t value = status();
    return (value & (APDS9960_STATUS_AVALID | APDS9960_STATUS_PVALID)) ==
           (APDS9960_STATUS_AVALID | APDS9960_STATUS_PVALID);
}

bool SteamiAPDS9960Core::lightReady() {
    return (status() & APDS9960_STATUS_AVALID) != 0;
}

bool SteamiAPDS9960Core::proximityReady() {
    return (status() & APDS9960_STATUS_PVALID) != 0;
}

void SteamiAPDS9960Core::enableLightSensor(bool interrupts) {
    setAmbientLightInterrupt(interrupts);
    powerOn();
    setMode(Mode::AMBIENT_LIGHT, true);
}

void SteamiAPDS9960Core::disableLightSensor() {
    setAmbientLightInterrupt(false);
    setMode(Mode::AMBIENT_LIGHT, false);
}

void SteamiAPDS9960Core::enableProximitySensor(bool interrupts) {
    setProximityInterrupt(interrupts);
    powerOn();
    setMode(Mode::PROXIMITY, true);
}

void SteamiAPDS9960Core::disableProximitySensor() {
    setProximityInterrupt(false);
    setMode(Mode::PROXIMITY, false);
}

void SteamiAPDS9960Core::enableGestureSensor(bool interrupts) {
    resetGestureParameters();
    writeReg(APDS9960_REG_WTIME, 0xFF);
    writeReg(APDS9960_REG_PPULSE, APDS9960_DEFAULT_GESTURE_PPULSE);
    setLedBoost(LedBoost::PERCENT_300);
    setGestureInterrupt(interrupts);
    setGestureMode(true);
    powerOn();
    setMode(Mode::WAIT, true);
    setMode(Mode::PROXIMITY, true);
    setMode(Mode::GESTURE, true);
}

void SteamiAPDS9960Core::disableGestureSensor() {
    resetGestureParameters();
    setGestureInterrupt(false);
    setGestureMode(false);
    setMode(Mode::GESTURE, false);
}

bool SteamiAPDS9960Core::ambientLight(uint16_t& value) {
    return readColorChannel(APDS9960_REG_CDATAL, value);
}

bool SteamiAPDS9960Core::redLight(uint16_t& value) {
    return readColorChannel(APDS9960_REG_RDATAL, value);
}

bool SteamiAPDS9960Core::greenLight(uint16_t& value) {
    return readColorChannel(APDS9960_REG_GDATAL, value);
}

bool SteamiAPDS9960Core::blueLight(uint16_t& value) {
    return readColorChannel(APDS9960_REG_BDATAL, value);
}

bool SteamiAPDS9960Core::proximity(uint8_t& value) {
    if (!ensureProximityEnabled()) {
        value = 0;
        return false;
    }
    return readReg(APDS9960_REG_PDATA, value);
}

bool SteamiAPDS9960Core::gestureAvailable() {
    uint8_t value = 0;
    return readReg(APDS9960_REG_GSTATUS, value) && (value & APDS9960_GSTATUS_GVALID) != 0;
}

SteamiAPDS9960Core::Gesture SteamiAPDS9960Core::readGesture(uint32_t timeoutMs) {
    if ((mode() & (APDS9960_ENABLE_PON | APDS9960_ENABLE_GEN)) !=
            (APDS9960_ENABLE_PON | APDS9960_ENABLE_GEN) ||
        !gestureAvailable()) {
        return Gesture::NONE;
    }

    uint32_t started = steamiMillis();
    do {
        uint8_t fifoLevel = 0;
        if (!readReg(APDS9960_REG_GFLVL, fifoLevel)) {
            break;
        }

        if (fifoLevel > 0) {
            uint8_t datasets = fifoLevel;
            if (datasets > APDS9960_GESTURE_DATASETS_MAX) {
                datasets = APDS9960_GESTURE_DATASETS_MAX;
            }

            uint8_t fifo[APDS9960_GESTURE_DATASETS_MAX * 4];
            size_t bytesRead =
                readRegs(APDS9960_REG_GFIFO_U, fifo, static_cast<size_t>(datasets) * 4U);
            size_t completeSets = bytesRead / 4U;

            for (size_t i = 0;
                 i < completeSets && _gestureData.index < APDS9960_GESTURE_DATASETS_MAX; ++i) {
                size_t offset = i * 4U;
                uint8_t index = _gestureData.index++;
                _gestureData.up[index] = fifo[offset];
                _gestureData.down[index] = fifo[offset + 1];
                _gestureData.left[index] = fifo[offset + 2];
                _gestureData.right[index] = fifo[offset + 3];
                ++_gestureData.total;
            }

            // A still hand clears the counters: there is nothing to decode, and the direction
            // of the swipe before it must not stay.
            if (processGestureData()) {
                decodeGesture();
            }
            _gestureData.index = 0;
            _gestureData.total = 0;
        }

        steamiSleepMs(APDS9960_FIFO_PAUSE_MS);
    } while (gestureAvailable() && steamiMillis() - started < timeoutMs);

    decodeGesture();
    Gesture result = _gestureMotion;
    resetGestureParameters();
    return result;
}

void SteamiAPDS9960Core::resetGestureParameters() {
    _gestureData = GestureData{};
    _gestureUdDelta = 0;
    _gestureLrDelta = 0;
    _gestureUdCount = 0;
    _gestureLrCount = 0;
    _gestureNearCount = 0;
    _gestureFarCount = 0;
    _gestureMotion = Gesture::NONE;
    _gestureState = Gesture::NONE;
}

SteamiAPDS9960Core::AmbientLightGain SteamiAPDS9960Core::ambientLightGain() {
    uint8_t value = 0;
    readReg(APDS9960_REG_CONTROL, value);
    return static_cast<AmbientLightGain>(value & APDS9960_CONTROL_AGAIN_MASK);
}

void SteamiAPDS9960Core::setAmbientLightGain(AmbientLightGain gain) {
    _lightKnown = false;  // the last measurement was made with another gain
    updateRegister(APDS9960_REG_CONTROL, APDS9960_CONTROL_AGAIN_MASK, static_cast<uint8_t>(gain));
}

SteamiAPDS9960Core::ProximityGain SteamiAPDS9960Core::proximityGain() {
    uint8_t value = 0;
    readReg(APDS9960_REG_CONTROL, value);
    return static_cast<ProximityGain>((value & APDS9960_CONTROL_PGAIN_MASK) >> 2);
}

void SteamiAPDS9960Core::setProximityGain(ProximityGain gain) {
    updateRegister(APDS9960_REG_CONTROL, APDS9960_CONTROL_PGAIN_MASK,
                   static_cast<uint8_t>(static_cast<uint8_t>(gain) << 2));
}

SteamiAPDS9960Core::LedDrive SteamiAPDS9960Core::ledDrive() {
    uint8_t value = 0;
    readReg(APDS9960_REG_CONTROL, value);
    return static_cast<LedDrive>((value & APDS9960_CONTROL_LDRIVE_MASK) >> 6);
}

void SteamiAPDS9960Core::setLedDrive(LedDrive drive) {
    updateRegister(APDS9960_REG_CONTROL, APDS9960_CONTROL_LDRIVE_MASK,
                   static_cast<uint8_t>(static_cast<uint8_t>(drive) << 6));
}

SteamiAPDS9960Core::LedBoost SteamiAPDS9960Core::ledBoost() {
    uint8_t value = 0;
    readReg(APDS9960_REG_CONFIG2, value);
    return static_cast<LedBoost>((value & APDS9960_CONFIG2_LED_BOOST_MASK) >> 4);
}

void SteamiAPDS9960Core::setLedBoost(LedBoost boost) {
    updateRegister(APDS9960_REG_CONFIG2, APDS9960_CONFIG2_LED_BOOST_MASK,
                   static_cast<uint8_t>(static_cast<uint8_t>(boost) << 4));
}

bool SteamiAPDS9960Core::proximityGainCompensationEnabled() {
    uint8_t value = 0;
    readReg(APDS9960_REG_CONFIG3, value);
    return (value & APDS9960_CONFIG3_PCMP) != 0;
}

void SteamiAPDS9960Core::setProximityGainCompensation(bool enable) {
    updateRegister(APDS9960_REG_CONFIG3, APDS9960_CONFIG3_PCMP, enable ? APDS9960_CONFIG3_PCMP : 0);
}

uint8_t SteamiAPDS9960Core::proximityPhotodiodeMask() {
    uint8_t value = 0;
    readReg(APDS9960_REG_CONFIG3, value);
    return value & APDS9960_CONFIG3_PMASK_MASK;
}

void SteamiAPDS9960Core::setProximityPhotodiodeMask(uint8_t mask) {
    updateRegister(APDS9960_REG_CONFIG3, APDS9960_CONFIG3_PMASK_MASK,
                   mask & APDS9960_CONFIG3_PMASK_MASK);
}

uint8_t SteamiAPDS9960Core::gestureEnterThreshold() {
    uint8_t value = 0;
    readReg(APDS9960_REG_GPENTH, value);
    return value;
}

void SteamiAPDS9960Core::setGestureEnterThreshold(uint8_t threshold) {
    writeReg(APDS9960_REG_GPENTH, threshold);
}

uint8_t SteamiAPDS9960Core::gestureExitThreshold() {
    uint8_t value = 0;
    readReg(APDS9960_REG_GEXTH, value);
    return value;
}

void SteamiAPDS9960Core::setGestureExitThreshold(uint8_t threshold) {
    writeReg(APDS9960_REG_GEXTH, threshold);
}

SteamiAPDS9960Core::GestureGain SteamiAPDS9960Core::gestureGain() {
    uint8_t value = 0;
    readReg(APDS9960_REG_GCONF2, value);
    return static_cast<GestureGain>((value & APDS9960_GCONF2_GGAIN_MASK) >> 5);
}

void SteamiAPDS9960Core::setGestureGain(GestureGain gain) {
    updateRegister(APDS9960_REG_GCONF2, APDS9960_GCONF2_GGAIN_MASK,
                   static_cast<uint8_t>(static_cast<uint8_t>(gain) << 5));
}

SteamiAPDS9960Core::LedDrive SteamiAPDS9960Core::gestureLedDrive() {
    uint8_t value = 0;
    readReg(APDS9960_REG_GCONF2, value);
    return static_cast<LedDrive>((value & APDS9960_GCONF2_GLDRIVE_MASK) >> 3);
}

void SteamiAPDS9960Core::setGestureLedDrive(LedDrive drive) {
    updateRegister(APDS9960_REG_GCONF2, APDS9960_GCONF2_GLDRIVE_MASK,
                   static_cast<uint8_t>(static_cast<uint8_t>(drive) << 3));
}

SteamiAPDS9960Core::GestureWaitTime SteamiAPDS9960Core::gestureWaitTime() {
    uint8_t value = 0;
    readReg(APDS9960_REG_GCONF2, value);
    return static_cast<GestureWaitTime>(value & APDS9960_GCONF2_GWTIME_MASK);
}

void SteamiAPDS9960Core::setGestureWaitTime(GestureWaitTime waitTime) {
    updateRegister(APDS9960_REG_GCONF2, APDS9960_GCONF2_GWTIME_MASK,
                   static_cast<uint8_t>(waitTime));
}

uint16_t SteamiAPDS9960Core::lightInterruptLowThreshold() {
    uint8_t bytes[2] = {};
    readRegs(APDS9960_REG_AILTL, bytes, 2);
    return static_cast<uint16_t>(bytes[0] | (static_cast<uint16_t>(bytes[1]) << 8));
}

void SteamiAPDS9960Core::setLightInterruptLowThreshold(uint16_t threshold) {
    writeReg(APDS9960_REG_AILTL, static_cast<uint8_t>(threshold));
    writeReg(APDS9960_REG_AILTH, static_cast<uint8_t>(threshold >> 8));
}

uint16_t SteamiAPDS9960Core::lightInterruptHighThreshold() {
    uint8_t bytes[2] = {};
    readRegs(APDS9960_REG_AIHTL, bytes, 2);
    return static_cast<uint16_t>(bytes[0] | (static_cast<uint16_t>(bytes[1]) << 8));
}

void SteamiAPDS9960Core::setLightInterruptHighThreshold(uint16_t threshold) {
    writeReg(APDS9960_REG_AIHTL, static_cast<uint8_t>(threshold));
    writeReg(APDS9960_REG_AIHTH, static_cast<uint8_t>(threshold >> 8));
}

uint8_t SteamiAPDS9960Core::proximityInterruptLowThreshold() {
    uint8_t value = 0;
    readReg(APDS9960_REG_PILT, value);
    return value;
}

void SteamiAPDS9960Core::setProximityInterruptLowThreshold(uint8_t threshold) {
    writeReg(APDS9960_REG_PILT, threshold);
}

uint8_t SteamiAPDS9960Core::proximityInterruptHighThreshold() {
    uint8_t value = 0;
    readReg(APDS9960_REG_PIHT, value);
    return value;
}

void SteamiAPDS9960Core::setProximityInterruptHighThreshold(uint8_t threshold) {
    writeReg(APDS9960_REG_PIHT, threshold);
}

bool SteamiAPDS9960Core::ambientLightInterruptEnabled() {
    return (mode() & APDS9960_ENABLE_AIEN) != 0;
}

void SteamiAPDS9960Core::setAmbientLightInterrupt(bool enable) {
    setMode(Mode::AMBIENT_LIGHT_INTERRUPT, enable);
}

bool SteamiAPDS9960Core::proximityInterruptEnabled() {
    return (mode() & APDS9960_ENABLE_PIEN) != 0;
}

void SteamiAPDS9960Core::setProximityInterrupt(bool enable) {
    setMode(Mode::PROXIMITY_INTERRUPT, enable);
}

bool SteamiAPDS9960Core::gestureInterruptEnabled() {
    uint8_t value = 0;
    readReg(APDS9960_REG_GCONF4, value);
    return (value & APDS9960_GCONF4_GIEN) != 0;
}

void SteamiAPDS9960Core::setGestureInterrupt(bool enable) {
    updateRegister(APDS9960_REG_GCONF4, APDS9960_GCONF4_GIEN, enable ? APDS9960_GCONF4_GIEN : 0);
}

void SteamiAPDS9960Core::clearAmbientLightInterrupt() {
    uint8_t ignored = 0;
    readReg(APDS9960_REG_AICLEAR, ignored);
}

void SteamiAPDS9960Core::clearProximityInterrupt() {
    uint8_t ignored = 0;
    readReg(APDS9960_REG_PICLEAR, ignored);
}

bool SteamiAPDS9960Core::gestureModeEnabled() {
    uint8_t value = 0;
    readReg(APDS9960_REG_GCONF4, value);
    return (value & APDS9960_GCONF4_GMODE) != 0;
}

void SteamiAPDS9960Core::setGestureMode(bool enable) {
    updateRegister(APDS9960_REG_GCONF4, APDS9960_GCONF4_GMODE, enable ? APDS9960_GCONF4_GMODE : 0);
}

bool SteamiAPDS9960Core::validDeviceId(uint8_t id) const {
    return id == APDS9960_DEVICE_ID_1 || id == APDS9960_DEVICE_ID_2 || id == APDS9960_DEVICE_ID_3;
}

bool SteamiAPDS9960Core::waitForLight(uint32_t timeoutMs) {
    uint32_t started = steamiMillis();
    while (steamiMillis() - started < timeoutMs) {
        if (lightReady()) {
            return true;
        }
        steamiSleepMs(10);
    }
    return false;
}

bool SteamiAPDS9960Core::waitForProximity(uint32_t timeoutMs) {
    uint32_t started = steamiMillis();
    while (steamiMillis() - started < timeoutMs) {
        if (proximityReady()) {
            return true;
        }
        steamiSleepMs(10);
    }
    return false;
}

bool SteamiAPDS9960Core::waitForNewLight(uint32_t timeoutMs) {
    // Reading the light clears AVALID: it may tell of a measurement made long ago.
    uint8_t ignored = 0;
    readReg(APDS9960_REG_CDATAL, ignored);
    return waitForLight(timeoutMs);
}

bool SteamiAPDS9960Core::ensureLightEnabled() {
    const uint8_t enabled = mode();
    const uint8_t gesturesAndLight =
        APDS9960_ENABLE_PON | APDS9960_ENABLE_AEN | APDS9960_ENABLE_GEN;

    if ((enabled & gesturesAndLight) == gesturesAndLight && gestureModeEnabled()) {
        return refreshLightDuringGesture();
    }

    if ((enabled & APDS9960_ENABLE_PON) == 0) {
        powerOn();
    }

    if ((enabled & APDS9960_ENABLE_AEN) == 0) {
        setMode(Mode::AMBIENT_LIGHT, true);
        _lightKnown = false;
    }

    // With the gestures, the registers may date from before a gesture, even one that no reading
    // saw, or a gain change. AVALID does not tell how old they are.
    const bool stale = (enabled & APDS9960_ENABLE_GEN) != 0 && (_lightBlocked || !lightIsRecent());
    _lightBlocked = false;
    if (stale ? waitForNewLight() : (lightReady() || waitForLight())) {
        return lightMeasured();
    }
    // A gesture may have begun during the wait.
    return (enabled & APDS9960_ENABLE_GEN) != 0 && refreshLightDuringGesture();
}

bool SteamiAPDS9960Core::lightMeasured() {
    _lightMs = steamiMillis();
    _lightKnown = true;
    return true;
}

bool SteamiAPDS9960Core::lightIsRecent() const {
    return _lightKnown && steamiMillis() - _lightMs < APDS9960_DEFAULT_READY_TIMEOUT_MS;
}

bool SteamiAPDS9960Core::refreshLightDuringGesture() {
    // The chip measures no light while its gesture engine runs, and the engine keeps running as
    // long as something, even a reflection, stays above the exit threshold. The registers keep the
    // last measurement: enough for the next channels, and for the length of a real gesture.
    const uint32_t now = steamiMillis();
    // A measurement ended since the last reading: the engine had stopped, it is a new gesture.
    if (!_lightBlocked || lightReady()) {
        _blockedMs = now;
    }
    _lightBlocked = true;
    if (lightIsRecent()) {
        return true;
    }

    // Leave a gesture the time to end, counted from when it was first seen.
    const uint32_t seen = now - _blockedMs;
    if (seen < APDS9960_DEFAULT_READY_TIMEOUT_MS) {
        const bool ready = waitForNewLight(APDS9960_DEFAULT_READY_TIMEOUT_MS - seen);
        if (!gestureModeEnabled()) {
            // It has just ended: a measurement is under way.
            _lightBlocked = false;
            return (ready || waitForLight()) && lightMeasured();
        }
        if (ready) {
            return lightMeasured();
        }
    }

    // Something stays there: pause the engine for one measurement.
    setMode(Mode::GESTURE, false);
    setGestureMode(false);
    const bool ready = waitForNewLight();
    // Stop the light meanwhile: the measurement under way would end during the gesture, and
    // AVALID tell of a gesture that has stopped. The registers keep the light.
    setMode(Mode::AMBIENT_LIGHT, false);
    setGestureMode(true);
    setMode(Mode::GESTURE, true);
    steamiSleepMs(APDS9960_GESTURE_START_MS);
    setMode(Mode::AMBIENT_LIGHT, true);
    return ready && lightMeasured();
}

bool SteamiAPDS9960Core::ensureProximityEnabled() {
    uint8_t enabled = mode();

    if ((enabled & APDS9960_ENABLE_PON) == 0) {
        powerOn();
    }

    if ((enabled & APDS9960_ENABLE_PEN) == 0) {
        setMode(Mode::PROXIMITY, true);
    }

    return proximityReady() || waitForProximity();
}

bool SteamiAPDS9960Core::readColorChannel(uint8_t lowRegister, uint16_t& value) {
    value = 0;
    if (!ensureLightEnabled()) {
        return false;
    }

    uint8_t bytes[2] = {};
    if (readRegs(lowRegister, bytes, 2) != 2) {
        return false;
    }

    value = static_cast<uint16_t>(bytes[0] | (static_cast<uint16_t>(bytes[1]) << 8));
    return true;
}

bool SteamiAPDS9960Core::processGestureData() {
    if (_gestureData.total <= 4 || _gestureData.total > APDS9960_GESTURE_DATASETS_MAX) {
        return false;
    }

    int16_t uFirst = 0;
    int16_t dFirst = 0;
    int16_t lFirst = 0;
    int16_t rFirst = 0;
    int16_t uLast = 0;
    int16_t dLast = 0;
    int16_t lLast = 0;
    int16_t rLast = 0;

    for (uint8_t i = 0; i < _gestureData.total; ++i) {
        if (_gestureData.up[i] > APDS9960_GESTURE_THRESHOLD_OUT &&
            _gestureData.down[i] > APDS9960_GESTURE_THRESHOLD_OUT &&
            _gestureData.left[i] > APDS9960_GESTURE_THRESHOLD_OUT &&
            _gestureData.right[i] > APDS9960_GESTURE_THRESHOLD_OUT) {
            uFirst = _gestureData.up[i];
            dFirst = _gestureData.down[i];
            lFirst = _gestureData.left[i];
            rFirst = _gestureData.right[i];
            break;
        }
    }

    if (uFirst == 0 || dFirst == 0 || lFirst == 0 || rFirst == 0) {
        return false;
    }

    for (int i = _gestureData.total - 1; i >= 0; --i) {
        if (_gestureData.up[i] > APDS9960_GESTURE_THRESHOLD_OUT &&
            _gestureData.down[i] > APDS9960_GESTURE_THRESHOLD_OUT &&
            _gestureData.left[i] > APDS9960_GESTURE_THRESHOLD_OUT &&
            _gestureData.right[i] > APDS9960_GESTURE_THRESHOLD_OUT) {
            uLast = _gestureData.up[i];
            dLast = _gestureData.down[i];
            lLast = _gestureData.left[i];
            rLast = _gestureData.right[i];
            break;
        }
    }

    if (uLast == 0 || dLast == 0 || lLast == 0 || rLast == 0) {
        return false;
    }

    const int16_t udDenFirst = static_cast<int16_t>(uFirst + dFirst);
    const int16_t lrDenFirst = static_cast<int16_t>(lFirst + rFirst);
    const int16_t udDenLast = static_cast<int16_t>(uLast + dLast);
    const int16_t lrDenLast = static_cast<int16_t>(lLast + rLast);

    if (udDenFirst == 0 || lrDenFirst == 0 || udDenLast == 0 || lrDenLast == 0) {
        return false;
    }

    int16_t udRatioFirst = static_cast<int16_t>(((uFirst - dFirst) * 100L) / udDenFirst);
    int16_t lrRatioFirst = static_cast<int16_t>(((lFirst - rFirst) * 100L) / lrDenFirst);
    int16_t udRatioLast = static_cast<int16_t>(((uLast - dLast) * 100L) / udDenLast);
    int16_t lrRatioLast = static_cast<int16_t>(((lLast - rLast) * 100L) / lrDenLast);

    int16_t udDelta = static_cast<int16_t>(udRatioLast - udRatioFirst);
    int16_t lrDelta = static_cast<int16_t>(lrRatioLast - lrRatioFirst);
    _gestureUdDelta = static_cast<int16_t>(_gestureUdDelta + udDelta);
    _gestureLrDelta = static_cast<int16_t>(_gestureLrDelta + lrDelta);

    _gestureUdCount = gestureSign(_gestureUdDelta);
    _gestureLrCount = gestureSign(_gestureLrDelta);

    if (_gestureUdCount == 0 && _gestureLrCount == 0 &&
        abs(udDelta) < APDS9960_GESTURE_SENSITIVITY_2 &&
        abs(lrDelta) < APDS9960_GESTURE_SENSITIVITY_2) {
        if (udDelta == 0 && lrDelta == 0) {
            ++_gestureNearCount;
        } else {
            ++_gestureFarCount;
        }

        if (_gestureNearCount >= 10 && _gestureFarCount >= 2) {
            _gestureState = (udDelta == 0 && lrDelta == 0) ? Gesture::NEAR : Gesture::FAR;
            return true;
        }
    } else if ((_gestureUdCount != 0 || _gestureLrCount != 0) &&
               abs(udDelta) < APDS9960_GESTURE_SENSITIVITY_2 &&
               abs(lrDelta) < APDS9960_GESTURE_SENSITIVITY_2 && udDelta == 0 && lrDelta == 0) {
        ++_gestureNearCount;
        if (_gestureNearCount >= 10) {
            _gestureUdCount = 0;
            _gestureLrCount = 0;
            _gestureUdDelta = 0;
            _gestureLrDelta = 0;
        }
    }

    return false;
}

bool SteamiAPDS9960Core::decodeGesture() {
    if (_gestureState == Gesture::NEAR || _gestureState == Gesture::FAR) {
        _gestureMotion = _gestureState;
        return true;
    }

    if (_gestureUdCount == -1 && _gestureLrCount == 0) {
        _gestureMotion = Gesture::UP;
    } else if (_gestureUdCount == 1 && _gestureLrCount == 0) {
        _gestureMotion = Gesture::DOWN;
    } else if (_gestureUdCount == 0 && _gestureLrCount == 1) {
        _gestureMotion = Gesture::RIGHT;
    } else if (_gestureUdCount == 0 && _gestureLrCount == -1) {
        _gestureMotion = Gesture::LEFT;
    } else if (_gestureUdCount == -1 && _gestureLrCount == 1) {
        _gestureMotion = abs(_gestureUdDelta) > abs(_gestureLrDelta) ? Gesture::UP : Gesture::RIGHT;
    } else if (_gestureUdCount == 1 && _gestureLrCount == -1) {
        _gestureMotion =
            abs(_gestureUdDelta) > abs(_gestureLrDelta) ? Gesture::DOWN : Gesture::LEFT;
    } else if (_gestureUdCount == -1 && _gestureLrCount == -1) {
        _gestureMotion = abs(_gestureUdDelta) > abs(_gestureLrDelta) ? Gesture::UP : Gesture::LEFT;
    } else if (_gestureUdCount == 1 && _gestureLrCount == 1) {
        _gestureMotion =
            abs(_gestureUdDelta) > abs(_gestureLrDelta) ? Gesture::DOWN : Gesture::RIGHT;
    } else {
        return false;
    }

    return true;
}

bool SteamiAPDS9960Core::readReg(uint8_t reg, uint8_t& value) {
    return i2cRead(reg, &value, 1);
}

bool SteamiAPDS9960Core::writeReg(uint8_t reg, uint8_t value) {
    return i2cWrite(reg, &value, 1);
}

size_t SteamiAPDS9960Core::readRegs(uint8_t reg, uint8_t* buffer, size_t length) {
    // Not i2cRead(): the complete datasets of a gesture count, even when the bus cut the reading.
    memset(buffer, 0, length);
    return i2cSend(&reg, 1, false) ? i2cReceive(buffer, length) : 0;
}

void SteamiAPDS9960Core::updateRegister(uint8_t reg, uint8_t mask, uint8_t value) {
    uint8_t current = 0;
    if (!readReg(reg, current)) {
        return;
    }
    current = static_cast<uint8_t>((current & ~mask) | (value & mask));
    writeReg(reg, current);
}
