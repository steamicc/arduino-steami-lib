// SPDX-License-Identifier: GPL-3.0-or-later

#include <CodalFiber.h>
#include <SteamiTime.h>
#include <Timer.h>

uint32_t steamiMillis() {
    return static_cast<uint32_t>(codal::system_timer_current_time());
}

// The other fibers run meanwhile.
void steamiSleepMs(uint32_t ms) {
    codal::fiber_sleep(ms);
}

void steamiWaitUs(uint32_t us) {
    codal::system_timer_wait_us(us);
}
