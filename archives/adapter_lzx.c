/*
 * LZX adapter
 * ===========
 *
 * Uses the in-tree unlzx decompressor and exposes every Archive_Header as a
 * separate VFS entry. Merged LZX members are resolved by the decompressor when
 * open_entry() pulls one member.
 */

#include <stdlib.h>
#include <string.h>

#include "archive_adapter.h"
#include "../utils/common.h"
#include "../utils/utils.h"
#include "lzx/lzx.h"

typedef struct
{
    mem_buffer_t  input; /* borrowed archive bytes */
    LzxEntryInfo* entries;
    size_t        entry_count;
    char          name[MAX_NAME_LENGTH + 1];
} LzxImpl;

static const char* lzx_leaf_name(const char* path) {
    const char* leaf = path ? strrchr(path, '\\') : NULL;
    const char* slash = path ? strrchr(path, '/') : NULL;
    if (slash > leaf) leaf = slash;
    return leaf ? leaf + 1 : (path ? path : "lzx");
}

static void lzx_date_to_string(uint32_t packed_date, char* output) {
    DateTime date = {
      (int)((packed_date >> 27) & 31),
      (int)(((packed_date >> 23) & 15) + 1),
      (int)lzx_decode_year(packed_date),
      (int)((packed_date >> 12) & 31),
      (int)((packed_date >> 6) & 63),
      (int)(packed_date & 63),
      0,
    };
    datetime_struct_to_string(&date, output);
}

static void lzx_attributes_to_string(uint8_t attributes, char* output) {
    uint32_t protection = 0;

    if (!(attributes & 4)) protection |= 1;
    if (!(attributes & 8)) protection |= 1 << 1;
    if (!(attributes & 2)) protection |= 1 << 2;
    if (!(attributes & 1)) protection |= 1 << 3;
    if (attributes & 16) protection |= 1 << 4;
    if (attributes & 128) protection |= 1 << 5;
    if (attributes & 64) protection |= 1 << 6;
    if (attributes & 32) protection |= 1 << 7;

    protection_flags_to_string(protection << 24, output);
}

static bool lzx_probe(mem_buffer_t buf, const char* filename) {
    if (filename) {
        const char* dot = strrchr(filename, '.');
        if (dot && _stricmp(dot, ".lzx") == 0) return true;
    }
    /* LZX magic: "LZX" */
    return buf.size >= 3 && buf.data &&
           buf.data[0] == 'L' && buf.data[1] == 'Z' && buf.data[2] == 'X';
}

static void* lzx_open(mem_buffer_t buf, const char* filename) {
    LzxImpl* impl;

    if (!buf.data || buf.size < 10) return NULL;
    impl = calloc(1, sizeof(*impl));
    if (!impl) return NULL;
    if (lzx_list_entries(&buf, &impl->entries, &impl->entry_count) != 0) {
        free(impl);
        return NULL;
    }

    impl->input = mem_buffer_borrow(buf.data, buf.size);

    const char* leaf = lzx_leaf_name(filename);
    strncpy(impl->name, leaf, sizeof(impl->name) - 1);
    return impl;
}

static int lzx_list(void* impl_v, VfsEntryList* out) {
    LzxImpl* impl = impl_v;

    for (size_t index = 0; index < impl->entry_count; index++) {
        const LzxEntryInfo* source = &impl->entries[index];
        VfsEntry            entry = {0};
        strncpy(entry.name, lzx_leaf_name(source->filename), sizeof(entry.name) - 1);
        strncpy(entry.path, source->filename, sizeof(entry.path) - 1);
        entry.size = source->unpacked_size;
        entry.kind = VFS_ENTRY_FILE;
        entry.is_archive = false;
        entry.has_archive_metadata = true;
        entry.has_packed_size = (source->flags & 1) == 0;
        entry.packed_size = source->packed_size;
        lzx_date_to_string(source->date, entry.archive_date);
        lzx_attributes_to_string(source->attributes, entry.archive_attributes);
        entry.locator = index;
        if (vfs_entry_list_add(out, &entry) != FN_OK) return FN_FAIL;
    }
    return FN_OK;
}

static mem_buffer_t lzx_open_entry(void* impl_v, const VfsEntry* entry) {
    LzxImpl*     impl = impl_v;
    mem_buffer_t result = mem_buffer_init();

    if (entry->locator >= impl->entry_count) return mem_buffer_init();
    if (lzx_extract_entry(&impl->input, (size_t)entry->locator, &result) != 0) {
        mem_buffer_free(&result);
        return mem_buffer_init();
    }
    /* NULL denotes a read error in the VFS; a valid empty file still needs an owned buffer. */
    if (!result.data && impl->entries[entry->locator].unpacked_size == 0) return mem_buffer_alloc(1);
    return result;
}

static int lzx_info(void* impl_v) {
    LzxImpl* impl = impl_v;
    return info_lzx(&impl->input) == 0 ? FN_OK : FN_FAIL;
}

static void lzx_close(void* impl_v) {
    LzxImpl* impl = impl_v;
    if (!impl) return;
    lzx_free_entries(impl->entries);
    free(impl);
}

const ArchiveAdapter adapter_lzx = {
  .name = "lzx",
  .format_name = "LZX",
  .probe = lzx_probe,
  .open = lzx_open,
  .list = lzx_list,
  .open_entry = lzx_open_entry,
  .info = lzx_info,
  .close = lzx_close,
};
