#ifndef ARCHIVE_ADAPTER_H
#define ARCHIVE_ADAPTER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../utils/constants.h"
#include "../utils/platform_compat.h"
#include "../entities/mem_buffer.h"

/*
 * Archive adapter interface (VFS layer)
 * =====================================
 *
 * A uniform, PULL-based interface over every container format we can look
 * inside: real disk images (ADF), disk-image archives (DMS/IPF), and general
 * archives (7z/zip/rar/iso/lha/lzx/pp...). The search engine walks a tree of
 * these containers without knowing which concrete format sits at each level, so
 * nesting composes for free: rar -> iso -> dms -> adf -> lzx -> <file>.
 *
 * Design goals:
 *   - PULL, not push: the caller asks for the listing, then asks for the
 *     content of the entries it actually cares about. Listing never reads file
 *     payloads, so a name/size search touches no content at all.
 *   - Reentrant: no global state. A VfsNode is a self-contained handle; two
 *     threads may each open their own node and walk independently. (Concrete
 *     adapters that wrap non-reentrant C libraries document their own limits.)
 *   - Ownership is explicit and local. Whoever opens a node closes it; whoever
 *     receives a mem_buffer_t from open_entry frees it with mem_buffer_free.
 *
 * A container is opened from an in-memory buffer (see vfs_open). This keeps the
 * whole stack buffer-driven so nested containers -- which only ever exist as
 * bytes extracted from their parent -- use the exact same path as a top-level
 * file read from disk.
 */

/* Kind of a listed entry. is_archive means "another adapter can probe/open this
 * entry's content as a container" -- the walker uses it to decide whether to
 * recurse. It is a hint set by the adapter from the entry name/metadata; the
 * walker still confirms via vfs_probe before recursing. */
typedef enum
{
    VFS_ENTRY_FILE,
    VFS_ENTRY_DIR,
} VfsEntryKind;

typedef struct
{
    char         name[MAX_NAME_LENGTH + 1]; /* leaf name */
    char         path[MAX_PATH_LENGTH + 1]; /* path within this container */
    size_t       size;                      /* uncompressed size in bytes */
    VfsEntryKind kind;                      /* file or directory */
    bool         is_archive;                /* hint: content is itself a container */
    bool         has_archive_metadata;      /* packed size, date, and attributes */
    bool         has_packed_size;           /* false for merged LZX headers */
    size_t       packed_size;               /* compressed size in bytes */
    char         archive_date[DATE_LENGTH];
    char         archive_attributes[PROTECTION_FLAGS_STRING_LENGTH + 1];

    /* Opaque per-adapter locator used by open_entry to fetch this entry's
     * content without re-listing. The adapter owns the interpretation; the
     * walker treats it as a token. For most adapters this indexes into the
     * adapter's cached listing. */
    uint64_t locator;
} VfsEntry;

typedef struct
{
    VfsEntry* array;
    size_t    size;
    size_t    capacity;
} VfsEntryList;

void vfs_entry_list_init(VfsEntryList* list);
int  vfs_entry_list_add(VfsEntryList* list, const VfsEntry* entry);
void vfs_entry_list_free(VfsEntryList* list);

/* Forward decl: an open container instance. */
typedef struct VfsNode VfsNode;

/*
 * One concrete container format. All function pointers operate on the node's
 * `impl` (adapter-private state). None of them are allowed to touch global
 * state; everything they need lives in the node.
 */
typedef struct
{
    const char* name;        /* e.g. "adf", "dms", "7z" -- for diagnostics */
    const char* format_name; /* Display name for generic search diagnostics. */

    /* Does this adapter recognise `buf` (optionally aided by `filename`)?
     * Cheap: inspect magic bytes / extension only, do not decode. Return true
     * if open() has a good chance of succeeding. */
    bool (*probe)(mem_buffer_t buf, const char* filename);

    /* Open the container. `buf` is borrowed for the lifetime of the node unless
     * the adapter copies it (adapters that must transform the data -- e.g. DMS
     * decompresses to an ADF image -- own their derived copy). `filename` is a
     * display/diagnostic name. Returns adapter-private state or NULL on error. */
    void* (*open)(mem_buffer_t buf, const char* filename);

    /* Populate `out` with every entry in the container. Must NOT read entry
     * payloads. Returns FN_OK or an error level. */
    int (*list)(void* impl, VfsEntryList* out);

    /* Read one entry's uncompressed content into an OWNING mem_buffer_t. The
     * caller frees it with mem_buffer_free. On error returns an empty buffer
     * (data == NULL). `entry` came from this node's list(). */
    mem_buffer_t (*open_entry)(void* impl, const VfsEntry* entry);

    /* OPTIONAL human-readable archive metadata display. */
    int (*info)(void* impl);

    /* Release adapter-private state. */
    void (*close)(void* impl);

    /* OPTIONAL capability. Adapters backed by an ADF image (adf, dms) return
     * their ADF_File* (as void*) so callers can read ADF-only properties such
     * as the disk name. Non-ADF adapters leave this NULL or return NULL. */
    void* (*as_adf)(void* impl);
} ArchiveAdapter;

struct VfsNode
{
    const ArchiveAdapter* adapter;
    void*                 impl;
    char                  name[MAX_PATH_LENGTH + 1]; /* container's own name (for diagnostics) */
};

/* -------------------------------------------------------------------------
 * Registry + convenience wrappers
 * ------------------------------------------------------------------------- */

/* Register an adapter. Registration order is probe priority (first match wins).
 * Adapters are registered once at startup via archive_adapters_init(). */
void archive_adapter_register(const ArchiveAdapter* adapter);

/* Register all built-in adapters (adf, dms, ipf, 7z, lzx, pp). Idempotent. */
void archive_adapters_init(void);

/* First registered adapter whose probe() accepts `buf`/`filename`, or NULL. */
const ArchiveAdapter* vfs_probe(mem_buffer_t buf, const char* filename);

/* Probe + open in one step. Returns an owned VfsNode* (free with vfs_close) or
 * NULL if no adapter matches or open fails. */
VfsNode* vfs_open(mem_buffer_t buf, const char* filename);

/* Open using a specific adapter (skips probing). */
VfsNode* vfs_open_with(const ArchiveAdapter* adapter, mem_buffer_t buf, const char* filename);

int          vfs_list(VfsNode* node, VfsEntryList* out);
mem_buffer_t vfs_read_entry(VfsNode* node, const VfsEntry* entry);
int          vfs_info(VfsNode* node);
void         vfs_close(VfsNode* node);

/* Underlying ADF image if this node is ADF-backed, else NULL. Returned as void*
 * to avoid coupling this header to adf_operations.h; cast to ADF_File*. */
void* vfs_node_as_adf(VfsNode* node);

#endif  // ARCHIVE_ADAPTER_H
