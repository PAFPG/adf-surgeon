/*
 * PowerPacker adapter
 * ===================
 *
 * Decompresses .pp files using the in-tree PowerPacker decompressor.
 * Like LZX, yields one combined decompressed buffer for the whole archive.
 */

#include <stdlib.h>
#include <string.h>

#include "archive_adapter.h"
#include "../utils/common.h"
#include "pp/pp.h"

typedef struct
{
    mem_buffer_t data;
    size_t       packed_size;
    char         name[MAX_NAME_LENGTH + 1];
} PpImpl;

static bool pp_probe(mem_buffer_t buf, const char* filename) {
    if (filename) {
        const char* dot = strrchr(filename, '.');
        if (dot && _stricmp(dot, ".pp") == 0) return true;
    }
    return buf.size >= 4 && buf.data &&
           buf.data[0] == 'P' && buf.data[1] == 'P' &&
           buf.data[2] == '2' && buf.data[3] == '0';
}

static void* pp_open(mem_buffer_t buf, const char* filename) {
    if (!buf.data || buf.size < 8) return NULL;

    uint32_t unplen = pp_depackedlen(&buf);
    if (unplen == 0 || unplen > 100 * 1024 * 1024) return NULL;

    mem_buffer_t output = mem_buffer_alloc(unplen);
    if (!output.data) return NULL;
    output.size = unplen;

    if (!pp_depack(&buf, &output)) {
        mem_buffer_free(&output);
        return NULL;
    }

    PpImpl* impl = calloc(1, sizeof(PpImpl));
    if (!impl) {
        mem_buffer_free(&output);
        return NULL;
    }
    impl->data = output;
    impl->packed_size = buf.size;

    const char* leaf = NULL;
    if (filename) {
        leaf = strrchr(filename, 92);
        const char* slash = strrchr(filename, '/');
        if (slash && (!leaf || slash > leaf)) leaf = slash;
        if (leaf) leaf++;
    }
    if (!leaf) leaf = filename ? filename : "pp-content";

    strncpy(impl->name, leaf, sizeof(impl->name) - 1);

    /* Remove .pp extension if present */
    size_t name_len = strlen(impl->name);
    if (name_len >= 3 && _stricmp(impl->name + name_len - 3, ".pp") == 0) {
        impl->name[name_len - 3] = '\0';
    }

    return impl;
}

static int pp_list(void* impl_v, VfsEntryList* out) {
    PpImpl*  impl = impl_v;
    VfsEntry entry = {0};
    strncpy(entry.name, impl->name, sizeof(entry.name) - 1);
    strncpy(entry.path, impl->name, sizeof(entry.path) - 1);
    entry.size = impl->data.size;
    entry.kind = VFS_ENTRY_FILE;
    entry.is_archive = false;
    entry.has_packed_size = true;
    entry.packed_size = impl->packed_size;
    entry.locator = 0;
    return vfs_entry_list_add(out, &entry);
}

static mem_buffer_t pp_open_entry(void* impl_v, const VfsEntry* entry) {
    PpImpl* impl = impl_v;
    if (entry->locator != 0) return mem_buffer_init();

    mem_buffer_t copy = mem_buffer_alloc(impl->data.size);
    if (!copy.data) return mem_buffer_init();
    memcpy(copy.data, impl->data.data, impl->data.size);
    copy.size = impl->data.size;
    return copy;
}

static void pp_close(void* impl_v) {
    PpImpl* impl = impl_v;
    if (!impl) return;
    mem_buffer_free(&impl->data);
    free(impl);
}

const ArchiveAdapter adapter_pp = {
  .name = "pp",
  .format_name = "PowerPacker",
  .probe = pp_probe,
  .open = pp_open,
  .list = pp_list,
  .open_entry = pp_open_entry,
  .close = pp_close,
  .as_adf = NULL,
};
