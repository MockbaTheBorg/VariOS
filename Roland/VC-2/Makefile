# VC-2.APP: Roland's program patched to run from our PC card (PATCH.md).
# make: put it in ../../ModCard/. Skipped when you have not provided Roland's original (../README.md).
CARD ?= ../../ModCard
ORIG := build/original.BIN
FOUND := $(shell python3 ../original.py vc2 $(ORIG) && echo yes)

ifeq ($(FOUND),)
all:
	@echo "VC-2: skipped, no original (see Roland/README.md)"
else
all: build/VC-2.APP
	@mkdir -p $(CARD)
	cp build/VC-2.APP $(CARD)/VC-2.APP
	@echo "put in $(CARD)/: VC-2.APP"
endif

build/VC-2.APP: $(ORIG) ../patch.py
	@mkdir -p build
	python3 ../patch.py vc2 $(ORIG) $@

clean:
	rm -rf build

.PHONY: all clean
