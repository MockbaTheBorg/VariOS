# The synths' tests: engines, loaders and panels built for the PC (SDK/api/host stands in for the unit), most of them
# under the address and undefined-behaviour sanitizers. Each test works in <synth>/build/.
#   make test           all of them
#   make test-NAME      one synth
# Included by Makefile. Sound data comes from RomCard/ (Tools/rom/ makes it); a test, or a part of one, whose files are missing is skipped.
# Reference sources of other projects, for the comparisons that need them:
#   MODCZ_SRC, MODELV_SRC   the folder with MockbaModular.hpp of the MM_ModelX / MM_ModelV VCV Rack modules
#   DEXED                   a folder with Dexed's engine sources, msfa/ and engine/

MODCZ_SRC  ?= $(HOME)/Coding/VCV/MM_ModelX/src
MODELV_SRC ?= $(HOME)/Coding/VCV/MM_ModelV/src
DEXED      ?=
CARD       := $(abspath ../RomCard)
TESTED     := modarp modcz moddx7 modjv80 modm1 modmoog modphys modsf2 modtrex modvs modwave modws modxv3080

test: $(TESTED:%=test-%)

API   := ../../SDK/api
SAN   := -fsanitize=address,undefined -fno-sanitize-recover=all
UI    := $(addprefix $(API)/,panel.c ui.c bank.c patch.c remote.c fx.c fx_data.c fxstd.c settings.c tempo.c host/hostfw.c host/hostfs.c)
VSUI  := $(addprefix $(API)/,panel.c ui.c remote.c fx.c fx_data.c fxstd.c settings.c tempo.c host/hostfw.c host/hostfs.c)
# run in <synth>/: $(call HOSTCC,flags)
HOSTCC = cc -O2 -g -Wall -fsingle-precision-constant -DVA_HOST '-DINSTRUMENT_VERSION="$(shell cat $(S)/VERSION)"' \
         -Itest -I$(API)/host -I. $(1) -idirafter $(API)
RENDER = $(API)/host/render.c

S = $(patsubst factory-%,%,$(@:test-%=%))
IN = cd $(S) && mkdir -p build/wav &&
# a skip message, or the commands: $(call NEEDS,file,commands)
NEEDS = if [ ! -e "$(1)" ]; then echo "$@: skipped, no $(1)"; else $(2); fi
# the synth's Factory bank (patch.h) in a test's card folder, without a user bank: $(call FAC,KEY,folder). A test
# that needs it depends on RomCard's copy, which "make factory-<synth>" writes when it is missing.
FACBNK = $(CARD)/BNK/$(1)/Factory.bnk
# Mod-DX7 test voices (test/factory.c), never on the card: ROM1A.syx is the factory cartridge
DX7SYX = moddx7/build/Factory.syx
FAC = mkdir -p $(2)/BNK/$(1) && cp $(call FACBNK,$(1)) $(2)/BNK/$(1)/ && rm -f $(2)/BNK/$(1)/User*.bnk

