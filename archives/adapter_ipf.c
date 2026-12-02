#include <stdlib.h>
#include <string.h>

#include "archive_adapter.h"
#include "../utils/adf_operations.h"
#include "../utils/ipf.h"

extern const ArchiveAdapter adapter_adf;

typedef struct
{
    VfsNode* inner;
} IpfImpl;

static bool ipf_adapter_probe(mem_buffer_t buf, const char* filename) {
    if (filename) {
        const char* dot = strrchr(filename, '.');
        if (dot && _stricmp(dot, ".ipf") == 0) return true;
    }

    return buf.size >= 4 && buf.data &&
           buf.data[0] == 'C' && buf.data[1] == 'A' &&
           buf.data[2] == 'P' && buf.data[3] == 'S';
}

static void* ipf_adapter_open(mem_buffer_t buf, const char* filename) {
    ADF_File* adf = ipf_read_buffer(buf, filename);
    if (!adf) return NULL;

    IpfImpl* impl = calloc(1, sizeof(*impl));
    if (!impl) {
        adf_free(adf);
        return NULL;
    }

    impl->inner = vfs_open_with(
        &adapter_adf, mem_buffer_borrow(adf->data, adf->filesize), filename ? filename : "ipf");
    adf_free(adf);
    if (!impl->inner) {
        free(impl);
        return NULL;
    }

    return impl;
}

static int ipf_adapter_list(void* impl_v, VfsEntryList* out) {
    IpfImpl* impl = impl_v;
    return vfs_list(impl->inner, out);
}

static mem_buffer_t ipf_adapter_open_entry(void* impl_v, const VfsEntry* entry) {
    IpfImpl* impl = impl_v;
    return vfs_read_entry(impl->inner, entry);
}

static void* ipf_adapter_as_adf(void* impl_v) {
    IpfImpl* impl = impl_v;
    return impl && impl->inner ? vfs_node_as_adf(impl->inner) : NULL;
}

static void ipf_adapter_close(void* impl_v) {
    IpfImpl* impl = impl_v;
    if (!impl) return;
    if (impl->inner) vfs_close(impl->inner);
    free(impl);
}

const ArchiveAdapter adapter_ipf = {
  .name = "ipf",
  .format_name = "IPF",
  .probe = ipf_adapter_probe,
  .open = ipf_adapter_open,
  .list = ipf_adapter_list,
  .open_entry = ipf_adapter_open_entry,
  .close = ipf_adapter_close,
  .as_adf = ipf_adapter_as_adf,
};