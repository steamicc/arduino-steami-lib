// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// The frame codec of the kit's radio messages: the twin of steami.radio_msg of
// micropython-steami-lib, which defines the format and the tests/vectors/radio_msg.json both
// codecs reproduce byte for byte. No bluetooth here, no Arduino: this file and its .cpp build on
// the host, take no heap and keep no global state.
//
// A message (a text, or a name with an integer, a float or a text) goes over BLE legacy
// advertising, whose 31 bytes hold one AD structure of manufacturer data and nothing else. A
// message of up to 128 bytes is therefore split into numbered frames. The data of a frame,
// without the AD length and type bytes (0xFF), is:
//
//   [0]     MARKER (0x03)
//   [1]     group
//   [2..3]  sender, little-endian
//   [4]     message id
//   [5]     (index << 4) | total, total 1 to 15, index 0 to total - 1
//   [6]     kind: KIND_STRING, KIND_INT, KIND_FLOAT or KIND_TEXT
//   [7..28] a chunk of the body, 22 bytes at most
//
// The body is UTF-8, cut on bytes (a character can straddle two frames) and decoded once the
// message is complete. For the kinds 1 to 3 it is the name, a NUL byte, then the value as text
// (the decimal for an integer, "%g" for a float). An empty body is still one frame.
//
// A received frame is a message only when its manufacturer data are at least HEADER bytes and
// start with MARKER; the others (the state adverts of SteamiRadio) belong to something else.

#include <stddef.h>
#include <stdint.h>

namespace steami_radio_msg {

constexpr uint8_t MARKER = 0x03;
constexpr uint8_t HEADER = 7;       // bytes of header in front of the chunk
constexpr uint8_t CHUNK = 22;       // bytes of body in a frame, at most
constexpr uint8_t FRAME_MAX = 29;   // HEADER + CHUNK: the manufacturer data of a frame
constexpr uint8_t MAX_BODY = 128;   // bytes of body in a message, at most
constexpr uint8_t MAX_FRAMES = 15;  // the most the format counts (index and total take 4 bits)
constexpr uint8_t KIND_STRING = 0;
constexpr uint8_t KIND_INT = 1;
constexpr uint8_t KIND_FLOAT = 2;
constexpr uint8_t KIND_TEXT = 3;
constexpr uint32_t MAX_AGE_MS = 10000;  // a completed message is not given twice for this long

/// Splits a message into frames: frames[i][0..lens[i]) is the manufacturer data of frame i.
/// Returns the number of frames (1 to 6), or 0 when nothing is encoded: kind above KIND_TEXT,
/// len above MAX_BODY, or a null body with a len other than 0. (group, sender and msgid take
/// their whole range by their types, where the MicroPython twin raises on a value out of it.)
uint8_t encode(uint8_t group, uint16_t sender, uint8_t msgid, uint8_t kind, const uint8_t* body,
               size_t len, uint8_t frames[MAX_FRAMES][FRAME_MAX], uint8_t lens[MAX_FRAMES]);

/// The value of a message to write: the integer for KIND_INT, the float for KIND_FLOAT, the text
/// (a NUL-terminated UTF-8 string) for KIND_STRING and KIND_TEXT.
struct Value {
    long long intValue = 0;
    double floatValue = 0.0;
    const char* text = nullptr;

