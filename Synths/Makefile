# The synths are built by the SDK (../SDK/Makefile): all of them, or one: make modcz
SYNTHS := $(patsubst %/,%,$(wildcard */))
.DEFAULT_GOAL := all
all:
	$(MAKE) -C ../SDK all
$(SYNTHS):
	$(MAKE) -C ../SDK $@
clean:
	$(MAKE) -C ../SDK clean
.PHONY: all clean $(SYNTHS)
