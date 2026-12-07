# The dump program (README.md). make: build/VPI-01 for VariOS.BIN, to be the only file on a card.
# Needs: gcc-sh4-linux-gnu, python3.
CROSS   ?= sh4-linux-gnu-
SDK     := ../../SDK
CFLAGS  := -m4-nofpu -ml -Os -ffreestanding -fno-pic -fno-pie -fno-builtin -fno-tree-loop-distribute-patterns \
           -fno-stack-protector -fno-asynchronous-unwind-tables -Wall -Wextra -I$(SDK)
LDFLAGS := -nostdlib -static -no-pie -T $(SDK)/link.ld -Wl,--build-id=none -Wl,--no-warn-rwx-segments
SRC     := $(SDK)/start.S $(SDK)/board.c $(SDK)/lcd.c $(SDK)/ata.c $(SDK)/fat.c main.c

all: build/dumper.BIN
	@cp $< "build/VPI-01 for VariOS.BIN"
	@echo 'built "Tools/dumper/build/VPI-01 for VariOS.BIN"'

build/dumper.elf: $(SRC) $(wildcard $(SDK)/*.h)
	@mkdir -p build
	$(CROSS)gcc $(CFLAGS) -Wa,--isa=sh4 $(LDFLAGS) -o $@ $(SRC) -lgcc

build/dumper.BIN: build/dumper.elf
	$(CROSS)objcopy -O binary $< build/dumper.raw
	python3 $(SDK)/tools/vbin.py pack build/dumper.raw $@

clean:
	rm -rf build

.PHONY: all clean
