# Security Policy

## Supported Versions

| Version | Supported |
|---------|-----------|
| latest release | Yes |
| older releases | No |

Only the most recent tagged release receives security updates. Releases are
published by semantic-release (tags `vX.Y.Z`, see the
[releases page](https://github.com/steamicc/arduino-steami-lib/releases)); the
same version is published to the Arduino Library Manager as the "STeaMi"
library ([steamicc/arduino-steami](https://github.com/steamicc/arduino-steami)).
A fix ships in a new release: update the library to get it.

## Reporting a Vulnerability

If you discover a security vulnerability in this project, please report it responsibly.

**Do not open a public issue.**

Instead, use one of the following methods:

1. **GitHub Security Advisories** (preferred): use the [Report a vulnerability](https://github.com/steamicc/arduino-steami-lib/security/advisories/new) button on the Security tab of this repository.
2. **Email**: contact the maintainers at [sebastien.nedjar@univ-amu.fr](mailto:sebastien.nedjar@univ-amu.fr).

Please include:

* A description of the vulnerability
* Steps to reproduce or a proof of concept
* The affected version(s)
* Any potential impact

## Response

We will acknowledge your report within **7 days** and aim to provide a fix or mitigation within **30 days**, depending on severity.

## Scope

This policy covers the Arduino driver library code in `lib/`, the board
definition in `boards/`, the build/CI tooling (`scripts/`, `.github/`) and the
Library Manager package built from them
([steamicc/arduino-steami](https://github.com/steamicc/arduino-steami)).

Some drivers write to the DAPLink interface chip of the board over the internal
I2C bus (`daplink_bridge`, `daplink_flash`, `steami_config`): the user file in
the external flash and the 1 KB config zone. A bug that lets a sketch corrupt
data outside the area a driver documents, or leave the DAPLink chip unusable, is
in scope.

It does **not** cover:

* The DAPLink firmware itself ([steamicc/DAPLink](https://github.com/steamicc/DAPLink)): send a vulnerability in it to the email contact above, not to a public issue
* The STM32 Arduino core and STM32duinoBLE (report upstream at [stm32duino](https://github.com/stm32duino))
* The STeaMi board hardware
* Third-party dependencies (npm packages, Python packages, PlatformIO packages — report upstream to the respective package maintainers)

## Automated Security

This repository has the following GitHub security features enabled:

* **Dependabot alerts** for dependency vulnerability detection
* **CodeQL analysis** for static security analysis (`.github/workflows/codeql.yml`)
