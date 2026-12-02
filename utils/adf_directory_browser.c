#include "adf_directory_browser.h"

#include <stdlib.h>
#include <string.h>

#include "adf_operations.h"
#include "common.h"
#include "entities/directory_entry.h"

static void normalize_internal_path(const char* input, char* output, size_t output_size) {
    size_t written = 0;

    if (!output_size) return;
    while (input && (*input == '/' || *input == '\\')) ++input;
    while (input && *input && written + 1 < output_size) {
        char c = *input++;
        if (c == '\\') c = '/';
        if (c == '/' && (written == 0 || output[written - 1] == '/')) continue;
        output[written++] = c;
    }
    while (written && output[written - 1] == '/') --written;
    output[written] = '\0';
}

static int direct_child_name(const char* entry_path, const char* parent_path,
                             const char** child_name) {
    size_t      parent_length = strlen(parent_path);
    const char* remainder = entry_path;

    if (parent_length) {
        if (_strnicmp(entry_path, parent_path, parent_length) != 0 ||
            entry_path[parent_length] != '/') {
            return 0;
        }
        remainder += parent_length + 1;
    }
    if (!*remainder || strchr(remainder, '/') != NULL) return 0;
    *child_name = remainder;
    return 1;
}

int adf_directory_browser_list(const ADF_File* adf, const char* internal_path,
                               AdfDirectoryBrowserListing* listing) {
    DirectoryEntries entries;
    DirFlags         flags = {
              .show_date = 1,
              .show_flags = 1};
    char   normalized[MAX_PATH_LENGTH + 1] = {0};
    size_t capacity = 0;

    if (!adf || !listing) return 0;
    listing->items = NULL;
    listing->count = 0;
    normalize_internal_path(internal_path, normalized, sizeof(normalized));

    DirectoryEntries_init(&entries);
    if (adf_get_dir_light(adf, NULL, &entries, &flags) < 0) {
        DirectoryEntries_free(&entries);
        return 0;
    }

    for (size_t i = 0; i < entries.size; ++i) {
        DirectoryEntry*          entry = &entries.array[i];
        const char*              child_name;
        AdfDirectoryBrowserItem* resized;

        if (!direct_child_name(entry->path, normalized, &child_name)) continue;
        if (listing->count == capacity) {
            capacity = capacity ? capacity * 2 : 16;
            resized = (AdfDirectoryBrowserItem*)realloc(
                listing->items, capacity * sizeof(*listing->items));
            if (!resized) {
                adf_directory_browser_listing_free(listing);
                DirectoryEntries_free(&entries);
                return 0;
            }
            listing->items = resized;
        }
        memset(&listing->items[listing->count], 0, sizeof(*listing->items));
        strncpy(listing->items[listing->count].name, child_name,
                sizeof(listing->items[listing->count].name) - 1);
        strncpy(listing->items[listing->count].date, entry->date,
                sizeof(listing->items[listing->count].date) - 1);
        strncpy(listing->items[listing->count].protection, entry->protection,
                sizeof(listing->items[listing->count].protection) - 1);
        listing->items[listing->count].size = entry->byte_size;
        listing->items[listing->count].is_directory = entry->is_dir;
        ++listing->count;
    }

    DirectoryEntries_free(&entries);
    return 1;
}

void adf_directory_browser_listing_free(AdfDirectoryBrowserListing* listing) {
    if (!listing) return;
    free(listing->items);
    listing->items = NULL;
    listing->count = 0;
}
