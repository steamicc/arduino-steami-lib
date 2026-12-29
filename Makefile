.DEFAULT_GOAL := help

.ONESHELL: # Applies to every targets

include env.mk

PIO := .venv/bin/pio
PYTHON := .venv/bin/python3
EXAMPLES_ROOT := lib

# --- Setup ---

# npm install is re-run only when package.json changes
node_modules/.package-lock.json: package.json package-lock.json
	npm install
	@touch $@

# Python-based tooling (PlatformIO, clang-format, clang-tidy) is installed
# in a local virtualenv so nothing pollutes the system Python. Versions are
# pinned in requirements.txt; each tool target depends on that file so a
# version bump re-triggers pip install on the next make invocation.
.venv:
	python3 -m venv .venv
	.venv/bin/pip install --upgrade pip

# Touch the target after pip install so make's mtime comparison stops
# re-firing — pip install of an already-satisfied package is a no-op
# that doesn't refresh the installed binary's timestamp, and without
# the touch the "requirements.txt newer than target" check stays true
# forever and pip runs on every make invocation.
.venv/bin/pio: requirements.txt | .venv
	.venv/bin/pip install -c requirements.txt platformio
	@test -x $@ && touch $@

.venv/bin/clang-format: requirements.txt | .venv
	.venv/bin/pip install -c requirements.txt clang-format
	@test -x $@ && touch $@

.venv/bin/clang-tidy: requirements.txt | .venv
	.venv/bin/pip install -c requirements.txt clang-tidy
	@test -x $@ && touch $@

.venv/bin/ruff: requirements.txt | .venv
	.venv/bin/pip install -c requirements.txt ruff
	@test -x $@ && touch $@

.venv/bin/codespell: requirements.txt | .venv
	.venv/bin/pip install -c requirements.txt codespell
	@test -x $@ && touch $@

.venv/bin/pytest: requirements.txt | .venv
	.venv/bin/pip install -c requirements.txt pytest pyserial
	@test -x $@ && touch $@

.PHONY: install-pio
install-pio: .venv/bin/pio ## Install PlatformIO in the local venv

.PHONY: install-lint
install-lint: .venv/bin/clang-format .venv/bin/clang-tidy .venv/bin/ruff .venv/bin/codespell ## Install lint tools in the local venv

.PHONY: prepare
prepare: node_modules/.package-lock.json ## Install git hooks
	husky

.PHONY: setup
setup: install install-pio install-lint prepare ## Full dev environment setup

.PHONY: install
install: node_modules/.package-lock.json ## Install dev tools (npm)

# --- Formatting ---

.PHONY: format-check
format-check: .venv/bin/clang-format ## Check formatting with clang-format
	find lib/ src/ tests/ codal/ -name '*.h' -o -name '*.cpp' -o -name '*.ino' | xargs clang-format --dry-run --Werror

.PHONY: format-fix
format-fix: .venv/bin/clang-format ## Auto-fix formatting in place
	find lib/ src/ tests/ codal/ -name '*.h' -o -name '*.cpp' -o -name '*.ino' | xargs clang-format -i

# --- Linting ---
# lint is a meta-target — it aggregates every static check we run on the
# source tree. Each sub-target is runnable on its own.

# Driver source files analysed by clang-tidy. Listed via $(shell) so
# the set is current each time make runs. Headers and library.properties
# are tracked separately as Make-level dependencies of
# compile_commands.json — clang-tidy itself only runs on the .cpp files
# below — because PlatformIO's library dependency finder follows
# `#include` directives and `depends=` entries. A new include in a
# header (e.g. one driver pulling in another's public API) or a new
# `depends=` line changes the resolved `-I` paths but wouldn't
# otherwise trigger a compile_commands.json refresh.
DRIVER_SOURCES := $(shell find lib -type f -path '*/src/*.cpp')
DRIVER_HEADERS := $(shell find lib -type f -path '*/src/*.h')
DRIVER_LIBPROPS := $(shell find lib -type f -name 'library.properties')

# compile_commands.json is regenerated whenever platformio.ini, the
# board JSON, the driver source/header set, or any library.properties
# changes — clang-tidy needs the exact compile flags PIO used for
# every file it analyses, including the resolved `-I` paths from LDF.
# Adding a new driver, a new cross-driver include, or a new `depends=`
# entry forces a DB refresh so tidy doesn't fall back to guessed flags.
# Generated from the native env because host compile handles the STL
# / headers cleanly (the ARM cross-compile toolchain trips clang-tidy
# up).
compile_commands.json: .venv/bin/pio platformio.ini boards/steami.json $(DRIVER_SOURCES) $(DRIVER_HEADERS) $(DRIVER_LIBPROPS)
	$(PIO) run -t compiledb -e native

