#ifndef SEARCH_ENGINE_H
#define SEARCH_ENGINE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "commands/command.h"    /* FileSearchArguments, CommandStats */
#include "entities/mem_buffer.h" /* mem_buffer_t */
#include "search_pattern.h"      /* SearchPattern */
#include "search_token.h"        /* Token */

/*
 * Search engine (VFS walk)
 * ========================
 *
 * Reentrant replacement for the file-global search state in search.c. Every
 * piece of per-search state lives in SearchContext, passed explicitly, so the
 * walk is safe to nest (an archive inside an archive gets a child node but the
 * same context) and later to run per-thread (give each worker its own context,
 * or share read-only params + per-thread stats).
 *
 * The walk is adapter-driven: search_walk_buffer opens a VfsNode for a buffer,
 * lists it, matches each entry per the active mode, and recurses into any entry
 * whose content a registered adapter recognises. This is what makes deep
 * nesting (rar -> iso -> dms -> adf -> lzx -> <file>) fall out for free.
 *
 * Content laziness: name/size/disk-name modes never read entry payloads. The
 * content/crc32/token modes read a payload only when the entry passes the
 * (optional) content_name_filter -- so "search content only in files matching
 * X" touches just those files.
 */

#define SEARCH_MAX_DEPTH 16

typedef struct
{
    /* Immutable configuration for this search. */
    const FileSearchArguments* params;
    Token*                     tokens; /* borrowed; NULL if not a token/string/hex search */
    int                        token_count;

    /* Optional: when set, content-reading modes only pull entries whose name
     * matches this pattern (see FileSearchArguments for the source). */
    const char*   content_name_filter;
    SearchPattern file_name_matcher;
    SearchPattern disk_name_matcher;
    SearchPattern file_content_matcher;

    /* Mutable results/telemetry. */
    CommandStats* stats;
    size_t        matches; /* accumulated match count */
    int           error_code;
    bool          stop; /* set once --first has fired */
} SearchContext;

bool search_context_init(SearchContext*             ctx,
                         const FileSearchArguments* params,
                         Token* tokens, int token_count,
                         CommandStats* stats);

bool search_path_uses_streaming_archive(const SearchContext* ctx,
                                        const char* path, uint64_t file_size);

/*
 * Walk a container held in `buf`. `display_name` is used for reporting and to
 * help adapters probe. `depth` is the current nesting level (0 at top). Returns
 * the number of matches found in this subtree; also accumulated into ctx.
 */
size_t search_walk_buffer(SearchContext* ctx, mem_buffer_t buf,
                          const char* display_name, int depth);

/*
 * Convenience: read a file from disk into memory and walk it. Used for the
 * top-level entry points that a traversal hands paths to.
 */
size_t search_walk_path(SearchContext* ctx, const char* path,
                        const char* display_name, int depth);

#endif  // SEARCH_ENGINE_H
