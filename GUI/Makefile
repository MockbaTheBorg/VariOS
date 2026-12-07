# PC program for the VariOS instruments (GTK 4). Needs: gtk4, alsa, json-glib, libusb-1.0 development packages.
#   make        build/varios
#   make run    build and start it
#   make test   the tests (test/test.mk)
#   make clean
SDK     := ../SDK/api
VERSION := $(shell cat VERSION)
CC      := cc
CFLAGS  := -std=gnu11 -O2 -Wall -Wextra -Ilib -Iui -I$(SDK) '-DVS_VERSION="$(VERSION)"' $(shell pkg-config --cflags gtk4 alsa json-glib-1.0 libusb-1.0)
LIBS    := $(shell pkg-config --libs gtk4 alsa json-glib-1.0 libusb-1.0) -lm
LIB     := lib/vs_client.c lib/vs_patchfile.c lib/vs_alsa.c lib/vs_files.c lib/vs_sync.c lib/vs_seq.c lib/vs_usb.c lib/vs_vpw.c lib/vs_local.c
UI      := ui/vs_app.c ui/vs_knob.c ui/vs_keys.c ui/vs_front.c ui/vs_look.c ui/vs_filesview.c ui/vs_seqview.c ui/vs_waveview.c ui/vs_vector.c ui/vs_screen.c
HEADERS := $(wildcard lib/*.h ui/*.h) $(SDK)/remote_proto.h $(SDK)/files_proto.h $(SDK)/nrpn.h

# V-Producer's VariPhrase encoder, ported (lib/vpenc): x86-64 only, x87 arithmetic as the original's, no strict
# aliasing, warnings off (decompiled code)
VPENC_SRC := $(wildcard lib/vpenc/*.c)
VPENC_OBJ := $(VPENC_SRC:lib/vpenc/%.c=build/vpenc/%.o)
VPENC_CFLAGS := -std=gnu11 -O1 -fno-strict-aliasing -mfpmath=387 -fno-builtin -fno-merge-constants -fPIE -w \
	-Wno-error=int-conversion -Wno-error=incompatible-pointer-types -Wno-error=implicit-function-declaration \
	-Wno-error=return-mismatch -Wno-error=int-to-pointer-cast

.DEFAULT_GOAL := all
VSFAT_DIR := ../Tools/vsfat
include $(VSFAT_DIR)/vsfat.mk
all: build/varios

build/vpenc/%.o: lib/vpenc/%.c $(wildcard lib/vpenc/*.h)
	@mkdir -p build/vpenc
	$(CC) $(VPENC_CFLAGS) -c -o $@ $<

build/vpenc.a: $(VPENC_OBJ)
	rm -f $@; ar rcs $@ $^

build/varios: varios.c $(LIB) $(UI) $(HEADERS) build/vpenc.a $(VSFAT_OBJ) VERSION
	@mkdir -p build
	$(CC) $(CFLAGS) $(VSFAT_INC) -pthread -o $@ $< $(LIB) $(UI) build/vpenc.a $(VSFAT_OBJ) $(LIBS)

run: build/varios
	./$<

clean:
	rm -rf build

.PHONY: all run clean

include test/test.mk
