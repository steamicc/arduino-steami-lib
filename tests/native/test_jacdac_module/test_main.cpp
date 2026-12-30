// SPDX-License-Identifier: GPL-3.0-or-later
// Service and Module bases: binding, messages, the device listing. Ported from
// test_jacdac_module_mock.py (micropython-steami-lib).

#include <math.h>
#include <string.h>
#include <unity.h>

#include <deque>
#include <string>
#include <type_traits>

#include "JacdacBus.h"
#include "JacdacModule.h"
#include "fake_jacdac_line.h"

constexpr uint32_t LIGHT_LEVEL = 0x17DC9A1C;
constexpr uint32_t BUTTON = 0x1473A263;
constexpr uint32_t ROTARY = 0x10FA29C9;

static std::string logged;
static void capture(const char* line) {
    logged += line;
    logged += "\n";
}

static int count(const std::string& text, const char* what) {
    int n = 0;
    for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + 1)) {
        n++;
    }
    return n;
}

class DemoService : public JacdacService {
   public:
    DemoService() : JacdacService(LIGHT_LEVEL) {}
    bool level(uint8_t* out, uint8_t& len) { return get(0x101, out, len); }
};

static int configured = 0;

class DemoModule : public JacdacModule {
   public:
    explicit DemoModule(int number = 0, const char* kind = "DemoModule")
        : JacdacModule("Demo", kind, _list, 1, nullptr, 0, number) {}

    bool level() {
        if (!bind()) {
            return false;
        }
        uint8_t out[8];
        uint8_t len = sizeof(out);
        return _service.level(out, len) && len == 2 && out[1] == 0x80;
    }

   protected:
    bool configure() override {
        configured++;
        return true;
    }

   private:
    DemoService _service;
    JacdacService* _list[1] = {&_service};
};

class ButtonService : public JacdacService {
   public:
    ButtonService() : JacdacService(BUTTON) {}
};

constexpr uint32_t KEYCAP_EXCLUDES[] = {ROTARY};

class Keycap : public JacdacModule {
   public:
    Keycap() : JacdacModule("Keycap", "Keycap", _list, 1, KEYCAP_EXCLUDES, 1, 0) {}

   private:
    ButtonService _service;
    JacdacService* _list[1] = {&_service};
};

static_assert(!std::is_copy_constructible<JacdacModule>::value, "modules are not copyable");

static FakeJacdacDevice device(const char* id) {
    FakeJacdacDevice d(id, {LIGHT_LEVEL});
    d.reg(0x101, {0x00, 0x80});
    return d;
}

// A started bus on `line`, the logger captured.
static void fresh(FakeJacdacLine& line) {
    Jacdac.attach(line);
    Jacdac.setLogger(capture);
    Jacdac.start();
    logged.clear();
    configured = 0;
}

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

static void test_missing_module_prints_j01_once() {
    FakeJacdacLine line;
    fresh(line);
    DemoModule obj;
    uint32_t t0 = millis();
    for (int k = 0; k < 3; k++) {
        TEST_ASSERT_FALSE(obj.isConnected());
    }
    TEST_ASSERT_EQUAL_UINT32(t0, millis());
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Demo: not on the Jacdac bus (J01)\n", logged.c_str());
}

// A Power module without its charger switches off the whole chain (micropython-steami-lib#1036).
static constexpr const char* CHARGER =
    "[STeaMi] Demo: not on the Jacdac bus, nor any module: "
    "check the charger of the Power module (J01)\n";

class HungryModule : public DemoModule {
   protected:
    bool needsPower() const override { return true; }
};

static void test_silent_chain_names_the_charger() {
    FakeJacdacLine line;
    fresh(line);
    HungryModule obj;
    for (int k = 0; k < 3; k++) {
        TEST_ASSERT_FALSE(obj.isConnected());
    }
    TEST_ASSERT_EQUAL_STRING(CHARGER, logged.c_str());
}

// The modules go off together, but their last announces are up to 500 ms apart.
static void test_chain_that_goes_off_names_the_charger() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice mine = device("aa00000000000001");
    FakeJacdacDevice other("bb00000000000002", {BUTTON});
    line.plug(mine);
    HungryModule obj;
    TEST_ASSERT_TRUE(obj.isConnected());
    line.unplug(mine);
    delay(400);
    line.plug(other);  // the last announce of the other one
    Jacdac.poll();
    line.unplug(other);
    logged.clear();
    delay(1700);
    TEST_ASSERT_FALSE(obj.isConnected());
    TEST_ASSERT_EQUAL_STRING(CHARGER, logged.c_str());
}