    static Value ofInt(long long v) {
        Value r;
        r.intValue = v;
        return r;
    }
    static Value ofFloat(double v) {
        Value r;
        r.floatValue = v;
        return r;
    }
    static Value ofText(const char* v) {
        Value r;
        r.text = v;
        return r;
    }
};

/// Writes the body of a message into out and its length into len (body_of of MicroPython). The
/// text for KIND_STRING; the name, a NUL and the value as text for the other kinds. Returns false,
/// leaving len at 0, for an unknown kind, a null name (kinds 1 to 3) or text (kinds 0 and 3), a
/// name or text that is not valid UTF-8, or a body above MAX_BODY bytes. The name is a C string,
/// so it cannot hold the NUL that MicroPython refuses. Floats are written like Python's "%g"
/// (see formatG), integers in decimal.
bool bodyOf(uint8_t kind, const char* name, const Value& value, uint8_t out[MAX_BODY], size_t& len);

/// What parseBody reads from a body. name and text point into the body given, which must outlive
/// them; name is NUL-terminated there (nullptr for KIND_STRING), text is not (use textLen).
/// intValue is set for KIND_INT, floatValue for KIND_FLOAT; text and textLen are set for
/// KIND_STRING and KIND_TEXT.
struct ParsedBody {
    const char* name = nullptr;
    size_t nameLen = 0;
    long long intValue = 0;
    double floatValue = 0.0;
    const uint8_t* text = nullptr;
    size_t textLen = 0;
};

/// Reads a body received from the air (parse_body of MicroPython). Returns false, never crashes,
/// for a malformed one: an unknown kind, more than MAX_BODY bytes, no NUL after the name (kinds
/// 1 to 3), a name or text that is not valid UTF-8, an integer that is not a decimal number that
/// fits in a long long (a sign and digits: not the spaces and the underscores Python's int() also
/// takes), a float that is not a number (like Python's float(), without them either). A KIND_STRING
/// text may hold NULs.
bool parseBody(uint8_t kind, const uint8_t* body, size_t len, ParsedBody& out);

/// Writes v like Python's "%g" % v (6 significant digits, no trailing zeros, 1e+06, 1e-05,
/// nan, inf) into out, cut to size - 1, and returns the length. Written here instead of
/// snprintf: the newlib-nano of the board prints no float unless the sketch asks for it. Differs
/// from printf only for a decimal tie typed in the source, such as 0.1234565, whose 7th digit
/// is a 5 that the binary value puts a hair above or below the tie.
size_t formatG(double v, char* out, size_t size);

/// A message put back together.
struct Message {
    uint8_t group;
    uint16_t sender;
    uint8_t msgid;
    uint8_t kind;
    uint8_t body[MAX_BODY];
    size_t len;
};

/// Puts frames back together, whatever their order, sender by sender, with no heap: its tables
/// are in the object, with fixed capacities. A message is told by (sender, msgid). Once complete
/// it is not given again for MAX_AGE_MS (a sender repeats its frames), and one left incomplete
/// is forgotten after MAX_AGE_MS. The ages are unsigned differences of the times given, so the
/// wrap of millis() at 2^32 is harmless (a gap of more than 2^31 ms between two calls is not).
///
/// Capacities: OPEN_MESSAGES messages being put together at once, DONE_MESSAGES completed ones
/// remembered for the duplicates; when a table is full the oldest entry makes room. A frame of a
/// message of more than 6 frames (more than MAX_BODY bytes) is ignored, as is a chunk of more
/// than CHUNK bytes. Where MicroPython would put back a message of up to 330 bytes, this one
/// gives none above MAX_BODY. The tables take about 800 bytes of RAM.
class Reassembler {
   public:
    static constexpr size_t OPEN_MESSAGES = 4;
    static constexpr size_t DONE_MESSAGES = 16;
    static constexpr uint8_t BODY_FRAMES = (MAX_BODY + CHUNK - 1) / CHUNK;  // 6

    explicit Reassembler(uint32_t maxAgeMs = MAX_AGE_MS) : _maxAge(maxAgeMs) {}

    /// Takes the manufacturer data of a frame heard at nowMs (millis()). Returns true and fills
    /// out when it completes a message not given before; false for anything else, including a
    /// frame that is not one of the kit's (see the top of this file) or is inconsistent.
    bool feed(const uint8_t* data, size_t len, uint32_t nowMs, Message& out);

    /// Forgets everything: the messages being put together and the completed ones.
    void reset();

   private:
    struct Open {
        bool used;
        uint32_t start;
        uint16_t sender;
        uint8_t msgid;
        uint8_t group;
        uint8_t kind;
        uint8_t total;
        uint8_t count;
        uint8_t have;  // bit i: the frame i came
        uint8_t lens[BODY_FRAMES];
        uint8_t chunks[BODY_FRAMES][CHUNK];
    };
    struct Done {
        bool used;
        uint32_t at;
        uint16_t sender;
        uint8_t msgid;
    };

    uint32_t _maxAge;
    Open _open[OPEN_MESSAGES] = {};
    Done _done[DONE_MESSAGES] = {};
};

}  // namespace steami_radio_msg
