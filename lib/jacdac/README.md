# Jacdac

Arduino/C++ client for the Jacdac modules of the KittenBot kits A and B, and for those of
the Climate Action Kit (Forward Education), plugged into the Jacdac connector of the STeaMi board.
One class per module, named after it; the library finds the module on the bus by itself.
Same API as the MicroPython
[`jacdac`](https://github.com/steamicc/micropython-steami-lib/tree/main/lib/jacdac) package of
micropython-steami-lib, in camelCase.

```cpp
#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

JacdacLightSensor sensor;
JacdacRgbRing ring;

void setup() {
    Serial.begin(115200);
}

void loop() {
    ring.fill(0, 0, sensor.lightLevel() * 255 / 100);
    delay(100);
}
```

Design:
[docs/superpowers/specs/2026-12-15-jacdac-design.md](https://github.com/steamicc/micropython-steami-lib/blob/main/docs/superpowers/specs/2026-12-15-jacdac-design.md)
(micropython-steami-lib).

## Hardware

- Jacdac connector of the STeaMi board: one data line, half duplex, 1 Mbaud.
- `JACDAC_DATA_TX` (PB6) and `JACDAC_DATA_RX` (PB7) of USART1, tied together on the board; TX is
  open drain at rest. USART1 is in single-wire mode: it sends and listens through PB6, and
  releases it by itself when it sends nothing; PB7 is only read as a pin.
- Reception by DMA1 channel 2 (channel 1 belongs to the microphone), into a 512-byte ring.
- Transmission by DMA1 channel 3, the end pulse of a frame by the break of the USART.
- STeaMi releases: V1c (tested); V1a and V1b on a best-effort basis.

Two frames of the board are never less than 1 ms apart: real modules restart when a frame of
the board starts sooner after its previous one. A sketch that sends many commands in a row
therefore sends fewer than 1,000 of them a second (about 750 for the short ones). A frame of a
module, an answer for example, adds no wait of its own.

## Modules

| Class | Module | Methods |
| --- | --- | --- |
| `JacdacKeycapButton(number = 0)` | Keycap Button | `isPressed()`, `wasPressed()`, `wasReleased()`, `getPresses()` |
| `JacdacLightSensor(number = 0)` | Light Sensor | `lightLevel()`: percent, 0 to 100 |
| `JacdacMagnetSensor(number = 0)` | Magnet Sensor | `strength()`: percent, 0 to 100 (0 below about 12 %); `isDetected()`, `wasDetected()` |
| `JacdacRotaryButton(number = 0)` | Rotary Button | `position()`: clicks, 20 per turn, counting up clockwise; and the Keycap Button methods |
| `JacdacSlider(number = 0)` | Slider | `position()`: percent, 0 to 100 |
| `JacdacRgbRing(number = 0)` | RGB Ring | `fill(r, g, b)`, `clear()`, `setPixel(i, r, g, b)`, `show()`, `setBrightness(percent)`, `numPixels()` |
| `JacdacEnvSensor(number = 0)` | Env Sensor (kit B) | `temperature()`: °C; `humidity()`: percent |
| `JacdacUltrasonicSensor(number = 0)` | Ultrasonic Sensor (kit B) | `distance()`: centimetres |
| `JacdacAccelerometer(number = 0)` | Accelerometer (kit B) | `read()`: a `JacdacForces` (`x`, `y`, `z`) in g; `x()`, `y()`, `z()`, `strength()`; `wasGesture(gesture)` |
| `JacdacRelay(number = 0)` | Relay (kit B) | `on()`, `off()`, `isOn()` |
| `JacdacHaptic(number = 0)` | Haptic Output (kit B) | `vibrate(ms, percent = 100)`: at most 10 s; `vibrate(0)` stops |
| `JacdacServo(number = 0, output = 1)` | Servo (kit B), Breakout Board (Climate Action Kit) | `setAngle(degrees)`; `output` is 1 or 2, or 3 on the Breakout Board |
| `JacdacRgbStrip(number = 0, length = 0)` | RGB Strip (kit B) | the `JacdacRgbRing` methods |
| `JacdacPowerModule()` | Power (kit B) | `status()`, `wasOverloaded()` |
| `JacdacMoistureSensor(number = 0)` | Moisture Sensor (Climate Action Kit) | `moisture()`: percent, from dry (0) to wet (100) |
| `JacdacSolarSensor(number = 0)` | Solar Sensor (Climate Action Kit) | `lightLevel()`: percent, 0 to 100 |
| `JacdacSonarSensor(number = 0)` | Sonar Sensor (Climate Action Kit) | `distance()`: centimetres |
| `JacdacLineSensor(number = 0)` | Line Sensor (Climate Action Kit) | `read()`: a `JacdacLineSpots` (`spot1`, `spot2`, `spot3`), the light sent back in percent; `isBright(spot)` |
| `JacdacPhSensor(number = 0)` | pH Sensor (Forward Education) | `ph()`: 7 is neutral, less is acidic, more is basic |
| `JacdacRotaryButton`, `JacdacKeycapButton`, `JacdacRgbRing` | Dial Button, Touch Sensor, LED Lights (Climate Action Kit) | as for the kit A |

Every module class also has `isConnected()`, `identify()` (the module blinks its status LED, if
it has one) and `deviceId()` (a `String`, empty without the module).
`Jacdac.printDevices(Serial)` prints the modules on the bus and returns how many it printed.

- Button presses are heard in the background from the first call of one of the object's methods
  on, as with the board's own buttons: `wasPressed()` and `wasReleased()` are true once per press
  or release since the last call, and `getPresses()` gives the presses since its last call (at
  most 255). A press made during a `delay()` counts; call `isConnected()` in `setup()` in a
  sketch that waits before it reads the button.
- A read reuses the answer of the module for 50 ms: a value is at most 50 ms old, and a sketch
  that reads at each turn of `loop()` asks for each value 20 times a second at most (20 GET a
  second per register of each service). `isPressed()` in a tight loop can so miss a press shorter
  than 50 ms; `wasPressed()`, `getPresses()` and the other events are heard in the background and
  miss nothing.
- Declare the module objects globally (or `static`). An object created inside `loop()` misses
  presses, since it listens from its first call. It also prints its `J01` line at each turn when
  the module is missing, or its `J02` line when several modules fit.
- Colours are three numbers, red, green and blue, 0 to 255; values out of range are clamped.
- `fill()` and `clear()` light the ring at once; `setPixel()` changes a buffer that `show()`
  sends.
- Once the first module object is used, the status LED of the modules blinks briefly twice a
  second: they hear the board. A slow glow means that a module does not hear it.
- The ring starts at about 10 % brightness, and its LED current is capped (60 mA shared between
  the rings): the connector gives 100 mA in all.
- Several modules of the same kind: `JacdacRgbRing ring0(0)` and `JacdacRgbRing ring1(1)` are two
  rings, taken in the order of their device identifiers. An object keeps its module as long as it
  answers. A number past the modules on the bus gives a missing module (J01) until enough modules
  are plugged. Two objects declared with the same number use the same module: both hear its
  events, and the module stays held until the last of them is gone.
- Events (presses, gestures, a magnet coming) reach 4 objects per module service at most. A fifth
  one hears nothing until one of the four is destroyed.
- A module sends each event several times, and the library drops the copies by the count of the
  event. A module that restarts counts from 1 again: an event sent more than 200 ms after the last
  one heard is no copy and is taken whatever its count, so a press made between the restart of a
  module and its announce is not lost. To know when an event was sent, the library uses its last
  read of the bus.
- The Magnet Sensor tells when a magnet comes and goes: `wasDetected()` is true once per arrival
  since the last call, even during a `delay()`.
- The Env Sensor and the Accelerometer sleep after a power-up. The library wakes them at the first
  call, which then takes about 0.2 s, and again if the module restarts.
- Asleep, some sensors answer 0. A sensor that tells its status is therefore asked it before a 0 is
  given: a sensor that has just restarted is woken, and the call gives its first true measure, or
  `NAN` if it still sleeps.
- `JacdacAccelerometer::read()` wakes a module that restarted, which takes about 0.2 s, and gives
  `NAN` for each axis while it still sleeps. Three zeros are a true reading: a free fall.
- `JacdacAccelerometer` is the Jacdac module; the accelerometer of the board is
  `SteamiAccelerometer`. `wasGesture(gesture)` is true once if the gesture was made since the last
  call, even during a `delay()`. The gestures are `JacdacGesture::SHAKE`, `FREEFALL`, `TILT_UP`,
  `TILT_DOWN`, `TILT_LEFT`, `TILT_RIGHT`, `FACE_UP`, `FACE_DOWN`, and `FORCE_2G`, `FORCE_3G`,
  `FORCE_6G`, `FORCE_8G` for a force above that value.
- The axes of the Accelerometer are those of the micro:bit, for a module held with its text
  readable: flat with the components up gives z = -1 g and `FACE_UP`, the left edge down gives
  x = -1 g and `TILT_LEFT`, the bottom edge down gives y = 1 g and `TILT_UP`. The KittenBot module
  itself uses other axes and names, which the library corrects.
- A module that restarts forgets what the board wrote to it: a ring or a strip goes dark, a servo
  lets its arm go. The library writes it again in two ways: by itself in the background, as soon
  as it sees the module announce its restart (see below), and at the next call of a method of its
  object (any of them, `isConnected()` too), this time waiting for the answers of the module.
  What is written at the next call:
  - `JacdacRgbRing` and `JacdacRgbStrip`: the brightness and the LED current cap, then the image
    last shown by `fill()`, `clear()` or `show()`, not the pixels changed by `setPixel()` since.
    The pixels wait for the cap to be acknowledged. The image follows the object to another
    module only if it has the same number of LEDs.
  - `JacdacServo`: the last angle, then the switching on of the output. Only on the module that
    got that angle, also when it was unplugged and plugged back: the arm of a module plugged in
    its place does not move before the next `setAngle()`.
  - `fill()`, `clear()`, `show()` and `setAngle()` send the new image or angle alone, without
    the old one first. Any other method called first after the restart, `setPixel()` too, writes
    the old one: a sketch that calls `setPixel()` then `show()` sends the old image, then the new
    one.
  - A new image or angle asked while the module is unplugged is lost, and the old one is
    forgotten: nothing is written when the module comes back, until the next `fill()`, `show()`
    or `setAngle()`.
  - An image or an angle that the module does not acknowledge is written again at the next call.
  - Two objects on the same ring, strip or servo output: only the image or the angle asked last
    is written again. The object whose image or angle was replaced by the other one forgets it:
    its next call after a restart writes the settings, not its old image, and does not move the
    arm. The brightness is the one asked last for that ring or strip, by either object: after
    a restart the next call of either object writes that one, not an older one of its own.
    Only an object that shows an image (`fill()`, `clear()`, `show()`) replaces the image of
    the other one. A second object created later, whose first call is `numPixels()` or
    `setBrightness()`, writes the brightness asked last (before its own, for `setBrightness()`)
    and leaves the image where it is.

  In the background, without any call of the sketch (a ring filled once in `setup()`, a sketch
  waiting in `delay()`):
  - The same writes in the same order, for the ring, the strip and the servo: the brightness, the
    LED current cap, the image; the angle, then the switching on of the output, also after
    several `setAngle()`. Always the whole list from its first write: never the pixels without
    the cap before them, never the output switched on without its angle before. The Env Sensor,
    the Accelerometer and the other sensors that sleep are woken too, so their gestures are heard
    before the next call.
  - The last value asked: the image last shown, the last angle, the brightness last given to
    `setBrightness()`, also when it was given while the module was unplugged.
  - The length of a strip is written first, but only when a call had to write it to that module
    (the module had another length than the one given to the object). A module that already had
    the right length is never written it, in the background either.
  - **Never the relay, never the vibration motor**, whatever the sketch did before.
  - Only to the same module, when it restarts or is plugged back; never to a module plugged in its
    place, which waits for the next call (its number of LEDs is not known before). Nothing can be
    asked in the background: a strip whose object was given no length gets its image as it was
    shown, even if the module came back with another length.
  - The LED current cap written is the present share. A ring or a strip that was unplugged while
    a call shared the budget again between the others gets **nothing** in the background when it
    comes back: it waits for the next call of its object, which shares the budget again first.
    Unplugged and plugged back without any call to a ring or strip object in between, it still
    has its share and is written again.
  - One frame every 50 ms, the first one 50 ms at the earliest after the board read the announce
    of the restart, never inside a frame nor while an answer is awaited. A method of a ring, a
    strip or `setAngle()` is never cut either, nor is a measure of the accelerometer, of one spot
    of the line sensor, or of the Env, moisture, pH, solar, sonar and ultrasonic sensors. Between
    two exchanges of another method (the Light Sensor, the Magnet Sensor or the Slider that looks
    for its module, then reads it), one of these frames may leave: the exchange that follows
    waits for 1 ms after it, and its answer is not changed. The board reads the announce within
    0.5 s when the sketch calls nothing, so the image is back about 0.2 to 0.7 s after it.
  - Before each of these frames the board checks that the module is still on the bus and still
    announces the same service at the same place. If not, what was kept for it is forgotten until
    the next call of the object.
  - These frames are not acknowledged: one lost is not sent again before the next call of the
    object, but for a frame whose start gap was stretched by an interrupt, sent once more. A cap or an angle lost while the frame after it arrives leaves the image at the cap of
    the module, or the output on at the angle of the module, until that call.
  - Ring, strip and sensors: what a call could not write, because the module did not acknowledge
    it (a module still deaf just after its restart, for example), is written in the background
    50 ms later, with or without a restart: the whole list again, the cap before the pixels,
    also when a replay had already sent its first frames. It does not wait for the 2 s below,
    and the replay of a restart announced after it does not wait for these frames either: it
    leaves 50 ms after the announce is read. They do not shorten the 2 s either: after the
    replay of a restart, the next one leaves no earlier than 2 s after its last frame, whatever
    was written again in between.
  - **Servo: never.** An angle or a switching on that the module did not acknowledge is not
    written in the background: the servo stays off, and the next call of the object tries
    again. The background sets the angle and switches the output on only when a module that had
    acknowledged both restarts. What remains: these two frames are not acknowledged, so if the
    one of the angle is lost and the other one arrives, the output is on at the angle of the
    module until the next call. With two objects on one output, an angle or a switching on not
    acknowledged takes the older angle of the other object out too: nothing is written to that
    output in the background until a call is acknowledged. The same for an angle asked while
    the module is unplugged, when the object was bound to that output before. An object that
    never was cannot tell which output it means: the older angle is taken out only if it is the
    only servo angle kept for a module that is no longer on the bus (it is then taken out
    whatever the output of that object). With several, all are left and written again when
    their module comes back; the angle of a module that is there is never taken out this way.
  - A module that restarts again less than 2 s after it was written to in the background (a bad
    contact when it is plugged, for example) is not forgotten: it is written again 2 s after the
    last of these frames, the whole list. A restart in the middle of a replay stops it, and the
    whole list is sent 2 s later.
  - Three times in a row at most. A module that restarts each time it gets its image or its
    angle (not enough current) would otherwise restart for ever: after three replays without a
    call of the object in between, the module is left as it is until the sketch calls the object.
    Only a call whose writes the module all acknowledges starts the count again: the settings
    and the image of a ring or a strip, the wake-up of a sensor, the angle and the switching on
    of a servo. Settings acknowledged before an image that is not do not start it again: a ring
    that never acknowledges its image is written again three times in a row at most, however
    often the sketch calls. What a call wrote without an acknowledgement, written again in the
    background, is one of the three.
  - A new image or angle asked after the restart wins: what was queued for the old one is given
    up, also in the middle of it.
  - An object destroyed is forgotten, with everything that was kept or queued for it: settings,
    image, angle, wake-up of a sensor. Nothing of it is written any more.
  - The next call of the object after a background replay still writes everything again: the
    module gets its settings, its image or its angle a second time, with no visible effect (the
    same image, the same angle).
  - Unlike MicroPython, where the background task goes on once the program has ended, a sketch
    never ends: the background lives as long as the objects do. A local object that goes out of
    scope takes its image or its angle with it, where MicroPython keeps writing those of an
    object dropped without `release()`.
  - One state is kept per service of a module. Two objects on the same ring, strip or servo
    output: the image or the angle asked last is written again, once, and never the one it
    replaced. If the object whose image was replaced then only changes the brightness, the ring
    is written that brightness and the image it shows, the one of the other object. Once that
    other object is destroyed its image is forgotten, as for any object: the settings alone.
    A brightness asked while the module is unplugged is kept only from the object that showed
    the last image.
  - Known limit: two restarts between two announces of a module (less than 0.5 s apart) are
    seen as one, and a restart whose first announce is lost may not be seen. If the second one
    falls in the middle of a replay, the frames left are sent to a module that forgot the first
    ones.
- `JacdacRelay::isOn()` reads the module. A relay that restarts opens its contact, and the
  library never closes it again by itself (it would switch a circuit on that nobody asked for at
  that moment): the sketch closes it again if it needs to. KittenBot gives 5 V and 1 A at most
  for the contact: never the mains.
- `JacdacHaptic::vibrate()` does not wait for the end of the vibration. A vibration cut by a
  restart is never played again.
- The Servo module drives two servos: `JacdacServo(0, 1)` and `JacdacServo(0, 2)`, one object each.
- `JacdacRgbStrip` waits for the module to acknowledge each image, as `JacdacRgbRing` does, and
  sends a lost one again.
- `JacdacRgbStrip(0, 10)` tells the module that the strip has 10 LEDs; without a length, the module
  keeps its own setting. The module drives 32 LEDs at most: a longer length becomes 32, without a
  message, and `numPixels()` tells it. The LED current cap is shared with the rings.
- `JacdacPowerModule::status()` is `"POWERING"`, `"OVERLOAD"`, `"OVERPROVISION"` (another source
  already feeds the bus), `"DISALLOWED"`, or empty without a module. `wasOverloaded()` is true once
  if an overload happened since the last call. There is no way to switch the module off: when it
  feeds the chain alone it would cut itself too, until its charger is unplugged and plugged in
  again.
- The Ultrasonic Sensor of the kit B does not stay on the bus of the STeaMi yet: it goes silent
  after a moment, and `distance()` gives `NAN`. See
  [issue 866](https://github.com/steamicc/micropython-steami-lib/issues/866).
- The seven modules of the Climate Action Kit were tried on a V1c board. See
  [issue 608](https://github.com/steamicc/arduino-steami-lib/issues/608) for the measures. The
  library wakes the Moisture, Solar, Sonar and Line Sensors as it does the Env
  Sensor: the first call takes at least 0.2 s. A sensor that tells that it is not ready after
  0.5 s gives `NAN`, and is asked again at the next call.
- `JacdacMoistureSensor::moisture()` follows the height of the probe that is wet, and not in a
  linear way. In water it gave 0 % at a quarter of the probe, about 59 % at half and 70 % up to the
  mark. It is not a share of water: push the probe in up to the mark, and compare with values read
  in the same soil.
- `JacdacSonarSensor::distance()` is in centimetres, where MakeCode gives metres. It jumps from one
  reading to the next: from 42 to 54 cm for a box at 50 cm. Read it several times and keep the
  middle value. Without an echo, and just after the module is plugged in, it can give several
  metres.
- `JacdacPhSensor` follows the Jacdac specification and catalogue too, and has not been tried on the
  real module yet. The library does not calibrate the probe: check `ph()` in a buffer solution of
  known pH before trusting it.
- The library only compares the services of the modules: `JacdacSolarSensor` and
  `JacdacLightSensor` accept the same modules; likewise for `JacdacSonarSensor` and
  `JacdacUltrasonicSensor`, and for the Dial Button, the Touch Sensor and the LED Lights with the
  Rotary Button, the Keycap Button and the RGB Ring. With both modules on the bus, each object takes the first free one, in
  the order of the device identifiers: check which with `deviceId()` and `Jacdac.printDevices()`.
- `JacdacLineSensor` numbers its spots 1, 2 and 3 from left to right, seen from above with the
  spots at the front. The board of the module names them differently: `IR2`, `IR1` and `IR3`. The
  module only answers 0 or 100 %: 100 over a bright surface, 0 over a black line **or with nothing
  in front**. A lifted sensor therefore sees black everywhere. Without the module, `read()` gives
  three `NAN` and `isBright()` is false.
- By their services, three modules of the Climate Action Kit use a class of the kit A:
  `JacdacRotaryButton` for the Dial Button, `JacdacKeycapButton` for the Touch Sensor,
  `JacdacRgbRing` for the LED Lights. One full turn of the Dial clockwise adds 20 to `position()`.
- The Breakout Board of the Climate Action Kit has its own battery. Join it to the STeaMi with a
  Jacdac cable **without the 5 V wire** only, each board on its own supply, and never insert the
  STeaMi into its edge connector: the 3.3 V supplies of the two boards would be joined, and the
  Jacdac pin of that connector is not the one of the STeaMi. Joined with that cable,
  it shows three servo outputs and a relay for the pump: `JacdacServo(0, 1)` to `JacdacServo(0, 3)`
  and `JacdacRelay()` drive them. Its servos turn from 0 to 270 degrees. It needs no Power module.
  The board was tried in MicroPython only, without port M (output 2) nor a real pump.
- Do not plug the servos of the Climate Action Kit into the Jacdac chain either. Their plug fits,
  but they are plain servos made for the motor ports of the Breakout Board. On the chain, one of
  them moved wildly although no sketch drove it, and the library cannot see it.
- Two buttons or two sliders: `choose(text)` binds an object to the module the student touches.
  It prints the text, then waits for a press (a press or a turn on the Rotary Button, a move on
  the Slider) on a module no other object holds, even when only one is plugged in:

  ```cpp
  JacdacKeycapButton left;
  JacdacKeycapButton right;

  void setup() {
      Serial.begin(115200);
      left.choose("Press the left button");
      right.choose("Press the right button");
  }
  ```

  It waits as long as it takes and reminds every 5 s while no free module of the kind is on the
  bus (J04); `choose(text, 10000)` gives up after 10 s, returns `false`, and the object then
  behaves as a missing module. A time limit of 0 means no limit, as without one. The press that
  made the choice is not told afterwards by `wasPressed()`, `wasReleased()` or `getPresses()`.

## Missing module

A sketch never stops because a module is missing or unplugged: reads give `NAN` (printed `nan`),
actions do nothing, and one line is printed per object:

| Code | Meaning |
| --- | --- |
| J01 | The module is not on the Jacdac bus. For a Power module, a servo, a relay or an LED strip, the message also says when no module at all is heard: the Power module may have lost its charger, which switches off the whole chain. |
| J02 | Several modules of that kind are on the bus; the message says which one is used. |
| J04 | `choose()` waits for a module of its kind that no other object holds. |
| J05 | The module needs kit B's Power module, and none is on the bus. Never printed for the Breakout Board, which has its own supply. |
| J06 | The Servo module does not have the output asked for. |

Methods that take numbers ignore a call with a `NAN` value, so
`ring.fill(0, 0, sensor.lightLevel())` does nothing while the sensor is unplugged. (J03 exists
only in MicroPython: it is about precompiled `.mpy` files.)

The lines go to `Serial` once `Serial.begin()` has been called (before, they are lost).
`Jacdac.setLogger(function)` sends them elsewhere, for example to the screen:

```cpp
void toScreen(const char* line) { /* draw the line */ }

void setup() {
    Jacdac.setLogger(toScreen);
}
```

## Power

The connector supply is always on and has no current limiter. Servos, relays, LED strips and
several rings need kit B's Power module.

When every module goes off at once, look at the chain before the program:

- A Power module in the chain **without its charger** switches off the other modules too. Plug
  its charger in, or take it out of the chain.
- The bare pads of two modules that touch can short the supply, and the Power module then cuts
  the chain. Keep the modules apart, on a surface that does not conduct. After a cut, separate
  the modules, then switch the Power module on again.

## Differences from MicroPython

The same classes and the same behaviour, with these changes for C++:

1. Colours are three `float` arguments: `fill(r, g, b)` and `setPixel(i, r, g, b)` instead of a
   tuple.
2. `choose()` is a method of an object declared beforehand, and returns `true` once bound
   (`false` after its timeout): `left.choose("...")` instead of `left = KeycapButton.choose(...)`.
   A time limit of 0 means no limit, where `timeout_ms=0` gives up after one look at the bus.
3. The J01, J02, J04, J05 and J06 lines go to a logger, `Serial` by default (`Jacdac.setLogger()`).
4. `Jacdac.printDevices(Print&)` instead of `jacdac.devices()`.
5. Background listening runs in the DMA interrupts (every half ring, and every 0.5 s with the
   announce of the board), with no hardware timer: presses made during a `delay()` are kept. What
   a restarted module is written again goes out from the same interrupt.
6. `deviceId()` returns a `String`.
7. Gestures are values of `JacdacGesture` instead of strings.
8. An impossible servo output (neither 1 nor 2) prints J06 and does nothing, instead of raising an
   error.

## Interrupts

The DMA half and complete interrupts of DMA1 channel 2, at the lowest priority, read the line.
The library defines `DMA1_Channel2_IRQHandler()`. A sketch or library that needs that interrupt
for itself defines `STEAMI_JACDAC_NO_DMA_IRQ_HANDLER` (in `build_opt.h` or `build_flags`) and
calls `JacdacUartPort::handleDmaInterrupt()` from its own handler.

DMA1 channel 3 sends the frames. Its interrupt, at the top priority, lasts less than a
microsecond: when the last byte of a frame is handed to the USART, it arms the channel again to
write the break request of the USART, so the end pulse follows the last byte whatever the sketch
is doing. Real modules restart when the line stays idle 60 µs between two bytes or before the end
pulse; a handler of a lower priority cannot leave such a silence. A handler at the top priority
(0, the one of the system tick) or code that turns the interrupts off still can, if it lasts
that long. The library defines `DMA1_Channel3_IRQHandler()`. `STEAMI_JACDAC_NO_DMA_IRQ_HANDLER`
leaves it out too and leaves that interrupt off: frames still go out, but an interrupt can then
delay their end. A sketch that wants it back defines `DMA1_Channel3_IRQHandler()`, calls
`JacdacUartPort::handleSendInterrupt()` from it and enables `DMA1_Channel3_IRQn`.

The other interrupts stay on, except during the start pulse of a frame, about 12 µs: `tone()`
and the serial port keep working. Longer times with interrupts off are heard in a note of
`tone()` from about 20 µs per frame. This leaves one place where a handler of the sketch shows
on the line: between the start pulse and the first byte (60 µs), a handler makes that silence
longer by its own length. The modules bear it far better: nothing up to 130 µs, and a Slider
restarted 2 to 5 times in 120 frames from 230 µs on.

A module may still ignore a frame whose silence was made longer (Keycap buttons do, with up to
210 µs seen). So the board measures that silence at each frame. A read or a register write waits
30 ms for the answer of the module and makes three tries; when a try gets no answer and the
silence of its frame was longer than 100 µs, the frame is sent again without counting the try,
twice at most per call. A call that fails then takes 150 ms at most instead of 90 ms. A command
with acknowledgement keeps its three tries and no more: sent again, it could run twice. A command
without acknowledgement is sent once, and so is the announce of the board.

Every 500 ms the system tick raises the interrupt of DMA1 channel 2 to send the announce of the
board, which takes about 0.5 ms; the line is read there too, so a restart is seen while the
sketch calls nothing. After the restart of a ring, a strip, a servo or a sleeping sensor that has
its object, the tick raises it every 50 ms for the frames written again, one per interrupt (one
for a sensor, two for a servo, three for a ring, four for a strip given a length). Such a frame keeps the lowest priority interrupt for its length on the line, 10 µs per
byte (computed, not measured): about 0.5 ms for the image of a ring of 8 LEDs, 2.2 ms for 64
LEDs, 2.6 ms for a strip of 75 LEDs; the settings take 0.3 ms each. The other interrupts keep
running meanwhile, the sketch waits. The library defines `HAL_SYSTICK_Callback()` for that. A
sketch or library that needs it defines `STEAMI_JACDAC_NO_SYSTICK_CALLBACK` and calls
`JacdacUartPort::handleTick()` from its own.

## Frames shown to a web page

While the sketch runs, the [Jacdac dashboard](https://wiki.steami.cc/docs/software/preparer/tableau-de-bord-jacdac)
of the wiki shows the modules plugged on the board and the values that the sketch reads or writes.
The board only has to be connected by USB: nothing to add to the sketch.
The page reads the frames in the RAM of the board through the debug probe, and sends nothing to the
modules. The buffer is described in `src/JacdacBridge.h`. It lies in SRAM2A: 3 KB beside the tables
of the radio, none taken from the sketch.

The page only shows what passes on the line, and a sensor is read when the sketch asks for its value:
during a long `delay()`, a module plugged in still appears, but the values wait for the next read.

The page raises the interrupt of the segment LCD, which the board does not have, at the lowest
priority: the library defines `LCD_IRQHandler()`. While a page reads, the line is also read every 5 ms
from the interrupt of DMA1 channel 2, so event handlers may run more often from an interrupt.
Define `STEAMI_JACDAC_NO_USB_BRIDGE` (in `build_opt.h` or `build_flags`) to leave all this out.

## Footprint

The interrupts are always there, so a sketch that includes `STeaMi.h` without using a Jacdac module
still holds the bus: about 2.9 KB of RAM and, with the CRC table, about 1 KB of flash.

## Service classes

The module classes are built from one class per Jacdac service (`JacdacLightLevelService`,
`JacdacLedService`, `JacdacButtonService`, `JacdacRotaryEncoderService`,
`JacdacPotentiometerService`, `JacdacMagneticFieldLevelService`, `JacdacSoilMoistureService`,
`JacdacDistanceService`, `JacdacReflectedLightService`, `JacdacAcidityService` and those of the kit B), bound to a device and a service index, with
`get(reg, out, len)`, `set(reg, payload, len)` and `command(cmd, payload, len)`. They
are internal, and these three methods are protected: subclass a service class, or
`JacdacService`, and a module class, to reach a module the library does not know yet.
`get()` gives again a reply younger than 50 ms without asking the module, unless a `set()` of
the same register came in between. `get()` and `set()` make three tries of 30 ms, a single one
for a module that left its last call without answer until it announces itself again, and up to
two more for frames an interrupt delayed (see [Interrupts](#interrupts)). A command with
acknowledgement (`ackedCommand(cmd, payload, len)`) makes the same tries, without the two more.

## Examples

| Example | What it shows |
| --- | --- |
| `LightSensor` | the light level, twice a second |
| `RgbRing` | red, green, blue, then one pixel after the other |
| `LightToRing` | the more light, the bluer the ring |
| `KeycapButton` | presses counted during a `delay()` |
| `RotaryButton` | position and presses |
| `Slider` | the slider sets the blue of the ring |
| `MagnetSensor` | a magnet comes near, and its strength |
| `TwoButtons` | `choose()`: which button is left, which is right |
| `EnvSensor` | temperature and humidity, every 2 seconds |
| `Accelerometer` | the forces, and the gestures made with the module |
| `Relay` | the contact closes one second out of two |
| `Haptic` | stronger and stronger vibrations |
| `Servo` | the servo of output 1 turns back and forth |
| `RgbStrip` | a blue dot runs along the strip |
| `PowerModule` | the status of the Power module, and the overloads |
| `MoistureSensor` | the moisture of the soil, every second |
| `SolarSensor` | the light level, twice a second |
| `SonarSensor` | the distance of the object in front, twice a second |
| `UltrasonicSensor` | the same with the sensor of the kit B, which goes silent on the STeaMi for now |
| `LineSensor` | what the three spots see, bright or dark, five times a second |
| `PhSensor` | the pH of a liquid, every second |
| `Devices` | the modules on the bus, by name |
