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
DRIVERS  := bme280 wsen-hids wsen-pads ism330dl lis2mdl apds9960
INCLUDES := -Ihelpers -I$(ROOT)/tests/shared -I$(ROOT)/codal/inc -I$(ROOT)/lib/steami_platform/src $(DRIVERS:%=-I$(ROOT)/lib/%/src) -isystem $(UNITY)/src
SOURCES  := $(wildcard $(ROOT)/codal/source/*.cpp) $(ROOT)/lib/steami_platform/src/SteamiI2cDevice.cpp $(foreach d,$(DRIVERS),$(wildcard $(ROOT)/lib/$(d)/src/*Core.cpp))
FLAGS    := -g -O1 -Wall -Wextra -Werror -funsigned-char -DSTEAMI_CODAL $(INCLUDES)

# The STM32 target of CODAL builds in C++23, without exceptions nor RTTI.
CXXFLAGS := -std=c++23 -fno-exceptions -fno-rtti

.PHONY: plain asan
plain asan: $(UNITY)
	@set -e; for suite in $(SUITES); do \
	  out=$(BUILD)/$@/$$suite; mkdir -p $$out; \
	  $(CC) $(FLAGS) $(SANITIZE) -c $(UNITY)/src/unity.c -o $$out/unity.o; \
	  $(CXX) $(CXXFLAGS) $(FLAGS) $(SANITIZE) $$suite/test_main.cpp $(SOURCES) $$out/unity.o -o $$out/test; \
	  echo "== $$suite"; $$out/test; \
	done

asan: SANITIZE := -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer

$(UNITY):
	mkdir -p $(BUILD)
	rm -rf $@.tmp
	git init -q $@.tmp
	git -C $@.tmp fetch -q --depth 1 https://github.com/ThrowTheSwitch/Unity $(UNITY_COMMIT)
	git -C $@.tmp checkout -q FETCH_HEAD
	mv $@.tmp $@
