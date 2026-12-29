// SPDX-License-Identifier: GPL-3.0-or-later
// Accelerometer, ported from test_jacdac_accelerometer_mock.py (micropython-steami-lib).

#include <math.h>
#include <unity.h>

#include "JacdacAccelerometer.h"
#include "jacdac_test_bus.h"

static SleepingJacdacSensor sensor(float x = 0, float y = 0, float z = 1) {
    SleepingJacdacSensor d("5ed8ff67429abae4", {0x1F140409});
    Bytes forces;
    for (float g : {x, y, z}) {
        const Bytes b = fakeJacdacU32(static_cast<uint32_t>(static_cast<int32_t>(g * 1048576)));
        forces.insert(forces.end(), b.begin(), b.end());
    }
    d.reg(0x101, forces);
    d.stale = Bytes(12, 0);  // asleep, it answers zeros
    d.wakeMs = 70;
    return d;
}

constexpr JacdacGesture GESTURES[] = {
    JacdacGesture::TILT_LEFT, JacdacGesture::TILT_RIGHT, JacdacGesture::TILT_DOWN,
    JacdacGesture::TILT_UP,   JacdacGesture::FACE_DOWN,  JacdacGesture::FACE_UP,
    JacdacGesture::FREEFALL,  JacdacGesture::FORCE_3G,   JacdacGesture::FORCE_6G,
    JacdacGesture::FORCE_8G,  JacdacGesture::SHAKE,      JacdacGesture::FORCE_2G,
};

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

// Forces read on a real module held with its text readable, and the gesture it told.
static void test_forces_and_gesture_agree() {
    const struct {
        float told[3];
        uint8_t code;
        float forces[3];
        JacdacGesture gesture;
    } CASES[] = {
        {{0.03f, 0.07f, 0.97f}, 0x86, {-0.07f, 0.03f, -0.97f}, JacdacGesture::FACE_UP},
        {{-0.05f, -0.09f, -1.05f}, 0x85, {0.09f, -0.05f, 1.05f}, JacdacGesture::FACE_DOWN},
        {{0.05f, 0.97f, -0.19f}, 0x81, {-0.97f, 0.05f, 0.19f}, JacdacGesture::TILT_LEFT},
        {{-0.05f, -0.95f, -0.01f}, 0x82, {0.95f, -0.05f, 0.01f}, JacdacGesture::TILT_RIGHT},
        {{-1.04f, 0.18f, 0.0f}, 0x83, {-0.18f, -1.04f, 0.0f}, JacdacGesture::TILT_DOWN},
        {{0.92f, 0.08f, -0.17f}, 0x84, {-0.08f, 0.92f, 0.17f}, JacdacGesture::TILT_UP},
    };
    for (const auto& c : CASES) {
        FakeJacdacLine line;
        jacdacFresh(line);
        SleepingJacdacSensor fake = sensor(c.told[0], c.told[1], c.told[2]);
        line.plug(fake);
        JacdacAccelerometer accelerometer;
        const JacdacForces g = accelerometer.read();
        TEST_ASSERT_FLOAT_WITHIN(0.001f, c.forces[0], g.x);
        TEST_ASSERT_FLOAT_WITHIN(0.001f, c.forces[1], g.y);
        TEST_ASSERT_FLOAT_WITHIN(0.001f, c.forces[2], g.z);
        TEST_ASSERT_FLOAT_WITHIN(0.001f, c.forces[0], accelerometer.x());
        TEST_ASSERT_FLOAT_WITHIN(0.001f, c.forces[1], accelerometer.y());
        TEST_ASSERT_FLOAT_WITHIN(0.001f, c.forces[2], accelerometer.z());
        line.emit(fake, 1, c.code);
        TEST_ASSERT_TRUE(accelerometer.wasGesture(c.gesture));
    }
}

