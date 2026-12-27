// SPDX-License-Identifier: GPL-3.0-or-later

// Fibers for the tests on the computer: one thread each, a single one running at a time. As with
// CODAL, a fiber gives its turn only in fiber_sleep(). Time then jumps to the first one to wake up.
//
// No Unity assertion inside a fiber: it would jump out of the wrong thread. Keep the results, and
// check them after runFibers().

#pragma once

#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#include "FakeCodal.h"

class FakeFibers {
   public:
    /// Runs all of them, in turn, until the last one returns.
    static void run(const std::vector<std::function<void()>>& bodies) {
        FakeFibers fibers(bodies.size());
        codal::onFiberSleep = [&](unsigned long ms) { fibers.sleep(ms); };
        std::vector<std::thread> threads;
        for (size_t i = 0; i < bodies.size(); i++) {
            threads.emplace_back([&fibers, &bodies, i] {
                fibers.waitTurn(i);
                bodies[i]();
                fibers.finish(i);
            });
        }
        for (auto& t : threads) {
            t.join();
        }
        codal::onFiberSleep = nullptr;
    }

   private:
    static constexpr uint64_t DONE = UINT64_MAX;

    explicit FakeFibers(size_t count) : wake(count, codal::fakeTimer.now) {}

    void waitTurn(size_t i) {
        std::unique_lock<std::mutex> lock(mutex);
        turn.wait(lock, [&] { return current == i; });
    }

    void sleep(unsigned long ms) {
        const size_t i = current;
        wake[i] = codal::fakeTimer.now + ms;
        next();
        waitTurn(i);
    }

    void finish(size_t i) {
        wake[i] = DONE;
        next();
    }

    // Only the running fiber comes here. For the same time, the ones after it go first.
    void next() {
        size_t best = current;
        for (size_t k = 1; k <= wake.size(); k++) {
            const size_t i = (current + k) % wake.size();
            if (k == 1 || wake[i] < wake[best]) {
                best = i;
            }
        }
        if (wake[best] == DONE) {
            return;
        }
        if (wake[best] > codal::fakeTimer.now) {
            codal::advanceTime(static_cast<unsigned long>(wake[best] - codal::fakeTimer.now));
        }
        {
            std::lock_guard<std::mutex> lock(mutex);
            current = best;
        }
        turn.notify_all();
    }

    std::mutex mutex;
    std::condition_variable turn;
    size_t current = 0;
    std::vector<uint64_t> wake;
};
