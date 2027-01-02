# The build rules of SPO/OGE. The Makefile includes this file before banks.mk,
# compiles with -Isrc, and links to $(SPOOGE_LINKED) in place of the NEX.

# Headers that are made from game.cfg, gfx/pictures.json and the files
# in gfx/own/. Every object needs
# them, so make writes them before the first compile.
DEPS += src/config.h src/disk/pics.h src/disk/regions.h src/disk/own.h

SPOOGE_CONFIG := tools/config.py tools/originals.py tools/pictures.py

src/config.h: game.cfg $(SPOOGE_CONFIG)
	$(SAY) "  CFG   $@"
	$(Q)python3 tools/config.py header $< $@

# make writes this file, then starts again with it. With no file to download,
# the network functions of src/boot/net.lst stay out of the program: the list
# counts as read, and empty (sp_lst_read in the Makefile). A fault in game.cfg
# shows once, from the rule of src/config.h.
$(BUILD_DIR)/config.mk: game.cfg $(SPOOGE_CONFIG)
	$(Q)python3 tools/config.py make $< $@ 2> /dev/null

-include $(BUILD_DIR)/config.mk
ifndef SPOOGE_DOWNLOADS
sp_lst_cache_$(abspath src/boot/net.lst) :=
endif

SPOOGE_PACK := tools/pack.py $(SPOOGE_CONFIG)

src/disk/pics.h: gfx/pictures.json $(SPOOGE_PACK)
	$(SAY) "  PACK  src/disk/pics.h src/disk/regions.h"
	$(Q)python3 tools/pack.py headers $(@D)

# The rule above writes both files. This one is for a regions.h that is missing.
src/disk/regions.h: src/disk/pics.h
	$(Q)test -f $@ || python3 tools/pack.py headers $(@D)

# The places of the files in gfx/own/. pack.py does not touch a header that is
# right, so a new picture of the same size compiles nothing again.
SPOOGE_OWN := $(shell find gfx/own 2>/dev/null)

src/disk/own.h: gfx gfx/pictures.json $(SPOOGE_PACK) $(SPOOGE_OWN)
	$(Q)python3 tools/pack.py own $@

# The masks, the palettes, the files of gfx/own/ and the index of the pictures go after the program in
# the NEX file. The program reads them from the card. The folders are in the
# list too: they change when a file goes away. When there is nothing to add,
# gfx.bin is empty and the NEX is the file that the link wrote.
SPOOGE_GFX := $(shell find gfx/masks gfx/palettes gfx/own 2>/dev/null)
SPOOGE_LINKED := $(TMP_DIR)/linked.nex

$(TMP_DIR)/gfx.bin: gfx gfx/pictures.json game.cfg $(SPOOGE_PACK) $(SPOOGE_GFX) | dirs
	$(SAY) "  PACK  $@"
	$(Q)python3 tools/pack.py data $@

$(OUT_DIR)/$(NAME).nex: $(SPOOGE_LINKED) $(TMP_DIR)/gfx.bin
	$(SAY) "  NEX   $@"
	$(Q)if test -s $(TMP_DIR)/gfx.bin; then python3 $(SP_LIB)/tools/sp.py nex append $^ $@ > /dev/null; else cp $< $@; fi
