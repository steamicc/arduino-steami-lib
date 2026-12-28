// SPDX-License-Identifier: GPL-3.0-or-later
// Scenarios of one kind of module each. Every body is the board script of its MicroPython
// twin, statement for statement: same SYNC names, same waits, same result.
#include <math.h>

#include "Scenarios.h"

namespace {

// Collects what printDevices() prints.
class TextPrint : public Print {
   public:
    size_t write(uint8_t c) override {
        text += static_cast<char>(c);
        return 1;
    }
    String text;
};

}  // namespace

void scenarioDiscovery(const char*, Json& out) {
    startBus();
    delay(1000);    // two more announces each: one lost announce does not fail the test
    Jacdac.poll();  // the background only reads the line on a DMA ring interrupt
    out.beginObject().key("classes").beginObject();
    {
        JacdacBus::Guard guard(Jacdac);
        for (size_t i = 0; i < Jacdac.deviceCount(); i++) {
            const JacdacDevice& d = Jacdac.device(i);
            char hex[2 * JACDAC_ID_SIZE + 1];
            jacdacHexId(d.id, hex);
            out.key(hex).beginArray();
            for (uint8_t s = 0; s < d.serviceCount; s++) {
                out.integer(d.services[s]);
            }
            out.endArray();
        }
    }
    out.endObject();
    // jacdac.devices(): the (id, name) pairs, from the lines of printDevices().
    TextPrint printed;
    Jacdac.printDevices(printed);
    out.key("named").beginArray();
    int start = 0;
    while (start < static_cast<int>(printed.text.length())) {
        int end = printed.text.indexOf('\n', start);
        if (end < 0) {
            end = printed.text.length();
        }
        String row = printed.text.substring(start, end);
        row.trim();
        const int space = row.indexOf(' ');
        if (space > 0) {
            out.beginArray()
                .str(row.substring(0, space).c_str())
                .str(row.substring(space + 1).c_str())
                .endArray();
        }
        start = end + 1;
    }
    out.endArray().endObject();
}

void scenarioKeycap(const char*, Json& out) {
    JacdacKeycapButton button;
    button.isConnected();
    sync("click");
    delay(1000);
    const bool first = button.wasPressed();
    const bool again = button.wasPressed();
    button.getPresses();
    sync("three");
    delay(1200);
    const int three = button.getPresses();
    button.wasReleased();  // the clicks' releases are not the hold's
    sync("hold");
    delay(1300);  // two hold events (0x81), neither a press nor a release
    const bool held = button.isPressed();
    const bool early = button.wasReleased();
    sync("release");
    delay(500);
    const int presses = button.getPresses();
    const bool after = button.isPressed();
    const bool released = button.wasReleased();
    out.beginObject();
    out.key("first").boolean(first).key("again").boolean(again);
    out.key("early").boolean(early).key("presses").integer(presses);
    out.key("three").integer(three).key("held").boolean(held);
    out.key("after").boolean(after).key("released").boolean(released);
    out.endObject();
}

void scenarioRotary(const char*, Json& out) {
    JacdacRotaryButton knob;
    const float start = knob.position();
    sync("turn");
    delay(1000);
    const float turned = knob.position();
    sync("click");
    delay(1000);
    const int presses = knob.getPresses();
    const bool released = knob.wasReleased();
    out.beginObject();
    out.key("start");
    jsonClicks(out, start);
    out.key("turned");
    jsonClicks(out, turned);
    out.key("presses").integer(presses).key("released").boolean(released);
    out.endObject();
}

void scenarioSliderAndLight(const char*, Json& out) {
    JacdacSlider slider;
    JacdacLightSensor sensor;
    slider.isConnected();
    sensor.isConnected();
    sync("first");
    delay(1000);
    const float slider1 = slider.position();
    const float light1 = sensor.lightLevel();
    sync("second");
    delay(1000);
    const float slider2 = slider.position();
    const float light2 = sensor.lightLevel();
    out.beginArray().beginArray();
    jsonPercent(out, slider1);
    jsonPercent(out, light1);
    out.endArray().beginArray();
    jsonPercent(out, slider2);
    jsonPercent(out, light2);
    out.endArray().endArray();
}

namespace {

struct MagnetReading {
    bool is;
    bool was;
    float strength;
};

MagnetReading readMagnet(JacdacMagnetSensor& sensor) {
    MagnetReading r;
    r.is = sensor.isDetected();
    r.was = sensor.wasDetected();
    r.strength = sensor.strength();
    return r;
}

void jsonMagnet(Json& out, const MagnetReading& r) {
    out.beginArray().boolean(r.is).boolean(r.was);
    jsonPercent(out, r.strength);
    out.endArray();
}

}  // namespace

void scenarioMagnet(const char*, Json& out) {
    JacdacMagnetSensor sensor;
    sensor.isConnected();
    sync("in");
    delay(1000);
    const MagnetReading came = readMagnet(sensor);
    sync("out");
    delay(1000);
    const MagnetReading went = readMagnet(sensor);
    sync("level");
    delay(1000);
    const float otherPole = sensor.strength();
    out.beginArray();
    jsonMagnet(out, came);
    jsonMagnet(out, went);
    jsonPercent(out, otherPole);
    out.endArray();
}

void scenarioUnplug(const char*, Json& out) {
    JacdacLightSensor sensor;
    const bool bound = sensor.isConnected();
    sync("unplug");
    delay(2800);  // GONE_MS (2000) plus a margin
    const bool gone = sensor.isConnected();
    const float reading = sensor.lightLevel();
    sync("replug");
    delay(1200);
    const bool back = sensor.isConnected();
    const float level = sensor.lightLevel();
    out.beginObject();
    out.key("bound").boolean(bound).key("gone").boolean(gone);
    out.key("reading_is_nan").boolean(isnan(reading)).key("back").boolean(back);
    out.key("level");
    jsonPercent(out, level);
    out.endObject();
}

