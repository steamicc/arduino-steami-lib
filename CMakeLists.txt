# SPDX-License-Identifier: GPL-3.0-or-later
#
# This library for CODAL. The build of CODAL includes this file; Arduino and PlatformIO ignore it.
# Usage: see codal/README.md.

project(arduino-steami-lib)

include("${CODAL_UTILS_LOCATION}")

# The drivers that have a core (lib/<name>/src/Steami<Chip>Core.cpp) and a CODAL class.
set(STEAMI_DRIVERS bme280 wsen-hids wsen-pads ism330dl lis2mdl apds9960 vl53l1x bq27441 mcp23009e
    daplink_bridge daplink_flash steami_config im34dt05 gc9a01 ssd1327)

# codal/inc comes first: its headers have the names of the Arduino ones of lib/<name>/src.
set(STEAMI_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
set(STEAMI_INCLUDES ${STEAMI_ROOT}/codal/inc ${STEAMI_ROOT}/lib/steami_platform/src)
file(GLOB STEAMI_SOURCES ${STEAMI_ROOT}/codal/source/*.cpp)
list(APPEND STEAMI_SOURCES ${STEAMI_ROOT}/lib/steami_platform/src/SteamiI2cDevice.cpp)

foreach(DRIVER ${STEAMI_DRIVERS})
    file(GLOB CORE ${STEAMI_ROOT}/lib/${DRIVER}/src/*Core.cpp)
    list(APPEND STEAMI_SOURCES ${CORE})
    list(APPEND STEAMI_INCLUDES ${STEAMI_ROOT}/lib/${DRIVER}/src)
endforeach()

# The filter and the capture of the microphone.
list(APPEND STEAMI_SOURCES
    ${STEAMI_ROOT}/lib/im34dt05/src/SteamiPdmFilter.cpp
    ${STEAMI_ROOT}/lib/im34dt05/src/SteamiPdmSai.cpp)

# The board: the release (V1a, V1b, V1c), and one class for each quantity. The other files of
# steami_board need Arduino.
foreach(PART
    Accelerometer Battery Board Buttons Color Compass Display Distance Font FontSpleen Gesture
    Gyroscope Handle Humidity Led Light Magnetometer Microphone Pad Pressure Proximity Radio RadioMsg
    Screen Temperature Trig UsbFile Value)
    list(APPEND STEAMI_SOURCES ${STEAMI_ROOT}/lib/steami_board/src/Steami${PART}.cpp)
endforeach()
list(APPEND STEAMI_INCLUDES ${STEAMI_ROOT}/lib/steami_board/src)

add_library(arduino-steami-lib ${STEAMI_SOURCES})
target_compile_definitions(arduino-steami-lib PUBLIC STEAMI_CODAL=1)
target_include_directories(arduino-steami-lib PUBLIC ${STEAMI_INCLUDES})
target_link_libraries(arduino-steami-lib codal-stm32-STEAM32_WB55RG codal-stm32 codal-core)