static void test_other_modules_heard_no_charger() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice other("bb00000000000002", {BUTTON});
    line.plug(other);
    HungryModule obj;
    TEST_ASSERT_FALSE(obj.isConnected());
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Demo: not on the Jacdac bus (J01)\n", logged.c_str());
}

static void test_unplugged_during_get() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice fake = device("aa00000000000001");
    line.plug(fake);
    DemoModule obj;
    TEST_ASSERT_TRUE(obj.level());
    fake.silent = true;
    line.unplug(fake);
    delay(60);  // past the reply kept by get
    uint32_t t0 = millis();
    TEST_ASSERT_FALSE(obj.level());
    TEST_ASSERT_TRUE(millis() - t0 <= 91);
    t0 = millis();
    TEST_ASSERT_FALSE(obj.level());
    TEST_ASSERT_TRUE(millis() - t0 <= 31);  // it already failed: one try, no retries
    delay(2001);
    uint32_t t1 = millis();
    TEST_ASSERT_FALSE(obj.isConnected());
    TEST_ASSERT_FALSE(obj.level());
    TEST_ASSERT_EQUAL_UINT32(t1, millis());
    TEST_ASSERT_EQUAL_INT(1, count(logged, "(J01)"));
}

static void test_numbers_pick_devices_sorted_by_id() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice bb = device("bb00000000000002");
    FakeJacdacDevice aa = device("aa00000000000001");
    line.plug(bb);
    line.plug(aa);
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", DemoModule(1).deviceId().c_str());
    TEST_ASSERT_EQUAL_STRING("aa00000000000001", DemoModule(0).deviceId().c_str());
}

static void test_binding_is_durable() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice aa = device("aa00000000000001");
    FakeJacdacDevice bb = device("bb00000000000002");
    line.plug(aa);
    line.plug(bb);
    DemoModule one(1);
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", one.deviceId().c_str());
    line.unplug(aa);
    delay(2001);
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", one.deviceId().c_str());
}

static void test_lost_object_takes_a_free_one() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice aa = device("aa00000000000001");
    FakeJacdacDevice bb = device("bb00000000000002");
    FakeJacdacDevice cc = device("cc00000000000003");
    line.plug(aa);
    line.plug(bb);
    DemoModule zero(0);
    DemoModule one(1);
    TEST_ASSERT_EQUAL_STRING("aa00000000000001", zero.deviceId().c_str());
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", one.deviceId().c_str());
    line.unplug(aa);
    line.plug(cc);
    delay(2001);
    TEST_ASSERT_EQUAL_STRING("cc00000000000003", zero.deviceId().c_str());
    line.plug(aa);
    delay(10);
    TEST_ASSERT_EQUAL_STRING("cc00000000000003", zero.deviceId().c_str());
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", one.deviceId().c_str());
}

static void test_lost_object_binds_again_when_its_module_returns() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice aa = device("aa00000000000001");
    FakeJacdacDevice bb = device("bb00000000000002");
    line.plug(aa);
    line.plug(bb);
    DemoModule zero(0);
    DemoModule one(1);
    TEST_ASSERT_EQUAL_STRING("aa00000000000001", zero.deviceId().c_str());
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", one.deviceId().c_str());
    line.unplug(aa);
    delay(2001);
    TEST_ASSERT_FALSE(zero.isConnected());
    TEST_ASSERT_TRUE(one.isConnected());
    line.plug(aa);
    TEST_ASSERT_EQUAL_STRING("aa00000000000001", zero.deviceId().c_str());
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", one.deviceId().c_str());
}

static void test_unplugged_module_is_kept_for_its_object() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice aa = device("aa00000000000001");
    FakeJacdacDevice bb = device("bb00000000000002");
    line.plug(aa);
    line.plug(bb);
    DemoModule zero(0);
    DemoModule one(1);
    TEST_ASSERT_TRUE(zero.isConnected());
    TEST_ASSERT_TRUE(one.isConnected());
    line.unplug(aa);
    line.unplug(bb);
    delay(2001);
    TEST_ASSERT_FALSE(zero.isConnected());
    TEST_ASSERT_FALSE(one.isConnected());
    line.plug(bb);  // the second one comes back first: the first object leaves it alone
    TEST_ASSERT_FALSE(zero.isConnected());
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", one.deviceId().c_str());
    line.plug(aa);
    TEST_ASSERT_EQUAL_STRING("aa00000000000001", zero.deviceId().c_str());
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", one.deviceId().c_str());
}

