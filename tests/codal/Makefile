# SPDX-License-Identifier: GPL-3.0-or-later
#
# Tests of codal/ on the computer: the real sources, with the fakes of helpers/ for CODAL.
# From the root: make test-codal and make test-codal-asan.

BUILD  := ../../build/test-codal
ROOT   := ../..
SUITES := $(patsubst %/test_main.cpp,%,$(wildcard test_*/test_main.cpp))

# Unity v2.6.1
UNITY_COMMIT := cbcd08fa7de711053a3deec6339ee89cad5d2697
UNITY        := $(BUILD)/unity-$(UNITY_COMMIT)

# As CMakeLists.txt: codal/inc before lib/<driver>/src.
DRIVERS  := bme280 wsen-hids wsen-pads ism330dl lis2mdl apds9960 vl53l1x bq27441 mcp23009e daplink_bridge daplink_flash steami_config im34dt05 gc9a01 ssd1327
BOARD    := Accelerometer Battery Board Buttons Color Compass Display Distance Font FontSpleen Gesture Gyroscope Handle Humidity Led Light Magnetometer Microphone Pad Pressure Proximity Radio RadioMsg Screen Temperature Trig UsbFile Value
INCLUDES := -Ihelpers -I$(ROOT)/tests/shared -I$(ROOT)/codal/inc -I$(ROOT)/lib/steami_platform/src $(DRIVERS:%=-I$(ROOT)/lib/%/src) -I$(ROOT)/lib/steami_board/src -isystem $(UNITY)/src
SOURCES  := $(wildcard $(ROOT)/codal/source/*.cpp) $(ROOT)/lib/steami_platform/src/SteamiI2cDevice.cpp $(foreach d,$(DRIVERS),$(wildcard $(ROOT)/lib/$(d)/src/*Core.cpp))
SOURCES  += $(ROOT)/lib/im34dt05/src/SteamiPdmFilter.cpp $(ROOT)/lib/im34dt05/src/SteamiPdmSai.cpp $(ROOT)/lib/steami_platform/src/SteamiPlatformDefault.cpp
SOURCES  += $(BOARD:%=$(ROOT)/lib/steami_board/src/Steami%.cpp)
FLAGS    := -g -O1 -Wall -Wextra -Werror -funsigned-char -DSTEAMI_CODAL $(INCLUDES)

# The STM32 target of CODAL builds in C++23, without exceptions nor RTTI.
CXXFLAGS := -std=c++23 -fno-exceptions -fno-rtti

# The sources are compiled once for all the suites, one folder per variant.
.PHONY: plain asan run
plain asan: $(UNITY)
	@$(MAKE) --no-print-directory -j$(JOBS) VARIANT=$@ build
	@$(MAKE) --no-print-directory VARIANT=$@ run

JOBS    ?= 4
VARIANT ?= plain
OUT     := $(BUILD)/$(VARIANT)
ifeq ($(VARIANT),asan)
SANITIZE := -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
endif

OBJECTS := $(addprefix $(OUT)/,$(notdir $(SOURCES:.cpp=.o))) $(OUT)/unity.o
TESTS   := $(SUITES:%=$(OUT)/%)
vpath %.cpp $(sort $(dir $(SOURCES)))

.PHONY: build
.SECONDARY:
build: $(TESTS)

run:
	@set -e; for suite in $(SUITES); do echo "== $$suite"; $(OUT)/$$suite; done

$(OUT):
	@mkdir -p $@

# Everything is compiled again when the flags or the list of drivers change.
$(OUT)/unity.o: $(UNITY)/src/unity.c Makefile | $(OUT)
	@$(CC) $(FLAGS) $(SANITIZE) -c $< -o $@

$(OUT)/%.o: %.cpp Makefile | $(OUT)
	@$(CXX) $(CXXFLAGS) $(FLAGS) $(SANITIZE) -MMD -MP -c $< -o $@

$(OUT)/test_%.o: test_%/test_main.cpp Makefile | $(OUT)
	@$(CXX) $(CXXFLAGS) $(FLAGS) $(SANITIZE) -MMD -MP -c $< -o $@

$(OUT)/test_%: $(OUT)/test_%.o $(OBJECTS)
	@$(CXX) $(SANITIZE) $^ -o $@

-include $(wildcard $(OUT)/*.d)

$(UNITY):
	mkdir -p $(BUILD)
	rm -rf $@.tmp
	git init -q $@.tmp
	git -C $@.tmp fetch -q --depth 1 https://github.com/ThrowTheSwitch/Unity $(UNITY_COMMIT)
	git -C $@.tmp checkout -q FETCH_HEAD
	mv $@.tmp $@
