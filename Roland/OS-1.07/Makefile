# OS-1.07.APP: Roland's OS 1.07 with the remote front panel (README.md).
# make: put it in ../../ModCard/. Skipped when you have not provided Roland's original (../README.md).
CARD ?= ../../ModCard
ORIG := build/original.BIN
FOUND := $(shell python3 ../original.py os107 $(ORIG) && echo yes)

ifeq ($(FOUND),)
all:
	@echo "OS-1.07: skipped, no original (see Roland/README.md)"
else
all: build/OS-1.07.APP
	@mkdir -p $(CARD)
	cp build/OS-1.07.APP $(CARD)/OS-1.07.APP
	@echo "put in $(CARD)/: OS-1.07.APP"
endif

build/OS-1.07.APP: remote.c entry.S copier.S link.ld build.py $(ORIG) ../../SDK/api/remote_proto.h
	@mkdir -p build
	python3 build.py $@

clean:
	rm -rf build

.PHONY: all clean