static void test_replugged_module_wins_over_a_free_one() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice aa = device("aa00000000000001");
    FakeJacdacDevice bb = device("bb00000000000002");
    FakeJacdacDevice cc = device("cc00000000000003");
    line.plug(bb);
    line.plug(cc);
    DemoModule zero(0);
    DemoModule one(1);
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", zero.deviceId().c_str());
    TEST_ASSERT_EQUAL_STRING("cc00000000000003", one.deviceId().c_str());
    line.unplug(bb);
    delay(2001);
    TEST_ASSERT_FALSE(zero.isConnected());
    line.plug(aa);  // a free one, first by its id, arrives with the module coming back
    line.plug(bb);
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", zero.deviceId().c_str());
    TEST_ASSERT_EQUAL_STRING("cc00000000000003", one.deviceId().c_str());
}

static void test_object_destroyed_without_its_module_frees_it() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice aa = device("aa00000000000001");
    FakeJacdacDevice bb = device("bb00000000000002");
    line.plug(aa);
    line.plug(bb);
    DemoModule one(1);
    {
        DemoModule zero(0);
        TEST_ASSERT_EQUAL_STRING("aa00000000000001", zero.deviceId().c_str());
        TEST_ASSERT_EQUAL_STRING("bb00000000000002", one.deviceId().c_str());
        line.unplug(aa);
        delay(2001);
        TEST_ASSERT_FALSE(zero.isConnected());
    }
    line.unplug(bb);
    line.plug(aa);
    delay(2001);
    TEST_ASSERT_EQUAL_STRING("aa00000000000001", one.deviceId().c_str());
}

static void test_holders_do_not_pile_up_when_modules_change() {
    FakeJacdacLine line;
    fresh(line);
    std::deque<FakeJacdacDevice> devices;
    char id[17];
    for (int k = 0; k <= JACDAC_MAX_HOLDERS + 4; k++) {  // more modules than the table holds
        snprintf(id, sizeof(id), "aa000000000000%02x", k);
        devices.push_back(device(id));
    }
    DemoModule zero(0);
    line.plug(devices[0]);
    TEST_ASSERT_TRUE(zero.isConnected());
    for (size_t k = 1; k < devices.size(); k++) {
        line.unplug(devices[k - 1]);
        delay(2001);
        TEST_ASSERT_FALSE(zero.isConnected());
        line.plug(devices[k]);
        TEST_ASSERT_TRUE(zero.isConnected());
        TEST_ASSERT_TRUE(Jacdac.held(devices[k].id.data()));
        TEST_ASSERT_FALSE_MESSAGE(Jacdac.held(devices[k - 1].id.data()), "the old holder is left");
    }
    // The same module, unplugged and plugged back as many times.
    FakeJacdacDevice& last = devices.back();
    for (int k = 0; k <= JACDAC_MAX_HOLDERS + 4; k++) {
        line.unplug(last);
        delay(2001);
        TEST_ASSERT_FALSE(zero.isConnected());
        line.plug(last);
        TEST_ASSERT_TRUE(zero.isConnected());
    }
    FakeJacdacDevice bb = device("bb00000000000002");
    line.plug(bb);
    DemoModule other(0, "OtherModule");
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", other.deviceId().c_str());
    TEST_ASSERT_TRUE_MESSAGE(Jacdac.held(bb.id.data()), "no room left for a holder");
}

static void test_number_past_the_modules_takes_nothing() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice aa = device("aa00000000000001");
    FakeJacdacDevice bb = device("bb00000000000002");
    line.plug(aa);
    line.plug(bb);
    DemoModule two(2);
    TEST_ASSERT_FALSE(two.isConnected());  // two modules: there is no third one
    TEST_ASSERT_EQUAL_STRING("", two.deviceId().c_str());
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Demo: not on the Jacdac bus (J01)\n", logged.c_str());
    FakeJacdacDevice cc = device("cc00000000000003");
    line.plug(cc);
    TEST_ASSERT_EQUAL_STRING("cc00000000000003", two.deviceId().c_str());
}

static void test_number_of_a_held_module_takes_the_first_free_one() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice aa = device("aa00000000000001");
    FakeJacdacDevice bb = device("bb00000000000002");
    line.plug(aa);
    line.plug(bb);
    DemoModule other(0, "OtherModule");  // another kind of object, as one bound by choose()
    TEST_ASSERT_EQUAL_STRING("aa00000000000001", other.deviceId().c_str());
    DemoModule zero(0);
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", zero.deviceId().c_str());
}

