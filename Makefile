# Top-level build: one target per component, each built from its subfolder.
COMPONENTS := GUI Vemu Synths Launcher Roland

.DEFAULT_GOAL := all
all: $(COMPONENTS)

# a colored header before each component (plain when the output is not a terminal, or NO_COLOR is set)
$(COMPONENTS):
	@if [ -t 1 ] && [ -z "$$NO_COLOR" ]; then printf '\033[1;36m========== Building %s ==========\033[0m\n' "$@"; \
	else printf '========== Building %s ==========\n' "$@"; fi
	@$(MAKE) --no-print-directory -C $@

# the user's files in ~/.varios (VARIOS_HOME); not part of "all". Existing flash chips and what the unit saved are kept.
varios: flash card
# the emulated unit's flash chips (needs VARIOS_UPDATE.rom: Roland/README.md)
flash: Vemu
	Tools/setup-varios
# card.img, from ModCard/ and RomCard/
card: Synths Launcher Roland
	Tools/newcard

clean:
	@for c in $(COMPONENTS) Tools/vsfat; do $(MAKE) -C $$c clean || exit 1; done

.PHONY: all varios flash card clean $(COMPONENTS)
