# VC-2.APP: Roland's program patched to run from our PC card (PATCH.md). make: put it in ../../MyCard/
CARD ?= ../../MyCard
ORIG := original.BIN
all: build/VC-2.APP
	@mkdir -p $(CARD)
	cp build/VC-2.APP $(CARD)/VC-2.APP
	@echo "put in $(CARD)/: VC-2.APP"
build/VC-2.APP: $(ORIG) ../patch.py
	@mkdir -p build
	python3 ../patch.py vc2 $(ORIG) $@
clean:
	rm -rf build
.PHONY: all clean