static void test_same_number_same_device() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice aa = device("aa00000000000001");
    FakeJacdacDevice bb = device("bb00000000000002");
    line.plug(aa);
    line.plug(bb);
    DemoModule first(1);
    DemoModule second(1);
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", first.deviceId().c_str());
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", second.deviceId().c_str());
}

static void test_j02_when_a_module_of_the_kind_is_ignored() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice aa = device("aa00000000000001");
    FakeJacdacDevice bb = device("bb00000000000002");
    line.plug(aa);
    line.plug(bb);
    DemoModule().isConnected();
    TEST_ASSERT_EQUAL_INT(1, count(logged, "(J02)"));
    TEST_ASSERT_EQUAL_STRING(
        "[STeaMi] Demo: 2 on the bus, using aa000000...; DemoModule(1) for another (J02)\n",
        logged.c_str());
}

static void test_no_j02_when_every_module_is_used() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice aa = device("aa00000000000001");
    FakeJacdacDevice bb = device("bb00000000000002");
    line.plug(aa);
    line.plug(bb);
    DemoModule zero(0);
    DemoModule one(1);
    zero.isConnected();
    one.isConnected();
    TEST_ASSERT_EQUAL_INT(1, count(logged, "(J02)"));  // only when zero bound alone
}

static void test_restart_reconfigures() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice fake = device("aa00000000000001");
    fake.restarts = 3;
    line.plug(fake);
    DemoModule obj;
    obj.isConnected();
    fake.restarts = 1;
    line.announceAll();
    obj.isConnected();
    TEST_ASSERT_EQUAL_INT(2, configured);
}

static void test_replugged_module_is_reconfigured() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice fake = device("aa00000000000001");
    line.plug(fake);
    DemoModule obj;
    obj.isConnected();
    line.unplug(fake);
    delay(2001);
    TEST_ASSERT_FALSE(obj.isConnected());
    line.plug(fake);
    TEST_ASSERT_TRUE(obj.isConnected());
    TEST_ASSERT_EQUAL_INT(2, configured);
}

// A device that announces other services under the same id after a restart is not of the kind
// any more: its object does not stay bound to it, and nothing is sent to a service it lacks.
static void test_restarted_as_another_kind_is_not_kept() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice fake = device("aa00000000000001");
    fake.restarts = 3;
    line.plug(fake);
    DemoModule obj;
    TEST_ASSERT_TRUE(obj.level());
    fake.restarts = 1;
    fake.services = {BUTTON};
    line.announceAll();
    delay(60);  // past the reply kept by get
    const size_t sent = line.sent.size();
    TEST_ASSERT_FALSE(obj.isConnected());
    TEST_ASSERT_FALSE(obj.level());
    for (size_t k = sent; k < line.sent.size(); k++) {
        TEST_ASSERT_NOT_EQUAL(0xFF, line.sent[k][13]);  // the service index of a class not found
    }
    TEST_ASSERT_EQUAL_INT(1, count(logged, "(J01)"));
    fake.services = {LIGHT_LEVEL};  // of the kind again: it is its object's again
    line.announceAll();
    TEST_ASSERT_TRUE(obj.level());
    TEST_ASSERT_EQUAL_INT(2, configured);
}

// As a lost object does: it takes a free module of the kind.
static void test_restarted_as_another_kind_leaves_for_a_free_one() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice first = device("aa00000000000001");
    FakeJacdacDevice second = device("bb00000000000002");
    first.restarts = 3;
    line.plug(first);
    line.plug(second);
    DemoModule obj;
    TEST_ASSERT_EQUAL_STRING("aa00000000000001", obj.deviceId().c_str());
    first.restarts = 1;
    first.services = {BUTTON};
    line.announceAll();
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", obj.deviceId().c_str());
    TEST_ASSERT_TRUE(obj.level());
}

