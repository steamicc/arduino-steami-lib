// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiSampler.h"

#include <CodalComponent.h>
#include <EventModel.h>
#include <Timer.h>

#include "SteamiEvents.h"

using codal::Event;
using codal::EventModel;

SteamiSampler::~SteamiSampler() {
    stopEvents();
    if (_listening) {
        EventModel::defaultEventBus->ignore(STEAMI_ID_SAMPLER, _tick, this, &SteamiSampler::onTick);
    }
}

int SteamiSampler::startEvents(uint32_t periodMs) {
    stopEvents();
    if (periodMs == 0) {
        return DEVICE_INVALID_PARAMETER;
    }
    if (EventModel::defaultEventBus == nullptr) {
        return DEVICE_NOT_SUPPORTED;
    }
    // The listener stays until the end of the object: the bus refuses one that was just removed.
    if (!_listening) {
        // A measure longer than the period loses the ticks that come during it.
        const int result = EventModel::defaultEventBus->listen(STEAMI_ID_SAMPLER, _tick, this,
                                                               &SteamiSampler::onTick,
                                                               MESSAGE_BUS_LISTENER_DROP_IF_BUSY);
        if (result != DEVICE_OK) {
            return result;
        }
        _listening = true;
    }
    const int result = codal::system_timer_event_every(periodMs, STEAMI_ID_SAMPLER, _tick);
    _started = result == DEVICE_OK;
    return result;
}

void SteamiSampler::stopEvents() {
    if (_started) {
        _started = false;
        codal::system_timer_cancel_event(STEAMI_ID_SAMPLER, _tick);
    }
}

void SteamiSampler::onTick(Event) {
    if (_started) {  // else a tick that was already on its way
        measure();
    }
}