// A get reuses a reply younger than 50 ms: the three calls are one measurement, not three.
static void test_x_y_z_share_one_measurement() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor(0.25f, 0.5f, 1);
    line.plug(fake);
    JacdacAccelerometer accelerometer;
    accelerometer.read();  // woken up, and asked its first reading
    delay(60);             // past the reply kept by get
    const size_t before = line.gets(0x101);
    const float x = accelerometer.x(), y = accelerometer.y(), z = accelerometer.z();
    TEST_ASSERT_EQUAL_UINT(before + 1, line.gets(0x101));
    const JacdacForces g = accelerometer.read();
    TEST_ASSERT_EQUAL_UINT(before + 1, line.gets(0x101));
    TEST_ASSERT_EQUAL_FLOAT(g.x, x);
    TEST_ASSERT_EQUAL_FLOAT(g.y, y);
    TEST_ASSERT_EQUAL_FLOAT(g.z, z);
}

static void test_strength() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor(3, 0, -4);
    line.plug(fake);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 5.0f, JacdacAccelerometer().strength());
}

static void test_each_event_code_is_one_gesture() {
    for (uint8_t k = 0; k < 12; k++) {
        FakeJacdacLine line;
        jacdacFresh(line);
        SleepingJacdacSensor fake = sensor();
        line.plug(fake);
        JacdacAccelerometer accelerometer;
        accelerometer.isConnected();
        line.emit(fake, 1, 0x81 + k);
        for (uint8_t j = 0; j < 12; j++) {
            TEST_ASSERT_EQUAL(j == k, accelerometer.wasGesture(GESTURES[j]));
        }
    }
}

static void test_a_gesture_counts_once() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    line.plug(fake);
    JacdacAccelerometer accelerometer;
    TEST_ASSERT_FALSE(accelerometer.wasGesture(JacdacGesture::SHAKE));
    TEST_ASSERT_TRUE(fake.awake());  // asleep, it would never tell a gesture
    line.emit(fake, 1, 0x8B);
    line.emit(fake, 1, 0x86);
    TEST_ASSERT_TRUE(accelerometer.wasGesture(JacdacGesture::SHAKE));
    TEST_ASSERT_FALSE(accelerometer.wasGesture(JacdacGesture::SHAKE));
    TEST_ASSERT_TRUE(accelerometer.wasGesture(JacdacGesture::FACE_UP));  // the others are kept
}

static void test_unknown_events_are_ignored() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    line.plug(fake);
    JacdacAccelerometer accelerometer;
    accelerometer.isConnected();
    line.emit(fake, 1, 0x03);
    line.emit(fake, 1, 0x8D);
    for (JacdacGesture gesture : GESTURES) {
        TEST_ASSERT_FALSE(accelerometer.wasGesture(gesture));
    }
}

static void test_gesture_after_a_restart() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    fake.restarts = 5;
    line.plug(fake);
    JacdacAccelerometer accelerometer;
    accelerometer.read();
    fake.restart();
    line.announceAll();
    accelerometer.read();
    TEST_ASSERT_TRUE(fake.awake());
    line.emit(fake, 1, 0x8B);
    TEST_ASSERT_TRUE(accelerometer.wasGesture(JacdacGesture::SHAKE));
}

// The restart of a module is only known at its next announce: it sleeps meanwhile.
static void test_read_before_the_announce_of_a_restart() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    fake.restarts = 5;
    line.plug(fake);
    JacdacAccelerometer accelerometer;
    accelerometer.read();
    delay(1200);
    fake.restart();
    fake.lastAnnounce = millis() - 240;  // the next announce in 260 ms
    for (int i = 0; i < 12; i++) {
        TEST_ASSERT_FLOAT_WITHIN(0.001f, -1.0f, accelerometer.read().z);
        delay(60);
    }
}

// Sets of the intensity register: the wake-ups.
static size_t wakeUps(const FakeJacdacDevice& d) {
    size_t n = 0;
    for (const auto& write : d.writes) {
        n += std::get<1>(write) == 0x001 ? 1 : 0;
    }
    return n;
}