// The place its old object held does not keep it from an object of its new kind, even when
// the old object did not look for it since.
static void test_restarted_as_another_kind_is_free_for_that_kind() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice fake = device("aa00000000000001");
    fake.restarts = 3;
    line.plug(fake);
    DemoModule obj;
    TEST_ASSERT_TRUE(obj.level());
    fake.restarts = 1;
    fake.services = {BUTTON};
    line.announceAll();
    Keycap key;
    TEST_ASSERT_TRUE(key.isConnected());
    TEST_ASSERT_EQUAL_STRING("aa00000000000001", key.deviceId().c_str());
    TEST_ASSERT_FALSE(obj.isConnected());
    TEST_ASSERT_TRUE(key.isConnected());  // nor once the old object looked
    // Back to the first kind: to its first object.
    fake.services = {LIGHT_LEVEL};
    line.announceAll();
    delay(60);  // past the reply kept by get
    TEST_ASSERT_FALSE(key.isConnected());
    TEST_ASSERT_TRUE(obj.level());
}

// Nor when the object that bound last is gone: the one that stays is asked instead.
static void test_restarted_as_another_kind_is_free_when_an_object_left() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice fake = device("aa00000000000001");
    fake.restarts = 3;
    line.plug(fake);
    DemoModule obj;
    TEST_ASSERT_TRUE(obj.level());
    {
        DemoModule twin;  // same kind and number: the same module
        TEST_ASSERT_TRUE(twin.level());
    }
    fake.restarts = 1;
    fake.services = {BUTTON};
    line.announceAll();
    TEST_ASSERT_FALSE(obj.isConnected());
    Keycap key;
    TEST_ASSERT_TRUE(key.isConnected());
    TEST_ASSERT_EQUAL_STRING("aa00000000000001", key.deviceId().c_str());
}

static void test_exclusion() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice rotary("f09666b4eb3f157c", {ROTARY, BUTTON});
    line.plug(rotary);
    TEST_ASSERT_FALSE(Keycap().isConnected());
    FakeJacdacDevice keycap("5bed83affb0c5dae", {BUTTON});
    line.plug(keycap);
    TEST_ASSERT_EQUAL_STRING("5bed83affb0c5dae", Keycap().deviceId().c_str());
}

static void test_identify_sends_the_control_command() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice fake = device("aa00000000000001");
    line.plug(fake);
    DemoModule().identify();
    TEST_ASSERT_EQUAL_UINT(1, fake.commands.size());
    TEST_ASSERT_EQUAL_UINT8(0, std::get<0>(fake.commands[0]));
    TEST_ASSERT_EQUAL_HEX16(0x81, std::get<1>(fake.commands[0]));
}

static void test_device_id_is_empty_without_the_module() {
    FakeJacdacLine line;
    fresh(line);
    TEST_ASSERT_EQUAL_UINT(0, DemoModule().deviceId().length());
}

class Captured : public Print {
   public:
    std::string text;
    size_t write(uint8_t c) override {
        text += static_cast<char>(c);
        return 1;
    }
};

static void test_print_devices_names() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice light("e031165675cb77ef", {LIGHT_LEVEL});
    light.product(973683863);
    FakeJacdacDevice rotary("f09666b4eb3f157c", {ROTARY, BUTTON});
    line.plug(light);
    line.plug(rotary);
    Captured out;
    TEST_ASSERT_EQUAL_UINT(2, Jacdac.printDevices(out));
    TEST_ASSERT_EQUAL_STRING(
        "e031165675cb77ef Light Sensor\nf09666b4eb3f157c ? 10fa29c9 1473a263\n", out.text.c_str());
}

static void test_print_devices_names_the_climate_action_kit() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice moisture("a1b2c3d4e5f60718", {0x1D4AA3B3});
    moisture.product(0x33E0AA89);
    FakeJacdacDevice solar("b1b2c3d4e5f60718", {LIGHT_LEVEL});
    solar.product(0x3BEB0497);
    FakeJacdacDevice sonar("c1b2c3d4e5f60718", {0x141A6B8A});
    sonar.product(0x373AABF1);
    line.plug(moisture);
    line.plug(solar);
    line.plug(sonar);
    Captured out;
    TEST_ASSERT_EQUAL_UINT(3, Jacdac.printDevices(out));
    TEST_ASSERT_EQUAL_STRING(
        "a1b2c3d4e5f60718 Moisture Sensor\nb1b2c3d4e5f60718 Solar Sensor\n"
        "c1b2c3d4e5f60718 Sonar Sensor\n",
        out.text.c_str());
}

