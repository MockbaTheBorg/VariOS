# libvsfat.so for the card tool (../mycard builds it when missing).
VSFAT_DIR := .
.DEFAULT_GOAL := build/libvsfat.so
include vsfat.mk
build/libvsfat.so: $(VSFAT_OBJ)
	$(CC) -shared -pthread -o $@ $^
clean:
	rm -rf build
.PHONY: clean
