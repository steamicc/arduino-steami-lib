// SPDX-License-Identifier: GPL-3.0-or-later
// The Jacdac drivers against the Jacdac catalogue, twin of test_jacdac_catalogue_mock.py
// (micropython-steami-lib).
//
// The drivers copy by hand what the catalogue of https://github.com/microsoft/jacdac states: the
// class of each service, the addresses of its registers, commands and events, the format of their
// bytes, and the product identifiers of the modules. Here a fake module is built from the
// catalogue alone (jacdac_catalogue.h): the services of the product, a register found by its name
// and filled as its format says. The class of the library must then give the value. A driver with
// a wrong class, address, size, sign or scale reads nothing, or another value.
//
// Where the library differs from the catalogue on purpose (percent, centimetres, the axes of the
// accelerometer), the difference is written in the test that needs it, with its reason.

#include <math.h>
#include <string.h>
#include <unity.h>

#include <functional>
#include <set>
#include <string>
#include <vector>

#include "JacdacAccelerometer.h"
#include "JacdacButtons.h"
#include "JacdacEnvSensor.h"
#include "JacdacHaptic.h"
#include "JacdacLightSensor.h"
#include "JacdacLineSensor.h"
#include "JacdacMagnetSensor.h"
#include "JacdacMoistureSensor.h"
#include "JacdacPhSensor.h"
#include "JacdacPowerModule.h"
#include "JacdacRelay.h"
#include "JacdacRgbRing.h"
#include "JacdacRgbStrip.h"
#include "JacdacServo.h"
#include "JacdacSlider.h"
#include "JacdacSolarSensor.h"
#include "JacdacSonarSensor.h"
#include "JacdacUltrasonicSensor.h"
#include "jacdac_catalogue.h"
#include "jacdac_test_bus.h"

using jacdac_catalogue::Device;
using jacdac_catalogue::Packet;

// Product identifiers of the catalogue.
constexpr uint32_t KEYCAP_BUTTON = 926152985;
constexpr uint32_t TOUCH_SENSOR = 1064434129;
constexpr uint32_t ROTARY_BUTTON = 984959466;
constexpr uint32_t DIAL_BUTTON = 932148851;
constexpr uint32_t SLIDER = 1054684252;
constexpr uint32_t LIGHT_SENSOR = 973683863;
constexpr uint32_t LIGHT_SENSOR_2 = 1017391393;
constexpr uint32_t SOLAR_SENSOR = 1005257879;
constexpr uint32_t MAGNET_SENSOR = 881631743;
constexpr uint32_t MAGNET_SENSOR_2 = 1018441315;
constexpr uint32_t RGB_RING = 924243657;
constexpr uint32_t JM_RGB_RING = 946180442;
constexpr uint32_t LED_LIGHTS = 1054009247;
constexpr uint32_t RGB_STRIP = 1033734884;
constexpr uint32_t ACCELEROMETER = 1031216668;
constexpr uint32_t ENV_SENSOR = 998683858;
constexpr uint32_t HAPTIC = 837852806;
constexpr uint32_t POWER = 1015787249;
constexpr uint32_t RELAY = 830413461;
constexpr uint32_t SERVO = 918447378;
constexpr uint32_t ULTRASONIC_SENSOR = 983895657;
constexpr uint32_t SONAR_SENSOR = 926591985;
constexpr uint32_t MOISTURE_SENSOR = 870361737;
constexpr uint32_t PH_SENSOR = 931094303;
constexpr uint32_t LINE_SENSOR = 1000568338;
constexpr uint32_t BREAKOUT_BOARD = 943529908;
constexpr uint32_t BREAKOUT_BOARD_2 = 873600795;

// The name printDevices() gives, when it is not the one of the catalogue.
struct OtherName {
    uint32_t product;
    const char* name;
};
const OtherName OTHER_NAMES[] = {
    {HAPTIC, "Haptic"},                  // "Haptic Output" in the catalogue: the name of the class
    {JM_RGB_RING, "RGB Ring"},           // the Microsoft Research ring, shown as the one of the kit
    {BREAKOUT_BOARD, "Breakout Board"},  // "Breakout Board + Relay + Pump" in the catalogue
    {BREAKOUT_BOARD_2, "Breakout Board"},
};

// The register the library writes to wake the sensors of the KittenBot kit B: "intensity" in the
// Jacdac system registers, which the catalogue does not give to their services.
constexpr uint16_t WAKE_REGISTER = 0x001;

