# For a Makefile that builds vsfat into its program: set VSFAT_DIR to this folder, include this file, link $(VSFAT_OBJ)
# and add $(VSFAT_INC) where vsfat.h is used. FatFs is fetched when missing.
FATFS_DIR := $(VSFAT_DIR)/../../third_party/fatfs
ifeq ($(wildcard $(FATFS_DIR)/ff.c),)
$(shell $(VSFAT_DIR)/../fetch-deps >&2)
endif
# two volumes (a card and the internal flash): a FatFs fetched before that needs its setting changed
ifneq ($(shell grep -c '^\#define FF_VOLUMES[[:space:]]*1' $(FATFS_DIR)/ffconf.h),0)
$(shell sed -i 's/^\(\#define FF_VOLUMES[[:space:]]*\)1/\12/' $(FATFS_DIR)/ffconf.h)
endif
VSFAT_INC := -I$(VSFAT_DIR)
VSFAT_OBJ := build/vsfat/vsfat.o build/vsfat/ff.o build/vsfat/ffunicode.o
VSFAT_CFLAGS := -std=gnu11 -O2 -fPIC -pthread -I$(FATFS_DIR) -I$(VSFAT_DIR)
build/vsfat/vsfat.o: $(VSFAT_DIR)/vsfat.c $(VSFAT_DIR)/vsfat.h $(FATFS_DIR)/ffconf.h
	@mkdir -p $(@D)
	$(CC) $(VSFAT_CFLAGS) -Wall -Wextra -c -o $@ $<
build/vsfat/%.o: $(FATFS_DIR)/%.c $(FATFS_DIR)/ffconf.h
	@mkdir -p $(@D)
	$(CC) $(VSFAT_CFLAGS) -c -o $@ $<
