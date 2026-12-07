# The synths are built by the SDK (../SDK/Makefile): all of them, or one: make modcz
# make test: their tests (test.mk)
SYNTHS := $(patsubst %/,%,$(wildcard */))
.DEFAULT_GOAL := all
all:
	$(MAKE) -C ../SDK all
$(SYNTHS):
	$(MAKE) -C ../SDK $@
clean:
	$(MAKE) -C ../SDK clean
	rm -rf $(SYNTHS:%=%/build)
.PHONY: all clean $(SYNTHS)
include test.mk