static std::set<uint32_t>& driven() {
    static std::set<uint32_t> products;
    return products;
}

// --- Reading the catalogue ---

static bool isRegister(const Packet& p) {
    return strcmp(p.kind, "ro") == 0 || strcmp(p.kind, "rw") == 0 || strcmp(p.kind, "const") == 0;
}

static uint32_t classOf(const char* service) {
    for (const auto& s : jacdac_catalogue::SERVICES) {
        if (strcmp(s.shortId, service) == 0) {
            return s.classIdentifier;
        }
    }
    TEST_FAIL_MESSAGE(service);
    return 0;
}

/// The packet `name` of a service: a register ("reg"), or of the kind given.
static const Packet& packet(const char* service, const char* kind, const char* name) {
    const uint32_t cls = classOf(service);
    for (const Packet& p : jacdac_catalogue::PACKETS) {
        const bool wanted = strcmp(kind, "reg") == 0 ? isRegister(p) : strcmp(p.kind, kind) == 0;
        if (p.service == cls && wanted && strcmp(p.name, name) == 0) {
            return p;
        }
    }
    TEST_FAIL_MESSAGE((std::string(service) + " has no " + kind + " " + name).c_str());
    return jacdac_catalogue::PACKETS[0];
}

static const Device& device(uint32_t product) {
    for (const Device& d : jacdac_catalogue::DEVICES) {
        if (d.product == product) {
            return d;
        }
    }
    TEST_FAIL_MESSAGE("product not in the catalogue");
    return jacdac_catalogue::DEVICES[0];
}

struct Field {
    bool isSigned;
    uint8_t size;   // bytes
    uint8_t shift;  // fractional bits
};

/// The fields of a pack format made of numbers only ("u0.16", "i12.20 i12.20 i12.20"); the
/// fields after "r:" repeat. Fails on another format.
static std::vector<Field> fieldsOf(const char* format) {
    std::vector<Field> fields;
    std::string text(format);
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find(' ', at);
        end = end == std::string::npos ? text.size() : end;
        const std::string token = text.substr(at, end - at);
        at = end + 1;
        if (token == "r:") {
            continue;
        }
        unsigned whole = 0;
        unsigned fraction = 0;
        char sign = 0;
        // NOLINTNEXTLINE(bugprone-unchecked-string-to-number-conversion): sizes of the catalogue
        const int read = sscanf(token.c_str(), "%c%u.%u", &sign, &whole, &fraction);
        TEST_ASSERT_TRUE_MESSAGE(read >= 2 && (sign == 'u' || sign == 'i'), format);
        fields.push_back({sign == 'i', static_cast<uint8_t>((whole + fraction) / 8),
                          static_cast<uint8_t>(fraction)});
    }
    return fields;
}

static size_t sizeOf(const std::vector<Field>& fields) {
    size_t size = 0;
    for (const Field& f : fields) {
        size += f.size;
    }
    return size;
}

/// A few raw values for each field: the ends, the middle, and small ones that differ.
static std::vector<std::vector<int64_t>> samples(const std::vector<Field>& fields) {
    std::vector<std::vector<int64_t>> rows(4);
    for (size_t i = 0; i < fields.size(); i++) {
        const int bits = 8 * fields[i].size;
        const int64_t n = static_cast<int64_t>(i);
        if (fields[i].isSigned) {
            const int64_t top = (int64_t{1} << (bits - 1)) - 1;
            rows[0].push_back(top);
            rows[1].push_back(-top - 1);
            rows[2].push_back(3 * (n + 1));
            rows[3].push_back(-5 * (n + 2));
        } else {
            rows[0].push_back((int64_t{1} << bits) - 1);
            rows[1].push_back(int64_t{1} << (bits - 1));
            rows[2].push_back(n + 1);
            rows[3].push_back(0);
        }
    }
    return rows;
}

static Bytes encode(const std::vector<Field>& fields, const std::vector<int64_t>& raws) {
    Bytes out;
    for (size_t i = 0; i < fields.size(); i++) {
        for (uint8_t b = 0; b < fields[i].size; b++) {
            out.push_back(static_cast<uint8_t>(static_cast<uint64_t>(raws[i]) >> (8 * b)));
        }
    }
    return out;
}