// A read wakes a restarted module before its announce: the announce does not wake it again.
static void test_a_restarted_module_is_woken_once() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    fake.restarts = 5;
    line.plug(fake);
    JacdacAccelerometer accelerometer;
    accelerometer.read();
    delay(1200);
    fake.restart();
    fake.lastAnnounce = millis() - 240;
    const size_t before = wakeUps(fake);
    for (int i = 0; i < 12; i++) {
        accelerometer.read();
        delay(60);
    }
    TEST_ASSERT_EQUAL_UINT32(before + 1, wakeUps(fake));
}

// The announce is heard at the next read only: the sketch may take its time.
static void test_a_slow_sketch_wakes_a_restarted_module_once() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    fake.restarts = 5;
    line.plug(fake);
    JacdacAccelerometer accelerometer;
    accelerometer.read();
    delay(1200);
    fake.restart();
    fake.lastAnnounce = millis();
    const size_t before = wakeUps(fake);
    for (int i = 0; i < 4; i++) {
        accelerometer.read();
        delay(2000);
    }
    TEST_ASSERT_EQUAL_UINT32(before + 1, wakeUps(fake));
}

// Restarted again before the announce of the first restart: it sleeps, wake it.
static void test_a_second_restart_is_woken_too() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    fake.restarts = 5;
    line.plug(fake);
    JacdacAccelerometer accelerometer;
    accelerometer.read();
    delay(1200);
    fake.restart();
    fake.lastAnnounce = millis();
    accelerometer.read();
    fake.restart();
    line.announceAll();
    accelerometer.isConnected();
    TEST_ASSERT_TRUE(fake.awake());
}

// The second configuration must not take a late copy of a gesture as a new one.
static void test_a_gesture_before_the_announce_of_a_restart_counts_once() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    fake.restarts = 5;
    line.plug(fake);
    JacdacAccelerometer accelerometer;
    accelerometer.read();
    delay(1200);
    fake.restart();
    fake.lastAnnounce = millis();
    accelerometer.read();  // woken, not announced yet
    const Bytes shake = fake.event(1, 0x8B);
    line.inject(shake);
    TEST_ASSERT_TRUE(accelerometer.wasGesture(JacdacGesture::SHAKE));
    delay(60);
    line.announceAll();
    line.inject(shake);  // its late copy
    TEST_ASSERT_FALSE(accelerometer.wasGesture(JacdacGesture::SHAKE));
}

/// The replies to the status requests are lost.
struct MuteStatusSensor : SleepingJacdacSensor {
    bool lost = false;
    using SleepingJacdacSensor::SleepingJacdacSensor;

    std::vector<Bytes> handle(const Bytes& data) override {
        if (lost && data[14] == 0x03 && data[15] == 0x11) {
            return {};
        }
        return SleepingJacdacSensor::handle(data);
    }
};

static void test_zeros_without_a_status_are_no_measure() {
    FakeJacdacLine line;
    jacdacFresh(line);
    MuteStatusSensor fake("5ed8ff67429abae4", {0x1F140409});
    fake.reg(0x101, Bytes(12, 0));
    fake.stale = Bytes(12, 0);
    fake.wakeMs = 70;
    line.plug(fake);
    JacdacAccelerometer accelerometer;
    accelerometer.isConnected();
    fake.lost = true;
    const JacdacForces g = accelerometer.read();
    TEST_ASSERT_TRUE(isnan(g.x) && isnan(g.y) && isnan(g.z));
}

static void test_a_module_that_never_wakes_gives_nan() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    fake.wakeMs = 1000000;
    line.plug(fake);
    JacdacAccelerometer accelerometer;
    const JacdacForces g = accelerometer.read();
    TEST_ASSERT_TRUE(isnan(g.x) && isnan(g.y) && isnan(g.z));
    TEST_ASSERT_TRUE(isnan(accelerometer.strength()));
}

static void test_a_free_fall_does_not_wake_the_module_again() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor(0, 0, 0);
    line.plug(fake);
    JacdacAccelerometer accelerometer;
    accelerometer.isConnected();
    const size_t writes = fake.writes.size();
    const JacdacForces g = accelerometer.read();
    TEST_ASSERT_TRUE(g.x == 0 && g.y == 0 && g.z == 0);
    TEST_ASSERT_EQUAL_UINT32(writes, fake.writes.size());
}

