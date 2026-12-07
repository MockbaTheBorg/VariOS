# VC-1.APP: Roland's program patched to run from our PC card (PATCH.md).
# make: put it in ../../ModCard/. Skipped when you have not provided Roland's original (../README.md).
CARD ?= ../../ModCard
ORIG := build/original.BIN
FOUND := $(shell python3 ../original.py vc1 $(ORIG) && echo yes)

ifeq ($(FOUND),)
all:
	@echo "VC-1: skipped, no original (see Roland/README.md)"
else
all: build/VC-1.APP
	@mkdir -p $(CARD)
	cp build/VC-1.APP $(CARD)/VC-1.APP
	@echo "put in $(CARD)/: VC-1.APP"
endif

build/VC-1.APP: $(ORIG) ../patch.py
	@mkdir -p build
	python3 ../patch.py vc1 $(ORIG) $@

clean:
	rm -rf build

.PHONY: all clean
