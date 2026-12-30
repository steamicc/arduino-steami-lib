// SPDX-License-Identifier: GPL-3.0-or-later
#include "LineSampler.h"

#include <Arduino.h>
#include <SteamiPlatform.h>

#if defined(STEAMI_TARGET_STM32) && defined(STM32WBxx) && defined(DMA2_Channel1) && \
    defined(HAL_DMA_MODULE_ENABLED)
#define STEAMI_LINE_SAMPLER_HARDWARE 1
#endif

#ifdef STEAMI_LINE_SAMPLER_HARDWARE

namespace {

constexpr uint32_t RING = 16384;      // 4 ms at 4 MHz
constexpr uint32_t QUEUE = 1024;      // runs waiting for drain()
constexpr uint32_t IRQ_PRIORITY = 2;  // LPUART1 (Serial) is UART_IRQ_PRIO = 1: ours is below

DMA_HandleTypeDef dma;
alignas(4) uint8_t ring[RING];

volatile bool active = false;
uint32_t tail = 0;       // next sample to read
uint64_t processed = 0;  // samples handed to the extractor
uint64_t cycles = 0;     // CPU cycles from begin() up to lastCyc
uint32_t lastCyc = 0;
uint64_t lostExtra = 0;  // ticks of runs dropped because the queue was full

RunExtractor isrEx;
Run queue[QUEUE];
uint32_t qHead = 0;  // written by the interrupt
uint32_t qTail = 0;  // read by drain(), with the interrupt masked

uint32_t head() {
    return (RING - __HAL_DMA_GET_COUNTER(&dma)) % RING;
}

// Feeds the samples between `tail` and the DMA's write position to `ex`, and keeps the cycle
// count up to date (it wraps every 134 s at 32 MHz, so it is read at least every 2 ms).
template <typename Emit>
void advance(RunExtractor& ex, Emit emit) {
    const uint32_t h = head();
    const uint32_t now = DWT->CYCCNT;
    cycles += static_cast<uint32_t>(now - lastCyc);
    lastCyc = now;
    if (h >= tail) {
        ex.feedEach(ring + tail, h - tail, emit);
        processed += h - tail;
    } else {
        ex.feedEach(ring + tail, RING - tail, emit);
        ex.feedEach(ring, h, emit);
        processed += RING - tail + h;
    }
    tail = h;
}

void onDma(DMA_HandleTypeDef* /*handle*/) {
    advance(isrEx, [](const Run& run) {
        const uint32_t next = (qHead + 1) % QUEUE;
        if (next == qTail) {
            lostExtra += run.ticks;
            return;
        }
        queue[qHead] = run;
        qHead = next;
    });
}

}  // namespace

bool LineSampler::running() const {
    return active;
}

bool LineSampler::begin() {
    if (active) {
        end();
    }
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_TIM2_CLK_ENABLE();
    __HAL_RCC_DMAMUX1_CLK_ENABLE();
    __HAL_RCC_DMA2_CLK_ENABLE();

    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    // One update event every timer clock / 4 MHz ticks. A timer on APB1 runs at twice PCLK1
    // when the APB1 prescaler is not 1.
    uint32_t timerClock = HAL_RCC_GetPCLK1Freq();
    if ((RCC->CFGR & RCC_CFGR_PPRE1) != 0) {
        timerClock *= 2;
    }
    const uint32_t divider = (timerClock + SAMPLE_HZ / 2) / SAMPLE_HZ;

    dma = DMA_HandleTypeDef{};
    dma.Instance = DMA2_Channel1;  // DMA1 channels 1 and 2 are the microphone and Jacdac USART1
    dma.Init.Request = DMA_REQUEST_TIM2_UP;
    dma.Init.Direction = DMA_PERIPH_TO_MEMORY;
    dma.Init.PeriphInc = DMA_PINC_DISABLE;
    dma.Init.MemInc = DMA_MINC_ENABLE;
    dma.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;  // IDR is read as a halfword,
    dma.Init.MemDataAlignment = DMA_MDATAALIGN_BYTE;         // the low byte is written (PB0-7)
    dma.Init.Mode = DMA_CIRCULAR;
    dma.Init.Priority = DMA_PRIORITY_VERY_HIGH;
    (void)HAL_DMA_DeInit(&dma);
    if (HAL_DMA_Init(&dma) != HAL_OK) {
        return false;
    }
    dma.XferHalfCpltCallback = onDma;
    dma.XferCpltCallback = onDma;

    tail = 0;
    processed = 0;
    cycles = 0;
    lostExtra = 0;
    qHead = 0;
    qTail = 0;
    isrEx.reset();

    HAL_NVIC_SetPriority(DMA2_Channel1_IRQn, IRQ_PRIORITY, 0);
    HAL_NVIC_EnableIRQ(DMA2_Channel1_IRQn);
    if (HAL_DMA_Start_IT(&dma, reinterpret_cast<uint32_t>(&GPIOB->IDR),
                         reinterpret_cast<uint32_t>(ring), RING) != HAL_OK) {
        return false;
    }

    TIM2->CR1 = 0;
    TIM2->PSC = 0;
    TIM2->ARR = divider - 1;
    TIM2->CNT = 0;
    TIM2->EGR = TIM_EGR_UG;  // load ARR now; the flag it raises is cleared before the request
    TIM2->SR = 0;
    TIM2->DIER = TIM_DIER_UDE;
    lastCyc = DWT->CYCCNT;
    active = true;
    TIM2->CR1 = TIM_CR1_CEN;
    return true;
}