static void test_destruction_stops_the_listening() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    line.plug(fake);
    {
        JacdacAccelerometer accelerometer;
        accelerometer.isConnected();
        TEST_ASSERT_EQUAL_UINT32(1, Jacdac.subscriptionCount());
    }
    TEST_ASSERT_EQUAL_UINT32(0, Jacdac.subscriptionCount());
}

static void test_missing_accelerometer() {
    FakeJacdacLine line;
    jacdacFresh(line);
    JacdacAccelerometer accelerometer;
    const JacdacForces g = accelerometer.read();
    TEST_ASSERT_TRUE(isnan(g.x) && isnan(g.y) && isnan(g.z));
    TEST_ASSERT_TRUE(isnan(accelerometer.strength()));
    TEST_ASSERT_FALSE(accelerometer.wasGesture(JacdacGesture::SHAKE));
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Accelerometer module: not on the Jacdac bus (J01)\n",
                             jacdacLogged().c_str());
}

// A service is heard by 4 objects at most: a fifth one gets the place of the first one destroyed.
static void test_a_fifth_object_hears_once_a_place_is_free() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    line.plug(fake);
    JacdacAccelerometer others[3];
    JacdacAccelerometer fifth;
    {
        JacdacAccelerometer first;
        TEST_ASSERT_TRUE(first.isConnected());
        for (JacdacAccelerometer& other : others) {
            TEST_ASSERT_TRUE(other.isConnected());
        }
        TEST_ASSERT_TRUE(fifth.isConnected());
        line.emit(fake, 1, 0x8B);  // shake
        TEST_ASSERT_TRUE(first.wasGesture(JacdacGesture::SHAKE));
        TEST_ASSERT_FALSE(fifth.wasGesture(JacdacGesture::SHAKE));
    }
    TEST_ASSERT_FALSE(fifth.wasGesture(JacdacGesture::SHAKE));  // takes the place left
    line.emit(fake, 1, 0x8B);
    TEST_ASSERT_TRUE(fifth.wasGesture(JacdacGesture::SHAKE));
}

static void test_a_local_object_destroyed_leaves_the_first_one_hearing() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    line.plug(fake);
    JacdacAccelerometer accelerometer;
    TEST_ASSERT_TRUE(accelerometer.isConnected());
    {
        JacdacAccelerometer local;
        TEST_ASSERT_TRUE(local.isConnected());
    }
    line.emit(fake, 1, 0x8B);  // shake
    TEST_ASSERT_TRUE(accelerometer.wasGesture(JacdacGesture::SHAKE));
    TEST_ASSERT_EQUAL_UINT32(1, Jacdac.subscriptionCount());
}

// A module that restarted sleeps and tells no gesture. The background wakes it, so the gestures
// made before the next call of the sketch are heard.
static void test_a_restarted_module_is_woken_without_a_call() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    fake.restarts = 5;
    line.plug(fake);
    JacdacAccelerometer accelerometer;
    accelerometer.read();
    jacdacSleep(1200);
    fake.restart();
    fake.writes.clear();
    line.announceAll();
    TEST_ASSERT_FALSE(fake.awake());
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(fake.awake());
    TEST_ASSERT_EQUAL_UINT(1, fake.writes.size());
    TEST_ASSERT_TRUE(fake.writes[0] == std::make_tuple(uint8_t(1), uint16_t(0x001), Bytes{1}));
    line.emit(fake, 1, 0x8B);
    jacdacSleep(600);
    TEST_ASSERT_TRUE(accelerometer.wasGesture(JacdacGesture::SHAKE));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, -1.0f, accelerometer.read().z);
}

static void test_the_background_wakes_nothing_once_the_object_is_gone() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    fake.restarts = 5;
    line.plug(fake);
    {
        JacdacAccelerometer accelerometer;
        accelerometer.read();
    }
    fake.restart();
    fake.writes.clear();
    line.announceAll();
    jacdacSleep(1200);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
}

