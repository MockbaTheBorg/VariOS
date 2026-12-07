# Vemu: the VariOS on the PC. See README.md.
# Needs: g++, make, and the development packages of ALSA, GTK 4 and zlib.
#   make        build build/vemu
#   make run    switch the unit on: it boots from the card image (see README.md)
#   make clean
#   make state  copy the unit's NOR and NAND dumps into state/roland/ (never overwrites; see ../Roland/Dumps/README.md)
# Not yet here: the synths (make synths, run SYNTH=...), tests, pgo.
SDK      ?= ../SDK/api
VERSION  := $(shell cat VERSION)
CXX      ?= g++
PROFILE  ?=
CXXFLAGS := -std=c++17 -O3 -march=native -g -Wall -Wextra -Wno-unused-parameter $(PROFILE)
LDLIBS   := -lasound -pthread $(shell pkg-config --libs gtk4) -lm -lrt -lz
GTK      := $(shell pkg-config --cflags gtk4)
CC       ?= cc
.DEFAULT_GOAL := all

SRCS := src/main.cpp src/live.cpp src/runner.cpp src/window.cpp src/esp4.cpp src/settings.cpp src/unit.cpp src/machine.cpp src/sh4.cpp src/sh4jit.cpp src/vfs.cpp src/board/board.cpp src/board/m38k2.cpp src/board/panel.cpp src/board/pccard.cpp src/board/nand.cpp src/board/nor.cpp src/board/m66291.cpp src/board/usbhost.cpp src/board/usbbus.cpp src/board/usbip.cpp
OBJS := $(SRCS:src/%.cpp=build/obj/%.o) build/obj/vs_front.o

# the effects chip (third_party/esp, GPL-3.0) and the assembler its compiler uses (third_party/asmjit, zlib)
ESPFLAGS := -Ithird_party/esp -Ithird_party -Ithird_party/asmjit -DASMJIT_STATIC -DASMJIT_BUILD_RELEASE
build/obj/esp4.o: CXXFLAGS += $(ESPFLAGS) -Wno-sign-compare
build/obj/sh4jit.o: CXXFLAGS += $(ESPFLAGS) -frounding-math -ffp-contract=off
OBJS += build/obj/esp_engine.o build/libasmjit.a
build/obj/esp_engine.o: third_party/esp/esp.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(ESPFLAGS) -w -MMD -c -o $@ $<

ASMJIT := $(wildcard third_party/asmjit/asmjit/*/*.cpp)
ASMOBJ := $(ASMJIT:third_party/asmjit/%.cpp=build/asmjit/%.o)
build/asmjit/%.o: third_party/asmjit/%.cpp
	@mkdir -p $(@D)
	$(CXX) -std=c++17 -O2 -DASMJIT_STATIC -DASMJIT_BUILD_RELEASE -Ithird_party/asmjit -w -c -o $@ $<
build/libasmjit.a: $(ASMOBJ) Makefile
	ar rcs $@ $^

all: build/vemu

# guest floating point follows FPSCR: the compiler must neither assume the rounding mode nor fuse operations
build/obj/sh4.o: CXXFLAGS += -frounding-math -ffp-contract=off -Ithird_party/asmjit -DASMJIT_STATIC -DASMJIT_BUILD_RELEASE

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

# the board's chip files: the first content of nor.bin and nand.img. Vemu writes to them afterwards, so existing files are
# kept. eeprom.bin is made by Vemu itself, and card.img by ../Tools/newcard.
DUMPS ?= ../Roland/Dumps
STATE ?= state/roland
state:
	@for f in FLASH.BIN DEV2.BIN; do test -f "$(DUMPS)/$$f" || { echo "state: $(DUMPS)/$$f is missing (see $(DUMPS)/README.md)"; exit 1; }; done
	@mkdir -p $(STATE)
	@test -f $(STATE)/nor.bin  && echo "$(STATE)/nor.bin exists, kept"   || { cp $(DUMPS)/FLASH.BIN $(STATE)/nor.bin  && echo "made $(STATE)/nor.bin"; }
	@test -f $(STATE)/nand.img && echo "$(STATE)/nand.img exists, kept" || { cp $(DUMPS)/DEV2.BIN  $(STATE)/nand.img && echo "made $(STATE)/nand.img"; }

clean:
	rm -rf build

-include $(patsubst %.o,%.d,$(filter %.o,$(OBJS)))
.PHONY: all run state clean
