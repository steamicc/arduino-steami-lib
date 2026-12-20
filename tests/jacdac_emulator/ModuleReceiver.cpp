// SPDX-License-Identifier: GPL-3.0-or-later
#include "ModuleReceiver.h"

#include <stddef.h>

#include "JacdacFrame.h"

namespace {

constexpr uint32_t START_PULSE_MAX_TICKS = 1000 * SAMPLES_PER_US;  // uart_wait_high() gives up
constexpr uint32_t RX_TIMER_TICKS = 250 * SAMPLES_PER_US;          // setup_rx_timeout()
constexpr uint32_t BYTE_DEADLINE_TICKS = 12 * SAMPLES_PER_US;      // per frame byte
constexpr uint32_t DEADLINE_SLACK_TICKS = 60 * SAMPLES_PER_US;
constexpr uint32_t STOP_BIT_MIDDLE_TICKS = 38;  // 9.5 bits of 1 us after the start edge
constexpr size_t FRAME_BUFFER = 252;            // sizeof(jd_frame_t): 2 + 1 + 1 + 8 + 240
constexpr uint8_t SERVICE_SIZE_MAX = 236;

// The line as a function of time: runs from the start of the start pulse, high afterwards.
class Line {
   public:
    explicit Line(const std::vector<Run>& runs) : runs_(runs) {
        uint64_t t = 0;
        for (const Run& r : runs) {
            starts_.push_back(t);
            t += r.ticks;
        }
        end_ = t;
    }

    uint64_t end() const { return end_; }

    uint8_t levelAt(uint64_t t) const {
        for (size_t i = runs_.size(); i-- > 0;) {
            if (starts_[i] <= t) {
                return t < starts_[i] + runs_[i].ticks ? runs_[i].level : 1;
            }
        }
        return 1;
    }

    // First falling edge (start of a low run that follows a high one) strictly after t.
    bool nextFall(uint64_t t, uint64_t& edge) const {
        for (size_t i = 1; i < runs_.size(); ++i) {
            if (runs_[i].level == 0 && starts_[i] > t) {
                edge = starts_[i];
                return true;
            }
        }
        return false;
    }

   private:
    const std::vector<Run>& runs_;
    std::vector<uint64_t> starts_;
    uint64_t end_ = 0;
};

// The USART in 8N1: bytes read at bit middles from the first falling edge after `from`.
struct Reception {
    uint8_t buf[FRAME_BUFFER] = {};    // zeroed like rxFrame
    uint64_t when[FRAME_BUFFER] = {};  // time each byte lands in the buffer
    size_t count = 0;
    bool ended = false;  // framing error, or the DMA buffer full
    bool bufferFull = false;
    uint64_t endTime = 0;
};

Reception receive(const Line& line, uint64_t enableTime) {
    Reception rx;
    uint64_t after = enableTime;
    uint64_t edge;
    while (line.nextFall(after, edge)) {
        const uint64_t stopTime = edge + STOP_BIT_MIDDLE_TICKS;
        if (line.levelAt(edge + 2) != 0) {  // not a start bit: noise, look further
            after = edge;
            continue;
        }
        uint8_t value = 0;
        for (int bit = 0; bit < 8; ++bit) {
            value |= static_cast<uint8_t>(line.levelAt(edge + 4 * (bit + 1) + 2) << bit);
        }
        if (line.levelAt(stopTime) == 0) {  // framing error: the reception ends
            rx.ended = true;
            rx.endTime = stopTime;
            return rx;
        }
        rx.buf[rx.count] = value;
        rx.when[rx.count] = stopTime;
        ++rx.count;
        if (rx.count == FRAME_BUFFER) {  // DMA transfer complete: jd_rx_completed(-1)
            rx.ended = true;
            rx.bufferFull = true;
            rx.endTime = stopTime;
            return rx;
        }
        after = stopTime;
    }
    return rx;
}

// jd_rx_completed(): the checks on the frame in the buffer.
Drop checkFrame(const Reception& rx) {
    const uint8_t size = rx.buf[2];
    if (size == 0) {
        return Drop::Short;
    }
    if (rx.bufferFull) {
        return Drop::Uart;
    }
    const size_t declared = static_cast<size_t>(size) + 12;
    if (rx.count < declared) {
        return Drop::Short;
    }
    const uint16_t crc = static_cast<uint16_t>(rx.buf[0] | (rx.buf[1] << 8));
    if (jacdacCrc16(rx.buf, 2, declared) != crc) {
        return Drop::Crc;
    }
    if (declared > FRAME_BUFFER || rx.buf[12] > SERVICE_SIZE_MAX) {
        return Drop::Size;
    }
    return Drop::None;
}

}  // namespace

Verdict judgeFrame(const FrameShape& shape, const ReceiverSettings& s) {
    // A timeout never panics: rx_timeout() runs with interrupts disabled, so the "receiving"
    // flag is cleared before any EXTI can run; a latched edge then starts a new reception.
    const Verdict timeout{Drop::Timeout, false};
    if (shape.runs.empty() || shape.runs[0].ticks > START_PULSE_MAX_TICKS) {
        return timeout;
    }
    const Line line(shape.runs);
    const uint64_t te = shape.runs[0].ticks + static_cast<uint64_t>(s.rxReadyUs) * SAMPLES_PER_US;
    const Reception rx = receive(line, te);

    // setup_rx_timeout(), 250 us after the USART is enabled.
    const uint64_t timerAt = te + RX_TIMER_TICKS;
    if (!rx.ended || rx.endTime > timerAt) {
        uint8_t first8[8] = {};
        size_t sizeByte = 0;
        for (size_t i = 0; i < rx.count && rx.when[i] <= timerAt; ++i) {
            if (i < 8) {
                first8[i] = rx.buf[i];
            }
            if (i == 2) {
                sizeByte = rx.buf[2];
            }
        }
        bool allZero = true;
        for (uint8_t b : first8) {
            allZero = allZero && b == 0;
        }
        if (allZero) {
            return timeout;
        }
        const uint64_t deadline =
            timerAt + (sizeByte + 12) * BYTE_DEADLINE_TICKS + DEADLINE_SLACK_TICKS;
        if (!rx.ended || rx.endTime > deadline) {
            return timeout;
        }
    }

    // The framing error (or the full buffer), then jd_rx_completed().
    bool panic = false;
    const uint64_t endPulseStart = line.end() - shape.runs.back().ticks;
    const bool inEndPulse = shape.hasEnd && rx.endTime >= endPulseStart && rx.endTime < line.end();
    uint64_t edge;
    if (!inEndPulse && line.nextFall(rx.endTime, edge) &&
        edge <= rx.endTime + static_cast<uint64_t>(s.panicWindowUs) * SAMPLES_PER_US) {
        panic = true;
    }
    return Verdict{checkFrame(rx), panic};
}