# Every driver's src/ directory is added to clang-tidy's include path
# so that cross-driver `#include`s (e.g. daplink_flash → daplink_bridge)
# resolve regardless of whether the consumer is in compile_commands.json.
# PlatformIO only compiles in the native env what the smoke-test sketch
# pulls in (via LDF), so non-included drivers get default flags from
# clang-tidy's compile_commands fallback — without these extras a header
# that references another driver's API would fail with "file not found"
# even though the include declaration is correct.
LIB_INCLUDES := $(addprefix --extra-arg-before=-I,$(wildcard lib/*/src))

# One clang-tidy per file, on every core. The longest files start first, so that none
# of them is left to run alone at the end.
TIDY_JOBS := $(shell getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)

.PHONY: tidy
tidy: tidy-lib tidy-native ## Run clang-tidy on the drivers and on the native tests

.PHONY: tidy-lib
tidy-lib: .venv/bin/clang-tidy compile_commands.json ## Run clang-tidy on every driver source under lib/*/src/
	@find lib -type f -path '*/src/*.cpp' -exec ls -S {} + \
	  | xargs -P $(TIDY_JOBS) -n 1 .venv/bin/clang-tidy -p . --quiet $(LIB_INCLUDES)

# PlatformIO writes no compile database for the tests: the flags below are those of
# [env:native] in platformio.ini. Unity comes from the version pinned here, in its own
# directory, because `pio run` does not install it. The settings are in
# tests/native/.clang-tidy.
#
# The sketches of lib/*/examples are not analysed: a third of them do not compile with
# the host Arduino.h, and `make test-examples` compiles them all for the board.
UNITY_VERSION := 2.6.1
TIDY_UNITY := .pio/tidy/unity-$(UNITY_VERSION)

$(TIDY_UNITY)/Unity/src/unity.h: | .venv/bin/pio
	mkdir -p $(TIDY_UNITY)
	$(PIO) pkg install --storage-dir $(TIDY_UNITY) --library "throwtheswitch/Unity@$(UNITY_VERSION)"

.PHONY: tidy-native
tidy-native: .venv/bin/clang-tidy $(TIDY_UNITY)/Unity/src/unity.h ## Run clang-tidy on the native tests
	@find tests/native -name '*.cpp' -exec ls -S {} + \
	  | xargs -P $(TIDY_JOBS) -I{} sh -c '.venv/bin/clang-tidy --quiet "$$0" -- "$$@" -I"$$(dirname "$$0")"' {} \
	    -std=c++17 -DUNIT_TEST -Itests/native/helpers -Itests/shared -isystem $(TIDY_UNITY)/Unity/src \
	    $(addprefix -I,$(wildcard lib/*/src))

.PHONY: check-spdx
check-spdx: ## Verify every C++ source carries the SPDX license header
	@scripts/check-spdx.sh

.PHONY: lint
lint: format-check check-spdx spell tidy ruff ## Run all static checks (format + SPDX + spelling + static analysis + Python)

.PHONY: ruff
ruff: .venv/bin/ruff ## Lint the Python tooling with ruff (settings in ruff.toml)
	.venv/bin/ruff check .

.PHONY: spell
spell: .venv/bin/codespell ## Check the spelling with codespell (settings in .codespellrc)
	git ls-files -z | xargs -0 .venv/bin/codespell

# --- Build ---

.PHONY: build
build: .venv/bin/pio jacdac-emulator jacdac-scenarios ## Build with PlatformIO (and the Jacdac emulator and scenario sketches)
	$(PIO) run

# The Jacdac module emulator of tests/jacdac_emulator, a firmware for a bench board. Own build
# directory, so that it does not replace the .pio/build output of the other targets. With
# .ONESHELL only the last command's status counts: the echo is chained, so a failed build fails.
.PHONY: jacdac-emulator
jacdac-emulator: .venv/bin/pio ## Build the Jacdac module emulator firmware (tests/jacdac_emulator)
	PLATFORMIO_SRC_DIR=tests/jacdac_emulator PLATFORMIO_BUILD_DIR=.pio/build-jacdac-emulator $(PIO) run -e steami \
	  && echo "Firmware: .pio/build-jacdac-emulator/steami/firmware.bin"

.PHONY: jacdac-scenarios
jacdac-scenarios: .venv/bin/pio ## Build the emulated Jacdac scenario firmware (tests/jacdac_scenarios)
	PLATFORMIO_SRC_DIR=tests/jacdac_scenarios PLATFORMIO_BUILD_DIR=.pio/build-jacdac-scenarios $(PIO) run -e steami \
	  && echo "Firmware: .pio/build-jacdac-scenarios/steami/firmware.bin"

.PHONY: upload
upload: .venv/bin/pio ## Upload to board
	$(PIO) run --target upload --upload-port $(PORT)

# Version of the package: latest git tag without the leading "v", 0.0.0
# when the repository has no tag.
PACKAGE_VERSION := $(shell git describe --tags --abbrev=0 2>/dev/null | sed 's/^v//')

.PHONY: package
package: ## Build the Arduino Library Manager package into build/arduino-package
	@python3 scripts/build-arduino-package.py --version "$(or $(PACKAGE_VERSION),0.0.0)" --out build/arduino-package

# lib/steami/src/STeaMi.h is versioned so that PlatformIO finds the umbrella
# header in this repository. The package build fails when it differs from the
# header generated from lib/*/src: run this target after adding, renaming or
# removing a driver header, then commit the file.
.PHONY: umbrella
umbrella: ## Regenerate the umbrella header lib/steami/src/STeaMi.h
	@python3 scripts/build-arduino-package.py --write-umbrella

# Discovered once at parse time. Each entry is "<driver>/<example>" and
# becomes a `flash-<driver>/<example>` phony target via the foreach+eval
# block below. Listed via $(shell) so adding an example only requires a
# new directory under lib/<driver>/examples/.
EXAMPLE_KEYS := $(shell find $(EXAMPLES_ROOT) -mindepth 3 -maxdepth 3 -type d -path '$(EXAMPLES_ROOT)/*/examples/*' 2>/dev/null | sed 's|$(EXAMPLES_ROOT)/\([^/]*\)/examples/\([^/]*\)|\1/\2|' | LC_ALL=C sort)

EXAMPLE_VERBOSE_FLAG := $(if $(filter 1,$(VERBOSE)),--verbose,)

.PHONY: test-examples
test-examples: .venv/bin/pio ## Compile every Arduino example
	@$(PYTHON) scripts/test-examples.py $(EXAMPLE_VERBOSE_FLAG)

test-examples/%: .venv/bin/pio
	@$(PYTHON) scripts/test-examples.py --driver "$*" $(EXAMPLE_VERBOSE_FLAG)

test-example/%: .venv/bin/pio
	@$(PYTHON) scripts/test-examples.py --example "$*" $(EXAMPLE_VERBOSE_FLAG)

.PHONY: list-examples
list-examples: ## List ready-to-run flash-/capture- targets, optionally filtered with DRIVER=<driver>
	@if [ -n "$(DRIVER)" ]; then \
		matches="$$(printf '%s\n' $(EXAMPLE_KEYS) | grep -E '^$(DRIVER)/' || true)"; \
		if [ -z "$$matches" ]; then \
			echo "Error: driver '$(DRIVER)' has no examples." >&2; \
			echo "Run 'make list-examples' to see all available examples." >&2; \
			exit 1; \
		fi; \
		printf '%s\n' "$$matches" | sed 's|^|flash-|'; \
		printf '%s\n' "$$matches" | sed 's|^|capture-|'; \
	else \
		printf '%s\n' $(EXAMPLE_KEYS) | sed 's|^|flash-|'; \
		printf '%s\n' $(EXAMPLE_KEYS) | sed 's|^|capture-|'; \
	fi

# Per-example flash targets. Pattern rules with `%` don't span `/` in
# GNU Make, so we generate one explicit phony target per example via
# foreach+eval — same shape as test-<scenario> in micropython-steami-lib.
# Usage: `make flash-wsen-hids/DewPointMonitor` (the value listed by list-examples).
define FLASH_RULE
.PHONY: flash-$(1)
flash-$(1): .venv/bin/pio
	@set -e
	PLATFORMIO_SRC_DIR="$(EXAMPLES_ROOT)/$(subst /,/examples/,$(1))" $$(PIO) run -e steami -t upload
	$$(PIO) device monitor -b 115200
endef
$(foreach k,$(EXAMPLE_KEYS),$(eval $(call FLASH_RULE,$(k))))

# Per-example capture targets — same shape as the flash- family but
# routes serial through scripts/capture-serial.py: the script opens the
# port, flushes, asks OpenOCD to reset, and reads for DURATION seconds.
# Useful for boot-time logs that the interactive monitor misses (the
# board prints before pio device monitor finishes its handshake).
# DURATION defaults to 10; override with DURATION=N.
DURATION ?= 10
define CAPTURE_RULE
.PHONY: capture-$(1)
capture-$(1): .venv/bin/pio
	@set -e
	PLATFORMIO_SRC_DIR="$(EXAMPLES_ROOT)/$(subst /,/examples/,$(1))" $$(PIO) run -e steami -t upload
	.venv/bin/python scripts/capture-serial.py --duration $$(DURATION)
endef
$(foreach k,$(EXAMPLE_KEYS),$(eval $(call CAPTURE_RULE,$(k))))

# --- Testing ---
#
# Naming convention: hierarchical actions use `verb/path` so the verb
# stays readable when sub-paths are involved. Same shape as the flash-
# and capture- families on the examples side. Drivers contain hyphens
# (`wsen-pads`, `wsen-hids`) so a flat `verb-driver-suite` form would be
# visually ambiguous; `/` is the unambiguous separator.

# --- Test verbosity ---

ifeq ($(VERBOSE),1)
	PIO_TEST_FLAGS += -v
	export PLATFORMIO_BUILD_FLAGS=-DTEST_VERBOSE=1
	UNITY_SUMMARY :=
else
	UNITY_SUMMARY := 2>&1 | $(PYTHON) scripts/unity-summary.py
endif

NATIVE_TEST_KEYS := $(patsubst tests/native/test_%,%,$(wildcard tests/native/test_*))

.PHONY: test-native
test-native: .venv/bin/pio ## Run all host-side native tests (no board required)
	$(PIO) test -e native

.PHONY: test-native-asan
test-native-asan: .venv/bin/pio ## Run the native tests under AddressSanitizer and UndefinedBehaviorSanitizer
	$(PIO) test -e native_asan

.PHONY: test-codal
test-codal: ## Run the host-side tests of codal/ (no board required)
	$(MAKE) --no-print-directory -C tests/codal plain

.PHONY: test-codal-asan
test-codal-asan: ## Run them under AddressSanitizer and UndefinedBehaviorSanitizer
	$(MAKE) --no-print-directory -C tests/codal asan

.PHONY: codal-build
codal-build: ## Build the programs of tests/codal with the real CODAL (in Docker): build/codal/{app,board,radio}.hex
	scripts/codal-build.sh

.PHONY: sim
sim: .venv/bin/pio ## Build the library for the simulator target and run its checks (no board required)
	PLATFORMIO_SRC_DIR=tests/sim $(PIO) run -e sim
	.pio/build/sim/program

.PHONY: test
test: test-native ## Alias of test-native: host-side native tests (no board required)

# Per-suite native test targets — `make test-native/<name>` runs only
# that suite via PlatformIO's --filter flag. Adding a new
# tests/native/test_<name>/ directory picks up automatically.
define NATIVE_TEST_RULE
.PHONY: test-native/$(1)
test-native/$(1): .venv/bin/pio
	$$(PIO) test -e native --filter native/test_$(1)
endef
$(foreach k,$(NATIVE_TEST_KEYS),$(eval $(call NATIVE_TEST_RULE,$(k))))

HARDWARE_TEST_KEYS := $(patsubst tests/hardware/test_%,%,$(wildcard tests/hardware/test_*))

.PHONY: test-hardware
test-hardware: .venv/bin/pio ## Run all on-board hardware-unit tests (skipped if no STeaMi attached)
	@if ! $(PIO) device list | grep -qiE 'steami|cmsis-dap'; then
		echo "STeaMi not detected — skipping hardware tests."
		exit 0
	fi
	set -o pipefail
	$(PIO) test -e steami $(PIO_TEST_FLAGS) --filter hardware/test_* $(PIO_TEST_EXTRA_OPTS) $(UNITY_SUMMARY)

# Per-suite hardware test targets — `make test-hardware/<name>` runs
# only that suite. Same shape as test-native/<name>, with the added
# board-detection guard: if no STeaMi is attached, the recipe prints a
# message and exits 0 so a CI script that pessimistically calls these
# without a board doesn't fail.
define HARDWARE_TEST_RULE
.PHONY: test-hardware/$(1)
test-hardware/$(1): .venv/bin/pio
	@if ! $$(PIO) device list | grep -qiE 'steami|cmsis-dap'; then
		echo "STeaMi not detected — skipping hardware tests."
		exit 0
	fi
	set -o pipefail
	$$(PIO) test -e steami $$(PIO_TEST_FLAGS) --filter hardware/test_$(1) $$(PIO_TEST_EXTRA_OPTS) $$(UNITY_SUMMARY)
endef
$(foreach k,$(HARDWARE_TEST_KEYS),$(eval $(call HARDWARE_TEST_RULE,$(k))))

INTEGRATION_TEST_KEYS := $(patsubst tests/integration/test_%,%,$(wildcard tests/integration/test_*))

.PHONY: test-integration
test-integration: .venv/bin/pio ## Run all on-board integration tests (skipped if no STeaMi attached)
	@if ! $(PIO) device list | grep -qiE 'steami|cmsis-dap'; then
		echo "STeaMi not detected — skipping integration tests."
		exit 0
	fi
	set -o pipefail
	$(PIO) test -e steami $(PIO_TEST_FLAGS) --filter integration/test_* $(PIO_TEST_EXTRA_OPTS) $(UNITY_SUMMARY)

# Per-suite integration test targets — same shape as test-hardware/<name>.
# Integration suites validate runtime behaviour over time (acquisition
# cadence, repeated-sample plausibility, no frozen output) on real
# silicon, so the same board-detection guard applies.
define INTEGRATION_TEST_RULE
.PHONY: test-integration/$(1)
test-integration/$(1): .venv/bin/pio
	@if ! $$(PIO) device list | grep -qiE 'steami|cmsis-dap'; then
		echo "STeaMi not detected — skipping integration tests."
		exit 0
	fi
	set -o pipefail
	$$(PIO) test -e steami $$(PIO_TEST_FLAGS) --filter integration/test_$(1) $$(PIO_TEST_EXTRA_OPTS) $$(UNITY_SUMMARY)
endef
$(foreach k,$(INTEGRATION_TEST_KEYS),$(eval $(call INTEGRATION_TEST_RULE,$(k))))

# The on-board recipes pipe PlatformIO into scripts/unity-summary.py and keep its
# exit code: `pipefail` needs bash, /bin/sh may not have it.
test-hardware test-integration \
$(addprefix test-hardware/,$(HARDWARE_TEST_KEYS)) \
$(addprefix test-integration/,$(INTEGRATION_TEST_KEYS)): SHELL := bash

# Composite per-suite targets — `make test/<suite>` runs whichever
# tiers exist for that suite (native, hardware-unit, integration).
# A suite with only native coverage gets a shortcut to test-native/<suite>;
# one with all three tiers chains them in dependency order. The
# board-detection guard on the hardware/integration recipes still
# applies, so a host-only run skips the on-board tiers cleanly.
# "Suite" rather than "driver": some suites (e.g. wire, led) cover
# board features or test infrastructure that don't sit under lib/.
ALL_TEST_KEYS := $(sort $(NATIVE_TEST_KEYS) $(HARDWARE_TEST_KEYS) $(INTEGRATION_TEST_KEYS))
define COMPOSITE_TEST_RULE
.PHONY: test/$(1)
test/$(1): \
  $(if $(filter $(1),$(NATIVE_TEST_KEYS)),test-native/$(1)) \
  $(if $(filter $(1),$(HARDWARE_TEST_KEYS)),test-hardware/$(1)) \
  $(if $(filter $(1),$(INTEGRATION_TEST_KEYS)),test-integration/$(1))
endef
$(foreach k,$(ALL_TEST_KEYS),$(eval $(call COMPOSITE_TEST_RULE,$(k))))

.PHONY: test-tooling
test-tooling: ## Run the Python tooling unit tests
	@python3 -m unittest discover -s scripts/tests

.PHONY: test-jacdac-host
test-jacdac-host: .venv/bin/pytest ## Run the host tests of the emulated Jacdac scenarios (no board)
	.venv/bin/pytest tests/jacdac_emulated -q -k host

# The scenarios of tests/jacdac_emulated against the Arduino Jacdac emulator: two STeaMi wired
# Jacdac to Jacdac (tests/jacdac_scenarios/README.md). PORT: the tested board, flashed with the
# scenario firmware; EMULATOR_PORT: the board running make jacdac-emulator.
.PHONY: test-jacdac-emulated
test-jacdac-emulated: .venv/bin/pytest jacdac-scenarios ## Run the emulated Jacdac scenarios (PORT= tested board, EMULATOR_PORT= emulator board)
	test "$(origin PORT)" != file || { echo "PORT=<tested board> is required"; exit 1; }
	test -n "$(EMULATOR_PORT)" || { echo "EMULATOR_PORT=<emulator board> is required"; exit 1; }
	.venv/bin/pytest --rootdir=. tests/jacdac_emulated/test_jacdac_emulated_hardware.py --port "$(PORT)" \
	  --emulator-port "$(EMULATOR_PORT)" -v -s

.PHONY: list-tests
list-tests: ## List ready-to-run test targets
	@for k in $(NATIVE_TEST_KEYS); do printf 'test-native/%s\n' "$$k"; done
	@for k in $(HARDWARE_TEST_KEYS); do printf 'test-hardware/%s\n' "$$k"; done
	@for k in $(INTEGRATION_TEST_KEYS); do printf 'test-integration/%s\n' "$$k"; done
	@for k in $(ALL_TEST_KEYS); do printf 'test/%s\n' "$$k"; done
	@for k in $(EXAMPLE_KEYS); do printf 'test-example/%s\n' "$$k"; done

EXAMPLE_DRIVERS := $(sort $(foreach k,$(EXAMPLE_KEYS),$(word 1,$(subst /, ,$(k)))))
.PHONY: list-test-examples
list-test-examples: ## List available example validation targets
	@echo "test-examples"
	@for d in $(EXAMPLE_DRIVERS); do printf 'test-examples/%s\n' "$$d"; done
	@for k in $(EXAMPLE_KEYS); do printf 'test-example/%s\n' "$$k"; done

# --- Qualification ---

QUALIFY_DRIVERS := $(notdir $(wildcard tests/qualification/*))

.PHONY: list-qualification
list-qualification: ## List all available qualification targets
	@if [ -z "$(QUALIFY_DRIVERS)" ]; then \
		echo "No qualification scenarios found under tests/qualification/."; \
		exit 1; \
	fi
	@for drv in $(QUALIFY_DRIVERS); do \
		echo qualify-$$drv; \
	done

define QUALIFY_template
.PHONY: qualify-$(1)
qualify-$(1): setup ## Run YAML qualification scenario for $(1)
	@$(PYTHON) scripts/qualify.py $(1)
endef

$(foreach drv,$(QUALIFY_DRIVERS),$(eval $(call QUALIFY_template,$(drv))))
# --- CI ---

.PHONY: ci
ci: lint build test-native test-codal test-examples test-tooling test-jacdac-host ## Run all CI checks (lint + build + native and CODAL tests + examples + tooling tests + Jacdac scenario host tests, no board required)

# --- Utilities ---

.PHONY: clean
clean: ## Remove build artifacts
	rm -rf .pio

.PHONY: deepclean
deepclean: clean ## Remove everything including node_modules and venv
	@if [ -d node_modules ]; then rm -rf node_modules && echo "node_modules removed"; else echo "node_modules not found, skipping"; fi
	@if [ -d .venv ]; then rm -rf .venv && echo ".venv removed"; else echo ".venv not found, skipping"; fi

.PHONY: help
help: ## Show this help
	@grep -E '^[a-zA-Z0-9_-]+:.*?## .*$$' Makefile | sort | awk 'BEGIN {FS = ":.*?## "}; {printf "  \033[36m%-15s\033[0m %s\n", $$1, $$2}'

# A useful debug Make Target
.PHONY: printvars
printvars:
	@$(foreach V,$(sort $(.VARIABLES)), \
	$(if $(filter-out environment% default automatic, \
	$(origin $V)),$(warning $V=$($V) ($(value $V)))))

# List all available targets
.PHONY: list
list:
	@LC_ALL=C $(MAKE) -pRrq -f $(firstword $(MAKEFILE_LIST)) : 2>/dev/null | awk -v RS= -F: '/(^|\n)# Files(\n|$$)/,/(^|\n)# Finished Make data base/ {if ($$1 !~ "^[#.]") {print $$1}}' | sort | grep -E -v -e '^[^[:alnum:]]' -e '^$$@$$'
