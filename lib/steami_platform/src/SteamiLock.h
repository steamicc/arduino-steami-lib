// SPDX-License-Identifier: GPL-3.0-or-later

// Keeps the other fibers out of a sequence that they would break. They run meanwhile, and wait only
// if they want the same lock. Nothing to do on Arduino, where only one task runs.

#pragma once

#include "SteamiTarget.h"
#include "SteamiTime.h"

/// Not recursive: a second Guard on the same lock, in the same fiber, waits forever under CODAL.
class SteamiLock {
   public:
    constexpr SteamiLock() = default;

    /// Holds the lock for its lifetime. Never from an interrupt.
    class Guard {
       public:
#ifdef STEAMI_TARGET_CODAL
        explicit Guard(SteamiLock& lock) : _lock(lock) {
            // Fibers only switch while one sleeps: nobody comes between the test and the write.
            while (lock._held) {
                steamiSleepMs(1);
            }
            lock._held = true;
        }
        ~Guard() { _lock._held = false; }
#else
        explicit Guard(SteamiLock& /* lock */) {}
        ~Guard() {}  // user-provided: no unused-variable warning
#endif
        Guard(const Guard&) = delete;
        Guard& operator=(const Guard&) = delete;

#ifdef STEAMI_TARGET_CODAL
       private:
        SteamiLock& _lock;
#endif
    };

#ifdef STEAMI_TARGET_CODAL
   private:
    bool _held = false;
#endif
};
