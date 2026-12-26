// SPDX-License-Identifier: GPL-3.0-or-later
// Where the microphone driver gets its PDM blocks: the SAI1 of the board (SteamiPdmSai.cpp), or
// the source that a test or a simulator defines.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "SteamiIMP34DT05_const.h"

/// Receives one block every IMP34DT05_BLOCK_MS: IMP34DT05_SAI_BYTES_PER_BLOCK bytes, slot 0 and
/// slot 1 of each frame alternating. A plain function: on the board an interrupt calls it, with no
/// virtual call. SteamiInterruptGuard must hold it back: call it from an interrupt, or from the
/// thread of the sketch (in delay(), for a simulator), never from another thread.
typedef void (*SteamiPdmBlockHandler)(const uint8_t* data, size_t length);

class SteamiPdmSource {
   public:
    /// Prepares the source and keeps the handler. Does not start the clock of the microphone.
    /// Called again without end(), it starts over with the new handler. When it answers false it
    /// has released everything: end() is not called.
    virtual bool begin(SteamiPdmBlockHandler handler) = 0;

    /// Starts and stops the blocks. The microphone powers down when its clock stops. After start()
    /// the driver waits in delay() for the first blocks, at most IMP34DT05_START_TIMEOUT_MS: they
    /// must arrive meanwhile. No block arrives once stop() has returned. When start() answers false
    /// the driver calls end().
    virtual bool start() = 0;
    virtual void stop() = 0;

    /// Stops and releases what begin() took.
    virtual void end() = 0;

   protected:
    // Never deleted through this class: not virtual, which costs nothing on the board.
    ~SteamiPdmSource() = default;
};

/// The source of the board, or nullptr where there is none. Weak outside the board: a test or a
/// simulator defines its own.
SteamiPdmSource* steamiPdmDefaultSource();
