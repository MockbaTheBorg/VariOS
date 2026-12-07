# VariOS-303.APP: Roland's program patched to run from our PC card (PATCH.md). make: put it in ../../MyCard/
CARD ?= ../../MyCard
ORIG := original.BIN
all: build/VariOS-303.APP
	@mkdir -p $(CARD)
	cp build/VariOS-303.APP $(CARD)/VariOS-303.APP
	@echo "put in $(CARD)/: VariOS-303.APP"
build/VariOS-303.APP: $(ORIG) ../patch.py
	@mkdir -p build
	python3 ../patch.py varios303 $(ORIG) $@
clean:
	rm -rf build
.PHONY: all clean
