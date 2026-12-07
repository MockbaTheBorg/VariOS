# Roland's programs, patched to run from our PC card next to our synths; each is put in ../ModCard/.
PROGRAMS := VC-1 VC-2 VariOS-8 VariOS-303 OS-1.07

.DEFAULT_GOAL := all
all: $(PROGRAMS)

$(PROGRAMS):
	$(MAKE) -C $@

clean:
	@for p in $(PROGRAMS); do $(MAKE) -C $$p clean || exit 1; done

.PHONY: all clean $(PROGRAMS)
