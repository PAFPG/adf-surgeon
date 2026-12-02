#include <stdio.h>
#include <string.h>

#include "archive_listing.h"
#include "../utils/color.h"
#include "../utils/constants.h"
#include "../utils/utils.h"

#define ARCHIVE_SIZE_WIDTH 6
#define ARCHIVE_PACKED_WIDTH 8
#define ARCHIVE_DATE_WIDTH 22
#define ARCHIVE_ATTRIBUTES_WIDTH 8

static const char* archive_entry_name(const VfsEntry* entry) {
    return entry->path[0] ? entry->path : entry->name;
}

static void archive_print_name_with_padding(const char* name, size_t width) {
    size_t name_length = strlen_printable(name);

    printf("%s", name);
    if (name_length < width) {
        printf("%*s", (int)(width - name_length), "");
    }
}

void archive_print_entry_table(const VfsEntryList* entries) {
    size_t name_width = strlen("name");

    if (!entries) return;
    for (size_t index = 0; index < entries->size; index++) {
        const VfsEntry* entry = &entries->array[index];
        const char*     name = archive_entry_name(entry);

        if (strlen_printable(name) > name_width) name_width = strlen_printable(name);
    }

    printf("%s%-*s%s%s%s%-*s",
           C_DEF, (int)name_width, "name", C_UN, DIR_SEPARATOR, C_RST,
           ARCHIVE_SIZE_WIDTH, "size");
    printf("%s%s%s%-*s", C_UN, DIR_SEPARATOR, C_RST, ARCHIVE_PACKED_WIDTH, "packed");
    printf("%s%s%s%-*s", C_UN, DIR_SEPARATOR, C_RST, ARCHIVE_DATE_WIDTH, "date");
    printf("%s%s%s%-*s%s\n", C_UN, DIR_SEPARATOR, C_RST,
           ARCHIVE_ATTRIBUTES_WIDTH, "attrib", C_RST);

    printf("%s%.*s", C_UN, (int)name_width, MARK_TABLE_LINE);
    printf("%s%.*s", ROW_SEPARATOR, ARCHIVE_SIZE_WIDTH, MARK_TABLE_LINE);
    printf("%s%.*s", ROW_SEPARATOR, ARCHIVE_PACKED_WIDTH, MARK_TABLE_LINE);
    printf("%s%.*s", ROW_SEPARATOR, ARCHIVE_DATE_WIDTH, MARK_TABLE_LINE);
    printf("%s%.*s%s\n", ROW_SEPARATOR, ARCHIVE_ATTRIBUTES_WIDTH, MARK_TABLE_LINE, C_RST);

    for (size_t index = 0; index < entries->size; index++) {
        const VfsEntry* entry = &entries->array[index];
        const char*     name = archive_entry_name(entry);
        const char*     entry_color = entry->kind == VFS_ENTRY_DIR ? C_DIR : C_DEF;
        char            packed_text[32];
        const char*     date_text = MARK_NA_LONG;
        const char*     attributes_text = MARK_NA_LONG;

        if (!entry->has_packed_size && entry->has_archive_metadata) {
            strcpy(packed_text, "n/a");
        } else if (!entry->has_packed_size) {
            strcpy(packed_text, MARK_NA_LONG);
        } else {
            snprintf(packed_text, sizeof(packed_text), "%zu", entry->packed_size);
        }
        if (entry->has_archive_metadata) {
            date_text = entry->archive_date;
            attributes_text = entry->archive_attributes;
        }

        printf("%s", entry_color);
        archive_print_name_with_padding(name, name_width);
        printf("%s%s%s", C_UN, DIR_SEPARATOR, C_RST);
        if (entry->kind == VFS_ENTRY_DIR) {
            printf("%s%*s%s", C_DIR, ARCHIVE_SIZE_WIDTH, MARK_DIR, C_RST);
        } else {
            printf("%*zu", ARCHIVE_SIZE_WIDTH, entry->size);
        }
        printf("%s%s%s%*s", C_UN, DIR_SEPARATOR, C_RST,
               ARCHIVE_PACKED_WIDTH, packed_text);
        printf("%s%s%s%*s", C_UN, DIR_SEPARATOR, C_RST,
               ARCHIVE_DATE_WIDTH, date_text);
        printf("%s%s%s%*s%s\n", C_UN, DIR_SEPARATOR, C_RST,
               ARCHIVE_ATTRIBUTES_WIDTH, attributes_text, C_RST);
    }
}