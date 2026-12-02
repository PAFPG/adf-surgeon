/*
 * ADF adapter
 * ===========
 *
 * Wraps an Amiga Disk File as a VFS container. list() returns the directory
 * tree via adf_get_dir_light (metadata only -- no file payloads are read), and
 * open_entry() lazily extracts a single file's data blocks on demand. This is
 * what makes a name/size search cheap: we never touch content unless asked.
 *
 * The adapter caches the DirectoryEntries produced by list() so open_entry can
 * resolve an entry back to its data_blocks/header_key via VfsEntry.locator
 * (the index into that cache) without re-walking the filesystem.
 */

#include <stdlib.h>
#include <string.h>

#include "archive_adapter.h"
#include "../utils/common.h"

#include "../utils/adf_links.h"
#include "../utils/adf_operations.h"
#include "../utils/globals.h"
#include "../entities/directory_entry.h"

typedef struct
{
    ADF_File*        adf;
    bool             owns_adf;            /* true when we created it from a buffer */
    DirectoryEntries entries;             /* cached listing; index == VfsEntry.locator */
    bool             listed;              /* entries populated? */
    bool             listed_with_sectors; /* were data-block chains resolved? */
} AdfImpl;

static bool adf_adapter_probe(mem_buffer_t buf, const char* filename) {
    /* Cheap acceptance: extension hint or plausible image size. The heavy DOS
     * validation happens in the search engine after open, mirroring the old
     * validate_adf/validate_dos_adf flow. */
    if (filename) {
        const char* dot = strrchr(filename, '.');
        if (dot && (_stricmp(dot, ".adf") == 0 || _stricmp(dot, ".eadf") == 0)) {
            return true;
        }
        if (dot && !scan_all_files) {
            return false;
        }
    }
    if (buf.data && buf.size >= 8 && is_extended_adf(buf.data)) return true;
    /* Untitled buffers (e.g. an image nested inside an archive with no telling
     * extension): accept if it is at least one standard DD image and a whole
     * number of sectors. */
    return buf.size >= NUM_SECTORS * SECTOR_SIZE && (buf.size % SECTOR_SIZE) == 0;
}

static void* adf_adapter_open(mem_buffer_t buf, const char* filename) {
#ifdef __linux__
    if (!buf.data || buf.size < 8 || (!is_extended_adf(buf.data) &&
        buf.size != NUM_SECTORS * SECTOR_SIZE && buf.size != NUM_SECTORS_HD * SECTOR_SIZE)) return NULL;
#endif
    AdfImpl* impl = calloc(1, sizeof(AdfImpl));
    if (!impl) return NULL;

    /* adf_create_from_buffer copies the bytes it needs into its own ADF_File,
     * so the borrowed `buf` need not outlive this call. */
    impl->adf = adf_create_from_buffer(buf, (char*)(filename ? filename : "adf"));
    if (!impl->adf) {
        free(impl);
        return NULL;
    }

    /* Refuse non-DOS/invalid images. This mirrors the old validate_dos_adf gate:
     * listing a non-DOS disk drives adf_get_dir_light through garbage rootblock
     * pointers and reads out of bounds. Bailing here means the walker treats the
     * file as "not a container" and skips it -- exactly as the pre-refactor
     * process_adf_like_file_path did with its validate_dos_adf `goto skipped`. */
#ifndef __linux__
    if (impl->adf->is_nodos || impl->adf->rootblock_sector == -1) {
        adf_free(impl->adf);
        free(impl);
        return NULL;
    }
#endif
    impl->owns_adf = true;
    DirectoryEntries_init(&impl->entries);
    impl->listed = false;
    return impl;
}

static int adf_adapter_ensure_listed(AdfImpl* impl, bool need_content) {
#ifdef __linux__
    /* Raw sector searches do not require a filesystem; listings do. */
    if (impl->adf->is_nodos || impl->adf->rootblock_sector < 0) return FN_FAIL;
#endif
    /* If we already listed but now need data-block chains (content pull) and the
     * previous listing was metadata-only, re-list with show_sectors on. */
    if (impl->listed) {
        if (!need_content || impl->listed_with_sectors) return FN_OK;
        DirectoryEntries_free(&impl->entries);
        DirectoryEntries_init(&impl->entries);
        impl->listed = false;
    }

    DirFlags dir_flags = {0};
    /* Only resolve data-block chains when the caller will pull content. Listing
     * names/sizes needs no chain walk -- keeping it off also avoids exercising
     * the heavier show_sectors path for pure metadata searches. */
    dir_flags.show_sectors = need_content ? 1 : 0;

    adf_get_dir_light(impl->adf, NULL, &impl->entries, &dir_flags);
    impl->listed = true;
    impl->listed_with_sectors = need_content;
    return FN_OK;
}

static int adf_adapter_list(void* impl_v, VfsEntryList* out) {
    AdfImpl* impl = impl_v;
    /* Metadata only -- no data-block resolution. open_entry re-lists with
     * sectors on demand if content is actually pulled. */
    if (adf_adapter_ensure_listed(impl, false) != FN_OK) return FN_FAIL;

    for (size_t i = 0; i < impl->entries.size; i++) {
        DirectoryEntry* de = &impl->entries.array[i];

        VfsEntry entry = {0};
        strncpy(entry.name, de->filename, sizeof(entry.name) - 1);
        strncpy(entry.path, de->path, sizeof(entry.path) - 1);
        entry.size = de->byte_size;
        entry.kind = de->is_dir ? VFS_ENTRY_DIR : VFS_ENTRY_FILE;
        entry.is_archive = false; /* set by the walker via probe on content */
        entry.locator = (uint64_t)i;

        if (vfs_entry_list_add(out, &entry) != FN_OK) return FN_FAIL;
    }
    return FN_OK;
}

static mem_buffer_t adf_adapter_open_entry(void* impl_v, const VfsEntry* entry) {
    AdfImpl* impl = impl_v;

    if (adf_adapter_ensure_listed(impl, true) != FN_OK) return mem_buffer_init();
    if (entry->locator >= impl->entries.size) return mem_buffer_init();

    DirectoryEntry* de = &impl->entries.array[(size_t)entry->locator];
    if (de->is_dir || de->byte_size == 0) return mem_buffer_init();

    mem_buffer_t out = mem_buffer_alloc(de->byte_size);
    if (!out.data) return mem_buffer_init();

    size_t bytes_extracted = 0;
    adf_extract_data_sectors_to_buffer_dt(
        impl->adf, out.data, &de->data_blocks, de->byte_size, adf_entry_target_sector(de), 1, &bytes_extracted);

    if (bytes_extracted == 0) {
        mem_buffer_free(&out);
        return mem_buffer_init();
    }
    out.size = bytes_extracted;
    return out;
}

static void* adf_adapter_as_adf(void* impl_v) {
    AdfImpl* impl = impl_v;
    return impl ? impl->adf : NULL;
}

static void adf_adapter_close(void* impl_v) {
    AdfImpl* impl = impl_v;
    if (!impl) return;
    DirectoryEntries_free(&impl->entries);
    if (impl->owns_adf && impl->adf) adf_free(impl->adf);
    free(impl);
}

const ArchiveAdapter adapter_adf = {
  .name = "adf",
  .format_name = "ADF",
  .probe = adf_adapter_probe,
  .open = adf_adapter_open,
  .list = adf_adapter_list,
  .open_entry = adf_adapter_open_entry,
  .close = adf_adapter_close,
  .as_adf = adf_adapter_as_adf,
};
