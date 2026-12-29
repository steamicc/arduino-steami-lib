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
| `JacdacServo(number = 0, output = 1)` | Servo (kit B) | `setAngle(degrees)` |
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
- The Magnet Sensor tells when a magnet comes and goes: `wasDetected()` is true once per arrival
  since the last call, even during a `delay()`.
- The Env Sensor and the Accelerometer sleep after a power-up. The library wakes them at the first
  call, which then takes about 0.2 s, and again if the module restarts.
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
  lets its arm go. At the next call of a method of its object (any of them, `isConnected()` too),
  the library writes it again:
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
  - Two objects on the same module each write their own image or angle again, at their own next
    call: the module gets the one of the object called last, not the last one asked.

  Nothing is written while the sketch does not call the object: a ring filled once stays dark
  after a restart until its next call. The image goes back at each restart, as often as the
  module restarts and the sketch calls the object.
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
- The four classes of the Climate Action Kit follow the Jacdac specification and the
  [catalogue of modules](https://github.com/microsoft/jacdac/tree/main/devices/forward-education);
  they have not been tried on the real modules yet. The library wakes them as it does the Env
  Sensor: the first call takes at least 0.2 s. A sensor that tells that it is not ready after
  0.5 s gives `NAN`, and is asked again at the next call.
- `JacdacMoistureSensor::moisture()` gives the scale of the sensor, not a share of water in the
  soil. `JacdacSonarSensor::distance()` is in centimetres, where MakeCode gives metres.
- `JacdacPhSensor` follows the Jacdac specification and catalogue too, and has not been tried on the
  real module yet. The library does not calibrate the probe: check `ph()` in a buffer solution of
  known pH before trusting it.
- The library only compares the services of the modules: `JacdacSolarSensor` and
  `JacdacLightSensor` accept the same modules; likewise for `JacdacSonarSensor` and
  `JacdacUltrasonicSensor`, and for the Dial Button, the Touch Sensor and the LED Lights with the
  Rotary Button, the Keycap Button and the RGB Ring. With both modules on the bus, each object takes the first free one, in
  the order of the device identifiers: check which with `deviceId()` and `Jacdac.printDevices()`.
- `JacdacLineSensor` numbers its spots 1, 2 and 3 in the order of the module. `isBright(spot)` is
  true from 50 % of light sent back: a bright surface, not a black line. Without the module,
  `read()` gives three `NAN` and `isBright()` is false.
- By their services, three modules of the Climate Action Kit use a class of the kit A:
  `JacdacRotaryButton` for the Dial Button, `JacdacKeycapButton` for the Touch Sensor,
  `JacdacRgbRing` for the LED Lights. The real ones were not tried. On the real Dial, check the
  direction: the MakeCode extension of the kit takes a falling position as clockwise.
- Do not plug the Breakout Board of the Climate Action Kit: it has its own battery, and nothing
  says yet that its supply can be joined to that of the STeaMi.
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
| J01 | The module is not on the Jacdac bus. |
| J02 | Several modules of that kind are on the bus; the message says which one is used. |
| J04 | `choose()` waits for a module of its kind that no other object holds. |
| J05 | The module needs kit B's Power module, and none is on the bus. |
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

## Differences from MicroPython

The same classes and the same behaviour, with these changes for C++:

1. Colours are three `float` arguments: `fill(r, g, b)` and `setPixel(i, r, g, b)` instead of a
   tuple.
2. `choose()` is a method of an object declared beforehand, and returns `true` once bound
   (`false` after its timeout): `left.choose("...")` instead of `left = KeycapButton.choose(...)`.
   A time limit of 0 means no limit, where `timeout_ms=0` gives up after one look at the bus.
3. The J01, J02, J04, J05 and J06 lines go to a logger, `Serial` by default (`Jacdac.setLogger()`).
4. `Jacdac.printDevices(Print&)` instead of `jacdac.devices()`.
5. Background listening runs in the DMA interrupts (every half ring), with no hardware timer: presses
   made during a `delay()` are kept.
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
board, which takes about 0.5 ms. The library defines `HAL_SYSTICK_Callback()` for that. A sketch
or library that needs it defines `STEAMI_JACDAC_NO_SYSTICK_CALLBACK` and calls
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