/// The values of a payload, as its format says.
static std::vector<double> decode(const std::vector<Field>& fields, const Bytes& payload) {
    std::vector<double> values;
    size_t at = 0;
    for (const Field& f : fields) {
        uint64_t raw = 0;
        for (uint8_t b = 0; b < f.size; b++) {
            raw |= static_cast<uint64_t>(payload[at++]) << (8 * b);
        }
        int64_t value = static_cast<int64_t>(raw);
        if (f.isSigned && f.size < 8 && (raw >> (8 * f.size - 1)) != 0) {
            value -= int64_t{1} << (8 * f.size);
        }
        values.push_back(static_cast<double>(value) / static_cast<double>(int64_t{1} << f.shift));
    }
    return values;
}

static std::vector<double> valuesOf(const std::vector<Field>& fields,
                                    const std::vector<int64_t>& raws) {
    return decode(fields, encode(fields, raws));
}

// --- A module of the catalogue on the bus ---

/// A fake module with the services the catalogue gives to a product, on a fresh bus. A Power
/// module stands next to it: some modules need more current than the board gives.
struct Bench {
    FakeJacdacLine line;
    const Device& described;
    FakeJacdacDevice fake;
    FakeJacdacDevice power{"118bb46cb0c1ab67", {classOf("power")}};

    /// `services`: those of the module when they are not the ones of the catalogue.
    explicit Bench(uint32_t product, std::vector<uint32_t> services = {})
        : described(device(product)),
          fake("c0a4dacde50f2392",
               services.empty() ? std::vector<uint32_t>(described.services,
                                                        described.services + described.serviceCount)
                                : services) {
        driven().insert(product);
        fake.product(product);
        jacdacFresh(line);
    }

    void plug() {
        if (described.product != POWER) {
            line.plug(power);
        }
        line.plug(fake);
    }

    /// The index of the `nth` service of this class on the module (0: the first).
    uint8_t index(const char* service, int nth = 0) const {
        const uint32_t cls = classOf(service);
        for (size_t i = 0; i < fake.services.size(); i++) {
            if (fake.services[i] == cls && nth-- == 0) {
                return static_cast<uint8_t>(i + 1);
            }
        }
        TEST_FAIL_MESSAGE((std::string(described.name) + " has no service " + service).c_str());
        return 0;
    }

    /// Fills a register found by its name.
    void fill(const char* service, const char* name, const Bytes& value, int nth = 0) {
        fake.reg(packet(service, "reg", name).identifier, value, index(service, nth));
    }

    /// What was last written to a register that can be written, found by its name.
    Bytes written(const char* service, const char* name, int nth = 0) const {
        const uint16_t reg = packet(service, "rw", name).identifier;
        const uint8_t at = index(service, nth);
        for (auto w = fake.writes.rbegin(); w != fake.writes.rend(); ++w) {
            if (std::get<0>(*w) == at && std::get<1>(*w) == reg) {
                return std::get<2>(*w);
            }
        }
        TEST_FAIL_MESSAGE((std::string(name) + " was not written").c_str());
        return {};
    }

    /// The payload of the last command of this name.
    Bytes commanded(const char* service, const char* name) const {
        const uint16_t command = packet(service, "command", name).identifier;
        const uint8_t at = index(service);
        for (auto c = fake.commands.rbegin(); c != fake.commands.rend(); ++c) {
            if (std::get<0>(*c) == at && std::get<1>(*c) == command) {
                return std::get<2>(*c);
            }
        }
        TEST_FAIL_MESSAGE((std::string(name) + " was not sent").c_str());
        return {};
    }

    void emit(const char* service, const char* event, const Bytes& payload = {}) {
        line.emit(fake, index(service),
                  static_cast<uint8_t>(packet(service, "event", event).identifier), payload);
    }
};

using Values = std::vector<double>;

/// A register of a product, filled as the catalogue says, is read by `read` as `expected` tells
/// from the values of the catalogue. A reply one byte too short is `nothing` (NAN by default).
/// The library counts a full scale as 65535 (or 32767), the catalogue as 65536 (or 32768): 100 %
/// can be reached. Hence the tolerance.
static void checkReading(uint32_t product, const char* service, const char* name,
                         const std::function<double()>& read,
                         const std::function<double(const Values&)>& expected, int nth = 0,
                         double nothing = NAN) {
    const Packet& p = packet(service, "reg", name);
    const std::vector<Field> fields = fieldsOf(p.format);
    const std::string what =
        std::string(device(product).name) + ": " + name + " (" + p.format + ")";
    for (const auto& raws : samples(fields)) {
        Bench bench(product);
        bench.fill(service, name, encode(fields, raws), nth);
        bench.plug();
        const double want = expected(valuesOf(fields, raws));
        const double got = read();
        TEST_ASSERT_FLOAT_WITHIN_MESSAGE(static_cast<float>(fabs(want) * 1e-4 + 1e-6),
                                         static_cast<float>(want), static_cast<float>(got),
                                         what.c_str());
    }
    Bench bench(product);
    bench.fill(service, name, Bytes(sizeOf(fields) - 1, 0xFF), nth);
    bench.plug();
    const double got = read();
    if (isnan(nothing)) {
        TEST_ASSERT_TRUE_MESSAGE(isnan(got), (what + ": a short reply is read").c_str());
    } else {
        TEST_ASSERT_EQUAL_FLOAT_MESSAGE(static_cast<float>(nothing), static_cast<float>(got),
                                        (what + ": a short reply is read").c_str());
    }
}

