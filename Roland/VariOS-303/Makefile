# VariOS-303.APP: Roland's program patched to run from our PC card (../VariOS-8/PATCH.md).
# make: put it in ../../ModCard/. Skipped when you have not provided Roland's original (../README.md).
CARD ?= ../../ModCard
ORIG := build/original.BIN
FOUND := $(shell python3 ../original.py varios303 $(ORIG) && echo yes)

ifeq ($(FOUND),)
all:
	@echo "VariOS-303: skipped, no original (see Roland/README.md)"
else
all: build/VariOS-303.APP
	@mkdir -p $(CARD)
	cp build/VariOS-303.APP $(CARD)/VariOS-303.APP
	@echo "put in $(CARD)/: VariOS-303.APP"
endif

build/VariOS-303.APP: $(ORIG) ../patch.py
	@mkdir -p build
	python3 ../patch.py varios303 $(ORIG) $@

clean:
	rm -rf build

.PHONY: all clean
