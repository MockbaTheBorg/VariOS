# VariOS-8.APP: Roland's program patched to run from our PC card (PATCH.md).
# make: put it in ../../ModCard/. Skipped when you have not provided Roland's original (../README.md).
CARD ?= ../../ModCard
ORIG := build/original.BIN
FOUND := $(shell python3 ../original.py varios8 $(ORIG) && echo yes)

ifeq ($(FOUND),)
all:
	@echo "VariOS-8: skipped, no original (see Roland/README.md)"
else
all: build/VariOS-8.APP
	@mkdir -p $(CARD)
	cp build/VariOS-8.APP $(CARD)/VariOS-8.APP
	@echo "put in $(CARD)/: VariOS-8.APP"
endif

build/VariOS-8.APP: $(ORIG) ../patch.py
	@mkdir -p build
	python3 ../patch.py varios8 $(ORIG) $@

clean:
	rm -rf build

.PHONY: all clean