static double asIs(const Values& v) {
    return v[0];
}

/// Percent, not a ratio; centimetres, not metres.
static double times100(const Values& v) {
    return v[0] * 100;
}

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

// --- The readings ---

static void test_slider() {
    checkReading(
        SLIDER, "potentiometer", "position", [] { return JacdacSlider().position(); }, times100);
}

static void test_light_sensors() {
    for (uint32_t product : {LIGHT_SENSOR, LIGHT_SENSOR_2}) {
        checkReading(
            product, "lightlevel", "light_level", [] { return JacdacLightSensor().lightLevel(); },
            times100);
    }
    checkReading(
        SOLAR_SENSOR, "lightlevel", "light_level", [] { return JacdacSolarSensor().lightLevel(); },
        times100);
}

static void test_magnet_sensors() {
    for (uint32_t product : {MAGNET_SENSOR, MAGNET_SENSOR_2}) {
        // Percent, and no sign: the pole of the magnet is not told.
        checkReading(
            product, "magneticfieldlevel", "strength",
            [] { return JacdacMagnetSensor().strength(); },
            [](const Values& v) { return fabs(v[0]) * 100; });
    }
}

static void test_buttons() {
    // Held from half the pressure.
    const auto held = [](const Values& v) { return v[0] >= 0.5 ? 1.0 : 0.0; };
    for (uint32_t product : {KEYCAP_BUTTON, TOUCH_SENSOR}) {
        checkReading(
            product, "button", "pressure",
            [] { return JacdacKeycapButton().isPressed() ? 1.0 : 0.0; }, held, 0, 0);
    }
    for (uint32_t product : {ROTARY_BUTTON, DIAL_BUTTON}) {
        checkReading(
            product, "button", "pressure",
            [] { return JacdacRotaryButton().isPressed() ? 1.0 : 0.0; }, held, 0, 0);
        checkReading(
            product, "rotaryencoder", "position", [] { return JacdacRotaryButton().position(); },
            asIs);
    }
}

static void test_env_sensor() {
    checkReading(
        ENV_SENSOR, "temperature", "temperature", [] { return JacdacEnvSensor().temperature(); },
        asIs);
    checkReading(
        ENV_SENSOR, "humidity", "humidity", [] { return JacdacEnvSensor().humidity(); }, asIs);
}

static void test_distance_sensors() {
    checkReading(
        ULTRASONIC_SENSOR, "distance", "distance",
        [] { return JacdacUltrasonicSensor().distance(); }, times100);
    checkReading(
        SONAR_SENSOR, "distance", "distance", [] { return JacdacSonarSensor().distance(); },
        times100);
}

static void test_moisture_sensor() {
    checkReading(
        MOISTURE_SENSOR, "soilmoisture", "moisture",
        [] { return JacdacMoistureSensor().moisture(); }, times100);
}

static void test_ph_sensor() {
    checkReading(PH_SENSOR, "acidity", "acidity", [] { return JacdacPhSensor().ph(); }, asIs);
}

static void test_line_sensor() {
    checkReading(
        LINE_SENSOR, "reflectedlight", "brightness", [] { return JacdacLineSensor().read().spot1; },
        times100, 0);
    checkReading(
        LINE_SENSOR, "reflectedlight", "brightness", [] { return JacdacLineSensor().read().spot2; },
        times100, 1);
    checkReading(
        LINE_SENSOR, "reflectedlight", "brightness", [] { return JacdacLineSensor().read().spot3; },
        times100, 2);
}

