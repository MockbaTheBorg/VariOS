# Vemu: the VariOS on the PC. See README.md.
# Needs: g++, make, and the development packages of ALSA, GTK 4 and zlib.
#   make        build build/vemu
#   make run    switch the unit on: it boots from the card image (see README.md)
#   make clean
# The unit's files are in ~/.varios (../Tools/setup-varios puts them there; the card image: ../Tools/newcard).
# Not yet here: the synths (make synths, run SYNTH=...), tests, pgo.
SDK      ?= ../SDK/api
TP       := ../third_party
VERSION  := $(shell cat VERSION)
CXX      ?= g++
PROFILE  ?=
CXXFLAGS := -std=c++17 -O3 -march=native -g -Wall -Wextra -Wno-unused-parameter $(PROFILE)
LDLIBS   := -lasound -pthread $(shell pkg-config --libs gtk4) -lm -lrt -lz
GTK      := $(shell pkg-config --cflags gtk4)
CC       ?= cc
.DEFAULT_GOAL := all
VSFAT_DIR := ../Tools/vsfat
include $(VSFAT_DIR)/vsfat.mk

SRCS := src/main.cpp src/live.cpp src/runner.cpp src/window.cpp src/esp4.cpp src/settings.cpp src/unit.cpp src/machine.cpp src/sh4.cpp src/sh4jit.cpp src/vfs.cpp src/board/board.cpp src/board/m38k2.cpp src/board/panel.cpp src/board/pccard.cpp src/board/nand.cpp src/board/nor.cpp src/board/m66291.cpp src/board/usbhost.cpp src/board/usbbus.cpp src/board/usbip.cpp
OBJS := $(SRCS:src/%.cpp=build/obj/%.o) build/obj/vs_front.o $(VSFAT_OBJ)
build/obj/vfs.o: CXXFLAGS += $(VSFAT_INC)
ifeq ($(wildcard $(TP)/esp/esp.cpp),)
$(shell ../Tools/fetch-deps >&2)
endif

# the effects chip (../third_party/esp, GPL-3.0) and the assembler its compiler uses (../third_party/asmjit, zlib; both fetched by ../Tools/fetch-deps)
ESPFLAGS := -I$(TP)/esp -I$(TP) -I$(TP)/asmjit -DASMJIT_STATIC -DASMJIT_BUILD_RELEASE
build/obj/esp4.o: CXXFLAGS += $(ESPFLAGS) -Wno-sign-compare
build/obj/sh4jit.o: CXXFLAGS += $(ESPFLAGS) -frounding-math -ffp-contract=off
OBJS += build/obj/esp_engine.o build/libasmjit.a
build/obj/esp_engine.o: $(TP)/esp/esp.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(ESPFLAGS) -w -MMD -c -o $@ $<

ASMJIT := $(wildcard $(TP)/asmjit/asmjit/*/*.cpp)
ASMOBJ := $(ASMJIT:$(TP)/asmjit/%.cpp=build/asmjit/%.o)
build/asmjit/%.o: $(TP)/asmjit/%.cpp
	@mkdir -p $(@D)
	$(CXX) -std=c++17 -O2 -DASMJIT_STATIC -DASMJIT_BUILD_RELEASE -I$(TP)/asmjit -w -c -o $@ $<
build/libasmjit.a: $(ASMOBJ) Makefile
	ar rcs $@ $^

all: build/vemu

# guest floating point follows FPSCR: the compiler must neither assume the rounding mode nor fuse operations
build/obj/sh4.o: CXXFLAGS += -frounding-math -ffp-contract=off -I$(TP)/asmjit -DASMJIT_STATIC -DASMJIT_BUILD_RELEASE

build/obj/window.o: CXXFLAGS += $(GTK) -Ipanel -I$(SDK) -Wno-deprecated-declarations

# the front panel widget (panel/, a copy of the GUI's with the power and volume controls)
build/obj/vs_front.o: panel/vs_front.c
	@mkdir -p $(@D)
	$(CC) -std=gnu11 -O2 -Wall -Wextra $(GTK) -Ipanel -I$(SDK) -MMD -c -o $@ $<

build/obj/main.o: CXXFLAGS += '-DVEMU_VERSION="$(VERSION)"'
build/obj/main.o: VERSION

build/obj/%.o: src/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -MMD -c -o $@ $<

build/vemu: $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDLIBS)

run: build/vemu
	./build/vemu run

# the synths for "run SYNTH": built by the SDK, kept in build/synths/
synths:
	@$(MAKE) --no-print-directory -C ../SDK hle
	@for e in ../SDK/build/hle/*.elf; do n=$$(basename $$e .elf); mkdir -p build/synths/$$n; cp $$e build/synths/$$n/instrument.elf; done

synth-%:
	@$(MAKE) --no-print-directory -C ../SDK build/hle/$*.elf
	@mkdir -p build/synths/$*
	@cp ../SDK/build/hle/$*.elf build/synths/$*/instrument.elf

clean:
	rm -rf build

-include $(patsubst %.o,%.d,$(filter %.o,$(OBJS)))
# the tests (tests/): they need a built Vemu and, all but test-cpu and test-render, your unit's files (Tools/setup-varios)
test: test-cpu test-images test-render test-sync test-fx test-window test-leds
CPUTEST = $(CXX) -std=c++17 -O2 -march=native -frounding-math -ffp-contract=off -Isrc $(ESPFLAGS) -o $@ $(filter %.cpp %.a,$^) -lpthread -lrt
build/cputest/run: tests/cpu/run.cpp src/sh4.cpp src/sh4jit.cpp build/libasmjit.a
	@mkdir -p $(@D)
	$(CPUTEST)
build/cputest/fuzz: tests/cpu/fuzz.cpp src/sh4.cpp src/sh4jit.cpp build/libasmjit.a
	@mkdir -p $(@D)
	$(CPUTEST)
# the translator against the interpreter: the C cases, then random instruction sequences
test-cpu: build/cputest/run build/cputest/fuzz
	python3 -B tests/cpu.py
	./build/cputest/fuzz 30000 1
	./build/cputest/fuzz 30000 2
test-images:
	python3 -B tests/images.py
test-render: build/vemu synths
	python3 -B tests/render_compare.py
test-sync: build/vemu synths
	python3 -B tests/sync.py modcz modmoog modwave modarp
test-fx: build/vemu synth-modcz
	python3 -B tests/fx.py
test-leds: build/vemu
	python3 -B tests/leds.py
test-window: build/vemu synth-modcz
	tests/window.sh modcz
test-live: build/vemu synth-modcz
	python3 -B tests/live.py

.PHONY: all run synths clean test test-cpu test-images test-render test-sync test-fx test-leds test-window test-live
