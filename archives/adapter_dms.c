/*
 * DMS adapter
 * ===========
 *
 * A DMS file is a compressed Amiga disk image. This adapter decompresses it to
 * a raw ADF image with extractDMS, then delegates all container semantics to
 * the ADF adapter -- it holds an inner ADF VfsNode and forwards list/open_entry
 * to it. This is the canonical "container that unwraps to another container"
 * shape: no filesystem logic is duplicated, we just chain adapters.
 */

#include <stdlib.h>
#include <string.h>

#include "archive_adapter.h"
#include "../utils/common.h"
#include "dms/dms.h"

extern const ArchiveAdapter adapter_adf;

typedef struct
{
    mem_buffer_t adf_data; /* owned decompressed image bytes */
    VfsNode*     inner;    /* ADF node over adf_data */
} DmsImpl;

static bool dms_adapter_probe(mem_buffer_t buf, const char* filename) {
    if (filename) {
        const char* dot = strrchr(filename, '.');
        if (dot && _stricmp(dot, ".dms") == 0) return true;
    }
    /* DMS magic: "DMS!" */
    return buf.size >= 4 && buf.data &&
           buf.data[0] == 'D' && buf.data[1] == 'M' && buf.data[2] == 'S' && buf.data[3] == '!';
}

static void* dms_adapter_open(mem_buffer_t buf, const char* filename) {
    if (!buf.data || buf.size == 0) return NULL;

    DmsImpl* impl = calloc(1, sizeof(DmsImpl));
    if (!impl) return NULL;

    mem_buffer_t output = mem_buffer_init();
    uint16_t     rc = extractDMS(&buf, &output);
    if (rc != NO_PROBLEM || !output.data || output.size == 0) {
        mem_buffer_free(&output);
        free(impl);
        return NULL;
    }

    impl->adf_data = output;

    /* The inner ADF node borrows our decompressed bytes; adapter_adf copies
     * what it needs, but we keep adf_data alive for the node's lifetime anyway
     * and free it in close(). */
    impl->inner = vfs_open_with(&adapter_adf, mem_buffer_borrow(impl->adf_data.data, impl->adf_data.size),
                                filename ? filename : "dms");
    if (!impl->inner) {
        mem_buffer_free(&impl->adf_data);
        free(impl);
        return NULL;
    }
    return impl;
}

static int dms_adapter_list(void* impl_v, VfsEntryList* out) {
    DmsImpl* impl = impl_v;
    return vfs_list(impl->inner, out);
}

static mem_buffer_t dms_adapter_open_entry(void* impl_v, const VfsEntry* entry) {
    DmsImpl* impl = impl_v;
    return vfs_read_entry(impl->inner, entry);
}

static void* dms_adapter_as_adf(void* impl_v) {
    DmsImpl* impl = impl_v;
    /* Forward to the inner ADF node so disk-name search works on DMS too. */
    return impl && impl->inner ? vfs_node_as_adf(impl->inner) : NULL;
}

static void dms_adapter_close(void* impl_v) {
    DmsImpl* impl = impl_v;
    if (!impl) return;
    if (impl->inner) vfs_close(impl->inner);
    mem_buffer_free(&impl->adf_data);
    free(impl);
}

const ArchiveAdapter adapter_dms = {
  .name = "dms",
  .format_name = "DMS",
  .probe = dms_adapter_probe,
  .open = dms_adapter_open,
  .list = dms_adapter_list,
  .open_entry = dms_adapter_open_entry,
  .close = dms_adapter_close,
  .as_adf = dms_adapter_as_adf,
};