void scenarioTwoOfAKind(const char*, Json& out) {
    startBus();
    delay(1000);  // two more announces each: one lost announce does not fail the test
    JacdacKeycapButton first(0);
    JacdacKeycapButton second(1);
    const String firstId = first.deviceId();
    const String secondId = second.deviceId();
    out.beginArray().str(firstId.c_str()).str(secondId.c_str()).endArray();
}

void scenarioChoose(const char*, Json& out) {
    startBus();
    // The sentence of choose() is the sync line: the library prints it before it listens.
    JacdacKeycapButton button;
    button.choose("SYNC choose", 20000);
    const bool connected = button.isConnected();
    const String id = button.deviceId();
    out.beginArray().boolean(connected).str(id.c_str()).endArray();
}

void scenarioMuteGet(const char* arg, Json& out) {
    uint8_t id[JACDAC_ID_SIZE];
    if (!parseId(arg, id)) {
        out.null();
        return;
    }
    JacdacLightSensor sensor;
    const float normal = sensor.lightLevel();
    startBus();
    sync("mute");
    delay(300);
    float silent;
    bool marked;
    {
        // The mark is read in the same step as the get: an announce read in between (by a
        // poll() here or in the background) would clear it, as the library intends.
        JacdacBus::Guard guard(Jacdac);
        silent = sensor.lightLevel();
        const JacdacDevice* muted = Jacdac.find(id);
        marked = muted != nullptr && muted->mute;
    }
    sync("normal");
    delay(1000);  // two announces
    const JacdacDevice* dev = deviceById(id);
    const bool unmarked = dev != nullptr && !dev->mute;
    const float back = sensor.lightLevel();
    out.beginObject();
    out.key("normal");
    jsonPercent(out, normal);
    out.key("silent_is_nan").boolean(isnan(silent));
    out.key("marked").boolean(marked).key("unmarked").boolean(unmarked);
    out.key("back");
    jsonPercent(out, back);
    out.endObject();
}

void scenarioIdentify(const char*, Json& out) {
    JacdacKeycapButton button;
    button.identify();
    delay(300);
    out.boolean(true);
}

void scenarioClimateActionKit(const char*, Json& out) {
    out.beginArray();
    jsonPercent(out, JacdacMoistureSensor().moisture());
    jsonPercent(out, JacdacSolarSensor().lightLevel());
    jsonPercent(out, JacdacSonarSensor().distance());  // centimetres
    out.endArray();
}

void scenarioPhSensor(const char*, Json& out) {
    jsonPercent(out, JacdacPhSensor().ph());
}

void scenarioKitB(const char*, Json& out) {
    JacdacEnvSensor env;
    JacdacAccelerometer accelerometer;
    JacdacRelay relay;
    JacdacPowerModule power;
    const float celsius = env.temperature();
    const float percent = env.humidity();
    const JacdacForces forces = accelerometer.read();
    accelerometer.wasGesture(JacdacGesture::SHAKE);
    power.wasOverloaded();
    relay.on();
    const bool closed = relay.isOn();
    JacdacHaptic().vibrate(400);
    JacdacServo(0, 1).setAngle(45);
    JacdacServo(0, 2).setAngle(-30);
    JacdacRgbStrip strip(0, 30);
    strip.fill(1, 2, 3);
    sync("act");
    delay(1500);
    out.beginObject().key("climate").beginArray();
    jsonPercent(out, celsius);
    jsonPercent(out, percent);
    out.endArray().key("forces").beginArray();
    jsonPercent(out, forces.x);
    jsonPercent(out, forces.y);
    jsonPercent(out, forces.z);
    out.endArray().key("closed").boolean(closed);
    out.key("shake").boolean(accelerometer.wasGesture(JacdacGesture::SHAKE));
    out.key("status").str(power.status().c_str());
    out.key("overloaded").boolean(power.wasOverloaded()).endObject();
}

void scenarioUltrasonic(const char*, Json& out) {
    JacdacUltrasonicSensor sensor;
    out.beginArray();
    jsonPercent(out, sensor.distance());  // centimetres
    sync("unplug");
    delay(3000);
    out.boolean(isnan(sensor.distance()));
    sync("replug");
    delay(1500);
    jsonPercent(out, sensor.distance());
    out.endArray();
}

void scenarioServo(const char*, Json& out) {
    JacdacServo one(0, 1);
    JacdacServo two(0, 2);
    one.setAngle(45);
    two.setAngle(-30);
    sync("low");
    delay(1000);
    two.setAngle(200);
    out.boolean(one.isConnected() && two.isConnected());
}

void scenarioClimateActionKitOthers(const char*, Json& out) {
    JacdacRotaryButton dial;
    JacdacKeycapButton touch;
    JacdacRgbRing ring;
    JacdacLineSensor line;
    ring.fill(1, 2, 3);
    out.beginArray();
    jsonClicks(out, dial.position());
    out.boolean(touch.isConnected());
    out.integer(ring.numPixels());
    const JacdacLineSpots light = line.read();
    out.beginArray();
    jsonPercent(out, light.spot1);
    jsonPercent(out, light.spot2);
    jsonPercent(out, light.spot3);
    out.endArray();
    sync("gestures");
    delay(2000);
    jsonClicks(out, dial.position());
    out.integer(dial.getPresses());
    out.integer(touch.getPresses());
    out.beginArray();
    for (int spot = 1; spot <= 3; spot++) {
        out.boolean(line.isBright(spot));
    }
    out.endArray();
    out.endArray();
}
