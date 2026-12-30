# Changelog

All notable changes to this project will be documented in this file.
See [Conventional Commits](https://conventionalcommits.org) for commit guidelines.

## [0.111.5](https://github.com/steamicc/arduino-steami-lib/compare/v0.111.4...v0.111.5) (2026-12-30)

### Bug Fixes

* **board:** Count accented letters once in the texts of value(). ([#850](https://github.com/steamicc/arduino-steami-lib/issues/850)) ([57d4475](https://github.com/steamicc/arduino-steami-lib/commit/57d4475763f4485f25062ace776647b1e08b91ab))

## [0.111.4](https://github.com/steamicc/arduino-steami-lib/compare/v0.111.3...v0.111.4) (2026-12-30)

### Bug Fixes

* **board:** Never cut the value shown by RadioMessages. ([#848](https://github.com/steamicc/arduino-steami-lib/issues/848)) ([c01a921](https://github.com/steamicc/arduino-steami-lib/commit/c01a921f089f2d185980c1f045882241eb646948))

## [0.111.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.111.2...v0.111.3) (2026-12-30)

### Bug Fixes

* **board:** Keep the receive icon on screen in RadioMessages. ([#845](https://github.com/steamicc/arduino-steami-lib/issues/845)) ([ac6dea4](https://github.com/steamicc/arduino-steami-lib/commit/ac6dea46f911a91749341237dd7107799cd9277a)), closes [#844](https://github.com/steamicc/arduino-steami-lib/issues/844)
* **board:** Run the internal I2C bus at 100 kHz again. ([#846](https://github.com/steamicc/arduino-steami-lib/issues/846)) ([9860dd9](https://github.com/steamicc/arduino-steami-lib/commit/9860dd901c2607db25caeb50390acac8b5ccdaf9))

## [0.111.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.111.1...v0.111.2) (2026-12-30)

### Bug Fixes

* **board:** Free the internal I2C bus after a failed transfer. ([#843](https://github.com/steamicc/arduino-steami-lib/issues/843)) ([027f065](https://github.com/steamicc/arduino-steami-lib/commit/027f065ef833ccaffeec64c7908cbb91311fb900))

## [0.111.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.111.0...v0.111.1) (2026-12-30)

### Bug Fixes

* **board:** Make the radio icons readable on a 128 px screen. ([#838](https://github.com/steamicc/arduino-steami-lib/issues/838)) ([77a338f](https://github.com/steamicc/arduino-steami-lib/commit/77a338fcd907133fae97bbbafe1ce997ae6cf100)), closes [#827](https://github.com/steamicc/arduino-steami-lib/issues/827)

# [0.111.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.110.1...v0.111.0) (2026-12-30)

### Features

* **jacdac:** Name the charger when a Power chain is silent. ([#837](https://github.com/steamicc/arduino-steami-lib/issues/837)) ([ecbf76a](https://github.com/steamicc/arduino-steami-lib/commit/ecbf76a9b3afc1096a4b76d8a8480d1faff4bef6))

## [0.110.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.110.0...v0.110.1) (2026-12-30)

### Bug Fixes

* **board:** Draw larger values on the V1c. ([#835](https://github.com/steamicc/arduino-steami-lib/issues/835)) ([9e7b01f](https://github.com/steamicc/arduino-steami-lib/commit/9e7b01f221f48c2ff55c0ffadd0099b36b806268)), closes [#834](https://github.com/steamicc/arduino-steami-lib/issues/834)

# [0.110.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.109.2...v0.110.0) (2026-12-29)

### Features

* **jacdac:** Support the Breakout Board of the Climate Action Kit. ([#819](https://github.com/steamicc/arduino-steami-lib/issues/819)) ([65787f7](https://github.com/steamicc/arduino-steami-lib/commit/65787f715f572a00e105c1049d6f1798bfc05bb3))

## [0.109.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.109.1...v0.109.2) (2026-12-29)

### Bug Fixes

* **vl53l1x:** Let the previous measure end before new settings. ([#813](https://github.com/steamicc/arduino-steami-lib/issues/813)) ([9a06897](https://github.com/steamicc/arduino-steami-lib/commit/9a06897ddbf42f9f4b53397f941b4312d9eecf81))

## [0.109.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.109.0...v0.109.1) (2026-12-29)

### Bug Fixes

* **apds9960:** Forget a gesture cancelled by a still hand. ([#809](https://github.com/steamicc/arduino-steami-lib/issues/809)) ([a5a684d](https://github.com/steamicc/arduino-steami-lib/commit/a5a684d2482343f0ed415773d0f0401ee4ca1a73))

# [0.109.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.108.13...v0.109.0) (2026-12-29)

### Features

* **vl53l1x:** Add setContinuous() and tell a missing measure. ([#808](https://github.com/steamicc/arduino-steami-lib/issues/808)) ([ba2ddad](https://github.com/steamicc/arduino-steami-lib/commit/ba2ddaddb9708f6f94df571a3861f2212288121c))

## [0.108.13](https://github.com/steamicc/arduino-steami-lib/compare/v0.108.12...v0.108.13) (2026-12-29)

### Bug Fixes

* **wsen-pads:** Refuse a wrong rate and set the low noise at rest. ([#807](https://github.com/steamicc/arduino-steami-lib/issues/807)) ([ede54e0](https://github.com/steamicc/arduino-steami-lib/commit/ede54e0d350eb83841ffb274e0970a99cde023de))

## [0.108.12](https://github.com/steamicc/arduino-steami-lib/compare/v0.108.11...v0.108.12) (2026-12-29)

### Bug Fixes

* **lis2mdl:** Report failed one-shot reads and label negative angles. ([#799](https://github.com/steamicc/arduino-steami-lib/issues/799)) ([80ef2c1](https://github.com/steamicc/arduino-steami-lib/commit/80ef2c1d4d4d81c0d1851eb55ff9ee701df12de5))

## [0.108.11](https://github.com/steamicc/arduino-steami-lib/compare/v0.108.10...v0.108.11) (2026-12-29)

### Bug Fixes

* **daplink_bridge:** Report the config writes that fail late. ([#774](https://github.com/steamicc/arduino-steami-lib/issues/774)) ([2b279c0](https://github.com/steamicc/arduino-steami-lib/commit/2b279c0019894a92b26af5d0fd4bf014fde5d5a1))

## [0.108.10](https://github.com/steamicc/arduino-steami-lib/compare/v0.108.9...v0.108.10) (2026-12-29)

### Bug Fixes

* **bme280:** Keep the standby time in place in setContinuous(). ([#796](https://github.com/steamicc/arduino-steami-lib/issues/796)) ([6c49d85](https://github.com/steamicc/arduino-steami-lib/commit/6c49d85ff8be9952365129de6799b2b04a25098b))

## [0.108.9](https://github.com/steamicc/arduino-steami-lib/compare/v0.108.8...v0.108.9) (2026-12-29)

### Bug Fixes

* **wsen-hids:** Align power-down, reboot and rates with MicroPython. ([#795](https://github.com/steamicc/arduino-steami-lib/issues/795)) ([030ad83](https://github.com/steamicc/arduino-steami-lib/commit/030ad834931a531de7a7ab39b069b8729df6d3c9))

## [0.108.8](https://github.com/steamicc/arduino-steami-lib/compare/v0.108.7...v0.108.8) (2026-12-29)

### Bug Fixes

* **jacdac:** Send a stretched background frame once more. ([#781](https://github.com/steamicc/arduino-steami-lib/issues/781)) ([7e86f0a](https://github.com/steamicc/arduino-steami-lib/commit/7e86f0aa67d7b90753ca43a5c28330e21c709425))

## [0.108.7](https://github.com/steamicc/arduino-steami-lib/compare/v0.108.6...v0.108.7) (2026-12-29)

### Bug Fixes

* **jacdac:** Give no zero from a sensor that has just restarted. ([#777](https://github.com/steamicc/arduino-steami-lib/issues/777)) ([ecef72f](https://github.com/steamicc/arduino-steami-lib/commit/ecef72f04f64d1b006bffbbf7361d76d65fd6cb3))

## [0.108.6](https://github.com/steamicc/arduino-steami-lib/compare/v0.108.5...v0.108.6) (2026-12-29)

### Bug Fixes

* **jacdac:** See a second restart that comes right after one. ([#776](https://github.com/steamicc/arduino-steami-lib/issues/776)) ([9e82b36](https://github.com/steamicc/arduino-steami-lib/commit/9e82b366379b8d307a671d4882dfbed854de8fbd))

## [0.108.5](https://github.com/steamicc/arduino-steami-lib/compare/v0.108.4...v0.108.5) (2026-12-29)

### Bug Fixes

* **jacdac:** Count a press made before the announce of a restart. ([#775](https://github.com/steamicc/arduino-steami-lib/issues/775)) ([7010d84](https://github.com/steamicc/arduino-steami-lib/commit/7010d84da7a10f6ae55f17331940ad3f45c17b2b))

## [0.108.4](https://github.com/steamicc/arduino-steami-lib/compare/v0.108.3...v0.108.4) (2026-12-29)

### Bug Fixes

* **jacdac:** Keep the presses of an unplugged module to itself. ([#780](https://github.com/steamicc/arduino-steami-lib/issues/780)) ([3c0056a](https://github.com/steamicc/arduino-steami-lib/commit/3c0056a0ec90f4eebc1029057796f5dd5c94b2d4))

## [0.108.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.108.2...v0.108.3) (2026-12-29)

### Bug Fixes

* **jacdac:** Keep the read in progress when a handler calls get(). ([#779](https://github.com/steamicc/arduino-steami-lib/issues/779)) ([e5eec5b](https://github.com/steamicc/arduino-steami-lib/commit/e5eec5b6a2b16ce49415420762ac7d4b8497d8fa))

## [0.108.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.108.1...v0.108.2) (2026-12-29)

### Bug Fixes

* **daplink_flash:** Report the failed writes. ([#771](https://github.com/steamicc/arduino-steami-lib/issues/771)) ([9ee4eac](https://github.com/steamicc/arduino-steami-lib/commit/9ee4eacc571315ac2e2bddac80e83517d84a72cb))

## [0.108.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.108.0...v0.108.1) (2026-12-29)

### Bug Fixes

* **lis2mdl:** Return the new measurement in one-shot mode. ([#769](https://github.com/steamicc/arduino-steami-lib/issues/769)) ([944c1e8](https://github.com/steamicc/arduino-steami-lib/commit/944c1e87454e95c7450e77f116636337f5ad3beb))

# [0.108.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.107.6...v0.108.0) (2026-12-29)

### Features

* **jacdac:** Write a kept state again in the background after a restart. ([#725](https://github.com/steamicc/arduino-steami-lib/issues/725)) ([6791eb1](https://github.com/steamicc/arduino-steami-lib/commit/6791eb15a0ad76032b73d3f975370e88caa1bbce)), closes [#739](https://github.com/steamicc/arduino-steami-lib/issues/739) [#754](https://github.com/steamicc/arduino-steami-lib/issues/754)

## [0.107.6](https://github.com/steamicc/arduino-steami-lib/compare/v0.107.5...v0.107.6) (2026-12-29)

### Bug Fixes

* Leave the BQ27441 and APDS9960 settings after a failed read. ([#770](https://github.com/steamicc/arduino-steami-lib/issues/770)) ([37c6a8b](https://github.com/steamicc/arduino-steami-lib/commit/37c6a8be6ba0736d9e585c4cad5c3022585b6021))

## [0.107.5](https://github.com/steamicc/arduino-steami-lib/compare/v0.107.4...v0.107.5) (2026-12-29)

### Bug Fixes

* **board:** Keep the other pads when an I2C read fails. ([#768](https://github.com/steamicc/arduino-steami-lib/issues/768)) ([b1a2afc](https://github.com/steamicc/arduino-steami-lib/commit/b1a2afc6c12fa4ee3aeeb65528224d3eae20d4e7))

## [0.107.4](https://github.com/steamicc/arduino-steami-lib/compare/v0.107.3...v0.107.4) (2026-12-29)

### Bug Fixes

* **jacdac:** Show the image and set the angle again after a restart. ([#712](https://github.com/steamicc/arduino-steami-lib/issues/712)) ([9d47e76](https://github.com/steamicc/arduino-steami-lib/commit/9d47e7697697ad44d970b4e2c2956d58ffe3acf8)), closes [#704](https://github.com/steamicc/arduino-steami-lib/issues/704)

## [0.107.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.107.2...v0.107.3) (2026-12-28)

### Bug Fixes

* **jacdac:** Send a frame again when its start gap was stretched. ([#748](https://github.com/steamicc/arduino-steami-lib/issues/748)) ([4d94a16](https://github.com/steamicc/arduino-steami-lib/commit/4d94a16591db137de0f6e17aa1a18b7a267f18e1)), closes [#660](https://github.com/steamicc/arduino-steami-lib/issues/660) [#660](https://github.com/steamicc/arduino-steami-lib/issues/660)

## [0.107.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.107.1...v0.107.2) (2026-12-28)

### Bug Fixes

* **jacdac:** Fix the minor points of the light share and the holders. ([#739](https://github.com/steamicc/arduino-steami-lib/issues/739)) ([730fb54](https://github.com/steamicc/arduino-steami-lib/commit/730fb546df4b31656d97118ae51956a6d4ff4a8a)), closes [#710](https://github.com/steamicc/arduino-steami-lib/issues/710)

## [0.107.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.107.0...v0.107.1) (2026-12-28)

### Bug Fixes

* **jacdac:** Let the USART release the line at the end of a frame. ([#742](https://github.com/steamicc/arduino-steami-lib/issues/742)) ([34ceefe](https://github.com/steamicc/arduino-steami-lib/commit/34ceefeb37ccef776eae97d084940c3a2f8eecca)), closes [#659](https://github.com/steamicc/arduino-steami-lib/issues/659)

# [0.107.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.106.1...v0.107.0) (2026-12-28)

### Features

* **jacdac:** Show the frames to a web page connected by USB. ([#754](https://github.com/steamicc/arduino-steami-lib/issues/754)) ([bc01e5f](https://github.com/steamicc/arduino-steami-lib/commit/bc01e5f5ea30a220552c66969055bfcbab963e56))

## [0.106.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.106.0...v0.106.1) (2026-12-28)

### Bug Fixes

* **bq27441:** Give the gauge up to 5 s to start again after a reset. ([#752](https://github.com/steamicc/arduino-steami-lib/issues/752)) ([d9de3a2](https://github.com/steamicc/arduino-steami-lib/commit/d9de3a2a047e8d5bf4a6154b52e258aa101b4127))

# [0.106.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.105.4...v0.106.0) (2026-12-28)

### Features

* **board:** Run the internal I2C bus at 400 kHz. ([#746](https://github.com/steamicc/arduino-steami-lib/issues/746)) ([175fcba](https://github.com/steamicc/arduino-steami-lib/commit/175fcbabf90f4d4736133478ce046888ff836236))

## [0.105.4](https://github.com/steamicc/arduino-steami-lib/compare/v0.105.3...v0.105.4) (2026-12-28)

## [0.105.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.105.2...v0.105.3) (2026-12-28)

### Bug Fixes

* **jacdac:** Ask for a silent line before sending a frame. ([#719](https://github.com/steamicc/arduino-steami-lib/issues/719)) ([227c477](https://github.com/steamicc/arduino-steami-lib/commit/227c477ab18118fe2ec38fde32a73ea878d75d18))

## [0.105.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.105.1...v0.105.2) (2026-12-27)

### Bug Fixes

* **board:** Keep listening while another board sends a message. ([#727](https://github.com/steamicc/arduino-steami-lib/issues/727)) ([b12296c](https://github.com/steamicc/arduino-steami-lib/commit/b12296cb9f7f8ab0eaeb68c9938f3b011d9076cd))

## [0.105.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.105.0...v0.105.1) (2026-12-27)

### Bug Fixes

* **im34dt05:** Wait for the output to settle before the first level. ([#722](https://github.com/steamicc/arduino-steami-lib/issues/722)) ([980cfd3](https://github.com/steamicc/arduino-steami-lib/commit/980cfd3a212ac53713569cbad639505dd7cef197))

# [0.105.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.104.4...v0.105.0) (2026-12-27)

### Features

* **board:** Port SteamiRadio to CODAL. ([#718](https://github.com/steamicc/arduino-steami-lib/issues/718)) ([51de062](https://github.com/steamicc/arduino-steami-lib/commit/51de062cbee535ce6724904ef132489b05e32b04))

## [0.104.4](https://github.com/steamicc/arduino-steami-lib/compare/v0.104.3...v0.104.4) (2026-12-27)

### Bug Fixes

* **steami_config:** Refuse to save an infinite or NaN calibration. ([#721](https://github.com/steamicc/arduino-steami-lib/issues/721)) ([e436449](https://github.com/steamicc/arduino-steami-lib/commit/e436449a4ad821c796f7fa44212ec8e0f784ef7b))

## [0.104.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.104.2...v0.104.3) (2026-12-27)

### Bug Fixes

* **ssd1327:** Ignore the points off the screen. ([#720](https://github.com/steamicc/arduino-steami-lib/issues/720)) ([4031a93](https://github.com/steamicc/arduino-steami-lib/commit/4031a9355097f0d3b72a0f6a576487f2a3fdef24))

## [0.104.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.104.1...v0.104.2) (2026-12-27)

### Bug Fixes

* **board:** Keep the settings of a chip after a failed read. ([#711](https://github.com/steamicc/arduino-steami-lib/issues/711)) ([29eb9b3](https://github.com/steamicc/arduino-steami-lib/commit/29eb9b3b7d09a5b8ed43747f90586036dc84e2a8))

## [0.104.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.104.0...v0.104.1) (2026-12-27)

### Bug Fixes

* **bme280:** Accept every measure and keep settings after a bus error. ([#708](https://github.com/steamicc/arduino-steami-lib/issues/708)) ([e46df47](https://github.com/steamicc/arduino-steami-lib/commit/e46df47da000d17a04b459e2937fe17dd8e66b65))

# [0.104.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.103.1...v0.104.0) (2026-12-27)

### Features

* **board:** Share SteamiMicrophone with CODAL. ([#706](https://github.com/steamicc/arduino-steami-lib/issues/706)) ([b4079be](https://github.com/steamicc/arduino-steami-lib/commit/b4079bea3fe2d69ea752cf0eede984e1e68f75da))

## [0.103.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.103.0...v0.103.1) (2026-12-27)

### Bug Fixes

* **jacdac:** Align late copies, kind check and LED share with MicroPython. ([#703](https://github.com/steamicc/arduino-steami-lib/issues/703)) ([f4480a5](https://github.com/steamicc/arduino-steami-lib/commit/f4480a5db40a8d57bb5229bba322d0f8f224de33)), closes [#696](https://github.com/steamicc/arduino-steami-lib/issues/696)

# [0.103.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.102.0...v0.103.0) (2026-12-27)

### Features

* **board:** Share SteamiScreen with CODAL. ([#702](https://github.com/steamicc/arduino-steami-lib/issues/702)) ([5a33dd2](https://github.com/steamicc/arduino-steami-lib/commit/5a33dd2522e1949861df98a738efe8ab3169ef55))

# [0.102.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.101.0...v0.102.0) (2026-12-27)

### Features

* **board:** Share the LED and the buttons with CODAL. ([#701](https://github.com/steamicc/arduino-steami-lib/issues/701)) ([5e761be](https://github.com/steamicc/arduino-steami-lib/commit/5e761be738150c8f8aa848b5c9032dc6bba9ea9b))

# [0.101.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.100.1...v0.101.0) (2026-12-27)

### Features

* **board:** Share the board layer with CODAL. ([#699](https://github.com/steamicc/arduino-steami-lib/issues/699)) ([7e0da1b](https://github.com/steamicc/arduino-steami-lib/commit/7e0da1b3123b9402b723dbf35bc7f3a882ccbb4a))

## [0.100.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.100.0...v0.100.1) (2026-12-27)

### Bug Fixes

* **jacdac:** Check received frames as the reference does. ([#700](https://github.com/steamicc/arduino-steami-lib/issues/700)) ([d9b2ae3](https://github.com/steamicc/arduino-steami-lib/commit/d9b2ae33528e5361e68427d49caabd7e52546d4c)), closes [#697](https://github.com/steamicc/arduino-steami-lib/issues/697)

# [0.100.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.99.0...v0.100.0) (2026-12-27)

### Features

* Share the GC9A01 and the SSD1327 with CODAL. ([#694](https://github.com/steamicc/arduino-steami-lib/issues/694)) ([1bf5fea](https://github.com/steamicc/arduino-steami-lib/commit/1bf5fea0ead628364388dea98a577c96014d3a6f))

# [0.99.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.98.0...v0.99.0) (2026-12-27)

### Features

* **im34dt05:** Share the driver and its capture with CODAL. ([#693](https://github.com/steamicc/arduino-steami-lib/issues/693)) ([0b70921](https://github.com/steamicc/arduino-steami-lib/commit/0b709211657de9e3e3e773f6ffc3975a8eda08bd))

# [0.98.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.97.0...v0.98.0) (2026-12-27)

### Features

* **steami_config:** Share the settings with CODAL. ([#689](https://github.com/steamicc/arduino-steami-lib/issues/689)) ([b0f21c5](https://github.com/steamicc/arduino-steami-lib/commit/b0f21c5e88cba66aa5fd742b0f3ab48a5e9f22b6))

# [0.97.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.96.0...v0.97.0) (2026-12-27)

### Features

* **daplink_bridge:** Drive the bridge and its flash from CODAL programs. ([#686](https://github.com/steamicc/arduino-steami-lib/issues/686)) ([31f383f](https://github.com/steamicc/arduino-steami-lib/commit/31f383f535dc6ffcc9d6ca402ec479e401d381d4))

# [0.96.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.95.1...v0.96.0) (2026-12-27)

### Features

* **mcp23009e:** Share the driver with CODAL. ([#685](https://github.com/steamicc/arduino-steami-lib/issues/685)) ([db09354](https://github.com/steamicc/arduino-steami-lib/commit/db09354aede01c3f299f212e865668dc7ef8ba27))

## [0.95.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.95.0...v0.95.1) (2026-12-27)

### Bug Fixes

* **bq27441:** Wait for the gauge after a reset before its configuration. ([#692](https://github.com/steamicc/arduino-steami-lib/issues/692)) ([aaadee9](https://github.com/steamicc/arduino-steami-lib/commit/aaadee918a71db27d15e054a6d8b9b177a8d488e))

# [0.95.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.94.0...v0.95.0) (2026-12-27)

### Features

* **bq27441:** Share the driver with CODAL. ([#684](https://github.com/steamicc/arduino-steami-lib/issues/684)) ([a104072](https://github.com/steamicc/arduino-steami-lib/commit/a104072e406cc5670524818a7dfa1b50f6f0677f))

# [0.94.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.93.0...v0.94.0) (2026-12-27)

### Features

* **vl53l1x:** Share the driver with CODAL. ([#683](https://github.com/steamicc/arduino-steami-lib/issues/683)) ([2dffc71](https://github.com/steamicc/arduino-steami-lib/commit/2dffc712f6aa84551146c19550e23a93802e3fb1))

# [0.93.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.92.0...v0.93.0) (2026-12-27)

### Features

* **apds9960:** Share the driver with CODAL. ([#680](https://github.com/steamicc/arduino-steami-lib/issues/680)) ([84b7a5e](https://github.com/steamicc/arduino-steami-lib/commit/84b7a5e21776bb2765f48b545bd08d5cae81c0b6))

# [0.92.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.91.0...v0.92.0) (2026-12-27)

### Features

* **lis2mdl:** Share the driver with CODAL. ([#679](https://github.com/steamicc/arduino-steami-lib/issues/679)) ([c50d7bd](https://github.com/steamicc/arduino-steami-lib/commit/c50d7bdc94746b5d555db4e0115880ab0e6dcc57))

# [0.91.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.90.0...v0.91.0) (2026-12-27)

### Features

* **jacdac:** Add the driver of the pH Sensor. ([#682](https://github.com/steamicc/arduino-steami-lib/issues/682)) ([fe2f4d5](https://github.com/steamicc/arduino-steami-lib/commit/fe2f4d56cdc89ca3e38749f3094ab061e4492a1a))

# [0.90.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.89.0...v0.90.0) (2026-12-27)

### Features

* **ism330dl:** Share the driver with CODAL. ([#678](https://github.com/steamicc/arduino-steami-lib/issues/678)) ([f03e37a](https://github.com/steamicc/arduino-steami-lib/commit/f03e37a3278ea5a167741fafe72709e075dcf967))

# [0.89.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.88.0...v0.89.0) (2026-12-27)

### Features

* Share the WSEN-HIDS and WSEN-PADS drivers with CODAL. ([#677](https://github.com/steamicc/arduino-steami-lib/issues/677)) ([a842acc](https://github.com/steamicc/arduino-steami-lib/commit/a842acc4edfbc3e39659485f4b6564caf617f87e))

# [0.88.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.87.3...v0.88.0) (2026-12-27)

### Features

* **bme280:** Add the CODAL class, with events. ([#673](https://github.com/steamicc/arduino-steami-lib/issues/673)) ([c7e4a01](https://github.com/steamicc/arduino-steami-lib/commit/c7e4a01938dae70f0983525375a7e06164dc8ae2))

## [0.87.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.87.2...v0.87.3) (2026-12-27)

## [0.87.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.87.1...v0.87.2) (2026-12-27)

### Bug Fixes

* **jacdac:** Let the objects share, keep and find their modules. ([#674](https://github.com/steamicc/arduino-steami-lib/issues/674)) ([a19526b](https://github.com/steamicc/arduino-steami-lib/commit/a19526b136e224e5a0f8c570380a12d71e98f4d9))

## [0.87.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.87.0...v0.87.1) (2026-12-27)

### Bug Fixes

* **jacdac:** Refuse a frame longer than the 240 bytes of the norm. ([#669](https://github.com/steamicc/arduino-steami-lib/issues/669)) ([647d7b2](https://github.com/steamicc/arduino-steami-lib/commit/647d7b2deec17362aa21cae80b2a0dccdf3952a7))

# [0.87.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.86.3...v0.87.0) (2026-12-27)

### Features

* **jacdac:** Reuse a reply younger than 50 ms in get(). ([#667](https://github.com/steamicc/arduino-steami-lib/issues/667)) ([e030a73](https://github.com/steamicc/arduino-steami-lib/commit/e030a733bb3a4da3bc724d1bd12d1f87e0376526))

## [0.86.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.86.2...v0.86.3) (2026-12-27)

## [0.86.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.86.1...v0.86.2) (2026-12-27)

### Bug Fixes

* **jacdac:** Keep two frames of the board at least 1 ms apart. ([#662](https://github.com/steamicc/arduino-steami-lib/issues/662)) ([459765d](https://github.com/steamicc/arduino-steami-lib/commit/459765d561aada5756922ccc8147d818538ea0ad)), closes [#656](https://github.com/steamicc/arduino-steami-lib/issues/656)

## [0.86.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.86.0...v0.86.1) (2026-12-27)

### Bug Fixes

* **jacdac:** End a frame with the break of the USART, armed by the DMA. ([#657](https://github.com/steamicc/arduino-steami-lib/issues/657)) ([2c9c274](https://github.com/steamicc/arduino-steami-lib/commit/2c9c274881060f89fa5fb58cfbb344bf15a60689)), closes [#655](https://github.com/steamicc/arduino-steami-lib/issues/655)

# [0.86.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.85.13...v0.86.0) (2026-12-26)

### Features

* **vl53l1x:** Add setFast() to follow a moving object. ([#653](https://github.com/steamicc/arduino-steami-lib/issues/653)) ([7f287fc](https://github.com/steamicc/arduino-steami-lib/commit/7f287fcb05cd007545944eaa18d4dd790f1f15f3))

## [0.85.13](https://github.com/steamicc/arduino-steami-lib/compare/v0.85.12...v0.85.13) (2026-12-26)

### Bug Fixes

* **daplink_flash:** Never log a second header after a failed read. ([#651](https://github.com/steamicc/arduino-steami-lib/issues/651)) ([489a873](https://github.com/steamicc/arduino-steami-lib/commit/489a8730bd2a87472017c8ddf8abefce7739460f))

## [0.85.12](https://github.com/steamicc/arduino-steami-lib/compare/v0.85.11...v0.85.12) (2026-12-26)

### Bug Fixes

* **apds9960:** Read a recent light after an unseen gesture. ([#649](https://github.com/steamicc/arduino-steami-lib/issues/649)) ([e13b1f7](https://github.com/steamicc/arduino-steami-lib/commit/e13b1f7856d9004bbb9052295401af3852b001d9))

## [0.85.11](https://github.com/steamicc/arduino-steami-lib/compare/v0.85.10...v0.85.11) (2026-12-26)

### Bug Fixes

* **apds9960:** Never take an old light measurement for a new one. ([#647](https://github.com/steamicc/arduino-steami-lib/issues/647)) ([131324b](https://github.com/steamicc/arduino-steami-lib/commit/131324babace77470a083408d9f224e1179d3008))

## [0.85.10](https://github.com/steamicc/arduino-steami-lib/compare/v0.85.9...v0.85.10) (2026-12-26)

## [0.85.9](https://github.com/steamicc/arduino-steami-lib/compare/v0.85.8...v0.85.9) (2026-12-26)

## [0.85.8](https://github.com/steamicc/arduino-steami-lib/compare/v0.85.7...v0.85.8) (2026-12-26)

## [0.85.7](https://github.com/steamicc/arduino-steami-lib/compare/v0.85.6...v0.85.7) (2026-12-26)

## [0.85.6](https://github.com/steamicc/arduino-steami-lib/compare/v0.85.5...v0.85.6) (2026-12-26)

## [0.85.5](https://github.com/steamicc/arduino-steami-lib/compare/v0.85.4...v0.85.5) (2026-12-26)

### Bug Fixes

* **jacdac:** Ask a sensor for a reading to make it ready. ([#635](https://github.com/steamicc/arduino-steami-lib/issues/635)) ([15f835a](https://github.com/steamicc/arduino-steami-lib/commit/15f835a63832a0d2b173a878aebd4bffc8d7c1ff))

## [0.85.4](https://github.com/steamicc/arduino-steami-lib/compare/v0.85.3...v0.85.4) (2026-12-26)

### Bug Fixes

* **apds9960:** Read the light while an object holds the gestures. ([#632](https://github.com/steamicc/arduino-steami-lib/issues/632)) ([aecca21](https://github.com/steamicc/arduino-steami-lib/commit/aecca21839b85523934ff67ec1356dcd31352887))

## [0.85.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.85.2...v0.85.3) (2026-12-26)

### Bug Fixes

* **lis2mdl:** Let the measurement end before a soft reset. ([#631](https://github.com/steamicc/arduino-steami-lib/issues/631)) ([e8aa0ee](https://github.com/steamicc/arduino-steami-lib/commit/e8aa0eea1d1a067bff9a62aee9b0a005e3af6a42))

## [0.85.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.85.1...v0.85.2) (2026-12-26)

## [0.85.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.85.0...v0.85.1) (2026-12-25)

### Performance Improvements

* **jacdac:** Decode noise faster and take less flash. ([#619](https://github.com/steamicc/arduino-steami-lib/issues/619)) ([1fe7a8d](https://github.com/steamicc/arduino-steami-lib/commit/1fe7a8d0c2077a026ee4562ded0c59b78c28fbc4))

# [0.85.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.84.0...v0.85.0) (2026-12-25)

### Features

* **board:** Draw sixteen vector faces with face(). ([#618](https://github.com/steamicc/arduino-steami-lib/issues/618)) ([95e8964](https://github.com/steamicc/arduino-steami-lib/commit/95e89643aeb52974d3f49d19575223efd67f0d6a))

# [0.84.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.83.0...v0.84.0) (2026-12-25)

### Features

* **jacdac:** Add the Line Sensor and the other Climate Action Kit modules. ([#616](https://github.com/steamicc/arduino-steami-lib/issues/616)) ([a048a51](https://github.com/steamicc/arduino-steami-lib/commit/a048a51f5332143bec500bf4f555ec081707ae04))

# [0.83.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.82.2...v0.83.0) (2026-12-25)

### Features

* **jacdac:** Add the Ultrasonic Sensor of the kit B. ([#613](https://github.com/steamicc/arduino-steami-lib/issues/613)) ([e315353](https://github.com/steamicc/arduino-steami-lib/commit/e315353d4c78e74ac864721ea262e03e6192304b))

## [0.82.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.82.1...v0.82.2) (2026-12-25)

### Bug Fixes

* **jacdac:** Wake a restarted accelerometer once and tidy the bus. ([#612](https://github.com/steamicc/arduino-steami-lib/issues/612)) ([7e2bcee](https://github.com/steamicc/arduino-steami-lib/commit/7e2bceeddae4ad7278ebbe99662b0d9c96ffe861))

## [0.82.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.82.0...v0.82.1) (2026-12-25)

### Bug Fixes

* **daplink_flash:** Check the config zone before reading a sector. ([#610](https://github.com/steamicc/arduino-steami-lib/issues/610)) ([646edb5](https://github.com/steamicc/arduino-steami-lib/commit/646edb536b68a2a8304e711c965613a685b5bb66))

# [0.82.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.81.1...v0.82.0) (2026-12-25)

### Features

* **jacdac:** Add three sensors of the Climate Action Kit. ([#607](https://github.com/steamicc/arduino-steami-lib/issues/607)) ([0be459c](https://github.com/steamicc/arduino-steami-lib/commit/0be459c6e89a29076cf7c510b845f52e3f370766)), closes [#605](https://github.com/steamicc/arduino-steami-lib/issues/605)

## [0.81.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.81.0...v0.81.1) (2026-12-25)

### Bug Fixes

* **jacdac:** Recover from module restarts and lost strip frames. ([#604](https://github.com/steamicc/arduino-steami-lib/issues/604)) ([0afe9f8](https://github.com/steamicc/arduino-steami-lib/commit/0afe9f8d16c3f24373305f2b0bf7c6d8be029785))

# [0.81.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.80.2...v0.81.0) (2026-12-24)

### Features

* **jacdac:** Add the modules of the kit B. ([#600](https://github.com/steamicc/arduino-steami-lib/issues/600)) ([6207284](https://github.com/steamicc/arduino-steami-lib/commit/62072843badf47ee9e42b40f5ba95959e8b8c1df))

## [0.80.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.80.1...v0.80.2) (2026-12-24)

### Bug Fixes

* **jacdac:** Send the frames by DMA, with the interrupts on. ([#598](https://github.com/steamicc/arduino-steami-lib/issues/598)) ([fc8ff03](https://github.com/steamicc/arduino-steami-lib/commit/fc8ff03dc41db16b6c19e735e7d0d9c3ab8caa0f)), closes [#596](https://github.com/steamicc/arduino-steami-lib/issues/596)

## [0.80.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.80.0...v0.80.1) (2026-12-24)

### Bug Fixes

* **board:** Close the small gaps of the radio messages and of the keys. ([#595](https://github.com/steamicc/arduino-steami-lib/issues/595)) ([5c9cc95](https://github.com/steamicc/arduino-steami-lib/commit/5c9cc95b9ad9ac5bea0dcbd67cd787b7b0809f6a))

# [0.80.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.79.7...v0.80.0) (2026-12-24)

### Features

* **board:** Send only some rows of the screen with showRows(). ([#594](https://github.com/steamicc/arduino-steami-lib/issues/594)) ([be114a4](https://github.com/steamicc/arduino-steami-lib/commit/be114a4e31c9126698ce41c6af574331ea80ae22))

## [0.79.7](https://github.com/steamicc/arduino-steami-lib/compare/v0.79.6...v0.79.7) (2026-12-24)

### Bug Fixes

* **board:** Leave out the other groups before the radio reassembler. ([#593](https://github.com/steamicc/arduino-steami-lib/issues/593)) ([feb155d](https://github.com/steamicc/arduino-steami-lib/commit/feb155df874546471c0ab15d73211bacb814638b))

## [0.79.6](https://github.com/steamicc/arduino-steami-lib/compare/v0.79.5...v0.79.6) (2026-12-23)

### Bug Fixes

* **jacdac:** Announce the board as a Jacdac client. ([#592](https://github.com/steamicc/arduino-steami-lib/issues/592)) ([997c764](https://github.com/steamicc/arduino-steami-lib/commit/997c7645f1f8abebfb3c30f3549fce2dadb0ef85))

## [0.79.5](https://github.com/steamicc/arduino-steami-lib/compare/v0.79.4...v0.79.5) (2026-12-23)

### Performance Improvements

* **gc9a01:** Send the frame without waiting for each received byte. ([#591](https://github.com/steamicc/arduino-steami-lib/issues/591)) ([93effd5](https://github.com/steamicc/arduino-steami-lib/commit/93effd56247cacaf96d79e598570ab02168dc33f))

## [0.79.4](https://github.com/steamicc/arduino-steami-lib/compare/v0.79.3...v0.79.4) (2026-12-23)

### Bug Fixes

* **board:** Draw short radio turns at random. ([#589](https://github.com/steamicc/arduino-steami-lib/issues/589)) ([c227a0c](https://github.com/steamicc/arduino-steami-lib/commit/c227a0cadb2264c9bac89c5041389ff5d9d327ce))

## [0.79.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.79.2...v0.79.3) (2026-12-20)

### Bug Fixes

* **wsen-pads:** Drop an unread sample before a one-shot. ([#572](https://github.com/steamicc/arduino-steami-lib/issues/572)) ([6e2c8af](https://github.com/steamicc/arduino-steami-lib/commit/6e2c8afada653825c02cb73f542d25edce9d6a81)), closes [#571](https://github.com/steamicc/arduino-steami-lib/issues/571)

## [0.79.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.79.1...v0.79.2) (2026-12-20)

### Bug Fixes

* **lis2mdl:** Reject an unknown mode or data rate. ([#570](https://github.com/steamicc/arduino-steami-lib/issues/570)) ([339b748](https://github.com/steamicc/arduino-steami-lib/commit/339b748973d47885c1c453e747e20293e6266a56))

## [0.79.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.79.0...v0.79.1) (2026-12-18)

### Bug Fixes

* **board:** Point the radio error to the wiki wireless stack page. ([#566](https://github.com/steamicc/arduino-steami-lib/issues/566)) ([7473f51](https://github.com/steamicc/arduino-steami-lib/commit/7473f510224e968c0a27163bdbd819d46e8ccbb4)), closes [#565](https://github.com/steamicc/arduino-steami-lib/issues/565)

# [0.79.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.78.0...v0.79.0) (2026-12-18)

### Features

* **jacdac:** Add the Jacdac kit A modules. ([#562](https://github.com/steamicc/arduino-steami-lib/issues/562)) ([e017ec3](https://github.com/steamicc/arduino-steami-lib/commit/e017ec3c2898b49520753b6c5c433d95a99faebd))

# [0.78.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.77.1...v0.78.0) (2026-12-17)

### Features

* **board:** Say in the banner when the board config has no revision. ([#564](https://github.com/steamicc/arduino-steami-lib/issues/564)) ([be38e56](https://github.com/steamicc/arduino-steami-lib/commit/be38e5653d352bffca6bc33f6a0794cb1dbcfa03)), closes [#563](https://github.com/steamicc/arduino-steami-lib/issues/563)

## [0.77.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.77.0...v0.77.1) (2026-12-12)

### Bug Fixes

* **board:** Clear the full screen before scrolling. ([#556](https://github.com/steamicc/arduino-steami-lib/issues/556)) ([a1fd167](https://github.com/steamicc/arduino-steami-lib/commit/a1fd167eb0322810c3f64343e7c51666d34bf694)), closes [steamicc/micropython-steami-lib#761](https://github.com/steamicc/micropython-steami-lib/issues/761)

# [0.77.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.76.0...v0.77.0) (2026-12-12)

### Features

* **board:** Add SteamiRadio::sniff() and receiveFrame() raw mode. ([#555](https://github.com/steamicc/arduino-steami-lib/issues/555)) ([baab314](https://github.com/steamicc/arduino-steami-lib/commit/baab3148dff3c4e98fd0c88b2c0d5306f8e052fe)), closes [#552](https://github.com/steamicc/arduino-steami-lib/issues/552)

# [0.76.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.75.0...v0.76.0) (2026-12-12)

### Features

* **board:** SteamiUsbFile::isEmpty() tells whether the file is empty. ([#554](https://github.com/steamicc/arduino-steami-lib/issues/554)) ([60c0a84](https://github.com/steamicc/arduino-steami-lib/commit/60c0a846416240a96380c9c193e6e2ea2d93ab43))

# [0.75.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.74.0...v0.75.0) (2026-12-11)


### Features

* **board:** Scroll a text across the screen. ([#548](https://github.com/steamicc/arduino-steami-lib/issues/548)) ([7d1be82](https://github.com/steamicc/arduino-steami-lib/commit/7d1be82baf0ed40ccfe87c442f4da59ad339c6a7)), closes [#547](https://github.com/steamicc/arduino-steami-lib/issues/547)

# [0.74.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.73.1...v0.74.0) (2026-12-11)


### Features

* **board:** Draw faces in the yellow of the idle eyes by default. ([#543](https://github.com/steamicc/arduino-steami-lib/issues/543)) ([7e8ecb5](https://github.com/steamicc/arduino-steami-lib/commit/7e8ecb52b3b0b7eb45cacd8b5cda97e1d7b08775))

## [0.73.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.73.0...v0.73.1) (2026-12-11)


### Bug Fixes

* **board:** SteamiRadio messages listen by themselves, no nan or inf. ([#544](https://github.com/steamicc/arduino-steami-lib/issues/544)) ([d690257](https://github.com/steamicc/arduino-steami-lib/commit/d690257563502245f27960d37966a1dcd5c1a5f5)), closes [#541](https://github.com/steamicc/arduino-steami-lib/issues/541)

# [0.73.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.72.0...v0.73.0) (2026-12-10)


### Features

* **board:** Skull face, Caesar and RSA as in the blocks, keyFromText. ([#536](https://github.com/steamicc/arduino-steami-lib/issues/536)) ([1897842](https://github.com/steamicc/arduino-steami-lib/commit/1897842a73548df61a418779353b42b9b86b7955)), closes [#534](https://github.com/steamicc/arduino-steami-lib/issues/534)

# [0.72.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.71.0...v0.72.0) (2026-12-10)


### Features

* **board:** SteamiRadio sends and receives the kit's messages. ([#533](https://github.com/steamicc/arduino-steami-lib/issues/533)) ([d29aa1e](https://github.com/steamicc/arduino-steami-lib/commit/d29aa1e709d54adc93ebe17488ff2a96f46f37fa)), closes [#531](https://github.com/steamicc/arduino-steami-lib/issues/531)

# [0.71.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.70.0...v0.71.0) (2026-12-10)


### Features

* **board:** Encode the kit's radio messages into numbered frames. ([#530](https://github.com/steamicc/arduino-steami-lib/issues/530)) ([d827779](https://github.com/steamicc/arduino-steami-lib/commit/d82777958129556838cbf673656b760884c5b233)), closes [#528](https://github.com/steamicc/arduino-steami-lib/issues/528)

# [0.70.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.69.1...v0.70.0) (2026-12-09)


### Features

* **board:** Read back the screen with SteamiDisplayBackend::pixelAt(). ([#527](https://github.com/steamicc/arduino-steami-lib/issues/527)) ([1f2d931](https://github.com/steamicc/arduino-steami-lib/commit/1f2d931c973c64c17ef56bc7d9a135804d07d289)), closes [#526](https://github.com/steamicc/arduino-steami-lib/issues/526)

## [0.69.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.69.0...v0.69.1) (2026-12-09)


### Bug Fixes

* **board:** Derive the SteamiRadio name from the chip unique ID. ([#524](https://github.com/steamicc/arduino-steami-lib/issues/524)) ([3e63aca](https://github.com/steamicc/arduino-steami-lib/commit/3e63aca73b716375af8a60187629f77c14d5c8d0)), closes [#523](https://github.com/steamicc/arduino-steami-lib/issues/523)

# [0.69.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.68.5...v0.69.0) (2026-12-09)


### Features

* **board:** Add SteamiRadio, BLE advertising between boards. ([#522](https://github.com/steamicc/arduino-steami-lib/issues/522)) ([f19e38d](https://github.com/steamicc/arduino-steami-lib/commit/f19e38dc55508e7ccfd33c787345239586de247a)), closes [#521](https://github.com/steamicc/arduino-steami-lib/issues/521) [#521](https://github.com/steamicc/arduino-steami-lib/issues/521)

## [0.68.5](https://github.com/steamicc/arduino-steami-lib/compare/v0.68.4...v0.68.5) (2026-12-07)


### Bug Fixes

* **vl53l1x:** Return 0 and expose rangeStatus() on an invalid measure. ([#520](https://github.com/steamicc/arduino-steami-lib/issues/520)) ([0ad8be1](https://github.com/steamicc/arduino-steami-lib/commit/0ad8be1db760099f01189b35990ccd6d3202b95e))

## [0.68.4](https://github.com/steamicc/arduino-steami-lib/compare/v0.68.3...v0.68.4) (2026-12-06)


### Bug Fixes

* **lis2mdl:** Compute |B| from the field already read. ([#518](https://github.com/steamicc/arduino-steami-lib/issues/518)) ([434e232](https://github.com/steamicc/arduino-steami-lib/commit/434e2329083b2a471a53d1b059b2609c0606353f))

## [0.68.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.68.2...v0.68.3) (2026-12-06)

## [0.68.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.68.1...v0.68.2) (2026-12-06)


### Bug Fixes

* **ism330dl:** Wait for the gyroscope transient at every ODR. ([#516](https://github.com/steamicc/arduino-steami-lib/issues/516)) ([71236f1](https://github.com/steamicc/arduino-steami-lib/commit/71236f15b2c9584499440cd71b44bfdccfa91a25))

## [0.68.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.68.0...v0.68.1) (2026-12-06)


### Bug Fixes

* **ism330dl:** Wait for the gyroscope turn-on time before the first read. ([#508](https://github.com/steamicc/arduino-steami-lib/issues/508)) ([e223a04](https://github.com/steamicc/arduino-steami-lib/commit/e223a044bae461a9d065628798c0698d022cf062))

## [0.68.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.68.0...v0.68.1) (2026-12-06)


### Bug Fixes

* **ism330dl:** Wait for the gyroscope turn-on time before the first read. ([#508](https://github.com/steamicc/arduino-steami-lib/issues/508)) ([e223a04](https://github.com/steamicc/arduino-steami-lib/commit/e223a044bae461a9d065628798c0698d022cf062))

# [0.68.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.67.5...v0.68.0) (2026-12-04)


### Features

* **board:** Display idle eyes on the screen at boot. ([#505](https://github.com/steamicc/arduino-steami-lib/issues/505)) ([a655747](https://github.com/steamicc/arduino-steami-lib/commit/a655747a85968b733fb9d97294b4933ecfc7884c)), closes [#define](https://github.com/steamicc/arduino-steami-lib/issues/define) [#include](https://github.com/steamicc/arduino-steami-lib/issues/include) [#include](https://github.com/steamicc/arduino-steami-lib/issues/include)

## [0.67.5](https://github.com/steamicc/arduino-steami-lib/compare/v0.67.4...v0.67.5) (2026-12-03)


### Bug Fixes

* **lis2mdl:** Align the examples with their MicroPython twins. ([#503](https://github.com/steamicc/arduino-steami-lib/issues/503)) ([6eaf391](https://github.com/steamicc/arduino-steami-lib/commit/6eaf391edbd1387649a3f8724e86b5af34225a19)), closes [#502](https://github.com/steamicc/arduino-steami-lib/issues/502)

## [0.67.4](https://github.com/steamicc/arduino-steami-lib/compare/v0.67.3...v0.67.4) (2026-12-03)


### Bug Fixes

* **lis2mdl:** Say when an axis was not turned enough during a calibration. ([#501](https://github.com/steamicc/arduino-steami-lib/issues/501)) ([ef71ddc](https://github.com/steamicc/arduino-steami-lib/commit/ef71ddcafb61b14b83e5beeecdf9ac3975408fa5)), closes [#500](https://github.com/steamicc/arduino-steami-lib/issues/500)

## [0.67.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.67.2...v0.67.3) (2026-12-03)


### Bug Fixes

* **board:** Check calibrate() in the Compass and Magnetometer examples. ([#499](https://github.com/steamicc/arduino-steami-lib/issues/499)) ([3bc9ee3](https://github.com/steamicc/arduino-steami-lib/commit/3bc9ee3a4cfd0f0e51590bf75373c0eaf8d25531))

## [0.67.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.67.1...v0.67.2) (2026-12-03)


### Bug Fixes

* **board:** Compute the dew point from the calibrated board temperature. ([#496](https://github.com/steamicc/arduino-steami-lib/issues/496)) ([82a72ff](https://github.com/steamicc/arduino-steami-lib/commit/82a72ffdecf12f3f34b62eba147d045ed7f8ccd4)), closes [#495](https://github.com/steamicc/arduino-steami-lib/issues/495) [#497](https://github.com/steamicc/arduino-steami-lib/issues/497)

## [0.67.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.67.0...v0.67.1) (2026-12-03)


### Bug Fixes

* **board:** Base SteamiProximity on the VL53L1X ToF sensor. ([#494](https://github.com/steamicc/arduino-steami-lib/issues/494)) ([dc1eb66](https://github.com/steamicc/arduino-steami-lib/commit/dc1eb66092fd93cc4f3422f2be3e1fd701441627)), closes [#493](https://github.com/steamicc/arduino-steami-lib/issues/493)

# [0.67.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.66.0...v0.67.0) (2026-12-03)


### Features

* **board:** Add the LED, pads, USB file and more board functions. ([#492](https://github.com/steamicc/arduino-steami-lib/issues/492)) ([81dcfae](https://github.com/steamicc/arduino-steami-lib/commit/81dcfae1a27e6da01767cbf1e1eefc33ee3d35c0)), closes [#661](https://github.com/steamicc/arduino-steami-lib/issues/661)

# [0.66.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.65.1...v0.66.0) (2026-12-03)


### Features

* **board:** Add SteamiProximity and the battery capacities. ([#490](https://github.com/steamicc/arduino-steami-lib/issues/490)) ([a51a1c5](https://github.com/steamicc/arduino-steami-lib/commit/a51a1c5e7ee7ebd70c5abef2373b59c2e6aea52e))

## [0.65.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.65.0...v0.65.1) (2026-12-02)

# [0.65.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.64.0...v0.65.0) (2026-12-02)


### Features

* **board:** Load the board config on demand in Steami.config(). ([#481](https://github.com/steamicc/arduino-steami-lib/issues/481)) ([f39c12b](https://github.com/steamicc/arduino-steami-lib/commit/f39c12bc5a8108306ae302d7897b6d0733d25ae0))

# [0.64.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.63.0...v0.64.0) (2026-12-02)


### Features

* **ism330dl:** Add a generic FallingBlocks game example. ([#477](https://github.com/steamicc/arduino-steami-lib/issues/477)) ([d990e2e](https://github.com/steamicc/arduino-steami-lib/commit/d990e2ec5c9ec53a8e811ca5a1d1fb15ea070bd2))

# [0.63.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.62.0...v0.63.0) (2026-12-02)


### Features

* **steami_config:** Port the boot_counter and populate_demo_config examples. ([#473](https://github.com/steamicc/arduino-steami-lib/issues/473)) ([f1640d1](https://github.com/steamicc/arduino-steami-lib/commit/f1640d1a9d88fe316c9d5090bd6fb45215fbfa54))

# [0.62.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.61.1...v0.62.0) (2026-12-02)


### Features

* **mcp23009e:** Port the six MicroPython-only examples to Arduino. ([#471](https://github.com/steamicc/arduino-steami-lib/issues/471)) ([dc674f0](https://github.com/steamicc/arduino-steami-lib/commit/dc674f06b85251c457c5b900ebaed4325c032014))

## [0.61.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.61.0...v0.61.1) (2026-12-02)

# [0.61.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.60.0...v0.61.0) (2026-12-02)


### Features

* **board:** Make SteamiScreen::u() public for API parity with MicroPython. ([#467](https://github.com/steamicc/arduino-steami-lib/issues/467)) ([a7fbcbb](https://github.com/steamicc/arduino-steami-lib/commit/a7fbcbb16659f1ad5c297d09bf0eabf30f01caa3))

# [0.60.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.59.6...v0.60.0) (2026-12-02)


### Features

* **board:** Add Steami.loadConfig() for API parity with MicroPython. ([#463](https://github.com/steamicc/arduino-steami-lib/issues/463)) ([2aa742a](https://github.com/steamicc/arduino-steami-lib/commit/2aa742a31234a181efe9b714cfc220bc2f983d8f))

## [0.59.6](https://github.com/steamicc/arduino-steami-lib/compare/v0.59.5...v0.59.6) (2026-12-02)


### Bug Fixes

* **board:** Read the microphone calibration before its stream starts. ([#459](https://github.com/steamicc/arduino-steami-lib/issues/459)) ([1998585](https://github.com/steamicc/arduino-steami-lib/commit/19985852f0040fa170e9aa1f3bd39ef94965aced)), closes [#458](https://github.com/steamicc/arduino-steami-lib/issues/458)

## [0.59.5](https://github.com/steamicc/arduino-steami-lib/compare/v0.59.4...v0.59.5) (2026-12-02)


### Bug Fixes

* **board:** Share the D-PAD level between every SteamiButtons object. ([#423](https://github.com/steamicc/arduino-steami-lib/issues/423)) ([828a1c7](https://github.com/steamicc/arduino-steami-lib/commit/828a1c75bf8d00b781d279e6732a40ac9f09c2d3)), closes [#422](https://github.com/steamicc/arduino-steami-lib/issues/422) [#422](https://github.com/steamicc/arduino-steami-lib/issues/422)

## [0.59.4](https://github.com/steamicc/arduino-steami-lib/compare/v0.59.3...v0.59.4) (2026-12-02)


### Bug Fixes

* **wsen-hids:** Take a new sample after an unread one or a previous sketch. ([#453](https://github.com/steamicc/arduino-steami-lib/issues/453)) ([dca04fe](https://github.com/steamicc/arduino-steami-lib/commit/dca04fee1140f0239bffb9e50152c1eb7762a0c3)), closes [micropython-steami-lib#508](https://github.com/micropython-steami-lib/issues/508)

## [0.59.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.59.2...v0.59.3) (2026-12-02)


### Bug Fixes

* **im34dt05:** Fix the microphone review findings and align both libraries. ([#447](https://github.com/steamicc/arduino-steami-lib/issues/447)) ([2a455bb](https://github.com/steamicc/arduino-steami-lib/commit/2a455bb7e78cd018b45ec5c5a209e62651b8697b)), closes [#446](https://github.com/steamicc/arduino-steami-lib/issues/446)
* **lis2mdl:** Align offset cancellation one-shot bit and idle mode with MPY. ([#451](https://github.com/steamicc/arduino-steami-lib/issues/451)) ([0e31740](https://github.com/steamicc/arduino-steami-lib/commit/0e317401c3f832bd1d52418378561c69389b083c)), closes [#443](https://github.com/steamicc/arduino-steami-lib/issues/443)

## [0.59.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.59.2...v0.59.3) (2026-12-02)


### Bug Fixes

* **im34dt05:** Fix the microphone review findings and align both libraries. ([#447](https://github.com/steamicc/arduino-steami-lib/issues/447)) ([2a455bb](https://github.com/steamicc/arduino-steami-lib/commit/2a455bb7e78cd018b45ec5c5a209e62651b8697b)), closes [#446](https://github.com/steamicc/arduino-steami-lib/issues/446)

## [0.59.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.59.1...v0.59.2) (2026-12-02)


### Bug Fixes

* **board:** Detect the release in the four revision accessors. ([#445](https://github.com/steamicc/arduino-steami-lib/issues/445)) ([743f6d4](https://github.com/steamicc/arduino-steami-lib/commit/743f6d44f9ea16ddf9b3133d0a47dc4d162185b4)), closes [#444](https://github.com/steamicc/arduino-steami-lib/issues/444)

## [0.59.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.59.0...v0.59.1) (2026-12-02)


### Bug Fixes

* **lis2mdl:** Return NAN from a failed temperature reading, save nothing. ([#443](https://github.com/steamicc/arduino-steami-lib/issues/443)) ([d2889cc](https://github.com/steamicc/arduino-steami-lib/commit/d2889cc0b960b28d400e5509ede16b68f5fc2572)), closes [#424](https://github.com/steamicc/arduino-steami-lib/issues/424) [#424](https://github.com/steamicc/arduino-steami-lib/issues/424)

# [0.59.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.58.0...v0.59.0) (2026-12-02)


### Features

* **board:** Add the ScreenHelloWorld example from MicroPython. ([#442](https://github.com/steamicc/arduino-steami-lib/issues/442)) ([4808ad3](https://github.com/steamicc/arduino-steami-lib/commit/4808ad3e0c363e24011a167d8872012ba1d161ef))

# [0.58.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.57.0...v0.58.0) (2026-12-02)


### Features

* **lis2mdl:** Port the seven examples only found in MicroPython. ([#440](https://github.com/steamicc/arduino-steami-lib/issues/440)) ([15aaf2f](https://github.com/steamicc/arduino-steami-lib/commit/15aaf2fa626e12776176b16f47b233e2cb78c716))

# [0.57.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.56.0...v0.57.0) (2026-12-02)


### Features

* **ssd1327:** Add lookup() and port the five MicroPython-only examples. ([#438](https://github.com/steamicc/arduino-steami-lib/issues/438)) ([b5f1763](https://github.com/steamicc/arduino-steami-lib/commit/b5f1763f59ac3ad7babd34b87187fc524b30d758))

# [0.56.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.55.0...v0.56.0) (2026-12-02)


### Features

* **daplink_flash:** Add write_csv, sensor_log and config_zone examples. ([#436](https://github.com/steamicc/arduino-steami-lib/issues/436)) ([c534518](https://github.com/steamicc/arduino-steami-lib/commit/c53451810305bbd2cc23ef0ddcc1746b49181311))

# [0.55.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.54.0...v0.55.0) (2026-12-02)


### Features

* **bq27441:** Add the tamagotchi example. ([#434](https://github.com/steamicc/arduino-steami-lib/issues/434)) ([e41518a](https://github.com/steamicc/arduino-steami-lib/commit/e41518a96c9c299cd3c9ad401710f613cd2b40d3))

# [0.54.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.53.0...v0.54.0) (2026-12-02)


### Features

* **wsen-pads:** Port the MicroPython-only examples to Arduino. ([#432](https://github.com/steamicc/arduino-steami-lib/issues/432)) ([388ce43](https://github.com/steamicc/arduino-steami-lib/commit/388ce4303255bc771e3ff6973f6d71d37e77998b))

# [0.53.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.52.0...v0.53.0) (2026-12-02)


### Features

* **wsen-hids:** Port the five examples only found in MicroPython. ([#430](https://github.com/steamicc/arduino-steami-lib/issues/430)) ([f8fc175](https://github.com/steamicc/arduino-steami-lib/commit/f8fc175249b3549f1a788debaebb5eff562178bc))

# [0.52.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.51.0...v0.52.0) (2026-12-02)


### Features

* **vl53l1x:** Add a radar screen example. ([#428](https://github.com/steamicc/arduino-steami-lib/issues/428)) ([0180388](https://github.com/steamicc/arduino-steami-lib/commit/01803883f87a975289db9e7c2551b864c45f63b1))

# [0.51.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.50.4...v0.51.0) (2026-12-02)


### Features

* **apds9960:** Add the color_lamp example ported from MicroPython. ([#426](https://github.com/steamicc/arduino-steami-lib/issues/426)) ([e85f217](https://github.com/steamicc/arduino-steami-lib/commit/e85f2178ebbb7bb75a1c556a501c6b01465047e3))

## [0.50.4](https://github.com/steamicc/arduino-steami-lib/compare/v0.50.3...v0.50.4) (2026-12-02)


### Bug Fixes

* **ble:** Make BleBeacon work on a V1c and advertise Beacon_M1..M3. ([#421](https://github.com/steamicc/arduino-steami-lib/issues/421)) ([e1f570c](https://github.com/steamicc/arduino-steami-lib/commit/e1f570cc801c2af8f4d89303ec88d215ab98e5dd))

## [0.50.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.50.2...v0.50.3) (2026-12-02)


### Bug Fixes

* **ism330dl:** Wait for a sample at the default range in begin(). ([#417](https://github.com/steamicc/arduino-steami-lib/issues/417)) ([8d50de9](https://github.com/steamicc/arduino-steami-lib/commit/8d50de9dcb99c5025b77eec808b4bd54c4e5b922)), closes [#416](https://github.com/steamicc/arduino-steami-lib/issues/416)

## [0.50.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.50.1...v0.50.2) (2026-11-30)

## [0.50.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.50.0...v0.50.1) (2026-11-30)


### Bug Fixes

* **tooling:** Declare the 64 MHz core clock in boards/steami.json. ([#381](https://github.com/steamicc/arduino-steami-lib/issues/381)) ([933b9fc](https://github.com/steamicc/arduino-steami-lib/commit/933b9fc5dd4a44725e740ca5c27de7833b54ab31)), closes [#380](https://github.com/steamicc/arduino-steami-lib/issues/380)

# [0.50.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.49.2...v0.50.0) (2026-11-29)


### Features

* **daplink_bridge:** Read the DAPLink firmware version over I2C. ([#375](https://github.com/steamicc/arduino-steami-lib/issues/375)) ([15ca4e9](https://github.com/steamicc/arduino-steami-lib/commit/15ca4e9e21f0041538b37f246f152b0e032f9078)), closes [#372](https://github.com/steamicc/arduino-steami-lib/issues/372)

## [0.49.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.49.1...v0.49.2) (2026-11-29)


### Bug Fixes

* **tooling:** Declare the 32 MHz core clock in boards/steami.json. ([#371](https://github.com/steamicc/arduino-steami-lib/issues/371)) ([b6d7e67](https://github.com/steamicc/arduino-steami-lib/commit/b6d7e676c6bc4614de8ef616131e420d355afaa8)), closes [#370](https://github.com/steamicc/arduino-steami-lib/issues/370)

## [0.49.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.49.0...v0.49.1) (2026-11-29)

# [0.49.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.48.2...v0.49.0) (2026-11-29)


### Features

* **steami_config:** Store the microphone dB SPL offset under mi. ([#364](https://github.com/steamicc/arduino-steami-lib/issues/364)) ([f413c52](https://github.com/steamicc/arduino-steami-lib/commit/f413c522bad3ff47038d492ca7cd558b2f14373e)), closes [#363](https://github.com/steamicc/arduino-steami-lib/issues/363)

## [0.48.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.48.1...v0.48.2) (2026-11-29)


### Bug Fixes

* **tooling:** Require STM32duinoBLE 1.5.0 or later in library.properties. ([#366](https://github.com/steamicc/arduino-steami-lib/issues/366)) ([354f5a0](https://github.com/steamicc/arduino-steami-lib/commit/354f5a0c5ce4a57d1776254692a56ac0553f3eeb)), closes [#365](https://github.com/steamicc/arduino-steami-lib/issues/365)

## [0.48.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.48.0...v0.48.1) (2026-11-29)


### Bug Fixes

* **steami_config:** Save no magnetometer calibration of an unturned board. ([#358](https://github.com/steamicc/arduino-steami-lib/issues/358)) ([cf23b94](https://github.com/steamicc/arduino-steami-lib/commit/cf23b94d3381d3faef42e0ba1772e0c709a674c5)), closes [#357](https://github.com/steamicc/arduino-steami-lib/issues/357) [#357](https://github.com/steamicc/arduino-steami-lib/issues/357)

# [0.48.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.47.1...v0.48.0) (2026-11-29)


### Features

* **board:** Add the SteamiMicrophone function class. ([#354](https://github.com/steamicc/arduino-steami-lib/issues/354)) ([aa774f7](https://github.com/steamicc/arduino-steami-lib/commit/aa774f7fb2fb43f0698253fd926cc5ae59e3d1c9)), closes [#353](https://github.com/steamicc/arduino-steami-lib/issues/353)

## [0.47.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.47.0...v0.47.1) (2026-11-28)


### Bug Fixes

* **steami_config:** Report save failures and refuse bad calibrations. ([#356](https://github.com/steamicc/arduino-steami-lib/issues/356)) ([4d26ddd](https://github.com/steamicc/arduino-steami-lib/commit/4d26dddc1582edb04978c8fbf3e941b37aa704dc)), closes [#355](https://github.com/steamicc/arduino-steami-lib/issues/355) [#355](https://github.com/steamicc/arduino-steami-lib/issues/355)

# [0.47.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.46.8...v0.47.0) (2026-11-28)


### Bug Fixes

* **board:** Keep the Buttons D-PAD working beside the sketch callbacks. ([#348](https://github.com/steamicc/arduino-steami-lib/issues/348)) ([7d90bc0](https://github.com/steamicc/arduino-steami-lib/commit/7d90bc066c9e117fb89c34ce4221610f4ab1cc3d)), closes [#347](https://github.com/steamicc/arduino-steami-lib/issues/347)


### Features

* **im34dt05:** Add dbfsToDbSpl, levelOffset and isAlive helpers. ([#352](https://github.com/steamicc/arduino-steami-lib/issues/352)) ([609b574](https://github.com/steamicc/arduino-steami-lib/commit/609b574ed9a4eaf0d134160d74808dc2619ff720)), closes [#351](https://github.com/steamicc/arduino-steami-lib/issues/351)

## [0.46.8](https://github.com/steamicc/arduino-steami-lib/compare/v0.46.7...v0.46.8) (2026-11-28)


### Bug Fixes

* **wsen-hids:** Make readOneShot() work on the V1a/V1b and add enableHeater(). ([#340](https://github.com/steamicc/arduino-steami-lib/issues/340)) ([5c113a1](https://github.com/steamicc/arduino-steami-lib/commit/5c113a192ea008ac0500bf5652c9a9c326aff9d5)), closes [micropython-steami-lib#425](https://github.com/micropython-steami-lib/issues/425) [#338](https://github.com/steamicc/arduino-steami-lib/issues/338)

## [0.46.7](https://github.com/steamicc/arduino-steami-lib/compare/v0.46.6...v0.46.7) (2026-11-28)


### Bug Fixes

* **board:** Report every button tap made between two slow calls. ([#346](https://github.com/steamicc/arduino-steami-lib/issues/346)) ([a9b785a](https://github.com/steamicc/arduino-steami-lib/commit/a9b785ad651090d3d68f3497d850f9ef066e8db4)), closes [#341](https://github.com/steamicc/arduino-steami-lib/issues/341) [#341](https://github.com/steamicc/arduino-steami-lib/issues/341) [#341](https://github.com/steamicc/arduino-steami-lib/issues/341)

## [0.46.6](https://github.com/steamicc/arduino-steami-lib/compare/v0.46.5...v0.46.6) (2026-11-28)


### Bug Fixes

* **lis2mdl:** Align the tilt-compensated heading with the STeaMi axes. ([#328](https://github.com/steamicc/arduino-steami-lib/issues/328)) ([a2c8d12](https://github.com/steamicc/arduino-steami-lib/commit/a2c8d12b951f79c44ed8a92928fb7d4fe772502a)), closes [steamicc/micropython-steami-lib#344](https://github.com/steamicc/micropython-steami-lib/issues/344) [#299](https://github.com/steamicc/arduino-steami-lib/issues/299) [steamicc/micropython-steami-lib#344](https://github.com/steamicc/micropython-steami-lib/issues/344) [steamicc/micropython-steami-lib#344](https://github.com/steamicc/micropython-steami-lib/issues/344)

## [0.46.5](https://github.com/steamicc/arduino-steami-lib/compare/v0.46.4...v0.46.5) (2026-11-28)


### Bug Fixes

* **mcp23009e:** Handle bus errors at interrupt registration and in poll(). ([#332](https://github.com/steamicc/arduino-steami-lib/issues/332)) ([df1dc5c](https://github.com/steamicc/arduino-steami-lib/commit/df1dc5c12d221dac4a1d738ef04e7c90051f6406)), closes [#330](https://github.com/steamicc/arduino-steami-lib/issues/330)

## [0.46.4](https://github.com/steamicc/arduino-steami-lib/compare/v0.46.3...v0.46.4) (2026-11-28)


### Bug Fixes

* **mcp23009e:** Leave EXTI line 0 to MENU in the examples and README. ([#345](https://github.com/steamicc/arduino-steami-lib/issues/345)) ([908bcc2](https://github.com/steamicc/arduino-steami-lib/commit/908bcc28c570de3a1f4ca37d685836fc3e6b5fa8)), closes [#344](https://github.com/steamicc/arduino-steami-lib/issues/344)

## [0.46.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.46.2...v0.46.3) (2026-11-28)


### Bug Fixes

* **bq27441:** Open the config session only once enterConfig succeeds. ([#336](https://github.com/steamicc/arduino-steami-lib/issues/336)) ([ecdc2f8](https://github.com/steamicc/arduino-steami-lib/commit/ecdc2f8af6d799cd8c0228402c59852c287f255f)), closes [#335](https://github.com/steamicc/arduino-steami-lib/issues/335)

## [0.46.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.46.1...v0.46.2) (2026-11-28)


### Bug Fixes

* **lis2mdl:** Keep the previous calibration when a min/max sample fails. ([#331](https://github.com/steamicc/arduino-steami-lib/issues/331)) ([150818f](https://github.com/steamicc/arduino-steami-lib/commit/150818fee4a5ac4e9eddda3d7febb25c93838f12)), closes [#329](https://github.com/steamicc/arduino-steami-lib/issues/329)

## [0.46.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.46.0...v0.46.1) (2026-11-28)


### Bug Fixes

* Make setTemperatureOffset() replace the two-point calibration. ([#324](https://github.com/steamicc/arduino-steami-lib/issues/324)) ([e63e332](https://github.com/steamicc/arduino-steami-lib/commit/e63e332c8ce22967b6081d6a2c3e303b7fe7ca6c)), closes [#323](https://github.com/steamicc/arduino-steami-lib/issues/323) [#79](https://github.com/steamicc/arduino-steami-lib/issues/79)

# [0.46.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.45.0...v0.46.0) (2026-11-28)


### Features

* **board:** Add named constants for the expander pads. ([#319](https://github.com/steamicc/arduino-steami-lib/issues/319)) ([e22a789](https://github.com/steamicc/arduino-steami-lib/commit/e22a789837770539aac4e087a00ae38258f72686)), closes [steamicc/micropython-steami-lib#494](https://github.com/steamicc/micropython-steami-lib/issues/494) [#318](https://github.com/steamicc/arduino-steami-lib/issues/318)
* **board:** Catch button taps made between two calls. ([#322](https://github.com/steamicc/arduino-steami-lib/issues/322)) ([1ec9f13](https://github.com/steamicc/arduino-steami-lib/commit/1ec9f1363d78fca4ac265b40fbe0ddaf95b0c4e8)), closes [#251](https://github.com/steamicc/arduino-steami-lib/issues/251)
* Expose the driver methods that only MicroPython offers. ([#317](https://github.com/steamicc/arduino-steami-lib/issues/317)) ([bd37dfa](https://github.com/steamicc/arduino-steami-lib/commit/bd37dfa7ec325be5a633a664ee7534e1c52e4f61)), closes [#316](https://github.com/steamicc/arduino-steami-lib/issues/316)

# [0.45.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.44.0...v0.45.0) (2026-11-28)


### Features

* **bq27441:** Add battery_logger and charging_monitor examples. ([#313](https://github.com/steamicc/arduino-steami-lib/issues/313)) ([6bd9572](https://github.com/steamicc/arduino-steami-lib/commit/6bd9572b061316be2bd7e6d3c5a71ceabfa1d3ca))
* **ism330dl:** Add the TiltMaze and DigitalLevel screen examples. ([#315](https://github.com/steamicc/arduino-steami-lib/issues/315)) ([6eb9d0b](https://github.com/steamicc/arduino-steami-lib/commit/6eb9d0b587da15928206a34a0530aaeac4eff370)), closes [#75](https://github.com/steamicc/arduino-steami-lib/issues/75) [#312](https://github.com/steamicc/arduino-steami-lib/issues/312)

# [0.44.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.43.0...v0.44.0) (2026-11-28)


### Features

* **daplink_flash:** Add info, read-back and gated erase examples. ([#311](https://github.com/steamicc/arduino-steami-lib/issues/311)) ([804da9f](https://github.com/steamicc/arduino-steami-lib/commit/804da9f16461eaf536ee41f7b201269289c70755)), closes [#78](https://github.com/steamicc/arduino-steami-lib/issues/78)

# [0.43.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.42.4...v0.43.0) (2026-11-28)


### Features

* **im34dt05:** Add the SoundLogger and VoiceActivityDetector examples. ([#308](https://github.com/steamicc/arduino-steami-lib/issues/308)) ([9c28f68](https://github.com/steamicc/arduino-steami-lib/commit/9c28f68c16942a5f4b26084cc6615cbdc9ec0d7a)), closes [#82](https://github.com/steamicc/arduino-steami-lib/issues/82)

## [0.42.4](https://github.com/steamicc/arduino-steami-lib/compare/v0.42.3...v0.42.4) (2026-11-28)


### Bug Fixes

* **mcp23009e:** Report every interrupt edge in order, with its level. ([#314](https://github.com/steamicc/arduino-steami-lib/issues/314)) ([ba81db4](https://github.com/steamicc/arduino-steami-lib/commit/ba81db40b36f49dd1f5062c1a8f2b6ff1061ef0f)), closes [steamicc/micropython-steami-lib#466](https://github.com/steamicc/micropython-steami-lib/issues/466) [#183](https://github.com/steamicc/arduino-steami-lib/issues/183) [#303](https://github.com/steamicc/arduino-steami-lib/issues/303)

## [0.42.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.42.2...v0.42.3) (2026-11-28)


### Bug Fixes

* **lis2mdl:** Read the field in one burst and report bus errors. ([#310](https://github.com/steamicc/arduino-steami-lib/issues/310)) ([90bbbd5](https://github.com/steamicc/arduino-steami-lib/commit/90bbbd58e22b120821352542a7583fb8aee24f21)), closes [#309](https://github.com/steamicc/arduino-steami-lib/issues/309) [#309](https://github.com/steamicc/arduino-steami-lib/issues/309)

## [0.42.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.42.1...v0.42.2) (2026-11-28)


### Bug Fixes

* **board:** Fall back to the legacy hts calibration for WSEN-HIDS. ([#301](https://github.com/steamicc/arduino-steami-lib/issues/301)) ([e8c725a](https://github.com/steamicc/arduino-steami-lib/commit/e8c725af6a213569e95d6851ffab0786b5f51fd5)), closes [#300](https://github.com/steamicc/arduino-steami-lib/issues/300)

## [0.42.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.42.0...v0.42.1) (2026-11-28)


### Bug Fixes

* **bme280:** Avoid left shifts of negative values in the compensation. ([#298](https://github.com/steamicc/arduino-steami-lib/issues/298)) ([93038de](https://github.com/steamicc/arduino-steami-lib/commit/93038ded586d6060e9484fab37cc47af421599e9)), closes [#259](https://github.com/steamicc/arduino-steami-lib/issues/259)

# [0.42.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.41.0...v0.42.0) (2026-11-28)


### Features

* **lis2mdl:** Add setTemperatureOffset() and keep setTempOffset() alias. ([#296](https://github.com/steamicc/arduino-steami-lib/issues/296)) ([f682d59](https://github.com/steamicc/arduino-steami-lib/commit/f682d59998e3b071eb7ce662396f10dcdd5f9583))

# [0.41.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.40.0...v0.41.0) (2026-11-27)


### Features

* **board:** Add the scrolling graph, the menu and SteamiHistory. ([#289](https://github.com/steamicc/arduino-steami-lib/issues/289)) ([cc05443](https://github.com/steamicc/arduino-steami-lib/commit/cc054437356205b5d8014cdaacd4587bf0536ecb))

# [0.40.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.39.1...v0.40.0) (2026-11-27)


### Features

* **board:** Draw round widgets, and V1c text in Spleen fonts. ([#277](https://github.com/steamicc/arduino-steami-lib/issues/277)) ([64b8db6](https://github.com/steamicc/arduino-steami-lib/commit/64b8db6b513de902ac30c72f7d134915bc8688bd)), closes [#287](https://github.com/steamicc/arduino-steami-lib/issues/287)

## [0.39.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.39.0...v0.39.1) (2026-11-27)


### Bug Fixes

* **board:** Wait for a sample at the new accelerometer range. ([#279](https://github.com/steamicc/arduino-steami-lib/issues/279)) ([946a24c](https://github.com/steamicc/arduino-steami-lib/commit/946a24c937d5754f95cfdc0aa19b3be770bf317b)), closes [#278](https://github.com/steamicc/arduino-steami-lib/issues/278)

# [0.39.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.38.0...v0.39.0) (2026-11-26)


### Features

* **im34dt05:** Add the IMP34DT05 microphone driver. ([#276](https://github.com/steamicc/arduino-steami-lib/issues/276)) ([e1a11a0](https://github.com/steamicc/arduino-steami-lib/commit/e1a11a0ed06edda78dae2cb196ea63c3fcdd2da8)), closes [#16](https://github.com/steamicc/arduino-steami-lib/issues/16) [#82](https://github.com/steamicc/arduino-steami-lib/issues/82) [hi#pass](https://github.com/hi/issues/pass) [hi#pass](https://github.com/hi/issues/pass) [hi#pass](https://github.com/hi/issues/pass)

# [0.38.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.37.0...v0.38.0) (2026-11-26)


### Features

* **board:** Lay out titles, values and bars on the screen. ([#274](https://github.com/steamicc/arduino-steami-lib/issues/274)) ([b960407](https://github.com/steamicc/arduino-steami-lib/commit/b960407cae8fc218d0d5b3b26cacbe74ce0a6031))

# [0.37.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.36.3...v0.37.0) (2026-11-26)


### Features

* **board:** Draw on the SSD1327 and GC9A01 screens. ([#270](https://github.com/steamicc/arduino-steami-lib/issues/270)) ([50d789a](https://github.com/steamicc/arduino-steami-lib/commit/50d789ab77ba2f5e6e51739743afaefe58a812aa)), closes [#266](https://github.com/steamicc/arduino-steami-lib/issues/266)

## [0.36.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.36.2...v0.36.3) (2026-11-26)


### Bug Fixes

* **gc9a01,ssd1327:** Initialise the panel driver members in place. ([#267](https://github.com/steamicc/arduino-steami-lib/issues/267)) ([f22b255](https://github.com/steamicc/arduino-steami-lib/commit/f22b255206a3129aaa4553ee410df7c25f653dfe)), closes [#266](https://github.com/steamicc/arduino-steami-lib/issues/266)

## [0.36.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.36.1...v0.36.2) (2026-11-26)


### Bug Fixes

* **ci:** Attach the examples archive to a draft release. ([#268](https://github.com/steamicc/arduino-steami-lib/issues/268)) ([5fdd119](https://github.com/steamicc/arduino-steami-lib/commit/5fdd119886510d136b6b3e3766bdbb7ff26ec3f3)), closes [#265](https://github.com/steamicc/arduino-steami-lib/issues/265)

## [0.36.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.36.0...v0.36.1) (2026-11-26)


### Bug Fixes

* **ssd1327:** Mark the writeCmd and writeData overrides. ([#264](https://github.com/steamicc/arduino-steami-lib/issues/264)) ([187ac10](https://github.com/steamicc/arduino-steami-lib/commit/187ac10b3ec125b39a4b27a0e8f5ea7fe8867381))

# [0.36.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.35.0...v0.36.0) (2026-11-26)


### Features

* **tooling:** Attach compiled examples to the distribution release. ([#262](https://github.com/steamicc/arduino-steami-lib/issues/262)) ([23d4a97](https://github.com/steamicc/arduino-steami-lib/commit/23d4a971573105294c30db718bdfd7989d4caf4f)), closes [#261](https://github.com/steamicc/arduino-steami-lib/issues/261)

# [0.35.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.34.0...v0.35.0) (2026-11-26)


### Features

* **board:** Add SteamiDisplay primitives on a memory backend. ([#258](https://github.com/steamicc/arduino-steami-lib/issues/258)) ([649221b](https://github.com/steamicc/arduino-steami-lib/commit/649221b40ca5814ab72725806e57fb43e9da2d1f))

# [0.34.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.33.0...v0.34.0) (2026-11-25)


### Features

* **board:** Add the motion, compass, light and button classes. ([#252](https://github.com/steamicc/arduino-steami-lib/issues/252)) ([0b12744](https://github.com/steamicc/arduino-steami-lib/commit/0b127442c8acd92762ea3ce0ac77f542cfeb6e18)), closes [#249](https://github.com/steamicc/arduino-steami-lib/issues/249)

# [0.33.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.32.0...v0.33.0) (2026-11-25)


### Features

* **vl53l1x:** Add practical usage examples. ([#250](https://github.com/steamicc/arduino-steami-lib/issues/250)) ([4cce660](https://github.com/steamicc/arduino-steami-lib/commit/4cce6605df8d9c1e67d7e22ca6cd8585c44a8989)), closes [#198](https://github.com/steamicc/arduino-steami-lib/issues/198) [#72](https://github.com/steamicc/arduino-steami-lib/issues/72) [#194](https://github.com/steamicc/arduino-steami-lib/issues/194)

# [0.32.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.31.1...v0.32.0) (2026-11-25)


### Features

* **board:** Add the first per-function classes. ([#248](https://github.com/steamicc/arduino-steami-lib/issues/248)) ([1cf0b0f](https://github.com/steamicc/arduino-steami-lib/commit/1cf0b0f1710c20505bb6e65f3cae67d461e9b9e8))

## [0.31.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.31.0...v0.31.1) (2026-11-25)


### Bug Fixes

* **board:** Claim every candidate chip in the BoardInfo example. ([#246](https://github.com/steamicc/arduino-steami-lib/issues/246)) ([25d95f7](https://github.com/steamicc/arduino-steami-lib/commit/25d95f783446c73d5acf1853a74f8a1bc15d027b)), closes [#245](https://github.com/steamicc/arduino-steami-lib/issues/245)

# [0.31.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.30.0...v0.31.0) (2026-11-25)


### Features

* **board:** Add SteamiBoard, board detection and shared drivers. ([#244](https://github.com/steamicc/arduino-steami-lib/issues/244)) ([c98082c](https://github.com/steamicc/arduino-steami-lib/commit/c98082c9dea99e4be24fc494a0423d7913b54f6a))

# [0.30.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.29.0...v0.30.0) (2026-11-24)


### Features

* Prefix the drivers with Steami to avoid Library Manager clashes ([#242](https://github.com/steamicc/arduino-steami-lib/issues/242)). ([008b93d](https://github.com/steamicc/arduino-steami-lib/commit/008b93db908c6c439504ee541016586ecb958709))

# [0.29.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.28.0...v0.29.0) (2026-11-24)


### Features

* **bme280:** Implement the Arduino driver for the V1c sensor ([#235](https://github.com/steamicc/arduino-steami-lib/issues/235)). ([b27c6dc](https://github.com/steamicc/arduino-steami-lib/commit/b27c6dcb0fabc153278aa2405be242bd3456febe))

# [0.28.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.27.0...v0.28.0) (2026-11-24)


### Features

* **daplink_flash:** Add the user file driver on the DAPLink bridge ([#167](https://github.com/steamicc/arduino-steami-lib/issues/167)). ([6513c3c](https://github.com/steamicc/arduino-steami-lib/commit/6513c3c3858eb75b2ba7bad33765c77cf960f67d)), closes [#12](https://github.com/steamicc/arduino-steami-lib/issues/12) [#32](https://github.com/steamicc/arduino-steami-lib/issues/32) [#177](https://github.com/steamicc/arduino-steami-lib/issues/177)

# [0.27.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.26.3...v0.27.0) (2026-11-24)


### Features

* **gc9a01:** Implement the Arduino driver for the V1c round TFT ([#234](https://github.com/steamicc/arduino-steami-lib/issues/234)). ([8d034e9](https://github.com/steamicc/arduino-steami-lib/commit/8d034e928249eb445fe1527e28b6328bc2e9fcc2)), closes [#15](https://github.com/steamicc/arduino-steami-lib/issues/15)

## [0.26.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.26.2...v0.26.3) (2026-11-24)


### Bug Fixes

* **daplink_bridge:** Read command errors before the firmware clears them ([#239](https://github.com/steamicc/arduino-steami-lib/issues/239)). ([03adca6](https://github.com/steamicc/arduino-steami-lib/commit/03adca6b4fe01bdc143065a44b492ce1509989de)), closes [#238](https://github.com/steamicc/arduino-steami-lib/issues/238)

## [0.26.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.26.1...v0.26.2) (2026-11-24)


### Bug Fixes

* **daplink_bridge:** Read the whole config zone, detect old firmwares ([#212](https://github.com/steamicc/arduino-steami-lib/issues/212)) ([337d138](https://github.com/steamicc/arduino-steami-lib/commit/337d138d1c53c84318740ce471b33724f965fac7))

## [0.26.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.26.0...v0.26.1) (2026-11-24)

# [0.26.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.25.1...v0.26.0) (2026-11-24)


### Features

* **bq27441:** Add battery_status and low_battery_alert examples. ([#188](https://github.com/steamicc/arduino-steami-lib/issues/188)) ([fa920df](https://github.com/steamicc/arduino-steami-lib/commit/fa920dfbaf6c07028205a80f38d0c1218304555c))

## [0.25.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.25.0...v0.25.1) (2026-11-24)


### Bug Fixes

* **ci:** Publish the Arduino package on published releases. ([#228](https://github.com/steamicc/arduino-steami-lib/issues/228)) ([484fd4b](https://github.com/steamicc/arduino-steami-lib/commit/484fd4bc9bbe6b87b86ddc4e4db5511ef5901d31)), closes [#227](https://github.com/steamicc/arduino-steami-lib/issues/227)

# [0.25.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.24.1...v0.25.0) (2026-11-24)


### Features

* **tooling:** Publish the drivers as one Arduino Library Manager package. ([#226](https://github.com/steamicc/arduino-steami-lib/issues/226)) ([9efdc10](https://github.com/steamicc/arduino-steami-lib/commit/9efdc101e7ec6678b829d0f5f47884ee0c398c58)), closes [#221](https://github.com/steamicc/arduino-steami-lib/issues/221)

## [0.24.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.24.0...v0.24.1) (2026-11-24)


### Bug Fixes

* **mcp23009e:** Rename example sketches and fix broken example links ([#218](https://github.com/steamicc/arduino-steami-lib/issues/218)). ([2ffc8ca](https://github.com/steamicc/arduino-steami-lib/commit/2ffc8caaa9b5c634fc13cd3fcc671a58b49730ff)), closes [#217](https://github.com/steamicc/arduino-steami-lib/issues/217) [#194](https://github.com/steamicc/arduino-steami-lib/issues/194) [#217](https://github.com/steamicc/arduino-steami-lib/issues/217)
* **tooling:** Really compile the examples in test-examples.py ([#223](https://github.com/steamicc/arduino-steami-lib/issues/223)). ([9f1bb72](https://github.com/steamicc/arduino-steami-lib/commit/9f1bb725a7e3d42ea0507e94ae419dae89b5280a)), closes [#222](https://github.com/steamicc/arduino-steami-lib/issues/222)

# [0.24.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.23.0...v0.24.0) (2026-09-16)


### Features

* **apds9960:** Implement Arduino driver ([#203](https://github.com/steamicc/arduino-steami-lib/issues/203)). ([9d3164f](https://github.com/steamicc/arduino-steami-lib/commit/9d3164f87eca854733ae9d2418705e7a0861b4ba)), closes [#204](https://github.com/steamicc/arduino-steami-lib/issues/204) [#205](https://github.com/steamicc/arduino-steami-lib/issues/205) [#210](https://github.com/steamicc/arduino-steami-lib/issues/210)

# [0.23.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.22.0...v0.23.0) (2026-09-15)


### Features

* **ism330dl:** Implement Arduino driver ([#199](https://github.com/steamicc/arduino-steami-lib/issues/199)). ([14c9136](https://github.com/steamicc/arduino-steami-lib/commit/14c9136cb0e301dc6918d631053f2ae5a9c833be)), closes [#201](https://github.com/steamicc/arduino-steami-lib/issues/201) [#202](https://github.com/steamicc/arduino-steami-lib/issues/202) [#209](https://github.com/steamicc/arduino-steami-lib/issues/209)

# [0.22.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.21.0...v0.22.0) (2026-09-14)


### Features

* **ssd1327:** Implement Arduino driver [#11](https://github.com/steamicc/arduino-steami-lib/issues/11) ([#192](https://github.com/steamicc/arduino-steami-lib/issues/192)). ([ed03c59](https://github.com/steamicc/arduino-steami-lib/commit/ed03c593cd1cffeee79ab41518fd97b9a63047af)), closes [#ifdef](https://github.com/steamicc/arduino-steami-lib/issues/ifdef) [#196](https://github.com/steamicc/arduino-steami-lib/issues/196)

# [0.21.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.20.0...v0.21.0) (2026-06-22)


### Features

* **vl53l1x:** Implement Arduino driver.  [#9](https://github.com/steamicc/arduino-steami-lib/issues/9) ([#191](https://github.com/steamicc/arduino-steami-lib/issues/191)) ([d78c4a3](https://github.com/steamicc/arduino-steami-lib/commit/d78c4a3480c6f9bce67e4848bdb29c4117005c7c))

# [0.20.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.19.0...v0.20.0) (2026-06-22)


### Features

* **lis2mdl:** Implement Arduino driver.  [#4](https://github.com/steamicc/arduino-steami-lib/issues/4) ([#190](https://github.com/steamicc/arduino-steami-lib/issues/190)) ([d89fc2a](https://github.com/steamicc/arduino-steami-lib/commit/d89fc2acaa1c6497403ba3433a447aefe5259780))

# [0.19.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.18.0...v0.19.0) (2026-05-27)


### Features

* **mcp23009e:** Add driver for the on-board GPIO expander. ([#172](https://github.com/steamicc/arduino-steami-lib/issues/172)) ([f3ca686](https://github.com/steamicc/arduino-steami-lib/commit/f3ca686afc36fd7e92124ddb22d9bc99cb465cb7))

# [0.18.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.17.0...v0.18.0) (2026-05-27)


### Features

* **bq27441:** Add driver for the on-board Li-Po fuel gauge. ([#171](https://github.com/steamicc/arduino-steami-lib/issues/171)) ([1d98747](https://github.com/steamicc/arduino-steami-lib/commit/1d98747eed10a959826b275226ccd85295d8cc46)), closes [hi#byte](https://github.com/hi/issues/byte) [#ifdef](https://github.com/steamicc/arduino-steami-lib/issues/ifdef)

# [0.17.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.16.0...v0.17.0) (2026-05-26)


### Features

* **wsen-hids:** Add examples. ([#160](https://github.com/steamicc/arduino-steami-lib/issues/160)) ([4b1759b](https://github.com/steamicc/arduino-steami-lib/commit/4b1759b87e5fa1e7ff65287c438549f94303ec62))

# [0.16.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.15.0...v0.16.0) (2026-05-26)


### Features

* **tooling:** Add YAML-driven qualification harness. ([#168](https://github.com/steamicc/arduino-steami-lib/issues/168)) ([b54f3af](https://github.com/steamicc/arduino-steami-lib/commit/b54f3afc8b564b103c0fc953336a4ea8321c9906)), closes [#124](https://github.com/steamicc/arduino-steami-lib/issues/124)

# [0.15.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.14.0...v0.15.0) (2026-05-26)


### Features

* **ble:** Add hot/cold treasure hunt example with BLE RSSI. ([#141](https://github.com/steamicc/arduino-steami-lib/issues/141)) ([0b9fe61](https://github.com/steamicc/arduino-steami-lib/commit/0b9fe61e8a4cd0477ca9cc5bad31bae5177b4c62))

# [0.14.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.13.0...v0.14.0) (2026-05-26)


### Features

* **ble:** Add BLE indoor map with real-time serial display. ([#150](https://github.com/steamicc/arduino-steami-lib/issues/150)) ([3e86103](https://github.com/steamicc/arduino-steami-lib/commit/3e861034c71cd7b7de024950567e1d9785917279))

# [0.13.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.12.0...v0.13.0) (2026-05-26)


### Features

* **ble:** Add BLE trilateration indoor positioning example. ([#147](https://github.com/steamicc/arduino-steami-lib/issues/147)) ([89c5cc1](https://github.com/steamicc/arduino-steami-lib/commit/89c5cc1b133cb4eb003be04c207ebab5e4a7beb6))

# [0.12.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.11.0...v0.12.0) (2026-05-26)


### Features

* **ble:** Add BLE RSSI room mapper example with CSV export. ([#142](https://github.com/steamicc/arduino-steami-lib/issues/142)) ([a966bec](https://github.com/steamicc/arduino-steami-lib/commit/a966bec490106f3204aaf69fa17efc9d9c6eed00))

# [0.11.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.10.0...v0.11.0) (2026-05-26)


### Features

* **ble:** Add RSSI proximity detector example. ([#140](https://github.com/steamicc/arduino-steami-lib/issues/140)) ([85124fb](https://github.com/steamicc/arduino-steami-lib/commit/85124fbe5eb30c8349e225f5fa198c1a640a0d84))

# [0.10.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.9.0...v0.10.0) (2026-05-26)


### Features

* **ble:** Add BLE beacon advertising example with WSEN-HIDS sensor. ([#139](https://github.com/steamicc/arduino-steami-lib/issues/139)) ([43ec925](https://github.com/steamicc/arduino-steami-lib/commit/43ec92559fe3c39020cb023f8a9fe08c17e5a219))

# [0.9.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.8.0...v0.9.0) (2026-05-26)


### Features

* **wsen-hids:** Add basic driver. ([#131](https://github.com/steamicc/arduino-steami-lib/issues/131)) ([e0cab75](https://github.com/steamicc/arduino-steami-lib/commit/e0cab752a3f58da090babc7d70bafa6a0aab70ea)), closes [#pragma](https://github.com/steamicc/arduino-steami-lib/issues/pragma) [steamicc/micropython-steami-lib#425](https://github.com/steamicc/micropython-steami-lib/issues/425) [hi#level](https://github.com/hi/issues/level) [steamicc/micropython-steami-lib#425](https://github.com/steamicc/micropython-steami-lib/issues/425) [steamicc/micropython-steami-lib#425](https://github.com/steamicc/micropython-steami-lib/issues/425)

# [0.8.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.7.4...v0.8.0) (2026-04-29)


### Features

* **daplink_bridge:** Implement Arduino driver. ([#161](https://github.com/steamicc/arduino-steami-lib/issues/161)) ([4b7ab0b](https://github.com/steamicc/arduino-steami-lib/commit/4b7ab0b85a6316e6079d0654c789bec9992fefe4)), closes [#156](https://github.com/steamicc/arduino-steami-lib/issues/156)

## [0.7.4](https://github.com/steamicc/arduino-steami-lib/compare/v0.7.3...v0.7.4) (2026-04-29)

## [0.7.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.7.2...v0.7.3) (2026-04-29)

## [0.7.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.7.1...v0.7.2) (2026-04-29)

## [0.7.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.7.0...v0.7.1) (2026-04-28)

# [0.7.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.6.0...v0.7.0) (2026-04-28)


### Features

* **wsen-pads:** Add three practical example sketches. ([#152](https://github.com/steamicc/arduino-steami-lib/issues/152)) ([f6bc295](https://github.com/steamicc/arduino-steami-lib/commit/f6bc2950d9d307a1a985ed3d637d68ef12d9beae)), closes [#69](https://github.com/steamicc/arduino-steami-lib/issues/69)

# [0.6.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.5.0...v0.6.0) (2026-04-28)


### Features

* **wsen-pads:** Implement Arduino driver. ([#143](https://github.com/steamicc/arduino-steami-lib/issues/143)) ([86a17d8](https://github.com/steamicc/arduino-steami-lib/commit/86a17d82f76ea5c4e8844cd5bf9cdb56e3bb1bc8)), closes [#5](https://github.com/steamicc/arduino-steami-lib/issues/5) [#25](https://github.com/steamicc/arduino-steami-lib/issues/25)

# [0.5.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.4.0...v0.5.0) (2026-04-28)


### Features

* **tooling:** Add capture-<driver>/<example> for boot serial capture. ([#138](https://github.com/steamicc/arduino-steami-lib/issues/138)) ([6e23015](https://github.com/steamicc/arduino-steami-lib/commit/6e23015cfbd46ffdcc8af1cb1fea561d02e570b6))

# [0.4.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.3.0...v0.4.0) (2026-04-28)


### Features

* **tooling:** Add per-example flash- targets and list-examples ([#133](https://github.com/steamicc/arduino-steami-lib/issues/133)) ([df21d26](https://github.com/steamicc/arduino-steami-lib/commit/df21d26ceb0241e1dd441231eba9f6b83643a6c3))

# [0.3.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.2.5...v0.3.0) (2026-04-23)


### Features

* Add ble scope. ([#146](https://github.com/steamicc/arduino-steami-lib/issues/146)) ([63b1734](https://github.com/steamicc/arduino-steami-lib/commit/63b17341dc9f82f396ba00ff4b9fc3777c1f3a58)), closes [#145](https://github.com/steamicc/arduino-steami-lib/issues/145) [#Changes](https://github.com/steamicc/arduino-steami-lib/issues/Changes)

## [0.2.5](https://github.com/steamicc/arduino-steami-lib/compare/v0.2.4...v0.2.5) (2026-04-22)

## [0.2.4](https://github.com/steamicc/arduino-steami-lib/compare/v0.2.3...v0.2.4) (2026-04-22)

## [0.2.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.2.2...v0.2.3) (2026-04-22)

## [0.2.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.2.1...v0.2.2) (2026-04-22)

## [0.2.1](https://github.com/steamicc/arduino-steami-lib/compare/v0.2.0...v0.2.1) (2026-04-22)

# [0.2.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.1.0...v0.2.0) (2026-04-21)


### Bug Fixes

* **hts221:** Make temperature_alarm beep non-blocking for true 100/100 ms. ([8c670b0](https://github.com/steamicc/arduino-steami-lib/commit/8c670b0d4ce9bea7ced201154645574e800354e4))
* **hts221:** Return NaN from dewPoint() when humidity is zero. ([6b2efaa](https://github.com/steamicc/arduino-steami-lib/commit/6b2efaa369e8f32ff21a2a0643fc2e15bf618a94))
* **hts221:** Wait for USB CDC enumeration in example setup(). ([0a3942d](https://github.com/steamicc/arduino-steami-lib/commit/0a3942d9cbc1f0291a7713e19f3b26ba264aefb8))


### Features

* **hts221:** Add three practical example sketches. ([75d6205](https://github.com/steamicc/arduino-steami-lib/commit/75d620530430056de64201b659905bb467aa62a7))

# [0.1.0](https://github.com/steamicc/arduino-steami-lib/compare/v0.0.6...v0.1.0) (2026-04-21)


### Bug Fixes

* **hts221:** Surface waitForDataReady timeouts and short I2C reads. ([b6d983f](https://github.com/steamicc/arduino-steami-lib/commit/b6d983fd0f03cee95f71c7df5b16d12e25618b01))
* **hts221:** Use the STeaMi internal I2C bus in the smoke-test and example. ([874421d](https://github.com/steamicc/arduino-steami-lib/commit/874421dbbc6a2534ebc5f57a8b8dcac252a21f0d))
* **tooling:** Pin mock millis() to uint32_t and correct the comment. ([727f45f](https://github.com/steamicc/arduino-steami-lib/commit/727f45fb5553c3836ba2901644a1f6a048267050))


### Features

* Exercise HTS221 in the smoke-test sketch. ([8294d53](https://github.com/steamicc/arduino-steami-lib/commit/8294d53b4ce254572693ccf3adab1f1262c6d31e)), closes [#102](https://github.com/steamicc/arduino-steami-lib/issues/102)
* **hts221:** Add driver implementing the STeaMi convention API. ([7516e54](https://github.com/steamicc/arduino-steami-lib/commit/7516e54a70bee385a87e1480ad619b6734c85c76))

## [0.0.6](https://github.com/steamicc/arduino-steami-lib/compare/v0.0.5...v0.0.6) (2026-04-21)

## [0.0.5](https://github.com/steamicc/arduino-steami-lib/compare/v0.0.4...v0.0.5) (2026-04-21)


### Bug Fixes

* Capture every byte of a multi-byte I2C write in the Wire mock. ([dd4dac7](https://github.com/steamicc/arduino-steami-lib/commit/dd4dac70c7bcf2b6feca79bd4f873804181774fb))
* Track current register pointer per I2C address in Wire mock. ([a6fab3d](https://github.com/steamicc/arduino-steami-lib/commit/a6fab3d241540abae01317eedf0906c2b97a11fd))

## [0.0.4](https://github.com/steamicc/arduino-steami-lib/compare/v0.0.3...v0.0.4) (2026-04-21)


### Bug Fixes

* Inline mock Wire instance to guarantee it links into native tests. ([393d22b](https://github.com/steamicc/arduino-steami-lib/commit/393d22b12d16352fb46b332ba37623fd54ebe837))
* Use test-native in make ci to keep it board-less. ([fb6444c](https://github.com/steamicc/arduino-steami-lib/commit/fb6444cc0099fa2c6b0ea8c2ae99378947232f25))

## [0.0.3](https://github.com/steamicc/arduino-steami-lib/compare/v0.0.2...v0.0.3) (2026-04-21)

## [0.0.2](https://github.com/steamicc/arduino-steami-lib/compare/v0.0.1...v0.0.2) (2026-04-21)


### Bug Fixes

* **board:** Align flash and RAM sizes with STM32duino STeaMi entry. ([13c0810](https://github.com/steamicc/arduino-steami-lib/commit/13c0810a92eef348a40fcc9bffa53d002ecae33c))
* Point PlatformIO at the repo's tests/ directory. ([37d70a0](https://github.com/steamicc/arduino-steami-lib/commit/37d70a06b3f1e4da520b909ba0f313fa50e236cf))
* Set CMSIS-DAP as the default and onboard debug tool. ([db72f21](https://github.com/steamicc/arduino-steami-lib/commit/db72f21881d9d0e5fbe2e0b0d94667386d03db89))
* Skip make test when no test/ directory exists. ([76a7d4c](https://github.com/steamicc/arduino-steami-lib/commit/76a7d4c59ab80d482f1d7dbcc59389a995bde2bc))
* Use STM32WB55_CM4.svd for CPU1 peripheral debug symbols. ([bc725f8](https://github.com/steamicc/arduino-steami-lib/commit/bc725f8669f3649bd49910079df5f5dbbc4813c1))
