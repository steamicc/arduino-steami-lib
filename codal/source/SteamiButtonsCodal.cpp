// SPDX-License-Identifier: GPL-3.0-or-later

// The pins of A, B and MENU on CODAL, and the events of the seven buttons.

#include <AbstractButton.h>
#include <CodalComponent.h>
#include <Event.h>
#include <STM32Pin.h>
#include <SteamiButtonEvents.h>
#include <SteamiEvents.h>

void SteamiButtons::attachPins() {
    _mcuPins[0]->setIRQ([](int) { edgeA(); });
    _mcuPins[1]->setIRQ([](int) { edgeB(); });
    _mcuPins[2]->setIRQ([](int) { edgeMenu(); });
    for (codal::STM32Pin* pin : _mcuPins) {
        pin->setPull(codal::PullMode::Up);
        pin->eventOn(DEVICE_PIN_INTERRUPT_ON_EDGE);
    }
}

bool SteamiButtons::isDown(uint8_t i) const {
    return _mcuPins[i]->getDigitalValue() == 0;
}

int SteamiButtonEvents::startEvents(uint32_t periodMs) {
    _buttons.begin();  // without the expander, A, B and MENU still work
    return SteamiSampler::startEvents(periodMs);
}

void SteamiButtonEvents::measure() {
    // In the order of the bits of SteamiButtons.
    static constexpr uint16_t kSources[] = {
        DEVICE_ID_BUTTON_A,    DEVICE_ID_BUTTON_B,    STEAMI_ID_BUTTON_MENU, DEVICE_ID_BUTTON_UP,
        DEVICE_ID_BUTTON_DOWN, DEVICE_ID_BUTTON_LEFT, DEVICE_ID_BUTTON_RIGHT};
    uint8_t pressed = 0;
    uint8_t released = 0;
    const uint8_t state = _buttons.takeAll(pressed, released);
    if (!started()) {
        return;
    }
    for (uint8_t i = 0; i < SteamiButtons::COUNT; i++) {
        const uint8_t bit = 1U << i;
        // A tap ends released, a release followed by a new press ends pressed.
        const bool down = (state & bit) != 0;
        if (down && (released & bit) != 0) {
            codal::Event(kSources[i], DEVICE_BUTTON_EVT_UP);
        }
        if ((pressed & bit) != 0) {
            codal::Event(kSources[i], DEVICE_BUTTON_EVT_DOWN);
        }
        if (!down && (released & bit) != 0) {
            codal::Event(kSources[i], DEVICE_BUTTON_EVT_UP);
        }
    }
}