static void test_accelerometer_forces() {
    // The chip is turned on the KittenBot module: the axes of a module held with its text
    // readable are (-y, x, -z) of the catalogue.
    checkReading(
        ACCELEROMETER, "accelerometer", "forces", [] { return JacdacAccelerometer().read().x; },
        [](const Values& v) { return -v[1]; });
    checkReading(
        ACCELEROMETER, "accelerometer", "forces", [] { return JacdacAccelerometer().read().y; },
        [](const Values& v) { return v[0]; });
    checkReading(
        ACCELEROMETER, "accelerometer", "forces", [] { return JacdacAccelerometer().read().z; },
        [](const Values& v) { return -v[2]; });
}

static void test_relay_state() {
    checkReading(
        RELAY, "relay", "active", [] { return JacdacRelay().isOn() ? 1.0 : 0.0; },
        [](const Values& v) { return v[0] != 0 ? 1.0 : 0.0; }, 0, 0);
}

static void test_power_status_names() {
    const Packet& p = packet("power", "reg", "power_status");
    TEST_ASSERT_EQUAL_STRING("u8", p.format);
    int members = 0;
    for (const auto& member : jacdac_catalogue::ENUM_MEMBERS) {
        if (member.service != p.service || strcmp(member.type, p.type) != 0) {
            continue;
        }
        members++;
        std::string upper(member.name);
        for (char& c : upper) {
            c = static_cast<char>(toupper(c));
        }
        Bench bench(POWER);
        bench.fill("power", "power_status", {static_cast<uint8_t>(member.value)});
        bench.plug();
        TEST_ASSERT_EQUAL_STRING(upper.c_str(), JacdacPowerModule().status().c_str());
    }
    TEST_ASSERT_EQUAL_INT(4, members);
}

// --- What is written ---

static void test_pixel_counts_and_safe_defaults() {
    // The Microsoft Research ring: the catalogue describes it with the service of a strip, the
    // one of the bench was driven as a ring ("led"), and printDevices() names it so (design of
    // 2026-12-15 in micropython-steami-lib). To be confirmed on the module.
    const Device& jm = device(JM_RGB_RING);
    TEST_ASSERT_EQUAL_UINT(1, jm.serviceCount);
    TEST_ASSERT_EQUAL_HEX32_MESSAGE(classOf("ledstrip"), jm.services[0],
                                    "JM RGB-Ring: no difference any more");
    for (uint32_t product : {RGB_RING, JM_RGB_RING, LED_LIGHTS}) {
        Bench bench(product, product == JM_RGB_RING ? std::vector<uint32_t>{classOf("led")}
                                                    : std::vector<uint32_t>{});
        TEST_ASSERT_EQUAL_STRING("u16", packet("led", "reg", "num_pixels").format);
        bench.fill("led", "num_pixels", {8, 0});
        bench.plug();
        JacdacRgbRing ring;
        TEST_ASSERT_EQUAL_INT(8, ring.numPixels());
        ring.fill(1, 2, 3);
        // brightness, u0.8: about 10 %; max_power, u16 mA: the budget of the connector.
        const Bytes brightness = bench.written("led", "brightness");
        TEST_ASSERT_EQUAL_UINT(sizeOf(fieldsOf(packet("led", "rw", "brightness").format)),
                               brightness.size());
        TEST_ASSERT_EQUAL_UINT8(JACDAC_RING_BRIGHTNESS, brightness[0]);
        const std::vector<Field> power = fieldsOf(packet("led", "rw", "max_power").format);
        const Bytes cap = bench.written("led", "max_power");
        TEST_ASSERT_EQUAL_UINT(sizeOf(power), cap.size());
        TEST_ASSERT_EQUAL_FLOAT(JACDAC_LED_BUDGET_MA, static_cast<float>(decode(power, cap)[0]));
        TEST_ASSERT_EQUAL_STRING("b", packet("led", "rw", "pixels").format);  // three bytes each
        TEST_ASSERT_EQUAL_UINT(3 * 8, bench.written("led", "pixels").size());
    }
}

