# Top-level build: one target per component, each built from its subfolder.
COMPONENTS := GUI Vemu Synths Launcher Roland

.DEFAULT_GOAL := all
all: $(COMPONENTS)

$(COMPONENTS):
	$(MAKE) -C $@

clean:
	@for c in $(COMPONENTS); do $(MAKE) -C $$c clean || exit 1; done

.PHONY: all clean $(COMPONENTS)