void LineSampler::end() {
    TIM2->CR1 = 0;
    TIM2->DIER = 0;
    HAL_NVIC_DisableIRQ(DMA2_Channel1_IRQn);
    (void)HAL_DMA_Abort(&dma);
    active = false;
}

size_t LineSampler::drain(RunExtractor& ex, std::vector<Run>& out) {
    if (!active) {
        return 0;
    }
    const size_t before = out.size();
    HAL_NVIC_DisableIRQ(DMA2_Channel1_IRQn);
    while (qTail != qHead) {
        out.push_back(queue[qTail]);
        qTail = (qTail + 1) % QUEUE;
    }
    ex = isrEx;  // the run in progress at the end of the interrupt's work goes on here
    advance(ex, [&out](const Run& run) { out.push_back(run); });
    isrEx = ex;
    HAL_NVIC_EnableIRQ(DMA2_Channel1_IRQn);
    return out.size() - before;
}

void LineSampler::hold() {
    HAL_NVIC_DisableIRQ(DMA2_Channel1_IRQn);
}

void LineSampler::release() {
    if (active) {
        HAL_NVIC_EnableIRQ(DMA2_Channel1_IRQn);
    }
}

constexpr uint64_t LOST_TOLERANCE_SAMPLES = 2;

uint64_t LineSampler::lostSamples() {
    if (!active) {
        return 0;
    }
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    const uint32_t h = head();  // the write position first, the cycle count right after
    const uint32_t now = DWT->CYCCNT;
    const uint64_t elapsed = cycles + static_cast<uint32_t>(now - lastCyc);
    const uint64_t pending = (h + RING - tail) % RING;
    const uint64_t written = processed + pending;
    const uint64_t extra = lostExtra;
    __set_PRIMASK(primask);
    const uint64_t expected = elapsed * SAMPLE_HZ / SystemCoreClock;
    const uint64_t raw = (expected > written ? expected - written : 0) + extra;
    // A constant offset of 1 or 2 samples is not a loss: a DMA transfer in flight, and the skew
    // between reading the DMA position and the cycle count. A real loss keeps growing.
    return raw > LOST_TOLERANCE_SAMPLES ? raw - LOST_TOLERANCE_SAMPLES : 0;
}

// The library's JacdacUartPort uses DMA1 channel 2; this is DMA2 channel 1.
extern "C" void DMA2_Channel1_IRQHandler(void) {
    HAL_DMA_IRQHandler(&dma);
}

#else  // no board: the native tests do not use the sampler

bool LineSampler::begin() {
    return false;
}
void LineSampler::end() {}
bool LineSampler::running() const {
    return false;
}
size_t LineSampler::drain(RunExtractor& /*ex*/, std::vector<Run>& /*out*/) {
    return 0;
}
void LineSampler::hold() {}
void LineSampler::release() {}
uint64_t LineSampler::lostSamples() {
    return 0;
}

#endif