static void test_strip() {
    TEST_ASSERT_EQUAL_STRING("u16", packet("ledstrip", "rw", "num_pixels").format);
    {
        Bench bench(RGB_STRIP);
        bench.fill("ledstrip", "num_pixels", {3, 0});
        bench.plug();
        JacdacRgbStrip strip;
        TEST_ASSERT_EQUAL_INT(3, strip.numPixels());
        strip.fill(1, 2, 3);
        TEST_ASSERT_EQUAL_UINT8(JACDAC_RING_BRIGHTNESS, bench.written("ledstrip", "brightness")[0]);
        const std::vector<Field> power = fieldsOf(packet("ledstrip", "rw", "max_power").format);
        TEST_ASSERT_EQUAL_FLOAT(
            JACDAC_LED_BUDGET_MA,
            static_cast<float>(decode(power, bench.written("ledstrip", "max_power"))[0]));
        // The pixels go in a small light program: the command "run", not a register.
        TEST_ASSERT_EQUAL_STRING("b", packet("ledstrip", "command", "run").format);
        TEST_ASSERT_TRUE(bench.commanded("ledstrip", "run").size() > 3 * 3);
    }
    {
        // A strip is driven in one frame: 75 pixels at most.
        Bench bench(RGB_STRIP);
        bench.fill("ledstrip", "num_pixels", {200, 0});
        bench.plug();
        TEST_ASSERT_EQUAL_INT(JACDAC_STRIP_MAX_PIXELS, JacdacRgbStrip().numPixels());
    }
    {
        Bench bench(RGB_STRIP);
        bench.fill("ledstrip", "num_pixels", {3, 0});
        bench.plug();
        TEST_ASSERT_EQUAL_INT(5, JacdacRgbStrip(0, 5).numPixels());  // the length asked is written
        const Bytes length = bench.written("ledstrip", "num_pixels");
        TEST_ASSERT_EQUAL_UINT(2, length.size());
        TEST_ASSERT_EQUAL_UINT8(5, length[0]);
    }
}

static void test_servo() {
    Bench bench(SERVO);
    bench.plug();
    JacdacServo servo;
    servo.setAngle(-90);
    const std::vector<Field> angle = fieldsOf(packet("servo", "rw", "angle").format);  // degrees
    const Bytes written = bench.written("servo", "angle");
    TEST_ASSERT_EQUAL_UINT(sizeOf(angle), written.size());
    TEST_ASSERT_EQUAL_FLOAT(-90, static_cast<float>(decode(angle, written)[0]));
    const Bytes enabled = bench.written("servo", "enabled");
    TEST_ASSERT_EQUAL_UINT(sizeOf(fieldsOf(packet("servo", "rw", "enabled").format)),
                           enabled.size());
    TEST_ASSERT_EQUAL_UINT8(1, enabled[0]);
}

static void test_relay_orders() {
    Bench bench(RELAY);
    bench.plug();
    JacdacRelay relay;
    relay.on();
    Bytes active = bench.written("relay", "active");
    TEST_ASSERT_EQUAL_UINT(sizeOf(fieldsOf(packet("relay", "rw", "active").format)), active.size());
    TEST_ASSERT_EQUAL_UINT8(1, active[0]);
    relay.off();
    TEST_ASSERT_EQUAL_UINT8(0, bench.written("relay", "active")[0]);
}

/// The catalogue gives one servo and one relay; the real board has three servos before the relay.
static void test_breakout_board() {
    for (uint32_t product : {BREAKOUT_BOARD, BREAKOUT_BOARD_2}) {
        Bench bench(product);
        bench.plug();
        JacdacServo().setAngle(90);
        const std::vector<Field> angle = fieldsOf(packet("servo", "rw", "angle").format);
        TEST_ASSERT_EQUAL_FLOAT(
            90, static_cast<float>(decode(angle, bench.written("servo", "angle"))[0]));
        JacdacRelay().on();
        TEST_ASSERT_EQUAL_UINT8(1, bench.written("relay", "active")[0]);
    }
}

static void test_haptic() {
    Bench bench(HAPTIC);
    bench.plug();
    JacdacHaptic().vibrate(80, 50);
    // Steps of (duration in units of 8 ms, intensity as a ratio).
    const Packet& p = packet("vibrationmotor", "command", "vibrate");
    TEST_ASSERT_EQUAL_STRING("r: u8 u0.8", p.format);
    const Bytes sent = bench.commanded("vibrationmotor", "vibrate");
    const std::vector<Field> step = fieldsOf(p.format);
    TEST_ASSERT_EQUAL_UINT(sizeOf(step), sent.size());
    const Values values = decode(step, sent);
    TEST_ASSERT_EQUAL_FLOAT(80.0f / 8, static_cast<float>(values[0]));
    TEST_ASSERT_FLOAT_WITHIN(0.005f, 0.5f, static_cast<float>(values[1]));
}

