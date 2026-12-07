# Top-level build: one target per component, each built from its subfolder.
COMPONENTS := GUI Vemu Synths Launcher Roland

.DEFAULT_GOAL := all
all: $(COMPONENTS)

# a colored header before each component (plain when the output is not a terminal, or NO_COLOR is set)
$(COMPONENTS):
	@if [ -t 1 ] && [ -z "$$NO_COLOR" ]; then printf '\033[1;36m========== Building %s ==========\033[0m\n' "$@"; \
	else printf '========== Building %s ==========\n' "$@"; fi
	@$(MAKE) --no-print-directory -C $@

clean:
	@for c in $(COMPONENTS) Tools/vsfat; do $(MAKE) -C $$c clean || exit 1; done

.PHONY: all clean $(COMPONENTS)