// The module is deaf right after its announce: the single call of the sketch cannot wake it.
// The background does.
static void test_a_wake_up_not_acknowledged_is_written_in_the_background() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    fake.restarts = 5;
    line.plug(fake);
    JacdacAccelerometer accelerometer;
    fake.silent = true;
    accelerometer.read();
    fake.silent = false;
    TEST_ASSERT_FALSE(fake.awake());
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(fake.awake());
    TEST_ASSERT_EQUAL_UINT(1, fake.writes.size());
}

// Two objects for one module: it is woken once.
static void test_two_objects_of_one_module_wake_it_once() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    fake.restarts = 5;
    line.plug(fake);
    JacdacAccelerometer a;
    JacdacAccelerometer b;
    a.read();
    b.read();
    fake.restart();
    fake.writes.clear();
    line.announceAll();
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT(1, fake.writes.size());
}

/// An accelerometer class with a choose(), as the buttons have: to give the module back.
struct ChoosableAccelerometer : JacdacAccelerometer {
    bool choose(uint32_t timeoutMs) { return chooseByGesture("choose", timeoutMs); }
};

// choose() again on a live object gives its module back: it is not woken for it any more.
static void test_an_object_that_chooses_again_does_not_wake_its_old_module() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    fake.restarts = 5;
    line.plug(fake);
    ChoosableAccelerometer accelerometer;
    accelerometer.read();
    TEST_ASSERT_FALSE(accelerometer.choose(50));  // no gesture: it times out
    fake.restart();
    fake.writes.clear();
    line.announceAll();
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
}

static void test_a_gesture_of_a_module_unplugged_does_not_pass_to_the_next_one() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor first = sensor();
    SleepingJacdacSensor second = sensor();
    second.id = fakeJacdacHex("aabbccdd00112233");
    line.plug(first);
    JacdacAccelerometer accelerometer;
    TEST_ASSERT_TRUE(accelerometer.isConnected());
    line.emit(first, 1, 0x8B);
    line.unplug(first);
    delay(2001);
    line.plug(second);
    TEST_ASSERT_FALSE(accelerometer.wasGesture(JacdacGesture::SHAKE));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_forces_and_gesture_agree);
    RUN_TEST(test_x_y_z_share_one_measurement);
    RUN_TEST(test_strength);
    RUN_TEST(test_each_event_code_is_one_gesture);
    RUN_TEST(test_a_gesture_counts_once);
    RUN_TEST(test_unknown_events_are_ignored);
    RUN_TEST(test_gesture_after_a_restart);
    RUN_TEST(test_read_before_the_announce_of_a_restart);
    RUN_TEST(test_a_module_that_never_wakes_gives_nan);
    RUN_TEST(test_a_restarted_module_is_woken_once);
    RUN_TEST(test_a_slow_sketch_wakes_a_restarted_module_once);
    RUN_TEST(test_a_second_restart_is_woken_too);
    RUN_TEST(test_a_gesture_before_the_announce_of_a_restart_counts_once);
    RUN_TEST(test_zeros_without_a_status_are_no_measure);
    RUN_TEST(test_a_free_fall_does_not_wake_the_module_again);
    RUN_TEST(test_destruction_stops_the_listening);
    RUN_TEST(test_missing_accelerometer);
    RUN_TEST(test_a_fifth_object_hears_once_a_place_is_free);
    RUN_TEST(test_a_local_object_destroyed_leaves_the_first_one_hearing);
    RUN_TEST(test_a_restarted_module_is_woken_without_a_call);
    RUN_TEST(test_the_background_wakes_nothing_once_the_object_is_gone);
    RUN_TEST(test_a_wake_up_not_acknowledged_is_written_in_the_background);
    RUN_TEST(test_two_objects_of_one_module_wake_it_once);
    RUN_TEST(test_an_object_that_chooses_again_does_not_wake_its_old_module);
    RUN_TEST(test_a_gesture_of_a_module_unplugged_does_not_pass_to_the_next_one);
    return UNITY_END();
}