static void test_sleeping_sensors_are_woken_by_a_register_of_no_service() {
    struct Sensor {
        uint32_t product;
        const char* service;
        std::function<void()> use;
    };
    const Sensor sensors[] = {
        {ENV_SENSOR, "temperature", [] { JacdacEnvSensor().temperature(); }},
        {ENV_SENSOR, "humidity", [] { JacdacEnvSensor().humidity(); }},
        {ACCELEROMETER, "accelerometer", [] { JacdacAccelerometer().read(); }},
        {ULTRASONIC_SENSOR, "distance", [] { JacdacUltrasonicSensor().distance(); }},
        {SONAR_SENSOR, "distance", [] { JacdacSonarSensor().distance(); }},
        {SOLAR_SENSOR, "lightlevel", [] { JacdacSolarSensor().lightLevel(); }},
        {MOISTURE_SENSOR, "soilmoisture", [] { JacdacMoistureSensor().moisture(); }},
        {PH_SENSOR, "acidity", [] { JacdacPhSensor().ph(); }},
        {LINE_SENSOR, "reflectedlight", [] { JacdacLineSensor().read(); }},
    };
    for (const Sensor& s : sensors) {
        Bench bench(s.product);
        bench.plug();
        s.use();
        const uint8_t at = bench.index(s.service);
        bool woken = false;
        for (const auto& w : bench.fake.writes) {
            woken = woken || (std::get<0>(w) == at && std::get<1>(w) == WAKE_REGISTER);
        }
        TEST_ASSERT_TRUE_MESSAGE(woken, s.service);
        // The status asked next is a register of every service.
        TEST_ASSERT_EQUAL_HEX16(0x103, packet(s.service, "reg", "status_code").identifier);
        const uint32_t cls = classOf(s.service);
        for (const Packet& p : jacdac_catalogue::PACKETS) {
            TEST_ASSERT_FALSE_MESSAGE(
                p.service == cls && isRegister(p) && p.identifier == WAKE_REGISTER,
                "the catalogue now gives register 0x001 to this service: no difference any more");
        }
    }
}

// --- The events ---

static void test_button_events() {
    for (uint32_t product : {KEYCAP_BUTTON, TOUCH_SENSOR}) {
        Bench bench(product);
        bench.plug();
        JacdacKeycapButton button;
        TEST_ASSERT_FALSE(button.wasPressed());
        bench.emit("button", "down");
        TEST_ASSERT_TRUE(button.wasPressed());
        TEST_ASSERT_FALSE(button.wasReleased());
        bench.emit("button", "up", {0, 0, 0, 0});
        TEST_ASSERT_TRUE(button.wasReleased());
    }
    for (uint32_t product : {ROTARY_BUTTON, DIAL_BUTTON}) {
        Bench bench(product);
        bench.plug();
        JacdacRotaryButton button;
        TEST_ASSERT_FALSE(button.wasPressed());
        bench.emit("button", "down");
        TEST_ASSERT_TRUE(button.wasPressed());
        bench.emit("button", "up", {0, 0, 0, 0});
        TEST_ASSERT_TRUE(button.wasReleased());
    }
}

static void test_magnet_events() {
    Bench bench(MAGNET_SENSOR);
    bench.plug();
    JacdacMagnetSensor magnet;
    TEST_ASSERT_FALSE(magnet.wasDetected());
    bench.emit("magneticfieldlevel", "active");
    TEST_ASSERT_TRUE(magnet.isDetected());
    TEST_ASSERT_TRUE(magnet.wasDetected());
    bench.emit("magneticfieldlevel", "inactive");
    TEST_ASSERT_FALSE(magnet.isDetected());
}

static void test_power_overload_event() {
    uint8_t overload = 0xFF;
    for (const auto& member : jacdac_catalogue::ENUM_MEMBERS) {
        if (member.service == classOf("power") && strcmp(member.name, "Overload") == 0) {
            overload = static_cast<uint8_t>(member.value);
        }
    }
    Bench bench(POWER);
    bench.fill("power", "power_status", {1});
    bench.plug();
    JacdacPowerModule power;
    TEST_ASSERT_FALSE(power.wasOverloaded());
    bench.emit("power", "power_status_changed", {overload});
    TEST_ASSERT_TRUE(power.wasOverloaded());
}

