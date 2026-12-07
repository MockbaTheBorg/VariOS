# VariOS-8.APP: Roland's program patched to run from our PC card (PATCH.md). make: put it in ../../MyCard/
CARD ?= ../../MyCard
ORIG := original.BIN
all: build/VariOS-8.APP
	@mkdir -p $(CARD)
	cp build/VariOS-8.APP $(CARD)/VariOS-8.APP
	@echo "put in $(CARD)/: VariOS-8.APP"
build/VariOS-8.APP: $(ORIG) ../patch.py
	@mkdir -p build
	python3 ../patch.py varios8 $(ORIG) $@
clean:
	rm -rf build
.PHONY: all clean
