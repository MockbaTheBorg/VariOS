# Card launcher: the one VPI file on the card, which lists the <name>.app programs and starts the chosen one.
#   make          build and put it in ../ModCard/ as "VPI-01 for VariOS.BIN" (and launcher.cfg, if the card folder has none)
#   make bins     build only
#   make test     PC test (the loader routines and the card are mocked)
#   make clean
# Needs: gcc-sh4-linux-gnu (sh4-linux-gnu-gcc), python3.
CROSS  ?= sh4-linux-gnu-
CARD   ?= ../ModCard
NAME   := VPI-01 for VariOS.BIN
CFLAGS := -m4-nofpu -ml -Os -ffreestanding -fno-pic -fno-pie -fno-builtin -fno-tree-loop-distribute-patterns \
          -fno-stack-protector -fno-asynchronous-unwind-tables -Wall -Wextra
LDFLAGS := -nostdlib -static -no-pie -T link.ld -Wl,--build-id=none -Wl,--no-warn-rwx-segments
VBIN   := ../SDK/tools/vbin.py

all: bins
	@mkdir -p $(CARD)
	cp build/chainload.BIN "$(CARD)/$(NAME)"
	@ls $(CARD) | grep -qix launcher.cfg || cp build/launcher.cfg $(CARD)/
	@echo "put in $(CARD)/: $(NAME)"

bins: build/chainload.BIN build/launcher.cfg

build/chainload.elf: start.S main.c config.h link.ld
	@mkdir -p build
	$(CROSS)gcc $(CFLAGS) -Wa,--isa=sh4 $(LDFLAGS) -o $@ start.S main.c -lgcc

build/chainload.BIN: build/chainload.elf
	$(CROSS)objcopy -O binary $< build/chainload.raw
	python3 $(VBIN) pack build/chainload.raw $@

# the file that remembers the last program: 512 bytes, rewritten on the unit (config.h)
build/launcher.cfg:
	@mkdir -p build
	printf VARIOS-LAUNCHER1 > $@
	truncate -s 512 $@

test:
	@mkdir -p build
	cc -DHOST_TEST -Wall -Wextra -Wno-missing-field-initializers -o build/test_host test_host.c
	build/test_host

clean:
	rm -rf build

.PHONY: all bins test clean