static void test_accelerometer_gestures() {
    // The chip is turned a quarter turn and upside down on the KittenBot module: the gesture a
    // student makes is not the one the catalogue names for the first six.
    struct Told {
        const char* event;
        JacdacGesture gesture;
    };
    const Told told[] = {
        {"tilt_up", JacdacGesture::TILT_LEFT},   {"tilt_down", JacdacGesture::TILT_RIGHT},
        {"tilt_left", JacdacGesture::TILT_DOWN}, {"tilt_right", JacdacGesture::TILT_UP},
        {"face_up", JacdacGesture::FACE_DOWN},   {"face_down", JacdacGesture::FACE_UP},
        {"freefall", JacdacGesture::FREEFALL},   {"shake", JacdacGesture::SHAKE},
        {"force_2g", JacdacGesture::FORCE_2G},   {"force_3g", JacdacGesture::FORCE_3G},
        {"force_6g", JacdacGesture::FORCE_6G},   {"force_8g", JacdacGesture::FORCE_8G},
    };
    int events = 0;
    for (const Packet& p : jacdac_catalogue::PACKETS) {
        events += p.service == classOf("accelerometer") && strcmp(p.kind, "event") == 0 &&
                  strcmp(p.name, "status_code_changed") != 0;
    }
    TEST_ASSERT_EQUAL_INT(sizeof(told) / sizeof(told[0]), events);  // every gesture is there
    for (const Told& t : told) {
        Bench bench(ACCELEROMETER);
        bench.fill("accelerometer", "forces", Bytes{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10, 0});
        bench.plug();
        JacdacAccelerometer accelerometer;
        accelerometer.read();
        bench.emit("accelerometer", t.event);
        TEST_ASSERT_TRUE_MESSAGE(accelerometer.wasGesture(t.gesture), t.event);
        for (const Told& other : told) {
            TEST_ASSERT_FALSE_MESSAGE(accelerometer.wasGesture(other.gesture), t.event);
        }
    }
}

// --- The products ---

static void test_devices_are_named_as_in_the_catalogue() {
    TEST_ASSERT_EQUAL_HEX16(JACDAC_REG_PRODUCT,
                            packet("control", "reg", "product_identifier").identifier);
    TEST_ASSERT_EQUAL_HEX16(JACDAC_IDENTIFY, packet("control", "command", "identify").identifier);
    TEST_ASSERT_EQUAL_HEX16(JACDAC_ANNOUNCE, packet("control", "command", "services").identifier);
    for (const Device& d : jacdac_catalogue::DEVICES) {
        const char* name = d.name;
        for (const OtherName& other : OTHER_NAMES) {
            if (other.product == d.product) {
                TEST_ASSERT_TRUE_MESSAGE(strcmp(other.name, d.name) != 0,
                                         "OTHER_NAMES: no difference any more");
                name = other.name;
            }
        }
        FakeJacdacLine line;
        jacdacFresh(line);
        // Its own id: the bus remembers the product of a device it has already asked.
        char id[17];
        snprintf(id, sizeof(id), "c0a4dacd%08lx", static_cast<unsigned long>(d.product));
        FakeJacdacDevice fake(id, std::vector<uint32_t>(d.services, d.services + d.serviceCount));
        fake.product(d.product);
        line.plug(fake);
        StringPrint out;
        TEST_ASSERT_EQUAL_UINT(1, Jacdac.printDevices(out));
        TEST_ASSERT_EQUAL_STRING((std::string(id) + " " + name + "\n").c_str(), out.text.c_str());
    }
}

/// Last: every product of the catalogue excerpt was driven by a class in a test above.
static void test_every_product_is_driven() {
    for (const Device& d : jacdac_catalogue::DEVICES) {
        TEST_ASSERT_TRUE_MESSAGE(driven().count(d.product) == 1, d.name);
    }
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_slider);
    RUN_TEST(test_light_sensors);
    RUN_TEST(test_magnet_sensors);
    RUN_TEST(test_buttons);
    RUN_TEST(test_env_sensor);
    RUN_TEST(test_distance_sensors);
    RUN_TEST(test_moisture_sensor);
    RUN_TEST(test_ph_sensor);
    RUN_TEST(test_line_sensor);
    RUN_TEST(test_accelerometer_forces);
    RUN_TEST(test_relay_state);
    RUN_TEST(test_power_status_names);
    RUN_TEST(test_pixel_counts_and_safe_defaults);
    RUN_TEST(test_strip);
    RUN_TEST(test_servo);
    RUN_TEST(test_relay_orders);
    RUN_TEST(test_breakout_board);
    RUN_TEST(test_haptic);
    RUN_TEST(test_sleeping_sensors_are_woken_by_a_register_of_no_service);
    RUN_TEST(test_button_events);
    RUN_TEST(test_magnet_events);
    RUN_TEST(test_power_overload_event);
    RUN_TEST(test_accelerometer_gestures);
    RUN_TEST(test_devices_are_named_as_in_the_catalogue);
    RUN_TEST(test_every_product_is_driven);
    return UNITY_END();
}
