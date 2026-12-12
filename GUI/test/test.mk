# The GUI's tests: the protocol library against simulated units (no hardware, no window) and screenshots of the program
# against them. Included by ../Makefile.
#   make test           everything below
#   make test-NAME      one of them: client, files, looks, seq, roland, vc2, os107, varios8, varios303, moddx7,
#                       modsf2, modjv80, modxv3080, modvs
#   make shot-NAME      screenshots into build/ (needs Xvfb): vc1, vc2, os107, varios8, varios303, proxy
# Mod-DX7 uses RomCard/SYX/DX7, Mod-JV80 RomCard/ROM/JV, Mod-VS RomCard/ROM/VS, Mod-SF2 a General MIDI SoundFont
# (GMSF2=FILE); a test whose files are missing is skipped.

CARD  := $(abspath ../RomCard)
ASAN  := -fsanitize=address,undefined -g
HOST  := $(SDK)/host
GLIB_TESTS := roland vc2 os107 varios8 varios303
TESTS := looks seq files client $(GLIB_TESTS) moddx7 modsf2 modjv80 modxv3080 modvs
test: $(TESTS:%=test-%)

build/test_looks: test/test_looks.c ui/vs_look.c $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(ASAN) -o $@ test/test_looks.c ui/vs_look.c $(LIBS)
test-looks: build/test_looks
	./$< looks

build/test_seq: test/test_seq.c lib/vs_seq.c lib/vs_seq.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(ASAN) -o $@ test/test_seq.c lib/vs_seq.c $(LIBS)
test-seq: build/test_seq
	./$<

build/test_files: test/test_files.c lib/vs_files.c lib/vs_sync.c lib/vs_local.c $(HEADERS) $(SDK)/files.c $(HOST)/hostfs.c $(VSFAT_OBJ)
	@mkdir -p build
	$(CC) $(CFLAGS) $(VSFAT_INC) -DVA_HOST $(ASAN) -pthread -o $@ test/test_files.c lib/vs_files.c lib/vs_sync.c lib/vs_local.c $(SDK)/files.c $(HOST)/hostfs.c $(VSFAT_OBJ) $(LIBS)
test-files: build/test_files
	./$<

build/test_roland: test/d50emu.c
build/test_vc2: test/vc2emu.c
build/test_os107: test/os107emu.c lib/vs_vpw.c build/vpenc.a
build/test_varios8: test/v8emu.c
build/test_varios303: test/v8emu.c lib/vs_seq.c
$(GLIB_TESTS:%=build/test_%): build/test_%: test/test_%.c lib/vs_client.c ui/vs_look.c $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Itest $(ASAN) -o $@ $(filter %.c %.a,$^) $(LIBS)
$(GLIB_TESTS:%=test-%): test-%: build/test_%
	./$< looks

# a synth built for the PC, behind the remote protocol
SYNTH_UI := $(addprefix $(SDK)/,panel.c ui.c remote.c fx.c fx_data.c fxstd.c settings.c tempo.c host/hostfw.c host/hostfs.c)
SYNTH_CC  = cc -std=gnu11 -O1 -g -Wall -fwrapv -fsingle-precision-constant $(ASAN) -DVA_HOST '-DINSTRUMENT_VERSION="test"' \
            -I$(HOST) -I../Synths/$(1) -Ilib -idirafter $(SDK)
RUN_IN    = cd build/test/$(1) && ASAN_OPTIONS=detect_leaks=0 VA_ROOT=. ../../test_$(1)

# the synth's Factory bank (SDK/api/patch.h) in its test folder: $(call FACTORY,KEY,folder); made in RomCard when it
# is missing (../Synths/test.mk, make factory)
FACTORY = { [ -f $(CARD)/BNK/$(1)/Factory.bnk ] || $(MAKE) --no-print-directory -C ../Synths $(CARD)/BNK/$(1)/Factory.bnk; } && \
          mkdir -p $(2)/BNK/$(1) && cp $(CARD)/BNK/$(1)/Factory.bnk $(2)/BNK/$(1)/

test-client:
	@rm -rf build/test/client && mkdir -p build/test/client && $(call FACTORY,CZ,build/test/client)
	$(call SYNTH_CC,modcz) -o build/test_client test/test_client.c lib/vs_client.c lib/vs_patchfile.c \
	  $(addprefix ../Synths/modcz/,engine.c params.c menu.c) $(SDK)/bank.c $(SDK)/patch.c $(SYNTH_UI) -lm
	cd build/test/client && ASAN_OPTIONS=detect_leaks=0 ../../test_client