test-modarp: $(call FACBNK,ARP)
	$(IN) rm -rf build/BNK build/*.cfg build/*.CFG && mkdir -p build/osc && $(call FAC,ARP,build) && \
	cc -O2 -Wall -I. -o build/osctest test/osctest.c -lm && build/osctest build/osc && python3 -I test/alias.py build/osc && \
	$(call HOSTCC,) -o build/otest test/otest.c params.c menu.c $(UI) $(API)/mm.c -lm && (cd build && ./otest) && \
	$(call HOSTCC,) -o build/render $(RENDER) engine.c params.c menu.c $(UI) $(API)/mm.c -lm && VA_ROOT=build python3 -I test/presets.py

CZSRC = params.c menu.c $(UI)
test-modcz: $(call FACBNK,CZ)
	@$(IN) mkdir -p build/cz build/uitest && $(call FAC,CZ,build/uitest) && $(call FAC,CZ,build) && \
	$(call HOSTCC,) -o build/czalias test/czalias.c -lm && build/czalias build/cz > /dev/null && python3 -I test/czalias.py build/cz && \
	$(call HOSTCC,) -o build/uitest/uitest test/uitest.c $(CZSRC) -lm && (cd build/uitest && ./uitest) && \
	rm -rf build/banktest && mkdir -p build/banktest && $(call HOSTCC,) $(SAN) -o build/banktest/banktest test/banktest.c $(CZSRC) -lm && \
	(cd build/banktest && ASAN_OPTIONS=detect_leaks=0 VA_ROOT=. ./banktest $(call FACBNK,CZ)) && \
	$(call HOSTCC,) -o build/render $(RENDER) engine.c $(CZSRC) -lm && VA_ROOT=build python3 -I test/presets.py && \
	$(call NEEDS,$(MODCZ_SRC)/MockbaModular.hpp,python3 -I test/extract.py $(MODCZ_SRC)/MockbaModular.hpp build/modcz_dsp.h && \
	  c++ -O2 -Wall -fsingle-precision-constant -Ibuild -I$(API) -c -o build/ref.o test/ref.cpp && \
	  $(call HOSTCC,) -DMX_TEST_EXACT_EXP2 -DMX_TEST_FULL_RATE -o build/dsptest test/dsptest.c build/ref.o $(CZSRC) -lstdc++ -lm && \
	  build/dsptest)

MOOGSRC = ../modcz/params.c ../modcz/menu.c $(UI)
MOOG    = -DMOD_MOOG -I../modcz
test-modmoog: $(call FACBNK,MOOG)
	@$(IN) $(call FAC,MOOG,build) && \
	$(call HOSTCC,$(MOOG)) -o build/dtest test/dtest.c $(MOOGSRC) -lm && (cd build && ./dtest) && \
	$(call HOSTCC,$(MOOG)) -o build/render $(RENDER) ../modcz/engine.c $(MOOGSRC) -lm && VA_ROOT=build python3 -I test/presets.py && \
	$(call NEEDS,$(MODELV_SRC)/MockbaModular.hpp,python3 -I test/extract.py $(MODELV_SRC)/MockbaModular.hpp build/modelv_dsp.h && \
	  c++ -O2 -Wall -Ibuild -I../modcz -o build/osctest test/osctest.cpp -lm && build/osctest build && python3 -I test/alias.py build)

test-modwave: $(call FACBNK,WAVE)
	@$(call NEEDS,$(CARD)/WAV,$(IN) ln -sfn $(CARD)/WAV build/WAV && $(call FAC,WAVE,build) && \
	  $(call HOSTCC,-DMOD_WAVE -I../modcz/test -I../modcz) $(SAN) -o build/wtest test/wtest.c waves.c $(MOOGSRC) -lm && \
	  cd build && ASAN_OPTIONS=detect_leaks=0 VA_ROOT=. ./wtest)

DX7SRC = synth.c dx_core.c dx_tables.c carts.c params.c menu.c $(UI)
test-moddx7: $(DX7SYX)
	@$(call NEEDS,$(CARD)/SYX/DX7,$(IN) $(call HOSTCC,-fwrapv) $(SAN) -o build/app test/app.c $(DX7SRC) -lm && \
	  python3 -I test/run.py)
	@if [ -z "$(DEXED)" ]; then echo "$@: the comparison with Dexed's engine skipped, no DEXED="; else sh moddx7/test/engine.sh $(DEXED); fi

PHYSSRC = engine.c params.c menu.c $(UI) $(API)/mm.c
test-modphys: $(call FACBNK,PHYS)
	$(IN) $(call FAC,PHYS,build/card) && $(call HOSTCC,) -o build/render test/render.c $(PHYSSRC) -lm && \
	$(call HOSTCC,) $(SAN) -o build/render_san test/render.c $(PHYSSRC) -lm && \
	$(call HOSTCC,) $(SAN) -o build/uitest test/uitest.c $(PHYSSRC) -lm && python3 -I test/run.py

SF2SRC = store.c sf2.c sfz.c params.c menu.c $(UI) $(API)/mm.c
test-modsf2:
	$(IN) $(call HOSTCC,) -o build/render test/render.c engine.c $(SF2SRC) -lm && \
	$(call HOSTCC,) $(SAN) -o build/render_san test/render.c engine.c $(SF2SRC) -lm && \
	$(call HOSTCC,) $(SAN) -o build/uitest test/uitest.c engine.c $(SF2SRC) -lm && python3 -B test/run.py

JVSRC = engine.c store.c params.c menu.c $(UI)
test-modjv80:
	$(IN) mkdir -p build/ROM && { [ ! -d $(CARD)/ROM/JV ] || ln -sfn $(CARD)/ROM/JV build/ROM/JV; } && \
	$(call HOSTCC,) -o build/render test/render.c $(JVSRC) -lm && \
	$(call HOSTCC,) $(SAN) -o build/render_san test/render.c $(JVSRC) -lm && python3 -B test/run.py

# every patch of every bank file in RomCard/ROM/XV: none may fail to load or give a non-finite sample
test-modxv3080:
	@$(call NEEDS,$(CARD)/ROM/XV/INT Internal.bin,$(IN) mkdir -p build/ROM && ln -sfn $(CARD)/ROM/XV build/ROM/XV && \
	  $(call HOSTCC,) -o build/render test/render.c $(JVSRC) -lm && \
	  $(call HOSTCC,) $(SAN) -o build/render_san test/render.c $(JVSRC) -lm && \
	  cd build && VA_ROOT=. ./render --all | tail -2 && \
	  printf '0 90 60 100\n0 90 64 100\n200 80 60 0\n200 80 64 0\n' | VA_ROOT=. ./render_san 0 0 wav/int0.wav 400)

# the banks of RomCard in the synth's build/, with test files in other dump formats beside them
KORG = mkdir -p build/ROM build/SYX build/ptcard && rm -rf build/ptcard/* build/ROM/$(1) build/SYX/$(1) && \
       ln -s $(CARD)/ROM/$(1) build/ROM/$(1) && cp -r $(CARD)/SYX/$(1) build/SYX/$(1) && \
       ln -s ../ROM build/ptcard/ROM && ln -s ../SYX build/ptcard/SYX
KORGSRC = engine.c store.c menu.c $(UI)
KORGBUILD = $(call HOSTCC,) -o build/render test/render.c $(KORGSRC) -lm && \
            $(call HOSTCC,) $(SAN) -o build/render_san test/render.c $(KORGSRC) -lm && \
            $(call HOSTCC,) $(SAN) -o build/patchtest test/patchtest.c $(KORGSRC) -lm

test-modm1:
	@$(call NEEDS,$(CARD)/ROM/M1,$(IN) $(call KORG,M1) && $(KORGBUILD) && \
	  python3 -B test/mkdumps.py "build/SYX/M1/MPC-00P M1 Presets.syx" build/SYX/M1 && \
	  ASAN_OPTIONS=detect_leaks=0 VA_ROOT=build/ptcard build/patchtest && \
	  ASAN_OPTIONS=detect_leaks=0 VA_ROOT=build build/render_san --all)

test-modws:
	@$(call NEEDS,$(CARD)/ROM/WS,$(IN) $(call KORG,WS) && $(KORGBUILD) && \
	  python3 -B test/mkdumps.py build/ROM/WS/FACTORY.syx build/SYX/WS && \
	  ASAN_OPTIONS=detect_leaks=0 VA_ROOT=build/ptcard build/patchtest && \
	  ASAN_OPTIONS=detect_leaks=0 VA_ROOT=build build/render_san --all)

test-modtrex:
	@$(call NEEDS,$(CARD)/PCG/TRITON/FACTORY.PCG,$(IN) rm -rf build/test.d && mkdir -p build/test.d/PCG/TRITON build/test.d/ROM && \
	  ln -s $(CARD)/ROM/TRITON build/test.d/ROM/TRITON && cp $(CARD)/PCG/TRITON/FACTORY.PCG build/test.d/PCG/TRITON/ && \
	  python3 -I test/mkpcg.py build/test.d/PCG/TRITON/FACTORY.PCG build/test.d/PCG/TRITON/TEST.PCG && $(KORGBUILD) && \
	  ASAN_OPTIONS=detect_leaks=0 VA_ROOT=build/test.d build/render_san --all && rm -rf build/test.d/BNK && \
	  ASAN_OPTIONS=detect_leaks=0 VA_ROOT=build/test.d build/patchtest)

VSSRC = engine.c dsp.c store.c menu.c $(VSUI)
test-modvs:
	@$(call NEEDS,$(CARD)/ROM/VS/VS.bin,$(IN) mkdir -p build/ROM && ln -sfn $(CARD)/ROM/VS build/ROM/VS && \
	  $(call HOSTCC,-DVS_PC_TEST) $(SAN) -o build/render_san test/render.c $(VSSRC) -lm && \
	  ASAN_OPTIONS=detect_leaks=0 VA_ROOT=build build/render_san --all)

# The Factory banks (patch.h) from the factory patches the programs still hold: RomCard/BNK/<KEY>/Factory.bnk.
#   make factory          all of them (a file already in RomCard is replaced)
FACTORY := modarp modcz modmoog modwave modphys
FACSRC_modarp   := engine.c params.c menu.c $(UI) $(API)/mm.c
FACSRC_modcz    := engine.c $(CZSRC)
FACSRC_modmoog  := ../modcz/engine.c $(MOOGSRC)
FACSRC_modwave  := waves.c ../modcz/engine.c $(MOOGSRC)
FACSRC_modphys  := $(PHYSSRC)
FACFLAGS_modmoog := $(MOOG)
FACFLAGS_modwave := -DMOD_WAVE -I../modcz
factory: $(FACTORY:%=factory-%)
$(FACTORY:%=factory-%):
	@s=$(@:factory-%=%); cd $$s && mkdir -p build/fac && rm -f build/fac/BNK/*/Factory.bnk && \
	$(call HOSTCC,$(FACFLAGS_$(@:factory-%=%))) -o build/mkfactory $(API)/host/mkfactory.c $(FACSRC_$(@:factory-%=%)) -lm && \
	(cd build/fac && VA_ROOT=. ../mkfactory > /dev/null) && \
	for d in build/fac/BNK/*/; do k=$$(basename $$d); [ -f $$d/Factory.bnk ] || continue; \
	  mkdir -p $(CARD)/BNK/$$k && cp $$d/Factory.bnk $(CARD)/BNK/$$k/ && echo "$$s: $(CARD)/BNK/$$k/Factory.bnk"; done

$(call FACBNK,ARP): ; $(MAKE) --no-print-directory factory-modarp
$(call FACBNK,CZ): ; $(MAKE) --no-print-directory factory-modcz
$(call FACBNK,MOOG): ; $(MAKE) --no-print-directory factory-modmoog
$(call FACBNK,WAVE): ; $(MAKE) --no-print-directory factory-modwave
$(call FACBNK,PHYS): ; $(MAKE) --no-print-directory factory-modphys
$(DX7SYX): moddx7/test/mksyx.c moddx7/test/factory.c
	@cd moddx7 && mkdir -p build && $(call HOSTCC,-fwrapv) -o build/mksyx test/mksyx.c test/factory.c $(DX7SRC) -lm && \
	build/mksyx build/Factory.syx

.PHONY: test $(TESTED:%=test-%) factory $(FACTORY:%=factory-%)
