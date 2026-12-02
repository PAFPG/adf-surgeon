#include "archive_adapter.h"
#include "../utils/common.h"
#include "../utils/globals.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Built-in adapter descriptors, defined by each adapter TU. */
extern const ArchiveAdapter adapter_adf;
extern const ArchiveAdapter adapter_dms;
extern const ArchiveAdapter adapter_ipf;
extern const ArchiveAdapter adapter_7z;
extern const ArchiveAdapter adapter_lzx;
extern const ArchiveAdapter adapter_pp;

/* -------------------------------------------------------------------------
 * VfsEntryList
 * ------------------------------------------------------------------------- */

void vfs_entry_list_init(VfsEntryList* list) {
    list->array = NULL;
    list->size = 0;
    list->capacity = 0;
}

int vfs_entry_list_add(VfsEntryList* list, const VfsEntry* entry) {
    if (list->size == list->capacity) {
        size_t    new_cap = list->capacity ? list->capacity * 2 : 16;
        VfsEntry* grown = realloc(list->array, new_cap * sizeof(VfsEntry));
        if (!grown) return FN_FAIL;
        list->array = grown;
        list->capacity = new_cap;
    }
    list->array[list->size++] = *entry;
    return FN_OK;
}

void vfs_entry_list_free(VfsEntryList* list) {
    if (list->array) free(list->array);
    list->array = NULL;
    list->size = 0;
    list->capacity = 0;
}

/* -------------------------------------------------------------------------
 * Registry
 * ------------------------------------------------------------------------- */

#define MAX_ADAPTERS 16
static const ArchiveAdapter* g_adapters[MAX_ADAPTERS];
static int                   g_adapter_count = 0;
static bool                  g_initialized = false;

void archive_adapter_register(const ArchiveAdapter* adapter) {
    if (!adapter || g_adapter_count >= MAX_ADAPTERS) return;
    /* Skip duplicate registration of the same descriptor. */
    for (int i = 0; i < g_adapter_count; i++) {
        if (g_adapters[i] == adapter) return;
    }
    g_adapters[g_adapter_count++] = adapter;
}

void archive_adapters_init(void) {
    if (g_initialized) return;
    g_initialized = true;

    /* Registration order == probe priority. Keep native single-format
     * adapters ahead of the general 7z-backed formats. */
    archive_adapter_register(&adapter_adf);
    archive_adapter_register(&adapter_dms);
#ifndef __linux__
    archive_adapter_register(&adapter_ipf);
#endif
    archive_adapter_register(&adapter_lzx);
    archive_adapter_register(&adapter_pp);
#ifndef __linux__
    archive_adapter_register(&adapter_7z);
#endif
}

const ArchiveAdapter* vfs_probe(mem_buffer_t buf, const char* filename) {
    if (filename) {
        const char* dot = strrchr(filename, '.');
        if (dot && extension_list_contains(denied_exts, dot)) return NULL;
    }

    for (int i = 0; i < g_adapter_count; i++) {
        if (g_adapters[i]->probe && g_adapters[i]->probe(buf, filename)) {
            return g_adapters[i];
        }
    }
    return NULL;
}

/* -------------------------------------------------------------------------
 * VfsNode
 * ------------------------------------------------------------------------- */

VfsNode* vfs_open_with(const ArchiveAdapter* adapter, mem_buffer_t buf, const char* filename) {
    if (!adapter || !adapter->open) return NULL;

    void* impl = adapter->open(buf, filename);
    if (!impl) return NULL;

    VfsNode* node = calloc(1, sizeof(VfsNode));
    if (!node) {
        adapter->close(impl);
        return NULL;
    }
    node->adapter = adapter;
    node->impl = impl;
    if (filename) {
        strncpy(node->name, filename, sizeof(node->name) - 1);
    }
    return node;
}

VfsNode* vfs_open(mem_buffer_t buf, const char* filename) {
    const ArchiveAdapter* adapter = vfs_probe(buf, filename);
    if (!adapter) return NULL;
    return vfs_open_with(adapter, buf, filename);
}

int vfs_list(VfsNode* node, VfsEntryList* out) {
    if (!node || !node->adapter->list) return FN_FAIL;
    return node->adapter->list(node->impl, out);
}

mem_buffer_t vfs_read_entry(VfsNode* node, const VfsEntry* entry) {
    if (!node || !node->adapter->open_entry) return mem_buffer_init();
    return node->adapter->open_entry(node->impl, entry);
}

int vfs_info(VfsNode* node) {
    if (!node || !node->adapter->info) return FN_FAIL;
    return node->adapter->info(node->impl);
}

void vfs_close(VfsNode* node) {
    if (!node) return;
    if (node->adapter->close) node->adapter->close(node->impl);
    free(node);
}

void* vfs_node_as_adf(VfsNode* node) {
    if (!node || !node->adapter->as_adf) return NULL;
    return node->adapter->as_adf(node->impl);
}
