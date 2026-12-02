/*
 * 7z adapter (buffered pull over the push engine)
 * ===============================================
 *
 * The 7z-backed engine (ProcessArchiveBuffer) is push-model: it drives an
 * ExtractedFileCallback per file and recurses into nested archives itself. To
 * fit the pull interface without rewriting that machinery, open() runs the push
 * engine ONCE over the buffer, capturing every extracted file (name + owned
 * bytes) into a cache. list() then serves names/sizes from the cache and
 * open_entry() returns the cached content.
 *
 * Trade-off (accepted deliberately): the whole archive is expanded into memory
 * up front, so a name-only search still pays full extraction cost here. This is
 * the pragmatic first step; a true lazy/random-access 7z path can replace
 * open() later without touching the interface or callers.
 *
 * IMPORTANT (recursion): we ask the push engine NOT to recurse into nested
 * archives (get_extraction_mode returns FILE_CONTENT for leaf files only). The
 * VFS walker handles nesting uniformly by probing each cached entry's content
 * and opening a child node -- so rar -> iso -> ... composes through the walker,
 * not through 7z's internal recursion. That keeps one recursion owner.
 *
 * The push callback receives the cache explicitly, so each adapter instance
 * owns its collection state and does not depend on mutable global state.
 */

#include <stdlib.h>
#include <string.h>

#include "archive_adapter.h"
#include "7z.h"
#include "../utils/common.h"
#include "../utils/globals.h"

/* command.c helpers we reuse. */
extern uint64_t get_file_size(const char* path);

typedef struct
{
    char         name[MAX_PATH_LENGTH + 1];
    mem_buffer_t data; /* owned */
} SevenZipEntry;

typedef struct
{
    SevenZipEntry* items;
    size_t         count;
    size_t         capacity;
    bool           oom; /* set if any append failed, so open() can bail */
} SevenZipCache;

typedef struct
{
    SevenZipCache cache;
} SevenZipImpl;

static bool sevenzip_probe(mem_buffer_t buf, const char* filename) {
    if (scan_all_files) return true;
    if (!filename) return false;
    if (is_small_optical_image_file(filename, buf.size)) return false;
    const char* dot = strrchr(filename, '.');
    if (!dot) return false;
    return _stricmp(dot, ".adz") == 0 ||
           is_archive_extension_allowed(dot) || Archive7z_IsExtensionSupported(dot);
}

/* Push callback: copy each extracted file into the adapter-owned cache. */
static void sevenzip_collect(void* context, const char* file_path, const char* file_name,
                             const mem_buffer_t* buffer, int depth) {
    (void)file_path;
    (void)depth;
    SevenZipCache* cache = context;
    if (!cache || cache->oom || !buffer || !buffer->data || buffer->size == 0) return;

    if (cache->count == cache->capacity) {
        size_t         new_cap = cache->capacity ? cache->capacity * 2 : 16;
        SevenZipEntry* grown = realloc(cache->items, new_cap * sizeof(SevenZipEntry));
        if (!grown) {
            cache->oom = true;
            return;
        }
        cache->items = grown;
        cache->capacity = new_cap;
    }

    SevenZipEntry* e = &cache->items[cache->count];
    memset(e, 0, sizeof(*e));
    if (file_name && file_name[0] && strcmp(file_name, "unknown") != 0) {
        strncpy(e->name, file_name, sizeof(e->name) - 1);
    } else {
        const char* name = file_path ? strrchr(file_path, '\\') : NULL;
        const char* slash = file_path ? strrchr(file_path, '/') : NULL;
        char*       extension;

        if (slash && (!name || slash > name)) name = slash;
        name = name ? name + 1 : file_path;
        strncpy(e->name, name && name[0] ? name : "entry", sizeof(e->name) - 1);
        extension = strrchr(e->name, '.');
        if (extension && extension != e->name) *extension = '\0';
    }
    e->data = mem_buffer_alloc(buffer->size);
    if (!e->data.data) {
        cache->oom = true;
        return;
    }
    memcpy(e->data.data, buffer->data, buffer->size);
    e->data.size = buffer->size;
    cache->count++;
}

/* Extract leaf files only: never let 7z recurse into nested archives -- the VFS
 * walker owns nesting. */
static ArchiveFileExtractionMode sevenzip_leaf_only_mode(char* filePath, char* fileName, size_t fileSize) {
    (void)filePath;
    (void)fileName;
    (void)fileSize;
    return EXTRACTION_FILE_CONTENT_NO_RECURSE;
}

static void* sevenzip_open(mem_buffer_t buf, const char* filename) {
    if (!buf.data || buf.size == 0) return NULL;

    SevenZipImpl* impl = calloc(1, sizeof(SevenZipImpl));
    if (!impl) return NULL;

    CommandStats throwaway_stats = {0};

    /* Drive the push engine once, collecting into this impl's cache. */
    int rc = ProcessArchiveBufferProbe(
        filename ? filename : "7z", filename ? filename : "7z",
        &buf,
        sevenzip_collect, &impl->cache, sevenzip_leaf_only_mode, &throwaway_stats, 0);

    if (rc == -1 || impl->cache.oom) {
        for (size_t i = 0; i < impl->cache.count; i++) {
            mem_buffer_free(&impl->cache.items[i].data);
        }
        if (impl->cache.items) free(impl->cache.items);
        free(impl);
        return NULL;
    }
    return impl;
}

static int sevenzip_list(void* impl_v, VfsEntryList* out) {
    SevenZipImpl* impl = impl_v;
    for (size_t i = 0; i < impl->cache.count; i++) {
        VfsEntry    entry = {0};
        const char* full = impl->cache.items[i].name;
        const char* leaf = strrchr(full, '/');
        const char* leaf_bs = strrchr(full, '\\');
        if (leaf_bs > leaf) leaf = leaf_bs;
        leaf = leaf ? leaf + 1 : full;

        strncpy(entry.name, leaf, sizeof(entry.name) - 1);
        strncpy(entry.path, full, sizeof(entry.path) - 1);
        entry.size = impl->cache.items[i].data.size;
        entry.kind = VFS_ENTRY_FILE;
        entry.is_archive = false; /* walker decides via probe on content */
        entry.locator = (uint64_t)i;

        if (vfs_entry_list_add(out, &entry) != FN_OK) return FN_FAIL;
    }
    return FN_OK;
}

static mem_buffer_t sevenzip_open_entry(void* impl_v, const VfsEntry* entry) {
    SevenZipImpl* impl = impl_v;
    if (entry->locator >= impl->cache.count) return mem_buffer_init();

    SevenZipEntry* src = &impl->cache.items[(size_t)entry->locator];
    mem_buffer_t   out = mem_buffer_alloc(src->data.size);
    if (!out.data) return mem_buffer_init();
    memcpy(out.data, src->data.data, src->data.size);
    out.size = src->data.size;
    return out;
}

static void sevenzip_close(void* impl_v) {
    SevenZipImpl* impl = impl_v;
    if (!impl) return;
    for (size_t i = 0; i < impl->cache.count; i++) {
        mem_buffer_free(&impl->cache.items[i].data);
    }
    if (impl->cache.items) free(impl->cache.items);
    free(impl);
}

const ArchiveAdapter adapter_7z = {
  .name = "7z",
  .format_name = NULL,
  .probe = sevenzip_probe,
  .open = sevenzip_open,
  .list = sevenzip_list,
  .open_entry = sevenzip_open_entry,
  .close = sevenzip_close,
};
