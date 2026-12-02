# Native Linux core (not the Windows release build).
CC = cc
BUILD := build/native
CORE := adf_operations adf_integrity adf_links adf_sector_usage blocks bootblocks constants color \
        globals utils utils-file print logs lfn eadf mfm search_pattern tiny_regex version_parse pl_enc \
        adf_filesystem_integrity adf_issues adf_print_sector_details adf_summary bootblock file_database \
        adf_file_matching xml 8svx_parse hashchain adf_root_dates adf_checksums adf_repair adf_repair_details \
        adf_file_recovery salvage import_file utils-gfx utils-ppm font icon keymap preferences dir_traversal adf_extract \
        search_engine search_token tosec adfw
ENTITIES := directory_entry orphan_entry vector mem_buffer hash_table icon_standard icon_newicon icon_os35 \
            checksum_entries tracks_flat_index
ARCHIVES := archives/archive_adapter.c archives/archive_listing.c archives/adapter_adf.c archives/adapter_dms.c \
            archives/adapter_lzx.c archives/adapter_pp.c archives/lzx/lzx.c archives/pp/pp.c $(wildcard archives/dms/*.c)
SOURCES := main.c $(wildcard commands/*.c) $(addprefix utils/,$(addsuffix .c,$(CORE))) \
           $(addprefix entities/,$(addsuffix .c,$(ENTITIES))) $(wildcard hashes/*.c) $(ARCHIVES)
OBJECTS := $(addprefix $(BUILD)/,$(SOURCES:.c=.o))

.PHONY: all smoke dev
all: $(BUILD)/as

dev:
	$(MAKE) BUILD=build/native-dev CPPFLAGS="$(CPPFLAGS) -DDEBUG" all

# The shared core contains both disk logic and Windows command helpers in the
# same translation units. Link only reachable functions, never dummy backends.
$(BUILD)/as: $(OBJECTS)
	$(CC) $(LDFLAGS) -Wl,--gc-sections -o $@ $^ -lm

$(BUILD)/%.o: %.c Makefile
	@mkdir -p $(@D)
	$(CC) -std=gnu11 -I. -Iutils -include utils/platform_compat.h $(CPPFLAGS) $(CFLAGS) \
	    -Werror=implicit-function-declaration -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@

smoke: $(BUILD)/as
	set -e; for suite in scripts/test-native-*.sh; do sh "$$suite" $<; done

-include $(OBJECTS:.o=.d)
