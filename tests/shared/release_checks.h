// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

/*
 * Release guard for the on-board suites of a chip that only some STeaMi releases carry.
 *
 * The WSEN-HIDS, the WSEN-PADS, the APDS-9960 and the SSD1327 are on a V1a or a V1b, the BME280
 * and the GC9A01 on a V1c: the same lists as the `releases` field of the scenarios of
 * micropython-steami-lib. Call ignoreTestUnlessRelease() first in setUp(): on another release, or
 * when the release stays unknown, Unity reports each test as ignored with the reason, and the test
 * body does not run. Guard tearDown() with boardIsRelease(), so that it sends nothing to a chip
 * the board does not carry.
 *
 * The release comes from Steami.release(): a STEAMI_BOARD_V1x define, then the revision of the
 * board config, then the chips probed on the bus. To run a suite on a board whose release stays
 * unknown, force it at build time, for example:
 *
 *   PLATFORMIO_BUILD_FLAGS=-DSTEAMI_BOARD_V1B make test-hardware/wsen_hids
 */

#include <SteamiBoard.h>
#include <stddef.h>
#include <stdio.h>
#include <unity.h>

/// True when a chip fitted on `wanted` is on a board of release `board`. `wanted` is V1A, V1B,
/// V1AB (a V1a or a V1b) or V1C. A V1a or a V1b runs the suites of its own release and the V1AB
/// suites. A board probed as V1AB may be either one, so it runs only the V1AB suites, the chips
/// common to both: as in micropython-steami-lib and test_board_i2c. An UNKNOWN board runs none.
constexpr bool steamiReleaseMatches(SteamiRelease wanted, SteamiRelease board) {
    if (wanted == SteamiRelease::UNKNOWN || board == SteamiRelease::UNKNOWN) {
        return false;
    }
    if (wanted == board) {
        return true;
    }
    return wanted == SteamiRelease::V1AB &&
           (board == SteamiRelease::V1A || board == SteamiRelease::V1B);
}

/// The name of a release in the reasons below.
constexpr const char* steamiReleaseText(SteamiRelease release) {
    return release == SteamiRelease::V1A    ? "V1a"
           : release == SteamiRelease::V1B  ? "V1b"
           : release == SteamiRelease::V1AB ? "V1a or V1b"
           : release == SteamiRelease::V1C  ? "V1c"
                                            : "unknown";
}

/// Why a suite of chips fitted on `wanted` does not run on a board of release `board`, written to
/// `out`; nullptr when it runs.
inline const char* steamiReleaseSkipReason(SteamiRelease wanted, SteamiRelease board, char* out,
                                           size_t size) {
    if (steamiReleaseMatches(wanted, board)) {
        return nullptr;
    }
    if (board == SteamiRelease::UNKNOWN) {
        snprintf(out, size,
                 "needs a STeaMi %s, but the board release is unknown "
                 "(build with -DSTEAMI_BOARD_V1A, -DSTEAMI_BOARD_V1B or -DSTEAMI_BOARD_V1C)",
                 steamiReleaseText(wanted));
    } else if (board == SteamiRelease::V1AB &&
               (wanted == SteamiRelease::V1A || wanted == SteamiRelease::V1B)) {
        snprintf(out, size,
                 "needs a STeaMi %s, this board is a V1a or V1b "
                 "(probing cannot tell them apart: build with -DSTEAMI_BOARD_V1A or "
                 "-DSTEAMI_BOARD_V1B)",
                 steamiReleaseText(wanted));
    } else {
        snprintf(out, size, "needs a STeaMi %s, this board is a %s", steamiReleaseText(wanted),
                 steamiReleaseText(board));
    }
    return out;
}

/// True when the board, detected on the first call, carries the chips of `wanted`.
inline bool boardIsRelease(SteamiRelease wanted) {
    return steamiReleaseMatches(wanted, Steami.release());
}

/// For setUp(): true when the board carries the chips of `wanted`. Otherwise ignores the current
/// test with the reason: Unity leaves setUp() and the test body, then runs tearDown().
inline bool ignoreTestUnlessRelease(SteamiRelease wanted) {
    static char reason[160];
    if (steamiReleaseSkipReason(wanted, Steami.release(), reason, sizeof(reason)) == nullptr) {
        return true;
    }
    TEST_IGNORE_MESSAGE(reason);
    return false;  // only reached when Unity is built without setjmp
}