static void test_print_devices_names_the_other_modules_of_the_climate_action_kit() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice dial("a2b2c3d4e5f60718", {0x1473A263, 0x10FA29C9});
    dial.product(932148851);
    FakeJacdacDevice touch("b2b2c3d4e5f60718", {0x1473A263});
    touch.product(1064434129);
    FakeJacdacDevice lights("c2b2c3d4e5f60718", {0x1609D4F0});
    lights.product(1054009247);
    FakeJacdacDevice spots("d2b2c3d4e5f60718", {0x126C4CB2, 0x126C4CB2, 0x126C4CB2});
    spots.product(1000568338);
    for (FakeJacdacDevice* d : {&dial, &touch, &lights, &spots}) {
        line.plug(*d);
    }
    Captured out;
    TEST_ASSERT_EQUAL_UINT(4, Jacdac.printDevices(out));
    TEST_ASSERT_EQUAL_STRING(
        "a2b2c3d4e5f60718 Dial Button\nb2b2c3d4e5f60718 Touch Sensor\n"
        "c2b2c3d4e5f60718 LED Lights\nd2b2c3d4e5f60718 Line Sensor\n",
        out.text.c_str());
}

static void test_print_devices_retries_a_missing_product_id() {
    FakeJacdacLine line;
    fresh(line);
    FakeJacdacDevice rotary("f09666b4eb3f157c", {ROTARY, BUTTON});
    line.plug(rotary);
    Captured first;
    Jacdac.printDevices(first);
    rotary.product(984959466);
    Captured second;
    Jacdac.printDevices(second);
    TEST_ASSERT_EQUAL_STRING("f09666b4eb3f157c Rotary Button\n", second.text.c_str());
}

static void test_all_finite_rejects_nan_and_infinity() {
    TEST_ASSERT_FALSE(jacdacAllFinite({1, 0, 0, NAN}));
    TEST_ASSERT_FALSE(jacdacAllFinite({NAN}));
    TEST_ASSERT_FALSE(jacdacAllFinite({INFINITY, 1}));
    TEST_ASSERT_TRUE(jacdacAllFinite({1, 2.5f, 0, 0, 255}));
}

static void test_j01_before_logger_ready_is_said_once() {
    FakeJacdacLine line;
    fresh(line);
    Jacdac.setLogger(nullptr);  // as before Serial.begin(): the line is dropped
    DemoModule obj;
    obj.isConnected();
    Jacdac.setLogger(capture);
    obj.isConnected();
    TEST_ASSERT_EQUAL_INT(0, count(logged, "(J01)"));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_missing_module_prints_j01_once);
    RUN_TEST(test_silent_chain_names_the_charger);
    RUN_TEST(test_chain_that_goes_off_names_the_charger);
    RUN_TEST(test_other_modules_heard_no_charger);
    RUN_TEST(test_unplugged_during_get);
    RUN_TEST(test_numbers_pick_devices_sorted_by_id);
    RUN_TEST(test_binding_is_durable);
    RUN_TEST(test_lost_object_takes_a_free_one);
    RUN_TEST(test_lost_object_binds_again_when_its_module_returns);
    RUN_TEST(test_unplugged_module_is_kept_for_its_object);
    RUN_TEST(test_replugged_module_wins_over_a_free_one);
    RUN_TEST(test_object_destroyed_without_its_module_frees_it);
    RUN_TEST(test_holders_do_not_pile_up_when_modules_change);
    RUN_TEST(test_number_past_the_modules_takes_nothing);
    RUN_TEST(test_number_of_a_held_module_takes_the_first_free_one);
    RUN_TEST(test_same_number_same_device);
    RUN_TEST(test_j02_when_a_module_of_the_kind_is_ignored);
    RUN_TEST(test_no_j02_when_every_module_is_used);
    RUN_TEST(test_restart_reconfigures);
    RUN_TEST(test_replugged_module_is_reconfigured);
    RUN_TEST(test_restarted_as_another_kind_is_not_kept);
    RUN_TEST(test_restarted_as_another_kind_leaves_for_a_free_one);
    RUN_TEST(test_restarted_as_another_kind_is_free_for_that_kind);
    RUN_TEST(test_restarted_as_another_kind_is_free_when_an_object_left);
    RUN_TEST(test_exclusion);
    RUN_TEST(test_identify_sends_the_control_command);
    RUN_TEST(test_device_id_is_empty_without_the_module);
    RUN_TEST(test_print_devices_names);
    RUN_TEST(test_print_devices_names_the_climate_action_kit);
    RUN_TEST(test_print_devices_names_the_other_modules_of_the_climate_action_kit);
    RUN_TEST(test_print_devices_retries_a_missing_product_id);
    RUN_TEST(test_all_finite_rejects_nan_and_infinity);
    RUN_TEST(test_j01_before_logger_ready_is_said_once);
    return UNITY_END();
}
