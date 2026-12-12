# The synth framework (bare metal) and every synth's build. Synths are in ../Synths/<name>/, each with a VERSION file;
# this folder holds the runtime, the synth API (api/), the effects library (fxlib/) and the tools.
#   make              build every synth and put it in ../ModCard/ as NAME.app (the launcher's program name)
#   make modcz        one synth (build/modcz.BIN, ../ModCard/Mod-CZ.app)
#   make bins         build only: build/<name>.BIN, nothing is copied
#   make check        consistency check of every built image
#   make clean
# Needs: gcc-sh4-linux-gnu (sh4-linux-gnu-gcc), python3.
CROSS      ?= sh4-linux-gnu-
CC         := $(CROSS)gcc
CARD       ?= ../ModCard
CFLAGS     := -m4-nofpu -ml -Os -ffreestanding -fno-pic -fno-pie -fno-builtin -fno-tree-loop-distribute-patterns \
              -fno-stack-protector -fno-asynchronous-unwind-tables -Wall -Wextra -Wno-missing-field-initializers
LDFLAGS    := -nostdlib -static -no-pie -T link.ld -Wl,--build-id=none -Wl,--no-warn-rwx-segments

SYNTHS     := modphys modcz modmoog modarp modjv80 modxv3080 moddx7 modsf2 modwave modm1 modws modvs modtrex modvirus modnord modjp8000 usbaudio proxy
APP_modphys := Mod-Phys
APP_modcz := Mod-CZ
APP_modmoog := Mod-Moog
APP_modarp := Mod-ARP
APP_modjv80 := Mod-JV80
APP_modxv3080 := Mod-XV3080
APP_moddx7 := Mod-DX7
APP_modsf2 := Mod-SF2
APP_modwave := Mod-Wave
APP_modm1 := Mod-M1
APP_modws := Mod-WS
APP_modvs := Mod-VS
APP_modtrex := Mod-TRex
APP_modvirus := Mod-Virus
APP_modnord := Mod-Nord
APP_modjp8000 := Mod-JP8000
APP_usbaudio := USBAudio
APP_proxy := Proxy
$(foreach s,$(SYNTHS),$(eval VERSION_$(s) := $(shell cat ../Synths/$(s)/VERSION)))

# ---- the effects library (fxlib/), linked into every synth: compiled once with its own flags (bit-exact float EQ) ----
FXLIB      := fxlib
FXLIB_OUT  := $(FXLIB)/build
FXLIB_C    := fxlib fxparam fxmix fxeq fxcode fxrev fxours fxparams
FXLIB_OBJS := $(FXLIB_C:%=$(FXLIB_OUT)/%.o) $(FXLIB_OUT)/fxl_tables.o
FXLIB_CC   := $(CROSS)gcc -m4 -ml -fsingle-precision-constant -O2 -ffreestanding -fno-pic -fno-pie -fno-builtin \
              -fno-tree-loop-distribute-patterns -fno-stack-protector -fno-asynchronous-unwind-tables -ffp-contract=off -frounding-math -I$(FXLIB)/c -I$(FXLIB_OUT)
