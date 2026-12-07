# VC-1.APP: Roland's program patched to run from our PC card (PATCH.md). make: put it in ../../MyCard/
CARD ?= ../../MyCard
ORIG := original.BIN
all: build/VC-1.APP
	@mkdir -p $(CARD)
	cp build/VC-1.APP $(CARD)/VC-1.APP
	@echo "put in $(CARD)/: VC-1.APP"
build/VC-1.APP: $(ORIG) ../patch.py
	@mkdir -p build
	python3 ../patch.py vc1 $(ORIG) $@
clean:
	rm -rf build
.PHONY: all clean