test-moddx7:
	@if [ ! -d $(CARD)/SYX/DX7 ]; then echo "$@ skipped: no $(CARD)/SYX/DX7"; else \
	  rm -rf build/test/moddx7 && mkdir -p build/test/moddx7 && mkdir -p build/test/moddx7/SYX/DX7 && cp $(CARD)/SYX/DX7/*.syx build/test/moddx7/SYX/DX7/ && \
	  $(call SYNTH_CC,moddx7) -o build/test_moddx7 test/test_moddx7.c lib/vs_client.c \
	    $(addprefix ../Synths/moddx7/,synth.c dx_core.c dx_tables.c carts.c params.c menu.c) \
	    $(SDK)/bank.c $(SDK)/patch.c $(SYNTH_UI) -lm && $(call RUN_IN,moddx7); fi

GMSF2 ?= /usr/share/sounds/sf2/TimGM6mb.sf2
test-modsf2:
	@if [ ! -f $(GMSF2) ]; then echo "$@ skipped: no $(GMSF2)"; else \
	  rm -rf build/test/modsf2 && mkdir -p build/test/modsf2/SF2 && cp $(GMSF2) build/test/modsf2/SF2/00.sf2 && \
	  python3 -I test/make_sfz.py build/test/modsf2/SFZ && \
	  $(call SYNTH_CC,modsf2) -o build/test_modsf2 test/test_modsf2.c lib/vs_client.c lib/vs_patchfile.c \
	    $(addprefix ../Synths/modsf2/,engine.c store.c sf2.c sfz.c params.c menu.c) $(SDK)/mm.c $(SDK)/bank.c \
	    $(SDK)/patch.c $(SYNTH_UI) -lm && $(call RUN_IN,modsf2); fi

test-modjv80:
	@if [ ! -f "$(CARD)/ROM/JV/INT Internal.bin" ]; then echo "$@ skipped: no $(CARD)/ROM/JV"; else \
	  rm -rf build/test/modjv80 && mkdir -p build/test/modjv80/ROM && ln -s $(CARD)/ROM/JV build/test/modjv80/ROM/JV && \
	  $(call SYNTH_CC,modjv80) -o build/test_modjv80 test/test_modjv80.c lib/vs_client.c lib/vs_patchfile.c \
	    $(addprefix ../Synths/modjv80/,engine.c store.c params.c menu.c) $(SDK)/bank.c $(SDK)/patch.c $(SYNTH_UI) -lm && \
	  $(call RUN_IN,modjv80); fi

test-modxv3080:
	@if [ ! -f "$(CARD)/ROM/XV/XV-5080.bin" ]; then echo "$@ skipped: no $(CARD)/ROM/XV"; else \
	  rm -rf build/test/modxv3080 && mkdir -p build/test/modxv3080/ROM && ln -s $(CARD)/ROM/XV build/test/modxv3080/ROM/XV && \
	  $(call SYNTH_CC,modxv3080) -o build/test_modxv3080 test/test_modxv3080.c lib/vs_client.c lib/vs_patchfile.c \
	    $(addprefix ../Synths/modxv3080/,engine.c store.c params.c menu.c) $(SDK)/bank.c $(SDK)/patch.c $(SYNTH_UI) -lm && \
	  $(call RUN_IN,modxv3080); fi

test-modvs:
	@if [ ! -f $(CARD)/ROM/VS/VS.bin ]; then echo "$@ skipped: no $(CARD)/ROM/VS"; else \
	  rm -rf build/test/modvs && mkdir -p build/test/modvs/ROM && ln -s $(CARD)/ROM/VS build/test/modvs/ROM/VS && \
	  $(call SYNTH_CC,modvs) -DVS_PC_TEST -o build/test_modvs test/test_modvs.c lib/vs_client.c lib/vs_patchfile.c \
	    $(addprefix ../Synths/modvs/,engine.c dsp.c store.c menu.c) $(SYNTH_UI) -lm && $(call RUN_IN,modvs); fi

# screenshots of the program against a simulated unit
build/proxysim: test/proxysim.c $(SDK)/files.c $(HOST)/hostfs.c
	@mkdir -p build
	$(CC) $(CFLAGS) -DVA_HOST -o $@ $^ $(LIBS)
shot-proxy: build/varios build/proxysim
	SIMDIR=../ModCard SIMWAIT=1 test/screenshot.sh build/varios build/proxysim build/proxy.png

build/vc2sim: test/vc2sim.c test/vc2emu.c
build/os107sim: test/os107sim.c test/os107emu.c
build/v8sim: test/v8sim.c test/v8emu.c
build/d50sim: test/d50sim.c test/d50emu.c
build/vc2sim build/os107sim build/v8sim build/d50sim:
	@mkdir -p build
	$(CC) $(CFLAGS) -Itest -o $@ $^ $(LIBS)
shot-vc1: build/varios build/d50sim
	for t in 0 2; do test/screenshot.sh build/varios build/d50sim build/vc1-tab$$t.png --tab $$t || exit 1; done
shot-vc2: build/varios build/vc2sim
	for t in 0 1 2 3 4 5; do test/screenshot.sh build/varios build/vc2sim build/vc2-tab$$t.png --tab $$t || exit 1; done
shot-os107: build/varios build/os107sim
	for t in 0 1 2 3 4 5; do test/screenshot.sh build/varios build/os107sim build/os107-tab$$t.png --tab $$t || exit 1; done
shot-varios8: build/varios build/v8sim
	for t in 0 1 2 3 4 5; do test/screenshot.sh build/varios build/v8sim build/varios8-tab$$t.png --tab $$t || exit 1; done
shot-varios303: build/varios build/v8sim
	for t in 0 1 2; do SIM_303=1 test/screenshot.sh build/varios build/v8sim build/varios303-tab$$t.png --tab $$t || exit 1; done

.PHONY: test $(TESTS:%=test-%) shot-proxy shot-vc1 shot-vc2 shot-os107 shot-varios8 shot-varios303