$(FXLIB_OUT)/%.o: $(FXLIB)/c/%.c $(wildcard $(FXLIB)/c/*.h) $(FXLIB_OUT)/fxours.h
	@mkdir -p $(FXLIB_OUT)
	$(FXLIB_CC) -c -o $@.$$$$ $< && mv $@.$$$$ $@
$(FXLIB_OUT)/%.o: $(FXLIB_OUT)/%.c
	$(FXLIB_CC) -c -o $@.$$$$ $< && mv $@.$$$$ $@
$(FXLIB_OUT)/fxl_tables.c: $(wildcard $(FXLIB)/roland/*/*.esp $(FXLIB)/ours/*/*.esp $(FXLIB)/system/*.esp) $(FXLIB)/tools/build.py
	@mkdir -p $(FXLIB_OUT)
	python3 $(FXLIB)/tools/build.py c $@.$$$$.c && mv $@.$$$$.c $@
$(FXLIB_OUT)/fxours.h: $(wildcard $(FXLIB)/ours/mfx/*.esp) $(FXLIB)/tools/gen_ours_h.py
	@mkdir -p $(FXLIB_OUT)
	python3 $(FXLIB)/tools/gen_ours_h.py $@.$$$$ && mv $@.$$$$ $@

# ---- the synths on the bare runtime (instrument_rt.c): one entry per synth ----
INST_FLAGS := -DIRQ_VECTOR -m4 -fsingle-precision-constant -O2 -ffinite-math-only -fno-signed-zeros -fno-math-errno -Iapi -DVA_HOST -DVA_BARE
SDK_UI     := api/panel.c api/ui.c api/bank.c api/patch.c api/remote.c api/fx.c api/fx_data.c api/fxstd.c api/settings.c api/tempo.c
RT         := irq.c din.c instrument_rt.c instrument_stubs.c fxchip.c $(FXLIB_OBJS) ata.c nand.c fat.c audio.c panel.c usbmidi.c esp.c inflate.c
MP         := ../Synths/modphys
MX         := ../Synths/modcz
MO         := ../Synths/modarp
MJ         := ../Synths/modjv80
MXV        := ../Synths/modxv3080
MY         := ../Synths/moddx7
MS         := ../Synths/modsf2
MD         := ../Synths/modmoog
MW         := ../Synths/modwave
MM         := ../Synths/modm1
MWS        := ../Synths/modws
MVS        := ../Synths/modvs
MTX        := ../Synths/modtrex
MVI        := ../Synths/modvirus
MN         := ../Synths/modnord
MJP        := ../Synths/modjp8000
MU         := ../Synths/usbaudio
MPX        := ../Synths/proxy
CFLAGS_modphys := $(INST_FLAGS) -I$(MP) -DINSTRUMENT_NAME='"MOD-PHYS"' '-DINSTRUMENT_VERSION="$(VERSION_modphys)"'
SRC_modphys := $(RT) $(MP)/engine.c $(MP)/params.c $(MP)/menu.c api/mm.c $(SDK_UI)
CFLAGS_modcz := $(INST_FLAGS) -I$(MX) -DBARE_CFG='"B:\\MODCZ.CFG"' -DINSTRUMENT_NAME='"MOD-CZ"' '-DINSTRUMENT_VERSION="$(VERSION_modcz)"'
SRC_modcz := $(RT) $(MX)/engine.c $(MX)/params.c $(MX)/menu.c $(SDK_UI)
CFLAGS_modmoog := $(INST_FLAGS) -I$(MX) -DMOD_MOOG -DBARE_CFG='"B:\\MODMOOG.CFG"' -DINSTRUMENT_NAME='"MOD-MOOG"' '-DINSTRUMENT_VERSION="$(VERSION_modmoog)"'
SRC_modmoog := $(RT) $(MX)/engine.c $(MX)/params.c $(MX)/menu.c $(SDK_UI)
CFLAGS_modarp := $(INST_FLAGS) -I$(MO) -I$(MX) -DBARE_CFG='"B:\\MODARP.CFG"' -DINSTRUMENT_NAME='"MOD-ARP"' '-DINSTRUMENT_VERSION="$(VERSION_modarp)"'
SRC_modarp := $(RT) $(MO)/engine.c $(MO)/params.c $(MO)/menu.c api/mm.c $(SDK_UI)
CFLAGS_modjv80 := $(INST_FLAGS) -I$(MJ) -DNO_START_LOAD -DBARE_CFG='"B:\\MODJV80.CFG"' -DINSTRUMENT_NAME='"MOD-JV80"' '-DINSTRUMENT_VERSION="$(VERSION_modjv80)"'
SRC_modjv80 := $(RT) $(MJ)/engine.c $(MJ)/store.c $(MJ)/params.c $(MJ)/menu.c $(SDK_UI)
CFLAGS_modxv3080 := $(INST_FLAGS) -I$(MXV) -DNO_START_LOAD -DBARE_CFG='"B:\\MODXV.CFG"' -DINSTRUMENT_NAME='"MOD-XV3080"' '-DINSTRUMENT_VERSION="$(VERSION_modxv3080)"'
SRC_modxv3080 := $(RT) $(MXV)/engine.c $(MXV)/store.c $(MXV)/params.c $(MXV)/menu.c $(SDK_UI)
CFLAGS_moddx7 := $(INST_FLAGS) -fwrapv -I$(MY) -DNO_START_LOAD -DBARE_CFG='"B:\\MODDX7.CFG"' -DINSTRUMENT_NAME='"MOD-DX7"' '-DINSTRUMENT_VERSION="$(VERSION_moddx7)"'
SRC_moddx7 := $(RT) $(MY)/synth.c $(MY)/dx_core.c $(MY)/dx_tables.c $(MY)/carts.c $(MY)/params.c $(MY)/menu.c $(SDK_UI)
CFLAGS_modsf2 := $(INST_FLAGS) -I$(MS) -DNO_START_LOAD -DBARE_CFG='"B:\\MODSF2.CFG"' -DINSTRUMENT_NAME='"MOD-SF2"' '-DINSTRUMENT_VERSION="$(VERSION_modsf2)"'
SRC_modsf2 := $(RT) $(MS)/engine.c $(MS)/store.c $(MS)/sf2.c $(MS)/sfz.c $(MS)/params.c $(MS)/menu.c api/mm.c $(SDK_UI)
CFLAGS_modwave := $(INST_FLAGS) -I$(MW) -I$(MX) -DMOD_WAVE -DBARE_CFG='"B:\\MODWAVE.CFG"' -DINSTRUMENT_NAME='"MOD-WAVE"' '-DINSTRUMENT_VERSION="$(VERSION_modwave)"'
SRC_modwave := $(RT) $(MW)/waves.c $(MX)/engine.c $(MX)/params.c $(MX)/menu.c $(SDK_UI)
CFLAGS_modm1 := $(INST_FLAGS) -I$(MM) -DNO_START_LOAD -DBARE_CFG='"B:\\MODM1.CFG"' -DINSTRUMENT_NAME='"MOD-M1"' '-DINSTRUMENT_VERSION="$(VERSION_modm1)"'
SRC_modm1 := $(RT) $(MM)/engine.c $(MM)/store.c $(MM)/menu.c $(SDK_UI)
CFLAGS_modws := $(INST_FLAGS) -I$(MWS) -DNO_START_LOAD -DBARE_CFG='"B:\\MODWS.CFG"' -DINSTRUMENT_NAME='"MOD-WS"' '-DINSTRUMENT_VERSION="$(VERSION_modws)"'
SRC_modws := $(RT) $(MWS)/engine.c $(MWS)/store.c $(MWS)/menu.c $(SDK_UI)
CFLAGS_modvs := $(INST_FLAGS) -I$(MVS) -DNO_START_LOAD -DBARE_CFG='"B:\\MODVS.CFG"' -DINSTRUMENT_NAME='"MOD-VS"' '-DINSTRUMENT_VERSION="$(VERSION_modvs)"'
SRC_modvs := $(RT) $(MVS)/engine.c $(MVS)/dsp.c $(MVS)/store.c $(MVS)/menu.c $(SDK_UI)
CFLAGS_modtrex := $(INST_FLAGS) -I$(MTX) -DNO_START_LOAD -DBARE_CFG='"B:\\MODTREX.CFG"' -DINSTRUMENT_NAME='"MOD-TREX"' '-DINSTRUMENT_VERSION="$(VERSION_modtrex)"'
SRC_modtrex := $(RT) $(MTX)/engine.c $(MTX)/store.c $(MTX)/menu.c $(SDK_UI)
CFLAGS_modvirus := $(INST_FLAGS) -I$(MVI) -DNO_START_LOAD -DBARE_CFG='"B:\\MODVIRUS.CFG"' -DINSTRUMENT_NAME='"MOD-VIRUS"' '-DINSTRUMENT_VERSION="$(VERSION_modvirus)"'
SRC_modvirus := $(RT) $(MVI)/engine.c $(MVI)/store.c $(MVI)/menu.c $(SDK_UI)
CFLAGS_modnord := $(INST_FLAGS) -I$(MN) -DNO_START_LOAD -DBARE_CFG='"B:\\MODNORD.CFG"' -DINSTRUMENT_NAME='"MOD-NORD"' '-DINSTRUMENT_VERSION="$(VERSION_modnord)"'
SRC_modnord := $(RT) $(MN)/engine.c $(MN)/store.c $(MN)/menu.c $(SDK_UI)
CFLAGS_modjp8000 := $(INST_FLAGS) -I$(MJP) -DNO_START_LOAD -DBARE_CFG='"B:\\MODJP8000.CFG"' -DINSTRUMENT_NAME='"MOD-JP8000"' '-DINSTRUMENT_VERSION="$(VERSION_modjp8000)"'
SRC_modjp8000 := $(RT) $(MJP)/engine.c $(MJP)/store.c $(MJP)/menu.c $(MJP)/effects.c $(MJP)/sysex.c $(MJP)/arp.c $(SDK_UI)
CFLAGS_usbaudio := $(INST_FLAGS) -I$(MU) -I. -DNO_START_LOAD -DBARE_CFG='"B:\\USBAUDIO.CFG"' -DINSTRUMENT_NAME='"USBAUDIO"' '-DINSTRUMENT_VERSION="$(VERSION_usbaudio)"'
SRC_usbaudio := $(RT) uac.c $(MU)/engine.c $(MU)/menu.c $(SDK_UI)
CFLAGS_proxy := $(INST_FLAGS) -I$(MPX) -I. -DNO_START_LOAD -DBARE_CFG='"B:\\PROXY.CFG"' -DINSTRUMENT_NAME='"PROXY"' '-DINSTRUMENT_VERSION="$(VERSION_proxy)"'
SRC_proxy := $(RT) usbfiles.c $(MPX)/main.c api/files.c api/monitor.c $(SDK_UI)

HEADERS    := $(wildcard *.h)

.DEFAULT_GOAL := all
all: $(SYNTHS)
bins: $(SYNTHS:%=build/%.BIN)

.SECONDEXPANSION:
# every header beside a source (api/, the synth's folder) counts too: a changed size in a header must rebuild the image
$(SYNTHS:%=build/%.elf): build/%.elf: start.S board.c lcd.c $$(SRC_$$*) $$(wildcard $$(addsuffix *.h,$$(sort $$(dir $$(SRC_$$*))))) $(HEADERS) Makefile ../Synths/$$*/VERSION link.ld
	@mkdir -p build
	$(CC) $(subst -m4-nofpu,,$(CFLAGS)) $(CFLAGS_$*) -Wa,--isa=sh4 -c -o build/$*.start.o start.S
	$(CC) $(subst -m4-nofpu,,$(CFLAGS)) $(CFLAGS_$*) $(LDFLAGS) -o $@ build/$*.start.o board.c lcd.c $(SRC_$*) -lgcc

build/%.raw: build/%.elf
	$(CROSS)objcopy -O binary $< $@

build/%.BIN: build/%.raw
	python3 tools/vbin.py pack $< $@

# a synth: build it, then put it in the card folder as its program
$(SYNTHS): %: build/%.BIN
	@mkdir -p $(CARD)
	cp $< $(CARD)/$(APP_$*).app
	@echo "put in $(CARD)/: $(APP_$*).app"

# ---- for Vemu's "run SYNTH": the same sources on top of a running VariOS-8 (hle/) instead of the bare runtime ----
HLE_SYNTHS := $(filter-out usbaudio proxy,$(SYNTHS))
HLE_RT     := hle/hook.S hle/hook.c hle/glue.c esp.c fxchip.c $(FXLIB_OBJS)
HLE_CFLAGS  = $(subst -m4-nofpu,,$(CFLAGS)) $(filter-out -DIRQ_VECTOR,$(CFLAGS_$*))
hle: $(HLE_SYNTHS:%=build/hle/%.elf)

$(HLE_SYNTHS:%=build/hle/%.elf): build/hle/%.elf: $$(SRC_$$*) hle/hook.S hle/hook.c hle/glue.c hle/link.ld $$(wildcard $$(addsuffix *.h,$$(sort $$(dir $$(SRC_$$*))))) $(HEADERS) Makefile ../Synths/$$*/VERSION
	@mkdir -p build/hle
	$(CC) $(HLE_CFLAGS) -nostdlib -static -no-pie -T hle/link.ld -Wl,--build-id=none -Wl,--no-warn-rwx-segments \
	  -Wl,--wrap=va_service -o $@ $(HLE_RT) $(filter-out $(RT),$(SRC_$*)) -lgcc

# drives VariOS-8's own effect routines in Vemu, for the tools in fxlib/tools that record them
build/hle/fxprobe.elf: fxlib/tools/probe.c hle/hook.S hle/hook.c hle/glue.c hle/link.ld api/panel.c api/fx_data.c $(HEADERS) Makefile
	@mkdir -p build/hle
	$(CC) $(subst -m4-nofpu,,$(CFLAGS)) -Iapi -I. -nostdlib -static -no-pie -T hle/link.ld -Wl,--build-id=none -Wl,--no-warn-rwx-segments \
	  -o $@ hle/hook.S hle/hook.c hle/glue.c api/panel.c api/fx_data.c fxlib/tools/probe.c -lgcc

# for scripts that build the same sources another way (Vemu/tests)
print-%: ; @: $(info $($*))

check: bins
	for p in $(SYNTHS); do python3 check.py build/$$p.elf build/$$p.raw build/$$p.BIN || exit 1; done

clean:
	rm -rf build $(FXLIB_OUT)

.PRECIOUS: build/%.raw
.PHONY: all bins check clean $(SYNTHS)
