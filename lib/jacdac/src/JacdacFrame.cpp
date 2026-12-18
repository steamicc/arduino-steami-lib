// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacFrame.h"

#include <string.h>

#include "SteamiJacdac_const.h"

uint16_t jacdacCrc16(const uint8_t* buf, size_t start, size_t end) {
    uint16_t crc = 0xFFFF;
    for (size_t i = start; i < end; i++) {
        crc ^= static_cast<uint16_t>(buf[i] << 8);
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc & 0x8000) ? static_cast<uint16_t>((crc << 1) ^ 0x1021)
                                 : static_cast<uint16_t>(crc << 1);
        }
    }
    return crc;
}

size_t jacdacPackFrame(uint8_t* out, size_t cap, const uint8_t deviceId[8], uint8_t flags,
                       uint8_t serviceIndex, uint16_t command, const uint8_t* payload,
                       uint8_t len) {
    const size_t packet = 4 + ((len + 3u) & ~3u);
    const size_t total = JACDAC_HEADER_SIZE + packet;
    if (total > cap || packet > JACDAC_MAX_SIZE) {
        return 0;
    }
    memset(out, 0, total);
    out[2] = static_cast<uint8_t>(packet);
    out[3] = flags;
    memcpy(out + 4, deviceId, JACDAC_ID_SIZE);
    uint8_t* p = out + JACDAC_HEADER_SIZE;
    p[0] = len;
    p[1] = serviceIndex;
    p[2] = static_cast<uint8_t>(command & 0xFF);
    p[3] = static_cast<uint8_t>(command >> 8);
    if (len) {
        memcpy(p + 4, payload, len);
    }
    const uint16_t crc = jacdacCrc16(out, 2, total);
    out[0] = static_cast<uint8_t>(crc & 0xFF);
    out[1] = static_cast<uint8_t>(crc >> 8);
    return total;
}

int jacdacFrameEnd(const uint8_t* buf, size_t start, size_t n) {
    if (start + JACDAC_HEADER_SIZE > n) {
        return -1;
    }
    const uint8_t size = buf[start + 2];
    const size_t end = start + JACDAC_HEADER_SIZE + size;
    if (size < JACDAC_MIN_SIZE || end > n) {
        return -1;
    }
    if ((buf[start] | buf[start + 1] << 8) != jacdacCrc16(buf, start + 2, end)) {
        return -1;
    }
    return static_cast<int>(end);
}

bool jacdacNextPacket(const uint8_t* buf, size_t start, size_t end, size_t& pos,
                      JacdacPacket& out) {
    if (pos + 4 > end) {
        return false;
    }
    const uint8_t n = buf[pos];
    out.flags = buf[start + 3];
    out.deviceId = buf + start + 4;
    out.serviceIndex = buf[pos + 1];
    out.command = static_cast<uint16_t>(buf[pos + 2] | buf[pos + 3] << 8);
    out.payload = buf + pos + 4;
    // A packet that claims more bytes than the frame holds is cut to the frame.
    out.len = static_cast<uint8_t>(pos + 4 + n <= end ? n : end - pos - 4);
    pos += (4 + n + 3u) & ~3u;
    return true;
}
