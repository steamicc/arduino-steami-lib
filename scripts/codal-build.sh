#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds tests/codal/app, board and radio with this library for a STeaMi, with the real CODAL:
# build/codal/app.hex, board.hex and radio.hex.
# Always with the tools of the CODAL image, in Docker: a recent CMake refuses the CMakeLists.txt of CODAL.
#
# Usage: scripts/codal-build.sh

set -eu

IMAGE=letssteam/makecode-toolchain:latest@sha256:957c27d3d589234f31a24e7ecb4dd5dc336055413b0161c751c3fbfeeef5f909

# Exact versions, never a branch: a change of CODAL comes here on purpose.
CODAL=2732d6f1ca3c2439380005ef2aae3b7c34fd2fe9
CODAL_CORE=9d1788c9d4bf0fed0597a6056a103febf5e4eea1
CODAL_STM32=7c998cf471c0eb1db8da73d29c23b42492b4f4bb
CODAL_STEAMI=da2f1a015a7e4740253e0f53514bd6b9d73e983c

cd "$(dirname "$0")/.."
OUT=build/codal
PROGRAMS="app board radio"

# fetch FOLDER URL COMMIT: nothing to download when the folder already has that commit.
fetch() {
    if [ "$(cat "$1/.commit" 2>/dev/null || true)" = "$3" ]; then
        return
    fi
    rm -rf "${1:?}"
    git init -q "$1"
    git -C "$1" fetch -q --depth 1 "$2" "$3"
    git -C "$1" -c advice.detachedHead=false checkout -q FETCH_HEAD
    echo "$3" > "$1/.commit"
}

if [ -z "${CODAL_IN_DOCKER:-}" ]; then
    fetch "$OUT" https://github.com/letssteam/codal "$CODAL"
    mkdir -p "$OUT/libraries"
    fetch "$OUT/libraries/codal-core" https://github.com/letssteam/codal-core "$CODAL_CORE"
    fetch "$OUT/libraries/codal-stm32" https://github.com/letssteam/codal-stm32 "$CODAL_STM32"
    fetch "$OUT/libraries/codal-stm32-STEAM32_WB55RG" \
        https://github.com/steamicc/codal-stm32-STEAM32_WB55RG "$CODAL_STEAMI"

    # What a CODAL program gets: this library, as it is now.
    LIB="$OUT/libraries/arduino-steami-lib"
    rm -rf "$LIB" "$OUT/source" "$OUT/build" "$OUT"/*.hex
    mkdir -p "$LIB"
    cp -R CMakeLists.txt codal lib "$LIB"
    cat > "$OUT/codal.json" <<'JSON'
{
  "target": {
    "name": "codal-stm32-STEAM32_WB55RG",
    "url": "https://github.com/steamicc/codal-stm32-STEAM32_WB55RG",
    "branch": "main",
    "type": "git",
    "dev": true
  },
  "libraries": [
    {
      "name": "arduino-steami-lib",
      "url": "https://github.com/steamicc/arduino-steami-lib",
      "branch": "main",
      "type": "git"
    }
  ]
}
JSON
fi

if [ -n "${CODAL_IN_DOCKER:-}" ]; then
    # One after the other in the same folder: CODAL itself is compiled once.
    for program in $PROGRAMS; do
        rm -rf "$OUT/source" "$OUT/STM32.hex"
        cp -R "tests/codal/$program" "$OUT/source"
        (cd "$OUT" && python3 build.py && arm-none-eabi-size build/STM32)
        mv "$OUT/STM32.hex" "$OUT/$program.hex"  # build.py ends well even when the build failed
    done
else
    docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp -e CODAL_IN_DOCKER=1 \
        -v "$PWD:/work" -w /work "$IMAGE" sh scripts/codal-build.sh
fi
