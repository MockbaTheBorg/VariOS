# Roland's OS 1.07 with the remote front panel (README.md). make: build it and put it in ../../MyCard/
# original.BIN is Roland's unmodified OS 1.07 in its program container.
CARD ?= ../../MyCard
all: build/OS-1.07.APP
	@mkdir -p $(CARD)
	cp build/OS-1.07.APP $(CARD)/OS-1.07.APP
	@echo "put in $(CARD)/: OS-1.07.APP"
build/OS-1.07.APP: remote.c entry.S copier.S link.ld build.py original.BIN ../../SDK/api/remote_proto.h
	@mkdir -p build
	python3 build.py $@
clean:
	rm -rf build
.PHONY: all clean
