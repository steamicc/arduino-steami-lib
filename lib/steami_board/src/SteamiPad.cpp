// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiPad.h"

namespace {

constexpr SteamiFunctionInfo kInfo = {SteamiFunction::PADS, "SteamiPad", "pad expander",
                                      "Check the board or try another one.",
                                      "read() will return 0."};

bool isPad(uint8_t pad) {
    return pad == STEAMI_PAD_P24 || pad == STEAMI_PAD_P25 || pad == STEAMI_PAD_P28 ||
           pad == STEAMI_PAD_P29;
}

}  // namespace

SteamiPad::SteamiPad(uint8_t pad, SteamiBoard& board) : _handle(board, kInfo), _pad(pad) {}

SteamiMCP23009E* SteamiPad::expander() {
    if (!isPad(_pad) || !_handle.ready() || _handle.chipId() != SteamiChip::MCP23009E) {
        return nullptr;
    }
    return _handle.board().mcp23009e();
}

bool SteamiPad::setInput(bool pullup) {
    SteamiMCP23009E* chip = expander();
    if (chip == nullptr) {
        return false;
    }
    _output = false;
    return chip->setup(_pad, MCP23009_DIR_INPUT, pullup ? MCP23009_PULLUP : MCP23009_NO_PULLUP);
}

bool SteamiPad::setOutput() {
    SteamiMCP23009E* chip = expander();
    if (chip == nullptr) {
        return false;
    }
    _output = false;  // set the direction again, after the latch
    return drive(*chip, true);
}

int SteamiPad::read() {
    SteamiMCP23009E* chip = expander();
    if (chip == nullptr) {
        return 0;
    }
    // Reading GPIO clears the interrupt latch of the expander: deliver the D-PAD changes it holds
    // first (to SteamiButtons and the callbacks of the sketch), as SteamiButtons does.
    uint8_t port = 0;
    if (!chip->interruptEvent() || !chip->gpio(port)) {
        return 0;
    }
    return (port >> _pad) & 0x01;
}

bool SteamiPad::write(bool value) {
    SteamiMCP23009E* chip = expander();
    if (chip == nullptr) {
        return false;
    }
    return drive(*chip, value);
}

bool SteamiPad::drive(SteamiMCP23009E& chip, bool value) {
    // The latch first, then the direction: the pad starts at the right level. setLevel() would
    // ignore a pad that is still an input.
    // A failed read gives no level to write back: the other pads would change.
    uint8_t olat = 0;
    if (!chip.olat(olat)) {
        return false;
    }
    olat = value ? static_cast<uint8_t>(olat | (1U << _pad))
                 : static_cast<uint8_t>(olat & ~(1U << _pad));
    if (!chip.setOlat(olat)) {
        return false;
    }
    if (!_output) {
        _output = chip.setup(_pad, MCP23009_DIR_OUTPUT);
    }
    return _output;
}
